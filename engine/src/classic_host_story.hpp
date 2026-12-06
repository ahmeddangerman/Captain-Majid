#pragma once

#include "captain/classic_agy_audio_mixer.hpp"
#include "captain/classic_agy_event_triggers.hpp"
#include "captain/classic_agy_match_stats.hpp"
#include "captain/classic_agy_sprite_pack.hpp"
#include "captain/classic_agy_story_dialogue.hpp"
#include "captain/classic_localization.hpp"
#include "captain/phase_session.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace captain {

enum class ClassicDialogueSpeedMode : std::uint8_t {
    normal_1x = 0,
    fast_2x = 1,
    instant = 2
};

struct ClassicStoryPortraitSlotView {
    bool visible = false;
    bool active = false;
    bool mirror_horizontal = false;
    std::uint8_t actor_id = 0;
    std::string portrait_id{};
    std::string expression{};
    std::uint8_t team_id = 0;
    bool away_kit = false;
};

struct ClassicStoryScreenFx {
    std::uint16_t flash_frames_remaining = 0;
    std::uint16_t shake_frames_remaining = 0;
    std::uint16_t shake_total_frames = 0;
    int shake_offset_x = 0;
    int shake_offset_y = 0;
    std::uint8_t flash_alpha = 0;

    bool flash_active() const noexcept { return flash_frames_remaining > 0; }
    bool shake_active() const noexcept { return shake_frames_remaining > 0; }
};

struct ClassicStoryBoxView {
    bool active = false;
    bool right_to_left = false;
    std::string scene_id{};
    std::string background_key{};
    std::wstring speaker{};
    std::wstring body_with_indicator{};
    std::vector<std::wstring> choice_labels{};
    std::size_t selected_choice_index = 0;
    std::size_t page_index = 0;
    std::size_t page_count = 0;
    bool page_fully_revealed = false;
    bool waiting_for_choice = false;
    bool auto_next = false;
    ClassicDialogueSpeedMode speed_mode = ClassicDialogueSpeedMode::normal_1x;
    std::wstring status_badge{};
    std::wstring controls_hint{};
    ClassicStoryPortraitSlotView display_left_portrait{};
    ClassicStoryPortraitSlotView display_right_portrait{};
    ClassicPortraitSlot display_active_slot = ClassicPortraitSlot::none;
    ClassicStoryScreenFx screen_fx{};
};

inline std::uint8_t resolve_classic_story_portrait_actor_id(std::string_view portrait_id) noexcept {
    if (portrait_id.empty()) {
        return 0u;
    }
    std::string lower;
    lower.reserve(portrait_id.size());
    for (unsigned char ch : portrait_id) {
        lower.push_back(static_cast<char>(std::tolower(ch)));
    }
    if (lower == "tsubasa" || lower == "majid" || lower == "ozora") return 10u;
    if (lower == "misaki" || lower == "yasin" || lower == "taro") return 11u;
    if (lower == "wakabayashi" || lower == "walid" || lower == "genzo") return 1u;
    if (lower == "hyuga" || lower == "bassam" || lower == "kojiro") return 9u;
    if (lower == "misugi" || lower == "jun") return 6u;
    if (lower == "matsuyama" || lower == "hikaru") return 8u;
    if (lower == "ishizaki" || lower == "ryo") return 4u;
    if (lower == "morisaki" || lower == "yuzo") return 12u;
    if (lower == "roberto" || lower == "hongo") return 14u;
    if (lower == "commentator" || lower == "narrator") return 0u;
    if (lower.rfind("actor_", 0) == 0 && lower.size() > 6u) {
        unsigned val = 0u;
        bool ok = true;
        for (std::size_t i = 6u; i < lower.size(); ++i) {
            if (lower[i] < '0' || lower[i] > '9') {
                ok = false;
                break;
            }
            val = val * 10u + static_cast<unsigned>(lower[i] - '0');
        }
        if (ok) {
            return static_cast<std::uint8_t>(val & 0xFFu);
        }
    }
    std::uint32_t hash = 2166136261u;
    for (unsigned char ch : lower) {
        hash ^= ch;
        hash *= 16777619u;
    }
    return static_cast<std::uint8_t>(1u + (hash % 21u));
}

