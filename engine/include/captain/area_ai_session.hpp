#pragma once
#include "captain/phase_session.hpp"
#include "captain/ai_action_candidate.hpp"
#include "captain/shot_content.hpp"
#include "captain/defender_outcome.hpp"
namespace captain {
struct AreaAction6DestinationContent { std::array<std::array<std::uint8_t,2>,8> positions{}; };
PhaseSessionState continue_session_area_action6(const PhaseSessionState& input,std::uint8_t facing,std::uint8_t motion,const AreaAction6DestinationContent& content,const ExperienceContent* experience);
PhaseSessionState continue_session_area_action4(const PhaseSessionState& input,std::uint8_t facing,std::uint8_t motion,const ExperienceContent* experience);
PhaseSessionState begin_session_area_action4_encounters(const PhaseSessionState& input);
PhaseSessionState continue_session_area_action4_control(const PhaseSessionState& input);
PhaseSessionState begin_session_area_action4_keeper(const PhaseSessionState& input);
PhaseSessionState acknowledge_session_area_action4_keeper(const PhaseSessionState& input,std::uint8_t facing,std::uint8_t motion);
PhaseSessionState prepare_session_area_action4_keeper(const PhaseSessionState& input,std::uint16_t cost,std::uint16_t power);
PhaseSessionState spend_session_area_action4_keeper_stamina(const PhaseSessionState& input);
PhaseSessionState compare_session_area_action4_keeper(const PhaseSessionState& input,std::uint16_t captured_attack_power,std::uint8_t captured_attack_action,std::uint8_t captured_attack_subtype,std::uint8_t captured_adjustment);
PhaseSessionState acknowledge_session_area_action4_keeper_result(const PhaseSessionState& input);
PhaseSessionState recover_session_sampled_keeper_result4_action(const PhaseSessionState& input,const ExperienceContent& experience);
PhaseSessionState advance_session_sampled_keeper_result4_extra_time(const PhaseSessionState& input);
PhaseSessionState prepare_session_sampled_keeper_result4_action(const PhaseSessionState& input,std::uint8_t action,std::uint8_t subtype,std::uint8_t context,std::uint16_t cost,std::uint16_t power);
PhaseSessionState acknowledge_session_sampled_keeper_result4_formation(const PhaseSessionState& input,const FieldPhaseState& captured);
PhaseSessionState route_session_sampled_keeper_result4(const PhaseSessionState& input,bool captured_carry,std::uint8_t captured_side);
PhaseSessionState continue_session_area_action4_keeper_result0_goal(const PhaseSessionState& input);
PhaseSessionState prepare_session_area_action4_keeper_result0_goal(const PhaseSessionState& input,const ExperienceContent& experience);
PhaseSessionState continue_session_area_action4_keeper_result(const PhaseSessionState& input,std::uint8_t captured_attack_action,const ExperienceContent& experience);
PhaseSessionState advance_session_area_action4_keeper_result1_jitter(const PhaseSessionState& input);
PhaseSessionState route_session_area_action4_keeper_result1_restart(const PhaseSessionState& input);
PhaseSessionState prepare_session_area_action4_keeper_restart(const PhaseSessionState& input,std::uint8_t captured_recipient,std::uint8_t captured_action,std::uint8_t captured_subtype,std::uint8_t captured_choice);
PhaseSessionState acknowledge_session_area_action4_restart_formation(const PhaseSessionState& input,const FieldPhaseState& captured);
struct AreaAction4RestartFormationContent { std::array<std::uint8_t,22> cells{}; std::uint8_t owner_cell=0; };
PhaseSessionState compute_session_area_action4_restart_formation(const PhaseSessionState& input,const AreaAction4RestartFormationContent& content);
PhaseSessionState prepare_session_area_action4_restart_power(const PhaseSessionState& input,bool captured_carry,const ShotContent& content);
PhaseSessionResult advance_session_area_action4_restart_clock(const PhaseSessionState& input);
PhaseSessionState resume_session_area_action4_restart_added_time(const PhaseSessionState& input);
PhaseSessionState dispatch_session_area_action4_restart(const PhaseSessionState& input);
PhaseSessionState acknowledge_session_area_action4_restart_pass(const PhaseSessionState& input);
struct AreaDispatchPreview { FieldPhaseResult movement; std::uint8_t route; };
struct AreaResultDispatch {
 PhaseSessionState state;
 FieldPhaseResult movement;
 std::optional<ExperienceRewardResult> reward{};
 std::uint8_t route=0;
 bool request_possession_sound=false;
};
// Before the original result dispatch, advance the ordinary field movement only.
// Route0 continues the attack, route2 enters loose-ball recovery, route3 enters
// the original terminal handler. Caller owns any later state transition.
AreaDispatchPreview preview_area_result_dispatch(const PhaseSessionState&,const ShotContent&);
AreaResultDispatch advance_session_area_result_dispatch(const PhaseSessionState&,const ShotContent&);
struct PreparedAreaDefender { FieldDefenderPreparationResult preparation; EnergyResult energy; };
PreparedAreaDefender prepare_area_defender(const FieldPlayerRecord&,std::uint8_t attack,
 std::uint8_t attack_subtype,std::uint8_t variant,std::uint8_t defense,
 std::uint8_t defense_subtype,const ShotContent&);
struct PreparedAreaContact { PreparedAreaDefender defender; DefenderContactResult comparison; };
PreparedAreaContact compare_area_defender(const FieldPlayerRecord&,std::uint8_t attack,
 std::uint8_t attack_subtype,std::uint8_t variant,std::uint8_t defense,
 std::uint8_t defense_subtype,std::uint16_t incoming,std::uint8_t first,
 std::uint8_t second,const ShotContent&);
// Original opponent-area shot dispatch before any comparison or presentation.
bool opponent_area_shot_skips_defender(std::uint8_t defender_id,std::uint8_t defense_action);
// Controlled numeric comparison for a normal opponent area shot against a home
// field defender using defense action 3; does not advance presentation or RNG.
PreparedAreaContact compare_opponent_area_shot_defender(const FieldPlayerRecord&,
 std::uint8_t attack_subtype,std::uint8_t variant,std::uint16_t incoming,
 std::uint8_t first,std::uint8_t second,std::uint8_t game_mode,const ShotContent&);
// General bank26 normal-shot loop after its explicit announcement/wait. This
// does not supply original frames or random inputs, and is not a live runtime hook.
// Skips consume no stamina/XP/time. Compared results include the unconditional
// area postcompare check; the separate field path's bit7 gate does not apply.
ActionMenuResult step_session_opponent_area_shot_defender(const PhaseSessionState&,const ShotContent&);
// Presentation can change facing/motion differently by result and script. The
// caller must supply the observed post-presentation values; no script is run here.
PhaseSessionState acknowledge_session_opponent_area_shot_contact_result(const PhaseSessionState&,
 std::uint8_t captured_facing,std::uint8_t captured_motion);
struct OpponentAreaShotDefenderAdvance {
 ActionMenuResult next;
 std::optional<DefenderRoute> terminal_route{};
};
// After explicit result presentation: retain the pending terminal-handler entry
// for results2/3/4, or move to the next slot/prefix clock. Result3/action3 is the
// original deflected-ball continuation, not action2's immediate owner transfer.
OpponentAreaShotDefenderAdvance advance_session_opponent_area_shot_defender(const PhaseSessionState&);
// Numeric preview before original area result dispatch; elapsed is supplied by
// the original-derived action table. This does not advance the saved phase.
ContactPreludeResult calculate_area_prefix_clock(const PhaseSessionState&,std::uint8_t elapsed);
PhaseSessionResult advance_session_area_prefix_clock(const PhaseSessionState&,std::uint8_t elapsed);
PhaseSessionResult advance_profiled_area_prefix_clock(const PhaseSessionState&,const ShotContent&);
PhaseSessionState resume_session_area_prefix_clock(const PhaseSessionState&);
ActionMenuResult present_session_area_contact_result(const PhaseSessionState&);
ActionMenuResult advance_session_area_defender(const PhaseSessionState&);
ActionMenuResult skip_session_area_defender(const PhaseSessionState&);
PhaseSessionResult advance_session_area_contact_clock(const PhaseSessionState&,const ContactPreludeContent&);
PhaseSessionState resume_session_area_contact_clock(const PhaseSessionState&);
PhaseSessionState resolve_session_area_defender(const PhaseSessionState&,const ShotContent&);
ActionMenuResult announce_prepared_area_defenders(const PhaseSessionState&,std::uint8_t facing);
ActionMenuResult begin_prepared_area_defense(const PhaseSessionState&);
PhaseSessionState prepare_session_area_attack(const PhaseSessionState&,const ShotContent&);
PreparedAttackResult prepare_opponent_area_action(const FieldPlayerRecord& player,
 std::uint8_t action,std::uint8_t variant,std::uint8_t subtype,std::uint8_t first,
 std::uint8_t second,const ShotContent& content);
PhaseSessionState choose_session_area_action(const PhaseSessionState&,const AiAreaChoiceContent&);
}
