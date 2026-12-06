#include "captain/special_move_phase.hpp"
#include "captain/classic_away_area_menu_session.hpp"
#include "captain/field_player_profile.hpp"
#include <stdexcept>
#include <utility>

namespace captain {
namespace {
SpecialMoveSelectionInput selection(const PhaseSessionState& state,std::uint8_t actor,
    SpecialMoveNamespace name_space,std::uint8_t action) {
    if(actor>=state.current.field.roster.size() || !state.recovery || !state.action)
        throw std::invalid_argument("Special catalog needs its physical actor and action context");
    SpecialMoveSelectionInput input{};
    input.name_space=name_space;input.action=action;input.raw_type=state.current.field.roster[actor].type;
    input.ball_variant=state.recovery->ball_variant;input.mode446=state.recovery->game_mode;
    input.route621=state.action->menu_route;input.flags449=state.current.shared_recovery_flags;
    for(unsigned i=0;i<input.home_types.size();++i)input.home_types[i]=state.current.field.roster[i+1].type;
    if(state.special_move_context) {
        input.story2b=state.special_move_context->story_stage2b.value_or(0);
        input.flags448=state.special_move_context->flags448.value_or(0);
    }
    return input;
}
const SpecialMoveMenuState& menu(const PhaseSessionState& state) {
    if(!state.special_move_context || !state.special_move_context->menu)
        throw std::invalid_argument("Special operation needs its retained owning menu");
    return *state.special_move_context->menu;
}
PhaseSessionState checked(PhaseSessionState state) {validate_phase_session(state);return state;}
}
std::vector<std::uint8_t> session_special_move_options(const PhaseSessionState& state,
    std::uint8_t actor,SpecialMoveNamespace name_space,std::uint8_t action,const ShotContent& content) {
    validate_phase_session(state);
    if(!content.special_moves)throw std::invalid_argument("Special catalog needs the typed ordered provider");
    auto input=selection(state,actor,name_space,action);
    const auto result=select_special_move_options(input,*content.special_moves);
    const bool story_known=state.special_move_context && state.special_move_context->story_stage2b;
    const bool flag_known=state.special_move_context && state.special_move_context->flags448;
    // Only the story/flag OR predicate consumes these bytes. It is monotone
    // in the story threshold and in the mask-presence bit, so0/255 cover all
    // possible results. No completion is installed as an observed byte.
    for(unsigned story=0;story<(story_known?1u:2u);++story)
        for(unsigned flag=0;flag<(flag_known?1u:2u);++flag) {
            auto completion=input;
            if(!story_known)completion.story2b=story?std::uint8_t{255}:std::uint8_t{0};
            if(!flag_known)completion.flags448=flag?std::uint8_t{255}:std::uint8_t{0};
            if(select_special_move_options(completion,*content.special_moves)!=result)
                throw std::invalid_argument("Special catalog depends on an unobserved story2B or flag448 byte");
        }
    return result;
}
PhaseSessionState begin_session_special_move_menu(const PhaseSessionState& input,
    std::uint8_t actor,SpecialMoveNamespace name_space,std::uint8_t action,const ShotContent& content) {
    validate_phase_session(input);
    if((input.special_move_context && input.special_move_context->menu) ||
       (name_space!=SpecialMoveNamespace::field_attack && name_space!=SpecialMoveNamespace::field_defense))
        throw std::invalid_argument("Special field menu needs a fresh owning caller");
    if(name_space==SpecialMoveNamespace::field_attack) {
        const bool restart_corner_or_foul=input.boundary_restart && input.phase==FieldSessionPhase::restart_action_poll && action<=1;
        if((input.phase!=FieldSessionPhase::attack_choice_pending && !restart_corner_or_foul) || input.current.field.side ||
           actor!=input.current.field.ball_owner || !input.action || input.action->action!=action)
            throw std::invalid_argument("Special attack menu disagrees with its selected field action");
        if(action==2 && !input.current.field.selected_defenders)
            throw std::invalid_argument("Unopposed dribble bypasses both catalog and move inspection");
    } else {
        const bool away_area_prep=is_saved_classic_away_area_menu(input) &&
            input.phase==FieldSessionPhase::keeper_area_defense_preparation &&
            input.area_defense && input.action && input.action->cursor<input.current.field.selected_defenders &&
            input.area_defense->actions[input.action->cursor]==action;
        const bool field_contact_prep=input.phase==FieldSessionPhase::field_contact_pending &&
            input.human_defense_choices && input.action && input.action->cursor<input.current.field.selected_defenders &&
            input.human_defense_choices->actions[input.action->cursor]==action;
        if(input.current.field.side!=11 || !input.action || !input.scheduling ||
           (!away_area_prep && !field_contact_prep) ||
           input.scheduling->selected_ids[input.action->cursor]!=actor)
            throw std::invalid_argument("Special defensive menu disagrees with its current061E prefix slot");
    }
    auto options=session_special_move_options(input,actor,name_space,action,content);
    SpecialMoveMenuState retained{};
    if(options.empty() && name_space==SpecialMoveNamespace::field_attack)
        retained=begin_ordinary_move_inspection(actor,action);
    else {
        retained.actor_slot=actor;retained.name_space=name_space;retained.action=action;
        retained.chooser=start_raw_special_move_chooser(std::move(options));
    }
    validate_special_move_menu_state(retained);
    auto state=input;if(!state.special_move_context)state.special_move_context=SpecialMoveSessionContext{};
    state.special_move_context->menu=retained;
    if(name_space==SpecialMoveNamespace::field_defense)state.recovery->opposing_player=actor;
    if(retained.uses_chooser)state.special_move_context->cursor622=std::uint8_t{0};
    if(name_space==SpecialMoveNamespace::field_attack)state.recovery->attack_subtype=0;
    return checked(std::move(state));
}
PhaseSessionState poll_session_special_move_menu(const PhaseSessionState& input,std::uint8_t pressed) {
    validate_phase_session(input);const auto next=poll_special_move_menu(menu(input),pressed);
    auto state=input;auto& context=*state.special_move_context;context.menu=next;context.cursor622=next.chooser.cursor;
    if(next.chooser.result && *next.chooser.result!=128u) {
        if(next.name_space==SpecialMoveNamespace::field_attack)state.recovery->attack_subtype=*next.chooser.result;
        else context.defense_subtype43e=*next.chooser.result;
    }
    return checked(std::move(state));
}
PhaseSessionState inspect_session_special_move_menu(const PhaseSessionState& input,const ShotContent& content) {
    validate_phase_session(input);const auto& retained=menu(input);
    const auto actor=retained.actor_slot;const auto& player=input.current.field.roster[actor];
    if(retained.stage!=SpecialMoveMenuStage::raw_returned)
        throw std::invalid_argument("Special field inspection requires the actual unconsumed menu return");
    auto state=input;auto& context=*state.special_move_context;
    if(*retained.chooser.result==128u) {
        context.menu=inspect_special_move_menu(retained,player.stamina,{});
        return checked(std::move(state));
    }
    const bool attack=retained.name_space==SpecialMoveNamespace::field_attack;
    const auto& table=attack?content.attack:content.defense;
    if(retained.action>=table.moves.size())throw std::invalid_argument("Special field action table is missing");
    const auto raw=*retained.chooser.result;
    const auto inspected=inspect_special_move_menu(retained,player.stamina,table.moves[retained.action]);
    const auto situation=static_cast<std::uint8_t>(attack && retained.action==0 && raw>=3?0:input.recovery->ball_variant);
    const auto preparation=prepare_profiled_field_defender({actor,player.type,static_cast<std::uint8_t>(player.stamina),
        static_cast<std::uint8_t>(player.stamina>>8),player.level},content.field_players,retained.action,situation,raw,table);
    context.menu=inspected;context.move_cost43f=preparation.stamina_cost;context.prepared_strength32=preparation.base_strength;
    if(attack) {
        state.action->move_effect=preparation.move_effect;state.action->move_flags=inspected.inspection->flags;
    } else context.defense_effect445=preparation.move_effect;
    return checked(std::move(state));
}
PhaseSessionState normalize_session_special_move_attack(const PhaseSessionState& input) {
    validate_phase_session(input);
    const auto normalized=normalize_special_move_attack(menu(input),input.recovery->ball_variant);
    auto state=input;state.special_move_context->menu=normalized;state.recovery->attack_subtype=*normalized.normalized_subtype;
    return checked(std::move(state));
}
}
