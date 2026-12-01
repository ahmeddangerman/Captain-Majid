#pragma once

#include "captain/practice_run.hpp"
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

class PracticePlayback;

enum class PracticeLanguage { english, arabic, japanese };
enum class PracticeSetupField { lineup, duration, language, challenge, rules, mode, saved_match, count };

struct PracticeSetup {
 unsigned lineup=1;
 unsigned half_seconds=30;
 PracticeLanguage language=PracticeLanguage::english;
 PracticeSetupField field=PracticeSetupField::lineup;
 std::optional<PracticeChallenge> challenge{};
 std::vector<PracticeLineup> imported_lineups{};
 std::array<bool,3> available_languages{true,true,true};
 bool has_saved_match=false;
 bool series=false;
 std::filesystem::path fixed_schedule{};
 std::vector<std::filesystem::path> schedule_catalog{};
 unsigned schedule_choice=0;
 PracticeRules rules=PracticeRules::prototype;
 PracticeControllers controllers=PracticeControllers::solo;
 bool mode_selectable=false;

 void use_series() { series=true; field=shows(PracticeSetupField::lineup) ? PracticeSetupField::lineup : PracticeSetupField::duration; }
 std::wstring_view title() const;
 bool tick(ClientButtonSample buttons,bool choose_language=true);
 bool can_choose_language() const { return available_languages[1] || available_languages[2]; }
 bool shows(PracticeSetupField,bool choose_language=true) const;
 bool resume_selected() const { return has_saved_match && field==PracticeSetupField::saved_match; }
 const PracticeLineup& selected_lineup() const;
 const std::filesystem::path& selected_schedule() const;
 PracticeRun start() const;
};

struct PracticeSetupText {
 static constexpr auto field_count=static_cast<unsigned>(PracticeSetupField::count);
 bool right_to_left=false;
 std::array<std::wstring_view,field_count> labels;
 std::array<std::wstring,field_count> values;
 std::wstring_view controls;
};

struct PracticeStatLine {
 std::wstring_view label;
 std::array<std::wstring,2> values;
};

struct PracticeViewText {
 bool right_to_left=false;
 std::wstring_view title;
 std::wstring matchup;
 std::wstring timer;
 std::wstring series_fixture;
 std::wstring series_record;
 std::wstring match_rules;
 std::wstring_view heading;
 std::wstring help;
 std::wstring_view notice;
 std::wstring_view challenge_title;
 std::wstring challenge_detail;
 std::wstring objective;
 std::wstring reward;
 std::array<std::wstring_view,2> statistic_columns{};
 std::array<PracticeStatLine,6> statistics{};
 unsigned statistic_count=0;
 std::wstring_view controls;
 std::wstring_view paused_title;
 std::wstring_view paused_help;
 std::wstring_view stopped_title;
};

enum class PracticeCompletionReport { none, finished, outcome };
// A caller may use the desktop client's exit status to show the next scene.
int practice_completion_status(const PracticeMatch&,ClientButtonSample,PracticeCompletionReport);
PracticeViewText practice_view_text(const PracticeMatch&,PracticeLanguage);
PracticeViewText practice_view_text(const PracticeRun&,PracticeLanguage,bool continue_after_match=false);
PracticeViewText practice_playback_text(const PracticePlayback&,PracticeLanguage);
std::wstring pass_outcome_text(PassOutcome,PracticeLanguage);
PracticeSetupText practice_setup_text(const PracticeSetup&);
std::wstring_view practice_title(PracticeLanguage language);
std::wstring_view rebirth_title(PracticeLanguage language);
std::wstring_view practice_series_title(PracticeLanguage language);
std::wstring_view practice_playback_title(PracticeLanguage language,bool rebirth=false);
std::wstring practice_shared_title(const PracticeRun&,PracticeLanguage,bool away);
std::wstring_view practice_waiting_for_player(PracticeLanguage);
std::wstring_view practice_reconnect_help(PracticeLanguage);

}