inline ClassicRgbaSurface decode_classic_story_portrait_surface(
    const ClassicStoryPortraitSlotView& slot,
    const ClassicSpritePackRenderer* sprite_renderer = nullptr,
    ClassicPixelFormat format = ClassicPixelFormat::rgba8888,
    int scale = 2,
    ClassicRgbaColor backdrop = {17, 36, 48, 255}) {
    if (!slot.visible) {
        return {};
    }
    const int s = std::clamp(scale, 1, 4);
    const int dim = 24 * s;
    ClassicSpritePackRenderer fallback_renderer{};
    const ClassicSpritePackRenderer& renderer = sprite_renderer ? *sprite_renderer : fallback_renderer;

    std::string chosen_key;
    const std::string_view canon_expr = slot.expression.empty()
        ? std::string_view{}
        : canonicalize_story_expression(slot.expression);
    if (!slot.portrait_id.empty()) {
        if (!canon_expr.empty()) {
            const std::string canon_key = "portrait_" + slot.portrait_id + "_" + std::string(canon_expr);
            if (renderer.has_external_sprite(canon_key) || renderer.has_chr_sprite(canon_key)) {
                chosen_key = canon_key;
            }
        }
        if (chosen_key.empty() && !slot.expression.empty() && slot.expression != canon_expr) {
            const std::string expr_key = "portrait_" + slot.portrait_id + "_" + slot.expression;
            if (renderer.has_external_sprite(expr_key) || renderer.has_chr_sprite(expr_key)) {
                chosen_key = expr_key;
            }
        }
        if (chosen_key.empty()) {
            const std::string base_key = "portrait_" + slot.portrait_id;
            if (renderer.has_external_sprite(base_key) || renderer.has_chr_sprite(base_key)) {
                chosen_key = base_key;
            }
        }
    }

    auto unflipped = ClassicRgbaSurface::create(dim, dim, format);
    unflipped.clear(backdrop);

    if (!chosen_key.empty()) {
        renderer.draw_sprite(unflipped, chosen_key, 0, 0, false, false, s, slot.team_id, slot.away_kit, false, nullptr);
    } else {
        renderer.draw_portrait(unflipped, slot.actor_id, 0, 0, s, slot.team_id, slot.away_kit, false);
    }

    auto surface = ClassicRgbaSurface::create(dim, dim, format);
    if (slot.mirror_horizontal) {
        for (int y = 0; y < dim; ++y) {
            for (int x = 0; x < dim; ++x) {
                surface.set_pixel(dim - 1 - x, y, unflipped.get_pixel(x, y));
            }
        }
    } else {
        surface = std::move(unflipped);
    }

    // Subtle expression accent bar along bottom inner edge + active/inactive border.
    if (!slot.expression.empty()) {
        ClassicRgbaColor accent{76, 157, 227, 255};
        if (canon_expr == "smiling") {
            accent = {250, 206, 95, 255};
        } else if (canon_expr == "determined") {
            accent = {229, 89, 85, 255};
        } else if (canon_expr == "shouting") {
            accent = {244, 132, 68, 255};
        } else if (canon_expr == "shocked") {
            accent = {245, 247, 235, 255};
        } else if (canon_expr == "exhausted") {
            accent = {164, 132, 204, 255};
        }
        surface.fill_rect(s, dim - 2 * s, dim - 2 * s, s, accent, false);
    }
    const ClassicRgbaColor border = slot.active
        ? ClassicRgbaColor{250, 206, 95, 255}
        : ClassicRgbaColor{95, 118, 128, 255};
    surface.stroke_rect(0, 0, dim, dim, border, std::max(1, s / 2));
    return surface;
}

inline void apply_story_flash_to_bgra32(std::uint8_t* bgra,
                                        int width,
                                        int height,
                                        std::uint8_t alpha,
                                        int stride_bytes = 0) noexcept {
    if (!bgra || width <= 0 || height <= 0 || alpha == 0u) {
        return;
    }
    const int pitch = stride_bytes > 0 ? stride_bytes : (width * 4);
    const int inv = 255 - static_cast<int>(alpha);
    const int flash_b = 236 * static_cast<int>(alpha);
    const int flash_g = 252 * static_cast<int>(alpha);
    const int flash_r = 255 * static_cast<int>(alpha);
    for (int y = 0; y < height; ++y) {
        std::uint8_t* row = bgra + static_cast<std::size_t>(y) * static_cast<std::size_t>(pitch);
        for (int x = 0; x < width; ++x) {
            const int idx = x * 4;
            row[idx + 0] = static_cast<std::uint8_t>((static_cast<int>(row[idx + 0]) * inv + flash_b) / 255);
            row[idx + 1] = static_cast<std::uint8_t>((static_cast<int>(row[idx + 1]) * inv + flash_g) / 255);
            row[idx + 2] = static_cast<std::uint8_t>((static_cast<int>(row[idx + 2]) * inv + flash_r) / 255);
        }
    }
}

inline std::wstring classic_story_utf8_to_wide(std::string_view utf8) {
    if (utf8.empty()) {
        return {};
    }
#ifdef _WIN32
    const int needed = MultiByteToWideChar(
        CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed > 0) {
        std::wstring out(static_cast<std::size_t>(needed), L'\0');
        MultiByteToWideChar(
            CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), needed);
        return out;
    }
#endif
    std::wstring fallback;
    fallback.reserve(utf8.size());
    for (unsigned char ch : utf8) {
        fallback.push_back(static_cast<wchar_t>(ch));
    }
    return fallback;
}

