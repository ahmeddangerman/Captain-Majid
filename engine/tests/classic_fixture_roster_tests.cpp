#include "captain/classic_fixture_roster.hpp"
#include "captain/classic_fixture_content.hpp"
#include "captain/shot_content.hpp"
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
void require(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
template<class F> void rejects(F run) {
    bool rejected=false;try{run();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Invalid consumed fixture-roster input was accepted");
}
std::vector<unsigned> physical(const FieldPhaseState& field) {
    std::vector<unsigned> result{field.side,field.ball_owner,field.ball_x,field.ball_y,field.ball_cell,field.elapsed,
        field.random_first,field.random_second,field.selected_defenders,field.movement_region};
    for(const auto& player:field.motion)result.insert(result.end(),{player.x,player.y,player.target_cell,player.status});
    for(const auto& keeper:field.keepers)result.insert(result.end(),{keeper.timer,keeper.penalty_duration,keeper.penalty,keeper.stun});
    return result;
}
bool same_player(const FieldPlayerState& a,const FieldPlayerState& b) {
    return a.type==b.type && a.level==b.level && a.stamina==b.stamina;
}
std::string stamp(const ClassicFixtureRosterState& state) {
    std::ostringstream out;const auto put=[&](auto value){out<<static_cast<unsigned>(value)<<',';};
    for(const auto value:physical(state.field))put(value);
    for(const auto& player:state.field.roster){put(player.type);put(player.level);put(player.stamina);}
    for(const auto& shape:state.field.teams){put(shape.formation);put(shape.defense_tactic);}
    put(bool(state.reserves));if(state.reserves)for(const auto& player:*state.reserves){put(player.type);put(player.level);put(player.stamina);}
    put(state.experience.campaign);put(state.experience.opponent_stage);for(const auto value:state.experience.totals)put(value);
    put(state.game_mode);for(const auto value:state.changed_types)put(value);return out.str();
}
ClassicFixtureRosterState state(std::uint8_t stage=0) {
    ClassicFixtureRosterState result{};auto& field=result.field;
    field.side=11;field.ball_owner=19;field.ball_x=73;field.ball_y=140;field.ball_cell=212;field.elapsed=7;
    field.random_first=128;field.random_second=214;field.selected_defenders=3;field.movement_region=129;
    field.teams={{{2,1},{3,0}}};field.keepers={{{1,2,3,4},{5,6,7,8}}};
    for(unsigned i=0;i<22;++i)field.roster[i]={4,static_cast<std::uint8_t>(i+3),static_cast<std::uint16_t>(0x7700u+i)};
    for(unsigned i=0;i<20;++i)field.motion[i]={static_cast<std::uint16_t>(0x1234u+i),
        static_cast<std::uint16_t>(0x5678u+i),static_cast<std::uint8_t>(i+20),static_cast<std::uint8_t>(i+30)};
    result.experience.opponent_stage=stage;result.experience.totals[10]=0x5aa5;result.changed_types={99};return result;
}
struct Fixture {
    std::shared_ptr<ClassicFixtureCatalog> catalog=std::make_shared<ClassicFixtureCatalog>();
    std::shared_ptr<ClassicProgressionContent> progression=std::make_shared<ClassicProgressionContent>();
    ShotContent content{};
    Fixture() {
        for(unsigned i=0;i<11;++i) {
            catalog->home_seeds[i]=static_cast<std::uint8_t>(i+1);
            catalog->home_seeds[12+i]=static_cast<std::uint8_t>(i+12);
            catalog->home_seeds[24+i]=static_cast<std::uint8_t>(i+24);
        }
        for(unsigned i=0;i<10;++i)catalog->home_seeds[35+i]=static_cast<std::uint8_t>(i+1);
        catalog->home_seeds[11]=1;catalog->home_seeds[23]=2;catalog->home_seeds[45]=3;
        catalog->team_records[0]=std::vector<std::uint8_t>{0x21,1,2,3,4,5,6,7,8,1,38,2,57,2,62,11,117,15};
        for(const auto stage:{1,6,12,16,17,33})catalog->team_records[stage]=std::vector<std::uint8_t>{0x12,1,2,3,4,5,6,7,8,1,35,4,57,15};
        for(unsigned n=0;n<64;++n)progression->levels.thresholds[n]=static_cast<std::uint16_t>(100*n);
        progression->campaign_by_stage[6]=1;for(unsigned n=16;n<34;++n)progression->campaign_by_stage[n]=2;
        content.classic_fixtures=catalog;content.classic_progression=progression;
        content.experience=ExperienceContent{};content.experience->campaign_offsets={0,10,20};
        content.field_players.ordinary.fill(0);content.field_players.skills.resize(1);content.field_players.skills[0].fill(11);
        content.goalkeepers.ordinary.fill(0);content.goalkeepers.skills.resize(1);content.goalkeepers.skills[0].fill(7);
        content.world_step=WorldStepContent{};
        for(unsigned n=0;n<96;++n)content.world_step->stamina_curve[n]=static_cast<std::uint16_t>(1000+10*n);
    }
    ShotContent selected(std::uint8_t stage)const {
        auto result=content;result.selected_classic_stage=stage;
        if(catalog->team_records[stage]) {
            result.field_players.team_types=*catalog->team_records[stage];result.goalkeepers.team_types=*catalog->team_records[stage];
        }
        return result;
    }
};
void setup_clears_only_away_type_low_byte_then_keeps_ordered_overrides() {
    Fixture f;const auto input=state();const auto before=stamp(input);
    const auto out=setup_classic_original_fixture_roster(input,f.selected(0),std::uint8_t{0});
    require(out.field.roster[11].type==38 && out.field.roster[12].type==62 && out.field.roster[21].type==117,
        "Away record overrides were normalized or deduplicated out of order");
    for(unsigned id=11;id<22;++id) {
        if(id!=11 && id!=12 && id!=21)require(out.field.roster[id].type==0,"Unnamed away type was fabricated");
        require(out.field.roster[id].stamina==(input.field.roster[id].stamina&0xff00u) &&
            out.field.roster[id].level==input.field.roster[id].level,"Away+2/+3 were cleared with the low byte");
    }
    for(unsigned id=0;id<=10;++id)require(same_player(out.field.roster[id],input.field.roster[id]),"Same-stage A855 changed home records");
    require(out.field.teams[1].formation==1 && out.field.teams[1].defense_tactic==2 &&
        out.field.teams[0].defense_tactic==1 && physical(out.field)==physical(input.field) &&
        out.changed_types==input.changed_types && stamp(input)==before,"Setup reset owner/motion/history instead of only its owning fields");
}
void setup_uses_actual_advancing_home_seeds_and_preserves_record_bytes() {
    Fixture f;auto input=state(16);input.experience.campaign=1;input.reserves=std::array<FieldPlayerState,10>{};
    for(unsigned i=0;i<10;++i)input.reserves->at(i)={4,static_cast<std::uint8_t>(100+i),static_cast<std::uint16_t>(600+i)};
    const auto out=setup_classic_original_fixture_roster(input,f.selected(16),std::uint8_t{15});
    for(unsigned i=0;i<11;++i)require(out.field.roster[i].type==24+i && out.field.roster[i].level==input.field.roster[i].level &&
        out.field.roster[i].stamina==input.field.roster[i].stamina,"Advancing16 changed more than home types");
    for(unsigned i=0;i<10;++i)require(out.reserves->at(i).type==i+1 && out.reserves->at(i).level==input.reserves->at(i).level &&
        out.reserves->at(i).stamina==input.reserves->at(i).stamina,"Reserve type stores invented levels/stamina");
    require(out.field.teams[0].formation==3 && out.experience.campaign==2 && out.experience.opponent_stage==16 &&
        out.experience.totals==input.experience.totals,"A855 omitted explicit V campaign or changed XP");
    auto twelve=state(12);const auto main_only=setup_classic_original_fixture_roster(twelve,f.selected(12),std::uint8_t{11});
    require(main_only.field.roster[0].type==1 && main_only.field.roster[10].type==11 && !main_only.reserves,
        "Stage12 invented reserve writes or selected the third home seed");
}
void setup_mode_keeps_five_else_depends_on_actual_new_keeper38() {
    Fixture f;for(const auto old:{std::uint8_t{0},std::uint8_t{2},std::uint8_t{5},std::uint8_t{255}}) {
        auto input=state();input.game_mode=old;
        require(setup_classic_original_fixture_roster(input,f.selected(0),std::uint8_t{0}).game_mode==(old==5?5:2),
            "New keeper38 did not select mode2 or overwrote preserved5");
        input.experience.opponent_stage=1;
        require(setup_classic_original_fixture_roster(input,f.selected(1),std::uint8_t{1}).game_mode==(old==5?5:0),
            "Non38 keeper preserved a stale non5 mode");
    }
}
void setup_missing_stage_e4_or_consumed_reserves_rejects_atomically() {
    Fixture f;auto input=state();(void)setup_classic_original_fixture_roster(input,f.selected(0),std::uint8_t{0});
    const auto before=stamp(input);rejects([&]{(void)setup_classic_original_fixture_roster(input,f.selected(1),std::uint8_t{0});});
    rejects([&]{(void)setup_classic_original_fixture_roster(input,f.selected(0),{});});
    input.experience.opponent_stage=2;rejects([&]{(void)setup_classic_original_fixture_roster(input,f.selected(2),std::uint8_t{2});});
    input.experience.opponent_stage=0;require(stamp(input)==before,"Rejected setup changed its caller state");
    input.experience.opponent_stage=16;rejects([&]{(void)setup_classic_original_fixture_roster(input,f.selected(16),std::uint8_t{15});});
    input.experience.opponent_stage=17;
    require(!setup_classic_original_fixture_roster(input,f.selected(17),std::uint8_t{17}).reserves,
        "Unconsumed reserve knowledge was invented on a no-reset path");
}
void level_assignment_uses_new_campaign_and_keeps_decreases_and_duplicates() {
    Fixture f;auto input=state();for(unsigned i=0;i<11;++i)input.field.roster[i]={4,0,700};
    input.field.roster[0]={1,0,701};input.field.roster[1]={2,255,702};input.field.roster[2]={3,5,703};
    f.content.experience->player_mappings[1]=1;f.content.experience->player_mappings[2]=2;f.content.experience->player_mappings[3]=3;
    input.experience.totals[1]=600;input.experience.totals[2]=300;input.experience.totals[3]=500;
    const auto before=stamp(input);const auto out=apply_classic_original_fixture_levels(input,f.selected(0));
    require(out.field.roster[0].level==6 && out.field.roster[1].level==3 && out.field.roster[2].level==5 &&
        out.changed_types==std::vector<std::uint8_t>{1,2} && stamp(input)==before,"Level wrapper lost original equality/decrease/order");
    for(unsigned i=0;i<22;++i)require(out.field.roster[i].type==input.field.roster[i].type &&
        out.field.roster[i].stamina==input.field.roster[i].stamina && (i<11 || out.field.roster[i].level==input.field.roster[i].level),
        "Level assignment changed unrelated record bytes");
    auto reserve=state(16);reserve.experience.campaign=2;reserve.reserves=std::array<FieldPlayerState,10>{};
    for(unsigned i=0;i<11;++i)reserve.field.roster[i]={1,255,400};for(auto& player:*reserve.reserves)player={1,255,500};
    f.content.experience->player_mappings[21]=1;reserve.experience.totals[1]=500;
    const auto all=apply_classic_original_fixture_levels(reserve,f.selected(16));
    require(all.changed_types==std::vector<std::uint8_t>(21,1) && all.reserves->at(9).level==5,
        "Level wrapper used OLD campaign or deduplicated the21-player ordered list");
}
void level_alias_and_consumed_reserve_unknownness_reject_without_defaults() {
    Fixture f;auto input=state();(void)apply_classic_original_fixture_levels(input,f.selected(0));
    f.content.experience->player_mappings[4]=10;input.experience.totals[10]=6300;const auto before=stamp(input);
    rejects([&]{(void)apply_classic_original_fixture_levels(input,f.selected(0));});
    require(stamp(input)==before,"Missing graphics alias caused partial level assignment");
    f.content.experience->player_mappings[4]=0;input.experience.opponent_stage=16;input.experience.campaign=2;
    rejects([&]{(void)apply_classic_original_fixture_levels(input,f.selected(16));});
    input.experience.opponent_stage=0;input.experience.campaign=0;input.reserves=std::array<FieldPlayerState,10>{};
    for(auto& player:*input.reserves)player={250,255,65535};
    const auto out=apply_classic_original_fixture_levels(input,f.selected(0));
    require(same_player(out.reserves->at(9),input.reserves->at(9)),"Inactive pre16 reserves were consumed");
}
void stamina_restores_only_home_with_distinct_keeper_skill_and_byte_index() {
    auto f=std::make_unique<Fixture>();auto input=state();for(unsigned i=0;i<11;++i)input.field.roster[i]={4,3,7};
    const auto before=stamp(input);
    auto data=std::make_unique<ShotContent>(f->selected(0));
    const auto out=restore_classic_original_fixture_stamina(input,*data,{});
    require(out.field.roster[0].stamina==1100 && out.field.roster[1].stamina==1140 && !out.reserves,
        "Stamina used field skills for keeper0 or invented reserves");
    for(unsigned i=11;i<22;++i)require(same_player(out.field.roster[i],input.field.roster[i]),"DB62 restored away stamina");
    require(out.changed_types==input.changed_types && physical(out.field)==physical(input.field) && stamp(input)==before,
        "Stamina operation changed movement, owner or result history");
    data->field_players.skills[0][0]=250;input.field.roster[1].level=10;
    require(restore_classic_original_fixture_stamina(input,*data,{}).field.roster[1].stamina==1040,
        "Stamina index addition did not wrap as a byte");
    data->field_players.skills[0][0]=100;input.field.roster[1].level=100;
    require(restore_classic_original_fixture_stamina(input,*data,{}).field.roster[1].stamina==1950,
        "Stamina curve index did not clamp at95 after byte addition");
}
void campaign_two_restores_known_reserves_and_raw32_guard_zeros_both_bytes() {
    auto f=std::make_unique<Fixture>();auto input=state(16);input.experience.campaign=2;input.reserves=std::array<FieldPlayerState,10>{};
    for(auto& player:*input.reserves)player={4,3,0xffff};input.reserves->at(9)={32,3,0xffff};input.field.roster[5]={32,3,0xffff};
    auto selected16=std::make_unique<ShotContent>(f->selected(16));
    const auto out=restore_classic_original_fixture_stamina(input,*selected16,std::uint8_t{1});
    require(out.reserves->at(0).stamina==1140 && out.reserves->at(9).stamina==0 && out.field.roster[5].stamina==0,
        "Campaign2 skipped restoration or kept old raw32 stamina instead of writing word0");
    const auto zero=restore_classic_original_fixture_stamina(input,*selected16,std::uint8_t{0});
    require(zero.reserves->at(9).stamina==1140 && zero.field.roster[5].stamina==1140,
        "Known-zero44D was treated as absent or a skip flag");
    auto malformed=std::make_unique<ShotContent>(*selected16);malformed->field_players.ordinary[32]=255;
    rejects([&]{(void)restore_classic_original_fixture_stamina(input,*malformed,std::uint8_t{1});});
}
void stamina_requires_only_consumed_flag_profiles_and_new_campaign() {
    Fixture f;auto input=state();(void)restore_classic_original_fixture_stamina(input,f.selected(0),{});
    input.field.roster[5].type=32;const auto before=stamp(input);
    rejects([&]{(void)restore_classic_original_fixture_stamina(input,f.selected(0),{});});
    require(stamp(input)==before,"Missing44D changed caller stamina");
    input.field.roster[5].type=4;input.reserves=std::array<FieldPlayerState,10>{};input.reserves->at(0)={32,3,65535};
    require(restore_classic_original_fixture_stamina(input,f.selected(0),{}).reserves->at(0).stamina==65535,
        "Unconsumed reserve32 unnecessarily required44D");
    input.experience.opponent_stage=16;input.experience.campaign=2;input.reserves.reset();
    rejects([&]{(void)restore_classic_original_fixture_stamina(input,f.selected(16),std::uint8_t{0});});
    input=state(6);input.experience.campaign=0;
    rejects([&]{(void)restore_classic_original_fixture_stamina(input,f.selected(6),std::uint8_t{0});});
    rejects([&]{(void)apply_classic_original_fixture_levels(input,f.selected(6));});
}
unsigned number(std::istream& in,unsigned maximum=255) {
    std::string token;require(bool(in>>token) && !token.empty() && token.size()<=10,"Missing constructor number");
    unsigned value=0;
    for(const auto c:token) {
        require(c>='0' && c<='9',"Malformed constructor number");const auto digit=static_cast<unsigned>(c-'0');
        require(digit<=maximum && value<=(maximum-digit)/10u,"Constructor number exceeds physical width");value=value*10u+digit;
    }
    return value;
}
using Ram=std::array<std::uint8_t,2048>;
Ram decode(const std::string& raw) {
    require(raw.size()==4096,"Constructor entry needs2048 actual RAM bytes");
    const auto nibble=[](char c)->unsigned {
        if(c>='0' && c<='9')return unsigned(c-'0');
        if(c>='a' && c<='f')return unsigned(c-'a'+10);
        if(c>='A' && c<='F')return unsigned(c-'A'+10);
        throw std::invalid_argument("Malformed constructor RAM hex");
    };
    Ram result{};for(unsigned i=0;i<result.size();++i)result[i]=static_cast<std::uint8_t>(16u*nibble(raw[2*i])+nibble(raw[2*i+1]));
    return result;
}
std::uint16_t word(const Ram& raw,unsigned address) {
    return static_cast<std::uint16_t>(unsigned(raw[address])|(unsigned(raw[address+1])<<8u));
}
ClassicFixtureRosterState capture(const Ram& raw,bool reserves_known) {
    ClassicFixtureRosterState result{};auto& field=result.field;
    field.side=raw[0x5fb];field.ball_owner=raw[0x441];field.ball_x=raw[0x635];field.ball_y=raw[0x637];field.ball_cell=raw[0x5fe];
    field.elapsed=raw[0x5ff];field.random_first=raw[0xe2];field.random_second=raw[0xe3];
    field.selected_defenders=raw[0x600];field.movement_region=raw[0x62a];
    field.teams={{{raw[0x2c],raw[0x2d]},{raw[0x2e],raw[0x2f]}}};
    for(unsigned id=0;id<22;++id) {
        const auto at=0x300u+12u*id;field.roster[id]={raw[at],raw[at+3],word(raw,at+1)};
        if(id==0 || id==11)field.keepers[id==0?0:1]={raw[at+5],raw[at+6],raw[at+7],raw[at+10]};
        else field.motion[field_motion_index(static_cast<std::uint8_t>(id))]={word(raw,at+5),word(raw,at+7),raw[at+9],raw[at+10]};
    }
    if(reserves_known) {
        result.reserves=std::array<FieldPlayerState,10>{};
        for(unsigned i=0;i<10;++i) {
            const auto at=0x408u+4u*i;result.reserves->at(i)={raw[at],raw[at+3],word(raw,at+1)};
        }
    }
    result.experience.campaign=raw[0x2a];result.experience.opponent_stage=raw[0x26];
    for(unsigned i=0;i<11;++i)result.experience.totals[i]=word(raw,0x454u+2u*i);
    result.game_mode=raw[0x446];
    // No A580 list is claimed at arbitrary helper entry. Its new output is
    // compared only for the levels operation; other calls retain API metadata.
    return result;
}
std::vector<unsigned> project(const ClassicFixtureRosterState& state) {
    const auto& field=state.field;
    std::vector<unsigned> result{field.side,field.ball_owner,field.ball_x,field.ball_y,field.ball_cell,field.elapsed,
        field.random_first,field.random_second,field.selected_defenders,field.movement_region};
    for(const auto& shape:field.teams)result.insert(result.end(),{shape.formation,shape.defense_tactic});
    const auto player=[&](const FieldPlayerState& p) {
        result.insert(result.end(),{p.type,unsigned(p.stamina&255u),unsigned(p.stamina>>8u),p.level});
    };
    for(const auto& p:field.roster)player(p);
    for(const auto& p:field.motion)result.insert(result.end(),{p.x,p.y,p.target_cell,p.status});
    for(const auto& p:field.keepers)result.insert(result.end(),{p.timer,p.penalty_duration,p.penalty,p.stun});
    result.push_back(state.experience.campaign);result.push_back(state.experience.opponent_stage);
    for(const auto total:state.experience.totals)result.push_back(total);
    result.push_back(state.game_mode);
    if(state.reserves)for(const auto& p:*state.reserves)player(p);
    require(result.size()==(state.reserves?244u:204u),"Constructor projection width changed");return result;
}
template<class T>void array(std::ostream& out,const T& values) {
    out<<'[';bool first=true;for(const auto value:values){if(!first)out<<',';first=false;out<<+value;}out<<']';
}
int constructor_batch(const char* path) {
    std::ifstream file(path,std::ios::binary);require(bool(file),"Cannot open explicit constructor content pack");
    const auto content=std::make_unique<ShotContent>(load_shot_content(file));
    require(content->classic_fixtures && content->classic_progression && content->experience && content->world_step,
        "Constructor batch requires explicit fixture/progression/profile/curve data");
    std::cout<<"{\"contract\":\"classic-fixture-roster-v1\",\"stateful\":false,\"continued_codecs\":[],\"outcome_ram_inputs\":false,"
        "\"base_columns\":204,\"reserve_columns\":40,\"record_columns\":\"type,low,high,level\"}\n";
    std::set<std::string> identifiers;std::string line;unsigned count=0;
    auto selected=std::make_unique<ShotContent>();
    while(std::getline(std::cin,line)) {
        std::istringstream in(line);std::string tag,id,operation,raw,extra;
        require(bool(in>>tag>>id>>operation) && tag=="CTOR1" && !id.empty() && id.size()<=128 && identifiers.insert(id).second,
            "Malformed or duplicate constructor query identifier");
        for(const auto c:id)require((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') ||
            c=='-' || c=='_' || c=='.' || c==':',"Unsafe constructor query identifier");
        require(operation=="setup" || operation=="levels" || operation=="stamina","Unknown constructor operation");
        const bool reserves=number(in,1)!=0,e4=number(in,1)!=0,flag=number(in,1)!=0;
        require((operation=="setup" || !e4) && (operation=="stamina" || !flag),"Observation does not belong to this constructor operation");
        require(bool(in>>raw) && !(in>>extra),"Missing or trailing constructor entry fields");
        const auto ram=decode(raw);const auto input=capture(ram,reserves);const auto before=stamp(input);
        *selected=select_classic_fixture_content(*content,input.experience.opponent_stage);
        const auto out=operation=="setup"?setup_classic_original_fixture_roster(input,*selected,
            e4?std::optional<std::uint8_t>{ram[0xe4]}:std::nullopt):operation=="levels"?
            apply_classic_original_fixture_levels(input,*selected):restore_classic_original_fixture_stamina(input,*selected,
                flag?std::optional<std::uint8_t>{ram[0x44d]}:std::nullopt);
        require(stamp(input)==before,"Constructor query mutated its input");
        std::cout<<"{\"id\":\""<<id<<"\",\"op\":\""<<operation<<"\",\"status\":\"ok\",\"reserves_known\":"
            <<(out.reserves?"true":"false")<<",\"values\":";array(std::cout,project(out));
        std::cout<<",\"changed_types\":";array(std::cout,out.changed_types);
        std::cout<<",\"changed_count\":"<<out.changed_types.size()<<",\"changed_types_role\":\""
            <<(operation=="levels"?"actual_A580_output":"native_metadata_preserved")<<"\",\"omitted_original_columns\":";
        if(operation=="setup")std::cout<<"[0]";else std::cout<<"[]";
        std::cout<<",\"source_unchanged\":true}\n";++count;
    }
    require(std::cin.eof() && count>0,"Empty or unreadable constructor query stream");return 0;
}
}
int main(int argc,char** argv) {
    if(argc!=1)try {
        if(argc!=3 || std::string(argv[1])!="--constructor-batch")throw std::invalid_argument("Expected --constructor-batch PACK");
        return constructor_batch(argv[2]);
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
    const std::pair<const char*,void(*)()> tests[]={
        {"away_bytes",setup_clears_only_away_type_low_byte_then_keeps_ordered_overrides},
        {"home_types",setup_uses_actual_advancing_home_seeds_and_preserves_record_bytes},
        {"mode",setup_mode_keeps_five_else_depends_on_actual_new_keeper38},
        {"setup_atomic",setup_missing_stage_e4_or_consumed_reserves_rejects_atomically},
        {"levels",level_assignment_uses_new_campaign_and_keeps_decreases_and_duplicates},
        {"level_knownness",level_alias_and_consumed_reserve_unknownness_reject_without_defaults},
        {"stamina",stamina_restores_only_home_with_distinct_keeper_skill_and_byte_index},
        {"stamina32",campaign_two_restores_known_reserves_and_raw32_guard_zeros_both_bytes},
        {"stamina_knownness",stamina_requires_only_consumed_flag_profiles_and_new_campaign}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& error){++failed;std::cerr<<"FAIL "<<test.first<<": "<<error.what()<<'\n';}
    return failed?1:0;
}
