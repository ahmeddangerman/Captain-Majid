#include "captain/match_runtime.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/defender_selection.hpp"
#include "captain/match_save.hpp"
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace {
using namespace captain;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
std::string bytes(const PhaseSessionState& s){std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();}
std::string saved(const MatchRuntimeState& s){std::ostringstream out(std::ios::binary);write_match_save(out,s,MatchContentIdentity{{1}});return out.str();}
void roundtrip(const MatchRuntimeState& s){const auto raw=saved(s);std::istringstream in(raw,std::ios::binary);auto loaded=std::make_unique<MatchRuntimeState>(load_match_save(in,MatchContentIdentity{{1}}));require(saved(*loaded)==raw,"General period runtime save did not roundtrip");}
std::unique_ptr<MatchRuntimeState> ending(std::uint8_t side,std::uint8_t owner,std::uint8_t action) {
 auto runtime=std::make_unique<MatchRuntimeState>();runtime->mode=MatchTimingMode::provisional_demo;runtime->demo_rng=47;runtime->last_sequence=9;
 auto& s=runtime->session;s.phase=FieldSessionPhase::period_end;
 auto& f=s.current.field;f.side=side;f.ball_owner=owner;f.ball_x=120;f.ball_y=140;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.elapsed=1;
 s.experience=ExperienceState{};s.experience->totals[10]=256;s.recovery=RecoveryContext{};
 s.control=ControlContext{};s.control->controlled_player=1;s.scheduling=SchedulingContext{};
 if(action<10){s.action=ActionContext{};s.action->action=action;}
 s.score=MatchScoreContext{2,1,0};validate_phase_session(s);return runtime;
}
std::unique_ptr<MatchStepResult> step_match_heap(const MatchRuntimeState& state,const MatchInput& input,const MatchContent& content) {
 return std::make_unique<MatchStepResult>(step_match(state,input,content));
}
void checks() {
 auto content_ptr=std::make_unique<MatchContent>();auto& content=*content_ptr;content.data=ShotContent{};
 for(unsigned side:{0u,11u})for(unsigned slot:{1u,3u,10u})for(unsigned action:{0u,1u,3u,9u,255u}) {
  const auto state=ending(static_cast<std::uint8_t>(side),static_cast<std::uint8_t>(side+slot),static_cast<std::uint8_t>(action));
  const auto before=bytes(state->session);
  const auto displayed=step_match_heap(*state,{MatchInputKind::tick,10},content);
  require(!displayed->unsupported,"General period display still depends on a captured owner/coordinate/action");
  require(displayed->state.session.phase==FieldSessionPhase::observed_period_display && displayed->state.last_sequence==10 &&
   displayed->events.size()==1 && displayed->events[0].presentation.kind==ControlPresentationKind::display &&
   displayed->events[0].presentation.id==51,"General period display changed original request or sequence");
  require(bytes(state->session)==before,"Period display mutated its input");
  const auto wrong=step_match_heap(displayed->state,{MatchInputKind::tick,11},content);
  require(wrong->unsupported==UnsupportedCapability::presentation && bytes(wrong->state.session)==bytes(displayed->state.session) &&
   wrong->state.last_sequence==10,"Period display accepted a missing acknowledgement or mutated rejection");
  const auto dispatch=step_match_heap(displayed->state,{MatchInputKind::presentation_complete,11},content);
  require(!dispatch->unsupported && dispatch->state.session.phase==FieldSessionPhase::observed_period_dispatch,
   "General period display acknowledgement is still route-specific");
  roundtrip(displayed->state);roundtrip(dispatch->state);
  const auto missing=step_match_heap(dispatch->state,{MatchInputKind::presentation_complete,12},content);
  require(missing->unsupported==UnsupportedCapability::period_transition && saved(missing->state)==saved(dispatch->state),
   "Period dispatcher guessed missing original context or changed its input");
 }
 content.data->field_players.ordinary.fill(0);content.data->field_players.skills.resize(1);
 content.data->goalkeepers.ordinary.fill(0);content.data->goalkeepers.skills.resize(1);
 content.data->world_step=WorldStepContent{};content.data->world_step->stamina_curve.fill(400);
 for(unsigned period=0;period<4;++period)for(bool tied:{false,true}) {
  auto runtime=ending(11,17,9);runtime->session.score=MatchScoreContext{2,static_cast<std::uint8_t>(tied?2:1),0};
  for(auto& player:runtime->session.current.field.roster)player={1,0,200};
  content.period_transition=ClassicPeriodSessionInput{};
  content.period_transition->finished_period=static_cast<ClassicMatchPeriod>(period);
  content.period_transition->kickoff_display_travel=std::uint16_t{0x1234};
  for(unsigned guard=0;guard<6;++guard) {
   const auto phase=runtime->session.phase;
   if(phase==FieldSessionPhase::goal_kickoff_pending || phase==FieldSessionPhase::match_result_pending ||
      phase==FieldSessionPhase::penalty_shootout_pending)break;
   const auto kind=phase==FieldSessionPhase::period_end ? MatchInputKind::tick : MatchInputKind::presentation_complete;
   auto next=step_match_heap(*runtime,{kind,runtime->last_sequence+1},content);
   require(!next->unsupported,"Explicit period context did not complete a general interval/result transition");
   if(phase!=FieldSessionPhase::period_end && phase!=FieldSessionPhase::observed_period_display)
    require(bool(next->period_resolution),"Runtime discarded explicit original period result metadata");
   *runtime=std::move(next->state);roundtrip(*runtime);
  }
  const bool next_period=period==0 || period==2 || (period==1 && tied);
  if(next_period) {
   require(runtime->session.phase==FieldSessionPhase::goal_kickoff_pending &&
    runtime->session.current.clock.remaining==(period==0?180:90) && runtime->session.control->travel_accumulator==0x1234,
    "Next period lost its original duration or explicit display observation");
  } else require(runtime->session.phase==(tied ? FieldSessionPhase::penalty_shootout_pending : FieldSessionPhase::match_result_pending),
   "General full-time decision did not preserve its pending result/PK endpoint");
 }
}
}
int main(){try{checks();std::cout<<"General Classic period runtime checks passed\n";return 0;}
 catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
