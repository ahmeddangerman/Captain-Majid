#include "captain/runtime_random.hpp"
#include <limits>
#include <stdexcept>
namespace captain {
void invalidate_unmodeled_random_frame_inputs(RuntimeRandomMemory& memory,std::optional<std::uint8_t>& random_index) {
 random_index.reset();
 for(unsigned address=0;address<0x80;++address)memory.known[address]=false;
 for(unsigned address=0x300;address<0x400;++address)memory.known[address]=false;
 for(unsigned address=0x700;address<0x800;++address)memory.known[address]=false;
}
void invalidate_unmodeled_random_frame_inputs(RuntimeRandomMemory& memory,std::optional<std::uint8_t>& random_index,bool& random_values_known) {
 invalidate_unmodeled_random_frame_inputs(memory,random_index);random_values_known=false;
}
void project_field_random_memory(const FieldPhaseState& field,RuntimeRandomMemory& memory) {
 for(unsigned address=0x300;address<0x400;++address)memory.known[address]=false;
 const auto set=[&](unsigned address,std::uint8_t value){if(address<0x400){memory.bytes[address]=value;memory.known[address]=true;}};
 for(unsigned id=0;id<22;++id){
  const auto base=0x300u+id*12;const auto& player=field.roster[id];
  set(base,player.type);set(base+1,static_cast<std::uint8_t>(player.stamina));set(base+2,static_cast<std::uint8_t>(player.stamina>>8));set(base+3,player.level);
  if(id==0 || id==11){const auto& keeper=field.keepers[id==0?0:1];set(base+5,keeper.timer);set(base+6,keeper.penalty_duration);set(base+7,keeper.penalty);set(base+10,keeper.stun);}
  else {const auto& motion=field.motion[field_motion_index(static_cast<std::uint8_t>(id))];set(base+5,static_cast<std::uint8_t>(motion.x));set(base+6,static_cast<std::uint8_t>(motion.x>>8));set(base+7,static_cast<std::uint8_t>(motion.y));set(base+8,static_cast<std::uint8_t>(motion.y>>8));set(base+9,motion.target_cell);set(base+10,motion.status);}
 }
}
std::optional<ReferenceRandomResult> advance_runtime_random(
 ReferenceRandomState state,const RuntimeRandomMemory& memory,bool incoming_carry) {
 const auto player=0x300u+state.index, sound=0x700u+state.index, tail=(0x780u+state.index)&0x7ffu;
 if(!memory.known[player] || !memory.known[sound] || !memory.known[tail])return std::nullopt;
 return advance_reference_random(state,sample_reference_random(memory.bytes,state.index,incoming_carry));
}
std::optional<ReferenceRandomResult> advance_tracked_runtime_random(
 ReferenceRandomState state,const RuntimeRandomMemory& memory,const RuntimeRandomProvenance& provenance,bool incoming_carry) {
 if(!provenance.index || !provenance.values_known || *provenance.index!=state.index)return std::nullopt;
 return advance_runtime_random(state,memory,incoming_carry);
}
ObservedAnnouncementWaitCursor begin_observed_announcement_wait(
 const FieldPhaseState& field,const RuntimeRandomProvenance& provenance,std::uint32_t remaining_frames,std::uint64_t first_observation) {
 if(!provenance.index || !provenance.values_known)
  throw std::invalid_argument("Observed wait requires known random index and values");
 return {field,provenance,remaining_frames,first_observation};
}
ObservedAnnouncementWaitCursor advance_observed_announcement_wait_frame(
 const ObservedAnnouncementWaitCursor& input,const std::optional<ObservedAnnouncementWaitFrame>& observation) {
 if(!input.remaining_frames || !input.provenance.index || !input.provenance.values_known ||
    input.next_observation==std::numeric_limits<std::uint64_t>::max() || !observation ||
    !observation->models_single_random_update || !observation->incoming_carry || !observation->field)
  throw std::invalid_argument("Observed wait requires a modeled frame and explicit carry");
 const auto& sample=*observation;
 const auto& field=*sample.field;
 if(sample.observation!=input.next_observation || sample.provenance.index!=input.provenance.index ||
    !sample.provenance.values_known || field.random_first!=input.field.random_first ||
    field.random_second!=input.field.random_second || !sample.memory.known[0xe1] ||
    !sample.memory.known[0xe2] || !sample.memory.known[0xe3] ||
    sample.memory.bytes[0xe1]!=*input.provenance.index || sample.memory.bytes[0xe2]!=input.field.random_first ||
    sample.memory.bytes[0xe3]!=input.field.random_second)
  throw std::invalid_argument("Missing or stale observed wait provenance");
 // Never reuse a prior frame's RAM. Keep fresh explicit captures of bytes the
 // native field does not represent, and reject conflicting represented bytes.
 RuntimeRandomMemory projected{};project_field_random_memory(field,projected);
 auto memory=sample.memory;
 for(unsigned address=0x300;address<0x400;++address)if(projected.known[address]) {
  if(memory.known[address] && memory.bytes[address]!=projected.bytes[address])
   throw std::invalid_argument("Observed wait field and RAM disagree");
  memory.bytes[address]=projected.bytes[address];memory.known[address]=true;
 }
 const auto result=advance_tracked_runtime_random(
  {*input.provenance.index,input.field.random_first,input.field.random_second},memory,sample.provenance,*sample.incoming_carry);
 if(!result)throw std::invalid_argument("Observed wait random input is unavailable");
 auto next=input;next.field=field;next.field.random_first=result->state.first;next.field.random_second=result->state.second;
 next.provenance={result->state.index,true};--next.remaining_frames;++next.next_observation;
 return next;
}
}
