#include "captain/classic_agy_character_assets.hpp"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace captain::agy;
std::size_t assertions = 0;

void check(bool condition, const char* expression, int line) {
    if (!condition) {
        throw std::runtime_error("line " + std::to_string(line) + ": " + expression);
    }
    ++assertions;
}
#define CHECK(...) check((__VA_ARGS__), #__VA_ARGS__, __LINE__)

template <typename Function>
void rejects(Function function) {
    bool rejected = false;
    try { function(); } catch (const std::invalid_argument&) { rejected = true; }
    CHECK(rejected);
}

CharacterAssetProfile base_profile(CharacterId id = 0) {
    CharacterAssetProfile p;
    p.character_id = id;
    p.names = {"Classic", u8"كلاسيكي", u8"クラシック"};
    p.kit_palette = {{"jersey", 0x112233FFu}, {"shorts", 0x223344FFu}};
    p.field_clips[FieldAnimation::idle] = {{"field/idle0.png", "field/idle1.png"}, 3, true};
    p.field_clips[FieldAnimation::run] = {{"field/run.png"}, 2, true};
    p.portraits = {{PortraitExpression::neutral, "portraits/neutral.png"},
                   {PortraitExpression::determined, "portraits/determined.png"}};
    p.cinema_layers = {{"background", "cinema/sky.png"}, {"face", "cinema/face.png"}};
    p.special_moves[7] = {"moves/shot.png", "audio/shot.wav", "music/shot.ogg"};
    return p;
}

void animation_boundaries() {
    const CharacterAnimationClip looping{{"a.png", "b.png", "c.png"}, 4, true};
    struct Case { std::uint64_t tick; std::size_t index; };
    const std::vector<Case> cases = {{0, 0}, {3, 0}, {4, 1}, {7, 1}, {8, 2},
                                    {11, 2}, {12, 0}, {16, 1}, {100, 1},
                                    {std::numeric_limits<std::uint64_t>::max(), 0}};
    for (const auto& c : cases) {
        const auto sample = evaluate_character_animation_clip(looping, c.tick);
        CHECK(sample.frame_index == c.index);
        CHECK(sample.frame == looping.frames[c.index]);
        CHECK(!sample.finished);
    }
    auto single = looping;
    single.loop = false;
    for (const auto& c : cases) {
        const auto sample = evaluate_character_animation_clip(single, c.tick);
        CHECK(sample.frame_index == (c.tick >= 8 ? 2 : c.index));
        CHECK(sample.finished == (c.tick >= 12));
    }
    const CharacterAnimationClip one{{"only.png"}, 1, false};
    CHECK(!evaluate_character_animation_clip(one, 0).finished);
    CHECK(evaluate_character_animation_clip(one, 1).finished);
    CHECK(evaluate_character_animation_clip(one, UINT64_MAX).frame == "only.png");
    const CharacterAnimationClip wide{{"a.png", "b.png", "c.png"}, UINT32_MAX, true};
    CHECK(evaluate_character_animation_clip(wide, 4294967294ULL).frame_index == 0);
    CHECK(evaluate_character_animation_clip(wide, 4294967295ULL).frame_index == 1);
    CHECK(evaluate_character_animation_clip(wide, UINT64_MAX).frame_index == 2);
    rejects([] { (void)evaluate_character_animation_clip({}, 0); });
    rejects([] { (void)evaluate_character_animation_clip({{"a.png"}, 0, true}, 0); });
    rejects([] { (void)evaluate_character_animation_clip({{"../a.png"}, 1, true}, 0); });
}

