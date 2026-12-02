#include "captain/special_move_selection.hpp"
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace captain;
void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
template<class Operation> void rejects(Operation operation) {
    bool rejected=false;try { operation(); } catch (const std::invalid_argument&) { rejected=true; }
    require(rejected,"Malformed special selection was accepted");
}
SpecialMoveContent content() {
    SpecialMoveContent c{};
    c.predicates={29,41,4,13,201,8};
    c.dispatch={{0,1,2,3},{4,5,6},65,0};
    c.home_keeper.action=2;
    return c;
}
SpecialMoveSelectionInput input() {
    SpecialMoveSelectionInput q{};q.raw_type=2;return q;
}
struct OptionalByte {
    std::optional<std::uint8_t> value{};
    OptionalByte()=default;
    OptionalByte(std::uint8_t byte):value(byte){}
};
SpecialMoveRuleContent rule(std::uint8_t subtype, OptionalByte variant={},
    SpecialMovePredicateKind predicate=SpecialMovePredicateKind::always,OptionalByte home={}) {
    return {subtype,variant.value,predicate,home.value};
}
void absolute_home_dependency() {
    auto c=content();c.types[2].slots[3]={rule(1,{},SpecialMovePredicateKind::home_type,7)};
    auto q=input();q.action=3;q.home_types[9]=7;
    require(select_special_move_options(q,c)==std::vector<std::uint8_t>{1},"Absolute home-slot dependency was lost");
    q.home_types.fill(0);
    require(select_special_move_options(q,c).empty(),"The actor identity substituted for an absent home partner");
    q.home_types[0]=7;q.mode446=99;q.flags449=255;
    require(select_special_move_options(q,c)==std::vector<std::uint8_t>{1},"Unowned context affected the roster predicate");
    c.types[2].slots[3]={rule(1,{},SpecialMovePredicateKind::home_type,200)};
    q.home_types[0]=200;
    require(select_special_move_options(q,c)==std::vector<std::uint8_t>{1},"Required roster type was incorrectly constrained to the actor lookup domain");
}
void predicates_use_content_operands() {
    auto c=content();auto& t=c.types[2];t.first_slot_kind=SpecialMoveFirstSlotKind::field_shot_list;
    t.slots[0]={rule(3,0),rule(4,0,SpecialMovePredicateKind::mode_equal),
        rule(5,0,SpecialMovePredicateKind::home_type,7),rule(6,0,SpecialMovePredicateKind::home_pair,7),
        rule(7,0,SpecialMovePredicateKind::flag449_home_type,7),rule(8,0,SpecialMovePredicateKind::route_story_or_flag448)};
    auto q=input();q.mode446=29;q.home_types[0]=7;q.home_types[5]=41;q.flags449=4;q.route621=12;q.story2b=200;q.flags448=8;
    require(select_special_move_options(q,c)==std::vector<std::uint8_t>({3,4,5,6,7,8}),"Predicate operands were replaced by fixed fixture values");
    q.mode446=5;q.flags449=128;q.flags448=1;
    require(select_special_move_options(q,c)==std::vector<std::uint8_t>({3,5,6}),"Mode/flag predicates ignored their private operands");
    q.mode446=29;q.flags449=4;q.story2b=201;
    require(select_special_move_options(q,c)==std::vector<std::uint8_t>({3,4,5,6,7,8}),"Story threshold did not admit its boundary");
    q.route621=13;
    require(select_special_move_options(q,c)==std::vector<std::uint8_t>({3,4,5,6,7}),"Excluded route was not tested before story/flag admission");
    t.slots[0]={rule(3,0,SpecialMovePredicateKind::home_type),rule(4,0,SpecialMovePredicateKind::home_pair),
        rule(5,0,SpecialMovePredicateKind::flag449_home_type)};
    q.home_types.fill(0);q.flags449=0;
    require(select_special_move_options(q,c)==std::vector<std::uint8_t>({3,4}),"Wildcard pair wrongly required its anchor or bypassed a flag gate");
    q.flags449=4;
    require(select_special_move_options(q,c)==std::vector<std::uint8_t>({3,4,5}),"Wildcard flag predicate lost its required mask");
    c.predicates.pair_home_type=199;t.slots[0]={rule(3,0,SpecialMovePredicateKind::home_pair,254)};
    q.home_types[0]=199;q.home_types[1]=254;
    require(select_special_move_options(q,c)==std::vector<std::uint8_t>{3},"Home-pair byte values were treated as actor table indices");
    q.home_types[0]=0;
    require(select_special_move_options(q,c).empty(),"High-byte home pair lost its required anchor");
}
void shot_variant_order_and_duplicates() {
    auto c=content();c.types[2].first_slot_kind=SpecialMoveFirstSlotKind::field_shot_list;
    c.types[2].slots[0]={rule(3,2),rule(8,0),rule(5,0),rule(8,0)};
    auto q=input();
    require(select_special_move_options(q,c)==std::vector<std::uint8_t>({8,5,8}),"Ordered duplicate specials were sorted, deduplicated or given an ordinary row");
    q.ball_variant=2;require(select_special_move_options(q,c)==std::vector<std::uint8_t>{3},"Exact aerial variant filtering failed");
    q.ball_variant=1;require(select_special_move_options(q,c).empty(),"A missing shot variant manufactured a choice");
}
void non_ground_dispatch_dependencies() {
    auto c=content();auto q=input();
    for(unsigned slot=1;slot<7;++slot)c.types[2].slots[slot]={rule(1)};
    for(std::uint8_t action=1;action<4;++action) {
        q.name_space=SpecialMoveNamespace::field_attack;q.action=action;q.ball_variant=0;
        require(select_special_move_options(q,c)==std::vector<std::uint8_t>{1},"Ground action lost its owning slot");
        q.ball_variant=2;q.raw_type=255;
        require(select_special_move_options(q,c).empty(),"Aerial attack bypass consumed an unowned raw type");q.raw_type=2;
    }
    q.name_space=SpecialMoveNamespace::field_defense;
    for(std::uint8_t action=0;action<2;++action) {
        q.action=action;q.ball_variant=0;
        require(select_special_move_options(q,c)==std::vector<std::uint8_t>{1},"Ground defense lost its namespace");
        q.ball_variant=1;q.raw_type=255;
        require(select_special_move_options(q,c).empty(),"Aerial block/tackle read an unconsumed catalog");q.raw_type=2;
    }
    q.action=2;q.ball_variant=2;
    require(select_special_move_options(q,c)==std::vector<std::uint8_t>{1},"Aerial intercept incorrectly bypassed its list");
}
void scalar_namespace_is_tagged() {
    auto c=content();auto& scalar=c.types[2];scalar.first_slot_kind=SpecialMoveFirstSlotKind::keeper_scalar;scalar.keeper_subtype=3;
    scalar.slots[1]={rule(4)};
    auto q=input();q.name_space=SpecialMoveNamespace::keeper;
    require(select_special_move_options(q,c)==std::vector<std::uint8_t>{3},"Keeper scalar was treated as a field pointer");
    q.action=3;q.raw_type=255;
    require(select_special_move_options(q,c).empty(),"Fourth keeper action consumed an inactive scalar lookup");
    c.dispatch.scalar_keeper_action=3;q.raw_type=2;
    require(select_special_move_options(q,c)==std::vector<std::uint8_t>{3},"Scalar keeper action was fixed instead of read from content");
    c.dispatch.scalar_keeper_action=0;q.action=0;
    q.name_space=SpecialMoveNamespace::field_attack;rejects([&]{select_special_move_options(q,c);});
    q.action=1;require(select_special_move_options(q,c)==std::vector<std::uint8_t>{4},"Scalar slot incorrectly invalidated unrelated field slots");
    c.types[3].first_slot_kind=SpecialMoveFirstSlotKind::field_shot_list;c.types[3].slots[0]={rule(5,0)};
    q.raw_type=3;q.action=0;q.name_space=SpecialMoveNamespace::keeper;rejects([&]{select_special_move_options(q,c);});
    for(const auto action:{std::uint8_t{1},std::uint8_t{2}}) {
        q.action=action;q.raw_type=255;
        require(select_special_move_options(q,c).empty(),"Inactive keeper action read the first group word");
    }
    q.action=0;q.raw_type=4;
    require(select_special_move_options(q,c).empty(),"Empty shared slot manufactured a scalar");
    q.name_space=SpecialMoveNamespace::field_attack;
    require(select_special_move_options(q,c).empty(),"Empty shared slot manufactured a shot list");
}
void home_keeper_menu_is_not_scalar_lookup() {
    auto c=content();c.home_keeper.eligible[9]=1;
    const auto choice=home_keeper_special_choice(9,c);
    require(choice && choice->action==2 && choice->raw_subtype==0,"Human keeper choice did not use typed eligibility/action/subtype");
    require(!home_keeper_special_choice(8,c),"An unlisted raw keeper gained a special menu action");
    auto q=input();q.raw_type=9;q.action=2;q.name_space=SpecialMoveNamespace::keeper;
    require(select_special_move_options(q,c).empty(),"Human action2 was conflated with scalar catalog selection");
}
void raw_chooser_clamps_and_returns_without_cost() {
    const auto opened=start_raw_special_move_chooser({7,3,7});
    require(opened.cursor==0 && !opened.result,"Raw chooser did not begin at ordinary0");
    const auto bottom=poll_raw_special_move_chooser(poll_raw_special_move_chooser(poll_raw_special_move_chooser(opened,4),4),4);
    require(poll_raw_special_move_chooser(bottom,4).cursor==3,"Raw chooser wrapped below the last special");
    require(poll_raw_special_move_chooser(opened,8).cursor==0,"Raw chooser wrapped above ordinary0");
    const auto first=poll_raw_special_move_chooser(opened,4);
    require(poll_raw_special_move_chooser(first,12).cursor==0,"Up did not precede Down");
    const auto chosen=poll_raw_special_move_chooser(bottom,136);
    require(chosen.cursor==2 && chosen.result==3,"Direction did not precede confirmation");
    require(poll_raw_special_move_chooser(first,192).result==7,"A did not precede B");
    require(poll_raw_special_move_chooser(first,64).result==128,"B did not return actual cancellation128");
    const auto ordinary=poll_raw_special_move_chooser(opened,128);
    require(ordinary.result && *ordinary.result==0,"Ordinary0 was confused with no result");
    rejects([&]{poll_raw_special_move_chooser(chosen,4);});rejects([&]{poll_raw_special_move_chooser(ordinary,128);});
    require(first.cursor==1 && !first.result,"Raw chooser mutated its input");
}
void malformed_queries_and_terminal_states() {
    auto c=content();auto q=input();
    require(select_special_move_options(q,c).empty(),"Empty valid query did not return an empty catalog");
    q.raw_type=255;rejects([&]{select_special_move_options(q,c);});
    q=input();q.action=4;rejects([&]{select_special_move_options(q,c);});
    q=input();q.name_space=static_cast<SpecialMoveNamespace>(255);rejects([&]{select_special_move_options(q,c);});
    rejects([&]{home_keeper_special_choice(255,c);});
    rejects([&]{start_raw_special_move_chooser({});});rejects([&]{start_raw_special_move_chooser({0});});
    auto bad=start_raw_special_move_chooser({3});bad.cursor=2;
    rejects([&]{poll_raw_special_move_chooser(bad,128);});
    require(bad.cursor==2 && !bad.result,"Rejected raw chooser mutated its input");
}
}
int main() {
    unsigned failures=0;
    const auto run=[&](const char* name,auto test){try{test();std::cout<<"PASS "<<name<<'\n';}
        catch(const std::exception& error){++failures;std::cerr<<"FAIL "<<name<<": "<<error.what()<<'\n';}};
    run("absolute_home",absolute_home_dependency);run("predicate_operands",predicates_use_content_operands);
    run("ordered_variants",shot_variant_order_and_duplicates);run("aerial_bypass",non_ground_dispatch_dependencies);
    run("scalar_namespace",scalar_namespace_is_tagged);run("human_keeper",home_keeper_menu_is_not_scalar_lookup);
    run("raw_chooser",raw_chooser_clamps_and_returns_without_cost);run("malformed",malformed_queries_and_terminal_states);
    return failures?1:0;
}
