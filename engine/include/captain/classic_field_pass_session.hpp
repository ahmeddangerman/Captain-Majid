#pragma once
namespace captain {
struct PhaseSessionState;
// Typed lifecycle flight ownership, independent of player/profile samples.
// Tuple-free control350 belongs to its separate control-entry owner.
bool is_saved_classic_field_pass(const PhaseSessionState&) noexcept;
void validate_saved_classic_field_pass(const PhaseSessionState&);
}
