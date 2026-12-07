#include "captain/classic_agy_shader_presets.hpp"
#include "../src/classic_host_ct2_cinematic.hpp"
#include "../src/classic_host_duel_cutin.hpp"
#include "../src/classic_host_mods.hpp"
#include "../src/classic_host_offline_extras.hpp"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

int g_assertions = 0;
int g_groups = 0;

void check_true(bool cond, const char* expr, int line) {
    ++g_assertions;
    if (!cond) {
        std::cerr << "FAIL (line " << line << "): " << expr << "\n";
        std::exit(1);
    }
}

void check_near(float actual, float expected, float eps, const char* expr, int line) {
    ++g_assertions;
    if (!std::isfinite(actual) || std::fabs(actual - expected) > eps) {
        std::cerr << "FAIL (line " << line << "): " << expr
                  << " (actual=" << actual << ", expected=" << expected << ")\n";
        std::exit(1);
    }
}

template <typename Fn>
void check_throws_invalid_arg(Fn&& fn, const char* label, int line) {
    ++g_assertions;
    try {
        fn();
    } catch (const std::invalid_argument&) {
        return;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL (line " << line << "): " << label
                  << " threw unexpected exception: " << ex.what() << "\n";
        std::exit(1);
    } catch (...) {
        std::cerr << "FAIL (line " << line << "): " << label
                  << " threw unknown exception\n";
        std::exit(1);
    }
    std::cerr << "FAIL (line " << line << "): " << label
              << " did not throw std::invalid_argument\n";
    std::exit(1);
}

#define CHECK(expr) check_true((expr), #expr, __LINE__)
#define CHECK_NEAR(a, b, eps) check_near((a), (b), (eps), #a " ~= " #b, __LINE__)
#define CHECK_THROWS(fn) check_throws_invalid_arg([&]() { fn; }, #fn, __LINE__)

void test_aspect_mode_and_viewport() {
    ++g_groups;

    CHECK(captain::parse_classic_aspect_mode("4:3") == captain::ClassicAspectMode::aspect_4_3);
    CHECK(captain::parse_classic_aspect_mode("4_3") == captain::ClassicAspectMode::aspect_4_3);
    CHECK(captain::parse_classic_aspect_mode("STANDARD") == captain::ClassicAspectMode::aspect_4_3);
    CHECK(captain::parse_classic_aspect_mode("16:9") == captain::ClassicAspectMode::aspect_16_9);
    CHECK(captain::parse_classic_aspect_mode("16_9") == captain::ClassicAspectMode::aspect_16_9);
    CHECK(captain::parse_classic_aspect_mode("Wide") == captain::ClassicAspectMode::aspect_16_9);
    CHECK(captain::classic_aspect_mode_name(captain::ClassicAspectMode::aspect_4_3) == "4:3");
    CHECK(captain::classic_aspect_mode_name(captain::ClassicAspectMode::aspect_16_9) == "16:9");

    CHECK_THROWS(captain::parse_classic_aspect_mode(""));
    CHECK_THROWS(captain::parse_classic_aspect_mode("21:9"));
    CHECK_THROWS(captain::parse_classic_aspect_mode("4:3 "));

    // 720p widescreen window with 16:9 aspect -> exact 2x integer scale
    {
        const auto vp = captain::compute_present_viewport(
            1280, 720, captain::ClassicAspectMode::aspect_16_9, false);
        CHECK(vp.window_width == 1280 && vp.window_height == 720);
        CHECK(vp.logical_width == 640 && vp.logical_height == 360);
        CHECK(vp.content_x == 0 && vp.content_y == 0);
        CHECK(vp.content_width == 1280 && vp.content_height == 720);
        CHECK(vp.integer_scale == 2 && vp.integer_scaled);
        CHECK(!vp.letterboxed && !vp.pillarboxed);
    }

    // 720p widescreen window with 4:3 aspect -> pillarboxed 960x720 (3x integer scale)
    {
        const auto vp = captain::compute_present_viewport(
            1280, 720, captain::ClassicAspectMode::aspect_4_3, false);
        CHECK(vp.logical_width == 320 && vp.logical_height == 240);
        CHECK(vp.content_width == 960 && vp.content_height == 720);
        CHECK(vp.content_x == 160 && vp.content_y == 0);
        CHECK(vp.integer_scale == 3 && vp.integer_scaled);
        CHECK(vp.pillarboxed && !vp.letterboxed);
    }

    // Square window with 4:3 aspect -> letterboxed 800x600
    {
        const auto vp = captain::compute_present_viewport(
            800, 800, captain::ClassicAspectMode::aspect_4_3, false);
        CHECK(vp.content_width == 800 && vp.content_height == 600);
        CHECK(vp.content_x == 0 && vp.content_y == 100);
        CHECK(vp.letterboxed && !vp.pillarboxed);
        CHECK(!vp.integer_scaled && vp.integer_scale == 0);
    }

    // Integer-scale-only inside 1000x800 for 320x240 -> 3x = 960x720 with both bars
    {
        const auto vp = captain::compute_present_viewport(
            1000, 800, captain::ClassicAspectMode::aspect_4_3, true);
        CHECK(vp.content_width == 960 && vp.content_height == 720);
        CHECK(vp.content_x == 20 && vp.content_y == 40);
        CHECK(vp.integer_scale == 3 && vp.integer_scaled);
        CHECK(vp.pillarboxed && vp.letterboxed);
    }

    // Integer-scale-only when window smaller than logical size -> graceful aspect-preserving fallback
    {
        const auto vp = captain::compute_present_viewport(
            200, 200, captain::ClassicAspectMode::aspect_4_3, true);
        CHECK(vp.content_width == 200 && vp.content_height == 150);
        CHECK(vp.content_x == 0 && vp.content_y == 25);
        CHECK(!vp.integer_scaled && vp.integer_scale == 0);
        CHECK(vp.letterboxed && !vp.pillarboxed);
    }

    // Custom source dimensions (e.g., NES 256x240)
    {
        const auto vp = captain::compute_present_viewport(
            512, 480, captain::ClassicAspectMode::aspect_4_3, true, 256, 240);
        CHECK(vp.logical_width == 256 && vp.logical_height == 240);
        CHECK(vp.content_width == 512 && vp.content_height == 480);
        CHECK(vp.integer_scale == 2 && vp.integer_scaled);
    }

    // Invalid viewport arguments
    CHECK_THROWS(captain::compute_present_viewport(0, 720, captain::ClassicAspectMode::aspect_4_3));
    CHECK_THROWS(captain::compute_present_viewport(1280, -1, captain::ClassicAspectMode::aspect_4_3));
    CHECK_THROWS(captain::compute_present_viewport(1280, 720, captain::ClassicAspectMode::aspect_4_3, false, 320, 0));
    CHECK_THROWS(captain::compute_present_viewport(1280, 720, captain::ClassicAspectMode::aspect_4_3, false, 0, 240));
    CHECK_THROWS(captain::compute_present_viewport(1280, 720, captain::ClassicAspectMode::aspect_4_3, false, -320, 240));
}

void test_builtin_presets() {
    ++g_groups;

    // ID parsing & name round-trip
    const captain::ClassicShaderPresetId all_ids[] = {
        captain::ClassicShaderPresetId::crisp_pixel,
        captain::ClassicShaderPresetId::crt_scanlines,
        captain::ClassicShaderPresetId::crt_aperture_grille,
        captain::ClassicShaderPresetId::ntsc_warm,
        captain::ClassicShaderPresetId::lcd_handheld,
        captain::ClassicShaderPresetId::custom_external
    };
    for (const auto id : all_ids) {
        const auto name = captain::classic_shader_preset_id_name(id);
        const auto parsed = captain::parse_classic_shader_preset_id(name);
        CHECK(parsed.has_value() && *parsed == id);
    }
    CHECK(captain::parse_classic_shader_preset_id("CRT_SCANLINES") == captain::ClassicShaderPresetId::crt_scanlines);
    CHECK(!captain::parse_classic_shader_preset_id("unknown_preset").has_value());
    CHECK(!captain::parse_classic_shader_preset_id("").has_value());

    // list_builtin_classic_shader_presets returns the 5 built-in presets (excludes custom_external)
    const auto builtins = captain::list_builtin_classic_shader_presets();
    CHECK(builtins.size() == 5u);
    for (const auto& p : builtins) {
        CHECK(p.id != captain::ClassicShaderPresetId::custom_external);
        CHECK(p.external_shader_path.empty());
        captain::validate_classic_shader_preset(p);
    }

    // Spot-check built-in values
    const auto crisp = captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crisp_pixel);
    CHECK(crisp.name == "crisp_pixel");
    CHECK_NEAR(crisp.scanline_strength, 0.0f, 1e-6f);
    CHECK_NEAR(crisp.gamma, 2.2f, 1e-6f);
    CHECK_NEAR(crisp.saturation, 1.0f, 1e-6f);

    const auto crt = captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crt_scanlines);
    CHECK(crt.scanline_strength > 0.0f && crt.curvature > 0.0f);

    const auto grille = captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crt_aperture_grille);
    CHECK(grille.mask_strength > crt.mask_strength);

    const auto ntsc = captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::ntsc_warm);
    CHECK(ntsc.warmth > 0.2f);

    const auto lcd = captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::lcd_handheld);
    CHECK_NEAR(lcd.curvature, 0.0f, 1e-6f);
    CHECK(lcd.saturation < 1.0f);

    // custom_external default has empty path and therefore fails validation until a path is assigned
    const auto ext = captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::custom_external);
    CHECK(ext.id == captain::ClassicShaderPresetId::custom_external);
    CHECK_THROWS(captain::validate_classic_shader_preset(ext));
}

void test_parameter_validation_and_bounds() {
    ++g_groups;

    // Exact inclusive boundary values must pass
    {
        auto p = captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crisp_pixel);
        p.scanline_strength = 0.0f;
        p.mask_strength = 0.0f;
        p.curvature = 0.0f;
        p.bloom_strength = 0.0f;
        p.gamma = 1.0f;
        p.saturation = 0.0f;
        p.warmth = -1.0f;
        p.vignette_strength = 0.0f;
        captain::validate_classic_shader_preset(p);

        p.scanline_strength = 1.0f;
        p.mask_strength = 1.0f;
        p.curvature = 0.5f;
        p.bloom_strength = 1.0f;
        p.gamma = 3.2f;
        p.saturation = 2.0f;
        p.warmth = 1.0f;
        p.vignette_strength = 1.0f;
        captain::validate_classic_shader_preset(p);
    }

    // Out-of-range and non-finite checks for every parameter
    const float qnan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();

    auto check_bad_field = [&](auto mutator) {
        auto p = captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crisp_pixel);
        mutator(p);
        CHECK_THROWS(captain::validate_classic_shader_preset(p));
    };

    check_bad_field([](auto& p) { p.scanline_strength = -0.01f; });
    check_bad_field([](auto& p) { p.scanline_strength = 1.01f; });
    check_bad_field([&](auto& p) { p.scanline_strength = qnan; });
    check_bad_field([&](auto& p) { p.scanline_strength = inf; });

    check_bad_field([](auto& p) { p.mask_strength = -0.01f; });
    check_bad_field([](auto& p) { p.mask_strength = 1.01f; });

    check_bad_field([](auto& p) { p.curvature = -0.01f; });
    check_bad_field([](auto& p) { p.curvature = 0.51f; });

    check_bad_field([](auto& p) { p.bloom_strength = -0.01f; });
    check_bad_field([](auto& p) { p.bloom_strength = 1.01f; });

    check_bad_field([](auto& p) { p.gamma = 0.99f; });
    check_bad_field([](auto& p) { p.gamma = 3.21f; });
    check_bad_field([&](auto& p) { p.gamma = -inf; });

    check_bad_field([](auto& p) { p.saturation = -0.01f; });
    check_bad_field([](auto& p) { p.saturation = 2.01f; });

    check_bad_field([](auto& p) { p.warmth = -1.01f; });
    check_bad_field([](auto& p) { p.warmth = 1.01f; });

    check_bad_field([](auto& p) { p.vignette_strength = -0.01f; });
    check_bad_field([](auto& p) { p.vignette_strength = 1.01f; });

    // Name validation: empty, control chars, invalid UTF-8 rejected; valid Arabic/Japanese UTF-8 accepted
    check_bad_field([](auto& p) { p.name.clear(); });
    check_bad_field([](auto& p) { p.name = "bad\nname"; });
    check_bad_field([](auto& p) { p.name = std::string("bad\x7f", 4); });
    check_bad_field([](auto& p) { p.name = std::string("\xC0\xAF", 2); }); // overlong
    check_bad_field([](auto& p) { p.name = std::string("\xED\xA0\x80", 3); }); // UTF-16 surrogate
    check_bad_field([](auto& p) { p.name = std::string("\xE2\x82", 2); }); // truncated

    {
        auto p = captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crisp_pixel);
        p.name = "كلاسيكي クラシック";
        captain::validate_classic_shader_preset(p);
    }

    // Built-in preset cannot carry external_shader_path
    check_bad_field([](auto& p) { p.external_shader_path = "shaders/custom.glsl"; });
}

void test_external_shader_path_security() {
    ++g_groups;

    // Valid relative paths
    captain::validate_external_shader_path("crt.glsl");
    captain::validate_external_shader_path("shaders/crt_royal.glsl");
    captain::validate_external_shader_path("shaders\\hlsl\\retro_v2.HLSL");
    captain::validate_external_shader_path("packs/v1/my.shader.glsl");

    // Empty / oversized
    CHECK_THROWS(captain::validate_external_shader_path(""));
    CHECK_THROWS(captain::validate_external_shader_path(std::string(260, 'a') + ".glsl"));

    // Directory traversal & dot segments
    CHECK_THROWS(captain::validate_external_shader_path("../evil.glsl"));
    CHECK_THROWS(captain::validate_external_shader_path("shaders/../evil.glsl"));
    CHECK_THROWS(captain::validate_external_shader_path("shaders\\..\\evil.hlsl"));
    CHECK_THROWS(captain::validate_external_shader_path("./evil.glsl"));
    CHECK_THROWS(captain::validate_external_shader_path("shaders/./evil.glsl"));
    CHECK_THROWS(captain::validate_external_shader_path("shaders//evil.glsl"));

    // Absolute, UNC, drive letters, URI schemes, percent-encoding
    CHECK_THROWS(captain::validate_external_shader_path("/etc/passwd.glsl"));
    CHECK_THROWS(captain::validate_external_shader_path("\\windows\\system.hlsl"));
    CHECK_THROWS(captain::validate_external_shader_path("\\\\server\\share\\a.glsl"));
    CHECK_THROWS(captain::validate_external_shader_path("C:\\shaders\\a.glsl"));
    CHECK_THROWS(captain::validate_external_shader_path("C:a.glsl"));
    CHECK_THROWS(captain::validate_external_shader_path("file:///a.glsl"));
    CHECK_THROWS(captain::validate_external_shader_path("%2e%2e/a.glsl"));

    // Forbidden characters & control characters
    CHECK_THROWS(captain::validate_external_shader_path("a?b.glsl"));
    CHECK_THROWS(captain::validate_external_shader_path("a*b.glsl"));
    CHECK_THROWS(captain::validate_external_shader_path("a\"b.glsl"));
    CHECK_THROWS(captain::validate_external_shader_path("a<b.glsl"));
    CHECK_THROWS(captain::validate_external_shader_path("a>b.glsl"));
    CHECK_THROWS(captain::validate_external_shader_path("a|b.glsl"));
    CHECK_THROWS(captain::validate_external_shader_path(std::string("a\0b.glsl", 8)));
    CHECK_THROWS(captain::validate_external_shader_path("a\nb.glsl"));
    CHECK_THROWS(captain::validate_external_shader_path("a\x7f" "b.glsl"));

    // Bad extensions & dot-only stems
    CHECK_THROWS(captain::validate_external_shader_path("shaders/crt.frag"));
    CHECK_THROWS(captain::validate_external_shader_path("shaders/crt.glsl.txt"));
    CHECK_THROWS(captain::validate_external_shader_path(".glsl"));
    CHECK_THROWS(captain::validate_external_shader_path("shaders/.hlsl"));
    CHECK_THROWS(captain::validate_external_shader_path("shaders/.hidden.glsl"));
}

void test_json_serialization_and_parsing() {
    ++g_groups;

    // Round-trip every built-in preset
    for (const auto& orig : captain::list_builtin_classic_shader_presets()) {
        const std::string json = captain::serialize_classic_shader_preset_json(orig);
        const auto parsed = captain::parse_classic_shader_preset_json(json);
        CHECK(parsed.id == orig.id);
        CHECK(parsed.name == orig.name);
        CHECK_NEAR(parsed.scanline_strength, orig.scanline_strength, 1e-4f);
        CHECK_NEAR(parsed.mask_strength, orig.mask_strength, 1e-4f);
        CHECK_NEAR(parsed.curvature, orig.curvature, 1e-4f);
        CHECK_NEAR(parsed.bloom_strength, orig.bloom_strength, 1e-4f);
        CHECK_NEAR(parsed.gamma, orig.gamma, 1e-4f);
        CHECK_NEAR(parsed.saturation, orig.saturation, 1e-4f);
        CHECK_NEAR(parsed.warmth, orig.warmth, 1e-4f);
        CHECK_NEAR(parsed.vignette_strength, orig.vignette_strength, 1e-4f);
        CHECK(parsed.shader_language == orig.shader_language);
        CHECK(parsed.external_shader_path == orig.external_shader_path);
    }

    // Round-trip custom_external preset with HLSL + escaped name
    {
        captain::ClassicShaderPreset custom =
            captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::custom_external);
        custom.name = "My \"CRT\" \\ Pack";
        custom.scanline_strength = 0.25f;
        custom.warmth = -0.0f; // should normalize to 0.0
        custom.shader_language = captain::ClassicShaderLanguage::hlsl_sm4;
        custom.external_shader_path = "shaders/custom_crt.hlsl";

        const std::string json = captain::serialize_classic_shader_preset_json(custom);
        CHECK(json.find("-0.0") == std::string::npos);
        const auto parsed = captain::parse_classic_shader_preset_json(json);
        CHECK(parsed.id == captain::ClassicShaderPresetId::custom_external);
        CHECK(parsed.name == custom.name);
        CHECK(parsed.shader_language == captain::ClassicShaderLanguage::hlsl_sm4);
        CHECK(parsed.external_shader_path == "shaders/custom_crt.hlsl");
        CHECK_NEAR(parsed.scanline_strength, 0.25f, 1e-4f);
        CHECK_NEAR(parsed.warmth, 0.0f, 1e-6f);
    }

    // Partial JSON inherits built-in defaults & supports language aliases + unicode escapes
    {
        const std::string partial = R"({
            "id": "crt_scanlines",
            "name": "Retro \u0645\u0627\u062c\u062f \uD83D\uDCFA",
            "shader_language": "hlsl",
            "warmth": 0.5e0
        })";
        const auto parsed = captain::parse_classic_shader_preset_json(partial);
        const auto def = captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crt_scanlines);
        CHECK(parsed.id == captain::ClassicShaderPresetId::crt_scanlines);
        CHECK(parsed.shader_language == captain::ClassicShaderLanguage::hlsl_sm4);
        CHECK_NEAR(parsed.scanline_strength, def.scanline_strength, 1e-4f);
        CHECK_NEAR(parsed.warmth, 0.5f, 1e-4f);
        CHECK(!parsed.name.empty());
    }

    // Manifest round-trip
    {
        captain::ClassicShaderManifest manifest;
        manifest.format_version = 2;
        manifest.aspect_mode = captain::ClassicAspectMode::aspect_16_9;
        manifest.integer_scale_only = true;
        manifest.presets = captain::list_builtin_classic_shader_presets();
        captain::ClassicShaderPreset ext =
            captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::custom_external);
        ext.name = "custom_crt";
        ext.external_shader_path = "shaders/custom.glsl";
        manifest.presets.push_back(ext);
        manifest.active_preset = "custom_crt";

        const std::string json = captain::serialize_classic_shader_manifest_json(manifest);
        const auto parsed = captain::parse_classic_shader_manifest_json(json);
        CHECK(parsed.format_version == 2u);
        CHECK(parsed.active_preset == "custom_crt");
        CHECK(parsed.aspect_mode == captain::ClassicAspectMode::aspect_16_9);
        CHECK(parsed.integer_scale_only);
        CHECK(parsed.presets.size() == 6u);
        CHECK(parsed.presets.back().external_shader_path == "shaders/custom.glsl");
    }

    // Manifest defaults active_preset to first preset when omitted
    {
        const std::string json = R"({
            "presets": [
                { "id": "ntsc_warm" }
            ]
        })";
        const auto parsed = captain::parse_classic_shader_manifest_json(json);
        CHECK(parsed.format_version == 1u);
        CHECK(parsed.active_preset == "ntsc_warm");
        CHECK(parsed.aspect_mode == captain::ClassicAspectMode::aspect_4_3);
        CHECK(!parsed.integer_scale_only);
    }
}

void test_malformed_json_and_manifest_rejection() {
    ++g_groups;

    // Syntax & structural errors
    CHECK_THROWS(captain::parse_classic_shader_preset_json(""));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("   "));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("[]"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("123"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":\"crisp_pixel\"} trailing"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":\"crisp_pixel\""));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":\"crisp_pixel\",}"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":\"crisp_pixel\",\"id\":\"ntsc_warm\"}"));

    // Invalid numbers & escapes
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":\"crisp_pixel\",\"warmth\":01}"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":\"crisp_pixel\",\"warmth\":1.}"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":\"crisp_pixel\",\"warmth\":1e+}"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":\"crisp_pixel\",\"warmth\":1e999}"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":\"crisp_pixel\",\"name\":\"\\x41\"}"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":\"crisp_pixel\",\"name\":\"\\uD800\"}"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":\"crisp_pixel\",\"name\":\"\\uDC00\"}"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":\"crisp_pixel\",\"name\":\"a\nb\"}"));

    // Excessive nesting depth (>24)
    {
        std::string deep;
        for (int i = 0; i < 30; ++i) deep += "{\"a\":";
        deep += "1";
        for (int i = 0; i < 30; ++i) deep += "}";
        CHECK_THROWS(captain::parse_classic_shader_preset_json(deep));
    }

    // Missing/unknown fields & wrong types
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{}"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":123}"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":\"nonexistent\"}"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":\"crisp_pixel\",\"gamma\":\"2.2\"}"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":\"crisp_pixel\",\"name\":42}"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":\"crisp_pixel\",\"shader_language\":\"metal\"}"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json("{\"id\":\"crisp_pixel\",\"gamma\":9.9}"));
    CHECK_THROWS(captain::parse_classic_shader_preset_json(
        "{\"id\":\"custom_external\",\"external_shader_path\":\"../escape.glsl\"}"));

    // Manifest validation errors
    CHECK_THROWS(captain::parse_classic_shader_manifest_json("[]"));
    CHECK_THROWS(captain::parse_classic_shader_manifest_json("{}"));
    CHECK_THROWS(captain::parse_classic_shader_manifest_json("{\"presets\":[]}"));
    CHECK_THROWS(captain::parse_classic_shader_manifest_json(
        "{\"format_version\":0,\"presets\":[{\"id\":\"crisp_pixel\"}]}"));
    CHECK_THROWS(captain::parse_classic_shader_manifest_json(
        "{\"format_version\":1.5,\"presets\":[{\"id\":\"crisp_pixel\"}]}"));
    CHECK_THROWS(captain::parse_classic_shader_manifest_json(
        "{\"integer_scale_only\":\"yes\",\"presets\":[{\"id\":\"crisp_pixel\"}]}"));
    CHECK_THROWS(captain::parse_classic_shader_manifest_json(
        "{\"active_preset\":\"missing\",\"presets\":[{\"id\":\"crisp_pixel\"}]}"));
    CHECK_THROWS(captain::parse_classic_shader_manifest_json(
        "{\"presets\":[{\"id\":\"crisp_pixel\",\"name\":\"dup\"},{\"id\":\"ntsc_warm\",\"name\":\"dup\"}]}"));

    // Direct validate_classic_shader_manifest rejections
    {
        captain::ClassicShaderManifest bad;
        bad.format_version = 0;
        bad.presets.push_back(captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crisp_pixel));
        CHECK_THROWS(captain::validate_classic_shader_manifest(bad));
    }
    {
        captain::ClassicShaderManifest bad;
        bad.presets.clear();
        CHECK_THROWS(captain::validate_classic_shader_manifest(bad));
    }
}

void test_shader_source_emitters() {
    ++g_groups;

    const std::string glsl_vs = captain::emit_glsl_330_vertex_shader();
    CHECK(glsl_vs.find("#version 330 core") != std::string::npos);
    CHECK(glsl_vs.find("gl_Position") != std::string::npos);

    const std::string hlsl_vs = captain::emit_hlsl_sm4_vertex_shader();
    CHECK(hlsl_vs.find("SV_Position") != std::string::npos);
    CHECK(hlsl_vs.find("VSOutput main") != std::string::npos);

    const auto crt = captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crt_scanlines);
    const std::string glsl_fs = captain::emit_glsl_330_fragment_shader(crt);
    CHECK(glsl_fs.find("#version 330 core") != std::string::npos);
    CHECK(glsl_fs.find("crt_scanlines") != std::string::npos);
    CHECK(glsl_fs.find("uScanlineStrength = 0.38") != std::string::npos);

    const std::string hlsl_ps = captain::emit_hlsl_sm4_pixel_shader(crt);
    CHECK(hlsl_ps.find("cbuffer ShaderParams") != std::string::npos);
    CHECK(hlsl_ps.find("SV_Target") != std::string::npos);
    CHECK(hlsl_ps.find("crt_scanlines") != std::string::npos);

    // Invalid preset rejected by emitters
    auto bad = crt;
    bad.curvature = 0.99f;
    CHECK_THROWS(captain::emit_glsl_330_fragment_shader(bad));
    CHECK_THROWS(captain::emit_hlsl_sm4_pixel_shader(bad));
}

void test_software_postprocess_and_present_frame() {
    ++g_groups;

    // 2x2 source with distinct RGBA pixels
    const std::vector<std::uint8_t> src = {
        200, 40,  20, 255,   20, 200,  40, 128,
         40, 20, 200, 200,  220, 220, 220, 255
    };

    // Identity preset (crisp_pixel) 2x2 -> 4x4 exact nearest-neighbor copy
    {
        const auto crisp = captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crisp_pixel);
        const auto out = captain::apply_software_postprocess_rgba(src, 2, 2, 4, 4, crisp);
        CHECK(out.size() == 4u * 4u * 4u);
        // Top-left 2x2 block should match pixel (0,0) = (200,40,20,255)
        CHECK(out[0] == 200 && out[1] == 40 && out[2] == 20 && out[3] == 255);
        CHECK(out[4] == 200 && out[5] == 40 && out[6] == 20 && out[7] == 255);
        // Top-right pixel (2,0) should match pixel (1,0) = (20,200,40,128)
        CHECK(out[8] == 20 && out[9] == 200 && out[10] == 40 && out[11] == 128);
    }

    // Non-identity CRT preset modifies pixels deterministically and stays in valid bounds
    {
        const auto crt = captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crt_scanlines);
        const auto out1 = captain::apply_software_postprocess_rgba(src, 2, 2, 8, 8, crt);
        const auto out2 = captain::apply_software_postprocess_rgba(src, 2, 2, 8, 8, crt);
        CHECK(out1.size() == 8u * 8u * 4u);
        CHECK(out1 == out2);
        const auto crisp_out = captain::apply_software_postprocess_rgba(
            src, 2, 2, 8, 8, captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crisp_pixel));
        CHECK(out1 != crisp_out);
    }

    // High curvature pushes corner UV out of [0,1) -> opaque black border pixel
    {
        auto curved = captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crisp_pixel);
        curved.curvature = 0.5f;
        const std::vector<std::uint8_t> white(4u * 4u * 4u, 255u);
        const auto out = captain::apply_software_postprocess_rgba(white, 4, 4, 16, 16, curved);
        CHECK(out[0] == 0 && out[1] == 0 && out[2] == 0 && out[3] == 255);
        // Center pixel stays white
        const std::size_t center = (8u * 16u + 8u) * 4u;
        CHECK(out[center] == 255 && out[center + 1u] == 255 && out[center + 2u] == 255 && out[center + 3u] == 255);
    }

    // render_software_present_frame_rgba fills pillarbox margins with opaque black
    {
        const auto crisp = captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crisp_pixel);
        const std::vector<std::uint8_t> red(4u * 3u * 4u, 0u);
        std::vector<std::uint8_t> solid_red = red;
        for (std::size_t i = 0; i < solid_red.size(); i += 4u) {
            solid_red[i] = 240u;
            solid_red[i + 3u] = 255u;
        }
        // 16x9 window with 4:3 aspect -> content 12x9 at x=2, y=0; columns 0,1 and 14,15 are black bars
        const auto frame = captain::render_software_present_frame_rgba(
            solid_red, 4, 3, 16, 9, captain::ClassicAspectMode::aspect_4_3, false, crisp);
        CHECK(frame.size() == 16u * 9u * 4u);
        // Left pillarbox pixel (0,0)
        CHECK(frame[0] == 0 && frame[1] == 0 && frame[2] == 0 && frame[3] == 255);
        // Inside content pixel (2,0)
        const std::size_t inside = 2u * 4u;
        CHECK(frame[inside] == 240 && frame[inside + 1u] == 0 && frame[inside + 2u] == 0 && frame[inside + 3u] == 255);
        // Right pillarbox pixel (15,0)
        const std::size_t right_bar = 15u * 4u;
        CHECK(frame[right_bar] == 0 && frame[right_bar + 1u] == 0 && frame[right_bar + 2u] == 0 && frame[right_bar + 3u] == 255);
    }

    // Error handling for bad buffer / dimensions
    const auto crisp = captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crisp_pixel);
    CHECK_THROWS(captain::apply_software_postprocess_rgba(src, 0, 2, 4, 4, crisp));
    CHECK_THROWS(captain::apply_software_postprocess_rgba(src, 2, 2, 0, 4, crisp));
    CHECK_THROWS(captain::apply_software_postprocess_rgba(src, 3, 2, 4, 4, crisp)); // size mismatch
    CHECK_THROWS(captain::apply_software_postprocess_rgba(src, 9000, 1, 4, 4, crisp)); // exceeds max
}

void test_host_offline_extras() {
    ++g_groups;
    captain::ClassicHostOfflineExtras extras{};
    CHECK(extras.is_shader_passthrough());
    CHECK(extras.shader().id == captain::ClassicShaderPresetId::crisp_pixel);

    // Cycling shaders preserves 4:3/aspect neutrality while activating CRT/NTSC presets.
    extras.cycle_shader();
    CHECK(!extras.is_shader_passthrough());
    CHECK(extras.shader().id == captain::ClassicShaderPresetId::crt_scanlines);

    // Software BGRA32 CRT scanline pass darkens odd rows while keeping crisp_pixel lossless.
    std::vector<std::uint8_t> pixels(4u * 4u * 4u, 200u);
    extras.apply_shader_to_bgra32(pixels.data(), 4, 4);
    CHECK(pixels[0] >= 180u);            // even row y=0 bright
    CHECK(pixels[4u * 4u] < pixels[0]);  // odd row y=1 scanline darkened

    // Difficulty profile lookup & trilingual localization.
    CHECK(extras.set_difficulty_by_name("hard"));
    CHECK(extras.difficulty().id == captain::agy::DifficultyProfileId::hard);
    CHECK(!extras.difficulty_badge(captain::ClassicLanguage::arabic).empty());

    // Instant replay ring buffer captures frames and restores live state.
    captain::MatchRuntimeState s0{};
    s0.last_sequence = 10u;
    captain::MatchRuntimeState s1{};
    s1.last_sequence = 11u;
    extras.push_highlight_frame(s0);
    extras.push_highlight_frame(s1);
    CHECK(extras.can_instant_replay());
    captain::MatchRuntimeState live{};
    live.last_sequence = 99u;
    CHECK(extras.start_instant_replay(live));
    bool fin = false;
    const auto* r0 = extras.step_instant_replay(fin);
    CHECK(r0 != nullptr && r0->last_sequence == 10u && !fin);
    auto restored = extras.stop_instant_replay();
    CHECK(restored && restored->last_sequence == 99u);

    // Front-end shell toggles cleanly without mutating gameplay.
    captain::ClassicLanguage lang = captain::ClassicLanguage::arabic;
    extras.enable_frontend_shell(lang);
    CHECK(extras.frontend_active());
    CHECK(extras.frontend_shell().is_rtl());
    extras.close_frontend_shell();
    CHECK(!extras.frontend_active());
}

captain::MatchRuntimeState make_valid_state(
    std::uint64_t seq, std::uint8_t stage, std::uint8_t hg, std::uint8_t ag, std::uint16_t clk) {
    captain::MatchRuntimeState st{};
    st.mode = captain::MatchTimingMode::provisional_demo;
    st.demo_rng = 1u;
    st.last_sequence = seq;
    auto& field = st.session.current.field;
    field.ball_owner = 2u;
    field.ball_x = 96u;
    field.ball_y = 128u;
    field.ball_cell = captain::field_cell_at(field.ball_x, field.ball_y);
    st.session.current.clock.remaining = clk;
    st.session.score = captain::MatchScoreContext{hg, ag, 0u};
    st.session.experience.emplace();
    st.session.experience->opponent_stage = stage;
    return st;
}

void test_save_browser_8_slots_and_validation() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras{};
    captain::MatchContentIdentity id_a{};
    id_a[0] = 0xA1u;
    id_a[31] = 0x5Au;
    captain::MatchContentIdentity id_b{};
    id_b[0] = 0xB2u;
    id_b[31] = 0x99u;

    // Without --save-dir, browser opens cleanly with 8 empty slots and refuses save/load.
    auto& browser = extras.mutable_save_browser();
    CHECK(!browser.active());
    browser.toggle(extras, id_a, captain::ClassicLanguage::english);
    CHECK(browser.active());
    CHECK(browser.slots().size() == 8u);
    for (std::size_t i = 0; i < 8u; ++i) {
        CHECK(!browser.slots()[i].occupied);
        CHECK(browser.slots()[i].display_slot == i + 1u);
    }
    CHECK(!browser.no_save_dir_hint(captain::ClassicLanguage::arabic).empty());

    const auto s1 = make_valid_state(42u, 4u, 2u, 1u, 73u);
    captain::ClassicCampaignState camp1{};
    camp1.current_stage = 4u;
    CHECK(browser.save_selected(extras, s1, id_a, camp1, captain::ClassicLanguage::english) ==
          captain::ClassicSaveBrowserResult::failed);

    // Cursor wrapping & action toggling.
    browser.set_cursor(0u);
    browser.move_cursor(-1);
    CHECK(browser.cursor() == 7u);
    browser.move_cursor(1);
    CHECK(browser.cursor() == 0u);
    CHECK(browser.action() == captain::ClassicSaveBrowserAction::save);
    browser.toggle_action();
    CHECK(browser.action() == captain::ClassicSaveBrowserAction::load);
    browser.toggle_action();
    CHECK(browser.action() == captain::ClassicSaveBrowserAction::save);

    // Configure temporary --save-dir.
    const auto temp_dir = std::filesystem::temp_directory_path() / "captain_save_browser_test_tmp";
    std::error_code ec;
    std::filesystem::remove_all(temp_dir, ec);
    struct Cleanup {
        std::filesystem::path dir;
        ~Cleanup() {
            std::error_code ignored;
            std::filesystem::remove_all(dir, ignored);
        }
    } cleanup{temp_dir};

    extras.configure_save_directory(temp_dir);
    CHECK(extras.has_save_directory());
    CHECK(extras.set_difficulty_by_name("hard"));

    // Save into Slot 3 (index 2) and Slot 8 (index 7).
    browser.set_cursor(2u);
    CHECK(browser.confirm_selected(extras, const_cast<captain::MatchRuntimeState&>(s1), id_a, camp1, captain::ClassicLanguage::english) ==
          captain::ClassicSaveBrowserResult::saved);
    CHECK(browser.active()); // stays open after saving so user sees updated slot row
    const auto& slot3 = browser.selected_slot();
    CHECK(slot3.occupied);
    CHECK(slot3.has_campaign_record);
    CHECK(slot3.has_match_file);
    CHECK(slot3.header_valid);
    CHECK(slot3.identity_matches);
    CHECK(slot3.loadable);
    CHECK(slot3.display_slot == 3u);
    CHECK(slot3.match_stage == 4u);
    CHECK(slot3.home_goals && *slot3.home_goals == 2u);
    CHECK(slot3.away_goals && *slot3.away_goals == 1u);
    CHECK(slot3.clock_remaining && *slot3.clock_remaining == 73u);
    CHECK(slot3.difficulty == captain::agy::DifficultyProfileId::hard);
    CHECK(slot3.saved_timestamp_utc > 0u);
    CHECK(slot3.display_line.find(L"Stg 5") != std::wstring::npos);
    CHECK(slot3.display_line.find(L"2-1") != std::wstring::npos);
    CHECK(slot3.display_line.find(L"73") != std::wstring::npos);
    CHECK(slot3.display_line.find(L"[OK]") != std::wstring::npos);

    // Arabic RTL and Japanese formatting checks.
    const auto ar_slot3 = extras.inspect_save_slot(2u, id_a, captain::ClassicLanguage::arabic);
    CHECK(ar_slot3.loadable);
    CHECK(ar_slot3.display_line.find(L"\u200e2-1\u200e") != std::wstring::npos);
    CHECK(!browser.title_text(captain::ClassicLanguage::arabic).empty());
    CHECK(!browser.mode_badge_text(captain::ClassicLanguage::arabic).empty());
    CHECK(!browser.controls_hint_text(captain::ClassicLanguage::arabic).empty());
    const auto ar_row = browser.slot_row_text(2u, captain::ClassicLanguage::arabic);
    CHECK(!ar_row.empty() && ar_row.front() == L'\u25c4'); // RTL leading cursor on right edge under DT_RTLREADING
    const auto ja_slot3 = extras.inspect_save_slot(2u, id_a, captain::ClassicLanguage::japanese);
    CHECK(ja_slot3.loadable);
    CHECK(!browser.title_text(captain::ClassicLanguage::japanese).empty());

    // Save different state + difficulty in Slot 8 (index 7).
    CHECK(extras.set_difficulty_by_name("original"));
    const auto s2 = make_valid_state(108u, 11u, 0u, 3u, 140u);
    captain::ClassicCampaignState camp2{};
    camp2.current_stage = 11u;
    browser.set_cursor(7u);
    CHECK(browser.save_selected(extras, s2, id_a, camp2, captain::ClassicLanguage::english) ==
          captain::ClassicSaveBrowserResult::saved);

    // Load Slot 3 into live state (whose difficulty is currently original) and verify restoration.
    captain::MatchRuntimeState live = make_valid_state(999u, 0u, 0u, 0u, 10u);
    browser.set_cursor(2u);
    browser.set_action(captain::ClassicSaveBrowserAction::load);
    CHECK(browser.confirm_selected(extras, live, id_a, camp2, captain::ClassicLanguage::english) ==
          captain::ClassicSaveBrowserResult::loaded);
    CHECK(!browser.active());
    CHECK(live.last_sequence == 42u);
    CHECK(live.session.current.clock.remaining == 73u);
    CHECK(live.session.score && live.session.score->left_goals == 2u && live.session.score->right_goals == 1u);
    CHECK(extras.difficulty().id == captain::agy::DifficultyProfileId::hard);

    // Loading empty Slot 1 fails atomically without mutating live.
    browser.open(extras, id_a, captain::ClassicLanguage::english);
    browser.set_cursor(0u);
    CHECK(browser.load_selected(extras, live, id_a, captain::ClassicLanguage::english) ==
          captain::ClassicSaveBrowserResult::failed);
    CHECK(live.last_sequence == 42u);
    CHECK(browser.active());

    // Different pack identity flags MISMATCH and fails load atomically.
    const auto mismatch = extras.inspect_save_slot(2u, id_b, captain::ClassicLanguage::english);
    CHECK(mismatch.header_valid);
    CHECK(!mismatch.identity_matches);
    CHECK(!mismatch.loadable);
    CHECK(mismatch.status_tag == L"MISMATCH");
    CHECK(browser.load_selected(extras, live, id_b, captain::ClassicLanguage::english) ==
          captain::ClassicSaveBrowserResult::failed);
    CHECK(live.last_sequence == 42u);

    // Corrupting slot_2.cmjmatch is caught by header/CRC validation and rejected atomically.
    const auto slot3_file = temp_dir / "slot_2.cmjmatch";
    {
        std::fstream corrupt(slot3_file, std::ios::in | std::ios::out | std::ios::binary);
        CHECK(static_cast<bool>(corrupt));
        corrupt.seekp(13); // expected CRC byte
        char c = 0;
        corrupt.read(&c, 1);
        corrupt.seekp(13);
        c = static_cast<char>(c ^ 0xFF);
        corrupt.write(&c, 1);
    }
    const auto bad_summary = extras.inspect_save_slot(2u, id_a, captain::ClassicLanguage::english);
    CHECK(bad_summary.occupied);
    CHECK(!bad_summary.header_valid);
    CHECK(!bad_summary.loadable);
    CHECK(bad_summary.status_tag == L"BAD HDR");
    browser.set_cursor(2u);
    CHECK(browser.load_selected(extras, live, id_a, captain::ClassicLanguage::english) ==
          captain::ClassicSaveBrowserResult::failed);
    CHECK(live.last_sequence == 42u);

    // Parameterized quick_save_slot / quick_load_slot on Slot 5 (index 4).
    const auto qsave_msg = extras.quick_save_slot(4u, s2, id_a, camp2, captain::ClassicLanguage::english);
    CHECK(qsave_msg == L"Saved Slot 5");
    const auto qload_msg = extras.quick_load_slot(4u, live, id_a, captain::ClassicLanguage::english);
    CHECK(qload_msg == L"Loaded Slot 5");
    CHECK(live.last_sequence == 108u);
}

void test_post_match_campaign_summary_and_localized_slot_errors() {
    ++g_groups;

    // 1. Trilingual Post-Match Campaign 34-Stage Summary & Level-Ups (win, retry, stage 34 ending).
    captain::MatchRuntimeState state{};
    state.session.score = captain::MatchScoreContext{3u, 1u, 1u};
    state.session.experience = captain::ExperienceState{};
    state.session.experience->opponent_stage = 0u;
    state.session.experience->campaign = 0u;
    state.session.current.field.roster[9].type = 10u;
    state.session.current.field.roster[9].level = 4u;
    state.session.campaign = captain::ClassicCampaignSessionContext{};
    state.session.campaign->last_result = captain::ClassicCompletedMatchRecord{};
    state.session.campaign->last_result->finished_stage26 = 0u;
    state.session.campaign->last_result->route = captain::ClassicResultRoute::home_win_scene;
    state.session.campaign->last_result->goals = {3u, 1u};
    state.session.campaign->last_result->awarded_base = std::uint16_t{250u};
    state.session.campaign->last_result->changed_types = {10u};
    state.session.campaign->last_result->resumed_stage26 = std::uint8_t{1u};

    captain::ClassicMatchFlowState flow{};
    flow.home_goals = 3u;
    flow.away_goals = 1u;

    const auto sum_en = captain::build_classic_post_match_campaign_summary(
        state, flow, captain::ClassicLanguage::english);
    CHECK(sum_en.has_last_result);
    CHECK(sum_en.stage_advanced);
    CHECK(!sum_en.campaign_complete);
    CHECK(sum_en.stage_zero_based == 0u);
    CHECK(sum_en.next_stage_zero_based == 1u);
    CHECK(sum_en.xp_earned == 250u && sum_en.xp_is_awarded_delta);
    CHECK(sum_en.level_ups.size() == 1u && sum_en.level_ups[0].second == 4u);
    CHECK(sum_en.stage_line.find(L"1/34") != std::wstring::npos);
    CHECK(sum_en.next_stage_line.find(L"2/34") != std::wstring::npos);
    CHECK(sum_en.level_ups_line.find(L"Lv4") != std::wstring::npos);

    const auto sum_ar = captain::build_classic_post_match_campaign_summary(
        state, flow, captain::ClassicLanguage::arabic);
    CHECK(sum_ar.stage_line.find(L"\u0627\u0644\u0645\u0631\u062D\u0644\u0629") != std::wstring::npos);
    CHECK(sum_ar.xp_line.find(L"\u0627\u0644\u062E\u0628\u0631\u0629") != std::wstring::npos);
    CHECK(sum_ar.next_stage_line.find(L"\u0627\u0644\u062A\u0627\u0644\u064A") != std::wstring::npos);

    const auto sum_ja = captain::build_classic_post_match_campaign_summary(
        state, flow, captain::ClassicLanguage::japanese);
    CHECK(sum_ja.stage_line.find(L"\u30B9\u30C6\u30FC\u30B8") != std::wstring::npos);
    CHECK(sum_ja.xp_line.find(L"XP") != std::wstring::npos);
    CHECK(sum_ja.next_stage_line.find(L"\u6B21\u6226") != std::wstring::npos);

    // Loss route shows retry on current stage (Stage 16/34).
    state.session.campaign->last_result->finished_stage26 = 15u;
    state.session.campaign->last_result->route = captain::ClassicResultRoute::loss_scene;
    state.session.campaign->last_result->resumed_stage26 = std::uint8_t{15u};
    state.session.campaign->last_result->changed_types.clear();
    const auto loss_en = captain::build_classic_post_match_campaign_summary(
        state, flow, captain::ClassicLanguage::english);
    CHECK(!loss_en.stage_advanced && !loss_en.campaign_complete);
    CHECK(loss_en.next_stage_line.find(L"Retry Stage 16/34") != std::wstring::npos);

    // Stage 34 win / ending clears campaign.
    state.session.campaign->last_result->finished_stage26 = 33u;
    state.session.campaign->last_result->stage = captain::ClassicCompletedMatchStage::ending;
    state.session.campaign->last_result->route = captain::ClassicResultRoute::home_win_scene;
    const auto end_ar = captain::build_classic_post_match_campaign_summary(
        state, flow, captain::ClassicLanguage::arabic);
    CHECK(end_ar.campaign_complete);
    CHECK(end_ar.next_stage_line.find(L"34/34") != std::wstring::npos);

    // 2. Localized save-slot failure messages under unreadable/missing slot paths.
    captain::ClassicHostOfflineExtras extras;
    const auto temp_dir = std::filesystem::temp_directory_path() / "cmj_block17_localized_err_test";
    std::error_code ec;
    std::filesystem::remove_all(temp_dir, ec);
    std::filesystem::create_directories(temp_dir, ec);
    extras.configure_save_directory(temp_dir);
    std::wstring msg;
    CHECK(!extras.load_slot_with_status(99u, state, captain::MatchContentIdentity{}, captain::ClassicLanguage::arabic, msg));
    CHECK(msg != L"Invalid slot" && !msg.empty());
    CHECK(!extras.load_slot_with_status(99u, state, captain::MatchContentIdentity{}, captain::ClassicLanguage::japanese, msg));
    CHECK(msg != L"Invalid slot" && !msg.empty());
    std::filesystem::remove_all(temp_dir, ec);
}

void test_replay_theater_and_keybind_help_overlays() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    auto frame0 = make_valid_state(10u, 0u, 0u, 0u, 180u);
    auto frame1 = make_valid_state(25u, 0u, 1u, 0u, 165u); // triggers auto Goal bookmark
    auto frame2 = make_valid_state(40u, 0u, 1u, 0u, 150u);
    extras.push_highlight_frame(frame0);
    extras.push_highlight_frame(frame1);
    extras.push_highlight_frame(frame2);
    auto live = frame2;

    // 1. Open Replay Theater (F11) captures 3 frames + Start/Goal bookmarks.
    CHECK(extras.open_replay_theater(live, captain::ClassicLanguage::english));
    auto& rt = extras.mutable_replay_theater();
    CHECK(rt.active());
    CHECK(rt.total_frames() == 3u);
    CHECK(rt.current_frame() == 0u);
    CHECK(rt.bookmarks().size() == 2u);
    CHECK(rt.displayed_state() && rt.displayed_state()->last_sequence == 10u);

    // 2. Step frames, jump bookmarks, cycle speed, play/tick.
    rt.step_frame(1);
    CHECK(rt.current_frame() == 1u);
    CHECK(rt.displayed_state()->last_sequence == 25u);
    rt.step_frame(-1);
    CHECK(rt.current_frame() == 0u);
    rt.jump_bookmark_or_page(1);
    CHECK(rt.current_frame() == 1u); // Goal bookmark at index 1

    CHECK(rt.speed() == captain::agy::ReplayPlaybackSpeed::normal_1x);
    rt.cycle_speed();
    CHECK(rt.speed() == captain::agy::ReplayPlaybackSpeed::double_2x);
    rt.toggle_play();
    CHECK(rt.is_playing());
    rt.advance_tick(); // at 2x, advances 2 frames -> clamped/paused at frame 2
    CHECK(rt.current_frame() == 2u);

    // 3. Trilingual status & scrubber strings (EN / AR RTL / JA).
    CHECK(rt.title_text(captain::ClassicLanguage::arabic).find(L"F11") != std::wstring::npos);
    CHECK(rt.scrubber_line_text(captain::ClassicLanguage::arabic).find(L"\u202A") != std::wstring::npos);
    CHECK(!rt.controls_hint_text(captain::ClassicLanguage::japanese).empty());

    // 4. Export requires --save-dir, then exports clip + replay_library.json cleanly.
    captain::MatchContentIdentity id{};
    id[0] = 0xC1u;
    CHECK(!rt.export_clip(extras, id, captain::ClassicLanguage::arabic));
    CHECK(!rt.status_message().empty());

    const auto temp_dir = std::filesystem::temp_directory_path() / "cmj_block20_replay_theater_test";
    std::error_code ec;
    std::filesystem::remove_all(temp_dir, ec);
    extras.configure_save_directory(temp_dir);
    CHECK(rt.export_clip(extras, id, captain::ClassicLanguage::english));
    CHECK(std::filesystem::exists(temp_dir / "highlights" / "clip_10_40.cmjmatch"));
    CHECK(std::filesystem::exists(temp_dir / "highlights" / "replay_library.json"));
    {
        std::ifstream lib_in(temp_dir / "highlights" / "replay_library.json");
        std::string raw((std::istreambuf_iterator<char>(lib_in)), std::istreambuf_iterator<char>());
        captain::agy::ReplayLibrary parsed{};
        CHECK(captain::agy::ReplayLibrary::parse_json(raw, parsed) == captain::agy::ReplayTheaterError::ok);
        CHECK(parsed.size() == 1u && parsed.entries()[0].recording_id == "clip-10-40");
    }
    std::filesystem::remove_all(temp_dir, ec);

    // 5. Closing restores original live state cleanly.
    live.last_sequence = 99u;
    extras.open_replay_theater(live, captain::ClassicLanguage::english);
    auto restored = extras.close_replay_theater();
    CHECK(!extras.replay_theater().active());
    CHECK(restored && restored->last_sequence == 99u);

    // 6. Keybind & Quick Help Card (F1) reads active ClassicInputMap across EN/AR/JA.
    auto& help = extras.mutable_keybind_help();
    CHECK(!help.active());
    help.toggle();
    CHECK(help.active());
    auto imap = captain::rebind_classic_input(captain::default_classic_keyboard_map(), captain::ClassicPadButton::a, 'K');
    const auto rows_en = help.build_rows(&imap, captain::ClassicLanguage::english);
    const auto rows_ar = help.build_rows(&imap, captain::ClassicLanguage::arabic);
    const auto rows_ja = help.build_rows(&imap, captain::ClassicLanguage::japanese);
    CHECK(rows_en.size() == 9u && rows_ar.size() == 9u && rows_ja.size() == 9u);
    CHECK(rows_en[0].key_label.find(L"K") != std::wstring::npos);
    CHECK(help.title_text(captain::ClassicLanguage::arabic).find(L"F1") != std::wstring::npos);
    CHECK(!help.controls_hint_text(captain::ClassicLanguage::japanese).empty());
    help.close();
    CHECK(!help.active());
}

void test_keybind_rebinding_and_frontend_stage_selector() {
    ++g_groups;

    const auto temp_dir = std::filesystem::temp_directory_path() / "cmj_block22_keybinds_test";
    std::error_code ec;
    std::filesystem::remove_all(temp_dir, ec);

    captain::ClassicHostOfflineExtras extras;
    extras.configure_save_directory(temp_dir);
    auto input_map = captain::default_classic_keyboard_map();
    extras.custom_keybinds().apply_to_input_map(input_map);

    auto& help = extras.mutable_keybind_help();
    help.open();
    CHECK(help.active() && help.cursor() == 0u && !help.listening());

    // 1. Rebind Confirm (cursor 0) -> 'K' and verify atomic persistence to keybinds.json.
    help.begin_listening(captain::ClassicLanguage::english);
    CHECK(help.listening());
    CHECK(help.handle_listen_key('K', extras, input_map, captain::ClassicLanguage::english));
    CHECK(!help.listening());
    CHECK(extras.custom_keybinds().confirm_vk == 'K');
    CHECK(captain::sample_classic_pad(captain::ClassicPadSampler{}, input_map, std::vector<std::uint16_t>{'K'}).buttons.held == 0x80u);
    CHECK(std::filesystem::exists(temp_dir / "keybinds.json"));

    // 2. Reject duplicate conflict & reserved keys without clobbering existing bindings.
    help.move_cursor(1); // Cancel/Menu
    CHECK(help.cursor() == 1u);
    help.begin_listening(captain::ClassicLanguage::arabic);
    CHECK(!help.handle_listen_key('K', extras, input_map, captain::ClassicLanguage::arabic));
    CHECK(!help.listening());
    CHECK(extras.custom_keybinds().cancel_vk == 'X');
    CHECK(!help.status_message().empty());

    help.begin_listening(captain::ClassicLanguage::japanese);
    CHECK(!help.handle_listen_key(0x70u, extras, input_map, captain::ClassicLanguage::japanese)); // F1 reserved
    CHECK(extras.custom_keybinds().cancel_vk == 'X');

    // 3. Reloading a fresh ClassicHostOfflineExtras restores custom keybinds from keybinds.json.
    {
        captain::ClassicHostOfflineExtras reloaded;
        reloaded.configure_save_directory(temp_dir);
        CHECK(reloaded.custom_keybinds().confirm_vk == 'K');
        auto reloaded_map = captain::default_classic_keyboard_map();
        reloaded.custom_keybinds().apply_to_input_map(reloaded_map);
        CHECK(captain::sample_classic_pad(captain::ClassicPadSampler{}, reloaded_map, std::vector<std::uint16_t>{'K'}).buttons.held == 0x80u);
    }

    // 4. Binding Confirm to RShift (0xA1) cleanly replaces Select without transient duplicate exception.
    {
        captain::ClassicHostCustomKeybinds swap_rshift{};
        swap_rshift.confirm_vk = 0xA1u;
        swap_rshift.speed_tab_vk = 'K';
        auto m2 = captain::default_classic_keyboard_map();
        swap_rshift.apply_to_input_map(m2);
        CHECK(captain::sample_classic_pad(captain::ClassicPadSampler{}, m2, std::vector<std::uint16_t>{0xA1u}).buttons.held == 0x80u);
        CHECK(captain::sample_classic_pad(captain::ClassicPadSampler{}, m2, std::vector<std::uint16_t>{'K'}).buttons.held == 0x20u);
    }

    // 5. Reset to defaults restores Z/X/Space/Tab/T/P and persists.
    help.reset_to_defaults(extras, input_map, captain::ClassicLanguage::english);
    CHECK(extras.custom_keybinds().confirm_vk == 'Z');
    CHECK(extras.custom_keybinds().cancel_vk == 'X');
    CHECK(extras.custom_keybinds().pause_vk == 0x20u);
    CHECK(extras.custom_keybinds().speed_tab_vk == 0x09u);
    CHECK(extras.custom_keybinds().tactics_vk == 'T');
    CHECK(extras.custom_keybinds().password_vk == 'P');
    CHECK(captain::sample_classic_pad(captain::ClassicPadSampler{}, input_map, std::vector<std::uint16_t>{'Z'}).buttons.held == 0x80u);

    const auto rows_ar = help.build_rows(&input_map, &extras.custom_keybinds(), captain::ClassicLanguage::arabic);
    CHECK(rows_ar.size() == 9u && rows_ar[1].selected);
    std::filesystem::remove_all(temp_dir, ec);

    // 6. Frontend 34-stage selector + difficulty cycling + stage kickoff session setup.
    CHECK(extras.selected_campaign_stage() == 0u);
    extras.cycle_selected_campaign_stage(-1);
    CHECK(extras.selected_campaign_stage() == 33u);
    extras.cycle_selected_campaign_stage(2);
    CHECK(extras.selected_campaign_stage() == 1u);
    extras.set_selected_campaign_stage(16u);
    CHECK(extras.selected_campaign_stage() == 16u);

    const auto diff_before = extras.difficulty().id;
    extras.cycle_difficulty(1);
    CHECK(extras.difficulty().id != diff_before);

    CHECK(extras.frontend_stage_selector_line(captain::ClassicLanguage::english).find(L"17/34") != std::wstring::npos);
    CHECK(!extras.frontend_stage_selector_line(captain::ClassicLanguage::arabic).empty());
    CHECK(!extras.frontend_stage_selector_line(captain::ClassicLanguage::japanese).empty());
    CHECK(!extras.frontend_controls_line(captain::ClassicLanguage::arabic).empty());

    // Build synthetic MatchContent with fixture catalog + world_step to verify stage 1..34 jump.
    captain::ShotContent shot{};
    captain::WorldStepContent ws{};
    ws.chase_speeds.fill(10u);
    ws.stamina_curve.fill(400u);
    shot.world_step = ws;
    shot.field_players.ordinary.fill(0u);
    shot.field_players.generic_slot_offsets.fill(0u);
    shot.field_players.team_types.assign(38u, 0u);
    shot.field_players.skills.assign(1u, std::array<std::uint8_t, 31>{});
    shot.goalkeepers.ordinary.fill(0u);
    shot.goalkeepers.generic_slot_offsets.fill(0u);
    shot.goalkeepers.team_types.assign(38u, 0u);
    shot.goalkeepers.skills.assign(1u, std::array<std::uint8_t, 8>{});
    auto fixtures = std::make_shared<captain::ClassicFixtureCatalog>();
    for (std::size_t i = 0u; i < 11u; ++i) {
        fixtures->home_seeds[i] = static_cast<std::uint8_t>(i + 1u);
        fixtures->home_seeds[12u + i] = static_cast<std::uint8_t>(i + 12u);
        fixtures->home_seeds[24u + i] = static_cast<std::uint8_t>(i + 20u);
    }
    for (std::size_t i = 0u; i < 10u; ++i) {
        fixtures->home_seeds[35u + i] = static_cast<std::uint8_t>(i + 15u);
    }
    fixtures->home_seeds[11] = 0u;
    fixtures->home_seeds[23] = 2u;
    fixtures->home_seeds[45] = 1u;
    fixtures->team_records[16] = std::vector<std::uint8_t>{0x12u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 15u};
    fixtures->team_records[33] = std::vector<std::uint8_t>{0x21u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 15u};
    shot.classic_fixtures = fixtures;

    captain::MatchContent content{};
    content.data = shot;
    captain::MatchRuntimeState jumped{};
    CHECK(captain::apply_classic_frontend_stage_selection(16u, content, jumped));
    CHECK(jumped.session.phase == captain::FieldSessionPhase::goal_kickoff_pending);
    CHECK(jumped.session.experience && jumped.session.experience->opponent_stage == 16u);
    CHECK(jumped.session.experience->campaign == 2u);

    CHECK(captain::apply_classic_frontend_stage_selection(33u, content, jumped));
    CHECK(jumped.session.experience && jumped.session.experience->opponent_stage == 33u);
    CHECK(jumped.session.experience->campaign == 2u);
}

void test_stats_drawer_and_keybind_gamepad_labels() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    auto input_map = captain::default_classic_keyboard_map();
    extras.custom_keybinds().apply_to_input_map(input_map);

    // 1. All 9 rows expose trilingual gamepad/XInput hint labels across EN / AR / JA.
    for (const auto lang : {captain::ClassicLanguage::english, captain::ClassicLanguage::arabic, captain::ClassicLanguage::japanese}) {
        const auto rows = extras.keybind_help().build_rows(&input_map, &extras.custom_keybinds(), lang);
        CHECK(rows.size() == 9u);
        for (const auto& r : rows) {
            CHECK(!r.gamepad_label.empty());
        }
    }
    const auto en_rows = extras.keybind_help().build_rows(&input_map, &extras.custom_keybinds(), captain::ClassicLanguage::english);
    CHECK(en_rows[0].gamepad_label.find(L"A") != std::wstring::npos);
    CHECK(en_rows[6].gamepad_label.find(L"D-Pad") != std::wstring::npos);

    // 2. ClassicStatsDrawerOverlay toggles cleanly and summarizes stats, stamina, and campaign stage.
    auto& drawer = extras.mutable_stats_drawer();
    CHECK(!drawer.active());
    drawer.toggle();
    CHECK(drawer.active());
    drawer.close();
    CHECK(!drawer.active());
    drawer.open();
    CHECK(drawer.active());

    auto st = make_valid_state(77u, 16u, 2u, 1u, 140u);
    for (std::size_t i = 0u; i < 11u; ++i) {
        st.session.current.field.roster[i].stamina = 440u;
        st.session.current.field.roster[11u + i].stamina = 220u;
    }
    captain::ClassicMatchStats stats{};
    stats.teams[0].goals = 2u;
    stats.teams[0].shots = 5u;
    stats.teams[0].shots_on_target = 4u;
    stats.teams[0].passes_attempted = 12u;
    stats.teams[0].passes_completed = 10u;
    stats.teams[0].interceptions = 3u;
    stats.teams[0].special_moves = 2u;
    stats.teams[0].possession_ticks = 60u;
    stats.teams[1].goals = 1u;
    stats.teams[1].shots = 2u;
    stats.teams[1].shots_on_target = 1u;
    stats.teams[1].passes_attempted = 8u;
    stats.teams[1].passes_completed = 5u;
    stats.teams[1].interceptions = 4u;
    stats.teams[1].special_moves = 1u;
    stats.teams[1].possession_ticks = 40u;

    captain::ClassicMatchFlowState flow{};
    flow.original.stage = 16u;

    const auto snap_en = drawer.build_snapshot(st, stats, flow, captain::ClassicLanguage::english);
    const auto snap_ar = drawer.build_snapshot(st, stats, flow, captain::ClassicLanguage::arabic);
    const auto snap_ja = drawer.build_snapshot(st, stats, flow, captain::ClassicLanguage::japanese);
    CHECK(snap_en.home_avg_stamina == 440u && snap_en.away_avg_stamina == 220u);
    CHECK(snap_en.home_stamina_pct > snap_en.away_stamina_pct);
    CHECK(snap_en.rows.size() == 6u && snap_ar.rows.size() == 6u && snap_ja.rows.size() == 6u);
    CHECK(snap_en.rows[0].home_val == L"2" && snap_en.rows[0].away_val == L"1");
    CHECK(snap_en.rows[1].home_val == L"5/4");
    CHECK(snap_en.rows[5].home_val == L"60%" && snap_en.rows[5].away_val == L"40%");
    CHECK(snap_en.campaign_line.find(L"17/34") != std::wstring::npos);
    CHECK(snap_ar.title.find(L"F12") != std::wstring::npos);
    CHECK(!snap_ja.controls_hint.empty());
}

void test_mod_browser_and_tactics_formation_diagram() {
    ++g_groups;

    // 1. Tactics 11-player mini-pitch formation dots & Arabic RTL mirroring across 0..3.
    for (std::uint8_t f = 0u; f < 4u; ++f) {
        const auto ltr = captain::classic_formation_diagram_dots(f, false);
        const auto rtl = captain::classic_formation_diagram_dots(f, true);
        CHECK(ltr[0].slot == 0u && ltr[0].is_gk);
        CHECK(rtl[0].slot == 0u && rtl[0].is_gk);
        for (std::size_t i = 0u; i < 11u; ++i) {
            CHECK(ltr[i].slot == i && rtl[i].slot == i);
            CHECK(ltr[i].nx > 0.0f && ltr[i].nx < 1.0f);
            CHECK(ltr[i].ny > 0.0f && ltr[i].ny < 1.0f);
            CHECK_NEAR(ltr[i].nx + rtl[i].nx, 1.0f, 1e-5f);
            CHECK_NEAR(ltr[i].ny, rtl[i].ny, 1e-5f);
        }
        CHECK(!captain::classic_formation_code_label(f).empty());
    }
    CHECK(captain::classic_formation_code_label(0u) == L"4-4-2");
    CHECK(captain::classic_formation_code_label(1u) == L"4-3-3");
    CHECK(captain::classic_formation_code_label(2u) == L"3-5-2");
    CHECK(captain::classic_formation_code_label(3u) == L"3-4-3");

    // 2. ClassicModBrowserOverlay scans --save-dir/../mods and parses manifest + layers cleanly.
    const auto base = std::filesystem::temp_directory_path() / "cmj_block26_mod_browser_test";
    std::error_code ec;
    std::filesystem::remove_all(base, ec);
    const auto save_dir = base / "saves";
    const auto mods_dir = base / "mods";
    const auto pack_dir = mods_dir / "test_pack";
    std::filesystem::create_directories(save_dir, ec);
    std::filesystem::create_directories(pack_dir, ec);
    {
        std::ofstream mf(pack_dir / "manifest.json", std::ios::binary);
        mf << "{\n"
           << "  \"schema_version\": 1,\n"
           << "  \"pack_id\": \"aaa_test_mod_pack\",\n"
           << "  \"version\": \"1.0.0\",\n"
           << "  \"target_engine_api\": \"1.0.0\",\n"
           << "  \"title\": {\"en\": \"Test Mod\", \"ar\": \"\\u062A\\u0639\\u062F\\u064A\\u0644\", \"ja\": \"\\u30C6\\u30B9\\u30C8\"},\n"
           << "  \"author\": \"QA\",\n"
           << "  \"license\": \"MIT\",\n"
           << "  \"layers\": {\"shader\": \"shader.json\"}\n"
           << "}\n";
    }
    {
        std::ofstream sf(pack_dir / "scripts.json", std::ios::binary);
        sf << "{\"scripts\":[]}\n";
    }

    captain::ClassicHostOfflineExtras extras;
    extras.configure_save_directory(save_dir);
    auto& mb = extras.mutable_mod_browser();
    CHECK(!mb.active());
    mb.open(extras, {}, captain::ClassicLanguage::english);
    CHECK(mb.active());
    CHECK(!mb.entries().empty());

    bool found_test_pack = false;
    for (std::size_t idx = 0u; idx < mb.entries().size(); ++idx) {
        if (mb.entries()[idx].pack_id == "aaa_test_mod_pack") {
            found_test_pack = true;
            const auto& e = mb.entries()[idx];
            CHECK(e.version == "1.0.0");
            CHECK(std::find(e.layers.begin(), e.layers.end(), "Shader") != e.layers.end());
            CHECK(std::find(e.layers.begin(), e.layers.end(), "Scripts") != e.layers.end());
            CHECK(mb.format_entry_line(idx, "aaa_test_mod_pack", captain::ClassicLanguage::english).find(L"[ACTIVE]") != std::wstring::npos);
            CHECK(!mb.format_entry_line(idx, "aaa_test_mod_pack", captain::ClassicLanguage::arabic).empty());
            CHECK(!mb.format_layers_line(e, captain::ClassicLanguage::japanese).empty());
        }
    }
    CHECK(found_test_pack);
    mb.move_cursor(1);
    mb.move_cursor(-1);
    CHECK(mb.selected_entry() != nullptr);
    CHECK(!mb.title_text(captain::ClassicLanguage::arabic).empty());
    CHECK(!mb.controls_hint_text(captain::ClassicLanguage::japanese).empty());
    CHECK(!mb.empty_hint_text(captain::ClassicLanguage::arabic).empty());
    mb.close();
    CHECK(!mb.active());

    std::filesystem::remove_all(base, ec);
}

void test_settings_card_audio_persistence_and_replay_clip_meta() {
    ++g_groups;

    // 1. Audio settings JSON serialization, validation, and atomic persistence across restarts.
    captain::ClassicHostAudioSettings cfg{};
    cfg.bgm_volume_percent = 60;
    cfg.sfx_volume_percent = 80;
    cfg.muted = true;
    cfg.auto_replay_on_goal = true;
    const auto json = cfg.serialize_json();
    captain::ClassicHostAudioSettings parsed{};
    CHECK(captain::ClassicHostAudioSettings::parse_json(json, parsed));
    CHECK(parsed.bgm_volume_percent == 60);
    CHECK(parsed.sfx_volume_percent == 80);
    CHECK(parsed.muted == true);
    CHECK(parsed.auto_replay_on_goal == true);

    captain::ClassicHostAudioSettings bad{};
    CHECK(!captain::ClassicHostAudioSettings::parse_json("{\"bgm_volume_percent\": 150, \"sfx_volume_percent\": 50, \"muted\": false, \"auto_replay_on_goal\": false}", bad));
    CHECK(!captain::ClassicHostAudioSettings::parse_json("{\"bgm_volume_percent\": 50}", bad));

    const auto base = std::filesystem::temp_directory_path() / "cmj_block29_settings_test";
    std::error_code ec;
    std::filesystem::remove_all(base, ec);
    std::filesystem::create_directories(base, ec);

    {
        captain::ClassicHostOfflineExtras extras;
        extras.configure_save_directory(base);
        captain::ClassicAudioMixer mixer;
        mixer.set_headless_silent(true);
        auto lang = captain::ClassicLanguage::english;
        auto& scard = extras.mutable_settings_card();
        scard.open();
        CHECK(scard.active());

        // Row 0: BGM volume -> decrement twice -> 80%
        scard.set_cursor(0u);
        CHECK(scard.adjust_or_activate(-1, extras, mixer, lang));
        CHECK(scard.adjust_or_activate(-1, extras, mixer, lang));
        CHECK_NEAR(mixer.bgm_volume(), 0.8f, 1e-4f);

        // Row 1: SFX volume -> decrement once -> 90%
        scard.set_cursor(1u);
        CHECK(scard.adjust_or_activate(-1, extras, mixer, lang));
        CHECK_NEAR(mixer.sfx_volume(), 0.9f, 1e-4f);

        // Row 2: Mute -> toggle ON, then OFF for chime test
        scard.set_cursor(2u);
        CHECK(scard.adjust_or_activate(0, extras, mixer, lang));
        CHECK(mixer.is_muted());
        CHECK(scard.adjust_or_activate(0, extras, mixer, lang));
        CHECK(!mixer.is_muted());

        // Row 3: Auto-replay on goal -> ON
        scard.set_cursor(3u);
        CHECK(scard.adjust_or_activate(0, extras, mixer, lang));
        CHECK(extras.audio_settings().auto_replay_on_goal);

        // Row 4..6: Language -> Arabic, Shader -> cycle, Difficulty -> cycle
        scard.set_cursor(4u);
        CHECK(scard.adjust_or_activate(1, extras, mixer, lang));
        CHECK(lang == captain::ClassicLanguage::arabic);
        scard.set_cursor(5u);
        CHECK(scard.adjust_or_activate(1, extras, mixer, lang));
        CHECK(!extras.is_shader_passthrough());
        scard.set_cursor(6u);
        CHECK(scard.adjust_or_activate(1, extras, mixer, lang));
        CHECK(extras.difficulty().id == captain::agy::DifficultyProfileId::story);

        // Row 7: Test Audio Chime fires SFX & localized status
        scard.set_cursor(7u);
        CHECK(scard.adjust_or_activate(0, extras, mixer, lang));
        CHECK(mixer.active_sfx_count() >= 1u);
        CHECK(!scard.status_message().empty());

        const auto rows_ar = scard.build_rows(extras, mixer, captain::ClassicLanguage::arabic);
        const auto rows_ja = scard.build_rows(extras, mixer, captain::ClassicLanguage::japanese);
        CHECK(rows_ar.size() == captain::ClassicSettingsOverlay::kRowCount);
        CHECK(rows_ja.size() == captain::ClassicSettingsOverlay::kRowCount);
        CHECK(rows_ar[0].value.find(L"80%") != std::wstring::npos);
        CHECK(rows_ja[1].value.find(L"90%") != std::wstring::npos);
        CHECK(!scard.title_text(captain::ClassicLanguage::arabic).empty());
        CHECK(!scard.controls_hint_text(captain::ClassicLanguage::japanese).empty());
        scard.close();
        CHECK(!scard.active());
    }

    // Reload from same --save-dir into a fresh extras + mixer
    {
        captain::ClassicHostOfflineExtras reloaded;
        reloaded.configure_save_directory(base);
        captain::ClassicAudioMixer mixer2;
        reloaded.audio_settings().apply_to_audio_mixer(mixer2);
        CHECK(reloaded.audio_settings().bgm_volume_percent == 80);
        CHECK(reloaded.audio_settings().sfx_volume_percent == 90);
        CHECK(!reloaded.audio_settings().muted);
        CHECK(reloaded.audio_settings().auto_replay_on_goal);
        CHECK_NEAR(mixer2.bgm_volume(), 0.8f, 1e-4f);
        CHECK_NEAR(mixer2.sfx_volume(), 0.9f, 1e-4f);
    }

    // 2. Highlight clip slot metadata (Kickoff / Goal / Halftime) & auto_replay_on_goal trigger.
    captain::MatchRuntimeState f0{};
    f0.last_sequence = 10u;
    f0.session.score = captain::MatchScoreContext{0u, 0u, 0u};
    f0.session.current.clock.remaining = 120u;

    captain::MatchRuntimeState f1 = f0;
    f1.last_sequence = 25u;
    f1.session.score = captain::MatchScoreContext{1u, 0u, 0u};
    f1.session.current.clock.remaining = 95u;

    captain::MatchRuntimeState f2 = f1;
    f2.last_sequence = 40u;
    f2.session.phase = captain::FieldSessionPhase::observed_period_display;
    f2.session.current.clock.remaining = 0u;

    captain::ClassicHostOfflineExtras rt_extras;
    rt_extras.push_highlight_frame(f0, 1733369400ull);
    rt_extras.push_highlight_frame(f1, 1733369460ull);
    // auto_replay_on_goal defaults to false -> must NOT trigger unexpectedly.
    CHECK(!rt_extras.observe_goal_for_auto_replay(f0, f1, captain::ClassicLanguage::english));
    CHECK(!rt_extras.replay_theater().active());

    // Enabling auto_replay_on_goal opens Replay Theater directly on a live goal!
    rt_extras.mutable_audio_settings().auto_replay_on_goal = true;
    CHECK(rt_extras.observe_goal_for_auto_replay(f0, f1, captain::ClassicLanguage::arabic));
    CHECK(rt_extras.replay_theater().active());
    CHECK(rt_extras.replay_theater().is_playing());
    CHECK(rt_extras.replay_theater().clip_slots().size() >= 2u);
    CHECK(rt_extras.replay_theater().clip_slots()[0].tag == captain::HighlightClipSlotMeta::Tag::kickoff);
    CHECK(rt_extras.replay_theater().clip_slots()[1].tag == captain::HighlightClipSlotMeta::Tag::goal);

    const auto meta_en = rt_extras.replay_theater().clip_meta_line_text(captain::ClassicLanguage::english, true);
    const auto meta_ar = rt_extras.replay_theater().clip_meta_line_text(captain::ClassicLanguage::arabic, true);
    const auto meta_ja = rt_extras.replay_theater().clip_meta_line_text(captain::ClassicLanguage::japanese, true);
    CHECK(meta_en.find(L"2024-12-05") != std::wstring::npos);
    CHECK(meta_en.find(L"Auto-Goal: ON") != std::wstring::npos);
    CHECK(!meta_ar.empty() && !meta_ja.empty());
    (void)rt_extras.close_replay_theater();

    // Halftime clip metadata check via open_from_frames
    rt_extras.push_highlight_frame(f2, 1733369520ull);
    CHECK(rt_extras.open_replay_theater(f2, captain::ClassicLanguage::english));
    CHECK(rt_extras.replay_theater().clip_slots().size() == 3u);
    CHECK(rt_extras.replay_theater().clip_slots()[2].tag == captain::HighlightClipSlotMeta::Tag::halftime);
    (void)rt_extras.close_replay_theater();

    std::filesystem::remove_all(base, ec);
}

void test_duel_action_overlay_and_34stage_campaign_loop() {
    ++g_groups;

    // 1. ClassicDuelActionOverlay across live phases, --duel-preview, goal celebration, and Arabic RTL mirroring.
    captain::ClassicHostOfflineExtras extras;
    captain::ClassicHostStoryController story;
    captain::MatchRuntimeState state{};
    state.session.phase = captain::FieldSessionPhase::control_ready;
    state.session.current.field.side = 0u;
    state.session.current.field.ball_owner = 10u;
    state.session.current.field.roster[10] = {10u, 14u, 720u};
    state.session.current.field.roster[11] = {1u, 12u, 640u};
    state.session.current.field.roster[12] = {18u, 11u, 510u};

    CHECK(!extras.duel_overlay().build_snapshot(state, captain::ClassicLanguage::english).active);
    extras.mutable_duel_overlay().set_preview_enabled(true);
    const auto prev_en = extras.duel_overlay().build_snapshot(state, captain::ClassicLanguage::english);
    const auto prev_ar = extras.duel_overlay().build_snapshot(state, captain::ClassicLanguage::arabic);
    const auto prev_ja = extras.duel_overlay().build_snapshot(state, captain::ClassicLanguage::japanese);
    CHECK(prev_en.active && prev_ar.active && prev_ja.active);
    CHECK(prev_en.is_special_move && !prev_en.special_move_badge.empty());
    CHECK(!prev_en.right_to_left && prev_ar.right_to_left && !prev_ja.right_to_left);
    CHECK(prev_en.display_left.is_attacker && !prev_en.display_left.mirror_horizontal);
    CHECK(!prev_en.display_right.is_attacker && prev_en.display_right.mirror_horizontal);
    // In Arabic RTL, active attacker stands on the leading right edge and mirrors inward (mirror_horizontal == true).
    CHECK(prev_ar.display_right.is_attacker && prev_ar.display_right.mirror_horizontal);
    CHECK(!prev_ar.display_left.is_attacker && !prev_ar.display_left.mirror_horizontal);
    CHECK(prev_ar.display_right.lv_label.find(L"14") != std::wstring::npos);

    const auto surf_l = story.render_portrait_surface(prev_ar.display_left.portrait, captain::ClassicPixelFormat::bgra8888, 2, nullptr);
    const auto surf_r = story.render_portrait_surface(prev_ar.display_right.portrait, captain::ClassicPixelFormat::bgra8888, 2, nullptr);
    CHECK(!surf_l.empty() && !surf_r.empty() && surf_l.width == 48 && surf_r.width == 48);

    // Live field encounter + special move + goal celebration header.
    extras.mutable_duel_overlay().set_preview_enabled(false);
    state.session.phase = captain::FieldSessionPhase::field_contact_compared;
    state.session.recovery = captain::RecoveryContext{};
    state.session.recovery->opposing_player = 12u;
    state.session.recovery->attack_subtype = 64u;
    state.session.action = captain::ActionContext{};
    state.session.action->action = 0u;
    state.session.action->power = 240u;
    state.session.area_contact = captain::AreaContactContext{};
    state.session.area_contact->defender_power = 160u;
    const auto clash = extras.duel_overlay().build_snapshot(state, captain::ClassicLanguage::english);
    CHECK(clash.active && clash.is_special_move && !clash.is_keeper_duel);
    CHECK(clash.display_left.slot_id == 10u && clash.display_right.slot_id == 12u);
    CHECK(clash.left_power_pct == 60u);

    state.session.phase = captain::FieldSessionPhase::goal_celebration_pending;
    const auto goal_ja = extras.duel_overlay().build_snapshot(state, captain::ClassicLanguage::japanese);
    CHECK(goal_ja.active && goal_ja.goal_celebration && !goal_ja.goal_header.empty());

    // 2. ClassicCampaignLoopController JSON persistence, CMJPWD01 generation, and 34-stage loop.
    const auto base = std::filesystem::temp_directory_path() / "cmj_block30_campaign_loop_test";
    std::error_code ec;
    std::filesystem::remove_all(base, ec);
    std::filesystem::create_directories(base, ec);

    captain::ClassicOriginalPasswordContent pwd{};
    for (unsigned i = 0; i < 64u; ++i) {
        pwd.level_thresholds[i] = static_cast<std::uint16_t>(100u * i);
        pwd.permutation[i] = static_cast<std::uint8_t>((7u * i + 3u) % 64u);
    }
    pwd.encoder_adjacent_cap_word = 6400u;
    pwd.checksum_bias = 0x555u;
    pwd.mode_threshold = 1u;
    pwd.restored_mode = 5u;
    pwd.confirmation_marker = 64u;
    for (unsigned i = 0; i < 18u; ++i) {
        pwd.packed_offsets[i] = static_cast<std::uint8_t>((6u * i) / 8u);
        pwd.caret_positions[i] = static_cast<std::uint8_t>(10u * i);
        pwd.output_positions[i] = static_cast<std::uint8_t>(200u - 2u * i);
    }
    pwd.movement_raw.fill(1u);
    pwd.movement_raw[0] = 0u;

    captain::ShotContent shot{};
    auto prog = std::make_shared<captain::ClassicProgressionContent>();
    for (unsigned i = 0; i < 64u; ++i) prog->levels.thresholds[i] = static_cast<std::uint16_t>(100u * i);
    for (std::size_t row = 0; row < 3u; ++row)
        for (std::size_t s = 0; s < 10u; ++s)
            prog->xp_remaps.source_slots[row][s] = static_cast<std::uint8_t>(s);
    for (std::uint8_t st = 0; st < 34u; ++st)
        prog->campaign_by_stage[st] = st >= 16u ? std::uint8_t{2} : (st >= 6u && st < 12u ? std::uint8_t{1} : std::uint8_t{0});
    shot.classic_progression = prog;
    captain::ExperienceContent xp_content{};
    xp_content.campaign_offsets = {0u, 35u, 35u};
    xp_content.player_mappings.fill(0xFFu);
    for (std::uint8_t type = 1u; type <= 34u; ++type) {
        xp_content.player_mappings[type] = static_cast<std::uint8_t>((type - 1u) % 10u);
        xp_content.player_mappings[35u + type] = static_cast<std::uint8_t>((34u - type) % 10u);
    }
    shot.experience = xp_content;
    auto fixtures = std::make_shared<captain::ClassicFixtureCatalog>();
    for (std::size_t i = 0; i < 11u; ++i) {
        fixtures->home_seeds[i] = static_cast<std::uint8_t>(i + 1u);
        fixtures->home_seeds[12u + i] = static_cast<std::uint8_t>(i + 12u);
        fixtures->home_seeds[24u + i] = static_cast<std::uint8_t>(i + 23u);
    }
    fixtures->home_seeds[11] = 0u;
    fixtures->home_seeds[23] = 2u;
    fixtures->home_seeds[45] = 1u;
    for (std::size_t i = 0; i < 10u; ++i) fixtures->home_seeds[35u + i] = static_cast<std::uint8_t>(15u + i);
    for (std::size_t st = 0; st < 34u; ++st) fixtures->team_records[st] = std::vector<std::uint8_t>{0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 15u};
    shot.classic_fixtures = fixtures;
    shot.world_step = captain::WorldStepContent{};
    shot.field_players.team_types.assign(64u, 10u);
    shot.goalkeepers.team_types.assign(32u, 1u);
    captain::MatchContent content{};
    content.data = shot;

    captain::ClassicCampaignLoopController::ProgressRecord bad_rec{};
    CHECK(!captain::ClassicCampaignLoopController::ProgressRecord::parse_json("{\"version\":1,\"current_stage\":99}", bad_rec));
    CHECK(!captain::ClassicCampaignLoopController::ProgressRecord::parse_json("{\"version\":1,\"current_stage\":0,\"highest_unlocked_stage\":0,\"completed\":false,\"total_matches_played\":0,\"total_wins\":0,\"retries\":0,\"home_formation\":0,\"difficulty\":\"original\",\"player_levels\":[5]}", bad_rec));

    {
        captain::ClassicHostOfflineExtras camp_extras;
        camp_extras.configure_save_directory(base);
        CHECK(camp_extras.difficulty().id == captain::agy::DifficultyProfileId::original);

        camp_extras.mutable_campaign_loop().open_pre_match_intro(0u, camp_extras.difficulty().id, camp_extras.save_directory());
        CHECK(camp_extras.campaign_loop().intro_active());
        const auto intro_ar = camp_extras.campaign_loop().build_intro_view(captain::ClassicLanguage::arabic, camp_extras.difficulty().id);
        const auto intro_ja = camp_extras.campaign_loop().build_intro_view(captain::ClassicLanguage::japanese, camp_extras.difficulty().id);
        CHECK(intro_ar.active && intro_ar.right_to_left && intro_ar.rival_team_id == 3u);
        CHECK(!intro_ja.stage_cup_line.empty() && !intro_ja.rival_line.empty());

        camp_extras.mutable_campaign_loop().dismiss_intro_start_match();
        CHECK(!camp_extras.campaign_loop().intro_active());

        // Simulate Stage 1 home win reaching match_result_pending -> CMJPWD01 + atomic save.
        captain::MatchRuntimeState fin{};
        fin.demo_rng = 0x12345678u;
        fin.session.phase = captain::FieldSessionPhase::match_result_pending;
        fin.session.score = captain::MatchScoreContext{2u, 0u, 1u};
        fin.session.experience = captain::ExperienceState{};
        fin.session.experience->opponent_stage = 0u;
        fin.session.experience->campaign = 0u;
        fin.session.experience->totals[0] = 350u;
        fin.session.current.field.roster[10] = {10u, 3u, 500u};
        fin.session.campaign = captain::ClassicCampaignSessionContext{};
        fin.session.campaign->last_result = captain::ClassicCompletedMatchRecord{};
        fin.session.campaign->last_result->finished_stage26 = 0u;
        fin.session.campaign->last_result->goals = {2u, 0u};
        fin.session.campaign->last_result->route = captain::ClassicResultRoute::home_win_scene;
        fin.session.campaign->last_result->resumed_stage26 = std::uint8_t{1u};

        captain::ClassicMatchFlowState flow{};
        flow.stage = captain::ClassicMatchFlowStage::finished;
        flow.original.stage = 0u;
        flow.home_goals = 2u;
        flow.away_goals = 0u;
        flow.result_route = captain::ClassicResultRoute::home_win_scene;

        camp_extras.mutable_campaign_loop().observe_match_state(
            fin, flow, content, pwd, camp_extras.difficulty().id, camp_extras.save_directory());
        CHECK(camp_extras.campaign_loop().post_match_active());
        CHECK(camp_extras.campaign_loop().progress().campaign.current_stage == 1u);
        CHECK(camp_extras.campaign_loop().progress().total_wins == 1u);
        CHECK(!camp_extras.campaign_loop().cached_continue_password().empty());
        CHECK(std::filesystem::exists(base / "campaign_progress.json"));

        const auto post_ar = camp_extras.campaign_loop().build_post_match_view(fin, flow, captain::ClassicLanguage::arabic);
        CHECK(post_ar.can_advance && !post_ar.continue_password_line.empty());
        CHECK(post_ar.advance_hint_line.find(L"2") != std::wstring::npos);

        // One-key advance to Stage 2 (index 1) opens Stage 2 Pre-Match Intro!
        CHECK(camp_extras.mutable_campaign_loop().advance_from_post_match(
            fin, content, pwd, camp_extras.difficulty().id, camp_extras.save_directory(), flow.result_route));
        CHECK(camp_extras.campaign_loop().intro_active());
        CHECK(fin.session.experience && fin.session.experience->opponent_stage == 1u);

        // Stage 34 (index 33) clear marks campaign_complete and stops advancing.
        fin.session.phase = captain::FieldSessionPhase::match_result_pending;
        fin.session.experience->opponent_stage = 33u;
        fin.session.campaign->last_result->finished_stage26 = 33u;
        fin.session.campaign->last_result->stage = captain::ClassicCompletedMatchStage::ending;
        fin.session.campaign->last_result->resumed_stage26.reset();
        camp_extras.mutable_campaign_loop().observe_match_state(
            fin, flow, content, pwd, camp_extras.difficulty().id, camp_extras.save_directory());
        CHECK(camp_extras.campaign_loop().progress().campaign.completed);
        CHECK(!camp_extras.mutable_campaign_loop().advance_from_post_match(
            fin, content, pwd, camp_extras.difficulty().id, camp_extras.save_directory(), flow.result_route));
    }

    // Reloading from --save-dir restores persisted campaign_progress.json atomically.
    {
        captain::ClassicHostOfflineExtras reloaded;
        reloaded.configure_save_directory(base);
        CHECK(reloaded.campaign_loop().progress().campaign.completed);
        CHECK(reloaded.campaign_loop().progress().campaign.current_stage == 33u);
        CHECK(reloaded.campaign_loop().progress().total_wins == 2u);
        CHECK(reloaded.selected_campaign_stage() == 33u);
    }

    std::filesystem::remove_all(base, ec);
}

void test_block34_live_playtest_polish() {
    ++g_groups;
    captain::ClassicHostOfflineExtras extras;

    // 1. Low-Guts threshold & preview override across EN / AR / JA.
    const auto normal_sd = extras.stamina_display(180u, captain::ClassicLanguage::english);
    CHECK(!normal_sd.low_guts);
    CHECK(normal_sd.warning_badge.empty());
    CHECK(normal_sd.stamina == 180u);

    const auto low_sd_ar = extras.stamina_display(99u, captain::ClassicLanguage::arabic);
    CHECK(low_sd_ar.low_guts);
    CHECK(!low_sd_ar.warning_badge.empty());

    extras.set_preview_low_guts(true);
    const auto preview_sd_ja = extras.stamina_display(400u, captain::ClassicLanguage::japanese);
    CHECK(preview_sd_ja.low_guts);
    CHECK(preview_sd_ja.stamina == 64u);
    CHECK(!preview_sd_ja.warning_badge.empty());
    extras.set_preview_low_guts(false);

    // 2. Focus-loss pause banner texts & toggle.
    CHECK(!extras.focus_loss_paused());
    extras.set_focus_loss_paused(true);
    CHECK(extras.focus_loss_paused());
    const auto [ft_en, fh_en] = captain::ClassicHostOfflineExtras::focus_loss_pause_texts(captain::ClassicLanguage::english);
    const auto [ft_ar, fh_ar] = captain::ClassicHostOfflineExtras::focus_loss_pause_texts(captain::ClassicLanguage::arabic);
    const auto [ft_ja, fh_ja] = captain::ClassicHostOfflineExtras::focus_loss_pause_texts(captain::ClassicLanguage::japanese);
    CHECK(!ft_en.empty() && !fh_en.empty());
    CHECK(!ft_ar.empty() && !fh_ar.empty() && ft_ar != ft_en);
    CHECK(!ft_ja.empty() && !fh_ja.empty() && ft_ja != ft_en);
    extras.set_focus_loss_paused(false);

    // 3. Pass-target highlight indicator (live candidate view + preview hook).
    captain::MatchRuntimeState state{};
    state.session.phase = captain::FieldSessionPhase::ordinary_human_pass_target;
    state.session.current.field.ball_owner = 10u;
    state.session.current.field.roster[7].type = 7u;
    state.session.current.field.motion[captain::field_motion_index(7u)] = {140u << 8u, 118u << 8u};
    state.target_chooser = captain::MatchTargetChooser{1u};
    state.session.ordinary_pass_candidates.emplace();
    state.session.ordinary_pass_candidates->candidates.allied_count = 3u;
    state.session.ordinary_pass_candidates->candidates.ids = {4u, 7u, 9u};
    const auto hl_live = extras.pass_target_highlight(state, captain::ClassicLanguage::arabic);
    CHECK(hl_live.active);
    CHECK(hl_live.right_to_left);
    CHECK(hl_live.slot_id == 7u);
    CHECK(hl_live.world_x_8_8 == (140u << 8u));
    CHECK(hl_live.world_y_8_8 == (118u << 8u));
    CHECK(!hl_live.receiver_badge.empty());

    captain::MatchRuntimeState idle_state{};
    CHECK(!extras.pass_target_highlight(idle_state, captain::ClassicLanguage::english).active);
    extras.set_preview_pass_target(true);
    const auto hl_prev = extras.pass_target_highlight(idle_state, captain::ClassicLanguage::english);
    CHECK(hl_prev.active);
    CHECK(!hl_prev.receiver_badge.empty());
    extras.set_preview_pass_target(false);

    // 4. Shared gamepad navigation tracker edge + directional repeat + reset.
    auto& nav = extras.gamepad_nav();
    CHECK(nav.update(captain::gp_down | captain::gp_confirm, 1000u) == (captain::gp_down | captain::gp_confirm));
    CHECK(nav.update(captain::gp_down | captain::gp_confirm, 1100u) == 0u);
    CHECK(nav.update(captain::gp_down, 1320u) == captain::gp_down);
    CHECK(nav.update(captain::gp_down, 1360u) == 0u);
    CHECK(nav.update(captain::gp_down, 1415u) == captain::gp_down);
    nav.reset();
    CHECK(nav.update(captain::gp_cancel, 1500u) == captain::gp_cancel);
}

void test_block36_match_atmosphere_and_hud_polish() {
    ++g_groups;
    captain::ClassicHostOfflineExtras extras;
    captain::MatchRuntimeState state{};
    state.session.current.clock.remaining = 180u;
    state.session.score = captain::MatchScoreContext{2u, 1u, 0u};
    captain::ClassicMatchFlowState flow{};
    flow.stage = captain::ClassicMatchFlowStage::playing;
    flow.period = captain::ClassicMatchPeriod::first_half;

    // 1. Default kickoff: no period banner, no urgent clock, no goal flash.
    CHECK(!extras.build_period_banner(state, flow, captain::ClassicLanguage::english).active);
    const auto hud_normal = extras.build_clock_hud(state, flow, captain::ClassicLanguage::arabic);
    CHECK(!hud_normal.urgent && !hud_normal.added_or_ot && !hud_normal.shootout);
    CHECK(hud_normal.badge_label.empty());
    CHECK(!extras.goal_fx().active());

    // 2. Urgent final 15 seconds & extra time / penalty shootout clock badges.
    state.session.current.clock.remaining = 14u;
    const auto hud_urgent = extras.build_clock_hud(state, flow, captain::ClassicLanguage::arabic);
    CHECK(hud_urgent.urgent);
    CHECK(hud_urgent.remaining == 14u);
    CHECK(!hud_urgent.badge_label.empty());

    extras.set_preview_urgent_clock(true);
    state.session.current.clock.remaining = 180u;
    const auto hud_prev = extras.build_clock_hud(state, flow, captain::ClassicLanguage::japanese);
    CHECK(hud_prev.urgent && hud_prev.remaining == 12u && !hud_prev.badge_label.empty());
    extras.set_preview_urgent_clock(false);

    flow.stage = captain::ClassicMatchFlowStage::penalties;
    const auto hud_pk = extras.build_clock_hud(state, flow, captain::ClassicLanguage::arabic);
    CHECK(hud_pk.shootout && !hud_pk.badge_label.empty());

    // 3. Period banners across Halftime, Extra Time, PK Shootout, Full Time & preview flag.
    const auto pk_banner = extras.build_period_banner(state, flow, captain::ClassicLanguage::arabic);
    CHECK(pk_banner.active && pk_banner.is_shootout && pk_banner.right_to_left);
    CHECK(!pk_banner.period_title.empty() && !pk_banner.score_line.empty() && !pk_banner.continue_hint.empty());

    flow.stage = captain::ClassicMatchFlowStage::interval;
    flow.period = captain::ClassicMatchPeriod::extra_first_half;
    const auto et_banner = extras.build_period_banner(state, flow, captain::ClassicLanguage::japanese);
    CHECK(et_banner.active && et_banner.is_extra_time && !et_banner.right_to_left);

    flow.stage = captain::ClassicMatchFlowStage::finished;
    const auto ft_banner = extras.build_period_banner(state, flow, captain::ClassicLanguage::english);
    CHECK(ft_banner.active && ft_banner.is_full_time);

    flow.stage = captain::ClassicMatchFlowStage::playing;
    extras.set_preview_period_banner(true);
    CHECK(extras.build_period_banner(state, flow, captain::ClassicLanguage::english).active);
    extras.set_preview_period_banner(false);

    // 4. Goal-scored frame flash & pulse decay + preview mode.
    auto& fx = extras.goal_fx();
    fx.observe(captain::FieldSessionPhase::kickoff_control_pending,
               captain::FieldSessionPhase::goal_celebration_pending,
               1u, 1u, 2u, 1u);
    CHECK(fx.active());
    CHECK(fx.ticks_remaining() == captain::ClassicGoalAtmosphereFx::kDefaultFlashTicks);
    for (unsigned i = 0; i < captain::ClassicGoalAtmosphereFx::kDefaultFlashTicks; ++i) {
        fx.tick();
    }
    CHECK(!fx.active());

    fx.set_preview(true);
    CHECK(fx.active());
    fx.tick();
    CHECK(fx.active());
    fx.clear();
    CHECK(!fx.active());
}

void test_block38_cup_stepper_and_audio_mute_polish() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;

    // 1. 5-cup boundary mapping across the 34-stage campaign.
    CHECK(captain::classic_campaign_cup_index(0u) == 0u);
    CHECK(captain::classic_campaign_cup_index(5u) == 0u);
    CHECK(captain::classic_campaign_cup_index(6u) == 1u);
    CHECK(captain::classic_campaign_cup_index(12u) == 1u);
    CHECK(captain::classic_campaign_cup_index(13u) == 2u);
    CHECK(captain::classic_campaign_cup_index(18u) == 2u);
    CHECK(captain::classic_campaign_cup_index(19u) == 3u);
    CHECK(captain::classic_campaign_cup_index(25u) == 3u);
    CHECK(captain::classic_campaign_cup_index(26u) == 4u);
    CHECK(captain::classic_campaign_cup_index(33u) == 4u);

    // 2. LTR vs RTL mirroring and mid-campaign progress flags (stage 20 -> Europe Tour, cup index 3).
    const auto ltr_mid = extras.build_campaign_cup_stepper(20u, false, captain::ClassicLanguage::english);
    CHECK(!ltr_mid.right_to_left);
    CHECK(ltr_mid.active_cup_index == 3u);
    CHECK(ltr_mid.steps[0].cup_index == 0u && ltr_mid.steps[0].completed && !ltr_mid.steps[0].active);
    CHECK(ltr_mid.steps[1].cup_index == 1u && ltr_mid.steps[1].completed && !ltr_mid.steps[1].active);
    CHECK(ltr_mid.steps[2].cup_index == 2u && ltr_mid.steps[2].completed && !ltr_mid.steps[2].active);
    CHECK(ltr_mid.steps[3].cup_index == 3u && !ltr_mid.steps[3].completed && ltr_mid.steps[3].active);
    CHECK(ltr_mid.steps[4].cup_index == 4u && !ltr_mid.steps[4].completed && !ltr_mid.steps[4].active);
    CHECK(ltr_mid.steps[0].label == L"Rio Cup");
    CHECK(ltr_mid.steps[3].label == L"Europe Tour");
    CHECK(ltr_mid.steps[4].label == L"World Youth");

    const auto rtl_mid = extras.build_campaign_cup_stepper(20u, false, captain::ClassicLanguage::arabic);
    CHECK(rtl_mid.right_to_left);
    CHECK(rtl_mid.active_cup_index == 3u);
    CHECK(rtl_mid.steps[0].cup_index == 4u && !rtl_mid.steps[0].completed && !rtl_mid.steps[0].active);
    CHECK(rtl_mid.steps[1].cup_index == 3u && !rtl_mid.steps[1].completed && rtl_mid.steps[1].active);
    CHECK(rtl_mid.steps[2].cup_index == 2u && rtl_mid.steps[2].completed && !rtl_mid.steps[2].active);
    CHECK(rtl_mid.steps[3].cup_index == 1u && rtl_mid.steps[3].completed && !rtl_mid.steps[3].active);
    CHECK(rtl_mid.steps[4].cup_index == 0u && rtl_mid.steps[4].completed && !rtl_mid.steps[4].active);
    for (const auto& s : rtl_mid.steps) {
        CHECK(!s.label.empty());
    }

    const auto ja_done = extras.build_campaign_cup_stepper(33u, true, captain::ClassicLanguage::japanese);
    CHECK(!ja_done.right_to_left);
    CHECK(ja_done.campaign_completed);
    for (std::size_t idx = 0u; idx < 5u; ++idx) {
        CHECK(ja_done.steps[idx].cup_index == idx);
        CHECK(ja_done.steps[idx].completed && !ja_done.steps[idx].active);
        CHECK(!ja_done.steps[idx].label.empty());
    }

    // 3. Quick mute indicator pill & Settings audio status badge across live mute and --preview-muted.
    captain::ClassicAudioMixer mixer;
    mixer.set_bgm_volume(0.8f);
    mixer.set_sfx_volume(0.6f);
    mixer.set_muted(false);
    const auto pill_live = extras.build_audio_status_pill(mixer, captain::ClassicLanguage::english);
    CHECK(!pill_live.active && !pill_live.muted && pill_live.label.empty());
    CHECK(pill_live.settings_mix_summary.find(L"80%") != std::wstring::npos);
    CHECK(pill_live.settings_mix_summary.find(L"60%") != std::wstring::npos);

    mixer.set_muted(true);
    const auto pill_muted_en = extras.build_audio_status_pill(mixer, captain::ClassicLanguage::english);
    const auto pill_muted_ar = extras.build_audio_status_pill(mixer, captain::ClassicLanguage::arabic);
    const auto pill_muted_ja = extras.build_audio_status_pill(mixer, captain::ClassicLanguage::japanese);
    CHECK(pill_muted_en.active && pill_muted_en.muted && pill_muted_en.label == L"Muted");
    CHECK(pill_muted_ar.active && pill_muted_ar.muted && pill_muted_ar.label == L"\u0645\u0643\u062A\u0648\u0645");
    CHECK(pill_muted_ja.active && pill_muted_ja.muted && pill_muted_ja.label == L"\u30DF\u30E5\u30FC\u30C8");
    CHECK(!pill_muted_ar.settings_mix_summary.empty() && !pill_muted_ja.settings_mix_summary.empty());

    mixer.set_muted(false);
    extras.set_preview_muted(true);
    const auto pill_preview = extras.build_audio_status_pill(mixer, captain::ClassicLanguage::english);
    CHECK(pill_preview.active && pill_preview.muted && pill_preview.label == L"Muted");
    extras.set_preview_muted(false);
    CHECK(!extras.build_audio_status_pill(mixer, captain::ClassicLanguage::english).active);
}

void test_block40_player_compare_and_hotkey_footer() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    CHECK(!extras.preview_stats_compare());
    extras.set_preview_stats_compare(true);
    CHECK(extras.preview_stats_compare());

    // 1. Side-by-side stat comparison & RTL column mirroring with positive/negative/zero deltas.
    captain::ClassicPlayerCompareSide cand{};
    cand.slot_id = 1u;
    cand.player_type = 5u;
    cand.level = 12u;
    cand.stamina = 720u;
    cand.is_reserve = true;
    cand.is_home = true;
    cand.role_tag = L"SUB IN";
    cand.name = L"Hyuga";
    cand.lv_label = L"Lv12";

    captain::ClassicPlayerCompareSide base{};
    base.slot_id = 9u;
    base.player_type = 4u;
    base.level = 10u;
    base.stamina = 600u;
    base.is_reserve = false;
    base.is_home = true;
    base.role_tag = L"ACTIVE";
    base.name = L"Nitta";
    base.lv_label = L"Lv10";

    const std::array<std::uint16_t, 5> cand_stats{92u, 64u, 70u, 55u, 720u};
    const std::array<std::uint16_t, 5> base_stats{78u, 74u, 70u, 48u, 600u};

    const auto cmp_en = extras.build_player_compare(cand, cand_stats, base, base_stats, captain::ClassicLanguage::english);
    CHECK(cmp_en.active && !cmp_en.right_to_left);
    CHECK(cmp_en.display_left.name == L"Hyuga" && cmp_en.display_right.name == L"Nitta");
    CHECK(cmp_en.rows[0].label == L"Kick" && cmp_en.rows[0].delta == 14 && cmp_en.rows[0].delta_sign == 1);
    CHECK(cmp_en.rows[0].delta_text == L"+14" && cmp_en.rows[0].left_val_text == L"92" && cmp_en.rows[0].right_val_text == L"78");
    CHECK(cmp_en.rows[1].label == L"Dribble" && cmp_en.rows[1].delta == -10 && cmp_en.rows[1].delta_sign == -1);
    CHECK(cmp_en.rows[1].delta_text == L"-10");
    CHECK(cmp_en.rows[2].label == L"Pass" && cmp_en.rows[2].delta == 0 && cmp_en.rows[2].delta_sign == 0);
    CHECK(cmp_en.rows[2].delta_text == L"0");
    CHECK(cmp_en.rows[3].label == L"Tackle/Block" && cmp_en.rows[3].delta == 7 && cmp_en.rows[3].delta_sign == 1);
    CHECK(cmp_en.rows[4].label == L"Guts" && cmp_en.rows[4].delta == 120 && cmp_en.rows[4].delta_sign == 1);

    const auto cmp_ar = extras.build_player_compare(cand, cand_stats, base, base_stats, captain::ClassicLanguage::arabic);
    CHECK(cmp_ar.active && cmp_ar.right_to_left);
    CHECK(cmp_ar.display_left.name == L"Nitta" && cmp_ar.display_right.name == L"Hyuga");
    CHECK(cmp_ar.rows[0].delta == 14 && cmp_ar.rows[0].delta_sign == 1);
    CHECK(cmp_ar.rows[0].left_val_text.find(L"78") != std::wstring::npos);
    CHECK(cmp_ar.rows[0].right_val_text.find(L"92") != std::wstring::npos);
    for (const auto& r : cmp_ar.rows) {
        CHECK(!r.label.empty());
    }

    const auto cmp_ja = extras.build_player_compare(cand, cand_stats, base, base_stats, captain::ClassicLanguage::japanese);
    CHECK(cmp_ja.active && !cmp_ja.right_to_left);
    for (const auto& r : cmp_ja.rows) {
        CHECK(!r.label.empty());
    }

    // 2. MatchRuntimeState + reserve slot resolution via build_match_player_compare.
    auto st = make_valid_state(40u, 3u, 1u, 0u, 160u);
    st.session.current.field.roster[10].type = 2u;
    st.session.current.field.roster[10].level = 9u;
    st.session.current.field.roster[10].stamina = 640u;
    captain::ClassicBenchEntry bench_sub{};
    bench_sub.type = 5u;
    bench_sub.level = 14u;
    bench_sub.stamina = 810u;
    captain::MatchContent empty_content{};
    const auto m_cmp = extras.build_match_player_compare(
        st, empty_content, 1u, true, &bench_sub, 10u, captain::ClassicLanguage::english);
    CHECK(m_cmp.active && m_cmp.rows[4].candidate_val == 810u && m_cmp.rows[4].baseline_val == 640u);
    CHECK(m_cmp.rows[4].delta_sign == 1);

    // 3. Compact localized hotkey footer bar across EN / AR(RTL) / JA + custom tactics keybind.
    const auto hk_en = extras.build_hotkey_footer_bar(captain::ClassicLanguage::english);
    const auto hk_ar = extras.build_hotkey_footer_bar(captain::ClassicLanguage::arabic);
    const auto hk_ja = extras.build_hotkey_footer_bar(captain::ClassicLanguage::japanese);
    CHECK(!hk_en.right_to_left && hk_ar.right_to_left && !hk_ja.right_to_left);
    CHECK(hk_en.pills[0].key_text == L"F1" && hk_en.pills[5].key_text == L"F11");
    CHECK(hk_ar.pills[0].key_text == L"F11" && hk_ar.pills[5].key_text == L"F1");
    CHECK(hk_ja.pills[0].key_text == L"F1" && hk_ja.pills[3].key_text == L"T");
    for (std::size_t idx = 0u; idx < 6u; ++idx) {
        CHECK(!hk_en.pills[idx].full_text.empty());
        CHECK(!hk_ar.pills[idx].full_text.empty());
        CHECK(!hk_ja.pills[idx].full_text.empty());
    }
    extras.mutable_custom_keybinds().tactics_vk = 'Y';
    const auto hk_rebound = extras.build_hotkey_footer_bar(captain::ClassicLanguage::english);
    CHECK(hk_rebound.pills[3].key_text == L"Y");
}

void test_block42_keybind_gamepad_strip() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    auto input_map = captain::default_classic_keyboard_map();
    extras.mutable_custom_keybinds().confirm_vk = 'K';
    extras.mutable_custom_keybinds().tactics_vk = 'Y';
    extras.custom_keybinds().apply_to_input_map(input_map);

    const auto& help = extras.keybind_help();
    const auto rows_en = help.build_rows(&input_map, &extras.custom_keybinds(), captain::ClassicLanguage::english);
    const auto rows_ar = help.build_rows(&input_map, &extras.custom_keybinds(), captain::ClassicLanguage::arabic);
    const auto rows_ja = help.build_rows(&input_map, &extras.custom_keybinds(), captain::ClassicLanguage::japanese);
    CHECK(rows_en.size() == 9u && rows_ar.size() == 9u && rows_ja.size() == 9u);
    CHECK(rows_en[0].key_label.find(L"K") != std::wstring::npos);
    CHECK(rows_en[4].key_label == L"Y");
    CHECK(rows_ar[4].key_label == L"Y");
    CHECK(rows_ja[4].key_label == L"Y");

    const auto strip_en = help.gamepad_strip_pills(captain::ClassicLanguage::english);
    const auto strip_ar = help.gamepad_strip_pills(captain::ClassicLanguage::arabic);
    const auto strip_ja = help.gamepad_strip_pills(captain::ClassicLanguage::japanese);
    CHECK(strip_en[0].find(L"D-Pad") != std::wstring::npos);
    CHECK(strip_en[4].find(L"Start") != std::wstring::npos);
    CHECK(strip_ar[0].find(L"Start") != std::wstring::npos);
    CHECK(strip_ar[4].find(L"\u0623\u0633\u0647\u0645") != std::wstring::npos);
    for (std::size_t idx = 0u; idx < 5u; ++idx) {
        CHECK(!strip_en[idx].empty() && !strip_ar[idx].empty() && !strip_ja[idx].empty());
    }
}

void test_block44_rich_save_browser_cards() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::MatchContentIdentity id{};
    id.fill(0x22u);

    auto& browser = extras.mutable_save_browser();
    browser.open_preview(extras, id, captain::ClassicLanguage::english);
    CHECK(browser.active() && browser.preview_samples_active());
    CHECK(browser.cursor() == 1u);

    // Occupied slots 0..3 across Rio Cup, High School, Europe Tour, World Youth; slots 4..7 empty.
    const auto c0_en = browser.slot_card_view(0u, true, captain::ClassicLanguage::english);
    const auto c2_en = browser.slot_card_view(2u, true, captain::ClassicLanguage::english);
    const auto c4_en = browser.slot_card_view(4u, true, captain::ClassicLanguage::english);
    CHECK(c0_en.occupied && !c0_en.has_error && c0_en.mod_active && c0_en.mod_pill == L"MOD");
    CHECK(c0_en.stage_cup_text.find(L"1/34") != std::wstring::npos);
    CHECK(c0_en.stage_cup_text.find(L"Rio Cup") != std::wstring::npos);
    CHECK(c0_en.score_pill == L"2 : 0");
    CHECK(c2_en.occupied && c2_en.stage_cup_text.find(L"20/34") != std::wstring::npos);
    CHECK(c2_en.stage_cup_text.find(L"Europe Tour") != std::wstring::npos);
    CHECK(c2_en.score_pill == L"3 : 2");
    CHECK(!c4_en.occupied && !c4_en.mod_active && c4_en.mod_pill.empty());

    // Arabic RTL and Japanese localization checks.
    browser.open_preview(extras, id, captain::ClassicLanguage::arabic);
    const auto c2_ar = browser.slot_card_view(2u, true, captain::ClassicLanguage::arabic);
    const auto c4_ar = browser.slot_card_view(4u, true, captain::ClassicLanguage::arabic);
    CHECK(c2_ar.right_to_left && c2_ar.occupied && c2_ar.mod_pill == L"\u0625\u0636\u0627\u0641\u0629");
    CHECK(!c2_ar.stage_cup_text.empty() && !c2_ar.meta_line.empty() && !c4_ar.stage_cup_text.empty());

    browser.open_preview(extras, id, captain::ClassicLanguage::japanese);
    const auto c3_ja = browser.slot_card_view(3u, false, captain::ClassicLanguage::japanese);
    CHECK(!c3_ja.right_to_left && c3_ja.occupied && !c3_ja.mod_active);
    CHECK(c3_ja.stage_cup_text.find(L"34/34") != std::wstring::npos);
}

void test_block46_rich_mod_browser_cards() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    auto& mb = extras.mutable_mod_browser();
    const auto empty_root = std::filesystem::path("nonexistent_mod_root_block46_test");
    mb.open_preview(extras, empty_root, captain::ClassicLanguage::english);
    CHECK(mb.active() && !mb.entries().empty());

    const auto def_active = mb.classic_default_card("", captain::ClassicLanguage::english);
    const auto def_inactive = mb.classic_default_card(mb.entries()[0].pack_id, captain::ClassicLanguage::english);
    CHECK(def_active.is_classic_default && def_active.is_active && !def_inactive.is_active);
    CHECK(def_active.status_badge == L"CLASSIC DEFAULTS");

    const auto card_en_active = mb.pack_card_view(0u, mb.entries()[0].pack_id, captain::ClassicLanguage::english);
    const auto card_en_ready = mb.pack_card_view(0u, "other_pack", captain::ClassicLanguage::english);
    CHECK(card_en_active.is_active && card_en_active.status_badge == L"ACTIVE");
    CHECK(!card_en_ready.is_active && card_en_ready.status_badge == L"READY");
    CHECK(!card_en_active.capability_badges.empty());
    CHECK(card_en_active.capability_badges.front() == L"Story");

    const auto card_ar = mb.pack_card_view(0u, mb.entries()[0].pack_id, captain::ClassicLanguage::arabic);
    const auto card_ja = mb.pack_card_view(0u, mb.entries()[0].pack_id, captain::ClassicLanguage::japanese);
    CHECK(card_ar.right_to_left && card_ar.is_active && card_ar.status_badge == L"\u0645\u0641\u0639\u0651\u0644");
    CHECK(card_ar.capability_badges.size() == card_en_active.capability_badges.size());
    CHECK(card_ar.capability_badges.back() == L"\u0642\u0635\u0629");
    CHECK(!card_ja.right_to_left && !card_ja.title_line.empty() && !card_ja.meta_line.empty());
}

void test_block48_frontend_dashboard_polish() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::ClassicAudioMixer mixer;
    mixer.set_bgm_volume(0.8f);
    extras.enable_frontend_shell(captain::ClassicLanguage::english);

    // Default TitleScreen focus 0 (Campaign) -> dynamic description + 5 LTR profile pills.
    const auto d0_en = extras.build_frontend_dashboard(mixer, false, L"", captain::ClassicLanguage::english);
    CHECK(!d0_en.right_to_left);
    CHECK(d0_en.description_badge == L"SELECTED ACTION");
    CHECK(d0_en.focused_description.find(L"34-stage") != std::wstring::npos);
    CHECK(d0_en.profile_pills[0].label == L"LANGUAGE" && d0_en.profile_pills[0].value == L"English");
    CHECK(d0_en.profile_pills[1].label == L"DIFFICULTY" && !d0_en.profile_pills[1].highlighted);
    CHECK(d0_en.profile_pills[2].label == L"SHADER" && !d0_en.profile_pills[2].highlighted);
    CHECK(d0_en.profile_pills[3].label == L"AUDIO" && d0_en.profile_pills[3].value == L"On 80%");
    CHECK(d0_en.profile_pills[4].label == L"ACTIVE MOD" && d0_en.profile_pills[4].value == L"Classic" && !d0_en.profile_pills[4].highlighted);

    // Move focus down to Exhibition (index 1) -> focused_description updates dynamically.
    auto lang = captain::ClassicLanguage::english;
    (void)extras.handle_frontend_input(captain::agy::NavInput::Down, lang);
    const auto d1_en = extras.build_frontend_dashboard(mixer, false, L"", captain::ClassicLanguage::english);
    CHECK(d1_en.focused_description != d0_en.focused_description);
    CHECK(d1_en.focused_description.find(L"quick match") != std::wstring::npos);

    // Arabic RTL mirrors the 5 profile pills [4..0], reflects mute & active mod.
    mixer.set_muted(true);
    CHECK(extras.set_shader_by_name("crt_scanlines"));
    CHECK(extras.set_difficulty_by_name("hard"));
    const auto d1_ar = extras.build_frontend_dashboard(
        mixer, true, L"\u062D\u0632\u0645\u0629 \u062A\u062C\u0631\u064A\u0628\u064A\u0629", captain::ClassicLanguage::arabic);
    CHECK(d1_ar.right_to_left);
    CHECK(d1_ar.profile_pills[0].label == L"\u0627\u0644\u0625\u0636\u0627\u0641\u0629" && d1_ar.profile_pills[0].highlighted);
    CHECK(d1_ar.profile_pills[1].label == L"\u0627\u0644\u0635\u0648\u062A" && d1_ar.profile_pills[1].highlighted);
    CHECK(d1_ar.profile_pills[2].label == L"\u0627\u0644\u0645\u0638\u0647\u0631" && d1_ar.profile_pills[2].highlighted);
    CHECK(d1_ar.profile_pills[3].label == L"\u0627\u0644\u0635\u0639\u0648\u0628\u0629" && d1_ar.profile_pills[3].highlighted);
    CHECK(d1_ar.profile_pills[4].label == L"\u0627\u0644\u0644\u063A\u0629" && d1_ar.profile_pills[4].value == L"\u0627\u0644\u0639\u0631\u0628\u064A\u0629");
    CHECK(!d1_ar.focused_description.empty() && !d1_ar.description_badge.empty());

    // Japanese description and non-RTL ordering.
    const auto d1_ja = extras.build_frontend_dashboard(
        mixer, true, L"\u30AB\u30B9\u30BF\u30E0", captain::ClassicLanguage::japanese);
    CHECK(!d1_ja.right_to_left);
    CHECK(d1_ja.profile_pills[0].value == L"\u65E5\u672C\u8A9E");
    CHECK(d1_ja.profile_pills[4].value == L"\u30AB\u30B9\u30BF\u30E0" && d1_ja.profile_pills[4].highlighted);
    CHECK(!d1_ja.focused_description.empty() && !d1_ja.description_badge.empty());

    // Long active mod title ellipsizes cleanly so narrow 4:3 pills never overflow.
    const auto d_long = extras.build_frontend_dashboard(
        mixer, true, L"Classic Starter Enhancement Kit", captain::ClassicLanguage::english);
    CHECK(d_long.profile_pills[4].value == L"Classic S...");
}

void test_block50_password_overlay_polish() {
    ++g_groups;

    captain::ClassicOriginalPasswordContent pwd{};
    for (unsigned i = 0; i < 64u; ++i) {
        pwd.level_thresholds[i] = static_cast<std::uint16_t>(100u * i);
        pwd.permutation[i] = static_cast<std::uint8_t>((7u * i + 3u) % 64u);
    }
    pwd.encoder_adjacent_cap_word = 6400u;
    pwd.checksum_bias = 0x555u;
    pwd.mode_threshold = 1u;
    pwd.restored_mode = 5u;
    pwd.confirmation_marker = 64u;
    for (unsigned i = 0; i < 18u; ++i) {
        pwd.packed_offsets[i] = static_cast<std::uint8_t>((6u * i) / 8u);
        pwd.caret_positions[i] = static_cast<std::uint8_t>(10u * i);
        pwd.output_positions[i] = static_cast<std::uint8_t>(200u - 2u * i);
    }
    pwd.movement_raw.fill(1u);
    pwd.movement_raw[0] = 0u;

    captain::ClassicOriginalPasswordEncodeInput enc_in{};
    enc_in.stage26 = 13u; // Stage 14/34 (World Youth)
    enc_in.entropy_e1_e2 = std::array<std::uint8_t, 2>{0x20u, 0x90u};
    const auto valid_syms = captain::encode_classic_original_password(enc_in, pwd);
    const auto valid_ascii = captain::format_classic_original_password_symbols(valid_syms);

    // 1. Neutral partial input (< 18 symbols).
    const auto v_neutral = captain::classic_build_password_overlay_view(
        &pwd, valid_ascii, nullptr, true, "01AB", 4u, false, std::nullopt, captain::ClassicLanguage::english);
    CHECK(!v_neutral.right_to_left && v_neutral.has_provider);
    CHECK(v_neutral.validity == captain::ClassicPasswordValidityKind::neutral);
    CHECK(v_neutral.filled_count == 4u && v_neutral.counter_badge == L"4/18");
    CHECK(v_neutral.slots[0].occupied && v_neutral.slots[3].occupied && !v_neutral.slots[4].occupied);
    CHECK(v_neutral.slots[4].active && !v_neutral.slots[0].active);
    CHECK(v_neutral.status_badge == L"READY");

    // 2. Valid 18-symbol decode -> emerald VALID + Stage 14/34 & Cup label across EN/AR/JA.
    const auto v_valid_en = captain::classic_build_password_overlay_view(
        &pwd, valid_ascii, &valid_syms, true, {}, 2u, false, std::nullopt, captain::ClassicLanguage::english);
    CHECK(v_valid_en.validity == captain::ClassicPasswordValidityKind::valid);
    CHECK(v_valid_en.filled_count == 18u && v_valid_en.slots[2].active);
    CHECK(v_valid_en.status_badge == L"VALID");
    CHECK(v_valid_en.status_detail.find(L"14/34") != std::wstring::npos);
    CHECK(v_valid_en.status_detail.find(L"World Youth") != std::wstring::npos);

    const auto v_valid_ar = captain::classic_build_password_overlay_view(
        &pwd, valid_ascii, &valid_syms, true, {}, 0u, false, std::nullopt, captain::ClassicLanguage::arabic);
    CHECK(v_valid_ar.right_to_left && v_valid_ar.validity == captain::ClassicPasswordValidityKind::valid);
    CHECK(v_valid_ar.status_badge == L"\u0635\u0627\u0644\u062D\u0629");
    CHECK(v_valid_ar.slots[0].index == 0u && v_valid_ar.slots[17].index == 17u);

    const auto v_valid_ja = captain::classic_build_password_overlay_view(
        &pwd, valid_ascii, &valid_syms, true, {}, 0u, false, std::nullopt, captain::ClassicLanguage::japanese);
    CHECK(!v_valid_ja.right_to_left && v_valid_ja.validity == captain::ClassicPasswordValidityKind::valid);
    CHECK(v_valid_ja.status_badge == L"\u6709\u52B9");

    // 3. Invalid checksum -> crimson INVALID across EN/AR/JA.
    auto bad_syms = valid_syms;
    bad_syms[5] = static_cast<std::uint8_t>((bad_syms[5] + 1u) % 64u);
    const auto v_bad_en = captain::classic_build_password_overlay_view(
        &pwd, valid_ascii, &bad_syms, true, {}, 5u, false, std::nullopt, captain::ClassicLanguage::english);
    CHECK(v_bad_en.validity == captain::ClassicPasswordValidityKind::invalid && v_bad_en.status_badge == L"INVALID");
    const auto v_bad_ar = captain::classic_build_password_overlay_view(
        &pwd, valid_ascii, &bad_syms, true, {}, 5u, false, std::nullopt, captain::ClassicLanguage::arabic);
    CHECK(v_bad_ar.validity == captain::ClassicPasswordValidityKind::invalid &&
          v_bad_ar.status_badge == L"\u063A\u064A\u0631 \u0635\u0627\u0644\u062D\u0629");
    const auto v_bad_ja = captain::classic_build_password_overlay_view(
        &pwd, valid_ascii, &bad_syms, true, {}, 5u, false, std::nullopt, captain::ClassicLanguage::japanese);
    CHECK(v_bad_ja.validity == captain::ClassicPasswordValidityKind::invalid && v_bad_ja.status_badge == L"\u7121\u52B9");

    // 4. Gamepad D-pad character stepping (slot wrap 0..17 & glyph wrap 0..63).
    auto step_syms = valid_syms;
    std::uint8_t caret = 0u;
    captain::classic_step_password_symbols_gamepad(step_syms, caret, -1, 0);
    CHECK(caret == 17u);
    const std::uint8_t before_g = step_syms[17];
    captain::classic_step_password_symbols_gamepad(step_syms, caret, 0, 1);
    CHECK(step_syms[17] == static_cast<std::uint8_t>((before_g + 1u) % 64u));

    std::wstring txt = L"0";
    std::size_t wcaret = 0u;
    captain::classic_step_password_text_slot(txt, wcaret, 0, -1);
    CHECK(txt.size() == 20u && txt[0] == L'/'); // 0 -> 63 ('/')
}

void test_block52_set_piece_and_pk_shootout_hud() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::MatchRuntimeState st{};
    captain::ClassicMatchFlowState flow{};

    // 1. Inactive by default in open play without preview flag.
    const auto idle = extras.build_set_piece_hud(st, flow, captain::ClassicLanguage::english);
    CHECK(!idle.active && idle.kind == captain::ClassicSetPieceKind::none && !idle.show_pk_strip);

    // 2. Boundary restart kinds resolve cleanly without adding new FieldSessionPhase enums.
    captain::BoundaryRestartContext br{};
    br.caller = captain::BoundaryRestartCaller::corner;
    st.session.boundary_restart = br;
    const auto corner_en = extras.build_set_piece_hud(st, flow, captain::ClassicLanguage::english);
    CHECK(corner_en.active && corner_en.kind == captain::ClassicSetPieceKind::corner_kick && !corner_en.show_pk_strip);
    CHECK(corner_en.set_piece_badge == L"CORNER KICK");

    st.session.boundary_restart->caller = captain::BoundaryRestartCaller::field_foul;
    const auto fk_ja = extras.build_set_piece_hud(st, flow, captain::ClassicLanguage::japanese);
    CHECK(fk_ja.active && fk_ja.kind == captain::ClassicSetPieceKind::free_kick);
    CHECK(fk_ja.set_piece_badge == L"\u30D5\u30EA\u30FC\u30AD\u30C3\u30AF");

    st.session.boundary_restart->caller = captain::BoundaryRestartCaller::goal_kick;
    const auto gk_en = extras.build_set_piece_hud(st, flow, captain::ClassicLanguage::english);
    CHECK(gk_en.active && gk_en.kind == captain::ClassicSetPieceKind::goal_kick && gk_en.set_piece_badge == L"GOAL KICK");

    st.session.boundary_restart->caller = captain::BoundaryRestartCaller::throw_in;
    const auto ti_ar = extras.build_set_piece_hud(st, flow, captain::ClassicLanguage::arabic);
    CHECK(ti_ar.active && ti_ar.right_to_left && ti_ar.kind == captain::ClassicSetPieceKind::throw_in);

    // 3. Penalty Shootout live history + RTL pip mirroring.
    st.session.boundary_restart.reset();
    st.session.phase = captain::FieldSessionPhase::penalty_shootout_pending;
    flow.stage = captain::ClassicMatchFlowStage::penalties;
    captain::ClassicPenaltySessionState pk{};
    pk.tally.home_scored = 2u;
    pk.tally.away_scored = 1u;
    pk.history.push_back({0u, 9u, 11u, captain::ClassicPenaltyDirection::left, captain::ClassicPenaltyDirection::right, true});
    pk.history.push_back({11u, 20u, 0u, captain::ClassicPenaltyDirection::center, captain::ClassicPenaltyDirection::center, false});
    pk.history.push_back({0u, 10u, 11u, captain::ClassicPenaltyDirection::right, captain::ClassicPenaltyDirection::left, true});
    pk.history.push_back({11u, 21u, 0u, captain::ClassicPenaltyDirection::left, captain::ClassicPenaltyDirection::right, true});
    flow.penalties = pk;

    const auto pk_en = extras.build_set_piece_hud(st, flow, captain::ClassicLanguage::english);
    CHECK(pk_en.active && pk_en.show_pk_strip && pk_en.kind == captain::ClassicSetPieceKind::penalty_kick);
    CHECK(pk_en.display_left_marks == (std::array<wchar_t, 5>{L'O', L'O', L'-', L'-', L'-'}));
    CHECK(pk_en.display_right_marks == (std::array<wchar_t, 5>{L'X', L'O', L'-', L'-', L'-'}));
    CHECK(pk_en.pk_score_line == L"PK 2 : 1");

    const auto pk_ar = extras.build_set_piece_hud(st, flow, captain::ClassicLanguage::arabic);
    CHECK(pk_ar.right_to_left && pk_ar.show_pk_strip);
    CHECK(pk_ar.display_left_marks == (std::array<wchar_t, 5>{L'-', L'-', L'-', L'O', L'X'}));
    CHECK(pk_ar.display_right_marks == (std::array<wchar_t, 5>{L'-', L'-', L'-', L'O', L'O'}));

    // 4. --preview-set-piece toggles clean preview state with asymmetric pips.
    captain::MatchRuntimeState blank_st{};
    captain::ClassicMatchFlowState blank_flow{};
    extras.set_preview_set_piece(true);
    CHECK(extras.preview_set_piece());
    const auto prev_en = extras.build_set_piece_hud(blank_st, blank_flow, captain::ClassicLanguage::english);
    const auto prev_ar = extras.build_set_piece_hud(blank_st, blank_flow, captain::ClassicLanguage::arabic);
    CHECK(prev_en.active && prev_en.show_pk_strip && prev_en.display_left_marks == (std::array<wchar_t, 5>{L'O', L'X', L'O', L'-', L'-'}));
    CHECK(prev_ar.active && prev_ar.right_to_left && prev_ar.display_right_marks == (std::array<wchar_t, 5>{L'-', L'-', L'O', L'X', L'O'}));
}

void test_block54_special_move_guts_preview_and_cutscene_strip() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::MatchRuntimeState st{};
    captain::MatchContent content{};
    st.session.current.field.ball_owner = 10u;
    st.session.current.field.roster[10].type = 1u;
    st.session.current.field.roster[10].stamina = 400u;

    // 1. Inactive by default when no SpecialMoveMenuState and no --preview-special-banner.
    const auto idle = extras.build_special_move_banner(st, content, captain::ClassicLanguage::english);
    CHECK(!idle.active);

    // 2. Active SpecialMoveMenuState (inspected affordable vs denied Insufficient Guts).
    captain::SpecialMoveMenuState menu{};
    menu.actor_slot = 10u;
    menu.name_space = captain::SpecialMoveNamespace::field_attack;
    menu.action = 0u;
    menu.chooser.special_options = {1u};
    menu.chooser.cursor = 1u;
    menu.chooser.result = std::uint8_t{1u};
    menu.selected_raw_subtype = std::uint8_t{1u};
    menu.inspection = captain::SpecialMoveMenuInspection{180u, 1u, 0u, true};
    menu.stage = captain::SpecialMoveMenuStage::inspected;
    st.session.special_move_context.emplace();
    st.session.special_move_context->menu = menu;

    const auto ok_en = extras.build_special_move_banner(st, content, captain::ClassicLanguage::english);
    CHECK(ok_en.active && ok_en.affordable && ok_en.move_cost == 180u && ok_en.after_guts == 220u);
    CHECK(ok_en.status_badge == L"READY");
    CHECK(ok_en.cost_pill_text == L"Cost: 180 Guts \u2192 After: 220");
    CHECK(!ok_en.portrait.mirror_horizontal && ok_en.portrait.visible);

    // Denied (Insufficient Guts) state across EN / AR RTL / JA.
    st.session.current.field.roster[10].stamina = 100u;
    st.session.special_move_context->menu->inspection = captain::SpecialMoveMenuInspection{180u, 1u, 0u, false};
    st.session.special_move_context->menu->stage = captain::SpecialMoveMenuStage::denied;

    const auto low_en = extras.build_special_move_banner(st, content, captain::ClassicLanguage::english);
    CHECK(low_en.active && !low_en.affordable && low_en.after_guts == 0u);
    CHECK(low_en.status_badge == L"Insufficient Guts");

    const auto low_ar = extras.build_special_move_banner(st, content, captain::ClassicLanguage::arabic);
    CHECK(low_ar.active && low_ar.right_to_left && !low_ar.affordable && low_ar.portrait.mirror_horizontal);
    CHECK(low_ar.status_badge == L"\u0644\u064A\u0627\u0642\u0629 \u063A\u064A\u0631 \u0643\u0627\u0641\u064A\u0629");

    const auto low_ja = extras.build_special_move_banner(st, content, captain::ClassicLanguage::japanese);
    CHECK(low_ja.active && !low_ja.right_to_left && !low_ja.affordable);
    CHECK(low_ja.status_badge == L"\u30AC\u30C3\u30C4\u4E0D\u8DB3");

    // 3. --preview-special-banner populates clean preview without touching real match state.
    st.session.special_move_context.reset();
    st.session.current.field.roster[10].stamina = 400u;
    extras.set_preview_special_banner(true);
    CHECK(extras.preview_special_banner());
    const auto prev_en = extras.build_special_move_banner(st, content, captain::ClassicLanguage::english);
    CHECK(prev_en.active && prev_en.affordable && prev_en.is_cutscene_active && prev_en.move_cost == 240u && prev_en.after_guts == 160u);
}

void test_block56_xp_progression_and_radar_polish() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::MatchRuntimeState st{};
    captain::ClassicMatchFlowState flow{};
    captain::MatchContent content{};
    st.session.current.field.ball_owner = std::uint8_t{10u};
    st.session.current.field.roster[10].type = std::uint8_t{1u};
    st.session.current.field.roster[10].level = std::uint8_t{4u};

    // 1. Inactive before full-time when --preview-xp-card is off.
    const auto idle = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::english);
    CHECK(!idle.active);

    // 2. Post-match result with level-up & progression threshold curve.
    auto progression = std::make_shared<captain::ClassicProgressionContent>();
    for (std::size_t i = 0u; i < 64u; ++i) {
        progression->levels.thresholds[i] = static_cast<std::uint16_t>(i * 100u);
    }
    content.data.emplace();
    content.data->classic_progression = progression;

    st.session.experience.emplace();
    st.session.experience->totals[10] = std::uint16_t{465u};
    st.session.campaign.emplace();
    st.session.campaign->last_result.emplace();
    st.session.campaign->last_result->awarded_base = std::uint16_t{140u};
    st.session.campaign->last_result->changed_types = {std::uint8_t{1u}};
    flow.stage = captain::ClassicMatchFlowStage::finished;

    const auto xp_en = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::english);
    CHECK(xp_en.active && xp_en.leveled_up && !xp_en.right_to_left);
    CHECK(xp_en.level_before == 3u && xp_en.level_after == 4u);
    CHECK(xp_en.xp_gained == 140u && xp_en.xp_total == 465u && xp_en.progress_pct == 65u);
    CHECK(xp_en.level_badge == L"LEVEL UP! Lv 3 \u2192 Lv 4");
    CHECK(xp_en.progress_bar_label.find(L"65%") != std::wstring::npos);

    const auto xp_ar = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::arabic);
    CHECK(xp_ar.active && xp_ar.right_to_left && xp_ar.leveled_up);
    CHECK(xp_ar.level_badge.find(L"\u2190") != std::wstring::npos);

    const auto xp_ja = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::japanese);
    CHECK(xp_ja.active && !xp_ja.right_to_left && xp_ja.leveled_up);
    CHECK(xp_ja.level_badge.find(L"\u30EC\u30D9\u30EB\u30A2\u30C3\u30D7") != std::wstring::npos);

    // 3. --preview-xp-card preview state works cleanly on fresh state.
    captain::MatchRuntimeState fresh{};
    captain::ClassicMatchFlowState live_flow{};
    fresh.session.current.field.ball_owner = std::uint8_t{10u};
    fresh.session.current.field.roster[10].type = std::uint8_t{1u};
    extras.set_preview_xp_card(true);
    CHECK(extras.preview_xp_card());
    const auto prev = extras.build_xp_progression_card(fresh, live_flow, content, captain::ClassicLanguage::english);
    CHECK(prev.active && prev.leveled_up && prev.xp_gained == 180u && prev.progress_pct == 65u);

    // 4. Radar minimap markers: home GK (0), away GK (11), carrier ring, ball dot & pass target.
    fresh.session.current.field.motion[captain::field_motion_index(std::uint8_t{10u})].x = static_cast<std::uint16_t>(128u << 8u);
    fresh.session.current.field.motion[captain::field_motion_index(std::uint8_t{10u})].y = static_cast<std::uint16_t>(128u << 8u);
    fresh.session.current.field.motion[captain::field_motion_index(std::uint8_t{2u})].x = static_cast<std::uint16_t>(164u << 8u);
    fresh.session.current.field.motion[captain::field_motion_index(std::uint8_t{2u})].y = static_cast<std::uint16_t>(104u << 8u);
    fresh.session.current.field.ball_owner = std::uint8_t{10u};
    extras.set_preview_pass_target(true);
    const auto radar = extras.build_radar_minimap_view(fresh, captain::ClassicLanguage::english);
    CHECK(radar.has_ball && radar.carrier_index.has_value() && radar.pass_target_index.has_value());
    CHECK(radar.markers.size() >= 2u);
    CHECK(radar.markers[0].slot_id == 0u && radar.markers[0].is_gk && radar.markers[0].is_home);
    CHECK(radar.markers[1].slot_id == 11u && radar.markers[1].is_gk && !radar.markers[1].is_home);
    CHECK(radar.markers[*radar.carrier_index].is_carrier && radar.markers[*radar.carrier_index].slot_id == 10u);
    CHECK(radar.markers[*radar.pass_target_index].is_pass_target);
}

void test_block58_match_stats_summary_and_rtl_badge() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::MatchRuntimeState st{};
    captain::ClassicMatchStats stats{};
    captain::ClassicMatchFlowState flow{};

    // 1. Inactive during normal live play without --preview-match-stats.
    const auto idle = extras.build_match_stats_summary(st, stats, flow, captain::ClassicLanguage::english);
    CHECK(!idle.active);

    // 2. Active during halftime interval and full-time, mirrored cleanly in Arabic RTL.
    stats.teams[0].possession_ticks = 60u;
    stats.teams[1].possession_ticks = 40u;
    stats.teams[0].shots = std::uint16_t{8u};
    stats.teams[0].shots_on_target = std::uint16_t{5u};
    stats.teams[0].special_moves = std::uint16_t{2u};
    stats.teams[1].shots = std::uint16_t{4u};
    stats.teams[1].shots_on_target = std::uint16_t{2u};
    stats.teams[1].special_moves = std::uint16_t{1u};
    stats.teams[0].passes_completed = std::uint16_t{18u};
    stats.teams[0].passes_attempted = std::uint16_t{22u};
    stats.teams[1].passes_completed = std::uint16_t{12u};
    stats.teams[1].passes_attempted = std::uint16_t{18u};
    stats.teams[0].interceptions = std::uint16_t{6u};
    stats.teams[1].interceptions = std::uint16_t{4u};
    stats.teams[0].keeper_saves = std::uint16_t{2u};
    stats.teams[1].keeper_saves = std::uint16_t{4u};

    flow.stage = captain::ClassicMatchFlowStage::interval;
    const auto ht_en = extras.build_match_stats_summary(st, stats, flow, captain::ClassicLanguage::english);
    CHECK(ht_en.active && ht_en.is_halftime && !ht_en.right_to_left && !ht_en.is_preview);
    CHECK(ht_en.display_left_header == L"HOME" && ht_en.display_right_header == L"RIVAL");
    CHECK(ht_en.rows[0].display_left_text == L"60%" && ht_en.rows[0].display_right_text == L"40%");
    CHECK(ht_en.rows[0].home_pct == 60u && ht_en.rows[0].display_left_pct == 60u);
    CHECK(ht_en.rows[1].display_left_text == L"8 (5/2)");

    const auto ht_ar = extras.build_match_stats_summary(st, stats, flow, captain::ClassicLanguage::arabic);
    CHECK(ht_ar.active && ht_ar.is_halftime && ht_ar.right_to_left);
    CHECK(ht_ar.display_left_header == ht_ar.away_header && ht_ar.display_right_header == ht_ar.home_header);
    CHECK(ht_ar.rows[0].display_left_text == ht_ar.rows[0].away_text);
    CHECK(ht_ar.rows[0].display_right_text == ht_ar.rows[0].home_text);
    CHECK(ht_ar.rows[0].display_left_pct == 40u);

    const auto ht_ja = extras.build_match_stats_summary(st, stats, flow, captain::ClassicLanguage::japanese);
    CHECK(ht_ja.active && !ht_ja.right_to_left && ht_ja.display_left_header == L"\u5473\u65B9");

    // 3. --preview-match-stats populates clean showcase stats on empty live state.
    captain::ClassicMatchStats empty_stats{};
    captain::ClassicMatchFlowState live_flow{};
    extras.set_preview_match_stats(true);
    CHECK(extras.preview_match_stats());
    const auto prev_en = extras.build_match_stats_summary(st, empty_stats, live_flow, captain::ClassicLanguage::english);
    CHECK(prev_en.active && !prev_en.is_halftime && prev_en.is_preview);
    CHECK(prev_en.rows[0].home_pct == 58u && prev_en.rows[2].display_left_text == L"24/29");

    // 4. Arabic XP progression badge starts cleanly with Arabic phrase before level delta.
    captain::MatchContent content{};
    extras.set_preview_xp_card(true);
    const auto xp_ar = extras.build_xp_progression_card(st, live_flow, content, captain::ClassicLanguage::arabic);
    CHECK(xp_ar.active && xp_ar.right_to_left && xp_ar.leveled_up);
    CHECK(xp_ar.level_badge.rfind(L"\u062A\u0631\u0642\u064A\u0629 \u0645\u0633\u062A\u0648\u0649!", 0u) == 0u);
    CHECK(xp_ar.level_badge.find(L"\u2190") != std::wstring::npos);
}

void test_block60_substitution_and_bench_stamina_overlay() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::MatchRuntimeState st{};
    captain::ClassicBenchState bench{};
    captain::MatchContent content{};
    for (std::uint8_t i = 0u; i < 11u; ++i) {
        st.session.current.field.roster[i].type = static_cast<std::uint8_t>(i + 1u);
        st.session.current.field.roster[i].level = std::uint8_t{2u};
        st.session.current.field.roster[i].stamina = (i == 9u) ? std::uint16_t{110u} : std::uint16_t{480u};
    }

    // 1. Inactive by default when neither tactics substitution nor --preview-subs is active.
    const auto idle = extras.build_substitution_overlay_view(
        st, bench, content, false, false, std::uint8_t{9u}, std::uint8_t{0u}, captain::ClassicLanguage::english);
    CHECK(!idle.active);

    // 2. Live tactics substitution mode exposes starters, bench reserves, fatigued highlight, and subbed-out status.
    bench.substitutions_used = std::uint8_t{1u};
    bench.slots[0] = captain::ClassicBenchEntry{std::uint8_t{12u}, std::uint8_t{3u}, std::uint16_t{560u}};
    bench.slots[1] = captain::ClassicBenchEntry{std::uint8_t{32u}, std::uint8_t{4u}, std::uint16_t{520u}};
    bench.slots[2] = captain::ClassicBenchEntry{std::uint8_t{15u}, std::uint8_t{2u}, std::uint16_t{410u}};
    bench.subbed_out_types.push_back(std::uint8_t{15u});

    const auto en = extras.build_substitution_overlay_view(
        st, bench, content, true, true, std::uint8_t{9u}, std::uint8_t{0u}, captain::ClassicLanguage::english);
    CHECK(en.active && !en.right_to_left && en.subs_used == 1u && en.max_subs == 3u);
    CHECK(en.subs_remaining_pill == L"Subs Left: 2/3");
    CHECK(en.starters.size() == 5u && en.reserves.size() == 5u);
    CHECK(en.display_left_header == en.pitch_header && en.display_right_header == en.bench_header);
    bool found_tired_9 = false;
    for (const auto& r : en.starters) {
        if (r.slot_or_index == 9u) {
            found_tired_9 = (r.status == captain::ClassicSubPlayerStatus::tired &&
                             r.status_badge == L"TIRED" &&
                             r.pos_tag == L"FW");
        }
    }
    CHECK(found_tired_9);
    CHECK(en.reserves[0].selected && en.reserves[0].status == captain::ClassicSubPlayerStatus::ready);
    CHECK(en.reserves[2].status == captain::ClassicSubPlayerStatus::subbed && !en.reserves[2].eligible);

    // 3. Arabic RTL mirrors On Pitch to the right and Bench Reserves to the left.
    const auto ar = extras.build_substitution_overlay_view(
        st, bench, content, true, true, std::uint8_t{9u}, std::uint8_t{0u}, captain::ClassicLanguage::arabic);
    CHECK(ar.active && ar.right_to_left);
    CHECK(ar.display_left_header == ar.bench_header && ar.display_right_header == ar.pitch_header);
    CHECK(ar.display_left.size() == 5u && ar.display_right.size() == 5u);
    CHECK(ar.display_left[0].pos_tag == L"\u062F\u0641\u0627\u0639");

    // 4. Japanese labels + --preview-subs fallback works cleanly even on empty bench.
    captain::ClassicBenchState empty_bench{};
    extras.set_preview_subs(true);
    CHECK(extras.preview_subs());
    const auto ja_prev = extras.build_substitution_overlay_view(
        st, empty_bench, content, false, false, std::uint8_t{10u}, std::uint8_t{0u}, captain::ClassicLanguage::japanese);
    CHECK(ja_prev.active && !ja_prev.right_to_left && ja_prev.starters.size() == 5u && ja_prev.reserves.size() == 5u);
    CHECK(ja_prev.reserves[4].status == captain::ClassicSubPlayerStatus::subbed);
}

void test_block62_tactics_formation_and_strategy_card() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::MatchRuntimeState st{};
    st.session.current.field.teams[0].formation = std::uint8_t{1u};
    st.session.current.field.teams[0].defense_tactic = std::uint8_t{1u};

    // 1. Inactive by default when not viewing tactics formation and --preview-tactics is off.
    const auto idle = extras.build_tactics_formation_view(st, false, captain::ClassicLanguage::english);
    CHECK(!idle.active);

    // 2. Active during tactics menu mode: 4-3-3 + All-Out Attack + Attack Wing Focus + Offside Trap + 11 markers.
    extras.set_attack_wing_focus(std::uint8_t{2u});
    extras.set_offside_trap(true);
    const auto en = extras.build_tactics_formation_view(st, true, captain::ClassicLanguage::english);
    CHECK(en.active && !en.right_to_left && en.formation == 1u && en.defense_tactic == 1u);
    CHECK(en.formation_code == L"4-3-3");
    CHECK(en.formation_pills[3] == L"5-3-2");
    CHECK(en.stance_label == L"All-Out Attack" && en.wing_label == L"Right Wing" && en.offside_label == L"ON");
    CHECK(en.markers[0].is_gk && en.markers[0].shirt_label == L"GK");
    CHECK(en.markers[10].is_captain && en.markers[10].shirt_label == L"10");

    // 3. Arabic RTL mirrors pitch markers & flips attack direction arrow.
    const auto ar = extras.build_tactics_formation_view(st, true, captain::ClassicLanguage::arabic);
    CHECK(ar.active && ar.right_to_left);
    CHECK_NEAR(en.markers[0].nx + ar.markers[0].nx, 1.0f, 1e-5f);
    CHECK_NEAR(en.markers[10].nx + ar.markers[10].nx, 1.0f, 1e-5f);
    CHECK(ar.attack_direction_label.find(L"\u2190") != std::wstring::npos);
    CHECK(ar.offside_label == L"\u0645\u0641\u0639\u0651\u0644");

    // 4. Japanese labels + 5-3-2 formation + --preview-tactics flag.
    extras.set_preview_tactics(true);
    CHECK(extras.preview_tactics());
    const auto ja_532 = extras.build_tactics_formation_view(
        st, false, captain::ClassicLanguage::japanese, std::uint8_t{4u}, std::uint8_t{2u});
    CHECK(ja_532.active && !ja_532.right_to_left && ja_532.formation == 4u);
    CHECK(ja_532.formation_code == L"5-3-2");
    CHECK(ja_532.stance_label == L"\u5805\u5B88\u30D6\u30ED\u30C3\u30AF");
    CHECK(ja_532.offside_label == L"\u30AA\u30F3");
}

void test_block64_lineup_scouting_overlay() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::MatchRuntimeState st{};
    captain::ClassicBenchState bench{};
    captain::ClassicMatchFlowState flow{};
    for (std::uint8_t s = 0u; s < 22u; ++s) {
        st.session.current.field.roster[s].type = static_cast<std::uint8_t>((s % 20u) + 1u);
        st.session.current.field.roster[s].level = (s == 21u) ? std::uint8_t{6u} : std::uint8_t{2u};
    }
    bench.slots[0] = captain::ClassicBenchEntry{std::uint8_t{12u}, std::uint8_t{2u}, std::uint16_t{500u}};
    bench.slots[1] = captain::ClassicBenchEntry{std::uint8_t{32u}, std::uint8_t{4u}, std::uint16_t{480u}};

    // 1. Inactive by default without active request or --preview-lineup.
    const auto idle = extras.build_match_lineup_scouting_view(
        st, bench, flow, false, captain::ClassicLanguage::english);
    CHECK(!idle.active);

    // 2. Active Scouting view: 11 Home XI (GK + #10 Captain) vs 11 Rival XI (#21 Ace) + Bench 2/10.
    const auto en = extras.build_match_lineup_scouting_view(
        st, bench, flow, true, captain::ClassicLanguage::english);
    CHECK(en.active && !en.right_to_left);
    CHECK(en.home_xi.size() == 11u && en.rival_xi.size() == 11u);
    CHECK(en.home_xi[0].is_gk && en.home_xi[0].pos_tag == L"GK");
    CHECK(en.home_xi[10].is_captain && en.home_xi[10].role_or_move == L"CAPTAIN");
    CHECK(en.rival_xi[10].is_rival_ace && en.rival_xi[10].role_or_move == L"RIVAL ACE");
    CHECK(en.starting_vs_bench_line == L"Starting XI: 11  \u00B7  Bench: 2/10");
    CHECK(en.display_left_header == en.home_header && en.display_right_header == en.rival_header);

    // 3. Arabic RTL mirrors Your Starting XI to the right and Rival Scouting to the left.
    const auto ar = extras.build_match_lineup_scouting_view(
        st, bench, flow, true, captain::ClassicLanguage::arabic);
    CHECK(ar.active && ar.right_to_left);
    CHECK(ar.display_left_header == ar.rival_header && ar.display_right_header == ar.home_header);
    CHECK(ar.display_left_xi.size() == 11u && ar.display_right_xi.size() == 11u);
    CHECK(ar.display_right_xi[10].is_captain && ar.display_left_xi[10].is_rival_ace);

    // 4. Japanese labels + --preview-lineup flag.
    extras.set_preview_lineup(true);
    CHECK(extras.preview_lineup());
    const auto ja = extras.build_match_lineup_scouting_view(
        st, bench, flow, false, captain::ClassicLanguage::japanese);
    CHECK(ja.active && !ja.right_to_left && ja.home_xi[10].role_or_move == L"\u4E3B\u5C06");
}

void test_block66_action_menu_clash_card() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::MatchRuntimeState st{};
    captain::MatchContent content{};
    st.session.current.field.ball_owner = 10u;
    st.session.current.field.roster[10].type = 1u;
    st.session.current.field.roster[10].level = 5u;
    st.session.current.field.roster[10].stamina = 900u;
    st.session.current.field.roster[12].type = 12u;
    st.session.current.field.roster[12].level = 3u;
    st.session.current.field.roster[12].stamina = 420u;

    // 1. Inactive in open-field phase without --preview-action-menu.
    const auto idle = extras.build_action_menu_card_view(st, content, captain::ClassicLanguage::english);
    CHECK(!idle.active);

    // 2. Live human_action_menu with Shot selected.
    st.session.phase = captain::FieldSessionPhase::human_action_menu;
    st.session.action = captain::ActionContext{};
    st.session.action->action = 0u; // Shot
    st.session.action->power = 96u;
    st.session.scheduling.emplace();
    st.session.scheduling->selected_ids[0] = 12u;

    const auto en_live = extras.build_action_menu_card_view(st, content, captain::ClassicLanguage::english);
    CHECK(en_live.active && !en_live.right_to_left);
    CHECK(en_live.carrier_slot == 10u && en_live.defender_slot == 12u);
    CHECK(en_live.options.size() == 5u);
    CHECK(en_live.options[0].action_code == 2u && !en_live.options[0].selected);
    CHECK(en_live.options[3].action_code == 0u && en_live.options[3].selected);
    CHECK(en_live.action_power == 96u && en_live.defense_pressure > 0u);
    CHECK(en_live.selected_affordable && en_live.guts_status_badge == L"READY");
    CHECK(en_live.remaining_guts == static_cast<std::uint16_t>(900u - en_live.selected_cost));

    // 3. SpecialMoveSessionContext denied -> LOW GUTS.
    st.session.phase = captain::FieldSessionPhase::field;
    st.session.action.reset();
    st.session.special_move_context = captain::SpecialMoveSessionContext{};
    st.session.special_move_context->menu = captain::SpecialMoveMenuState{};
    st.session.special_move_context->menu->actor_slot = 10u;
    st.session.special_move_context->menu->chooser.cursor = 1u;
    st.session.special_move_context->menu->stage = captain::SpecialMoveMenuStage::denied;
    st.session.special_move_context->menu->inspection.emplace();
    st.session.special_move_context->menu->inspection->raw_cost = 240u;
    st.session.special_move_context->menu->inspection->affordable = false;
    st.session.current.field.roster[10].stamina = 120u;

    const auto en_denied = extras.build_action_menu_card_view(st, content, captain::ClassicLanguage::english);
    CHECK(en_denied.active && !en_denied.selected_affordable);
    CHECK(en_denied.guts_status_badge == L"LOW GUTS");
    CHECK(en_denied.remaining_guts == 0u);
    CHECK(en_denied.options[4].action_code == 6u && en_denied.options[4].selected && !en_denied.options[4].affordable);

    // 4. Arabic RTL mirroring + --preview-action-menu flag + Japanese labels.
    st.session.special_move_context.reset();
    st.session.current.field.roster[10].stamina = 900u;
    extras.set_preview_action_menu(true);
    CHECK(extras.preview_action_menu());
    const auto ar = extras.build_action_menu_card_view(st, content, captain::ClassicLanguage::arabic);
    CHECK(ar.active && ar.right_to_left);
    CHECK(!ar.display_left_is_carrier);
    CHECK(ar.display_left_badge == ar.defender_badge && ar.display_right_badge == ar.carrier_badge);
    CHECK(ar.display_left_portrait.actor_id == ar.defender_portrait.actor_id);
    CHECK(ar.display_right_portrait.actor_id == ar.carrier_portrait.actor_id);

    const auto ja = extras.build_action_menu_card_view(st, content, captain::ClassicLanguage::japanese);
    CHECK(ja.active && !ja.right_to_left && ja.selected_affordable);
    CHECK(ja.guts_status_badge == L"\u767A\u52D5\u53EF");
    CHECK(ja.options[0].label == captain::classic_action_label(
        captain::ClassicActionMenuKind::attack, 2u, captain::ClassicLanguage::japanese));
}

void test_block68_penalty_shootout_card() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::MatchRuntimeState st{};
    captain::ClassicMatchFlowState flow{};
    for (std::uint8_t s = 0u; s < 22u; ++s) {
        st.session.current.field.roster[s].type = static_cast<std::uint8_t>((s % 20u) + 1u);
        st.session.current.field.roster[s].level = 4u;
        st.session.current.field.roster[s].stamina = 640u;
    }

    // 1. Inactive in regular open-field state without --preview-pk-shootout.
    const auto idle = extras.build_penalty_shootout_view(
        st, flow, captain::ClassicLanguage::english);
    CHECK(!idle.active);

    // 2. Live penalties flow state (Round 4/5, 2 : 1, Home kicking).
    flow.stage = captain::ClassicMatchFlowStage::penalties;
    flow.penalties.emplace();
    flow.penalties->tally.current_side = 0u;
    flow.penalties->tally.home_taken = 3u;
    flow.penalties->tally.away_taken = 3u;
    flow.penalties->tally.home_scored = 2u;
    flow.penalties->tally.away_scored = 1u;
    constexpr auto dir_c = captain::ClassicPenaltyDirection::center;
    flow.penalties->history = {
        {0u, 10u, 11u, dir_c, dir_c, true}, {11u, 20u, 0u, dir_c, dir_c, true},
        {0u, 9u, 11u, dir_c, dir_c, false}, {11u, 19u, 0u, dir_c, dir_c, false},
        {0u, 8u, 11u, dir_c, dir_c, true}, {11u, 18u, 0u, dir_c, dir_c, false},
    };
    st.session.original_penalty.emplace();
    st.session.original_penalty->cursor624 = std::uint8_t{0u}; // Left aim

    const auto en_live = extras.build_penalty_shootout_view(
        st, flow, captain::ClassicLanguage::english);
    CHECK(en_live.active && !en_live.right_to_left && !en_live.sudden_death);
    CHECK(en_live.round_number == 4u && en_live.round_badge == L"ROUND 4/5");
    CHECK(en_live.home_scored == 2u && en_live.away_scored == 1u);
    CHECK(en_live.selected_direction == 0u && en_live.direction_labels[0] == L"LEFT");
    CHECK(en_live.display_left_marks[0] == L'O' && en_live.display_left_marks[1] == L'X' && en_live.display_left_marks[2] == L'O');
    CHECK(en_live.display_right_marks[0] == L'O' && en_live.display_right_marks[1] == L'X' && en_live.display_right_marks[2] == L'X');

    // 3. Sudden Death transition (Round 6+, 5 : 5).
    flow.penalties->tally.home_taken = 5u;
    flow.penalties->tally.away_taken = 5u;
    flow.penalties->tally.home_scored = 5u;
    flow.penalties->tally.away_scored = 5u;
    st.session.original_penalty->stage = captain::ClassicOriginalPenaltyStage::sudden_death_presentation;
    const auto sd_en = extras.build_penalty_shootout_view(
        st, flow, captain::ClassicLanguage::english);
    CHECK(sd_en.active && sd_en.sudden_death && sd_en.round_number == 6u);
    CHECK(sd_en.round_badge == L"SUDDEN DEATH  \u00B7  R6");

    // 4. --preview-pk-shootout + Arabic RTL mirrored scorecard/portraits + Japanese.
    flow.stage = captain::ClassicMatchFlowStage::playing;
    flow.penalties.reset();
    st.session.original_penalty.reset();
    extras.set_preview_pk_shootout(true);
    CHECK(extras.preview_pk_shootout());

    const auto ar = extras.build_penalty_shootout_view(
        st, flow, captain::ClassicLanguage::arabic);
    CHECK(ar.active && ar.right_to_left && !ar.display_left_is_kicker);
    CHECK(ar.display_left_badge == ar.keeper_badge && ar.display_right_badge == ar.kicker_badge);
    CHECK(ar.display_left_portrait.actor_id == ar.keeper_portrait.actor_id);
    CHECK(ar.display_right_portrait.actor_id == ar.kicker_portrait.actor_id);
    CHECK(ar.display_left_marks[4] == L'O' && ar.display_right_marks[4] == L'O');
    CHECK(ar.direction_labels[0] == L"\u064A\u0633\u0627\u0631" && ar.direction_labels[2] == L"\u064A\u0645\u064A\u0646");

    const auto ja = extras.build_penalty_shootout_view(
        st, flow, captain::ClassicLanguage::japanese);
    CHECK(ja.active && !ja.right_to_left && ja.round_badge == L"\u7B2C4/5\u56DE");
    CHECK(ja.direction_labels[0] == L"\u5DE6" && ja.direction_labels[1] == L"\u4E2D\u592E" && ja.direction_labels[2] == L"\u53F3");
}

void test_block70_story_cutscene_vignette_card() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::ClassicHostStoryController story;
    captain::MatchRuntimeState st{};
    captain::ClassicMatchFlowState flow{};

    // 1. Inactive by default without --preview-story-cutscene or active story runner.
    const auto idle = extras.build_story_cutscene_view(
        st, story, flow, captain::ClassicLanguage::english);
    CHECK(!idle.active);

    // 2. Preview Story Cutscene renders built-in Captain Tsubasa II intro in EN / AR(RTL) / JA.
    extras.set_preview_story_cutscene(true);
    CHECK(extras.preview_story_cutscene());
    const auto en = extras.build_story_cutscene_view(
        st, story, flow, captain::ClassicLanguage::english);
    CHECK(en.active && !en.right_to_left && en.speaker_on_display_left);
    CHECK(en.speaker_name == L"Tsubasa Ozora");
    CHECK(en.stage_chapter_pill == L"CHAPTER 01  \u00B7  KICKOFF");
    CHECK(en.page_indicator == L"1/2");
    CHECK(!en.dialogue_body.empty());

    // Arabic RTL mirrors speaker to the right and keeps Japanese transliterated name.
    const auto ar = extras.build_story_cutscene_view(
        st, story, flow, captain::ClassicLanguage::arabic);
    CHECK(ar.active && ar.right_to_left && !ar.speaker_on_display_left);
    CHECK(ar.speaker_name == L"\u062A\u0633\u0648\u0628\u0627\u0633\u0627 \u0623\u0648\u0632\u0648\u0631\u0627");
    CHECK(ar.display_left_portrait.actor_id == ar.rival_portrait.actor_id);
    CHECK(ar.display_right_portrait.actor_id == ar.player_portrait.actor_id);

    const auto ja = extras.build_story_cutscene_view(
        st, story, flow, captain::ClassicLanguage::japanese);
    CHECK(ja.active && !ja.right_to_left && ja.speaker_name == L"\u5927\u7A7A\u7FFC");
    CHECK(ja.stage_chapter_pill == L"\u7B2C1\u7AE0  \u00B7  \u30AD\u30C3\u30AF\u30AA\u30D5");

    // 3. Respects mod-pack story_pack.json when loaded into ClassicHostStoryController.
    const std::filesystem::path mod_story =
        std::filesystem::path("examples/classic_mod_kit/story_pack.json");
    if (std::filesystem::exists(mod_story)) {
        story.load_story_pack(mod_story);
        const auto mod_en = extras.build_story_cutscene_view(
            st, story, flow, captain::ClassicLanguage::english);
        CHECK(mod_en.active && mod_en.scene_id == "starter_kickoff");
        CHECK(mod_en.dialogue_body.find(L"Classic Mod Kit") != std::wstring::npos);

        flow.stage = captain::ClassicMatchFlowStage::interval;
        const auto ht_ja = extras.build_story_cutscene_view(
            st, story, flow, captain::ClassicLanguage::japanese);
        CHECK(ht_ja.active && ht_ja.scene_id == "starter_halftime");
        CHECK(ht_ja.speaker_name == L"\u4E09\u6749\u6DF3");
    }
}

void test_block72_ergonomics_multipage_tactics_audio() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::ClassicHostStoryController story;
    captain::MatchRuntimeState st{};
    captain::ClassicMatchFlowState flow{};
    captain::ClassicMatchStats stats{};

    // 1. Multi-page Story Cutscene stepping: page 1/2 (Tsubasa) -> page 2/2 (Misaki) -> close.
    extras.set_preview_story_cutscene(true);
    CHECK(extras.story_cutscene_page_count(story, flow) == 2u);
    const auto p1 = extras.build_story_cutscene_view(
        st, story, flow, captain::ClassicLanguage::english);
    CHECK(p1.active && p1.page_index == 0u && p1.page_indicator == L"1/2");
    CHECK(p1.speaker_name == L"Tsubasa Ozora");
    CHECK(p1.speaker_on_display_left);

    CHECK(extras.advance_story_cutscene_page(story, flow));
    const auto p2 = extras.build_story_cutscene_view(
        st, story, flow, captain::ClassicLanguage::english);
    CHECK(p2.active && p2.page_index == 1u && p2.page_indicator == L"2/2");
    CHECK(p2.speaker_name == L"Taro Misaki");
    CHECK(!p2.speaker_on_display_left);

    const auto p2_ar = extras.build_story_cutscene_view(
        st, story, flow, captain::ClassicLanguage::arabic);
    CHECK(p2_ar.active && p2_ar.right_to_left && p2_ar.page_index == 1u);
    CHECK(p2_ar.speaker_name == L"\u062A\u0627\u0631\u0648 \u0645\u064A\u0633\u0627\u0643\u064A");

    CHECK(!extras.advance_story_cutscene_page(story, flow));
    CHECK(!extras.preview_story_cutscene() && extras.story_cutscene_page() == 0u);

    // 2. Unified Tactics Tab cycling across LTR (EN/JA) vs Arabic RTL mirroring + Match Stats tab.
    CHECK(extras.tactics_workspace_tab() == captain::ClassicTacticsWorkspaceTab::formation);
    // Tab cycle always advances 0 -> 1 -> 2 -> 0 regardless of RTL.
    CHECK(extras.step_tactics_workspace_tab(1, captain::ClassicLanguage::arabic, true) ==
          captain::ClassicTacticsWorkspaceTab::substitution);
    CHECK(extras.step_tactics_workspace_tab(1, captain::ClassicLanguage::arabic, true) ==
          captain::ClassicTacticsWorkspaceTab::match_stats);
    CHECK(extras.step_tactics_workspace_tab(1, captain::ClassicLanguage::arabic, true) ==
          captain::ClassicTacticsWorkspaceTab::formation);

    // LTR RB/E (+1) moves Formation -> Substitution -> Match Stats; LB/Q (-1) goes back.
    CHECK(extras.step_tactics_workspace_tab(1, captain::ClassicLanguage::english, false) ==
          captain::ClassicTacticsWorkspaceTab::substitution);
    CHECK(extras.step_tactics_workspace_tab(-1, captain::ClassicLanguage::english, false) ==
          captain::ClassicTacticsWorkspaceTab::formation);

    // Arabic RTL mirrors shoulder/Q/E direction: LB/Q (-1) steps visually leftward Formation -> Substitution.
    CHECK(extras.step_tactics_workspace_tab(-1, captain::ClassicLanguage::arabic, false) ==
          captain::ClassicTacticsWorkspaceTab::substitution);
    CHECK(extras.step_tactics_workspace_tab(-1, captain::ClassicLanguage::arabic, false) ==
          captain::ClassicTacticsWorkspaceTab::match_stats);

    const auto ms_tab = extras.build_match_stats_summary(
        st, stats, flow, captain::ClassicLanguage::english, true);
    CHECK(ms_tab.active && !ms_tab.is_halftime);

    // 3. Unified menu & whistle audio feedback mapping (zero-alloc & silent under --no-audio).
    CHECK(captain::ClassicHostOfflineExtras::audio_cue_for_host_feedback(
              captain::ClassicHostFeedbackCue::tab_flip) ==
          captain::ClassicAudioCue::menu_cursor);
    CHECK(captain::ClassicHostOfflineExtras::audio_cue_for_host_feedback(
              captain::ClassicHostFeedbackCue::whistle_kickoff) ==
          captain::ClassicAudioCue::referee_whistle_short);
    CHECK(captain::ClassicHostOfflineExtras::audio_cue_for_host_feedback(
              captain::ClassicHostFeedbackCue::whistle_halftime) ==
          captain::ClassicAudioCue::referee_whistle_long);

    captain::ClassicAudioMixer mixer;
    mixer.set_headless_silent(true);
    captain::ClassicHostOfflineExtras::emit_host_feedback_audio(
        mixer, captain::ClassicHostFeedbackCue::whistle_kickoff);
    captain::ClassicHostOfflineExtras::emit_host_feedback_audio(
        mixer, captain::ClassicHostFeedbackCue::tab_flip);
    CHECK(mixer.is_headless_silent());
}

void test_block74_interactive_subs_and_post_match_flow() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::ClassicAudioMixer mixer;
    mixer.set_headless_silent(true);

    // 1. Live bench substitution execution updates FieldState, ClassicBenchState, campaign->reserves, and toast.
    captain::MatchRuntimeState st{};
    st.session.campaign = captain::ClassicCampaignSessionContext{};
    st.session.campaign->reserves.emplace();
    for (std::uint8_t i = 0u; i < 11u; ++i) {
        st.session.current.field.roster[i] = {static_cast<std::uint8_t>(i + 1u), std::uint8_t{2u}, std::uint16_t{420u}};
    }
    captain::ClassicBenchState bench{};
    bench.campaign = std::uint8_t{2u};
    bench.max_substitutions = std::uint8_t{3u};
    bench.slots[0] = {std::uint8_t{12u}, std::uint8_t{3u}, std::uint16_t{580u}};
    bench.slots[1] = {std::uint8_t{13u}, std::uint8_t{2u}, std::uint16_t{540u}};
    bench.slots[2] = {std::uint8_t{14u}, std::uint8_t{2u}, std::uint16_t{500u}};
    bench.slots[3] = {std::uint8_t{17u}, std::uint8_t{3u}, std::uint16_t{560u}};
    bench.slots[8] = {std::uint8_t{18u}, std::uint8_t{2u}, std::uint16_t{600u}};
    for (std::size_t i = 0u; i < captain::kClassicBenchSlotCount; ++i) {
        (*st.session.campaign->reserves)[i] = {bench.slots[i].type, bench.slots[i].level, bench.slots[i].stamina};
    }

    const auto sub1 = extras.apply_classic_bench_substitution(
        st, bench, std::uint8_t{9u}, 0u, captain::ClassicLanguage::english, mixer);
    CHECK(sub1.applied && !sub1.blocked_limit && !sub1.blocked_subbed);
    CHECK(sub1.incoming_type == 12u && sub1.subs_remaining == 2u);
    CHECK(bench.substitutions_used == 1u);
    CHECK(st.session.current.field.roster[9].type == 12u);
    CHECK((*st.session.campaign->reserves)[0].type == 10u);
    CHECK(sub1.toast_text.find(L"Subs Left: 2/3") != std::wstring::npos);

    captain::MatchContent empty_content{};
    const auto sub_view_en = extras.build_substitution_overlay_view(
        st, bench, empty_content, true, false, std::uint8_t{9u}, 0u, captain::ClassicLanguage::english);
    CHECK(sub_view_en.active && !sub_view_en.feedback_is_error);
    CHECK(sub_view_en.feedback_toast == sub1.toast_text);

    // 2. Re-entry of subbed-out player (#10 now sitting in bench.slots[0]) is blocked atomically.
    const auto before_reentry_field = st.session.current.field;
    const auto before_reentry_bench = bench;
    const auto blocked_reentry = extras.apply_classic_bench_substitution(
        st, bench, std::uint8_t{8u}, 0u, captain::ClassicLanguage::arabic, mixer);
    CHECK(!blocked_reentry.applied && blocked_reentry.blocked_subbed && !blocked_reentry.blocked_limit);
    CHECK(st.session.current.field.roster[8].type == before_reentry_field.roster[8].type);
    CHECK(bench.substitutions_used == before_reentry_bench.substitutions_used);
    const auto sub_view_ar = extras.build_substitution_overlay_view(
        st, bench, empty_content, true, true, std::uint8_t{8u}, 0u, captain::ClassicLanguage::arabic);
    CHECK(sub_view_ar.active && sub_view_ar.right_to_left && sub_view_ar.feedback_is_error);
    CHECK(!sub_view_ar.feedback_toast.empty());

    // 3. Apply remaining 2 subs -> 4th substitution hits Classic 3/3 limit atomically (JA toast).
    const auto sub2 = extras.apply_classic_bench_substitution(
        st, bench, std::uint8_t{8u}, 1u, captain::ClassicLanguage::japanese, mixer);
    CHECK(sub2.applied && sub2.subs_remaining == 1u);
    const auto sub3 = extras.apply_classic_bench_substitution(
        st, bench, std::uint8_t{7u}, 2u, captain::ClassicLanguage::japanese, mixer);
    CHECK(sub3.applied && sub3.subs_remaining == 0u && bench.substitutions_used == 3u);
    const auto blocked_cap = extras.apply_classic_bench_substitution(
        st, bench, std::uint8_t{6u}, 3u, captain::ClassicLanguage::japanese, mixer);
    CHECK(!blocked_cap.applied && blocked_cap.blocked_limit && blocked_cap.subs_remaining == 0u);
    CHECK(st.session.current.field.roster[6].type == 7u);
    CHECK(bench.substitutions_used == 3u);
    const auto sub_view_ja = extras.build_substitution_overlay_view(
        st, bench, empty_content, true, true, std::uint8_t{6u}, 3u, captain::ClassicLanguage::japanese);
    CHECK(sub_view_ja.feedback_is_error && sub_view_ja.feedback_toast.find(L"3/3") != std::wstring::npos);

    // 4. Smooth 2-step post-match flow: result_summary -> xp_levelup -> Stage N+1 intro.
    captain::ShotContent shot{};
    captain::ExperienceContent xp_content{};
    xp_content.campaign_offsets = {0u, 35u, 35u};
    xp_content.player_mappings.fill(0xFFu);
    for (std::uint8_t type = 1u; type <= 34u; ++type) {
        xp_content.player_mappings[type] = static_cast<std::uint8_t>((type - 1u) % 10u);
    }
    shot.experience = xp_content;
    auto fixtures = std::make_shared<captain::ClassicFixtureCatalog>();
    for (std::size_t i = 0; i < 11u; ++i) {
        fixtures->home_seeds[i] = static_cast<std::uint8_t>(i + 1u);
        fixtures->home_seeds[12u + i] = static_cast<std::uint8_t>(i + 12u);
        fixtures->home_seeds[24u + i] = static_cast<std::uint8_t>(i + 23u);
    }
    fixtures->home_seeds[11] = 0u;
    fixtures->home_seeds[23] = 2u;
    fixtures->home_seeds[45] = 1u;
    for (std::size_t i = 0; i < 10u; ++i) fixtures->home_seeds[35u + i] = static_cast<std::uint8_t>(15u + i);
    for (std::size_t stage = 0; stage < 34u; ++stage) {
        fixtures->team_records[stage] = std::vector<std::uint8_t>{0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 15u};
    }
    shot.classic_fixtures = fixtures;
    shot.world_step = captain::WorldStepContent{};
    shot.field_players.team_types.assign(64u, 10u);
    shot.goalkeepers.team_types.assign(32u, 1u);
    captain::MatchContent content{};
    content.data = shot;

    captain::MatchRuntimeState fin{};
    fin.demo_rng = 0x24681357u;
    fin.session.phase = captain::FieldSessionPhase::match_result_pending;
    fin.session.score = captain::MatchScoreContext{3u, 1u, 1u};
    fin.session.experience = captain::ExperienceState{};
    fin.session.experience->opponent_stage = 0u;
    fin.session.experience->campaign = 0u;
    fin.session.experience->totals[9] = 265u;
    fin.session.current.field.roster[10] = {10u, 4u, 520u};
    fin.session.campaign = captain::ClassicCampaignSessionContext{};
    fin.session.campaign->last_result = captain::ClassicCompletedMatchRecord{};
    fin.session.campaign->last_result->finished_stage26 = 0u;
    fin.session.campaign->last_result->goals = {3u, 1u};
    fin.session.campaign->last_result->route = captain::ClassicResultRoute::home_win_scene;
    fin.session.campaign->last_result->resumed_stage26 = std::uint8_t{1u};
    fin.session.campaign->last_result->changed_types = {10u};

    captain::ClassicMatchFlowState flow{};
    flow.stage = captain::ClassicMatchFlowStage::finished;
    flow.original.stage = 0u;
    flow.home_goals = 3u;
    flow.away_goals = 1u;
    flow.result_route = captain::ClassicResultRoute::home_win_scene;

    CHECK(extras.post_match_flow_step() == captain::ClassicPostMatchFlowStep::result_summary);
    const auto step1 = extras.step_post_match_result_flow(
        fin, content, std::nullopt, extras.difficulty().id, std::nullopt, flow.result_route, mixer);
    CHECK(step1.handled && step1.show_xp_card && !step1.advanced_to_next_stage);
    CHECK(extras.post_match_flow_step() == captain::ClassicPostMatchFlowStep::xp_levelup);

    const auto xp_card = extras.build_xp_progression_card(
        fin, flow, content, captain::ClassicLanguage::english, nullptr, true);
    CHECK(xp_card.active && xp_card.leveled_up && xp_card.level_after == 4u);

    extras.reset_post_match_flow_step();
    CHECK(extras.post_match_flow_step() == captain::ClassicPostMatchFlowStep::result_summary);
    const auto step1_again = extras.step_post_match_result_flow(
        fin, content, std::nullopt, extras.difficulty().id, std::nullopt, flow.result_route, mixer);
    CHECK(step1_again.show_xp_card);

    const auto step2 = extras.step_post_match_result_flow(
        fin, content, std::nullopt, extras.difficulty().id, std::nullopt, flow.result_route, mixer);
    CHECK(step2.handled && step2.advanced_to_next_stage && !step2.campaign_completed);
    CHECK(extras.post_match_flow_step() == captain::ClassicPostMatchFlowStep::result_summary);
    CHECK(extras.campaign_loop().intro_active());
    CHECK(fin.session.experience && fin.session.experience->opponent_stage == 1u);
}

void test_block76_halftime_briefing_and_audio_state_routing() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::MatchRuntimeState st{};
    captain::ClassicMatchFlowState flow{};
    for (std::uint8_t i = 0u; i < 11u; ++i) {
        st.session.current.field.roster[i] = {static_cast<std::uint8_t>(i + 1u), std::uint8_t{2u}, std::uint16_t{420u}};
    }

    // 1. Inactive during normal kickoff/playing state.
    flow.stage = captain::ClassicMatchFlowStage::playing;
    st.session.phase = captain::FieldSessionPhase::kickoff_control_pending;
    CHECK(!extras.build_halftime_briefing_view(st, flow, captain::ClassicLanguage::english).active);

    // 2. Active during halftime interval with urgent low-guts alert across EN / AR(RTL) / JA.
    flow.stage = captain::ClassicMatchFlowStage::interval;
    st.session.phase = captain::FieldSessionPhase::observed_period_display;
    st.session.current.field.roster[9].stamina = 85u;
    st.session.current.field.roster[10].stamina = 140u;

    const auto ht_en = extras.build_halftime_briefing_view(st, flow, captain::ClassicLanguage::english);
    CHECK(ht_en.active && !ht_en.right_to_left && ht_en.has_fatigue_alert);
    CHECK(ht_en.low_guts_count == 2u && ht_en.most_fatigued_slot == 9u && ht_en.min_stamina == 85u);
    CHECK(ht_en.fatigue_alert_line.find(L"Fatigue Alert (2)") != std::wstring::npos);
    CHECK(ht_en.coach_hint.find(L"T: Open Subs/Tactics") != std::wstring::npos);

    const auto ht_ar = extras.build_halftime_briefing_view(st, flow, captain::ClassicLanguage::arabic);
    CHECK(ht_ar.active && ht_ar.right_to_left && ht_ar.has_fatigue_alert);
    CHECK(ht_ar.fatigue_alert_line.find(L"\u202A" L"85\u202C") != std::wstring::npos);
    CHECK(!ht_ar.recovery_pill.empty());

    const auto ht_ja = extras.build_halftime_briefing_view(st, flow, captain::ClassicLanguage::japanese);
    CHECK(ht_ja.active && !ht_ja.right_to_left && ht_ja.has_fatigue_alert);
    CHECK(ht_ja.fatigue_alert_line.find(L"\u75B2\u52B4\u8B66\u544A") != std::wstring::npos);

    // Non-original difficulty bonus reflects +N% HT recovery pill and fit squad clears alert.
    extras.cycle_difficulty(1);
    CHECK(extras.difficulty().id == captain::agy::DifficultyProfileId::story);
    st.session.current.field.roster[9].stamina = 340u;
    st.session.current.field.roster[10].stamina = 360u;
    const auto ht_fit = extras.build_halftime_briefing_view(st, flow, captain::ClassicLanguage::english);
    CHECK(ht_fit.active && !ht_fit.has_fatigue_alert && ht_fit.recovery_bonus_pct > 0);
    CHECK(ht_fit.fatigue_alert_line.find(L"Squad Fit") != std::wstring::npos);

    // 3. State-driven audio cue selection across match phases.
    captain::MatchRuntimeState aud{};
    captain::ClassicMatchFlowState aud_flow{};
    aud_flow.stage = captain::ClassicMatchFlowStage::playing;
    aud_flow.period = captain::ClassicMatchPeriod::first_half;
    aud.session.phase = captain::FieldSessionPhase::kickoff_control_pending;
    aud.session.current.clock.remaining = 200u;
    aud.session.current.field.side = 0u;

    const auto sel_match = captain::ClassicHostOfflineExtras::select_classic_host_bgm_cue(
        aud, aud_flow, false, false, false, false);
    CHECK(sel_match.state == captain::ClassicAudioCueState::bgm_match &&
          sel_match.bgm_cue == captain::ClassicAudioCue::home_possession_bgm);

    const auto sel_story = captain::ClassicHostOfflineExtras::select_classic_host_bgm_cue(
        aud, aud_flow, true, false, false, false);
    CHECK(sel_story.state == captain::ClassicAudioCueState::bgm_story &&
          sel_story.bgm_cue == captain::ClassicAudioCue::pre_match_briefing);

    const auto sel_intro = captain::ClassicHostOfflineExtras::select_classic_host_bgm_cue(
        aud, aud_flow, false, true, false, false);
    CHECK(sel_intro.state == captain::ClassicAudioCueState::bgm_story);

    // Final 30s & trailing late in 2nd half select bgm_tension.
    aud.session.current.clock.remaining = 24u;
    const auto sel_final30 = captain::ClassicHostOfflineExtras::select_classic_host_bgm_cue(
        aud, aud_flow, false, false, false, false);
    CHECK(sel_final30.state == captain::ClassicAudioCueState::bgm_tension &&
          sel_final30.bgm_cue == captain::ClassicAudioCue::penalty_area_tension_bgm);

    aud.session.current.clock.remaining = 75u;
    aud_flow.period = captain::ClassicMatchPeriod::second_half;
    aud.session.score = captain::MatchScoreContext{1u, 2u, 1u};
    const auto sel_trailing = captain::ClassicHostOfflineExtras::select_classic_host_bgm_cue(
        aud, aud_flow, false, false, false, false);
    CHECK(sel_trailing.state == captain::ClassicAudioCueState::bgm_tension);

    // Special Move duel selects sfx_special + special_shot_charge.
    aud.session.phase = captain::FieldSessionPhase::keeper_presentation_pending;
    const auto sel_special = captain::ClassicHostOfflineExtras::select_classic_host_bgm_cue(
        aud, aud_flow, false, false, false, false);
    CHECK(sel_special.state == captain::ClassicAudioCueState::sfx_special &&
          sel_special.bgm_cue == captain::ClassicAudioCue::special_duel_bgm &&
          sel_special.one_shot_sfx == captain::ClassicAudioCue::special_shot_charge);

    // Goal celebration & Victory/Defeat routing.
    aud.session.phase = captain::FieldSessionPhase::goal_celebration_pending;
    const auto sel_goal = captain::ClassicHostOfflineExtras::select_classic_host_bgm_cue(
        aud, aud_flow, false, false, false, false);
    CHECK(sel_goal.state == captain::ClassicAudioCueState::bgm_victory &&
          sel_goal.bgm_cue == captain::ClassicAudioCue::victory_result_bgm);

    aud.session.phase = captain::FieldSessionPhase::match_result_pending;
    aud_flow.stage = captain::ClassicMatchFlowStage::finished;
    const auto sel_defeat = captain::ClassicHostOfflineExtras::select_classic_host_bgm_cue(
        aud, aud_flow, false, false, false, false);
    CHECK(sel_defeat.state == captain::ClassicAudioCueState::bgm_defeat &&
          sel_defeat.bgm_cue == captain::ClassicAudioCue::defeat_result_bgm);

    // Sync under --no-audio headless silent mixer stays deterministic and silent.
    captain::ClassicAudioMixer mixer;
    mixer.set_headless_silent(true);
    const auto synced = extras.sync_host_audio_state(aud, aud_flow, false, std::nullopt, mixer);
    CHECK(synced.state == captain::ClassicAudioCueState::bgm_defeat);
    CHECK(mixer.is_headless_silent());
}

void test_block78_event_toasts_and_post_match_hints() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::MatchRuntimeState st{};
    captain::ClassicMatchFlowState flow{};
    flow.stage = captain::ClassicMatchFlowStage::playing;
    flow.period = captain::ClassicMatchPeriod::first_half;
    st.session.phase = captain::FieldSessionPhase::kickoff_control_pending;

    // 1. Normal kickoff has no toast active (preserves unflagged --render-check frames).
    CHECK(!extras.build_event_toast_view(st, flow, captain::ClassicLanguage::english).active);

    // 2. Extra-Time 1st & 2nd half toasts across EN / AR(RTL) / JA.
    flow.period = captain::ClassicMatchPeriod::extra_first_half;
    const auto et1_en = extras.build_event_toast_view(st, flow, captain::ClassicLanguage::english);
    CHECK(et1_en.active && et1_en.kind == captain::ClassicEventToastKind::extra_time);
    CHECK(et1_en.label.find(L"EXTRA TIME 1ST") != std::wstring::npos);

    flow.period = captain::ClassicMatchPeriod::extra_second_half;
    const auto et2_ar = extras.build_event_toast_view(st, flow, captain::ClassicLanguage::arabic);
    const auto et2_ja = extras.build_event_toast_view(st, flow, captain::ClassicLanguage::japanese);
    CHECK(et2_ar.active && et2_ar.right_to_left && et2_ar.kind == captain::ClassicEventToastKind::extra_time);
    CHECK(et2_ja.active && !et2_ja.right_to_left && et2_ja.label.find(L"\u5EF6\u9577\u5F8C\u534A") != std::wstring::npos);

    // 3. Keeper stun / rebound / catch telemetry toast derived strictly from field/phase state.
    flow.period = captain::ClassicMatchPeriod::first_half;
    st.session.current.field.keepers[1].stun = 3u;
    const auto stun_en = extras.build_event_toast_view(st, flow, captain::ClassicLanguage::english);
    CHECK(stun_en.active && stun_en.kind == captain::ClassicEventToastKind::keeper_stun);
    CHECK(stun_en.label.find(L"GK STUNNED") != std::wstring::npos);

    st.session.current.field.keepers[1].stun = 0u;
    st.session.phase = captain::FieldSessionPhase::keeper_punch_recovery;
    const auto reb_ar = extras.build_event_toast_view(st, flow, captain::ClassicLanguage::arabic);
    CHECK(reb_ar.active && reb_ar.right_to_left && reb_ar.kind == captain::ClassicEventToastKind::keeper_stun);

    st.session.phase = captain::FieldSessionPhase::keeper_possession;
    const auto catch_ja = extras.build_event_toast_view(st, flow, captain::ClassicLanguage::japanese);
    CHECK(catch_ja.active && catch_ja.kind == captain::ClassicEventToastKind::keeper_stun);
    st.session.phase = captain::FieldSessionPhase::kickoff_control_pending;

    // 4. Quick-action feedback toasts (Shader, Audio Mute/Unmute, Quick-Save, Sub Confirmed) & TTL expiry.
    extras.cycle_shader();
    extras.notify_shader_switched(captain::ClassicLanguage::english);
    const auto sh_toast = extras.build_event_toast_view(st, flow, captain::ClassicLanguage::english);
    CHECK(sh_toast.active && sh_toast.kind == captain::ClassicEventToastKind::shader_switched);
    CHECK(sh_toast.label.find(L"Shader:") != std::wstring::npos);

    extras.notify_audio_toggled(true, captain::ClassicLanguage::japanese);
    const auto mut_toast = extras.build_event_toast_view(st, flow, captain::ClassicLanguage::japanese);
    CHECK(mut_toast.active && mut_toast.kind == captain::ClassicEventToastKind::audio_toggled);

    extras.notify_quick_saved(0u, captain::ClassicLanguage::arabic);
    const auto sav_toast = extras.build_event_toast_view(st, flow, captain::ClassicLanguage::arabic);
    CHECK(sav_toast.active && sav_toast.right_to_left && sav_toast.kind == captain::ClassicEventToastKind::quick_saved);
    CHECK(sav_toast.label.find(L"\u202A" L"1\u202C") != std::wstring::npos);

    for (unsigned f = 0u; f < 160u; ++f) {
        extras.tick_event_toast();
    }
    CHECK(!extras.event_toast_active());
    CHECK(!extras.build_event_toast_view(st, flow, captain::ClassicLanguage::english).active);
}

void test_block80_carrier_matchup_card_and_unified_toasts() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::MatchRuntimeState st{};
    st.session.current.field.ball_owner = 10u;
    st.session.current.field.roster[10] = {10u, std::uint8_t{3u}, std::uint16_t{420u}};

    // 1. Unflagged --render-check mode hides carrier strip when selected_defenders == 0 & no preview/special.
    extras.set_render_check_active(true);
    CHECK(!extras.build_carrier_status_card(st, captain::ClassicLanguage::english).active);

    // 2. Live gameplay mode enables carrier special-move affordability & defender pressure telemetry.
    extras.set_render_check_active(false);
    st.session.current.field.selected_defenders = 0u;
    const auto open_en = extras.build_carrier_status_card(st, captain::ClassicLanguage::english);
    CHECK(open_en.active && open_en.special_affordable && open_en.defender_count == 0u);
    CHECK(open_en.move_badge.find(L"READY") != std::wstring::npos);
    CHECK(open_en.pressure_badge == L"Open Space");

    st.session.current.field.selected_defenders = 1u;
    const auto one_ar = extras.build_carrier_status_card(st, captain::ClassicLanguage::arabic);
    CHECK(one_ar.active && one_ar.right_to_left && one_ar.defender_count == 1u);
    CHECK(one_ar.pressure_badge.find(L"\u202A" L"1v1\u202C") != std::wstring::npos);

    st.session.current.field.selected_defenders = 3u;
    st.session.current.field.roster[10].stamina = 60u;
    const auto cont_ja = extras.build_carrier_status_card(st, captain::ClassicLanguage::japanese);
    CHECK(cont_ja.active && !cont_ja.special_affordable && cont_ja.defender_count == 3u);
    CHECK(cont_ja.move_badge.find(L"\u4E0D\u8DB3") != std::wstring::npos);
    CHECK(cont_ja.pressure_badge.find(L"3\u4EBA") != std::wstring::npos);

    // 3. Unified host quick-setting & replay speed action toasts across EN / AR(RTL) / JA.
    captain::ClassicMatchFlowState flow{};
    extras.cycle_difficulty(1);
    extras.notify_difficulty_cycled(captain::ClassicLanguage::english);
    const auto diff_t = extras.build_event_toast_view(st, flow, captain::ClassicLanguage::english);
    CHECK(diff_t.active && diff_t.kind == captain::ClassicEventToastKind::difficulty_cycled);
    CHECK(diff_t.label.find(L"Story") != std::wstring::npos);

    extras.notify_replay_speed_changed(L"2x", captain::ClassicLanguage::arabic);
    const auto spd_t = extras.build_event_toast_view(st, flow, captain::ClassicLanguage::arabic);
    CHECK(spd_t.active && spd_t.right_to_left && spd_t.kind == captain::ClassicEventToastKind::replay_speed);
    CHECK(spd_t.label.find(L"\u202A" L"2x\u202C") != std::wstring::npos);

    extras.trigger_action_toast(captain::ClassicEventToastKind::shader_switched, L"Custom Toast", 10u);
    CHECK(extras.event_toast_active());
    for (unsigned f = 0u; f < 10u; ++f) extras.tick_event_toast();
    CHECK(!extras.event_toast_active());
}

void test_block82_goal_log_and_replay_timeline() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    // 1. Never invents goal events when no goal_celebration_pending transition was observed.
    const auto empty_view = extras.build_goal_log_view(captain::ClassicLanguage::english);
    CHECK(!empty_view.active && empty_view.pills.empty());

    // 2. Real goal_celebration_pending transitions capture side, localized scorer, and minute 1'..45+'.
    auto g1 = make_valid_state(10u, 0u, 1u, 0u, 132u); // period 0 (1st half), remaining=132 -> 13'
    g1.session.phase = captain::FieldSessionPhase::goal_celebration_pending;
    g1.session.current.field.ball_owner = 10u;
    g1.session.current.field.roster[10] = {10u, 5u, 600u};
    extras.observe_goal_log_transition(captain::FieldSessionPhase::keeper_decided, 0u, 0u, g1);

    // Repeating same celebration phase must not double-record the same goal.
    extras.observe_goal_log_transition(captain::FieldSessionPhase::goal_celebration_pending, 1u, 0u, g1);
    CHECK(extras.goal_log().events().size() == 1u);

    auto g2 = make_valid_state(20u, 0u, 1u, 1u, 0u); // period 0 remaining=0 -> 45+'
    g2.session.phase = captain::FieldSessionPhase::goal_celebration_pending;
    g2.session.current.field.side = 11u;
    g2.session.current.field.ball_owner = 20u;
    g2.session.current.field.roster[20] = {22u, 6u, 540u};
    extras.observe_goal_log_transition(captain::FieldSessionPhase::keeper_decided, 1u, 0u, g2);

    auto g3 = make_valid_state(30u, 1u, 2u, 1u, 60u); // 2nd half remaining=60 -> 76'
    g3.session.lifecycle = captain::ClassicMatchLifecycleContext{};
    g3.session.lifecycle->period27 = std::uint8_t{1u};
    g3.session.phase = captain::FieldSessionPhase::goal_celebration_pending;
    g3.session.current.field.ball_owner = 9u;
    g3.session.current.field.roster[9] = {9u, 6u, 500u};
    extras.observe_goal_log_transition(captain::FieldSessionPhase::keeper_decided, 1u, 1u, g3);

    // Add 2 more goals (total 5) and verify pill cap = 4 most recent.
    auto g4 = make_valid_state(40u, 1u, 3u, 1u, 30u);
    g4.session.lifecycle = captain::ClassicMatchLifecycleContext{};
    g4.session.lifecycle->period27 = std::uint8_t{1u};
    g4.session.phase = captain::FieldSessionPhase::goal_celebration_pending;
    g4.session.current.field.ball_owner = 8u;
    g4.session.current.field.roster[8] = {0u, 4u, 450u}; // slot fallback
    extras.observe_goal_log_transition(captain::FieldSessionPhase::keeper_decided, 2u, 1u, g4);

    auto g5 = make_valid_state(50u, 1u, 3u, 2u, 5u);
    g5.session.lifecycle = captain::ClassicMatchLifecycleContext{};
    g5.session.lifecycle->period27 = std::uint8_t{1u};
    g5.session.phase = captain::FieldSessionPhase::goal_celebration_pending;
    g5.session.current.field.ball_owner = 19u;
    g5.session.current.field.roster[19] = {0u, 4u, 420u};
    extras.observe_goal_log_transition(captain::FieldSessionPhase::keeper_decided, 3u, 1u, g5);

    const auto en_view = extras.build_goal_log_view(captain::ClassicLanguage::english);
    CHECK(en_view.active && !en_view.right_to_left);
    CHECK(en_view.pills.size() == 4u);
    CHECK(en_view.pills[0].label.find(L"45+'") != std::wstring::npos && !en_view.pills[0].home_scored);
    CHECK(en_view.pills[2].label.find(L"Player 8") != std::wstring::npos && en_view.pills[2].home_scored);

    const auto ar_view = extras.build_goal_log_view(captain::ClassicLanguage::arabic);
    CHECK(ar_view.active && ar_view.right_to_left && ar_view.pills.size() == 4u);
    CHECK(ar_view.pills[0].label.find(L"\u202A" L"45+'\u202C") != std::wstring::npos);

    const auto ja_view = extras.build_goal_log_view(captain::ClassicLanguage::japanese);
    CHECK(ja_view.active && ja_view.pills.size() == 4u);
    CHECK(ja_view.section_label == L"\u5F97\u70B9");

    // Resetting score back to 0-0 on new match clears recorded goals cleanly.
    const auto reset_st = make_valid_state(1u, 0u, 0u, 0u, 180u);
    extras.observe_goal_log_transition(captain::FieldSessionPhase::match_result_pending, 3u, 2u, reset_st);
    CHECK(!extras.build_goal_log_view(captain::ClassicLanguage::english).active);

    // 3. Replay Theater timeline progress, RTL mirroring, 0.5x/1.0x/2.0x speed badge, and scrub bounds.
    extras.push_highlight_frame(make_valid_state(10u, 0u, 0u, 0u, 180u));
    extras.push_highlight_frame(make_valid_state(20u, 0u, 1u, 0u, 150u));
    extras.push_highlight_frame(make_valid_state(30u, 0u, 1u, 0u, 120u));
    CHECK(extras.open_replay_theater(reset_st, captain::ClassicLanguage::arabic));
    auto& rt = extras.mutable_replay_theater();
    CHECK(rt.total_frames() == 3u);

    auto tl0 = rt.build_timeline_view(captain::ClassicLanguage::arabic);
    CHECK(tl0.active && tl0.right_to_left && !tl0.playing);
    CHECK(tl0.progress_pct == 0u && tl0.speed_badge == L"\u202A" L"1.0x\u202C");
    CHECK(tl0.range_start_label == L"\u202A" L"0\u202C" && tl0.range_end_label == L"\u202A" L"2\u202C");
    CHECK(tl0.bookmark_ticks.size() >= 2u);

    rt.step_frame(-5);
    CHECK(rt.current_frame() == 0u);
    CHECK(rt.seek_frame(999u));
    CHECK(rt.current_frame() == 2u);
    CHECK(rt.seek_frame(1u));
    CHECK(rt.current_frame() == 1u);
    auto tl1 = rt.build_timeline_view(captain::ClassicLanguage::english);
    CHECK(tl1.progress_pct == 50u && !tl1.right_to_left);

    rt.cycle_speed(); // 2.0x
    CHECK(rt.speed_label(captain::ClassicLanguage::english) == L"2.0x");
    rt.cycle_speed(); // 4.0x
    rt.cycle_speed(); // 0.25x
    rt.cycle_speed(); // 0.5x
    CHECK(rt.speed_label(captain::ClassicLanguage::japanese) == L"0.5x");
    rt.toggle_play();
    auto tl_play = rt.build_timeline_view(captain::ClassicLanguage::japanese);
    CHECK(tl_play.playing && tl_play.play_pause_badge == L"\u518D\u751F\u4E2D");
    CHECK(rt.controls_hint_text(captain::ClassicLanguage::english).find(L"LB/RB") != std::wstring::npos);
    (void)extras.close_replay_theater();
}

void test_block84_synced_f1_keybinds_and_cup_ribbon() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    const auto imap = captain::default_classic_keyboard_map();
    const auto& help = extras.keybind_help();
    for (const auto lang : {captain::ClassicLanguage::english,
                            captain::ClassicLanguage::arabic,
                            captain::ClassicLanguage::japanese}) {
        const auto rows = help.build_rows(&imap, &extras.custom_keybinds(), lang);
        CHECK(rows.size() == 9u);
        CHECK(rows[0].key_label.find(L"Enter") != std::wstring::npos);
        CHECK(rows[1].key_label.find(L"Esc") != std::wstring::npos);
        CHECK(rows[3].key_label.find(L"Q / E") != std::wstring::npos);
        CHECK(rows[3].gamepad_label.find(L"LB/RB") != std::wstring::npos);
        CHECK(rows[5].key_label.find(L"/ D") != std::wstring::npos);
        CHECK(rows[6].key_label == L"F1 / F2 / M");
        CHECK(rows[7].key_label == L"F5 / F9 / F10");
        CHECK(rows[8].key_label == L"F6 / F11 / F12");
        const auto strip = help.gamepad_strip_pills(lang);
        for (const auto& s : strip) CHECK(!s.empty());
    }

    // Cup-Milestone / Champion Ribbon logic inside build_xp_progression_card.
    captain::MatchContent content{};
    auto st = make_valid_state(100u, 0u, 2u, 1u, 0u);
    captain::ClassicMatchFlowState flow{};
    // Default non-post-match without preview remains inactive.
    CHECK(!extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::english).active);

    // Non-clinching Stage 3 win (stage0 = 2) -> no ribbon.
    st.session.phase = captain::FieldSessionPhase::match_result_pending;
    st.session.experience->opponent_stage = 2u;
    flow.stage = captain::ClassicMatchFlowStage::finished;
    flow.original.stage = 2u;
    flow.result_route = captain::ClassicResultRoute::home_win_scene;
    const auto stg3 = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::english);
    CHECK(stg3.active && !stg3.cup_milestone_ribbon && !stg3.champion_ribbon);

    // Loss on Cup boundary (stage0 = 5) -> no ribbon.
    st.session.experience->opponent_stage = 5u;
    flow.original.stage = 5u;
    flow.result_route = captain::ClassicResultRoute::loss_scene;
    const auto loss5 = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::english);
    CHECK(loss5.active && !loss5.cup_milestone_ribbon && !loss5.champion_ribbon);

    // Cup-clinching win on Stage 6 (stage0 = 5) -> Cup Clear ribbon across EN/AR/JA.
    flow.result_route = captain::ClassicResultRoute::home_win_scene;
    const auto cup_en = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::english);
    const auto cup_ar = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::arabic);
    const auto cup_ja = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::japanese);
    CHECK(cup_en.cup_milestone_ribbon && !cup_en.champion_ribbon);
    CHECK(cup_en.cup_ribbon_badge.find(L"CUP CLEAR") != std::wstring::npos);
    CHECK(cup_ar.cup_ribbon_badge.find(L"\u062A\u0623\u0647\u0644 \u0627\u0644\u0643\u0623\u0633") != std::wstring::npos);
    CHECK(cup_ja.cup_ribbon_badge.find(L"\u5236\u8987") != std::wstring::npos);

    // Stage 34 victory (stage0 = 33) -> Champion Ribbon across EN/AR/JA.
    st.session.experience->opponent_stage = 33u;
    flow.original.stage = 33u;
    const auto ch_en = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::english);
    const auto ch_ar = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::arabic);
    const auto ch_ja = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::japanese);
    CHECK(ch_en.cup_milestone_ribbon && ch_en.champion_ribbon);
    CHECK(ch_en.cup_ribbon_badge.find(L"CHAMPION") != std::wstring::npos);
    CHECK(ch_ar.cup_ribbon_badge.find(L"\u0628\u0637\u0644 \u0627\u0644\u0628\u0637\u0648\u0644\u0629") != std::wstring::npos);
    CHECK(ch_ja.cup_ribbon_badge.find(L"\u5B8C\u5168\u5236\u8987") != std::wstring::npos);

    // Preview mode with --frontend-stage 34 activates Champion ribbon cleanly.
    auto fresh = make_valid_state(1u, 0u, 0u, 0u, 180u);
    captain::ClassicMatchFlowState fresh_flow{};
    extras.set_preview_xp_card(true);
    extras.set_selected_campaign_stage(33u);
    const auto pv = extras.build_xp_progression_card(fresh, fresh_flow, content, captain::ClassicLanguage::english);
    CHECK(pv.active && pv.cup_milestone_ribbon && pv.champion_ribbon);
}

void test_block86_scoreboard_period_tiebreaker_and_audio_cues() {
    ++g_groups;
    captain::ClassicHostOfflineExtras extras;
    captain::ClassicMatchFlowState flow{};

    // 1st Half (period 0)
    auto st = make_valid_state(120u, 0u, 0u, 0u, 180u);
    for (const auto lang : {captain::ClassicLanguage::english,
                            captain::ClassicLanguage::arabic,
                            captain::ClassicLanguage::japanese}) {
        const auto h1 = extras.build_clock_hud(st, flow, lang);
        CHECK(!h1.period_phase_label.empty());
        CHECK(!h1.tie_breaker_active && h1.tie_breaker_label.empty());
    }
    CHECK(extras.build_clock_hud(st, flow, captain::ClassicLanguage::english).period_phase_label == L"1ST HALF");
    CHECK(extras.build_clock_hud(st, flow, captain::ClassicLanguage::arabic).period_phase_label == L"\u0627\u0644\u0634\u0648\u0637 \u0661");
    CHECK(extras.build_clock_hud(st, flow, captain::ClassicLanguage::japanese).period_phase_label == L"\u524D\u534A");

    // Halftime break (flow.stage == interval or observed_period_display)
    flow.stage = captain::ClassicMatchFlowStage::interval;
    CHECK(extras.build_clock_hud(st, flow, captain::ClassicLanguage::english).period_phase_label == L"HALFTIME");
    CHECK(extras.build_clock_hud(st, flow, captain::ClassicLanguage::arabic).period_phase_label == L"\u0627\u0633\u062A\u0631\u0627\u062D\u0629");
    CHECK(extras.build_clock_hud(st, flow, captain::ClassicLanguage::japanese).period_phase_label == L"\u30CF\u30FC\u30D5\u30BF\u30A4\u30E0");

    // 2nd Half (period 1)
    flow.stage = captain::ClassicMatchFlowStage::playing;
    flow.period = captain::ClassicMatchPeriod::second_half;
    CHECK(extras.build_clock_hud(st, flow, captain::ClassicLanguage::english).period_phase_label == L"2ND HALF");
    CHECK(extras.build_clock_hud(st, flow, captain::ClassicLanguage::arabic).period_phase_label == L"\u0627\u0644\u0634\u0648\u0637 \u0662");
    CHECK(extras.build_clock_hud(st, flow, captain::ClassicLanguage::japanese).period_phase_label == L"\u5F8C\u534A");

    // Extra Time 1 tied (period 2, 1-1) -> ET 1 + TIE-BREAKER across EN/AR/JA
    flow.period = captain::ClassicMatchPeriod::extra_first_half;
    st.session.score->left_goals = 1u;
    st.session.score->right_goals = 1u;
    flow.home_goals = 1u;
    flow.away_goals = 1u;
    const auto et1 = extras.build_clock_hud(st, flow, captain::ClassicLanguage::english);
    CHECK(et1.period_phase_label == L"ET 1" && et1.tie_breaker_active && et1.tie_breaker_label == L"TIE-BREAKER");
    CHECK(extras.build_clock_hud(st, flow, captain::ClassicLanguage::arabic).tie_breaker_label == L"\u0643\u0633\u0631 \u0627\u0644\u062A\u0639\u0627\u062F\u0644");
    CHECK(extras.build_clock_hud(st, flow, captain::ClassicLanguage::japanese).tie_breaker_label == L"\u6C7A\u7740\u6226");

    // Extra Time 2 leading (period 3, 2-1) -> ET 2, no tie-breaker
    flow.period = captain::ClassicMatchPeriod::extra_second_half;
    st.session.score->left_goals = 2u;
    flow.home_goals = 2u;
    const auto et2_lead = extras.build_clock_hud(st, flow, captain::ClassicLanguage::english);
    CHECK(et2_lead.period_phase_label == L"ET 2" && !et2_lead.tie_breaker_active);

    // PK Shootout Sudden Death (5-5 taken/scored) -> PK + SUDDEN DEATH across EN/AR/JA
    flow.stage = captain::ClassicMatchFlowStage::penalties;
    st.session.score->right_goals = 2u;
    flow.away_goals = 2u;
    flow.penalties.emplace();
    flow.penalties->tally.home_taken = 5u;
    flow.penalties->tally.away_taken = 5u;
    flow.penalties->tally.home_scored = 4u;
    flow.penalties->tally.away_scored = 4u;
    CHECK(extras.build_clock_hud(st, flow, captain::ClassicLanguage::english).tie_breaker_label == L"SUDDEN DEATH");
    CHECK(extras.build_clock_hud(st, flow, captain::ClassicLanguage::arabic).tie_breaker_label == L"\u0627\u0644\u0647\u062F\u0641 \u0627\u0644\u0630\u0647\u0628\u064A");
    CHECK(extras.build_clock_hud(st, flow, captain::ClassicLanguage::japanese).tie_breaker_label == L"\u30B5\u30C9\u30F3\u30C7\u30B9");

    // Full Time finished
    flow.penalties.reset();
    st.session.phase = captain::FieldSessionPhase::match_result_pending;
    flow.stage = captain::ClassicMatchFlowStage::finished;
    CHECK(extras.build_clock_hud(st, flow, captain::ClassicLanguage::english).period_phase_label == L"FULL TIME");

    // PK Shootout preview triggers PK + Tie-Breaker pill cleanly
    auto st_pk = make_valid_state(120u, 0u, 2u, 2u, 180u);
    captain::ClassicMatchFlowState flow_pk{};
    extras.set_preview_pk_shootout(true);
    const auto pk_en = extras.build_clock_hud(st_pk, flow_pk, captain::ClassicLanguage::english);
    const auto pk_ar = extras.build_clock_hud(st_pk, flow_pk, captain::ClassicLanguage::arabic);
    const auto pk_ja = extras.build_clock_hud(st_pk, flow_pk, captain::ClassicLanguage::japanese);
    CHECK(pk_en.period_phase_label == L"PK" && pk_en.tie_breaker_active && !pk_en.tie_breaker_label.empty());
    CHECK(pk_ar.period_phase_label == L"\u0631\u0643\u0644\u0627\u062A" && pk_ar.tie_breaker_active);
    CHECK(pk_ja.period_phase_label == L"PK\u6226" && pk_ja.tie_breaker_active);

    // UI navigation audio cues respect mute and headless --no-audio safely without blocking
    captain::ClassicAudioMixer mixer{};
    mixer.set_muted(true);
    captain::ClassicAudioEventRouter::play_menu_cursor(mixer);
    captain::ClassicAudioEventRouter::play_menu_confirm(mixer);
    captain::ClassicAudioEventRouter::play_menu_cancel(mixer);
    CHECK(mixer.is_muted());
    mixer.set_muted(false);
    mixer.set_headless_silent(true);
    captain::ClassicAudioEventRouter::play_menu_cursor(mixer);
    captain::ClassicAudioEventRouter::play_menu_confirm(mixer);
    captain::ClassicAudioEventRouter::play_menu_cancel(mixer);
    CHECK(!mixer.is_muted() && mixer.is_headless_silent());
}

void test_block88_campaign_stage_badge_and_restart_pills() {
    ++g_groups;
    captain::ClassicHostOfflineExtras extras;
    captain::ClassicMatchFlowState flow{};
    auto st = make_valid_state(120u, 0u, 0u, 0u, 180u);

    // 1. Campaign Stage (S1..S34) & Cup Tier formatting across all 5 Cup Tiers in EN/AR(RTL)/JA
    const std::array<std::uint8_t, 5> cup_stages{0u, 6u, 14u, 21u, 33u};
    const std::array<const wchar_t*, 5> en_tags{L"S1", L"S7", L"S15", L"S22", L"S34"};
    const std::array<const wchar_t*, 5> en_cups{L"Rio Cup", L"High School", L"Nationals", L"Europe Tour", L"World Youth"};
    for (std::size_t i = 0u; i < cup_stages.size(); ++i) {
        st.session.experience->opponent_stage = cup_stages[i];
        const auto b_en = extras.build_campaign_stage_badge(st, flow, captain::ClassicLanguage::english);
        const auto b_ar = extras.build_campaign_stage_badge(st, flow, captain::ClassicLanguage::arabic);
        const auto b_ja = extras.build_campaign_stage_badge(st, flow, captain::ClassicLanguage::japanese);
        CHECK(b_en.stage_zero_based == cup_stages[i] && b_en.cup_index == i);
        CHECK(b_en.stage_tag == en_tags[i]);
        CHECK(b_en.cup_tier_label == en_cups[i]);
        CHECK(b_en.badge_text.find(en_tags[i]) != std::wstring::npos);
        CHECK(b_en.badge_text.find(en_cups[i]) != std::wstring::npos);
        CHECK(!b_ar.badge_text.empty() && b_ar.badge_text.find(en_tags[i]) != std::wstring::npos);
        CHECK(!b_ja.badge_text.empty() && b_ja.badge_text.find(en_tags[i]) != std::wstring::npos);
    }

    // Starting XI scouting pill also surfaces Cup Tier alongside Stage & Difficulty
    captain::ClassicBenchState bench{};
    st.session.experience->opponent_stage = 33u;
    const auto lv_en = extras.build_match_lineup_scouting_view(st, bench, flow, true, captain::ClassicLanguage::english);
    CHECK(lv_en.active && lv_en.stage_diff_pill.find(L"World Youth") != std::wstring::npos);
    const auto lv_ar = extras.build_match_lineup_scouting_view(st, bench, flow, true, captain::ClassicLanguage::arabic);
    CHECK(lv_ar.active && lv_ar.stage_diff_pill.find(L"\u0627\u0644\u0639\u0627\u0644\u0645") != std::wstring::npos);
    const auto lv_ja = extras.build_match_lineup_scouting_view(st, bench, flow, true, captain::ClassicLanguage::japanese);
    CHECK(lv_ja.active && lv_ja.stage_diff_pill.find(L"\u30EF\u30FC\u30EB\u30C9") != std::wstring::npos);

    // 2. Set-Piece Restart Indicator Pill: inactive in default open play
    const auto idle_rp = extras.build_set_piece_restart_pill(st, flow, captain::ClassicLanguage::english);
    CHECK(!idle_rp.active && idle_rp.kind == captain::ClassicRestartPillKind::none);

    // Kickoff phase
    st.session.phase = captain::FieldSessionPhase::goal_kickoff_pending;
    CHECK(extras.build_set_piece_restart_pill(st, flow, captain::ClassicLanguage::english).label == L"KICKOFF");
    CHECK(extras.build_set_piece_restart_pill(st, flow, captain::ClassicLanguage::arabic).label == L"\u0636\u0631\u0628\u0629 \u0627\u0644\u0628\u062F\u0627\u064A\u0629");
    CHECK(extras.build_set_piece_restart_pill(st, flow, captain::ClassicLanguage::japanese).label == L"\u30AD\u30C3\u30AF\u30AA\u30D5");

    // Boundary restart callers: corner, goal_kick, field_foul (free kick), throw_in
    st.session.phase = captain::FieldSessionPhase::player_control;
    captain::BoundaryRestartContext br{};
    br.caller = captain::BoundaryRestartCaller::corner;
    st.session.boundary_restart = br;
    CHECK(extras.build_set_piece_restart_pill(st, flow, captain::ClassicLanguage::english).label == L"CORNER");
    CHECK(extras.build_set_piece_restart_pill(st, flow, captain::ClassicLanguage::arabic).label == L"\u0631\u0643\u0646\u064A\u0629");
    CHECK(extras.build_set_piece_restart_pill(st, flow, captain::ClassicLanguage::japanese).label == L"\u30B3\u30FC\u30CA\u30FC");

    st.session.boundary_restart->caller = captain::BoundaryRestartCaller::goal_kick;
    CHECK(extras.build_set_piece_restart_pill(st, flow, captain::ClassicLanguage::english).label == L"GOAL KICK");
    CHECK(extras.build_set_piece_restart_pill(st, flow, captain::ClassicLanguage::arabic).label == L"\u0636\u0631\u0628\u0629 \u0645\u0631\u0645\u0649");
    CHECK(extras.build_set_piece_restart_pill(st, flow, captain::ClassicLanguage::japanese).label == L"\u30B4\u30FC\u30EB\u30AD\u30C3\u30AF");

    st.session.boundary_restart->caller = captain::BoundaryRestartCaller::field_foul;
    CHECK(extras.build_set_piece_restart_pill(st, flow, captain::ClassicLanguage::english).label == L"FREE KICK");
    CHECK(extras.build_set_piece_restart_pill(st, flow, captain::ClassicLanguage::arabic).label == L"\u0631\u0643\u0644\u0629 \u062D\u0631\u0629");
    CHECK(extras.build_set_piece_restart_pill(st, flow, captain::ClassicLanguage::japanese).label == L"\u30D5\u30EA\u30FC\u30AD\u30C3\u30AF");

    st.session.boundary_restart->caller = captain::BoundaryRestartCaller::throw_in;
    CHECK(extras.build_set_piece_restart_pill(st, flow, captain::ClassicLanguage::english).label == L"THROW-IN");
    CHECK(extras.build_set_piece_restart_pill(st, flow, captain::ClassicLanguage::arabic).label == L"\u0631\u0645\u064A\u0629 \u062A\u0645\u0627\u0633");
    CHECK(extras.build_set_piece_restart_pill(st, flow, captain::ClassicLanguage::japanese).label == L"\u30B9\u30ED\u30FC\u30A4\u30F3");
}

void test_block90_post_match_next_stage_teaser_and_mute_toolbar() {
    ++g_groups;
    captain::ClassicHostOfflineExtras extras;
    captain::MatchContent content{};
    captain::ClassicMatchFlowState flow{};
    auto st = make_valid_state(100u, 0u, 2u, 1u, 0u);
    st.session.phase = captain::FieldSessionPhase::match_result_pending;
    flow.stage = captain::ClassicMatchFlowStage::finished;

    // 1. Victory on Stage 1 (stage0 = 0) -> NEXT STAGE: S2/34 across EN/AR(RTL)/JA
    st.session.experience->opponent_stage = 0u;
    flow.original.stage = 0u;
    flow.result_route = captain::ClassicResultRoute::home_win_scene;
    const auto adv_en = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::english);
    const auto adv_ar = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::arabic);
    const auto adv_ja = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::japanese);
    CHECK(adv_en.next_stage_kind == captain::ClassicNextStageTeaserKind::advance_next && adv_en.next_stage_zero_based == 1u);
    CHECK(adv_en.next_stage_teaser == L"NEXT STAGE: S2/34");
    CHECK(adv_ar.next_stage_teaser.find(L"\u0627\u0644\u0645\u0631\u062D\u0644\u0629 \u0627\u0644\u062A\u0627\u0644\u064A\u0629") != std::wstring::npos);
    CHECK(adv_ja.next_stage_teaser.find(L"\u6B21\u306E\u8A66\u5408") != std::wstring::npos);

    // 2. Loss on Stage 4 (stage0 = 3) -> RETRY STAGE: S4/34 across EN/AR(RTL)/JA
    st.session.experience->opponent_stage = 3u;
    flow.original.stage = 3u;
    flow.result_route = captain::ClassicResultRoute::loss_scene;
    const auto ret_en = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::english);
    const auto ret_ar = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::arabic);
    const auto ret_ja = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::japanese);
    CHECK(ret_en.next_stage_kind == captain::ClassicNextStageTeaserKind::retry_stage && ret_en.next_stage_zero_based == 3u);
    CHECK(ret_en.next_stage_teaser == L"RETRY STAGE: S4/34");
    CHECK(ret_ar.next_stage_teaser.find(L"\u0625\u0639\u0627\u062F\u0629 \u0627\u0644\u0645\u0631\u062D\u0644\u0629") != std::wstring::npos);
    CHECK(ret_ja.next_stage_teaser.find(L"\u518D\u6311\u6226") != std::wstring::npos);

    // 3. Stage 34 victory (stage0 = 33) -> CAMPAIGN CLEAR (34/34) across EN/AR(RTL)/JA
    st.session.experience->opponent_stage = 33u;
    flow.original.stage = 33u;
    flow.result_route = captain::ClassicResultRoute::home_win_scene;
    const auto clr_en = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::english);
    const auto clr_ar = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::arabic);
    const auto clr_ja = extras.build_xp_progression_card(st, flow, content, captain::ClassicLanguage::japanese);
    CHECK(clr_en.next_stage_kind == captain::ClassicNextStageTeaserKind::campaign_clear);
    CHECK(clr_en.next_stage_teaser == L"CAMPAIGN CLEAR (34/34)");
    CHECK(clr_ar.next_stage_teaser.find(L"\u0627\u0643\u062A\u0645\u0627\u0644 \u0627\u0644\u0628\u0637\u0648\u0644\u0629") != std::wstring::npos);
    CHECK(clr_ja.next_stage_teaser.find(L"\u30AD\u30E3\u30F3\u30DA\u30FC\u30F3\u5236\u8987") != std::wstring::npos);

    // 4. Dynamic Bottom Toolbar Mute Indicator across EN/AR(RTL)/JA (unmuted vs muted)
    const auto unm_en = extras.build_hotkey_footer_bar(captain::ClassicLanguage::english, false);
    const auto mut_en = extras.build_hotkey_footer_bar(captain::ClassicLanguage::english, true);
    const auto mut_ar = extras.build_hotkey_footer_bar(captain::ClassicLanguage::arabic, true);
    const auto mut_ja = extras.build_hotkey_footer_bar(captain::ClassicLanguage::japanese, true);
    CHECK(!unm_en.audio_muted && !unm_en.pills[4].highlight_muted && unm_en.pills[4].action_text == L"Mute");
    CHECK(mut_en.audio_muted && mut_en.pills[4].highlight_muted && mut_en.pills[4].action_text == L"Unmute (Muted)");
    CHECK(mut_ar.audio_muted && mut_ar.pills[1].highlight_muted &&
          mut_ar.pills[1].action_text.find(L"\u0645\u0643\u062A\u0648\u0645") != std::wstring::npos);
    CHECK(mut_ja.audio_muted && mut_ja.pills[4].highlight_muted &&
          mut_ja.pills[4].action_text.find(L"\u6D88\u97F3\u89E3\u9664") != std::wstring::npos);
}

void test_block92_shot_accuracy_and_sub_freshness_tiers() {
    ++g_groups;
    captain::ClassicHostOfflineExtras extras;
    captain::MatchContent content{};
    captain::ClassicMatchFlowState flow{};
    auto st = make_valid_state(100u, 0u, 2u, 1u, 0u);

    // 1. Shot Accuracy % math: 0 attempts -> std::nullopt ("--", no fabricated values)
    captain::ClassicMatchStats stats_zero{};
    const auto ms_zero = extras.build_match_stats_summary(st, stats_zero, flow, captain::ClassicLanguage::english, true);
    CHECK(ms_zero.active && !ms_zero.home_shot_accuracy_pct.has_value() && !ms_zero.away_shot_accuracy_pct.has_value());
    CHECK(ms_zero.home_shot_accuracy_badge == L"Acc -- (0/0)");

    // Tracked shots: Home 5/9 -> 56%, Away 3/6 -> 50% across EN/AR(RTL)/JA
    captain::ClassicMatchStats stats_live{};
    stats_live.teams[0].shots = 9u;
    stats_live.teams[0].shots_on_target = 5u;
    stats_live.teams[1].shots = 6u;
    stats_live.teams[1].shots_on_target = 3u;
    const auto ms_en = extras.build_match_stats_summary(st, stats_live, flow, captain::ClassicLanguage::english, true);
    const auto ms_ar = extras.build_match_stats_summary(st, stats_live, flow, captain::ClassicLanguage::arabic, true);
    const auto ms_ja = extras.build_match_stats_summary(st, stats_live, flow, captain::ClassicLanguage::japanese, true);
    CHECK(ms_en.home_shot_accuracy_pct && *ms_en.home_shot_accuracy_pct == 56u);
    CHECK(ms_en.away_shot_accuracy_pct && *ms_en.away_shot_accuracy_pct == 50u);
    CHECK(ms_en.display_left_shot_accuracy_badge == L"Acc 56% (5/9)");
    CHECK(ms_en.display_right_shot_accuracy_badge == L"Acc 50% (3/6)");
    CHECK(ms_ar.right_to_left &&
          ms_ar.display_left_shot_accuracy_badge == ms_ar.away_shot_accuracy_badge &&
          ms_ar.display_right_shot_accuracy_badge == ms_ar.home_shot_accuracy_badge &&
          ms_ar.home_shot_accuracy_badge.find(L"\u062F\u0642\u0629") != std::wstring::npos);
    CHECK(ms_ja.home_shot_accuracy_badge.find(L"\u67A0\u5185\u7387 56%") != std::wstring::npos);

    // 2. Substitution Freshness Stamina Tiers across FRESH (>=80%), READY (40-79%), TIRED (20-39%), EXHAUSTED (<20%)
    for (std::uint8_t s = 0u; s < 11u; ++s) {
        st.session.current.field.roster[s].type = static_cast<std::uint8_t>(s + 1u);
        st.session.current.field.roster[s].level = 1u;
    }
    st.session.current.field.roster[6].stamina = 600u; // 100% -> FRESH
    st.session.current.field.roster[7].stamina = 360u; // 60% -> READY
    st.session.current.field.roster[8].stamina = 180u; // 30% -> TIRED
    st.session.current.field.roster[9].stamina = 90u;  // 15% -> EXHAUSTED

    captain::ClassicBenchState bench{};
    bench.slots[0] = captain::ClassicBenchEntry{std::uint8_t{12u}, std::uint8_t{2u}, std::uint16_t{580u}}; // FRESH
    bench.slots[1] = captain::ClassicBenchEntry{std::uint8_t{14u}, std::uint8_t{2u}, std::uint16_t{320u}}; // READY
    bench.slots[2] = captain::ClassicBenchEntry{std::uint8_t{15u}, std::uint8_t{2u}, std::uint16_t{150u}}; // TIRED
    bench.slots[3] = captain::ClassicBenchEntry{std::uint8_t{16u}, std::uint8_t{2u}, std::uint16_t{60u}};  // EXHAUSTED
    bench.slots[4] = captain::ClassicBenchEntry{std::uint8_t{17u}, std::uint8_t{2u}, std::uint16_t{500u}};
    bench.subbed_out_types.push_back(17u); // SUBBED -> unavailable

    const auto sub_en = extras.build_substitution_overlay_view(
        st, bench, content, true, true, std::uint8_t{9u}, std::uint8_t{0u}, captain::ClassicLanguage::english);
    const auto sub_ar = extras.build_substitution_overlay_view(
        st, bench, content, true, true, std::uint8_t{9u}, std::uint8_t{0u}, captain::ClassicLanguage::arabic);
    const auto sub_ja = extras.build_substitution_overlay_view(
        st, bench, content, true, true, std::uint8_t{9u}, std::uint8_t{0u}, captain::ClassicLanguage::japanese);

    CHECK(sub_en.starters.size() == 5u && sub_en.reserves.size() == 5u);
    CHECK(sub_en.starters[0].stamina_tier == captain::ClassicStaminaTierKind::fresh && sub_en.starters[0].freshness_badge == L"FRESH");
    CHECK(sub_en.starters[1].stamina_tier == captain::ClassicStaminaTierKind::ready && sub_en.starters[1].freshness_badge == L"READY");
    CHECK(sub_en.starters[2].stamina_tier == captain::ClassicStaminaTierKind::tired && sub_en.starters[2].freshness_badge == L"TIRED");
    CHECK(sub_en.starters[3].stamina_tier == captain::ClassicStaminaTierKind::exhausted && sub_en.starters[3].freshness_badge == L"EXHAUSTED");

    CHECK(sub_en.reserves[0].stamina_tier == captain::ClassicStaminaTierKind::fresh);
    CHECK(sub_en.reserves[1].stamina_tier == captain::ClassicStaminaTierKind::ready);
    CHECK(sub_en.reserves[2].stamina_tier == captain::ClassicStaminaTierKind::tired);
    CHECK(sub_en.reserves[3].stamina_tier == captain::ClassicStaminaTierKind::exhausted);
    CHECK(sub_en.reserves[4].stamina_tier == captain::ClassicStaminaTierKind::unavailable);

    CHECK(sub_ar.starters[0].freshness_badge == L"\u0646\u0634\u064A\u0637" &&
          sub_ar.starters[3].freshness_badge == L"\u0645\u0646\u0647\u0643");
    CHECK(sub_ja.starters[0].freshness_badge == L"\u7D76\u597D\u8ABF" &&
          sub_ja.starters[3].freshness_badge == L"\u6D88\u8017");
}

void test_block94_tactics_strategy_effect_and_pause_config_strip() {
    ++g_groups;
    captain::ClassicHostOfflineExtras extras;
    captain::ClassicMatchFlowState flow{};
    auto st = make_valid_state(100u, 0u, 2u, 1u, 0u);
    st.session.experience->opponent_stage = 14u; // Stage 15 (Nationals)

    // 1. Tactical Strategy Effect Hint across Balanced, Attack Push, Tight Defense, Counter Wing (EN/AR RTL/JA)
    const auto tv_bal = extras.build_tactics_formation_view(st, true, captain::ClassicLanguage::english, std::uint8_t{0u}, std::uint8_t{0u});
    const auto tv_att = extras.build_tactics_formation_view(st, true, captain::ClassicLanguage::english, std::uint8_t{1u}, std::uint8_t{1u});
    const auto tv_def = extras.build_tactics_formation_view(st, true, captain::ClassicLanguage::english, std::uint8_t{2u}, std::uint8_t{2u});
    extras.set_attack_wing_focus(1u);
    const auto tv_wing = extras.build_tactics_formation_view(st, true, captain::ClassicLanguage::english, std::uint8_t{0u}, std::uint8_t{0u});
    CHECK(tv_bal.active && tv_bal.strategy_effect_hint.find(L"Steady Stamina") != std::wstring::npos);
    CHECK(tv_att.strategy_effect_hint.find(L"+Forward Push") != std::wstring::npos);
    CHECK(tv_def.strategy_effect_hint.find(L"+Area Block") != std::wstring::npos);
    CHECK(tv_wing.strategy_effect_hint.find(L"+Flank Counter") != std::wstring::npos);

    const auto tv_ar = extras.build_tactics_formation_view(st, true, captain::ClassicLanguage::arabic, std::uint8_t{1u}, std::uint8_t{1u});
    const auto tv_ja = extras.build_tactics_formation_view(st, true, captain::ClassicLanguage::japanese, std::uint8_t{2u}, std::uint8_t{2u});
    CHECK(tv_ar.right_to_left && tv_ar.strategy_effect_hint.find(L"\u0636\u063A\u0637 \u0647\u062C\u0648\u0645\u064A") != std::wstring::npos);
    CHECK(!tv_ja.right_to_left && tv_ja.strategy_effect_hint.find(L"\u5B88\u5099\u30D6\u30ED\u30C3\u30AF") != std::wstring::npos);

    // 2. Pause Session Config Strip across EN / AR(RTL) / JA (Sound On vs Muted)
    captain::ClassicAudioMixer mixer{};
    mixer.set_muted(false);
    const auto p_en = extras.build_pause_config_strip(st, flow, mixer, captain::ClassicLanguage::english);
    CHECK(!p_en.right_to_left && !p_en.audio_muted);
    CHECK(p_en.pills[2] == L"Sound On" && p_en.display_pills[2] == L"Sound On");
    CHECK(p_en.pills[3].find(L"S15") != std::wstring::npos && p_en.pills[3].find(L"Nationals") != std::wstring::npos);

    mixer.set_muted(true);
    const auto p_ar = extras.build_pause_config_strip(st, flow, mixer, captain::ClassicLanguage::arabic);
    const auto p_ja = extras.build_pause_config_strip(st, flow, mixer, captain::ClassicLanguage::japanese);
    CHECK(p_ar.right_to_left && p_ar.audio_muted);
    CHECK(p_ar.sound_label == L"\u0645\u0643\u062A\u0648\u0645" && p_ar.display_pills[1] == L"\u0645\u0643\u062A\u0648\u0645");
    CHECK(p_ar.display_pills[0] == p_ar.stage_label && p_ar.display_pills[3] == p_ar.difficulty_label);
    CHECK(!p_ja.right_to_left && p_ja.audio_muted && p_ja.sound_label == L"\u6D88\u97F3");
}

void test_block96_save_slot_badges_and_lineup_footer() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;
    captain::MatchContentIdentity id{};
    id.fill(0x55u);
    auto& browser = extras.mutable_save_browser();

    // 1. Save Browser OCCUPIED / EMPTY SLOT tags + UTC timestamp across EN / AR(RTL) / JA.
    browser.open_preview(extras, id, captain::ClassicLanguage::english);
    const auto occ_en = browser.slot_card_view(0u, false, captain::ClassicLanguage::english);
    const auto emp_en = browser.slot_card_view(4u, false, captain::ClassicLanguage::english);
    CHECK(occ_en.occupied && !occ_en.has_error && occ_en.status_pill == L"OCCUPIED");
    CHECK(occ_en.meta_line.find(L"2023-11-14") != std::wstring::npos);
    CHECK(!emp_en.occupied && !emp_en.has_error && emp_en.status_pill == L"EMPTY SLOT");

    browser.open_preview(extras, id, captain::ClassicLanguage::arabic);
    const auto occ_ar = browser.slot_card_view(1u, false, captain::ClassicLanguage::arabic);
    const auto emp_ar = browser.slot_card_view(5u, false, captain::ClassicLanguage::arabic);
    CHECK(occ_ar.right_to_left && occ_ar.status_pill == L"\u0645\u062D\u0641\u0648\u0638");
    CHECK(emp_ar.right_to_left && emp_ar.status_pill == L"\u062E\u0627\u0646\u0629 \u0641\u0627\u0631\u063A\u0629");

    browser.open_preview(extras, id, captain::ClassicLanguage::japanese);
    const auto occ_ja = browser.slot_card_view(2u, false, captain::ClassicLanguage::japanese);
    const auto emp_ja = browser.slot_card_view(6u, false, captain::ClassicLanguage::japanese);
    CHECK(!occ_ja.right_to_left && occ_ja.status_pill == L"\u4FDD\u5B58\u6E08");
    CHECK(!emp_ja.right_to_left && emp_ja.status_pill == L"\u7A7A\u304D\u30B9\u30ED\u30C3\u30C8");

    // 2. Error status tags (e.g. MISMATCH) remain preserved when has_error is true.
    const auto tmp_dir = std::filesystem::temp_directory_path() / "captain_block96_save_slot_test";
    std::error_code ec;
    std::filesystem::remove_all(tmp_dir, ec);
    std::filesystem::create_directories(tmp_dir, ec);
    extras.configure_save_directory(tmp_dir);
    CHECK(extras.has_save_directory());
    captain::ClassicSaveBrowserOverlay disk_browser;
    disk_browser.open(extras, id, captain::ClassicLanguage::english);
    disk_browser.set_cursor(0u);
    const auto st_saved = make_valid_state(77u, 2u, 1u, 0u, 120u);
    captain::ClassicCampaignState camp{};
    camp.current_stage = 2u;
    CHECK(disk_browser.save_selected(extras, st_saved, id, camp, captain::ClassicLanguage::english) ==
          captain::ClassicSaveBrowserResult::saved);
    captain::MatchContentIdentity other_id{};
    other_id.fill(0x77u);
    disk_browser.open(extras, other_id, captain::ClassicLanguage::english);
    const auto err_card = disk_browser.slot_card_view(0u, false, captain::ClassicLanguage::english);
    CHECK(err_card.occupied && err_card.has_error && err_card.status_pill == L"MISMATCH");
    std::filesystem::remove_all(tmp_dir, ec);

    // 3. Starting XI localized footer includes Kickoff, Tactics, Difficulty, and Back across EN/AR(RTL)/JA.
    auto lineup_st = make_valid_state(100u, 27u, 0u, 0u, 180u);
    captain::ClassicBenchState bench{};
    captain::ClassicMatchFlowState flow{};
    const auto lv_en = extras.build_match_lineup_scouting_view(
        lineup_st, bench, flow, true, captain::ClassicLanguage::english);
    const auto lv_ar = extras.build_match_lineup_scouting_view(
        lineup_st, bench, flow, true, captain::ClassicLanguage::arabic);
    const auto lv_ja = extras.build_match_lineup_scouting_view(
        lineup_st, bench, flow, true, captain::ClassicLanguage::japanese);
    CHECK(lv_en.controls_hint.find(L"ENTER/Z: Kickoff") != std::wstring::npos);
    CHECK(lv_en.controls_hint.find(L"T: Tactics") != std::wstring::npos);
    CHECK(lv_en.controls_hint.find(L"D: Difficulty") != std::wstring::npos);
    CHECK(lv_en.controls_hint.find(L"Esc: Back") != std::wstring::npos);
    CHECK(!lv_en.stage_diff_pill.empty());
    CHECK(lv_ar.right_to_left && lv_ar.controls_hint.find(L"D: \u0627\u0644\u0635\u0639\u0648\u0628\u0629") != std::wstring::npos);
    CHECK(lv_ar.controls_hint.find(L"Esc: \u0631\u062C\u0648\u0639") != std::wstring::npos);
    CHECK(!lv_ja.right_to_left && lv_ja.controls_hint.find(L"D: \u96E3\u6613\u5EA6") != std::wstring::npos);
    CHECK(lv_ja.controls_hint.find(L"Esc: \u623B\u308B") != std::wstring::npos);
}

void test_block98_rival_intro_difficulty_effect_pill() {
    ++g_groups;

    captain::ClassicCampaignLoopController loop;
    loop.open_pre_match_intro(14u, captain::agy::DifficultyProfileId::original, std::nullopt);
    CHECK(loop.intro_active());

    // 1. Original / Story / Hard / Custom in English
    const auto orig_en = loop.build_intro_view(captain::ClassicLanguage::english, captain::agy::DifficultyProfileId::original);
    const auto story_en = loop.build_intro_view(captain::ClassicLanguage::english, captain::agy::DifficultyProfileId::story);
    const auto hard_en = loop.build_intro_view(captain::ClassicLanguage::english, captain::agy::DifficultyProfileId::hard);
    const auto cust_en = loop.build_intro_view(captain::ClassicLanguage::english, captain::agy::DifficultyProfileId::custom);
    CHECK(!orig_en.right_to_left && orig_en.difficulty_effect_hint == L"Faithful 1990 Balance & AI");
    CHECK(story_en.difficulty_effect_hint == L"Relaxed Rival Press & Steady Flow");
    CHECK(hard_en.difficulty_effect_hint == L"High AI Press & Tight Margins");
    CHECK(cust_en.difficulty_effect_hint == L"Custom Mod Tuning Active");

    // 2. Arabic RTL
    const auto orig_ar = loop.build_intro_view(captain::ClassicLanguage::arabic, captain::agy::DifficultyProfileId::original);
    const auto story_ar = loop.build_intro_view(captain::ClassicLanguage::arabic, captain::agy::DifficultyProfileId::story);
    const auto hard_ar = loop.build_intro_view(captain::ClassicLanguage::arabic, captain::agy::DifficultyProfileId::hard);
    CHECK(orig_ar.right_to_left && orig_ar.difficulty_effect_hint.find(L"1990") != std::wstring::npos);
    CHECK(story_ar.right_to_left && !story_ar.difficulty_effect_hint.empty());
    CHECK(hard_ar.right_to_left && !hard_ar.difficulty_effect_hint.empty());
    CHECK(orig_ar.difficulty_effect_hint != story_ar.difficulty_effect_hint);
    CHECK(story_ar.difficulty_effect_hint != hard_ar.difficulty_effect_hint);

    // 3. Japanese
    const auto orig_ja = loop.build_intro_view(captain::ClassicLanguage::japanese, captain::agy::DifficultyProfileId::original);
    const auto story_ja = loop.build_intro_view(captain::ClassicLanguage::japanese, captain::agy::DifficultyProfileId::story);
    const auto hard_ja = loop.build_intro_view(captain::ClassicLanguage::japanese, captain::agy::DifficultyProfileId::hard);
    CHECK(!orig_ja.right_to_left && orig_ja.difficulty_effect_hint.find(L"1990") != std::wstring::npos);
    CHECK(!story_ja.difficulty_effect_hint.empty() && !hard_ja.difficulty_effect_hint.empty());
    CHECK(orig_ja.difficulty_effect_hint != hard_ja.difficulty_effect_hint);
}

void test_block100_post_match_milestone_badges() {
    ++g_groups;

    captain::ClassicHostOfflineExtras extras;

    // 1. 0-0 / empty / unflagged state never shows milestone badges.
    const auto empty00 = extras.build_goal_log_view(
        captain::ClassicLanguage::english, nullptr, false, std::uint8_t{0u}, std::uint8_t{0u});
    CHECK(!empty00.active && empty00.milestone_badges.empty());
    const auto empty_unflagged = extras.build_goal_log_view(captain::ClassicLanguage::english);
    CHECK(!empty_unflagged.active && empty_unflagged.milestone_badges.empty());

    // 2. Loss / draw never triggers victory milestone badges even with 3 home goals.
    auto loss_extras = captain::ClassicHostOfflineExtras{};
    auto lg1 = make_valid_state(10u, 0u, 1u, 0u, 150u);
    lg1.session.phase = captain::FieldSessionPhase::goal_celebration_pending;
    lg1.session.current.field.ball_owner = 10u;
    lg1.session.current.field.roster[10] = {10u, 5u, 600u};
    loss_extras.observe_goal_log_transition(captain::FieldSessionPhase::keeper_decided, 0u, 0u, lg1);
    auto lg2 = make_valid_state(20u, 0u, 2u, 0u, 130u);
    lg2.session.phase = captain::FieldSessionPhase::goal_celebration_pending;
    lg2.session.current.field.ball_owner = 10u;
    lg2.session.current.field.roster[10] = {10u, 5u, 580u};
    loss_extras.observe_goal_log_transition(captain::FieldSessionPhase::keeper_decided, 1u, 0u, lg2);
    auto lg3 = make_valid_state(30u, 0u, 3u, 0u, 110u);
    lg3.session.phase = captain::FieldSessionPhase::goal_celebration_pending;
    lg3.session.current.field.ball_owner = 10u;
    lg3.session.current.field.roster[10] = {10u, 5u, 560u};
    loss_extras.observe_goal_log_transition(captain::FieldSessionPhase::keeper_decided, 2u, 0u, lg3);
    const auto loss_view = loss_extras.build_goal_log_view(
        captain::ClassicLanguage::english, nullptr, false, std::uint8_t{3u}, std::uint8_t{4u});
    CHECK(loss_view.active && loss_view.milestone_badges.empty());
    const auto draw_view = loss_extras.build_goal_log_view(
        captain::ClassicLanguage::english, nullptr, false, std::uint8_t{3u}, std::uint8_t{3u});
    CHECK(draw_view.active && draw_view.milestone_badges.empty());

    // 3. 3-0 win with 3 goals by same scorer -> CLEAN SHEET + HAT-TRICK across EN/AR(RTL)/JA.
    const auto cs_ht_en = loss_extras.build_goal_log_view(
        captain::ClassicLanguage::english, nullptr, false, std::uint8_t{3u}, std::uint8_t{0u});
    const auto cs_ht_ar = loss_extras.build_goal_log_view(
        captain::ClassicLanguage::arabic, nullptr, false, std::uint8_t{3u}, std::uint8_t{0u});
    const auto cs_ht_ja = loss_extras.build_goal_log_view(
        captain::ClassicLanguage::japanese, nullptr, false, std::uint8_t{3u}, std::uint8_t{0u});
    CHECK(cs_ht_en.milestone_badges.size() == 2u);
    CHECK(cs_ht_en.milestone_badges[0] == L"CLEAN SHEET" && cs_ht_en.milestone_badges[1] == L"HAT-TRICK");
    CHECK(cs_ht_ar.right_to_left && cs_ht_ar.milestone_badges.size() == 2u);
    CHECK(cs_ht_ar.milestone_badges[0] == L"\u0634\u0628\u0627\u0643 \u0646\u0638\u064A\u0641\u0629");
    CHECK(cs_ht_ar.milestone_badges[1] == L"\u0647\u0627\u062A\u0631\u064A\u0643");
    CHECK(!cs_ht_ja.right_to_left && cs_ht_ja.milestone_badges.size() == 2u);
    CHECK(cs_ht_ja.milestone_badges[0] == L"\u5B8C\u5C01\u52DD\u5229");
    CHECK(cs_ht_ja.milestone_badges[1] == L"\u30CF\u30C3\u30C8\u30C8\u30EA\u30C3\u30AF");

    // 4. Opponent led in goal timeline before 2-1 Home win -> COMEBACK WIN (EN/AR RTL/JA) + preview parity.
    auto cb_extras = captain::ClassicHostOfflineExtras{};
    auto c1 = make_valid_state(10u, 0u, 0u, 1u, 150u);
    c1.session.phase = captain::FieldSessionPhase::goal_celebration_pending;
    c1.session.current.field.side = 11u;
    c1.session.current.field.ball_owner = 20u;
    c1.session.current.field.roster[20] = {22u, 6u, 550u};
    cb_extras.observe_goal_log_transition(captain::FieldSessionPhase::keeper_decided, 0u, 0u, c1);
    auto c2 = make_valid_state(20u, 0u, 1u, 1u, 120u);
    c2.session.phase = captain::FieldSessionPhase::goal_celebration_pending;
    c2.session.current.field.ball_owner = 10u;
    c2.session.current.field.roster[10] = {10u, 5u, 520u};
    cb_extras.observe_goal_log_transition(captain::FieldSessionPhase::keeper_decided, 0u, 1u, c2);
    auto c3 = make_valid_state(30u, 0u, 2u, 1u, 90u);
    c3.session.phase = captain::FieldSessionPhase::goal_celebration_pending;
    c3.session.current.field.ball_owner = 9u;
    c3.session.current.field.roster[9] = {9u, 5u, 500u};
    cb_extras.observe_goal_log_transition(captain::FieldSessionPhase::keeper_decided, 1u, 1u, c3);

    const auto cb_en = cb_extras.build_goal_log_view(captain::ClassicLanguage::english);
    const auto cb_ar = cb_extras.build_goal_log_view(captain::ClassicLanguage::arabic);
    const auto cb_ja = cb_extras.build_goal_log_view(captain::ClassicLanguage::japanese);
    CHECK(cb_en.milestone_badges.size() == 1u && cb_en.milestone_badges[0] == L"COMEBACK WIN");
    CHECK(cb_ar.milestone_badges.size() == 1u && cb_ar.milestone_badges[0] == L"\u0631\u064A\u0645\u0648\u0646\u062A\u0627\u062F\u0627");
    CHECK(cb_ja.milestone_badges.size() == 1u && cb_ja.milestone_badges[0] == L"\u9006\u8EE2\u52DD\u5229");

    const auto pv_en = extras.build_goal_log_view(captain::ClassicLanguage::english, nullptr, true);
    CHECK(pv_en.active && pv_en.milestone_badges.size() == 1u && pv_en.milestone_badges[0] == L"COMEBACK WIN");
}

void test_duel_cutin_presenter_and_sfx() {
    ++g_groups;

    // 1. Beat classification covers all script beats.
    captain::PhaseSessionState dummy_sess{};
    CHECK(captain::classify_classic_duel_cutin_beat(1u, dummy_sess) == captain::ClassicDuelCutInBeatKind::shot_windup);
    CHECK(captain::classify_classic_duel_cutin_beat(49u, dummy_sess) == captain::ClassicDuelCutInBeatKind::shot_windup);
    CHECK(captain::classify_classic_duel_cutin_beat(70u, dummy_sess) == captain::ClassicDuelCutInBeatKind::shot_windup);
    CHECK(captain::classify_classic_duel_cutin_beat(44u, dummy_sess) == captain::ClassicDuelCutInBeatKind::ball_flight_streak);
    CHECK(captain::classify_classic_duel_cutin_beat(28u, dummy_sess) == captain::ClassicDuelCutInBeatKind::ball_flight_streak);
    CHECK(captain::classify_classic_duel_cutin_beat(0u, dummy_sess) == captain::ClassicDuelCutInBeatKind::defender_clash);
    CHECK(captain::classify_classic_duel_cutin_beat(2u, dummy_sess) == captain::ClassicDuelCutInBeatKind::defender_clash);
    CHECK(captain::classify_classic_duel_cutin_beat(10u, dummy_sess) == captain::ClassicDuelCutInBeatKind::keeper_duel);
    CHECK(captain::classify_classic_duel_cutin_beat(12u, dummy_sess) == captain::ClassicDuelCutInBeatKind::stunned_keeper);
    CHECK(captain::classify_classic_duel_cutin_beat(50u, dummy_sess) == captain::ClassicDuelCutInBeatKind::shot_approach);
    CHECK(captain::classify_classic_duel_cutin_beat(58u, dummy_sess) == captain::ClassicDuelCutInBeatKind::keeper_outlet);
    CHECK(captain::classify_classic_duel_cutin_beat(48u, dummy_sess) == captain::ClassicDuelCutInBeatKind::goal_celebration);

    CHECK(captain::parse_classic_duel_cutin_beat("keeper_duel") == captain::ClassicDuelCutInBeatKind::keeper_duel);
    CHECK(captain::parse_classic_duel_cutin_beat_wide(L"stunned_keeper") == captain::ClassicDuelCutInBeatKind::stunned_keeper);
    CHECK(!captain::parse_classic_duel_cutin_beat("unknown_beat").has_value());

    // 2. Audio cue mapping for all 8 beat kinds + subtle SFX firing on mixer.
    using Cue = captain::ClassicAudioCue;
    using BeatSfx = captain::ClassicAudioEventRouter::DuelBeatCueKind;
    CHECK(captain::ClassicAudioEventRouter::select_duel_cutin_sfx(BeatSfx::shot_windup, true) == Cue::special_shot_charge);
    CHECK(captain::ClassicAudioEventRouter::select_duel_cutin_sfx(BeatSfx::shot_windup, false) == Cue::ball_kick_shot);
    CHECK(captain::ClassicAudioEventRouter::select_duel_cutin_sfx(BeatSfx::ball_flight_streak) == Cue::ball_kick_shot);
    CHECK(captain::ClassicAudioEventRouter::select_duel_cutin_sfx(BeatSfx::defender_clash) == Cue::tackle_impact);
    CHECK(captain::ClassicAudioEventRouter::select_duel_cutin_sfx(BeatSfx::keeper_duel) == Cue::special_shot_charge);
    CHECK(captain::ClassicAudioEventRouter::select_duel_cutin_sfx(BeatSfx::stunned_keeper) == Cue::player_blow_away);
    CHECK(captain::ClassicAudioEventRouter::select_duel_cutin_sfx(BeatSfx::shot_approach) == Cue::special_shot_roar);
    CHECK(captain::ClassicAudioEventRouter::select_duel_cutin_sfx(BeatSfx::keeper_outlet) == Cue::keeper_catch);
    CHECK(captain::ClassicAudioEventRouter::select_duel_cutin_sfx(BeatSfx::goal_celebration) == Cue::crowd_goal_cheer);

    captain::ClassicAudioConfig audio_cfg{};
    audio_cfg.headless_silent = false;
    captain::ClassicAudioMixer live_mixer(audio_cfg);
    captain::ClassicAudioConfig silent_cfg{};
    silent_cfg.headless_silent = true;
    captain::ClassicAudioMixer silent_mixer(silent_cfg);

    // 3. Observe script events without mutating simulation state; queue & advance across EN/AR(RTL)/JA.
    auto prev_state = make_valid_state(10u, 0u, 0u, 0u, 120u);
    auto next_state = make_valid_state(11u, 0u, 0u, 0u, 118u);
    next_state.session.current.field.ball_owner = 10u;
    next_state.session.current.field.roster[10] = {10u, 12u, 760u};
    next_state.session.current.field.roster[11] = {1u, 10u, 640u};
    next_state.session.action = captain::ActionContext{};
    next_state.session.action->action = 0u;
    next_state.session.action->power = 245u;
    next_state.session.action->move_flags = 1u;

    std::vector<captain::MatchEvent> events{
        {{captain::ControlPresentationKind::script, 49u}},
        {{captain::ControlPresentationKind::script, 50u}},
        {{captain::ControlPresentationKind::script, 10u}},
        {{captain::ControlPresentationKind::script, 12u}},
        {{captain::ControlPresentationKind::script, 48u}},
    };

    captain::ClassicDuelCutInPresenter presenter;
    CHECK(!presenter.active());
    presenter.observe_step(events, prev_state, next_state, &live_mixer);
    CHECK(presenter.active());
    CHECK(presenter.active_beat_kind() == captain::ClassicDuelCutInBeatKind::shot_windup);
    CHECK(presenter.active_script_id() == 49u);
    CHECK(presenter.queued_count() == 4u);
    CHECK(live_mixer.active_sfx_count() >= 1u);

    // Zero simulation mutation check: next_state fields unchanged.
    CHECK(next_state.last_sequence == 11u);
    CHECK(next_state.session.current.field.ball_owner == 10u);
    CHECK(next_state.session.current.field.roster[10].stamina == 760u);

    // EN vs AR(RTL) mirroring & transliterated Arabic player name defaults.
    const auto v_en = presenter.build_view(captain::ClassicLanguage::english);
    const auto v_ar = presenter.build_view(captain::ClassicLanguage::arabic);
    const auto v_ja = presenter.build_view(captain::ClassicLanguage::japanese);
    CHECK(v_en.active && !v_en.right_to_left && v_en.attacker_on_display_left);
    CHECK(!v_en.display_left.mirror_horizontal && v_en.display_right.mirror_horizontal);
    CHECK(v_en.display_left.is_attacker && !v_en.display_right.is_attacker);
    CHECK(v_en.is_special_move && !v_en.special_move_badge.empty());

    CHECK(v_ar.active && v_ar.right_to_left && !v_ar.attacker_on_display_left);
    CHECK(!v_ar.display_left.mirror_horizontal && v_ar.display_right.mirror_horizontal);
    CHECK(!v_ar.display_left.is_attacker && v_ar.display_right.is_attacker);
    CHECK(v_ar.display_right.name.find(L"\u0627\u0644\u0644\u0627\u0639\u0628") != std::wstring::npos);
    const captain::ClassicNameBankOverride ar_names{
        {std::uint8_t{10u}, L"\u062A\u0633\u0648\u0628\u0627\u0633\u0627"},
        {std::uint8_t{1u}, L"\u0648\u0627\u0643\u0627\u0628\u0627\u064A\u0627\u0634\u064A"},
    };
    const auto v_ar_custom = presenter.build_view(captain::ClassicLanguage::arabic, &ar_names);
    CHECK(v_ar_custom.display_right.name == L"\u062A\u0633\u0648\u0628\u0627\u0633\u0627");
    CHECK(v_ar_custom.display_left.name == L"\u0648\u0627\u0643\u0627\u0628\u0627\u064A\u0627\u0634\u064A");

    CHECK(v_ja.active && !v_ja.right_to_left && v_ja.attacker_on_display_left);
    CHECK(!v_ja.beat_badge.empty() && !v_ja.headline.empty() && !v_ja.controls_hint.empty());

    // Tab speed mode (1x -> 2x) doubles tick progress and skip_beat advances through queued script 50 -> 10 -> 12 -> 48.
    CHECK(presenter.speed_mode() == captain::ClassicDialogueSpeedMode::normal_1x);
    presenter.cycle_speed_mode();
    CHECK(presenter.speed_mode() == captain::ClassicDialogueSpeedMode::fast_2x);
    CHECK(presenter.build_view(captain::ClassicLanguage::english).speed_badge == L"2x");
    CHECK(presenter.tick(&silent_mixer));
    CHECK(presenter.build_view(captain::ClassicLanguage::english).elapsed_frames == 2u);

    CHECK(presenter.skip_beat(&silent_mixer));
    CHECK(presenter.active_beat_kind() == captain::ClassicDuelCutInBeatKind::shot_approach && presenter.active_script_id() == 50u);
    CHECK(presenter.skip_beat(&silent_mixer));
    CHECK(presenter.active_beat_kind() == captain::ClassicDuelCutInBeatKind::keeper_duel && presenter.active_script_id() == 10u);
    CHECK(presenter.skip_beat(&silent_mixer));
    CHECK(presenter.active_beat_kind() == captain::ClassicDuelCutInBeatKind::stunned_keeper && presenter.active_script_id() == 12u);
    CHECK(presenter.current_screen_fx().flash_active());
    CHECK(presenter.skip_beat(&silent_mixer));
    CHECK(presenter.active_beat_kind() == captain::ClassicDuelCutInBeatKind::goal_celebration && presenter.active_script_id() == 48u);
    CHECK(presenter.current_screen_fx().flash_active());

    // Headless silent mixer produces zero PCM output even when cues trigger.
    const auto pcm = silent_mixer.render_frames(128u);
    bool all_zero = true;
    for (const auto sample : pcm) {
        if (sample != 0) {
            all_zero = false;
            break;
        }
    }
    CHECK(all_zero);

    // Tab to instant clears active non-preview beat immediately; preview locks deterministically at showcase frame.
    presenter.cycle_speed_mode();
    CHECK(presenter.speed_mode() == captain::ClassicDialogueSpeedMode::instant);
    CHECK(!presenter.active());

    presenter.set_preview_beat(captain::ClassicDuelCutInBeatKind::keeper_outlet, next_state);
    CHECK(presenter.preview_active() && presenter.active_beat_kind() == captain::ClassicDuelCutInBeatKind::keeper_outlet);
    CHECK(presenter.active_script_id() == 58u);
    CHECK(presenter.build_view(captain::ClassicLanguage::english).elapsed_frames == captain::ClassicDuelCutInPresenter::kPreviewShowcaseFrame);
    CHECK(!presenter.tick(&silent_mixer));
    CHECK(presenter.skip_all() && !presenter.active());

    // Interactive menu helper protects human input phases.
    next_state.session.phase = captain::FieldSessionPhase::human_action_menu;
    CHECK(captain::classic_duel_cutin_has_interactive_menu(next_state.session));
    next_state.session.phase = captain::FieldSessionPhase::shot_flight_pending;
    CHECK(!captain::classic_duel_cutin_has_interactive_menu(next_state.session));
}

void test_foundation_host_boss_moment_and_lockout() {
    ++g_groups;

    // CLI parser accepts --renderer sw|gl|auto and --supervisory-port while rejecting bad values.
    {
        captain::ClassicFoundationHostConfig cfg{};
        std::string err;
        CHECK(captain::parse_classic_foundation_cli_tokens(
            {"--renderer", "auto", "--supervisory-port", "47812"}, cfg, err));
        CHECK(err.empty());
        CHECK(cfg.renderer_mode == captain::ClassicFoundationRendererMode::auto_select);
        CHECK(cfg.supervisory_port.has_value() && *cfg.supervisory_port == 47812u);

        CHECK(captain::parse_classic_foundation_cli_tokens(
            {"--renderer=sw", "--supervisory-port=0"}, cfg, err));
        CHECK(cfg.renderer_mode == captain::ClassicFoundationRendererMode::sw);
        CHECK(cfg.supervisory_port.has_value() && *cfg.supervisory_port == 0u);

        CHECK(!captain::parse_classic_foundation_cli_tokens({"--renderer", "vulkan"}, cfg, err));
        CHECK(!err.empty());
    }

    auto state = std::make_unique<captain::MatchRuntimeState>();
    state->session.phase = captain::FieldSessionPhase::control_ready;
    state->session.current.field.ball_owner = 10u;
    state->session.current.field.ball_x = 128u;
    state->session.current.field.ball_y = 128u;
    state->session.current.field.roster[10].type = 1u;

    captain::ClassicHostFoundationRuntime runtime;
    captain::ClassicFoundationHostConfig cfg{};
    cfg.canvas_width = 640;
    cfg.canvas_height = 480;
    cfg.pixel_format = captain::ClassicPixelFormat::bgra8888;
    cfg.original_rules_locked = true;
    CHECK(runtime.initialize(cfg));

    // Classic Original lockout prevents Boss Moment FX & banner while keeping crisp surface byte-identical.
    captain::trigger_classic_foundation_boss_moment_preview(runtime, *state, nullptr, false, true);
    CHECK(runtime.original_rules_locked());
    CHECK(!captain::classic_foundation_has_active_fx(runtime));
    CHECK(runtime.ecs().boss_auras().size() == 0u);
    CHECK(!runtime.active_boss_banner().has_value());
    CHECK(!captain::build_classic_boss_moment_banner_view(
        runtime, *state, captain::ClassicLanguage::english, false).active);

    auto baseline = captain::ClassicRgbaSurface::create(160, 120, captain::ClassicPixelFormat::bgra8888);
    baseline.clear(captain::ClassicRgbaColor{33u, 101u, 70u, 255u});
    const std::vector<std::uint8_t> expected_bytes = baseline.pixels;
    captain::ClassicPresentViewport vp{};
    vp.content_x = 0;
    vp.content_y = 0;
    vp.content_width = 160;
    vp.content_height = 120;
    vp.logical_width = 256;
    vp.logical_height = 240;
    const auto crisp = captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crisp_pixel);
    CHECK(runtime.render_fx_and_lighting(baseline, vp, crisp));
    CHECK(baseline.pixels == expected_bytes);

    // Unlocking Rebirth mode activates Boss Moment archetype FX, active_boss_banner, and pixel output.
    captain::trigger_classic_foundation_boss_moment_preview(runtime, *state, nullptr, true, true);
    CHECK(!runtime.original_rules_locked());
    CHECK(captain::classic_foundation_has_active_fx(runtime));
    CHECK(runtime.ecs().boss_auras().size() > 0u);
    CHECK(runtime.ecs().point_lights().size() > 0u);
    CHECK(runtime.ecs().particles().size() > 0u);
    CHECK(runtime.active_boss_banner().has_value());

    const auto bm_en = captain::build_classic_boss_moment_banner_view(
        runtime, *state, captain::ClassicLanguage::english, true);
    const auto bm_ar = captain::build_classic_boss_moment_banner_view(
        runtime, *state, captain::ClassicLanguage::arabic, true);
    const auto bm_ja = captain::build_classic_boss_moment_banner_view(
        runtime, *state, captain::ClassicLanguage::japanese, true);
    CHECK(bm_en.active && !bm_en.right_to_left && !bm_en.title_line.empty());
    CHECK(bm_ar.active && bm_ar.right_to_left && bm_ar.badge_label.find(L'\u200e') != std::wstring::npos);
    CHECK(bm_ja.active && !bm_ja.right_to_left && !bm_ja.title_line.empty());
    CHECK(bm_en.title_line != bm_ar.title_line && bm_ar.title_line != bm_ja.title_line);

    CHECK(runtime.render_fx_and_lighting(baseline, vp, crisp));
    CHECK(baseline.pixels != expected_bytes);

    // Mod VM hook pipeline (on_goal, on_keeper_duel) obeys Original lockout & populates Rebirth FX.
    captain::agy::ScriptHookRegistry hook_reg{};
    captain::agy::ScriptError script_err{};
    CHECK(hook_reg.load(captain::agy::boss_moment_archetype_pack(), script_err));
    captain::ClassicHostFoundationRuntime mod_rt{};
    CHECK(mod_rt.initialize(cfg));
    auto prev_goal = std::make_unique<captain::MatchRuntimeState>(*state);
    auto next_goal = std::make_unique<captain::MatchRuntimeState>(*state);
    next_goal->session.phase = captain::FieldSessionPhase::goal_celebration_pending;
    std::vector<captain::MatchEvent> no_events{};

    // Original locked: zero FX emitted.
    captain::apply_classic_mod_boss_moment_step_hooks(
        mod_rt, &hook_reg, *prev_goal, *next_goal, no_events, false, true);
    CHECK(!captain::classic_foundation_has_active_fx(mod_rt));

    // Rebirth unlocked: on_goal fires floodlight surge registers cleanly.
    mod_rt.set_original_rules_locked(false);
    captain::apply_classic_mod_boss_moment_step_hooks(
        mod_rt, &hook_reg, *prev_goal, *next_goal, no_events, true, true);
    CHECK(captain::classic_foundation_has_active_fx(mod_rt));
    CHECK(mod_rt.ecs().boss_auras().size() > 0u);
    CHECK(mod_rt.ecs().point_lights().size() > 0u);
}

std::vector<std::uint8_t> make_test_pcm16_wav_bytes(std::uint32_t sample_rate,
                                                    std::size_t frames,
                                                    std::int16_t amplitude) {
    const std::uint32_t data_bytes = static_cast<std::uint32_t>(frames * 2u);
    const std::uint32_t riff_size = 36u + data_bytes;
    std::vector<std::uint8_t> buf;
    buf.reserve(44u + data_bytes);
    auto push_u16 = [&](std::uint16_t v) {
        buf.push_back(static_cast<std::uint8_t>(v & 0xFFu));
        buf.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
    };
    auto push_u32 = [&](std::uint32_t v) {
        buf.push_back(static_cast<std::uint8_t>(v & 0xFFu));
        buf.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
        buf.push_back(static_cast<std::uint8_t>((v >> 16u) & 0xFFu));
        buf.push_back(static_cast<std::uint8_t>((v >> 24u) & 0xFFu));
    };
    buf.push_back('R'); buf.push_back('I'); buf.push_back('F'); buf.push_back('F');
    push_u32(riff_size);
    buf.push_back('W'); buf.push_back('A'); buf.push_back('V'); buf.push_back('E');
    buf.push_back('f'); buf.push_back('m'); buf.push_back('t'); buf.push_back(' ');
    push_u32(16u);
    push_u16(1u); // PCM
    push_u16(1u); // mono
    push_u32(sample_rate);
    push_u32(sample_rate * 2u);
    push_u16(2u);
    push_u16(16u);
    buf.push_back('d'); buf.push_back('a'); buf.push_back('t'); buf.push_back('a');
    push_u32(data_bytes);
    for (std::size_t i = 0u; i < frames; ++i) {
        const std::int16_t sample = ((i / 16u) % 2u == 0u) ? amplitude : static_cast<std::int16_t>(-amplitude);
        const std::uint16_t u = static_cast<std::uint16_t>(sample);
        push_u16(u);
    }
    return buf;
}

void test_procedural_chiptune_synth_and_host_audio_engine() {
    ++g_groups;

    // 1. Deterministic 4-channel integer DSP across 44100 Hz and 48000 Hz for all 7 BGM tracks.
    const std::array<captain::ClassicChiptuneBgmTrack, 7> bgm_tracks{
        captain::ClassicChiptuneBgmTrack::play_first_half,
        captain::ClassicChiptuneBgmTrack::second_half,
        captain::ClassicChiptuneBgmTrack::halftime,
        captain::ClassicChiptuneBgmTrack::et_pk,
        captain::ClassicChiptuneBgmTrack::boss_overdrive,
        captain::ClassicChiptuneBgmTrack::victory,
        captain::ClassicChiptuneBgmTrack::defeat,
    };

    std::vector<std::uint64_t> track_hashes;
    for (const auto track : bgm_tracks) {
        CHECK(!captain::classic_chiptune_bgm_name(track).empty());
        for (const std::uint32_t sr : {44100u, 48000u}) {
            captain::ClassicProceduralChiptuneSynth a(sr);
            captain::ClassicProceduralChiptuneSynth b(sr);
            a.set_bgm_track(track);
            b.set_bgm_track(track);
            CHECK(a.current_bgm_track() == track);

            const auto pcm_a = a.render_frames(4096u);
            const auto pcm_b = b.render_frames(4096u);
            CHECK(pcm_a.size() == 4096u * 2u);
            CHECK(pcm_a == pcm_b);

            bool any_nonzero = false;
            std::int32_t max_abs = 0;
            std::uint64_t fnv = 14695981039346656037ull;
            for (const std::int16_t s : pcm_a) {
                if (s != 0) {
                    any_nonzero = true;
                }
                const std::int32_t abs_s = s < 0 ? -static_cast<std::int32_t>(s) : static_cast<std::int32_t>(s);
                if (abs_s > max_abs) {
                    max_abs = abs_s;
                }
                fnv ^= static_cast<std::uint64_t>(static_cast<std::uint16_t>(s));
                fnv *= 1099511628211ull;
            }
            CHECK(any_nonzero);
            CHECK(max_abs > 100 && max_abs <= 32767);
            if (sr == 44100u) {
                track_hashes.push_back(fnv);
            }
        }
    }
    // Every distinct match BGM track must generate a distinct waveform signature.
    for (std::size_t i = 0u; i < track_hashes.size(); ++i) {
        for (std::size_t j = i + 1u; j < track_hashes.size(); ++j) {
            CHECK(track_hashes[i] != track_hashes[j]);
        }
    }

    // Verify BGM loops cleanly without popping or stalling.
    {
        captain::ClassicProceduralChiptuneSynth loop_synth(44100u);
        loop_synth.set_bgm_track(captain::ClassicChiptuneBgmTrack::et_pk);
        for (int blk = 0; blk < 180; ++blk) {
            const auto chunk = loop_synth.render_frames(4096u);
            CHECK(chunk.size() == 4096u * 2u);
        }
        CHECK(loop_synth.bgm_loop_count() >= 1u);
    }

    // 2. All 14 procedural SFX cues are deterministic, bounded, distinct, and expire cleanly.
    const std::array<captain::ClassicChiptuneSfx, 14> sfx_list{
        captain::ClassicChiptuneSfx::kick_thump,
        captain::ClassicChiptuneSfx::pass_blip,
        captain::ClassicChiptuneSfx::whistle_short,
        captain::ClassicChiptuneSfx::whistle_long,
        captain::ClassicChiptuneSfx::tackle_clash,
        captain::ClassicChiptuneSfx::keeper_dive_whoosh,
        captain::ClassicChiptuneSfx::keeper_catch_thud,
        captain::ClassicChiptuneSfx::post_clang,
        captain::ClassicChiptuneSfx::net_swish,
        captain::ClassicChiptuneSfx::crowd_roar_swell,
        captain::ClassicChiptuneSfx::special_shot_charge,
        captain::ClassicChiptuneSfx::menu_cursor,
        captain::ClassicChiptuneSfx::menu_confirm,
        captain::ClassicChiptuneSfx::menu_cancel,
    };

    for (const auto sfx : sfx_list) {
        CHECK(!captain::classic_chiptune_sfx_name(sfx).empty());
        captain::ClassicProceduralChiptuneSynth sa(44100u);
        captain::ClassicProceduralChiptuneSynth sb(44100u);
        sa.trigger_sfx(sfx, -64, 256u);
        sb.trigger_sfx(sfx, -64, 256u);
        CHECK(sa.active_sfx_count() == 1u);

        const auto pa = sa.render_frames(4096u);
        const auto pb = sb.render_frames(4096u);
        CHECK(pa == pb);

        bool nonzero = false;
        for (const std::int16_t s : pa) {
            if (s != 0) {
                nonzero = true;
                break;
            }
        }
        CHECK(nonzero);
        // Drain remaining samples (longest SFX is crowd_roar_swell ~0.73s < 40000 samples).
        (void)sa.render_frames(40000u);
        CHECK(sa.active_sfx_count() == 0u);
    }

    // 3. Soft-limiter prevents hard saturation even under BGM + 6 simultaneous polyphonic SFX.
    {
        captain::ClassicProceduralChiptuneSynth heavy(44100u);
        heavy.set_bgm_track(captain::ClassicChiptuneBgmTrack::boss_overdrive);
        heavy.trigger_sfx(captain::ClassicChiptuneSfx::kick_thump, 0, 512u);
        heavy.trigger_sfx(captain::ClassicChiptuneSfx::tackle_clash, -128, 512u);
        heavy.trigger_sfx(captain::ClassicChiptuneSfx::crowd_roar_swell, 128, 512u);
        heavy.trigger_sfx(captain::ClassicChiptuneSfx::post_clang, 0, 512u);
        heavy.trigger_sfx(captain::ClassicChiptuneSfx::special_shot_charge, 64, 512u);
        heavy.trigger_sfx(captain::ClassicChiptuneSfx::whistle_long, -64, 512u);
        CHECK(heavy.active_sfx_count() == 6u);
        const auto pcm = heavy.render_frames(4096u);
        std::size_t hard_pinned = 0u;
        for (const std::int16_t s : pcm) {
            if (s == 32767 || s == -32768) {
                ++hard_pinned;
            }
        }
        CHECK(hard_pinned == 0u);
    }

    // 4. Dynamic match-phase BGM track switching & Boss Moment Original lockout.
    {
        captain::ClassicAudioMixer mixer;
        captain::ClassicHostAudioEngine engine;
        captain::MatchRuntimeState st{};
        st.last_sequence = 1u;
        st.session.phase = captain::FieldSessionPhase::control_ready;
        st.session.current.clock.remaining = 180u;
        st.session.score = captain::MatchScoreContext{1u, 0u, 0u};

        captain::ClassicMatchFlowState flow{};
        flow.stage = captain::ClassicMatchFlowStage::playing;
        flow.period = captain::ClassicMatchPeriod::first_half;

        CHECK(engine.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer) ==
              captain::ClassicChiptuneBgmTrack::play_first_half);
        CHECK(engine.synth().current_bgm_track() == captain::ClassicChiptuneBgmTrack::play_first_half);

        // Second half & urgent final 30s -> second_half.
        flow.period = captain::ClassicMatchPeriod::second_half;
        CHECK(engine.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer) ==
              captain::ClassicChiptuneBgmTrack::second_half);

        flow.period = captain::ClassicMatchPeriod::first_half;
        st.session.current.clock.remaining = 20u;
        CHECK(engine.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer) ==
              captain::ClassicChiptuneBgmTrack::second_half);
        st.session.current.clock.remaining = 180u;

        // Halftime tactics -> halftime.
        flow.stage = captain::ClassicMatchFlowStage::interval;
        CHECK(engine.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer) ==
              captain::ClassicChiptuneBgmTrack::halftime);

        // Extra time / Penalty shootout -> et_pk.
        flow.stage = captain::ClassicMatchFlowStage::playing;
        flow.period = captain::ClassicMatchPeriod::extra_first_half;
        CHECK(engine.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer) ==
              captain::ClassicChiptuneBgmTrack::et_pk);

        flow.stage = captain::ClassicMatchFlowStage::penalties;
        CHECK(engine.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer) ==
              captain::ClassicChiptuneBgmTrack::et_pk);

        // Boss Moment Overdrive: locked out in Original, active in non-Original!
        flow.stage = captain::ClassicMatchFlowStage::playing;
        flow.period = captain::ClassicMatchPeriod::first_half;
        CHECK(engine.sync_match_audio(st, flow, false, std::nullopt, true, false, mixer) ==
              captain::ClassicChiptuneBgmTrack::play_first_half);
        CHECK(engine.sync_match_audio(st, flow, false, std::nullopt, true, true, mixer) ==
              captain::ClassicChiptuneBgmTrack::boss_overdrive);

        // Victory vs Defeat jingles.
        flow.stage = captain::ClassicMatchFlowStage::finished;
        st.session.phase = captain::FieldSessionPhase::match_result_pending;
        st.session.score = captain::MatchScoreContext{3u, 1u, 0u};
        CHECK(engine.sync_match_audio(st, flow, false, std::nullopt, false, true, mixer) ==
              captain::ClassicChiptuneBgmTrack::victory);

        st.session.score = captain::MatchScoreContext{1u, 2u, 0u};
        CHECK(engine.sync_match_audio(st, flow, false, std::nullopt, false, true, mixer) ==
              captain::ClassicChiptuneBgmTrack::defeat);
    }

    // 5. Mute toggle, --no-audio (headless_silent), and Audio Settings Card volume sliders.
    {
        captain::ClassicAudioMixer mixer;
        captain::ClassicHostAudioEngine engine;
        engine.synth().set_bgm_track(captain::ClassicChiptuneBgmTrack::play_first_half);
        engine.play_sfx(captain::ClassicChiptuneSfx::kick_thump, mixer);

        mixer.set_muted(true);
        const auto muted_pcm = engine.render_frames(mixer, 512u);
        for (const std::int16_t s : muted_pcm) {
            CHECK(s == 0);
        }

        mixer.set_muted(false);
        mixer.set_headless_silent(true);
        const auto headless_pcm = engine.render_frames(mixer, 512u);
        for (const std::int16_t s : headless_pcm) {
            CHECK(s == 0);
        }

        mixer.set_headless_silent(false);
        mixer.set_bgm_volume(0.0f);
        mixer.set_sfx_volume(0.0f);
        const auto zero_sliders_pcm = engine.render_frames(mixer, 512u);
        for (const std::int16_t s : zero_sliders_pcm) {
            CHECK(s == 0);
        }

        mixer.set_bgm_volume(0.5f);
        const auto half_bgm_pcm = engine.render_frames(mixer, 1024u);
        bool half_nonzero = false;
        for (const std::int16_t s : half_bgm_pcm) {
            if (s != 0) {
                half_nonzero = true;
                break;
            }
        }
        CHECK(half_nonzero);
    }

    // 6. Custom WAV --audio-pack override precedence over built-in procedural BGM/SFX.
    {
        const auto tmp_dir = std::filesystem::temp_directory_path() / "captain_chiptune_wav_precedence_test";
        std::error_code ec;
        std::filesystem::remove_all(tmp_dir, ec);
        std::filesystem::create_directories(tmp_dir, ec);
        CHECK(!ec);

        const auto wav_whistle = make_test_pcm16_wav_bytes(44100u, 2048u, 12000);
        const auto wav_bgm = make_test_pcm16_wav_bytes(44100u, 4096u, 9000);
        {
            std::ofstream w1(tmp_dir / "custom_whistle.wav", std::ios::binary);
            w1.write(reinterpret_cast<const char*>(wav_whistle.data()), static_cast<std::streamsize>(wav_whistle.size()));
            std::ofstream w2(tmp_dir / "custom_home_bgm.wav", std::ios::binary);
            w2.write(reinterpret_cast<const char*>(wav_bgm.data()), static_cast<std::streamsize>(wav_bgm.size()));
            std::ofstream mf(tmp_dir / "audio_pack.json", std::ios::binary);
            mf << "{\n"
               << "  \"format_version\": 1,\n"
               << "  \"pack_name\": \"unit_override_test\",\n"
               << "  \"track_overrides\": {\n"
               << "    \"referee_whistle_short\": { \"path\": \"custom_whistle.wav\" },\n"
               << "    \"home_possession_bgm\": { \"path\": \"custom_home_bgm.wav\", \"loop_start_sample\": 0 }\n"
               << "  }\n"
               << "}\n";
        }

        captain::ClassicAudioMixer mixer;
        mixer.load_audio_pack(tmp_dir / "audio_pack.json");
        CHECK(mixer.has_override(captain::ClassicAudioCue::referee_whistle_short));
        CHECK(mixer.has_override(captain::ClassicAudioCue::home_possession_bgm));

        captain::ClassicHostAudioEngine engine;
        // Overridden SFX routes strictly to mixer WAV, NOT procedural synth.
        engine.play_sfx(captain::ClassicChiptuneSfx::whistle_short, mixer);
        CHECK(mixer.active_sfx_count() == 1u);
        CHECK(engine.synth().active_sfx_count() == 0u);

        // Non-overridden SFX routes strictly to procedural synth.
        engine.play_sfx(captain::ClassicChiptuneSfx::kick_thump, mixer);
        CHECK(engine.synth().active_sfx_count() == 1u);

        // Overridden BGM (home_possession_bgm) silences synth BGM and activates mixer WAV BGM.
        captain::MatchRuntimeState st{};
        st.last_sequence = 1u;
        st.session.phase = captain::FieldSessionPhase::control_ready;
        st.session.current.clock.remaining = 180u;
        st.session.current.field.side = 0u;
        captain::ClassicMatchFlowState flow{};
        flow.stage = captain::ClassicMatchFlowStage::playing;
        flow.period = captain::ClassicMatchPeriod::first_half;

        (void)engine.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
        CHECK(engine.synth().current_bgm_track() == captain::ClassicChiptuneBgmTrack::none);
        CHECK(mixer.current_bgm() == captain::ClassicAudioCue::home_possession_bgm);

        // Non-overridden BGM (second_half -> penalty_area_tension_bgm) stops mixer WAV BGM and runs procedural synth.
        flow.period = captain::ClassicMatchPeriod::second_half;
        (void)engine.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
        CHECK(!mixer.current_bgm().has_value());
        CHECK(engine.synth().current_bgm_track() == captain::ClassicChiptuneBgmTrack::second_half);

        const auto mixed = engine.render_frames(mixer, 1024u);
        bool any_mixed = false;
        for (const std::int16_t s : mixed) {
            if (s != 0) {
                any_mixed = true;
                break;
            }
        }
        CHECK(any_mixed);

        std::filesystem::remove_all(tmp_dir, ec);
    }
}

void test_wave_b_duel_cutin_juice_tactical_cards_and_layout() {
    ++g_groups;

    // 1. Layout containment and zero-overlap invariants across 320x240, 640x480, 960x720, 800x480
    //    for both LTR and RTL, with and without tactical & special badges.
    const std::array<std::pair<int, int>, 6> pitch_sizes{{
        {320, 240},
        {576, 340},
        {560, 260},
        {640, 480},
        {960, 720},
        {800, 480},
    }};
    for (const auto& [pw, ph] : pitch_sizes) {
        for (const bool rtl : {false, true}) {
            for (const bool has_special : {false, true}) {
                for (const bool has_tactical : {false, true}) {
                    const auto lay = captain::compute_classic_duel_cutin_layout(
                        0, 0, pw, ph, rtl, has_special, has_tactical);
                    CHECK(lay.card.valid());
                    CHECK(lay.card.x >= 0 && lay.card.y >= 0 &&
                          lay.card.right() <= pw && lay.card.bottom() <= ph);

                    const std::array<captain::ClassicCutInRect, 17> parts{{
                        lay.beat_badge,
                        lay.script_tag,
                        lay.tactical_badge,
                        lay.special_badge,
                        lay.speed_badge,
                        lay.left_portrait,
                        lay.right_portrait,
                        lay.headline,
                        lay.left_actor_name,
                        lay.right_actor_name,
                        lay.left_actor_stats,
                        lay.right_actor_stats,
                        lay.primary_bar,
                        lay.guts_bar,
                        lay.power_line,
                        lay.progress_bar,
                        lay.controls_hint,
                    }};
                    for (std::size_t i = 0; i < parts.size(); ++i) {
                        if (!parts[i].valid()) {
                            continue;
                        }
                        CHECK(lay.card.contains(parts[i]));
                        for (std::size_t j = i + 1u; j < parts.size(); ++j) {
                            if (!parts[j].valid()) {
                                continue;
                            }
                            CHECK(!parts[i].overlaps(parts[j]));
                        }
                    }

                    // Header RTL mirroring check: beat_badge sits on the right in RTL, left in LTR.
                    if (rtl) {
                        CHECK(lay.beat_badge.x > lay.speed_badge.x);
                    } else {
                        CHECK(lay.beat_badge.x < lay.speed_badge.x);
                    }
                    if (has_tactical) {
                        CHECK(lay.tactical_badge.valid());
                    } else {
                        CHECK(!lay.tactical_badge.valid());
                    }
                    if (has_special) {
                        CHECK(lay.special_badge.valid());
                    } else {
                        CHECK(!lay.special_badge.valid());
                    }
                }
            }
        }
    }

    // 2. Tactical kind detection & EN/AR(RTL)/JA localization (zero empty/untranslated tokens).
    auto check_tactical_case = [&](auto setup_fn, captain::ClassicDuelCutInTacticalKind expected_kind, bool expect_aerial, bool expect_set_piece) {
        auto prev = make_valid_state(20u, 0u, 0u, 0u, 110u);
        auto next = make_valid_state(21u, 0u, 0u, 0u, 108u);
        next.session.current.field.ball_owner = 10u;
        next.session.current.field.roster[10] = {10u, 11u, 740u};
        next.session.current.field.roster[11] = {1u, 9u, 620u};
        setup_fn(prev, next);

        captain::ClassicDuelCutInPresenter presenter;
        const std::vector<captain::MatchEvent> ev{{{captain::ControlPresentationKind::script, 49u}}};
        presenter.observe_step(ev, prev, next);
        CHECK(presenter.active());

        const auto v_en = presenter.build_view(captain::ClassicLanguage::english);
        const auto v_ar = presenter.build_view(captain::ClassicLanguage::arabic);
        const auto v_ja = presenter.build_view(captain::ClassicLanguage::japanese);

        CHECK(v_en.tactical_kind == expected_kind);
        CHECK(v_ar.tactical_kind == expected_kind && v_ar.right_to_left);
        CHECK(v_ja.tactical_kind == expected_kind && !v_ja.right_to_left);
        CHECK(v_en.is_aerial_duel == expect_aerial && v_en.is_set_piece_beat == expect_set_piece);

        if (expected_kind != captain::ClassicDuelCutInTacticalKind::none) {
            CHECK(!v_en.tactical_badge.empty());
            CHECK(!v_ar.tactical_badge.empty() && v_ar.tactical_badge != v_en.tactical_badge);
            CHECK(!v_ja.tactical_badge.empty() && v_ja.tactical_badge != v_en.tactical_badge);
        } else {
            CHECK(v_en.tactical_badge.empty() && v_ar.tactical_badge.empty() && v_ja.tactical_badge.empty());
        }
        CHECK(!v_en.display_left.role_badge.empty() && !v_en.display_right.role_badge.empty());
        CHECK(!v_ar.display_left.role_badge.empty() && v_ar.display_left.role_badge != v_en.display_left.role_badge);
        CHECK(!v_ja.display_left.role_badge.empty() && v_ja.display_left.role_badge != v_en.display_left.role_badge);
    };

    check_tactical_case(
        [](captain::MatchRuntimeState&, captain::MatchRuntimeState& next) {
            next.session.recovery = captain::RecoveryContext{};
            next.session.recovery->ball_variant = 2u;
        },
        captain::ClassicDuelCutInTacticalKind::aerial_high, true, false);

    check_tactical_case(
        [](captain::MatchRuntimeState&, captain::MatchRuntimeState& next) {
            next.session.recovery = captain::RecoveryContext{};
            next.session.recovery->ball_variant = 1u;
        },
        captain::ClassicDuelCutInTacticalKind::aerial_low, true, false);

    check_tactical_case(
        [](captain::MatchRuntimeState&, captain::MatchRuntimeState& next) {
            next.session.boundary_restart = captain::BoundaryRestartContext{};
            next.session.boundary_restart->caller = captain::BoundaryRestartCaller::corner;
        },
        captain::ClassicDuelCutInTacticalKind::corner_kick, false, true);

    check_tactical_case(
        [](captain::MatchRuntimeState&, captain::MatchRuntimeState& next) {
            next.session.boundary_restart = captain::BoundaryRestartContext{};
            next.session.boundary_restart->caller = captain::BoundaryRestartCaller::field_foul;
        },
        captain::ClassicDuelCutInTacticalKind::free_kick, false, true);

    check_tactical_case(
        [](captain::MatchRuntimeState&, captain::MatchRuntimeState& next) {
            next.session.phase = captain::FieldSessionPhase::penalty_shootout_pending;
        },
        captain::ClassicDuelCutInTacticalKind::penalty_kick, false, true);

    // 3. Wave B FX flags: flame_trail, hitstop_active (< 6 frames), keeper_dive_freeze (< 22 frames),
    //    net_ripple + net_ripple_phase, stamina_pct / left_guts_pct / guts_clash_line / impact_callout.
    auto fx_prev = make_valid_state(30u, 0u, 0u, 0u, 90u);
    auto fx_next = make_valid_state(31u, 0u, 1u, 0u, 88u);
    fx_next.session.current.field.ball_owner = 10u;
    fx_next.session.current.field.roster[10] = {10u, 14u, 810u};
    fx_next.session.current.field.roster[11] = {1u, 10u, 420u};
    fx_next.session.action = captain::ActionContext{};
    fx_next.session.action->action = 0u;
    fx_next.session.action->power = 280u;
    fx_next.session.action->move_flags = 1u;

    captain::ClassicDuelCutInPresenter fx_presenter;
    const std::vector<captain::MatchEvent> fx_events{
        {{captain::ControlPresentationKind::script, 49u}},
        {{captain::ControlPresentationKind::script, 50u}},
        {{captain::ControlPresentationKind::script, 10u}},
        {{captain::ControlPresentationKind::script, 12u}},
        {{captain::ControlPresentationKind::script, 48u}},
    };
    fx_presenter.observe_step(fx_events, fx_prev, fx_next);

    // shot_windup with special move -> has_flame_trail, no hitstop, valid guts metrics
    {
        const auto v = fx_presenter.build_view(captain::ClassicLanguage::english);
        CHECK(v.beat_kind == captain::ClassicDuelCutInBeatKind::shot_windup);
        CHECK(v.has_flame_trail && !v.hitstop_active && !v.is_keeper_dive_freeze && !v.has_net_ripple);
        CHECK(v.display_left.stamina_pct > v.display_right.stamina_pct);
        CHECK(v.left_guts_pct > 50u);
        CHECK(!v.guts_clash_line.empty() && v.impact_callout.empty());
    }

    // shot_approach -> flame trail early, net ripple after frame 18
    CHECK(fx_presenter.skip_beat());
    {
        const auto v0 = fx_presenter.build_view(captain::ClassicLanguage::arabic);
        CHECK(v0.beat_kind == captain::ClassicDuelCutInBeatKind::shot_approach);
        CHECK(v0.has_flame_trail && !v0.has_net_ripple);
        CHECK(v0.right_to_left && v0.left_guts_pct < 50u);
        for (int i = 0; i < 18; ++i) {
            CHECK(fx_presenter.tick());
        }
        const auto v18 = fx_presenter.build_view(captain::ClassicLanguage::arabic);
        CHECK(v18.beat_kind == captain::ClassicDuelCutInBeatKind::shot_approach);
        CHECK(v18.has_net_ripple && !v18.impact_callout.empty());
    }

    // keeper_duel -> hitstop active frames 0..5, clears at frame 6; dive freeze active frames 0..21
    CHECK(fx_presenter.skip_beat());
    {
        const auto v0 = fx_presenter.build_view(captain::ClassicLanguage::english);
        CHECK(v0.beat_kind == captain::ClassicDuelCutInBeatKind::keeper_duel);
        CHECK(v0.hitstop_active && v0.is_keeper_dive_freeze);
        CHECK(!v0.impact_callout.empty());
        for (int i = 0; i < 6; ++i) {
            CHECK(fx_presenter.tick());
        }
        const auto v6 = fx_presenter.build_view(captain::ClassicLanguage::english);
        CHECK(!v6.hitstop_active && v6.is_keeper_dive_freeze);
    }

    // stunned_keeper -> hitstop + dive freeze
    CHECK(fx_presenter.skip_beat());
    {
        const auto v = fx_presenter.build_view(captain::ClassicLanguage::japanese);
        CHECK(v.beat_kind == captain::ClassicDuelCutInBeatKind::stunned_keeper);
        CHECK(v.hitstop_active && v.is_keeper_dive_freeze && !v.impact_callout.empty());
    }

    // goal_celebration -> hitstop + net ripple + evolving net_ripple_phase
    CHECK(fx_presenter.skip_beat());
    {
        const auto v0 = fx_presenter.build_view(captain::ClassicLanguage::english);
        CHECK(v0.beat_kind == captain::ClassicDuelCutInBeatKind::goal_celebration);
        CHECK(v0.hitstop_active && v0.has_net_ripple && v0.net_ripple_phase == 0u);
        CHECK(!v0.impact_callout.empty());
        for (int i = 0; i < 6; ++i) {
            CHECK(fx_presenter.tick());
        }
        const auto v6 = fx_presenter.build_view(captain::ClassicLanguage::english);
        CHECK(!v6.hitstop_active && v6.has_net_ripple && v6.net_ripple_phase == 2u);
    }
}

void test_wave_c_foundation_spotlight_shockwave_hotreload_and_profiler() {
    ++g_groups;

    captain::ClassicHostFoundationRuntime rt;
    captain::ClassicFoundationHostConfig cfg{};
    cfg.original_rules_locked = false;
    cfg.canvas_width = 320;
    cfg.canvas_height = 240;
    CHECK(rt.initialize(cfg));
    CHECK(!captain::classic_foundation_has_active_fx(rt));

    // 1. Standalone SpotLight2D triggers classic_foundation_has_active_fx.
    captain::SpotLight2D fl{};
    fl.offset_x = 128.0f;
    fl.offset_y = 40.0f;
    fl.range = 180.0f;
    fl.intensity = 1.1f;
    rt.ecs().transforms().upsert(captain::kStadiumFloodlightEntityBase, captain::Transform2D{24.0f, 32.0f, 1.0f, 1.0f, 0.0f, 30u});
    rt.ecs().spot_lights().upsert(captain::kStadiumFloodlightEntityBase, fl);
    CHECK(captain::classic_foundation_has_active_fx(rt));

    // Clamp preserves stadium floodlights (>= kStadiumFloodlightEntityBase) while clamping dynamic spot lights.
    rt.ecs().transforms().upsert(captain::kDynamicFxEntityBase, captain::Transform2D{5.0f, 5.0f, 1.0f, 1.0f, 0.0f, 20u});
    rt.ecs().spot_lights().upsert(captain::kDynamicFxEntityBase, fl);
    auto st = make_valid_state(40u, 0u, 0u, 0u, 100u);
    st.session.current.field.ball_x = 128u;
    st.session.current.field.ball_y = 120u;
    captain::clamp_classic_foundation_fx_transforms_to_pitch(rt, st, true);
    const auto fl_tx = rt.ecs().transforms().read(captain::kStadiumFloodlightEntityBase);
    const auto dyn_tx = rt.ecs().transforms().read(captain::kDynamicFxEntityBase);
    CHECK(fl_tx.has_value() && fl_tx->x == 24.0f && fl_tx->y == 32.0f);
    CHECK(dyn_tx.has_value() && dyn_tx->x == 128.0f && dyn_tx->y == 120.0f);

    // 2. Standalone ShockwaveRing triggers classic_foundation_has_active_fx.
    rt.ecs().spot_lights().clear();
    CHECK(!captain::classic_foundation_has_active_fx(rt));
    rt.ecs().spawn_shockwave_ring(128.0f, 120.0f, 6.0f, 32.0f, 0.4f, 0xFFD700FFu, 2.0f, true);
    CHECK(captain::classic_foundation_has_active_fx(rt));

    // 3. Original rules lockout clears SpotLight2D & ShockwaveRing.
    captain::trigger_classic_foundation_boss_moment_preview(rt, st, nullptr, false, true);
    CHECK(rt.original_rules_locked());
    CHECK(rt.ecs().spot_lights().size() == 0u && rt.ecs().shockwave_rings().size() == 0u);
    CHECK(!captain::classic_foundation_has_active_fx(rt));

    // 4. FrameProfiler phase aggregation.
    rt.begin_frame();
    rt.record_sim_us(150u);
    rt.record_ecs_us(90u);
    rt.record_render_us(420u);
    rt.record_audio_us(80u);
    rt.end_frame(59.94);
    const auto ps = rt.profiler_snapshot();
    CHECK(ps.sim_us == 150u && ps.ecs_us == 90u && ps.render_us == 420u && ps.audio_us == 80u);
    CHECK(ps.frame_total_us >= 740u);
    CHECK(rt.current_telemetry_snapshot().fps > 59.0 && rt.current_telemetry_snapshot().fps < 61.0);
}

void test_wave_d_perf_hud_view_rect_and_trilingual() {
    ++g_groups;

    captain::ClassicHostFoundationRuntime rt;
    captain::ClassicFoundationHostConfig cfg{};
    cfg.original_rules_locked = false;
    cfg.canvas_width = 640;
    cfg.canvas_height = 480;
    CHECK(rt.initialize(cfg));

    // Off by default -> inactive
    const auto off_view = captain::build_classic_perf_hud_view(rt, captain::ClassicLanguage::english, false);
    CHECK(!off_view.active);

    // Trigger night championship + frame timing -> trilingual EN/AR(RTL)/JA view
    CHECK(rt.trigger_weather_effect(captain::StadiumWeatherKind::night_championship, 1.0f));
    rt.begin_frame();
    rt.record_render_us(12500u);
    rt.end_frame(60.0);

    const auto en = captain::build_classic_perf_hud_view(rt, captain::ClassicLanguage::english, true, L"RioMod");
    const auto ar = captain::build_classic_perf_hud_view(rt, captain::ClassicLanguage::arabic, true, L"RioMod");
    const auto ja = captain::build_classic_perf_hud_view(rt, captain::ClassicLanguage::japanese, true, L"RioMod");

    CHECK(en.active && !en.right_to_left && !en.is_gl33);
    CHECK(ar.active && ar.right_to_left && ar.metrics_line.find(L'\u200e') != std::wstring::npos);
    CHECK(ja.active && !ja.right_to_left);
    CHECK(!en.backend_badge.empty() && !ar.backend_badge.empty() && !ja.backend_badge.empty());
    CHECK(en.backend_badge != ar.backend_badge && ar.backend_badge != ja.backend_badge);
    CHECK(en.context_badge.find(L"Night Cup") != std::wstring::npos);
    CHECK(ar.context_badge != en.context_badge && ja.context_badge != en.context_badge);

    // Rect placement fits inside pitch at 640x480, 960x720, and Win32 800x480 and mirrors horizontally.
    for (const auto& [px, py, pw, ph] : std::array<std::array<int, 4>, 3>{{
             {0, 0, 640, 480},
             {0, 0, 960, 720},
             {40, 150, 800, 480},
         }}) {
        const auto pitch = captain::ClassicCutInRect{px, py, pw, ph};
        const auto rl = captain::compute_classic_perf_hud_rect(px, py, pw, ph, false);
        const auto rr = captain::compute_classic_perf_hud_rect(px, py, pw, ph, true);
        CHECK(pitch.contains(rl) && pitch.contains(rr));
        CHECK(rl.x < rr.x);
    }
}

void test_sprint3_wave_a_flash_pk_whistle_toolbar_and_mod_kit() {
    ++g_groups;

    // 1. Scoreboard Goal Flash view & layout bounds.
    captain::MatchRuntimeState st{};
    st.session.current.field.ball_owner = 10u;
    st.session.current.field.roster[10] = {10u, std::uint8_t{1u}, std::uint16_t{500u}};

    const auto off_flash = captain::build_classic_scoreboard_goal_flash(
        st, false, 0u, captain::ClassicLanguage::english);
    CHECK(!off_flash.active);

    const auto fl_en = captain::build_classic_scoreboard_goal_flash(
        st, true, 0u, captain::ClassicLanguage::english);
    const auto fl_ar = captain::build_classic_scoreboard_goal_flash(
        st, true, 1u, captain::ClassicLanguage::arabic);
    const auto fl_ja = captain::build_classic_scoreboard_goal_flash(
        st, true, 0u, captain::ClassicLanguage::japanese);
    CHECK(fl_en.active && fl_ar.active && fl_ja.active);
    CHECK(fl_en.pulse_phase == 0u && fl_ar.pulse_phase == 1u);
    CHECK(fl_en.flash_badge == L"GOAL!!");
    CHECK(fl_ar.right_to_left && fl_ar.scorer_ribbon.find(L'\u200e') != std::wstring::npos);
    CHECK(fl_en.flash_badge != fl_ar.flash_badge && fl_ar.flash_badge != fl_ja.flash_badge);

    for (const auto& [sx, sy, sw, sh, hb] : std::array<std::array<int, 5>, 2>{{
             {400, 30, 160, 46, 110},
             {630, 24, 210, 50, 118},
         }}) {
        const auto lay = captain::compute_classic_scoreboard_flash_layout(sx, sy, sw, sh, hb);
        const captain::ClassicCutInRect score_box{sx, sy, sw, sh};
        CHECK(lay.badge_rect.valid() && lay.ribbon_rect.valid());
        CHECK(!lay.badge_rect.overlaps(score_box));
        CHECK(!lay.shimmer_left.overlaps(score_box) && !lay.shimmer_right.overlaps(score_box));
        CHECK(lay.ribbon_rect.y > hb);
        CHECK(!lay.ribbon_rect.overlaps(score_box));
    }

    // 2. PK kick tally dots (○ / ● / ✕) & Whistle Banner layout across EN/AR(RTL)/JA.
    CHECK(captain::classic_pk_dot_glyph(captain::ClassicPkTallyState::pending) == L'\u25CB');
    CHECK(captain::classic_pk_dot_glyph(captain::ClassicPkTallyState::scored) == L'\u25CF');
    CHECK(captain::classic_pk_dot_glyph(captain::ClassicPkTallyState::missed) == L'\u2715');
    CHECK(captain::classic_pk_dot_ascii(captain::ClassicPkTallyState::scored) == 'O');
    CHECK(captain::classic_pk_dot_ascii(captain::ClassicPkTallyState::missed) == 'X');

    for (const auto kind : {
             captain::ClassicWhistleBannerKind::halftime,
             captain::ClassicWhistleBannerKind::extra_time,
             captain::ClassicWhistleBannerKind::full_time,
             captain::ClassicWhistleBannerKind::shootout,
         }) {
        const auto be = captain::localized_whistle_banner_badge(kind, captain::ClassicLanguage::english);
        const auto ba = captain::localized_whistle_banner_badge(kind, captain::ClassicLanguage::arabic);
        const auto bj = captain::localized_whistle_banner_badge(kind, captain::ClassicLanguage::japanese);
        CHECK(!be.empty() && !ba.empty() && !bj.empty());
        CHECK(be != ba && ba != bj);
    }
    for (const auto& [px, py, pw] : std::array<std::array<int, 3>, 2>{{{26, 144, 575}, {40, 148, 800}}}) {
        for (const bool rtl : {false, true}) {
            const auto wl = captain::compute_classic_whistle_banner_layout(px, py, pw, rtl);
            CHECK(wl.card.contains(wl.accent_stripe));
            CHECK(wl.card.contains(wl.title_rect));
            CHECK(wl.card.contains(wl.whistle_pill));
            CHECK(wl.card.contains(wl.score_plaque));
            CHECK(wl.card.contains(wl.detail_rect));
            CHECK(wl.card.contains(wl.hint_rect));
            CHECK(!wl.title_rect.overlaps(wl.whistle_pill));
            CHECK(!wl.whistle_pill.overlaps(wl.score_plaque));
            CHECK(!wl.score_plaque.overlaps(wl.detail_rect));
            CHECK(!wl.detail_rect.overlaps(wl.hint_rect));
            if (rtl) {
                CHECK(wl.whistle_pill.x < wl.title_rect.x);
            } else {
                CHECK(wl.title_rect.x < wl.whistle_pill.x);
            }
        }
    }

    // 3. Unified Footer Toolbar (Stage Badge + 7 Hotkeys including Shift+F10 HUD) with 0 overlap.
    for (const auto& [bx, by, bw, bh] : std::array<std::array<int, 4>, 2>{{
             {26, 682, 908, 26},
             {36, 718, 1128, 28},
         }}) {
        for (const bool rtl : {false, true}) {
            const auto lay = captain::compute_classic_footer_toolbar_layout(bx, by, bw, bh, rtl);
            CHECK(lay.bar_rect.contains(lay.stage_rect));
            for (std::size_t i = 0u; i < 7u; ++i) {
                CHECK(lay.bar_rect.contains(lay.pill_rects[i]));
                CHECK(!lay.stage_rect.overlaps(lay.pill_rects[i]));
                if (i + 1u < 7u) {
                    CHECK(!lay.pill_rects[i].overlaps(lay.pill_rects[i + 1u]));
                    CHECK(lay.pill_rects[i].right() < lay.pill_rects[i + 1u].x);
                }
            }
            if (rtl) {
                CHECK(lay.stage_rect.x > lay.pill_rects[6].x);
            } else {
                CHECK(lay.stage_rect.x < lay.pill_rects[0].x);
            }
        }
    }
    const auto tb_en = captain::build_classic_footer_toolbar(
        captain::ClassicLanguage::english, L"S1 \u00B7 Rio Cup", L"T", false, true);
    const auto tb_ar = captain::build_classic_footer_toolbar(
        captain::ClassicLanguage::arabic, L"\u0645\u0661", L"T", true, true);
    const auto tb_ja = captain::build_classic_footer_toolbar(
        captain::ClassicLanguage::japanese, L"\u7B2C1\u6226", L"T", false, false);
    CHECK(tb_en.pills[0].key_text == L"F1" && tb_en.pills[5].key_text == L"F11" &&
          tb_en.pills[6].key_text == L"Shift+F10" && tb_en.pills[6].highlight_hud);
    CHECK(tb_ar.right_to_left && tb_ar.pills[0].key_text == L"Shift+F10" && tb_ar.pills[0].highlight_hud);
    CHECK(tb_ar.pills[2].key_text == L"M" && tb_ar.pills[2].highlight_muted);
    CHECK(tb_ja.pills[6].key_text == L"Shift+F10" && !tb_ja.pills[6].highlight_hud);

    // 4. Custom Mod Kit (examples/rebirth_showcase_kit/) + Custom Sprite Palette Override integration.
    std::filesystem::path kit_dir = std::filesystem::path("examples/rebirth_showcase_kit");
    if (!std::filesystem::exists(kit_dir / "manifest.json")) {
        kit_dir = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() /
            "examples" / "rebirth_showcase_kit";
    }
    CHECK(std::filesystem::exists(kit_dir / "manifest.json"));
    captain::ClassicHostStoryController story;
    captain::ClassicAudioMixer audio;
    captain::ClassicHostOfflineExtras extras;
    std::optional<captain::ClassicSpritePackRenderer> sprites;
    sprites.emplace();
    captain::ClassicHostModManager mods;
    mods.load_mod_pack(kit_dir, story, audio, extras, sprites);
    CHECK(mods.has_mod());
    CHECK(extras.shader().name == "night_stadium_bloom");
    const auto fl_mod_en = captain::build_classic_scoreboard_goal_flash(
        st, true, 0u, captain::ClassicLanguage::english, mods.name_overrides(captain::ClassicLanguage::english));
    const auto fl_mod_ar = captain::build_classic_scoreboard_goal_flash(
        st, true, 0u, captain::ClassicLanguage::arabic, mods.name_overrides(captain::ClassicLanguage::arabic));
    const auto fl_mod_ja = captain::build_classic_scoreboard_goal_flash(
        st, true, 0u, captain::ClassicLanguage::japanese, mods.name_overrides(captain::ClassicLanguage::japanese));
    CHECK(fl_mod_en.scorer_ribbon.find(L"Tsubasa Ozora") != std::wstring::npos);
    CHECK(fl_mod_ar.scorer_ribbon.find(L"\u062A\u0633\u0648\u0628\u0627\u0633\u0627") != std::wstring::npos);
    CHECK(fl_mod_ja.scorer_ribbon.find(L"\u5927\u7A7A\u7FFC") != std::wstring::npos);

    captain::ClassicTeamKit mod_kit = captain::default_team_kit(0u, false);
    mod_kit.jersey_primary = {0xEE, 0x22, 0x55, 0xFF};
    mod_kit.jersey_secondary = {0xFF, 0xEE, 0x44, 0xFF};
    sprites->set_custom_team_kit(0u, false, mod_kit);
    const auto resolved_kit = sprites->team_kit(0u, false);
    CHECK(resolved_kit.jersey_primary.r == 0xEE && resolved_kit.jersey_primary.g == 0x22);
}

void test_sprint3_wave_b_shake_clamp_pk_hud_nudge_and_showcase_glsl() {
    ++g_groups;

    // 1. Perf HUD nudge above pitch when fullscreen bottom modal is active (#478).
    for (const bool rtl : {false, true}) {
        const auto normal_r = captain::compute_classic_perf_hud_rect(26, 144, 575, 345, rtl, false);
        const auto nudged_r = captain::compute_classic_perf_hud_rect(26, 144, 575, 345, rtl, true);
        CHECK(normal_r.y >= 144);
        CHECK(nudged_r.bottom() <= 144 && nudged_r.y >= 4);
    }

    // 2. Clamped Foundation camera shake: 0 in Original / --render-check, clamped [-6, 6] in Rebirth.
    captain::ClassicHostFoundationRuntime rt;
    captain::ClassicFoundationHostConfig orig_cfg{};
    orig_cfg.original_rules_locked = true;
    orig_cfg.canvas_width = 640;
    orig_cfg.canvas_height = 480;
    CHECK(rt.initialize(orig_cfg));
    rt.ecs().camera_impulses().upsert(
        captain::kCameraEntityId, captain::CameraImpulse{18.0f, -14.0f, 0.95f, 2.5f, 0.0f});
    const auto orig_shake = captain::compute_classic_foundation_camera_shake(rt, false);
    CHECK(orig_shake.offset_x == 0 && orig_shake.offset_y == 0);

    std::filesystem::path kit_dir = std::filesystem::path("examples/rebirth_showcase_kit");
    if (!std::filesystem::exists(kit_dir / "manifest.json")) {
        kit_dir = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() /
            "examples" / "rebirth_showcase_kit";
    }
    CHECK(std::filesystem::exists(kit_dir / "boss_events.json"));
    CHECK(std::filesystem::exists(kit_dir / "shaders" / "night_stadium_bloom.glsl"));

    // Original rejects rule-modifying showcase pack and keeps custom shader inactive.
    std::string err;
    CHECK(!captain::attach_classic_mod_pack_with_showcase_glsl(rt, kit_dir, err));
    CHECK(!rt.custom_shader_status().active);
    rt.shutdown();

    // Unlocked Rebirth initializes supervisory_port=0, loads boss_events.json, and attaches night_stadium_bloom.glsl.
    captain::ClassicFoundationHostConfig reb_cfg{};
    reb_cfg.original_rules_locked = false;
    reb_cfg.supervisory_port = std::uint16_t{0u};
    reb_cfg.canvas_width = 640;
    reb_cfg.canvas_height = 480;
    CHECK(rt.initialize(reb_cfg));
    CHECK(captain::attach_classic_mod_pack_with_showcase_glsl(rt, kit_dir, err));
    CHECK(rt.boss_event_dispatcher().telemetry().rules_loaded >= 6u);
    CHECK(rt.active_shader().name == "night_stadium_bloom");
    CHECK(rt.active_mod_snapshot() != nullptr &&
          rt.active_mod_snapshot()->custom_glsl_source.has_value() &&
          rt.active_mod_snapshot()->custom_glsl_relative_path.find("night_stadium_bloom.glsl") != std::string::npos);

    rt.ecs().camera_impulses().upsert(
        captain::kCameraEntityId, captain::CameraImpulse{18.0f, -14.0f, 0.95f, 2.5f, 0.0f});
    const auto clamped_shake = captain::compute_classic_foundation_camera_shake(rt, false);
    CHECK(clamped_shake.offset_x == 6 && clamped_shake.offset_y == -6);
    const auto rcheck_shake = captain::compute_classic_foundation_camera_shake(rt, true);
    CHECK(rcheck_shake.offset_x == 0 && rcheck_shake.offset_y == 0);
    for (int step = 0; step < 5; ++step) {
        rt.ecs().step_presentation(0.016f);
        const auto live_shake = captain::compute_classic_foundation_camera_shake(rt, false);
        CHECK(live_shake.offset_x >= -6 && live_shake.offset_x <= 6);
        CHECK(live_shake.offset_y >= -6 && live_shake.offset_y <= 6);
    }
}

void test_sprint3_wave_c_lighting_schedule_zoom_framing_and_swatch() {
    ++g_groups;

    // 1. Lighting progress percentage & zoomed pitch rect calculation.
    captain::MatchRuntimeState st{};
    st.session.current.clock.remaining = 180u;
    CHECK_NEAR(captain::compute_classic_lighting_progress_pct(st), 0.0f, 0.05f);
    st.session.current.clock.remaining = 90u;
    CHECK_NEAR(captain::compute_classic_lighting_progress_pct(st), 50.0f, 0.05f);
    st.session.current.clock.remaining = 0u;
    CHECK_NEAR(captain::compute_classic_lighting_progress_pct(st), 100.0f, 0.05f);

    const captain::ClassicCutInRect base_pitch{26, 144, 575, 345};
    const auto id_rect = captain::compute_classic_zoomed_pitch_rect(base_pitch, 1.0f);
    CHECK(id_rect.x == base_pitch.x && id_rect.y == base_pitch.y &&
          id_rect.w == base_pitch.w && id_rect.h == base_pitch.h);
    const auto zm_rect = captain::compute_classic_zoomed_pitch_rect(base_pitch, 1.12f);
    CHECK(zm_rect.w > base_pitch.w && zm_rect.h > base_pitch.h);
    CHECK(zm_rect.x < base_pitch.x && zm_rect.y < base_pitch.y);
    const auto cap_rect = captain::compute_classic_zoomed_pitch_rect(base_pitch, 1.50f);
    CHECK(cap_rect.w == zm_rect.w && cap_rect.h == zm_rect.h);

    // 2. LightingSchedule progression + clamped camera_zoom_bias/shake framing.
    std::filesystem::path kit_dir = std::filesystem::path("examples/rebirth_showcase_kit");
    if (!std::filesystem::exists(kit_dir / "manifest.json")) {
        kit_dir = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() /
            "examples" / "rebirth_showcase_kit";
    }
    captain::ClassicHostFoundationRuntime rt;
    captain::ClassicFoundationHostConfig cfg{};
    cfg.original_rules_locked = false;
    cfg.supervisory_port = std::uint16_t{0u};
    cfg.canvas_width = 640;
    cfg.canvas_height = 480;
    CHECK(rt.initialize(cfg));
    std::string err;
    CHECK(captain::attach_classic_mod_pack_with_showcase_glsl(rt, kit_dir, err));

    st.session.current.clock.remaining = 180u;
    captain::sync_classic_lighting_schedule_from_state(rt, st, true);
    const auto early_env = rt.ecs().active_environment_lighting();
    st.session.current.clock.remaining = 5u;
    captain::sync_classic_lighting_schedule_from_state(rt, st, true);
    const auto late_env = rt.ecs().active_environment_lighting();
    CHECK(early_env.ambient_r > late_env.ambient_r);
    CHECK(late_env.ambient_intensity < early_env.ambient_intensity);
    CHECK(late_env.ambient_b > early_env.ambient_b);

    rt.ecs().camera_impulses().upsert(
        captain::kCameraEntityId, captain::CameraImpulse{14.0f, -12.0f, 0.9f, 2.5f, 0.30f});
    const auto live_frame = captain::compute_classic_foundation_camera_framing(rt, false);
    CHECK(live_frame.offset_x == 6 && live_frame.offset_y == -6);
    CHECK_NEAR(live_frame.zoom_scale, 1.12f, 0.001f);
    const auto rc_frame = captain::compute_classic_foundation_camera_framing(rt, true);
    CHECK(rc_frame.offset_x == 0 && rc_frame.offset_y == 0 && rc_frame.zoom_scale == 1.0f);

    // 3. Rebirth Kit & Shader Swatch View across EN / AR(RTL) / JA.
    captain::ClassicSpritePackRenderer sprites;
    const auto def_en = captain::build_classic_kit_shader_swatch_view(
        rt, &sprites, 3u, L"Crisp Pixel", captain::ClassicLanguage::english);
    CHECK(!def_en.has_custom_kit_override && def_en.custom_glsl_active);
    CHECK(def_en.shader_badge.find(L"night_stadium_bloom.glsl") != std::wstring::npos);

    captain::ClassicTeamKit ckit = captain::default_team_kit(0u, false);
    ckit.jersey_primary = {0xE8, 0x24, 0x72, 0xFF};
    ckit.jersey_secondary = {0xFF, 0xEE, 0x44, 0xFF};
    sprites.set_custom_team_kit(0u, false, ckit);
    for (const auto lang : {captain::ClassicLanguage::english,
                            captain::ClassicLanguage::arabic,
                            captain::ClassicLanguage::japanese}) {
        const auto sw = captain::build_classic_kit_shader_swatch_view(
            rt, &sprites, 3u, L"Shader", lang);
        CHECK(sw.has_custom_kit_override && sw.custom_glsl_active);
        CHECK(sw.home_primary.r == 0xE8 && sw.home_primary.g == 0x24 && sw.home_primary.b == 0x72);
        CHECK(sw.shader_badge.find(L"night_stadium_bloom.glsl") != std::wstring::npos);
        CHECK(!sw.kit_label.empty());
    }
    const auto sw_en = captain::build_classic_kit_shader_swatch_view(
        rt, &sprites, 3u, L"Shader", captain::ClassicLanguage::english);
    const auto sw_ar = captain::build_classic_kit_shader_swatch_view(
        rt, &sprites, 3u, L"Shader", captain::ClassicLanguage::arabic);
    const auto sw_ja = captain::build_classic_kit_shader_swatch_view(
        rt, &sprites, 3u, L"Shader", captain::ClassicLanguage::japanese);
    CHECK(sw_ar.right_to_left && !sw_en.right_to_left && !sw_ja.right_to_left);
    CHECK(sw_en.kit_label != sw_ar.kit_label && sw_ar.kit_label != sw_ja.kit_label);
}

void test_sprint3_wave_d_camera_director_and_replay_fx_pins() {
    ++g_groups;

    std::filesystem::path kit_dir = std::filesystem::path("examples/rebirth_showcase_kit");
    if (!std::filesystem::exists(kit_dir / "manifest.json")) {
        kit_dir = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() /
            "examples" / "rebirth_showcase_kit";
    }
    CHECK(std::filesystem::exists(kit_dir / "boss_events.json"));

    captain::ClassicHostFoundationRuntime rt;
    captain::ClassicFoundationHostConfig cfg{};
    cfg.original_rules_locked = false;
    cfg.supervisory_port = std::uint16_t{0u};
    cfg.canvas_width = 640;
    cfg.canvas_height = 480;
    CHECK(rt.initialize(cfg));
    std::string err;
    CHECK(captain::attach_classic_mod_pack_with_showcase_glsl(rt, kit_dir, err));

    // 1. Default framing without override preserves 1.0f..1.12f clamp and pan == 0.
    const auto base_framing = captain::compute_classic_foundation_camera_framing(rt, false);
    CHECK(!base_framing.camera_override_active);
    CHECK(base_framing.pan_x == 0 && base_framing.pan_y == 0);

    // 2. Supervisory Camera Director zoom & pan clamped cleanly to [0.85, 1.50] and [-64, 64].
    CHECK(rt.supervisory_bridge() != nullptr);
    const std::string rpc_ok = rt.supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":401,\"method\":\"set_camera_override\","
        "\"params\":{\"zoom\":1.38,\"pan_x\":42,\"pan_y\":-28}}");
    CHECK(rpc_ok.find("\"error\"") == std::string::npos);
    (void)rt.poll_supervisory();
    CHECK(rt.has_camera_override());
    const auto ovr_framing = captain::compute_classic_foundation_camera_framing(rt, false);
    CHECK(ovr_framing.camera_override_active);
    CHECK_NEAR(ovr_framing.zoom_scale, 1.38f, 0.01f);
    CHECK(ovr_framing.pan_x == 42 && ovr_framing.pan_y == -28);

    const captain::ClassicCutInRect base_pitch{26, 144, 575, 345};
    const auto pan_zoom_rect = captain::compute_classic_zoomed_pitch_rect(base_pitch, ovr_framing);
    CHECK(pan_zoom_rect.w > base_pitch.w && pan_zoom_rect.h > base_pitch.h);
    CHECK(pan_zoom_rect.x != base_pitch.x - (pan_zoom_rect.w - base_pitch.w) / 2);

    // Zoom-out 0.85x + pan clamp bounds [-64, 64] & [0.85, 1.50].
    rt.ecs().set_camera_override(0.50f, 120.0f, -120.0f, true);
    const auto clamped_ovr = captain::compute_classic_foundation_camera_framing(rt, false);
    CHECK(clamped_ovr.camera_override_active);
    CHECK_NEAR(clamped_ovr.zoom_scale, 0.85f, 0.01f);
    CHECK(clamped_ovr.pan_x == 64 && clamped_ovr.pan_y == -64);
    const auto shrunk_rect = captain::compute_classic_zoomed_pitch_rect(base_pitch, clamped_ovr);
    CHECK(shrunk_rect.w < base_pitch.w && shrunk_rect.h < base_pitch.h);

    // --render-check or Original mode strictly forces 0/0/1.0f framing.
    const auto rc_framing = captain::compute_classic_foundation_camera_framing(rt, true);
    CHECK(!rc_framing.camera_override_active && rc_framing.pan_x == 0 && rc_framing.pan_y == 0);
    CHECK_NEAR(rc_framing.zoom_scale, 1.0f, 0.001f);
    const auto rc_rect = captain::compute_classic_zoomed_pitch_rect(base_pitch, rc_framing);
    CHECK(rc_rect.x == base_pitch.x && rc_rect.y == base_pitch.y &&
          rc_rect.w == base_pitch.w && rc_rect.h == base_pitch.h);

    // 3. Replay FX pins: empty when theater closed or Original; color-coded Gold/Cyan when active.
    CHECK(captain::build_classic_replay_fx_pins(rt, false).empty());
    CHECK(rt.trigger_weather_effect(captain::StadiumWeatherKind::stadium_rain, 0.85f));
    captain::MatchRuntimeState mid_state{};
    mid_state.last_sequence = 24u;
    mid_state.session.current.clock.remaining = 90u;
    captain::MatchStepResult step_res{};
    step_res.events.push_back(captain::MatchEvent{{captain::ControlPresentationKind::script, 50u}});
    rt.consume_match_step(mid_state, step_res, nullptr, true, 0.016f, true);
    CHECK(rt.trigger_boss_moment_archetype(captain::agy::BossMomentArchetype::overdrive_aura));

    const auto pins = captain::build_classic_replay_fx_pins(rt, true);
    CHECK(pins.size() >= 2u);
    bool saw_gold = false;
    bool saw_cyan = false;
    for (const auto& p : pins) {
        CHECK(p.ratio >= 0.0 && p.ratio <= 1.0);
        if (p.kind == captain::ClassicReplayFxPinKind::goal_or_boss) {
            saw_gold = true;
        } else if (p.kind == captain::ClassicReplayFxPinKind::weather_or_glsl) {
            saw_cyan = true;
        }
    }
    CHECK(saw_gold && saw_cyan);

    rt.set_original_rules_locked(true);
    CHECK(!rt.has_camera_override());
    CHECK(captain::compute_classic_foundation_camera_framing(rt, false).zoom_scale == 1.0f);
    CHECK(captain::build_classic_replay_fx_pins(rt, true).empty());
    rt.shutdown();
}

void test_sprint4_wave_a_audio_ducking_and_boss_carrier_halo() {
    ++g_groups;

    // 1. Pure integer Q12 BGM ducking envelope (~65% floor decaying back over ~45 frames).
    captain::ClassicAudioMixer mixer{};
    captain::ClassicHostAudioEngine audio_a{};
    captain::ClassicHostAudioEngine audio_b{};
    audio_a.synth().set_sample_rate(44100u);
    audio_b.synth().set_sample_rate(44100u);
    audio_a.synth().set_bgm_track(captain::ClassicChiptuneBgmTrack::play_first_half);
    audio_b.synth().set_bgm_track(captain::ClassicChiptuneBgmTrack::play_first_half);

    // Measure unducked RMS-proxy (sum abs) vs ducked sum abs over 8 frames.
    const auto unducked = audio_a.render_frames(mixer, 735u * 8u);
    audio_b.trigger_bgm_duck(45u, 2662, 8u);
    CHECK(audio_b.is_bgm_duck_active());
    CHECK(audio_b.current_bgm_duck_q12() == 2662);
    const auto ducked = audio_b.render_frames(mixer, 735u * 8u);
    std::int64_t sum_unducked = 0;
    std::int64_t sum_ducked = 0;
    for (std::size_t i = 0u; i < unducked.size(); ++i) {
        sum_unducked += std::abs(static_cast<int>(unducked[i]));
        sum_ducked += std::abs(static_cast<int>(ducked[i]));
    }
    CHECK(sum_unducked > 0 && sum_ducked > 0 && sum_ducked < sum_unducked);

    // Determinism & full ~45-frame release back to 4096 (100%).
    audio_a.reset();
    audio_a.synth().set_bgm_track(captain::ClassicChiptuneBgmTrack::play_first_half);
    audio_a.trigger_bgm_duck(45u, 2662, 8u);
    const auto ducked_det = audio_a.render_frames(mixer, 735u * 8u);
    CHECK(ducked == ducked_det);

    (void)audio_a.render_frames(mixer, 735u * 50u);
    CHECK(!audio_a.is_bgm_duck_active());
    CHECK(audio_a.current_bgm_duck_q12() == 4096);

    // Cut-in beat cue, goal celebration SFX, and story voice dub all duck BGM cleanly.
    captain::ClassicAudioEventRouter::play_duel_cutin_cue(
        captain::ClassicAudioEventRouter::DuelBeatCueKind::shot_windup, mixer, true, 0.0f, &audio_a);
    CHECK(audio_a.current_bgm_duck_q12() == 2662);
    (void)audio_a.render_frames(mixer, 735u * 60u);
    CHECK(audio_a.current_bgm_duck_q12() == 4096);

    audio_a.notify_story_voice_dub(mixer, false);
    CHECK(audio_a.current_bgm_duck_q12() == 2662);

    // Muted / --no-audio headless mixer outputs exact silence even while duck envelope is active.
    mixer.set_muted(true);
    const auto silenced = audio_a.render_frames(mixer, 735u);
    for (const auto sample : silenced) {
        CHECK(sample == 0);
    }

    // 2. Player-attached Boss Carrier Halo + Pitch Ticker + Perf HUD Duck badge.
    captain::ClassicHostFoundationRuntime rt;
    captain::ClassicFoundationHostConfig cfg{};
    cfg.original_rules_locked = false;
    cfg.canvas_width = 640;
    cfg.canvas_height = 480;
    CHECK(rt.initialize(cfg));

    captain::MatchRuntimeState st{};
    st.session.current.field.ball_owner = 7u;
    st.session.current.field.motion[captain::field_motion_index(7u)].x = static_cast<std::uint16_t>(140u << 8u);
    st.session.current.field.motion[captain::field_motion_index(7u)].y = static_cast<std::uint16_t>(112u << 8u);
    rt.ecs().boss_auras().upsert(
        captain::kFieldPlayerEntityBase + 7u,
        captain::BossMomentAura{true, 7u, 3u, 1.4f, 4.0f, 0.25f, 28.0f, 0xFFD700FFu, 0x40E0FFFFu, 7u});

    const auto halo_en = captain::build_classic_boss_carrier_halo_view(
        rt, st, captain::ClassicLanguage::english, true, false);
    const auto halo_ar = captain::build_classic_boss_carrier_halo_view(
        rt, st, captain::ClassicLanguage::arabic, true, false);
    const auto halo_ja = captain::build_classic_boss_carrier_halo_view(
        rt, st, captain::ClassicLanguage::japanese, true, false);
    CHECK(halo_en.active && halo_en.has_player_halo && halo_en.player_id == 7u);
    CHECK((halo_en.world_x_8_8 >> 8u) == 140u && (halo_en.world_y_8_8 >> 8u) == 112u);
    CHECK(!halo_en.right_to_left && halo_ar.right_to_left && !halo_ja.right_to_left);
    CHECK(halo_en.ticker_text != halo_ar.ticker_text && halo_ar.ticker_text != halo_ja.ticker_text);

    const auto ph_duck = captain::build_classic_perf_hud_view(
        rt, captain::ClassicLanguage::english, true, L"Rebirth", captain::classic_audio_duck_pct(audio_a));
    CHECK(ph_duck.metrics_line.find(L"Duck") != std::wstring::npos);

    // Classic Original produces strictly inactive halo/ticker.
    rt.set_original_rules_locked(true);
    CHECK(!captain::build_classic_boss_carrier_halo_view(
        rt, st, captain::ClassicLanguage::english, true, true).active);
    CHECK(!captain::build_classic_boss_carrier_halo_view(
        rt, st, captain::ClassicLanguage::english, false, true).active);
    rt.shutdown();
}

void test_sprint4_wave_b_chromatic_emitters_and_duck_bar() {
    ++g_groups;

    std::filesystem::path kit_dir = std::filesystem::path("examples/rebirth_showcase_kit");
    if (!std::filesystem::exists(kit_dir / "manifest.json")) {
        kit_dir = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() /
            "examples" / "rebirth_showcase_kit";
    }
    CHECK(std::filesystem::exists(kit_dir / "boss_events.json"));

    // 1. Showcase particle_emitters + chromatic_pulse + contrast_boost on goal/special preview.
    captain::ClassicHostFoundationRuntime rt;
    captain::ClassicFoundationHostConfig cfg{};
    cfg.original_rules_locked = false;
    cfg.canvas_width = 640;
    cfg.canvas_height = 480;
    CHECK(rt.initialize(cfg));
    std::string err;
    CHECK(captain::attach_classic_mod_pack_with_showcase_glsl(rt, kit_dir, err));
    CHECK(rt.boss_event_dispatcher().emitter_profiles().find_by_id("gold_spark_burst") != nullptr);
    CHECK(rt.boss_event_dispatcher().emitter_profiles().find_by_id("goal_fountain_gold") != nullptr);

    captain::MatchRuntimeState st{};
    st.session.current.field.ball_owner = 10u;
    captain::trigger_classic_foundation_goal_showcase_preview(rt, st, nullptr, true, true);
    CHECK(rt.ecs().particles().size() >= 16u);
    const auto env = rt.ecs().active_environment_lighting();
    CHECK(env.chromatic_pulse > 0.4f && env.contrast_boost > 0.25f);

    // SW backend renders chromatic_pulse + contrast_boost + particles cleanly.
    auto sw_surf = captain::ClassicRgbaSurface::create(640, 480, captain::ClassicPixelFormat::bgra8888);
    sw_surf.clear(captain::ClassicRgbaColor{24, 96, 52, 255});
    captain::ClassicPresentViewport vp{};
    vp.content_x = 16;
    vp.content_y = 48;
    vp.content_width = 560;
    vp.content_height = 336;
    vp.logical_width = 256;
    vp.logical_height = 240;
    CHECK(rt.render_fx_and_lighting(
        sw_surf, vp, captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crisp_pixel)));

    // 2. Classic Original mode keeps 0 particles & 0 chromatic/contrast effect even if preview invoked.
    captain::ClassicHostFoundationRuntime orig_rt;
    captain::ClassicFoundationHostConfig orig_cfg{};
    orig_cfg.original_rules_locked = true;
    orig_cfg.canvas_width = 640;
    orig_cfg.canvas_height = 480;
    CHECK(orig_rt.initialize(orig_cfg));
    captain::trigger_classic_foundation_goal_showcase_preview(orig_rt, st, nullptr, false, true);
    CHECK(orig_rt.ecs().particles().size() == 0u);
    const auto orig_env = orig_rt.ecs().active_environment_lighting();
    CHECK(orig_env.chromatic_pulse == 0.0f && orig_env.contrast_boost == 0.0f);
    orig_rt.shutdown();

    // 3. Perf HUD view exposes duck_active & bgm_duck_pct cleanly for EN/AR/JA micro-bar.
    const auto ph_duck = captain::build_classic_perf_hud_view(
        rt, captain::ClassicLanguage::arabic, true, L"Rebirth", 65);
    CHECK(ph_duck.active && ph_duck.duck_active && ph_duck.bgm_duck_pct == 65);
    const auto ph_full = captain::build_classic_perf_hud_view(
        rt, captain::ClassicLanguage::english, true, L"Rebirth", 100);
    CHECK(ph_full.active && !ph_full.duck_active && ph_full.bgm_duck_pct == 100);
    rt.shutdown();
}

void test_sprint4_wave_c_balanced_lighting_wireframes_and_hud_badge() {
    ++g_groups;

    std::filesystem::path kit_dir = std::filesystem::path("examples/rebirth_showcase_kit");
    if (!std::filesystem::exists(kit_dir / "manifest.json")) {
        kit_dir = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() /
            "examples" / "rebirth_showcase_kit";
    }
    CHECK(std::filesystem::exists(kit_dir / "boss_events.json"));

    captain::ClassicHostFoundationRuntime rt;
    captain::ClassicFoundationHostConfig cfg{};
    cfg.original_rules_locked = false;
    cfg.canvas_width = 640;
    cfg.canvas_height = 480;
    CHECK(rt.initialize(cfg));
    std::string err;
    CHECK(captain::attach_classic_mod_pack_with_showcase_glsl(rt, kit_dir, err));

    // 1. Combined Boss Moment + Goal Showcase preview stays balanced (soft-clamped floodlights & flash).
    captain::MatchRuntimeState st{};
    st.session.current.field.ball_owner = 10u;
    captain::trigger_classic_foundation_boss_moment_preview(rt, st, nullptr, true, true);
    captain::trigger_classic_foundation_goal_showcase_preview(rt, st, nullptr, true, true);
    const auto env = rt.ecs().active_environment_lighting();
    CHECK(env.ambient_r <= 0.4401f && env.ambient_g <= 0.5201f && env.ambient_b <= 0.6601f);
    CHECK(env.ambient_intensity <= 0.5801f);
    CHECK(env.flash_alpha <= 0.0301f);
    CHECK(env.chromatic_pulse > 0.4f && env.contrast_boost > 0.25f);

    const auto& spots = rt.ecs().spot_lights();
    for (std::size_t i = 0u; i < spots.size(); ++i) {
        if (spots.active[i] == 0u) continue;
        if (spots.entities[i] >= captain::kStadiumFloodlightEntityBase &&
            spots.entities[i] < captain::kStadiumFloodlightEntityBase + 16u) {
            CHECK(spots.intensity[i] <= 0.1401f);
        } else {
            CHECK(spots.intensity[i] <= 0.3001f);
        }
    }
    const auto& pts = rt.ecs().point_lights();
    for (std::size_t i = 0u; i < pts.size(); ++i) {
        if (pts.active[i] != 0u) {
            CHECK(pts.intensity[i] <= 0.3601f);
        }
    }

    // 2. PitchTriggerZone wireframes: OFF by default / Original, active & pitch-contained when F3 debug open.
    const captain::ClassicCutInRect pitch_box{26, 144, 575, 345};
    CHECK(captain::build_classic_pitch_zone_wireframes(rt, false, true, pitch_box).empty());
    CHECK(captain::build_classic_pitch_zone_wireframes(rt, true, false, pitch_box).empty());
    const auto wfs = captain::build_classic_pitch_zone_wireframes(rt, true, true, pitch_box);
    CHECK(wfs.size() >= 2u);
    bool saw_penalty = false;
    bool saw_center = false;
    for (const auto& wf : wfs) {
        CHECK(pitch_box.contains(wf.rect));
        if (wf.zone_id == "penalty_box_surge") saw_penalty = true;
        if (wf.zone_id == "center_circle_spark") saw_center = true;
    }
    CHECK(saw_penalty && saw_center);

    const auto vp_rtl = captain::ClassicPitchViewport::create(
        captain::ClassicViewportSpec{captain::ClassicViewportAspect::aspect_16_9,
                                     captain::ClassicCameraMode::fit_pitch, 2, true, false, true});
    const auto wfs_rtl = captain::build_classic_pitch_zone_wireframes(rt, true, true, pitch_box, &vp_rtl);
    CHECK(wfs_rtl.size() == wfs.size());
    for (const auto& wf : wfs_rtl) {
        CHECK(pitch_box.contains(wf.rect));
    }

    // 3. Concise non-clipping Perf HUD weather context badge & widened HUD rect.
    CHECK(rt.trigger_weather_effect(captain::StadiumWeatherKind::night_championship, 1.0f));
    const auto ph_en = captain::build_classic_perf_hud_view(
        rt, captain::ClassicLanguage::english, true, L"Rebirth Showcase Mod", 100);
    const auto ph_ar = captain::build_classic_perf_hud_view(
        rt, captain::ClassicLanguage::arabic, true, L"Rebirth Showcase Mod", 100);
    const auto ph_ja = captain::build_classic_perf_hud_view(
        rt, captain::ClassicLanguage::japanese, true, L"Rebirth Showcase Mod", 100);
    CHECK(ph_en.context_badge == L"Night Cup");
    CHECK(!ph_ar.context_badge.empty() && !ph_ja.context_badge.empty());
    CHECK(ph_ar.context_badge != ph_en.context_badge && ph_ja.context_badge != ph_en.context_badge);
    const auto rect_800 = captain::compute_classic_perf_hud_rect(40, 150, 800, 480, false);
    CHECK(rect_800.w >= 360);

    // Classic Original stays strictly untouched.
    captain::ClassicHostFoundationRuntime orig_rt;
    captain::ClassicFoundationHostConfig orig_cfg{};
    orig_cfg.original_rules_locked = true;
    orig_cfg.canvas_width = 640;
    orig_cfg.canvas_height = 480;
    CHECK(orig_rt.initialize(orig_cfg));
    captain::soft_clamp_classic_showcase_lighting(orig_rt);
    CHECK(captain::build_classic_pitch_zone_wireframes(orig_rt, true, true, pitch_box).empty());
    orig_rt.shutdown();
    rt.shutdown();
}

void test_sprint4_wave_d_pitch_clip_and_weather_zone_telemetry() {
    ++g_groups;

    std::filesystem::path kit_dir = std::filesystem::path("examples/rebirth_showcase_kit");
    if (!std::filesystem::exists(kit_dir / "manifest.json")) {
        kit_dir = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() /
            "examples" / "rebirth_showcase_kit";
    }
    CHECK(std::filesystem::exists(kit_dir / "boss_events.json"));

    captain::ClassicHostFoundationRuntime rt;
    captain::ClassicFoundationHostConfig cfg{};
    cfg.original_rules_locked = false;
    cfg.canvas_width = 960;
    cfg.canvas_height = 720;
    CHECK(rt.initialize(cfg));
    std::string err;
    CHECK(captain::attach_classic_mod_pack_with_showcase_glsl(rt, kit_dir, err));

    // 1. render_classic_fx_clipped_to_pitch preserves all pixels outside pitch_clip even under active FX/zoom.
    const captain::ClassicCutInRect pitch_clip{26, 144, 575, 345};
    auto surf = captain::ClassicRgbaSurface::create(960, 720, captain::ClassicPixelFormat::bgra8888);
    const captain::ClassicRgbaColor border_sentinel{12, 34, 56, 255};
    surf.clear(border_sentinel);
    captain::MatchRuntimeState st{};
    st.session.current.field.ball_owner = 10u;
    captain::trigger_classic_foundation_boss_moment_preview(rt, st, nullptr, true, true);
    captain::trigger_classic_foundation_goal_showcase_preview(rt, st, nullptr, true, true);
    rt.ecs().set_camera_override(1.25f, 0.0f, 0.0f, true);
    const auto vp = captain::ClassicPresentViewport{
        0, 60, 720, 460, 256, 240};
    CHECK(captain::render_classic_fx_clipped_to_pitch(
        rt, surf, vp,
        captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crisp_pixel),
        pitch_clip));
    // Verify top header, left gutter, right sidebar, and bottom toolbar remain exact border_sentinel.
    for (const auto& [px, py] : std::array<std::pair<int, int>, 6>{{
             {10, 80}, {24, 144}, {480, 100}, {610, 250}, {300, 500}, {950, 710}}}) {
        const std::uint8_t* p = surf.data() +
            static_cast<std::size_t>(py) * static_cast<std::size_t>(surf.stride) +
            static_cast<std::size_t>(px) * 4u;
        CHECK(p[0] == border_sentinel.b && p[1] == border_sentinel.g &&
              p[2] == border_sentinel.r && p[3] == border_sentinel.a);
    }

    // 2. WeatherBlend cross-fade & last_triggered_pitch_zone F3/Perf HUD telemetry.
    CHECK(rt.trigger_weather_effect(captain::StadiumWeatherKind::stadium_snow, 1.0f));
    rt.ecs().step_presentation(0.25f);
    CHECK(rt.ecs().weather_cross_fade().active);
    const float mid_blend = rt.ecs().weather_blend_pct();
    CHECK(mid_blend > 1.0f && mid_blend < 99.0f);

    const auto mid_sfx = captain::build_classic_debug_foundation_suffix(rt);
    CHECK(mid_sfx.find(L"WeatherBlend=") != std::wstring::npos);
    CHECK(mid_sfx.find(L"Zone=none") != std::wstring::npos);

    const auto ph_mid = captain::build_classic_perf_hud_view(
        rt, captain::ClassicLanguage::english, true, L"Rebirth", 100);
    CHECK(ph_mid.context_badge.find(L'%') != std::wstring::npos);

    (void)rt.boss_event_dispatcher().evaluate_pitch_zones(
        128u, 128u, 10u, rt.ecs(), captain::kBallEntityId, true, nullptr);
    const auto zone_sfx = captain::build_classic_debug_foundation_suffix(rt);
    CHECK(zone_sfx.find(L"Zone=center_circle_spark") != std::wstring::npos);

    rt.ecs().step_presentation(0.60f);
    const auto settled_sfx = captain::build_classic_debug_foundation_suffix(rt);
    CHECK(settled_sfx.find(L"WeatherBlend=100%") != std::wstring::npos);
    const auto ph_settled = captain::build_classic_perf_hud_view(
        rt, captain::ClassicLanguage::english, true, L"Rebirth", 100);
    CHECK(ph_settled.context_badge.find(L'%') == std::wstring::npos);

    // Classic Original stays strictly untouched.
    rt.set_original_rules_locked(true);
    CHECK(captain::build_classic_debug_foundation_suffix(rt).empty());
    rt.shutdown();
}

void test_sprint5_wave_a_kit_tactics_links_and_contrast() {
    ++g_groups;

    captain::MatchRuntimeState st{};
    const auto def_kits = captain::resolve_classic_active_team_kits(std::nullopt, st);
    CHECK(def_kits.home.team_id == 0u);
    CHECK(def_kits.away.team_id == 3u);
    CHECK(captain::classic_rgba_is_light(def_kits.home.jersey_primary));
    CHECK(!captain::classic_rgba_is_light(def_kits.home.jersey_secondary));

    std::optional<captain::ClassicSpritePackRenderer> sr;
    sr.emplace();
    captain::ClassicTeamKit custom = def_kits.home;
    custom.jersey_primary = captain::ClassicRgbaColor{240u, 130u, 40u, 255u};
    custom.jersey_secondary = captain::ClassicRgbaColor{24u, 36u, 52u, 255u};
    custom.keeper_jersey = captain::ClassicRgbaColor{224u, 67u, 62u, 255u};
    sr->set_custom_team_kit(0u, false, custom);
    const auto loaded_kits = captain::resolve_classic_active_team_kits(sr, st);
    CHECK(loaded_kits.home.jersey_primary.r == 240u && loaded_kits.home.jersey_primary.g == 130u);
    CHECK(loaded_kits.home.keeper_jersey.r == 224u);

    for (std::uint8_t form = 0u; form < 4u; ++form) {
        for (const bool rtl : {false, true}) {
            const auto dots = captain::classic_formation_diagram_dots(form, rtl);
            const auto links = captain::build_classic_tactics_formation_links(dots);
            CHECK(links.size() >= 8u);
            std::size_t spine_cnt = 0u;
            for (const auto& lk : links) {
                CHECK(lk.from_index < 11u && lk.to_index < 11u);
                if (lk.spine_link) ++spine_cnt;
            }
    CHECK(spine_cnt == 3u);
        }
    }
}

void test_sprint5_wave_b_p99_tension_perf_hud_and_modal_layer() {
    ++g_groups;

    captain::ClassicHostFoundationRuntime rt;
    captain::ClassicFoundationHostConfig cfg{};
    cfg.original_rules_locked = false;
    cfg.canvas_width = 960;
    cfg.canvas_height = 720;
    CHECK(rt.initialize(cfg));

    // 1. Sample count == 0 graceful fallback omits P99 and inactive Tension.
    const auto idle_ph = captain::build_classic_perf_hud_view(rt, captain::ClassicLanguage::english, true);
    CHECK(idle_ph.active && idle_ph.p99_frame_us == 0u);
    CHECK(idle_ph.metrics_line.find(L"P99") == std::wstring::npos);
    CHECK(!idle_ph.tension_active && idle_ph.tension_scalar == 1.0f);

    // 2. Populated profiler samples + clutch simulation state surface P99 + budget + Tension X.XXx.
    rt.begin_frame();
    rt.record_render_us(12000u);
    rt.end_frame(60.0);
    rt.begin_frame();
    rt.record_render_us(22000u);
    rt.end_frame(45.0);

    captain::MatchRuntimeState st{};
    st.session.score = captain::MatchScoreContext{1u, 1u, 0u};
    st.session.current.clock.remaining = 25u;
    st.session.current.field.ball_owner = 10u;
    st.session.current.field.roster[10].stamina = 120u;
    std::vector<captain::MatchEvent> evs{};
    rt.ecs().sync_from_simulation(st, evs, 0.016f, true);
    CHECK(rt.tension_scalar() > 1.01f);

    const auto en = captain::build_classic_perf_hud_view(rt, captain::ClassicLanguage::english, true);
    const auto ar = captain::build_classic_perf_hud_view(rt, captain::ClassicLanguage::arabic, true);
    const auto ja = captain::build_classic_perf_hud_view(rt, captain::ClassicLanguage::japanese, true);
    CHECK(en.p99_frame_us >= 22000u && en.within_60hz_budget_pct < 99.5);
    CHECK(en.tension_active && en.tension_scalar > 1.01f);
    CHECK(en.metrics_line.find(L"P99 ") != std::wstring::npos);
    CHECK(en.metrics_line.find(L"Tension ") != std::wstring::npos);
    CHECK(en.metrics_line.find(L'%') != std::wstring::npos);
    CHECK(ar.metrics_line.find(L"P99 ") != std::wstring::npos);
    CHECK(ar.metrics_line.find(L'\u200e') != std::wstring::npos);
    CHECK(ar.metrics_line.find(L"\u062A\u0648\u062A\u0631 ") != std::wstring::npos);
    CHECK(ja.metrics_line.find(L"\u7DCA\u5F35 ") != std::wstring::npos);

    const auto r640 = captain::compute_classic_perf_hud_rect(26, 144, 600, 360, false);
    CHECK(r640.w >= 248 && r640.right() < 626 - 186);

    // 3. Classic Original strictly locks out Tension escalation and indicator.
    rt.set_original_rules_locked(true);
    rt.ecs().sync_from_simulation(st, evs, 0.016f, false);
    const auto orig = captain::build_classic_perf_hud_view(rt, captain::ClassicLanguage::english, true);
    CHECK(!orig.tension_active && orig.tension_scalar == 1.0f);
    CHECK(orig.metrics_line.find(L"Tension") == std::wstring::npos);
    rt.shutdown();
}

void test_sprint5_wave_c_cutin_audio_pulse_and_tactics_stats_nudge() {
    ++g_groups;

    // 1. Tactics & Stats modals nudge Perf HUD above pitch identically to PK/Halftime/Result when !debug_overlay.
    CHECK(captain::should_nudge_classic_perf_hud_above_pitch(false, false, false, true, false, false, false));
    CHECK(captain::should_nudge_classic_perf_hud_above_pitch(false, false, false, false, true, false, false));
    CHECK(captain::should_nudge_classic_perf_hud_above_pitch(true, false, false, false, false, false, false));
    CHECK(!captain::should_nudge_classic_perf_hud_above_pitch(false, false, false, false, false, false, false));
    CHECK(!captain::should_nudge_classic_perf_hud_above_pitch(false, false, false, true, false, true, false));
    CHECK(!captain::should_nudge_classic_perf_hud_above_pitch(false, false, false, false, true, false, true));

    // 2. Cut-in audio pulse & goal audio pulse are strictly gated by !original_rules_locked && !render_check.
    captain::ClassicHostFoundationRuntime rt;
    captain::ClassicFoundationHostConfig cfg{};
    cfg.original_rules_locked = true;
    cfg.canvas_width = 960;
    cfg.canvas_height = 720;
    CHECK(rt.initialize(cfg));

    captain::MatchRuntimeState prev{};
    prev.session.phase = captain::FieldSessionPhase::ordinary_human_pass_target;
    prev.session.score = captain::MatchScoreContext{1u, 1u, 0u};
    prev.session.current.field.ball_owner = 10u;
    prev.session.current.field.ball_x = 160u;
    prev.session.current.field.ball_y = 116u;
    captain::MatchRuntimeState curr = prev;
    curr.last_sequence = 1u;
    curr.session.phase = captain::FieldSessionPhase::direct_keeper_result_pending;

    captain::ClassicDuelCutInPresenter presenter;
    std::vector<captain::MatchEvent> events{};
    // Original rules locked -> zero cut-in audio pulse, zero goal pulse.
    presenter.observe_step(events, prev, curr, nullptr, nullptr, &rt, false);
    CHECK(!rt.ecs().point_lights().find_index(captain::kAudioCutinPointLightEntityId).has_value());
    CHECK(rt.ecs().active_environment_lighting().flash_alpha == 0.0f);

    captain::MatchRuntimeState goal_curr = prev;
    goal_curr.session.phase = captain::FieldSessionPhase::goal_celebration_pending;
    goal_curr.session.score = captain::MatchScoreContext{2u, 1u, 0u};
    CHECK(!captain::maybe_trigger_classic_goal_audio_pulse(rt, prev, goal_curr, false));

    // Render-check active even in Rebirth -> strictly suppressed.
    rt.set_original_rules_locked(false);
    presenter.reset();
    presenter.observe_step(events, prev, curr, nullptr, nullptr, &rt, true);
    CHECK(!rt.ecs().point_lights().find_index(captain::kAudioCutinPointLightEntityId).has_value());
    CHECK(!captain::maybe_trigger_classic_goal_audio_pulse(rt, prev, goal_curr, true));

    // Rebirth live step (not render_check) -> start pulse + impact pulse + goal pulse all fire cleanly.
    presenter.reset();
    presenter.observe_step(events, prev, curr, nullptr, nullptr, &rt, false);
    CHECK(presenter.active());
    CHECK(rt.ecs().point_lights().find_index(captain::kAudioCutinPointLightEntityId).has_value());
    CHECK(rt.ecs().active_environment_lighting().flash_alpha > 0.0f);
    CHECK(rt.ecs().active_environment_lighting().chromatic_pulse > 0.0f);
    CHECK(rt.ecs().active_camera_impulse().trauma > 0.0f);

    // Clear ECS flash, step presenter across impact frame (frame 6 for keeper_duel), verify impact pulse re-fires.
    rt.ecs().step_presentation(0.5f);
    for (unsigned f = 0; f < 6u; ++f) {
        (void)presenter.tick(nullptr, nullptr, &rt, false);
    }
    CHECK(rt.ecs().point_lights().find_index(captain::kAudioCutinPointLightEntityId).has_value());
    CHECK(rt.ecs().active_environment_lighting().flash_alpha > 0.0f);
    CHECK(rt.ecs().active_camera_impulse().trauma > 0.0f);

    // Goal transition pulse works both via maybe_trigger_classic_goal_audio_pulse and idempotent repeat.
    CHECK(captain::maybe_trigger_classic_goal_audio_pulse(rt, prev, goal_curr, false));
    const auto gl_idx = rt.ecs().point_lights().find_index(captain::kAudioCutinPointLightEntityId);
    CHECK(gl_idx.has_value());
    CHECK(rt.ecs().point_lights().intensity[*gl_idx] >= 0.50f);
    CHECK(!captain::maybe_trigger_classic_goal_audio_pulse(rt, goal_curr, goal_curr, false));
    rt.shutdown();
}

void test_sprint5_wave_d_audio_mixer_decor_and_save_browser_header_stats() {
    ++g_groups;

    // 1. Audio settings mixer decor (4-Ch synth vs duck vs mute across EN/AR/JA).
    captain::ClassicAudioMixer mixer;
    mixer.set_bgm_volume(0.80f);
    mixer.set_sfx_volume(0.65f);
    mixer.set_muted(false);
    captain::ClassicHostAudioEngine host_audio;
    host_audio.synth().set_bgm_track(captain::ClassicChiptuneBgmTrack::boss_overdrive);
    host_audio.trigger_bgm_duck(30u, 2662, 6u);

    const auto en = captain::build_classic_audio_settings_mixer_decor(
        mixer, host_audio, captain::ClassicLanguage::english);
    const auto ar = captain::build_classic_audio_settings_mixer_decor(
        mixer, host_audio, captain::ClassicLanguage::arabic);
    const auto ja = captain::build_classic_audio_settings_mixer_decor(
        mixer, host_audio, captain::ClassicLanguage::japanese);

    CHECK(!en.muted && !en.pack_override && en.duck_active);
    CHECK(en.bgm_pct == 80u && en.sfx_pct == 65u && en.duck_level_pct == 65u);
    CHECK(en.engine_badge.find(L"4-Ch NES Synth") != std::wstring::npos);
    CHECK(en.engine_badge.find(L"Boss Overdrive") != std::wstring::npos);
    CHECK(en.duck_badge.find(L"Duck 65%") != std::wstring::npos);
    CHECK(ar.right_to_left && ar.engine_badge.find(L"\u0645\u0648\u0644\u0651\u062F \u0635\u0648\u062A \u0631\u0628\u0627\u0639\u064A") != std::wstring::npos);
    CHECK(ar.duck_badge.find(L"\u200e") != std::wstring::npos);
    CHECK(ja.engine_badge.find(L"4ch\u30B7\u30F3\u30BB") != std::wstring::npos);

    mixer.set_muted(true);
    const auto muted_d = captain::build_classic_audio_settings_mixer_decor(
        mixer, host_audio, captain::ClassicLanguage::english);
    CHECK(muted_d.muted);

    // 2. Save browser 8-slot header occupancy/error summary & stage progress pct.
    std::array<captain::ClassicSaveSlotSummary, 8> slots{};
    const auto empty_hdr = captain::build_classic_save_browser_header_stats(
        slots, captain::ClassicLanguage::english);
    CHECK(empty_hdr.occupied_count == 0u && empty_hdr.corrupted_count == 0u);
    CHECK(empty_hdr.summary_pill.find(L"0/8") != std::wstring::npos);

    slots[0].occupied = true;
    slots[0].has_match_file = true;
    slots[0].loadable = true;
    slots[0].match_stage = 0u;
    slots[1].occupied = true;
    slots[1].has_match_file = true;
    slots[1].loadable = true;
    slots[1].match_stage = 33u;
    slots[2].occupied = true;
    slots[2].has_match_file = true;
    slots[2].loadable = false; // corrupted

    const auto mixed_en = captain::build_classic_save_browser_header_stats(
        slots, captain::ClassicLanguage::english);
    const auto mixed_ar = captain::build_classic_save_browser_header_stats(
        slots, captain::ClassicLanguage::arabic);
    const auto mixed_ja = captain::build_classic_save_browser_header_stats(
        slots, captain::ClassicLanguage::japanese);
    CHECK(mixed_en.occupied_count == 3u && mixed_en.corrupted_count == 1u);
    CHECK(mixed_en.summary_pill.find(L"3/8") != std::wstring::npos);
    CHECK(mixed_en.summary_pill.find(L"1 Err") != std::wstring::npos);
    CHECK(mixed_ar.summary_pill.find(L"\u202A3/8\u202C") != std::wstring::npos);
    CHECK(mixed_ar.summary_pill.find(L"\u062A\u0627\u0644\u0641") != std::wstring::npos);
    CHECK(mixed_ja.summary_pill.find(L"\u7834\u640D") != std::wstring::npos);

    CHECK(captain::classic_save_slot_campaign_progress_pct(false, false, 10u) == 0u);
    CHECK(captain::classic_save_slot_campaign_progress_pct(true, true, 10u) == 0u);
    CHECK(captain::classic_save_slot_campaign_progress_pct(true, false, 0u) >= 2u);
    CHECK(captain::classic_save_slot_campaign_progress_pct(true, false, 33u) == 100u);
}

void test_sprint6_wave_a_f3_render_layer_mask_and_clutch_boss() {
    ++g_groups;

    captain::ClassicHostFoundationRuntime rt;
    captain::ClassicFoundationHostConfig cfg{};
    cfg.original_rules_locked = true;
    cfg.canvas_width = 960;
    cfg.canvas_height = 720;
    CHECK(rt.initialize(cfg));

    // Locked in Classic Original -> empty F3 debug suffix.
    CHECK(captain::build_classic_debug_foundation_suffix(rt).empty());

    // Rebirth -> F3 debug suffix reports RenderLayerMask L/P/S/W/G flags cleanly.
    rt.set_original_rules_locked(false);
    const std::wstring def_dbg = captain::build_classic_debug_foundation_suffix(rt);
    CHECK(def_dbg.find(L"WeatherBlend=") != std::wstring::npos);
    CHECK(def_dbg.find(L"Zone=") != std::wstring::npos);
    CHECK(def_dbg.find(L"Layers:L1 P1 S1 W1 G1") != std::wstring::npos);

    captain::RenderLayerMask mask{};
    mask.lights = true;
    mask.particles = false;
    mask.shockwaves = true;
    mask.weather = false;
    mask.custom_shader = true;
    rt.ecs().set_render_layers(mask, true);
    const std::wstring tog_dbg = captain::build_classic_debug_foundation_suffix(rt);
    CHECK(tog_dbg.find(L"Layers:L1 P0 S1 W0 G1") != std::wstring::npos);
    rt.shutdown();
}

void test_sprint6_wave_b_toast_separation_whistle_stats_and_result_badges() {
    ++g_groups;

    // 1. Carrier Halo vertical separation (+16px over legacy +66 -> +82 = 20px gap below BOSS MOMENT bottom +62).
    const int y_boss = captain::compute_classic_carrier_halo_ticker_y(144, 345, 22, false, true, 64);
    const int y_solo = captain::compute_classic_carrier_halo_ticker_y(144, 345, 22, false, false, 64);
    const int y_busy = captain::compute_classic_carrier_halo_ticker_y(144, 345, 22, true, true, 64);
    CHECK(y_boss == 144 + 82);
    CHECK(y_boss >= 144 + 62 + 16);
    CHECK(y_solo == 144 + 10);
    CHECK(y_busy > 144 + 200);

    // 2. Expanded Whistle Banner layout + Shots/Passes/Stamina strip across EN/AR(RTL)/JA.
    captain::MatchRuntimeState st{};
    for (std::size_t i = 0u; i < 11u; ++i) {
        st.session.current.field.roster[i].stamina = 760u;
        st.session.current.field.roster[11u + i].stamina = 620u;
    }
    for (const bool rtl : {false, true}) {
        const auto wl = captain::compute_classic_whistle_banner_layout(26, 144, 575, rtl);
        CHECK(wl.card.contains(wl.stamina_bar_rect));
        CHECK(wl.card.contains(wl.stats_strip_rect));
        CHECK(!wl.score_plaque.overlaps(wl.stamina_bar_rect));
        CHECK(!wl.detail_rect.overlaps(wl.stats_strip_rect));
        CHECK(!wl.stats_strip_rect.overlaps(wl.hint_rect));
    }
    const auto ws_en = captain::build_classic_whistle_stats_strip(st, 2u, 1u, 5u, 2u, 14u, 9u, captain::ClassicLanguage::english);
    const auto ws_ar = captain::build_classic_whistle_stats_strip(st, 2u, 1u, 5u, 2u, 14u, 9u, captain::ClassicLanguage::arabic);
    const auto ws_ja = captain::build_classic_whistle_stats_strip(st, 2u, 1u, 5u, 2u, 14u, 9u, captain::ClassicLanguage::japanese);
    CHECK(ws_en.home_avg_stamina == 760u && ws_en.away_avg_stamina == 620u);
    CHECK(ws_en.display_left_stamina_pct > 50u && ws_ar.display_left_stamina_pct < 50u);
    CHECK(ws_en.shots_pill.find(L"5 : 2") != std::wstring::npos);
    CHECK(ws_ar.shots_pill.find(L"\u202A2 : 5\u202C") != std::wstring::npos);
    CHECK(ws_ja.passes_pill.find(L"14 : 9") != std::wstring::npos);

    // 3. Result Outcome + Trophy + CTA badges across EN/AR/JA.
    const auto r_win = captain::build_classic_result_outcome_view(2u, 1u, false, false, 0u, 0u, captain::ClassicLanguage::english);
    const auto r_pk_ar = captain::build_classic_result_outcome_view(1u, 1u, false, true, 5u, 4u, captain::ClassicLanguage::arabic);
    const auto r_trophy = captain::build_classic_result_outcome_view(3u, 0u, true, false, 0u, 0u, captain::ClassicLanguage::japanese);
    CHECK(r_win.home_win && !r_win.away_win && r_win.display_left_score_pct > 50u);
    CHECK(r_win.outcome_badge == L"HOME VICTORY" && r_win.cta_badge == L"ADVANCE STAGE");
    CHECK(r_pk_ar.home_win && r_pk_ar.right_to_left && r_pk_ar.display_left_score_pct == 50u);
    CHECK(r_pk_ar.outcome_badge.find(L"\u0627\u0644\u062A\u0631\u062C\u064A\u062D") != std::wstring::npos);
    CHECK(r_trophy.campaign_complete && r_trophy.outcome_badge == L"\u5927\u4F1A\u512A\u52DD");
}

void test_sprint6_wave_c_stage_select_and_rival_intro_swatches() {
    ++g_groups;

    // 1. Campaign 1..34 Stage Select across tiers 0..4 and unlock/cleared states.
    const std::optional<captain::ClassicSpritePackRenderer> no_spr{};
    const auto s0_ar = captain::build_classic_campaign_stage_select_view(
        0u, 7u, 5u, no_spr, captain::ClassicLanguage::arabic);
    CHECK(s0_ar.tier_index == 0u && s0_ar.completed && s0_ar.unlocked && s0_ar.right_to_left);
    CHECK(s0_ar.status_badge.find(L"\u2713") != std::wstring::npos);
    CHECK(s0_ar.tier_badge == L"\u0643\u0623\u0633 \u0631\u064A\u0648");

    const auto s14_en = captain::build_classic_campaign_stage_select_view(
        14u, 15u, 12u, no_spr, captain::ClassicLanguage::english);
    CHECK(s14_en.tier_index == 2u && !s14_en.completed && s14_en.unlocked);
    CHECK(s14_en.tier_badge == L"Europe" && s14_en.status_badge == L"OPEN");

    const auto s30_ja = captain::build_classic_campaign_stage_select_view(
        30u, 15u, 12u, no_spr, captain::ClassicLanguage::japanese);
    CHECK(s30_ja.tier_index == 4u && !s30_ja.completed && !s30_ja.unlocked);
    CHECK(s30_ja.status_badge == L"\u30ED\u30C3\u30AF");
    CHECK(s30_ja.progress_pct >= 90u);

    // 2. Pre-Match Rival Intro swatches + signature special move + tactical hint across EN/AR/JA.
    const auto ri_en = captain::build_classic_rival_intro_decor_view(7u, no_spr, captain::ClassicLanguage::english);
    const auto ri_ar = captain::build_classic_rival_intro_decor_view(15u, no_spr, captain::ClassicLanguage::arabic);
    const auto ri_ja = captain::build_classic_rival_intro_decor_view(28u, no_spr, captain::ClassicLanguage::japanese);
    CHECK(!ri_en.special_move_badge.empty() && !ri_en.tactical_hint.empty());
    CHECK(ri_en.special_move_badge.find(L"Rival Ace Move:") != std::wstring::npos);
    CHECK(ri_ar.right_to_left && ri_ar.special_move_badge.find(L"\u062D\u0631\u0643\u0629 \u0646\u062C\u0645") != std::wstring::npos);
    CHECK(ri_ja.special_move_badge.find(L"\u6CE8\u76EE\u5FC5\u6BBA\u6280:") != std::wstring::npos);
    CHECK(ri_ja.tactical_hint.find(L"\u5FC5\u6BBA") != std::wstring::npos);
}

void test_sprint6_wave_d_replay_scrubber_password_and_mod_pill() {
    ++g_groups;
    // 1. Compact mod pill trimming avoids mid-word "..." truncation cleanly in AR/EN/JA.
    const std::wstring ar_full = L"\u062D\u0632\u0645\u0629 \u0627\u0633\u062A\u0639\u0631\u0627\u0636 \u0644\u062D\u0638\u0627\u062A \u0627\u0644\u0632\u0639\u0645\u0627\u0621 \u0644\u0631\u064A\u0628\u064A\u0631\u062B";
    const auto ar_compact = captain::compact_classic_mod_pill_label(ar_full);
    CHECK(ar_compact == L"\u062D\u0632\u0645\u0629 \u0627\u0633\u062A\u0639\u0631\u0627\u0636");
    CHECK(ar_compact.size() <= 12u && ar_compact.find(L"...") == std::wstring::npos);

    const auto en_compact = captain::compact_classic_mod_pill_label(L"Rebirth Boss-Moment Showcase Kit");
    CHECK(en_compact == L"Rebirth Boss" && en_compact.size() <= 12u && en_compact.find(L"...") == std::wstring::npos);

    const auto ja_compact = captain::compact_classic_mod_pill_label(
        L"\u30EA\u30D0\u30FC\u30B9\u30FB\u30DC\u30B9\u6F14\u51FA\u30B7\u30E7\u30FC\u30B1\u30FC\u30B9\u30AD\u30C3\u30C8");
    CHECK(ja_compact == L"\u30EA\u30D0\u30FC\u30B9" && ja_compact.size() <= 12u);
    CHECK(captain::compact_classic_mod_pill_label(L"Cedar Kit") == L"Cedar Kit");

    // 2. Replay Theater transport pills, step counter, and F11 FX pin badge across EN/AR(RTL)/JA + Original suppression.
    captain::ClassicHostFoundationRuntime fnd{};
    captain::ClassicFoundationHostConfig cfg{};
    cfg.renderer_mode = captain::ClassicFoundationRendererMode::sw;
    cfg.canvas_width = 960;
    cfg.canvas_height = 720;
    cfg.original_rules_locked = false;
    CHECK(fnd.initialize(cfg));
    CHECK(fnd.trigger_weather_effect(captain::StadiumWeatherKind::stadium_rain, 0.8f));
    captain::MatchRuntimeState st{};
    st.session.current.clock.remaining = 100u;
    captain::MatchStepResult sr{};
    sr.events.push_back(captain::MatchEvent{{captain::ControlPresentationKind::script, 50u}});
    fnd.consume_match_step(st, sr, nullptr, true, 0.016f, true);
    CHECK(fnd.trigger_boss_moment_archetype(captain::agy::BossMomentArchetype::overdrive_aura));

    const auto rd_en = captain::build_classic_replay_theater_hud_decor_view(
        1u, 5u, 25u, true, fnd, false, captain::ClassicLanguage::english);
    CHECK(rd_en.current_step == 2u && rd_en.total_steps == 5u && rd_en.fx_pin_count >= 2u);
    CHECK(rd_en.step_counter_badge.find(L"Step 2/5") != std::wstring::npos);
    CHECK(rd_en.fx_pin_badge.find(L"F11") != std::wstring::npos);
    CHECK(rd_en.transport_pills[0].highlighted && rd_en.transport_pills[0].action_label == L"Pause");

    const auto rd_ar = captain::build_classic_replay_theater_hud_decor_view(
        1u, 5u, 25u, false, fnd, false, captain::ClassicLanguage::arabic);
    CHECK(rd_ar.right_to_left && rd_ar.transport_pills[3].highlighted);
    CHECK(rd_ar.transport_pills[3].action_label == L"\u062A\u0634\u063A\u064A\u0644");
    CHECK(rd_ar.fx_pin_badge.find(L"\u0645\u0624\u062B\u0631\u0627\u062A") != std::wstring::npos);

    const auto rd_ja = captain::build_classic_replay_theater_hud_decor_view(
        2u, 5u, 50u, true, fnd, false, captain::ClassicLanguage::japanese);
    CHECK(rd_ja.step_counter_badge.find(L"\u30B9\u30C6\u30C3\u30D7") != std::wstring::npos);

    const auto rd_orig = captain::build_classic_replay_theater_hud_decor_view(
        0u, 5u, 0u, false, fnd, true, captain::ClassicLanguage::english);
    CHECK(rd_orig.fx_pin_count == 0u && rd_orig.fx_pin_badge.empty());
    fnd.shutdown();

    // 3. Password CMJPWD01 modal decor: group headers + stage target badge across states.
    const auto pw_valid = captain::build_classic_password_modal_decor_view(
        captain::ClassicPasswordModalTone::valid, 18u, true, std::uint8_t{15u}, captain::ClassicLanguage::english);
    CHECK(pw_valid.group_labels[0] == L"01-06" && pw_valid.group_labels[2] == L"13-18");
    CHECK(pw_valid.stage_preview_badge == L"Valid Stage 16/34");

    const auto pw_ar = captain::build_classic_password_modal_decor_view(
        captain::ClassicPasswordModalTone::valid, 18u, true, std::uint8_t{15u}, captain::ClassicLanguage::arabic);
    CHECK(pw_ar.right_to_left && pw_ar.stage_preview_badge.find(L"\u0627\u0644\u0645\u0631\u062D\u0644\u0629") != std::wstring::npos);

    const auto pw_bad = captain::build_classic_password_modal_decor_view(
        captain::ClassicPasswordModalTone::invalid, 18u, true, std::nullopt, captain::ClassicLanguage::english);
    CHECK(pw_bad.stage_preview_badge.find(L"0-63") != std::wstring::npos);

    const auto pw_need = captain::build_classic_password_modal_decor_view(
        captain::ClassicPasswordModalTone::neutral, 18u, false, std::nullopt, captain::ClassicLanguage::japanese);
    CHECK(pw_need.stage_preview_badge.find(L"CMJPWD01") != std::wstring::npos);
}

void test_sprint7_wave_a_mod_browser_audio_and_shader_cycle() {
    ++g_groups;
    std::filesystem::path kit_dir = std::filesystem::path("examples/rebirth_showcase_kit");
    if (!std::filesystem::exists(kit_dir / "manifest.json")) {
        kit_dir = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() /
            "examples" / "rebirth_showcase_kit";
    }
    CHECK(std::filesystem::exists(kit_dir / "shaders" / "retro_scanlines_vignette.glsl"));
    CHECK(std::filesystem::exists(kit_dir / "shaders" / "stadium_golden_hour.glsl"));

    // 1. Mod card inspection discovers 3 validated shaders cleanly across EN/AR/JA.
    const auto ins_en = captain::build_classic_mod_pack_card_inspect_decor(kit_dir, captain::ClassicLanguage::english);
    const auto ins_ar = captain::build_classic_mod_pack_card_inspect_decor(kit_dir, captain::ClassicLanguage::arabic);
    const auto ins_ja = captain::build_classic_mod_pack_card_inspect_decor(kit_dir, captain::ClassicLanguage::japanese);
    CHECK(ins_en.validated_shader_count == 3u && !ins_en.has_audio_pack && ins_en.shader_count_badge == L"3 Shaders");
    CHECK(ins_ar.shader_count_badge.find(L"3") != std::wstring::npos &&
          ins_ar.shader_count_badge.find(L"\u0645\u0638\u0644\u0651\u0644") != std::wstring::npos);
    CHECK(ins_ja.shader_count_badge == L"3\u30B7\u30A7\u30FC\u30C0\u30FC");

    // 2. Audio source & GLSL summary strip + cyclic night_stadium_bloom -> retro_scanlines_vignette -> stadium_golden_hour swap.
    captain::ClassicAudioMixer mixer{};
    captain::ClassicHostFoundationRuntime rt{};
    captain::ClassicFoundationHostConfig cfg{};
    cfg.renderer_mode = captain::ClassicFoundationRendererMode::auto_select;
    cfg.canvas_width = 960;
    cfg.canvas_height = 720;
    cfg.original_rules_locked = false;
    cfg.supervisory_port = std::uint16_t{0u};
    CHECK(rt.initialize(cfg));
    std::string err;
    CHECK(captain::attach_classic_mod_pack_with_showcase_glsl(rt, kit_dir, err));

    const auto sum0_ar = captain::build_classic_mod_browser_audio_summary_view(
        mixer, rt, captain::ClassicLanguage::arabic);
    CHECK(!sum0_ar.has_wav_pack && sum0_ar.custom_shader_active);
    CHECK(sum0_ar.audio_source_badge.find(L"NES") != std::wstring::npos);
    CHECK(sum0_ar.active_shader_badge.find(L"night_stadium_bloom") != std::wstring::npos);

    if (rt.active_backend_kind() == captain::RenderBackendKind::opengl_33_core) {
        const auto cyc1 = captain::cycle_classic_mod_custom_shader(rt, kit_dir, captain::ClassicLanguage::english);
        CHECK(cyc1.switched && cyc1.shader_name == "retro_scanlines_vignette");
        CHECK(cyc1.toast_label == L"Shader: retro_scanlines_vignette");
        const auto sum1_en = captain::build_classic_mod_browser_audio_summary_view(
            mixer, rt, captain::ClassicLanguage::english);
        CHECK(sum1_en.active_shader_badge == L"GLSL: retro_scanlines_vignette");

        const auto cyc2 = captain::cycle_classic_mod_custom_shader(rt, kit_dir, captain::ClassicLanguage::english);
        CHECK(cyc2.switched && cyc2.shader_name == "stadium_golden_hour");
        const auto cyc3 = captain::cycle_classic_mod_custom_shader(rt, kit_dir, captain::ClassicLanguage::english);
        CHECK(cyc3.switched && cyc3.shader_name == "night_stadium_bloom");
    }

    // 3. Original lockout strictly suppresses custom mod shader cycling & marks summary locked.
    rt.set_original_rules_locked(true);
    const auto cyc_orig = captain::cycle_classic_mod_custom_shader(rt, kit_dir, captain::ClassicLanguage::english);
    CHECK(!cyc_orig.switched && cyc_orig.suppressed_original);
    const auto sum_orig = captain::build_classic_mod_browser_audio_summary_view(
        mixer, rt, captain::ClassicLanguage::japanese);
    CHECK(sum_orig.original_locked && !sum_orig.custom_shader_active);
    rt.shutdown();
}

void test_sprint7_wave_b_structured_f1_controls_card() {
    ++g_groups;
    const auto en_reb = captain::build_classic_f1_controls_card_decor_view(
        false, false, captain::ClassicLanguage::english);
    CHECK(!en_reb.right_to_left && !en_reb.original_locked);
    CHECK(en_reb.field_section_title == L"Field & Menu");
    CHECK(en_reb.match_hud_section.title == L"Match HUD");
    CHECK(en_reb.match_hud_section.entries[0].keycap == L"T" &&
          en_reb.match_hud_section.entries[4].keycap == L"M");
    CHECK(en_reb.rebirth_debug_section.entries[2].keycap == L"Shift+F6" &&
          en_reb.rebirth_debug_section.entries[2].highlighted);
    CHECK(en_reb.rebirth_debug_section.entries[3].keycap == L"Shift+F10");

    const auto ar_listen = captain::build_classic_f1_controls_card_decor_view(
        false, true, captain::ClassicLanguage::arabic);
    CHECK(ar_listen.right_to_left);
    CHECK(ar_listen.rebind_badge.find(L"\u0645\u0641\u062A\u0627\u062D") != std::wstring::npos);
    CHECK(ar_listen.rebirth_debug_section.entries[2].keycap == L"\u202AShift+F6\u202C");

    const auto ja_orig = captain::build_classic_f1_controls_card_decor_view(
        true, false, captain::ClassicLanguage::japanese);
    CHECK(ja_orig.original_locked && !ja_orig.rebirth_debug_section.entries[2].highlighted);
    CHECK(ja_orig.rebirth_debug_section.title.find(L"\u539F\u4F5C") != std::wstring::npos);
}

void test_sprint7_wave_c_cutin_banner_and_keeper_dive_telemetry() {
    ++g_groups;

    // 1. CLI preview option helper handles special_shot cleanly while preserving regular tokens.
    {
        captain::ClassicDuelCutInBeatKind kind = captain::ClassicDuelCutInBeatKind::none;
        bool force_spec = false;
        CHECK(captain::parse_classic_duel_cutin_beat_option("special_shot", kind, force_spec));
        CHECK(kind == captain::ClassicDuelCutInBeatKind::shot_windup && force_spec);

        CHECK(captain::parse_classic_duel_cutin_beat_option("keeper_duel", kind, force_spec));
        CHECK(kind == captain::ClassicDuelCutInBeatKind::keeper_duel && !force_spec);
    }

    // 2. Layout rects for telemetry_ribbon / outcome_pill / stamina_strip never overlap portraits, power_line, or progress_bar.
    for (bool rtl : {false, true}) {
        for (const auto& dim : std::array<std::pair<int, int>, 3>{{{960, 540}, {575, 345}, {400, 220}}}) {
            const auto lay = captain::compute_classic_duel_cutin_layout(
                16, 24, dim.first, dim.second, rtl, true, true);
            CHECK(lay.telemetry_ribbon.valid() && lay.outcome_pill.valid() && lay.stamina_strip.valid());
            CHECK(lay.telemetry_ribbon.y >= lay.power_line.bottom());
            CHECK(lay.telemetry_ribbon.bottom() <= lay.progress_bar.y);
            CHECK(lay.telemetry_ribbon.x >= lay.left_portrait.right());
            CHECK(lay.telemetry_ribbon.right() <= lay.right_portrait.x);
            if (rtl) {
                CHECK(lay.stamina_strip.right() <= lay.outcome_pill.x);
            } else {
                CHECK(lay.outcome_pill.right() <= lay.stamina_strip.x);
            }
        }
    }

    // 3. Special Shot wind-up banner (JA/EN/AR) & Keeper Dive Catch/Punch/Parry telemetry checks.
    auto make_state = [](std::uint16_t atk_stam, std::uint16_t gk_stam, std::uint16_t atk_pwr, std::uint16_t def_pwr) {
        captain::MatchRuntimeState st{};
        st.session.phase = captain::FieldSessionPhase::control_ready;
        st.session.current.field.ball_owner = 10u;
        st.session.current.field.side = 0u;
        st.session.current.field.roster[10].level = 8u;
        st.session.current.field.roster[10].stamina = atk_stam;
        st.session.current.field.roster[11].level = 6u;
        st.session.current.field.roster[11].stamina = gk_stam;
        st.session.action = captain::ActionContext{};
        st.session.action->power = atk_pwr;
        st.session.area_contact = captain::AreaContactContext{};
        st.session.area_contact->defender_power = def_pwr;
        return st;
    };

    {
        captain::ClassicDuelCutInPresenter presenter;
        const auto st = make_state(720u, 360u, 320u, 180u);
        presenter.set_preview_beat(captain::ClassicDuelCutInBeatKind::shot_windup, st, true);
        const auto view_ja = presenter.build_view(captain::ClassicLanguage::japanese);
        CHECK(view_ja.is_special_move && !view_ja.special_move_badge.empty());
        const auto rib_ja = captain::build_classic_duel_cutin_telemetry_ribbon_view(
            view_ja, captain::ClassicLanguage::japanese);
        CHECK(rib_ja.visible && rib_ja.outcome_kind == captain::ClassicDuelCutInOutcomeKind::special_charge);
        CHECK(!rib_ja.keeper_goalpost_frame && !rib_ja.special_pill_label.empty());
        CHECK(rib_ja.outcome_badge.find(L"\u5FC5\u6BBA") != std::wstring::npos);
        CHECK(rib_ja.attacker_stamina_pct + rib_ja.defender_stamina_pct == 100u);
        CHECK(rib_ja.attacker_stamina_pct > rib_ja.defender_stamina_pct);
        CHECK(rib_ja.stamina_comparison_label.find(L"\u653B") != std::wstring::npos);
    }

    // Keeper Dive outcomes: Catch (<50), Punch (50..67), Parry (>=68), plus RTL keeper_on_left!
    {
        captain::ClassicDuelCutInPresenter presenter;
        const auto st_catch = make_state(400u, 600u, 140u, 260u);
        presenter.set_preview_beat(captain::ClassicDuelCutInBeatKind::keeper_duel, st_catch, false);
        const auto v_ar = presenter.build_view(captain::ClassicLanguage::arabic);
        const auto r_ar = captain::build_classic_duel_cutin_telemetry_ribbon_view(v_ar, captain::ClassicLanguage::arabic);
        CHECK(r_ar.visible && r_ar.keeper_goalpost_frame && r_ar.keeper_on_left);
        CHECK(r_ar.outcome_kind == captain::ClassicDuelCutInOutcomeKind::keeper_catch);
        CHECK(r_ar.outcome_badge.find(L"\u0625\u0645\u0633\u0627\u0643") != std::wstring::npos);
        CHECK(r_ar.stamina_comparison_label.find(L"\u0627\u0644\u062D\u0627\u0631\u0633") != std::wstring::npos);

        const auto st_punch = make_state(520u, 480u, 220u, 180u);
        presenter.set_preview_beat(captain::ClassicDuelCutInBeatKind::keeper_duel, st_punch, false);
        const auto v_en = presenter.build_view(captain::ClassicLanguage::english);
        const auto r_en = captain::build_classic_duel_cutin_telemetry_ribbon_view(v_en, captain::ClassicLanguage::english);
        CHECK(r_en.visible && r_en.keeper_goalpost_frame && !r_en.keeper_on_left);
        CHECK(r_en.outcome_kind == captain::ClassicDuelCutInOutcomeKind::keeper_punch);
        CHECK(r_en.outcome_badge.find(L"PUNCH") != std::wstring::npos);

        const auto st_parry = make_state(760u, 320u, 420u, 120u);
        presenter.set_preview_beat(captain::ClassicDuelCutInBeatKind::keeper_duel, st_parry, false);
        const auto v_parry = presenter.build_view(captain::ClassicLanguage::english);
        const auto r_parry = captain::build_classic_duel_cutin_telemetry_ribbon_view(
            v_parry, captain::ClassicLanguage::english);
        CHECK(r_parry.outcome_kind == captain::ClassicDuelCutInOutcomeKind::keeper_parry);
        CHECK(r_parry.outcome_badge.find(L"PARRY") != std::wstring::npos);

        // Goal celebration keeps net_ripple exclusive from keeper_goalpost_frame.
        presenter.set_preview_beat(captain::ClassicDuelCutInBeatKind::goal_celebration, st_parry, false);
        const auto v_goal = presenter.build_view(captain::ClassicLanguage::english);
        const auto r_goal = captain::build_classic_duel_cutin_telemetry_ribbon_view(
            v_goal, captain::ClassicLanguage::english);
        CHECK(r_goal.outcome_kind == captain::ClassicDuelCutInOutcomeKind::goal && !r_goal.keeper_goalpost_frame);
    }
}

void test_sprint7_wave_d_pk_shootout_card_and_keeper_headline_dedup() {
    ++g_groups;

    // 1. Keeper duel headline avoids doubling "keeper Goalkeeper" / "الحارس حارس المرمى" / "キーパー ゴールキーパー".
    {
        captain::MatchRuntimeState st{};
        st.session.phase = captain::FieldSessionPhase::control_ready;
        st.session.current.field.ball_owner = 10u;
        st.session.current.field.side = 0u;
        captain::ClassicDuelCutInPresenter presenter;
        presenter.set_preview_beat(captain::ClassicDuelCutInBeatKind::keeper_duel, st, false);

        const auto v_ar = presenter.build_view(captain::ClassicLanguage::arabic);
        CHECK(v_ar.headline.find(L"\u0627\u0644\u062D\u0627\u0631\u0633 \u062D\u0627\u0631\u0633") == std::wstring::npos);
        CHECK(v_ar.headline.find(L"\u0641\u064A \u0645\u0648\u0627\u062C\u0647\u0629") != std::wstring::npos);

        const auto v_en = presenter.build_view(captain::ClassicLanguage::english);
        CHECK(v_en.headline.find(L"keeper Goalkeeper") == std::wstring::npos);

        const auto v_ja = presenter.build_view(captain::ClassicLanguage::japanese);
        CHECK(v_ja.headline.find(L"\u30AD\u30FC\u30D1\u30FC \u30B4\u30FC\u30EB\u30AD\u30FC\u30D1\u30FC") == std::wstring::npos);
    }

    // 2. PK Shootout UI decor helper covers PK5 vs PKSD, RTL pip index mirroring, stances & aim zone hint.
    {
        const auto en_pk5 = captain::build_classic_pk_shootout_decor_view(
            true, false, 4u, 2u, true, captain::ClassicLanguage::english);
        CHECK(en_pk5.active && !en_pk5.right_to_left && !en_pk5.sudden_death);
        CHECK(en_pk5.mode_chip == L"PK5" && en_pk5.active_round_pip_index == 3u);
        CHECK(en_pk5.aim_zone_summary.find(L"RIGHT CORNER") != std::wstring::npos);
        CHECK(en_pk5.shooter_stance_badge.find(L"READY") != std::wstring::npos);
        CHECK(en_pk5.keeper_stance_badge.find(L"DIVE") != std::wstring::npos);

        const auto ar_pk5 = captain::build_classic_pk_shootout_decor_view(
            true, false, 4u, 0u, true, captain::ClassicLanguage::arabic);
        CHECK(ar_pk5.active && ar_pk5.right_to_left && ar_pk5.active_round_pip_index == 1u);
        CHECK(ar_pk5.mode_chip == L"\u202APK5\u202C");
        CHECK(ar_pk5.aim_zone_summary.find(L"\u0627\u0644\u0632\u0627\u0648\u064A\u0629 \u0627\u0644\u064A\u0633\u0631\u0649") != std::wstring::npos);
        CHECK(ar_pk5.aim_footer_hint.find(L"\u062A\u062D\u062F\u064A\u062F \u0627\u0644\u0632\u0627\u0648\u064A\u0629") != std::wstring::npos);

        const auto ja_pksd = captain::build_classic_pk_shootout_decor_view(
            true, true, 6u, 1u, false, captain::ClassicLanguage::japanese);
        CHECK(ja_pksd.active && ja_pksd.sudden_death && ja_pksd.mode_chip == L"PKSD");
        CHECK(ja_pksd.active_round_pip_index == 4u);
        CHECK(ja_pksd.aim_zone_summary.find(L"\u4E2D\u592E\u30B3\u30FC\u30B9") != std::wstring::npos);
        CHECK(ja_pksd.aim_footer_hint.find(L"\u30B3\u30FC\u30B9\u9078\u629E") != std::wstring::npos);
    }
}

void test_sprint8_wave_a_action_menu_and_special_picker_sidebar() {
    ++g_groups;

    captain::MatchContent content{};
    // 1. Inactive during open-field play without previews.
    {
        captain::MatchRuntimeState idle{};
        idle.session.phase = captain::FieldSessionPhase::control_ready;
        const auto v = captain::build_classic_action_sidebar_card_view(
            idle, content, captain::ClassicLanguage::english);
        CHECK(!v.active);
    }

    // 2. Field Action Menu in Arabic RTL with attacking zone context & 5 pills (including Special).
    {
        captain::MatchRuntimeState st{};
        st.session.phase = captain::FieldSessionPhase::human_action_menu;
        st.session.current.field.ball_owner = 10u;
        st.session.current.field.ball_x = 190u;
        st.session.current.field.roster[10].stamina = 720u;
        st.session.action = captain::ActionContext{};
        st.session.action->action = 6u;

        const auto ar = captain::build_classic_action_sidebar_card_view(
            st, content, captain::ClassicLanguage::arabic);
        CHECK(ar.active && ar.right_to_left && ar.mode == captain::ClassicActionSidebarMode::field_action);
        CHECK(ar.pills.size() == 5u);
        CHECK(ar.pills.back().is_special && ar.pills.back().selected && ar.pills.back().affordable);
        CHECK(ar.pitch_context_pill.find(L"\u0645\u0646\u0637\u0642\u0629 \u0627\u0644\u0647\u062C\u0648\u0645") != std::wstring::npos);
        CHECK(ar.carrier_guts_badge.find(L"\u0627\u0644\u0644\u064A\u0627\u0642\u0629") != std::wstring::npos);
        CHECK(ar.pills.back().cost_tag.find(L"\u0644\u064A\u0627\u0642\u0629") != std::wstring::npos);
    }

    // 3. Special Move Selection Picker in Japanese with Special Move cost tags & denied low-guts handling.
    {
        captain::MatchRuntimeState st{};
        st.session.phase = captain::FieldSessionPhase::control_ready;
        st.session.current.field.ball_owner = 9u;
        st.session.current.field.ball_x = 120u;
        st.session.current.field.roster[9].stamina = 500u;

        const auto ja_prev = captain::build_classic_action_sidebar_card_view(
            st, content, captain::ClassicLanguage::japanese, false, true);
        CHECK(ja_prev.active && !ja_prev.right_to_left &&
              ja_prev.mode == captain::ClassicActionSidebarMode::special_move_picker);
        CHECK(ja_prev.pills.size() == 5u && ja_prev.pills[1].selected && ja_prev.pills[1].is_special);
        CHECK(ja_prev.pitch_context_pill.find(L"\u4E2D\u76E4\u30A8\u30EA\u30A2") != std::wstring::npos);
        CHECK(ja_prev.pills[1].cost_tag.find(L"\u30AC\u30C3\u30C4") != std::wstring::npos);

        // Live special move menu denied state marks selected move unaffordable.
        st.session.special_move_context.emplace();
        st.session.special_move_context->menu.emplace();
        st.session.special_move_context->menu->actor_slot = 9u;
        st.session.special_move_context->menu->stage = captain::SpecialMoveMenuStage::denied;
        st.session.special_move_context->menu->chooser.cursor = 1u;
        st.session.special_move_context->menu->chooser.special_options = {1u, 2u};
        const auto en_denied = captain::build_classic_action_sidebar_card_view(
            st, content, captain::ClassicLanguage::english);
        CHECK(en_denied.active && en_denied.pills.size() == 3u);
        CHECK(en_denied.pills[1].selected && !en_denied.pills[1].affordable);
    }
}

void test_sprint8_wave_b_set_piece_and_boundary_restart_hud() {
    ++g_groups;

    // 1. CLI preview option parsing.
    CHECK(captain::parse_classic_set_piece_preview_option("corner") == captain::ClassicSetPieceSelectorKind::corner_kick);
    CHECK(captain::parse_classic_set_piece_preview_option("throw_in") == captain::ClassicSetPieceSelectorKind::throw_in);
    CHECK(captain::parse_classic_set_piece_preview_option("goal_kick") == captain::ClassicSetPieceSelectorKind::goal_kick);
    CHECK(captain::parse_classic_set_piece_preview_option("kickoff") == captain::ClassicSetPieceSelectorKind::kickoff);
    CHECK(!captain::parse_classic_set_piece_preview_option("invalid_token").has_value());

    // 2. Inactive in open-field control_ready without preview.
    {
        captain::MatchRuntimeState idle{};
        idle.session.phase = captain::FieldSessionPhase::control_ready;
        const auto v = captain::build_classic_set_piece_selector_view(idle, captain::ClassicLanguage::english);
        CHECK(!v.active);
    }

    // 3. Corner restart in Arabic RTL + BoundaryRestart cursor target + Kickoff in Japanese.
    {
        captain::MatchRuntimeState st{};
        st.session.phase = captain::FieldSessionPhase::restart_target_poll;
        st.session.current.field.ball_owner = 10u;
        st.session.boundary_restart = captain::BoundaryRestartContext{};
        st.session.boundary_restart->caller = captain::BoundaryRestartCaller::corner;
        st.session.boundary_restart->cursor624 = std::uint8_t{120u};

        const auto ar = captain::build_classic_set_piece_selector_view(st, captain::ClassicLanguage::arabic);
        CHECK(ar.active && ar.right_to_left && ar.kind == captain::ClassicSetPieceSelectorKind::corner_kick);
        CHECK(ar.type_badge.find(L"\u0631\u0643\u0646\u064A\u0629") != std::wstring::npos);
        CHECK(ar.taker_pill.find(L"\u0631\u0642\u0645") != std::wstring::npos);
        CHECK(ar.strategy_pill.find(L"\u0627\u0644\u0623\u0633\u0647\u0645") != std::wstring::npos);
        CHECK(ar.to_x == 132u && ar.to_y == 84u);
    }

    {
        captain::MatchRuntimeState ko{};
        ko.session.phase = captain::FieldSessionPhase::goal_kickoff_pending;
        ko.session.current.field.ball_owner = 9u;
        const auto ja = captain::build_classic_set_piece_selector_view(ko, captain::ClassicLanguage::japanese);
        CHECK(ja.active && !ja.right_to_left && ja.kind == captain::ClassicSetPieceSelectorKind::kickoff);
        CHECK(ja.type_badge == L"\u30AD\u30C3\u30AF\u30AA\u30D5");
        CHECK(ja.strategy_pill.find(L"\u5341\u5B57\u30AD\u30FC") != std::wstring::npos);
    }

    {
        captain::MatchRuntimeState idle{};
        idle.session.phase = captain::FieldSessionPhase::control_ready;
        const auto th_en = captain::build_classic_set_piece_selector_view(
            idle, captain::ClassicLanguage::english, captain::ClassicSetPieceSelectorKind::throw_in);
        CHECK(th_en.active && th_en.kind == captain::ClassicSetPieceSelectorKind::throw_in);
        CHECK(th_en.type_badge == L"THROW-IN");
        CHECK(th_en.strategy_pill.find(L"Z Restart") != std::wstring::npos);
    }
}

void test_sprint8_wave_c_pause_menu_overlay_and_summary_pills() {
    captain::MatchRuntimeState st{};
    st.session.score.emplace();
    st.session.score->left_goals = 2u;
    st.session.score->right_goals = 1u;
    st.session.current.clock.remaining = 120u;
    st.session.lifecycle.emplace();
    st.session.lifecycle->period27 = std::uint8_t{1};

    captain::ClassicPauseMenuBuildInput idle{};
    idle.active = false;
    CHECK(!captain::build_classic_pause_menu_overlay_view(st, idle, captain::ClassicLanguage::english).active);

    captain::ClassicPauseMenuBuildInput in{};
    in.active = true;
    in.flow_stage = captain::ClassicMatchFlowStage::playing;
    in.flow_period = captain::ClassicMatchPeriod::second_half;
    in.stage_badge = L"Stage 4: Toho";
    in.difficulty_label = L"Story";
    in.shader_label = L"CRT";
    in.sound_label = L"Muted";
    in.audio_muted = true;
    in.selected_index = 9u;  // Clamped to 5.

    const auto en = captain::build_classic_pause_menu_overlay_view(st, in, captain::ClassicLanguage::english);
    CHECK(en.active && !en.right_to_left);
    CHECK(en.selected_index == 5u && en.actions[5].selected && !en.actions[0].selected);
    CHECK(en.actions[0].id == captain::ClassicPauseMenuActionId::resume && en.actions[0].label == L"Resume");
    CHECK(en.actions[1].id == captain::ClassicPauseMenuActionId::tactics_subs && en.actions[1].shortcut_tag == L"T");
    CHECK(en.actions[2].id == captain::ClassicPauseMenuActionId::save_load && en.actions[2].shortcut_tag == L"F10");
    CHECK(en.actions[3].id == captain::ClassicPauseMenuActionId::settings_audio);
    CHECK(en.actions[4].id == captain::ClassicPauseMenuActionId::controls_help);
    CHECK(en.actions[5].id == captain::ClassicPauseMenuActionId::return_title);
    CHECK(en.summary_score_pill == L"Score 2 : 1");
    CHECK(en.summary_period_pill == L"2nd Half");
    CHECK(en.summary_clock_pill.find(L"120") != std::wstring::npos);
    CHECK(en.difficulty_pill == L"Story" && en.language_pill == L"English");
    CHECK(en.shader_pill == L"CRT" && en.mute_pill == L"Muted" && en.audio_muted);
    CHECK(en.top_summary_display_pills[0] == en.summary_score_pill);
    CHECK(en.top_summary_display_pills[1] == en.summary_period_pill);
    CHECK(en.top_summary_display_pills[2] == en.summary_clock_pill);
    CHECK(en.config_display_pills[0] == L"Story" && en.config_display_pills[3] == L"Muted");

    in.selected_index = 2u;
    in.focus_loss = true;
    in.focus_loss_title = L"\u0645\u062A\u0648\u0642\u0641 \u0645\u0624\u0642\u062A\u0627\u064B";
    in.focus_loss_help = L"\u0627\u0636\u063A\u0637 \u202ASpace\u202C";
    in.stage_badge = L"\u0627\u0644\u0645\u0631\u062D\u0644\u0629 \u0664";
    const auto ar = captain::build_classic_pause_menu_overlay_view(st, in, captain::ClassicLanguage::arabic);
    CHECK(ar.active && ar.right_to_left && ar.focus_loss);
    CHECK(ar.selected_index == 2u && ar.actions[2].selected);
    CHECK(ar.title == in.focus_loss_title && ar.subtitle == in.focus_loss_help);
    CHECK(ar.top_summary_display_pills[0] == ar.summary_clock_pill);
    CHECK(ar.top_summary_display_pills[1] == ar.summary_period_pill);
    CHECK(ar.top_summary_display_pills[2] == ar.summary_score_pill);
    CHECK(ar.config_display_pills[0] == L"Muted" && ar.config_display_pills[3] == L"Story");
    CHECK(ar.language_pill == L"\u0627\u0644\u0639\u0631\u0628\u064A\u0629");

    in.focus_loss = false;
    in.play_stopped = true;
    in.flow_stage = captain::ClassicMatchFlowStage::penalties;
    const auto ja = captain::build_classic_pause_menu_overlay_view(st, in, captain::ClassicLanguage::japanese);
    CHECK(ja.active && !ja.right_to_left && ja.play_stopped);
    CHECK(ja.summary_period_pill == L"PK\u6226");
    CHECK(ja.language_pill == L"\u65E5\u672C\u8A9E");
}

void test_sprint8_wave_d_story_intermission_and_campaign_actions() {
    const auto en = captain::build_classic_story_intermission_decor_view(
        3u, std::nullopt, true, captain::ClassicLanguage::english);
    CHECK(!en.right_to_left && en.speaker_on_display_left);
    CHECK(en.speaker_direction_tag.find(L"\u25C0") == 0u);
    CHECK(en.stage_code_pill == L"S4/34");
    CHECK(en.display_left_kit.jersey_primary.r == en.home_kit.jersey_primary.r &&
          en.display_right_kit.jersey_primary.r == en.rival_kit.jersey_primary.r);
    CHECK(en.story_actions[0].primary && en.story_actions[0].label == L"Next" &&
          !en.story_actions[1].primary && !en.story_actions[2].primary);
    CHECK(en.intro_actions[0].primary && en.intro_actions[0].label == L"Kick Off" &&
          !en.intro_actions[3].primary);

    const auto ar = captain::build_classic_story_intermission_decor_view(
        3u, std::nullopt, false, captain::ClassicLanguage::arabic);
    CHECK(ar.right_to_left && !ar.speaker_on_display_left);
    CHECK(ar.speaker_direction_tag.find(L"\u25B6") != std::wstring::npos);
    CHECK(ar.stage_code_pill == L"\u202AS4/34\u202C");
    CHECK(ar.display_left_kit.jersey_primary.r == ar.rival_kit.jersey_primary.r &&
          ar.display_right_kit.jersey_primary.r == ar.home_kit.jersey_primary.r);
    CHECK(ar.story_actions[2].primary && !ar.story_actions[0].primary &&
          ar.story_actions[2].key_tag == L"\u202AZ/Enter\u202C");
    CHECK(ar.intro_actions[3].primary && !ar.intro_actions[0].primary &&
          ar.intro_actions[3].key_tag == L"\u202AEnter\u202C");

    const auto ja = captain::build_classic_story_intermission_decor_view(
        7u, std::nullopt, true, captain::ClassicLanguage::japanese);
    CHECK(!ja.right_to_left && ja.stage_code_pill == L"S8/34");
    CHECK(ja.story_actions[0].primary && ja.story_actions[0].label == L"\u6B21\u3078");
    CHECK(ja.intro_actions[0].primary && ja.intro_actions[0].label == L"\u30AD\u30C3\u30AF\u30AA\u30D5");
}

void test_sprint9_wave_a_tactics_formation_and_subs_drawer() {
    captain::ClassicTacticsDrawerDecorInput in{};
    in.has_swap_pair = true;
    in.selecting_bench = false;
    in.starter_pos = L"MF";
    in.starter_label = L"Tsubasa";
    in.starter_stamina_pct = 38u;
    in.bench_pos = L"FW";
    in.bench_label = L"Misaki";
    in.bench_stamina_pct = 95u;

    const auto en = captain::build_classic_tactics_drawer_decor_view(in, captain::ClassicLanguage::english);
    CHECK(!en.right_to_left && en.has_swap_preview && !en.selecting_bench);
    CHECK(en.swap_center_badge == L"Swap \u25B6");
    CHECK(en.display_left_swap_badge.find(L"OUT") == 0u && en.display_left_stamina_pct == 38u);
    CHECK(en.display_right_swap_badge.find(L"IN") == 0u && en.display_right_stamina_pct == 95u);
    CHECK(en.footer_actions[0].primary && en.footer_actions[0].label == L"Apply");
    CHECK(!en.footer_actions[3].primary && en.footer_actions[3].label == L"Back");

    in.selecting_bench = true;
    const auto ar = captain::build_classic_tactics_drawer_decor_view(in, captain::ClassicLanguage::arabic);
    CHECK(ar.right_to_left && ar.has_swap_preview && ar.selecting_bench);
    CHECK(ar.swap_center_badge == L"\u25C0 \u062A\u0628\u062F\u064A\u0644");
    CHECK(ar.display_left_swap_badge.find(L"\u062F\u062E\u0648\u0644") == 0u && ar.display_left_stamina_pct == 95u);
    CHECK(ar.display_right_swap_badge.find(L"\u062E\u0631\u0648\u062C") == 0u && ar.display_right_stamina_pct == 38u);
    CHECK(ar.footer_actions[3].primary && !ar.footer_actions[0].primary &&
          ar.footer_actions[3].key_tag == L"\u202AEnter\u202C");

    const auto ja = captain::build_classic_tactics_drawer_decor_view(
        captain::ClassicTacticsDrawerDecorInput{}, captain::ClassicLanguage::japanese);
    CHECK(!ja.right_to_left && !ja.has_swap_preview);
    CHECK(ja.footer_actions[0].primary && ja.footer_actions[0].label == L"\u9069\u7528");
}

void test_sprint9_wave_b_result_scoreboard_and_xp_actions() {
    ++g_groups;
    captain::ClassicResultXpDecorInput in{};
    in.stage_zero_based = 2u;
    in.home_goals = 3u;
    in.away_goals = 1u;
    in.leveled_up = true;
    in.xp_gained = 148u;
    in.goal_bonus_xp = 60u;
    in.level_before = 4u;
    in.level_after = 5u;
    in.progress_pct = 72u;
    in.home_team = L"SAO PAULO";
    in.away_team = L"CORINTHIANS";

    const auto en = captain::build_classic_result_xp_decor_view(std::nullopt, in, captain::ClassicLanguage::english);
    CHECK(!en.right_to_left && en.home_win && !en.away_win && !en.draw && en.leveled_up);
    CHECK(en.outcome_banner == L"VICTORY");
    CHECK(en.score_pill == L"SCORE 3 : 1");
    CHECK(en.display_left_team == L"SAO PAULO" && en.display_right_team == L"CORINTHIANS");
    CHECK(en.xp_bonus_pill == L"Goal Bonus +60 \u00B7 XP +148");
    CHECK(en.level_progress_badge == L"Lv 4\u21925 (72%)");
    CHECK(en.footer_actions[0].primary && en.footer_actions[0].label == L"Continue" && en.footer_actions[0].key_tag == L"Enter");
    CHECK(!en.footer_actions[1].primary && en.footer_actions[1].label == L"Save");
    CHECK(!en.footer_actions[2].primary && en.footer_actions[2].label == L"Replay");

    const auto ar = captain::build_classic_result_xp_decor_view(std::nullopt, in, captain::ClassicLanguage::arabic);
    CHECK(ar.right_to_left && ar.home_win);
    CHECK(ar.outcome_banner == L"\u0641\u0648\u0632 \u0645\u0633\u062A\u062D\u0642");
    CHECK(ar.score_pill.find(L"\u202A3 : 1\u202C") != std::wstring::npos);
    CHECK(ar.display_left_team == L"CORINTHIANS" && ar.display_right_team == L"SAO PAULO");
    CHECK(ar.display_left_kit.jersey_primary.r == en.display_right_kit.jersey_primary.r &&
          ar.display_right_kit.jersey_primary.r == en.display_left_kit.jersey_primary.r);
    CHECK(ar.xp_bonus_pill.find(L"\u0645\u0643\u0627\u0641\u0623\u0629 \u0627\u0644\u0623\u0647\u062F\u0627\u0641") == 0u);
    CHECK(ar.xp_bonus_pill.find(L"\u202A+148\u202C") != std::wstring::npos);
    CHECK(ar.footer_actions[2].primary && !ar.footer_actions[0].primary &&
          ar.footer_actions[2].key_tag == L"\u202AEnter\u202C");

    captain::ClassicResultXpDecorInput pk_in = in;
    pk_in.home_goals = 2u;
    pk_in.away_goals = 2u;
    pk_in.decided_by_penalties = true;
    pk_in.pk_home = 4u;
    pk_in.pk_away = 5u;
    pk_in.campaign_complete = false;
    const auto ja = captain::build_classic_result_xp_decor_view(std::nullopt, pk_in, captain::ClassicLanguage::japanese);
    CHECK(!ja.right_to_left && ja.away_win && !ja.home_win);
    CHECK(ja.outcome_banner == L"\u6557\u6226");
    CHECK(ja.score_pill.find(L"2 : 2 (PK 4-5)") != std::wstring::npos);
    CHECK(ja.footer_actions[0].primary && ja.footer_actions[0].label == L"\u6B21\u3078");
}

void test_sprint9_wave_c_title_mode_selector_and_pills() {
    ++g_groups;
    captain::ClassicTitleModeDecorInput orig{};
    orig.difficulty_id = captain::agy::DifficultyProfileId::original;
    orig.mod_active = false;
    orig.has_wav_audio_pack = false;
    orig.shader_count = 0u;
    orig.current_stage_one_based = 1u;
    orig.unlocked_stages = 1u;
    orig.has_password_slot = false;

    const auto en = captain::build_classic_title_mode_decor_view(orig, captain::ClassicLanguage::english);
    CHECK(!en.right_to_left && !en.rebirth_active);
    CHECK(en.mode_cards[0].active && !en.mode_cards[0].is_rebirth &&
          en.mode_cards[0].badge == L"\u2713 ACTIVE");
    CHECK(!en.mode_cards[1].active && en.mode_cards[1].is_rebirth);
    CHECK(en.audio_source_pill == L"NES Synth");
    CHECK(en.shader_count_pill == L"0 (NES)");
    CHECK(en.stage_slot_pill == L"Stage 1/34 \u00B7 Fresh");
    CHECK(en.footer_actions[0].primary && en.footer_actions[0].label == L"Start" &&
          en.footer_actions[0].key_tag == L"Enter");
    CHECK(!en.footer_actions[4].primary && en.footer_actions[4].label == L"Mods");

    captain::ClassicTitleModeDecorInput reb{};
    reb.difficulty_id = captain::agy::DifficultyProfileId::story;
    reb.mod_active = true;
    reb.has_wav_audio_pack = true;
    reb.shader_count = 3u;
    reb.current_stage_one_based = 7u;
    reb.unlocked_stages = 12u;
    reb.has_password_slot = true;
    reb.mod_title = L"Rebirth Showcase";

    const auto ar = captain::build_classic_title_mode_decor_view(reb, captain::ClassicLanguage::arabic);
    CHECK(ar.right_to_left && ar.rebirth_active);
    CHECK(ar.mode_cards[0].active && ar.mode_cards[0].is_rebirth &&
          ar.mode_cards[0].badge.find(L"\u2713") == 0u);
    CHECK(!ar.mode_cards[1].active && !ar.mode_cards[1].is_rebirth);
    CHECK(ar.audio_source_pill.find(L"\u202AWAV\u202C") != std::wstring::npos);
    CHECK(ar.shader_count_pill.find(L"\u202A3 GLSL\u202C") != std::wstring::npos);
    CHECK(ar.stage_slot_pill.find(L"\u202A7/34\u202C") != std::wstring::npos);
    CHECK(ar.footer_actions[4].primary && !ar.footer_actions[0].primary &&
          ar.footer_actions[4].key_tag == L"\u202AEnter\u202C");

    const auto ja = captain::build_classic_title_mode_decor_view(reb, captain::ClassicLanguage::japanese);
    CHECK(!ja.right_to_left && ja.rebirth_active);
    CHECK(ja.mode_cards[1].active && ja.mode_cards[1].is_rebirth);
    CHECK(ja.footer_actions[0].primary && ja.footer_actions[0].label == L"\u958B\u59CB");
}

void test_sprint9_wave_d_replay_scrubber_and_save_browser_actions() {
    ++g_groups;
    const auto rep_en = captain::build_classic_replay_scrubber_decor_view(
        41u, 120u, true, L"1.0x", captain::ClassicLanguage::english);
    CHECK(!rep_en.right_to_left && rep_en.playing);
    CHECK(rep_en.playback_status_pill == L"Playing \u00B7 1.0x");
    CHECK(rep_en.frame_counter_pill == L"Frame 42/120");
    CHECK(rep_en.controls[0].primary && rep_en.controls[0].label == L"Pause" &&
          rep_en.controls[0].key_tag == L"Space");
    CHECK(!rep_en.controls[3].primary && rep_en.controls[3].label == L"Close");

    const auto rep_ar = captain::build_classic_replay_scrubber_decor_view(
        41u, 120u, false, L"2.0x", captain::ClassicLanguage::arabic);
    CHECK(rep_ar.right_to_left && !rep_ar.playing);
    CHECK(rep_ar.playback_status_pill.find(L"\u202A2.0x\u202C") != std::wstring::npos);
    CHECK(rep_ar.frame_counter_pill.find(L"\u202A42/120\u202C") != std::wstring::npos);
    CHECK(rep_ar.controls[3].primary && !rep_ar.controls[0].primary &&
          rep_ar.controls[3].key_tag == L"\u202ASpace\u202C");

    const auto sb_load_ja = captain::build_classic_save_browser_decor_view(true, captain::ClassicLanguage::japanese);
    CHECK(!sb_load_ja.right_to_left && sb_load_ja.is_load_mode);
    CHECK(sb_load_ja.footer_actions[0].primary && !sb_load_ja.footer_actions[1].primary &&
          sb_load_ja.footer_actions[0].label == L"\u8AAD\u8FBC");

    const auto sb_save_ar = captain::build_classic_save_browser_decor_view(false, captain::ClassicLanguage::arabic);
    CHECK(sb_save_ar.right_to_left && !sb_save_ar.is_load_mode);
    CHECK(sb_save_ar.footer_actions[2].primary && !sb_save_ar.footer_actions[3].primary &&
          sb_save_ar.footer_actions[2].key_tag == L"\u202AF5\u202C");
}

void test_sprint10_wave_a_live_hud_carrier_and_toast_stack() {
    ++g_groups;
    captain::ClassicLiveHudCarrierInput in{};
    in.stage_zero_based = 2u;
    in.carrier_slot = 10u;
    in.side = 0u;
    in.player_type = 1u;
    in.stamina = 640u;
    in.max_stamina = 999u;
    in.carrier_name = L"Tsubasa";

    const auto en = captain::build_classic_live_hud_carrier_view(std::nullopt, in, captain::ClassicLanguage::english);
    CHECK(en.active && !en.right_to_left && en.home_possession && !en.low_guts);
    CHECK(en.role_tag == L"HOME" && en.name_line == L"Tsubasa" && en.guts_badge == L"GUTS 640");
    CHECK(en.stamina_pct == 64u);

    in.carrier_slot = 11u;
    in.low_guts_preview = true;
    in.carrier_name.clear();
    const auto ar = captain::build_classic_live_hud_carrier_view(std::nullopt, in, captain::ClassicLanguage::arabic);
    CHECK(ar.active && ar.right_to_left && !ar.home_possession && ar.low_guts);
    CHECK(ar.role_tag == L"\u062D\u0627\u0631\u0633");
    CHECK(ar.name_line.find(L"\u202A#1\u202C") != std::wstring::npos);
    CHECK(ar.guts_badge.find(L"\u202A64\u202C") != std::wstring::npos);

    const auto ja = captain::build_classic_live_hud_carrier_view(std::nullopt, in, captain::ClassicLanguage::japanese);
    CHECK(ja.active && !ja.right_to_left && ja.role_tag == L"GK");
    CHECK(ja.guts_badge == L"\u30AC\u30C3\u30C4 64");

    const auto tv_rain = captain::build_classic_live_hud_toast_view(
        captain::StadiumWeatherKind::stadium_rain, false, L"", true, L"Night Bloom", captain::ClassicLanguage::arabic);
    CHECK(tv_rain.active && tv_rain.right_to_left && tv_rain.weather_active && tv_rain.shader_active && !tv_rain.boss_active);
    CHECK(tv_rain.badge_pill == L"\u0627\u0644\u0637\u0642\u0633" && tv_rain.primary_line == L"\u0645\u0637\u0631");
    CHECK(tv_rain.secondary_line.find(L"Night Bloom") != std::wstring::npos);

    const auto tv_boss = captain::build_classic_live_hud_toast_view(
        captain::StadiumWeatherKind::clear, true, L"Drive Shot Surge", false, L"", captain::ClassicLanguage::japanese);
    CHECK(tv_boss.active && tv_boss.boss_active && tv_boss.badge_pill == L"\u30DC\u30B9\u6F14\u51FA");

    // Layout separation against Perf HUD & Boss Banner.
    const auto perf_r = captain::compute_classic_perf_hud_rect(26, 144, 575, 345, false, false);
    const auto car_r = captain::compute_classic_live_hud_carrier_rect(26, 144, 575, 345, false, true);
    CHECK(car_r.y + car_r.h <= perf_r.y);
    const auto t_clr = captain::compute_classic_live_hud_toast_rect(26, 144, 575, false, false, false, false);
    const auto t_boss = captain::compute_classic_live_hud_toast_rect(26, 144, 575, false, false, true, true);
    CHECK(t_boss.y > t_clr.y + 80);
}

void test_sprint10_wave_b_duel_clash_and_keeper_reaction() {
    ++g_groups;
    captain::ClassicDuelClashOutcomeInput in{};
    in.active = true;
    in.is_keeper_duel = true;
    in.is_special_move = true;
    in.attacker_on_display_left = true;
    in.left_is_home = true;
    in.attacker_power = 210u;
    in.defender_power = 240u;
    in.left_power_pct = 46u;
    in.stage_zero_based = 4u;
    in.beat_kind = captain::ClassicDuelCutInBeatKind::keeper_duel;

    const auto en_saved = captain::build_classic_duel_clash_outcome_view(in);
    CHECK(en_saved.active && !en_saved.right_to_left && !en_saved.active_edge_on_right);
    CHECK(en_saved.active_edge_thickness_px == 3u);
    CHECK(en_saved.kind == captain::ClassicDuelClashOutcomeKind::saved);
    CHECK(en_saved.direction_chevron == L"\u25B6");
    CHECK(en_saved.move_power_pill == L"PWR 210");
    CHECK(en_saved.outcome_pill == L"SAVED");
    CHECK(en_saved.clash_delta_tag == L"-30");
    CHECK(en_saved.display_left_kit.jersey_primary.r == captain::default_team_kit(0u, false).jersey_primary.r);
    CHECK(en_saved.display_right_kit.jersey_primary.r == captain::default_team_kit(7u, false).jersey_primary.r);

    in.attacker_on_display_left = false;
    in.left_is_home = false;
    in.attacker_power = 260u;
    in.defender_power = 180u;
    in.left_power_pct = 38u;
    in.language = captain::ClassicLanguage::arabic;
    const auto ar_defl = captain::build_classic_duel_clash_outcome_view(in);
    CHECK(ar_defl.active && ar_defl.right_to_left && ar_defl.active_edge_on_right);
    CHECK(ar_defl.kind == captain::ClassicDuelClashOutcomeKind::deflected);
    CHECK(ar_defl.direction_chevron == L"\u25C0");
    CHECK(ar_defl.move_power_pill.find(L"\u202A260\u202C") != std::wstring::npos);
    CHECK(ar_defl.clash_delta_tag == L"\u202A+80\u202C");
    CHECK(ar_defl.outcome_pill == L"\u0625\u0628\u0639\u0627\u062F \u0645\u0631\u062A\u062F");
    CHECK(ar_defl.display_left_kit.jersey_primary.r == captain::default_team_kit(7u, false).jersey_primary.r);
    CHECK(ar_defl.display_right_kit.jersey_primary.r == captain::default_team_kit(0u, false).jersey_primary.r);

    in.goal_celebration = true;
    in.beat_kind = captain::ClassicDuelCutInBeatKind::goal_celebration;
    in.language = captain::ClassicLanguage::japanese;
    const auto ja_goal = captain::build_classic_duel_clash_outcome_view(in);
    CHECK(ja_goal.kind == captain::ClassicDuelClashOutcomeKind::goal);
    CHECK(ja_goal.move_power_pill == L"\u5A01\u529B 260");
    CHECK(ja_goal.outcome_pill == L"\u30B4\u30FC\u30EB\uFF01");

    in.goal_celebration = false;
    in.is_keeper_duel = false;
    in.is_special_move = false;
    in.attacker_on_display_left = true;
    in.left_power_pct = 62u;
    in.beat_kind = captain::ClassicDuelCutInBeatKind::defender_clash;
    in.language = captain::ClassicLanguage::english;
    const auto en_brk = captain::build_classic_duel_clash_outcome_view(in);
    CHECK(en_brk.kind == captain::ClassicDuelClashOutcomeKind::breakthrough);
    CHECK(en_brk.outcome_pill == L"BREAKTHROUGH");
}

void test_sprint10_wave_c_widescreen_geometry_and_legend() {
    ++g_groups;
    // Original 4:3 and 16:9 geometry stays unchanged.
    const auto orig_43 = captain::compute_classic_widescreen_stage_geometry(960, false, false);
    CHECK(!orig_43.widescreen && orig_43.pitch_w == 575 && orig_43.sidebar_w == 308);
    const auto orig_169 = captain::compute_classic_widescreen_stage_geometry(1280, false, false);
    CHECK(orig_169.widescreen && orig_169.pitch_w == 860 && orig_169.sidebar_w == 308);

    // Rebirth 16:9 symmetrical LTR & RTL geometry.
    const auto wide_en = captain::compute_classic_widescreen_stage_geometry(1280, false, true);
    CHECK(wide_en.widescreen && wide_en.pitch_x == 26 && wide_en.pitch_w == 840 && wide_en.pitch_h == 504);
    CHECK(wide_en.sidebar_x == 891 && wide_en.sidebar_w == 363);
    CHECK(wide_en.margin + wide_en.pitch_w + wide_en.gutter + wide_en.sidebar_w + wide_en.margin == 1280);
    CHECK(wide_en.pitch_y + wide_en.pitch_h + 16 <= wide_en.footer_y);

    const auto wide_ar = captain::compute_classic_widescreen_stage_geometry(1280, true, true);
    CHECK(wide_ar.right_to_left && wide_ar.sidebar_x == 26 && wide_ar.sidebar_w == 363);
    CHECK(wide_ar.pitch_x == 414 && wide_ar.pitch_w == 840);

    const auto l_en = captain::build_classic_widescreen_legend_card_view(true, true, captain::ClassicLanguage::english);
    CHECK(l_en.active && l_en.widescreen && !l_en.active_edge_on_right && l_en.active_edge_thickness_px == 3u);
    CHECK(l_en.header_label == L"PLAY CONTROLS" && l_en.aspect_chip == L"16:9 WIDE");

    const auto l_ar = captain::build_classic_widescreen_legend_card_view(true, false, captain::ClassicLanguage::arabic);
    CHECK(l_ar.right_to_left && l_ar.active_edge_on_right && l_ar.header_label == L"\u0623\u0632\u0631\u0627\u0631 \u0627\u0644\u0642\u0627\u0626\u0645\u0629");
    CHECK(l_ar.aspect_chip.find(L"\u202A16:9\u202C") != std::wstring::npos);

    const auto l_ja = captain::build_classic_widescreen_legend_card_view(false, true, captain::ClassicLanguage::japanese);
    CHECK(!l_ja.widescreen && l_ja.header_label == L"\u64CD\u4F5C\u30AC\u30A4\u30C9");
    CHECK(l_ja.aspect_chip == L"4:3 \u30AF\u30E9\u30B7\u30C3\u30AF");
}

void test_sprint10_wave_d_settings_and_controls_decor() {
    ++g_groups;
    captain::ClassicAudioMixer mixer{};
    mixer.set_bgm_volume(0.75f);
    mixer.set_sfx_volume(0.60f);
    mixer.set_muted(false);

    const auto en = captain::build_classic_settings_controls_decor_view(
        mixer, L"Crisp Pixel", L"Story", true, captain::ClassicLanguage::english);
    CHECK(!en.right_to_left && !en.active_edge_on_right && en.active_edge_thickness_px == 3u);
    CHECK(!en.is_wav_pack && !en.muted && en.rebirth_unlocked);
    CHECK(en.audio_source_pill == L"NES 4-CH");
    CHECK(en.bgm_pct == 75u && en.sfx_pct == 60u);
    CHECK(en.bgm_pct_badge == L"75%" && en.sfx_pct_badge == L"60%");
    CHECK(en.shader_pill == L"FX Crisp Pixel" && en.language_pill == L"EN" && en.difficulty_pill == L"Story");
    CHECK(en.settings_footer_actions[0].label == L"Apply" && en.settings_footer_actions[0].highlight);
    CHECK(en.settings_footer_actions[3].label == L"Close");
    CHECK(en.controls_footer_actions[0].label == L"Rebind" && en.controls_footer_actions[3].label == L"Close");

    mixer.set_muted(true);
    const auto ar = captain::build_classic_settings_controls_decor_view(
        mixer, L"\u0628\u0643\u0633\u0644 \u0646\u0642\u064A", L"\u0627\u0644\u0642\u0635\u0629", true, captain::ClassicLanguage::arabic);
    CHECK(ar.right_to_left && ar.active_edge_on_right && ar.muted);
    CHECK(ar.audio_source_pill.find(L"\u202A4CH\u202C") != std::wstring::npos);
    CHECK(ar.bgm_pct_badge == L"\u202A75%\u202C" && ar.sfx_pct_badge == L"\u202A60%\u202C");
    CHECK(ar.settings_footer_actions[0].label == L"\u0625\u063A\u0644\u0627\u0642");
    CHECK(ar.settings_footer_actions[1].label == L"\u0643\u062A\u0645" && ar.settings_footer_actions[1].danger_or_mute);
    CHECK(ar.settings_footer_actions[3].label == L"\u062A\u0637\u0628\u064A\u0642" && ar.settings_footer_actions[3].highlight);
    CHECK(ar.controls_footer_actions[0].label == L"\u0625\u063A\u0644\u0627\u0642");
    CHECK(ar.controls_footer_actions[3].label == L"\u062A\u0639\u064A\u064A\u0646" && ar.controls_footer_actions[3].highlight);

    const auto ja = captain::build_classic_settings_controls_decor_view(
        mixer, L"\u30C9\u30C3\u30C8", L"\u30B9\u30C8\u30FC\u30EA\u30FC", true, captain::ClassicLanguage::japanese);
    CHECK(!ja.right_to_left && ja.audio_source_pill == L"NES 4ch\u97F3\u6E90");
    CHECK(ja.language_pill == L"\u65E5\u672C\u8A9E" && ja.settings_footer_actions[0].label == L"\u9069\u7528");
}

void test_sprint11_wave_a_campaign_bracket_decor() {
    captain::ClassicCampaignBracketDecorInput in{};
    in.selected_stage0 = 14u; // Stage 15 (National Cup: 14-19)
    in.highest_unlocked0 = 15u;
    in.current_campaign_stage0 = 14u; // First 2 cups + Stage 14 (index 13) cleared
    in.difficulty_label = L"Story";
    in.rebirth_active = true;

    in.language = captain::ClassicLanguage::english;
    const auto en = captain::build_classic_campaign_bracket_decor_view(in);
    CHECK(!en.right_to_left && !en.active_edge_on_right);
    CHECK(en.active_edge_thickness_px == 3u);
    CHECK(en.selected_stage_one_based == 15u && en.active_cup_index == 2u);
    CHECK(en.stage_badge == L"STAGE 15/34");
    CHECK(en.status_pill == L"OPEN");
    CHECK(en.cup_nodes[0].cup_index == 0u && en.cup_nodes[0].completed);
    CHECK(en.cup_nodes[2].cup_index == 2u && en.cup_nodes[2].active);
    CHECK(en.cup_nodes[4].cup_index == 4u && en.cup_nodes[4].cup_title == L"World Cup");
    CHECK(en.active_cup_pips.size() == 6u);
    CHECK(en.active_cup_pips.front().stage_one_based == 14u && en.active_cup_pips.front().completed);
    CHECK(en.active_cup_pips[1].stage_one_based == 15u && en.active_cup_pips[1].selected);
    CHECK(en.active_cup_pips.back().stage_one_based == 19u && !en.active_cup_pips.back().unlocked);
    CHECK(en.footer_pills[0].primary && en.footer_pills[0].label == L"Select Stage");
    CHECK(en.footer_pills[3].label == L"Back");

    in.language = captain::ClassicLanguage::arabic;
    const auto ar = captain::build_classic_campaign_bracket_decor_view(in);
    CHECK(ar.right_to_left && ar.active_edge_on_right && ar.active_edge_thickness_px == 3u);
    CHECK(ar.stage_badge.find(L"\u202A15/34\u202C") != std::wstring::npos);
    CHECK(ar.keeper_preview_tag.find(L"\u202A") != std::wstring::npos);
    CHECK(ar.display_left_kit.jersey_primary.r == ar.rival_kit.jersey_primary.r &&
          ar.display_right_kit.jersey_primary.r == ar.home_kit.jersey_primary.r);
    CHECK(ar.cup_nodes[0].cup_index == 4u && ar.cup_nodes[4].cup_index == 0u);
    CHECK(ar.cup_nodes[2].cup_index == 2u && ar.cup_nodes[2].active);
    CHECK(ar.cup_nodes[0].stage_span_tag == L"\u202A27-34\u202C");
    CHECK(ar.active_cup_pips.size() == 6u);
    CHECK(ar.active_cup_pips.front().stage_one_based == 19u);
    CHECK(ar.active_cup_pips.back().stage_one_based == 14u);
    CHECK(ar.active_cup_pips[4].stage_one_based == 15u && ar.active_cup_pips[4].selected);
    CHECK(ar.active_cup_pips[4].num_tag == L"\u202A15\u202C");
    CHECK(!ar.footer_pills[0].primary && ar.footer_pills[3].primary);
    CHECK(ar.footer_pills[3].keycap == L"\u202A[Enter]\u202C");

    in.language = captain::ClassicLanguage::japanese;
    in.selected_stage0 = 5u; // Completed stage 6 in Rio Cup
    const auto ja = captain::build_classic_campaign_bracket_decor_view(in);
    CHECK(!ja.right_to_left && ja.active_cup_index == 0u);
    CHECK(ja.status_pill == L"\u2713 \u30AF\u30EA\u30A2");
    CHECK(ja.cup_nodes[0].cup_title == L"\u30EA\u30AA\u30AB\u30C3\u30D7" && ja.cup_nodes[0].active);
    CHECK(ja.footer_pills[0].label == L"\u30B9\u30C6\u30FC\u30B8\u9078\u629E");
}

void test_sprint11_wave_b_codex_decor() {
    captain::ClassicCodexDecorInput in{};
    in.selected_stage0 = 14u; // Stage 15 (National Cup)
    in.highest_unlocked0 = 15u;
    in.current_campaign_stage0 = 14u;
    in.difficulty_id = captain::agy::DifficultyProfileId::story;
    in.difficulty_label = L"Story";
    in.rebirth_active = true;

    in.language = captain::ClassicLanguage::english;
    const auto en = captain::build_classic_codex_decor_view(in);
    CHECK(!en.right_to_left && !en.active_edge_on_right && en.active_edge_thickness_px == 3u);
    CHECK(en.selected_stage_one_based == 15u && en.cup_index == 2u);
    CHECK(en.keeper_rating == 78u && en.ace_attack_rating == 80u);
    CHECK(en.stage_badge == L"STAGE 15/34");
    CHECK(en.keeper_rating_text == L"OVR 78/99");
    CHECK(en.footer_pills[3].primary && en.footer_pills[3].label == L"Close Codex");

    in.language = captain::ClassicLanguage::arabic;
    const auto ar = captain::build_classic_codex_decor_view(in);
    CHECK(ar.right_to_left && ar.active_edge_on_right && ar.active_edge_thickness_px == 3u);
    CHECK(ar.stage_badge.find(L"\u202A15/34\u202C") != std::wstring::npos);
    CHECK(ar.keeper_rating_text.find(L"\u202A78/99\u202C") != std::wstring::npos);
    CHECK(ar.keeper_catch_label.find(L"%") != std::wstring::npos &&
          ar.keeper_catch_label.find(L"\u202A") != std::wstring::npos);
    CHECK(ar.display_left_kit.jersey_primary.r == ar.rival_kit.jersey_primary.r &&
          ar.display_right_kit.jersey_primary.r == ar.home_kit.jersey_primary.r);
    CHECK(ar.footer_pills[0].primary && !ar.footer_pills[3].primary);
    CHECK(ar.footer_pills[0].keycap == L"\u202A[Tab/Esc]\u202C");

    in.language = captain::ClassicLanguage::japanese;
    in.selected_stage0 = 33u; // World Cup finale stage 34
    in.difficulty_id = captain::agy::DifficultyProfileId::hard;
    in.difficulty_label = L"\u30CF\u30FC\u30C9";
    const auto ja = captain::build_classic_codex_decor_view(in);
    CHECK(!ja.right_to_left && ja.cup_index == 4u && ja.keeper_rating == 97u);
    CHECK(ja.keeper_catch_pct > 90u && ja.keeper_punch_pct > 90u);
    CHECK(ja.footer_pills[3].label == L"\u540D\u9451\u3092\u9589\u3058\u308B" && ja.footer_pills[3].primary);
}

void test_sprint11_wave_c_widescreen_side_rail_decor() {
    captain::ClassicWidescreenDecorInput orig{};
    orig.widescreen = true;
    orig.rebirth_enhanced = false;
    orig.open_play = true;
    CHECK(!captain::build_classic_widescreen_decor_view(orig).active);

    captain::ClassicWidescreenDecorInput modal_in{};
    modal_in.widescreen = true;
    modal_in.rebirth_enhanced = true;
    modal_in.suppress_mini_panels = true;
    const auto suppressed = captain::build_classic_widescreen_decor_view(modal_in);
    CHECK(!suppressed.active && suppressed.suppress_mini_panels);

    captain::ClassicWidescreenDecorInput in{};
    in.widescreen = true;
    in.rebirth_enhanced = true;
    in.open_play = true;
    in.stage0 = 14u;
    in.difficulty_id = captain::agy::DifficultyProfileId::story;
    in.difficulty_label = L"Story";
    in.shader_label = L"Bloom";
    in.weather_kind = captain::StadiumWeatherKind::stadium_rain;
    in.language = captain::ClassicLanguage::english;
    const auto en = captain::build_classic_widescreen_decor_view(in);
    CHECK(en.active && en.widescreen && !en.right_to_left && !en.active_edge_on_right);
    CHECK(en.active_edge_thickness_px == 3u);
    CHECK(en.accent_color.r == 96u && en.accent_color.g == 214u && en.accent_color.b == 255u);
    CHECK(en.stage_pill == L"S15 \u00B7 National");
    CHECK(en.keeper_scout_badge == L"GK 78/99");
    CHECK(en.fx_env_chip == L"Bloom \u00B7 Rain");
    CHECK(en.legend_rows[1].highlight && en.legend_rows[1].keycap == L"Z");

    in.open_play = false;
    in.frontend_active = true;
    in.weather_kind = captain::StadiumWeatherKind::night_championship;
    in.language = captain::ClassicLanguage::arabic;
    const auto ar = captain::build_classic_widescreen_decor_view(in);
    CHECK(ar.active && ar.right_to_left && ar.active_edge_on_right && ar.active_edge_thickness_px == 3u);
    CHECK(ar.accent_color.r == 242u && ar.accent_color.g == 202u && ar.accent_color.b == 82u);
    CHECK(ar.stage_pill.find(L"\u202AS15\u202C") != std::wstring::npos);
    CHECK(ar.keeper_scout_badge.find(L"\u202A78/99\u202C") != std::wstring::npos);
    CHECK(ar.display_left_kit.jersey_primary.r == ar.rival_kit.jersey_primary.r &&
          ar.display_right_kit.jersey_primary.r == ar.home_kit.jersey_primary.r);
    CHECK(ar.legend_rows[3].highlight && ar.legend_rows[3].keycap == L"\u202ATab\u202C");

    in.open_play = true;
    in.frontend_active = false;
    in.stage0 = 27u;
    in.language = captain::ClassicLanguage::japanese;
    const auto ja = captain::build_classic_widescreen_decor_view(in);
    CHECK(ja.active && !ja.right_to_left && ja.cup_index == 4u);
    CHECK(ja.legend_header == L"\u64CD\u4F5C\u30AC\u30A4\u30C9");
    CHECK(ja.legend_rows[3].action == L"\u5FC5\u6BBA\u6280");
}

void test_sprint11_wave_d_period_banner_decor() {
    captain::ClassicPeriodBannerDecorInput orig{};
    orig.suppress_extras_on_original_render_check = true;
    CHECK(!captain::build_classic_period_banner_decor_view(orig).show_extras);

    captain::ClassicPeriodBannerDecorInput in{};
    in.phase_kind = captain::ClassicPeriodBannerPhaseKind::halftime;
    in.home_goals = 2u;
    in.away_goals = 1u;
    in.home_stats.shots_on_target = 6u;
    in.away_stats.shots_on_target = 2u;
    in.home_stats.interceptions = 5u;
    in.away_stats.interceptions = 3u;
    in.home_stats.special_moves = 3u;
    in.away_stats.special_moves = 1u;
    in.home_set_pieces = 2u;
    in.away_set_pieces = 1u;
    in.language = captain::ClassicLanguage::english;
    const auto en = captain::build_classic_period_banner_decor_view(in);
    CHECK(en.show_extras && !en.right_to_left && !en.active_edge_on_right && en.active_edge_thickness_px == 3u);
    CHECK(en.period_badge == L"HALFTIME");
    CHECK(en.score_banner_text == L"2 : 1");
    CHECK(en.stat_rows[0].display_left_value == L"6" && en.stat_rows[0].display_right_value == L"2");
    CHECK(en.stat_rows[0].display_left_pct == 75u);
    CHECK(en.footer_pills[0].primary && en.footer_pills[0].label == L"Continue");

    in.phase_kind = captain::ClassicPeriodBannerPhaseKind::extra_time_2;
    in.preview_sample_stats = true;
    in.home_stats = captain::ClassicTeamStats{};
    in.away_stats = captain::ClassicTeamStats{};
    in.language = captain::ClassicLanguage::arabic;
    const auto ar = captain::build_classic_period_banner_decor_view(in);
    CHECK(ar.right_to_left && ar.active_edge_on_right && ar.active_edge_thickness_px == 3u);
    CHECK(ar.period_badge == L"\u0627\u0644\u0625\u0636\u0627\u0641\u064A 2");
    CHECK(ar.score_banner_text == L"\u202A1 : 2\u202C");
    CHECK(ar.display_left_kit.jersey_primary.r == ar.away_kit.jersey_primary.r &&
          ar.display_right_kit.jersey_primary.r == ar.home_kit.jersey_primary.r);
    CHECK(ar.stat_rows[3].display_left_value == L"\u202A79%\u202C");
    CHECK(ar.stat_rows[3].display_right_value == L"\u202A84%\u202C");
    CHECK(!ar.footer_pills[0].primary && ar.footer_pills[2].primary);
    CHECK(ar.footer_pills[2].keycap == L"\u202A[Enter]\u202C");

    in.phase_kind = captain::ClassicPeriodBannerPhaseKind::pk_shootout;
    in.language = captain::ClassicLanguage::japanese;
    const auto ja_pk = captain::build_classic_period_banner_decor_view(in);
    CHECK(!ja_pk.right_to_left && ja_pk.period_badge == L"PK\u6226");
    in.phase_kind = captain::ClassicPeriodBannerPhaseKind::full_time;
    const auto ja_ft = captain::build_classic_period_banner_decor_view(in);
    CHECK(ja_ft.period_badge == L"\u8A66\u5408\u7D42\u4E86");
    CHECK(ja_ft.footer_pills[0].primary && ja_ft.footer_pills[0].label == L"\u7D9A\u3051\u308B");
}

void test_sprint12_wave_a_kickoff_decor() {
    captain::ClassicKickoffDecorInput sup{};
    sup.active = true;
    sup.suppressed_by_modal = true;
    CHECK(!captain::build_classic_kickoff_decor_view(sup).active);

    captain::ClassicKickoffDecorInput orig{};
    orig.active = true;
    orig.suppress_on_original_render_check = true;
    CHECK(!captain::build_classic_kickoff_decor_view(orig).active);

    captain::ClassicKickoffDecorInput in{};
    in.active = true;
    in.stage0 = 14u;
    in.home_formation = 0u;
    in.away_formation = 2u;
    in.difficulty_id = captain::agy::DifficultyProfileId::story;
    in.difficulty_label = L"Story";
    in.shader_label = L"Bloom";
    in.weather_preset_id = "fog_derby";
    in.language = captain::ClassicLanguage::english;
    const auto en = captain::build_classic_kickoff_decor_view(in);
    CHECK(en.active && en.is_fog_derby && !en.right_to_left && !en.active_edge_on_right);
    CHECK(en.active_edge_thickness_px == 3u && en.weather_pill == L"Fog Derby");
    CHECK(en.formation_line == L"4-4-2 \u25B6 3-5-2" && en.gk_badge == L"GK 78/99");
    CHECK(en.prompt_pill == L"Kickoff [Z/Enter]");

    in.language = captain::ClassicLanguage::arabic;
    const auto ar = captain::build_classic_kickoff_decor_view(in);
    CHECK(ar.active && ar.is_fog_derby && ar.right_to_left && ar.active_edge_on_right);
    CHECK(ar.weather_pill == L"\u0636\u0628\u0627\u0628 \u0627\u0644\u062F\u064A\u0631\u0628\u064A");
    CHECK(ar.stage_cup_badge.find(L"\u202A15/34\u202C") != std::wstring::npos);
    CHECK(ar.gk_badge.find(L"\u202A78/99\u202C") != std::wstring::npos);
    CHECK(ar.prompt_pill.find(L"\u202A[Z/Enter]\u202C") != std::wstring::npos);
    CHECK(ar.display_left_kit.jersey_primary.r == ar.away_kit.jersey_primary.r &&
          ar.display_right_kit.jersey_primary.r == ar.home_kit.jersey_primary.r);

    in.language = captain::ClassicLanguage::japanese;
    const auto ja_fog = captain::build_classic_kickoff_decor_view(in);
    CHECK(!ja_fog.right_to_left && ja_fog.weather_pill == L"\u6FC3\u9727\u30C0\u30FC\u30D3\u30FC");
    CHECK(ja_fog.prompt_pill == L"\u8A66\u5408\u958B\u59CB [Z/Enter]");

    in.weather_preset_id.clear();
    in.language = captain::ClassicLanguage::english;
    for (const auto wk : {
        captain::StadiumWeatherKind::clear,
        captain::StadiumWeatherKind::stadium_rain,
        captain::StadiumWeatherKind::dusk_floodlights,
        captain::StadiumWeatherKind::golden_overdrive,
        captain::StadiumWeatherKind::stadium_snow,
        captain::StadiumWeatherKind::dusk_sunset,
        captain::StadiumWeatherKind::night_championship
    }) {
        in.weather_kind = wk;
        const auto wv = captain::build_classic_kickoff_decor_view(in);
        CHECK(!wv.weather_pill.empty() && !wv.is_fog_derby);
    }
}

void test_sprint12_wave_b_penalty_scoreboard_decor() {
    ++g_groups;

    // 1. Inactive, modal-suppressed & Original render-check bypass.
    {
        captain::ClassicPenaltyScoreboardDecorInput off_in{};
        off_in.active = false;
        CHECK(!captain::build_classic_penalty_scoreboard_decor_view(off_in).active);

        captain::ClassicPenaltyScoreboardDecorInput mod_in{};
        mod_in.active = true;
        mod_in.suppressed_by_modal = true;
        CHECK(!captain::build_classic_penalty_scoreboard_decor_view(mod_in).active);

        captain::ClassicPenaltyScoreboardDecorInput orig_in{};
        orig_in.active = true;
        orig_in.suppress_on_original_render_check = true;
        CHECK(!captain::build_classic_penalty_scoreboard_decor_view(orig_in).active);
    }

    // 2. EN/AR(RTL)/JA Penalty Shootout & Sudden Death + mirrored kits/pips + stamina/tech & quick-aim pills.
    {
        captain::ClassicPenaltyScoreboardDecorInput in{};
        in.active = true;
        in.stage0 = 1u;
        in.round_number = 4u;
        in.home_scored = 2u;
        in.away_scored = 1u;
        in.home_pips_logical = {
            captain::ClassicPkTallyState::scored, captain::ClassicPkTallyState::missed,
            captain::ClassicPkTallyState::scored, captain::ClassicPkTallyState::pending,
            captain::ClassicPkTallyState::pending};
        in.away_pips_logical = {
            captain::ClassicPkTallyState::scored, captain::ClassicPkTallyState::missed,
            captain::ClassicPkTallyState::missed, captain::ClassicPkTallyState::pending,
            captain::ClassicPkTallyState::pending};
        in.kicker_stamina = 680u;
        in.kicker_accuracy_pct = 78u;
        in.keeper_stamina = 710u;
        in.keeper_read_pct = 46u;

        in.language = captain::ClassicLanguage::english;
        const auto en = captain::build_classic_penalty_scoreboard_decor_view(in);
        CHECK(en.active && !en.right_to_left && !en.active_edge_on_right);
        CHECK(en.active_pip_index == 3u);
        CHECK(en.header_title == L"PENALTY SHOOTOUT");
        CHECK(en.display_left_pips[2] == captain::ClassicPkTallyState::scored);
        CHECK(en.display_right_pips[2] == captain::ClassicPkTallyState::missed);
        CHECK(en.display_left_kit.jersey_primary.r == en.home_kit.jersey_primary.r &&
              en.display_left_kit.jersey_primary.b == en.home_kit.jersey_primary.b);
        CHECK(en.kicker_stamina_tech_pill.find(L"78%") != std::wstring::npos);
        CHECK(en.keeper_stamina_tech_pill.find(L"710") != std::wstring::npos);
        CHECK(en.quick_aim_hint_pill.find(L"[Arrows + Z/Enter]") != std::wstring::npos);

        in.language = captain::ClassicLanguage::arabic;
        const auto ar = captain::build_classic_penalty_scoreboard_decor_view(in);
        CHECK(ar.active && ar.right_to_left && ar.active_edge_on_right);
        CHECK(ar.active_pip_index == 1u);
        CHECK(ar.display_left_pips[2] == captain::ClassicPkTallyState::missed);
        CHECK(ar.display_right_pips[2] == captain::ClassicPkTallyState::scored);
        CHECK(ar.display_left_kit.jersey_primary.r == ar.away_kit.jersey_primary.r &&
              ar.display_left_kit.jersey_primary.b == ar.away_kit.jersey_primary.b);
        CHECK(ar.running_score_badge.find(L'\u202A') != std::wstring::npos);
        CHECK(ar.running_score_badge.find(L"1 : 2") != std::wstring::npos);
        CHECK(ar.quick_aim_hint_pill.find(L"\u202A[Z/Enter]\u202C") != std::wstring::npos);

        in.sudden_death = true;
        in.round_number = 6u;
        in.language = captain::ClassicLanguage::japanese;
        const auto ja_sd = captain::build_classic_penalty_scoreboard_decor_view(in);
        CHECK(ja_sd.active && ja_sd.sudden_death);
        CHECK(ja_sd.active_pip_index == 4u);
        CHECK(ja_sd.header_title == L"\u30B5\u30C9\u30F3\u30C7\u30B9");
        CHECK(ja_sd.quick_aim_hint_pill.find(L"Z/Enter") != std::wstring::npos);
    }
}

void test_ct2_cinematic_poc_wave1() {
    ++g_groups;

    // 1. Live phase resolution & preview override.
    captain::MatchRuntimeState st{};
    CHECK(captain::resolve_classic_ct2_scene(st, captain::ClassicCt2SceneKind::none, false) ==
          captain::ClassicCt2SceneKind::none);
    st.session.phase = captain::FieldSessionPhase::kickoff_control_pending;
    CHECK(captain::resolve_classic_ct2_scene(st, captain::ClassicCt2SceneKind::none, true) ==
          captain::ClassicCt2SceneKind::dribble);
    st.session.phase = captain::FieldSessionPhase::human_action_menu;
    CHECK(captain::resolve_classic_ct2_scene(st, captain::ClassicCt2SceneKind::none, true) ==
          captain::ClassicCt2SceneKind::duel);
    st.session.phase = captain::FieldSessionPhase::shot_keeper_entry;
    CHECK(captain::resolve_classic_ct2_scene(st, captain::ClassicCt2SceneKind::none, true) ==
          captain::ClassicCt2SceneKind::shot_keeper);
    CHECK(captain::resolve_classic_ct2_scene(st, captain::ClassicCt2SceneKind::duel, false) ==
          captain::ClassicCt2SceneKind::duel);

    // 2. Render all 3 320x144 pixel-art stages & verify distinct silhouettes + CHR tile hook.
    captain::ClassicCt2StageInput drib_in{};
    drib_in.scene = captain::ClassicCt2SceneKind::dribble;
    const auto drib_s = captain::render_classic_ct2_cinematic_stage(drib_in);
    CHECK(drib_s.width == 320 && drib_s.height == 144);

    captain::ClassicCt2StageInput duel_in{};
    duel_in.scene = captain::ClassicCt2SceneKind::duel;
    const auto duel_s = captain::render_classic_ct2_cinematic_stage(duel_in);
    CHECK(duel_s.width == 320 && duel_s.height == 144);

    captain::ClassicCt2StageInput shot_in{};
    shot_in.scene = captain::ClassicCt2SceneKind::shot_keeper;
    const auto shot_s = captain::render_classic_ct2_cinematic_stage(shot_in);
    CHECK(shot_s.width == 320 && shot_s.height == 144);

    CHECK(drib_s.pixels != duel_s.pixels);
    CHECK(duel_s.pixels != shot_s.pixels);
    CHECK(drib_s.pixels != shot_s.pixels);

    // Optional CHR tile overlay mutates corner crest deterministically.
    captain::ChrTile sample_tile{};
    sample_tile.pixels.fill(3u);
    std::vector<captain::ChrTile> chr_vec{sample_tile};
    drib_in.raw_chr_tiles = &chr_vec;
    const auto drib_chr = captain::render_classic_ct2_cinematic_stage(drib_in);
    CHECK(drib_chr.pixels != drib_s.pixels);

    // 3. Bottom panel trilingual & RTL bidi checks across EN/AR/JA.
    for (const auto lang : {captain::ClassicLanguage::english, captain::ClassicLanguage::arabic, captain::ClassicLanguage::japanese}) {
        const auto pv = captain::build_classic_ct2_bottom_panel_view(st, captain::ClassicCt2SceneKind::duel, lang, nullptr);
        CHECK(pv.active);
        CHECK(pv.right_to_left == (lang == captain::ClassicLanguage::arabic));
        CHECK(!pv.actor_name.empty() && !pv.lv_guts_badge.empty());
        CHECK(!pv.commentary_line1.empty() && !pv.commentary_line2.empty());
        for (const auto& cmd : pv.command_labels) {
            CHECK(!cmd.empty());
        }
        if (lang == captain::ClassicLanguage::arabic) {
            CHECK(pv.lv_guts_badge.find(L'\u202A') != std::wstring::npos);
            CHECK(pv.mode_chip.find(L'\u202A') != std::wstring::npos);
        }
    }
}

void test_sprint12_wave_c_fx_tick_animation_audio_and_camera() {
    ++g_groups;

    // 1. classic_foundation_has_active_fx stays true for active weather_cross_fade & shader_morph.
    captain::ClassicHostFoundationRuntime rt{};
    captain::ClassicFoundationHostConfig cfg{};
    cfg.renderer_mode = captain::ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = false;
    if (rt.initialize(cfg)) {
        CHECK(!captain::classic_foundation_has_active_fx(rt));
        CHECK(rt.trigger_weather_effect(captain::StadiumWeatherKind::stadium_snow, 1.0f));
        rt.ecs().step_presentation(0.15f);
        CHECK(rt.ecs().weather_cross_fade().active);
        CHECK(captain::classic_foundation_has_active_fx(rt));
        rt.shutdown();
    }
    if (rt.initialize(cfg)) {
        captain::ShaderUniformTuning tuned{};
        tuned.bloom_boost = 0.5f;
        rt.ecs().set_shader_tuning(tuned, true, 24u);
        CHECK(rt.ecs().shader_morph().active);
        CHECK(captain::classic_foundation_has_active_fx(rt));
        rt.shutdown();
    }

    // 2. Camera follow damping: exact_snap=true snaps instantly, exact_snap=false glides monotonically.
    captain::MatchRuntimeState st{};
    st.session.current.field.ball_x = 180u;
    std::uint16_t cam_x = static_cast<std::uint16_t>(100u << 8u);
    bool cam_init = true;
    const std::uint16_t damped = captain::step_classic_follow_camera_x_8_8(cam_x, cam_init, st, false);
    CHECK(damped > (100u << 8u) && damped < (180u << 8u));
    const std::uint16_t snapped = captain::step_classic_follow_camera_x_8_8(cam_x, cam_init, st, true);
    CHECK(snapped == static_cast<std::uint16_t>(180u << 8u));

    // 3. Goal SFX triggers across additional Classic goal-scored phases.
    captain::ClassicHostAudioEngine audio{};
    captain::ClassicAudioMixer mixer{};
    captain::ClassicMatchFlowState flow{};
    st.session.phase = captain::FieldSessionPhase::ordinary_return_goal_area_goal_scored;
    (void)audio.sync_match_audio(st, flow, false, std::nullopt, false, true, mixer);
    std::array<std::int16_t, 512> pcm{};
    audio.render_frames(mixer, pcm.data(), pcm.size() / 2u);
    bool has_nonzero = false;
    for (const auto sample : pcm) {
        if (sample != 0) { has_nonzero = true; break; }
    }
    CHECK(has_nonzero);
}

void test_sprint16_wave_a_campaign_replay_password_and_pause_parity() {
    ++g_groups;

    // 1. 34-stage campaign self-check parity + deterministic digest
    const captain::MatchContent empty_content{};
    const auto rep_a = captain::run_classic_campaign_self_check(empty_content);
    const auto rep_b = captain::run_classic_campaign_self_check(empty_content);
    CHECK(rep_a.all_checks_passed);
    CHECK(rep_a.stage_count == 34u);
    CHECK(rep_a.covered_stage_count == 34u);
    CHECK(rep_a.localized_en_count == 34u);
    CHECK(rep_a.localized_ar_count == 34u);
    CHECK(rep_a.localized_ja_count == 34u);
    CHECK(!rep_a.fixture_provider_loaded);
    CHECK(rep_a.campaign_digest == rep_b.campaign_digest);
    const std::string json_a = captain::format_classic_campaign_self_check_json(rep_a);
    const std::string json_b = captain::format_classic_campaign_self_check_json(rep_b);
    CHECK(json_a == json_b);
    CHECK(json_a.find("\"schema\":\"captain.classic.campaign_self_check.v1\"") != std::string::npos);
    CHECK(json_a.find("\"all_checks_passed\":true") != std::string::npos);
    CHECK(json_a.find("\"stage\":1,") != std::string::npos);
    CHECK(json_a.find("\"stage\":34,") != std::string::npos);

    // 2. Replay Theater Goal-Bookmark Jump & Localized Rate Labels (0.5x / 1x / 2x)
    captain::ClassicHostOfflineExtras extras;
    std::deque<captain::MatchRuntimeState> states(60u);
    for (std::size_t i = 0u; i < states.size(); ++i) {
        states[i].last_sequence = static_cast<std::uint64_t>(i);
        states[i].session.current.clock.remaining = static_cast<std::uint16_t>(300u - i);
        states[i].session.score.emplace();
        states[i].session.score->left_goals = (i >= 15u) ? std::uint8_t{1u} : std::uint8_t{0u};
        states[i].session.score->right_goals = (i >= 42u) ? std::uint8_t{1u} : std::uint8_t{0u};
    }
    auto& rt = extras.mutable_replay_theater();
    rt.open_from_frames(states, states.back(), captain::ClassicLanguage::english);
    CHECK(rt.active());
    CHECK(rt.goal_bookmark_count() == 2u);
    CHECK(rt.jump_goal_bookmark(1, captain::ClassicLanguage::english));
    CHECK(rt.current_frame() == 15u);
    CHECK(rt.jump_goal_bookmark(1, captain::ClassicLanguage::arabic));
    CHECK(rt.current_frame() == 42u);
    CHECK(rt.jump_goal_bookmark(1, captain::ClassicLanguage::japanese));
    CHECK(rt.current_frame() == 15u); // wrapped around forward
    CHECK(rt.jump_goal_bookmark(-1, captain::ClassicLanguage::english));
    CHECK(rt.current_frame() == 42u); // wrapped around backward

    // Rate labels for 0.5x / 1x / 2x across EN / AR / JA while speed_label remains unchanged
    CHECK(rt.speed_label(captain::ClassicLanguage::english) == L"1.0x");
    CHECK(rt.localized_rate_label(captain::ClassicLanguage::english) == L"Rate 1x");
    CHECK(rt.localized_rate_label(captain::ClassicLanguage::arabic).find(L"1x") != std::wstring::npos);
    CHECK(rt.localized_rate_label(captain::ClassicLanguage::japanese).find(L"1x") != std::wstring::npos);
    rt.cycle_speed(); // double_2x
    CHECK(rt.localized_rate_label(captain::ClassicLanguage::english) == L"Rate 2x");
    rt.cycle_speed(); // quadruple_4x
    rt.cycle_speed(); // quarter_0_25x
    rt.cycle_speed(); // half_0_5x
    CHECK(rt.localized_rate_label(captain::ClassicLanguage::english) == L"Rate 0.5x");
    CHECK(rt.localized_rate_label(captain::ClassicLanguage::arabic).find(L"0.5x") != std::wstring::npos);
    CHECK(rt.localized_rate_label(captain::ClassicLanguage::japanese).find(L"0.5x") != std::wstring::npos);
    CHECK(rt.controls_hint_text(captain::ClassicLanguage::english).find(L"J/K") != std::wstring::npos);
    CHECK(rt.controls_hint_text(captain::ClassicLanguage::english).find(L"LB/RB") != std::wstring::npos);

    // Clip with zero goal bookmarks returns false safely without throwing
    std::deque<captain::MatchRuntimeState> no_goal_states(12u);
    for (std::size_t i = 0u; i < no_goal_states.size(); ++i) {
        no_goal_states[i].last_sequence = static_cast<std::uint64_t>(i);
    }
    rt.open_from_frames(no_goal_states, no_goal_states.back(), captain::ClassicLanguage::english);
    CHECK(rt.active());
    CHECK(rt.goal_bookmark_count() == 0u);
    CHECK(!rt.jump_goal_bookmark(1, captain::ClassicLanguage::arabic));
    CHECK(!rt.status_message().empty());

    // 3. Password ASCII format, Backspace wrapping, & trilingual feedback toasts
    captain::ClassicOriginalPasswordSymbols syms{};
    syms[0] = 10u; // 'A'
    syms[1] = 63u; // '/'
    const std::string ascii = captain::classic_format_password_ascii(syms);
    CHECK(ascii.size() == 18u && ascii[0] == 'A' && ascii[1] == '/');
    std::uint8_t caret = 2u;
    captain::classic_backspace_password_symbols(syms, caret);
    CHECK(caret == 1u && syms[1] == 0u);
    const captain::ClassicMatchFlowState toast_flow{};
    for (const auto lang : {captain::ClassicLanguage::english,
                            captain::ClassicLanguage::arabic,
                            captain::ClassicLanguage::japanese}) {
        extras.notify_password_feedback(
            captain::ClassicHostOfflineExtras::PasswordFeedbackKind::copied_ok,
            std::nullopt, lang);
        const auto tv1 = extras.build_event_toast_view(no_goal_states.back(), toast_flow, lang);
        CHECK(tv1.active && !tv1.label.empty());
        extras.notify_password_feedback(
            captain::ClassicHostOfflineExtras::PasswordFeedbackKind::invalid_checksum,
            std::nullopt, lang);
        const auto tv2 = extras.build_event_toast_view(no_goal_states.back(), toast_flow, lang);
        CHECK(tv2.active && !tv2.label.empty() && tv2.label != tv1.label);
    }

    // 4. Shared return_to_frontend_title clears paused & focus_loss flags cleanly
    bool host_paused = true;
    bool host_preview_pause = true;
    extras.set_focus_loss_paused(true);
    extras.mutable_save_browser().open(extras, captain::MatchContentIdentity{}, captain::ClassicLanguage::english);
    extras.return_to_frontend_title(host_paused, host_preview_pause, captain::ClassicLanguage::arabic);
    CHECK(!host_paused);
    CHECK(!host_preview_pause);
    CHECK(!extras.focus_loss_paused());
    CHECK(!extras.save_browser().active());
    CHECK(extras.frontend_active());
}

void test_sprint16_wave_b_keybind_tactics_and_self_check_all() {
    ++g_groups;

    // 1. Keybind overlay scroll/reset & malformed/duplicate JSON atomic rollback + AR/EN/JA toasts.
    captain::ClassicHostOfflineExtras extras;
    auto input_map = captain::default_classic_keyboard_map();
    extras.custom_keybinds().apply_to_input_map(input_map);
    auto& help = extras.mutable_keybind_help();
    help.open();
    CHECK(help.scroll_offset() == 0u && help.max_scroll_offset() == 3u);
    help.scroll_rows(2);
    CHECK(help.scroll_offset() == 2u);
    help.scroll_end();
    CHECK(help.scroll_offset() == 3u);
    CHECK(help.rows_window_label(captain::ClassicLanguage::english) == L"Rows 4-9/9");

    help.begin_listening(captain::ClassicLanguage::english);
    CHECK(help.handle_listen_key('K', extras, input_map, captain::ClassicLanguage::english));
    CHECK(!extras.load_keybinds_json("{not_valid_json", captain::ClassicLanguage::arabic));
    CHECK(extras.custom_keybinds().confirm_vk == 'K' && help.status_is_error());
    CHECK(!help.handle_listen_key(0x70u, extras, input_map, captain::ClassicLanguage::japanese)); // not listening
    help.move_cursor(1);
    help.begin_listening(captain::ClassicLanguage::japanese);
    CHECK(!help.handle_listen_key('K', extras, input_map, captain::ClassicLanguage::japanese));
    CHECK(extras.custom_keybinds().cancel_vk == 'X' && help.status_is_error());
    help.reset_to_defaults(extras, input_map, captain::ClassicLanguage::english);
    CHECK(extras.custom_keybinds().confirm_vk == 'Z' && !help.status_is_error() && help.scroll_offset() == 0u);

    // 2. Tactics outfield slot swap atomic confirmation & localized toasts.
    auto st = make_valid_state(44u, 2u, 2u, 1u, 180u);
    captain::ClassicAudioMixer mixer;
    mixer.set_headless_silent(true);
    const auto r1_before = st.session.current.field.roster[1];
    const auto r6_before = st.session.current.field.roster[6];
    const auto m1_before = st.session.current.field.motion[captain::field_motion_index(1u)];
    const auto swap_ok = extras.apply_classic_outfield_slot_swap(st, 1u, 6u, captain::ClassicLanguage::arabic, mixer);
    CHECK(swap_ok.applied && !swap_ok.toast_text.empty());
    CHECK(st.session.current.field.roster[1].type == r6_before.type &&
          st.session.current.field.roster[6].type == r1_before.type);
    CHECK(st.session.current.field.motion[captain::field_motion_index(1u)].x == m1_before.x);
    const auto swap_err = extras.apply_classic_outfield_slot_swap(st, 0u, 6u, captain::ClassicLanguage::japanese, mixer);
    CHECK(!swap_err.applied && !swap_err.error_text.empty() && !swap_err.toast_text.empty());
    CHECK(st.session.current.field.roster[6].type == r1_before.type);

    // 3. Composite --self-check-all bundle, deterministic FNV-1a digest & schema validation.
    const captain::ClassicStoryScript story = captain::build_default_classic_story_script();
    const captain::MatchContent empty_content{};
    const captain::ClassicModPackSelfCheckManifestInfo minfo{};
    const std::string mod_json1 = captain::build_classic_host_mod_pack_self_check_json(
        minfo, nullptr, mixer, st,
        captain::ClassicViewportAspect::aspect_4_3, captain::ClassicCameraMode::fit_pitch, false);
    const auto rep1 = captain::build_classic_all_self_checks_report(
        nullptr, mixer, mod_json1, story, empty_content, st,
        captain::ClassicViewportAspect::aspect_4_3, captain::ClassicCameraMode::fit_pitch, false);
    const auto rep2 = captain::build_classic_all_self_checks_report(
        nullptr, mixer, mod_json1, story, empty_content, st,
        captain::ClassicViewportAspect::aspect_4_3, captain::ClassicCameraMode::fit_pitch, false);
    CHECK(rep1.all_checks_passed &&
          rep1.sprite_pack_ok && rep1.audio_pack_ok && rep1.mod_pack_ok &&
          rep1.story_ok && rep1.campaign_ok && rep1.dub_ok && rep1.ui_layout_ok);
    CHECK(rep1.unified_digest != 0u && rep1.unified_digest == rep2.unified_digest);

    const std::string all_json1 = captain::format_classic_all_self_checks_json(rep1);
    const std::string all_json2 = captain::format_classic_all_self_checks_json(rep2);
    CHECK(all_json1 == all_json2);
    std::string verr;
    CHECK(captain::validate_classic_all_self_checks_json(all_json1, verr));
    CHECK(verr.empty());
    CHECK(!captain::validate_classic_all_self_checks_json("{\"schema\":\"bad\"}", verr) && !verr.empty());
    CHECK(!captain::validate_classic_all_self_checks_json(all_json1 + "}", verr));
}

void test_sprint16_wave_c_dub_self_check_pk_turn_and_save_delete() {
    ++g_groups;

    // 1. --dub-self-check validation: cues, EN/AR-RTL/JA subtitles, 63 actor dub slots, and WAV path security.
    captain::ClassicAudioMixer mixer;
    mixer.set_headless_silent(true);
    const auto story = captain::build_default_classic_story_script();
    const auto dub1 = captain::run_classic_dub_self_check(mixer, story);
    const auto dub2 = captain::run_classic_dub_self_check(mixer, story);
    CHECK(dub1.all_checks_passed && dub1.audio_cue_count == captain::kClassicAudioCueCount);
    CHECK(dub1.invalid_cue_count == 0u && dub1.unresolved_story_cue_count == 0u);
    CHECK(dub1.unsafe_wav_path_count == 0u && dub1.missing_wav_file_count == 0u);
    CHECK(dub1.missing_subtitle_count == 0u && dub1.missing_actor_dub_count == 0u);
    CHECK(dub1.localized_ar_subtitles == dub1.ar_rtl_shaped_subtitles && dub1.subtitle_line_count >= 68u);
    CHECK(dub1.dub_digest != 0u && dub1.dub_digest == dub2.dub_digest);
    const auto dub_json = captain::format_classic_dub_self_check_json(dub1);
    CHECK(dub_json.find("\"schema\":\"captain.classic.dub_self_check.v1\"") != std::string::npos);
    CHECK(dub_json.find("\"all_checks_passed\":true") != std::string::npos);

    // Unsafe / non-wav / missing WAV path checks.
    CHECK(captain::validate_classic_dub_wav_path("") == captain::ClassicDubWavValidationStatus::empty_path);
    CHECK(captain::validate_classic_dub_wav_path("../escape.wav") == captain::ClassicDubWavValidationStatus::unsafe_path);
    CHECK(captain::validate_classic_dub_wav_path("/abs.wav") == captain::ClassicDubWavValidationStatus::unsafe_path);
    CHECK(captain::validate_classic_dub_wav_path("C:ads.wav") == captain::ClassicDubWavValidationStatus::unsafe_path);
    CHECK(captain::validate_classic_dub_wav_path("dub/line.ogg") == captain::ClassicDubWavValidationStatus::invalid_extension);
    const auto tmp_dir = std::filesystem::temp_directory_path() / "cmj_s16c_dub_save_test";
    std::error_code ec;
    std::filesystem::remove_all(tmp_dir, ec);
    std::filesystem::create_directories(tmp_dir / "dub", ec);
    CHECK(captain::validate_classic_dub_wav_path("dub/missing.wav", &tmp_dir, true) ==
          captain::ClassicDubWavValidationStatus::missing_file);
    {
        std::ofstream wav_out(tmp_dir / "dub" / "ok.wav", std::ios::binary);
        wav_out << "RIFF";
    }
    CHECK(captain::validate_classic_dub_wav_path("dub/ok.wav", &tmp_dir, true) ==
          captain::ClassicDubWavValidationStatus::valid);

    // 2. Penalty Shootout Kicker/Keeper Turn Banner & Sudden-Death Indicator (EN / AR-RTL / JA).
    captain::ClassicHostOfflineExtras extras;
    const auto pk_st = make_valid_state(44u, 2u, 2u, 1u, 180u);
    captain::ClassicMatchFlowState pk_flow{};
    pk_flow.stage = captain::ClassicMatchFlowStage::penalties;
    extras.set_preview_pk_shootout(true);
    for (const auto lang : {captain::ClassicLanguage::english, captain::ClassicLanguage::arabic, captain::ClassicLanguage::japanese}) {
        auto st_kick = pk_st;
        st_kick.session.original_penalty.emplace();
        st_kick.session.original_penalty->stage = captain::ClassicOriginalPenaltyStage::action_menu;
        st_kick.session.original_penalty->goals610 = {2u, 2u};
        st_kick.session.original_penalty->first_side619 = std::uint8_t{10u}; // home kicking
        const auto kick_v = extras.build_penalty_shootout_view(st_kick, pk_flow, lang);
        CHECK(kick_v.active && kick_v.home_kicking && !kick_v.sudden_death);
        CHECK(!kick_v.turn_banner.empty() && !kick_v.sudden_death_badge.empty());

        auto st_keep = pk_st;
        st_keep.session.original_penalty.emplace();
        st_keep.session.original_penalty->stage = captain::ClassicOriginalPenaltyStage::sudden_death_presentation;
        st_keep.session.original_penalty->goals610 = {5u, 5u};
        st_keep.session.original_penalty->first_side619 = std::uint8_t{20u}; // away kicking -> keeper turn
        const auto keep_v = extras.build_penalty_shootout_view(st_keep, pk_flow, lang);
        CHECK(keep_v.active && !keep_v.home_kicking && keep_v.sudden_death);
        CHECK(keep_v.turn_banner != kick_v.turn_banner);
        CHECK(keep_v.sudden_death_badge != kick_v.sudden_death_badge);
    }

    // 3. Save Browser two-step delete confirmation, persistence, cancel, and empty rejection.
    extras.configure_save_directory(tmp_dir);
    auto& browser = extras.mutable_save_browser();
    captain::MatchContentIdentity id{};
    id[0] = 0xA1u;
    id[31] = 0x5Au;
    const captain::ClassicCampaignState camp{};
    browser.open(extras, id, captain::ClassicLanguage::english);
    browser.set_cursor(2u);
    CHECK(browser.save_selected(extras, pk_st, id, camp, captain::ClassicLanguage::english) ==
          captain::ClassicSaveBrowserResult::saved);
    CHECK(browser.slots()[2].occupied);

    // First delete arms confirmation without erasing slot.
    CHECK(browser.delete_selected(extras, id, captain::ClassicLanguage::arabic) ==
          captain::ClassicSaveBrowserResult::confirm_delete_pending);
    CHECK(browser.delete_confirm_active_at(2u));
    CHECK(browser.slots()[2].occupied);

    // Moving cursor cancels pending delete safely.
    browser.move_cursor(1);
    CHECK(!browser.delete_confirm_armed());
    CHECK(browser.delete_selected(extras, id, captain::ClassicLanguage::japanese) ==
          captain::ClassicSaveBrowserResult::failed); // slot 3 is empty

    // Confirm delete on slot 2 erases file + persists empty slot across reload.
    browser.set_cursor(2u);
    CHECK(browser.delete_selected(extras, id, captain::ClassicLanguage::english) ==
          captain::ClassicSaveBrowserResult::confirm_delete_pending);
    CHECK(browser.delete_selected(extras, id, captain::ClassicLanguage::english) ==
          captain::ClassicSaveBrowserResult::deleted);
    CHECK(!browser.delete_confirm_armed());
    CHECK(!browser.slots()[2].occupied);
    CHECK(!std::filesystem::exists(tmp_dir / "slot_2.cmjmatch"));

    captain::ClassicHostOfflineExtras reloaded;
    reloaded.configure_save_directory(tmp_dir);
    CHECK(!reloaded.inspect_save_slot(2u, id, captain::ClassicLanguage::english).occupied);
    std::filesystem::remove_all(tmp_dir, ec);
}

void test_sprint16_wave_d_ui_layout_self_check_and_contextual_legend() {
    ++g_groups;

    // 1. --ui-layout-self-check report & JSON determinism.
    const auto rep1 = captain::run_classic_ui_layout_self_check();
    const auto rep2 = captain::run_classic_ui_layout_self_check();
    CHECK(rep1.all_checks_passed &&
          rep1.resolution_count == 4u &&
          rep1.language_count == 3u &&
          rep1.layout_case_count == 36u &&
          rep1.cinema_case_count == 24u &&
          rep1.host_stage_case_count == 24u &&
          rep1.legend_case_count == 18u &&
          rep1.overlap_violation_count == 0u &&
          rep1.safe_area_violation_count == 0u &&
          rep1.rtl_mirror_violation_count == 0u &&
          rep1.missing_legend_count == 0u &&
          rep1.layout_digest != 0u &&
          rep1.layout_digest == rep2.layout_digest);

    const std::string json1 = captain::format_classic_ui_layout_self_check_json(rep1);
    const std::string json2 = captain::format_classic_ui_layout_self_check_json(rep2);
    CHECK(json1 == json2 &&
          captain::is_classic_json_object_balanced(json1) &&
          json1.find("\"schema\":\"captain.classic.ui_layout_self_check.v1\"") != std::string::npos &&
          json1.find("\"all_checks_passed\":true") != std::string::npos &&
          json1.find("\"resolution_count\":4") != std::string::npos &&
          json1.find("\"overlap_violation_count\":0") != std::string::npos);

    // 2. Host safe-stage metrics across 960x720, 1200x760, 1280x720, and 1920x1080 in LTR & RTL.
    constexpr std::array<std::pair<int, int>, 4> kRes{{
        {960, 720}, {1200, 760}, {1280, 720}, {1920, 1080}
    }};
    for (const auto& [w, h] : kRes) {
        const auto ltr = captain::compute_classic_host_safe_stage_metrics(w, h, false, true);
        const auto rtl = captain::compute_classic_host_safe_stage_metrics(w, h, true, true);
        CHECK(captain::classic_safe_area_rect_contains(ltr.safe_bounds, ltr.pitch_rect));
        CHECK(captain::classic_safe_area_rect_contains(ltr.safe_bounds, ltr.sidebar_rect));
        CHECK(captain::classic_safe_area_rect_contains(ltr.safe_bounds, ltr.footer_rect));
        CHECK(!captain::classic_safe_area_rects_overlap(ltr.pitch_rect, ltr.sidebar_rect));
        CHECK(!captain::classic_safe_area_rects_overlap(ltr.pitch_rect, ltr.footer_rect));
        CHECK(rtl.sidebar_rect.x < rtl.pitch_rect.x && ltr.pitch_rect.x < ltr.sidebar_rect.x);
    }

    // 3. Contextual Input Legend Strip across all 6 overlay contexts in EN / AR(RTL) / JA.
    constexpr std::array<captain::ClassicContextualLegendContext, 6> kContexts{{
        captain::ClassicContextualLegendContext::title,
        captain::ClassicContextualLegendContext::tactics,
        captain::ClassicContextualLegendContext::replay_theater,
        captain::ClassicContextualLegendContext::password,
        captain::ClassicContextualLegendContext::save_browser,
        captain::ClassicContextualLegendContext::pk_hud,
    }};
    for (const auto ctx : kContexts) {
        const auto en = captain::build_classic_contextual_legend_strip(ctx, captain::ClassicLanguage::english);
        const auto ar = captain::build_classic_contextual_legend_strip(ctx, captain::ClassicLanguage::arabic);
        const auto ja = captain::build_classic_contextual_legend_strip(ctx, captain::ClassicLanguage::japanese);
        const std::size_t expected_count = (ctx == captain::ClassicContextualLegendContext::title) ? 5u : 4u;
        CHECK(en.active_pill_count == expected_count &&
              ar.active_pill_count == expected_count &&
              ja.active_pill_count == expected_count);
        CHECK(!en.right_to_left && ar.right_to_left && !ja.right_to_left);
        for (std::size_t col = 0u; col < expected_count; ++col) {
            CHECK(!en.pills[col].key_tag.empty() && !en.pills[col].label.empty());
            CHECK(!ar.pills[col].key_tag.empty() && !ar.pills[col].label.empty());
            CHECK(!ja.pills[col].key_tag.empty() && !ja.pills[col].label.empty());
            CHECK(ar.pills[col].key_tag == en.pills[expected_count - 1u - col].key_tag);
            CHECK(ar.pills[col].formatted_text.find(L"\u202A[") != std::wstring::npos);
        }
    }

    // Save Browser Load vs Save primary flag parity in RTL (Save sits at col 2 RTL, Load at col 3 RTL).
    const auto sb_save_ar = captain::build_classic_contextual_legend_strip(
        captain::ClassicContextualLegendContext::save_browser, captain::ClassicLanguage::arabic, false);
    const auto sb_load_ar = captain::build_classic_contextual_legend_strip(
        captain::ClassicContextualLegendContext::save_browser, captain::ClassicLanguage::arabic, true);
    CHECK(sb_save_ar.pills[2].primary && !sb_save_ar.pills[3].primary);
    CHECK(sb_load_ar.pills[3].primary && !sb_load_ar.pills[2].primary);
}

} // namespace

int main() {
    try {
        test_aspect_mode_and_viewport();
        test_builtin_presets();
        test_parameter_validation_and_bounds();
        test_external_shader_path_security();
        test_json_serialization_and_parsing();
        test_malformed_json_and_manifest_rejection();
        test_shader_source_emitters();
        test_software_postprocess_and_present_frame();
        test_host_offline_extras();
        test_save_browser_8_slots_and_validation();
        test_post_match_campaign_summary_and_localized_slot_errors();
        test_replay_theater_and_keybind_help_overlays();
        test_keybind_rebinding_and_frontend_stage_selector();
        test_stats_drawer_and_keybind_gamepad_labels();
        test_mod_browser_and_tactics_formation_diagram();
        test_settings_card_audio_persistence_and_replay_clip_meta();
        test_duel_action_overlay_and_34stage_campaign_loop();
        test_block34_live_playtest_polish();
        test_block36_match_atmosphere_and_hud_polish();
        test_block38_cup_stepper_and_audio_mute_polish();
        test_block40_player_compare_and_hotkey_footer();
        test_block42_keybind_gamepad_strip();
        test_block44_rich_save_browser_cards();
        test_block46_rich_mod_browser_cards();
        test_block48_frontend_dashboard_polish();
        test_block50_password_overlay_polish();
        test_block52_set_piece_and_pk_shootout_hud();
        test_block54_special_move_guts_preview_and_cutscene_strip();
        test_block56_xp_progression_and_radar_polish();
        test_block58_match_stats_summary_and_rtl_badge();
        test_block60_substitution_and_bench_stamina_overlay();
        test_block62_tactics_formation_and_strategy_card();
        test_block64_lineup_scouting_overlay();
        test_block66_action_menu_clash_card();
        test_block68_penalty_shootout_card();
        test_block70_story_cutscene_vignette_card();
        test_block72_ergonomics_multipage_tactics_audio();
        test_block74_interactive_subs_and_post_match_flow();
        test_block76_halftime_briefing_and_audio_state_routing();
        test_block78_event_toasts_and_post_match_hints();
        test_block80_carrier_matchup_card_and_unified_toasts();
        test_block82_goal_log_and_replay_timeline();
        test_block84_synced_f1_keybinds_and_cup_ribbon();
        test_block86_scoreboard_period_tiebreaker_and_audio_cues();
        test_block88_campaign_stage_badge_and_restart_pills();
        test_block90_post_match_next_stage_teaser_and_mute_toolbar();
        test_block92_shot_accuracy_and_sub_freshness_tiers();
        test_block94_tactics_strategy_effect_and_pause_config_strip();
        test_block96_save_slot_badges_and_lineup_footer();
        test_block98_rival_intro_difficulty_effect_pill();
        test_block100_post_match_milestone_badges();
        test_duel_cutin_presenter_and_sfx();
        test_foundation_host_boss_moment_and_lockout();
        test_procedural_chiptune_synth_and_host_audio_engine();
        test_wave_b_duel_cutin_juice_tactical_cards_and_layout();
        test_wave_c_foundation_spotlight_shockwave_hotreload_and_profiler();
        test_wave_d_perf_hud_view_rect_and_trilingual();
        test_sprint3_wave_a_flash_pk_whistle_toolbar_and_mod_kit();
        test_sprint3_wave_b_shake_clamp_pk_hud_nudge_and_showcase_glsl();
        test_sprint3_wave_c_lighting_schedule_zoom_framing_and_swatch();
        test_sprint3_wave_d_camera_director_and_replay_fx_pins();
        test_sprint4_wave_a_audio_ducking_and_boss_carrier_halo();
        test_sprint4_wave_b_chromatic_emitters_and_duck_bar();
        test_sprint4_wave_c_balanced_lighting_wireframes_and_hud_badge();
        test_sprint4_wave_d_pitch_clip_and_weather_zone_telemetry();
        test_sprint5_wave_a_kit_tactics_links_and_contrast();
        test_sprint5_wave_b_p99_tension_perf_hud_and_modal_layer();
        test_sprint5_wave_c_cutin_audio_pulse_and_tactics_stats_nudge();
        test_sprint5_wave_d_audio_mixer_decor_and_save_browser_header_stats();
        test_sprint6_wave_a_f3_render_layer_mask_and_clutch_boss();
        test_sprint6_wave_b_toast_separation_whistle_stats_and_result_badges();
        test_sprint6_wave_c_stage_select_and_rival_intro_swatches();
        test_sprint6_wave_d_replay_scrubber_password_and_mod_pill();
        test_sprint7_wave_a_mod_browser_audio_and_shader_cycle();
        test_sprint7_wave_b_structured_f1_controls_card();
        test_sprint7_wave_c_cutin_banner_and_keeper_dive_telemetry();
        test_sprint7_wave_d_pk_shootout_card_and_keeper_headline_dedup();
        test_sprint8_wave_a_action_menu_and_special_picker_sidebar();
        test_sprint8_wave_b_set_piece_and_boundary_restart_hud();
        test_sprint8_wave_c_pause_menu_overlay_and_summary_pills();
        test_sprint8_wave_d_story_intermission_and_campaign_actions();
        test_sprint9_wave_a_tactics_formation_and_subs_drawer();
        test_sprint9_wave_b_result_scoreboard_and_xp_actions();
        test_sprint9_wave_c_title_mode_selector_and_pills();
        test_sprint9_wave_d_replay_scrubber_and_save_browser_actions();
        test_sprint10_wave_a_live_hud_carrier_and_toast_stack();
        test_sprint10_wave_b_duel_clash_and_keeper_reaction();
        test_sprint10_wave_c_widescreen_geometry_and_legend();
        test_sprint10_wave_d_settings_and_controls_decor();
        test_sprint11_wave_a_campaign_bracket_decor();
        test_sprint11_wave_b_codex_decor();
        test_sprint11_wave_c_widescreen_side_rail_decor();
        test_sprint11_wave_d_period_banner_decor();
        test_sprint12_wave_a_kickoff_decor();
        test_sprint12_wave_b_penalty_scoreboard_decor();
        test_ct2_cinematic_poc_wave1();
        test_sprint12_wave_c_fx_tick_animation_audio_and_camera();
        test_sprint16_wave_a_campaign_replay_password_and_pause_parity();
        test_sprint16_wave_b_keybind_tactics_and_self_check_all();
        test_sprint16_wave_c_dub_self_check_pk_turn_and_save_delete();
        test_sprint16_wave_d_ui_layout_self_check_and_contextual_legend();
    } catch (const std::exception& err) {
        std::cerr << "EXCEPTION: " << err.what() << "\n";
        return 1;
    }

    std::cout << "classic_agy_shader_presets_tests: PASS ("
              << g_groups << " test groups, "
              << g_assertions << " assertions)\n";
    return 0;
}
