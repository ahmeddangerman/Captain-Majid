#pragma once
#include "captain/match_runtime.hpp"

namespace captain {
// Native presentation acknowledgements do not execute a hardware NMI.
MatchStepResult step_classic_period_runtime(const MatchRuntimeState&,const MatchInput&,const MatchContent&);
MatchStepResult step_classic_kickoff_runtime(const MatchRuntimeState&,const MatchInput&,const MatchContent&);
}