inline ClassicStoryScript build_default_classic_story_script() {
    ClassicStoryScript script{};
    script.format_version = 1;
    script.script_id = "classic_default_match_story";
    script.entry_scene_id = "kickoff_intro";

    // Kickoff scene: Arabic uses transliterated Japanese names by default (تسوباسا / ميساكي)
    // until a user-supplied Arabic dub glossary table overrides them.
    {
        ClassicStoryScene scene{};
        scene.scene_id = "kickoff_intro";
        scene.background_key = "pitch_kickoff";
        scene.default_bgm_cue = "home_possession";
        scene.provenance = ClassicStoryProvenance::provisional_demo;
        scene.skippable = true;

        ClassicDialogueLine line0{};
        line0.left_portrait = {"tsubasa", "determined", false};
        line0.right_portrait = {"misaki", "neutral", true};
        line0.active_slot = ClassicPortraitSlot::left;
        line0.speaker = {
            "Tsubasa Ozora",
            "\xD8\xAA\xD8\xB3\xD9\x88\xD8\xA8\xD8\xA7\xD8\xB3\xD8\xA7 \xD8\xA3\xD9\x88\xD8\xB2\xD9\x88\xD8\xB1\xD8\xA7",
            "\xE5\xA4\xA7\xE7\xA9\xBA\xE7\xBF\xBC"
        };
        line0.body = {
            "Here we go! Stay sharp on the opening pass and push forward!",
            "\xD9\x87\xD9\x8A\xD8\xA7 \xD8\xA8\xD9\x86\xD8\xA7! \xD8\xAA\xD9\x85\xD8\xB1\xD9\x8A\xD8\xB1\xD8\xA9 \xD8\xA7\xD9\x84\xD8\xA8\xD8\xAF\xD8\xA7\xD9\x8A\xD8\xA9 \xD9\x85\xD9\x87\xD9\x85\xD8\xA9\xD8\x8C \xD9\x84\xD9\x86\xD8\xAA\xD9\x82\xD8\xAF\xD9\x85 \xD9\x86\xD8\xAD\xD9\x88 \xD8\xA7\xD9\x84\xD9\x85\xD8\xB1\xD9\x85\xD9\x89!",
            "\xE3\x81\x95\xE3\x81\x82\xE8\xA1\x8C\xE3\x81\x8F\xE3\x81\x9E\xEF\xBC\x81\xE6\x9C\x80\xE5\x88\x9D\xE3\x81\xAE\xE3\x83\x91\xE3\x82\xB9\xE3\x81\x8B\xE3\x82\x89\xE4\xB8\x80\xE6\xB0\x97\xE3\x81\xAB\xE6\x94\xBB\xE3\x82\x81\xE4\xB8\x8A\xE3\x81\x8C\xE3\x82\x8D\xE3\x81\x86\xEF\xBC\x81"
        };

        ClassicDialogueLine line1{};
        line1.left_portrait = {"tsubasa", "determined", false};
        line1.right_portrait = {"misaki", "smiling", true};
        line1.active_slot = ClassicPortraitSlot::right;
        line1.speaker = {
            "Taro Misaki",
            "\xD8\xAA\xD8\xA7\xD8\xB1\xD9\x88 \xD9\x85\xD9\x8A\xD8\xB3\xD8\xA7\xD9\x83\xD9\x8A",
            "\xE5\xB2\xAC\xE5\xA4\xAA\xE9\x83\x8E"
        };
        line1.body = {
            "Right behind you, Tsubasa! Watch the wings for a quick one-two.",
            "\xD8\xA3\xD9\x86\xD8\xA7 \xD8\xAE\xD9\x84\xD9\x81\xD9\x83 \xD9\x85\xD8\xA8\xD8\xA7\xD8\xB4\xD8\xB1\xD8\xA9 \xD9\x8A\xD8\xA7 \xD8\xAA\xD8\xB3\xD9\x88\xD8\xA8\xD8\xA7\xD8\xB3\xD8\xA7! \xD8\xAA\xD8\xA7\xD8\xA8\xD8\xB9 \xD8\xA7\xD9\x84\xD8\xA3\xD8\xAC\xD9\x86\xD8\xAD\xD8\xA9 \xD9\x84\xD8\xAA\xD9\x85\xD8\xB1\xD9\x8A\xD8\xB1\xD8\xA9 \xD8\xAB\xD9\x86\xD8\xA7\xD8\xA6\xD9\x8A\xD8\xA9 \xD8\xB3\xD8\xB1\xD9\x8A\xD8\xB9\xD8\xA9.",
            "\xE3\x81\x84\xE3\x81\x84\xE3\x82\x88\xE7\xBF\xBC\xE3\x81\x8F\xE3\x82\x93\xEF\xBC\x81\xE3\x83\xAF\xE3\x83\xB3\xE3\x83\x84\xE3\x83\xBC\xE3\x81\xAE\xE5\x8B\x95\xE3\x81\x8D\xE3\x82\x92\xE8\xA6\x8B\xE3\x81\xA6\xE3\x81\x84\xE3\x81\xA6\xE3\x80\x82"
        };

        scene.lines.push_back(std::move(line0));
        scene.lines.push_back(std::move(line1));
        script.scenes.push_back(std::move(scene));
    }

    {
        ClassicStoryScene scene{};
        scene.scene_id = "halftime_talk";
        scene.background_key = "locker_room";
        scene.default_bgm_cue = "halftime_tactics";
        scene.provenance = ClassicStoryProvenance::provisional_demo;
        scene.skippable = true;

        ClassicDialogueLine line0{};
        line0.left_portrait = {"misugi", "neutral", false};
        line0.active_slot = ClassicPortraitSlot::left;
        line0.speaker = {
            "Jun Misugi",
            "\xD8\xAC\xD9\x88\xD9\x86 \xD9\x85\xD9\x8A\xD8\xB3\xD9\x88\xD8\xBA\xD9\x8A",
            "\xE4\xB8\x89\xE6\x9D\x89\xE6\xB7\xB3"
        };
        line0.body = {
            "Halftime is the moment to adjust formation and save stamina for the second half.",
            "\xD9\x81\xD8\xAA\xD8\xB1\xD8\xA9 \xD8\xA7\xD9\x84\xD8\xA7\xD8\xB3\xD8\xAA\xD8\xB1\xD8\xA7\xD8\xAD\xD8\xA9 \xD9\x87\xD9\x8A \xD8\xA7\xD9\x84\xD9\x88\xD9\x82\xD8\xAA \xD8\xA7\xD9\x84\xD9\x85\xD9\x86\xD8\xA7\xD8\xB3\xD8\xA8 \xD9\x84\xD8\xAA\xD8\xB9\xD8\xAF\xD9\x8A\xD9\x84 \xD8\xA7\xD9\x84\xD8\xAE\xD8\xB7\xD8\xA9 \xD9\x88\xD9\x85\xD8\xB1\xD8\xA7\xD9\x82\xD8\xA8\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x84\xD9\x8A\xD8\xA7\xD9\x82\xD8\xA9 \xD9\x84\xD9\x84\xD8\xB4\xD9\x88\xD8\xB7 \xD8\xA7\xD9\x84\xD8\xAB\xD8\xA7\xD9\x86\xD9\x8A.",
            "\xE3\x83\x8F\xE3\x83\xBC\xE3\x83\x95\xE3\x82\xBF\xE3\x82\xA4\xE3\x83\xA0\xE3\x81\xA7\xE9\x99\xA3\xE5\xBD\xA2\xE3\x81\xA8\xE3\x82\xAC\xE3\x83\x83\xE3\x83\x84\xE3\x82\x92\xE6\x95\xB4\xE3\x81\x88\xE3\x81\xA6\xE5\xBE\x8C\xE5\x8D\x8A\xE3\x81\xAB\xE5\x82\x99\xE3\x81\x88\xE3\x82\x88\xE3\x81\x86\xE3\x80\x82"
        };
        scene.lines.push_back(std::move(line0));
        script.scenes.push_back(std::move(scene));
    }

    {
        ClassicStoryScene scene{};
        scene.scene_id = "goal_scored_beat";
        scene.background_key = "goal_flash";
        scene.default_bgm_cue = "home_possession";
        scene.provenance = ClassicStoryProvenance::provisional_demo;
        scene.skippable = true;

        ClassicDialogueLine line0{};
        line0.left_portrait = {"tsubasa", "shouting", false};
        line0.active_slot = ClassicPortraitSlot::left;
        line0.screen_flash = true;
        line0.shake_frames = 8;
        line0.speaker = {
            "Commentator",
            "\xD8\xA7\xD9\x84\xD9\x85\xD8\xB9\xD9\x84\xD9\x82",
            "\xE5\xAE\x9F\xE6\xB3\x81"
        };
        line0.body = {
            "GOAL!! What a decisive strike!",
            "\xD9\x87\xD8\xAF\xD9\x81!! \xD8\xAA\xD8\xB3\xD8\xAF\xD9\x8A\xD8\xAF\xD8\xA9 \xD8\xAD\xD8\xA7\xD8\xB3\xD9\x85\xD8\xA9 \xD9\x81\xD9\x8A \xD8\xA7\xD9\x84\xD8\xB4\xD8\xA8\xD8\xA7\xD9\x83!",
            "\xE3\x82\xB4\xE3\x83\xBC\xE3\x83\xAB\xEF\xBC\x81\xE6\xB1\xBA\xE5\xAE\x9A\xE7\x9A\x84\xE3\x81\xAA\xE4\xB8\x80\xE6\x92\x83\xE3\x81\x8C\xE6\xB1\xBA\xE3\x81\xBE\xE3\x81\xA3\xE3\x81\x9F\xEF\xBC\x81"
        };
        scene.lines.push_back(std::move(line0));
        script.scenes.push_back(std::move(scene));
    }

    return script;
}

