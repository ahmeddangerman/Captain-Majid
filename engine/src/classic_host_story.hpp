#pragma once

#include "captain/classic_agy_audio_mixer.hpp"
#include "captain/classic_agy_event_triggers.hpp"
#include "captain/classic_agy_match_stats.hpp"
#include "captain/classic_agy_sprite_pack.hpp"
#include "captain/classic_agy_story_dialogue.hpp"
#include "captain/classic_localization.hpp"
#include "captain/classic_story_flow_bridge.hpp"
#include "captain/phase_session.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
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
    bool story_flow_active = false;
    bool password_prompt_open = false;
    std::uint8_t story_flow_stage = 0;
    StoryFlowPhase story_flow_phase = StoryFlowPhase::idle;
    std::array<CampaignStoryChoiceAction, 4> choice_actions{};
    std::wstring subtitle_line{};
    std::wstring extra_info_line{};
};

inline std::string_view classic_story_flow_expression_key(StoryPortraitExpression expr) noexcept {
    switch (expr) {
    case StoryPortraitExpression::determined: return "determined";
    case StoryPortraitExpression::shocked: return "shocked";
    case StoryPortraitExpression::shouting: return "shouting";
    case StoryPortraitExpression::smiling: return "smiling";
    case StoryPortraitExpression::exhausted: return "exhausted";
    case StoryPortraitExpression::neutral:
    default:
        return "neutral";
    }
}

inline bool classic_story_flow_speaker_is_home(std::string_view speaker_id) noexcept {
    std::string lower;
    lower.reserve(speaker_id.size());
    for (unsigned char ch : speaker_id) {
        lower.push_back(static_cast<char>(std::tolower(ch)));
    }
    return lower.empty() || lower == "narrator" || lower == "commentator" || lower == "coach" ||
        lower == "tsubasa" || lower == "majid" || lower == "ozora" ||
        lower == "misaki" || lower == "yasin" || lower == "taro" ||
        lower == "wakabayashi" || lower == "walid" || lower == "genzo" ||
        lower == "hyuga" || lower == "bassam" || lower == "kojiro" ||
        lower == "misugi" || lower == "jun" ||
        lower == "matsuyama" || lower == "hikaru" ||
        lower == "ishizaki" || lower == "ryo" ||
        lower == "morisaki" || lower == "yuzo" ||
        lower == "roberto" || lower == "hongo" ||
        lower == "katagiri" || lower == "mikami" ||
        lower == "nankatsu" || lower == "japan" || lower == "sao_paulo";
}

inline std::uint8_t resolve_classic_story_portrait_actor_id(std::string_view portrait_id) noexcept;

inline std::uint8_t classic_story_flow_actor_id(std::string_view speaker_id, std::uint8_t stage1) noexcept {
    const std::uint8_t base = resolve_classic_story_portrait_actor_id(speaker_id);
    if (base != 0u) {
        return base;
    }
    std::string lower;
    lower.reserve(speaker_id.size());
    for (unsigned char ch : speaker_id) {
        lower.push_back(static_cast<char>(std::tolower(ch)));
    }
    if (lower.empty() || lower == "narrator" || lower == "commentator" || lower == "announcer") {
        return 0u;
    }
    if (lower.find("wakabayashi") != std::string::npos || lower.find("hernandez") != std::string::npos ||
        lower.find("muller") != std::string::npos || lower.find("wakashimazu") != std::string::npos ||
        lower.find("morisaki") != std::string::npos) {
        return 1u;
    }
    if (lower.find("schneider") != std::string::npos || lower.find("napoleon") != std::string::npos ||
        lower.find("hyuga") != std::string::npos || lower.find("santana") != std::string::npos) {
        return 9u;
    }
    if (lower.find("diaz") != std::string::npos || lower.find("carlos") != std::string::npos ||
        lower.find("coimbra") != std::string::npos || lower.find("tsubasa") != std::string::npos) {
        return 10u;
    }
    if (lower.find("pierre") != std::string::npos || lower.find("misaki") != std::string::npos ||
        lower.find("tachibana") != std::string::npos) {
        return 11u;
    }
    return static_cast<std::uint8_t>(((stage1 > 0u ? stage1 - 1u : 0u) % 9u) + 2u);
}

