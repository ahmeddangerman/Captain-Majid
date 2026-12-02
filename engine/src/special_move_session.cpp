#include "captain/special_move_session.hpp"
#include <stdexcept>

namespace captain {
namespace {
void invalid_menu() { throw std::invalid_argument("Invalid retained special move menu"); }
bool field_attack(const SpecialMoveMenuState& state) {
    return state.name_space==SpecialMoveNamespace::field_attack;
}
}
void validate_special_move_menu_state(const SpecialMoveMenuState& state) {
    if(state.actor_slot>=22u)invalid_menu();
    switch(state.name_space) {
    case SpecialMoveNamespace::field_attack:if(state.action>=4u)invalid_menu();break;
    case SpecialMoveNamespace::field_defense:if(state.action>=3u)invalid_menu();break;
    case SpecialMoveNamespace::keeper:invalid_menu();break;
    default:invalid_menu();
    }
    const auto raw=state.chooser.result;
    // This checks the retained list, never its present-day eligibility.
    if(state.uses_chooser)(void)start_raw_special_move_chooser(state.chooser.special_options);
    else if(!field_attack(state) || !state.chooser.special_options.empty() || state.chooser.cursor ||
        !raw || *raw || state.stage==SpecialMoveMenuStage::choosing || state.stage==SpecialMoveMenuStage::canceled)
        invalid_menu();
    if(state.chooser.cursor>state.chooser.special_options.size())invalid_menu();
    if(raw && *raw!=128u && *raw!=(state.chooser.cursor?
        state.chooser.special_options[state.chooser.cursor-1u]:0u))invalid_menu();
    const bool committed=state.selected_raw_subtype.has_value();
    const bool inspected=state.inspection.has_value();
    const bool normalized=state.normalized_subtype.has_value();
    if(state.inspection && (state.inspection->raw_cost>1023u || state.inspection->flags>31u))invalid_menu();
    switch(state.stage) {
    case SpecialMoveMenuStage::choosing:
        if(raw || committed || inspected || normalized)invalid_menu();break;
    case SpecialMoveMenuStage::raw_returned:
        if(!raw || committed || inspected || normalized)invalid_menu();break;
    case SpecialMoveMenuStage::canceled:
        if(!raw || *raw!=128u || committed || inspected || normalized)invalid_menu();break;
    case SpecialMoveMenuStage::inspected:
    case SpecialMoveMenuStage::denied:
    case SpecialMoveMenuStage::normalized:
    case SpecialMoveMenuStage::story_pending:
    case SpecialMoveMenuStage::story_prepared:
        if(!raw || *raw==128u || !committed || *state.selected_raw_subtype!=*raw || !inspected)
            invalid_menu();
        if(state.inspection->affordable==(state.stage==SpecialMoveMenuStage::denied))invalid_menu();
        if(state.stage!=SpecialMoveMenuStage::normalized && state.stage!=SpecialMoveMenuStage::story_pending &&
           state.stage!=SpecialMoveMenuStage::story_prepared) {
            if(normalized)invalid_menu();
        } else {
            if(!normalized || !field_attack(state) || state.action ||
                (*raw<3u?*state.normalized_subtype>2u:*state.normalized_subtype!=*raw))invalid_menu();
        }
        break;
    default:invalid_menu();
    }
}
SpecialMoveMenuState begin_special_move_menu(std::uint8_t actor_slot,
    const SpecialMoveSelectionInput& input, const SpecialMoveContent& content) {
    SpecialMoveMenuState state{};
    state.actor_slot=actor_slot;state.name_space=input.name_space;state.action=input.action;
    state.chooser=start_raw_special_move_chooser(select_special_move_options(input,content));
    validate_special_move_menu_state(state);
    return state;
}
SpecialMoveMenuState begin_ordinary_move_inspection(std::uint8_t actor_slot,std::uint8_t action) {
    SpecialMoveMenuState state{};state.actor_slot=actor_slot;state.action=action;
    state.uses_chooser=false;state.chooser.result=std::uint8_t{0};state.stage=SpecialMoveMenuStage::raw_returned;
    validate_special_move_menu_state(state);return state;
}
SpecialMoveMenuState poll_special_move_menu(const SpecialMoveMenuState& input, std::uint8_t pressed) {
    validate_special_move_menu_state(input);
    if(!input.uses_chooser || input.stage!=SpecialMoveMenuStage::choosing)
        throw std::invalid_argument("Special menu has already returned");
    auto state=input;
    state.chooser=poll_raw_special_move_chooser(input.chooser,pressed);
    if(state.chooser.result)state.stage=SpecialMoveMenuStage::raw_returned;
    validate_special_move_menu_state(state);
    return state;
}
SpecialMoveMenuState inspect_special_move_menu(const SpecialMoveMenuState& input,
    std::uint16_t current_stamina, const std::vector<FieldDefenseMove>& action_moves) {
    validate_special_move_menu_state(input);
    if(input.stage!=SpecialMoveMenuStage::raw_returned)
        throw std::invalid_argument("Special move inspection requires an unconsumed raw return");
    auto state=input;
    const auto raw=*state.chooser.result;
    if(raw==128u) {
        state.stage=SpecialMoveMenuStage::canceled;
        return state;
    }
    if(raw>=action_moves.size())throw std::invalid_argument("Selected special move row is missing");
    const auto& row=action_moves[raw];
    const auto cost=static_cast<std::uint16_t>(unsigned(row.cost_low)|
        ((unsigned(row.cost_high_flags)&3u)<<8u));
    const auto flags=static_cast<std::uint8_t>(row.cost_high_flags>>3u);
    // The loaded row precedes the original signed-word shortness test.
    // Ordinary defense0 and ordinary nonshot/non-one-two attacks
    // return through their caller exemptions; no later energy cost is used.
    const bool ordinary_exempt=raw==0u && (!field_attack(state) || (state.action!=0u && state.action!=3u));
    const auto difference=static_cast<std::uint16_t>(unsigned(current_stamina)-unsigned(cost));
    const bool affordable=ordinary_exempt || !(difference&0x8000u);
    state.selected_raw_subtype=raw;
    state.inspection=SpecialMoveMenuInspection{cost,row.effect,flags,affordable};
    state.stage=affordable?SpecialMoveMenuStage::inspected:SpecialMoveMenuStage::denied;
    validate_special_move_menu_state(state);
    return state;
}
SpecialMoveMenuState normalize_special_move_attack(const SpecialMoveMenuState& input,
    std::uint8_t current_ball_variant) {
    validate_special_move_menu_state(input);
    if(input.stage!=SpecialMoveMenuStage::inspected || !field_attack(input) || input.action || current_ball_variant>2u)
        throw std::invalid_argument("Shot normalization requires an accepted field shot and actual variant");
    auto state=input;
    const auto raw=*state.selected_raw_subtype;
    state.normalized_subtype=raw<3u?current_ball_variant:raw;
    state.stage=SpecialMoveMenuStage::normalized;
    validate_special_move_menu_state(state);
    return state;
}
}
