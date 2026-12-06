#include "captain/foul_wall_session.hpp"
#include <iostream>
#include <stdexcept>
#include <utility>

using namespace captain;
namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F>void rejects(F run){try{run();}catch(const std::invalid_argument&){return;}throw std::runtime_error("Malformed foul wall was accepted");}
struct Content {
 FieldPlayerProfiles profiles{};FieldDefenseContent attack{},defense{};
 BoundaryFoulWallContent wall{{1,128},{200,100,50,0}};
 Content(){profiles.ordinary.fill(0);profiles.skills.resize(1);profiles.skills[0].fill(16);
  attack.skill_selectors[0]={1,1,1};defense.skill_selectors[0]={1,1,1};
  attack.moves[0]={{0,0,80,0}};defense.moves[0]={{0,0,255,3}};
  for(unsigned i=0;i<192;++i){attack.strength_curve[i]=static_cast<std::uint8_t>(i);defense.strength_curve[i]=static_cast<std::uint8_t>(i);}}
};
void selected_wall(){
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(unsigned first=0;first<256;++first){
  const auto slot=(first&3u)==3?0u:first&3u;
  require(select_foul_wall_defender(side,static_cast<std::uint8_t>(first))==(side^11u)+3u+slot,
   "Wall selection lost actual E2low2/third-to-first alias or opposing side");}
}
void temporary_levels(){
 const Content c{};const FieldPlayerRecord actor{2,4,144,1,4},wall{14,4,144,1,5};
 const auto prepared=prepare_foul_wall(actor,wall,0,20,156,c.profiles,c.attack,c.defense);
 require(prepared.attack.preparation.skill_index==28 && prepared.attack.preparation.base_strength==28 &&
  prepared.defense.skill_index==32 && prepared.defense.base_strength==32 && prepared.defense.stamina_cost==1023,
  "Wall stat preparation missed temporary actor+2 / defender+3 levels or physical defense0");
 require(actor.level==4 && wall.level==5 && actor.flags==144 && wall.flags==144,
  "Wall preparation mutated original levels or stamina records");
 auto wrapped_actor=actor,wrapped_wall=wall;wrapped_actor.level=254;wrapped_wall.level=253;
 const auto wrapped=prepare_foul_wall(wrapped_actor,wrapped_wall,0,20,156,c.profiles,c.attack,c.defense);
 require(wrapped.attack.preparation.skill_index==16 && wrapped.defense.skill_index==16,
  "Temporary foul-wall levels failed original byte wrap");
}
void energy_once(){
 const Content c{};
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}}){
  const FieldPlayerRecord actor{static_cast<std::uint8_t>(side+2u),4,144,1,4};
  const FieldPlayerRecord wall{static_cast<std::uint8_t>((side^11u)+3u),4,144,1,5};
  const auto prepared=prepare_foul_wall(actor,wall,side,20,156,c.profiles,c.attack,c.defense);
  require(prepared.attack.energy.stamina==(side?400:320) && wall.flags==144 && wall.alternate_type==1,
   "Wall duel charged away actor or defender stamina, or missed home8F72");
 }
}
void owning_a10(){
 const Content c{};
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}}){
  const std::array<std::uint16_t,4> powers{100,50,25,0};
  for(unsigned code=0;code<4;++code){const auto compared=compare_foul_wall({powers[code],64,side,0,0,0},c.wall);
   require(compared.strength==32 && compared.result_code==code && compared.incoming_power==powers[code],
    "Foul wall lost owning A10 thresholds/*64 score or invented result1 power loss");}
 }
}
void style_and_wrap(){
 const Content c{};
 require(compare_foul_wall({1024,64,0,0,0,0},c.wall).score==0,"Wall comparison lost low16(power*64) wrap");
 for(const std::uint8_t style:{1,2,255})require(compare_foul_wall({0,64,0,0,0,style},c.wall).result_code==0,
  "Original nonzero wall style did not force result0");
 const auto critical=compare_foul_wall({1,64,11,0,248,0},c.wall);
 require(critical.special && critical.subtype==128 && critical.strength>=64,"Wall X128 did not retain genuine currentE3 critical eligibility");
 const auto weak=compare_foul_wall({0,22,0,1,248,0,true},c.wall);
 require(weak.defender_power==1 && !weak.special && weak.subtype==0 && weak.strength==0 && weak.score==255 && weak.result_code==0,
  "Weakened attacker energy bit did not propagate into 26:$8D06 foul-wall comparison");
}
void malformed(){
 const Content c{};rejects([]{select_foul_wall_defender(1,0);});
 rejects([&]{prepare_foul_wall({2,4,144,1,4},{15,4,144,1,5},0,20,156,c.profiles,c.attack,c.defense);});
 rejects([&]{compare_foul_wall({1,256,0,0,0,0},c.wall);});
 auto invalid=c.wall;invalid.comparison_variation[0]=0;rejects([&]{compare_foul_wall({1,64,0,0,0,0},invalid);});
 require(compare_foul_wall({100,64,0,0,0,0},c.wall).result_code==0,"Valid wall neighbor was rejected");
}
}
int main(){unsigned failures=0;
 const std::array<std::pair<const char*,void(*)()>,6> cases{{{"selected wall",selected_wall},{"temporary levels",temporary_levels},
  {"energy once",energy_once},{"owning A10",owning_a10},{"style and wrap",style_and_wrap},{"malformed",malformed}}};
 for(const auto& test:cases)try{test.second();}catch(const std::exception& error){std::cerr<<test.first<<": "<<error.what()<<'\n';++failures;}
 if(failures)return 1;std::cout<<"Foul wall session checks passed\n";return 0;
}
