#include "captain/ai_action_candidate.hpp"
#include "captain/defender_selection.hpp"
#include "captain/shot_content.hpp"
#include "captain/area_ai_session.hpp"
#include <fstream>
#include <iostream>
#include <string>
namespace { constexpr std::uint8_t u8(unsigned v) noexcept { return static_cast<std::uint8_t>(v); } }
int main(int argc,char** argv) try {
 for (unsigned v : {0u,1u,2u,255u}) {
  if (captain::resolve_goal_area_action_subtype(0,0,static_cast<std::uint8_t>(v))!=v) return 1;
  if (captain::resolve_goal_area_action_subtype(0,0x83,static_cast<std::uint8_t>(v))!=0x83) return 1;
  if (captain::resolve_goal_area_action_subtype(1,0,static_cast<std::uint8_t>(v))!=0) return 1;
  if (captain::resolve_goal_area_action_subtype(1,7,static_cast<std::uint8_t>(v))!=7) return 1;
 }
 if(argc==2 && std::string(argv[1])=="--opponent-shot-skip") {
  unsigned id,action;
  while(std::cin>>id>>action) {
   if(id>255 || action>255)return 2;
   std::cout<<captain::opponent_area_shot_skips_defender(static_cast<std::uint8_t>(id),static_cast<std::uint8_t>(action))<<'\n';
  }
  return std::cin.eof()?0:2;
 }
 if(argc==2 && std::string(argv[1])=="--goal-area-subtype") {
  unsigned action,special,variant;
  while(std::cin>>action>>special>>variant) {
   if(action>255 || special>255 || variant>255)return 2;
   std::cout<<unsigned(captain::resolve_goal_area_action_subtype(static_cast<std::uint8_t>(action),static_cast<std::uint8_t>(special),static_cast<std::uint8_t>(variant)))<<'\n';
  }
  return 0;
 }
 if(argc==2 && std::string(argv[1])=="--one-two-recipient") {
  unsigned carrier,x,y;std::array<std::array<std::uint8_t,2>,10> positions{};
  while(std::cin>>carrier>>x>>y) {
   if(carrier>255 || x>255 || y>255)return 2;
   for(auto& position:positions)for(auto& axis:position){unsigned value;if(!(std::cin>>value) || value>255)return 2;axis=static_cast<std::uint8_t>(value);}
   auto result=captain::choose_ordinary_one_two_recipient(u8(carrier),u8(x),u8(y),positions);
   std::cout<<(result ? int(*result) : -1)<<'\n';
  }
  return std::cin.eof()?0:2;
 }
 if(argc==1) {
  std::array<std::array<std::uint8_t,2>,10> positions{};positions.fill({200,200});
  positions[5]={100,100};
  if(captain::choose_ordinary_one_two_recipient(17,100,100,positions))throw std::runtime_error("One-two must exclude carrier");
  positions[0]={119,119};positions[6]={101,101};
  if(captain::choose_ordinary_one_two_recipient(17,100,100,positions)!=12)throw std::runtime_error("One-two chooses first slot, not nearest");
  positions[0]={120,119};
  if(captain::choose_ordinary_one_two_recipient(17,100,100,positions)!=18)throw std::runtime_error("One-two excludes distance20");
  positions.fill({255,255});
  if(captain::choose_ordinary_one_two_recipient(17,0,0,positions))throw std::runtime_error("One-two distance must not wrap across byte endpoints");
 }
 if(argc==3 && std::string(argv[1])=="--pass-defender-generic") {
  std::ifstream file(argv[2],std::ios::binary);const auto content=captain::load_shot_content(file);if(!content.ai_pass_defense)return 2;
  unsigned id,flags,alternate,x,y,random,variant;std::array<std::uint8_t,10> teammates{};
  while(std::cin>>id>>flags>>alternate>>x>>y>>random>>variant){
   for(auto& t:teammates){unsigned value;if(!(std::cin>>value) || value>255)return 2;t=static_cast<std::uint8_t>(value);}
   if(id>255 || flags>255 || alternate>255 || x>255 || y>255 || random>255 || variant>255)return 2;
   try{std::cout<<unsigned(captain::choose_generic_ai_pass_defense(u8(id),u8(flags),u8(alternate),u8(x),u8(y),u8(random),u8(variant),teammates,content.field_players,*content.ai_pass_defense))<<'\n';}
   catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
  }
  return std::cin.eof()?0:2;
 }
 if(argc==3 && std::string(argv[1])=="--area-pass-defender-generic") {
  std::ifstream file(argv[2],std::ios::binary);const auto content=captain::load_shot_content(file);
  if(!content.ai_area_choice || !content.ai_pass_defense)return 2;
  unsigned id,flags,alternate,x,y,random;
  while(std::cin>>id>>flags>>alternate>>x>>y>>random){
   if(id>255 || flags>255 || alternate>255 || x>255 || y>255 || random>255)return 2;
   try{std::cout<<unsigned(captain::choose_generic_ai_goal_area_pass_defense(u8(id),u8(flags),u8(alternate),u8(x),u8(y),u8(random),content.field_players,*content.ai_area_choice,*content.ai_pass_defense))<<'\n';}
   catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
  }
  return std::cin.eof()?0:2;
 }
 if(argc==3 && std::string(argv[1])=="--pass-defender-final") {
  std::ifstream file(argv[2],std::ios::binary);const auto content=captain::load_shot_content(file);if(!content.ai_pass_defense)return 2;
  unsigned type,flags,alternate,x,y,random,variant;std::array<std::uint8_t,10> teammates{};
  while(std::cin>>type>>flags>>alternate>>x>>y>>random>>variant){
   for(auto& t:teammates){unsigned value;if(!(std::cin>>value) || value>255)return 2;t=static_cast<std::uint8_t>(value);}
   if(type>255 || flags>255 || alternate>255 || x>255 || y>255 || random>255 || variant>255)return 2;
   try{std::cout<<unsigned(captain::choose_ordinary_ai_pass_defense(u8(type),u8(flags),u8(alternate),u8(x),u8(y),u8(random),u8(variant),teammates,*content.ai_pass_defense))<<'\n';}
   catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
  }
  return std::cin.eof()?0:2;
 }
 if(argc==3 && std::string(argv[1])=="--pass-defender") {
  std::ifstream file(argv[2],std::ios::binary);const auto content=captain::load_shot_content(file);
  if(!content.ai_pass_defense)return 2;
  unsigned type,flags,alternate,x,y,random;
  while(std::cin>>type>>flags>>alternate>>x>>y>>random){
   if(type>255 || flags>255 || alternate>255 || x>255 || y>255 || random>255)return 2;
   try{const auto result=captain::choose_ai_pass_defense_candidate(u8(type),u8(flags),u8(alternate),u8(x),u8(y),u8(random),*content.ai_pass_defense);std::cout<<unsigned(result.category)<<' '<<unsigned(result.row)<<' '<<unsigned(result.candidate)<<'\n';}
   catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
  }
  return std::cin.eof()?0:2;
 }
 if(argc==3 && std::string(argv[1])=="--keeper-ai") {
  std::ifstream file(argv[2],std::ios::binary);const auto content=captain::load_shot_content(file);
  if(!content.ai_keeper_choice)return 2;
  unsigned type,flags,alt,route,random;
  while(std::cin>>type>>flags>>alt>>route>>random){
   if(type>255 || flags>255 || alt>255 || route>255 || random>255)return 2;
   try {const auto result=captain::choose_opponent_keeper_action({11,u8(type),u8(flags),u8(alt),0},content.goalkeepers,u8(route),u8(random),*content.ai_keeper_choice);
    std::cout<<unsigned(result.action)<<' '<<unsigned(result.subtype)<<'\n';
   } catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
  }
  return std::cin.eof()?0:2;
 }
 if(argc==3 && std::string(argv[1])=="--generic-goal-area") {
  std::ifstream file(argv[2],std::ios::binary);const auto content=captain::load_shot_content(file);if(!content.ai_area_choice || !content.ai_goal_area_choice)return 2;
  unsigned flags,alt,carrier,x,y,first,second,variant;
  while(std::cin>>flags>>alt>>carrier>>x>>y>>first>>second>>variant) {
   std::array<std::array<std::uint8_t,2>,10> positions{};
   for(auto& p:positions)for(auto& v:p){unsigned n;if(!(std::cin>>n)||n>255)return 2;v=u8(n);}
   if(flags>255||alt>255||carrier>255||x>255||y>255||first>255||second>255||variant>255)return 2;
   try {const auto c=captain::choose_generic_goal_area_candidate(u8(carrier),u8(flags),u8(alt),u8(x),u8(y),u8(first),content.field_players,*content.ai_goal_area_choice,*content.ai_area_choice);
    std::cout<<unsigned(c.category)<<' '<<unsigned(c.row)<<' '<<unsigned(c.candidate)<<' ';
    try {const auto r=captain::plan_generic_goal_area_pass(u8(carrier),u8(flags),u8(alt),u8(x),u8(y),u8(first),u8(second),u8(variant),positions,content.field_players,*content.ai_goal_area_choice,*content.ai_area_choice);
     std::cout<<unsigned(r.action)<<' '<<unsigned(r.subtype)<<' '<<unsigned(r.random_first)<<' '<<(r.recipient?int(*r.recipient):-1)<<' '<<(r.cell?int(*r.cell):-1)<<'\n';}
    catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
   }catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
  }
  return std::cin.eof()?0:2;
 }
 if(argc==3 && std::string(argv[1])=="--generic-field-plan") {
  std::ifstream file(argv[2],std::ios::binary);const auto content=captain::load_shot_content(file);
  if(!content.ai_field_choice || !content.ai_area_choice)return 2;
  unsigned flags,alt,carrier,x,y,first,second;
  while(std::cin>>flags>>alt>>carrier>>x>>y>>first>>second) {
   std::array<std::array<std::uint8_t,2>,10> positions{};
   for(auto& p:positions)for(auto& v:p){unsigned n;if(!(std::cin>>n)||n>255)return 2;v=u8(n);}
   if(flags>255||alt>255||carrier>255||x>255||y>255||first>255||second>255)return 2;
   try {const auto c=captain::choose_generic_ai_field_candidate(u8(carrier),u8(flags),u8(alt),u8(x),u8(y),u8(first),content.field_players,*content.ai_field_choice);
    std::cout<<unsigned(c.category)<<' '<<unsigned(c.row)<<' '<<unsigned(c.candidate)<<' ';
    if(c.candidate==1 && content.ai_field_choice->no_variant_zero_shot_options && (*content.ai_field_choice->no_variant_zero_shot_options)[0]) {std::cout<<"0 0 "<<first<<" -1 -1\n";continue;}
    if(c.candidate==3 && content.ai_field_choice->empty_action2_options && (*content.ai_field_choice->empty_action2_options)[0]) {std::cout<<"2 0 "<<first<<" -1 -1\n";continue;}
    try {const auto r=captain::plan_generic_ai_field_pass(u8(carrier),u8(flags),u8(alt),u8(x),u8(y),u8(first),u8(second),positions,content.field_players,*content.ai_field_choice,*content.ai_area_choice);
     std::cout<<unsigned(r.action)<<' '<<unsigned(r.subtype)<<' '<<unsigned(r.random_first)<<' '<<(r.recipient?int(*r.recipient):-1)<<' '<<(r.cell?int(*r.cell):-1)<<'\n';}
    catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
   }catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
  }
  return std::cin.eof()?0:2;
 }
 if(argc==3 && std::string(argv[1])=="--field-plan") {
  std::ifstream file(argv[2],std::ios::binary);const auto content=captain::load_shot_content(file);
  if(!content.ai_field_choice || !content.ai_area_choice)return 2;
  unsigned type,flags,alt,carrier,x,y,first,second;
  while(std::cin>>type>>flags>>alt>>carrier>>x>>y>>first>>second) {
   std::array<std::array<std::uint8_t,2>,10> positions{};
   for(auto& p:positions)for(auto& v:p){unsigned n;if(!(std::cin>>n)||n>255)return 2;v=u8(n);}
   if(type>255||flags>255||alt>255||carrier>255||x>255||y>255||first>255||second>255)return 2;
   try {const auto r=captain::plan_ai_field_pass_candidate(u8(type),u8(flags),u8(alt),u8(carrier),u8(x),u8(y),u8(first),u8(second),positions,*content.ai_field_choice,*content.ai_area_choice);
    std::cout<<unsigned(r.action)<<' '<<unsigned(r.subtype)<<' '<<unsigned(r.random_first)<<' '<<(r.recipient?int(*r.recipient):-1)<<' '<<(r.cell?int(*r.cell):-1)<<'\n';
   }catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
  }
  return std::cin.eof()?0:2;
 }
 if(argc==3 && std::string(argv[1])=="--field") {
  std::ifstream file(argv[2],std::ios::binary);const auto content=captain::load_shot_content(file);
  if(!content.ai_field_choice)return 2;
  unsigned type,flags,alt,x,y,r;
  while(std::cin>>type>>flags>>alt>>x>>y>>r) {
   if(type>255 || flags>255 || alt>255 || x>255 || y>255 || r>255)return 2;
   try {const auto result=captain::choose_ai_field_candidate(u8(type),u8(flags),u8(alt),u8(x),u8(y),u8(r),*content.ai_field_choice);
    std::cout<<unsigned(result.category)<<' '<<unsigned(result.row)<<' '<<unsigned(result.candidate)<<'\n';
   }catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
  }
  return std::cin.eof()?0:2;
 }
 if(argc==3 && std::string(argv[1])=="--opponent-shot-contact") {
  std::ifstream file(argv[2],std::ios::binary);const auto content=captain::load_shot_content(file);
  unsigned id,type,stamina,level,subtype,variant,power,first,second,mode;
  while(std::cin>>id>>type>>stamina>>level>>subtype>>variant>>power>>first>>second>>mode) {
   if(id>255 || type>255 || stamina>65535 || level>255 || subtype>255 || variant>255 || power>65535 || first>255 || second>255 || mode>255)return 2;
   const auto r=captain::compare_opponent_area_shot_defender({static_cast<std::uint8_t>(id),static_cast<std::uint8_t>(type),static_cast<std::uint8_t>(stamina),static_cast<std::uint8_t>(stamina>>8),static_cast<std::uint8_t>(level)},static_cast<std::uint8_t>(subtype),static_cast<std::uint8_t>(variant),static_cast<std::uint16_t>(power),static_cast<std::uint8_t>(first),static_cast<std::uint8_t>(second),static_cast<std::uint8_t>(mode),content);
   const auto& d=r.defender;const auto& z=r.comparison;
   std::cout<<d.energy.stamina<<' '<<d.energy.cost<<' '<<unsigned(d.preparation.move_effect)<<' '<<z.defender_power<<' '<<unsigned(z.strength)<<' '<<unsigned(z.loss)<<' '<<unsigned(z.score)<<' '<<unsigned(z.result_code)<<' '<<unsigned(z.subtype)<<' '<<z.incoming_power<<'\n';
  }
  return std::cin.eof()?0:2;
 }
 if(argc==3 && std::string(argv[1])=="--contact") {
  std::ifstream file(argv[2],std::ios::binary);const auto content=captain::load_shot_content(file);
  unsigned id,type,flags,alt,level,attack,attack_subtype,variant,defense,subtype,incoming,first,second;
  while(std::cin>>id>>type>>flags>>alt>>level>>attack>>attack_subtype>>variant>>defense>>subtype>>incoming>>first>>second) {
   if(id>255||type>255||flags>255||alt>255||level>255||attack>255||attack_subtype>255||variant>255||defense>255||subtype>255||incoming>65535||first>255||second>255)return 2;
   try {const auto r=captain::compare_area_defender({u8(id),u8(type),u8(flags),u8(alt),u8(level)},u8(attack),u8(attack_subtype),u8(variant),u8(defense),u8(subtype),static_cast<std::uint16_t>(incoming),u8(first),u8(second),content);
    const auto& c=r.comparison;std::cout<<r.defender.energy.stamina<<' '<<r.defender.energy.cost<<' '<<unsigned(r.defender.preparation.move_effect)<<' '<<c.defender_power<<' '<<unsigned(c.strength)<<' '<<unsigned(c.loss)<<' '<<unsigned(c.score)<<' '<<unsigned(c.result_code)<<' '<<unsigned(c.subtype)<<' '<<c.incoming_power<<'\n';
   }catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
  }
  return std::cin.eof()?0:2;
 }
 if(argc==3 && std::string(argv[1])=="--defender") {
  std::ifstream file(argv[2],std::ios::binary);const auto content=captain::load_shot_content(file);
  unsigned id,type,flags,alt,level,attack,attack_subtype,variant,defense,subtype;
  while(std::cin>>id>>type>>flags>>alt>>level>>attack>>attack_subtype>>variant>>defense>>subtype) {
   if(id>255||type>255||flags>255||alt>255||level>255||attack>255||attack_subtype>255||variant>255||defense>255||subtype>255)return 2;
   try {const auto r=captain::prepare_area_defender({u8(id),u8(type),u8(flags),u8(alt),u8(level)},u8(attack),u8(attack_subtype),u8(variant),u8(defense),u8(subtype),content);
    std::cout<<unsigned(r.preparation.base_strength)<<' '<<unsigned(r.preparation.move_effect)<<' '<<r.energy.cost<<' '<<r.energy.stamina<<' '<<r.energy.weakened<<' '<<r.energy.carry<<'\n';
   }catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
  }
  return std::cin.eof()?0:2;
 }
 if(argc==3 && std::string(argv[1])=="--prepare") {
  std::ifstream file(argv[2],std::ios::binary);const auto content=captain::load_shot_content(file);
  unsigned id,type,flags,alt,level,action,variant,subtype,first,second;
  while(std::cin>>id>>type>>flags>>alt>>level>>action>>variant>>subtype>>first>>second) {
   if(id>255||type>255||flags>255||alt>255||level>255||action>255||variant>255||subtype>255||first>255||second>255)return 2;
   try {auto r=captain::prepare_opponent_area_action({u8(id),u8(type),u8(flags),u8(alt),u8(level)},u8(action),u8(variant),u8(subtype),u8(first),u8(second),content);
    std::cout<<r.preparation.stamina_cost<<' '<<unsigned(r.preparation.move_effect)<<' '<<unsigned(r.move_flags)<<' '<<r.action_power.power<<' '<<unsigned(r.action_power.subtype)<<' '<<r.energy.stamina<<'\n';
   }catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
  }
  return std::cin.eof()?0:2;
 }
 if(argc==3 && std::string(argv[1])=="--plan") {
  std::ifstream file(argv[2],std::ios::binary);const auto content=captain::load_shot_content(file);
  if(!content.ai_area_choice)return 2;
  unsigned type,flags,alt,carrier,x,y,r,s,variant;
  while(std::cin>>type>>flags>>alt>>carrier>>x>>y>>r>>s>>variant) {
   std::array<std::array<std::uint8_t,2>,10> positions{};
   for(auto& position:positions)for(auto& value:position){unsigned n;if(!(std::cin>>n)||n>255)return 2;value=u8(n);}
   if(type>255||flags>255||alt>255||carrier>255||x>255||y>255||r>255||s>255||variant>255)return 2;
   try {const auto result=captain::plan_ai_area_action(u8(type),u8(flags),u8(alt),u8(carrier),u8(x),u8(y),u8(r),u8(s),u8(variant),positions,*content.ai_area_choice);
    std::cout<<unsigned(result.action)<<' '<<unsigned(result.subtype)<<' '<<unsigned(result.random_first)<<' '<<(result.recipient?int(*result.recipient):-1)<<' '<<(result.cell?int(*result.cell):-1)<<'\n';
   }catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
  }
  return std::cin.eof()?0:2;
 }
 if(argc==3 && std::string(argv[1])=="--recipient-profile") {
  std::ifstream file(argv[2],std::ios::binary);const auto content=captain::load_shot_content(file);
  if(!content.ai_area_choice)return 2;
  unsigned type,flags,alt,carrier,x,r,s;
  while(std::cin>>type>>flags>>alt>>carrier>>x>>r>>s) {
   std::array<std::array<std::uint8_t,2>,10> positions{};
   for(auto& position:positions)for(auto& value:position){unsigned n;if(!(std::cin>>n)||n>255)return 2;value=u8(n);}
   if(type>255||flags>255||alt>255||carrier>255||x>255||r>255||s>255)return 2;
   try {const auto result=captain::choose_profiled_ai_area_recipient(u8(type),u8(flags),u8(alt),u8(carrier),u8(x),u8(r),u8(s),positions,*content.ai_area_choice);
    std::cout<<unsigned(result.action)<<' '<<unsigned(result.random_first)<<' '<<(result.recipient?int(*result.recipient):-1)<<' '<<(result.cell?int(*result.cell):-1)<<'\n';
   }catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
  }
  return std::cin.eof()?0:2;
 }
 if(argc==2 && std::string(argv[1])=="--recipient") {
  unsigned entry,carrier,x,r,s;
  while(std::cin>>entry>>carrier>>x>>r>>s) {
   std::array<std::array<std::uint8_t,2>,10> positions{};
   for(auto& position:positions)for(auto& value:position){unsigned n;if(!(std::cin>>n)||n>255)return 2;value=u8(n);}
   if(entry>255||carrier>255||x>255||r>255||s>255)return 2;
   try {const auto result=captain::choose_ai_area_recipient(u8(entry),u8(carrier),u8(x),u8(r),u8(s),positions);
    std::cout<<unsigned(result.action)<<' '<<unsigned(result.random_first)<<' '<<(result.recipient?int(*result.recipient):-1)<<' '<<(result.cell?int(*result.cell):-1)<<'\n';
   }catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
  }
  return std::cin.eof()?0:2;
 }
 if(argc==3 && (std::string(argv[1])=="--area" || std::string(argv[1])=="--action")) {
  std::ifstream file(argv[2],std::ios::binary);const auto content=captain::load_shot_content(file);
  if(!content.ai_area_choice)return 2;
  unsigned type,flags,alt,x,y,r;
  while(std::cin>>type>>flags>>alt>>x>>y>>r) {
   if(type>255||flags>255||alt>255||x>255||y>255||r>255)return 2;
   try {
    if(std::string(argv[1])=="--action") {
     const auto result=captain::choose_ai_area_action(u8(type),u8(flags),u8(alt),u8(x),u8(y),u8(r),*content.ai_area_choice);
     std::cout<<unsigned(result.action)<<' '<<unsigned(result.subtype)<<'\n';
    } else {
     const auto result=captain::choose_ai_area_candidate(u8(type),u8(flags),u8(alt),u8(x),u8(y),u8(r),*content.ai_area_choice);
     std::cout<<unsigned(result.category)<<' '<<unsigned(result.row)<<' '<<unsigned(result.candidate)<<'\n';
    }
   } catch(const std::invalid_argument&){std::cout<<"unsupported\n";}
  }
  return std::cin.eof()?0:2;
 }
 if(argc==2 && std::string(argv[1])=="--batch") {
  unsigned a,b,c,d,r;
  while(std::cin>>a>>b>>c>>d>>r) {
   if(a>255 || b>255 || c>255 || d>255 || r>255)return 2;
   std::cout<<unsigned(captain::choose_ai_action_candidate({{u8(a),u8(b),u8(c),u8(d)}},u8(r)))<<'\n';
  }
  return std::cin.eof()?0:2;
 }
 if(argc!=1)return 2;
 captain::AiKeeperContent keeper{};keeper.team_id=3;keeper.rows[0][0]=0x01;keeper.special_options[0]={{2,0}};
 captain::PlayerProfileMappings mapping{};mapping.team_types={35};
 auto keeper_special=captain::choose_opponent_keeper_action({11,0,0,0,0},mapping,0,0,keeper);
 auto keeper_regular=captain::choose_opponent_keeper_action({11,0,0,0,0},mapping,0,1,keeper);
 if(keeper_special.action!=0 || keeper_special.subtype!=2 || keeper_regular.action!=1 || keeper_regular.subtype)return 1;
 for(unsigned i=8;i<12;++i)keeper.rows[0][i]=0x55;
 const auto direct_keeper=captain::choose_opponent_keeper_action({11,0,0,0,0},mapping,3,181,keeper);
 if(direct_keeper.action!=5 || direct_keeper.subtype!=0)return 1;
 for(unsigned i=8;i<12;++i)keeper.rows[0][i]=0x66;
 const auto direct_keeper6=captain::choose_opponent_keeper_action({11,0,0,0,0},mapping,3,181,keeper);
 if(direct_keeper6.action!=6 || direct_keeper6.subtype!=0)return 1;
 try {captain::choose_opponent_keeper_action({11,0,0,0,0},mapping,2,0,keeper);return 1;}catch(const std::invalid_argument&){}
 captain::AiFieldChoiceContent field{};field.profile_rows.fill(255);field.profile_rows[23]=0;field.rows.resize(1);
 for(auto& pair:field.low_x_categories)pair={255,255};
 field.low_x_categories[0]={0,4};
 field.rows[0][16]=0x23;field.rows[0][4]=0x56;
 captain::PlayerProfileMappings generic_field{};generic_field.generic_slot_offsets[5]=0;generic_field.team_types={119};field.profile_rows[119]=0;
 const auto generic_choice=captain::choose_generic_ai_field_candidate(16,0,0,112,124,0,generic_field,field);
 if(generic_choice.category!=16 || generic_choice.row!=0 || generic_choice.candidate!=2)return 1;
 const auto middle=captain::choose_ai_field_candidate(23,0,0,112,124,0,field);
 const auto left=captain::choose_ai_field_candidate(23,0,0,52,84,1,field);
 if(middle.category!=16 || middle.row!=0 || middle.candidate!=2 || left.category!=4 || left.candidate!=6)return 1;
 try {captain::choose_ai_field_candidate(0,0,0,112,124,0,field);return 1;}catch(const std::invalid_argument&){}
 std::array<std::array<std::uint8_t,2>,10> teammates{};
 for(unsigned i=0;i<10;++i)teammates[i]={{static_cast<std::uint8_t>(60+10*i),static_cast<std::uint8_t>(80+8*i)}};
 captain::AiAreaChoiceContent field_shared{};field_shared.recipient_rows.resize(1);field_shared.recipient_rows[0].fill(41);
 field.recipient_profile_rows.fill(255);field.recipient_profile_rows[23]=0;
 field.rows[0][16]=field.rows[0][20]=0x22;
 const auto field_retry=captain::plan_ai_field_pass_candidate(23,0,0,19,112,124,1,0,teammates,field,field_shared);
 if(field_retry.action!=2 || field_retry.random_first!=128 || field_retry.recipient)return 1;
 try {captain::plan_ai_field_pass_candidate(23,0,0,19,160,124,1,0,teammates,field,field_shared);return 1;}catch(const std::invalid_argument&){}
 field.empty_pass_options=std::array<std::uint8_t,118>{};(*field.empty_pass_options)[23]=1;
 const auto empty_options_pass=captain::plan_ai_field_pass_candidate(23,0,0,19,160,124,1,0,teammates,field,field_shared);
 if(empty_options_pass.action!=1 || empty_options_pass.recipient!=20 || empty_options_pass.subtype)return 1;
 field.recipient_profile_rows[119]=0;(*field.empty_pass_options)[0]=1;
 const auto generic_pass=captain::plan_generic_ai_field_pass(16,0,0,160,124,1,0,teammates,generic_field,field,field_shared);
 if(generic_pass.action!=1 || generic_pass.recipient!=20 || generic_pass.subtype)return 1;
 const auto retry=captain::choose_ai_area_recipient(41,19,120,1,0,teammates);
 if(retry.action!=4 || retry.random_first!=128 || retry.recipient)return 1;
 const std::array<std::uint8_t,4> candidates{{0x01,0x23,0x45,0x67}};
 captain::AiPassDefenseContent pass_defense{};pass_defense.profile_rows.resize(23);pass_defense.rows.resize(1);
 pass_defense.rows[0][16]=0x22;
 std::array<std::uint8_t,10> home_types{};
 if(captain::choose_ordinary_ai_pass_defense(23,0,0,108,124,0,1,home_types,pass_defense)!=0)return 1;
 captain::PlayerProfileMappings generic_map{};generic_map.generic_slot_offsets[8]=0;generic_map.team_types={119};
 pass_defense.profile_rows.resize(120);pass_defense.tackle_options.resize(118);
 pass_defense.rows[0][16]=0x00;
 if(captain::choose_generic_ai_pass_defense(19,0,0,108,124,0,0,home_types,generic_map,pass_defense)!=1)return 1;
 pass_defense.rows[0][16]=0x11;
 if(captain::choose_generic_ai_pass_defense(19,0,0,108,124,0,0,home_types,generic_map,pass_defense)!=2)return 1;
 generic_map.team_types.clear();
 try {captain::choose_generic_ai_pass_defense(19,0,0,108,124,0,0,home_types,generic_map,pass_defense);return 1;}catch(const std::invalid_argument&){}
 pass_defense.rows[0][16]=0x22;
 try {captain::choose_ordinary_ai_pass_defense(23,0,0,108,124,0,0,home_types,pass_defense);return 1;}catch(const std::invalid_argument&){}
 pass_defense.block_options.resize(118);
 if(captain::choose_ordinary_ai_pass_defense(23,0,0,108,124,0,0,home_types,pass_defense)!=0)return 1;
 pass_defense.block_options[23]=captain::AiPassDefenseSpecial{1,{}};
 try {captain::choose_ordinary_ai_pass_defense(23,0,0,108,124,0,0,home_types,pass_defense);return 1;}catch(const std::invalid_argument&){}
 pass_defense.block_options[23]=captain::AiPassDefenseSpecial{2,std::uint8_t{24}};
 if(captain::choose_ordinary_ai_pass_defense(23,0,0,108,124,0,0,home_types,pass_defense)!=0)return 1;
 home_types[9]=24;
 try {captain::choose_ordinary_ai_pass_defense(23,0,0,108,124,0,0,home_types,pass_defense);return 1;}catch(const std::invalid_argument&){}
 if(captain::choose_ordinary_ai_pass_defense(23,0,0,108,124,0,1,home_types,pass_defense)!=0)return 1;
 for(unsigned r=0;r<256;++r)
  if(captain::choose_ai_action_candidate(candidates,u8(r))!=(r&7u))return 1;
 const std::array<std::uint8_t,4> duplicates{{0x99,0x99,0x99,0x92}};
 if(captain::choose_ai_action_candidate(duplicates,6)!=9 || captain::choose_ai_action_candidate(duplicates,7)!=2)return 1;
 captain::AiAreaChoiceContent synthetic{};synthetic.profile_rows={0};synthetic.cells[0]={5,32};synthetic.rows.resize(1);
 synthetic.rows[0][44]=0x01;synthetic.rows[0][45]=0x32;
 const auto first=captain::choose_ai_area_action(35,0,0,51,124,0,synthetic);
 const auto second=captain::choose_ai_area_action(35,0,0,51,124,1,synthetic);
 const auto third=captain::choose_ai_area_action(35,0,0,51,124,2,synthetic);
 if(first.action!=4 || first.subtype || second.action!=6 || second.subtype || third.action!=6 || third.subtype!=1)return 1;
 try {captain::choose_ai_area_action(35,0,0,51,124,3,synthetic);return 1;}catch(const std::invalid_argument&){}
 captain::AiGoalAreaChoiceContent goal_ai{};goal_ai.rows.resize(1);goal_ai.profile_rows[119]=0;goal_ai.rows[0][32]=0x22;
 synthetic.recipient_profile_rows.resize(85,0);synthetic.recipient_rows.resize(1);synthetic.recipient_rows[0].fill(41);
 const auto goal_candidate=captain::choose_generic_goal_area_candidate(16,0,0,51,124,0,generic_field,goal_ai,synthetic);
 if(goal_candidate.category!=32 || goal_candidate.candidate!=2)return 1;
 const auto goal_pass=captain::plan_generic_goal_area_pass(16,0,0,51,124,0,0,1,teammates,generic_field,goal_ai,synthetic);
 if(goal_pass.action!=1 || goal_pass.recipient!=20 || goal_pass.subtype)return 1;
 captain::AiAreaChoiceContent plan_area{};
 plan_area.cells[0]={captain::field_cell_at(static_cast<std::uint8_t>(183u^255u),static_cast<std::uint8_t>(152u^255u)),0};
 plan_area.profile_rows.assign(86,0);plan_area.recipient_profile_rows.assign(86,0);
 plan_area.rows.resize(1);plan_area.rows[0][12]=0x21;plan_area.rows[0][13]=0x30;
 plan_area.recipient_rows.resize(2);
 plan_area.recipient_rows[0].fill(12); // Preferred slot 13, strategy 0.
 plan_area.recipient_rows[1].fill(13); // Preferred slot 13, strategy 1 (mutates random on fallback).
 for(const auto variant:{std::uint8_t{1},std::uint8_t{2}}) {
  const auto pass119=captain::plan_ai_area_action(119,0,0,12,183,152,0,0,variant,teammates,plan_area);
  if(pass119.action!=1 || pass119.subtype || pass119.recipient!=13 || pass119.cell!=captain::field_cell_at(teammates[1][0],teammates[1][1]))return 1;
  const auto alt119=captain::plan_ai_area_action(35,128,119,12,183,152,0,0,variant,teammates,plan_area);
  if(alt119.action!=1 || alt119.subtype || alt119.recipient!=13 || alt119.cell!=pass119.cell)return 1;
  const auto clear119=captain::plan_ai_area_action(119,0,0,12,183,152,1,0,variant,teammates,plan_area);
  if(clear119.action!=6 || clear119.subtype || clear119.recipient)return 1;
  const auto sub119=captain::plan_ai_area_action(119,0,0,12,183,152,2,0,variant,teammates,plan_area);
  if(sub119.action!=6 || sub119.subtype!=1 || sub119.recipient)return 1;
 }
 plan_area.recipient_profile_rows[120-35]=1;
 std::array<std::array<std::uint8_t,2>,10> ahead_teammates{};ahead_teammates.fill({200,120});
 const auto fallback120=captain::plan_ai_area_action(120,0,0,12,183,152,0,0,2,ahead_teammates,plan_area);
 if(fallback120.action!=4 || fallback120.subtype || fallback120.random_first!=128 || fallback120.recipient)return 1;
 try {captain::plan_ai_area_action(119,0,0,12,183,152,0,0,0,teammates,plan_area);return 1;}catch(const std::invalid_argument&){}
 try {captain::plan_ai_area_action(121,0,0,12,183,152,0,0,1,teammates,plan_area);return 1;}catch(const std::invalid_argument&){}
 plan_area.recipient_profile_rows.resize(84);
 try {captain::plan_ai_area_action(119,0,0,12,183,152,0,0,1,teammates,plan_area);return 1;}catch(const std::invalid_argument&){}
 std::cout<<"AI candidate selection checks passed\n";
} catch(const std::exception& e) { std::cerr << e.what() << "\n"; return 2; }