void layering_and_snapshot_ownership() {
    auto base = base_profile();
    auto profile = CharacterAssetProfile{};
    profile.character_id = 255;
    profile.names.en = "Profile";
    profile.kit_palette["jersey"] = 0x334455FFu;
    profile.field_clips[FieldAnimation::run] = {{"profile/run0.png", "profile/run1.png"}, 5, false};
    profile.portraits[PortraitExpression::shocked] = "profile/shocked.png";
    profile.cinema_layers["face"] = "profile/face.png";
    profile.special_moves[7].visual = "profile/shot.png";
    auto pack = CharacterAssetProfile{};
    pack.character_id = 255;
    pack.names.ar = u8"ماجد";
    pack.kit_palette["jersey"] = 0; // Transparent black is present, not missing.
    pack.portraits[PortraitExpression::neutral] = "pack/neutral.png";
    pack.cinema_layers["foreground"] = "pack/foreground.png";
    pack.special_moves[7].sfx = "pack/shot.wav";
    const CharacterAssetResolver resolver(base, {{profile}}, {{pack}});
    base.names.ja = "mutated";
    profile.names.en = "mutated";
    pack.special_moves[7].sfx = "mutated.wav";
    auto resolved = resolver.resolve(255);
    CHECK(resolved.character_id == 255);
    CHECK(resolved.names.en == "Profile");
    CHECK(resolved.names.ar == u8"ماجد");
    CHECK(resolved.names.ja == u8"クラシック");
    CHECK(resolved.kit_palette.at("jersey") == 0);
    CHECK(resolved.kit_palette.at("shorts") == 0x223344FFu);
    CHECK(resolved.field_clips.at(FieldAnimation::idle).frames[0] == "field/idle0.png");
    CHECK(resolved.field_clips.at(FieldAnimation::run).frame_ticks == 5);
    CHECK(!resolved.field_clips.at(FieldAnimation::run).loop);
    CHECK(resolver.resolve_portrait(255, PortraitExpression::determined) == "portraits/determined.png");
    CHECK(resolver.resolve_portrait(255, PortraitExpression::shocked) == "profile/shocked.png");
    CHECK(resolver.resolve_portrait(255, PortraitExpression::smiling) == "pack/neutral.png");
    CHECK(resolver.resolve_cinema_layer(255, "background") == "cinema/sky.png");
    CHECK(resolver.resolve_cinema_layer(255, "face") == "profile/face.png");
    CHECK(resolver.resolve_cinema_layer(255, "foreground") == "pack/foreground.png");
    CHECK(!resolver.resolve_cinema_layer(255, "absent"));
    const auto move = resolver.resolve_special_move(255, 7);
    CHECK(move.visual == "profile/shot.png");
    CHECK(move.sfx == "pack/shot.wav");
    CHECK(move.bgm == "music/shot.ogg");
    CHECK(!resolver.resolve_special_move(255, 8).visual);
    CHECK(resolver.resolve(254).names.en == "Classic");
    CHECK(resolver.resolve(UINT32_MAX).field_clips.at(FieldAnimation::run).frames[0] == "field/run.png");
    resolved.names.en = "external edit";
    CHECK(resolver.resolve(255).names.en == "Profile");
    auto top = CharacterAssetProfile{};
    top.character_id = 255;
    top.names.en = "Pack";
    top.field_clips[FieldAnimation::run] = {{"pack/run.png"}, 1, true};
    top.portraits[PortraitExpression::shocked] = "pack/shocked.png";
    top.cinema_layers["face"] = "pack/face.png";
    top.special_moves[7] = {"pack/shot.png", "pack/shot.wav", "pack/shot.ogg"};
    const CharacterAssetResolver highest(base_profile(), {{profile}}, {{top}});
    CHECK(highest.resolve(255).names.en == "Pack");
    CHECK(highest.resolve(255).field_clips.at(FieldAnimation::run).frames.size() == 1);
    CHECK(highest.resolve_portrait(255, PortraitExpression::shocked) == "pack/shocked.png");
    CHECK(highest.resolve_cinema_layer(255, "face") == "pack/face.png");
    CHECK(highest.resolve_special_move(255, 7).bgm == "pack/shot.ogg");
}

