#pragma once

#include "captain/control_session.hpp"
#include "captain/runtime_random.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace captain {

struct ClassicScheduledStep {
    ControlPresentationRequest request{};
    // For wait_frames requests, counts remaining video frames; for script/display requests
    // requiring explicit paint gating, waits until acknowledged before advancing.
    std::uint16_t remaining_frames = 0;
    bool requires_acknowledgement = false;
};

struct ClassicWaitQueue {
    std::vector<ClassicScheduledStep> steps{};
    std::size_t cursor = 0;

    bool complete() const noexcept { return cursor >= steps.size(); }
    const ClassicScheduledStep* current() const noexcept {
        return cursor < steps.size() ? &steps[cursor] : nullptr;
    }
};

// Builds a scheduler queue from emitted ControlPresentationRequests.
// wait_frames entries populate remaining_frames = request.id (zero rejects);
// script entries optionally require explicit paint acknowledgement when gate_scripts is true.
ClassicWaitQueue build_classic_wait_queue(
    const std::vector<ControlPresentationRequest>& requests,
    bool gate_scripts = false);

// Acknowledges a gated presentation step (e.g., after WM_PAINT / SDL_RenderPresent).
ClassicWaitQueue acknowledge_classic_wait_presentation(const ClassicWaitQueue& queue);

struct ObservedWaitQueueStepResult {
    ClassicWaitQueue queue{};
    ObservedAnnouncementWaitCursor wait_cursor{};
};

// Consumes one explicitly captured random-update/countdown observation on an active
// wait_frames step (delegating to advance_observed_announcement_wait_frame). This
// does not execute or infer NMI, controllers, other jobs, or bank-12 sound. Each
// fresh observation must supply the original CPU carry and current sampled RAM.
// The cursor describes this active request only; its remaining count must match.
ObservedWaitQueueStepResult step_classic_wait_queue_observed(
    const ClassicWaitQueue& queue,
    const ObservedAnnouncementWaitCursor& wait_cursor,
    const std::optional<ObservedAnnouncementWaitFrame>& observation);

struct ProvisionalWaitQueueStepResult {
    ClassicWaitQueue queue{};
    FieldPhaseState field{};
    std::uint32_t demo_rng = 0;
    RuntimeRandomMemory random_memory{};
    std::optional<std::uint8_t> random_index{};
    bool random_values_known = false;
};

// Advances one provisional frame on an active wait_frames step for MatchTimingMode::provisional_demo:
// explicitly invalidates original RNG/RAM provenance so provisional countdowns never masquerade as
// original-verified NES sound/NMI frames, advances 32-bit xorshift once, and refreshes field projection.
ProvisionalWaitQueueStepResult step_classic_wait_queue_provisional(
    const ClassicWaitQueue& queue,
    const FieldPhaseState& field,
    std::uint32_t demo_rng,
    const RuntimeRandomMemory& random_memory,
    std::optional<std::uint8_t> random_index,
    bool random_values_known);

} // namespace captain
