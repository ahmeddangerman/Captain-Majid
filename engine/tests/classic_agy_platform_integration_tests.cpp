// Creator Platform integration contract. All fixtures are synthetic enhancement
// data; this does not claim an original-ROM comparison or a playable match.
//
// Build ALL classic_agy modules named in the task as direct objects, not a
// lazily extracted AGY archive. Use MSVC 2022 /std:c++17 /W4 /WX /permissive-
// /utf-8 /EHsc /MD /Iengine/include and /link /WX /INCREMENTAL:NO /STACK:8388608.
// Compile and run from %TEMP%/codex-scratch-platform-integration; put every
// object, executable, PDB, response file and runtime fixture there.
// The optional sprite tests require classic_agy_sprite_pack.cpp and compatible
// read-only captain_core.lib; define AGY_PLATFORM_WITH_SPRITES for that build.
//
// Intentionally include the public headers together. Do not rename their types
// with preprocessor macros or suppress redefinitions: header/ODR conflicts are
// integration failures, even if separately compiled unit tests happen to link.
#include "captain/classic_agy_audio_mixer.hpp"
#include "captain/classic_agy_character_assets.hpp"
#include "captain/classic_agy_coop_participants.hpp"
#include "captain/classic_agy_difficulty_profiles.hpp"
#include "captain/classic_agy_event_triggers.hpp"
#include "captain/classic_agy_mod_manifest.hpp"
#include "captain/classic_agy_frontend_shell.hpp"
#include "captain/classic_agy_logic_rules.hpp"
#include "captain/classic_agy_mod_roster.hpp"
#include "captain/classic_agy_net_session.hpp"
#include "captain/classic_agy_replay_theater.hpp"
#include "captain/classic_agy_save_slots.hpp"
#include "captain/classic_agy_scene_director.hpp"
#include "captain/classic_agy_script_vm.hpp"
#include "captain/classic_agy_shader_presets.hpp"
#include "captain/classic_agy_story_dialogue.hpp"
#include "captain/classic_agy_touch_controls.hpp"
#include "captain/classic_agy_widescreen_layout.hpp"
#ifdef AGY_PLATFORM_WITH_SPRITES
#include "captain/classic_agy_sprite_pack.hpp"
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
namespace agy = captain::agy;
using Bytes = std::vector<std::uint8_t>;
std::uint64_t checks = 0;
std::size_t groups = 0;
std::size_t failures = 0;
std::string case_name;
constexpr std::uint32_t fuzz_seed = 0x4352504Cu;

void require(bool condition, const char* expression, int line) {
    ++checks;
    if (!condition) {
        throw std::runtime_error(case_name + " line " + std::to_string(line) + ": " + expression);
    }
}
#define REQUIRE(...) require(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __LINE__)

template<class Function> void group(const char* name, Function function) {
    ++groups;
    case_name = name;
    const auto previous_checks = checks;
    try {
        function();
        std::cout << "PASS " << name << " (" << checks - previous_checks << " checks)\n";
    } catch (const std::exception& error) {
        ++failures;
        std::cerr << "FAIL " << name << ": " << error.what() << '\n';
    } catch (...) {
        ++failures;
        std::cerr << "FAIL " << name << ": unexpected non-standard exception\n";
    }
}

template<class Function> void rejects(Function function) {
    bool rejected = false;
    try { function(); }
    catch (const std::invalid_argument&) { rejected = true; }
    REQUIRE(rejected);
}

// Value-returning readers have no destination parameter. Assignment happens
// only after the real reader returns; unexpected exceptions are never swallowed.
template<class Type, class Parser> auto value_reader(Parser parser) {
    return [parser](const auto& input, Type& output) {
        try { output = parser(input); return true; }
        catch (const std::invalid_argument&) { return false; }
    };
}

struct FuzzRandom {
    std::uint32_t state = fuzz_seed;
    std::uint32_t next() noexcept {
        state ^= state << 13u;
        state ^= state >> 17u;
        state ^= state << 5u;
        return state;
    }
    std::size_t index(std::size_t size) { REQUIRE(size != 0); return next() % size; }
};

std::uint32_t reference_crc32(const std::uint8_t* data, std::size_t size) {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8u; ++bit) {
            crc = (crc >> 1u) ^ ((crc & 1u) ? 0xEDB88320u : 0u);
        }
    }
    return ~crc;
}

void append_le(Bytes& bytes, std::uint64_t value, unsigned count) {
    for (unsigned i = 0; i < count; ++i) bytes.push_back(static_cast<std::uint8_t>(value >> (8u * i)));
}

void repair_crc(Bytes& bytes) {
    REQUIRE(bytes.size() >= 4u);
    const auto crc = reference_crc32(bytes.data(), bytes.size() - 4u);
    for (unsigned i = 0; i < 4u; ++i) bytes[bytes.size() - 4u + i] = static_cast<std::uint8_t>(crc >> (8u * i));
}

std::string quote(std::string_view text) {
    captain::ClassicJsonValue value;
    value.type = captain::ClassicJsonType::string;
    value.string_value = text;
    return value.dump(-1);
}

std::string scene_json(const agy::SceneDocument& document) {
    std::string output, error;
    REQUIRE(agy::serialize_scene_document_json(document, output, error));
    return output;
}

std::string script_json(const agy::ScriptPack& pack) {
    std::string output;
    agy::ScriptError error;
    REQUIRE(agy::script_pack_to_json(pack, output, error));
    return output;
}

std::string widescreen_json(const agy::WidescreenLayoutConfig& config) {
    std::string output, error;
    REQUIRE(agy::serialize_widescreen_layout_config_json(config, output, &error));
    return output;
}

std::string touch_json(const agy::TouchLayoutPreferences& preferences) {
    std::string output, error;
    REQUIRE(agy::serialize_touch_preferences_json(preferences, output, &error));
    return output;
}

std::string audio_json(const captain::ClassicAudioPackManifest& manifest) {
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << std::setprecision(std::numeric_limits<float>::max_digits10)
           << "{\"format_version\":" << manifest.format_version
           << ",\"pack_name\":" << quote(manifest.pack_name) << ",\"track_overrides\":{";
    bool first = true;
    for (const auto& track : manifest.track_overrides) {
        if (!first) output << ',';
        first = false;
        output << quote(captain::classic_audio_cue_id(track.cue)) << ":{\"path\":" << quote(track.relative_path)
               << ",\"loop_start_sample\":" << track.loop_start_sample << ",\"gain_db\":" << track.gain_db;
        if (track.loop_end_sample) output << ",\"loop_end_sample\":" << *track.loop_end_sample;
        output << '}';
    }
    output << "}}";
    return output.str();
}

agy::ModPackManifest mod_fixture() {
    agy::ModPackManifest pack;
    pack.pack_id = "creator.integration";
    pack.version = {1, 2, 3};
    pack.title = {"Five passes", u8"خمس تمريرات", u8"五回のパス"};
    pack.description = {"Synthetic integration fixture", u8"اختبار تكامل", u8"統合テスト"};
    pack.author = "Creator integration tests";
    pack.license = "CC0-1.0";
    pack.layers.rules_path = "rules/original.json";
    pack.layers.roster_path = "roster/players.json";
    pack.layers.events_path = "events/training.json";
    pack.layers.dialogue_path = "scenes/training.json";
    pack.layers.sprites_path = "assets/characters.json";
    pack.layers.audio_path = "audio/audio_pack.json";
    pack.layers.shader_path = "shaders/presentation.json";
    return pack;
}

agy::ScriptPack script_fixture() {
    agy::ScriptPack pack;
    pack.variables = {{"passes", agy::ScriptType::integer, 0, 100, 0, true},
                      {"stamina", agy::ScriptType::integer, 0, 1000, 80, true},
                      {"reward", agy::ScriptType::integer, 0, 1000, 0, true},
                      {"completed", agy::ScriptType::boolean, 0, 1, 0, true}};
    pack.scripts = {{"kickoff", agy::ScriptHook::on_kickoff, true, "stamina = stamina - 3;"},
                    {"pass", agy::ScriptHook::on_custom_qol, true, "passes = passes + 1; completed = passes >= 5;"},
                    {"reward", agy::ScriptHook::on_goal, true, "if (completed && reward == 0) reward = 125;"}};
    return pack;
}

std::int64_t script_value(const agy::ScriptContext& context, std::string_view name) {
    for (std::size_t n = 0; n < context.variables.size(); ++n) {
        if (context.variables[n].name == name) return context.values.at(n);
    }
    throw std::runtime_error("Missing script variable: " + std::string(name));
}

captain::ClassicEventTriggerGraph graph_fixture() {
    using namespace captain;
    ClassicEventTriggerGraph graph;
    graph.graph_id = "training";
    ClassicStatThresholdCondition threshold;
    threshold.stat = ClassicStatThresholdKind::passes_completed;
    threshold.side = ClassicTriggerTeamSide::home;
    threshold.op = ClassicComparisonOp::ge;
    threshold.value = 5;
    ClassicTriggerRule rule;
    rule.rule_id = "five-passes";
    rule.priority = 50;
    rule.when = ClassicTriggerCondition::make_all_of({
        ClassicTriggerCondition::make_match_event(ClassicMatchEventKind::pass_completed),
        ClassicTriggerCondition::make_stat_threshold(threshold)});
    rule.then = {ClassicTriggerAction::play_cutscene("training-scene"),
                 ClassicTriggerAction::show_banner_dialogue(10, 60, {"Well done!", u8"أحسنت يا ماجد!", u8"よくやった！"}),
                 ClassicTriggerAction::switch_audio_track("title_theme"),
                 ClassicTriggerAction::switch_shader_preset("crisp_pixel"),
                 ClassicTriggerAction::complete_objective("five-passes", 125, {"Complete", u8"اكتمل", u8"完了"})};
    graph.rules.push_back(rule);
    graph.validate();
    return graph;
}

captain::ClassicModPackManifest roster_fixture() {
    captain::ClassicModPackManifest pack;
    pack.mod_id = "integration-roster";
    pack.version = "1.0.0";
    pack.title = {"Training roster", u8"فريق التدريب", u8"練習チーム"};
    pack.author = "Integration tests";
    captain::ClassicTeamMod team;
    team.team_id = 1;
    team.team_name = {"Creators", u8"المبدعون", u8"クリエイター"};
    for (std::uint8_t id = 1; id <= 11; ++id) {
        captain::ClassicPlayerMod player;
        player.actor_id = id;
        player.display_name = {"Player " + std::to_string(id), u8"ماجد", u8"翼"};
        player.base_guts = 100;
        player.guts_per_level = 5;
        player.shot = 30;
        player.shot_per_level = 2;
        if (id == 1) player.player_type_flags = captain::kClassicPlayerFlagGoalkeeper;
        pack.players.push_back(player);
        team.starting_actor_ids[static_cast<std::size_t>(id - 1u)] = id;
    }
    pack.teams.push_back(team);
    pack.validate();
    return pack;
}