inline ClassicEventTriggerGraph build_default_classic_trigger_graph() {
    ClassicEventTriggerGraph graph{};
    graph.graph_id = "classic_default_story_triggers";

    {
        ClassicTriggerRule rule{};
        rule.rule_id = "on_kickoff_intro";
        rule.priority = 100;
        rule.fire_policy = ClassicFirePolicy::once_per_match;
        rule.when = ClassicTriggerCondition::make_match_event(ClassicMatchEventKind::kickoff);
        rule.then.push_back(ClassicTriggerAction::play_cutscene("kickoff_intro", true));
        graph.rules.push_back(std::move(rule));
    }
    {
        ClassicTriggerRule rule{};
        rule.rule_id = "on_halftime_talk";
        rule.priority = 90;
        rule.fire_policy = ClassicFirePolicy::once_per_match;
        rule.when = ClassicTriggerCondition::make_match_event(ClassicMatchEventKind::halftime);
        rule.then.push_back(ClassicTriggerAction::play_cutscene("halftime_talk", true));
        graph.rules.push_back(std::move(rule));
    }
    {
        ClassicTriggerRule rule{};
        rule.rule_id = "on_goal_scored_beat";
        rule.priority = 80;
        rule.fire_policy = ClassicFirePolicy::every_match;
        rule.when = ClassicTriggerCondition::make_match_event(ClassicMatchEventKind::goal_scored);
        rule.then.push_back(ClassicTriggerAction::play_cutscene("goal_scored_beat", true));
        graph.rules.push_back(std::move(rule));
    }
    return graph;
}

