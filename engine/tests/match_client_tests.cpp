#include "captain/match_client.hpp"
#include "captain/period_session.hpp"
#include <cassert>
#include <cstdio>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>

namespace {
void test_lifecycle_client_isolation_and_held_keys() {
 using namespace captain;
 // 1. Live lifecycle matches clear held/pressed buttons on non-interactive field-encounter numeric phases
 //    (e.g. holding Right across control_ready -> field_attack_prepared), while !lifecycle preserves legacy test behavior.
 auto live=std::make_unique<MatchRuntimeState>();
 live->last_sequence=41;live->mode=MatchTimingMode::provisional_demo;
 live->session.lifecycle=ClassicMatchLifecycleContext{};
 for(const auto phase : {FieldSessionPhase::field_defense_menu, FieldSessionPhase::field_attack_prepared,
     FieldSessionPhase::field_contact_ready, FieldSessionPhase::field_contact_prepared,
     FieldSessionPhase::field_contact_compared, FieldSessionPhase::field_prefix_done,
     FieldSessionPhase::field_dispatch_ready, FieldSessionPhase::field_ball_recovery,
     FieldSessionPhase::field_action_handoff, FieldSessionPhase::shot_approach_ready,
     FieldSessionPhase::shot_flight_pending, FieldSessionPhase::ball_advance_ready}) {
  live->session.phase=phase;
  const auto cleaned=client_input(*live,1,128,true);
  if(cleaned.kind!=MatchInputKind::tick || cleaned.held || cleaned.pressed || cleaned.sequence!=42)
   throw std::runtime_error("Lifecycle non-interactive field numeric phase leaked held/pressed buttons");
 }
 // 2. Live lifecycle matches bypass legacy coordinate/clock/ball_owner checks (lines 351-393),
 //    while !lifecycle retains exact historical playback behavior.
 auto legacy_coord=std::make_unique<MatchRuntimeState>();
 legacy_coord->last_sequence=41;legacy_coord->mode=MatchTimingMode::provisional_demo;
 legacy_coord->session.phase=FieldSessionPhase::keeper_area_defense_initial;
 legacy_coord->session.current.field.side=11;
 legacy_coord->session.current.field.ball_owner=21;
 legacy_coord->session.current.field.ball_x=68;
 legacy_coord->session.current.field.ball_y=148;
 legacy_coord->session.current.clock.remaining=129;
 if(client_input(*legacy_coord,0,0,false).kind!=MatchInputKind::presentation_complete)
  throw std::runtime_error("Legacy !lifecycle keeper_area_defense_initial lost acknowledgement");
 legacy_coord->session.lifecycle=ClassicMatchLifecycleContext{};
 if(client_input(*legacy_coord,0,0,true).kind!=MatchInputKind::tick)
  throw std::runtime_error("Lifecycle session hit legacy keeper_area_defense_initial coordinate whitelist");

 auto ret_shot=std::make_unique<MatchRuntimeState>();
 ret_shot->last_sequence=41;ret_shot->mode=MatchTimingMode::provisional_demo;
 ret_shot->session.phase=FieldSessionPhase::ordinary_return_shot_prepared;
 ret_shot->session.current.field.ball_owner=1;
 ret_shot->session.current.field.ball_x=116;
 ret_shot->session.current.field.ball_y=100;
 if(client_input(*ret_shot,0,0,false).kind!=MatchInputKind::presentation_complete)
  throw std::runtime_error("Legacy !lifecycle ordinary_return_shot_prepared lost acknowledgement");
 ret_shot->session.lifecycle=ClassicMatchLifecycleContext{};
 if(client_input(*ret_shot,0,0,true).kind!=MatchInputKind::tick)
  throw std::runtime_error("Lifecycle session hit legacy ordinary_return_shot_prepared coordinate whitelist");

 auto area_prep=std::make_unique<MatchRuntimeState>();
 area_prep->last_sequence=41;area_prep->mode=MatchTimingMode::provisional_demo;
 area_prep->session.phase=FieldSessionPhase::keeper_area_attack_prepared;
 area_prep->session.current.field.side=11;
 area_prep->session.action=ActionContext{};area_prep->session.action->menu_route=1;
 if(client_input(*area_prep,0,0,false).kind!=MatchInputKind::presentation_complete)
  throw std::runtime_error("Legacy !lifecycle unopposed keeper_area_attack_prepared lost acknowledgement");
 area_prep->session.lifecycle=ClassicMatchLifecycleContext{};
 area_prep->session.keeper_area=KeeperAreaContext{255};
 area_prep->session.special_move_context=SpecialMoveSessionContext{};
 area_prep->session.area_ai_target=PhaseSessionState::AreaAiTarget{};
 if(client_input(*area_prep,0,0,true).kind!=MatchInputKind::tick)
  throw std::runtime_error("Lifecycle keeper_area_attack_prepared falsely emitted presentation_complete");

 auto rec=std::make_unique<MatchRuntimeState>();
 rec->last_sequence=41;rec->mode=MatchTimingMode::provisional_demo;
 rec->session.lifecycle=ClassicMatchLifecycleContext{};
 rec->session.phase=FieldSessionPhase::keeper_area_recovered_owner;
 const auto cleaned_rec=client_input(*rec,15,128,true);
 if(cleaned_rec.kind!=MatchInputKind::tick || cleaned_rec.held || cleaned_rec.pressed || cleaned_rec.sequence!=42)
  throw std::runtime_error("Lifecycle keeper_area_recovered_owner leaked held/pressed buttons");
}
}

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
 PhaseSessionState result_panel{};result_panel.phase=FieldSessionPhase::match_result_pending;
 result_panel.lifecycle=ClassicMatchLifecycleContext{};result_panel.lifecycle->stage=ClassicMatchLifecycleStage::result_pending;
 result_panel.campaign=ClassicCampaignSessionContext{};result_panel.campaign->last_result=ClassicCompletedMatchRecord{};
 if(classic_host_can_step(result_panel,0) || classic_host_can_step(result_panel,64) ||
    !classic_host_can_step(result_panel,128)) {
  std::fputs("Result panel did not wait for a fresh confirmation press\n",stderr);return 1;
 }
 result_panel.lifecycle->stage=ClassicMatchLifecycleStage::ending;
 result_panel.campaign->last_result->stage=ClassicCompletedMatchStage::ending;
 if(classic_host_can_step(result_panel,0) || classic_host_can_step(result_panel,128)) {
  std::fputs("Completed campaign attempted another automatic operation\n",stderr);return 1;
 }
 result_panel.lifecycle.reset();
 if(!classic_host_can_step(result_panel,0)) {
  std::fputs("Context-absent legacy host behavior changed\n",stderr);return 1;
 }
 try {
  // A rendering query chooses the owning namespace without consuming or
  // validating unrelated numeric comparison content.
  ShotContent menu_content{};
  menu_content.action_menu=ActionMenuContent{};
  for(std::size_t route=0;route<6;++route)
   for(std::size_t direction=0;direction<4;++direction)
    menu_content.action_menu->directions[route][direction]=static_cast<std::uint8_t>(10+8*route+direction);
  menu_content.action_menu->keeper_directions=std::array<std::uint8_t,4>{{91,92,93,94}};
  menu_content.direct_keeper_flow=ClassicDirectKeeperFlowContent{};
  const std::array<std::uint8_t,4> direct{{201,17,255,0}};
  menu_content.direct_keeper_flow->human_keeper_directions=direct;
  menu_content.direct_keeper_flow->dribble_result_thresholds=std::array<std::uint8_t,3>{{211,91,0}};
  // The rows intentionally lack numeric ranges/indices; a view does not use them.
  PhaseSessionState menu_state{};
  menu_state.phase=FieldSessionPhase::human_action_menu;
  menu_state.lifecycle=ClassicMatchLifecycleContext{};
  menu_state.current.field.side=11;menu_state.current.field.ball_owner=19;
  menu_state.action=ActionContext{};menu_state.action->menu_route=3;
  menu_state.action->cursor=131;
  const auto checked_view=[](const PhaseSessionState& source,const ShotContent& content) {
   // Compare actual input object representations, rather than serializing or
   // repairing a deliberately presentation-only fixture.
   const std::string source_before(reinterpret_cast<const char*>(&source),sizeof(source));
   const std::string content_before(reinterpret_cast<const char*>(&content),sizeof(content));
   const auto view=match_action_menu_view(source,content);
   if(source_before!=std::string(reinterpret_cast<const char*>(&source),sizeof(source)) ||
      content_before!=std::string(reinterpret_cast<const char*>(&content),sizeof(content)))
    throw std::runtime_error("Action menu view mutated its session or provider");
   return view;
  };
  const auto expect_view=[&](const PhaseSessionState& source,const ShotContent& content,
      const std::array<std::uint8_t,4>& directions,ClassicActionMenuKind kind) {
   const auto view=checked_view(source,content);
   if(!view || view->directions!=directions || view->kind!=kind)
    throw std::runtime_error("Action menu view chose the wrong owning directions or label namespace");
  };
  const auto expect_absent=[&](const PhaseSessionState& source,const ShotContent& content) {
   if(checked_view(source,content))throw std::runtime_error("Action menu view invented an unavailable provider or phase");
  };
  expect_view(menu_state,menu_content,direct,ClassicActionMenuKind::area_keeper_defense);
  // Poisoned attack route3, ordinary keeper directions and route5 are all
  // distinct from the direct route3 human-GK row.
  auto no_attack_provider=menu_content;no_attack_provider.action_menu.reset();
  expect_view(menu_state,no_attack_provider,direct,ClassicActionMenuKind::area_keeper_defense);
  auto missing=menu_content;missing.direct_keeper_flow.reset();expect_absent(menu_state,missing);
  missing=menu_content;missing.direct_keeper_flow->human_keeper_directions.reset();expect_absent(menu_state,missing);
  auto no_action=menu_state;no_action.action.reset();expect_absent(no_action,menu_content);
  auto bad_route=menu_state;bad_route.action->menu_route=6;expect_absent(bad_route,menu_content);
  bad_route.action->menu_route=255;expect_absent(bad_route,menu_content);
  menu_state.current.field.side=0;menu_state.current.field.ball_owner=8;
  expect_view(menu_state,menu_content,menu_content.action_menu->directions[3],ClassicActionMenuKind::attack);
  expect_absent(menu_state,no_attack_provider);
  // Legacy phase18 must retain its old attack-row mapping even on side11.
  menu_state.lifecycle.reset();menu_state.current.field.side=11;menu_state.current.field.ball_owner=19;
  expect_view(menu_state,menu_content,menu_content.action_menu->directions[3],ClassicActionMenuKind::attack);
  expect_absent(menu_state,no_attack_provider);
  // Restart menus use their actual route, and only away goal-foul choices
  // belong to the keeper-save label namespace.
  for(const auto phase:{FieldSessionPhase::restart_action_poll,FieldSessionPhase::restart_goal_foul_choice})
   for(const std::uint8_t side:{std::uint8_t{0},std::uint8_t{11}})
    for(std::uint8_t route=0;route<6;++route) {
     menu_state.phase=phase;menu_state.current.field.side=side;menu_state.action->menu_route=route;
     const auto kind=phase==FieldSessionPhase::restart_goal_foul_choice && side==11 ?
      ClassicActionMenuKind::keeper_save:ClassicActionMenuKind::attack;
     expect_view(menu_state,menu_content,menu_content.action_menu->directions[route],kind);
     expect_absent(menu_state,no_attack_provider);
    }
  menu_state.action->menu_route=6;expect_absent(menu_state,menu_content);
  menu_state.action->menu_route=3;
  for(const auto phase:{FieldSessionPhase::control_ready,FieldSessionPhase::attack_choice_pending,
      FieldSessionPhase::keeper_presentation_pending,FieldSessionPhase::direct_keeper_entry,
      FieldSessionPhase::direct_keeper_menu_pending}) {
   menu_state.phase=phase;expect_absent(menu_state,menu_content);
  }
  {
   const auto make_home_area=[](std::uint8_t route,std::uint8_t owner,std::uint8_t x,std::uint8_t y,std::uint8_t clock) {
    MatchRuntimeState area{};
    area.mode=MatchTimingMode::original_backed;
    area.last_sequence=41;
    area.session.lifecycle=ClassicMatchLifecycleContext{};
    area.session.action=ActionContext{};
    area.session.action->menu_route=route;
    area.session.current.field.side=0;
    area.session.current.field.ball_owner=owner;
    area.session.current.field.ball_x=x;
    area.session.current.field.ball_y=y;
    area.session.current.clock.remaining=clock;
    return area;
   };
   for(const std::uint8_t route:{std::uint8_t{1},std::uint8_t{2}}) {
    for(const auto coords:std::array<std::array<std::uint8_t,4>,2>{{{{4,72,112,85}},{{3,60,156,48}}}}) {
     auto area=make_home_area(route,coords[0],coords[1],coords[2],coords[3]);
     area.session.phase=FieldSessionPhase::keeper_area_prepared;
     if(!is_placeholder_presentation_pending(area.session))
      throw std::runtime_error("Saved home-area keeper_area_prepared lacked pending presentation");
     const auto wait_input=client_input(area,1,128,false);
     if(wait_input.kind!=MatchInputKind::tick || wait_input.held || wait_input.pressed || wait_input.sequence!=42)
      throw std::runtime_error("Saved home-area opening emitted premature completion before acknowledgement");
     const auto ack_input=client_input(area,1,128,true);
     if(ack_input.kind!=MatchInputKind::presentation_complete || ack_input.held || ack_input.pressed || ack_input.sequence!=42)
      throw std::runtime_error("Saved home-area opening did not acknowledge keeper_area_prepared");
     auto restarted=area;
     restarted.session.boundary_restart.emplace();
     if(is_placeholder_presentation_pending(restarted.session))
      throw std::runtime_error("Consumed boundary-restart keeper_area_prepared claimed pending presentation");
     const auto restart_input=client_input(restarted,1,128,true);
     if(restart_input.kind!=MatchInputKind::tick || restart_input.held || restart_input.pressed)
      throw std::runtime_error("Consumed boundary-restart keeper_area_prepared emitted completion");

     area.session.phase=FieldSessionPhase::human_action_menu;
     if(is_placeholder_presentation_pending(area.session))
      throw std::runtime_error("Home-area human_action_menu falsely claimed pending presentation");
     expect_view(area.session,menu_content,menu_content.action_menu->directions[route],ClassicActionMenuKind::attack);
     for(const bool ack:{false,true}) {
      const auto poll=client_input(area,4,128,ack);
      if(poll.kind!=MatchInputKind::tick || poll.held!=4 || poll.pressed!=128 || poll.sequence!=42)
       throw std::runtime_error("Home-area human_action_menu dropped directional poll input");
     }

     area.session.phase=FieldSessionPhase::attack_choice_pending;
     area.session.action->action=0;
     const auto shot_input=client_input(area,1,128,true);
     if(shot_input.kind!=MatchInputKind::action || shot_input.action!=MatchAction::shot || shot_input.held || shot_input.pressed)
      throw std::runtime_error("Home-area attack_choice_pending did not map action 0 to shot");
     area.session.action->action=1;
     const auto pass_input=client_input(area,1,128,true);
     if(pass_input.kind!=MatchInputKind::action || pass_input.action!=MatchAction::pass || pass_input.held || pass_input.pressed)
      throw std::runtime_error("Home-area attack_choice_pending did not map action 1 to pass");
     for(const std::uint8_t other:{std::uint8_t{2},std::uint8_t{3}}) {
      area.session.action->action=other;
      const auto other_input=client_input(area,1,128,true);
      if(other_input.kind!=MatchInputKind::tick || other_input.held || other_input.pressed)
       throw std::runtime_error("Home-area attack_choice_pending leaked input for non-shot/pass action");
     }

     area.session.action->action=1;
     area.session.special_move_context.emplace();
     area.session.special_move_context->menu.emplace();
     area.session.special_move_context->menu->stage=SpecialMoveMenuStage::choosing;
     const auto menu_poll=client_input(area,2,2,true);
     if(menu_poll.kind!=MatchInputKind::tick || menu_poll.held!=2 || menu_poll.pressed!=2)
      throw std::runtime_error("Home-area special menu choosing discarded menu navigation");
     area.session.special_move_context->menu->stage=SpecialMoveMenuStage::denied;
     if(client_input(area,2,2,false).kind!=MatchInputKind::presentation_complete)
      throw std::runtime_error("Home-area special menu denial did not acknowledge");
     area.session.special_move_context->menu->stage=SpecialMoveMenuStage::story_pending;
     if(client_input(area,2,2,false).kind!=MatchInputKind::presentation_complete)
      throw std::runtime_error("Home-area special menu story_pending did not acknowledge");
     area.session.special_move_context->menu->stage=SpecialMoveMenuStage::inspected;
     area.session.special_move_context->menu->name_space=SpecialMoveNamespace::field_attack;
     area.session.special_move_context->menu->action=1;
     if(client_input(area,2,2,false).kind!=MatchInputKind::presentation_complete)
      throw std::runtime_error("Home-area inspected special pass did not acknowledge");
     area.session.special_move_context->menu->action=0;
     const auto inspected_shot=client_input(area,2,2,false);
     if(inspected_shot.kind!=MatchInputKind::tick || inspected_shot.held || inspected_shot.pressed)
      throw std::runtime_error("Home-area inspected special shot did not wait neutrally");
    }
   }

   // Legacy !lifecycle route 1/2 behavior must remain intact.
   auto legacy_area=make_home_area(2,5,71,109,1);
   legacy_area.session.lifecycle.reset();
   legacy_area.session.phase=FieldSessionPhase::keeper_area_prepared;
   if(is_placeholder_presentation_pending(legacy_area.session))
    throw std::runtime_error("Legacy !lifecycle keeper_area_prepared claimed saved-lifecycle pending presentation");
   if(client_input(legacy_area,1,128,false).kind!=MatchInputKind::presentation_complete)
    throw std::runtime_error("Legacy !lifecycle route 2 profile lost keeper_area_prepared acknowledgement");
   legacy_area.session.current.field.ball_owner=4;legacy_area.session.current.field.ball_x=72;
   legacy_area.session.current.field.ball_y=112;legacy_area.session.current.clock.remaining=85;
   const auto legacy_unlisted=client_input(legacy_area,1,128,false);
   if(legacy_unlisted.kind!=MatchInputKind::tick || legacy_unlisted.held!=1 || legacy_unlisted.pressed!=128)
    throw std::runtime_error("Legacy !lifecycle unwhitelisted route 2 coordinates changed behavior");

   auto legacy_choice=make_home_area(2,3,76,132,119);
   legacy_choice.session.lifecycle.reset();
   legacy_choice.session.phase=FieldSessionPhase::attack_choice_pending;
   legacy_choice.session.action->action=1;
   const auto legacy_pass=client_input(legacy_choice,0,0,false);
   if(legacy_pass.kind!=MatchInputKind::action || legacy_pass.action!=MatchAction::pass)
    throw std::runtime_error("Legacy !lifecycle route 2 attack_choice_pending lost pass profile");
   legacy_choice.session.current.field.ball_owner=4;legacy_choice.session.current.field.ball_x=72;
   legacy_choice.session.current.field.ball_y=112;legacy_choice.session.current.clock.remaining=85;
   if(client_input(legacy_choice,0,0,false).kind!=MatchInputKind::tick)
    throw std::runtime_error("Legacy !lifecycle unwhitelisted route 2 attack_choice_pending changed behavior");
   legacy_choice.session.action->menu_route=1;legacy_choice.session.action->action=0;
   legacy_choice.session.current.field.ball_owner=6;
   const auto legacy_shot=client_input(legacy_choice,0,0,false);
   if(legacy_shot.kind!=MatchInputKind::action || legacy_shot.action!=MatchAction::shot)
    throw std::runtime_error("Legacy !lifecycle route 1 attack_choice_pending lost shot profile");
   legacy_choice.session.current.field.ball_owner=2;
   if(client_input(legacy_choice,0,0,false).kind!=MatchInputKind::tick)
    throw std::runtime_error("Legacy !lifecycle unwhitelisted route 1 attack_choice_pending changed behavior");
  }
  {
   const auto is_ack_phase=[](FieldSessionPhase p) {
    return p==FieldSessionPhase::keeper_area_defense_entry ||
     p==FieldSessionPhase::keeper_area_contact_clock_done ||
     p==FieldSessionPhase::keeper_area_contact_added_time ||
     p==FieldSessionPhase::keeper_area_prefix_added_time ||
     p==FieldSessionPhase::keeper_area_attack_continuation;
   };
   const auto make_action6_area=[](std::uint8_t side,bool with_opponent_contexts) {
    MatchRuntimeState area{};
    area.mode=MatchTimingMode::original_backed;
    area.last_sequence=41;
    area.session.lifecycle=ClassicMatchLifecycleContext{};
    area.session.action=ActionContext{};
    area.session.action->menu_route=2;
    area.session.action->action=6;
    area.session.area_ai_target=PhaseSessionState::AreaAiTarget{};
    area.session.current.field.side=side;
    area.session.current.field.ball_owner=side?std::uint8_t{19}:std::uint8_t{4};
    area.session.current.field.ball_x=side?std::uint8_t{36}:std::uint8_t{116};
    area.session.current.field.ball_y=124;
    if(with_opponent_contexts) {
     area.session.special_move_context=SpecialMoveSessionContext{};
     area.session.keeper_area=KeeperAreaContext{};
    }
    return area;
   };
   for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
    for(unsigned raw=static_cast<unsigned>(FieldSessionPhase::keeper_area_ai_chosen);
        raw<=static_cast<unsigned>(FieldSessionPhase::keeper_area_recovery_ready);++raw) {
     const auto phase=static_cast<FieldSessionPhase>(raw);
     const bool ack_phase=is_ack_phase(phase);
     auto area=make_action6_area(side,false);
     area.session.phase=phase;
     if(is_placeholder_presentation_pending(area.session)!=ack_phase)
      throw std::runtime_error("Action6 area placeholder pending flag mismatched match_runtime ack phase");
     const auto wait_input=client_input(area,4,128,false);
     if(wait_input.kind!=MatchInputKind::tick || wait_input.held || wait_input.pressed ||
        wait_input.action!=MatchAction::none || wait_input.target || wait_input.sequence!=42)
      throw std::runtime_error("Action6 area unacknowledged input leaked buttons or acknowledged prematurely");
     const auto ack_input=client_input(area,4,128,true);
     const auto expected_kind=ack_phase?MatchInputKind::presentation_complete:MatchInputKind::tick;
     if(ack_input.kind!=expected_kind || ack_input.held || ack_input.pressed ||
        ack_input.action!=MatchAction::none || ack_input.target || ack_input.sequence!=42)
      throw std::runtime_error("Action6 area acknowledged input mismatched match_runtime ack contract");
    }
   }
   auto away_recovery=make_action6_area(11,true);
   away_recovery.session.phase=FieldSessionPhase::keeper_area_recovery_ready;
   if(is_placeholder_presentation_pending(away_recovery.session))
    throw std::runtime_error("Away action6 keeper_area_recovery_ready claimed pending presentation");
   const auto away_recovery_input=client_input(away_recovery,4,128,true);
   if(away_recovery_input.kind!=MatchInputKind::tick || away_recovery_input.held || away_recovery_input.pressed)
    throw std::runtime_error("Away action6 keeper_area_recovery_ready leaked buttons or completed presentation");
   auto away_entry=make_action6_area(11,true);
   away_entry.session.phase=FieldSessionPhase::keeper_area_defense_entry;
   if(!is_placeholder_presentation_pending(away_entry.session))
    throw std::runtime_error("Away action6 keeper_area_defense_entry lacked pending presentation");
   const auto away_entry_ack=client_input(away_entry,4,128,true);
   if(away_entry_ack.kind!=MatchInputKind::presentation_complete || away_entry_ack.held || away_entry_ack.pressed)
    throw std::runtime_error("Away action6 keeper_area_defense_entry did not acknowledge presentation");

   auto restarted=make_action6_area(0,false);
   restarted.session.phase=FieldSessionPhase::keeper_area_defense_entry;
   restarted.session.boundary_restart.emplace();
   if(is_placeholder_presentation_pending(restarted.session) ||
      client_input(restarted,4,128,true).kind!=MatchInputKind::tick)
    throw std::runtime_error("Boundary-restart action6 state falsely triggered action6_area gate");

   auto no_target=make_action6_area(0,false);
   no_target.session.phase=FieldSessionPhase::keeper_area_defense_entry;
   no_target.session.area_ai_target.reset();
   if(is_placeholder_presentation_pending(no_target.session) ||
      client_input(no_target,4,128,true).kind!=MatchInputKind::tick)
    throw std::runtime_error("Missing-target action6 state falsely triggered action6_area gate");

   auto wrong_route=make_action6_area(0,false);
   wrong_route.session.phase=FieldSessionPhase::keeper_area_defense_entry;
   wrong_route.session.action->menu_route=1;
   if(is_placeholder_presentation_pending(wrong_route.session) ||
      client_input(wrong_route,4,128,true).kind!=MatchInputKind::tick)
    throw std::runtime_error("Non-route2 action6 state falsely triggered action6_area gate");

   for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
    for(const auto phase:{FieldSessionPhase::area_action6_race_winner,
        FieldSessionPhase::area_action6_race_timeout,
        FieldSessionPhase::area_action6_recovered_owner}) {
     auto area6=make_action6_area(side,false);
     area6.session.phase=phase;
     if(!is_placeholder_presentation_pending(area6.session))
      throw std::runtime_error("Area action6 ack phase lacked pending presentation");
     const auto wait_input=client_input(area6,4,128,false);
     if(wait_input.kind!=MatchInputKind::tick || wait_input.held || wait_input.pressed ||
        wait_input.action!=MatchAction::none || wait_input.target || wait_input.sequence!=42)
      throw std::runtime_error("Area action6 ack phase emitted premature completion or leaked buttons");
     const auto ack_input=client_input(area6,4,128,true);
     if(ack_input.kind!=MatchInputKind::presentation_complete || ack_input.held || ack_input.pressed ||
        ack_input.action!=MatchAction::none || ack_input.target || ack_input.sequence!=42)
      throw std::runtime_error("Area action6 ack phase failed to emit presentation_complete");
    }
    for(const auto phase:{FieldSessionPhase::area_action6_destination_pending,
        FieldSessionPhase::area_action6_control_pending,
        FieldSessionPhase::area_action6_recovered_control}) {
     auto area6=make_action6_area(side,false);
     area6.session.phase=phase;
     if(is_placeholder_presentation_pending(area6.session))
      throw std::runtime_error("Area action6 numeric phase falsely claimed pending presentation");
     for(const bool ack:{false,true}) {
      const auto tick_input=client_input(area6,4,128,ack);
      if(tick_input.kind!=MatchInputKind::tick || tick_input.held || tick_input.pressed ||
         tick_input.action!=MatchAction::none || tick_input.target || tick_input.sequence!=42)
       throw std::runtime_error("Area action6 numeric phase completed presentation or leaked buttons");
     }
    }
    auto control_ready=make_action6_area(side,false);
    control_ready.session.phase=FieldSessionPhase::area_action6_control_ready;
    if(is_placeholder_presentation_pending(control_ready.session))
     throw std::runtime_error("Area action6 control_ready falsely claimed pending presentation");
    for(const bool ack:{false,true}) {
     const auto poll=client_input(control_ready,4,128,ack);
     if(poll.kind!=MatchInputKind::tick || poll.held!=4 || poll.pressed!=128 ||
        poll.action!=MatchAction::none || poll.target || poll.sequence!=42)
      throw std::runtime_error("Area action6 control_ready dropped player buttons or misrouted input");
    }
   }
   auto away_dest=make_action6_area(11,false);
   away_dest.session.special_move_context=SpecialMoveSessionContext{};
   away_dest.session.phase=FieldSessionPhase::area_action6_destination_pending;
   if(is_placeholder_presentation_pending(away_dest.session) ||
      client_input(away_dest,4,128,true).kind!=MatchInputKind::tick ||
      client_input(away_dest,4,128,true).held || client_input(away_dest,4,128,true).pressed)
    throw std::runtime_error("Away area_action6_destination_pending misbehaved");

   for(const auto skipped:{FieldSessionPhase::area_pass_keeper_prepared,
       FieldSessionPhase::sampled_player3_pass_handoff,
       FieldSessionPhase::sampled_player3_empty_pass_destination}) {
    auto other=make_action6_area(0,false);
    other.session.phase=skipped;
    const auto passthrough=client_input(other,4,128,true);
    if(is_placeholder_presentation_pending(other.session) ||
       passthrough.kind!=MatchInputKind::tick || passthrough.held!=4 || passthrough.pressed!=128)
     throw std::runtime_error("Non-action6 phase in 104..113 was caught by area_action6 guard");
   }
   auto timeout_restarted=make_action6_area(0,false);
   timeout_restarted.session.phase=FieldSessionPhase::area_action6_race_timeout;
   timeout_restarted.session.boundary_restart.emplace();
   if(is_placeholder_presentation_pending(timeout_restarted.session) ||
      client_input(timeout_restarted,4,128,true).kind!=MatchInputKind::tick)
    throw std::runtime_error("Boundary-restart state falsely triggered area_action6 gate");

   auto timeout_no_target=make_action6_area(0,false);
   timeout_no_target.session.phase=FieldSessionPhase::area_action6_race_timeout;
   timeout_no_target.session.area_ai_target.reset();
   if(is_placeholder_presentation_pending(timeout_no_target.session) ||
      client_input(timeout_no_target,4,128,true).kind!=MatchInputKind::tick)
    throw std::runtime_error("Missing-target state falsely triggered area_action6 gate");

   auto timeout_wrong_route=make_action6_area(0,false);
   timeout_wrong_route.session.phase=FieldSessionPhase::area_action6_race_timeout;
   timeout_wrong_route.session.action->menu_route=1;
   if(is_placeholder_presentation_pending(timeout_wrong_route.session) ||
      client_input(timeout_wrong_route,4,128,true).kind!=MatchInputKind::tick)
    throw std::runtime_error("Non-route2 state falsely triggered area_action6 gate");
  }
  {
   for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
    for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed}) {
     for(const auto phase:{FieldSessionPhase::shot_pass_defenders_pending,
         FieldSessionPhase::shot_pass_variant_restored}) {
      MatchRuntimeState shot_pass{};shot_pass.mode=mode;shot_pass.last_sequence=41;
      shot_pass.session.phase=phase;shot_pass.session.current.field.side=side;
      shot_pass.session.current.field.ball_owner=side?std::uint8_t{14}:std::uint8_t{3};
      shot_pass.session.action=ActionContext{};shot_pass.session.action->menu_route=0;
      const auto ack=client_input(shot_pass,4,128);
      if(ack.kind!=MatchInputKind::presentation_complete || ack.held || ack.pressed ||
         ack.action!=MatchAction::none || ack.target || ack.sequence!=42)
       throw std::runtime_error("Shot-pass announcement/result phase did not emit presentation_complete");
     }
    }
    MatchRuntimeState added{};added.mode=MatchTimingMode::provisional_demo;added.last_sequence=41;
    added.session.phase=FieldSessionPhase::shot_pass_added_time;added.session.current.field.side=side;
    const auto added_ack=client_input(added,4,128);
    if(added_ack.kind!=MatchInputKind::presentation_complete || added_ack.held || added_ack.pressed ||
       added_ack.action!=MatchAction::none || added_ack.target || added_ack.sequence!=42)
     throw std::runtime_error("Provisional shot_pass_added_time did not emit presentation_complete");
    added.mode=MatchTimingMode::original_backed;
    const auto strict_added=client_input(added,4,128);
    if(strict_added.kind!=MatchInputKind::tick || strict_added.held!=4 || strict_added.pressed!=128 ||
       strict_added.sequence!=42)
     throw std::runtime_error("Strict shot_pass_added_time invented a presentation acknowledgement");
    for(const auto tick_phase:{FieldSessionPhase::shot_pass_defender_announced,
        FieldSessionPhase::shot_pass_defender_prepared,FieldSessionPhase::shot_pass_defender_compared,
        FieldSessionPhase::shot_pass_result_handler_entry,FieldSessionPhase::shot_pass_nonterminal_done,
        FieldSessionPhase::shot_pass_defenders_done,FieldSessionPhase::shot_pass_period_end}) {
     MatchRuntimeState other{};other.mode=MatchTimingMode::provisional_demo;other.last_sequence=41;
     other.session.phase=tick_phase;other.session.current.field.side=side;
     if(client_input(other,0,0).kind!=MatchInputKind::tick)
      throw std::runtime_error("Non-ack shot-pass phase was acknowledged as presentation");
    }
   }
  }
  {
   for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto route:{std::uint8_t{0},std::uint8_t{1},std::uint8_t{2}})
   for(const auto phase:{FieldSessionPhase::period_end,
       FieldSessionPhase::keeper_area_contact_period_end,
       FieldSessionPhase::keeper_area_prefix_period_end,
       FieldSessionPhase::area_pass_nonterminal_period_end,
       FieldSessionPhase::area_pass_terminal_period_end,
       FieldSessionPhase::area_pass_capture_period_end,
       FieldSessionPhase::area_pass_blocked_period_end,
       FieldSessionPhase::shot_pass_period_end,
       FieldSessionPhase::area_action4_period_end,
       FieldSessionPhase::area_action4_restart_period_end}) {
    MatchRuntimeState pe{};pe.last_sequence=41;pe.session.phase=phase;
    pe.session.lifecycle=ClassicMatchLifecycleContext{};
    pe.session.lifecycle->stage=ClassicMatchLifecycleStage::timed_match;
    pe.session.lifecycle->period27=std::uint8_t{1};
    pe.session.current.field.side=side;
    pe.session.current.field.ball_owner=side?std::uint8_t{17}:std::uint8_t{7};
    pe.session.action=ActionContext{};pe.session.action->menu_route=route;
    pe.session.action->action=route==2?std::uint8_t{6}:std::uint8_t{0};
    pe.session.keeper_area=KeeperAreaContext{255};
    pe.session.area_ai_target=PhaseSessionState::AreaAiTarget{};
    pe.session.area_defense=KeeperAreaDefenseContext{};
    pe.session.special_move_context=SpecialMoveSessionContext{};
    pe.session.special_move_context->story_stage2b=std::uint8_t{3};
    const auto sample=client_input(pe,15,128,true);
    if(sample.kind!=MatchInputKind::tick || sample.held || sample.pressed ||
       sample.action!=MatchAction::none || sample.target || sample.sequence!=42 ||
       is_classic_period_session_phase(phase) || !is_classic_period_end_phase(phase))
     throw std::runtime_error("Lifecycle period_end or sub-module *_period_end did not emit neutral tick");
   }
  }
  {
   MatchRuntimeState away_special{};away_special.last_sequence=41;
   away_special.session.phase=FieldSessionPhase::keeper_area_defense_preparation;
   away_special.session.lifecycle=ClassicMatchLifecycleContext{};
   away_special.session.current.field.side=11;
   away_special.session.action=ActionContext{};away_special.session.action->menu_route=1;
   away_special.session.special_move_context=SpecialMoveSessionContext{};
   away_special.session.special_move_context->menu=SpecialMoveMenuState{};
   away_special.session.special_move_context->menu->stage=SpecialMoveMenuStage::choosing;
   const auto choosing=client_input(away_special,4,4,false);
   if(choosing.kind!=MatchInputKind::tick || choosing.held!=4 || choosing.pressed!=4)
    throw std::runtime_error("Away-area special move chooser swallowed human navigation buttons");
   away_special.session.special_move_context->menu->stage=SpecialMoveMenuStage::denied;
   const auto denied=client_input(away_special,4,4,false);
   if(denied.kind!=MatchInputKind::presentation_complete || denied.held || denied.pressed)
    throw std::runtime_error("Away-area denied special move did not emit neutral presentation_complete");
  }
  test_lifecycle_client_isolation_and_held_keys();
 }catch(const std::exception& error) {
  std::fputs(error.what(),stderr);std::fputc('\n',stderr);return 1;
 }
}