agy::CharacterAssetProfile base_character() {
    agy::CharacterAssetProfile profile;
    profile.names = {"Classic", u8"كلاسيكي", u8"クラシック"};
    profile.kit_palette = {{"jersey", 0x112233FFu}};
    profile.field_clips[agy::FieldAnimation::pass] = {{"assets/pass0.png", "assets/pass1.png"}, 2, true};
    profile.portraits[agy::PortraitExpression::neutral] = "assets/default.png";
    profile.cinema_layers["face"] = "assets/face.png";
    profile.special_moves[7] = {"assets/shot.png", "assets/shot.wav", "assets/theme.ogg"};
    return profile;
}

agy::CharacterAssetCatalog character_fixture() {
    auto profile = base_character();
    profile.character_id = 10;
    profile.names = {"Majid", u8"ماجد", u8"翼"};
    profile.portraits[agy::PortraitExpression::determined] = "assets/majid.png";
    return {{profile}};
}

agy::SceneDocument scene_fixture() {
    agy::SceneDocument document;
    document.id = "training-scene";
    document.duration_ticks = 12;
    agy::SceneLayerTrack layer;
    layer.id = "hero";
    layer.kind = agy::SceneLayerKind::portrait;
    layer.asset_path = "assets/majid.png";
    layer.keyframes = {{0, 0, 20, 10000, 10000, false, false, 0, agy::SceneEasing::linear},
                       {10, 100, 40, 20000, 4000, true, false, 1, agy::SceneEasing::step}};
    document.layers.push_back(layer);
    document.camera_track = {{0, 0, 0, 10000, 0, 0, agy::SceneEasing::linear},
                             {10, 20, 10, 20000, 0, 0, agy::SceneEasing::step}};
    document.audio_cues = {{"theme", 0, "assets/theme.wav", ""}, {"cheer", 5, "", "assets/cheer.wav"}};
    agy::SceneDialogueCue cue;
    cue.id = "congratulations";
    cue.start_tick = 2;
    cue.end_tick = 8;
    cue.speaker = {"Majid", u8"ماجد", u8"翼"};
    cue.text = {"Five passes: 125 XP!", u8"خمس تمريرات: 125 نقطة!", u8"五回のパス：125ポイント！"};
    cue.choices = {{"again", {"Again", u8"مرة أخرى", u8"もう一度"}, "start"}};
    document.dialogue_cues.push_back(cue);
    document.markers = {{"start", 0}};
    return document;
}

captain::ClassicStoryScript story_fixture() {
    captain::ClassicStoryScript script;
    script.script_id = "training-story";
    script.entry_scene_id = "training-scene";
    captain::ClassicStoryScene scene;
    scene.scene_id = script.entry_scene_id;
    scene.background_key = "training-ground";
    scene.provenance = captain::ClassicStoryProvenance::custom_script;
    captain::ClassicDialogueLine line;
    line.active_slot = captain::ClassicPortraitSlot::right;
    line.right_portrait = {"assets/majid.png", "determined", false};
    line.speaker = {"Majid", u8"ماجد", u8"翼"};
    line.body = {"Five passes: 125 XP!", u8"خمس تمريرات: 125 نقطة!", u8"五回のパス：125ポイント！"};
    scene.lines.push_back(line);
    script.scenes.push_back(scene);
    return script;
}

agy::CoopSessionRoster coop_fixture(bool include_teammate = true) {
    agy::CoopSessionRoster roster;
    REQUIRE(roster.add_participant({1, u8"ماجد", agy::ParticipantRole::HomePrimary,
        agy::ConnectionState::Connected, agy::ControlPolicy::BallControlAndMenus, true}));
    REQUIRE(roster.add_participant({2, u8"翼", agy::ParticipantRole::AwayPrimary,
        agy::ConnectionState::Connected, agy::ControlPolicy::BallControlAndMenus, true}));
    if (include_teammate) REQUIRE(roster.add_participant({3, "Coop", agy::ParticipantRole::HomeCoop,
        agy::ConnectionState::Connected, agy::ControlPolicy::ActiveCarrierOnly, true}));
    REQUIRE(roster.add_participant({4, "Viewer", agy::ParticipantRole::Spectator,
        agy::ConnectionState::Connected, agy::ControlPolicy::ReadOnlySpectator, false}));
    return roster;
}

agy::CampaignSaveSlots save_fixture() {
    agy::CampaignSaveSlots slots;
    agy::CampaignSaveRecord record;
    record.campaign.current_stage = 6;
    record.campaign.total_matches_played = 2;
    record.campaign.player_levels[10] = 12;
    record.campaign.campaign_xp[1][9] = 125;
    record.difficulty = agy::DifficultyProfileId::original;
    record.difficulty_fingerprint = agy::compute_ruleset_fingerprint(agy::builtin_difficulty_profile(record.difficulty));
    record.saved_timestamp_utc = 1796169600u;
    record.label = u8"تدريب ماجد 125";
    REQUIRE(slots.write_slot(2, record) == agy::SaveSlotsError::ok);
    return slots;
}

agy::ReplayLibrary replay_fixture(std::uint32_t frames = 10) {
    agy::ReplayEntry entry;
    entry.recording_id = "creator-training";
    entry.title = u8"تدريب ماجد";
    entry.recorded_timestamp_utc = 1796169600u;
    entry.home_team_id = 1;
    entry.away_team_id = 2;
    entry.total_input_frames = frames;
    entry.aspect_ratio = agy::ReplayAspectRatio::ratio_16_9;
    entry.provenance = agy::ReplayProvenance::provisional_demo;
    // Synthetic metadata digest, not a claim of an original match recording.
    entry.final_state_sha256 = std::string(64, 'a');
    entry.bookmarks = {{0, agy::ReplayBookmarkKind::kickoff, "Kickoff"},
                      {frames - 1u, agy::ReplayBookmarkKind::full_time, u8"اكتمل التدريب"}};
    agy::ReplayLibrary library;
    REQUIRE(library.add_entry(entry) == agy::ReplayTheaterError::ok);
    return library;
}

template<class Type, class Reader, class Writer>
void json_fuzz(const char* name, const Type& fixture, Reader read, Writer write) {
    const auto canonical = write(fixture);
    Type parsed{};
    REQUIRE(read(canonical, parsed));
    REQUIRE(write(parsed) == canonical);
    REQUIRE(read(" \t\r\n" + canonical + " \n", parsed));
    REQUIRE(write(parsed) == canonical);
    std::size_t accepted = 0, rejected = 0;
    const auto check_case = [&](const std::string& text, bool must_reject, std::size_t index) {
        case_name = std::string(name) + " case=" + std::to_string(index) + " seed=" + std::to_string(fuzz_seed);
        Type first = fixture, second = fixture;
        const bool a = read(text, first);
        const bool b = read(text, second);
        REQUIRE(a == b);
        if (must_reject) REQUIRE(!a);
        if (!a) {
            ++rejected;
            REQUIRE(write(first) == canonical);
            REQUIRE(write(second) == canonical);
        } else {
            ++accepted;
            const auto normalized = write(first);
            REQUIRE(write(second) == normalized);
            Type roundtrip{};
            REQUIRE(read(normalized, roundtrip));
            REQUIRE(write(roundtrip) == normalized);
        }
    };
    std::size_t index = 0;
    // Exhaust every proper prefix, including truncations within UTF-8 scalars,
    // escape sequences, numbers and nested arrays/objects.
    for (std::size_t n = 0; n < canonical.size(); ++n) check_case(canonical.substr(0, n), true, index++);
    for (const auto& suffix : {std::string("x"), std::string("{}"), std::string(1, '\0')})
        check_case(canonical + suffix, true, index++);
    const std::vector<std::string> malformed = {
        "{\"x\":}", "{\"x\":01}", "{\"x\":1e+}", "{\"x\":NaN}", "{\"x\":Infinity}",
        "{\"x\":true,}", "{\"x\":\"\\uD800\"}", "{\"x\":\"\\uDC00\"}",
        "{\"x\":\"\\q\"}", "{\"x\":\"\n\"}", "{\"x\":[1,]}",
        "{\"x\":\"\xC0\xAF\"}", "{\"x\":\"\xED\xA0\x80\"}"};
    for (const auto& text : malformed) check_case(text, true, index++);
    FuzzRandom random;
    for (std::size_t n = 0; n < 256; ++n) {
        std::string text = canonical;
        const auto position = random.index(text.size());
        switch (n % 5u) {
            case 0: text[position] = static_cast<char>(random.next() & 0xFFu); break;
            case 1: text.erase(position, 1); break;
            case 2: text.insert(position, 1, static_cast<char>(random.next() & 0xFFu)); break;
            case 3: text.resize(position); break;
            default: text.assign(random.index(128u), '\0');
                for (auto& byte : text) byte = static_cast<char>(random.next() & 0xFFu); break;
        }
        check_case(text, false, index++);
    }
    REQUIRE(rejected >= canonical.size() + malformed.size() + 3u);
    std::cout << "  " << name << ": " << rejected << " rejected, " << accepted << " valid mutations\n";
}

template<class Type, class Reader, class Writer>
void binary_fuzz(const char* name, const Type& fixture, Reader read, Writer write, bool has_crc) {
    const Bytes canonical = write(fixture);
    Type parsed = fixture;
    REQUIRE(read(canonical, parsed));
    REQUIRE(write(parsed) == canonical);
    std::size_t rejected = 0, accepted = 0, index = 0;
    const auto check_case = [&](const Bytes& bytes, bool must_reject) {
        case_name = std::string(name) + " case=" + std::to_string(index++) + " seed=" + std::to_string(fuzz_seed);
        Type a = fixture, b = fixture;
        const bool first = read(bytes, a), second = read(bytes, b);
        REQUIRE(first == second);
        if (must_reject) REQUIRE(!first);
        if (!first) {
            ++rejected;
            REQUIRE(write(a) == canonical);
            REQUIRE(write(b) == canonical);
        } else {
            ++accepted;
            const auto normalized = write(a);
            REQUIRE(write(b) == normalized);
            Type roundtrip = fixture;
            REQUIRE(read(normalized, roundtrip));
            REQUIRE(write(roundtrip) == normalized);
        }
    };
    for (std::size_t n = 0; n < canonical.size(); ++n)
        check_case(Bytes(canonical.begin(), canonical.begin() + static_cast<std::ptrdiff_t>(n)), true);
    Bytes trailing = canonical;
    trailing.push_back(0);
    check_case(trailing, true);
    // Every bit of every byte, including the checksum. CRC-repaired mutations
    // additionally reach structural/semantic validation behind the CRC gate.
    for (std::size_t n = 0; n < canonical.size(); ++n) {
        for (unsigned bit = 0; bit < 8u; ++bit) {
            auto bytes = canonical;
            bytes[n] ^= static_cast<std::uint8_t>(1u << bit);
            check_case(bytes, has_crc);
            if (has_crc && n + 4u < canonical.size()) {
                repair_crc(bytes);
                check_case(bytes, false);
            }
        }
    }
    FuzzRandom random;
    for (std::size_t n = 0; n < 128; ++n) {
        Bytes bytes(random.index(192u));
        for (auto& byte : bytes) byte = static_cast<std::uint8_t>(random.next());
        check_case(bytes, false);
    }
    REQUIRE(rejected >= canonical.size() + 1u);
    std::cout << "  " << name << ": " << rejected << " rejected, " << accepted << " valid mutations\n";
}

