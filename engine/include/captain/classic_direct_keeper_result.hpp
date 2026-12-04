#pragma once
#include "captain/classic_direct_keeper_session.hpp"

namespace captain {
// Direct-origin55/57/59/592 and615..617. Validate independently, without
// inventing a flight/area adapter or recursing through global validation.
bool is_classic_direct_keeper_result(const PhaseSessionState&) noexcept;
void validate_classic_direct_keeper_result(const PhaseSessionState&);
struct ClassicDirectKeeperShotScriptObservation {
    // Actual inputs read inside12 at82BA/82E5, not its final RNG pair.
    // Direction must agree with the owning RecoveryContext062C byte.
    std::optional<std::uint8_t> direction62c{};
    std::optional<std::uint8_t> random_second{};
};
struct ClassicDirectKeeperResultObservation {
    std::optional<FieldEncounterPresentation> presentation{};
    // Actual post-script pair, separate from822C's conditional813F sample.
    std::optional<std::array<std::uint8_t,2>> post_script_random{};
    std::optional<ClassicDirectKeeperShotScriptObservation> shot_script{};
};
struct ClassicDirectKeeperResultAdvance {
    PhaseSessionState state;
    std::vector<ControlPresentationRequest> presentation{};
    bool side_music_requested=false;
};
//614: one10 acknowledgement followed by immediate XP/stun/dispatch.822C
// selects444/target442 for0/1,445/target441 for2..4, before any transfer.
// A masked-zero effect consumes no813F sample; a nonzero mask consumes one.
// U shot classification owns612/616 before12; Z dribble owns612/43B/C
// before13. Result1/2 stop8BDF,3 stops genuine57/C633,4 stops94CF.
// Contact metadata becomes archived history when later612/616/441/442
// writers run; physical619 and typed32 remain owned without a61C debit.
ClassicDirectKeeperResultAdvance acknowledge_classic_direct_keeper_result(
    const PhaseSessionState&,const ShotContent&,const ClassicDirectKeeperResultObservation&);
// Qualified55 before12. The actual subtype/result guard owns whether its
//82BA callback runs. That callback consumes direction62C/E3, updates443 and
// classifies the owning five-way table before the selected alias operation.
// Goal XP follows the actual resulting scorer, never a fixed8340 callback.
ClassicDirectKeeperResultAdvance acknowledge_classic_direct_keeper_shot_finish(
    const PhaseSessionState&,const ShotContent&,const ClassicDirectKeeperResultObservation&);
//615 before13: normal0/1 to goal,2 to8BDF. No additional damage callbacks.
// The rare44C-sign/owner20 script71 branch remains a separate capability.
ClassicDirectKeeperResultAdvance acknowledge_classic_direct_keeper_dribble_finish(
    const PhaseSessionState&,const ShotContent&,const ClassicDirectKeeperResultObservation&);
}
