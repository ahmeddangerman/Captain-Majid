#pragma once
namespace captain {
struct PhaseSessionState;
// Lifecycle home route1 target331/confirmed332 ownership only. Later pass
// preparation and legacy route2 retain their separate admission rules.
bool is_saved_classic_home_pass_target(const PhaseSessionState&) noexcept;
void validate_saved_classic_home_pass_target(const PhaseSessionState&);
}
