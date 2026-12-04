#include "captain/classic_agy_mod_manifest.hpp"
#include "../src/classic_host_mods.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace captain::agy;
std::size_t checks = 0;
std::size_t groups = 0;
#define CHECK(expr) do { ++checks; if (!(expr)) { \
    std::cerr << "FAIL line " << __LINE__ << ": " << #expr << '\n'; \
    std::exit(EXIT_FAILURE); } } while (false)
#define RUN(fn) do { fn(); ++groups; } while (false)

ModPackManifest sample(std::string id = "sample.enhancement") {
    ModPackManifest m;
    m.pack_id = std::move(id);
    m.version = {1u, 2u, 3u};
    m.title = {"Training", u8"تدريب", u8"練習"};
    m.description.en = "Fresh text\n\"quoted\" \\ test";
    m.author = "Sample authors";
    m.license = "MIT";
    m.layers.rules_path = "rules/sample.json";
    return m;
}

void versions() {
    std::string error = "stale";
    SemanticVersion v{};
    CHECK(parse_semantic_version("1.2.3", v, error));
    CHECK(error.empty());
    CHECK(v.to_string() == "1.2.3");
    CHECK((v == SemanticVersion{1u, 2u, 3u}));
    CHECK((v != SemanticVersion{1u, 2u, 4u}));
    CHECK((v < SemanticVersion{1u, 3u, 0u}));
    CHECK((v <= SemanticVersion{1u, 2u, 3u}));
    CHECK((v > SemanticVersion{0u, 99u, 99u}));
    CHECK((v >= SemanticVersion{1u, 2u, 3u}));
    CHECK(parse_semantic_version("4294967295.0.4294967295", v, error));
    for (const auto* bad : {"", "1", "1.0", "1.2.3.4", "01.2.3", "1.02.3", "1.2.03", "-1.2.3", "+1.2.3", "1.2.3-beta", "1.2.3+meta", " 1.2.3", "1.2.3 ", "1..3", "4294967296.0.0", "1.a.0"}) {
        const auto before = v;
        CHECK(!parse_semantic_version(bad, v, error));
        CHECK(v == before);
        CHECK(!error.empty());
    }
    CHECK(parse_semantic_version("0.0.0", v, error));
    CHECK(error.empty());
}

void text_and_layers() {
    const auto m = sample();
    CHECK(m.title.has_any());
    CHECK(m.title.pick("ar-SA") == u8"تدريب");
    CHECK(m.title.pick("JA_jp") == u8"練習");
    CHECK(m.title.pick("xx") == "Training");
    CHECK(TrilingualText::is_rtl_language("AR-sa"));
    CHECK(!TrilingualText::is_rtl_language("arbitrary"));
    CHECK(!TrilingualText::is_rtl_language("ja"));
    TrilingualText fallback{"", u8"مرحبا", ""};
    CHECK(fallback.pick("en") == u8"مرحبا");
    fallback.ar.clear();
    CHECK(!fallback.has_any());
    CHECK(fallback.pick("ar").empty());
    ModAssetLayers layers;
    for (std::size_t i = 0; i < kAssetLayerCount; ++i) {
        const auto kind = static_cast<AssetLayerKind>(i);
        CHECK(!asset_layer_name(kind).empty());
        layers.set_path(kind, std::string(asset_layer_name(kind)) + ".json");
        CHECK(layers.path_for(kind) == std::string(asset_layer_name(kind)) + ".json");
    }
    CHECK(layers.declared_paths().size() == kAssetLayerCount);
    CHECK(layers == layers);
    CHECK(layers != ModAssetLayers{});
    const auto invalid = static_cast<AssetLayerKind>(255u);
    CHECK(asset_layer_name(invalid).empty());
    CHECK(layers.path_for(invalid).empty());
    const auto before = layers;
    layers.set_path(invalid, "ignored");
    CHECK(layers == before);
}