class ClassicHostStoryController {
public:
    static constexpr std::uint16_t kAutoNextHoldTicks = 90;
    static constexpr std::uint16_t kDefaultFlashFrames = 6;

    ClassicHostStoryController()
        : script_(build_default_classic_story_script())
        , trigger_graph_(build_default_classic_trigger_graph())
        , trigger_state_(trigger_graph_.create_runtime_state()) {}

    void load_story_pack(const std::filesystem::path& path) {
        std::ifstream input(path, std::ios::binary);
        if (!input) {
            throw std::runtime_error("Cannot open story pack: " + path.u8string());
        }
        std::string json{std::istreambuf_iterator<char>(input), {}};
        script_ = parse_classic_story_script_json(json);
        story_enabled_ = true;
    }

    void load_trigger_pack(const std::filesystem::path& path) {
        std::ifstream input(path, std::ios::binary);
        if (!input) {
            throw std::runtime_error("Cannot open trigger pack: " + path.u8string());
        }
        std::string json{std::istreambuf_iterator<char>(input), {}};
        trigger_graph_ = parse_trigger_graph_json(json);
        trigger_state_ = trigger_graph_.create_runtime_state();
        story_enabled_ = true;
    }

    void set_story_enabled(bool enabled) noexcept { story_enabled_ = enabled; }
    bool is_story_enabled() const noexcept { return story_enabled_; }

    bool active() const noexcept {
        return runner_.has_value() && !runner_->state().finished;
    }

    bool auto_next() const noexcept { return auto_next_; }
    void set_auto_next(bool enabled) noexcept { auto_next_ = enabled; auto_wait_ticks_ = 0; }
    void toggle_auto_next() noexcept { set_auto_next(!auto_next_); }

    ClassicDialogueSpeedMode speed_mode() const noexcept { return speed_mode_; }
    void set_speed_mode(ClassicDialogueSpeedMode mode) noexcept { speed_mode_ = mode; }
    void cycle_speed_mode() noexcept {
        const auto next = (static_cast<unsigned>(speed_mode_) + 1u) % 3u;
        speed_mode_ = static_cast<ClassicDialogueSpeedMode>(next);
    }

    bool start_scene(std::string_view scene_id = {}) {
        const std::string_view target = scene_id.empty() ? std::string_view(script_.entry_scene_id) : scene_id;
        if (!find_story_scene(script_, target)) {
            return false;
        }
        activate_runner(script_, target);
        return true;
    }

    void preview_entry_scene() {
        story_enabled_ = true;
        if (!start_scene(script_.entry_scene_id) && !script_.scenes.empty()) {
            (void)start_scene(script_.scenes.front().scene_id);
        }
    }

    bool start_stage_interlude(std::uint8_t stage0) {
        if (stage0 >= 34u) {
            return false;
        }
        ClassicStoryScene scene = build_classic_stage_interlude_scene(stage0);
        ClassicStoryScript stage_script{};
        stage_script.format_version = 1u;
        stage_script.script_id = "classic_stage_interlude";
        stage_script.entry_scene_id = scene.scene_id;
        stage_script.scenes.push_back(std::move(scene));
        story_enabled_ = true;
        activate_runner(std::move(stage_script), std::nullopt);
        return true;
    }

