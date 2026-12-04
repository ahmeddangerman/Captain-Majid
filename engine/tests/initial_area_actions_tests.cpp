#include "captain/initial_area_actions.hpp"
#include "captain/shot_content.hpp"
#include <iostream>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {
using namespace captain;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F>void rejects(F operation){bool rejected=false;try{operation();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Missing or malformed initial-area provider was accepted");}
ShotContent fixture(){
    ShotContent c{};c.field_comparison.attack_groups={2,0,1,3,1};
    c.field_encounter_flow=FieldEncounterFlowContent{};
    c.field_encounter_flow->empty_elapsed={1,0,7,9};
    c.area_comparison.emplace();c.area_comparison->attack_groups.fill(0);return c;
}
void old_owned_prefixes_remain_available(){
    const auto c=fixture();
    for(std::uint8_t action=0;action<5;++action)
        require(initial_area_attack_group(c,action)==c.field_comparison.attack_groups[action],"Old initial-area group prefix changed");
    for(std::uint8_t action=0;action<4;++action)
        require(initial_area_empty_elapsed(c,action)==c.field_encounter_flow->empty_elapsed[action],"Old9109 prefix changed");
}
void new_rows_require_their_actual_provider(){
    const auto c=fixture();
    rejects([&]{(void)initial_area_attack_group(c,5);});
    rejects([&]{(void)initial_area_empty_elapsed(c,4);});
    rejects([&]{(void)initial_area_empty_elapsed(c,5);});
    auto absent=c;absent.field_encounter_flow.reset();
    rejects([&]{(void)initial_area_empty_elapsed(absent,0);});
}
void complete_tables_are_independent_from_other_callers(){
    auto c=fixture();c.initial_area_actions=InitialAreaActionContent{{2,0,1,3,1,3},{1,0,7,9,2,0}};
    validate_initial_area_action_content(*c.initial_area_actions);
    for(std::uint8_t action=0;action<6;++action){
        require(initial_area_attack_group(c,action)==c.initial_area_actions->attack_groups[action],"Initial group used unrelated own-area table");
        require(initial_area_empty_elapsed(c,action)==c.initial_area_actions->empty_elapsed[action],"Initial clock used another action operand");
    }
    c.initial_area_actions->empty_elapsed[5]=255;
    require(initial_area_empty_elapsed(c,5)==255,"Original elapsed byte was capped");
}
void invalid_groups_and_actions_reject(){
    auto c=fixture();c.initial_area_actions=InitialAreaActionContent{{2,0,1,3,1,3},{1,0,7,9,2,0}};
    for(std::uint8_t action=6;action<8;++action){
        rejects([&]{(void)initial_area_attack_group(c,action);});
        rejects([&]{(void)initial_area_empty_elapsed(c,action);});
    }
    c.initial_area_actions->attack_groups[5]=4;
    rejects([&]{validate_initial_area_action_content(*c.initial_area_actions);});
}
void action5_comparison_consumes_its_explicit_initial_group(){
    auto c=fixture();c.initial_area_actions=InitialAreaActionContent{{2,0,1,3,1,3},{1,0,7,9,2,0}};
    c.field_comparison.variation.resize(16,{64,32});c.field_comparison.eligibility.resize(16,0);
    const auto selected=select_field_comparison(5,0,11,c.field_comparison,initial_area_attack_group(c,5));
    require(selected.table_index==14,"Action5 initial comparison used the unrelated own-area or shot group");
    rejects([&]{(void)select_field_comparison(5,0,11,c.field_comparison);});
    rejects([&]{(void)select_field_comparison(5,0,11,c.field_comparison,std::uint8_t{4});});
}
}
int main(int argc,char** argv){
    if(argc!=1)try{
        require(argc==3 && std::string(argv[1])=="--pack","Usage: initial-area-actions-tests [--pack X_PACK]");
        std::ifstream file(argv[2],std::ios::binary);require(bool(file),"Missing explicit initial-area pack");
        const std::string raw((std::istreambuf_iterator<char>(file)),{});
        require(raw.size()>20 && raw.substr(0,8)=="CMJSHOTx","Initial-area reader gate requires versionX");
        const auto parse=[](const std::string& bytes){std::istringstream in(bytes,std::ios::binary);return load_shot_content(in);};
        const auto loaded=parse(raw);require(bool(loaded.initial_area_actions),"X reader lost its owning tables");
        validate_initial_area_action_content(*loaded.initial_area_actions);
        const auto prefix_size=raw.size()-12;auto legacy=raw.substr(0,prefix_size);legacy[7]='w';
        const auto old=parse(legacy);require(!old.initial_area_actions,"OldW falsely acquired X data");
        for(std::uint8_t action=0;action<6;++action){
            require(initial_area_attack_group(loaded,action)==loaded.initial_area_actions->attack_groups[action],"Loaded group changed");
            require(initial_area_empty_elapsed(loaded,action)==loaded.initial_area_actions->empty_elapsed[action],"Loaded elapsed changed");
        }
        for(std::size_t removed=1;removed<=12;++removed)rejects([&]{(void)parse(raw.substr(0,raw.size()-removed));});
        rejects([&]{(void)parse(raw+"x");});
        for(unsigned i=0;i<5;++i){auto bad=raw;bad[prefix_size+i]=static_cast<char>((static_cast<unsigned char>(bad[prefix_size+i])+1u)&3u);
            rejects([&]{(void)parse(bad);});}
        for(unsigned i=0;i<4;++i){auto bad=raw;bad[prefix_size+6+i]^=1;rejects([&]{(void)parse(bad);});}
        auto bad=raw;bad[prefix_size+5]=4;rejects([&]{(void)parse(bad);});
        std::cout<<"PASS X provider, preserved W prefix and23 malformed inputs\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    const std::pair<const char*,void(*)()> tests[]={{"legacy_prefix",old_owned_prefixes_remain_available},
        {"missing",new_rows_require_their_actual_provider},{"owning_tables",complete_tables_are_independent_from_other_callers},
        {"bounds",invalid_groups_and_actions_reject},{"actual_group",action5_comparison_consumes_its_explicit_initial_group}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
