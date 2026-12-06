#include "captain/match_client.hpp"
#include "captain/period_session.hpp"
#include "captain/home_area_shot_session.hpp"
#include "captain/opponent_area_shot_session.hpp"
#include "captain/classic_keeper_event_tail.hpp"
#include "captain/classic_keeper_event_recovery.hpp"
#include "captain/classic_keeper_control_session.hpp"
#include "captain/classic_direct_keeper_session.hpp"
#include "captain/classic_direct_keeper_result.hpp"
#include "captain/keeper_outcome_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/special_flight_session.hpp"
#include "captain/field_encounter_session.hpp"
#include "captain/boundary_restart_session.hpp"
#include <limits>
#include <stdexcept>

namespace captain {
namespace {
bool is_saved_home_area_opening_pending(const PhaseSessionState& state) noexcept {
 return state.lifecycle && !state.boundary_restart &&
  state.phase==FieldSessionPhase::keeper_area_prepared &&
  !state.current.field.side && state.action &&
  (state.action->menu_route==1 || state.action->menu_route==2);
}
bool is_action6_area_sequence_pending(const PhaseSessionState& state) noexcept {
 const auto phase=state.phase;
 return !state.boundary_restart && state.action &&
  (state.action->action==6 || (state.action->action==4 && state.lifecycle && !state.current.field.side)) &&
  state.action->menu_route==2 && state.area_ai_target &&
  phase>=FieldSessionPhase::keeper_area_ai_chosen &&
  phase<=FieldSessionPhase::keeper_area_recovery_ready;
}
bool is_action6_area_acknowledgement_phase(FieldSessionPhase phase) noexcept {
 return phase==FieldSessionPhase::keeper_area_defense_entry ||
  phase==FieldSessionPhase::keeper_area_contact_clock_done ||
  phase==FieldSessionPhase::keeper_area_contact_added_time ||
  phase==FieldSessionPhase::keeper_area_prefix_added_time ||
  phase==FieldSessionPhase::keeper_area_attack_continuation;
}
bool is_area_action6_sequence_pending(const PhaseSessionState& state) noexcept {
 const auto phase=state.phase;
 return !state.boundary_restart && state.action && state.action->action==6 &&
  state.action->menu_route==2 && state.area_ai_target &&
  (phase==FieldSessionPhase::area_action6_destination_pending ||
   phase==FieldSessionPhase::area_action6_race_winner ||
   phase==FieldSessionPhase::area_action6_race_timeout ||
   phase==FieldSessionPhase::area_action6_control_pending ||
   phase==FieldSessionPhase::area_action6_recovered_owner ||
   phase==FieldSessionPhase::area_action6_recovered_control ||
   phase==FieldSessionPhase::area_action6_control_ready);
}
bool is_area_action6_acknowledgement_phase(FieldSessionPhase phase) noexcept {
 return phase==FieldSessionPhase::area_action6_race_winner ||
  phase==FieldSessionPhase::area_action6_race_timeout ||
  phase==FieldSessionPhase::area_action6_recovered_owner;
}
bool is_lifecycle_field_encounter_numeric_phase(FieldSessionPhase phase) noexcept {
 switch(phase) {
 case FieldSessionPhase::field_defense_menu:
 case FieldSessionPhase::field_attack_prepared:
 case FieldSessionPhase::field_contact_ready:
 case FieldSessionPhase::field_contact_prepared:
 case FieldSessionPhase::field_contact_compared:
 case FieldSessionPhase::field_prefix_done:
 case FieldSessionPhase::field_dispatch_ready:
 case FieldSessionPhase::field_ball_recovery:
 case FieldSessionPhase::field_action_handoff:
 case FieldSessionPhase::attack_clock_added_time:
 case FieldSessionPhase::shot_approach_ready:
 case FieldSessionPhase::shot_flight_pending:
 case FieldSessionPhase::ball_advance_ready:
 case FieldSessionPhase::ball_cell_callback:
 case FieldSessionPhase::shot_loose_recovery:
 case FieldSessionPhase::shot_keeper_entry:
 case FieldSessionPhase::stunned_keeper_pending:
 case FieldSessionPhase::keeper_possession:
 case FieldSessionPhase::keeper_outlet_entry:
 case FieldSessionPhase::ordinary_pass_flight_ready:
 case FieldSessionPhase::ordinary_pass_flight_callback:
 case FieldSessionPhase::ordinary_pass_flight_target:
  return true;
 default:
  return false;
 }
}
}
std::optional<MatchActionMenuView> match_action_menu_view(const PhaseSessionState& s,const ShotContent& content) {
 const auto phase=s.phase;
 if(!s.action || (phase!=FieldSessionPhase::human_action_menu && phase!=FieldSessionPhase::restart_action_poll &&
    phase!=FieldSessionPhase::restart_goal_foul_choice))return std::nullopt;
 if(is_saved_classic_direct_keeper(s) && s.current.field.side) {
  if(!content.direct_keeper_flow || !content.direct_keeper_flow->human_keeper_directions)return std::nullopt;
  return MatchActionMenuView{*content.direct_keeper_flow->human_keeper_directions,ClassicActionMenuKind::area_keeper_defense};
 }
 if(!content.action_menu || s.action->menu_route>=content.action_menu->directions.size())return std::nullopt;
 return MatchActionMenuView{content.action_menu->directions[s.action->menu_route],
  phase==FieldSessionPhase::restart_goal_foul_choice && s.current.field.side?
   ClassicActionMenuKind::keeper_save:ClassicActionMenuKind::attack};
}
bool classic_host_can_step(const PhaseSessionState& s,std::uint8_t pressed) noexcept {
 if(!s.lifecycle)return true;
 if(s.lifecycle->stage==ClassicMatchLifecycleStage::ending)return false;
 return s.phase!=FieldSessionPhase::match_result_pending || !s.campaign || !s.campaign->last_result ||
  s.campaign->last_result->stage!=ClassicCompletedMatchStage::summary || (pressed&128u)!=0;
}
void ClientButtons::press(std::uint8_t mask) {
 pressed_=static_cast<std::uint8_t>(pressed_ | (mask & ~held_));
 held_=static_cast<std::uint8_t>(held_ | mask);
}
void ClientButtons::release(std::uint8_t mask) { held_=static_cast<std::uint8_t>(held_ & ~mask); }
void ClientButtons::cancel(std::uint8_t mask) {
 release(mask);
 pressed_=static_cast<std::uint8_t>(pressed_ & ~mask);
 pending_direction_=static_cast<std::uint8_t>(pending_direction_ & ~mask);
}
void ClientButtons::clear() {
 held_=pressed_=pending_direction_=0;
 movement_player_.reset();
}
ClientButtonSample ClientButtons::take() { const ClientButtonSample sample{static_cast<std::uint8_t>(held_ | pressed_),pressed_};pressed_=0;return sample; }

std::optional<std::uint8_t> open_play_player(const MatchRuntimeState& state) {
 const auto& session=state.session;
 switch(session.phase) {
 case FieldSessionPhase::control_ready:
 case FieldSessionPhase::control_clock_pending:
 case FieldSessionPhase::field_round_pending:
 case FieldSessionPhase::ai_cell_decision: break;
 default: return std::nullopt;
 }
 if(!session.control)return std::nullopt;
 const auto& field=session.current.field;
 const auto player=field.side==0 ? field.ball_owner : session.control->controlled_player;
 return player>=1 && player<=10 ? std::optional<std::uint8_t>{player} : std::nullopt;
}

ClientButtonSample ClientButtons::take(const MatchRuntimeState& state) {
 const auto player=open_play_player(state);
 const auto side=state.session.current.field.side;
 auto sample=take();
 if(!player || player!=movement_player_ || side!=movement_side_ || (sample.held&64u) || (sample.pressed&128u))
  pending_direction_=0;
 movement_player_=player;
 movement_side_=side;
 if(!player || (sample.held&64u) || (sample.pressed&128u))return sample;

 // Keep taps in the window until the core reaches its next movement tick.
 // A currently held direction takes precedence over an older tap on that axis.
 for(const unsigned axis:{3u,12u}) {
  if(sample.held&axis)
   pending_direction_=static_cast<std::uint8_t>((pending_direction_&~axis)|(sample.held&axis));
 }
 if(state.session.phase==FieldSessionPhase::control_ready && !state.session.control->decision_timer) {
  sample.held=static_cast<std::uint8_t>(sample.held|pending_direction_);
  pending_direction_=0;
 }
 return sample;
}

bool is_placeholder_presentation_pending(FieldSessionPhase phase) {
 return phase==FieldSessionPhase::route1_shot_presentation_pending || phase==FieldSessionPhase::route1_defender_presentation_pending ||
  phase==FieldSessionPhase::restart_contact_prepared || phase==FieldSessionPhase::restart_contact_result;
}
bool is_placeholder_presentation_pending(const PhaseSessionState& state) {
 if(is_saved_classic_direct_keeper(state)) {
   if(state.phase==FieldSessionPhase::direct_keeper_menu_pending ||
      state.phase==FieldSessionPhase::direct_keeper_result_pending)return true;
  if(state.phase!=FieldSessionPhase::attack_choice_pending)return false;
  if(state.current.field.side)return true;
  const auto* menu=state.special_move_context && state.special_move_context->menu?&*state.special_move_context->menu:nullptr;
  return menu && ((state.action->action==0 && menu->stage==SpecialMoveMenuStage::normalized) ||
   (state.action->action==2 && menu->stage==SpecialMoveMenuStage::inspected));
 }
 if(is_classic_direct_keeper_result(state)) {
  const auto p=state.phase;
  return p==FieldSessionPhase::stunned_keeper_decided ||
   p==FieldSessionPhase::direct_keeper_dribble_result_pending ||
   p==FieldSessionPhase::goal_celebration_pending ||
   p==FieldSessionPhase::keeper_outlet_pending;
 }
 if(state.lifecycle && state.boundary_restart && state.phase==FieldSessionPhase::keeper_area_prepared)return false;
 if(is_classic_keeper_control(state))return true;
 if(state.lifecycle && (state.phase==FieldSessionPhase::area_action4_control_pending ||
    state.phase==FieldSessionPhase::area_action4_encounters_pending) &&
    (is_opponent_area_shot_session_continuation(state) || is_home_area_shot_continuation_state(state)))return true;
 if(is_classic_keeper_event_recovery(state))return state.phase==FieldSessionPhase::keeper_event_race_timeout;
 if(is_classic_keeper_event_tail(state))return state.phase==FieldSessionPhase::keeper_event_contact_compared ||
  state.phase==FieldSessionPhase::keeper_event_contact_added_time;
 if(is_saved_classic_away_area_menu(state) && state.phase==FieldSessionPhase::keeper_area_prepared)return true;
 if(is_saved_home_area_opening_pending(state))
  return true;
 if(is_action6_area_sequence_pending(state))
  return is_action6_area_acknowledgement_phase(state.phase);
 if(is_area_action6_sequence_pending(state))
  return is_area_action6_acknowledgement_phase(state.phase);
 if(state.lifecycle && state.phase==FieldSessionPhase::recovered_owner && !state.ball_trajectory &&
    !state.boundary_restart && state.action && state.action->menu_route==3 && state.keeper_menu_action &&
    (*state.keeper_menu_action==5 || *state.keeper_menu_action==6) &&
    !in_field_goal_area(state.current.field.ball_x,state.current.field.ball_y))return true;
 if(state.lifecycle && state.phase==FieldSessionPhase::match_result_pending)
  return state.campaign && state.campaign->last_result && state.campaign->last_result->stage==ClassicCompletedMatchStage::summary;
 if(state.lifecycle && !state.boundary_restart && state.phase==FieldSessionPhase::kickoff_ball_placed)return true;
 if(state.original_penalty)return classic_original_penalty_needs_acknowledgement(state);
 if(state.lifecycle && is_classic_period_session_phase(state.phase) &&
    state.phase!=FieldSessionPhase::penalty_shootout_pending)return true;
 return is_placeholder_presentation_pending(state.phase);
}
MatchInput client_input(const MatchRuntimeState& state,std::uint8_t held,std::uint8_t pressed,bool acknowledge_placeholder) {
 if(state.last_sequence==std::numeric_limits<std::uint64_t>::max())throw std::overflow_error("Input sequence exhausted");
 MatchInput input{MatchInputKind::tick,state.last_sequence+1,held,pressed};
 const auto phase=state.session.phase;
 if(state.session.lifecycle && phase==FieldSessionPhase::goal_area_action) {
  input.held=input.pressed=0;return input;
 }
 if(is_saved_classic_direct_keeper(state.session)) {
  const bool choosing=phase==FieldSessionPhase::attack_choice_pending && state.session.special_move_context &&
   state.session.special_move_context->menu && state.session.special_move_context->menu->stage==SpecialMoveMenuStage::choosing;
  if(phase!=FieldSessionPhase::human_action_menu && phase!=FieldSessionPhase::ordinary_human_pass_target && !choosing)input.held=input.pressed=0;
  if(is_placeholder_presentation_pending(state.session) && acknowledge_placeholder)
   input.kind=MatchInputKind::presentation_complete;
  return input;
 }
 if(is_classic_direct_keeper_result(state.session)) {
  input.held=input.pressed=0;
  if(is_placeholder_presentation_pending(state.session) && acknowledge_placeholder)
   input.kind=MatchInputKind::presentation_complete;
  return input;
 }
 if(state.session.lifecycle && phase==FieldSessionPhase::keeper_area_recovered_owner &&
    !state.session.boundary_restart && !state.session.ball_trajectory &&
    !state.session.area_contact && !state.session.area_defense && !state.session.keeper_area) {
  input.held=input.pressed=0;return input;
 }
 if(state.session.lifecycle && phase==FieldSessionPhase::recovered_owner &&
    is_session_keeper_outcome_handoff(state.session) &&
    in_field_goal_area(state.session.current.field.ball_x,state.session.current.field.ball_y)) {
  input.held=input.pressed=0;return input;
 }
 if(state.session.lifecycle && phase==FieldSessionPhase::recovered_owner && !state.session.ball_trajectory &&
    !state.session.boundary_restart && state.session.action && state.session.action->menu_route==3 &&
    state.session.keeper_menu_action && (*state.session.keeper_menu_action==5 || *state.session.keeper_menu_action==6) &&
    !in_field_goal_area(state.session.current.field.ball_x,state.session.current.field.ball_y)) {
  input.held=input.pressed=0;
  if(acknowledge_placeholder)input.kind=MatchInputKind::presentation_complete;
  return input;
 }
 if(state.session.lifecycle && state.session.boundary_restart && phase==FieldSessionPhase::keeper_area_prepared) {
  input.held=input.pressed=0;return input;
 }
 if(state.session.lifecycle && phase==FieldSessionPhase::keeper_interaction) {
  input.held=input.pressed=0;return input;
 }
 if(is_saved_home_area_opening_pending(state.session))
 {
  input.held=input.pressed=0;
  if(acknowledge_placeholder)input.kind=MatchInputKind::presentation_complete;
  return input;
 }
 if(state.session.lifecycle && phase==FieldSessionPhase::match_result_pending) {
  input.held=input.pressed=0;
  if(is_placeholder_presentation_pending(state.session) && acknowledge_placeholder)input.kind=MatchInputKind::presentation_complete;
  return input;
 }
 if(is_saved_classic_away_area_menu(state.session) &&
    !(state.session.special_move_context && state.session.special_move_context->menu)) {
  if(phase==FieldSessionPhase::keeper_area_prepared) {
   input.held=input.pressed=0;
   if(acknowledge_placeholder)input.kind=MatchInputKind::presentation_complete;
  } else if(phase!=FieldSessionPhase::keeper_area_defense_ready && phase!=FieldSessionPhase::keeper_area_defense_poll)
   input.held=input.pressed=0;
  return input;
 }
 if(state.session.lifecycle && !state.session.boundary_restart && phase>=FieldSessionPhase::goal_kickoff_pending &&
    phase<=FieldSessionPhase::kickoff_control_pending) {
  input.held=input.pressed=0;
  if(phase==FieldSessionPhase::kickoff_ball_placed && acknowledge_placeholder)input.kind=MatchInputKind::presentation_complete;
  return input;
 }
 if(state.session.original_penalty) {
  if(classic_original_penalty_needs_buttons(state.session))return input;
  input.held=input.pressed=0;
  if(classic_original_penalty_needs_acknowledgement(state.session) && acknowledge_placeholder)
   input.kind=MatchInputKind::presentation_complete;
  return input;
 }
 if(phase==FieldSessionPhase::penalty_shootout_pending) {input.held=input.pressed=0;return input;}
 const bool period_end=is_classic_period_end_phase(phase);
 if(state.session.lifecycle && (period_end || is_classic_period_session_phase(phase))) {
  input.held=input.pressed=0;
  if(!period_end && acknowledge_placeholder)input.kind=MatchInputKind::presentation_complete;
  return input;
 }
 if(is_classic_keeper_event_tail(state.session) || is_classic_keeper_event_recovery(state.session) || is_classic_keeper_control(state.session)) {
  input.held=input.pressed=0;
  if(acknowledge_placeholder && (phase==FieldSessionPhase::keeper_event_contact_compared ||
      phase==FieldSessionPhase::keeper_event_contact_added_time || phase==FieldSessionPhase::keeper_event_race_timeout ||
      phase==FieldSessionPhase::keeper_event_control_presentation))input.kind=MatchInputKind::presentation_complete;
  return input;
 }
 if(state.session.lifecycle && (phase==FieldSessionPhase::area_action4_control_pending ||
    phase==FieldSessionPhase::area_action4_encounters_pending) &&
    (is_opponent_area_shot_session_continuation(state.session) || is_home_area_shot_continuation_state(state.session))) {
  input.held=input.pressed=0;
  if(acknowledge_placeholder)input.kind=MatchInputKind::presentation_complete;
  return input;
 }
 if(is_opponent_area_shot_session_state(state.session) ||
    (is_opponent_area_shot_session_continuation(state.session) &&
     phase!=FieldSessionPhase::control_ready && phase!=FieldSessionPhase::keeper_area_prepared &&
     phase!=FieldSessionPhase::period_end && phase!=FieldSessionPhase::boundary_restart)) {
  input.held=input.pressed=0;
  if(opponent_area_shot_needs_acknowledgement(state.session))input.kind=MatchInputKind::presentation_complete;
  return input;
 }
 if(is_home_area_shot_continuation_state(state.session) &&
    (phase==FieldSessionPhase::keeper_event_pending || phase==FieldSessionPhase::keeper_event_projection_pending ||
     phase==FieldSessionPhase::keeper_event_projected)) {
  input.held=input.pressed=0;
  if(phase==FieldSessionPhase::keeper_event_pending)input.kind=MatchInputKind::presentation_complete;
  return input;
 }
 if(is_special_flight_session_state(state.session) || (is_special_flight_terminal_state(state.session) &&
    (phase==FieldSessionPhase::ball_recovery || phase==FieldSessionPhase::player_control ||
     phase==FieldSessionPhase::restart_area_entry || phase==FieldSessionPhase::restart_possession_pending ||
     phase==FieldSessionPhase::restart_control_entry))) {
  input.held=input.pressed=0;
   if(phase==FieldSessionPhase::flight_contact_result || phase==FieldSessionPhase::flight_contact_added_time ||
      phase==FieldSessionPhase::restart_possession_pending)
   input.kind=MatchInputKind::presentation_complete;
  return input;
 }
 if(is_home_area_shot_continuation_state(state.session) &&
    (home_area_shot_needs_acknowledgement(state.session) || phase==FieldSessionPhase::ball_recovery ||
     phase==FieldSessionPhase::player_control || phase==FieldSessionPhase::capture_clearance_flight ||
     phase==FieldSessionPhase::clearance_recovery_ready || phase==FieldSessionPhase::restart_area_entry ||
     phase==FieldSessionPhase::restart_control_entry || phase==FieldSessionPhase::ordinary_pass_flight_target)) {
  input.held=input.pressed=0;
  if(home_area_shot_needs_acknowledgement(state.session))input.kind=MatchInputKind::presentation_complete;
  return input;
 }
 if(is_home_area_shot_session_state(state.session)) {
  input.held=input.pressed=0;
  if(home_area_shot_needs_acknowledgement(state.session))input.kind=MatchInputKind::presentation_complete;
  return input;
 }
 if(is_action6_area_sequence_pending(state.session)) {
  input.held=input.pressed=0;
  if(acknowledge_placeholder && is_action6_area_acknowledgement_phase(phase))
   input.kind=MatchInputKind::presentation_complete;
  return input;
 }
 if(is_area_action6_sequence_pending(state.session)) {
  if(phase!=FieldSessionPhase::area_action6_control_ready)input.held=input.pressed=0;
  if(acknowledge_placeholder && is_area_action6_acknowledgement_phase(phase))
   input.kind=MatchInputKind::presentation_complete;
  return input;
 }
 if(state.session.special_move_context && state.session.special_move_context->menu) {
  const auto& menu=*state.session.special_move_context->menu;
  if(menu.stage!=SpecialMoveMenuStage::choosing) {
   input.held=input.pressed=0;
   if(menu.stage==SpecialMoveMenuStage::denied || menu.stage==SpecialMoveMenuStage::story_pending ||
      (menu.stage==SpecialMoveMenuStage::inspected && menu.name_space==SpecialMoveNamespace::field_attack &&
       (menu.action==1 || menu.action==3)))input.kind=MatchInputKind::presentation_complete;
  }
  return input;
 }
 if(state.session.boundary_restart &&
    (phase==FieldSessionPhase::ball_recovery || phase==FieldSessionPhase::keeper_punch_recovery))return input;
 if(is_session_keeper_outcome_handoff(state.session) &&
    (phase==FieldSessionPhase::ball_recovery ||
     (state.mode==MatchTimingMode::original_backed && phase==FieldSessionPhase::keeper_punch_recovery))) {
  input.held=input.pressed=0;return input;
 }
 if(state.session.boundary_restart && phase==FieldSessionPhase::keeper_presentation_pending &&
    !state.session.current.field.side)return input;
 if(state.mode==MatchTimingMode::provisional_demo && field_encounter_needs_acknowledgement(phase)) {
  input.kind=MatchInputKind::presentation_complete;input.held=input.pressed=0;return input;
 }
 if(is_placeholder_presentation_pending(phase) && acknowledge_placeholder){input.kind=MatchInputKind::presentation_complete;input.held=input.pressed=0;return input;}
 if(phase==FieldSessionPhase::ordinary_pass_defender_compared && state.session.area_sequence_result==4)return input;
 if(phase==FieldSessionPhase::keeper_presentation_pending && state.session.current.field.side==11 && state.session.action && state.session.action->menu_route==4)return input;
 if(phase==FieldSessionPhase::attack_choice_pending && !state.session.current.field.side && state.session.action &&
    (state.session.action->menu_route==0 ||
     (state.session.lifecycle && (state.session.action->menu_route==1 || state.session.action->menu_route==2)))) {
  if(state.session.lifecycle && state.session.action->action>1){
   input.held=input.pressed=0;return input;
  }
  if(state.session.action->action==0 || state.session.action->action==1){
   input.kind=MatchInputKind::action;input.action=state.session.action->action==0 ? MatchAction::shot : MatchAction::pass;
   input.held=input.pressed=0;return input;
  }
 }
 if(!state.session.lifecycle) {
  if(phase==FieldSessionPhase::attack_choice_pending && state.session.current.field.ball_owner==3 && state.session.current.field.ball_x==76 && state.session.current.field.ball_y==132 && state.session.current.clock.remaining==119 && state.session.action && state.session.action->menu_route==2 && state.session.action->action==1){input.kind=MatchInputKind::action;input.action=MatchAction::pass;input.held=input.pressed=0;return input;}
  if(phase==FieldSessionPhase::attack_choice_pending && state.session.current.field.ball_owner==5 && state.session.current.field.ball_x==71 && state.session.current.field.ball_y==109 && state.session.current.clock.remaining==1 && state.session.action && state.session.action->menu_route==2 && state.session.action->action==1){input.kind=MatchInputKind::action;input.action=MatchAction::pass;input.held=input.pressed=0;return input;}
  if(phase==FieldSessionPhase::attack_choice_pending && state.session.current.field.ball_owner==5 && state.session.current.field.ball_x==76 && state.session.current.field.ball_y==132 && (state.session.current.clock.remaining==66 || state.session.current.clock.remaining==61) && state.session.action && state.session.action->menu_route==2 && state.session.action->action==1){input.kind=MatchInputKind::action;input.action=MatchAction::pass;input.held=input.pressed=0;return input;}
  if(phase==FieldSessionPhase::attack_choice_pending && state.session.current.field.ball_owner==3 && state.session.current.field.ball_x==60 && state.session.current.field.ball_y==156 && state.session.current.clock.remaining==48 && state.session.action && state.session.action->menu_route==2 && state.session.action->action==1){input.kind=MatchInputKind::action;input.action=MatchAction::pass;input.held=input.pressed=0;return input;}
  if(phase==FieldSessionPhase::attack_choice_pending && state.session.current.field.ball_owner==7 && state.session.current.field.ball_x==77 && state.session.current.field.ball_y==116 && state.session.current.clock.remaining==2 && state.session.action && state.session.action->menu_route==2 && state.session.action->action==1){input.kind=MatchInputKind::action;input.action=MatchAction::pass;input.held=input.pressed=0;return input;}
  if(phase==FieldSessionPhase::attack_choice_pending && state.session.current.field.ball_owner==2 && state.session.current.field.ball_x==74 && state.session.current.field.ball_y==125 && !state.session.current.clock.remaining && state.session.current.clock.extra_time==3 && state.session.action && state.session.action->menu_route==2 && state.session.action->action==1){input.kind=MatchInputKind::action;input.action=MatchAction::pass;input.held=input.pressed=0;return input;}
  if(phase==FieldSessionPhase::attack_choice_pending && (state.session.current.field.ball_owner==8 || state.session.current.field.ball_owner==6 || state.session.current.field.ball_owner==4 || state.session.current.field.ball_owner==3) && state.session.action && state.session.action->menu_route==1 && state.session.action->action==0){input.kind=MatchInputKind::action;input.action=MatchAction::shot;input.held=input.pressed=0;return input;}
 }
 bool acknowledge=phase==FieldSessionPhase::direct_keeper_outlet_received || phase==FieldSessionPhase::direct_keeper_compared || phase==FieldSessionPhase::observed_period_display || phase==FieldSessionPhase::observed_period_dispatch || phase==FieldSessionPhase::observed_interval_stamina || phase==FieldSessionPhase::observed_interval_restart || phase==FieldSessionPhase::attack_prepared || phase==FieldSessionPhase::selected_attack_presentation ||
  phase==FieldSessionPhase::ball_arrival_callback || phase==FieldSessionPhase::ball_already_arrived || phase==FieldSessionPhase::keeper_presentation_pending ||
  phase==FieldSessionPhase::keeper_decided || (state.session.special_move_context && phase==FieldSessionPhase::stunned_keeper_decided) || phase==FieldSessionPhase::goal_celebration_pending ||
  phase==FieldSessionPhase::ball_recovery || phase==FieldSessionPhase::keeper_punch_recovery ||
  phase==FieldSessionPhase::recovered_owner || phase==FieldSessionPhase::kickoff_ball_placed ||
  phase==FieldSessionPhase::shot_pass_defenders_pending || phase==FieldSessionPhase::shot_pass_variant_restored;
 if(state.mode==MatchTimingMode::provisional_demo &&
    (phase==FieldSessionPhase::pass_contact_added_time || phase==FieldSessionPhase::shot_pass_added_time || boundary_restart_needs_acknowledgement(phase)))acknowledge=true;
 if(state.mode==MatchTimingMode::provisional_demo && (phase==FieldSessionPhase::ordinary_pass_defender_compared || phase==FieldSessionPhase::ordinary_pass_next_defender_compared ||
    phase==FieldSessionPhase::ordinary_pass_dispatch_clock || phase==FieldSessionPhase::ordinary_pass_flight_arrival ||
    phase==FieldSessionPhase::ordinary_pass_recipient_positioned || phase==FieldSessionPhase::ordinary_free_pass_contest_winner))acknowledge=true;
 if(!state.session.lifecycle) {
  if((phase==FieldSessionPhase::keeper_area_defense_initial || phase==FieldSessionPhase::keeper_area_defense_preparation) && state.session.current.field.side==11 && state.session.current.field.ball_owner==21 && state.session.current.field.ball_x==68 && state.session.current.field.ball_y==148 && state.session.current.clock.remaining==129)acknowledge=true;
  if(phase==FieldSessionPhase::keeper_area_contact_clock_done && state.session.current.field.side==11 && state.session.current.field.ball_owner==21 && state.session.current.field.ball_x==68 && state.session.current.field.ball_y==148 && state.session.current.clock.remaining==129)acknowledge=true;
  if(phase==FieldSessionPhase::keeper_area_attack_continuation && state.session.current.field.side==11 && state.session.current.field.ball_owner==21 && state.session.current.field.ball_x==68 && state.session.current.field.ball_y==148 && state.session.current.clock.remaining==128)acknowledge=true;
  if(phase==FieldSessionPhase::keeper_area_attack_prepared && state.session.current.field.side==11 && state.session.current.field.ball_owner==21 && state.session.current.field.ball_x==68 && state.session.current.field.ball_y==148 && state.session.current.clock.remaining==129)acknowledge=true;
  if(phase==FieldSessionPhase::player8_area_shot_prepared || phase==FieldSessionPhase::player4_area_shot_prepared || phase==FieldSessionPhase::player6_area_shot_prepared || phase==FieldSessionPhase::player3_area_shot_prepared || phase==FieldSessionPhase::player3_area_contact_compared || phase==FieldSessionPhase::player3_area_shot_field_moved || phase==FieldSessionPhase::player3_area_keeper_ready || phase==FieldSessionPhase::player3_area_keeper_decided || phase==FieldSessionPhase::player3_area_goal_scored || phase==FieldSessionPhase::player8_area_recovered_owner || phase==FieldSessionPhase::player4_area_recovered_owner || (phase==FieldSessionPhase::keeper_area_prepared && state.session.action && state.session.action->menu_route==1))acknowledge=true;
  if(((state.session.current.field.ball_owner==19 && state.session.current.field.ball_x==52 && state.session.current.field.ball_y==124) || (state.session.current.field.ball_owner==19 && state.session.current.field.ball_x==52 && state.session.current.field.ball_y==132 && state.session.current.clock.remaining==67) || (state.session.current.field.ball_owner==16 && state.session.current.field.ball_x==68 && state.session.current.field.ball_y==141) || (state.session.current.field.ball_owner==17 && state.session.current.field.ball_x==70 && state.session.current.field.ball_y==104 && state.session.current.clock.remaining==170) || (state.session.current.field.ball_owner==17 && state.session.current.field.ball_x==59 && state.session.current.field.ball_y==106 && state.session.current.clock.remaining==80) || (state.session.current.field.ball_owner==15 && state.session.current.field.ball_x==52 && state.session.current.field.ball_y==131 && state.session.current.clock.remaining==148) || (state.session.current.field.ball_owner==20 && state.session.current.field.ball_x==48 && state.session.current.field.ball_y==130 && state.session.current.clock.remaining==131)) && (phase==FieldSessionPhase::keeper_area_defense_initial || phase==FieldSessionPhase::keeper_area_defense_preparation || phase==FieldSessionPhase::keeper_area_attack_prepared))acknowledge=true;
  if(state.session.current.field.ball_owner==21 && state.session.current.field.ball_x==68 && state.session.current.field.ball_y==156 && state.session.current.clock.remaining==48 && (phase==FieldSessionPhase::keeper_area_defense_initial || phase==FieldSessionPhase::keeper_area_defense_preparation || phase==FieldSessionPhase::keeper_area_attack_prepared))acknowledge=true;
  if(state.session.current.field.ball_owner==12 && state.session.current.field.ball_x==53 && state.session.current.field.ball_y==132 && state.session.current.clock.remaining==113 && (phase==FieldSessionPhase::keeper_area_defense_initial || phase==FieldSessionPhase::keeper_area_defense_preparation))acknowledge=true;
  if(state.session.current.field.ball_owner==12 && state.session.current.field.ball_x==54 && state.session.current.field.ball_y==149 && state.session.current.clock.remaining==44 && (phase==FieldSessionPhase::keeper_area_defense_initial || phase==FieldSessionPhase::keeper_area_defense_preparation || phase==FieldSessionPhase::keeper_area_attack_prepared))acknowledge=true;
  if(state.session.current.field.side==0 && state.session.current.field.ball_owner==5 && state.session.current.field.ball_x==71 && state.session.current.field.ball_y==109 && state.session.current.clock.remaining==0 && (phase==FieldSessionPhase::keeper_area_contact_added_time || phase==FieldSessionPhase::keeper_area_contact_clock_done))acknowledge=true;
  if(phase==FieldSessionPhase::keeper_area_prepared && state.session.current.field.side==0 && state.session.current.field.ball_owner==5 && state.session.current.field.ball_x==71 && state.session.current.field.ball_y==109 && state.session.current.clock.remaining==1)acknowledge=true;
  if(phase==FieldSessionPhase::keeper_area_prepared && state.session.current.field.side==0 && state.session.current.field.ball_owner==5 && state.session.current.field.ball_x==76 && state.session.current.field.ball_y==132 && (state.session.current.clock.remaining==66 || state.session.current.clock.remaining==61))acknowledge=true;
  if(phase==FieldSessionPhase::keeper_area_prepared && state.session.current.field.side==0 && state.session.current.field.ball_owner==3 && state.session.current.field.ball_x==60 && state.session.current.field.ball_y==156 && state.session.current.clock.remaining==48)acknowledge=true;
  if(phase==FieldSessionPhase::keeper_area_prepared && state.session.current.field.side==0 && state.session.current.field.ball_owner==3 && state.session.current.field.ball_x==76 && state.session.current.field.ball_y==124 && state.session.current.clock.remaining==161)acknowledge=true;
  if(phase==FieldSessionPhase::keeper_area_prepared && state.session.current.field.side==0 && state.session.current.field.ball_owner==3 && state.session.current.field.ball_x==76 && state.session.current.field.ball_y==132 && state.session.current.clock.remaining==119)acknowledge=true;
  if(phase==FieldSessionPhase::keeper_area_prepared && state.session.current.field.side==0 && state.session.current.field.ball_owner==7 && state.session.current.field.ball_x==77 && state.session.current.field.ball_y==116 && state.session.current.clock.remaining==2)acknowledge=true;
  if(phase==FieldSessionPhase::keeper_area_prepared && state.session.current.field.side==0 && state.session.current.field.ball_owner==2 && state.session.current.field.ball_x==74 && state.session.current.field.ball_y==125 && !state.session.current.clock.remaining && state.session.current.clock.extra_time==3)acknowledge=true;
  if(phase==FieldSessionPhase::keeper_area_attack_prepared && state.session.action && state.session.action->menu_route==1 && !state.session.current.field.selected_defenders)acknowledge=true;
  if(phase==FieldSessionPhase::keeper_area_attack_continuation && state.session.action && state.session.action->menu_route==1 && !state.session.current.field.selected_defenders)acknowledge=true;
  if(phase==FieldSessionPhase::area_ball_arrival_callback && state.session.action && state.session.action->menu_route==1 && (state.session.current.field.ball_owner==17 || (state.session.current.field.ball_owner==21 && state.session.current.clock.remaining==128)))acknowledge=true;
  if(phase==FieldSessionPhase::area_pass_defenders_pending && state.session.action && state.session.action->menu_route==1 && (state.session.current.field.ball_owner==17 || (state.session.current.field.ball_owner==21 && state.session.current.clock.remaining==128)))acknowledge=true;
  if(phase==FieldSessionPhase::area_pass_variant_restored && state.session.action && state.session.action->menu_route==1 && (state.session.current.field.ball_owner==17 || (state.session.current.field.ball_owner==21 && state.session.current.clock.remaining==128)))acknowledge=true;
  if(phase==FieldSessionPhase::area_pass_defender_captured && state.session.action && state.session.action->menu_route==1 && state.session.current.field.ball_owner==1)acknowledge=true;
  if((phase==FieldSessionPhase::ordinary_return_shot_prepared || phase==FieldSessionPhase::ordinary_return_shot_defender_compared) && state.session.current.field.ball_owner==1 && state.session.current.field.ball_x==116 && state.session.current.field.ball_y==100)acknowledge=true;
  if(phase==FieldSessionPhase::ordinary_return_shot_flight_arrival && state.session.shot_flight && state.session.shot_flight->loose_ball && state.session.shot_flight->destination==221)acknowledge=true;
 }
 if((phase==FieldSessionPhase::keeper_possession || phase==FieldSessionPhase::direct_keeper_outlet_flight) && state.pass_stage==MatchPassStage::flight_arrived)acknowledge=true;
 if(phase==FieldSessionPhase::ordinary_pass_prepared)
  acknowledge=state.pass_stage==MatchPassStage::awaiting_presentation || state.pass_stage==MatchPassStage::flight_arrived;
 if(state.session.current.field.side==11 && (phase==FieldSessionPhase::field_contact_pending || phase==FieldSessionPhase::field)) {
  if(!state.defense_menu)acknowledge=phase==FieldSessionPhase::field_contact_pending;
  else {const auto stage=state.defense_menu->stage;
   acknowledge=stage==MatchDefenseStage::attack_prepared || stage==MatchDefenseStage::dispatch_pending || stage==MatchDefenseStage::ai_flight_arrived;
  }
 }
 if(acknowledge){input.kind=MatchInputKind::presentation_complete;input.held=input.pressed=0;}
 else if(state.session.lifecycle && is_lifecycle_field_encounter_numeric_phase(phase)) {
  input.held=input.pressed=0;
 }
 return input;
}
}