void all_ids_actions_and_expressions() {
    CharacterAssetCatalog catalog;
    for (CharacterId id = 0; id <= 255; ++id) {
        CharacterAssetProfile p;
        p.character_id = id;
        p.names.en = "Actor " + std::to_string(id);
        catalog.characters.push_back(p);
    }
    auto custom = base_profile(256);
    custom.names.en = "New character";
    for (unsigned i = 0; i < 10; ++i) {
        custom.field_clips[static_cast<FieldAnimation>(i)] = {{"custom/0.png", "custom/1.png"}, 2, true};
    }
    for (unsigned i = 0; i < 6; ++i) {
        custom.portraits[static_cast<PortraitExpression>(i)] = "portrait/" + std::to_string(i) + ".png";
    }
    catalog.characters.push_back(custom);
    catalog.characters.push_back(base_profile(UINT32_MAX));
    catalog = parse_character_asset_catalog_json(serialize_character_asset_catalog_json(catalog));
    const CharacterAssetResolver resolver({}, catalog);
    for (CharacterId id = 0; id <= 255; ++id) {
        CHECK(resolver.resolve(id).names.en == "Actor " + std::to_string(id));
    }
    CHECK(resolver.resolve(256).names.en == "New character");
    CHECK(resolver.resolve(UINT32_MAX).character_id == UINT32_MAX);
    const CharacterAnimationController controller(resolver);
    for (unsigned i = 0; i < 10; ++i) {
        CHECK(controller.at_tick(256, static_cast<FieldAnimation>(i), 2)->frame == "custom/1.png");
        CHECK(controller.at_tick(256, static_cast<FieldAnimation>(i), 0)->frame == "custom/0.png");
    }
    CHECK(!controller.at_tick(1, FieldAnimation::run, 0));
    for (unsigned i = 0; i < 6; ++i) {
        CHECK(resolver.resolve_portrait(256, static_cast<PortraitExpression>(i)) ==
              "portrait/" + std::to_string(i) + ".png");
    }
    CHECK(!resolver.resolve_portrait(1, PortraitExpression::neutral));
    CHECK(custom.display_name(CharacterLanguage::ar).right_to_left);
    CHECK(custom.display_name(CharacterLanguage::ar).text == u8"كلاسيكي");
    CHECK(!custom.display_name(CharacterLanguage::en).right_to_left);
    CHECK(custom.display_name(CharacterLanguage::en).text == "New character");
    CHECK(!custom.display_name(CharacterLanguage::ja).right_to_left);
    CHECK(custom.display_name(CharacterLanguage::ja).text == u8"クラシック");
    rejects([&] { (void)custom.display_name(static_cast<CharacterLanguage>(99)); });
    rejects([&] { (void)controller.at_tick(256, static_cast<FieldAnimation>(99), 0); });
    rejects([&] { (void)resolver.resolve_portrait(1, static_cast<PortraitExpression>(99)); });
}

void per_character_classic_defaults() {
    auto first = base_profile(1);
    first.names.en = "Classic one";
    auto second = base_profile(2);
    second.names.en = "Classic two";
    second.portraits[PortraitExpression::neutral] = "classic/two.png";
    CharacterAssetProfile profile;
    profile.character_id = 2;
    profile.names.ar = u8"ثان";
    CharacterAssetProfile pack;
    pack.character_id = 2;
    pack.special_moves[7].bgm = "pack/two.ogg";
    const CharacterAssetResolver resolver({{first, second}}, {{profile}}, {{pack}}, base_profile());
    CHECK(resolver.resolve(1).names.en == "Classic one");
    CHECK(resolver.resolve(2).names.en == "Classic two");
    CHECK(resolver.resolve(2).names.ar == u8"ثان");
    CHECK(resolver.resolve_portrait(2, PortraitExpression::neutral) == "classic/two.png");
    CHECK(resolver.resolve_special_move(2, 7).bgm == "pack/two.ogg");
    CHECK(resolver.resolve_special_move(1, 7).bgm == "music/shot.ogg");
    CHECK(resolver.resolve(256).names.en == "Classic");
    second.portraits[PortraitExpression::neutral] = "bad.dll";
    rejects([&] { (void)CharacterAssetResolver({{first, second}}, {}, {}, {}); });
}

