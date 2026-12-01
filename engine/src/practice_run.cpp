#include "captain/practice_run.hpp"
#include "captain/rebirth_scenario.hpp"
#include <stdexcept>

namespace captain {

PracticeChallenge::PracticeChallenge(unsigned target,PracticeChallengeType type) : target_(target),type_(type) {
 if(!target || target>maximum_target) {
  constexpr std::array messages{"Pass challenge requires 1 to 100 completed passes",
                                "Recovery challenge requires 1 to 100 ball recoveries",
                                "Goal challenge requires 1 to 100 goals"};
  throw std::invalid_argument(messages.at(static_cast<unsigned>(type)));
 }
}

void PracticeChallenge::apply(const PracticeTickEvents& events,PracticeChallengeDeadline deadline) {
 if(events.boundary==PracticeBoundaryEvent::rematch || events.boundary==PracticeBoundaryEvent::next_fixture) {
  completed_=0;
  expired_=false;
  return;
 }
 if(expired_)return;
 if(completed_<target_ && events.play && events.play->home_team) {
  const auto play=events.play->kind;
  switch(type_) {
  case PracticeChallengeType::passes:
   if(play==PracticePlayEventKind::pass_completed)++completed_;
   break;
  case PracticeChallengeType::recoveries:
   if(play==PracticePlayEventKind::tackle || play==PracticePlayEventKind::interception)++completed_;
   break;
  case PracticeChallengeType::goals:
   if(play==PracticePlayEventKind::goal)++completed_;
   break;
  }
 }
 const auto whistle=deadline==PracticeChallengeDeadline::full_time ? PracticeBoundaryEvent::full_time : PracticeBoundaryEvent::halftime;
 if(events.boundary==whistle)expired_=true;
}

PracticeChallengeStatus PracticeChallenge::status() const {
 if(completed_==target_)return PracticeChallengeStatus::completed;
 return expired_ ? PracticeChallengeStatus::missed : PracticeChallengeStatus::active;
}

PracticeMatch PracticeSeries::start_fixture(unsigned half_seconds,unsigned number,PracticeRules rules,
                                            PracticeControllers controllers,PracticePassOrder pass_order) const {
 if(schedule)return PracticeMatch(half_seconds,schedule->at(number-1),rules,controllers,pass_order);
 return PracticeMatch(half_seconds,number,rules,controllers,pass_order);
}

PracticeRun PracticeRun::start_series(unsigned half_seconds,std::optional<PracticeChallenge> challenge,
                                     std::vector<PracticeLineup> schedule,PracticeRules rules,
                                     PracticeControllers controllers,PracticePassOrder pass_order) {
 PracticeSeries series;
 if(!schedule.empty()) {
  if(schedule.size()<PracticeSeries::minimum_fixtures || schedule.size()>PracticeSeries::maximum_fixtures)
   throw std::invalid_argument("Practice series schedules require 2 to 12 fixtures");
  // Validate every fixture before a series can be played or recorded.
  for(const auto& lineup:schedule)(void)PracticeMatch(half_seconds,lineup,rules,controllers,pass_order);
  series.schedule=std::make_shared<const std::vector<PracticeLineup>>(std::move(schedule));
 }
 auto match=series.start_fixture(half_seconds,1,rules,controllers,pass_order);
 return {std::move(match),challenge,{},std::move(series)};
}

PracticeTickEvents PracticeRun::tick(ClientButtonSample home,ClientButtonSample away) {
 constexpr unsigned confirm=128;
 PracticeTickEvents events;
 const auto confirmed=(home.pressed&confirm) || (match.local_versus() && (away.pressed&confirm));
 if(series && match.phase()==PracticePhase::full_time && confirmed) {
  const bool complete=series->complete();
  match=series->start_fixture(match.half_seconds(),complete ? 1 : series->played()+1,
                              match.rules(),match.controllers(),match.pass_order());
  if(complete)series->wins=series->draws=series->losses=0;
  events.boundary=complete ? PracticeBoundaryEvent::rematch : PracticeBoundaryEvent::next_fixture;
 } else {
  events=match.tick(home,away,rebirth ? rebirth->rules : PracticeOpenPlayRules{});
  if(series && events.boundary==PracticeBoundaryEvent::full_time) {
   switch(*match.result()) {
   case PracticeResult::home_win:++series->wins;break;
   case PracticeResult::draw:++series->draws;break;
   case PracticeResult::away_win:++series->losses;break;
   }
  }
 }
 if(challenge)challenge->apply(events,challenge_deadline());
 if(events.boundary==PracticeBoundaryEvent::rematch || events.boundary==PracticeBoundaryEvent::next_fixture)statistics={};
 if(events.play) {
  auto& team=statistics[events.play->home_team ? 0 : 1];
  switch(events.play->kind) {
  case PracticePlayEventKind::pass_completed:++team.passes;break;
  case PracticePlayEventKind::shot_attempted:++team.shots;break;
  case PracticePlayEventKind::tackle:++team.tackles;break;
  case PracticePlayEventKind::interception:++team.interceptions;break;
  case PracticePlayEventKind::keeper_parry:
  case PracticePlayEventKind::keeper_save:++team.saves;break;
  case PracticePlayEventKind::foul:++team.fouls;break;
  case PracticePlayEventKind::goal:
  case PracticePlayEventKind::ball_out:
  case PracticePlayEventKind::keeper_claim:
  case PracticePlayEventKind::shot_missed:break;
  }
 }
 return events;
}

unsigned PracticeRun::rebirth_points() const {
 return rebirth && challenge && challenge->status()==PracticeChallengeStatus::completed ? rebirth->reward : 0;
}

PracticeChallengeDeadline PracticeRun::challenge_deadline() const {
 return rebirth ? rebirth->deadline : PracticeChallengeDeadline::halftime;
}

std::string PracticeRun::checkpoint() const {
 auto state=match.checkpoint();
 if(challenge)state+=" "+std::to_string(challenge->completed())+" "+std::to_string(static_cast<unsigned>(challenge->status()));
 if(rebirth)state+=" "+std::to_string(rebirth_points());
 if(series)state+=" "+std::to_string(series->fixture_number(match))+" "+std::to_string(series->wins)+" "+
  std::to_string(series->draws)+" "+std::to_string(series->losses);
 return state;
}

}
