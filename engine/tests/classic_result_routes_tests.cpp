#include "captain/classic_result_routes.hpp"
#include <array>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
template<class F> void rejects(F run) {
    bool rejected=false;try{run();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Invalid consumed result-route input was accepted");
}
ClassicOriginalResultRoutes fixture() {
    ClassicOriginalResultRoutes result{};
    for(unsigned i=0;i<34;++i) {
        result.loss_destination[i]=static_cast<std::uint8_t>((3*i+5)%34);
        result.win_event[i]=static_cast<std::uint8_t>((17*i+129)%256);
    }
    return result;
}
std::string wire(const ClassicOriginalResultRoutes& routes) {
    std::string result;for(const auto value:routes.loss_destination)result.push_back(static_cast<char>(value));
    for(const auto value:routes.win_event)result.push_back(static_cast<char>(value));return result;
}
void reader_preserves_all_opaque_event_bytes_and_exact_boundaries() {
    auto routes=fixture();routes.win_event[0]=0;routes.win_event[1]=255;
    std::string raw=wire(routes);raw.push_back(static_cast<char>(0xa5));
    std::istringstream input(raw,std::ios::binary);const auto parsed=read_classic_original_result_routes(input);
    require(parsed.loss_destination==routes.loss_destination && parsed.win_event==routes.win_event && input.get()==0xa5,
        "Result-route reader normalized event bytes or consumed an enclosing section");
}
void malformed_bounded_provider_rejects() {
    const auto routes=fixture();validate_classic_original_result_routes(routes);const auto raw=wire(routes);
    for(std::size_t count=0;count<raw.size();++count) {
        std::istringstream input(raw.substr(0,count),std::ios::binary);
        rejects([&]{(void)read_classic_original_result_routes(input);});
    }
    for(const auto value:{34,255}) {
        auto bad=routes;bad.loss_destination[17]=static_cast<std::uint8_t>(value);
        rejects([&]{validate_classic_original_result_routes(bad);});
    }
    auto opaque=routes;opaque.win_event.fill(255);validate_classic_original_result_routes(opaque);
}
void win_uses_old_stage_then_c578_increment_b050_and_mode_threshold() {
    auto routes=fixture();routes.win_event.fill(0);
    for(const auto stage:{0,1,2,5,11,15,31,32,33}) {
        const auto p=resolve_classic_original_result_plan(static_cast<std::uint8_t>(stage),ClassicResultRoute::home_win_scene,routes);
        require(p.award==ClassicOriginalCampaignResult::win && p.stage26_written==stage+1 && !p.ending && p.run_c578 && p.run_b050,
            "Normal win omitted old-stage award or original transition operations");
        require(p.mode446_written==(stage+1>=3?std::optional<std::uint8_t>{std::uint8_t{5}}:std::nullopt),
            "Mode5 was forced before the owning new-stage threshold");
    }
    routes.win_event[31]=255;const auto p=resolve_classic_original_result_plan(31,ClassicResultRoute::home_win_scene,routes);
    require(!p.ending && p.stage26_written==32 && p.run_c578 && p.run_b050,
        "A nonzero event before stage32 incorrectly became the ending");
}
void ending_requires_event_and_retains_stage_without_next_fixture_operations() {
    auto routes=fixture();routes.win_event[32]=1;routes.win_event[33]=255;
    for(const auto stage:{32,33}) {
        const auto p=resolve_classic_original_result_plan(static_cast<std::uint8_t>(stage),ClassicResultRoute::home_win_scene,routes);
        require(p.award==ClassicOriginalCampaignResult::win && p.ending && !p.stage26_written && !p.run_c578 && !p.run_b050 && !p.mode446_written,
            "Ending advanced stage or executed next-fixture operations");
    }
}
void loss_uses_exact_supplied_destination_including_zero_and_same_stage() {
    auto routes=fixture();routes.loss_destination[0]=0;routes.loss_destination[1]=33;
    for(unsigned stage=0;stage<34;++stage) {
        const auto p=resolve_classic_original_result_plan(static_cast<std::uint8_t>(stage),ClassicResultRoute::loss_scene,routes);
        require(p.award==ClassicOriginalCampaignResult::loss && p.stage26_written==routes.loss_destination[stage] &&
            p.run_c578 && !p.run_b050 && !p.ending && !p.mode446_written,
            "Loss invented a retry, remap, mode store, or omitted an exact destination store");
    }
}
void draw_routes_do_not_repeat_awards_or_committed_stage_advance() {
    // Full route reachability belongs to the period dispatcher. This helper
    // checks the already resolved route's stage shape without copying policy.
    for(const auto stage:{0,6,7,8,9,10,22,31,33}) {
        const auto p=resolve_classic_original_result_plan(static_cast<std::uint8_t>(stage),ClassicResultRoute::replay_after_draw,{});
        require(!p.award && !p.stage26_written && !p.ending && !p.run_c578 && !p.run_b050 && !p.mode446_written,
            "Replay draw consumed result provider or invented a transition");
    }
    const auto p=resolve_classic_original_result_plan(32,ClassicResultRoute::advance_after_draw,{});
    require(!p.award && !p.stage26_written && !p.ending && !p.run_c578 && !p.run_b050 && !p.mode446_written,
        "Advance draw repeated the already committed32->33 stage store");
}
void malformed_route_stage_and_consumed_loss_destination_reject() {
    const auto routes=fixture();(void)resolve_classic_original_result_plan(0,ClassicResultRoute::home_win_scene,routes);
    for(const auto stage:{34,255})rejects([&]{(void)resolve_classic_original_result_plan(static_cast<std::uint8_t>(stage),ClassicResultRoute::loss_scene,routes);});
    rejects([&]{(void)resolve_classic_original_result_plan(0,static_cast<ClassicResultRoute>(255),routes);});
    rejects([&]{(void)resolve_classic_original_result_plan(32,ClassicResultRoute::replay_after_draw,routes);});
    for(const auto stage:{0,6,22,33})rejects([&]{(void)resolve_classic_original_result_plan(static_cast<std::uint8_t>(stage),ClassicResultRoute::advance_after_draw,routes);});
    auto bad=routes;bad.loss_destination[3]=34;
    rejects([&]{(void)resolve_classic_original_result_plan(3,ClassicResultRoute::loss_scene,bad);});
}
int number(std::istream& input,int minimum,int maximum) {
    int value=0;require(bool(input>>value) && value>=minimum && value<=maximum,"Malformed private result-plan number");return value;
}
void token(std::istream& input,const char* expected) {
    std::string actual;require(bool(input>>actual) && actual==expected,"Malformed private result-plan structure");
}
void private_observations(const char* content_file,const char* observations_file) {
    std::ifstream payload(content_file,std::ios::binary);require(bool(payload),"Cannot read private result-routes provider");
    const auto routes=read_classic_original_result_routes(payload);
    require(payload.peek()==std::char_traits<char>::eof(),"Standalone result-routes provider has trailing data");
    std::ifstream input(observations_file);require(bool(input),"Cannot read private result-plan observations");
    token(input,"CMJRESULTPLAN1");const auto count=number(input,1,100000);
    std::set<std::string> identifiers;unsigned comparisons=0;
    for(int i=0;i<count;++i) {
        token(input,"P");std::string identifier;require(bool(input>>identifier) && identifiers.insert(identifier).second,
            "Missing or duplicate private result-plan identifier");
        const auto stage=static_cast<std::uint8_t>(number(input,0,255));
        const auto route=static_cast<ClassicResultRoute>(number(input,0,3));
        const auto mask=static_cast<unsigned>(number(input,1,63));
        const std::array<int,6> expected{number(input,-1,1),number(input,-1,255),number(input,0,1),
            number(input,0,1),number(input,0,1),number(input,-1,255)};
        const auto result=resolve_classic_original_result_plan(stage,route,routes);
        const std::array<int,6> actual{result.award?static_cast<int>(*result.award):-1,
            result.stage26_written?static_cast<int>(*result.stage26_written):-1,result.ending?1:0,
            result.run_c578?1:0,result.run_b050?1:0,result.mode446_written?static_cast<int>(*result.mode446_written):-1};
        for(unsigned field=0;field<actual.size();++field)if(mask&(1u<<field)) {
            ++comparisons;if(actual[field]!=expected[field])
                throw std::runtime_error("Private result-plan differs at "+identifier+" field "+std::to_string(field));
        }
    }
    token(input,"END");std::string extra;require(!(input>>extra),"Trailing private result-plan observations");
    std::cout<<"PASS private result-plan="<<count<<" fields="<<comparisons<<'\n';
}
}
int main(int argc,char** argv) {
    const std::pair<const char*,void(*)()> tests[]={
        {"reader",reader_preserves_all_opaque_event_bytes_and_exact_boundaries},
        {"malformed_provider",malformed_bounded_provider_rejects},
        {"normal_win",win_uses_old_stage_then_c578_increment_b050_and_mode_threshold},
        {"ending",ending_requires_event_and_retains_stage_without_next_fixture_operations},
        {"loss",loss_uses_exact_supplied_destination_including_zero_and_same_stage},
        {"draw",draw_routes_do_not_repeat_awards_or_committed_stage_advance},
        {"malformed_plan",malformed_route_stage_and_consumed_loss_destination_reject}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& error){++failed;std::cerr<<"FAIL "<<test.first<<": "<<error.what()<<'\n';}
    if(failed)return 1;
    try {
        if(argc==4 && std::string(argv[1])=="--private-observations")private_observations(argv[2],argv[3]);
        else if(argc!=1)throw std::invalid_argument("Expected --private-observations ROUTES68 FILE");
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
    return 0;
}