std::uint64_t diagnostic_json_hash(std::string_view json) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (const char c : json) {
        hash ^= static_cast<unsigned char>(c);
        hash *= 1099511628211ULL;
    }
    return hash;
}

void diagnostic_json_window(const char* label, std::string_view json, std::size_t offset) {
    const auto center = std::min(offset, json.size());
    const auto start = center > 32 ? center - 32 : 0;
    const auto count = std::min<std::size_t>(65, json.size() - start);
    constexpr char digits[] = "0123456789abcdef";
    std::cerr << label << " offset=" << offset << " start=" << start << " hex=";
    for (std::size_t i = start; i < start + count; ++i) {
        const auto c = static_cast<unsigned char>(json[i]);
        std::cerr << digits[c >> 4u] << digits[c & 15u];
    }
    std::cerr << '\n';
}

CharacterAssetCatalog parse_dense_catalog_with_diagnostics(const std::string& json) {
    const auto before_hash = diagnostic_json_hash(json);
    const auto before_size = json.size();
    // Preserve a bounded pre-parse sample at the offset reported by the
    // unchanged Debug196 failure. This is diagnostic data, not parser policy.
    constexpr std::size_t prior_failure_offset = 1839999;
    const auto prior_start = std::min(prior_failure_offset, json.size()) > 32 ?
        std::min(prior_failure_offset, json.size()) - 32 : 0;
    const auto before_window = json.substr(prior_start, 65);
    try {
        auto parsed = parse_character_asset_catalog_json(json);
        if (json.size() != before_size || diagnostic_json_hash(json) != before_hash)
            throw std::runtime_error("Dense JSON input changed during parsing");
        return parsed;
    } catch (const std::exception& error) {
        const auto after_hash = diagnostic_json_hash(json);
        std::cerr << "Character assets diagnostic group=canonical_resource_limits/dense_roundtrip"
                  << " input_size_before=" << before_size << " input_size_after=" << json.size()
                  << " fnv1a64_before=" << before_hash << " fnv1a64_after=" << after_hash
                  << " input_unchanged=" << (json.size() == before_size && before_hash == after_hash)
                  << " input_address=" << static_cast<const void*>(json.data())
                  << " error=" << error.what() << '\n';
        diagnostic_json_window("pre_parse_prior_window", before_window, 32);
        std::cerr << "pre_parse_prior_window_original_start=" << prior_start << '\n';
        diagnostic_json_window("post_parse_prior_window", json, prior_failure_offset);
        const std::string_view message(error.what());
        const auto marker = message.rfind(" at byte ");
        if (marker != std::string_view::npos) {
            std::size_t offset = 0;
            bool valid = marker + 9 < message.size();
            for (std::size_t i = marker + 9; i < message.size(); ++i) {
                const char c = message[i];
                if (c < '0' || c > '9' ||
                    offset > (std::numeric_limits<std::size_t>::max() - static_cast<unsigned>(c - '0')) / 10u) {
                    valid = false;
                    break;
                }
                offset = offset * 10u + static_cast<unsigned>(c - '0');
            }
            if (valid) diagnostic_json_window("post_parse_reported_window", json, offset);
        }
        throw;
    }
}