std::filesystem::path scratch_directory() {
    const auto expected = std::filesystem::weakly_canonical(
        std::filesystem::temp_directory_path() / "codex-scratch-platform-integration");
    REQUIRE(std::filesystem::current_path() == expected ||
            std::filesystem::equivalent(std::filesystem::current_path(), expected));
    return expected;
}

void write_bytes(const std::filesystem::path& path, const Bytes& bytes) {
    REQUIRE(path.parent_path() == scratch_directory());
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    REQUIRE(file.good());
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    file.close();
    REQUIRE(file.good());
}

void write_text(const std::filesystem::path& path, const std::string& text) {
    write_bytes(path, Bytes(text.begin(), text.end()));
}

Bytes wav_fixture() {
    Bytes bytes{'R', 'I', 'F', 'F'};
    append_le(bytes, 44, 4); // RIFF payload size: 36 + eight PCM bytes.
    bytes.insert(bytes.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    append_le(bytes, 16, 4); append_le(bytes, 1, 2); append_le(bytes, 1, 2);
    append_le(bytes, 44100, 4); append_le(bytes, 88200, 4);
    append_le(bytes, 2, 2); append_le(bytes, 16, 2);
    bytes.insert(bytes.end(), {'d', 'a', 't', 'a'});
    append_le(bytes, 8, 4);
    for (const auto sample : {0u, 16384u, 32767u, 49152u}) append_le(bytes, sample, 2);
    return bytes;
}

std::vector<captain::ClassicParticipantSlot> net_roster() {
    using namespace captain;
    return {{1, u8"ماجد", ClassicTeamSide::home, ClassicParticipantRole::captain, 0x07FFu, true, true, 0},
            {2, u8"翼", ClassicTeamSide::away, ClassicParticipantRole::captain, 0x07FFu, true, true, 0},
            {4, "Viewer", ClassicTeamSide::spectator, ClassicParticipantRole::spectator, 0, true, false, 0}};
}

captain::ClassicSessionConfig net_config() {
    captain::ClassicSessionConfig config;
    config.engine_build_id = "creator-integration-v1";
    config.input_delay_frames = 0;
    config.hash_interval_frames = 1;
    config.rng_seed = 0x12345678u;
    config.ruleset_crc32 = 0x76543210u;
    config.mod_pack_crc32 = 0x10203040u;
    return config;
}

captain::ClassicHandshakeRequest handshake(const captain::ClassicSessionConfig& config) {
    captain::ClassicHandshakeRequest request;
    request.protocol_version = config.protocol_version;
    request.engine_build_id = config.engine_build_id;
    request.mode = config.mode;
    request.difficulty = config.difficulty;
    request.ruleset_crc32 = config.ruleset_crc32;
    request.mod_pack_crc32 = config.mod_pack_crc32;
    request.expected_rng_seed = config.rng_seed;
    request.aspect_policy = config.aspect_policy;
    request.input_delay_frames = config.input_delay_frames;
    request.participant_tag = u8"翼";
    return request;
}

// The network kernel is transport/simulation agnostic. These callbacks run the
// actual script/event modules; they are a synthetic Creator workflow, not a
// replacement football simulation or an emulated original.
struct PlatformSimulation {
    agy::ScriptHookRegistry scripts;
    agy::ScriptContext context;
    captain::ClassicEventTriggerGraph graph = graph_fixture();
    captain::ClassicTriggerRuntimeState triggers = graph.create_runtime_state();
    std::vector<captain::ClassicFiredTriggerEffect> effects;
    PlatformSimulation() {
        agy::ScriptError error;
        const auto pack = script_fixture();
        REQUIRE(scripts.load(pack, error));
        // Registries normalize variable order; contexts must use that schema.
        REQUIRE(agy::make_script_context(scripts.variables(), context, error));
        REQUIRE(scripts.run(agy::ScriptHook::on_kickoff, context).ok);
    }
    Bytes save() const {
        Bytes bytes;
        for (const auto value : context.values) append_le(bytes, static_cast<std::uint64_t>(value), 8);
        const auto state = triggers.serialize_state();
        bytes.insert(bytes.end(), state.begin(), state.end());
        return bytes;
    }
    captain::ClassicSimulationAdapter adapter() {
        captain::ClassicSimulationAdapter result;
        result.save_state = [this] { return save(); };
        result.hash_state = [this] { const auto bytes = save(); return reference_crc32(bytes.data(), bytes.size()); };
        result.load_state = [this](const Bytes& bytes) {
            const auto prefix = context.values.size() * 8u;
            if (bytes.size() < prefix) return false;
            auto candidate = context;
            for (std::size_t n = 0; n < candidate.values.size(); ++n) {
                std::uint64_t value = 0;
                for (unsigned i = 0; i < 8u; ++i) value |= std::uint64_t{bytes[n * 8u + i]} << (8u * i);
                if (value > static_cast<std::uint64_t>(candidate.variables[n].maximum)) return false;
                candidate.values[n] = static_cast<std::int64_t>(value);
            }
            try {
                auto state = captain::deserialize_state(Bytes(bytes.begin() + static_cast<std::ptrdiff_t>(prefix), bytes.end()));
                context = std::move(candidate);
                triggers = std::move(state);
                return true;
            } catch (const std::invalid_argument&) { return false; }
        };
        result.routing_context = [] { return captain::ClassicCoopRoutingContext{}; };
        result.step_frame = [this](std::uint32_t frame, const captain::ClassicRoutedFrameInputs& input) {
            if ((input.home.pressed & agy::kTouchButtonA) != 0) {
                REQUIRE(scripts.run(agy::ScriptHook::on_custom_qol, context).ok);
                captain::ClassicMatchObservation observation;
                observation.event = captain::ClassicMatchEventKind::pass_completed;
                observation.clock_ticks = frame;
                observation.stats.teams[0].passes_completed = static_cast<std::uint16_t>(script_value(context, "passes"));
                auto fired = graph.evaluate_triggers(observation, triggers);
                effects.insert(effects.end(), fired.begin(), fired.end());
                REQUIRE(scripts.run(agy::ScriptHook::on_goal, context).ok);
            }
        };
        return result;
    }
};

void creator_workflow() {
    using namespace captain;
    const auto scratch = scratch_directory();
    std::string error;
    agy::ModPackManifest manifest;
    REQUIRE(agy::parse_manifest_json(agy::serialize_manifest_json(mod_fixture()), manifest, error));
    agy::ModOverlayManager overlay;
    const auto classic_fingerprint = overlay.compute_stack_fingerprint();
    REQUIRE(overlay.mount_pack(manifest, 10, true, error));
    REQUIRE(!overlay.is_pure_classic() && overlay.active_count() == 1u);
    for (std::size_t n = 0; n < agy::kAssetLayerCount; ++n) {
        const auto kind = static_cast<agy::AssetLayerKind>(n);
        const auto layer = overlay.resolve_layer(kind);
        REQUIRE(layer.overridden && layer.pack_id == manifest.pack_id);
        REQUIRE(layer.relative_path == manifest.layers.path_for(kind));
    }
    const auto mounted_fingerprint = overlay.compute_stack_fingerprint();
    REQUIRE(mounted_fingerprint != classic_fingerprint);
    auto invalid_manifest = manifest;
    invalid_manifest.pack_id = "../escape";
    REQUIRE(!overlay.mount_pack(invalid_manifest, 100, true, error));
    REQUIRE(overlay.compute_stack_fingerprint() == mounted_fingerprint);

    agy::QolSettings settings = agy::make_default_qol_settings();
    settings.language = agy::Language::AR;
    settings.aspect_ratio = agy::AspectRatio::Ratio16x9;
    agy::FrontEndShell shell(settings);
    REQUIRE(shell.is_rtl() && !shell.current_title().empty());
    shell.navigate_to(agy::FrontEndScreen::ModManagerMenu);
    REQUIRE(shell.handle_input(agy::NavInput::Confirm).kind == agy::ShellActionKind::ToggleModPack);
    shell.navigate_to(agy::FrontEndScreen::ExhibitionSetup);
    REQUIRE(shell.exhibition().aspect_ratio == settings.aspect_ratio);

    const auto difficulty = agy::builtin_difficulty_profile(agy::DifficultyProfileId::original);
    REQUIRE(agy::is_rom_faithful_default(difficulty));
    const auto rules = ClassicLogicRuleset::from_preset(ClassicDifficultyPreset::original);
    REQUIRE(rules.is_original_exact());
    const auto roster = roster_fixture();
    const auto player = roster.evaluate_player_stats_at_level(10, 12);
    REQUIRE(player.guts == 160 && player.shot == 54);
    REQUIRE(agy::apply_stamina_drain(3, difficulty, true) == 3);

    auto config = net_config();
    config.ruleset_crc32 = rules.deterministic_crc32();
    config.mod_pack_crc32 = classic_net_crc32(agy::serialize_manifest_json(manifest) + script_json(script_fixture()));
    const auto request = handshake(config);
    REQUIRE(check_handshake_compatibility(config, request) == ClassicRejectReason::none);
    PlatformSimulation home_simulation, away_simulation;
    ClassicNetSession home(17, config, 1, net_roster()), away(17, config, 2, net_roster());
    auto home_adapter = home_simulation.adapter(), away_adapter = away_simulation.adapter();
    home.initialize_match(home_adapter.hash_state(), home_adapter.save_state());
    away.initialize_match(away_adapter.hash_state(), away_adapter.save_state());
    auto coop = coop_fixture(false);
    REQUIRE(coop.is_all_ready());
    REQUIRE(coop.ready_summary().active_players == 2u && coop.ready_summary().spectators == 1u);
    for (std::uint32_t frame = 0; frame < 10; ++frame) {
        const std::uint8_t mask = (frame % 2u == 0u) ? agy::kTouchButtonA : std::uint8_t{0};
        const ClientButtonSample home_sample{mask, mask};
        const ClientButtonSample away_sample{agy::kTouchButtonRight, frame == 0u ? agy::kTouchButtonRight : std::uint8_t{0}};
        const auto outgoing_home = home.submit_local_input(home_sample);
        const auto outgoing_away = away.submit_local_input(away_sample);
        REQUIRE(outgoing_home && outgoing_away);
        REQUIRE(away.receive_wire_bytes(encode_classic_wire_packet(*outgoing_home)).ok());
        REQUIRE(home.receive_wire_bytes(encode_classic_wire_packet(*outgoing_away)).ok());
        const auto a = home.try_advance_lockstep(home_adapter), b = away.try_advance_lockstep(away_adapter);
        REQUIRE(a.advanced && b.advanced && a.frame_executed == frame && b.frame_executed == frame);
        const std::vector<agy::ParticipantFrameInput> inputs{{1, mask}, {2, agy::kTouchButtonRight}, {4, 0xFFu}};
        REQUIRE(agy::resolve_team_input(coop, {}, inputs).buttons == a.routed_inputs.home.held);
        agy::InputArbitrationContext away_context;
        away_context.team = agy::TeamSide::Away;
        REQUIRE(agy::resolve_team_input(coop, away_context, inputs).buttons == a.routed_inputs.away.held);
        REQUIRE(home_adapter.save_state() == away_adapter.save_state());
        for (const auto& packet : home.drain_outgoing_packets()) REQUIRE(away.receive_wire_bytes(encode_classic_wire_packet(packet)).ok());
        for (const auto& packet : away.drain_outgoing_packets()) REQUIRE(home.receive_wire_bytes(encode_classic_wire_packet(packet)).ok());
        REQUIRE(!home.desync_info().detected && !away.desync_info().detected);
    }
    REQUIRE(script_value(home_simulation.context, "passes") == 5);
    REQUIRE(script_value(home_simulation.context, "stamina") == 77);
    REQUIRE(script_value(home_simulation.context, "reward") == 125);
    REQUIRE(script_value(home_simulation.context, "completed") == 1);
    REQUIRE(home_simulation.effects.size() == 5u);
    REQUIRE(home_simulation.triggers.awarded_xp_total == 125u);
    REQUIRE(home_simulation.triggers.has_awarded_objective("five-passes"));
    REQUIRE(home_simulation.triggers.active_audio_track == "title_theme");
    REQUIRE(home_simulation.triggers.active_shader_preset == settings.shader_preset_id);
    REQUIRE(home.confirmed_frame() == 10 && away.confirmed_frame() == 10);
    REQUIRE(home.last_verified_hash_frame() == 10 && away.last_verified_hash_frame() == 10);

    agy::CharacterAssetCatalog characters;
    REQUIRE(agy::try_parse_character_asset_catalog_json(
        agy::serialize_character_asset_catalog_json(character_fixture()), characters, error));
    agy::CharacterAssetProfile custom;
    custom.character_id = 10;
    custom.names.ar = u8"الكابتن ماجد";
    custom.special_moves[7].sfx = "assets/custom-shot.wav";
    const agy::CharacterAssetResolver resolver(base_character(), characters, {{custom}});
    const auto resolved = resolver.resolve(player.actor_id);
    REQUIRE(resolved.display_name(agy::CharacterLanguage::ar).text == u8"الكابتن ماجد");
    REQUIRE(resolved.display_name(agy::CharacterLanguage::ar).right_to_left);
    REQUIRE(resolved.names.en == "Majid");
    REQUIRE(resolver.resolve_special_move(10, 7).sfx == "assets/custom-shot.wav");
    REQUIRE(resolver.resolve_special_move(10, 7).bgm == "assets/theme.ogg");
    REQUIRE(resolver.resolve(999).names.en == "Classic");
    agy::CharacterAnimationController animation(resolver);
    REQUIRE(animation.at_tick(10, agy::FieldAnimation::pass, 3)->frame == "assets/pass1.png");

    agy::SceneDocument document;
    REQUIRE(agy::parse_scene_document_json(scene_json(scene_fixture()), document, error));
    const auto& cutscene_action = std::get<ClassicPlayCutsceneAction>(home_simulation.effects[0].action);
    REQUIRE(document.id == cutscene_action.scene_id);
    document.layers[0].asset_path = *resolver.resolve_portrait(10, agy::PortraitExpression::determined);
    agy::ScenePlaybackController director(document);
    const auto middle = director.seek(5);
    REQUIRE(middle.layers[0].value.x == 50 && middle.layers[0].value.y == 30);
    REQUIRE(middle.layers[0].value.scale_bp == 15000 && middle.layers[0].value.opacity_bp == 7000);
    REQUIRE(middle.camera.value.pan_x == 10 && middle.dialogue[0].ar_rtl);
    REQUIRE(middle.dialogue[0].cue.text.ar == u8"خمس تمريرات: 125 نقطة!");
    REQUIRE(director.snapshot().audio_cues.empty()); // Scrubbing must not replay SFX.
    REQUIRE(director.choose("congratulations", "again").tick == 0);
    REQUIRE(director.play().active_bgm == "assets/theme.wav");
    for (int i = 0; i < 5; ++i) (void)director.advance();
    REQUIRE(director.tick() == 5);
    director.loop_range(2, 6);
    (void)director.seek(5);
    REQUIRE(director.step_forward().tick == 2);

    agy::WidescreenLayoutConfig classic_config, wide_config;
    wide_config.mode = agy::WidescreenLayoutMode::Widescreen16x9SideHud;
    const auto classic = agy::compute_widescreen_layout(640, 480, classic_config, false);
    const auto wide = agy::compute_widescreen_layout(1280, 720, wide_config, shell.is_rtl());
    agy::AspectInvarianceReport report;
    REQUIRE(agy::verify_aspect_invariance(classic, wide, &report, &error));
    REQUIRE(report.pitch_points_checked == 15360u && report.pass_distance_checks == 76800u);
    REQUIRE(report.defender_reach_checks == 460800u);
    REQUIRE(agy::logical_pitch_distance_squared({48, 80}, {51, 84}) == 25u);
    REQUIRE(agy::logical_defender_reaches({48, 80}, {51, 84}, 25));
    REQUIRE(!agy::logical_defender_reaches({48, 80}, {51, 84}, 24));
    const auto story = parse_classic_story_script_json(serialize_classic_story_script_json(story_fixture()));
    ClassicDialogueLayoutConfig dialogue_layout;
    dialogue_layout.max_columns = static_cast<std::size_t>((std::max)(1, wide.cinema.dialogue.width / 12));
    ClassicTypewriterConfig typewriter;
    typewriter.chars_per_tick = 0;
    ClassicCutsceneRunner runner(story, ClassicLanguage::arabic, dialogue_layout, typewriter);
    runner.tick();
    REQUIRE(runner.current_view().right_to_left && runner.current_view().speaker_logical == u8"ماجد");
    REQUIRE(is_valid_utf8(runner.current_view().body_logical_revealed));
    REQUIRE(shape_arabic_utf8(u8"بب") == u8"\uFE91\uFE90");
    REQUIRE(reorder_bidi_visual_line_utf8(u8"ماجد 125", true).find("125") != std::string::npos);
    const auto cutscene_save = runner.save_binary_state();
    runner.confirm();
    runner.restore_binary_state(cutscene_save);
    REQUIRE(runner.save_binary_state() == cutscene_save);

    auto slots = save_fixture();
    agy::CampaignSaveRecord record;
    REQUIRE(slots.read_slot(2, record) == agy::SaveSlotsError::ok);
    record.campaign.campaign_xp[1][9] = static_cast<std::uint16_t>(home_simulation.triggers.awarded_xp_total);
    REQUIRE(slots.write_slot(7, record) == agy::SaveSlotsError::ok);
    const auto save_path = scratch / "integration-campaign.cmjs";
    REQUIRE(slots.save_file(save_path) == agy::SaveSlotsError::ok);
    agy::CampaignSaveSlots reloaded;
    REQUIRE(reloaded.load_file(save_path) == agy::SaveSlotsError::ok);
    REQUIRE(reloaded.serialize_binary() == slots.serialize_binary());
    REQUIRE(reloaded.read_slot(7, record, agy::compute_ruleset_fingerprint(difficulty)) == agy::SaveSlotsError::ok);
    agy::SaveSlotSummary summary;
    REQUIRE(reloaded.summarize_slot(7, agy::SaveSlotsLocale::ar, summary) == agy::SaveSlotsError::ok);
    REQUIRE(summary.is_rtl && summary.occupied && is_valid_utf8(summary.text));

    const auto journal_bytes = serialize_input_journal(home.export_input_journal());
    ClassicInputJournal journal;
    REQUIRE(deserialize_input_journal(journal_bytes, journal));
    REQUIRE(journal.frames.size() == 10u && journal.config.mod_pack_crc32 == config.mod_pack_crc32);
    PlatformSimulation playback;
    auto playback_adapter = playback.adapter();
    for (const auto& frame : journal.frames) {
        playback_adapter.step_frame(frame.frame, route_classic_coop_inputs(
            frame.frame, journal.participants, frame.inputs, playback_adapter.routing_context()));
    }
    REQUIRE(playback.save() == home_simulation.save());
    auto library = replay_fixture(static_cast<std::uint32_t>(journal.frames.size()));
    write_text(scratch / "integration-replays.json", library.serialize_json());
    std::ifstream replay_file(scratch / "integration-replays.json", std::ios::binary);
    const std::string replay_text{std::istreambuf_iterator<char>(replay_file), std::istreambuf_iterator<char>()};
    agy::ReplayLibrary restored_library;
    REQUIRE(agy::ReplayLibrary::parse_json(replay_text, restored_library) == agy::ReplayTheaterError::ok);
    REQUIRE(restored_library.entries() == library.entries());
    agy::ReplayPlaybackController theater;
    REQUIRE(theater.load(restored_library.entries()[0]) == agy::ReplayTheaterError::ok);
    REQUIRE(theater.seek_next_bookmark() && theater.current_frame() == 9u);
    REQUIRE(theater.set_loop_range(2, 4) == agy::ReplayTheaterError::ok);
    REQUIRE(theater.seek_frame(4) == agy::ReplayTheaterError::ok);
    REQUIRE(theater.play() == agy::ReplayTheaterError::ok);
    REQUIRE(theater.advance_tick() == agy::ReplayTheaterError::ok && theater.current_frame() == 2u);
    REQUIRE(overlay.set_pack_enabled(manifest.pack_id, false, error));
    REQUIRE(overlay.compute_stack_fingerprint() == classic_fingerprint);
}

void json_parser_groups() {
    group("manifest JSON atomic fuzz", [] {
        json_fuzz("manifest", mod_fixture(), [](std::string_view text, agy::ModPackManifest& out) {
            std::string error;
            return agy::parse_manifest_json(text, out, error);
        }, agy::serialize_manifest_json);
    });
    group("script JSON atomic fuzz", [] {
        json_fuzz("scripts", script_fixture(), [](std::string_view text, agy::ScriptPack& out) {
            agy::ScriptError error;
            return agy::script_pack_from_json(text, out, error);
        }, script_json);
    });
    group("event graph JSON atomic fuzz", [] {
        json_fuzz("events", graph_fixture(), value_reader<captain::ClassicEventTriggerGraph>(
            [](std::string_view text) { return captain::parse_trigger_graph_json(text); }),
            [](const auto& graph) { return graph.to_json(0); });
    });
    group("character assets JSON atomic fuzz", [] {
        json_fuzz("characters", character_fixture(), [](std::string_view text, agy::CharacterAssetCatalog& out) {
            std::string error;
            return agy::try_parse_character_asset_catalog_json(text, out, error);
        }, agy::serialize_character_asset_catalog_json);
    });
    group("scene JSON atomic fuzz", [] {
        json_fuzz("scenes", scene_fixture(), [](std::string_view text, agy::SceneDocument& out) {
            std::string error;
            return agy::parse_scene_document_json(text, out, error);
        }, scene_json);
    });
    group("widescreen JSON atomic fuzz", [] {
        agy::WidescreenLayoutConfig config;
        config.mode = agy::WidescreenLayoutMode::Widescreen16x9SideHud;
        json_fuzz("widescreen", config, [](std::string_view text, agy::WidescreenLayoutConfig& out) {
            std::string error;
            return agy::parse_widescreen_layout_config_json(text, out, &error);
        }, widescreen_json);
    });
    group("story JSON atomic fuzz", [] {
        json_fuzz("story", story_fixture(), value_reader<captain::ClassicStoryScript>(
            [](std::string_view text) { return captain::parse_classic_story_script_json(text); }),
            captain::serialize_classic_story_script_json);
    });
    group("save slots JSON atomic fuzz", [] {
        json_fuzz("save slots", save_fixture(), [](std::string_view text, agy::CampaignSaveSlots& out) {
            return agy::CampaignSaveSlots::parse_json(text, out) == agy::SaveSlotsError::ok;
        }, [](const auto& slots) { return slots.serialize_json(); });
    });
    group("replay JSON atomic fuzz", [] {
        json_fuzz("replays", replay_fixture(), [](std::string_view text, agy::ReplayLibrary& out) {
            return agy::ReplayLibrary::parse_json(text, out) == agy::ReplayTheaterError::ok;
        }, [](const auto& library) { return library.serialize_json(); });
    });
    group("coop JSON atomic fuzz", [] {
        json_fuzz("coop", coop_fixture(), [](std::string_view text, agy::CoopSessionRoster& out) {
            agy::CoopError error;
            return agy::deserialize_roster_json(text, out, &error);
        }, agy::serialize_roster_json);
    });
    group("difficulty JSON atomic fuzz", [] {
        json_fuzz("difficulty", agy::builtin_difficulty_profile(agy::DifficultyProfileId::hard),
            [](std::string_view text, agy::DifficultyProfile& out) {
                return agy::deserialize_difficulty_profile_json(text, out).ok();
            }, agy::serialize_difficulty_profile_json);
    });
    group("logic rules JSON atomic fuzz", [] {
        json_fuzz("rules", captain::ClassicLogicRuleset::from_preset(captain::ClassicDifficultyPreset::hard),
            [](std::string_view text, captain::ClassicLogicRuleset& out) {
                return captain::apply_classic_logic_ruleset_json(out, text);
            }, [](const auto& rules) { return rules.to_json(-1); });
    });
    group("generic JSON parser fuzz", [] {
        const auto fixture = captain::parse_classic_json(u8"{\"a\":[1,true,null,\"ماجد\"],\"b\":-12.5}");
        REQUIRE(fixture.ok);
        json_fuzz("generic JSON", fixture.root, [](std::string_view text, captain::ClassicJsonValue& out) {
            auto result = captain::parse_classic_json(text);
            if (!result.ok) return false;
            out = std::move(result.root);
            return true;
        }, [](const auto& value) { return value.dump(-1); });
    });
    group("roster JSON atomic fuzz", [] {
        json_fuzz("roster", roster_fixture(), [](std::string_view text, captain::ClassicModPackManifest& out) {
            captain::ClassicModJsonError error;
            return captain::try_parse_classic_mod_pack_json(text, out, error);
        }, [](const auto& roster) { return roster.to_json(-1); });
    });
    group("audio JSON atomic fuzz", [] {
        const auto fixture = captain::parse_audio_pack_manifest_json(
            u8"{\"format_version\":1,\"pack_name\":\"صوت\",\"track_overrides\":{\"title_theme\":{\"path\":\"theme.wav\",\"loop_start_sample\":0,\"loop_end_sample\":4,\"gain_db\":-3.5}}}");
        json_fuzz("audio", fixture, value_reader<captain::ClassicAudioPackManifest>(
            [](std::string_view text) { return captain::parse_audio_pack_manifest_json(text); }), audio_json);
    });
    group("shader preset JSON atomic fuzz", [] {
        json_fuzz("shader preset", captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crt_scanlines),
            value_reader<captain::ClassicShaderPreset>([](std::string_view text) {
                return captain::parse_classic_shader_preset_json(text);
            }), captain::serialize_classic_shader_preset_json);
    });
    group("shader manifest JSON atomic fuzz", [] {
        captain::ClassicShaderManifest fixture;
        fixture.presets = {captain::builtin_classic_shader_preset(captain::ClassicShaderPresetId::crisp_pixel)};
        json_fuzz("shader manifest", fixture, value_reader<captain::ClassicShaderManifest>([](std::string_view text) {
            return captain::parse_classic_shader_manifest_json(text);
        }), captain::serialize_classic_shader_manifest_json);
    });
    group("touch JSON atomic fuzz", [] {
        agy::TouchLayoutPreferences fixture;
        fixture.left_handed_flip = true;
        json_fuzz("touch", fixture, [](std::string_view text, agy::TouchLayoutPreferences& out) {
            return agy::deserialize_touch_preferences_json(text, out);
        }, touch_json);
    });
    group("frontend JSON atomic fuzz", [] {
        auto fixture = agy::make_default_qol_settings();
        fixture.language = agy::Language::AR;
        fixture.master_volume = 35;
        json_fuzz("frontend", fixture, [](std::string_view text, agy::QolSettings& out) {
            return agy::parse_qol_settings_json(text, out).ok();
        }, agy::serialize_qol_settings_json);
    });
}

