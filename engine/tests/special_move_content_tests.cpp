#include "captain/special_move_content.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
void require(bool condition,const char* message) { if(!condition)throw std::runtime_error(message); }
template<class F> void rejects(F run) {
    try {run();}catch(const std::invalid_argument&){return;}
    throw std::runtime_error("Malformed special move content accepted");
}
captain::SpecialMoveContent fixture() {
    captain::SpecialMoveContent c{};
    c.predicates={9,71,32,6,23,64};
    c.dispatch={{{0,2,3,1}},{{6,5,4}},17,1};
    c.home_keeper.action=3;c.home_keeper.raw_subtype=0;c.home_keeper.eligible[17]=1;
    auto& t=c.types[11];t.first_slot_kind=captain::SpecialMoveFirstSlotKind::field_shot_list;
    for(unsigned i=0;i<6;++i)
        t.slots[i].push_back({static_cast<std::uint8_t>(i+1),i==0?std::optional<std::uint8_t>{std::uint8_t{2}}:std::nullopt,
            static_cast<captain::SpecialMovePredicateKind>(i),i>=2 && i<=4?std::optional<std::uint8_t>{std::uint8_t{53}}:std::nullopt});
    t.slots[0].push_back(t.slots[0][0]);
    c.types[5].first_slot_kind=captain::SpecialMoveFirstSlotKind::keeper_scalar;c.types[5].keeper_subtype=7;
    return c;
}
std::string wire(const captain::SpecialMoveContent& c) {
    std::string s;const auto byte=[&](unsigned value){s.push_back(static_cast<char>(value));};
    const auto& p=c.predicates;
    for(auto b:{p.mode_equal_value,p.pair_home_type,p.flag449_mask,p.excluded_route,p.minimum_story,p.flag448_mask})byte(b);
    for(auto b:c.dispatch.attack_slots)byte(b);for(auto b:c.dispatch.field_defense_slots)byte(b);
    byte(c.dispatch.non_ground_allowed_slots_mask);byte(c.dispatch.scalar_keeper_action);
    byte(c.home_keeper.action);byte(c.home_keeper.raw_subtype);for(auto b:c.home_keeper.eligible)byte(b);
    for(const auto& t:c.types) {
        byte(static_cast<unsigned>(t.first_slot_kind));byte(t.keeper_subtype);
        for(const auto& slot:t.slots) {
            byte(static_cast<unsigned>(slot.size()));
            for(const auto& r:slot) {byte(r.subtype);byte(r.variant.value_or(255));byte(static_cast<unsigned>(r.predicate));byte(r.home_type.value_or(255));}
        }
    }
    return s;
}
}
int main(int argc,char** argv) try {
    using namespace captain;
    if(argc!=1) {
        if(argc!=3 || std::string(argv[1])!="--private-suffix")
            throw std::invalid_argument("Usage: special-move-content-tests [--private-suffix FILE]");
        std::ifstream source(argv[2],std::ios::binary);
        if(!source)throw std::invalid_argument("Unable to open private special move suffix");
        const auto content=read_special_move_content(source);
        if(source.peek()!=std::char_traits<char>::eof() || source.bad())
            throw std::invalid_argument("Trailing or unreadable private special move suffix");
        std::array<unsigned,3> kinds{};unsigned rules=0;
        for(const auto& type:content.types) {
            ++kinds[static_cast<unsigned>(type.first_slot_kind)];
            for(const auto& list:type.slots)rules+=static_cast<unsigned>(list.size());
        }
        std::cout<<"Private special move suffix validated: types="<<content.types.size()
                 <<" empty="<<kinds[0]<<" field="<<kinds[1]<<" scalar="<<kinds[2]<<" rules="<<rules<<'\n';
        return 0;
    }
    const auto c=fixture();validate_special_move_content(c);
    const auto encoded=wire(c);std::istringstream input(encoded+"!");
    const auto parsed=read_special_move_content(input);
    require(wire(parsed)==encoded,"Special move reader changed order, duplicates or operands");
    require(input.get()=='!',"Special move reader consumed the owning reader's trailing byte");
    for(std::size_t size=0;size<encoded.size();++size) {
        std::istringstream truncated(encoded.substr(0,size));rejects([&]{read_special_move_content(truncated);});
    }
    auto bad=c;bad.types[11].first_slot_kind=static_cast<SpecialMoveFirstSlotKind>(3);rejects([&]{validate_special_move_content(bad);});
    bad=c;bad.types[11].slots[0][0].predicate=static_cast<SpecialMovePredicateKind>(6);rejects([&]{validate_special_move_content(bad);});
    for(auto subtype:{0u,64u,255u}) {bad=c;bad.types[11].slots[0][0].subtype=static_cast<std::uint8_t>(subtype);rejects([&]{validate_special_move_content(bad);});}
    bad=c;bad.types[11].slots[0].resize(65,bad.types[11].slots[0][0]);rejects([&]{validate_special_move_content(bad);});
    auto valid=c;valid.types[11].slots[0].resize(64,valid.types[11].slots[0][0]);validate_special_move_content(valid);
    bad=c;bad.types[11].slots[2][0].home_type=std::uint8_t{255};rejects([&]{validate_special_move_content(bad);});
    bad=c;bad.types[11].slots[0][0].variant=std::uint8_t{3};rejects([&]{validate_special_move_content(bad);});
    bad=c;bad.types[11].slots[0][0].home_type=std::uint8_t{1};rejects([&]{validate_special_move_content(bad);});
    for(unsigned slot=2;slot<=4;++slot) {valid=c;valid.types[11].slots[slot][0].home_type.reset();validate_special_move_content(valid);}
    bad=c;bad.types[11].keeper_subtype=1;rejects([&]{validate_special_move_content(bad);});
    bad=c;bad.types[5].keeper_subtype=0;rejects([&]{validate_special_move_content(bad);});
    bad=c;bad.types[5].slots[0]=c.types[11].slots[0];rejects([&]{validate_special_move_content(bad);});
    bad=c;bad.types[0].slots[0]=c.types[11].slots[0];rejects([&]{validate_special_move_content(bad);});
    valid=c;valid.types[5].slots[4]=c.types[11].slots[4];validate_special_move_content(valid);
    for(unsigned index=0;index<7;++index) {
        bad=c;if(index<4)bad.dispatch.attack_slots[index]=7;else bad.dispatch.field_defense_slots[index-4]=7;
        rejects([&]{validate_special_move_content(bad);});
    }
    bad=c;bad.dispatch.attack_slots[1]=bad.dispatch.attack_slots[0];rejects([&]{validate_special_move_content(bad);});
    bad=c;bad.dispatch.non_ground_allowed_slots_mask=128;rejects([&]{validate_special_move_content(bad);});
    bad=c;bad.dispatch.scalar_keeper_action=4;rejects([&]{validate_special_move_content(bad);});
    bad=c;bad.home_keeper.action=4;rejects([&]{validate_special_move_content(bad);});
    bad=c;bad.home_keeper.raw_subtype=64;rejects([&]{validate_special_move_content(bad);});
    bad=c;bad.home_keeper.eligible[3]=2;rejects([&]{validate_special_move_content(bad);});
    valid=c;valid.predicates.pair_home_type=201;valid.types[11].slots[2][0].home_type=std::uint8_t{202};validate_special_move_content(valid);
    bad=c;bad.predicates.flag449_mask=0;rejects([&]{validate_special_move_content(bad);});
    bad=c;bad.predicates.flag448_mask=0;rejects([&]{validate_special_move_content(bad);});
    std::cout<<"Special move content checks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
