#include "captain/special_move_selection.hpp"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace captain {
namespace {
bool has_home_type(const SpecialMoveSelectionInput& input, std::uint8_t type) {
    return std::find(input.home_types.begin(),input.home_types.end(),type)!=input.home_types.end();
}
bool permitted(const SpecialMoveRuleContent& rule,const SpecialMoveSelectionInput& input,
    const SpecialMovePredicateOperands& operands) {
    const auto home=[&]{return !rule.home_type || has_home_type(input,*rule.home_type);};
    switch(rule.predicate) {
    case SpecialMovePredicateKind::always:return true;
    case SpecialMovePredicateKind::mode_equal:return input.mode446==operands.mode_equal_value;
    case SpecialMovePredicateKind::home_type:return home();
    case SpecialMovePredicateKind::home_pair:
        return !rule.home_type || (has_home_type(input,operands.pair_home_type) && home());
    case SpecialMovePredicateKind::flag449_home_type:
        return (input.flags449&operands.flag449_mask)!=0 && home();
    case SpecialMovePredicateKind::route_story_or_flag448:
        return input.route621!=operands.excluded_route &&
            (input.story2b>=operands.minimum_story || (input.flags448&operands.flag448_mask)!=0);
    }
    throw std::invalid_argument("Unknown special move predicate");
}
void validate_raw_options(const std::vector<std::uint8_t>& options) {
    if(options.empty() || options.size()>std::numeric_limits<std::uint8_t>::max())
        throw std::invalid_argument("Raw chooser requires a nonempty byte-count catalog");
    for(const auto subtype:options)if(!subtype || subtype>63)
        throw std::invalid_argument("Raw chooser requires actual unrolled special subtypes");
}
}
std::vector<std::uint8_t> select_special_move_options(const SpecialMoveSelectionInput& input, const SpecialMoveContent& content) {
    validate_special_move_content(content);
    std::uint8_t slot=0;
    const bool keeper=input.name_space==SpecialMoveNamespace::keeper;
    switch(input.name_space) {
    case SpecialMoveNamespace::field_attack:
        if(input.action>=content.dispatch.attack_slots.size())throw std::invalid_argument("Unsupported field attack catalog action");
        slot=content.dispatch.attack_slots[input.action];break;
    case SpecialMoveNamespace::field_defense:
        if(input.action>=content.dispatch.field_defense_slots.size())throw std::invalid_argument("Unsupported field defense catalog action");
        slot=content.dispatch.field_defense_slots[input.action];break;
    case SpecialMoveNamespace::keeper:
        // The keeper move table has four action rows; nonmatching actions
        // return before the scalar's raw-type lookup.
        if(input.action>=4u)throw std::invalid_argument("Unsupported keeper catalog action");
        if(input.action!=content.dispatch.scalar_keeper_action)return {};
        break;
    default:throw std::invalid_argument("Unknown special move namespace");
    }
    if(!keeper && input.ball_variant && !(content.dispatch.non_ground_allowed_slots_mask&(1u<<slot)))return {};
    if(input.raw_type>=content.types.size())throw std::invalid_argument("Missing raw-type special move content");
    const auto& type=content.types[input.raw_type];
    if(keeper) {
        if(type.first_slot_kind==SpecialMoveFirstSlotKind::field_shot_list)
            throw std::invalid_argument("Field shot list is not a keeper scalar");
        if(type.first_slot_kind==SpecialMoveFirstSlotKind::empty)return {};
        return {type.keeper_subtype};
    }
    if(!slot && type.first_slot_kind==SpecialMoveFirstSlotKind::keeper_scalar)
        throw std::invalid_argument("Keeper scalar is not a field shot list");
    std::vector<std::uint8_t> result;
    for(const auto& rule:type.slots[slot])
        if((!rule.variant || *rule.variant==input.ball_variant) && permitted(rule,input,content.predicates))
            result.push_back(rule.subtype);
    return result;
}
std::optional<SpecialMoveChoice> home_keeper_special_choice(std::uint8_t raw_type, const SpecialMoveContent& content) {
    validate_special_move_content(content);
    if(raw_type>=content.home_keeper.eligible.size())throw std::invalid_argument("Missing raw keeper menu eligibility");
    if(!content.home_keeper.eligible[raw_type])return {};
    return SpecialMoveChoice{content.home_keeper.action,content.home_keeper.raw_subtype};
}
RawSpecialMoveChooserState start_raw_special_move_chooser(std::vector<std::uint8_t> options) {
    validate_raw_options(options);
    return {std::move(options),0,{}};
}
RawSpecialMoveChooserState poll_raw_special_move_chooser(const RawSpecialMoveChooserState& input, std::uint8_t pressed) {
    validate_raw_options(input.special_options);
    if(input.cursor>input.special_options.size() || input.result)
        throw std::invalid_argument("Raw chooser cursor is invalid or has already returned");
    auto state=input;
    if(pressed&8u){if(state.cursor)--state.cursor;}
    else if((pressed&4u) && state.cursor<state.special_options.size())++state.cursor;
    if(pressed&128u)state.result=state.cursor?state.special_options[state.cursor-1u]:std::uint8_t{0};
    else if(pressed&64u)state.result=std::uint8_t{128};
    return state;
}
}