    void trigger_screen_fx(std::uint16_t flash_frames, std::uint16_t shake_frames) noexcept {
        if (flash_frames > flash_frames_remaining_) {
            flash_frames_remaining_ = flash_frames;
        }
        if (shake_frames > shake_frames_remaining_) {
            shake_frames_remaining_ = shake_frames;
            shake_total_frames_ = shake_frames;
        }
    }

    void clear_screen_fx() noexcept {
        flash_frames_remaining_ = 0;
        shake_frames_remaining_ = 0;
        shake_total_frames_ = 0;
    }

    ClassicStoryScreenFx current_screen_fx() const noexcept {
        ClassicStoryScreenFx fx{};
        fx.flash_frames_remaining = flash_frames_remaining_;
        fx.shake_frames_remaining = shake_frames_remaining_;
        fx.shake_total_frames = shake_total_frames_;
        if (flash_frames_remaining_ > 0u) {
            fx.flash_alpha = static_cast<std::uint8_t>(std::min<unsigned>(160u, flash_frames_remaining_ * 26u));
        }
        if (shake_frames_remaining_ > 0u) {
            const int mag = std::clamp(2 + static_cast<int>(shake_frames_remaining_) / 3, 2, 6);
            const int half_mag = std::max(1, mag / 2);
            switch (shake_frames_remaining_ % 4u) {
            case 0u: fx.shake_offset_x = mag; fx.shake_offset_y = -half_mag; break;
            case 1u: fx.shake_offset_x = -mag; fx.shake_offset_y = half_mag; break;
            case 2u: fx.shake_offset_x = half_mag; fx.shake_offset_y = half_mag; break;
            case 3u:
            default: fx.shake_offset_x = -half_mag; fx.shake_offset_y = -half_mag; break;
            }
        }
        return fx;
    }

    ClassicRgbaSurface render_portrait_surface(
        const ClassicStoryPortraitSlotView& slot,
        ClassicPixelFormat format = ClassicPixelFormat::bgra8888,
        int scale = 2,
        const ClassicSpritePackRenderer* sprite_renderer = nullptr) const {
        return decode_classic_story_portrait_surface(slot, sprite_renderer, format, scale);
    }

    void confirm() {
        if (!active()) {
            return;
        }
        runner_->confirm();
        auto_wait_ticks_ = 0;
        last_revealed_glyphs_ = runner_->state().revealed_glyphs;
        if (runner_->state().finished) {
            runner_.reset();
        } else {
            arm_line_fx_if_changed();
        }
    }

    void move_choice(int delta) {
        if (!active()) {
            return;
        }
        runner_->move_choice(delta);
    }

    bool skip_scene() {
        if (!active()) {
            return false;
        }
        const bool ok = runner_->skip_scene();
        if (ok && runner_->state().finished) {
            runner_.reset();
        } else if (ok) {
            arm_line_fx_if_changed();
        }
        return ok;
    }

    bool skip_all() {
        if (!active()) {
            return false;
        }
        const bool ok = runner_->skip_all();
        if (ok && runner_->state().finished) {
            runner_.reset();
        }
        return ok;
    }

    // Advances typewriter and story screen FX at 60 Hz NMI cadence; plays subtle typewriter blip if a glyph appeared.
    void tick(ClassicAudioMixer* mixer = nullptr) {
        if (flash_frames_remaining_ > 0u) {
            --flash_frames_remaining_;
        }
        if (shake_frames_remaining_ > 0u) {
            --shake_frames_remaining_;
            if (shake_frames_remaining_ == 0u) {
                shake_total_frames_ = 0u;
            }
        }
        if (!active()) {
            return;
        }
        const auto view_before = runner_->current_view();
        if (speed_mode_ == ClassicDialogueSpeedMode::instant) {
            if (!view_before.page_fully_revealed) {
                runner_->confirm();
            }
        } else if (speed_mode_ == ClassicDialogueSpeedMode::fast_2x) {
            runner_->tick(false);
            runner_->tick(false);
        } else {
            runner_->tick(false);
        }

        const auto after_glyphs = runner_->state().revealed_glyphs;
        if (after_glyphs > last_revealed_glyphs_) {
            last_revealed_glyphs_ = after_glyphs;
            if (mixer && (after_glyphs % 3u) == 1u) {
                mixer->play_sfx(ClassicAudioCue::text_typewriter_blip, false);
            }
        }

        const auto view_after = runner_->current_view();
        if (auto_next_ && view_after.page_fully_revealed && !view_after.waiting_for_choice) {
            ++auto_wait_ticks_;
            if (auto_wait_ticks_ >= kAutoNextHoldTicks) {
                confirm();
            }
        } else {
            auto_wait_ticks_ = 0;
        }
    }

