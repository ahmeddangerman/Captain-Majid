#pragma once
#include "captain/field_encounter_session.hpp"

namespace captain {
bool is_classic_keeper_event_tail(const PhaseSessionState&) noexcept;
// Independent owner for600..605 and its stopped clock; never recurses into
// global validation.
void validate_classic_keeper_event_tail(const PhaseSessionState&);
//598/E5CC through the proved inside8CA4 return, E5E9 cell calculation and
//616 reset only when600 is nonzero. An empty prefix retains raw616.
//Outside dispatch remains an atomic unsupported boundary here.
PhaseSessionState begin_keeper_event_contacts(const PhaseSessionState&);
struct ClassicKeeperEventContactAdvance {
    PhaseSessionState state;
    bool prefix_complete=false;
    std::vector<ControlPresentationRequest> presentation{};
    ClockContinuation clock=ClockContinuation::ready;
};
//600 scans actual retained HDC action5 intents, skipping keeper IDs. A match
//coalesces selector5/current44E, saturating LOW32+4 and888D pair6, then stops
//at601 before the real script11 ACK. HDC intent5 is not physical043D2.
//An exhausted scan stays600/cursor==count and returns prefix_complete=true;
//count0 completes without reading choices/content or changing raw616.
//it does not clear600/601, run88A8, invent a race or fabricate active flight.
ClassicKeeperEventContactAdvance compare_next_keeper_event_contact(const PhaseSessionState&,const ShotContent&);
// Actual script11 sees043B1 and returns without8677/822C/8150 callbacks.
// Effect observations are therefore unconsumed and reject. Shared88A8 numeric
// XP/loss/status/clock commits once. Nonterminal603 stops before E603 INC616;
// result2 clears only600 at604/8BDF; result3 runs C606 once to605/C60F.
ClassicKeeperEventContactAdvance acknowledge_keeper_event_contact(const PhaseSessionState&,
    const FieldEncounterPresentation&,const ShotContent&);
//602 already committed the result tail. This ACK cannot apply it a second time.
ClassicKeeperEventContactAdvance resume_keeper_event_contact_clock(const PhaseSessionState&,const ShotContent&);
//603 owns the caller's E603 increment; keep600/601/elapsed/HDC unchanged.
ClassicKeeperEventContactAdvance advance_keeper_event_contact(const PhaseSessionState&);
}
