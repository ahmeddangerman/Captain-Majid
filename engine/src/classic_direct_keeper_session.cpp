#include "captain/classic_direct_keeper_session.hpp"
#include "captain/ball_flight_session.hpp"
#include "captain/ball_velocity.hpp"
#include "captain/classic_control_history.hpp"
#include "captain/classic_field_attack_choice.hpp"
#include "captain/defender_selection.hpp"
#include "captain/field_phase.hpp"
#include "captain/field_interruption.hpp"
#include "captain/pass_distance.hpp"
#include "captain/player_movement.hpp"
#include "captain/special_move_phase.hpp"
#include <array>
#include <stdexcept>
#include <utility>

namespace captain {
namespace {
using Phase=FieldSessionPhase;
[[noreturn]] void invalid_prefix() {
    throw std::invalid_argument("Invalid saved classic direct-keeper86F6 prefix");
}
bool loaded_menu_stage(SpecialMoveMenuStage stage) noexcept {
    return stage==SpecialMoveMenuStage::inspected || stage==SpecialMoveMenuStage::denied ||
        stage==SpecialMoveMenuStage::normalized || stage==SpecialMoveMenuStage::story_pending;
}
bool defense_phase(Phase phase) noexcept {
    return phase==Phase::direct_keeper_prepared || phase==Phase::direct_keeper_compared ||
        phase==Phase::direct_keeper_result_pending;
}
void require_presentation(const std::optional<FieldEncounterPresentation>& p) {
    if(!p || (p->facing!=0 && p->facing!=64) || p->effect_random_first || p->result_effect_random_first)
        throw std::invalid_argument("Direct keeper return requires actual coalesced P without unconsumed effect samples");
}
}
bool is_saved_classic_direct_keeper(const PhaseSessionState& s) noexcept {
    const auto& f=s.current.field;
    return s.lifecycle && s.action &&
        (s.phase==Phase::direct_keeper_entry || s.phase==Phase::direct_keeper_menu_pending ||
         ((s.phase==Phase::human_action_menu || s.phase==Phase::attack_choice_pending || s.phase==Phase::direct_keeper_attack_ready) && s.action->menu_route==3) ||
         ((s.phase==Phase::ordinary_human_pass_target || s.phase==Phase::ordinary_human_pass_confirmed) &&
          s.action->menu_route==3 && s.action->action==1 && f.side==0) ||
         (s.phase==Phase::attack_prepared && s.action->menu_route==3 && s.special_move_context &&
          s.special_move_context->prepared_strength32 && s.special_move_context->move_cost43f && !s.special_move_context->menu) ||
         (defense_phase(s.phase) && s.action->menu_route==3 && s.area_contact && s.special_move_context &&
          s.special_move_context->prepared_strength32 && s.special_move_context->move_cost43f && !s.special_move_context->menu)) &&
        (f.side==0 || f.side==11) && f.ball_owner>f.side && f.ball_owner<=f.side+10u;
}
void validate_saved_classic_direct_keeper(const PhaseSessionState& s) {
    if(!is_saved_classic_direct_keeper(s) || !s.recovery || !s.scheduling ||
        s.current.field.selected_defenders!=1 || s.action->menu_route!=3 ||
        s.scheduling->selected_ids[0]!=(s.current.field.side^11u) ||
        s.recovery->opposing_player!=(s.current.field.side^11u) || s.keeper_area)
        invalid_prefix();
    const bool before_choice=s.phase==Phase::direct_keeper_entry;
    const bool pass_target=s.phase==Phase::ordinary_human_pass_target;
    const bool pass_confirmed=s.phase==Phase::ordinary_human_pass_confirmed;
    const bool pass_selecting=pass_target || pass_confirmed;
    const bool ready=s.phase==Phase::direct_keeper_attack_ready;
    const bool prepared=s.phase==Phase::attack_prepared;
    const bool defense=defense_phase(s.phase);
    const bool rolled=s.phase==Phase::direct_keeper_compared || s.phase==Phase::direct_keeper_result_pending;
    const auto* menu=s.special_move_context && s.special_move_context->menu?&*s.special_move_context->menu:nullptr;
    if(defense) {
        if(menu || s.area_ai_target || (s.action->action!=0 && s.action->action!=2) ||
            !s.keeper_menu_action || (*s.keeper_menu_action!=5 && *s.keeper_menu_action!=6) ||
            !s.special_move_context || !s.special_move_context->prepared_strength32 ||
            !s.special_move_context->move_cost43f || !s.special_move_context->defense_effect445 ||
            !s.special_move_context->defense_subtype43e || !s.area_contact)invalid_prefix();
        const auto& contact=*s.area_contact;const auto& context=*s.special_move_context;
        if(contact.cursor!=s.area_defender_cursor || contact.defense_action!=*s.keeper_menu_action ||
            contact.defense_subtype!=*context.defense_subtype43e || contact.effect!=*context.defense_effect445 ||
            contact.defender_power!=*context.prepared_strength32 || contact.cost!=*context.move_cost43f ||
            contact.result!=s.area_sequence_result || (contact.defense_subtype&127u))invalid_prefix();
        if(rolled) {
            // These new postcomparison owners retain the actual62B input.
            const auto maximum=s.phase==Phase::direct_keeper_compared?std::uint8_t{3}:std::uint8_t{4};
            if(!s.physical_ball_distance62b || contact.loss!=static_cast<std::uint8_t>(contact.strength>>2) ||
                contact.result>maximum)invalid_prefix();
        } else if(contact.defense_subtype || contact.strength || contact.score)invalid_prefix();
    }
    if(menu) {
        if(s.phase!=Phase::attack_choice_pending || s.current.field.side || menu->name_space!=SpecialMoveNamespace::field_attack ||
            menu->actor_slot!=s.current.field.ball_owner || menu->action!=s.action->action)invalid_prefix();
        validate_special_move_menu_state(*menu);
        const auto& context=*s.special_move_context;
        if((menu->stage==SpecialMoveMenuStage::story_pending || menu->stage==SpecialMoveMenuStage::story_prepared) &&
           (menu->action!=0 || !context.flags448 || *context.flags448!=1 ||
            !menu->normalized_subtype || *menu->normalized_subtype!=18 || s.current.clock.ball_mode!=0))
            invalid_prefix();
        if(menu->uses_chooser && (!context.cursor622 || *context.cursor622!=menu->chooser.cursor))invalid_prefix();
        if(menu->stage==SpecialMoveMenuStage::story_prepared) {
            if(!context.prepared_strength32 || !context.move_cost43f || s.action->move_flags>31 || *context.move_cost43f>1023)
                invalid_prefix();
        } else if(loaded_menu_stage(menu->stage)) {
            if(!context.prepared_strength32 || !context.move_cost43f || !menu->inspection ||
                *context.move_cost43f!=menu->inspection->raw_cost || s.action->move_effect!=menu->inspection->effect ||
                s.action->move_flags!=menu->inspection->flags)invalid_prefix();
        } else if(context.prepared_strength32)invalid_prefix();
        const auto subtype=menu->normalized_subtype?*menu->normalized_subtype:
            (menu->chooser.result && *menu->chooser.result!=128u?*menu->chooser.result:std::uint8_t{0});
        const bool subtype_ok=menu->stage==SpecialMoveMenuStage::story_prepared?
            (!(s.recovery->attack_subtype&64u) && (s.recovery->attack_subtype&63u)==subtype):
            s.recovery->attack_subtype==subtype;
        if(!subtype_ok)invalid_prefix();
    }
    if(before_choice) {
        if(s.area_ai_target)invalid_prefix();
    } else if(s.current.field.side==0) {
        // The selected GK owns043D/E and only its one HDC slot. Retained
        // home043B/C still precede the human's first menu selection.
        const bool allow_pass_target=(ready || prepared) && s.action->action==1;
        if(allow_pass_target) {
            if(!s.area_ai_target)invalid_prefix();
            const auto& target=*s.area_ai_target;
            if((target.recipient!=255 && (target.recipient<1 || target.recipient>10)) ||
               target.recipient==s.current.field.ball_owner || target.cell>=240 || target.cost!=0)invalid_prefix();
        } else if(s.area_ai_target)invalid_prefix();
        if(!s.keeper_menu_action || !s.special_move_context ||
            !s.special_move_context->defense_subtype43e ||
            (!s.human_defense_choices && !s.area_defense))invalid_prefix();
        const auto action=*s.keeper_menu_action,subtype=*s.special_move_context->defense_subtype43e;
        // Selector2 saved the ordinary subtype before the roll. Its HDC
        // history does not acquire the later critical bit in current43E.
        const auto history_subtype=static_cast<std::uint8_t>(subtype&(rolled?127u:255u));
        if(action>6 || action==4 || history_subtype>=64 || (action>=5 && history_subtype) ||
            (s.human_defense_choices && (s.human_defense_choices->actions[0]!=action || s.human_defense_choices->subtypes[0]!=history_subtype)) ||
            (s.area_defense && (s.area_defense->actions[0]!=action || s.area_defense->subtypes[0]!=history_subtype)))invalid_prefix();
    } else {
        if(s.action->action>3 || ((prepared || defense)?(s.recovery->attack_subtype&64u)!=0:s.recovery->attack_subtype>=64))invalid_prefix();
        if(s.area_ai_target) {
            const auto& target=*s.area_ai_target;
            if((s.action->action!=1 && s.action->action!=3) || target.recipient<12 || target.recipient>21 ||
                target.recipient==s.current.field.ball_owner || target.cell>=240 || target.cost>1023)invalid_prefix();
        } else if(s.action->action==1 || (s.action->action==3 && !s.recovery->attack_subtype))invalid_prefix();
    }
    const bool human_menu=s.phase==Phase::human_action_menu || s.phase==Phase::attack_choice_pending || pass_selecting || ready || prepared || defense;
    if(human_menu) {
        const auto cursor=s.action->cursor;
        if((cursor && (!(cursor&128u) || (cursor&28u))) ||
            ((s.phase==Phase::attack_choice_pending || pass_selecting || ready || prepared || defense) && !(cursor&128u)) || s.action->auxiliary ||
            !s.control || s.control->display_parameter ||
            (!ready && !prepared && !defense && !pass_selecting &&
             !(menu && (loaded_menu_stage(menu->stage) || menu->stage==SpecialMoveMenuStage::story_prepared)) &&
             s.special_move_context && s.special_move_context->prepared_strength32) ||
            (s.current.field.side && !rolled && (!s.special_move_context ||
                s.special_move_context->defense_subtype43e!=std::optional<std::uint8_t>{std::uint8_t{0}})))invalid_prefix();
        if(cursor&128u) {
            if(s.current.field.side==0) {
                if(s.action->action>3)invalid_prefix();
            } else if(!s.keeper_menu_action || *s.keeper_menu_action>6 ||
                (*s.keeper_menu_action==2 && s.current.field.roster[0].type!=34))invalid_prefix();
        }
    }
    if(pass_selecting) {
        if(menu || s.area_ai_target || s.current.field.side!=0 || s.action->action!=1 ||
           s.current.clock.ball_mode!=129 || !s.human_pass_cursor || *s.human_pass_cursor>=240 ||
           s.human_pass_steps || !s.ordinary_pass_candidates ||
           s.recovery->attack_subtype>=64 || s.action->move_flags>31 ||
           !s.special_move_context || !s.special_move_context->prepared_strength32 ||
           !s.special_move_context->move_cost43f || *s.special_move_context->move_cost43f>1023 ||
           bool(s.ordinary_pass_recipient)!=pass_confirmed)
            invalid_prefix();
        const auto& context=*s.ordinary_pass_candidates;const auto& candidates=context.candidates;
        if(candidates.count>4 || candidates.allied_count>candidates.count ||
           (!context.scanned && (candidates.count || candidates.allied_count)) ||
           (candidates.allied_count && candidates.allied_count!=candidates.count))
            invalid_prefix();
        for(unsigned n=0;n<candidates.ids.size();++n) {
            const auto id=candidates.ids[n];
            if(n>=candidates.count?id!=0:id==s.current.field.ball_owner || !id || id>21 || id==11 ||
               (n && id<=candidates.ids[n-1]) || ((n<candidates.allied_count)!=(id<11)))
                invalid_prefix();
        }
        if(pass_confirmed) {
            bool found=*s.ordinary_pass_recipient==255 && !candidates.allied_count;
            for(unsigned n=0;n<candidates.allied_count;++n)
                if(candidates.ids[n]==*s.ordinary_pass_recipient)found=true;
            if(!found)invalid_prefix();
        }
    }
    if(ready || prepared || defense) {
        if(menu || (s.current.field.side==0 && (defense?(s.action->action!=0 && s.action->action!=2):s.action->action>2)))invalid_prefix();
        if(prepared || defense || s.current.field.side==0) {
            if(!s.special_move_context || !s.special_move_context->prepared_strength32 || !s.special_move_context->move_cost43f ||
                s.action->move_flags>31)invalid_prefix();
        } else if(s.special_move_context && s.special_move_context->prepared_strength32)invalid_prefix();
        if(!prepared && !defense && s.current.field.side==0 && (s.recovery->attack_subtype>=64 ||
            *s.special_move_context->move_cost43f>1023))invalid_prefix();
        if((prepared || defense) && (s.recovery->attack_subtype&64u))invalid_prefix();
    }
    // Validate the retained low-control payload independently. The current
    // prefix owns one GK, whereas the predecessor's field-selection validator
    // owns only field IDs. This validation-only view does not execute a
    // predecessor operation or reinterpret unread601/HDC as new input.
    auto predecessor=s;predecessor.phase=Phase::goal_area_action;
    predecessor.current.field.selected_defenders=0;
    // After selector2 (or menu action confirmation), 043B owns the new action
    // choice, while unrefreshed 05FE from an action2 predecessor remains intact.
    if(!before_choice)predecessor.action->action=2;
    // After selector2, an explicitly checked target belongs to the current
    // field choice rather than to the predecessor's inactive low-control view.
    predecessor.area_ai_target.reset();
    if(pass_selecting) {
        predecessor.current.clock.ball_mode=0;
        predecessor.human_pass_cursor.reset();
        predecessor.human_pass_steps=0;
        predecessor.ordinary_pass_candidates.reset();
        predecessor.ordinary_pass_recipient.reset();
    }
    if(defense)predecessor.area_contact.reset();
    if(predecessor.special_move_context)predecessor.special_move_context->menu.reset();
    if(!predecessor.area_special_pressed && !predecessor.area_special_option && !predecessor.area_special_decision &&
       (predecessor.area_special_cursor<=8 || predecessor.area_special_cursor==64 || predecessor.area_special_cursor==65))
        predecessor.area_special_cursor=0;
    validate_saved_classic_control(predecessor);
}
PhaseSessionState begin_classic_direct_keeper(const PhaseSessionState& input) {
    if(input.phase!=Phase::goal_area_action)
        throw std::invalid_argument("Direct-keeper86F6 entry requires the actual goal-area action boundary");
    if(!input.area_special_pressed && !input.area_special_option && !input.area_special_decision &&
       (input.area_special_cursor<=8 || input.area_special_cursor==64 || input.area_special_cursor==65)) {
        auto normalized=input;normalized.area_special_cursor=0;
        validate_saved_classic_control(normalized);
    } else validate_saved_classic_control(input);
    auto s=input;
    //86F6 does not write61A. Retiring its old logical area view therefore
    // transfers the represented physical byte instead of inventing a reset.
    retain_session_area_counter(s);s.area_ai_target.reset();
    s.action->menu_route=3;s.current.field.selected_defenders=1;
    const auto opposing_keeper=static_cast<std::uint8_t>(s.current.field.side^11u);
    s.scheduling->selected_ids[0]=opposing_keeper;s.recovery->opposing_player=opposing_keeper;
    s.phase=Phase::direct_keeper_entry;
    validate_saved_classic_direct_keeper(s);return s;
}
PhaseSessionState choose_classic_direct_keeper_ai(const PhaseSessionState& input,const ShotContent& content) {
    validate_saved_classic_direct_keeper(input);
    if(input.phase!=Phase::direct_keeper_entry)
        throw std::invalid_argument("Direct-keeper selector2 requires its unconsumed611 prefix");
    auto s=input;
    if(input.current.field.side) {
        const auto choice=choose_classic_field_attack(input,content);
        s.action->action=choice.action;s.recovery->attack_subtype=choice.raw_subtype;
        s.current.field.random_first=choice.random_first;s.area_ai_target.reset();
        if(choice.recipient && choice.cell)s.area_ai_target=PhaseSessionState::AreaAiTarget{*choice.recipient,*choice.cell,0};
        (void)apply_classic_field_ai_story_prelude(s,choice.story_candidate);
    } else {
        if(!content.ai_keeper_choice || (!input.human_defense_choices && !input.area_defense))
            throw std::invalid_argument("Direct keeper AI requires its profile provider and represented unread HDC history");
        const auto& p=input.current.field.roster[11];
        const auto choice=choose_opponent_keeper_action({11,p.type,static_cast<std::uint8_t>(p.stamina),
            static_cast<std::uint8_t>(p.stamina>>8),p.level},content.goalkeepers,input.action->menu_route,
            input.current.field.random_first,*content.ai_keeper_choice);
        s.keeper_menu_action=choice.action;
        if(!s.special_move_context)s.special_move_context=SpecialMoveSessionContext{};
        s.special_move_context->defense_subtype43e=choice.subtype;
        if(s.human_defense_choices) {
            s.human_defense_choices->actions[0]=choice.action;s.human_defense_choices->subtypes[0]=choice.subtype;
        }
        if(s.area_defense) {
            s.area_defense->actions[0]=choice.action;s.area_defense->subtypes[0]=choice.subtype;
        }
    }
    s.phase=Phase::direct_keeper_menu_pending;validate_saved_classic_direct_keeper(s);return s;
}
ActionMenuResult open_classic_direct_keeper_menu(const PhaseSessionState& input,const ClassicDirectKeeperMenuContent& content,
    std::optional<FieldEncounterPresentation> observation) {
    validate_saved_classic_direct_keeper(input);
    if(input.phase!=Phase::direct_keeper_menu_pending || !observation ||
        (observation->facing!=0 && observation->facing!=64) || observation->effect_random_first ||
        observation->result_effect_random_first || (input.current.field.side && !content.human_keeper_labels))
        throw std::invalid_argument("Direct-keeper menu requires612, actual coalesced P and its role-specific labels without effect samples");
    ActionMenuResult out{apply_field_encounter_presentation(input,*observation)};auto& s=out.state;
    s.current.clock.ball_mode=0;s.action->auxiliary=0;s.action->cursor=0;s.control->display_parameter=0;
    if(s.special_move_context)s.special_move_context->prepared_strength32.reset();
    if(s.current.field.side) {
        if(!s.special_move_context)s.special_move_context=SpecialMoveSessionContext{};
        s.special_move_context->defense_subtype43e=std::uint8_t{0};
    }
    if(s.special_move_context && !has_special_move_context_data(*s.special_move_context))s.special_move_context.reset();
    s.phase=Phase::human_action_menu;
    const auto labels=s.current.field.side?*content.human_keeper_labels:
        std::array<std::uint8_t,2>{content.actions.titles[3],content.actions.backgrounds[3]};
    out.presentation={{ControlPresentationKind::script,49},{ControlPresentationKind::clear_overlay,0},
        {ControlPresentationKind::display,labels[0]},{ControlPresentationKind::display,labels[1]}};
    validate_saved_classic_direct_keeper(s);return out;
}
ActionMenuResult poll_classic_direct_keeper_menu(const PhaseSessionState& input,std::uint8_t pressed,const ShotContent& content) {
    validate_saved_classic_direct_keeper(input);
    if(input.phase!=Phase::human_action_menu)
        throw std::invalid_argument("Direct-keeper polling requires its actual human-menu18 boundary");
    if(input.current.field.side==0) {
        if(!content.action_menu)throw std::invalid_argument("Direct HOME menu requires its action directions/icons");
        // The common D5E5 poll already owns the HOME43B/61E/61F stores.
        // Use the real route3 state, without changing its phase or route.
        auto out=poll_human_action_menu(input,pressed,*content.action_menu);
        validate_saved_classic_direct_keeper(out.state);return out;
    }
    if(!content.direct_keeper_flow || !content.direct_keeper_flow->human_keeper_directions ||
        !content.area_defense_menu || !content.area_defense_menu->home_keeper_icons)
        throw std::invalid_argument("Direct AWAY menu requires its route3 Z directions and seven D548 icons");
    const auto& directions=*content.direct_keeper_flow->human_keeper_directions;
    const auto& icons=*content.area_defense_menu->home_keeper_icons;
    ActionMenuResult out{input};auto& s=out.state;auto& menu=*s.action;
    const auto buttons=pressed&15u;
    if(buttons) {
        unsigned direction=0;while(direction<3u && !(buttons&(1u<<direction)))++direction;
        const auto action=direction<directions.size()?directions[direction]:std::uint8_t{255};
        if(action!=255) {
            if(action>=icons.size())throw std::invalid_argument("Direct keeper menu action is outside D548 icons");
            // D2D4's raw-type gate ignores this direction, not the whole
            // poll: A may still confirm a previously selected ordinary move.
            if(action!=2 || input.current.field.roster[0].type==34) {
                s.keeper_menu_action=action;
                menu.cursor=static_cast<std::uint8_t>(((menu.cursor&3u)==direction?menu.cursor:direction)|128u);
            }
        }
    }
    if((pressed&128u) && (menu.cursor&128u)) {
        s.phase=Phase::attack_choice_pending;out.confirmed=true;
        validate_saved_classic_direct_keeper(s);return out;
    }
    if(!(menu.cursor&128u)){validate_saved_classic_direct_keeper(s);return out;}
    if(!(menu.cursor&32u)){menu.cursor|=32u;menu.flash_counter=0;}
    if(menu.flash_counter){--menu.flash_counter;validate_saved_classic_direct_keeper(s);return out;}
    menu.flash_counter=13;menu.cursor^=64u;
    const auto icon=static_cast<std::uint8_t>(icons[*s.keeper_menu_action]|((menu.cursor&64u)?0u:128u));
    out.presentation.push_back({ControlPresentationKind::sprite,icon});
    validate_saved_classic_direct_keeper(s);return out;
}
PhaseSessionState begin_classic_direct_keeper_attack_menu(const PhaseSessionState& input,const ShotContent& content) {
    validate_saved_classic_direct_keeper(input);
    if(input.phase!=Phase::attack_choice_pending || input.current.field.side ||
        (input.special_move_context && input.special_move_context->menu))
        throw std::invalid_argument("Direct HOME D67C requires its fresh confirmed19 action");
    return begin_session_special_move_menu(input,input.current.field.ball_owner,SpecialMoveNamespace::field_attack,
        input.action->action,content);
}
PhaseSessionState inspect_classic_direct_keeper_attack_menu(const PhaseSessionState& input,const ShotContent& content) {
    validate_saved_classic_direct_keeper(input);
    if(input.phase!=Phase::attack_choice_pending || input.current.field.side || !input.special_move_context ||
        !input.special_move_context->menu || input.special_move_context->menu->stage!=SpecialMoveMenuStage::raw_returned)
        throw std::invalid_argument("Direct HOME D717 requires its unconsumed raw menu return");
    return inspect_session_special_move_menu(input,content);
}
PhaseSessionState cancel_classic_direct_keeper_attack_menu(const PhaseSessionState& input) {
    validate_saved_classic_direct_keeper(input);
    if(input.phase!=Phase::attack_choice_pending || input.current.field.side || !input.special_move_context ||
        !input.special_move_context->menu)
        throw std::invalid_argument("Direct HOME chooser cancel/denial requires an active menu");
    const auto stage=input.special_move_context->menu->stage;
    if(stage!=SpecialMoveMenuStage::canceled && stage!=SpecialMoveMenuStage::denied)
        throw std::invalid_argument("Direct HOME outer menu return requires canceled or denied chooser stage");
    auto s=input;
    s.special_move_context->menu.reset();
    if(stage==SpecialMoveMenuStage::denied)s.special_move_context->prepared_strength32.reset();
    if(!has_special_move_context_data(*s.special_move_context))s.special_move_context.reset();
    s.recovery->attack_subtype=0;
    s.action->cursor=0;
    s.phase=Phase::human_action_menu;
    validate_saved_classic_direct_keeper(s);
    return s;
}
ActionMenuResult begin_classic_direct_keeper_pass_target(const PhaseSessionState& input) {
    validate_saved_classic_direct_keeper(input);
    if(input.phase!=Phase::attack_choice_pending || input.current.field.side || input.action->action!=1 ||
        !input.special_move_context || !input.special_move_context->menu)
        throw std::invalid_argument("Direct HOME D7E8 target requires inspected route3 pass");
    const auto& menu=*input.special_move_context->menu;
    if(menu.stage!=SpecialMoveMenuStage::inspected || !menu.inspection || !menu.inspection->affordable)
        throw std::invalid_argument("Direct HOME D7E8 target requires an affordable inspected pass");
    auto s=input;const auto& f=s.current.field;
    std::array<std::array<std::uint8_t,2>,22> positions{};
    for(unsigned id=1;id<22;++id) {
        if(id==11)continue;
        const auto& m=f.motion[field_motion_index(static_cast<std::uint8_t>(id))];
        positions[id]={{static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8)}};
    }
    s.special_move_context->menu.reset();
    s.current.clock.ball_mode=129;
    s.human_pass_cursor=f.ball_cell;
    s.human_pass_steps=0;
    s.ordinary_pass_candidates=OrdinaryPassCandidateContext{true,select_ordinary_pass_candidates(f.ball_owner,f.ball_cell,positions)};
    s.ordinary_pass_recipient.reset();
    s.phase=Phase::ordinary_human_pass_target;
    validate_saved_classic_direct_keeper(s);
    return ActionMenuResult{std::move(s),{{ControlPresentationKind::script,56},{ControlPresentationKind::display,15}}};
}
PhaseSessionState cancel_classic_direct_keeper_pass_target(const PhaseSessionState& input) {
    validate_saved_classic_direct_keeper(input);
    if(input.phase!=Phase::ordinary_human_pass_target || input.current.field.side || input.action->action!=1)
        throw std::invalid_argument("Direct HOME D839 cancel requires an active route3 pass target");
    auto s=input;
    s.human_pass_cursor.reset();
    s.human_pass_steps=0;
    s.ordinary_pass_candidates.reset();
    s.ordinary_pass_recipient.reset();
    s.current.clock.ball_mode=0;
    s.recovery->attack_subtype=0;
    s.action->cursor=0;
    if(s.special_move_context) {
        s.special_move_context->prepared_strength32.reset();
        if(!has_special_move_context_data(*s.special_move_context))s.special_move_context.reset();
    }
    s.phase=Phase::human_action_menu;
    validate_saved_classic_direct_keeper(s);
    return s;
}
PhaseSessionState confirm_classic_direct_keeper_pass_target(const PhaseSessionState& input,
    std::optional<std::uint8_t> recipient_index) {
    validate_saved_classic_direct_keeper(input);
    if(input.phase!=Phase::ordinary_human_pass_target)
        throw std::invalid_argument("Direct HOME pass confirmation requires an active route3 pass target");
    const auto& candidates=input.ordinary_pass_candidates->candidates;
    std::uint8_t recipient=255;
    if(recipient_index) {
        if(candidates.allied_count<2 || *recipient_index>=candidates.allied_count)
            throw std::invalid_argument("Direct HOME pass recipient index is outside current cell candidates");
        recipient=candidates.ids[*recipient_index];
    } else {
        if(candidates.allied_count>1)
            throw std::invalid_argument("Multiple pass candidates in target cell require explicit index selection");
        recipient=candidates.allied_count?candidates.ids[0]:std::uint8_t{255};
    }
    auto s=input;
    s.ordinary_pass_recipient=recipient;
    s.phase=Phase::ordinary_human_pass_confirmed;
    validate_saved_classic_direct_keeper(s);
    return s;
}
PhaseSessionState finish_classic_direct_keeper_pass_target(const PhaseSessionState& input) {
    validate_saved_classic_direct_keeper(input);
    if(input.phase!=Phase::ordinary_human_pass_confirmed)
        throw std::invalid_argument("Direct HOME D70C pass readiness requires confirmed pass target");
    auto s=input;
    s.area_ai_target=PhaseSessionState::AreaAiTarget{*s.ordinary_pass_recipient,*s.human_pass_cursor,0};
    s.human_pass_cursor.reset();
    s.human_pass_steps=0;
    s.ordinary_pass_candidates.reset();
    s.ordinary_pass_recipient.reset();
    s.current.clock.ball_mode=0;
    s.phase=Phase::direct_keeper_attack_ready;
    validate_saved_classic_direct_keeper(s);
    return s;
}
PhaseSessionState finish_classic_direct_keeper_attack_menu(const PhaseSessionState& input,
    std::optional<FieldEncounterPresentation> observation) {
    validate_saved_classic_direct_keeper(input);require_presentation(observation);
    if(input.phase!=Phase::attack_choice_pending || input.current.field.side || !input.special_move_context ||
        !input.special_move_context->menu)
        throw std::invalid_argument("Direct HOME handler return requires its inspected19 menu");
    const auto& menu=*input.special_move_context->menu;
    if(input.action->action==1 || input.action->action==3)
        throw std::invalid_argument("Direct HOME pass/one-two requires its actual route3 target boundary");
    const bool story18_fresh=input.action->action==0 && menu.stage==SpecialMoveMenuStage::normalized &&
        menu.normalized_subtype && *menu.normalized_subtype==18 &&
        (!input.special_move_context->flags448 || *input.special_move_context->flags448==0);
    if((input.action->action==0 && (menu.stage!=SpecialMoveMenuStage::normalized ||
        !menu.normalized_subtype || story18_fresh)) ||
        (input.action->action==2 && menu.stage!=SpecialMoveMenuStage::inspected) ||
        !menu.inspection || !menu.inspection->affordable)
        throw std::invalid_argument("Direct HOME return requires an accepted normalized shot or inspected dribble without a story continuation");
    auto s=apply_field_encounter_presentation(input,*observation);
    // Actual D7178288/828C are the final32 writers through this caller's
    // CC46 return. Retain their typed base, distinct from unprepared61C.
    s.special_move_context->menu.reset();s.phase=Phase::direct_keeper_attack_ready;
    validate_saved_classic_direct_keeper(s);return s;
}
ActionMenuResult launch_classic_direct_keeper_pass_flight(const PhaseSessionState& input,
    const AreaShotFlightPosition& position,const ShotContent& content,
    const PassDistanceContent& pass_distance,const BallVelocityContent& velocity) {
    validate_saved_classic_direct_keeper(input);
    if(input.phase!=Phase::attack_prepared || input.action->action!=1 || !input.area_ai_target ||
       !content.movement || !content.ai_pass_defense)
        throw std::invalid_argument("Direct 1E:DE52 pass flight requires prepared pass, target and movement/zone content");
    auto s=input;auto& f=s.current.field;
    auto target=*s.area_ai_target;
    if(target.recipient!=255)target.cell=current_pass_receiver_position(f,target.recipient).cell;
    s.area_ai_target=target;
    s.action->auxiliary=0;
    if(!(s.recovery->attack_subtype&63u)) {
        auto category=[&](std::uint8_t x,std::uint8_t y)->std::optional<std::uint8_t> {
            const auto fx=static_cast<std::uint8_t>(f.side==0?x^255u:x);
            if(fx>=96)return {};
            const auto fy=static_cast<std::uint8_t>((y&128u)?y^255u:y);
            if(fx<48 || fy<80 || fy>=176)throw std::invalid_argument("Direct pass classification is outside cell grid");
            const auto cell=((unsigned(fx)-48u)/8u)*12u+(unsigned(fy)-80u)/8u;
            for(const auto& row:content.ai_pass_defense->cells)if(row[0]==cell)return row[1];
            return content.ai_pass_defense->cells[0][1];
        };
        const auto current=category(f.ball_x,f.ball_y);
        if(current && !*current) {
            const auto dest=category(static_cast<std::uint8_t>(52u+8u*(target.cell/12u)),
                static_cast<std::uint8_t>(84u+8u*(target.cell%12u)));
            if(dest && *dest && *dest!=4)s.action->auxiliary=128;
        }
    }
    const auto distance=calculate_pass_distance(f.ball_x,f.ball_y,target.cell,pass_distance);
    s.recovery->ball_variant=0;
    s.current.clock.ball_mode=0;
    s.physical_ball_distance62b=distance;
    retire_session_area_counter_history(s);
    if(s.special_move_context) {
        s.special_move_context->prepared_strength32.reset();
        if(!has_special_move_context_data(*s.special_move_context))s.special_move_context.reset();
    }
    s.keeper_area.reset();s.area_defense.reset();s.area_contact.reset();s.keeper_menu_action.reset();
    s.saved_ball_flight_flag=1;
    f.selected_defenders=0;s.area_defender_cursor=0;f.elapsed=0;
    s.shot_flight=ShotFlightContext{distance,target.cell,static_cast<std::uint8_t>((s.action->auxiliary&128u)?38:255),false};
    BallTrajectoryContext trajectory{
        static_cast<std::uint16_t>((unsigned(f.ball_x)<<8u)|position.x_fraction),
        static_cast<std::uint16_t>((unsigned(f.ball_y)<<8u)|position.y_fraction),
        position.prior_vx,position.prior_vy,s.recovery->x_jitter_control,1};
    if(f.ball_cell==target.cell)s.phase=Phase::ordinary_pass_flight_arrival;
    else {
        trajectory.direction=calculate_player_direction({trajectory.x,trajectory.y,target.cell,0},f.ball_cell,content.movement->geometry);
        const auto moved=calculate_ball_velocity(trajectory.direction,velocity);
        trajectory.vx=moved.x;trajectory.vy=moved.y;
        s.recovery->x_jitter_control=trajectory.direction;
        s.phase=Phase::ordinary_pass_flight_ready;
    }
    s.ball_trajectory=trajectory;
    validate_phase_session(s);
    return ActionMenuResult{std::move(s),{{ControlPresentationKind::script,24}}};
}
PhaseSessionState acknowledge_classic_direct_keeper_confirmation(const PhaseSessionState& input,
    std::optional<FieldEncounterPresentation> observation) {
    validate_saved_classic_direct_keeper(input);require_presentation(observation);
    if(input.phase!=Phase::attack_choice_pending || input.current.field.side!=11 ||
        (input.special_move_context && input.special_move_context->menu))
        throw std::invalid_argument("Direct AWAY CC46 requires its confirmed19 goalkeeper action");
    auto s=apply_field_encounter_presentation(input,*observation);s.phase=Phase::direct_keeper_attack_ready;
    validate_saved_classic_direct_keeper(s);return s;
}
SessionAttackResult prepare_classic_direct_keeper_attack(const PhaseSessionState& input,const ShotContent& content,
    std::optional<std::array<std::uint8_t,2>> random) {
    validate_saved_classic_direct_keeper(input);
    if(input.phase!=Phase::direct_keeper_attack_ready || !random)
        throw std::invalid_argument("Direct8F72 requires actual8718 readiness and preparation-time E2/E3");
    const auto& f=input.current.field;const auto& actor=f.roster[f.ball_owner];
    //8718's selector6 dispatch executes ASL/ADC before this loader, clearing
    // its entry carry. Later HOME energy/AWAY power establish their own carry;
    // no host C600 carry observation belongs to this original call.
    const auto prepared=prepare_attacking_action({{f.ball_owner,actor.type,static_cast<std::uint8_t>(actor.stamina),
        static_cast<std::uint8_t>(actor.stamina>>8),actor.level},input.action->action,input.recovery->ball_variant,
        input.recovery->attack_subtype,f.side,f.selected_defenders,(*random)[0],(*random)[1],false},content.field_players,content.attack);
    auto s=input;s.current.field.random_first=(*random)[0];s.current.field.random_second=(*random)[1];
    s.current.field.roster[f.ball_owner].stamina=prepared.energy.stamina;s.action->power=prepared.action_power.power;
    s.action->move_effect=prepared.preparation.move_effect;s.action->move_flags=prepared.move_flags;
    s.recovery->attack_subtype=prepared.action_power.subtype;
    if(!s.special_move_context)s.special_move_context=SpecialMoveSessionContext{};
    s.special_move_context->move_cost43f=prepared.energy.cost;s.special_move_context->prepared_strength32=prepared.action_power.base;
    s.phase=Phase::attack_prepared;validate_saved_classic_direct_keeper(s);return {std::move(s),prepared};
}
ClassicDirectKeeperDefensePreparation prepare_classic_direct_keeper_defense(const PhaseSessionState& input,const ShotContent& content) {
    validate_saved_classic_direct_keeper(input);
    if(input.phase!=Phase::attack_prepared || (input.action->action!=0 && input.action->action!=2) ||
        !input.keeper_menu_action || (*input.keeper_menu_action!=5 && *input.keeper_menu_action!=6) ||
        !input.special_move_context || !input.special_move_context->defense_subtype43e || !content.direct_keeper_challenge)
        throw std::invalid_argument("Direct selector8 requires a prepared shot/dribble and ordinary GK5/6 move content");
    const auto id=input.recovery->opposing_player;const auto& player=input.current.field.roster[id];
    const auto prepared=prepare_direct_keeper_action({id,player.type,static_cast<std::uint8_t>(player.stamina),
        static_cast<std::uint8_t>(player.stamina>>8),player.level},*input.keeper_menu_action,
        *input.special_move_context->defense_subtype43e,content.goalkeepers,content.direct_keeper_challenge->moves,content.keeper.strength_curve);
    //8FF3 clears the weakness scratch on both branches. Side0 skips the
    // whole debit; side11 uses ATTACK43B/C in its Type32 guard.
    const auto energy=calculate_energy({player.stamina,prepared.stamina_cost,player.type,input.current.field.side,
        input.action->action,input.recovery->attack_subtype,true,false});
    auto s=input;s.current.field.roster[id].stamina=energy.stamina;
    auto& context=*s.special_move_context;context.prepared_strength32=prepared.base_strength;
    context.move_cost43f=energy.cost;context.defense_effect445=prepared.move_effect;
    // Until mode4 runs,619/strength/score are unconsumed context defaults;
    // the existing physical612/616 bytes retain their prior values.
    s.area_contact=AreaContactContext{s.area_defender_cursor,*s.keeper_menu_action,*context.defense_subtype43e,
        prepared.move_effect,prepared.base_strength,energy.cost,0,0,0,s.area_sequence_result,energy.weakened};
    s.phase=Phase::direct_keeper_prepared;validate_saved_classic_direct_keeper(s);
    return {std::move(s),prepared,energy};
}
ClassicDirectKeeperDefenseComparison compare_classic_direct_keeper_defense(const PhaseSessionState& input,const ShotContent& content,
    const ClassicDirectKeeperComparisonObservation& observation) {
    validate_saved_classic_direct_keeper(input);
    if(input.phase!=Phase::direct_keeper_prepared || !observation.random_values || !observation.retained62b ||
        (input.physical_ball_distance62b && input.physical_ball_distance62b!=observation.retained62b))
        throw std::invalid_argument("Direct mode4 requires fresh comparison E2/E3 and consistent actual062B");
    const auto slot=static_cast<unsigned>(*input.keeper_menu_action-5u);
    const FieldComparisonSelection* row=nullptr;
    if(input.action->action==0 && content.direct_keeper_challenge)
        row=&content.direct_keeper_challenge->shot_comparisons[slot];
    else if(input.action->action==2 && content.direct_keeper_flow)
        row=&content.direct_keeper_flow->dribble_comparisons[slot];
    const auto index=static_cast<std::uint8_t>(2u*input.action->action+slot);
    if(!row || row->table_index!=index)
        throw std::invalid_argument("Missing owning direct-keeper comparison row");
    const auto& field=input.current.field;const auto& keeper=field.keepers[field.side?0:1];
    const auto& contact=*input.area_contact;const auto& pair=*observation.random_values;
    const auto comparison=calculate_direct_keeper_challenge({input.action->power,
        {contact.defender_power,pair[0],pair[1],row->range,row->offset,contact.weakened,row->eligible,
            input.action->menu_route,input.recovery->opposing_player,*input.special_move_context->defense_subtype43e},
        0,keeper.timer,*observation.retained62b,keeper.penalty,row->thresholds});
    auto s=input;s.current.field.random_first=pair[0];s.current.field.random_second=pair[1];
    s.physical_ball_distance62b=*observation.retained62b;
    s.special_move_context->prepared_strength32=comparison.base;s.special_move_context->defense_subtype43e=comparison.subtype;
    auto& result=*s.area_contact;result.defender_power=comparison.base;result.strength=comparison.strength;
    //8EE9 owns the619 quarter store, without the field caller's61C debit.
    result.loss=static_cast<std::uint8_t>(comparison.strength>>2);result.score=comparison.score;
    result.defense_subtype=comparison.subtype;result.result=comparison.result_code;s.area_sequence_result=comparison.result_code;
    s.phase=Phase::direct_keeper_compared;validate_saved_classic_direct_keeper(s);return {std::move(s),comparison};
}
ActionMenuResult postcheck_classic_direct_keeper_defense(const PhaseSessionState& input) {
    validate_saved_classic_direct_keeper(input);
    if(input.phase!=Phase::direct_keeper_compared)
        throw std::invalid_argument("Direct8E33 requires its unconsumed raw numeric comparison");
    const auto& field=input.current.field;FieldInterruptionState status{};
    status.status[0]=field.keepers[0].stun;status.status[11]=field.keepers[1].stun;
    for(unsigned id=1;id<22;++id)if(id!=11)
        status.status[id]=field.motion[field_motion_index(static_cast<std::uint8_t>(id))].status;
    status.keeper_penalties={field.keepers[0].penalty,field.keepers[1].penalty};
    const auto checked=resolve_field_interruption({input.area_contact->result,field.selected_defenders,
        input.recovery->opposing_player,input.area_contact->defense_action,field.side,field.ball_x,field.ball_y,field.random_first,status});
    ActionMenuResult out{input};auto& s=out.state;s.area_contact->result=checked.result_code;s.area_sequence_result=checked.result_code;
    if(checked.triggered) {
        s.current.field.keepers[0].stun=checked.state.status[0];s.current.field.keepers[1].stun=checked.state.status[11];
        for(unsigned id=1;id<22;++id)if(id!=11)
            s.current.field.motion[field_motion_index(static_cast<std::uint8_t>(id))].status=checked.state.status[id];
        for(unsigned n=0;n<2;++n)s.current.field.keepers[n].penalty=checked.state.keeper_penalties[n];
    }
    // All routes still execute script10 before result/restart dispatch.
    s.phase=Phase::direct_keeper_result_pending;out.presentation.push_back({ControlPresentationKind::script,10});
    validate_saved_classic_direct_keeper(s);return out;
}
}