void text_and_script_adversaries() {
    agy::SemanticVersion version{7, 8, 9};
    std::string error;
    for (const auto* text : {"", "1", "1.0", "01.2.3", "1.2.3.4", "4294967296.0.0", "1.2.-3", "1.2.3-beta"}) {
        const auto before = version;
        REQUIRE(!agy::parse_semantic_version(text, version, error));
        REQUIRE(version == before && !error.empty());
    }
    std::uint64_t fingerprint = 0x123456789ABCDEF0ULL;
    for (const auto* text : {"", "0x123", "00000000000000000", "ghijklmnopqrstuv"}) {
        REQUIRE(!agy::parse_fingerprint_hex(text, fingerprint));
        REQUIRE(fingerprint == 0x123456789ABCDEF0ULL);
    }
    auto settings = agy::make_default_qol_settings();
    settings.language = agy::Language::JA;
    const auto before_settings = settings;
    for (const auto* text : {"language=ar\nmaster_volume=101", "language=ar\nlanguage=en", "auto_save=1", "language=ar\nunknown=x"}) {
        REQUIRE(!agy::parse_qol_settings_kv(text, settings).ok());
        REQUIRE(settings == before_settings);
    }
    const auto settings_text = agy::serialize_qol_settings_kv(settings);
    agy::QolSettings loaded_settings;
    REQUIRE(agy::parse_qol_settings_kv(settings_text, loaded_settings).ok() && loaded_settings == settings);
    auto difficulty = agy::builtin_difficulty_profile(agy::DifficultyProfileId::hard);
    const auto before_difficulty = difficulty;
    const auto difficulty_text = agy::serialize_difficulty_profile_text(difficulty);
    agy::DifficultyProfile loaded_difficulty;
    REQUIRE(agy::deserialize_difficulty_profile_text(difficulty_text, loaded_difficulty).ok());
    REQUIRE(loaded_difficulty == difficulty);
    for (const auto& text : {std::string{}, difficulty_text + "unknown=1\n", difficulty_text + "id=story\n"}) {
        REQUIRE(!agy::deserialize_difficulty_profile_text(text, difficulty).ok());
        REQUIRE(difficulty == before_difficulty);
    }
    // Text mutations may be valid (e.g. trailing whitespace); require atomicity
    // only when rejected, and validate/roundtrip all accepted profiles.
    FuzzRandom random;
    for (std::size_t n = 0; n < 256; ++n) {
        auto text = difficulty_text;
        text[random.index(text.size())] = static_cast<char>(random.next() & 0xFFu);
        auto a = difficulty, b = difficulty;
        const bool accepted = agy::deserialize_difficulty_profile_text(text, a).ok();
        REQUIRE(agy::deserialize_difficulty_profile_text(text, b).ok() == accepted);
        REQUIRE(a == b);
        if (!accepted) REQUIRE(a == before_difficulty);
        else REQUIRE(agy::validate_difficulty_profile(a) == agy::DifficultyError::none);
    }
    const auto pack = script_fixture();
    agy::ScriptError script_error;
    agy::ScriptProgram sentinel;
    REQUIRE(agy::compile_script("passes = 33;", pack.variables, sentinel, script_error));
    for (const auto* source : {"passes = ;", "missing = 1;", "passes = true;", "if (1) passes=2;", "passes=1", "/* unclosed"}) {
        REQUIRE(!agy::compile_script(source, pack.variables, sentinel, script_error));
        REQUIRE(script_error.code != agy::ScriptErrorCode::none);
        agy::ScriptContext context;
        REQUIRE(agy::make_script_context(pack.variables, context, script_error));
        REQUIRE(agy::run_script(sentinel, context).ok && context.values[0] == 33);
    }
    agy::ScriptContext context;
    REQUIRE(agy::make_script_context(pack.variables, context, script_error));
    const auto before_values = context.values;
    for (const auto* source : {"passes=7; while (true) {};", "passes=7; stamina=1/0;", "passes=101;", "passes=7; stamina=9223372036854775807+1;"}) {
        agy::ScriptProgram program;
        REQUIRE(agy::compile_script(source, pack.variables, program, script_error));
        const auto result = agy::run_script(program, context, 64);
        REQUIRE(!result.ok && result.error.code != agy::ScriptErrorCode::none);
        REQUIRE(context.values == before_values);
    }
    for (unsigned opcode = static_cast<unsigned>(agy::ScriptOp::halt) + 1u; opcode <= 255u; ++opcode) {
        auto program = sentinel;
        program.code[0].op = static_cast<agy::ScriptOp>(opcode);
        REQUIRE(!agy::run_script(program, context).ok && context.values == before_values);
    }
    auto invalid_schema = pack.variables;
    invalid_schema.push_back(invalid_schema[0]);
    REQUIRE(!agy::make_script_context(invalid_schema, context, script_error));
    REQUIRE(context.values == before_values);
    agy::ScriptHookRegistry registry;
    REQUIRE(registry.load(pack, script_error));
    const auto before_fingerprint = registry.fingerprint();
    auto invalid_pack = pack;
    invalid_pack.scripts[0].source = "passes = ;";
    REQUIRE(!registry.load(invalid_pack, script_error));
    REQUIRE(registry.fingerprint() == before_fingerprint);
    REQUIRE(!registry.run(agy::ScriptHook::on_kickoff, context).ok);
    REQUIRE(context.values == before_values); // Non-normalized schema rejected atomically.
    REQUIRE(agy::make_script_context(registry.variables(), context, script_error));
    REQUIRE(registry.run(agy::ScriptHook::on_kickoff, context).ok && script_value(context, "stamina") == 77);
}

