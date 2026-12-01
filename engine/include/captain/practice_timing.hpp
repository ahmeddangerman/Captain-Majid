#pragma once

#include "captain/practice_match.hpp"
#include <chrono>

namespace captain {

class PracticeTickSchedule {
public:
 using Clock=std::chrono::steady_clock;
 static constexpr auto interval=std::chrono::milliseconds(1000/PracticeMatch::ticks_per_second);

 explicit PracticeTickSchedule(Clock::time_point now=Clock::now()) : next_(now+interval) {}

 void reset(Clock::time_point now) { next_=now+interval; }
 Clock::time_point next_deadline() const { return next_; }

 // Recover brief frame delays while bounding the amount of play after a long stall.
 unsigned take(Clock::time_point now) {
  if(now<next_)return 0;
  constexpr unsigned max_ticks=5;
  const auto due=1+(now-next_)/interval;
  if(due>max_ticks) {
   reset(now);
   return max_ticks;
  }
  next_+=due*interval;
  return static_cast<unsigned>(due);
 }

private:
 Clock::time_point next_;
};

}