void paths_and_ids() {
    std::string error;
    for (const auto* id : {"a", "pack-1", "a.b_c-2"}) CHECK(validate_pack_id(id, error));
    for (const auto& id : std::vector<std::string>{"", "Upper", ".pack", "pack.", "a/b", "a:b", "a b", "a..b", std::string(65u, 'a')}) {
        CHECK(!validate_pack_id(id, error)); CHECK(!error.empty());
    }
    for (const auto* path : {"rules.json", "dir/my rules.json", u8"حزمة/نص.json", "a..b/file.json"}) {
        CHECK(validate_relative_mod_path(path, false, error)); CHECK(error.empty());
    }
    CHECK(validate_relative_mod_path("dir\\rules.json", true, error));
    CHECK(!validate_relative_mod_path("dir\\rules.json", false, error));
    const std::vector<std::string> bad{
        "", "/abs.json", "\\abs.json", "C:/x.json", "C:x.json", "//host/share", "\\\\host\\share",
        "../x", "a/../x", "a\\..\\x", "./x", "a/./x", "a//x", "a/", "a\\", "a:b", "a%2fb",
        "https://x", "a?b", "a*b", "a\"b", "a<b", "a>b", "a|b", "a\nb", "a\tb",
        "dir /x", "dir./x", "file.json ", "file.json.", "CON", "aux.json", "dir/COM1.txt",
        "lpt9.json", "NUL.anything", "NUL .json", "COM1 .txt", "aux .json", u8"COM¹.txt", "conin$.json", "conout$.json", std::string("x\0.json", 7u),
        std::string("a\x7f.json"), std::string("bad\xc0\xaf.json"), std::string(261u, 'a')};
    for (const auto& path : bad) {
        CHECK(!validate_relative_mod_path(path, true, error)); CHECK(!error.empty());
    }
}

void extension_safety() {
    const std::vector<std::string> extensions{
        "nes", "fds", "unf", "unif", "sfc", "smc", "gb", "gbc", "gba", "n64", "z64", "v64",
        "iso", "bin", "cue", "chd", "img", "rom", "ips", "bps", "ups", "xdelta", "patch",
        "sav", "srm", "state", "state108", "ram", "dump", "dmp", "pack", "pak", "zip", "7z",
        "exe", "dll", "com", "bat", "cmd", "ps1", "sh", "so", "dylib", "o", "obj", "lib",
        "a", "pdb", "msi", "scr", "jar", "wasm", "pyc", "dat", "chr", "prg", "nsf", "nsfe", "sram", "mem"};
    for (const auto& ext : extensions) {
        CHECK(is_forbidden_pack_extension("asset." + ext));
        CHECK(is_forbidden_pack_extension("asset." + ext + ".json"));
    }
    CHECK(is_forbidden_pack_extension("DIR/ROM.NES"));
    CHECK(is_forbidden_pack_extension("x.State108"));
    CHECK(is_forbidden_pack_extension("x.nes "));
    CHECK(is_forbidden_pack_extension("x.nes."));
    CHECK(!is_forbidden_pack_extension("nes-dir/title.json"));
    for (const auto* path : {"manifest.json", "text.txt", "README.md", "LICENSE", "verify_kit.py", "art.png", "song.ogg", "effect.glsl", "effect.hlsl"}) CHECK(!is_forbidden_pack_extension(path));
    CHECK(validate_pack_file_list({"manifest.json", "LICENSE"}).passed);
    const auto report = validate_pack_file_list({"good.json", "../bad.json", "dump.NES", "a.dll.json"});
    CHECK(!report.passed);
    CHECK(report.violations.size() == 3u);
    for (const auto& violation : report.violations) CHECK(!violation.reason.empty());
}

void manifest_validation() {
    std::string error = "old";
    const auto good = sample();
    CHECK(validate_manifest(good, error)); CHECK(error.empty());
    std::vector<ModPackManifest> bad;
    auto m = good; m.pack_id = "Bad"; bad.push_back(m);
    m = good; m.title = {}; bad.push_back(m);
    m = good; m.author = " "; bad.push_back(m);
    m = good; m.license.clear(); bad.push_back(m);
    m = good; m.target_engine_api = {2u, 0u, 0u}; bad.push_back(m);
    m = good; m.target_engine_api = {1u, 0u, 1u}; bad.push_back(m);
    m = good; m.target_engine_api = {0u, 9u, 0u}; bad.push_back(m);
    m = good; m.layers.rules_path = "../rules.json"; bad.push_back(m);
    m = good; m.layers.rules_path = "rom.nes"; bad.push_back(m);
    m = good; m.layers.rules_path = "dir\\rules.json"; bad.push_back(m);
    m = good; m.title.ar = std::string("\xed\xa0\x80"); bad.push_back(m);
    m = good; m.description.ja = std::string("x\0y", 3u); bad.push_back(m);
    m = good; m.author.assign(65537u, 'a'); bad.push_back(m);
    for (const auto& invalid : bad) {
        CHECK(!validate_manifest(invalid, error)); CHECK(!error.empty());
        bool threw = false;
        try { static_cast<void>(serialize_manifest_json(invalid)); }
        catch (const std::invalid_argument&) { threw = true; }
        CHECK(threw);
    }
    m = good; m.layers = {};
    CHECK(validate_manifest(m, error));
}