void binary_parser_groups() {
    group("save slots binary atomic fuzz", [] {
        binary_fuzz("save binary", save_fixture(), [](const Bytes& bytes, agy::CampaignSaveSlots& out) {
            return agy::CampaignSaveSlots::parse_binary(bytes, out) == agy::SaveSlotsError::ok;
        }, [](const auto& slots) { return slots.serialize_binary(); }, true);
    });
    group("coop binary atomic fuzz", [] {
        binary_fuzz("coop binary", coop_fixture(), [](const Bytes& bytes, agy::CoopSessionRoster& out) {
            agy::CoopError error;
            return agy::deserialize_roster_binary(bytes, out, &error);
        }, agy::serialize_roster_binary, true);
    });
    group("trigger runtime binary atomic fuzz", [] {
        auto graph = graph_fixture();
        auto state = graph.create_runtime_state();
        captain::ClassicMatchObservation observation;
        observation.event = captain::ClassicMatchEventKind::pass_completed;
        observation.stats.teams[0].passes_completed = 5;
        REQUIRE(graph.evaluate_triggers(observation, state).size() == 5u);
        binary_fuzz("trigger binary", state, value_reader<captain::ClassicTriggerRuntimeState>(
            [](const Bytes& bytes) { return captain::deserialize_state(bytes); }),
            [](const auto& value) { return value.serialize_state(); }, true);
    });
    group("cutscene state binary atomic fuzz", [] {
        captain::ClassicCutsceneRunner runner(story_fixture(), captain::ClassicLanguage::arabic);
        runner.tick();
        binary_fuzz("cutscene state", runner.state(), value_reader<captain::ClassicCutsceneState>(
            [](const Bytes& bytes) { return captain::deserialize_classic_cutscene_state(bytes); }),
            captain::serialize_classic_cutscene_state, true);
    });
    group("cutscene restore binary atomic fuzz", [] {
        captain::ClassicCutsceneRunner runner(story_fixture(), captain::ClassicLanguage::arabic);
        runner.tick();
        binary_fuzz("cutscene restore", runner, [](const Bytes& bytes, captain::ClassicCutsceneRunner& out) {
            try { out.restore_binary_state(bytes); return true; }
            catch (const std::invalid_argument&) { return false; }
        }, [](const auto& value) { return value.save_binary_state(); }, true);
    });
}

