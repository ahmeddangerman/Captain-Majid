#pragma once
#include "captain/classic_keeper_event_tail.hpp"
#include "captain/clearance_race.hpp"

namespace captain {
//606..608 have independent validation; no recursion through global validation.
bool is_classic_keeper_event_recovery(const PhaseSessionState&) noexcept;
void validate_classic_keeper_event_recovery(const PhaseSessionState&);
struct ClassicKeeperEventRecoveryAdvance {
    PhaseSessionState state;
    std::vector<ControlPresentationRequest> presentation{};
    std::optional<BoundaryRestartKind> restart{};
    std::optional<std::uint8_t> winner{};
    unsigned rounds=0;
};
//600/609 must have an exhausted nonempty prefix, or count0 with arbitrary raw616.
// E60E sets distance4. DE96/DF29 performs only the actual candidate race;
// the first CE08 stat load retires prepared32. No whole-field C606, clock,
// RNG, flight or presentation postcondition is inferred. Timeout requests52
// at606. A winner is positioned at608 before801E, without premature28/62.
ClassicKeeperEventRecoveryAdvance race_keeper_event_ball(const PhaseSessionState&,const ShotContent&);
//606 requires actual52 P and separate post52 E2/E3. Stops607 before8BE5.
ClassicKeeperEventRecoveryAdvance acknowledge_keeper_event_timeout(const PhaseSessionState&,
    const FieldEncounterPresentation&,std::optional<std::array<std::uint8_t,2>> random_values={});
//604 enters8BDF and jitters once.607 enters8BE5 directly, without jitter.
// Interior recovery runs C606 once, requires its observed532 and retires32,
// then recovers/positions the owner and stops608 before801E. Outside604
// reports its restart at608 without C606 or fabricated ball fractions.
ClassicKeeperEventRecoveryAdvance recover_keeper_event_ball(const PhaseSessionState&,const ShotContent&,
    std::optional<std::uint8_t> observed_motion532={});
//605 already ran C606. Observe its scheduler532 without repeating movement.
ClassicKeeperEventRecoveryAdvance continue_keeper_event_interception(const PhaseSessionState&,
    std::optional<std::uint8_t> observed_motion532={});
//608 actual801E area test precedes any28/62. Only goal-area65 is owned here;
// a nonarea input rejects atomically. Selection overwrites active601 only,
// preserving inactive tails, all raw HDC/616/612 and physical action aliases.
ClassicKeeperEventRecoveryAdvance enter_keeper_event_area(const PhaseSessionState&);
}
