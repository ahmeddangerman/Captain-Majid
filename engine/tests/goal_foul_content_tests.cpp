#include "captain/goal_foul_content.hpp"
#include <iostream>
#include <stdexcept>

namespace {
template<class F> void rejects(F run) {
    try {run();}catch(const std::invalid_argument&){return;}
    throw std::runtime_error("Malformed goal-foul content accepted");
}
captain::GoalFoulContent fixture() {
    captain::GoalFoulContent c{};
    c.opponent_thresholds={{{200,100,0},{190,90,0}}};
    for(unsigned i=0;i<3;++i) {
        c.attack_skill_selectors[i]={static_cast<std::uint8_t>(i+1),255,255};
        c.keeper_skill_selectors[i]=static_cast<std::uint8_t>(23+i);
        c.attack_moves[i]={255,255,255,255};c.keeper_moves[i]={254,254,254,254};
    }
    c.comparison_variation={1,255};
    return c;
}
}
int main() try {
    const auto c=fixture();captain::validate_goal_foul_content(c);
    for(unsigned side=0;side<2;++side) {
        auto bad=c;bad.opponent_thresholds[side][2]=1;
        rejects([&]{captain::validate_goal_foul_content(bad);});
        bad=c;bad.opponent_thresholds[side][1]=255;
        rejects([&]{captain::validate_goal_foul_content(bad);});
    }
    for(unsigned i=0;i<3;++i) {
        for(auto value:{0u,31u,254u,255u}) {
            auto bad=c;bad.attack_skill_selectors[i][0]=static_cast<std::uint8_t>(value);
            rejects([&]{captain::validate_goal_foul_content(bad);});
        }
        for(auto value:{0u,22u,31u,255u}) {
            auto bad=c;bad.keeper_skill_selectors[i]=static_cast<std::uint8_t>(value);
            rejects([&]{captain::validate_goal_foul_content(bad);});
        }
        auto bad=c;bad.attack_skill_selectors[i][1]=31;
        rejects([&]{captain::validate_goal_foul_content(bad);});
        auto valid=c;valid.attack_skill_selectors[i]={30,1,30};valid.keeper_skill_selectors[i]=30;
        captain::validate_goal_foul_content(valid);
    }
    auto bad=c;bad.comparison_variation[0]=0;
    rejects([&]{captain::validate_goal_foul_content(bad);});
    std::cout<<"Goal foul content checks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
