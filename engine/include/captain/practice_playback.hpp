#pragma once

#include "captain/practice_run.hpp"
#include "captain/playback_control.hpp"
#include <vector>

namespace captain {

class PracticePlayback {
public:
 explicit PracticePlayback(std::istream&);

 const PracticeRun& run() const { return states_[tick_]; }
 const PracticeMatch& match() const { return run().match; }
 std::uint64_t tick() const { return tick_; }
 std::uint64_t last_tick() const { return states_.size()-1; }
 bool playing() const { return playing_; }
 std::optional<PassOutcome> pass_outcome() const;

 void control(PlaybackControl);
 void seek(std::uint64_t);
 void advance(unsigned ticks);
 void pause() { playing_=false; }

private:
 void rewind(unsigned ticks);
 void step_forward(unsigned ticks);

 std::vector<PracticeRun> states_;
 std::vector<std::size_t> match_events_;
 struct PassNotice {
  std::size_t tick;
  std::optional<PassOutcome> outcome;
 };
 std::vector<PassNotice> pass_notices_;
 std::size_t tick_=0;
 bool playing_=false;
};

}
