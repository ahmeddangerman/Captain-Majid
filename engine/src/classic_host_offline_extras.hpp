#pragma once

#include "captain/classic_agy_difficulty_profiles.hpp"
#include "captain/classic_agy_frontend_shell.hpp"
#include "captain/classic_agy_replay_theater.hpp"
#include "captain/classic_agy_save_slots.hpp"
#include "captain/classic_agy_shader_presets.hpp"
#include "captain/classic_campaign.hpp"
#include "captain/classic_localization.hpp"
#include "captain/match_runtime.hpp"
#include "captain/match_save.hpp"
#include "classic_host_story.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace captain {

class ClassicHostOfflineExtras {
public:
    static constexpr std::size_t kMaxHighlightFrames = 90u;

    ClassicHostOfflineExtras() {
        apply_shader_preset(ClassicShaderPresetId::crisp_pixel);
        difficulty_ = agy::builtin_difficulty_profile(agy::DifficultyProfileId::original);
    }

    // -----------------------------------------------------------------------
    // Shader Presets (crisp_pixel = default no-op; no 16:9 tile stretch)
    // -----------------------------------------------------------------------
    bool set_shader_by_name(std::string_view name) {
        const auto parsed = parse_classic_shader_preset_id(name);
        if (!parsed || *parsed == ClassicShaderPresetId::custom_external) {
            return false;
        }
        apply_shader_preset(*parsed);
        return true;
    }

    void set_shader_preset(ClassicShaderPreset preset) {
        shader_ = std::move(preset);
    }

    void cycle_shader() noexcept {
        static constexpr std::array<ClassicShaderPresetId, 5> kOrder{
            ClassicShaderPresetId::crisp_pixel,
            ClassicShaderPresetId::crt_scanlines,
            ClassicShaderPresetId::crt_aperture_grille,
            ClassicShaderPresetId::ntsc_warm,
            ClassicShaderPresetId::lcd_handheld,
        };
        auto it = std::find(kOrder.begin(), kOrder.end(), shader_.id);
        const std::size_t idx = (it == kOrder.end())
            ? 0u
            : (static_cast<std::size_t>(it - kOrder.begin()) + 1u) % kOrder.size();
        apply_shader_preset(kOrder[idx]);
    }

    const ClassicShaderPreset& shader() const noexcept { return shader_; }

    bool is_shader_passthrough() const noexcept {
        return shader_.id == ClassicShaderPresetId::crisp_pixel;
    }

    static constexpr std::wstring_view extras_pick(
        ClassicLanguage lang, std::wstring_view en, std::wstring_view ar, std::wstring_view ja) noexcept {
        switch (lang) {
        case ClassicLanguage::arabic: return ar;
        case ClassicLanguage::japanese: return ja;
        case ClassicLanguage::english:
        default: return en;
        }
    }

    std::wstring shader_label(ClassicLanguage lang) const {
        switch (shader_.id) {
        case ClassicShaderPresetId::crt_scanlines:
            return std::wstring(extras_pick(lang, L"CRT Scanlines", L"\u062E\u0637\u0648\u0637 CRT", L"CRT\u8D70\u67FB\u7DDA"));
        case ClassicShaderPresetId::crt_aperture_grille:
            return std::wstring(extras_pick(lang, L"Aperture Grille", L"\u0634\u0628\u0643\u0629 CRT", L"\u30A2\u30D1\u30C1\u30E3\u30FC\u30B0\u30EA\u30EB"));
        case ClassicShaderPresetId::ntsc_warm:
            return std::wstring(extras_pick(lang, L"NTSC Warm", L"\u0623\u0644\u0648\u0627\u0646 NTSC \u062F\u0627\u0641\u0626\u0629", L"NTSC\u30A6\u30A9\u30FC\u30E0"));
        case ClassicShaderPresetId::lcd_handheld:
            return std::wstring(extras_pick(lang, L"LCD Grid", L"\u0634\u0627\u0634\u0629 \u0645\u062D\u0645\u0648\u0644", L"LCD\u6DB2\u6676"));
        case ClassicShaderPresetId::crisp_pixel:
        default:
            return std::wstring(extras_pick(lang, L"Crisp Pixel", L"\u0628\u0643\u0633\u0644 \u0646\u0642\u064A", L"\u30AF\u30EA\u30B9\u30D7"));
        }
    }

