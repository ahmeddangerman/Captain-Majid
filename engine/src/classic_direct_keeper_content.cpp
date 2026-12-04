#include "captain/classic_direct_keeper_content.hpp"
#include <cstddef>
#include <stdexcept>

namespace captain {
void validate_classic_direct_keeper_flow_content(const ClassicDirectKeeperFlowContent& content) {
    const auto& first=content.dribble_comparisons[0];
    const auto& second=content.dribble_comparisons[1];
    if(first.table_index!=4 || second.table_index!=5 || !first.range || !second.range ||
        first.thresholds!=second.thresholds)
        throw std::invalid_argument("Direct-keeper comparison rows lost their owning indices, ranges or thresholds");
    // Reuse the numeric consumer's exact policy: descending may include ties,
    // and the final zero guarantees termination. No new curve is exported.
    (void)classify_score(0,first.thresholds);
    if(content.human_keeper_directions.has_value()!=content.dribble_result_thresholds.has_value())
        throw std::invalid_argument("Direct-keeper directions and result thresholds must be jointly present");
    if(content.dribble_result_thresholds) {
        const auto& cuts=*content.dribble_result_thresholds;
        if(cuts[0]<cuts[1] || cuts[1]<cuts[2] || cuts[2]!=0)
            throw std::invalid_argument("Direct-keeper result thresholds must be nonincreasing and end in zero");
    }
}
ClassicDirectKeeperFlowContent read_classic_direct_keeper_flow_content(
    std::istream& input,const std::array<std::uint8_t,4>& owning_thresholds,bool extended) {
    std::array<std::uint8_t,15> wire{};
    const auto size=static_cast<std::streamsize>(extended?15:8);
    try {
        input.read(reinterpret_cast<char*>(wire.data()),size);
        if(input.gcount()!=size || input.bad() ||
            input.rdbuf()->sgetc()!=std::char_traits<char>::eof())
            throw std::invalid_argument("Unexpected direct-keeper flow byte count");
    } catch(const std::ios_base::failure&) {
        throw std::invalid_argument("Unable to read direct-keeper flow content");
    }
    ClassicDirectKeeperFlowContent content{};
    content.human_keeper_menu_headers={wire[0],wire[1]};
    for(std::size_t i=0;i<content.dribble_comparisons.size();++i) {
        const auto start=2u+3u*i;
        if(wire[start+2]>1)
            throw std::invalid_argument("Direct-keeper comparison eligibility must be zero or one");
        content.dribble_comparisons[i]={static_cast<std::uint8_t>(4u+i),wire[start],wire[start+1],
            wire[start+2]!=0,owning_thresholds};
    }
    if(extended) {
        content.human_keeper_directions=std::array<std::uint8_t,4>{{wire[8],wire[9],wire[10],wire[11]}};
        content.dribble_result_thresholds=std::array<std::uint8_t,3>{{wire[12],wire[13],wire[14]}};
    }
    validate_classic_direct_keeper_flow_content(content);
    return content;
}
}
