#pragma once
#include "captain/reference_random.hpp"
#include "captain/field_phase.hpp"
#include <array>
#include <cstdint>
#include <optional>
namespace captain {
// Values are usable only where known is true. No sound or RAM is synthesized.
struct RuntimeRandomMemory {
 std::array<std::uint8_t,2048> bytes{};
 std::array<bool,2048> known{};
};
struct RuntimeRandomProvenance {
 std::optional<std::uint8_t> index{};
 bool values_known=false;
};
// After an unmodeled original frame, discard knownness for every RAM address
// sampled by the random routine. Re-project field bytes only after the native
// field is synchronized. The index is also marked unknown; caller owns the
// E2/E3 state provenance in the two-argument form. The three-argument form also
// marks E2/E3 unknown. Stored RAM values are unchanged.
void invalidate_unmodeled_random_frame_inputs(RuntimeRandomMemory&,std::optional<std::uint8_t>& random_index);
void invalidate_unmodeled_random_frame_inputs(RuntimeRandomMemory&,std::optional<std::uint8_t>& random_index,bool& random_values_known);
// Refresh known field bytes, invalidating unrepresented bytes in $0300..$03ff.
void project_field_random_memory(const FieldPhaseState&,RuntimeRandomMemory&);
std::optional<ReferenceRandomResult> advance_runtime_random(
 ReferenceRandomState state,const RuntimeRandomMemory& memory,bool incoming_carry);
// Also requires explicit E2/E3 value provenance and a matching known index.
std::optional<ReferenceRandomResult> advance_tracked_runtime_random(
 ReferenceRandomState state,const RuntimeRandomMemory& memory,const RuntimeRandomProvenance&,bool incoming_carry);

// Diagnostic observation cursor only: no live scheduler, sound update or frame
// inference. Every step requires newly supplied, sequentially identified RAM and
// field observations bracketing exactly one random update. A caller must not
// relabel an old capture with a new observation number.
struct ObservedAnnouncementWaitFrame {
 std::uint64_t observation=0;
 std::optional<FieldPhaseState> field{};
 RuntimeRandomMemory memory{};
 RuntimeRandomProvenance provenance{};
 std::optional<bool> incoming_carry{};
 bool models_single_random_update=false;
};
struct ObservedAnnouncementWaitCursor {
 FieldPhaseState field{};
 RuntimeRandomProvenance provenance{};
 std::uint32_t remaining_frames=0;
 std::uint64_t next_observation=0;
};
ObservedAnnouncementWaitCursor begin_observed_announcement_wait(
 const FieldPhaseState&,const RuntimeRandomProvenance&,std::uint32_t remaining_frames,std::uint64_t first_observation=0);
// Rejects missing/unmodeled/stale observations without changing either input.
// Represented field bytes are projected; explicitly captured unrepresented
// player/sound/tail bytes are usable only for this supplied frame.
ObservedAnnouncementWaitCursor advance_observed_announcement_wait_frame(
 const ObservedAnnouncementWaitCursor&,const std::optional<ObservedAnnouncementWaitFrame>&);
}
