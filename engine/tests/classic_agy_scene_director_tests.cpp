#include "captain/classic_agy_scene_director.hpp"

#include <functional>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace captain::agy;
int checks = 0;
int failures = 0;

void check(bool condition, const char* expression, int line) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL line " << line << ": " << expression << '\n';
    }
}
#define CHECK(expression) check(static_cast<bool>(expression), #expression, __LINE__)

template<class Exception, class Action> void rejects(Action action) {
    bool rejected = false;
    try { action(); }
    catch (const Exception&) { rejected = true; }
    CHECK(rejected);
}

SceneDocument fixture() {
    SceneDocument doc;
    doc.id = "new-action";
    doc.duration_ticks = 12;
    for (const auto kind : {SceneLayerKind::background, SceneLayerKind::speed_lines,
                           SceneLayerKind::character_sprite, SceneLayerKind::portrait,
                           SceneLayerKind::overlay_fx}) {
        SceneLayerTrack layer;
        layer.id = "layer-" + std::to_string(doc.layers.size());
        layer.kind = kind;
        layer.asset_path = "assets/images/player.png";
        layer.keyframes = {
            {2, -10, 20, 10000, 10000, false, false, 1, SceneEasing::linear},
            {8, 11, -1, 20000, 4000, true, true, 7, SceneEasing::step}};
        doc.layers.push_back(layer);
    }
    doc.camera_track = {
        {0, 0, 20, 10000, 4, 10000, SceneEasing::linear},
        {10, 100, -20, 20000, 4, 0, SceneEasing::step}};
    doc.audio_cues = {{"opening", 0, "assets/audio/open.ogg", "assets/audio/start.wav"},
                      {"hit", 3, "", "assets/audio/hit.wav"},
                      {"theme", 3, "assets/audio/theme.flac", ""},
                      {"crowd", 3, "", "assets/audio/crowd.opus"},
                      {"ending", 9, "assets/audio/end.mp3", ""}};
    SceneDialogueCue line;
    line.id = "decision";
    line.start_tick = 3;
    line.end_tick = 7;
    line.speaker = {"Majid", u8"ماجد", u8"翼"};
    line.text = {"Shoot!\n\"Now\" \\", u8"سدد الآن!", u8"シュート！⚽"};
    line.choices = {{"shoot", {"Shoot", u8"سدد", u8"シュート"}, "shot"},
                    {"repeat", {"Again", u8"أعد", u8"もう一度"}, "start"}};
    doc.dialogue_cues.push_back(line);
    doc.markers = {{"start", 0}, {"shot", 9}};
    return doc;
}

std::string encode(const SceneDocument& doc) {
    std::string output;
    std::string error;
    if (!serialize_scene_document_json(doc, output, error)) throw std::runtime_error(error);
    return output;
}

void interpolation_and_layers() {
    const auto doc = fixture();
    const auto before = evaluate_scene_at_tick(doc, 1);
    CHECK(before.layers.size() == 5);
    CHECK(!before.layers[0].visible);
    const auto frame = evaluate_scene_at_tick(doc, 5);
    CHECK(frame.tick == 5);
    CHECK(frame.scene_id == "new-action");
    for (const auto& layer : frame.layers) {
        CHECK(layer.visible);
        CHECK(layer.value.tick == 5);
        CHECK(layer.value.x == 0); // -10 + trunc(21*3/6).
        CHECK(layer.value.y == 10); // 20 + trunc(-21*3/6).
        CHECK(layer.value.scale_bp == 15000);
        CHECK(layer.value.opacity_bp == 7000);
        CHECK(!layer.value.flip_x && !layer.value.flip_y);
        CHECK(layer.value.frame_index == 1);
    }
    CHECK(frame.layers[1].kind == SceneLayerKind::speed_lines);
    CHECK(frame.layers[4].kind == SceneLayerKind::overlay_fx);
    const auto boundary = evaluate_scene_at_tick(doc, 8);
    CHECK(boundary.layers[0].value.x == 11);
    CHECK(boundary.layers[0].value.flip_x && boundary.layers[0].value.flip_y);
    CHECK(boundary.layers[0].value.frame_index == 7);
    CHECK(evaluate_scene_at_tick(doc, 11).layers[0].value.opacity_bp == 4000);
    auto step = doc;
    step.layers[0].keyframes[0].easing = SceneEasing::step;
    CHECK(evaluate_scene_at_tick(step, 7).layers[0].value.x == -10);
    step.layers[0].keyframes[1].opacity_bp = 0;
    CHECK(!evaluate_scene_at_tick(step, 8).layers[0].visible);
    step.layers[1].keyframes.clear();
    CHECK(!evaluate_scene_at_tick(step, 10).layers[1].visible);
    rejects<std::out_of_range>([&] { evaluate_scene_at_tick(doc, -1); });
    rejects<std::out_of_range>([&] { evaluate_scene_at_tick(doc, 12); });
}