template<class Type, class Reader, class Writer>
void payload_group(const char* name, const Type& fixture, Reader read, Writer write) {
    group(name, [&] { binary_fuzz(name, fixture, read, write, false); });
}

void network_payload_groups() {
    using namespace captain;
    const auto config = net_config();
    const auto participants = net_roster();
    payload_group("hello request", handshake(config), decode_hello_request_payload, encode_hello_request_payload);
    ClassicHelloAcceptPayload accept;
    accept.session_id = 17;
    accept.assigned_participant_id = 2;
    accept.assigned_side = ClassicTeamSide::away;
    accept.assigned_role = ClassicParticipantRole::captain;
    accept.confirmed_config = config;
    accept.participants = participants;
    payload_group("hello accept", accept, decode_hello_accept_payload, encode_hello_accept_payload);
    payload_group("hello reject", ClassicHelloRejectPayload{ClassicRejectReason::ruleset_mismatch, u8"قواعد مختلفة"},
        decode_hello_reject_payload, encode_hello_reject_payload);
    payload_group("lobby state", ClassicLobbyStatePayload{true, generate_classic_invite_code(7), participants},
        decode_lobby_state_payload, encode_lobby_state_payload);
    payload_group("ready toggle", ClassicReadyTogglePayload{2, true}, decode_ready_toggle_payload, encode_ready_toggle_payload);
    payload_group("match start", ClassicMatchStartPayload{config.rng_seed, config.ruleset_crc32, config.mod_pack_crc32, 0xAABBCCDDu, participants},
        decode_match_start_payload, encode_match_start_payload);
    payload_group("frame input", ClassicFrameInputPayload{1, 2, {0x80, 0x80}, {{1, {0x40, 0x40}}, {0, {0, 0}}}},
        decode_frame_input_payload, encode_frame_input_payload);
    payload_group("frame bundle", ClassicFrameBundlePayload{2, true, {{1, {0x80, 0x80}}, {2, {0x01, 0x01}}}},
        decode_frame_bundle_payload, encode_frame_bundle_payload);
    payload_group("state hash report", ClassicStateHashReportPayload{2, 1, 0xAABBCCDDu},
        decode_state_hash_report_payload, encode_state_hash_report_payload);
    payload_group("desync alert", ClassicDesyncAlertPayload{2, 1, 2, 0xAABBCCDDu, 0x12345678u},
        decode_desync_alert_payload, encode_desync_alert_payload);
    payload_group("catchup request", ClassicCatchupRequestPayload{2, 0}, decode_catchup_request_payload, encode_catchup_request_payload);
    payload_group("catchup snapshot", ClassicCatchupSnapshotPayload{7, 0, 1, 0, 3, 0xAABBCCDDu, {1, 2, 3, 4}},
        decode_catchup_snapshot_payload, encode_catchup_snapshot_payload);
    payload_group("disconnect notice", ClassicDisconnectNoticePayload{2, 3, 9},
        decode_disconnect_notice_payload, encode_disconnect_notice_payload);
    payload_group("ping pong", ClassicPingPongPayload{0x12345678u, 1234567890123456ULL},
        decode_ping_pong_payload, encode_ping_pong_payload);
    group("input journal binary atomic fuzz", [&] {
        ClassicInputJournal journal;
        journal.session_id = 17;
        journal.config = config;
        journal.participants = participants;
        journal.base_snapshot_bytes = {1, 2, 3, 4};
        journal.base_snapshot_hash_crc32 = classic_net_crc32(journal.base_snapshot_bytes);
        journal.frames = {{0, {{1, {0x80, 0x80}}, {2, {0x01, 0x01}}}, 0x0007u},
                          {1, {{1, {0x00, 0x00}}, {2, {0x01, 0x00}}}, 0x0007u}};
        binary_fuzz("journal", journal, deserialize_input_journal, serialize_input_journal, true);
    });
}

void wire_and_session_atomicity() {
    using namespace captain;
    const std::string check_vector = "123456789";
    REQUIRE(reference_crc32(reinterpret_cast<const std::uint8_t*>(check_vector.data()), check_vector.size()) == 0xCBF43926u);
    REQUIRE(classic_net_crc32(check_vector) == 0xCBF43926u);
    ClassicWirePacket packet;
    packet.type = ClassicPacketType::frame_input;
    packet.session_id = 17;
    packet.packet_seq = 3;
    packet.payload = encode_frame_input_payload({2, 0, {0x40, 0x40}, {}});
    const auto wire = encode_classic_wire_packet(packet);
    auto config = net_config();
    PlatformSimulation simulation;
    auto adapter = simulation.adapter();
    ClassicNetSession session(17, config, 1, net_roster());
    session.initialize_match(adapter.hash_state(), adapter.save_state());
    (void)session.drain_outgoing_packets();
    const auto before_journal = serialize_input_journal(session.export_input_journal());
    const auto before_state = simulation.save();
    const auto check_rejected = [&](const Bytes& bytes) {
        const auto decoded = decode_classic_wire_packet(bytes);
        REQUIRE(!decoded.ok() && decoded.bytes_consumed == 0u);
        auto buffer = bytes;
        REQUIRE(extract_classic_wire_packet(buffer).status == decoded.status);
        REQUIRE(buffer == bytes);
        REQUIRE(!session.receive_wire_bytes(bytes).ok());
        REQUIRE(serialize_input_journal(session.export_input_journal()) == before_journal);
        REQUIRE(simulation.save() == before_state);
        REQUIRE(session.live_frame() == 0 && session.confirmed_frame() == 0);
        REQUIRE(session.status() == ClassicSessionStatus::running);
        REQUIRE(session.drain_outgoing_packets().empty());
    };
    for (std::size_t n = 0; n < wire.size(); ++n)
        check_rejected(Bytes(wire.begin(), wire.begin() + static_cast<std::ptrdiff_t>(n)));
    for (std::size_t n = 0; n < wire.size(); ++n) {
        for (unsigned bit = 0; bit < 8u; ++bit) {
            auto corrupted = wire;
            corrupted[n] ^= static_cast<std::uint8_t>(1u << bit);
            check_rejected(corrupted);
        }
    }
    REQUIRE(!decode_classic_wire_packet(nullptr, 1).ok());
    auto stream = wire;
    stream.insert(stream.end(), wire.begin(), wire.end());
    REQUIRE(extract_classic_wire_packet(stream).bytes_consumed == wire.size());
    REQUIRE(stream == wire);
    REQUIRE(extract_classic_wire_packet(stream).ok() && stream.empty());
    REQUIRE(session.receive_wire_bytes(wire).ok());
    // CRC-valid but semantically malformed messages must preserve all session
    // inputs. Follow failures with valid input/advancement to catch hidden writes.
    for (const auto* kind : {"wrong-session", "unknown-player", "spectator", "invalid-buttons", "truncated-payload"}) {
        auto bad = packet;
        const std::string label = kind;
        if (label == "wrong-session") ++bad.session_id;
        if (label == "unknown-player") bad.payload = encode_frame_input_payload({99, 0, {0x80, 0x80}, {}});
        if (label == "spectator") bad.payload = encode_frame_input_payload({4, 0, {0x80, 0x80}, {}});
        if (label == "invalid-buttons") bad.payload = encode_frame_input_payload({2, 0, {0x00, 0x80}, {}});
        if (label == "truncated-payload") bad.payload.pop_back();
        const auto before = serialize_input_journal(session.export_input_journal());
        REQUIRE(!session.receive_packet(bad));
        REQUIRE(serialize_input_journal(session.export_input_journal()) == before);
        REQUIRE(session.live_frame() == 0 && session.confirmed_frame() == 0);
    }
    REQUIRE(session.submit_input_for_frame(0, 1, {0x80, 0x80}));
    REQUIRE(session.try_advance_lockstep(adapter).advanced);
    REQUIRE(script_value(simulation.context, "passes") == 1 && script_value(simulation.context, "stamina") == 77);
}

