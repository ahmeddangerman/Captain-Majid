#pragma once

#include "captain/practice_match.hpp"

namespace captain {

struct RebirthScenario;

enum class PracticeChallengeStatus { active=0, completed=1, missed=2 };
enum class PracticeChallengeType { passes=0, recoveries=1, goals=2 };
enum class PracticeChallengeDeadline { halftime, full_time };

// The objective observes resolved match events. It cannot change match rules or possession.
class PracticeChallenge {
public:
 static constexpr unsigned maximum_target=100;

 explicit PracticeChallenge(unsigned target,PracticeChallengeType type=PracticeChallengeType::passes);
 void apply(const PracticeTickEvents&,PracticeChallengeDeadline deadline=PracticeChallengeDeadline::halftime);
 unsigned target() const { return target_; }
 PracticeChallengeType type() const { return type_; }
 unsigned completed() const { return completed_; }
 PracticeChallengeStatus status() const;

private:
 unsigned target_;
 PracticeChallengeType type_;
 unsigned completed_=0;
 bool expired_=false;
};

using PracticePassChallenge=PracticeChallenge;

struct PracticeTeamStatistics {
 unsigned passes=0;
 unsigned shots=0;
 unsigned tackles=0;
 unsigned interceptions=0;
 unsigned saves=0;
 unsigned fouls=0;
};

struct PracticeSeries {
 // These built-in fixtures are part of the series recording format.
 static constexpr unsigned fixture_count=3;
 static constexpr unsigned minimum_fixtures=2, maximum_fixtures=12;
 unsigned wins=0;
 unsigned draws=0;
 unsigned losses=0;
 std::shared_ptr<const std::vector<PracticeLineup>> schedule{};
 unsigned played() const { return wins+draws+losses; }
 unsigned count() const { return schedule ? static_cast<unsigned>(schedule->size()) : fixture_count; }
 bool complete() const { return played()==count(); }
 unsigned fixture_number(const PracticeMatch& match) const {
  return played()+(match.phase()==PracticePhase::full_time ? 0u : 1u);
 }
 PracticeMatch start_fixture(unsigned half_seconds,unsigned number,PracticeRules,
                             PracticeControllers controllers=PracticeControllers::solo,
                             PracticePassOrder pass_order=PracticePassOrder::bidirectional) const;
};

struct PracticeRun {
 PracticeMatch match;
 std::optional<PracticeChallenge> challenge{};
 std::array<PracticeTeamStatistics,2> statistics{};
 std::optional<PracticeSeries> series{};
 std::shared_ptr<const RebirthScenario> rebirth{};
 unsigned rebirth_points() const;
 PracticeChallengeDeadline challenge_deadline() const;

 static PracticeRun start_series(unsigned half_seconds,std::optional<PracticeChallenge> challenge={},
                                 std::vector<PracticeLineup> schedule={},PracticeRules rules=PracticeRules::prototype,
                                 PracticeControllers controllers=PracticeControllers::solo,
                                 PracticePassOrder pass_order=PracticePassOrder::bidirectional);
 PracticeTickEvents tick(ClientButtonSample home,ClientButtonSample away={});
 std::string checkpoint() const;
};

}