    // In-place fast integer software shader pass on a 32-bit BGRA Win32 DIB buffer.
    void apply_shader_to_bgra32(std::uint8_t* bgra, int w, int h, int stride_bytes = 0) const noexcept {
        if (!bgra || w <= 0 || h <= 0 || is_shader_passthrough()) {
            return;
        }
        const int pitch = stride_bytes > 0 ? stride_bytes : (w * 4);
        const int scan_drop = static_cast<int>(std::clamp(shader_.scanline_strength, 0.0f, 1.0f) * 96.0f);
        const int grille_drop = static_cast<int>(std::clamp(shader_.mask_strength, 0.0f, 1.0f) * 32.0f);
        const int warm_shift = static_cast<int>(std::clamp(shader_.warmth, -1.0f, 1.0f) * 18.0f);
        const bool lcd_tint = (shader_.id == ClassicShaderPresetId::lcd_handheld);

        for (int y = 0; y < h; ++y) {
            std::uint8_t* row = bgra + static_cast<std::size_t>(y) * static_cast<std::size_t>(pitch);
            const int y_scale = (scan_drop > 0 && (y & 1) != 0) ? (256 - scan_drop) : 256;
            for (int x = 0; x < w; ++x) {
                const int idx = x * 4;
                int scale = y_scale;
                if (grille_drop > 0 && (x % 3) == 2) {
                    scale = std::max(96, scale - grille_drop);
                }
                int b = (static_cast<int>(row[idx + 0]) * scale) >> 8;
                int g = (static_cast<int>(row[idx + 1]) * scale) >> 8;
                int r = (static_cast<int>(row[idx + 2]) * scale) >> 8;
                if (warm_shift != 0) {
                    r = std::clamp(r + warm_shift, 0, 255);
                    b = std::clamp(b - warm_shift, 0, 255);
                }
                if (lcd_tint) {
                    g = std::clamp(g + 6, 0, 255);
                }
                row[idx + 0] = static_cast<std::uint8_t>(b);
                row[idx + 1] = static_cast<std::uint8_t>(g);
                row[idx + 2] = static_cast<std::uint8_t>(r);
            }
        }
    }

    // -----------------------------------------------------------------------
    // Difficulty Profiles (Original / Story / Hard)
    // -----------------------------------------------------------------------
    bool set_difficulty_by_name(std::string_view name) {
        agy::DifficultyProfileId id = agy::DifficultyProfileId::original;
        if (!agy::parse_difficulty_profile_id(name, id) || id == agy::DifficultyProfileId::custom) {
            return false;
        }
        difficulty_ = agy::builtin_difficulty_profile(id);
        return true;
    }

    const agy::DifficultyProfile& difficulty() const noexcept { return difficulty_; }

    std::wstring difficulty_badge(ClassicLanguage lang) const {
        const auto locale = lang == ClassicLanguage::arabic ? agy::DifficultyLocale::ar
            : lang == ClassicLanguage::japanese ? agy::DifficultyLocale::ja
            : agy::DifficultyLocale::en;
        const auto text = agy::localized_profile_text(difficulty_.id, locale);
        return classic_story_utf8_to_wide(text.name);
    }

    // -----------------------------------------------------------------------
    // Instant Goal Replay / Highlight Rewind Ring Buffer (F8)
    // -----------------------------------------------------------------------
    void push_highlight_frame(const MatchRuntimeState& state) {
        if (rewinding_) {
            return;
        }
        highlight_frames_.push_back(state);
        while (highlight_frames_.size() > kMaxHighlightFrames) {
            highlight_frames_.pop_front();
        }
    }

    bool can_instant_replay() const noexcept {
        return highlight_frames_.size() >= 2u;
    }

    bool is_rewinding() const noexcept { return rewinding_; }

    bool start_instant_replay(const MatchRuntimeState& current_live_state) {
        if (rewinding_ || !can_instant_replay()) {
            return false;
        }
        live_restore_ = std::make_unique<MatchRuntimeState>(current_live_state);
        rewinding_ = true;
        rewind_cursor_ = 0u;
        return true;
    }

    std::unique_ptr<MatchRuntimeState> stop_instant_replay() {
        rewinding_ = false;
        rewind_cursor_ = 0u;
        return std::move(live_restore_);
    }

