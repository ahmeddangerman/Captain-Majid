#include "captain/classic_progression_content.hpp"
#include "captain/shot_content.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using namespace captain;
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
template<class F> void rejects(F operation) {
    bool rejected=false;try{operation();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Malformed progression provider was accepted");
}
ClassicProgressionContent fixture() {
    ClassicProgressionContent c{};
    for(unsigned n=0;n<64;++n)c.levels.thresholds[n]=static_cast<std::uint16_t>(n*1000u);
    for(unsigned row=0;row<3;++row)for(unsigned n=0;n<10;++n)
        c.xp_remaps.source_slots[row][n]=static_cast<std::uint8_t>((n+row)%10u);
    for(unsigned n=0;n<34;++n)c.campaign_by_stage[n]=static_cast<std::uint8_t>((n/2u)%3u);
    return c;
}
std::string wire(const ClassicProgressionContent& c) {
    std::string out;
    for(const auto value:c.levels.thresholds){out.push_back(static_cast<char>(value));out.push_back(static_cast<char>(value>>8u));}
    for(const auto& row:c.xp_remaps.source_slots)for(const auto value:row)out.push_back(static_cast<char>(value));
    for(const auto value:c.campaign_by_stage)out.push_back(static_cast<char>(value));return out;
}
void exact_reader_leaves_the_parent_suffix() {
    const auto c=fixture();validate_classic_progression_content(c);const auto raw=wire(c);
    require(raw.size()==192,"Synthetic progression wire size differs");std::istringstream in(raw+"!");
    const auto restored=read_classic_progression_content(in);
    require(wire(restored)==raw && restored.levels.thresholds[63]==63000 && in.get()=='!',
        "Progression reader changed byte order or consumed parent data");
}
void truncations_and_invalid_thresholds_reject() {
    const auto raw=wire(fixture());
    for(std::size_t length=0;length<raw.size();++length) {
        std::istringstream in(raw.substr(0,length));rejects([&]{(void)read_classic_progression_content(in);});
    }
    for(unsigned kind=0;kind<3;++kind) {
        auto c=fixture();if(kind==0)c.levels.thresholds[0]=1;
        if(kind==1)c.levels.thresholds[10]=c.levels.thresholds[9];
        if(kind==2)c.levels.thresholds[20]=0;
        rejects([&]{validate_classic_progression_content(c);});
    }
}
void bounds_use_normalized_sources_and_all_three_campaigns() {
    auto c=fixture();c.xp_remaps.source_slots[2].fill(9);validate_classic_progression_content(c);
    for(unsigned row=0;row<3;++row) {
        auto bad=c;bad.xp_remaps.source_slots[row][9]=10;
        rejects([&]{validate_classic_progression_content(bad);});
    }
    for(unsigned stage=0;stage<34;++stage) {
        auto bad=c;bad.campaign_by_stage[stage]=3;
        rejects([&]{validate_classic_progression_content(bad);});
    }
    std::istringstream in(wire(c));require(wire(read_classic_progression_content(in))==wire(c),
        "Duplicate normalized remap sources were discarded");
}
}
int main(int argc,char** argv) try {
    if(argc==3) {
        std::ifstream in(argv[2],std::ios::binary);if(!in)throw std::invalid_argument("Unable to open private content");
        const std::string option=argv[1];
        if(option=="--private-suffix") {
            (void)captain::read_classic_progression_content(in);
            if(in.peek()!=std::char_traits<char>::eof())throw std::invalid_argument("Trailing private progression suffix");
        } else if(option=="--private-pack") {
            const auto content=captain::load_shot_content(in);
            require(bool(content.classic_progression),"Pack has no progression provider");
        } else throw std::invalid_argument("Unknown private content option");
        std::cout<<"Private progression content validated\n";return 0;
    }
    if(argc!=1)throw std::invalid_argument("Usage: classic-progression-content-tests [--private-suffix|--private-pack FILE]");
    exact_reader_leaves_the_parent_suffix();truncations_and_invalid_thresholds_reject();
    bounds_use_normalized_sources_and_all_three_campaigns();
    std::cout<<"Classic progression content: 3 groups passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
