#include "captain/runtime_random.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/field_state_io.hpp"
#include "captain/area_ai_session.hpp"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <limits>
#include <sstream>
#include <string>
#include <stdexcept>
#include <vector>
using namespace captain;
static void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F> static void rejects(F action,const char* message){
 try{action();}catch(const std::invalid_argument&){return;}throw std::runtime_error(message);
}
static std::array<std::uint8_t,2048> read_ram(const char* path){
 std::ifstream input(path,std::ios::binary);std::array<std::uint8_t,2048> ram{};
 if(!input.read(reinterpret_cast<char*>(ram.data()),ram.size()) || input.peek()!=EOF)throw std::runtime_error("Invalid RAM capture");return ram;
}
static std::string cursor_bytes(const ObservedAnnouncementWaitCursor& cursor){
 std::ostringstream out(std::ios::out|std::ios::binary);write_field_state(out,cursor.field);
 out<<':'<<cursor.remaining_frames<<':'<<cursor.next_observation<<':'<<cursor.provenance.values_known<<':'
    <<(cursor.provenance.index?int(*cursor.provenance.index):-1);return out.str();
}
static ObservedAnnouncementWaitFrame observed_frame(const ObservedAnnouncementWaitCursor& cursor){
 ObservedAnnouncementWaitFrame frame{};frame.observation=cursor.next_observation;
 frame.field=cursor.field;frame.provenance=cursor.provenance;frame.incoming_carry=true;frame.models_single_random_update=true;
 frame.memory.bytes.fill(17);project_field_random_memory(*frame.field,frame.memory);frame.memory.known.fill(true);
 frame.memory.bytes[0xe1]=*cursor.provenance.index;frame.memory.bytes[0xe2]=cursor.field.random_first;frame.memory.bytes[0xe3]=cursor.field.random_second;
 return frame;
}
static ShotContent synthetic_shot_content(){
 ShotContent content{};content.field_players.ordinary.fill(0);content.field_players.skills.resize(1);
 content.defense.skill_selectors[3]={1,1,1};content.defense.moves[3]={{3,0,9,0}};content.defense.strength_curve.fill(64);
 content.field_comparison.attack_groups[0]=2;content.field_comparison.defense_groups[3]=1;
 content.field_comparison.eligibility.resize(10);content.field_comparison.variation.resize(10,{100,100});
 content.field_comparison.thresholds={200,100,50,0};return content;
}
static PreparedAreaContact bridge_wait_random(const ObservedAnnouncementWaitCursor& completed,const ShotContent& content){
 require(completed.remaining_frames==0 && completed.provenance.values_known,"Cannot bridge unfinished/unknown wait");
 require(opponent_area_shot_skips_defender(0,4) && !opponent_area_shot_skips_defender(2,3),"Wait bridge dispatch differs");
 const FieldPlayerRecord defender{2,1,100,0,0};
 const auto result=compare_opponent_area_shot_defender(defender,1,1,8,completed.field.random_first,completed.field.random_second,1,content);
 const auto selection=select_field_comparison(0,3,defender.player_id,content.field_comparison);
 const auto expected=roll_defender_strength({result.defender.preparation.base_strength,completed.field.random_first,completed.field.random_second,selection.range,selection.offset,result.defender.energy.weakened,selection.eligible,1,defender.player_id,0});
 require(result.comparison.strength==expected.strength,"Completed wait random bytes were not bridged into defender roll");
 return result;
}
static void tracked_random_tests(){
 RuntimeRandomMemory memory{};memory.known.fill(true);memory.bytes.fill(17);
 const ReferenceRandomState state{255,42,91};const RuntimeRandomProvenance known{std::uint8_t{255},true};
 const auto old=advance_runtime_random(state,memory,true);
 const auto actual=advance_tracked_runtime_random(state,memory,known,true);
 require(actual && old && actual->state.index==old->state.index && actual->state.first==old->state.first && actual->state.second==old->state.second && actual->carry==old->carry,"Tracked random arithmetic differs");
 require(!advance_tracked_runtime_random(state,memory,{std::nullopt,true},true),"Unknown index accepted");
 require(!advance_tracked_runtime_random(state,memory,{std::uint8_t{255},false},true),"Unknown E2/E3 values accepted");
 require(!advance_tracked_runtime_random(state,memory,{std::uint8_t{254},true},true),"Mismatched index accepted");
 require(!advance_tracked_runtime_random(state,memory,{},true),"Default unknown provenance accepted");
 for(auto address:{0x3ffu,0x7ffu,0x7fu}){
  memory.known[address]=false;require(!advance_tracked_runtime_random(state,memory,known,true),"Missing tracked RAM accepted");memory.known[address]=true;
 }
 std::optional<std::uint8_t> index=std::uint8_t{255};bool values_known=true;const auto bytes=memory.bytes;
 invalidate_unmodeled_random_frame_inputs(memory,index,values_known);
 require(!index && !values_known && memory.bytes==bytes,"Three-argument invalidation retained provenance or modified bytes");
 for(unsigned address=0;address<2048;++address){
  const bool unsafe=address<0x80 || (address>=0x300 && address<0x400) || address>=0x700;
  require(memory.known[address]!=unsafe,"Three-argument invalidation retained stale RAM");
 }
}
static void observed_wait_tests(){
 // Omitted field observations must not project a fabricated all-zero player byte.
 const auto zero_cursor=begin_observed_announcement_wait(FieldPhaseState{},{std::uint8_t{0},true},1);
 const auto zero_before=cursor_bytes(zero_cursor);
 ObservedAnnouncementWaitFrame missing_field{};
 missing_field.provenance={std::uint8_t{0},true};missing_field.incoming_carry=true;missing_field.models_single_random_update=true;
 for(auto address:{0xe1u,0xe2u,0xe3u,0x700u,0x780u})missing_field.memory.known[address]=true;
 rejects([&]{advance_observed_announcement_wait_frame(zero_cursor,missing_field);},"Missing field observation fabricated zero player RAM");
 require(cursor_bytes(zero_cursor)==zero_before,"Missing field rejection mutated cursor");
 missing_field.field=FieldPhaseState{};
 require(advance_observed_announcement_wait_frame(zero_cursor,missing_field).remaining_frames==0,"Explicit zero field observation was rejected");
 FieldPhaseState field{};field.random_first=42;field.random_second=91;
 rejects([&]{begin_observed_announcement_wait(field,{std::nullopt,true},2,7);},"Wait began without index");
 rejects([&]{begin_observed_announcement_wait(field,{std::uint8_t{255},false},2,7);},"Wait began without E2/E3 provenance");
 const auto cursor=begin_observed_announcement_wait(field,{std::uint8_t{255},true},2,7);const auto before=cursor_bytes(cursor);
 const auto sample=observed_frame(cursor);const auto sample_memory=sample.memory;
 const auto reject_frame=[&](const std::optional<ObservedAnnouncementWaitFrame>& frame){
  rejects([&]{advance_observed_announcement_wait_frame(cursor,frame);},"Invalid wait observation accepted");
  require(cursor_bytes(cursor)==before,"Rejected wait mutated cursor");
 };
 reject_frame(std::nullopt);
 auto bad=sample;bad.models_single_random_update=false;reject_frame(bad);
 bad=sample;bad.incoming_carry.reset();reject_frame(bad);
 bad=sample;--bad.observation;reject_frame(bad);
 bad=sample;++bad.observation;reject_frame(bad);
 bad=sample;bad.provenance.index.reset();reject_frame(bad);
 bad=sample;bad.provenance.values_known=false;reject_frame(bad);
 bad=sample;bad.provenance.index=std::uint8_t{254};reject_frame(bad);
 bad=sample;++bad.field->random_first;reject_frame(bad);
 bad=sample;++bad.field->random_second;reject_frame(bad);
 for(auto address:{0xe1u,0xe2u,0xe3u,0x7ffu,0x7fu}){
  bad=sample;bad.memory.known[address]=false;reject_frame(bad);
  if(address<=0xe3 && address>=0xe1){bad=sample;++bad.memory.bytes[address];reject_frame(bad);}
 }
 const auto unrepresented=begin_observed_announcement_wait(field,{std::uint8_t{4},true},1,0);
 auto missing_player=observed_frame(unrepresented);missing_player.memory.known[0x304]=false;
 rejects([&]{advance_observed_announcement_wait_frame(unrepresented,missing_player);},"Missing unrepresented player RAM accepted");
 bad=sample;++bad.memory.bytes[0x300];reject_frame(bad); // A contradictory captured field is stale.
 const auto expected=advance_tracked_runtime_random({255,42,91},sample.memory,sample.provenance,true);
 const auto next=advance_observed_announcement_wait_frame(cursor,sample);
 require(next.remaining_frames==1 && next.next_observation==8 && next.provenance.index==0 && next.provenance.values_known && expected && next.field.random_first==expected->state.first && next.field.random_second==expected->state.second,"Observed wait countdown or RNG differs");
 require(cursor_bytes(cursor)==before && sample.memory.bytes==sample_memory.bytes && sample.memory.known==sample_memory.known,"Successful wait mutated inputs");
 rejects([&]{advance_observed_announcement_wait_frame(next,sample);},"Replayed observation accepted");
 auto second=observed_frame(next);second.field->roster[1].stamina=123;project_field_random_memory(*second.field,second.memory);
 const auto completed=advance_observed_announcement_wait_frame(next,second);
 require(completed.remaining_frames==0 && completed.field.roster[1].stamina==123,"Fresh per-frame field or completion lost");
 const auto bridge=bridge_wait_random(completed,synthetic_shot_content());
 require(bridge.defender.energy.stamina==91 && bridge.comparison.incoming_power==8,"Wait bridge changed shared defender preparation");
 rejects([&]{advance_observed_announcement_wait_frame(completed,observed_frame(completed));},"Completed wait advanced");
 auto unknown=cursor;unknown.provenance.values_known=false;
 rejects([&]{advance_observed_announcement_wait_frame(unknown,sample);},"Cursor lost value provenance but advanced");
 const auto overflow=begin_observed_announcement_wait(field,{std::uint8_t{255},true},1,std::numeric_limits<std::uint64_t>::max());
 rejects([&]{advance_observed_announcement_wait_frame(overflow,observed_frame(overflow));},"Observation sequence overflow accepted");
 // Project fresh field-owned samples, but never carry external RAM between frames.
 auto projected=observed_frame(next);projected.memory.known[0x300]=false;
 require(advance_observed_announcement_wait_frame(next,projected).remaining_frames==0,"Fresh field projection was not used");
 auto carry_clear=observed_frame(next);carry_clear.incoming_carry=false;
 const auto carry_clear_expected=advance_tracked_runtime_random({0,next.field.random_first,next.field.random_second},carry_clear.memory,carry_clear.provenance,false);
 const auto carry_clear_result=advance_observed_announcement_wait_frame(next,carry_clear);
 require(carry_clear_expected && carry_clear_result.field.random_first==carry_clear_expected->state.first && carry_clear_result.field.random_second==carry_clear_expected->state.second,"Explicit carry zero was rejected or replaced");
}
static FieldPhaseState captured_field(const std::array<std::uint8_t,2048>& ram){
 FieldPhaseState field{};field.random_first=ram[0xe2];field.random_second=ram[0xe3];
 const auto word=[&](unsigned address){return static_cast<std::uint16_t>(unsigned(ram[address])|(unsigned(ram[address+1])<<8));};
 for(unsigned id=0;id<22;++id){
  const auto base=0x300u+id*12;field.roster[id]={ram[base],ram[base+3],word(base+1)};
  if(id==0 || id==11)field.keepers[id==0?0:1]={ram[base+5],ram[base+6],ram[base+7],ram[base+10]};
  else field.motion[field_motion_index(static_cast<std::uint8_t>(id))]={word(base+5),word(base+7),ram[base+9],ram[base+10]};
 }
 return field;
}
static void replay_observed_wait(const char* directory,const char* shot_pack){
 namespace fs=std::filesystem;fs::path base(directory);
 if(!fs::is_regular_file(base/"frames.csv"))base/="follow";
 std::ifstream frames(base/"frames.csv");require(bool(frames),"Missing original wait frames.csv");
 std::vector<std::uint64_t> numbers;std::string line;
 while(std::getline(frames,line)){
  const auto comma=line.find(',');require(comma!=std::string::npos,"Invalid original wait frame row");
  const auto number=std::stoull(line.substr(0,comma));
  require(numbers.empty() || number==numbers.back()+1,"Nonsequential original wait frame rows");numbers.push_back(number);
 }
 const auto read=[&](std::uint64_t frame){return read_ram((base/("frame-"+std::to_string(frame)+".ram")).string().c_str());};
 constexpr unsigned count=20;std::optional<std::uint64_t> first;
 for(std::size_t i=0;i+count<numbers.size();++i)if(read(numbers[i])[5]==count){first=numbers[i];break;}
 require(bool(first),"Missing captured 20-frame original wait");const auto start=read(*first);
 auto cursor=begin_observed_announcement_wait(captured_field(start),{start[0xe1],true},count,*first);
 for(unsigned step=0;step<count;++step){
  const auto before=read(*first+step),after=read(*first+step+1);
  require(before[5]==count-step && after[5]==count-step-1,"Original announcement countdown differs");
  ObservedAnnouncementWaitFrame sample{};sample.observation=*first+step;sample.field=captured_field(before);
  sample.memory.bytes=before;sample.memory.known.fill(true);sample.provenance={before[0xe1],true};
  sample.incoming_carry=true;sample.models_single_random_update=true;
  cursor=advance_observed_announcement_wait_frame(cursor,sample);
  require(cursor.provenance.index==after[0xe1] && cursor.field.random_first==after[0xe2] && cursor.field.random_second==after[0xe3],"Original observed wait RNG mismatch");
 }
 require(cursor.remaining_frames==0,"Original wait did not finish");
 // Numeric plumbing uses synthetic defender/content by default. Even with a
 // private pack this is a diagnostic call, not an observed shot continuation:
 // the genuine trace has more scheduling after this announcement wait.
 auto content=synthetic_shot_content();
 if(shot_pack){std::ifstream pack(shot_pack,std::ios::binary);content=load_shot_content(pack);}
 const auto result=bridge_wait_random(cursor,content);
 std::cout<<"20/20 observed announcement-wait countdown/RNG transitions matched (frames "<<*first<<".."<<(*first+count)
          <<", assumed incoming carry 1); final index="<<unsigned(*cursor.provenance.index)<<" E2="<<unsigned(cursor.field.random_first)<<" E3="<<unsigned(cursor.field.random_second)
          <<"; numeric defender bridge strength="<<unsigned(result.comparison.strength)<<" ("<<(shot_pack?"private pack":"synthetic content")
          <<", synthetic defender; not an observed shot outcome or live scheduler)\n";
}
int main(int argc,char** argv){try{
 if((argc==3 || argc==4) && std::string(argv[1])=="--observed-wait"){
  replay_observed_wait(argv[2],argc==4?argv[3]:nullptr);return 0;
 }
 if(argc==4 && std::string(argv[1])=="--projection"){
  std::ifstream snapshot(argv[2],std::ios::binary);const auto state=load_phase_session(snapshot);const auto original=read_ram(argv[3]);
  RuntimeRandomMemory projected{};project_field_random_memory(state.current.field,projected);
  unsigned count=0;for(unsigned address=0x300;address<0x400;++address)if(projected.known[address]){++count;if(projected.bytes[address]!=original[address])throw std::runtime_error("Projected original byte mismatch at "+std::to_string(address));}
  require(count>150,"Too few represented bytes");return 0;
 }
 if(argc==5 && std::string(argv[1])=="--original"){
  const auto before=read_ram(argv[2]),after=read_ram(argv[3]);
  RuntimeRandomMemory memory{};memory.bytes=before;memory.known.fill(true);
  const auto result=advance_runtime_random({before[0xe1],before[0xe2],before[0xe3]},memory,std::string(argv[4])=="1");
  require(bool(result),"Original random sample unexpectedly unavailable");
  require(result->state.index==after[0xe1] && result->state.first==after[0xe2] && result->state.second==after[0xe3],"Original random state mismatch");return 0;
 }
 if(argc!=1)throw std::invalid_argument("Usage: runtime-random-tests [--observed-wait capture-dir [shot-pack] | --projection session ram | --original before after carry]");
 tracked_random_tests();observed_wait_tests();
 RuntimeRandomMemory projection{};projection.known.fill(true);projection.bytes.fill(42);
 FieldPhaseState field{};field.roster[1]={7,8,0x1234};field.motion[0]={0x5678,0x9abc,10,11};
 project_field_random_memory(field,projection);
 require(projection.known[0x30c] && projection.bytes[0x30c]==7 && projection.bytes[0x30d]==0x34 && projection.bytes[0x30e]==0x12 && projection.bytes[0x30f]==8,"Roster projection differs");
 require(projection.bytes[0x311]==0x78 && projection.bytes[0x312]==0x56 && projection.bytes[0x313]==0xbc && projection.bytes[0x314]==0x9a && projection.bytes[0x315]==10 && projection.bytes[0x316]==11,"Motion projection differs");
 require(!projection.known[0x310] && !projection.known[0x317] && projection.known[0x700] && projection.bytes[0x700]==42,"Unknown or external bytes were mishandled");
 // An unmodeled frame invalidates random-source RAM that the native field does not own.
 RuntimeRandomMemory stale{};stale.known.fill(true);stale.bytes.fill(42);
 std::optional<std::uint8_t> stale_index=std::uint8_t{65};
 invalidate_unmodeled_random_frame_inputs(stale,stale_index);
 require(!stale_index,"Unmodeled frame retained stale random index");
 for(unsigned i=0;i<2048;++i) {
  const bool unsafe=i<0x80 || (i>=0x300 && i<0x400) || i>=0x700;
  require(stale.known[i]!=unsafe,"Frame invalidation cleared the wrong address or retained a stale sample");
  require(stale.bytes[i]==42,"Frame invalidation changed stored values");
 }
 for(unsigned i=0;i<256;++i)
  require(!advance_runtime_random({static_cast<std::uint8_t>(i),7,8},stale,true),"Stale external random input was accepted");
 stale.known[0x700]=true;stale.known[0x780]=true;
 require(!advance_runtime_random({0,7,8},stale,true),"Unrefreshed player sample was accepted");
 project_field_random_memory(field,stale);
 require(bool(advance_runtime_random({0,7,8},stale,true)),"Fresh projected and external samples were rejected");
 RuntimeRandomMemory memory{}; ReferenceRandomState state{255,42,91};
 require(!advance_runtime_random(state,memory,false),"Unknown memory must reject");
 for(auto address:{0x3ffu,0x7ffu,0x7fu}){memory.bytes[address]=static_cast<std::uint8_t>(address);memory.known[address]=true;}
 const auto expected=advance_reference_random(state,{255,255,127,false});
 const auto actual=advance_runtime_random(state,memory,false);
 require(bool(actual),"Known memory rejected");
 require(actual->state.index==0 && actual->state.first==expected.state.first && actual->state.second==expected.state.second && actual->carry==expected.carry,"Random arithmetic or index wrap differs");
 for(auto address:{0x3ffu,0x7ffu,0x7fu}) {
  memory.known[address]=false;
  require(!advance_runtime_random(state,memory,false),"Unknown input accepted");
  memory.known[address]=true;
 }
 const auto carry_expected=advance_reference_random(state,{255,255,127,true});
 const auto carry_actual=advance_runtime_random(state,memory,true);
 require(carry_actual && carry_actual->state.first==carry_expected.state.first && carry_actual->state.second==carry_expected.state.second && carry_actual->carry==carry_expected.carry,"Incoming carry lost");
 require(state.index==255 && state.first==42 && state.second==91,"Input state mutated");
 return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
