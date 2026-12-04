#pragma once

#include "captain/classic_result.hpp"

namespace captain {

enum class ClassicPeriodEvent { tick, presentation_complete };

// Legacy sessions require explicit0027/044F observations. New lifecycle
// sessions retain their owning facts and immutable consumed dispatch source.
struct ClassicPeriodSessionInput {
    ClassicMatchPeriod finished_period = ClassicMatchPeriod::first_half;
    ClassicOriginalPeriodContext original{};
    std::optional<MatchScoreContext> captured_score{};
    std::optional<std::uint16_t> kickoff_display_travel{};
    // $044B is outside the interval clear. Supply it when scheduling was not
    // captured; an observation must agree with any saved scheduling byte.
    std::optional<std::uint8_t> captured_special_flags{};
    // Constant original1C observed over the admitted DAC9 header field tasks.
    // A host acknowledgement alone does not establish this controller byte.
    std::optional<std::uint8_t> kickoff_field_task_held1c{};
};

struct PeriodSessionResult {
    PhaseSessionState state;
    std::optional<ClassicPeriodResolution> resolution{};
    std::vector<ControlPresentationRequest> presentation{};
};

bool is_classic_period_session_phase(FieldSessionPhase phase) noexcept;
bool is_classic_period_end_phase(FieldSessionPhase phase) noexcept;
void validate_classic_period_session(const PhaseSessionState& state);
bool is_classic_interval_kickoff(const PhaseSessionState& state) noexcept;

// $DA98 requests display 51. Each later transition needs an explicit
// acknowledgement, which supplies no NMI, sound, or inferred travel writes.
// The period and score are consumed at the dispatcher. Result and shootout
// endpoints expose the verified route and await their own implementation.
PeriodSessionResult transition_classic_period_session(
    const PhaseSessionState& input,
    ClassicPeriodEvent event,
    const ClassicPeriodSessionInput& transition,
    const FieldPlayerProfiles& field_profiles,
    const GoalkeeperProfiles& keeper_profiles,
    const WorldStepContent* world_step);

} // namespace captain