void json_roundtrip_and_rejection() {
    const auto good = sample();
    const auto json = serialize_manifest_json(good);
    ModPackManifest out{};
    std::string error = "stale";
    CHECK(parse_manifest_json(json, out, error)); CHECK(error.empty());
    CHECK(out == good); CHECK(serialize_manifest_json(out) == json);
    const std::string minimal = R"({"schema_version":1,"pack_id":"minimal","version":"0.0.0","title":{"en":"Hello"},"author":"A","license":"MIT","target_engine_api":"1.0.0","layers":{}})";
    CHECK(parse_manifest_json(minimal, out, error));
    CHECK(out.description == TrilingualText{});
    auto escaped = minimal;
    escaped.replace(escaped.find("Hello"), 5u, R"(\u0645\u0631\u062d\u0628\u0627 \uD83D\uDE80)");
    CHECK(parse_manifest_json(escaped, out, error)); CHECK(out.title.en == u8"مرحبا 🚀");
    const auto reject = [&](const std::string& invalid) {
        out = good;
        CHECK(!parse_manifest_json(invalid, out, error)); CHECK(!error.empty()); CHECK(out == good);
    };
    for (const auto* invalid : {"", "[]", "null", "{}", "{", "{\"schema_version\":1,}", "{\"schema_version\":01}", "{\"schema_version\":1.0}"}) reject(invalid);
    for (const auto* field : {"schema_version", "pack_id", "version", "title", "author", "license", "target_engine_api", "layers"}) {
        auto missing = minimal;
        const auto start = missing.find(std::string("\"") + field + "\":");
        const auto end = missing.find(',', start);
        if (std::string(field) == "layers") missing.erase(start - 1u, missing.size() - start);
        else missing.erase(start, end - start + 1u);
        reject(missing);
    }
    for (const auto* addition : {R"("unknown":"x",)", R"("pack_id":"other",)", R"("schema_version":1,)"}) reject("{" + std::string(addition) + minimal.substr(1u));
    for (const auto* replacement : {R"({"en":"a","en":"b"})", R"({"xx":"x"})", R"({"en":1})", R"({})", R"("Hello")", R"(null)"}) {
        auto bad = minimal; bad.replace(bad.find(R"({"en":"Hello"})"), 14u, replacement); reject(bad);
    }
    for (const auto* replacement : {"2", "0", "-1", "true", "1e0", "4294967296", "\"1\""}) {
        auto bad = minimal; bad.replace(bad.find(":1"), 2u, ":" + std::string(replacement)); reject(bad);
    }
    for (const auto* replacement : {R"({"rules":"../x"})", R"({"rules":"x.NES"})", R"({"rules":""})", R"({"other":"a.json"})", R"({"rules":"a.json","rules":"b.json"})", R"({"rules":false})"}) {
        auto bad = minimal; bad.replace(bad.rfind("{}"), 2u, replacement); reject(bad);
    }
    for (const auto* text : {R"(\uD800)", R"(\uDC00)", R"(\uD800\u0041)", R"(\u0000)", R"(\x41)", "bad\ntext", "\xc0\xaf", "\xf4\x90\x80\x80"}) {
        auto bad = minimal; bad.replace(bad.find("Hello"), 5u, text); reject(bad);
    }
    reject(minimal + " false"); reject(std::string(4u * 1024u * 1024u + 1u, ' '));
    auto bad = minimal; bad.replace(bad.find("Hello"), 5u, std::string(65537u, 'x')); reject(bad);
    bad = minimal; bad.insert(1u, R"("deep":{"a":{"a":{"a":{"a":{"a":{"a":{"a":{"a":{}}}}}}}}},)"); reject(bad);
}