    // Returns nullptr if instant replay hasn't started; returns state to display on current tick
    // and sets finished_out=true when reaching the end of the highlight clip.
    const MatchRuntimeState* step_instant_replay(bool& finished_out) noexcept {
        finished_out = false;
        if (!rewinding_ || highlight_frames_.empty()) {
            return nullptr;
        }
        const auto* ptr = &highlight_frames_[rewind_cursor_];
        if (rewind_cursor_ + 1u < highlight_frames_.size()) {
            ++rewind_cursor_;
        } else {
            finished_out = true;
        }
        return ptr;
    }

    std::size_t highlight_count() const noexcept { return highlight_frames_.size(); }
    std::size_t rewind_cursor() const noexcept { return rewind_cursor_; }

    // -----------------------------------------------------------------------
    // Multi-Slot Save Manager (--save-dir, F5 quick-save, F9 quick-load)
    // -----------------------------------------------------------------------
    void configure_save_directory(const std::filesystem::path& dir) {
        std::filesystem::create_directories(dir);
        save_dir_ = dir;
        const auto slots_file = dir / "classic_save_slots.bin";
        if (std::filesystem::exists(slots_file)) {
            (void)save_slots_.load_file(slots_file);
        }
    }

    bool has_save_directory() const noexcept { return save_dir_.has_value(); }