void presentation_audio_touch_and_paths() {
    using namespace captain;
    const auto scratch = scratch_directory();
    const auto wav = wav_fixture();
    const auto decoded = decode_wav_bytes(wav);
    REQUIRE(decoded.sample_rate == 44100 && decoded.source_channels == 1);
    REQUIRE(decoded.source_bits_per_sample == 16 && decoded.frame_count == 4u);
    REQUIRE(decoded.stereo_frames.size() == 8u);
    REQUIRE(decoded.stereo_frames[2] == 0.5f && decoded.stereo_frames[3] == 0.5f);
    REQUIRE(decoded.stereo_frames[6] == -0.5f && decoded.stereo_frames[7] == -0.5f);
    write_bytes(scratch / "integration-theme.wav", wav);
    const auto audio_manifest = std::string("{\"format_version\":1,\"pack_name\":\"Integration\",\"track_overrides\":{") +
        "\"title_theme\":{\"path\":\"integration-theme.wav\",\"loop_start_sample\":0,\"loop_end_sample\":4}}}";
    write_text(scratch / "integration-audio.json", audio_manifest);
    ClassicAudioMixer mixer;
    mixer.load_audio_pack(scratch / "integration-audio.json");
    REQUIRE(mixer.has_override(ClassicAudioCue::title_theme));
    mixer.play_bgm(ClassicAudioCue::title_theme);
    const auto samples = mixer.render_frames(16);
    REQUIRE(samples.size() == 32u);
    REQUIRE(std::any_of(samples.begin(), samples.end(), [](std::int16_t value) { return value != 0; }));
    REQUIRE(mixer.bgm_loop_count() > 0);
    const auto position = mixer.bgm_position_samples();
    write_text(scratch / "integration-bad-audio.json", audio_manifest + "junk");
    rejects([&] { mixer.load_audio_pack(scratch / "integration-bad-audio.json"); });
    REQUIRE(mixer.has_override(ClassicAudioCue::title_theme));
    REQUIRE(mixer.loaded_pack_info()->pack_name == "Integration");
    REQUIRE(mixer.bgm_position_samples() == position);
    mixer.set_headless_silent(true);
    const auto silent = mixer.render_frames(16);
    REQUIRE(std::all_of(silent.begin(), silent.end(), [](std::int16_t value) { return value == 0; }));
    auto preset = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);
    const Bytes rgba{255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255};
    REQUIRE(apply_software_postprocess_rgba(rgba, 2, 2, 2, 2, preset) == rgba);
    REQUIRE(!emit_glsl_330_fragment_shader(preset).empty() && !emit_hlsl_sm4_pixel_shader(preset).empty());
    for (const auto aspect : {ClassicAspectMode::aspect_4_3, ClassicAspectMode::aspect_16_9}) {
        const auto viewport = compute_present_viewport(1280, 720, aspect, false);
        REQUIRE(viewport.content_width > 0 && viewport.content_height > 0);
        REQUIRE(render_software_present_frame_rgba(rgba, 2, 2, 32, 24, aspect, false, preset).size() == 32u * 24u * 4u);
    }
    agy::TouchLayoutRequest request;
    request.viewport_width = 1280;
    request.viewport_height = 720;
    request.is_rtl = true;
    agy::TouchLayout layout;
    REQUIRE(agy::compute_touch_layout(request, layout));
    REQUIRE(agy::touch_layout_within_safe_area(layout) && !agy::touch_layout_has_overlaps(layout));
    agy::TouchControlState touch(layout);
    REQUIRE(touch.pointer_down(1, layout.button_a.cx, layout.button_a.cy));
    REQUIRE(touch.nes_button_mask() == agy::kTouchButtonA);
    auto roster = coop_fixture();
    REQUIRE(agy::resolve_team_input(roster, {}, {{1, touch.nes_button_mask()}, {4, 0xFFu}}).buttons == agy::kTouchButtonA);
    REQUIRE(touch.pointer_cancel(1) && touch.nes_button_mask() == 0);
    REQUIRE(!touch.pointer_up(1));
    REQUIRE(agy::clean_socd_mask(0x0Fu) == 0);
    const auto before_layout = touch.layout().button_a;
    request.viewport_width = -1;
    REQUIRE(!agy::compute_touch_layout(request, layout));
    REQUIRE(layout.button_a == before_layout);
    for (const auto* path : {"../escape.wav", "/absolute.wav", "C:/secret.wav", "a/../../x.wav", "a:b.wav"}) {
        rejects([&] { (void)resolve_safe_pack_relative_path(scratch, path); });
        REQUIRE(!agy::is_safe_character_asset_path(path));
        REQUIRE(!is_safe_classic_mod_relative_path(path));
    }
    rejects([] { validate_external_shader_path("../escape.glsl"); });
    const auto report = agy::validate_pack_file_list({"assets/ok.png", "game.nes", "disk.rom", "../escape.bin"});
    REQUIRE(!report.passed && !report.violations.empty());
}

void wav_binary_fuzz() {
    using namespace captain;
    const auto valid = wav_fixture();
    const auto fixture = decode_wav_bytes(valid);
    const auto same = [](const DecodedWavAudio& a, const DecodedWavAudio& b) {
        return a.sample_rate == b.sample_rate && a.source_channels == b.source_channels &&
            a.source_bits_per_sample == b.source_bits_per_sample && a.frame_count == b.frame_count &&
            a.stereo_frames == b.stereo_frames;
    };
    const auto reader = value_reader<DecodedWavAudio>([](const Bytes& bytes) { return decode_wav_bytes(bytes); });
    const auto check_case = [&](const Bytes& bytes, bool must_reject) {
        auto a = fixture, b = fixture;
        const bool accepted = reader(bytes, a);
        REQUIRE(reader(bytes, b) == accepted);
        if (must_reject) REQUIRE(!accepted);
        if (!accepted) REQUIRE(same(a, fixture) && same(b, fixture));
        else {
            REQUIRE(same(a, b));
            REQUIRE(a.stereo_frames.size() == a.frame_count * 2u);
            for (const auto value : a.stereo_frames) REQUIRE(std::isfinite(value));
        }
    };
    for (std::size_t n = 0; n < valid.size(); ++n)
        check_case(Bytes(valid.begin(), valid.begin() + static_cast<std::ptrdiff_t>(n)), true);
    for (std::size_t n = 0; n < valid.size(); ++n) {
        auto bytes = valid;
        bytes[n] ^= 0x80u;
        check_case(bytes, false);
    }
    FuzzRandom random;
    for (std::size_t n = 0; n < 256; ++n) {
        Bytes bytes(random.index(128u));
        for (auto& byte : bytes) byte = static_cast<std::uint8_t>(random.next());
        check_case(bytes, true);
    }
}

void agreement_and_transaction_errors() {
    using namespace captain;
    auto config = net_config();
    const auto good = handshake(config);
    for (int field = 0; field < 8; ++field) {
        auto changed = good;
        switch (field) {
            case 0: ++changed.protocol_version; break;
            case 1: changed.engine_build_id += "-other"; break;
            case 2: ++changed.ruleset_crc32; break;
            case 3: ++changed.mod_pack_crc32; break;
            case 4: changed.expected_rng_seed = 1; break;
            case 5: changed.difficulty = ClassicDifficulty::hard; break;
            case 6: changed.aspect_policy = ClassicAspectPolicy::strict_16_9; break;
            default: ++changed.input_delay_frames; break;
        }
        REQUIRE(check_handshake_compatibility(config, changed) != ClassicRejectReason::none);
    }
    const auto original = agy::builtin_difficulty_profile(agy::DifficultyProfileId::original);
    REQUIRE(!agy::profiles_agree_for_online(original, agy::builtin_difficulty_profile(agy::DifficultyProfileId::hard)));
    auto roster = coop_fixture();
    const auto before = agy::serialize_roster_binary(roster);
    REQUIRE(!roster.add_participant(*roster.find_participant(1)));
    REQUIRE(!roster.rename_participant(1, std::string("bad\0name", 8)));
    REQUIRE(!roster.request_role_change(4, agy::ParticipantRole::HomePrimary, agy::ControlPolicy::ActiveCarrierOnly));
    REQUIRE(agy::serialize_roster_binary(roster) == before);
    REQUIRE(roster.set_connection_state(1, agy::ConnectionState::Disconnected));
    REQUIRE(!roster.is_all_ready());
    const auto fallback = agy::resolve_team_input(roster, {}, {{1, 0x80u}, {3, 0x40u}, {4, 0xFFu}});
    REQUIRE(fallback.controlling_participant_id == 3 && fallback.buttons == 0x40u && fallback.failover_active);
    REQUIRE(roster.set_connection_state(1, agy::ConnectionState::Connected));
    REQUIRE(!roster.is_all_ready());
    REQUIRE(roster.set_ready(1, true) && roster.is_all_ready());
    REQUIRE(agy::resolve_team_input(roster, {}, {{1, 0x80u}, {3, 0x40u}}).controlling_participant_id == 1);
    ClassicLobbyCoordinator coordinator(9);
    const auto created = coordinator.create_invited_lobby(config, "host");
    REQUIRE(created.accepted);
    auto invalid_request = good;
    ++invalid_request.mod_pack_crc32;
    REQUIRE(!coordinator.join_invited_lobby(created.room.invite_code, invalid_request).accepted);
    REQUIRE(coordinator.find_lobby(created.room.session_id)->participants.size() == 1u);
    const auto joined = coordinator.join_invited_lobby(created.room.invite_code, good);
    REQUIRE(joined.accepted);
    // Readiness is a caller-side Coop gate; the coordinator's start contract
    // checks connected opposing sides. Set readiness before asking it to start.
    REQUIRE(!coordinator.find_lobby(created.room.session_id)->participants.back().ready);
    REQUIRE(coordinator.set_participant_ready(created.room.session_id, created.assigned_participant_id, true));
    REQUIRE(coordinator.set_participant_ready(created.room.session_id, joined.assigned_participant_id, true));
    REQUIRE(coordinator.start_lobby_match(created.room.session_id).started);
    auto slots = save_fixture();
    const auto save_before = slots.serialize_binary();
    auto record = *slots.slot(2);
    const auto record_before = record;
    REQUIRE(slots.read_slot(2, record, record.difficulty_fingerprint ^ 1u) == agy::SaveSlotsError::fingerprint_mismatch);
    REQUIRE(record == record_before);
    record.campaign.current_stage = 34;
    REQUIRE(slots.write_slot(2, record) != agy::SaveSlotsError::ok);
    REQUIRE(slots.serialize_binary() == save_before);
    write_bytes(scratch_directory() / "integration-corrupt.cmjs", Bytes{1, 2, 3});
    REQUIRE(slots.load_file(scratch_directory() / "integration-corrupt.cmjs") != agy::SaveSlotsError::ok);
    REQUIRE(slots.serialize_binary() == save_before);
    auto graph = graph_fixture();
    auto runtime = graph.create_runtime_state();
    ClassicMatchObservation observation;
    observation.event = ClassicMatchEventKind::pass_completed;
    observation.stats.teams[0].passes_completed = 4;
    REQUIRE(graph.evaluate_triggers(observation, runtime).empty());
    observation.stats.teams[0].passes_completed = 5;
    REQUIRE(graph.evaluate_triggers(observation, runtime).size() == 5u);
    const auto state = runtime.serialize_state();
    REQUIRE(graph.evaluate_triggers(observation, runtime).empty());
    REQUIRE(runtime.serialize_state() == state && runtime.awarded_xp_total == 125u);
    agy::ScenePlaybackController director(scene_fixture());
    (void)director.seek(5);
    bool invalid_tick = false;
    try { (void)director.seek(-1); } catch (const std::out_of_range&) { invalid_tick = true; }
    REQUIRE(invalid_tick && director.tick() == 5);
    auto library = replay_fixture();
    const auto replay_before = library.serialize_json();
    REQUIRE(library.add_entry(library.entries()[0]) == agy::ReplayTheaterError::duplicate_recording_id);
    REQUIRE(library.serialize_json() == replay_before);
    agy::ReplayPlaybackController player;
    REQUIRE(player.load(library.entries()[0]) == agy::ReplayTheaterError::ok);
    REQUIRE(player.seek_frame(4) == agy::ReplayTheaterError::ok);
    REQUIRE(player.set_loop_range(8, 2) == agy::ReplayTheaterError::invalid_loop_range);
    REQUIRE(player.current_frame() == 4 && !player.loop_range().enabled);
}