void overlays_and_restoration() {
    ModOverlayManager manager;
    std::string error;
    CHECK(manager.is_pure_classic()); CHECK(manager.compute_stack_fingerprint() == pure_classic_stack_fingerprint());
    CHECK(!manager.resolve_layer(AssetLayerKind::rules).overridden);
    auto base = sample("base"); base.layers.dialogue_path = "base-dialogue.json";
    auto high = sample("high"); high.layers.rules_path = "high-rules.json";
    auto tie = sample("tie"); tie.layers.rules_path = "tie-rules.json";
    CHECK(manager.mount_pack(base, -10, true, error));
    const auto base_hash = manager.compute_stack_fingerprint();
    CHECK(manager.mount_pack(high, 100, true, error)); CHECK(manager.mount_pack(tie, 100, true, error));
    CHECK(manager.mounted_count() == 3u); CHECK(manager.active_count() == 3u);
    CHECK(manager.resolve_layer(AssetLayerKind::rules).pack_id == "tie");
    CHECK(manager.resolve_layer(AssetLayerKind::dialogue).pack_id == "base");
    CHECK(manager.resolve_layer(AssetLayerKind::rules).relative_path == "tie-rules.json");
    CHECK(manager.resolve_layer(AssetLayerKind::rules).priority == 100);
    CHECK(manager.list_mounted().front().manifest.pack_id == "tie");
    CHECK(manager.unmount_pack("tie", error)); CHECK(manager.resolve_layer(AssetLayerKind::rules).pack_id == "high");
    CHECK(manager.set_pack_enabled("high", false, error)); CHECK(manager.active_count() == 1u);
    CHECK(manager.compute_stack_fingerprint() == base_hash);
    CHECK(manager.set_pack_enabled("high", true, error)); CHECK(manager.set_pack_priority("base", 101, error));
    CHECK(manager.resolve_layer(AssetLayerKind::rules).pack_id == "base");
    CHECK(manager.set_pack_priority("base", -10, error)); CHECK(manager.resolve_layer(AssetLayerKind::rules).pack_id == "high");
    CHECK(manager.unmount_pack("high", error)); CHECK(manager.compute_stack_fingerprint() == base_hash);
    CHECK(manager.unmount_pack("base", error)); CHECK(manager.is_pure_classic());
    CHECK(manager.compute_stack_fingerprint() == pure_classic_stack_fingerprint());
    CHECK(!manager.resolve_layer(static_cast<AssetLayerKind>(255u)).overridden);
    CHECK(manager.mount_pack(base, 0, false, error)); CHECK(manager.is_pure_classic()); CHECK(manager.has_pack("base"));
    CHECK(manager.list_mounted().size() == 1u);
    manager.unmount_all(); CHECK(manager.mounted_count() == 0u);
    CHECK(manager.mount_pack(base, 0, true, error)); CHECK(manager.list_mounted().front().mount_sequence == 1u);
}

void overlay_atomic_errors() {
    ModOverlayManager manager;
    std::string error;
    const auto m = sample();
    CHECK(manager.mount_pack(m, 0, true, error));
    const auto hash = manager.compute_stack_fingerprint();
    CHECK(!manager.mount_pack(m, 99, false, error)); CHECK(!error.empty());
    auto invalid = m; invalid.pack_id = "../bad";
    CHECK(!manager.mount_pack(invalid, 99, true, error)); CHECK(!manager.unmount_pack("missing", error));
    CHECK(!manager.set_pack_enabled("missing", false, error)); CHECK(!manager.set_pack_priority("missing", 0, error));
    CHECK(manager.mounted_count() == 1u); CHECK(manager.compute_stack_fingerprint() == hash);
    CHECK(manager.set_pack_enabled(m.pack_id, true, error)); CHECK(error.empty());
    auto copy = manager.list_mounted(); copy.front().manifest.layers.rules_path = "different.json";
    CHECK(manager.compute_stack_fingerprint() == hash);
}