    // Evaluates match phase transitions against the trigger graph when story_enabled_ is true.
    void observe_match_state(const PhaseSessionState& session,
                             const ClassicMatchStats& stats,
                             ClassicAudioMixer* mixer = nullptr) {
        if (!story_enabled_) {
            last_phase_ = session.phase;
            return;
        }
        if (last_phase_ == session.phase) {
            return;
        }
        const auto prev = last_phase_;
        last_phase_ = session.phase;

        ClassicMatchEventKind ev = ClassicMatchEventKind::none;
        if (!prev.has_value() && session.phase == FieldSessionPhase::goal_kickoff_pending) {
            ev = ClassicMatchEventKind::kickoff;
        } else if (session.phase == FieldSessionPhase::observed_period_display) {
            ev = ClassicMatchEventKind::halftime;
        } else if (session.phase == FieldSessionPhase::goal_celebration_pending) {
            ev = ClassicMatchEventKind::goal_scored;
        } else if (session.phase == FieldSessionPhase::match_result_pending) {
            ev = ClassicMatchEventKind::fulltime;
        } else if (session.phase == FieldSessionPhase::keeper_presentation_pending) {
            ev = ClassicMatchEventKind::keeper_duel;
        }
        if (ev == ClassicMatchEventKind::none) {
            return;
        }

        ClassicMatchObservation obs{};
        obs.event = ev;
        const std::uint8_t p = (session.lifecycle && session.lifecycle->period27)
            ? *session.lifecycle->period27 : std::uint8_t{0};
        const auto match_period = (p <= 3u)
            ? static_cast<ClassicMatchPeriod>(p) : ClassicMatchPeriod::first_half;
        obs.period = session.original_penalty.has_value()
            ? std::uint8_t{5}
            : static_cast<std::uint8_t>(to_trigger_period(match_period));
        obs.clock_ticks = session.current.clock.remaining;
        if (session.score) {
            obs.home_goals = session.score->left_goals;
            obs.away_goals = session.score->right_goals;
        }
        obs.possession_side = session.current.field.side == 0u
            ? ClassicPossessionSide::home
            : ClassicPossessionSide::away;
        obs.stats = stats;

        const auto effects = trigger_graph_.evaluate_triggers(obs, trigger_state_);
        bool triggered_fx = false;
        for (const auto& fx : effects) {
            if (fx.kind == ClassicTriggerActionKind::play_cutscene) {
                if (const auto* act = std::get_if<ClassicPlayCutsceneAction>(&fx.action)) {
                    if (start_scene(act->scene_id)) {
                        triggered_fx = (flash_frames_remaining_ > 0u || shake_frames_remaining_ > 0u);
                    }
                }
            } else if (fx.kind == ClassicTriggerActionKind::switch_audio_track && mixer) {
                if (const auto* act = std::get_if<ClassicSwitchAudioTrackAction>(&fx.action)) {
                    if (act->track_id == "halftime_tactics") {
                        mixer->play_bgm(ClassicAudioCue::halftime_tactics_bgm, 200u);
                    } else if (act->track_id == "special_duel") {
                        mixer->play_bgm(ClassicAudioCue::special_duel_bgm, 200u);
                    }
                }
            }
        }
        if (!effects.empty() && ev == ClassicMatchEventKind::goal_scored && !triggered_fx) {
            trigger_screen_fx(4u, 6u);
        }
    }

