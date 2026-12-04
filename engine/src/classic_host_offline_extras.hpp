#pragma once

#include "captain/classic_agy_difficulty_profiles.hpp"
#include "captain/classic_agy_frontend_shell.hpp"
#include "captain/classic_agy_match_flow.hpp"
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
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

enum class ClassicSaveBrowserAction : std::uint8_t {
    save = 0,
    load = 1
};

enum class ClassicSaveBrowserResult : std::uint8_t {
    none = 0,
    saved = 1,
    loaded = 2,
    failed = 3
};

struct ClassicSaveSlotSummary {
    std::size_t slot_index = 0;
    std::uint8_t display_slot = 1;
    bool occupied = false;
    bool has_campaign_record = false;
    bool has_match_file = false;
    bool header_valid = false;
    bool identity_matches = false;
    bool loadable = false;
    std::uint8_t match_stage = 0;
    std::optional<std::uint8_t> home_goals{};
    std::optional<std::uint8_t> away_goals{};
    std::optional<std::uint16_t> clock_remaining{};
    std::uint64_t last_sequence = 0;
    agy::DifficultyProfileId difficulty = agy::DifficultyProfileId::original;
    std::uint64_t saved_timestamp_utc = 0;
    std::string raw_label{};
    std::wstring status_tag{};
    std::wstring display_line{};
};

class ClassicHostOfflineExtras;

class ClassicSaveBrowserOverlay {
public:
    static constexpr std::size_t kSlotCount = agy::kCampaignSaveSlotCount;

    bool active() const noexcept { return active_; }
    std::size_t cursor() const noexcept { return cursor_; }
    ClassicSaveBrowserAction action() const noexcept { return action_; }
    const std::array<ClassicSaveSlotSummary, kSlotCount>& slots() const noexcept { return slots_; }
    const ClassicSaveSlotSummary& selected_slot() const noexcept { return slots_[cursor_]; }
    const std::wstring& status_message() const noexcept { return status_message_; }

    void set_cursor(std::size_t index) noexcept {
        cursor_ = index % kSlotCount;
    }

    void move_cursor(int delta) noexcept {
        if (delta == 0) {
            return;
        }
        const std::ptrdiff_t count = static_cast<std::ptrdiff_t>(kSlotCount);
        std::ptrdiff_t next = (static_cast<std::ptrdiff_t>(cursor_) + (delta % count) + count) % count;
        cursor_ = static_cast<std::size_t>(next);
    }

    void set_action(ClassicSaveBrowserAction act) noexcept { action_ = act; }
    void toggle_action() noexcept {
        action_ = (action_ == ClassicSaveBrowserAction::save)
            ? ClassicSaveBrowserAction::load
            : ClassicSaveBrowserAction::save;
    }

    void set_status_message(std::wstring msg) { status_message_ = std::move(msg); }
    void close() noexcept { active_ = false; }

    void open(const ClassicHostOfflineExtras& extras,
              const MatchContentIdentity& identity,
              ClassicLanguage lang);
    void toggle(const ClassicHostOfflineExtras& extras,
                const MatchContentIdentity& identity,
                ClassicLanguage lang);
    void refresh(const ClassicHostOfflineExtras& extras,
                 const MatchContentIdentity& identity,
                 ClassicLanguage lang);

    ClassicSaveBrowserResult save_selected(ClassicHostOfflineExtras& extras,
                                           const MatchRuntimeState& state,
                                           const MatchContentIdentity& identity,
                                           const ClassicCampaignState& campaign,
                                           ClassicLanguage lang);

    ClassicSaveBrowserResult load_selected(ClassicHostOfflineExtras& extras,
                                           MatchRuntimeState& out_state,
                                           const MatchContentIdentity& identity,
                                           ClassicLanguage lang);

    ClassicSaveBrowserResult confirm_selected(ClassicHostOfflineExtras& extras,
                                              MatchRuntimeState& in_out_state,
                                              const MatchContentIdentity& identity,
                                              const ClassicCampaignState& campaign,
                                              ClassicLanguage lang);

