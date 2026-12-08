#include "captain/defender_selection.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/field_state_io.hpp"
#include "captain/shot_content.hpp"
#include "captain/area_ai_session.hpp"
#include "captain/recovery_session.hpp"
#include "captain/control_session.hpp"
#include "captain/control_travel.hpp"
#include "captain/session_shot.hpp"
#include "captain/staged_shot.hpp"
#include "captain/selected_dispatch.hpp"
#include "captain/capture_clearance.hpp"
#include "captain/clearance_race.hpp"
#include "captain/clearance_handoff.hpp"
#include "captain/restart_route.hpp"
#include "captain/restart_options.hpp"
#include "captain/attack_clock.hpp"
#include "captain/approach_session.hpp"
#include "captain/ball_flight_session.hpp"
#include "captain/pass_distance.hpp"
#include "captain/pass_target.hpp"
#include "captain/keeper_session.hpp"
#include "captain/keeper_save_session.hpp"
#include "captain/goal_session.hpp"
#include "captain/goal_foul_session.hpp"
#include "captain/foul_wall_session.hpp"
#include "captain/prepared_field_shot.hpp"
#include "captain/classic_original_campaign_progression.hpp"
#include "captain/classic_original_roster_progression.hpp"
#include "captain/classic_fixture_roster.hpp"
#include "captain/classic_fixture_content.hpp"
#include "captain/kickoff_session.hpp"
#include "captain/classic_direct_keeper_result.hpp"
#include "captain/keeper_outcome_session.hpp"
#include "captain/classic_keeper_event_tail.hpp"
#include "captain/classic_keeper_event_recovery.hpp"
#include "captain/classic_keeper_control_session.hpp"
#include "captain/classic_direct_keeper_session.hpp"
#include "captain/classic_area_dribble_session.hpp"
#include "captain/special_flight_session.hpp"
#include "captain/special_shot_story.hpp"
#include "captain/special_move_phase.hpp"
#include "captain/home_area_shot_session.hpp"
#include "captain/classic_away_area_menu_session.hpp"
#include "captain/classic_area_menu_session.hpp"
#include "captain/opponent_area_shot_session.hpp"
#include "captain/area_shot_continuation.hpp"
#include "captain/area_shot_pipeline.hpp"
#include "captain/boundary_restart_session.hpp"
#include "captain/boundary_restart_content.hpp"
#include "captain/period_session.hpp"
#include "captain/period_runtime.hpp"
#include "captain/classic_penalty_launch.hpp"
#include "captain/classic_lifecycle.hpp"
#include "captain/classic_original_penalty_session.hpp"
#include "captain/classic_match_completion.hpp"
#include "captain/completion_runtime.hpp"
#include "captain/classic_campaign_cleanup.hpp"
#include "captain/general_pass_session.hpp"
#include "captain/classic_special_moves.hpp"
#include "captain/classic_field_attack_choice.hpp"
#include "captain/field_encounter_session.hpp"
#include "captain/classic_field_pass_session.hpp"
#include "captain/classic_home_pass_target_session.hpp"
#include "captain/classic_control_history.hpp"
#include "captain/classic_wait_scheduler.hpp"
#include "captain/match_save.hpp"
#include "captain/special_move_selection.hpp"
#include "captain/special_move_session.hpp"
#include "captain/shot_sequence.hpp"
#include "captain/shot_scene.hpp"
#include <array>
#include <cctype>
#include <cstdint>
#include <iomanip>
#include <charconv>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace {
std::uint8_t number(const std::string& token) {
    unsigned value = 0;
    const auto parsed = std::from_chars(token.data(), token.data() + token.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != token.data() + token.size() || value > 255)
        throw std::invalid_argument("Expected a byte from0 through255");
    return static_cast<std::uint8_t>(value);
}
const char* phase_name(captain::FieldSessionPhase phase) {
    switch (phase) {
    case captain::FieldSessionPhase::direct_keeper_prepared: return "direct goalkeeper prepared";
    case captain::FieldSessionPhase::direct_keeper_compared: return "direct goalkeeper compared";
    case captain::FieldSessionPhase::direct_keeper_outlet_control_entry: return "direct goalkeeper outlet control entry";
    case captain::FieldSessionPhase::direct_keeper_outlet_received: return "direct goalkeeper outlet received";
    case captain::FieldSessionPhase::direct_keeper_outlet_flight: return "direct goalkeeper outlet flight";
    case captain::FieldSessionPhase::direct_keeper_outlet_target: return "direct goalkeeper outlet target";
    case captain::FieldSessionPhase::direct_keeper_outlet_pass: return "direct goalkeeper outlet pass";
    case captain::FieldSessionPhase::direct_keeper_outlet_placed: return "direct goalkeeper outlet placed";
    case captain::FieldSessionPhase::direct_keeper_outlet_chosen: return "direct goalkeeper outlet chosen";
    case captain::FieldSessionPhase::direct_keeper_possession: return "direct goalkeeper possession";
    case captain::FieldSessionPhase::player8_area_keeper_chosen: return "player8 goal-area goalkeeper chosen";
    case captain::FieldSessionPhase::player8_area_shot_prepared: return "player8 goal-area shot prepared";
    case captain::FieldSessionPhase::player8_area_keeper_compared: return "player8 goal-area goalkeeper contact compared";
    case captain::FieldSessionPhase::player8_area_keeper_clocked: return "player8 goal-area goalkeeper contact clocked";
    case captain::FieldSessionPhase::player8_area_keeper_field_moved: return "player8 goal-area goalkeeper contact field moved";
    case captain::FieldSessionPhase::player8_area_recovery_entry: return "player8 goal-area loose ball recovery entry";
    case captain::FieldSessionPhase::player8_area_recovered_owner: return "player8 goal-area loose ball recovered";
    case captain::FieldSessionPhase::player6_area_shot_prepared: return "player6 attacking goal-area shot prepared";
    case captain::FieldSessionPhase::player6_area_shot_clocked: return "player6 attacking goal-area shot clocked";
    case captain::FieldSessionPhase::player6_area_shot_field_moved: return "player6 attacking goal-area shot field moved";
    case captain::FieldSessionPhase::player6_area_shot_dispatch: return "player6 attacking goal-area shot dispatch";
    case captain::FieldSessionPhase::player4_area_keeper_chosen: return "player4 goal-area goalkeeper chosen";
    case captain::FieldSessionPhase::player4_area_shot_prepared: return "player4 goal-area shot prepared";
    case captain::FieldSessionPhase::player4_area_keeper_compared: return "player4 goal-area goalkeeper compared";
    case captain::FieldSessionPhase::player4_area_keeper_clocked: return "player4 goal-area goalkeeper clocked";
    case captain::FieldSessionPhase::player4_area_keeper_field_moved: return "player4 goal-area goalkeeper field moved";
    case captain::FieldSessionPhase::player4_area_recovery_entry: return "player4 goal-area loose ball recovery entry";
    case captain::FieldSessionPhase::player4_area_recovered_owner: return "player4 goal-area loose ball recovered";
    case captain::FieldSessionPhase::player3_area_defender_selection: return "player3 goal-area defender selection";
    case captain::FieldSessionPhase::player3_area_defenders_chosen: return "player3 goal-area defenders chosen";
    case captain::FieldSessionPhase::player3_area_shot_prepared: return "player3 goal-area shot prepared";
    case captain::FieldSessionPhase::player3_area_contact_prepared: return "player3 goal-area defender prepared";
    case captain::FieldSessionPhase::player3_area_contact_compared: return "player3 goal-area defender compared";
    case captain::FieldSessionPhase::player3_area_contact_clocked: return "player3 goal-area defender clocked";
    case captain::FieldSessionPhase::player3_area_prefix_clocked: return "player3 goal-area defense prefix clocked";
    case captain::FieldSessionPhase::player3_area_shot_field_moved: return "player3 goal-area shot field moved";
    case captain::FieldSessionPhase::player3_area_shot_dispatch: return "player3 goal-area shot dispatch";
    case captain::FieldSessionPhase::player3_area_shot_target: return "player3 goal-area shot target";
    case captain::FieldSessionPhase::player3_area_keeper_entry: return "player3 same-cell goalkeeper entry";
    case captain::FieldSessionPhase::player3_area_keeper_ready: return "player3 same-cell goalkeeper ready";
    case captain::FieldSessionPhase::player3_area_keeper_decided: return "player3 same-cell goalkeeper decided";
    case captain::FieldSessionPhase::player3_area_goal_scored: return "player3 same-cell goal scored";
    case captain::FieldSessionPhase::player21_corner_setup: return "player21 corner setup";
    case captain::FieldSessionPhase::player21_corner_position_selected: return "player21 corner position selected";
    case captain::FieldSessionPhase::player21_corner_taker_chosen: return "player21 corner taker chosen";
    case captain::FieldSessionPhase::player21_corner_formation_placed: return "player21 corner formation placed";
    case captain::FieldSessionPhase::player21_corner_clocked: return "player21 corner clocked";
    case captain::FieldSessionPhase::observed_period_display: return "observed period display acknowledgement pending";
    case captain::FieldSessionPhase::observed_period_dispatch: return "observed period return dispatcher pending";
    case captain::FieldSessionPhase::observed_interval_stamina: return "observed interval stamina recovery complete";
    case captain::FieldSessionPhase::observed_interval_restart: return "observed interval kickoff initialization";
    case captain::FieldSessionPhase::player7_shot_defender_prepared: return "player7 shot defender prepared";
    case captain::FieldSessionPhase::player7_shot_defender_compared: return "player7 shot defender compared";
    case captain::FieldSessionPhase::player7_shot_contact_clocked: return "player7 terminal shot contact clocked";
    case captain::FieldSessionPhase::player7_shot_ball_jittered: return "player7 shot loose ball jittered";
    case captain::FieldSessionPhase::player7_shot_recovery_field_moved: return "player7 shot loose ball field moved";
    case captain::FieldSessionPhase::player7_shot_ball_recovered: return "player7 shot loose ball recovered";
    case captain::FieldSessionPhase::player3_one_two_ball_jittered: return "player3 one-two loose ball jittered";
    case captain::FieldSessionPhase::player3_one_two_recovery_field_moved: return "player3 one-two recovery field moved";
    case captain::FieldSessionPhase::player3_one_two_ball_recovered: return "player3 one-two loose ball recovered";
    case captain::FieldSessionPhase::player2_same_cell_pass_timeout: return "player2 same-cell pass timeout; original presentation pending";
    case captain::FieldSessionPhase::player2_same_cell_pass_first_round: return "player2 same-cell pass first round; original random event pending";
    case captain::FieldSessionPhase::player2_same_cell_pass_recovery_moved: return "player2 same-cell pass recovery movement complete";
    case captain::FieldSessionPhase::player2_same_cell_pass_recovered_owner: return "player2 same-cell pass recovered by opponent";
    case captain::FieldSessionPhase::player2_opponent_control_ready: return "opponent20 control prepared";
    case captain::FieldSessionPhase::player2_opponent_clock_pending: return "opponent20 control clock pending";
    case captain::FieldSessionPhase::player2_opponent_field_pending: return "opponent20 field round pending";
    case captain::FieldSessionPhase::player2_opponent_field_complete: return "opponent20 field round complete";
    case captain::FieldSessionPhase::player2_opponent_cell_decision: return "opponent20 cell decision pending";
    case captain::FieldSessionPhase::player2_opponent_action_captured: return "opponent20 observed action captured";
    case captain::FieldSessionPhase::player2_opponent_action_field_pending: return "opponent20 action field round pending";
    case captain::FieldSessionPhase::player2_opponent_action_field_complete: return "opponent20 action field round complete";
    case captain::FieldSessionPhase::player2_opponent_next_cell_decision: return "opponent20 next cell decision pending";
    case captain::FieldSessionPhase::player2_opponent_next_action_captured: return "opponent20 next observed action captured";
    case captain::FieldSessionPhase::player2_opponent_next_field_pending: return "opponent20 next field round pending";
    case captain::FieldSessionPhase::player2_opponent_next_field_complete: return "opponent20 next field round complete";
    case captain::FieldSessionPhase::player2_opponent_fourth_cell_decision: return "opponent20 fourth cell decision pending";
    case captain::FieldSessionPhase::player2_opponent_fourth_action_captured: return "opponent20 fourth observed action captured";
    case captain::FieldSessionPhase::player2_opponent_fourth_field_pending: return "opponent20 fourth field round pending";
    case captain::FieldSessionPhase::player2_opponent_fourth_field_complete: return "opponent20 fourth field round complete";
    case captain::FieldSessionPhase::player2_opponent_pass_cell_decision: return "opponent20 pass cell decision pending";
    case captain::FieldSessionPhase::player2_opponent_pass_choice: return "opponent20 observed pass choice captured";
    case captain::FieldSessionPhase::player2_opponent_pass_prepared: return "opponent20 pass prepared";
    case captain::FieldSessionPhase::player2_opponent_pass_handoff: return "opponent20 pass field handoff";
    case captain::FieldSessionPhase::player2_opponent_pass_field_moved: return "opponent20 pass field movement complete";
    case captain::FieldSessionPhase::player2_opponent_pass_target: return "opponent20 pass target calculated";
    case captain::FieldSessionPhase::player2_opponent_pass_flight_ready: return "opponent20 pass flight ready";
    case captain::FieldSessionPhase::player2_opponent_pass_flight_callback: return "opponent20 pass flight defender callback";
    case captain::FieldSessionPhase::player2_opponent_pass_arrived: return "opponent20 pass arrived before snap";
    case captain::FieldSessionPhase::player2_opponent_pass_arrival_snapped: return "opponent20 pass arrival snapped";
    case captain::FieldSessionPhase::player2_opponent_pass_defender_pending: return "opponent20 pass defender pending";
    case captain::FieldSessionPhase::player2_opponent_pass_defender_prepared: return "opponent20 pass defender prepared";
    case captain::FieldSessionPhase::player2_opponent_pass_defender_compared: return "opponent20 pass defender compared";
    case captain::FieldSessionPhase::player2_opponent_pass_defender_variant_restored: return "opponent20 pass variant restored";
    case captain::FieldSessionPhase::player2_opponent_pass_defender_clocked: return "opponent20 defender clocked";
    case captain::FieldSessionPhase::player2_opponent_pass_defender_finished: return "opponent20 defender finished";
    case captain::FieldSessionPhase::player2_opponent_pass_received: return "opponent20 pass received";
    case captain::FieldSessionPhase::third_return_defender_compared: return "third return defender comparison pending result";
    case captain::FieldSessionPhase::third_return_defender_result: return "third return defender result2 pending contact";
    case captain::FieldSessionPhase::third_return_contact_clocked: return "third return result2 contact clock complete";
    case captain::FieldSessionPhase::third_return_ball_jittered: return "third return loose ball jitter complete";
    case captain::FieldSessionPhase::third_return_recovery_field_moved: return "third return loose ball field movement complete";
    case captain::FieldSessionPhase::third_return_ball_recovered: return "third return loose ball recovered";
    case captain::FieldSessionPhase::field: return "field";
    case captain::FieldSessionPhase::player_control: return "player control";
    case captain::FieldSessionPhase::ball_recovery: return "ball recovery";
    case captain::FieldSessionPhase::added_time: return "added-time presentation pending";
    case captain::FieldSessionPhase::period_end: return "period transition pending";
    case captain::FieldSessionPhase::boundary_restart: return "boundary restart pending";
    case captain::FieldSessionPhase::recovered_owner: return "recovered owner; presentation tail pending";
    case captain::FieldSessionPhase::keeper_interaction: return "keeper-area interaction pending";
    case captain::FieldSessionPhase::story_transition: return "story transition pending";
    case captain::FieldSessionPhase::control_ready: return "player control ready; input loop pending";
    case captain::FieldSessionPhase::control_clock_pending: return "control clock step pending";
    case captain::FieldSessionPhase::action_menu_pending: return "action menu pending";
    case captain::FieldSessionPhase::ai_cell_decision: return "opposing-carrier cell decision pending";
    case captain::FieldSessionPhase::sampled_player14_ai_choice: return "sampled player14 pass choice captured";
    case captain::FieldSessionPhase::sampled_player14_ai_prepared: return "sampled player14 pass prepared";
    case captain::FieldSessionPhase::sampled_player14_ai_presented: return "sampled player14 pass presented";
    case captain::FieldSessionPhase::sampled_player14_ai_dispatch: return "sampled player14 pass dispatch pending";
    case captain::FieldSessionPhase::sampled_player14_pass_handoff: return "sampled player14 pass handoff";
    case captain::FieldSessionPhase::sampled_player14_pass_target: return "sampled player14 pass target captured";
    case captain::FieldSessionPhase::sampled_player19_return_shot_choice: return "sampled player19 return shot choice captured";
    case captain::FieldSessionPhase::sampled_player19_return_shot_prepared: return "sampled player19 return shot prepared";
    case captain::FieldSessionPhase::sampled_player19_return_shot_presented: return "sampled player19 return shot presented";
    case captain::FieldSessionPhase::sampled_player19_return_shot_clock: return "sampled player19 return shot clock";
    case captain::FieldSessionPhase::sampled_player19_return_shot_approach: return "sampled player19 return shot approach";
    case captain::FieldSessionPhase::sampled_player19_return_shot_handoff: return "sampled player19 return shot handoff";
    case captain::FieldSessionPhase::sampled_player19_return_keeper_prompt: return "sampled player19 return goalkeeper prompt";
    case captain::FieldSessionPhase::sampled_player19_return_keeper_selected: return "sampled player19 return goalkeeper selected";
    case captain::FieldSessionPhase::sampled_player19_return_keeper_confirmed: return "sampled player19 return goalkeeper confirmed";
    case captain::FieldSessionPhase::sampled_player19_return_keeper_precompare: return "sampled player19 return goalkeeper comparison pending";
    case captain::FieldSessionPhase::sampled_player19_return_keeper_compared: return "sampled player19 return goalkeeper compared";
    case captain::FieldSessionPhase::sampled_player19_return_goal_scored: return "sampled player19 return goal scored";
    case captain::FieldSessionPhase::sampled_player19_return_goal_presented: return "sampled player19 return goal presented";
    case captain::FieldSessionPhase::sampled_player19_return_goal_restart: return "sampled player19 return goal restart";
    case captain::FieldSessionPhase::sampled_score23_pass_target: return "2-3 human pass target cursor";
    case captain::FieldSessionPhase::sampled_score23_empty_confirmed: return "2-3 empty pass confirmed";
    case captain::FieldSessionPhase::sampled_score23_pass_cancel: return "2-3 pass cancellation pending";
    case captain::FieldSessionPhase::sampled_score23_pass_prepared: return "2-3 weakened pass prepared";
    case captain::FieldSessionPhase::sampled_field_ai_choice: return "sampled opponent AI choice captured; preparation pending";
    case captain::FieldSessionPhase::sampled_field_ai_prepared: return "sampled opponent attack prepared; presentation pending";
    case captain::FieldSessionPhase::sampled_field_ai_presented: return "sampled opponent presentation acknowledged; field attack pending";
    case captain::FieldSessionPhase::sampled_field_ai_dispatch: return "sampled opponent pass dispatch pending";
    case captain::FieldSessionPhase::sampled_field_ai_pass_presented: return "sampled opponent pass presentation captured; pass handler pending";
    case captain::FieldSessionPhase::sampled_field_ai_pass_handoff: return "sampled opponent pass handoff; flight pending";
    case captain::FieldSessionPhase::sampled_field_ai_pass_target: return "sampled opponent pass target captured; flight setup pending";
    case captain::FieldSessionPhase::sampled_opponent_contact_presented: return "sampled opponent contact presented; action selection pending";
    case captain::FieldSessionPhase::sampled_field_defense_prompt: return "sampled field defense prompt; input pending";
    case captain::FieldSessionPhase::sampled_field_defense_poll: return "sampled field defense choices pending";
    case captain::FieldSessionPhase::sampled_field_defense_preparation: return "sampled field defender choice confirmed";
    case captain::FieldSessionPhase::sampled_field_defense_complete: return "sampled field defensive choices complete";
    case captain::FieldSessionPhase::sampled_field_contact_ai_choice: return "sampled field contact opponent choice captured";
    case captain::FieldSessionPhase::sampled_field_contact_ai_prepared: return "sampled field contact opponent preparation captured";
    case captain::FieldSessionPhase::sampled_field_contact_presentation: return "sampled contact presentation captured; control setup pending";
    case captain::FieldSessionPhase::sampled_opponent_shot_choice: return "sampled opponent shot choice captured";
    case captain::FieldSessionPhase::sampled_opponent_shot_prepared: return "sampled opponent shot prepared";
    case captain::FieldSessionPhase::sampled_opponent_shot_presented: return "sampled opponent shot presentation acknowledged";
    case captain::FieldSessionPhase::sampled_opponent_shot_clock: return "sampled opponent shot clock advanced";
    case captain::FieldSessionPhase::sampled_opponent_shot_approach: return "sampled opponent shot approach captured";
    case captain::FieldSessionPhase::sampled_opponent_shot_handoff: return "sampled opponent shot handoff";
    case captain::FieldSessionPhase::sampled_mixed_defense_ai_choice: return "sampled mixed defense opponent choice";
    case captain::FieldSessionPhase::sampled_mixed_defense_ai_prepared: return "sampled mixed defense opponent prepared";
    case captain::FieldSessionPhase::sampled_mixed_defender_prepared: return "sampled mixed defender prepared";
    case captain::FieldSessionPhase::sampled_mixed_defender_compared: return "sampled mixed defender compared";
    case captain::FieldSessionPhase::sampled_mixed_defender_result4: return "sampled mixed defender result4";
    case captain::FieldSessionPhase::sampled_mixed_result4_pass: return "sampled mixed result4 pass";
    case captain::FieldSessionPhase::sampled_mixed_result4_target: return "sampled mixed result4 target";
    case captain::FieldSessionPhase::sampled_player12_ai_choice: return "sampled player12 pass choice";
    case captain::FieldSessionPhase::sampled_player12_ai_prepared: return "sampled player12 pass prepared";
    case captain::FieldSessionPhase::sampled_player12_ai_presented: return "sampled player12 pass presented";
    case captain::FieldSessionPhase::sampled_player12_ai_dispatch: return "sampled player12 pass dispatch";
    case captain::FieldSessionPhase::sampled_player12_pass_handoff: return "sampled player12 pass handoff";
    case captain::FieldSessionPhase::sampled_player12_pass_target: return "sampled player12 pass target";
    case captain::FieldSessionPhase::sampled_player19_shot_choice: return "sampled player19 shot choice";
    case captain::FieldSessionPhase::sampled_player19_shot_prepared: return "sampled player19 shot prepared";
    case captain::FieldSessionPhase::sampled_home_shot_defender_choice: return "sampled home shot defender choice";
    case captain::FieldSessionPhase::sampled_home_shot_defender_resolved: return "sampled home shot defender resolved";
    case captain::FieldSessionPhase::sampled_home_shot_contact_clock: return "sampled home shot contact clock";
    case captain::FieldSessionPhase::sampled_home_shot_dispatch_clock: return "sampled home shot dispatch clock";
    case captain::FieldSessionPhase::sampled_home_shot_handoff: return "sampled home shot handoff";
    case captain::FieldSessionPhase::sampled_home_shot_target: return "sampled home shot target";
    case captain::FieldSessionPhase::sampled_shot_keeper_prompt: return "sampled home goalkeeper choice pending";
    case captain::FieldSessionPhase::sampled_shot_keeper_selected: return "sampled home goalkeeper choice selected";
    case captain::FieldSessionPhase::sampled_shot_keeper_confirmed: return "sampled home goalkeeper choice confirmed";
    case captain::FieldSessionPhase::sampled_shot_keeper_precompare: return "sampled home goalkeeper comparison pending";
    case captain::FieldSessionPhase::sampled_shot_keeper_compared: return "sampled home goalkeeper compared";
    case captain::FieldSessionPhase::sampled_opponent_goal_scored: return "sampled opponent goal registered";
    case captain::FieldSessionPhase::sampled_opponent_goal_presented: return "sampled opponent goal presentation acknowledged";
    case captain::FieldSessionPhase::sampled_opponent_goal_restart: return "sampled opponent goal restart pending";
    case captain::FieldSessionPhase::field_round_pending: return "field round pending";
    case captain::FieldSessionPhase::control_added_time: return "control added-time presentation pending";
    case captain::FieldSessionPhase::field_contact_pending: return "nearby field contact pending";
    case captain::FieldSessionPhase::goal_area_action: return "goal-area action pending";
    case captain::FieldSessionPhase::special_callback: return "special callback pending";
    case captain::FieldSessionPhase::human_action_menu: return "human action menu";
    case captain::FieldSessionPhase::sampled_human_pass_target: return "sampled human pass target cursor";
    case captain::FieldSessionPhase::ordinary_human_pass_target: return "ordinary human pass target initialized";
    case captain::FieldSessionPhase::ordinary_human_pass_confirmed: return "ordinary human pass target confirmed";
    case captain::FieldSessionPhase::ordinary_pass_defense_selection: return "ordinary pass defender choices pending";
    case captain::FieldSessionPhase::ordinary_pass_defenses_recorded: return "ordinary pass defender choices recorded";
    case captain::FieldSessionPhase::ordinary_pass_prepared: return "ordinary pass attacker prepared";
    case captain::FieldSessionPhase::ordinary_pass_defender_prepared: return "ordinary pass first defender prepared";
    case captain::FieldSessionPhase::ordinary_pass_defender_compared: return "ordinary pass first defender compared";
    case captain::FieldSessionPhase::ordinary_pass_first_contact_clock: return "ordinary pass first contact clock";
    case captain::FieldSessionPhase::ordinary_pass_next_defender_prepared: return "ordinary pass next defender prepared";
    case captain::FieldSessionPhase::ordinary_pass_next_defender_compared: return "ordinary pass next defender compared";
    case captain::FieldSessionPhase::ordinary_pass_next_contact_clock: return "ordinary pass next contact clock";
    case captain::FieldSessionPhase::ordinary_pass_dispatch_clock: return "ordinary pass dispatch clock";
    case captain::FieldSessionPhase::ordinary_pass_field_moved: return "ordinary pass field moved";
    case captain::FieldSessionPhase::ordinary_pass_flight_target: return "ordinary pass flight target";
    case captain::FieldSessionPhase::ordinary_pass_flight_ready: return "ordinary pass flight ready";
    case captain::FieldSessionPhase::ordinary_pass_flight_callback: return "ordinary pass flight callback";
    case captain::FieldSessionPhase::ordinary_pass_flight_arrival: return "ordinary pass flight arrival";
    case captain::FieldSessionPhase::ordinary_pass_received: return "ordinary pass received";
    case captain::FieldSessionPhase::ordinary_pass_recipient_positioned: return "ordinary pass recipient positioned";
    case captain::FieldSessionPhase::ordinary_pass_control_entry: return "ordinary pass control entry";
    case captain::FieldSessionPhase::ordinary_free_pass_contest_winner: return "ordinary free pass contest winner";
    case captain::FieldSessionPhase::ordinary_return_clock_pending: return "ordinary returned control clock pending";
    case captain::FieldSessionPhase::ordinary_return_field_round: return "ordinary returned control field round";
    case captain::FieldSessionPhase::ordinary_return_contact_pending: return "ordinary returned control encounter";
    case captain::FieldSessionPhase::ordinary_return_action_menu: return "ordinary returned action menu";
    case captain::FieldSessionPhase::ordinary_return_shot_choice: return "ordinary returned shot choice";
    case captain::FieldSessionPhase::ordinary_return_shot_defense: return "ordinary returned shot defense recorded";
    case captain::FieldSessionPhase::ordinary_return_shot_prepared: return "ordinary returned shot prepared";
    case captain::FieldSessionPhase::ordinary_return_shot_defender_prepared: return "ordinary returned shot defender prepared";
    case captain::FieldSessionPhase::ordinary_return_shot_defender_compared: return "ordinary returned shot defender compared";
    case captain::FieldSessionPhase::ordinary_return_shot_contact: return "ordinary returned shot contact clock";
    case captain::FieldSessionPhase::ordinary_return_shot_dispatch: return "ordinary returned shot dispatch clock";
    case captain::FieldSessionPhase::ordinary_return_shot_field_moved: return "ordinary returned shot field movement";
    case captain::FieldSessionPhase::ordinary_return_shot_target: return "ordinary returned shot target";
    case captain::FieldSessionPhase::ordinary_return_shot_flight_ready: return "ordinary returned shot flight ready";
    case captain::FieldSessionPhase::ordinary_return_shot_flight_callback: return "ordinary returned shot flight callback";
    case captain::FieldSessionPhase::ordinary_return_shot_flight_arrival: return "ordinary returned shot flight arrival";
    case captain::FieldSessionPhase::ordinary_return_shot_defenders_pending: return "ordinary returned shot defenders pending";
    case captain::FieldSessionPhase::ordinary_return_shot_flight_defender_prepared: return "ordinary returned shot flight defender prepared";
    case captain::FieldSessionPhase::ordinary_return_shot_flight_defender_compared: return "ordinary returned shot flight defender compared";
    case captain::FieldSessionPhase::ordinary_return_shot_blocked_positioned: return "ordinary returned shot blocked positioned";
    case captain::FieldSessionPhase::ordinary_return_shot_blocked_clocked: return "ordinary returned shot blocked clocked";
    case captain::FieldSessionPhase::ordinary_return_shot_blocked_recovery: return "ordinary returned shot blocked recovery";
    case captain::FieldSessionPhase::ordinary_return_shot_recovery_jittered: return "ordinary returned shot recovery jittered";
    case captain::FieldSessionPhase::ordinary_return_shot_recovery_field_moved: return "ordinary returned shot recovery field moved";
    case captain::FieldSessionPhase::ordinary_return_shot_recovered_owner: return "ordinary returned shot recovered owner";
    case captain::FieldSessionPhase::ordinary_return_recovered_goal_area: return "ordinary returned recovered goal area";
    case captain::FieldSessionPhase::ordinary_return_goal_area_defenders: return "ordinary returned goal area defenders";
    case captain::FieldSessionPhase::ordinary_return_goal_area_menu: return "ordinary returned goal area menu";
    case captain::FieldSessionPhase::ordinary_return_goal_area_shot_choice: return "ordinary returned goal area shot choice";
    case captain::FieldSessionPhase::ordinary_return_goal_area_shot_prepared: return "ordinary returned goal area shot prepared";
    case captain::FieldSessionPhase::ordinary_return_goal_area_clock_entry: return "ordinary returned goal area clock entry";
    case captain::FieldSessionPhase::ordinary_return_goal_area_first_clock: return "ordinary returned goal area first clock";
    case captain::FieldSessionPhase::ordinary_return_goal_area_field_moved: return "ordinary returned goal area field moved";
    case captain::FieldSessionPhase::ordinary_return_goal_area_dispatch: return "ordinary returned goal area dispatch";
    case captain::FieldSessionPhase::ordinary_return_goal_area_handoff: return "ordinary returned goal area handoff";
    case captain::FieldSessionPhase::ordinary_return_goal_area_target: return "ordinary returned goal area shot target";
    case captain::FieldSessionPhase::ordinary_return_goal_area_keeper_arrival: return "ordinary returned goal area keeper arrival";
    case captain::FieldSessionPhase::ordinary_return_goal_area_keeper_ready: return "ordinary returned goal area keeper ready";
    case captain::FieldSessionPhase::ordinary_return_goal_area_keeper_compared: return "ordinary returned goal area keeper result; presentation pending";
    case captain::FieldSessionPhase::ordinary_return_goal_area_goal_scored: return "ordinary returned goal area goal scored; celebration pending";
    case captain::FieldSessionPhase::postgoal_opponent_action_choice: return "post-goal opponent choice captured; preparation pending";
    case captain::FieldSessionPhase::postgoal_opponent_action_prepared: return "post-goal opponent action prepared; presentation pending";
    case captain::FieldSessionPhase::postgoal_opponent_action_wait: return "post-goal opponent action presentation waiting";
    case captain::FieldSessionPhase::postgoal_opponent_action_handoff: return "post-goal opponent action handler pending";
    case captain::FieldSessionPhase::postgoal_opponent_clocked: return "post-goal opponent action clocked; dispatch waiting";
    case captain::FieldSessionPhase::postgoal_opponent_dispatch: return "post-goal opponent action dispatched";
    case captain::FieldSessionPhase::postgoal_opponent_field_moved: return "post-goal opponent field movement complete";
    case captain::FieldSessionPhase::postgoal_opponent_flight_handoff: return "post-goal opponent flight handler pending";
    case captain::FieldSessionPhase::postgoal_opponent_first_flight_ready: return "post-goal opponent first flight ready";
    case captain::FieldSessionPhase::postgoal_opponent_first_flight_callback: return "post-goal opponent first flight defender callback";
    case captain::FieldSessionPhase::postgoal_opponent_first_flight_arrived: return "post-goal opponent first flight arrived";
    case captain::FieldSessionPhase::postgoal_opponent_runner_moved: return "post-goal opponent runner moved";
    case captain::FieldSessionPhase::postgoal_opponent_carrier_exchanged: return "post-goal opponent carrier exchanged";
    case captain::FieldSessionPhase::postgoal_opponent_return_flight_ready: return "post-goal opponent return flight ready";
    case captain::FieldSessionPhase::postgoal_opponent_return_flight_callback: return "post-goal opponent return flight defender callback";
    case captain::FieldSessionPhase::postgoal_opponent_return_flight_arrived: return "post-goal opponent return flight defender encounter pending";
    case captain::FieldSessionPhase::postgoal_opponent_return_flight_snapped: return "post-goal opponent return flight centered; defender handler pending";
    case captain::FieldSessionPhase::postgoal_opponent_return_defender_compared: return "post-goal opponent return defender compared; presentation pending";
    case captain::FieldSessionPhase::postgoal_opponent_return_defender_wait: return "post-goal opponent return defender presentation waiting";
    case captain::FieldSessionPhase::postgoal_opponent_return_defender_clocked: return "post-goal opponent return defender clocked; cleanup pending";
    case captain::FieldSessionPhase::postgoal_opponent_return_defender_done: return "post-goal opponent return defender done; flight continuation pending";
    case captain::FieldSessionPhase::postgoal_opponent_return_received: return "post-goal opponent return received; presentation pending";
    case captain::FieldSessionPhase::postgoal_opponent_return_reception_wait: return "post-goal opponent return reception presentation waiting";
    case captain::FieldSessionPhase::sampled_human_pass_empty_confirmed: return "sampled empty pass target confirmed";
    case captain::FieldSessionPhase::sampled_human_pass_cancel_pending: return "sampled human pass cancel pending";
    case captain::FieldSessionPhase::sampled_human_pass_prepared: return "sampled human pass prepared";
    case captain::FieldSessionPhase::sampled_human_pass_handoff: return "sampled human pass handoff";
    case captain::FieldSessionPhase::sampled_player3_pass_target: return "sampled player3 pass target";
    case captain::FieldSessionPhase::sampled_player3_empty_confirmed: return "sampled player3 empty target confirmed";
    case captain::FieldSessionPhase::sampled_player3_pass_prepared: return "sampled player3 pass prepared";
    case captain::FieldSessionPhase::sampled_player3_defender_prepared: return "sampled player3 defender prepared";
    case captain::FieldSessionPhase::sampled_player3_defender_compared: return "sampled player3 defender compared";
    case captain::FieldSessionPhase::sampled_score23_defender_prepared: return "sampled 2-3 pass defender prepared";
    case captain::FieldSessionPhase::sampled_score23_defender_compared: return "sampled 2-3 pass defender compared";
    case captain::FieldSessionPhase::sampled_score23_contact_clock: return "sampled 2-3 pass contact clock advanced";
    case captain::FieldSessionPhase::sampled_score23_dispatch_clock: return "sampled 2-3 pass dispatch clock advanced";
    case captain::FieldSessionPhase::sampled_score23_pass_handoff: return "sampled 2-3 pass field movement advanced";
    case captain::FieldSessionPhase::sampled_score23_shot_choice: return "sampled opponent shot choice";
    case captain::FieldSessionPhase::sampled_score23_shot_prepared: return "sampled opponent shot prepared";
    case captain::FieldSessionPhase::sampled_score23_shot_presented: return "sampled opponent shot presented";
    case captain::FieldSessionPhase::sampled_score23_shot_clock: return "sampled opponent shot clock";
    case captain::FieldSessionPhase::sampled_score23_shot_approach: return "sampled opponent shot approach";
    case captain::FieldSessionPhase::sampled_score23_shot_handoff: return "sampled opponent shot handoff";
    case captain::FieldSessionPhase::sampled_score23_shot_target: return "sampled opponent shot target";
    case captain::FieldSessionPhase::sampled_score23_ball_advance_ready: return "sampled opponent shot flight ready";
    case captain::FieldSessionPhase::sampled_score23_ball_cell_callback: return "sampled opponent shot cell callback";
    case captain::FieldSessionPhase::sampled_score23_ball_arrival_callback: return "sampled opponent shot arrival callback";
    case captain::FieldSessionPhase::sampled_score23_keeper_prompt: return "sampled goalkeeper prompt";
    case captain::FieldSessionPhase::sampled_score23_keeper_selected: return "sampled goalkeeper selected";
    case captain::FieldSessionPhase::sampled_score23_keeper_confirmed: return "sampled goalkeeper confirmed";
    case captain::FieldSessionPhase::sampled_score23_keeper_precompare: return "sampled goalkeeper comparison pending";
    case captain::FieldSessionPhase::sampled_score23_keeper_compared: return "sampled goalkeeper compared";
    case captain::FieldSessionPhase::sampled_score24_goal_scored: return "sampled opponent goal scored";
    case captain::FieldSessionPhase::sampled_score24_goal_presented: return "sampled opponent goal presented";
    case captain::FieldSessionPhase::sampled_score24_goal_restart: return "sampled opponent goal restart";
    case captain::FieldSessionPhase::sampled_score24_dribble_choice: return "sampled 2-4 dribble defender choice";
    case captain::FieldSessionPhase::sampled_score24_dribble_prepared: return "sampled 2-4 dribble prepared";
    case captain::FieldSessionPhase::sampled_score24_dribble_defender: return "sampled 2-4 dribble defender prepared";
    case captain::FieldSessionPhase::sampled_score24_dribble_compared: return "sampled 2-4 dribble defender compared";
    case captain::FieldSessionPhase::sampled_score24_dribble_clock: return "sampled 2-4 dribble contact clock";
    case captain::FieldSessionPhase::sampled_score24_dribble_field: return "sampled 2-4 dribble field movement";
    case captain::FieldSessionPhase::sampled_score24_dribble_possession: return "sampled 2-4 opponent possession";
    case captain::FieldSessionPhase::sampled_score25_pass_target: return "sampled 2-5 human pass target";
    case captain::FieldSessionPhase::sampled_score25_player7_confirmed: return "sampled player7 pass confirmed";
    case captain::FieldSessionPhase::sampled_score25_pass_cancel: return "sampled 2-5 pass cancel pending";
    case captain::FieldSessionPhase::sampled_score25_pass_defenses: return "sampled 2-5 player7 pass defender choices";
    case captain::FieldSessionPhase::sampled_score25_pass_prepared: return "sampled 2-5 player7 pass prepared";
    case captain::FieldSessionPhase::sampled_score25_first_defender_prepared: return "sampled 2-5 player7 pass first defender prepared";
    case captain::FieldSessionPhase::sampled_score25_first_defender_compared: return "sampled 2-5 player7 pass first defender compared";
    case captain::FieldSessionPhase::sampled_score25_first_contact_clock: return "sampled 2-5 player7 pass first contact clock";
    case captain::FieldSessionPhase::sampled_score25_second_defender_prepared: return "sampled 2-5 player7 pass second defender prepared";
    case captain::FieldSessionPhase::sampled_score25_second_defender_compared: return "sampled 2-5 player7 pass second defender compared";
    case captain::FieldSessionPhase::sampled_score25_second_contact_clock: return "sampled 2-5 player7 pass second contact clock";
    case captain::FieldSessionPhase::sampled_score25_third_defender_prepared: return "sampled player7 third defender prepared";
    case captain::FieldSessionPhase::sampled_score25_third_defender_compared: return "sampled player7 third defender compared";
    case captain::FieldSessionPhase::sampled_score25_third_contact_clock: return "sampled player7 third contact clock";
    case captain::FieldSessionPhase::sampled_score25_dispatch_clock: return "sampled player7 dispatch clock";
    case captain::FieldSessionPhase::sampled_score25_pass_handoff: return "sampled player7 pass handoff";
    case captain::FieldSessionPhase::sampled_score25_pass_target_captured: return "sampled player7 pass target";
    case captain::FieldSessionPhase::sampled_score25_shot_target: return "sampled player7 shot target";
    case captain::FieldSessionPhase::sampled_score25_shot_advance: return "sampled player7 shot flight";
    case captain::FieldSessionPhase::sampled_score25_shot_callback: return "sampled player7 shot callback";
    case captain::FieldSessionPhase::sampled_score25_shot_arrival: return "sampled player7 shot arrival";
    case captain::FieldSessionPhase::sampled_player3_contact_clock: return "sampled player3 contact clock advanced";
    case captain::FieldSessionPhase::sampled_player3_dispatch_clock: return "sampled player3 pass dispatch clock advanced";
    case captain::FieldSessionPhase::sampled_player3_pass_handoff: return "sampled player3 pass handoff";
    case captain::FieldSessionPhase::sampled_player3_empty_pass_destination: return "sampled player3 empty pass destination";
    case captain::FieldSessionPhase::attack_choice_pending: return "confirmed action pending";
    case captain::FieldSessionPhase::attack_prepared: return "ordinary shot prepared";
    case captain::FieldSessionPhase::shot_field_complete: return "shot passed selected defenses; flight pending";
    case captain::FieldSessionPhase::shot_restart_pending: return "shot interruption; restart pending";
    case captain::FieldSessionPhase::shot_defender_next: return "next selected shot defender";
    case captain::FieldSessionPhase::shot_contact_added_time: return "shot contact added-time presentation pending";
    case captain::FieldSessionPhase::shot_dispatch_clock: return "shot final dispatch clock pending";
    case captain::FieldSessionPhase::shot_dispatch_added_time: return "shot dispatch added-time presentation pending";
    case captain::FieldSessionPhase::shot_dispatch_ready: return "shot field result ready for dispatch";
    case captain::FieldSessionPhase::selected_ball_recovery: return "selected shot loose-ball recovery pending";
    case captain::FieldSessionPhase::selected_defense_animation: return "selected defense animation pending";
    case captain::FieldSessionPhase::selected_restart_entry: return "selected shot restart entry";
    case captain::FieldSessionPhase::selected_recovered_owner: return "selected recovered owner; presentation pending";
    case captain::FieldSessionPhase::selected_boundary_restart: return "selected recovery boundary restart pending";
    case captain::FieldSessionPhase::capture_clearance_flight: return "capture clearance prepared; flight pending";
    case captain::FieldSessionPhase::clearance_race_winner: return "clearance won; presentation pending";
    case captain::FieldSessionPhase::clearance_race_timeout: return "clearance race timeout; recovery pending";
    case captain::FieldSessionPhase::clearance_recovery_ready: return "clearance recovery ready; jitter already complete";
    case captain::FieldSessionPhase::clearance_recovered_owner: return "clearance recovered owner; presentation pending";
    case captain::FieldSessionPhase::selected_field_restart: return "selected field restart setup pending";
    case captain::FieldSessionPhase::selected_goal_restart: return "selected goal-area restart setup pending";
    case captain::FieldSessionPhase::selected_attack_presentation: return "selected shot attacking presentation pending";
    case captain::FieldSessionPhase::attack_clock_added_time: return "attack added-time presentation pending";
    case captain::FieldSessionPhase::shot_approach_ready: return "ordinary shot approach ready";
    case captain::FieldSessionPhase::shot_flight_pending: return "shot flight setup ready; scheduling pending";
    case captain::FieldSessionPhase::ball_already_arrived: return "ball was already at destination; return without arrival callback";
    case captain::FieldSessionPhase::shot_pass_defenders_pending: return "shot arrival queued pass defenders; defender announcement pending";
    case captain::FieldSessionPhase::shot_pass_defender_announced: return "shot pass defender announced; preparation pending";
    case captain::FieldSessionPhase::shot_pass_defender_prepared: return "shot pass defender prepared; comparison pending";
    case captain::FieldSessionPhase::shot_pass_defender_compared: return "shot pass defender compared; result handler pending";
    case captain::FieldSessionPhase::shot_pass_variant_restored: return "shot pass variant restored; result presentation pending";
    case captain::FieldSessionPhase::shot_pass_result_handler_entry: return "shot pass result acknowledged; nonterminal handler pending";
    case captain::FieldSessionPhase::shot_pass_nonterminal_done: return "shot pass defender result handled; next defender pending";
    case captain::FieldSessionPhase::shot_pass_defenders_done: return "shot pass defenders complete; arrival continuation pending";
    case captain::FieldSessionPhase::shot_pass_added_time: return "shot pass added-time presentation pending";
    case captain::FieldSessionPhase::shot_pass_period_end: return "shot pass period-end presentation pending";
    case captain::FieldSessionPhase::shot_loose_recovery: return "loose flight presentation/recovery pending";
    case captain::FieldSessionPhase::keeper_area_defense_poll: return "defensive input sampled; next poll pending";
    case captain::FieldSessionPhase::keeper_area_prefix_clock_done: return "area prefix clock complete; possession dispatch pending";
    case captain::FieldSessionPhase::keeper_area_prefix_added_time: return "area prefix added-time presentation pending";
    case captain::FieldSessionPhase::keeper_area_prefix_period_end: return "area prefix period ended; period transition pending";
    case captain::FieldSessionPhase::keeper_area_attack_continuation: return "area attack continuation pending";
    case captain::FieldSessionPhase::keeper_area_recovery_ready: return "area loose-ball recovery pending";
    case captain::FieldSessionPhase::keeper_area_recovered_owner: return "area recovered owner; presentation pending";
    case captain::FieldSessionPhase::area_ball_advance_ready: return "area ball flight initialized; next step pending";
    case captain::FieldSessionPhase::area_ball_already_arrived: return "area ball already at destination; return pending";
    case captain::FieldSessionPhase::area_ball_cell_callback: return "area ball cell callback pending";
    case captain::FieldSessionPhase::area_ball_arrival_callback: return "area ball arrival callback pending";
    case captain::FieldSessionPhase::area_pass_received: return "area pass recipient selected; handoff pending";
    case captain::FieldSessionPhase::area_pass_keeper_entry: return "area pass keeper interaction entry pending";
    case captain::FieldSessionPhase::area_action4_encounters_pending: return "area action4 defender encounters pending";
    case captain::FieldSessionPhase::area_action4_field_entry: return "area action4 field encounter setup pending";
    case captain::FieldSessionPhase::area_action4_control_entry: return "area action4 player control setup pending";
    case captain::FieldSessionPhase::area_action4_control_ready: return "area action4 player control prepared; input pending";
    case captain::FieldSessionPhase::area_action4_control_wait: return "area action4 control input wait pending";
    case captain::FieldSessionPhase::area_action4_control_clock: return "area action4 input accepted; control clock pending";
    case captain::FieldSessionPhase::area_action4_field_round: return "area action4 control clock complete; field round pending";
    case captain::FieldSessionPhase::area_action4_goal_area: return "area action4 goal-area action pending";
    case captain::FieldSessionPhase::area_action4_added_time: return "area action4 added-time presentation pending";
    case captain::FieldSessionPhase::area_action4_period_end: return "area action4 period-end presentation pending";
    case captain::FieldSessionPhase::area_action4_keeper_entry: return "area action4 goalkeeper entry; presentation pending";
    case captain::FieldSessionPhase::area_action4_keeper_presented: return "area action4 goalkeeper presentation acknowledged; decision pending";
    case captain::FieldSessionPhase::area_action4_keeper_prepared: return "area action4 goalkeeper preparation captured; stamina and comparison pending";
    case captain::FieldSessionPhase::area_action4_keeper_stamina_done: return "area action4 goalkeeper stamina applied; comparison pending";
    case captain::FieldSessionPhase::area_action4_keeper_compared: return "area action4 goalkeeper comparison saved; outcome presentation pending";
    case captain::FieldSessionPhase::area_action4_keeper_dispatch_entry: return "area action4 goalkeeper outcome dispatch entry; result handler pending";
    case captain::FieldSessionPhase::area_action4_keeper_result0_entry: return "area action4 goalkeeper result0 continuation entry";
    case captain::FieldSessionPhase::area_action4_keeper_result1_recovery: return "area action4 goalkeeper result1 loose recovery entry";
    case captain::FieldSessionPhase::area_action4_keeper_result1_boundary_check: return "area action4 goalkeeper result1 ball boundary check";
    case captain::FieldSessionPhase::area_action4_keeper_result1_restart_entry: return "area action4 goalkeeper result1 restart entry";
    case captain::FieldSessionPhase::area_action4_keeper_restart_prepared: return "area action4 goalkeeper restart choice captured";
    case captain::FieldSessionPhase::area_action4_keeper_restart_formation: return "area action4 goalkeeper restart formation captured";
    case captain::FieldSessionPhase::area_action4_keeper_restart_power: return "area action4 goalkeeper restart action power prepared";
    case captain::FieldSessionPhase::area_action4_restart_clock_done: return "area action4 restart clock advanced; action dispatch pending";
    case captain::FieldSessionPhase::area_action4_restart_added_time: return "area action4 restart added-time presentation pending";
    case captain::FieldSessionPhase::area_action4_restart_period_end: return "area action4 restart period end pending";
    case captain::FieldSessionPhase::area_action4_restart_action1_entry: return "area action4 restart action1 entry";
    case captain::FieldSessionPhase::sampled_keeper_result4_extra_time: return "sampled keeper result4 extra time updated";
    case captain::FieldSessionPhase::sampled_keeper_result4_action: return "sampled keeper result4 action captured";
    case captain::FieldSessionPhase::sampled_keeper_result4_formation: return "sampled keeper result4 formation captured";
    case captain::FieldSessionPhase::sampled_keeper_result4_restart: return "sampled keeper result4 restart branch";
    case captain::FieldSessionPhase::sampled_loose_shot_defender_compared: return "sampled loose-shot defender compared";
    case captain::FieldSessionPhase::sampled_loose_shot_defender_prepared: return "sampled loose-shot defender prepared";
    case captain::FieldSessionPhase::area_action4_keeper_result0_goal: return "area action4 keeper result0 goal scored";
    case captain::FieldSessionPhase::area_action4_restart_pass_entry: return "area action4 restart pass entry";
    case captain::FieldSessionPhase::area_action4_control_pending: return "area action4 control setup pending";
    case captain::FieldSessionPhase::area_action6_destination_pending: return "area action6 destination chosen; continuation pending";
    case captain::FieldSessionPhase::area_pass_keeper_prepared: return "area pass keeper interaction prepared; menu presentation pending";
    case captain::FieldSessionPhase::area_action6_race_winner: return "area action6 race winner; presentation pending";
    case captain::FieldSessionPhase::area_action6_race_timeout: return "area action6 race timeout; recovery pending";
    case captain::FieldSessionPhase::area_action6_control_pending: return "area action6 winner; control setup pending";
    case captain::FieldSessionPhase::area_action6_recovered_owner: return "area action6 recovered owner; continuation pending";
    case captain::FieldSessionPhase::area_action6_recovered_control: return "area action6 recovered control setup pending";
    case captain::FieldSessionPhase::area_action6_control_ready: return "area action6 control prepared; input polling pending";
    case captain::FieldSessionPhase::area_pass_defenders_pending: return "area pass defender encounters pending";
    case captain::FieldSessionPhase::area_pass_defender_announced: return "area pass defender announcement acknowledged";
    case captain::FieldSessionPhase::area_pass_defender_prepared: return "area pass defender prepared; contact pending";
    case captain::FieldSessionPhase::area_pass_defender_compared: return "area pass defender compared; outcome pending";
    case captain::FieldSessionPhase::area_pass_variant_restored: return "area pass ball variant restored; outcome pending";
    case captain::FieldSessionPhase::area_pass_result_handler_entry: return "area pass result handler entry";
    case captain::FieldSessionPhase::area_pass_nonterminal_done: return "area pass nonterminal result applied";
    case captain::FieldSessionPhase::area_pass_nonterminal_added_time: return "area pass added-time presentation pending";
    case captain::FieldSessionPhase::area_pass_nonterminal_period_end: return "area pass period ended";
    case captain::FieldSessionPhase::area_pass_defenders_done: return "area pass defender queue completed";
    case captain::FieldSessionPhase::area_pass_blocked_positioned: return "blocked area pass positioned at defender";
    case captain::FieldSessionPhase::area_pass_terminal_clock_done: return "area pass terminal clock complete";
    case captain::FieldSessionPhase::area_pass_terminal_added_time: return "area pass terminal added time pending";
    case captain::FieldSessionPhase::area_pass_terminal_period_end: return "area pass terminal period ended";
    case captain::FieldSessionPhase::area_pass_defender_captured: return "area pass captured by defender";
    case captain::FieldSessionPhase::area_pass_capture_control_entry: return "captured pass field movement complete; control pending";
    case captain::FieldSessionPhase::area_pass_capture_control_ready: return "captured pass control prepared; input polling pending";
    case captain::FieldSessionPhase::area_pass_capture_control_wait: return "captured pass control waiting";
    case captain::FieldSessionPhase::area_pass_capture_action_menu: return "captured pass action menu pending";
    case captain::FieldSessionPhase::area_pass_capture_clock_pending: return "captured pass control clock pending";
    case captain::FieldSessionPhase::area_pass_blocked_recovery_entry: return "blocked pass recovery entry";
    case captain::FieldSessionPhase::area_pass_blocked_recovered_owner: return "blocked pass recovered owner";
    case captain::FieldSessionPhase::area_pass_blocked_boundary: return "blocked pass boundary restart";
    case captain::FieldSessionPhase::area_pass_blocked_control_entry: return "blocked pass recovered-owner control entry";
    case captain::FieldSessionPhase::area_pass_blocked_control_ready: return "blocked pass control prepared; input polling pending";
    case captain::FieldSessionPhase::area_pass_blocked_control_wait: return "blocked pass control waiting";
    case captain::FieldSessionPhase::area_pass_blocked_action_menu: return "blocked pass action menu pending";
    case captain::FieldSessionPhase::area_pass_blocked_clock_pending: return "blocked pass control clock pending";
    case captain::FieldSessionPhase::area_pass_capture_field_round: return "captured pass field round pending";
    case captain::FieldSessionPhase::area_pass_capture_goal_area: return "captured pass goal area action pending";
    case captain::FieldSessionPhase::area_pass_capture_added_time: return "captured pass control added time";
    case captain::FieldSessionPhase::area_pass_capture_period_end: return "captured pass control period end";
    case captain::FieldSessionPhase::area_pass_blocked_field_round: return "blocked pass field round pending";
    case captain::FieldSessionPhase::area_pass_blocked_goal_area: return "blocked pass goal area action pending";
    case captain::FieldSessionPhase::area_pass_blocked_added_time: return "blocked pass control added time";
    case captain::FieldSessionPhase::area_pass_blocked_period_end: return "blocked pass control period end";
    case captain::FieldSessionPhase::keeper_area_contact_presented: return "area result presentation acknowledged; loop advance pending";
    case captain::FieldSessionPhase::keeper_area_defender_next: return "next area defender ready";
    case captain::FieldSessionPhase::keeper_area_prefix_done: return "area defenders exhausted; final clock pending";
    case captain::FieldSessionPhase::keeper_area_terminal_result: return "terminal area result; possession dispatch pending";
    case captain::FieldSessionPhase::keeper_area_contact_clock_done: return "area contact clock complete; result presentation pending";
    case captain::FieldSessionPhase::keeper_area_contact_added_time: return "area contact added-time presentation pending";
    case captain::FieldSessionPhase::keeper_area_contact_period_end: return "area contact period ended; period transition pending";
    case captain::FieldSessionPhase::keeper_area_defender_compared: return "area defender compared; result timing pending";
    case captain::FieldSessionPhase::keeper_area_defenders_announced: return "area defenders announced; contact calculation pending";
    case captain::FieldSessionPhase::keeper_area_defense_entry: return "area attack presentation acknowledged; defender sequence entry";
    case captain::FieldSessionPhase::keeper_area_attack_prepared: return "opponent area attack prepared; presentation pending";
    case captain::FieldSessionPhase::keeper_area_ai_chosen: return "opponent area action chosen; preparation pending";
    case captain::FieldSessionPhase::keeper_area_special_redrawn: return "defensive choices redrawn; input tail pending";
    case captain::FieldSessionPhase::keeper_area_special_inspected: return "special choice inspected; registration or redraw pending";
    case captain::FieldSessionPhase::keeper_area_special_poll: return "special chooser waiting for input";
    case captain::FieldSessionPhase::keeper_area_special_decided: return "special chooser decision pending continuation";
    case captain::FieldSessionPhase::keeper_area_special_ready: return "special defensive chooser prepared; input pending";
    case captain::FieldSessionPhase::keeper_area_defense_complete: return "defensive choices complete; area action pending";
    case captain::FieldSessionPhase::keeper_area_defense_preparation: return "defensive choice confirmed; preparation pending";
    case captain::FieldSessionPhase::keeper_area_defense_ready: return "defensive prompt prepared; input pending";
    case captain::FieldSessionPhase::keeper_area_defense_initial: return "defensive choices initialized; display pending";
    case captain::FieldSessionPhase::keeper_area_choices_done: return "no defensive choices; area action pending";
    case captain::FieldSessionPhase::keeper_area_defense_pending: return "keeper-area defensive choices pending";
    case captain::FieldSessionPhase::keeper_area_prepared: return "keeper-area route prepared; interaction menu pending";
    case captain::FieldSessionPhase::kickoff_control_pending: return "kickoff carrier set; control setup pending";
    case captain::FieldSessionPhase::kickoff_ball_placed: return "kickoff ball placed; presentation pending";
    case captain::FieldSessionPhase::kickoff_receiver_selected: return "kickoff receiver selected; ball setup pending";
    case captain::FieldSessionPhase::kickoff_formation_placed: return "kickoff formation placed; receiver selection pending";
    case captain::FieldSessionPhase::goal_kickoff_pending: return "post-goal kickoff preparation pending";
    case captain::FieldSessionPhase::goal_celebration_pending: return "goal scored; goal presentation and celebration pending";
    case captain::FieldSessionPhase::keeper_possession: return "keeper possession; keeper control pending";
    case captain::FieldSessionPhase::keeper_punch_recovery: return "keeper punch; no-jitter recovery pending";
    case captain::FieldSessionPhase::keeper_decided: return "keeper result saved; presentation9 pending";
    case captain::FieldSessionPhase::keeper_presentation_pending: return "keeper selected; presentation pending";
    case captain::FieldSessionPhase::stunned_keeper_pending: return "stunned keeper decision pending";
    case captain::FieldSessionPhase::stunned_keeper_decided: return "stunned keeper result saved; presentation12 pending";
    case captain::FieldSessionPhase::shot_keeper_entry: return "flight keeper entry pending";
    case captain::FieldSessionPhase::ball_advance_ready: return "numeric ball flight ready; frame acknowledgement pending";
    case captain::FieldSessionPhase::ball_cell_callback: return "ball entered next cell; callback pending";
    case captain::FieldSessionPhase::ball_arrival_callback: return "ball arrived; callback pending";
    case captain::FieldSessionPhase::restart_options: return "prepared restart options";
    case captain::FieldSessionPhase::restart_tactics: return "restart tactical UI pending";
    case captain::FieldSessionPhase::restart_options_done: return "restart options done; caller pending";
    }
    return "invalid";
}
void show(const captain::PhaseSessionState& state) {
    const auto& clock = state.current.clock;
    const auto& field = state.current.field;
    std::cout << "Session: " << phase_name(state.phase) << " | clock " << clock.remaining
              << " | extra " << unsigned(clock.extra_time) << " | flags " << unsigned(clock.flags)
              << " | script " << unsigned(clock.script_flags) << " | ball mode " << unsigned(clock.ball_mode)
              << " | shared recovery " << unsigned(state.current.shared_recovery_flags)
              << ',' << unsigned(state.current.shared_recovery_timer) << '\n';
    std::cout << "Field: side " << unsigned(field.side) << " | owner " << unsigned(field.ball_owner)
              << " | ball " << unsigned(field.ball_x) << ',' << unsigned(field.ball_y)
              << " | cell " << unsigned(field.ball_cell) << " | elapsed " << unsigned(field.elapsed)
              << " | selected " << unsigned(field.selected_defenders)
              << " | random " << unsigned(field.random_first) << ',' << unsigned(field.random_second) << '\n';
    if(state.kickoff_receiver)std::cout << "Kickoff receiver: " << unsigned(*state.kickoff_receiver) << '\n';
    if(state.kickoff_formation)std::cout << "Keeper Y: " << unsigned(state.kickoff_formation->keeper_y[0]) << ',' << unsigned(state.kickoff_formation->keeper_y[1]) << '\n';
    if(state.keeper_area)std::cout << "Area defender cursor: " << unsigned(state.area_defender_cursor)
        << " | last result " << unsigned(state.area_sequence_result) << '\n';
    if(state.area_contact)std::cout << "Area contact: cursor " << unsigned(state.area_contact->cursor)
        << " | result " << unsigned(state.area_contact->result) << " | strength " << unsigned(state.area_contact->strength)
        << " | cost " << state.area_contact->cost << " | weakened " << state.area_contact->weakened << '\n';
    if(state.keeper_area)std::cout << "Keeper-area selection counter: " << unsigned(state.keeper_area->selection_counter) << '\n';
    if(state.score)std::cout << "Score: " << unsigned(state.score->left_goals) << '-' << unsigned(state.score->right_goals) << " | kickoff " << unsigned(state.score->kickoff) << '\n';
    if(state.keeper_decision) std::cout << "Keeper result: " << unsigned(state.keeper_decision->result_code) << '\n';
    if(state.ball_trajectory) std::cout << "Trajectory: " << state.ball_trajectory->x << ',' << state.ball_trajectory->y
        << " | velocity " << state.ball_trajectory->vx << ',' << state.ball_trajectory->vy << '\n';
    if(state.restart_options) std::cout << "Restart options: goal area " << state.restart_options->goal_area
        << " | cursor " << unsigned(state.restart_options->cursor) << '\n';
    if(state.clearance_race) std::cout << "Race: remaining " << unsigned(state.clearance_race->remaining)
        << " | candidates " << unsigned(state.clearance_race->active_candidate) << ','
        << unsigned(state.clearance_race->opposing_candidate) << '\n';
    if (state.clearance_flight) std::cout << "Clearance distance adjustment "
        << unsigned(state.clearance_flight->distance_adjustment) << '\n';
    if (state.shot_progress) std::cout << "Shot progress: cursor " << unsigned(state.shot_progress->cursor)
        << " | result " << unsigned(state.shot_progress->result_code)
        << " | defender " << unsigned(state.shot_progress->defender_id) << '\n';
    if (state.pending) std::cout << "Pending: " << unsigned(state.pending->result_code) << ' '
        << unsigned(state.pending->defender_id) << ' ' << unsigned(state.pending->defense_action)
        << ' ' << unsigned(state.pending->defense_subtype) << '\n';
    if (state.experience) {
        std::cout << "Experience: campaign " << unsigned(state.experience->campaign)
                  << " | stage " << unsigned(state.experience->opponent_stage) << " | totals";
        for (const auto total : state.experience->totals) std::cout << ' ' << total;
        std::cout << '\n';
    } else std::cout << "Experience: context absent\n";
    if (state.recovery) {
        const auto& recovery = *state.recovery;
        std::cout << "Recovery: opponent " << unsigned(recovery.opposing_player)
                  << " | attack subtype " << unsigned(recovery.attack_subtype)
                  << " | owner flags " << unsigned(recovery.special_owner_flags)
                  << " | ball variant " << unsigned(recovery.ball_variant)
                  << " | game mode " << unsigned(recovery.game_mode)
                  << " | jitter control " << unsigned(recovery.x_jitter_control) << '\n';
    } else std::cout << "Recovery: context absent\n";
    if (state.control) {
        const auto& control = *state.control;
        std::cout << "Control: timer " << unsigned(control.decision_timer)
                  << " | facing " << unsigned(control.facing)
                  << " | controlled player " << unsigned(control.controlled_player)
                  << " | last carrier cell " << unsigned(control.last_carrier_cell)
                  << " | travel " << control.travel_accumulator
                  << " | display parameter " << unsigned(control.display_parameter)
                  << " | motion requested " << unsigned(control.motion_requested) << '\n';
    } else std::cout << "Control: context absent\n";
    if (state.scheduling) {
        const auto& schedule = *state.scheduling;
        std::cout << "Scheduling: field cycle " << unsigned(schedule.field_cycle)
                  << " | energy cycle " << unsigned(schedule.energy_cycle)
                  << " | special flags " << unsigned(schedule.special_flags) << " | selected";
        for (unsigned i = 0; i < field.selected_defenders; ++i) std::cout << ' ' << unsigned(schedule.selected_ids[i]);
        std::cout << '\n';
    } else std::cout << "Scheduling: context absent\n";
    if (state.action) {
        const auto& action = *state.action;
        std::cout << "Action: " << unsigned(action.action) << " | route " << unsigned(action.menu_route)
                  << " | cursor " << unsigned(action.cursor) << " | flash " << unsigned(action.flash_counter)
                  << " | auxiliary " << unsigned(action.auxiliary) << " | move " << unsigned(action.move_effect)
                  << ',' << unsigned(action.move_flags) << " | power " << action.power << '\n';
    } else std::cout << "Action: context absent\n";
    for (unsigned slot = 1; slot <= 21; ++slot) {
        if (slot == 11) continue;
        const auto& actor = field.motion[captain::field_motion_index(static_cast<std::uint8_t>(slot))];
        std::cout << "Player " << slot << " | xy " << actor.x << ',' << actor.y
                  << " | target " << unsigned(actor.target_cell) << " | status " << unsigned(actor.status) << '\n';
    }
}
void save(const std::string& path, const captain::PhaseSessionState& state) {
    if (std::filesystem::path(path).extension() != ".cmjsession")
        throw std::invalid_argument("Use a private .cmjsession output path");
    std::ostringstream output(std::ios::out | std::ios::binary);
    captain::write_phase_session(output, state);
    const auto bytes = output.str();
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4996)
#endif
    auto* file = std::fopen(path.c_str(), "wbx");
#ifdef _MSC_VER
#pragma warning(pop)
#endif
    if (!file) throw std::invalid_argument("Unable to create new session; existing files are refused");
    const auto written = std::fwrite(bytes.data(), 1, bytes.size(), file);
    const auto closed = std::fclose(file);
    if (written != bytes.size() || closed != 0) throw std::invalid_argument("Unable to finish session write");
    std::cout << "Saved " << bytes.size() << " bytes to " << path << '\n';
}
void contact(captain::PhaseSessionState& state, const captain::ShotContent& content,
             unsigned code, unsigned defender, unsigned action, unsigned subtype, bool rewarded = false) {
    if (rewarded && !content.experience) throw std::invalid_argument("Rewarded contact requires version6 experience content");
    const captain::PendingTerminalContact input{
        static_cast<std::uint8_t>(code), static_cast<std::uint8_t>(defender),
        static_cast<std::uint8_t>(action), static_cast<std::uint8_t>(subtype)};
    const auto result = rewarded
        ? captain::resolve_session_rewarded_terminal(state, input, content.field_players,
            *content.movement, *content.contact, *content.experience)
        : captain::resolve_session_terminal(state, input, content.field_players, *content.movement, *content.contact);
    state = result.state;
    for (const auto& reward : result.rewards)
        std::cout << "Reward: " << (reward.slot ? "slot " + std::to_string(*reward.slot) : "ignored type")
                  << " | amount " << unsigned(reward.award) << " | saturated " << reward.saturated << '\n';
    std::cout << "Contact elapsed " << unsigned(result.prelude->elapsed_step)
              << " | clock display request " << result.prelude->clock.request_clock_display
              << " | warning cue request " << result.prelude->clock.request_warning_cue << '\n';
}
void resume(captain::PhaseSessionState& state, const captain::ShotContent& content) {
    const auto result = captain::resume_session_terminal(state, content.field_players, *content.movement);
    state = result.state;
    std::cout << "Resumed terminal tail with frozen development inputs; no NMI/presentation emulated.\n";
}
void advance(captain::PhaseSessionState& state, const captain::ShotContent& content, unsigned elapsed) {
    if (state.phase != captain::FieldSessionPhase::field && state.phase != captain::FieldSessionPhase::player_control)
        throw std::invalid_argument("Movement requires field or player-control phase");
    auto field = state.current.field;
    field.elapsed = static_cast<std::uint8_t>(elapsed);
    const auto result = captain::advance_field_phase(field, content.field_players, *content.movement);
    state.current.field = result.state;
    std::cout << "Advanced " << result.players.size() << " actors; clock unchanged.\n";
}
void recover(captain::PhaseSessionState& state, const captain::ShotContent& content) {
    const auto result = captain::advance_session_recovery(state, content.field_players, *content.movement);
    state = result.state;
    std::cout << "Recovery advanced " << (result.movement ? result.movement->players.size() : 0)
              << " actors | recipient " << (result.recipient ? std::to_string(result.recipient->ball_owner) : "pending")
              << " | owner cleanup " << result.special_owner_cleared
              << " | possession sound request " << result.request_possession_sound << '\n';
}
void recover_selected_file(captain::PhaseSessionState& state, const captain::ShotContent& content,
                           const std::string& path) {
    captain::validate_phase_session(state);
    if (state.phase != captain::FieldSessionPhase::selected_ball_recovery &&
        state.phase != captain::FieldSessionPhase::clearance_recovery_ready)
        throw std::invalid_argument("Selected recovery requires its saved handoff");
    std::ifstream input(path);
    if (!input) throw std::invalid_argument("Unable to open selected recovery action file");
    std::vector<captain::RecoveryDefender> choices;
    for (unsigned i=0;i<state.current.field.selected_defenders;++i) {
        unsigned action;
        if (!(input >> action) || action > 6) throw std::invalid_argument("Expected one action0..6 per saved selected player");
        choices.push_back({state.scheduling->selected_ids[i],static_cast<std::uint8_t>(action)});
    }
    input >> std::ws;
    if (input.peek() != std::char_traits<char>::eof() || input.bad())
        throw std::invalid_argument("Trailing or unreadable selected recovery actions");
    const auto result = state.phase == captain::FieldSessionPhase::clearance_recovery_ready
        ? captain::advance_session_clearance_recovery(state,choices,content.field_players,*content.movement)
        : captain::advance_session_selected_recovery(state,choices,content.field_players,*content.movement);
    state = result.state;
    std::cout << "Selected recovery | recipient " << (result.recipient ? std::to_string(result.recipient->ball_owner) : "pending")
              << " | direct selected capture " << (result.recipient && result.recipient->direct_defender_capture)
              << " | possession sound request " << result.request_possession_sound << '\n';
}
void continue_recovery(captain::PhaseSessionState& state) {
    state = captain::continue_session_recovery(state);
    std::cout << "Prepared recovery tail: " << phase_name(state.phase)
              << "; frozen development inputs, no presentation/NMI emulation.\n";
}
void setup_control(captain::PhaseSessionState& state) {
    const auto result = state.phase==captain::FieldSessionPhase::player2_same_cell_pass_recovered_owner
        ? captain::prepare_player2_opponent_control(state)
        : state.phase==captain::FieldSessionPhase::player2_opponent_pass_received
        ? captain::prepare_opponent21_pass_control(state)
        : state.phase==captain::FieldSessionPhase::postgoal_opponent_return_reception_wait
        ? captain::prepare_postgoal_return_control(state)
        : state.phase==captain::FieldSessionPhase::player3_one_two_ball_recovered
            ? captain::prepare_player2_one_two_control(state)
        : state.phase==captain::FieldSessionPhase::player7_shot_ball_recovered
            ? captain::prepare_player3_recovered_control(state)
        : state.phase==captain::FieldSessionPhase::third_return_ball_recovered
            ? captain::prepare_third_return_control(state) : captain::prepare_session_control(state);
    state = result.state;
    std::cout << "Prepared control | selected defender "
              << (result.defender ? std::to_string(result.defender->player_id) : "unchanged")
              << " | special cleanup " << result.special_owner_cleared << '\n';
    for (const auto& request : result.presentation)
        std::cout << "Presentation request " << static_cast<unsigned>(request.kind)
                  << " | id " << unsigned(request.id) << '\n';
}
void poll_control(captain::PhaseSessionState& state, const captain::ShotContent& content, unsigned held, unsigned pressed) {
    if (!content.control_movement) throw std::invalid_argument("Control polling requires version7 speed content");
    const auto result = (state.phase==captain::FieldSessionPhase::area_action4_control_ready || state.phase==captain::FieldSessionPhase::area_action4_control_wait)
        ? captain::poll_session_area_action4_control(state,static_cast<std::uint8_t>(held),static_cast<std::uint8_t>(pressed),content.field_players,*content.movement,*content.control_movement)
        : (state.phase==captain::FieldSessionPhase::area_pass_capture_control_ready || state.phase==captain::FieldSessionPhase::area_pass_capture_control_wait || state.phase==captain::FieldSessionPhase::area_pass_blocked_control_ready || state.phase==captain::FieldSessionPhase::area_pass_blocked_control_wait)
        ? captain::poll_session_area_pass_capture(state,static_cast<std::uint8_t>(held),static_cast<std::uint8_t>(pressed),content.field_players,*content.movement,*content.control_movement)
        : captain::poll_session_control(state, static_cast<std::uint8_t>(held),static_cast<std::uint8_t>(pressed), content.field_players, *content.movement, *content.control_movement);
    state = result.state;
    std::cout << "Input poll | decision step " << result.decision_step
              << " | moved player " << (result.moved_player ? std::to_string(*result.moved_player) : "none")
              << " | speed " << result.movement_speed << '\n';
    if (result.menu_requested) std::cout << "Action-menu script68 pending; handler not executed.\n";
    for (const auto& request : result.presentation)
        std::cout << "Presentation request " << static_cast<unsigned>(request.kind)
                  << " | id " << unsigned(request.id) << '\n';
}
void advance_control(captain::PhaseSessionState& state, const captain::ShotContent& content, bool resume_time) {
    if (!content.world_step) throw std::invalid_argument("Control cycle requires version8 stamina content");
    const bool pass_clock=state.phase==captain::FieldSessionPhase::area_pass_capture_clock_pending || state.phase==captain::FieldSessionPhase::area_pass_blocked_clock_pending;
    const auto result = state.phase==captain::FieldSessionPhase::area_action4_added_time && resume_time
        ? captain::resume_area_action4_added_time(state,content.field_players,content.goalkeepers,*content.world_step)
        : state.phase==captain::FieldSessionPhase::area_action4_control_clock && !resume_time
        ? captain::advance_area_action4_control_tick(state,content.field_players,content.goalkeepers,*content.world_step)
        : pass_clock && !resume_time
        ? captain::advance_area_pass_control_tick(state,content.field_players,content.goalkeepers,*content.world_step)
        : resume_time
        ? captain::resume_control_added_time(state, content.field_players, content.goalkeepers, *content.world_step)
        : captain::advance_control_tick(state, content.field_players, content.goalkeepers, *content.world_step);
    state = result.state;
    if (result.clock) std::cout << "Control clock | display request " << result.clock->request_clock_display
        << " | warning cue request " << result.clock->request_warning_cue << '\n';
    else std::cout << "Prepared added-time continuation; no repeated clock/recovery.\n";
    for (const auto& request : result.presentation)
        std::cout << "Presentation request " << static_cast<unsigned>(request.kind) << " | id " << unsigned(request.id) << '\n';
}
void advance_world_inputs(captain::PhaseSessionState& state, const captain::ShotContent& content,
                         const std::array<captain::LogicalButtons, 22>& inputs) {
    if (!content.world_step || !content.control_movement)
        throw std::invalid_argument("World round requires version8 speed content");
    const bool pass_round=state.phase==captain::FieldSessionPhase::area_pass_capture_field_round || state.phase==captain::FieldSessionPhase::area_pass_blocked_field_round;
    const auto result = state.phase==captain::FieldSessionPhase::area_action4_field_round ? captain::advance_area_action4_field_round(state,content.field_players,*content.movement,*content.control_movement,*content.world_step,inputs) :
        pass_round ? captain::advance_area_pass_field_round(state,content.field_players,*content.movement,*content.control_movement,*content.world_step,inputs) :
        captain::advance_control_field_round(state, content.field_players,*content.movement,*content.control_movement,*content.world_step,inputs);
    state = result.state;
    std::cout << "World round | polls " << result.consumed_polls << " | moved " << result.moved_players
              << " | decayed statuses " << result.decayed_statuses << '\n';
    for (const auto& request : result.presentation)
        std::cout << "Presentation request " << static_cast<unsigned>(request.kind) << " | id " << unsigned(request.id) << '\n';
}
void advance_world(captain::PhaseSessionState& state, const captain::ShotContent& content, unsigned held, unsigned pressed) {
    std::array<captain::LogicalButtons, 22> inputs{};
    inputs.fill({static_cast<std::uint8_t>(held), static_cast<std::uint8_t>(pressed)});
    advance_world_inputs(state, content, inputs);
}
void advance_world_file(captain::PhaseSessionState& state, const captain::ShotContent& content, const std::string& path) {
    std::ifstream input(path);
    if (!input) throw std::invalid_argument("Unable to open world input file");
    std::array<captain::LogicalButtons, 22> inputs{};
    for (auto& buttons : inputs) {
        unsigned held, pressed;
        if (!(input >> held >> pressed) || held > 255 || pressed > 255)
            throw std::invalid_argument("World input file requires22held/pressed byte pairs");
        buttons = {static_cast<std::uint8_t>(held), static_cast<std::uint8_t>(pressed)};
    }
    input >> std::ws;
    if (input.peek() != std::char_traits<char>::eof() || input.bad())
        throw std::invalid_argument("Trailing or unreadable world input data");
    advance_world_inputs(state, content, inputs);
}
void advance_observed_world_file(captain::PhaseSessionState& state, const captain::ShotContent& content, const std::string& path) {
    if (!content.movement || !content.world_step || !content.control_movement)
        throw std::invalid_argument("Observed field round requires private movement and world content");
    std::ifstream input(path);
    if (!input) throw std::invalid_argument("Unable to open observed world file");
    const auto samples = captain::load_observed_field_polls(input);
    const auto result = captain::advance_observed_control_field_round(
        state, content.field_players, *content.movement, *content.control_movement, *content.world_step, samples);
    state = result.state;
    std::cout << "Observed world round | polls " << result.consumed_polls << " | moved " << result.moved_players
              << "; captured events supplied, no frame/NMI/audio emulation.\n";
    for (const auto& request : result.presentation)
        std::cout << "Presentation request " << static_cast<unsigned>(request.kind) << " | id " << unsigned(request.id) << '\n';
}
void advance_observed_nmi_world_file(captain::PhaseSessionState& state, const captain::ShotContent& content,
                                     const std::string& path, std::uint8_t initial_index, bool ordinary_return=false) {
    if (!content.movement || !content.world_step || !content.control_movement)
        throw std::invalid_argument("Observed NMI field round requires private movement and world content");
    std::ifstream input(path);
    if (!input) throw std::invalid_argument("Unable to open observed NMI world file");
    const auto samples = captain::load_observed_nmi_field_polls(input);
    const auto result = (state.phase==captain::FieldSessionPhase::player2_opponent_field_pending || state.phase==captain::FieldSessionPhase::player2_opponent_action_field_pending || state.phase==captain::FieldSessionPhase::player2_opponent_next_field_pending || state.phase==captain::FieldSessionPhase::player2_opponent_fourth_field_pending) ? captain::advance_observed_player2_opponent_field_round(
        state, content.field_players, *content.movement, *content.control_movement, *content.world_step, initial_index, samples) : ordinary_return ? captain::advance_observed_ordinary_return_field_round(
        state, content.field_players, *content.movement, *content.control_movement, *content.world_step, initial_index, samples) :
        captain::advance_observed_nmi_field_round(state, content.field_players, *content.movement,
        *content.control_movement, *content.world_step, initial_index, samples);
    state = result.round.state;
    std::cout << "Observed NMI world round | polls " << result.round.consumed_polls
              << " | final random index " << unsigned(result.random_index)
              << "; captured inputs supplied, no frame/audio/presentation emulation.\n";
    for (const auto& request : result.round.presentation)
        std::cout << "Presentation request " << static_cast<unsigned>(request.kind) << " | id " << unsigned(request.id) << '\n';
}
void advance_observed_nmi_poll_file(captain::PhaseSessionState& state, const captain::ShotContent& content,
                                    const std::string& path, std::uint8_t initial_index, bool ordinary_return=false) {
    if (!content.movement || !content.control_movement)
        throw std::invalid_argument("Observed NMI control poll requires private movement content");
    std::ifstream input(path);
    if (!input) throw std::invalid_argument("Unable to open observed NMI poll file");
    const auto sample = captain::load_observed_nmi_poll(input);
    const auto result = (state.phase==captain::FieldSessionPhase::player2_opponent_control_ready || state.phase==captain::FieldSessionPhase::player2_opponent_field_complete || state.phase==captain::FieldSessionPhase::player2_opponent_action_field_complete || state.phase==captain::FieldSessionPhase::player2_opponent_next_field_complete || state.phase==captain::FieldSessionPhase::player2_opponent_fourth_field_complete) ? captain::advance_observed_player2_opponent_poll(
        state, content.field_players, *content.movement, *content.control_movement, initial_index, sample) : ordinary_return ? captain::advance_observed_ordinary_return_poll(
        state, content.field_players, *content.movement, *content.control_movement, initial_index, sample) :
        captain::advance_observed_nmi_control_poll(state, content.field_players, *content.movement, *content.control_movement, initial_index, sample);
    state = result.poll.state;
    std::cout << "Observed NMI control poll | final random index " << unsigned(result.random_index)
              << "; captured inputs supplied, no frame/audio/presentation emulation.\n";
    for (const auto& request : result.poll.presentation)
        std::cout << "Presentation request " << static_cast<unsigned>(request.kind) << " | id " << unsigned(request.id) << '\n';
}
void advance_observed_nmi_clock_file(captain::PhaseSessionState& state, const captain::ShotContent& content,
                                     const std::string& path, std::uint8_t initial_index, bool ordinary_return=false) {
    if (!content.world_step) throw std::invalid_argument("Observed NMI clock requires private world content");
    std::ifstream input(path);
    if (!input) throw std::invalid_argument("Unable to open observed NMI clock file");
    const auto events = captain::load_observed_clock_events(input);
    const auto result = (state.phase==captain::FieldSessionPhase::player2_opponent_clock_pending || state.phase==captain::FieldSessionPhase::player2_opponent_action_captured || state.phase==captain::FieldSessionPhase::player2_opponent_next_action_captured || state.phase==captain::FieldSessionPhase::player2_opponent_fourth_action_captured) ? captain::advance_observed_player2_opponent_clock(
        state, content.field_players, content.goalkeepers, *content.world_step, initial_index, events) : ordinary_return ? captain::advance_observed_ordinary_return_clock(
        state, content.field_players, content.goalkeepers, *content.world_step, initial_index, events) :
        captain::advance_observed_nmi_control_clock(state, content.field_players, content.goalkeepers, *content.world_step, initial_index, events);
    state = result.tick.state;
    std::cout << "Observed NMI control clock | final random index " << unsigned(result.random_index)
              << "; captured events supplied, no frame/audio/presentation emulation.\n";
    for (const auto& request : result.tick.presentation)
        std::cout << "Presentation request " << static_cast<unsigned>(request.kind) << " | id " << unsigned(request.id) << '\n';
}
void advance_observed_nmi_sequence_file(captain::PhaseSessionState& state, const std::string& path,
                                        std::uint8_t initial_index) {
    std::ifstream input(path);
    if (!input) throw std::invalid_argument("Unable to open observed NMI sequence file");
    const auto events = captain::load_observed_nmi_events(input);
    const auto result = captain::advance_observed_nmi_events(state, initial_index, events);
    state = result.state;
    std::cout << "Observed NMI sequence | final random index " << unsigned(result.random_index)
              << "; captured events supplied, no frame/audio/presentation emulation.\n";
}
void continue_area_special(captain::PhaseSessionState& state,const captain::ShotContent& content) {
    if(!content.area_defense_menu)throw std::invalid_argument("Special continuation requires private menu content");
    const auto result=captain::continue_keeper_area_special(state,*content.area_defense_menu);state=result.state;
    for(const auto& request:result.presentation)
        std::cout << "Presentation request " << unsigned(request.kind) << " | id " << unsigned(request.id) << " | slot " << unsigned(request.slot) << '\n';
}
void redraw_area_special(captain::PhaseSessionState& state,const captain::ShotContent& content) {
    if(!content.area_defense_menu)throw std::invalid_argument("Special redraw requires private menu content");
    const auto result=captain::redraw_keeper_area_special(state,*content.area_defense_menu);state=result.state;
    for(const auto& request:result.presentation)
        std::cout << "Presentation request " << unsigned(request.kind) << " | id " << unsigned(request.id) << " | slot " << unsigned(request.slot) << '\n';
}
void resolve_area_special(captain::PhaseSessionState& state,const captain::ShotContent& content) {
    const auto result=captain::inspect_keeper_area_special(state,content.field_players,content.defense);state=result.state;
    for(const auto& request:result.presentation)
        std::cout << "Presentation request " << unsigned(request.kind) << " | id " << unsigned(request.id) << " | slot " << unsigned(request.slot) << '\n';
}
void poll_area_special(captain::PhaseSessionState& state,const captain::ShotContent& content,unsigned pressed) {
    if(!content.area_defense_menu)throw std::invalid_argument("Special chooser requires private menu content");
    const auto result=captain::poll_keeper_area_special(state,static_cast<std::uint8_t>(pressed),*content.area_defense_menu);state=result.state;
    if(result.special_cursor_y)std::cout << "Special cursor y " << unsigned(*result.special_cursor_y) << '\n';
}
void open_area_special(captain::PhaseSessionState& state,const captain::ShotContent& content) {
    if(!content.area_defense_menu)throw std::invalid_argument("Special chooser requires private menu content");
    const auto result=captain::open_keeper_area_special(state,*content.area_defense_menu);state=result.state;
    for(const auto& request:result.presentation)
        std::cout << "Presentation request " << unsigned(request.kind) << " | id " << unsigned(request.id) << " | slot " << unsigned(request.slot) << '\n';
    if(result.special_cursor)std::cout << "Defensive cursor | tile " << unsigned(result.special_cursor->tile) << " | x " << unsigned(result.special_cursor->x) << " | attribute " << unsigned(result.special_cursor->attribute) << '\n';
}
void inspect_area_defense(const captain::PhaseSessionState& state,const captain::ShotContent& content) {
    if(!content.area_defense_menu)throw std::invalid_argument("Defensive availability requires private menu content");
    const auto option=captain::keeper_area_defense_special_option(state,*content.area_defense_menu);
    std::cout << "Special defensive option: ";
    if(option)std::cout << unsigned(*option);else std::cout << "none";
    std::cout << '\n';
}
void prepare_area_defense(captain::PhaseSessionState& state,const captain::ShotContent& content) {
    if(!content.area_defense_menu)throw std::invalid_argument("Defensive registration requires private menu content");
    const auto result=captain::prepare_keeper_area_defense(state,*content.area_defense_menu);state=result.state;
    for(const auto& request:result.presentation)
        std::cout << "Presentation request " << static_cast<unsigned>(request.kind) << " | id " << unsigned(request.id) << " | slot " << unsigned(request.slot) << '\n';
}
void poll_area_defense(captain::PhaseSessionState& state,const captain::ShotContent& content,unsigned pressed) {
    if(!content.area_defense_menu || !content.area_defense_menu->field_icons)throw std::invalid_argument("Defensive input requires version11 private icon content");
    const auto result=captain::poll_keeper_area_defense(state,static_cast<std::uint8_t>(pressed),*content.area_defense_menu);
    state=result.state;
    for(const auto& request:result.presentation)
        std::cout << "Presentation request " << static_cast<unsigned>(request.kind) << " | id " << unsigned(request.id) << " | slot " << unsigned(request.slot) << '\n';
}
void open_area_defense_prompt(captain::PhaseSessionState& state,const captain::ShotContent& content) {
    if(!content.area_defense_menu)throw std::invalid_argument("Defensive prompt requires version10 private menu content");
    const auto result=captain::open_keeper_area_defense_prompt(state,*content.area_defense_menu);
    state=result.state;
    for(const auto& request:result.presentation)
        std::cout << "Presentation request " << static_cast<unsigned>(request.kind) << " | id " << unsigned(request.id) << " | slot " << unsigned(request.slot) << '\n';
}
void open_keeper_area_menu(captain::PhaseSessionState& state,const captain::ShotContent& content,unsigned facing) {
    if(!content.action_menu)throw std::invalid_argument("Keeper-area menu requires version9 menu content");
    const auto result=captain::open_prepared_keeper_area_menu(state,static_cast<std::uint8_t>(facing),*content.action_menu);
    state=result.state;
    for(const auto& request:result.presentation)
        std::cout << "Presentation request " << static_cast<unsigned>(request.kind) << " | id " << unsigned(request.id) << '\n';
}
void open_action_menu(captain::PhaseSessionState& state, const captain::ShotContent& content) {
    if (!content.action_menu) throw std::invalid_argument("Action menu requires version9 menu content");
    const bool pass_menu=state.phase==captain::FieldSessionPhase::area_pass_capture_action_menu || state.phase==captain::FieldSessionPhase::area_pass_blocked_action_menu;
    const auto result = pass_menu ? captain::open_area_pass_human_action_menu(state,*content.action_menu) :
        state.phase==captain::FieldSessionPhase::ordinary_return_contact_pending ? captain::open_ordinary_return_action_menu(state,*content.action_menu) :
        captain::open_human_action_menu(state, *content.action_menu);
    state = result.state;
    std::cout << "Opened human attacking menu; no game-frame/NMI work performed.\n";
    for (const auto& request : result.presentation)
        std::cout << "Presentation request " << static_cast<unsigned>(request.kind)
                  << " | id " << unsigned(request.id) << '\n';
}
void menu_input(captain::PhaseSessionState& state, const captain::ShotContent& content, unsigned pressed) {
    if (!content.action_menu) throw std::invalid_argument("Action menu polling requires version9 menu content");
    const auto result = state.phase==captain::FieldSessionPhase::ordinary_return_goal_area_menu ?
        captain::poll_ordinary_return_goal_area_menu(state,static_cast<std::uint8_t>(pressed),*content.action_menu) :
        state.phase==captain::FieldSessionPhase::ordinary_return_action_menu ?
        captain::poll_ordinary_return_action_menu(state,static_cast<std::uint8_t>(pressed),*content.action_menu) :
        captain::poll_human_action_menu(state, static_cast<std::uint8_t>(pressed), *content.action_menu);
    state = result.state;
    std::cout << "Menu input | confirmed " << result.confirmed << '\n';
    for (const auto& request : result.presentation)
        std::cout << "Presentation request " << static_cast<unsigned>(request.kind)
                  << " | id " << unsigned(request.id) << '\n';
}
void shot_defenders_file(captain::PhaseSessionState& state, const captain::ShotContent& content,
                         const std::string& path) {
    if (!content.experience) throw std::invalid_argument("Shot defenses need experience content");
    captain::validate_phase_session(state);
    if (state.phase != captain::FieldSessionPhase::attack_prepared)
        throw std::invalid_argument("Shot defenses require an already prepared shot");
    std::ifstream input(path);
    if (!input) throw std::invalid_argument("Unable to open shot defense choices");
    std::vector<captain::FieldDefenseChoice> choices;
    // One row for each saved selected defender: action subtype random1 random2.
    // No caller-supplied roster, player ID, power or comparison coefficients.
    for (unsigned i = 0; i < state.current.field.selected_defenders; ++i) {
        unsigned action, subtype, first, second;
        if (!(input >> action >> subtype >> first >> second) ||
            action > 255 || subtype > 255 || first > 255 || second > 255)
            throw std::invalid_argument("Expected action subtype random1 random2 bytes per selected defender");
        captain::FieldDefenseChoice choice{};
        choice.player_id = state.scheduling->selected_ids[i];
        choice.action = static_cast<std::uint8_t>(action);
        choice.subtype = static_cast<std::uint8_t>(subtype);
        choice.comparison.random_first = static_cast<std::uint8_t>(first);
        choice.comparison.random_second = static_cast<std::uint8_t>(second);
        choices.push_back(choice);
    }
    input >> std::ws;
    if (input.peek() != std::char_traits<char>::eof() || input.bad())
        throw std::invalid_argument("Trailing or unreadable shot defense data");
    const auto result = captain::resolve_session_shot_defenders(state,choices,false,
        content.field_players,content.defense,content.field_comparison,
        *content.movement,*content.contact,*content.experience);
    state = result.state;
    std::cout << "Shot defenses | reached " << result.defenses.contacts.size()
              << " | result " << unsigned(result.defenses.result_code)
              << " | retained power " << state.action->power << '\n';
    if (result.terminal) std::cout << "Terminal rewards " << result.terminal->rewards.size()
        << " | contact elapsed " << unsigned(result.terminal->prelude->elapsed_step) << '\n';
    if (result.restart) std::cout << "Restart route " << static_cast<unsigned>(result.restart->route) << " pending\n";
}
void staged_defense(captain::PhaseSessionState& state, const captain::ShotContent& content,
                    const std::array<unsigned,4>& values) {
    captain::validate_phase_session(state);
    const auto cursor = state.shot_progress ? state.shot_progress->cursor : 0;
    if (!state.scheduling || cursor >= state.current.field.selected_defenders)
        throw std::invalid_argument("No selected defender remains");
    captain::FieldDefenseChoice choice{};
    choice.player_id = state.scheduling->selected_ids[cursor];
    choice.action = static_cast<std::uint8_t>(values[0]);choice.subtype = static_cast<std::uint8_t>(values[1]);
    choice.comparison.random_first = static_cast<std::uint8_t>(values[2]);
    choice.comparison.random_second = static_cast<std::uint8_t>(values[3]);
    const auto result = captain::step_session_shot_defender(state,choice,false,
        content.field_players,content.defense,content.field_comparison,*content.contact);
    state = result.state;
    std::cout << "Selected defender stepped | clock " << state.current.clock.remaining
              << " | result " << unsigned(state.shot_progress->result_code) << '\n';
}
void dispatch_shot(captain::PhaseSessionState& state, unsigned elapsed) {
    const auto result = captain::dispatch_session_shot(state,static_cast<std::uint8_t>(elapsed));
    state = result.state;
    std::cout << "Final shot clock applied; dispatch handlers remain pending.\n";
}
void resolve_shot_result(captain::PhaseSessionState& state, const captain::ShotContent& content) {
    if (!content.experience) throw std::invalid_argument("Selected dispatch needs experience content");
    const auto result = captain::resolve_session_selected_result(state,content.field_players,
        *content.movement,*content.experience);
    state = result.state;
    std::cout << "Selected result dispatched | advanced actors " << result.movement.players.size()
              << " | reward " << (result.reward ? unsigned(result.reward->award) : 0u)
              << " | possession sound request " << result.request_possession_sound << '\n';
}
void prepare_clearance_file(captain::PhaseSessionState& state, const std::string& path) {
    std::ifstream input(path);
    if (!input) throw std::invalid_argument("Unable to open private clearance content");
    captain::CaptureClearanceContent content{};
    for (auto& pair : content.destinations) for (auto& axis : pair) {
        unsigned value;
        if (!(input >> value) || value > 255) throw std::invalid_argument("Expected sixteen clearance coordinate bytes");
        axis=static_cast<std::uint8_t>(value);
    }
    unsigned distance;
    if (!(input >> distance) || distance > 255) throw std::invalid_argument("Expected clearance distance byte");
    content.distance_adjustment=static_cast<std::uint8_t>(distance);
    input >> std::ws;
    if (input.peek()!=std::char_traits<char>::eof() || input.bad())
        throw std::invalid_argument("Trailing or unreadable clearance data");
    const auto result=captain::prepare_session_capture_clearance(state,content);
    state=result.state;
    std::cout << "Capture clearance prepared | side music request " << result.request_side_music
              << " | cooperative task request " << unsigned(result.requested_task) << '\n';
}
void clearance_race_file(captain::PhaseSessionState& state,const captain::ShotContent& content,const std::string& path,bool area=false,bool sampled_pass=false,bool human_recovery=false,bool ordinary_free=false,bool player2_timeout=false) {
    std::ifstream input(path);
    if(!input) throw std::invalid_argument("Unable to open private race content");
    captain::ClearanceRaceContent race{};
    for(auto& pair:race.speeds) for(auto& speed:pair) {
        unsigned value;
        if(!(input>>value) || value>65535) throw std::invalid_argument("Expected512 unsigned race speed words");
        speed=static_cast<std::uint16_t>(value);
    }
    input>>std::ws;
    if(input.peek()!=std::char_traits<char>::eof() || input.bad()) throw std::invalid_argument("Trailing or unreadable race data");
    if(player2_timeout) {
        if(!content.movement)throw std::invalid_argument("Missing movement content");
        if(state.phase==captain::FieldSessionPhase::ordinary_pass_flight_target)
            state=captain::begin_player2_same_cell_pass_race(state,content.field_players,*content.movement,race);
        else state=captain::finish_player2_same_cell_pass_race(state,content.field_players,*content.movement,race);
        std::cout << "Player2 same-cell pass race | observed round calculated\n";
        return;
    }
    if(ordinary_free) {
        if(!content.movement)throw std::invalid_argument("Missing movement content");
        state=captain::resolve_ordinary_free_pass_contest(state,content.field_players,*content.movement,race);
        std::cout << "Ordinary free pass contest | winner " << unsigned(state.current.field.ball_owner) << '\n';
        return;
    }
    if(human_recovery) {
        const auto result=captain::resolve_sampled_human_empty_pass_recovery(state,content.field_players,*content.movement,race);
        state=result.state;std::cout << "Human empty pass | timeout acknowledged; player " <<
            unsigned(result.recipient->ball_owner) << " recovered | possession sound request " << result.request_possession_sound << '\n';
        return;
    }
    if(sampled_pass) {
        state=captain::resolve_sampled_player3_pass_race(state,content.field_players,*content.movement,race);
        std::cout << "Player3 pass contest | player5 reached the ball; winner handling pending\n";
        return;
    }
    const auto result=area ? captain::resolve_session_area_action6_race(state,content.field_players,*content.movement,race)
                           : captain::resolve_session_clearance_race(state,content.field_players,*content.movement,race);
    state=result.state;
    std::cout << "Clearance race | rounds " << result.rounds << " | winner "
        << (result.winner?std::to_string(*result.winner):"none") << " | pending script " << unsigned(result.pending_script)
        << " | side music request " << result.request_side_music << '\n';
}
void prepare_basic_shot(captain::PhaseSessionState& state, const captain::ShotContent& content) {
    if (!content.action_menu) throw std::invalid_argument("Shot preparation requires version9 menu content");
    const auto result = state.phase==captain::FieldSessionPhase::ordinary_return_goal_area_shot_choice ?
        captain::prepare_ordinary_return_goal_area_shot(state,content.field_players,content.attack) :
        captain::prepare_session_basic_shot(state, content.field_players, content.attack);
    state = result.state;
    std::cout << "Prepared ordinary shot | stamina " << state.current.field.roster[state.current.field.ball_owner].stamina
              << " | raw cost " << result.preparation.preparation.stamina_cost
              << " | power " << result.preparation.action_power.power
              << " | subtype " << unsigned(result.preparation.action_power.subtype)
              << " | move " << unsigned(result.preparation.preparation.move_effect) << '\n';
}

void prepare_kickoff_formation(captain::PhaseSessionState& state,const std::string& file,unsigned side) {
 std::ifstream in(file);std::string magic,token;
 if(!(in>>magic) || magic!="CMJKICKFORMATION1")throw std::invalid_argument("Expected private CMJKICKFORMATION1 content");
 captain::KickoffFormationContent content{};
 for(auto* table:{&content.on_ball,&content.off_ball})for(auto& cell:*table){
  if(!(in>>token))throw std::invalid_argument("Expected88 formation cells");
  cell=number(token);
 }
 if(in>>token || in.bad())throw std::invalid_argument("Trailing or unreadable kickoff formation data");
 state=captain::prepare_session_kickoff_formation(state,static_cast<std::uint8_t>(side),content);
}
captain::BallVelocityContent read_ball_velocity(const std::string& file) {
 std::ifstream input(file);
 return captain::read_ball_velocity_content(input);
}

void begin_ball_flight(captain::PhaseSessionState& state,const captain::ShotContent& content,
 const std::string& file,std::uint8_t low_x,std::uint8_t low_y) {
 const auto velocity=read_ball_velocity(file);
 state=captain::begin_prepared_session_ball_flight(state,low_x,low_y,content.movement->geometry,velocity);
}
void begin_area_flight(captain::PhaseSessionState& state,const captain::ShotContent& content,
 const std::string& file,const std::array<unsigned,9>& v) {
 const auto velocity=read_ball_velocity(file);
 const captain::AreaFlightAcknowledgement ack{static_cast<std::uint8_t>(v[0]),static_cast<std::uint8_t>(v[1]),
  static_cast<std::uint8_t>(v[2]),static_cast<std::uint8_t>(v[3]),static_cast<std::uint8_t>(v[4]),
  static_cast<std::uint16_t>(v[5]|(v[6]<<8)),static_cast<std::uint16_t>(v[7]|(v[8]<<8))};
 state=captain::begin_prepared_area_action_flight(state,ack,content.movement->geometry,velocity,content.experience ? &*content.experience : nullptr);
}
void continue_area_action6(captain::PhaseSessionState& state,const std::string& file,std::uint8_t facing,std::uint8_t motion,const captain::ShotContent& shot_content) {
 std::ifstream in(file);std::string magic,token;
 if(!(in>>magic) || magic!="CMJAREA6")throw std::invalid_argument("Expected private CMJAREA6 destination content");
 captain::AreaAction6DestinationContent content{};
 for(auto& pair:content.positions)for(auto& value:pair){if(!(in>>token))throw std::invalid_argument("Expected16 destination bytes");value=number(token);}
 if(in>>token || in.bad())throw std::invalid_argument("Trailing or unreadable area action6 content");
 state=captain::continue_session_area_action6(state,facing,motion,content,shot_content.experience ? &*shot_content.experience : nullptr);
}
captain::AreaPassComparisonContent read_pass_comparison(const std::string& file) {
 std::ifstream in(file);std::string token;if(!(in>>token) || token!="CMJPASS1")throw std::invalid_argument("Expected private CMJPASS1 content");
 captain::AreaPassComparisonContent content{};std::array<std::uint8_t*,7> values{&content.range,&content.offset,&content.eligibility,
  &content.thresholds[0],&content.thresholds[1],&content.thresholds[2],&content.thresholds[3]};
 for(auto* value:values){if(!(in>>token))throw std::invalid_argument("Expected seven comparison bytes");*value=number(token);}
 if(in>>token || in.bad())throw std::invalid_argument("Trailing or unreadable area pass comparison content");
 return content;
}
void compare_area_pass(captain::PhaseSessionState& state,const std::string& file,unsigned low,unsigned high,std::uint8_t context) {
 state=captain::compare_area_pass_defender(state,static_cast<std::uint16_t>(low|(high<<8)),context,read_pass_comparison(file));
}

struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::map<std::string, JsonValue, std::less<>>;
struct JsonValue {
    std::variant<std::nullptr_t, bool, std::uint64_t, std::string, JsonArray, JsonObject> data{nullptr};
};

class JsonParser {
public:
    explicit JsonParser(std::string_view input) : src_(input) {}

    JsonValue parse() {
        skip_ws();
        auto v = parse_value(0);
        skip_ws();
        if (pos_ != src_.size()) {
            throw std::invalid_argument("Trailing data after JSON value");
        }
        return v;
    }

private:
    std::string_view src_;
    std::size_t pos_{0};

    void skip_ws() noexcept {
        while (pos_ < src_.size()) {
            const char ch = src_[pos_];
            if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    char peek() const {
        if (pos_ >= src_.size()) {
            throw std::invalid_argument("Unexpected end of JSON input");
        }
        return src_[pos_];
    }

    void expect(char expected) {
        if (peek() != expected) {
            throw std::invalid_argument(std::string("Expected '") + expected + "' in JSON");
        }
        ++pos_;
    }

    std::uint16_t parse_hex4() {
        if (pos_ + 4u > src_.size()) {
            throw std::invalid_argument("Truncated \\u escape in JSON string");
        }
        std::uint16_t value = 0;
        for (std::size_t i = 0; i < 4u; ++i) {
            const unsigned char ch = static_cast<unsigned char>(src_[pos_++]);
            unsigned digit = 0;
            if (ch >= '0' && ch <= '9') {
                digit = ch - '0';
            } else if (ch >= 'a' && ch <= 'f') {
                digit = 10u + (ch - 'a');
            } else if (ch >= 'A' && ch <= 'F') {
                digit = 10u + (ch - 'A');
            } else {
                throw std::invalid_argument("Invalid hex digit in \\u escape");
            }
            value = static_cast<std::uint16_t>((value << 4u) | digit);
        }
        return value;
    }

    static void append_utf8(std::string& out, std::uint32_t cp) {
        if (cp <= 0x7Fu) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFu) {
            out.push_back(static_cast<char>(0xC0u | (cp >> 6u)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0xFFFFu) {
            out.push_back(static_cast<char>(0xE0u | (cp >> 12u)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            out.push_back(static_cast<char>(0xF0u | (cp >> 18u)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 12u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }

    std::string parse_string() {
        expect('"');
        std::string out;
        while (pos_ < src_.size()) {
            const unsigned char ch = static_cast<unsigned char>(src_[pos_++]);
            if (ch == '"') {
                return out;
            }
            if (ch < 0x20u) {
                throw std::invalid_argument("Unescaped control character in JSON string");
            }
            if (ch != '\\') {
                out.push_back(static_cast<char>(ch));
                continue;
            }
            if (pos_ >= src_.size()) {
                throw std::invalid_argument("Unterminated escape in JSON string");
            }
            const char esc = src_[pos_++];
            switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                const std::uint16_t first = parse_hex4();
                if (first >= 0xD800u && first <= 0xDBFFu) {
                    if (pos_ + 2u > src_.size() || src_[pos_] != '\\' || src_[pos_ + 1u] != 'u') {
                        throw std::invalid_argument("Unpaired UTF-16 high surrogate in JSON string");
                    }
                    pos_ += 2u;
                    const std::uint16_t low = parse_hex4();
                    if (low < 0xDC00u || low > 0xDFFFu) {
                        throw std::invalid_argument("Invalid UTF-16 low surrogate in JSON string");
                    }
                    const std::uint32_t cp =
                        0x10000u + ((static_cast<std::uint32_t>(first - 0xD800u) << 10u) | (low - 0xDC00u));
                    append_utf8(out, cp);
                } else if (first >= 0xDC00u && first <= 0xDFFFu) {
                    throw std::invalid_argument("Unexpected UTF-16 low surrogate in JSON string");
                } else {
                    append_utf8(out, first);
                }
                break;
            }
            default:
                throw std::invalid_argument("Unsupported escape sequence in JSON string");
            }
        }
        throw std::invalid_argument("Unterminated JSON string");
    }

    std::uint64_t parse_uint() {
        const std::size_t start = pos_;
        if (peek() == '0') {
            ++pos_;
            if (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') {
                throw std::invalid_argument("Leading zeros are invalid in JSON numbers");
            }
        } else if (peek() >= '1' && peek() <= '9') {
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') {
                ++pos_;
            }
        } else {
            throw std::invalid_argument("Expected non-negative integer JSON number");
        }
        if (pos_ < src_.size() &&
            (src_[pos_] == '.' || src_[pos_] == 'e' || src_[pos_] == 'E')) {
            throw std::invalid_argument("Floating-point JSON numbers are not supported");
        }
        std::uint64_t value = 0;
        const auto res = std::from_chars(src_.data() + start, src_.data() + pos_, value);
        if (res.ec != std::errc{} || res.ptr != src_.data() + pos_) {
            throw std::invalid_argument("Integer overflow in JSON number");
        }
        return value;
    }

    JsonValue parse_value(unsigned depth) {
        if (depth > 16u) {
            throw std::invalid_argument("JSON nesting exceeds depth limit");
        }
        skip_ws();
        const char ch = peek();
        if (ch == '{') {
            ++pos_;
            JsonObject obj;
            skip_ws();
            if (peek() == '}') {
                ++pos_;
                return JsonValue{std::move(obj)};
            }
            while (true) {
                skip_ws();
                auto key = parse_string();
                skip_ws();
                expect(':');
                auto val = parse_value(depth + 1u);
                if (!obj.emplace(std::move(key), std::move(val)).second) {
                    throw std::invalid_argument("Duplicate key in JSON object");
                }
                skip_ws();
                if (peek() == '}') {
                    ++pos_;
                    return JsonValue{std::move(obj)};
                }
                expect(',');
            }
        }
        if (ch == '[') {
            ++pos_;
            JsonArray arr;
            skip_ws();
            if (peek() == ']') {
                ++pos_;
                return JsonValue{std::move(arr)};
            }
            while (true) {
                arr.push_back(parse_value(depth + 1u));
                skip_ws();
                if (peek() == ']') {
                    ++pos_;
                    return JsonValue{std::move(arr)};
                }
                expect(',');
            }
        }
        if (ch == '"') {
            return JsonValue{parse_string()};
        }
        if (ch == 't' && src_.substr(pos_, 4u) == "true") {
            pos_ += 4u;
            return JsonValue{true};
        }
        if (ch == 'f' && src_.substr(pos_, 5u) == "false") {
            pos_ += 5u;
            return JsonValue{false};
        }
        if (ch == 'n' && src_.substr(pos_, 4u) == "null") {
            pos_ += 4u;
            return JsonValue{nullptr};
        }
        if (ch >= '0' && ch <= '9') {
            return JsonValue{parse_uint()};
        }
        throw std::invalid_argument("Invalid JSON token");
    }
};

const JsonObject& require_object(const JsonValue& v, std::string_view label) {
    if (!std::holds_alternative<JsonObject>(v.data)) {
        throw std::invalid_argument(std::string(label) + " must be a JSON object");
    }
    return std::get<JsonObject>(v.data);
}

const JsonArray& require_array(const JsonValue& v, std::string_view label) {
    if (!std::holds_alternative<JsonArray>(v.data)) {
        throw std::invalid_argument(std::string(label) + " must be a JSON array");
    }
    return std::get<JsonArray>(v.data);
}

const std::string& require_string(const JsonValue& v, std::string_view label) {
    if (!std::holds_alternative<std::string>(v.data)) {
        throw std::invalid_argument(std::string(label) + " must be a JSON string");
    }
    return std::get<std::string>(v.data);
}

std::uint8_t require_uint8(const JsonValue& v, std::string_view label) {
    if (!std::holds_alternative<std::uint64_t>(v.data)) {
        throw std::invalid_argument(std::string(label) + " must be a byte integer");
    }
    const auto val = std::get<std::uint64_t>(v.data);
    if (val > 255u) {
        throw std::invalid_argument(std::string(label) + " exceeds byte range 0..255");
    }
    return static_cast<std::uint8_t>(val);
}

std::uint16_t require_uint16(const JsonValue& v, std::string_view label) {
    if (!std::holds_alternative<std::uint64_t>(v.data)) {
        throw std::invalid_argument(std::string(label) + " must be a uint16 integer");
    }
    const auto val = std::get<std::uint64_t>(v.data);
    if (val > 65535u) {
        throw std::invalid_argument(std::string(label) + " exceeds uint16 range 0..65535");
    }
    return static_cast<std::uint16_t>(val);
}

void reject_unknown_keys(const JsonObject& obj, std::initializer_list<std::string_view> allowed,
    std::string_view context) {
    for (const auto& [key, unused_val] : obj) {
        (void)unused_val;
        bool found = false;
        for (const auto ok_key : allowed) {
            if (key == ok_key) {
                found = true;
                break;
            }
        }
        if (!found) {
            throw std::invalid_argument(std::string("Unknown key '") + key + "' in " + std::string(context));
        }
    }
}

void write_json_string(std::ostream& out, std::string_view text) {
    static constexpr char hex[] = "0123456789abcdef";
    out << '"';
    for (const unsigned char ch : text) {
        switch (ch) {
        case '"': out << "\\\""; break;
        case '\\': out << "\\\\"; break;
        case '\b': out << "\\b"; break;
        case '\f': out << "\\f"; break;
        case '\n': out << "\\n"; break;
        case '\r': out << "\\r"; break;
        case '\t': out << "\\t"; break;
        default:
            if (ch < 0x20u) {
                out << "\\u00" << hex[ch >> 4u] << hex[ch & 15u];
            } else {
                out << static_cast<char>(ch);
            }
            break;
        }
    }
    out << '"';
}

std::vector<std::uint8_t> decode_hex(std::string_view hex, std::string_view label) {
    if ((hex.size() & 1u) != 0u) {
        throw std::invalid_argument(std::string(label) + " must have even hex length");
    }
    auto nibble = [&](char c) -> unsigned {
        if (c >= '0' && c <= '9') return static_cast<unsigned>(c - '0');
        if (c >= 'a' && c <= 'f') return static_cast<unsigned>(10 + (c - 'a'));
        if (c >= 'A' && c <= 'F') return static_cast<unsigned>(10 + (c - 'A'));
        throw std::invalid_argument(std::string(label) + " contains invalid hex characters");
    };
    std::vector<std::uint8_t> out;
    out.reserve(hex.size() / 2u);
    for (std::size_t i = 0; i < hex.size(); i += 2u) {
        out.push_back(static_cast<std::uint8_t>((nibble(hex[i]) << 4u) | nibble(hex[i + 1u])));
    }
    return out;
}

std::string encode_hex(std::string_view bytes) {
    static constexpr char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2u);
    for (const unsigned char b : bytes) {
        out.push_back(hex[b >> 4u]);
        out.push_back(hex[b & 15u]);
    }
    return out;
}

std::string serialize_session_hex(const captain::PhaseSessionState& state) {
    std::ostringstream out(std::ios::out | std::ios::binary);
    captain::write_phase_session(out, state);
    return encode_hex(out.str());
}

captain::FieldSessionPhase parse_direct_entry_phase(std::string_view token) {
    using P = captain::FieldSessionPhase;
    if (token == "direct_keeper_result_pending") return P::direct_keeper_result_pending;
    if (token == "stunned_keeper_decided") return P::stunned_keeper_decided;
    if (token == "direct_keeper_dribble_result_pending") return P::direct_keeper_dribble_result_pending;
    if (token == "keeper_possession") return P::keeper_possession;
    if (token == "keeper_outlet_entry") return P::keeper_outlet_entry;
    throw std::invalid_argument(std::string("Unsupported direct result entry_phase: ") + std::string(token));
}

std::string direct_phase_token(captain::FieldSessionPhase phase) {
    using P = captain::FieldSessionPhase;
    switch (phase) {
    case P::goal_celebration_pending: return "goal_celebration_pending";
    case P::keeper_possession: return "keeper_possession";
    case P::keeper_outlet_pending: return "keeper_outlet_pending";
    case P::keeper_outlet_entry: return "keeper_outlet_entry";
    case P::stunned_keeper_decided: return "stunned_keeper_decided";
    case P::direct_keeper_result_pending: return "direct_keeper_result_pending";
    case P::direct_keeper_dribble_result_pending: return "direct_keeper_dribble_result_pending";
    case P::direct_keeper_recovery_pending: return "direct_keeper_recovery_pending";
    case P::direct_keeper_foul_pending: return "direct_keeper_foul_pending";
    default: return "phase_" + std::to_string(static_cast<unsigned>(phase));
    }
}

void populate_base_state_from_ram(const std::vector<std::uint8_t>& r,
    captain::FieldSessionPhase entry_phase, captain::PhaseSessionState& s,
    bool allow_keeper_result_hdc_fallback) {
    if (r.size() != 2048u) {
        throw std::invalid_argument("ram_hex must decode to exactly 2048 bytes");
    }
    auto word = [&](std::size_t addr) -> std::uint16_t {
        return static_cast<std::uint16_t>(unsigned(r[addr]) | (unsigned(r[addr + 1u]) << 8u));
    };

    s.phase = entry_phase;
    auto& f = s.current.field;
    f.side = r[0x5fb];
    f.ball_owner = r[0x441];
    f.ball_x = r[0x635];
    f.ball_y = r[0x637];
    f.ball_cell = r[0x5fe];
    f.elapsed = r[0x5ff];
    f.random_first = r[0xe2];
    f.random_second = r[0xe3];
    f.selected_defenders = r[0x600];
    f.movement_region = r[0x62a];
    f.teams = {{{r[0x2c], r[0x2d]}, {r[0x2e], r[0x2f]}}};

    for (std::size_t id = 0; id < 22u; ++id) {
        const std::size_t a = 0x300u + 12u * id;
        f.roster[id] = {r[a], r[a + 3u], word(a + 1u)};
        if (id == 0u || id == 11u) {
            f.keepers[id == 0u ? 0u : 1u] = {r[a + 5u], r[a + 6u], r[a + 7u], r[a + 10u]};
        } else {
            f.motion[captain::field_motion_index(static_cast<std::uint8_t>(id))] = {
                word(a + 5u), word(a + 7u), r[a + 9u], r[a + 10u]};
        }
    }

    s.current.clock = {word(0x5f7), r[0x5f9], r[0x63e], r[0x615], r[0x62d]};
    s.current.shared_recovery_flags = r[0x449];
    s.current.shared_recovery_timer = r[0x44a];

    s.experience = captain::ExperienceState{r[0x2a], r[0x26], {}};
    for (std::size_t i = 0; i < 11u; ++i) {
        s.experience->totals[i] = word(0x454u + 2u * i);
    }

    s.recovery = captain::RecoveryContext{r[0x442], r[0x43c], r[0x44c], r[0x44e], r[0x446], r[0x62c]};
    s.control = captain::ControlContext{r[0x614], r[0x517], r[0x5fd], r[0x617], word(0x642), r[0x8e], r[0x532]};
    s.scheduling = captain::SchedulingContext{
        r[0x613], r[0x618], r[0x44b], {r[0x601], r[0x602], r[0x603], r[0x604], r[0x605]}};
    s.action = captain::ActionContext{
        r[0x43b], r[0x621], r[0x61e], r[0x61f], r[0x628], r[0x444], r[0x443], word(0x61c)};
    s.area_defender_cursor = r[0x616];
    s.area_sequence_result = r[0x612];
    s.saved_ball_flight_flag = r[0x61b];
    s.score = captain::MatchScoreContext{r[0x28], r[0x29], r[0x629]};
    s.keeper_menu_action = r[0x43d];
    s.physical_ball_distance62b = r[0x62b];

    captain::SpecialMoveSessionContext smc{};
    smc.story_stage2b = r[0x2b];
    smc.flags448 = r[0x448];
    smc.cursor622 = r[0x622];
    smc.defense_effect445 = r[0x445];
    smc.defense_subtype43e = r[0x43e];
    smc.move_cost43f = word(0x43f);
    smc.prepared_strength32 = word(0x32);
    smc.retained_area_counter61a = r[0x61a];
    s.special_move_context = smc;

    captain::ClassicMatchLifecycleContext lifecycle{};
    lifecycle.stage = captain::ClassicMatchLifecycleStage::timed_match;
    lifecycle.period27 = r[0x27];
    lifecycle.opening44f = r[0x44f];
    lifecycle.opponent2b = r[0x2b];
    s.lifecycle = lifecycle;

    const auto side_before_flip =
        (entry_phase == captain::FieldSessionPhase::keeper_possession ||
         entry_phase == captain::FieldSessionPhase::keeper_outlet_entry)
            ? static_cast<std::uint8_t>(r[0x5fb] ^ 11u)
            : r[0x5fb];
    const auto history_subtype = static_cast<std::uint8_t>(r[0x43e] & 127u);
    if (allow_keeper_result_hdc_fallback && side_before_flip == 0u &&
        (r[0x60b] != r[0x43d] || r[0x606] != history_subtype)) {
        captain::KeeperAreaDefenseContext kad{};
        kad.actions = {r[0x43d], 255u, 255u, 255u};
        kad.subtypes = {history_subtype, 0u, 0u, 0u};
        kad.blink = r[0x620];
        s.area_defense = kad;
    } else {
        captain::HumanDefenseChoices hdc{};
        for (std::size_t i = 0; i < 5u; ++i) {
            hdc.actions[i] = r[0x60bu + i];
            hdc.subtypes[i] = r[0x606u + i];
        }
        s.human_defense_choices = hdc;
    }

    captain::AreaContactContext contact{};
    contact.cursor = r[0x616];
    contact.defense_action = r[0x43d];
    contact.defense_subtype = r[0x43e];
    contact.effect = r[0x445];
    contact.defender_power = word(0x32);
    contact.cost = word(0x43f);
    contact.loss = r[0x619];
    if (!allow_keeper_result_hdc_fallback ||
        entry_phase == captain::FieldSessionPhase::direct_keeper_result_pending) {
        contact.strength = r[0x71];
        contact.result = r[0x612];
    } else {
        contact.strength = ((r[0x71] >> 2u) == r[0x619])
            ? r[0x71]
            : (r[0x619] < 64u ? static_cast<std::uint8_t>(r[0x619] << 2u) : r[0x71]);
        contact.result =
            (entry_phase == captain::FieldSessionPhase::keeper_possession) ? std::uint8_t{3} : std::uint8_t{0};
    }
    contact.score = r[0x6f];
    contact.weakened = (r[0x3a] & 128u) != 0u;
    s.area_contact = contact;
}

captain::PhaseSessionState state_from_direct_ram(const std::vector<std::uint8_t>& r,
    captain::FieldSessionPhase entry_phase) {
    captain::PhaseSessionState s{};
    populate_base_state_from_ram(r, entry_phase, s, true);
    if (entry_phase == captain::FieldSessionPhase::direct_keeper_result_pending) {
        captain::validate_saved_classic_direct_keeper(s);
    } else {
        captain::validate_classic_direct_keeper_result(s);
    }
    return s;
}

enum class DirectResultOp { result, shot_finish, dribble_finish, outlet_prepare };

struct DirectResultRequest {
    DirectResultOp op{DirectResultOp::result};
    captain::PhaseSessionState input_state{};
    captain::ClassicDirectKeeperResultObservation observation{};
    std::optional<std::uint8_t> captured_keeper_y{};
};

DirectResultOp parse_direct_op(std::string_view token) {
    if (token == "result") return DirectResultOp::result;
    if (token == "shot_finish") return DirectResultOp::shot_finish;
    if (token == "dribble_finish") return DirectResultOp::dribble_finish;
    if (token == "outlet_prepare") return DirectResultOp::outlet_prepare;
    throw std::invalid_argument(std::string("Unsupported direct result op: ") + std::string(token));
}

captain::FieldEncounterPresentation parse_presentation_json(const JsonObject& obj) {
    reject_unknown_keys(
        obj, {"facing", "motion", "stamina", "display_flags", "effect_random_first", "result_effect_random_first"},
        "observation.presentation");
    const auto facing_it = obj.find("facing");
    const auto motion_it = obj.find("motion");
    if (facing_it == obj.end() || motion_it == obj.end()) {
        throw std::invalid_argument("observation.presentation requires facing and motion");
    }
    captain::FieldEncounterPresentation out{};
    out.facing = require_uint8(facing_it->second, "presentation.facing");
    out.motion = require_uint8(motion_it->second, "presentation.motion");
    if (const auto it = obj.find("stamina"); it != obj.end()) {
        (void)require_uint16(it->second, "presentation.stamina");
    }
    if (const auto it = obj.find("display_flags");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        out.display_flags = require_uint8(it->second, "presentation.display_flags");
    }
    if (const auto it = obj.find("effect_random_first");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        out.effect_random_first = require_uint8(it->second, "presentation.effect_random_first");
    }
    if (const auto it = obj.find("result_effect_random_first");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& arr = require_array(it->second, "presentation.result_effect_random_first");
        if (arr.size() != 2u) {
            throw std::invalid_argument("presentation.result_effect_random_first must contain 2 bytes");
        }
        out.result_effect_random_first = std::array<std::uint8_t, 2>{
            require_uint8(arr[0], "presentation.result_effect_random_first[0]"),
            require_uint8(arr[1], "presentation.result_effect_random_first[1]")};
    }
    return out;
}

captain::ClassicDirectKeeperShotScriptObservation parse_shot_script_json(const JsonObject& obj) {
    reject_unknown_keys(obj, {"direction62c", "random_second"}, "observation.shot_script");
    captain::ClassicDirectKeeperShotScriptObservation out{};
    if (const auto it = obj.find("direction62c");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        out.direction62c = require_uint8(it->second, "shot_script.direction62c");
    }
    if (const auto it = obj.find("random_second");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        out.random_second = require_uint8(it->second, "shot_script.random_second");
    }
    return out;
}

void populate_direct_observation(const JsonObject& req_obj, DirectResultRequest& req) {
    const auto obs_it = req_obj.find("observation");
    if (obs_it == req_obj.end()) {
        return;
    }
    const auto& obs_obj = require_object(obs_it->second, "observation");
    if (req.op == DirectResultOp::outlet_prepare) {
        reject_unknown_keys(obs_obj, {"captured_keeper_y"}, "observation");
        if (const auto y_it = obs_obj.find("captured_keeper_y");
            y_it != obs_obj.end() && !std::holds_alternative<std::nullptr_t>(y_it->second.data)) {
            req.captured_keeper_y = require_uint8(y_it->second, "observation.captured_keeper_y");
        }
        return;
    }
    reject_unknown_keys(obs_obj, {"presentation", "post_script_random", "shot_script"}, "observation");
    if (const auto p_it = obs_obj.find("presentation");
        p_it != obs_obj.end() && !std::holds_alternative<std::nullptr_t>(p_it->second.data)) {
        req.observation.presentation = parse_presentation_json(require_object(p_it->second, "observation.presentation"));
    }
    if (const auto r_it = obs_obj.find("post_script_random");
        r_it != obs_obj.end() && !std::holds_alternative<std::nullptr_t>(r_it->second.data)) {
        const auto& arr = require_array(r_it->second, "observation.post_script_random");
        if (arr.size() != 2u) {
            throw std::invalid_argument("observation.post_script_random must contain 2 bytes");
        }
        req.observation.post_script_random = std::array<std::uint8_t, 2>{
            require_uint8(arr[0], "observation.post_script_random[0]"),
            require_uint8(arr[1], "observation.post_script_random[1]")};
    }
    if (const auto s_it = obs_obj.find("shot_script");
        s_it != obs_obj.end() && !std::holds_alternative<std::nullptr_t>(s_it->second.data)) {
        req.observation.shot_script = parse_shot_script_json(require_object(s_it->second, "observation.shot_script"));
    }
}

DirectResultRequest parse_direct_result_request(const JsonObject& req_obj,
    std::optional<captain::PhaseSessionState>& decoded_state, std::string& pre_session_hex) {
    reject_unknown_keys(
        req_obj, {"version", "op", "ram_hex", "session_hex", "entry_phase", "observation"}, "request");
    const auto ver_it = req_obj.find("version");
    const auto op_it = req_obj.find("op");
    if (ver_it == req_obj.end() || require_string(ver_it->second, "version") != "CMJDIRECTRES1") {
        throw std::invalid_argument("Expected CMJDIRECTRES1 request version");
    }
    if (op_it == req_obj.end()) {
        throw std::invalid_argument("Missing request op");
    }
    DirectResultRequest req{};
    req.op = parse_direct_op(require_string(op_it->second, "op"));

    const auto ram_it = req_obj.find("ram_hex");
    const auto ses_it = req_obj.find("session_hex");
    const bool has_ram = ram_it != req_obj.end() && !std::holds_alternative<std::nullptr_t>(ram_it->second.data);
    const bool has_ses = ses_it != req_obj.end() && !std::holds_alternative<std::nullptr_t>(ses_it->second.data);
    if (has_ram == has_ses) {
        throw std::invalid_argument("Supply exactly one of ram_hex or session_hex");
    }

    std::optional<captain::FieldSessionPhase> entry_phase;
    if (const auto ep_it = req_obj.find("entry_phase");
        ep_it != req_obj.end() && !std::holds_alternative<std::nullptr_t>(ep_it->second.data)) {
        entry_phase = parse_direct_entry_phase(require_string(ep_it->second, "entry_phase"));
    }

    if (has_ram) {
        if (!entry_phase) {
            throw std::invalid_argument("entry_phase is required when ram_hex is supplied");
        }
        const auto ram_bytes = decode_hex(require_string(ram_it->second, "ram_hex"), "ram_hex");
        req.input_state = state_from_direct_ram(ram_bytes, *entry_phase);
    } else {
        const auto ses_bytes = decode_hex(require_string(ses_it->second, "session_hex"), "session_hex");
        std::string raw(reinterpret_cast<const char*>(ses_bytes.data()), ses_bytes.size());
        std::istringstream in(std::move(raw), std::ios::in | std::ios::binary);
        req.input_state = captain::load_phase_session(in);
        if (entry_phase && req.input_state.phase != *entry_phase) {
            throw std::invalid_argument("Loaded session_hex phase contradicts supplied entry_phase");
        }
    }
    pre_session_hex = serialize_session_hex(req.input_state);
    decoded_state = req.input_state;

    populate_direct_observation(req_obj, req);
    return req;
}

captain::PhaseSessionState prepare_direct_keeper_outlet_step(const captain::PhaseSessionState& input,
    std::optional<std::uint8_t> captured_keeper_y) {
    if (input.phase == captain::FieldSessionPhase::keeper_outlet_entry &&
        !captain::is_session_keeper_outcome_handoff(input)) {
        captain::validate_classic_direct_keeper_result(input);
        if (!captured_keeper_y) {
            throw std::invalid_argument("Keeper outlet needs the actual keeper Y");
        }
        auto ns = input;
        auto& field = ns.current.field;
        const auto side = field.side;
        const auto index = static_cast<std::size_t>(side == 0u ? 0u : 1u);
        field.ball_owner = side;
        const auto roll = static_cast<std::uint8_t>(field.random_first & 7u);
        const auto receiver = static_cast<std::uint8_t>(side + 5u + (roll >= 6u ? roll - 6u : roll));
        field.ball_x = field.keepers[index].penalty_duration;
        field.ball_y = *captured_keeper_y;
        field.ball_cell = captain::field_cell_at(field.ball_x, field.ball_y);
        if (field.ball_cell >= 240u) {
            throw std::invalid_argument("Direct keeper outlet ball coordinate is outside the pitch");
        }
        ns.action->auxiliary = 0;
        field.keepers[index].stun = 0;
        ns.recovery->ball_variant = static_cast<std::uint8_t>((field.random_first & 1u) + 1u);
        ns.action->action = 1;
        ns.recovery->attack_subtype = 0;
        captain::BoundaryRestartContext outlet{};
        outlet.caller = captain::BoundaryRestartCaller::keeper_outlet;
        outlet.recipient5fc = receiver;
        ns.boundary_restart = outlet;
        ns.phase = captain::FieldSessionPhase::keeper_outlet_pending;
        captain::validate_phase_session(ns);
        captain::validate_classic_direct_keeper_result(ns);
        return ns;
    }
    return captain::prepare_session_keeper_outlet(input, captured_keeper_y).state;
}

captain::ClassicDirectKeeperResultAdvance execute_direct_result_request(const DirectResultRequest& req,
    const captain::ShotContent& content) {
    switch (req.op) {
    case DirectResultOp::result:
        return captain::acknowledge_classic_direct_keeper_result(req.input_state, content, req.observation);
    case DirectResultOp::shot_finish:
        return captain::acknowledge_classic_direct_keeper_shot_finish(req.input_state, content, req.observation);
    case DirectResultOp::dribble_finish:
        return captain::acknowledge_classic_direct_keeper_dribble_finish(req.input_state, content, req.observation);
    case DirectResultOp::outlet_prepare:
        return captain::ClassicDirectKeeperResultAdvance{
            prepare_direct_keeper_outlet_step(req.input_state, req.captured_keeper_y), {}, false};
    }
    throw std::invalid_argument("Unsupported direct result operation");
}

void emit_direct_result_success(std::ostream& out, const captain::ClassicDirectKeeperResultAdvance& adv) {
    const auto& s = adv.state;
    const auto& f = s.current.field;
    const auto ses_hex = serialize_session_hex(s);
    const std::uint8_t opposing = s.recovery ? s.recovery->opposing_player : 0u;
    const std::uint8_t atk_sub = s.recovery ? s.recovery->attack_subtype : 0u;
    const std::uint8_t move_flags = s.action ? s.action->move_flags : 0u;
    const std::uint8_t ball_var = s.recovery ? s.recovery->ball_variant : 0u;
    const std::uint8_t left_g = s.score ? s.score->left_goals : 0u;
    const std::uint8_t right_g = s.score ? s.score->right_goals : 0u;

    out << "{\"ok\":true,\"session_hex\":";
    write_json_string(out, ses_hex);
    out << ",\"phase\":";
    write_json_string(out, direct_phase_token(s.phase));
    out << ",\"side\":" << unsigned(f.side)
        << ",\"ball_owner\":" << unsigned(f.ball_owner)
        << ",\"ball_x\":" << unsigned(f.ball_x)
        << ",\"ball_y\":" << unsigned(f.ball_y)
        << ",\"ball_cell\":" << unsigned(f.ball_cell)
        << ",\"area_sequence_result\":" << unsigned(s.area_sequence_result)
        << ",\"area_defender_cursor\":" << unsigned(s.area_defender_cursor)
        << ",\"opposing_player\":" << unsigned(opposing)
        << ",\"attack_subtype\":" << unsigned(atk_sub)
        << ",\"move_flags\":" << unsigned(move_flags)
        << ",\"ball_variant\":" << unsigned(ball_var)
        << ",\"selected_defenders\":" << unsigned(f.selected_defenders)
        << ",\"keepers\":[";
    for (std::size_t i = 0; i < 2u; ++i) {
        if (i != 0u) out << ',';
        out << "{\"timer\":" << unsigned(f.keepers[i].timer)
            << ",\"penalty\":" << unsigned(f.keepers[i].penalty)
            << ",\"penalty_duration\":" << unsigned(f.keepers[i].penalty_duration)
            << ",\"stun\":" << unsigned(f.keepers[i].stun) << '}';
    }
    out << "],\"left_goals\":" << unsigned(left_g)
        << ",\"right_goals\":" << unsigned(right_g)
        << ",\"xp_words\":[";
    for (std::size_t i = 0; i < 11u; ++i) {
        if (i != 0u) out << ',';
        out << (s.experience ? unsigned(s.experience->totals[i]) : 0u);
    }
    out << "],\"presentation_scripts\":[";
    bool first_script = true;
    for (const auto& item : adv.presentation) {
        if (item.kind == captain::ControlPresentationKind::script) {
            if (!first_script) out << ',';
            first_script = false;
            out << unsigned(item.id);
        }
    }
    out << "],\"side_music_requested\":" << (adv.side_music_requested ? "true" : "false") << "}\n";
}

void emit_direct_result_error(std::ostream& out, std::string_view message,
    const std::optional<captain::PhaseSessionState>& decoded_state, std::string_view pre_session_hex) {
    out << "{\"ok\":false,\"error\":";
    write_json_string(out, message);
    if (decoded_state) {
        const auto after_hex = serialize_session_hex(*decoded_state);
        if (after_hex != pre_session_hex) {
            out << ",\"atomic_violation\":true";
        } else {
            out << ",\"session_hex\":";
            write_json_string(out, pre_session_hex);
        }
    }
    out << "}\n";
}

#ifdef _MSC_VER
#define CAPTAIN_LAB_NOINLINE __declspec(noinline)
#else
#define CAPTAIN_LAB_NOINLINE
#endif

std::unique_ptr<captain::ShotContent> load_shot_content_unique(const std::string& pack_path) {
    std::ifstream pack_stream(pack_path, std::ios::binary);
    if (!pack_stream) {
        throw std::invalid_argument(std::string("Unable to open shot pack: ") + pack_path);
    }
    auto content = std::make_unique<captain::ShotContent>();
    *content = captain::load_shot_content(pack_stream);
    return content;
}

CAPTAIN_LAB_NOINLINE int run_direct_result_batch(const std::string& pack_path) {
    std::unique_ptr<captain::ShotContent> content;
    try {
        content = load_shot_content_unique(pack_path);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }

    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        bool blank = true;
        for (const unsigned char ch : line) {
            if (!std::isspace(ch)) {
                blank = false;
                break;
            }
        }
        if (blank) {
            continue;
        }

        std::optional<captain::PhaseSessionState> decoded_state{};
        std::string pre_session_hex;
        try {
            const auto parsed = JsonParser(line).parse();
            const auto req = parse_direct_result_request(
                require_object(parsed, "request"), decoded_state, pre_session_hex);
            const auto adv = execute_direct_result_request(req, *content);
            emit_direct_result_success(std::cout, adv);
        } catch (const std::exception& e) {
            emit_direct_result_error(std::cout, e.what(), decoded_state, pre_session_hex);
        }
    }
    std::cout.flush();
    return 0;
}

bool require_bool(const JsonValue& v, std::string_view label) {
    if (!std::holds_alternative<bool>(v.data)) {
        throw std::invalid_argument(std::string(label) + " must be a JSON boolean");
    }
    return std::get<bool>(v.data);
}

std::string_view presentation_kind_token(captain::ControlPresentationKind kind) {
    using K = captain::ControlPresentationKind;
    switch (kind) {
    case K::display: return "display";
    case K::script: return "script";
    case K::field_map: return "field_map";
    case K::sprite: return "sprite";
    case K::clear_overlay: return "clear_overlay";
    case K::wait_frames: return "wait_frames";
    }
    return "unknown";
}

std::string_view restart_kind_token(captain::BoundaryRestartKind kind) {
    using R = captain::BoundaryRestartKind;
    switch (kind) {
    case R::throw_in: return "throw_in";
    case R::corner: return "corner";
    case R::goal_kick: return "goal_kick";
    }
    return "unknown";
}

std::string_view general_pass_route_token(captain::GeneralPassContactRoute route) {
    using G = captain::GeneralPassContactRoute;
    switch (route) {
    case G::next_defender: return "next_defender";
    case G::loop_complete: return "loop_complete";
    case G::blocked_ball: return "blocked_ball";
    case G::intercepted: return "intercepted";
    case G::added_time: return "added_time";
    case G::period_end: return "period_end";
    }
    return "unknown";
}

std::string_view clock_continuation_token(captain::ClockContinuation clk) {
    using C = captain::ClockContinuation;
    switch (clk) {
    case C::ready: return "ready";
    case C::added_time_presentation: return "added_time_presentation";
    case C::period_end: return "period_end";
    }
    return "unknown";
}

CAPTAIN_LAB_NOINLINE void apply_batch_ram_options(const JsonObject& opt_obj, captain::PhaseSessionState& s) {
    reject_unknown_keys(
        opt_obj,
        {"omit_area_contact", "omit_keeper_menu_action", "omit_lifecycle", "clear_special_32",
         "clear_special_move_context", "clear_retained_area_counter61a", "keeper_area_present",
         "keeper_area_counter", "area_ai_target", "shot_flight", "ball_trajectory",
         "area_defense", "hdc_actions", "hdc_subtypes", "keeper_menu_action",
         "omit_action", "omit_control", "omit_recovery", "omit_scheduling", "omit_score",
         "omit_physical_ball_distance62b", "omit_human_defense_choices",
         "clear_special_aliases", "clear_special_story", "boundary_restart_corner"},
        "ram_options");
    auto opt_bool = [&](std::string_view key, bool def) -> bool {
        const auto it = opt_obj.find(std::string(key));
        if (it == opt_obj.end() || std::holds_alternative<std::nullptr_t>(it->second.data)) return def;
        return require_bool(it->second, key);
    };
    if (opt_bool("omit_area_contact", true)) s.area_contact.reset();
    if (opt_bool("omit_keeper_menu_action", false)) s.keeper_menu_action.reset();
    if (opt_bool("omit_lifecycle", false)) s.lifecycle.reset();
    if (opt_bool("omit_action", false)) s.action.reset();
    if (opt_bool("omit_control", false)) s.control.reset();
    if (opt_bool("omit_recovery", false)) s.recovery.reset();
    if (opt_bool("omit_scheduling", false)) s.scheduling.reset();
    if (opt_bool("omit_score", false)) s.score.reset();
    if (opt_bool("omit_physical_ball_distance62b", false)) s.physical_ball_distance62b.reset();
    if (opt_bool("omit_human_defense_choices", false)) s.human_defense_choices.reset();
    if (opt_bool("boundary_restart_corner", false)) {
        captain::BoundaryRestartContext brc{};
        brc.caller = captain::BoundaryRestartCaller::corner;
        s.boundary_restart = brc;
    }
    if (opt_bool("clear_special_move_context", false)) {
        s.special_move_context.reset();
    } else if (s.special_move_context) {
        if (opt_bool("clear_special_32", false)) s.special_move_context->prepared_strength32.reset();
        if (opt_bool("clear_retained_area_counter61a", false)) s.special_move_context->retained_area_counter61a.reset();
        if (opt_bool("clear_special_aliases", false)) {
            s.special_move_context->cursor622.reset();
            s.special_move_context->defense_effect445.reset();
            s.special_move_context->defense_subtype43e.reset();
            s.special_move_context->move_cost43f.reset();
            s.special_move_context->prepared_strength32.reset();
            s.special_move_context->retained_area_counter61a.reset();
        }
        if (opt_bool("clear_special_story", false)) {
            s.special_move_context->story_stage2b.reset();
            s.special_move_context->flags448.reset();
        }
    }
    if (opt_bool("keeper_area_present", false)) {
        std::uint8_t cnt = 255u;
        if (const auto it = opt_obj.find("keeper_area_counter");
            it != opt_obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            cnt = require_uint8(it->second, "keeper_area_counter");
        }
        s.keeper_area = captain::KeeperAreaContext{cnt};
    }
    if (const auto it = opt_obj.find("keeper_menu_action");
        it != opt_obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        s.keeper_menu_action = require_uint8(it->second, "keeper_menu_action");
    }
    if (const auto it = opt_obj.find("area_ai_target");
        it != opt_obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& arr = require_array(it->second, "area_ai_target");
        if (arr.size() != 3u) throw std::invalid_argument("area_ai_target requires 3 integers");
        s.area_ai_target = captain::PhaseSessionState::AreaAiTarget{
            require_uint8(arr[0], "area_ai_target[0]"),
            require_uint8(arr[1], "area_ai_target[1]"),
            require_uint16(arr[2], "area_ai_target[2]")};
    }
    if (const auto it = opt_obj.find("shot_flight");
        it != opt_obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& arr = require_array(it->second, "shot_flight");
        if (arr.size() != 4u) throw std::invalid_argument("shot_flight requires 4 values");
        s.shot_flight = captain::ShotFlightContext{
            require_uint8(arr[0], "shot_flight[0]"),
            require_uint8(arr[1], "shot_flight[1]"),
            require_uint8(arr[2], "shot_flight[2]"),
            require_bool(arr[3], "shot_flight[3]")};
    }
    if (const auto it = opt_obj.find("ball_trajectory");
        it != opt_obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& arr = require_array(it->second, "ball_trajectory");
        if (arr.size() != 6u) throw std::invalid_argument("ball_trajectory requires 6 integers");
        s.ball_trajectory = captain::BallTrajectoryContext{
            require_uint16(arr[0], "ball_trajectory[0]"),
            require_uint16(arr[1], "ball_trajectory[1]"),
            require_uint16(arr[2], "ball_trajectory[2]"),
            require_uint16(arr[3], "ball_trajectory[3]"),
            require_uint8(arr[4], "ball_trajectory[4]"),
            require_uint8(arr[5], "ball_trajectory[5]")};
    }
    if (const auto it = opt_obj.find("area_defense");
        it != opt_obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& ad_obj = require_object(it->second, "area_defense");
        reject_unknown_keys(ad_obj, {"actions", "subtypes", "blink", "pressed"}, "area_defense");
        captain::KeeperAreaDefenseContext kad{};
        if (const auto ait = ad_obj.find("actions"); ait != ad_obj.end()) {
            const auto& arr = require_array(ait->second, "area_defense.actions");
            if (arr.size() != 4u) throw std::invalid_argument("area_defense.actions needs 4 bytes");
            for (std::size_t i = 0; i < 4u; ++i) kad.actions[i] = require_uint8(arr[i], "actions[i]");
        }
        if (const auto sit = ad_obj.find("subtypes"); sit != ad_obj.end()) {
            const auto& arr = require_array(sit->second, "area_defense.subtypes");
            if (arr.size() != 4u) throw std::invalid_argument("area_defense.subtypes needs 4 bytes");
            for (std::size_t i = 0; i < 4u; ++i) kad.subtypes[i] = require_uint8(arr[i], "subtypes[i]");
        }
        if (const auto bit = ad_obj.find("blink"); bit != ad_obj.end()) {
            kad.blink = require_uint8(bit->second, "area_defense.blink");
        }
        if (const auto pit = ad_obj.find("pressed"); pit != ad_obj.end()) {
            kad.pressed = require_uint8(pit->second, "area_defense.pressed");
        }
        s.area_defense = kad;
    }
    if (const auto it = opt_obj.find("hdc_actions");
        it != opt_obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& arr = require_array(it->second, "hdc_actions");
        if (arr.size() != 5u) throw std::invalid_argument("hdc_actions requires 5 bytes");
        if (!s.human_defense_choices) s.human_defense_choices = captain::HumanDefenseChoices{};
        for (std::size_t i = 0; i < 5u; ++i) s.human_defense_choices->actions[i] = require_uint8(arr[i], "hdc_actions[i]");
    }
    if (const auto it = opt_obj.find("hdc_subtypes");
        it != opt_obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& arr = require_array(it->second, "hdc_subtypes");
        if (arr.size() != 5u) throw std::invalid_argument("hdc_subtypes requires 5 bytes");
        if (!s.human_defense_choices) s.human_defense_choices = captain::HumanDefenseChoices{};
        for (std::size_t i = 0; i < 5u; ++i) s.human_defense_choices->subtypes[i] = require_uint8(arr[i], "hdc_subtypes[i]");
    }
}

CAPTAIN_LAB_NOINLINE std::unique_ptr<captain::PhaseSessionState> decode_batch_session(const JsonObject& obj,
    std::unique_ptr<captain::PhaseSessionState>& decoded_state, std::string& pre_session_hex,
    bool serialize_ram_immediately = true) {
    const auto ses_it = obj.find("session_hex");
    const auto ram_it = obj.find("ram_hex");
    const bool has_ses = ses_it != obj.end() && !std::holds_alternative<std::nullptr_t>(ses_it->second.data);
    const bool has_ram = ram_it != obj.end() && !std::holds_alternative<std::nullptr_t>(ram_it->second.data);
    if (has_ses == has_ram) {
        throw std::invalid_argument("Supply exactly one of session_hex or ram_hex");
    }
    std::unique_ptr<captain::PhaseSessionState> state;
    if (has_ram) {
        const auto ep_it = obj.find("entry_phase");
        if (ep_it == obj.end()) {
            throw std::invalid_argument("entry_phase is required when ram_hex is supplied");
        }
        const auto phase_val = static_cast<captain::FieldSessionPhase>(require_uint16(ep_it->second, "entry_phase"));
        const auto ram_bytes = decode_hex(require_string(ram_it->second, "ram_hex"), "ram_hex");
        state = std::make_unique<captain::PhaseSessionState>();
        populate_base_state_from_ram(ram_bytes, phase_val, *state, false);
        if (const auto opt_it = obj.find("ram_options");
            opt_it != obj.end() && !std::holds_alternative<std::nullptr_t>(opt_it->second.data)) {
            apply_batch_ram_options(require_object(opt_it->second, "ram_options"), *state);
        } else {
            state->area_contact.reset();
        }
    } else {
        const auto ses_bytes = decode_hex(require_string(ses_it->second, "session_hex"), "session_hex");
        std::string raw(reinterpret_cast<const char*>(ses_bytes.data()), ses_bytes.size());
        std::istringstream in(std::move(raw), std::ios::in | std::ios::binary);
        state = std::make_unique<captain::PhaseSessionState>(captain::load_phase_session(in));
    }
    if (!has_ram || serialize_ram_immediately) {
        pre_session_hex = serialize_session_hex(*state);
        decoded_state = std::make_unique<captain::PhaseSessionState>(*state);
    }
    return state;
}

void emit_batch_error(std::ostream& out, std::string_view message,
    const std::unique_ptr<captain::PhaseSessionState>& decoded_state, std::string_view pre_session_hex) {
    std::optional<captain::PhaseSessionState> opt;
    if (decoded_state) {
        opt = *decoded_state;
    }
    emit_direct_result_error(out, message, opt, pre_session_hex);
}

std::optional<captain::FieldEncounterPresentation> parse_optional_presentation(const JsonObject& obj,
    std::string_view key = "presentation") {
    const auto it = obj.find(std::string(key));
    if (it == obj.end() || std::holds_alternative<std::nullptr_t>(it->second.data)) {
        return std::nullopt;
    }
    return parse_presentation_json(require_object(it->second, key));
}

void emit_common_batch_header(std::ostream& out, const captain::PhaseSessionState& s,
    const std::vector<captain::ControlPresentationRequest>& pres) {
    const auto& f = s.current.field;
    const auto ses_hex = serialize_session_hex(s);
    out << "{\"ok\":true,\"session_hex\":";
    write_json_string(out, ses_hex);
    out << ",\"phase\":" << static_cast<unsigned>(s.phase)
        << ",\"side\":" << unsigned(f.side)
        << ",\"ball_owner\":" << unsigned(f.ball_owner)
        << ",\"ball_x\":" << unsigned(f.ball_x)
        << ",\"ball_y\":" << unsigned(f.ball_y)
        << ",\"ball_cell\":" << unsigned(f.ball_cell)
        << ",\"elapsed\":" << unsigned(f.elapsed)
        << ",\"selected_defenders\":" << unsigned(f.selected_defenders)
        << ",\"opposing_player\":" << unsigned(s.recovery ? s.recovery->opposing_player : 0u)
        << ",\"area_defender_cursor\":" << unsigned(s.area_defender_cursor)
        << ",\"area_sequence_result\":" << unsigned(s.area_sequence_result)
        << ",\"action_present\":" << (s.action ? "true" : "false")
        << ",\"action_id\":" << unsigned(s.action ? s.action->action : 0u)
        << ",\"menu_route\":" << unsigned(s.action ? s.action->menu_route : 0u)
        << ",\"cursor61e\":" << unsigned(s.action ? s.action->cursor : 0u)
        << ",\"cursor61f\":" << unsigned(s.action ? s.action->flash_counter : 0u)
        << ",\"attack_subtype\":" << unsigned(s.recovery ? s.recovery->attack_subtype : 0u)
        << ",\"left_goals\":" << unsigned(s.score ? s.score->left_goals : 0u)
        << ",\"right_goals\":" << unsigned(s.score ? s.score->right_goals : 0u)
        << ",\"presentation\":[";
    for (std::size_t i = 0; i < pres.size(); ++i) {
        if (i != 0u) out << ',';
        out << "{\"kind\":";
        write_json_string(out, presentation_kind_token(pres[i].kind));
        out << ",\"id\":" << unsigned(pres[i].id)
            << ",\"slot\":" << unsigned(pres[i].slot) << '}';
    }
    out << ']';
}

struct KeeperEventBatchOutput {
    std::unique_ptr<captain::PhaseSessionState> state{std::make_unique<captain::PhaseSessionState>()};
    std::vector<captain::ControlPresentationRequest> presentation{};
    bool prefix_complete{false};
    captain::ClockContinuation clock{captain::ClockContinuation::ready};
    unsigned rounds{0};
    std::optional<std::uint8_t> winner{};
    std::optional<captain::BoundaryRestartKind> restart{};
};

CAPTAIN_LAB_NOINLINE std::unique_ptr<KeeperEventBatchOutput> execute_keeper_event_request(
    const JsonObject& obj, const captain::PhaseSessionState& input, const captain::ShotContent& content) {
    reject_unknown_keys(
        obj, {"version", "op", "session_hex", "ram_hex", "entry_phase", "ram_options",
              "presentation", "random_values", "observed_motion532"},
        "keeper_event_request");
    const auto op_it = obj.find("op");
    if (op_it == obj.end()) {
        throw std::invalid_argument("Missing op in keeper event request");
    }
    const auto& op = require_string(op_it->second, "op");
    const auto pres_opt = parse_optional_presentation(obj);
    std::optional<std::array<std::uint8_t, 2>> rand_opt{};
    if (const auto it = obj.find("random_values");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& arr = require_array(it->second, "random_values");
        if (arr.size() != 2u) {
            throw std::invalid_argument("random_values must contain 2 bytes");
        }
        rand_opt = std::array<std::uint8_t, 2>{
            require_uint8(arr[0], "random_values[0]"),
            require_uint8(arr[1], "random_values[1]")};
    }
    std::optional<std::uint8_t> motion532{};
    if (const auto it = obj.find("observed_motion532");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        motion532 = require_uint8(it->second, "observed_motion532");
    }

    auto out = std::make_unique<KeeperEventBatchOutput>();
    if (op == "begin_contacts") {
        *out->state = captain::begin_keeper_event_contacts(input);
    } else if (op == "compare_contact") {
        auto adv = captain::compare_next_keeper_event_contact(input, content);
        *out->state = std::move(adv.state);
        out->prefix_complete = adv.prefix_complete;
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "acknowledge_contact") {
        if (!pres_opt) {
            throw std::invalid_argument("acknowledge_contact requires presentation");
        }
        auto adv = captain::acknowledge_keeper_event_contact(input, *pres_opt, content);
        *out->state = std::move(adv.state);
        out->prefix_complete = adv.prefix_complete;
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "resume_contact_clock") {
        auto adv = captain::resume_keeper_event_contact_clock(input, content);
        *out->state = std::move(adv.state);
        out->prefix_complete = adv.prefix_complete;
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "advance_contact") {
        auto adv = captain::advance_keeper_event_contact(input);
        *out->state = std::move(adv.state);
        out->prefix_complete = adv.prefix_complete;
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "race_ball") {
        auto adv = captain::race_keeper_event_ball(input, content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->restart = adv.restart;
        out->winner = adv.winner;
        out->rounds = adv.rounds;
    } else if (op == "acknowledge_timeout") {
        if (!pres_opt) {
            throw std::invalid_argument("acknowledge_timeout requires presentation");
        }
        auto adv = captain::acknowledge_keeper_event_timeout(input, *pres_opt, rand_opt);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->restart = adv.restart;
        out->winner = adv.winner;
        out->rounds = adv.rounds;
    } else if (op == "recover_ball") {
        auto adv = captain::recover_keeper_event_ball(input, content, motion532);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->restart = adv.restart;
        out->winner = adv.winner;
        out->rounds = adv.rounds;
    } else if (op == "continue_interception") {
        auto adv = captain::continue_keeper_event_interception(input, motion532);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->restart = adv.restart;
        out->winner = adv.winner;
        out->rounds = adv.rounds;
    } else if (op == "enter_area") {
        auto adv = captain::enter_keeper_event_area(input);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->restart = adv.restart;
        out->winner = adv.winner;
        out->rounds = adv.rounds;
    } else if (op == "begin_control") {
        auto adv = captain::begin_classic_keeper_control(input);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
    } else if (op == "prepare_control") {
        auto adv = captain::prepare_classic_keeper_control(input, pres_opt);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
    } else {
        throw std::invalid_argument(std::string("Unsupported keeper event op: ") + op);
    }
    return out;
}

CAPTAIN_LAB_NOINLINE int run_keeper_event_batch(const std::string& pack_path) {
    std::unique_ptr<captain::ShotContent> content;
    try {
        content = load_shot_content_unique(pack_path);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        bool blank = true;
        for (const unsigned char ch : line) {
            if (!std::isspace(ch)) { blank = false; break; }
        }
        if (blank) continue;

        std::unique_ptr<captain::PhaseSessionState> decoded_state{};
        std::string pre_session_hex;
        try {
            const auto parsed = JsonParser(line).parse();
            const auto& obj = require_object(parsed, "request");
            const auto ver_it = obj.find("version");
            if (ver_it == obj.end() || require_string(ver_it->second, "version") != "CMJKEEPEV1") {
                throw std::invalid_argument("Expected CMJKEEPEV1 request version");
            }
            const auto input = decode_batch_session(obj, decoded_state, pre_session_hex);
            const auto out = execute_keeper_event_request(obj, *input, *content);
            emit_common_batch_header(std::cout, *out->state, out->presentation);
            std::cout << ",\"prefix_complete\":" << (out->prefix_complete ? "true" : "false")
                      << ",\"clock\":";
            write_json_string(std::cout, clock_continuation_token(out->clock));
            std::cout << ",\"rounds\":" << out->rounds << ",\"winner\":";
            if (out->winner) std::cout << unsigned(*out->winner);
            else std::cout << "null";
            std::cout << ",\"restart\":";
            if (out->restart) write_json_string(std::cout, restart_kind_token(*out->restart));
            else std::cout << "null";
            std::cout << "}\n";
        } catch (const std::exception& e) {
            emit_batch_error(std::cout, e.what(), decoded_state, pre_session_hex);
        }
    }
    std::cout.flush();
    return 0;
}


struct OpponentAreaShotLifecycleOutput {
    std::unique_ptr<captain::PhaseSessionState> state{std::make_unique<captain::PhaseSessionState>()};
    std::vector<captain::ControlPresentationRequest> presentation{};
    captain::ClockContinuation clock{captain::ClockContinuation::ready};
    std::optional<captain::BoundaryRestartKind> restart{};
    std::optional<std::uint8_t> outlet_recipient{};
};

std::unique_ptr<captain::BallVelocityContent> parse_optional_velocity_qwave(const JsonObject& obj) {
    const auto qit = obj.find("quarter_wave");
    if (qit == obj.end() || std::holds_alternative<std::nullptr_t>(qit->second.data)) {
        return {};
    }
    const auto& qarr = require_array(qit->second, "quarter_wave");
    if (qarr.size() != 64u) throw std::invalid_argument("quarter_wave requires 64 ints");
    auto vel = std::make_unique<captain::BallVelocityContent>();
    for (std::size_t i = 0; i < 64u; ++i) vel->quarter_wave[i] = require_uint16(qarr[i], "quarter_wave[i]");
    return vel;
}

captain::AreaShotFlightPosition parse_flight_pos_array(const JsonObject& obj) {
    const auto fit = obj.find("flight_pos");
    if (fit == obj.end() || std::holds_alternative<std::nullptr_t>(fit->second.data)) {
        throw std::invalid_argument("flight_pos is required");
    }
    const auto& arr = require_array(fit->second, "flight_pos");
    if (arr.size() != 4u) throw std::invalid_argument("flight_pos requires 4 ints");
    return captain::AreaShotFlightPosition{
        require_uint8(arr[0], "flight_pos[0]"),
        require_uint8(arr[1], "flight_pos[1]"),
        require_uint16(arr[2], "flight_pos[2]"),
        require_uint16(arr[3], "flight_pos[3]")};
}

CAPTAIN_LAB_NOINLINE std::unique_ptr<OpponentAreaShotLifecycleOutput> execute_oasl_request(
    const JsonObject& obj, const captain::PhaseSessionState& input, const captain::ShotContent& content) {
    reject_unknown_keys(
        obj, {"version", "op", "session_hex", "ram_hex", "entry_phase", "ram_options",
              "presentation", "observed_motion", "unopposed_defense_action",
              "flight_pos", "distance", "quarter_wave", "facing", "motion",
              "pipeline_kind", "keeper_action", "current_keeper_y", "baseline_score",
              "goal_presentation", "stunned_thresholds", "opponent_team", "random_values"},
        "oasl_request");
    const auto op_it = obj.find("op");
    if (op_it == obj.end()) throw std::invalid_argument("Missing op in CMJOASL1 request");
    const auto& op = require_string(op_it->second, "op");
    const auto pres_opt = parse_optional_presentation(obj);
    auto out = std::make_unique<OpponentAreaShotLifecycleOutput>();

    auto req_pres = [&]() -> captain::FieldEncounterPresentation {
        if (!pres_opt) throw std::invalid_argument("Operation requires presentation");
        return *pres_opt;
    };
    auto opt_u8 = [&](std::string_view key) -> std::optional<std::uint8_t> {
        const auto it = obj.find(std::string(key));
        if (it == obj.end() || std::holds_alternative<std::nullptr_t>(it->second.data)) return std::nullopt;
        return require_uint8(it->second, key);
    };

    if (op == "choose_attack") {
        auto adv = captain::choose_opponent_area_shot_attack(input, content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "prepare_attack") {
        auto adv = captain::prepare_opponent_area_shot_attack(input, content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "begin_prefix") {
        auto adv = captain::begin_opponent_area_shot_prefix(input);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "ack_prefix") {
        auto adv = captain::acknowledge_opponent_area_shot_prefix(input, req_pres());
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "compare_defender") {
        auto adv = captain::compare_opponent_area_shot_defender(input, content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "advance_contact_clock") {
        auto adv = captain::advance_opponent_area_shot_contact_clock(input, content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "resume_contact_clock") {
        auto adv = captain::resume_opponent_area_shot_contact_clock(input);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "ack_contact") {
        auto adv = captain::acknowledge_opponent_area_shot_contact(input, req_pres());
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "advance_defender") {
        auto adv = captain::advance_opponent_area_shot_defender(input);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "advance_prefix_clock") {
        auto adv = captain::advance_opponent_area_shot_prefix_clock(input, content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "resume_prefix_clock") {
        auto adv = captain::resume_opponent_area_shot_prefix_clock(input);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "dispatch") {
        auto adv = captain::dispatch_opponent_area_shot(input, content, opt_u8("observed_motion"));
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "ack_attack") {
        auto adv = captain::acknowledge_opponent_area_shot_attack(
            input, req_pres(), content, opt_u8("unopposed_defense_action"));
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "resume_attack_clock") {
        auto adv = captain::resume_opponent_area_shot_attack_clock(
            input, content.capture_clearance ? &*content.capture_clearance : nullptr);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "prepare_approach") {
        if (!content.approach) throw std::invalid_argument("Shot pack missing approach content");
        auto res = captain::prepare_opponent_area_shot_approach(input, *content.approach);
        *out->state = std::move(res.state);
    } else if (op == "begin_shot_flight") {
        if (!content.movement) throw std::invalid_argument("Shot pack missing movement content");
        auto vel = parse_optional_velocity_qwave(obj);
        if (!vel) throw std::invalid_argument("begin_shot_flight requires quarter_wave");
        *out->state = captain::begin_opponent_area_shot_flight(
            input, parse_flight_pos_array(obj), content.movement->geometry, *vel);
    } else if (op == "begin_pass_flight") {
        if (!content.movement) throw std::invalid_argument("Shot pack missing movement content");
        auto vel = parse_optional_velocity_qwave(obj);
        const auto dit = obj.find("distance");
        if (!vel || dit == obj.end()) throw std::invalid_argument("begin_pass_flight requires quarter_wave and distance");
        *out->state = captain::begin_opponent_area_pass_flight(
            input, parse_flight_pos_array(obj), require_uint16(dit->second, "distance"),
            content.movement->geometry, *vel);
    } else if (op == "cont_after_pres") {
        if (!content.contact) throw std::invalid_argument("Shot pack missing contact content");
        const auto res = captain::continue_session_opponent_area_shot_after_presentation(
            input, require_uint8(obj.at("facing"), "facing"),
            require_uint8(obj.at("motion"), "motion"), *content.contact,
            opt_u8("unopposed_defense_action"));
        *out->state = res.state;
        out->clock = res.prelude ? res.prelude->clock.continuation : captain::ClockContinuation::ready;
    } else if (op == "cont_resume_clock") {
        *out->state = captain::resume_session_opponent_area_shot_attack_clock(input);
    } else if (op == "cont_prepare_approach") {
        if (!content.approach) throw std::invalid_argument("Shot pack missing approach content");
        *out->state = captain::prepare_session_opponent_area_shot_approach(input, *content.approach).state;
    } else if (op == "cont_begin_flight") {
        if (!content.movement) throw std::invalid_argument("Shot pack missing movement content");
        auto vel = parse_optional_velocity_qwave(obj);
        if (!vel) throw std::invalid_argument("cont_begin_flight requires quarter_wave");
        *out->state = captain::begin_session_opponent_area_shot_flight(
            input, parse_flight_pos_array(obj), content.movement->geometry, *vel);
    } else if (op == "cont_advance_cell") {
        *out->state = captain::advance_session_opponent_area_shot_ball_cell(input).state;
    } else if (op == "cont_resolve_cell") {
        *out->state = captain::resolve_session_opponent_area_shot_ball_cell(input);
    } else if (op == "cont_enter_keeper") {
        *out->state = captain::enter_session_opponent_area_shot_keeper(input);
    } else if (op == "step_pipeline") {
        captain::AreaShotPipelineInput pipe_in{};
        if (const auto kit = obj.find("pipeline_kind");
            kit != obj.end() && !std::holds_alternative<std::nullptr_t>(kit->second.data)) {
            const auto& k = require_string(kit->second, "pipeline_kind");
            if (k == "acknowledge") pipe_in.kind = captain::AreaShotPipelineInputKind::acknowledge;
            else if (k != "advance") throw std::invalid_argument("Invalid pipeline_kind");
        }
        if (pres_opt) {
            pipe_in.presentation = captain::AreaShotPresentationObservation{
                pres_opt->facing, pres_opt->motion, pres_opt->effect_random_first};
        }
        if (const auto it = obj.find("flight_pos");
            it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            pipe_in.position = parse_flight_pos_array(obj);
        }
        pipe_in.unopposed_defense_action = opt_u8("unopposed_defense_action");
        pipe_in.keeper_action = opt_u8("keeper_action");
        pipe_in.current_keeper_y = opt_u8("current_keeper_y");
        pipe_in.opponent_team = opt_u8("opponent_team");
        if (const auto it = obj.find("baseline_score");
            it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            const auto& arr = require_array(it->second, "baseline_score");
            if (arr.size() != 3u) throw std::invalid_argument("baseline_score needs 3 bytes");
            pipe_in.baseline_score = captain::MatchScoreContext{
                require_uint8(arr[0], "bs[0]"), require_uint8(arr[1], "bs[1]"), require_uint8(arr[2], "bs[2]")};
        }
        if (const auto it = obj.find("stunned_thresholds");
            it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            const auto& arr = require_array(it->second, "stunned_thresholds");
            if (arr.size() != 2u) throw std::invalid_argument("stunned_thresholds needs 2 bytes");
            pipe_in.stunned_thresholds = std::array<std::uint8_t, 2>{
                require_uint8(arr[0], "st[0]"), require_uint8(arr[1], "st[1]")};
        }
        if (const auto it = obj.find("random_values");
            it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            const auto& arr = require_array(it->second, "random_values");
            if (arr.size() != 2u) throw std::invalid_argument("random_values needs 2 bytes");
            pipe_in.random_values = std::array<std::uint8_t, 2>{
                require_uint8(arr[0], "rv[0]"), require_uint8(arr[1], "rv[1]")};
        }
        auto vel = parse_optional_velocity_qwave(obj);
        auto res = captain::step_area_shot_pipeline(
            input, pipe_in,
            captain::AreaShotPipelineContent{
                content, vel.get(), content.capture_clearance ? &*content.capture_clearance : nullptr});
        *out->state = std::move(res.state);
        out->presentation = std::move(res.presentation);
        out->restart = res.restart;
        out->outlet_recipient = res.outlet_recipient;
    } else {
        throw std::invalid_argument(std::string("Unsupported CMJOASL1 op: ") + op);
    }
    return out;
}

CAPTAIN_LAB_NOINLINE void emit_oasl_success(std::ostream& out, const OpponentAreaShotLifecycleOutput& res) {
    const auto& s = *res.state;
    const auto& f = s.current.field;
    emit_common_batch_header(out, s, res.presentation);
    out << ",\"clock\":";
    write_json_string(out, clock_continuation_token(res.clock));
    out << ",\"power\":" << unsigned(s.action ? s.action->power : 0u)
        << ",\"move_effect\":" << unsigned(s.action ? s.action->move_effect : 0u)
        << ",\"move_flags\":" << unsigned(s.action ? s.action->move_flags : 0u)
        << ",\"ball_variant\":" << unsigned(s.recovery ? s.recovery->ball_variant : 0u)
        << ",\"last_carrier_cell\":" << unsigned(s.control ? s.control->last_carrier_cell : 0u)
        << ",\"facing\":" << unsigned(s.control ? s.control->facing : 0u)
        << ",\"motion_requested\":" << unsigned(s.control ? s.control->motion_requested : 0u)
        << ",\"display_parameter\":" << unsigned(s.control ? s.control->display_parameter : 0u)
        << ",\"clock_remaining\":" << unsigned(s.current.clock.remaining)
        << ",\"clock_extra_time\":" << unsigned(s.current.clock.extra_time)
        << ",\"clock_flags\":" << unsigned(s.current.clock.flags)
        << ",\"keeper0_stun\":" << unsigned(f.keepers[0].stun)
        << ",\"keeper0_penalty\":" << unsigned(f.keepers[0].penalty)
        << ",\"keeper0_penalty_duration\":" << unsigned(f.keepers[0].penalty_duration)
        << ",\"stamina_owner\":" << unsigned(f.ball_owner < 22u ? f.roster[f.ball_owner].stamina : 0u)
        << ",\"stamina_opposing\":" << unsigned((s.recovery && s.recovery->opposing_player < 22u)
                                                   ? f.roster[s.recovery->opposing_player].stamina : 0u)
        << ",\"xp_words\":[";
    for (std::size_t i = 0; i < 11u; ++i) {
        if (i != 0u) out << ',';
        out << (s.experience ? unsigned(s.experience->totals[i]) : 0u);
    }
    out << "],\"selected_ids\":[";
    for (std::size_t i = 0; i < 5u; ++i) {
        if (i != 0u) out << ',';
        out << unsigned(s.scheduling ? s.scheduling->selected_ids[i] : 0u);
    }
    out << "],\"area_ai_target\":";
    if (s.area_ai_target) {
        out << "{\"recipient\":" << unsigned(s.area_ai_target->recipient)
            << ",\"cell\":" << unsigned(s.area_ai_target->cell)
            << ",\"cost\":" << s.area_ai_target->cost << '}';
    } else out << "null";
    out << ",\"area_contact\":";
    if (s.area_contact) {
        out << "{\"cursor\":" << unsigned(s.area_contact->cursor)
            << ",\"action\":" << unsigned(s.area_contact->defense_action)
            << ",\"subtype\":" << unsigned(s.area_contact->defense_subtype)
            << ",\"effect\":" << unsigned(s.area_contact->effect)
            << ",\"power\":" << s.area_contact->defender_power
            << ",\"cost\":" << s.area_contact->cost
            << ",\"strength\":" << unsigned(s.area_contact->strength)
            << ",\"loss\":" << unsigned(s.area_contact->loss)
            << ",\"score\":" << unsigned(s.area_contact->score)
            << ",\"result\":" << unsigned(s.area_contact->result)
            << ",\"weakened\":" << (s.area_contact->weakened ? "true" : "false") << '}';
    } else out << "null";
    out << ",\"shot_flight\":";
    if (s.shot_flight) {
        out << "{\"distance\":" << unsigned(s.shot_flight->distance)
            << ",\"destination\":" << unsigned(s.shot_flight->destination)
            << ",\"counter\":" << unsigned(s.shot_flight->counter)
            << ",\"loose_ball\":" << (s.shot_flight->loose_ball ? "true" : "false") << '}';
    } else out << "null";
    out << ",\"ball_trajectory\":";
    if (s.ball_trajectory) {
        out << "{\"x\":" << s.ball_trajectory->x << ",\"y\":" << s.ball_trajectory->y
            << ",\"vx\":" << s.ball_trajectory->vx << ",\"vy\":" << s.ball_trajectory->vy
            << ",\"dir\":" << unsigned(s.ball_trajectory->direction)
            << ",\"flags\":" << unsigned(s.ball_trajectory->flags) << '}';
    } else out << "null";
    out << ",\"physical_ball_distance62b\":";
    if (s.physical_ball_distance62b) out << unsigned(*s.physical_ball_distance62b); else out << "null";
    out << ",\"outlet_recipient\":";
    if (res.outlet_recipient) out << unsigned(*res.outlet_recipient); else out << "null";
    out << ",\"restart\":";
    if (res.restart) write_json_string(out, restart_kind_token(*res.restart)); else out << "null";
    out << ",\"prepared_strength32\":";
    if (s.special_move_context && s.special_move_context->prepared_strength32) out << unsigned(*s.special_move_context->prepared_strength32);
    else out << "null";
    out << ",\"move_cost43f\":";
    if (s.special_move_context && s.special_move_context->move_cost43f) out << unsigned(*s.special_move_context->move_cost43f);
    else out << "null";
    out << ",\"defense_subtype43e\":";
    if (s.special_move_context && s.special_move_context->defense_subtype43e) out << unsigned(*s.special_move_context->defense_subtype43e);
    else out << "null";
    out << ",\"defense_effect445\":";
    if (s.special_move_context && s.special_move_context->defense_effect445) out << unsigned(*s.special_move_context->defense_effect445);
    else out << "null";
    out << "}\n";
}

CAPTAIN_LAB_NOINLINE int run_opponent_area_shot_lifecycle_batch(const std::string& pack_path) {
    std::unique_ptr<captain::ShotContent> content;
    try {
        content = load_shot_content_unique(pack_path);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        bool blank = true;
        for (const unsigned char ch : line) {
            if (!std::isspace(ch)) { blank = false; break; }
        }
        if (blank) continue;

        std::unique_ptr<captain::PhaseSessionState> decoded_state{};
        std::string pre_session_hex;
        try {
            const auto parsed = JsonParser(line).parse();
            const auto& obj = require_object(parsed, "request");
            const auto ver_it = obj.find("version");
            if (ver_it == obj.end() || require_string(ver_it->second, "version") != "CMJOASL1") {
                throw std::invalid_argument("Expected CMJOASL1 request version");
            }
            const auto input = decode_batch_session(obj, decoded_state, pre_session_hex);
            const auto out = execute_oasl_request(obj, *input, *content);
            emit_oasl_success(std::cout, *out);
        } catch (const std::exception& e) {
            emit_batch_error(std::cout, e.what(), decoded_state, pre_session_hex);
        }
    }
    std::cout.flush();
    return 0;
}

struct BoundaryRestartBatchOutput {
    std::unique_ptr<captain::PhaseSessionState> state{std::make_unique<captain::PhaseSessionState>()};
    std::vector<captain::ControlPresentationRequest> presentation{};
    std::optional<captain::BoundaryRestartKind> boundary{};
    captain::ClockContinuation clock{captain::ClockContinuation::ready};
    bool keeper_y_low_cleared{false};
    bool side_music_requested{false};
};

captain::BoundaryRestartCaller parse_br_caller_token(std::string_view token) {
    using C = captain::BoundaryRestartCaller;
    if (token == "throw_in") return C::throw_in;
    if (token == "corner") return C::corner;
    if (token == "goal_kick") return C::goal_kick;
    if (token == "field_foul") return C::field_foul;
    if (token == "goal_foul") return C::goal_foul;
    if (token == "keeper_outlet") return C::keeper_outlet;
    if (token == "scored_goal") return C::scored_goal;
    throw std::invalid_argument(std::string("Unknown boundary caller: ") + std::string(token));
}

std::string_view br_caller_token(captain::BoundaryRestartCaller caller) {
    using C = captain::BoundaryRestartCaller;
    switch (caller) {
    case C::throw_in: return "throw_in";
    case C::corner: return "corner";
    case C::goal_kick: return "goal_kick";
    case C::field_foul: return "field_foul";
    case C::goal_foul: return "goal_foul";
    case C::keeper_outlet: return "keeper_outlet";
    case C::scored_goal: return "scored_goal";
    }
    return "unknown";
}

CAPTAIN_LAB_NOINLINE void apply_br_ram_setup(const JsonObject& obj, captain::PhaseSessionState& s) {
    const auto br_it = obj.find("boundary_restart");
    if (br_it == obj.end() || std::holds_alternative<std::nullptr_t>(br_it->second.data)) return;
    const auto& br = require_object(br_it->second, "boundary_restart");
    reject_unknown_keys(
        br, {"caller", "cursor624", "raw626", "depth627", "recipient5fc",
             "saved_variant44e", "foul_formation", "retained_distance62b",
             "scored_goal", "target_candidates", "clear_area"},
        "boundary_restart");
    captain::BoundaryRestartContext ctx{};
    if (const auto it = br.find("caller"); it != br.end()) {
        ctx.caller = parse_br_caller_token(require_string(it->second, "boundary_restart.caller"));
    }
    auto opt_u8 = [&](std::string_view k) -> std::optional<std::uint8_t> {
        const auto it = br.find(std::string(k));
        if (it == br.end() || std::holds_alternative<std::nullptr_t>(it->second.data)) return std::nullopt;
        return require_uint8(it->second, k);
    };
    ctx.cursor624 = opt_u8("cursor624");
    ctx.raw626 = opt_u8("raw626");
    ctx.depth627 = opt_u8("depth627");
    ctx.recipient5fc = opt_u8("recipient5fc");
    ctx.saved_variant44e = opt_u8("saved_variant44e");
    ctx.foul_formation = opt_u8("foul_formation");
    ctx.retained_distance62b = opt_u8("retained_distance62b");
    if (const auto it = br.find("scored_goal");
        it != br.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        ctx.scored_goal = require_bool(it->second, "boundary_restart.scored_goal");
    }
    if (const auto it = br.find("target_candidates");
        it != br.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& tc = require_object(it->second, "target_candidates");
        reject_unknown_keys(tc, {"count", "ids", "known_mask"}, "target_candidates");
        captain::BoundaryRestartTargetCandidates cand{};
        cand.count = require_uint8(tc.at("count"), "tc.count");
        const auto& arr = require_array(tc.at("ids"), "tc.ids");
        if (arr.size() != 4u) throw std::invalid_argument("tc.ids requires 4 bytes");
        for (std::size_t i = 0; i < 4u; ++i) cand.ids[i] = require_uint8(arr[i], "tc.ids[i]");
        if (const auto mit = tc.find("known_mask"); mit != tc.end()) {
            cand.known_mask = require_uint8(mit->second, "tc.known_mask");
        }
        ctx.target_candidates = cand;
    }
    s.boundary_restart = ctx;
    if (const auto it = br.find("clear_area");
        it != br.end() && !std::holds_alternative<std::nullptr_t>(it->second.data) &&
        require_bool(it->second, "clear_area")) {
        s.keeper_area.reset();
        s.area_defense.reset();
        s.area_contact.reset();
        s.area_ai_target.reset();
    }
}

captain::BoundaryRestartObservation parse_br_observation(const JsonObject& obj) {
    captain::BoundaryRestartObservation obs{};
    const auto oit = obj.find("observation");
    if (oit == obj.end() || std::holds_alternative<std::nullptr_t>(oit->second.data)) return obs;
    const auto& oo = require_object(oit->second, "observation");
    reject_unknown_keys(
        oo, {"random_values", "presentation", "home_keeper_y", "away_keeper_y",
             "caller_mode", "flight_pos", "retained_flight_distance", "buttons",
             "retained_target_candidates"},
        "br_observation");
    if (const auto it = oo.find("random_values");
        it != oo.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& arr = require_array(it->second, "random_values");
        if (arr.size() != 2u) throw std::invalid_argument("random_values requires 2 bytes");
        obs.random_values = std::array<std::uint8_t, 2>{
            require_uint8(arr[0], "rv[0]"), require_uint8(arr[1], "rv[1]")};
    }
    if (const auto it = oo.find("presentation");
        it != oo.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& po = require_object(it->second, "presentation");
        reject_unknown_keys(po, {"facing", "motion", "display_flags", "move_flags", "effect_random_first"}, "br_pres");
        captain::BoundaryRestartPresentation p{};
        p.facing = require_uint8(po.at("facing"), "p.facing");
        p.motion = require_uint8(po.at("motion"), "p.motion");
        if (const auto x = po.find("display_flags"); x != po.end() && !std::holds_alternative<std::nullptr_t>(x->second.data))
            p.display_flags = require_uint8(x->second, "p.display_flags");
        if (const auto x = po.find("move_flags"); x != po.end() && !std::holds_alternative<std::nullptr_t>(x->second.data))
            p.move_flags = require_uint8(x->second, "p.move_flags");
        if (const auto x = po.find("effect_random_first"); x != po.end() && !std::holds_alternative<std::nullptr_t>(x->second.data))
            p.effect_random_first = require_uint8(x->second, "p.effect_random_first");
        obs.presentation = p;
    }
    auto opt_u8 = [&](std::string_view k) -> std::optional<std::uint8_t> {
        const auto it = oo.find(std::string(k));
        if (it == oo.end() || std::holds_alternative<std::nullptr_t>(it->second.data)) return std::nullopt;
        return require_uint8(it->second, k);
    };
    obs.home_keeper_y = opt_u8("home_keeper_y");
    obs.away_keeper_y = opt_u8("away_keeper_y");
    obs.caller_mode = opt_u8("caller_mode");
    obs.retained_flight_distance = opt_u8("retained_flight_distance");
    if (const auto it = oo.find("flight_pos");
        it != oo.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        obs.position = parse_flight_pos_array(oo);
    }
    if (const auto it = oo.find("buttons");
        it != oo.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& arr = require_array(it->second, "buttons");
        if (arr.size() != 2u) throw std::invalid_argument("buttons requires 2 bytes");
        obs.buttons = std::array<std::uint8_t, 2>{
            require_uint8(arr[0], "btn[0]"), require_uint8(arr[1], "btn[1]")};
    }
    if (const auto it = oo.find("retained_target_candidates");
        it != oo.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& tc = require_object(it->second, "retained_target_candidates");
        reject_unknown_keys(tc, {"count", "ids", "known_mask"}, "rtc");
        captain::BoundaryRestartTargetCandidates cand{};
        cand.count = require_uint8(tc.at("count"), "rtc.count");
        const auto& arr = require_array(tc.at("ids"), "rtc.ids");
        if (arr.size() != 4u) throw std::invalid_argument("rtc.ids requires 4 bytes");
        for (std::size_t i = 0; i < 4u; ++i) cand.ids[i] = require_uint8(arr[i], "rtc.ids[i]");
        if (const auto mit = tc.find("known_mask"); mit != tc.end()) {
            cand.known_mask = require_uint8(mit->second, "rtc.known_mask");
        }
        obs.retained_target_candidates = cand;
    }
    return obs;
}

std::unique_ptr<captain::PassDistanceContent> parse_optional_pass_distance(const JsonObject& obj) {
    const auto it = obj.find("distance_table");
    if (it == obj.end() || std::holds_alternative<std::nullptr_t>(it->second.data)) return {};
    const auto& arr = require_array(it->second, "distance_table");
    if (arr.size() != 20u) throw std::invalid_argument("distance_table requires 20 bytes");
    auto d = std::make_unique<captain::PassDistanceContent>();
    for (std::size_t i = 0; i < 20u; ++i) d->values[i] = require_uint8(arr[i], "distance_table[i]");
    return d;
}

CAPTAIN_LAB_NOINLINE std::unique_ptr<BoundaryRestartBatchOutput> execute_brs_request(
    const JsonObject& obj, const captain::PhaseSessionState& input, const captain::ShotContent& content) {
    reject_unknown_keys(
        obj, {"version", "op", "session_hex", "ram_hex", "entry_phase", "ram_options",
              "boundary_restart", "observation", "distance_table", "quarter_wave"},
        "brs_request");
    const auto& op = require_string(obj.at("op"), "op");
    const auto obs = parse_br_observation(obj);
    auto out = std::make_unique<BoundaryRestartBatchOutput>();
    if (op == "begin") {
        auto adv = captain::begin_boundary_restart(input, obs, content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->boundary = adv.boundary;
        out->clock = adv.clock;
        out->keeper_y_low_cleared = adv.keeper_y_low_cleared;
        out->side_music_requested = adv.side_music_requested;
    } else if (op == "advance") {
        auto dist = parse_optional_pass_distance(obj);
        auto adv = captain::advance_boundary_restart(input, obs, content, dist.get());
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->boundary = adv.boundary;
        out->clock = adv.clock;
        out->keeper_y_low_cleared = adv.keeper_y_low_cleared;
        out->side_music_requested = adv.side_music_requested;
    } else if (op == "begin_flight") {
        if (!content.movement) throw std::invalid_argument("Shot pack missing movement content");
        auto vel = parse_optional_velocity_qwave(obj);
        if (!vel) throw std::invalid_argument("begin_flight requires quarter_wave");
        *out->state = captain::begin_boundary_restart_flight(input, obs, content.movement->geometry, *vel);
    } else if (op == "advance_flight") {
        *out->state = captain::advance_boundary_restart_flight(input).state;
    } else if (op == "resolve_flight_cell") {
        *out->state = captain::resolve_boundary_restart_flight_cell(input);
    } else {
        throw std::invalid_argument(std::string("Unsupported CMJBRS1 op: ") + op);
    }
    return out;
}

CAPTAIN_LAB_NOINLINE void emit_brs_success(std::ostream& out, const BoundaryRestartBatchOutput& res) {
    const auto& s = *res.state;
    const auto& f = s.current.field;
    emit_common_batch_header(out, s, res.presentation);
    out << ",\"boundary\":";
    if (res.boundary) write_json_string(out, restart_kind_token(*res.boundary)); else out << "null";
    out << ",\"clock\":";
    write_json_string(out, clock_continuation_token(res.clock));
    out << ",\"keeper_y_low_cleared\":" << (res.keeper_y_low_cleared ? "true" : "false")
        << ",\"side_music_requested\":" << (res.side_music_requested ? "true" : "false")
        << ",\"clock_remaining\":" << unsigned(s.current.clock.remaining)
        << ",\"clock_extra_time\":" << unsigned(s.current.clock.extra_time)
        << ",\"clock_flags\":" << unsigned(s.current.clock.flags)
        << ",\"keeper0_penalty\":" << unsigned(f.keepers[0].penalty)
        << ",\"keeper1_penalty\":" << unsigned(f.keepers[1].penalty)
        << ",\"keeper0_stun\":" << unsigned(f.keepers[0].stun)
        << ",\"keeper1_stun\":" << unsigned(f.keepers[1].stun)
        << ",\"power\":" << unsigned(s.action ? s.action->power : 0u)
        << ",\"keeper_menu_action\":";
    if (s.keeper_menu_action) out << unsigned(*s.keeper_menu_action); else out << "null";
    out << ",\"boundary_restart\":";
    if (s.boundary_restart) {
        const auto& b = *s.boundary_restart;
        out << "{\"caller\":";
        write_json_string(out, br_caller_token(b.caller));
        out << ",\"cursor624\":"; if (b.cursor624) out << unsigned(*b.cursor624); else out << "null";
        out << ",\"raw626\":"; if (b.raw626) out << unsigned(*b.raw626); else out << "null";
        out << ",\"depth627\":"; if (b.depth627) out << unsigned(*b.depth627); else out << "null";
        out << ",\"recipient5fc\":"; if (b.recipient5fc) out << unsigned(*b.recipient5fc); else out << "null";
        out << ",\"foul_formation\":"; if (b.foul_formation) out << unsigned(*b.foul_formation); else out << "null";
        out << ",\"retained_distance62b\":"; if (b.retained_distance62b) out << unsigned(*b.retained_distance62b); else out << "null";
        out << ",\"scored_goal\":" << (b.scored_goal ? "true" : "false") << '}';
    } else out << "null";
    out << ",\"area_ai_target\":";
    if (s.area_ai_target) {
        out << "{\"recipient\":" << unsigned(s.area_ai_target->recipient)
            << ",\"cell\":" << unsigned(s.area_ai_target->cell) << '}';
    } else out << "null";
    out << ",\"area_contact\":";
    if (s.area_contact) {
        out << "{\"score\":" << unsigned(s.area_contact->score)
            << ",\"result\":" << unsigned(s.area_contact->result)
            << ",\"defender_power\":" << s.area_contact->defender_power
            << ",\"strength\":" << unsigned(s.area_contact->strength) << '}';
    } else out << "null";
    out << ",\"shot_flight\":";
    if (s.shot_flight) {
        out << "{\"distance\":" << unsigned(s.shot_flight->distance)
            << ",\"destination\":" << unsigned(s.shot_flight->destination)
            << ",\"counter\":" << unsigned(s.shot_flight->counter)
            << ",\"loose_ball\":" << (s.shot_flight->loose_ball ? "true" : "false") << '}';
    } else out << "null";
    out << ",\"ball_trajectory\":";
    if (s.ball_trajectory) {
        out << "{\"x\":" << s.ball_trajectory->x << ",\"y\":" << s.ball_trajectory->y
            << ",\"vx\":" << s.ball_trajectory->vx << ",\"vy\":" << s.ball_trajectory->vy
            << ",\"dir\":" << unsigned(s.ball_trajectory->direction)
            << ",\"flags\":" << unsigned(s.ball_trajectory->flags) << '}';
    } else out << "null";
    out << ",\"selected_ids\":[";
    for (std::size_t i = 0; i < 5u; ++i) {
        if (i != 0u) out << ',';
        out << unsigned(s.scheduling ? s.scheduling->selected_ids[i] : 0u);
    }
    out << "]}\n";
}

CAPTAIN_LAB_NOINLINE int run_boundary_restart_session_batch(const std::string& pack_path) {
    std::unique_ptr<captain::ShotContent> content;
    try {
        content = load_shot_content_unique(pack_path);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        bool blank = true;
        for (const unsigned char ch : line) {
            if (!std::isspace(ch)) { blank = false; break; }
        }
        if (blank) continue;

        std::unique_ptr<captain::PhaseSessionState> decoded_state{};
        std::string pre_session_hex;
        try {
            const auto parsed = JsonParser(line).parse();
            const auto& obj = require_object(parsed, "request");
            const auto ver_it = obj.find("version");
            if (ver_it == obj.end() || require_string(ver_it->second, "version") != "CMJBRS1") {
                throw std::invalid_argument("Expected CMJBRS1 request version");
            }
            auto input = decode_batch_session(obj, decoded_state, pre_session_hex, false);
            if (obj.find("ram_hex") != obj.end()) {
                apply_br_ram_setup(obj, *input);
                pre_session_hex = serialize_session_hex(*input);
                decoded_state = std::make_unique<captain::PhaseSessionState>(*input);
            }
            const auto out = execute_brs_request(obj, *input, *content);
            emit_brs_success(std::cout, *out);
        } catch (const std::exception& e) {
            emit_batch_error(std::cout, e.what(), decoded_state, pre_session_hex);
        }
    }
    std::cout.flush();
    return 0;
}

struct PeriodPkLaunchOutput {
    std::unique_ptr<captain::PhaseSessionState> state{std::make_unique<captain::PhaseSessionState>()};
    std::unique_ptr<captain::MatchRuntimeState> runtime{};
    std::string runtime_hex{};
    std::vector<captain::ControlPresentationRequest> presentation{};
    std::optional<captain::ClassicPeriodResolution> resolution{};
    std::optional<captain::UnsupportedCapability> unsupported{};
    std::string diagnostic{};
};

CAPTAIN_LAB_NOINLINE void apply_lifecycle_json(const JsonObject& obj, captain::PhaseSessionState& s) {
    const auto lit = obj.find("lifecycle");
    if (lit == obj.end() || std::holds_alternative<std::nullptr_t>(lit->second.data)) return;
    const auto& lo = require_object(lit->second, "lifecycle");
    reject_unknown_keys(
        lo, {"stage", "period27", "opening44f", "opponent2b", "dispatch", "clear_area"},
        "lifecycle");
    captain::ClassicMatchLifecycleContext lc{};
    if (const auto it = lo.find("stage"); it != lo.end()) {
        const auto& st = require_string(it->second, "lifecycle.stage");
        using S = captain::ClassicMatchLifecycleStage;
        if (st == "opening_kickoff") lc.stage = S::opening_kickoff;
        else if (st == "timed_match") lc.stage = S::timed_match;
        else if (st == "interval") lc.stage = S::interval;
        else if (st == "penalties") lc.stage = S::penalties;
        else if (st == "result_pending") lc.stage = S::result_pending;
        else if (st == "ending") lc.stage = S::ending;
        else throw std::invalid_argument("Unsupported lifecycle.stage");
    }
    auto opt_u8 = [&](std::string_view k) -> std::optional<std::uint8_t> {
        const auto it = lo.find(std::string(k));
        if (it == lo.end() || std::holds_alternative<std::nullptr_t>(it->second.data)) return std::nullopt;
        return require_uint8(it->second, k);
    };
    lc.period27 = opt_u8("period27");
    lc.opening44f = opt_u8("opening44f");
    lc.opponent2b = opt_u8("opponent2b");
    if (const auto it = lo.find("dispatch");
        it != lo.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& d = require_object(it->second, "lifecycle.dispatch");
        reject_unknown_keys(d, {"stage26", "finished_period27", "opponent2b", "opening44f", "goals"}, "dispatch");
        const auto& g = require_array(d.at("goals"), "dispatch.goals");
        if (g.size() != 2u) throw std::invalid_argument("dispatch.goals requires 2 bytes");
        lc.dispatch = captain::ClassicPeriodDispatchContext{
            require_uint8(d.at("finished_period27"), "d.finished_period27"),
            require_uint8(d.at("stage26"), "d.stage26"),
            require_uint8(d.at("opponent2b"), "d.opponent2b"),
            require_uint8(d.at("opening44f"), "d.opening44f"),
            std::array<std::uint8_t, 2>{require_uint8(g[0], "d.goals[0]"), require_uint8(g[1], "d.goals[1]")}};
    }
    s.lifecycle = lc;
    if (const auto it = lo.find("clear_area");
        it != lo.end() && !std::holds_alternative<std::nullptr_t>(it->second.data) &&
        require_bool(it->second, "clear_area")) {
        s.keeper_area.reset();
        s.area_defense.reset();
        s.area_contact.reset();
        s.area_ai_target.reset();
        s.pending.reset();
        s.shot_flight.reset();
        s.ball_trajectory.reset();
        s.clearance_flight.reset();
    }
}

captain::ClassicPeriodSessionInput parse_period_transition_json(const JsonObject& obj) {
    captain::ClassicPeriodSessionInput out{};
    const auto it = obj.find("transition");
    if (it == obj.end() || std::holds_alternative<std::nullptr_t>(it->second.data)) return out;
    const auto& to = require_object(it->second, "transition");
    reject_unknown_keys(
        to, {"finished_period", "stage", "opponent_team", "opening_kickoff_side",
             "captured_score", "kickoff_display_travel", "captured_special_flags",
             "kickoff_field_task_held1c"},
        "transition");
    if (const auto p = to.find("finished_period"); p != to.end()) {
        out.finished_period = static_cast<captain::ClassicMatchPeriod>(require_uint8(p->second, "finished_period"));
    }
    if (const auto s = to.find("stage"); s != to.end()) {
        out.original.stage = require_uint8(s->second, "stage");
    }
    if (const auto t = to.find("opponent_team"); t != to.end()) {
        out.original.opponent_team = require_uint8(t->second, "opponent_team");
    }
    if (const auto o = to.find("opening_kickoff_side"); o != to.end()) {
        out.original.opening_kickoff_side = require_uint8(o->second, "opening_kickoff_side");
    }
    if (const auto c = to.find("captured_score"); c != to.end() && !std::holds_alternative<std::nullptr_t>(c->second.data)) {
        const auto& arr = require_array(c->second, "captured_score");
        if (arr.size() != 3u) throw std::invalid_argument("captured_score requires 3 bytes");
        out.captured_score = captain::MatchScoreContext{
            require_uint8(arr[0], "cs[0]"), require_uint8(arr[1], "cs[1]"), require_uint8(arr[2], "cs[2]")};
    }
    if (const auto k = to.find("kickoff_display_travel"); k != to.end() && !std::holds_alternative<std::nullptr_t>(k->second.data)) {
        out.kickoff_display_travel = require_uint16(k->second, "kickoff_display_travel");
    }
    if (const auto f = to.find("captured_special_flags"); f != to.end() && !std::holds_alternative<std::nullptr_t>(f->second.data)) {
        out.captured_special_flags = require_uint8(f->second, "captured_special_flags");
    }
    if (const auto h = to.find("kickoff_field_task_held1c"); h != to.end() && !std::holds_alternative<std::nullptr_t>(h->second.data)) {
        out.kickoff_field_task_held1c = require_uint8(h->second, "kickoff_field_task_held1c");
    }
    return out;
}

CAPTAIN_LAB_NOINLINE std::unique_ptr<PeriodPkLaunchOutput> execute_ppl_request(
    const JsonObject& obj, const captain::PhaseSessionState& input, const captain::ShotContent& content) {
    reject_unknown_keys(
        obj, {"version", "op", "session_hex", "ram_hex", "entry_phase", "ram_options",
              "lifecycle", "event", "transition", "presentation",
              "runtime_hex", "last_sequence", "input_kind", "input_sequence",
              "demo_mode", "demo_rng", "random_values_known",
              "kickoff_random_e2", "period_observation"},
        "ppl_request");
    const auto& op = require_string(obj.at("op"), "op");
    auto out = std::make_unique<PeriodPkLaunchOutput>();

    if (op == "period_transition") {
        const auto& ev_str = require_string(obj.at("event"), "event");
        captain::ClassicPeriodEvent ev = captain::ClassicPeriodEvent::tick;
        if (ev_str == "presentation_complete") ev = captain::ClassicPeriodEvent::presentation_complete;
        else if (ev_str != "tick") throw std::invalid_argument("Unsupported period event");
        const auto tr = parse_period_transition_json(obj);
        auto res = captain::transition_classic_period_session(
            input, ev, tr, content.field_players, content.goalkeepers,
            content.world_step ? &*content.world_step : nullptr);
        *out->state = std::move(res.state);
        out->presentation = std::move(res.presentation);
        out->resolution = std::move(res.resolution);
        return out;
    }
    if (op == "pk_launch") {
        const auto pres = parse_optional_presentation(obj).value_or(captain::FieldEncounterPresentation{});
        *out->state = captain::prepare_saved_classic_penalty_launch(input, pres);
        return out;
    }
    if (op == "runtime_period" || op == "runtime_kickoff") {
        auto rt = std::make_unique<captain::MatchRuntimeState>();
        const auto id = captain::match_content_identity("ppl-batch", {}, {});
        if (const auto rit = obj.find("runtime_hex");
            rit != obj.end() && !std::holds_alternative<std::nullptr_t>(rit->second.data)) {
            const auto bytes = decode_hex(require_string(rit->second, "runtime_hex"), "runtime_hex");
            std::string raw(reinterpret_cast<const char*>(bytes.data()), bytes.size());
            std::istringstream in(std::move(raw), std::ios::in | std::ios::binary);
            *rt = captain::load_match_save(in, id);
        } else {
            rt->session = input;
            if (const auto it = obj.find("last_sequence"); it != obj.end()) {
                rt->last_sequence = require_uint16(it->second, "last_sequence");
            }
            if (const auto it = obj.find("demo_mode");
                it != obj.end() && require_bool(it->second, "demo_mode")) {
                rt->mode = captain::MatchTimingMode::provisional_demo;
                rt->demo_rng = 1u;
            }
            if (const auto it = obj.find("demo_rng"); it != obj.end()) {
                rt->demo_rng = require_uint16(it->second, "demo_rng");
            }
            if (const auto it = obj.find("random_values_known"); it != obj.end()) {
                rt->random_values_known = require_bool(it->second, "random_values_known");
            }
        }
        auto mc = std::make_unique<captain::MatchContent>();
        mc->data = content;
        if (obj.find("transition") != obj.end()) {
            mc->period_transition = parse_period_transition_json(obj);
        }
        if (const auto it = obj.find("period_observation");
            it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            const auto& po = require_object(it->second, "period_observation");
            reject_unknown_keys(po, {"kickoff_display_travel", "special_flags", "kickoff_field_task_held1c"}, "po");
            captain::ClassicLifecyclePeriodObservation obs{};
            if (const auto k = po.find("kickoff_display_travel"); k != po.end() && !std::holds_alternative<std::nullptr_t>(k->second.data))
                obs.kickoff_display_travel = require_uint16(k->second, "po.kdt");
            if (const auto s = po.find("special_flags"); s != po.end() && !std::holds_alternative<std::nullptr_t>(s->second.data))
                obs.special_flags = require_uint8(s->second, "po.sf");
            if (const auto h = po.find("kickoff_field_task_held1c"); h != po.end() && !std::holds_alternative<std::nullptr_t>(h->second.data))
                obs.kickoff_field_task_held1c = require_uint8(h->second, "po.held1c");
            mc->period_observation = obs;
        }
        if (op == "runtime_kickoff") {
            captain::ClassicKickoffObservation ko{};
            if (const auto it = obj.find("kickoff_random_e2");
                it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
                ko.random_e2 = require_uint8(it->second, "kickoff_random_e2");
            }
            ko.presentation = parse_optional_presentation(obj);
            if (ko.random_e2 || ko.presentation) mc->kickoff_observation = ko;
        }
        const auto& kind_str = require_string(obj.at("input_kind"), "input_kind");
        captain::MatchInputKind mk = captain::MatchInputKind::tick;
        if (kind_str == "presentation_complete") mk = captain::MatchInputKind::presentation_complete;
        else if (kind_str == "action") mk = captain::MatchInputKind::action;
        else if (kind_str != "tick") throw std::invalid_argument("Unsupported MatchInputKind");
        const auto seq = require_uint16(obj.at("input_sequence"), "input_sequence");
        captain::MatchInput mi{mk, seq, 0, 0, captain::MatchAction::none, std::nullopt};
        auto step_res = std::make_unique<captain::MatchStepResult>(
            op == "runtime_period"
                ? captain::step_classic_period_runtime(*rt, mi, *mc)
                : captain::step_classic_kickoff_runtime(*rt, mi, *mc));
        *out->state = step_res->state.session;
        for (const auto& ev : step_res->events) out->presentation.push_back(ev.presentation);
        out->resolution = step_res->period_resolution;
        out->unsupported = step_res->unsupported;
        out->diagnostic = step_res->diagnostic;
        std::ostringstream saved(std::ios::out | std::ios::binary);
        captain::write_match_save(saved, step_res->state, id);
        const auto& s_str = saved.str();
        out->runtime_hex.reserve(s_str.size() * 2u);
        constexpr char hex[] = "0123456789abcdef";
        for (const unsigned char b : s_str) {
            out->runtime_hex.push_back(hex[b >> 4u]);
            out->runtime_hex.push_back(hex[b & 15u]);
        }
        out->runtime = std::make_unique<captain::MatchRuntimeState>(std::move(step_res->state));
        return out;
    }
    throw std::invalid_argument(std::string("Unsupported CMJPPL1 op: ") + op);
}

CAPTAIN_LAB_NOINLINE void emit_ppl_success(std::ostream& out, const PeriodPkLaunchOutput& res) {
    const auto& s = *res.state;
    const auto& f = s.current.field;
    emit_common_batch_header(out, s, res.presentation);
    out << ",\"clock_remaining\":" << unsigned(s.current.clock.remaining)
        << ",\"clock_extra_time\":" << unsigned(s.current.clock.extra_time)
        << ",\"clock_flags\":" << unsigned(s.current.clock.flags)
        << ",\"clock_script_flags\":" << unsigned(s.current.clock.script_flags)
        << ",\"clock_ball_mode\":" << unsigned(s.current.clock.ball_mode)
        << ",\"opponent_stage\":" << unsigned(s.experience ? s.experience->opponent_stage : 0u)
        << ",\"xp_words\":[";
    for (std::size_t i = 0; i < 11u; ++i) {
        if (i != 0u) out << ',';
        out << (s.experience ? unsigned(s.experience->totals[i]) : 0u);
    }
    out << "],\"stamina_slots\":[";
    for (std::size_t i = 0; i < 22u; ++i) {
        if (i != 0u) out << ',';
        out << unsigned(f.roster[i].stamina);
    }
    out << "],\"special_flags\":" << unsigned(s.scheduling ? s.scheduling->special_flags : 0u)
        << ",\"selected_ids\":[";
    for (std::size_t i = 0; i < 5u; ++i) {
        if (i != 0u) out << ',';
        out << unsigned(s.scheduling ? s.scheduling->selected_ids[i] : 0u);
    }
    out << "],\"kickoff\":" << unsigned(s.score ? s.score->kickoff : 0u)
        << ",\"physical_ball_distance62b\":";
    if (s.physical_ball_distance62b) out << unsigned(*s.physical_ball_distance62b); else out << "null";
    out << ",\"prepared_strength32\":";
    if (s.special_move_context && s.special_move_context->prepared_strength32) out << unsigned(*s.special_move_context->prepared_strength32);
    else out << "null";
    out << ",\"cursor622\":";
    if (s.special_move_context && s.special_move_context->cursor622) out << unsigned(*s.special_move_context->cursor622);
    else out << "null";
    out << ",\"travel_accumulator\":" << unsigned(s.control ? s.control->travel_accumulator : 0u)
        << ",\"display_parameter\":" << unsigned(s.control ? s.control->display_parameter : 0u)
        << ",\"facing\":" << unsigned(s.control ? s.control->facing : 0u)
        << ",\"motion_requested\":" << unsigned(s.control ? s.control->motion_requested : 0u)
        << ",\"lifecycle_stage\":" << (s.lifecycle ? static_cast<int>(s.lifecycle->stage) : -1)
        << ",\"period27\":";
    if (s.lifecycle && s.lifecycle->period27) out << unsigned(*s.lifecycle->period27); else out << "null";
    out << ",\"original_penalty\":";
    if (s.original_penalty) {
        out << "{\"stage\":" << static_cast<unsigned>(s.original_penalty->stage)
            << ",\"goals610\":[" << unsigned(s.original_penalty->goals610[0]) << ',' << unsigned(s.original_penalty->goals610[1]) << ']'
            << ",\"reg_goals\":[" << unsigned(s.original_penalty->regulation_goals[0]) << ',' << unsigned(s.original_penalty->regulation_goals[1]) << ']'
            << ",\"cursor624\":";
        if (s.original_penalty->cursor624) out << unsigned(*s.original_penalty->cursor624); else out << "null";
        out << ",\"first_side619\":";
        if (s.original_penalty->first_side619) out << unsigned(*s.original_penalty->first_side619); else out << "null";
        out << ",\"retained62b\":";
        if (s.original_penalty->retained_distance62b) out << unsigned(*s.original_penalty->retained_distance62b); else out << "null";
        out << ",\"order_known_mask\":" << unsigned(s.original_penalty->order_known_mask) << '}';
    } else out << "null";
    out << ",\"resolution\":";
    if (res.resolution) {
        out << "{\"action\":" << static_cast<unsigned>(res.resolution->action)
            << ",\"next_kickoff_side\":" << unsigned(res.resolution->next_kickoff_side)
            << ",\"next_clock\":" << res.resolution->next_clock_remaining
            << ",\"recovery_idx\":" << unsigned(res.resolution->stamina_recovery_index)
            << ",\"result_route\":";
        if (res.resolution->result_route) out << static_cast<unsigned>(*res.resolution->result_route);
        else out << "null";
        out << '}';
    } else out << "null";
    out << ",\"unsupported\":";
    if (res.unsupported) write_json_string(out, captain::capability_name(*res.unsupported)); else out << "null";
    out << ",\"diagnostic\":";
    write_json_string(out, res.diagnostic);
    out << ",\"runtime_hex\":";
    write_json_string(out, res.runtime_hex);
    out << ",\"last_sequence\":" << (res.runtime ? res.runtime->last_sequence : 0u)
        << ",\"home_keeper_y_tracked\":" << (res.runtime && res.runtime->home_keeper_y_tracked ? "true" : "false")
        << ",\"home_keeper_y\":";
    if (res.runtime && res.runtime->home_keeper_y) out << unsigned(*res.runtime->home_keeper_y); else out << "null";
    out << "}\n";
}

CAPTAIN_LAB_NOINLINE int run_period_pk_launch_batch(const std::string& pack_path) {
    std::unique_ptr<captain::ShotContent> content;
    try {
        content = load_shot_content_unique(pack_path);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        bool blank = true;
        for (const unsigned char ch : line) {
            if (!std::isspace(ch)) { blank = false; break; }
        }
        if (blank) continue;

        std::unique_ptr<captain::PhaseSessionState> decoded_state{};
        std::string pre_session_hex;
        try {
            const auto parsed = JsonParser(line).parse();
            const auto& obj = require_object(parsed, "request");
            const auto ver_it = obj.find("version");
            if (ver_it == obj.end() || require_string(ver_it->second, "version") != "CMJPPL1") {
                throw std::invalid_argument("Expected CMJPPL1 request version");
            }
            std::unique_ptr<captain::PhaseSessionState> input{};
            if (obj.find("runtime_hex") != obj.end()) {
                input = std::make_unique<captain::PhaseSessionState>();
            } else {
                input = decode_batch_session(obj, decoded_state, pre_session_hex, false);
                if (obj.find("ram_hex") != obj.end()) {
                    apply_lifecycle_json(obj, *input);
                    pre_session_hex = serialize_session_hex(*input);
                    decoded_state = std::make_unique<captain::PhaseSessionState>(*input);
                }
            }
            const auto out = execute_ppl_request(obj, *input, *content);
            emit_ppl_success(std::cout, *out);
        } catch (const std::exception& e) {
            emit_batch_error(std::cout, e.what(), decoded_state, pre_session_hex);
        }
    }
    std::cout.flush();
    return 0;
}

struct PenaltyCompletionOutput {
    std::unique_ptr<captain::PhaseSessionState> state{std::make_unique<captain::PhaseSessionState>()};
    std::vector<captain::ControlPresentationRequest> presentation{};
    bool needs_ack{false};
    bool needs_buttons{false};
    bool pk_complete{false};
    bool keeper_alias_written{false};
    std::optional<captain::ClassicOriginalMatchRewards> rewards{};
    std::optional<captain::UnsupportedCapability> unsupported{};
    std::string diagnostic{};
    std::string runtime_hex{};
    std::unique_ptr<captain::MatchRuntimeState> runtime{};
};

CAPTAIN_LAB_NOINLINE void apply_campaign_json(const JsonObject& obj, captain::PhaseSessionState& s) {
    const auto cit = obj.find("campaign");
    if (cit == obj.end() || std::holds_alternative<std::nullptr_t>(cit->second.data)) return;
    const auto& co = require_object(cit->second, "campaign");
    reject_unknown_keys(co, {"reserves", "misugi44d", "last_result"}, "campaign");
    if (!s.campaign) s.campaign = captain::ClassicCampaignSessionContext{};
    if (const auto it = co.find("reserves");
        it != co.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& arr = require_array(it->second, "campaign.reserves");
        if (arr.size() != 10u) throw std::invalid_argument("campaign.reserves requires 10 entries");
        std::array<captain::FieldPlayerState, 10> res{};
        for (std::size_t i = 0; i < 10u; ++i) {
            const auto& row = require_array(arr[i], "campaign.reserves[i]");
            if (row.size() != 3u) throw std::invalid_argument("campaign.reserves[i] requires [type,level,stamina]");
            res[i] = captain::FieldPlayerState{
                require_uint8(row[0], "res.type"),
                require_uint8(row[1], "res.level"),
                require_uint16(row[2], "res.stamina")};
        }
        s.campaign->reserves = res;
    }
    if (const auto it = co.find("misugi44d");
        it != co.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        s.campaign->misugi44d = require_uint8(it->second, "campaign.misugi44d");
    }
    if (const auto it = co.find("last_result");
        it != co.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& lo = require_object(it->second, "campaign.last_result");
        reject_unknown_keys(
            lo, {"stage", "finished_stage26", "finished_period27", "goals", "route",
                 "awarded_base", "resumed_stage26"},
            "last_result");
        captain::ClassicCompletedMatchRecord rec{};
        const auto& st = require_string(lo.at("stage"), "last_result.stage");
        if (st == "summary") rec.stage = captain::ClassicCompletedMatchStage::summary;
        else if (st == "continued") rec.stage = captain::ClassicCompletedMatchStage::continued;
        else if (st == "ending") rec.stage = captain::ClassicCompletedMatchStage::ending;
        else throw std::invalid_argument("Unsupported last_result.stage");
        rec.finished_stage26 = require_uint8(lo.at("finished_stage26"), "last_result.finished_stage26");
        rec.finished_period27 = require_uint8(lo.at("finished_period27"), "last_result.finished_period27");
        const auto& g = require_array(lo.at("goals"), "last_result.goals");
        if (g.size() != 2u) throw std::invalid_argument("last_result.goals requires 2 bytes");
        rec.goals = {require_uint8(g[0], "g[0]"), require_uint8(g[1], "g[1]")};
        const auto& rt_str = require_string(lo.at("route"), "last_result.route");
        using R = captain::ClassicResultRoute;
        if (rt_str == "home_win_scene") rec.route = R::home_win_scene;
        else if (rt_str == "loss_scene") rec.route = R::loss_scene;
        else if (rt_str == "replay_after_draw") rec.route = R::replay_after_draw;
        else if (rt_str == "advance_after_draw") rec.route = R::advance_after_draw;
        else throw std::invalid_argument("Unsupported last_result.route");
        if (const auto ai = lo.find("awarded_base"); ai != lo.end() && !std::holds_alternative<std::nullptr_t>(ai->second.data)) {
            rec.awarded_base = require_uint16(ai->second, "last_result.awarded_base");
        }
        if (const auto ri = lo.find("resumed_stage26"); ri != lo.end() && !std::holds_alternative<std::nullptr_t>(ri->second.data)) {
            rec.resumed_stage26 = require_uint8(ri->second, "last_result.resumed_stage26");
        }
        s.campaign->last_result = std::move(rec);
    }
}

captain::ClassicOriginalPenaltyEntry parse_pk_entry_json(const JsonObject& obj) {
    const auto& eo = require_object(obj.at("entry"), "entry");
    reject_unknown_keys(
        eo, {"actual_goals610", "count430", "cursor624", "first_side619",
             "retained_distance62b", "order431", "order_known_mask"},
        "pk_entry");
    captain::ClassicOriginalPenaltyEntry entry{};
    if (const auto it = eo.find("actual_goals610");
        it != eo.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& arr = require_array(it->second, "actual_goals610");
        if (arr.size() != 2u) throw std::invalid_argument("actual_goals610 requires 2 bytes");
        entry.actual_goals610 = std::array<std::uint8_t, 2>{
            require_uint8(arr[0], "g[0]"), require_uint8(arr[1], "g[1]")};
    }
    auto opt_u8 = [&](std::string_view k) -> std::optional<std::uint8_t> {
        const auto it = eo.find(std::string(k));
        if (it == eo.end() || std::holds_alternative<std::nullptr_t>(it->second.data)) return std::nullopt;
        return require_uint8(it->second, k);
    };
    entry.count430 = opt_u8("count430");
    entry.cursor624 = opt_u8("cursor624");
    entry.first_side619 = opt_u8("first_side619");
    entry.retained_distance62b = opt_u8("retained_distance62b");
    if (const auto it = eo.find("order431"); it != eo.end()) {
        const auto& arr = require_array(it->second, "order431");
        if (arr.size() != 10u) throw std::invalid_argument("order431 requires 10 bytes");
        for (std::size_t i = 0; i < 10u; ++i) entry.order431[i] = require_uint8(arr[i], "order431[i]");
    }
    if (const auto it = eo.find("order_known_mask"); it != eo.end()) {
        entry.order_known_mask = require_uint16(it->second, "order_known_mask");
    }
    return entry;
}

captain::ClassicOriginalPenaltyInput parse_pk_input_json(const JsonObject& obj) {
    captain::ClassicOriginalPenaltyInput in{};
    const auto& ev_str = require_string(obj.at("event"), "event");
    if (ev_str == "tick") in.event = captain::ClassicOriginalPenaltyEvent::tick;
    else if (ev_str == "buttons") in.event = captain::ClassicOriginalPenaltyEvent::buttons;
    else if (ev_str == "presentation_complete") in.event = captain::ClassicOriginalPenaltyEvent::presentation_complete;
    else throw std::invalid_argument("Unsupported PK event");
    if (const auto it = obj.find("held"); it != obj.end()) in.held = require_uint8(it->second, "held");
    if (const auto it = obj.find("pressed"); it != obj.end()) in.pressed = require_uint8(it->second, "pressed");
    if (const auto oit = obj.find("observed");
        oit != obj.end() && !std::holds_alternative<std::nullptr_t>(oit->second.data)) {
        const auto& oo = require_object(oit->second, "observed");
        reject_unknown_keys(
            oo, {"opening_e2", "selector_random", "attack_random", "comparison_random", "presentation"},
            "pk_observed");
        if (const auto it = oo.find("opening_e2");
            it != oo.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            in.observed.opening_e2 = require_uint8(it->second, "opening_e2");
        }
        auto opt_pair = [&](std::string_view k) -> std::optional<std::array<std::uint8_t, 2>> {
            const auto it = oo.find(std::string(k));
            if (it == oo.end() || std::holds_alternative<std::nullptr_t>(it->second.data)) return std::nullopt;
            const auto& arr = require_array(it->second, k);
            if (arr.size() != 2u) throw std::invalid_argument(std::string(k) + " requires 2 bytes");
            return std::array<std::uint8_t, 2>{require_uint8(arr[0], "p[0]"), require_uint8(arr[1], "p[1]")};
        };
        in.observed.selector_random = opt_pair("selector_random");
        in.observed.attack_random = opt_pair("attack_random");
        in.observed.comparison_random = opt_pair("comparison_random");
        in.observed.presentation = parse_optional_presentation(oo);
    }
    return in;
}

CAPTAIN_LAB_NOINLINE std::unique_ptr<PenaltyCompletionOutput> execute_pkc_request(
    const JsonObject& obj, const captain::PhaseSessionState& input, const captain::ShotContent& content) {
    reject_unknown_keys(
        obj, {"version", "op", "session_hex", "ram_hex", "entry_phase", "ram_options",
              "lifecycle", "campaign", "entry", "event", "held", "pressed", "observed",
              "runtime_hex", "last_sequence", "input_kind", "input_sequence",
              "action", "target", "demo_mode", "random_values_known", "e4",
              "period_observation", "score"},
        "pkc_request");
    const auto& op = require_string(obj.at("op"), "op");
    auto out = std::make_unique<PenaltyCompletionOutput>();
    if (op == "pk_begin") {
        *out->state = captain::begin_classic_original_penalty_session(input, parse_pk_entry_json(obj));
    } else if (op == "pk_advance") {
        const captain::ClassicOriginalPenaltyContent pc{
            &content.field_players,
            &content.goalkeepers,
            &content.attack.strength_curve,
            content.goal_foul ? &*content.goal_foul : nullptr,
            content.action_menu ? &*content.action_menu : nullptr,
            content.goal_foul_menu ? &*content.goal_foul_menu : nullptr};
        auto adv = captain::advance_classic_original_penalty_session(input, parse_pk_input_json(obj), pc);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->keeper_alias_written = adv.keeper_position_alias_written;
        out->pk_complete = adv.complete;
    } else if (op == "match_summary") {
        *out->state = captain::prepare_classic_original_match_summary(input);
    } else if (op == "match_rewards") {
        if (!content.classic_result_routes || !content.experience) {
            throw std::invalid_argument("Pack missing classic_result_routes or experience");
        }
        const captain::ClassicOriginalCampaignRemapContent unused{};
        out->rewards = captain::resolve_classic_original_match_rewards(
            input, *content.classic_result_routes, *content.experience,
            content.classic_progression ? content.classic_progression->xp_remaps : unused);
        *out->state = input;
    } else if (op == "runtime_completion") {
        auto rt = std::make_unique<captain::MatchRuntimeState>();
        const auto id = captain::match_content_identity("pkc-batch", {}, {});
        if (const auto rit = obj.find("runtime_hex");
            rit != obj.end() && !std::holds_alternative<std::nullptr_t>(rit->second.data)) {
            const auto bytes = decode_hex(require_string(rit->second, "runtime_hex"), "runtime_hex");
            std::string raw(reinterpret_cast<const char*>(bytes.data()), bytes.size());
            std::istringstream in(std::move(raw), std::ios::in | std::ios::binary);
            *rt = captain::load_match_save(in, id);
        } else {
            rt->session = input;
            rt->retained_defense_action = input.keeper_menu_action;
            if (const auto it = obj.find("last_sequence"); it != obj.end()) {
                rt->last_sequence = require_uint16(it->second, "last_sequence");
            }
            if (const auto it = obj.find("demo_mode"); it != obj.end() && require_bool(it->second, "demo_mode")) {
                rt->mode = captain::MatchTimingMode::provisional_demo;
                rt->demo_rng = 1u;
            }
            if (const auto it = obj.find("random_values_known"); it != obj.end()) {
                rt->random_values_known = require_bool(it->second, "random_values_known");
            }
            if (const auto it = obj.find("e4"); it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
                rt->random_memory.known[0xe4] = true;
                rt->random_memory.bytes[0xe4] = require_uint8(it->second, "e4");
            }
        }
        auto mc = std::make_unique<captain::MatchContent>();
        mc->data = content;
        if (const auto it = obj.find("period_observation");
            it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            const auto& po = require_object(it->second, "period_observation");
            reject_unknown_keys(po, {"kickoff_display_travel"}, "po");
            captain::ClassicLifecyclePeriodObservation obs{};
            if (const auto k = po.find("kickoff_display_travel"); k != po.end() && !std::holds_alternative<std::nullptr_t>(k->second.data)) {
                obs.kickoff_display_travel = require_uint16(k->second, "po.kdt");
            }
            mc->period_observation = obs;
        }
        const auto& kind_str = require_string(obj.at("input_kind"), "input_kind");
        captain::MatchInputKind mk = captain::MatchInputKind::tick;
        if (kind_str == "presentation_complete") mk = captain::MatchInputKind::presentation_complete;
        else if (kind_str == "action") mk = captain::MatchInputKind::action;
        else if (kind_str != "tick") throw std::invalid_argument("Unsupported MatchInputKind");
        const auto seq = require_uint16(obj.at("input_sequence"), "input_sequence");
        const auto held = obj.find("held") != obj.end() ? require_uint8(obj.at("held"), "held") : std::uint8_t{0};
        const auto pressed = obj.find("pressed") != obj.end() ? require_uint8(obj.at("pressed"), "pressed") : std::uint8_t{0};
        captain::MatchAction ma = captain::MatchAction::none;
        if (const auto it = obj.find("action"); it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            const auto& as = require_string(it->second, "action");
            if (as == "pass") ma = captain::MatchAction::pass;
            else if (as == "shot") ma = captain::MatchAction::shot;
            else if (as != "none") throw std::invalid_argument("Unsupported MatchAction");
        }
        std::optional<std::uint8_t> target{};
        if (const auto it = obj.find("target"); it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            target = require_uint8(it->second, "target");
        }
        const captain::MatchInput mi{mk, seq, held, pressed, ma, target};
        auto step_res = std::make_unique<captain::MatchStepResult>(captain::step_classic_completion_runtime(*rt, mi, *mc));
        *out->state = step_res->state.session;
        for (const auto& ev : step_res->events) out->presentation.push_back(ev.presentation);
        out->unsupported = step_res->unsupported;
        out->diagnostic = step_res->diagnostic;
        std::ostringstream saved(std::ios::out | std::ios::binary);
        captain::write_match_save(saved, step_res->state, id);
        const auto& s_str = saved.str();
        out->runtime_hex.reserve(s_str.size() * 2u);
        constexpr char hex[] = "0123456789abcdef";
        for (const unsigned char b : s_str) {
            out->runtime_hex.push_back(hex[b >> 4u]);
            out->runtime_hex.push_back(hex[b & 15u]);
        }
        out->runtime = std::make_unique<captain::MatchRuntimeState>(std::move(step_res->state));
    } else {
        throw std::invalid_argument(std::string("Unsupported CMJPKC1 op: ") + op);
    }
    out->needs_ack = captain::classic_original_penalty_needs_acknowledgement(*out->state);
    out->needs_buttons = captain::classic_original_penalty_needs_buttons(*out->state);
    return out;
}

CAPTAIN_LAB_NOINLINE void emit_pkc_success(std::ostream& out, const PenaltyCompletionOutput& res) {
    const auto& s = *res.state;
    const auto& f = s.current.field;
    emit_common_batch_header(out, s, res.presentation);
    out << ",\"needs_ack\":" << (res.needs_ack ? "true" : "false")
        << ",\"needs_buttons\":" << (res.needs_buttons ? "true" : "false")
        << ",\"pk_complete\":" << (res.pk_complete ? "true" : "false")
        << ",\"keeper_alias_written\":" << (res.keeper_alias_written ? "true" : "false")
        << ",\"last_carrier_cell\":" << unsigned(s.control ? s.control->last_carrier_cell : 0u)
        << ",\"power\":" << unsigned(s.action ? s.action->power : 0u)
        << ",\"move_cost43f\":";
    if (s.special_move_context && s.special_move_context->move_cost43f) out << unsigned(*s.special_move_context->move_cost43f);
    else out << "null";
    out << ",\"prepared_strength32\":";
    if (s.special_move_context && s.special_move_context->prepared_strength32) out << unsigned(*s.special_move_context->prepared_strength32);
    else out << "null";
    out << ",\"defense_effect445\":";
    if (s.special_move_context && s.special_move_context->defense_effect445) out << unsigned(*s.special_move_context->defense_effect445);
    else out << "null";
    out << ",\"defense_subtype43e\":";
    if (s.special_move_context && s.special_move_context->defense_subtype43e) out << unsigned(*s.special_move_context->defense_subtype43e);
    else out << "null";
    out << ",\"keeper_menu_action\":";
    if (s.keeper_menu_action) out << unsigned(*s.keeper_menu_action); else out << "null";
    out << ",\"physical_ball_distance62b\":";
    if (s.physical_ball_distance62b) out << unsigned(*s.physical_ball_distance62b); else out << "null";
    out << ",\"opponent_stage\":" << unsigned(s.experience ? s.experience->opponent_stage : 0u)
        << ",\"xp_words\":[";
    for (std::size_t i = 0; i < 11u; ++i) {
        if (i != 0u) out << ',';
        out << (s.experience ? unsigned(s.experience->totals[i]) : 0u);
    }
    out << "],\"lifecycle_stage\":" << (s.lifecycle ? static_cast<int>(s.lifecycle->stage) : -1)
        << ",\"period27\":";
    if (s.lifecycle && s.lifecycle->period27) out << unsigned(*s.lifecycle->period27); else out << "null";
    out << ",\"misugi44d\":";
    if (s.campaign && s.campaign->misugi44d) out << unsigned(*s.campaign->misugi44d); else out << "null";
    out << ",\"original_penalty\":";
    if (s.original_penalty) {
        const auto& p = *s.original_penalty;
        out << "{\"stage\":" << static_cast<unsigned>(p.stage)
            << ",\"goals610\":[" << unsigned(p.goals610[0]) << ',' << unsigned(p.goals610[1]) << ']'
            << ",\"reg_goals\":[" << unsigned(p.regulation_goals[0]) << ',' << unsigned(p.regulation_goals[1]) << ']'
            << ",\"count430\":";
        if (p.count430) out << unsigned(*p.count430); else out << "null";
        out << ",\"cursor624\":";
        if (p.cursor624) out << unsigned(*p.cursor624); else out << "null";
        out << ",\"first_side619\":";
        if (p.first_side619) out << unsigned(*p.first_side619); else out << "null";
        out << ",\"order_known_mask\":" << unsigned(p.order_known_mask)
            << ",\"order431\":[";
        for (std::size_t i = 0; i < 10u; ++i) {
            if (i != 0u) out << ',';
            out << unsigned(p.order431[i]);
        }
        out << "]}";
    } else out << "null";
    out << ",\"last_result\":";
    if (s.campaign && s.campaign->last_result) {
        const auto& r = *s.campaign->last_result;
        out << "{\"stage\":" << static_cast<unsigned>(r.stage)
            << ",\"finished_stage26\":" << unsigned(r.finished_stage26)
            << ",\"finished_period27\":" << unsigned(r.finished_period27)
            << ",\"goals\":[" << unsigned(r.goals[0]) << ',' << unsigned(r.goals[1]) << ']'
            << ",\"route\":" << static_cast<unsigned>(r.route)
            << ",\"awarded_base\":";
        if (r.awarded_base) out << unsigned(*r.awarded_base); else out << "null";
        out << ",\"resumed_stage26\":";
        if (r.resumed_stage26) out << unsigned(*r.resumed_stage26); else out << "null";
        out << ",\"has_penalties\":" << (r.penalties ? "true" : "false")
            << ",\"changed_types_count\":" << r.changed_types.size() << '}';
    } else out << "null";
    out << ",\"rewards\":";
    if (res.rewards) {
        const auto& rw = *res.rewards;
        out << "{\"ending\":" << (rw.plan.ending ? "true" : "false")
            << ",\"run_c578\":" << (rw.plan.run_c578 ? "true" : "false")
            << ",\"run_b050\":" << (rw.plan.run_b050 ? "true" : "false")
            << ",\"stage26_written\":";
        if (rw.plan.stage26_written) out << unsigned(*rw.plan.stage26_written); else out << "null";
        out << ",\"awarded_base\":";
        if (rw.awarded_base) out << unsigned(*rw.awarded_base); else out << "null";
        out << ",\"misugi44d\":";
        if (rw.misugi44d) out << unsigned(*rw.misugi44d); else out << "null";
        out << ",\"opponent_stage\":" << unsigned(rw.experience.opponent_stage)
            << ",\"xp_words\":[";
        for (std::size_t i = 0; i < 11u; ++i) {
            if (i != 0u) out << ',';
            out << unsigned(rw.experience.totals[i]);
        }
        out << "]}";
    } else out << "null";
    out << ",\"unsupported\":";
    if (res.unsupported) write_json_string(out, captain::capability_name(*res.unsupported)); else out << "null";
    out << ",\"diagnostic\":";
    write_json_string(out, res.diagnostic);
    out << ",\"runtime_hex\":";
    write_json_string(out, res.runtime_hex);
    out << ",\"last_sequence\":" << (res.runtime ? res.runtime->last_sequence : 0u)
        << ",\"game_mode\":" << unsigned(s.recovery ? s.recovery->game_mode : 0u)
        << ",\"clock_remaining\":" << unsigned(s.current.clock.remaining)
        << ",\"owner_stamina\":" << unsigned(f.roster[f.ball_owner].stamina) << "}\n";
}

CAPTAIN_LAB_NOINLINE int run_penalty_completion_batch(const std::string& pack_path) {
    std::unique_ptr<captain::ShotContent> content;
    try {
        content = load_shot_content_unique(pack_path);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        bool blank = true;
        for (const unsigned char ch : line) {
            if (!std::isspace(ch)) { blank = false; break; }
        }
        if (blank) continue;

        std::unique_ptr<captain::PhaseSessionState> decoded_state{};
        std::string pre_session_hex;
        try {
            const auto parsed = JsonParser(line).parse();
            const auto& obj = require_object(parsed, "request");
            const auto ver_it = obj.find("version");
            if (ver_it == obj.end() || require_string(ver_it->second, "version") != "CMJPKC1") {
                throw std::invalid_argument("Expected CMJPKC1 request version");
            }
            std::unique_ptr<captain::PhaseSessionState> input{};
            if (obj.find("runtime_hex") != obj.end()) {
                input = std::make_unique<captain::PhaseSessionState>();
            } else {
                input = decode_batch_session(obj, decoded_state, pre_session_hex, false);
                if (obj.find("ram_hex") != obj.end()) {
                    apply_lifecycle_json(obj, *input);
                    apply_campaign_json(obj, *input);
                    if (const auto it = obj.find("score");
                        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
                        const auto& arr = require_array(it->second, "score");
                        if (arr.size() != 3u) throw std::invalid_argument("score requires 3 bytes");
                        input->score = captain::MatchScoreContext{
                            require_uint8(arr[0], "s[0]"), require_uint8(arr[1], "s[1]"), require_uint8(arr[2], "s[2]")};
                    }
                    pre_session_hex = serialize_session_hex(*input);
                    decoded_state = std::make_unique<captain::PhaseSessionState>(*input);
                }
            }
            const auto out = execute_pkc_request(obj, *input, *content);
            emit_pkc_success(std::cout, *out);
        } catch (const std::exception& e) {
            emit_batch_error(std::cout, e.what(), decoded_state, pre_session_hex);
        }
    }
    std::cout.flush();
    return 0;
}

struct SpecialStoryFlightOutput {
    std::unique_ptr<captain::PhaseSessionState> state{std::make_unique<captain::PhaseSessionState>()};
    std::vector<captain::ControlPresentationRequest> presentation{};
    captain::ClockContinuation clock{captain::ClockContinuation::ready};
    std::optional<captain::GeneralPassContactRoute> route{};
    std::optional<captain::GeneralPassComparison> comparison{};
    std::vector<captain::SpecialMoveEntry> moves{};
};

captain::GeneralPassComparison compute_or_parse_general_flight_cmp(
    const JsonObject& obj, const captain::PhaseSessionState& input, const captain::ShotContent& content) {
    const auto def_id = require_uint8(obj.at("defender"), "defender");
    const auto flag = obj.find("flag") != obj.end() ? require_uint8(obj.at("flag"), "flag") : std::uint8_t{0};
    auto cmp = captain::compare_general_flight_defender(input, def_id, flag, content);
    if (const auto it = obj.find("defense_action_override");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        cmp.defense_action = require_uint8(it->second, "defense_action_override");
    }
    return cmp;
}

CAPTAIN_LAB_NOINLINE std::unique_ptr<SpecialStoryFlightOutput> execute_ssf_request(
    const JsonObject& obj, const captain::PhaseSessionState& input, const captain::ShotContent& content) {
    reject_unknown_keys(
        obj, {"version", "op", "session_hex", "ram_hex", "entry_phase", "ram_options",
              "actor", "namespace_id", "action", "pressed", "baseline",
              "defender", "flag", "defense_action", "defense_action_override",
              "effect_random_first", "ball_variant", "is_defense", "rules"},
        "ssf_request");
    const auto& op = require_string(obj.at("op"), "op");
    auto out = std::make_unique<SpecialStoryFlightOutput>();
    if (op == "sm_begin") {
        const auto actor = require_uint8(obj.at("actor"), "actor");
        const auto ns = static_cast<captain::SpecialMoveNamespace>(require_uint8(obj.at("namespace_id"), "namespace_id"));
        const auto action = require_uint8(obj.at("action"), "action");
        *out->state = captain::begin_session_special_move_menu(input, actor, ns, action, content);
    } else if (op == "sm_poll") {
        *out->state = captain::poll_session_special_move_menu(input, require_uint8(obj.at("pressed"), "pressed"));
    } else if (op == "sm_inspect") {
        *out->state = captain::inspect_session_special_move_menu(input, content);
    } else if (op == "sm_normalize") {
        *out->state = captain::normalize_session_special_move_attack(input);
    } else if (op == "collect_moves") {
        const auto actor = require_uint8(obj.at("actor"), "actor");
        const auto action = require_uint8(obj.at("action"), "action");
        const auto bv = require_uint8(obj.at("ball_variant"), "ball_variant");
        const auto is_def = require_bool(obj.at("is_defense"), "is_defense");
        captain::SpecialMoveCatalog cat{};
        if (const auto rit = obj.find("rules");
            rit != obj.end() && !std::holds_alternative<std::nullptr_t>(rit->second.data)) {
            for (const auto& rv : require_array(rit->second, "rules")) {
                const auto& ro = require_object(rv, "rule");
                reject_unknown_keys(ro, {"player_type", "action", "subtype", "ball_context", "required_teammate", "require_unstunned"}, "rule");
                captain::SpecialMoveRule r{};
                r.player_type = require_uint8(ro.at("player_type"), "r.player_type");
                r.action = require_uint8(ro.at("action"), "r.action");
                r.subtype = require_uint8(ro.at("subtype"), "r.subtype");
                if (const auto bc = ro.find("ball_context"); bc != ro.end()) {
                    r.ball_context = static_cast<captain::SpecialMoveBallContext>(require_uint8(bc->second, "r.ball_context"));
                }
                if (const auto rt = ro.find("required_teammate");
                    rt != ro.end() && !std::holds_alternative<std::nullptr_t>(rt->second.data)) {
                    r.required_teammate_type = require_uint8(rt->second, "r.required_teammate");
                }
                if (const auto ru = ro.find("require_unstunned"); ru != ro.end()) {
                    r.require_unstunned_teammate = require_bool(ru->second, "r.require_unstunned");
                }
                cat.rules.push_back(r);
            }
        }
        const auto& moves_table = is_def ? content.defense.moves : content.attack.moves;
        if (action >= moves_table.size()) throw std::invalid_argument("Action exceeds move table");
        out->moves = captain::collect_available_moves(input.current.field, actor, action, bv, is_def, moves_table[action], cat);
        *out->state = input;
    } else if (op == "story_normalize") {
        auto step = captain::normalize_session_special_shot(input);
        *out->state = std::move(step.state);
        out->presentation = std::move(step.presentation);
    } else if (op == "story_prepare") {
        auto step = captain::prepare_session_scripted_shot(input, content);
        *out->state = std::move(step.state);
        out->presentation = std::move(step.presentation);
    } else if (op == "story_goal") {
        const auto& arr = require_array(obj.at("baseline"), "baseline");
        if (arr.size() != 3u) throw std::invalid_argument("baseline requires 3 bytes");
        const captain::MatchScoreContext base{
            require_uint8(arr[0], "b[0]"), require_uint8(arr[1], "b[1]"), require_uint8(arr[2], "b[2]")};
        auto step = captain::register_session_scripted_goal(input, base, content);
        *out->state = std::move(step.state);
        out->presentation = std::move(step.presentation);
    } else if (op == "flight_compare_general") {
        out->comparison = compute_or_parse_general_flight_cmp(obj, input, content);
        *out->state = input;
    } else if (op == "flight_tail_general") {
        const auto cmp = compute_or_parse_general_flight_cmp(obj, input, content);
        const auto da = require_uint8(obj.at("defense_action"), "defense_action");
        auto tail = captain::apply_general_flight_result_tail(input, cmp, da, content);
        *out->state = std::move(tail.state);
        out->clock = tail.clock;
        out->comparison = cmp;
    } else if (op == "flight_ack_general") {
        const auto flag = require_uint8(obj.at("flag"), "flag");
        const auto cmp = compute_or_parse_general_flight_cmp(obj, input, content);
        std::optional<std::uint8_t> sample{};
        if (const auto it = obj.find("effect_random_first");
            it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            sample = require_uint8(it->second, "effect_random_first");
        }
        auto adv = captain::acknowledge_general_flight_contact(input, cmp, flag, content, sample);
        *out->state = std::move(adv.state);
        out->clock = adv.clock;
        out->route = adv.route;
        out->comparison = cmp;
    } else if (op == "flight_resume_general") {
        const auto flag = require_uint8(obj.at("flag"), "flag");
        auto adv = captain::resume_general_flight_contact_after_clock(input, flag, content);
        *out->state = std::move(adv.state);
        out->clock = adv.clock;
        out->route = adv.route;
    } else if (op == "flight_resume_special") {
        auto adv = captain::resume_special_flight_contact_after_clock(input, content);
        if (adv.route == captain::GeneralPassContactRoute::next_defender) {
            adv.state.phase = captain::FieldSessionPhase::flight_contact_pending;
        } else if (adv.route == captain::GeneralPassContactRoute::blocked_ball) {
            adv.state.phase = captain::FieldSessionPhase::ball_recovery;
        } else if (adv.route == captain::GeneralPassContactRoute::intercepted) {
            adv.state.phase = captain::FieldSessionPhase::player_control;
        }
        *out->state = std::move(adv.state);
        out->clock = adv.clock;
        out->route = adv.route;
    } else {
        throw std::invalid_argument(std::string("Unsupported CMJSSF1 op: ") + op);
    }
    return out;
}

CAPTAIN_LAB_NOINLINE void emit_ssf_success(std::ostream& out, const SpecialStoryFlightOutput& res) {
    const auto& s = *res.state;
    const auto& f = s.current.field;
    emit_common_batch_header(out, s, res.presentation);
    out << ",\"clock\":";
    write_json_string(out, clock_continuation_token(res.clock));
    out << ",\"route\":";
    if (res.route) write_json_string(out, general_pass_route_token(*res.route)); else out << "null";
    out << ",\"power\":" << unsigned(s.action ? s.action->power : 0u)
        << ",\"move_effect\":" << unsigned(s.action ? s.action->move_effect : 0u)
        << ",\"move_flags\":" << unsigned(s.action ? s.action->move_flags : 0u)
        << ",\"clock_ball_mode\":" << unsigned(s.current.clock.ball_mode)
        << ",\"clock_script_flags\":" << unsigned(s.current.clock.script_flags)
        << ",\"shared_recovery_flags\":" << unsigned(s.current.shared_recovery_flags)
        << ",\"shared_recovery_timer\":" << unsigned(s.current.shared_recovery_timer)
        << ",\"travel_accumulator\":" << unsigned(s.control ? s.control->travel_accumulator : 0u)
        << ",\"display_parameter\":" << unsigned(s.control ? s.control->display_parameter : 0u)
        << ",\"motion_requested\":" << unsigned(s.control ? s.control->motion_requested : 0u)
        << ",\"owner_stamina\":" << unsigned(f.roster[f.ball_owner].stamina)
        << ",\"opp_stamina\":" << unsigned(s.recovery && s.recovery->opposing_player < 22u ? f.roster[s.recovery->opposing_player].stamina : 0u)
        << ",\"flags448\":";
    if (s.special_move_context && s.special_move_context->flags448) out << unsigned(*s.special_move_context->flags448);
    else out << "null";
    out << ",\"move_cost43f\":";
    if (s.special_move_context && s.special_move_context->move_cost43f) out << unsigned(*s.special_move_context->move_cost43f);
    else out << "null";
    out << ",\"prepared_strength32\":";
    if (s.special_move_context && s.special_move_context->prepared_strength32) out << unsigned(*s.special_move_context->prepared_strength32);
    else out << "null";
    out << ",\"xp_words\":[";
    for (std::size_t i = 0; i < 11u; ++i) {
        if (i != 0u) out << ',';
        out << (s.experience ? unsigned(s.experience->totals[i]) : 0u);
    }
    out << "],\"scored_goal\":" << (s.boundary_restart && s.boundary_restart->scored_goal ? "true" : "false")
        << ",\"sm_menu\":";
    if (s.special_move_context && s.special_move_context->menu) {
        const auto& m = *s.special_move_context->menu;
        out << "{\"stage\":" << static_cast<unsigned>(m.stage)
            << ",\"uses_chooser\":" << (m.uses_chooser ? "true" : "false")
            << ",\"cursor\":" << unsigned(m.chooser.cursor)
            << ",\"raw_result\":";
        if (m.chooser.result) out << unsigned(*m.chooser.result); else out << "null";
        out << ",\"selected_raw\":";
        if (m.selected_raw_subtype) out << unsigned(*m.selected_raw_subtype); else out << "null";
        out << ",\"normalized\":";
        if (m.normalized_subtype) out << unsigned(*m.normalized_subtype); else out << "null";
        out << ",\"inspection\":";
        if (m.inspection) {
            out << "{\"raw_cost\":" << m.inspection->raw_cost
                << ",\"effect\":" << unsigned(m.inspection->effect)
                << ",\"flags\":" << unsigned(m.inspection->flags)
                << ",\"affordable\":" << (m.inspection->affordable ? "true" : "false") << '}';
        } else out << "null";
        out << '}';
    } else out << "null";
    out << ",\"comparison\":";
    if (res.comparison) {
        const auto& c = *res.comparison;
        out << "{\"defender\":" << unsigned(c.defender)
            << ",\"defense_action\":" << unsigned(c.defense_action)
            << ",\"defender_power\":" << unsigned(c.contact.defender_power)
            << ",\"result_code\":" << unsigned(c.contact.result_code)
            << ",\"loss\":" << unsigned(c.contact.loss)
            << ",\"score\":" << unsigned(c.contact.score) << '}';
    } else out << "null";
    out << ",\"moves\":[";
    for (std::size_t i = 0; i < res.moves.size(); ++i) {
        if (i != 0u) out << ',';
        const auto& mv = res.moves[i];
        out << "{\"subtype\":" << unsigned(mv.subtype)
            << ",\"raw_cost\":" << mv.raw_cost
            << ",\"effective_cost\":" << mv.effective_cost
            << ",\"effect\":" << unsigned(mv.move_effect)
            << ",\"affordable\":" << (mv.affordable ? "true" : "false") << '}';
    }
    out << "]}\n";
}

CAPTAIN_LAB_NOINLINE int run_special_story_flight_batch(const std::string& pack_path) {
    std::unique_ptr<captain::ShotContent> content;
    try {
        content = load_shot_content_unique(pack_path);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        bool blank = true;
        for (const unsigned char ch : line) {
            if (!std::isspace(ch)) { blank = false; break; }
        }
        if (blank) continue;

        std::unique_ptr<captain::PhaseSessionState> decoded_state{};
        std::string pre_session_hex;
        try {
            const auto parsed = JsonParser(line).parse();
            const auto& obj = require_object(parsed, "request");
            const auto ver_it = obj.find("version");
            if (ver_it == obj.end() || require_string(ver_it->second, "version") != "CMJSSF1") {
                throw std::invalid_argument("Expected CMJSSF1 request version");
            }
            const auto input = decode_batch_session(obj, decoded_state, pre_session_hex);
            const auto out = execute_ssf_request(obj, *input, *content);
            emit_ssf_success(std::cout, *out);
        } catch (const std::exception& e) {
            emit_batch_error(std::cout, e.what(), decoded_state, pre_session_hex);
        }
    }
    std::cout.flush();
    return 0;
}

struct FieldChoicePassWaitOutput {
    std::unique_ptr<captain::PhaseSessionState> state{std::make_unique<captain::PhaseSessionState>()};
    std::vector<captain::ControlPresentationRequest> presentation{};
    std::optional<captain::ClassicFieldAttackChoice> choice{};
    std::optional<std::uint8_t> prelude_script{};
    std::optional<std::uint8_t> repeat_script{};
    std::vector<std::uint8_t> partners{};
    bool validator_ok{false};
    bool predicate_val{false};
    std::optional<captain::ClassicWaitQueue> wait_queue{};
    std::optional<captain::ObservedAnnouncementWaitCursor> wait_cursor{};
    std::optional<std::uint32_t> demo_rng{};
    bool random_values_known{false};
};

captain::ClassicWaitQueue parse_wait_queue_json(const JsonObject& obj) {
    std::vector<captain::ControlPresentationRequest> reqs;
    for (const auto& rv : require_array(obj.at("requests"), "requests")) {
        const auto& ro = require_object(rv, "request");
        reject_unknown_keys(ro, {"kind", "id", "slot"}, "wait_req");
        const auto& ks = require_string(ro.at("kind"), "kind");
        captain::ControlPresentationKind k = captain::ControlPresentationKind::wait_frames;
        if (ks == "display") k = captain::ControlPresentationKind::display;
        else if (ks == "script") k = captain::ControlPresentationKind::script;
        else if (ks == "wait_frames") k = captain::ControlPresentationKind::wait_frames;
        else throw std::invalid_argument("Unsupported ControlPresentationKind");
        const auto id = require_uint8(ro.at("id"), "id");
        const auto slot = ro.find("slot") != ro.end() ? require_uint8(ro.at("slot"), "slot") : std::uint8_t{0};
        reqs.push_back(captain::ControlPresentationRequest{k, id, slot});
    }
    const bool gate = obj.find("gate_scripts") != obj.end() && require_bool(obj.at("gate_scripts"), "gate_scripts");
    auto q = captain::build_classic_wait_queue(reqs, gate);
    const auto acks = obj.find("ack_count") != obj.end() ? require_uint8(obj.at("ack_count"), "ack_count") : std::uint8_t{0};
    for (unsigned i = 0; i < acks; ++i) {
        q = captain::acknowledge_classic_wait_presentation(q);
    }
    return q;
}

CAPTAIN_LAB_NOINLINE void apply_fcpw_pass_target_json(const JsonObject& obj, captain::PhaseSessionState& s) {
    if (const auto it = obj.find("candidates");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& co = require_object(it->second, "candidates");
        captain::OrdinaryPassCandidateContext c{};
        c.candidates.count = require_uint8(co.at("count"), "c.count");
        c.candidates.allied_count = require_uint8(co.at("allied_count"), "c.allied_count");
        const auto& arr = require_array(co.at("ids"), "c.ids");
        if (arr.size() != 4u) throw std::invalid_argument("c.ids requires 4 bytes");
        for (std::size_t i = 0; i < 4u; ++i) c.candidates.ids[i] = require_uint8(arr[i], "c.ids[i]");
        c.scanned = require_bool(co.at("scanned"), "c.scanned");
        s.ordinary_pass_candidates = c;
    }
    if (const auto it = obj.find("recipient");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        s.ordinary_pass_recipient = require_uint8(it->second, "recipient");
    }
    if (const auto it = obj.find("human_pass_cursor");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        s.human_pass_cursor = require_uint8(it->second, "human_pass_cursor");
    }
}

CAPTAIN_LAB_NOINLINE std::unique_ptr<FieldChoicePassWaitOutput> execute_fcpw_request(
    const JsonObject& obj, const captain::PhaseSessionState& input, const captain::ShotContent& content) {
    reject_unknown_keys(
        obj, {"version", "op", "session_hex", "ram_hex", "entry_phase", "ram_options",
              "lifecycle", "omit_special_moves", "apply_prelude", "repeat_prelude",
              "flight_pos", "distance", "quarter_wave", "requests", "gate_scripts",
              "ack_count", "observations", "steps", "demo_rng", "random_values_known",
              "initial_index", "first_observation", "candidates", "recipient", "human_pass_cursor"},
        "fcpw_request");
    const auto& op = require_string(obj.at("op"), "op");
    auto out = std::make_unique<FieldChoicePassWaitOutput>();
    *out->state = input;

    if (op == "field_attack_choice") {
        auto mod_content = std::make_unique<captain::ShotContent>(content);
        if (obj.find("omit_special_moves") != obj.end() && require_bool(obj.at("omit_special_moves"), "omit_special_moves")) {
            mod_content->special_moves.reset();
        }
        out->choice = captain::choose_classic_field_attack(input, *mod_content);
        if (obj.find("apply_prelude") != obj.end() && require_bool(obj.at("apply_prelude"), "apply_prelude")) {
            out->prelude_script = captain::apply_classic_field_ai_story_prelude(*out->state, out->choice->story_candidate);
            if (obj.find("repeat_prelude") != obj.end() && require_bool(obj.at("repeat_prelude"), "repeat_prelude")) {
                out->repeat_script = captain::apply_classic_field_ai_story_prelude(*out->state, out->choice->story_candidate);
            }
        }
    } else if (op == "one_two_partners") {
        out->partners = captain::field_one_two_partners(input.current.field);
    } else if (op == "pass_target_prep") {
        if (!content.ai_pass_defense) throw std::invalid_argument("Pack missing ai_pass_defense");
        *out->state = captain::prepare_field_encounter_pass_target(input, *content.ai_pass_defense);
    } else if (op == "pass_flight_begin") {
        if (!content.movement) throw std::invalid_argument("Pack missing movement");
        auto vel = parse_optional_velocity_qwave(obj);
        if (!vel) throw std::invalid_argument("pass_flight_begin requires quarter_wave");
        const auto pos = parse_flight_pos_array(obj);
        const auto dist = require_uint8(obj.at("distance"), "distance");
        *out->state = captain::begin_field_encounter_pass_flight(input, pos, dist, content.movement->geometry, *vel);
    } else if (op == "pass_one_two_return") {
        if (!content.movement) throw std::invalid_argument("Pack missing movement");
        auto vel = parse_optional_velocity_qwave(obj);
        if (!vel) throw std::invalid_argument("pass_one_two_return requires quarter_wave");
        *out->state = captain::begin_field_encounter_one_two_return(input, content.movement->geometry, *vel);
    } else if (op == "validate_saved_control") {
        out->predicate_val = captain::is_saved_classic_control(input);
        captain::validate_saved_classic_control(input);
        out->validator_ok = true;
    } else if (op == "validate_saved_field_pass") {
        out->predicate_val = captain::is_saved_classic_field_pass(input);
        captain::validate_saved_classic_field_pass(input);
        out->validator_ok = true;
    } else if (op == "validate_saved_home_pass_target") {
        apply_fcpw_pass_target_json(obj, *out->state);
        out->predicate_val = captain::is_saved_classic_home_pass_target(*out->state);
        captain::validate_saved_classic_home_pass_target(*out->state);
        out->validator_ok = true;
    } else if (op == "wait_queue_observed") {
        auto q = parse_wait_queue_json(obj);
        const auto* cur_step = q.current();
        if (!cur_step) throw std::invalid_argument("wait_queue_observed needs an active wait step");
        captain::RuntimeRandomProvenance init_prov{};
        if (const auto it = obj.find("initial_index");
            it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            init_prov.index = require_uint8(it->second, "initial_index");
        }
        init_prov.values_known = obj.find("random_values_known") != obj.end() &&
            require_bool(obj.at("random_values_known"), "random_values_known");
        const auto first_obs = obj.find("first_observation") != obj.end()
            ? static_cast<std::uint64_t>(require_uint16(obj.at("first_observation"), "first_observation"))
            : std::uint64_t{0};
        auto cursor = std::make_unique<captain::ObservedAnnouncementWaitCursor>(
            captain::begin_observed_announcement_wait(input.current.field, init_prov, cur_step->remaining_frames, first_obs));
        for (const auto& ov : require_array(obj.at("observations"), "observations")) {
            const auto& oo = require_object(ov, "obs");
            reject_unknown_keys(
                oo, {"observation", "random_index", "values_known", "carry",
                     "models_single_random_update", "sound_bytes"},
                "wait_obs");
            auto obs = std::make_unique<captain::ObservedAnnouncementWaitFrame>();
            obs->observation = require_uint16(oo.at("observation"), "obs.observation");
            if (const auto it = oo.find("random_index");
                it != oo.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
                obs->provenance.index = require_uint8(it->second, "obs.random_index");
            }
            obs->provenance.values_known = oo.find("values_known") != oo.end() &&
                require_bool(oo.at("values_known"), "obs.values_known");
            if (const auto it = oo.find("carry");
                it != oo.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
                obs->incoming_carry = require_bool(it->second, "obs.carry");
            }
            obs->models_single_random_update = oo.find("models_single_random_update") != oo.end() &&
                require_bool(oo.at("models_single_random_update"), "obs.models_single_random_update");
            obs->field = cursor->field;
            captain::project_field_random_memory(*obs->field, obs->memory);
            if (cursor->provenance.index) {
                obs->memory.known[0xe1] = true;
                obs->memory.bytes[0xe1] = *cursor->provenance.index;
            }
            obs->memory.known[0xe2] = true;
            obs->memory.bytes[0xe2] = cursor->field.random_first;
            obs->memory.known[0xe3] = true;
            obs->memory.bytes[0xe3] = cursor->field.random_second;
            if (const auto it = oo.find("sound_bytes");
                it != oo.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
                const auto& arr = require_array(it->second, "obs.sound_bytes");
                if (arr.size() != 256u) throw std::invalid_argument("obs.sound_bytes requires 256 ints");
                for (std::size_t i = 0; i < 256u; ++i) {
                    obs->memory.bytes[0x700u + i] = require_uint8(arr[i], "obs.sound_bytes[i]");
                    obs->memory.known[0x700u + i] = true;
                }
            }
            auto res = captain::step_classic_wait_queue_observed(q, *cursor, *obs);
            q = std::move(res.queue);
            *cursor = std::move(res.wait_cursor);
        }
        out->state->current.field = cursor->field;
        out->wait_queue = std::move(q);
        out->wait_cursor = std::move(*cursor);
    } else if (op == "wait_queue_provisional") {
        auto q = parse_wait_queue_json(obj);
        auto field = input.current.field;
        auto rng = static_cast<std::uint32_t>(require_uint16(obj.at("demo_rng"), "demo_rng"));
        auto mem = std::make_unique<captain::RuntimeRandomMemory>();
        mem->known.fill(true);
        std::optional<std::uint8_t> ridx = require_uint8(obj.at("initial_index"), "initial_index");
        bool rknown = require_bool(obj.at("random_values_known"), "random_values_known");
        const auto steps = require_uint8(obj.at("steps"), "steps");
        for (unsigned i = 0; i < steps; ++i) {
            auto res = captain::step_classic_wait_queue_provisional(q, field, rng, *mem, ridx, rknown);
            q = std::move(res.queue);
            field = res.field;
            rng = res.demo_rng;
            *mem = res.random_memory;
            ridx = res.random_index;
            rknown = res.random_values_known;
        }
        out->state->current.field = field;
        out->wait_queue = std::move(q);
        out->demo_rng = rng;
        out->random_values_known = rknown;
    } else {
        throw std::invalid_argument(std::string("Unsupported CMJFCPW1 op: ") + op);
    }
    return out;
}

CAPTAIN_LAB_NOINLINE void emit_fcpw_success(std::ostream& out, const FieldChoicePassWaitOutput& res) {
    const auto& s = *res.state;
    const auto& f = s.current.field;
    emit_common_batch_header(out, s, res.presentation);
    out << ",\"validator_ok\":" << (res.validator_ok ? "true" : "false")
        << ",\"predicate_val\":" << (res.predicate_val ? "true" : "false")
        << ",\"random_first\":" << unsigned(f.random_first)
        << ",\"random_second\":" << unsigned(f.random_second)
        << ",\"auxiliary\":" << unsigned(s.action ? s.action->auxiliary : 0u)
        << ",\"x_jitter_control\":" << unsigned(s.recovery ? s.recovery->x_jitter_control : 0u)
        << ",\"special_flags\":" << unsigned(s.scheduling ? s.scheduling->special_flags : 0u)
        << ",\"special_owner_flags\":" << unsigned(s.recovery ? s.recovery->special_owner_flags : 0u)
        << ",\"script_flags\":" << unsigned(s.current.clock.script_flags)
        << ",\"roster12_stamina\":" << unsigned(f.roster[12].stamina)
        << ",\"roster20_stamina\":" << unsigned(f.roster[20].stamina)
        << ",\"choice\":";
    if (res.choice) {
        const auto& c = *res.choice;
        out << "{\"action\":" << unsigned(c.action)
            << ",\"raw_subtype\":" << unsigned(c.raw_subtype)
            << ",\"random_first\":" << unsigned(c.random_first)
            << ",\"recipient\":";
        if (c.recipient) out << unsigned(*c.recipient); else out << "null";
        out << ",\"cell\":";
        if (c.cell) out << unsigned(*c.cell); else out << "null";
        out << ",\"story_candidate\":";
        if (c.story_candidate) out << unsigned(*c.story_candidate); else out << "null";
        out << '}';
    } else out << "null";
    out << ",\"prelude_script\":";
    if (res.prelude_script) out << unsigned(*res.prelude_script); else out << "null";
    out << ",\"repeat_script\":";
    if (res.repeat_script) out << unsigned(*res.repeat_script); else out << "null";
    out << ",\"partners\":[";
    for (std::size_t i = 0; i < res.partners.size(); ++i) {
        if (i != 0u) out << ',';
        out << unsigned(res.partners[i]);
    }
    out << "],\"area_ai_target\":";
    if (s.area_ai_target) {
        out << "{\"recipient\":" << unsigned(s.area_ai_target->recipient)
            << ",\"cell\":" << unsigned(s.area_ai_target->cell) << '}';
    } else out << "null";
    out << ",\"shot_flight\":";
    if (s.shot_flight) {
        out << "{\"distance\":" << unsigned(s.shot_flight->distance)
            << ",\"destination\":" << unsigned(s.shot_flight->destination)
            << ",\"counter\":" << unsigned(s.shot_flight->counter)
            << ",\"loose_ball\":" << (s.shot_flight->loose_ball ? "true" : "false") << '}';
    } else out << "null";
    out << ",\"ball_trajectory\":";
    if (s.ball_trajectory) {
        out << "{\"x\":" << s.ball_trajectory->x << ",\"y\":" << s.ball_trajectory->y
            << ",\"vx\":" << s.ball_trajectory->vx << ",\"vy\":" << s.ball_trajectory->vy
            << ",\"dir\":" << unsigned(s.ball_trajectory->direction)
            << ",\"flags\":" << unsigned(s.ball_trajectory->flags) << '}';
    } else out << "null";
    out << ",\"wait_queue\":";
    if (res.wait_queue) {
        const auto& q = *res.wait_queue;
        out << "{\"cursor\":" << q.cursor
            << ",\"complete\":" << (q.complete() ? "true" : "false")
            << ",\"remaining_frames\":" << (q.current() ? q.current()->remaining_frames : 0u) << '}';
    } else out << "null";
    out << ",\"wait_cursor_remaining\":" << (res.wait_cursor ? unsigned(res.wait_cursor->remaining_frames) : 0u)
        << ",\"wait_cursor_index\":";
    if (res.wait_cursor && res.wait_cursor->provenance.index) out << unsigned(*res.wait_cursor->provenance.index);
    else out << "null";
    out << ",\"wait_cursor_values_known\":" << (res.wait_cursor && res.wait_cursor->provenance.values_known ? "true" : "false")
        << ",\"demo_rng\":";
    if (res.demo_rng) out << *res.demo_rng; else out << "null";
    out << ",\"random_values_known\":" << (res.random_values_known ? "true" : "false")
        << "}\n";
}

CAPTAIN_LAB_NOINLINE int run_field_choice_pass_wait_batch(const std::string& pack_path) {
    std::unique_ptr<captain::ShotContent> content;
    try {
        content = load_shot_content_unique(pack_path);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        bool blank = true;
        for (const unsigned char ch : line) {
            if (!std::isspace(ch)) { blank = false; break; }
        }
        if (blank) continue;

        std::unique_ptr<captain::PhaseSessionState> decoded_state{};
        std::string pre_session_hex;
        try {
            const auto parsed = JsonParser(line).parse();
            const auto& obj = require_object(parsed, "request");
            const auto ver_it = obj.find("version");
            if (ver_it == obj.end() || require_string(ver_it->second, "version") != "CMJFCPW1") {
                throw std::invalid_argument("Expected CMJFCPW1 request version");
            }
            std::unique_ptr<captain::PhaseSessionState> input{};
            if (obj.find("session_hex") != obj.end() || obj.find("ram_hex") != obj.end()) {
                input = decode_batch_session(obj, decoded_state, pre_session_hex, false);
                if (obj.find("ram_hex") != obj.end()) {
                    apply_lifecycle_json(obj, *input);
                    apply_fcpw_pass_target_json(obj, *input);
                    pre_session_hex = serialize_session_hex(*input);
                    decoded_state = std::make_unique<captain::PhaseSessionState>(*input);
                }
            } else {
                input = std::make_unique<captain::PhaseSessionState>();
            }
            const auto out = execute_fcpw_request(obj, *input, *content);
            emit_fcpw_success(std::cout, *out);
        } catch (const std::exception& e) {
            emit_batch_error(std::cout, e.what(), decoded_state, pre_session_hex);
        }
    }
    std::cout.flush();
    return 0;
}

struct DmdfBatchOutput {
    std::unique_ptr<captain::PhaseSessionState> state{std::make_unique<captain::PhaseSessionState>()};
    std::vector<captain::ControlPresentationRequest> presentation{};
    bool confirmed{false};
    captain::ClockContinuation clock{captain::ClockContinuation::ready};
    std::optional<captain::GeneralPassContactRoute> route{};
    std::optional<std::uint8_t> special_cursor_y{};
};

void apply_flight_route_phase(captain::PhaseSessionState& s, captain::GeneralPassContactRoute route) {
    using P = captain::FieldSessionPhase;
    using R = captain::GeneralPassContactRoute;
    switch (route) {
    case R::next_defender: s.phase = P::flight_contact_pending; break;
    case R::loop_complete: s.area_contact.reset(); s.phase = P::ball_arrival_callback; break;
    case R::blocked_ball: s.phase = P::ball_recovery; break;
    case R::intercepted: s.phase = P::player_control; break;
    case R::added_time: s.phase = P::flight_contact_added_time; break;
    case R::period_end: s.phase = P::period_end; break;
    }
}

CAPTAIN_LAB_NOINLINE std::unique_ptr<DmdfBatchOutput> execute_dmdf_request(
    const JsonObject& obj, const captain::PhaseSessionState& input, const captain::ShotContent& content) {
    reject_unknown_keys(
        obj, {"version", "op", "session_hex", "ram_hex", "entry_phase", "ram_options",
              "presentation", "pressed", "recipient_index",
              "human_keeper_labels", "omit_keeper_labels", "baseline_score"},
        "dmdf_request");
    const auto op_it = obj.find("op");
    if (op_it == obj.end()) {
        throw std::invalid_argument("Missing op in DMDF request");
    }
    const auto& op = require_string(op_it->second, "op");
    const auto pres_opt = parse_optional_presentation(obj);

    auto get_pressed = [&]() -> std::uint8_t {
        const auto it = obj.find("pressed");
        if (it == obj.end()) throw std::invalid_argument("Request requires pressed");
        return require_uint8(it->second, "pressed");
    };

    auto out = std::make_unique<DmdfBatchOutput>();
    if (op == "dk_begin") {
        *out->state = captain::begin_classic_direct_keeper(input);
    } else if (op == "dk_choose_ai") {
        *out->state = captain::choose_classic_direct_keeper_ai(input, content);
    } else if (op == "dk_open_menu") {
        if (!content.action_menu) {
            throw std::invalid_argument("Shot pack missing action_menu");
        }
        captain::ClassicDirectKeeperMenuContent mc{};
        mc.actions = *content.action_menu;
        bool omit = false;
        if (const auto it = obj.find("omit_keeper_labels");
            it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            omit = require_bool(it->second, "omit_keeper_labels");
        }
        if (!omit) {
            if (const auto it = obj.find("human_keeper_labels");
                it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
                const auto& arr = require_array(it->second, "human_keeper_labels");
                if (arr.size() != 2u) {
                    throw std::invalid_argument("human_keeper_labels must contain 2 bytes");
                }
                mc.human_keeper_labels = std::array<std::uint8_t, 2>{
                    require_uint8(arr[0], "human_keeper_labels[0]"),
                    require_uint8(arr[1], "human_keeper_labels[1]")};
            } else if (content.direct_keeper_flow) {
                mc.human_keeper_labels = content.direct_keeper_flow->human_keeper_menu_headers;
            }
        }
        auto adv = captain::open_classic_direct_keeper_menu(input, mc, pres_opt);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->confirmed = adv.confirmed;
        out->special_cursor_y = adv.special_cursor_y;
    } else if (op == "dk_poll_menu") {
        auto adv = captain::poll_classic_direct_keeper_menu(input, get_pressed(), content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->confirmed = adv.confirmed;
        out->special_cursor_y = adv.special_cursor_y;
    } else if (op == "dk_begin_attack_menu") {
        *out->state = captain::begin_classic_direct_keeper_attack_menu(input, content);
    } else if (op == "dk_inspect_attack_menu") {
        *out->state = captain::inspect_classic_direct_keeper_attack_menu(input, content);
    } else if (op == "dk_cancel_attack_menu") {
        *out->state = captain::cancel_classic_direct_keeper_attack_menu(input);
    } else if (op == "dk_finish_attack_menu") {
        *out->state = captain::finish_classic_direct_keeper_attack_menu(input, pres_opt);
    } else if (op == "dk_begin_pass_target") {
        auto adv = captain::begin_classic_direct_keeper_pass_target(input);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->confirmed = adv.confirmed;
        out->special_cursor_y = adv.special_cursor_y;
    } else if (op == "dk_cancel_pass_target") {
        *out->state = captain::cancel_classic_direct_keeper_pass_target(input);
    } else if (op == "dk_confirm_pass_target") {
        std::optional<std::uint8_t> rec_opt{};
        if (const auto it = obj.find("recipient_index");
            it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            rec_opt = require_uint8(it->second, "recipient_index");
        }
        *out->state = captain::confirm_classic_direct_keeper_pass_target(input, rec_opt);
    } else if (op == "dk_finish_pass_target") {
        *out->state = captain::finish_classic_direct_keeper_pass_target(input);
    } else if (op == "dk_ack_confirmation") {
        *out->state = captain::acknowledge_classic_direct_keeper_confirmation(input, pres_opt);
    } else if (op == "dribble_prepare_control") {
        auto adv = captain::prepare_classic_area_dribble_control(input, pres_opt);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
    } else if (op == "dribble_ack_encounters") {
        *out->state = captain::acknowledge_classic_area_dribble_encounters(input, pres_opt);
    } else if (op == "flight_begin_contacts") {
        *out->state = captain::begin_special_flight_contacts(input);
    } else if (op == "flight_compare_contact") {
        *out->state = captain::compare_special_flight_contact(input, content);
    } else if (op == "flight_finish_contact") {
        if (!pres_opt) {
            throw std::invalid_argument("flight_finish_contact requires presentation");
        }
        auto adv = captain::finish_special_flight_contact(input, *pres_opt, content);
        apply_flight_route_phase(adv.state, adv.route);
        *out->state = std::move(adv.state);
        out->clock = adv.clock;
        out->route = adv.route;
    } else if (op == "flight_resume_clock") {
        auto adv = captain::resume_special_flight_contact_after_clock(input, content);
        apply_flight_route_phase(adv.state, adv.route);
        *out->state = std::move(adv.state);
        out->clock = adv.clock;
        out->route = adv.route;
    } else if (op == "special_poll_menu") {
        *out->state = captain::poll_session_special_move_menu(input, get_pressed());
    } else if (op == "story_normalize_shot") {
        auto adv = captain::normalize_session_special_shot(input);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
    } else if (op == "story_prepare_shot") {
        auto adv = captain::prepare_session_scripted_shot(input, content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
    } else if (op == "story_register_goal") {
        const auto bs_it = obj.find("baseline_score");
        if (bs_it == obj.end()) {
            throw std::invalid_argument("story_register_goal requires baseline_score");
        }
        const auto& bs = require_array(bs_it->second, "baseline_score");
        if (bs.size() != 3u) {
            throw std::invalid_argument("baseline_score must be [left_goals, right_goals, kickoff]");
        }
        const captain::MatchScoreContext base_score{
            require_uint8(bs[0], "baseline_score[0]"),
            require_uint8(bs[1], "baseline_score[1]"),
            require_uint8(bs[2], "baseline_score[2]")};
        auto adv = captain::register_session_scripted_goal(input, base_score, content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
    } else {
        throw std::invalid_argument(std::string("Unsupported DMDF op: ") + op);
    }
    return out;
}

struct HomeAreaShotBatchOutput {
    std::unique_ptr<captain::PhaseSessionState> state{std::make_unique<captain::PhaseSessionState>()};
    std::vector<captain::ControlPresentationRequest> presentation{};
    captain::ClockContinuation clock{captain::ClockContinuation::ready};
    std::optional<captain::BoundaryRestartKind> restart{};
    bool side_music_requested{false};
    unsigned rounds{0};
    std::optional<std::uint8_t> winner{};
};

captain::HomeAreaShotPresentation parse_home_area_presentation(const JsonObject& obj) {
    reject_unknown_keys(
        obj, {"facing", "motion", "display_flags", "result_effect_random_first"},
        "presentation");
    captain::HomeAreaShotPresentation out{};
    const auto fit = obj.find("facing");
    const auto mit = obj.find("motion");
    if (fit == obj.end() || mit == obj.end()) {
        throw std::invalid_argument("Home area presentation requires facing and motion");
    }
    out.facing = require_uint8(fit->second, "presentation.facing");
    out.motion = require_uint8(mit->second, "presentation.motion");
    if (const auto dit = obj.find("display_flags");
        dit != obj.end() && !std::holds_alternative<std::nullptr_t>(dit->second.data)) {
        out.display_flags = require_uint8(dit->second, "presentation.display_flags");
    }
    if (const auto rit = obj.find("result_effect_random_first");
        rit != obj.end() && !std::holds_alternative<std::nullptr_t>(rit->second.data)) {
        const auto& arr = require_array(rit->second, "presentation.result_effect_random_first");
        if (arr.size() != 2u) {
            throw std::invalid_argument("result_effect_random_first requires 2 bytes");
        }
        out.result_effect_random_first = std::array<std::uint8_t, 2>{
            require_uint8(arr[0], "result_effect_random_first[0]"),
            require_uint8(arr[1], "result_effect_random_first[1]")};
    }
    return out;
}

CAPTAIN_LAB_NOINLINE std::unique_ptr<HomeAreaShotBatchOutput> execute_home_area_shot_request(
    const JsonObject& obj, const captain::PhaseSessionState& input, const captain::ShotContent& content) {
    reject_unknown_keys(
        obj, {"version", "op", "session_hex", "ram_hex", "entry_phase", "ram_options",
              "presentation", "observed_motion", "unopposed_defense_action",
              "flight_pos", "distance", "quarter_wave", "defender", "stamina", "effect", "random_first"},
        "home_area_shot_request");
    const auto op_it = obj.find("op");
    if (op_it == obj.end()) throw std::invalid_argument("Missing op in CMJHAS1 request");
    const auto& op = require_string(op_it->second, "op");
    auto out = std::make_unique<HomeAreaShotBatchOutput>();

    auto req_pres = [&]() -> captain::HomeAreaShotPresentation {
        const auto it = obj.find("presentation");
        if (it == obj.end() || std::holds_alternative<std::nullptr_t>(it->second.data)) {
            throw std::invalid_argument("Home area op requires presentation");
        }
        return parse_home_area_presentation(require_object(it->second, "presentation"));
    };

    if (op == "prepare_attack") {
        auto adv = captain::prepare_home_area_shot_attack(input, content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "begin_prefix") {
        auto adv = captain::begin_home_area_shot_prefix(input);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "ack_prefix") {
        auto adv = captain::acknowledge_home_area_shot_prefix(input, req_pres());
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "compare_defender") {
        auto adv = captain::compare_home_area_shot_defender(input, content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "advance_contact_clock") {
        auto adv = captain::advance_home_area_shot_contact_clock(input, content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "resume_contact_clock") {
        auto adv = captain::resume_home_area_shot_contact_clock(input);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "ack_contact") {
        auto adv = captain::acknowledge_home_area_shot_contact(input, req_pres());
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "advance_defender") {
        auto adv = captain::advance_home_area_shot_defender(input);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "advance_prefix_clock") {
        auto adv = captain::advance_home_area_shot_prefix_clock(input, content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "resume_prefix_clock") {
        auto adv = captain::resume_home_area_shot_prefix_clock(input);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "dispatch") {
        std::optional<std::uint8_t> obs_motion{};
        if (const auto it = obj.find("observed_motion");
            it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            obs_motion = require_uint8(it->second, "observed_motion");
        }
        auto adv = captain::dispatch_home_area_shot(input, content, obs_motion);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "ack_attack") {
        std::optional<std::uint8_t> unopp{};
        if (const auto it = obj.find("unopposed_defense_action");
            it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            unopp = require_uint8(it->second, "unopposed_defense_action");
        }
        auto adv = captain::acknowledge_home_area_shot_attack(input, req_pres(), content, unopp);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "resume_attack_clock") {
        auto adv = captain::resume_home_area_shot_attack_clock(input);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "begin_pass_flight") {
        if (!content.movement) throw std::invalid_argument("Shot pack missing movement content");
        const auto fit = obj.find("flight_pos");
        const auto dit = obj.find("distance");
        const auto qit = obj.find("quarter_wave");
        if (fit == obj.end() || dit == obj.end() || qit == obj.end()) {
            throw std::invalid_argument("begin_pass_flight requires flight_pos, distance, and quarter_wave");
        }
        const auto& arr = require_array(fit->second, "flight_pos");
        if (arr.size() != 4u) throw std::invalid_argument("flight_pos requires 4 ints");
        const auto& qarr = require_array(qit->second, "quarter_wave");
        if (qarr.size() != 64u) throw std::invalid_argument("quarter_wave requires 64 ints");
        auto vel = std::make_unique<captain::BallVelocityContent>();
        for (std::size_t i = 0; i < 64u; ++i) vel->quarter_wave[i] = require_uint16(qarr[i], "quarter_wave[i]");
        const captain::AreaShotFlightPosition pos{
            require_uint8(arr[0], "flight_pos[0]"),
            require_uint8(arr[1], "flight_pos[1]"),
            require_uint16(arr[2], "flight_pos[2]"),
            require_uint16(arr[3], "flight_pos[3]")};
        const auto dist = require_uint8(dit->second, "distance");
        *out->state = captain::begin_home_area_pass_flight(
            input, pos, dist, content.movement->geometry, *vel);
    } else if (op == "prepare_control") {
        auto adv = captain::prepare_home_area_shot_control(input);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
    } else if (op == "recover_ball") {
        auto rec = captain::recover_home_area_shot_ball(input, content);
        *out->state = std::move(rec.state);
        out->restart = rec.restart;
        out->side_music_requested = rec.side_music_requested;
    } else if (op == "prepare_deflection") {
        if (!content.capture_clearance) throw std::invalid_argument("Shot pack missing capture_clearance");
        auto res = captain::prepare_home_area_shot_deflection(input, *content.capture_clearance);
        *out->state = std::move(res.state);
        out->side_music_requested = res.request_side_music;
    } else if (op == "resolve_deflection_race") {
        auto res = captain::resolve_home_area_shot_deflection_race(input, content);
        *out->state = std::move(res.state);
        out->rounds = res.rounds;
        out->winner = res.winner;
        out->side_music_requested = res.request_side_music;
    } else if (op == "ack_deflection_timeout") {
        auto adv = captain::acknowledge_home_area_shot_deflection_timeout(input, req_pres());
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else {
        throw std::invalid_argument(std::string("Unsupported CMJHAS1 op: ") + op);
    }
    return out;
}

CAPTAIN_LAB_NOINLINE void emit_home_area_shot_success(
    std::ostream& out, const HomeAreaShotBatchOutput& res) {
    const auto& s = *res.state;
    const auto& f = s.current.field;
    emit_common_batch_header(out, s, res.presentation);
    out << ",\"clock\":";
    write_json_string(out, clock_continuation_token(res.clock));
    out << ",\"power\":" << unsigned(s.action ? s.action->power : 0u)
        << ",\"move_effect\":" << unsigned(s.action ? s.action->move_effect : 0u)
        << ",\"move_flags\":" << unsigned(s.action ? s.action->move_flags : 0u)
        << ",\"ball_variant\":" << unsigned(s.recovery ? s.recovery->ball_variant : 0u)
        << ",\"last_carrier_cell\":" << unsigned(s.control ? s.control->last_carrier_cell : 0u)
        << ",\"facing\":" << unsigned(s.control ? s.control->facing : 0u)
        << ",\"motion_requested\":" << unsigned(s.control ? s.control->motion_requested : 0u)
        << ",\"clock_remaining\":" << unsigned(s.current.clock.remaining)
        << ",\"clock_extra_time\":" << unsigned(s.current.clock.extra_time)
        << ",\"keeper1_stun\":" << unsigned(f.keepers[1].stun)
        << ",\"keeper1_penalty\":" << unsigned(f.keepers[1].penalty)
        << ",\"keeper1_penalty_duration\":" << unsigned(f.keepers[1].penalty_duration)
        << ",\"stamina_owner\":" << unsigned(f.ball_owner < 22u ? f.roster[f.ball_owner].stamina : 0u)
        << ",\"stamina_opposing\":" << unsigned((s.recovery && s.recovery->opposing_player < 22u)
                                                   ? f.roster[s.recovery->opposing_player].stamina : 0u)
        << ",\"side_music_requested\":" << (res.side_music_requested ? "true" : "false")
        << ",\"rounds\":" << res.rounds << ",\"winner\":";
    if (res.winner) out << unsigned(*res.winner); else out << "null";
    out << ",\"restart\":";
    if (res.restart) write_json_string(out, restart_kind_token(*res.restart)); else out << "null";
    out << ",\"xp_words\":[";
    for (std::size_t i = 0; i < 11u; ++i) {
        if (i != 0u) out << ',';
        out << (s.experience ? unsigned(s.experience->totals[i]) : 0u);
    }
    out << "],\"move_cost43f\":";
    if (s.special_move_context && s.special_move_context->move_cost43f) out << unsigned(*s.special_move_context->move_cost43f);
    else out << "null";
    out << ",\"prepared_strength32\":";
    if (s.special_move_context && s.special_move_context->prepared_strength32) out << unsigned(*s.special_move_context->prepared_strength32);
    else out << "null";
    out << ",\"defense_subtype43e\":";
    if (s.special_move_context && s.special_move_context->defense_subtype43e) out << unsigned(*s.special_move_context->defense_subtype43e);
    else out << "null";
    out << ",\"defense_effect445\":";
    if (s.special_move_context && s.special_move_context->defense_effect445) out << unsigned(*s.special_move_context->defense_effect445);
    else out << "null";
    out << ",\"area_contact_result\":";
    if (s.area_contact) out << unsigned(s.area_contact->result); else out << "null";
    out << ",\"shot_flight_dist\":";
    if (s.shot_flight) out << unsigned(s.shot_flight->distance); else out << "null";
    out << ",\"shot_flight_dest\":";
    if (s.shot_flight) out << unsigned(s.shot_flight->destination); else out << "null";
    out << "}\n";
}

CAPTAIN_LAB_NOINLINE int run_home_area_shot_batch(const std::string& pack_path) {
    std::unique_ptr<captain::ShotContent> content;
    try {
        content = load_shot_content_unique(pack_path);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        bool blank = true;
        for (const unsigned char ch : line) {
            if (!std::isspace(ch)) { blank = false; break; }
        }
        if (blank) continue;

        std::unique_ptr<captain::PhaseSessionState> decoded_state{};
        std::string pre_session_hex;
        try {
            const auto parsed = JsonParser(line).parse();
            const auto& obj = require_object(parsed, "request");
            const auto ver_it = obj.find("version");
            if (ver_it == obj.end() || require_string(ver_it->second, "version") != "CMJHAS1") {
                throw std::invalid_argument("Expected CMJHAS1 request version");
            }
            const auto op_it = obj.find("op");
            if (op_it == obj.end()) throw std::invalid_argument("Missing op in CMJHAS1 request");
            const auto& op = require_string(op_it->second, "op");
            if (op == "apply_effect") {
                const auto r = captain::apply_home_area_shot_presentation_effect(
                    require_uint16(obj.at("stamina"), "stamina"),
                    require_uint8(obj.at("effect"), "effect"),
                    require_uint8(obj.at("random_first"), "random_first"));
                std::cout << "{\"ok\":true,\"stamina\":" << r.stamina
                          << ",\"hit\":" << (r.hit ? "true" : "false") << "}\n";
                continue;
            }
            const auto input = decode_batch_session(obj, decoded_state, pre_session_hex);
            if (op == "choose_defense") {
                const auto def_id = require_uint8(obj.at("defender"), "defender");
                const auto choice = captain::choose_home_area_shot_defense_choice(*input, def_id, *content);
                std::cout << "{\"ok\":true,\"action\":" << unsigned(choice.action)
                          << ",\"raw_subtype\":" << unsigned(choice.raw_subtype) << "}\n";
                continue;
            }
            const auto out = execute_home_area_shot_request(obj, *input, *content);
            emit_home_area_shot_success(std::cout, *out);
        } catch (const std::exception& e) {
            emit_batch_error(std::cout, e.what(), decoded_state, pre_session_hex);
        }
    }
    std::cout.flush();
    return 0;
}

struct AwayAreaKeeperBatchOutput {
    std::unique_ptr<captain::PhaseSessionState> state{std::make_unique<captain::PhaseSessionState>()};
    std::vector<captain::ControlPresentationRequest> presentation{};
    bool confirmed{false};
};

CAPTAIN_LAB_NOINLINE std::unique_ptr<AwayAreaKeeperBatchOutput> execute_away_area_keeper_request(
    const JsonObject& obj, const captain::PhaseSessionState& input, const captain::ShotContent& content) {
    reject_unknown_keys(
        obj, {"version", "op", "session_hex", "ram_hex", "entry_phase", "ram_options",
              "presentation", "retained_subtypes606", "blink620", "pressed", "home_keeper_y"},
        "away_area_keeper_request");
    const auto op_it = obj.find("op");
    if (op_it == obj.end()) throw std::invalid_argument("Missing op in CMJAAK1 request");
    const auto& op = require_string(op_it->second, "op");
    const auto pres_opt = parse_optional_presentation(obj);
    auto out = std::make_unique<AwayAreaKeeperBatchOutput>();

    if (op == "away_open") {
        if (!pres_opt) throw std::invalid_argument("away_open requires presentation");
        captain::ClassicAwayAreaMenuObservation obs{};
        obs.presentation = *pres_opt;
        if (const auto it = obj.find("retained_subtypes606");
            it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            const auto& arr = require_array(it->second, "retained_subtypes606");
            if (arr.size() != 4u) throw std::invalid_argument("retained_subtypes606 requires 4 bytes");
            obs.retained_subtypes606 = std::array<std::uint8_t, 4>{
                require_uint8(arr[0], "retained_subtypes606[0]"),
                require_uint8(arr[1], "retained_subtypes606[1]"),
                require_uint8(arr[2], "retained_subtypes606[2]"),
                require_uint8(arr[3], "retained_subtypes606[3]")};
        }
        if (const auto it = obj.find("blink620");
            it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            obs.blink620 = require_uint8(it->second, "blink620");
        }
        auto adv = captain::open_saved_classic_away_area_menu(input, content, obs);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->confirmed = adv.confirmed;
    } else if (op == "away_poll") {
        const auto it = obj.find("pressed");
        if (it == obj.end()) throw std::invalid_argument("away_poll requires pressed");
        auto adv = captain::poll_saved_classic_away_area_menu(input, require_uint8(it->second, "pressed"), content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->confirmed = adv.confirmed;
    } else if (op == "away_register") {
        auto adv = captain::register_saved_classic_away_area_choice(input, content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->confirmed = adv.confirmed;
    } else if (op == "home_open") {
        if (!pres_opt) throw std::invalid_argument("home_open requires presentation");
        auto adv = captain::open_saved_classic_home_area_menu(input, content, *pres_opt);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->confirmed = adv.confirmed;
    } else if (op == "caught_home_control") {
        const auto it = obj.find("home_keeper_y");
        if (it == obj.end()) throw std::invalid_argument("caught_home_control requires home_keeper_y");
        *out->state = captain::prepare_caught_home_keeper_control(input, require_uint8(it->second, "home_keeper_y"));
    } else if (op == "resolve_ai_keeper") {
        *out->state = captain::resolve_session_ai_keeper(input, content);
    } else {
        throw std::invalid_argument(std::string("Unsupported CMJAAK1 op: ") + op);
    }
    return out;
}

CAPTAIN_LAB_NOINLINE void emit_away_area_keeper_success(
    std::ostream& out, const AwayAreaKeeperBatchOutput& res) {
    const auto& s = *res.state;
    const auto& f = s.current.field;
    emit_common_batch_header(out, s, res.presentation);
    out << ",\"confirmed\":" << (res.confirmed ? "true" : "false")
        << ",\"selected_ids\":[";
    for (std::size_t i = 0; i < 5u; ++i) {
        if (i != 0u) out << ',';
        out << unsigned(s.scheduling ? s.scheduling->selected_ids[i] : 0u);
    }
    out << "],\"area_defense\":";
    if (s.area_defense) {
        out << "{\"actions\":[";
        for (std::size_t i = 0; i < 4u; ++i) {
            if (i != 0u) out << ',';
            out << unsigned(s.area_defense->actions[i]);
        }
        out << "],\"subtypes\":[";
        for (std::size_t i = 0; i < 4u; ++i) {
            if (i != 0u) out << ',';
            out << unsigned(s.area_defense->subtypes[i]);
        }
        out << "],\"blink\":" << unsigned(s.area_defense->blink)
            << ",\"pressed\":" << unsigned(s.area_defense->pressed) << '}';
    } else {
        out << "null";
    }
    out << ",\"hdc\":";
    if (s.human_defense_choices) {
        out << "{\"actions\":[";
        for (std::size_t i = 0; i < 5u; ++i) {
            if (i != 0u) out << ',';
            out << unsigned(s.human_defense_choices->actions[i]);
        }
        out << "],\"subtypes\":[";
        for (std::size_t i = 0; i < 5u; ++i) {
            if (i != 0u) out << ',';
            out << unsigned(s.human_defense_choices->subtypes[i]);
        }
        out << "]}";
    } else {
        out << "null";
    }
    out << ",\"keeper_menu_action\":";
    if (s.keeper_menu_action) out << unsigned(*s.keeper_menu_action); else out << "null";
    out << ",\"keeper_decision\":";
    if (s.keeper_decision) {
        out << "{\"result_code\":" << unsigned(s.keeper_decision->result_code)
            << ",\"defense_action\":" << unsigned(s.keeper_decision->defense_action)
            << ",\"defense_subtype\":" << unsigned(s.keeper_decision->defense_subtype)
            << ",\"effect\":" << unsigned(s.keeper_decision->effect) << '}';
    } else {
        out << "null";
    }
    out << ",\"keeper0_stamina\":" << unsigned(f.roster[0].stamina)
        << ",\"keeper1_stamina\":" << unsigned(f.roster[11].stamina)
        << ",\"xp10\":" << unsigned(s.experience ? s.experience->totals[10] : 0u)
        << ",\"decision_timer\":" << unsigned(s.control ? s.control->decision_timer : 0u)
        << ",\"facing\":" << unsigned(s.control ? s.control->facing : 0u)
        << ",\"display_parameter\":" << unsigned(s.control ? s.control->display_parameter : 0u)
        << ",\"motion_requested\":" << unsigned(s.control ? s.control->motion_requested : 0u)
        << ",\"script_flags\":" << unsigned(s.current.clock.script_flags)
        << ",\"ball_mode\":" << unsigned(s.current.clock.ball_mode)
        << ",\"movement_region\":" << unsigned(f.movement_region)
        << "}\n";
}

CAPTAIN_LAB_NOINLINE int run_away_area_keeper_batch(const std::string& pack_path) {
    std::unique_ptr<captain::ShotContent> content;
    try {
        content = load_shot_content_unique(pack_path);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        bool blank = true;
        for (const unsigned char ch : line) {
            if (!std::isspace(ch)) { blank = false; break; }
        }
        if (blank) continue;

        std::unique_ptr<captain::PhaseSessionState> decoded_state{};
        std::string pre_session_hex;
        try {
            const auto parsed = JsonParser(line).parse();
            const auto& obj = require_object(parsed, "request");
            const auto ver_it = obj.find("version");
            if (ver_it == obj.end() || require_string(ver_it->second, "version") != "CMJAAK1") {
                throw std::invalid_argument("Expected CMJAAK1 request version");
            }
            const auto input = decode_batch_session(obj, decoded_state, pre_session_hex);
            const auto out = execute_away_area_keeper_request(obj, *input, *content);
            emit_away_area_keeper_success(std::cout, *out);
        } catch (const std::exception& e) {
            emit_batch_error(std::cout, e.what(), decoded_state, pre_session_hex);
        }
    }
    std::cout.flush();
    return 0;
}

struct OpponentKeeperSpecialSeqOutput {
    std::unique_ptr<captain::PhaseSessionState> state{std::make_unique<captain::PhaseSessionState>()};
    std::vector<captain::ControlPresentationRequest> presentation{};
    captain::ClockContinuation clock{captain::ClockContinuation::ready};
    std::optional<captain::BoundaryRestartKind> restart{};
    bool side_music_requested{false};
    unsigned rounds{0};
    std::optional<std::uint8_t> winner{};
};

CAPTAIN_LAB_NOINLINE std::unique_ptr<OpponentKeeperSpecialSeqOutput> execute_okss_session_request(
    const JsonObject& obj, const captain::PhaseSessionState& input, const captain::ShotContent& content) {
    reject_unknown_keys(
        obj, {"version", "op", "session_hex", "ram_hex", "entry_phase", "ram_options",
              "presentation", "after66", "projection", "quarter_wave", "observed_motion", "actor",
              "namespace_id", "action", "pressed"},
        "okss_request");
    const auto op_it = obj.find("op");
    if (op_it == obj.end()) throw std::invalid_argument("Missing op in CMJOKSS1 request");
    const auto& op = require_string(op_it->second, "op");
    const auto pres_opt = parse_optional_presentation(obj);
    std::optional<std::uint8_t> obs_motion{};
    if (const auto it = obj.find("observed_motion");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        obs_motion = require_uint8(it->second, "observed_motion");
    }
    auto out = std::make_unique<OpponentKeeperSpecialSeqOutput>();

    if (op == "opp_choose_attack") {
        auto adv = captain::choose_opponent_area_shot_attack(input, content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "opp_prepare_attack") {
        auto adv = captain::prepare_opponent_area_shot_attack(input, content);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "opp_project_keeper_event") {
        const auto qit = obj.find("quarter_wave");
        if (qit == obj.end()) throw std::invalid_argument("opp_project_keeper_event requires quarter_wave");
        const auto& qarr = require_array(qit->second, "quarter_wave");
        if (qarr.size() != 64u) throw std::invalid_argument("quarter_wave requires 64 ints");
        auto vel = std::make_unique<captain::BallVelocityContent>();
        for (std::size_t i = 0; i < 64u; ++i) vel->quarter_wave[i] = require_uint16(qarr[i], "quarter_wave[i]");
        const auto after66 = parse_optional_presentation(obj, "after66");
        std::optional<captain::OpponentAreaKeeperEventProjection> proj_opt{};
        if (const auto it = obj.find("projection");
            it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
            const auto& arr = require_array(it->second, "projection");
            if (arr.size() != 3u) throw std::invalid_argument("projection requires 3 bytes");
            proj_opt = captain::OpponentAreaKeeperEventProjection{
                require_uint8(arr[0], "projection[0]"),
                require_uint8(arr[1], "projection[1]"),
                require_uint8(arr[2], "projection[2]")};
        }
        auto adv = captain::project_opponent_area_keeper_event(
            input, after66, proj_opt, *vel);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "opp_prepare_deflection") {
        if (!content.capture_clearance) throw std::invalid_argument("Shot pack missing capture_clearance");
        auto res = captain::prepare_opponent_area_shot_deflection(input, *content.capture_clearance, obs_motion);
        *out->state = std::move(res.state);
        out->side_music_requested = res.request_side_music;
    } else if (op == "opp_resolve_deflection_race") {
        auto res = captain::resolve_opponent_area_shot_deflection_race(input, content, obs_motion);
        *out->state = std::move(res.state);
        out->rounds = res.rounds;
        out->winner = res.winner;
        out->side_music_requested = res.request_side_music;
    } else if (op == "opp_ack_timeout") {
        if (!pres_opt) throw std::invalid_argument("opp_ack_timeout requires presentation");
        auto adv = captain::acknowledge_opponent_area_shot_timeout(input, *pres_opt);
        *out->state = std::move(adv.state);
        out->presentation = std::move(adv.presentation);
        out->clock = adv.clock;
    } else if (op == "opp_prepare_control") {
        auto res = captain::prepare_opponent_area_shot_control(input);
        *out->state = std::move(res.state);
        out->presentation = std::move(res.presentation);
    } else if (op == "opp_recover_ball") {
        auto rec = captain::recover_opponent_area_shot_ball(input, content, obs_motion);
        *out->state = std::move(rec.state);
        out->restart = rec.restart;
        out->side_music_requested = rec.side_music_requested;
    } else if (op == "sm_begin") {
        const auto actor = require_uint8(obj.at("actor"), "actor");
        const auto ns = static_cast<captain::SpecialMoveNamespace>(require_uint8(obj.at("namespace_id"), "namespace_id"));
        const auto action = require_uint8(obj.at("action"), "action");
        *out->state = captain::begin_session_special_move_menu(input, actor, ns, action, content);
    } else if (op == "sm_poll") {
        const auto pressed = require_uint8(obj.at("pressed"), "pressed");
        *out->state = captain::poll_session_special_move_menu(input, pressed);
    } else if (op == "sm_inspect") {
        *out->state = captain::inspect_session_special_move_menu(input, content);
    } else if (op == "sm_normalize") {
        *out->state = captain::normalize_session_special_move_attack(input);
    } else {
        throw std::invalid_argument(std::string("Unsupported CMJOKSS1 session op: ") + op);
    }
    return out;
}

CAPTAIN_LAB_NOINLINE bool handle_okss_non_session_op(
    std::string_view op, const JsonObject& obj, const captain::ShotContent& content, std::ostream& out) {
    if (op == "home_keeper_special") {
        if (!content.special_moves) throw std::invalid_argument("Shot pack missing special_moves");
        const auto raw_type = require_uint8(obj.at("raw_type"), "raw_type");
        const auto choice = captain::home_keeper_special_choice(raw_type, *content.special_moves);
        out << "{\"ok\":true,\"eligible\":" << (choice ? "true" : "false") << ",\"action\":";
        if (choice) out << unsigned(choice->action); else out << "null";
        out << ",\"raw_subtype\":";
        if (choice) out << unsigned(choice->raw_subtype); else out << "null";
        out << "}\n";
        return true;
    }
    if (op == "shot_seq_explicit" || op == "shot_seq_action0") {
        const auto& gk_obj = require_object(obj.at("keeper"), "keeper");
        const auto& out_obj = require_object(obj.at("outcome"), "outcome");
        captain::GoalkeeperInput gk{};
        gk.roll.base = require_uint16(gk_obj.at("base"), "keeper.base");
        gk.roll.random_first = require_uint8(gk_obj.at("r1"), "keeper.r1");
        gk.roll.random_second = require_uint8(gk_obj.at("r2"), "keeper.r2");
        gk.roll.range = content.keeper_range;
        gk.roll.offset = content.keeper_offset;
        gk.roll.context = require_uint8(gk_obj.at("context"), "keeper.context");
        gk.roll.defender_slot = require_uint8(gk_obj.at("defender_slot"), "keeper.defender_slot");
        gk.roll.subtype = require_uint8(gk_obj.at("subtype"), "keeper.subtype");
        gk.critical_threshold = require_uint8(gk_obj.at("critical_threshold"), "keeper.critical_threshold");
        gk.stored_timer = require_uint8(gk_obj.at("stored_timer"), "keeper.stored_timer");
        gk.elapsed = require_uint8(gk_obj.at("elapsed"), "keeper.elapsed");
        gk.stored_penalty = require_uint8(gk_obj.at("stored_penalty"), "keeper.stored_penalty");
        gk.thresholds = content.keeper_thresholds;

        captain::ShotOutcomeInput soi{};
        soi.possession_side = require_uint8(out_obj.at("possession_side"), "outcome.possession_side");
        soi.opponent_team = require_uint8(out_obj.at("opponent_team"), "outcome.opponent_team");
        soi.story_state = require_uint8(out_obj.at("story_state"), "outcome.story_state");
        soi.defense_action = require_uint8(out_obj.at("defense_action"), "outcome.defense_action");
        soi.random_first = require_uint8(out_obj.at("r1"), "outcome.r1");
        soi.random_second = require_uint8(out_obj.at("r2"), "outcome.r2");
        soi.timer_selector = require_uint8(out_obj.at("timer_selector"), "outcome.timer_selector");
        soi.keeper_penalty_duration = require_uint8(out_obj.at("penalty_duration"), "outcome.penalty_duration");
        soi.keeper_stun = require_uint8(out_obj.at("stun"), "outcome.stun");
        soi.left_goals = require_uint8(out_obj.at("left_goals"), "outcome.left_goals");
        soi.right_goals = require_uint8(out_obj.at("right_goals"), "outcome.right_goals");
        soi.ball_owner = require_uint8(out_obj.at("ball_owner"), "outcome.ball_owner");
        soi.ball_x = require_uint8(out_obj.at("ball_x"), "outcome.ball_x");
        soi.ball_y = require_uint8(out_obj.at("ball_y"), "outcome.ball_y");
        soi.defenders = require_uint8(out_obj.at("defenders"), "outcome.defenders");
        soi.ball_active = require_uint8(out_obj.at("ball_active"), "outcome.ball_active");
        soi.kickoff = require_uint8(out_obj.at("kickoff"), "outcome.kickoff");
        soi.punch_intervals = content.punch_intervals;

        if (op == "shot_seq_explicit") {
            const auto& e_obj = require_object(obj.at("energy"), "energy");
            const auto& a_obj = require_object(obj.at("action"), "action");
            captain::ShotSequenceInput seq{};
            seq.energy = {
                require_uint16(e_obj.at("stamina"), "energy.stamina"),
                require_uint16(e_obj.at("cost"), "energy.cost"),
                require_uint8(e_obj.at("player_id"), "energy.player_id"),
                require_uint8(e_obj.at("side"), "energy.side"),
                require_uint8(e_obj.at("action"), "energy.action"),
                require_uint8(e_obj.at("subtype"), "energy.subtype"),
                require_bool(e_obj.at("skip_home_side"), "energy.skip_home_side"),
                require_bool(e_obj.at("incoming_carry"), "energy.incoming_carry")};
            seq.action = {
                require_uint8(a_obj.at("base_strength"), "action.base_strength"),
                require_uint8(a_obj.at("r1"), "action.r1"),
                require_uint8(a_obj.at("r2"), "action.r2"),
                false,
                require_uint8(a_obj.at("subtype"), "action.subtype"),
                require_bool(a_obj.at("carry"), "action.carry")};
            seq.keeper = gk;
            seq.outcome = soi;
            const auto res = captain::resolve_explicit_shot(seq);
            out << "{\"ok\":true,\"stamina\":" << res.energy.stamina
                << ",\"weakened\":" << (res.energy.weakened ? "true" : "false")
                << ",\"power\":" << res.action.power
                << ",\"atk_subtype\":" << unsigned(res.action.subtype)
                << ",\"gk_result\":" << unsigned(res.keeper.result_code)
                << ",\"gk_score\":" << unsigned(res.keeper.score)
                << ",\"event\":" << static_cast<unsigned>(res.outcome.event)
                << ",\"left_goals\":" << unsigned(res.outcome.left_goals)
                << ",\"right_goals\":" << unsigned(res.outcome.right_goals)
                << ",\"out_side\":" << unsigned(res.outcome.possession_side)
                << ",\"out_owner\":" << unsigned(res.outcome.ball_owner)
                << ",\"out_timer\":" << unsigned(res.outcome.keeper_timer)
                << ",\"out_penalty\":" << unsigned(res.outcome.keeper_penalty)
                << ",\"out_stun\":" << unsigned(res.outcome.keeper_stun) << "}\n";
            return true;
        }
        captain::Action0ShotContinuationInput a0{};
        a0.action_code = require_uint8(obj.at("action_code"), "action_code");
        a0.field_result_code = require_uint8(obj.at("field_result_code"), "field_result_code");
        a0.post_loop_active_defenders = require_uint8(obj.at("post_loop_active_defenders"), "post_loop_active_defenders");
        a0.field_proximity_carry = require_bool(obj.at("field_proximity_carry"), "field_proximity_carry");
        a0.opposing_keeper_status = require_uint8(obj.at("opposing_keeper_status"), "opposing_keeper_status");
        a0.power_after_contacts = require_uint16(obj.at("power_after_contacts"), "power_after_contacts");
        a0.subtype_after_contacts = require_uint8(obj.at("subtype_after_contacts"), "subtype_after_contacts");
        a0.keeper = gk;
        a0.outcome = soi;
        const auto res = captain::resolve_action0_shot_continuation(a0);
        out << "{\"ok\":true,\"route\":" << static_cast<unsigned>(res.route)
            << ",\"gk_result\":";
        if (res.keeper) out << unsigned(res.keeper->result_code); else out << "null";
        out << ",\"event\":";
        if (res.outcome) out << static_cast<unsigned>(res.outcome->event); else out << "null";
        out << ",\"out_side\":";
        if (res.outcome) out << unsigned(res.outcome->possession_side); else out << "null";
        out << ",\"out_owner\":";
        if (res.outcome) out << unsigned(res.outcome->ball_owner); else out << "null";
        out << "}\n";
        return true;
    }
    if (op == "shot_scene_keeper") {
        captain::ShotSceneOptions opts{};
        opts.side = require_uint8(obj.at("side"), "side");
        opts.keeper_timer = require_uint8(obj.at("keeper_timer"), "keeper_timer");
        opts.keeper_duration = require_uint8(obj.at("keeper_duration"), "keeper_duration");
        opts.keeper_penalty = require_uint8(obj.at("keeper_penalty"), "keeper_penalty");
        opts.keeper_stun = require_uint8(obj.at("keeper_stun"), "keeper_stun");
        const auto& arr = require_array(obj.at("recovery_steps"), "recovery_steps");
        for (const auto& step : arr) opts.recovery_steps.push_back(require_uint8(step, "recovery_steps[]"));
        const auto kstate = captain::resolve_shot_scene_keeper_state(opts);
        out << "{\"ok\":true,\"timer\":" << unsigned(kstate.timer)
            << ",\"penalty_duration\":" << unsigned(kstate.penalty_duration)
            << ",\"penalty\":" << unsigned(kstate.penalty)
            << ",\"stun\":" << unsigned(kstate.stun) << "}\n";
        return true;
    }
    return false;
}

CAPTAIN_LAB_NOINLINE void emit_okss_session_success(
    std::ostream& out, const OpponentKeeperSpecialSeqOutput& res) {
    const auto& s = *res.state;
    emit_common_batch_header(out, s, res.presentation);
    out << ",\"clock\":";
    write_json_string(out, clock_continuation_token(res.clock));
    out << ",\"side_music_requested\":" << (res.side_music_requested ? "true" : "false")
        << ",\"rounds\":" << res.rounds << ",\"winner\":";
    if (res.winner) out << unsigned(*res.winner); else out << "null";
    out << ",\"restart\":";
    if (res.restart) write_json_string(out, restart_kind_token(*res.restart)); else out << "null";
    out << ",\"sm_menu\":";
    if (s.special_move_context && s.special_move_context->menu) {
        const auto& m = *s.special_move_context->menu;
        out << "{\"stage\":" << static_cast<unsigned>(m.stage)
            << ",\"cursor\":" << unsigned(m.chooser.cursor)
            << ",\"uses_chooser\":" << (m.uses_chooser ? "true" : "false")
            << ",\"options\":[";
        for (std::size_t i = 0; i < m.chooser.special_options.size(); ++i) {
            if (i != 0u) out << ',';
            out << unsigned(m.chooser.special_options[i]);
        }
        out << "],\"raw_result\":";
        if (m.chooser.result) out << unsigned(*m.chooser.result); else out << "null";
        out << ",\"selected_raw\":";
        if (m.selected_raw_subtype) out << unsigned(*m.selected_raw_subtype); else out << "null";
        out << ",\"normalized\":";
        if (m.normalized_subtype) out << unsigned(*m.normalized_subtype); else out << "null";
        out << ",\"inspection\":";
        if (m.inspection) {
            out << "{\"raw_cost\":" << m.inspection->raw_cost
                << ",\"effect\":" << unsigned(m.inspection->effect)
                << ",\"flags\":" << unsigned(m.inspection->flags)
                << ",\"affordable\":" << (m.inspection->affordable ? "true" : "false") << '}';
        } else {
            out << "null";
        }
        out << '}';
    } else {
        out << "null";
    }
    out << ",\"move_cost43f\":";
    if (s.special_move_context && s.special_move_context->move_cost43f) out << unsigned(*s.special_move_context->move_cost43f);
    else out << "null";
    out << ",\"prepared_strength32\":";
    if (s.special_move_context && s.special_move_context->prepared_strength32) out << unsigned(*s.special_move_context->prepared_strength32);
    else out << "null";
    out << ",\"cursor622\":";
    if (s.special_move_context && s.special_move_context->cursor622) out << unsigned(*s.special_move_context->cursor622);
    else out << "null";
    out << ",\"move_effect\":" << unsigned(s.action ? s.action->move_effect : 0u)
        << ",\"move_flags\":" << unsigned(s.action ? s.action->move_flags : 0u)
        << ",\"power\":" << unsigned(s.action ? s.action->power : 0u)
        << ",\"ball_trajectory\":";
    if (s.ball_trajectory) {
        out << "{\"x\":" << s.ball_trajectory->x << ",\"y\":" << s.ball_trajectory->y
            << ",\"vx\":" << s.ball_trajectory->vx << ",\"vy\":" << s.ball_trajectory->vy
            << ",\"dir\":" << unsigned(s.ball_trajectory->direction) << '}';
    } else {
        out << "null";
    }
    out << "}\n";
}

CAPTAIN_LAB_NOINLINE int run_opponent_keeper_special_seq_batch(const std::string& pack_path) {
    std::unique_ptr<captain::ShotContent> content;
    try {
        content = load_shot_content_unique(pack_path);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        bool blank = true;
        for (const unsigned char ch : line) {
            if (!std::isspace(ch)) { blank = false; break; }
        }
        if (blank) continue;

        std::unique_ptr<captain::PhaseSessionState> decoded_state{};
        std::string pre_session_hex;
        try {
            const auto parsed = JsonParser(line).parse();
            const auto& obj = require_object(parsed, "request");
            const auto ver_it = obj.find("version");
            if (ver_it == obj.end() || require_string(ver_it->second, "version") != "CMJOKSS1") {
                throw std::invalid_argument("Expected CMJOKSS1 request version");
            }
            const auto op_it = obj.find("op");
            if (op_it == obj.end()) throw std::invalid_argument("Missing op in CMJOKSS1 request");
            const auto& op = require_string(op_it->second, "op");
            if (handle_okss_non_session_op(op, obj, *content, std::cout)) {
                continue;
            }
            const auto input = decode_batch_session(obj, decoded_state, pre_session_hex);
            if (op == "sm_options") {
                const auto actor = require_uint8(obj.at("actor"), "actor");
                const auto ns = static_cast<captain::SpecialMoveNamespace>(require_uint8(obj.at("namespace_id"), "namespace_id"));
                const auto action = require_uint8(obj.at("action"), "action");
                const auto opts = captain::session_special_move_options(*input, actor, ns, action, *content);
                std::cout << "{\"ok\":true,\"options\":[";
                for (std::size_t i = 0; i < opts.size(); ++i) {
                    if (i != 0u) std::cout << ',';
                    std::cout << unsigned(opts[i]);
                }
                std::cout << "]}\n";
                continue;
            }
            const auto out = execute_okss_session_request(obj, *input, *content);
            emit_okss_session_success(std::cout, *out);
        } catch (const std::exception& e) {
            emit_batch_error(std::cout, e.what(), decoded_state, pre_session_hex);
        }
    }
    std::cout.flush();
    return 0;
}

CAPTAIN_LAB_NOINLINE int run_direct_menu_dribble_flight_batch(const std::string& pack_path) {
    std::unique_ptr<captain::ShotContent> content;
    try {
        content = load_shot_content_unique(pack_path);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        bool blank = true;
        for (const unsigned char ch : line) {
            if (!std::isspace(ch)) { blank = false; break; }
        }
        if (blank) continue;

        std::unique_ptr<captain::PhaseSessionState> decoded_state{};
        std::string pre_session_hex;
        try {
            const auto parsed = JsonParser(line).parse();
            const auto& obj = require_object(parsed, "request");
            const auto ver_it = obj.find("version");
            if (ver_it == obj.end() || require_string(ver_it->second, "version") != "CMJDMDF1") {
                throw std::invalid_argument("Expected CMJDMDF1 request version");
            }
            const auto input = decode_batch_session(obj, decoded_state, pre_session_hex);
            const auto out = execute_dmdf_request(obj, *input, *content);
            emit_common_batch_header(std::cout, *out->state, out->presentation);
            std::cout << ",\"confirmed\":" << (out->confirmed ? "true" : "false")
                      << ",\"special_cursor_y\":";
            if (out->special_cursor_y) std::cout << unsigned(*out->special_cursor_y);
            else std::cout << "null";
            std::cout << ",\"clock\":";
            write_json_string(std::cout, clock_continuation_token(out->clock));
            std::cout << ",\"route\":";
            if (out->route) write_json_string(std::cout, general_pass_route_token(*out->route));
            else std::cout << "null";
            std::cout << ",\"move_flags\":" << unsigned(out->state->action ? out->state->action->move_flags : 0u)
                      << ",\"move_effect\":" << unsigned(out->state->action ? out->state->action->move_effect : 0u)
                      << ",\"power\":" << unsigned(out->state->action ? out->state->action->power : 0u)
                      << ",\"ball_variant\":" << unsigned(out->state->recovery ? out->state->recovery->ball_variant : 0u)
                      << ",\"special_cursor622\":";
            if (out->state->special_move_context && out->state->special_move_context->cursor622)
                std::cout << unsigned(*out->state->special_move_context->cursor622);
            else std::cout << "null";
            std::cout << ",\"story_flags448\":";
            if (out->state->special_move_context && out->state->special_move_context->flags448)
                std::cout << unsigned(*out->state->special_move_context->flags448);
            else std::cout << "null";
            std::cout << "}\n";
        } catch (const std::exception& e) {
            emit_batch_error(std::cout, e.what(), decoded_state, pre_session_hex);
        }
    }
    std::cout.flush();
    return 0;
}

CAPTAIN_LAB_NOINLINE void apply_gfw_session_extras(const JsonObject& obj, captain::PhaseSessionState& s) {
    apply_br_ram_setup(obj, s);
    if (const auto it = obj.find("score");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& arr = require_array(it->second, "score");
        if (arr.size() != 3u) throw std::invalid_argument("score requires 3 bytes");
        s.score = captain::MatchScoreContext{
            require_uint8(arr[0], "score[0]"), require_uint8(arr[1], "score[1]"), require_uint8(arr[2], "score[2]")};
    }
    if (const auto it = obj.find("keeper_decision");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& arr = require_array(it->second, "keeper_decision");
        if (arr.size() != 5u) throw std::invalid_argument("keeper_decision requires 5 bytes");
        s.keeper_decision = captain::KeeperDecisionContext{
            require_uint8(arr[0], "kd[0]"), require_uint8(arr[1], "kd[1]"), require_uint8(arr[2], "kd[2]"),
            require_uint8(arr[3], "kd[3]"), require_uint8(arr[4], "kd[4]")};
    }
    if (const auto it = obj.find("restart_options");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& ro = require_object(it->second, "restart_options");
        reject_unknown_keys(ro, {"goal_area", "cursor"}, "restart_options");
        captain::RestartOptionsContext ctx{};
        if (const auto g = ro.find("goal_area"); g != ro.end()) ctx.goal_area = require_bool(g->second, "goal_area");
        if (const auto c = ro.find("cursor"); c != ro.end()) ctx.cursor = require_uint8(c->second, "cursor");
        s.restart_options = ctx;
    }
    if (const auto it = obj.find("shot_flight");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& arr = require_array(it->second, "shot_flight");
        if (arr.size() != 4u) throw std::invalid_argument("shot_flight requires 4 values");
        s.shot_flight = captain::ShotFlightContext{
            require_uint8(arr[0], "sf[0]"), require_uint8(arr[1], "sf[1]"),
            require_uint8(arr[2], "sf[2]"), require_bool(arr[3], "sf[3]")};
    }
    if (const auto it = obj.find("ball_trajectory");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& arr = require_array(it->second, "ball_trajectory");
        if (arr.size() != 6u) throw std::invalid_argument("ball_trajectory requires 6 integers");
        s.ball_trajectory = captain::BallTrajectoryContext{
            require_uint16(arr[0], "bt[0]"), require_uint16(arr[1], "bt[1]"),
            require_uint16(arr[2], "bt[2]"), require_uint16(arr[3], "bt[3]"),
            require_uint8(arr[4], "bt[4]"), require_uint8(arr[5], "bt[5]")};
    }
    if (const auto it = obj.find("shot_progress");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        const auto& arr = require_array(it->second, "shot_progress");
        if (arr.size() != 5u) throw std::invalid_argument("shot_progress requires 5 bytes");
        s.shot_progress = captain::ShotContactProgress{
            require_uint8(arr[0], "sp[0]"), require_uint8(arr[1], "sp[1]"), require_uint8(arr[2], "sp[2]"),
            require_uint8(arr[3], "sp[3]"), require_uint8(arr[4], "sp[4]")};
    }
    if (const auto it = obj.find("special_flags");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        if (!s.scheduling) s.scheduling = captain::SchedulingContext{};
        s.scheduling->special_flags = require_uint8(it->second, "special_flags");
    }
    if (const auto it = obj.find("away_tactic");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        s.current.field.teams[1].defense_tactic = require_uint8(it->second, "away_tactic");
    }
    if (const auto it = obj.find("ball_mode");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        s.current.clock.ball_mode = require_uint8(it->second, "ball_mode");
    }
    if (const auto it = obj.find("motion_requested");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        if (!s.control) s.control = captain::ControlContext{};
        s.control->motion_requested = require_uint8(it->second, "motion_requested");
    }
    if (const auto it = obj.find("facing");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        if (!s.control) s.control = captain::ControlContext{};
        s.control->facing = require_uint8(it->second, "facing");
    }
    if (const auto it = obj.find("area_defender_cursor");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        s.area_defender_cursor = require_uint8(it->second, "area_defender_cursor");
    }
    if (const auto it = obj.find("area_sequence_result");
        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
        s.area_sequence_result = require_uint8(it->second, "area_sequence_result");
    }
}

CAPTAIN_LAB_NOINLINE int run_goal_foul_wall_batch(const std::string& pack_path) {
    std::unique_ptr<captain::ShotContent> content;
    try {
        content = load_shot_content_unique(pack_path);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    if (!content->goal_foul || !content->boundary_foul_wall) {
        std::cerr << "Shot pack missing goal_foul or boundary_foul_wall\n";
        return 1;
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        bool blank = true;
        for (const unsigned char ch : line) {
            if (!std::isspace(ch)) { blank = false; break; }
        }
        if (blank) continue;

        std::unique_ptr<captain::PhaseSessionState> decoded_state{};
        std::string pre_session_hex;
        try {
            const auto parsed = JsonParser(line).parse();
            const auto& obj = require_object(parsed, "request");
            const auto ver_it = obj.find("version");
            if (ver_it == obj.end() || require_string(ver_it->second, "version") != "CMJGFW1") {
                throw std::invalid_argument("Expected CMJGFW1 request version");
            }
            reject_unknown_keys(
                obj, {"version", "op", "session_hex", "ram_hex", "entry_phase", "ram_options",
                      "side", "human_action", "first", "second", "player_id", "player_type",
                      "stamina", "level", "action", "attack_power", "keeper_power",
                      "attack_action", "defense_action", "keeper_timer", "keeper_penalty",
                      "retained_distance", "actor", "wall", "defender_power", "style", "weakened",
                      "baseline", "boundary_restart", "score", "keeper_decision",
                      "restart_options", "shot_flight", "ball_trajectory", "special_flags",
                      "away_tactic", "ball_mode", "motion_requested", "facing",
                      "area_defender_cursor", "area_sequence_result"},
                "gfw_request");
            const auto& op = require_string(obj.at("op"), "op");
            if (op == "choose_goal_foul") {
                const auto res = captain::choose_goal_foul_actions(
                    require_uint8(obj.at("side"), "side"),
                    require_uint8(obj.at("human_action"), "human_action"),
                    require_uint8(obj.at("first"), "first"),
                    require_uint8(obj.at("second"), "second"),
                    *content->goal_foul);
                std::cout << "{\"ok\":true,\"attack\":" << unsigned(res.attack)
                          << ",\"defense\":" << unsigned(res.defense) << "}\n";
            } else if (op == "prepare_goal_foul_attack") {
                const auto stam = require_uint16(obj.at("stamina"), "stamina");
                const captain::FieldPlayerRecord rec{
                    require_uint8(obj.at("player_id"), "player_id"),
                    require_uint8(obj.at("player_type"), "player_type"),
                    static_cast<std::uint8_t>(stam & 255u),
                    static_cast<std::uint8_t>(stam >> 8u),
                    require_uint8(obj.at("level"), "level")};
                const auto res = captain::prepare_goal_foul_attack(
                    rec,
                    require_uint8(obj.at("side"), "side"),
                    require_uint8(obj.at("action"), "action"),
                    require_uint8(obj.at("first"), "first"),
                    require_uint8(obj.at("second"), "second"),
                    content->field_players,
                    content->attack.strength_curve,
                    *content->goal_foul);
                std::cout << "{\"ok\":true,\"effective_type\":" << unsigned(res.profile.effective_type)
                          << ",\"profile_id\":" << unsigned(res.profile.profile_id)
                          << ",\"skill_selector\":" << unsigned(res.preparation.skill_selector)
                          << ",\"skill_index\":" << unsigned(res.preparation.skill_index)
                          << ",\"base_strength\":" << unsigned(res.preparation.base_strength)
                          << ",\"move_effect\":" << unsigned(res.preparation.move_effect)
                          << ",\"stamina_cost\":" << unsigned(res.preparation.stamina_cost)
                          << ",\"energy_stamina\":" << unsigned(res.energy.stamina)
                          << ",\"energy_cost\":" << unsigned(res.energy.cost)
                          << ",\"weakened\":" << (res.energy.weakened ? "true" : "false")
                          << ",\"carry\":" << (res.energy.carry ? "true" : "false")
                          << ",\"move_flags\":" << unsigned(res.move_flags)
                          << ",\"power\":" << unsigned(res.action_power.power)
                          << ",\"subtype\":" << unsigned(res.action_power.subtype) << "}\n";
            } else if (op == "prepare_goal_foul_keeper") {
                const auto stam = require_uint16(obj.at("stamina"), "stamina");
                const captain::FieldPlayerRecord rec{
                    require_uint8(obj.at("player_id"), "player_id"),
                    require_uint8(obj.at("player_type"), "player_type"),
                    static_cast<std::uint8_t>(stam & 255u),
                    static_cast<std::uint8_t>(stam >> 8u),
                    require_uint8(obj.at("level"), "level")};
                const auto res = captain::prepare_goal_foul_keeper(
                    rec,
                    require_uint8(obj.at("side"), "side"),
                    require_uint8(obj.at("action"), "action"),
                    content->goalkeepers,
                    content->attack.strength_curve,
                    *content->goal_foul);
                std::cout << "{\"ok\":true,\"skill_selector\":" << unsigned(res.skill_selector)
                          << ",\"skill_index\":" << unsigned(res.skill_index)
                          << ",\"base_strength\":" << unsigned(res.base_strength)
                          << ",\"move_effect\":" << unsigned(res.move_effect)
                          << ",\"stamina_cost\":" << unsigned(res.stamina_cost) << "}\n";
            } else if (op == "compare_goal_foul") {
                const captain::GoalFoulComparisonInput in{
                    require_uint16(obj.at("attack_power"), "attack_power"),
                    require_uint16(obj.at("keeper_power"), "keeper_power"),
                    require_uint8(obj.at("side"), "side"),
                    require_uint8(obj.at("attack_action"), "attack_action"),
                    require_uint8(obj.at("defense_action"), "defense_action"),
                    require_uint8(obj.at("first"), "first"),
                    require_uint8(obj.at("second"), "second"),
                    require_uint8(obj.at("keeper_timer"), "keeper_timer"),
                    require_uint8(obj.at("keeper_penalty"), "keeper_penalty"),
                    require_uint8(obj.at("retained_distance"), "retained_distance")};
                const auto res = captain::compare_goal_foul(in, *content->goal_foul);
                std::cout << "{\"ok\":true,\"keeper_power\":" << unsigned(res.keeper_power)
                          << ",\"strength\":" << unsigned(res.strength)
                          << ",\"subtype\":" << unsigned(res.subtype)
                          << ",\"score\":" << unsigned(res.score)
                          << ",\"result\":" << unsigned(res.result)
                          << ",\"critical\":" << (res.critical ? "true" : "false") << "}\n";
            } else if (op == "select_foul_wall") {
                const auto def = captain::select_foul_wall_defender(
                    require_uint8(obj.at("side"), "side"),
                    require_uint8(obj.at("first"), "first"));
                std::cout << "{\"ok\":true,\"defender\":" << unsigned(def) << "}\n";
            } else if (op == "prepare_foul_wall") {
                auto parse_rec = [&](std::string_view key) -> captain::FieldPlayerRecord {
                    const auto& arr = require_array(obj.at(std::string(key)), key);
                    if (arr.size() != 4u) throw std::invalid_argument("player record needs 4 fields");
                    const auto stam = require_uint16(arr[2], "stamina");
                    return {require_uint8(arr[0], "id"), require_uint8(arr[1], "type"),
                            static_cast<std::uint8_t>(stam & 255u),
                            static_cast<std::uint8_t>(stam >> 8u),
                            require_uint8(arr[3], "level")};
                };
                const auto res = captain::prepare_foul_wall(
                    parse_rec("actor"),
                    parse_rec("wall"),
                    require_uint8(obj.at("side"), "side"),
                    require_uint8(obj.at("first"), "first"),
                    require_uint8(obj.at("second"), "second"),
                    content->field_players,
                    content->attack,
                    content->defense);
                std::cout << "{\"ok\":true,\"attack_power\":" << unsigned(res.attack.action_power.power)
                          << ",\"attack_subtype\":" << unsigned(res.attack.action_power.subtype)
                          << ",\"attack_stamina\":" << unsigned(res.attack.energy.stamina)
                          << ",\"weakened\":" << (res.attack.energy.weakened ? "true" : "false")
                          << ",\"carry\":" << (res.attack.energy.carry ? "true" : "false")
                          << ",\"defense_skill_index\":" << unsigned(res.defense.skill_index)
                          << ",\"defense_base_strength\":" << unsigned(res.defense.base_strength)
                          << ",\"defense_stamina_cost\":" << unsigned(res.defense.stamina_cost) << "}\n";
            } else if (op == "compare_foul_wall") {
                const captain::FoulWallComparisonInput in{
                    require_uint16(obj.at("attack_power"), "attack_power"),
                    require_uint16(obj.at("defender_power"), "defender_power"),
                    require_uint8(obj.at("side"), "side"),
                    require_uint8(obj.at("first"), "first"),
                    require_uint8(obj.at("second"), "second"),
                    require_uint8(obj.at("style"), "style"),
                    require_bool(obj.at("weakened"), "weakened")};
                const auto res = captain::compare_foul_wall(in, *content->boundary_foul_wall);
                std::cout << "{\"ok\":true,\"defender_power\":" << unsigned(res.defender_power)
                          << ",\"strength\":" << unsigned(res.strength)
                          << ",\"loss\":" << unsigned(res.loss)
                          << ",\"score\":" << unsigned(res.score)
                          << ",\"result_code\":" << unsigned(res.result_code)
                          << ",\"incoming_power\":" << unsigned(res.incoming_power)
                          << ",\"subtype\":" << unsigned(res.subtype)
                          << ",\"special\":" << (res.special ? "true" : "false") << "}\n";
            } else if (op == "prepare_scored_goal" || op == "continue_goal_restart") {
                auto input = decode_batch_session(obj, decoded_state, pre_session_hex, false);
                if (obj.find("ram_hex") != obj.end()) {
                    apply_gfw_session_extras(obj, *input);
                    pre_session_hex = serialize_session_hex(*input);
                    decoded_state = std::make_unique<captain::PhaseSessionState>(*input);
                }
                auto out_state = std::make_unique<captain::PhaseSessionState>();
                if (op == "prepare_scored_goal") {
                    const auto& arr = require_array(obj.at("baseline"), "baseline");
                    if (arr.size() != 3u) throw std::invalid_argument("baseline requires 3 bytes");
                    const captain::MatchScoreContext base_score{
                        require_uint8(arr[0], "baseline[0]"),
                        require_uint8(arr[1], "baseline[1]"),
                        require_uint8(arr[2], "baseline[2]")};
                    *out_state = captain::prepare_session_scored_goal(*input, base_score, *content);
                } else {
                    *out_state = captain::continue_prepared_goal_restart(*input);
                }
                emit_common_batch_header(std::cout, *out_state, {});
                std::cout << ",\"kickoff\":" << unsigned(out_state->score ? out_state->score->kickoff : 0u)
                          << ",\"special_flags\":" << unsigned(out_state->scheduling ? out_state->scheduling->special_flags : 0u)
                          << ",\"away_tactic\":" << unsigned(out_state->current.field.teams[1].defense_tactic)
                          << ",\"xp0\":" << unsigned(out_state->experience ? out_state->experience->totals[0] : 0u)
                          << ",\"cursor624\":";
                if (out_state->boundary_restart && out_state->boundary_restart->cursor624)
                    std::cout << unsigned(*out_state->boundary_restart->cursor624);
                else std::cout << "null";
                std::cout << ",\"scored_goal\":" << ((out_state->boundary_restart && out_state->boundary_restart->scored_goal) ? "true" : "false")
                          << ",\"shot_flight_present\":" << (out_state->shot_flight ? "true" : "false")
                          << ",\"keeper_timer\":" << unsigned(out_state->current.field.keepers[out_state->current.field.side ? 1u : 0u].timer)
                          << ",\"keeper_stun\":" << unsigned(out_state->current.field.keepers[out_state->current.field.side ? 1u : 0u].stun)
                          << ",\"away_stamina_lows\":[";
                for (std::size_t i = 12u; i <= 21u; ++i) {
                    if (i != 12u) std::cout << ',';
                    std::cout << unsigned(out_state->current.field.roster[i].stamina & 255u);
                }
                std::cout << "]}\n";
            } else {
                throw std::invalid_argument(std::string("Unsupported CMJGFW1 op: ") + op);
            }
        } catch (const std::exception& e) {
            emit_batch_error(std::cout, e.what(), decoded_state, pre_session_hex);
        }
    }
    std::cout.flush();
    return 0;
}

captain::DefenderRollInput parse_akp_roll(const JsonObject& obj) {
    reject_unknown_keys(
        obj, {"base", "random_first", "random_second", "range", "offset",
              "weakened", "eligible", "context", "defender_slot", "subtype"},
        "roll");
    return {
        require_uint16(obj.at("base"), "roll.base"),
        require_uint8(obj.at("random_first"), "roll.random_first"),
        require_uint8(obj.at("random_second"), "roll.random_second"),
        require_uint8(obj.at("range"), "roll.range"),
        require_uint8(obj.at("offset"), "roll.offset"),
        require_bool(obj.at("weakened"), "roll.weakened"),
        require_bool(obj.at("eligible"), "roll.eligible"),
        require_uint8(obj.at("context"), "roll.context"),
        require_uint8(obj.at("defender_slot"), "roll.defender_slot"),
        require_uint8(obj.at("subtype"), "roll.subtype")};
}

captain::DefenderContactInput parse_akp_contact_input(const JsonObject& obj) {
    reject_unknown_keys(
        obj, {"incoming_power", "defender_power", "random_first", "random_second",
              "range", "offset", "weakened", "eligible", "context", "defender_slot",
              "subtype", "thresholds"},
        "comparison");
    const auto& tarr = require_array(obj.at("thresholds"), "comparison.thresholds");
    if (tarr.size() != 4u) throw std::invalid_argument("comparison.thresholds requires 4 bytes");
    return {
        require_uint16(obj.at("incoming_power"), "cmp.incoming_power"),
        require_uint16(obj.at("defender_power"), "cmp.defender_power"),
        require_uint8(obj.at("random_first"), "cmp.random_first"),
        require_uint8(obj.at("random_second"), "cmp.random_second"),
        require_uint8(obj.at("range"), "cmp.range"),
        require_uint8(obj.at("offset"), "cmp.offset"),
        require_bool(obj.at("weakened"), "cmp.weakened"),
        require_bool(obj.at("eligible"), "cmp.eligible"),
        require_uint8(obj.at("context"), "cmp.context"),
        require_uint8(obj.at("defender_slot"), "cmp.defender_slot"),
        require_uint8(obj.at("subtype"), "cmp.subtype"),
        {require_uint8(tarr[0], "t0"), require_uint8(tarr[1], "t1"),
         require_uint8(tarr[2], "t2"), require_uint8(tarr[3], "t3")}};
}

std::unique_ptr<captain::PreparedFieldShotInput> parse_akp_prepared_field_shot(const JsonObject& obj) {
    auto in = std::make_unique<captain::PreparedFieldShotInput>();
    const auto& r_arr = require_array(obj.at("roster"), "roster");
    if (r_arr.size() != 22u) throw std::invalid_argument("roster requires 22 entries");
    for (std::size_t i = 0; i < 22u; ++i) {
        const auto& p = require_array(r_arr[i], "roster[i]");
        if (p.size() != 3u) throw std::invalid_argument("roster entry requires [type, level, stamina]");
        in->roster[i] = {require_uint8(p[0], "type"), require_uint8(p[1], "level"), require_uint16(p[2], "stamina")};
    }
    const auto& c_arr = require_array(obj.at("choices"), "choices");
    in->choices.reserve(c_arr.size());
    for (const auto& cv : c_arr) {
        const auto& co = require_object(cv, "choice");
        reject_unknown_keys(co, {"player_id", "action", "situation", "subtype", "comparison"}, "choice");
        in->choices.push_back({
            require_uint8(co.at("player_id"), "c.player_id"),
            require_uint8(co.at("action"), "c.action"),
            require_uint8(co.at("situation"), "c.situation"),
            require_uint8(co.at("subtype"), "c.subtype"),
            parse_akp_contact_input(require_object(co.at("comparison"), "c.comparison"))});
    }
    const auto& ctx = require_object(obj.at("context"), "context");
    reject_unknown_keys(
        ctx, {"side", "attack_action", "attack_subtype", "incoming_power",
              "initial_result_code", "incoming_energy_carry"},
        "context");
    in->context.side = require_uint8(ctx.at("side"), "ctx.side");
    in->context.attack_action = require_uint8(ctx.at("attack_action"), "ctx.attack_action");
    in->context.attack_subtype = require_uint8(ctx.at("attack_subtype"), "ctx.attack_subtype");
    in->context.incoming_power = require_uint16(ctx.at("incoming_power"), "ctx.incoming_power");
    in->context.initial_result_code = require_uint8(ctx.at("initial_result_code"), "ctx.initial_result_code");
    if (const auto it = ctx.find("incoming_energy_carry"); it != ctx.end()) {
        in->context.incoming_energy_carry = require_bool(it->second, "ctx.incoming_energy_carry");
    }
    in->ball_owner = require_uint8(obj.at("ball_owner"), "ball_owner");
    if (const auto rit = obj.find("recovery");
        rit != obj.end() && !std::holds_alternative<std::nullptr_t>(rit->second.data)) {
        const auto& ro = require_object(rit->second, "recovery");
        reject_unknown_keys(
            ro, {"ball_x", "ball_y", "ball_owner", "opposing_player",
                 "random_e2", "random_e3", "ball_update_active", "players"},
            "recovery");
        captain::BallRecoveryInput rec{};
        rec.ball_x = require_uint8(ro.at("ball_x"), "rec.ball_x");
        rec.ball_y = require_uint8(ro.at("ball_y"), "rec.ball_y");
        rec.ball_owner = require_uint8(ro.at("ball_owner"), "rec.ball_owner");
        rec.opposing_player = require_uint8(ro.at("opposing_player"), "rec.opposing_player");
        rec.random_e2 = require_uint8(ro.at("random_e2"), "rec.random_e2");
        if (const auto e3 = ro.find("random_e3"); e3 != ro.end()) rec.random_e3 = require_uint8(e3->second, "rec.e3");
        if (const auto bu = ro.find("ball_update_active"); bu != ro.end()) rec.ball_update_active = require_bool(bu->second, "rec.bu");
        const auto& parr = require_array(ro.at("players"), "rec.players");
        if (parr.size() != 20u) throw std::invalid_argument("recovery.players requires 20 entries");
        for (std::size_t i = 0; i < 20u; ++i) {
            const auto& pv = require_array(parr[i], "rec.players[i]");
            if (pv.size() != 3u) throw std::invalid_argument("recovery.players[i] requires [x, y, unavailable]");
            rec.players[i] = {
                require_uint8(pv[0], "px"), require_uint8(pv[1], "py"), require_bool(pv[2], "unavail")};
        }
        in->recovery = std::move(rec);
    }
    if (const auto cit = obj.find("continuation");
        cit != obj.end() && !std::holds_alternative<std::nullptr_t>(cit->second.data)) {
        const auto& co = require_object(cit->second, "continuation");
        reject_unknown_keys(
            co, {"action_code", "field_result_code", "post_loop_active_defenders",
                 "field_proximity_carry", "opposing_keeper_status",
                 "power_after_contacts", "subtype_after_contacts", "keeper", "outcome"},
            "continuation");
        auto& cont = in->continuation;
        cont.action_code = require_uint8(co.at("action_code"), "cont.action_code");
        cont.field_result_code = require_uint8(co.at("field_result_code"), "cont.field_result_code");
        cont.post_loop_active_defenders = require_uint8(co.at("post_loop_active_defenders"), "cont.post_loop");
        cont.field_proximity_carry = require_bool(co.at("field_proximity_carry"), "cont.prox");
        cont.opposing_keeper_status = require_uint8(co.at("opposing_keeper_status"), "cont.kstat");
        cont.power_after_contacts = require_uint16(co.at("power_after_contacts"), "cont.pw");
        cont.subtype_after_contacts = require_uint8(co.at("subtype_after_contacts"), "cont.sub");
        const auto& ko = require_object(co.at("keeper"), "cont.keeper");
        reject_unknown_keys(
            ko, {"incoming_power", "roll", "critical_threshold", "stored_timer",
                 "elapsed", "stored_penalty", "thresholds"},
            "keeper");
        const auto& kt = require_array(ko.at("thresholds"), "keeper.thresholds");
        if (kt.size() != 4u) throw std::invalid_argument("keeper.thresholds requires 4 bytes");
        cont.keeper = {
            require_uint16(ko.at("incoming_power"), "k.pw"),
            parse_akp_roll(require_object(ko.at("roll"), "k.roll")),
            require_uint8(ko.at("critical_threshold"), "k.crit"),
            require_uint8(ko.at("stored_timer"), "k.timer"),
            require_uint8(ko.at("elapsed"), "k.elapsed"),
            require_uint8(ko.at("stored_penalty"), "k.pen"),
            {require_uint8(kt[0], "kt0"), require_uint8(kt[1], "kt1"),
             require_uint8(kt[2], "kt2"), require_uint8(kt[3], "kt3")}};
        const auto& oo = require_object(co.at("outcome"), "cont.outcome");
        reject_unknown_keys(
            oo, {"comparison_result", "possession_side", "opponent_team", "story_state",
                 "attack_subtype", "defense_action", "random_first", "random_second",
                 "timer_selector", "keeper_timer", "keeper_penalty", "keeper_penalty_duration",
                 "keeper_stun", "left_goals", "right_goals", "ball_owner",
                 "ball_x", "ball_y", "defenders", "ball_active", "kickoff", "punch_intervals"},
            "outcome");
        const auto& pi = require_array(oo.at("punch_intervals"), "outcome.punch_intervals");
        if (pi.size() != 8u) throw std::invalid_argument("punch_intervals requires 8 bytes");
        std::array<std::uint8_t, 8> intervals{};
        for (std::size_t i = 0; i < 8u; ++i) intervals[i] = require_uint8(pi[i], "pi[i]");
        cont.outcome = {
            require_uint8(oo.at("comparison_result"), "o.cr"),
            require_uint8(oo.at("possession_side"), "o.side"),
            require_uint8(oo.at("opponent_team"), "o.opp"),
            require_uint8(oo.at("story_state"), "o.st"),
            require_uint8(oo.at("attack_subtype"), "o.asub"),
            require_uint8(oo.at("defense_action"), "o.dact"),
            require_uint8(oo.at("random_first"), "o.r1"),
            require_uint8(oo.at("random_second"), "o.r2"),
            require_uint8(oo.at("timer_selector"), "o.tsel"),
            require_uint8(oo.at("keeper_timer"), "o.kt"),
            require_uint8(oo.at("keeper_penalty"), "o.kp"),
            require_uint8(oo.at("keeper_penalty_duration"), "o.kpd"),
            require_uint8(oo.at("keeper_stun"), "o.ks"),
            require_uint8(oo.at("left_goals"), "o.lg"),
            require_uint8(oo.at("right_goals"), "o.rg"),
            require_uint8(oo.at("ball_owner"), "o.bo"),
            require_uint8(oo.at("ball_x"), "o.bx"),
            require_uint8(oo.at("ball_y"), "o.by"),
            require_uint8(oo.at("defenders"), "o.def"),
            require_uint8(oo.at("ball_active"), "o.act"),
            require_uint8(oo.at("kickoff"), "o.ko"),
            intervals};
    }
    return in;
}

CAPTAIN_LAB_NOINLINE void emit_prepared_field_shot_result(
    std::ostream& out, const captain::PreparedFieldShotResult& res) {
    out << "{\"ok\":true,\"field_result_code\":" << unsigned(res.field.result_code)
        << ",\"remaining_power\":" << unsigned(res.field.remaining_power)
        << ",\"stopped\":" << (res.field.stopped ? "true" : "false")
        << ",\"contacts_count\":" << res.field.contacts.size()
        << ",\"outcome_route\":" << static_cast<unsigned>(res.field_outcome.route)
        << ",\"outcome_side\":" << unsigned(res.field_outcome.possession_side)
        << ",\"outcome_owner\":" << unsigned(res.field_outcome.ball_owner)
        << ",\"roster_stamina\":[";
    for (std::size_t i = 0; i < 22u; ++i) {
        if (i != 0u) out << ',';
        out << unsigned(res.field.roster[i].stamina);
    }
    out << "],\"recovery\":";
    if (res.field_outcome.recovery) {
        const auto& r = *res.field_outcome.recovery;
        out << "{\"ball_x\":" << unsigned(r.ball_x)
            << ",\"ball_y\":" << unsigned(r.ball_y)
            << ",\"ball_owner\":" << unsigned(r.ball_owner)
            << ",\"possession_side\":" << unsigned(r.possession_side)
            << ",\"attack_subtype\":" << unsigned(r.attack_subtype) << '}';
    } else {
        out << "null";
    }
    out << ",\"continuation\":";
    if (res.continuation) {
        const auto& c = *res.continuation;
        out << "{\"route\":" << static_cast<unsigned>(c.route) << ",\"keeper\":";
        if (c.keeper) {
            out << "{\"base\":" << unsigned(c.keeper->base)
                << ",\"strength\":" << unsigned(c.keeper->strength)
                << ",\"ratio\":" << unsigned(c.keeper->ratio)
                << ",\"state_adjustment\":" << unsigned(c.keeper->state_adjustment)
                << ",\"score\":" << unsigned(c.keeper->score)
                << ",\"result_code\":" << unsigned(c.keeper->result_code)
                << ",\"subtype\":" << unsigned(c.keeper->subtype)
                << ",\"special\":" << (c.keeper->special ? "true" : "false") << '}';
        } else {
            out << "null";
        }
        out << ",\"outcome\":";
        if (c.outcome) {
            const auto& o = *c.outcome;
            out << "{\"event\":" << static_cast<unsigned>(o.event)
                << ",\"result_code\":" << unsigned(o.result_code)
                << ",\"possession_side\":" << unsigned(o.possession_side)
                << ",\"ball_owner\":" << unsigned(o.ball_owner)
                << ",\"left_goals\":" << unsigned(o.left_goals)
                << ",\"right_goals\":" << unsigned(o.right_goals)
                << ",\"keeper_timer\":" << unsigned(o.keeper_timer)
                << ",\"keeper_penalty\":" << unsigned(o.keeper_penalty)
                << ",\"keeper_penalty_duration\":" << unsigned(o.keeper_penalty_duration)
                << ",\"keeper_stun\":" << unsigned(o.keeper_stun)
                << ",\"ball_x\":" << unsigned(o.ball_x)
                << ",\"ball_y\":" << unsigned(o.ball_y)
                << ",\"defenders\":" << unsigned(o.defenders)
                << ",\"ball_active\":" << unsigned(o.ball_active)
                << ",\"kickoff\":" << unsigned(o.kickoff) << '}';
        } else {
            out << "null";
        }
        out << '}';
    } else {
        out << "null";
    }
    out << "}\n";
}

CAPTAIN_LAB_NOINLINE int run_approach_keeper_prepared_batch(const std::string& pack_path) {
    std::unique_ptr<captain::ShotContent> content;
    try {
        content = load_shot_content_unique(pack_path);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    if (!content->approach || !content->experience) {
        std::cerr << "Shot pack missing approach or experience\n";
        return 1;
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        bool blank = true;
        for (const unsigned char ch : line) {
            if (!std::isspace(ch)) { blank = false; break; }
        }
        if (blank) continue;

        std::unique_ptr<captain::PhaseSessionState> decoded_state{};
        std::string pre_session_hex;
        try {
            const auto parsed = JsonParser(line).parse();
            const auto& obj = require_object(parsed, "request");
            const auto ver_it = obj.find("version");
            if (ver_it == obj.end() || require_string(ver_it->second, "version") != "CMJAKP1") {
                throw std::invalid_argument("Expected CMJAKP1 request version");
            }
            reject_unknown_keys(
                obj, {"version", "op", "session_hex", "ram_hex", "entry_phase", "ram_options",
                      "boundary_restart", "score", "keeper_decision", "restart_options",
                      "shot_flight", "ball_trajectory", "shot_progress", "special_flags",
                      "away_tactic", "ball_mode", "motion_requested", "facing",
                      "area_defender_cursor", "area_sequence_result",
                      "elapsed", "clock_remaining", "inner_distance_next", "home_keeper_y",
                      "roster", "choices", "context", "ball_owner", "recovery", "continuation"},
                "akp_request");
            const auto& op = require_string(obj.at("op"), "op");
            if (op == "prepare_approach") {
                auto input = decode_batch_session(obj, decoded_state, pre_session_hex, false);
                if (obj.find("ram_hex") != obj.end()) {
                    apply_gfw_session_extras(obj, *input);
                    if (const auto it = obj.find("elapsed"); it != obj.end()) {
                        input->current.field.elapsed = require_uint8(it->second, "elapsed");
                    }
                    if (const auto it = obj.find("clock_remaining"); it != obj.end()) {
                        input->current.clock.remaining = require_uint16(it->second, "clock_remaining");
                    }
                    pre_session_hex = serialize_session_hex(*input);
                    decoded_state = std::make_unique<captain::PhaseSessionState>(*input);
                }
                auto approach_cfg = *content->approach;
                if (const auto it = obj.find("inner_distance_next");
                    it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
                    approach_cfg.inner_distance_next = require_uint8(it->second, "inner_distance_next");
                }
                const auto res = std::make_unique<captain::SessionApproachResult>(
                    captain::prepare_session_shot_approach(*input, approach_cfg));
                emit_common_batch_header(std::cout, res->state, {});
                std::cout << ",\"distance\":" << unsigned(res->approach.distance_adjustment)
                          << ",\"destination\":" << unsigned(res->approach.destination_cell)
                          << ",\"loose_ball\":" << (res->approach.loose_ball ? "true" : "false")
                          << ",\"target_x\":" << unsigned(res->approach.target_x)
                          << ",\"target_y\":" << unsigned(res->approach.target_y)
                          << ",\"random_first\":" << unsigned(res->approach.random_first)
                          << ",\"physical_distance62b\":";
                if (res->state.physical_ball_distance62b) std::cout << unsigned(*res->state.physical_ball_distance62b);
                else std::cout << "null";
                std::cout << ",\"hdc_present\":" << (res->state.human_defense_choices ? "true" : "false")
                          << ",\"retained_counter61a\":";
                if (res->state.special_move_context && res->state.special_move_context->retained_area_counter61a)
                    std::cout << unsigned(*res->state.special_move_context->retained_area_counter61a);
                else std::cout << "null";
                std::cout << "}\n";
            } else if (op == "resolve_keeper_save") {
                auto input = decode_batch_session(obj, decoded_state, pre_session_hex, false);
                if (obj.find("ram_hex") != obj.end()) {
                    apply_gfw_session_extras(obj, *input);
                    pre_session_hex = serialize_session_hex(*input);
                    decoded_state = std::make_unique<captain::PhaseSessionState>(*input);
                }
                const auto res = std::make_unique<captain::KeeperSaveResult>(
                    captain::resolve_session_keeper_save(*input, *content));
                const std::size_t kidx = input->current.field.side == 0u ? 1u : 0u;
                const auto& kp = res->state.current.field.keepers[kidx];
                emit_common_batch_header(std::cout, res->state, {});
                std::cout << ",\"event\":" << static_cast<unsigned>(res->event)
                          << ",\"xp_award\":" << unsigned(res->reward.award)
                          << ",\"xp_slot\":";
                if (res->reward.slot) std::cout << unsigned(*res->reward.slot); else std::cout << "null";
                std::cout << ",\"keeper_xp_total\":" << unsigned(res->state.experience ? res->state.experience->totals[res->reward.slot.value_or(0)] : 0u)
                          << ",\"sound\":" << (res->request_possession_sound ? "true" : "false")
                          << ",\"keeper_timer\":" << unsigned(kp.timer)
                          << ",\"keeper_penalty\":" << unsigned(kp.penalty)
                          << ",\"keeper_penalty_duration\":" << unsigned(kp.penalty_duration)
                          << ",\"keeper_stun\":" << unsigned(kp.stun) << "}\n";
            } else if (op == "caught_home_control") {
                auto input = decode_batch_session(obj, decoded_state, pre_session_hex, false);
                if (obj.find("ram_hex") != obj.end()) {
                    apply_gfw_session_extras(obj, *input);
                    pre_session_hex = serialize_session_hex(*input);
                    decoded_state = std::make_unique<captain::PhaseSessionState>(*input);
                }
                const auto out = std::make_unique<captain::PhaseSessionState>(
                    captain::prepare_caught_home_keeper_control(
                        *input, require_uint8(obj.at("home_keeper_y"), "home_keeper_y")));
                emit_common_batch_header(std::cout, *out, {});
                std::cout << ",\"decision_timer\":" << unsigned(out->control ? out->control->decision_timer : 0u)
                          << ",\"facing\":" << unsigned(out->control ? out->control->facing : 0u)
                          << ",\"script_flags\":" << unsigned(out->current.clock.script_flags)
                          << ",\"ball_mode\":" << unsigned(out->current.clock.ball_mode)
                          << ",\"movement_region\":" << unsigned(out->current.field.movement_region)
                          << ",\"xp10\":" << unsigned(out->experience ? out->experience->totals[10] : 0u) << "}\n";
            } else if (op == "prepared_field_handoff" || op == "prepared_field_shot") {
                const auto in = parse_akp_prepared_field_shot(obj);
                const auto res = std::make_unique<captain::PreparedFieldShotResult>(
                    op == "prepared_field_handoff"
                        ? captain::resolve_prepared_field_handoff(*in, content->field_players, content->defense)
                        : captain::resolve_prepared_field_shot(*in, content->field_players, content->defense));
                emit_prepared_field_shot_result(std::cout, *res);
            } else {
                throw std::invalid_argument(std::string("Unsupported CMJAKP1 op: ") + op);
            }
        } catch (const std::exception& e) {
            emit_batch_error(std::cout, e.what(), decoded_state, pre_session_hex);
        }
    }
    std::cout.flush();
    return 0;
}

CAPTAIN_LAB_NOINLINE std::unique_ptr<captain::ClassicFixtureRosterState> decode_fixture_roster_ram(
    const std::string& hex_str, bool reserves_known) {
    const auto raw = decode_hex(hex_str, "ram_hex");
    if (raw.size() != 2048u) {
        throw std::invalid_argument("ram_hex must decode to 2048 bytes");
    }
    auto word = [&](std::size_t a) -> std::uint16_t {
        return static_cast<std::uint16_t>(unsigned(raw[a]) | (unsigned(raw[a + 1u]) << 8u));
    };
    auto out = std::make_unique<captain::ClassicFixtureRosterState>();
    auto& f = out->field;
    f.side = raw[0x5fb];
    f.ball_owner = raw[0x441];
    f.ball_x = raw[0x635];
    f.ball_y = raw[0x637];
    f.ball_cell = raw[0x5fe];
    f.elapsed = raw[0x5ff];
    f.random_first = raw[0xe2];
    f.random_second = raw[0xe3];
    f.selected_defenders = raw[0x600];
    f.movement_region = raw[0x62a];
    f.teams = {{{raw[0x2c], raw[0x2d]}, {raw[0x2e], raw[0x2f]}}};
    for (std::size_t id = 0; id < 22u; ++id) {
        const std::size_t at = 0x300u + 12u * id;
        f.roster[id] = {raw[at], raw[at + 3u], word(at + 1u)};
        if (id == 0u || id == 11u) {
            f.keepers[id == 0u ? 0u : 1u] = {raw[at + 5u], raw[at + 6u], raw[at + 7u], raw[at + 10u]};
        } else {
            f.motion[captain::field_motion_index(static_cast<std::uint8_t>(id))] = {
                word(at + 5u), word(at + 7u), raw[at + 9u], raw[at + 10u]};
        }
    }
    if (reserves_known) {
        out->reserves = std::array<captain::FieldPlayerState, 10>{};
        for (std::size_t i = 0; i < 10u; ++i) {
            const std::size_t at = 0x408u + 4u * i;
            out->reserves->at(i) = {raw[at], raw[at + 3u], word(at + 1u)};
        }
    }
    out->experience.campaign = raw[0x2a];
    out->experience.opponent_stage = raw[0x26];
    for (std::size_t i = 0; i < 11u; ++i) {
        out->experience.totals[i] = word(0x454u + 2u * i);
    }
    out->game_mode = raw[0x446];
    return out;
}

CAPTAIN_LAB_NOINLINE void emit_fixture_roster_state(
    std::ostream& out, const captain::ClassicFixtureRosterState& st) {
    out << "{\"ok\":true,\"campaign\":" << unsigned(st.experience.campaign)
        << ",\"opponent_stage\":" << unsigned(st.experience.opponent_stage)
        << ",\"game_mode\":" << unsigned(st.game_mode)
        << ",\"teams\":[[" << unsigned(st.field.teams[0].formation) << ',' << unsigned(st.field.teams[0].defense_tactic)
        << "],[" << unsigned(st.field.teams[1].formation) << ',' << unsigned(st.field.teams[1].defense_tactic)
        << "]],\"roster\":[";
    for (std::size_t i = 0; i < 22u; ++i) {
        if (i != 0u) out << ',';
        out << '[' << unsigned(st.field.roster[i].type) << ',' << unsigned(st.field.roster[i].level)
            << ',' << unsigned(st.field.roster[i].stamina) << ']';
    }
    out << "],\"reserves\":";
    if (st.reserves) {
        out << '[';
        for (std::size_t i = 0; i < 10u; ++i) {
            if (i != 0u) out << ',';
            out << '[' << unsigned(st.reserves->at(i).type) << ',' << unsigned(st.reserves->at(i).level)
                << ',' << unsigned(st.reserves->at(i).stamina) << ']';
        }
        out << ']';
    } else {
        out << "null";
    }
    out << ",\"changed_types\":[";
    for (std::size_t i = 0; i < st.changed_types.size(); ++i) {
        if (i != 0u) out << ',';
        out << unsigned(st.changed_types[i]);
    }
    out << "]}\n";
}

CAPTAIN_LAB_NOINLINE int run_campaign_roster_fixture_batch(const std::string& pack_path) {
    std::unique_ptr<captain::ShotContent> content;
    try {
        content = load_shot_content_unique(pack_path);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    if (!content->experience || !content->classic_progression || !content->classic_fixtures || !content->world_step) {
        std::cerr << "Shot pack missing progression/fixtures/experience/world_step\n";
        return 1;
    }
    std::string line;
    auto selected = std::make_unique<captain::ShotContent>();
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        bool blank = true;
        for (const unsigned char ch : line) {
            if (!std::isspace(ch)) { blank = false; break; }
        }
        if (blank) continue;

        try {
            const auto parsed = JsonParser(line).parse();
            const auto& obj = require_object(parsed, "request");
            const auto ver_it = obj.find("version");
            if (ver_it == obj.end() || require_string(ver_it->second, "version") != "CMJCRFP1") {
                throw std::invalid_argument("Expected CMJCRFP1 request version");
            }
            reject_unknown_keys(
                obj, {"version", "op", "campaign", "opponent_stage", "totals", "result",
                      "new_stage", "source_slots", "players", "actual_alias468",
                      "ram_hex", "reserves_known", "actual_highestE4", "observed44d",
                      "selected_stage"},
                "crfp_request");
            const auto& op = require_string(obj.at("op"), "op");
            if (op == "award_campaign_xp") {
                captain::ExperienceState xp{};
                xp.campaign = require_uint8(obj.at("campaign"), "campaign");
                xp.opponent_stage = require_uint8(obj.at("opponent_stage"), "opponent_stage");
                const auto& tarr = require_array(obj.at("totals"), "totals");
                if (tarr.size() != 11u) throw std::invalid_argument("totals requires 11 words");
                for (std::size_t i = 0; i < 11u; ++i) xp.totals[i] = require_uint16(tarr[i], "totals[i]");
                const auto& rstr = require_string(obj.at("result"), "result");
                const auto res_enum = (rstr == "win") ? captain::ClassicOriginalCampaignResult::win
                    : (rstr == "loss") ? captain::ClassicOriginalCampaignResult::loss
                    : static_cast<captain::ClassicOriginalCampaignResult>(255u);
                const auto out = captain::award_classic_original_campaign_experience(xp, res_enum, *content->experience);
                std::cout << "{\"ok\":true,\"campaign\":" << unsigned(out.campaign)
                          << ",\"opponent_stage\":" << unsigned(out.opponent_stage) << ",\"totals\":[";
                for (std::size_t i = 0; i < 11u; ++i) {
                    if (i != 0u) std::cout << ',';
                    std::cout << unsigned(out.totals[i]);
                }
                std::cout << "]}\n";
            } else if (op == "remap_campaign_xp") {
                std::array<std::uint16_t, 11> totals{};
                const auto& tarr = require_array(obj.at("totals"), "totals");
                if (tarr.size() != 11u) throw std::invalid_argument("totals requires 11 words");
                for (std::size_t i = 0; i < 11u; ++i) totals[i] = require_uint16(tarr[i], "totals[i]");
                auto remap_cfg = content->classic_progression->xp_remaps;
                if (const auto it = obj.find("source_slots");
                    it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
                    const auto& rows = require_array(it->second, "source_slots");
                    if (rows.size() != 3u) throw std::invalid_argument("source_slots requires 3 rows");
                    for (std::size_t r = 0; r < 3u; ++r) {
                        const auto& row = require_array(rows[r], "source_slots[r]");
                        if (row.size() != 10u) throw std::invalid_argument("source_slots row requires 10 slots");
                        for (std::size_t c = 0; c < 10u; ++c) remap_cfg.source_slots[r][c] = require_uint8(row[c], "slot");
                    }
                }
                const auto out = captain::remap_classic_original_campaign_experience(
                    totals, require_uint8(obj.at("new_stage"), "new_stage"), remap_cfg);
                std::cout << "{\"ok\":true,\"totals\":[";
                for (std::size_t i = 0; i < 11u; ++i) {
                    if (i != 0u) std::cout << ',';
                    std::cout << unsigned(out[i]);
                }
                std::cout << "]}\n";
            } else if (op == "apply_roster_levels") {
                captain::ClassicOriginalLevelPlayers players{};
                const auto& parr = require_array(obj.at("players"), "players");
                if (parr.size() != 21u) throw std::invalid_argument("players requires 21 entries");
                for (std::size_t i = 0; i < 21u; ++i) {
                    const auto& entry = require_array(parr[i], "players[i]");
                    if (entry.size() != 2u) throw std::invalid_argument("player requires [type, level]");
                    players[i] = {require_uint8(entry[0], "type"), require_uint8(entry[1], "level")};
                }
                captain::ExperienceState xp{};
                xp.campaign = require_uint8(obj.at("campaign"), "campaign");
                xp.opponent_stage = require_uint8(obj.at("opponent_stage"), "opponent_stage");
                const auto& tarr = require_array(obj.at("totals"), "totals");
                if (tarr.size() != 11u) throw std::invalid_argument("totals requires 11 words");
                for (std::size_t i = 0; i < 11u; ++i) xp.totals[i] = require_uint16(tarr[i], "totals[i]");
                std::optional<std::uint16_t> alias{};
                if (const auto it = obj.find("actual_alias468");
                    it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
                    alias = require_uint16(it->second, "actual_alias468");
                }
                const auto out = captain::apply_classic_original_roster_levels(
                    players, xp, *content->experience, content->classic_progression->levels, alias);
                std::cout << "{\"ok\":true,\"levels\":[";
                for (std::size_t i = 0; i < 21u; ++i) {
                    if (i != 0u) std::cout << ',';
                    std::cout << unsigned(out.players[i].level);
                }
                std::cout << "],\"changed_types\":[";
                for (std::size_t i = 0; i < out.changed_types.size(); ++i) {
                    if (i != 0u) std::cout << ',';
                    std::cout << unsigned(out.changed_types[i]);
                }
                std::cout << "]}\n";
            } else if (op == "setup_fixture_roster" || op == "apply_fixture_levels" || op == "restore_fixture_stamina") {
                const bool reserves_known = require_bool(obj.at("reserves_known"), "reserves_known");
                const auto input = decode_fixture_roster_ram(
                    require_string(obj.at("ram_hex"), "ram_hex"), reserves_known);
                const std::uint8_t stage = (obj.find("selected_stage") != obj.end())
                    ? require_uint8(obj.at("selected_stage"), "selected_stage")
                    : input->experience.opponent_stage;
                *selected = captain::select_classic_fixture_content(*content, stage);
                std::unique_ptr<captain::ClassicFixtureRosterState> out;
                if (op == "setup_fixture_roster") {
                    std::optional<std::uint8_t> e4{};
                    if (const auto it = obj.find("actual_highestE4");
                        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
                        e4 = require_uint8(it->second, "actual_highestE4");
                    }
                    out = std::make_unique<captain::ClassicFixtureRosterState>(
                        captain::setup_classic_original_fixture_roster(*input, *selected, e4));
                } else if (op == "apply_fixture_levels") {
                    out = std::make_unique<captain::ClassicFixtureRosterState>(
                        captain::apply_classic_original_fixture_levels(*input, *selected));
                } else {
                    std::optional<std::uint8_t> obs44d{};
                    if (const auto it = obj.find("observed44d");
                        it != obj.end() && !std::holds_alternative<std::nullptr_t>(it->second.data)) {
                        obs44d = require_uint8(it->second, "observed44d");
                    }
                    out = std::make_unique<captain::ClassicFixtureRosterState>(
                        captain::restore_classic_original_fixture_stamina(*input, *selected, obs44d));
                }
                emit_fixture_roster_state(std::cout, *out);
            } else {
                throw std::invalid_argument(std::string("Unsupported CMJCRFP1 op: ") + op);
            }
        } catch (const std::exception& e) {
            std::cout << "{\"ok\":false,\"error\":";
            write_json_string(std::cout, e.what());
            std::cout << "}\n";
        }
    }
    std::cout.flush();
    return 0;
}

CAPTAIN_LAB_NOINLINE void exec_main_file_ops(
    captain::PhaseSessionState& state,
    const captain::ShotContent& content,
    const std::optional<std::string>& area_action4_restart_table,
    const std::optional<std::string>& area_action4_restart_field,
    const std::optional<std::string>& sampled_result4_formation_file,
    const std::optional<std::string>& observed_pass_movement_file,
    unsigned observed_pass_movement_index,
    const std::optional<std::string>& ordinary_pass_distance_file,
    const std::optional<std::string>& player2_opponent_pass_distance_file) {
    if (area_action4_restart_table) {
        std::ifstream table(*area_action4_restart_table, std::ios::binary);
        if (!table) throw std::invalid_argument("Cannot open private restart formation table");
        auto formation = std::make_unique<captain::AreaAction4RestartFormationContent>();
        for (auto& cell : formation->cells) {
            const auto value = table.get();
            if (value == std::char_traits<char>::eof()) throw std::invalid_argument("Truncated restart formation table");
            cell = static_cast<std::uint8_t>(value);
        }
        const auto owner = table.get();
        if (owner == std::char_traits<char>::eof() || table.peek() != std::char_traits<char>::eof())
            throw std::invalid_argument("Invalid restart formation table length");
        formation->owner_cell = static_cast<std::uint8_t>(owner);
        state = captain::compute_session_area_action4_restart_formation(state, *formation);
    }
    if (area_action4_restart_field) {
        std::ifstream captured(*area_action4_restart_field, std::ios::binary);
        if (!captured) throw std::invalid_argument("Cannot open captured restart field");
        state = captain::acknowledge_session_area_action4_restart_formation(state, captain::load_field_state(captured));
    }
    if (sampled_result4_formation_file) {
        std::ifstream captured(*sampled_result4_formation_file, std::ios::binary);
        if (!captured) throw std::invalid_argument("Cannot open captured result4 formation");
        state = captain::acknowledge_session_sampled_keeper_result4_formation(state, captain::load_field_state(captured));
    }
    if (observed_pass_movement_file) {
        if (!content.movement) throw std::invalid_argument("Missing field movement content");
        std::ifstream input(*observed_pass_movement_file);
        if (!input) throw std::invalid_argument("Unable to open observed pass movement events");
        const auto events = captain::load_observed_nmi_events(input);
        const auto moved = captain::advance_observed_pass_field_movement(
            state, content.field_players, *content.movement,
            static_cast<std::uint8_t>(observed_pass_movement_index), events);
        state = moved.state;
        std::cout << "Observed field movement | final random index " << unsigned(moved.random_index)
                  << "; captured events supplied, no frame/audio/presentation emulation.\n";
    }
    if (ordinary_pass_distance_file) {
        std::ifstream input(*ordinary_pass_distance_file, std::ios::binary);
        if (!input) throw std::invalid_argument("Unable to open pass distance table");
        state = captain::resolve_ordinary_pass_flight_target(state, captain::read_pass_distance_content(input));
    }
    if (player2_opponent_pass_distance_file) {
        std::ifstream input(*player2_opponent_pass_distance_file, std::ios::binary);
        if (!input) throw std::invalid_argument("Unable to open private pass distance table");
        state = captain::resolve_player2_opponent_pass_target(state, captain::read_pass_distance_content(input));
    }
}

CAPTAIN_LAB_NOINLINE void exec_main_recovery_and_travel(
    captain::PhaseSessionState& state,
    const captain::ShotContent& content,
    bool run_area_pass_recover,
    bool run_area_pass_capture,
    const std::optional<unsigned>& profiled_control_travel_input) {
    if (run_area_pass_recover) {
        if (!content.movement) throw std::invalid_argument("Blocked pass recovery needs movement content");
        const auto recovered = captain::advance_session_area_pass_blocked_recovery(
            state, content.field_players, *content.movement);
        state = recovered.state;
        std::cout << "Possession sound request " << recovered.request_possession_sound << '\n';
    }
    if (run_area_pass_capture) {
        const auto captured = captain::capture_area_pass_defender(state);
        state = captured.state;
        std::cout << "Possession sound request " << captured.request_possession_sound << '\n';
    }
    if (profiled_control_travel_input) {
        const auto held = static_cast<std::uint8_t>(*profiled_control_travel_input);
        if (state.current.field.side == 0 && !(held & 15u)) {
            state = captain::advance_session_control_travel(state, 0, held);
            std::cout << "Control travel unchanged; no speed loaded.\n";
        } else {
            if (!content.movement || !content.control_movement)
                throw std::invalid_argument("Profiled control travel requires private movement content");
            const auto result = captain::advance_profiled_session_control_travel(
                state, held, content.field_players, *content.movement, *content.control_movement);
            state = result.state;
            std::cout << "Advanced control travel | loaded speed " << *result.loaded_speed
                      << "; no frame, random, audio or presentation work performed.\n";
        }
    }
}

CAPTAIN_LAB_NOINLINE int run_interactive_session(captain::PhaseSessionState& state, const captain::ShotContent& content) {
        std::cout << "Commands: state, contact/rewarded-contact CODE DEFENDER ACTION SUBTYPE, resume, recover, continue-recovery, setup-control, poll-control HELD PRESSED, advance-control, resume-control-time, advance-world HELD PRESSED, advance-world-file FILE, open-action-menu, menu-input PRESSED, prepare-basic-shot, shot-defenders-file FILE, step-shot-defense ACTION SUBTYPE RANDOM1 RANDOM2, resume-shot-clock, dispatch-shot ELAPSED, resolve-shot-result, recover-selected-file FILE, continue-selected-recovery, prepare-clearance-file FILE, clearance-race-file FILE, continue-clearance, begin-ball-flight FILE LOWX LOWY, continue-flight-arrival, recover-shot-loose, prepare-kickoff-formation FILE SIDE, continue-prepared-goal-restart, prepare-scored-goal LEFT RIGHT KICKOFF, resolve-keeper-save, recover-keeper-punch, poll-keeper-area-special PRESSED, open-keeper-area-special, inspect-keeper-area-defense, prepare-keeper-area-defense, poll-keeper-area-defense PRESSED, open-keeper-area-defense, begin-keeper-area-defense BLINK, open-prepared-keeper-area-menu FACING, prepare-keeper-area, prepare-keeper-entry, resolve-prepared-keeper ACTION SUBTYPE OPPONENT_TEAM, resolve-stunned-keeper T0 T1, resolve-ball-cell, advance-ball-cell, prepare-shot-approach, continue-unopposed-attack ACTION, continue-prepared-attack, resume-attack-clock, dispatch-area-result, recover-area-result, route-selected-restart, open-prepared-restart-options, restart-options-input HELD PRESSED, advance N, save NEW.cmjsession, quit\n";
        std::cout << "Area flight: begin-area-flight FILE LX LY DIST FACING MOTION VXLO VXHI VYLO VYHI; advance-area-ball-cell; resolve-area-ball-cell; continue-area-already-arrived; ack-area-pass-defender; prepare-area-pass-defender COSTLO COSTHI; compare-area-pass-defender FILE POWERLO POWERHI CONTEXT; begin-area-action4-encounters; continue-area-action4-control; prepare-area-action4-control\n"
                     "Area actions: continue-area-action4 FACING MOTION; continue-area-action6 FILE FACING MOTION; continue-area-pass-received; prepare-area-pass-keeper\n";
        std::string line;
        while (std::cout << "> " && std::getline(std::cin, line)) {
            try {
                std::istringstream input(line);
                std::string command, value, extra;
                if (!(input >> command)) continue;
                if (command == "state" || command == "quit" || command == "resume" || command == "dispatch-area-result" || command == "recover-area-result" ||
                    command == "recover" || command == "continue-recovery" || command == "setup-control" ||
                    command == "advance-control" || command == "resume-control-time" || command == "resume-shot-clock" || command == "resolve-shot-result" || command == "continue-selected-recovery" || command == "continue-clearance" || command == "route-selected-restart" || command == "open-prepared-restart-options" || command == "continue-prepared-attack" || command == "resume-attack-clock" || command == "prepare-shot-approach" || command == "advance-ball-cell" || command == "resolve-ball-cell" || command == "continue-flight-arrival" || command == "recover-shot-loose" || command == "prepare-keeper-entry" || command == "resolve-keeper-save" || command == "recover-keeper-punch" || command == "continue-prepared-goal-restart") {
                    if (input >> extra) throw std::invalid_argument("Command takes no arguments");
                    if (command == "quit") break;
                    if(command=="dispatch-area-result")state=captain::advance_session_area_result_dispatch(state,content).state;
                    if(command=="recover-area-result")state=captain::advance_session_area_result_recovery(state,content.field_players,*content.movement).state;
                    if(command=="continue-prepared-goal-restart")state=captain::continue_prepared_goal_restart(state);
                    if(command=="resolve-keeper-save")state=captain::resolve_session_keeper_save(state,content).state;
                    if(command=="recover-keeper-punch")state=captain::advance_session_keeper_punch_recovery(state,content.field_players,*content.movement).state;
                    if(command=="prepare-keeper-entry")state=captain::prepare_session_keeper_entry(state);
                    if(command=="continue-flight-arrival")state=captain::continue_session_unopposed_arrival(state);
                    if(command=="recover-shot-loose")state=captain::advance_session_shot_loose_recovery(state,content.field_players,*content.movement).state;
                    if(command=="resolve-ball-cell")state=captain::resolve_session_ball_cell(state);
                    if(command=="advance-ball-cell")state=captain::advance_prepared_session_ball_cell(state).state;
                    if (command == "prepare-shot-approach") {
                        if(!content.approach) throw std::invalid_argument("Missing shot approach content");
                        state=captain::prepare_session_shot_approach(state,*content.approach).state;
                    }
                    if (command == "continue-prepared-attack") state=captain::continue_prepared_session_attack(state,*content.contact).state;
                    if (command == "resume-attack-clock") state=captain::resume_session_attack_clock(state);
                    if (command == "open-prepared-restart-options") state=captain::open_prepared_restart_options(state).state;
                    if (command == "route-selected-restart") state=captain::route_session_selected_restart(state).state;
                    if (command == "continue-clearance") state=captain::continue_session_clearance(state);
                    if (command == "continue-selected-recovery") state = captain::continue_session_selected_recovery(state);
                    if (command == "resolve-shot-result") resolve_shot_result(state,content);
                    if (command == "resume-shot-clock") state = captain::resume_session_shot_clock(state);
                    if (command == "resume") resume(state, content);
                    if (command == "recover") recover(state, content);
                    if (command == "continue-recovery") continue_recovery(state);
                    if (command == "setup-control") setup_control(state);
                    if (command == "advance-control" || command == "resume-control-time")
                        advance_control(state, content, command == "resume-control-time");
                    show(state);
                } else if (command == "poll-keeper-area-special") {
                    if(!(input>>value)||(input>>extra))throw std::invalid_argument("Expected sampled pressed byte");
                    poll_area_special(state,content,number(value));show(state);
                } else if(command=="advance-profiled-area-prefix-clock") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::advance_profiled_area_prefix_clock(state,content).state;show(state);
                } else if(command=="advance-area-prefix-clock") {
                    if(!(input>>value) || (input>>extra))throw std::invalid_argument("Expected area prefix elapsed byte");
                    state=captain::advance_session_area_prefix_clock(state,number(value)).state;show(state);
                } else if(command=="resume-area-prefix-clock") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::resume_session_area_prefix_clock(state);show(state);
                } else if(command=="present-area-contact-result" || command=="advance-area-defender" || command=="skip-area-defender") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    const auto result=command=="present-area-contact-result"?captain::present_session_area_contact_result(state):command=="advance-area-defender"?captain::advance_session_area_defender(state):captain::skip_session_area_defender(state);
                    state=result.state;for(const auto& r:result.presentation)std::cout<<"Presentation request "<<unsigned(r.kind)<<" | id "<<unsigned(r.id)<<" | slot "<<unsigned(r.slot)<<'\n';show(state);
                } else if (command == "advance-area-contact-clock") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    if(!content.contact)throw std::invalid_argument("Missing contact timing content");
                    state=captain::advance_session_area_contact_clock(state,*content.contact).state;show(state);
                } else if (command == "resume-area-contact-clock") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::resume_session_area_contact_clock(state);show(state);
                } else if (command == "resolve-area-defender") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::resolve_session_area_defender(state,content);show(state);
                } else if (command == "prepare-area-action6-control") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::prepare_session_area_action6_control(state).state;show(state);
                } else if (command == "continue-area-action6-recovery") {
                    std::string second;
                    if(!(input>>value>>second) || (input>>extra))throw std::invalid_argument("Expected captured facing and motion");
                    state=captain::continue_session_area_action6_recovery(state,number(value),number(second));show(state);
                } else if (command == "recover-area-action6") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::advance_session_area_action6_recovery(state,content.field_players,*content.movement).state;show(state);
                } else if (command == "continue-area-action6-winner") {
                    std::string second;
                    if(!(input>>value>>second) || (input>>extra))throw std::invalid_argument("Expected captured facing and motion");
                    state=captain::continue_session_area_action6_winner(state,number(value),number(second));show(state);
                } else if (command == "area-action6-race-file") {
                    std::string file;
                    if(!(input>>std::quoted(file)) || (input>>extra))throw std::invalid_argument("Expected private area action6 race file");
                    clearance_race_file(state,content,file,true);show(state);
                } else if (command == "continue-area-action6") {
                    std::string file,first,second;
                    if(!(input>>std::quoted(file)>>first>>second) || (input>>extra))throw std::invalid_argument("Expected content file, facing and motion");
                    continue_area_action6(state,file,number(first),number(second),content);show(state);
                } else if (command == "continue-area-action4") {
                    std::string second;
                    if(!(input>>value>>second) || (input>>extra))throw std::invalid_argument("Expected captured facing and motion");
                    state=captain::continue_session_area_action4(state,number(value),number(second),content.experience ? &*content.experience : nullptr);show(state);
                } else if (command == "begin-area-action4-encounters") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::begin_session_area_action4_encounters(state);show(state);
                } else if (command == "continue-area-action4-control") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::continue_session_area_action4_control(state);show(state);
                } else if (command == "prepare-area-action4-control") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::prepare_session_area_action4_control(state).state;show(state);
                } else if (command == "begin-area-action4-keeper") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::begin_session_area_action4_keeper(state);show(state);
                } else if (command == "ack-area-action4-keeper") {
                    std::string second;
                    if(!(input>>value>>second) || (input>>extra))throw std::invalid_argument("Expected captured keeper facing and motion");
                    state=captain::acknowledge_session_area_action4_keeper(state,number(value),number(second));show(state);
                } else if (command == "prepare-area-action4-keeper") {
                    std::string second,third,fourth;
                    if(!(input>>value>>second>>third>>fourth) || (input>>extra))throw std::invalid_argument("Expected captured keeper cost and power bytes");
                    state=captain::prepare_session_area_action4_keeper(state,static_cast<std::uint16_t>(number(value) | (unsigned(number(second))<<8)),static_cast<std::uint16_t>(number(third) | (unsigned(number(fourth))<<8)));show(state);
                } else if (command == "prepare-area-pass-keeper") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::prepare_area_pass_keeper(state);show(state);
                } else if (command == "continue-area-pass-received") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::continue_area_pass_received(state);show(state);
                } else if (command == "prepare-area-pass-blocked-control") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::prepare_session_area_pass_blocked_control(state).state;show(state);
                } else if (command == "prepare-area-pass-capture-control") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::prepare_session_area_pass_capture_control(state).state;show(state);
                } else if (command == "continue-area-pass-capture") {
                    std::string second;if(!(input>>value>>second) || (input>>extra) || !content.movement)throw std::invalid_argument("Expected captured facing, motion and movement content");
                    state=captain::continue_area_pass_capture(state,content.field_players,*content.movement,number(value),number(second));show(state);
                } else if (command == "capture-area-pass-defender") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    const auto captured=captain::capture_area_pass_defender(state);state=captured.state;std::cout<<"Possession sound request "<<captured.request_possession_sound<<'\n';show(state);
                } else if (command == "continue-area-pass-blocked-recovery") {
                    std::string second;if(!(input>>value>>second) || (input>>extra))throw std::invalid_argument("Expected captured facing and motion");
                    state=captain::continue_session_area_pass_blocked_recovery(state,number(value),number(second));show(state);
                } else if (command == "recover-area-pass-blocked") {
                    if(input>>extra || !content.movement)throw std::invalid_argument("Blocked pass recovery needs movement content");
                    const auto recovered=captain::advance_session_area_pass_blocked_recovery(state,content.field_players,*content.movement);state=recovered.state;
                    std::cout<<"Possession sound request "<<recovered.request_possession_sound<<'\n';show(state);
                } else if (command == "enter-area-pass-blocked-recovery") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::enter_area_pass_blocked_recovery(state);show(state);
                } else if (command == "resume-area-pass-added-time") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::resume_area_pass_added_time(state);show(state);
                } else if (command == "advance-area-pass-terminal") {
                    if(input>>extra || !content.contact || !content.experience)throw std::invalid_argument("Pass terminal clock needs contact and experience content");
                    state=captain::advance_area_pass_terminal(state,*content.contact,*content.experience);show(state);
                } else if (command == "advance-area-pass-blocked") {
                    if(input>>extra || !content.experience)throw std::invalid_argument("Blocked pass requires experience content");
                    state=captain::advance_area_pass_blocked(state,*content.experience);show(state);
                } else if (command == "advance-area-pass-defender") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::advance_area_pass_defender(state);show(state);
                } else if (command == "advance-area-pass-nonterminal") {
                    if(input>>extra || !content.contact || !content.experience)throw std::invalid_argument("Pass handler needs contact and experience content");
                    state=captain::advance_area_pass_nonterminal(state,*content.contact,*content.experience);show(state);
                } else if (command == "ack-area-pass-result") {
                    std::string second;if(!(input>>value>>second) || (input>>extra))throw std::invalid_argument("Expected captured facing and motion");
                    state=captain::acknowledge_area_pass_result(state,number(value),number(second));show(state);
                } else if (command == "restore-area-pass-variant") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::restore_area_pass_ball_variant(state);show(state);
                } else if (command == "compare-area-pass-defender") {
                    std::string file,low,high,context;
                    if(!(input>>std::quoted(file)>>low>>high>>context) || (input>>extra))throw std::invalid_argument("Expected file, power low/high and context");
                    compare_area_pass(state,file,number(low),number(high),number(context));show(state);
                } else if (command == "prepare-area-pass-defender") {
                    std::string second;if(!(input>>value>>second) || (input>>extra))throw std::invalid_argument("Expected captured cost low and high bytes");
                    state=captain::prepare_area_pass_defender(state,static_cast<std::uint16_t>(number(value)|(number(second)<<8)));show(state);
                } else if (command == "ack-area-pass-defender") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::acknowledge_area_pass_defender_announcement(state);show(state);
                } else if (command == "continue-area-already-arrived" || command == "continue-area-unopposed-arrival") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::continue_area_already_arrived(state);show(state);
                } else if (command == "resolve-area-ball-cell") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::resolve_session_area_ball_cell(state);show(state);
                } else if (command == "advance-area-ball-cell") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::advance_prepared_area_ball_cell(state).state;show(state);
                } else if (command == "begin-area-flight") {
                    std::string file,token;
                    if(!(input>>std::quoted(file)))throw std::invalid_argument("Expected area flight file and nine bytes");
                    std::array<unsigned,9> v{};
                    for(auto& item:v){if(!(input>>token))throw std::invalid_argument("Expected area flight file and nine bytes");item=number(token);}
                    if(input>>extra)throw std::invalid_argument("Unexpected area flight argument");
                    begin_area_flight(state,content,file,v);show(state);
                } else if (command == "continue-area-ordinary-recovery") {
                    if(!(input>>value) || (input>>extra))throw std::invalid_argument("Expected captured facing");
                    state=captain::continue_session_area_ordinary_recovery(state,number(value));show(state);
                } else if (command == "continue-area-story-recovery") {
                    if(!(input>>value) || (input>>extra))throw std::invalid_argument("Expected captured facing");
                    state=captain::continue_session_area_story_recovery(state,number(value));show(state);
                } else if (command == "announce-prepared-area-defenders") {
                    if(!(input>>value) || (input>>extra))throw std::invalid_argument("Expected captured facing");
                    const auto result=captain::announce_prepared_area_defenders(state,number(value));state=result.state;
                    for(const auto& r:result.presentation){std::cout<<"Presentation request "<<unsigned(r.kind)<<" | id "<<unsigned(r.id)<<" | slot "<<unsigned(r.slot)<<'\n';}show(state);
                } else if (command == "begin-prepared-area-defense") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    const auto result=captain::begin_prepared_area_defense(state);state=result.state;
                    for(const auto& r:result.presentation){std::cout<<"Presentation request "<<unsigned(r.kind)<<" | id "<<unsigned(r.id)<<" | slot "<<unsigned(r.slot)<<'\n';}
                    show(state);
                } else if (command == "prepare-opponent-area-attack") {
                    if(input>>extra)throw std::invalid_argument("Expected no arguments");
                    state=captain::prepare_session_area_attack(state,content);show(state);
                } else if (command == "choose-keeper-area-action") {
                    if(input>>extra || !content.ai_area_choice)throw std::invalid_argument("Expected private AI content and no arguments");
                    state=captain::choose_session_area_action(state,*content.ai_area_choice);show(state);
                } else if (command == "continue-keeper-area-special") {
                    if(input>>extra)throw std::invalid_argument("Expected continue-keeper-area-special without arguments");
                    continue_area_special(state,content);show(state);
                } else if (command == "redraw-keeper-area-special") {
                    if(input>>extra)throw std::invalid_argument("Expected redraw-keeper-area-special without arguments");
                    redraw_area_special(state,content);show(state);
                } else if (command == "resolve-keeper-area-special") {
                    if(input>>extra)throw std::invalid_argument("Expected resolve-keeper-area-special without arguments");
                    resolve_area_special(state,content);show(state);
                } else if (command == "open-keeper-area-special") {
                    if(input>>extra)throw std::invalid_argument("Expected open-keeper-area-special without arguments");
                    open_area_special(state,content);show(state);
                } else if (command == "inspect-keeper-area-defense") {
                    if(input>>extra)throw std::invalid_argument("Expected inspect-keeper-area-defense without arguments");
                    inspect_area_defense(state,content);show(state);
                } else if (command == "prepare-keeper-area-defense") {
                    if(input>>extra)throw std::invalid_argument("Expected prepare-keeper-area-defense without arguments");
                    prepare_area_defense(state,content);show(state);
                } else if (command == "poll-keeper-area-defense") {
                    if(!(input>>value)||(input>>extra))throw std::invalid_argument("Expected sampled pressed byte");
                    poll_area_defense(state,content,number(value));show(state);
                } else if (command == "open-keeper-area-defense") {
                    if(input>>extra)throw std::invalid_argument("Expected open-keeper-area-defense without arguments");
                    open_area_defense_prompt(state,content);show(state);
                } else if (command == "begin-keeper-area-defense") {
                    if(!(input>>value)||(input>>extra))throw std::invalid_argument("Expected captured blink counter");
                    state=captain::begin_keeper_area_defense(state,number(value));show(state);
                } else if (command == "open-prepared-keeper-area-menu") {
                    if(!(input>>value)||(input>>extra))throw std::invalid_argument("Expected captured facing");
                    open_keeper_area_menu(state,content,number(value));show(state);
                } else if (command == "prepare-keeper-area") {
                    if(input>>extra)throw std::invalid_argument("Expected prepare-keeper-area without arguments");
                    state=captain::prepare_session_keeper_area(state);show(state);
                } else if (command == "prepare-kickoff-formation") {
                    std::string file,side;
                    if(!(input>>std::quoted(file)>>side)||(input>>extra))throw std::invalid_argument("Expected prepare-kickoff-formation FILE SIDE");
                    prepare_kickoff_formation(state,file,number(side));show(state);
                } else if (command == "prepare-scored-goal") {
                    std::string left,right,kickoff;
                    if(!(input>>left>>right>>kickoff)||(input>>extra))throw std::invalid_argument("Expected prepare-scored-goal LEFT RIGHT KICKOFF");
                    state=captain::prepare_session_scored_goal(state,{static_cast<std::uint8_t>(number(left)),static_cast<std::uint8_t>(number(right)),static_cast<std::uint8_t>(number(kickoff))},content);show(state);
                } else if (command == "resolve-prepared-keeper") {
                    std::string keeper_action,keeper_subtype,keeper_team;
                    if(!(input>>keeper_action>>keeper_subtype>>keeper_team)||(input>>extra))throw std::invalid_argument("Expected resolve-prepared-keeper ACTION SUBTYPE OPPONENT_TEAM");
                    state=captain::resolve_prepared_session_keeper(state,number(keeper_action),number(keeper_subtype),number(keeper_team),content);show(state);
                } else if (command == "resolve-stunned-keeper") {
                    std::string t0,t1;
                    if(!(input>>t0>>t1)||(input>>extra))throw std::invalid_argument("Expected resolve-stunned-keeper T0 T1");
                    state=captain::resolve_session_stunned_keeper(state,{static_cast<std::uint8_t>(number(t0)),static_cast<std::uint8_t>(number(t1))});show(state);
                } else if (command == "begin-ball-flight") {
                    std::string file,lx,ly;
                    if(!(input>>std::quoted(file)>>lx>>ly)||(input>>extra))throw std::invalid_argument("Expected begin-ball-flight FILE LOWX LOWY");
                    begin_ball_flight(state,content,file,number(lx),number(ly));show(state);
                } else if (command == "continue-unopposed-attack") {
                    if (!(input >> value) || (input >> extra)) throw std::invalid_argument("Expected continue-unopposed-attack ACTION");
                    state=captain::continue_prepared_session_attack(state,*content.contact,number(value)).state;
                    show(state);
                } else if (command == "poll-control" || command == "advance-world" || command == "restart-options-input") {
                    std::string pressed;
                    if (!(input >> value >> pressed) || (input >> extra))
                        throw std::invalid_argument("Expected " + command + " HELD PRESSED");
                    if (command == "restart-options-input") state=captain::poll_prepared_restart_options(state,number(value),number(pressed)).state;
                    else if (command == "poll-control") poll_control(state, content, number(value), number(pressed));
                    else advance_world(state, content, number(value), number(pressed));
                    show(state);
                } else if (command == "open-action-menu" || command == "prepare-basic-shot") {
                    if (input >> extra) throw std::invalid_argument("Command takes no arguments");
                    if (command == "open-action-menu") open_action_menu(state, content);
                    else prepare_basic_shot(state, content);
                    show(state);
                } else if (command == "step-shot-defense") {
                    std::array<unsigned,4> values{};
                    for (auto& entry : values) {
                        if (!(input >> value)) throw std::invalid_argument("Expected four defense bytes");
                        entry = number(value);
                    }
                    if (input >> extra) throw std::invalid_argument("Expected exactly four defense bytes");
                    staged_defense(state,content,values);show(state);
                } else if (command == "dispatch-shot") {
                    if (!(input >> value) || (input >> extra)) throw std::invalid_argument("Expected dispatch-shot ELAPSED");
                    dispatch_shot(state,number(value));show(state);
                } else if (command == "menu-input") {
                    if (!(input >> value) || (input >> extra)) throw std::invalid_argument("Expected menu-input PRESSED");
                    menu_input(state, content, number(value));
                    show(state);
                } else if (command == "advance" || command == "save" || command == "advance-world-file" || command == "shot-defenders-file" || command == "recover-selected-file" || command == "prepare-clearance-file" || command == "clearance-race-file") {
                    if (!(input >> value) || (input >> extra)) throw std::invalid_argument("Expected command and one value");
                    if (command == "save") save(value, state);
                    else if (command == "clearance-race-file") { clearance_race_file(state,content,value); show(state); }
                    else if (command == "prepare-clearance-file") { prepare_clearance_file(state,value); show(state); }
                    else if (command == "recover-selected-file") { recover_selected_file(state,content,value); show(state); }
                    else if (command == "shot-defenders-file") { shot_defenders_file(state, content, value); show(state); }
                    else if (command == "advance-world-file") { advance_world_file(state, content, value); show(state); }
                    else { advance(state, content, number(value)); show(state); }
                } else if (command == "contact" || command == "rewarded-contact") {
                    std::string id, defense, kind;
                    if (!(input >> value >> id >> defense >> kind) || (input >> extra))
                        throw std::invalid_argument("Expected contact CODE DEFENDER ACTION SUBTYPE");
                    contact(state, content, number(value), number(id), number(defense), number(kind), command == "rewarded-contact");
                    show(state);
                } else throw std::invalid_argument("Unknown session command");
            } catch (const std::exception& error) { std::cout << "Error: " << error.what() << '\n'; }
        }
        return std::cin.bad() ? 1 : 0;
}
}

int main(int argc, char** argv) {
    if (argc >= 2 && std::string_view(argv[1]) == "--direct-result") {
        if (argc != 3) {
            std::cerr << "Usage: captain-phase-session --direct-result PACK\n";
            return 2;
        }
        return run_direct_result_batch(argv[2]);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--keeper-event") {
        if (argc != 3) {
            std::cerr << "Usage: captain-phase-session --keeper-event PACK\n";
            return 2;
        }
        return run_keeper_event_batch(argv[2]);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--direct-menu-dribble-flight") {
        if (argc != 3) {
            std::cerr << "Usage: captain-phase-session --direct-menu-dribble-flight PACK\n";
            return 2;
        }
        return run_direct_menu_dribble_flight_batch(argv[2]);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--home-area-shot") {
        if (argc != 3) {
            std::cerr << "Usage: captain-phase-session --home-area-shot PACK\n";
            return 2;
        }
        return run_home_area_shot_batch(argv[2]);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--away-area-keeper") {
        if (argc != 3) {
            std::cerr << "Usage: captain-phase-session --away-area-keeper PACK\n";
            return 2;
        }
        return run_away_area_keeper_batch(argv[2]);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--opponent-keeper-special-seq") {
        if (argc != 3) {
            std::cerr << "Usage: captain-phase-session --opponent-keeper-special-seq PACK\n";
            return 2;
        }
        return run_opponent_keeper_special_seq_batch(argv[2]);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--opponent-area-shot-lifecycle") {
        if (argc != 3) {
            std::cerr << "Usage: captain-phase-session --opponent-area-shot-lifecycle PACK\n";
            return 2;
        }
        return run_opponent_area_shot_lifecycle_batch(argv[2]);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--boundary-restart-session") {
        if (argc != 3) {
            std::cerr << "Usage: captain-phase-session --boundary-restart-session PACK\n";
            return 2;
        }
        return run_boundary_restart_session_batch(argv[2]);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--period-pk-launch") {
        if (argc != 3) {
            std::cerr << "Usage: captain-phase-session --period-pk-launch PACK\n";
            return 2;
        }
        return run_period_pk_launch_batch(argv[2]);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--penalty-completion-batch") {
        if (argc != 3) {
            std::cerr << "Usage: captain-phase-session --penalty-completion-batch PACK\n";
            return 2;
        }
        return run_penalty_completion_batch(argv[2]);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--special-story-flight-batch") {
        if (argc != 3) {
            std::cerr << "Usage: captain-phase-session --special-story-flight-batch PACK\n";
            return 2;
        }
        return run_special_story_flight_batch(argv[2]);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--field-choice-pass-wait-batch") {
        if (argc != 3) {
            std::cerr << "Usage: captain-phase-session --field-choice-pass-wait-batch PACK\n";
            return 2;
        }
        return run_field_choice_pass_wait_batch(argv[2]);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--goal-foul-wall-batch") {
        if (argc != 3) {
            std::cerr << "Usage: captain-phase-session --goal-foul-wall-batch PACK\n";
            return 2;
        }
        return run_goal_foul_wall_batch(argv[2]);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--approach-keeper-prepared-batch") {
        if (argc != 3) {
            std::cerr << "Usage: captain-phase-session --approach-keeper-prepared-batch PACK\n";
            return 2;
        }
        return run_approach_keeper_prepared_batch(argv[2]);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--campaign-roster-fixture-batch") {
        if (argc != 3) {
            std::cerr << "Usage: captain-phase-session --campaign-roster-fixture-batch PACK\n";
            return 2;
        }
        return run_campaign_roster_fixture_batch(argv[2]);
    }
    if (argc < 3) {
        std::cerr << "Usage: captain-phase-session PACK STATE [--contact CODE | --rewarded-contact CODE] --defender ID; "
                     "or [--resume | --recover | --continue-recovery | --setup-control | --poll-control HELD PRESSED | --begin-sampled-human-pass-target | --begin-ordinary-human-pass-target | --confirm-ordinary-human-pass-target | --begin-ordinary-pass-defenses | --prepare-ordinary-pass | --prepare-first-ordinary-pass-defender VARIANT | --compare-first-ordinary-pass-defender RANGE OFFSET ELIGIBLE T0 T1 T2 T3 | --advance-first-ordinary-pass-contact | --prepare-next-ordinary-pass-defender | --compare-next-ordinary-pass-defender RANGE OFFSET ELIGIBLE T0 T1 T2 T3 | --advance-next-ordinary-pass-contact | --advance-ordinary-pass-dispatch-clock | --advance-ordinary-pass-ball-cell | --resolve-ordinary-pass-ball-cell | --continue-ordinary-pass-reception | --position-ordinary-pass-recipient | --continue-ordinary-pass-control FACING | --record-ordinary-return-shot-defense DEFENDER ACTION SUBTYPE | --prepare-ordinary-return-shot | --prepare-ordinary-return-shot-defender VARIANT | --compare-ordinary-return-shot-defender RANGE OFFSET ELIGIBLE T0 T1 T2 T3 | --advance-ordinary-return-shot-contact | --advance-ordinary-return-shot-dispatch | --prepare-ordinary-return-flight-defender | --compare-ordinary-return-flight-defender | --position-ordinary-return-blocked-shot | --advance-ordinary-return-blocked-shot-clock | --jitter-ordinary-return-blocked-recovery | --choose-ordinary-return-blocked-owner | --prepare-ordinary-return-goal-area | --resolve-ordinary-return-goal-area FILE | --open-ordinary-return-goal-area-menu | --begin-ordinary-return-goal-shot-clock | --advance-ordinary-return-goal-shot-clock | --advance-ordinary-return-goal-shot-dispatch | --handoff-ordinary-return-goal-shot | --record-ordinary-pass-defense DEFENDER ACTION SUBTYPE | --poll-sampled-human-pass-target HELD PRESSED | --poll-ordinary-human-pass-cursor HELD PRESSED | --capture-sampled-score25-pass-defenses A0 A1 A2 S0 S1 S2 | --prepare-sampled-score25-player7-pass | --prepare-sampled-human-empty-pass | --prepare-sampled-player3-defender | --compare-sampled-player3-defender RANGE OFFSET ELIGIBLE T0 T1 T2 T3 | --advance-sampled-player3-contact | --advance-sampled-player3-dispatch | --capture-sampled-player3-pass-handoff FILE | --ack-sampled-human-empty-pass | --capture-sampled-human-pass-recovery FILE | "
                     "--advance-control-travel HELD SPEED_LOW SPEED_HIGH | --advance-profiled-control-travel HELD | --advance-control | --resume-control-time | --advance-world HELD PRESSED | --advance-world-file FILE | --advance-observed-world-file FILE | --advance-observed-nmi-world-file FILE INITIAL_INDEX | --advance-observed-nmi-poll FILE INITIAL_INDEX | --advance-observed-nmi-clock FILE INITIAL_INDEX | --advance-observed-nmi-sequence FILE INITIAL_INDEX | --advance-observed-field-movement FILE INITIAL_INDEX | --advance-observed-pass-movement FILE INITIAL_INDEX | --resolve-ordinary-pass-flight-target DISTANCE_TABLE | --resolve-player2-opponent-pass-target DISTANCE_TABLE | --advance-observed-ordinary-return KIND FILE INDEX | "
                     "--open-action-menu | --menu-input PRESSED | --prepare-basic-shot | --shot-defenders-file FILE | --step-shot-defense ACTION SUBTYPE RANDOM1 RANDOM2 | --resume-shot-clock | --dispatch-shot ELAPSED | --resolve-shot-result | --recover-selected-file FILE | --continue-selected-recovery | --prepare-clearance-file FILE | --clearance-race-file FILE | --continue-clearance | --begin-ball-flight FILE LOWX LOWY | --continue-flight-arrival | --recover-shot-loose | --prepare-kickoff-formation FILE SIDE | --prepare-kickoff-receiver RANDOM C1 C2 C3 C4 C5 | --prepare-kickoff-ball | --continue-prepared-kickoff | --continue-prepared-goal-restart | --prepare-scored-goal LEFT RIGHT KICKOFF | --resolve-keeper-save | --recover-keeper-punch | --poll-keeper-area-special PRESSED | --advance-profiled-area-prefix-clock | --advance-area-prefix-clock ELAPSED | --resume-area-prefix-clock | --present-area-contact-result | --advance-area-defender | --skip-area-defender | --advance-area-contact-clock | --resume-area-contact-clock | --resolve-area-defender | --dispatch-area-result | --recover-area-result | --announce-prepared-area-defenders FACING | --begin-prepared-area-defense | --prepare-opponent-area-attack | --choose-keeper-area-action | --continue-keeper-area-special | --redraw-keeper-area-special | --resolve-keeper-area-special | --open-keeper-area-special | --inspect-keeper-area-defense | --prepare-keeper-area-defense | --poll-keeper-area-defense PRESSED | --open-keeper-area-defense | --begin-keeper-area-defense BLINK | --open-prepared-keeper-area-menu FACING | --prepare-keeper-area | --prepare-keeper-entry | --resolve-prepared-keeper ACTION SUBTYPE OPPONENT_TEAM | --resolve-stunned-keeper T0 T1 | --resolve-ball-cell | --advance-ball-cell | --prepare-shot-approach | --continue-unopposed-attack ACTION | --continue-prepared-attack | --resume-attack-clock | --route-selected-restart | --open-prepared-restart-options | --restart-options-input HELD PRESSED | --advance N] "
                     "[--defense-action N] [--defense-subtype N] [--capture NEW.cmjsession] [--interactive]\n"
                     "Area recovery: --continue-area-ordinary-recovery FACING | --continue-area-story-recovery FACING\n"
                     "Pass contest: --advance-player2-same-cell-pass-race FILE | --recover-player2-same-cell-pass | --resolve-sampled-player3-pass-race FILE | --position-sampled-player3-pass-winner | --continue-sampled-player3-pass-winner\n"
                     "Calculated human pass recovery: --resolve-sampled-human-pass-recovery FILE | --resolve-ordinary-free-pass-contest FILE\n"
                     "Extended movement: --advance-sampled-player14-pass-handoff | --advance-sampled-player19-return-shot-approach | --advance-sampled-score23-pass-handoff\n"
                     "Player5 dribble: --capture-sampled-score24-dribble-defense ACTION SUBTYPE | --capture-sampled-player5-defense A0 A1 A2 A3 A4 S0 S1 S2 S3 S4 | --prepare-sampled-player5-dribble | --begin-sampled-player5-defenders | --prepare-sampled-player5-defender | --compare-sampled-player5-defender RANGE OFFSET ELIGIBLE T0 T1 T2 T3 | --advance-sampled-player5-terminal | --advance-sampled-player5-terminal-field | --transfer-sampled-player5-possession | --prepare-sampled-player5-result3-control\n"
                     "Area actions: --continue-area-action4 FACING MOTION | --continue-area-action6 FILE FACING MOTION | --continue-area-pass-received | --prepare-area-pass-keeper\n"
                     "Post-goal action timing: --advance-postgoal-opponent-clock | --dispatch-postgoal-opponent-action | --handoff-postgoal-opponent-flight | --begin-postgoal-first-flight FILE XLOW YLOW DISTANCE | --advance-postgoal-first-flight | --resolve-postgoal-first-flight-cell | --move-postgoal-opponent-runner | --exchange-postgoal-opponent-carrier | --begin-postgoal-return-flight FILE | --advance-postgoal-return-flight | --resolve-postgoal-return-flight-cell | --snap-postgoal-return-arrival | --compare-postgoal-return-defender FILE | --begin-postgoal-defender-result-wait | --advance-postgoal-defender-clock | --finish-postgoal-return-defender | --receive-postgoal-return-flight | --begin-postgoal-reception-wait\n"
                     "AI: --capture-player2-opponent-action ACTION | --capture-player2-opponent-pass RECIPIENT TARGET | --prepare-player2-opponent-pass | --handoff-player2-opponent-pass | --advance-player2-opponent-pass-flight | --resolve-player2-opponent-pass-cell | --snap-player2-opponent-pass-arrival | --begin-player2-opponent-pass-defender | --prepare-player2-opponent-pass-defender | --compare-player2-opponent-pass-defender FILE | --restore-player2-opponent-pass-variant | --advance-player2-opponent-defender-clock | --finish-player2-opponent-defender | --receive-player2-opponent-pass | --capture-postgoal-opponent-choice ACTION SUBTYPE RECIPIENT TARGET | --prepare-postgoal-opponent-action | --begin-postgoal-opponent-wait | --ack-postgoal-opponent-action | --ack-sampled-unaffordable-shot | --begin-sampled-opponent-goal-restart | --ack-sampled-opponent-goal | --prepare-sampled-opponent-goal | --compare-sampled-home-goalkeeper | --ack-sampled-keeper-overlay | --poll-sampled-goalkeeper PRESSED ICON0 ICON1 | --ack-sampled-mixed-result4-pass | --advance-sampled-mixed-result4 | --compare-sampled-mixed-defender | --compare-third-return-defender | --classify-third-return-defender | --advance-third-return-contact | --jitter-third-return-ball | --recover-third-return-ball | --prepare-sampled-mixed-defender | --prepare-sampled-field-contact-attack | --poll-sampled-field-defense PRESSED | --ack-sampled-field-defense-prompt BLINK | --ack-sampled-opponent-contact | --continue-sampled-field-pass-control | --begin-sampled-field-pass-flight FILE XLOW YLOW | --begin-ordinary-pass-flight FILE XLOW YLOW | --begin-player2-opponent-pass-flight FILE XLOW YLOW | --capture-sampled-field-pass-target RECIPIENT DEST COUNTER DISTANCE | --calculate-sampled-field-pass-target TABLE RECIPIENT DEST COUNTER | --resolve-sampled-field-pass-target TABLE RECIPIENT PREVIOUS_CELL COUNTER | --ack-sampled-field-ai-pass-handoff | --ack-sampled-field-ai-pass-presentation FILE | --advance-sampled-field-ai-dispatch | --ack-sampled-field-ai-presentation | --capture-sampled-field-ai-preparation SUBTYPE POWER | --capture-sampled-home-shot-handoff FILE | --advance-sampled-home-shot-dispatch | --advance-sampled-home-shot-contact | --resolve-sampled-home-shot-defender | --capture-sampled-home-shot-defender ACTION SUBTYPE | --capture-sampled-field-ai-choice ACTION SUBTYPE\n"
                     "Area flight: --recover-sampled-keeper-result4-action | --advance-sampled-keeper-result4-extra-time | --prepare-sampled-keeper-result4-action ACTION SUBTYPE CONTEXT COST POWER | --ack-sampled-keeper-result4-formation FILE | --route-sampled-keeper-result4 CARRY SIDE | --recover-sampled-loose-shot-result2 | --compare-sampled-loose-shot-defender | --prepare-sampled-loose-shot-defender | --continue-area-action4-keeper-result0-goal | --prepare-area-action4-keeper-result0-goal | --begin-area-action4-restart-flight FILE | --prepare-area-action4-restart-pass-control | --begin-area-flight FILE LX LY DIST FACING MOTION VXLO VXHI VYLO VYHI | --advance-area-ball-cell | --resolve-area-ball-cell | --continue-area-already-arrived | --ack-area-pass-defender | --prepare-area-pass-defender COSTLO COSTHI | --compare-area-pass-defender FILE POWERLO POWERHI CONTEXT | --begin-area-action4-encounters | --continue-area-action4-control | --prepare-area-action4-control | --ack-area-action4-restart-pass | --resume-area-action4-restart-clock | --dispatch-area-action4-restart | --advance-area-action4-restart-clock | --prepare-area-action4-restart-power | --compute-area-action4-restart-formation TABLE | --ack-area-action4-restart-formation FIELD | --prepare-area-action4-keeper-restart OWNER ACTION SUBTYPE CHOICE | --route-area-action4-keeper-restart | --advance-area-action4-keeper-jitter | --continue-area-action4-keeper-result ACTION | --ack-area-action4-keeper-result | --compare-area-action4-keeper POWER ACTION SUBTYPE ADJUSTMENT | --spend-area-action4-keeper-stamina | --begin-area-action4-keeper | --ack-area-action4-keeper FACING MOTION | --prepare-area-action4-keeper COSTLO COSTHI POWERLO POWERHI\n";
        return 2;
    }
    try {
        bool interactive = false, run_resume = false, defense_options = false, rewarded = false;
        bool run_recovery = false, run_continue_recovery = false;
        bool run_setup_control = false;
        bool run_control_tick = false, resume_control_time = false;
        bool run_open_action_menu = false, run_prepare_basic_shot = false, run_reject_sampled_shot = false, resume_shot_clock = false, run_selected_result = false, run_continue_selected = false, run_continue_clearance = false, run_restart_route = false, run_restart_options = false, run_attack_clock = false, run_resume_attack = false, run_approach = false, run_ball_step=false, run_ball_cell=false, run_arrival=false, run_shot_recovery=false, run_keeper_entry=false, run_keeper_save=false, run_punch_recovery=false, run_goal_restart=false, run_kickoff_ball=false, run_kickoff_handoff=false, run_keeper_area=false,run_area_defense_prompt=false,run_prepare_area_defense=false,run_inspect_area_defense=false,run_open_area_special=false,run_resolve_area_special=false,run_redraw_area_special=false,run_continue_area_special=false,run_area_ai=false,run_area_attack=false,run_area_defense_entry=false;
        std::optional<std::array<std::uint8_t,2>> stunned_thresholds;
        std::optional<std::array<std::uint8_t,3>> keeper_choice,goal_baseline;
        std::optional<std::string> flight_file,kickoff_file,area_flight_file,restart_flight_file,area_action6_file,area_action6_race_file,area_action4_restart_field,area_action4_restart_table,sampled_result4_formation_file;
        std::array<std::uint8_t,2> area_action6_ack{};
        std::array<unsigned,9> area_flight_input{};
        std::optional<std::uint8_t> area_announce_facing,area_ordinary_facing,area_story_facing;
        std::optional<std::array<unsigned,2>> area_pass_cost;
        std::optional<std::array<std::uint8_t,2>> area_pass_result_ack;
        std::optional<std::array<std::uint8_t,2>> area_pass_capture_ack;
        std::optional<std::array<std::uint8_t,2>> area_pass_recovery_ack;
        std::optional<std::string> area_pass_compare_file,postgoal_defender_compare_file;std::array<std::uint8_t,3> area_pass_compare_values{};
        bool run_area_pass_restore=false,run_area_pass_nonterminal=false,run_area_pass_next=false,run_area_pass_blocked=false,run_area_pass_terminal=false,run_area_pass_capture=false,run_area_pass_capture_control=false,run_area_pass_resume=false,run_area_pass_recovery=false,run_area_pass_recover=false,run_area_pass_blocked_control=false;
        bool run_area_contact=false,run_area_clock=false,run_area_clock_resume=false;
        bool run_area_result_dispatch=false,run_area_result_recovery=false,run_area_ball_step=false,run_area_ball_cell=false,run_area_pass_received=false,run_area_pass_keeper=false,run_prepare_area_pass_keeper=false,run_area_action6_recover=false,run_area_action6_control=false,run_area_pass_announcement=false;
        std::optional<unsigned> area_sequence_operation;std::optional<std::uint8_t> area_prefix_elapsed;
        bool resume_area_prefix=false,run_profiled_area_prefix=false,run_area_action4_field_entry=false,run_area_action4_control_entry=false,run_area_action4_control_ready=false,run_area_action4_keeper=false,run_area_action4_keeper_stamina=false,run_area_action4_keeper_result_ack=false,run_area_action4_keeper_jitter=false,run_area_action4_keeper_restart=false,run_area_action4_restart_power=false,run_area_action4_restart_clock=false,run_area_action4_restart_resume=false,run_area_action4_restart_dispatch=false,run_area_action4_restart_pass=false,run_area_action4_restart_pass_control=false,run_area_action4_result0_goal=false,run_area_action4_postgoal=false,run_sampled_loose_defender=false,run_compare_sampled_loose_defender=false,run_recover_sampled_loose_result2=false,run_sampled_result4_extra_time=false,run_recover_sampled_result4_action=false;
        unsigned kickoff_side=0;
        std::optional<std::array<std::uint8_t,6>> kickoff_receiver;
        std::array<std::uint8_t,2> flight_fractions{};
        std::optional<std::array<std::uint8_t,2>> restart_input,area_action4_ack,area_action4_keeper_ack,sampled_keeper_result4,area_action6_winner_ack,area_action6_recovery_ack;
        std::optional<std::array<std::uint8_t,5>> sampled_result4_action;
        std::optional<std::array<unsigned,4>> area_action4_keeper_prep,area_action4_keeper_compare;
        std::optional<std::array<std::uint8_t,4>> area_action4_keeper_restart_prep;
        std::optional<std::uint8_t> area_action4_keeper_result_action;
        std::optional<std::string> selected_recovery_file, clearance_file, race_file, player3_race_file, human_race_recovery_file;
        std::optional<std::string> ordinary_free_race_file, player2_timeout_race_file;
        std::optional<std::array<unsigned,4>> staged_input;
        std::optional<unsigned> dispatch_elapsed; std::optional<std::uint8_t> unopposed_attack;
        std::optional<std::array<std::uint8_t,2>> sampled_field_ai,sampled_home_shot_defender;
        std::optional<std::array<unsigned,2>> sampled_field_ai_prep,score24_dribble_defense;
        std::optional<std::array<std::uint8_t,4>> postgoal_opponent_choice;
        bool run_postgoal_opponent_prepare=false,run_postgoal_opponent_wait=false,run_postgoal_opponent_handoff=false,run_postgoal_opponent_clock=false,run_postgoal_opponent_dispatch=false,run_postgoal_flight_handoff=false;
        bool run_postgoal_first_step=false,run_postgoal_first_callback=false,run_postgoal_runner=false,run_postgoal_exchange=false;
        bool run_postgoal_return_step=false,run_postgoal_return_callback=false,run_postgoal_return_snap=false,run_postgoal_defender_wait=false,run_postgoal_defender_clock=false,run_postgoal_defender_done=false,run_postgoal_return_received=false,run_postgoal_reception_wait=false;
        std::optional<std::array<unsigned,10>> player5_defense;
        std::optional<std::array<unsigned,7>> compare_player5_defender;
        bool prepare_player5_dribble=false,begin_player5_defenders=false,prepare_player5_defender=false,advance_player5_terminal=false,advance_player5_terminal_field=false,transfer_player5_possession=false,prepare_player5_result3_control=false,advance_player14_handoff=false,advance_player19_return_approach=false,advance_score23_handoff=false;
        std::optional<std::array<unsigned,3>> sampled_keeper_poll;
        bool run_sampled_contact_attack=false,run_sampled_home_shot_defender=false,run_sampled_home_shot_contact=false,run_sampled_home_shot_dispatch=false,run_sampled_mixed_defender=false,run_sampled_mixed_compare=false,run_sampled_mixed_result4=false,run_sampled_mixed_pass=false,run_keeper_overlay=false,run_sampled_home_keeper=false,run_sampled_opponent_goal=false,run_sampled_goal_presentation=false,run_sampled_goal_restart=false;
        bool run_third_return_defender=false,run_third_return_classify=false,run_third_return_contact=false,run_third_return_jitter=false,run_third_return_recover=false;
        bool sampled_field_ai_ack=false,sampled_field_ai_dispatch=false,sampled_field_ai_pass_handoff=false,sampled_field_pass_control=false,sampled_opponent_contact_ack=false;
        std::optional<std::uint8_t> sampled_field_defense_blink;
        std::optional<std::string> sampled_field_ai_pass_field,sampled_home_shot_handoff_field,human_pass_recovery_field,player3_handoff_field;
        std::optional<std::array<std::uint8_t,4>> sampled_field_pass_target;
        std::optional<std::string> sampled_pass_distance_file;bool sampled_resolve_pass_target=false;
        std::optional<std::string> sampled_field_pass_flight_file;std::array<std::uint8_t,2> sampled_field_pass_fractions{};
        std::optional<std::string> ordinary_pass_flight_file;std::array<std::uint8_t,2> ordinary_pass_fractions{};
        std::optional<std::string> player2_opponent_pass_flight_file;std::array<std::uint8_t,2> player2_opponent_pass_fractions{};
        std::optional<std::string> postgoal_first_flight_file;std::array<std::uint8_t,3> postgoal_first_flight_values{};
        std::optional<std::string> postgoal_return_flight_file;
        std::optional<unsigned> code, defender, elapsed;
        std::optional<unsigned> menu_pressed,area_menu_facing,area_defense_blink,area_defense_pressed,area_special_pressed;
        std::optional<std::array<unsigned, 2>> poll_input, poll_human_pass, poll_ordinary_pass;
        std::optional<std::array<unsigned, 3>> control_travel_input;
        std::optional<unsigned> profiled_control_travel_input;
        bool begin_human_pass=false, begin_ordinary_human_pass=false, confirm_ordinary_human_pass=false, begin_ordinary_defenses=false, prepare_ordinary_pass=false, prepare_human_pass=false, ack_human_pass=false, prepare_player3_defender=false, advance_player3_contact=false, advance_player3_dispatch=false, position_player3_winner=false, continue_player3_winner=false, prepare_score25_pass=false;
        std::optional<std::array<unsigned,3>> ordinary_defense;
        std::optional<unsigned> player2_opponent_action;
        std::optional<std::array<unsigned,2>> player2_opponent_pass;
        bool prepare_player2_opponent_pass=false, handoff_player2_opponent_pass=false, advance_player2_opponent_pass_flight=false, resolve_player2_opponent_pass_cell=false, snap_player2_opponent_pass_arrival=false;
        bool begin_player2_opponent_pass_defender=false,prepare_player2_opponent_pass_defender=false,restore_player2_opponent_pass_variant=false,advance_player2_opponent_defender_clock=false,finish_player2_opponent_defender=false,receive_player2_opponent_pass=false;
        std::optional<std::string> player2_opponent_pass_comparison_file;
        std::optional<unsigned> ordinary_defender_variant;
        std::optional<std::array<unsigned,7>> compare_first_ordinary_defender;
        bool advance_first_ordinary_contact=false;
        bool prepare_next_ordinary_defender=false, advance_next_ordinary_contact=false;
        bool advance_ordinary_dispatch_clock=false;
        bool advance_ordinary_ball=false, resolve_ordinary_ball=false;
        bool continue_ordinary_reception=false,position_ordinary_recipient=false;
        std::optional<unsigned> ordinary_control_facing;
        std::optional<std::array<std::uint8_t,3>> ordinary_return_shot_defense;
        std::optional<std::array<unsigned,3>> player3_one_two_defenses;
        bool prepare_player3_one_two=false, prepare_player3_one_two_defender=false, advance_player3_one_two_contact=false, prepare_player3_one_two_next=false, advance_player3_one_two_next_contact=false, advance_player3_one_two_terminal=false, jitter_player3_one_two=false, recover_player3_one_two=false, recover_player2_same_cell=false;
        std::optional<std::array<unsigned,7>> compare_player3_one_two_next;
        std::optional<std::array<unsigned,7>> compare_player3_one_two_defender;
        bool prepare_ordinary_return_shot=false, compare_player7_shot=false, advance_player7_shot_contact=false, jitter_player7_shot=false, recover_player7_shot=false;
        std::optional<unsigned> ordinary_return_shot_variant;
        std::optional<std::array<unsigned,7>> ordinary_return_shot_comparison;
        bool ordinary_return_shot_contact=false,ordinary_return_shot_dispatch=false;
        bool ordinary_return_flight_prepare=false,ordinary_return_flight_compare=false;
        bool ordinary_return_blocked_position=false,ordinary_return_blocked_clock=false,ordinary_return_blocked_jitter=false,ordinary_return_blocked_owner=false,ordinary_return_goal_area=false,ordinary_return_goal_menu=false;
        bool ordinary_return_goal_clock_entry=false,ordinary_return_goal_first_clock=false,ordinary_return_goal_dispatch=false,ordinary_return_goal_handoff=false;
        std::optional<std::string> ordinary_return_goal_area_file;
        std::optional<std::array<unsigned,7>> compare_next_ordinary_defender;
        std::optional<std::array<unsigned,6>> score25_pass_defenses;
        std::optional<std::array<unsigned,7>> compare_player3_defender;
        std::optional<std::array<unsigned, 2>> world_input;
        std::optional<std::string> world_file, observed_world_file, observed_nmi_world_file, observed_nmi_poll_file, observed_nmi_clock_file, observed_nmi_sequence_file, shot_file;
        unsigned observed_nmi_initial_index = 0;
        unsigned observed_nmi_poll_index = 0;
        unsigned observed_nmi_clock_index = 0;
        unsigned observed_nmi_sequence_index = 0;
        std::optional<std::string> observed_pass_movement_file;
        unsigned observed_pass_movement_index=0;
        std::optional<std::string> ordinary_return_file;
        std::string ordinary_return_kind;
        unsigned ordinary_return_index=0;
        std::optional<std::string> ordinary_pass_distance_file, player2_opponent_pass_distance_file;
        unsigned action = 0, subtype = 0;
        std::string capture;
        for (int i = 3; i < argc; ++i) {
            const std::string option = argv[i];
            // Match the option in groups to keep MSVC's nesting depth bounded.
            bool handled=true;
            if (option == "--interactive") interactive = true;
            else if (option == "--resume") run_resume = true;
            else if (option == "--recover") run_recovery = true;
            else if (option == "--continue-recovery") run_continue_recovery = true;
            else if (option == "--continue-area-ordinary-recovery") {
                if(++i>=argc || area_ordinary_facing)throw std::invalid_argument("Expected captured facing");
                area_ordinary_facing=number(argv[i]);
            }
            else if (option == "--continue-area-story-recovery") {
                if(++i>=argc || area_story_facing)throw std::invalid_argument("Expected captured facing");
                area_story_facing=number(argv[i]);
            }
            else if (option == "--begin-area-flight") {
                if(i+10>=argc || area_flight_file)throw std::invalid_argument("Expected area flight file and nine bytes");
                area_flight_file=argv[++i];for(auto& v:area_flight_input)v=number(argv[++i]);
            }
            else if (option == "--begin-area-action4-restart-flight") { if(i+1>=argc || restart_flight_file)throw std::invalid_argument("Expected restart flight velocity file");restart_flight_file=argv[++i]; }
            else if (option == "--advance-area-ball-cell") {if(run_area_ball_step)throw std::invalid_argument("Repeated area ball step");run_area_ball_step=true;}
            else if (option == "--resolve-area-ball-cell") {if(run_area_ball_cell)throw std::invalid_argument("Repeated area ball callback");run_area_ball_cell=true;}
            else if (option == "--ack-area-pass-defender") {if(run_area_pass_announcement)throw std::invalid_argument("Repeated area defender announcement");run_area_pass_announcement=true;}
            else if (option == "--restore-area-pass-variant") {if(run_area_pass_restore)throw std::invalid_argument("Repeated area pass variant restoration");run_area_pass_restore=true;}
            else if (option == "--advance-area-pass-nonterminal") {if(run_area_pass_nonterminal)throw std::invalid_argument("Repeated pass nonterminal handler");run_area_pass_nonterminal=true;}
            else if (option == "--advance-area-pass-defender") {if(run_area_pass_next)throw std::invalid_argument("Repeated pass defender continuation");run_area_pass_next=true;}
            else if (option == "--advance-area-pass-blocked") {if(run_area_pass_blocked)throw std::invalid_argument("Repeated blocked pass handler");run_area_pass_blocked=true;}
            else if (option == "--advance-area-pass-terminal") {if(run_area_pass_terminal)throw std::invalid_argument("Repeated pass terminal clock");run_area_pass_terminal=true;}
            else if (option == "--enter-area-pass-blocked-recovery") {if(run_area_pass_recovery)throw std::invalid_argument("Repeated pass recovery entry");run_area_pass_recovery=true;}
            else if (option == "--recover-area-pass-blocked") {if(run_area_pass_recover)throw std::invalid_argument("Repeated blocked pass recovery");run_area_pass_recover=true;}
            else if (option == "--resume-area-pass-added-time") {if(run_area_pass_resume)throw std::invalid_argument("Repeated pass added-time resume");run_area_pass_resume=true;}
            else if (option == "--capture-area-pass-defender") {if(run_area_pass_capture)throw std::invalid_argument("Repeated pass capture");run_area_pass_capture=true;}
            else if (option == "--prepare-area-pass-capture-control") {if(run_area_pass_capture_control)throw std::invalid_argument("Repeated pass control setup");run_area_pass_capture_control=true;}
            else if (option == "--prepare-area-pass-blocked-control") {if(run_area_pass_blocked_control)throw std::invalid_argument("Repeated blocked pass control setup");run_area_pass_blocked_control=true;}
            else if (option == "--continue-area-pass-capture") {
                if(i+2>=argc || area_pass_capture_ack)throw std::invalid_argument("Expected captured facing and motion");
                const auto facing=number(argv[++i]);const auto motion=number(argv[++i]);area_pass_capture_ack=std::array<std::uint8_t,2>{facing,motion};
            }
            else if (option == "--continue-area-pass-blocked-recovery") {
                if(i+2>=argc || area_pass_recovery_ack)throw std::invalid_argument("Expected captured facing and motion");
                const auto facing=number(argv[++i]);const auto motion=number(argv[++i]);area_pass_recovery_ack=std::array<std::uint8_t,2>{facing,motion};
            }
            else if (option == "--ack-area-pass-result") {
                if(i+2>=argc || area_pass_result_ack)throw std::invalid_argument("Expected captured facing and motion");
                const auto facing=number(argv[++i]);const auto motion=number(argv[++i]);area_pass_result_ack=std::array<std::uint8_t,2>{facing,motion};
            }
            else if (option == "--prepare-area-pass-defender") {
                if(i+2>=argc || area_pass_cost)throw std::invalid_argument("Expected captured cost low and high bytes");
                const auto low=number(argv[++i]);const auto high=number(argv[++i]);area_pass_cost=std::array<unsigned,2>{low,high};
            }
            else if (option == "--compare-area-pass-defender") {
                if(i+4>=argc || area_pass_compare_file)throw std::invalid_argument("Expected comparison file, power low/high and context");
                area_pass_compare_file=argv[++i];for(auto& v:area_pass_compare_values)v=number(argv[++i]);
            }
            else if (option == "--continue-area-already-arrived" || option == "--continue-area-unopposed-arrival") {if(run_area_pass_received)throw std::invalid_argument("Repeated area pass handoff");run_area_pass_received=true;}
            else if (option == "--continue-area-pass-received") {if(run_area_pass_keeper)throw std::invalid_argument("Repeated area pass keeper entry");run_area_pass_keeper=true;}
            else if (option == "--prepare-area-pass-keeper") {if(run_prepare_area_pass_keeper)throw std::invalid_argument("Repeated area pass keeper setup");run_prepare_area_pass_keeper=true;}
            else if (option == "--continue-area-action4") {
                if(i+2>=argc || area_action4_ack)throw std::invalid_argument("Expected captured facing and motion");
                const auto facing=number(argv[++i]);const auto motion=number(argv[++i]);area_action4_ack=std::array<std::uint8_t,2>{facing,motion};
            }
            else if (option == "--begin-area-action4-encounters") {if(run_area_action4_field_entry)throw std::invalid_argument("Repeated action4 field entry");run_area_action4_field_entry=true;}
            else if (option == "--continue-area-action4-control") {if(run_area_action4_control_entry)throw std::invalid_argument("Repeated action4 control entry");run_area_action4_control_entry=true;}
            else if (option == "--prepare-area-action4-control") {if(run_area_action4_control_ready)throw std::invalid_argument("Repeated action4 control setup");run_area_action4_control_ready=true;}
            else if (option == "--resume-area-action4-restart-clock") {if(run_area_action4_restart_resume)throw std::invalid_argument("Repeated restart added-time resume");run_area_action4_restart_resume=true;}
            else if (option == "--recover-sampled-loose-shot-result2") {if(run_recover_sampled_loose_result2)throw std::invalid_argument("Repeated loose-shot recovery entry");run_recover_sampled_loose_result2=true;}
            else if (option == "--compare-sampled-loose-shot-defender") {if(run_compare_sampled_loose_defender)throw std::invalid_argument("Repeated loose-shot comparison");run_compare_sampled_loose_defender=true;}
            else if (option == "--prepare-sampled-loose-shot-defender") {if(run_sampled_loose_defender)throw std::invalid_argument("Repeated loose-shot defender preparation");run_sampled_loose_defender=true;}
            else if (option == "--continue-area-action4-keeper-result0-goal") {if(run_area_action4_postgoal)throw std::invalid_argument("Repeated post-goal handoff");run_area_action4_postgoal=true;}
            else if (option == "--prepare-area-action4-keeper-result0-goal") {if(run_area_action4_result0_goal)throw std::invalid_argument("Repeated result0 goal");run_area_action4_result0_goal=true;}
            else if (option == "--prepare-area-action4-restart-pass-control") {if(run_area_action4_restart_pass_control)throw std::invalid_argument("Repeated restart pass control");run_area_action4_restart_pass_control=true;}
            else if (option == "--ack-area-action4-restart-pass") {if(run_area_action4_restart_pass)throw std::invalid_argument("Repeated restart pass acknowledgment");run_area_action4_restart_pass=true;}
            else if (option == "--dispatch-area-action4-restart") {if(run_area_action4_restart_dispatch)throw std::invalid_argument("Repeated restart action dispatch");run_area_action4_restart_dispatch=true;}
            else if (option == "--advance-area-action4-restart-clock") {if(run_area_action4_restart_clock)throw std::invalid_argument("Repeated restart clock advance");run_area_action4_restart_clock=true;}
            else if (option == "--prepare-area-action4-restart-power") {if(run_area_action4_restart_power)throw std::invalid_argument("Repeated restart power preparation");run_area_action4_restart_power=true;}
            else if (option == "--compute-area-action4-restart-formation") {
                if(i+1>=argc || area_action4_restart_table)throw std::invalid_argument("Expected private restart formation table");
                area_action4_restart_table=argv[++i];
            }
            else if (option == "--ack-area-action4-restart-formation") {
                if(i+1>=argc || area_action4_restart_field)throw std::invalid_argument("Expected captured restart field file");
                area_action4_restart_field=argv[++i];
            }
            else if (option == "--recover-sampled-keeper-result4-action") {if(run_recover_sampled_result4_action)throw std::invalid_argument("Repeated result4 recovery");run_recover_sampled_result4_action=true;}
            else if (option == "--advance-sampled-keeper-result4-extra-time") {if(run_sampled_result4_extra_time)throw std::invalid_argument("Repeated result4 extra-time update");run_sampled_result4_extra_time=true;}
            else if (option == "--prepare-sampled-keeper-result4-action") {
                if(i+5>=argc || sampled_result4_action)throw std::invalid_argument("Expected captured action, subtype, context, cost and power");
                std::array<std::uint8_t,5> values{};for(auto& v:values)v=number(argv[++i]);
                sampled_result4_action=values;
            }
            else if (option == "--ack-sampled-keeper-result4-formation") { if(i+1>=argc || sampled_result4_formation_file)throw std::invalid_argument("Expected captured result4 formation file");sampled_result4_formation_file=argv[++i]; }
            else if (option == "--route-sampled-keeper-result4") {
                if(i+2>=argc || sampled_keeper_result4)throw std::invalid_argument("Expected captured carry and side");
                const auto carry=number(argv[++i]),side=number(argv[++i]);if(carry>1)throw std::invalid_argument("Invalid captured branch");
                sampled_keeper_result4=std::array<std::uint8_t,2>{carry,side};
            }
            else if (option == "--prepare-area-action4-keeper-restart") {
                if(i+4>=argc || area_action4_keeper_restart_prep)throw std::invalid_argument("Expected captured restart recipient, action, subtype, choice");
                std::array<std::uint8_t,4> values{};for(auto& value:values){value=number(argv[++i]);}area_action4_keeper_restart_prep=values;
            }
            else if (option == "--route-area-action4-keeper-restart") {if(run_area_action4_keeper_restart)throw std::invalid_argument("Repeated keeper restart route");run_area_action4_keeper_restart=true;}
            else if (option == "--advance-area-action4-keeper-jitter") {if(run_area_action4_keeper_jitter)throw std::invalid_argument("Repeated keeper jitter");run_area_action4_keeper_jitter=true;}
            else if (option == "--continue-area-action4-keeper-result") {
                if(i+1>=argc || area_action4_keeper_result_action)throw std::invalid_argument("Expected captured attack action");
                const auto keeper_result_action=number(argv[++i]);area_action4_keeper_result_action=keeper_result_action;
            }
            else if (option == "--ack-area-action4-keeper-result") {if(run_area_action4_keeper_result_ack)throw std::invalid_argument("Repeated keeper result acknowledgment");run_area_action4_keeper_result_ack=true;}
            else if (option == "--spend-area-action4-keeper-stamina") {if(run_area_action4_keeper_stamina)throw std::invalid_argument("Repeated keeper stamina");run_area_action4_keeper_stamina=true;}
            else if (option == "--compare-area-action4-keeper") {
                if(i+4>=argc || area_action4_keeper_compare)throw std::invalid_argument("Expected captured attack power, action, subtype, adjustment");
                std::array<unsigned,4> values{};for(auto& value:values)value=number(argv[++i]);area_action4_keeper_compare=values;
                if(values[0]>65535 || values[1]>255 || values[2]>255 || values[3]>255)throw std::invalid_argument("Invalid captured keeper comparison input");
            }
            else if (option == "--begin-area-action4-keeper") {if(run_area_action4_keeper)throw std::invalid_argument("Repeated action4 keeper entry");run_area_action4_keeper=true;}
            else if (option == "--ack-area-action4-keeper") {
                if(i+2>=argc || area_action4_keeper_ack)throw std::invalid_argument("Expected captured keeper facing and motion");
                const auto facing=number(argv[++i]);const auto motion=number(argv[++i]);area_action4_keeper_ack=std::array<std::uint8_t,2>{facing,motion};
            }
            else if (option == "--prepare-area-action4-keeper") {
                if(i+4>=argc || area_action4_keeper_prep)throw std::invalid_argument("Expected captured keeper cost and power bytes");
                std::array<unsigned,4> values{};for(auto& value:values)value=number(argv[++i]);area_action4_keeper_prep=values;
            }
            else if (option == "--continue-area-action6") {
                if(i+3>=argc || area_action6_file)throw std::invalid_argument("Expected content file, facing and motion");
                area_action6_file=argv[++i];area_action6_ack[0]=number(argv[++i]);area_action6_ack[1]=number(argv[++i]);
            }
            else if (option == "--continue-area-action6-winner") {
                if(i+2>=argc || area_action6_winner_ack)throw std::invalid_argument("Expected captured facing and motion");
                const auto facing=number(argv[++i]);const auto motion=number(argv[++i]);area_action6_winner_ack=std::array<std::uint8_t,2>{facing,motion};
            }
            else if (option == "--continue-area-action6-recovery") {
                if(i+2>=argc || area_action6_recovery_ack)throw std::invalid_argument("Expected captured facing and motion");
                const auto facing=number(argv[++i]);const auto motion=number(argv[++i]);area_action6_recovery_ack=std::array<std::uint8_t,2>{facing,motion};
            }
            else if (option == "--area-action6-race-file") {
                if(++i>=argc || area_action6_race_file)throw std::invalid_argument("Expected private area action6 race file");
                area_action6_race_file=argv[i];
            }
            else if (option == "--recover-area-action6") {if(run_area_action6_recover)throw std::invalid_argument("Repeated area action6 recovery");run_area_action6_recover=true;}
            else if (option == "--prepare-area-action6-control") {if(run_area_action6_control)throw std::invalid_argument("Repeated area action6 control setup");run_area_action6_control=true;}
            else if (option == "--setup-control") run_setup_control = true;
            else if (option == "--advance-control") run_control_tick = true;
            else if (option == "--resume-control-time") resume_control_time = true;
            else if (option == "--open-action-menu") run_open_action_menu = true;
            else if (option == "--prepare-basic-shot") run_prepare_basic_shot = true;
            else if (option == "--ack-sampled-unaffordable-shot") run_reject_sampled_shot = true;
            else if (option == "--begin-sampled-human-pass-target") begin_human_pass = true;
            else handled=false;
            if(handled)continue;

            handled=true;
            if (option == "--begin-ordinary-human-pass-target") begin_ordinary_human_pass = true;
            else if (option == "--confirm-ordinary-human-pass-target") confirm_ordinary_human_pass = true;
            else if (option == "--begin-ordinary-pass-defenses") begin_ordinary_defenses = true;
            else if (option == "--prepare-ordinary-pass") prepare_ordinary_pass = true;
            else if (option == "--prepare-first-ordinary-pass-defender") {
                if (++i >= argc || ordinary_defender_variant) throw std::invalid_argument("Expected one observed ball variant");
                ordinary_defender_variant=number(argv[i]);
            }
            else if (option == "--compare-first-ordinary-pass-defender") {
                if (i+7>=argc || compare_first_ordinary_defender) throw std::invalid_argument("Expected direct ordinary pass comparison content");
                std::array<unsigned,7> values{};
                for (auto& value : values) { value=number(argv[++i]); if (value>255) throw std::invalid_argument("Comparison content must be bytes"); }
                if (values[2]>1) throw std::invalid_argument("Comparison eligibility must be zero or one");
                compare_first_ordinary_defender=values;
            }
            else if (option == "--advance-first-ordinary-pass-contact") advance_first_ordinary_contact=true;
            else if (option == "--prepare-next-ordinary-pass-defender") prepare_next_ordinary_defender=true;
            else if (option == "--advance-next-ordinary-pass-contact") advance_next_ordinary_contact=true;
            else if (option == "--advance-ordinary-pass-dispatch-clock") advance_ordinary_dispatch_clock=true;
            else if (option == "--advance-ordinary-pass-ball-cell") advance_ordinary_ball=true;
            else if (option == "--resolve-ordinary-pass-ball-cell") resolve_ordinary_ball=true;
            else if (option == "--continue-ordinary-pass-reception") continue_ordinary_reception=true;
            else if (option == "--position-ordinary-pass-recipient") position_ordinary_recipient=true;
            else if (option == "--continue-ordinary-pass-control") {
                if (++i>=argc || ordinary_control_facing) throw std::invalid_argument("Expected observed pass-control facing");
                ordinary_control_facing=number(argv[i]);
                if (*ordinary_control_facing>255) throw std::invalid_argument("Facing must be a byte");
            }
            else if (option == "--capture-player3-one-two-defenders") {
                if(i+3>=argc || player3_one_two_defenses) throw std::invalid_argument("Expected three one-two defense choices");
                std::array<unsigned,3> values{}; for(auto& value:values) { value=number(argv[++i]); if(value>255) throw std::invalid_argument("Defense values must be bytes"); }
                player3_one_two_defenses=values;
            }
            else if (option == "--prepare-player3-one-two") prepare_player3_one_two=true;
            else if (option == "--prepare-player3-one-two-defender") prepare_player3_one_two_defender=true;
            else if (option == "--advance-player3-one-two-contact") advance_player3_one_two_contact=true;
            else if (option == "--advance-player3-one-two-next-contact") advance_player3_one_two_next_contact=true;
            else if (option == "--advance-player3-one-two-terminal-contact") advance_player3_one_two_terminal=true;
            else if (option == "--jitter-player3-one-two-ball") jitter_player3_one_two=true;
            else if (option == "--recover-player3-one-two-ball") recover_player3_one_two=true;
            else if (option == "--recover-player2-same-cell-pass") recover_player2_same_cell=true;
            else if (option == "--capture-player2-opponent-action") {
                if(++i>=argc || player2_opponent_action)throw std::invalid_argument("Expected captured opponent action");
                player2_opponent_action=number(argv[i]);
                if(*player2_opponent_action>255)throw std::invalid_argument("Opponent action must be a byte");
            }
            else if (option == "--capture-player2-opponent-pass") {
                if(i+2>=argc || player2_opponent_pass)throw std::invalid_argument("Expected captured recipient and target");
                std::array<unsigned,2> values{number(argv[++i]),number(argv[++i])};
                if(values[0]>255 || values[1]>255)throw std::invalid_argument("Pass choice must use bytes");
                player2_opponent_pass=values;
            }
            else if (option == "--prepare-player2-opponent-pass") prepare_player2_opponent_pass=true;
            else if (option == "--handoff-player2-opponent-pass") handoff_player2_opponent_pass=true;
            else if (option == "--advance-player2-opponent-pass-flight") advance_player2_opponent_pass_flight=true;
            else if (option == "--resolve-player2-opponent-pass-cell") resolve_player2_opponent_pass_cell=true;
            else if (option == "--snap-player2-opponent-pass-arrival") snap_player2_opponent_pass_arrival=true;
            else if (option == "--begin-player2-opponent-pass-defender") begin_player2_opponent_pass_defender=true;
            else if (option == "--prepare-player2-opponent-pass-defender") prepare_player2_opponent_pass_defender=true;
            else if (option == "--compare-player2-opponent-pass-defender") {
                if(i+1>=argc || player2_opponent_pass_comparison_file) throw std::invalid_argument("Expected comparison file");
                player2_opponent_pass_comparison_file=argv[++i];
            }
            else if (option == "--restore-player2-opponent-pass-variant") restore_player2_opponent_pass_variant=true;
            else if (option == "--advance-player2-opponent-defender-clock") advance_player2_opponent_defender_clock=true;
            else if (option == "--finish-player2-opponent-defender") finish_player2_opponent_defender=true;
            else if (option == "--receive-player2-opponent-pass") receive_player2_opponent_pass=true;
            else if (option == "--prepare-player3-one-two-next-defender") prepare_player3_one_two_next=true;
            else if (option == "--compare-player3-one-two-next-defender") {
                if(i+7>=argc || compare_player3_one_two_next) throw std::invalid_argument("Expected second direct comparison content");
                std::array<unsigned,7> values{}; for(auto& value:values) { value=number(argv[++i]); if(value>255) throw std::invalid_argument("Comparison values must be bytes"); }
                if(values[2]>1) throw std::invalid_argument("Eligibility must be boolean"); compare_player3_one_two_next=values;
            }
            else if (option == "--compare-player3-one-two-defender") {
                if(i+7>=argc || compare_player3_one_two_defender) throw std::invalid_argument("Expected one-two direct comparison content");
                std::array<unsigned,7> values{}; for(auto& value:values) { value=number(argv[++i]); if(value>255) throw std::invalid_argument("Comparison values must be bytes"); }
                if(values[2]>1) throw std::invalid_argument("Eligibility must be boolean"); compare_player3_one_two_defender=values;
            }
            else if (option == "--record-ordinary-return-shot-defense") {
                if(i+3>=argc || ordinary_return_shot_defense)throw std::invalid_argument("Expected defender, action and subtype");
                std::array<std::uint8_t,3> values{};for(auto& value:values){value=number(argv[++i]);}
                ordinary_return_shot_defense=values;
            }
            else if (option == "--prepare-ordinary-return-shot") prepare_ordinary_return_shot=true;
            else if (option == "--compare-player7-shot-defender") compare_player7_shot=true;
            else if (option == "--advance-player7-shot-contact") advance_player7_shot_contact=true;
            else if (option == "--jitter-player7-shot-ball") jitter_player7_shot=true;
            else if (option == "--recover-player7-shot-ball") recover_player7_shot=true;
            else if (option == "--prepare-ordinary-return-shot-defender") {
                if(++i>=argc || ordinary_return_shot_variant)throw std::invalid_argument("Expected observed shot ball variant");
                ordinary_return_shot_variant=number(argv[i]);if(*ordinary_return_shot_variant>255)throw std::invalid_argument("Ball variant must be a byte");
            }
            else if (option == "--compare-ordinary-return-shot-defender") {
                if(i+7>=argc || ordinary_return_shot_comparison)throw std::invalid_argument("Expected direct shot comparison content");
                std::array<unsigned,7> values{};for(auto& value:values){value=number(argv[++i]);if(value>255)throw std::invalid_argument("Comparison content must be bytes");}
                if(values[2]>1)throw std::invalid_argument("Comparison eligibility must be zero or one");
                ordinary_return_shot_comparison=values;
            }
            else if (option == "--advance-ordinary-return-shot-contact") ordinary_return_shot_contact=true;
            else if (option == "--advance-ordinary-return-shot-dispatch") ordinary_return_shot_dispatch=true;
            else if (option == "--prepare-ordinary-return-flight-defender") ordinary_return_flight_prepare=true;
            else if (option == "--compare-ordinary-return-flight-defender") ordinary_return_flight_compare=true;
            else if (option == "--position-ordinary-return-blocked-shot") ordinary_return_blocked_position=true;
            else if (option == "--advance-ordinary-return-blocked-shot-clock") ordinary_return_blocked_clock=true;
            else if (option == "--jitter-ordinary-return-blocked-recovery") ordinary_return_blocked_jitter=true;
            else if (option == "--choose-ordinary-return-blocked-owner") ordinary_return_blocked_owner=true;
            else if (option == "--prepare-ordinary-return-goal-area") ordinary_return_goal_area=true;
            else if (option == "--open-ordinary-return-goal-area-menu") ordinary_return_goal_menu=true;
            else if (option == "--begin-ordinary-return-goal-shot-clock") ordinary_return_goal_clock_entry=true;
            else if (option == "--advance-ordinary-return-goal-shot-clock") ordinary_return_goal_first_clock=true;
            else if (option == "--advance-ordinary-return-goal-shot-dispatch") ordinary_return_goal_dispatch=true;
            else if (option == "--handoff-ordinary-return-goal-shot") ordinary_return_goal_handoff=true;
            else if (option == "--resolve-ordinary-return-goal-area") {if(++i>=argc || ordinary_return_goal_area_file)throw std::invalid_argument("Expected private goal-area keeper content");ordinary_return_goal_area_file=argv[i];}
            else if (option == "--compare-next-ordinary-pass-defender") {
                if (i+7>=argc || compare_next_ordinary_defender) throw std::invalid_argument("Expected direct ordinary pass comparison content");
                std::array<unsigned,7> values{};
                for (auto& value : values) { value=number(argv[++i]); if (value>255) throw std::invalid_argument("Comparison content must be bytes"); }
                if (values[2]>1) throw std::invalid_argument("Comparison eligibility must be zero or one");
                compare_next_ordinary_defender=values;
            }
            else if (option == "--record-ordinary-pass-defense") {
                if (i + 3 >= argc || ordinary_defense) throw std::invalid_argument("Expected one defender, action and subtype");
                std::array<unsigned,3> values{}; for (auto& value : values) value=number(argv[++i]);
                ordinary_defense=values;
            }
            else if (option == "--prepare-sampled-human-empty-pass") prepare_human_pass = true;
            else if (option == "--prepare-sampled-score25-player7-pass") prepare_score25_pass = true;
            else if (option == "--capture-sampled-score25-pass-defenses") {
                if(i+6>=argc || score25_pass_defenses)throw std::invalid_argument("Expected three defender actions and three subtypes");
                std::array<unsigned,6> values{};for(auto& value:values)value=number(argv[++i]);score25_pass_defenses=values;
            }
            else if (option == "--prepare-sampled-player3-defender") prepare_player3_defender = true;
            else if (option == "--advance-sampled-player3-contact") advance_player3_contact = true;
            else if (option == "--advance-sampled-player3-dispatch") advance_player3_dispatch = true;
            else if (option == "--position-sampled-player3-pass-winner") position_player3_winner = true;
            else if (option == "--continue-sampled-player3-pass-winner") continue_player3_winner = true;
            else if (option == "--capture-sampled-player5-defense") {
                if(i+10>=argc || player5_defense)throw std::invalid_argument("Expected five defender actions and five subtypes");
                std::array<unsigned,10> values{};for(auto& value:values)value=number(argv[++i]);
                player5_defense=values;
            }
            else handled=false;
            if(handled)continue;

            handled=true;
            if (option == "--capture-sampled-score24-dribble-defense") {
                if(i+2>=argc || score24_dribble_defense)throw std::invalid_argument("Expected one 2-4 defender action and subtype");
                std::array<unsigned,2> values{};for(auto& value:values){value=number(argv[++i]);if(value>255)throw std::invalid_argument("Defender choice must be bytes");}
                score24_dribble_defense=values;
            }
            else if (option == "--prepare-sampled-player5-dribble") prepare_player5_dribble=true;
            else if (option == "--begin-sampled-player5-defenders") begin_player5_defenders=true;
            else if (option == "--prepare-sampled-player5-defender") prepare_player5_defender=true;
            else if (option == "--advance-sampled-player5-terminal") advance_player5_terminal=true;
            else if (option == "--advance-sampled-player5-terminal-field") advance_player5_terminal_field=true;
            else if (option == "--transfer-sampled-player5-possession") transfer_player5_possession=true;
            else if (option == "--prepare-sampled-player5-result3-control") prepare_player5_result3_control=true;
            else if (option == "--advance-sampled-player14-pass-handoff") advance_player14_handoff=true;
            else if (option == "--advance-sampled-score23-pass-handoff") advance_score23_handoff=true;
            else if (option == "--advance-sampled-player19-return-shot-approach") advance_player19_return_approach=true;
            else if (option == "--compare-sampled-player5-defender") {
                if(i+7>=argc || compare_player5_defender)throw std::invalid_argument("Expected direct player5 comparison content");
                std::array<unsigned,7> values{};for(auto& value:values)value=number(argv[++i]);
                if(values[2]>1)throw std::invalid_argument("Comparison eligibility must be zero or one");
                compare_player5_defender=values;
            }
            else if (option == "--capture-sampled-player3-pass-handoff") {
                if(++i>=argc || player3_handoff_field)throw std::invalid_argument("Expected captured player3 pass handoff field");
                player3_handoff_field=argv[i];
            }
            else if (option == "--resolve-sampled-player3-pass-race") {
                if(++i>=argc || player3_race_file)throw std::invalid_argument("Expected private player3 race content");
                player3_race_file=argv[i];
            }
            else if (option == "--resolve-sampled-human-pass-recovery") {
                if(++i>=argc || human_race_recovery_file)throw std::invalid_argument("Expected private human pass race content");
                human_race_recovery_file=argv[i];
            }
            else if (option == "--resolve-ordinary-free-pass-contest") {
                if(++i>=argc || ordinary_free_race_file)throw std::invalid_argument("Expected private free-pass race content");
                ordinary_free_race_file=argv[i];
            }
            else if (option == "--advance-player2-same-cell-pass-race") {
                if(++i>=argc || player2_timeout_race_file)throw std::invalid_argument("Expected private same-cell race content");
                player2_timeout_race_file=argv[i];
            }
            else if (option == "--compare-sampled-player3-defender") {
                if(i+7>=argc || compare_player3_defender)throw std::invalid_argument("Expected direct player3 comparison content");
                std::array<unsigned,7> values{};for(auto& value:values){value=number(argv[++i]);if(value>255)throw std::invalid_argument("Comparison content must be bytes");}
                if(values[2]>1)throw std::invalid_argument("Comparison eligibility must be zero or one");
                compare_player3_defender=values;
            }
            else if (option == "--ack-sampled-human-empty-pass") ack_human_pass = true;
            else if (option == "--capture-sampled-human-pass-recovery") {
                if(++i>=argc || human_pass_recovery_field)throw std::invalid_argument("Expected captured human pass recovery field");
                human_pass_recovery_field=argv[i];
            }
            else if (option == "--resume-shot-clock") resume_shot_clock = true;
            else if (option == "--resolve-shot-result") run_selected_result = true;
            else if (option == "--continue-selected-recovery") run_continue_selected = true;
            else if (option == "--continue-clearance") run_continue_clearance = true;
            else if (option == "--continue-unopposed-attack") {
                if (++i>=argc || unopposed_attack) throw std::invalid_argument("Expected one unopposed defending action");
                unopposed_attack=number(argv[i]);
            }
            else if (option == "--begin-ball-flight") {
                if(i+3>=argc || flight_file)throw std::invalid_argument("Expected begin-ball-flight FILE LOWX LOWY");
                flight_file=argv[++i];flight_fractions[0]=number(argv[++i]);flight_fractions[1]=number(argv[++i]);
            }
            else if (option == "--prepare-kickoff-formation") {
                if(i+2>=argc || kickoff_file)throw std::invalid_argument("Expected formation file and side");
                kickoff_file=argv[++i];kickoff_side=number(argv[++i]);
            }
            else if (option == "--continue-prepared-kickoff") run_kickoff_handoff=true;
            else if (option == "--prepare-kickoff-ball") run_kickoff_ball=true;
            else if (option == "--prepare-kickoff-receiver") {
                if(i+6>=argc || kickoff_receiver)throw std::invalid_argument("Expected random and five candidate slots");
                std::array<std::uint8_t,6> values{};
                for(auto& value:values)value=static_cast<std::uint8_t>(number(argv[++i]));
                kickoff_receiver=values;
            }
            else if (option == "--continue-prepared-goal-restart")run_goal_restart=true;
            else if (option == "--prepare-scored-goal") {
                if(i+3>=argc || goal_baseline)throw std::invalid_argument("Expected left score, right score and kickoff bytes");
                const auto left=number(argv[++i]),right=number(argv[++i]),kickoff=number(argv[++i]);
                goal_baseline=std::array<std::uint8_t,3>{static_cast<std::uint8_t>(left),static_cast<std::uint8_t>(right),static_cast<std::uint8_t>(kickoff)};
            }
            else if (option == "--resolve-keeper-save")run_keeper_save=true;
            else if (option == "--recover-keeper-punch")run_punch_recovery=true;
            else if (option == "--resolve-prepared-keeper") {
                if(i+3>=argc || keeper_choice)throw std::invalid_argument("Expected keeper action, subtype and opponent team");
                const auto keeper_action=number(argv[++i]),keeper_subtype=number(argv[++i]),keeper_team=number(argv[++i]);
                keeper_choice=std::array<std::uint8_t,3>{keeper_action,keeper_subtype,keeper_team};
            }
            else if ((option == "--poll-keeper-area-defense" || option == "--poll-sampled-field-defense")) {
                if(++i>=argc || area_defense_pressed)throw std::invalid_argument("Expected sampled pressed byte");
                area_defense_pressed=number(argv[i]);
            }
            else if (option == "--poll-keeper-area-special") {
                if(++i>=argc || area_special_pressed)throw std::invalid_argument("Expected sampled pressed byte");
                area_special_pressed=number(argv[i]);
            }
            else if (option=="--advance-profiled-area-prefix-clock") {if(run_profiled_area_prefix)throw std::invalid_argument("Repeated area prefix clock");run_profiled_area_prefix=true;}
            else if (option=="--advance-area-prefix-clock") {if(++i>=argc || area_prefix_elapsed)throw std::invalid_argument("Expected area prefix elapsed byte");area_prefix_elapsed=number(argv[i]);}
            else if (option=="--resume-area-prefix-clock") {if(resume_area_prefix)throw std::invalid_argument("Repeated prefix resume");resume_area_prefix=true;}
            else if (option=="--present-area-contact-result" || option=="--advance-area-defender" || option=="--skip-area-defender") {
                if(area_sequence_operation)throw std::invalid_argument("Repeated area sequence operation");
                area_sequence_operation=option=="--present-area-contact-result"?1u:option=="--advance-area-defender"?2u:3u;
            }
            else if (option == "--advance-area-contact-clock") {if(run_area_clock)throw std::invalid_argument("Repeated area clock");run_area_clock=true;}
            else if (option == "--resume-area-contact-clock") {if(run_area_clock_resume)throw std::invalid_argument("Repeated area clock resume");run_area_clock_resume=true;}
            else if (option == "--resolve-area-defender") {if(run_area_contact)throw std::invalid_argument("Repeated area contact");run_area_contact=true;}
            else if (option == "--dispatch-area-result") {if(run_area_result_dispatch)throw std::invalid_argument("Repeated area result dispatch");run_area_result_dispatch=true;}
            else if (option == "--recover-area-result") {if(run_area_result_recovery)throw std::invalid_argument("Repeated area result recovery");run_area_result_recovery=true;}
            else if (option == "--announce-prepared-area-defenders") {
                if(++i>=argc || area_announce_facing)throw std::invalid_argument("Expected captured facing");
                area_announce_facing=number(argv[i]);
            }
            else if (option == "--begin-prepared-area-defense")run_area_defense_entry=true;
            else if (option == "--prepare-opponent-area-attack")run_area_attack=true;
            else if (option == "--choose-keeper-area-action")run_area_ai=true;
            else if (option == "--continue-keeper-area-special")run_continue_area_special=true;
            else if (option == "--redraw-keeper-area-special")run_redraw_area_special=true;
            else if (option == "--resolve-keeper-area-special")run_resolve_area_special=true;
            else if (option == "--open-keeper-area-special")run_open_area_special=true;
            else if (option == "--inspect-keeper-area-defense")run_inspect_area_defense=true;
            else if (option == "--prepare-keeper-area-defense")run_prepare_area_defense=true;
            else if (option == "--open-keeper-area-defense")run_area_defense_prompt=true;
            else if (option == "--begin-keeper-area-defense") {
                if(++i>=argc || area_defense_blink)throw std::invalid_argument("Expected captured blink counter");
                area_defense_blink=number(argv[i]);
            }
            else if (option == "--open-prepared-keeper-area-menu") {
                if(++i>=argc || area_menu_facing)throw std::invalid_argument("Expected captured facing");
                area_menu_facing=number(argv[i]);
            }
            else if (option == "--prepare-keeper-area")run_keeper_area=true;
            else if (option == "--prepare-keeper-entry") run_keeper_entry=true;
            else if (option == "--resolve-stunned-keeper") {
                if(i+2>=argc || stunned_thresholds)throw std::invalid_argument("Expected two stunned keeper thresholds");
                const auto t0=number(argv[++i]),t1=number(argv[++i]);
                stunned_thresholds=std::array<std::uint8_t,2>{static_cast<std::uint8_t>(t0),static_cast<std::uint8_t>(t1)};
            }
            else if (option == "--continue-flight-arrival") run_arrival=true;
            else if (option == "--recover-shot-loose") run_shot_recovery=true;
            else if (option == "--resolve-ball-cell") run_ball_cell=true;
            else if (option == "--advance-ball-cell") run_ball_step=true;
            else if (option == "--prepare-shot-approach") run_approach=true;
            else if (option == "--continue-prepared-attack") run_attack_clock = true;
            else if (option == "--resume-attack-clock") run_resume_attack = true;
            else if (option == "--route-selected-restart") run_restart_route = true;
            else if (option == "--open-prepared-restart-options") run_restart_options = true;
            else if (option == "--restart-options-input") {
                if (i+2 >= argc || restart_input) throw std::invalid_argument("Expected two restart input bytes");
                const auto held=number(argv[++i]); const auto pressed=number(argv[++i]);
                restart_input=std::array<std::uint8_t,2>{held,pressed};
            }
            else if (option == "--clearance-race-file") {
                if(++i>=argc || race_file) throw std::invalid_argument("Expected one race content file");
                race_file=argv[i];
            }
            else if (option == "--prepare-clearance-file") {
                if (++i >= argc || clearance_file) throw std::invalid_argument("Expected one clearance content file");
                clearance_file=argv[i];
            }
            else if (option == "--recover-selected-file") {
                if (++i >= argc || selected_recovery_file) throw std::invalid_argument("Expected one selected recovery file");
                selected_recovery_file = argv[i];
            }
            else handled=false;
            if(handled)continue;

            if (option == "--dispatch-shot") {
                if (++i >= argc || dispatch_elapsed) throw std::invalid_argument("Expected one dispatch elapsed byte");
                dispatch_elapsed = number(argv[i]);
            }
            else if (option == "--step-shot-defense") {
                if (i + 4 >= argc || staged_input) throw std::invalid_argument("Expected four defense bytes");
                std::array<unsigned,4> values{};
                for (auto& value : values) value = number(argv[++i]);
                staged_input = values;
            }
            else if (option == "--shot-defenders-file") {
                if (++i >= argc || shot_file) throw std::invalid_argument("Expected one shot defense file");
                shot_file = argv[i];
            }
            else if (option == "--menu-input") {
                if (++i >= argc || menu_pressed) throw std::invalid_argument("Expected one --menu-input PRESSED");
                menu_pressed = number(argv[i]);
            }
            else if (option == "--advance-world-file") {
                if (++i >= argc || world_file) throw std::invalid_argument("Expected one world input file");
                world_file = argv[i];
            }
            else if (option == "--advance-observed-world-file") {
                if (++i >= argc || observed_world_file) throw std::invalid_argument("Expected one observed world input file");
                observed_world_file = argv[i];
            }
            else if (option == "--advance-observed-nmi-world-file") {
                if (i + 2 >= argc || observed_nmi_world_file)
                    throw std::invalid_argument("Expected one observed NMI world file and initial index");
                observed_nmi_world_file = argv[++i];
                observed_nmi_initial_index = number(argv[++i]);
            }
            else if (option == "--advance-observed-nmi-poll") {
                if (i + 2 >= argc || observed_nmi_poll_file)
                    throw std::invalid_argument("Expected one observed NMI poll file and initial index");
                observed_nmi_poll_file = argv[++i];
                observed_nmi_poll_index = number(argv[++i]);
            }
            else if (option == "--advance-observed-nmi-clock") {
                if (i + 2 >= argc || observed_nmi_clock_file)
                    throw std::invalid_argument("Expected one observed NMI clock file and initial index");
                observed_nmi_clock_file = argv[++i];
                observed_nmi_clock_index = number(argv[++i]);
            }
            else if (option == "--advance-observed-nmi-sequence") {
                if (i + 2 >= argc || observed_nmi_sequence_file)
                    throw std::invalid_argument("Expected one observed NMI sequence file and initial index");
                observed_nmi_sequence_file = argv[++i];
                observed_nmi_sequence_index = number(argv[++i]);
            }
            else if ((option == "--advance-observed-pass-movement" || option == "--advance-observed-field-movement")) {
                if (i+2>=argc || observed_pass_movement_file) throw std::invalid_argument("Expected pass movement events and initial index");
                observed_pass_movement_file=argv[++i];
                observed_pass_movement_index=number(argv[++i]);
                if (observed_pass_movement_index>255) throw std::invalid_argument("Random index must be a byte");
            }
            else if (option == "--advance-observed-ordinary-return") {
                if(i+3>=argc || ordinary_return_file)throw std::invalid_argument("Expected returned-control kind, events and index");
                ordinary_return_kind=argv[++i];ordinary_return_file=argv[++i];ordinary_return_index=number(argv[++i]);
                if((ordinary_return_kind!="poll" && ordinary_return_kind!="clock" && ordinary_return_kind!="world") || ordinary_return_index>255)
                    throw std::invalid_argument("Invalid returned-control kind or random index");
            }
            else if (option == "--resolve-ordinary-pass-flight-target") {
                if (++i>=argc || ordinary_pass_distance_file) throw std::invalid_argument("Expected one private pass distance table");
                ordinary_pass_distance_file=argv[i];
            }
            else if (option == "--resolve-player2-opponent-pass-target") {
                if(++i>=argc || player2_opponent_pass_distance_file)throw std::invalid_argument("Expected private pass distance table");
                player2_opponent_pass_distance_file=argv[i];
            }
            else if (option == "--advance-world") {
                if (i + 2 >= argc || world_input) throw std::invalid_argument("Expected one --advance-world HELD PRESSED");
                const auto held = number(argv[++i]);
                const auto pressed = number(argv[++i]);
                world_input = std::array<unsigned, 2>{held, pressed};
            }
            else if (option == "--ack-sampled-field-defense-prompt") {if(++i>=argc || sampled_field_defense_blink)throw std::invalid_argument("Expected captured defensive blink");sampled_field_defense_blink=number(argv[i]);}
            else if (option == "--ack-sampled-mixed-result4-pass") {if(run_sampled_mixed_pass)throw std::invalid_argument("Duplicate sampled mixed pass acknowledgement");run_sampled_mixed_pass=true;}
            else if (option == "--advance-sampled-mixed-result4") {if(run_sampled_mixed_result4)throw std::invalid_argument("Duplicate sampled defender result");run_sampled_mixed_result4=true;}
            else if (option == "--compare-sampled-mixed-defender") {if(run_sampled_mixed_compare)throw std::invalid_argument("Duplicate sampled defender comparison");run_sampled_mixed_compare=true;}
            else if (option == "--compare-third-return-defender") {if(run_third_return_defender)throw std::invalid_argument("Duplicate third-return defender comparison");run_third_return_defender=true;}
            else if (option == "--classify-third-return-defender") {if(run_third_return_classify)throw std::invalid_argument("Duplicate third-return defender classification");run_third_return_classify=true;}
            else if (option == "--advance-third-return-contact") {if(run_third_return_contact)throw std::invalid_argument("Duplicate third-return contact");run_third_return_contact=true;}
            else if (option == "--jitter-third-return-ball") {if(run_third_return_jitter)throw std::invalid_argument("Duplicate third-return jitter");run_third_return_jitter=true;}
            else if (option == "--recover-third-return-ball") {if(run_third_return_recover)throw std::invalid_argument("Duplicate third-return recovery");run_third_return_recover=true;}
            else if (option == "--begin-sampled-opponent-goal-restart") {if(run_sampled_goal_restart)throw std::invalid_argument("Duplicate sampled goal restart");run_sampled_goal_restart=true;}
            else if (option == "--ack-sampled-opponent-goal") {if(run_sampled_goal_presentation)throw std::invalid_argument("Duplicate sampled goal presentation");run_sampled_goal_presentation=true;}
            else if (option == "--prepare-sampled-opponent-goal") {if(run_sampled_opponent_goal)throw std::invalid_argument("Duplicate sampled goal");run_sampled_opponent_goal=true;}
            else if (option == "--compare-sampled-home-goalkeeper") {if(run_sampled_home_keeper)throw std::invalid_argument("Duplicate sampled keeper comparison");run_sampled_home_keeper=true;}
            else if (option == "--ack-sampled-keeper-overlay") {if(run_keeper_overlay)throw std::invalid_argument("Duplicate keeper overlay acknowledgement");run_keeper_overlay=true;}
            else if (option == "--poll-sampled-goalkeeper") {
                if(i+3>=argc || sampled_keeper_poll)throw std::invalid_argument("Expected goalkeeper input and two icon IDs");
                std::array<unsigned,3> values{};for(auto& v:values){v=number(argv[++i]);if(v>255)throw std::invalid_argument("Goalkeeper value exceeds byte");}sampled_keeper_poll=values;
            }
            else if (option == "--prepare-sampled-mixed-defender") {if(run_sampled_mixed_defender)throw std::invalid_argument("Duplicate sampled defender preparation");run_sampled_mixed_defender=true;}
            else if (option == "--prepare-sampled-field-contact-attack") {if(run_sampled_contact_attack)throw std::invalid_argument("Duplicate sampled contact preparation");run_sampled_contact_attack=true;}
            else if (option == "--ack-sampled-opponent-contact") {if(sampled_opponent_contact_ack)throw std::invalid_argument("Duplicate contact acknowledgement");sampled_opponent_contact_ack=true;}
            else if (option == "--continue-sampled-field-pass-control") {if(sampled_field_pass_control)throw std::invalid_argument("Duplicate pass control handoff");sampled_field_pass_control=true;}
            else if (option == "--begin-sampled-field-pass-flight") {
                if(i+3>=argc || sampled_field_pass_flight_file)throw std::invalid_argument("Expected velocity file and captured ball fractions");
                sampled_field_pass_flight_file=argv[++i];for(auto& value:sampled_field_pass_fractions)value=number(argv[++i]);
            }
            else if (option == "--begin-ordinary-pass-flight") {
                if(i+3>=argc || ordinary_pass_flight_file)throw std::invalid_argument("Expected velocity file and captured ball fractions");
                ordinary_pass_flight_file=argv[++i];
                for(auto& value:ordinary_pass_fractions) {value=number(argv[++i]);if(value>255)throw std::invalid_argument("Ball fractions must be bytes");}
            }
            else if (option == "--begin-player2-opponent-pass-flight") {
                if(i+3>=argc || player2_opponent_pass_flight_file)throw std::invalid_argument("Expected velocity file and captured ball fractions");
                player2_opponent_pass_flight_file=argv[++i];
                for(auto& value:player2_opponent_pass_fractions){value=number(argv[++i]);if(value>255)throw std::invalid_argument("Ball fractions must be bytes");}
            }
            else if (option == "--begin-postgoal-first-flight") {
                if(i+4>=argc || postgoal_first_flight_file)throw std::invalid_argument("Expected velocity file, fractions and captured distance");
                postgoal_first_flight_file=argv[++i];
                for(auto& value:postgoal_first_flight_values) { value=number(argv[++i]);if(value>255)throw std::invalid_argument("Flight value exceeds byte"); }
            }
            else if (option == "--advance-postgoal-first-flight") {
                if(run_postgoal_first_step)throw std::invalid_argument("Duplicate post-goal first flight step");
                run_postgoal_first_step=true;
            }
            else if (option == "--resolve-postgoal-first-flight-cell") {
                if(run_postgoal_first_callback)throw std::invalid_argument("Duplicate post-goal first flight callback");
                run_postgoal_first_callback=true;
            }
            else if (option == "--move-postgoal-opponent-runner") {
                if(run_postgoal_runner)throw std::invalid_argument("Duplicate post-goal runner movement");
                run_postgoal_runner=true;
            }
            else if (option == "--exchange-postgoal-opponent-carrier") {
                if(run_postgoal_exchange)throw std::invalid_argument("Duplicate post-goal carrier exchange");
                run_postgoal_exchange=true;
            }
            else if (option == "--begin-postgoal-return-flight") {
                if(++i>=argc || postgoal_return_flight_file)throw std::invalid_argument("Expected one velocity file for post-goal return flight");
                postgoal_return_flight_file=argv[i];
            }
            else if (option == "--advance-postgoal-return-flight") {
                if(run_postgoal_return_step)throw std::invalid_argument("Duplicate post-goal return flight step");
                run_postgoal_return_step=true;
            }
            else if (option == "--resolve-postgoal-return-flight-cell") {
                if(run_postgoal_return_callback)throw std::invalid_argument("Duplicate post-goal return flight callback");
                run_postgoal_return_callback=true;
            }
            else if (option == "--snap-postgoal-return-arrival") {
                if(run_postgoal_return_snap)throw std::invalid_argument("Duplicate post-goal return arrival snap");
                run_postgoal_return_snap=true;
            }
            else if (option == "--compare-postgoal-return-defender") {
                if(++i>=argc || postgoal_defender_compare_file)throw std::invalid_argument("Expected one post-goal defender comparison file");
                postgoal_defender_compare_file=argv[i];
            }
            else if (option == "--begin-postgoal-defender-result-wait") {
                if(run_postgoal_defender_wait)throw std::invalid_argument("Duplicate post-goal defender presentation wait");
                run_postgoal_defender_wait=true;
            }
            else if (option == "--advance-postgoal-defender-clock") {
                if(run_postgoal_defender_clock)throw std::invalid_argument("Duplicate post-goal defender clock");
                run_postgoal_defender_clock=true;
            }
            else if (option == "--finish-postgoal-return-defender") {
                if(run_postgoal_defender_done)throw std::invalid_argument("Duplicate post-goal defender cleanup");
                run_postgoal_defender_done=true;
            }
            else if (option == "--receive-postgoal-return-flight") {
                if(run_postgoal_return_received)throw std::invalid_argument("Duplicate post-goal return reception");
                run_postgoal_return_received=true;
            }
            else if (option == "--begin-postgoal-reception-wait") {
                if(run_postgoal_reception_wait)throw std::invalid_argument("Duplicate post-goal reception wait");
                run_postgoal_reception_wait=true;
            }
            else if (option == "--calculate-sampled-field-pass-target" || option == "--resolve-sampled-field-pass-target") {
                if (i+4>=argc || sampled_field_pass_target) throw std::invalid_argument("Expected distance table, recipient, target cell and counter");
                sampled_resolve_pass_target=option=="--resolve-sampled-field-pass-target";
                sampled_pass_distance_file=argv[++i];std::array<std::uint8_t,4> values{};
                for(unsigned j=0;j<3;++j)values[j]=number(argv[++i]);
                sampled_field_pass_target=values;
            }
            else if (option == "--capture-sampled-field-pass-target") {
                if (i+4>=argc || sampled_field_pass_target) throw std::invalid_argument("Expected captured recipient, destination, counter and distance");
                std::array<std::uint8_t,4> values{};for(auto& value:values)value=number(argv[++i]);sampled_field_pass_target=values;
            }
            else if (option == "--ack-sampled-field-ai-pass-handoff") { if(sampled_field_ai_pass_handoff)throw std::invalid_argument("Duplicate AI pass handoff");sampled_field_ai_pass_handoff=true; }
            else if (option == "--ack-sampled-field-ai-pass-presentation") {
                if (++i>=argc || sampled_field_ai_pass_field) throw std::invalid_argument("Expected captured pass field file");
                sampled_field_ai_pass_field=argv[i];
            }
            else if (option == "--advance-sampled-field-ai-dispatch") { if(sampled_field_ai_dispatch)throw std::invalid_argument("Duplicate AI dispatch");sampled_field_ai_dispatch=true; }
            else if (option == "--ack-sampled-field-ai-presentation") { if(sampled_field_ai_ack)throw std::invalid_argument("Duplicate AI presentation acknowledgement");sampled_field_ai_ack=true; }
            else if (option == "--capture-sampled-field-ai-preparation") {
                if (i + 2 >= argc || sampled_field_ai_prep) throw std::invalid_argument("Expected captured AI subtype and power");
                const auto ai_subtype=number(argv[++i]);const auto ai_power=number(argv[++i]);
                sampled_field_ai_prep=std::array<unsigned,2>{ai_subtype,ai_power};
            }
            else if (option == "--advance-sampled-home-shot-dispatch") {if(run_sampled_home_shot_dispatch)throw std::invalid_argument("Duplicate home shot dispatch");run_sampled_home_shot_dispatch=true;}
            else if (option == "--capture-sampled-home-shot-handoff") {if(i+1>=argc || sampled_home_shot_handoff_field)throw std::invalid_argument("Expected captured home shot field file");sampled_home_shot_handoff_field=argv[++i];}
            else if (option == "--advance-sampled-home-shot-contact") {if(run_sampled_home_shot_contact)throw std::invalid_argument("Duplicate home-shot contact clock");run_sampled_home_shot_contact=true;}
            else if (option == "--resolve-sampled-home-shot-defender") {if(run_sampled_home_shot_defender)throw std::invalid_argument("Duplicate home-shot defender resolution");run_sampled_home_shot_defender=true;}
            else if (option == "--capture-sampled-home-shot-defender") {
                if (i + 2 >= argc || sampled_home_shot_defender) throw std::invalid_argument("Expected home-shot defender action and subtype");
                const auto defender_action=number(argv[++i]);const auto defender_subtype=number(argv[++i]);
                sampled_home_shot_defender=std::array<std::uint8_t,2>{defender_action,defender_subtype};
            }
            else if (option == "--capture-sampled-field-ai-choice") {
                if (i + 2 >= argc || sampled_field_ai) throw std::invalid_argument("Expected captured AI action and subtype");
                const auto ai_action=number(argv[++i]);const auto ai_subtype=number(argv[++i]);
                sampled_field_ai=std::array<std::uint8_t,2>{ai_action,ai_subtype};
            }
            else if (option == "--capture-postgoal-opponent-choice") {
                if (i + 4 >= argc || postgoal_opponent_choice) throw std::invalid_argument("Expected action, subtype, recipient and target");
                std::array<std::uint8_t,4> values{};
                for(auto& value:values) { value=number(argv[++i]); }
                postgoal_opponent_choice=values;
            }
            else if (option == "--prepare-postgoal-opponent-action") {
                if(run_postgoal_opponent_prepare)throw std::invalid_argument("Duplicate post-goal opponent preparation");
                run_postgoal_opponent_prepare=true;
            }
            else if (option == "--begin-postgoal-opponent-wait") {
                if(run_postgoal_opponent_wait)throw std::invalid_argument("Duplicate post-goal opponent wait");
                run_postgoal_opponent_wait=true;
            }
            else if (option == "--ack-postgoal-opponent-action") {
                if(run_postgoal_opponent_handoff)throw std::invalid_argument("Duplicate post-goal opponent handoff");
                run_postgoal_opponent_handoff=true;
            }
            else if (option == "--advance-postgoal-opponent-clock") {
                if(run_postgoal_opponent_clock)throw std::invalid_argument("Duplicate post-goal opponent clock");
                run_postgoal_opponent_clock=true;
            }
            else if (option == "--dispatch-postgoal-opponent-action") {
                if(run_postgoal_opponent_dispatch)throw std::invalid_argument("Duplicate post-goal opponent dispatch");
                run_postgoal_opponent_dispatch=true;
            }
            else if (option == "--handoff-postgoal-opponent-flight") {
                if(run_postgoal_flight_handoff)throw std::invalid_argument("Duplicate post-goal flight handoff");
                run_postgoal_flight_handoff=true;
            }
            else if (option == "--poll-control") {
                if (i + 2 >= argc || poll_input) throw std::invalid_argument("Expected one --poll-control HELD PRESSED");
                const auto held = number(argv[++i]);
                const auto pressed = number(argv[++i]);
                poll_input = std::array<unsigned, 2>{held, pressed};
            }
            else if (option == "--advance-control-travel") {
                if (i + 3 >= argc || control_travel_input)
                    throw std::invalid_argument("Expected one --advance-control-travel HELD SPEED_LOW SPEED_HIGH");
                const auto held = number(argv[++i]);
                const auto low = number(argv[++i]);
                const auto high = number(argv[++i]);
                control_travel_input = std::array<unsigned, 3>{held, low, high};
            }
            else if (option == "--advance-profiled-control-travel") {
                if (++i >= argc || profiled_control_travel_input)
                    throw std::invalid_argument("Expected one --advance-profiled-control-travel HELD");
                profiled_control_travel_input = number(argv[i]);
            }
            else if (option == "--poll-sampled-human-pass-target") {
                if(i+2>=argc || poll_human_pass)throw std::invalid_argument("Expected one human pass HELD PRESSED");
                const auto held=number(argv[++i]);const auto pressed=number(argv[++i]);
                if(held>255 || pressed>255)throw std::invalid_argument("Human pass inputs must be bytes");
                poll_human_pass=std::array<unsigned,2>{held,pressed};
            }
            else if (option == "--poll-ordinary-human-pass-cursor") {
                if (i + 2 >= argc || poll_ordinary_pass) throw std::invalid_argument("Expected one ordinary pass HELD PRESSED");
                const auto held = number(argv[++i]);
                const auto pressed = number(argv[++i]);
                poll_ordinary_pass = std::array<unsigned, 2>{held, pressed};
            }
            else if (option == "--contact" || option == "--rewarded-contact" || option == "--defender" || option == "--advance" ||
                     option == "--defense-action" || option == "--defense-subtype" || option == "--capture") {
                if (++i >= argc) throw std::invalid_argument("Missing option value");
                if (option == "--capture") capture = argv[i];
                else if (option == "--contact" || option == "--rewarded-contact") {
                    if (code) throw std::invalid_argument("Choose one contact operation");
                    code = number(argv[i]); rewarded = option == "--rewarded-contact";
                }
                else if (option == "--defender") defender = number(argv[i]);
                else if (option == "--advance") elapsed = number(argv[i]);
                else if (option == "--defense-action") { action = number(argv[i]); defense_options = true; }
                else { subtype = number(argv[i]); defense_options = true; }
            } else throw std::invalid_argument("Unknown session option");
        }
        if (unsigned(bool(postgoal_opponent_choice)) + unsigned(run_postgoal_opponent_prepare) + unsigned(run_postgoal_opponent_wait) + unsigned(run_postgoal_opponent_handoff) + unsigned(run_postgoal_opponent_clock) + unsigned(run_postgoal_opponent_dispatch) + unsigned(run_postgoal_flight_handoff) + unsigned(bool(postgoal_first_flight_file)) + unsigned(bool(postgoal_return_flight_file)) + unsigned(run_postgoal_first_step) + unsigned(run_postgoal_first_callback) + unsigned(run_postgoal_runner) + unsigned(run_postgoal_exchange) + unsigned(run_postgoal_return_step) + unsigned(run_postgoal_return_callback) + unsigned(run_postgoal_return_snap) + unsigned(bool(postgoal_defender_compare_file)) + unsigned(run_postgoal_defender_wait) + unsigned(run_postgoal_defender_clock) + unsigned(run_postgoal_defender_done) + unsigned(run_postgoal_return_received) + unsigned(run_postgoal_reception_wait) + unsigned(run_sampled_goal_restart) + unsigned(run_sampled_goal_presentation) + unsigned(run_sampled_opponent_goal) + unsigned(run_sampled_home_keeper) + unsigned(run_keeper_overlay) + unsigned(bool(sampled_keeper_poll)) + unsigned(run_sampled_mixed_compare) + unsigned(run_third_return_defender) + unsigned(run_third_return_classify) + unsigned(run_third_return_contact) + unsigned(run_third_return_jitter) + unsigned(run_third_return_recover) + unsigned(run_sampled_mixed_result4) + unsigned(run_sampled_mixed_pass) + unsigned(run_sampled_mixed_defender) + unsigned(run_sampled_contact_attack) + unsigned(bool(sampled_field_defense_blink)) + unsigned(sampled_opponent_contact_ack) + unsigned(sampled_field_pass_control) + unsigned(bool(sampled_field_pass_flight_file)) + unsigned(bool(ordinary_pass_flight_file)) + unsigned(bool(player2_opponent_pass_flight_file)) + unsigned(bool(sampled_field_pass_target)) + unsigned(sampled_field_ai_pass_handoff) + unsigned(bool(sampled_field_ai_pass_field)) + unsigned(sampled_field_ai_dispatch) + unsigned(sampled_field_ai_ack) + unsigned(bool(sampled_field_ai_prep)) + unsigned(bool(sampled_field_ai)) + unsigned(bool(sampled_home_shot_defender)) + unsigned(run_sampled_home_shot_defender) + unsigned(run_sampled_home_shot_contact) + unsigned(run_sampled_home_shot_dispatch) + unsigned(bool(sampled_home_shot_handoff_field)) + unsigned(bool(code)) + unsigned(run_resume) + unsigned(bool(elapsed)) + unsigned(run_recovery) +
            unsigned(run_continue_recovery) + unsigned(bool(area_ordinary_facing)) + unsigned(bool(area_story_facing)) + unsigned(bool(area_flight_file)) + unsigned(bool(restart_flight_file)) + unsigned(run_area_ball_step) + unsigned(run_area_ball_cell) + unsigned(run_area_pass_received) + unsigned(run_area_pass_keeper) + unsigned(run_area_pass_announcement) + unsigned(run_area_pass_restore) + unsigned(run_area_pass_nonterminal) + unsigned(run_area_pass_next) + unsigned(run_area_pass_blocked) + unsigned(run_area_pass_terminal) + unsigned(run_area_pass_capture) + unsigned(run_area_pass_capture_control) + unsigned(run_area_pass_blocked_control) + unsigned(run_area_pass_resume) + unsigned(run_area_pass_recovery) + unsigned(run_area_pass_recover) + unsigned(bool(area_pass_capture_ack)) + unsigned(bool(area_pass_recovery_ack)) + unsigned(bool(area_pass_cost)) + unsigned(bool(area_pass_result_ack)) + unsigned(bool(area_pass_compare_file)) + unsigned(run_prepare_area_pass_keeper) + unsigned(bool(area_action4_ack)) + unsigned(run_area_action4_field_entry) + unsigned(run_area_action4_control_entry) + unsigned(run_area_action4_control_ready) + unsigned(run_area_action4_keeper) + unsigned(run_area_action4_keeper_stamina) + unsigned(run_area_action4_keeper_result_ack) + unsigned(run_area_action4_keeper_jitter) + unsigned(run_area_action4_keeper_restart) + unsigned(bool(area_action4_keeper_restart_prep)) + unsigned(bool(area_action4_restart_field)) + unsigned(bool(area_action4_restart_table)) + unsigned(run_area_action4_restart_power) + unsigned(run_area_action4_restart_clock) + unsigned(run_area_action4_restart_resume) + unsigned(run_area_action4_restart_dispatch) + unsigned(run_area_action4_restart_pass) + unsigned(run_area_action4_restart_pass_control) + unsigned(run_area_action4_result0_goal) + unsigned(run_area_action4_postgoal) + unsigned(run_sampled_loose_defender) + unsigned(run_compare_sampled_loose_defender) + unsigned(run_recover_sampled_loose_result2) + unsigned(run_sampled_result4_extra_time) + unsigned(run_recover_sampled_result4_action) + unsigned(bool(sampled_keeper_result4)) + unsigned(bool(sampled_result4_formation_file)) + unsigned(bool(sampled_result4_action)) + unsigned(bool(area_action4_keeper_result_action)) + unsigned(bool(area_action4_keeper_compare)) + unsigned(bool(area_action4_keeper_ack)) + unsigned(bool(area_action4_keeper_prep)) + unsigned(bool(area_action6_file)) + unsigned(bool(area_action6_race_file)) + unsigned(bool(area_action6_winner_ack)) + unsigned(run_area_action6_recover) + unsigned(bool(area_action6_recovery_ack)) + unsigned(run_area_action6_control) + unsigned(run_setup_control) + unsigned(bool(control_travel_input)) + unsigned(bool(profiled_control_travel_input)) + unsigned(bool(poll_input)) +
            unsigned(run_control_tick) + unsigned(resume_control_time) + unsigned(bool(world_input)) +
            unsigned(bool(world_file)) + unsigned(bool(observed_world_file)) + unsigned(bool(observed_nmi_world_file)) + unsigned(bool(observed_nmi_poll_file)) + unsigned(bool(observed_nmi_clock_file)) + unsigned(bool(observed_nmi_sequence_file)) + unsigned(bool(observed_pass_movement_file)) + unsigned(bool(ordinary_pass_distance_file)) + unsigned(bool(player2_opponent_pass_distance_file)) + unsigned(bool(ordinary_return_file)) + unsigned(bool(human_pass_recovery_field)) + unsigned(bool(human_race_recovery_file)) + unsigned(bool(ordinary_free_race_file)) + unsigned(bool(player2_timeout_race_file)) + unsigned(bool(player3_handoff_field)) + unsigned(bool(player3_race_file)) + unsigned(position_player3_winner) + unsigned(continue_player3_winner) + unsigned(bool(player5_defense)) + unsigned(bool(score24_dribble_defense)) + unsigned(prepare_player5_dribble) + unsigned(begin_player5_defenders) + unsigned(prepare_player5_defender) + unsigned(advance_player5_terminal) + unsigned(advance_player5_terminal_field) + unsigned(transfer_player5_possession) + unsigned(prepare_player5_result3_control) + unsigned(advance_player14_handoff) + unsigned(advance_player19_return_approach) + unsigned(advance_score23_handoff) + unsigned(bool(compare_player5_defender)) + unsigned(prepare_player3_defender) + unsigned(bool(compare_player3_defender)) + unsigned(advance_player3_contact) + unsigned(advance_player3_dispatch) + unsigned(run_open_action_menu) + unsigned(bool(menu_pressed)) +
            unsigned(run_prepare_basic_shot) + unsigned(run_reject_sampled_shot) + unsigned(begin_human_pass) + unsigned(begin_ordinary_human_pass) + unsigned(confirm_ordinary_human_pass) + unsigned(begin_ordinary_defenses) + unsigned(bool(ordinary_defense)) + unsigned(prepare_ordinary_pass) + unsigned(bool(ordinary_defender_variant)) + unsigned(bool(compare_first_ordinary_defender)) + unsigned(advance_first_ordinary_contact) + unsigned(prepare_next_ordinary_defender) + unsigned(bool(compare_next_ordinary_defender)) + unsigned(advance_next_ordinary_contact) + unsigned(advance_ordinary_dispatch_clock) + unsigned(advance_ordinary_ball) + unsigned(resolve_ordinary_ball) + unsigned(continue_ordinary_reception) + unsigned(position_ordinary_recipient) + unsigned(bool(ordinary_control_facing)) + unsigned(bool(ordinary_return_shot_defense)) + unsigned(bool(player3_one_two_defenses)) + unsigned(prepare_player3_one_two) + unsigned(prepare_player3_one_two_defender) + unsigned(advance_player3_one_two_contact) + unsigned(advance_player3_one_two_next_contact) + unsigned(advance_player3_one_two_terminal) + unsigned(jitter_player3_one_two) + unsigned(recover_player3_one_two) + unsigned(recover_player2_same_cell) + unsigned(bool(player2_opponent_action)) + unsigned(bool(player2_opponent_pass)) + unsigned(prepare_player2_opponent_pass) + unsigned(handoff_player2_opponent_pass) + unsigned(advance_player2_opponent_pass_flight) + unsigned(resolve_player2_opponent_pass_cell) + unsigned(snap_player2_opponent_pass_arrival) + unsigned(begin_player2_opponent_pass_defender) + unsigned(prepare_player2_opponent_pass_defender) + unsigned(bool(player2_opponent_pass_comparison_file)) + unsigned(restore_player2_opponent_pass_variant) + unsigned(advance_player2_opponent_defender_clock) + unsigned(finish_player2_opponent_defender) + unsigned(receive_player2_opponent_pass) + unsigned(prepare_player3_one_two_next) + unsigned(bool(compare_player3_one_two_next)) + unsigned(bool(compare_player3_one_two_defender)) + unsigned(prepare_ordinary_return_shot) + unsigned(compare_player7_shot) + unsigned(advance_player7_shot_contact) + unsigned(jitter_player7_shot) + unsigned(recover_player7_shot) + unsigned(bool(ordinary_return_shot_variant)) + unsigned(bool(ordinary_return_shot_comparison)) + unsigned(ordinary_return_shot_contact) + unsigned(ordinary_return_shot_dispatch) + unsigned(ordinary_return_flight_prepare) + unsigned(ordinary_return_flight_compare) + unsigned(ordinary_return_blocked_position) + unsigned(ordinary_return_blocked_clock) + unsigned(ordinary_return_blocked_jitter) + unsigned(ordinary_return_blocked_owner) + unsigned(ordinary_return_goal_area) + unsigned(ordinary_return_goal_menu) + unsigned(ordinary_return_goal_clock_entry) + unsigned(ordinary_return_goal_first_clock) + unsigned(ordinary_return_goal_dispatch) + unsigned(ordinary_return_goal_handoff) + unsigned(bool(ordinary_return_goal_area_file)) + unsigned(prepare_human_pass) + unsigned(prepare_score25_pass) + unsigned(bool(score25_pass_defenses)) + unsigned(ack_human_pass) + unsigned(bool(poll_human_pass)) + unsigned(bool(poll_ordinary_pass)) + unsigned(bool(shot_file)) + unsigned(bool(staged_input)) + unsigned(bool(dispatch_elapsed)) + unsigned(resume_shot_clock) + unsigned(run_selected_result) + unsigned(run_continue_selected) + unsigned(bool(selected_recovery_file)) + unsigned(bool(clearance_file)) + unsigned(bool(race_file)) + unsigned(run_continue_clearance) + unsigned(run_restart_route) + unsigned(run_restart_options) + unsigned(bool(restart_input)) + unsigned(run_attack_clock) + unsigned(run_resume_attack) + unsigned(bool(unopposed_attack)) + unsigned(run_approach) + unsigned(run_ball_step) + unsigned(bool(flight_file)) + unsigned(run_ball_cell) + unsigned(run_arrival) + unsigned(run_shot_recovery) + unsigned(run_keeper_entry) + unsigned(bool(stunned_thresholds)) + unsigned(bool(keeper_choice)) + unsigned(run_keeper_save) + unsigned(run_punch_recovery) + unsigned(bool(goal_baseline)) + unsigned(run_goal_restart) + unsigned(bool(kickoff_file)) + unsigned(bool(kickoff_receiver)) + unsigned(run_kickoff_ball) + unsigned(run_kickoff_handoff) + unsigned(run_keeper_area) + unsigned(bool(area_menu_facing)) + unsigned(bool(area_defense_blink)) + unsigned(run_area_defense_prompt) + unsigned(bool(area_defense_pressed)) + unsigned(run_prepare_area_defense) + unsigned(run_inspect_area_defense) + unsigned(run_open_area_special) + unsigned(bool(area_special_pressed)) + unsigned(run_resolve_area_special) + unsigned(run_redraw_area_special) + unsigned(run_continue_area_special) + unsigned(run_area_ai) + unsigned(run_area_attack) + unsigned(run_area_defense_entry) + unsigned(bool(area_announce_facing)) + unsigned(run_area_contact) + unsigned(run_area_clock) + unsigned(run_area_clock_resume) + unsigned(run_area_result_dispatch) + unsigned(run_area_result_recovery) + unsigned(bool(area_sequence_operation)) + unsigned(bool(area_prefix_elapsed)) + unsigned(resume_area_prefix) + unsigned(run_profiled_area_prefix) > 1)
            throw std::invalid_argument("Choose one initial operation");
        if (bool(code) != bool(defender) || (defense_options && !code))
            throw std::invalid_argument("Contact needs --contact and --defender");
        std::ifstream pack(argv[1], std::ios::binary), snapshot(argv[2], std::ios::binary);
        if (!pack || !snapshot) throw std::invalid_argument("Unable to open private content/session");
        const auto content_ptr = std::make_unique<captain::ShotContent>(captain::load_shot_content(pack));
        const auto& content = *content_ptr;
        if (!content.movement || !content.contact) throw std::invalid_argument("Session requires version5 contact/movement content");
        auto state_ptr = std::make_unique<captain::PhaseSessionState>(captain::load_phase_session(snapshot));
        auto& state = *state_ptr;
        std::cout << "Captain Majid native phase session; development checkpoint, incomplete match.\n";
        if (code) contact(state, content, *code, *defender, action, subtype, rewarded);
        if (run_resume) resume(state, content);
        if (run_recovery) recover(state, content);
        if (run_continue_recovery) continue_recovery(state);
        if (area_ordinary_facing) state=captain::continue_session_area_ordinary_recovery(state,*area_ordinary_facing);
        if (area_story_facing) state=captain::continue_session_area_story_recovery(state,*area_story_facing);
        if (area_flight_file) begin_area_flight(state,content,*area_flight_file,area_flight_input);
        if (restart_flight_file) { if(!content.movement)throw std::invalid_argument("Restart flight requires movement geometry"); state=captain::begin_session_area_action4_restart_flight(state,15,0,0,4,content.movement->geometry,read_ball_velocity(*restart_flight_file)); }
        if (run_area_ball_step) state=captain::advance_prepared_area_ball_cell(state).state;
        if (run_area_ball_cell) state=captain::resolve_session_area_ball_cell(state);
        if (run_area_pass_received) state=captain::continue_area_already_arrived(state);
        if (run_area_pass_announcement) state=captain::acknowledge_area_pass_defender_announcement(state);
        if (area_pass_cost) state=captain::prepare_area_pass_defender(state,static_cast<std::uint16_t>((*area_pass_cost)[0]|((*area_pass_cost)[1]<<8)));
        if (area_pass_compare_file) compare_area_pass(state,*area_pass_compare_file,area_pass_compare_values[0],area_pass_compare_values[1],area_pass_compare_values[2]);
        if (run_area_pass_restore) state=captain::restore_area_pass_ball_variant(state);
        if (area_pass_result_ack) state=captain::acknowledge_area_pass_result(state,(*area_pass_result_ack)[0],(*area_pass_result_ack)[1]);
        if (run_area_pass_nonterminal) {
            if(!content.contact || !content.experience)throw std::invalid_argument("Pass handler needs contact and experience content");
            state=captain::advance_area_pass_nonterminal(state,*content.contact,*content.experience);
        }
        if (run_area_pass_next) state=captain::advance_area_pass_defender(state);
        if (run_area_pass_resume) state=captain::resume_area_pass_added_time(state);
        if (run_area_pass_recovery) state=captain::enter_area_pass_blocked_recovery(state);
        exec_main_recovery_and_travel(
            state, content, run_area_pass_recover, run_area_pass_capture, std::nullopt);
        if (area_pass_recovery_ack) state=captain::continue_session_area_pass_blocked_recovery(state,(*area_pass_recovery_ack)[0],(*area_pass_recovery_ack)[1]);
        if (run_area_pass_blocked) {
            if(!content.experience)throw std::invalid_argument("Blocked pass requires experience content");
            state=captain::advance_area_pass_blocked(state,*content.experience);
        }
        if (run_area_pass_terminal) {
            if(!content.contact || !content.experience)throw std::invalid_argument("Pass terminal clock needs contact and experience content");
            state=captain::advance_area_pass_terminal(state,*content.contact,*content.experience);
        }
        if (area_pass_capture_ack) {
            if(!content.movement)throw std::invalid_argument("Captured pass continuation needs movement content");
            state=captain::continue_area_pass_capture(state,content.field_players,*content.movement,(*area_pass_capture_ack)[0],(*area_pass_capture_ack)[1]);
        }
        if (run_area_pass_capture_control) state=captain::prepare_session_area_pass_capture_control(state).state;
        if (run_area_pass_blocked_control) state=captain::prepare_session_area_pass_blocked_control(state).state;
        if (run_area_pass_keeper) state=captain::continue_area_pass_received(state);
        if (run_prepare_area_pass_keeper) state=captain::prepare_area_pass_keeper(state);
        if (area_action4_ack) state=captain::continue_session_area_action4(state,(*area_action4_ack)[0],(*area_action4_ack)[1],content.experience ? &*content.experience : nullptr);
        if (run_area_action4_field_entry) state=captain::begin_session_area_action4_encounters(state);
        if (run_area_action4_control_entry) state=captain::continue_session_area_action4_control(state);
        if (run_area_action4_control_ready) state=captain::prepare_session_area_action4_control(state).state;
        if (run_area_action4_keeper) state=captain::begin_session_area_action4_keeper(state);
        if (run_area_action4_keeper_stamina) state=captain::spend_session_area_action4_keeper_stamina(state);
        if (run_area_action4_keeper_result_ack) state=captain::acknowledge_session_area_action4_keeper_result(state);
        if (run_area_action4_keeper_jitter) state=captain::advance_session_area_action4_keeper_result1_jitter(state);
        if (run_area_action4_keeper_restart) state=captain::route_session_area_action4_keeper_result1_restart(state);
        if (run_area_action4_restart_power) state=captain::prepare_session_area_action4_restart_power(state,true,content);
        if (run_area_action4_restart_clock) state=captain::advance_session_area_action4_restart_clock(state).state;
        if (run_area_action4_restart_resume) state=captain::resume_session_area_action4_restart_added_time(state);
        if (run_area_action4_restart_dispatch) state=captain::dispatch_session_area_action4_restart(state);
        if (run_area_action4_restart_pass) state=captain::acknowledge_session_area_action4_restart_pass(state);
        if (run_area_action4_restart_pass_control) state=captain::prepare_session_area_action4_restart_pass_control(state).state;
        if (run_recover_sampled_loose_result2) { if(!content.contact || !content.experience)throw std::invalid_argument("Missing private clock or experience content");state=captain::recover_session_sampled_loose_shot_result2(state,*content.contact,*content.experience); }
        if (run_compare_sampled_loose_defender) { if(!content.flight)throw std::invalid_argument("Missing private flight comparison content");state=captain::compare_session_sampled_loose_shot_defender(state,19,*content.flight); }
        if (run_sampled_loose_defender) state=captain::prepare_session_sampled_loose_shot_defender(state);
        if (run_area_action4_postgoal) state=captain::continue_session_area_action4_keeper_result0_goal(state);
        if (run_area_action4_result0_goal) { if(!content.experience)throw std::invalid_argument("Result0 goal requires experience data");state=captain::prepare_session_area_action4_keeper_result0_goal(state,*content.experience); }
        exec_main_file_ops(
            state, content, area_action4_restart_table, area_action4_restart_field,
            sampled_result4_formation_file, std::nullopt, 0, std::nullopt, std::nullopt);
        if (run_recover_sampled_result4_action) {if(!content.experience)throw std::invalid_argument("Missing private experience content");state=captain::recover_session_sampled_keeper_result4_action(state,*content.experience);}
        if (run_sampled_result4_extra_time) state=captain::advance_session_sampled_keeper_result4_extra_time(state);
        if (sampled_result4_action) state=captain::prepare_session_sampled_keeper_result4_action(state,(*sampled_result4_action)[0],(*sampled_result4_action)[1],(*sampled_result4_action)[2],(*sampled_result4_action)[3],(*sampled_result4_action)[4]);
        if (sampled_keeper_result4) state=captain::route_session_sampled_keeper_result4(state,(*sampled_keeper_result4)[0]!=0,(*sampled_keeper_result4)[1]);
        if (area_action4_keeper_restart_prep) state=captain::prepare_session_area_action4_keeper_restart(state,(*area_action4_keeper_restart_prep)[0],(*area_action4_keeper_restart_prep)[1],(*area_action4_keeper_restart_prep)[2],(*area_action4_keeper_restart_prep)[3]);
        if (area_action4_keeper_result_action) {
            if(!content.experience)throw std::invalid_argument("Keeper result handler requires experience content");
            state=captain::continue_session_area_action4_keeper_result(state,*area_action4_keeper_result_action,*content.experience);
        }
        if (area_action4_keeper_compare) state=captain::compare_session_area_action4_keeper(state,static_cast<std::uint16_t>((*area_action4_keeper_compare)[0]),static_cast<std::uint8_t>((*area_action4_keeper_compare)[1]),static_cast<std::uint8_t>((*area_action4_keeper_compare)[2]),static_cast<std::uint8_t>((*area_action4_keeper_compare)[3]));
        if (area_action4_keeper_ack) state=captain::acknowledge_session_area_action4_keeper(state,(*area_action4_keeper_ack)[0],(*area_action4_keeper_ack)[1]);
        if (area_action4_keeper_prep) state=captain::prepare_session_area_action4_keeper(state,static_cast<std::uint16_t>((*area_action4_keeper_prep)[0] | ((*area_action4_keeper_prep)[1]<<8)),static_cast<std::uint16_t>((*area_action4_keeper_prep)[2] | ((*area_action4_keeper_prep)[3]<<8)));
        if (area_action6_file) continue_area_action6(state,*area_action6_file,area_action6_ack[0],area_action6_ack[1],content);
        if (area_action6_race_file) clearance_race_file(state,content,*area_action6_race_file,true);
        if (area_action6_winner_ack) state=captain::continue_session_area_action6_winner(state,(*area_action6_winner_ack)[0],(*area_action6_winner_ack)[1]);
        if (run_area_action6_recover) state=captain::advance_session_area_action6_recovery(state,content.field_players,*content.movement).state;
        if (area_action6_recovery_ack) state=captain::continue_session_area_action6_recovery(state,(*area_action6_recovery_ack)[0],(*area_action6_recovery_ack)[1]);
        if (run_area_action6_control) state=captain::prepare_session_area_action6_control(state).state;
        if (run_setup_control) setup_control(state);
        if (control_travel_input) {
            const auto& values = *control_travel_input;
            state = captain::advance_session_control_travel(state, static_cast<std::uint16_t>(values[1] | (values[2] << 8)),
                                                            static_cast<std::uint8_t>(values[0]));
            std::cout << "Advanced control travel only; no frame, random, audio or presentation work performed.\n";
        }
        exec_main_recovery_and_travel(state, content, false, false, profiled_control_travel_input);
        if (poll_input) poll_control(state, content, (*poll_input)[0], (*poll_input)[1]);
        if (run_control_tick || resume_control_time) advance_control(state, content, resume_control_time);
        if (world_input) advance_world(state, content, (*world_input)[0], (*world_input)[1]);
        if (world_file) advance_world_file(state, content, *world_file);
        if (observed_world_file) advance_observed_world_file(state, content, *observed_world_file);
        if (observed_nmi_world_file) advance_observed_nmi_world_file(
            state, content, *observed_nmi_world_file, static_cast<std::uint8_t>(observed_nmi_initial_index));
        if (observed_nmi_poll_file) advance_observed_nmi_poll_file(
            state, content, *observed_nmi_poll_file, static_cast<std::uint8_t>(observed_nmi_poll_index));
        if (observed_nmi_clock_file) advance_observed_nmi_clock_file(
            state, content, *observed_nmi_clock_file, static_cast<std::uint8_t>(observed_nmi_clock_index));
        if (observed_nmi_sequence_file) advance_observed_nmi_sequence_file(
            state, *observed_nmi_sequence_file, static_cast<std::uint8_t>(observed_nmi_sequence_index));
        if(ordinary_return_file) {
            if(ordinary_return_kind=="poll") advance_observed_nmi_poll_file(state,content,*ordinary_return_file,static_cast<std::uint8_t>(ordinary_return_index),true);
            else if(ordinary_return_kind=="clock") advance_observed_nmi_clock_file(state,content,*ordinary_return_file,static_cast<std::uint8_t>(ordinary_return_index),true);
            else advance_observed_nmi_world_file(state,content,*ordinary_return_file,static_cast<std::uint8_t>(ordinary_return_index),true);
        }
        exec_main_file_ops(
            state, content, std::nullopt, std::nullopt, std::nullopt,
            observed_pass_movement_file, observed_pass_movement_index,
            ordinary_pass_distance_file, player2_opponent_pass_distance_file);
        if (run_open_action_menu) open_action_menu(state, content);
        if (menu_pressed) menu_input(state, content, *menu_pressed);
        if (run_prepare_basic_shot) prepare_basic_shot(state, content);
        if (run_reject_sampled_shot) state=captain::acknowledge_sampled_unaffordable_shot(state,content.field_players,content.attack);
        if(begin_human_pass)state=captain::begin_sampled_human_pass_target(state);
        if(begin_ordinary_human_pass)state=captain::begin_ordinary_human_pass_target(state);
        if(confirm_ordinary_human_pass) {
            state=captain::confirm_ordinary_human_pass_target(state);
            std::cout << "Ordinary pass target confirmed | recipient " << unsigned(*state.ordinary_pass_recipient)
                      << " | cell " << unsigned(*state.human_pass_cursor) << "; no chooser, frame or presentation simulated.\n";
        }
        if(begin_ordinary_defenses) state=captain::begin_ordinary_pass_defense_selection(state);
        if(ordinary_defense) state=captain::record_ordinary_pass_defense(state,
            static_cast<std::uint8_t>((*ordinary_defense)[0]), static_cast<std::uint8_t>((*ordinary_defense)[1]),
            static_cast<std::uint8_t>((*ordinary_defense)[2]));
        if(prepare_ordinary_pass) state=captain::prepare_ordinary_pass(state,content.field_players,content.attack);
        if(ordinary_defender_variant) state=captain::prepare_first_ordinary_pass_defender(state,
            static_cast<std::uint8_t>(*ordinary_defender_variant),content.field_players,content.defense);
        if(compare_first_ordinary_defender) {
            if(!state.area_contact)throw std::invalid_argument("Missing ordinary pass contact");
            const auto& c=*compare_first_ordinary_defender;
            state=captain::compare_first_ordinary_pass_defender(state,captain::FieldComparisonSelection{
                static_cast<std::uint8_t>(4+state.area_contact->defense_action),static_cast<std::uint8_t>(c[0]),static_cast<std::uint8_t>(c[1]),bool(c[2]),
                {static_cast<std::uint8_t>(c[3]),static_cast<std::uint8_t>(c[4]),static_cast<std::uint8_t>(c[5]),static_cast<std::uint8_t>(c[6])}});
        }
        if(advance_first_ordinary_contact) {
            if (!content.contact || !content.experience) throw std::invalid_argument("Missing contact or experience content");
            state=captain::advance_first_ordinary_pass_contact(state,*content.contact,*content.experience);
        }
        if(prepare_next_ordinary_defender) state=captain::prepare_next_ordinary_pass_defender(state,content.field_players,content.defense);
        if(compare_next_ordinary_defender) {
            if(!state.area_contact)throw std::invalid_argument("Missing ordinary pass contact");
            const auto& c=*compare_next_ordinary_defender;
            state=captain::compare_next_ordinary_pass_defender(state,captain::FieldComparisonSelection{
                static_cast<std::uint8_t>(4+state.area_contact->defense_action),static_cast<std::uint8_t>(c[0]),static_cast<std::uint8_t>(c[1]),bool(c[2]),
                {static_cast<std::uint8_t>(c[3]),static_cast<std::uint8_t>(c[4]),static_cast<std::uint8_t>(c[5]),static_cast<std::uint8_t>(c[6])}});
        }
        if(advance_next_ordinary_contact) {
            if (!content.contact || !content.experience) throw std::invalid_argument("Missing contact or experience content");
            state=captain::advance_next_ordinary_pass_contact(state,*content.contact,*content.experience);
        }
        if(advance_ordinary_dispatch_clock) state=captain::advance_ordinary_pass_dispatch_clock(state);
        if(advance_ordinary_ball) state=captain::advance_ordinary_pass_ball_cell(state).state;
        if(resolve_ordinary_ball) state=captain::resolve_ordinary_pass_ball_cell(state);
        if(continue_ordinary_reception) state=captain::continue_ordinary_pass_reception(state);
        if(position_ordinary_recipient) state=captain::position_ordinary_pass_recipient(state);
        if(ordinary_control_facing) state=captain::continue_ordinary_pass_control(state,static_cast<std::uint8_t>(*ordinary_control_facing));
        if(player3_one_two_defenses) { const auto& a=*player3_one_two_defenses; state=captain::capture_player3_one_two_defenders(state,{static_cast<std::uint8_t>(a[0]),static_cast<std::uint8_t>(a[1]),static_cast<std::uint8_t>(a[2])}); }
        if(prepare_player3_one_two) state=captain::prepare_player3_one_two(state,content.field_players,content.attack).state;
        if(prepare_player3_one_two_defender) state=captain::prepare_player3_one_two_defender(state,content.field_players,content.defense);
        if(prepare_player3_one_two_next) state=captain::prepare_player3_one_two_next_defender(state,content.field_players,content.defense);
        if(compare_player3_one_two_next) { const auto& c=*compare_player3_one_two_next; state=captain::compare_player3_one_two_next_defender(state,captain::FieldComparisonSelection{14,static_cast<std::uint8_t>(c[0]),static_cast<std::uint8_t>(c[1]),bool(c[2]),{static_cast<std::uint8_t>(c[3]),static_cast<std::uint8_t>(c[4]),static_cast<std::uint8_t>(c[5]),static_cast<std::uint8_t>(c[6])}}); }
        if(advance_player3_one_two_contact) { if(!content.contact || !content.experience) throw std::invalid_argument("Missing one-two contact content"); state=captain::advance_player3_one_two_contact(state,*content.contact,*content.experience); }
        if(advance_player3_one_two_next_contact) { if(!content.contact || !content.experience) throw std::invalid_argument("Missing one-two contact content"); state=captain::advance_player3_one_two_next_contact(state,*content.contact,*content.experience); }
        if(advance_player3_one_two_terminal) { if(!content.contact) throw std::invalid_argument("Missing one-two terminal contact content"); state=captain::advance_player3_one_two_terminal_contact(state,*content.contact); }
        if(jitter_player3_one_two) state=captain::jitter_player3_one_two_ball(state);
        if(recover_player3_one_two) state=captain::recover_player3_one_two_ball(state);
        if(recover_player2_same_cell) state=captain::recover_player2_same_cell_pass(state);
        if(player2_opponent_action) state=captain::capture_player2_opponent_action(state,static_cast<std::uint8_t>(*player2_opponent_action));
        if(player2_opponent_pass) state=captain::capture_player2_opponent_pass(state,static_cast<std::uint8_t>((*player2_opponent_pass)[0]),static_cast<std::uint8_t>((*player2_opponent_pass)[1]));
        if(prepare_player2_opponent_pass) state=captain::prepare_player2_opponent_pass(state,content.field_players,content.attack);
        if(handoff_player2_opponent_pass) state=captain::handoff_player2_opponent_pass(state);
        if(advance_player2_opponent_pass_flight) state=captain::advance_player2_opponent_pass_flight(state).state;
        if(resolve_player2_opponent_pass_cell) state=captain::resolve_player2_opponent_pass_cell(state);
        if(snap_player2_opponent_pass_arrival) state=captain::snap_player2_opponent_pass_arrival(state);
        if(begin_player2_opponent_pass_defender) state=captain::begin_player2_opponent_pass_defender(state);
        if(prepare_player2_opponent_pass_defender) state=captain::prepare_player2_opponent_pass_defender(state,content.field_players,content.defense);
        if(player2_opponent_pass_comparison_file) state=captain::compare_player2_opponent_pass_defender(state,read_pass_comparison(*player2_opponent_pass_comparison_file));
        if(restore_player2_opponent_pass_variant) state=captain::restore_player2_opponent_pass_variant(state);
        if(advance_player2_opponent_defender_clock) { if(!content.contact || !content.experience) throw std::invalid_argument("Missing defender clock content"); state=captain::advance_player2_opponent_defender_clock(state,*content.contact,*content.experience); }
        if(finish_player2_opponent_defender) state=captain::finish_player2_opponent_defender(state);
        if(receive_player2_opponent_pass) state=captain::receive_player2_opponent_pass(state);
        if(compare_player3_one_two_defender) { const auto& c=*compare_player3_one_two_defender; state=captain::compare_player3_one_two_defender(state,captain::FieldComparisonSelection{13,static_cast<std::uint8_t>(c[0]),static_cast<std::uint8_t>(c[1]),bool(c[2]),{static_cast<std::uint8_t>(c[3]),static_cast<std::uint8_t>(c[4]),static_cast<std::uint8_t>(c[5]),static_cast<std::uint8_t>(c[6])}}); }
        if(ordinary_return_shot_defense) {
            const auto& choice=*ordinary_return_shot_defense;
            state=state.phase==captain::FieldSessionPhase::attack_choice_pending ?
                captain::record_player7_shot_defender(state,choice[0],choice[1],choice[2]) :
                captain::record_ordinary_return_shot_defense(state,choice[0],choice[1],choice[2]);
        }
        if(prepare_ordinary_return_shot) state=captain::prepare_ordinary_return_shot(state,content.field_players,content.attack).state;
        if(ordinary_return_shot_variant) state=state.phase==captain::FieldSessionPhase::attack_prepared ?
            captain::prepare_player7_shot_defender(state,static_cast<std::uint8_t>(*ordinary_return_shot_variant),content.field_players,content.defense) :
            captain::prepare_ordinary_return_shot_defender(state,static_cast<std::uint8_t>(*ordinary_return_shot_variant),content.field_players,content.defense);
        if(ordinary_return_shot_comparison) {
            const auto& c=*ordinary_return_shot_comparison;
            state=captain::compare_ordinary_return_shot_defender(state,captain::FieldComparisonSelection{1,
                static_cast<std::uint8_t>(c[0]),static_cast<std::uint8_t>(c[1]),bool(c[2]),
                {static_cast<std::uint8_t>(c[3]),static_cast<std::uint8_t>(c[4]),static_cast<std::uint8_t>(c[5]),static_cast<std::uint8_t>(c[6])}});
        }
        if(compare_player7_shot) state=captain::compare_player7_shot_defender(state,content.field_comparison);
        if(advance_player7_shot_contact) { if(!content.contact) throw std::invalid_argument("Missing contact content"); state=captain::advance_player7_shot_contact(state,*content.contact); }
        if(jitter_player7_shot) state=captain::jitter_player7_shot_ball(state);
        if(recover_player7_shot) state=captain::recover_player7_shot_ball(state);
        if(ordinary_return_shot_contact) {
            if(!content.contact || !content.experience)throw std::invalid_argument("Missing contact or experience content");
            state=captain::advance_ordinary_return_shot_contact(state,*content.contact,*content.experience);
        }
        if(ordinary_return_shot_dispatch) state=captain::advance_ordinary_return_shot_dispatch(state);
        if(ordinary_return_flight_prepare)state=captain::prepare_ordinary_return_flight_defender(state,content.field_players,content.defense);
        if(ordinary_return_flight_compare){if(!content.flight)throw std::invalid_argument("Missing private flight comparison content");state=captain::compare_ordinary_return_flight_defender(state,*content.flight);}
        if(ordinary_return_blocked_jitter)state=captain::jitter_ordinary_return_blocked_recovery(state);
        if(ordinary_return_blocked_owner)state=captain::choose_ordinary_return_blocked_recovery_owner(state);
        if(ordinary_return_goal_area)state=captain::prepare_ordinary_return_goal_area(state);
        if(ordinary_return_goal_menu)state=captain::open_ordinary_return_goal_area_menu(state);
        if(ordinary_return_goal_clock_entry)state=captain::begin_ordinary_return_goal_area_shot_clock(state);
        if(ordinary_return_goal_first_clock)state=captain::advance_ordinary_return_goal_area_shot_clock(state);
        if(ordinary_return_goal_dispatch){if(!content.contact)throw std::invalid_argument("Missing contact timing content");state=captain::advance_ordinary_return_goal_area_shot_dispatch(state,*content.contact);}
        if(ordinary_return_goal_handoff)state=captain::handoff_ordinary_return_goal_area_shot(state);
        if(ordinary_return_goal_area_file){std::ifstream input(*ordinary_return_goal_area_file);if(!input)throw std::invalid_argument("Unable to open private goal-area keeper content");state=captain::resolve_ordinary_return_goal_area(state,captain::load_goal_area_keeper_cells(input));}
        if(ordinary_return_blocked_position){if(!content.experience)throw std::invalid_argument("Missing experience content");state=captain::position_ordinary_return_blocked_shot(state,*content.experience);}
        if(ordinary_return_blocked_clock){if(!content.experience || !content.contact)throw std::invalid_argument("Missing clock or experience content");state=captain::advance_ordinary_return_blocked_shot_clock(state,*content.contact,*content.experience);}
        if(prepare_human_pass)state=captain::prepare_sampled_human_empty_pass(state,content.field_players,content.attack);
        if(score25_pass_defenses) {
            std::array<std::uint8_t,3> actions{},subtypes{};
            for(unsigned j=0;j<3;++j) {actions[j]=static_cast<std::uint8_t>((*score25_pass_defenses)[j]);subtypes[j]=static_cast<std::uint8_t>((*score25_pass_defenses)[j+3]);}
            state=captain::capture_sampled_score25_pass_defenses(state,actions,subtypes);
        }
        if(prepare_score25_pass)state=captain::prepare_sampled_score25_player7_pass(state,content.field_players,content.attack);
        if(prepare_player3_defender)state=captain::prepare_sampled_player3_pass_defender(state,content.field_players,content.defense);
        if(compare_player3_defender) {
            const auto& c=*compare_player3_defender;
            const captain::FieldComparisonSelection direct{5,static_cast<std::uint8_t>(c[0]),static_cast<std::uint8_t>(c[1]),bool(c[2]),
                {static_cast<std::uint8_t>(c[3]),static_cast<std::uint8_t>(c[4]),static_cast<std::uint8_t>(c[5]),static_cast<std::uint8_t>(c[6])}};
            state=captain::compare_sampled_player3_pass_defender(state,direct);
        }
        if(advance_player3_contact) {
            if(!content.contact || !content.experience)throw std::invalid_argument("Missing contact or experience content");
            state=captain::advance_sampled_player3_pass_contact(state,*content.contact,*content.experience);
        }
        if(advance_player3_dispatch)state=captain::advance_sampled_player3_pass_dispatch(state);
        if(position_player3_winner)state=captain::position_sampled_player3_pass_winner(state);
        if(continue_player3_winner)state=captain::continue_sampled_player3_pass_winner(state);
        if(player5_defense) {
            std::array<std::uint8_t,5> actions{},subtypes{};
            for(unsigned j=0;j<5;++j) {actions[j]=static_cast<std::uint8_t>((*player5_defense)[j]);subtypes[j]=static_cast<std::uint8_t>((*player5_defense)[j+5]);}
            state=captain::capture_sampled_player5_defense_choices(state,actions,subtypes);
        }
        if(score24_dribble_defense)state=captain::capture_sampled_score24_dribble_defense(state,
            static_cast<std::uint8_t>((*score24_dribble_defense)[0]),static_cast<std::uint8_t>((*score24_dribble_defense)[1]));
        if(prepare_player5_dribble)state=captain::prepare_sampled_player5_dribble(state,content.field_players,content.attack);
        if(begin_player5_defenders)state=captain::begin_sampled_player5_dribble_defenders(state);
        if(prepare_player5_defender)state=captain::prepare_sampled_player5_dribble_defender(state,content.field_players,content.defense);
        if(advance_player5_terminal) {
            if(!content.experience)throw std::invalid_argument("Player5 terminal needs experience content");
            state=captain::advance_sampled_player5_dribble_terminal(state,*content.contact,*content.experience);
        }
        if(advance_player5_terminal_field)state=captain::advance_sampled_player5_terminal_field(state,content.field_players,*content.movement);
        if(transfer_player5_possession) {
            const auto result=captain::transfer_sampled_player5_dribble_possession(state);
            state=result.state;std::cout << "Player " << unsigned(state.current.field.ball_owner) << " possession | side music request " << result.request_side_music << '\n';
        }
        if(prepare_player5_result3_control)state=captain::prepare_sampled_player5_result3_control(state).state;
        if(advance_player14_handoff)state=captain::advance_sampled_player14_pass_handoff(state,content.field_players,*content.movement);
        if(advance_score23_handoff)state=captain::advance_sampled_score23_pass_handoff(state,content.field_players,*content.movement);
        if(advance_player19_return_approach)state=captain::advance_sampled_player19_return_shot_approach(state,content.field_players,*content.movement);
        if(compare_player5_defender) {
            const auto& v=*compare_player5_defender;
            const captain::FieldComparisonSelection selected{static_cast<std::uint8_t>(state.action && state.action->action==0 ? 1 : 9),static_cast<std::uint8_t>(v[0]),static_cast<std::uint8_t>(v[1]),bool(v[2]),
                {static_cast<std::uint8_t>(v[3]),static_cast<std::uint8_t>(v[4]),static_cast<std::uint8_t>(v[5]),static_cast<std::uint8_t>(v[6])}};
            state=captain::compare_sampled_player5_dribble_defender(state,selected);
        }
        if(player3_handoff_field) {
            std::ifstream captured(*player3_handoff_field,std::ios::binary);
            if(!captured)throw std::invalid_argument("Cannot open captured player3 pass handoff field");
            state=captain::capture_sampled_player3_pass_handoff(state,captain::load_field_state(captured));
        }
        if(ack_human_pass)state=captain::acknowledge_sampled_human_empty_pass_handoff(state);
        if(human_pass_recovery_field) {
            std::ifstream captured(*human_pass_recovery_field,std::ios::binary);
            if(!captured)throw std::invalid_argument("Cannot open captured human pass recovery field");
            state=captain::capture_sampled_human_empty_pass_recovery(state,captain::load_field_state(captured));
        }
        if(poll_human_pass)state=captain::poll_sampled_human_pass_target(state,static_cast<std::uint8_t>((*poll_human_pass)[0]),static_cast<std::uint8_t>((*poll_human_pass)[1]));
        if (poll_ordinary_pass) {
            const auto result = captain::poll_ordinary_human_pass_cursor(state,
                static_cast<std::uint8_t>((*poll_ordinary_pass)[0]), static_cast<std::uint8_t>((*poll_ordinary_pass)[1]));
            state = result.state;
            std::cout << "Ordinary pass cursor | changed " << result.cursor_changed
                      << "; cursor presentation acknowledged, no frame or input timing simulated.\n";
        }
        if (shot_file) shot_defenders_file(state, content, *shot_file);
        if (staged_input) staged_defense(state,content,*staged_input);
        if (dispatch_elapsed) dispatch_shot(state,*dispatch_elapsed);
        if (resume_shot_clock) state = captain::resume_session_shot_clock(state);
        if (run_selected_result) resolve_shot_result(state,content);
        if (selected_recovery_file) recover_selected_file(state,content,*selected_recovery_file);
        if (run_continue_selected) state = captain::continue_session_selected_recovery(state);
        if (clearance_file) prepare_clearance_file(state,*clearance_file);
        if (race_file) clearance_race_file(state,content,*race_file);
        if (player3_race_file) clearance_race_file(state,content,*player3_race_file,false,true);
        if (human_race_recovery_file) clearance_race_file(state,content,*human_race_recovery_file,false,false,true);
        if (ordinary_free_race_file) clearance_race_file(state,content,*ordinary_free_race_file,false,false,false,true);
        if (player2_timeout_race_file) clearance_race_file(state,content,*player2_timeout_race_file,false,false,false,false,true);
        if (run_continue_clearance) state=captain::continue_session_clearance(state);
        if (unopposed_attack) state=captain::continue_prepared_session_attack(state,*content.contact,*unopposed_attack).state;
        if(flight_file)begin_ball_flight(state,content,*flight_file,flight_fractions[0],flight_fractions[1]);
        if(run_arrival)state=captain::continue_session_unopposed_arrival(state);
        if(kickoff_file)prepare_kickoff_formation(state,*kickoff_file,kickoff_side);
        if(kickoff_receiver)state=captain::prepare_session_kickoff_receiver(state,(*kickoff_receiver)[0],
            {(*kickoff_receiver)[1],(*kickoff_receiver)[2],(*kickoff_receiver)[3],(*kickoff_receiver)[4],(*kickoff_receiver)[5]});
        if(run_kickoff_handoff)state=captain::continue_prepared_session_kickoff(state);
        if(run_kickoff_ball)state=captain::prepare_session_kickoff_ball(state);
        if(run_goal_restart)state=captain::continue_prepared_goal_restart(state);
        if(goal_baseline)state=captain::prepare_session_scored_goal(state,{(*goal_baseline)[0],(*goal_baseline)[1],(*goal_baseline)[2]},content);
        if(run_keeper_save)state=captain::resolve_session_keeper_save(state,content).state;
        if(run_punch_recovery)state=captain::advance_session_keeper_punch_recovery(state,content.field_players,*content.movement).state;
        if(keeper_choice)state=captain::resolve_prepared_session_keeper(state,(*keeper_choice)[0],(*keeper_choice)[1],(*keeper_choice)[2],content);
        if(area_special_pressed)poll_area_special(state,content,*area_special_pressed);
        if(run_profiled_area_prefix)state=captain::advance_profiled_area_prefix_clock(state,content).state;
        if(area_prefix_elapsed)state=captain::advance_session_area_prefix_clock(state,*area_prefix_elapsed).state;
        if(resume_area_prefix)state=captain::resume_session_area_prefix_clock(state);
        if(area_sequence_operation){const auto result=*area_sequence_operation==1?captain::present_session_area_contact_result(state):*area_sequence_operation==2?captain::advance_session_area_defender(state):captain::skip_session_area_defender(state);state=result.state;for(const auto& r:result.presentation)std::cout<<"Presentation request "<<unsigned(r.kind)<<" | id "<<unsigned(r.id)<<" | slot "<<unsigned(r.slot)<<'\n';}
        if(run_area_clock){if(!content.contact)throw std::invalid_argument("Missing contact timing content");state=captain::advance_session_area_contact_clock(state,*content.contact).state;}
        if(run_area_clock_resume)state=captain::resume_session_area_contact_clock(state);
        if(run_area_contact)state=captain::resolve_session_area_defender(state,content);
        if(run_area_result_dispatch){const auto result=captain::advance_session_area_result_dispatch(state,content);state=result.state;std::cout<<"Area result dispatched | route "<<unsigned(result.route)<<" | reward "<<(result.reward?unsigned(result.reward->award):0u)<<" | possession sound request "<<result.request_possession_sound<<'\n';}
        if(run_area_result_recovery){const auto result=captain::advance_session_area_result_recovery(state,content.field_players,*content.movement);state=result.state;std::cout<<"Area recovery | owner "<<unsigned(state.current.field.ball_owner)<<" | side "<<unsigned(state.current.field.side)<<"\n";}
        if(area_announce_facing){const auto result=captain::announce_prepared_area_defenders(state,*area_announce_facing);state=result.state;for(const auto& r:result.presentation){std::cout<<"Presentation request "<<unsigned(r.kind)<<" | id "<<unsigned(r.id)<<" | slot "<<unsigned(r.slot)<<'\n';}}
        if(run_area_defense_entry){const auto entry=captain::begin_prepared_area_defense(state);state=entry.state;for(const auto& r:entry.presentation)std::cout<<"Presentation request "<<unsigned(r.kind)<<" | id "<<unsigned(r.id)<<" | slot "<<unsigned(r.slot)<<'\n';}
        if(run_area_attack)state=captain::prepare_session_area_attack(state,content);
        if(sampled_field_ai)state=captain::capture_sampled_field_ai_choice(state,(*sampled_field_ai)[0],(*sampled_field_ai)[1]);
        if(postgoal_opponent_choice)state=captain::capture_postgoal_opponent_choice(state,(*postgoal_opponent_choice)[0],(*postgoal_opponent_choice)[1],(*postgoal_opponent_choice)[2],(*postgoal_opponent_choice)[3]);
        if(run_postgoal_opponent_prepare)state=captain::prepare_postgoal_opponent_action(state,content.field_players,content.attack);
        if(run_postgoal_opponent_wait)state=captain::begin_postgoal_opponent_action_wait(state);
        if(run_postgoal_opponent_handoff)state=captain::acknowledge_postgoal_opponent_action(state);
        if(run_postgoal_opponent_clock)state=captain::advance_postgoal_opponent_clock(state);
        if(run_postgoal_opponent_dispatch)state=captain::dispatch_postgoal_opponent_action(state);
        if(run_postgoal_flight_handoff)state=captain::handoff_postgoal_opponent_flight(state);
        if(postgoal_first_flight_file) {
            if(!content.movement)throw std::invalid_argument("Missing movement geometry");
            const auto velocity=read_ball_velocity(*postgoal_first_flight_file);
            state=captain::begin_postgoal_opponent_first_flight(state,postgoal_first_flight_values[0],postgoal_first_flight_values[1],postgoal_first_flight_values[2],content.movement->geometry,velocity);
        }
        if(run_postgoal_first_step)state=captain::advance_postgoal_opponent_first_flight(state).state;
        if(run_postgoal_first_callback)state=captain::resolve_postgoal_opponent_first_flight_cell(state);
        if(run_postgoal_runner)state=captain::move_postgoal_opponent_runner(state);
        if(run_postgoal_exchange)state=captain::exchange_postgoal_opponent_carrier(state);
        if(postgoal_return_flight_file) {
            if(!content.movement)throw std::invalid_argument("Missing movement geometry");
            const auto velocity=read_ball_velocity(*postgoal_return_flight_file);
            state=captain::begin_postgoal_opponent_return_flight(state,content.movement->geometry,velocity);
        }
        if(run_postgoal_return_step)state=captain::advance_postgoal_opponent_return_flight(state).state;
        if(run_postgoal_return_callback)state=captain::resolve_postgoal_opponent_return_flight_cell(state);
        if(run_postgoal_return_snap)state=captain::snap_postgoal_opponent_return_arrival(state);
        if(postgoal_defender_compare_file)state=captain::compare_postgoal_return_defender(state,content.field_players,content.defense,read_pass_comparison(*postgoal_defender_compare_file));
        if(run_postgoal_defender_wait)state=captain::begin_postgoal_defender_result_wait(state);
        if(run_postgoal_defender_clock) {if(!content.contact)throw std::invalid_argument("Missing defender clock content");state=captain::advance_postgoal_defender_clock(state,*content.contact);}
        if(run_postgoal_defender_done)state=captain::finish_postgoal_return_defender(state);
        if(run_postgoal_return_received)state=captain::receive_postgoal_return_flight(state);
        if(run_postgoal_reception_wait)state=captain::begin_postgoal_return_reception_wait(state);
        if(sampled_home_shot_defender)state=captain::capture_sampled_home_shot_defender(state,(*sampled_home_shot_defender)[0],(*sampled_home_shot_defender)[1]);
        if(run_sampled_home_shot_defender)state=captain::resolve_sampled_home_shot_defender(state,content.field_players,content.defense,content.field_comparison);
        if(run_sampled_home_shot_contact) {
            if(!content.contact || !content.experience)throw std::invalid_argument("Missing contact or experience content");
            state=captain::advance_sampled_home_shot_contact(state,*content.contact,*content.experience);
        }
        if(run_sampled_home_shot_dispatch)state=captain::advance_sampled_home_shot_dispatch(state);
        if(sampled_home_shot_handoff_field) {
            std::ifstream captured(*sampled_home_shot_handoff_field,std::ios::binary);
            if(!captured)throw std::invalid_argument("Unable to open captured home shot field");
            state=captain::capture_sampled_home_shot_handoff(state,captain::load_field_state(captured));
        }
        if(sampled_field_ai_prep)state=captain::capture_sampled_field_ai_preparation(state,static_cast<std::uint8_t>((*sampled_field_ai_prep)[0]),static_cast<std::uint16_t>((*sampled_field_ai_prep)[1]));
        if(sampled_field_ai_ack)state=captain::acknowledge_sampled_field_ai_presentation(state);
        if(sampled_field_ai_dispatch)state=captain::advance_sampled_field_ai_dispatch(state);
        if(sampled_field_ai_pass_handoff)state=captain::acknowledge_sampled_field_ai_pass_handoff(state);
        if(sampled_field_pass_control)state=captain::continue_sampled_field_pass_control(state);
        if(run_sampled_contact_attack)state=captain::prepare_sampled_field_contact_attack(state,content.field_players,content.attack);
        if(run_sampled_mixed_defender)state=captain::prepare_sampled_mixed_defender(state,content.field_players,content.defense);
        if(run_sampled_mixed_compare)state=captain::compare_sampled_mixed_defender(state,content.field_comparison);
        if(run_third_return_defender)state=captain::compare_third_return_defender(state,content.field_players,content.defense,content.field_comparison);
        if(run_third_return_classify)state=captain::classify_third_return_defender(state);
        if(run_third_return_contact) {
            if(!content.contact || !content.experience)throw std::invalid_argument("Missing contact or experience content");
            state=captain::advance_third_return_contact(state,*content.contact,*content.experience);
        }
        if(run_third_return_jitter)state=captain::jitter_third_return_ball(state);
        if(run_third_return_recover)state=captain::recover_third_return_ball(state);
        if(run_sampled_mixed_result4)state=captain::advance_sampled_mixed_result4(state);
        if(run_sampled_mixed_pass)state=captain::acknowledge_sampled_mixed_result4_pass(state);
        if(run_sampled_home_keeper)state=captain::compare_sampled_home_goalkeeper(state,content);
        if(run_sampled_opponent_goal)state=captain::prepare_sampled_opponent_goal(state,content);
        if(run_sampled_goal_presentation)state=captain::acknowledge_sampled_opponent_goal_presentation(state);
        if(run_sampled_goal_restart)state=captain::begin_sampled_opponent_goal_restart(state);
        if(run_keeper_overlay) {const auto r=captain::acknowledge_sampled_goalkeeper_overlay(state);state=r.state;
          for(const auto& q:r.presentation)std::cout<<"Presentation request "<<unsigned(q.kind)<<" | id "<<unsigned(q.id)<<" | slot "<<unsigned(q.slot)<<'\n';}
        if(sampled_keeper_poll) {const auto r=captain::poll_sampled_goalkeeper_prompt(state,static_cast<std::uint8_t>((*sampled_keeper_poll)[0]),
          {static_cast<std::uint8_t>((*sampled_keeper_poll)[1]),static_cast<std::uint8_t>((*sampled_keeper_poll)[2])});state=r.state;
          for(const auto& q:r.presentation)std::cout<<"Presentation request "<<unsigned(q.kind)<<" | id "<<unsigned(q.id)<<" | slot "<<unsigned(q.slot)<<'\n';}
        if(sampled_opponent_contact_ack)state=captain::acknowledge_sampled_opponent_contact_presentation(state);
        if(sampled_field_defense_blink)state=captain::acknowledge_sampled_field_defense_prompt(state,*sampled_field_defense_blink);
        if(sampled_field_pass_target) {
            auto t=*sampled_field_pass_target;
            if(sampled_pass_distance_file) {
                std::ifstream table_file(*sampled_pass_distance_file,std::ios::binary);
                if(!table_file)throw std::invalid_argument("Unable to open pass distance table");
                const auto table=captain::read_pass_distance_content(table_file);
                if(sampled_resolve_pass_target) {
                    std::uint8_t x=0,y=0;
                    if(t[0]!=255) {
                        const auto& recipient=state.current.field.motion[captain::field_motion_index(static_cast<std::uint8_t>(t[0]))];
                        x=static_cast<std::uint8_t>(recipient.x>>8);y=static_cast<std::uint8_t>(recipient.y>>8);
                    }
                    t[1]=captain::resolve_pass_target_cell(static_cast<std::uint8_t>(t[0]),static_cast<std::uint8_t>(t[1]),x,y);
                }
                t[3]=captain::calculate_pass_distance(state.current.field.ball_x,state.current.field.ball_y,static_cast<std::uint8_t>(t[1]),table);
            }
            state=(state.phase==captain::FieldSessionPhase::sampled_player3_pass_handoff || state.phase==captain::FieldSessionPhase::sampled_score25_pass_handoff)
                ? captain::capture_sampled_player3_pass_target(state,t[0],t[1],t[2],t[3])
                : captain::capture_sampled_field_pass_target(state,t[0],t[1],t[2],t[3]);
        }
        if(sampled_field_pass_flight_file) {
            if(!content.movement)throw std::invalid_argument("Missing movement geometry");
            const auto velocity=read_ball_velocity(*sampled_field_pass_flight_file);
            state=captain::begin_sampled_field_pass_flight(state,sampled_field_pass_fractions[0],sampled_field_pass_fractions[1],content.movement->geometry,velocity);
        }
        if(ordinary_pass_flight_file) {
            if(!content.movement)throw std::invalid_argument("Missing movement geometry");
            const auto velocity=read_ball_velocity(*ordinary_pass_flight_file);
            state=captain::begin_ordinary_pass_flight(state,ordinary_pass_fractions[0],ordinary_pass_fractions[1],content.movement->geometry,velocity);
        }
        if(player2_opponent_pass_flight_file) {
            if(!content.movement)throw std::invalid_argument("Opponent20 pass flight requires movement geometry");
            const auto velocity=read_ball_velocity(*player2_opponent_pass_flight_file);
            state=captain::begin_player2_opponent_pass_flight(state,player2_opponent_pass_fractions[0],player2_opponent_pass_fractions[1],content.movement->geometry,velocity);
        }
        if(sampled_field_ai_pass_field) {
            std::ifstream captured(*sampled_field_ai_pass_field,std::ios::binary);
            if(!captured)throw std::invalid_argument("Cannot open captured pass field");
            state=captain::acknowledge_sampled_field_ai_pass_presentation(state,captain::load_field_state(captured));
        }
        if(run_area_ai){if(!content.ai_area_choice)throw std::invalid_argument("Missing private AI content");state=captain::choose_session_area_action(state,*content.ai_area_choice);}
        if(run_continue_area_special)continue_area_special(state,content);
        if(run_redraw_area_special)redraw_area_special(state,content);
        if(run_resolve_area_special)resolve_area_special(state,content);
        if(run_open_area_special)open_area_special(state,content);
        if(run_inspect_area_defense)inspect_area_defense(state,content);
        if(run_prepare_area_defense)prepare_area_defense(state,content);
        if(area_defense_pressed)poll_area_defense(state,content,*area_defense_pressed);
        if(run_area_defense_prompt)open_area_defense_prompt(state,content);
        if(area_defense_blink)state=captain::begin_keeper_area_defense(state,static_cast<std::uint8_t>(*area_defense_blink));
        if(area_menu_facing)open_keeper_area_menu(state,content,*area_menu_facing);
        if(run_keeper_area)state=captain::prepare_session_keeper_area(state);
        if(run_keeper_entry)state=captain::prepare_session_keeper_entry(state);
        if(stunned_thresholds)state=captain::resolve_session_stunned_keeper(state,*stunned_thresholds);
        if(run_shot_recovery)state=captain::advance_session_shot_loose_recovery(state,content.field_players,*content.movement).state;
        if(run_ball_cell)state=captain::resolve_session_ball_cell(state);
        if(run_ball_step)state=captain::advance_prepared_session_ball_cell(state).state;
        if (run_approach) {
            if (!content.approach) throw std::invalid_argument("Missing shot approach content");
            state=captain::prepare_session_shot_approach(state,*content.approach).state;
        }
        if (run_attack_clock) state=captain::continue_prepared_session_attack(state,*content.contact).state;
        if (run_resume_attack) state=captain::resume_session_attack_clock(state);
        if (run_restart_options) state=captain::open_prepared_restart_options(state).state;
        if (restart_input) state=captain::poll_prepared_restart_options(state,(*restart_input)[0],(*restart_input)[1]).state;
        if (run_restart_route) state=captain::route_session_selected_restart(state).state;
        if (elapsed) advance(state, content, *elapsed);
        show(state);
        if (!capture.empty()) save(capture, state);
        if (!interactive) return 0;
        return run_interactive_session(state, content);
    } catch (const std::exception& error) {
        std::cerr << "Phase session stopped: " << error.what() << '\n';
        return 1;
    }
}
