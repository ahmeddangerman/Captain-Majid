#pragma once
#include "captain/special_move_phase.hpp"

namespace captain {
struct SpecialShotStoryStep {
    PhaseSessionState state;
    std::vector<ControlPresentationRequest> presentation{};
};
SpecialShotStoryStep normalize_session_special_shot(const PhaseSessionState&);
// The caller owns the actual70 acknowledgement and current random samples.
SpecialShotStoryStep prepare_session_scripted_shot(const PhaseSessionState&,const ShotContent&);
// Direct85AC/85E3 only, ending before the requested48 acknowledgement.
SpecialShotStoryStep register_session_scripted_goal(const PhaseSessionState&,MatchScoreContext baseline,const ShotContent&);
}