void canonical_resource_limits() {
    CharacterAssetProfile dense;
    dense.field_clips[FieldAnimation::idle] = {std::vector<std::string>(4096, "a.png"), 1, true};
    for (unsigned i = 1; i < 6; ++i) {
        dense.field_clips[static_cast<FieldAnimation>(i)] = dense.field_clips.at(FieldAnimation::idle);
    }
    CharacterAssetCatalog catalog;
    for (CharacterId id = 0; id < 10; ++id) {
        dense.character_id = id;
        catalog.characters.push_back(dense);
    }
    const auto json = serialize_character_asset_catalog_json(catalog);
    const auto parsed = parse_dense_catalog_with_diagnostics(json);
    CHECK(serialize_character_asset_catalog_json(parsed) == json);
    dense.character_id = 10;
    catalog.characters.push_back(dense);
    std::string output = "unchanged";
    std::string error;
    CHECK(!try_serialize_character_asset_catalog_json(catalog, output, error));
    CHECK(output == "unchanged");
    CHECK(!error.empty());

    // Optional input fields can make compact input fit while its canonical form
    // exceeds 8 MiB. Such a catalog must not be accepted and then fail to save.
    std::string compact = "{\"version\":1,\"characters\":[";
    for (CharacterId id = 0; id < 4096; ++id) {
        if (id != 0) compact += ',';
        compact += "{\"id\":" + std::to_string(id) + ",\"names\":{\"en\":\"" +
                   std::string(1024, 'a') + "\",\"ar\":\"" + std::string(920, 'b') + "\"}}";
    }
    compact += "]}";
    CHECK(compact.size() < 8u * 1024u * 1024u);
    CharacterAssetCatalog destination{{base_profile(99)}};
    CHECK(!try_parse_character_asset_catalog_json(compact, destination, error));
    CHECK(destination.characters.size() == 1);
    CHECK(destination.characters[0].character_id == 99);
}

void path_security() {
    const std::vector<std::string> safe = {
        "sprites/actor-255_idle.01.PNG", "portraits/player_01.webp", "audio/shot.wav",
        "music/theme.ogg", "layers/cut-in.json", "a.png", "textures/NES_style.png"
    };
    for (const auto& path : safe) CHECK(is_safe_character_asset_path(path));
    const std::vector<std::string> unsafe = {
        "", "/abs.png", "//server/a.png", "C:/a.png", "C:a.png", "a\\b.png",
        "../a.png", "a/../b.png", "a/./b.png", "./a.png", "a//b.png", "a/",
        "~user/a.png", "a.png:stream", "a/%2e%2e/b.png", "a/%252e/b.png",
        "a?.png", "a#b.png", "a*.png", "a|b.png", "a\"b.png", "a<b.png",
        "a>b.png", "a/space .png", "a/trailing./b.png", "a/CON.png", "nul.png",
        "a/COM1/file.png", "a/lpt9.wav", "a/aux.png", "a/prn.json",
        "game.nes", "PATCH.IPS", "pack.CmJpAcK", "state.RAM", "tool.EXE", "lib.DLL",
        "game.nes.png", "a.EXE/b.png", "p.cmjpack/face.png", "patch.ips.json",
        std::string("a\0.png", 6), std::string("a\x01.png", 6), std::string(513, 'x')
    };
    for (const auto& path : unsafe) CHECK(!is_safe_character_asset_path(path));
    // Every path-bearing profile field uses the same guard.
    for (int field = 0; field < 6; ++field) {
        auto p = base_profile();
        switch (field) {
        case 0: p.field_clips[FieldAnimation::idle].frames[0] = "bad.nes"; break;
        case 1: p.portraits[PortraitExpression::neutral] = "bad.ips"; break;
        case 2: p.cinema_layers["face"] = "bad.cmjpack"; break;
        case 3: p.special_moves[7].visual = "bad.ram"; break;
        case 4: p.special_moves[7].sfx = "bad.exe"; break;
        default: p.special_moves[7].bgm = "bad.dll"; break;
        }
        rejects([&] { validate_character_asset_profile(p); });
        rejects([&] { (void)CharacterAssetResolver({}, {}, {{p}}); });
    }
}

