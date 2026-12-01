#include "captain/practice_playback.hpp"
#include "captain/practice_replay.hpp"
#include <algorithm>
#include <stdexcept>

namespace captain {

PracticePlayback::PracticePlayback(std::istream& input) {
 bool objective_was_complete=false;
 replay_practice(input,std::nullopt,{},[this,&objective_was_complete](std::uint64_t tick,const PracticeRun& run,const PracticeTickEvents& events) {
  const bool objective_complete=run.rebirth && run.challenge && run.challenge->status()==PracticeChallengeStatus::completed;
  if((objective_complete && !objective_was_complete) || events.boundary || (events.play && (events.play->kind==PracticePlayEventKind::goal ||
      events.play->kind==PracticePlayEventKind::ball_out || events.play->kind==PracticePlayEventKind::keeper_parry ||
      events.play->kind==PracticePlayEventKind::foul || events.play->kind==PracticePlayEventKind::keeper_claim)))
   match_events_.push_back(static_cast<std::size_t>(tick));
  objective_was_complete=objective_complete;
  if(events.pass_outcome || events.boundary)
   pass_notices_.push_back({static_cast<std::size_t>(tick),events.pass_outcome});
  states_.push_back(run);
 });
}

std::optional<PassOutcome> PracticePlayback::pass_outcome() const {
 const auto next=std::upper_bound(pass_notices_.begin(),pass_notices_.end(),tick_,
                                 [](std::size_t tick,const PassNotice& notice) { return tick<notice.tick; });
 if(next==pass_notices_.begin())return std::nullopt;
 const auto& notice=*(next-1);
 if(tick_-notice.tick>=pass_notice_seconds*PracticeMatch::ticks_per_second)return std::nullopt;
 return notice.outcome;
}

void PracticePlayback::seek(std::uint64_t tick) {
 if(tick>last_tick())throw std::out_of_range("Practice replay ends before tick "+std::to_string(tick));
 tick_=static_cast<std::size_t>(tick);
 pause();
}

void PracticePlayback::rewind(unsigned ticks) {
 tick_-=std::min<std::size_t>(tick_,ticks);
}

void PracticePlayback::step_forward(unsigned ticks) {
 tick_+=std::min<std::size_t>(states_.size()-1-tick_,ticks);
}

void PracticePlayback::advance(unsigned ticks) {
 if(!playing_)return;
 step_forward(ticks);
 if(tick()==last_tick())pause();
}

void PracticePlayback::control(PlaybackControl command) {
 if(command==PlaybackControl::toggle) {
  if(playing_)pause();
  else if(last_tick()) {
   if(tick()==last_tick())tick_=0;
   playing_=true;
  }
  return;
 }
 pause();
 switch(command) {
 case PlaybackControl::toggle:break;
 case PlaybackControl::backward_tick:rewind(1);break;
 case PlaybackControl::forward_tick:step_forward(1);break;
 case PlaybackControl::backward_second:rewind(PracticeMatch::ticks_per_second);break;
 case PlaybackControl::forward_second:step_forward(PracticeMatch::ticks_per_second);break;
 case PlaybackControl::previous_match_event: {
  const auto event=std::lower_bound(match_events_.begin(),match_events_.end(),tick_);
  if(event!=match_events_.begin())tick_=*(event-1);
  break;
 }
 case PlaybackControl::next_match_event: {
  const auto event=std::upper_bound(match_events_.begin(),match_events_.end(),tick_);
  if(event!=match_events_.end())tick_=*event;
  break;
 }
 case PlaybackControl::first:tick_=0;break;
 case PlaybackControl::last:tick_=states_.size()-1;break;
 }
}

}