void camera_shake_and_flash() {
    const auto doc = fixture();
    const auto first = evaluate_scene_at_tick(doc, 0).camera;
    CHECK(first.shake_x == 4 && first.shake_y == 0);
    CHECK(first.resolved_pan_x == 4 && first.resolved_pan_y == 20);
    CHECK(first.value.flash_alpha == 10000);
    const auto second = evaluate_scene_at_tick(doc, 1).camera;
    CHECK(second.shake_x == 0 && second.shake_y == -4);
    CHECK(second.resolved_pan_x == 10 && second.resolved_pan_y == 12);
    const auto third = evaluate_scene_at_tick(doc, 2).camera;
    CHECK(third.shake_x == -4 && third.shake_y == 0);
    const auto fourth = evaluate_scene_at_tick(doc, 3).camera;
    CHECK(fourth.shake_x == 0 && fourth.shake_y == 4);
    const auto middle = evaluate_scene_at_tick(doc, 5).camera;
    CHECK(middle.value.pan_x == 50 && middle.value.pan_y == 0);
    CHECK(middle.value.zoom_bp == 15000);
    CHECK(middle.value.flash_alpha == 5000);
    CHECK(evaluate_scene_at_tick(doc, 10).camera.value.flash_alpha == 0);
    for (int tick = 11; tick >= 0; --tick) {
        const auto a = evaluate_scene_at_tick(doc, tick).camera;
        const auto b = evaluate_scene_at_tick(doc, tick).camera;
        CHECK(a.resolved_pan_x == b.resolved_pan_x);
        CHECK(a.resolved_pan_y == b.resolved_pan_y);
    }
    auto empty = doc;
    empty.camera_track.clear();
    CHECK(evaluate_scene_at_tick(empty, 8).camera.value.zoom_bp == 10000);
    empty.camera_track = {{5, 90, 70, 20000, 0, 0, SceneEasing::step}};
    CHECK(evaluate_scene_at_tick(empty, 4).camera.resolved_pan_x == 0);
    CHECK(evaluate_scene_at_tick(empty, 5).camera.resolved_pan_x == 90);
    auto varying = doc;
    varying.camera_track[0].shake_amplitude = 0;
    varying.camera_track[1].shake_amplitude = 10;
    CHECK(evaluate_scene_at_tick(varying, 5).camera.shake_y == -5);
    varying.camera_track[0].easing = SceneEasing::step;
    const auto held = evaluate_scene_at_tick(varying, 9).camera;
    CHECK(held.value.pan_x == 0 && held.value.zoom_bp == 10000);
    CHECK(held.value.flash_alpha == 10000 && held.shake_y == 0);
}