void json_roundtrip_and_canonical_order() {
    auto first = base_profile(255);
    first.names.en = "Name \"quoted\" \\ test";
    first.special_moves[UINT32_MAX] = {std::nullopt, "audio/extra.wav", std::nullopt};
    auto second = base_profile(256);
    second.names.ar = u8"ماجد";
    CharacterAssetCatalog input{{second, first}};
    const auto json = serialize_character_asset_catalog_json(input);
    const auto parsed = parse_character_asset_catalog_json(json);
    CHECK(parsed.characters.size() == 2);
    CHECK(parsed.characters[0].character_id == 255);
    CHECK(parsed.characters[1].character_id == 256);
    CHECK(parsed.characters[0].names.en == "Name \"quoted\" \\ test");
    CHECK(parsed.characters[1].names.ar == u8"ماجد");
    CHECK(parsed.characters[0].kit_palette.at("jersey") == 0x112233FFu);
    CHECK(parsed.characters[0].field_clips.at(FieldAnimation::idle).frames.size() == 2);
    CHECK(parsed.characters[0].special_moves.at(UINT32_MAX).sfx == "audio/extra.wav");
    CHECK(!parsed.characters[0].special_moves.at(UINT32_MAX).visual);
    CHECK(serialize_character_asset_catalog_json(parsed) == json);
    std::reverse(input.characters.begin(), input.characters.end());
    CHECK(serialize_character_asset_catalog_json(input) == json);
    CHECK(character_asset_catalog_fingerprint(input) == character_asset_catalog_fingerprint(parsed));
    CHECK(serialize_character_asset_catalog_json({}) == "{\"version\":1,\"characters\":[]}");
    CHECK(character_asset_catalog_fingerprint({}) == 0x67830F78B155D7ACULL);
    const auto escaped = parse_character_asset_catalog_json(
        R"({ "characters": [ {"names":{"en":"\u0041\/\"\\","ar":"\u0645\u0627\u062c\u062f","ja":"\u65e5\ud83d\ude00"},"id":4294967295} ], "version":1 })");
    CHECK(escaped.characters[0].character_id == UINT32_MAX);
    CHECK(escaped.characters[0].names.en == "A/\"\\");
    CHECK(escaped.characters[0].names.ar == u8"ماجد");
    CHECK(escaped.characters[0].names.ja == u8"日😀");
    const auto minimal = parse_character_asset_catalog_json(R"({"version":1,"characters":[{"id":0}]})");
    CHECK(minimal.characters[0].field_clips.empty());
    std::string error = "stale";
    auto destination = input;
    CHECK(try_parse_character_asset_catalog_json(json, destination, error));
    CHECK(error.empty());
    std::string text = "old";
    error = "stale";
    CHECK(try_serialize_character_asset_catalog_json(destination, text, error));
    CHECK(text == json);
    CHECK(error.empty());
    // A source view may refer into the existing destination's name storage.
    auto alias = CharacterAssetCatalog{{base_profile()}};
    alias.characters[0].names.en = R"({"version":1,"characters":[{"id":256}]})";
    CHECK(try_parse_character_asset_catalog_json(alias.characters[0].names.en, alias, error));
    CHECK(alias.characters[0].character_id == 256);
}

