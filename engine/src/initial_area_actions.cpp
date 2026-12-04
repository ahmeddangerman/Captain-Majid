#include "captain/initial_area_actions.hpp"
#include "captain/shot_content.hpp"
#include <stdexcept>

namespace captain {
void validate_initial_area_action_content(const InitialAreaActionContent& content) {
    for(const auto group:content.attack_groups)
        if(group>3)throw std::invalid_argument("Invalid initial-area attack group");
}
std::uint8_t initial_area_attack_group(const ShotContent& content,std::uint8_t action) {
    if(content.initial_area_actions) {
        const auto& initial=*content.initial_area_actions;
        validate_initial_area_action_content(initial);
        if(action>=initial.attack_groups.size())
            throw std::invalid_argument("Invalid initial-area attack action");
        return initial.attack_groups[action];
    }
    if(action>=content.field_comparison.attack_groups.size())
        throw std::invalid_argument("Missing initial-area attack group");
    const auto group=content.field_comparison.attack_groups[action];
    if(group>3)throw std::invalid_argument("Invalid initial-area attack group");
    return group;
}
std::uint8_t initial_area_empty_elapsed(const ShotContent& content,std::uint8_t action) {
    if(content.initial_area_actions) {
        const auto& initial=*content.initial_area_actions;
        validate_initial_area_action_content(initial);
        if(action>=initial.empty_elapsed.size())
            throw std::invalid_argument("Invalid initial-area empty action");
        return initial.empty_elapsed[action];
    }
    if(!content.field_encounter_flow || action>=content.field_encounter_flow->empty_elapsed.size())
        throw std::invalid_argument("Missing initial-area empty-clock operand");
    return content.field_encounter_flow->empty_elapsed[action];
}
}