    std::wstring title_text(ClassicLanguage lang) const;
    std::wstring mode_badge_text(ClassicLanguage lang) const;
    std::wstring controls_hint_text(ClassicLanguage lang) const;
    std::wstring no_save_dir_hint(ClassicLanguage lang) const;
    std::wstring slot_row_text(std::size_t index, ClassicLanguage lang) const;

private:
    bool active_ = false;
    std::size_t cursor_ = 0u;
    ClassicSaveBrowserAction action_ = ClassicSaveBrowserAction::save;
    std::array<ClassicSaveSlotSummary, kSlotCount> slots_{};
    std::wstring status_message_{};
};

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
    // Multi-Slot Save Manager (--save-dir, F5 quick-save, F9 quick-load, F10 browser)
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
    const std::optional<std::filesystem::path>& save_directory() const noexcept { return save_dir_; }

    static std::wstring format_slot_number(std::size_t slot_index, ClassicLanguage lang) {
        const auto n = std::to_wstring(slot_index + 1u);
        return (lang == ClassicLanguage::arabic) ? (L"\u200e" + n + L"\u200e") : n;
    }

    static std::wstring format_utc_timestamp(std::uint64_t epoch_seconds, ClassicLanguage lang) {
        if (epoch_seconds == 0u) {
            return L"--";
        }
        const std::time_t tt = static_cast<std::time_t>(epoch_seconds);
        std::tm tm_utc{};
#ifdef _WIN32
        if (gmtime_s(&tm_utc, &tt) != 0) {
            return L"--";
        }
#else
        if (!gmtime_r(&tt, &tm_utc)) {
            return L"--";
        }
#endif
        std::wostringstream oss;
        oss << std::setfill(L'0')
            << std::setw(4) << (tm_utc.tm_year + 1900) << L'-'
            << std::setw(2) << (tm_utc.tm_mon + 1) << L'-'
            << std::setw(2) << tm_utc.tm_mday << L' '
            << std::setw(2) << tm_utc.tm_hour << L':'
            << std::setw(2) << tm_utc.tm_min;
        const auto formatted = oss.str();
        return (lang == ClassicLanguage::arabic) ? (L"\u200e" + formatted + L"\u200e") : formatted;
    }

    static std::wstring localized_difficulty_name(agy::DifficultyProfileId id, ClassicLanguage lang) {
        if (id == agy::DifficultyProfileId::custom) {
            return std::wstring(extras_pick(
                lang, L"Custom", L"\u0645\u062E\u0635\u0635", L"\u30AB\u30B9\u30BF\u30E0"));
        }
        const auto locale = lang == ClassicLanguage::arabic ? agy::DifficultyLocale::ar
            : lang == ClassicLanguage::japanese ? agy::DifficultyLocale::ja
            : agy::DifficultyLocale::en;
        return classic_story_utf8_to_wide(agy::localized_profile_text(id, locale).name);
    }

    bool save_slot_with_status(std::size_t slot_index,
                               const MatchRuntimeState& state,
                               const MatchContentIdentity& identity,
                               const ClassicCampaignState& campaign,
                               ClassicLanguage lang,
                               std::wstring& out_message) {
        if (!save_dir_) {
            out_message = std::wstring(extras_pick(
                lang,
                L"Pass --save-dir PATH to enable save slots",
                L"\u0645\u0631\u0651\u0631 --save-dir \u0644\u062A\u0641\u0639\u064A\u0644 \u062E\u0627\u0646\u0627\u062A \u0627\u0644\u062D\u0641\u0638",
                L"--save-dir \u3092\u6307\u5B9A\u3057\u3066\u30BB\u30FC\u30D6\u6A5F\u80FD\u3092\u6709\u52B9\u5316"));
            return false;
        }
        if (slot_index >= agy::kCampaignSaveSlotCount) {
            out_message = std::wstring(extras_pick(
                lang, L"Invalid slot", L"\u062E\u0627\u0646\u0629 \u063A\u064A\u0631 \u0635\u0627\u0644\u062D\u0629", L"\u7121\u52B9\u306A\u30B9\u30ED\u30C3\u30C8"));
            return false;
        }
        agy::CampaignSaveRecord rec{};
        rec.campaign = campaign;
        if (rec.campaign.current_stage == 0u && state.session.experience &&
            state.session.experience->opponent_stage < 34u) {
            rec.campaign.current_stage = state.session.experience->opponent_stage;
        }
        if (rec.campaign.current_stage >= 34u) {
            rec.campaign.current_stage = 0u;
        }
        rec.difficulty = difficulty_.id;
        rec.difficulty_fingerprint = agy::compute_ruleset_fingerprint(difficulty_);
        rec.saved_timestamp_utc = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::system_clock::now().time_since_epoch()).count());
        rec.label = "Slot " + std::to_string(slot_index + 1u) + " Seq " + std::to_string(state.last_sequence);

        const auto match_file = *save_dir_ / ("slot_" + std::to_string(slot_index) + ".cmjmatch");
        try {
            std::ostringstream encoded(std::ios::binary);
            write_match_save(encoded, state, identity);
            const auto bytes = encoded.str();
            const auto tmp_file = *save_dir_ / ("slot_" + std::to_string(slot_index) + ".cmjmatch.tmp");
            {
                std::ofstream out(tmp_file, std::ios::binary | std::ios::trunc);
                if (!out) {
                    out_message = std::wstring(extras_pick(
                        lang,
                        L"Failed opening match save file",
                        L"\u0641\u0634\u0644 \u0641\u062A\u062D \u0645\u0644\u0641 \u062D\u0641\u0638 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629",
                        L"\u8A66\u5408\u30BB\u30FC\u30D6\u30D5\u30A1\u30A4\u30EB\u3092\u958B\u3051\u307E\u305B\u3093\u3067\u3057\u305F"));
                    return false;
                }
                out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
                out.flush();
                if (!out) {
                    std::error_code ec;
                    std::filesystem::remove(tmp_file, ec);
                    out_message = std::wstring(extras_pick(
                        lang,
                        L"Failed writing match save file",
                        L"\u0641\u0634\u0644 \u0643\u062A\u0627\u0628\u0629 \u0645\u0644\u0641 \u062D\u0641\u0638 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629",
                        L"\u8A66\u5408\u30BB\u30FC\u30D6\u30D5\u30A1\u30A4\u30EB\u306E\u66F8\u8FBC\u306B\u5931\u6557\u3057\u307E\u3057\u305F"));
                    return false;
                }
            }
            std::error_code ec;
            std::filesystem::rename(tmp_file, match_file, ec);
            if (ec) {
                std::filesystem::remove(match_file, ec);
                ec.clear();
                std::filesystem::rename(tmp_file, match_file, ec);
                if (ec) {
                    std::filesystem::remove(tmp_file, ec);
                    out_message = std::wstring(extras_pick(
                        lang,
                        L"Failed committing match save file",
                        L"\u0641\u0634\u0644 \u062A\u062B\u0628\u064A\u062A \u0645\u0644\u0641 \u062D\u0641\u0638 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629",
                        L"\u8A66\u5408\u30BB\u30FC\u30D6\u30D5\u30A1\u30A4\u30EB\u306E\u78BA\u5B9A\u306B\u5931\u6557\u3057\u307E\u3057\u305F"));
                    return false;
                }
            }
        } catch (const std::exception& ex) {
            out_message = classic_story_utf8_to_wide(ex.what());
            return false;
        }

        if (save_slots_.write_slot(slot_index, rec) != agy::SaveSlotsError::ok ||
            save_slots_.save_file(*save_dir_ / "classic_save_slots.bin") != agy::SaveSlotsError::ok) {
            out_message = std::wstring(extras_pick(
                lang,
                L"Failed writing save slot",
                L"\u0641\u0634\u0644 \u062D\u0641\u0638 \u0627\u0644\u062E\u0627\u0646\u0629",
                L"\u30BB\u30FC\u30D6\u30B9\u30ED\u30C3\u30C8\u306E\u66F8\u8FBC\u306B\u5931\u6557\u3057\u307E\u3057\u305F"));
            return false;
        }

        const auto slot_txt = format_slot_number(slot_index, lang);
        switch (lang) {
        case ClassicLanguage::arabic:
            out_message = L"\u062A\u0645 \u0627\u0644\u062D\u0641\u0638 \u0641\u064A \u0627\u0644\u062E\u0627\u0646\u0629 " + slot_txt;
            break;
        case ClassicLanguage::japanese:
            out_message = L"\u30B9\u30ED\u30C3\u30C8" + slot_txt + L"\u306B\u4FDD\u5B58\u3057\u307E\u3057\u305F";
            break;
        case ClassicLanguage::english:
        default:
            out_message = L"Saved Slot " + slot_txt;
            break;
        }
        return true;
    }

    std::wstring quick_save_slot(std::size_t slot_index,
                                 const MatchRuntimeState& state,
                                 const MatchContentIdentity& identity,
                                 const ClassicCampaignState& campaign,
                                 ClassicLanguage lang) {
        std::wstring msg;
        (void)save_slot_with_status(slot_index, state, identity, campaign, lang, msg);
        return msg;
    }

    bool load_slot_with_status(std::size_t slot_index,
                               MatchRuntimeState& out_state,
                               const MatchContentIdentity& identity,
                               ClassicLanguage lang,
                               std::wstring& out_message) {
        if (!save_dir_) {
            out_message = std::wstring(extras_pick(
                lang,
                L"Pass --save-dir PATH to enable save slots",
                L"\u0645\u0631\u0651\u0631 --save-dir \u0644\u062A\u0641\u0639\u064A\u0644 \u062E\u0627\u0646\u0627\u062A \u0627\u0644\u062D\u0641\u0638",
                L"--save-dir \u3092\u6307\u5B9A\u3057\u3066\u30BB\u30FC\u30D6\u6A5F\u80FD\u3092\u6709\u52B9\u5316"));
            return false;
        }
        if (slot_index >= agy::kCampaignSaveSlotCount) {
            out_message = std::wstring(extras_pick(
                lang, L"Invalid slot", L"\u062E\u0627\u0646\u0629 \u063A\u064A\u0631 \u0635\u0627\u0644\u062D\u0629", L"\u7121\u52B9\u306A\u30B9\u30ED\u30C3\u30C8"));
            return false;
        }
        const auto slot_txt = format_slot_number(slot_index, lang);
        const auto match_file = *save_dir_ / ("slot_" + std::to_string(slot_index) + ".cmjmatch");
        if (!std::filesystem::exists(match_file)) {
            switch (lang) {
            case ClassicLanguage::arabic:
                out_message = L"\u0627\u0644\u062E\u0627\u0646\u0629 " + slot_txt + L" \u0641\u0627\u0631\u063A\u0629";
                break;
            case ClassicLanguage::japanese:
                out_message = L"\u30B9\u30ED\u30C3\u30C8" + slot_txt + L"\u306F\u7A7A\u3067\u3059";
                break;
            case ClassicLanguage::english:
            default:
                out_message = L"Slot " + slot_txt + L" is empty";
                break;
            }
            return false;
        }
        std::ifstream in(match_file, std::ios::binary);
        if (!in) {
            out_message = std::wstring(extras_pick(
                lang,
                L"Cannot open slot match save",
                L"\u062A\u0639\u0630\u0631 \u0641\u062A\u062D \u0645\u0644\u0641 \u062D\u0641\u0638 \u0627\u0644\u062E\u0627\u0646\u0629",
                L"\u30B9\u30ED\u30C3\u30C8\u306E\u30BB\u30FC\u30D6\u3092\u958B\u3051\u307E\u305B\u3093"));
            return false;
        }
        try {
            MatchRuntimeState loaded = load_match_save(in, identity);
            out_state = std::move(loaded);
        } catch (const std::exception& ex) {
            switch (lang) {
            case ClassicLanguage::arabic:
                out_message = L"\u0641\u0634\u0644 \u062A\u062D\u0645\u064A\u0644 \u0627\u0644\u062E\u0627\u0646\u0629 " + slot_txt;
                break;
            case ClassicLanguage::japanese:
                out_message = L"\u30B9\u30ED\u30C3\u30C8" + slot_txt + L"\u306E\u8AAD\u8FBC\u306B\u5931\u6557\u3057\u307E\u3057\u305F";
                break;
            case ClassicLanguage::english:
            default:
                out_message = L"Slot " + slot_txt + L" failed: " + classic_story_utf8_to_wide(ex.what());
                break;
            }
            return false;
        }
        if (const auto* rec = save_slots_.slot(slot_index)) {
            if (rec->difficulty != agy::DifficultyProfileId::custom) {
                difficulty_ = agy::builtin_difficulty_profile(rec->difficulty);
            }
        }
        highlight_frames_.clear();
        rewinding_ = false;
        live_restore_.reset();
        switch (lang) {
        case ClassicLanguage::arabic:
            out_message = L"\u062A\u0645 \u062A\u062D\u0645\u064A\u0644 \u0627\u0644\u062E\u0627\u0646\u0629 " + slot_txt;
            break;
        case ClassicLanguage::japanese:
            out_message = L"\u30B9\u30ED\u30C3\u30C8" + slot_txt + L"\u3092\u8AAD\u307F\u8FBC\u307F\u307E\u3057\u305F";
            break;
        case ClassicLanguage::english:
        default:
            out_message = L"Loaded Slot " + slot_txt;
            break;
        }
        return true;
    }

    std::wstring quick_load_slot(std::size_t slot_index,
                                 MatchRuntimeState& out_state,
                                 const MatchContentIdentity& identity,
                                 ClassicLanguage lang) {
        std::wstring msg;
        (void)load_slot_with_status(slot_index, out_state, identity, lang, msg);
        return msg;
    }

    ClassicSaveSlotSummary inspect_save_slot(std::size_t slot_index,
                                             const MatchContentIdentity& identity,
                                             ClassicLanguage lang) const {
        ClassicSaveSlotSummary summary{};
        summary.slot_index = slot_index;
        summary.display_slot = static_cast<std::uint8_t>(slot_index + 1u);
        if (slot_index >= agy::kCampaignSaveSlotCount) {
            return summary;
        }

        if (const auto* rec = save_slots_.slot(slot_index)) {
            summary.has_campaign_record = true;
            summary.match_stage = rec->campaign.current_stage < 34u ? rec->campaign.current_stage : std::uint8_t{0};
            summary.difficulty = rec->difficulty;
            summary.saved_timestamp_utc = rec->saved_timestamp_utc;
            summary.raw_label = rec->label;
        }

        if (save_dir_) {
            const auto match_file = *save_dir_ / ("slot_" + std::to_string(slot_index) + ".cmjmatch");
            std::error_code ec;
            if (std::filesystem::exists(match_file, ec) && !ec) {
                summary.has_match_file = true;
                std::ifstream in(match_file, std::ios::binary);
                if (in) {
                    std::vector<std::uint8_t> raw(
                        (std::istreambuf_iterator<char>(in)),
                        std::istreambuf_iterator<char>());
                    if (raw.size() >= 17u &&
                        std::string_view(reinterpret_cast<const char*>(raw.data()), 8u) == "CMJMATCH") {
                        const std::uint8_t version = raw[8];
                        const std::uint32_t payload_size =
                            static_cast<std::uint32_t>(raw[9]) |
                            (static_cast<std::uint32_t>(raw[10]) << 8u) |
                            (static_cast<std::uint32_t>(raw[11]) << 16u) |
                            (static_cast<std::uint32_t>(raw[12]) << 24u);
                        const std::uint32_t expected_crc =
                            static_cast<std::uint32_t>(raw[13]) |
                            (static_cast<std::uint32_t>(raw[14]) << 8u) |
                            (static_cast<std::uint32_t>(raw[15]) << 16u) |
                            (static_cast<std::uint32_t>(raw[16]) << 24u);
                        if (version >= 1u && version <= 21u &&
                            payload_size <= 1024u * 1024u &&
                            raw.size() == 17u + static_cast<std::size_t>(payload_size)) {
                            std::vector<std::uint8_t> payload(raw.begin() + 17, raw.end());
                            if (agy::save_slots_crc32(payload) == expected_crc) {
                                summary.header_valid = true;
                                const bool has_nonzero_id = std::any_of(
                                    identity.begin(), identity.end(),
                                    [](std::uint8_t b) { return b != 0u; });
                                if (has_nonzero_id && payload.size() >= identity.size() &&
                                    std::equal(identity.begin(), identity.end(), payload.begin())) {
                                    summary.identity_matches = true;
                                    try {
                                        std::istringstream iss(
                                            std::string(reinterpret_cast<const char*>(raw.data()), raw.size()),
                                            std::ios::binary);
                                        const auto loaded = load_match_save(iss, identity);
                                        summary.loadable = true;
                                        summary.last_sequence = loaded.last_sequence;
                                        summary.clock_remaining = loaded.session.current.clock.remaining;
                                        if (loaded.session.score) {
                                            summary.home_goals = loaded.session.score->left_goals;
                                            summary.away_goals = loaded.session.score->right_goals;
                                        }
                                        if (loaded.session.experience &&
                                            loaded.session.experience->opponent_stage < 34u) {
                                            summary.match_stage = loaded.session.experience->opponent_stage;
                                        }
                                    } catch (const std::exception&) {
                                        summary.loadable = false;
                                        summary.header_valid = false;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        summary.occupied = summary.has_campaign_record || summary.has_match_file;

        const bool rtl = (lang == ClassicLanguage::arabic);
        const auto ltr_wrap = [rtl](std::wstring text) -> std::wstring {
            return rtl ? (L"\u200e" + text + L"\u200e") : text;
        };
        const auto slot_num = ltr_wrap(std::to_wstring(summary.display_slot));

        if (!summary.occupied) {
            summary.status_tag = std::wstring(extras_pick(
                lang, L"EMPTY", L"\u0641\u0627\u0631\u063A\u0629", L"\u7A7A\u304D"));
            switch (lang) {
            case ClassicLanguage::arabic:
                summary.display_line = L"\u0627\u0644\u062E\u0627\u0646\u0629 " + slot_num + L"  [" + summary.status_tag + L"]";
                break;
            case ClassicLanguage::japanese:
                summary.display_line = L"\u30B9\u30ED\u30C3\u30C8 " + slot_num + L"  [" + summary.status_tag + L"]";
                break;
            case ClassicLanguage::english:
            default:
                summary.display_line = L"Slot " + slot_num + L"  [" + summary.status_tag + L"]";
                break;
            }
            return summary;
        }

        if (summary.has_match_file) {
            if (!summary.header_valid) {
                summary.status_tag = std::wstring(extras_pick(
                    lang, L"BAD HDR", L"\u0631\u0623\u0633 \u062A\u0627\u0644\u0641", L"\u30D8\u30C3\u30C0\u7834\u640D"));
            } else if (!summary.identity_matches) {
                summary.status_tag = std::wstring(extras_pick(
                    lang, L"MISMATCH", L"\u062A\u0639\u0627\u0631\u0636", L"\u4E0D\u4E00\u81F4"));
            } else if (summary.loadable) {
                summary.status_tag = std::wstring(extras_pick(
                    lang, L"OK", L"\u062C\u0627\u0647\u0632", L"\u6709\u52B9"));
            } else {
                summary.status_tag = std::wstring(extras_pick(
                    lang, L"ERR", L"\u062E\u0637\u0623", L"\u30A8\u30E9\u30FC"));
            }
        } else {
            summary.status_tag = std::wstring(extras_pick(
                lang, L"META", L"\u0628\u064A\u0627\u0646\u0627\u062A", L"\u30E1\u30BF"));
        }

        const std::wstring stage_num = ltr_wrap(std::to_wstring(static_cast<unsigned>(summary.match_stage) + 1u));
        const std::wstring score_txt = (summary.home_goals && summary.away_goals)
            ? ltr_wrap(std::to_wstring(*summary.home_goals) + L"-" + std::to_wstring(*summary.away_goals))
            : L"?-?";
        const std::wstring clk_txt = summary.clock_remaining
            ? ltr_wrap(std::to_wstring(*summary.clock_remaining))
            : L"--";
        const std::wstring diff_txt = localized_difficulty_name(summary.difficulty, lang);
        const std::wstring ts_txt = format_utc_timestamp(summary.saved_timestamp_utc, lang);

        switch (lang) {
        case ClassicLanguage::arabic:
            summary.display_line =
                L"\u0627\u0644\u062E\u0627\u0646\u0629 " + slot_num +
                L" \u00B7 \u0645 " + stage_num +
                L" \u00B7 " + score_txt +
                L" \u00B7 \u0648 " + clk_txt +
                L" \u00B7 " + diff_txt +
                L" \u00B7 " + ts_txt +
                L" [" + summary.status_tag + L"]";
            break;
        case ClassicLanguage::japanese:
            summary.display_line =
                L"\u30B9\u30ED\u30C3\u30C8" + slot_num +
                L" \u00B7 S" + stage_num +
                L" \u00B7 " + score_txt +
                L" \u00B7 \u6642" + clk_txt +
                L" \u00B7 " + diff_txt +
                L" \u00B7 " + ts_txt +
                L" [" + summary.status_tag + L"]";
            break;
        case ClassicLanguage::english:
        default:
            summary.display_line =
                L"Slot " + slot_num +
                L" \u00B7 Stg " + stage_num +
                L" \u00B7 " + score_txt +
                L" \u00B7 Clk " + clk_txt +
                L" \u00B7 " + diff_txt +
                L" \u00B7 " + ts_txt +
                L" [" + summary.status_tag + L"]";
            break;
        }
        return summary;
    }

    std::array<ClassicSaveSlotSummary, agy::kCampaignSaveSlotCount> inspect_all_save_slots(
        const MatchContentIdentity& identity,
        ClassicLanguage lang) const {
        std::array<ClassicSaveSlotSummary, agy::kCampaignSaveSlotCount> out{};
        for (std::size_t i = 0; i < agy::kCampaignSaveSlotCount; ++i) {
            out[i] = inspect_save_slot(i, identity, lang);
        }
        return out;
    }

    const ClassicSaveBrowserOverlay& save_browser() const noexcept { return save_browser_; }
    ClassicSaveBrowserOverlay& mutable_save_browser() noexcept { return save_browser_; }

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
    ClassicSaveBrowserOverlay save_browser_{};
    bool frontend_active_ = false;
    agy::FrontEndShell shell_{};
};

inline void ClassicSaveBrowserOverlay::open(const ClassicHostOfflineExtras& extras,
                                            const MatchContentIdentity& identity,
                                            ClassicLanguage lang) {
    active_ = true;
    status_message_.clear();
    refresh(extras, identity, lang);
}

inline void ClassicSaveBrowserOverlay::toggle(const ClassicHostOfflineExtras& extras,
                                              const MatchContentIdentity& identity,
                                              ClassicLanguage lang) {
    if (active_) {
        close();
    } else {
        open(extras, identity, lang);
    }
}

inline void ClassicSaveBrowserOverlay::refresh(const ClassicHostOfflineExtras& extras,
                                               const MatchContentIdentity& identity,
                                               ClassicLanguage lang) {
    slots_ = extras.inspect_all_save_slots(identity, lang);
}

inline ClassicSaveBrowserResult ClassicSaveBrowserOverlay::save_selected(
    ClassicHostOfflineExtras& extras,
    const MatchRuntimeState& state,
    const MatchContentIdentity& identity,
    const ClassicCampaignState& campaign,
    ClassicLanguage lang) {
    action_ = ClassicSaveBrowserAction::save;
    std::wstring msg;
    const bool ok = extras.save_slot_with_status(cursor_, state, identity, campaign, lang, msg);
    status_message_ = std::move(msg);
    refresh(extras, identity, lang);
    return ok ? ClassicSaveBrowserResult::saved : ClassicSaveBrowserResult::failed;
}

inline ClassicSaveBrowserResult ClassicSaveBrowserOverlay::load_selected(
    ClassicHostOfflineExtras& extras,
    MatchRuntimeState& out_state,
    const MatchContentIdentity& identity,
    ClassicLanguage lang) {
    action_ = ClassicSaveBrowserAction::load;
    std::wstring msg;
    const bool ok = extras.load_slot_with_status(cursor_, out_state, identity, lang, msg);
    status_message_ = std::move(msg);
    refresh(extras, identity, lang);
    if (ok) {
        active_ = false;
        return ClassicSaveBrowserResult::loaded;
    }
    return ClassicSaveBrowserResult::failed;
}

inline ClassicSaveBrowserResult ClassicSaveBrowserOverlay::confirm_selected(
    ClassicHostOfflineExtras& extras,
    MatchRuntimeState& in_out_state,
    const MatchContentIdentity& identity,
    const ClassicCampaignState& campaign,
    ClassicLanguage lang) {
    if (action_ == ClassicSaveBrowserAction::load) {
        return load_selected(extras, in_out_state, identity, lang);
    }
    return save_selected(extras, in_out_state, identity, campaign, lang);
}

inline std::wstring ClassicSaveBrowserOverlay::title_text(ClassicLanguage lang) const {
    return std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"Save Slots (1-8)",
        L"\u062E\u0627\u0646\u0627\u062A \u0627\u0644\u062D\u0641\u0638 (\u200e1-8\u200e)",
        L"\u30BB\u30FC\u30D6\u30B9\u30ED\u30C3\u30C8 (1-8)"));
}

inline std::wstring ClassicSaveBrowserOverlay::mode_badge_text(ClassicLanguage lang) const {
    if (action_ == ClassicSaveBrowserAction::load) {
        return std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang,
            L"MODE: LOAD",
            L"\u0627\u0644\u0648\u0636\u0639: \u062A\u062D\u0645\u064A\u0644",
            L"\u30E2\u30FC\u30C9: \u8AAD\u8FBC"));
    }
    return std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"MODE: SAVE",
        L"\u0627\u0644\u0648\u0636\u0639: \u062D\u0641\u0638",
        L"\u30E2\u30FC\u30C9: \u4FDD\u5B58"));
}

inline std::wstring ClassicSaveBrowserOverlay::controls_hint_text(ClassicLanguage lang) const {
    return std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"Up/Down Slot \u00B7 Left/Right Mode \u00B7 S Save \u00B7 L Load \u00B7 Enter/Z Apply \u00B7 Esc/F10 Close",
        L"\u0623\u0639\u0644\u0649/\u0623\u0633\u0641\u0644 \u062E\u0627\u0646\u0629 \u00B7 \u064A\u0645\u064A\u0646/\u064A\u0633\u0627\u0631 \u0627\u0644\u0648\u0636\u0639 \u00B7 S \u062D\u0641\u0638 \u00B7 L \u062A\u062D\u0645\u064A\u0644 \u00B7 Enter/Z \u062A\u0646\u0641\u064A\u0630 \u00B7 Esc/F10 \u0625\u063A\u0644\u0627\u0642",
        L"\u4E0A\u4E0B \u30B9\u30ED\u30C3\u30C8 \u00B7 \u5DE6\u53F3 \u5207\u66FF \u00B7 S \u4FDD\u5B58 \u00B7 L \u8AAD\u8FBC \u00B7 Enter/Z \u6C7A\u5B9A \u00B7 Esc/F10 \u9589\u3058\u308B"));
}

