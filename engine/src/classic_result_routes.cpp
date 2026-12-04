#include "captain/classic_result_routes.hpp"
#include <stdexcept>

namespace captain {
namespace {
std::uint8_t read_byte(std::istream& input) {
    const auto value=input.get();
    if(value==std::char_traits<char>::eof())throw std::invalid_argument("Truncated Classic result-routes section");
    return static_cast<std::uint8_t>(value);
}
}
void validate_classic_original_result_routes(const ClassicOriginalResultRoutes& content) {
    for(const auto stage:content.loss_destination)if(stage>=34)
        throw std::invalid_argument("Classic loss destination outside34-stage provider");
}
ClassicOriginalResultRoutes read_classic_original_result_routes(std::istream& input) {
    ClassicOriginalResultRoutes result{};
    for(auto& value:result.loss_destination)value=read_byte(input);
    for(auto& value:result.win_event)value=read_byte(input);
    validate_classic_original_result_routes(result);return result;
}

ClassicOriginalResultPlan resolve_classic_original_result_plan(
    std::uint8_t stage,ClassicResultRoute route,const ClassicOriginalResultRoutes& content) {
    if(stage>=34)throw std::invalid_argument("Classic finished stage outside34-stage provider");
    ClassicOriginalResultPlan result{};
    switch(route) {
    case ClassicResultRoute::home_win_scene: {
        result.award=ClassicOriginalCampaignResult::win;
        if(content.win_event[stage]!=0 && stage>=32) {
            result.ending=true;return result;
        }
        result.run_c578=true;
        const auto next=static_cast<std::uint8_t>(stage+1u);
        result.stage26_written=next;result.run_b050=true;
        if(next>=3)result.mode446_written=std::uint8_t{5};
        return result;
    }
    case ClassicResultRoute::loss_scene:
        if(content.loss_destination[stage]>=34)
            throw std::invalid_argument("Consumed Classic loss destination outside34-stage provider");
        result.award=ClassicOriginalCampaignResult::loss;
        result.stage26_written=content.loss_destination[stage];result.run_c578=true;return result;
    case ClassicResultRoute::replay_after_draw:
        if(stage==32)throw std::invalid_argument("Finished-stage32 draw must use its committed advance route");
        return result;
    case ClassicResultRoute::advance_after_draw:
        if(stage!=32)throw std::invalid_argument("Draw advancement requires finished stage32");
        return result;
    }
    throw std::invalid_argument("Unsupported Classic result route");
}
}