void audio_and_dialogue() {
    const auto doc = fixture();
    CHECK(evaluate_scene_at_tick(doc, 0).audio_cues.size() == 1);
    CHECK(evaluate_scene_at_tick(doc, 2).audio_cues.empty());
    CHECK(evaluate_scene_at_tick(doc, 2).active_bgm == "assets/audio/open.ogg");
    const auto frame = evaluate_scene_at_tick(doc, 3);
    CHECK(frame.audio_cues.size() == 3);
    CHECK(frame.audio_cues[0].id == "hit" && frame.audio_cues[2].id == "crowd");
    CHECK(frame.active_bgm == "assets/audio/theme.flac");
    CHECK(frame.dialogue.size() == 1);
    CHECK(frame.dialogue[0].cue.text.ar == u8"سدد الآن!");
    CHECK(frame.dialogue[0].cue.text.ja == u8"シュート！⚽");
    CHECK(frame.dialogue[0].ar_rtl && !frame.dialogue[0].en_rtl && !frame.dialogue[0].ja_rtl);
    CHECK(frame.dialogue[0].cue.choices.size() == 2);
    CHECK(evaluate_scene_at_tick(doc, 6).dialogue.size() == 1);
    CHECK(evaluate_scene_at_tick(doc, 7).dialogue.empty());
    CHECK(evaluate_scene_at_tick(doc, 9).active_bgm == "assets/audio/end.mp3");
    auto overlap = doc;
    auto second = overlap.dialogue_cues[0];
    second.id = "caption";
    second.start_tick = 4;
    overlap.dialogue_cues.push_back(second);
    CHECK(evaluate_scene_at_tick(overlap, 4).dialogue.size() == 2);
    auto tied_bgm = doc;
    tied_bgm.audio_cues[3].bgm_cue = "assets/audio/later.ogg";
    CHECK(evaluate_scene_at_tick(tied_bgm, 3).active_bgm == "assets/audio/later.ogg");
    CHECK(evaluate_scene_at_tick(tied_bgm, 4).active_bgm == "assets/audio/later.ogg");
}

void playback_scrub_and_loops() {
    ScenePlaybackController player(fixture());
    CHECK(!player.is_playing());
    CHECK(player.snapshot().audio_cues.empty());
    CHECK(player.play().audio_cues.size() == 1);
    CHECK(player.play().audio_cues.empty());
    CHECK(player.advance().tick == 1);
    player.pause();
    CHECK(player.advance().tick == 1);
    CHECK(player.play().audio_cues.empty());
    CHECK(player.advance().tick == 2);
    CHECK(player.advance().audio_cues.size() == 3);
    CHECK(player.snapshot().audio_cues.empty());
    CHECK(player.seek(4).audio_cues.empty());
    CHECK(player.step_backward().audio_cues.empty() && player.tick() == 3);
    player.seek(2);
    CHECK(player.step_forward().audio_cues.empty() && player.tick() == 3);
    CHECK(player.seek(9).audio_cues.empty());
    CHECK(!player.is_playing());
    CHECK(player.snapshot().active_bgm == "assets/audio/end.mp3");
    CHECK(player.step_backward().tick == 8);
    CHECK(player.step_forward().tick == 9);
    CHECK(player.seek(11).tick == 11);
    player.play();
    CHECK(player.advance().audio_cues.empty());
    CHECK(!player.is_playing() && player.tick() == 11);
    CHECK(player.step_forward().tick == 11);
    player.seek(0);
    CHECK(player.step_backward().tick == 0);
    player.loop_range(3, 5);
    CHECK(player.tick() == 3 && player.loop_begin() == 3 && player.loop_end() == 5);
    CHECK(player.step_backward().tick == 4);
    CHECK(player.step_forward().tick == 3);
    player.play();
    CHECK(player.advance().tick == 4);
    CHECK(player.advance().audio_cues.size() == 3);
    CHECK(player.is_playing());
    rejects<std::out_of_range>([&] { player.seek(2); });
    CHECK(player.tick() == 3 && player.is_playing());
    rejects<std::invalid_argument>([&] { player.loop_range(5, 5); });
    CHECK(player.loop_begin() == 3 && player.is_playing());
    player.clear_loop();
    CHECK(!player.loop_begin() && !player.loop_end());
    rejects<std::out_of_range>([&] { player.seek(12); });
    CHECK(player.tick() == 3 && player.is_playing());
    SceneDocument one;
    one.id = "one";
    ScenePlaybackController single(one);
    single.loop_range(0, 1);
    single.play();
    CHECK(single.advance().tick == 0 && single.is_playing());
    single.clear_loop();
    CHECK(single.advance().audio_cues.empty() && !single.is_playing());
    rejects<std::invalid_argument>([&] { player.loop_range(-1, 3); });
    rejects<std::invalid_argument>([&] { player.loop_range(0, 13); });
    CHECK(player.tick() == 3 && player.is_playing());
    // The controller owns a validated copy; edits in the authoring document
    // become visible only when constructing a replacement preview controller.
    auto edited = fixture();
    ScenePlaybackController frozen(edited);
    edited.layers[0].keyframes[0].x = 100;
    CHECK(frozen.seek(2).layers[0].value.x == -10);
    ScenePlaybackController refreshed(edited);
    CHECK(refreshed.seek(2).layers[0].value.x == 100);
}

