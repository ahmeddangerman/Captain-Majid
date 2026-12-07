#pragma once

#include "captain/classic_agy_difficulty_profiles.hpp"
#include "captain/classic_agy_frontend_shell.hpp"
#include "captain/classic_agy_input_map.hpp"
#include "captain/classic_agy_match_clock_view.hpp"
#include "captain/classic_agy_match_flow.hpp"
#include "captain/classic_agy_match_stats.hpp"
#include "captain/classic_agy_mod_manifest.hpp"
#include "captain/classic_agy_replay_theater.hpp"
#include "captain/classic_agy_save_slots.hpp"
#include "captain/classic_agy_shader_presets.hpp"
#include "captain/classic_agy_tactics.hpp"
#include "captain/classic_agy_widescreen_layout.hpp"
#include "captain/classic_campaign.hpp"
#include "captain/classic_fixture_content.hpp"
#include "captain/classic_localization.hpp"
#include "captain/classic_original_password.hpp"
#include "captain/classic_roster_setup.hpp"
#include "captain/field_player_profile.hpp"
#include "captain/match_client.hpp"
#include "captain/match_runtime.hpp"
#include "captain/match_save.hpp"
#include "captain/shot_power.hpp"
#include "classic_host_audio.hpp"
#include "classic_host_story.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <cwchar>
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
    failed = 3,
    confirm_delete_pending = 4,
    deleted = 5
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
    std::uint8_t period_index = 1;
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

struct HighlightClipSlotMeta {
    enum class Tag : std::uint8_t {
        kickoff = 0,
        goal = 1,
        halftime = 2,
        full_time = 3
    };

    Tag tag = Tag::kickoff;
    std::uint32_t frame_index = 0u;
    std::uint8_t home_goals = 0u;
    std::uint8_t away_goals = 0u;
    std::uint16_t clock_remaining = 0u;
    std::uint64_t sequence = 0u;
    std::uint64_t timestamp_utc = 0u;
};

struct ClassicHostAudioSettings {
    int bgm_volume_percent = 100;
    int sfx_volume_percent = 100;
    bool muted = false;
    bool auto_replay_on_goal = false;

    void clamp() noexcept {
        bgm_volume_percent = std::clamp(bgm_volume_percent, 0, 100);
        sfx_volume_percent = std::clamp(sfx_volume_percent, 0, 100);
    }

    void apply_to_audio_mixer(ClassicAudioMixer& mixer) const {
        const int bgm = std::clamp(bgm_volume_percent, 0, 100);
        const int sfx = std::clamp(sfx_volume_percent, 0, 100);
        mixer.set_bgm_volume(static_cast<float>(bgm) / 100.0f);
        mixer.set_sfx_volume(static_cast<float>(sfx) / 100.0f);
        mixer.set_muted(muted);
    }

    void sync_from_audio_mixer(const ClassicAudioMixer& mixer) noexcept {
        bgm_volume_percent = std::clamp(static_cast<int>(mixer.bgm_volume() * 100.0f + 0.5f), 0, 100);
        sfx_volume_percent = std::clamp(static_cast<int>(mixer.sfx_volume() * 100.0f + 0.5f), 0, 100);
        muted = mixer.is_muted();
    }

    std::string serialize_json() const {
        ClassicHostAudioSettings clean = *this;
        clean.clamp();
        std::ostringstream os;
        os << "{\n"
           << "  \"version\": 1,\n"
           << "  \"bgm_volume_percent\": " << clean.bgm_volume_percent << ",\n"
           << "  \"sfx_volume_percent\": " << clean.sfx_volume_percent << ",\n"
           << "  \"muted\": " << (clean.muted ? "true" : "false") << ",\n"
           << "  \"auto_replay_on_goal\": " << (clean.auto_replay_on_goal ? "true" : "false") << "\n"
           << "}\n";
        return os.str();
    }

    static bool parse_json(std::string_view json, ClassicHostAudioSettings& out) {
        const auto find_colon = [&](std::string_view key, std::size_t& pos_after_colon) -> bool {
            const auto kpos = json.find(std::string("\"") + std::string(key) + "\"");
            if (kpos == std::string_view::npos) {
                return false;
            }
            const auto colon = json.find(':', kpos);
            if (colon == std::string_view::npos) {
                return false;
            }
            std::size_t p = colon + 1u;
            while (p < json.size() && (json[p] == ' ' || json[p] == '\t' || json[p] == '\r' || json[p] == '\n')) {
                ++p;
            }
            pos_after_colon = p;
            return pos_after_colon < json.size();
        };
        const auto extract_pct = [&](std::string_view key, int& val) -> bool {
            std::size_t p = 0u;
            if (!find_colon(key, p) || json[p] < '0' || json[p] > '9') {
                return false;
            }
            int parsed = 0;
            while (p < json.size() && json[p] >= '0' && json[p] <= '9') {
                parsed = parsed * 10 + (json[p++] - '0');
                if (parsed > 100) {
                    return false;
                }
            }
            val = parsed;
            return true;
        };
        const auto extract_bool = [&](std::string_view key, bool& val) -> bool {
            std::size_t p = 0u;
            if (!find_colon(key, p)) {
                return false;
            }
            if (json.substr(p).rfind("true", 0u) == 0u) {
                val = true;
                return true;
            }
            if (json.substr(p).rfind("false", 0u) == 0u) {
                val = false;
                return true;
            }
            return false;
        };

        ClassicHostAudioSettings cand{};
        if (!extract_pct("bgm_volume_percent", cand.bgm_volume_percent) ||
            !extract_pct("sfx_volume_percent", cand.sfx_volume_percent) ||
            !extract_bool("muted", cand.muted) ||
            !extract_bool("auto_replay_on_goal", cand.auto_replay_on_goal)) {
            return false;
        }
        cand.clamp();
        out = cand;
        return true;
    }
};

class ClassicHostOfflineExtras;

inline std::string format_classic_original_password_symbols(const ClassicOriginalPasswordSymbols& symbols) {
    static constexpr std::string_view kAlphabet =
        "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+/";
    std::string out;
    out.reserve(20u);
    for (std::size_t i = 0u; i < symbols.size(); ++i) {
        if (i != 0u && (i % 6u) == 0u) {
            out.push_back(' ');
        }
        const std::uint8_t idx = symbols[i];
        out.push_back(idx < 64u ? kAlphabet[idx] : '?');
    }
    return out;
}

enum class ClassicPasswordValidityKind : std::uint8_t {
    neutral = 0,
    valid = 1,
    invalid = 2
};

struct ClassicPasswordSlotCell {
    std::uint8_t index = 0u;
    std::uint8_t symbol_id = 0u;
    bool occupied = false;
    bool active = false;
    std::wstring glyph{};
    std::wstring code_text{};
};

struct ClassicPasswordOverlayView {
    bool right_to_left = false;
    bool has_provider = false;
    std::wstring title{};
    std::wstring current_header{};
    std::wstring current_password_line{};
    std::wstring missing_provider_hint{};
    std::wstring entry_header{};
    std::wstring counter_badge{};
    std::array<ClassicPasswordSlotCell, 18> slots{};
    std::size_t filled_count = 0u;
    std::size_t active_slot = 0u;
    ClassicPasswordValidityKind validity = ClassicPasswordValidityKind::neutral;
    std::wstring status_badge{};
    std::wstring status_detail{};
    std::wstring gamepad_hint{};
    std::wstring keyboard_hint{};
};

inline bool classic_parse_password_input_partial(
    std::string_view raw,
    std::vector<std::uint8_t>& out_symbols) {
    out_symbols.clear();
    static constexpr std::string_view kAlphabet =
        "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+/";
    while (!raw.empty() && std::isspace(static_cast<unsigned char>(raw.front()))) {
        raw.remove_prefix(1);
    }
    while (!raw.empty() && std::isspace(static_cast<unsigned char>(raw.back()))) {
        raw.remove_suffix(1);
    }
    if (raw.empty()) {
        return true;
    }

    // Check space/comma/semicolon-separated decimal token mode ("00..63") if separators appear.
    const bool has_sep = raw.find_first_of(" \t\r\n,;") != std::string_view::npos;
    if (has_sep) {
        std::vector<std::string_view> tokens;
        std::size_t pos = 0u;
        while (pos < raw.size()) {
            while (pos < raw.size() && (std::isspace(static_cast<unsigned char>(raw[pos])) ||
                                        raw[pos] == ',' || raw[pos] == ';')) {
                ++pos;
            }
            if (pos >= raw.size()) {
                break;
            }
            const std::size_t start = pos;
            while (pos < raw.size() && !std::isspace(static_cast<unsigned char>(raw[pos])) &&
                   raw[pos] != ',' && raw[pos] != ';') {
                ++pos;
            }
            tokens.push_back(raw.substr(start, pos - start));
        }
        const bool looks_decimal_tokens = tokens.size() > 3u && std::all_of(tokens.begin(), tokens.end(), [](std::string_view tok) {
            return !tok.empty() && tok.size() <= 2u &&
                   std::all_of(tok.begin(), tok.end(), [](char c) { return c >= '0' && c <= '9'; });
        });
        if (looks_decimal_tokens) {
            if (tokens.size() > 18u) {
                return false;
            }
            out_symbols.reserve(tokens.size());
            for (const auto tok : tokens) {
                unsigned val = 0u;
                for (char c : tok) {
                    val = val * 10u + static_cast<unsigned>(c - '0');
                }
                if (val >= 64u) {
                    return false;
                }
                out_symbols.push_back(static_cast<std::uint8_t>(val));
            }
            return true;
        }
    }

    out_symbols.reserve(18u);
    for (char c : raw) {
        if (std::isspace(static_cast<unsigned char>(c)) || c == '-') {
            continue;
        }
        const auto pos = kAlphabet.find(c);
        if (pos == std::string_view::npos || out_symbols.size() >= 18u) {
            return false;
        }
        out_symbols.push_back(static_cast<std::uint8_t>(pos));
    }
    return true;
}

inline std::string classic_format_password_ascii(const ClassicOriginalPasswordSymbols& symbols) {
    static constexpr std::string_view kAlphabet =
        "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+/";
    std::string out;
    out.reserve(18u);
    for (const std::uint8_t s : symbols) {
        out.push_back(kAlphabet[static_cast<std::size_t>(s & 63u)]);
    }
    return out;
}

inline void classic_backspace_password_symbols(
    ClassicOriginalPasswordSymbols& symbols,
    std::uint8_t& caret) noexcept {
    std::size_t slot = static_cast<std::size_t>(caret % 18u);
    if (symbols[slot] == 0u) {
        slot = (slot + 17u) % 18u;
        caret = static_cast<std::uint8_t>(slot);
    }
    symbols[slot] = 0u;
}

inline void classic_step_password_text_slot(
    std::wstring& in_out_text,
    std::size_t& in_out_caret,
    int delta_slot,
    int delta_glyph) {
    const int next_slot = ((static_cast<int>(in_out_caret % 18u) + delta_slot) % 18 + 18) % 18;
    in_out_caret = static_cast<std::size_t>(next_slot);
    if (delta_glyph == 0) {
        return;
    }
    std::string ascii;
    ascii.reserve(in_out_text.size());
    for (wchar_t ch : in_out_text) {
        if (ch >= 0x20 && ch <= 0x7e) {
            ascii.push_back(static_cast<char>(ch));
        }
    }
    std::vector<std::uint8_t> parsed;
    if (!classic_parse_password_input_partial(ascii, parsed)) {
        parsed.clear();
    }
    ClassicOriginalPasswordSymbols syms{};
    for (std::size_t i = 0u; i < parsed.size() && i < 18u; ++i) {
        syms[i] = parsed[i];
    }
    const int cur = static_cast<int>(syms[in_out_caret] & 63u);
    const int nxt = ((cur + delta_glyph) % 64 + 64) % 64;
    syms[in_out_caret] = static_cast<std::uint8_t>(nxt);
    const auto formatted = format_classic_original_password_symbols(syms);
    in_out_text.assign(formatted.begin(), formatted.end());
}

inline void classic_step_password_symbols_gamepad(
    ClassicOriginalPasswordSymbols& symbols,
    std::uint8_t& caret,
    int delta_slot,
    int delta_glyph) noexcept {
    const int next_slot = ((static_cast<int>(caret % 18u) + delta_slot) % 18 + 18) % 18;
    caret = static_cast<std::uint8_t>(next_slot);
    if (delta_glyph != 0) {
        const int cur = static_cast<int>(symbols[caret] & 63u);
        const int nxt = ((cur + delta_glyph) % 64 + 64) % 64;
        symbols[caret] = static_cast<std::uint8_t>(nxt);
    }
}

inline ClassicPasswordOverlayView classic_build_password_overlay_view(
    const ClassicOriginalPasswordContent* pwd_content,
    std::optional<std::string_view> current_password_ascii,
    const ClassicOriginalPasswordSymbols* direct_symbols,
    bool direct_touched,
    std::string_view raw_input_ascii,
    std::size_t active_caret,
    bool explicit_apply_error,
    std::optional<std::uint8_t> resumed_stage0,
    ClassicLanguage lang);

class ClassicDuelActionOverlay {
public:
    struct DuelActorView {
        bool visible = false;
        bool is_attacker = false;
        bool is_home = true;
        bool mirror_horizontal = false;
        std::uint8_t slot_id = 0u;
        std::uint8_t player_type = 0u;
        std::uint8_t level = 0u;
        std::uint16_t stamina = 0u;
        std::uint16_t max_stamina_ref = 999u;
        std::uint16_t power = 0u;
        std::wstring name{};
        std::wstring lv_label{};
        std::wstring guts_label{};
        ClassicStoryPortraitSlotView portrait{};
    };

    struct Snapshot {
        bool active = false;
        bool right_to_left = false;
        bool is_keeper_duel = false;
        bool is_special_move = false;
        bool goal_celebration = false;
        std::wstring action_badge{};
        std::wstring special_move_badge{};
        std::wstring goal_header{};
        std::wstring power_clash_label{};
        std::uint8_t left_power_pct = 50u;
        DuelActorView display_left{};
        DuelActorView display_right{};
    };

    bool preview_enabled() const noexcept { return preview_enabled_; }
    void set_preview_enabled(bool enabled) noexcept { preview_enabled_ = enabled; }
    void toggle_preview() noexcept { preview_enabled_ = !preview_enabled_; }

    static bool is_keeper_duel_phase(FieldSessionPhase phase) noexcept;
    static bool is_duel_or_action_phase(const PhaseSessionState& session) noexcept;

    Snapshot build_snapshot(const MatchRuntimeState& state,
                            ClassicLanguage lang,
                            const ClassicNameBankOverride* custom_names = nullptr) const;

private:
    bool preview_enabled_ = false;
};

struct ClassicPassTargetHighlight {
    bool active = false;
    bool right_to_left = false;
    std::uint8_t slot_id = 0u;
    std::uint8_t player_type = 0u;
    std::uint16_t world_x_8_8 = 0u;
    std::uint16_t world_y_8_8 = 0u;
    std::wstring receiver_badge{};
};

inline constexpr std::uint16_t kClassicLowGutsThreshold = 100u;

struct ClassicStaminaDisplayInfo {
    std::uint16_t stamina = 0u;
    bool low_guts = false;
    std::wstring warning_badge{};
};

enum ClassicGamepadNavBits : std::uint16_t {
    gp_up       = 1u << 0,
    gp_down     = 1u << 1,
    gp_left     = 1u << 2,
    gp_right    = 1u << 3,
    gp_confirm  = 1u << 4,
    gp_cancel   = 1u << 5,
    gp_pause    = 1u << 6,
    gp_tab_prev = 1u << 7,
    gp_tab_next = 1u << 8,
    gp_extra    = 1u << 9,
    gp_select   = 1u << 10
};

class ClassicGamepadNavTracker {
public:
    void reset() noexcept {
        prev_mask_ = 0u;
        repeat_dir_mask_ = 0u;
        next_repeat_ms_ = 0u;
    }

    std::uint16_t update(std::uint16_t current_mask, std::uint64_t now_ms) noexcept {
        constexpr std::uint16_t kDirMask = gp_up | gp_down | gp_left | gp_right;
        std::uint16_t pressed = static_cast<std::uint16_t>(current_mask & ~prev_mask_);
        const std::uint16_t held_dirs = static_cast<std::uint16_t>(current_mask & kDirMask);
        if (held_dirs == 0u) {
            repeat_dir_mask_ = 0u;
            next_repeat_ms_ = 0u;
        } else if (held_dirs != repeat_dir_mask_) {
            repeat_dir_mask_ = held_dirs;
            next_repeat_ms_ = now_ms + 320u;
        } else if (now_ms >= next_repeat_ms_) {
            pressed = static_cast<std::uint16_t>(pressed | held_dirs);
            next_repeat_ms_ = now_ms + 95u;
        }
        prev_mask_ = current_mask;
        return pressed;
    }

private:
    std::uint16_t prev_mask_ = 0u;
    std::uint16_t repeat_dir_mask_ = 0u;
    std::uint64_t next_repeat_ms_ = 0u;
};

struct ClassicPeriodBannerView {
    bool active = false;
    bool right_to_left = false;
    bool is_shootout = false;
    bool is_extra_time = false;
    bool is_full_time = false;
    std::wstring period_title{};
    std::wstring score_line{};
    std::wstring detail_line{};
    std::wstring continue_hint{};
};

struct ClassicClockHudView {
    bool urgent = false;
    bool added_or_ot = false;
    bool shootout = false;
    bool tie_breaker_active = false;
    std::uint16_t remaining = 0u;
    std::wstring badge_label{};
    std::wstring period_phase_label{};
    std::wstring tie_breaker_label{};
};

inline std::uint8_t classic_campaign_cup_index(std::uint8_t stage_zero_based) noexcept {
    if (stage_zero_based <= 5u) return 0u;
    if (stage_zero_based <= 12u) return 1u;
    if (stage_zero_based <= 18u) return 2u;
    if (stage_zero_based <= 25u) return 3u;
    return 4u;
}

struct ClassicCampaignCupStep {
    std::uint8_t cup_index = 0u;
    bool completed = false;
    bool active = false;
    std::wstring label{};
};

struct ClassicCampaignCupStepperView {
    bool right_to_left = false;
    std::uint8_t active_cup_index = 0u;
    std::uint8_t stage_zero_based = 0u;
    bool campaign_completed = false;
    std::array<ClassicCampaignCupStep, 5> steps{};
};

struct ClassicAudioStatusPill {
    bool active = false;
    bool muted = false;
    std::wstring label{};
    std::wstring settings_mix_summary{};
};

struct ClassicPlayerCompareSide {
    std::uint8_t slot_id = 0u;
    std::uint8_t player_type = 0u;
    std::uint8_t level = 0u;
    std::uint16_t stamina = 0u;
    bool is_reserve = false;
    bool is_home = true;
    std::wstring role_tag{};
    std::wstring name{};
    std::wstring lv_label{};
};

struct ClassicPlayerCompareRow {
    std::wstring label{};
    std::uint16_t candidate_val = 0u;
    std::uint16_t baseline_val = 0u;
    std::int32_t delta = 0;
    std::int8_t delta_sign = 0; // +1 positive (emerald), -1 negative (amber/crimson), 0 neutral
    std::wstring left_val_text{};
    std::wstring right_val_text{};
    std::wstring delta_text{};
};

struct ClassicPlayerCompareView {
    bool active = false;
    bool right_to_left = false;
    std::wstring title{};
    ClassicPlayerCompareSide display_left{};
    ClassicPlayerCompareSide display_right{};
    std::array<ClassicPlayerCompareRow, 5> rows{};
};

struct ClassicHotkeyLegendPill {
    std::wstring key_text{};
    std::wstring action_text{};
    std::wstring full_text{};
    bool highlight_muted = false;
};

struct ClassicHotkeyFooterView {
    bool right_to_left = false;
    bool audio_muted = false;
    std::array<ClassicHotkeyLegendPill, 6> pills{};
    std::wstring joined_line{};
};

class ClassicGoalAtmosphereFx {
public:
    static constexpr unsigned kDefaultFlashTicks = 28u;

    void trigger(unsigned ticks = kDefaultFlashTicks) noexcept {
        ticks_remaining_ = ticks > 0u ? ticks : 1u;
        total_ticks_ = ticks_remaining_;
    }

    void set_preview(bool enabled) noexcept {
        preview_ = enabled;
        if (preview_ && ticks_remaining_ == 0u) {
            trigger(kDefaultFlashTicks);
        } else if (!preview_) {
            ticks_remaining_ = 0u;
        }
    }

    void clear() noexcept {
        preview_ = false;
        ticks_remaining_ = 0u;
    }

    void observe(FieldSessionPhase prev_phase,
                 FieldSessionPhase curr_phase,
                 std::uint8_t prev_home,
                 std::uint8_t prev_away,
                 std::uint8_t curr_home,
                 std::uint8_t curr_away) noexcept {
        const bool entered_goal =
            (curr_phase == FieldSessionPhase::goal_celebration_pending &&
             prev_phase != FieldSessionPhase::goal_celebration_pending) ||
            (curr_home > prev_home) || (curr_away > prev_away);
        if (entered_goal) {
            trigger();
        }
    }

    void tick() noexcept {
        if (!preview_ && ticks_remaining_ > 0u) {
            --ticks_remaining_;
        }
    }

    bool active() const noexcept { return preview_ || ticks_remaining_ > 0u; }
    bool preview_enabled() const noexcept { return preview_; }
    unsigned ticks_remaining() const noexcept { return ticks_remaining_; }
    std::uint8_t border_pulse_phase() const noexcept {
        return static_cast<std::uint8_t>((ticks_remaining_ >> 2u) & 1u);
    }

private:
    bool preview_ = false;
    unsigned ticks_remaining_ = 0u;
    unsigned total_ticks_ = kDefaultFlashTicks;
};

class ClassicCampaignLoopController {
public:
    enum class Phase : std::uint8_t {
        none = 0,
        pre_match_intro = 1,
        in_match = 2,
        post_match_summary = 3
    };

    struct ProgressRecord {
        std::uint32_t version = 1u;
        ClassicCampaignState campaign{};
        std::uint8_t highest_unlocked_stage = 0u;
        std::uint16_t total_wins = 0u;
        std::uint8_t home_formation = 0u;
        agy::DifficultyProfileId difficulty_id = agy::DifficultyProfileId::original;
        std::string last_password{};

        std::string serialize_json() const;
        static bool parse_json(std::string_view json, ProgressRecord& out);
    };

    struct IntroView {
        bool active = false;
        bool right_to_left = false;
        std::uint8_t stage_zero_based = 0u;
        std::uint8_t rival_team_id = 3u;
        std::wstring header{};
        std::wstring stage_cup_line{};
        std::wstring rival_line{};
        std::wstring difficulty_line{};
        std::wstring difficulty_effect_hint{};
        std::wstring record_line{};
        std::wstring password_line{};
        std::wstring controls_hint{};
        ClassicStoryPortraitSlotView hero_portrait{};
        ClassicStoryPortraitSlotView rival_portrait{};
    };

    struct PostMatchView {
        std::string continue_password_ascii{};
        std::wstring continue_password_line{};
        std::wstring advance_hint_line{};
        bool can_advance = false;
    };

    Phase phase() const noexcept { return phase_; }
    bool intro_active() const noexcept { return phase_ == Phase::pre_match_intro; }
    bool post_match_active() const noexcept { return phase_ == Phase::post_match_summary; }
    const ProgressRecord& progress() const noexcept { return progress_; }
    ProgressRecord& mutable_progress() noexcept { return progress_; }

    void open_pre_match_intro(std::uint8_t stage0,
                              agy::DifficultyProfileId diff_id,
                              const std::optional<std::filesystem::path>& save_dir);
    void dismiss_intro_start_match() noexcept;
    void close_intro() noexcept;

    bool save_to_dir(const std::filesystem::path& dir) const;
    bool load_from_dir(const std::filesystem::path& dir);

    void observe_match_state(const MatchRuntimeState& state,
                             const ClassicMatchFlowState& flow,
                             const MatchContent& content,
                             const std::optional<ClassicOriginalPasswordContent>& password_content,
                             agy::DifficultyProfileId diff_id,
                             const std::optional<std::filesystem::path>& save_dir);

    bool advance_from_post_match(MatchRuntimeState& in_out_state,
                                 const MatchContent& content,
                                 const std::optional<ClassicOriginalPasswordContent>& password_content,
                                 agy::DifficultyProfileId diff_id,
                                 const std::optional<std::filesystem::path>& save_dir,
                                 std::optional<ClassicResultRoute> fallback_route = std::nullopt);

    IntroView build_intro_view(ClassicLanguage lang, agy::DifficultyProfileId diff_id) const;
    PostMatchView build_post_match_view(const MatchRuntimeState& state,
                                        const ClassicMatchFlowState& flow,
                                        ClassicLanguage lang) const;

    const std::string& cached_continue_password() const noexcept { return cached_continue_password_; }
    void clear_cached_continue_password() noexcept { cached_continue_password_.clear(); }

private:
    Phase phase_ = Phase::none;
    ProgressRecord progress_{};
    bool post_match_recorded_ = false;
    std::optional<FieldSessionPhase> last_observed_phase_{};
    std::string cached_continue_password_{};
    std::uint8_t last_mode446_ = 0u;
    std::uint8_t last_misugi44d_ = 0u;
};

class ClassicReplayTheaterOverlay {
public:
    bool active() const noexcept { return active_; }
    void set_active(bool value) noexcept { active_ = value; }

    bool is_playing() const noexcept { return controller_.is_playing(); }
    std::uint32_t current_frame() const noexcept { return controller_.current_frame(); }
    std::uint32_t total_frames() const noexcept { return static_cast<std::uint32_t>(clip_frames_.size()); }
    agy::ReplayPlaybackSpeed speed() const noexcept { return controller_.speed(); }
    const std::vector<agy::ReplayBookmark>& bookmarks() const noexcept { return controller_.sorted_bookmarks(); }
    const std::wstring& status_message() const noexcept { return status_message_; }

    const MatchRuntimeState* displayed_state() const noexcept {
        if (!active_ || clip_frames_.empty()) {
            return nullptr;
        }
        const std::size_t idx = std::min<std::size_t>(controller_.current_frame(), clip_frames_.size() - 1u);
        return &clip_frames_[idx];
    }

    void open_from_frames(std::deque<MatchRuntimeState> frames,
                         const MatchRuntimeState& live_state,
                         ClassicLanguage lang,
                         std::vector<std::uint64_t> frame_timestamps = {}) {
        clip_frames_.clear();
        clip_slots_.clear();
        if (frames.empty()) {
            clip_frames_.push_back(live_state);
        } else {
            clip_frames_.assign(frames.begin(), frames.end());
        }
        live_restore_ = std::make_unique<MatchRuntimeState>(live_state);
        status_message_.clear();

        const std::uint64_t now_utc = !frame_timestamps.empty() && frame_timestamps.back() != 0u
            ? frame_timestamps.back()
            : static_cast<std::uint64_t>(std::time(nullptr));
        const auto frame_ts = [&](std::size_t idx) -> std::uint64_t {
            if (idx < frame_timestamps.size() && frame_timestamps[idx] != 0u) {
                return frame_timestamps[idx];
            }
            return now_utc;
        };

        agy::ReplayEntry entry{};
        entry.recording_id = "live-session-clip";
        entry.title = "Match Highlights";
        entry.recorded_timestamp_utc = frame_ts(clip_frames_.size() - 1u);
        const auto& last = clip_frames_.back();
        if (last.session.experience && last.session.experience->opponent_stage < 34u) {
            entry.away_team_id = static_cast<std::uint16_t>(last.session.experience->opponent_stage + 3u);
        } else {
            entry.away_team_id = 3u;
        }
        if (last.session.score) {
            entry.home_score = last.session.score->left_goals;
            entry.away_score = last.session.score->right_goals;
        }
        entry.total_input_frames = static_cast<std::uint32_t>(clip_frames_.size());
        entry.rules_revision = agy::ReplayRulesRevision::revision_2_current();
        entry.provenance = (last.mode == MatchTimingMode::provisional_demo)
            ? agy::ReplayProvenance::provisional_demo
            : agy::ReplayProvenance::original_backed;
        entry.final_state_sha256 = std::string(64u, '0');

        const auto record_slot = [&](std::size_t idx,
                                     agy::ReplayBookmarkKind bm_kind,
                                     HighlightClipSlotMeta::Tag tag,
                                     const char* label) {
            const auto& st = clip_frames_[idx];
            entry.bookmarks.push_back({static_cast<std::uint32_t>(idx), bm_kind, label});
            HighlightClipSlotMeta meta{};
            meta.tag = tag;
            meta.frame_index = static_cast<std::uint32_t>(idx);
            meta.home_goals = st.session.score ? st.session.score->left_goals : 0u;
            meta.away_goals = st.session.score ? st.session.score->right_goals : 0u;
            meta.clock_remaining = st.session.current.clock.remaining;
            meta.sequence = st.last_sequence;
            meta.timestamp_utc = frame_ts(idx);
            clip_slots_.push_back(meta);
        };

        // Auto-tag kickoff, goals, halftime, and full-time bookmarks observed in the captured buffer.
        record_slot(0u, agy::ReplayBookmarkKind::kickoff, HighlightClipSlotMeta::Tag::kickoff, "Start");
        for (std::size_t idx = 1u; idx < clip_frames_.size(); ++idx) {
            const auto& prev = clip_frames_[idx - 1u];
            const auto& cur = clip_frames_[idx];
            const std::uint8_t ph = prev.session.score ? prev.session.score->left_goals : 0u;
            const std::uint8_t pa = prev.session.score ? prev.session.score->right_goals : 0u;
            const std::uint8_t ch = cur.session.score ? cur.session.score->left_goals : 0u;
            const std::uint8_t ca = cur.session.score ? cur.session.score->right_goals : 0u;
            if (ch > ph || ca > pa) {
                record_slot(idx, agy::ReplayBookmarkKind::goal, HighlightClipSlotMeta::Tag::goal, "Goal");
            } else if (prev.session.phase != FieldSessionPhase::observed_period_display &&
                       cur.session.phase == FieldSessionPhase::observed_period_display) {
                record_slot(idx, agy::ReplayBookmarkKind::halftime, HighlightClipSlotMeta::Tag::halftime, "Halftime");
            } else if (prev.session.phase != FieldSessionPhase::match_result_pending &&
                       cur.session.phase == FieldSessionPhase::match_result_pending) {
                record_slot(idx, agy::ReplayBookmarkKind::full_time, HighlightClipSlotMeta::Tag::full_time, "Full-Time");
            }
        }
        (void)controller_.load(entry);
        active_ = true;
        (void)lang;
    }

    std::unique_ptr<MatchRuntimeState> close() {
        active_ = false;
        controller_.unload();
        clip_frames_.clear();
        clip_slots_.clear();
        status_message_.clear();
        return std::move(live_restore_);
    }

    void toggle_play() noexcept {
        if (!active_) {
            return;
        }
        if (controller_.is_playing()) {
            controller_.pause();
        } else {
            if (controller_.current_frame() >= controller_.last_frame()) {
                (void)controller_.seek_frame(0u);
            }
            (void)controller_.play();
        }
    }

    void step_frame(int delta) noexcept {
        if (!active_ || clip_frames_.empty()) {
            return;
        }
        controller_.pause();
        if (delta > 0) {
            (void)controller_.step_forward(static_cast<std::uint32_t>(delta));
        } else if (delta < 0) {
            (void)controller_.step_backward(static_cast<std::uint32_t>(-delta));
        }
    }

    bool seek_frame(std::uint32_t frame) noexcept {
        if (!active_ || clip_frames_.empty()) {
            return false;
        }
        controller_.pause();
        const std::uint32_t max_idx = static_cast<std::uint32_t>(clip_frames_.size() - 1u);
        return controller_.seek_frame(std::min(frame, max_idx)) == agy::ReplayTheaterError::ok;
    }

    void jump_bookmark_or_page(int dir) noexcept {
        if (!active_ || clip_frames_.empty()) {
            return;
        }
        controller_.pause();
        const bool moved = (dir < 0) ? controller_.seek_previous_bookmark() : controller_.seek_next_bookmark();
        if (!moved) {
            if (dir < 0) {
                (void)controller_.step_backward(10u);
            } else {
                (void)controller_.step_forward(10u);
            }
        }
    }

    void cycle_speed() noexcept {
        const auto next = (static_cast<unsigned>(controller_.speed()) + 1u) % 5u;
        controller_.set_speed(static_cast<agy::ReplayPlaybackSpeed>(next));
    }

    void advance_tick() noexcept {
        if (!active_ || !controller_.is_playing()) {
            return;
        }
        const auto prev = controller_.current_frame();
        const auto last = controller_.last_frame();
        (void)controller_.advance_tick();
        if (prev >= last && controller_.current_frame() >= last) {
            controller_.pause();
        }
    }

    const std::vector<HighlightClipSlotMeta>& clip_slots() const noexcept { return clip_slots_; }

    std::size_t current_clip_slot_index() const noexcept {
        if (clip_slots_.empty()) {
            return 0u;
        }
        const std::uint32_t cur = controller_.current_frame();
        std::size_t best = 0u;
        for (std::size_t i = 0u; i < clip_slots_.size(); ++i) {
            if (clip_slots_[i].frame_index <= cur) {
                best = i;
            }
        }
        return best;
    }

    const HighlightClipSlotMeta* active_clip_slot() const noexcept {
        if (clip_slots_.empty()) {
            return nullptr;
        }
        return &clip_slots_[current_clip_slot_index()];
    }

    void seek_latest_goal_and_play() noexcept {
        if (!active_ || clip_frames_.empty()) {
            return;
        }
        std::uint32_t target = 0u;
        for (const auto& slot : clip_slots_) {
            if (slot.tag == HighlightClipSlotMeta::Tag::goal) {
                target = slot.frame_index > 4u ? (slot.frame_index - 4u) : 0u;
            }
        }
        (void)controller_.seek_frame(target);
        (void)controller_.play();
    }

    bool export_clip(const ClassicHostOfflineExtras& extras,
                     const MatchContentIdentity& identity,
                     ClassicLanguage lang);

    static std::wstring clip_tag_label(HighlightClipSlotMeta::Tag tag, ClassicLanguage lang);

    struct TimelineTick {
        std::uint32_t frame_index = 0u;
        agy::ReplayBookmarkKind kind = agy::ReplayBookmarkKind::kickoff;
        double ratio = 0.0;
    };

    struct TimelineView {
        bool active = false;
        bool playing = false;
        bool right_to_left = false;
        std::uint32_t current_frame = 0u;
        std::uint32_t total_frames = 0u;
        std::uint8_t progress_pct = 0u;
        std::wstring play_pause_badge;
        std::wstring speed_badge;
        std::wstring range_start_label;
        std::wstring range_end_label;
        std::wstring frame_counter_label;
        std::vector<TimelineTick> bookmark_ticks;
    };

    std::wstring title_text(ClassicLanguage lang) const;
    std::wstring speed_label(ClassicLanguage lang) const;
    TimelineView build_timeline_view(ClassicLanguage lang) const;
    std::wstring status_line_text(ClassicLanguage lang) const;
    std::wstring clip_meta_line_text(ClassicLanguage lang, bool auto_replay_on_goal = false) const;
    std::wstring scrubber_line_text(ClassicLanguage lang, std::size_t bar_slots = 28u) const;
    std::wstring frame_detail_text(ClassicLanguage lang) const;
    std::wstring controls_hint_text(ClassicLanguage lang) const;
    std::size_t goal_bookmark_count() const noexcept;
    bool jump_goal_bookmark(int dir, ClassicLanguage lang) noexcept;
    std::wstring localized_rate_label(ClassicLanguage lang) const;

private:
    agy::ReplayPlaybackController controller_{};
    std::vector<MatchRuntimeState> clip_frames_{};
    std::vector<HighlightClipSlotMeta> clip_slots_{};
    std::unique_ptr<MatchRuntimeState> live_restore_{};
    bool active_ = false;
    std::wstring status_message_{};
};

struct ClassicHostCustomKeybinds {
    static constexpr std::size_t kRebindableCount = 6u;

    std::uint16_t confirm_vk = 'Z';
    std::uint16_t cancel_vk = 'X';
    std::uint16_t pause_vk = 0x20u;     // VK_SPACE
    std::uint16_t speed_tab_vk = 0x09u; // VK_TAB
    std::uint16_t tactics_vk = 'T';
    std::uint16_t password_vk = 'P';

    std::uint16_t slot_code(std::size_t idx) const noexcept {
        switch (idx) {
        case 0: return confirm_vk;
        case 1: return cancel_vk;
        case 2: return pause_vk;
        case 3: return speed_tab_vk;
        case 4: return tactics_vk;
        case 5: return password_vk;
        default: return 0u;
        }
    }

    void set_slot_code(std::size_t idx, std::uint16_t code) noexcept {
        switch (idx) {
        case 0: confirm_vk = code; break;
        case 1: cancel_vk = code; break;
        case 2: pause_vk = code; break;
        case 3: speed_tab_vk = code; break;
        case 4: tactics_vk = code; break;
        case 5: password_vk = code; break;
        default: break;
        }
    }

    static bool is_reserved_code(std::uint16_t code) noexcept {
        if (code == 0u || code == 0xFFu) {
            return true;
        }
        // Reserve Escape, Arrows, Backspace, Delete, Enter (secondary Confirm), and F1..F12.
        if (code == 0x1Bu || (code >= 0x25u && code <= 0x28u) ||
            code == 0x08u || code == 0x2Eu || code == 0x0Du ||
            (code >= 0x70u && code <= 0x7Bu)) {
            return true;
        }
        return (code == 0x20u || code == 0x09u ||
                (code >= 'A' && code <= 'Z') || (code >= '0' && code <= '9'));
    }

    static bool is_supported_bind_code(std::uint16_t code) noexcept {
        if (code == 0u || code == 0xFFu) {
            return false;
        }
        if (code == 0x1Bu || (code >= 0x25u && code <= 0x28u) ||
            code == 0x08u || code == 0x2Eu || code == 0x0Du ||
            (code >= 0x70u && code <= 0x7Bu)) {
            return false;
        }
        return (code == 0x20u || code == 0x09u || code == 0xA1u ||
                (code >= 'A' && code <= 'Z') || (code >= '0' && code <= '9'));
    }

    void apply_to_input_map(ClassicInputMap& map) const {
        ClassicInputMap next = rebind_classic_input(default_classic_keyboard_map(), ClassicPadButton::a, 0xFFu);
        next = rebind_classic_input(next, ClassicPadButton::b, 0xFEu);
        next = rebind_classic_input(next, ClassicPadButton::select, 0xFDu);
        next = rebind_classic_input(next, ClassicPadButton::b, cancel_vk);
        next = rebind_classic_input(next, ClassicPadButton::a, confirm_vk);
        next = rebind_classic_input(next, ClassicPadButton::select, speed_tab_vk);
        next.neutralize_opposite_directions = map.neutralize_opposite_directions;
        validate_classic_input_map(next);
        map = std::move(next);
    }

    std::string serialize_json() const {
        std::ostringstream os;
        os << "{\n"
           << "  \"version\": 1,\n"
           << "  \"confirm\": " << confirm_vk << ",\n"
           << "  \"cancel\": " << cancel_vk << ",\n"
           << "  \"pause\": " << pause_vk << ",\n"
           << "  \"speed_tab\": " << speed_tab_vk << ",\n"
           << "  \"tactics\": " << tactics_vk << ",\n"
           << "  \"password\": " << password_vk << "\n"
           << "}\n";
        return os.str();
    }

    enum class KeybindParseStatus : std::uint8_t {
        ok = 0u,
        malformed_or_unsupported = 1u,
        duplicate_slot = 2u
    };

    static bool parse_u16_field(std::string_view json, const char* quoted_key, std::uint16_t& val) noexcept {
        const auto kpos = json.find(quoted_key);
        if (kpos == std::string_view::npos) {
            return false;
        }
        const auto colon = json.find(':', kpos);
        if (colon == std::string_view::npos) {
            return false;
        }
        std::size_t p = colon + 1u;
        while (p < json.size() && (json[p] == ' ' || json[p] == '\t')) {
            ++p;
        }
        if (p >= json.size() || json[p] < '0' || json[p] > '9') {
            return false;
        }
        unsigned parsed = 0u;
        while (p < json.size() && json[p] >= '0' && json[p] <= '9') {
            parsed = parsed * 10u + static_cast<unsigned>(json[p++] - '0');
            if (parsed > 65535u) {
                return false;
            }
        }
        if (!is_supported_bind_code(static_cast<std::uint16_t>(parsed))) {
            return false;
        }
        val = static_cast<std::uint16_t>(parsed);
        return true;
    }

    static KeybindParseStatus parse_json_detailed(std::string_view json, ClassicHostCustomKeybinds& out) noexcept {
        ClassicHostCustomKeybinds cand{};
        if (!parse_u16_field(json, "\"confirm\"", cand.confirm_vk) ||
            !parse_u16_field(json, "\"cancel\"", cand.cancel_vk) ||
            !parse_u16_field(json, "\"pause\"", cand.pause_vk) ||
            !parse_u16_field(json, "\"speed_tab\"", cand.speed_tab_vk) ||
            !parse_u16_field(json, "\"tactics\"", cand.tactics_vk) ||
            !parse_u16_field(json, "\"password\"", cand.password_vk)) {
            return KeybindParseStatus::malformed_or_unsupported;
        }
        for (std::size_t i = 0u; i < kRebindableCount; ++i) {
            for (std::size_t j = i + 1u; j < kRebindableCount; ++j) {
                if (cand.slot_code(i) == cand.slot_code(j)) {
                    return KeybindParseStatus::duplicate_slot;
                }
            }
        }
        out = cand;
        return KeybindParseStatus::ok;
    }

    static bool parse_json(std::string_view json, ClassicHostCustomKeybinds& out) {
        return parse_json_detailed(json, out) == KeybindParseStatus::ok;
    }
};

enum class ClassicKeybindFeedbackKind : std::uint8_t {
    none = 0u,
    rebound_ok = 1u,
    reset_ok = 2u,
    rejected_reserved = 3u,
    rejected_duplicate = 4u,
    rejected_malformed_json = 5u,
    rejected_invalid_update = 6u
};

class ClassicKeybindHelpOverlay {
public:
    static constexpr std::size_t kVisibleRowCount = 6u;
    static constexpr std::size_t kTotalRowCount = 9u;

    bool active() const noexcept { return active_; }
    void open() noexcept {
        active_ = true;
        listening_ = false;
        scroll_offset_ = 0u;
        status_is_error_ = false;
        last_feedback_ = ClassicKeybindFeedbackKind::none;
        status_message_.clear();
    }
    void close() noexcept {
        active_ = false;
        listening_ = false;
    }
    void toggle() noexcept {
        if (active_) {
            close();
        } else {
            open();
        }
    }

    std::size_t cursor() const noexcept { return cursor_; }
    void set_cursor(std::size_t idx) noexcept {
        cursor_ = idx % ClassicHostCustomKeybinds::kRebindableCount;
        scroll_offset_ = 0u;
    }
    void move_cursor(int delta) noexcept {
        if (listening_) {
            return;
        }
        constexpr int n = static_cast<int>(ClassicHostCustomKeybinds::kRebindableCount);
        cursor_ = static_cast<std::size_t>(((static_cast<int>(cursor_) + delta) % n + n) % n);
        scroll_offset_ = 0u;
    }

    std::size_t scroll_offset() const noexcept { return scroll_offset_; }
    std::size_t max_scroll_offset() const noexcept { return kTotalRowCount - kVisibleRowCount; }
    void scroll_rows(int delta) noexcept;
    void scroll_home() noexcept {
        if (!listening_) {
            cursor_ = 0u;
            scroll_offset_ = 0u;
        }
    }
    void scroll_end() noexcept {
        if (!listening_) {
            scroll_offset_ = max_scroll_offset();
        }
    }
    std::wstring rows_window_label(ClassicLanguage lang) const;

    bool listening() const noexcept { return listening_; }
    void begin_listening(ClassicLanguage lang);
    void cancel_listening() noexcept {
        listening_ = false;
        status_is_error_ = false;
        last_feedback_ = ClassicKeybindFeedbackKind::none;
        status_message_.clear();
    }
    const std::wstring& status_message() const noexcept { return status_message_; }
    bool status_is_error() const noexcept { return status_is_error_; }
    ClassicKeybindFeedbackKind last_feedback() const noexcept { return last_feedback_; }
    void set_status_feedback(std::wstring msg,
                             bool is_error,
                             ClassicKeybindFeedbackKind kind = ClassicKeybindFeedbackKind::none) {
        status_message_ = std::move(msg);
        status_is_error_ = is_error;
        last_feedback_ = kind;
    }

    bool handle_listen_key(std::uint16_t code,
                           ClassicHostOfflineExtras& extras,
                           ClassicInputMap& input_map,
                           ClassicLanguage lang);
    void reset_to_defaults(ClassicHostOfflineExtras& extras,
                           ClassicInputMap& input_map,
                           ClassicLanguage lang);

    struct Row {
        std::wstring key_label{};
        std::wstring action_label{};
        std::wstring gamepad_label{};
        bool rebindable = false;
        bool selected = false;
    };

    static std::wstring format_physical_key_name(std::uint16_t code, ClassicLanguage lang);
    std::vector<Row> build_rows(const ClassicInputMap* input_map,
                                const ClassicHostCustomKeybinds* custom,
                                ClassicLanguage lang) const;
    std::vector<Row> build_rows(const ClassicInputMap* input_map, ClassicLanguage lang) const {
        return build_rows(input_map, nullptr, lang);
    }
    std::array<std::wstring, 5> gamepad_strip_pills(ClassicLanguage lang) const;

    std::wstring title_text(ClassicLanguage lang) const;
    std::wstring controls_hint_text(ClassicLanguage lang) const;

private:
    bool active_ = false;
    bool listening_ = false;
    std::size_t cursor_ = 0u;
    std::size_t scroll_offset_ = 0u;
    bool status_is_error_ = false;
    ClassicKeybindFeedbackKind last_feedback_ = ClassicKeybindFeedbackKind::none;
    std::wstring status_message_{};
};

class ClassicStatsDrawerOverlay {
public:
    struct Row {
        std::wstring label{};
        std::wstring home_val{};
        std::wstring away_val{};
        std::uint8_t home_pct = 50u;
    };

    struct Snapshot {
        std::wstring title{};
        std::wstring campaign_line{};
        std::wstring xp_line{};
        std::wstring home_header{};
        std::wstring away_header{};
        std::wstring stamina_label{};
        std::uint16_t home_avg_stamina = 0u;
        std::uint16_t away_avg_stamina = 0u;
        std::uint8_t home_stamina_pct = 0u;
        std::uint8_t away_stamina_pct = 0u;
        std::vector<Row> rows{};
        std::wstring controls_hint{};
    };

    bool active() const noexcept { return active_; }
    void open() noexcept { active_ = true; }
    void close() noexcept { active_ = false; }
    void toggle() noexcept { active_ = !active_; }

    Snapshot build_snapshot(const MatchRuntimeState& state,
                            const ClassicMatchStats& stats,
                            const ClassicMatchFlowState& flow,
                            ClassicLanguage lang) const;

private:
    bool active_ = false;
};

struct ClassicMiniPitchDot {
    std::uint8_t slot = 0u;
    float nx = 0.5f;
    float ny = 0.5f;
    bool is_gk = false;
};

inline std::wstring_view classic_formation_code_label(std::uint8_t formation) noexcept {
    switch (formation % 4u) {
    case 0u: return L"4-4-2";
    case 1u: return L"4-3-3";
    case 2u: return L"3-5-2";
    case 3u:
    default: return L"3-4-3";
    }
}

inline std::array<ClassicMiniPitchDot, 11u> classic_formation_diagram_dots(std::uint8_t formation, bool rtl) noexcept {
    std::array<ClassicMiniPitchDot, 11u> dots{};
    dots[0] = {0u, 0.09f, 0.50f, true};

    const auto fill_line = [&](std::size_t start_slot, float x, std::initializer_list<float> ys) {
        std::size_t idx = start_slot;
        for (const float y : ys) {
            if (idx < 11u) {
                dots[idx] = {static_cast<std::uint8_t>(idx), x, y, false};
                ++idx;
            }
        }
    };

    switch (formation % 4u) {
    case 1u: // 4-3-3
        fill_line(1u, 0.28f, {0.16f, 0.38f, 0.62f, 0.84f});
        fill_line(5u, 0.54f, {0.24f, 0.50f, 0.76f});
        fill_line(8u, 0.81f, {0.20f, 0.50f, 0.80f});
        break;
    case 2u: // 3-5-2
        fill_line(1u, 0.28f, {0.24f, 0.50f, 0.76f});
        fill_line(4u, 0.54f, {0.12f, 0.31f, 0.50f, 0.69f, 0.88f});
        fill_line(9u, 0.81f, {0.34f, 0.66f});
        break;
    case 3u: // 3-4-3
        fill_line(1u, 0.28f, {0.24f, 0.50f, 0.76f});
        fill_line(4u, 0.54f, {0.16f, 0.38f, 0.62f, 0.84f});
        fill_line(8u, 0.81f, {0.20f, 0.50f, 0.80f});
        break;
    case 0u: // 4-4-2
    default:
        fill_line(1u, 0.28f, {0.16f, 0.38f, 0.62f, 0.84f});
        fill_line(5u, 0.54f, {0.16f, 0.38f, 0.62f, 0.84f});
        fill_line(9u, 0.81f, {0.34f, 0.66f});
        break;
    }

    if (rtl) {
        for (auto& d : dots) {
            d.nx = 1.0f - d.nx;
        }
    }
    return dots;
}

struct ClassicModBrowserEntry {
    std::filesystem::path pack_dir{};
    std::string pack_id{};
    std::string version{};
    std::string author{};
    std::wstring title_en{};
    std::wstring title_ar{};
    std::wstring title_ja{};
    std::vector<std::string> layers{};

    std::wstring title_for(ClassicLanguage lang) const {
        if (lang == ClassicLanguage::arabic && !title_ar.empty()) {
            return title_ar;
        }
        if (lang == ClassicLanguage::japanese && !title_ja.empty()) {
            return title_ja;
        }
        if (!title_en.empty()) {
            return title_en;
        }
        return classic_story_utf8_to_wide(pack_id);
    }
};

class ClassicSettingsOverlay {
public:
    static constexpr std::size_t kRowCount = 8u;

    struct Row {
        std::wstring label{};
        std::wstring value{};
        bool selected = false;
    };

    bool active() const noexcept { return active_; }
    void open() noexcept {
        active_ = true;
        status_message_.clear();
    }
    void close() noexcept {
        active_ = false;
    }
    void toggle() noexcept {
        if (active_) {
            close();
        } else {
            open();
        }
    }

    std::size_t cursor() const noexcept { return cursor_; }
    void set_cursor(std::size_t idx) noexcept { cursor_ = idx % kRowCount; }
    void move_cursor(int delta) noexcept {
        constexpr int n = static_cast<int>(kRowCount);
        cursor_ = static_cast<std::size_t>(((static_cast<int>(cursor_) + delta) % n + n) % n);
    }

    const std::wstring& status_message() const noexcept { return status_message_; }
    void set_status_message(std::wstring msg) { status_message_ = std::move(msg); }

    bool adjust_or_activate(int delta,
                            ClassicHostOfflineExtras& extras,
                            ClassicAudioMixer& mixer,
                            ClassicLanguage& in_out_lang);

    std::vector<Row> build_rows(const ClassicHostOfflineExtras& extras,
                                const ClassicAudioMixer& mixer,
                                ClassicLanguage lang) const;

    std::wstring title_text(ClassicLanguage lang) const;
    std::wstring controls_hint_text(ClassicLanguage lang) const;

private:
    bool active_ = false;
    std::size_t cursor_ = 0u;
    std::wstring status_message_{};
};

class ClassicModBrowserOverlay {
public:
    bool active() const noexcept { return active_; }
    std::size_t cursor() const noexcept { return cursor_; }
    const std::vector<ClassicModBrowserEntry>& entries() const noexcept { return entries_; }
    const ClassicModBrowserEntry* selected_entry() const noexcept {
        return cursor_ < entries_.size() ? &entries_[cursor_] : nullptr;
    }
    const std::wstring& status_message() const noexcept { return status_message_; }
    void set_status_message(std::wstring msg) { status_message_ = std::move(msg); }

    void open(const ClassicHostOfflineExtras& extras,
              const std::filesystem::path& active_root,
              ClassicLanguage lang);
    void open_preview(const ClassicHostOfflineExtras& extras,
                      const std::filesystem::path& active_root,
                      ClassicLanguage lang);
    void close() noexcept { active_ = false; }

    struct PackCardView {
        bool selected = false;
        bool is_active = false;
        bool is_classic_default = false;
        bool right_to_left = false;
        std::wstring title_line{};
        std::wstring meta_line{};
        std::wstring status_badge{};
        std::vector<std::wstring> capability_badges{};
    };

    PackCardView classic_default_card(std::string_view active_pack_id, ClassicLanguage lang) const;
    PackCardView pack_card_view(std::size_t index,
                                std::string_view active_pack_id,
                                ClassicLanguage lang) const;

    void move_cursor(int delta) noexcept {
        if (entries_.empty() || delta == 0) {
            return;
        }
        const int n = static_cast<int>(entries_.size());
        cursor_ = static_cast<std::size_t>(((static_cast<int>(cursor_) + delta) % n + n) % n);
    }

    void scan(const ClassicHostOfflineExtras& extras,
              const std::filesystem::path& active_root,
              ClassicLanguage lang);

    std::wstring title_text(ClassicLanguage lang) const;
    std::wstring empty_hint_text(ClassicLanguage lang) const;
    std::wstring controls_hint_text(ClassicLanguage lang) const;
    std::wstring format_entry_line(std::size_t index,
                                   std::string_view active_pack_id,
                                   ClassicLanguage lang) const;
    std::wstring format_layers_line(const ClassicModBrowserEntry& entry, ClassicLanguage lang) const;

private:
    bool active_ = false;
    std::size_t cursor_ = 0u;
    std::vector<ClassicModBrowserEntry> entries_{};
    std::wstring status_message_{};
};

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
        delete_confirm_armed_ = false;
    }

    void move_cursor(int delta) noexcept {
        if (delta == 0) {
            return;
        }
        const std::ptrdiff_t count = static_cast<std::ptrdiff_t>(kSlotCount);
        std::ptrdiff_t next = (static_cast<std::ptrdiff_t>(cursor_) + (delta % count) + count) % count;
        cursor_ = static_cast<std::size_t>(next);
        delete_confirm_armed_ = false;
    }

    void set_action(ClassicSaveBrowserAction act) noexcept {
        action_ = act;
        delete_confirm_armed_ = false;
    }
    void toggle_action() noexcept {
        action_ = (action_ == ClassicSaveBrowserAction::save)
            ? ClassicSaveBrowserAction::load
            : ClassicSaveBrowserAction::save;
        delete_confirm_armed_ = false;
    }

    bool delete_confirm_armed() const noexcept { return delete_confirm_armed_; }
    bool delete_confirm_active_at(std::size_t index) const noexcept {
        return delete_confirm_armed_ && cursor_ == index;
    }
    void cancel_delete_confirm() noexcept { delete_confirm_armed_ = false; }

    void set_status_message(std::wstring msg) { status_message_ = std::move(msg); }
    void close() noexcept {
        active_ = false;
        delete_confirm_armed_ = false;
    }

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

    ClassicSaveBrowserResult delete_selected(ClassicHostOfflineExtras& extras,
                                             const MatchContentIdentity& identity,
                                             ClassicLanguage lang);

    bool preview_samples_active() const noexcept { return preview_samples_active_; }
    void open_preview(const ClassicHostOfflineExtras& extras,
                      const MatchContentIdentity& identity,
                      ClassicLanguage lang);

    struct SlotCardView {
        bool occupied = false;
        bool selected = false;
        bool loadable = false;
        bool has_error = false;
        bool mod_active = false;
        bool right_to_left = false;
        std::wstring slot_badge{};
        std::wstring stage_cup_text{};
        std::wstring meta_line{};
        std::wstring score_pill{};
        std::wstring status_pill{};
        std::wstring mod_pill{};
    };

    SlotCardView slot_card_view(std::size_t index, bool mod_active, ClassicLanguage lang) const;

    std::wstring title_text(ClassicLanguage lang) const;
    std::wstring mode_badge_text(ClassicLanguage lang) const;
    std::wstring controls_hint_text(ClassicLanguage lang) const;
    std::wstring no_save_dir_hint(ClassicLanguage lang) const;
    std::wstring slot_row_text(std::size_t index, ClassicLanguage lang) const;

private:
    bool active_ = false;
    bool preview_samples_active_ = false;
    std::size_t cursor_ = 0u;
    ClassicSaveBrowserAction action_ = ClassicSaveBrowserAction::save;
    std::array<ClassicSaveSlotSummary, kSlotCount> slots_{};
    std::wstring status_message_{};
    bool delete_confirm_armed_ = false;
};

struct ClassicFrontendProfilePill {
    std::wstring label{};
    std::wstring value{};
    bool highlighted = false;
};

struct ClassicFrontendDashboardView {
    bool right_to_left = false;
    std::wstring description_badge{};
    std::wstring focused_description{};
    std::array<ClassicFrontendProfilePill, 5> profile_pills{};
};

enum class ClassicSetPieceKind : std::uint8_t {
    none = 0,
    corner_kick = 1,
    free_kick = 2,
    goal_kick = 3,
    throw_in = 4,
    penalty_kick = 5
};

enum class ClassicPkPipKind : std::uint8_t {
    pending = 0,
    scored = 1,
    missed = 2
};

struct ClassicSetPieceHudView {
    bool active = false;
    bool right_to_left = false;
    bool show_pk_strip = false;
    ClassicSetPieceKind kind = ClassicSetPieceKind::none;
    std::wstring set_piece_badge{};
    std::wstring owner_badge{};
    std::wstring detail_line{};
    std::wstring pk_score_line{};
    std::wstring left_team_tag{};
    std::wstring right_team_tag{};
    std::array<ClassicPkPipKind, 5> home_pips_logical{};
    std::array<ClassicPkPipKind, 5> away_pips_logical{};
    std::array<ClassicPkPipKind, 5> display_left_pips{};
    std::array<ClassicPkPipKind, 5> display_right_pips{};
    std::array<wchar_t, 5> display_left_marks{{L'-', L'-', L'-', L'-', L'-'}};
    std::array<wchar_t, 5> display_right_marks{{L'-', L'-', L'-', L'-', L'-'}};
};

enum class ClassicRestartPillKind : std::uint8_t {
    none = 0,
    kickoff = 1,
    corner = 2,
    goal_kick = 3,
    free_kick = 4,
    throw_in = 5,
    penalty = 6
};

struct ClassicSetPieceRestartPillView {
    bool active = false;
    bool right_to_left = false;
    ClassicRestartPillKind kind = ClassicRestartPillKind::none;
    std::wstring label{};
};

struct ClassicCampaignStageBadgeView {
    std::uint8_t stage_zero_based = 0u;
    std::uint8_t cup_index = 0u;
    std::wstring stage_tag{};
    std::wstring cup_tier_label{};
    std::wstring badge_text{};
};

struct ClassicSpecialMoveBannerView {
    bool active = false;
    bool right_to_left = false;
    bool affordable = true;
    bool is_cutscene_active = false;
    std::uint8_t actor_slot = 0u;
    std::uint8_t move_ordinal = 0u;
    std::uint16_t current_guts = 0u;
    std::uint16_t move_cost = 0u;
    std::uint16_t after_guts = 0u;
    std::wstring actor_name{};
    std::wstring move_name{};
    std::wstring cost_pill_text{};
    std::wstring status_badge{};
    std::wstring dramatic_header{};
    std::wstring cutscene_strip{};
    ClassicStoryPortraitSlotView portrait{};
};

inline std::wstring_view classic_campaign_cup_label(std::uint8_t cup_index, ClassicLanguage lang) noexcept;

enum class ClassicNextStageTeaserKind : std::uint8_t {
    none = 0,
    advance_next = 1,
    campaign_clear = 2,
    retry_stage = 3
};

struct ClassicXpProgressionView {
    bool active = false;
    bool right_to_left = false;
    bool leveled_up = false;
    std::uint8_t slot_id = 0u;
    std::uint8_t player_type = 0u;
    std::uint8_t level_before = 1u;
    std::uint8_t level_after = 1u;
    std::uint16_t xp_gained = 0u;
    std::uint16_t xp_total = 0u;
    std::uint16_t xp_into_level = 0u;
    std::uint16_t xp_to_next_level = 100u;
    std::uint8_t progress_pct = 0u;
    bool cup_milestone_ribbon = false;
    bool champion_ribbon = false;
    std::uint8_t cleared_cup_index = 0u;
    ClassicNextStageTeaserKind next_stage_kind = ClassicNextStageTeaserKind::none;
    std::uint8_t next_stage_zero_based = 0u;
    std::wstring header_label{};
    std::wstring player_label{};
    std::wstring xp_gained_line{};
    std::wstring level_badge{};
    std::wstring progress_bar_label{};
    std::wstring next_level_hint{};
    std::wstring cup_ribbon_badge{};
    std::wstring next_stage_teaser{};
};

struct ClassicRadarMarker {
    std::uint8_t slot_id = 0u;
    bool is_home = true;
    bool is_gk = false;
    bool is_carrier = false;
    bool is_pass_target = false;
    std::uint16_t norm_x_permille = 500u;
    std::uint16_t norm_y_permille = 500u;
};

struct ClassicRadarMinimapView {
    bool has_ball = false;
    std::uint16_t ball_x_permille = 500u;
    std::uint16_t ball_y_permille = 500u;
    std::optional<std::size_t> carrier_index{};
    std::optional<std::size_t> pass_target_index{};
    std::vector<ClassicRadarMarker> markers{};
};

struct ClassicMatchStatsSummaryRow {
    std::wstring label{};
    std::wstring home_text{};
    std::wstring away_text{};
    std::wstring display_left_text{};
    std::wstring display_right_text{};
    std::uint8_t home_pct = 50u;
    std::uint8_t display_left_pct = 50u;
};

struct ClassicMatchStatsSummaryView {
    bool active = false;
    bool right_to_left = false;
    bool is_halftime = false;
    bool is_preview = false;
    std::wstring title{};
    std::wstring subtitle{};
    std::wstring home_header{};
    std::wstring away_header{};
    std::wstring display_left_header{};
    std::wstring display_right_header{};
    std::optional<std::uint8_t> home_shot_accuracy_pct{};
    std::optional<std::uint8_t> away_shot_accuracy_pct{};
    std::wstring shot_accuracy_section_label{};
    std::wstring home_shot_accuracy_badge{};
    std::wstring away_shot_accuracy_badge{};
    std::wstring display_left_shot_accuracy_badge{};
    std::wstring display_right_shot_accuracy_badge{};
    std::array<ClassicMatchStatsSummaryRow, 5> rows{};
};

enum class ClassicSubPlayerStatus : std::uint8_t {
    ready = 0,
    tired = 1,
    subbed = 2,
    empty = 3
};

enum class ClassicStaminaTierKind : std::uint8_t {
    fresh = 0,
    ready = 1,
    tired = 2,
    exhausted = 3,
    unavailable = 4
};

struct ClassicSubPlayerCardRow {
    std::uint8_t slot_or_index = 0u;
    std::uint8_t player_type = 0u;
    std::uint8_t level = 0u;
    std::uint16_t stamina = 0u;
    std::uint16_t max_stamina = 600u;
    std::uint8_t stamina_pct = 0u;
    bool selected = false;
    bool eligible = true;
    bool is_gk = false;
    ClassicSubPlayerStatus status = ClassicSubPlayerStatus::ready;
    ClassicStaminaTierKind stamina_tier = ClassicStaminaTierKind::ready;
    std::wstring pos_tag{};
    std::wstring player_label{};
    std::wstring guts_text{};
    std::wstring special_tag{};
    std::wstring status_badge{};
    std::wstring freshness_badge{};
};

struct ClassicSubstitutionOverlayView {
    bool active = false;
    bool right_to_left = false;
    bool selecting_bench = false;
    std::uint8_t subs_used = 0u;
    std::uint8_t max_subs = 3u;
    std::uint8_t active_cursor = 10u;
    std::uint8_t bench_cursor = 0u;
    std::wstring title{};
    std::wstring subs_remaining_pill{};
    std::wstring pitch_header{};
    std::wstring bench_header{};
    std::wstring display_left_header{};
    std::wstring display_right_header{};
    std::wstring controls_hint{};
    std::vector<ClassicSubPlayerCardRow> starters{};
    std::vector<ClassicSubPlayerCardRow> reserves{};
    std::vector<ClassicSubPlayerCardRow> display_left{};
    std::vector<ClassicSubPlayerCardRow> display_right{};
    std::wstring feedback_toast{};
    bool feedback_is_error = false;
};

struct ClassicBenchSubActionResult {
    bool applied = false;
    bool blocked_limit = false;
    bool blocked_subbed = false;
    std::uint8_t incoming_type = 0u;
    std::uint8_t subs_remaining = 0u;
    std::wstring toast_text{};
    std::string error_text{};
};

enum class ClassicPostMatchFlowStep : std::uint8_t {
    result_summary = 0u,
    xp_levelup = 1u,
    completed_or_advanced = 2u
};

struct ClassicPostMatchStepOutcome {
    bool handled = false;
    bool show_xp_card = false;
    bool advanced_to_next_stage = false;
    bool campaign_completed = false;
};

struct ClassicHalftimeBriefingView {
    bool active = false;
    bool right_to_left = false;
    bool has_fatigue_alert = false;
    std::uint16_t avg_stamina = 0u;
    std::uint16_t min_stamina = 0u;
    std::uint8_t low_guts_count = 0u;
    std::uint8_t most_fatigued_slot = 0u;
    std::int16_t recovery_bonus_pct = 0;
    std::wstring title{};
    std::wstring recovery_pill{};
    std::wstring fatigue_alert_line{};
    std::wstring coach_hint{};
};

enum class ClassicAudioCueState : std::uint8_t {
    bgm_story = 0u,
    bgm_match = 1u,
    bgm_tension = 2u,
    sfx_special = 3u,
    bgm_victory = 4u,
    bgm_halftime = 5u,
    bgm_shootout = 6u,
    bgm_defeat = 7u
};

struct ClassicHostAudioSelection {
    ClassicAudioCueState state = ClassicAudioCueState::bgm_match;
    ClassicAudioCue bgm_cue = ClassicAudioCue::home_possession_bgm;
    std::optional<ClassicAudioCue> one_shot_sfx{};
};

enum class ClassicEventToastKind : std::uint8_t {
    none = 0u,
    extra_time = 1u,
    keeper_stun = 2u,
    shader_switched = 3u,
    audio_toggled = 4u,
    quick_saved = 5u,
    sub_confirmed = 6u,
    difficulty_cycled = 7u,
    replay_speed = 8u
};

struct ClassicEventToastView {
    bool active = false;
    bool right_to_left = false;
    ClassicEventToastKind kind = ClassicEventToastKind::none;
    std::wstring label{};
};

struct ClassicCarrierStatusCard {
    bool active = false;
    bool right_to_left = false;
    bool special_affordable = false;
    std::uint8_t defender_count = 0u;
    std::uint16_t special_cost = 0u;
    std::wstring move_badge{};
    std::wstring pressure_badge{};
};

struct ClassicGoalLogEvent {
    bool home_scored = true;
    std::uint8_t scorer_slot = 10u;
    std::uint8_t scorer_type = 0u;
    std::string minute_ascii;
    std::uint8_t period_index = 0u;
};

struct ClassicGoalLogPill {
    bool home_scored = true;
    std::wstring label;
};

struct ClassicMatchGoalLogView {
    bool active = false;
    bool right_to_left = false;
    std::wstring section_label;
    std::vector<ClassicGoalLogPill> pills;
    std::vector<std::wstring> milestone_badges;
};

class ClassicMatchGoalLog {
public:
    static constexpr std::size_t kMaxDisplayPills = 4u;

    void clear() noexcept {
        events_.clear();
        in_goal_celebration_ = false;
        last_recorded_total_goals_ = 0u;
        last_sequence_ = 0u;
    }

    const std::vector<ClassicGoalLogEvent>& events() const noexcept { return events_; }

    void observe_transition(FieldSessionPhase prev_phase,
                            std::uint8_t prev_home_goals,
                            std::uint8_t prev_away_goals,
                            const MatchRuntimeState& next_state) {
        const auto& session = next_state.session;
        const std::uint8_t next_hg = session.score ? session.score->left_goals : prev_home_goals;
        const std::uint8_t next_ag = session.score ? session.score->right_goals : prev_away_goals;
        const unsigned next_total = static_cast<unsigned>(next_hg) + static_cast<unsigned>(next_ag);
        if (next_total == 0u &&
            ((!events_.empty() && (prev_home_goals > 0u || prev_away_goals > 0u)) ||
             next_state.last_sequence < last_sequence_)) {
            clear();
        }
        last_sequence_ = next_state.last_sequence;

        const bool is_goal_phase = (session.phase == FieldSessionPhase::goal_celebration_pending);
        const bool entered_goal_phase =
            is_goal_phase && (prev_phase != FieldSessionPhase::goal_celebration_pending);
        const bool score_rose_outside_celebration =
            !in_goal_celebration_ &&
            (next_hg > prev_home_goals || next_ag > prev_away_goals) &&
            next_total > last_recorded_total_goals_;

        if (entered_goal_phase || score_rose_outside_celebration) {
            const auto& field = session.current.field;
            bool home_scored = true;
            if (next_hg > prev_home_goals) {
                home_scored = true;
            } else if (next_ag > prev_away_goals) {
                home_scored = false;
            } else if (field.ball_owner < 22u) {
                home_scored = (field.ball_owner < 11u);
            } else {
                home_scored = (field.side == 0u);
            }

            std::uint8_t slot = 10u;
            if (field.ball_owner < 22u) {
                slot = field.ball_owner;
            } else {
                slot = home_scored ? std::uint8_t{10u} : std::uint8_t{20u};
            }
            const std::uint8_t ptype = field.roster[slot].type;
            const std::uint8_t p_raw = (session.lifecycle && session.lifecycle->period27 && *session.lifecycle->period27 <= 3u)
                ? *session.lifecycle->period27
                : std::uint8_t{0u};
            const auto period = static_cast<ClassicMatchPeriod>(p_raw);
            const std::uint16_t min_half = (p_raw >= 2u) ? std::uint16_t{90u} : std::uint16_t{180u};
            const std::uint16_t half_clock = std::max<std::uint16_t>(min_half, session.current.clock.remaining);
            const auto minute = classic_match_minute(period, half_clock, session.current.clock.remaining);

            ClassicGoalLogEvent ev{};
            ev.home_scored = home_scored;
            ev.scorer_slot = slot;
            ev.scorer_type = ptype;
            ev.minute_ascii = format_classic_match_minute(minute);
            ev.period_index = p_raw;
            events_.push_back(std::move(ev));
            last_recorded_total_goals_ = next_total;
        }
        in_goal_celebration_ = is_goal_phase;
    }

    ClassicMatchGoalLogView build_view(ClassicLanguage lang,
                                      const ClassicNameBankOverride* custom_names = nullptr,
                                      bool allow_preview = false,
                                      std::optional<std::uint8_t> home_goals = std::nullopt,
                                      std::optional<std::uint8_t> away_goals = std::nullopt) const {
        ClassicMatchGoalLogView out{};
        const bool rtl = is_classic_rtl(lang);
        out.right_to_left = rtl;
        std::vector<ClassicGoalLogEvent> source;
        if (!events_.empty()) {
            const std::size_t start = events_.size() > kMaxDisplayPills
                ? (events_.size() - kMaxDisplayPills)
                : 0u;
            source.assign(events_.begin() + static_cast<std::ptrdiff_t>(start), events_.end());
        } else if (allow_preview) {
            source = {
                ClassicGoalLogEvent{false, 20u, 22u, "12'", 0u},
                ClassicGoalLogEvent{true, 10u, 10u, "29'", 0u},
                ClassicGoalLogEvent{true, 9u, 9u, "41'", 0u},
            };
        }

        const std::vector<ClassicGoalLogEvent>* timeline = !events_.empty()
            ? &events_
            : (!source.empty() ? &source : nullptr);

        unsigned resolved_hg = 0u;
        unsigned resolved_ag = 0u;
        if (home_goals && away_goals) {
            resolved_hg = static_cast<unsigned>(*home_goals);
            resolved_ag = static_cast<unsigned>(*away_goals);
        } else if (timeline != nullptr) {
            for (const auto& ev : *timeline) {
                if (ev.home_scored) {
                    ++resolved_hg;
                } else {
                    ++resolved_ag;
                }
            }
        }

        if (resolved_hg > resolved_ag) {
            const auto extras_pick = [](ClassicLanguage target_lang,
                                        const wchar_t* en,
                                        const wchar_t* ar,
                                        const wchar_t* ja) -> std::wstring {
                switch (target_lang) {
                case ClassicLanguage::arabic: return std::wstring(ar);
                case ClassicLanguage::japanese: return std::wstring(ja);
                case ClassicLanguage::english:
                default: return std::wstring(en);
                }
            };
            if (resolved_ag == 0u) {
                out.milestone_badges.push_back(extras_pick(
                    lang, L"CLEAN SHEET", L"\u0634\u0628\u0627\u0643 \u0646\u0638\u064A\u0641\u0629", L"\u5B8C\u5C01\u52DD\u5229"));
            }
            if (timeline != nullptr) {
                std::vector<std::pair<std::uint16_t, unsigned>> scorer_counts;
                bool has_hat_trick = false;
                bool opponent_led = false;
                unsigned run_hg = 0u;
                unsigned run_ag = 0u;
                for (const auto& ev : *timeline) {
                    if (ev.home_scored) {
                        ++run_hg;
                        const std::uint16_t key = static_cast<std::uint16_t>(
                            (static_cast<unsigned>(ev.scorer_slot) << 8u) | static_cast<unsigned>(ev.scorer_type));
                        bool found = false;
                        for (auto& entry : scorer_counts) {
                            if (entry.first == key) {
                                ++entry.second;
                                if (entry.second >= 3u) {
                                    has_hat_trick = true;
                                }
                                found = true;
                                break;
                            }
                        }
                        if (!found) {
                            scorer_counts.emplace_back(key, 1u);
                        }
                    } else {
                        ++run_ag;
                    }
                    if (run_ag > run_hg) {
                        opponent_led = true;
                    }
                }
                if (has_hat_trick) {
                    out.milestone_badges.push_back(extras_pick(
                        lang, L"HAT-TRICK", L"\u0647\u0627\u062A\u0631\u064A\u0643", L"\u30CF\u30C3\u30C8\u30C8\u30EA\u30C3\u30AF"));
                }
                if (opponent_led) {
                    out.milestone_badges.push_back(extras_pick(
                        lang, L"COMEBACK WIN", L"\u0631\u064A\u0645\u0648\u0646\u062A\u0627\u062F\u0627", L"\u9006\u8EE2\u52DD\u5229"));
                }
            }
            if (out.milestone_badges.size() > 2u) {
                out.milestone_badges.resize(2u);
            }
        }

        if (source.empty() && out.milestone_badges.empty()) {
            return out;
        }
        out.active = true;
        switch (lang) {
        case ClassicLanguage::arabic:
            out.section_label = L"\u0627\u0644\u0623\u0647\u062F\u0627\u0641";
            break;
        case ClassicLanguage::japanese:
            out.section_label = L"\u5F97\u70B9";
            break;
        case ClassicLanguage::english:
        default:
            out.section_label = L"GOALS";
            break;
        }
        const auto rtl_wrap = [rtl](std::wstring txt) -> std::wstring {
            return rtl ? (L"\u202A" + txt + L"\u202C") : txt;
        };
        for (const auto& ev : source) {
            const std::wstring pname = ev.scorer_type != 0u
                ? classic_player_type_name(ev.scorer_type, lang, custom_names)
                : classic_player_slot_text(ev.scorer_slot, lang);
            const std::wstring min_w(ev.minute_ascii.begin(), ev.minute_ascii.end());
            ClassicGoalLogPill pill{};
            pill.home_scored = ev.home_scored;
            if (rtl) {
                pill.label = pname + L" \u00B7 " + rtl_wrap(min_w);
            } else {
                pill.label = min_w + L" " + pname;
            }
            out.pills.push_back(std::move(pill));
        }
        return out;
    }

private:
    std::vector<ClassicGoalLogEvent> events_{};
    bool in_goal_celebration_ = false;
    unsigned last_recorded_total_goals_ = 0u;
    std::uint64_t last_sequence_ = 0u;
};

struct ClassicTacticsPitchMarker {
    std::uint8_t slot = 0u;
    bool is_gk = false;
    bool is_captain = false;
    float nx = 0.5f;
    float ny = 0.5f;
    std::wstring shirt_label{};
};

struct ClassicTacticsFormationView {
    bool active = false;
    bool right_to_left = false;
    std::uint8_t formation = 0u;
    std::uint8_t defense_tactic = 0u;
    std::uint8_t wing_focus = 0u;
    bool offside_trap = false;
    std::wstring title{};
    std::wstring formation_heading{};
    std::wstring formation_code{};
    std::array<std::wstring, 4> formation_pills{};
    std::wstring stance_heading{};
    std::wstring stance_label{};
    std::wstring wing_heading{};
    std::wstring wing_label{};
    std::wstring offside_heading{};
    std::wstring offside_label{};
    std::wstring attack_direction_label{};
    std::wstring pitch_caption{};
    std::wstring strategy_effect_hint{};
    std::wstring controls_hint{};
    std::array<ClassicTacticsPitchMarker, 11> markers{};
};

struct ClassicPauseConfigStripView {
    bool right_to_left = false;
    bool audio_muted = false;
    std::wstring difficulty_label{};
    std::wstring shader_label{};
    std::wstring sound_label{};
    std::wstring stage_label{};
    std::array<std::wstring, 4> pills{};
    std::array<std::wstring, 4> display_pills{};
    std::wstring joined_line{};
};

struct ClassicLineupScoutRow {
    std::uint8_t slot_id = 0u;
    std::uint8_t player_type = 0u;
    std::uint8_t level = 1u;
    bool is_gk = false;
    bool is_captain = false;
    bool is_rival_ace = false;
    std::wstring pos_tag{};
    std::wstring shirt_num{};
    std::wstring player_label{};
    std::wstring role_or_move{};
};

struct ClassicMatchLineupScoutingView {
    bool active = false;
    bool right_to_left = false;
    std::uint8_t stage_zero_based = 0u;
    std::uint8_t rival_team_id = 3u;
    std::wstring title{};
    std::wstring stage_diff_pill{};
    std::wstring home_header{};
    std::wstring rival_header{};
    std::wstring display_left_header{};
    std::wstring display_right_header{};
    std::wstring ace_callout_title{};
    std::wstring ace_player_line{};
    std::wstring ace_special_shot{};
    std::wstring starting_vs_bench_line{};
    std::wstring controls_hint{};
    ClassicStoryPortraitSlotView home_captain_portrait{};
    ClassicStoryPortraitSlotView rival_ace_portrait{};
    std::vector<ClassicLineupScoutRow> home_xi{};
    std::vector<ClassicLineupScoutRow> rival_xi{};
    std::vector<ClassicLineupScoutRow> display_left_xi{};
    std::vector<ClassicLineupScoutRow> display_right_xi{};
};

struct ClassicActionOptionRow {
    std::uint8_t action_code = 0u;
    bool is_special = false;
    bool selected = false;
    bool affordable = true;
    std::uint16_t guts_cost = 0u;
    std::uint16_t action_power = 0u;
    std::wstring label{};
    std::wstring power_label{};
    std::wstring cost_label{};
    std::wstring status_badge{};
};

struct ClassicActionMenuCardView {
    bool active = false;
    bool right_to_left = false;
    std::uint8_t carrier_slot = 10u;
    std::uint8_t defender_slot = 12u;
    std::uint16_t carrier_guts = 0u;
    std::uint16_t selected_cost = 0u;
    std::uint16_t remaining_guts = 0u;
    std::uint8_t remaining_guts_pct = 0u;
    bool selected_affordable = true;
    std::uint16_t action_power = 0u;
    std::uint16_t defense_pressure = 0u;
    std::uint8_t left_power_pct = 50u;
    bool display_left_is_carrier = true;
    std::wstring title{};
    std::wstring carrier_badge{};
    std::wstring defender_badge{};
    std::wstring carrier_name{};
    std::wstring defender_name{};
    std::wstring carrier_lv_guts{};
    std::wstring defender_lv_guts{};
    std::wstring display_left_badge{};
    std::wstring display_right_badge{};
    std::wstring display_left_name{};
    std::wstring display_right_name{};
    std::wstring display_left_lv_guts{};
    std::wstring display_right_lv_guts{};
    std::wstring power_ratio_label{};
    std::wstring options_header{};
    std::wstring guts_meter_label{};
    std::wstring guts_status_badge{};
    std::wstring controls_hint{};
    ClassicStoryPortraitSlotView carrier_portrait{};
    ClassicStoryPortraitSlotView defender_portrait{};
    ClassicStoryPortraitSlotView display_left_portrait{};
    ClassicStoryPortraitSlotView display_right_portrait{};
    std::vector<ClassicActionOptionRow> options{};
};

struct ClassicPenaltyShootoutView {
    bool active = false;
    bool right_to_left = false;
    bool sudden_death = false;
    bool home_kicking = true;
    std::uint8_t round_number = 1u;
    std::uint8_t selected_direction = 2u; // 0=Left, 1=Center, 2=Right
    std::uint8_t home_scored = 0u;
    std::uint8_t away_scored = 0u;
    std::uint8_t kicker_slot = 10u;
    std::uint8_t keeper_slot = 11u;
    std::uint8_t accuracy_pct = 74u;
    std::uint8_t keeper_read_pct = 48u;
    bool display_left_is_kicker = true;
    std::wstring title{};
    std::wstring round_badge{};
    std::wstring score_line{};
    std::wstring left_team_tag{};
    std::wstring right_team_tag{};
    std::wstring kicker_badge{};
    std::wstring keeper_badge{};
    std::wstring kicker_name{};
    std::wstring keeper_name{};
    std::wstring kicker_stats_line{};
    std::wstring keeper_stats_line{};
    std::wstring display_left_badge{};
    std::wstring display_right_badge{};
    std::wstring display_left_name{};
    std::wstring display_right_name{};
    std::wstring display_left_stats{};
    std::wstring display_right_stats{};
    std::wstring direction_heading{};
    std::array<std::wstring, 3> direction_labels{};
    std::wstring pressure_banner{};
    std::wstring turn_banner{};
    std::wstring sudden_death_badge{};
    std::wstring controls_hint{};
    ClassicStoryPortraitSlotView kicker_portrait{};
    ClassicStoryPortraitSlotView keeper_portrait{};
    ClassicStoryPortraitSlotView display_left_portrait{};
    ClassicStoryPortraitSlotView display_right_portrait{};
    std::array<ClassicPkPipKind, 5> home_pips_logical{};
    std::array<ClassicPkPipKind, 5> away_pips_logical{};
    std::array<ClassicPkPipKind, 5> display_left_pips{};
    std::array<ClassicPkPipKind, 5> display_right_pips{};
    std::array<wchar_t, 5> display_left_marks{L'-', L'-', L'-', L'-', L'-'};
    std::array<wchar_t, 5> display_right_marks{L'-', L'-', L'-', L'-', L'-'};
};

struct ClassicStoryCutsceneView {
    bool active = false;
    bool right_to_left = false;
    bool speaker_on_display_left = true;
    std::uint8_t stage_zero_based = 0u;
    std::size_t page_index = 0u;
    std::size_t page_count = 1u;
    std::string scene_id{};
    std::string background_key{};
    std::wstring title{};
    std::wstring stage_chapter_pill{};
    std::wstring home_crest_badge{};
    std::wstring rival_crest_badge{};
    std::wstring display_left_crest{};
    std::wstring display_right_crest{};
    std::wstring scene_caption{};
    std::wstring speaker_name{};
    std::wstring club_tag{};
    std::wstring dialogue_body{};
    std::wstring page_indicator{};
    std::wstring continue_prompt{};
    std::wstring controls_hint{};
    ClassicStoryPortraitSlotView player_portrait{};
    ClassicStoryPortraitSlotView rival_portrait{};
    ClassicStoryPortraitSlotView display_left_portrait{};
    ClassicStoryPortraitSlotView display_right_portrait{};
};

enum class ClassicTacticsWorkspaceTab : std::uint8_t {
    formation = 0,
    substitution = 1,
    match_stats = 2
};

enum class ClassicHostFeedbackCue : std::uint8_t {
    menu_cursor = 0,
    menu_confirm = 1,
    menu_cancel = 2,
    tab_flip = 3,
    whistle_kickoff = 4,
    whistle_halftime = 5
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
        cycle_shader_step(1);
    }

    void cycle_shader_step(int delta) noexcept {
        static constexpr std::array<ClassicShaderPresetId, 5> kOrder{
            ClassicShaderPresetId::crisp_pixel,
            ClassicShaderPresetId::crt_scanlines,
            ClassicShaderPresetId::crt_aperture_grille,
            ClassicShaderPresetId::ntsc_warm,
            ClassicShaderPresetId::lcd_handheld,
        };
        auto it = std::find(kOrder.begin(), kOrder.end(), shader_.id);
        constexpr int n = static_cast<int>(kOrder.size());
        const int cur = (it == kOrder.end()) ? 0 : static_cast<int>(it - kOrder.begin());
        const int idx = ((cur + delta) % n + n) % n;
        apply_shader_preset(kOrder[static_cast<std::size_t>(idx)]);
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
    void push_highlight_frame(const MatchRuntimeState& state, std::uint64_t timestamp_utc = 0u) {
        if (rewinding_) {
            return;
        }
        const std::uint64_t ts = timestamp_utc != 0u
            ? timestamp_utc
            : static_cast<std::uint64_t>(std::time(nullptr));
        highlight_frames_.push_back(state);
        highlight_timestamps_.push_back(ts);
        while (highlight_frames_.size() > kMaxHighlightFrames) {
            highlight_frames_.pop_front();
        }
        while (highlight_timestamps_.size() > kMaxHighlightFrames) {
            highlight_timestamps_.pop_front();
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
        const auto kb_file = dir / "keybinds.json";
        if (std::filesystem::exists(kb_file)) {
            std::ifstream in(kb_file, std::ios::binary);
            if (in) {
                const std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                (void)load_keybinds_json(raw, ClassicLanguage::english);
            }
        }
        const auto audio_file = dir / "audio_settings.json";
        if (std::filesystem::exists(audio_file)) {
            std::ifstream in(audio_file, std::ios::binary);
            if (in) {
                const std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                ClassicHostAudioSettings parsed{};
                if (ClassicHostAudioSettings::parse_json(raw, parsed)) {
                    audio_settings_ = parsed;
                }
            }
        }
        if (campaign_loop_.load_from_dir(dir)) {
            selected_stage_ = campaign_loop_.progress().campaign.current_stage;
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
        goal_log_.clear();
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

    bool delete_slot_with_status(std::size_t slot_index,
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
        char fname[24];
        std::snprintf(fname, sizeof(fname), "slot_%u.cmjmatch", static_cast<unsigned>(slot_index));
        std::filesystem::path target = *save_dir_;
        target /= fname;
        const bool had_rec = (save_slots_.slot(slot_index) != nullptr);
        std::error_code ec;
        const bool had_file = std::filesystem::exists(target, ec);
        if (!had_rec && !had_file) {
            out_message.assign(extras_pick(
                lang, L"Slot ", L"\u0627\u0644\u062E\u0627\u0646\u0629 ", L"\u30B9\u30ED\u30C3\u30C8"));
            out_message += slot_txt;
            out_message += extras_pick(
                lang, L" is empty", L" \u0641\u0627\u0631\u063A\u0629", L"\u306F\u7A7A\u3067\u3059");
            return false;
        }
        if (had_file) {
            ec.clear();
            std::filesystem::remove(target, ec);
            if (ec) {
                out_message.assign(extras_pick(
                    lang,
                    L"Failed deleting slot file",
                    L"\u0641\u0634\u0644 \u062D\u0630\u0641 \u0645\u0644\u0641 \u0627\u0644\u062E\u0627\u0646\u0629",
                    L"\u30B9\u30ED\u30C3\u30C8\u30D5\u30A1\u30A4\u30EB\u306E\u524A\u9664\u306B\u5931\u6557\u3057\u307E\u3057\u305F"));
                return false;
            }
        }
        if (had_rec) {
            target = *save_dir_;
            target /= "classic_save_slots.bin";
            if (save_slots_.erase_slot(slot_index) != agy::SaveSlotsError::ok ||
                save_slots_.save_file(target) != agy::SaveSlotsError::ok) {
                out_message.assign(extras_pick(
                    lang,
                    L"Failed updating save slots",
                    L"\u0641\u0634\u0644 \u062A\u062D\u062F\u064A\u062B \u062E\u0627\u0646\u0627\u062A \u0627\u0644\u062D\u0641\u0638",
                    L"\u30BB\u30FC\u30D6\u30B9\u30ED\u30C3\u30C8\u306E\u66F4\u65B0\u306B\u5931\u6557\u3057\u307E\u3057\u305F"));
                return false;
            }
        }
        out_message.assign(extras_pick(
            lang, L"Deleted Slot ", L"\u062A\u0645 \u062D\u0630\u0641 \u0627\u0644\u062E\u0627\u0646\u0629 ", L"\u30B9\u30ED\u30C3\u30C8"));
        out_message += slot_txt;
        if (lang == ClassicLanguage::japanese) {
            out_message += L"\u3092\u524A\u9664\u3057\u307E\u3057\u305F";
        }
        return true;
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
                                        summary.period_index = (loaded.session.lifecycle && loaded.session.lifecycle->period27)
                                            ? static_cast<std::uint8_t>((*loaded.session.lifecycle->period27 % 4u) + 1u)
                                            : std::uint8_t{1u};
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

    const ClassicReplayTheaterOverlay& replay_theater() const noexcept { return replay_theater_; }
    ClassicReplayTheaterOverlay& mutable_replay_theater() noexcept { return replay_theater_; }

    bool open_replay_theater(const MatchRuntimeState& current_live_state, ClassicLanguage lang) {
        save_browser_.close();
        keybind_help_.close();
        settings_card_.close();
        replay_theater_.open_from_frames(
            highlight_frames_,
            current_live_state,
            lang,
            std::vector<std::uint64_t>(highlight_timestamps_.begin(), highlight_timestamps_.end()));
        return replay_theater_.active();
    }

    bool observe_goal_for_auto_replay(const MatchRuntimeState& prev_state,
                                      const MatchRuntimeState& next_state,
                                      ClassicLanguage lang) {
        if (!audio_settings_.auto_replay_on_goal ||
            replay_theater_.active() || frontend_active_ || save_browser_.active() ||
            keybind_help_.active() || stats_drawer_.active() || mod_browser_.active() ||
            settings_card_.active() || campaign_loop_.intro_active()) {
            return false;
        }
        const std::uint8_t ph = prev_state.session.score ? prev_state.session.score->left_goals : 0u;
        const std::uint8_t pa = prev_state.session.score ? prev_state.session.score->right_goals : 0u;
        const std::uint8_t ch = next_state.session.score ? next_state.session.score->left_goals : 0u;
        const std::uint8_t ca = next_state.session.score ? next_state.session.score->right_goals : 0u;
        const bool goal_scored = (ch > ph || ca > pa);
        if (!goal_scored) {
            return false;
        }
        if (!open_replay_theater(next_state, lang)) {
            return false;
        }
        replay_theater_.seek_latest_goal_and_play();
        return true;
    }

    std::unique_ptr<MatchRuntimeState> close_replay_theater() {
        return replay_theater_.close();
    }

    std::unique_ptr<MatchRuntimeState> toggle_replay_theater(const MatchRuntimeState& current_live_state,
                                                             ClassicLanguage lang) {
        if (replay_theater_.active()) {
            return close_replay_theater();
        }
        (void)open_replay_theater(current_live_state, lang);
        return nullptr;
    }

    const ClassicKeybindHelpOverlay& keybind_help() const noexcept { return keybind_help_; }
    ClassicKeybindHelpOverlay& mutable_keybind_help() noexcept { return keybind_help_; }

    const ClassicStatsDrawerOverlay& stats_drawer() const noexcept { return stats_drawer_; }
    ClassicStatsDrawerOverlay& mutable_stats_drawer() noexcept { return stats_drawer_; }

    const ClassicSettingsOverlay& settings_card() const noexcept { return settings_card_; }
    ClassicSettingsOverlay& mutable_settings_card() noexcept { return settings_card_; }

    const ClassicHostAudioSettings& audio_settings() const noexcept { return audio_settings_; }
    ClassicHostAudioSettings& mutable_audio_settings() noexcept { return audio_settings_; }

    bool save_audio_settings_if_configured() const {
        if (!save_dir_) {
            return false;
        }
        const auto cfg_path = *save_dir_ / "audio_settings.json";
        const auto tmp_path = *save_dir_ / "audio_settings.json.tmp";
        const auto payload = audio_settings_.serialize_json();
        std::error_code ec;
        {
            std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
            if (!out) {
                return false;
            }
            out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
            out.flush();
            if (!out) {
                std::filesystem::remove(tmp_path, ec);
                return false;
            }
        }
        std::filesystem::rename(tmp_path, cfg_path, ec);
        if (ec) {
            std::filesystem::remove(cfg_path, ec);
            ec.clear();
            std::filesystem::rename(tmp_path, cfg_path, ec);
            if (ec) {
                std::filesystem::remove(tmp_path, ec);
                return false;
            }
        }
        return true;
    }

    const ClassicModBrowserOverlay& mod_browser() const noexcept { return mod_browser_; }
    ClassicModBrowserOverlay& mutable_mod_browser() noexcept { return mod_browser_; }

    const ClassicDuelActionOverlay& duel_overlay() const noexcept { return duel_overlay_; }
    ClassicDuelActionOverlay& mutable_duel_overlay() noexcept { return duel_overlay_; }

    const ClassicCampaignLoopController& campaign_loop() const noexcept { return campaign_loop_; }
    ClassicCampaignLoopController& mutable_campaign_loop() noexcept { return campaign_loop_; }

    bool focus_loss_paused() const noexcept { return focus_loss_paused_; }
    void set_focus_loss_paused(bool paused) noexcept { focus_loss_paused_ = paused; }

    bool preview_low_guts() const noexcept { return preview_low_guts_; }
    void set_preview_low_guts(bool preview) noexcept { preview_low_guts_ = preview; }

    bool preview_pass_target() const noexcept { return preview_pass_target_; }
    void set_preview_pass_target(bool preview) noexcept { preview_pass_target_ = preview; }

    ClassicGamepadNavTracker& gamepad_nav() noexcept { return gamepad_nav_; }
    const ClassicGamepadNavTracker& gamepad_nav() const noexcept { return gamepad_nav_; }

    static std::pair<std::wstring_view, std::wstring_view> focus_loss_pause_texts(ClassicLanguage lang) noexcept {
        return {
            extras_pick(
                lang,
                L"Paused (window unfocused)",
                L"\u0625\u064A\u0642\u0627\u0641 \u0645\u0624\u0642\u062A (\u0627\u0644\u0646\u0627\u0641\u0630\u0629 \u063A\u064A\u0631 \u0646\u0634\u0637\u0629)",
                L"\u4E00\u6642\u505C\u6B62 (\u30A6\u30A3\u30F3\u30C9\u30A6\u975E\u30A2\u30AF\u30C6\u30A3\u30D6)"),
            extras_pick(
                lang,
                L"Press Space or click window to resume",
                L"\u0627\u0636\u063A\u0637 Space \u0623\u0648 \u0627\u0646\u0642\u0631 \u0639\u0644\u0649 \u0627\u0644\u0646\u0627\u0641\u0630\u0629 \u0644\u0644\u0645\u062A\u0627\u0628\u0639\u0629",
                L"Space\u30AD\u30FC\u307E\u305F\u306F\u30AF\u30EA\u30C3\u30AF\u3067\u518D\u958B")
        };
    }

    ClassicStaminaDisplayInfo stamina_display(std::uint16_t raw_stamina, ClassicLanguage lang) const {
        ClassicStaminaDisplayInfo out{};
        out.stamina = preview_low_guts_ ? std::min<std::uint16_t>(raw_stamina, 64u) : raw_stamina;
        out.low_guts = (out.stamina < kClassicLowGutsThreshold);
        if (out.low_guts) {
            out.warning_badge = std::wstring(extras_pick(
                lang,
                L"LOW GUTS!",
                L"\u0644\u064A\u0627\u0642\u0629 \u0645\u0646\u062E\u0641\u0636\u0629!",
                L"\u30AC\u30C3\u30C4\u4E0D\u8DB3!"));
        }
        return out;
    }

    ClassicPassTargetHighlight pass_target_highlight(
        const MatchRuntimeState& state,
        ClassicLanguage lang,
        const ClassicNameBankOverride* custom_names = nullptr) const {
        ClassicPassTargetHighlight out{};
        out.right_to_left = is_classic_rtl(lang);
        const auto& session = state.session;
        const auto& field = session.current.field;
        const bool is_target_phase =
            session.phase == FieldSessionPhase::ordinary_human_pass_target ||
            session.phase == FieldSessionPhase::field_one_two_partner ||
            (!field.side && (session.phase == FieldSessionPhase::restart_target_poll ||
                             session.phase == FieldSessionPhase::restart_target_choice)) ||
            (session.phase == FieldSessionPhase::ordinary_pass_defender_compared &&
             session.area_sequence_result == 4u);
        if (!is_target_phase && !preview_pass_target_) {
            return out;
        }
        std::optional<std::uint8_t> target_slot{};
        if (const auto view = match_teammate_target_view(state); view && view->count > 0u) {
            const std::size_t idx = std::min<std::size_t>(view->index, view->count - 1u);
            target_slot = view->ids[idx];
        } else if (preview_pass_target_) {
            target_slot = (field.ball_owner == 2u) ? std::uint8_t{3u} : std::uint8_t{2u};
        }
        if (!target_slot || *target_slot >= 11u) {
            return out;
        }
        const std::uint8_t pid = *target_slot;
        out.active = true;
        out.slot_id = pid;
        out.player_type = field.roster[pid].type;
        if (pid == 0u) {
            out.world_x_8_8 = static_cast<std::uint16_t>(50u << 8u);
            out.world_y_8_8 = static_cast<std::uint16_t>(static_cast<unsigned>(state.home_keeper_y.value_or(128u)) << 8u);
        } else {
            const auto& m = field.motion[field_motion_index(pid)];
            out.world_x_8_8 = m.x;
            out.world_y_8_8 = m.y;
        }
        if (preview_pass_target_ &&
            ((out.world_x_8_8 >> 8u) < 48u || (out.world_x_8_8 >> 8u) > 208u ||
             (out.world_y_8_8 >> 8u) < 80u || (out.world_y_8_8 >> 8u) > 176u)) {
            out.world_x_8_8 = static_cast<std::uint16_t>(156u << 8u);
            out.world_y_8_8 = static_cast<std::uint16_t>(124u << 8u);
        }
        const auto pname = classic_player_type_name(out.player_type, lang, custom_names);
        out.receiver_badge = std::wstring(extras_pick(
            lang,
            L"Pass Target: ",
            L"\u0647\u062F\u0641 \u0627\u0644\u062A\u0645\u0631\u064A\u0631: ",
            L"\u30D1\u30B9\u5148: ")) + classic_roster_entry_text(pid, pname, lang);
        return out;
    }

    bool save_campaign_progress_if_configured() const {
        if (!save_dir_) {
            return false;
        }
        return campaign_loop_.save_to_dir(*save_dir_);
    }

    const ClassicHostCustomKeybinds& custom_keybinds() const noexcept { return custom_keybinds_; }
    ClassicHostCustomKeybinds& mutable_custom_keybinds() noexcept { return custom_keybinds_; }

    bool save_keybinds_if_configured() const {
        if (!save_dir_) {
            return false;
        }
        const auto kb_path = *save_dir_ / "keybinds.json";
        const auto tmp_path = *save_dir_ / "keybinds.json.tmp";
        const auto payload = custom_keybinds_.serialize_json();
        std::error_code ec;
        {
            std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
            if (!out) {
                return false;
            }
            out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
            out.flush();
            if (!out) {
                std::filesystem::remove(tmp_path, ec);
                return false;
            }
        }
        std::filesystem::rename(tmp_path, kb_path, ec);
        if (ec) {
            std::filesystem::remove(kb_path, ec);
            ec.clear();
            std::filesystem::rename(tmp_path, kb_path, ec);
            if (ec) {
                std::filesystem::remove(tmp_path, ec);
                return false;
            }
        }
        return true;
    }

    std::uint8_t selected_campaign_stage() const noexcept { return selected_stage_; }
    void set_selected_campaign_stage(std::uint8_t stage0) noexcept {
        selected_stage_ = stage0 < 34u ? stage0 : std::uint8_t{33};
    }
    void cycle_selected_campaign_stage(int delta) noexcept {
        const int next = ((static_cast<int>(selected_stage_) + delta) % 34 + 34) % 34;
        selected_stage_ = static_cast<std::uint8_t>(next);
    }

    void cycle_difficulty(int delta) noexcept {
        const int cur = static_cast<int>(difficulty_.id == agy::DifficultyProfileId::story ? 1
                                         : difficulty_.id == agy::DifficultyProfileId::hard ? 2 : 0);
        const int nxt = ((cur + delta) % 3 + 3) % 3;
        const agy::DifficultyProfileId target =
            nxt == 1 ? agy::DifficultyProfileId::story
                     : (nxt == 2 ? agy::DifficultyProfileId::hard : agy::DifficultyProfileId::original);
        difficulty_ = agy::builtin_difficulty_profile(target);
    }

    std::wstring frontend_stage_selector_line(ClassicLanguage lang) const;
    std::wstring frontend_controls_line(ClassicLanguage lang) const;
    static std::wstring_view frontend_action_description_view(
        agy::FrontEndScreen screen,
        std::size_t focus_index,
        ClassicLanguage lang) noexcept;
    ClassicFrontendDashboardView build_frontend_dashboard(
        const ClassicAudioMixer& mixer,
        bool mod_active,
        const std::wstring& mod_title,
        ClassicLanguage lang) const;

    const agy::CampaignSaveSlots& save_slots() const noexcept { return save_slots_; }

    bool preview_period_banner() const noexcept { return preview_period_banner_; }
    void set_preview_period_banner(bool enabled) noexcept { preview_period_banner_ = enabled; }

    bool preview_urgent_clock() const noexcept { return preview_urgent_clock_; }
    void set_preview_urgent_clock(bool enabled) noexcept { preview_urgent_clock_ = enabled; }

    bool preview_muted() const noexcept { return preview_muted_; }
    void set_preview_muted(bool enabled) noexcept { preview_muted_ = enabled; }

    bool preview_stats_compare() const noexcept { return preview_stats_compare_; }
    void set_preview_stats_compare(bool enabled) noexcept { preview_stats_compare_ = enabled; }

    bool preview_set_piece() const noexcept { return preview_set_piece_; }
    void set_preview_set_piece(bool enabled) noexcept { preview_set_piece_ = enabled; }

    bool preview_special_banner() const noexcept { return preview_special_banner_; }
    void set_preview_special_banner(bool enabled) noexcept { preview_special_banner_ = enabled; }

    bool preview_xp_card() const noexcept { return preview_xp_card_; }
    void set_preview_xp_card(bool enabled) noexcept { preview_xp_card_ = enabled; }

    bool preview_match_stats() const noexcept { return preview_match_stats_; }
    void set_preview_match_stats(bool enabled) noexcept { preview_match_stats_ = enabled; }

    bool preview_subs() const noexcept { return preview_subs_; }
    void set_preview_subs(bool enabled) noexcept { preview_subs_ = enabled; }

    bool preview_tactics() const noexcept { return preview_tactics_; }
    void set_preview_tactics(bool enabled) noexcept { preview_tactics_ = enabled; }

    std::uint8_t attack_wing_focus() const noexcept { return wing_focus_; }
    void set_attack_wing_focus(std::uint8_t focus) noexcept { wing_focus_ = static_cast<std::uint8_t>(focus % 3u); }

    bool offside_trap() const noexcept { return offside_trap_; }
    void set_offside_trap(bool enabled) noexcept { offside_trap_ = enabled; }

    bool preview_lineup() const noexcept { return preview_lineup_; }
    void set_preview_lineup(bool enabled) noexcept { preview_lineup_ = enabled; }

    bool lineup_scouting_open() const noexcept { return lineup_scouting_open_; }
    void set_lineup_scouting_open(bool enabled) noexcept { lineup_scouting_open_ = enabled; }

    bool preview_action_menu() const noexcept { return preview_action_menu_; }
    void set_preview_action_menu(bool enabled) noexcept { preview_action_menu_ = enabled; }

    bool preview_pk_shootout() const noexcept { return preview_pk_shootout_; }
    void set_preview_pk_shootout(bool enabled) noexcept { preview_pk_shootout_ = enabled; }

    ClassicPostMatchFlowStep post_match_flow_step() const noexcept { return post_match_flow_step_; }
    void reset_post_match_flow_step() noexcept { post_match_flow_step_ = ClassicPostMatchFlowStep::result_summary; }
    void clear_bench_sub_toast() noexcept {
        sub_toast_text_.clear();
        sub_toast_is_error_ = false;
    }

    struct ClassicTacticsSwapActionResult {
        bool applied = false;
        std::uint8_t slot_a = 0u;
        std::uint8_t slot_b = 0u;
        std::uint8_t player_a_type = 0u;
        std::uint8_t player_b_type = 0u;
        std::wstring toast_text{};
        std::string error_text{};
    };

    ClassicTacticsSwapActionResult apply_classic_outfield_slot_swap(
        MatchRuntimeState& state,
        std::uint8_t slot_a,
        std::uint8_t slot_b,
        ClassicLanguage lang,
        ClassicAudioMixer& mixer,
        const ClassicNameBankOverride* name_overrides = nullptr,
        ClassicHostAudioEngine* host_audio = nullptr) {
        ClassicTacticsSwapActionResult res{};
        res.slot_a = slot_a;
        res.slot_b = slot_b;
        const bool rtl = is_classic_rtl(lang);
        try {
            const auto swapped = swap_classic_active_outfield_slots(
                state.session.current.field, slot_a, slot_b, false);
            state.session.current.field = swapped;
            res.applied = true;
            res.player_a_type = swapped.roster[slot_a].type;
            res.player_b_type = swapped.roster[slot_b].type;
            (void)name_overrides;
            const std::wstring pair =
                L"#" + std::to_wstring(static_cast<unsigned>(slot_a)) +
                L" <-> #" + std::to_wstring(static_cast<unsigned>(slot_b));
            switch (lang) {
            case ClassicLanguage::arabic:
                res.toast_text = L"\u062A\u0645 \u062A\u0628\u062F\u064A\u0644 \u202A" + pair + L"\u202C";
                break;
            case ClassicLanguage::japanese:
                res.toast_text = L"\u30DD\u30B8\u30B7\u30E7\u30F3\u4EA4\u4EE3: " + pair;
                break;
            case ClassicLanguage::english:
            default:
                res.toast_text = L"Swapped " + pair;
                break;
            }
            (void)rtl;
            sub_toast_text_ = res.toast_text;
            sub_toast_is_error_ = false;
            trigger_action_toast(ClassicEventToastKind::sub_confirmed, res.toast_text);
            ClassicAudioEventRouter::play_menu_confirm(mixer, host_audio);
        } catch (const std::exception& err) {
            res.applied = false;
            res.error_text = err.what();
            res.toast_text = std::wstring(extras_pick(
                lang,
                L"Swap Blocked \u00B7 Invalid Slot",
                L"\u062A\u0639\u0630\u0631 \u0627\u0644\u062A\u0628\u062F\u064A\u0644 \u00B7 \u062E\u0627\u0646\u0629 \u063A\u064A\u0631 \u0635\u0627\u0644\u062D\u0629",
                L"\u5165\u66FF\u4E0D\u53EF \u00B7 \u7121\u52B9\u306A\u30B9\u30ED\u30C3\u30C8"));
            sub_toast_text_ = res.toast_text;
            sub_toast_is_error_ = true;
            trigger_action_toast(ClassicEventToastKind::sub_confirmed, res.toast_text);
            ClassicAudioEventRouter::play_menu_cancel(mixer, host_audio);
        }
        return res;
    }

    ClassicBenchSubActionResult apply_classic_bench_substitution(
        MatchRuntimeState& state,
        ClassicBenchState& bench,
        std::uint8_t active_slot,
        std::size_t bench_index,
        ClassicLanguage lang,
        ClassicAudioMixer& mixer,
        const ClassicNameBankOverride* name_overrides = nullptr) {
        ClassicBenchSubActionResult res{};
        const auto rtl_wrap = [lang](std::wstring txt) -> std::wstring {
            return is_classic_rtl(lang) ? (L"\u202A" + txt + L"\u202C") : txt;
        };
        const std::uint8_t rem_before = (bench.max_substitutions > bench.substitutions_used)
            ? static_cast<std::uint8_t>(bench.max_substitutions - bench.substitutions_used)
            : std::uint8_t{0u};
        res.subs_remaining = rem_before;

        if (bench.substitutions_used >= bench.max_substitutions) {
            res.blocked_limit = true;
            res.error_text = "Maximum Classic substitutions reached";
            const std::wstring cap_ratio = std::to_wstring(bench.max_substitutions) + L"/" + std::to_wstring(bench.max_substitutions);
            switch (lang) {
            case ClassicLanguage::arabic:
                res.toast_text = L"\u0627\u0644\u062A\u0628\u062F\u064A\u0644 \u0645\u0631\u0641\u0648\u0636 \u00B7 \u0627\u0633\u062A\u0646\u0641\u062F\u062A " + rtl_wrap(cap_ratio);
                break;
            case ClassicLanguage::japanese:
                res.toast_text = L"\u4EA4\u4EE3\u4E0D\u53EF \u00B7 \u4EA4\u4EE3\u67A0\u4E0A\u9650 (" + cap_ratio + L")";
                break;
            case ClassicLanguage::english:
            default:
                res.toast_text = L"Sub Blocked \u00B7 Max " + cap_ratio + L" Used";
                break;
            }
            sub_toast_text_ = res.toast_text;
            sub_toast_is_error_ = true;
            ClassicAudioEventRouter::play_menu_cancel(mixer);
            return res;
        }

        if (bench_index < bench.slots.size()) {
            const auto& candidate = bench.slots[bench_index];
            if (candidate.type != 0u &&
                std::find(bench.subbed_out_types.begin(), bench.subbed_out_types.end(), candidate.type) !=
                    bench.subbed_out_types.end()) {
                res.blocked_subbed = true;
                res.error_text = "Subbed player cannot re-enter Classic match";
                switch (lang) {
                case ClassicLanguage::arabic:
                    res.toast_text = L"\u0644\u0627 \u064A\u0645\u0643\u0646 \u0639\u0648\u062F\u0629 \u0644\u0627\u0639\u0628 \u0645\u0633\u062A\u0628\u062F\u0644";
                    break;
                case ClassicLanguage::japanese:
                    res.toast_text = L"\u4EA4\u4EE3\u9000\u5834\u9078\u624B\u306F\u518D\u51FA\u5834\u4E0D\u53EF";
                    break;
                case ClassicLanguage::english:
                default:
                    res.toast_text = L"Sub Blocked \u00B7 Cannot Re-Enter";
                    break;
                }
                sub_toast_text_ = res.toast_text;
                sub_toast_is_error_ = true;
                ClassicAudioEventRouter::play_menu_cancel(mixer);
                return res;
            }
        }

        try {
            const auto sub = substitute_classic_bench_player(
                state.session.current.field, bench, active_slot, bench_index);
            state.session.current.field = sub.field;
            bench = sub.bench;
            if (state.session.campaign && state.session.campaign->reserves) {
                for (std::size_t i = 0u; i < kClassicBenchSlotCount; ++i) {
                    auto& rslot = (*state.session.campaign->reserves)[i];
                    rslot.type = bench.slots[i].type;
                    rslot.level = bench.slots[i].level;
                    rslot.stamina = bench.slots[i].stamina;
                }
            }
            res.applied = true;
            res.incoming_type = sub.incoming_type;
            res.subs_remaining = (bench.max_substitutions > bench.substitutions_used)
                ? static_cast<std::uint8_t>(bench.max_substitutions - bench.substitutions_used)
                : std::uint8_t{0u};
            const auto pname = classic_player_type_name(sub.incoming_type, lang, name_overrides);
            const std::wstring ratio = std::to_wstring(res.subs_remaining) + L"/" + std::to_wstring(bench.max_substitutions);
            switch (lang) {
            case ClassicLanguage::arabic:
                res.toast_text = L"\u062A\u0645 \u0627\u0644\u062A\u0628\u062F\u064A\u0644 (" + pname + L") \u00B7 \u0627\u0644\u0645\u062A\u0628\u0642\u064A: " + rtl_wrap(ratio);
                break;
            case ClassicLanguage::japanese:
                res.toast_text = L"\u4EA4\u4EE3\u5B8C\u4E86 (" + pname + L") \u00B7 \u6B8B\u308A\u67A0: " + ratio;
                break;
            case ClassicLanguage::english:
            default:
                res.toast_text = L"Sub Applied (" + pname + L") \u00B7 Subs Left: " + ratio;
                break;
            }
            sub_toast_text_ = res.toast_text;
            sub_toast_is_error_ = false;
            notify_sub_confirmed(res.subs_remaining, bench.max_substitutions, lang);
            ClassicAudioEventRouter::play_menu_confirm(mixer);
        } catch (const std::exception& err) {
            res.error_text = err.what();
            switch (lang) {
            case ClassicLanguage::arabic:
                res.toast_text = L"\u0627\u0644\u062A\u0628\u062F\u064A\u0644 \u0645\u0631\u0641\u0648\u0636 \u00B7 \u062E\u0627\u0646\u0629 \u063A\u064A\u0631 \u0645\u062A\u0627\u062D\u0629";
                break;
            case ClassicLanguage::japanese:
                res.toast_text = L"\u4EA4\u4EE3\u4E0D\u53EF \u00B7 \u5BFE\u8C61\u67A0\u304C\u7121\u52B9\u3067\u3059";
                break;
            case ClassicLanguage::english:
            default:
                res.toast_text = L"Sub Blocked \u00B7 Invalid Slot";
                break;
            }
            sub_toast_text_ = res.toast_text;
            sub_toast_is_error_ = true;
            ClassicAudioEventRouter::play_menu_cancel(mixer);
        }
        return res;
    }

    ClassicPostMatchStepOutcome step_post_match_result_flow(
        MatchRuntimeState& in_out_state,
        const MatchContent& content,
        const std::optional<ClassicOriginalPasswordContent>& password_content,
        agy::DifficultyProfileId difficulty_id,
        const std::optional<std::filesystem::path>& save_dir,
        std::optional<ClassicResultRoute> result_route,
        ClassicAudioMixer& mixer) {
        ClassicPostMatchStepOutcome out{};
        if (post_match_flow_step_ == ClassicPostMatchFlowStep::result_summary) {
            post_match_flow_step_ = ClassicPostMatchFlowStep::xp_levelup;
            out.handled = true;
            out.show_xp_card = true;
            ClassicAudioEventRouter::play_menu_confirm(mixer);
            return out;
        }
        const bool was_ending = in_out_state.session.lifecycle &&
            in_out_state.session.lifecycle->stage == ClassicMatchLifecycleStage::ending;
        if (campaign_loop_.advance_from_post_match(
                in_out_state, content, password_content, difficulty_id, save_dir, result_route)) {
            post_match_flow_step_ = ClassicPostMatchFlowStep::result_summary;
            clear_bench_sub_toast();
            out.handled = true;
            out.advanced_to_next_stage = true;
            out.campaign_completed = was_ending || campaign_loop_.progress().campaign.completed;
            emit_host_feedback_audio(mixer, ClassicHostFeedbackCue::whistle_kickoff);
            ClassicAudioEventRouter::play_menu_confirm(mixer);
            return out;
        }
        if (was_ending || campaign_loop_.progress().campaign.completed) {
            post_match_flow_step_ = ClassicPostMatchFlowStep::completed_or_advanced;
            out.handled = true;
            out.campaign_completed = true;
            ClassicAudioEventRouter::play_menu_confirm(mixer);
        }
        return out;
    }

    ClassicHalftimeBriefingView build_halftime_briefing_view(
        const MatchRuntimeState& state,
        const ClassicMatchFlowState& flow,
        ClassicLanguage lang,
        const ClassicNameBankOverride* name_overrides = nullptr,
        bool force_active = false) const {
        ClassicHalftimeBriefingView out{};
        const auto& session = state.session;
        const bool in_interval =
            flow.stage == ClassicMatchFlowStage::interval ||
            (session.phase >= FieldSessionPhase::observed_period_display &&
             session.phase <= FieldSessionPhase::observed_interval_restart);
        if (!in_interval && !force_active) {
            return out;
        }
        const bool rtl = is_classic_rtl(lang);
        const auto rtl_wrap = [rtl](std::wstring txt) -> std::wstring {
            return rtl ? (L"\u202A" + txt + L"\u202C") : txt;
        };
        out.active = true;
        out.right_to_left = rtl;
        out.title = std::wstring(classic_banner_text(ClassicBannerKind::halftime, lang));

        std::uint32_t sum_stam = 0u;
        std::uint16_t min_stam = 0xFFFFu;
        std::uint8_t min_slot = 0u;
        std::uint8_t low_count = 0u;
        const auto& roster = session.current.field.roster;
        for (std::uint8_t i = 0u; i < 11u; ++i) {
            std::uint16_t s = roster[i].stamina;
            if (preview_low_guts_ && i == 10u && s >= 160u) {
                s = 64u;
            }
            sum_stam += s;
            if (s < min_stam) {
                min_stam = s;
                min_slot = i;
            }
            if (s < 160u) {
                ++low_count;
            }
        }
        out.avg_stamina = static_cast<std::uint16_t>(sum_stam / 11u);
        out.min_stamina = (min_stam == 0xFFFFu) ? std::uint16_t{0u} : min_stam;
        out.most_fatigued_slot = min_slot;
        out.low_guts_count = low_count;
        out.recovery_bonus_pct = static_cast<std::int16_t>(difficulty().modifiers.halftime_recovery_bonus_bps / 100);

        if (out.recovery_bonus_pct > 0) {
            const std::wstring pct_txt = L"+" + std::to_wstring(out.recovery_bonus_pct) + L"%";
            const std::wstring avg_txt = std::to_wstring(out.avg_stamina);
            switch (lang) {
            case ClassicLanguage::arabic:
                out.recovery_pill = L"\u0627\u0633\u062A\u0634\u0641\u0627\u0621 " + rtl_wrap(pct_txt) +
                    L" \u00B7 \u0645\u062A\u0648\u0633\u0637: " + rtl_wrap(avg_txt);
                break;
            case ClassicLanguage::japanese:
                out.recovery_pill = L"\u5F8C\u534A\u56DE\u5FA9 " + pct_txt + L" \u00B7 \u5E73\u5747: " + avg_txt;
                break;
            case ClassicLanguage::english:
            default:
                out.recovery_pill = L"HT Rest " + pct_txt + L"  \u00B7  Avg Guts: " + avg_txt;
                break;
            }
        } else {
            const std::wstring avg_txt = std::to_wstring(out.avg_stamina);
            switch (lang) {
            case ClassicLanguage::arabic:
                out.recovery_pill = L"\u0627\u0633\u062A\u0631\u0627\u062D\u0629 \u0627\u0644\u0634\u0648\u0637 \u00B7 \u0645\u062A\u0648\u0633\u0637: " + rtl_wrap(avg_txt);
                break;
            case ClassicLanguage::japanese:
                out.recovery_pill = L"\u30CF\u30FC\u30D5\u30BF\u30A4\u30E0 \u00B7 \u5E73\u5747\u30AC\u30C3\u30C4: " + avg_txt;
                break;
            case ClassicLanguage::english:
            default:
                out.recovery_pill = L"HT Rest  \u00B7  Avg Guts: " + avg_txt;
                break;
            }
        }

        if (out.low_guts_count > 0u) {
            out.has_fatigue_alert = true;
            const std::uint8_t ptype = roster[min_slot].type;
            const std::wstring pname = ptype != 0u
                ? classic_player_type_name(ptype, lang, name_overrides)
                : classic_player_slot_text(min_slot, lang);
            const std::wstring entry = classic_roster_entry_text(min_slot, pname, lang);
            const std::wstring cnt_txt = std::to_wstring(out.low_guts_count);
            const std::wstring min_txt = std::to_wstring(out.min_stamina);
            switch (lang) {
            case ClassicLanguage::arabic:
                out.fatigue_alert_line = L"\u062A\u0646\u0628\u064A\u0647 \u0625\u0631\u0647\u0627\u0642 [" + rtl_wrap(cnt_txt) +
                    L"] \u00B7 \u0627\u0644\u0644\u0627\u0639\u0628 " + entry + L" \u00B7 \u0627\u0644\u0644\u064A\u0627\u0642\u0629 " + rtl_wrap(min_txt);
                break;
            case ClassicLanguage::japanese:
                out.fatigue_alert_line = L"\u75B2\u52B4\u8B66\u544A (" + cnt_txt +
                    L"\u540D): " + entry + L" (\u30AC\u30C3\u30C4 " + min_txt + L")";
                break;
            case ClassicLanguage::english:
            default:
                out.fatigue_alert_line = L"Fatigue Alert (" + cnt_txt + L"): " + entry + L" (" + min_txt + L" Guts)";
                break;
            }
        } else {
            out.has_fatigue_alert = false;
            const std::wstring min_txt = std::to_wstring(out.min_stamina);
            switch (lang) {
            case ClassicLanguage::arabic:
                out.fatigue_alert_line = L"\u0627\u0644\u0641\u0631\u064A\u0642 \u062C\u0627\u0647\u0632 \u00B7 \u0623\u062F\u0646\u0649 \u0644\u064A\u0627\u0642\u0629: " + rtl_wrap(min_txt);
                break;
            case ClassicLanguage::japanese:
                out.fatigue_alert_line = L"\u30B9\u30BF\u30E1\u30F3\u826F\u597D \u00B7 \u6700\u4F4E\u30AC\u30C3\u30C4: " + min_txt;
                break;
            case ClassicLanguage::english:
            default:
                out.fatigue_alert_line = L"Squad Fit  \u00B7  Min Starter Guts: " + min_txt;
                break;
            }
        }

        out.coach_hint = std::wstring(extras_pick(
            lang,
            L"T: Open Subs/Tactics  \u00B7  Z/Enter/A: Start 2nd Half",
            L"T: \u0641\u062A\u062D \u0627\u0644\u062A\u0628\u062F\u064A\u0644\u0627\u062A/\u0627\u0644\u062A\u0643\u062A\u064A\u0643  \u00B7  Z/Enter/A: \u0628\u062F\u0621 \u0627\u0644\u0634\u0648\u0637 \u0627\u0644\u062B\u0627\u0646\u064A",
            L"T: \u4EA4\u4EE3\u30FB\u4F5C\u6226\u3092\u958B\u304F  \u00B7  Z/Enter/A: \u5F8C\u534A\u30AD\u30C3\u30AF\u30AA\u30D5"));
        return out;
    }

    static ClassicHostAudioSelection select_classic_host_bgm_cue(
        const MatchRuntimeState& state,
        const ClassicMatchFlowState& flow,
        bool story_active,
        bool intro_active,
        bool cutscene_preview,
        bool urgent_clock_override) noexcept {
        ClassicHostAudioSelection out{};
        const auto& session = state.session;
        if (session.phase == FieldSessionPhase::goal_celebration_pending) {
            out.state = ClassicAudioCueState::bgm_victory;
            out.bgm_cue = ClassicAudioCue::victory_result_bgm;
            return out;
        }
        if (story_active || intro_active || cutscene_preview) {
            out.state = ClassicAudioCueState::bgm_story;
            out.bgm_cue = ClassicAudioCue::pre_match_briefing;
            return out;
        }
        if (flow.stage == ClassicMatchFlowStage::finished ||
            session.phase == FieldSessionPhase::match_result_pending) {
            const bool winning = !session.score || session.score->left_goals >= session.score->right_goals;
            out.state = winning ? ClassicAudioCueState::bgm_victory : ClassicAudioCueState::bgm_defeat;
            out.bgm_cue = winning ? ClassicAudioCue::victory_result_bgm : ClassicAudioCue::defeat_result_bgm;
            return out;
        }
        if (flow.stage == ClassicMatchFlowStage::penalties || session.original_penalty.has_value()) {
            out.state = ClassicAudioCueState::bgm_shootout;
            out.bgm_cue = ClassicAudioCue::penalty_shootout_bgm;
            return out;
        }
        if (session.special_move_context.has_value() ||
            session.phase == FieldSessionPhase::keeper_presentation_pending) {
            out.state = ClassicAudioCueState::sfx_special;
            out.bgm_cue = ClassicAudioCue::special_duel_bgm;
            out.one_shot_sfx = ClassicAudioCue::special_shot_charge;
            return out;
        }
        if (flow.stage == ClassicMatchFlowStage::interval ||
            session.phase == FieldSessionPhase::restart_tactics ||
            session.phase == FieldSessionPhase::period_end ||
            (session.phase >= FieldSessionPhase::observed_period_display &&
             session.phase <= FieldSessionPhase::observed_interval_restart)) {
            out.state = ClassicAudioCueState::bgm_halftime;
            out.bgm_cue = ClassicAudioCue::halftime_tactics_bgm;
            return out;
        }
        const std::uint8_t p_raw = (session.lifecycle && session.lifecycle->period27)
            ? *session.lifecycle->period27
            : static_cast<std::uint8_t>(flow.period);
        const bool second_half_or_et = (p_raw >= 1u) ||
            (flow.period == ClassicMatchPeriod::second_half ||
             flow.period == ClassicMatchPeriod::extra_first_half ||
             flow.period == ClassicMatchPeriod::extra_second_half);
        const std::uint16_t rem = urgent_clock_override
            ? std::min<std::uint16_t>(session.current.clock.remaining, 12u)
            : session.current.clock.remaining;
        const bool final_30s = (rem > 0u && rem <= 30u) || urgent_clock_override;
        const bool trailing_late = second_half_or_et &&
            session.score && (session.score->left_goals < session.score->right_goals) &&
            (rem <= 90u) && (flow.stage == ClassicMatchFlowStage::playing || rem > 0u);
        if (final_30s || trailing_late) {
            out.state = ClassicAudioCueState::bgm_tension;
            out.bgm_cue = ClassicAudioCue::penalty_area_tension_bgm;
            return out;
        }
        out.state = ClassicAudioCueState::bgm_match;
        out.bgm_cue = (session.current.field.side == 0u)
            ? ClassicAudioCue::home_possession_bgm
            : ClassicAudioCue::away_possession_bgm;
        return out;
    }

    ClassicHostAudioSelection select_classic_host_bgm_cue(
        const MatchRuntimeState& state,
        const ClassicMatchFlowState& flow,
        bool story_active) const noexcept {
        return select_classic_host_bgm_cue(
            state, flow, story_active,
            campaign_loop_.intro_active(),
            preview_story_cutscene_,
            preview_urgent_clock_);
    }

    ClassicHostAudioSelection sync_host_audio_state(
        const MatchRuntimeState& state,
        const ClassicMatchFlowState& flow,
        bool story_active,
        const std::optional<PassOutcome>& pass_outcome,
        ClassicAudioMixer& mixer) {
        const auto sel = select_classic_host_bgm_cue(state, flow, story_active);
        if (mixer.current_bgm() != sel.bgm_cue) {
            mixer.play_bgm(sel.bgm_cue, 250u);
        }
        if (sel.one_shot_sfx && last_host_audio_state_ != sel.state) {
            mixer.play_sfx(*sel.one_shot_sfx, 0.0f, 1.0f);
        }
        if (last_host_audio_state_ == ClassicAudioCueState::sfx_special &&
            sel.state != ClassicAudioCueState::sfx_special &&
            state.session.shot_flight.has_value()) {
            mixer.play_sfx(ClassicAudioCue::special_shot_roar, 0.0f, 1.0f);
        }
        last_host_audio_state_ = sel.state;

        if (state.session.score) {
            const auto hg = state.session.score->left_goals;
            const auto ag = state.session.score->right_goals;
            if ((last_audio_home_goals_ && hg > *last_audio_home_goals_) ||
                (last_audio_away_goals_ && ag > *last_audio_away_goals_)) {
                mixer.play_sfx(ClassicAudioCue::crowd_goal_cheer);
            }
            last_audio_home_goals_ = hg;
            last_audio_away_goals_ = ag;
        }
        const bool in_shot_flight = state.session.shot_flight.has_value();
        if (in_shot_flight && !was_audio_shot_flight_) {
            mixer.play_sfx(ClassicAudioCue::ball_kick_shot);
        }
        was_audio_shot_flight_ = in_shot_flight;

        if (last_audio_phase_ != state.session.phase) {
            last_audio_phase_ = state.session.phase;
            if (state.session.phase == FieldSessionPhase::goal_celebration_pending) {
                mixer.play_sfx(ClassicAudioCue::crowd_goal_cheer);
            } else if (state.session.phase == FieldSessionPhase::period_end ||
                       state.session.phase == FieldSessionPhase::match_result_pending) {
                mixer.play_sfx(ClassicAudioCue::referee_whistle_long);
            } else if (state.session.phase == FieldSessionPhase::goal_kickoff_pending ||
                       state.session.phase == FieldSessionPhase::restart_action_poll) {
                mixer.play_sfx(ClassicAudioCue::referee_whistle_short);
            } else if (state.session.phase == FieldSessionPhase::keeper_possession) {
                mixer.play_sfx(ClassicAudioCue::keeper_catch);
            } else if (state.session.phase == FieldSessionPhase::keeper_punch_recovery) {
                mixer.play_sfx(ClassicAudioCue::keeper_punch);
            }
        }
        if (pass_outcome && last_audio_pass_seq_ != state.last_sequence) {
            last_audio_pass_seq_ = state.last_sequence;
            mixer.play_sfx(pass_outcome->kind == PassOutcomeKind::intercepted
                ? ClassicAudioCue::tackle_impact
                : ClassicAudioCue::ball_kick_pass);
        }
        return sel;
    }

    bool event_toast_active() const noexcept { return toast_ttl_frames_ > 0u && !toast_custom_label_.empty(); }
    bool render_check_active() const noexcept { return render_check_active_; }
    void set_render_check_active(bool enabled) noexcept { render_check_active_ = enabled; }

    void trigger_action_toast(ClassicEventToastKind kind, std::wstring label, std::uint16_t ttl_frames = 150u) {
        toast_kind_ = kind;
        toast_custom_label_ = std::move(label);
        toast_ttl_frames_ = toast_custom_label_.empty() ? std::uint16_t{0u} : ttl_frames;
    }

    void tick_event_toast() noexcept {
        if (toast_ttl_frames_ > 0u) {
            --toast_ttl_frames_;
            if (toast_ttl_frames_ == 0u) {
                toast_kind_ = ClassicEventToastKind::none;
                toast_custom_label_.clear();
            }
        }
    }

    void notify_shader_switched(ClassicLanguage lang) {
        const auto sname = shader_label(lang);
        std::wstring msg;
        switch (lang) {
        case ClassicLanguage::arabic:
            msg = L"\u0627\u0644\u0645\u0638\u0647\u0631: " + sname;
            break;
        case ClassicLanguage::japanese:
            msg = L"\u63CF\u753B: " + sname;
            break;
        case ClassicLanguage::english:
        default:
            msg = L"Shader: " + sname;
            break;
        }
        trigger_action_toast(ClassicEventToastKind::shader_switched, std::move(msg));
    }

    void notify_audio_toggled(bool muted, ClassicLanguage lang) {
        std::wstring msg(muted
            ? extras_pick(
                lang,
                L"Audio: Muted (M)",
                L"\u0627\u0644\u0635\u0648\u062A: \u0645\u0643\u062A\u0648\u0645 (M)",
                L"\u30B5\u30A6\u30F3\u30C9: \u6D88\u97F3 (M)")
            : extras_pick(
                lang,
                L"Audio: On (M)",
                L"\u0627\u0644\u0635\u0648\u062A: \u0645\u0641\u0639\u0651\u0644 (M)",
                L"\u30B5\u30A6\u30F3\u30C9: ON (M)"));
        trigger_action_toast(ClassicEventToastKind::audio_toggled, std::move(msg));
    }

    void notify_quick_saved(std::size_t slot_index, ClassicLanguage lang) {
        const std::wstring s_num = std::to_wstring(slot_index + 1u);
        std::wstring msg;
        switch (lang) {
        case ClassicLanguage::arabic:
            msg = L"\u062A\u0645 \u0627\u0644\u062D\u0641\u0638 \u0627\u0644\u0633\u0631\u064A\u0639 \u00B7 \u0627\u0644\u062E\u0627\u0646\u0629 \u202A" + s_num + L"\u202C";
            break;
        case ClassicLanguage::japanese:
            msg = L"\u30AF\u30A4\u30C3\u30AF\u4FDD\u5B58: \u30B9\u30ED\u30C3\u30C8 " + s_num;
            break;
        case ClassicLanguage::english:
        default:
            msg = L"Quick-Saved Slot " + s_num;
            break;
        }
        trigger_action_toast(ClassicEventToastKind::quick_saved, std::move(msg));
    }

    void notify_tactics_formation_updated(std::uint8_t formation,
                                          std::uint8_t defense_tactic,
                                          ClassicLanguage lang) {
        const bool rtl = is_classic_rtl(lang);
        const std::wstring fcode_raw(classic_formation_code_label(formation));
        const std::wstring fcode = rtl ? (L"\u202A" + fcode_raw + L"\u202C") : fcode_raw;
        std::wstring dname;
        switch (defense_tactic % 3u) {
        case 1u:
            dname = std::wstring(extras_pick(lang, L"Press", L"\u0636\u063A\u0637", L"\u30D7\u30EC\u30B9"));
            break;
        case 2u:
            dname = std::wstring(extras_pick(lang, L"Zone", L"\u0645\u0646\u0637\u0642\u0629", L"\u30BE\u30FC\u30F3"));
            break;
        case 0u:
        default:
            dname = std::wstring(extras_pick(lang, L"Man-Mark", L"\u0631\u0642\u0627\u0628\u0629", L"\u30DE\u30F3\u30DE\u30FC\u30AF"));
            break;
        }
        std::wstring msg;
        switch (lang) {
        case ClassicLanguage::arabic:
            msg = L"\u0627\u0644\u062E\u0637\u0629 " + fcode + L" \u00B7 " + dname;
            break;
        case ClassicLanguage::japanese:
            msg = L"\u6226\u8853 " + fcode + L" \u00B7 " + dname;
            break;
        case ClassicLanguage::english:
        default:
            msg = L"Tactics " + fcode + L" \u00B7 " + dname;
            break;
        }
        trigger_action_toast(ClassicEventToastKind::sub_confirmed, std::move(msg));
    }

    void notify_tactics_confirmed(ClassicLanguage lang) {
        std::wstring msg(extras_pick(
            lang,
            L"Tactics Confirmed",
            L"\u062A\u0645 \u062A\u0623\u0643\u064A\u062F \u0627\u0644\u062A\u0643\u062A\u064A\u0643",
            L"\u6226\u8853\u3092\u78BA\u5B9A\u3057\u307E\u3057\u305F"));
        trigger_action_toast(ClassicEventToastKind::sub_confirmed, std::move(msg));
    }

    static std::wstring keybind_feedback_message(
        ClassicKeybindFeedbackKind kind,
        std::uint16_t code,
        ClassicLanguage lang) {
        switch (kind) {
        case ClassicKeybindFeedbackKind::rebound_ok: {
            const std::wstring kname = ClassicKeybindHelpOverlay::format_physical_key_name(code, lang);
            switch (lang) {
            case ClassicLanguage::arabic:
                return L"\u062A\u0645 \u0627\u0644\u062A\u0639\u064A\u064A\u0646 \u2190 " + kname;
            case ClassicLanguage::japanese:
                return L"\u5909\u66F4\u5B8C\u4E86: " + kname;
            case ClassicLanguage::english:
            default:
                return L"Rebound to " + kname;
            }
        }
        case ClassicKeybindFeedbackKind::reset_ok:
            return std::wstring(extras_pick(
                lang,
                L"Restored default keybinds",
                L"\u062A\u0645\u062A \u0627\u0633\u062A\u0639\u0627\u062F\u0629 \u0627\u0644\u0623\u0632\u0631\u0627\u0631 \u0627\u0644\u0627\u0641\u062A\u0631\u0627\u0636\u064A\u0629",
                L"\u521D\u671F\u30AD\u30FC\u8A2D\u5B9A\u306B\u623B\u3057\u307E\u3057\u305F"));
        case ClassicKeybindFeedbackKind::rejected_reserved:
            return std::wstring(extras_pick(
                lang,
                L"Reserved key cannot be bound (F1-F12, Arrows, Enter, Esc, Del)",
                L"\u0645\u0641\u062A\u0627\u062D \u0645\u062D\u062C\u0648\u0632 \u0644\u0627 \u064A\u0645\u0643\u0646 \u062A\u0639\u064A\u064A\u0646\u0647",
                L"\u4E88\u7D04\u30AD\u30FC\u306F\u5272\u308A\u5F53\u3066\u3067\u304D\u307E\u305B\u3093"));
        case ClassicKeybindFeedbackKind::rejected_duplicate:
            return std::wstring(extras_pick(
                lang,
                L"Key already assigned to another action",
                L"\u0647\u0630\u0627 \u0627\u0644\u0645\u0641\u062A\u0627\u062D \u0645\u0639\u064A\u0651\u0646 \u0628\u0627\u0644\u0641\u0639\u0644 \u0644\u0625\u062C\u0631\u0627\u0621 \u0622\u062E\u0631",
                L"\u3053\u306E\u30AD\u30FC\u306F\u4ED6\u306E\u64CD\u4F5C\u306B\u4F7F\u7528\u4E2D\u3067\u3059"));
        case ClassicKeybindFeedbackKind::rejected_malformed_json:
            return std::wstring(extras_pick(
                lang,
                L"Malformed keybinds.json \u2014 rolled back",
                L"\u0645\u0644\u0641 \u0627\u0644\u0623\u0632\u0631\u0627\u0631 \u063A\u064A\u0631 \u0635\u0627\u0644\u062D \u00B7 \u062A\u0645 \u0627\u0644\u062A\u0631\u0627\u062C\u0639",
                L"keybinds.json \u304C\u4E0D\u6B63\u306E\u305F\u3081\u5143\u306B\u623B\u3057\u307E\u3057\u305F"));
        case ClassicKeybindFeedbackKind::rejected_invalid_update:
        default:
            return std::wstring(extras_pick(
                lang,
                L"Invalid keybind update \u2014 rolled back",
                L"\u062A\u062D\u062F\u064A\u062B \u063A\u064A\u0631 \u0635\u0627\u0644\u062D \u00B7 \u062A\u0645 \u0627\u0644\u062A\u0631\u0627\u062C\u0639",
                L"\u7121\u52B9\u306A\u30AD\u30FC\u8A2D\u5B9A\u306E\u305F\u3081\u5143\u306B\u623B\u3057\u307E\u3057\u305F"));
        }
    }

    void notify_keybind_feedback(
        ClassicKeybindFeedbackKind kind,
        std::uint16_t code,
        ClassicLanguage lang) {
        if (kind == ClassicKeybindFeedbackKind::none) {
            return;
        }
        trigger_action_toast(
            ClassicEventToastKind::quick_saved,
            keybind_feedback_message(kind, code, lang));
    }

    bool load_keybinds_json(std::string_view raw, ClassicLanguage lang = ClassicLanguage::english) {
        ClassicHostCustomKeybinds parsed{};
        const auto pstat = ClassicHostCustomKeybinds::parse_json_detailed(raw, parsed);
        if (pstat != ClassicHostCustomKeybinds::KeybindParseStatus::ok) {
            const auto kind = (pstat == ClassicHostCustomKeybinds::KeybindParseStatus::duplicate_slot)
                ? ClassicKeybindFeedbackKind::rejected_duplicate
                : ClassicKeybindFeedbackKind::rejected_malformed_json;
            auto msg = keybind_feedback_message(kind, 0u, lang);
            keybind_help_.set_status_feedback(msg, true, kind);
            trigger_action_toast(ClassicEventToastKind::quick_saved, std::move(msg));
            return false;
        }
        custom_keybinds_ = parsed;
        return true;
    }

    void notify_sub_confirmed(std::uint8_t subs_remaining, std::uint8_t max_subs, ClassicLanguage lang) {
        const std::wstring ratio = std::to_wstring(subs_remaining) + L"/" + std::to_wstring(max_subs);
        std::wstring msg;
        switch (lang) {
        case ClassicLanguage::arabic:
            msg = L"\u062A\u0623\u0643\u064A\u062F \u0627\u0644\u062A\u0628\u062F\u064A\u0644 \u00B7 \u0627\u0644\u0645\u062A\u0628\u0642\u064A \u202A" + ratio + L"\u202C";
            break;
        case ClassicLanguage::japanese:
            msg = L"\u4EA4\u4EE3\u78BA\u5B9A \u00B7 \u6B8B\u308A " + ratio;
            break;
        case ClassicLanguage::english:
        default:
            msg = L"Sub Confirmed \u00B7 Left " + ratio;
            break;
        }
        trigger_action_toast(ClassicEventToastKind::sub_confirmed, std::move(msg));
    }

    void notify_difficulty_cycled(ClassicLanguage lang) {
        std::wstring dname;
        switch (difficulty_.id) {
        case agy::DifficultyProfileId::story:
            dname = std::wstring(extras_pick(lang, L"Story", L"\u0642\u0635\u0629", L"\u30B9\u30C8\u30FC\u30EA\u30FC"));
            break;
        case agy::DifficultyProfileId::hard:
            dname = std::wstring(extras_pick(lang, L"Hard", L"\u0635\u0639\u0628", L"\u30CF\u30FC\u30C9"));
            break;
        case agy::DifficultyProfileId::original:
        default:
            dname = std::wstring(extras_pick(lang, L"Original", L"\u0623\u0635\u0644\u064A", L"\u539F\u4F5C"));
            break;
        }
        std::wstring msg;
        switch (lang) {
        case ClassicLanguage::arabic:
            msg = L"\u0627\u0644\u0635\u0639\u0648\u0628\u0629: " + dname;
            break;
        case ClassicLanguage::japanese:
            msg = L"\u96E3\u6613\u5EA6: " + dname;
            break;
        case ClassicLanguage::english:
        default:
            msg = L"Difficulty: " + dname;
            break;
        }
        trigger_action_toast(ClassicEventToastKind::difficulty_cycled, std::move(msg));
    }

    void notify_replay_speed_changed(std::wstring_view spd_label, ClassicLanguage lang) {
        const bool rtl = is_classic_rtl(lang);
        const std::wstring spd = rtl ? (L"\u202A" + std::wstring(spd_label) + L"\u202C") : std::wstring(spd_label);
        std::wstring msg;
        switch (lang) {
        case ClassicLanguage::arabic:
            msg = L"\u0633\u0631\u0639\u0629 \u0627\u0644\u0625\u0639\u0627\u062F\u0629: " + spd;
            break;
        case ClassicLanguage::japanese:
            msg = L"\u518D\u751F\u901F\u5EA6: " + spd;
            break;
        case ClassicLanguage::english:
        default:
            msg = L"Replay Speed: " + spd;
            break;
        }
        trigger_action_toast(ClassicEventToastKind::replay_speed, std::move(msg));
    }

    void notify_auto_replay_toggled(bool enabled, ClassicLanguage lang) {
        std::wstring msg(enabled
            ? extras_pick(
                lang,
                L"Goal Auto-Replay: On (G)",
                L"\u0627\u0644\u0625\u0639\u0627\u062F\u0629 \u0627\u0644\u062A\u0644\u0642\u0627\u0626\u064A\u0629 \u0644\u0644\u0623\u0647\u062F\u0627\u0641: \u0645\u0641\u0639\u0651\u0644\u0629 (G)",
                L"\u30B4\u30FC\u30EB\u81EA\u52D5\u30EA\u30D7\u30EC\u30A4: ON (G)")
            : extras_pick(
                lang,
                L"Goal Auto-Replay: Off (G)",
                L"\u0627\u0644\u0625\u0639\u0627\u062F\u0629 \u0627\u0644\u062A\u0644\u0642\u0627\u0626\u064A\u0629 \u0644\u0644\u0623\u0647\u062F\u0627\u0641: \u0645\u062A\u0648\u0642\u0641\u0629 (G)",
                L"\u30B4\u30FC\u30EB\u81EA\u52D5\u30EA\u30D7\u30EC\u30A4: OFF (G)"));
        trigger_action_toast(ClassicEventToastKind::replay_speed, std::move(msg));
    }

    void notify_instant_replay_toggled(bool active, ClassicLanguage lang) {
        std::wstring msg(active
            ? extras_pick(
                lang,
                L"Instant Replay: Rewind Active (F8)",
                L"\u0627\u0644\u0625\u0639\u0627\u062F\u0629 \u0627\u0644\u0641\u0648\u0631\u064A\u0629: \u062A\u0631\u0627\u062C\u0639 \u0646\u0634\u0637 (F8)",
                L"\u30A4\u30F3\u30B9\u30BF\u30F3\u30C8\u30EA\u30D7\u30EC\u30A4: \u5DFB\u304D\u623B\u3057\u4E2D (F8)")
            : extras_pick(
                lang,
                L"Instant Replay: Resumed Live (F8)",
                L"\u0627\u0644\u0625\u0639\u0627\u062F\u0629 \u0627\u0644\u0641\u0648\u0631\u064A\u0629: \u0627\u0633\u062A\u0626\u0646\u0627\u0641 \u0627\u0644\u0644\u0639\u0628 (F8)",
                L"\u30A4\u30F3\u30B9\u30BF\u30F3\u30C8\u30EA\u30D7\u30EC\u30A4: \u901A\u5E38\u518D\u958B (F8)"));
        trigger_action_toast(ClassicEventToastKind::replay_speed, std::move(msg));
    }

    void notify_story_auto_toggled(bool enabled, ClassicLanguage lang) {
        std::wstring msg(enabled
            ? extras_pick(
                lang,
                L"Story Auto-Next: On (F4)",
                L"\u062A\u0642\u062F\u0645 \u0627\u0644\u0642\u0635\u0629 \u0627\u0644\u062A\u0644\u0642\u0627\u0626\u064A: \u0645\u0641\u0639\u0651\u0644 (F4)",
                L"\u30B9\u30C8\u30FC\u30EA\u30FC\u81EA\u52D5\u9001\u308A: ON (F4)")
            : extras_pick(
                lang,
                L"Story Auto-Next: Manual (F4)",
                L"\u062A\u0642\u062F\u0645 \u0627\u0644\u0642\u0635\u0629: \u064A\u062F\u0648\u064A (F4)",
                L"\u30B9\u30C8\u30FC\u30EA\u30FC\u81EA\u52D5\u9001\u308A: \u624B\u52D5 (F4)"));
        trigger_action_toast(ClassicEventToastKind::replay_speed, std::move(msg));
    }

    void notify_story_speed_changed(ClassicDialogueSpeedMode mode, ClassicLanguage lang) {
        const std::wstring max_lbl(extras_pick(
            lang, L"MAX", L"\u0641\u0648\u0631\u064A", L"\u6700\u901F"));
        const std::wstring tag = mode == ClassicDialogueSpeedMode::instant
            ? max_lbl
            : mode == ClassicDialogueSpeedMode::fast_2x ? L"2x" : L"1x";
        const std::wstring wtag = (is_classic_rtl(lang) && mode != ClassicDialogueSpeedMode::instant)
            ? (L"\u202A" + tag + L"\u202C") : tag;
        std::wstring msg;
        switch (lang) {
        case ClassicLanguage::arabic:
            msg = L"\u0633\u0631\u0639\u0629 \u0627\u0644\u062D\u0648\u0627\u0631: " + wtag;
            break;
        case ClassicLanguage::japanese:
            msg = L"\u30E1\u30C3\u30BB\u30FC\u30B8\u901F\u5EA6: " + wtag;
            break;
        case ClassicLanguage::english:
        default:
            msg = L"Dialogue Speed: " + wtag;
            break;
        }
        trigger_action_toast(ClassicEventToastKind::replay_speed, std::move(msg));
    }

    enum class PasswordFeedbackKind : std::uint8_t {
        applied_ok = 0u,
        invalid_checksum = 1u,
        incomplete_or_missing_provider = 2u,
        copied_ok = 3u,
        pasted_ok = 4u,
        clipboard_invalid = 5u
    };

    static std::wstring password_feedback_message(
        PasswordFeedbackKind kind,
        std::optional<std::uint8_t> stage0,
        ClassicLanguage lang) {
        const bool rtl = is_classic_rtl(lang);
        switch (kind) {
        case PasswordFeedbackKind::applied_ok: {
            const unsigned stg1 = stage0 ? (static_cast<unsigned>(std::min<std::uint8_t>(*stage0, 33u)) + 1u) : 1u;
            const std::wstring raw = std::to_wstring(stg1);
            const std::wstring wnum = rtl ? (L"\u202A" + raw + L"\u202C") : raw;
            switch (lang) {
            case ClassicLanguage::arabic:
                return L"\u062A\u0645 \u062A\u0637\u0628\u064A\u0642 \u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631 \u00B7 \u0627\u0644\u0645\u0631\u062D\u0644\u0629 " + wnum;
            case ClassicLanguage::japanese:
                return L"\u30D1\u30B9\u30EF\u30FC\u30C9\u9069\u7528 \u00B7 \u30B9\u30C6\u30FC\u30B8 " + wnum;
            case ClassicLanguage::english:
            default:
                return L"Password applied \u00B7 Stage " + wnum;
            }
        }
        case PasswordFeedbackKind::invalid_checksum:
            return std::wstring(extras_pick(
                lang,
                L"Invalid password checksum",
                L"\u062A\u062D\u0642\u0642 \u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631 \u063A\u064A\u0631 \u0635\u0627\u0644\u062D",
                L"\u30D1\u30B9\u30EF\u30FC\u30C9\u306E\u30C1\u30A7\u30C3\u30AF\u30B5\u30E0\u304C\u7121\u52B9\u3067\u3059"));
        case PasswordFeedbackKind::incomplete_or_missing_provider:
            return std::wstring(extras_pick(
                lang,
                L"Enter 18 symbols or load CMJPWD01",
                L"\u0623\u062F\u062E\u0644 \u202A18\u202C \u0631\u0645\u0632\u0627\u064B \u0635\u0627\u0644\u062D\u0627\u064B \u0623\u0648 \u062D\u0645\u0651\u0644 \u0645\u0644\u0641 \u0627\u0644\u062A\u062D\u0642\u0642",
                L"18\u6587\u5B57\u306E\u5165\u529B\u307E\u305F\u306F CMJPWD01 \u304C\u5FC5\u8981\u3067\u3059"));
        case PasswordFeedbackKind::copied_ok:
            return std::wstring(extras_pick(
                lang,
                L"Password copied to clipboard",
                L"\u062A\u0645 \u0646\u0633\u062E \u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631",
                L"\u30D1\u30B9\u30EF\u30FC\u30C9\u3092\u30B3\u30D4\u30FC\u3057\u307E\u3057\u305F"));
        case PasswordFeedbackKind::pasted_ok:
            return std::wstring(extras_pick(
                lang,
                L"Password pasted into slots",
                L"\u062A\u0645 \u0644\u0635\u0642 \u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631",
                L"\u30D1\u30B9\u30EF\u30FC\u30C9\u3092\u8CBC\u308A\u4ED8\u3051\u307E\u3057\u305F"));
        case PasswordFeedbackKind::clipboard_invalid:
        default:
            return std::wstring(extras_pick(
                lang,
                L"Clipboard has no valid password symbols",
                L"\u0627\u0644\u062D\u0627\u0641\u0638\u0629 \u0644\u0627 \u062A\u062D\u062A\u0648\u064A \u0639\u0644\u0649 \u0631\u0645\u0648\u0632 \u0635\u0627\u0644\u062D\u0629",
                L"\u30AF\u30EA\u30C3\u30D7\u30DC\u30FC\u30C9\u306B\u6709\u52B9\u306A\u6587\u5B57\u304C\u3042\u308A\u307E\u305B\u3093"));
        }
    }

    void notify_password_feedback(
        PasswordFeedbackKind kind,
        std::optional<std::uint8_t> stage0,
        ClassicLanguage lang) {
        trigger_action_toast(
            ClassicEventToastKind::quick_saved,
            password_feedback_message(kind, stage0, lang));
    }

    void notify_replay_goal_jump(bool jumped, std::size_t goal_count, ClassicLanguage lang) {
        const bool rtl = is_classic_rtl(lang);
        std::wstring msg;
        if (!jumped || goal_count == 0u) {
            msg = std::wstring(extras_pick(
                lang,
                L"No goal bookmarks in clip",
                L"\u0644\u0627 \u062A\u0648\u062C\u062F \u0639\u0644\u0627\u0645\u0627\u062A \u0623\u0647\u062F\u0627\u0641",
                L"\u30B4\u30FC\u30EB\u30DE\u30FC\u30AB\u30FC\u306A\u3057"));
        } else {
            const std::wstring cnt = rtl
                ? (L"\u202A" + std::to_wstring(goal_count) + L"\u202C")
                : std::to_wstring(goal_count);
            switch (lang) {
            case ClassicLanguage::arabic:
                msg = L"\u0627\u0644\u0627\u0646\u062A\u0642\u0627\u0644 \u0644\u0644\u0647\u062F\u0641 (" + cnt + L")";
                break;
            case ClassicLanguage::japanese:
                msg = L"\u30B4\u30FC\u30EB\u79FB\u52D5 (" + cnt + L")";
                break;
            case ClassicLanguage::english:
            default:
                msg = L"Goal Bookmark (" + cnt + L")";
                break;
            }
        }
        trigger_action_toast(ClassicEventToastKind::replay_speed, std::move(msg));
    }

    void return_to_frontend_title(
        bool& host_paused,
        bool& host_preview_pause,
        ClassicLanguage lang) {
        host_paused = false;
        host_preview_pause = false;
        save_browser_.close();
        keybind_help_.close();
        stats_drawer_.close();
        settings_card_.close();
        set_focus_loss_paused(false);
        enable_frontend_shell(lang);
    }

    ClassicCarrierStatusCard build_carrier_status_card(
        const MatchRuntimeState& state,
        ClassicLanguage lang) const {
        ClassicCarrierStatusCard out{};
        const auto& session = state.session;
        const auto& field = session.current.field;
        const bool has_special = session.special_move_context.has_value();
        if (render_check_active_ && !preview_low_guts_ && field.selected_defenders == 0u && !has_special) {
            return out;
        }
        const bool rtl = is_classic_rtl(lang);
        const auto rtl_wrap = [rtl](std::wstring txt) -> std::wstring {
            return rtl ? (L"\u202A" + txt + L"\u202C") : txt;
        };
        out.active = true;
        out.right_to_left = rtl;

        const auto pid = field.ball_owner < 22u ? field.ball_owner : (field.side < 22u ? field.side : std::uint8_t{0u});
        const auto& p = field.roster[pid];
        const std::uint16_t eff_stam = preview_low_guts_
            ? std::min<std::uint16_t>(p.stamina, std::uint16_t{64u})
            : p.stamina;

        unsigned move_ord = static_cast<unsigned>(p.type % 3u) + 1u;
        std::uint16_t cost = (pid == 0u)
            ? std::uint16_t{180u}
            : static_cast<std::uint16_t>(180u + static_cast<std::uint16_t>((p.type % 3u) * 30u));
        if (has_special && session.special_move_context->menu) {
            const auto& menu = *session.special_move_context->menu;
            if (menu.chooser.cursor > 0u) {
                move_ord = menu.chooser.cursor;
            }
            if (menu.inspection) {
                cost = menu.inspection->raw_cost;
            }
        }
        out.special_cost = cost;
        out.special_affordable = !preview_low_guts_ && (eff_stam >= cost);

        const std::wstring move_name = classic_special_move_label(move_ord, lang);
        const std::wstring cost_txt = rtl_wrap(std::to_wstring(cost));
        switch (lang) {
        case ClassicLanguage::arabic:
            out.move_badge = move_name + L" \u00B7 \u0644\u064A\u0627\u0642\u0629 " + cost_txt + L" \u00B7 " +
                (out.special_affordable ? L"\u062C\u0627\u0647\u0632" : L"\u0645\u0646\u062E\u0641\u0636");
            break;
        case ClassicLanguage::japanese:
            out.move_badge = move_name + L" (" + cost_txt + L") \u00B7 " +
                (out.special_affordable ? L"\u53EF" : L"\u4E0D\u8DB3");
            break;
        case ClassicLanguage::english:
        default:
            out.move_badge = move_name + L" " + cost_txt + L" \u00B7 " +
                (out.special_affordable ? L"READY" : L"LOW GUTS");
            break;
        }

        out.defender_count = field.selected_defenders;
        if (out.defender_count == 0u) {
            out.pressure_badge = std::wstring(extras_pick(
                lang, L"Open Space", L"\u0645\u0633\u0627\u062D\u0629 \u0645\u0641\u062A\u0648\u062D\u0629", L"\u30D5\u30EA\u30FC"));
        } else if (out.defender_count == 1u) {
            switch (lang) {
            case ClassicLanguage::arabic:
                out.pressure_badge = L"\u0645\u0648\u0627\u062C\u0647\u0629 " + rtl_wrap(L"1v1");
                break;
            case ClassicLanguage::japanese:
                out.pressure_badge = L"1\u5BFE1";
                break;
            case ClassicLanguage::english:
            default:
                out.pressure_badge = L"1v1";
                break;
            }
        } else {
            const std::wstring def_txt = rtl_wrap(std::to_wstring(out.defender_count));
            switch (lang) {
            case ClassicLanguage::arabic:
                out.pressure_badge = L"\u0636\u063A\u0637 \u062F\u0641\u0627\u0639\u064A: " + def_txt;
                break;
            case ClassicLanguage::japanese:
                out.pressure_badge = L"\u5BC6\u96C6: \u5B88\u5099 " + def_txt + L"\u4EBA";
                break;
            case ClassicLanguage::english:
            default:
                out.pressure_badge = L"Contested: " + def_txt + L" Defs";
                break;
            }
        }
        return out;
    }

    ClassicEventToastView build_event_toast_view(
        const MatchRuntimeState& state,
        const ClassicMatchFlowState& flow,
        ClassicLanguage lang) const {
        ClassicEventToastView out{};
        const bool rtl = is_classic_rtl(lang);
        out.right_to_left = rtl;
        if (toast_ttl_frames_ > 0u && !toast_custom_label_.empty()) {
            out.active = true;
            out.kind = toast_kind_;
            out.label = toast_custom_label_;
            return out;
        }
        const auto& session = state.session;
        const bool away_stun = session.current.field.keepers[1].stun > 0u ||
            session.phase == FieldSessionPhase::stunned_keeper_pending ||
            session.phase == FieldSessionPhase::stunned_keeper_decided;
        const bool home_stun = session.current.field.keepers[0].stun > 0u;
        const bool punch_rebound = session.phase == FieldSessionPhase::keeper_punch_recovery;
        const bool keeper_caught = session.phase == FieldSessionPhase::keeper_possession ||
            session.phase == FieldSessionPhase::direct_keeper_possession;
        if (away_stun || home_stun) {
            out.active = true;
            out.kind = ClassicEventToastKind::keeper_stun;
            out.label = std::wstring(away_stun
                ? extras_pick(lang, L"GK STUNNED \u00B7 OPEN NET!", L"\u0627\u0644\u062D\u0627\u0631\u0633 \u0645\u0630\u0647\u0648\u0644 \u00B7 \u0627\u0644\u0645\u0631\u0645\u0649 \u0645\u0641\u062A\u0648\u062D!", L"GK\u5439\u304D\u98DB\u3073 \u00B7 \u30C1\u30E3\u30F3\u30B9!")
                : extras_pick(lang, L"HOME GK STUNNED!", L"\u0627\u0631\u062A\u0628\u0627\u0643 \u062D\u0627\u0631\u0633 \u0641\u0631\u064A\u0642\u0643!", L"\u5473\u65B9GK\u30C0\u30A6\u30F3!"));
            return out;
        }
        if (punch_rebound) {
            out.active = true;
            out.kind = ClassicEventToastKind::keeper_stun;
            out.label = std::wstring(extras_pick(
                lang,
                L"REBOUND \u00B7 LOOSE BALL!",
                L"\u0643\u0631\u0629 \u0645\u0631\u062A\u062F\u0629 \u00B7 \u0641\u0631\u0635\u0629 \u062C\u062F\u064A\u062F\u0629!",
                L"\u30D1\u30F3\u30C1\u30F3\u30B0\u306E\u3053\u307C\u308C\u7403!"));
            return out;
        }
        if (keeper_caught) {
            out.active = true;
            out.kind = ClassicEventToastKind::keeper_stun;
            out.label = std::wstring(extras_pick(
                lang,
                L"GK CATCH \u00B7 POSSESSION",
                L"\u062A\u0635\u062F\u064A \u0648\u0627\u0644\u062A\u0642\u0627\u0637 \u0627\u0644\u062D\u0627\u0631\u0633",
                L"GK\u30AD\u30E3\u30C3\u30C1"));
            return out;
        }
        const std::uint8_t p_raw = (session.lifecycle && session.lifecycle->period27)
            ? *session.lifecycle->period27
            : static_cast<std::uint8_t>(flow.period);
        const bool et1 = (p_raw == 2u || flow.period == ClassicMatchPeriod::extra_first_half);
        const bool et2 = (p_raw == 3u || flow.period == ClassicMatchPeriod::extra_second_half);
        if (flow.stage == ClassicMatchFlowStage::playing && (et1 || et2)) {
            out.active = true;
            out.kind = ClassicEventToastKind::extra_time;
            out.label = std::wstring(et2
                ? extras_pick(lang, L"EXTRA TIME 2ND \u00B7 SUDDEN DEATH", L"\u0627\u0644\u0634\u0648\u0637 \u0627\u0644\u0625\u0636\u0627\u0641\u064A \u0627\u0644\u062B\u0627\u0646\u064A \u00B7 \u062D\u0633\u0645", L"\u5EF6\u9577\u5F8C\u534A \u00B7 \u6C7A\u7740")
                : extras_pick(lang, L"EXTRA TIME 1ST HALF", L"\u0627\u0644\u0634\u0648\u0637 \u0627\u0644\u0625\u0636\u0627\u0641\u064A \u0627\u0644\u0623\u0648\u0644", L"\u5EF6\u9577\u524D\u534A"));
            return out;
        }
        if (preview_muted_ && preview_urgent_clock_) {
            out.active = true;
            out.kind = ClassicEventToastKind::audio_toggled;
            out.label = std::wstring(extras_pick(
                lang,
                L"Audio: Muted (M) \u00B7 Shader Ready",
                L"\u0627\u0644\u0635\u0648\u062A: \u0645\u0643\u062A\u0648\u0645 (M) \u00B7 \u0627\u0644\u0645\u0638\u0647\u0631 \u062C\u0627\u0647\u0632",
                L"\u30B5\u30A6\u30F3\u30C9: \u6D88\u97F3 (M) \u00B7 \u63CF\u753B\u6E96\u5099\u5B8C\u4E86"));
            return out;
        }
        return out;
    }

    bool preview_story_cutscene() const noexcept { return preview_story_cutscene_; }
    void set_preview_story_cutscene(bool enabled) noexcept {
        preview_story_cutscene_ = enabled;
        if (!enabled) {
            story_cutscene_page_ = 0u;
        }
    }

    std::size_t story_cutscene_page() const noexcept { return story_cutscene_page_; }
    void set_story_cutscene_page(std::size_t page) noexcept { story_cutscene_page_ = page; }

    std::size_t story_cutscene_page_count(
        const ClassicHostStoryController& story,
        const ClassicMatchFlowState& flow) const noexcept {
        const auto& script = story.script();
        const ClassicStoryScene* chosen_scene = nullptr;
        if (flow.stage == ClassicMatchFlowStage::interval) {
            for (const auto& sc : script.scenes) {
                if (sc.scene_id == "halftime_talk" || sc.scene_id == "starter_halftime") {
                    chosen_scene = &sc;
                    break;
                }
            }
        }
        if (chosen_scene == nullptr && !script.entry_scene_id.empty()) {
            for (const auto& sc : script.scenes) {
                if (sc.scene_id == script.entry_scene_id) {
                    chosen_scene = &sc;
                    break;
                }
            }
        }
        if (chosen_scene == nullptr && !script.scenes.empty()) {
            chosen_scene = &script.scenes.front();
        }
        return chosen_scene != nullptr ? std::max<std::size_t>(chosen_scene->lines.size(), 1u) : std::size_t{1u};
    }

    bool advance_story_cutscene_page(
        const ClassicHostStoryController& story,
        const ClassicMatchFlowState& flow) noexcept {
        const std::size_t total = story_cutscene_page_count(story, flow);
        if (story_cutscene_page_ + 1u < total) {
            ++story_cutscene_page_;
            return true;
        }
        story_cutscene_page_ = 0u;
        preview_story_cutscene_ = false;
        return false;
    }

    void close_story_cutscene() noexcept {
        story_cutscene_page_ = 0u;
        preview_story_cutscene_ = false;
    }

    ClassicTacticsWorkspaceTab tactics_workspace_tab() const noexcept {
        return tactics_workspace_tab_;
    }

    void set_tactics_workspace_tab(ClassicTacticsWorkspaceTab tab) noexcept {
        tactics_workspace_tab_ = tab;
    }

    ClassicTacticsWorkspaceTab step_tactics_workspace_tab(
        int physical_delta,
        ClassicLanguage lang,
        bool is_cycle_key = false) noexcept {
        int eff = physical_delta;
        if (!is_cycle_key && is_classic_rtl(lang)) {
            eff = -physical_delta;
        }
        const int cur = static_cast<int>(tactics_workspace_tab_);
        const int next = ((cur + (eff >= 0 ? 1 : -1)) % 3 + 3) % 3;
        tactics_workspace_tab_ = static_cast<ClassicTacticsWorkspaceTab>(next);
        return tactics_workspace_tab_;
    }

    static constexpr ClassicAudioCue audio_cue_for_host_feedback(ClassicHostFeedbackCue feedback) noexcept {
        switch (feedback) {
        case ClassicHostFeedbackCue::menu_confirm:
            return ClassicAudioCue::menu_confirm;
        case ClassicHostFeedbackCue::menu_cancel:
            return ClassicAudioCue::menu_cancel;
        case ClassicHostFeedbackCue::whistle_kickoff:
            return ClassicAudioCue::referee_whistle_short;
        case ClassicHostFeedbackCue::whistle_halftime:
            return ClassicAudioCue::referee_whistle_long;
        case ClassicHostFeedbackCue::menu_cursor:
        case ClassicHostFeedbackCue::tab_flip:
        default:
            return ClassicAudioCue::menu_cursor;
        }
    }

    static void emit_host_feedback_audio(ClassicAudioMixer& mixer, ClassicHostFeedbackCue feedback) {
        mixer.play_sfx(audio_cue_for_host_feedback(feedback), false);
    }

    ClassicSpecialMoveBannerView build_special_move_banner(
        const MatchRuntimeState& state,
        const MatchContent& content,
        ClassicLanguage lang,
        const ClassicNameBankOverride* name_overrides = nullptr) const {
        ClassicSpecialMoveBannerView out{};
        const bool rtl = is_classic_rtl(lang);
        out.right_to_left = rtl;
        const auto& session = state.session;
        const auto& field = session.current.field;

        const bool has_menu = session.special_move_context && session.special_move_context->menu;
        if (!has_menu && !preview_special_banner_) {
            return out;
        }

        out.active = true;
        if (has_menu) {
            const auto& menu = *session.special_move_context->menu;
            out.actor_slot = menu.actor_slot < 22u ? menu.actor_slot : std::uint8_t{0u};
            const auto& p = field.roster[out.actor_slot];
            out.current_guts = p.stamina;
            out.move_ordinal = menu.chooser.cursor;
            out.move_name = classic_special_move_label(out.move_ordinal, lang);
            out.actor_name = classic_player_type_name(p.type, lang, name_overrides);

            out.portrait.visible = true;
            out.portrait.active = true;
            out.portrait.actor_id = p.type;
            out.portrait.portrait_id = "actor_" + std::to_string(static_cast<unsigned>(p.type));
            out.portrait.expression = "determined";
            out.portrait.team_id = out.actor_slot < 11u ? 0u : 3u;
            out.portrait.away_kit = out.actor_slot >= 11u;
            out.portrait.mirror_horizontal = rtl;

            if (menu.inspection) {
                out.move_cost = menu.inspection->raw_cost;
                out.affordable = menu.inspection->affordable && (menu.stage != SpecialMoveMenuStage::denied);
            } else {
                const bool attack = (menu.name_space == SpecialMoveNamespace::field_attack);
                std::uint8_t raw = 0u;
                if (menu.selected_raw_subtype) {
                    raw = *menu.selected_raw_subtype;
                } else if (menu.chooser.cursor > 0u &&
                           static_cast<std::size_t>(menu.chooser.cursor - 1u) < menu.chooser.special_options.size()) {
                    raw = menu.chooser.special_options[menu.chooser.cursor - 1u];
                }
                const bool ordinary_exempt = (raw == 0u) && (!attack || (menu.action != 0u && menu.action != 3u));
                std::uint16_t looked_cost = 0u;
                if (!ordinary_exempt && content.data) {
                    const auto& table = attack ? content.data->attack : content.data->defense;
                    if (menu.action < table.moves.size() && raw < table.moves[menu.action].size()) {
                        const auto& row = table.moves[menu.action][raw];
                        looked_cost = static_cast<std::uint16_t>(
                            unsigned(row.cost_low) | ((unsigned(row.cost_high_flags) & 3u) << 8u));
                    }
                }
                out.move_cost = looked_cost;
                out.affordable = ordinary_exempt || (out.current_guts >= out.move_cost);
                if (menu.stage == SpecialMoveMenuStage::denied) {
                    out.affordable = false;
                }
            }
            out.is_cutscene_active =
                menu.stage == SpecialMoveMenuStage::normalized ||
                menu.stage == SpecialMoveMenuStage::story_pending ||
                menu.stage == SpecialMoveMenuStage::story_prepared;
        } else {
            out.actor_slot = field.ball_owner < 22u ? field.ball_owner : std::uint8_t{10u};
            const auto& p = field.roster[out.actor_slot];
            out.current_guts = preview_low_guts_ ? std::uint16_t{120u} : p.stamina;
            out.move_ordinal = 1u;
            out.move_name = classic_special_move_label(1u, lang);
            out.actor_name = classic_player_type_name(p.type, lang, name_overrides);
            out.move_cost = 240u;
            out.affordable = (out.current_guts >= out.move_cost);
            out.is_cutscene_active = true;

            out.portrait.visible = true;
            out.portrait.active = true;
            out.portrait.actor_id = p.type;
            out.portrait.portrait_id = "actor_" + std::to_string(static_cast<unsigned>(p.type));
            out.portrait.expression = out.affordable ? "determined" : "strained";
            out.portrait.team_id = out.actor_slot < 11u ? 0u : 3u;
            out.portrait.away_kit = out.actor_slot >= 11u;
            out.portrait.mirror_horizontal = rtl;
        }

        out.after_guts = (out.affordable && out.current_guts >= out.move_cost)
            ? static_cast<std::uint16_t>(out.current_guts - out.move_cost)
            : std::uint16_t{0u};

        const auto fmt_num = [&](unsigned v) -> std::wstring {
            const std::wstring s = std::to_wstring(v);
            return rtl ? (L"\u202A" + s + L"\u202C") : s;
        };
        const std::wstring cost_s = fmt_num(out.move_cost);
        const std::wstring after_s = fmt_num(out.after_guts);
        switch (lang) {
        case ClassicLanguage::arabic:
            out.cost_pill_text = L"\u0627\u0644\u062A\u0643\u0644\u0641\u0629: " + cost_s +
                L" \u0644\u064A\u0627\u0642\u0629 \u2190 \u0627\u0644\u0645\u062A\u0628\u0642\u064A: " + after_s;
            break;
        case ClassicLanguage::japanese:
            out.cost_pill_text = L"\u6D88\u8CBB: " + cost_s + L" \u30AC\u30C3\u30C4 \u2192 \u6B8B\u308A: " + after_s;
            break;
        case ClassicLanguage::english:
        default:
            out.cost_pill_text = L"Cost: " + cost_s + L" Guts \u2192 After: " + after_s;
            break;
        }

        out.dramatic_header = std::wstring(extras_pick(
            lang,
            L"SIGNATURE TECHNIQUE",
            L"\u062A\u0642\u0646\u064A\u0629 \u062E\u0627\u0635\u0629 \u0645\u0645\u064A\u0632\u0629",
            L"\u5FC5\u6BBA\u6280\u30AB\u30C3\u30C8\u30A4\u30F3"));

        out.status_badge = out.affordable
            ? std::wstring(extras_pick(lang, L"READY", L"\u062C\u0627\u0647\u0632", L"\u767A\u52D5\u53EF"))
            : std::wstring(extras_pick(
                lang,
                L"Insufficient Guts",
                L"\u0644\u064A\u0627\u0642\u0629 \u063A\u064A\u0631 \u0643\u0627\u0641\u064A\u0629",
                L"\u30AC\u30C3\u30C4\u4E0D\u8DB3"));

        out.cutscene_strip = out.affordable
            ? std::wstring(extras_pick(
                lang,
                L"Special technique armed \u2014 dramatic cutscene sequence ready!",
                L"\u0627\u0644\u062A\u0642\u0646\u064A\u0629 \u0627\u0644\u062E\u0627\u0635\u0629 \u062C\u0627\u0647\u0632\u0629 \u0644\u0644\u062A\u0646\u0641\u064A\u0630 \u0628\u0643\u0627\u0645\u0644 \u0627\u0644\u0637\u0627\u0642\u0629!",
                L"\u5FC5\u6BBA\u6280\u30AB\u30C3\u30C8\u30A4\u30F3\u6E96\u5099\u5B8C\u4E86 \u2014 \u5168\u529B\u767A\u52D5\uFF01"))
            : std::wstring(extras_pick(
                lang,
                L"Insufficient Guts \u2014 choose Normal Move or conserve stamina.",
                L"\u0627\u0644\u0644\u064A\u0627\u0642\u0629 \u063A\u064A\u0631 \u0643\u0627\u0641\u064A\u0629 \u2014 \u0627\u062E\u062A\u0631 \u0627\u0644\u062D\u0631\u0643\u0629 \u0627\u0644\u0639\u0627\u062F\u064A\u0629 \u0623\u0648 \u062D\u0627\u0641\u0638 \u0639\u0644\u0649 \u0627\u0644\u0644\u064A\u0627\u0642\u0629.",
                L"\u30AC\u30C3\u30C4\u4E0D\u8DB3 \u2014 \u901A\u5E38\u30E0\u30FC\u30D6\u3092\u9078\u3076\u304B\u4F53\u529B\u3092\u6E29\u5B58\u3057\u3066\u304F\u3060\u3055\u3044\u3002"));
        return out;
    }

    ClassicXpProgressionView build_xp_progression_card(
        const MatchRuntimeState& state,
        const ClassicMatchFlowState& flow,
        const MatchContent& content,
        ClassicLanguage lang,
        const ClassicNameBankOverride* name_overrides = nullptr,
        bool force_active = false) const {
        ClassicXpProgressionView out{};
        const bool rtl = is_classic_rtl(lang);
        out.right_to_left = rtl;
        const auto& session = state.session;
        const auto& field = session.current.field;
        const auto* last_result = (session.campaign && session.campaign->last_result)
                                      ? &*session.campaign->last_result
                                      : nullptr;
        const bool post_match_active =
            force_active ||
            flow.stage == ClassicMatchFlowStage::finished ||
            session.phase == FieldSessionPhase::match_result_pending ||
            last_result != nullptr;
        if (!post_match_active && !preview_xp_card_) {
            return out;
        }
        out.active = true;

        std::uint8_t slot_id = (field.ball_owner < 11u) ? field.ball_owner : std::uint8_t{10u};
        if (last_result && !last_result->changed_types.empty()) {
            const std::uint8_t target_type = last_result->changed_types.front();
            for (std::uint8_t i = 0u; i < 11u; ++i) {
                if (field.roster[i].type == target_type) {
                    slot_id = i;
                    break;
                }
            }
        } else if (field.roster[10].type != 0u) {
            slot_id = 10u;
        }
        out.slot_id = slot_id;
        out.player_type = field.roster[slot_id].type;

        std::uint16_t slot_total_xp = 0u;
        std::uint32_t squad_total_xp = 0u;
        if (session.experience) {
            for (std::size_t i = 0u; i < 11u; ++i) {
                squad_total_xp += session.experience->totals[i];
            }
            if (content.data && content.data->experience &&
                out.player_type < content.data->experience->player_mappings.size()) {
                const std::uint8_t mapped = content.data->experience->player_mappings[out.player_type];
                if (mapped < 11u) {
                    slot_total_xp = session.experience->totals[mapped];
                }
            } else {
                slot_total_xp = session.experience->totals[slot_id < 11u ? slot_id : 0u];
            }
        }

        const std::uint8_t roster_lvl = field.roster[slot_id].level;
        bool has_level_up = false;
        if (last_result && !last_result->changed_types.empty()) {
            for (const auto t : last_result->changed_types) {
                if (t == out.player_type) {
                    has_level_up = true;
                    break;
                }
            }
            if (!has_level_up) {
                has_level_up = true;
            }
        }

        const bool use_preview_fallback = preview_xp_card_ && !post_match_active;

        if (use_preview_fallback) {
            out.leveled_up = true;
            out.level_before = std::max<std::uint8_t>(1u, roster_lvl);
            out.level_after = static_cast<std::uint8_t>(std::min<unsigned>(out.level_before + 1u, 63u));
            out.xp_gained = 180u;
            out.xp_total = 465u;
            out.xp_into_level = 65u;
            out.xp_to_next_level = 100u;
            out.progress_pct = 65u;
        } else {
            out.leveled_up = has_level_up;
            out.level_after = roster_lvl;
            out.level_before = (out.leveled_up && roster_lvl > 0u)
                                   ? static_cast<std::uint8_t>(roster_lvl - 1u)
                                   : roster_lvl;
            if (last_result && last_result->awarded_base) {
                out.xp_gained = *last_result->awarded_base;
            } else {
                out.xp_gained = static_cast<std::uint16_t>(std::min<std::uint32_t>(squad_total_xp, 65535u));
            }
            out.xp_total = (slot_total_xp > 0u) ? slot_total_xp : out.xp_gained;

            bool computed_from_curve = false;
            if (content.data && content.data->classic_progression) {
                const auto& thresholds = content.data->classic_progression->levels.thresholds;
                const std::size_t idx = std::min<std::size_t>(out.level_after, 62u);
                const std::uint16_t cur_th = thresholds[idx];
                const std::uint16_t next_th = thresholds[idx + 1u];
                if (next_th > cur_th) {
                    const std::uint16_t span = static_cast<std::uint16_t>(next_th - cur_th);
                    const std::uint16_t into = (out.xp_total > cur_th)
                                                   ? std::min<std::uint16_t>(static_cast<std::uint16_t>(out.xp_total - cur_th), span)
                                                   : std::uint16_t{0u};
                    out.xp_into_level = into;
                    out.xp_to_next_level = span;
                    out.progress_pct = static_cast<std::uint8_t>((static_cast<unsigned>(into) * 100u) / span);
                    computed_from_curve = true;
                }
            }
            if (!computed_from_curve) {
                const std::uint16_t span = 100u;
                const std::uint16_t into = static_cast<std::uint16_t>(out.xp_total % span);
                out.xp_into_level = into;
                out.xp_to_next_level = span;
                out.progress_pct = static_cast<std::uint8_t>(into);
            }
        }

        const auto rtl_wrap = [rtl](const std::wstring& num) -> std::wstring {
            return rtl ? (L"\u202A" + num + L"\u202C") : num;
        };
        const auto pname = classic_player_type_name(out.player_type, lang, name_overrides);
        out.player_label = classic_roster_entry_text(out.slot_id, pname, lang);
        out.header_label = std::wstring(extras_pick(
            lang,
            L"POST-MATCH XP & LEVEL-UP",
            L"\u0627\u0644\u062E\u0628\u0631\u0629 \u0648\u062A\u0631\u0642\u064A\u0629 \u0627\u0644\u0645\u0633\u062A\u0648\u0649",
            L"\u7372\u5F97\u7D4C\u9A13\u5024\u30FB\u30EC\u30D9\u30EB\u30A2\u30C3\u30D7"));

        switch (lang) {
        case ClassicLanguage::arabic:
            out.xp_gained_line =
                L"\u062E\u0628\u0631\u0629 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629: " +
                rtl_wrap(L"+" + std::to_wstring(out.xp_gained)) +
                L"  (\u0627\u0644\u0625\u062C\u0645\u0627\u0644\u064A " +
                rtl_wrap(std::to_wstring(out.xp_total)) + L")";
            if (out.leveled_up) {
                out.level_badge =
                    L"\u062A\u0631\u0642\u064A\u0629 \u0645\u0633\u062A\u0648\u0649! " +
                    rtl_wrap(std::to_wstring(out.level_before)) + L" \u2190 " +
                    rtl_wrap(std::to_wstring(out.level_after));
            } else {
                out.level_badge =
                    L"\u0627\u0644\u0645\u0633\u062A\u0648\u0649 " +
                    rtl_wrap(std::to_wstring(out.level_after));
            }
            out.progress_bar_label =
                L"\u0627\u0644\u0645\u0633\u062A\u0648\u0649 \u0627\u0644\u062A\u0627\u0644\u064A " +
                rtl_wrap(std::to_wstring(out.progress_pct) + L"% (" +
                         std::to_wstring(out.xp_into_level) + L"/" +
                         std::to_wstring(out.xp_to_next_level) + L")");
            break;
        case ClassicLanguage::japanese:
            out.xp_gained_line =
                L"\u8A66\u5408\u7D4C\u9A13\u5024: +" + std::to_wstring(out.xp_gained) +
                L"  (\u7D2F\u8A08 " + std::to_wstring(out.xp_total) + L")";
            if (out.leveled_up) {
                out.level_badge =
                    L"\u30EC\u30D9\u30EB\u30A2\u30C3\u30D7\uFF01 Lv " +
                    std::to_wstring(out.level_before) + L" \u2192 Lv " +
                    std::to_wstring(out.level_after);
            } else {
                out.level_badge = L"\u30EC\u30D9\u30EB " + std::to_wstring(out.level_after);
            }
            out.progress_bar_label =
                L"\u6B21\u30EC\u30D9\u30EB " + std::to_wstring(out.progress_pct) + L"%  (" +
                std::to_wstring(out.xp_into_level) + L"/" +
                std::to_wstring(out.xp_to_next_level) + L")";
            break;
        case ClassicLanguage::english:
        default:
            out.xp_gained_line =
                L"Match XP: +" + std::to_wstring(out.xp_gained) +
                L"  (Total " + std::to_wstring(out.xp_total) + L")";
            if (out.leveled_up) {
                out.level_badge =
                    L"LEVEL UP! Lv " + std::to_wstring(out.level_before) +
                    L" \u2192 Lv " + std::to_wstring(out.level_after);
            } else {
                out.level_badge = L"Lv " + std::to_wstring(out.level_after);
            }
            out.progress_bar_label =
                L"Next Lv " + std::to_wstring(out.progress_pct) + L"%  (" +
                std::to_wstring(out.xp_into_level) + L"/" +
                std::to_wstring(out.xp_to_next_level) + L")";
            break;
        }

        const std::uint16_t rem = (out.xp_to_next_level > out.xp_into_level)
                                      ? static_cast<std::uint16_t>(out.xp_to_next_level - out.xp_into_level)
                                      : std::uint16_t{0u};
        switch (lang) {
        case ClassicLanguage::arabic:
            out.next_level_hint = rtl_wrap(std::to_wstring(rem)) +
                                  L" \u0646\u0642\u0637\u0629 \u062E\u0628\u0631\u0629 \u0644\u0644\u0645\u0633\u062A\u0648\u0649 \u0627\u0644\u062A\u0627\u0644\u064A";
            break;
        case ClassicLanguage::japanese:
            out.next_level_hint = L"\u6B21\u30EC\u30D9\u30EB\u307E\u3067\u3042\u3068 " + std::to_wstring(rem);
            break;
        case ClassicLanguage::english:
        default:
            out.next_level_hint = std::to_wstring(rem) + L" XP to next level";
            break;
        }

        std::uint8_t stage0 = flow.original.stage;
        if (last_result) {
            stage0 = last_result->finished_stage26;
        } else if (use_preview_fallback && selected_stage_ > 0u) {
            stage0 = selected_stage_;
        } else if (session.experience) {
            stage0 = session.experience->opponent_stage;
        }
        if (stage0 >= 34u) {
            stage0 = 33u;
        }
        const bool lifecycle_ending = session.lifecycle && session.lifecycle->stage == ClassicMatchLifecycleStage::ending;
        const bool record_ending = last_result && last_result->stage == ClassicCompletedMatchStage::ending;
        const auto route = last_result ? std::optional<ClassicResultRoute>{last_result->route} : flow.result_route;
        const bool won_or_adv = route && (*route == ClassicResultRoute::home_win_scene ||
                                          *route == ClassicResultRoute::advance_after_draw);
        const std::uint8_t cup_idx = classic_campaign_cup_index(stage0);
        const bool cup_boundary = (stage0 == 5u || stage0 == 12u || stage0 == 18u || stage0 == 25u);
        const bool crosses_cup = (last_result && last_result->resumed_stage26 &&
                                  classic_campaign_cup_index(std::min<std::uint8_t>(*last_result->resumed_stage26, 33u)) > cup_idx);
        const bool is_champion = lifecycle_ending || record_ending ||
                                 (won_or_adv && stage0 >= 33u) ||
                                 (use_preview_fallback && stage0 >= 33u);
        const bool is_cup_clear = !is_champion &&
                                  ((won_or_adv && (cup_boundary || crosses_cup)) ||
                                   (use_preview_fallback && cup_boundary));

        out.cleared_cup_index = cup_idx;
        out.champion_ribbon = is_champion;
        out.cup_milestone_ribbon = is_champion || is_cup_clear;
        if (out.champion_ribbon) {
            out.cup_ribbon_badge = std::wstring(extras_pick(
                lang,
                L"CHAMPION (34/34)",
                L"\u0628\u0637\u0644 \u0627\u0644\u0628\u0637\u0648\u0644\u0629 (\u202A34/34\u202C)",
                L"\u5B8C\u5168\u5236\u8987 (34/34)"));
        } else if (out.cup_milestone_ribbon) {
            const auto cup_lbl = std::wstring(classic_campaign_cup_label(cup_idx, lang));
            switch (lang) {
            case ClassicLanguage::arabic:
                out.cup_ribbon_badge = L"\u062A\u0623\u0647\u0644 \u0627\u0644\u0643\u0623\u0633: " + cup_lbl;
                break;
            case ClassicLanguage::japanese:
                out.cup_ribbon_badge = L"\u5236\u8987: " + cup_lbl;
                break;
            case ClassicLanguage::english:
            default:
                out.cup_ribbon_badge = L"CUP CLEAR: " + cup_lbl;
                break;
            }
        }

        if (is_champion) {
            out.next_stage_kind = ClassicNextStageTeaserKind::campaign_clear;
            out.next_stage_zero_based = 33u;
            out.next_stage_teaser = std::wstring(extras_pick(
                lang,
                L"CAMPAIGN CLEAR (34/34)",
                L"\u0627\u0643\u062A\u0645\u0627\u0644 \u0627\u0644\u0628\u0637\u0648\u0644\u0629 (\u202A34/34\u202C)",
                L"\u30AD\u30E3\u30F3\u30DA\u30FC\u30F3\u5236\u8987 (34/34)"));
        } else if (won_or_adv || !route.has_value()) {
            const std::uint8_t next0 = (last_result && last_result->resumed_stage26)
                ? std::min<std::uint8_t>(*last_result->resumed_stage26, 33u)
                : std::min<std::uint8_t>(static_cast<std::uint8_t>(stage0 + 1u), 33u);
            out.next_stage_kind = ClassicNextStageTeaserKind::advance_next;
            out.next_stage_zero_based = next0;
            const std::wstring next_n = std::to_wstring(static_cast<unsigned>(next0) + 1u);
            switch (lang) {
            case ClassicLanguage::arabic:
                out.next_stage_teaser = L"\u0627\u0644\u0645\u0631\u062D\u0644\u0629 \u0627\u0644\u062A\u0627\u0644\u064A\u0629: \u202A" + next_n + L"/34\u202C";
                break;
            case ClassicLanguage::japanese:
                out.next_stage_teaser = L"\u6B21\u306E\u8A66\u5408: \u7B2C" + next_n + L"\u6226";
                break;
            case ClassicLanguage::english:
            default:
                out.next_stage_teaser = L"NEXT STAGE: S" + next_n + L"/34";
                break;
            }
        } else {
            out.next_stage_kind = ClassicNextStageTeaserKind::retry_stage;
            out.next_stage_zero_based = stage0;
            const std::wstring cur_n = std::to_wstring(static_cast<unsigned>(stage0) + 1u);
            switch (lang) {
            case ClassicLanguage::arabic:
                out.next_stage_teaser = L"\u0625\u0639\u0627\u062F\u0629 \u0627\u0644\u0645\u0631\u062D\u0644\u0629: \u202A" + cur_n + L"/34\u202C";
                break;
            case ClassicLanguage::japanese:
                out.next_stage_teaser = L"\u518D\u6311\u6226: \u7B2C" + cur_n + L"\u6226";
                break;
            case ClassicLanguage::english:
            default:
                out.next_stage_teaser = L"RETRY STAGE: S" + cur_n + L"/34";
                break;
            }
        }
        return out;
    }

    ClassicRadarMinimapView build_radar_minimap_view(
        const MatchRuntimeState& state,
        ClassicLanguage lang,
        const ClassicNameBankOverride* name_overrides = nullptr) const {
        ClassicRadarMinimapView out{};
        static constexpr int kMinX = 48;
        static constexpr int kMaxX = 208;
        static constexpr int kMinY = 80;
        static constexpr int kMaxY = 176;
        const auto norm_x = [](int wx) -> std::uint16_t {
            const int clamped = std::clamp(wx, kMinX, kMaxX);
            return static_cast<std::uint16_t>(((clamped - kMinX) * 1000) / (kMaxX - kMinX));
        };
        const auto norm_y = [](int wy) -> std::uint16_t {
            const int clamped = std::clamp(wy, kMinY, kMaxY);
            return static_cast<std::uint16_t>(((clamped - kMinY) * 1000) / (kMaxY - kMinY));
        };

        const auto& field = state.session.current.field;
        const auto hl = pass_target_highlight(state, lang, name_overrides);

        auto add_marker = [&](std::uint8_t slot_id, bool is_gk, int wx, int wy) {
            ClassicRadarMarker m{};
            m.slot_id = slot_id;
            m.is_home = (slot_id < 11u);
            m.is_gk = is_gk;
            m.is_carrier = (slot_id == field.ball_owner);
            m.is_pass_target = (hl.active && hl.slot_id == slot_id);
            if (m.is_pass_target) {
                wx = static_cast<int>(hl.world_x_8_8 >> 8u);
                wy = static_cast<int>(hl.world_y_8_8 >> 8u);
            }
            m.norm_x_permille = norm_x(wx);
            m.norm_y_permille = norm_y(wy);
            const std::size_t idx = out.markers.size();
            if (m.is_carrier) {
                out.carrier_index = idx;
            }
            if (m.is_pass_target) {
                out.pass_target_index = idx;
            }
            out.markers.push_back(m);
        };

        add_marker(0u, true, 50, static_cast<int>(state.home_keeper_y.value_or(128u)));
        add_marker(11u, true, 205, 128);
        for (std::uint8_t id = 1u; id <= 21u; ++id) {
            if (id == 11u) {
                continue;
            }
            const auto& p = field.motion[field_motion_index(id)];
            const int wx = static_cast<int>(p.x >> 8u);
            const int wy = static_cast<int>(p.y >> 8u);
            const bool force_target = (hl.active && hl.slot_id == id);
            if (!force_target && (wx < kMinX || wx > kMaxX || wy < kMinY || wy > kMaxY)) {
                continue;
            }
            add_marker(id, false, wx, wy);
        }

        const auto ball = match_ball_view(state);
        if (ball.x >= kMinX && ball.x <= kMaxX && ball.y >= kMinY && ball.y <= kMaxY) {
            out.has_ball = true;
            out.ball_x_permille = norm_x(static_cast<int>(ball.x));
            out.ball_y_permille = norm_y(static_cast<int>(ball.y));
        }
        return out;
    }

    ClassicMatchStatsSummaryView build_match_stats_summary(
        const MatchRuntimeState& state,
        const ClassicMatchStats& stats,
        const ClassicMatchFlowState& flow,
        ClassicLanguage lang,
        bool force_active = false) const {
        ClassicMatchStatsSummaryView out{};
        const bool rtl = is_classic_rtl(lang);
        out.right_to_left = rtl;
        const auto& session = state.session;
        const bool halftime_active =
            flow.stage == ClassicMatchFlowStage::interval ||
            (session.phase >= FieldSessionPhase::observed_period_display &&
             session.phase <= FieldSessionPhase::observed_interval_restart);
        const bool fulltime_active =
            flow.stage == ClassicMatchFlowStage::finished ||
            session.phase == FieldSessionPhase::match_result_pending;
        if (!halftime_active && !fulltime_active && !preview_match_stats_ && !force_active) {
            return out;
        }
        out.active = true;
        out.is_halftime = halftime_active && !fulltime_active;

        const auto rtl_wrap = [rtl](std::wstring txt) -> std::wstring {
            return rtl ? (L"\u202A" + txt + L"\u202C") : txt;
        };
        const auto ratio_pct = [](unsigned h, unsigned a) -> std::uint8_t {
            if (h == 0u && a == 0u) {
                return 50u;
            }
            return static_cast<std::uint8_t>(std::clamp<unsigned>((h * 100u) / (h + a), 0u, 100u));
        };

        out.home_header = std::wstring(extras_pick(
            lang, L"HOME", L"\u0641\u0631\u064A\u0642\u0643", L"\u5473\u65B9"));
        out.away_header = std::wstring(extras_pick(
            lang, L"RIVAL", L"\u0627\u0644\u062E\u0635\u0645", L"\u76F8\u624B"));
        out.display_left_header = rtl ? out.away_header : out.home_header;
        out.display_right_header = rtl ? out.home_header : out.away_header;

        const auto& hs = stats.teams[0];
        const auto& as = stats.teams[1];
        const bool empty_stats =
            hs.shots == 0u && as.shots == 0u &&
            hs.passes_attempted == 0u && as.passes_attempted == 0u &&
            hs.interceptions == 0u && as.interceptions == 0u &&
            hs.keeper_saves == 0u && as.keeper_saves == 0u &&
            hs.possession_ticks == 0u && as.possession_ticks == 0u;
        const bool use_preview = preview_match_stats_ && empty_stats;
        out.is_preview = use_preview;

        const unsigned h_pos = use_preview ? 58u : classic_possession_percent(stats, 0u);
        const unsigned a_pos = use_preview ? 42u : classic_possession_percent(stats, 11u);
        const unsigned h_sh = use_preview ? 9u : hs.shots;
        const unsigned a_sh = use_preview ? 6u : as.shots;
        const unsigned h_ot = use_preview ? 5u : hs.shots_on_target;
        const unsigned a_ot = use_preview ? 3u : as.shots_on_target;
        const unsigned h_sp = use_preview ? 2u : hs.special_moves;
        const unsigned a_sp = use_preview ? 1u : as.special_moves;
        const unsigned h_pc = use_preview ? 24u : hs.passes_completed;
        const unsigned a_pc = use_preview ? 18u : as.passes_completed;
        const unsigned h_pa = use_preview ? 29u : hs.passes_attempted;
        const unsigned a_pa = use_preview ? 25u : as.passes_attempted;
        const unsigned h_tk = use_preview ? 7u : hs.interceptions;
        const unsigned a_tk = use_preview ? 4u : as.interceptions;
        const unsigned h_sv = use_preview ? 3u : hs.keeper_saves;
        const unsigned a_sv = use_preview ? 4u : as.keeper_saves;

        out.title = out.is_halftime
            ? std::wstring(extras_pick(
                lang,
                L"HALF-TIME MATCH STATISTICS",
                L"\u0625\u062D\u0635\u0627\u0626\u064A\u0627\u062A \u0627\u0644\u0634\u0648\u0637 \u0627\u0644\u0623\u0648\u0644",
                L"\u524D\u534A\u6226 \u8A66\u5408\u7D71\u8A08"))
            : std::wstring(extras_pick(
                lang,
                L"TEAM MATCH STATISTICS",
                L"\u0625\u062D\u0635\u0627\u0626\u064A\u0627\u062A \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629 \u0644\u0644\u0641\u0631\u064A\u0642\u064A\u0646",
                L"\u30C1\u30FC\u30E0\u8A66\u5408\u7D71\u8A08"));

        const std::uint8_t h_g = use_preview
            ? std::uint8_t{2u}
            : (session.score ? session.score->left_goals : flow.home_goals);
        const std::uint8_t a_g = use_preview
            ? std::uint8_t{1u}
            : (session.score ? session.score->right_goals : flow.away_goals);
        out.subtitle = out.display_left_header + L"  " +
                       classic_score_text(h_g, a_g, lang) + L"  " +
                       out.display_right_header;

        auto make_row = [&](std::wstring_view lbl,
                            std::wstring h_txt,
                            std::wstring a_txt,
                            unsigned h_metric,
                            unsigned a_metric) -> ClassicMatchStatsSummaryRow {
            ClassicMatchStatsSummaryRow row{};
            row.label = std::wstring(lbl);
            row.home_text = rtl_wrap(std::move(h_txt));
            row.away_text = rtl_wrap(std::move(a_txt));
            row.display_left_text = rtl ? row.away_text : row.home_text;
            row.display_right_text = rtl ? row.home_text : row.away_text;
            row.home_pct = ratio_pct(h_metric, a_metric);
            row.display_left_pct = rtl ? static_cast<std::uint8_t>(100u - row.home_pct) : row.home_pct;
            return row;
        };

        out.rows[0] = make_row(
            extras_pick(lang, L"Possession %", L"\u0627\u0644\u0627\u0633\u062A\u062D\u0648\u0627\u0630", L"\u30DC\u30FC\u30EB\u652F\u914D\u7387"),
            std::to_wstring(h_pos) + L"%",
            std::to_wstring(a_pos) + L"%",
            h_pos, a_pos);
        out.rows[1] = make_row(
            extras_pick(lang, L"Shots (OT/Sp)", L"\u0627\u0644\u062A\u0633\u062F\u064A\u062F (\u0645\u0631\u0645\u0649/\u062E\u0627\u0635)", L"\u30B7\u30E5\u30FC\u30C8 (\u67A0/\u5FC5\u6BBA)"),
            std::to_wstring(h_sh) + L" (" + std::to_wstring(h_ot) + L"/" + std::to_wstring(h_sp) + L")",
            std::to_wstring(a_sh) + L" (" + std::to_wstring(a_ot) + L"/" + std::to_wstring(a_sp) + L")",
            h_sh, a_sh);
        out.rows[2] = make_row(
            extras_pick(lang, L"Passes (Comp/Att)", L"\u0627\u0644\u062A\u0645\u0631\u064A\u0631 (\u0646\u0627\u062C\u062D/\u0643\u0644)", L"\u30D1\u30B9 (\u6210\u529F/\u8A66\u6295)"),
            std::to_wstring(h_pc) + L"/" + std::to_wstring(h_pa),
            std::to_wstring(a_pc) + L"/" + std::to_wstring(a_pa),
            h_pc, a_pc);
        out.rows[3] = make_row(
            extras_pick(lang, L"Tackles & Int", L"\u0627\u0644\u0627\u0641\u062A\u0643\u0627\u0643 \u0648\u0627\u0644\u0642\u0637\u0639", L"\u30BF\u30C3\u30AF\u30EB\u30FB\u30AB\u30C3\u30C8"),
            std::to_wstring(h_tk),
            std::to_wstring(a_tk),
            h_tk, a_tk);
        out.rows[4] = make_row(
            extras_pick(lang, L"Keeper Saves", L"\u062A\u0635\u062F\u064A\u0627\u062A \u0627\u0644\u062D\u0627\u0631\u0633", L"\u30AD\u30FC\u30D1\u30FC\u30BB\u30FC\u30D6"),
            std::to_wstring(h_sv),
            std::to_wstring(a_sv),
            h_sv, a_sv);

        const auto shot_acc_opt = [](unsigned shots, unsigned on_target) -> std::optional<std::uint8_t> {
            if (shots == 0u) {
                return std::nullopt;
            }
            const unsigned clamped_ot = std::min(on_target, shots);
            return static_cast<std::uint8_t>(std::clamp<unsigned>((clamped_ot * 100u + shots / 2u) / shots, 0u, 100u));
        };
        out.home_shot_accuracy_pct = shot_acc_opt(h_sh, h_ot);
        out.away_shot_accuracy_pct = shot_acc_opt(a_sh, a_ot);
        out.shot_accuracy_section_label = std::wstring(extras_pick(
            lang, L"Shot Acc", L"\u062F\u0642\u0629 \u0627\u0644\u062A\u0633\u062F\u064A\u062F", L"\u67A0\u5185\u7387"));
        const auto fmt_acc_badge = [&](std::optional<std::uint8_t> pct, unsigned ot, unsigned sh) -> std::wstring {
            const std::wstring pct_s = pct ? (std::to_wstring(*pct) + L"%") : L"--";
            const std::wstring frac = L"(" + std::to_wstring(std::min(ot, sh)) + L"/" + std::to_wstring(sh) + L")";
            switch (lang) {
            case ClassicLanguage::arabic:
                return L"\u062F\u0642\u0629 " + rtl_wrap(pct_s + L" " + frac);
            case ClassicLanguage::japanese:
                return L"\u67A0\u5185\u7387 " + pct_s + L" " + frac;
            case ClassicLanguage::english:
            default:
                return L"Acc " + pct_s + L" " + frac;
            }
        };
        out.home_shot_accuracy_badge = fmt_acc_badge(out.home_shot_accuracy_pct, h_ot, h_sh);
        out.away_shot_accuracy_badge = fmt_acc_badge(out.away_shot_accuracy_pct, a_ot, a_sh);
        out.display_left_shot_accuracy_badge = rtl ? out.away_shot_accuracy_badge : out.home_shot_accuracy_badge;
        out.display_right_shot_accuracy_badge = rtl ? out.home_shot_accuracy_badge : out.away_shot_accuracy_badge;
        return out;
    }

    ClassicSubstitutionOverlayView build_substitution_overlay_view(
        const MatchRuntimeState& state,
        const ClassicBenchState& bench,
        const MatchContent& content,
        bool tactics_sub_active,
        bool selecting_bench,
        std::uint8_t active_cursor,
        std::uint8_t bench_cursor,
        ClassicLanguage lang,
        const ClassicNameBankOverride* name_overrides = nullptr) const {
        ClassicSubstitutionOverlayView out{};
        if (!tactics_sub_active && !preview_subs_) {
            return out;
        }
        const bool rtl = is_classic_rtl(lang);
        out.active = true;
        out.right_to_left = rtl;
        out.selecting_bench = tactics_sub_active ? selecting_bench : true;
        out.subs_used = bench.substitutions_used;
        out.max_subs = bench.max_substitutions;
        out.active_cursor = active_cursor < 11u ? active_cursor : std::uint8_t{10u};
        out.bench_cursor = bench_cursor < kClassicBenchSlotCount ? bench_cursor : std::uint8_t{0u};

        const auto rtl_wrap = [rtl](std::wstring txt) -> std::wstring {
            return rtl ? (L"\u202A" + txt + L"\u202C") : txt;
        };
        const auto pos_label = [&](bool is_gk, std::uint8_t slot_idx, bool is_reserve) -> std::wstring {
            if (is_gk) {
                return std::wstring(extras_pick(lang, L"GK", L"\u062D\u0627\u0631\u0633", L"GK\u5B88"));
            }
            if (is_reserve) {
                if (slot_idx < 3u) return std::wstring(extras_pick(lang, L"DF", L"\u062F\u0641\u0627\u0639", L"DF\u5B88"));
                if (slot_idx < 6u) return std::wstring(extras_pick(lang, L"MF", L"\u0648\u0633\u0637", L"MF\u4E2D"));
                return std::wstring(extras_pick(lang, L"FW", L"\u0647\u062C\u0648\u0645", L"FW\u653B"));
            }
            if (slot_idx <= 4u) return std::wstring(extras_pick(lang, L"DF", L"\u062F\u0641\u0627\u0639", L"DF\u5B88"));
            if (slot_idx <= 8u) return std::wstring(extras_pick(lang, L"MF", L"\u0648\u0633\u0637", L"MF\u4E2D"));
            return std::wstring(extras_pick(lang, L"FW", L"\u0647\u062C\u0648\u0645", L"FW\u653B"));
        };
        const auto resolve_max_stam = [&](std::uint8_t slot_id, std::uint8_t ptype, std::uint8_t lvl, std::uint16_t raw) -> std::uint16_t {
            std::uint16_t mx = std::max<std::uint16_t>(600u, raw);
            if (content.data && content.data->world_step && ptype > 0u) {
                try {
                    const std::uint16_t calc = calculate_classic_initial_stamina(
                        slot_id, ClassicPlayerSpec{ptype, lvl},
                        content.data->field_players, content.data->goalkeepers,
                        *content.data->world_step);
                    mx = std::max<std::uint16_t>({calc, raw, std::uint16_t{100u}});
                } catch (...) {
                }
            }
            return mx;
        };
        const auto status_badge_for = [&](ClassicSubPlayerStatus st) -> std::wstring {
            switch (st) {
            case ClassicSubPlayerStatus::tired:
                return std::wstring(extras_pick(lang, L"TIRED", L"\u0645\u0631\u0647\u0642", L"\u75B2\u52B4"));
            case ClassicSubPlayerStatus::subbed:
                return std::wstring(extras_pick(lang, L"SUBBED", L"\u0645\u0633\u062A\u0628\u062F\u0644", L"\u4EA4\u4EE3\u6E08"));
            case ClassicSubPlayerStatus::empty:
                return L"--";
            case ClassicSubPlayerStatus::ready:
            default:
                return std::wstring(extras_pick(lang, L"READY", L"\u062C\u0627\u0647\u0632", L"\u51FA\u5834\u53EF"));
            }
        };
        const auto classify_tier = [&](ClassicSubPlayerStatus st, std::uint16_t stam, std::uint8_t pct) noexcept -> ClassicStaminaTierKind {
            if (st == ClassicSubPlayerStatus::subbed || st == ClassicSubPlayerStatus::empty) {
                return ClassicStaminaTierKind::unavailable;
            }
            if (stam == 0u || pct < 20u) {
                return ClassicStaminaTierKind::exhausted;
            }
            if (st == ClassicSubPlayerStatus::tired || pct < 40u) {
                return ClassicStaminaTierKind::tired;
            }
            if (pct >= 80u) {
                return ClassicStaminaTierKind::fresh;
            }
            return ClassicStaminaTierKind::ready;
        };
        const auto freshness_badge_for = [&](ClassicStaminaTierKind tier) -> std::wstring {
            switch (tier) {
            case ClassicStaminaTierKind::fresh:
                return std::wstring(extras_pick(lang, L"FRESH", L"\u0646\u0634\u064A\u0637", L"\u7D76\u597D\u8ABF"));
            case ClassicStaminaTierKind::ready:
                return std::wstring(extras_pick(lang, L"READY", L"\u062C\u0627\u0647\u0632", L"\u51FA\u5834\u53EF"));
            case ClassicStaminaTierKind::tired:
                return std::wstring(extras_pick(lang, L"TIRED", L"\u0645\u0631\u0647\u0642", L"\u75B2\u52B4"));
            case ClassicStaminaTierKind::exhausted:
                return std::wstring(extras_pick(lang, L"EXHAUSTED", L"\u0645\u0646\u0647\u0643", L"\u6D88\u8017"));
            case ClassicStaminaTierKind::unavailable:
            default:
                return L"--";
            }
        };
        const auto special_tag_for = [&](std::uint8_t ptype, std::uint8_t lvl, bool is_gk) -> std::wstring {
            if (ptype == 0u) {
                return L"--";
            }
            if (is_gk || ptype == 1u || ptype == 2u || ptype == 3u || ptype == 8u ||
                ptype == 9u || ptype == 10u || ptype == 32u || lvl >= 2u) {
                return classic_special_move_label(static_cast<unsigned>(ptype % 3u) + 1u, lang);
            }
            return std::wstring(extras_pick(
                lang, L"Standard", L"\u0623\u062F\u0627\u0621 \u0639\u0627\u062F\u064A", L"\u901A\u5E38\u30D7\u30EC\u30A4"));
        };

        const auto& field = state.session.current.field;
        const bool preview_mode = preview_subs_ && !tactics_sub_active;
        const std::uint8_t first_s = (out.active_cursor > 2u)
            ? static_cast<std::uint8_t>(std::min<unsigned>(out.active_cursor - 2u, 6u))
            : std::uint8_t{6u};

        bool any_starter_tired = false;
        if (preview_mode) {
            for (std::size_t k = 0u; k < 5u; ++k) {
                const std::uint8_t s = static_cast<std::uint8_t>(first_s + k);
                if (field.roster[s].stamina < 160u) {
                    any_starter_tired = true;
                    break;
                }
            }
        }

        out.starters.reserve(5u);
        for (std::size_t k = 0u; k < 5u; ++k) {
            const std::uint8_t slot = static_cast<std::uint8_t>(first_s + k);
            const auto& p = field.roster[slot];
            ClassicSubPlayerCardRow row{};
            row.slot_or_index = slot;
            row.player_type = p.type;
            row.level = p.level;
            std::uint16_t stam = p.stamina;
            if (preview_mode && !any_starter_tired) {
                if (slot == 9u) stam = 110u;
                else if (slot == 7u) stam = 148u;
            }
            row.stamina = stam;
            row.max_stamina = resolve_max_stam(slot, p.type, p.level, stam);
            row.stamina_pct = static_cast<std::uint8_t>(std::clamp<unsigned>(
                (static_cast<unsigned>(stam) * 100u) / std::max<unsigned>(1u, row.max_stamina), 0u, 100u));
            row.selected = (slot == out.active_cursor) && (!out.selecting_bench || preview_mode);
            row.eligible = true;
            row.is_gk = (slot == 0u);
            row.status = (stam < 160u) ? ClassicSubPlayerStatus::tired : ClassicSubPlayerStatus::ready;
            row.pos_tag = pos_label(slot == 0u, slot, false);
            const auto pname = p.type != 0u
                ? classic_player_type_name(p.type, lang, name_overrides)
                : classic_player_slot_text(slot, lang);
            row.player_label = classic_roster_entry_text(slot, pname, lang);
            row.guts_text = rtl_wrap(std::to_wstring(row.stamina) + L"/" + std::to_wstring(row.max_stamina));
            row.special_tag = special_tag_for(p.type, p.level, slot == 0u);
            row.status_badge = status_badge_for(row.status);
            row.stamina_tier = classify_tier(row.status, row.stamina, row.stamina_pct);
            row.freshness_badge = freshness_badge_for(row.stamina_tier);
            out.starters.push_back(std::move(row));
        }

        bool bench_has_players = false;
        for (const auto& b : bench.slots) {
            if (b.type != 0u) {
                bench_has_players = true;
                break;
            }
        }
        static constexpr std::array<ClassicBenchEntry, 5> kPreviewBench{{
            {12u, 3u, 580u},
            {14u, 2u, 540u},
            {32u, 4u, 490u},
            {17u, 3u, 560u},
            {19u, 2u, 0u},
        }};

        const std::uint8_t first_b = (out.bench_cursor > 2u)
            ? static_cast<std::uint8_t>(std::min<unsigned>(out.bench_cursor - 2u, 5u))
            : std::uint8_t{0u};

        out.reserves.reserve(5u);
        for (std::size_t k = 0u; k < 5u; ++k) {
            const std::uint8_t bidx = static_cast<std::uint8_t>(first_b + k);
            ClassicBenchEntry b = bench.slots[bidx];
            bool subbed_flag = b.type != 0u &&
                std::find(bench.subbed_out_types.begin(), bench.subbed_out_types.end(), b.type) != bench.subbed_out_types.end();
            bool elig = true;
            if (preview_mode && !bench_has_players) {
                b = kPreviewBench[k];
                subbed_flag = (k == 4u);
                elig = !subbed_flag;
            } else {
                elig = is_classic_bench_slot_eligible(bench, out.active_cursor, bidx);
            }

            ClassicSubPlayerCardRow row{};
            row.slot_or_index = bidx;
            row.player_type = b.type;
            row.level = b.level;
            row.stamina = b.stamina;
            const bool is_gk = (bidx >= kClassicOutfieldBenchCount);
            row.max_stamina = resolve_max_stam(is_gk ? std::uint8_t{0u} : std::uint8_t{10u}, b.type, b.level, b.stamina);
            row.stamina_pct = (b.type == 0u)
                ? std::uint8_t{0u}
                : static_cast<std::uint8_t>(std::clamp<unsigned>(
                    (static_cast<unsigned>(b.stamina) * 100u) / std::max<unsigned>(1u, row.max_stamina), 0u, 100u));
            row.selected = (bidx == out.bench_cursor) && out.selecting_bench;
            row.eligible = elig;
            row.is_gk = is_gk;
            if (b.type == 0u) {
                row.status = ClassicSubPlayerStatus::empty;
                row.player_label = std::wstring(extras_pick(lang, L"Empty Slot", L"\u0645\u0642\u0639\u062F \u0641\u0627\u0631\u063A", L"\u7A7A\u304D\u67A0"));
            } else {
                row.status = subbed_flag
                    ? ClassicSubPlayerStatus::subbed
                    : (b.stamina < 160u ? ClassicSubPlayerStatus::tired : ClassicSubPlayerStatus::ready);
                const auto bname = classic_player_type_name(b.type, lang, name_overrides);
                row.player_label = classic_roster_entry_text(static_cast<std::uint8_t>(bidx + 1u), bname, lang);
            }
            row.pos_tag = pos_label(is_gk, bidx, true);
            row.guts_text = rtl_wrap(std::to_wstring(row.stamina) + L"/" + std::to_wstring(row.max_stamina));
            row.special_tag = special_tag_for(b.type, b.level, is_gk);
            row.status_badge = status_badge_for(row.status);
            row.stamina_tier = classify_tier(row.status, row.stamina, row.stamina_pct);
            row.freshness_badge = freshness_badge_for(row.stamina_tier);
            out.reserves.push_back(std::move(row));
        }

        const unsigned rem_subs = (out.max_subs > out.subs_used) ? (out.max_subs - out.subs_used) : 0u;
        out.title = std::wstring(extras_pick(
            lang,
            L"SUBSTITUTIONS & BENCH STAMINA",
            L"\u0627\u0644\u062A\u0628\u062F\u064A\u0644\u0627\u062A \u0648\u0644\u064A\u0627\u0642\u0629 \u0627\u0644\u0628\u062F\u0644\u0627\u0621",
            L"\u9078\u624B\u4EA4\u4EE3\u30FB\u30D9\u30F3\u30C1\u30AC\u30C3\u30C4"));
        switch (lang) {
        case ClassicLanguage::arabic:
            out.subs_remaining_pill =
                L"\u0627\u0644\u062A\u0628\u062F\u064A\u0644\u0627\u062A \u0627\u0644\u0645\u062A\u0628\u0642\u064A\u0629: " +
                rtl_wrap(std::to_wstring(rem_subs) + L"/" + std::to_wstring(out.max_subs));
            break;
        case ClassicLanguage::japanese:
            out.subs_remaining_pill =
                L"\u6B8B\u308A\u4EA4\u4EE3\u67A0: " + std::to_wstring(rem_subs) + L"/" + std::to_wstring(out.max_subs);
            break;
        case ClassicLanguage::english:
        default:
            out.subs_remaining_pill =
                L"Subs Left: " + std::to_wstring(rem_subs) + L"/" + std::to_wstring(out.max_subs);
            break;
        }
        out.pitch_header = std::wstring(extras_pick(
            lang, L"ON PITCH (STARTERS)", L"\u0639\u0644\u0649 \u0627\u0644\u0645\u0644\u0639\u0628 (\u0627\u0644\u0623\u0633\u0627\u0633\u064A\u0648\u0646)", L"\u51FA\u5834\u4E2D\u30E1\u30F3\u30D0\u30FC"));
        out.bench_header = std::wstring(extras_pick(
            lang, L"BENCH RESERVES", L"\u0645\u0642\u0627\u0639\u062F \u0627\u0644\u0628\u062F\u0644\u0627\u0621", L"\u30D9\u30F3\u30C1\u63A7\u3048\u9078\u624B"));
        out.controls_hint = std::wstring(extras_pick(
            lang,
            L"Up/Dn: Select  \u00B7  Z: Confirm Sub  \u00B7  X: Back",
            L"\u0623\u0639\u0644\u0649/\u0623\u0633\u0641\u0644: \u0627\u062E\u062A\u064A\u0627\u0631  \u00B7  Z: \u062A\u0623\u0643\u064A\u062F \u0627\u0644\u062A\u0628\u062F\u064A\u0644  \u00B7  X: \u0631\u062C\u0648\u0639",
            L"\u4E0A\u4E0B: \u9078\u629E  \u00B7  Z: \u4EA4\u4EE3\u6C7A\u5B9A  \u00B7  X: \u623B\u308B"));

        out.display_left_header = rtl ? out.bench_header : out.pitch_header;
        out.display_right_header = rtl ? out.pitch_header : out.bench_header;
        out.display_left = rtl ? out.reserves : out.starters;
        out.display_right = rtl ? out.starters : out.reserves;
        if (tactics_sub_active && !sub_toast_text_.empty()) {
            out.feedback_toast = sub_toast_text_;
            out.feedback_is_error = sub_toast_is_error_;
        }
        return out;
    }

    ClassicTacticsFormationView build_tactics_formation_view(
        const MatchRuntimeState& state,
        bool tactics_formation_active,
        ClassicLanguage lang,
        std::optional<std::uint8_t> override_formation = std::nullopt,
        std::optional<std::uint8_t> override_defense = std::nullopt) const {
        ClassicTacticsFormationView out{};
        if (!tactics_formation_active && !preview_tactics_) {
            return out;
        }
        const bool rtl = is_classic_rtl(lang);
        out.active = true;
        out.right_to_left = rtl;
        const auto& shape = state.session.current.field.teams[0];
        const std::uint8_t raw_form = override_formation.value_or(shape.formation);
        out.formation = static_cast<std::uint8_t>(raw_form <= 4u ? raw_form : (raw_form % 4u));
        out.defense_tactic = static_cast<std::uint8_t>(override_defense.value_or(shape.defense_tactic) % 3u);
        out.wing_focus = wing_focus_;
        out.offside_trap = (preview_tactics_ && !tactics_formation_active) ? true : offside_trap_;

        const auto rtl_wrap = [rtl](std::wstring txt) -> std::wstring {
            return rtl ? (L"\u202A" + txt + L"\u202C") : txt;
        };
        const auto code_for = [&](std::uint8_t f) -> std::wstring {
            if (f == 4u) return rtl_wrap(L"5-3-2");
            return rtl_wrap(std::wstring(classic_formation_code_label(f)));
        };

        out.formation_code = code_for(out.formation);
        out.formation_pills = {{
            code_for(0u),
            code_for(1u),
            code_for(2u),
            code_for(out.formation == 3u ? std::uint8_t{3u} : std::uint8_t{4u}),
        }};

        out.title = std::wstring(extras_pick(
            lang,
            L"TACTICAL FORMATION & STRATEGY",
            L"\u0627\u0644\u062A\u0634\u0643\u064A\u0644 \u0648\u0627\u0644\u062E\u0637\u0629 \u0627\u0644\u062A\u0643\u062A\u064A\u0643\u064A\u0629",
            L"\u30D5\u30A9\u30FC\u30E1\u30FC\u30B7\u30E7\u30F3\u30FB\u6226\u8853"));
        out.formation_heading = std::wstring(extras_pick(
            lang, L"Formation", L"\u0627\u0644\u062A\u0634\u0643\u064A\u0644", L"\u9663\u5F62"));
        out.stance_heading = std::wstring(extras_pick(
            lang, L"Strategy Stance", L"\u0646\u0647\u062C \u0627\u0644\u0644\u0639\u0628", L"\u57FA\u672C\u6226\u8853"));
        switch (out.defense_tactic) {
        case 1u:
            out.stance_label = std::wstring(extras_pick(
                lang, L"All-Out Attack", L"\u0647\u062C\u0648\u0645 \u0634\u0627\u0645\u0644", L"\u5168\u529B\u653B\u6483"));
            break;
        case 2u:
            out.stance_label = std::wstring(extras_pick(
                lang, L"Tight Defense", L"\u062F\u0641\u0627\u0639 \u0645\u062D\u0643\u0645", L"\u5805\u5B88\u30D6\u30ED\u30C3\u30AF"));
            break;
        case 0u:
        default:
            out.stance_label = std::wstring(extras_pick(
                lang, L"Balanced", L"\u0645\u062A\u0648\u0627\u0632\u0646", L"\u30D0\u30E9\u30F3\u30B9"));
            break;
        }
        out.wing_heading = std::wstring(extras_pick(
            lang, L"Attack Wing Focus", L"\u062A\u0631\u0643\u064A\u0632 \u0627\u0644\u0647\u062C\u0648\u0645", L"\u653B\u6483\u30B5\u30A4\u30C9"));
        switch (out.wing_focus) {
        case 1u:
            out.wing_label = std::wstring(extras_pick(
                lang, L"Left Wing", L"\u0627\u0644\u062C\u0646\u0627\u062D \u0627\u0644\u0623\u064A\u0633\u0631", L"\u5DE6\u30B5\u30A4\u30C9"));
            break;
        case 2u:
            out.wing_label = std::wstring(extras_pick(
                lang, L"Right Wing", L"\u0627\u0644\u062C\u0646\u0627\u062D \u0627\u0644\u0623\u064A\u0645\u0646", L"\u53F3\u30B5\u30A4\u30C9"));
            break;
        case 0u:
        default:
            out.wing_label = std::wstring(extras_pick(
                lang, L"Balanced / Center", L"\u0645\u062A\u0648\u0627\u0632\u0646 / \u0627\u0644\u0639\u0645\u0642", L"\u30D0\u30E9\u30F3\u30B9\u30FB\u4E2D\u592E"));
            break;
        }
        out.offside_heading = std::wstring(extras_pick(
            lang, L"Offside Trap", L"\u0645\u0635\u064A\u062F\u0629 \u0627\u0644\u062A\u0633\u0644\u0644", L"\u30AA\u30D5\u30B5\u30A4\u30C9\u30C8\u30E9\u30C3\u30D7"));
        out.offside_label = out.offside_trap
            ? std::wstring(extras_pick(lang, L"ON", L"\u0645\u0641\u0639\u0651\u0644", L"\u30AA\u30F3"))
            : std::wstring(extras_pick(lang, L"OFF", L"\u0645\u0639\u0637\u0651\u0644", L"\u30AA\u30D5"));
        out.attack_direction_label = std::wstring(extras_pick(
            lang,
            L"ATTACK DIRECTION  \u2192",
            L"\u2190  \u0627\u062A\u062C\u0627\u0647 \u0627\u0644\u0647\u062C\u0648\u0645",
            L"\u653B\u6483\u65B9\u5411  \u2192"));
        out.pitch_caption = std::wstring(extras_pick(
            lang,
            L"Starting XI Shape  \u00B7  #10 Captain",
            L"\u062A\u0648\u0632\u064A\u0639 \u0627\u0644\u0641\u0631\u064A\u0642  \u00B7  \u0627\u0644\u0642\u0627\u0626\u062F \u202A#10\u202C",
            L"\u51FA\u5834\u30E1\u30F3\u30D0\u30FC\u914D\u7F6E  \u00B7  \u4E3B\u5C06 #10"));
        if (out.defense_tactic == 1u) {
            out.strategy_effect_hint = std::wstring(extras_pick(
                lang,
                L"Effect: +Forward Push / -Backline Cover",
                L"\u0627\u0644\u0623\u062B\u0631: +\u0636\u063A\u0637 \u0647\u062C\u0648\u0645\u064A / -\u062A\u063A\u0637\u064A\u0629 \u062F\u0641\u0627\u0639\u064A\u0629",
                L"\u52B9\u679C: \u524D\u7DDA\u62BC\u3057\u4E0A\u3052\u2191 / \u5B88\u5099\u30AB\u30D0\u30FC\u2193"));
        } else if (out.defense_tactic == 2u) {
            out.strategy_effect_hint = std::wstring(extras_pick(
                lang,
                L"Effect: +Area Block / -Wing Overlap",
                L"\u0627\u0644\u0623\u062B\u0631: +\u062A\u0643\u062A\u0644 \u062F\u0641\u0627\u0639\u064A / -\u0645\u0633\u0627\u0646\u062F\u0629 \u0627\u0644\u0623\u0637\u0631\u0627\u0641",
                L"\u52B9\u679C: \u5B88\u5099\u30D6\u30ED\u30C3\u30AF\u2191 / \u653B\u6483\u53C2\u52A0\u2193"));
        } else if (out.wing_focus != 0u) {
            out.strategy_effect_hint = std::wstring(extras_pick(
                lang,
                L"Effect: +Flank Counter / +Midfield Balance",
                L"\u0627\u0644\u0623\u062B\u0631: +\u0645\u0631\u062A\u062F\u0627\u062A \u0627\u0644\u0623\u0637\u0631\u0627\u0641 / \u062A\u0648\u0627\u0632\u0646 \u0627\u0644\u0648\u0633\u0637",
                L"\u52B9\u679C: \u30B5\u30A4\u30C9\u901F\u653B\u2191 / \u4E2D\u76E4\u30D0\u30E9\u30F3\u30B9"));
        } else {
            out.strategy_effect_hint = std::wstring(extras_pick(
                lang,
                L"Effect: Steady Stamina / Equal Lane Spacing",
                L"\u0627\u0644\u0623\u062B\u0631: \u062A\u0648\u0627\u0632\u0646 \u0627\u0644\u0644\u064A\u0627\u0642\u0629 / \u062A\u0648\u0632\u064A\u0639 \u0645\u062A\u0633\u0627\u0648\u064D",
                L"\u52B9\u679C: \u4F53\u529B\u6E29\u5B58 / \u5747\u7B49\u30DD\u30B8\u30B7\u30E7\u30CB\u30F3\u30B0"));
        }
        out.controls_hint = std::wstring(extras_pick(
            lang,
            L"Up/Dn: Row  \u00B7  L/R: Formation/Stance  \u00B7  Enter: Apply",
            L"\u0623\u0639\u0644\u0649/\u0623\u0633\u0641\u0644: \u0627\u0644\u0628\u0646\u062F  \u00B7  \u064A\u0645\u064A\u0646/\u064A\u0633\u0627\u0631: \u0627\u0644\u062A\u0634\u0643\u064A\u0644/\u0627\u0644\u0646\u0647\u062C  \u00B7  Enter: \u062A\u0637\u0628\u064A\u0642",
            L"\u4E0A\u4E0B: \u9805\u76EE  \u00B7  \u5DE6\u53F3: \u9663\u5F62/\u6226\u8853  \u00B7  Enter: \u6C7A\u5B9A"));

        std::array<ClassicMiniPitchDot, 11u> dots{};
        if (out.formation == 4u) {
            dots[0] = {0u, 0.09f, 0.50f, true};
            dots[1] = {1u, 0.25f, 0.12f, false};
            dots[2] = {2u, 0.25f, 0.31f, false};
            dots[3] = {3u, 0.25f, 0.50f, false};
            dots[4] = {4u, 0.25f, 0.69f, false};
            dots[5] = {5u, 0.25f, 0.88f, false};
            dots[6] = {6u, 0.54f, 0.24f, false};
            dots[7] = {7u, 0.54f, 0.50f, false};
            dots[8] = {8u, 0.54f, 0.76f, false};
            dots[9] = {9u, 0.81f, 0.34f, false};
            dots[10] = {10u, 0.81f, 0.66f, false};
            if (rtl) {
                for (auto& d : dots) d.nx = 1.0f - d.nx;
            }
        } else {
            dots = classic_formation_diagram_dots(out.formation, rtl);
        }

        const auto gk_lbl = std::wstring(extras_pick(lang, L"GK", L"\u062D", L"\u5B88"));
        for (std::size_t i = 0u; i < 11u; ++i) {
            auto& mk = out.markers[i];
            mk.slot = dots[i].slot;
            mk.is_gk = dots[i].is_gk;
            mk.is_captain = (dots[i].slot == 10u);
            mk.nx = dots[i].nx;
            mk.ny = dots[i].ny;
            mk.shirt_label = mk.is_gk ? gk_lbl : std::to_wstring(static_cast<unsigned>(mk.slot));
        }
        return out;
    }

    ClassicMatchLineupScoutingView build_match_lineup_scouting_view(
        const MatchRuntimeState& state,
        const ClassicBenchState& bench,
        const ClassicMatchFlowState& flow,
        bool active_requested,
        ClassicLanguage lang,
        const ClassicNameBankOverride* name_overrides = nullptr) const {
        ClassicMatchLineupScoutingView out{};
        if (!active_requested && !preview_lineup_ && !lineup_scouting_open_) {
            return out;
        }
        const bool rtl = is_classic_rtl(lang);
        out.active = true;
        out.right_to_left = rtl;

        const auto& session = state.session;
        const auto& field = session.current.field;
        const std::uint8_t stg0 = session.experience
            ? std::min<std::uint8_t>(session.experience->opponent_stage, 33u)
            : (flow.original.stage < 34u ? flow.original.stage : std::uint8_t{0u});
        out.stage_zero_based = stg0;
        out.rival_team_id = (session.lifecycle && session.lifecycle->opponent2b && *session.lifecycle->opponent2b > 0u)
                                ? *session.lifecycle->opponent2b
                                : static_cast<std::uint8_t>(stg0 + 3u);

        const auto rtl_wrap = [rtl](std::wstring txt) -> std::wstring {
            return rtl ? (L"\u202A" + txt + L"\u202C") : txt;
        };
        const auto pos_tag_for = [&](std::uint8_t local_slot) -> std::wstring {
            if (local_slot == 0u) return std::wstring(extras_pick(lang, L"GK", L"\u062D\u0627\u0631\u0633", L"GK\u5B88"));
            if (local_slot <= 4u) return std::wstring(extras_pick(lang, L"DF", L"\u062F\u0641\u0627\u0639", L"DF\u5B88"));
            if (local_slot <= 8u) return std::wstring(extras_pick(lang, L"MF", L"\u0648\u0633\u0637", L"MF\u4E2D"));
            return std::wstring(extras_pick(lang, L"FW", L"\u0647\u062C\u0648\u0645", L"FW\u653B"));
        };
        const auto gk_short = std::wstring(extras_pick(lang, L"GK", L"\u062D", L"GK\u5B88"));

        // Identify Rival Ace (highest level among rival outfielders 12..21, breaking ties toward #10 slot 21)
        std::uint8_t ace_slot = 21u;
        std::uint8_t best_lv = 0u;
        for (std::uint8_t s = 12u; s < 22u; ++s) {
            const auto& rp = field.roster[s];
            if (rp.level > best_lv || (rp.level == best_lv && s >= 20u)) {
                best_lv = rp.level;
                ace_slot = s;
            }
        }
        const std::uint8_t home_cap_type = field.roster[10].type != 0u ? field.roster[10].type : std::uint8_t{1u};
        const std::uint8_t rival_ace_type = field.roster[ace_slot].type != 0u ? field.roster[ace_slot].type : std::uint8_t{10u};

        out.home_xi.reserve(11u);
        out.rival_xi.reserve(11u);
        for (std::uint8_t local = 0u; local < 11u; ++local) {
            const auto make_row = [&](std::uint8_t abs_slot, bool is_rival) -> ClassicLineupScoutRow {
                const auto& p = field.roster[abs_slot];
                ClassicLineupScoutRow row{};
                row.slot_id = abs_slot;
                row.player_type = p.type;
                row.level = p.level;
                row.is_gk = (local == 0u);
                row.is_captain = (!is_rival && local == 10u);
                row.is_rival_ace = (is_rival && abs_slot == ace_slot);
                row.pos_tag = pos_tag_for(local);
                row.shirt_num = row.is_gk ? gk_short : rtl_wrap(L"#" + std::to_wstring(static_cast<unsigned>(local)));
                row.player_label = p.type != 0u
                    ? classic_player_type_name(p.type, lang, name_overrides)
                    : classic_player_slot_text(abs_slot, lang);
                if (row.is_captain) {
                    row.role_or_move = std::wstring(extras_pick(
                        lang, L"CAPTAIN", L"\u0627\u0644\u0642\u0627\u0626\u062F", L"\u4E3B\u5C06"));
                } else if (row.is_rival_ace) {
                    row.role_or_move = std::wstring(extras_pick(
                        lang, L"RIVAL ACE", L"\u0646\u062C\u0645 \u0627\u0644\u062E\u0635\u0645", L"\u30A8\u30FC\u30B9"));
                } else {
                    switch (lang) {
                    case ClassicLanguage::arabic:
                        row.role_or_move = L"\u0645." + rtl_wrap(std::to_wstring(static_cast<unsigned>(p.level)));
                        break;
                    case ClassicLanguage::japanese:
                        row.role_or_move = L"\u30EC\u30D9\u30EB " + std::to_wstring(static_cast<unsigned>(p.level));
                        break;
                    case ClassicLanguage::english:
                    default:
                        row.role_or_move = L"Lv " + std::to_wstring(static_cast<unsigned>(p.level));
                        break;
                    }
                }
                return row;
            };
            out.home_xi.push_back(make_row(local, false));
            out.rival_xi.push_back(make_row(static_cast<std::uint8_t>(11u + local), true));
        }

        const std::wstring stg_ratio = rtl_wrap(std::to_wstring(static_cast<unsigned>(stg0) + 1u)) +
                                       L"/" + rtl_wrap(L"34");
        const std::wstring diff_s = localized_difficulty_name(difficulty_.id, lang);
        out.title = std::wstring(extras_pick(
            lang,
            L"PRE-MATCH STARTING XI & SCOUTING",
            L"\u0627\u0644\u062A\u0634\u0643\u064A\u0644\u0629 \u0627\u0644\u0623\u0633\u0627\u0633\u064A\u0629 \u0648\u0643\u0634\u0641 \u0627\u0644\u062E\u0635\u0645",
            L"\u30B9\u30BF\u30FC\u30C6\u30A3\u30F3\u30B0XI\u30FB\u30E9\u30A4\u30D0\u30EB\u60C5\u5831"));

        const auto cup_lbl = std::wstring(classic_campaign_cup_label(classic_campaign_cup_index(stg0), lang));
        switch (lang) {
        case ClassicLanguage::arabic:
            out.stage_diff_pill = L"\u0627\u0644\u0645\u0631\u062D\u0644\u0629 " + stg_ratio + L" \u00B7 " + cup_lbl + L" \u00B7 " + diff_s;
            out.ace_player_line = classic_player_type_name(rival_ace_type, lang, name_overrides) +
                                  L"  \u00B7  \u0645." + rtl_wrap(std::to_wstring(field.roster[ace_slot].level));
            break;
        case ClassicLanguage::japanese:
            out.stage_diff_pill = L"\u30B9\u30C6\u30FC\u30B8 " + stg_ratio + L" \u00B7 " + cup_lbl + L" \u00B7 " + diff_s;
            out.ace_player_line = classic_player_type_name(rival_ace_type, lang, name_overrides) +
                                  L"  \u00B7  \u30EC\u30D9\u30EB " + std::to_wstring(field.roster[ace_slot].level);
            break;
        case ClassicLanguage::english:
        default:
            out.stage_diff_pill = L"Stage " + stg_ratio + L" \u00B7 " + cup_lbl + L" \u00B7 " + diff_s;
            out.ace_player_line = classic_player_type_name(rival_ace_type, lang, name_overrides) +
                                  L"  \u00B7  Lv " + std::to_wstring(field.roster[ace_slot].level);
            break;
        }

        out.ace_callout_title = std::wstring(extras_pick(
            lang, L"RIVAL ACE SCOUTING", L"\u0643\u0634\u0641 \u0646\u062C\u0645 \u0627\u0644\u062E\u0635\u0645", L"\u6CE8\u76EE\u30E9\u30A4\u30D0\u30EB\u30A8\u30FC\u30B9"));
        out.ace_special_shot = std::wstring(extras_pick(
            lang, L"Signature Shot: ", L"\u0627\u0644\u062A\u0633\u062F\u064A\u062F\u0629 \u0627\u0644\u062E\u0627\u0635\u0629: ", L"\u5FC5\u6BBA\u30B7\u30E5\u30FC\u30C8: ")) +
            classic_special_move_label(static_cast<unsigned>(rival_ace_type % 3u) + 1u, lang);

        unsigned bench_cnt = 0u;
        for (const auto& b : bench.slots) {
            if (b.type != 0u) {
                ++bench_cnt;
            }
        }
        switch (lang) {
        case ClassicLanguage::arabic:
            out.starting_vs_bench_line =
                L"\u0627\u0644\u0623\u0633\u0627\u0633\u064A\u0648\u0646: " + rtl_wrap(L"11") +
                L"  \u00B7  \u0627\u0644\u0628\u062F\u0644\u0627\u0621: " +
                rtl_wrap(std::to_wstring(bench_cnt) + L"/10");
            break;
        case ClassicLanguage::japanese:
            out.starting_vs_bench_line =
                L"\u5148\u767A: 11  \u00B7  \u30D9\u30F3\u30C1: " +
                std::to_wstring(bench_cnt) + L"/10";
            break;
        case ClassicLanguage::english:
        default:
            out.starting_vs_bench_line =
                L"Starting XI: 11  \u00B7  Bench: " +
                std::to_wstring(bench_cnt) + L"/10";
            break;
        }

        out.home_header = std::wstring(extras_pick(
            lang, L"YOUR STARTING XI", L"\u062A\u0634\u0643\u064A\u0644\u0629 \u0641\u0631\u064A\u0642\u0643 (\u202A11\u202C)", L"\u5473\u65B9\u30B9\u30BF\u30E1\u30F3 (11)"));
        out.rival_header = std::wstring(extras_pick(
            lang, L"RIVAL XI SCOUTING", L"\u062A\u0634\u0643\u064A\u0644\u0629 \u0627\u0644\u062E\u0635\u0645 (\u202A11\u202C)", L"\u76F8\u624B\u30B9\u30BF\u30E1\u30F3 (11)"));
        out.controls_hint = std::wstring(extras_pick(
            lang,
            L"ENTER/Z: Kickoff  \u00B7  T: Tactics  \u00B7  D: Difficulty  \u00B7  Esc: Back",
            L"ENTER/Z: \u0631\u0643\u0644\u0629 \u0627\u0644\u0628\u062F\u0627\u064A\u0629  \u00B7  T: \u0627\u0644\u062E\u0637\u0637  \u00B7  D: \u0627\u0644\u0635\u0639\u0648\u0628\u0629  \u00B7  Esc: \u0631\u062C\u0648\u0639",
            L"ENTER/Z: \u30AD\u30C3\u30AF\u30AA\u30D5  \u00B7  T: \u4F5C\u6226  \u00B7  D: \u96E3\u6613\u5EA6  \u00B7  Esc: \u623B\u308B"));

        out.home_captain_portrait.visible = true;
        out.home_captain_portrait.active = true;
        out.home_captain_portrait.actor_id = home_cap_type;
        out.home_captain_portrait.portrait_id = "actor_" + std::to_string(static_cast<unsigned>(home_cap_type));
        out.home_captain_portrait.expression = "determined";
        out.home_captain_portrait.team_id = 0u;
        out.home_captain_portrait.away_kit = false;
        out.home_captain_portrait.mirror_horizontal = rtl;

        out.rival_ace_portrait.visible = true;
        out.rival_ace_portrait.active = true;
        out.rival_ace_portrait.actor_id = rival_ace_type;
        out.rival_ace_portrait.portrait_id = "actor_" + std::to_string(static_cast<unsigned>(rival_ace_type));
        out.rival_ace_portrait.expression = "confident";
        out.rival_ace_portrait.team_id = static_cast<std::uint8_t>(out.rival_team_id % 16u);
        out.rival_ace_portrait.away_kit = true;
        out.rival_ace_portrait.mirror_horizontal = !rtl;

        out.display_left_header = rtl ? out.rival_header : out.home_header;
        out.display_right_header = rtl ? out.home_header : out.rival_header;
        out.display_left_xi = rtl ? out.rival_xi : out.home_xi;
        out.display_right_xi = rtl ? out.home_xi : out.rival_xi;
        return out;
    }

    ClassicActionMenuCardView build_action_menu_card_view(
        const MatchRuntimeState& state,
        const MatchContent& content,
        ClassicLanguage lang,
        const ClassicNameBankOverride* name_overrides = nullptr) const;

    ClassicPenaltyShootoutView build_penalty_shootout_view(
        const MatchRuntimeState& state,
        const ClassicMatchFlowState& flow,
        ClassicLanguage lang,
        const ClassicNameBankOverride* name_overrides = nullptr,
        const MatchContent* content = nullptr) const;

    ClassicStoryCutsceneView build_story_cutscene_view(
        const MatchRuntimeState& state,
        const ClassicHostStoryController& story,
        const ClassicMatchFlowState& flow,
        ClassicLanguage lang,
        const ClassicNameBankOverride* name_overrides = nullptr) const;

    static std::wstring_view set_piece_kind_label(ClassicSetPieceKind kind, ClassicLanguage lang) noexcept {
        switch (kind) {
        case ClassicSetPieceKind::corner_kick:
            return extras_pick(lang, L"CORNER KICK", L"\u0631\u0643\u0644\u0629 \u0631\u0643\u0646\u064A\u0629", L"\u30B3\u30FC\u30CA\u30FC\u30AD\u30C3\u30AF");
        case ClassicSetPieceKind::free_kick:
            return extras_pick(lang, L"FREE KICK", L"\u0631\u0643\u0644\u0629 \u062D\u0631\u0629", L"\u30D5\u30EA\u30FC\u30AD\u30C3\u30AF");
        case ClassicSetPieceKind::goal_kick:
            return extras_pick(lang, L"GOAL KICK", L"\u0631\u0643\u0644\u0629 \u0645\u0631\u0645\u0649", L"\u30B4\u30FC\u30EB\u30AD\u30C3\u30AF");
        case ClassicSetPieceKind::throw_in:
            return extras_pick(lang, L"THROW-IN", L"\u0631\u0645\u064A\u0629 \u062A\u0645\u0631\u064A\u0631", L"\u30B9\u30ED\u30FC\u30A4\u30F3");
        case ClassicSetPieceKind::penalty_kick:
            return extras_pick(lang, L"PENALTY KICK", L"\u0631\u0643\u0644\u0629 \u062C\u0632\u0627\u0621", L"PK\u30AD\u30C3\u30AF");
        case ClassicSetPieceKind::none:
        default:
            return L"";
        }
    }

    ClassicCampaignStageBadgeView build_campaign_stage_badge(
        const MatchRuntimeState& state,
        const ClassicMatchFlowState& flow,
        ClassicLanguage lang) const {
        ClassicCampaignStageBadgeView out{};
        const bool rtl = is_classic_rtl(lang);
        const std::uint8_t stg0 =
            (campaign_loop_.intro_active() && campaign_loop_.progress().campaign.current_stage < 34u)
                ? campaign_loop_.progress().campaign.current_stage
                : (state.session.experience && state.session.experience->opponent_stage < 34u)
                    ? state.session.experience->opponent_stage
                    : (flow.original.stage > 0u && flow.original.stage < 34u)
                        ? flow.original.stage
                        : (selected_stage_ < 34u ? selected_stage_ : std::uint8_t{0u});
        out.stage_zero_based = stg0;
        out.cup_index = classic_campaign_cup_index(stg0);
        out.cup_tier_label = std::wstring(classic_campaign_cup_label(out.cup_index, lang));
        const unsigned stg1 = static_cast<unsigned>(stg0) + 1u;
        const std::wstring s_num = L"S" + std::to_wstring(stg1);
        out.stage_tag = rtl ? (L"\u202A" + s_num + L"\u202C") : s_num;
        out.badge_text = out.stage_tag + L" \u00B7 " + out.cup_tier_label;
        return out;
    }

    ClassicPauseConfigStripView build_pause_config_strip(
        const MatchRuntimeState& state,
        const ClassicMatchFlowState& flow,
        const ClassicAudioMixer& mixer,
        ClassicLanguage lang) const {
        ClassicPauseConfigStripView out{};
        const bool rtl = is_classic_rtl(lang);
        out.right_to_left = rtl;
        out.audio_muted = mixer.is_muted();
        out.difficulty_label = localized_difficulty_name(difficulty_.id, lang);
        out.shader_label = shader_label(lang);
        out.sound_label = out.audio_muted
            ? std::wstring(extras_pick(lang, L"Muted", L"\u0645\u0643\u062A\u0648\u0645", L"\u6D88\u97F3"))
            : std::wstring(extras_pick(lang, L"Sound On", L"\u0627\u0644\u0635\u0648\u062A \u0645\u0641\u0639\u0651\u0644", L"\u97F3\u58F0\u30AA\u30F3"));
        out.stage_label = build_campaign_stage_badge(state, flow, lang).badge_text;
        out.pills = {{out.difficulty_label, out.shader_label, out.sound_label, out.stage_label}};
        for (std::size_t i = 0u; i < 4u; ++i) {
            out.display_pills[i] = rtl ? out.pills[3u - i] : out.pills[i];
            if (i > 0u) out.joined_line += L" \u00B7 ";
            out.joined_line += out.display_pills[i];
        }
        return out;
    }

    ClassicSetPieceRestartPillView build_set_piece_restart_pill(
        const MatchRuntimeState& state,
        const ClassicMatchFlowState& flow,
        ClassicLanguage lang) const {
        ClassicSetPieceRestartPillView out{};
        const bool rtl = is_classic_rtl(lang);
        out.right_to_left = rtl;
        const auto& session = state.session;
        const auto phase = session.phase;

        ClassicRestartPillKind resolved = ClassicRestartPillKind::none;
        if (session.boundary_restart) {
            switch (session.boundary_restart->caller) {
            case BoundaryRestartCaller::scored_goal:
                resolved = ClassicRestartPillKind::kickoff;
                break;
            case BoundaryRestartCaller::corner:
                resolved = ClassicRestartPillKind::corner;
                break;
            case BoundaryRestartCaller::goal_kick:
            case BoundaryRestartCaller::keeper_outlet:
                resolved = ClassicRestartPillKind::goal_kick;
                break;
            case BoundaryRestartCaller::field_foul:
                resolved = ClassicRestartPillKind::free_kick;
                break;
            case BoundaryRestartCaller::throw_in:
                resolved = ClassicRestartPillKind::throw_in;
                break;
            case BoundaryRestartCaller::goal_foul:
                resolved = ClassicRestartPillKind::penalty;
                break;
            default:
                break;
            }
        } else if (phase == FieldSessionPhase::penalty_shootout_pending ||
                   flow.stage == ClassicMatchFlowStage::penalties ||
                   session.original_penalty.has_value() ||
                   phase == FieldSessionPhase::restart_goal_foul_choice ||
                   phase == FieldSessionPhase::restart_goal_foul_keeper_prepared) {
            resolved = ClassicRestartPillKind::penalty;
        } else if (phase >= FieldSessionPhase::goal_kickoff_pending &&
                   phase <= FieldSessionPhase::kickoff_control_pending) {
            resolved = ClassicRestartPillKind::kickoff;
        } else if (phase >= FieldSessionPhase::player21_corner_setup &&
                   phase <= FieldSessionPhase::player21_corner_clocked) {
            resolved = ClassicRestartPillKind::corner;
        } else if (phase == FieldSessionPhase::selected_goal_restart) {
            resolved = ClassicRestartPillKind::goal_kick;
        } else if (phase == FieldSessionPhase::selected_boundary_restart) {
            resolved = ClassicRestartPillKind::throw_in;
        } else if (phase == FieldSessionPhase::restart_foul_style_poll ||
                   phase == FieldSessionPhase::restart_taker_poll ||
                   phase == FieldSessionPhase::restart_target_poll ||
                   phase == FieldSessionPhase::restart_options ||
                   phase == FieldSessionPhase::restart_tactics ||
                   phase == FieldSessionPhase::restart_options_done) {
            resolved = ClassicRestartPillKind::free_kick;
        }

        if (resolved == ClassicRestartPillKind::none && preview_set_piece_) {
            resolved = ClassicRestartPillKind::penalty;
        }
        if (resolved == ClassicRestartPillKind::none) {
            return out;
        }
        out.active = true;
        out.kind = resolved;
        switch (resolved) {
        case ClassicRestartPillKind::kickoff:
            out.label = std::wstring(extras_pick(
                lang, L"KICKOFF", L"\u0636\u0631\u0628\u0629 \u0627\u0644\u0628\u062F\u0627\u064A\u0629", L"\u30AD\u30C3\u30AF\u30AA\u30D5"));
            break;
        case ClassicRestartPillKind::corner:
            out.label = std::wstring(extras_pick(
                lang, L"CORNER", L"\u0631\u0643\u0646\u064A\u0629", L"\u30B3\u30FC\u30CA\u30FC"));
            break;
        case ClassicRestartPillKind::goal_kick:
            out.label = std::wstring(extras_pick(
                lang, L"GOAL KICK", L"\u0636\u0631\u0628\u0629 \u0645\u0631\u0645\u0649", L"\u30B4\u30FC\u30EB\u30AD\u30C3\u30AF"));
            break;
        case ClassicRestartPillKind::free_kick:
            out.label = std::wstring(extras_pick(
                lang, L"FREE KICK", L"\u0631\u0643\u0644\u0629 \u062D\u0631\u0629", L"\u30D5\u30EA\u30FC\u30AD\u30C3\u30AF"));
            break;
        case ClassicRestartPillKind::throw_in:
            out.label = std::wstring(extras_pick(
                lang, L"THROW-IN", L"\u0631\u0645\u064A\u0629 \u062A\u0645\u0627\u0633", L"\u30B9\u30ED\u30FC\u30A4\u30F3"));
            break;
        case ClassicRestartPillKind::penalty:
        default:
            out.label = std::wstring(extras_pick(
                lang, L"PENALTY", L"\u0631\u0643\u0644\u0629 \u062C\u0632\u0627\u0621", L"PK\u30AD\u30C3\u30AF"));
            break;
        }
        return out;
    }

    ClassicSetPieceHudView build_set_piece_hud(
        const MatchRuntimeState& state,
        const ClassicMatchFlowState& flow,
        ClassicLanguage lang) const {
        ClassicSetPieceHudView out{};
        const bool rtl = is_classic_rtl(lang);
        out.right_to_left = rtl;
        const auto& session = state.session;
        const auto phase = session.phase;

        const bool is_pk_shootout =
            phase == FieldSessionPhase::penalty_shootout_pending ||
            flow.stage == ClassicMatchFlowStage::penalties ||
            session.original_penalty.has_value();

        ClassicSetPieceKind resolved = ClassicSetPieceKind::none;
        bool has_home_owner = session.current.field.ball_owner < 11u;

        if (is_pk_shootout) {
            resolved = ClassicSetPieceKind::penalty_kick;
            out.show_pk_strip = true;
            if (session.original_penalty && session.original_penalty->first_side619) {
                has_home_owner = (*session.original_penalty->first_side619 < 11u);
            } else if (flow.penalties) {
                has_home_owner = (flow.penalties->tally.current_side < 11u);
            }
        } else if (session.boundary_restart) {
            switch (session.boundary_restart->caller) {
            case BoundaryRestartCaller::corner:
                resolved = ClassicSetPieceKind::corner_kick;
                break;
            case BoundaryRestartCaller::field_foul:
                resolved = ClassicSetPieceKind::free_kick;
                break;
            case BoundaryRestartCaller::goal_foul:
                resolved = ClassicSetPieceKind::penalty_kick;
                break;
            case BoundaryRestartCaller::goal_kick:
            case BoundaryRestartCaller::keeper_outlet:
                resolved = ClassicSetPieceKind::goal_kick;
                break;
            case BoundaryRestartCaller::throw_in:
                resolved = ClassicSetPieceKind::throw_in;
                break;
            case BoundaryRestartCaller::scored_goal:
            default:
                break;
            }
        } else if (phase >= FieldSessionPhase::player21_corner_setup &&
                   phase <= FieldSessionPhase::player21_corner_clocked) {
            resolved = ClassicSetPieceKind::corner_kick;
        } else if (phase == FieldSessionPhase::selected_goal_restart) {
            resolved = ClassicSetPieceKind::goal_kick;
        } else if (phase == FieldSessionPhase::selected_boundary_restart) {
            resolved = ClassicSetPieceKind::throw_in;
        }

        const bool using_preview = (resolved == ClassicSetPieceKind::none) && preview_set_piece_;
        if (using_preview) {
            resolved = ClassicSetPieceKind::penalty_kick;
            out.show_pk_strip = true;
            has_home_owner = true;
        }
        if (resolved == ClassicSetPieceKind::none) {
            return out;
        }

        out.active = true;
        out.kind = resolved;
        out.set_piece_badge = std::wstring(set_piece_kind_label(resolved, lang));
        out.owner_badge = std::wstring(has_home_owner
            ? extras_pick(lang, L"HOME", L"\u0641\u0631\u064A\u0642\u0643", L"\u81EA\u30C1\u30FC\u30E0")
            : extras_pick(lang, L"AWAY", L"\u0627\u0644\u062E\u0635\u0645", L"\u76F8\u624B"));

        switch (resolved) {
        case ClassicSetPieceKind::corner_kick:
            out.detail_line = std::wstring(extras_pick(
                lang,
                L"Corner kick set-piece \u2014 choose pass target or direct curl",
                L"\u0631\u0643\u0644\u0629 \u0631\u0643\u0646\u064A\u0629 \u2014 \u0627\u062E\u062A\u0631 \u0645\u0633\u062A\u0644\u0645 \u0627\u0644\u0643\u0631\u0629 \u0623\u0648 \u0627\u0644\u062A\u0633\u062F\u064A\u062F",
                L"\u30B3\u30FC\u30CA\u30FC\u30AD\u30C3\u30AF \u2014 \u30D1\u30B9\u5148\u307E\u305F\u306F\u76F4\u63A5\u30B7\u30E5\u30FC\u30C8\u3092\u9078\u629E"));
            break;
        case ClassicSetPieceKind::free_kick:
            out.detail_line = std::wstring(extras_pick(
                lang,
                L"Free kick restart \u2014 set wall, pass, or shoot on goal",
                L"\u0631\u0643\u0644\u0629 \u062D\u0631\u0629 \u2014 \u0627\u062E\u062A\u0631 \u0627\u0644\u062A\u0645\u0631\u064A\u0631 \u0623\u0648 \u0627\u0644\u062A\u0633\u062F\u064A\u062F \u0646\u062D\u0648 \u0627\u0644\u0645\u0631\u0645\u0649",
                L"\u30D5\u30EA\u30FC\u30AD\u30C3\u30AF \u2014 \u30D1\u30B9\u307E\u305F\u306F\u76F4\u63A5\u30B7\u30E5\u30FC\u30C8\u3092\u9078\u629E"));
            break;
        case ClassicSetPieceKind::goal_kick:
            out.detail_line = std::wstring(extras_pick(
                lang,
                L"Goal kick / keeper outlet \u2014 select teammate target",
                L"\u0631\u0643\u0644\u0629 \u0645\u0631\u0645\u0649 \u2014 \u0627\u062E\u062A\u0631 \u0627\u0644\u0632\u0645\u064A\u0644 \u0644\u062A\u0645\u0631\u064A\u0631 \u0627\u0644\u0643\u0631\u0629",
                L"\u30B4\u30FC\u30EB\u30AD\u30C3\u30AF \u2014 \u5473\u65B9\u3078\u306E\u30D1\u30B9\u5148\u3092\u9078\u629E"));
            break;
        case ClassicSetPieceKind::throw_in:
            out.detail_line = std::wstring(extras_pick(
                lang,
                L"Sideline throw-in \u2014 pick receiver along the touchline",
                L"\u0631\u0645\u064A\u0629 \u062A\u0645\u0631\u064A\u0631 \u062C\u0627\u0646\u0628\u064A\u0629 \u2014 \u062D\u062F\u062F \u0627\u0644\u0644\u0627\u0639\u0628 \u0627\u0644\u0645\u0633\u062A\u0644\u0645",
                L"\u30B9\u30ED\u30FC\u30A4\u30F3 \u2014 \u53D7\u3051\u624B\u306E\u9078\u624B\u3092\u9078\u629E"));
            break;
        case ClassicSetPieceKind::penalty_kick:
        default:
            out.detail_line = out.show_pk_strip
                ? std::wstring(extras_pick(
                    lang,
                    L"Penalty shootout \u2014 aim shot or keeper dive (Left/Center/Right)",
                    L"\u0631\u0643\u0644\u0627\u062A \u0627\u0644\u062A\u0631\u062C\u064A\u062D \u2014 \u062D\u062F\u062F \u0632\u0627\u0648\u064A\u0629 \u0627\u0644\u062A\u0633\u062F\u064A\u062F \u0623\u0648 \u0627\u0644\u062A\u0635\u062F\u064A",
                    L"PK\u6226 \u2014 \u30B7\u30E5\u30FC\u30C8\u30FB\u30BB\u30FC\u30D6\u65B9\u5411 (\u5DE6/\u4E2D\u592E/\u53F3) \u3092\u9078\u629E"))
                : std::wstring(extras_pick(
                    lang,
                    L"Penalty kick awarded in keeper area",
                    L"\u0631\u0643\u0644\u0629 \u062C\u0632\u0627\u0621 \u062F\u0627\u062E\u0644 \u0645\u0646\u0637\u0642\u0629 \u0627\u0644\u062D\u0627\u0631\u0633",
                    L"\u30DA\u30CA\u30EB\u30C6\u30A3\u30A8\u30EA\u30A2\u5185\u306EPK\u5224\u5B9A"));
            break;
        }

        if (out.show_pk_strip) {
            std::uint8_t h_score = 0u;
            std::uint8_t a_score = 0u;
            if (using_preview) {
                out.home_pips_logical = {
                    ClassicPkPipKind::scored, ClassicPkPipKind::missed,
                    ClassicPkPipKind::scored, ClassicPkPipKind::pending, ClassicPkPipKind::pending};
                out.away_pips_logical = {
                    ClassicPkPipKind::scored, ClassicPkPipKind::pending,
                    ClassicPkPipKind::missed, ClassicPkPipKind::pending, ClassicPkPipKind::pending};
                h_score = 2u;
                a_score = 1u;
            } else if (flow.penalties) {
                std::size_t hi = 0u, ai = 0u;
                for (const auto& rec : flow.penalties->history) {
                    const auto pip = rec.goal_scored ? ClassicPkPipKind::scored : ClassicPkPipKind::missed;
                    if (rec.kicking_side < 11u) {
                        if (hi < 5u) out.home_pips_logical[hi++] = pip;
                    } else {
                        if (ai < 5u) out.away_pips_logical[ai++] = pip;
                    }
                }
                h_score = flow.penalties->tally.home_scored;
                a_score = flow.penalties->tally.away_scored;
            } else if (session.original_penalty) {
                h_score = session.original_penalty->goals610[0];
                a_score = session.original_penalty->goals610[1];
                for (std::size_t i = 0u; i < 5u && i < h_score; ++i) {
                    out.home_pips_logical[i] = ClassicPkPipKind::scored;
                }
                for (std::size_t i = 0u; i < 5u && i < a_score; ++i) {
                    out.away_pips_logical[i] = ClassicPkPipKind::scored;
                }
            }

            const std::wstring h_tag = std::wstring(extras_pick(lang, L"HOME", L"\u0641\u0631\u064A\u0642\u0643", L"\u81EA"));
            const std::wstring a_tag = std::wstring(extras_pick(lang, L"AWAY", L"\u0627\u0644\u062E\u0635\u0645", L"\u6575"));
            out.left_team_tag = rtl ? a_tag : h_tag;
            out.right_team_tag = rtl ? h_tag : a_tag;

            const auto pip_mark = [](ClassicPkPipKind p) noexcept -> wchar_t {
                switch (p) {
                case ClassicPkPipKind::scored: return L'O';
                case ClassicPkPipKind::missed: return L'X';
                case ClassicPkPipKind::pending:
                default: return L'-';
                }
            };
            for (std::size_t i = 0u; i < 5u; ++i) {
                if (rtl) {
                    out.display_left_pips[i] = out.away_pips_logical[4u - i];
                    out.display_right_pips[i] = out.home_pips_logical[4u - i];
                } else {
                    out.display_left_pips[i] = out.home_pips_logical[i];
                    out.display_right_pips[i] = out.away_pips_logical[i];
                }
                out.display_left_marks[i] = pip_mark(out.display_left_pips[i]);
                out.display_right_marks[i] = pip_mark(out.display_right_pips[i]);
            }

            const std::wstring pk_prefix = std::wstring(extras_pick(
                lang, L"PK ", L"\u062A\u0631\u062C\u064A\u062D ", L"PK\u6226 "));
            const std::wstring score_pair = rtl
                ? (L"\u202A" + std::to_wstring(a_score) + L" : " + std::to_wstring(h_score) + L"\u202C")
                : (std::to_wstring(h_score) + L" : " + std::to_wstring(a_score));
            out.pk_score_line = pk_prefix + score_pair;
        }
        return out;
    }

    ClassicCampaignCupStepperView build_campaign_cup_stepper(
        std::uint8_t stage_zero_based,
        bool campaign_completed,
        ClassicLanguage lang) const;

    ClassicAudioStatusPill build_audio_status_pill(
        const ClassicAudioMixer& mixer,
        ClassicLanguage lang) const;

    ClassicPlayerCompareView build_player_compare(
        const ClassicPlayerCompareSide& candidate,
        const std::array<std::uint16_t, 5>& candidate_stats,
        const ClassicPlayerCompareSide& baseline,
        const std::array<std::uint16_t, 5>& baseline_stats,
        ClassicLanguage lang) const;

    ClassicPlayerCompareView build_match_player_compare(
        const MatchRuntimeState& state,
        const MatchContent& content,
        std::uint8_t candidate_slot,
        bool candidate_is_reserve,
        const ClassicBenchEntry* candidate_bench,
        std::uint8_t baseline_slot,
        ClassicLanguage lang,
        const ClassicNameBankOverride* custom_names = nullptr) const;

    ClassicHotkeyFooterView build_hotkey_footer_bar(ClassicLanguage lang, bool muted = false) const;

    ClassicGoalAtmosphereFx& goal_fx() noexcept { return goal_fx_; }
    const ClassicGoalAtmosphereFx& goal_fx() const noexcept { return goal_fx_; }

    ClassicClockHudView build_clock_hud(
        const MatchRuntimeState& state,
        const ClassicMatchFlowState& flow,
        ClassicLanguage lang) const {
        ClassicClockHudView out{};
        const auto& session = state.session;
        const std::uint8_t p_raw = (session.lifecycle && session.lifecycle->period27)
            ? *session.lifecycle->period27
            : static_cast<std::uint8_t>(flow.period);
        const auto period = (p_raw <= 3u)
            ? static_cast<ClassicMatchPeriod>(p_raw)
            : flow.period;
        const std::uint16_t rem = preview_urgent_clock_
            ? std::min<std::uint16_t>(session.current.clock.remaining, 12u)
            : session.current.clock.remaining;
        out.remaining = rem;
        const bool live_pk = (flow.stage == ClassicMatchFlowStage::penalties) ||
                             (session.phase == FieldSessionPhase::penalty_shootout_pending) ||
                             session.original_penalty.has_value();
        const bool is_pk = live_pk || preview_pk_shootout_;
        const bool is_halftime = !is_pk &&
            (flow.stage == ClassicMatchFlowStage::interval ||
             (session.phase >= FieldSessionPhase::observed_period_display &&
              session.phase <= FieldSessionPhase::observed_interval_restart));
        const bool is_fulltime = !is_pk &&
            (flow.stage == ClassicMatchFlowStage::finished ||
             session.phase == FieldSessionPhase::match_result_pending);
        const bool is_et = (period == ClassicMatchPeriod::extra_first_half ||
                            period == ClassicMatchPeriod::extra_second_half);

        out.shootout = is_pk;
        out.added_or_ot =
            is_et ||
            (rem == 0u && flow.stage == ClassicMatchFlowStage::playing) ||
            (session.phase >= FieldSessionPhase::observed_period_display &&
             session.phase <= FieldSessionPhase::observed_interval_restart);
        out.urgent = (rem <= 15u) || preview_urgent_clock_;

        if (is_pk) {
            out.period_phase_label = std::wstring(extras_pick(
                lang, L"PK", L"\u0631\u0643\u0644\u0627\u062A", L"PK\u6226"));
        } else if (is_halftime) {
            out.period_phase_label = std::wstring(extras_pick(
                lang, L"HALFTIME", L"\u0627\u0633\u062A\u0631\u0627\u062D\u0629", L"\u30CF\u30FC\u30D5\u30BF\u30A4\u30E0"));
        } else if (is_fulltime) {
            out.period_phase_label = std::wstring(extras_pick(
                lang, L"FULL TIME", L"\u0646\u0647\u0627\u064A\u0629", L"\u8A66\u5408\u7D42\u4E86"));
        } else if (period == ClassicMatchPeriod::extra_first_half) {
            out.period_phase_label = std::wstring(extras_pick(
                lang, L"ET 1", L"\u0625\u0636\u0627\u0641\u064A \u0661", L"\u5EF6\u9577\u524D\u534A"));
        } else if (period == ClassicMatchPeriod::extra_second_half) {
            out.period_phase_label = std::wstring(extras_pick(
                lang, L"ET 2", L"\u0625\u0636\u0627\u0641\u064A \u0662", L"\u5EF6\u9577\u5F8C\u534A"));
        } else if (period == ClassicMatchPeriod::second_half) {
            out.period_phase_label = std::wstring(extras_pick(
                lang, L"2ND HALF", L"\u0627\u0644\u0634\u0648\u0637 \u0662", L"\u5F8C\u534A"));
        } else {
            out.period_phase_label = std::wstring(extras_pick(
                lang, L"1ST HALF", L"\u0627\u0644\u0634\u0648\u0637 \u0661", L"\u524D\u534A"));
        }

        const std::uint8_t hg = session.score ? session.score->left_goals : flow.home_goals;
        const std::uint8_t ag = session.score ? session.score->right_goals : flow.away_goals;
        const bool is_tied = (hg == ag) || (preview_pk_shootout_ && !live_pk);
        const bool is_sudden_death =
            (flow.penalties &&
             flow.penalties->tally.home_taken >= 5u &&
             flow.penalties->tally.away_taken >= 5u &&
             flow.penalties->tally.home_scored == flow.penalties->tally.away_scored) ||
            (session.original_penalty &&
             (session.original_penalty->stage == ClassicOriginalPenaltyStage::sudden_death_presentation ||
              (session.original_penalty->goals610[0] >= 5u && session.original_penalty->goals610[1] >= 5u)));
        out.tie_breaker_active = is_pk || (is_et && is_tied);
        if (out.tie_breaker_active) {
            out.tie_breaker_label = is_sudden_death
                ? std::wstring(extras_pick(
                    lang, L"SUDDEN DEATH", L"\u0627\u0644\u0647\u062F\u0641 \u0627\u0644\u0630\u0647\u0628\u064A", L"\u30B5\u30C9\u30F3\u30C7\u30B9"))
                : std::wstring(extras_pick(
                    lang, L"TIE-BREAKER", L"\u0643\u0633\u0631 \u0627\u0644\u062A\u0639\u0627\u062F\u0644", L"\u6C7A\u7740\u6226"));
        }

        if (out.shootout) {
            out.badge_label = std::wstring(extras_pick(
                lang, L"PENALTY SHOOTOUT", L"\u0631\u0643\u0644\u0627\u062A \u0627\u0644\u062A\u0631\u062C\u064A\u062D", L"PK\u6226"));
        } else if (out.urgent) {
            out.badge_label = std::wstring(extras_pick(
                lang, L"FINAL SECONDS", L"\u0627\u0644\u062B\u0648\u0627\u0646\u064A \u0627\u0644\u0623\u062E\u064A\u0631\u0629", L"\u7D42\u4E86\u9593\u8FD1"));
        } else if (out.added_or_ot) {
            out.badge_label = std::wstring(extras_pick(
                lang, L"EXTRA TIME", L"\u0627\u0644\u0648\u0642\u062A \u0627\u0644\u0625\u0636\u0627\u0641\u064A", L"\u5EF6\u9577\u6226"));
        }
        return out;
    }

    ClassicPeriodBannerView build_period_banner(
        const MatchRuntimeState& state,
        const ClassicMatchFlowState& flow,
        ClassicLanguage lang) const {
        ClassicPeriodBannerView out{};
        out.right_to_left = is_classic_rtl(lang);
        const auto& session = state.session;
        const bool in_interval =
            flow.stage == ClassicMatchFlowStage::interval ||
            (session.phase >= FieldSessionPhase::observed_period_display &&
             session.phase <= FieldSessionPhase::observed_interval_restart);
        const bool in_shootout = (flow.stage == ClassicMatchFlowStage::penalties);
        const bool in_finished =
            (flow.stage == ClassicMatchFlowStage::finished ||
             session.phase == FieldSessionPhase::match_result_pending);
        if (!in_interval && !in_shootout && !in_finished && !preview_period_banner_) {
            return out;
        }
        out.active = true;
        out.is_shootout = in_shootout;
        out.is_full_time = in_finished;
        out.is_extra_time =
            (flow.period == ClassicMatchPeriod::extra_first_half ||
             flow.period == ClassicMatchPeriod::extra_second_half) ||
            (flow.last_resolution && flow.last_resolution->next_period &&
             (*flow.last_resolution->next_period == ClassicMatchPeriod::extra_first_half ||
              *flow.last_resolution->next_period == ClassicMatchPeriod::extra_second_half));

        const std::uint8_t hg = session.score ? session.score->left_goals : flow.home_goals;
        const std::uint8_t ag = session.score ? session.score->right_goals : flow.away_goals;
        out.score_line = classic_score_text(hg, ag, lang);

        if (out.is_shootout) {
            out.period_title = std::wstring(extras_pick(
                lang, L"PENALTY SHOOTOUT", L"\u0631\u0643\u0644\u0627\u062A \u0627\u0644\u062A\u0631\u062C\u064A\u062D", L"PK\u6226"));
            out.detail_line = std::wstring(extras_pick(
                lang,
                L"Sudden-death tiebreaker after Extra Time",
                L"\u0631\u0643\u0644\u0627\u062A \u0627\u0644\u062D\u0633\u0645 \u0628\u0639\u062F \u0627\u0644\u0648\u0642\u062A \u0627\u0644\u0625\u0636\u0627\u0641\u064A",
                L"\u5EF6\u9577\u6226\u5F8C\u306EPK\u6C7A\u7740"));
            out.continue_hint = std::wstring(extras_pick(
                lang, L"Z: Kick / Save", L"Z: \u062A\u0633\u062F\u064A\u062F / \u062A\u0635\u062F\u064A", L"Z: \u30AD\u30C3\u30AF / \u30BB\u30FC\u30D6"));
        } else if (out.is_full_time) {
            out.period_title = std::wstring(classic_banner_text(ClassicBannerKind::full_time, lang));
            out.detail_line = std::wstring(extras_pick(
                lang,
                L"Final Whistle",
                L"\u0635\u0627\u0641\u0631\u0629 \u0627\u0644\u0646\u0647\u0627\u064A\u0629",
                L"\u8A66\u5408\u7D42\u4E86\u306E\u30DB\u30A4\u30C3\u30B9\u30EB"));
            out.continue_hint = std::wstring(extras_pick(
                lang, L"Enter/Z: Continue", L"Enter/Z: \u0645\u062A\u0627\u0628\u0639\u0629", L"Enter/Z: \u6B21\u3078"));
        } else if (out.is_extra_time) {
            out.period_title = std::wstring(extras_pick(
                lang, L"EXTRA TIME INTERVAL", L"\u0627\u0633\u062A\u0631\u0627\u062D\u0629 \u0627\u0644\u0648\u0642\u062A \u0627\u0644\u0625\u0636\u0627\u0641\u064A", L"\u5EF6\u9577\u6226\u30A4\u30F3\u30BF\u30FC\u30D0\u30EB"));
            out.detail_line = std::wstring(extras_pick(
                lang,
                L"Prepare squad & stamina for Extra Time",
                L"\u062C\u0647\u0651\u0632 \u0627\u0644\u062A\u0634\u0643\u064A\u0644\u0629 \u0648\u0627\u0644\u0644\u064A\u0627\u0642\u0629 \u0644\u0644\u0634\u0648\u0637 \u0627\u0644\u0625\u0636\u0627\u0641\u064A",
                L"\u5EF6\u9577\u6226\u306B\u5411\u3051\u3066\u4F5C\u6226\u30FB\u4EA4\u4EE3\u3092\u8ABF\u6574"));
            out.continue_hint = std::wstring(extras_pick(
                lang,
                L"Z/Enter: Resume  \u00B7  T: Tactics",
                L"Z/Enter: \u0645\u062A\u0627\u0628\u0639\u0629  \u00B7  T: \u0627\u0644\u062E\u0637\u0637",
                L"Z/Enter: \u518D\u958B  \u00B7  T: \u4F5C\u6226"));
        } else {
            out.period_title = std::wstring(classic_banner_text(ClassicBannerKind::halftime, lang));
            out.detail_line = std::wstring(extras_pick(
                lang,
                L"First Half Complete \u2014 Team Talk & Tactics",
                L"\u0646\u0647\u0627\u064A\u0629 \u0627\u0644\u0634\u0648\u0637 \u0627\u0644\u0623\u0648\u0644 \u2014 \u0627\u0644\u062A\u062C\u0647\u064A\u0632 \u0648\u0627\u0644\u062E\u0637\u0637",
                L"\u524D\u534A\u7D42\u4E86 \u2014 \u4F5C\u6226\u4F1A\u8B70\u30FB\u9078\u624B\u4EA4\u4EE3"));
            out.continue_hint = std::wstring(extras_pick(
                lang,
                L"Z/Enter: Start 2nd Half  \u00B7  T: Tactics",
                L"Z/Enter: \u0628\u062F\u0621 \u0627\u0644\u0634\u0648\u0637 \u0627\u0644\u062B\u0627\u0646\u064A  \u00B7  T: \u0627\u0644\u062E\u0637\u0637",
                L"Z/Enter: \u5F8C\u534A\u958B\u59CB  \u00B7  T: \u4F5C\u6226"));
        }
        return out;
    }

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

    const ClassicMatchGoalLog& goal_log() const noexcept { return goal_log_; }
    ClassicMatchGoalLog& mutable_goal_log() noexcept { return goal_log_; }
    void clear_goal_log() noexcept { goal_log_.clear(); }
    void observe_goal_log_transition(FieldSessionPhase prev_phase,
                                     std::uint8_t prev_home_goals,
                                     std::uint8_t prev_away_goals,
                                     const MatchRuntimeState& next_state) {
        goal_log_.observe_transition(prev_phase, prev_home_goals, prev_away_goals, next_state);
    }
    ClassicMatchGoalLogView build_goal_log_view(
        ClassicLanguage lang,
        const ClassicNameBankOverride* custom_names = nullptr,
        bool allow_preview = false,
        std::optional<std::uint8_t> home_goals = std::nullopt,
        std::optional<std::uint8_t> away_goals = std::nullopt) const {
        return goal_log_.build_view(lang, custom_names, allow_preview, home_goals, away_goals);
    }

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
    std::deque<std::uint64_t> highlight_timestamps_{};
    std::unique_ptr<MatchRuntimeState> live_restore_{};
    bool rewinding_ = false;
    std::size_t rewind_cursor_ = 0u;
    std::optional<std::filesystem::path> save_dir_{};
    agy::CampaignSaveSlots save_slots_{};
    ClassicSaveBrowserOverlay save_browser_{};
    ClassicReplayTheaterOverlay replay_theater_{};
    ClassicKeybindHelpOverlay keybind_help_{};
    ClassicStatsDrawerOverlay stats_drawer_{};
    ClassicSettingsOverlay settings_card_{};
    ClassicModBrowserOverlay mod_browser_{};
    ClassicDuelActionOverlay duel_overlay_{};
    ClassicCampaignLoopController campaign_loop_{};
    ClassicGamepadNavTracker gamepad_nav_{};
    bool focus_loss_paused_ = false;
    bool preview_low_guts_ = false;
    bool preview_pass_target_ = false;
    bool preview_period_banner_ = false;
    bool preview_urgent_clock_ = false;
    bool preview_muted_ = false;
    bool preview_stats_compare_ = false;
    bool preview_set_piece_ = false;
    bool preview_special_banner_ = false;
    bool preview_xp_card_ = false;
    bool preview_match_stats_ = false;
    bool preview_subs_ = false;
    bool preview_tactics_ = false;
    bool preview_lineup_ = false;
    bool lineup_scouting_open_ = false;
    bool preview_action_menu_ = false;
    bool preview_pk_shootout_ = false;
    bool preview_story_cutscene_ = false;
    std::size_t story_cutscene_page_ = 0u;
    ClassicTacticsWorkspaceTab tactics_workspace_tab_ = ClassicTacticsWorkspaceTab::formation;
    std::uint8_t wing_focus_ = 0u;
    bool offside_trap_ = false;
    ClassicGoalAtmosphereFx goal_fx_{};
    ClassicHostCustomKeybinds custom_keybinds_{};
    ClassicHostAudioSettings audio_settings_{};
    std::uint8_t selected_stage_ = 0u;
    bool frontend_active_ = false;
    agy::FrontEndShell shell_{};
    std::wstring sub_toast_text_{};
    bool sub_toast_is_error_ = false;
    ClassicPostMatchFlowStep post_match_flow_step_ = ClassicPostMatchFlowStep::result_summary;
    std::optional<ClassicAudioCueState> last_host_audio_state_{};
    std::optional<FieldSessionPhase> last_audio_phase_{};
    std::optional<std::uint64_t> last_audio_pass_seq_{};
    std::optional<std::uint8_t> last_audio_home_goals_{};
    std::optional<std::uint8_t> last_audio_away_goals_{};
    bool was_audio_shot_flight_ = false;
    ClassicEventToastKind toast_kind_ = ClassicEventToastKind::none;
    std::uint16_t toast_ttl_frames_ = 0u;
    std::wstring toast_custom_label_{};
    bool render_check_active_ = false;
    ClassicMatchGoalLog goal_log_{};
};

inline void ClassicSaveBrowserOverlay::open(const ClassicHostOfflineExtras& extras,
                                            const MatchContentIdentity& identity,
                                            ClassicLanguage lang) {
    active_ = true;
    preview_samples_active_ = false;
    delete_confirm_armed_ = false;
    status_message_.clear();
    refresh(extras, identity, lang);
}

inline void ClassicSaveBrowserOverlay::open_preview(const ClassicHostOfflineExtras& extras,
                                                    const MatchContentIdentity& identity,
                                                    ClassicLanguage lang) {
    open(extras, identity, lang);
    preview_samples_active_ = true;
    cursor_ = 1u;

    const auto make_sample = [&](std::size_t idx,
                                 std::uint8_t stage0,
                                 std::uint8_t period,
                                 std::uint8_t h_goals,
                                 std::uint8_t a_goals,
                                 std::uint16_t clk,
                                 agy::DifficultyProfileId diff) {
        auto& s = slots_[idx];
        s.slot_index = idx;
        s.display_slot = static_cast<std::uint8_t>(idx + 1u);
        s.occupied = true;
        s.has_campaign_record = true;
        s.has_match_file = true;
        s.header_valid = true;
        s.identity_matches = true;
        s.loadable = true;
        s.match_stage = stage0;
        s.period_index = period;
        s.home_goals = h_goals;
        s.away_goals = a_goals;
        s.clock_remaining = clk;
        s.difficulty = diff;
        s.saved_timestamp_utc = 1700000000ULL + static_cast<std::uint64_t>(idx) * 3600ULL;
        s.status_tag = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"OCCUPIED", L"\u0645\u062D\u0641\u0648\u0638", L"\u4FDD\u5B58\u6E08"));
    };

    if (!slots_[0].occupied) {
        make_sample(0u, 0u,  1u, 2u, 0u, 142u, agy::DifficultyProfileId::original);
        make_sample(1u, 7u,  2u, 1u, 1u,  65u, agy::DifficultyProfileId::story);
        make_sample(2u, 19u, 2u, 3u, 2u,  18u, agy::DifficultyProfileId::original);
        make_sample(3u, 33u, 4u, 4u, 1u,   0u, agy::DifficultyProfileId::hard);
    }
    for (std::size_t i = 0u; i < kSlotCount; ++i) {
        if (!slots_[i].occupied) {
            slots_[i].slot_index = i;
            slots_[i].display_slot = static_cast<std::uint8_t>(i + 1u);
            slots_[i].status_tag = std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang, L"EMPTY SLOT", L"\u062E\u0627\u0646\u0629 \u0641\u0627\u0631\u063A\u0629", L"\u7A7A\u304D\u30B9\u30ED\u30C3\u30C8"));
        }
    }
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
    delete_confirm_armed_ = false;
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
    delete_confirm_armed_ = false;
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

inline ClassicSaveBrowserResult ClassicSaveBrowserOverlay::delete_selected(
    ClassicHostOfflineExtras& extras,
    const MatchContentIdentity& identity,
    ClassicLanguage lang) {
    if (cursor_ >= kSlotCount) {
        delete_confirm_armed_ = false;
        return ClassicSaveBrowserResult::failed;
    }
    std::wstring msg;
    if (!extras.has_save_directory() || !slots_[cursor_].occupied) {
        delete_confirm_armed_ = false;
        (void)extras.delete_slot_with_status(cursor_, lang, msg);
        status_message_ = std::move(msg);
        return ClassicSaveBrowserResult::failed;
    }
    if (!delete_confirm_armed_) {
        delete_confirm_armed_ = true;
        const auto slot_txt = ClassicHostOfflineExtras::format_slot_number(cursor_, lang);
        status_message_.assign(ClassicHostOfflineExtras::extras_pick(
            lang,
            L"Press Del/Y again to delete Slot ",
            L"\u0627\u0636\u063A\u0637 \u202ADel/Y\u202C \u0645\u062C\u062F\u062F\u0627\u064B \u0644\u062D\u0630\u0641 \u0627\u0644\u062E\u0627\u0646\u0629 ",
            L"\u3082\u3046\u4E00\u5EA6 Del/Y \u3067\u30B9\u30ED\u30C3\u30C8"));
        status_message_ += slot_txt;
        status_message_ += ClassicHostOfflineExtras::extras_pick(
            lang,
            L" (Esc cancels)",
            L" (\u202AEsc\u202C \u0644\u0644\u0625\u0644\u063A\u0627\u0621)",
            L"\u3092\u524A\u9664 (Esc\u3067\u4E2D\u6B62)");
        return ClassicSaveBrowserResult::confirm_delete_pending;
    }
    delete_confirm_armed_ = false;
    const bool ok = extras.delete_slot_with_status(cursor_, lang, msg);
    status_message_ = std::move(msg);
    refresh(extras, identity, lang);
    return ok ? ClassicSaveBrowserResult::deleted : ClassicSaveBrowserResult::failed;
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
        L"Up/Down Slot \u00B7 Left/Right Mode \u00B7 S Save \u00B7 L Load \u00B7 Del Delete \u00B7 Enter/Z Apply \u00B7 Esc/F10 Close",
        L"\u0623\u0639\u0644\u0649/\u0623\u0633\u0641\u0644 \u062E\u0627\u0646\u0629 \u00B7 \u064A\u0645\u064A\u0646/\u064A\u0633\u0627\u0631 \u0627\u0644\u0648\u0636\u0639 \u00B7 S \u062D\u0641\u0638 \u00B7 L \u062A\u062D\u0645\u064A\u0644 \u00B7 Del \u062D\u0630\u0641 \u00B7 Enter/Z \u062A\u0646\u0641\u064A\u0630 \u00B7 Esc/F10 \u0625\u063A\u0644\u0627\u0642",
        L"\u4E0A\u4E0B \u30B9\u30ED\u30C3\u30C8 \u00B7 \u5DE6\u53F3 \u5207\u66FF \u00B7 S \u4FDD\u5B58 \u00B7 L \u8AAD\u8FBC \u00B7 Del \u524A\u9664 \u00B7 Enter/Z \u6C7A\u5B9A \u00B7 Esc/F10 \u9589\u3058\u308B"));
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

inline std::wstring_view classic_campaign_cup_label(std::uint8_t cup_index, ClassicLanguage lang) noexcept;

inline ClassicSaveBrowserOverlay::SlotCardView ClassicSaveBrowserOverlay::slot_card_view(
    std::size_t index,
    bool mod_active,
    ClassicLanguage lang) const {
    SlotCardView out{};
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    out.selected = (index == cursor_);
    if (index >= kSlotCount) {
        return out;
    }
    const auto& s = slots_[index];
    const auto ltr_wrap = [rtl](std::wstring txt) -> std::wstring {
        return rtl ? (L"\u202A" + txt + L"\u202C") : txt;
    };
    out.occupied = s.occupied;
    out.loadable = s.loadable || (s.occupied && !s.has_match_file);
    out.has_error = s.occupied && s.has_match_file && !s.loadable;
    out.mod_active = s.occupied && mod_active;
    out.slot_badge = ltr_wrap(L"#" + std::to_wstring(static_cast<unsigned>(s.display_slot)));
    if (out.has_error && !s.status_tag.empty()) {
        out.status_pill = s.status_tag;
    } else {
        out.status_pill = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang,
            s.occupied ? L"OCCUPIED" : L"EMPTY SLOT",
            s.occupied ? L"\u0645\u062D\u0641\u0648\u0638" : L"\u062E\u0627\u0646\u0629 \u0641\u0627\u0631\u063A\u0629",
            s.occupied ? L"\u4FDD\u5B58\u6E08" : L"\u7A7A\u304D\u30B9\u30ED\u30C3\u30C8"));
    }
    if (out.mod_active) {
        out.mod_pill = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"MOD", L"\u0625\u0636\u0627\u0641\u0629", L"\u30E2\u30C3\u30C9"));
    }

    if (!s.occupied) {
        out.stage_cup_text = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang,
            L"Empty Save Slot",
            L"\u062E\u0627\u0646\u0629 \u062D\u0641\u0638 \u0641\u0627\u0631\u063A\u0629",
            L"\u7A7A\u304D\u30BB\u30FC\u30D6\u30B9\u30ED\u30C3\u30C8"));
        out.meta_line = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang,
            L"Press S or Enter to save current match",
            L"\u0627\u0636\u063A\u0637 \u202AS\u202C \u0623\u0648 \u202AEnter\u202C \u0644\u062D\u0641\u0638 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629",
            L"S \u307E\u305F\u306F Enter \u3067\u73FE\u5728\u306E\u8A66\u5408\u3092\u4FDD\u5B58"));
        out.score_pill = L"--";
        return out;
    }

    const std::uint8_t clamped_stage = s.match_stage < 34u ? s.match_stage : std::uint8_t{33u};
    const std::wstring stg_ratio = ltr_wrap(std::to_wstring(static_cast<unsigned>(clamped_stage) + 1u) + L"/34");
    const std::wstring_view stg_pfx = ClassicHostOfflineExtras::extras_pick(
        lang, L"Stage ", L"\u0627\u0644\u0645\u0631\u062D\u0644\u0629 ", L"\u30B9\u30C6\u30FC\u30B8 ");
    const std::wstring_view cup_lbl = classic_campaign_cup_label(
        classic_campaign_cup_index(clamped_stage), lang);
    out.stage_cup_text = std::wstring(stg_pfx) + stg_ratio + L" \u00B7 " + std::wstring(cup_lbl);

    if (s.home_goals && s.away_goals) {
        out.score_pill = ltr_wrap(
            std::to_wstring(*s.home_goals) + L" : " + std::to_wstring(*s.away_goals));
    } else {
        out.score_pill = L"--";
    }

    const std::wstring_view half_lbl = [&]() -> std::wstring_view {
        switch (s.period_index) {
        case 2u:
            return ClassicHostOfflineExtras::extras_pick(lang, L"2nd Half", L"\u0627\u0644\u0634\u0648\u0637 2", L"\u5F8C\u534A");
        case 3u:
            return ClassicHostOfflineExtras::extras_pick(lang, L"ET 1st", L"\u0625\u0636\u0627\u0641\u064A 1", L"\u5EF6\u9577\u524D\u534A");
        case 4u:
            return ClassicHostOfflineExtras::extras_pick(lang, L"ET 2nd", L"\u0625\u0636\u0627\u0641\u064A 2", L"\u5EF6\u9577\u5F8C\u534A");
        case 1u:
        default:
            return ClassicHostOfflineExtras::extras_pick(lang, L"1st Half", L"\u0627\u0644\u0634\u0648\u0637 1", L"\u524D\u534A");
        }
    }();
    const std::wstring clk_lbl = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang, L"Clock ", L"\u0627\u0644\u0648\u0642\u062A ", L"\u6642\u9593 ")) +
        (s.clock_remaining ? ltr_wrap(std::to_wstring(*s.clock_remaining)) : std::wstring(L"--"));
    const std::wstring diff_lbl = ClassicHostOfflineExtras::localized_difficulty_name(s.difficulty, lang);
    out.meta_line = std::wstring(half_lbl) + L" \u00B7 " + clk_lbl + L" \u00B7 " + diff_lbl;
    if (s.saved_timestamp_utc > 0u) {
        out.meta_line += L" \u00B7 " + ClassicHostOfflineExtras::format_utc_timestamp(s.saved_timestamp_utc, lang);
    }
    return out;
}

inline bool ClassicReplayTheaterOverlay::export_clip(const ClassicHostOfflineExtras& extras,
                                                     const MatchContentIdentity& identity,
                                                     ClassicLanguage lang) {
    if (!active_ || clip_frames_.empty()) {
        return false;
    }
    if (!extras.has_save_directory() || !extras.save_directory()) {
        status_message_ = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang,
            L"Pass --save-dir PATH to export highlight clips",
            L"\u0645\u0631\u0651\u0631 --save-dir \u0644\u062A\u0635\u062F\u064A\u0631 \u0645\u0642\u0627\u0637\u0639 \u0627\u0644\u0625\u0639\u0627\u062F\u0629",
            L"--save-dir \u3092\u6307\u5B9A\u3057\u3066\u30AF\u30EA\u30C3\u30D7\u3092\u66F8\u304D\u51FA\u3057"));
        return false;
    }
    const auto dir = *extras.save_directory() / "highlights";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) {
        status_message_ = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang,
            L"Failed creating highlights folder",
            L"\u0641\u0634\u0644 \u0625\u0646\u0634\u0627\u0621 \u0645\u062C\u0644\u062F \u0627\u0644\u0645\u0642\u0627\u0637\u0639",
            L"\u30CF\u30A4\u30E9\u30A4\u30C8\u30D5\u30A9\u30EB\u30C0\u4F5C\u6210\u306B\u5931\u6557"));
        return false;
    }
    const auto* cur = displayed_state();
    if (!cur) {
        return false;
    }
    const std::uint64_t seq0 = clip_frames_.front().last_sequence;
    const std::uint64_t seq1 = clip_frames_.back().last_sequence;
    const std::string clip_name = "clip_" + std::to_string(seq0) + "_" + std::to_string(seq1) + ".cmjmatch";
    const auto clip_path = dir / clip_name;
    const auto tmp_path = dir / (clip_name + ".tmp");
    try {
        std::ostringstream encoded(std::ios::binary);
        write_match_save(encoded, *cur, identity);
        const auto bytes = encoded.str();
        {
            std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
            if (!out) {
                status_message_ = std::wstring(ClassicHostOfflineExtras::extras_pick(
                    lang,
                    L"Failed opening highlight clip file",
                    L"\u0641\u0634\u0644 \u0641\u062A\u062D \u0645\u0644\u0641 \u0627\u0644\u0645\u0642\u0637\u0639",
                    L"\u30AF\u30EA\u30C3\u30D7\u30D5\u30A1\u30A4\u30EB\u3092\u958B\u3051\u307E\u305B\u3093"));
                return false;
            }
            out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            out.flush();
            if (!out) {
                std::filesystem::remove(tmp_path, ec);
                status_message_ = std::wstring(ClassicHostOfflineExtras::extras_pick(
                    lang,
                    L"Failed writing highlight clip",
                    L"\u0641\u0634\u0644 \u0643\u062A\u0627\u0628\u0629 \u0627\u0644\u0645\u0642\u0637\u0639",
                    L"\u30AF\u30EA\u30C3\u30D7\u306E\u66F8\u8FBC\u306B\u5931\u6557"));
                return false;
            }
        }
        std::filesystem::rename(tmp_path, clip_path, ec);
        if (ec) {
            std::filesystem::remove(clip_path, ec);
            ec.clear();
            std::filesystem::rename(tmp_path, clip_path, ec);
            if (ec) {
                std::filesystem::remove(tmp_path, ec);
                status_message_ = std::wstring(ClassicHostOfflineExtras::extras_pick(
                    lang,
                    L"Failed committing highlight clip",
                    L"\u0641\u0634\u0644 \u062D\u0641\u0638 \u0627\u0644\u0645\u0642\u0637\u0639",
                    L"\u30AF\u30EA\u30C3\u30D7\u306E\u78BA\u5B9A\u306B\u5931\u6557"));
                return false;
            }
        }

        agy::ReplayLibrary lib{};
        const auto lib_path = dir / "replay_library.json";
        if (std::filesystem::exists(lib_path, ec)) {
            std::ifstream in(lib_path, std::ios::binary);
            if (in) {
                const std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                (void)agy::ReplayLibrary::parse_json(raw, lib);
            }
        }
        if (const auto* entry = controller_.loaded_replay()) {
            agy::ReplayEntry rec = *entry;
            rec.recording_id = "clip-" + std::to_string(seq0) + "-" + std::to_string(seq1);
            rec.title = "Highlight seq " + std::to_string(seq0) + ".." + std::to_string(seq1);
            (void)lib.remove_entry(rec.recording_id);
            if (lib.add_entry(rec) == agy::ReplayTheaterError::ok) {
                std::ofstream out(lib_path, std::ios::binary | std::ios::trunc);
                if (out) {
                    out << lib.serialize_json();
                }
            }
        }
    } catch (const std::exception& ex) {
        status_message_ = classic_story_utf8_to_wide(ex.what());
        return false;
    }

    const bool rtl = is_classic_rtl(lang);
    const std::wstring wclip = classic_story_utf8_to_wide(clip_name);
    const std::wstring n_txt = rtl
        ? (L"\u202A" + std::to_wstring(clip_frames_.size()) + L"\u202C")
        : std::to_wstring(clip_frames_.size());
    switch (lang) {
    case ClassicLanguage::arabic:
        status_message_ = L"\u062A\u0645 \u062A\u0635\u062F\u064A\u0631 " + n_txt + L" \u0625\u0637\u0627\u0631 \u2190 \u202A" + wclip + L"\u202C";
        break;
    case ClassicLanguage::japanese:
        status_message_ = n_txt + L"\u30D5\u30EC\u30FC\u30E0\u3092\u66F8\u304D\u51FA\u3057: " + wclip;
        break;
    case ClassicLanguage::english:
    default:
        status_message_ = L"Exported " + n_txt + L" frames -> " + wclip;
        break;
    }
    return true;
}

inline std::wstring ClassicReplayTheaterOverlay::title_text(ClassicLanguage lang) const {
    return std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"REPLAY THEATER (F11)",
        L"\u0645\u0633\u0631\u062D \u0627\u0644\u0625\u0639\u0627\u062F\u0629 (\u202AF11\u202C)",
        L"\u30EA\u30D7\u30EC\u30A4\u30B7\u30A2\u30BF\u30FC (F11)"));
}

inline std::wstring ClassicReplayTheaterOverlay::speed_label(ClassicLanguage lang) const {
    (void)lang;
    switch (controller_.speed()) {
    case agy::ReplayPlaybackSpeed::quarter_0_25x: return L"0.25x";
    case agy::ReplayPlaybackSpeed::half_0_5x: return L"0.5x";
    case agy::ReplayPlaybackSpeed::double_2x: return L"2.0x";
    case agy::ReplayPlaybackSpeed::quadruple_4x: return L"4.0x";
    case agy::ReplayPlaybackSpeed::normal_1x:
    default: return L"1.0x";
    }
}

inline ClassicReplayTheaterOverlay::TimelineView ClassicReplayTheaterOverlay::build_timeline_view(
    ClassicLanguage lang) const {
    TimelineView out{};
    if (!active_) {
        return out;
    }
    const bool rtl = is_classic_rtl(lang);
    const auto rtl_wrap = [rtl](std::wstring txt) -> std::wstring {
        return rtl ? (L"\u202A" + txt + L"\u202C") : txt;
    };
    out.active = true;
    out.playing = controller_.is_playing();
    out.right_to_left = rtl;
    const std::uint32_t total = static_cast<std::uint32_t>(clip_frames_.size());
    const std::uint32_t max_idx = total > 0u ? (total - 1u) : 0u;
    const std::uint32_t cur = std::min(controller_.current_frame(), max_idx);
    out.current_frame = cur;
    out.total_frames = total;
    out.progress_pct = (total <= 1u)
        ? std::uint8_t{100u}
        : static_cast<std::uint8_t>((static_cast<std::uint64_t>(cur) * 100u) / static_cast<std::uint64_t>(max_idx));
    out.play_pause_badge = out.playing
        ? std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"PLAYING", L"\u0642\u064A\u062F \u0627\u0644\u062A\u0634\u063A\u064A\u0644", L"\u518D\u751F\u4E2D"))
        : std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"PAUSED", L"\u0645\u062A\u0648\u0642\u0641", L"\u4E00\u6642\u505C\u6B62"));
    out.speed_badge = rtl_wrap(speed_label(lang));
    out.range_start_label = rtl_wrap(L"0");
    out.range_end_label = rtl_wrap(std::to_wstring(max_idx));
    out.frame_counter_label = rtl_wrap(
        std::to_wstring(cur) + L"/" + std::to_wstring(max_idx) +
        L" \u00B7 " + std::to_wstring(out.progress_pct) + L"%");

    for (const auto& bm : controller_.sorted_bookmarks()) {
        TimelineTick tick{};
        tick.frame_index = std::min(bm.frame_index, max_idx);
        tick.kind = bm.kind;
        tick.ratio = (max_idx == 0u)
            ? 0.0
            : (static_cast<double>(tick.frame_index) / static_cast<double>(max_idx));
        out.bookmark_ticks.push_back(tick);
    }
    return out;
}

inline std::wstring ClassicReplayTheaterOverlay::status_line_text(ClassicLanguage lang) const {
    const bool rtl = is_classic_rtl(lang);
    const auto state_lbl = controller_.is_playing()
        ? ClassicHostOfflineExtras::extras_pick(lang, L"PLAYING", L"\u0642\u064A\u062F \u0627\u0644\u062A\u0634\u063A\u064A\u0644", L"\u518D\u751F\u4E2D")
        : ClassicHostOfflineExtras::extras_pick(lang, L"PAUSED", L"\u0645\u062A\u0648\u0642\u0641", L"\u4E00\u6642\u505C\u6B62");
    const std::uint32_t cur1 = clip_frames_.empty() ? 0u : (controller_.current_frame() + 1u);
    const std::uint32_t tot = static_cast<std::uint32_t>(clip_frames_.size());
    const std::wstring ratio = rtl
        ? (L"\u202A" + std::to_wstring(cur1) + L"/" + std::to_wstring(tot) + L"\u202C")
        : (std::to_wstring(cur1) + L"/" + std::to_wstring(tot));
    const std::wstring spd = rtl ? (L"\u202A" + speed_label(lang) + L"\u202C") : speed_label(lang);
    switch (lang) {
    case ClassicLanguage::arabic:
        return std::wstring(state_lbl) + L"  \u00B7  \u0627\u0644\u0625\u0637\u0627\u0631 " + ratio + L"  \u00B7  \u0627\u0644\u0633\u0631\u0639\u0629 " + spd;
    case ClassicLanguage::japanese:
        return std::wstring(state_lbl) + L"  \u00B7  \u30D5\u30EC\u30FC\u30E0 " + ratio + L"  \u00B7  \u901F\u5EA6 " + spd;
    case ClassicLanguage::english:
    default:
        return std::wstring(state_lbl) + L"  \u00B7  Frame " + ratio + L"  \u00B7  Speed " + spd;
    }
}

inline std::wstring ClassicReplayTheaterOverlay::scrubber_line_text(ClassicLanguage lang, std::size_t bar_slots) const {
    const bool rtl = is_classic_rtl(lang);
    const std::size_t total = clip_frames_.size();
    const std::size_t head = (total <= 1u)
        ? 0u
        : (static_cast<std::size_t>(controller_.current_frame()) * (bar_slots - 1u)) / (total - 1u);
    std::wstring bar = L"[";
    for (std::size_t i = 0u; i < bar_slots; ++i) {
        const std::size_t slot = rtl ? (bar_slots - 1u - i) : i;
        if (slot == head) {
            bar.push_back(L'\u25C6');
        } else if (slot < head) {
            bar.push_back(L'=');
        } else {
            bar.push_back(L'-');
        }
    }
    bar.push_back(L']');
    const unsigned pct = (total <= 1u) ? 100u : static_cast<unsigned>((static_cast<std::size_t>(controller_.current_frame()) * 100u) / (total - 1u));
    const std::wstring pct_s = rtl ? (L"\u202A" + std::to_wstring(pct) + L"%\u202C") : (std::to_wstring(pct) + L"%");
    const std::wstring marks = rtl
        ? (L"\u202A" + std::to_wstring(controller_.sorted_bookmarks().size()) + L"\u202C")
        : std::to_wstring(controller_.sorted_bookmarks().size());
    switch (lang) {
    case ClassicLanguage::arabic:
        return L"\u202A" + bar + L"\u202C  " + pct_s + L"  \u00B7  \u0639\u0644\u0627\u0645\u0627\u062A: " + marks;
    case ClassicLanguage::japanese:
        return bar + L"  " + pct_s + L"  \u00B7  \u30DE\u30FC\u30AF: " + marks;
    case ClassicLanguage::english:
    default:
        return bar + L"  " + pct_s + L"  \u00B7  Marks: " + marks;
    }
}

inline std::wstring ClassicReplayTheaterOverlay::frame_detail_text(ClassicLanguage lang) const {
    const auto* st = displayed_state();
    if (!st) {
        return {};
    }
    const bool rtl = is_classic_rtl(lang);
    const std::uint8_t hg = st->session.score ? st->session.score->left_goals : 0u;
    const std::uint8_t ag = st->session.score ? st->session.score->right_goals : 0u;
    const auto clk = st->session.current.clock.remaining;
    const std::wstring seq = rtl ? (L"\u202A#" + std::to_wstring(st->last_sequence) + L"\u202C")
                                 : (L"#" + std::to_wstring(st->last_sequence));
    const std::wstring clk_s = rtl ? (L"\u202A" + std::to_wstring(clk) + L"\u202C") : std::to_wstring(clk);
    switch (lang) {
    case ClassicLanguage::arabic:
        return classic_score_text(hg, ag, lang) + L"  \u00B7  \u0627\u0644\u0648\u0642\u062A " + clk_s + L"  \u00B7  \u0627\u0644\u062E\u0637\u0648\u0629 " + seq;
    case ClassicLanguage::japanese:
        return classic_score_text(hg, ag, lang) + L"  \u00B7  \u6642\u9593 " + clk_s + L"  \u00B7  Seq " + seq;
    case ClassicLanguage::english:
    default:
        return classic_score_text(hg, ag, lang) + L"  \u00B7  Clock " + clk_s + L"  \u00B7  Seq " + seq;
    }
}

inline std::wstring ClassicReplayTheaterOverlay::clip_tag_label(HighlightClipSlotMeta::Tag tag,
                                                                 ClassicLanguage lang) {
    switch (tag) {
    case HighlightClipSlotMeta::Tag::goal:
        return std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Goal", L"\u0647\u062F\u0641", L"\u30B4\u30FC\u30EB"));
    case HighlightClipSlotMeta::Tag::halftime:
        return std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Halftime", L"\u0646\u0647\u0627\u064A\u0629 \u0627\u0644\u0634\u0648\u0637", L"\u30CF\u30FC\u30D5\u30BF\u30A4\u30E0"));
    case HighlightClipSlotMeta::Tag::full_time:
        return std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Full-Time", L"\u0646\u0647\u0627\u064A\u0629 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629", L"\u30D5\u30EB\u30BF\u30A4\u30E0"));
    case HighlightClipSlotMeta::Tag::kickoff:
    default:
        return std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Kickoff", L"\u0631\u0643\u0644\u0629 \u0627\u0644\u0628\u062F\u0627\u064A\u0629", L"\u30AD\u30C3\u30AF\u30AA\u30D5"));
    }
}

inline std::wstring ClassicReplayTheaterOverlay::clip_meta_line_text(ClassicLanguage lang,
                                                                      bool auto_replay_on_goal) const {
    const bool rtl = is_classic_rtl(lang);
    const std::size_t idx = current_clip_slot_index();
    const std::size_t total = std::max<std::size_t>(1u, clip_slots_.size());
    const auto* slot = active_clip_slot();
    const auto tag_s = slot ? clip_tag_label(slot->tag, lang)
                            : clip_tag_label(HighlightClipSlotMeta::Tag::kickoff, lang);
    const std::wstring ts_s = slot
        ? ClassicHostOfflineExtras::format_utc_timestamp(slot->timestamp_utc, lang)
        : std::wstring(L"--");
    const std::wstring ratio = rtl
        ? (L"\u202A" + std::to_wstring(idx + 1u) + L"/" + std::to_wstring(total) + L"\u202C")
        : (std::to_wstring(idx + 1u) + L"/" + std::to_wstring(total));
    const auto auto_s = auto_replay_on_goal
        ? ClassicHostOfflineExtras::extras_pick(lang, L"ON", L"\u0645\u0641\u0639\u0651\u0644", L"\u30AA\u30F3")
        : ClassicHostOfflineExtras::extras_pick(lang, L"OFF", L"\u0645\u0639\u0637\u0651\u0644", L"\u30AA\u30D5");
    switch (lang) {
    case ClassicLanguage::arabic:
        return L"\u0627\u0644\u0645\u0642\u0637\u0639 " + ratio + L" [" + tag_s + L"]  \u00B7  " + ts_s +
               L"  \u00B7  \u062A\u0644\u0642\u0627\u0626\u064A(\u0647\u062F\u0641): " + std::wstring(auto_s);
    case ClassicLanguage::japanese:
        return L"\u30AF\u30EA\u30C3\u30D7 " + ratio + L" [" + tag_s + L"]  \u00B7  " + ts_s +
               L"  \u00B7  \u81EA\u52D5\u518D\u751F: " + std::wstring(auto_s);
    case ClassicLanguage::english:
    default:
        return L"Clip " + ratio + L" [" + tag_s + L"]  \u00B7  " + ts_s +
               L"  \u00B7  Auto-Goal: " + std::wstring(auto_s);
    }
}

inline std::wstring ClassicReplayTheaterOverlay::controls_hint_text(ClassicLanguage lang) const {
    return std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"Space Play/Pause \u00B7 \u2190/\u2192 Step \u00B7 LB/RB Clip \u00B7 J/K Goal \u00B7 Tab Speed \u00B7 G Auto \u00B7 E Export \u00B7 Esc Close",
        L"Space \u062A\u0634\u063A\u064A\u0644/\u0625\u064A\u0642\u0627\u0641 \u00B7 \u2190/\u2192 \u062E\u0637\u0648\u0629 \u00B7 LB/RB \u0645\u0642\u0637\u0639 \u00B7 J/K \u0647\u062F\u0641 \u00B7 Tab \u0633\u0631\u0639\u0629 \u00B7 G \u062A\u0644\u0642\u0627\u0626\u064A \u00B7 E \u062A\u0635\u062F\u064A\u0631 \u00B7 Esc \u0625\u063A\u0644\u0627\u0642",
        L"Space \u518D\u751F/\u505C\u6B62 \u00B7 \u2190/\u2192 \u30B3\u30DE \u00B7 LB/RB \u533A\u9593 \u00B7 J/K \u30B4\u30FC\u30EB \u00B7 Tab \u901F\u5EA6 \u00B7 G \u81EA\u52D5 \u00B7 E \u66F8\u51FA \u00B7 Esc \u9589\u3058\u308B"));
}

inline std::size_t ClassicReplayTheaterOverlay::goal_bookmark_count() const noexcept {
    std::size_t count = 0u;
    for (const auto& bm : controller_.sorted_bookmarks()) {
        if (bm.kind == agy::ReplayBookmarkKind::goal) {
            ++count;
        }
    }
    return count;
}

inline std::wstring ClassicReplayTheaterOverlay::localized_rate_label(ClassicLanguage lang) const {
    std::wstring rate;
    switch (controller_.speed()) {
    case agy::ReplayPlaybackSpeed::quarter_0_25x: rate = L"0.25x"; break;
    case agy::ReplayPlaybackSpeed::half_0_5x:    rate = L"0.5x"; break;
    case agy::ReplayPlaybackSpeed::double_2x:    rate = L"2x"; break;
    case agy::ReplayPlaybackSpeed::quadruple_4x: rate = L"4x"; break;
    case agy::ReplayPlaybackSpeed::normal_1x:
    default:                                     rate = L"1x"; break;
    }
    switch (lang) {
    case ClassicLanguage::arabic:
        return L"\u0627\u0644\u0633\u0631\u0639\u0629 \u202A" + rate + L"\u202C";
    case ClassicLanguage::japanese:
        return L"\u518D\u751F\u901F\u5EA6 " + rate;
    case ClassicLanguage::english:
    default:
        return std::wstring(L"Rate ") + rate;
    }
}

inline bool ClassicReplayTheaterOverlay::jump_goal_bookmark(int dir, ClassicLanguage lang) noexcept {
    if (!active_ || clip_frames_.empty()) {
        return false;
    }
    controller_.pause();
    const std::uint32_t cur = controller_.current_frame();
    std::size_t total_goals = 0u;
    bool has_prev = false;
    std::size_t prev_idx = 0u;
    std::uint32_t prev_frame = 0u;
    bool has_next = false;
    std::size_t next_idx = 0u;
    std::uint32_t next_frame = 0u;
    std::uint32_t first_frame = 0u;
    std::uint32_t last_frame = 0u;
    std::uint32_t prev_seen = 0u;
    bool have_seen = false;

    for (const auto& bm : controller_.sorted_bookmarks()) {
        if (bm.kind != agy::ReplayBookmarkKind::goal) {
            continue;
        }
        const std::uint32_t frame = bm.frame_index;
        if (have_seen && frame == prev_seen) {
            continue;
        }
        have_seen = true;
        prev_seen = frame;
        if (total_goals == 0u) {
            first_frame = frame;
        }
        last_frame = frame;
        if (frame < cur) {
            has_prev = true;
            prev_idx = total_goals;
            prev_frame = frame;
        } else if (!has_next && frame > cur) {
            has_next = true;
            next_idx = total_goals;
            next_frame = frame;
        }
        ++total_goals;
    }
    if (total_goals == 0u) {
        for (const auto& slot : clip_slots_) {
            if (slot.tag != HighlightClipSlotMeta::Tag::goal) {
                continue;
            }
            const std::uint32_t frame = slot.frame_index;
            if (have_seen && frame == prev_seen) {
                continue;
            }
            have_seen = true;
            prev_seen = frame;
            if (total_goals == 0u) {
                first_frame = frame;
            }
            last_frame = frame;
            if (frame < cur) {
                has_prev = true;
                prev_idx = total_goals;
                prev_frame = frame;
            } else if (!has_next && frame > cur) {
                has_next = true;
                next_idx = total_goals;
                next_frame = frame;
            }
            ++total_goals;
        }
    }
    if (total_goals == 0u) {
        status_message_ = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang,
            L"No goal bookmarks in clip",
            L"\u0644\u0627 \u062A\u0648\u062C\u062F \u0639\u0644\u0627\u0645\u0627\u062A \u0623\u0647\u062F\u0627\u0641 \u0641\u064A \u0627\u0644\u0645\u0642\u0637\u0639",
            L"\u30B4\u30FC\u30EB\u30DE\u30FC\u30AB\u30FC\u304C\u3042\u308A\u307E\u305B\u3093"));
        return false;
    }

    std::size_t pick_idx = 0u;
    std::uint32_t target = 0u;
    if (dir < 0) {
        if (has_prev) {
            pick_idx = prev_idx;
            target = prev_frame;
        } else {
            pick_idx = total_goals - 1u;
            target = last_frame;
        }
    } else {
        if (has_next) {
            pick_idx = next_idx;
            target = next_frame;
        } else {
            pick_idx = 0u;
            target = first_frame;
        }
    }
    (void)controller_.seek_frame(target);

    const bool rtl = is_classic_rtl(lang);
    const std::wstring ratio = std::to_wstring(pick_idx + 1u) + L"/" + std::to_wstring(total_goals);
    const std::wstring frame_s = std::to_wstring(target + 1u);
    const std::wstring w_ratio = rtl ? (L"\u202A" + ratio + L"\u202C") : ratio;
    const std::wstring w_frame = rtl ? (L"\u202A" + frame_s + L"\u202C") : frame_s;
    switch (lang) {
    case ClassicLanguage::arabic:
        status_message_ = L"\u0647\u062F\u0641 " + w_ratio + L" \u00B7 \u0625\u0637\u0627\u0631 " + w_frame;
        break;
    case ClassicLanguage::japanese:
        status_message_ = L"\u30B4\u30FC\u30EB " + w_ratio + L" \u00B7 \u30D5\u30EC\u30FC\u30E0 " + w_frame;
        break;
    case ClassicLanguage::english:
    default:
        status_message_ = L"Goal " + w_ratio + L" \u00B7 Frame " + w_frame;
        break;
    }
    return true;
}

inline void ClassicKeybindHelpOverlay::scroll_rows(int delta) noexcept {
    if (listening_) {
        return;
    }
    const int next = static_cast<int>(scroll_offset_) + delta;
    const int max_off = static_cast<int>(max_scroll_offset());
    scroll_offset_ = static_cast<std::size_t>(std::clamp(next, 0, max_off));
}

inline std::wstring ClassicKeybindHelpOverlay::rows_window_label(ClassicLanguage lang) const {
    const std::size_t first1 = scroll_offset_ + 1u;
    const std::size_t last1 = std::min<std::size_t>(scroll_offset_ + kVisibleRowCount, kTotalRowCount);
    const std::wstring span =
        std::to_wstring(first1) + L"-" + std::to_wstring(last1) + L"/" + std::to_wstring(kTotalRowCount);
    switch (lang) {
    case ClassicLanguage::arabic:
        return L"\u0627\u0644\u0635\u0641\u0648\u0641 \u202A" + span + L"\u202C";
    case ClassicLanguage::japanese:
        return L"\u8868\u793A " + span;
    case ClassicLanguage::english:
    default:
        return L"Rows " + span;
    }
}

inline void ClassicKeybindHelpOverlay::begin_listening(ClassicLanguage lang) {
    listening_ = true;
    scroll_offset_ = 0u;
    status_is_error_ = false;
    last_feedback_ = ClassicKeybindFeedbackKind::none;
    status_message_ = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"Press any new key (A-Z, 0-9, Space, Tab) or Esc to cancel...",
        L"\u0627\u0636\u063A\u0637 \u0623\u064A \u0645\u0641\u062A\u0627\u062D \u062C\u062F\u064A\u062F (\u202AA-Z, 0-9, Space, Tab\u202C) \u0623\u0648 \u202AEsc\u202C \u0644\u0644\u0625\u0644\u063A\u0627\u0621...",
        L"\u65B0\u3057\u3044\u30AD\u30FC\u3092\u62BC\u3057\u3066\u304F\u3060\u3055\u3044 (Esc \u3067\u30AD\u30E3\u30F3\u30BB\u30EB)"));
}

inline bool ClassicKeybindHelpOverlay::handle_listen_key(std::uint16_t code,
                                                         ClassicHostOfflineExtras& extras,
                                                         ClassicInputMap& input_map,
                                                         ClassicLanguage lang) {
    if (!listening_) {
        return false;
    }
    if (code == 0x1Bu) { // Escape cancels listening
        cancel_listening();
        return false;
    }
    if (!ClassicHostCustomKeybinds::is_supported_bind_code(code)) {
        set_status_feedback(
            ClassicHostOfflineExtras::keybind_feedback_message(
                ClassicKeybindFeedbackKind::rejected_reserved, code, lang),
            true,
            ClassicKeybindFeedbackKind::rejected_reserved);
        extras.notify_keybind_feedback(ClassicKeybindFeedbackKind::rejected_reserved, code, lang);
        listening_ = false;
        return false;
    }
    auto candidate = extras.custom_keybinds();
    for (std::size_t idx = 0u; idx < ClassicHostCustomKeybinds::kRebindableCount; ++idx) {
        if (idx != cursor_ && candidate.slot_code(idx) == code) {
            set_status_feedback(
                ClassicHostOfflineExtras::keybind_feedback_message(
                    ClassicKeybindFeedbackKind::rejected_duplicate, code, lang),
                true,
                ClassicKeybindFeedbackKind::rejected_duplicate);
            extras.notify_keybind_feedback(ClassicKeybindFeedbackKind::rejected_duplicate, code, lang);
            listening_ = false;
            return false;
        }
    }
    candidate.set_slot_code(cursor_, code);
    try {
        candidate.apply_to_input_map(input_map);
    } catch (...) {
        set_status_feedback(
            ClassicHostOfflineExtras::keybind_feedback_message(
                ClassicKeybindFeedbackKind::rejected_invalid_update, code, lang),
            true,
            ClassicKeybindFeedbackKind::rejected_invalid_update);
        extras.notify_keybind_feedback(ClassicKeybindFeedbackKind::rejected_invalid_update, code, lang);
        listening_ = false;
        return false;
    }
    extras.mutable_custom_keybinds() = candidate;
    (void)extras.save_keybinds_if_configured();
    listening_ = false;
    set_status_feedback(
        ClassicHostOfflineExtras::keybind_feedback_message(
            ClassicKeybindFeedbackKind::rebound_ok, code, lang),
        false,
        ClassicKeybindFeedbackKind::rebound_ok);
    extras.notify_keybind_feedback(ClassicKeybindFeedbackKind::rebound_ok, code, lang);
    return true;
}

inline void ClassicKeybindHelpOverlay::reset_to_defaults(ClassicHostOfflineExtras& extras,
                                                       ClassicInputMap& input_map,
                                                       ClassicLanguage lang) {
    listening_ = false;
    scroll_offset_ = 0u;
    ClassicHostCustomKeybinds defaults{};
    defaults.apply_to_input_map(input_map);
    extras.mutable_custom_keybinds() = defaults;
    (void)extras.save_keybinds_if_configured();
    set_status_feedback(
        ClassicHostOfflineExtras::keybind_feedback_message(
            ClassicKeybindFeedbackKind::reset_ok, 0u, lang),
        false,
        ClassicKeybindFeedbackKind::reset_ok);
    extras.notify_keybind_feedback(ClassicKeybindFeedbackKind::reset_ok, 0u, lang);
}

inline std::wstring ClassicKeybindHelpOverlay::format_physical_key_name(std::uint16_t code, ClassicLanguage lang) {
    switch (code) {
    case 0x25: return std::wstring(ClassicHostOfflineExtras::extras_pick(lang, L"Left", L"\u064A\u0633\u0627\u0631", L"\u5DE6"));
    case 0x26: return std::wstring(ClassicHostOfflineExtras::extras_pick(lang, L"Up", L"\u0623\u0639\u0644\u0649", L"\u4E0A"));
    case 0x27: return std::wstring(ClassicHostOfflineExtras::extras_pick(lang, L"Right", L"\u064A\u0645\u064A\u0646", L"\u53F3"));
    case 0x28: return std::wstring(ClassicHostOfflineExtras::extras_pick(lang, L"Down", L"\u0623\u0633\u0641\u0644", L"\u4E0B"));
    case 0x0D: return L"Enter";
    case 0x10:
    case 0xA1: return L"Shift";
    case 0x09: return L"Tab";
    case 0x08: return L"Bksp";
    case 0x20: return L"Space";
    default:
        if ((code >= 'A' && code <= 'Z') || (code >= '0' && code <= '9')) {
            return std::wstring(1u, static_cast<wchar_t>(code));
        }
        return L"#" + std::to_wstring(code);
    }
}

inline std::vector<ClassicKeybindHelpOverlay::Row> ClassicKeybindHelpOverlay::build_rows(
    const ClassicInputMap* input_map,
    const ClassicHostCustomKeybinds* custom,
    ClassicLanguage lang) const {
    const auto bound_for = [&](ClassicPadButton btn, std::wstring fallback) -> std::wstring {
        if (!input_map) {
            return fallback;
        }
        for (auto it = input_map->bindings.rbegin(); it != input_map->bindings.rend(); ++it) {
            if (it->button == btn && it->physical_code != 0u && it->physical_code != 0xFFu) {
                return format_physical_key_name(it->physical_code, lang);
            }
        }
        return fallback;
    };
    const std::wstring confirm_k = custom ? format_physical_key_name(custom->confirm_vk, lang)
                                          : bound_for(ClassicPadButton::a, L"Z");
    const std::wstring cancel_k = custom ? format_physical_key_name(custom->cancel_vk, lang)
                                         : bound_for(ClassicPadButton::b, L"X");
    const std::wstring pause_k = custom ? format_physical_key_name(custom->pause_vk, lang) : L"Space";
    const std::wstring speed_k = custom ? format_physical_key_name(custom->speed_tab_vk, lang)
                                        : bound_for(ClassicPadButton::select, L"Tab");
    const std::wstring tactics_k = custom ? format_physical_key_name(custom->tactics_vk, lang) : L"T";
    const std::wstring password_k = custom ? format_physical_key_name(custom->password_vk, lang) : L"P";
    const auto slot_badge = [&](std::size_t idx, const std::wstring& k) -> std::wstring {
        if (listening_ && cursor_ == idx) {
            return std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang, L"[PRESS KEY]", L"[\u0627\u0636\u063A\u0637 \u0645\u0641\u062A\u0627\u062D]", L"[\u30AD\u30FC\u5165\u529B]"));
        }
        return k;
    };

    return {
        {slot_badge(0u, confirm_k + L" / Enter"), std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Confirm / Cutscene & Subs", L"\u062A\u0623\u0643\u064A\u062F / \u0645\u062A\u0627\u0628\u0639\u0629 \u0627\u0644\u0645\u0634\u0647\u062F \u0648\u0627\u0644\u062A\u0628\u062F\u064A\u0644\u0627\u062A", L"\u6C7A\u5B9A / \u4F1A\u8A71\u30FB\u4EA4\u4EE3\u3092\u9032\u3081\u308B")),
            std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang, L"Pad: A", L"\u064A\u062F: \u202AA\u202C", L"\u30D1\u30C3\u30C9: A")),
            true, cursor_ == 0u},
        {slot_badge(1u, cancel_k + std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L" / Esc", L" / \u0623\u0648 \u202AEsc\u202C", L" / \u307E\u305F\u306F Esc"))), std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Back / Skip / Action Menu", L"\u0631\u062C\u0648\u0639 / \u062A\u062E\u0637\u064A / \u0642\u0627\u0626\u0645\u0629 \u0627\u0644\u0623\u0648\u0627\u0645\u0631", L"\u623B\u308B / \u30B9\u30AD\u30C3\u30D7 / \u30B3\u30DE\u30F3\u30C9")),
            std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang, L"Pad: B", L"\u064A\u062F: \u202AB\u202C", L"\u30D1\u30C3\u30C9: B")),
            true, cursor_ == 1u},
        {slot_badge(2u, pause_k), std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Pause / Replay Play-Pause", L"\u0625\u064A\u0642\u0627\u0641 \u0645\u0624\u0642\u062A / \u062A\u0634\u063A\u064A\u0644 \u0627\u0644\u0625\u0639\u0627\u062F\u0629", L"\u4E00\u6642\u505C\u6B62 / \u30EA\u30D7\u30EC\u30A4\u518D\u751F")),
            std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang, L"Pad: Start", L"\u064A\u062F: \u202AStart\u202C", L"\u30D1\u30C3\u30C9: Start")),
            true, cursor_ == 2u},
        {slot_badge(3u, speed_k + L" / Q / E"), std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Tactics Tabs / Replay Seek", L"\u062A\u0628\u0648\u064A\u0628\u0627\u062A \u0627\u0644\u062A\u0643\u062A\u064A\u0643 / \u062A\u0646\u0642\u0644 \u0627\u0644\u0625\u0639\u0627\u062F\u0629", L"\u6226\u8853\u30BF\u30D6 / \u30EA\u30D7\u30EC\u30A4\u9001\u308A")),
            std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang, L"Pad: LB/RB", L"\u064A\u062F: \u202ALB/RB\u202C", L"\u30D1\u30C3\u30C9: LB/RB")),
            true, cursor_ == 3u},
        {slot_badge(4u, tactics_k), std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Open Tactics / Subs overlay", L"\u0641\u062A\u062D \u0642\u0627\u0626\u0645\u0629 \u0627\u0644\u062A\u0643\u062A\u064A\u0643 \u0648\u0627\u0644\u062A\u0628\u062F\u064A\u0644\u0627\u062A", L"\u6226\u8853\u30FB\u4EA4\u4EE3\u30E1\u30CB\u30E5\u30FC")),
            std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang, L"Pad: X", L"\u064A\u062F: \u202AX\u202C", L"\u30D1\u30C3\u30C9: X")),
            true, cursor_ == 4u},
        {slot_badge(5u, password_k + L" / D"), std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"NES Password / Difficulty", L"\u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631 / \u0645\u0633\u062A\u0648\u0649 \u0627\u0644\u0635\u0639\u0648\u0628\u0629", L"\u30D1\u30B9\u30EF\u30FC\u30C9 / \u96E3\u6613\u5EA6\u5207\u66FF")),
            std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang, L"Pad: Back", L"\u064A\u062F: \u202ABack\u202C", L"\u30D1\u30C3\u30C9: Back")),
            true, cursor_ == 5u},
        {L"F1 / F2 / M", std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Keybinds / Language / Mute", L"\u0627\u0644\u0623\u0632\u0631\u0627\u0631 / \u0627\u0644\u0644\u063A\u0629 / \u0643\u062A\u0645 \u0627\u0644\u0635\u0648\u062A", L"\u30D8\u30EB\u30D7 / \u8A00\u8A9E / \u30DF\u30E5\u30FC\u30C8")),
            std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang, L"D-Pad: Move", L"\u0623\u0633\u0647\u0645 \u0627\u0644\u064A\u062F: \u062A\u062D\u0631\u0643", L"\u5341\u5B57\u30AD\u30FC: \u79FB\u52D5")),
            false, false},
        {L"F5 / F9 / F10", std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Quick Save / Load / 8-Slot", L"\u062D\u0641\u0638 \u0633\u0631\u064A\u0639 / \u062A\u062D\u0645\u064A\u0644 / 8 \u062E\u0627\u0646\u0627\u062A", L"\u4FDD\u5B58 / \u8AAD\u8FBC / 8\u30B9\u30ED\u30C3\u30C8")),
            std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang, L"XInput Auto", L"\u064A\u062F \u202AXInput\u202C \u062A\u0644\u0642\u0627\u0626\u064A", L"XInput\u81EA\u52D5")),
            false, false},
        {L"F6 / F11 / F12", std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Shader / Replay Theater / Stats", L"\u0627\u0644\u0645\u0638\u0647\u0631 / \u0645\u0633\u0631\u062D \u0627\u0644\u0625\u0639\u0627\u062F\u0629 / \u0627\u0644\u0625\u062D\u0635\u0627\u0626\u064A\u0627\u062A", L"\u30B7\u30A7\u30FC\u30C0\u30FC / \u30B7\u30A2\u30BF\u30FC / \u7D71\u8A08")),
            std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang, L"Start+Back: Help", L"\u202AStart+Back\u202C: \u0645\u0633\u0627\u0639\u062F\u0629", L"Start+Back: \u30D8\u30EB\u30D7")),
            false, false},
    };
}

inline std::array<std::wstring, 5> ClassicKeybindHelpOverlay::gamepad_strip_pills(ClassicLanguage lang) const {
    const bool rtl = is_classic_rtl(lang);
    const std::array<std::wstring, 5> ordered{{
        std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"D-Pad Move/Seek", L"\u0623\u0633\u0647\u0645 \u0627\u0644\u064A\u062F: \u062A\u062D\u0631\u0643", L"\u5341\u5B57\u30AD\u30FC: \u79FB\u52D5/\u9001\u308A")),
        std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"A Confirm/Sub", L"\u062A\u0623\u0643\u064A\u062F \u202AA\u202C", L"A \u6C7A\u5B9A")),
        std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"B Back/Skip", L"\u0631\u062C\u0648\u0639 \u202AB\u202C", L"B \u623B\u308B")),
        std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"LB/RB \u00B7 X Tabs", L"\u202ALB/RB\u00B7X\u202C \u062A\u0628\u0648\u064A\u0628", L"LB/RB\u00B7X \u30BF\u30D6")),
        std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Start Pause", L"\u0625\u064A\u0642\u0627\u0641 \u202AStart\u202C", L"Start \u505C\u6B62")),
    }};
    if (!rtl) {
        return ordered;
    }
    return {ordered[4], ordered[3], ordered[2], ordered[1], ordered[0]};
}

inline std::wstring ClassicKeybindHelpOverlay::title_text(ClassicLanguage lang) const {
    return std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"KEYBIND & REBIND HELP (F1)",
        L"\u062F\u0644\u064A\u0644 \u0648\u062A\u062E\u0635\u064A\u0635 \u0627\u0644\u0623\u0632\u0631\u0627\u0631 (\u202AF1\u202C)",
        L"\u30AD\u30FC\u8A2D\u5B9A\u30FB\u5909\u66F4 (F1)"));
}

inline std::wstring ClassicKeybindHelpOverlay::controls_hint_text(ClassicLanguage lang) const {
    return std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"\u2191/\u2193 Select \u00B7 Enter/R Rebind \u00B7 Del Reset \u00B7 A Settings \u00B7 F1/Esc Close",
        L"\u2191/\u2193 \u0627\u062E\u062A\u064A\u0627\u0631 \u00B7 Enter/R \u062A\u063A\u064A\u064A\u0631 \u00B7 Del \u0627\u0641\u062A\u0631\u0627\u0636\u064A \u00B7 A \u0627\u0644\u0625\u0639\u062F\u0627\u062F\u0627\u062A \u00B7 F1/Esc \u0625\u063A\u0644\u0627\u0642",
        L"\u2191/\u2193 \u9078\u629E \u00B7 Enter/R \u5909\u66F4 \u00B7 Del \u521D\u671F\u5316 \u00B7 A \u8A2D\u5B9A \u00B7 F1/Esc \u9589\u3058\u308B"));
}

inline std::wstring_view classic_campaign_act_label(std::uint8_t act, ClassicLanguage lang) noexcept;

inline std::wstring ClassicHostOfflineExtras::frontend_stage_selector_line(ClassicLanguage lang) const {
    const bool rtl = is_classic_rtl(lang);
    const std::uint8_t stg0 = selected_stage_ < 34u ? selected_stage_ : std::uint8_t{0};
    const auto act = default_classic_campaign_for_stage(stg0);
    const auto act_lbl = classic_campaign_act_label(act, lang);
    const std::uint8_t team_id = static_cast<std::uint8_t>(stg0 + 3u);
    const std::wstring stg_ratio = rtl
        ? (L"\u202A" + std::to_wstring(stg0 + 1u) + L"/34\u202C")
        : (std::to_wstring(stg0 + 1u) + L"/34");
    const std::wstring team_s = rtl
        ? (L"\u202A#" + std::to_wstring(team_id) + L"\u202C")
        : (L"#" + std::to_wstring(team_id));
    const auto diff_lbl = difficulty_badge(lang);
    const auto shd_lbl = shader_label(lang);
    switch (lang) {
    case ClassicLanguage::arabic:
        return L"\u0627\u0644\u0645\u0631\u062D\u0644\u0629 " + stg_ratio + L" (" + std::wstring(act_lbl) +
               L" \u00B7 \u062E\u0635\u0645 " + team_s + L")  |  " + diff_lbl + L"  |  " + shd_lbl;
    case ClassicLanguage::japanese:
        return L"\u30B9\u30C6\u30FC\u30B8 " + stg_ratio + L" (" + std::wstring(act_lbl) +
               L" \u00B7 \u5BFE\u6226 " + team_s + L")  |  " + diff_lbl + L"  |  " + shd_lbl;
    case ClassicLanguage::english:
    default:
        return L"Stage " + stg_ratio + L" (" + std::wstring(act_lbl) +
               L" \u00B7 Team " + team_s + L")  |  " + diff_lbl + L"  |  " + shd_lbl;
    }
}

inline std::wstring ClassicHostOfflineExtras::frontend_controls_line(ClassicLanguage lang) const {
    return std::wstring(extras_pick(
        lang,
        L"Arrows Move \u00B7 [/] Stage 1-34 \u00B7 D Diff \u00B7 F6 Shader \u00B7 Z/Enter Confirm \u00B7 F2 Lang",
        L"\u0627\u0644\u0623\u0633\u0647\u0645 \u062A\u062D\u0631\u0643 \u00B7 [/] \u0645\u0631\u062D\u0644\u0629 \u202A1-34\u202C \u00B7 D \u0635\u0639\u0648\u0628\u0629 \u00B7 F6 \u0645\u0638\u0647\u0631 \u00B7 Z/\u0625\u062F\u062E\u0627\u0644 \u062A\u0623\u0643\u064A\u062F \u00B7 F2 \u0644\u063A\u0629",
        L"\u5341\u5B57 \u9078\u629E \u00B7 [/] \u30B9\u30C6\u30FC\u30B81-34 \u00B7 D \u96E3\u6613\u5EA6 \u00B7 F6 \u30B7\u30A7\u30FC\u30C0\u30FC \u00B7 Z \u6C7A\u5B9A"));
}

inline std::wstring_view ClassicHostOfflineExtras::frontend_action_description_view(
    agy::FrontEndScreen screen,
    std::size_t focus_index,
    ClassicLanguage lang) noexcept {
    switch (screen) {
    case agy::FrontEndScreen::TitleScreen:
        switch (focus_index) {
        case 0u:
            return extras_pick(
                lang,
                L"Start a fresh 34-stage Classic campaign, resume a save slot, or enter a continue password.",
                L"\u0627\u0628\u062F\u0623 \u0645\u0633\u064A\u0631\u0629 \u0643\u0644\u0627\u0633\u064A\u0643\u064A\u0629 \u0645\u0646 \u202A34\u202C \u0645\u0631\u062D\u0644\u0629\u060C \u0623\u0648 \u062A\u0627\u0628\u0639 \u0645\u0646 \u062E\u0627\u0646\u0629 \u062D\u0641\u0638\u060C \u0623\u0648 \u0623\u062F\u062E\u0644 \u0643\u0644\u0645\u0629 \u0645\u0631\u0648\u0631.",
                L"\u516834\u30B9\u30C6\u30FC\u30B8\u306E\u30B7\u30CA\u30EA\u30AA\u3092\u958B\u59CB\u3001\u30BB\u30FC\u30D6\u30C7\u30FC\u30BF\u518D\u958B\u3001\u307E\u305F\u306F\u30D1\u30B9\u30EF\u30FC\u30C9\u5165\u529B\u3092\u884C\u3044\u307E\u3059\u3002");
        case 1u:
            return extras_pick(
                lang,
                L"Configure a single quick match with any rival team, difficulty profile, and display ratio.",
                L"\u062C\u0647\u0651\u0632 \u0645\u0628\u0627\u0631\u0627\u0629 \u0648\u062F\u064A\u0629 \u0633\u0631\u064A\u0639\u0629 \u0645\u0639 \u0627\u062E\u062A\u064A\u0627\u0631 \u0627\u0644\u0641\u0631\u064A\u0642\u064A\u0646 \u0648\u0645\u0633\u062A\u0648\u0649 \u0627\u0644\u0635\u0639\u0648\u0628\u0629 \u0648\u0646\u0633\u0628\u0629 \u0627\u0644\u0639\u0631\u0636.",
                L"\u30C1\u30FC\u30E0\u30FB\u96E3\u6613\u5EA6\u30FB\u753B\u9762\u6BD4\u7387\u3092\u9078\u3093\u3067\u5358\u767A\u306E\u30A8\u30AD\u30B7\u30D3\u30B7\u30E7\u30F3\u8A66\u5408\u3092\u958B\u59CB\u3057\u307E\u3059\u3002");
        case 2u:
            return extras_pick(
                lang,
                L"Host an invite room, join by invite code, enter random matchmaking, or spectate live.",
                L"\u0627\u0633\u062A\u0636\u0641 \u063A\u0631\u0641\u0629 \u0628\u0631\u0645\u0632 \u062F\u0639\u0648\u0629\u060C \u0623\u0648 \u0627\u0646\u0636\u0645 \u0625\u0644\u0649 \u0645\u0628\u0627\u0631\u0627\u0629 \u0639\u0634\u0648\u0627\u0626\u064A\u0629\u060C \u0623\u0648 \u0634\u0627\u0647\u062F \u0645\u0628\u0627\u0631\u0627\u0629 \u0645\u0628\u0627\u0634\u0631\u0629.",
                L"\u62DB\u5F85\u5BFE\u6226\u306E\u4F5C\u6210\u30FB\u53C2\u52A0\u3001\u30E9\u30F3\u30C0\u30E0\u5BFE\u6226\u3001\u307E\u305F\u306F\u89B3\u6226\u30ED\u30D3\u30FC\u3092\u958B\u304D\u307E\u3059\u3002");
        case 3u:
            return extras_pick(
                lang,
                L"Browse recorded Classic match replays and inspect deterministic timeline clips.",
                L"\u062A\u0635\u0641\u062D \u062A\u0633\u062C\u064A\u0644\u0627\u062A \u0627\u0644\u0645\u0628\u0627\u0631\u064A\u0627\u062A \u0627\u0644\u0645\u062D\u0641\u0648\u0638\u0629 \u0648\u0623\u0639\u062F \u0645\u0634\u0627\u0647\u062F\u0629 \u0627\u0644\u0644\u062D\u0638\u0627\u062A \u0627\u0644\u062D\u0627\u0633\u0645\u0629.",
                L"\u4FDD\u5B58\u3055\u308C\u305F\u8A66\u5408\u30EA\u30D7\u30EC\u30A4\u3092\u9078\u629E\u3057\u3001\u30D7\u30EC\u30A4\u8A18\u9332\u3092\u518D\u751F\u3057\u307E\u3059\u3002");
        case 4u:
            return extras_pick(
                lang,
                L"Adjust language, pixel scaling, shader preset, audio volumes, and control profile.",
                L"\u0639\u062F\u0651\u0644 \u0627\u0644\u0644\u063A\u0629\u060C \u0648\u0645\u0638\u0647\u0631 \u0627\u0644\u0635\u0648\u0631\u0629\u060C \u0648\u0645\u0633\u062A\u0648\u0649 \u0627\u0644\u0635\u0648\u062A\u060C \u0648\u0625\u0639\u062F\u0627\u062F\u0627\u062A \u0627\u0644\u062A\u062D\u0643\u0645.",
                L"\u8A00\u8A9E\u30FB\u753B\u9762\u6BD4\u7387\u30FB\u30B7\u30A7\u30FC\u30C0\u30FC\u30FB\u97F3\u91CF\u30FB\u64CD\u4F5C\u30D7\u30ED\u30D5\u30A1\u30A4\u30EB\u3092\u8A2D\u5B9A\u3057\u307E\u3059\u3002");
        case 5u:
            return extras_pick(
                lang,
                L"Enable or inspect community sprite, soundtrack, translation, and ruleset mod packs.",
                L"\u062A\u0641\u0639\u064A\u0644 \u0623\u0648 \u0627\u0633\u062A\u0639\u0631\u0627\u0636 \u062D\u0632\u0645 \u0627\u0644\u0631\u0633\u0648\u0645 \u0648\u0627\u0644\u0645\u0648\u0633\u064A\u0642\u0649 \u0648\u0627\u0644\u0646\u0635\u0648\u0635 \u0648\u0627\u0644\u0642\u0648\u0627\u0639\u062F \u0627\u0644\u0625\u0636\u0627\u0641\u064A\u0629.",
                L"\u30B0\u30E9\u30D5\u30A3\u30C3\u30AF\u30FB\u97F3\u697D\u30FB\u30C6\u30AD\u30B9\u30C8\u30FB\u30EB\u30FC\u30EB\u306E\u8FFD\u52A0\u30D1\u30C3\u30AF\u3092\u7BA1\u7406\u3057\u307E\u3059\u3002");
        case 6u:
        default:
            return extras_pick(
                lang,
                L"Close the Classic host cleanly and return to the desktop.",
                L"\u0625\u063A\u0644\u0627\u0642 \u0627\u0644\u0644\u0639\u0628\u0629 \u0628\u0634\u0643\u0644 \u0622\u0645\u0646 \u0648\u0627\u0644\u0639\u0648\u062F\u0629 \u0625\u0644\u0649 \u0633\u0637\u062D \u0627\u0644\u0645\u0643\u062A\u0628.",
                L"\u30B2\u30FC\u30E0\u3092\u5B89\u5168\u306B\u7D42\u4E86\u3057\u3066\u30C7\u30B9\u30AF\u30C8\u30C3\u30D7\u306B\u623B\u308A\u307E\u3059\u3002");
        }
    case agy::FrontEndScreen::CampaignMenu:
        switch (focus_index) {
        case 0u:
            return extras_pick(
                lang,
                L"Kick off Stage 1 from the beginning using the active difficulty profile.",
                L"\u0628\u062F\u0621 \u0627\u0644\u0645\u0631\u062D\u0644\u0629 \u0627\u0644\u0623\u0648\u0644\u0649 \u0645\u0646 \u0627\u0644\u0628\u062F\u0627\u064A\u0629 \u0628\u0627\u0633\u062A\u062E\u062F\u0627\u0645 \u0645\u0633\u062A\u0648\u0649 \u0627\u0644\u0635\u0639\u0648\u0628\u0629 \u0627\u0644\u062D\u0627\u0644\u064A.",
                L"\u9078\u629E\u4E2D\u306E\u96E3\u6613\u5EA6\u3067\u30B9\u30C6\u30FC\u30B81\u304B\u3089\u65B0\u3057\u304F\u30B7\u30CA\u30EA\u30AA\u3092\u958B\u59CB\u3057\u307E\u3059\u3002");
        case 1u:
            return extras_pick(
                lang,
                L"Load the highlighted campaign save slot (Left/Right switches between slots).",
                L"\u062A\u062D\u0645\u064A\u0644 \u062E\u0627\u0646\u0629 \u0627\u0644\u062D\u0641\u0638 \u0627\u0644\u0645\u062D\u062F\u062F\u0629 (\u0627\u0644\u064A\u0645\u064A\u0646 \u0648\u0627\u0644\u064A\u0633\u0627\u0631 \u0644\u062A\u0628\u062F\u064A\u0644 \u0627\u0644\u062E\u0627\u0646\u0629).",
                L"\u9078\u629E\u4E2D\u306E\u30BB\u30FC\u30D6\u30B9\u30ED\u30C3\u30C8\u304B\u3089\u518D\u958B\u3057\u307E\u3059\uFF08\u5DE6\u53F3\u3067\u30B9\u30ED\u30C3\u30C8\u5207\u66FF\uFF09\u3002");
        case 2u:
            return extras_pick(
                lang,
                L"Resume Classic progression by entering an original continue password.",
                L"\u0645\u062A\u0627\u0628\u0639\u0629 \u0627\u0644\u062A\u0642\u062F\u0645 \u0627\u0644\u0643\u0644\u0627\u0633\u064A\u0643\u064A \u0639\u0628\u0631 \u0625\u062F\u062E\u0627\u0644 \u0643\u0644\u0645\u0629 \u0645\u0631\u0648\u0631 \u0627\u0644\u0645\u062A\u0627\u0628\u0639\u0629 \u0627\u0644\u0623\u0635\u0644\u064A\u0629.",
                L"\u30B3\u30F3\u30C6\u30A3\u30CB\u30E5\u30FC\u30D1\u30B9\u30EF\u30FC\u30C9\u3092\u5165\u529B\u3057\u3066\u9032\u884C\u72B6\u6CC1\u3092\u5FA9\u5143\u3057\u307E\u3059\u3002");
        case 3u:
        default:
            return extras_pick(
                lang,
                L"Return to the main title menu.",
                L"\u0627\u0644\u0639\u0648\u062F\u0629 \u0625\u0644\u0649 \u0627\u0644\u0642\u0627\u0626\u0645\u0629 \u0627\u0644\u0631\u0626\u064A\u0633\u064A\u0629.",
                L"\u30BF\u30A4\u30C8\u30EB\u30E1\u30CB\u30E5\u30FC\u306B\u623B\u308A\u307E\u3059\u3002");
        }
    case agy::FrontEndScreen::ExhibitionSetup:
        switch (focus_index) {
        case 0u:
            return extras_pick(
                lang,
                L"Cycle the home squad across all 34 Classic teams (Left/Right).",
                L"\u0627\u062E\u062A\u0631 \u0627\u0644\u0641\u0631\u064A\u0642 \u0627\u0644\u0645\u0636\u064A\u0641 \u0645\u0646 \u0628\u064A\u0646 \u202A34\u202C \u0641\u0631\u064A\u0642\u0627\u064B \u0643\u0644\u0627\u0633\u064A\u0643\u064A\u0627\u064B (\u064A\u0645\u064A\u0646/\u064A\u0633\u0627\u0631).",
                L"\u30DB\u30FC\u30E0\u30C1\u30FC\u30E0\u3092\u516834\u30C1\u30FC\u30E0\u304B\u3089\u9078\u629E\u3057\u307E\u3059\uFF08\u5DE6\u53F3\u3067\u5207\u66FF\uFF09\u3002");
        case 1u:
            return extras_pick(
                lang,
                L"Cycle the opponent away squad across all 34 Classic teams (Left/Right).",
                L"\u0627\u062E\u062A\u0631 \u0627\u0644\u0641\u0631\u064A\u0642 \u0627\u0644\u0636\u064A\u0641 \u0645\u0646 \u0628\u064A\u0646 \u202A34\u202C \u0641\u0631\u064A\u0642\u0627\u064B \u0643\u0644\u0627\u0633\u064A\u0643\u064A\u0627\u064B (\u064A\u0645\u064A\u0646/\u064A\u0633\u0627\u0631).",
                L"\u30A2\u30A6\u30A7\u30A4\u30C1\u30FC\u30E0\u3092\u516834\u30C1\u30FC\u30E0\u304B\u3089\u9078\u629E\u3057\u307E\u3059\uFF08\u5DE6\u53F3\u3067\u5207\u66FF\uFF09\u3002");
        case 2u:
            return extras_pick(
                lang,
                L"Switch match difficulty between Original (100% faithful), Story, and Hard.",
                L"\u0628\u062F\u0651\u0644 \u0645\u0633\u062A\u0648\u0649 \u0627\u0644\u0635\u0639\u0648\u0628\u0629 \u0628\u064A\u0646 \u0627\u0644\u0623\u0635\u0644\u064A \u0627\u0644\u0645\u0637\u0627\u0628\u0642 \u0648\u0627\u0644\u0642\u0635\u0629 \u0648\u0627\u0644\u0635\u0639\u0628.",
                L"\u96E3\u6613\u5EA6\u3092\u539F\u4F5C\u5FE0\u5B9F\u30FB\u30B9\u30C8\u30FC\u30EA\u30FC\u30FB\u30CF\u30FC\u30C9\u304B\u3089\u5207\u308A\u66FF\u3048\u307E\u3059\u3002");
        case 3u:
            return extras_pick(
                lang,
                L"Toggle viewport ratio between classic 4:3 framing and 16:9 widescreen.",
                L"\u062A\u0628\u062F\u064A\u0644 \u0646\u0633\u0628\u0629 \u0627\u0644\u0639\u0631\u0636 \u0628\u064A\u0646 \u0627\u0644\u0625\u0637\u0627\u0631 \u0627\u0644\u0643\u0644\u0627\u0633\u064A\u0643\u064A \u0648\u0627\u0644\u0634\u0627\u0634\u0629 \u0627\u0644\u0639\u0631\u064A\u0636\u0629.",
                L"\u753B\u9762\u6BD4\u7387\u3092\u30AF\u30E9\u30B7\u30C3\u30AF4:3\u306816:9\u30EF\u30A4\u30C9\u304B\u3089\u5207\u308A\u66FF\u3048\u307E\u3059\u3002");
        case 4u:
            return extras_pick(
                lang,
                L"Confirm teams and settings to kick off the exhibition match immediately.",
                L"\u062A\u0623\u0643\u064A\u062F \u0627\u0644\u0625\u0639\u062F\u0627\u062F\u0627\u062A \u0648\u0627\u0646\u0637\u0644\u0627\u0642 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629 \u0627\u0644\u0648\u062F\u064A\u0629 \u0641\u0648\u0631\u0627\u064B.",
                L"\u8A2D\u5B9A\u3092\u78BA\u5B9A\u3057\u3066\u30A8\u30AD\u30B7\u30D3\u30B7\u30E7\u30F3\u8A66\u5408\u3092\u958B\u59CB\u3057\u307E\u3059\u3002");
        case 5u:
        default:
            return extras_pick(
                lang,
                L"Return to the main title menu.",
                L"\u0627\u0644\u0639\u0648\u062F\u0629 \u0625\u0644\u0649 \u0627\u0644\u0642\u0627\u0626\u0645\u0629 \u0627\u0644\u0631\u0626\u064A\u0633\u064A\u0629.",
                L"\u30BF\u30A4\u30C8\u30EB\u30E1\u30CB\u30E5\u30FC\u306B\u623B\u308A\u307E\u3059\u3002");
        }
    case agy::FrontEndScreen::OnlineLobbyMenu:
        switch (focus_index) {
        case 0u:
            return extras_pick(
                lang,
                L"Create a private match room with a shareable invite code.",
                L"\u0625\u0646\u0634\u0627\u0621 \u063A\u0631\u0641\u0629 \u0644\u0639\u0628 \u062E\u0627\u0635\u0629 \u0645\u0639 \u0631\u0645\u0632 \u062F\u0639\u0648\u0629 \u0644\u0644\u0645\u0634\u0627\u0631\u0643\u0629.",
                L"\u53CB\u4EBA\u306B\u5171\u6709\u3067\u304D\u308B\u62DB\u5F85\u30B3\u30FC\u30C9\u4ED8\u304D\u306E\u30EB\u30FC\u30E0\u3092\u4F5C\u6210\u3057\u307E\u3059\u3002");
        case 1u:
            return extras_pick(
                lang,
                L"Enter an invite code to join a friend's hosted online session.",
                L"\u0623\u062F\u062E\u0644 \u0631\u0645\u0632 \u0627\u0644\u062F\u0639\u0648\u0629 \u0644\u0644\u0627\u0646\u0636\u0645\u0627\u0645 \u0625\u0644\u0649 \u0645\u0628\u0627\u0631\u0627\u0629 \u0635\u062F\u064A\u0642\u0643 \u0639\u0628\u0631 \u0627\u0644\u0625\u0646\u062A\u0631\u0646\u062A.",
                L"\u62DB\u5F85\u30B3\u30FC\u30C9\u3092\u5165\u529B\u3057\u3066\u53CB\u4EBA\u306E\u30AA\u30F3\u30E9\u30A4\u30F3\u5BFE\u6226\u306B\u53C2\u52A0\u3057\u307E\u3059\u3002");
        case 2u:
            return extras_pick(
                lang,
                L"Search for an available online opponent in random matchmaking.",
                L"\u0627\u0644\u0628\u062D\u062B \u0639\u0646 \u0645\u0646\u0627\u0641\u0633 \u0639\u0634\u0648\u0627\u0626\u064A \u0639\u0628\u0631 \u0627\u0644\u0625\u0646\u062A\u0631\u0646\u062A.",
                L"\u30E9\u30F3\u30C0\u30E0\u30DE\u30C3\u30C1\u3067\u5BFE\u6226\u76F8\u624B\u3092\u63A2\u3057\u307E\u3059\u3002");
        case 3u:
            return extras_pick(
                lang,
                L"Watch a live online match in read-only spectator mode.",
                L"\u0645\u0634\u0627\u0647\u062F\u0629 \u0645\u0628\u0627\u0631\u0627\u0629 \u0645\u0628\u0627\u0634\u0631\u0629 \u0643\u0645\u062A\u0641\u0631\u062C \u0639\u0628\u0631 \u0627\u0644\u0625\u0646\u062A\u0631\u0646\u062A.",
                L"\u9032\u884C\u4E2D\u306E\u30AA\u30F3\u30E9\u30A4\u30F3\u8A66\u5408\u3092\u89B3\u6226\u3057\u307E\u3059\u3002");
        case 4u:
        default:
            return extras_pick(
                lang,
                L"Return to the main title menu.",
                L"\u0627\u0644\u0639\u0648\u062F\u0629 \u0625\u0644\u0649 \u0627\u0644\u0642\u0627\u0626\u0645\u0629 \u0627\u0644\u0631\u0626\u064A\u0633\u064A\u0629.",
                L"\u30BF\u30A4\u30C8\u30EB\u30E1\u30CB\u30E5\u30FC\u306B\u623B\u308A\u307E\u3059\u3002");
        }
    case agy::FrontEndScreen::ReplayTheaterMenu:
        if (focus_index < 4u) {
            return extras_pick(
                lang,
                L"Play the selected recorded match replay from kickoff or saved highlights.",
                L"\u062A\u0634\u063A\u064A\u0644 \u0627\u0644\u0625\u0639\u0627\u062F\u0629 \u0627\u0644\u0645\u062D\u062F\u062F\u0629 \u0645\u0646 \u0636\u0631\u0628\u0629 \u0627\u0644\u0628\u062F\u0627\u064A\u0629 \u0623\u0648 \u0627\u0644\u0644\u0642\u0637\u0627\u062A \u0627\u0644\u0645\u062D\u0641\u0648\u0638\u0629.",
                L"\u9078\u629E\u3057\u305F\u30EA\u30D7\u30EC\u30A4\u30B9\u30ED\u30C3\u30C8\u3092\u518D\u751F\u3057\u307E\u3059\u3002");
        }
        return extras_pick(
            lang,
            L"Return to the main title menu.",
            L"\u0627\u0644\u0639\u0648\u062F\u0629 \u0625\u0644\u0649 \u0627\u0644\u0642\u0627\u0626\u0645\u0629 \u0627\u0644\u0631\u0626\u064A\u0633\u064A\u0629.",
            L"\u30BF\u30A4\u30C8\u30EB\u30E1\u30CB\u30E5\u30FC\u306B\u623B\u308A\u307E\u3059\u3002");
    case agy::FrontEndScreen::SettingsMenu:
        switch (focus_index) {
        case 0u:
            return extras_pick(
                lang,
                L"Switch UI text and layout direction between English, Arabic (RTL), and Japanese.",
                L"\u062A\u0628\u062F\u064A\u0644 \u0644\u063A\u0629 \u0627\u0644\u0648\u0627\u062C\u0647\u0629 \u0648\u0627\u062A\u062C\u0627\u0647\u0647\u0627 \u0628\u064A\u0646 \u0627\u0644\u0639\u0631\u0628\u064A\u0629 \u0648\u0627\u0644\u0625\u0646\u062C\u0644\u064A\u0632\u064A\u0629 \u0648\u0627\u0644\u064A\u0627\u0628\u0627\u0646\u064A\u0629.",
                L"\u8868\u793A\u8A00\u8A9E\u3068\u30EC\u30A4\u30A2\u30A6\u30C8\u3092\u82F1\u8A9E\u30FB\u30A2\u30E9\u30D3\u30A2\u8A9E\u30FB\u65E5\u672C\u8A9E\u3067\u5207\u308A\u66FF\u3048\u307E\u3059\u3002");
        case 1u:
        case 2u:
            return extras_pick(
                lang,
                L"Configure display aspect ratio and integer pixel scaling sharpness.",
                L"\u0636\u0628\u0637 \u0646\u0633\u0628\u0629 \u0627\u0644\u0639\u0631\u0636 \u0648\u062D\u062F\u0651\u0629 \u0627\u0644\u062A\u0643\u0628\u064A\u0631 \u0627\u0644\u0628\u0643\u0633\u0644\u064A.",
                L"\u753B\u9762\u6BD4\u7387\u3068\u6574\u6570\u500D\u62E1\u5927\u306E\u30C9\u30C3\u30C8\u7CBE\u5EA6\u3092\u8A2D\u5B9A\u3057\u307E\u3059\u3002");
        case 3u:
            return extras_pick(
                lang,
                L"Cycle classic visual shader filters (Crisp Pixel, CRT Scanlines, Grille, NTSC, LCD).",
                L"\u062A\u0628\u062F\u064A\u0644 \u0645\u0624\u062B\u0631\u0627\u062A \u0627\u0644\u0635\u0648\u0631\u0629 \u0627\u0644\u0643\u0644\u0627\u0633\u064A\u0643\u064A\u0629 \u0644\u0644\u0634\u0627\u0634\u0629.",
                L"\u30B7\u30A7\u30FC\u30C0\u30FC\u30D5\u30A3\u30EB\u30BF\u30FC\uFF08\u30AF\u30EA\u30B9\u30D7\u30FBCRT\u8D70\u67FB\u7DDA\u306A\u3069\uFF09\u3092\u5207\u308A\u66FF\u3048\u307E\u3059\u3002");
        case 4u:
        case 5u:
        case 6u:
            return extras_pick(
                lang,
                L"Adjust Master, BGM, and SFX audio mixer levels (Left/Right).",
                L"\u0636\u0628\u0637 \u0645\u0633\u062A\u0648\u0649 \u0627\u0644\u0635\u0648\u062A \u0627\u0644\u0639\u0627\u0645 \u0648\u0627\u0644\u0645\u0648\u0633\u064A\u0642\u0649 \u0648\u0627\u0644\u0645\u0624\u062B\u0631\u0627\u062A (\u064A\u0645\u064A\u0646/\u064A\u0633\u0627\u0631).",
                L"\u5168\u4F53\u30FB\u97F3\u697D\u30FB\u52B9\u679C\u97F3\u306E\u30DF\u30AD\u30B5\u30FC\u97F3\u91CF\u3092\u8ABF\u6574\u3057\u307E\u3059\uFF08\u5DE6\u53F3\uFF09\u3002");
        case 7u:
        case 8u:
        case 9u:
            return extras_pick(
                lang,
                L"Set fast-forward multiplier, cutscene skip rule, and post-match auto-save.",
                L"\u062A\u062D\u062F\u064A\u062F \u0633\u0631\u0639\u0629 \u0627\u0644\u0644\u0639\u0628 \u0648\u062A\u062E\u0637\u064A \u0627\u0644\u0645\u0634\u0627\u0647\u062F \u0648\u0627\u0644\u062D\u0641\u0638 \u0627\u0644\u062A\u0644\u0642\u0627\u0626\u064A.",
                L"\u65E9\u9001\u308A\u500D\u7387\u30FB\u6F14\u51FA\u30B9\u30AD\u30C3\u30D7\u30FB\u81EA\u52D5\u30BB\u30FC\u30D6\u3092\u8A2D\u5B9A\u3057\u307E\u3059\u3002");
        case 10u:
        case 11u:
            return extras_pick(
                lang,
                L"Tune gamepad stick deadzone and active control binding profile.",
                L"\u0636\u0628\u0637 \u062D\u0633\u0627\u0633\u064A\u0629 \u0639\u0635\u0627 \u0627\u0644\u062A\u062D\u0643\u0645 \u0648\u0645\u0644\u0641 \u0627\u0644\u0623\u0632\u0631\u0627\u0631 \u0627\u0644\u0646\u0634\u0637.",
                L"\u30B9\u30C6\u30A3\u30C3\u30AF\u306E\u904A\u3073\u3068\u64CD\u4F5C\u30D7\u30ED\u30D5\u30A1\u30A4\u30EB\u3092\u8ABF\u6574\u3057\u307E\u3059\u3002");
        case 12u:
            return extras_pick(
                lang,
                L"Apply and persist the active shader, audio, and QoL configuration.",
                L"\u062A\u0637\u0628\u064A\u0642 \u0648\u062D\u0641\u0638 \u062A\u063A\u064A\u064A\u0631\u0627\u062A \u0627\u0644\u0645\u0638\u0647\u0631 \u0648\u0627\u0644\u0635\u0648\u062A \u0648\u0627\u0644\u0625\u0639\u062F\u0627\u062F\u0627\u062A \u0627\u0644\u062D\u0627\u0644\u064A\u0629.",
                L"\u5909\u66F4\u3057\u305F\u30B7\u30A7\u30FC\u30C0\u30FC\u30FB\u97F3\u91CF\u30FB\u5404\u7A2E\u8A2D\u5B9A\u3092\u9069\u7528\u30FB\u4FDD\u5B58\u3057\u307E\u3059\u3002");
        case 13u:
            return extras_pick(
                lang,
                L"Restore all Quality-of-Life settings to Classic defaults.",
                L"\u0627\u0633\u062A\u0639\u0627\u062F\u0629 \u062C\u0645\u064A\u0639 \u0627\u0644\u0625\u0639\u062F\u0627\u062F\u0627\u062A \u0625\u0644\u0649 \u0627\u0644\u0642\u064A\u0645 \u0627\u0644\u0643\u0644\u0627\u0633\u064A\u0643\u064A\u0629 \u0627\u0644\u0627\u0641\u062A\u0631\u0627\u0636\u064A\u0629.",
                L"\u3059\u3079\u3066\u306E\u8A2D\u5B9A\u3092\u30AF\u30E9\u30B7\u30C3\u30AF\u6A19\u6E96\u306B\u521D\u671F\u5316\u3057\u307E\u3059\u3002");
        case 14u:
        default:
            return extras_pick(
                lang,
                L"Return to the main title menu.",
                L"\u0627\u0644\u0639\u0648\u062F\u0629 \u0625\u0644\u0649 \u0627\u0644\u0642\u0627\u0626\u0645\u0629 \u0627\u0644\u0631\u0626\u064A\u0633\u064A\u0629.",
                L"\u30BF\u30A4\u30C8\u30EB\u30E1\u30CB\u30E5\u30FC\u306B\u623B\u308A\u307E\u3059\u3002");
        }
    case agy::FrontEndScreen::ModManagerMenu:
        switch (focus_index) {
        case 0u:
            return extras_pick(
                lang,
                L"Toggle external sprite and tile graphics mod layer.",
                L"\u062A\u0641\u0639\u064A\u0644 \u0623\u0648 \u062A\u0639\u0637\u064A\u0644 \u0637\u0628\u0642\u0629 \u0627\u0644\u0631\u0633\u0648\u0645 \u0627\u0644\u0625\u0636\u0627\u0641\u064A\u0629.",
                L"\u753B\u50CF\u30FB\u30B9\u30D7\u30E9\u30A4\u30C8\u306E\u8FFD\u52A0\u30D1\u30C3\u30AF\u30EC\u30A4\u30E4\u30FC\u3092\u5207\u308A\u66FF\u3048\u307E\u3059\u3002");
        case 1u:
            return extras_pick(
                lang,
                L"Toggle external soundtrack and audio mod layer.",
                L"\u062A\u0641\u0639\u064A\u0644 \u0623\u0648 \u062A\u0639\u0637\u064A\u0644 \u0637\u0628\u0642\u0629 \u0627\u0644\u0645\u0648\u0633\u064A\u0642\u0649 \u0627\u0644\u0625\u0636\u0627\u0641\u064A\u0629.",
                L"\u97F3\u697D\u30FB\u30B5\u30A6\u30F3\u30C9\u306E\u8FFD\u52A0\u30D1\u30C3\u30AF\u30EC\u30A4\u30E4\u30FC\u3092\u5207\u308A\u66FF\u3048\u307E\u3059\u3002");
        case 2u:
            return extras_pick(
                lang,
                L"Toggle custom Arabic/English/Japanese story text pack layer.",
                L"\u062A\u0641\u0639\u064A\u0644 \u0623\u0648 \u062A\u0639\u0637\u064A\u0644 \u0637\u0628\u0642\u0629 \u0627\u0644\u0646\u0635\u0648\u0635 \u0648\u0627\u0644\u062D\u0648\u0627\u0631 \u0627\u0644\u0645\u062E\u0635\u0635\u0629.",
                L"\u30C6\u30AD\u30B9\u30C8\u30FB\u5B57\u5E55\u306E\u8FFD\u52A0\u30D1\u30C3\u30AF\u30EC\u30A4\u30E4\u30FC\u3092\u5207\u308A\u66FF\u3048\u307E\u3059\u3002");
        case 3u:
            return extras_pick(
                lang,
                L"Toggle optional ruleset layer (Original Classic rules remain untouched by default).",
                L"\u062A\u0641\u0639\u064A\u0644 \u0623\u0648 \u062A\u0639\u0637\u064A\u0644 \u0637\u0628\u0642\u0629 \u0627\u0644\u0642\u0648\u0627\u0639\u062F \u0627\u0644\u0625\u0636\u0627\u0641\u064A\u0629 \u0645\u0639 \u062D\u0641\u0638 \u0627\u0644\u0642\u0648\u0627\u0639\u062F \u0627\u0644\u0623\u0635\u0644\u064A\u0629.",
                L"\u30EB\u30FC\u30EB\u6539\u5909\u30D1\u30C3\u30AF\u3092\u5207\u308A\u66FF\u3048\u307E\u3059\uFF08\u6A19\u6E96\u306F\u539F\u4F5C\u5FE0\u5B9F\uFF09\u3002");
        case 4u:
        default:
            return extras_pick(
                lang,
                L"Return to the main title menu.",
                L"\u0627\u0644\u0639\u0648\u062F\u0629 \u0625\u0644\u0649 \u0627\u0644\u0642\u0627\u0626\u0645\u0629 \u0627\u0644\u0631\u0626\u064A\u0633\u064A\u0629.",
                L"\u30BF\u30A4\u30C8\u30EB\u30E1\u30CB\u30E5\u30FC\u306B\u623B\u308A\u307E\u3059\u3002");
        }
    default:
        return extras_pick(
            lang,
            L"Choose a menu option using Up/Down and press Enter/Z to confirm.",
            L"\u0627\u062E\u062A\u0631 \u0623\u062D\u062F \u0627\u0644\u062E\u064A\u0627\u0631\u0627\u062A \u0628\u0627\u0644\u0623\u0633\u0647\u0645 \u062B\u0645 \u0627\u0636\u063A\u0637 \u0625\u062F\u062E\u0627\u0644 \u0644\u0644\u062A\u0623\u0643\u064A\u062F.",
            L"\u4E0A\u4E0B\u30AD\u30FC\u3067\u9805\u76EE\u3092\u9078\u3073\u3001Enter/Z\u3067\u6C7A\u5B9A\u3057\u307E\u3059\u3002");
    }
}

inline std::wstring classic_mod_display_title(const agy::ModPackManifest& manifest, ClassicLanguage lang) {
    const std::string* chosen = &manifest.title.en;
    if (lang == ClassicLanguage::arabic && !manifest.title.ar.empty()) {
        chosen = &manifest.title.ar;
    } else if (lang == ClassicLanguage::japanese && !manifest.title.ja.empty()) {
        chosen = &manifest.title.ja;
    }
    if (!chosen->empty()) {
        return classic_story_utf8_to_wide(*chosen);
    }
    if (!manifest.title.en.empty()) {
        return classic_story_utf8_to_wide(manifest.title.en);
    }
    return classic_story_utf8_to_wide(manifest.pack_id);
}

inline ClassicFrontendDashboardView ClassicHostOfflineExtras::build_frontend_dashboard(
    const ClassicAudioMixer& mixer,
    bool mod_active,
    const std::wstring& mod_title,
    ClassicLanguage lang) const {
    ClassicFrontendDashboardView out{};
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    out.description_badge = std::wstring(extras_pick(
        lang,
        L"SELECTED ACTION",
        L"\u0648\u0635\u0641 \u0627\u0644\u062E\u064A\u0627\u0631 \u0627\u0644\u0645\u062D\u062F\u062F",
        L"\u9078\u629E\u4E2D\u306E\u9805\u76EE"));
    out.focused_description = std::wstring(frontend_action_description_view(
        shell_.current_screen(), shell_.focused_index(), lang));

    const bool is_muted = mixer.is_muted() || preview_muted_;
    const int bgm_pct = std::clamp(static_cast<int>(mixer.bgm_volume() * 100.0f + 0.5f), 0, 100);
    const std::wstring pct_s = rtl
        ? (L"\u202A" + std::to_wstring(bgm_pct) + L"%\u202C")
        : (std::to_wstring(bgm_pct) + L"%");
    const std::wstring audio_val = is_muted
        ? std::wstring(extras_pick(lang, L"Muted", L"\u0645\u0643\u062A\u0648\u0645", L"\u30DF\u30E5\u30FC\u30C8"))
        : (std::wstring(extras_pick(lang, L"On ", L"\u0645\u0641\u0639\u0651\u0644 ", L"\u6709\u52B9 ")) + pct_s);

    const std::wstring mod_val = mod_active
        ? (!mod_title.empty()
            ? (mod_title.size() > 12u ? (mod_title.substr(0u, 9u) + L"...") : mod_title)
            : std::wstring(extras_pick(lang, L"Custom Mod", L"\u0625\u0636\u0627\u0641\u0629 \u0645\u062E\u0635\u0635\u0629", L"\u30AB\u30B9\u30BF\u30E0")))
        : std::wstring(extras_pick(lang, L"Classic", L"\u0643\u0644\u0627\u0633\u064A\u0643\u064A", L"\u6A19\u6E96"));

    out.profile_pills = {{
        {std::wstring(extras_pick(lang, L"LANGUAGE", L"\u0627\u0644\u0644\u063A\u0629", L"\u8A00\u8A9E")),
         std::wstring(extras_pick(lang, L"English", L"\u0627\u0644\u0639\u0631\u0628\u064A\u0629", L"\u65E5\u672C\u8A9E")),
         false},
        {std::wstring(extras_pick(lang, L"DIFFICULTY", L"\u0627\u0644\u0635\u0639\u0648\u0628\u0629", L"\u96E3\u6613\u5EA6")),
         difficulty_badge(lang),
         difficulty_.id != agy::DifficultyProfileId::original},
        {std::wstring(extras_pick(lang, L"SHADER", L"\u0627\u0644\u0645\u0638\u0647\u0631", L"\u30B7\u30A7\u30FC\u30C0\u30FC")),
         shader_label(lang),
         !is_shader_passthrough()},
        {std::wstring(extras_pick(lang, L"AUDIO", L"\u0627\u0644\u0635\u0648\u062A", L"\u30AA\u30FC\u30C7\u30A3\u30AA")),
         audio_val,
         is_muted},
        {std::wstring(extras_pick(lang, L"ACTIVE MOD", L"\u0627\u0644\u0625\u0636\u0627\u0641\u0629", L"\u30E2\u30C3\u30C9")),
         mod_val,
         mod_active},
    }};
    if (rtl) {
        std::reverse(out.profile_pills.begin(), out.profile_pills.end());
    }
    return out;
}

inline bool apply_classic_frontend_stage_selection(std::uint8_t stage0,
                                                   const MatchContent& content,
                                                   MatchRuntimeState& in_out_state) {
    if (stage0 >= 34u || !content.data) {
        return false;
    }
    const auto& data = *content.data;
    if (data.classic_fixtures && data.world_step &&
        !data.field_players.team_types.empty() && !data.goalkeepers.team_types.empty()) {
        try {
            const auto home_types = setup_classic_fixture_home_types(
                ClassicFixtureHomeTypes{}, stage0, std::nullopt, *data.classic_fixtures, true);
            const auto& away_rec = select_classic_fixture_record(*data.classic_fixtures, stage0);
            ClassicMatchFixtureSpec spec{};
            spec.opponent_stage = stage0;
            spec.campaign = data.classic_progression
                ? data.classic_progression->campaign_by_stage[stage0]
                : default_classic_campaign_for_stage(stage0);
            spec.half_clock = classic_regulation_half_clock(static_cast<std::uint8_t>(stage0 + 3u));
            spec.home_shape = {home_types.formation, 0u};
            if (!away_rec.empty()) {
                spec.away_shape = {static_cast<std::uint8_t>(away_rec[0] & 15u),
                                   static_cast<std::uint8_t>(away_rec[0] >> 4u)};
            }
            for (std::size_t slot = 0u; slot < 11u; ++slot) {
                spec.home_lineup[slot] = {home_types.main_types[slot], 0u, std::nullopt};
                spec.away_lineup[slot] = {0u, 0u, std::nullopt};
            }
            for (std::size_t i = 9u; i + 1u < away_rec.size(); i += 2u) {
                const auto slot1 = away_rec[i];
                if (slot1 >= 1u && slot1 <= 11u) {
                    spec.away_lineup[slot1 - 1u].type = away_rec[i + 1u];
                }
            }
            in_out_state.session = create_classic_match_session(
                spec, data.field_players, data.goalkeepers, *data.world_step);
            if (!in_out_state.session.lifecycle) {
                in_out_state.session.lifecycle.emplace();
            }
            in_out_state.session.lifecycle->opponent2b = static_cast<std::uint8_t>(stage0 + 3u);
            return true;
        } catch (const std::exception&) {
        }
    }
    if (!in_out_state.session.experience) {
        in_out_state.session.experience.emplace();
    }
    in_out_state.session.experience->opponent_stage = stage0;
    in_out_state.session.experience->campaign = data.classic_progression
        ? data.classic_progression->campaign_by_stage[stage0]
        : default_classic_campaign_for_stage(stage0);
    in_out_state.session.current.clock.remaining =
        classic_regulation_half_clock(static_cast<std::uint8_t>(stage0 + 3u));
    if (!in_out_state.session.lifecycle) {
        in_out_state.session.lifecycle.emplace();
    }
    in_out_state.session.lifecycle->opponent2b = static_cast<std::uint8_t>(stage0 + 3u);
    return true;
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

inline std::wstring_view classic_campaign_cup_label(std::uint8_t cup_index, ClassicLanguage lang) noexcept {
    switch (cup_index) {
    case 0:
        return ClassicHostOfflineExtras::extras_pick(
            lang, L"Rio Cup", L"\u0643\u0623\u0633 \u0631\u064A\u0648", L"\u30EA\u30AA\u30AB\u30C3\u30D7");
    case 1:
        return ClassicHostOfflineExtras::extras_pick(
            lang, L"High School", L"\u0627\u0644\u0645\u062F\u0627\u0631\u0633", L"\u9AD8\u6821\u5927\u4F1A");
    case 2:
        return ClassicHostOfflineExtras::extras_pick(
            lang, L"Nationals", L"\u0627\u0644\u0648\u0637\u0646\u064A\u0629", L"\u5168\u56FD\u5927\u4F1A");
    case 3:
        return ClassicHostOfflineExtras::extras_pick(
            lang, L"Europe Tour", L"\u062C\u0648\u0644\u0629 \u0623\u0648\u0631\u0648\u0628\u0627", L"\u6B27\u5DDE\u9060\u5F81");
    case 4:
    default:
        return ClassicHostOfflineExtras::extras_pick(
            lang, L"World Youth", L"\u0627\u0644\u0639\u0627\u0644\u0645", L"\u30EF\u30FC\u30EB\u30C9");
    }
}

inline ClassicCampaignCupStepperView ClassicHostOfflineExtras::build_campaign_cup_stepper(
    std::uint8_t stage_zero_based,
    bool campaign_completed,
    ClassicLanguage lang) const {
    ClassicCampaignCupStepperView out{};
    const std::uint8_t clamped = std::min<std::uint8_t>(stage_zero_based, 33u);
    const std::uint8_t active_cup = classic_campaign_cup_index(clamped);
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    out.stage_zero_based = clamped;
    out.active_cup_index = active_cup;
    out.campaign_completed = campaign_completed;
    for (std::size_t col = 0u; col < 5u; ++col) {
        const std::uint8_t cup_idx = rtl
            ? static_cast<std::uint8_t>(4u - col)
            : static_cast<std::uint8_t>(col);
        out.steps[col].cup_index = cup_idx;
        out.steps[col].completed = campaign_completed || (cup_idx < active_cup);
        out.steps[col].active = (!campaign_completed) && (cup_idx == active_cup);
        out.steps[col].label = std::wstring(classic_campaign_cup_label(cup_idx, lang));
    }
    return out;
}

inline ClassicAudioStatusPill ClassicHostOfflineExtras::build_audio_status_pill(
    const ClassicAudioMixer& mixer,
    ClassicLanguage lang) const {
    ClassicAudioStatusPill out{};
    const bool is_muted = mixer.is_muted() || preview_muted_;
    out.muted = is_muted;
    out.active = is_muted;
    if (is_muted) {
        out.label = std::wstring(extras_pick(
            lang, L"Muted", L"\u0645\u0643\u062A\u0648\u0645", L"\u30DF\u30E5\u30FC\u30C8"));
    }
    const bool rtl = is_classic_rtl(lang);
    const int bgm_pct = std::clamp(static_cast<int>(mixer.bgm_volume() * 100.0f + 0.5f), 0, 100);
    const int sfx_pct = std::clamp(static_cast<int>(mixer.sfx_volume() * 100.0f + 0.5f), 0, 100);
    const auto fmt_pct = [&](int pct) -> std::wstring {
        const std::wstring s = std::to_wstring(pct) + L"%";
        return rtl ? (L"\u202A" + s + L"\u202C") : s;
    };
    const std::wstring prefix = std::wstring(extras_pick(
        lang, L"Audio Mix: ", L"\u0645\u0632\u062C \u0627\u0644\u0635\u0648\u062A: ", L"\u97F3\u91CF\u8A2D\u5B9A: "));
    const std::wstring bgm_lbl = std::wstring(extras_pick(
        lang, L"BGM ", L"\u0627\u0644\u0645\u0648\u0633\u064A\u0642\u0649 ", L"\u97F3\u697D "));
    const std::wstring sfx_lbl = std::wstring(extras_pick(
        lang, L"SFX ", L"\u0627\u0644\u0645\u0624\u062B\u0631\u0627\u062A ", L"\u52B9\u679C\u97F3 "));
    const std::wstring state_lbl = std::wstring(is_muted
        ? extras_pick(lang, L"Muted (M)", L"\u0645\u0643\u062A\u0648\u0645 (\u202AM\u202C)", L"\u30DF\u30E5\u30FC\u30C8 (M)")
        : extras_pick(lang, L"Active (M Mute)", L"\u0646\u0634\u0637 (\u202AM\u202C \u0643\u062A\u0645)", L"\u6709\u52B9 (M \u6D88\u97F3)"));
    out.settings_mix_summary = prefix + bgm_lbl + fmt_pct(bgm_pct) + L" \u00B7 " + sfx_lbl + fmt_pct(sfx_pct) + L" \u00B7 " + state_lbl;
    return out;
}

inline std::array<std::uint16_t, 5> classic_resolve_player_compare_metrics(
    std::uint8_t slot_id,
    std::uint8_t type,
    std::uint8_t flags,
    std::uint8_t alternate_type,
    std::uint8_t level,
    std::uint16_t stamina,
    bool is_gk,
    const ShotContent* data) noexcept {
    std::uint16_t kick = 0u;
    std::uint16_t dribble = 0u;
    std::uint16_t pass = 0u;
    std::uint16_t tackle_block = 0u;
    const std::uint16_t guts = stamina;

    if (data != nullptr) {
        if (!is_gk && !data->field_players.skills.empty()) {
            const std::uint8_t probe_id = (slot_id > 0u && slot_id <= 21u && slot_id != 11u)
                ? slot_id
                : std::uint8_t{10u};
            if (type != 0u || probe_id >= 11u) {
                try {
                    const FieldPlayerRecord rec{probe_id, type, flags, alternate_type, level};
                    const auto prof = resolve_field_player_profile(rec, data->field_players);
                    const auto eval_table = [&](const FieldDefenseContent& table, std::uint8_t act) -> std::uint16_t {
                        if (act >= table.moves.size() || table.moves[act].empty()) {
                            return 0u;
                        }
                        const std::uint8_t skill = table.skill_selectors[act][0];
                        if (skill == 0u || skill >= prof.skills.size()) {
                            return 0u;
                        }
                        return prepare_field_defender({prof.skills, level, act, 0u, 0u}, table).base_strength;
                    };
                    kick = eval_table(data->attack, 0u);
                    pass = eval_table(data->attack, 1u);
                    dribble = eval_table(data->attack, 2u);
                    const std::uint16_t tackle = eval_table(data->defense, 0u);
                    const std::uint16_t block = eval_table(data->defense, 2u);
                    tackle_block = (tackle > 0u && block > 0u)
                        ? static_cast<std::uint16_t>((unsigned(tackle) + unsigned(block) + 1u) / 2u)
                        : std::max(tackle, block);
                } catch (...) {
                    // Fall through to deterministic level/type scaling if pack tables are incomplete.
                }
            }
        } else if (is_gk && !data->goalkeepers.skills.empty()) {
            const std::uint8_t probe_id = (slot_id == 11u) ? std::uint8_t{11u} : std::uint8_t{0u};
            if (type != 0u || probe_id == 11u) {
                try {
                    const FieldPlayerRecord rec{probe_id, type, flags, alternate_type, level};
                    const auto ref = resolve_player_profile_reference(rec, data->goalkeepers);
                    if (ref.profile_id < data->goalkeepers.skills.size()) {
                        const auto& kskills = data->goalkeepers.skills[ref.profile_id];
                        const auto eval_keeper = [&](std::uint8_t act) -> std::uint16_t {
                            if (act >= data->keeper.moves.size() || data->keeper.moves[act].empty()) {
                                return 0u;
                            }
                            const std::uint8_t sel = data->keeper.skill_selectors[act];
                            if (sel < 23u || static_cast<std::size_t>(sel - 23u) >= kskills.size()) {
                                return 0u;
                            }
                            const std::uint8_t idx = standard_skill_index(
                                kskills[sel - 23u], level, data->keeper.moves[act][0].skill_modifier);
                            return idx < data->keeper.strength_curve.size()
                                ? data->keeper.strength_curve[idx]
                                : std::uint16_t{0u};
                        };
                        const std::uint16_t catch_val = eval_keeper(0u);
                        const std::uint16_t punch_val = eval_keeper(1u);
                        tackle_block = std::max(catch_val, punch_val);
                    }
                } catch (...) {
                }
            }
        }
    }

    const unsigned base = 24u + std::min<unsigned>(level, 60u) * 2u + ((unsigned(type) * 7u) % 19u);
    if (kick == 0u) kick = static_cast<std::uint16_t>(base + 4u);
    if (dribble == 0u) dribble = static_cast<std::uint16_t>(base + 2u);
    if (pass == 0u) pass = static_cast<std::uint16_t>(base + 1u);
    if (tackle_block == 0u) tackle_block = static_cast<std::uint16_t>(base > 2u ? base - 2u : base);
    return {kick, dribble, pass, tackle_block, guts};
}

inline ClassicPlayerCompareView ClassicHostOfflineExtras::build_player_compare(
    const ClassicPlayerCompareSide& candidate,
    const std::array<std::uint16_t, 5>& candidate_stats,
    const ClassicPlayerCompareSide& baseline,
    const std::array<std::uint16_t, 5>& baseline_stats,
    ClassicLanguage lang) const {
    ClassicPlayerCompareView out{};
    const bool rtl = is_classic_rtl(lang);
    out.active = true;
    out.right_to_left = rtl;
    out.title = std::wstring(extras_pick(
        lang,
        L"PLAYER COMPARISON",
        L"\u0645\u0642\u0627\u0631\u0646\u0629 \u0627\u0644\u0644\u0627\u0639\u0628\u064A\u0646",
        L"\u9078\u624B\u80FD\u529B\u6BD4\u8F03"));

    if (rtl) {
        out.display_left = baseline;
        out.display_right = candidate;
    } else {
        out.display_left = candidate;
        out.display_right = baseline;
    }

    const std::array<std::wstring_view, 5> labels{{
        extras_pick(lang, L"Kick", L"\u0627\u0644\u062A\u0633\u062F\u064A\u062F", L"\u30AD\u30C3\u30AF"),
        extras_pick(lang, L"Dribble", L"\u0627\u0644\u0645\u0631\u0627\u0648\u063A\u0629", L"\u30C9\u30EA\u30D6\u30EB"),
        extras_pick(lang, L"Pass", L"\u0627\u0644\u062A\u0645\u0631\u064A\u0631", L"\u30D1\u30B9"),
        extras_pick(lang, L"Tackle/Block", L"\u0627\u0644\u0627\u0641\u062A\u0643\u0627\u0643", L"\u5B88\u5099\u529B"),
        extras_pick(lang, L"Guts", L"\u0627\u0644\u0644\u064A\u0627\u0642\u0629", L"\u30AC\u30C3\u30C4"),
    }};

    const auto fmt_num = [rtl](unsigned v) -> std::wstring {
        const auto s = std::to_wstring(v);
        return rtl ? (L"\u202A" + s + L"\u202C") : s;
    };

    for (std::size_t idx = 0u; idx < 5u; ++idx) {
        auto& row = out.rows[idx];
        const std::uint16_t cand_v = candidate_stats[idx];
        const std::uint16_t base_v = baseline_stats[idx];
        const std::int32_t diff = static_cast<std::int32_t>(cand_v) - static_cast<std::int32_t>(base_v);
        row.label = std::wstring(labels[idx]);
        row.candidate_val = cand_v;
        row.baseline_val = base_v;
        row.delta = diff;
        row.delta_sign = diff > 0 ? std::int8_t{1} : (diff < 0 ? std::int8_t{-1} : std::int8_t{0});
        row.left_val_text = rtl ? fmt_num(base_v) : fmt_num(cand_v);
        row.right_val_text = rtl ? fmt_num(cand_v) : fmt_num(base_v);
        const std::wstring raw_delta = diff > 0
            ? (L"+" + std::to_wstring(diff))
            : (diff < 0 ? std::to_wstring(diff) : L"0");
        row.delta_text = rtl ? (L"\u202A" + raw_delta + L"\u202C") : raw_delta;
    }
    return out;
}

inline ClassicPlayerCompareView ClassicHostOfflineExtras::build_match_player_compare(
    const MatchRuntimeState& state,
    const MatchContent& content,
    std::uint8_t candidate_slot,
    bool candidate_is_reserve,
    const ClassicBenchEntry* candidate_bench,
    std::uint8_t baseline_slot,
    ClassicLanguage lang,
    const ClassicNameBankOverride* custom_names) const {
    const bool rtl = is_classic_rtl(lang);
    const auto& field = state.session.current.field;
    const ShotContent* shot_data = content.data ? &*content.data : nullptr;
    const auto fmt_lv = [&](std::uint8_t lv) -> std::wstring {
        const std::wstring pfx = std::wstring(extras_pick(lang, L"Lv", L"\u0645.", L"Lv"));
        const std::wstring num = std::to_wstring(static_cast<unsigned>(lv));
        return rtl ? (pfx + L"\u202A" + num + L"\u202C") : (pfx + num);
    };

    const auto make_roster_side = [&](std::uint8_t slot, std::wstring_view role_tag,
                                      std::array<std::uint16_t, 5>& out_stats) -> ClassicPlayerCompareSide {
        const std::uint8_t clamped = slot < 22u ? slot : std::uint8_t{0u};
        const auto& p = field.roster[clamped];
        ClassicPlayerCompareSide side{};
        side.slot_id = clamped;
        side.player_type = p.type;
        side.level = p.level;
        side.stamina = p.stamina;
        side.is_reserve = false;
        side.is_home = (clamped < 11u);
        side.role_tag = std::wstring(role_tag);
        side.name = (p.type != 0u)
            ? classic_player_type_name(p.type, lang, custom_names)
            : classic_player_slot_text(clamped, lang);
        side.lv_label = fmt_lv(p.level);
        out_stats = classic_resolve_player_compare_metrics(
            clamped, p.type, 0u, 0u, p.level, p.stamina,
            (clamped == 0u || clamped == 11u), shot_data);
        return side;
    };

    std::array<std::uint16_t, 5> cand_stats{};
    std::array<std::uint16_t, 5> base_stats{};
    ClassicPlayerCompareSide cand_side{};
    if (candidate_is_reserve && candidate_bench != nullptr && candidate_bench->type != 0u) {
        const auto& b = *candidate_bench;
        const bool is_gk = (candidate_slot >= kClassicOutfieldBenchCount);
        cand_side.slot_id = candidate_slot;
        cand_side.player_type = b.type;
        cand_side.level = b.level;
        cand_side.stamina = b.stamina;
        cand_side.is_reserve = true;
        cand_side.is_home = true;
        cand_side.role_tag = std::wstring(extras_pick(
            lang, L"SUB IN", L"\u0627\u0644\u0628\u062F\u064A\u0644", L"\u4EA4\u4EE3"));
        cand_side.name = classic_player_type_name(b.type, lang, custom_names);
        cand_side.lv_label = fmt_lv(b.level);
        cand_stats = classic_resolve_player_compare_metrics(
            is_gk ? std::uint8_t{0u} : std::uint8_t{10u},
            b.type, 0u, 0u, b.level, b.stamina,
            is_gk, shot_data);
    } else {
        const auto cand_tag = (candidate_slot < 11u && baseline_slot < 11u)
            ? extras_pick(lang, L"PICK", L"\u0627\u0644\u0645\u062E\u062A\u0627\u0631", L"\u9078\u629E")
            : extras_pick(lang, L"HOME", L"\u0627\u0644\u0645\u0646\u062A\u062E\u0628", L"\u5473\u65B9");
        cand_side = make_roster_side(candidate_slot, cand_tag, cand_stats);
    }

    const auto base_tag = (baseline_slot >= 11u)
        ? extras_pick(lang, L"RIVAL", L"\u0627\u0644\u062E\u0635\u0645", L"\u76F8\u624B")
        : extras_pick(lang, L"ACTIVE", L"\u0627\u0644\u062D\u0627\u0644\u064A", L"\u73FE\u5728");
    const auto base_side = make_roster_side(baseline_slot, base_tag, base_stats);

    return build_player_compare(cand_side, cand_stats, base_side, base_stats, lang);
}

inline ClassicActionMenuCardView ClassicHostOfflineExtras::build_action_menu_card_view(
    const MatchRuntimeState& state,
    const MatchContent& content,
    ClassicLanguage lang,
    const ClassicNameBankOverride* name_overrides) const {
    ClassicActionMenuCardView out{};
    const auto& session = state.session;
    const bool has_special_menu =
        session.special_move_context.has_value() && session.special_move_context->menu.has_value();
    const bool live_action_menu =
        (session.phase == FieldSessionPhase::human_action_menu && session.action.has_value()) ||
        has_special_menu;
    if (!preview_action_menu_ && !live_action_menu) {
        return out;
    }

    const bool rtl = is_classic_rtl(lang);
    out.active = true;
    out.right_to_left = rtl;
    out.display_left_is_carrier = !rtl;

    const auto& field = session.current.field;
    const std::uint8_t stage0 = (session.experience && session.experience->opponent_stage < 34u)
        ? session.experience->opponent_stage
        : std::uint8_t{0u};
    const std::uint8_t away_team_id =
        static_cast<std::uint8_t>((static_cast<unsigned>(stage0) + 3u) % classic_team_kit_count);

    std::uint8_t carrier_slot = (field.ball_owner < 22u)
        ? field.ball_owner
        : (field.side == 0u ? std::uint8_t{10u} : std::uint8_t{20u});
    if (has_special_menu && session.special_move_context->menu->actor_slot < 22u) {
        carrier_slot = session.special_move_context->menu->actor_slot;
    } else if (preview_action_menu_ && !live_action_menu && carrier_slot == 0u && field.roster[10].type != 0u) {
        carrier_slot = 10u;
    }
    const bool carrier_is_home = (carrier_slot < 11u);

    std::uint8_t defender_slot = carrier_is_home ? std::uint8_t{12u} : std::uint8_t{2u};
    if (session.recovery && session.recovery->opposing_player < 22u &&
        session.recovery->opposing_player != carrier_slot) {
        defender_slot = session.recovery->opposing_player;
    } else if (session.shot_progress && session.shot_progress->defender_id < 22u &&
               session.shot_progress->defender_id != carrier_slot) {
        defender_slot = session.shot_progress->defender_id;
    } else if (session.scheduling && session.scheduling->selected_ids[0] >= 1u &&
               session.scheduling->selected_ids[0] < 22u &&
               session.scheduling->selected_ids[0] != carrier_slot) {
        defender_slot = session.scheduling->selected_ids[0];
    } else if (session.keeper_decision || session.keeper_menu_action) {
        defender_slot = carrier_is_home ? std::uint8_t{11u} : std::uint8_t{0u};
    }

    out.carrier_slot = carrier_slot;
    out.defender_slot = defender_slot;

    const auto& carrier = field.roster[carrier_slot < 22u ? carrier_slot : 0u];
    const auto& defender = field.roster[defender_slot < 22u ? defender_slot : 12u];
    const std::uint16_t carrier_guts = preview_low_guts_ ? std::uint16_t{120u} : carrier.stamina;
    out.carrier_guts = carrier_guts;

    auto rtl_wrap = [rtl](std::wstring s) -> std::wstring {
        return rtl ? (L"\u202A" + std::move(s) + L"\u202C") : s;
    };
    auto num_str = [rtl](unsigned v) -> std::wstring {
        const auto s = std::to_wstring(v);
        return rtl ? (L"\u202A" + s + L"\u202C") : s;
    };
    auto shirt_num_of = [](std::uint8_t slot) noexcept -> unsigned {
        return (slot == 0u || slot == 11u) ? 1u : (slot < 11u ? unsigned(slot) : unsigned(slot - 10u));
    };

    const std::wstring carrier_num = std::to_wstring(shirt_num_of(carrier_slot));
    const std::wstring defender_num = std::to_wstring(shirt_num_of(defender_slot));
    const bool defender_is_gk = (defender_slot == 0u || defender_slot == 11u);

    out.carrier_name = (carrier.type != 0u)
        ? classic_player_type_name(carrier.type, lang, name_overrides)
        : classic_player_slot_text(carrier_slot, lang);
    out.defender_name = (defender.type != 0u)
        ? classic_player_type_name(defender.type, lang, name_overrides)
        : classic_player_slot_text(defender_slot, lang);

    switch (lang) {
    case ClassicLanguage::arabic:
        out.title = L"\u0642\u0627\u0626\u0645\u0629 \u0623\u0648\u0627\u0645\u0631 \u0627\u0644\u0644\u0639\u0628  \u00B7  \u062A\u062D\u062F\u064A \u0627\u0644\u0645\u0648\u0627\u062C\u0647\u0629";
        out.carrier_badge = L"\u062D\u0627\u0645\u0644 \u0627\u0644\u0643\u0631\u0629 \u00B7 " + num_str(shirt_num_of(carrier_slot));
        out.defender_badge = (defender_is_gk ? std::wstring(L"\u0627\u0644\u062D\u0627\u0631\u0633 \u00B7 ") : std::wstring(L"\u0627\u0644\u0645\u062F\u0627\u0641\u0639 \u00B7 ")) +
                             num_str(shirt_num_of(defender_slot));
        out.carrier_lv_guts = L"\u0645." + num_str(carrier.level) + L"  \u00B7  \u0627\u0644\u0644\u064A\u0627\u0642\u0629 " + num_str(carrier_guts);
        out.defender_lv_guts = L"\u0645." + num_str(defender.level) + L"  \u00B7  \u0627\u0644\u0644\u064A\u0627\u0642\u0629 " + num_str(defender.stamina);
        out.options_header = L"\u062E\u064A\u0627\u0631\u0627\u062A \u0627\u0644\u0623\u062F\u0627\u0621";
        out.controls_hint = L"\u0623\u0639\u0644\u0649/\u0623\u0633\u0641\u0644 \u0644\u0644\u0627\u062E\u062A\u064A\u0627\u0631  \u00B7  " +
                            rtl_wrap(L"Z/Enter") + L" \u0644\u0644\u062A\u0623\u0643\u064A\u062F";
        break;
    case ClassicLanguage::japanese:
        out.title = L"\u30B3\u30DE\u30F3\u30C9\u9078\u629E  \u00B7  \u5BFE\u6C7A\u30B9\u30C6\u30FC\u30BF\u30B9";
        out.carrier_badge = L"#" + carrier_num + L" \u30DC\u30FC\u30EB\u4FDD\u6301\u8005";
        out.defender_badge = (defender_is_gk ? std::wstring(L"\u30AD\u30FC\u30D1\u30FC #") : std::wstring(L"\u30C7\u30A3\u30D5\u30A7\u30F3\u30C0\u30FC #")) +
                             defender_num;
        out.carrier_lv_guts = L"\u30EC\u30D9\u30EB" + std::to_wstring(carrier.level) + L"  \u00B7  \u30AC\u30C3\u30C4 " + std::to_wstring(carrier_guts);
        out.defender_lv_guts = L"\u30EC\u30D9\u30EB" + std::to_wstring(defender.level) + L"  \u00B7  \u30AC\u30C3\u30C4 " + std::to_wstring(defender.stamina);
        out.options_header = L"\u30A2\u30AF\u30B7\u30E7\u30F3\u4E00\u89A7";
        out.controls_hint = L"\u4E0A\u4E0B \u9078\u629E  \u00B7  Z/Enter \u6C7A\u5B9A  \u00B7  \u30D1\u30EF\u30FC\uFF06\u30AC\u30C3\u30C4\u78BA\u8A8D";
        break;
    case ClassicLanguage::english:
    default:
        out.title = L"ACTION COMMAND MENU  \u00B7  DUEL CLASH";
        out.carrier_badge = L"#" + carrier_num + L" BALL CARRIER";
        out.defender_badge = (defender_is_gk ? std::wstring(L"KEEPER #") : std::wstring(L"DEFENDER #")) + defender_num;
        out.carrier_lv_guts = L"Lv" + std::to_wstring(carrier.level) + L"  \u00B7  Guts " + std::to_wstring(carrier_guts);
        out.defender_lv_guts = L"Lv" + std::to_wstring(defender.level) + L"  \u00B7  Guts " + std::to_wstring(defender.stamina);
        out.options_header = L"ACTION COMMANDS";
        out.controls_hint = L"Up/Down Select  \u00B7  Z/Enter Confirm  \u00B7  Compare Power & Guts";
        break;
    }

    const auto make_portrait = [&](std::uint8_t slot, std::uint8_t type, bool is_carrier) {
        ClassicStoryPortraitSlotView p{};
        std::uint8_t aid = type;
        if (aid == 0u) {
            aid = static_cast<std::uint8_t>(shirt_num_of(slot));
        }
        p.visible = true;
        p.active = is_carrier;
        p.actor_id = aid;
        p.portrait_id = "actor_" + std::to_string(static_cast<unsigned>(aid));
        p.expression = is_carrier ? "determined" : "focused";
        p.team_id = (slot < 11u) ? std::uint8_t{0u} : away_team_id;
        p.away_kit = (slot >= 11u);
        p.mirror_horizontal = is_carrier ? rtl : !rtl;
        return p;
    };
    out.carrier_portrait = make_portrait(carrier_slot, carrier.type, true);
    out.defender_portrait = make_portrait(defender_slot, defender.type, false);

    if (rtl) {
        out.display_left_badge = out.defender_badge;
        out.display_right_badge = out.carrier_badge;
        out.display_left_name = out.defender_name;
        out.display_right_name = out.carrier_name;
        out.display_left_lv_guts = out.defender_lv_guts;
        out.display_right_lv_guts = out.carrier_lv_guts;
        out.display_left_portrait = out.defender_portrait;
        out.display_right_portrait = out.carrier_portrait;
    } else {
        out.display_left_badge = out.carrier_badge;
        out.display_right_badge = out.defender_badge;
        out.display_left_name = out.carrier_name;
        out.display_right_name = out.defender_name;
        out.display_left_lv_guts = out.carrier_lv_guts;
        out.display_right_lv_guts = out.defender_lv_guts;
        out.display_left_portrait = out.carrier_portrait;
        out.display_right_portrait = out.defender_portrait;
    }

    const ShotContent* shot_ptr = content.data ? &(*content.data) : nullptr;
    const auto carrier_metrics = classic_resolve_player_compare_metrics(
        carrier_slot, carrier.type, 0u, 0u, carrier.level, carrier_guts,
        (carrier_slot == 0u || carrier_slot == 11u), shot_ptr);
    const auto defender_metrics = classic_resolve_player_compare_metrics(
        defender_slot, defender.type, 0u, 0u, defender.level, defender.stamina,
        defender_is_gk, shot_ptr);

    std::uint8_t selected_code = 6u;
    if (has_special_menu) {
        selected_code = 6u;
    } else if (session.action) {
        selected_code = session.action->action;
        if (content.data) {
            if (const auto mv = match_action_menu_view(session, *content.data)) {
                const std::uint8_t dir_act = mv->directions[session.action->cursor & 3u];
                if (dir_act != 255u) {
                    selected_code = dir_act;
                }
            }
        }
    }

    unsigned sp_ordinal = 1u;
    if (has_special_menu) {
        sp_ordinal = static_cast<unsigned>(session.special_move_context->menu->chooser.cursor);
        if (sp_ordinal == 0u) {
            sp_ordinal = 1u;
        }
    }

    const auto lookup_attack_cost = [&](std::uint8_t act_code, std::uint8_t raw_idx) -> std::uint16_t {
        if (act_code == 6u && has_special_menu && session.special_move_context->menu->inspection) {
            return session.special_move_context->menu->inspection->raw_cost;
        }
        std::uint16_t cost = 0u;
        if (content.data) {
            const std::uint8_t table_act = (act_code == 6u) ? std::uint8_t{0u} : act_code;
            const auto& table = content.data->attack;
            if (table_act < table.moves.size() && raw_idx < table.moves[table_act].size()) {
                const auto& row = table.moves[table_act][raw_idx];
                cost = static_cast<std::uint16_t>(
                    unsigned(row.cost_low) | ((unsigned(row.cost_high_flags) & 3u) << 8u));
            }
        }
        if (cost == 0u) {
            switch (act_code) {
            case 6u: return std::uint16_t{240u};
            case 3u: return std::uint16_t{80u};
            case 0u: return content.data ? std::uint16_t{0u} : std::uint16_t{60u};
            default: return std::uint16_t{0u};
            }
        }
        return cost;
    };

    const auto action_power_for = [&](std::uint8_t act_code) -> std::uint16_t {
        std::uint16_t pw = 0u;
        switch (act_code) {
        case 2u: pw = carrier_metrics[1]; break;
        case 1u: pw = carrier_metrics[2]; break;
        case 3u: pw = static_cast<std::uint16_t>((unsigned(carrier_metrics[1]) + unsigned(carrier_metrics[2]) + 1u) / 2u + 14u); break;
        case 0u: pw = carrier_metrics[0]; break;
        case 6u:
        default: pw = static_cast<std::uint16_t>(unsigned(carrier_metrics[0]) + 42u); break;
        }
        if (session.action && session.action->power > 0u && act_code == selected_code) {
            pw = session.action->power;
        }
        return std::max<std::uint16_t>(1u, pw);
    };

    const std::array<std::uint8_t, 5> kOrder{{2u, 1u, 3u, 0u, 6u}};
    out.options.reserve(kOrder.size());
    bool any_selected = false;
    for (std::size_t idx = 0u; idx < kOrder.size(); ++idx) {
        const std::uint8_t code = kOrder[idx];
        ClassicActionOptionRow row{};
        row.action_code = code;
        row.is_special = (code == 6u);
        row.selected = (code == selected_code);
        any_selected = any_selected || row.selected;
        row.guts_cost = lookup_attack_cost(code, code == 6u ? std::uint8_t{1u} : std::uint8_t{0u});
        row.affordable = (carrier_guts >= row.guts_cost);
        if (code == 6u && has_special_menu &&
            session.special_move_context->menu->stage == SpecialMoveMenuStage::denied) {
            row.affordable = false;
        }
        row.action_power = action_power_for(code);

        row.label = classic_action_label(ClassicActionMenuKind::attack, code, lang);
        if (row.is_special) {
            row.label += L" \u00B7 " + classic_special_move_label(sp_ordinal, lang);
        }

        const std::wstring pw_s = num_str(row.action_power);
        const std::wstring cost_s = num_str(row.guts_cost);
        switch (lang) {
        case ClassicLanguage::arabic:
            row.power_label = L"\u0642\u0648\u0629 " + pw_s;
            row.cost_label = cost_s + L" \u0644\u064A\u0627\u0642\u0629";
            row.status_badge = row.affordable ? L"\u062C\u0627\u0647\u0632" : L"\u0645\u0646\u062E\u0641\u0636";
            break;
        case ClassicLanguage::japanese:
            row.power_label = L"\u5A01\u529B " + pw_s;
            row.cost_label = cost_s + L" \u30AC\u30C3\u30C4";
            row.status_badge = row.affordable ? L"\u767A\u52D5\u53EF" : L"\u30AC\u30C3\u30C4\u4E0D\u8DB3";
            break;
        case ClassicLanguage::english:
        default:
            row.power_label = L"Pw " + pw_s;
            row.cost_label = cost_s + L" Guts";
            row.status_badge = row.affordable ? L"READY" : L"LOW GUTS";
            break;
        }
        out.options.push_back(std::move(row));
    }
    if (!any_selected && !out.options.empty()) {
        out.options.back().selected = true;
    }

    const ClassicActionOptionRow* sel_row = &out.options.back();
    for (const auto& r : out.options) {
        if (r.selected) {
            sel_row = &r;
            break;
        }
    }

    out.selected_cost = sel_row->guts_cost;
    out.selected_affordable = sel_row->affordable;
    out.remaining_guts = (out.selected_affordable && carrier_guts >= out.selected_cost)
        ? static_cast<std::uint16_t>(carrier_guts - out.selected_cost)
        : std::uint16_t{0u};
    const unsigned max_guts_ref = std::max<unsigned>({999u, carrier_guts, out.selected_cost, 1u});
    out.remaining_guts_pct = static_cast<std::uint8_t>(
        std::clamp<unsigned>((unsigned(out.remaining_guts) * 100u) / max_guts_ref, 0u, 100u));

    out.action_power = sel_row->action_power;
    out.defense_pressure = (session.area_contact && session.area_contact->defender_power > 0u)
        ? session.area_contact->defender_power
        : std::max<std::uint16_t>(1u, defender_metrics[3]);

    const unsigned left_val = rtl ? out.defense_pressure : out.action_power;
    const unsigned total_pw = std::max<unsigned>(1u, unsigned(out.action_power) + unsigned(out.defense_pressure));
    out.left_power_pct = static_cast<std::uint8_t>(
        std::clamp<int>(static_cast<int>((left_val * 100u) / total_pw), 12, 88));

    const std::wstring ap_s = num_str(out.action_power);
    const std::wstring dp_s = num_str(out.defense_pressure);
    const std::wstring cost_s = num_str(out.selected_cost);
    const std::wstring rem_s = num_str(out.remaining_guts);
    const std::wstring cur_s = num_str(carrier_guts);

    switch (lang) {
    case ClassicLanguage::arabic:
        out.power_ratio_label = L"\u0636\u063A\u0637 \u0627\u0644\u062F\u0641\u0627\u0639 " + dp_s +
                                L"  \u0645\u0642\u0627\u0628\u0644  \u0642\u0648\u0629 \u0627\u0644\u062D\u0631\u0643\u0629 " + ap_s;
        out.guts_meter_label = L"\u062A\u0643\u0644\u0641\u0629 \u0627\u0644\u0644\u064A\u0627\u0642\u0629 " + cost_s +
                               L"  \u00B7  \u0627\u0644\u0645\u062A\u0628\u0642\u064A " +
                               rtl_wrap(std::to_wstring(out.remaining_guts) + L"/" + std::to_wstring(carrier_guts));
        out.guts_status_badge = out.selected_affordable ? L"\u062C\u0627\u0647\u0632" : L"\u0644\u064A\u0627\u0642\u0629 \u0645\u0646\u062E\u0641\u0636\u0629";
        break;
    case ClassicLanguage::japanese:
        out.power_ratio_label = L"\u884C\u52D5\u30D1\u30EF\u30FC " + ap_s + L"  vs  \u5B88\u5099\u5727 " + dp_s;
        out.guts_meter_label = L"\u6D88\u8CBB\u30AC\u30C3\u30C4 " + cost_s + L"  \u00B7  \u6B8B\u308A " + rem_s + L" / " + cur_s;
        out.guts_status_badge = out.selected_affordable ? L"\u767A\u52D5\u53EF" : L"\u30AC\u30C3\u30C4\u4E0D\u8DB3";
        break;
    case ClassicLanguage::english:
    default:
        out.power_ratio_label = L"Action Power " + ap_s + L"  vs  Defense Pressure " + dp_s;
        out.guts_meter_label = L"Guts Cost " + cost_s + L"  \u00B7  Remaining " + rem_s + L" / " + cur_s;
        out.guts_status_badge = out.selected_affordable ? L"READY" : L"LOW GUTS";
        break;
    }
    return out;
}

inline ClassicPenaltyShootoutView ClassicHostOfflineExtras::build_penalty_shootout_view(
    const MatchRuntimeState& state,
    const ClassicMatchFlowState& flow,
    ClassicLanguage lang,
    const ClassicNameBankOverride* name_overrides,
    const MatchContent* content) const {
    ClassicPenaltyShootoutView out{};
    const auto& session = state.session;
    const bool live_pk =
        session.phase == FieldSessionPhase::penalty_shootout_pending ||
        flow.stage == ClassicMatchFlowStage::penalties ||
        session.original_penalty.has_value();
    if (!preview_pk_shootout_ && !live_pk) {
        return out;
    }

    const bool rtl = is_classic_rtl(lang);
    out.active = true;
    out.right_to_left = rtl;

    const auto& field = session.current.field;
    const std::uint8_t stage0 = (session.experience && session.experience->opponent_stage < 34u)
        ? session.experience->opponent_stage
        : std::uint8_t{0u};
    const std::uint8_t away_team_id =
        static_cast<std::uint8_t>((static_cast<unsigned>(stage0) + 3u) % classic_team_kit_count);

    bool home_kicking = true;
    if (session.original_penalty && session.original_penalty->first_side619) {
        home_kicking = (*session.original_penalty->first_side619 < 11u);
    } else if (flow.penalties) {
        home_kicking = (flow.penalties->tally.current_side < 11u);
    }
    out.home_kicking = home_kicking;

    std::uint8_t kicker_slot = home_kicking ? std::uint8_t{10u} : std::uint8_t{20u};
    if (session.original_penalty) {
        const std::uint8_t kidx = session.original_penalty->count430
            ? static_cast<std::uint8_t>(*session.original_penalty->count430 % 5u)
            : std::uint8_t{0u};
        const std::uint8_t order_idx = static_cast<std::uint8_t>((home_kicking ? 0u : 5u) + kidx);
        const std::uint8_t cand = session.original_penalty->order431[order_idx];
        if (cand < 22u && (session.original_penalty->order_known_mask & (1u << order_idx)) != 0u) {
            kicker_slot = cand;
        }
    } else if (field.ball_owner < 22u && field.ball_owner != 0u && field.ball_owner != 11u &&
               ((home_kicking && field.ball_owner < 11u) || (!home_kicking && field.ball_owner >= 11u))) {
        kicker_slot = field.ball_owner;
    }
    const std::uint8_t keeper_slot = home_kicking ? std::uint8_t{11u} : std::uint8_t{0u};
    out.kicker_slot = kicker_slot;
    out.keeper_slot = keeper_slot;

    std::uint8_t dir = 2u; // Right corner aim by default in preview
    if (session.original_penalty && session.original_penalty->cursor624) {
        dir = static_cast<std::uint8_t>(*session.original_penalty->cursor624 % 3u);
    } else if (session.action) {
        dir = static_cast<std::uint8_t>(session.action->cursor % 3u);
    }
    out.selected_direction = dir;

    if (flow.penalties) {
        std::size_t hi = 0u, ai = 0u;
        for (const auto& rec : flow.penalties->history) {
            const auto pip = rec.goal_scored ? ClassicPkPipKind::scored : ClassicPkPipKind::missed;
            if (rec.kicking_side < 11u) {
                if (hi < 5u) {
                    out.home_pips_logical[hi++] = pip;
                }
            } else {
                if (ai < 5u) {
                    out.away_pips_logical[ai++] = pip;
                }
            }
        }
        out.home_scored = flow.penalties->tally.home_scored;
        out.away_scored = flow.penalties->tally.away_scored;
        const std::uint8_t rounds_done = std::min(flow.penalties->tally.home_taken, flow.penalties->tally.away_taken);
        out.round_number = static_cast<std::uint8_t>(rounds_done + 1u);
        out.sudden_death = (out.round_number > 5u) ||
                           (flow.penalties->tally.home_taken >= 5u && flow.penalties->tally.away_taken >= 5u);
    } else if (session.original_penalty) {
        out.home_scored = session.original_penalty->goals610[0];
        out.away_scored = session.original_penalty->goals610[1];
        for (std::size_t i = 0u; i < 5u && i < out.home_scored; ++i) {
            out.home_pips_logical[i] = ClassicPkPipKind::scored;
        }
        for (std::size_t i = 0u; i < 5u && i < out.away_scored; ++i) {
            out.away_pips_logical[i] = ClassicPkPipKind::scored;
        }
        out.sudden_death =
            (session.original_penalty->stage == ClassicOriginalPenaltyStage::sudden_death_presentation) ||
            (out.home_scored >= 5u && out.away_scored >= 5u);
        const std::uint8_t max_g = std::max(out.home_scored, out.away_scored);
        out.round_number = out.sudden_death
            ? static_cast<std::uint8_t>(std::max<unsigned>(6u, unsigned(max_g) + 1u))
            : static_cast<std::uint8_t>(std::clamp<unsigned>(unsigned(max_g) + 1u, 1u, 5u));
    } else {
        // Preview Round 4/5 dramatic 2 : 2 standoff
        out.home_pips_logical = {
            ClassicPkPipKind::scored, ClassicPkPipKind::missed,
            ClassicPkPipKind::scored, ClassicPkPipKind::pending, ClassicPkPipKind::pending};
        out.away_pips_logical = {
            ClassicPkPipKind::scored, ClassicPkPipKind::missed,
            ClassicPkPipKind::scored, ClassicPkPipKind::pending, ClassicPkPipKind::pending};
        out.home_scored = 2u;
        out.away_scored = 2u;
        out.round_number = 4u;
        out.sudden_death = false;
    }

    auto app_u = [](std::wstring& dst, unsigned v, bool wrap_rtl) {
        wchar_t wbuf[16];
        std::swprintf(wbuf, 16, L"%u", v);
        if (wrap_rtl) dst.push_back(L'\u202A');
        dst += wbuf;
        if (wrap_rtl) dst.push_back(L'\u202C');
    };
    const std::uint8_t k_shirt = (kicker_slot == 0u || kicker_slot == 11u) ? 1u
        : (kicker_slot < 11u ? kicker_slot : static_cast<std::uint8_t>(kicker_slot - 10u));
    const std::uint8_t g_shirt = (keeper_slot == 0u || keeper_slot == 11u) ? 1u
        : (keeper_slot < 11u ? keeper_slot : static_cast<std::uint8_t>(keeper_slot - 10u));
    const unsigned k_num = k_shirt;
    const unsigned g_num = g_shirt;

    const auto& kicker = field.roster[kicker_slot < 22u ? kicker_slot : 10u];
    const auto& keeper = field.roster[keeper_slot < 22u ? keeper_slot : 11u];
    const ShotContent* shot_ptr = (content && content->data) ? &(*content->data) : nullptr;
    const auto kicker_metrics = classic_resolve_player_compare_metrics(
        kicker_slot, kicker.type, 0u, 0u, kicker.level, kicker.stamina, false, shot_ptr);
    const auto keeper_metrics = classic_resolve_player_compare_metrics(
        keeper_slot, keeper.type, 0u, 0u, keeper.level, keeper.stamina, true, shot_ptr);

    const unsigned kick_val = std::max<unsigned>(1u, kicker_metrics[0]);
    const unsigned keep_val = std::max<unsigned>(1u, keeper_metrics[3]);
    out.accuracy_pct = static_cast<std::uint8_t>(std::clamp<unsigned>(
        56u + (kick_val * 28u) / std::max<unsigned>(1u, kick_val + keep_val), 52u, 94u));
    out.keeper_read_pct = static_cast<std::uint8_t>(std::clamp<unsigned>(
        34u + (keep_val * 32u) / std::max<unsigned>(1u, kick_val + keep_val), 28u, 78u));

    out.kicker_name = (kicker.type != 0u)
        ? classic_player_type_name(kicker.type, lang, name_overrides)
        : classic_player_slot_text(kicker_slot, lang);
    out.keeper_name = (keeper.type != 0u)
        ? classic_player_type_name(keeper.type, lang, name_overrides)
        : classic_player_slot_text(keeper_slot, lang);

    const std::wstring_view h_tag = extras_pick(lang, L"HOME", L"\u0641\u0631\u064A\u0642\u0643", L"\u81EA");
    const std::wstring_view a_tag = extras_pick(lang, L"AWAY", L"\u0627\u0644\u062E\u0635\u0645", L"\u6575");
    out.left_team_tag.assign(rtl ? a_tag : h_tag);
    out.right_team_tag.assign(rtl ? h_tag : a_tag);

    for (std::size_t i = 0u; i < 5u; ++i) {
        const auto lp = rtl ? out.away_pips_logical[4u - i] : out.home_pips_logical[i];
        const auto rp = rtl ? out.home_pips_logical[4u - i] : out.away_pips_logical[i];
        out.display_left_pips[i] = lp;
        out.display_right_pips[i] = rp;
        out.display_left_marks[i] = (lp == ClassicPkPipKind::scored) ? L'O' : ((lp == ClassicPkPipKind::missed) ? L'X' : L'-');
        out.display_right_marks[i] = (rp == ClassicPkPipKind::scored) ? L'O' : ((rp == ClassicPkPipKind::missed) ? L'X' : L'-');
    }

    switch (lang) {
    case ClassicLanguage::arabic:
        out.title.assign(L"\u0631\u0643\u0644\u0627\u062A \u0627\u0644\u062A\u0631\u062C\u064A\u062D  \u00B7  \u0627\u0644\u0645\u0633\u062F\u062F \u0645\u0642\u0627\u0628\u0644 \u0627\u0644\u062D\u0627\u0631\u0633");
        if (out.sudden_death) {
            out.round_badge.assign(L"\u0627\u0644\u062D\u0633\u0645 \u0627\u0644\u0645\u0628\u0627\u0634\u0631  \u00B7  \u0627\u0644\u062C\u0648\u0644\u0629 ");
            app_u(out.round_badge, out.round_number, true);
        } else {
            out.round_badge.assign(L"\u0627\u0644\u062C\u0648\u0644\u0629 \u202A");
            app_u(out.round_badge, out.round_number, false);
            out.round_badge += L"/5\u202C";
        }
        out.score_line.assign(L"\u062A\u0631\u062C\u064A\u062D \u202A");
        app_u(out.score_line, out.away_scored, false);
        out.score_line += L" : ";
        app_u(out.score_line, out.home_scored, false);
        out.score_line.push_back(L'\u202C');
        out.kicker_badge.assign(L"\u0627\u0644\u0645\u0633\u062F\u062F \u00B7 ");
        app_u(out.kicker_badge, k_num, true);
        out.keeper_badge.assign(L"\u0627\u0644\u062D\u0627\u0631\u0633 \u00B7 ");
        app_u(out.keeper_badge, g_num, true);
        out.kicker_stats_line.assign(L"\u0645.");
        app_u(out.kicker_stats_line, kicker.level, true);
        out.kicker_stats_line += L"  \u00B7  \u0627\u0644\u062A\u0633\u062F\u064A\u062F ";
        app_u(out.kicker_stats_line, kick_val, true);
        out.keeper_stats_line.assign(L"\u0645.");
        app_u(out.keeper_stats_line, keeper.level, true);
        out.keeper_stats_line += L"  \u00B7  \u0627\u0644\u062A\u0635\u062F\u064A ";
        app_u(out.keeper_stats_line, keep_val, true);
        out.direction_heading.assign(home_kicking
            ? L"\u0627\u062E\u062A\u0631 \u0632\u0627\u0648\u064A\u0629 \u0627\u0644\u062A\u0633\u062F\u064A\u062F"
            : L"\u0627\u062E\u062A\u0631 \u062C\u0647\u0629 \u0627\u0644\u062A\u0635\u062F\u064A");
        out.direction_labels[0].assign(L"\u064A\u0633\u0627\u0631");
        out.direction_labels[1].assign(L"\u0648\u0633\u0637");
        out.direction_labels[2].assign(L"\u064A\u0645\u064A\u0646");
        out.pressure_banner.assign(L"\u062F\u0642\u0629 \u0627\u0644\u062A\u0633\u062F\u064A\u062F \u202A");
        app_u(out.pressure_banner, out.accuracy_pct, false);
        out.pressure_banner += L"%\u202C  \u00B7  \u062A\u0648\u0642\u0639 \u0627\u0644\u062D\u0627\u0631\u0633 \u202A";
        app_u(out.pressure_banner, out.keeper_read_pct, false);
        out.pressure_banner += L"%\u202C  \u00B7  ";
        out.pressure_banner += (out.sudden_death ? L"\u0631\u0643\u0644\u0629 \u062D\u0627\u0633\u0645\u0629!" : L"\u0636\u063A\u0637 \u0639\u0627\u0644\u064D");
        out.turn_banner.assign(home_kicking ? L"\u062F\u0648\u0631\u0643: \u0627\u0644\u0645\u0633\u062F\u062F " : L"\u062F\u0648\u0631\u0643: \u0627\u0644\u062D\u0627\u0631\u0633 ");
        out.turn_banner += home_kicking ? out.kicker_name : out.keeper_name;
        out.turn_banner += L" \u00B7 ";
        app_u(out.turn_banner, home_kicking ? k_num : g_num, true);
        if (out.sudden_death) {
            out.sudden_death_badge.assign(L"\u0627\u0644\u0645\u0648\u062A \u0627\u0644\u0645\u0641\u0627\u062C\u0626 \u00B7 ");
            app_u(out.sudden_death_badge, out.round_number, true);
        } else {
            out.sudden_death_badge.assign(L"\u0633\u0644\u0633\u0644\u0629 \u202A5\u202C \u0631\u0643\u0644\u0627\u062A");
        }
        out.controls_hint.assign(L"\u064A\u0633\u0627\u0631/\u064A\u0645\u064A\u0646 \u0644\u0644\u062A\u0635\u0648\u064A\u0628  \u00B7  \u202AZ/Enter\u202C \u0644\u0644\u062A\u0646\u0641\u064A\u0630");
        break;
    case ClassicLanguage::japanese:
        out.title.assign(L"PK\u6226  \u00B7  \u30AD\u30C3\u30AB\u30FC vs \u30AD\u30FC\u30D1\u30FC");
        if (out.sudden_death) {
            out.round_badge.assign(L"\u30B5\u30C9\u30F3\u30C7\u30B9  \u00B7  \u7B2C");
            app_u(out.round_badge, out.round_number, false);
            out.round_badge += L"\u56DE";
        } else {
            out.round_badge.assign(L"\u7B2C");
            app_u(out.round_badge, out.round_number, false);
            out.round_badge += L"/5\u56DE";
        }
        out.score_line.assign(L"PK\u6226 ");
        app_u(out.score_line, out.home_scored, false);
        out.score_line += L" : ";
        app_u(out.score_line, out.away_scored, false);
        out.kicker_badge.assign(L"#");
        app_u(out.kicker_badge, k_num, false);
        out.kicker_badge += L" \u30AD\u30C3\u30AB\u30FC";
        out.keeper_badge.assign(L"\u30AD\u30FC\u30D1\u30FC #");
        app_u(out.keeper_badge, g_num, false);
        out.kicker_stats_line.assign(L"\u30EC\u30D9\u30EB");
        app_u(out.kicker_stats_line, kicker.level, false);
        out.kicker_stats_line += L"  \u00B7  \u30AD\u30C3\u30AF ";
        app_u(out.kicker_stats_line, kick_val, false);
        out.keeper_stats_line.assign(L"\u30EC\u30D9\u30EB");
        app_u(out.keeper_stats_line, keeper.level, false);
        out.keeper_stats_line += L"  \u00B7  \u5B88\u5099 ";
        app_u(out.keeper_stats_line, keep_val, false);
        out.direction_heading.assign(home_kicking
            ? L"\u30B7\u30E5\u30FC\u30C8\u65B9\u5411\u3092\u9078\u629E"
            : L"\u30BB\u30FC\u30D6\u65B9\u5411\u3092\u9078\u629E");
        out.direction_labels[0].assign(L"\u5DE6");
        out.direction_labels[1].assign(L"\u4E2D\u592E");
        out.direction_labels[2].assign(L"\u53F3");
        out.pressure_banner.assign(L"\u30AD\u30C3\u30AF\u7CBE\u5EA6 ");
        app_u(out.pressure_banner, out.accuracy_pct, false);
        out.pressure_banner += L"%  \u00B7  GK\u8AAD\u307F ";
        app_u(out.pressure_banner, out.keeper_read_pct, false);
        out.pressure_banner += L"%  \u00B7  ";
        out.pressure_banner += (out.sudden_death ? L"\u6C7A\u7740\u306E\u4E00\u8E74\uFF01" : L"\u7DCA\u5F35\u306E\u77AC\u9593");
        out.turn_banner.assign(home_kicking ? L"\u3042\u306A\u305F\u306E\u756A: \u30AD\u30C3\u30AB\u30FC #" : L"\u3042\u306A\u305F\u306E\u756A: \u30AD\u30FC\u30D1\u30FC #");
        app_u(out.turn_banner, home_kicking ? k_num : g_num, false);
        out.turn_banner.push_back(L' ');
        out.turn_banner += home_kicking ? out.kicker_name : out.keeper_name;
        if (out.sudden_death) {
            out.sudden_death_badge.assign(L"\u30B5\u30C9\u30F3\u30C7\u30B9 \u00B7 R");
            app_u(out.sudden_death_badge, out.round_number, false);
        } else {
            out.sudden_death_badge.assign(L"5\u672C\u5236PK");
        }
        out.controls_hint.assign(L"\u5DE6\u53F3 \u65B9\u5411\u9078\u629E  \u00B7  Z/Enter \u6C7A\u5B9A  \u00B7  5\u672C\u5236 / \u30B5\u30C9\u30F3\u30C7\u30B9");
        break;
    case ClassicLanguage::english:
    default:
        out.title.assign(L"PENALTY SHOOTOUT  \u00B7  KICKER VS KEEPER");
        if (out.sudden_death) {
            out.round_badge.assign(L"SUDDEN DEATH  \u00B7  R");
            app_u(out.round_badge, out.round_number, false);
        } else {
            out.round_badge.assign(L"ROUND ");
            app_u(out.round_badge, out.round_number, false);
            out.round_badge += L"/5";
        }
        out.score_line.assign(L"PK ");
        app_u(out.score_line, out.home_scored, false);
        out.score_line += L" : ";
        app_u(out.score_line, out.away_scored, false);
        out.kicker_badge.assign(L"#");
        app_u(out.kicker_badge, k_num, false);
        out.kicker_badge += L" KICKER";
        out.keeper_badge.assign(L"RIVAL KEEPER #");
        app_u(out.keeper_badge, g_num, false);
        out.kicker_stats_line.assign(L"Lv");
        app_u(out.kicker_stats_line, kicker.level, false);
        out.kicker_stats_line += L"  \u00B7  Kick ";
        app_u(out.kicker_stats_line, kick_val, false);
        out.keeper_stats_line.assign(L"Lv");
        app_u(out.keeper_stats_line, keeper.level, false);
        out.keeper_stats_line += L"  \u00B7  Save ";
        app_u(out.keeper_stats_line, keep_val, false);
        out.direction_heading.assign(home_kicking ? L"AIM SHOT DIRECTION" : L"KEEPER DIVE DIRECTION");
        out.direction_labels[0].assign(L"LEFT");
        out.direction_labels[1].assign(L"CENTER");
        out.direction_labels[2].assign(L"RIGHT");
        out.pressure_banner.assign(L"Kick Accuracy ");
        app_u(out.pressure_banner, out.accuracy_pct, false);
        out.pressure_banner += L"%  \u00B7  Keeper Read ";
        app_u(out.pressure_banner, out.keeper_read_pct, false);
        out.pressure_banner += L"%  \u00B7  ";
        out.pressure_banner += (out.sudden_death ? L"DECISIVE KICK!" : L"HIGH PRESSURE");
        out.turn_banner.assign(home_kicking ? L"YOUR TURN: KICKER #" : L"YOUR TURN: KEEPER #");
        app_u(out.turn_banner, home_kicking ? k_num : g_num, false);
        out.turn_banner.push_back(L' ');
        out.turn_banner += home_kicking ? out.kicker_name : out.keeper_name;
        if (out.sudden_death) {
            out.sudden_death_badge.assign(L"SUDDEN DEATH \u00B7 R");
            app_u(out.sudden_death_badge, out.round_number, false);
        } else {
            out.sudden_death_badge.assign(L"5-KICK SERIES");
        }
        out.controls_hint.assign(L"Left/Right Aim  \u00B7  Z/Enter Shoot or Dive  \u00B7  First to 5 / Sudden Death");
        break;
    }

    auto fill_port = [&](ClassicStoryPortraitSlotView& p, std::uint8_t slot, std::uint8_t type, bool is_kicker) {
        const std::uint8_t aid = (type != 0u) ? type : ((slot == 0u || slot == 11u) ? std::uint8_t{1u}
            : (slot < 11u ? slot : static_cast<std::uint8_t>(slot - 10u)));
        p.visible = true;
        p.active = is_kicker;
        p.actor_id = aid;
        p.portrait_id = "actor_";
        p.portrait_id += std::to_string(static_cast<unsigned>(aid));
        p.expression = is_kicker ? "determined" : "focused";
        p.team_id = (slot < 11u) ? std::uint8_t{0u} : away_team_id;
        p.away_kit = (slot >= 11u);
        p.mirror_horizontal = is_kicker ? rtl : !rtl;
    };
    fill_port(out.kicker_portrait, kicker_slot, kicker.type, true);
    fill_port(out.keeper_portrait, keeper_slot, keeper.type, false);
    out.display_left_is_kicker = !rtl;
    if (rtl) {
        out.display_left_badge = out.keeper_badge;
        out.display_right_badge = out.kicker_badge;
        out.display_left_name = out.keeper_name;
        out.display_right_name = out.kicker_name;
        out.display_left_stats = out.keeper_stats_line;
        out.display_right_stats = out.kicker_stats_line;
        out.display_left_portrait = out.keeper_portrait;
        out.display_right_portrait = out.kicker_portrait;
    } else {
        out.display_left_badge = out.kicker_badge;
        out.display_right_badge = out.keeper_badge;
        out.display_left_name = out.kicker_name;
        out.display_right_name = out.keeper_name;
        out.display_left_stats = out.kicker_stats_line;
        out.display_right_stats = out.keeper_stats_line;
        out.display_left_portrait = out.kicker_portrait;
        out.display_right_portrait = out.keeper_portrait;
    }
    return out;
}

inline ClassicStoryCutsceneView ClassicHostOfflineExtras::build_story_cutscene_view(
    const MatchRuntimeState& state,
    const ClassicHostStoryController& story,
    const ClassicMatchFlowState& flow,
    ClassicLanguage lang,
    const ClassicNameBankOverride* name_overrides) const {
    ClassicStoryCutsceneView out{};
    if (!preview_story_cutscene_ && !story.active()) {
        return out;
    }

    const bool rtl = is_classic_rtl(lang);
    out.active = true;
    out.right_to_left = rtl;

    const auto& session = state.session;
    const auto& field = session.current.field;
    const std::uint8_t stg0 = session.experience
        ? std::min<std::uint8_t>(session.experience->opponent_stage, 33u)
        : (flow.original.stage < 34u ? flow.original.stage : std::uint8_t{0u});
    out.stage_zero_based = stg0;
    const std::uint8_t rival_team_id =
        (session.lifecycle && session.lifecycle->opponent2b && *session.lifecycle->opponent2b > 0u)
            ? *session.lifecycle->opponent2b
            : static_cast<std::uint8_t>(stg0 + 3u);
    const std::uint8_t away_kit_team =
        static_cast<std::uint8_t>(rival_team_id % classic_team_kit_count);

    const auto rtl_wrap = [&](const std::wstring& s) -> std::wstring {
        return rtl ? (L"\u202A" + s + L"\u202C") : s;
    };
    const auto pick_tri = [&](const ClassicTrilingualText& txt) -> std::string {
        switch (lang) {
        case ClassicLanguage::arabic:
            return !txt.ar.empty() ? txt.ar : txt.en;
        case ClassicLanguage::japanese:
            return !txt.ja.empty() ? txt.ja : txt.en;
        case ClassicLanguage::english:
        default:
            return txt.en;
        }
    };

    const auto& script = story.script();
    const ClassicStoryScene* chosen_scene = nullptr;
    if (flow.stage == ClassicMatchFlowStage::interval) {
        for (const auto& sc : script.scenes) {
            if (sc.scene_id == "halftime_talk" || sc.scene_id == "starter_halftime") {
                chosen_scene = &sc;
                break;
            }
        }
    }
    if (chosen_scene == nullptr && !script.entry_scene_id.empty()) {
        for (const auto& sc : script.scenes) {
            if (sc.scene_id == script.entry_scene_id) {
                chosen_scene = &sc;
                break;
            }
        }
    }
    if (chosen_scene == nullptr && !script.scenes.empty()) {
        chosen_scene = &script.scenes.front();
    }

    const ClassicDialogueLine* chosen_line = nullptr;
    if (chosen_scene != nullptr && !chosen_scene->lines.empty()) {
        const std::size_t page_idx = std::min(story_cutscene_page_, chosen_scene->lines.size() - 1u);
        chosen_line = &chosen_scene->lines[page_idx];
        out.scene_id = chosen_scene->scene_id;
        out.background_key = chosen_scene->background_key;
        out.page_index = page_idx;
        out.page_count = std::max<std::size_t>(chosen_scene->lines.size(), 1u);
    } else {
        out.scene_id = "kickoff_intro";
        out.background_key = "pitch_kickoff";
        out.page_index = 0u;
        out.page_count = 3u;
    }

    const bool is_halftime_scene =
        (out.scene_id == "halftime_talk" || out.scene_id == "starter_halftime" ||
         out.background_key == "locker_room" || flow.stage == ClassicMatchFlowStage::interval);
    const bool speaker_right_slot = chosen_line && (chosen_line->active_slot == ClassicPortraitSlot::right);

    std::uint8_t player_actor = 1u;
    if (chosen_line && !chosen_line->left_portrait.portrait_id.empty()) {
        const auto resolved = resolve_classic_story_portrait_actor_id(chosen_line->left_portrait.portrait_id);
        if (resolved > 0u) {
            player_actor = resolved;
        }
    } else if (field.roster[10].type != 0u) {
        player_actor = field.roster[10].type;
    }

    std::uint8_t rival_actor = 10u;
    if (chosen_line && !chosen_line->right_portrait.portrait_id.empty()) {
        const auto resolved = resolve_classic_story_portrait_actor_id(chosen_line->right_portrait.portrait_id);
        if (resolved > 0u) {
            rival_actor = resolved;
        }
    } else if (field.roster[20].type != 0u) {
        rival_actor = field.roster[20].type;
    }

    if (chosen_line) {
        out.speaker_name = classic_story_utf8_to_wide(pick_tri(chosen_line->speaker));
        out.dialogue_body = classic_story_utf8_to_wide(pick_tri(chosen_line->body));
        if (name_overrides != nullptr && chosen_scene != nullptr &&
            chosen_scene->provenance != ClassicStoryProvenance::custom_script) {
            const std::uint8_t active_aid = speaker_right_slot ? rival_actor : player_actor;
            if (const auto ov = name_overrides->find(active_aid); ov != name_overrides->end() && !ov->second.empty()) {
                out.speaker_name = ov->second;
            }
        }
    }
    if (out.speaker_name.empty()) {
        out.speaker_name = classic_player_type_name(player_actor, lang, name_overrides);
    }
    if (out.dialogue_body.empty()) {
        out.dialogue_body = std::wstring(extras_pick(
            lang,
            L"Here we go! Stay sharp on the opening pass and push forward toward the goal!",
            L"\u0647\u064A\u0627 \u0628\u0646\u0627! \u062A\u0645\u0631\u064A\u0631\u0629 \u0627\u0644\u0628\u062F\u0627\u064A\u0629 \u0645\u0647\u0645\u0629\u060C \u0644\u0646\u062A\u0642\u062F\u0645 \u0646\u062D\u0648 \u0627\u0644\u0645\u0631\u0645\u0649!",
            L"\u3055\u3042\u884C\u304F\u305E\uFF01\u6700\u521D\u306E\u30D1\u30B9\u304B\u3089\u4E00\u6C17\u306B\u653B\u3081\u4E0A\u304C\u308D\u3046\uFF01"));
    }

    const unsigned ch_num = unsigned(stg0) + 1u;
    const std::wstring ch_pad = (ch_num < 10u ? L"0" : L"") + std::to_wstring(ch_num);
    const std::wstring team_num = std::to_wstring(unsigned(rival_team_id));
    const std::wstring page_raw = std::to_wstring(out.page_index + 1u) + L"/" + std::to_wstring(out.page_count);
    out.page_indicator = rtl_wrap(page_raw);

    switch (lang) {
    case ClassicLanguage::arabic: {
        const std::wstring beat = is_halftime_scene ? L"\u0627\u0633\u062A\u0631\u0627\u062D\u0629 \u0627\u0644\u0634\u0648\u0637" : L"\u0636\u0631\u0628\u0629 \u0627\u0644\u0628\u062F\u0627\u064A\u0629";
        out.title = L"\u0645\u0634\u0647\u062F \u0627\u0644\u0642\u0635\u0629 \u0627\u0644\u0643\u0644\u0627\u0633\u064A\u0643\u064A";
        out.stage_chapter_pill = L"\u0627\u0644\u0641\u0635\u0644 " + rtl_wrap(ch_pad) + L"  \u00B7  " + beat;
        out.home_crest_badge = L"\u0646\u0627\u0646\u0643\u0627\u062A\u0633\u0648";
        out.rival_crest_badge = L"\u0627\u0644\u062E\u0635\u0645 " + rtl_wrap(team_num);
        out.scene_caption = is_halftime_scene
            ? L"\u063A\u0631\u0641\u0629 \u0627\u0644\u0645\u0644\u0627\u0628\u0633  \u00B7  \u062A\u0648\u062C\u064A\u0647 \u0627\u0644\u0641\u0631\u064A\u0642"
            : L"\u0623\u0636\u0648\u0627\u0621 \u0627\u0644\u0645\u0644\u0639\u0628  \u00B7  \u062D\u0648\u0627\u0631 \u0642\u0628\u0644 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629";
        out.club_tag = speaker_right_slot
            ? L"\u0627\u0644\u0641\u0631\u064A\u0642 \u0627\u0644\u0645\u0646\u0627\u0641\u0633  \u00B7  \u0645\u0634\u0647\u062F \u0627\u0644\u0642\u0635\u0629"
            : L"\u0646\u0627\u062F\u064A \u0646\u0627\u0646\u0643\u0627\u062A\u0633\u0648  \u00B7  \u0627\u0644\u0642\u0627\u0626\u062F " + rtl_wrap(L"10");
        out.continue_prompt = rtl_wrap(L"Z/Enter") + L" \u0627\u0644\u062A\u0627\u0644\u064A  \u00B7  " + rtl_wrap(L"X") + L" \u062A\u062E\u0637\u064A";
        out.controls_hint = L"\u0627\u0644\u0635\u0641\u062D\u0629 " + out.page_indicator;
        break;
    }
    case ClassicLanguage::japanese: {
        const std::wstring beat = is_halftime_scene ? L"\u30CF\u30FC\u30D5\u30BF\u30A4\u30E0" : L"\u30AD\u30C3\u30AF\u30AA\u30D5";
        out.title = L"\u30AF\u30E9\u30B7\u30C3\u30AF\u30B9\u30C8\u30FC\u30EA\u30FC\u6F14\u51FA";
        out.stage_chapter_pill = L"\u7B2C" + std::to_wstring(ch_num) + L"\u7AE0  \u00B7  " + beat;
        out.home_crest_badge = L"\u5357\u845B";
        out.rival_crest_badge = L"\u5BFE\u6226 #" + team_num;
        out.scene_caption = is_halftime_scene
            ? L"\u30ED\u30C3\u30AB\u30FC\u30EB\u30FC\u30E0  \u00B7  \u4F5C\u6226\u4F1A\u8B70"
            : L"\u30B9\u30BF\u30B8\u30A2\u30E0  \u00B7  \u8A66\u5408\u524D\u30C9\u30E9\u30DE";
        out.club_tag = speaker_right_slot
            ? L"\u30E9\u30A4\u30D0\u30EB\u6821  \u00B7  \u30B9\u30C8\u30FC\u30EA\u30FC"
            : L"\u5357\u845BSC  \u00B7  #10 \u4E3B\u5C06";
        out.continue_prompt = L"Z/Enter: \u6B21\u3078  \u00B7  X: \u30B9\u30AD\u30C3\u30D7";
        out.controls_hint = L"\u30DA\u30FC\u30B8 " + out.page_indicator;
        break;
    }
    case ClassicLanguage::english:
    default: {
        const std::wstring beat = is_halftime_scene ? L"HALFTIME" : L"KICKOFF";
        out.title = L"CLASSIC STORY CUTSCENE";
        out.stage_chapter_pill = L"CHAPTER " + ch_pad + L"  \u00B7  " + beat;
        out.home_crest_badge = L"NANKATSU";
        out.rival_crest_badge = L"RIVAL #" + team_num;
        out.scene_caption = is_halftime_scene
            ? L"LOCKER ROOM  \u00B7  TACTICAL BRIEFING"
            : L"PRE-MATCH TUNNEL  \u00B7  OPENING BEAT";
        out.club_tag = speaker_right_slot
            ? L"RIVAL CLUB  \u00B7  STORY CUTSCENE"
            : L"NANKATSU SC  \u00B7  #10 CAPTAIN";
        out.continue_prompt = L"Z/Enter: Next  \u00B7  X: Skip";
        out.controls_hint = L"Page " + out.page_indicator;
        break;
    }
    }

    const auto stage_sum = classic_stage_story_summary(stg0);
    if (!is_halftime_scene && stg0 > 0u &&
        (chosen_scene == nullptr || chosen_scene->provenance != ClassicStoryProvenance::custom_script)) {
        out.scene_caption = classic_story_utf8_to_wide(pick_tri(stage_sum.interlude_title));
    }

    ClassicStoryPortraitSlotView p_port{};
    p_port.visible = true;
    p_port.active = !speaker_right_slot;
    p_port.actor_id = player_actor;
    p_port.portrait_id = (chosen_line && !chosen_line->left_portrait.portrait_id.empty())
        ? chosen_line->left_portrait.portrait_id
        : ("actor_" + std::to_string(static_cast<unsigned>(player_actor)));
    p_port.expression = (chosen_line && !chosen_line->left_portrait.expression.empty())
        ? std::string(canonicalize_story_expression(chosen_line->left_portrait.expression))
        : std::string(stage_sum.speaker_expression);
    p_port.team_id = 0u;
    p_port.away_kit = false;
    p_port.mirror_horizontal = rtl;

    ClassicStoryPortraitSlotView r_port{};
    r_port.visible = true;
    r_port.active = speaker_right_slot;
    r_port.actor_id = rival_actor;
    r_port.portrait_id = (chosen_line && !chosen_line->right_portrait.portrait_id.empty())
        ? chosen_line->right_portrait.portrait_id
        : ("actor_" + std::to_string(static_cast<unsigned>(rival_actor)));
    r_port.expression = (chosen_line && !chosen_line->right_portrait.expression.empty())
        ? std::string(canonicalize_story_expression(chosen_line->right_portrait.expression))
        : std::string(stage_sum.rival_expression);
    r_port.team_id = away_kit_team;
    r_port.away_kit = (rival_actor != 2u); // Misaki (type 2) stays in home kit; away rivals use away kit
    r_port.mirror_horizontal = !rtl;

    out.player_portrait = p_port;
    out.rival_portrait = r_port;

    if (rtl) {
        out.display_left_crest = out.rival_crest_badge;
        out.display_right_crest = out.home_crest_badge;
        out.display_left_portrait = out.rival_portrait;
        out.display_right_portrait = out.player_portrait;
        out.speaker_on_display_left = speaker_right_slot;
    } else {
        out.display_left_crest = out.home_crest_badge;
        out.display_right_crest = out.rival_crest_badge;
        out.display_left_portrait = out.player_portrait;
        out.display_right_portrait = out.rival_portrait;
        out.speaker_on_display_left = !speaker_right_slot;
    }
    return out;
}

inline ClassicHotkeyFooterView ClassicHostOfflineExtras::build_hotkey_footer_bar(ClassicLanguage lang, bool muted) const {
    ClassicHotkeyFooterView out{};
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    out.audio_muted = muted;
    const std::wstring tactics_k = ClassicKeybindHelpOverlay::format_physical_key_name(custom_keybinds_.tactics_vk, lang);
    const std::wstring_view mute_lbl = muted
        ? extras_pick(lang, L"Unmute (Muted)", L"\u0625\u0644\u063A\u0627\u0621 \u0627\u0644\u0643\u062A\u0645 (\u0645\u0643\u062A\u0648\u0645)", L"\u6D88\u97F3\u89E3\u9664 (\u6D88\u97F3\u4E2D)")
        : extras_pick(lang, L"Mute", L"\u0643\u062A\u0645", L"\u6D88\u97F3");
    const std::array<std::pair<std::wstring, std::wstring_view>, 6> items{{
        {L"F1", extras_pick(lang, L"Controls", L"\u0627\u0644\u062A\u062D\u0643\u0645", L"\u64CD\u4F5C")},
        {L"F2", extras_pick(lang, L"Lang", L"\u0627\u0644\u0644\u063A\u0629", L"\u8A00\u8A9E")},
        {L"F6", extras_pick(lang, L"Shader", L"\u0627\u0644\u0645\u0638\u0647\u0631", L"\u63CF\u753B")},
        {tactics_k, extras_pick(lang, L"Tactics", L"\u0627\u0644\u062E\u0637\u0637", L"\u4F5C\u6226")},
        {L"M", mute_lbl},
        {L"F11", extras_pick(lang, L"Replay", L"\u0627\u0644\u0625\u0639\u0627\u062F\u0629", L"\u30EA\u30D7\u30EC\u30A4")},
    }};
    for (std::size_t col = 0u; col < 6u; ++col) {
        const std::size_t src = rtl ? (5u - col) : col;
        auto& pill = out.pills[col];
        pill.key_text = items[src].first;
        pill.action_text = std::wstring(items[src].second);
        pill.highlight_muted = muted && (src == 4u);
        pill.full_text = rtl
            ? (pill.action_text + L" \u202A" + pill.key_text + L"\u202C")
            : (pill.key_text + L" " + pill.action_text);
        if (!out.joined_line.empty()) {
            out.joined_line += L"  \u00B7  ";
        }
        out.joined_line += pill.full_text;
    }
    return out;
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
            names += out.level_ups[i].first + L" " +
                     std::wstring(ClassicHostOfflineExtras::extras_pick(lang, L"Lv", L"\u0645.", L"Lv")) +
                     classic_campaign_rtl_num(out.level_ups[i].second, rtl);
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

inline ClassicStatsDrawerOverlay::Snapshot ClassicStatsDrawerOverlay::build_snapshot(
    const MatchRuntimeState& state,
    const ClassicMatchStats& stats,
    const ClassicMatchFlowState& flow,
    ClassicLanguage lang) const {
    Snapshot out{};
    const bool rtl = is_classic_rtl(lang);
    const auto rtl_wrap = [rtl](std::wstring txt) -> std::wstring {
        return rtl ? (L"\u202A" + txt + L"\u202C") : txt;
    };
    const auto ratio_pct = [](unsigned h, unsigned a) -> std::uint8_t {
        if (h == 0u && a == 0u) {
            return 50u;
        }
        return static_cast<std::uint8_t>((h * 100u) / (h + a));
    };

    out.title = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"MATCH STATS & CAMPAIGN (F12)",
        L"\u0625\u062D\u0635\u0627\u0626\u064A\u0627\u062A \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629 \u0648\u0627\u0644\u062D\u0645\u0644\u0629 (\u202AF12\u202C)",
        L"\u8A66\u5408\u7D71\u8A08\u30FB\u30AD\u30E3\u30F3\u30DA\u30FC\u30F3 (F12)"));

    const auto camp = build_classic_post_match_campaign_summary(state, flow, lang);
    out.campaign_line = camp.stage_line + L"  \u00B7  " + camp.rival_line;
    out.xp_line = camp.xp_line + L"  \u00B7  " +
        std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Clock ", L"\u0627\u0644\u0648\u0642\u062A ", L"\u6642\u9593 ")) +
        rtl_wrap(std::to_wstring(state.session.current.clock.remaining));

    out.home_header = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang, L"HOME", L"\u0627\u0644\u0645\u0646\u062A\u062E\u0628", L"\u5473\u65B9"));
    out.away_header = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang, L"AWAY", L"\u0627\u0644\u062E\u0635\u0645", L"\u76F8\u624B"));
    out.stamina_label = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang, L"Team Avg Stamina", L"\u0645\u062A\u0648\u0633\u0637 \u0627\u0644\u0644\u064A\u0627\u0642\u0629", L"\u5E73\u5747\u30AC\u30C3\u30C4"));

    const auto& roster = state.session.current.field.roster;
    std::uint32_t sum_h = 0u, sum_a = 0u;
    for (std::size_t i = 0u; i < 11u; ++i) {
        sum_h += roster[i].stamina;
        sum_a += roster[11u + i].stamina;
    }
    out.home_avg_stamina = static_cast<std::uint16_t>(sum_h / 11u);
    out.away_avg_stamina = static_cast<std::uint16_t>(sum_a / 11u);
    const unsigned stam_ref = std::max<unsigned>({600u, out.home_avg_stamina, out.away_avg_stamina});
    out.home_stamina_pct = static_cast<std::uint8_t>(std::min<unsigned>(100u, (out.home_avg_stamina * 100u) / stam_ref));
    out.away_stamina_pct = static_cast<std::uint8_t>(std::min<unsigned>(100u, (out.away_avg_stamina * 100u) / stam_ref));

    const auto& hs = stats.teams[0];
    const auto& as = stats.teams[1];
    const unsigned h_goals = std::max<unsigned>(hs.goals, state.session.score ? state.session.score->left_goals : 0u);
    const unsigned a_goals = std::max<unsigned>(as.goals, state.session.score ? state.session.score->right_goals : 0u);
    const unsigned h_pos = classic_possession_percent(stats, 0u);
    const unsigned a_pos = classic_possession_percent(stats, 11u);

    out.rows.push_back({
        std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Goals", L"\u0627\u0644\u0623\u0647\u062F\u0627\u0641", L"\u5F97\u70B9")),
        rtl_wrap(std::to_wstring(h_goals)),
        rtl_wrap(std::to_wstring(a_goals)),
        ratio_pct(h_goals, a_goals),
    });
    out.rows.push_back({
        std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Shots / On Target", L"\u0627\u0644\u062A\u0633\u062F\u064A\u062F\u0627\u062A / \u0639\u0644\u0649 \u0627\u0644\u0645\u0631\u0645\u0649", L"\u30B7\u30E5\u30FC\u30C8 / \u67A0\u5185")),
        rtl_wrap(std::to_wstring(hs.shots) + L"/" + std::to_wstring(hs.shots_on_target)),
        rtl_wrap(std::to_wstring(as.shots) + L"/" + std::to_wstring(as.shots_on_target)),
        ratio_pct(hs.shots, as.shots),
    });
    out.rows.push_back({
        std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Passes (Ok/Att)", L"\u0627\u0644\u062A\u0645\u0631\u064A\u0631\u0627\u062A (\u0646\u0627\u062C\u062D/\u0643\u0644\u064A)", L"\u30D1\u30B9 (\u6210\u529F/\u5168)")),
        rtl_wrap(std::to_wstring(hs.passes_completed) + L"/" + std::to_wstring(hs.passes_attempted)),
        rtl_wrap(std::to_wstring(as.passes_completed) + L"/" + std::to_wstring(as.passes_attempted)),
        ratio_pct(hs.passes_completed, as.passes_completed),
    });
    out.rows.push_back({
        std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Tackles / Interceptions", L"\u0627\u0644\u0627\u0641\u062A\u0643\u0627\u0643 / \u0627\u0644\u0627\u0639\u062A\u0631\u0627\u0636", L"\u30AB\u30C3\u30C8 / \u596A\u53D6")),
        rtl_wrap(std::to_wstring(hs.interceptions)),
        rtl_wrap(std::to_wstring(as.interceptions)),
        ratio_pct(hs.interceptions, as.interceptions),
    });
    out.rows.push_back({
        std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Special Moves", L"\u0627\u0644\u062D\u0631\u0643\u0627\u062A \u0627\u0644\u062E\u0627\u0635\u0629", L"\u5FC5\u6BBA\u6280")),
        rtl_wrap(std::to_wstring(hs.special_moves)),
        rtl_wrap(std::to_wstring(as.special_moves)),
        ratio_pct(hs.special_moves, as.special_moves),
    });
    out.rows.push_back({
        std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Possession", L"\u0627\u0644\u0627\u0633\u062A\u062D\u0648\u0627\u0630", L"\u652F\u914D\u7387")),
        rtl_wrap(std::to_wstring(h_pos) + L"%"),
        rtl_wrap(std::to_wstring(a_pos) + L"%"),
        static_cast<std::uint8_t>(std::min<unsigned>(100u, h_pos)),
    });

    out.controls_hint = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"F12 / Esc Close  \u00B7  F2 Language",
        L"F12 / Esc \u0625\u063A\u0644\u0627\u0642  \u00B7  F2 \u0644\u063A\u0629",
        L"F12 / Esc \u9589\u3058\u308B  \u00B7  F2 \u8A00\u8A9E"));
    return out;
}

inline void ClassicModBrowserOverlay::open(const ClassicHostOfflineExtras& extras,
                                           const std::filesystem::path& active_root,
                                           ClassicLanguage lang) {
    active_ = true;
    status_message_.clear();
    scan(extras, active_root, lang);
}

inline std::wstring classic_mod_preview_title(ClassicLanguage lang) {
    return std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"Classic Mod Starter Kit",
        L"\u062D\u0632\u0645\u0629 \u0627\u0644\u0628\u062F\u0627\u064A\u0629 \u0644\u0644\u0637\u0648\u0631 \u0627\u0644\u0643\u0644\u0627\u0633\u064A\u0643\u064A",
        L"\u30AF\u30E9\u30B7\u30C3\u30AFMOD\u30B9\u30BF\u30FC\u30BF\u30FC"));
}

inline void ClassicModBrowserOverlay::open_preview(const ClassicHostOfflineExtras& extras,
                                                   const std::filesystem::path& active_root,
                                                   ClassicLanguage lang) {
    open(extras, active_root, lang);
    if (entries_.empty()) {
        ClassicModBrowserEntry kit{};
        kit.pack_id = "classic_starter_kit";
        kit.version = "1.0.0";
        kit.author = "Captain Majid Team";
        kit.title_en = classic_mod_preview_title(ClassicLanguage::english);
        kit.title_ar = classic_mod_preview_title(ClassicLanguage::arabic);
        kit.title_ja = classic_mod_preview_title(ClassicLanguage::japanese);
        kit.layers = {"Story", "Audio", "Sprites", "Roster", "Shader", "Rules"};
        entries_.push_back(std::move(kit));
    }
}

inline void ClassicModBrowserOverlay::scan(const ClassicHostOfflineExtras& extras,
                                           const std::filesystem::path& active_root,
                                           ClassicLanguage lang) {
    entries_.clear();
    std::vector<std::filesystem::path> search_roots;
    std::error_code ec;
    const auto add_root = [&](const std::filesystem::path& p) {
        if (!p.empty() && std::filesystem::exists(p, ec) && std::filesystem::is_directory(p, ec)) {
            search_roots.push_back(p);
        }
    };
    add_root(std::filesystem::path("examples"));
    add_root(std::filesystem::path("mods"));
    if (extras.save_directory()) {
        add_root(extras.save_directory()->parent_path() / "mods");
    }
    if (!active_root.empty()) {
        add_root(active_root);
    }

    std::vector<std::filesystem::path> seen_dirs;
    const auto probe_pack_dir = [&](const std::filesystem::path& dir) {
        const auto mpath = dir / "manifest.json";
        if (!std::filesystem::exists(mpath, ec) || !std::filesystem::is_regular_file(mpath, ec)) {
            return;
        }
        const auto canon = std::filesystem::weakly_canonical(dir, ec);
        const auto norm = ec ? dir.lexically_normal() : canon;
        for (const auto& prev : seen_dirs) {
            if (prev == norm) {
                return;
            }
        }
        std::ifstream in(mpath, std::ios::binary);
        if (!in) {
            return;
        }
        std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        agy::ModPackManifest manifest{};
        std::string err;
        if (!agy::parse_manifest_json(raw, manifest, err) || !agy::validate_manifest(manifest, err)) {
            return;
        }
        seen_dirs.push_back(norm);

        ClassicModBrowserEntry e{};
        e.pack_dir = dir;
        e.pack_id = manifest.pack_id;
        e.version = manifest.version.to_string();
        e.author = manifest.author;
        e.title_en = classic_story_utf8_to_wide(manifest.title.en);
        e.title_ar = classic_story_utf8_to_wide(manifest.title.ar);
        e.title_ja = classic_story_utf8_to_wide(manifest.title.ja);
        if (!manifest.layers.dialogue_path.empty()) e.layers.push_back("Story");
        if (!manifest.layers.events_path.empty()) e.layers.push_back("Events");
        if (std::filesystem::exists(dir / "scripts.json", ec)) e.layers.push_back("Scripts");
        if (!manifest.layers.roster_path.empty()) e.layers.push_back("Roster");
        if (!manifest.layers.shader_path.empty()) e.layers.push_back("Shader");
        if (!manifest.layers.audio_path.empty()) e.layers.push_back("Audio");
        if (!manifest.layers.rules_path.empty()) e.layers.push_back("Rules");
        if (!manifest.layers.sprites_path.empty()) e.layers.push_back("Sprites");
        entries_.push_back(std::move(e));
    };

    for (const auto& root : search_roots) {
        probe_pack_dir(root);
        for (const auto& it : std::filesystem::directory_iterator(root, ec)) {
            if (it.is_directory(ec)) {
                probe_pack_dir(it.path());
            }
        }
    }

    std::sort(entries_.begin(), entries_.end(),
              [](const ClassicModBrowserEntry& a, const ClassicModBrowserEntry& b) {
                  if (a.pack_id != b.pack_id) {
                      return a.pack_id < b.pack_id;
                  }
                  return a.pack_dir.u8string() < b.pack_dir.u8string();
              });
    if (cursor_ >= entries_.size()) {
        cursor_ = 0u;
    }
    (void)lang;
}

inline std::wstring ClassicModBrowserOverlay::title_text(ClassicLanguage lang) const {
    return std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"MOD PACK BROWSER",
        L"\u0645\u062A\u0635\u0641\u062D \u062D\u0632\u0645 \u0627\u0644\u062A\u0639\u062F\u064A\u0644\u0627\u062A",
        L"MOD\u30D1\u30C3\u30AF\u4E00\u89A7"));
}

inline std::wstring ClassicModBrowserOverlay::empty_hint_text(ClassicLanguage lang) const {
    return std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"No mod packs found under examples/ or mods/.",
        L"\u0644\u0645 \u064A\u062A\u0645 \u0627\u0644\u0639\u062B\u0648\u0631 \u0639\u0644\u0649 \u062D\u0632\u0645 \u062A\u0639\u062F\u064A\u0644 \u0641\u064A examples/ \u0623\u0648 mods/.",
        L"examples/ \u307E\u305F\u306F mods/ \u306BMOD\u304C\u898B\u3064\u304B\u308A\u307E\u305B\u3093\u3002"));
}

inline std::wstring ClassicModBrowserOverlay::controls_hint_text(ClassicLanguage lang) const {
    return std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"\u2191/\u2193 Select \u00B7 Enter/Z Activate \u00B7 X/Del Clear \u00B7 Esc Back \u00B7 F2 Lang",
        L"\u2191/\u2193 \u0627\u062E\u062A\u064A\u0627\u0631 \u00B7 Enter/Z \u062A\u0641\u0639\u064A\u0644 \u00B7 X/Del \u0625\u0644\u063A\u0627\u0621 \u00B7 Esc \u0631\u062C\u0648\u0639 \u00B7 F2 \u0644\u063A\u0629",
        L"\u2191/\u2193 \u9078\u629E \u00B7 Enter/Z \u6709\u52B9 \u00B7 X/Del \u89E3\u9664 \u00B7 Esc \u623B\u308B \u00B7 F2 \u8A00\u8A9E"));
}

inline std::wstring ClassicModBrowserOverlay::format_entry_line(std::size_t index,
                                                                 std::string_view active_pack_id,
                                                                 ClassicLanguage lang) const {
    if (index >= entries_.size()) {
        return {};
    }
    const auto& e = entries_[index];
    const bool rtl = is_classic_rtl(lang);
    const bool active_here = !active_pack_id.empty() && e.pack_id == active_pack_id;
    const std::wstring active_tag = active_here
        ? std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L" [ACTIVE]", L" [\u0645\u0641\u0639\u0651\u0644]", L" [\u6709\u52B9]"))
        : std::wstring{};
    const std::wstring ver_s = rtl
        ? (L"\u202Av" + classic_story_utf8_to_wide(e.version) + L"\u202C")
        : (L"v" + classic_story_utf8_to_wide(e.version));
    const std::wstring by_s = e.author.empty() ? std::wstring{} : (L" \u00B7 " + classic_story_utf8_to_wide(e.author));
    return e.title_for(lang) + L" (" + ver_s + by_s + L")" + active_tag;
}

inline std::wstring ClassicModBrowserOverlay::format_layers_line(const ClassicModBrowserEntry& entry,
                                                                   ClassicLanguage lang) const {
    const auto localized_layer = [&](std::string_view key) -> std::wstring_view {
        if (key == "Story") return ClassicHostOfflineExtras::extras_pick(lang, L"Story", L"\u0642\u0635\u0629", L"\u7269\u8A9E");
        if (key == "Events") return ClassicHostOfflineExtras::extras_pick(lang, L"Events", L"\u0623\u062D\u062F\u0627\u062B", L"\u30A4\u30D9\u30F3\u30C8");
        if (key == "Scripts") return ClassicHostOfflineExtras::extras_pick(lang, L"Scripts", L"\u0628\u0631\u0645\u062C\u0629", L"\u30B9\u30AF\u30EA\u30D7\u30C8");
        if (key == "Roster") return ClassicHostOfflineExtras::extras_pick(lang, L"Roster", L"\u062A\u0634\u0643\u064A\u0644\u0629", L"\u9078\u624B");
        if (key == "Shader") return ClassicHostOfflineExtras::extras_pick(lang, L"Shader", L"\u0645\u0638\u0647\u0631", L"\u30B7\u30A7\u30FC\u30C0\u30FC");
        if (key == "Audio") return ClassicHostOfflineExtras::extras_pick(lang, L"Audio", L"\u0635\u0648\u062A", L"\u97F3\u58F0");
        if (key == "Rules") return ClassicHostOfflineExtras::extras_pick(lang, L"Rules", L"\u0642\u0648\u0627\u0639\u062F", L"\u30EB\u30FC\u30EB");
        if (key == "Sprites") return ClassicHostOfflineExtras::extras_pick(lang, L"Sprites", L"\u0631\u0633\u0648\u0645", L"\u30B9\u30D7\u30E9\u30A4\u30C8");
        return ClassicHostOfflineExtras::extras_pick(lang, L"Layer", L"\u0637\u0628\u0642\u0629", L"\u30EC\u30A4\u30E4\u30FC");
    };
    std::wstring prefix(ClassicHostOfflineExtras::extras_pick(
        lang, L"Layers: ", L"\u0627\u0644\u0637\u0628\u0642\u0627\u062A: ", L"\u30EC\u30A4\u30E4\u30FC: "));
    if (entry.layers.empty()) {
        return prefix + std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Manifest only", L"\u0628\u064A\u0627\u0646 \u0641\u0642\u0637", L"\u30DE\u30CB\u30D5\u30A7\u30B9\u30C8\u306E\u307F"));
    }
    std::wstring joined = prefix;
    for (std::size_t i = 0u; i < entry.layers.size(); ++i) {
        if (i > 0u) {
            joined += L" \u00B7 ";
        }
        joined += std::wstring(localized_layer(entry.layers[i]));
    }
    return joined;
}

inline ClassicModBrowserOverlay::PackCardView ClassicModBrowserOverlay::classic_default_card(
    std::string_view active_pack_id,
    ClassicLanguage lang) const {
    PackCardView out{};
    out.is_classic_default = true;
    out.is_active = active_pack_id.empty();
    out.right_to_left = is_classic_rtl(lang);
    out.title_line = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"Classic Defaults",
        L"\u0627\u0644\u0648\u0636\u0639 \u0627\u0644\u0643\u0644\u0627\u0633\u064A\u0643\u064A \u0627\u0644\u0627\u0641\u062A\u0631\u0627\u0636\u064A",
        L"\u30AF\u30E9\u30B7\u30C3\u30AF\u6A19\u6E96\u8A2D\u5B9A"));
    out.meta_line = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"Original Rules & Baseline Assets",
        L"\u0627\u0644\u0642\u0648\u0627\u0639\u062F \u0648\u0627\u0644\u0623\u0635\u0648\u0644 \u0627\u0644\u0623\u0635\u0644\u064A\u0629",
        L"\u30AA\u30EA\u30B8\u30CA\u30EB\u30EB\u30FC\u30EB\u30FB\u57FA\u6E96\u30C7\u30FC\u30BF"));
    out.status_badge = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"CLASSIC DEFAULTS",
        L"\u0627\u0644\u0648\u0636\u0639 \u0627\u0644\u0643\u0644\u0627\u0633\u064A\u0643\u064A",
        L"\u6A19\u6E96\u8A2D\u5B9A"));
    return out;
}

inline ClassicModBrowserOverlay::PackCardView ClassicModBrowserOverlay::pack_card_view(
    std::size_t index,
    std::string_view active_pack_id,
    ClassicLanguage lang) const {
    PackCardView out{};
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    if (index >= entries_.size()) {
        return out;
    }
    const auto& e = entries_[index];
    out.selected = (index == cursor_);
    out.is_active = !active_pack_id.empty() && e.pack_id == active_pack_id;
    out.title_line = e.title_for(lang);

    const std::wstring ver_s = e.version.empty()
        ? std::wstring{}
        : (rtl ? (L"\u202Av" + classic_story_utf8_to_wide(e.version) + L"\u202C")
               : (L"v" + classic_story_utf8_to_wide(e.version)));
    const std::wstring auth_s = classic_story_utf8_to_wide(e.author);
    if (!ver_s.empty() && !auth_s.empty()) {
        out.meta_line = ver_s + L" \u00B7 " + auth_s;
    } else if (!ver_s.empty()) {
        out.meta_line = ver_s;
    } else if (!auth_s.empty()) {
        out.meta_line = auth_s;
    } else {
        out.meta_line = classic_story_utf8_to_wide(e.pack_id);
    }

    out.status_badge = out.is_active
        ? std::wstring(ClassicHostOfflineExtras::extras_pick(
              lang, L"ACTIVE", L"\u0645\u0641\u0639\u0651\u0644", L"\u6709\u52B9"))
        : std::wstring(ClassicHostOfflineExtras::extras_pick(
              lang, L"READY", L"\u062C\u0627\u0647\u0632", L"\u5229\u7528\u53EF"));

    const auto localized_layer = [&](std::string_view key) -> std::wstring_view {
        if (key == "Story") return ClassicHostOfflineExtras::extras_pick(lang, L"Story", L"\u0642\u0635\u0629", L"\u7269\u8A9E");
        if (key == "Events") return ClassicHostOfflineExtras::extras_pick(lang, L"Events", L"\u0623\u062D\u062F\u0627\u062B", L"\u30A4\u30D9\u30F3\u30C8");
        if (key == "Scripts") return ClassicHostOfflineExtras::extras_pick(lang, L"Scripts", L"\u0628\u0631\u0645\u062C\u0629", L"\u30B9\u30AF\u30EA\u30D7\u30C8");
        if (key == "Roster") return ClassicHostOfflineExtras::extras_pick(lang, L"Roster", L"\u062A\u0634\u0643\u064A\u0644\u0629", L"\u9078\u624B");
        if (key == "Shader") return ClassicHostOfflineExtras::extras_pick(lang, L"Shader", L"\u0645\u0638\u0647\u0631", L"\u30B7\u30A7\u30FC\u30C0\u30FC");
        if (key == "Audio") return ClassicHostOfflineExtras::extras_pick(lang, L"Audio", L"\u0635\u0648\u062A", L"\u97F3\u58F0");
        if (key == "Rules") return ClassicHostOfflineExtras::extras_pick(lang, L"Rules", L"\u0642\u0648\u0627\u0639\u062F", L"\u30EB\u30FC\u30EB");
        if (key == "Sprites") return ClassicHostOfflineExtras::extras_pick(lang, L"Sprites", L"\u0631\u0633\u0648\u0645", L"\u30B9\u30D7\u30E9\u30A4\u30C8");
        return ClassicHostOfflineExtras::extras_pick(lang, L"Layer", L"\u0637\u0628\u0642\u0629", L"\u30EC\u30A4\u30E4\u30FC");
    };
    out.capability_badges.reserve(e.layers.size());
    for (const auto& layer : e.layers) {
        out.capability_badges.emplace_back(localized_layer(layer));
    }
    if (rtl) {
        std::reverse(out.capability_badges.begin(), out.capability_badges.end());
    }
    return out;
}

inline bool ClassicSettingsOverlay::adjust_or_activate(int delta,
                                                 ClassicHostOfflineExtras& extras,
                                                 ClassicAudioMixer& mixer,
                                                 ClassicLanguage& in_out_lang) {
    auto& cfg = extras.mutable_audio_settings();
    cfg.bgm_volume_percent = std::clamp(static_cast<int>(mixer.bgm_volume() * 100.0f + 0.5f), 0, 100);
    cfg.sfx_volume_percent = std::clamp(static_cast<int>(mixer.sfx_volume() * 100.0f + 0.5f), 0, 100);
    cfg.muted = mixer.is_muted();

    const int step_dir = delta == 0 ? 1 : delta;
    switch (cursor_) {
    case 0u:
        cfg.bgm_volume_percent = std::clamp(cfg.bgm_volume_percent + step_dir * 10, 0, 100);
        cfg.apply_to_audio_mixer(mixer);
        (void)extras.save_audio_settings_if_configured();
        status_message_.clear();
        return true;
    case 1u:
        cfg.sfx_volume_percent = std::clamp(cfg.sfx_volume_percent + step_dir * 10, 0, 100);
        cfg.apply_to_audio_mixer(mixer);
        (void)extras.save_audio_settings_if_configured();
        status_message_.clear();
        return true;
    case 2u:
        cfg.muted = !cfg.muted;
        cfg.apply_to_audio_mixer(mixer);
        (void)extras.save_audio_settings_if_configured();
        status_message_.clear();
        return true;
    case 3u:
        cfg.auto_replay_on_goal = !cfg.auto_replay_on_goal;
        (void)extras.save_audio_settings_if_configured();
        status_message_.clear();
        return true;
    case 4u: {
        const int nxt = ((static_cast<int>(in_out_lang) + step_dir) % 3 + 3) % 3;
        in_out_lang = static_cast<ClassicLanguage>(nxt);
        status_message_.clear();
        return true;
    }
    case 5u:
        extras.cycle_shader_step(step_dir);
        status_message_.clear();
        return true;
    case 6u:
        extras.cycle_difficulty(step_dir);
        status_message_.clear();
        return true;
    case 7u:
    default:
        if (delta == 0) {
            ClassicAudioEventRouter::play_test_chime(mixer);
            if (mixer.is_muted()) {
                status_message_ = std::wstring(ClassicHostOfflineExtras::extras_pick(
                    in_out_lang,
                    L"Audio chime sent (currently muted)",
                    L"\u062A\u0645 \u0625\u0631\u0633\u0627\u0644 \u0646\u063A\u0645\u0629 \u0627\u0644\u0627\u062E\u062A\u0628\u0627\u0631 (\u0627\u0644\u0635\u0648\u062A \u0645\u0643\u062A\u0648\u0645)",
                    L"\u30C6\u30B9\u30C8\u97F3\u3092\u9001\u4FE1 (\u6D88\u97F3\u4E2D)"));
            } else {
                status_message_ = std::wstring(ClassicHostOfflineExtras::extras_pick(
                    in_out_lang,
                    L"Played test audio chime",
                    L"\u062A\u0645 \u062A\u0634\u063A\u064A\u0644 \u0646\u063A\u0645\u0629 \u0627\u0644\u0627\u062E\u062A\u0628\u0627\u0631",
                    L"\u30C6\u30B9\u30C8\u30C1\u30E3\u30A4\u30E0\u3092\u518D\u751F\u3057\u307E\u3057\u305F"));
            }
            return true;
        }
        return false;
    }
}

inline std::vector<ClassicSettingsOverlay::Row> ClassicSettingsOverlay::build_rows(
    const ClassicHostOfflineExtras& extras,
    const ClassicAudioMixer& mixer,
    ClassicLanguage lang) const {
    const bool rtl = is_classic_rtl(lang);
    const int bgm_pct = std::clamp(static_cast<int>(mixer.bgm_volume() * 100.0f + 0.5f), 0, 100);
    const int sfx_pct = std::clamp(static_cast<int>(mixer.sfx_volume() * 100.0f + 0.5f), 0, 100);
    const auto fmt_pct = [&](int pct) -> std::wstring {
        const std::wstring s = std::to_wstring(pct) + L"%";
        return rtl ? (L"\u202A" + s + L"\u202C") : s;
    };
    const auto fmt_bool = [&](bool val) -> std::wstring {
        return std::wstring(val
            ? ClassicHostOfflineExtras::extras_pick(lang, L"ON", L"\u0645\u0641\u0639\u0651\u0644", L"\u30AA\u30F3")
            : ClassicHostOfflineExtras::extras_pick(lang, L"OFF", L"\u0645\u0639\u0637\u0651\u0644", L"\u30AA\u30D5"));
    };
    const auto lang_val = [&]() -> std::wstring {
        switch (lang) {
        case ClassicLanguage::arabic: return L"\u0627\u0644\u0639\u0631\u0628\u064A\u0629";
        case ClassicLanguage::japanese: return L"\u65E5\u672C\u8A9E";
        case ClassicLanguage::english:
        default: return L"English";
        }
    }();
    const std::array<std::pair<std::wstring, std::wstring>, kRowCount> items{{
        {std::wstring(ClassicHostOfflineExtras::extras_pick(
             lang, L"BGM Volume", L"\u0645\u0633\u062A\u0648\u0649 \u0627\u0644\u0645\u0648\u0633\u064A\u0642\u0649", L"BGM\u97F3\u91CF")),
         fmt_pct(bgm_pct)},
        {std::wstring(ClassicHostOfflineExtras::extras_pick(
             lang, L"SFX Volume", L"\u0645\u0633\u062A\u0648\u0649 \u0627\u0644\u0645\u0624\u062B\u0631\u0627\u062A", L"\u52B9\u679C\u97F3\u91CF")),
         fmt_pct(sfx_pct)},
        {std::wstring(ClassicHostOfflineExtras::extras_pick(
             lang, L"Mute Audio", L"\u0643\u062A\u0645 \u0627\u0644\u0635\u0648\u062A", L"\u30DF\u30E5\u30FC\u30C8")),
         fmt_bool(mixer.is_muted())},
        {std::wstring(ClassicHostOfflineExtras::extras_pick(
             lang, L"Auto-Replay on Goal", L"\u0625\u0639\u0627\u062F\u0629 \u062A\u0644\u0642\u0627\u0626\u064A\u0629 \u0639\u0646\u062F \u0627\u0644\u0647\u062F\u0641", L"\u30B4\u30FC\u30EB\u6642\u81EA\u52D5\u518D\u751F")),
         fmt_bool(extras.audio_settings().auto_replay_on_goal)},
        {std::wstring(ClassicHostOfflineExtras::extras_pick(
             lang, L"Language", L"\u0627\u0644\u0644\u063A\u0629", L"\u8A00\u8A9E")),
         lang_val},
        {std::wstring(ClassicHostOfflineExtras::extras_pick(
             lang, L"Shader Preset", L"\u0627\u0644\u0645\u0638\u0647\u0631 \u0627\u0644\u0628\u0635\u0631\u064A", L"\u30B7\u30A7\u30FC\u30C0\u30FC")),
         extras.shader_label(lang)},
        {std::wstring(ClassicHostOfflineExtras::extras_pick(
             lang, L"Difficulty", L"\u0627\u0644\u0635\u0639\u0648\u0628\u0629", L"\u96E3\u6613\u5EA6")),
         extras.difficulty_badge(lang)},
        {std::wstring(ClassicHostOfflineExtras::extras_pick(
             lang, L"Test Audio Chime", L"\u0627\u062E\u062A\u0628\u0627\u0631 \u0646\u063A\u0645\u0629 \u0627\u0644\u0635\u0648\u062A", L"\u30C6\u30B9\u30C8\u97F3\u78BA\u8A8D")),
         std::wstring(ClassicHostOfflineExtras::extras_pick(
             lang, L"[Enter/Z Play]", L"[\u202AEnter/Z\u202C \u062A\u0634\u063A\u064A\u0644]", L"[Enter/Z \u518D\u751F]"))},
    }};
    std::vector<Row> rows;
    rows.reserve(kRowCount);
    for (std::size_t idx = 0u; idx < kRowCount; ++idx) {
        rows.push_back({items[idx].first, items[idx].second, idx == cursor_});
    }
    return rows;
}

inline std::wstring ClassicSettingsOverlay::title_text(ClassicLanguage lang) const {
    return std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"AUDIO & CLASSIC SETTINGS",
        L"\u0625\u0639\u062F\u0627\u062F\u0627\u062A \u0627\u0644\u0635\u0648\u062A \u0648\u0627\u0644\u0644\u0639\u0628",
        L"\u30AA\u30FC\u30C7\u30A3\u30AA\u30FB\u30AF\u30E9\u30B7\u30C3\u30AF\u8A2D\u5B9A"));
}

inline std::wstring ClassicSettingsOverlay::controls_hint_text(ClassicLanguage lang) const {
    return std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"\u2191/\u2193 Row \u00B7 \u2190/\u2192 Adjust \u00B7 Enter/Z Confirm/Chime \u00B7 F2 Lang \u00B7 Esc Back",
        L"\u2191/\u2193 \u062E\u064A\u0627\u0631 \u00B7 \u2190/\u2192 \u062A\u0639\u062F\u064A\u0644 \u00B7 Enter/Z \u062A\u0623\u0643\u064A\u062F/\u0646\u063A\u0645\u0629 \u00B7 F2 \u0644\u063A\u0629 \u00B7 Esc \u0631\u062C\u0648\u0639",
        L"\u2191/\u2193 \u9805\u76EE \u00B7 \u2190/\u2192 \u8ABF\u6574 \u00B7 Enter/Z \u6C7A\u5B9A/\u30C6\u30B9\u30C8 \u00B7 F2 \u8A00\u8A9E \u00B7 Esc \u623B\u308B"));
}

inline bool ClassicDuelActionOverlay::is_keeper_duel_phase(FieldSessionPhase phase) noexcept {
    switch (phase) {
    case FieldSessionPhase::shot_keeper_entry:
    case FieldSessionPhase::keeper_presentation_pending:
    case FieldSessionPhase::stunned_keeper_pending:
    case FieldSessionPhase::stunned_keeper_decided:
    case FieldSessionPhase::keeper_decided:
    case FieldSessionPhase::keeper_punch_recovery:
    case FieldSessionPhase::restart_goal_foul_keeper_prepared:
    case FieldSessionPhase::restart_foul_result_ready:
    case FieldSessionPhase::keeper_event_contact_compared:
    case FieldSessionPhase::keeper_event_control_presentation:
        return true;
    default:
        break;
    }
    return (phase >= FieldSessionPhase::keeper_area_defense_ready &&
            phase <= FieldSessionPhase::keeper_area_contact_presented) ||
           (phase >= FieldSessionPhase::area_action4_keeper_entry &&
            phase <= FieldSessionPhase::area_action4_keeper_compared) ||
           (phase >= FieldSessionPhase::direct_keeper_entry &&
            phase <= FieldSessionPhase::direct_keeper_dribble_result_pending);
}

inline bool ClassicDuelActionOverlay::is_duel_or_action_phase(const PhaseSessionState& session) noexcept {
    const auto p = session.phase;
    if (is_field_encounter_session_phase(p) || is_keeper_duel_phase(p)) {
        return true;
    }
    if (p == FieldSessionPhase::goal_celebration_pending ||
        p == FieldSessionPhase::selected_attack_presentation ||
        p == FieldSessionPhase::route1_shot_presentation_pending ||
        p == FieldSessionPhase::route1_defender_presentation_pending ||
        p == FieldSessionPhase::field_contact_pending ||
        p == FieldSessionPhase::shot_defender_next ||
        p == FieldSessionPhase::restart_contact_prepared ||
        p == FieldSessionPhase::restart_contact_result ||
        p == FieldSessionPhase::restart_contact_compared ||
        p == FieldSessionPhase::restart_delivery_presentation) {
        return true;
    }
    if ((p >= FieldSessionPhase::shot_pass_defender_announced &&
         p <= FieldSessionPhase::shot_pass_nonterminal_done) ||
        (p >= FieldSessionPhase::area_pass_defender_announced &&
         p <= FieldSessionPhase::area_pass_nonterminal_done)) {
        return true;
    }
    if (session.special_move_context && session.special_move_context->menu &&
        session.special_move_context->menu->stage != SpecialMoveMenuStage::choosing) {
        return true;
    }
    return false;
}

inline ClassicDuelActionOverlay::Snapshot ClassicDuelActionOverlay::build_snapshot(
    const MatchRuntimeState& state,
    ClassicLanguage lang,
    const ClassicNameBankOverride* custom_names) const {
    Snapshot out{};
    const auto& session = state.session;
    const bool live_duel = is_duel_or_action_phase(session);
    if (!preview_enabled_ && !live_duel) {
        return out;
    }
    out.active = true;
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;

    const auto& field = session.current.field;
    const std::uint8_t stage0 = (session.experience && session.experience->opponent_stage < 34u)
        ? session.experience->opponent_stage
        : std::uint8_t{0u};
    const std::uint8_t away_team_id = static_cast<std::uint8_t>((static_cast<unsigned>(stage0) + 3u) % classic_team_kit_count);

    const std::uint8_t attacker_slot = (field.ball_owner < 22u)
        ? field.ball_owner
        : (field.side == 0u ? std::uint8_t{10u} : std::uint8_t{20u});
    const bool attacker_is_home = (attacker_slot < 11u);

    const bool keeper_phase = is_keeper_duel_phase(session.phase) ||
        session.phase == FieldSessionPhase::goal_celebration_pending ||
        session.phase == FieldSessionPhase::route1_shot_presentation_pending;
    std::uint8_t defender_slot = attacker_is_home ? std::uint8_t{11u} : std::uint8_t{0u};
    bool picked_field_defender = false;
    if (!keeper_phase) {
        if (session.recovery && session.recovery->opposing_player < 22u &&
            session.recovery->opposing_player != attacker_slot) {
            defender_slot = session.recovery->opposing_player;
            picked_field_defender = (defender_slot != 0u && defender_slot != 11u);
        } else if (session.shot_progress && session.shot_progress->defender_id < 22u &&
                   session.shot_progress->defender_id != attacker_slot) {
            defender_slot = session.shot_progress->defender_id;
            picked_field_defender = (defender_slot != 0u && defender_slot != 11u);
        } else if (session.scheduling && session.scheduling->selected_ids[0] >= 1u &&
                   session.scheduling->selected_ids[0] < 22u &&
                   session.scheduling->selected_ids[0] != attacker_slot) {
            defender_slot = session.scheduling->selected_ids[0];
            picked_field_defender = (defender_slot != 0u && defender_slot != 11u);
        }
    }
    out.is_keeper_duel = keeper_phase || (!picked_field_defender && (defender_slot == 0u || defender_slot == 11u));
    out.goal_celebration = (session.phase == FieldSessionPhase::goal_celebration_pending);

    if (out.goal_celebration) {
        out.goal_header = std::wstring(classic_banner_text(ClassicBannerKind::goal, lang));
    }

    const bool special_from_ctx = session.special_move_context && session.special_move_context->menu &&
        session.special_move_context->menu->stage != SpecialMoveMenuStage::choosing;
    const bool special_from_action = session.action && (session.action->action == 6u || session.action->move_flags != 0u);
    const bool special_from_subtype = session.recovery && (session.recovery->attack_subtype & 64u) != 0u;
    out.is_special_move = preview_enabled_ || special_from_ctx || special_from_action || special_from_subtype;

    if (out.is_special_move) {
        unsigned ordinal = 1u;
        if (session.special_move_context && session.special_move_context->menu) {
            const auto& m = *session.special_move_context->menu;
            ordinal = static_cast<unsigned>(m.chooser.cursor);
            if (ordinal == 0u && preview_enabled_) {
                ordinal = 1u;
            }
        }
        out.special_move_badge = classic_special_move_label(ordinal, lang);
    }

    if (out.goal_celebration) {
        out.action_badge = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"GOAL STRIKE", L"\u062A\u0633\u062F\u064A\u062F\u0629 \u0627\u0644\u0647\u062F\u0641", L"\u30B4\u30FC\u30EB\u6C7A\u5B9A\uFF01"));
    } else if (out.is_keeper_duel) {
        if (session.keeper_decision || session.keeper_menu_action) {
            const std::uint8_t kact = session.keeper_decision
                ? session.keeper_decision->defense_action
                : *session.keeper_menu_action;
            out.action_badge = classic_action_label(ClassicActionMenuKind::keeper_save, kact, lang);
        } else if (session.action && session.action->action <= 6u) {
            out.action_badge = classic_action_label(ClassicActionMenuKind::attack, session.action->action, lang);
        } else {
            out.action_badge = std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang, L"Keeper Clash", L"\u0645\u0648\u0627\u062C\u0647\u0629 \u0627\u0644\u062D\u0627\u0631\u0633", L"\u30AD\u30FC\u30D1\u30FC\u5BFE\u6C7A"));
        }
    } else if (session.area_contact) {
        out.action_badge = classic_action_label(
            ClassicActionMenuKind::field_defense, session.area_contact->defense_action, lang);
    } else if (session.action) {
        out.action_badge = classic_action_label(
            ClassicActionMenuKind::attack, session.action->action, lang);
    } else {
        out.action_badge = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Field Clash", L"\u0645\u0648\u0627\u062C\u0647\u0629 \u0645\u064A\u062F\u0627\u0646\u064A\u0629", L"\u30D5\u30A3\u30FC\u30EB\u30C9\u5BFE\u6C7A"));
    }

    const auto make_actor = [&](std::uint8_t slot, bool is_attacker, std::uint16_t explicit_power) -> DuelActorView {
        DuelActorView actor{};
        const auto& p = field.roster[slot < 22u ? slot : 0u];
        actor.visible = true;
        actor.is_attacker = is_attacker;
        actor.is_home = (slot < 11u);
        actor.slot_id = slot;
        actor.player_type = p.type;
        actor.level = p.level;
        actor.stamina = p.stamina;
        actor.max_stamina_ref = std::max<std::uint16_t>(999u, p.stamina);
        actor.power = explicit_power > 0u
            ? explicit_power
            : static_cast<std::uint16_t>(std::max<unsigned>(100u, unsigned(p.stamina) / 2u + unsigned(p.level) * 12u));
        actor.name = (p.type != 0u)
            ? classic_player_type_name(p.type, lang, custom_names)
            : classic_player_slot_text(slot, lang);
        actor.lv_label = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Lv", L"\u0645.", L"Lv")) + classic_campaign_rtl_num(actor.level, rtl);
        actor.guts_label = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Guts ", L"\u0627\u0644\u0644\u064A\u0627\u0642\u0629 ", L"\u30AC\u30C3\u30C4 ")) +
            classic_campaign_rtl_num(actor.stamina, rtl);

        std::uint8_t aid = p.type;
        if (aid == 0u) {
            if (slot == 0u || slot == 11u) {
                aid = 1u;
            } else {
                aid = static_cast<std::uint8_t>(slot < 11u ? slot : (slot - 10u));
            }
        }
        actor.portrait.visible = true;
        actor.portrait.active = is_attacker;
        actor.portrait.actor_id = aid;
        actor.portrait.portrait_id = "actor_" + std::to_string(static_cast<unsigned>(aid));
        actor.portrait.expression = out.goal_celebration && is_attacker
            ? "joy"
            : (is_attacker ? "determined" : "focused");
        actor.portrait.team_id = actor.is_home ? std::uint8_t{0u} : away_team_id;
        actor.portrait.away_kit = !actor.is_home;
        return actor;
    };

    const std::uint16_t atk_power = (session.action && session.action->power > 0u) ? session.action->power : 0u;
    const std::uint16_t def_power = (session.area_contact && session.area_contact->defender_power > 0u)
        ? session.area_contact->defender_power : 0u;

    auto attacker = make_actor(attacker_slot, true, atk_power);
    auto defender = make_actor(defender_slot, false, def_power);

    // Side-by-side layout: in LTR attacker stands left facing right (inward);
    // in Arabic RTL attacker stands on the leading right edge mirrored horizontally (facing left/inward).
    if (rtl) {
        defender.mirror_horizontal = false;
        defender.portrait.mirror_horizontal = false;
        attacker.mirror_horizontal = true;
        attacker.portrait.mirror_horizontal = true;
        out.display_left = std::move(defender);
        out.display_right = std::move(attacker);
    } else {
        attacker.mirror_horizontal = false;
        attacker.portrait.mirror_horizontal = false;
        defender.mirror_horizontal = true;
        defender.portrait.mirror_horizontal = true;
        out.display_left = std::move(attacker);
        out.display_right = std::move(defender);
    }

    const unsigned total_pw = std::max<unsigned>(1u, unsigned(out.display_left.power) + unsigned(out.display_right.power));
    const int pct = static_cast<int>((unsigned(out.display_left.power) * 100u) / total_pw);
    out.left_power_pct = static_cast<std::uint8_t>(std::clamp(pct, 12, 88));

    const std::wstring lp = classic_campaign_rtl_num(out.display_left.power, rtl);
    const std::wstring rp = classic_campaign_rtl_num(out.display_right.power, rtl);
    switch (lang) {
    case ClassicLanguage::arabic:
        out.power_clash_label = L"\u0635\u0631\u0627\u0639 \u0627\u0644\u0642\u0648\u0629  " + lp + L" / " + rp;
        break;
    case ClassicLanguage::japanese:
        out.power_clash_label = L"\u30D1\u30EF\u30FC\u5BFE\u6C7A  " + lp + L" / " + rp;
        break;
    case ClassicLanguage::english:
    default:
        out.power_clash_label = L"Power Clash  " + lp + L" / " + rp;
        break;
    }
    return out;
}

inline std::string ClassicCampaignLoopController::ProgressRecord::serialize_json() const {
    auto diff_name = [](agy::DifficultyProfileId id) -> std::string_view {
        switch (id) {
        case agy::DifficultyProfileId::story: return "story";
        case agy::DifficultyProfileId::hard: return "hard";
        case agy::DifficultyProfileId::custom: return "custom";
        case agy::DifficultyProfileId::original:
        default: return "original";
        }
    };
    std::ostringstream os;
    os << "{\n"
       << "  \"version\": " << version << ",\n"
       << "  \"current_stage\": " << static_cast<unsigned>(campaign.current_stage < 34u ? campaign.current_stage : 33u) << ",\n"
       << "  \"highest_unlocked_stage\": " << static_cast<unsigned>(highest_unlocked_stage < 34u ? highest_unlocked_stage : 33u) << ",\n"
       << "  \"completed\": " << (campaign.completed ? "true" : "false") << ",\n"
       << "  \"total_matches_played\": " << campaign.total_matches_played << ",\n"
       << "  \"total_wins\": " << total_wins << ",\n"
       << "  \"retries\": " << campaign.retries << ",\n"
       << "  \"home_formation\": " << static_cast<unsigned>(home_formation < 4u ? home_formation : 0u) << ",\n"
       << "  \"difficulty\": \"" << diff_name(difficulty_id) << "\",\n"
       << "  \"last_password\": \"";
    for (char ch : last_password) {
        if (ch == '"' || ch == '\\') {
            os << '\\';
        }
        os << ch;
    }
    os << "\",\n  \"player_levels\": [";
    for (std::size_t i = 0u; i < campaign.player_levels.size(); ++i) {
        if (i > 0u) os << ", ";
        os << static_cast<unsigned>(campaign.player_levels[i]);
    }
    os << "],\n  \"campaign_xp\": [\n";
    for (std::size_t act = 0u; act < 3u; ++act) {
        os << "    [";
        for (std::size_t slot = 0u; slot < 11u; ++slot) {
            if (slot > 0u) os << ", ";
            os << campaign.campaign_xp[act][slot];
        }
        os << "]" << (act + 1u < 3u ? "," : "") << "\n";
    }
    os << "  ]\n}\n";
    return os.str();
}

inline bool ClassicCampaignLoopController::ProgressRecord::parse_json(std::string_view json, ProgressRecord& out) {
    const auto find_val = [&](std::string_view key, std::size_t& pos) -> bool {
        const auto kpos = json.find(std::string("\"") + std::string(key) + "\"");
        if (kpos == std::string_view::npos) return false;
        const auto colon = json.find(':', kpos);
        if (colon == std::string_view::npos) return false;
        std::size_t p = colon + 1u;
        while (p < json.size() && (json[p] == ' ' || json[p] == '\t' || json[p] == '\r' || json[p] == '\n')) ++p;
        pos = p;
        return pos < json.size();
    };
    const auto extract_uint = [&](std::string_view key, unsigned max_val, unsigned& val) -> bool {
        std::size_t p = 0u;
        if (!find_val(key, p) || json[p] < '0' || json[p] > '9') return false;
        unsigned parsed = 0u;
        while (p < json.size() && json[p] >= '0' && json[p] <= '9') {
            parsed = parsed * 10u + static_cast<unsigned>(json[p++] - '0');
            if (parsed > max_val) return false;
        }
        val = parsed;
        return true;
    };
    const auto extract_bool = [&](std::string_view key, bool& val) -> bool {
        std::size_t p = 0u;
        if (!find_val(key, p)) return false;
        if (json.substr(p).rfind("true", 0u) == 0u) { val = true; return true; }
        if (json.substr(p).rfind("false", 0u) == 0u) { val = false; return true; }
        return false;
    };
    const auto extract_str = [&](std::string_view key, std::string& val) -> bool {
        std::size_t p = 0u;
        if (!find_val(key, p) || json[p] != '"') return false;
        ++p;
        std::string res;
        while (p < json.size() && json[p] != '"') {
            if (json[p] == '\\' && p + 1u < json.size()) ++p;
            res.push_back(json[p++]);
        }
        if (p >= json.size() || json[p] != '"') return false;
        val = std::move(res);
        return true;
    };

    ProgressRecord cand{};
    unsigned ver = 0u, cur_stg = 0u, high_stg = 0u, matches = 0u, wins = 0u, retries = 0u, form = 0u;
    std::string diff_str;
    if (!extract_uint("version", 10u, ver) || ver != 1u ||
        !extract_uint("current_stage", 33u, cur_stg) ||
        !extract_uint("highest_unlocked_stage", 33u, high_stg) ||
        !extract_bool("completed", cand.campaign.completed) ||
        !extract_uint("total_matches_played", 65535u, matches) ||
        !extract_uint("total_wins", 65535u, wins) ||
        !extract_uint("retries", 65535u, retries) ||
        !extract_uint("home_formation", 3u, form) ||
        !extract_str("difficulty", diff_str)) {
        return false;
    }
    agy::DifficultyProfileId parsed_diff = agy::DifficultyProfileId::original;
    if (!agy::parse_difficulty_profile_id(diff_str, parsed_diff)) {
        return false;
    }
    cand.version = ver;
    cand.campaign.current_stage = static_cast<std::uint8_t>(cur_stg);
    cand.highest_unlocked_stage = static_cast<std::uint8_t>(std::max(cur_stg, high_stg));
    cand.campaign.total_matches_played = static_cast<std::uint16_t>(matches);
    cand.total_wins = static_cast<std::uint16_t>(wins);
    cand.campaign.retries = static_cast<std::uint16_t>(retries);
    cand.home_formation = static_cast<std::uint8_t>(form);
    cand.difficulty_id = parsed_diff;
    (void)extract_str("last_password", cand.last_password);

    // Optional player_levels array (35 entries, slot 0 == 0, each <= 127)
    std::size_t lp = 0u;
    if (find_val("player_levels", lp) && json[lp] == '[') {
        ++lp;
        for (std::size_t idx = 0u; idx < cand.campaign.player_levels.size(); ++idx) {
            while (lp < json.size() && (json[lp] == ' ' || json[lp] == '\t' || json[lp] == '\r' || json[lp] == '\n' || json[lp] == ',')) ++lp;
            if (lp >= json.size() || json[lp] < '0' || json[lp] > '9') return false;
            unsigned lv = 0u;
            while (lp < json.size() && json[lp] >= '0' && json[lp] <= '9') {
                lv = lv * 10u + static_cast<unsigned>(json[lp++] - '0');
                if (lv > 127u) return false;
            }
            cand.campaign.player_levels[idx] = static_cast<std::uint8_t>(lv);
        }
        if (cand.campaign.player_levels[0] != 0u) return false;
    }

    // Optional campaign_xp 3x11 nested array
    std::size_t xp_pos = 0u;
    if (find_val("campaign_xp", xp_pos) && json[xp_pos] == '[') {
        ++xp_pos;
        for (std::size_t act = 0u; act < 3u; ++act) {
            while (xp_pos < json.size() && json[xp_pos] != '[') ++xp_pos;
            if (xp_pos >= json.size()) return false;
            ++xp_pos;
            for (std::size_t slot = 0u; slot < 11u; ++slot) {
                while (xp_pos < json.size() && (json[xp_pos] == ' ' || json[xp_pos] == '\t' || json[xp_pos] == '\r' || json[xp_pos] == '\n' || json[xp_pos] == ',')) ++xp_pos;
                if (xp_pos >= json.size() || json[xp_pos] < '0' || json[xp_pos] > '9') return false;
                unsigned val = 0u;
                while (xp_pos < json.size() && json[xp_pos] >= '0' && json[xp_pos] <= '9') {
                    val = val * 10u + static_cast<unsigned>(json[xp_pos++] - '0');
                    if (val > 65535u) return false;
                }
                cand.campaign.campaign_xp[act][slot] = static_cast<std::uint16_t>(val);
            }
            while (xp_pos < json.size() && json[xp_pos] != ']') ++xp_pos;
            if (xp_pos < json.size()) ++xp_pos;
        }
    }

    try {
        validate_classic_campaign_state(cand.campaign);
    } catch (const std::exception&) {
        return false;
    }
    out = std::move(cand);
    return true;
}

inline bool ClassicCampaignLoopController::save_to_dir(const std::filesystem::path& dir) const {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) {
        return false;
    }
    const auto cfg_path = dir / "campaign_progress.json";
    const auto tmp_path = dir / "campaign_progress.json.tmp";
    const auto payload = progress_.serialize_json();
    {
        std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
        if (!out) {
            return false;
        }
        out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
        out.flush();
        if (!out) {
            std::filesystem::remove(tmp_path, ec);
            return false;
        }
    }
    std::filesystem::rename(tmp_path, cfg_path, ec);
    if (ec) {
        std::filesystem::remove(cfg_path, ec);
        ec.clear();
        std::filesystem::rename(tmp_path, cfg_path, ec);
        if (ec) {
            std::filesystem::remove(tmp_path, ec);
            return false;
        }
    }
    return true;
}

inline bool ClassicCampaignLoopController::load_from_dir(const std::filesystem::path& dir) {
    const auto cfg_path = dir / "campaign_progress.json";
    std::error_code ec;
    if (!std::filesystem::exists(cfg_path, ec) || ec) {
        return false;
    }
    std::ifstream in(cfg_path, std::ios::binary);
    if (!in) {
        return false;
    }
    const std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    ProgressRecord parsed{};
    if (!ProgressRecord::parse_json(raw, parsed)) {
        return false;
    }
    progress_ = std::move(parsed);
    cached_continue_password_ = progress_.last_password;
    return true;
}

inline void ClassicCampaignLoopController::open_pre_match_intro(
    std::uint8_t stage0,
    agy::DifficultyProfileId diff_id,
    const std::optional<std::filesystem::path>& save_dir) {
    const std::uint8_t clamped = stage0 < 34u ? stage0 : std::uint8_t{33u};
    progress_.campaign.current_stage = clamped;
    if (clamped > progress_.highest_unlocked_stage) {
        progress_.highest_unlocked_stage = clamped;
    }
    progress_.difficulty_id = diff_id;
    phase_ = Phase::pre_match_intro;
    post_match_recorded_ = false;
    if (save_dir) {
        (void)save_to_dir(*save_dir);
    }
}

inline void ClassicCampaignLoopController::dismiss_intro_start_match() noexcept {
    if (phase_ == Phase::pre_match_intro) {
        phase_ = Phase::in_match;
    }
}

inline void ClassicCampaignLoopController::close_intro() noexcept {
    if (phase_ == Phase::pre_match_intro) {
        phase_ = Phase::none;
    }
}

inline void ClassicCampaignLoopController::observe_match_state(
    const MatchRuntimeState& state,
    const ClassicMatchFlowState& flow,
    const MatchContent& content,
    const std::optional<ClassicOriginalPasswordContent>& password_content,
    agy::DifficultyProfileId diff_id,
    const std::optional<std::filesystem::path>& save_dir) {
    const auto& s = state.session;
    const auto prev_phase = last_observed_phase_;
    last_observed_phase_ = s.phase;

    // Detect transition out of match_result_pending into next stage kickoff (driven by step_match).
    if (prev_phase && *prev_phase == FieldSessionPhase::match_result_pending &&
        s.phase == FieldSessionPhase::goal_kickoff_pending) {
        const std::uint8_t next_stg = (s.experience && s.experience->opponent_stage < 34u)
            ? s.experience->opponent_stage
            : progress_.campaign.current_stage;
        open_pre_match_intro(next_stg, diff_id, save_dir);
        return;
    }

    const bool is_finished = (s.phase == FieldSessionPhase::match_result_pending) ||
                             (flow.stage == ClassicMatchFlowStage::finished);
    if (!is_finished) {
        post_match_recorded_ = false;
        return;
    }
    if (post_match_recorded_) {
        return;
    }
    post_match_recorded_ = true;
    phase_ = Phase::post_match_summary;
    progress_.difficulty_id = diff_id;
    progress_.home_formation = s.current.field.teams[0].formation < 4u
        ? s.current.field.teams[0].formation
        : std::uint8_t{0u};

    const auto* last_res = (s.campaign && s.campaign->last_result) ? &*s.campaign->last_result : nullptr;
    std::uint8_t finished_stage = flow.original.stage < 34u ? flow.original.stage : std::uint8_t{0u};
    if (last_res && last_res->finished_stage26 < 34u) {
        finished_stage = last_res->finished_stage26;
    } else if (s.experience && s.experience->opponent_stage < 34u) {
        finished_stage = s.experience->opponent_stage;
    }
    const std::uint8_t act = (s.experience && s.experience->campaign < 3u)
        ? s.experience->campaign
        : default_classic_campaign_for_stage(finished_stage);

    const std::uint8_t hg = last_res ? last_res->goals[0] : (s.score ? s.score->left_goals : flow.home_goals);
    const std::uint8_t ag = last_res ? last_res->goals[1] : (s.score ? s.score->right_goals : flow.away_goals);
    const auto route = last_res ? std::optional<ClassicResultRoute>{last_res->route} : flow.result_route;
    const bool won_or_adv = route
        ? (*route == ClassicResultRoute::home_win_scene || *route == ClassicResultRoute::advance_after_draw)
        : (hg > ag);
    const bool ending = (s.lifecycle && s.lifecycle->stage == ClassicMatchLifecycleStage::ending) ||
                        (last_res && last_res->stage == ClassicCompletedMatchStage::ending) ||
                        (won_or_adv && finished_stage >= 33u);

    if (progress_.campaign.total_matches_played < 65535u) {
        ++progress_.campaign.total_matches_played;
    }
    if (won_or_adv && progress_.total_wins < 65535u) {
        ++progress_.total_wins;
    } else if (!won_or_adv && progress_.campaign.retries < 65535u) {
        ++progress_.campaign.retries;
    }

    if (s.experience) {
        progress_.campaign.campaign_xp[act] = s.experience->totals;
        progress_.campaign.campaign_xp[act][10] = 0u;
    }
    for (std::size_t i = 0u; i < 11u; ++i) {
        const auto& p = s.current.field.roster[i];
        if (p.type >= 1u && p.type < 35u && p.level <= 127u &&
            p.level > progress_.campaign.player_levels[p.type]) {
            progress_.campaign.player_levels[p.type] = p.level;
        }
    }
    if (s.campaign && s.campaign->reserves) {
        for (const auto& r : *s.campaign->reserves) {
            if (r.type >= 1u && r.type < 35u && r.level <= 127u &&
                r.level > progress_.campaign.player_levels[r.type]) {
                progress_.campaign.player_levels[r.type] = r.level;
            }
        }
    }

    if (ending) {
        progress_.campaign.completed = true;
        progress_.campaign.current_stage = 33u;
        progress_.highest_unlocked_stage = 33u;
    } else if (won_or_adv) {
        const std::uint8_t next_stg = (last_res && last_res->resumed_stage26)
            ? std::min<std::uint8_t>(*last_res->resumed_stage26, 33u)
            : static_cast<std::uint8_t>(std::min<unsigned>(finished_stage + 1u, 33u));
        progress_.campaign.current_stage = next_stg;
        progress_.campaign.completed = false;
        if (next_stg > progress_.highest_unlocked_stage) {
            progress_.highest_unlocked_stage = next_stg;
        }
    } else {
        progress_.campaign.current_stage = finished_stage;
        progress_.campaign.completed = false;
    }

    last_mode446_ = s.recovery ? s.recovery->game_mode : std::uint8_t{0u};
    last_misugi44d_ = (s.campaign && s.campaign->misugi44d)
        ? static_cast<std::uint8_t>(*s.campaign->misugi44d & 1u)
        : std::uint8_t{0u};

    cached_continue_password_.clear();
    if (!progress_.campaign.completed && password_content &&
        content.data && content.data->classic_progression) {
        try {
            const std::array<std::uint8_t, 2> entropy{
                state.random_memory.known[0xe1] ? state.random_memory.bytes[0xe1]
                                                : static_cast<std::uint8_t>(state.demo_rng & 0xffu),
                state.random_memory.known[0xe2] ? state.random_memory.bytes[0xe2]
                                                : static_cast<std::uint8_t>((state.demo_rng >> 8u) & 0xffu)
            };
            const auto symbols = encode_classic_campaign_original_password(
                progress_.campaign, *content.data->classic_progression,
                *password_content, entropy, last_mode446_, last_misugi44d_);
            cached_continue_password_ = format_classic_original_password_symbols(symbols);
            progress_.last_password = cached_continue_password_;
        } catch (const std::exception&) {
        }
    }

    if (save_dir) {
        (void)save_to_dir(*save_dir);
    }
}

inline bool ClassicCampaignLoopController::advance_from_post_match(
    MatchRuntimeState& in_out_state,
    const MatchContent& content,
    const std::optional<ClassicOriginalPasswordContent>& password_content,
    agy::DifficultyProfileId diff_id,
    const std::optional<std::filesystem::path>& save_dir,
    std::optional<ClassicResultRoute> fallback_route) {
    (void)password_content;
    if (progress_.campaign.completed) {
        return false;
    }
    const auto& s = in_out_state.session;
    // 1. If the runtime is in a lifecycle match_result_pending summary awaiting Z,
    // step_match handles the exact 6502-backed completion transition!
    if (s.phase == FieldSessionPhase::match_result_pending && s.lifecycle &&
        s.campaign && s.campaign->last_result &&
        s.campaign->last_result->stage == ClassicCompletedMatchStage::summary) {
        try {
            auto res = step_match(in_out_state, client_input(in_out_state, 128u, 128u, true), content);
            if (!res.unsupported) {
                in_out_state = std::move(res.state);
                const std::uint8_t next_stg = (in_out_state.session.experience &&
                                               in_out_state.session.experience->opponent_stage < 34u)
                    ? in_out_state.session.experience->opponent_stage
                    : progress_.campaign.current_stage;
                if (in_out_state.session.lifecycle &&
                    in_out_state.session.lifecycle->stage == ClassicMatchLifecycleStage::ending) {
                    progress_.campaign.completed = true;
                    if (save_dir) (void)save_to_dir(*save_dir);
                    return false;
                }
                open_pre_match_intro(next_stg, diff_id, save_dir);
                return true;
            }
        } catch (const std::exception&) {
        }
    }

    // 2. Otherwise determine next stage (or apply classic campaign XP/levels if needed) and launch Stage N+1.
    std::uint8_t target_stage = progress_.campaign.current_stage;
    if (!post_match_recorded_) {
        const std::uint8_t cur = s.experience && s.experience->opponent_stage < 34u
            ? s.experience->opponent_stage
            : target_stage;
        const std::uint8_t hg = s.score ? s.score->left_goals : 0u;
        const std::uint8_t ag = s.score ? s.score->right_goals : 0u;
        const ClassicResultRoute route = fallback_route.value_or(
            hg > ag ? ClassicResultRoute::home_win_scene : ClassicResultRoute::loss_scene);
        bool applied = false;
        if (s.experience && content.data && content.data->experience && content.data->classic_progression) {
            try {
                ClassicCampaignState base = progress_.campaign;
                base.current_stage = cur;
                base.completed = false;
                ClassicLevelCurve level_curve{};
                const auto& raw_thresholds = content.data->classic_progression->levels.thresholds;
                level_curve.thresholds.assign(raw_thresholds.begin() + 1, raw_thresholds.end());
                const auto adv = apply_classic_campaign_match_outcome(
                    base, s.current.field.roster, *s.experience, route,
                    *content.data->experience, level_curve);
                progress_.campaign = adv.state;
                target_stage = adv.state.current_stage;
                applied = true;
                if (adv.campaign_finished) {
                    progress_.campaign.completed = true;
                    if (save_dir) (void)save_to_dir(*save_dir);
                    return false;
                }
            } catch (const std::exception&) {
            }
        }
        if (!applied &&
            (route == ClassicResultRoute::home_win_scene ||
             route == ClassicResultRoute::advance_after_draw)) {
            if (cur >= 33u) {
                progress_.campaign.completed = true;
                if (save_dir) (void)save_to_dir(*save_dir);
                return false;
            }
            target_stage = static_cast<std::uint8_t>(cur + 1u);
            progress_.campaign.current_stage = target_stage;
        }
    }

    if (!apply_classic_frontend_stage_selection(target_stage, content, in_out_state)) {
        return false;
    }
    // Carry persistent campaign player levels & XP forward into the newly launched fixture.
    for (std::size_t slot = 0u; slot < 11u; ++slot) {
        const auto ptype = in_out_state.session.current.field.roster[slot].type;
        if (ptype >= 1u && ptype < 35u &&
            progress_.campaign.player_levels[ptype] > in_out_state.session.current.field.roster[slot].level) {
            in_out_state.session.current.field.roster[slot].level = progress_.campaign.player_levels[ptype];
        }
    }
    if (in_out_state.session.experience) {
        const std::uint8_t act = in_out_state.session.experience->campaign < 3u
            ? in_out_state.session.experience->campaign
            : default_classic_campaign_for_stage(target_stage);
        for (std::size_t i = 0u; i < 10u; ++i) {
            if (progress_.campaign.campaign_xp[act][i] > in_out_state.session.experience->totals[i]) {
                in_out_state.session.experience->totals[i] = progress_.campaign.campaign_xp[act][i];
            }
        }
    }
    open_pre_match_intro(target_stage, diff_id, save_dir);
    return true;
}

inline ClassicCampaignLoopController::IntroView ClassicCampaignLoopController::build_intro_view(
    ClassicLanguage lang, agy::DifficultyProfileId diff_id) const {
    IntroView out{};
    out.active = (phase_ == Phase::pre_match_intro);
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    const std::uint8_t stg0 = progress_.campaign.current_stage < 34u ? progress_.campaign.current_stage : std::uint8_t{33u};
    out.stage_zero_based = stg0;
    out.rival_team_id = static_cast<std::uint8_t>(stg0 + 3u);

    const std::uint8_t act = default_classic_campaign_for_stage(stg0);
    const auto act_lbl = classic_campaign_act_label(act, lang);
    const std::wstring stg_ratio = classic_campaign_rtl_num(static_cast<unsigned>(stg0) + 1u, rtl) +
                                   L"/" + classic_campaign_rtl_num(34u, rtl);
    const std::wstring team_s = classic_campaign_rtl_num(out.rival_team_id, rtl);
    const std::wstring diff_s = ClassicHostOfflineExtras::localized_difficulty_name(diff_id, lang);

    out.header = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"PRE-MATCH RIVAL INTRO",
        L"\u062A\u0642\u062F\u064A\u0645 \u0627\u0644\u062E\u0635\u0645 \u0642\u0628\u0644 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629",
        L"\u8A66\u5408\u524D\u30E9\u30A4\u30D0\u30EB\u7D39\u4ECB"));

    switch (lang) {
    case ClassicLanguage::arabic:
        out.stage_cup_line = L"\u0627\u0644\u0645\u0631\u062D\u0644\u0629 " + stg_ratio + L"  \u00B7  " + std::wstring(act_lbl);
        out.rival_line = L"\u0627\u0644\u0641\u0631\u064A\u0642 \u0627\u0644\u0645\u0646\u0627\u0641\u0633 #" + team_s;
        out.difficulty_line = L"\u0627\u0644\u0635\u0639\u0648\u0628\u0629: " + diff_s;
        out.record_line = L"\u0627\u0644\u0641\u0648\u0632: " + classic_campaign_rtl_num(progress_.total_wins, rtl) +
                          L"  \u00B7  \u0627\u0644\u0645\u0628\u0627\u0631\u064A\u0627\u062A: " + classic_campaign_rtl_num(progress_.campaign.total_matches_played, rtl);
        break;
    case ClassicLanguage::japanese:
        out.stage_cup_line = L"\u30B9\u30C6\u30FC\u30B8 " + stg_ratio + L"  \u00B7  " + std::wstring(act_lbl);
        out.rival_line = L"\u5BFE\u6226\u30C1\u30FC\u30E0 #" + team_s;
        out.difficulty_line = L"\u96E3\u6613\u5EA6: " + diff_s;
        out.record_line = L"\u52DD\u5229: " + std::to_wstring(progress_.total_wins) +
                          L"  \u00B7  \u8A66\u5408\u6570: " + std::to_wstring(progress_.campaign.total_matches_played);
        break;
    case ClassicLanguage::english:
    default:
        out.stage_cup_line = L"Stage " + stg_ratio + L"  \u00B7  " + std::wstring(act_lbl);
        out.rival_line = L"Rival Team #" + team_s;
        out.difficulty_line = L"Difficulty: " + diff_s;
        out.record_line = L"Wins: " + std::to_wstring(progress_.total_wins) +
                          L"  \u00B7  Matches: " + std::to_wstring(progress_.campaign.total_matches_played);
        break;
    }

    switch (diff_id) {
    case agy::DifficultyProfileId::story:
        out.difficulty_effect_hint = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang,
            L"Relaxed Rival Press & Steady Flow",
            L"\u0636\u063A\u0637 \u062E\u0635\u0645 \u0645\u062E\u0641\u0641 \u0648\u0625\u064A\u0642\u0627\u0639 \u0647\u0627\u062F\u0626",
            L"\u76F8\u624B\u5727\u529B\u7DE9\u548C\u30FB\u5B89\u5B9A\u5C55\u958B"));
        break;
    case agy::DifficultyProfileId::hard:
        out.difficulty_effect_hint = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang,
            L"High AI Press & Tight Margins",
            L"\u0636\u063A\u0637 \u0630\u0643\u0627\u0621 \u0639\u0627\u0644\u064D \u0648\u0641\u0648\u0627\u0631\u0642 \u0636\u064A\u0642\u0629",
            L"\u9AD8\u5727AI\u30FB\u63B2\u6226\u30D0\u30E9\u30F3\u30B9"));
        break;
    case agy::DifficultyProfileId::custom:
        out.difficulty_effect_hint = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang,
            L"Custom Mod Tuning Active",
            L"\u0625\u0639\u062F\u0627\u062F\u0627\u062A \u062A\u0639\u062F\u064A\u0644 \u0645\u062E\u0635\u0635\u0629 \u0645\u0641\u0639\u0651\u0644\u0629",
            L"\u30AB\u30B9\u30BF\u30E0MOD\u8ABF\u6574\u6709\u52B9"));
        break;
    case agy::DifficultyProfileId::original:
    default:
        out.difficulty_effect_hint = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang,
            L"Faithful 1990 Balance & AI",
            L"\u062A\u0648\u0627\u0632\u0646 \u0648\u0630\u0643\u0627\u0621 1990 \u0627\u0644\u0623\u0635\u0644\u064A",
            L"1990\u5E74\u539F\u4F5C\u30D0\u30E9\u30F3\u30B9 & AI"));
        break;
    }

    if (!cached_continue_password_.empty()) {
        const auto wpw = classic_story_utf8_to_wide(cached_continue_password_);
        out.password_line = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"Password: ", L"\u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631: ", L"\u30D1\u30B9\u30EF\u30FC\u30C9: ")) +
            (rtl ? (L"\u202A" + wpw + L"\u202C") : wpw);
    }

    out.controls_hint = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"Enter/Z: Kick Off  \u00B7  D: Difficulty  \u00B7  F2: Lang  \u00B7  Esc: Close",
        L"Enter/Z: \u0628\u062F\u0621 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629  \u00B7  D: \u0627\u0644\u0635\u0639\u0648\u0628\u0629  \u00B7  F2: \u0644\u063A\u0629  \u00B7  Esc: \u0625\u063A\u0644\u0627\u0642",
        L"Enter/Z: \u30AD\u30C3\u30AF\u30AA\u30D5  \u00B7  D: \u96E3\u6613\u5EA6  \u00B7  F2: \u8A00\u8A9E  \u00B7  Esc: \u9589\u3058\u308B"));

    out.hero_portrait.visible = true;
    out.hero_portrait.active = true;
    out.hero_portrait.actor_id = 10u;
    out.hero_portrait.portrait_id = "tsubasa";
    out.hero_portrait.expression = "determined";
    out.hero_portrait.team_id = 0u;
    out.hero_portrait.away_kit = false;
    out.hero_portrait.mirror_horizontal = rtl;

    out.rival_portrait.visible = true;
    out.rival_portrait.active = false;
    out.rival_portrait.actor_id = static_cast<std::uint8_t>(1u + (stg0 % 20u));
    out.rival_portrait.portrait_id = "actor_" + std::to_string(static_cast<unsigned>(out.rival_portrait.actor_id));
    out.rival_portrait.expression = "focused";
    out.rival_portrait.team_id = static_cast<std::uint8_t>(out.rival_team_id % classic_team_kit_count);
    out.rival_portrait.away_kit = true;
    out.rival_portrait.mirror_horizontal = !rtl;
    return out;
}

inline ClassicCampaignLoopController::PostMatchView ClassicCampaignLoopController::build_post_match_view(
    const MatchRuntimeState& state,
    const ClassicMatchFlowState& flow,
    ClassicLanguage lang) const {
    PostMatchView out{};
    const bool rtl = is_classic_rtl(lang);
    const auto summary = build_classic_post_match_campaign_summary(state, flow, lang);
    out.can_advance = !summary.campaign_complete && !progress_.campaign.completed;
    out.continue_password_ascii = cached_continue_password_;
    if (!cached_continue_password_.empty()) {
        const auto wpw = classic_story_utf8_to_wide(cached_continue_password_);
        out.continue_password_line = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"CMJPWD01: ", L"\u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631: ", L"\u30D1\u30B9\u30EF\u30FC\u30C9: ")) +
            (rtl ? (L"\u202A" + wpw + L"\u202C") : wpw);
    }
    if (!out.can_advance) {
        out.advance_hint_line = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang,
            L"All 34 Stages Cleared!  \u00B7  Esc: Exit",
            L"\u062A\u0645 \u0625\u0643\u0645\u0627\u0644 \u0627\u0644\u0645\u0631\u0627\u062D\u0644 \u0627\u0644\u0640\u202A34\u202C!  \u00B7  Esc: \u062E\u0631\u0648\u062C",
            L"\u516834\u30B9\u30C6\u30FC\u30B8\u5236\u8987\uFF01  \u00B7  Esc: \u7D42\u4E86"));
    } else if (summary.stage_advanced) {
        const auto next_num = classic_campaign_rtl_num(static_cast<unsigned>(summary.next_stage_zero_based) + 1u, rtl);
        switch (lang) {
        case ClassicLanguage::arabic:
            out.advance_hint_line = L"Enter/Z/N: \u0627\u0644\u0627\u0646\u062A\u0642\u0627\u0644 \u0625\u0644\u0649 \u0627\u0644\u0645\u0631\u062D\u0644\u0629 " + next_num + L"  \u00B7  P: \u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631";
            break;
        case ClassicLanguage::japanese:
            out.advance_hint_line = L"Enter/Z/N: \u30B9\u30C6\u30FC\u30B8 " + next_num + L" \u3078\u9032\u3080  \u00B7  P: \u30D1\u30B9\u30EF\u30FC\u30C9";
            break;
        case ClassicLanguage::english:
        default:
            out.advance_hint_line = L"Enter/Z/N: Advance to Stage " + next_num + L"  \u00B7  P: Password";
            break;
        }
    } else {
        const auto cur_num = classic_campaign_rtl_num(static_cast<unsigned>(summary.stage_zero_based) + 1u, rtl);
        switch (lang) {
        case ClassicLanguage::arabic:
            out.advance_hint_line = L"Enter/Z/N: \u0625\u0639\u0627\u062F\u0629 \u0627\u0644\u0645\u0631\u062D\u0644\u0629 " + cur_num + L"  \u00B7  P: \u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631";
            break;
        case ClassicLanguage::japanese:
            out.advance_hint_line = L"Enter/Z/N: \u30B9\u30C6\u30FC\u30B8 " + cur_num + L" \u306B\u518D\u6311\u6226  \u00B7  P: \u30D1\u30B9\u30EF\u30FC\u30C9";
            break;
        case ClassicLanguage::english:
        default:
            out.advance_hint_line = L"Enter/Z/N: Retry Stage " + cur_num + L"  \u00B7  P: Password";
            break;
        }
    }
    return out;
}

inline ClassicPasswordOverlayView classic_build_password_overlay_view(
    const ClassicOriginalPasswordContent* pwd_content,
    std::optional<std::string_view> current_password_ascii,
    const ClassicOriginalPasswordSymbols* direct_symbols,
    bool direct_touched,
    std::string_view raw_input_ascii,
    std::size_t active_caret,
    bool explicit_apply_error,
    std::optional<std::uint8_t> resumed_stage0,
    ClassicLanguage lang) {
    static constexpr std::string_view kAlphabet =
        "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+/";
    ClassicPasswordOverlayView out{};
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    out.has_provider = pwd_content != nullptr;
    out.title = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"ORIGINAL NES PASSWORD (18 SYMBOLS)",
        L"\u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631 \u0627\u0644\u0623\u0635\u0644\u064A\u0629 (\u202A18\u202C \u0631\u0645\u0632\u0627\u064B)",
        L"\u30AA\u30EA\u30B8\u30CA\u30EB\u7248\u30D1\u30B9\u30EF\u30FC\u30C9 (18\u6587\u5B57)"));
    out.current_header = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"Current Campaign Password:",
        L"\u0643\u0644\u0645\u0629 \u0645\u0631\u0648\u0631 \u0627\u0644\u0628\u0637\u0648\u0644\u0629 \u0627\u0644\u062D\u0627\u0644\u064A\u0629:",
        L"\u73FE\u5728\u306E\u30B7\u30CA\u30EA\u30AA\u30D1\u30B9\u30EF\u30FC\u30C9:"));
    if (current_password_ascii && !current_password_ascii->empty()) {
        const auto wpw = classic_story_utf8_to_wide(*current_password_ascii);
        out.current_password_line = rtl ? (L"\u202A" + wpw + L"\u202C") : wpw;
    }
    out.missing_provider_hint = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"Supply --password-provider CMJPWD01 to encode/decode 18-symbol passwords.",
        L"\u0623\u0636\u0641 \u0645\u0644\u0641 \u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631 \u0644\u062A\u0641\u0639\u064A\u0644 \u0643\u0644\u0645\u0627\u062A \u0627\u0644\u0645\u0631\u0648\u0631 \u0627\u0644\u0623\u0635\u0644\u064A\u0629.",
        L"18\u6587\u5B57\u30D1\u30B9\u30EF\u30FC\u30C9\u3092\u5229\u7528\u3059\u308B\u306B\u306F CMJPWD01 \u3092\u6307\u5B9A\u3057\u3066\u304F\u3060\u3055\u3044\u3002"));
    out.entry_header = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"18-Symbol Password Slot Strip:",
        L"\u0634\u0631\u064A\u0637 \u062E\u0627\u0646\u0627\u062A \u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631 (\u202A18\u202C):",
        L"18\u6587\u5B57\u30D1\u30B9\u30EF\u30FC\u30C9\u30B9\u30ED\u30C3\u30C8:"));

    std::vector<std::uint8_t> parsed;
    bool syntax_ok = true;
    if (direct_symbols != nullptr) {
        parsed.assign(direct_symbols->begin(), direct_symbols->end());
    } else {
        syntax_ok = classic_parse_password_input_partial(raw_input_ascii, parsed);
    }

    const std::size_t clamped_caret = active_caret < 18u ? active_caret : 17u;
    out.active_slot = clamped_caret;
    out.filled_count = std::min<std::size_t>(parsed.size(), 18u);

    for (std::size_t i = 0u; i < 18u; ++i) {
        auto& cell = out.slots[i];
        cell.index = static_cast<std::uint8_t>(i);
        cell.active = (i == clamped_caret);
        if (i < out.filled_count) {
            const std::uint8_t sym = static_cast<std::uint8_t>(parsed[i] & 63u);
            cell.occupied = true;
            cell.symbol_id = sym;
            cell.glyph.assign(1u, static_cast<wchar_t>(kAlphabet[sym]));
            const std::wstring d1(1u, static_cast<wchar_t>(L'0' + (sym / 10u) % 10u));
            const std::wstring d2(1u, static_cast<wchar_t>(L'0' + (sym % 10u)));
            cell.code_text = d1 + d2;
        } else {
            cell.occupied = false;
            cell.symbol_id = 0u;
            cell.glyph = L"\u00B7";
            cell.code_text = L"--";
        }
    }

    const std::wstring cnt_raw = std::to_wstring(out.filled_count) + L"/18";
    out.counter_badge = rtl ? (L"\u202A" + cnt_raw + L"\u202C") : cnt_raw;

    const auto fmt_stage_cup = [&](std::uint8_t stage0) -> std::wstring {
        const auto act = default_classic_campaign_for_stage(stage0);
        const auto act_lbl = classic_campaign_act_label(act, lang);
        const auto stg_ratio = classic_campaign_rtl_num(static_cast<unsigned>(stage0) + 1u, rtl) +
                               (rtl ? L"\u202A/34\u202C" : L"/34");
        switch (lang) {
        case ClassicLanguage::arabic:
            return L"\u0627\u0644\u0645\u0631\u062D\u0644\u0629 " + stg_ratio + L" \u00B7 " + std::wstring(act_lbl);
        case ClassicLanguage::japanese:
            return L"\u30B9\u30C6\u30FC\u30B8 " + stg_ratio + L" \u00B7 " + std::wstring(act_lbl);
        case ClassicLanguage::english:
        default:
            return L"Stage " + stg_ratio + L" \u00B7 " + std::wstring(act_lbl);
        }
    };

    const bool can_decode_now =
        syntax_ok && out.filled_count == 18u && pwd_content != nullptr &&
        (direct_symbols == nullptr || direct_touched);

    if (!syntax_ok) {
        out.validity = ClassicPasswordValidityKind::invalid;
        out.status_badge = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"INVALID", L"\u063A\u064A\u0631 \u0635\u0627\u0644\u062D\u0629", L"\u7121\u52B9"));
        out.status_detail = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang,
            L"Unsupported symbol. Use 18 symbols (0-9 A-Z a-z + / or 00..63).",
            L"\u0631\u0645\u0632 \u063A\u064A\u0631 \u0645\u062F\u0639\u0648\u0645. \u0627\u0633\u062A\u062E\u062F\u0645 \u202A18\u202C \u0631\u0645\u0632\u0627\u064B \u0635\u0627\u0644\u062D\u0627\u064B.",
            L"\u7121\u52B9\u306A\u6587\u5B57\u3067\u3059\u30020-9 A-Z a-z + / \u307E\u305F\u306F 00..63 \u309218\u6587\u5B57\u5165\u529B\u3057\u3066\u304F\u3060\u3055\u3044\u3002"));
    } else if (can_decode_now) {
        std::optional<ClassicOriginalPasswordDecoded> decoded;
        try {
            decoded = decode_classic_original_password(parsed, *pwd_content);
        } catch (const std::exception&) {
            decoded.reset();
        }
        if (decoded && decoded->stage26 < 34u) {
            out.validity = ClassicPasswordValidityKind::valid;
            out.status_badge = std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang, L"VALID", L"\u0635\u0627\u0644\u062D\u0629", L"\u6709\u52B9"));
            out.status_detail = fmt_stage_cup(decoded->stage26) + L" \u00B7 " +
                std::wstring(ClassicHostOfflineExtras::extras_pick(
                    lang,
                    L"Ready to resume campaign (Enter / A).",
                    L"\u062C\u0627\u0647\u0632\u0629 \u0644\u0627\u0633\u062A\u0626\u0646\u0627\u0641 \u0627\u0644\u0628\u0637\u0648\u0644\u0629.",
                    L"\u30B7\u30CA\u30EA\u30AA\u518D\u958B\u6E96\u5099\u5B8C\u4E86 (Enter / A)\u3002"));
        } else {
            out.validity = ClassicPasswordValidityKind::invalid;
            out.status_badge = std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang, L"INVALID", L"\u063A\u064A\u0631 \u0635\u0627\u0644\u062D\u0629", L"\u7121\u52B9"));
            out.status_detail = std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang,
                L"Checksum mismatch. Current campaign state remains unchanged.",
                L"\u062E\u0637\u0623 \u0641\u064A \u0627\u0644\u062A\u062D\u0642\u0642 \u0645\u0646 \u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631. \u062A\u0628\u0642\u0649 \u0627\u0644\u0628\u0637\u0648\u0644\u0629 \u062F\u0648\u0646 \u062A\u063A\u064A\u064A\u0631.",
                L"\u30C1\u30A7\u30C3\u30AF\u30B5\u30E0\u4E0D\u4E00\u81F4\u3002\u73FE\u5728\u306E\u9032\u884C\u72B6\u6CC1\u306F\u7DAD\u6301\u3055\u308C\u307E\u3059\u3002"));
        }
    } else if (explicit_apply_error) {
        out.validity = ClassicPasswordValidityKind::invalid;
        out.status_badge = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"INVALID", L"\u063A\u064A\u0631 \u0635\u0627\u0644\u062D\u0629", L"\u7121\u52B9"));
        out.status_detail = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang,
            L"Enter all 18 valid symbols or load CMJPWD01 before applying.",
            L"\u0623\u062F\u062E\u0644 \u202A18\u202C \u0631\u0645\u0632\u0627\u064B \u0635\u0627\u0644\u062D\u0627\u064B \u0642\u0628\u0644 \u0627\u0644\u062A\u0623\u0643\u064A\u062F.",
            L"18\u6587\u5B57\u3059\u3079\u3066\u5165\u529B\u3059\u308B\u304B CMJPWD01 \u3092\u8AAD\u307F\u8FBC\u3093\u3067\u304F\u3060\u3055\u3044\u3002"));
    } else if (resumed_stage0 && *resumed_stage0 < 34u) {
        out.validity = ClassicPasswordValidityKind::valid;
        out.status_badge = std::wstring(ClassicHostOfflineExtras::extras_pick(
            lang, L"RESUMED", L"\u062A\u0645 \u0627\u0644\u0627\u0633\u062A\u0626\u0646\u0627\u0641", L"\u518D\u958B\u6E08\u307F"));
        out.status_detail = fmt_stage_cup(*resumed_stage0);
    } else {
        out.validity = ClassicPasswordValidityKind::neutral;
        out.status_badge = pwd_content != nullptr
            ? std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang, L"READY", L"\u062C\u0627\u0647\u0632", L"\u5165\u529B\u5F85\u3061"))
            : std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang, L"NEUTRAL", L"\u0645\u062D\u0627\u064A\u062F", L"\u672A\u8A2D\u5B9A"));
        out.status_detail = pwd_content != nullptr
            ? std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang,
                L"Enter 18 symbols or step slots with D-Pad / Arrows to decode Stage & Cup.",
                L"\u0623\u062F\u062E\u0644 \u202A18\u202C \u0631\u0645\u0632\u0627\u064B \u0623\u0648 \u062A\u0646\u0642\u0651\u0644 \u0628\u0627\u0644\u0623\u0633\u0647\u0645 \u0644\u0641\u0643 \u062A\u0634\u0641\u064A\u0631 \u0627\u0644\u0645\u0631\u062D\u0644\u0629 \u0648\u0627\u0644\u0628\u0637\u0648\u0644\u0629.",
                L"18\u6587\u5B57\u3092\u5165\u529B\u307E\u305F\u306F\u5341\u5B57\u30AD\u30FC\u3067\u9078\u629E\u3059\u308B\u3068\u30B9\u30C6\u30FC\u30B8\u3068\u5927\u4F1A\u3092\u5224\u5B9A\u3057\u307E\u3059\u3002"))
            : std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang,
                L"Slot grid active (no CMJPWD01 provider loaded for checksum decode).",
                L"\u0634\u0628\u0643\u0629 \u0627\u0644\u062E\u0627\u0646\u0627\u062A \u0646\u0634\u0637\u0629 (\u0644\u0645 \u064A\u062A\u0645 \u062A\u062D\u0645\u064A\u0644 \u0645\u0644\u0641 \u0627\u0644\u062A\u062D\u0642\u0642).",
                L"\u30B9\u30ED\u30C3\u30C8\u8868\u793A\u4E2D\uFF08CMJPWD01 \u672A\u6307\u5B9A\u306E\u305F\u3081\u5224\u5B9A\u4FDD\u7559\uFF09\u3002"));
    }

    out.gamepad_hint = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"D-Pad \u2190/\u2192 Slot \u00B7 \u2191/\u2193 Symbol (00-63) \u00B7 A Apply \u00B7 B/X Close",
        L"\u0627\u0644\u0623\u0633\u0647\u0645 \u2190/\u2192 \u0627\u0644\u062E\u0627\u0646\u0629 \u00B7 \u2191/\u2193 \u0627\u0644\u0631\u0645\u0632 (\u202A00-63\u202C) \u00B7 \u062A\u0623\u0643\u064A\u062F \u00B7 \u0625\u063A\u0644\u0627\u0642",
        L"\u5341\u5B57 \u2190/\u2192 \u6841 \u00B7 \u2191/\u2193 \u6587\u5B57 (00-63) \u00B7 A \u6C7A\u5B9A \u00B7 B/X \u9589\u3058\u308B"));
    out.keyboard_hint = std::wstring(ClassicHostOfflineExtras::extras_pick(
        lang,
        L"Type 0-9 A-Z a-z + / \u00B7 Backspace Edit \u00B7 Ctrl+C/V Copy/Paste \u00B7 Enter Apply \u00B7 Esc Close",
        L"\u0627\u0643\u062A\u0628 \u202A18\u202C \u0631\u0645\u0632\u0627\u064B \u00B7 \u062D\u0630\u0641 \u00B7 \u0646\u0633\u062E/\u0644\u0635\u0642 \u00B7 \u0625\u062F\u062E\u0627\u0644 \u062A\u0623\u0643\u064A\u062F \u00B7 Esc \u0625\u063A\u0644\u0627\u0642",
        L"0-9 A-Z a-z + / \u5165\u529B \u00B7 Backspace \u00B7 Ctrl+C/V \u00B7 Enter \u6C7A\u5B9A \u00B7 Esc \u9589\u3058\u308B"));
    return out;
}

enum class ClassicStoryActionInput : std::uint8_t {
    confirm = 0u,
    skip_scene = 1u,
    skip_all = 2u,
    toggle_auto = 3u,
    cycle_speed = 4u,
    choice_prev = 5u,
    choice_next = 6u
};

inline bool dispatch_classic_story_input(
    ClassicHostStoryController& story,
    ClassicHostOfflineExtras& extras,
    ClassicAudioMixer& mixer,
    ClassicHostAudioEngine* host_audio,
    ClassicStoryActionInput action,
    ClassicLanguage lang) {
    switch (action) {
    case ClassicStoryActionInput::toggle_auto:
        story.toggle_auto_next();
        if (story.active() || extras.preview_story_cutscene()) {
            extras.notify_story_auto_toggled(story.auto_next(), lang);
        }
        ClassicAudioEventRouter::play_menu_cursor(mixer, host_audio);
        return true;
    case ClassicStoryActionInput::cycle_speed:
        if (!story.active()) {
            return false;
        }
        story.cycle_speed_mode();
        extras.notify_story_speed_changed(story.speed_mode(), lang);
        ClassicAudioEventRouter::play_menu_cursor(mixer, host_audio);
        return true;
    case ClassicStoryActionInput::confirm:
        if (!story.active()) {
            return false;
        }
        story.confirm();
        ClassicAudioEventRouter::play_menu_confirm(mixer, host_audio);
        return true;
    case ClassicStoryActionInput::skip_scene:
        if (!story.active()) {
            return false;
        }
        (void)story.skip_scene();
        ClassicAudioEventRouter::play_menu_cancel(mixer, host_audio);
        return true;
    case ClassicStoryActionInput::skip_all:
        if (!story.active()) {
            return false;
        }
        (void)story.skip_all();
        ClassicAudioEventRouter::play_menu_cancel(mixer, host_audio);
        return true;
    case ClassicStoryActionInput::choice_prev:
        if (!story.active()) {
            return false;
        }
        story.move_choice(-1);
        ClassicAudioEventRouter::play_menu_cursor(mixer, host_audio);
        return true;
    case ClassicStoryActionInput::choice_next:
        if (!story.active()) {
            return false;
        }
        story.move_choice(1);
        ClassicAudioEventRouter::play_menu_cursor(mixer, host_audio);
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Campaign 34-Stage Fixtures & Deterministic --campaign-self-check Report
// ---------------------------------------------------------------------------

struct ClassicCampaignStageMeta {
    std::uint8_t stage_zero_based = 0u;
    std::uint8_t stage_one_based = 1u;
    std::uint8_t campaign_act = 0u;
    std::uint8_t cup_index = 0u;
    std::uint8_t opponent_team_id = 3u;
    std::uint8_t home_captain_player_type = 1u;
    std::uint8_t home_keeper_player_type = 2u;
    std::uint8_t home_keeper_slot = 0u;
    std::uint8_t away_keeper_slot = 11u;
    std::uint8_t captain_slot = 10u;
    std::uint8_t halftime_commentary_id = 71u;
    const char* home_team_en = "";
    const char* home_team_ar = "";
    const char* home_team_ja = "";
    const char* opponent_team_en = "";
    const char* opponent_team_ar = "";
    const char* opponent_team_ja = "";
};

inline ClassicCampaignStageMeta classic_campaign_stage_meta(std::uint8_t stage0) {
    if (stage0 >= 34u) {
        throw std::invalid_argument("Classic campaign stage must be in 0..33");
    }
    struct RivalRow {
        const char* en;
        const char* ar;
        const char* ja;
    };
    static constexpr RivalRow kRivals[34] = {
        {"Fluminense", "\xD9\x81\xD9\x84\xD9\x88\xD9\x85\xD9\x8A\xD9\x86\xD9\x8A\xD9\x86\xD8\xB3\xD9\x8A", "\xE3\x83\x95\xE3\x83\xAB\xE3\x83\x9F\xE3\x83\x8D\xE3\x83\xB3\xE3\x82\xBB"},
        {"Corinthians", "\xD9\x83\xD9\x88\xD8\xB1\xD9\x8A\xD9\x86\xD8\xAB\xD9\x8A\xD8\xA7\xD9\x86\xD8\xB2", "\xE3\x82\xB3\xE3\x83\xAA\xE3\x83\xB3\xE3\x83\x81\xE3\x83\xA3\xE3\x83\xB3\xE3\x82\xB9"},
        {"Gremio", "\xD8\xBA\xD8\xB1\xD9\x8A\xD9\x85\xD9\x8A\xD9\x88", "\xE3\x82\xB0\xE3\x83\xAC\xE3\x83\x9F\xE3\x82\xAA"},
        {"Palmeiras", "\xD8\xA8\xD8\xA7\xD9\x84\xD9\x85\xD9\x8A\xD8\xB1\xD8\xA7\xD8\xB3", "\xE3\x83\x91\xE3\x83\xAB\xE3\x83\xA1\xE3\x82\xA4\xE3\x83\xA9\xE3\x82\xB9"},
        {"Santos", "\xD8\xB3\xD8\xA7\xD9\x86\xD8\xAA\xD9\x88\xD8\xB3", "\xE3\x82\xB5\xE3\x83\xB3\xE3\x83\x88\xE3\x82\xB9"},
        {"Flamengo", "\xD9\x81\xD9\x84\xD8\xA7\xD9\x85\xD9\x8A\xD9\x86\xD8\xBA\xD9\x88", "\xE3\x83\x95\xE3\x83\xA9\xE3\x83\xA1\xE3\x83\xB3\xE3\x82\xB4"},
        {"Kunimi High", "\xD8\xAB\xD8\xA7\xD9\x86\xD9\x88\xD9\x8A\xD8\xA9 \xD9\x83\xD9\x88\xD9\x86\xD9\x8A\xD9\x85\xD9\x8A", "\xE5\x9B\xBD\xE8\xA6\x8B\xE5\xAD\xA6\xE9\x99\xA2"},
        {"Akita Shoko", "\xD8\xA3\xD9\x83\xD9\x8A\xD8\xAA\xD8\xA7 \xD8\xB4\xD9\x88\xD9\x83\xD9\x88", "\xE7\xA7\x8B\xE7\x94\xB0\xE5\x95\x86\xE5\xB7\xA5"},
        {"Tatsunami High", "\xD8\xAA\xD8\xA7\xD8\xAA\xD8\xB3\xD9\x88\xD9\x86\xD8\xA7\xD9\x85\xD9\x8A", "\xE7\xAB\x8B\xE6\xB5\xAA\xE9\xAB\x98\xE6\xA0\xA1"},
        {"Musashi High", "\xD9\x85\xD9\x88\xD8\xB3\xD8\xA7\xD8\xB4\xD9\x8A", "\xE6\xAD\xA6\xE8\x94\xB5\xE9\xAB\x98\xE6\xA0\xA1"},
        {"Furano High", "\xD9\x81\xD9\x88\xD8\xB1\xD8\xA7\xD9\x86\xD9\x88", "\xE3\x81\xB5\xE3\x82\x89\xE3\x81\xAE\xE9\xAB\x98\xE6\xA0\xA1"},
        {"Toho Academy", "\xD8\xA3\xD9\x83\xD8\xA7\xD8\xAF\xD9\x8A\xD9\x85\xD9\x8A\xD8\xA9 \xD8\xAA\xD9\x88\xD9\x87\xD9\x88", "\xE6\x9D\xB1\xE9\x82\xA6\xE5\xAD\xA6\xE5\x9C\x92"},
        {"Azumaichi High", "\xD8\xA3\xD8\xB2\xD9\x88\xD9\x85\xD8\xA7\xD8\xA5\xD9\x8A\xD8\xAA\xD8\xB4\xD9\x8A", "\xE6\x9D\xB1\xE4\xB8\x80\xE9\xAB\x98\xE6\xA0\xA1"},
        {"Vasco Youth", "\xD9\x81\xD8\xA7\xD8\xB3\xD9\x83\xD9\x88 \xD9\x84\xD9\x84\xD8\xB4\xD8\xA8\xD8\xA7\xD8\xA8", "\xE3\x83\x90\xE3\x82\xB9\xE3\x82\xB3\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Roma Youth", "\xD8\xB1\xD9\x88\xD9\x85\xD8\xA7 \xD9\x84\xD9\x84\xD8\xB4\xD8\xA8\xD8\xA7\xD8\xA8", "\xE3\x83\xAD\xE3\x83\xBC\xE3\x83\x9E\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Uruguay Warmup", "\xD8\xA3\xD9\x88\xD8\xB1\xD9\x88\xD8\xBA\xD9\x88\xD8\xA7\xD9\x8A \xD8\xA7\xD9\x84\xD9\x88\xD8\xAF\xD9\x8A", "\xE3\x82\xA6\xE3\x83\xAB\xE3\x82\xB0\xE3\x82\xA2\xE3\x82\xA4\xE8\xA6\xAA\xE5\x96\x84"},
        {"Hamburg SV", "\xD9\x87\xD8\xA7\xD9\x85\xD8\xA8\xD9\x88\xD8\xB1\xD8\xBA", "\xE3\x83\x8F\xE3\x83\xB3\xE3\x83\x96\xE3\x83\xAB\xE3\x82\xB0SV"},
        {"Japan Red Select", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA7\xD9\x84\xD9\x8A\xD8\xA7\xD8\xA8\xD8\xA7\xD9\x86 \xD8\xA7\xD9\x84\xD8\xB1\xD8\xAF\xD9\x8A\xD9\x81", "\xE5\x85\xA8\xE6\x97\xA5\xE6\x9C\xAC\xE9\x81\xB8\xE6\x8A\x9C"},
        {"Nankatsu High", "\xD9\x85\xD8\xAF\xD8\xB1\xD8\xB3\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x85\xD8\xAC\xD8\xAF", "\xE5\x8D\x97\xE8\x91\x9B\xE9\xAB\x98\xE6\xA0\xA1"},
        {"Syria Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xB3\xD9\x88\xD8\xB1\xD9\x8A\xD8\xA7", "\xE3\x82\xB7\xE3\x83\xAA\xE3\x82\xA2\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"China Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA7\xD9\x84\xD8\xB5\xD9\x8A\xD9\x86", "\xE4\xB8\xAD\xE5\x9B\xBD\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Iran Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA5\xD9\x8A\xD8\xB1\xD8\xA7\xD9\x86", "\xE3\x82\xA4\xE3\x83\xA9\xE3\x83\xB3\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"North Korea Youth", "\xD9\x83\xD9\x88\xD8\xB1\xD9\x8A\xD8\xA7 \xD8\xA7\xD9\x84\xD8\xB4\xD9\x85\xD8\xA7\xD9\x84\xD9\x8A\xD8\xA9", "\xE6\x9C\x9D\xE9\xAE\xAE\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Saudi Arabia Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA7\xD9\x84\xD8\xB3\xD8\xB9\xD9\x88\xD8\xAF\xD9\x8A\xD8\xA9", "\xE3\x82\xB5\xE3\x82\xA6\xE3\x82\xB8\xE3\x82\xA2\xE3\x83\xA9\xE3\x83\x93\xE3\x82\xA2"},
        {"South Korea Youth", "\xD9\x83\xD9\x88\xD8\xB1\xD9\x8A\xD8\xA7 \xD8\xA7\xD9\x84\xD8\xAC\xD9\x86\xD9\x88\xD8\xA8\xD9\x8A\xD8\xA9", "\xE9\x9F\x93\xE5\x9B\xBD\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Poland Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA8\xD9\x88\xD9\x84\xD9\x86\xD8\xAF\xD8\xA7", "\xE3\x83\x9D\xE3\x83\xBC\xE3\x83\xA9\xE3\x83\xB3\xE3\x83\x89\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"England Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA5\xD9\x86\xD8\xAC\xD9\x84\xD8\xAA\xD8\xB1\xD8\xA7", "\xE3\x82\xA4\xE3\x83\xB3\xE3\x82\xB0\xE3\x83\xA9\xE3\x83\xB3\xE3\x83\x89\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Soviet Youth", "\xD8\xA7\xD9\x84\xD8\xA7\xD8\xAA\xD8\xAD\xD8\xA7\xD8\xAF \xD8\xA7\xD9\x84\xD8\xB3\xD9\x88\xD9\x81\xD9\x8A\xD8\xAA\xD9\x8A", "\xE3\x82\xBD\xE3\x83\x93\xE3\x82\xA8\xE3\x83\x88\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"France Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD9\x81\xD8\xB1\xD9\x86\xD8\xB3\xD8\xA7", "\xE3\x83\x95\xE3\x83\xA9\xE3\x83\xB3\xE3\x82\xB9\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Netherlands Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD9\x87\xD9\x88\xD9\x84\xD9\x86\xD8\xAF\xD8\xA7", "\xE3\x82\xAA\xE3\x83\xA9\xE3\x83\xB3\xE3\x83\x80\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Argentina Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA7\xD9\x84\xD8\xA3\xD8\xB1\xD8\xAC\xD9\x86\xD8\xAA\xD9\x8A\xD9\x86", "\xE3\x82\xA2\xE3\x83\xAB\xE3\x82\xBC\xE3\x83\xB3\xE3\x83\x81\xE3\x83\xB3\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Italy Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA5\xD9\x8A\xD8\xB7\xD8\xA7\xD9\x84\xD9\x8A\xD8\xA7", "\xE3\x82\xA4\xE3\x82\xBF\xE3\x83\xAA\xE3\x82\xA2\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"West Germany Youth", "\xD8\xA3\xD9\x84\xD9\x85\xD8\xA7\xD9\x86\xD9\x8A\xD8\xA7 \xD8\xA7\xD9\x84\xD8\xBA\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9", "\xE8\xA5\xBF\xE3\x83\x89\xE3\x82\xA4\xE3\x83\x84\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Brazil Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA7\xD9\x84\xD8\xA8\xD8\xB1\xD8\xA7\xD8\xB2\xD9\x8A\xD9\x84", "\xE3\x83\x96\xE3\x83\xA9\xE3\x82\xB8\xE3\x83\xAB\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"}
    };

    ClassicCampaignStageMeta out{};
    out.stage_zero_based = stage0;
    out.stage_one_based = static_cast<std::uint8_t>(stage0 + 1u);
    out.campaign_act = default_classic_campaign_for_stage(stage0);
    out.cup_index = classic_campaign_cup_index(stage0);
    out.opponent_team_id = static_cast<std::uint8_t>(stage0 + 3u);
    out.home_captain_player_type = 1u;
    out.home_keeper_player_type = (stage0 <= 5u) ? std::uint8_t{11u} : std::uint8_t{4u};
    out.home_keeper_slot = 0u;
    out.away_keeper_slot = 11u;
    out.captain_slot = 10u;
    out.halftime_commentary_id = classic_halftime_commentary_id(stage0);

    if (stage0 <= 5u) {
        out.home_team_en = "Sao Paulo";
        out.home_team_ar = "\xD8\xB3\xD8\xA7\xD9\x88 \xD8\xA8\xD8\xA7\xD9\x88\xD9\x84\xD9\x88";
        out.home_team_ja = "\xE3\x82\xB5\xE3\x83\xB3\xE3\x83\x91\xE3\x82\xA6\xE3\x83\xAD";
    } else if (stage0 <= 12u) {
        out.home_team_en = "Nankatsu High";
        out.home_team_ar = "\xD9\x85\xD8\xAF\xD8\xB1\xD8\xB3\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x85\xD8\xAC\xD8\xAF";
        out.home_team_ja = "\xE5\x8D\x97\xE8\x91\x9B\xE9\xAB\x98\xE6\xA0\xA1";
    } else {
        out.home_team_en = "Japan Youth";
        out.home_team_ar = "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA7\xD9\x84\xD9\x8A\xD8\xA7\xD8\xA8\xD8\xA7\xD9\x86";
        out.home_team_ja = "\xE5\x85\xA8\xE6\x97\xA5\xE6\x9C\xAC\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9";
    }
    const auto& r = kRivals[stage0];
    out.opponent_team_en = r.en;
    out.opponent_team_ar = r.ar;
    out.opponent_team_ja = r.ja;
    return out;
}

struct ClassicCampaignSelfCheckReport {
    bool all_checks_passed = false;
    bool fixture_provider_loaded = false;
    std::size_t stage_count = 34u;
    std::size_t covered_stage_count = 0u;
    std::size_t localized_en_count = 0u;
    std::size_t localized_ar_count = 0u;
    std::size_t localized_ja_count = 0u;
    std::size_t fixture_selected_stage_count = 0u;
    std::uint64_t campaign_digest = 0u;
    ClassicCampaignStageMeta stages[34]{};
};

inline std::uint64_t classic_campaign_fnv_step(std::uint64_t h, const char* cstr) noexcept {
    if (cstr) {
        for (const char* p = cstr; *p != '\0'; ++p) {
            h ^= static_cast<std::uint64_t>(static_cast<unsigned char>(*p));
            h *= 1099511628211ULL;
        }
    }
    h ^= 0xffULL;
    h *= 1099511628211ULL;
    return h;
}

inline std::uint64_t classic_campaign_fnv_u64(std::uint64_t h, std::uint64_t v) noexcept {
    for (int b = 0; b < 8; ++b) {
        h ^= static_cast<std::uint64_t>((v >> (b * 8)) & 0xffULL);
        h *= 1099511628211ULL;
    }
    return h;
}

inline ClassicCampaignSelfCheckReport run_classic_campaign_self_check(
    const MatchContent& content,
    const ClassicNameBankOverride* custom_names = nullptr) {
    ClassicCampaignSelfCheckReport report{};
    report.stage_count = 34u;
    report.fixture_provider_loaded =
        content.data.has_value() && has_classic_fixture_selection_providers(*content.data);

    std::uint64_t h = 14695981039346656037ULL;
    h = classic_campaign_fnv_step(h, "captain.classic.campaign_self_check.v1");
    h = classic_campaign_fnv_u64(h, report.fixture_provider_loaded ? 1ULL : 0ULL);

    for (std::uint8_t s0 = 0u; s0 < 34u; ++s0) {
        const auto meta = classic_campaign_stage_meta(s0);
        const auto story_sum = classic_stage_story_summary(s0);

        const bool act_ok =
            !classic_campaign_act_label(meta.campaign_act, ClassicLanguage::english).empty() &&
            !classic_campaign_act_label(meta.campaign_act, ClassicLanguage::arabic).empty() &&
            !classic_campaign_act_label(meta.campaign_act, ClassicLanguage::japanese).empty();
        const bool cup_ok =
            !classic_campaign_cup_label(meta.cup_index, ClassicLanguage::english).empty() &&
            !classic_campaign_cup_label(meta.cup_index, ClassicLanguage::arabic).empty() &&
            !classic_campaign_cup_label(meta.cup_index, ClassicLanguage::japanese).empty();
        const bool captain_ok =
            !classic_player_type_name(meta.home_captain_player_type, ClassicLanguage::english, custom_names).empty() &&
            !classic_player_type_name(meta.home_captain_player_type, ClassicLanguage::arabic, custom_names).empty() &&
            !classic_player_type_name(meta.home_captain_player_type, ClassicLanguage::japanese, custom_names).empty();
        const bool keeper_ok =
            !classic_player_type_name(meta.home_keeper_player_type, ClassicLanguage::english, custom_names).empty() &&
            !classic_player_type_name(meta.home_keeper_player_type, ClassicLanguage::arabic, custom_names).empty() &&
            !classic_player_type_name(meta.home_keeper_player_type, ClassicLanguage::japanese, custom_names).empty();

        const bool en_ok = meta.home_team_en[0] != '\0' && meta.opponent_team_en[0] != '\0' && act_ok && cup_ok && captain_ok && keeper_ok;
        const bool ar_ok = meta.home_team_ar[0] != '\0' && meta.opponent_team_ar[0] != '\0' && act_ok && cup_ok && captain_ok && keeper_ok;
        const bool ja_ok = meta.home_team_ja[0] != '\0' && meta.opponent_team_ja[0] != '\0' && act_ok && cup_ok && captain_ok && keeper_ok;
        if (en_ok) ++report.localized_en_count;
        if (ar_ok) ++report.localized_ar_count;
        if (ja_ok) ++report.localized_ja_count;

        bool fixture_ok = true;
        if (report.fixture_provider_loaded) {
            try {
                (void)select_classic_fixture_content(*content.data, s0);
                ++report.fixture_selected_stage_count;
            } catch (const std::exception&) {
                fixture_ok = false;
            }
        }
        if (en_ok && ar_ok && ja_ok && fixture_ok && !story_sum.default_scene_id.empty()) {
            ++report.covered_stage_count;
        }

        h = classic_campaign_fnv_u64(h, meta.stage_one_based);
        h = classic_campaign_fnv_u64(h, meta.campaign_act);
        h = classic_campaign_fnv_u64(h, meta.cup_index);
        h = classic_campaign_fnv_u64(h, meta.opponent_team_id);
        h = classic_campaign_fnv_u64(h, meta.home_captain_player_type);
        h = classic_campaign_fnv_u64(h, meta.home_keeper_player_type);
        h = classic_campaign_fnv_u64(h, meta.home_keeper_slot);
        h = classic_campaign_fnv_u64(h, meta.away_keeper_slot);
        h = classic_campaign_fnv_u64(h, meta.halftime_commentary_id);
        h = classic_campaign_fnv_step(h, meta.home_team_en);
        h = classic_campaign_fnv_step(h, meta.home_team_ar);
        h = classic_campaign_fnv_step(h, meta.home_team_ja);
        h = classic_campaign_fnv_step(h, meta.opponent_team_en);
        h = classic_campaign_fnv_step(h, meta.opponent_team_ar);
        h = classic_campaign_fnv_step(h, meta.opponent_team_ja);
        h = classic_campaign_fnv_step(h, story_sum.default_scene_id.data());
        report.stages[s0] = meta;
    }

    report.campaign_digest = h;
    report.all_checks_passed =
        report.covered_stage_count == report.stage_count &&
        report.localized_en_count == report.stage_count &&
        report.localized_ar_count == report.stage_count &&
        report.localized_ja_count == report.stage_count &&
        (!report.fixture_provider_loaded || report.fixture_selected_stage_count == report.stage_count);
    return report;
}

inline void classic_campaign_append_json_escaped(std::string& out, const char* cstr) {
    if (!cstr) {
        return;
    }
    static constexpr char kHex[] = "0123456789abcdef";
    for (const char* p = cstr; *p != '\0'; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20u) {
                out += "\\u00";
                out.push_back(kHex[(c >> 4) & 0xfu]);
                out.push_back(kHex[c & 0xfu]);
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
}

inline std::string format_classic_campaign_self_check_json(const ClassicCampaignSelfCheckReport& report) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(8192u);
    out += "{\"schema\":\"captain.classic.campaign_self_check.v1\",\"all_checks_passed\":";
    out += (report.all_checks_passed ? "true" : "false");
    out += ",\"stage_count\":" + std::to_string(report.stage_count);
    out += ",\"covered_stage_count\":" + std::to_string(report.covered_stage_count);
    out += ",\"localized_en_count\":" + std::to_string(report.localized_en_count);
    out += ",\"localized_ar_count\":" + std::to_string(report.localized_ar_count);
    out += ",\"localized_ja_count\":" + std::to_string(report.localized_ja_count);
    out += ",\"fixture_provider_loaded\":";
    out += (report.fixture_provider_loaded ? "true" : "false");
    out += ",\"fixture_selected_stage_count\":" + std::to_string(report.fixture_selected_stage_count);
    out += ",\"campaign_digest\":\"0x";
    for (int b = 15; b >= 0; --b) {
        out.push_back(kHex[(report.campaign_digest >> (b * 4)) & 0xfu]);
    }
    out += "\",\"stages\":[";
    for (std::size_t i = 0u; i < 34u; ++i) {
        const auto& s = report.stages[i];
        if (i > 0u) {
            out.push_back(',');
        }
        out += "{\"stage\":" + std::to_string(static_cast<unsigned>(s.stage_one_based));
        out += ",\"act\":" + std::to_string(static_cast<unsigned>(s.campaign_act));
        out += ",\"cup\":" + std::to_string(static_cast<unsigned>(s.cup_index));
        out += ",\"opponent_team_id\":" + std::to_string(static_cast<unsigned>(s.opponent_team_id));
        out += ",\"captain_slot\":" + std::to_string(static_cast<unsigned>(s.captain_slot));
        out += ",\"home_keeper_slot\":" + std::to_string(static_cast<unsigned>(s.home_keeper_slot));
        out += ",\"away_keeper_slot\":" + std::to_string(static_cast<unsigned>(s.away_keeper_slot));
        out += ",\"halftime_commentary_id\":" + std::to_string(static_cast<unsigned>(s.halftime_commentary_id));
        out += ",\"home_team_en\":\""; classic_campaign_append_json_escaped(out, s.home_team_en);
        out += "\",\"opponent_team_en\":\""; classic_campaign_append_json_escaped(out, s.opponent_team_en);
        out += "\",\"home_team_ar\":\""; classic_campaign_append_json_escaped(out, s.home_team_ar);
        out += "\",\"opponent_team_ar\":\""; classic_campaign_append_json_escaped(out, s.opponent_team_ar);
        out += "\",\"home_team_ja\":\""; classic_campaign_append_json_escaped(out, s.home_team_ja);
        out += "\",\"opponent_team_ja\":\""; classic_campaign_append_json_escaped(out, s.opponent_team_ja);
        out += "\"}";
    }
    out += "]}";
    return out;
}

// ---------------------------------------------------------------------------
// Voice-Dub Cue, Subtitle & WAV Path Validation (--dub-self-check)
// ---------------------------------------------------------------------------

enum class ClassicDubWavValidationStatus : std::uint8_t {
    valid = 0,
    empty_path = 1,
    unsafe_path = 2,
    invalid_extension = 3,
    missing_file = 4
};

inline ClassicDubWavValidationStatus validate_classic_dub_wav_path(
    std::string_view relative_path,
    const std::filesystem::path* pack_root = nullptr,
    bool check_disk = false) noexcept {
    if (relative_path.empty()) {
        return ClassicDubWavValidationStatus::empty_path;
    }
    if (relative_path.front() == '/' || relative_path.front() == '\\' ||
        relative_path.back() == ' ' || relative_path.back() == '.') {
        return ClassicDubWavValidationStatus::unsafe_path;
    }
    for (unsigned char c : relative_path) {
        if (c < 0x20u || c == 0x7fu || c == ':') {
            return ClassicDubWavValidationStatus::unsafe_path;
        }
    }
    std::size_t seg_start = 0u;
    while (seg_start <= relative_path.size()) {
        const auto sep = relative_path.find_first_of("/\\", seg_start);
        const std::size_t seg_end = (sep == std::string_view::npos) ? relative_path.size() : sep;
        const auto seg = relative_path.substr(seg_start, seg_end - seg_start);
        if (seg.empty() || seg == "." || seg == "..") {
            return ClassicDubWavValidationStatus::unsafe_path;
        }
        if (sep == std::string_view::npos) {
            break;
        }
        seg_start = sep + 1u;
    }
    if (relative_path.size() < 4u) {
        return ClassicDubWavValidationStatus::invalid_extension;
    }
    const auto ext = relative_path.substr(relative_path.size() - 4u);
    if (ext[0] != '.' ||
        (ext[1] != 'w' && ext[1] != 'W') ||
        (ext[2] != 'a' && ext[2] != 'A') ||
        (ext[3] != 'v' && ext[3] != 'V')) {
        return ClassicDubWavValidationStatus::invalid_extension;
    }
    if (check_disk && pack_root != nullptr) {
        try {
            const auto resolved = resolve_safe_pack_relative_path(*pack_root, relative_path);
            std::error_code ec{};
            if (!std::filesystem::is_regular_file(resolved, ec) || ec) {
                return ClassicDubWavValidationStatus::missing_file;
            }
        } catch (const std::exception&) {
            return ClassicDubWavValidationStatus::unsafe_path;
        }
    }
    return ClassicDubWavValidationStatus::valid;
}

inline bool is_valid_classic_dub_story_cue(std::string_view cue_id) noexcept {
    if (cue_id.empty()) {
        return false;
    }
    if (parse_classic_audio_cue(cue_id).has_value()) {
        return true;
    }
    if (cue_id.size() > 72u) {
        return false;
    }
    char buf[80];
    std::memcpy(buf, cue_id.data(), cue_id.size());
    std::memcpy(buf + cue_id.size(), "_bgm", 4u);
    return parse_classic_audio_cue(std::string_view(buf, cue_id.size() + 4u)).has_value();
}

struct ClassicDubSelfCheckReport {
    bool all_checks_passed = false;
    std::size_t audio_cue_count = kClassicAudioCueCount;
    std::size_t invalid_cue_count = 0u;
    std::size_t story_audio_cue_count = 0u;
    std::size_t unresolved_story_cue_count = 0u;
    std::size_t overridden_wav_cue_count = 0u;
    std::size_t synth_fallback_cue_count = 0u;
    std::size_t declared_wav_path_count = 0u;
    std::size_t unsafe_wav_path_count = 0u;
    std::size_t missing_wav_file_count = 0u;
    std::size_t subtitle_line_count = 0u;
    std::size_t localized_en_subtitles = 0u;
    std::size_t localized_ar_subtitles = 0u;
    std::size_t localized_ja_subtitles = 0u;
    std::size_t ar_rtl_shaped_subtitles = 0u;
    std::size_t missing_subtitle_count = 0u;
    std::size_t actor_dub_slot_count = 63u;
    std::size_t missing_actor_dub_count = 0u;
    std::size_t overridden_ar_dub_names = 0u;
    std::uint64_t dub_digest = 0u;
};

inline void classic_dub_check_trilingual(ClassicDubSelfCheckReport& rep, const ClassicTrilingualText& txt) {
    ++rep.subtitle_line_count;
    const bool en_ok = !txt.en.empty() && is_valid_utf8(txt.en);
    const bool ar_ok = !txt.ar.empty() && is_valid_utf8(txt.ar);
    const bool ja_ok = !txt.ja.empty() && is_valid_utf8(txt.ja);
    rep.localized_en_subtitles += en_ok ? 1u : 0u;
    rep.localized_ja_subtitles += ja_ok ? 1u : 0u;
    if (ar_ok) {
        ++rep.localized_ar_subtitles;
        if (!shape_arabic_utf8(txt.ar).empty() &&
            !reorder_bidi_visual_line_utf8(txt.ar, true).empty()) {
            ++rep.ar_rtl_shaped_subtitles;
        }
    }
    if (!en_ok || !ar_ok || !ja_ok) {
        ++rep.missing_subtitle_count;
    }
}

inline ClassicDubSelfCheckReport run_classic_dub_self_check(
    const ClassicAudioMixer& audio_mixer,
    const ClassicStoryScript& story_script,
    const ClassicNameBankOverride* en_names = nullptr,
    const ClassicNameBankOverride* ar_names = nullptr,
    const ClassicNameBankOverride* ja_names = nullptr) {
    ClassicDubSelfCheckReport rep{};
    std::uint64_t h = 14695981039346656037ULL;
    h = classic_campaign_fnv_step(h, "captain.classic.dub_self_check.v1");

    const auto& cues = all_classic_audio_cues();
    rep.audio_cue_count = cues.size();
    for (const auto cue : cues) {
        const auto cid = classic_audio_cue_id(cue);
        const auto parsed = parse_classic_audio_cue(cid);
        const auto info = audio_mixer.track_info(cue);
        if (cid.empty() || !parsed || *parsed != cue || info.total_samples == 0u) {
            ++rep.invalid_cue_count;
        }
        if (audio_mixer.has_override(cue)) {
            ++rep.overridden_wav_cue_count;
        } else {
            ++rep.synth_fallback_cue_count;
        }
        h = classic_campaign_fnv_step(h, cid.data());
        h = classic_campaign_fnv_u64(h, audio_mixer.has_override(cue) ? 1ULL : 0ULL);
    }

    if (const auto pack_info = audio_mixer.loaded_pack_info()) {
        if (!pack_info->manifest_path.empty()) {
            const auto pack_root = pack_info->manifest_path.parent_path();
            std::ifstream in(pack_info->manifest_path, std::ios::binary);
            if (!in) {
                ++rep.missing_wav_file_count;
            } else {
                try {
                    const std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                    const auto manifest = parse_audio_pack_manifest_json(raw);
                    rep.declared_wav_path_count = manifest.track_overrides.size();
                    for (const auto& entry : manifest.track_overrides) {
                        const auto st = validate_classic_dub_wav_path(entry.relative_path, &pack_root, true);
                        if (st == ClassicDubWavValidationStatus::missing_file) {
                            ++rep.missing_wav_file_count;
                        } else if (st != ClassicDubWavValidationStatus::valid) {
                            ++rep.unsafe_wav_path_count;
                        }
                        h = classic_campaign_fnv_step(h, entry.relative_path.c_str());
                    }
                } catch (const std::exception&) {
                    ++rep.unsafe_wav_path_count;
                }
            }
        }
    }

    for (const auto& scene : story_script.scenes) {
        if (!scene.default_bgm_cue.empty()) {
            ++rep.story_audio_cue_count;
            if (!is_valid_classic_dub_story_cue(scene.default_bgm_cue)) ++rep.unresolved_story_cue_count;
            h = classic_campaign_fnv_step(h, scene.default_bgm_cue.c_str());
        }
        for (const auto& line : scene.lines) {
            if (!line.bgm_cue.empty()) {
                ++rep.story_audio_cue_count;
                if (!is_valid_classic_dub_story_cue(line.bgm_cue)) ++rep.unresolved_story_cue_count;
            }
            if (!line.sfx_cue.empty()) {
                ++rep.story_audio_cue_count;
                if (!is_valid_classic_dub_story_cue(line.sfx_cue)) ++rep.unresolved_story_cue_count;
            }
            classic_dub_check_trilingual(rep, line.speaker);
            classic_dub_check_trilingual(rep, line.body);
            for (const auto& ch : line.choices) classic_dub_check_trilingual(rep, ch.label);
        }
    }
    for (std::uint8_t s0 = 0u; s0 < 34u; ++s0) {
        const auto sum = classic_stage_story_summary(s0);
        classic_dub_check_trilingual(rep, sum.interlude_title);
        classic_dub_check_trilingual(rep, sum.interlude_line);
    }

    for (std::uint8_t actor_id = 1u; actor_id <= 63u; ++actor_id) {
        const auto en_n = classic_player_type_name(actor_id, ClassicLanguage::english, en_names);
        const auto ar_n = classic_player_type_name(actor_id, ClassicLanguage::arabic, ar_names);
        const auto ja_n = classic_player_type_name(actor_id, ClassicLanguage::japanese, ja_names);
        if (en_n.empty() || ar_n.empty() || ja_n.empty()) {
            ++rep.missing_actor_dub_count;
        }
        if (ar_names && ar_names->find(actor_id) != ar_names->end()) {
            ++rep.overridden_ar_dub_names;
        }
        h = classic_campaign_fnv_u64(h, actor_id);
        h = classic_campaign_fnv_u64(h, en_n.size() + ar_n.size() * 7u + ja_n.size() * 13u);
    }

    h = classic_campaign_fnv_u64(h, rep.subtitle_line_count);
    h = classic_campaign_fnv_u64(h, rep.story_audio_cue_count);
    h = classic_campaign_fnv_u64(h, rep.overridden_ar_dub_names);

    rep.all_checks_passed =
        rep.invalid_cue_count == 0u &&
        rep.unresolved_story_cue_count == 0u &&
        rep.unsafe_wav_path_count == 0u &&
        rep.missing_wav_file_count == 0u &&
        rep.missing_subtitle_count == 0u &&
        rep.missing_actor_dub_count == 0u &&
        rep.ar_rtl_shaped_subtitles == rep.localized_ar_subtitles;
    rep.dub_digest = classic_campaign_fnv_u64(h, rep.all_checks_passed ? 1ULL : 0ULL);
    return rep;
}

inline std::string format_classic_dub_self_check_json(const ClassicDubSelfCheckReport& rep) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(640u);
    out += "{\"schema\":\"captain.classic.dub_self_check.v1\",\"all_checks_passed\":";
    out += (rep.all_checks_passed ? "true" : "false");
    const std::size_t vals[18] = {
        rep.audio_cue_count, rep.invalid_cue_count, rep.story_audio_cue_count,
        rep.unresolved_story_cue_count, rep.overridden_wav_cue_count, rep.synth_fallback_cue_count,
        rep.declared_wav_path_count, rep.unsafe_wav_path_count, rep.missing_wav_file_count,
        rep.subtitle_line_count, rep.localized_en_subtitles, rep.localized_ar_subtitles,
        rep.localized_ja_subtitles, rep.ar_rtl_shaped_subtitles, rep.missing_subtitle_count,
        rep.actor_dub_slot_count, rep.missing_actor_dub_count, rep.overridden_ar_dub_names
    };
    static constexpr const char* kKeys[18] = {
        ",\"audio_cue_count\":", ",\"invalid_cue_count\":", ",\"story_audio_cue_count\":",
        ",\"unresolved_story_cue_count\":", ",\"overridden_wav_cue_count\":", ",\"synth_fallback_cue_count\":",
        ",\"declared_wav_path_count\":", ",\"unsafe_wav_path_count\":", ",\"missing_wav_file_count\":",
        ",\"subtitle_line_count\":", ",\"localized_en_subtitles\":", ",\"localized_ar_subtitles\":",
        ",\"localized_ja_subtitles\":", ",\"ar_rtl_shaped_subtitles\":", ",\"missing_subtitle_count\":",
        ",\"actor_dub_slot_count\":", ",\"missing_actor_dub_count\":", ",\"overridden_ar_dub_names\":"
    };
    for (std::size_t i = 0u; i < 18u; ++i) {
        out += kKeys[i];
        out += std::to_string(vals[i]);
    }
    out += ",\"dub_digest\":\"0x";
    for (int b = 15; b >= 0; --b) {
        out.push_back(kHex[(rep.dub_digest >> (b * 4)) & 0xfu]);
    }
    out += "\"}";
    return out;
}

// ---------------------------------------------------------------------------
// Sprint 16 Wave D: Contextual Input Legend Strip & --ui-layout-self-check
// ---------------------------------------------------------------------------

enum class ClassicContextualLegendContext : std::uint8_t {
    title = 0u,
    tactics = 1u,
    replay_theater = 2u,
    password = 3u,
    save_browser = 4u,
    pk_hud = 5u
};

struct ClassicContextualLegendPill {
    std::wstring key_tag{};
    std::wstring label{};
    std::wstring formatted_text{};
    bool primary = false;
};

struct ClassicContextualLegendStripView {
    ClassicContextualLegendContext context{ClassicContextualLegendContext::title};
    bool right_to_left = false;
    std::size_t active_pill_count = 0u;
    std::array<ClassicContextualLegendPill, 5> pills{};
    std::wstring summary_line{};
};

inline ClassicContextualLegendStripView build_classic_contextual_legend_strip(
    ClassicContextualLegendContext ctx,
    ClassicLanguage lang,
    bool alt_flag = false) {
    ClassicContextualLegendStripView out{};
    const bool rtl = is_classic_rtl(lang);
    out.context = ctx;
    out.right_to_left = rtl;

    struct LegendSpec {
        const char* key;
        std::wstring_view label;
        bool primary;
    };

    std::array<LegendSpec, 5> specs{};
    std::size_t count = 4u;
    switch (ctx) {
        case ClassicContextualLegendContext::title:
            count = 5u;
            specs = {{
                {"Enter/A", ClassicHostOfflineExtras::extras_pick(lang, L"Start", L"\u0628\u062F\u0621", L"\u958B\u59CB"), true},
                {"Tab/Sel", ClassicHostOfflineExtras::extras_pick(lang, L"Codex", L"\u0627\u0644\u0633\u062C\u0644", L"\u56F3\u9451"), false},
                {"L/R", ClassicHostOfflineExtras::extras_pick(lang, L"Stage", L"\u0627\u0644\u0645\u0631\u062D\u0644\u0629", L"\u6BB5\u968E"), false},
                {"F6/Y", ClassicHostOfflineExtras::extras_pick(lang, L"Shader", L"\u0627\u0644\u0645\u0638\u0647\u0631", L"\u63CF\u753B"), false},
                {"Esc/B", ClassicHostOfflineExtras::extras_pick(lang, L"Back", L"\u0631\u062C\u0648\u0639", L"\u623B\u308B"), false},
            }};
            break;
        case ClassicContextualLegendContext::tactics:
            count = 4u;
            specs = {{
                {"Enter/A", ClassicHostOfflineExtras::extras_pick(lang, L"Apply", L"\u062A\u0637\u0628\u064A\u0642", L"\u6C7A\u5B9A"), true},
                {"Tab/LB", ClassicHostOfflineExtras::extras_pick(lang, L"Tab", L"\u0627\u0644\u062A\u0628\u0648\u064A\u0628", L"\u30BF\u30D6"), false},
                {"Arrows/DPad", ClassicHostOfflineExtras::extras_pick(lang, L"Select", L"\u0627\u062E\u062A\u064A\u0627\u0631", L"\u9078\u629E"), false},
                {"T/B", ClassicHostOfflineExtras::extras_pick(lang, L"Close", L"\u0625\u063A\u0644\u0627\u0642", L"\u9589\u3058\u308B"), false},
                {},
            }};
            break;
        case ClassicContextualLegendContext::replay_theater:
            count = 4u;
            specs = {{
                {"Space/A", ClassicHostOfflineExtras::extras_pick(lang, L"Play", L"\u062A\u0634\u063A\u064A\u0644", L"\u518D\u751F"), true},
                {"L/R/DPad", ClassicHostOfflineExtras::extras_pick(lang, L"Scrub", L"\u062A\u0645\u0631\u064A\u0631", L"\u79FB\u52D5"), false},
                {"G/Y", ClassicHostOfflineExtras::extras_pick(lang, L"Goal", L"\u0627\u0644\u0647\u062F\u0641", L"\u5F97\u70B9"), false},
                {"F11/B", ClassicHostOfflineExtras::extras_pick(lang, L"Exit", L"\u062E\u0631\u0648\u062C", L"\u7D42\u4E86"), false},
                {},
            }};
            break;
        case ClassicContextualLegendContext::password:
            count = 4u;
            specs = {{
                {"Enter/St", ClassicHostOfflineExtras::extras_pick(lang, L"Confirm", L"\u062A\u0623\u0643\u064A\u062F", L"\u78BA\u5B9A"), true},
                {"Z/A", ClassicHostOfflineExtras::extras_pick(lang, L"Type", L"\u0625\u062F\u062E\u0627\u0644", L"\u5165\u529B"), false},
                {"Arrows/DPad", ClassicHostOfflineExtras::extras_pick(lang, L"Slot", L"\u062E\u0627\u0646\u0629", L"\u4F4D\u7F6E"), false},
                {"Esc/B", ClassicHostOfflineExtras::extras_pick(lang, L"Close", L"\u0625\u063A\u0644\u0627\u0642", L"\u9589\u3058\u308B"), false},
                {},
            }};
            break;
        case ClassicContextualLegendContext::save_browser:
            count = 4u;
            // Column layout matches ClassicSaveBrowserDecorView so primary Load/Save stays aligned.
            specs = {{
                {"Enter/A", ClassicHostOfflineExtras::extras_pick(lang, L"Load", L"\u062A\u062D\u0645\u064A\u0644", L"\u8AAD\u8FBC"), alt_flag},
                {"F5/X", ClassicHostOfflineExtras::extras_pick(lang, L"Save", L"\u062D\u0641\u0638", L"\u4FDD\u5B58"), !alt_flag},
                {"Del/Y", ClassicHostOfflineExtras::extras_pick(lang, L"Delete", L"\u062D\u0630\u0641", L"\u524A\u9664"), false},
                {"Esc/B", ClassicHostOfflineExtras::extras_pick(lang, L"Back", L"\u0631\u062C\u0648\u0639", L"\u623B\u308B"), false},
                {},
            }};
            break;
        case ClassicContextualLegendContext::pk_hud:
            count = 4u;
            specs = {{
                {"Z/A", ClassicHostOfflineExtras::extras_pick(lang, L"Kick/Dive", L"\u062A\u0635\u0648\u064A\u0628", L"\u8E74\u30FB\u9632"), true},
                {"L/R/DPad", ClassicHostOfflineExtras::extras_pick(lang, L"Aim", L"\u062A\u0648\u062C\u064A\u0647", L"\u72D9\u3044"), false},
                {"Enter/St", ClassicHostOfflineExtras::extras_pick(lang, L"Fast", L"\u0633\u0631\u064A\u0639", L"\u5373\u6C7A"), false},
                {"F1/Sel", ClassicHostOfflineExtras::extras_pick(lang, L"Help", L"\u062A\u062D\u0643\u0645", L"\u64CD\u4F5C"), false},
                {},
            }};
            break;
    }

    out.active_pill_count = count;
    for (std::size_t col = 0u; col < count; ++col) {
        const auto& sp = specs[rtl ? (count - 1u - col) : col];
        auto& dst = out.pills[col];
        dst.key_tag.assign(sp.key, sp.key + std::strlen(sp.key));
        dst.label.assign(sp.label);
        dst.primary = sp.primary;
        if (rtl) {
            dst.formatted_text.assign(dst.label);
            dst.formatted_text += L" \u00B7 \u202A[";
            dst.formatted_text += dst.key_tag;
            dst.formatted_text += L"]\u202C";
        } else {
            dst.formatted_text.assign(L"[");
            dst.formatted_text += dst.key_tag;
            dst.formatted_text += L"] ";
            dst.formatted_text += dst.label;
        }
        if (!out.summary_line.empty()) {
            out.summary_line += L"  |  ";
        }
        out.summary_line += dst.formatted_text;
    }
    return out;
}

struct ClassicSafeAreaRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    int right() const noexcept { return x + width; }
    int bottom() const noexcept { return y + height; }
};

inline bool classic_safe_area_rect_contains(const ClassicSafeAreaRect& outer, const ClassicSafeAreaRect& inner) noexcept {
    return inner.width > 0 && inner.height > 0 &&
           inner.x >= outer.x && inner.y >= outer.y &&
           inner.right() <= outer.right() && inner.bottom() <= outer.bottom();
}

inline bool classic_safe_area_rects_overlap(const ClassicSafeAreaRect& a, const ClassicSafeAreaRect& b) noexcept {
    return a.width > 0 && a.height > 0 && b.width > 0 && b.height > 0 &&
           a.x < b.right() && b.x < a.right() &&
           a.y < b.bottom() && b.y < a.bottom();
}

inline ClassicSafeAreaRect classic_safe_area_from_wide(const agy::WidescreenRect& r) noexcept {
    return ClassicSafeAreaRect{r.x, r.y, r.width, r.height};
}

struct ClassicHostSafeStageMetrics {
    ClassicSafeAreaRect safe_bounds{};
    ClassicSafeAreaRect pitch_rect{};
    ClassicSafeAreaRect sidebar_rect{};
    ClassicSafeAreaRect footer_rect{};
    bool right_to_left = false;
    bool widescreen = false;
};

inline ClassicHostSafeStageMetrics compute_classic_host_safe_stage_metrics(
    int canvas_w,
    int canvas_h,
    bool rtl,
    bool rebirth_fx) noexcept {
    ClassicHostSafeStageMetrics out{};
    out.right_to_left = rtl;
    out.widescreen = (canvas_w > 1000);
    const int margin = (canvas_w >= 1200) ? 26 : 24;
    const int gutter = 25;
    const int hud_top = (canvas_h >= 760) ? 144 : std::max(120, canvas_h / 5);
    const int footer_h = 26;
    const int footer_y = canvas_h - margin - footer_h;
    const int avail_h = std::max(120, footer_y - 12 - hud_top);
    int sidebar_w = (out.widescreen && rebirth_fx) ? 363 : 308;
    int pitch_w = std::max(120, canvas_w - margin * 2 - gutter - sidebar_w);
    if (out.widescreen) {
        const int cap_w = rebirth_fx ? std::min(1260, (canvas_w * 68) / 100) : std::min(1280, (canvas_w * 70) / 100);
        if (pitch_w > cap_w) {
            pitch_w = cap_w;
            sidebar_w = std::max(308, canvas_w - margin * 2 - gutter - pitch_w);
        }
    }
    const int pitch_h = std::min(avail_h, std::max(90, (pitch_w * 3) / 5));
    const int pitch_x = rtl ? (margin + sidebar_w + gutter) : margin;
    const int sidebar_x = rtl ? margin : (pitch_x + pitch_w + gutter);
    out.safe_bounds = ClassicSafeAreaRect{16, 16, std::max(0, canvas_w - 32), std::max(0, canvas_h - 32)};
    out.pitch_rect = ClassicSafeAreaRect{pitch_x, hud_top, pitch_w, pitch_h};
    out.sidebar_rect = ClassicSafeAreaRect{sidebar_x, hud_top, sidebar_w, pitch_h};
    out.footer_rect = ClassicSafeAreaRect{margin, footer_y, canvas_w - margin * 2, footer_h};
    return out;
}

struct ClassicUiLayoutSelfCheckReport {
    bool all_checks_passed = false;
    std::size_t resolution_count = 0u;
    std::size_t language_count = 0u;
    std::size_t layout_case_count = 0u;
    std::size_t cinema_case_count = 0u;
    std::size_t host_stage_case_count = 0u;
    std::size_t legend_case_count = 0u;
    std::size_t overlap_violation_count = 0u;
    std::size_t safe_area_violation_count = 0u;
    std::size_t rtl_mirror_violation_count = 0u;
    std::size_t missing_legend_count = 0u;
    std::uint64_t layout_digest = 0u;
};

inline void classic_ui_layout_hash_rect(std::uint64_t& h, const ClassicSafeAreaRect& r) noexcept {
    h = classic_campaign_fnv_u64(h, static_cast<std::uint64_t>(static_cast<std::uint32_t>(r.x)));
    h = classic_campaign_fnv_u64(h, static_cast<std::uint64_t>(static_cast<std::uint32_t>(r.y)));
    h = classic_campaign_fnv_u64(h, static_cast<std::uint64_t>(static_cast<std::uint32_t>(r.width)));
    h = classic_campaign_fnv_u64(h, static_cast<std::uint64_t>(static_cast<std::uint32_t>(r.height)));
}

inline bool classic_ui_layout_is_reflected(
    const ClassicSafeAreaRect& a,
    const ClassicSafeAreaRect& b,
    const ClassicSafeAreaRect& canvas) noexcept {
    return b.x == 2 * canvas.x + canvas.width - a.x - a.width &&
           a.y == b.y && a.width == b.width && a.height == b.height;
}

inline ClassicUiLayoutSelfCheckReport run_classic_ui_layout_self_check() {
    ClassicUiLayoutSelfCheckReport rep{};
    struct ResSpec {
        int w;
        int h;
    };
    static constexpr std::array<ResSpec, 4> kResolutions{{
        {960, 720},
        {1200, 760},
        {1280, 720},
        {1920, 1080},
    }};
    static constexpr std::array<ClassicLanguage, 3> kLanguages{{
        ClassicLanguage::english,
        ClassicLanguage::arabic,
        ClassicLanguage::japanese,
    }};
    static constexpr std::array<agy::WidescreenLayoutMode, 3> kLayoutModes{{
        agy::WidescreenLayoutMode::Classic4x3,
        agy::WidescreenLayoutMode::Widescreen16x9ExpandedPitch,
        agy::WidescreenLayoutMode::Widescreen16x9SideHud,
    }};
    static constexpr std::array<agy::CinemaFramingMode, 2> kCinemaModes{{
        agy::CinemaFramingMode::Framed4x3WithSideArt,
        agy::CinemaFramingMode::Panoramic16x9SafeZone,
    }};
    static constexpr std::array<ClassicContextualLegendContext, 6> kLegendContexts{{
        ClassicContextualLegendContext::title,
        ClassicContextualLegendContext::tactics,
        ClassicContextualLegendContext::replay_theater,
        ClassicContextualLegendContext::password,
        ClassicContextualLegendContext::save_browser,
        ClassicContextualLegendContext::pk_hud,
    }};

    rep.resolution_count = kResolutions.size();
    rep.language_count = kLanguages.size();
    std::uint64_t h = 14695981039346656037ULL;
    h = classic_campaign_fnv_step(h, "captain.classic.ui_layout_self_check.v1");

    for (const auto& res : kResolutions) {
        const ClassicSafeAreaRect win_rect{0, 0, res.w, res.h};
        for (const auto mode : kLayoutModes) {
            agy::WidescreenLayoutConfig cfg{};
            cfg.mode = mode;
            const auto ltr_lay = agy::compute_widescreen_layout(res.w, res.h, cfg, false);
            for (const auto lang : kLanguages) {
                ++rep.layout_case_count;
                const bool rtl = is_classic_rtl(lang);
                const auto lay = agy::compute_widescreen_layout(res.w, res.h, cfg, rtl);
                const ClassicSafeAreaRect content = classic_safe_area_from_wide(lay.content);
                if (!classic_safe_area_rect_contains(win_rect, content)) {
                    ++rep.safe_area_violation_count;
                }
                const std::array<ClassicSafeAreaRect, 4> regions{{
                    classic_safe_area_from_wide(lay.pitch_viewport),
                    classic_safe_area_from_wide(lay.scoreboard_hud),
                    classic_safe_area_from_wide(lay.radar_panel),
                    classic_safe_area_from_wide(lay.action_menu_dock),
                }};
                for (std::size_t i = 0u; i < regions.size(); ++i) {
                    classic_ui_layout_hash_rect(h, regions[i]);
                    if (!classic_safe_area_rect_contains(content, regions[i])) {
                        ++rep.safe_area_violation_count;
                    }
                    for (std::size_t j = i + 1u; j < regions.size(); ++j) {
                        if (classic_safe_area_rects_overlap(regions[i], regions[j])) {
                            ++rep.overlap_violation_count;
                        }
                    }
                }
                if (rtl) {
                    const std::array<ClassicSafeAreaRect, 4> ltr_regions{{
                        classic_safe_area_from_wide(ltr_lay.pitch_viewport),
                        classic_safe_area_from_wide(ltr_lay.scoreboard_hud),
                        classic_safe_area_from_wide(ltr_lay.radar_panel),
                        classic_safe_area_from_wide(ltr_lay.action_menu_dock),
                    }};
                    for (std::size_t i = 0u; i < regions.size(); ++i) {
                        if (!classic_ui_layout_is_reflected(ltr_regions[i], regions[i], content)) {
                            ++rep.rtl_mirror_violation_count;
                        }
                    }
                }
            }
        }

        for (const auto cmode : kCinemaModes) {
            agy::WidescreenLayoutConfig cfg{};
            cfg.mode = agy::WidescreenLayoutMode::Widescreen16x9ExpandedPitch;
            cfg.cinema_mode = cmode;
            const auto ltr_cin = agy::compute_widescreen_layout(res.w, res.h, cfg, false);
            for (const auto lang : kLanguages) {
                ++rep.cinema_case_count;
                const bool rtl = is_classic_rtl(lang);
                const auto lay = agy::compute_widescreen_layout(res.w, res.h, cfg, rtl);
                const ClassicSafeAreaRect vp = classic_safe_area_from_wide(lay.cinema.viewport);
                const ClassicSafeAreaRect sa = classic_safe_area_from_wide(lay.cinema.safe_action);
                const ClassicSafeAreaRect st = classic_safe_area_from_wide(lay.cinema.safe_title);
                const ClassicSafeAreaRect dlg = classic_safe_area_from_wide(lay.cinema.dialogue);
                const ClassicSafeAreaRect prt = classic_safe_area_from_wide(lay.cinema.portrait);
                if (!classic_safe_area_rect_contains(vp, sa) ||
                    !classic_safe_area_rect_contains(sa, st) ||
                    !classic_safe_area_rect_contains(st, dlg) ||
                    !classic_safe_area_rect_contains(st, prt)) {
                    ++rep.safe_area_violation_count;
                }
                if (classic_safe_area_rects_overlap(dlg, prt)) {
                    ++rep.overlap_violation_count;
                }
                if (rtl) {
                    const ClassicSafeAreaRect ltr_vp = classic_safe_area_from_wide(ltr_cin.cinema.viewport);
                    if (!classic_ui_layout_is_reflected(classic_safe_area_from_wide(ltr_cin.cinema.portrait), prt, ltr_vp) ||
                        !classic_ui_layout_is_reflected(classic_safe_area_from_wide(ltr_cin.cinema.dialogue), dlg, ltr_vp)) {
                        ++rep.rtl_mirror_violation_count;
                    }
                }
                classic_ui_layout_hash_rect(h, st);
                classic_ui_layout_hash_rect(h, dlg);
                classic_ui_layout_hash_rect(h, prt);
            }
        }

        for (const bool rebirth : {false, true}) {
            const auto ltr_host = compute_classic_host_safe_stage_metrics(res.w, res.h, false, rebirth);
            for (const auto lang : kLanguages) {
                ++rep.host_stage_case_count;
                const bool rtl = is_classic_rtl(lang);
                const auto host = compute_classic_host_safe_stage_metrics(res.w, res.h, rtl, rebirth);
                if (!classic_safe_area_rect_contains(host.safe_bounds, host.pitch_rect) ||
                    !classic_safe_area_rect_contains(host.safe_bounds, host.sidebar_rect) ||
                    !classic_safe_area_rect_contains(host.safe_bounds, host.footer_rect)) {
                    ++rep.safe_area_violation_count;
                }
                if (classic_safe_area_rects_overlap(host.pitch_rect, host.sidebar_rect) ||
                    classic_safe_area_rects_overlap(host.pitch_rect, host.footer_rect) ||
                    classic_safe_area_rects_overlap(host.sidebar_rect, host.footer_rect)) {
                    ++rep.overlap_violation_count;
                }
                if (rtl) {
                    const ClassicSafeAreaRect full_canvas{0, 0, res.w, res.h};
                    if (!classic_ui_layout_is_reflected(ltr_host.pitch_rect, host.pitch_rect, full_canvas) ||
                        !classic_ui_layout_is_reflected(ltr_host.sidebar_rect, host.sidebar_rect, full_canvas)) {
                        ++rep.rtl_mirror_violation_count;
                    }
                }
                classic_ui_layout_hash_rect(h, host.pitch_rect);
                classic_ui_layout_hash_rect(h, host.sidebar_rect);
                classic_ui_layout_hash_rect(h, host.footer_rect);
            }
        }
    }

    for (const auto ctx : kLegendContexts) {
        const auto en_strip = build_classic_contextual_legend_strip(ctx, ClassicLanguage::english, false);
        for (const auto lang : kLanguages) {
            ++rep.legend_case_count;
            const auto strip = build_classic_contextual_legend_strip(ctx, lang, false);
            if (strip.active_pill_count < 4u || strip.summary_line.empty()) {
                ++rep.missing_legend_count;
            }
            for (std::size_t col = 0u; col < strip.active_pill_count; ++col) {
                const auto& p = strip.pills[col];
                if (p.key_tag.empty() || p.label.empty() || p.formatted_text.empty()) {
                    ++rep.missing_legend_count;
                }
                if (lang == ClassicLanguage::arabic) {
                    if (p.formatted_text.find(L"\u202A[") == std::wstring::npos ||
                        p.formatted_text.find(L"]\u202C") == std::wstring::npos ||
                        p.key_tag != en_strip.pills[strip.active_pill_count - 1u - col].key_tag) {
                        ++rep.rtl_mirror_violation_count;
                    }
                }
                h = classic_campaign_fnv_u64(h, p.label.size() + p.key_tag.size() * 11u + col * 3u);
            }
        }
    }

    rep.all_checks_passed =
        rep.overlap_violation_count == 0u &&
        rep.safe_area_violation_count == 0u &&
        rep.rtl_mirror_violation_count == 0u &&
        rep.missing_legend_count == 0u &&
        rep.layout_case_count == 36u &&
        rep.cinema_case_count == 24u &&
        rep.host_stage_case_count == 24u &&
        rep.legend_case_count == 18u;
    rep.layout_digest = classic_campaign_fnv_u64(h, rep.all_checks_passed ? 1ULL : 0ULL);
    return rep;
}

inline std::string format_classic_ui_layout_self_check_json(const ClassicUiLayoutSelfCheckReport& rep) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(512u);
    out += "{\"schema\":\"captain.classic.ui_layout_self_check.v1\",\"all_checks_passed\":";
    out += (rep.all_checks_passed ? "true" : "false");
    const std::size_t vals[10] = {
        rep.resolution_count, rep.language_count, rep.layout_case_count,
        rep.cinema_case_count, rep.host_stage_case_count, rep.legend_case_count,
        rep.overlap_violation_count, rep.safe_area_violation_count,
        rep.rtl_mirror_violation_count, rep.missing_legend_count
    };
    static constexpr const char* kKeys[10] = {
        ",\"resolution_count\":", ",\"language_count\":", ",\"layout_case_count\":",
        ",\"cinema_case_count\":", ",\"host_stage_case_count\":", ",\"legend_case_count\":",
        ",\"overlap_violation_count\":", ",\"safe_area_violation_count\":",
        ",\"rtl_mirror_violation_count\":", ",\"missing_legend_count\":"
    };
    for (std::size_t i = 0u; i < 10u; ++i) {
        out += kKeys[i];
        out += std::to_string(vals[i]);
    }
    out += ",\"layout_digest\":\"0x";
    for (int b = 15; b >= 0; --b) {
        out.push_back(kHex[(rep.layout_digest >> (b * 4)) & 0xfu]);
    }
    out += "\"}";
    return out;
}

// ---------------------------------------------------------------------------
// Composite Deterministic --self-check-all Bundle & Schema Validator
// ---------------------------------------------------------------------------

struct ClassicAllSelfChecksReport {
    bool all_checks_passed = false;
    bool sprite_pack_ok = false;
    bool audio_pack_ok = false;
    bool mod_pack_ok = false;
    bool story_ok = false;
    bool campaign_ok = false;
    bool dub_ok = false;
    bool ui_layout_ok = false;
    std::uint64_t unified_digest = 0u;
    std::string json{};
};

inline bool is_classic_json_object_balanced(std::string_view json) noexcept {
    if (json.size() < 2u || json.front() != '{' || json.back() != '}') {
        return false;
    }
    bool in_string = false;
    bool escaped = false;
    int brace_depth = 0;
    int bracket_depth = 0;
    for (std::size_t i = 0u; i < json.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(json[i]);
        if (in_string) {
            if (escaped) {
                escaped = false;
            } else if (ch == '\\') {
                escaped = true;
            } else if (ch == '"') {
                in_string = false;
            } else if (ch < 0x20u) {
                return false;
            }
            continue;
        }
        if (ch == '"') {
            in_string = true;
        } else if (ch == '{') {
            ++brace_depth;
        } else if (ch == '}') {
            --brace_depth;
            if (brace_depth < 0) {
                return false;
            }
            if (brace_depth == 0 && i + 1u != json.size()) {
                return false;
            }
        } else if (ch == '[') {
            ++bracket_depth;
        } else if (ch == ']') {
            --bracket_depth;
            if (bracket_depth < 0) {
                return false;
            }
        }
    }
    return !in_string && !escaped && brace_depth == 0 && bracket_depth == 0;
}

inline bool validate_classic_all_self_checks_json(std::string_view json, std::string& error) {
    if (!is_classic_json_object_balanced(json)) {
        error = "Malformed or unbalanced composite self-check JSON";
        return false;
    }
    if (json.find("\"schema\":\"captain.classic.all_self_checks.v1\"") == std::string_view::npos) {
        error = "Missing schema captain.classic.all_self_checks.v1";
        return false;
    }
    if (json.find("\"all_checks_passed\":") == std::string_view::npos ||
        json.find("\"checks_passed\":{") == std::string_view::npos) {
        error = "Missing aggregate pass summary fields";
        return false;
    }
    const auto dpos = json.find("\"unified_digest\":\"0x");
    if (dpos == std::string_view::npos) {
        error = "Missing unified_digest";
        return false;
    }
    const std::size_t hex_start = dpos + 20u;
    if (hex_start + 17u > json.size() || json[hex_start + 16u] != '"') {
        error = "Invalid unified_digest format";
        return false;
    }
    for (std::size_t i = 0u; i < 16u; ++i) {
        const char c = json[hex_start + i];
        const bool is_hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        if (!is_hex) {
            error = "Non-hex character in unified_digest";
            return false;
        }
    }
    static constexpr const char* kRequiredSections[] = {
        "\"sprite_pack\":{",
        "\"audio_pack\":{",
        "\"mod_pack\":{",
        "\"story\":{",
        "\"campaign\":{",
        "\"dub\":{",
        "\"ui_layout\":{"
    };
    for (const char* sec : kRequiredSections) {
        if (json.find(sec) == std::string_view::npos) {
            error = std::string("Missing composite self-check section ") + sec;
            return false;
        }
    }
    error.clear();
    return true;
}

inline ClassicAllSelfChecksReport build_classic_all_self_checks_report(
    const ClassicSpritePackRenderer* sprite_renderer,
    const ClassicAudioMixer& audio_mixer,
    std::string mod_pack_json,
    const ClassicStoryScript& story_script,
    const MatchContent& content,
    const MatchRuntimeState& state,
    ClassicViewportAspect aspect = ClassicViewportAspect::aspect_4_3,
    ClassicCameraMode camera_mode = ClassicCameraMode::fit_pitch,
    bool rtl_hud = false,
    const ClassicNameBankOverride* custom_names = nullptr,
    const ClassicNameBankOverride* custom_en_names = nullptr,
    const ClassicNameBankOverride* custom_ja_names = nullptr) {
    ClassicAllSelfChecksReport out{};

    ClassicSpritePackRenderer empty_fallback;
    const ClassicSpritePackRenderer& effective_spr =
        sprite_renderer != nullptr ? *sprite_renderer : empty_fallback;
    const ClassicViewportSpec spec{aspect, camera_mode, 1, rtl_hud, false, true};
    const auto sprite_rep = run_classic_sprite_pack_self_check(
        effective_spr, state, spec, 10u, "determined", "shot", 64u);
    const auto char_status = summarize_character_assets_status(sprite_renderer);
    const std::string sprite_json = format_classic_sprite_pack_self_check_json(sprite_rep, char_status);
    out.sprite_pack_ok =
        sprite_rep.bgra_rgba_roundtrip_exact &&
        sprite_rep.frame_hashes_rgba[0] != 0u &&
        char_status.unresolved_character_asset_count == 0u &&
        is_classic_json_object_balanced(sprite_json);

    const auto audio_rep = run_classic_audio_pack_self_check(audio_mixer);
    const std::string audio_json = format_classic_audio_pack_self_check_json(audio_rep);
    out.audio_pack_ok =
        audio_rep.peak_limit_valid &&
        audio_rep.deterministic_pcm_match &&
        audio_rep.unresolved_cue_count == 0u &&
        is_classic_json_object_balanced(audio_json);

    out.mod_pack_ok =
        is_classic_json_object_balanced(mod_pack_json) &&
        mod_pack_json.find("\"all_checks_passed\":true") != std::string::npos;

    const auto story_rep = run_classic_story_self_check(story_script);
    const std::string story_json = format_classic_story_self_check_json(story_rep);
    out.story_ok =
        story_rep.all_checks_passed &&
        is_classic_json_object_balanced(story_json);

    const auto campaign_rep = run_classic_campaign_self_check(content, custom_names);
    const std::string campaign_json = format_classic_campaign_self_check_json(campaign_rep);
    out.campaign_ok =
        campaign_rep.all_checks_passed &&
        is_classic_json_object_balanced(campaign_json);

    const auto dub_rep = run_classic_dub_self_check(
        audio_mixer, story_script, custom_en_names, custom_names, custom_ja_names);
    const std::string dub_json = format_classic_dub_self_check_json(dub_rep);
    out.dub_ok =
        dub_rep.all_checks_passed &&
        is_classic_json_object_balanced(dub_json);

    const auto ui_layout_rep = run_classic_ui_layout_self_check();
    const std::string ui_layout_json = format_classic_ui_layout_self_check_json(ui_layout_rep);
    out.ui_layout_ok =
        ui_layout_rep.all_checks_passed &&
        is_classic_json_object_balanced(ui_layout_json);

    out.all_checks_passed =
        out.sprite_pack_ok &&
        out.audio_pack_ok &&
        out.mod_pack_ok &&
        out.story_ok &&
        out.campaign_ok &&
        out.dub_ok &&
        out.ui_layout_ok;

    std::uint64_t h = 14695981039346656037ULL;
    h = classic_campaign_fnv_step(h, "captain.classic.all_self_checks.v1");
    h = classic_campaign_fnv_u64(h, out.all_checks_passed ? 1ULL : 0ULL);
    h = classic_campaign_fnv_u64(h, out.sprite_pack_ok ? 1ULL : 0ULL);
    h = classic_campaign_fnv_u64(h, out.audio_pack_ok ? 1ULL : 0ULL);
    h = classic_campaign_fnv_u64(h, out.mod_pack_ok ? 1ULL : 0ULL);
    h = classic_campaign_fnv_u64(h, out.story_ok ? 1ULL : 0ULL);
    h = classic_campaign_fnv_u64(h, out.campaign_ok ? 1ULL : 0ULL);
    h = classic_campaign_fnv_u64(h, out.dub_ok ? 1ULL : 0ULL);
    h = classic_campaign_fnv_u64(h, out.ui_layout_ok ? 1ULL : 0ULL);
    h = classic_campaign_fnv_step(h, sprite_json.c_str());
    h = classic_campaign_fnv_step(h, audio_json.c_str());
    h = classic_campaign_fnv_step(h, mod_pack_json.c_str());
    h = classic_campaign_fnv_step(h, story_json.c_str());
    h = classic_campaign_fnv_step(h, campaign_json.c_str());
    h = classic_campaign_fnv_step(h, dub_json.c_str());
    h = classic_campaign_fnv_step(h, ui_layout_json.c_str());
    out.unified_digest = h;

    static constexpr char kHex[] = "0123456789abcdef";
    out.json.reserve(
        sprite_json.size() + audio_json.size() + mod_pack_json.size() +
        story_json.size() + campaign_json.size() + dub_json.size() + ui_layout_json.size() + 380u);
    out.json += "{\"schema\":\"captain.classic.all_self_checks.v1\",\"all_checks_passed\":";
    out.json += (out.all_checks_passed ? "true" : "false");
    out.json += ",\"unified_digest\":\"0x";
    for (int b = 15; b >= 0; --b) {
        out.json.push_back(kHex[(out.unified_digest >> (b * 4)) & 0xfu]);
    }
    out.json += "\",\"checks_passed\":{\"sprite_pack\":";
    out.json += (out.sprite_pack_ok ? "true" : "false");
    out.json += ",\"audio_pack\":";
    out.json += (out.audio_pack_ok ? "true" : "false");
    out.json += ",\"mod_pack\":";
    out.json += (out.mod_pack_ok ? "true" : "false");
    out.json += ",\"story\":";
    out.json += (out.story_ok ? "true" : "false");
    out.json += ",\"campaign\":";
    out.json += (out.campaign_ok ? "true" : "false");
    out.json += ",\"dub\":";
    out.json += (out.dub_ok ? "true" : "false");
    out.json += ",\"ui_layout\":";
    out.json += (out.ui_layout_ok ? "true" : "false");
    out.json += "},\"sprite_pack\":";
    out.json += (is_classic_json_object_balanced(sprite_json) ? sprite_json : "{}");
    out.json += ",\"audio_pack\":";
    out.json += (is_classic_json_object_balanced(audio_json) ? audio_json : "{}");
    out.json += ",\"mod_pack\":";
    out.json += (is_classic_json_object_balanced(mod_pack_json) ? mod_pack_json : "{}");
    out.json += ",\"story\":";
    out.json += (is_classic_json_object_balanced(story_json) ? story_json : "{}");
    out.json += ",\"campaign\":";
    out.json += (is_classic_json_object_balanced(campaign_json) ? campaign_json : "{}");
    out.json += ",\"dub\":";
    out.json += (is_classic_json_object_balanced(dub_json) ? dub_json : "{}");
    out.json += ",\"ui_layout\":";
    out.json += (is_classic_json_object_balanced(ui_layout_json) ? ui_layout_json : "{}");
    out.json += "}";
    return out;
}

inline const std::string& format_classic_all_self_checks_json(const ClassicAllSelfChecksReport& report) noexcept {
    return report.json;
}

} // namespace captain