inline std::wstring ClassicSaveBrowserOverlay::no_save_dir_hint(ClassicLanguage lang) const {
    return std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"Pass --save-dir PATH to enable save slots",
        L"\u0645\u0631\u0651\u0631 --save-dir \u0644\u062A\u0641\u0639\u064A\u0644 \u062E\u0627\u0646\u0627\u062A \u0627\u0644\u062D\u0641\u0638",
        L"--save-dir \u3092\u6307\u5B9A\u3057\u3066\u30BB\u30FC\u30D6\u6A5F\u80FD\u3092\u6709\u52B9\u5316"));
}

inline std::wstring ClassicSaveBrowserOverlay::slot_row_text(std::size_t index, ClassicLanguage lang) const {
    if (index >= kSlotCount) {
        return {};
    }
    return classic_menu_item_text(slots_[index].display_line, index == cursor_, lang);
}

struct ClassicPostMatchCampaignSummary {
    bool has_last_result = false;
    bool campaign_complete = false;
    bool stage_advanced = false;
    std::uint8_t stage_zero_based = 0;
    std::uint8_t next_stage_zero_based = 0;
    std::uint8_t campaign_act = 0;
    std::uint8_t opponent_team_id = 3;
    std::uint8_t home_goals = 0;
    std::uint8_t away_goals = 0;
    std::uint16_t xp_earned = 0;
    bool xp_is_awarded_delta = false;
    std::vector<std::pair<std::wstring, std::uint8_t>> level_ups{};
    std::wstring header_line{};
    std::wstring stage_line{};
    std::wstring rival_line{};
    std::wstring xp_line{};
    std::wstring level_ups_line{};
    std::wstring next_stage_line{};
};

