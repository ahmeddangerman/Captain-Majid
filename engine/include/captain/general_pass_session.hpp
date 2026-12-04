#pragma once
#include "captain/shot_content.hpp"
#include "captain/ball_flight_session.hpp"
#include "captain/clearance_race.hpp"
#include "captain/area_shot_terminal.hpp"
namespace captain {
struct GeneralPassPresentation {
 std::uint8_t facing=0,motion=0;
 // Original0469 is presentation scratch aliased with XPslot10's high byte.
 // Only an explicit observation may replace it at a display boundary.
 std::optional<std::uint8_t> display_flags{};
 // One actual8677 invocation in the owning script11.
 std::optional<std::uint8_t> effect_random_first{};
};
struct GeneralPassObservation {
 std::optional<std::array<std::uint8_t,2>> random_values{};
 std::optional<GeneralPassPresentation> presentation{};
};
struct GeneralPassComparison {
 std::uint8_t defender=0,defense_action=2;
 FieldDefenderPreparationResult preparation{};
 DefenderContactResult contact{};
};
// Original 888D pair selection: action1/defense2 pair6; action3/defense2 pair14.
// Missing action-specific content and non-pass flight flags reject, never fallback.
const PassFlightComparisonContent& general_pass_comparison_content(std::uint8_t attack_action,
 std::uint8_t flight_flag,const ShotContent&);
GeneralPassComparison compare_general_pass_defender(const PhaseSessionState&,
 std::uint8_t defender,std::uint8_t flight_flag,const ShotContent&);
enum class GeneralPassContactRoute { next_defender,loop_complete,blocked_ball,intercepted,added_time,period_end };
struct GeneralPassContactAdvance {
 PhaseSessionState state;
 ClockContinuation clock=ClockContinuation::ready;
 GeneralPassContactRoute route=GeneralPassContactRoute::loop_complete;
};
struct GeneralFlightResultTail {
 PhaseSessionState state;
 ClockContinuation clock=ClockContinuation::ready;
};
// Shared88A8 result effects through its clock operation. Cursor/prefix routing
// belongs to the caller. The defensive action is explicit: E616's defense2
// does not derive from the retained0624 flight flag.
GeneralFlightResultTail apply_general_flight_result_tail(const PhaseSessionState&,
 const GeneralPassComparison&,std::uint8_t defense_action,const ShotContent&);
// Original nonterminal8877..888A, result2 through81ED, result3 through88E5.
// Source carries the active original selected prefix/cursor. No script or RNG step.
GeneralPassContactAdvance finish_general_pass_contact(const PhaseSessionState&,
 const GeneralPassComparison&,const ShotContent&);
// Resume the already-applied XP/loss/clock result after explicit added-time
// presentation. Uses retained result/id/cursor/prefix, never repeats those effects.
GeneralPassContactAdvance resume_general_pass_contact_after_clock(const PhaseSessionState&,const ShotContent&);
// Later-flight888D: ordinary shot action0/flag0 uses the actual flight slot0
// defense action0; pass/one-two action1/3/flag1 retains its dedicated defense2
// comparison. No energy debit, script acknowledgement or scheduling is inferred.
GeneralPassComparison compare_general_flight_defender(const PhaseSessionState&,
 std::uint8_t defender,std::uint8_t flight_flag,const ShotContent&);
GeneralPassContactAdvance finish_general_flight_contact(const PhaseSessionState&,
 const GeneralPassComparison&,std::uint8_t flight_flag,const ShotContent&);
// Actual script11 invokes8677 once before the numeric XP/loss/clock tail.
// The caller supplies that invocation's E2 independently of final E2/E3.
GeneralPassContactAdvance acknowledge_general_flight_contact(const PhaseSessionState&,
 const GeneralPassComparison&,std::uint8_t flight_flag,const ShotContent&,
 std::optional<std::uint8_t> effect_random_first={});
GeneralPassContactAdvance resume_general_flight_contact_after_clock(const PhaseSessionState&,
 std::uint8_t flight_flag,const ShotContent&);
struct GeneralPassReception {
 PhaseSessionState state;
 BallTrajectoryContext trajectory;
};
// DE6C..DE79/E6EC numeric receipt. Does not execute presentation/control or clear
// original 0612/0616/061B/043D residue. Field/trajectory fractions are preserved.
GeneralPassReception receive_general_pass(const PhaseSessionState&,
 const BallTrajectoryContext&,std::uint8_t recipient);
struct GeneralOneTwoReturn {
 PhaseSessionState state;
 std::uint8_t recipient=0,destination=0;
};
// OriginalDFEE..E023: move original runner by byte(move_flags<<3), negate
// for side11, add to CURRENT X with byte wrap, then unsigned clamp48..207.
GeneralOneTwoReturn prepare_general_one_two_return(const PhaseSessionState&,std::uint8_t partner);
struct GeneralPassRecovery {
 PhaseSessionState state;
 BallTrajectoryContext trajectory;
 std::optional<BoundaryRestartKind> restart{};
};
// Original8BDF jitter/boundary dispatch then8BE5 movement/stationary owner.
GeneralPassRecovery recover_general_blocked_pass(const PhaseSessionState&,
 const BallTrajectoryContext&,const ShotContent&);
struct GeneralPassRace {
 PhaseSessionState state;
 BallTrajectoryContext trajectory;
 FieldLooseBallRaceResult race;
};
// DE96..DF0D or DED4. Winner placement is numeric; timeout remains pending.
// Byte distance0 intentionally wraps in the original countdown, never a cap5.
GeneralPassRace race_general_free_pass(const PhaseSessionState&,
 const BallTrajectoryContext&,std::uint8_t distance,const ShotContent&);
}