    ClassicStoryBoxView current_box_view(ClassicLanguage language) {
        ClassicStoryBoxView box{};
        box.screen_fx = current_screen_fx();
        if (!active()) {
            return box;
        }
        runner_->set_language(language);
        const auto cv = runner_->current_view();
        box.active = true;
        box.right_to_left = cv.right_to_left;
        box.scene_id = cv.scene_id;
        box.background_key = cv.background_key;
        box.speaker = classic_story_utf8_to_wide(cv.speaker_logical);
        const auto raw_body = classic_story_utf8_to_wide(cv.body_logical_revealed);
        box.body_with_indicator = classic_dialogue_prompt_text(
            raw_body, cv.page_fully_revealed && !cv.waiting_for_choice, language);
        for (const auto& ch : cv.choice_logical_labels) {
            box.choice_labels.push_back(classic_story_utf8_to_wide(ch));
        }
        box.selected_choice_index = cv.selected_choice_index;
        box.page_index = cv.page_index;
        box.page_count = cv.page_count;
        box.page_fully_revealed = cv.page_fully_revealed;
        box.waiting_for_choice = cv.waiting_for_choice;
        box.auto_next = auto_next_;
        box.speed_mode = speed_mode_;

        const auto make_slot = [](const ClassicPortraitSpec& spec, bool is_active, bool invert_mirror) {
            ClassicStoryPortraitSlotView out{};
            out.visible = !spec.portrait_id.empty();
            out.active = out.visible && is_active;
            out.mirror_horizontal = invert_mirror ? !spec.mirror_horizontal : spec.mirror_horizontal;
            out.actor_id = resolve_classic_story_portrait_actor_id(spec.portrait_id);
            out.portrait_id = spec.portrait_id;
            out.expression = spec.expression;
            return out;
        };

        const bool left_active = (cv.active_slot == ClassicPortraitSlot::left || cv.active_slot == ClassicPortraitSlot::center);
        const bool right_active = (cv.active_slot == ClassicPortraitSlot::right);
        if (cv.right_to_left) {
            // Arabic RTL mirrors speaker sides so the primary (left) portrait stands on the leading right edge.
            box.display_left_portrait = make_slot(cv.right_portrait, right_active, true);
            box.display_right_portrait = make_slot(cv.left_portrait, left_active, true);
            if (cv.active_slot == ClassicPortraitSlot::left) {
                box.display_active_slot = ClassicPortraitSlot::right;
            } else if (cv.active_slot == ClassicPortraitSlot::right) {
                box.display_active_slot = ClassicPortraitSlot::left;
            } else {
                box.display_active_slot = cv.active_slot;
            }
        } else {
            box.display_left_portrait = make_slot(cv.left_portrait, left_active, false);
            box.display_right_portrait = make_slot(cv.right_portrait, right_active, false);
            box.display_active_slot = cv.active_slot;
        }

        const auto speed_tag = speed_mode_ == ClassicDialogueSpeedMode::instant
            ? L"MAX"
            : speed_mode_ == ClassicDialogueSpeedMode::fast_2x ? L"2x" : L"1x";
        if (language == ClassicLanguage::arabic) {
            box.status_badge = std::wstring(auto_next_ ? L"\u062A\u0644\u0642\u0627\u0626\u064A " : L"\u064A\u062F\u0648\u064A ") + speed_tag;
            box.controls_hint = L"Z/\u0625\u062F\u062E\u0627\u0644 \u062A\u0642\u062F\u0645 \u00B7 F4 \u062A\u0644\u0642\u0627\u0626\u064A \u00B7 Tab \u0627\u0644\u0633\u0631\u0639\u0629 \u00B7 X \u062A\u062E\u0637\u064A";
        } else if (language == ClassicLanguage::japanese) {
            box.status_badge = std::wstring(auto_next_ ? L"\u81EA\u52D5 " : L"\u624B\u52D5 ") + speed_tag;
            box.controls_hint = L"Z \u9001\u308B \u00B7 F4 \u81EA\u52D5 \u00B7 Tab \u901F\u5EA6 \u00B7 X \u30B9\u30AD\u30C3\u30D7";
        } else {
            box.status_badge = std::wstring(auto_next_ ? L"AUTO " : L"MANUAL ") + speed_tag;
            box.controls_hint = L"Z/Enter Next \u00B7 F4 Auto \u00B7 Tab Speed \u00B7 X Skip";
        }
        return box;
    }

    const ClassicStoryScript& script() const noexcept { return script_; }
    const ClassicEventTriggerGraph& trigger_graph() const noexcept { return trigger_graph_; }

private:
    void activate_runner(ClassicStoryScript script_to_run, std::optional<std::string_view> target_scene) {
        ClassicDialogueLayoutConfig layout{};
        layout.max_columns = 44;
        layout.max_lines_per_page = 3;
        ClassicTypewriterConfig tw{};
        tw.chars_per_tick = 1;
        tw.fast_forward_multiplier = 3;
        runner_.emplace(std::move(script_to_run), ClassicLanguage::english, layout, tw);
        runner_->reset(target_scene);
        auto_wait_ticks_ = 0;
        last_revealed_glyphs_ = runner_->state().revealed_glyphs;
        last_fx_scene_id_.clear();
        last_fx_line_index_ = static_cast<std::size_t>(-1);
        arm_line_fx_if_changed();
    }

    void arm_line_fx_if_changed() {
        if (!active()) {
            return;
        }
        const auto& st = runner_->state();
        if (st.current_scene_id == last_fx_scene_id_ && st.line_index == last_fx_line_index_) {
            return;
        }
        last_fx_scene_id_ = st.current_scene_id;
        last_fx_line_index_ = st.line_index;
        const auto cv = runner_->current_view();
        const std::uint16_t flash = cv.screen_flash ? kDefaultFlashFrames : std::uint16_t{0};
        trigger_screen_fx(flash, cv.shake_frames);
    }

    ClassicStoryScript script_{};
    ClassicEventTriggerGraph trigger_graph_{};
    ClassicTriggerRuntimeState trigger_state_{};
    std::optional<ClassicCutsceneRunner> runner_{};
    std::optional<FieldSessionPhase> last_phase_{};
    bool story_enabled_ = false;
    bool auto_next_ = false;
    ClassicDialogueSpeedMode speed_mode_ = ClassicDialogueSpeedMode::normal_1x;
    std::uint16_t auto_wait_ticks_ = 0;
    std::size_t last_revealed_glyphs_ = 0;
    std::string last_fx_scene_id_{};
    std::size_t last_fx_line_index_ = static_cast<std::size_t>(-1);
    std::uint16_t flash_frames_remaining_ = 0;
    std::uint16_t shake_frames_remaining_ = 0;
    std::uint16_t shake_total_frames_ = 0;
};

} // namespace captain