void fingerprint_contract() {
    CHECK(pure_classic_stack_fingerprint() == 14695981039346656037ull);
    std::string error;
    const auto a = sample("a"); const auto b = sample("b");
    ModOverlayManager golden;
    CHECK(golden.mount_pack(a, 1, true, error));
    // Independent Python struct.pack LE/UTF-8 reference: 242 canonical bytes.
    CHECK(golden.compute_stack_fingerprint() == 14107039313451312892ull);
    ModOverlayManager first, second;
    CHECK(first.mount_pack(a, 1, true, error)); CHECK(first.mount_pack(b, 2, true, error));
    CHECK(second.mount_pack(b, 2, true, error)); CHECK(second.mount_pack(a, 1, true, error));
    CHECK(first.compute_stack_fingerprint() == second.compute_stack_fingerprint());
    const auto original = first.compute_stack_fingerprint();
    CHECK(first.mount_pack(sample("disabled"), 999, false, error)); CHECK(first.compute_stack_fingerprint() == original);
    CHECK(first.set_pack_enabled("disabled", true, error)); CHECK(first.compute_stack_fingerprint() != original);
    CHECK(first.unmount_pack("disabled", error)); CHECK(first.compute_stack_fingerprint() == original);
    CHECK(second.set_pack_priority("a", 2, error)); CHECK(second.compute_stack_fingerprint() != original);
    CHECK(second.resolve_layer(AssetLayerKind::rules).pack_id == "a");
    CHECK(second.unmount_pack("a", error)); CHECK(second.mount_pack(a, 2, true, error));
    CHECK(second.resolve_layer(AssetLayerKind::rules).pack_id == "a");
    for (int field = 0; field < 16; ++field) {
        auto changed = a;
        switch (field) {
        case 0: changed.version.patch++; break;
        case 1: changed.title.en += "!"; break;
        case 2: changed.title.ar += "!"; break;
        case 3: changed.title.ja += "!"; break;
        case 4: changed.description.en += "!"; break;
        case 5: changed.description.ar += "!"; break;
        case 6: changed.description.ja += "!"; break;
        case 7: changed.author += "!"; break;
        case 8: changed.license += "!"; break;
        default: changed.layers.set_path(static_cast<AssetLayerKind>(field - 9), "changed.json"); break;
        }
        ModOverlayManager baseline, altered;
        CHECK(baseline.mount_pack(a, 1, true, error)); CHECK(altered.mount_pack(changed, 1, true, error));
        CHECK(baseline.compute_stack_fingerprint() != altered.compute_stack_fingerprint());
    }
    ModOverlayManager boundary;
    CHECK(boundary.mount_pack(a, (std::numeric_limits<std::int32_t>::min)(), true, error));
    CHECK(boundary.mount_pack(b, (std::numeric_limits<std::int32_t>::max)(), true, error));
    CHECK(boundary.resolve_layer(AssetLayerKind::rules).pack_id == "b");
}

void json_boundaries() {
    const auto good = sample();
    const auto json = serialize_manifest_json(good);
    std::string error;
    for (std::size_t length = 0u; length < json.size(); ++length) {
        auto output = good;
        CHECK(!parse_manifest_json(std::string_view(json).substr(0u, length), output, error));
        CHECK(output == good);
    }
    auto duplicate = json;
    duplicate.insert(1u, R"("p\u0061ck_id":"other",)");
    auto output = good;
    CHECK(!parse_manifest_json(duplicate, output, error)); CHECK(output == good);
    const auto surrounded = " \r\n\t" + json + "\n\t ";
    CHECK(parse_manifest_json(surrounded, output, error)); CHECK(output == good);
    const std::string replaced = "{\"schema_version\":1,\"pack_id\":\"order\",\"layers\":{},\"license\":\"MIT\",\"author\":\"A\",\"title\":{\"ja\":\"x\",\"ar\":\"y\",\"en\":\"z\"},\"target_engine_api\":\"1.0.0\",\"version\":\"1.0.0\"}";
    CHECK(parse_manifest_json(replaced, output, error));
    const auto canonical = serialize_manifest_json(output);
    CHECK(parse_manifest_json(canonical, output, error)); CHECK(serialize_manifest_json(output) == canonical);
}

