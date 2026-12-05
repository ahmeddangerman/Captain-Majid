#include "captain/classic_original_penalty_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using namespace captain;
using Ram=std::array<std::uint8_t,2048>;
void require(bool condition,const char* message) {if(!condition)throw std::invalid_argument(message);}
unsigned word(const Ram& r,unsigned at) {return unsigned(r[at])|(unsigned(r[at+1])<<8);}
unsigned number(std::istream& in,unsigned maximum=255) {
    unsigned value=0;require(bool(in>>value) && value<=maximum,"Expected bounded unsigned PK input");return value;
}
std::uint8_t byte(std::istream& in) {return static_cast<std::uint8_t>(number(in));}
void end(std::istream& in) {std::string extra;require(!(in>>extra),"Trailing PK command data");}
Ram decode(const std::string& hex) {
    require(hex.size()==4096,"Expected a private2048-byte owning-entry RAM capture");
    const auto nibble=[](char c)->unsigned {
        if(c>='0' && c<='9')return unsigned(c-'0');
        if(c>='a' && c<='f')return unsigned(c-'a'+10);
        throw std::invalid_argument("Malformed private PK RAM hex");
    };
    Ram r{};for(unsigned i=0;i<r.size();++i)r[i]=static_cast<std::uint8_t>(16*nibble(hex[2*i])+nibble(hex[2*i+1]));
    return r;
}
PhaseSessionState capture(const Ram& r) {
    PhaseSessionState s{};s.phase=FieldSessionPhase::penalty_shootout_pending;auto& f=s.current.field;
    f.side=r[0x5fb];f.ball_owner=r[0x441];f.ball_x=r[0x635];f.ball_y=r[0x637];f.ball_cell=r[0x5fe];
    f.elapsed=r[0x5ff];f.random_first=r[0xe2];f.random_second=r[0xe3];
    f.selected_defenders=r[0x600];f.movement_region=r[0x62a];f.teams={{{r[0x2c],r[0x2d]},{r[0x2e],r[0x2f]}}};
    require(f.selected_defenders<=5,"Captured PK prefix exceeds its represented capacity");
    for(unsigned id=0;id<22;++id) {
        const auto at=0x300u+12u*id;
        f.roster[id]={r[at],r[at+3],static_cast<std::uint16_t>(word(r,at+1))};
        if(id==0 || id==11)f.keepers[id?1:0]={r[at+5],r[at+6],r[at+7],r[at+10]};
        else f.motion[field_motion_index(static_cast<std::uint8_t>(id))]={
            static_cast<std::uint16_t>(word(r,at+5)),static_cast<std::uint16_t>(word(r,at+7)),r[at+9],r[at+10]};
    }
    s.current.clock={static_cast<std::uint16_t>(word(r,0x5f7)),r[0x5f9],r[0x63e],r[0x615],r[0x62d]};
    s.current.shared_recovery_flags=r[0x449];s.current.shared_recovery_timer=r[0x44a];
    s.experience=ExperienceState{};s.experience->campaign=r[0x2a];s.experience->opponent_stage=r[0x26];
    for(unsigned i=0;i<11;++i)s.experience->totals[i]=static_cast<std::uint16_t>(word(r,0x454+2*i));
    s.recovery=RecoveryContext{r[0x442],r[0x43c],r[0x44c],r[0x44e],r[0x446],r[0x62c]};
    s.control=ControlContext{r[0x614],r[0x517],r[0x5fd],r[0x617],
        static_cast<std::uint16_t>(word(r,0x642)),r[0x8e],r[0x532]};
    s.action=ActionContext{r[0x43b],r[0x621],r[0x61e],r[0x61f],r[0x628],r[0x444],r[0x443],
        static_cast<std::uint16_t>(word(r,0x61c))};
    s.scheduling=SchedulingContext{r[0x613],r[0x618],r[0x44b],{}};
    // Unused601..605 tail bytes are unrepresented, not declared RAM zeroes.
    for(unsigned i=0;i<f.selected_defenders;++i)s.scheduling->selected_ids[i]=r[0x601+i];
    s.human_defense_choices=HumanDefenseChoices{};
    for(unsigned i=0;i<5;++i) {
        s.human_defense_choices->actions[i]=r[0x60b+i];s.human_defense_choices->subtypes[i]=r[0x606+i];
    }
    s.area_defender_cursor=r[0x616];s.area_sequence_result=r[0x612];s.saved_ball_flight_flag=r[0x61b];
    s.keeper_menu_action=r[0x43d];s.score=MatchScoreContext{r[0x28],r[0x29],r[0x629]};
    s.special_move_context=SpecialMoveSessionContext{};auto& x=*s.special_move_context;
    x.story_stage2b=r[0x2b];x.flags448=r[0x448];x.cursor622=r[0x622];x.defense_effect445=r[0x445];
    x.defense_subtype43e=r[0x43e];x.move_cost43f=static_cast<std::uint16_t>(word(r,0x43f));
    x.prepared_strength32=static_cast<std::uint16_t>(word(r,0x32));
    ClassicOriginalPenaltyEntry e{};e.actual_goals610=std::array<std::uint8_t,2>{r[0x610],r[0x611]};
    e.count430=r[0x430];e.cursor624=r[0x624];e.first_side619=r[0x619];e.retained_distance62b=r[0x62b];
    e.order_known_mask=1023;for(unsigned i=0;i<10;++i)e.order431[i]=r[0x431+i];
    return begin_classic_original_penalty_session(s,e);
}
std::string phase_bytes(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
void roundtrip(MatchRuntimeState& runtime,const MatchContentIdentity& identity,bool pure_projection) {
    const auto before=phase_bytes(runtime.session);std::istringstream in(before,std::ios::binary);
    runtime.session=load_phase_session(in);
    require(phase_bytes(runtime.session)==before,"PK standalone phase bytes changed on reload");
    if(pure_projection)runtime.retained_defense_action=runtime.session.keeper_menu_action;
    else require(runtime.retained_defense_action==runtime.session.keeper_menu_action,
        "PK runtime lost its actual outer043D projection");
    std::ostringstream match(std::ios::binary);write_match_save(match,runtime,identity);
    std::istringstream saved(match.str(),std::ios::binary);const auto restored=load_match_save(saved,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
    require(match.str()==again.str() && phase_bytes(restored.session)==before,
        "PK match or inner phase bytes changed on reload");runtime=restored;
}
template<class T> void array_json(const T& values) {
    bool first=true;std::cout<<'[';for(const auto value:values){if(!first)std::cout<<',';first=false;std::cout<<+value;}std::cout<<']';
}
void project(const MatchRuntimeState& runtime,const BallTrajectoryContext& external,
    std::uint8_t external_phase27,const std::vector<ControlPresentationRequest>& requests) {
    const auto& s=runtime.session;const auto& f=s.current.field;const auto& p=*s.original_penalty;
    const auto& r=*s.recovery;const auto& c=*s.control;const auto& a=*s.action;const auto& x=*s.special_move_context;
    require(s.experience && s.scheduling && s.human_defense_choices && s.score && runtime.ball_fraction &&
        runtime.retained_defense_action && p.count430 && p.cursor624 && p.first_side619 &&
        x.story_stage2b && x.defense_subtype43e && x.defense_effect445 && x.cursor622 && x.move_cost43f,
        "PK projection lost observed physical aliases");
    std::vector<unsigned> values;const auto emit=[&](auto v){values.push_back(static_cast<unsigned>(v));};
    for(auto v:{f.side,f.ball_owner,f.ball_x,f.ball_y,f.ball_cell,f.elapsed,f.random_first,f.random_second,
        f.selected_defenders,f.movement_region})emit(v);
    for(const auto& team:f.teams){emit(team.formation);emit(team.defense_tactic);}
    for(const auto& player:f.roster){emit(player.type);emit(player.level);emit(player.stamina);}
    for(const auto& player:f.motion){emit(player.x);emit(player.y);emit(player.target_cell);emit(player.status);}
    for(const auto& keeper:f.keepers){emit(keeper.timer);emit(keeper.penalty_duration);emit(keeper.penalty);emit(keeper.stun);}
    emit(s.current.clock.remaining);emit(s.current.clock.extra_time);emit(s.current.clock.flags);
    emit(s.current.clock.script_flags);emit(s.current.clock.ball_mode);emit(s.current.shared_recovery_flags);emit(s.current.shared_recovery_timer);
    emit(s.experience->campaign);emit(s.experience->opponent_stage);for(auto total:s.experience->totals)emit(total);
    for(auto v:{r.opposing_player,r.attack_subtype,r.special_owner_flags,r.ball_variant,r.game_mode,r.x_jitter_control,
        c.decision_timer,c.facing,c.controlled_player,c.last_carrier_cell})emit(v);
    emit(c.travel_accumulator);emit(c.display_parameter);emit(c.motion_requested);
    emit(s.scheduling->field_cycle);emit(s.scheduling->energy_cycle);emit(s.scheduling->special_flags);
    for(auto id:s.scheduling->selected_ids)emit(id);
    for(auto v:{a.action,a.menu_route,a.cursor,a.flash_counter,a.auxiliary,a.move_effect,a.move_flags})emit(v);
    emit(a.power);emit(s.area_defender_cursor);emit(s.area_sequence_result);emit(s.saved_ball_flight_flag);emit(*runtime.retained_defense_action);
    emit((unsigned(f.ball_x)<<8)|runtime.ball_fraction->x);emit((unsigned(f.ball_y)<<8)|runtime.ball_fraction->y);
    emit(external.vx);emit(external.vy);emit(r.x_jitter_control);emit(s.saved_ball_flight_flag);
    require(values.size()==227,"PK core projection width changed");
    emit(s.experience->opponent_stage);emit(external_phase27);emit(s.experience->campaign);emit(*x.story_stage2b);
    emit(f.teams[0].formation);emit(s.score->left_goals);emit(s.score->right_goals);emit(*p.count430);emit(*p.cursor624);
    emit(p.goals610[0]);emit(p.goals610[1]);emit(*p.first_side619);emit(a.action);emit(*runtime.retained_defense_action);
    emit(r.attack_subtype);emit(*x.defense_subtype43e);emit(a.move_flags);emit(*x.defense_effect445);emit(*x.cursor622);
    for(auto id:p.order431)emit(id);emit(*x.move_cost43f);if(x.prepared_strength32)emit(*x.prepared_strength32);
    require(values.size()==(x.prepared_strength32?258u:257u),"PK full projection width changed");
    std::cout<<"{\"schema\":\""<<(x.prepared_strength32?"penalty-full-v1":"penalty-without-ui-strength-v1")<<"\",\"values\":";
    array_json(values);std::cout<<",\"stage\":"<<unsigned(p.stage)<<",\"phase\":"<<unsigned(s.phase)
        <<",\"external_columns\":[223,224,228],\"codecs\":[\"CMJSESSION\",\"CMJMATCH\"],\"hdc\":{\"actions\":";
    array_json(s.human_defense_choices->actions);std::cout<<",\"subtypes\":";array_json(s.human_defense_choices->subtypes);
    std::cout<<"},\"requests\":[";bool first=true;
    for(const auto request:requests){if(!first)std::cout<<',';first=false;
        std::cout<<"{\"kind\":"<<unsigned(request.kind)<<",\"id\":"<<unsigned(request.id)<<'}';}
    std::cout<<"]}\n";
}
#ifdef _MSC_VER
#define CP_NOINLINE __declspec(noinline)
#else
#define CP_NOINLINE
#endif
CP_NOINLINE void load_shot_into(std::optional<ShotContent>& out,std::istream& in){out=load_shot_content(in);}
CP_NOINLINE void capture_into(PhaseSessionState& out,const Ram& ram){out=capture(ram);}
CP_NOINLINE void step_into(MatchStepResult& out,const MatchRuntimeState& m,const MatchInput& in,const MatchContent& c){out=step_match(m,in,c);}
CP_NOINLINE void pk_step_into(ClassicOriginalPenaltyAdvance& out,const PhaseSessionState& s,const ClassicOriginalPenaltyInput& ev,const ClassicOriginalPenaltyContent& c){
    out=advance_classic_original_penalty_session(s,ev,c);
}
}
int main(int argc,char** argv)try {
    const bool runtime_mode=argc==3 && std::string(argv[1])=="--runtime";
    require(argc==2 || runtime_mode,"Usage: classic-original-penalty-original-driver [--runtime] PACK < private-commands");
    std::ifstream pack(argv[runtime_mode?2:1],std::ios::binary);require(bool(pack),"Cannot open explicit private PK content");
    const std::string raw{std::istreambuf_iterator<char>(pack),std::istreambuf_iterator<char>()};
    std::istringstream input(raw,std::ios::binary);
    auto runtime_content_ptr=std::make_unique<MatchContent>();auto& runtime_content=*runtime_content_ptr;load_shot_into(runtime_content.data,input);
    const auto& data=*runtime_content.data;
    const auto identity=match_content_identity(raw,std::nullopt,std::nullopt);
    ClassicOriginalPenaltyContent content{&data.field_players,&data.goalkeepers,&data.attack.strength_curve,
        data.goal_foul?&*data.goal_foul:nullptr,data.action_menu?&*data.action_menu:nullptr,
        data.goal_foul_menu?&*data.goal_foul_menu:nullptr};
    auto runtime_ptr=std::make_unique<MatchRuntimeState>();auto& runtime=*runtime_ptr;
    auto next_ptr=std::make_unique<MatchStepResult>();auto pk_next_ptr=std::make_unique<ClassicOriginalPenaltyAdvance>();auto ram_ptr=std::make_unique<Ram>();
    BallTrajectoryContext external{};std::uint8_t phase27=0;bool started=false;
    std::string line;
    while(std::getline(std::cin,line)) {
        std::istringstream command(line);std::string operation;if(!(command>>operation))continue;
        std::vector<ControlPresentationRequest> requests;
        if(operation=="start-pk") {
            std::string hex;require(bool(command>>hex),"Missing owning95E1 RAM");end(command);*ram_ptr=decode(hex);const auto& ram=*ram_ptr;
            runtime=MatchRuntimeState{};capture_into(runtime.session,ram);runtime.mode=MatchTimingMode::original_backed;
            runtime.random_values_known=true;runtime.retained_defense_action=ram[0x43d];
            runtime.ball_fraction=MatchBallFraction{ram[0x634],ram[0x636]};
            external.vx=static_cast<std::uint16_t>(word(ram,0x639));external.vy=static_cast<std::uint16_t>(word(ram,0x63b));
            phase27=ram[0x27];started=true;
        } else {
            require(started,"Expected owning PK initializer before operations");ClassicOriginalPenaltyInput event{};
            if(operation=="pk-next") {}
            else if(operation=="pk-buttons" || operation=="pk-confirm") {
                event.event=ClassicOriginalPenaltyEvent::buttons;event.held=byte(command);event.pressed=byte(command);
                if(operation=="pk-confirm")event.observed.selector_random=std::array<std::uint8_t,2>{byte(command),byte(command)};
            } else if(operation=="pk-opening")event.observed.opening_e2=byte(command);
            else if(operation=="pk-numeric") {
                event.observed.attack_random=std::array<std::uint8_t,2>{byte(command),byte(command)};
                event.observed.comparison_random=std::array<std::uint8_t,2>{byte(command),byte(command)};
            } else if(operation=="pk-ack") {
                event.event=ClassicOriginalPenaltyEvent::presentation_complete;
                const auto facing=byte(command),motion=byte(command),display=byte(command);
                event.observed.presentation=FieldEncounterPresentation{facing,motion,display};
            } else throw std::invalid_argument("Unknown original PK driver operation");
            end(command);
            if(runtime_mode) {
                // Observations are content inputs, never MatchInput outcomes.
                // The explicit ACK command declares prepared completion; this
                // does not claim the original presentation engine rendered.
                runtime_content.original_penalty_observation=event.observed;
                const auto intent=client_input(runtime,event.held,event.pressed,
                    event.event==ClassicOriginalPenaltyEvent::presentation_complete);
                std::ostringstream before(std::ios::binary);write_match_save(before,runtime,identity);
                step_into(*next_ptr,runtime,intent,runtime_content);auto& next=*next_ptr;
                if(next.unsupported) {
                    std::ostringstream unchanged(std::ios::binary);write_match_save(unchanged,next.state,identity);
                    require(before.str()==unchanged.str(),"PK runtime rejection changed the serialized state");
                    throw std::invalid_argument(std::string("PK runtime rejected atomically: ")+
                        capability_name(*next.unsupported)+" "+next.diagnostic);
                }
                runtime=std::move(next.state);
                for(const auto& e:next.events)requests.push_back(e.presentation);
            } else {
                pk_step_into(*pk_next_ptr,runtime.session,event,content);
                runtime.session=std::move(pk_next_ptr->state);requests=std::move(pk_next_ptr->presentation);
            }
        }
        roundtrip(runtime,identity,!runtime_mode);project(runtime,external,phase27,requests);
    }
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
