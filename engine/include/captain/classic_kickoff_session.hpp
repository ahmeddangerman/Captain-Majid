#pragma once

namespace captain {
struct PhaseSessionState;
bool is_saved_classic_kickoff(const PhaseSessionState&) noexcept;
void validate_saved_classic_kickoff(const PhaseSessionState&);
}
