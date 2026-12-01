#include "captain/match_client.hpp"
#include <cassert>
#include <cstdio>
#include <limits>
#include <stdexcept>

int main() {
 using namespace captain;
 if(!is_placeholder_presentation_pending(FieldSessionPhase::restart_contact_prepared) ||
    !is_placeholder_presentation_pending(FieldSessionPhase::restart_contact_result) ||
    is_placeholder_presentation_pending(FieldSessionPhase::restart_contact_wait)) {
  std::fputs("Restart defender announcements lack the native painted-presentation gate\n",stderr);return 1;
 }
 // Original restart opening and added-time scripts need explicit host completion.
 for(const auto phase : {FieldSessionPhase::restart_options_pending,FieldSessionPhase::restart_clock_added_time,
     FieldSessionPhase::restart_possession_pending,FieldSessionPhase::restart_target_opening,
     FieldSessionPhase::restart_attack_ready,FieldSessionPhase::restart_contact_prepared,
     FieldSessionPhase::restart_contact_result,FieldSessionPhase::restart_contact_added_time}) {
  MatchRuntimeState pending{};pending.session.phase=phase;pending.last_sequence=41;
  pending.mode=MatchTimingMode::provisional_demo;
  const auto host=client_input(pending,1,128);
  if(host.kind!=MatchInputKind::presentation_complete || host.sequence!=42 || host.held || host.pressed || pending.last_sequence!=41) {
   std::fputs("Provisional restart script did not acknowledge its pending operation\n",stderr);return 1;
  }
  pending.mode=MatchTimingMode::original_backed;
  const auto strict=client_input(pending,1,128);
  if(strict.kind!=MatchInputKind::tick || strict.sequence!=42 || strict.held!=1 || strict.pressed!=128 || pending.last_sequence!=41) {
   std::fputs("Strict restart input invented a presentation completion\n",stderr);return 1;
  }
 }
 for(unsigned value=539;value<=566;++value) {
  const auto phase=static_cast<FieldSessionPhase>(value);
  if(phase==FieldSessionPhase::restart_options_pending || phase==FieldSessionPhase::restart_clock_added_time ||
     phase==FieldSessionPhase::restart_possession_pending || phase==FieldSessionPhase::restart_target_opening ||
     phase==FieldSessionPhase::restart_attack_ready || phase==FieldSessionPhase::restart_contact_prepared ||
     phase==FieldSessionPhase::restart_contact_result || phase==FieldSessionPhase::restart_contact_added_time)continue;
  MatchRuntimeState pending{};pending.session.phase=phase;pending.last_sequence=41;pending.mode=MatchTimingMode::provisional_demo;
  const auto poll=client_input(pending,2,2);
  if(poll.kind!=MatchInputKind::tick || poll.held!=2 || poll.pressed!=2 || poll.sequence!=42) {
   std::fputs("Restart menu or numeric input was consumed as a script completion\n",stderr);return 1;
  }
 }


 {
  MatchRuntimeState pending{};pending.last_sequence=41;
  for(const auto phase:{FieldSessionPhase::field_attack_presentation,
      FieldSessionPhase::field_contact_result,FieldSessionPhase::field_contact_added_time,
      FieldSessionPhase::field_prefix_added_time}) {
   pending.session.phase=phase;pending.mode=MatchTimingMode::provisional_demo;
   const auto acknowledgement=client_input(pending,1,128);
   if(acknowledgement.kind!=MatchInputKind::presentation_complete || acknowledgement.sequence!=42 ||
      acknowledgement.held || acknowledgement.pressed || acknowledgement.action!=MatchAction::none || acknowledgement.target) {
    std::fputs("General provisional field presentation was not acknowledged\n",stderr);return 1;
   }
   pending.mode=MatchTimingMode::original_backed;
   const auto observed_only=client_input(pending,1,128);
   if(observed_only.kind!=MatchInputKind::tick || observed_only.held!=1 || observed_only.pressed!=128 || pending.last_sequence!=41) {
    std::fputs("Strict field input invented a presentation acknowledgement\n",stderr);return 1;
   }
  }
  pending.mode=MatchTimingMode::provisional_demo;
  for(unsigned value=524;value<=538;++value) {
   if(value==527 || value==530 || value==531 || value==533)continue;
   pending.session.phase=static_cast<FieldSessionPhase>(value);
   const auto input=client_input(pending,1,128);
   if(input.kind!=MatchInputKind::tick || input.held!=1 || input.pressed!=128) {
    std::fputs("Field menu or numeric tick discarded input\n",stderr);return 1;
   }
  }
 }
 {
  MatchRuntimeState pending{};pending.mode=MatchTimingMode::provisional_demo;pending.last_sequence=41;
  pending.session.phase=FieldSessionPhase::pass_contact_added_time;
  const auto acknowledgement=client_input(pending,1,128);
  if(acknowledgement.kind!=MatchInputKind::presentation_complete || acknowledgement.sequence!=42 ||
     acknowledgement.held || acknowledgement.pressed || acknowledgement.action!=MatchAction::none || acknowledgement.target) {
   std::fputs("General provisional pass added-time handoff was not acknowledged as presentation\n",stderr);return 1;
  }
  pending.mode=MatchTimingMode::original_backed;
  const auto observed_only=client_input(pending,1,128);
  if(observed_only.kind!=MatchInputKind::tick || observed_only.held!=1 || observed_only.pressed!=128 || pending.last_sequence!=41) {
   std::fputs("Strict pass added-time input invented a presentation acknowledgement\n",stderr);return 1;
  }
 }
 ClientButtons tap;tap.press(1);tap.release(1);auto quick=tap.take();assert(quick.held==1 && quick.pressed==1);auto after_tap=tap.take();assert(after_tap.held==0 && after_tap.pressed==0);
 ClientButtons keys;keys.press(128);keys.press(128);auto first=keys.take();
 assert(first.held==128 && first.pressed==128);auto repeat=keys.take();assert(repeat.held==128 && repeat.pressed==0);
 keys.release(128);keys.press(128);auto second=keys.take();assert(second.held==128 && second.pressed==128);
 keys.press(1);keys.clear();auto unfocused=keys.take();assert(!unfocused.held && !unfocused.pressed);
 MatchRuntimeState state{};state.mode=MatchTimingMode::provisional_demo;state.last_sequence=17;
 state.session.phase=FieldSessionPhase::control_ready;
 auto input=client_input(state,1,128);
 assert(input.kind==MatchInputKind::tick && input.sequence==18 && input.held==1 && input.pressed==128);
 {
  ClientButtons movement;
  auto play=state;
  play.session.control=ControlContext{};
  auto& field=play.session.current.field;
  field.ball_owner=4;
  play.session.control->decision_timer=2;
  movement.press(1);
  movement.release(1);
  assert(movement.take(play).pressed==1);
  play.session.phase=FieldSessionPhase::field_round_pending;
  assert(movement.take(play).held==0);
  play.session.phase=FieldSessionPhase::control_ready;
  play.session.control->decision_timer=0;
  const auto deferred=movement.take(play);
  assert(deferred.held==1 && deferred.pressed==0);
  assert(movement.take(play).held==0);

  play.session.control->decision_timer=1;
  movement.press(2);
  movement.release(2);
  movement.take(play);
  play.session.phase=FieldSessionPhase::human_action_menu;
  assert(!open_play_player(play) && movement.take(play).held==0);
  play.session.phase=FieldSessionPhase::control_ready;
  play.session.control->decision_timer=0;
  assert(movement.take(play).held==0);

  play.session.control->decision_timer=1;
  movement.press(8);
  movement.release(8);
  movement.take(play);
  field.side=11;
  field.ball_owner=17;
  play.session.control->controlled_player=3;
  play.session.control->decision_timer=0;
  assert(open_play_player(play)==3 && movement.take(play).held==0);

  play.session.control->decision_timer=1;
  movement.press(1);
  movement.release(1);
  movement.take(play);
  movement.clear();
  play.session.control->decision_timer=0;
  assert(movement.take(play).held==0);
 }
 state.session.phase=FieldSessionPhase::human_action_menu;
 input=client_input(state,8,8);assert(input.kind==MatchInputKind::tick && input.held==8 && input.pressed==8);
 state.session.phase=FieldSessionPhase::attack_choice_pending;state.session.action=ActionContext{};
 input=client_input(state,1,128);assert(input.kind==MatchInputKind::action && input.action==MatchAction::shot && !input.held && !input.pressed && !input.target);
 state.session.action->action=1;input=client_input(state,1,128);assert(input.kind==MatchInputKind::action && input.action==MatchAction::pass);
 state.session.action->action=2;input=client_input(state,0,0);assert(input.kind==MatchInputKind::tick);
 for(const auto phase:{FieldSessionPhase::attack_prepared,FieldSessionPhase::selected_attack_presentation,
     FieldSessionPhase::ball_arrival_callback,FieldSessionPhase::keeper_presentation_pending,
     FieldSessionPhase::keeper_decided,FieldSessionPhase::goal_celebration_pending,
     FieldSessionPhase::ball_recovery,FieldSessionPhase::keeper_punch_recovery,
     FieldSessionPhase::recovered_owner,FieldSessionPhase::kickoff_ball_placed}) {
  state.session.phase=phase;input=client_input(state,1,128);
  assert(input.kind==MatchInputKind::presentation_complete && input.sequence==18 && !input.held && !input.pressed);
 }
 state.session.phase=FieldSessionPhase::ordinary_pass_prepared;
 for(const auto stage:{MatchPassStage::awaiting_presentation,MatchPassStage::flight_arrived}){
  state.pass_stage=stage;assert(client_input(state,0,0).kind==MatchInputKind::presentation_complete);
 }
 state.pass_stage=MatchPassStage::flight_cell;assert(client_input(state,1,128).kind==MatchInputKind::tick);
 state.pass_stage=MatchPassStage::none;
 for(const auto phase:{FieldSessionPhase::ordinary_pass_defender_compared,FieldSessionPhase::ordinary_pass_dispatch_clock,
      FieldSessionPhase::ordinary_pass_flight_arrival,FieldSessionPhase::ordinary_pass_recipient_positioned}) {
  state.session.phase=phase;assert(client_input(state,1,128).kind==MatchInputKind::presentation_complete);
 }
 state.session.phase=FieldSessionPhase::ordinary_pass_flight_callback;
 assert(client_input(state,0,0).kind==MatchInputKind::tick);
 state.session.ball_trajectory=BallTrajectoryContext{0x7162,0x8f6d,0,0,0,1};state.session.current.field.ball_cell=103;
 auto view=match_ball_view(state);assert(view.in_flight && view.x==113 && view.y==143 && view.cell==103);
 state.session.phase=FieldSessionPhase::field_contact_pending;state.session.current.field.side=11;
 assert(client_input(state,0,0).kind==MatchInputKind::presentation_complete);
 state.defense_menu=MatchDefenseMenu{};
 for(const auto stage:{MatchDefenseStage::attack_prepared,MatchDefenseStage::dispatch_pending,MatchDefenseStage::ai_flight_arrived}){
  state.defense_menu->stage=stage;assert(client_input(state,0,0).kind==MatchInputKind::presentation_complete);
 }
 state.defense_menu->stage=MatchDefenseStage::polling;input=client_input(state,4,128);
 assert(input.kind==MatchInputKind::tick && input.held==4 && input.pressed==128);
 state.session.current.field.side=0;state.defense_menu.reset();assert(client_input(state,0,0).kind==MatchInputKind::tick);
 state.last_sequence=std::numeric_limits<std::uint64_t>::max();bool rejected=false;
 try{(void)client_input(state,0,0);}catch(const std::overflow_error&){rejected=true;}assert(rejected);
}
