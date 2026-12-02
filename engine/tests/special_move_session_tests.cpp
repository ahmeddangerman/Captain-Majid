#include "captain/special_move_session.hpp"
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace captain;
void require(bool ok,const char* message) { if(!ok)throw std::runtime_error(message); }
template<class Operation> void rejects(Operation operation) {
    bool rejected=false;try { operation(); }catch(const std::invalid_argument&) { rejected=true; }
    require(rejected,"Malformed or repeated menu operation was accepted");
}
SpecialMoveContent content() {
    SpecialMoveContent c{};
    c.predicates={29,41,4,13,201,8};
    c.dispatch={{0,1,2,3},{4,5,6},65,0};c.home_keeper.action=2;
    c.types[2].first_slot_kind=SpecialMoveFirstSlotKind::field_shot_list;
    c.types[2].slots[0]={{5,{},SpecialMovePredicateKind::home_type,std::uint8_t{7}},
        {3,{},SpecialMovePredicateKind::always,{}}};
    for(unsigned slot=1;slot<7;++slot)
        c.types[2].slots[slot]={{5,{},SpecialMovePredicateKind::always,{}}};
    c.types[8].first_slot_kind=SpecialMoveFirstSlotKind::keeper_scalar;
    c.types[8].keeper_subtype=2;
    return c;
}
SpecialMoveSelectionInput query() {
    SpecialMoveSelectionInput q{};q.raw_type=2;q.home_types[9]=7;return q;
}
SpecialMoveMenuState opened(SpecialMoveNamespace ns=SpecialMoveNamespace::field_attack,
    std::uint8_t action=0) {
    auto q=query();q.name_space=ns;q.action=action;
    return begin_special_move_menu(6,q,content());
}
SpecialMoveMenuState returned(std::uint8_t pressed=128) {
    return poll_special_move_menu(opened(),pressed);
}
std::vector<FieldDefenseMove> rows() {
    std::vector<FieldDefenseMove> r(6);
    r[0]={11,23,80,24}; // rawcost80, flags3; skill is not used by inspection
    r[2]={19,27,90,40}; // rawcost90, flags5
    r[3]={37,29,200,33}; // rawcost456, flags4
    r[5]={83,31,17,250}; // rawcost529, flags31
    return r;
}
void entry_retains_the_actual_order_without_inspection() {
    const auto s=opened();
    require(s.actor_slot==6 && s.action==0 && s.name_space==SpecialMoveNamespace::field_attack,
        "Menu entry lost the actual caller");
    require(s.chooser.special_options==std::vector<std::uint8_t>({5,3}) && s.chooser.cursor==0,
        "Menu entry changed the ordered raw list");
    require(s.stage==SpecialMoveMenuStage::choosing && !s.chooser.result &&
        !s.selected_raw_subtype && !s.inspection && !s.normalized_subtype,
        "Menu entry inspected, normalized or committed a choice early");
    validate_special_move_menu_state(s);
}
void raw_return_is_separate_from_selected_byte() {
    auto s=opened();s=poll_special_move_menu(s,4);
    require(s.chooser.cursor==1 && s.stage==SpecialMoveMenuStage::choosing,"Direction confirmed a raw choice");
    s=poll_special_move_menu(s,128);
    require(s.chooser.result==5 && s.stage==SpecialMoveMenuStage::raw_returned &&
        !s.selected_raw_subtype && !s.inspection,"D77A return performed the later caller store/loader");
    rejects([&]{(void)poll_special_move_menu(s,128);});
    // The retained catalog is authoritative after entry; there is no query or
    // roster input on poll, so a later variant cannot erase the chosen defense.
    auto d=opened(SpecialMoveNamespace::field_defense,1);
    d=poll_special_move_menu(d,132);
    require(d.chooser.result==5,"A retained defensive selection was re-filtered");
}
void cancel_skips_selected_byte_and_loader() {
    auto s=returned(68); // Down then B: raw128, cursor1 retained
    require(s.chooser.result==128 && s.chooser.cursor==1,"Cancel lost its raw return or direction precedence");
    s=inspect_special_move_menu(s,0,{});
    require(s.stage==SpecialMoveMenuStage::canceled && !s.selected_raw_subtype &&
        !s.inspection && !s.normalized_subtype,"Cancel loaded or committed a move row");
    validate_special_move_menu_state(s);
    rejects([&]{(void)inspect_special_move_menu(s,0,rows());});
    rejects([&]{(void)normalize_special_move_attack(s,0);});
}
void inspection_loads_raw_row_and_checks_current_stamina() {
    auto s=poll_special_move_menu(opened(),132); // special5
    s=inspect_special_move_menu(s,529,rows());
    require(s.stage==SpecialMoveMenuStage::inspected && s.selected_raw_subtype==5,
        "Accepted raw choice was not stored by the caller");
    require(s.inspection && s.inspection->raw_cost==529 && s.inspection->effect==83 &&
        s.inspection->flags==31 && s.inspection->affordable,"D717 did not decode the actual unadjusted row");
    require(!s.normalized_subtype,"Affordability performed D792 early");
    auto denied=poll_special_move_menu(opened(),132);
    denied=inspect_special_move_menu(denied,528,rows());
    require(denied.stage==SpecialMoveMenuStage::denied && denied.selected_raw_subtype==5 &&
        denied.inspection && !denied.inspection->affordable && denied.inspection->raw_cost==529 &&
        denied.inspection->effect==83 && denied.inspection->flags==31,
        "Denied choice discarded its loader writes or used cached affordability");
    rejects([&]{(void)normalize_special_move_attack(denied,2);});
}
void ordinary_shot_uses_raw_affordability_before_normalization() {
    auto s=inspect_special_move_menu(returned(),80,rows());
    require(s.inspection && s.inspection->raw_cost==80 && s.inspection->affordable,
        "Ordinary shot used normalized row or later energy surcharge at D717");
    s=normalize_special_move_attack(s,2);
    require(s.stage==SpecialMoveMenuStage::normalized && s.selected_raw_subtype==0 &&
        s.normalized_subtype==2 && s.inspection->raw_cost==80,
        "Shot normalization overwrote raw selection or inspected cost");
    auto denied=inspect_special_move_menu(returned(),79,rows());
    require(denied.stage==SpecialMoveMenuStage::denied,"An unaffordable ordinary shot was exempted");
    auto special=inspect_special_move_menu(poll_special_move_menu(opened(),132),529,rows());
    special=normalize_special_move_attack(special,2);
    require(special.selected_raw_subtype==5 && special.normalized_subtype==5,
        "D792 replaced a special raw subtype with the ball variant");
    rejects([&]{(void)normalize_special_move_attack(s,2);});
}
void affordability_preserves_ordinary_caller_exemptions() {
    for(std::uint8_t action=1;action<4;++action) {
        auto s=poll_special_move_menu(opened(SpecialMoveNamespace::field_attack,action),128);
        s=inspect_special_move_menu(s,0,rows());
        require(s.inspection && s.inspection->raw_cost==80,"Ordinary attack skipped its raw row loader");
        require(s.inspection->affordable==(action!=3),"Ordinary nonshot/one-two affordability branches were merged");
        require(s.stage==(action==3?SpecialMoveMenuStage::denied:SpecialMoveMenuStage::inspected),
            "Ordinary attack shortness took the wrong caller branch");
        rejects([&]{(void)normalize_special_move_attack(s,2);});
    }
    {
        auto s=poll_special_move_menu(opened(SpecialMoveNamespace::field_defense),128);
        s=inspect_special_move_menu(s,0,rows());
        require(s.stage==SpecialMoveMenuStage::inspected,"Ordinary defense was rejected at zero stamina");
        require(s.inspection && s.inspection->raw_cost==80 && s.inspection->effect==11 &&
            s.inspection->flags==3 && s.inspection->affordable,
            "Nonempty defense menu skipped its row loader or paid ordinary affordability");
        rejects([&]{(void)normalize_special_move_attack(s,2);});
    }
}
void keeper_catalog_is_not_a_field_affordability_caller() {
    auto q=query();q.name_space=SpecialMoveNamespace::keeper;q.raw_type=8;
    require(select_special_move_options(q,content())==std::vector<std::uint8_t>{2},
        "Keeper namespace rejection erased its separate actual scalar helper");
    rejects([&]{(void)begin_special_move_menu(0,q,content());});
}
void signed_word_shortness_and_special_defense_are_not_generic_comparisons() {
    auto r=rows();r[0].cost_low=0;r[0].cost_high_flags=0;
    auto s=inspect_special_move_menu(returned(),32768,r);
    require(s.stage==SpecialMoveMenuStage::denied && !s.inspection->affordable,
        "Affordability replaced the original signed word difference with unsigned greater-equal");
    auto d=poll_special_move_menu(opened(SpecialMoveNamespace::field_defense),132);
    d=inspect_special_move_menu(d,528,rows());
    require(d.stage==SpecialMoveMenuStage::denied && d.selected_raw_subtype==5,
        "Special defense wrongly inherited ordinary subtype0 exemption");
}
void malformed_stages_and_missing_rows_reject_atomically() {
    rejects([]{(void)begin_special_move_menu(22,query(),content());});
    auto s=opened();
    rejects([&]{(void)inspect_special_move_menu(s,999,rows());});
    rejects([&]{(void)normalize_special_move_attack(s,0);});
    s=poll_special_move_menu(s,132);const auto before=s;
    rejects([&]{(void)inspect_special_move_menu(s,999,{});});
    require(s.stage==before.stage && s.chooser.result==before.chooser.result && !s.inspection,
        "An invalid inspection mutated its retained input");
    s.stage=SpecialMoveMenuStage::inspected;
    rejects([&]{validate_special_move_menu_state(s);});
    s=returned();s.selected_raw_subtype=std::uint8_t{1};
    rejects([&]{validate_special_move_menu_state(s);});
    s=inspect_special_move_menu(returned(),80,rows());
    rejects([&]{(void)normalize_special_move_attack(s,3);});
    s.stage=static_cast<SpecialMoveMenuStage>(255);
    rejects([&]{validate_special_move_menu_state(s);});
}
void empty_attack_bypasses_the_chooser_without_polling() {
    for(std::uint8_t action=0;action<4;++action) {
        auto s=begin_ordinary_move_inspection(6,action);
        require(!s.uses_chooser && s.name_space==SpecialMoveNamespace::field_attack &&
            s.action==action && s.actor_slot==6 && s.chooser.special_options.empty() &&
            !s.chooser.cursor && s.chooser.result==0 && s.stage==SpecialMoveMenuStage::raw_returned &&
            !s.selected_raw_subtype && !s.inspection,"Empty catalog invented D77A or loaded a row early");
        rejects([&]{(void)poll_special_move_menu(s,128);});
        s=inspect_special_move_menu(s,80,rows());
        require(!s.uses_chooser && s.stage==SpecialMoveMenuStage::inspected &&
            s.selected_raw_subtype==0 && s.inspection->raw_cost==80,"Bypass inspection did not load actual ordinary row");
        if(!action){s=normalize_special_move_attack(s,2);require(!s.uses_chooser && s.normalized_subtype==2,"Normalization lost the bypass flag");}
    }
    rejects([]{(void)begin_ordinary_move_inspection(22,0);});
    rejects([]{(void)begin_ordinary_move_inspection(6,4);});
    auto s=begin_ordinary_move_inspection(6,0);s.stage=SpecialMoveMenuStage::choosing;s.chooser.result.reset();
    rejects([&]{validate_special_move_menu_state(s);});
    s=begin_ordinary_move_inspection(6,0);s.name_space=SpecialMoveNamespace::field_defense;
    rejects([&]{validate_special_move_menu_state(s);});
    s=begin_ordinary_move_inspection(6,0);s.chooser.special_options={3};
    rejects([&]{validate_special_move_menu_state(s);});
    s=begin_ordinary_move_inspection(6,0);s.stage=SpecialMoveMenuStage::canceled;s.chooser.result=std::uint8_t{128};
    rejects([&]{validate_special_move_menu_state(s);});
}
void story_pending_retains_an_accepted_normalized_shot() {
    auto s=inspect_special_move_menu(poll_special_move_menu(opened(),132),529,rows());
    s=normalize_special_move_attack(s,2);s.stage=SpecialMoveMenuStage::story_pending;
    validate_special_move_menu_state(s);
    require(s.selected_raw_subtype==5 && s.normalized_subtype==5 && s.inspection->affordable,
        "Story wait discarded accepted shot metadata");
    auto bad=s;bad.normalized_subtype.reset();rejects([&]{validate_special_move_menu_state(bad);});
    bad=s;bad.action=1;rejects([&]{validate_special_move_menu_state(bad);});
    bad=s;bad.name_space=SpecialMoveNamespace::field_defense;rejects([&]{validate_special_move_menu_state(bad);});
    bad=s;bad.inspection->affordable=false;rejects([&]{validate_special_move_menu_state(bad);});
    rejects([&]{(void)inspect_special_move_menu(s,999,rows());});
    rejects([&]{(void)poll_special_move_menu(s,128);});
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]={
        {"entry",entry_retains_the_actual_order_without_inspection},
        {"raw_return",raw_return_is_separate_from_selected_byte},
        {"cancel",cancel_skips_selected_byte_and_loader},
        {"inspection",inspection_loads_raw_row_and_checks_current_stamina},
        {"normalization",ordinary_shot_uses_raw_affordability_before_normalization},
        {"ordinary_exemptions",affordability_preserves_ordinary_caller_exemptions},
        {"keeper_role",keeper_catalog_is_not_a_field_affordability_caller},
        {"signed_shortness",signed_word_shortness_and_special_defense_are_not_generic_comparisons},
        {"ordinary_bypass",empty_attack_bypasses_the_chooser_without_polling},
        {"story_wait",story_pending_retains_an_accepted_normalized_shot},
        {"malformed",malformed_stages_and_missing_rows_reject_atomically}};
    unsigned failures=0;
    for(const auto& test:tests)try {test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failures;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failures?1:0;
}
