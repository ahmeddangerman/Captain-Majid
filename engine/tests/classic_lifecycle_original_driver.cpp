#include "captain/classic_lifecycle.hpp"
#include "captain/defender_selection.hpp"
#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>

// Private RAM is admitted only by the single start command. Later inputs are
// neutral native events plus an explicit operation-local travel observation.
// No original outcome, post-state, expected route, or ROM table is read here.
namespace {
using namespace captain;
using Ram=std::array<std::uint8_t,2048>;
void require(bool ok,const char* message){if(!ok)throw std::invalid_argument(message);}
unsigned word(const Ram& r,unsigned a){return unsigned(r[a])|(unsigned(r[a+1])<<8u);}
unsigned number(const std::string& token,unsigned maximum){
    require(!token.empty() && token.size()<=10,"Missing or oversized period input number");
    unsigned value=0;
    for(const char c:token){require(c>='0' && c<='9',"Invalid period input number");
        const auto digit=unsigned(c-'0');require(digit<=maximum && value<=(maximum-digit)/10u,"Period input width overflow");value=value*10u+digit;}
    return value;
}
void end(std::istream& in){std::string extra;require(!(in>>extra),"Trailing period command fields");}
Ram decode(const std::string& hex){
    require(hex.size()==4096,"Expected exact private2048-byte entry RAM");
    const auto nibble=[](char c)->unsigned{if(c>='0'&&c<='9')return unsigned(c-'0');if(c>='a'&&c<='f')return unsigned(c-'a'+10);throw std::invalid_argument("Malformed entry RAM hex");};
    Ram r{};for(unsigned i=0;i<r.size();++i)r[i]=static_cast<std::uint8_t>(16*nibble(hex[2*i])+nibble(hex[2*i+1]));return r;
}
PhaseSessionState capture(const Ram& r){
    PhaseSessionState s{};s.phase=FieldSessionPhase::period_end;auto& f=s.current.field;
    f.side=r[0x5fb];f.ball_owner=r[0x441];f.ball_x=r[0x635];f.ball_y=r[0x637];f.ball_cell=r[0x5fe];
    f.elapsed=r[0x5ff];f.random_first=r[0xe2];f.random_second=r[0xe3];f.selected_defenders=r[0x600];f.movement_region=r[0x62a];
    f.teams={{{r[0x2c],r[0x2d]},{r[0x2e],r[0x2f]}}};
    require(f.selected_defenders<=5,"Captured period prefix exceeds represented capacity");
    for(unsigned id=0;id<22;++id){const auto a=0x300u+12u*id;
        f.roster[id]={r[a],r[a+3],static_cast<std::uint16_t>(word(r,a+1))};
        if(id==0 || id==11)f.keepers[id?1:0]={r[a+5],r[a+6],r[a+7],r[a+10]};
        else f.motion[field_motion_index(static_cast<std::uint8_t>(id))]={static_cast<std::uint16_t>(word(r,a+5)),static_cast<std::uint16_t>(word(r,a+7)),r[a+9],r[a+10]};
    }
    s.current.clock={static_cast<std::uint16_t>(word(r,0x5f7)),r[0x5f9],r[0x63e],r[0x615],r[0x62d]};
    s.current.shared_recovery_flags=r[0x449];s.current.shared_recovery_timer=r[0x44a];
    s.experience=ExperienceState{};s.experience->campaign=r[0x2a];s.experience->opponent_stage=r[0x26];
    for(unsigned i=0;i<11;++i)s.experience->totals[i]=static_cast<std::uint16_t>(word(r,0x454+2*i));
    s.recovery=RecoveryContext{r[0x442],r[0x43c],r[0x44c],r[0x44e],r[0x446],r[0x62c]};
    s.control=ControlContext{r[0x614],r[0x517],r[0x5fd],r[0x617],static_cast<std::uint16_t>(word(r,0x642)),r[0x8e],r[0x532]};
    s.action=ActionContext{r[0x43b],r[0x621],r[0x61e],r[0x61f],r[0x628],r[0x444],r[0x443],static_cast<std::uint16_t>(word(r,0x61c))};
    s.scheduling=SchedulingContext{r[0x613],r[0x618],r[0x44b],{}};
    for(unsigned i=0;i<f.selected_defenders;++i)s.scheduling->selected_ids[i]=r[0x601+i];
    s.area_defender_cursor=r[0x616];s.area_sequence_result=r[0x612];s.saved_ball_flight_flag=r[0x61b];
    s.score=MatchScoreContext{r[0x28],r[0x29],r[0x629]};
    s.special_move_context=SpecialMoveSessionContext{};auto& x=*s.special_move_context;
    x.story_stage2b=r[0x2b];x.flags448=r[0x448];x.cursor622=r[0x622];x.defense_effect445=r[0x445];x.defense_subtype43e=r[0x43e];
    x.move_cost43f=static_cast<std::uint16_t>(word(r,0x43f));x.prepared_strength32=static_cast<std::uint16_t>(word(r,0x32));
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=r[0x27];s.lifecycle->opening44f=r[0x44f];s.lifecycle->opponent2b=r[0x2b];
    validate_phase_session(s);return s;
}
std::string bytes(const PhaseSessionState& s){std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();}
void reload(PhaseSessionState& pure,MatchRuntimeState& runtime,const MatchContentIdentity& identity){
    const auto a=bytes(pure);require(bytes(runtime.session)==a,"Pure and real runtime period sessions differ");
    std::istringstream phase(a,std::ios::binary);pure=load_phase_session(phase);require(bytes(pure)==a,"CMJSESSION period reload changed bytes");
    std::ostringstream out(std::ios::binary);write_match_save(out,runtime,identity);const auto encoded=out.str();
    std::istringstream saved(encoded,std::ios::binary);runtime=load_match_save(saved,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,runtime,identity);
    require(again.str()==encoded && bytes(runtime.session)==a,"CMJMATCH period reload changed bytes");
}
template<class T> int encoded(const std::optional<T>& x){return x?static_cast<int>(*x):-1;}
void resolution_json(const std::optional<ClassicPeriodResolution>& r){
    if(!r){std::cout<<"null";return;}
    std::cout<<'['<<unsigned(r->action)<<','<<encoded(r->next_period)<<','<<r->next_clock_remaining<<','<<unsigned(r->next_kickoff_side)<<','
        <<unsigned(r->stamina_recovery_index)<<','<<encoded(r->outcome)<<','<<encoded(r->result_route)<<','<<encoded(r->penalty_first_kicker_side)<<']';
}
void project(const MatchRuntimeState& m,const char* command,const std::optional<ClassicPeriodResolution>& resolution={},
    const std::optional<ClassicPeriodDispatchCommit>& commit={},const std::optional<std::uint8_t>& held1c={}){
    const auto& s=m.session;const auto& f=s.current.field;std::map<unsigned,unsigned> ram;
    const auto put=[&](unsigned a,unsigned value){require(value<=255,"Projection byte overflow");ram[a]=value;};
    const auto put_word=[&](unsigned a,unsigned value){put(a,value&255u);put(a+1,value>>8u);};
    put(0x5fb,f.side);put(0x441,f.ball_owner);put(0x635,f.ball_x);put(0x637,f.ball_y);put(0x5fe,f.ball_cell);put(0x5ff,f.elapsed);
    put(0xe2,f.random_first);put(0xe3,f.random_second);put(0x600,f.selected_defenders);put(0x62a,f.movement_region);
    for(unsigned i=0;i<2;++i){put(0x2c+2*i,f.teams[i].formation);put(0x2d+2*i,f.teams[i].defense_tactic);}
    for(unsigned id=0;id<22;++id){const auto a=0x300u+12u*id;const auto& p=f.roster[id];put(a,p.type);put(a+3,p.level);put_word(a+1,p.stamina);
        if(id==0 || id==11){const auto& k=f.keepers[id?1:0];put(a+5,k.timer);put(a+6,k.penalty_duration);put(a+7,k.penalty);put(a+10,k.stun);}
        else{const auto& motion=f.motion[field_motion_index(static_cast<std::uint8_t>(id))];put_word(a+5,motion.x);put_word(a+7,motion.y);put(a+9,motion.target_cell);put(a+10,motion.status);}}
    put_word(0x5f7,s.current.clock.remaining);put(0x5f9,s.current.clock.extra_time);put(0x63e,s.current.clock.flags);put(0x615,s.current.clock.script_flags);put(0x62d,s.current.clock.ball_mode);
    put(0x449,s.current.shared_recovery_flags);put(0x44a,s.current.shared_recovery_timer);
    require(s.experience && s.recovery && s.control && s.scheduling && s.action && s.score && s.lifecycle,"Period projection lost required owners");
    put(0x26,s.experience->opponent_stage);put(0x2a,s.experience->campaign);for(unsigned i=0;i<11;++i)put_word(0x454+2*i,s.experience->totals[i]);
    const auto& r=*s.recovery;put(0x442,r.opposing_player);put(0x43c,r.attack_subtype);put(0x44c,r.special_owner_flags);put(0x44e,r.ball_variant);put(0x446,r.game_mode);put(0x62c,r.x_jitter_control);
    const auto& c=*s.control;put(0x614,c.decision_timer);put(0x517,c.facing);put(0x5fd,c.controlled_player);put(0x617,c.last_carrier_cell);put_word(0x642,c.travel_accumulator);put(0x8e,c.display_parameter);put(0x532,c.motion_requested);
    put(0x613,s.scheduling->field_cycle);put(0x618,s.scheduling->energy_cycle);put(0x44b,s.scheduling->special_flags);
    // Inactive601..605 tails and HDC are not manufactured as observed zero.
    for(unsigned i=0;i<f.selected_defenders;++i)put(0x601+i,s.scheduling->selected_ids[i]);
    const auto& a=*s.action;put(0x43b,a.action);put(0x621,a.menu_route);put(0x61e,a.cursor);put(0x61f,a.flash_counter);put(0x628,a.auxiliary);put(0x444,a.move_effect);put(0x443,a.move_flags);put_word(0x61c,a.power);
    put(0x616,s.area_defender_cursor);put(0x612,s.area_sequence_result);put(0x61b,s.saved_ball_flight_flag);
    put(0x28,s.score->left_goals);put(0x29,s.score->right_goals);put(0x629,s.score->kickoff);
    if(s.lifecycle->period27)put(0x27,*s.lifecycle->period27);if(s.lifecycle->opening44f)put(0x44f,*s.lifecycle->opening44f);if(s.lifecycle->opponent2b)put(0x2b,*s.lifecycle->opponent2b);
    bool strength=false;
    if(s.special_move_context){const auto& x=*s.special_move_context;
        if(x.flags448)put(0x448,*x.flags448);if(x.cursor622)put(0x622,*x.cursor622);if(x.defense_effect445)put(0x445,*x.defense_effect445);
        if(x.defense_subtype43e)put(0x43e,*x.defense_subtype43e);if(x.move_cost43f)put_word(0x43f,*x.move_cost43f);
        if(x.prepared_strength32){strength=true;put_word(0x32,*x.prepared_strength32);}}
    if(m.random_memory.known[0xe4])put(0xe4,m.random_memory.bytes[0xe4]);
    std::cout<<"{\"command\":\""<<command<<"\",\"phase\":"<<unsigned(s.phase)<<",\"sequence\":"<<m.last_sequence<<",\"prepared32_known\":"<<(strength?"true":"false")<<",\"e4_known\":"<<(m.random_memory.known[0xe4]?"true":"false")<<",\"ram\":{";
    bool first=true;for(const auto& item:ram){if(!first)std::cout<<',';first=false;std::cout<<'"'<<item.first<<"\":"<<item.second;}std::cout<<"},\"resolution\":";resolution_json(resolution);
    std::cout<<",\"commit_period\":"<<(commit?encoded(commit->lifecycle.period27):-1)<<",\"stage26_write\":"<<(commit?encoded(commit->stage26_written):-1)<<",\"held1c_observation\":"<<encoded(held1c)<<"}\n";
}
#ifdef _MSC_VER
#define CL_NOINLINE __declspec(noinline)
#else
#define CL_NOINLINE
#endif
CL_NOINLINE void load_shot_into(std::optional<ShotContent>& out,std::istream& in){out=load_shot_content(in);}
CL_NOINLINE void capture_into(PhaseSessionState& out,const Ram& ram){out=capture(ram);}
CL_NOINLINE void transition_into(PeriodSessionResult& out,const PhaseSessionState& s,ClassicPeriodEvent ev,
    const ClassicPeriodSessionInput& eff,const FieldPlayerProfiles& fp,const GoalkeeperProfiles& gk,const WorldStepContent* ws){
    out=transition_classic_period_session(s,ev,eff,fp,gk,ws);
}
CL_NOINLINE void step_into(MatchStepResult& out,const MatchRuntimeState& m,const MatchInput& in,const MatchContent& c){out=step_match(m,in,c);}
}
int main(int argc,char** argv){
    try{
        require(argc==2,"Usage: classic-lifecycle-original-driver PACK < COMMANDS");
        std::ifstream file(argv[1],std::ios::binary);require(bool(file),"Unable to open explicit period pack");
        const std::string raw((std::istreambuf_iterator<char>(file)),{});std::istringstream pack(raw,std::ios::binary);
        auto content_ptr=std::make_unique<MatchContent>();auto& content=*content_ptr;load_shot_into(content.data,pack);require(content.data->world_step.has_value(),"Period driver requires world-step content");
        const auto identity=match_content_identity(raw,{},{});auto runtime_ptr=std::make_unique<MatchRuntimeState>();auto& runtime=*runtime_ptr;auto pure_ptr=std::make_unique<PhaseSessionState>();auto& pure=*pure_ptr;
        auto next_pure_ptr=std::make_unique<PeriodSessionResult>();auto next_ptr=std::make_unique<MatchStepResult>();auto ram_ptr=std::make_unique<Ram>();bool started=false;unsigned rows=0;
        std::cout<<"{\"contract\":\"saved-period-dual-v2\",\"continued_codecs\":[\"CMJSESSION\",\"CMJMATCH\"],\"original_cpu_executions\":0,\"single_initializer\":true,\"outer_owner\":\"real-runtime\"}\n";
        std::string line;while(std::getline(std::cin,line)){
            std::istringstream in(line);std::string command;require(bool(in>>command),"Empty period command");
            if(command=="start"){
                require(!started,"Repeated period initializer");std::string hex;require(bool(in>>hex),"Missing period entry RAM");end(in);*ram_ptr=decode(hex);const auto& ram=*ram_ptr;
                capture_into(pure,ram);runtime.session=pure;runtime.random_memory.bytes[0xe4]=ram[0xe4];runtime.random_memory.known[0xe4]=true;
                reload(pure,runtime,identity);started=true;project(runtime,"start");++rows;continue;
            }
            require(started,"Period operation before initializer");
            if(command=="query"){
                end(in);require(pure.phase==FieldSessionPhase::observed_period_dispatch,"Decision query outside dispatcher");
                const auto source=make_saved_classic_period_input(pure);const auto resolved=resolve_original_classic_period_end(source.finished_period,*source.captured_score,source.original);
                const auto committed=commit_classic_period_dispatch(pure,source,resolved);reload(pure,runtime,identity);project(runtime,"query",resolved,committed);++rows;continue;
            }
            require(command=="tick" || command=="ack","Unknown saved period operation");
            ClassicLifecyclePeriodObservation observed{};
            if(command=="ack"){std::string value;require(bool(in>>value),"ACK needs -1 or explicit travel");if(value!="-1")observed.kickoff_display_travel=static_cast<std::uint16_t>(number(value,65535));
                std::string held;if(in>>held)observed.kickoff_field_task_held1c=static_cast<std::uint8_t>(number(held,255));}
            end(in);content.period_observation=observed;
            const bool needs=pure.phase!=FieldSessionPhase::period_end && pure.phase!=FieldSessionPhase::observed_period_display;
            const auto effective=needs?make_saved_classic_period_input(pure,observed):ClassicPeriodSessionInput{};
            transition_into(*next_pure_ptr,pure,command=="tick"?ClassicPeriodEvent::tick:ClassicPeriodEvent::presentation_complete,effective,content.data->field_players,content.data->goalkeepers,&*content.data->world_step);
            const auto& next_pure=*next_pure_ptr;
            const auto event=client_input(runtime,0,0,command=="ack");
            require(event.kind==(command=="tick"?MatchInputKind::tick:MatchInputKind::presentation_complete),"Client period event admission differs from requested callback");
            step_into(*next_ptr,runtime,event,content);auto& next=*next_ptr;require(!next.unsupported,next.diagnostic.empty()?"Native period step unsupported":next.diagnostic.c_str());
            require(next.events.size()==next_pure.presentation.size(),"Pure/runtime presentation counts differ");
            for(std::size_t i=0;i<next.events.size();++i)require(next.events[i].presentation.kind==next_pure.presentation[i].kind && next.events[i].presentation.id==next_pure.presentation[i].id,"Pure/runtime presentation request differs");
            pure=next_pure.state;runtime=std::move(next.state);reload(pure,runtime,identity);project(runtime,command.c_str(),next.period_resolution,{},observed.kickoff_field_task_held1c);++rows;
        }
        require(std::cin.eof() && started && rows,"Unreadable or empty period command stream");return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
