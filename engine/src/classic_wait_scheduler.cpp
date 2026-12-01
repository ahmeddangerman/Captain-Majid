#include "captain/classic_wait_scheduler.hpp"

#include <stdexcept>

namespace captain {
namespace {

void advance_completed_immediate_steps(ClassicWaitQueue& queue) {
    while (queue.cursor < queue.steps.size()) {
        const auto& step = queue.steps[queue.cursor];
        if (step.requires_acknowledgement || step.remaining_frames > 0u) {
            break;
        }
        ++queue.cursor;
    }
}

std::uint32_t step_xorshift32(std::uint32_t state) {
    if (state == 0u) {
        throw std::invalid_argument("Provisional wait scheduler requires a nonzero demo_rng seed");
    }
    state ^= state << 13u;
    state ^= state >> 17u;
    state ^= state << 5u;
    return state;
}

const ClassicScheduledStep& require_active_countdown(const ClassicWaitQueue& queue) {
    const auto* active = queue.current();
    if (!active || active->request.kind != ControlPresentationKind::wait_frames ||
        active->requires_acknowledgement || active->request.id == 0u ||
        active->remaining_frames == 0u || active->remaining_frames > active->request.id) {
        throw std::invalid_argument("Frame step requires a valid active wait_frames countdown");
    }
    return *active;
}

} // namespace

ClassicWaitQueue build_classic_wait_queue(
    const std::vector<ControlPresentationRequest>& requests,
    bool gate_scripts) {
    ClassicWaitQueue queue{};
    queue.steps.reserve(requests.size());
    for (const auto& req : requests) {
        ClassicScheduledStep step{};
        step.request = req;
        if (req.kind == ControlPresentationKind::wait_frames) {
            if (req.id == 0u) {
                throw std::invalid_argument("wait_frames presentation request requires nonzero frame count");
            }
            step.remaining_frames = req.id;
        } else if (gate_scripts && req.kind == ControlPresentationKind::script) {
            step.requires_acknowledgement = true;
        }
        queue.steps.push_back(step);
    }
    advance_completed_immediate_steps(queue);
    return queue;
}

ClassicWaitQueue acknowledge_classic_wait_presentation(const ClassicWaitQueue& queue) {
    const auto* active = queue.current();
    if (!active || !active->requires_acknowledgement) {
        throw std::invalid_argument("Current scheduler step is not awaiting presentation acknowledgement");
    }
    ClassicWaitQueue next = queue;
    next.steps[next.cursor].requires_acknowledgement = false;
    advance_completed_immediate_steps(next);
    return next;
}

ObservedWaitQueueStepResult step_classic_wait_queue_observed(
    const ClassicWaitQueue& queue,
    const ObservedAnnouncementWaitCursor& wait_cursor,
    const std::optional<ObservedAnnouncementWaitFrame>& observation) {
    const auto& active = require_active_countdown(queue);
    if (wait_cursor.remaining_frames != active.remaining_frames) {
        throw std::invalid_argument("Observed wait cursor must match the active queue countdown");
    }

    auto next_cursor = advance_observed_announcement_wait_frame(wait_cursor, observation);
    ClassicWaitQueue next_queue = queue;
    --next_queue.steps[next_queue.cursor].remaining_frames;
    advance_completed_immediate_steps(next_queue);
    return {std::move(next_queue), std::move(next_cursor)};
}

ProvisionalWaitQueueStepResult step_classic_wait_queue_provisional(
    const ClassicWaitQueue& queue,
    const FieldPhaseState& field,
    std::uint32_t demo_rng,
    const RuntimeRandomMemory& random_memory,
    std::optional<std::uint8_t> random_index,
    bool random_values_known) {
    require_active_countdown(queue);

    const std::uint32_t next_rng = step_xorshift32(demo_rng);

    ProvisionalWaitQueueStepResult result{};
    result.queue = queue;
    --result.queue.steps[result.queue.cursor].remaining_frames;
    advance_completed_immediate_steps(result.queue);

    result.field = field;
    result.demo_rng = next_rng;
    result.field.random_first = static_cast<std::uint8_t>(next_rng & 0xFFu);
    result.field.random_second = static_cast<std::uint8_t>((next_rng >> 8u) & 0xFFu);

    result.random_memory = random_memory;
    result.random_index = random_index;
    result.random_values_known = random_values_known;
    invalidate_unmodeled_random_frame_inputs(
        result.random_memory, result.random_index, result.random_values_known);
    project_field_random_memory(result.field, result.random_memory);
    return result;
}

} // namespace captain
