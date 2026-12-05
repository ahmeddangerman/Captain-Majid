#include "captain/classic_penalty_order.hpp"
#include <stdexcept>

namespace captain {
void validate_classic_penalty_kicker_order(const ClassicPenaltyKickerOrder& order) {
    std::array<bool,11> seen{};
    for(const auto id:order.ids) {
        if(id<1 || id>10 || seen[id])
            throw std::invalid_argument("Penalty kicker order needs each home outfield ID exactly once");
        seen[id]=true;
    }
}
ClassicPenaltyKickerOrder complete_classic_penalty_kicker_order(const std::array<std::uint8_t,5>& selected) {
    ClassicPenaltyKickerOrder result{};std::array<bool,11> seen{};unsigned count=0;
    for(const auto id:selected) {
        if(id<1 || id>10 || seen[id])
            throw std::invalid_argument("Penalty selections need five unique home outfield IDs");
        seen[id]=true;result.ids[count++]=id;
    }
    for(std::uint8_t id=1;id<=10;++id)if(!seen[id] && count<result.ids.size())result.ids[count++]=id;
    return result;
}
std::uint8_t classic_penalty_pair_index(std::uint8_t counter616) noexcept {
    return static_cast<std::uint8_t>(counter616>>1u);
}
std::uint8_t select_classic_penalty_order_kicker(const ClassicPenaltyKickerOrder& order,
    std::uint8_t round617,std::uint8_t current_side) {
    validate_classic_penalty_kicker_order(order);
    if(current_side!=0 && current_side!=11)
        throw std::invalid_argument("Penalty kicker selection needs side0 or11");
    const auto pair=static_cast<unsigned>(round617)%10u;
    const auto index=current_side?9u-pair:pair;
    return static_cast<std::uint8_t>(order.ids[index]+current_side);
}
std::uint8_t classic_penalty_order_first_side(std::uint8_t random_e2,
    std::uint8_t incoming_accumulator) noexcept {
    return random_e2&128u?std::uint8_t{11}:incoming_accumulator;
}
}
