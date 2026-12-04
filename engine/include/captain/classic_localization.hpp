#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace captain {
struct PhaseSessionState;

enum class ClassicLanguage : std::uint8_t {
    english = 0,
    arabic = 1,
    japanese = 2
};

enum class ClassicDirectionSlot : std::uint8_t {
    right = 0,
    left = 1,
    down = 2,
    up = 3
};

enum class ClassicActionMenuKind : std::uint8_t {
    attack = 0,
    keeper_save = 1,
    field_defense = 2,
    area_field_defense = 3,
    area_keeper_defense = 4
};

enum class ClassicBannerKind : std::uint8_t {
    play_in_progress = 0,
    kickoff,
    your_possession,
    opponent_possession,
    choose_action,
    choose_pass_target,
    choose_teammate,
    choose_defense,
    choose_keeper_action,
    shot_placeholder,
    defender_placeholder,
    goal,
    halftime,
    full_time,
    paused,
    play_stopped,
    replay_playing,
    replay_paused,
    replay_ended,
    restart_comparison,
    restart_result,
    restart_editor_options,
    restart_editor_player,
    restart_editor_move,
    restart_options,
    restart_tactics,
    choose_move,
    insufficient_stamina
};

struct ClassicChromeText {
    bool right_to_left = false;
    std::wstring_view game_title;
    std::wstring_view live_subtitle;
    std::wstring_view replay_subtitle;
    std::wstring_view clock_prefix;
    std::wstring_view open_play_controls;
    std::wstring_view menu_controls;
    std::wstring_view replay_controls;
    std::wstring_view pass_target_help;
    std::wstring_view teammate_chooser_help;
    std::wstring_view defenders_set_prompt;
    std::wstring_view confirm_each_choice_hint;
    std::wstring_view checkpoint_hint;
    std::wstring_view legend_line;
    std::wstring_view placeholder_Subline;
};

// Parses CLI/config codes ("en", "english", "ar", "arabic", "ja", "jp", "japanese").
std::optional<ClassicLanguage> parse_classic_language(std::string_view code);
std::optional<ClassicLanguage> parse_classic_language(std::wstring_view code);
constexpr bool is_classic_rtl(ClassicLanguage language) noexcept {
    return language == ClassicLanguage::arabic;
}

ClassicChromeText classic_chrome_text(ClassicLanguage language);
std::wstring_view classic_banner_text(ClassicBannerKind kind, ClassicLanguage language);
std::wstring_view classic_direction_label(ClassicDirectionSlot slot, ClassicLanguage language);
std::wstring classic_action_label(ClassicActionMenuKind menu, std::uint8_t action_code, ClassicLanguage language);
std::wstring classic_special_move_label(unsigned ordinal,ClassicLanguage language);
std::wstring_view classic_special_move_help(ClassicLanguage language);

// Formatted dynamic HUD labels with bidirectional-safe numeric embedding for Arabic RTL.
std::wstring classic_clock_text(std::uint16_t remaining, ClassicLanguage language);
std::wstring classic_score_text(std::optional<std::uint8_t> home_goals,
                                std::optional<std::uint8_t> away_goals,
                                ClassicLanguage language);
std::wstring classic_controlled_player_text(std::uint8_t player_id, bool ball_carrier, ClassicLanguage language);
std::wstring classic_player_slot_text(std::uint8_t player_id, ClassicLanguage language);
std::wstring classic_restart_style_text(unsigned style, ClassicLanguage language);
std::wstring_view classic_restart_editor_option_text(bool done,ClassicLanguage language);
std::wstring_view classic_restart_editor_help(ClassicBannerKind stage,ClassicLanguage language);
std::wstring_view classic_restart_editor_empty_text(ClassicLanguage language);
std::wstring classic_restart_editor_move_text(std::uint8_t player_id,ClassicLanguage language);
std::wstring_view classic_restart_option_text(bool tactics,ClassicLanguage language);
std::wstring_view classic_restart_tactics_notice(ClassicLanguage language);
std::wstring classic_restart_duel_text(std::uint8_t attack,std::uint8_t keeper,
                                      std::optional<std::uint8_t> result,ClassicLanguage language);
std::wstring classic_defender_order_text(unsigned index_one_based, unsigned total, ClassicLanguage language);
std::wstring classic_replay_step_text(std::uint64_t current_step, std::uint64_t total_steps, ClassicLanguage language);
struct ClassicLifecycleText {
    std::wstring title,help;
    std::vector<std::wstring> rows;
};
std::optional<ClassicLifecycleText> classic_lifecycle_text(const PhaseSessionState&,ClassicLanguage);

} // namespace captain
