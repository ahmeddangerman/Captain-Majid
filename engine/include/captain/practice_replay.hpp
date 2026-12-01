#pragma once

#include "captain/practice_run.hpp"
#include <functional>

namespace captain {

struct PracticeReplay {
 PracticeRun run;
 std::uint64_t ticks=0;
};

// Record the client samples that actually reach tick(), including neutral ticks.
void write_practice_replay_header(std::ostream&,const PracticeRun&);
void write_practice_replay_tick(std::ostream&,ClientButtonSample home,const PracticeRun&,ClientButtonSample away={});
using PracticeReplayObserver=std::function<void(std::uint64_t,const PracticeMatch&)>;
using PracticeReplayEventObserver=std::function<void(std::uint64_t,const PracticeRun&,const PracticeTickEvents&)>;
using PracticeReplayInputObserver=std::function<void(std::uint64_t,ClientButtonSample,ClientButtonSample)>;
// With a tick limit, leave the stream immediately after that validated tick.
// The observers receive the initial state and every verified tick in order.
PracticeReplay replay_practice(std::istream&,std::optional<std::uint64_t> at_tick=std::nullopt,
                              const PracticeReplayObserver& observe={},
                              const PracticeReplayEventObserver& observe_events={},
                              const PracticeReplayInputObserver& observe_inputs={});

}