inline std::wstring_view classic_campaign_act_label(std::uint8_t act, ClassicLanguage lang) noexcept {
    switch (act) {
    case 0:
        return ClassicHostOfflineExtras::extras_pick(
            lang, L"Rio Cup", L"\u0643\u0623\u0633 \u0631\u064A\u0648", L"\u30EA\u30AA\u30AB\u30C3\u30D7");
    case 1:
        return ClassicHostOfflineExtras::extras_pick(
            lang, L"High School", L"\u0628\u0637\u0648\u0644\u0629 \u0627\u0644\u0645\u062F\u0627\u0631\u0633", L"\u5168\u56FD\u5927\u4F1A");
    case 2:
    default:
        return ClassicHostOfflineExtras::extras_pick(
            lang, L"World Youth", L"\u0628\u0637\u0648\u0644\u0629 \u0627\u0644\u0639\u0627\u0644\u0645", L"\u30EF\u30FC\u30EB\u30C9\u30E6\u30FC\u30B9");
    }
}

inline std::wstring classic_campaign_rtl_num(unsigned value, bool rtl) {
    const auto num = std::to_wstring(value);
    return rtl ? (std::wstring(L"\u202A") + num + L"\u202C") : num;
}

inline std::optional<std::uint8_t> find_player_level_for_type(const PhaseSessionState& session,
                                                              std::uint8_t player_type) noexcept {
    for (std::size_t i = 0; i < 11u; ++i) {
        if (session.current.field.roster[i].type == player_type) {
            return session.current.field.roster[i].level;
        }
    }
    if (session.campaign && session.campaign->reserves) {
        for (const auto& res : *session.campaign->reserves) {
            if (res.type == player_type) {
                return res.level;
            }
        }
    }
    return std::nullopt;
}

