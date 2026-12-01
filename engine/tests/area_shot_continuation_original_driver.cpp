#include "captain/area_shot_continuation.hpp"
#include "captain/keeper_session.hpp"
#include "opponent_area_shot_session_tests.hpp"

namespace {
using namespace captain;
namespace previous = opponent_area_shot_tests;
using Ram = std::array<std::uint8_t,2048>;

Ram decode_ram(const std::string& hex) {
 if(hex.size()!=4096)throw std::invalid_argument("Expected a 2048-byte RAM observation");
 const auto nibble=[](char ch) {
  if(ch>='0' && ch<='9')return unsigned(ch-'0');
  if(ch>='a' && ch<='f')return unsigned(ch-'a'+10);
  throw std::invalid_argument("Invalid RAM hexadecimal digit");
 };
 Ram ram{};
 for(unsigned i=0;i<ram.size();++i)ram[i]=static_cast<std::uint8_t>(nibble(hex[2*i])*16+nibble(hex[2*i+1]));
 return ram;
}

PhaseSessionState capture(const Ram& ram,FieldSessionPhase phase) {
 auto s=previous::captured(ram);
 s.phase=phase;
 auto& field=s.current.field;
 if(field.selected_defenders>s.scheduling->selected_ids.size())throw std::invalid_argument("Invalid original defender count");
 for(unsigned i=field.selected_defenders;i<s.scheduling->selected_ids.size();++i)s.scheduling->selected_ids[i]=0;
 for(unsigned i=0;i<field.teams.size();++i)field.teams[i]={ram[0x2c+2*i],ram[0x2d+2*i]};
 if(phase>=FieldSessionPhase::shot_flight_pending && phase<=FieldSessionPhase::shot_keeper_entry) {
  s.shot_flight=ShotFlightContext{ram[0x62b],ram[0x638],ram[0x61a],false};
  s.saved_ball_flight_flag=ram[0x61b];
 }
 if(phase>=FieldSessionPhase::ball_advance_ready && phase<=FieldSessionPhase::shot_keeper_entry) {
  s.ball_trajectory=BallTrajectoryContext{
   static_cast<std::uint16_t>(previous::word(ram,0x634)),static_cast<std::uint16_t>(previous::word(ram,0x636)),
   static_cast<std::uint16_t>(previous::word(ram,0x639)),static_cast<std::uint16_t>(previous::word(ram,0x63b)),ram[0x62c],ram[0x61b]};
 }
 return s;
}

void project(const PhaseSessionState& s) {
 const auto& field=s.current.field;
 const auto emit=[](auto value){std::cout<<+value<<' ';};
 emit(field.selected_defenders);
 for(auto id:s.scheduling->selected_ids)emit(id);
 emit(field.movement_region);
 emit(s.recovery->attack_subtype);
 emit(s.recovery->ball_variant);
 emit(s.recovery->x_jitter_control);
 if(s.shot_flight) {
  emit(s.shot_flight->distance);emit(s.shot_flight->destination);emit(s.shot_flight->counter);emit(s.shot_flight->loose_ball);
 } else for(unsigned i=0;i<4;++i)emit(0);
 if(s.ball_trajectory) {
  const auto& t=*s.ball_trajectory;
  emit(t.x);emit(t.y);emit(t.vx);emit(t.vy);emit(t.direction);emit(t.flags);
 } else for(unsigned i=0;i<6;++i)emit(0);
 previous::projection(s,-1);
}
}

int main(int argc,char** argv) {
 try {
  if(argc!=3)throw std::invalid_argument("Usage: area-shot-continuation-original-driver PACK VELOCITY");
  std::ifstream pack(argv[1],std::ios::binary),velocity_file(argv[2],std::ios::binary);
  const auto content=load_shot_content(pack);
  const auto velocity=read_ball_velocity_content(velocity_file);
  if(!content.contact || !content.movement || !content.approach)throw std::invalid_argument("Required phase content is missing");
  std::string mode,hex;
  unsigned phase,facing,motion;
  while(std::cin>>mode>>phase>>facing>>motion>>hex) {
   try {
    if(facing>255 || motion>255)throw std::invalid_argument("Invalid presentation bytes");
    const auto ram=decode_ram(hex);
    auto s=capture(ram,static_cast<FieldSessionPhase>(phase));
    previous::roundtrip(s);
    if(mode=="prefix")s=advance_profiled_area_prefix_clock(s,content).state;
    else if(mode=="movement-reward")s=advance_session_area_result_dispatch(s,content).state;
    else if(mode=="clock") {
     const auto unopposed=s.current.field.selected_defenders ? std::optional<std::uint8_t>{} : std::optional{ram[0x43d]};
     s=continue_session_opponent_area_shot_after_presentation(s,static_cast<std::uint8_t>(facing),
       static_cast<std::uint8_t>(motion),*content.contact,unopposed).state;
    } else if(mode=="resume")s=resume_session_opponent_area_shot_attack_clock(s);
    else if(mode=="approach")s=prepare_session_opponent_area_shot_approach(s,*content.approach).state;
    else if(mode=="flight") {
     const AreaShotFlightPosition position{ram[0x634],ram[0x636],static_cast<std::uint16_t>(previous::word(ram,0x639)),
      static_cast<std::uint16_t>(previous::word(ram,0x63b))};
     s=begin_session_opponent_area_shot_flight(s,position,content.movement->geometry,velocity);
    } else if(mode=="cell")s=advance_session_opponent_area_shot_ball_cell(s).state;
    else if(mode=="callback")s=resolve_session_opponent_area_shot_ball_cell(s);
    else if(mode=="arrival")s=enter_session_opponent_area_shot_keeper(s);
    else if(mode=="keeper")s=prepare_session_keeper_entry(s);
    else if(mode=="guarded-arrival") {
     previous::rejects_unchanged(s,[&]{enter_session_opponent_area_shot_keeper(s);});
    } else throw std::invalid_argument("Unknown continuation stage");
    previous::roundtrip(s);
    project(s);
   } catch(const std::exception& error) {
    std::cerr<<mode<<" phase "<<phase<<": "<<error.what()<<'\n';
    return 1;
   }
  }
  return std::cin.eof()?0:2;
 } catch(const std::exception& error) {
  std::cerr<<error.what()<<'\n';
  return 1;
 }
}
