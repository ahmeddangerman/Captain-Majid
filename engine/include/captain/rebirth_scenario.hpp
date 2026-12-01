#pragma once

#include "captain/practice_run.hpp"

namespace captain {

// The built-in lineup number is shared with PracticeMatch. Objective text uses UTF-8.
struct RebirthScenario {
 unsigned half_seconds=0;
 PracticeChallengeType trigger=PracticeChallengeType::passes;
 unsigned target=0;
 unsigned reward=0;
 PracticeOpenPlayRules rules;
 bool goalkeepers=false;
 std::array<std::string,3> descriptions; // English, Arabic, Japanese.
 unsigned lineup=1;
 PracticeChallengeDeadline deadline=PracticeChallengeDeadline::halftime;
};

PracticeRun start_rebirth(std::istream& scenario,std::optional<PracticeLineup> fixture={});
void write_rebirth_scenario(std::ostream&,const RebirthScenario&);
std::wstring decode_rebirth_description(std::string_view);

}
