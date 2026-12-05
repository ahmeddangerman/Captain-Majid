#include "captain/classic_fixture_content.hpp"
#include "captain/classic_roster_setup.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>

// Lower helper queries only. The protocol has no expected outputs, ROM
// pointers, outcome RAM, mutable Session, presentation ACK or gameplay state.
namespace {
using namespace captain;
void require(bool ok,const char* message){if(!ok)throw std::invalid_argument(message);}
unsigned number(std::istream& in,unsigned maximum=255){
    std::string token;require(bool(in>>token) && !token.empty() && token.size()<=10,"Missing or oversized fixture query number");
    unsigned value=0;for(const char c:token){require(c>='0' && c<='9',"Malformed fixture query number");
        const auto digit=unsigned(c-'0');require(digit<=maximum && value<=(maximum-digit)/10u,"Fixture query number exceeds width");value=10u*value+digit;}return value;
}
void end(std::istream& in){std::string extra;require(!(in>>extra),"Trailing fixture query fields");}
void text(std::ostream& out,const std::string& value){out<<'"';for(const char c:value){if(c=='"'||c=='\\')out<<'\\';require(static_cast<unsigned char>(c)>=32,"Control byte in diagnostic");out<<c;}out<<'"';}
template<class Range>void array(std::ostream& out,const Range& values){out<<'[';bool first=true;for(const auto value:values){if(!first)out<<',';first=false;out<<+value;}out<<']';}
std::string signature(const ShotContent& data){
    std::ostringstream out;array(out,data.field_players.team_types);array(out,data.goalkeepers.team_types);
    array(out,data.field_players.generic_slot_offsets);array(out,data.goalkeepers.generic_slot_offsets);
    out<<int(data.selected_classic_stage?*data.selected_classic_stage:255);
    if(data.ai_keeper_choice)out<<unsigned(data.ai_keeper_choice->team_id);
    if(data.boundary_restart){const auto& r=*data.boundary_restart;out<<unsigned(r.corner_team_flags)<<','<<unsigned(r.corner_action_row)<<','<<unsigned(r.corner_recipient_row);array(out,r.corner_action_choices);}
    if(data.ai_field_choice){for(const auto& row:data.ai_field_choice->rows)array(out,row);array(out,data.ai_field_choice->profile_rows);}
    if(data.ai_area_choice)for(const auto& row:data.ai_area_choice->recipient_rows)array(out,row);
    return out.str();
}
struct QueryPlayer {std::uint8_t id,type,low,high,level;};
QueryPlayer player(std::istream& in){return {static_cast<std::uint8_t>(number(in,21)),static_cast<std::uint8_t>(number(in)),static_cast<std::uint8_t>(number(in)),static_cast<std::uint8_t>(number(in)),static_cast<std::uint8_t>(number(in))};}
// FieldPlayerRecord flags/alternate are actual record+1/+2, respectively.
FieldPlayerRecord record(const QueryPlayer& p){return {p.id,p.type,p.low,p.high,p.level};}
ClassicPlayerSpec specification(const QueryPlayer& p){
    ClassicPlayerSpec spec{p.type,p.level,{}};
    if(p.low&128u)spec.alternate_override=p.high;
    return spec;
}
void record_role_self_test(){
    const QueryPlayer flagged{12,65,128,99,7};const auto r=record(flagged);const auto spec=specification(flagged);
    require(r.flags==128 && r.alternate_type==99 && spec.alternate_override==99,"Raw record+1 flag or+2 alternate was reversed");
    const QueryPlayer unflagged{12,65,7,128,7};const auto ordinary=record(unflagged);
    require(ordinary.flags==7 && ordinary.alternate_type==128 && !specification(unflagged).alternate_override,"Alternate-byte bit7 was treated as the flag");
}
void view(const ShotContent& selected,unsigned stage){
    require(selected.ai_keeper_choice && selected.boundary_restart && selected.ai_area_choice,"Selected fixture lost an owning view");
    const auto& corner=*selected.boundary_restart;
    require(corner.corner_recipient_row<selected.ai_area_choice->recipient_rows.size(),"Selected corner recipient pool is missing");
    std::cout<<"{\"op\":\"view\",\"status\":\"ok\",\"stage\":"<<stage<<",\"selected_stage\":"<<int(selected.selected_classic_stage?*selected.selected_classic_stage:255)<<",\"field_types\":";
    array(std::cout,selected.field_players.team_types);std::cout<<",\"keeper_types\":";array(std::cout,selected.goalkeepers.team_types);
    std::cout<<",\"keeper_team\":"<<unsigned(selected.ai_keeper_choice->team_id)<<",\"corner\":["<<unsigned(corner.corner_team_flags)<<','<<unsigned(corner.corner_action_row)<<','<<unsigned(corner.corner_recipient_row);
    for(const auto choice:corner.corner_action_choices)std::cout<<','<<unsigned(choice);
    for(const auto choice:selected.ai_area_choice->recipient_rows[corner.corner_recipient_row])std::cout<<','<<unsigned(choice);
    std::cout<<"],\"immutable_source\":true}\n";
}
#ifdef _MSC_VER
#define CF_NOINLINE __declspec(noinline)
#else
#define CF_NOINLINE
#endif
static CF_NOINLINE void load_shot_into(std::optional<ShotContent>& out,std::istream& in){out=load_shot_content(in);}
static CF_NOINLINE void select_fixture_into(ShotContent& out,const ShotContent& src,std::uint8_t stage){out=select_classic_fixture_content(src,stage);}
}
int main(int argc,char** argv){
    try{
        if(argc==2 && std::string(argv[1])=="--self-test"){record_role_self_test();std::cout<<"PASS raw_record_roles\n";return 0;}
        const bool team4_protocol=argc==3 && std::string(argv[2])=="--admit-team4-direct";
        require(argc==2 || team4_protocol,"Usage: classic-fixture-original-driver PACK [--admit-team4-direct] < QUERIES (or --self-test)");std::ifstream file(argv[1],std::ios::binary);require(bool(file),"Unable to open explicit fixture pack");
        const std::string encoded((std::istreambuf_iterator<char>(file)),{});std::istringstream input(encoded,std::ios::binary);
        auto data_opt=std::make_unique<std::optional<ShotContent>>();load_shot_into(*data_opt,input);const auto& data=**data_opt;
        require(data.classic_fixtures && data.world_step && data.ai_field_choice && data.ai_area_choice && data.ai_keeper_choice && data.boundary_restart,"Fixture driver requires complete typed profile/AI/restart providers");
        const auto before=signature(data);
        auto selected_ptr=std::make_unique<ShotContent>();
        std::cout<<"{\"contract\":\""<<(team4_protocol?"classic-fixture-views-v2":"classic-fixture-views-v1")<<"\",\"stateful_gameplay\":false,\"continued_codecs\":[],\"outcome_ram_inputs\":false,\"source_immutable\":true}\n";
        std::string line;unsigned count=0;while(std::getline(std::cin,line)){
            std::istringstream in(line);std::string operation;require(bool(in>>operation),"Empty fixture query");const auto stage=static_cast<std::uint8_t>(number(in));
            if(operation=="guard"){
                end(in);bool rejected=false;try{select_fixture_into(*selected_ptr,data,stage);}catch(const std::invalid_argument&){rejected=true;}
                require(signature(data)==before,"Rejected fixture selection changed its source");
                std::cout<<"{\"op\":\"guard\",\"status\":\""<<(rejected?"rejected":"accepted")<<"\",\"stage\":"<<unsigned(stage)<<",\"immutable_source\":true}\n";++count;continue;
            }
            // A selection error is fatal. It is never mislabeled as one of
            // the explicitly unadmitted goalkeeper action contexts.
            select_fixture_into(*selected_ptr,data,stage);const auto& selected=*selected_ptr;
            if(operation=="view"){end(in);require(signature(data)==before,"Fixture view mutated its source");view(selected,stage);++count;continue;}
            require(operation=="maximum" || operation=="field" || operation=="keeper","Unknown fixture helper operation");const auto p=player(in);const auto actual=record(p);
            if(operation=="maximum"){
                end(in);require(p.id>=11,"Profile maximum query requires an original away role");
                const auto reference=resolve_player_profile_reference(actual,p.id==11?static_cast<const PlayerProfileMappings&>(selected.goalkeepers):static_cast<const PlayerProfileMappings&>(selected.field_players));
                const auto spec=specification(p);
                const auto maximum=calculate_classic_initial_stamina(p.id,spec,selected.field_players,selected.goalkeepers,*selected.world_step);
                require(signature(data)==before,"Profile query mutated its source");
                std::cout<<"{\"op\":\"maximum\",\"status\":\"ok\",\"values\":["<<unsigned(reference.effective_type)<<','<<unsigned(reference.profile_id)<<','<<maximum<<"],\"immutable_source\":true}\n";
            }else if(operation=="field"){
                const auto x=static_cast<std::uint8_t>(number(in)),y=static_cast<std::uint8_t>(number(in)),random=static_cast<std::uint8_t>(number(in));end(in);
                const auto result=p.type?choose_ai_field_candidate(actual.type,actual.flags,actual.alternate_type,x,y,random,*selected.ai_field_choice):choose_generic_ai_field_candidate(actual.player_id,actual.flags,actual.alternate_type,x,y,random,selected.field_players,*selected.ai_field_choice);
                require(signature(data)==before,"Field AI query mutated its source");
                std::cout<<"{\"op\":\"field\",\"status\":\"ok\",\"values\":["<<unsigned(result.category)<<','<<unsigned(result.row)<<','<<unsigned(result.candidate)<<"],\"immutable_source\":true}\n";
            }else{
                const auto route=static_cast<std::uint8_t>(number(in)),random=static_cast<std::uint8_t>(number(in));end(in);
                try{const auto result=choose_opponent_keeper_action(actual,selected.goalkeepers,route,random,*selected.ai_keeper_choice);
                    require(signature(data)==before,"Keeper AI query mutated its source");
                    std::cout<<"{\"op\":\"keeper\",\"status\":\"ok\",\"values\":["<<unsigned(result.action)<<','<<unsigned(result.subtype)<<"],\"immutable_source\":true}\n";
                }catch(const std::invalid_argument& error){require(signature(data)==before,"Unadmitted keeper query mutated its source");
                    std::cout<<"{\"op\":\"keeper\",\"status\":\"unsupported\",\"reason\":";text(std::cout,error.what());std::cout<<",\"immutable_source\":true}\n";}
            }
            ++count;
        }
        require(std::cin.eof() && count,"Unreadable or empty fixture query stream");return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
