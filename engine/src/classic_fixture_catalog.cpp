#include "captain/classic_fixture_catalog.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace captain {
namespace {
[[noreturn]] void invalid(const char* message) {throw std::invalid_argument(message);}
void validate_seeds(const std::array<std::uint8_t,46>& seeds) {
    for(std::size_t i=0;i<seeds.size();++i) {
        if(i==11 || i==23 || i==45) {
            if(seeds[i]>3)invalid("Classic home formation seed outside0..3");
        } else if(seeds[i]<1 || seeds[i]>34)invalid("Classic named home type seed outside1..34");
    }
}
void validate_length(std::size_t length) {
    if(length<10 || length>32 || (length&1u))invalid("Classic team record needs an even bounded length10..32");
}
void validate_record(const std::vector<std::uint8_t>& record) {
    validate_length(record.size());
    if((record[0]&15u)>3 || (record[0]>>4)>2 || record.back()!=15)
        invalid("Classic team record has invalid shape or final terminator");
    for(std::size_t i=9;i+1<record.size();i+=2) {
        if(record[i]<1 || record[i]>11)invalid("Classic team override slot outside1..11");
        if(record[i+1]<35 || record[i+1]>117)invalid("Classic team named override outside35..117");
    }
}
std::uint8_t read_byte(std::istream& input) {
    const auto value=input.get();
    if(value==std::char_traits<char>::eof())invalid("Truncated Classic fixture catalog section");
    return static_cast<std::uint8_t>(value);
}
}
void validate_classic_fixture_catalog(const ClassicFixtureCatalog& catalog) {
    validate_seeds(catalog.home_seeds);bool present=false;
    for(const auto& record:catalog.team_records)if(record){validate_record(*record);present=true;}
    if(!present)invalid("Classic fixture catalog needs at least one explicit stage");
}
ClassicFixtureCatalog read_classic_fixture_catalog(std::istream& input) {
    ClassicFixtureCatalog catalog{};
    for(auto& seed:catalog.home_seeds)seed=read_byte(input);
    validate_seeds(catalog.home_seeds);
    const auto count=read_byte(input);
    if(count<1 || count>34)invalid("Classic fixture catalog entry count outside1..34");
    int previous_stage=-1;
    for(unsigned i=0;i<count;++i) {
        const auto stage=read_byte(input),length=read_byte(input);
        if(stage>=catalog.team_records.size() || int(stage)<=previous_stage)
            invalid("Classic fixture catalog stages must be distinct and ascending0..33");
        validate_length(length);std::vector<std::uint8_t> record;record.reserve(length);
        for(unsigned n=0;n<length;++n)record.push_back(read_byte(input));
        validate_record(record);catalog.team_records[stage]=std::move(record);previous_stage=stage;
    }
    validate_classic_fixture_catalog(catalog);return catalog;
}
const std::vector<std::uint8_t>& select_classic_fixture_record(const ClassicFixtureCatalog& catalog,std::uint8_t stage) {
    if(stage>=catalog.team_records.size() || !catalog.team_records[stage])
        invalid("Requested Classic fixture stage has no exported record");
    validate_record(*catalog.team_records[stage]);return *catalog.team_records[stage];
}
ClassicFixtureHomeTypes setup_classic_fixture_home_types(const ClassicFixtureHomeTypes& previous,std::uint8_t stage,
    std::optional<std::uint8_t> actual_highestE4,const ClassicFixtureCatalog& catalog,bool fresh) {
    if(stage>=34)invalid("Classic home construction stage outside0..33");
    if(!fresh) {
        if(!actual_highestE4)invalid("A855 home construction requires the actual retainedE4 byte");
        if(*actual_highestE4>=stage || (stage!=6 && stage!=12 && stage!=16))return previous;
    }
    validate_seeds(catalog.home_seeds);auto out=previous;
    const unsigned offset=stage>=16?24u:stage>=6 && stage<12?12u:0u;
    std::copy_n(catalog.home_seeds.begin()+offset,11,out.main_types.begin());
    if(stage>=16)std::copy_n(catalog.home_seeds.begin()+35,10,out.reserve_types.begin());
    out.formation=catalog.home_seeds[stage>=16?45u:offset+11u];return out;
}
}