void malformed_json_preserves_catalog() {
    CharacterAssetCatalog destination{{base_profile(42)}};
    const auto before = serialize_character_asset_catalog_json(destination);
    const std::vector<std::string> malformed = {
        "", "[]", "null", "{}", R"({"version":2,"characters":[]})",
        R"({"version":1,"characters":[],"extra":0})",
        R"({"version":1,"version":1,"characters":[]})",
        R"({"version":1,"characters":[]} trailing)",
        R"({"version":1,"characters":[{"id":0},{"id":0}]})",
        R"({"version":1,"characters":[{}]})",
        R"({"version":1,"characters":[{"id":-1}]})",
        R"({"version":1,"characters":[{"id":1.0}]})",
        R"({"version":1,"characters":[{"id":1e0}]})",
        R"({"version":1,"characters":[{"id":01}]})",
        R"({"version":1,"characters":[{"id":4294967296}]})",
        R"({"version":1,"characters":[{"id":18446744073709551616}]})",
        R"({"version":1,"characters":[{"id":"0"}]})",
        R"({"version":1,"characters":[{"id":true}]})",
        R"({"version":1,"characters":[{"id":0,"id":1}]})",
        R"({"version":1,"characters":[{"id":0,"unknown":0}]})",
        R"({"version":1,"characters":[{"id":0,"names":null}]})",
        R"({"version":1,"characters":[{"id":0,"names":{"en":1}}]})",
        R"({"version":1,"characters":[{"id":0,"names":{"en":"\ud800"}}]})",
        R"({"version":1,"characters":[{"id":0,"names":{"en":"\udc00"}}]})",
        R"({"version":1,"characters":[{"id":0,"names":{"en":"\u0000"}}]})",
        R"({"version":1,"characters":[{"id":0,"names":{"en":"\x41"}}]})",
        R"({"version":1,"characters":[{"id":0,"kit_palette":{"jersey":4294967296}}]})",
        R"({"version":1,"characters":[{"id":0,"kit_palette":{"../x":0}}]})",
        R"({"version":1,"characters":[{"id":0,"portraits":{"angry":"a.png"}}]})",
        R"({"version":1,"characters":[{"id":0,"portraits":{"neutral":"a.NES"}}]})",
        R"({"version":1,"characters":[{"id":0,"field_clips":{"fly":{}}}]})",
        R"({"version":1,"characters":[{"id":0,"field_clips":{"idle":{"frames":[],"frame_ticks":1,"loop":true}}}]})",
        R"({"version":1,"characters":[{"id":0,"field_clips":{"idle":{"frames":["a.png"],"frame_ticks":0,"loop":true}}}]})",
        R"({"version":1,"characters":[{"id":0,"field_clips":{"idle":{"frames":["a.png"],"frame_ticks":1,"loop":1}}}]})",
        R"({"version":1,"characters":[{"id":0,"field_clips":{"idle":{"frames":["a.png"],"frame_ticks":1}}}]})",
        R"({"version":1,"characters":[{"id":0,"cinema_layers":{"face":"../a.png"}}]})",
        R"({"version":1,"characters":[{"id":0,"special_moves":{"01":{}}}]})",
        R"({"version":1,"characters":[{"id":0,"special_moves":{"4294967296":{}}}]})",
        R"({"version":1,"characters":[{"id":0,"special_moves":{"0":{"sfx":"a.dll"}}}]})",
        R"({"version":1,"characters":[{"id":0,"special_moves":{"0":{"bgm":""}}}]})",
        R"({"version":1,"characters":[{"id":0,"special_moves":{"0":{"visual":null}}}]})",
        R"({"version":1,"characters":[],})",
        R"({"version":1,"characters":[{"id":0},]})",
        std::string(40, '[') + std::string(40, ']'),
        std::string(8u * 1024u * 1024u + 1u, ' ')
    };
    for (const auto& json : malformed) {
        std::string error;
        CHECK(!try_parse_character_asset_catalog_json(json, destination, error));
        CHECK(!error.empty());
        CHECK(serialize_character_asset_catalog_json(destination) == before);
        rejects([&] { (void)parse_character_asset_catalog_json(json); });
    }
    const std::vector<std::string> invalid_utf8 = {
        std::string("\xC0\xAF", 2), std::string("\xED\xA0\x80", 3),
        std::string("\xF4\x90\x80\x80", 4), std::string("\x80", 1),
        std::string("\xE2\x82", 2), std::string("\xF5\x80\x80\x80", 4)
    };
    for (const auto& bytes : invalid_utf8) {
        const auto json = std::string(R"({"version":1,"characters":[{"id":0,"names":{"en":")") +
                          bytes + R"("}}]})";
        std::string error;
        CHECK(!try_parse_character_asset_catalog_json(json, destination, error));
        CHECK(serialize_character_asset_catalog_json(destination) == before);
    }
}

