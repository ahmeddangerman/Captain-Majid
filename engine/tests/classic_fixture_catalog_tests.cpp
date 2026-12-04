#include "captain/classic_fixture_catalog.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
void require(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
template<class F> void rejects(F run) {
    bool rejected=false;try{run();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Invalid consumed fixture data was accepted");
}
ClassicFixtureCatalog fixture() {
    ClassicFixtureCatalog c{};
    for(unsigned i=0;i<11;++i) {
        c.home_seeds[i]=static_cast<std::uint8_t>(i+1);
        c.home_seeds[12+i]=static_cast<std::uint8_t>(i+12);
        c.home_seeds[24+i]=static_cast<std::uint8_t>(i+24);
    }
    for(unsigned i=0;i<10;++i)c.home_seeds[35+i]=static_cast<std::uint8_t>(i+1);
    c.home_seeds[11]=1;c.home_seeds[23]=2;c.home_seeds[45]=3;
    c.team_records[0]=std::vector<std::uint8_t>{0x21,0,255,12,34,56,78,90,12,15};
    c.team_records[1]=std::vector<std::uint8_t>{0x12,255,254,253,252,251,250,249,248,1,35,11,117,15};
    c.team_records[33]=std::vector<std::uint8_t>{0x03,1,2,3,4,5,6,7,8,3,57,3,62,15};return c;
}
std::string wire(const ClassicFixtureCatalog& c) {
    std::string out;for(auto value:c.home_seeds)out.push_back(static_cast<char>(value));
    unsigned count=0;for(const auto& record:c.team_records)if(record)++count;
    out.push_back(static_cast<char>(count));
    for(unsigned stage=0;stage<c.team_records.size();++stage)if(c.team_records[stage]) {
        const auto& record=*c.team_records[stage];out.push_back(static_cast<char>(stage));
        out.push_back(static_cast<char>(record.size()));for(auto value:record)out.push_back(static_cast<char>(value));
    }
    return out;
}
ClassicFixtureCatalog parse(const std::string& raw) {
    std::istringstream in(raw,std::ios::binary);return read_classic_fixture_catalog(in);
}
bool same(const ClassicFixtureHomeTypes& a,const ClassicFixtureHomeTypes& b) {
    return a.main_types==b.main_types && a.reserve_types==b.reserve_types && a.formation==b.formation;
}
void reader_keeps_sparse_records_and_ordered_duplicate_overrides() {
    const auto c=fixture();const auto parsed=parse(wire(c));
    require(parsed.home_seeds==c.home_seeds && parsed.team_records==c.team_records,
        "Reader normalized team headers, reordered duplicate overrides, or filled absent stages");
    require(!parsed.team_records[2] && parsed.team_records[33]->at(9)==3 && parsed.team_records[33]->at(11)==3,
        "Sparse stage absence or duplicate slot order was lost");
}
void reader_consumes_only_the_bounded_section() {
    const auto c=fixture();auto raw=wire(c);raw.push_back(static_cast<char>(0xaa));raw.push_back(0);
    std::istringstream in(raw,std::ios::binary);const auto parsed=read_classic_fixture_catalog(in);
    require(parsed.team_records==c.team_records && in.get()==0xaa && in.get()==0,
        "Catalog reader required EOF or consumed the enclosing pack's following bytes");
}
void truncated_and_unordered_wire_entries_reject() {
    const auto raw=wire(fixture());(void)parse(raw);
    for(std::size_t size=0;size<raw.size();++size)rejects([&]{(void)parse(raw.substr(0,size));});
    for(const auto count:{0,35,255}) {
        auto bad=raw;bad[46]=static_cast<char>(count);rejects([&]{(void)parse(bad);});
    }
    for(const auto stage:{34,255}) {
        auto bad=raw;bad[47]=static_cast<char>(stage);rejects([&]{(void)parse(bad);});
    }
    auto duplicate=raw;duplicate[59]=0;rejects([&]{(void)parse(duplicate);});
    auto descending=raw;descending[75]=0;rejects([&]{(void)parse(descending);});
}
void seed_domains_are_checked_without_private_type_tables() {
    auto c=fixture();validate_classic_fixture_catalog(c);
    for(const auto index:{0u,12u,24u,35u,44u})for(const auto bad:{0,35,255}) {
        auto malformed=c;malformed.home_seeds[index]=static_cast<std::uint8_t>(bad);
        rejects([&]{validate_classic_fixture_catalog(malformed);});
    }
    for(const auto index:{11u,23u,45u}) {
        auto malformed=c;malformed.home_seeds[index]=4;rejects([&]{(void)parse(wire(malformed));});
    }
    c.team_records={};rejects([&]{validate_classic_fixture_catalog(c);});
}
void bounded_record_shapes_slots_types_and_terminators_are_validated() {
    const auto c=fixture();validate_classic_fixture_catalog(c);
    for(const auto length:{8u,11u,34u}) {
        auto bad=c;bad.team_records[0]=std::vector<std::uint8_t>(length,0);bad.team_records[0]->back()=15;
        rejects([&]{validate_classic_fixture_catalog(bad);});
    }
    for(const auto shape:{0x24,0x30}) {
        auto bad=c;bad.team_records[0]->at(0)=static_cast<std::uint8_t>(shape);
        rejects([&]{(void)parse(wire(bad));});
    }
    for(const auto slot:{0,12,15,255}) {
        auto bad=c;bad.team_records[1]->at(9)=static_cast<std::uint8_t>(slot);
        rejects([&]{validate_classic_fixture_catalog(bad);});
    }
    for(const auto type:{0,34,118,255}) {
        auto bad=c;bad.team_records[1]->at(10)=static_cast<std::uint8_t>(type);
        rejects([&]{(void)parse(wire(bad));});
    }
    auto bad=c;bad.team_records[1]->back()=14;rejects([&]{validate_classic_fixture_catalog(bad);});
    auto maximum=c;std::vector<std::uint8_t> record(9,255);record[0]=0x23;
    for(unsigned slot=1;slot<=11;++slot){record.push_back(static_cast<std::uint8_t>(slot));record.push_back(static_cast<std::uint8_t>(34+slot));}
    record.push_back(15);maximum.team_records[1]=record;
    require(parse(wire(maximum)).team_records[1]==maximum.team_records[1],"Valid32-byte maximum record was rejected");
}
void stage_lookup_never_substitutes_an_available_team() {
    const auto c=fixture();require(select_classic_fixture_record(c,33)==*c.team_records[33],"Selected stage record changed");
    for(const auto stage:{2,34,255})rejects([&]{(void)select_classic_fixture_record(c,static_cast<std::uint8_t>(stage));});
}
void explicit_fresh_constructor_uses_all_four_original_groups() {
    const auto c=fixture();ClassicFixtureHomeTypes previous{};previous.reserve_types.fill(255);previous.formation=255;
    const std::array<std::uint8_t,11> first{1,2,3,4,5,6,7,8,9,10,11},second{12,13,14,15,16,17,18,19,20,21,22},
        third{24,25,26,27,28,29,30,31,32,33,34};
    for(const auto stage:{0,5,6,11,12,15,16,33}) {
        const auto out=setup_classic_fixture_home_types(previous,static_cast<std::uint8_t>(stage),std::uint8_t{255},c,true);
        require(out.main_types==(stage>=16?third:stage>=6 && stage<12?second:first) &&
            out.formation==(stage>=16?3:stage>=6 && stage<12?2:1),"Fresh constructor selected an invented stage group");
        if(stage<16)require(out.reserve_types==previous.reserve_types,"Fresh main-only group overwrote inactive reserve bytes");
        else require(out.reserve_types==std::array<std::uint8_t,10>{1,2,3,4,5,6,7,8,9,10},"Fresh third group omitted its ten reserve type stores");
    }
    require(setup_classic_fixture_home_types(previous,12,{},c,true).main_types==first,
        "Explicit A86E reconstruction unnecessarily consumed E4 or used the third group at12");
}
void advance_resets_only_actual_milestones_and_preserves_other_bytes() {
    const auto c=fixture();ClassicFixtureHomeTypes previous{};
    previous.main_types.fill(255);previous.reserve_types.fill(0);previous.formation=255;
    for(unsigned stage=0;stage<34;++stage) {
        require(same(setup_classic_fixture_home_types(previous,static_cast<std::uint8_t>(stage),static_cast<std::uint8_t>(stage),c),previous),
            "A855 reset a same-stage or higher-E4 roster");
        const auto before=static_cast<std::uint8_t>(stage?stage-1:0);
        const auto out=setup_classic_fixture_home_types(previous,static_cast<std::uint8_t>(stage),before,c);
        if(stage!=6 && stage!=12 && stage!=16)require(same(out,previous),"A855 invented a nonmilestone or stage0 reset");
        else {
            const auto fresh=setup_classic_fixture_home_types(previous,static_cast<std::uint8_t>(stage),{},c,true);
            require(same(out,fresh),"Actual milestone did not use its A86E type/formation stores");
        }
    }
}
void unknown_previous_and_unconsumed_seed_data_do_not_create_defaults() {
    const auto c=fixture();ClassicFixtureHomeTypes previous{};previous.main_types.fill(255);previous.formation=255;
    require(same(setup_classic_fixture_home_types(previous,1,std::uint8_t{255},ClassicFixtureCatalog{}),previous),
        "No-reset path consumed unrelated provider bytes or normalized inactive history");
    rejects([&]{(void)setup_classic_fixture_home_types(previous,6,{},c);});
    for(const auto stage:{34,255})rejects([&]{(void)setup_classic_fixture_home_types(previous,static_cast<std::uint8_t>(stage),std::uint8_t{255},c,true);});
    require(!c.team_records[6] && setup_classic_fixture_home_types(previous,6,{},c,true).formation==2,
        "Types-only constructor incorrectly claimed to require an away record");
}
unsigned number(std::istream& in,unsigned maximum=255) {
    unsigned value=0;require(bool(in>>value) && value<=maximum,"Malformed private home observation number");return value;
}
void token(std::istream& in,const char* expected) {
    std::string actual;require(bool(in>>actual) && actual==expected,"Malformed private home observation structure");
}
ClassicFixtureHomeTypes home(std::istream& in) {
    ClassicFixtureHomeTypes result{};result.formation=static_cast<std::uint8_t>(number(in));
    for(auto& value:result.main_types)value=static_cast<std::uint8_t>(number(in));
    for(auto& value:result.reserve_types)value=static_cast<std::uint8_t>(number(in));return result;
}
void private_observations(const char* catalog_path,const char* observations_path) {
    std::ifstream payload(catalog_path,std::ios::binary);require(bool(payload),"Cannot read private fixture catalog");
    const auto c=read_classic_fixture_catalog(payload);require(payload.peek()==std::char_traits<char>::eof(),"Standalone private catalog has trailing data");
    std::ifstream observed(observations_path);require(bool(observed),"Cannot read private home observations");
    token(observed,"CMJFIXTUREHOME1");const auto count=number(observed,100000);require(count>0,"Private home observation scope is empty");
    for(unsigned i=0;i<count;++i) {
        token(observed,"H");const auto stage=static_cast<std::uint8_t>(number(observed));const auto known=number(observed,1);
        const auto e4=static_cast<std::uint8_t>(number(observed));const auto fresh=number(observed,1);
        const auto before=home(observed),expected=home(observed);
        require(same(setup_classic_fixture_home_types(before,stage,known?std::optional<std::uint8_t>{e4}:std::nullopt,c,fresh!=0),expected),
            "Private original home constructor observation differs");
    }
    token(observed,"END");std::string trailing;require(!(observed>>trailing),"Trailing private home observations");
    std::cout<<"PASS private home="<<count<<'\n';
}
}
int main(int argc,char** argv) {
    const std::pair<const char*,void(*)()> tests[]={
        {"reader",reader_keeps_sparse_records_and_ordered_duplicate_overrides},{"bounded_section",reader_consumes_only_the_bounded_section},
        {"wire_rejections",truncated_and_unordered_wire_entries_reject},{"seed_domains",seed_domains_are_checked_without_private_type_tables},
        {"record_domains",bounded_record_shapes_slots_types_and_terminators_are_validated},{"sparse_lookup",stage_lookup_never_substitutes_an_available_team},
        {"fresh_groups",explicit_fresh_constructor_uses_all_four_original_groups},{"advance",advance_resets_only_actual_milestones_and_preserves_other_bytes},
        {"knownness",unknown_previous_and_unconsumed_seed_data_do_not_create_defaults}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    if(failed)return 1;
    try {
        if(argc==4 && std::string(argv[1])=="--private-observations")private_observations(argv[2],argv[3]);
        else if(argc!=1)throw std::invalid_argument("Expected --private-observations CATALOG FILE");
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    return 0;
}