void kit_manifest(const char* path) {
    std::ifstream stream(path, std::ios::binary); CHECK(stream.good());
    const std::string json{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    ModPackManifest manifest;
    std::string error;
    CHECK(parse_manifest_json(json, manifest, error)); CHECK(manifest.license == "MIT");
    CHECK(!manifest.title.en.empty() && !manifest.title.ar.empty() && !manifest.title.ja.empty());
    CHECK(manifest.layers.declared_paths().size() == 3u);
    ModOverlayManager manager;
    CHECK(manager.mount_pack(manifest, 10, true, error));
    CHECK(manager.resolve_layer(AssetLayerKind::rules).relative_path == "sample_rules.json");
    CHECK(manager.resolve_layer(AssetLayerKind::dialogue).relative_path == "sample_dialogue.json");
    CHECK(manager.resolve_layer(AssetLayerKind::shader).relative_path == "sample_shader.json");
    CHECK(manager.unmount_pack(manifest.pack_id, error)); CHECK(manager.is_pure_classic());
}

void host_mod_manager_integration() {
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / "cmj_host_mod_manager_test";
    fs::remove_all(dir);
    fs::create_directories(dir);

    {
        std::ofstream f(dir / "manifest.json", std::ios::binary);
        f << R"({
  "schema_version": 1,
  "pack_id": "test.arabic.kit",
  "version": "1.0.0",
  "title": {"en": "Test Kit", "ar": "حزمة تجربة", "ja": "テスト"},
  "author": "Antigravity",
  "license": "MIT",
  "target_engine_api": "1.0.0",
  "layers": {
    "roster": "roster.json",
    "shader": "shader.json"
  }
})";
    }
    {
        std::ofstream f(dir / "roster.json", std::ios::binary);
        f << R"({
  "schema_version": 1,
  "mod_id": "test_arabic_kit",
  "version": "1.0.0",
  "title": {"en": "Test Roster", "ar": "تشكيلة", "ja": "名簿"},
  "author": "Antigravity",
  "target_mode": "classic_override",
  "players": [
    {
      "actor_id": 32,
      "display_name": {"en": "Jun Misugi Custom", "ar": "مازن المخصص", "ja": "三杉淳"},
      "base_guts": 100
    }
  ]
})";
    }
    {
        std::ofstream f(dir / "shader.json", std::ios::binary);
        f << R"({"id": "ntsc_warm", "warmth": 0.4})";
    }

    captain::ClassicHostStoryController story{};
    captain::ClassicAudioMixer audio{};
    captain::ClassicHostOfflineExtras extras{};
    std::optional<captain::ClassicSpritePackRenderer> sprites{};
    captain::ClassicHostModManager host_mods{};
    host_mods.load_mod_pack(dir, story, audio, extras, sprites);

    CHECK(host_mods.has_mod());
    CHECK(host_mods.manifest().pack_id == "test.arabic.kit");
    CHECK(extras.shader().id == captain::ClassicShaderPresetId::ntsc_warm);
    const auto* ar_names = host_mods.name_overrides(captain::ClassicLanguage::arabic);
    CHECK(ar_names != nullptr);
    const auto custom_ar = captain::classic_player_type_name(32u, captain::ClassicLanguage::arabic, ar_names);
    CHECK(custom_ar == L"\u0645\u0627\u0632\u0646 \u0627\u0644\u0645\u062E\u0635\u0635");
    CHECK(host_mods.active_mod_title(captain::ClassicLanguage::arabic) == L"\u062D\u0632\u0645\u0629 \u062A\u062C\u0631\u0628\u0629");

    fs::remove_all(dir);
}
} // namespace

int main(int argc, char** argv) {
    RUN(versions); RUN(text_and_layers); RUN(paths_and_ids); RUN(extension_safety);
    RUN(manifest_validation); RUN(json_roundtrip_and_rejection); RUN(overlays_and_restoration);
    RUN(overlay_atomic_errors); RUN(fingerprint_contract); RUN(json_boundaries);
    RUN(host_mod_manager_integration);
    if (argc == 2) { kit_manifest(argv[1]); ++groups; }
    else CHECK(argc == 1);
    std::cout << "PASS: " << groups << " groups, " << checks << " checks\n";
    return EXIT_SUCCESS;
}
