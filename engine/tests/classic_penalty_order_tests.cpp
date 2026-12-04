#include "captain/classic_penalty_order.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
template<class F> void rejects(F run) {
    bool rejected=false;try{run();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Malformed penalty order input was accepted");
}
ClassicPenaltyKickerOrder order() {return {{{2,8,4,10,6,1,3,5,7,9}}};}
void completion_retains_the_chosen_five_then_uses_every_remaining_player() {
    const std::array<std::uint8_t,5> selected{2,8,4,10,6};const auto unchanged=selected;
    const auto result=complete_classic_penalty_kicker_order(selected);
    require(result.ids==std::array<std::uint8_t,10>{2,8,4,10,6,1,3,5,7,9},
        "Order completion sorted the chosen prefix or omitted the remaining five");
    require(selected==unchanged,"Order completion mutated the caller's selections");
    require(complete_classic_penalty_kicker_order({3,5,7,9,1}).ids==
        std::array<std::uint8_t,10>{3,5,7,9,1,2,4,6,8,10},
        "Order completion depends on one particular selected prefix");
    validate_classic_penalty_kicker_order(result);
}
void selector_uses_all_ten_and_reverses_the_same_order_for_away() {
    struct Row{std::uint8_t round,home,away;};
    constexpr Row rows[]={{0,2,20},{1,8,18},{4,6,12},{5,1,17},{9,9,13},
        {10,2,20},{11,8,18},{19,9,13},{20,2,20},{21,8,18},{127,5,15},{255,1,17}};
    const auto original=order();
    for(const auto& row:rows) {
        require(select_classic_penalty_order_kicker(original,row.round,0)==row.home,
            "Home selector repeated five slots or used the raw round as an array offset");
        require(select_classic_penalty_order_kicker(original,row.round,11)==row.away,
            "Away selector used a separate order, failed reversal, or missed the11 offset");
    }
    require(original.ids==order().ids,"Kicker selection mutated the retained order");
}
void physical_counter_is_shifted_before_the_ten_slot_selector() {
    struct Row{std::uint8_t counter,pair;};
    constexpr Row rows[]={{0,0},{1,0},{2,1},{3,1},{19,9},{20,10},{21,10},{254,127},{255,127}};
    for(const auto& row:rows)require(classic_penalty_pair_index(row.counter)==row.pair,
        "Physical616 was reduced modulo ten too early or failed its unsigned right shift");
    const auto actual=order();
    require(select_classic_penalty_order_kicker(actual,classic_penalty_pair_index(10),0)==1 &&
        select_classic_penalty_order_kicker(actual,classic_penalty_pair_index(10),11)==17,
        "The sixth kick pair restarted the provisional five-player order");
}
void opening_bit_branch_preserves_the_actual_incoming_accumulator() {
    struct Row{std::uint8_t random,incoming,side;};
    constexpr Row rows[]={{0,0,0},{127,0,0},{128,0,11},{255,0,11},
        {1,11,11},{127,37,37},{128,37,11},{64,255,255},{192,255,11}};
    for(const auto& row:rows)require(classic_penalty_order_first_side(row.random,row.incoming)==row.side,
        "Opening BIT/BPL invented home0 rather than preserving incoming A");
}
void malformed_selected_prefixes_reject_without_mutating_the_input() {
    const std::array<std::uint8_t,5> valid{2,8,4,10,6};
    for(unsigned slot=0;slot<valid.size();++slot)for(const auto invalid:{0u,11u,255u}) {
        auto input=valid;input[slot]=static_cast<std::uint8_t>(invalid);const auto unchanged=input;
        rejects([&]{(void)complete_classic_penalty_kicker_order(input);});
        require(input==unchanged,"Rejected selection changed the caller's chosen prefix");
    }
    for(unsigned first=0;first<valid.size();++first)for(unsigned second=first+1;second<valid.size();++second) {
        auto duplicate=valid;duplicate[second]=duplicate[first];
        rejects([&]{(void)complete_classic_penalty_kicker_order(duplicate);});
    }
}
void malformed_orders_and_sides_reject_before_returning_a_kicker() {
    validate_classic_penalty_kicker_order(order());
    for(unsigned slot=0;slot<10;++slot)for(const auto invalid:{0u,11u,255u}) {
        auto bad=order();bad.ids[slot]=static_cast<std::uint8_t>(invalid);const auto unchanged=bad.ids;
        rejects([&]{validate_classic_penalty_kicker_order(bad);});
        rejects([&]{(void)select_classic_penalty_order_kicker(bad,255,0);});
        require(bad.ids==unchanged,"Malformed order rejection changed its retained bytes");
    }
    auto duplicate=order();duplicate.ids[9]=duplicate.ids[0];
    rejects([&]{validate_classic_penalty_kicker_order(duplicate);});
    rejects([&]{(void)select_classic_penalty_order_kicker(duplicate,0,11);});
    for(const auto invalid:{1u,10u,12u,255u})
        rejects([&]{(void)select_classic_penalty_order_kicker(order(),0,static_cast<std::uint8_t>(invalid));});
}
void private_observations(const char* path) {
    std::ifstream input(path);require(bool(input),"Private penalty observations unavailable");
    const auto number=[&](unsigned maximum){unsigned v=0;require(bool(input>>v) && v<=maximum,"Invalid private penalty observation");return v;};
    const auto byte=[&](){return static_cast<std::uint8_t>(number(255));};
    const auto orders=number(1000000);
    for(unsigned i=0;i<orders;++i) {
        std::array<std::uint8_t,5> selected{};for(auto& id:selected)id=byte();
        ClassicPenaltyKickerOrder expected{};for(auto& id:expected.ids)id=byte();
        require(complete_classic_penalty_kicker_order(selected).ids==expected.ids,"Original order menu output mismatch");
    }
    const auto selectors=number(1000000);
    for(unsigned i=0;i<selectors;++i) {
        ClassicPenaltyKickerOrder actual{};for(auto& id:actual.ids)id=byte();
        const auto round=byte(),side=byte(),expected=byte();
        require(select_classic_penalty_order_kicker(actual,round,side)==expected,"Original9623 kicker helper mismatch");
    }
    const auto pairs=number(1000000);
    for(unsigned i=0;i<pairs;++i){const auto counter=byte(),expected=byte();require(classic_penalty_pair_index(counter)==expected,"Original9611 pair index mismatch");}
    const auto openings=number(1000000);
    for(unsigned i=0;i<openings;++i){const auto random=byte(),incoming=byte(),expected=byte();require(classic_penalty_order_first_side(random,incoming)==expected,"Original95F5 incoming A branch mismatch");}
    input>>std::ws;require(input.eof(),"Trailing private penalty observations");
    std::cout<<"Private penalty observations passed: orders="<<orders<<" selectors="<<selectors
        <<" pairs="<<pairs<<" openings="<<openings<<'\n';
}
}
int main(int argc,char** argv)try {
    if(argc!=1) {
        require(argc==3 && std::string(argv[1])=="--private-observations","Usage: classic-penalty-order-tests [--private-observations FILE]");
        private_observations(argv[2]);return 0;
    }
    const std::pair<const char*,void(*)()> tests[]={
        {"complete",completion_retains_the_chosen_five_then_uses_every_remaining_player},
        {"selector",selector_uses_all_ten_and_reverses_the_same_order_for_away},
        {"physical_counter",physical_counter_is_shifted_before_the_ten_slot_selector},
        {"incoming_a",opening_bit_branch_preserves_the_actual_incoming_accumulator},
        {"selected_bounds",malformed_selected_prefixes_reject_without_mutating_the_input},
        {"order_bounds",malformed_orders_and_sides_reject_before_returning_a_kicker}};
    unsigned failures=0;
    for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& error){++failures;std::cerr<<"FAIL "<<test.first<<": "<<error.what()<<'\n';}
    return failures?1:0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
