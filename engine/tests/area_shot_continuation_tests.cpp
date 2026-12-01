#include "captain/area_shot_continuation.hpp"
#include "captain/keeper_session.hpp"
#include "opponent_area_shot_session_tests.hpp"
using namespace captain;
using namespace opponent_area_shot_tests;
namespace {
PhaseSessionState presented() {
 auto s=fixture();s.area_defender_cursor=s.action->cursor;s.recovery->opposing_player=1;
 s.phase=FieldSessionPhase::keeper_area_attack_continuation;return s;
}
void rejects_snapshot(const PhaseSessionState& s) {
 bool rejected=false;try{roundtrip(s);}catch(const std::invalid_argument&){rejected=true;}
 require(rejected,"Malformed normal area-shot snapshot roundtripped");
}
void continuation_units() {
 const auto content=synthetic_content();auto source=presented();roundtrip(source);
 const auto original=bytes(source);
 auto ready=continue_session_opponent_area_shot_after_presentation(source,64,0,*content.contact).state;
 require(ready.phase==FieldSessionPhase::shot_approach_ready && ready.current.clock.remaining==175 &&
  ready.current.field.elapsed==2 && ready.action->menu_route==0 && ready.control->facing==64 &&
  ready.current.field.motion[field_motion_index(1)].status==7 && bytes(source)==original,
  "Post-script8 attack clock/status or atomicity differs");roundtrip(ready);
 rejects_unchanged(ready,[&]{continue_session_opponent_area_shot_after_presentation(ready,0,0,*content.contact);});
 rejects_unchanged(source,[&]{continue_session_opponent_area_shot_after_presentation(source,1,0,*content.contact);});
 rejects_unchanged(source,[&]{continue_session_opponent_area_shot_after_presentation(source,0,0,*content.contact,0);});
 auto unopposed=source;unopposed.current.field.selected_defenders=0;unopposed.scheduling->selected_ids.fill(0);
 unopposed.action->cursor=unopposed.area_defender_cursor=0;unopposed.area_defense->actions.fill(255);
 rejects_unchanged(unopposed,[&]{continue_session_opponent_area_shot_after_presentation(unopposed,0,0,*content.contact);});
 roundtrip(continue_session_opponent_area_shot_after_presentation(unopposed,0,0,*content.contact,3).state);
 for(const auto times:std::array<std::array<unsigned,3>,3>{{{{20,0,45}},{{1,5,44}},{{0,0,4}}}}) {
  auto s=source;s.current.clock.remaining=static_cast<std::uint16_t>(times[0]);
  s.current.clock.extra_time=static_cast<std::uint8_t>(times[1]);
  const auto next=continue_session_opponent_area_shot_after_presentation(s,0,16,*content.contact).state;
  require(static_cast<unsigned>(next.phase)==times[2],"Wrong normal-area attack clock boundary");roundtrip(next);
  if(next.phase==FieldSessionPhase::period_end || next.phase==FieldSessionPhase::attack_clock_added_time) {
   auto bad=next;bad.current.field.elapsed=0;rejects_snapshot(bad);
  }
  if(next.phase==FieldSessionPhase::attack_clock_added_time) {
   auto resumed=resume_session_opponent_area_shot_attack_clock(next);roundtrip(resumed);
   require(resumed.current.clock.remaining==next.current.clock.remaining && resumed.current.clock.extra_time==next.current.clock.extra_time &&
    resumed.current.field.elapsed==next.current.field.elapsed,"Added-time acknowledgement repeated numeric clock effects");
  }
 }
 ShotApproachContent approach{};approach.outer_distance.fill(2);approach.inner_distance.fill(3);approach.inner_distance_next=3;
 for(unsigned owner=12;owner<=21;++owner)for(unsigned subtype:{1u,2u})for(unsigned rng:{0u,1u,128u,255u}) {
  auto s=ready;s.current.field.ball_owner=static_cast<std::uint8_t>(owner);s.recovery->attack_subtype=static_cast<std::uint8_t>(subtype);
  s.current.field.random_first=static_cast<std::uint8_t>(rng);
  const auto target=prepare_session_opponent_area_shot_approach(s,approach).state;roundtrip(target);
  require(!target.shot_flight->loose_ball && target.shot_flight->destination==5+(rng&1) &&
   target.current.field.random_first==(rng>>1) && target.action->power==s.action->power,
   "Normal subtypes must preserve power and consume one target bit");
 }
 ready.current.field.ball_x=52;ready.current.field.ball_y=132;ready.current.field.ball_cell=6;ready.current.field.random_first=1;
 auto target=prepare_session_opponent_area_shot_approach(ready,approach).state;target.saved_ball_flight_flag=1;
 auto midfield=target;midfield.shot_flight->destination=120;rejects_snapshot(midfield);
 MovementGeometryContent geometry{};geometry.direction_thresholds.fill(65535);
 BallVelocityContent velocity{};velocity.quarter_wave.fill(256);
 auto same=begin_session_opponent_area_shot_flight(target,{173,239,0x1234,0xabcd},geometry,velocity);roundtrip(same);
 require(same.phase==FieldSessionPhase::ball_already_arrived && same.current.field.ball_x==52 && same.current.field.ball_y==132 &&
  same.ball_trajectory->x==(52u<<8|173u) && same.ball_trajectory->y==(132u<<8|239u) &&
  same.ball_trajectory->vx==0x1234 && same.ball_trajectory->vy==0xabcd && !same.current.field.selected_defenders &&
  !same.current.field.elapsed && !same.saved_ball_flight_flag && !same.ball_trajectory->flags,
  "Same-cell shot must retain fractions/old velocity and clear shot counters/flight flag");
 auto entry=enter_session_opponent_area_shot_keeper(same);roundtrip(entry);
 const auto normal=prepare_session_keeper_entry(entry);roundtrip(normal);
 require(normal.phase==FieldSessionPhase::keeper_presentation_pending && normal.current.field.selected_defenders==1 &&
  !normal.scheduling->selected_ids[0] && !normal.recovery->opposing_player,"Normal home keeper was not selected");
 entry.current.field.keepers[0].stun=6;const auto stunned=prepare_session_keeper_entry(entry);roundtrip(stunned);
 require(stunned.phase==FieldSessionPhase::stunned_keeper_pending && !stunned.current.field.selected_defenders,
  "Stunned keeper must keep the empty flight prefix");
 for(const auto& clear_queue:std::array<PhaseSessionState,2>{same,stunned}) {
  auto bad=clear_queue;bad.current.field.selected_defenders=1;bad.scheduling->selected_ids[0]=2;rejects_snapshot(bad);
 }
 auto flight=same;flight.phase=FieldSessionPhase::ball_advance_ready;flight.current.field.ball_x=68;flight.current.field.ball_cell=30;
 flight.ball_trajectory->x=68u<<8|173u;flight.ball_trajectory->vx=65280;flight.ball_trajectory->vy=0;
 // Exclude field contact selection to exercise numeric cell callbacks/arrival.
 for(auto& player:flight.current.field.motion)player.status=1;
 for(const auto phase:{FieldSessionPhase::ball_advance_ready,FieldSessionPhase::ball_cell_callback}) {
  for(unsigned forged_cell:{0u,255u}) {
   auto bad=flight;bad.phase=phase;bad.current.field.ball_cell=static_cast<std::uint8_t>(forged_cell);rejects_snapshot(bad);
  }
  auto outside=flight;outside.phase=phase;outside.current.field.ball_x=47;outside.current.field.ball_cell=255;
  outside.ball_trajectory->x=47u<<8;rejects_snapshot(outside);
  auto stationary=flight;stationary.phase=phase;stationary.ball_trajectory->vx=stationary.ball_trajectory->vy=0;rejects_snapshot(stationary);
 }
 unsigned callbacks=0;
 for(unsigned guard=0;flight.phase==FieldSessionPhase::ball_advance_ready && guard<10;++guard) {
  flight=advance_session_opponent_area_shot_ball_cell(flight).state;roundtrip(flight);
  if(flight.phase==FieldSessionPhase::ball_cell_callback){flight=resolve_session_opponent_area_shot_ball_cell(flight);++callbacks;roundtrip(flight);}
 }
 require(callbacks && flight.phase==FieldSessionPhase::ball_arrival_callback,"Numeric shot never reached its goalkeeper cell");
 auto unsnapped=flight;++unsnapped.current.field.ball_x;unsnapped.ball_trajectory->x+=256u;rejects_snapshot(unsnapped);
 const auto lowx=flight.ball_trajectory->x&255u,lowy=flight.ball_trajectory->y&255u;
 const auto snapped=enter_session_opponent_area_shot_keeper(flight);roundtrip(snapped);
 require(snapped.current.field.ball_x==52 && snapped.current.field.ball_y==132 &&
  (snapped.ball_trajectory->x&255u)==lowx && (snapped.ball_trajectory->y&255u)==lowy,
  "Keeper arrival changed fractional coordinates");
 auto contested=flight;contested.current.field.selected_defenders=1;contested.scheduling->selected_ids[0]=2;
 rejects_unchanged(contested,[&]{enter_session_opponent_area_shot_keeper(contested);});
 const std::vector<void(*)(PhaseSessionState&)> corruptions={
  [](PhaseSessionState&s){s.pending=PendingTerminalContact{};},[](PhaseSessionState&s){s.shot_progress=ShotContactProgress{};},
  [](PhaseSessionState&s){s.area_defense->actions[2]=3;},[](PhaseSessionState&s){s.action->cursor=5;},
  [](PhaseSessionState&s){s.control->controlled_player=0;},[](PhaseSessionState&s){s.current.field.teams[0].formation=4;},
  [](PhaseSessionState&s){s.keeper_area->selection_counter=0;},[](PhaseSessionState&s){s.area_sequence_result=2;},
  [](PhaseSessionState&s){s.area_pass_contact=AreaPassContactContext{};},[](PhaseSessionState&s){s.keeper_menu_action=0;}
 };
 for(const auto corrupt:corruptions) {
  auto bad=ready;corrupt(bad);bool rejected=false;try{validate_phase_session(bad);}catch(const std::invalid_argument&){rejected=true;}
  require(rejected,"Malformed continuation state was accepted");
 }
}
}
int main(){try{continuation_units();std::cout<<"General area-shot continuation checks passed\n";return 0;}
 catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