void choices_are_active_and_atomic() {
    const auto doc = fixture();
    CHECK(resolve_scene_choice(doc, "decision", "shoot") == 9);
    rejects<std::invalid_argument>([&] { resolve_scene_choice(doc, "bad", "shoot"); });
    rejects<std::invalid_argument>([&] { resolve_scene_choice(doc, "decision", "bad"); });
    ScenePlaybackController player(doc);
    rejects<std::invalid_argument>([&] { player.choose("decision", "shoot"); });
    CHECK(player.tick() == 0);
    player.loop_range(3, 7);
    player.play();
    rejects<std::invalid_argument>([&] { player.choose("decision", "bad"); });
    CHECK(player.tick() == 3 && player.is_playing() && player.loop_begin() == 3);
    CHECK(player.choose("decision", "shoot").tick == 9);
    CHECK(!player.is_playing() && !player.loop_begin());
    CHECK(player.snapshot().audio_cues.empty());
    CHECK(player.play().audio_cues.size() == 1);
    player.seek(3);
    CHECK(player.choose("decision", "repeat").tick == 0);
    player.loop_range(0, 7);
    player.seek(3);
    CHECK(player.choose("decision", "repeat").tick == 0);
    CHECK(player.loop_begin() == 0 && player.loop_end() == 7);
    player.seek(6);
    CHECK(player.choose("decision", "shoot").tick == 9);
    player.seek(7);
    rejects<std::invalid_argument>([&] { player.choose("decision", "repeat"); });
    CHECK(player.tick() == 7);
}

