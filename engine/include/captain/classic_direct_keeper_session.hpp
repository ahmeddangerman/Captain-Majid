#pragma once
#include "captain/action_menu.hpp"
#include "captain/field_encounter_session.hpp"

namespace captain {
struct BallVelocityContent;
// LIFE route3 at prefix611, selector2 return612, human18/confirmed19,
// ready613/prepared20, GK preparation508, numeric509 and postcheck614.
// This owner is independent of the legacy fixture-specific direct-GK states.
// Validation does not recurse through validate_phase_session.
bool is_saved_classic_direct_keeper(const PhaseSessionState&) noexcept;
void validate_saved_classic_direct_keeper(const PhaseSessionState&);
// Input is the real goal_area_action16 boundary after E27D cleared615/62D.
// Write621=3,600=1,601[0]=opposingGK and442=opposingGK only. Preserve raw601
// tails, HDC,043D/43E,616/612,44E, power/cost and semantic32 knownness.
// Transfer a represented61A from keeper_area exactly once before retiring that
// logical area owner. An already retained61A stays with its existing owner.
// Stop at direct_keeper_entry611: no AI, script49, C600,8F72 or clock work.
PhaseSessionState begin_classic_direct_keeper(const PhaseSessionState&);

//611 ->612 actual C54B selector2. Away field AI uses profile+4 adaptive field
// rows and the common final-action law; home GK AI uses profile+6/category2.
// Side0 writes43D/E and HDC slot0 only, retaining43B/C. Side11 writes43B/C
// and an actual chosen target, retaining43D/HDC. Never inject chosen outputs.
// No32 writer, energy debit, presentation or clock is implied by this result.
PhaseSessionState choose_classic_direct_keeper_ai(const PhaseSessionState&,const ShotContent&);
struct ClassicDirectKeeperMenuContent {
    ActionMenuContent actions{};
    // D359[3]/D35C[3], separate from the home attack D706/D700 tables.
    // A missing provider remains unsupported for the away human-GK menu.
    std::optional<std::array<std::uint8_t,2>> human_keeper_labels{};
};
//612 -> real human menu18 requires actual coalesced presentation; request49
// then C600 common/role displays. Clear62D/628/cursor61E; side11 also clears
//43E. Retain the home menu's old43B/C until the real human selection writer.
// C600/UI profile work, rather than the CD77/86F6 gate, retires semantic32.
// Inactive area_defense.pressed is not physical061E and is not cleared here.
ActionMenuResult open_classic_direct_keeper_menu(const PhaseSessionState&,const ClassicDirectKeeperMenuContent&,
    std::optional<FieldEncounterPresentation> actual_menu_presentation={});
// Fresh001E only: lowest Dpad bit is processed before A. Reserved255 and
// away action2 with raw GK type other than34 ignore that direction, retaining
// a previous selection for A. No B cancellation. Use HOME directions[3]/
// icons, or AWAY Z's route3 row plus the seven D548 home_keeper_icons.
// Writes the role's43B or43D and active61E/61F only, never HDC/620/cached
// pressed/43C/43E/power/cost/32/energy/RNG/P. Confirmation stops19 before
// chooser/stat loading, CC46, attack preparation or any presentation ACK.
ActionMenuResult poll_classic_direct_keeper_menu(const PhaseSessionState&,std::uint8_t pressed,
    const ShotContent&);
// HOME19 D67C/D684 and D717 only. Delegate the real route3 state to the
// existing field-attack special menu/inspection helpers; no energy or61C
// power update. Generic chooser polling and shot normalization remain the
// existing session_special_move APIs under this qualified owner.
PhaseSessionState begin_classic_direct_keeper_attack_menu(const PhaseSessionState&,const ShotContent&);
PhaseSessionState inspect_classic_direct_keeper_attack_menu(const PhaseSessionState&,const ShotContent&);
PhaseSessionState cancel_classic_direct_keeper_attack_menu(const PhaseSessionState&);
ActionMenuResult begin_classic_direct_keeper_pass_target(const PhaseSessionState&);
PhaseSessionState cancel_classic_direct_keeper_pass_target(const PhaseSessionState&);
PhaseSessionState confirm_classic_direct_keeper_pass_target(const PhaseSessionState&,
    std::optional<std::uint8_t> recipient_index={});
PhaseSessionState finish_classic_direct_keeper_pass_target(const PhaseSessionState&);
// Complete an accepted HOME shot/dribble handler to actual 8718/phase 613.
// Shot subtype 17 (clearing 449/44A via normalize_session_special_shot) and
// repeat shot subtype 18 (flags448 != 0) also return here; unconsumed
// first-use 18 remains blocked cleanly behind its story continuation.
PhaseSessionState finish_classic_direct_keeper_attack_menu(const PhaseSessionState&,
    std::optional<FieldEncounterPresentation> actual_return_presentation={});
// Direct 1A:8722 -> script 24 -> 1E:DE52 pass flight handoff for both HOME and AWAY.
ActionMenuResult launch_classic_direct_keeper_pass_flight(const PhaseSessionState&,
    const AreaShotFlightPosition&,const ShotContent&,const PassDistanceContent&,const BallVelocityContent&);
// AWAY19 CC46/C600 closure to8718/613: actual P, no D67C/catalog/D717.
// Unknown graphics32 remains unknown. Neither completion runs8F72.
PhaseSessionState acknowledge_classic_direct_keeper_confirmation(const PhaseSessionState&,
    std::optional<FieldEncounterPresentation> actual_cc46_presentation={});
// Actual613/8718 ->20/871B. One8F72 computes energy/power/effect/flags/cost
// and owning base32 from explicit preparation-time E2/E3. C54B selector6
// clears entry carry; no incoming host carry is consumed or accepted.
// No GK loader, comparison,8E33, result VM, C606, XP or clock operation.
SessionAttackResult prepare_classic_direct_keeper_attack(const PhaseSessionState&,const ShotContent&,
    std::optional<std::array<std::uint8_t,2>> actual_preparation_random={});
struct ClassicDirectKeeperDefensePreparation {
    PhaseSessionState state;
    FieldDefenderPreparationResult preparation{};
    EnergyResult energy{};
};
//20/871B ->508/873A: actual selector8 stats plus one8FF3. Supports shot0/
//dribble2 against ordinary direct GK5/6. Defensive energy uses attacking
//side/action/subtype, skipping side0, never charging the actor again.
ClassicDirectKeeperDefensePreparation prepare_classic_direct_keeper_defense(const PhaseSessionState&,const ShotContent&);
struct ClassicDirectKeeperComparisonObservation {
    std::optional<std::array<std::uint8_t,2>> random_values{};
    // Actual062B is the timer-subtraction operand;05FF is a different byte.
    // Presence is mandatory even when a particular zero timer masks it.
    std::optional<std::uint8_t> retained62b{};
};
struct ClassicDirectKeeperDefenseComparison {
    PhaseSessionState state;
    GoalkeeperResult comparison{};
};
//508 ->509/8771: ratio64/mode4 variation, h shot0/1 or Y dribble4/5
// and87DD cuts. The strength roll uses actual menu route621, not mode4.
// Current critical43E is independent from the previously stored HDC subtype.
// The rolled-strength quarter owns619/contact.loss, without debiting61C.
// Establish the observed physical62B, rejecting a contradictory known byte.
// No8E33, result VM, XP, energy or status operation occurs here.
ClassicDirectKeeperDefenseComparison compare_classic_direct_keeper_defense(const PhaseSessionState&,const ShotContent&,
    const ClassicDirectKeeperComparisonObservation& actual_comparison={});
//509 ->614/8774: direct8E33 is unconditional, without the field617 gate.
// GK5/6 are not exempt. Return script10 metadata before any VM/callback or
// result reward/dispatch; keep numeric classifier0..3 distinct from foul4.
ActionMenuResult postcheck_classic_direct_keeper_defense(const PhaseSessionState&);
}
