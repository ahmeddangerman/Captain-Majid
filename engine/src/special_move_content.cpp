#include "captain/special_move_content.hpp"
#include <memory>
#include <stdexcept>
namespace captain {
void validate_special_move_content(const SpecialMoveContent& content) {
    if(!content.predicates.flag449_mask || !content.predicates.flag448_mask)
        throw std::invalid_argument("Invalid special move predicate operands");
    std::array<bool,7> mapped{};
    const auto slot=[&](std::uint8_t index) {
        if(index>=mapped.size() || mapped[index])
            throw std::invalid_argument("Special move dispatch must map seven distinct slots");
        mapped[index]=true;
    };
    for(auto index:content.dispatch.attack_slots)slot(index);
    for(auto index:content.dispatch.field_defense_slots)slot(index);
    if(content.dispatch.non_ground_allowed_slots_mask & 128u || content.dispatch.scalar_keeper_action>=4)
        throw std::invalid_argument("Invalid special move dispatch operands");
    if(content.home_keeper.action>=4 || content.home_keeper.raw_subtype>=64)
        throw std::invalid_argument("Invalid human keeper special choice");
    for(auto eligible:content.home_keeper.eligible)
        if(eligible>1)throw std::invalid_argument("Invalid human keeper special eligibility");
    for(const auto& type:content.types) {
        if(static_cast<unsigned>(type.first_slot_kind)>static_cast<unsigned>(SpecialMoveFirstSlotKind::keeper_scalar))
            throw std::invalid_argument("Unknown special move first-slot kind");
        if(type.first_slot_kind==SpecialMoveFirstSlotKind::keeper_scalar) {
            if(!type.keeper_subtype || type.keeper_subtype>=64)
                throw std::invalid_argument("Invalid scalar keeper special subtype");
        } else if(type.keeper_subtype)
            throw std::invalid_argument("Scalar subtype on a non-scalar special move group");
        if(type.first_slot_kind!=SpecialMoveFirstSlotKind::field_shot_list && !type.slots[0].empty())
            throw std::invalid_argument("Ambiguous special move first slot");
        for(const auto& rules:type.slots) {
            if(rules.size()>64)throw std::invalid_argument("Oversized special move rule list");
            for(const auto& rule:rules) {
                if(!rule.subtype || rule.subtype>=64 || (rule.variant && *rule.variant>2) ||
                   (rule.home_type && *rule.home_type==255))
                    throw std::invalid_argument("Invalid special move rule operand");
                switch(rule.predicate) {
                case SpecialMovePredicateKind::home_type:
                case SpecialMovePredicateKind::home_pair:
                case SpecialMovePredicateKind::flag449_home_type:break;
                case SpecialMovePredicateKind::always:
                case SpecialMovePredicateKind::mode_equal:
                case SpecialMovePredicateKind::route_story_or_flag448:
                    if(rule.home_type)throw std::invalid_argument("Unused special move home operand");
                    break;
                default:throw std::invalid_argument("Unknown special move predicate");
                }
            }
        }
    }
}
void read_special_move_content(std::istream& input, SpecialMoveContent& content) {
    const auto byte=[&]() {
        const auto value=input.get();
        if(value==std::char_traits<char>::eof())throw std::invalid_argument("Truncated special move content");
        return static_cast<std::uint8_t>(value);
    };
    auto& p=content.predicates;
    p={};
    content.dispatch={};
    content.home_keeper={};
    p.mode_equal_value=byte();p.pair_home_type=byte();p.flag449_mask=byte();
    p.excluded_route=byte();p.minimum_story=byte();p.flag448_mask=byte();
    for(auto& index:content.dispatch.attack_slots)index=byte();
    for(auto& index:content.dispatch.field_defense_slots)index=byte();
    content.dispatch.non_ground_allowed_slots_mask=byte();content.dispatch.scalar_keeper_action=byte();
    content.home_keeper.action=byte();content.home_keeper.raw_subtype=byte();
    for(auto& eligible:content.home_keeper.eligible)eligible=byte();
    for(auto& type:content.types) {
        type.first_slot_kind=static_cast<SpecialMoveFirstSlotKind>(byte());type.keeper_subtype=byte();
        for(auto& rules:type.slots) {
            const auto count=byte();
            if(count>64)throw std::invalid_argument("Oversized special move rule list");
            rules.clear();
            rules.reserve(count);
            for(unsigned i=0;i<count;++i) {
                SpecialMoveRuleContent rule{};rule.subtype=byte();
                const auto variant=byte();if(variant!=255)rule.variant=variant;
                rule.predicate=static_cast<SpecialMovePredicateKind>(byte());
                const auto home=byte();if(home!=255)rule.home_type=home;
                rules.push_back(rule);
            }
        }
    }
    validate_special_move_content(content);
}
SpecialMoveContent read_special_move_content(std::istream& input) {
    auto content_ptr=std::make_unique<SpecialMoveContent>();
    read_special_move_content(input, *content_ptr);
    return std::move(*content_ptr);
}
}