#ifdef AGY_PLATFORM_WITH_SPRITES
void append_be32(Bytes& bytes, std::uint32_t value) {
    for (unsigned i = 4; i > 0; --i) bytes.push_back(static_cast<std::uint8_t>(value >> ((i - 1u) * 8u)));
}

Bytes png_fixture() {
    Bytes bytes{0x89u, 'P', 'N', 'G', '\r', '\n', 0x1Au, '\n'};
    const auto chunk = [&](std::string_view type, const Bytes& data) {
        append_be32(bytes, static_cast<std::uint32_t>(data.size()));
        const auto begin = bytes.size();
        bytes.insert(bytes.end(), type.begin(), type.end());
        bytes.insert(bytes.end(), data.begin(), data.end());
        append_be32(bytes, reference_crc32(bytes.data() + begin, bytes.size() - begin));
    };
    Bytes header;
    append_be32(header, 1); append_be32(header, 1);
    header.insert(header.end(), {8, 6, 0, 0, 0});
    chunk("IHDR", header);
    // A one-pixel, unfiltered RGBA row in a final stored DEFLATE block.
    const Bytes row{0, 0x12, 0x34, 0x56, 0xFF};
    Bytes compressed{0x78, 0x01, 0x01, 0x05, 0x00, 0xFA, 0xFF};
    compressed.insert(compressed.end(), row.begin(), row.end());
    std::uint32_t a = 1, b = 0;
    for (const auto byte : row) { a = (a + byte) % 65521u; b = (b + a) % 65521u; }
    append_be32(compressed, (b << 16u) | a);
    chunk("IDAT", compressed);
    chunk("IEND", {});
    return bytes;
}

void sprite_image_binary_fuzz() {
    using namespace captain;
    Bytes bmp{'B', 'M'};
    append_le(bmp, 58, 4); append_le(bmp, 0, 4); append_le(bmp, 54, 4);
    append_le(bmp, 40, 4); append_le(bmp, 1, 4); append_le(bmp, 1, 4);
    append_le(bmp, 1, 2); append_le(bmp, 24, 2); append_le(bmp, 0, 4);
    append_le(bmp, 4, 4);
    for (int i = 0; i < 4; ++i) append_le(bmp, 0, 4);
    bmp.insert(bmp.end(), {0x56, 0x34, 0x12, 0});
    Bytes tga(18, 0);
    tga[2] = 2; tga[12] = 1; tga[14] = 1; tga[16] = 32; tga[17] = 0x28;
    tga.insert(tga.end(), {0x56, 0x34, 0x12, 0xFF});
    const std::string pam_header = "P7\nWIDTH 1\nHEIGHT 1\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
    Bytes pam(pam_header.begin(), pam_header.end());
    pam.insert(pam.end(), {0x12, 0x34, 0x56, 0xFF});
    const Bytes raw{0x12, 0x34, 0x56, 0xFF};
    const std::vector<std::pair<ClassicImageFormat, Bytes>> fixtures{
        {ClassicImageFormat::png, png_fixture()}, {ClassicImageFormat::bmp, bmp},
        {ClassicImageFormat::tga, tga}, {ClassicImageFormat::pam, pam}, {ClassicImageFormat::raw_rgba, raw}};
    for (const auto& fixture : fixtures) {
        const auto format = fixture.first;
        case_name = "image format=" + std::to_string(static_cast<unsigned>(format));
        const auto decode = [&](const Bytes& bytes, ClassicRgbaSurface& out) {
            try {
                out = decode_image_bytes(bytes.data(), bytes.size(), format, 1, 1);
                return true;
            } catch (const std::invalid_argument&) { return false; }
            catch (const std::runtime_error&) { return false; }
        };
        auto sentinel = ClassicRgbaSurface::create(2, 1);
        sentinel.clear({0xAA, 0xBB, 0xCC, 0xDD});
        auto good = sentinel;
        REQUIRE(decode(fixture.second, good));
        REQUIRE(good.width == 1 && good.height == 1);
        REQUIRE(good.get_pixel(0, 0) == ClassicRgbaColor{0x12, 0x34, 0x56, 0xFF});
        if (format != ClassicImageFormat::raw_rgba) {
            const auto detected = decode_image_bytes(fixture.second.data(), fixture.second.size());
            REQUIRE(detected.to_rgba_bytes() == good.to_rgba_bytes());
        }
        const auto check_case = [&](const Bytes& bytes, bool must_reject) {
            auto a = sentinel, b = sentinel;
            const bool accepted = decode(bytes, a);
            REQUIRE(decode(bytes, b) == accepted);
            if (must_reject) REQUIRE(!accepted);
            REQUIRE(a.width == b.width && a.height == b.height && a.stride == b.stride && a.format == b.format);
            REQUIRE(a.pixels == b.pixels);
            if (!accepted) {
                REQUIRE(a.width == sentinel.width && a.height == sentinel.height && a.stride == sentinel.stride);
                REQUIRE(a.format == sentinel.format && a.pixels == sentinel.pixels);
            }
        };
        for (std::size_t n = 0; n < fixture.second.size(); ++n)
            check_case(Bytes(fixture.second.begin(), fixture.second.begin() + static_cast<std::ptrdiff_t>(n)), true);
        for (std::size_t n = 0; n < fixture.second.size(); ++n) {
            for (unsigned bit = 0; bit < 8u; ++bit) {
                auto bytes = fixture.second;
                bytes[n] ^= static_cast<std::uint8_t>(1u << bit);
                check_case(bytes, false);
            }
        }
        FuzzRandom random;
        for (std::size_t n = 0; n < 128; ++n) {
            Bytes bytes(random.index(96u));
            for (auto& byte : bytes) byte = static_cast<std::uint8_t>(random.next());
            check_case(bytes, false);
        }
    }
}

void sprite_integration_and_fuzz() {
    using namespace captain;
    const std::string manifest = R"({"format_version":1,"pack_name":"Integration sprites","sheets":{"main":{"image":"hero.rgba","format":"raw_rgba","width":1,"height":1}},"sprites":{"hero":{"sheet":"main","x":0,"y":0,"w":1,"h":1}}})";
    const ClassicVirtualFileMap files{{"hero.rgba", {0x12, 0x34, 0x56, 0xFF}}};
    ClassicSpritePackRenderer renderer;
    renderer.load_manifest_memory(manifest, files);
    REQUIRE(renderer.external_sprite_count() == 1 && renderer.has_external_sprite("hero"));
    auto surface = ClassicRgbaSurface::create(4, 4);
    surface.clear({0, 0, 0, 0});
    renderer.draw_sprite(surface, "hero", 0, 0);
    const auto original_pixels = surface.pixels;
    REQUIRE(std::find(original_pixels.begin(), original_pixels.end(), std::uint8_t{0x12}) != original_pixels.end());
    FuzzRandom random;
    for (std::size_t n = 0; n < manifest.size() + 128u; ++n) {
        auto text = manifest;
        const bool prefix = n < manifest.size();
        if (prefix) text.resize(n);
        else text[random.index(text.size())] = static_cast<char>(random.next() & 0xFFu);
        bool accepted = false;
        try { renderer.load_manifest_memory(text, files); accepted = true; }
        catch (const std::invalid_argument&) {}
        catch (const std::runtime_error&) {}
        if (prefix) REQUIRE(!accepted);
        if (!accepted) {
            surface.clear({0, 0, 0, 0});
            renderer.draw_sprite(surface, "hero", 0, 0);
            REQUIRE(surface.pixels == original_pixels);
            REQUIRE(renderer.pack_name() == "Integration sprites");
        }
        renderer.load_manifest_memory(manifest, files);
    }
    // Fixed-size raw decoding cannot allocate based on attacker-controlled dimensions.
    for (std::size_t size = 0; size < 4; ++size) {
        const Bytes bytes(size, 0xFFu);
        bool rejected = false;
        try { (void)decode_raw_rgba_image(bytes.data(), bytes.size(), 1, 1); }
        catch (const std::invalid_argument&) { rejected = true; }
        catch (const std::runtime_error&) { rejected = true; }
        REQUIRE(rejected);
    }
    ClassicViewportSpec spec;
    auto frame = renderer.create_surface_for_viewport(spec);
    renderer.render_pitch(frame, ClassicPitchViewport::create(spec));
    REQUIRE(frame.width == 256 && frame.height == 240);
    spec.aspect = ClassicViewportAspect::aspect_16_9;
    frame = renderer.create_surface_for_viewport(spec);
    renderer.render_pitch(frame, ClassicPitchViewport::create(spec));
    REQUIRE(frame.width == 426 && frame.height == 240);
}
#endif

} // namespace

int main() {
    std::cout << "Creator Platform integration; deterministic fuzz seed=" << fuzz_seed << '\n';
    group("scratch-only execution", [] { (void)scratch_directory(); });
    if (failures != 0) return 1; // No file writes when launched from an unsafe CWD.
    group("end-to-end Creator workflow", creator_workflow);
    json_parser_groups();
    group("text parsers and VM adversaries", text_and_script_adversaries);
    binary_parser_groups();
    network_payload_groups();
    group("wire and session atomicity", wire_and_session_atomicity);
    group("audio shader touch integration and paths", presentation_audio_touch_and_paths);
    group("WAV binary atomic fuzz", wav_binary_fuzz);
    group("agreement and transaction errors", agreement_and_transaction_errors);
#ifdef AGY_PLATFORM_WITH_SPRITES
    group("sprite integration and atomic fuzz", sprite_integration_and_fuzz);
    group("PNG BMP TGA PAM raw binary fuzz", sprite_image_binary_fuzz);
#endif
    std::cout << "RESULT: " << groups << " groups, " << checks << " checks, " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}