void direct_validation_and_atomic_serialization() {
    std::vector<CharacterAssetCatalog> invalid;
    auto p = base_profile();
    invalid.push_back({{p, p}});
    p.names.en = std::string("bad\0name", 8);
    invalid.push_back({{p}});
    p = base_profile();
    p.names.en = std::string("\xC0\xAF", 2);
    invalid.push_back({{p}});
    p = base_profile();
    p.names.en = std::string(1025, 'a');
    invalid.push_back({{p}});
    p = base_profile();
    p.field_clips[static_cast<FieldAnimation>(100)] = {{"a.png"}, 1, true};
    invalid.push_back({{p}});
    p = base_profile();
    p.portraits[static_cast<PortraitExpression>(100)] = "a.png";
    invalid.push_back({{p}});
    p = base_profile();
    p.field_clips[FieldAnimation::idle].frames.clear();
    invalid.push_back({{p}});
    p = base_profile();
    p.field_clips[FieldAnimation::idle].frames.assign(4097, "a.png");
    invalid.push_back({{p}});
    p = base_profile();
    p.special_moves[7].sfx = "";
    invalid.push_back({{p}});
    p = base_profile();
    p.cinema_layers[""] = "a.png";
    invalid.push_back({{p}});
    CharacterAssetCatalog too_many;
    for (CharacterId i = 0; i < 4097; ++i) {
        CharacterAssetProfile item;
        item.character_id = i;
        too_many.characters.push_back(item);
    }
    invalid.push_back(std::move(too_many));
    for (const auto& catalog : invalid) {
        std::string destination = "unchanged";
        std::string error;
        CHECK(!try_serialize_character_asset_catalog_json(catalog, destination, error));
        CHECK(destination == "unchanged");
        CHECK(!error.empty());
        rejects([&] { validate_character_asset_catalog(catalog); });
        rejects([&] { (void)character_asset_catalog_fingerprint(catalog); });
    }
    // Even an unselected lower layer must pass validation.
    auto bad = base_profile();
    bad.cinema_layers["face"] = "../bad.png";
    rejects([&] { (void)CharacterAssetResolver(bad, {{base_profile()}}, {{base_profile()}}); });
}

void fingerprint_covers_semantics() {
    const CharacterAssetCatalog base{{base_profile()}};
    const auto original = character_asset_catalog_fingerprint(base);
    for (int field = 0; field < 13; ++field) {
        auto changed = base;
        auto& p = changed.characters[0];
        switch (field) {
        case 0: p.character_id = 1; break;
        case 1: p.names.en += "a"; break;
        case 2: p.names.ar += u8"م"; break;
        case 3: p.names.ja += u8"日"; break;
        case 4: p.kit_palette["jersey"] = 0; break;
        case 5: p.field_clips[FieldAnimation::idle].frame_ticks = 4; break;
        case 6: p.field_clips[FieldAnimation::idle].loop = false; break;
        case 7: std::reverse(p.field_clips[FieldAnimation::idle].frames.begin(),
                            p.field_clips[FieldAnimation::idle].frames.end()); break;
        case 8: p.portraits[PortraitExpression::neutral] = "other.png"; break;
        case 9: p.cinema_layers["face"] = "other.png"; break;
        case 10: p.special_moves[7].visual = "other.png"; break;
        case 11: p.special_moves[7].sfx = "other.wav"; break;
        default: p.special_moves[7].bgm = "other.ogg"; break;
        }
        CHECK(character_asset_catalog_fingerprint(changed) != original);
    }
}
} // namespace

int main() {
    try {
        animation_boundaries();
        layering_and_snapshot_ownership();
        all_ids_actions_and_expressions();
        per_character_classic_defaults();
        canonical_resource_limits();
        path_security();
        json_roundtrip_and_canonical_order();
        malformed_json_preserves_catalog();
        direct_validation_and_atomic_serialization();
        fingerprint_covers_semantics();
        std::cout << "10 character asset test groups passed; " << assertions << " assertions\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Character assets FAIL: " << error.what() << '\n';
        return 1;
    }
}