inline std::size_t classic_utf8_codepoint_count(std::string_view utf8) noexcept {
    std::size_t count = 0u;
    for (unsigned char b : utf8) {
        if ((b & 0xC0u) != 0x80u) {
            ++count;
        }
    }
    return count;
}

inline std::string_view classic_utf8_prefix_codepoints(std::string_view utf8, std::size_t max_cps) noexcept {
    std::size_t count = 0u;
    for (std::size_t i = 0u; i < utf8.size(); ++i) {
        const unsigned char b = static_cast<unsigned char>(utf8[i]);
        if ((b & 0xC0u) != 0x80u) {
            if (count == max_cps) {
                return utf8.substr(0u, i);
            }
            ++count;
        }
    }
    return utf8;
}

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

    const std::uint8_t safe_team_id = static_cast<std::uint8_t>(std::min<unsigned>(slot.team_id, 33u));
    if (!chosen_key.empty()) {
        renderer.draw_sprite(unflipped, chosen_key, 0, 0, false, false, s, safe_team_id, slot.away_kit, false, nullptr);
    } else {
        renderer.draw_portrait(unflipped, slot.actor_id, 0, 0, s, safe_team_id, slot.away_kit, false);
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
        (void)story_flow_.attach_custom_story_pack_json(json, nullptr);
        story_enabled_ = true;
    }

    bool load_story_flow_override_json(std::string_view json_utf8, std::string* error_out = nullptr) {
        const bool ok = story_flow_.attach_custom_story_pack_json(json_utf8, error_out);
        if (ok) {
            story_enabled_ = true;
        }
        return ok;
    }

    void clear_story_flow_override() noexcept {
        story_flow_.clear_custom_story_pack();
    }

    bool has_custom_story_flow_pack() const noexcept {
        return story_flow_.has_custom_story_pack();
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

    bool story_flow_active() const noexcept {
        const auto ph = story_flow_.phase();
        return ph == StoryFlowPhase::milestone_intro ||
               ph == StoryFlowPhase::pre_match ||
               ph == StoryFlowPhase::halftime ||
               ph == StoryFlowPhase::rival_showdown ||
               ph == StoryFlowPhase::post_match ||
               ph == StoryFlowPhase::arc_ending;
    }

    bool active() const noexcept {
        return story_flow_active() || (runner_.has_value() && !runner_->state().finished);
    }

    bool begin_campaign_stage(std::uint8_t stage1, bool play_milestone_intro = true) {
        if (!story_flow_.begin_stage(stage1, play_milestone_intro)) {
            return false;
        }
        runner_.reset();
        story_enabled_ = true;
        story_flow_halftime_shown_ = false;
        story_flow_rival_shown_ = false;
        story_flow_post_match_shown_ = false;
        last_dispatched_choice_ = CampaignStoryChoiceAction::none;
        reset_story_flow_page_state();
        return true;
    }

    bool begin_campaign_stage0(std::uint8_t stage0, bool play_milestone_intro = true) {
        if (stage0 >= 34u) {
            return false;
        }
        return begin_campaign_stage(static_cast<std::uint8_t>(stage0 + 1u), play_milestone_intro);
    }

    bool trigger_story_flow_halftime(std::uint8_t home_goals, std::uint8_t away_goals) {
        if (!story_flow_.trigger_halftime(home_goals, away_goals)) {
            return false;
        }
        runner_.reset();
        story_enabled_ = true;
        story_flow_halftime_shown_ = true;
        reset_story_flow_page_state();
        return true;
    }

    bool trigger_story_flow_rival_showdown(bool include_special_cue = true) {
        if (!story_flow_.trigger_rival_showdown(include_special_cue)) {
            return false;
        }
        runner_.reset();
        story_enabled_ = true;
        story_flow_rival_shown_ = true;
        reset_story_flow_page_state();
        return true;
    }

    bool trigger_story_flow_post_match(
        std::uint8_t home_goals,
        std::uint8_t away_goals,
        bool home_won_shootout = false) {
        if (!story_flow_.trigger_post_match(home_goals, away_goals, home_won_shootout)) {
            return false;
        }
        runner_.reset();
        story_enabled_ = true;
        story_flow_post_match_shown_ = true;
        reset_story_flow_page_state();
        return true;
    }

    void reset_story_flow() noexcept {
        story_flow_.reset();
        story_flow_halftime_shown_ = false;
        story_flow_rival_shown_ = false;
        story_flow_post_match_shown_ = false;
        story_flow_choice_cursor_ = 0u;
        story_flow_choice_moved_ = false;
        last_dispatched_choice_ = CampaignStoryChoiceAction::none;
        story_flow_revealed_cps_ = 0u;
        story_flow_last_key_ = 0u;
    }

    const ClassicStoryFlowController& story_flow() const noexcept { return story_flow_; }
    ClassicStoryFlowController& mutable_story_flow() noexcept { return story_flow_; }

    bool has_story_flow_choices() const noexcept {
        if (!story_flow_active()) {
            return false;
        }
        return story_flow_.current_view().choice_count > 0u;
    }

    bool select_story_flow_choice(CampaignStoryChoiceAction action) {
        const auto prev_stage = story_flow_.current_stage();
        const auto prev_phase = story_flow_.phase();
        if (!story_flow_.select_choice(action)) {
            return false;
        }
        last_dispatched_choice_ = action;
        if (action == CampaignStoryChoiceAction::retry_match) {
            story_flow_halftime_shown_ = false;
            story_flow_rival_shown_ = false;
            story_flow_post_match_shown_ = false;
            reset_story_flow_page_state();
        } else if (action == CampaignStoryChoiceAction::next_stage) {
            if (story_flow_.current_stage() != prev_stage) {
                story_flow_halftime_shown_ = false;
                story_flow_rival_shown_ = false;
                story_flow_post_match_shown_ = false;
            }
            if (story_flow_.phase() != prev_phase || story_flow_.current_stage() != prev_stage) {
                reset_story_flow_page_state();
            }
        } else if (action == CampaignStoryChoiceAction::review_tactics &&
                   prev_phase == StoryFlowPhase::halftime) {
            story_flow_choice_moved_ = false;
        }
        return true;
    }

    CampaignStoryChoiceAction last_dispatched_choice() const noexcept {
        return last_dispatched_choice_;
    }

    CampaignStoryChoiceAction consume_last_dispatched_choice() noexcept {
        const auto act = last_dispatched_choice_;
        last_dispatched_choice_ = CampaignStoryChoiceAction::none;
        return act;
    }

    ClassicStoryFlowSnapshot export_story_flow_snapshot() const noexcept {
        return story_flow_.export_snapshot();
    }

    bool restore_story_flow_snapshot(const ClassicStoryFlowSnapshot& snap) {
        if (!story_flow_.restore_snapshot(snap)) {
            return false;
        }
        runner_.reset();
        story_enabled_ = story_flow_.current_stage() != 0u || story_enabled_;
        const auto ph = story_flow_.phase();
        if (ph == StoryFlowPhase::halftime) {
            story_flow_halftime_shown_ = true;
        } else if (ph == StoryFlowPhase::rival_showdown) {
            story_flow_rival_shown_ = true;
        } else if (ph == StoryFlowPhase::post_match || ph == StoryFlowPhase::arc_ending ||
                   ph == StoryFlowPhase::completed) {
            story_flow_post_match_shown_ = true;
        } else if (ph == StoryFlowPhase::milestone_intro || ph == StoryFlowPhase::pre_match ||
                   ph == StoryFlowPhase::idle) {
            story_flow_halftime_shown_ = false;
            story_flow_rival_shown_ = false;
            story_flow_post_match_shown_ = false;
        }
        reset_story_flow_page_state();
        return true;
    }

    bool save_story_flow_snapshot_file(const std::filesystem::path& path) const {
        std::error_code ec;
        if (path.has_parent_path()) {
            std::filesystem::create_directories(path.parent_path(), ec);
            if (ec) {
                return false;
            }
        }
        const ClassicStoryFlowSnapshot snap = export_story_flow_snapshot();
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) {
            return false;
        }
        out.write(reinterpret_cast<const char*>(&snap), sizeof(snap));
        return static_cast<bool>(out);
    }

    bool load_story_flow_snapshot_file(const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        if (!in) {
            return false;
        }
        const auto sz = in.tellg();
        if (sz != static_cast<std::streamoff>(sizeof(ClassicStoryFlowSnapshot))) {
            return false;
        }
        in.seekg(0, std::ios::beg);
        ClassicStoryFlowSnapshot snap{};
        in.read(reinterpret_cast<char*>(&snap), sizeof(snap));
        if (!in) {
            return false;
        }
        return restore_story_flow_snapshot(snap);
    }

    bool auto_next() const noexcept { return auto_next_; }
    void set_auto_next(bool enabled) noexcept {
        auto_next_ = enabled;
        auto_wait_ticks_ = 0;
        story_flow_.set_auto_advance(enabled);
    }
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
        if (story_flow_active()) {
            const auto sv = story_flow_.current_view();
            const std::size_t total_cps = classic_utf8_codepoint_count(sv.dialogue_text);
            if (story_flow_revealed_cps_ < total_cps &&
                speed_mode_ != ClassicDialogueSpeedMode::instant) {
                story_flow_revealed_cps_ = total_cps;
                auto_wait_ticks_ = 0;
                return;
            }
            const bool is_post_or_completed =
                sv.phase == StoryFlowPhase::post_match || sv.phase == StoryFlowPhase::completed;
            const bool is_last_ending_page =
                sv.phase == StoryFlowPhase::arc_ending &&
                (sv.page_index + 1u >= sv.page_count || story_flow_choice_moved_);
            const bool is_halftime_choice =
                sv.phase == StoryFlowPhase::halftime && story_flow_choice_moved_;
            if (sv.choice_count > 0u &&
                (is_post_or_completed || is_last_ending_page || is_halftime_choice)) {
                const std::size_t idx = std::min<std::size_t>(story_flow_choice_cursor_, sv.choice_count - 1u);
                if (sv.choices[idx].enabled &&
                    select_story_flow_choice(sv.choices[idx].action)) {
                    auto_wait_ticks_ = 0;
                    return;
                }
            }
            if (story_flow_.advance()) {
                reset_story_flow_page_state();
            }
            auto_wait_ticks_ = 0;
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
        if (story_flow_active()) {
            const auto sv = story_flow_.current_view();
            if (sv.choice_count == 0u) {
                return;
            }
            std::size_t cur = std::min<std::size_t>(story_flow_choice_cursor_, sv.choice_count - 1u);
            const int dir = delta < 0 ? -1 : 1;
            for (std::size_t step = 0u; step < sv.choice_count; ++step) {
                const std::size_t n = sv.choice_count;
                cur = static_cast<std::size_t>(
                    (static_cast<long long>(cur) + dir + static_cast<long long>(n)) %
                    static_cast<long long>(n));
                if (sv.choices[cur].enabled) {
                    story_flow_choice_cursor_ = cur;
                    story_flow_choice_moved_ = true;
                    break;
                }
            }
            return;
        }
        runner_->move_choice(delta);
    }

    bool skip_scene() {
        if (!active()) {
            return false;
        }
        if (story_flow_active()) {
            const bool ok = story_flow_.skip();
            if (ok) {
                reset_story_flow_page_state();
                auto_wait_ticks_ = 0;
            }
            return ok;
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
        if (story_flow_active()) {
            while (story_flow_active()) {
                if (!story_flow_.skip()) {
                    break;
                }
            }
            reset_story_flow_page_state();
            auto_wait_ticks_ = 0;
            return true;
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
        if (story_flow_active()) {
            sync_story_flow_page_key();
            const auto sv = story_flow_.current_view();
            const std::size_t total_cps = classic_utf8_codepoint_count(sv.dialogue_text);
            const std::size_t prev_cps = story_flow_revealed_cps_;
            if (speed_mode_ == ClassicDialogueSpeedMode::instant) {
                story_flow_revealed_cps_ = total_cps;
            } else {
                const std::size_t inc = (speed_mode_ == ClassicDialogueSpeedMode::fast_2x) ? 2u : 1u;
                story_flow_revealed_cps_ = std::min<std::size_t>(total_cps, story_flow_revealed_cps_ + inc);
            }
            if (story_flow_revealed_cps_ > prev_cps && mixer && (story_flow_revealed_cps_ % 3u) == 1u) {
                mixer->play_sfx(ClassicAudioCue::text_typewriter_blip, false);
            }
            if (auto_next_ && story_flow_revealed_cps_ >= total_cps && sv.choice_count == 0u) {
                story_flow_.set_auto_advance(true);
                if (story_flow_.tick_frame()) {
                    reset_story_flow_page_state();
                }
            } else {
                auto_wait_ticks_ = 0;
            }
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

        if (story_flow_.current_stage() != 0u) {
            const std::uint8_t home_goals = session.score ? session.score->left_goals : std::uint8_t{0u};
            const std::uint8_t away_goals = session.score ? session.score->right_goals : std::uint8_t{0u};
            if (session.phase == FieldSessionPhase::observed_period_display &&
                !story_flow_halftime_shown_) {
                if (trigger_story_flow_halftime(home_goals, away_goals)) {
                    if (mixer) {
                        mixer->play_bgm(ClassicAudioCue::halftime_tactics_bgm, 200u);
                    }
                    return;
                }
            }
            if (session.phase == FieldSessionPhase::keeper_presentation_pending &&
                !story_flow_rival_shown_ &&
                story_flow_.phase() == StoryFlowPhase::in_play) {
                const bool special_cue = !session.action || session.action->move_flags != 0u ||
                    (session.current.field.ball_owner < 22u);
                if (trigger_story_flow_rival_showdown(special_cue)) {
                    if (mixer) {
                        mixer->play_bgm(ClassicAudioCue::special_duel_bgm, 200u);
                    }
                    return;
                }
            }
            if (session.phase == FieldSessionPhase::match_result_pending &&
                !story_flow_post_match_shown_) {
                bool home_won_shootout = (home_goals > away_goals);
                if (home_goals == away_goals) {
                    if (session.original_penalty) {
                        home_won_shootout =
                            session.original_penalty->goals610[0] > session.original_penalty->goals610[1];
                    } else if (session.campaign && session.campaign->last_result) {
                        home_won_shootout =
                            session.campaign->last_result->route == ClassicResultRoute::home_win_scene;
                    }
                }
                if (trigger_story_flow_post_match(home_goals, away_goals, home_won_shootout)) {
                    return;
                }
            }
        }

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
        if (story_flow_active()) {
            story_flow_.set_language(language);
            sync_story_flow_page_key();
            const auto sv = story_flow_.current_view();
            const bool rtl = sv.right_to_left;
            box.active = true;
            box.story_flow_active = true;
            box.password_prompt_open = sv.password_prompt_open;
            box.story_flow_stage = sv.stage;
            box.story_flow_phase = sv.phase;
            box.right_to_left = rtl;
            box.scene_id = std::string(sv.scene_or_beat_id);
            box.background_key = sv.phase == StoryFlowPhase::halftime
                ? "locker_room"
                : (sv.phase == StoryFlowPhase::rival_showdown ? "stadium_duel" : "campaign_story");
            box.speaker = classic_story_utf8_to_wide(sv.speaker_name);
            box.subtitle_line = classic_story_utf8_to_wide(sv.stage_title);
            if (sv.has_tactical_hint && !sv.tactical_hint.empty() &&
                (story_flow_.tactical_hint_pinned() || sv.phase == StoryFlowPhase::halftime)) {
                box.extra_info_line = classic_story_utf8_to_wide(sv.tactical_hint);
            } else if (sv.has_special_cue && !sv.special_cue_caption.empty()) {
                box.extra_info_line = classic_story_utf8_to_wide(sv.special_cue_caption);
            } else if (sv.has_next_stage_teaser && !sv.next_stage_teaser.empty()) {
                box.extra_info_line = classic_story_utf8_to_wide(sv.next_stage_teaser);
            }

            const std::size_t total_cps = classic_utf8_codepoint_count(sv.dialogue_text);
            const std::size_t shown_cps = (speed_mode_ == ClassicDialogueSpeedMode::instant)
                ? total_cps
                : std::min<std::size_t>(story_flow_revealed_cps_, total_cps);
            const bool fully_revealed = shown_cps >= total_cps;
            const auto revealed_utf8 = classic_utf8_prefix_codepoints(sv.dialogue_text, shown_cps);
            const auto raw_body = classic_story_utf8_to_wide(revealed_utf8);

            const bool waiting_choice = sv.choice_count > 0u &&
                (sv.phase == StoryFlowPhase::post_match ||
                 sv.phase == StoryFlowPhase::completed ||
                 sv.phase == StoryFlowPhase::halftime ||
                 sv.phase == StoryFlowPhase::arc_ending);
            box.waiting_for_choice = waiting_choice;
            box.page_fully_revealed = fully_revealed;
            box.body_with_indicator = classic_dialogue_prompt_text(
                raw_body, fully_revealed && !waiting_choice, language);
            for (std::size_t i = 0u; i < sv.choice_count && i < 4u; ++i) {
                if (sv.choices[i].enabled) {
                    box.choice_labels.push_back(classic_story_utf8_to_wide(sv.choices[i].label));
                    box.choice_actions[box.choice_labels.size() - 1u] = sv.choices[i].action;
                }
            }
            if (!box.choice_labels.empty()) {
                box.selected_choice_index = std::min<std::size_t>(
                    story_flow_choice_cursor_, box.choice_labels.size() - 1u);
            }
            box.page_index = sv.page_index;
            box.page_count = std::max<std::size_t>(1u, sv.page_count);
            box.auto_next = auto_next_;
            box.speed_mode = speed_mode_;

            ClassicStoryPortraitSlotView speaker_slot{};
            speaker_slot.visible = true;
            speaker_slot.active = true;
            speaker_slot.actor_id = classic_story_flow_actor_id(sv.speaker_id, sv.stage);
            speaker_slot.portrait_id = std::string(sv.speaker_id);
            speaker_slot.expression = std::string(classic_story_flow_expression_key(sv.portrait_expression));
            const bool sp_home = classic_story_flow_speaker_is_home(sv.speaker_id);
            speaker_slot.away_kit = !sp_home;
            speaker_slot.team_id = sp_home
                ? std::uint8_t{0u}
                : static_cast<std::uint8_t>(std::min<unsigned>(sv.opponent_team_id, 33u));
            if (speaker_slot.actor_id == 0u) {
                speaker_slot.visible = false;
            }

            ClassicStoryPortraitSlotView counter_slot{};
            if (sv.phase == StoryFlowPhase::rival_showdown || sv.phase == StoryFlowPhase::pre_match) {
                counter_slot.visible = true;
                counter_slot.active = false;
                if (sp_home) {
                    counter_slot.actor_id = static_cast<std::uint8_t>(((sv.stage > 0u ? sv.stage - 1u : 0u) % 9u) + 2u);
                    counter_slot.portrait_id = std::string(sv.opponent_name);
                    counter_slot.away_kit = true;
                    counter_slot.team_id = static_cast<std::uint8_t>(std::min<unsigned>(sv.opponent_team_id, 33u));
                    counter_slot.expression = "determined";
                } else {
                    counter_slot.actor_id = 10u;
                    counter_slot.portrait_id = "tsubasa";
                    counter_slot.away_kit = false;
                    counter_slot.team_id = 0u;
                    counter_slot.expression = "determined";
                }
            }

            if (rtl) {
                speaker_slot.mirror_horizontal = true;
                counter_slot.mirror_horizontal = true;
                box.display_right_portrait = speaker_slot;
                box.display_left_portrait = counter_slot;
                box.display_active_slot = ClassicPortraitSlot::right;
            } else {
                box.display_left_portrait = speaker_slot;
                box.display_right_portrait = counter_slot;
                box.display_active_slot = ClassicPortraitSlot::left;
            }

            const auto speed_tag = speed_mode_ == ClassicDialogueSpeedMode::instant
                ? L"MAX"
                : speed_mode_ == ClassicDialogueSpeedMode::fast_2x ? L"2x" : L"1x";
            if (language == ClassicLanguage::arabic) {
                box.status_badge = std::wstring(auto_next_ ? L"\u062A\u0644\u0642\u0627\u0626\u064A " : L"\u064A\u062F\u0648\u064A ") + speed_tag;
                box.controls_hint = waiting_choice
                    ? L"\u064A\u0645\u064A\u0646/\u064A\u0633\u0627\u0631 \u0627\u062E\u062A\u064A\u0627\u0631 \u00B7 Z/\u0625\u062F\u062E\u0627\u0644 \u062A\u0623\u0643\u064A\u062F \u00B7 X \u062A\u062E\u0637\u064A"
                    : L"Z/\u0625\u062F\u062E\u0627\u0644 \u062A\u0642\u062F\u0645 \u00B7 F4 \u062A\u0644\u0642\u0627\u0626\u064A \u00B7 Tab \u0627\u0644\u0633\u0631\u0639\u0629 \u00B7 X \u062A\u062E\u0637\u064A";
            } else if (language == ClassicLanguage::japanese) {
                box.status_badge = std::wstring(auto_next_ ? L"\u81EA\u52D5 " : L"\u624B\u52D5 ") + speed_tag;
                box.controls_hint = waiting_choice
                    ? L"\u5DE6\u53F3 \u9078\u629E \u00B7 Z/\u6C7A\u5B9A \u00B7 X \u30B9\u30AD\u30C3\u30D7"
                    : L"Z \u9001\u308B \u00B7 F4 \u81EA\u52D5 \u00B7 Tab \u901F\u5EA6 \u00B7 X \u30B9\u30AD\u30C3\u30D7";
            } else {
                box.status_badge = std::wstring(auto_next_ ? L"AUTO " : L"MANUAL ") + speed_tag;
                box.controls_hint = waiting_choice
                    ? L"Left/Right Choice \u00B7 Z/Enter Select \u00B7 X Skip"
                    : L"Z/Enter Next \u00B7 F4 Auto \u00B7 Tab Speed \u00B7 X Skip";
            }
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

    std::uint64_t compute_story_flow_page_key() const noexcept {
        const auto sv = story_flow_.current_view();
        return (static_cast<std::uint64_t>(sv.stage) << 32) |
               (static_cast<std::uint64_t>(static_cast<std::uint8_t>(sv.phase)) << 24) |
               (static_cast<std::uint64_t>(static_cast<std::uint8_t>(sv.score_condition)) << 16) |
               static_cast<std::uint64_t>(sv.page_index & 0xFFFFu);
    }

    void reset_story_flow_page_state() noexcept {
        story_flow_choice_cursor_ = 0u;
        story_flow_choice_moved_ = false;
        story_flow_last_key_ = compute_story_flow_page_key();
        story_flow_revealed_cps_ = 0u;
        auto_wait_ticks_ = 0u;
        if (story_flow_active()) {
            const auto sv = story_flow_.current_view();
            if (sv.has_special_cue || sv.phase == StoryFlowPhase::rival_showdown) {
                trigger_screen_fx(4u, 6u);
            } else if (sv.portrait_expression == StoryPortraitExpression::shouting ||
                       sv.portrait_expression == StoryPortraitExpression::shocked) {
                trigger_screen_fx(2u, 4u);
            }
        }
    }

    void sync_story_flow_page_key() noexcept {
        const std::uint64_t key = compute_story_flow_page_key();
        if (key != story_flow_last_key_) {
            reset_story_flow_page_state();
        }
    }

    ClassicStoryScript script_{};
    ClassicEventTriggerGraph trigger_graph_{};
    ClassicTriggerRuntimeState trigger_state_{};
    std::optional<ClassicCutsceneRunner> runner_{};
    ClassicStoryFlowController story_flow_{};
    bool story_flow_halftime_shown_ = false;
    bool story_flow_rival_shown_ = false;
    bool story_flow_post_match_shown_ = false;
    std::size_t story_flow_choice_cursor_ = 0u;
    bool story_flow_choice_moved_ = false;
    CampaignStoryChoiceAction last_dispatched_choice_ = CampaignStoryChoiceAction::none;
    std::uint64_t story_flow_last_key_ = 0u;
    std::size_t story_flow_revealed_cps_ = 0u;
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