void validation_boundaries_and_paths() {
    std::string error = "old";
    CHECK(validate_scene_document(fixture(), error) && error.empty());
    const std::vector<std::function<void(SceneDocument&)>> invalid = {
        [](SceneDocument& d) { d.format_version = 2; },
        [](SceneDocument& d) { d.id.clear(); },
        [](SceneDocument& d) { d.duration_ticks = 0; },
        [](SceneDocument& d) { d.duration_ticks = 1000000001; },
        [](SceneDocument& d) { d.fps = 0; },
        [](SceneDocument& d) { d.fps = 241; },
        [](SceneDocument& d) { d.layers[0].kind = static_cast<SceneLayerKind>(99); },
        [](SceneDocument& d) { d.layers[0].keyframes[0].easing = static_cast<SceneEasing>(99); },
        [](SceneDocument& d) { d.layers[0].keyframes[1].tick = 2; },
        [](SceneDocument& d) { d.layers[0].keyframes[0].tick = -1; },
        [](SceneDocument& d) { d.layers[0].keyframes[1].tick = 12; },
        [](SceneDocument& d) { d.layers[0].keyframes[0].scale_bp = 0; },
        [](SceneDocument& d) { d.layers[0].keyframes[0].scale_bp = 100001; },
        [](SceneDocument& d) { d.layers[0].keyframes[0].opacity_bp = -1; },
        [](SceneDocument& d) { d.layers[0].keyframes[0].opacity_bp = 10001; },
        [](SceneDocument& d) { d.layers[0].keyframes[0].x = 1000001; },
        [](SceneDocument& d) { d.layers[0].keyframes[0].y = -1000001; },
        [](SceneDocument& d) { d.layers[0].keyframes[0].frame_index = -1; },
        [](SceneDocument& d) { d.layers[0].keyframes[0].frame_index = 1000001; },
        [](SceneDocument& d) { d.layers[1].id = d.layers[0].id; },
        [](SceneDocument& d) { d.camera_track[1].tick = 0; },
        [](SceneDocument& d) { d.camera_track[0].zoom_bp = 100001; },
        [](SceneDocument& d) { d.camera_track[0].zoom_bp = 0; },
        [](SceneDocument& d) { d.camera_track[0].pan_y = -1000001; },
        [](SceneDocument& d) { d.camera_track[0].easing = static_cast<SceneEasing>(99); },
        [](SceneDocument& d) { d.camera_track[0].shake_amplitude = -1; },
        [](SceneDocument& d) { d.camera_track[0].shake_amplitude = 100001; },
        [](SceneDocument& d) { d.camera_track[0].flash_alpha = -1; },
        [](SceneDocument& d) { d.camera_track[0].flash_alpha = 10001; },
        [](SceneDocument& d) { d.audio_cues[0].tick = 4; },
        [](SceneDocument& d) { d.audio_cues[1].id = "opening"; },
        [](SceneDocument& d) { d.audio_cues[0].bgm_cue.clear(); d.audio_cues[0].sfx_cue.clear(); },
        [](SceneDocument& d) { d.dialogue_cues[0].end_tick = 3; },
        [](SceneDocument& d) { d.dialogue_cues[0].end_tick = 13; },
        [](SceneDocument& d) { d.dialogue_cues[0].text.ar.clear(); },
        [](SceneDocument& d) { d.dialogue_cues[0].text.en.assign(65537u, 'x'); },
        [](SceneDocument& d) { d.dialogue_cues.push_back(d.dialogue_cues.front()); },
        [](SceneDocument& d) { d.dialogue_cues[0].choices[0].target_id = "missing"; },
        [](SceneDocument& d) { d.dialogue_cues[0].choices[1].id = "shoot"; },
        [](SceneDocument& d) { d.dialogue_cues[0].text.ar = std::string("\xc0\xaf", 2); },
        [](SceneDocument& d) { d.dialogue_cues[0].text.ja = std::string("\xed\xa0\x80", 3); },
        [](SceneDocument& d) { d.dialogue_cues[0].text.en = std::string("x\0y", 3); },
        [](SceneDocument& d) { d.markers[1].id = "start"; },
        [](SceneDocument& d) { d.markers[0].tick = 12; }
    };
    for (const auto& mutate : invalid) {
        auto bad = fixture();
        mutate(bad);
        CHECK(!validate_scene_document(bad, error) && !error.empty());
        std::string output = "preserve";
        CHECK(!serialize_scene_document_json(bad, output, error));
        CHECK(output == "preserve");
        rejects<std::invalid_argument>([&] { evaluate_scene_at_tick(bad, 0); });
        rejects<std::invalid_argument>([&] { ScenePlaybackController rejected(bad); });
    }
    for (const auto* path : {"game.nes", "assets/game.NES", "assets/game.bin", "assets/a.ips",
                              "../assets/a.png", "assets/../a.png", "assets//a.png", "assets/./a.png",
                              "C:/assets/a.png", "\\\\server\\a.png", "assets/a.png:stream",
                              "assets/%2e%2e/a.png", "https://x/a.png", "assets/a.png ",
                              "assets/CON.png", "assets/aux/a.png", "assets/a.png/", "assets/a.exe",
                              "assets/extensionless"}) {
        auto bad = fixture();
        bad.layers[0].asset_path = path;
        CHECK(!validate_scene_document(bad, error));
    }
    auto bad_audio = fixture();
    bad_audio.audio_cues[0].sfx_cue = "assets/a.png";
    CHECK(!validate_scene_document(bad_audio, error));
    auto extremes = fixture();
    extremes.duration_ticks = 1000000000;
    extremes.layers[0].keyframes = {
        {0, -1000000, 1000000, 1, 0, false, false, 0, SceneEasing::linear},
        {999999999, 1000000, -1000000, 100000, 10000, true, true, 1000000, SceneEasing::step}};
    CHECK(validate_scene_document(extremes, error));
    const auto middle = evaluate_scene_at_tick(extremes, 500000000).layers[0].value;
    CHECK(middle.x == 0 && middle.y == 0);
    CHECK(middle.scale_bp == 50000 && middle.opacity_bp == 5000);
    SceneDocument empty;
    empty.id = "empty";
    CHECK(validate_scene_document(empty, error));
    CHECK(evaluate_scene_at_tick(empty, 0).layers.empty());
    empty.layers.resize(10001u);
    CHECK(!validate_scene_document(empty, error));
}

