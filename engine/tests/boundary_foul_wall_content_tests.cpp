#include "captain/boundary_restart_content.hpp"
#include <iostream>
#include <stdexcept>
namespace {
template<class F>void rejects(F run) {
    try{run();}catch(const std::invalid_argument&){return;}
    throw std::runtime_error("Malformed foul-wall provider accepted");
}
}
int main()try {
    const captain::BoundaryFoulWallContent content{{9,250},{240,150,100,0}};
    captain::validate_boundary_foul_wall_content(content);
    auto bad=content;bad.comparison_variation[0]=0;
    rejects([&]{captain::validate_boundary_foul_wall_content(bad);});
    bad=content;bad.thresholds[3]=1;
    rejects([&]{captain::validate_boundary_foul_wall_content(bad);});
    bad=content;bad.thresholds[1]=250;
    rejects([&]{captain::validate_boundary_foul_wall_content(bad);});
    for(const auto pair:{std::array<std::uint8_t,2>{1,0},std::array<std::uint8_t,2>{255,255}}) {
        auto valid=content;valid.comparison_variation=pair;valid.thresholds.fill(0);
        captain::validate_boundary_foul_wall_content(valid);
    }
    std::cout<<"Foul wall content checks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