inline ClassicPostMatchCampaignSummary build_classic_post_match_campaign_summary(
    const MatchRuntimeState& state,
    const ClassicMatchFlowState& flow,
    ClassicLanguage lang,
    const ClassicNameBankOverride* custom_names = nullptr) {
    ClassicPostMatchCampaignSummary out{};
    const bool rtl = is_classic_rtl(lang);
    const auto& session = state.session;
    const auto* last_result = (session.campaign && session.campaign->last_result)
                                  ? &*session.campaign->last_result
                                  : nullptr;

    std::uint8_t stage0 = flow.original.stage;
    if (last_result) {
        out.has_last_result = true;
        stage0 = last_result->finished_stage26;
    } else if (session.experience) {
        stage0 = session.experience->opponent_stage;
    }
    if (stage0 >= 34u) {
        stage0 = 33u;
    }
    out.stage_zero_based = stage0;

    out.campaign_act = session.experience && session.experience->campaign < 3u
                           ? session.experience->campaign
                           : default_classic_campaign_for_stage(stage0);
    out.opponent_team_id = (session.lifecycle && session.lifecycle->opponent2b && *session.lifecycle->opponent2b > 0u)
                               ? *session.lifecycle->opponent2b
                               : static_cast<std::uint8_t>(stage0 + 3u);

    out.home_goals = session.score ? session.score->left_goals : flow.home_goals;
    out.away_goals = session.score ? session.score->right_goals : flow.away_goals;
    if (last_result) {
        out.home_goals = last_result->goals[0];
        out.away_goals = last_result->goals[1];
    }

    const bool lifecycle_ending = session.lifecycle && session.lifecycle->stage == ClassicMatchLifecycleStage::ending;
    const bool record_ending = last_result && last_result->stage == ClassicCompletedMatchStage::ending;
    out.campaign_complete = lifecycle_ending || record_ending;

    const auto route = last_result ? std::optional<ClassicResultRoute>{last_result->route} : flow.result_route;
    const bool won_or_adv = route && (*route == ClassicResultRoute::home_win_scene ||
                                      *route == ClassicResultRoute::advance_after_draw);
    if (won_or_adv && stage0 >= 33u) {
        out.campaign_complete = true;
        out.stage_advanced = false;
        out.next_stage_zero_based = 33u;
    } else if (won_or_adv) {
        out.stage_advanced = !out.campaign_complete;
        out.next_stage_zero_based = (last_result && last_result->resumed_stage26)
                                        ? std::min<std::uint8_t>(*last_result->resumed_stage26, 33u)
                                        : static_cast<std::uint8_t>(stage0 + 1u);
    } else {
        out.stage_advanced = false;
        out.next_stage_zero_based = stage0;
    }

    if (last_result && last_result->awarded_base) {
        out.xp_earned = *last_result->awarded_base;
        out.xp_is_awarded_delta = true;
    } else if (session.experience) {
        std::uint32_t sum = 0u;
        for (std::size_t i = 0; i < 11u; ++i) {
            sum += session.experience->totals[i];
        }
        out.xp_earned = static_cast<std::uint16_t>(std::min<std::uint32_t>(sum, 65535u));
        out.xp_is_awarded_delta = false;
    }

    if (last_result) {
        for (const auto ptype : last_result->changed_types) {
            const auto name = classic_player_type_name(ptype, lang, custom_names);
            const auto lvl = find_player_level_for_type(session, ptype).value_or(1u);
            out.level_ups.emplace_back(name, lvl);
        }
    }

    out.header_line = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        out.campaign_complete ? L"CAMPAIGN SUMMARY (34/34)" : L"CAMPAIGN STAGE SUMMARY",
        out.campaign_complete ? L"\u0645\u0644\u062E\u0635 \u0627\u0644\u0628\u0637\u0648\u0644\u0629 (\u202A34/34\u202C)" : L"\u0645\u0644\u062E\u0635 \u0645\u0631\u062D\u0644\u0629 \u0627\u0644\u0628\u0637\u0648\u0644\u0629",
        out.campaign_complete ? L"\u5927\u4F1A\u30AF\u30EA\u30A2 (34/34)" : L"\u30B9\u30C8\u30FC\u30EA\u30FC\u9032\u884C\u30B5\u30DE\u30EA\u30FC"));

    const auto act_name = classic_campaign_act_label(out.campaign_act, lang);
    const std::wstring stg_ratio = classic_campaign_rtl_num(static_cast<unsigned>(out.stage_zero_based) + 1u, rtl) + L"/" + classic_campaign_rtl_num(34u, rtl);
    switch (lang) {
    case ClassicLanguage::arabic:
        out.stage_line = L"\u0627\u0644\u0645\u0631\u062D\u0644\u0629 " + stg_ratio + L" (" + std::wstring(act_name) + L")";
        out.rival_line = L"\u0627\u0644\u062E\u0635\u0645 #" + classic_campaign_rtl_num(out.opponent_team_id, rtl) +
                         L"  \u00B7  " + classic_score_text(out.home_goals, out.away_goals, lang);
        out.xp_line = (out.xp_is_awarded_delta ? L"\u0627\u0644\u062E\u0628\u0631\u0629 \u0627\u0644\u0645\u0643\u062A\u0633\u0628\u0629: +"
                                               : L"\u0645\u062C\u0645\u0648\u0639 \u0627\u0644\u062E\u0628\u0631\u0629: ") +
                      classic_campaign_rtl_num(out.xp_earned, rtl);
        break;
    case ClassicLanguage::japanese:
        out.stage_line = L"\u30B9\u30C6\u30FC\u30B8 " + stg_ratio + L" (" + std::wstring(act_name) + L")";
        out.rival_line = L"\u5BFE\u6226 #" + std::to_wstring(out.opponent_team_id) +
                         L"  \u00B7  " + classic_score_text(out.home_goals, out.away_goals, lang);
        out.xp_line = (out.xp_is_awarded_delta ? L"\u7372\u5F97XP: +" : L"\u7D2F\u8A08XP: ") + std::to_wstring(out.xp_earned);
        break;
    case ClassicLanguage::english:
    default:
        out.stage_line = L"Stage " + stg_ratio + L" (" + std::wstring(act_name) + L")";
        out.rival_line = L"Rival #" + std::to_wstring(out.opponent_team_id) +
                         L"  \u00B7  " + classic_score_text(out.home_goals, out.away_goals, lang);
        out.xp_line = (out.xp_is_awarded_delta ? L"XP Earned: +" : L"Squad XP: ") + std::to_wstring(out.xp_earned);
        break;
    }

    if (out.level_ups.empty()) {
        out.level_ups_line = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang,
            L"Level-Ups: None",
            L"\u0627\u0644\u062A\u0631\u0642\u064A\u0627\u062A: \u0644\u0627 \u064A\u0648\u062C\u062F",
            L"\u30EC\u30D9\u30EB\u30A2\u30C3\u30D7: \u306A\u3057"));
    } else {
        std::wstring names;
        const std::size_t shown = std::min<std::size_t>(out.level_ups.size(), 3u);
        for (std::size_t i = 0; i < shown; ++i) {
            if (i > 0u) {
                names += L", ";
            }
            names += out.level_ups[i].first + L" Lv" + classic_campaign_rtl_num(out.level_ups[i].second, rtl);
        }
        if (out.level_ups.size() > shown) {
            names += L" +" + classic_campaign_rtl_num(static_cast<unsigned>(out.level_ups.size() - shown), rtl);
        }
        out.level_ups_line = std::wstring(ClassicHostOfflineExtras::extras_pick(
                                 lang,
                                 L"Level-Ups: ",
                                 L"\u0627\u0644\u062A\u0631\u0642\u064A\u0627\u062A: ",
                                 L"\u30EC\u30D9\u30EB\u30A2\u30C3\u30D7: ")) +
                             names;
    }

    if (out.campaign_complete) {
        out.next_stage_line = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang,
            L"All 34 Stages Cleared!",
            L"\u062A\u0645 \u0625\u0646\u0647\u0627\u0621 \u062C\u0645\u064A\u0639 \u0627\u0644\u0645\u0631\u0627\u062D\u0644 (\u202A34/34\u202C)!",
            L"\u516834\u30B9\u30C6\u30FC\u30B8\u30AF\u30EA\u30A2\uFF01"));
    } else {
        const std::wstring next_ratio = classic_campaign_rtl_num(static_cast<unsigned>(out.next_stage_zero_based) + 1u, rtl) + L"/" + classic_campaign_rtl_num(34u, rtl);
        if (out.stage_advanced) {
            out.next_stage_line = std::wstring(ClassicHostOfflineExtras::extras_pick(
                                      lang,
                                      L"Next: Stage ",
                                      L"\u0627\u0644\u062A\u0627\u0644\u064A: \u0627\u0644\u0645\u0631\u062D\u0644\u0629 ",
                                      L"\u6B21\u6226: \u30B9\u30C6\u30FC\u30B8 ")) +
                                  next_ratio;
        } else {
            out.next_stage_line = std::wstring(ClassicHostOfflineExtras::extras_pick(
                                      lang,
                                      L"Next: Retry Stage ",
                                      L"\u0627\u0644\u062A\u0627\u0644\u064A: \u0625\u0639\u0627\u062F\u0629 \u0627\u0644\u0645\u0631\u062D\u0644\u0629 ",
                                      L"\u6B21\u6226: \u518D\u6311\u6226 \u30B9\u30C6\u30FC\u30B8 ")) +
                                  next_ratio;
        }
    }
    return out;
}

} // namespace captain