void json_roundtrip_and_atomicity() {
    const auto original = fixture();
    const auto json = encode(original);
    SceneDocument parsed;
    std::string error = "old";
    CHECK(parse_scene_document_json(json, parsed, error) && error.empty());
    CHECK(encode(parsed) == json);
    CHECK(parsed.dialogue_cues[0].text.ar == u8"سدد الآن!");
    CHECK(parsed.dialogue_cues[0].text.ja == u8"シュート！⚽");
    CHECK(parsed.layers[4].kind == SceneLayerKind::overlay_fx);
    CHECK(parsed.layers[0].keyframes[1].flip_x && parsed.layers[0].keyframes[1].flip_y);
    CHECK(parsed.layers[0].keyframes[1].frame_index == 7);
    CHECK(parsed.layers[0].keyframes[1].x == 11 && parsed.layers[0].keyframes[1].y == -1);
    CHECK(parsed.layers[0].keyframes[1].scale_bp == 20000);
    CHECK(parsed.layers[0].keyframes[1].opacity_bp == 4000);
    CHECK(parsed.camera_track[1].pan_y == -20 && parsed.camera_track[0].shake_amplitude == 4);
    CHECK(parsed.camera_track[0].flash_alpha == 10000);
    CHECK(parsed.audio_cues[0].sfx_cue == "assets/audio/start.wav");
    CHECK(parsed.dialogue_cues[0].speaker.ar == u8"ماجد");
    CHECK(parsed.dialogue_cues[0].text.en == "Shoot!\n\"Now\" \\");
    CHECK(evaluate_scene_at_tick(parsed, 5).layers[0].value.x == 0);
    CHECK(resolve_scene_choice(parsed, "decision", "shoot") == 9);
    auto replace = [&](std::string from, std::string to) {
        std::string changed = json;
        const auto position = changed.find(from);
        if (position == std::string::npos) throw std::runtime_error("missing JSON test token");
        changed.replace(position, from.size(), to);
        return changed;
    };
    std::vector<std::string> malformed = {
        "", "[]", "{}", json + "false", json.substr(0, json.size() - 1),
        replace("\"fps\":60", "\"fps\":60.0"),
        replace("\"fps\":60", "\"fps\":6e1"),
        replace("\"fps\":60", "\"fps\":060"),
        replace("\"fps\":60", "\"fps\":2147483648"),
        replace("\"fps\":60", "\"fps\":9223372036854775808"),
        replace("\"fps\":60", "\"fps\":true"),
        replace("\"fps\":60", "\"fps\":60,\"fps\":60"),
        replace("\"fps\":60", "\"fps\":60,\"extra\":0"),
        replace("\"fps\":60", "\"fps\":60,\"\\u0066ps\":60"),
        replace("\"new-action\"", "\"\\ud800\""),
        replace("\"new-action\"", "\"\\udc00\""),
        replace("\"new-action\"", "\"\\ud800\\u0041\""),
        replace("\"new-action\"", "\"\\u12xz\""),
        replace("\"new-action\"", "\"\\q\""),
        replace("\"new-action\"", std::string("\"\xff\"", 3)),
        replace("\"new-action\"", "\"\\u0000\""),
        replace("\"new-action\"", "\"bad\ntext\""),
        replace("\"fps\":60", "\"fps\":null"),
        replace("\"fps\":60", "\"fps\":-9223372036854775808"),
        replace("\"fps\":60", "\"fps\":-9223372036854775809"),
        replace("\"fps\":60", "\"fps\":-"),
        replace("\"tick\":2", "\"tick\":-2147483649"),
        replace("\"tick\":2", "\"tick\":2,\"tick\":2"),
        replace("\"linear\"", "\"quadratic\""),
        replace("\"background\"", "\"unknown-layer\""),
        replace("\"flip_x\":false", "\"flip_x\":0"),
        replace("\"assets/images/player.png\"", "\"assets/extensionless\""),
        replace("\"new-action\"", "\"" + std::string(65537u, 'x') + "\""),
        replace("\"target_id\":\"shot\"", "\"target_id\":\"absent\""),
        std::string(40, '[') + "0" + std::string(40, ']'),
        std::string(8u * 1024u * 1024u + 1u, ' ')
    };
    for (const auto& input : malformed) {
        CHECK(!parse_scene_document_json(input, parsed, error));
        CHECK(!error.empty());
        CHECK(encode(parsed) == json);
    }
    // Every proper prefix must reject without changing an existing valid document.
    for (std::size_t size = 0; size < json.size(); ++size) {
        CHECK(!parse_scene_document_json(std::string_view(json).substr(0, size), parsed, error));
    }
    CHECK(encode(parsed) == json);
    auto escaped = replace("\"new-action\"", "\"\\u0627\\u65e5\\ud83d\\ude00\"");
    CHECK(parse_scene_document_json(escaped, parsed, error));
    CHECK(parsed.id == u8"ا日😀");
    CHECK(parse_scene_document_json(" \n\t" + json + "\r ", parsed, error));
    // Input may alias a string in the destination; parse must stage before commit.
    parsed.id = json;
    CHECK(parse_scene_document_json(parsed.id, parsed, error));
    CHECK(parsed.id == "new-action");
    SceneDocument empty;
    empty.id = "empty";
    CHECK(parse_scene_document_json(encode(empty), parsed, error));
    CHECK(parsed.layers.empty() && parsed.camera_track.empty() && parsed.dialogue_cues.empty());
    CHECK(parsed.audio_cues.empty() && parsed.markers.empty());
    // Programmatic authoring may exceed the save format's byte budget. A
    // rejected export must preserve the caller's last successfully saved JSON.
    SceneDocument oversized;
    oversized.id = "oversized-export";
    const std::string long_text(65536u, 'x');
    for (int i = 0; i < 43; ++i) {
        SceneDialogueCue cue;
        cue.id = "line-" + std::to_string(i);
        cue.text = {long_text, long_text, long_text};
        oversized.dialogue_cues.push_back(std::move(cue));
    }
    CHECK(validate_scene_document(oversized, error));
    std::string last_save = "last successful save";
    CHECK(!serialize_scene_document_json(oversized, last_save, error));
    CHECK(!error.empty() && last_save == "last successful save");
}

} // namespace

int main() {
    const std::vector<std::pair<const char*, std::function<void()>>> tests = {
        {"integer interpolation and layer order", interpolation_and_layers},
        {"stateless camera shake and flash", camera_shake_and_flash},
        {"audio events and trilingual dialogue", audio_and_dialogue},
        {"playback, silent scrubs and loops", playback_scrub_and_loops},
        {"active branching and atomic rejection", choices_are_active_and_atomic},
        {"validation bounds and ROM-free paths", validation_boundaries_and_paths},
        {"strict JSON and atomic malformed inputs", json_roundtrip_and_atomicity}
    };
    for (const auto& test : tests) {
        try { test.second(); }
        catch (const std::exception& exception) {
            ++failures;
            std::cerr << "FAIL " << test.first << ": " << exception.what() << '\n';
        }
    }
    std::cout << tests.size() << " groups, " << checks << " checks, " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}