    std::wstring quick_save_slot(std::size_t slot_index,
                                 const MatchRuntimeState& state,
                                 const MatchContentIdentity& identity,
                                 const ClassicCampaignState& campaign,
                                 ClassicLanguage lang) {
        if (!save_dir_) {
            return std::wstring(extras_pick(
                lang,
                L"Pass --save-dir PATH to enable save slots",
                L"\u0645\u0631\u0651\u0631 --save-dir \u0644\u062A\u0641\u0639\u064A\u0644 \u062E\u0627\u0646\u0627\u062A \u0627\u0644\u062D\u0641\u0638",
                L"--save-dir \u3092\u6307\u5B9A\u3057\u3066\u30BB\u30FC\u30D6\u6A5F\u80FD\u3092\u6709\u52B9\u5316"));
        }
        if (slot_index >= agy::kCampaignSaveSlotCount) {
            return L"Invalid slot";
        }
        agy::CampaignSaveRecord rec{};
        rec.campaign = campaign;
        if (rec.campaign.current_stage >= 34u) {
            rec.campaign.current_stage = 0u;
        }
        rec.difficulty = difficulty_.id;
        rec.difficulty_fingerprint = agy::compute_ruleset_fingerprint(difficulty_);
        rec.saved_timestamp_utc = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::system_clock::now().time_since_epoch()).count());
        rec.label = "Slot " + std::to_string(slot_index + 1u) + " Seq " + std::to_string(state.last_sequence);

        if (save_slots_.write_slot(slot_index, rec) != agy::SaveSlotsError::ok ||
            save_slots_.save_file(*save_dir_ / "classic_save_slots.bin") != agy::SaveSlotsError::ok) {
            return L"Failed writing save slot";
        }
        const auto match_file = *save_dir_ / ("slot_" + std::to_string(slot_index) + ".cmjmatch");
        std::ofstream out(match_file, std::ios::binary | std::ios::trunc);
        if (!out) {
            return L"Failed opening match save file";
        }
        write_match_save(out, state, identity);
        out.close();

        return std::wstring(extras_pick(
            lang,
            L"Saved Slot 1",
            L"\u062A\u0645 \u0627\u0644\u062D\u0641\u0638 \u0641\u064A \u0627\u0644\u062E\u0627\u0646\u0629 1",
            L"\u30B9\u30ED\u30C3\u30C81\u306B\u4FDD\u5B58\u3057\u307E\u3057\u305F"));
    }

    std::wstring quick_load_slot(std::size_t slot_index,
                                 MatchRuntimeState& out_state,
                                 const MatchContentIdentity& identity,
                                 ClassicLanguage lang) {
        if (!save_dir_) {
            return std::wstring(extras_pick(
                lang,
                L"Pass --save-dir PATH to enable save slots",
                L"\u0645\u0631\u0651\u0631 --save-dir \u0644\u062A\u0641\u0639\u064A\u0644 \u062E\u0627\u0646\u0627\u062A \u0627\u0644\u062D\u0641\u0638",
                L"--save-dir \u3092\u6307\u5B9A\u3057\u3066\u30BB\u30FC\u30D6\u6A5F\u80FD\u3092\u6709\u52B9\u5316"));
        }
        const auto match_file = *save_dir_ / ("slot_" + std::to_string(slot_index) + ".cmjmatch");
        if (!std::filesystem::exists(match_file)) {
            return std::wstring(extras_pick(
                lang,
                L"Slot 1 is empty",
                L"\u0627\u0644\u062E\u0627\u0646\u0629 1 \u0641\u0627\u0631\u063A\u0629",
                L"\u30B9\u30ED\u30C3\u30C81\u306F\u7A7A\u3067\u3059"));
        }
        std::ifstream in(match_file, std::ios::binary);
        if (!in) {
            return L"Cannot open slot match save";
        }
        out_state = load_match_save(in, identity);
        highlight_frames_.clear();
        rewinding_ = false;
        live_restore_.reset();
        return std::wstring(extras_pick(
            lang,
            L"Loaded Slot 1",
            L"\u062A\u0645 \u062A\u062D\u0645\u064A\u0644 \u0627\u0644\u062E\u0627\u0646\u0629 1",
            L"\u30B9\u30ED\u30C3\u30C81\u3092\u8AAD\u307F\u8FBC\u307F\u307E\u3057\u305F"));
    }

    const agy::CampaignSaveSlots& save_slots() const noexcept { return save_slots_; }

    // -----------------------------------------------------------------------
    // Optional Front-End Shell Overlay (--frontend; no network action launch)
    // -----------------------------------------------------------------------
    void enable_frontend_shell(ClassicLanguage lang) {
        frontend_active_ = true;
        shell_.reset_to_title();
        shell_.mutable_settings().language = to_shell_language(lang);
    }

    bool frontend_active() const noexcept { return frontend_active_; }
    void close_frontend_shell() noexcept { frontend_active_ = false; }

    agy::ShellAction handle_frontend_input(agy::NavInput input, ClassicLanguage& in_out_lang) {
        if (!frontend_active_) {
            return {};
        }
        shell_.mutable_settings().language = to_shell_language(in_out_lang);
        const auto action = shell_.handle_input(input);
        in_out_lang = from_shell_language(shell_.settings().language);
        if (action.kind == agy::ShellActionKind::ApplySettings) {
            (void)set_shader_by_name(shell_.settings().shader_preset_id);
        } else if (action.kind == agy::ShellActionKind::StartNewCampaign ||
                   action.kind == agy::ShellActionKind::LaunchExhibitionMatch ||
                   action.kind == agy::ShellActionKind::ContinueCampaignSlot) {
            frontend_active_ = false;
        }
        return action;
    }

    const agy::FrontEndShell& frontend_shell() const noexcept { return shell_; }

private:
    void apply_shader_preset(ClassicShaderPresetId id) {
        shader_ = builtin_classic_shader_preset(id);
    }

    static agy::Language to_shell_language(ClassicLanguage lang) noexcept {
        switch (lang) {
        case ClassicLanguage::arabic: return agy::Language::AR;
        case ClassicLanguage::japanese: return agy::Language::JA;
        case ClassicLanguage::english:
        default: return agy::Language::EN;
        }
    }

    static ClassicLanguage from_shell_language(agy::Language lang) noexcept {
        switch (lang) {
        case agy::Language::AR: return ClassicLanguage::arabic;
        case agy::Language::JA: return ClassicLanguage::japanese;
        case agy::Language::EN:
        default: return ClassicLanguage::english;
        }
    }

    ClassicShaderPreset shader_{};
    agy::DifficultyProfile difficulty_{};
    std::deque<MatchRuntimeState> highlight_frames_{};
    std::unique_ptr<MatchRuntimeState> live_restore_{};
    bool rewinding_ = false;
    std::size_t rewind_cursor_ = 0u;
    std::optional<std::filesystem::path> save_dir_{};
    agy::CampaignSaveSlots save_slots_{};
    bool frontend_active_ = false;
    agy::FrontEndShell shell_{};
};

} // namespace captain
