#include "captain/field_interruption.hpp"
#include "captain/defender_outcome.hpp"
#include <cstdlib>
#include <iostream>
#include <stdexcept>
namespace{void req(bool b,const char*m){if(!b){std::cerr<<m<<'\n';std::exit(1);}}}
int main(){
 captain::FieldInterruptionInput in{0,1,3,2,0,120,100,63,{}};in.state.status.fill(7);in.state.keeper_penalties={8,9};
 auto r=captain::resolve_field_interruption(in);req(r.triggered&&r.result_code==4&&r.state.status[21]==0&&r.state.keeper_penalties[0]==0&&r.restart->route==captain::FieldRestartRoute::field_restart&&r.restart->situation==0,"ordinary threshold and resets");
 req(in.state.status[21]==7&&in.state.keeper_penalties[0]==8,"input unchanged");
 in.random_first=64;r=captain::resolve_field_interruption(in);req(!r.triggered&&r.state.status==in.state.status&&!r.restart,"outside inclusive threshold unchanged");
 in.ball_x=0xb0;in.ball_y=0x60;in.random_first=15;r=captain::resolve_field_interruption(in);req(r.triggered&&r.restart->route==captain::FieldRestartRoute::goal_area_restart,"opposing goal-area threshold and route");
 in.random_first=16;req(!captain::resolve_field_interruption(in).triggered,"goal-area threshold upper boundary");
 in.possession_side=11;in.random_first=15;r=captain::resolve_field_interruption(in);req(r.restart->route==captain::FieldRestartRoute::field_restart,"own goal area uses field route");
 for(auto y:{0x5f,0xa0}){in.ball_y=y;in.random_first=63;req(captain::resolve_field_interruption(in).triggered,"outside vertical band uses ordinary threshold");}
 in.ball_y=100;in.ball_x=120;in.random_first=0;
 for(auto code:{1,2,3}){in.result_code=code;r=captain::resolve_field_interruption(in);req(!r.triggered&&r.result_code==code&&r.state.status==in.state.status,"existing nonzero result unchanged");}
 in.result_code=0;in.selected_defenders=0;req(!captain::resolve_field_interruption(in).triggered,"empty selected list bypasses override");in.selected_defenders=1;
 for(auto action:{5,6}){in.defense_action=action;req(!captain::resolve_field_interruption(in).triggered,"field actions5/6 bypass");}
 in.defender_id=0;in.defense_action=4;req(!captain::resolve_field_interruption(in).triggered,"keeper action4 bypass");in.defense_action=5;req(captain::resolve_field_interruption(in).triggered,"keeper action5 is not field action5 bypass");
 in.result_code=4;r=captain::resolve_field_interruption(in);req(!r.triggered&&r.restart&&r.state.status==in.state.status,"existing result4 routes without another reset");
 // Full 22-slot stun & both keeper penalty clear when interruption fires cleanly
 captain::FieldInterruptionInput chain{0,3,15,1,0,80,96,15,{}};
 for(std::size_t i=0;i<22;++i)chain.state.status[i]=static_cast<std::uint8_t>((i%5u)+1u);
 chain.state.keeper_penalties={45,62};
 const auto fired=captain::resolve_field_interruption(chain);
 req(fired.triggered&&fired.result_code==4&&fired.restart&&fired.restart->route==captain::FieldRestartRoute::field_restart,"chained defender interruption failed");
 for(std::size_t i=0;i<22;++i)req(fired.state.status[i]==0,"interruption did not clear all 22 status bytes");
 req(fired.state.keeper_penalties[0]==0&&fired.state.keeper_penalties[1]==0,"interruption did not clear both keeper penalties");
 // Reject invalid result_code / defense_action / defender_id atomically
 for(auto bad_fn:{0,1,2}){
  auto bad=chain;
  if(bad_fn==0)bad.result_code=5;
  else if(bad_fn==1)bad.defense_action=7;
  else bad.defender_id=22;
  bool threw=false;try{(void)captain::resolve_field_interruption(bad);}catch(const std::invalid_argument&){threw=true;}
  req(threw,"invalid interruption parameter was accepted");
 }
 const auto outcome=captain::resolve_defender_outcome({4,11,15,3,2,{}});req(outcome.route==captain::DefenderRoute::restart_decision&&outcome.ball_owner==15&&outcome.possession_side==11,"result4 does not award possession as result3");
 bool bad=false;in.possession_side=1;try{captain::resolve_field_interruption(in);}catch(const std::invalid_argument&){bad=true;}req(bad,"invalid side rejected");
 std::cout<<"Field interruption checks passed\n";
}
