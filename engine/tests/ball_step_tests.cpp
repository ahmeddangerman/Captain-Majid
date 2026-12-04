#include "captain/ball_step.hpp"
#include <iostream>
#include <stdexcept>
#include <cstdlib>
namespace {void check(bool v,const char*m){if(!v){std::cerr<<m<<'\n';std::exit(1);}}
template<class F>void rejects(F f){bool v=false;try{f();}catch(const std::invalid_argument&){v=true;}check(v,"Invalid ball step accepted");}}
int main(){try{
 using namespace captain;BallStepInput s{(120<<8)|64,(100<<8)|192,{256,0},110,150};
 auto r=advance_ball_to_next_cell(s);
 check(r.x==((128<<8)|64) && r.y==s.y && r.cell==122 && r.additions==8 &&
  r.event==BallStepEvent::cell_changed && !r.forced_destination,"Advance repeatedly within same frame until new cell");
 s.destination=122;r=advance_ball_to_next_cell(s);
 check(r.x==((132<<8)|64) && r.y==s.y && r.additions==8 && r.event==BallStepEvent::arrived,
  "Arrival snaps high coordinates to center and preserves fractional bytes");
 s.destination=150;s.velocity.x=65535;r=advance_ball_to_next_cell(s);
 check(r.additions==65 && r.x==((119<<8)|255) && r.cell==98,"Negative fractional velocity preserves borrow and long subcell loop");
 s.x=(207<<8)|64;s.current_cell=230;s.destination=5;s.velocity.x=256;r=advance_ball_to_next_cell(s);
 check(r.forced_destination && r.cell==5 && r.x==((52<<8)|64) && r.y==((124<<8)|192) &&
  r.event==BallStepEvent::arrived,"Outside field follows original forced destination, not player clamp");
 s.destination=s.current_cell;r=advance_ball_to_next_cell(s);
 check(r.additions==0 && r.x==s.x && r.event==BallStepEvent::already_at_destination,"Already at destination is untouched");
 s.destination=5;s.velocity={0,0};rejects([&]{advance_ball_to_next_cell(s);});
 s.velocity.x=256;s.destination=240;rejects([&]{advance_ball_to_next_cell(s);});
 BallStepInput outlet{1u<<8,124u<<8,{256,0},255,79};
 rejects([&]{advance_ball_to_next_cell(outlet);});
 r=advance_ball_to_next_cell(outlet,BallStepOrigin::home_keeper_outlet);
 check(r.additions==1 && r.forced_destination && r.cell==79,"Outside keeper outlet arrives at the target");
 outlet.x=47u<<8;
 r=advance_ball_to_next_cell(outlet,BallStepOrigin::home_keeper_outlet);
 check(r.additions==1 && !r.forced_destination && r.cell==5,"Keeper outlet crosses into the first field column");
 BallStepInput goal_release{212u<<8,124u<<8,{65535,0},255,79};
 rejects([&]{advance_ball_to_next_cell(goal_release);});
 r=advance_ball_to_next_cell(goal_release,BallStepOrigin::boundary_keeper_release);
 check(r.additions==1 && r.forced_destination && r.cell==79 && r.x==((100u<<8)|255u) && r.y==(140u<<8),
  "Away goal-kick release outside the field follows original forced arrival and fractional borrow");
 goal_release.x=208u<<8;goal_release.velocity.x=static_cast<std::uint16_t>(0u-256u);
 r=advance_ball_to_next_cell(goal_release,BallStepOrigin::boundary_keeper_release);
 check(r.additions==1 && !r.forced_destination && r.cell==233 && r.x==(207u<<8),
  "Away goal-kick release that enters the field must retain its real cell callback");
 BallStepInput cached{(48u<<8)|17u,(96u<<8)|211u,{25,252},6,5};
 rejects([&]{advance_ball_to_next_cell(cached);});
 r=advance_ball_to_next_cell(cached,BallStepOrigin::retained_classic_flight);
 check(r.x==((48u<<8)|42u) && r.y==((97u<<8)|207u) && r.cell==2 && r.additions==1 &&
  r.event==BallStepEvent::cell_changed && !r.forced_destination,
  "Actual numeric shot step must consume cached5FE before its first owning cell write");
 cached.current_cell=240;rejects([&]{advance_ball_to_next_cell(cached,BallStepOrigin::retained_classic_flight);});
 cached.current_cell=6;cached.x=47u<<8;rejects([&]{advance_ball_to_next_cell(cached,BallStepOrigin::retained_classic_flight);});
 std::cout<<"Ball coordinate step checks passed\n";
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
