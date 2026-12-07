#pragma once

#include "captain/classic_agy_touch_controls.hpp"
#include "captain/classic_agy_widescreen_layout.hpp"
#include "captain/classic_agy_story_dialogue.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace captain::android_classic {

inline constexpr int kGeometryVersion = 1;
inline constexpr int kGeometryWords = 35;

struct FrameState {
    int width = 0;
    int height = 0;
    captain::agy::WidescreenRect pitch{};
    int buttons = 0;
    bool active = false;
    bool configured = false;
};

// Portable adapter; its caller serializes access across UI and SDL threads.
class ClientState {
public:
    std::vector<int> configure(int width, int height, int left, int top,
                               int right, int bottom, int mode, bool rtl, bool left_handed) {
        invalidate_layout();
        if (mode < 0 || mode > 2 || width < 1 || height < 1 || width > 32768 || height > 32768 ||
            left < 0 || top < 0 || right < 0 || bottom < 0) return {};

        captain::agy::TouchLayoutRequest request;
        request.viewport_width = width;
        request.viewport_height = height;
        request.safe_insets = {left, top, right, bottom};
        request.preferences.left_handed_flip = left_handed;
        request.is_rtl = rtl;
        captain::agy::TouchLayout touch;
        if (!captain::agy::compute_touch_layout(request, touch)) return {};

        captain::agy::WidescreenLayoutConfig config;
        config.mode = static_cast<captain::agy::WidescreenLayoutMode>(mode);
        const auto wide = captain::agy::compute_widescreen_layout(
            touch.safe_area.width, touch.safe_area.height, config, rtl);
        auto pitch = wide.pitch_viewport;
        pitch.x += touch.safe_area.x;
        pitch.y += touch.safe_area.y;

        std::vector<int> words;
        words.reserve(kGeometryWords);
        words.push_back(kGeometryVersion);
        words.push_back(static_cast<int>(touch.applied_opacity * 1000.0f));
        append_rect(words, touch.safe_area);
        for (const auto circle : {touch.dpad, touch.button_a, touch.button_b}) {
            words.insert(words.end(), {circle.cx, circle.cy, circle.radius});
        }
        append_rect(words, touch.button_start);
        append_rect(words, touch.button_select);
        append_rect(words, touch.button_menu_tactics);
        words.insert(words.end(), {pitch.x, pitch.y, pitch.width, pitch.height});
        append_rect(words, touch.hud.dialogue_banner);
        // Publish a complete layout only after all computations/allocations succeed.
        controls_.set_layout(touch);
        touch_layout_ = touch;
        frame_.width = width;
        frame_.height = height;
        frame_.pitch = pitch;
        configured_ = true;
        return words;
    }

    bool pointer(int action, std::int32_t id, int x, int y) noexcept {
        if (!active_ || !configured_) return false;
        switch (action) {
        case 0: return controls_.pointer_down(id, x, y);
        case 1: return controls_.pointer_move(id, x, y);
        case 2: return controls_.pointer_up(id);
        case 3: return controls_.pointer_cancel(id);
        default: return false;
        }
    }

    void reset_pointers() noexcept { controls_.reset(); }

    void invalidate_layout() noexcept {
        configured_ = false;
        controls_.reset();
        touch_layout_ = {};
        frame_ = {};
    }

    void set_active(bool active) noexcept {
        active_ = active;
        if (!active) controls_.reset();
    }

    int packed_buttons() const noexcept {
        const auto snapshot = controls_.snapshot();
        return snapshot.nes_buttons | (snapshot.menu_tactics_held ? 0x100 : 0);
    }

    FrameState frame() const noexcept {
        auto result = frame_;
        result.active = active_;
        result.configured = configured_;
        result.buttons = packed_buttons();
        return result;
    }

    const captain::agy::TouchLayout& touch_layout() const noexcept { return touch_layout_; }

    static captain::ClassicCutsceneView demo_dialogue(int language) {
        // Original demo copy, not extracted game content or a running story driver.
        captain::ClassicTrilingualText text;
        text.en = u8"Android Classic scaffold: score 2-1, player 113. Try A and B together. \U0001f3c6";
        text.ar = u8"واجهة أندرويد التجريبية: النتيجة 2-1، اللاعب 113. اختبر A وB معًا. \U0001f3c6";
        text.ja = u8"Android Classic の試作画面：スコア 2-1、選手 113。A と B を同時に押す。\U0001f3c6";
        captain::ClassicCutsceneView view;
        view.right_to_left = language == 1;
        view.body_logical_revealed = language == 1 ? text.ar : language == 2 ? text.ja : text.en;
        view.provenance = captain::ClassicStoryProvenance::provisional_demo;
        return view;
    }

private:
    static void append_rect(std::vector<int>& words, const captain::agy::IntRect& rect) {
        words.insert(words.end(), {rect.x, rect.y, rect.width, rect.height});
    }

    captain::agy::TouchControlState controls_;
    captain::agy::TouchLayout touch_layout_{};
    FrameState frame_{};
    bool active_ = false;
    bool configured_ = false;
};

} // namespace captain::android_classic
