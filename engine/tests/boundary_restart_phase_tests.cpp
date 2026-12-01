#include "captain/restart_route.hpp"
#include "captain/restart_options.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/match_save.hpp"
#include "captain/defender_selection.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
captain::PhaseSessionState foul(unsigned side,bool goal_area) {
 using namespace captain;PhaseSessionState s{};s.phase=FieldSessionPhase::field_restart_pending;
 auto& f=s.current.field;f.side=static_cast<std::uint8_t>(side);f.ball_owner=static_cast<std::uint8_t>(side+4);
 f.ball_x=goal_area?static_cast<std::uint8_t>(side?72:184):100;f.ball_y=132;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
 f.selected_defenders=1;s.current.clock.remaining=203;
 for(auto& p:f.roster)p={4,0,400};for(auto& p:f.motion){p.x=100u<<8;p.y=132u<<8;}
 s.action=ActionContext{};s.action->action=2;s.control=ControlContext{};s.control->controlled_player=1;
 s.control->last_carrier_cell=128;s.recovery=RecoveryContext{};s.experience=ExperienceState{};s.score=MatchScoreContext{};
 s.scheduling=SchedulingContext{};s.scheduling->selected_ids[0]=static_cast<std::uint8_t>(side?1:12);
 s.recovery->opposing_player=s.scheduling->selected_ids[0];s.area_sequence_result=4;
 s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={0,255,255,255,255};
 s.area_contact=AreaContactContext{};s.area_contact->strength=8;s.area_contact->loss=2;s.area_contact->score=128;s.area_contact->result=4;
 return s;
}
void general_field_foul_routes_without_invented_shot_progress() {
 using namespace captain;
 for(const auto side:{0u,11u})for(const auto area:{false,true}) {
  const auto s=foul(side,area);validate_phase_session(s);
  const auto routed=route_session_selected_restart(s);
  require(!routed.state.shot_progress,"General field foul invented a staged shot contact");
  require(routed.restart.route==(area?FieldRestartRoute::goal_area_restart:FieldRestartRoute::field_restart),
          "General foul did not follow the actual field or goal-area owning caller");
  require(routed.state.boundary_restart && routed.state.boundary_restart->caller==
          (area?BoundaryRestartCaller::goal_foul:BoundaryRestartCaller::field_foul),
          "General foul lost the genuine restart caller");
  for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}) {
   MatchRuntimeState runtime{};runtime.session=s;runtime.mode=mode;
   MatchContent content{};content.data=ShotContent{};
   const auto live=step_match(runtime,{MatchInputKind::tick,1},content);
   require(!live.unsupported && live.state.session.phase==FieldSessionPhase::restart_options_pending &&
    live.state.session.boundary_restart && live.state.last_sequence==1,
    "Actual field foul still stops before the general restart options caller");
   require(live.events.size()==2 && live.events[0].presentation.kind==ControlPresentationKind::script &&
    live.events[0].presentation.id==(area?31:43) && live.events[1].presentation.id==55,
    "Field foul omitted its actual caller and shared-options presentation requests");
   require(live.state.session.current.clock.remaining==203 && live.state.session.area_sequence_result==4 &&
    live.state.session.current.field.selected_defenders==1 && !live.state.session.shot_progress,
    "Runtime foul routing changed time, discarded real prefix/result, or invented shot provenance");
   if(mode==MatchTimingMode::original_backed) {
    const auto missing=step_match(live.state,{MatchInputKind::presentation_complete,2},content);
    require(missing.unsupported==UnsupportedCapability::presentation && missing.state.last_sequence==1 &&
     missing.state.session.phase==FieldSessionPhase::restart_options_pending,
     "Strict foul opening manufactured post-script fields or changed rejected state");
   }
   content.boundary_restart_observation=BoundaryRestartObservation{};
   content.boundary_restart_observation->presentation=BoundaryRestartPresentation{64,0,1};
   const auto opened=step_match(live.state,{MatchInputKind::presentation_complete,2},content);
   require(!opened.unsupported && opened.state.session.phase==FieldSessionPhase::restart_options &&
    opened.state.session.control->facing==64 && opened.state.session.restart_options->cursor==4,
    "Runtime foul opening failed to consume actual presentation and open the shared options");
   const auto chosen=step_match(opened.state,{MatchInputKind::tick,3,128,0},content);
   require(!chosen.unsupported && chosen.state.session.phase==FieldSessionPhase::restart_options_done &&
    chosen.state.session.current.clock.remaining==203 && chosen.state.session.area_sequence_result==4,
    "Real restart options failed held-A confirmation or repeated its completed clock");
  }
 }
}
}
int main(){try{general_field_foul_routes_without_invented_shot_progress();std::cout<<"PASS boundary_restart_phase_tests\n";}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
