#pragma once
#include "captain/period_session.hpp"
#include <cstdint>
#include <optional>

namespace captain {
struct ClassicLifecyclePeriodObservation {
    std::optional<MatchScoreContext> score{};
    std::optional<std::uint16_t> kickoff_display_travel{};
    std::optional<std::uint8_t> special_flags{};
    // Actual owning field-task1C sample, independent of host/control input.
    std::optional<std::uint8_t> kickoff_field_task_held1c{};
};
// Saved dispatch provenance takes precedence over the new current period.
// Explicit legacy context can establish absent observations, never override
// known ones.629 remains opaque;95F5 random belongs to the PK operation.
ClassicPeriodSessionInput make_saved_classic_period_input(const PhaseSessionState&,
    const ClassicLifecyclePeriodObservation& = {},
    const std::optional<ClassicPeriodSessionInput>& legacy_context = {});

struct ClassicPeriodDispatchCommit {
    ClassicMatchLifecycleContext lifecycle;
    std::optional<std::uint8_t> stage26_written{};
};
// Input is the pre-operation observed_period_dispatch state. The caller
// applies the returned metadata to the actual transition result, and owns
// any reported26 store. Neither score nor AGY state is mutated here.
ClassicPeriodDispatchCommit commit_classic_period_dispatch(const PhaseSessionState&,
    const ClassicPeriodSessionInput&,const ClassicPeriodResolution&);

// Input is the owning observed_interval_restart, before final kickoff.
// Proved unchanged44F/2B knowledge survives retirement of dispatch history.
ClassicMatchLifecycleContext finish_classic_period_interval(const PhaseSessionState&);
}
