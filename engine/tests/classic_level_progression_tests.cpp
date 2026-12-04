#include "captain/classic_level_progression.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F> void rejects(F run) {
    try{run();}catch(const std::invalid_argument&){return;}
    throw std::runtime_error("Malformed level progression content accepted");
}
captain::ClassicLevelProgressionContent fixture(unsigned step=1000) {
    captain::ClassicLevelProgressionContent content{};
    for(unsigned i=0;i<content.thresholds.size();++i)
        content.thresholds[i]=static_cast<std::uint16_t>(i*step);
    return content;
}
}
int main(int argc,char** argv)try {
    using namespace captain;
    if(argc!=1) {
        require(argc==3 && std::string(argv[1])=="--private-observations","Usage: classic-level-progression-tests [--private-observations FILE]");
        std::ifstream input(argv[2]);require(bool(input),"Private observations unavailable");
        const auto value=[&](unsigned maximum) {
            unsigned v=0;require(bool(input>>v) && v<=maximum,"Invalid private observation value");return v;
        };
        ClassicLevelProgressionContent actual{};
        for(auto& threshold:actual.thresholds)threshold=static_cast<std::uint16_t>(value(65535));
        const auto lookups=value(1000000);
        for(unsigned i=0;i<lookups;++i) {
            const auto xp=static_cast<std::uint16_t>(value(65535));const auto level=value(63);
            require(classic_level_for_experience(xp,actual)==level,"Private original XP lookup mismatch");
        }
        const auto assignments=value(1000000);
        for(unsigned i=0;i<assignments;++i) {
            const auto old=static_cast<std::uint8_t>(value(255));const auto xp=static_cast<std::uint16_t>(value(65535));
            const auto level=value(63);const auto changed=value(1);
            const auto result=assign_classic_level(old,xp,actual);
            require(result.level==level && result.changed==bool(changed),"Private original equality assignment mismatch");
        }
        input>>std::ws;require(input.eof(),"Trailing private observations");
        std::cout<<"Private original level checks passed: lookups="<<lookups<<" assignments="<<assignments<<'\n';return 0;
    }
    const auto content=fixture();validate_classic_level_progression_content(content);
    for(unsigned xp=0;xp<=65535;++xp)
        require(classic_level_for_experience(static_cast<std::uint16_t>(xp),content)==std::min(63u,xp/1000),
                "Level lookup disagrees with exhaustive synthetic XP oracle");
    auto word_edges=fixture(257);word_edges.thresholds.back()=65535;
    for(unsigned level=0;level<word_edges.thresholds.size();++level) {
        const auto threshold=word_edges.thresholds[level];
        require(classic_level_for_experience(threshold,word_edges)==level,"Threshold equality must admit its level");
        if(level)require(classic_level_for_experience(static_cast<std::uint16_t>(threshold-1),word_edges)==level-1,"Low-byte borrow changed threshold lookup");
    }
    require(classic_level_for_experience(65534,word_edges)==62,"Largest XP boundary admitted final threshold early");
    require(classic_level_for_experience(65535,word_edges)==63,"Maximum XP word overflowed or read beyond level63");
    for(unsigned previous=0;previous<=255;++previous) {
        for(auto xp:{0u,1000u,65535u}) {
            const auto expected=static_cast<std::uint8_t>(std::min(63u,xp/1000));
            const auto result=assign_classic_level(static_cast<std::uint8_t>(previous),static_cast<std::uint16_t>(xp),content);
            require(result.level==expected && result.changed==(previous!=expected),"Assignment must compare full old byte for equality, including lowering");
        }
    }
    for(unsigned index=0;index<content.thresholds.size();++index) {
        auto bad=content;
        if(!index)bad.thresholds[0]=1;
        else bad.thresholds[index]=bad.thresholds[index-1];
        const auto unchanged=bad.thresholds;
        rejects([&]{validate_classic_level_progression_content(bad);});
        rejects([&]{classic_level_for_experience(0,bad);});
        rejects([&]{assign_classic_level(255,65535,bad);});
        require(bad.thresholds==unchanged,"Rejected progression changed caller content");
    }
    auto descending=content;descending.thresholds[31]=static_cast<std::uint16_t>(descending.thresholds[30]-1);
    rejects([&]{validate_classic_level_progression_content(descending);});
    std::cout<<"Classic level progression checks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
