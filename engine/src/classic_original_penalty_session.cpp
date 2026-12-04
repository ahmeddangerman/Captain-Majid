#include "captain/classic_original_penalty_session.hpp"
#include <algorithm>
#include <stdexcept>

namespace captain {
namespace {
using Stage=ClassicOriginalPenaltyStage;
using Event=ClassicOriginalPenaltyEvent;
[[noreturn]] void invalid(const char* message) {throw std::invalid_argument(message);}
bool side_valid(std::uint8_t side) {return side==0 || side==11;}
bool physical_action(std::uint8_t action) {return action>=7 && action<=9;}
bool empty_special(const SpecialMoveSessionContext& c) {
    return !has_special_move_context_data(c);
}
void input_for(const ClassicOriginalPenaltyInput& i,Event event,unsigned allowed=0) {
    const auto& o=i.observed;
    const unsigned present=(o.opening_e2?1u:0u)|(o.selector_random?2u:0u)|(o.attack_random?4u:0u)|
        (o.comparison_random?8u:0u)|(o.presentation?16u:0u);
    if(i.event!=event || (event!=Event::buttons && (i.held || i.pressed)) || (present&~allowed))
        invalid("Original penalty input does not belong to this operation");
}
void presentation(PhaseSessionState& s,const FieldEncounterPresentation& p) {
    if(p.result_effect_random_first || p.effect_random_first)
        invalid("Original PK presentation has no declared effect-call operation");
    s.control->facing=p.facing;s.control->motion_requested=p.motion;
    if(p.display_flags) {
        if(s.experience)s.experience->totals[10]=static_cast<std::uint16_t>(
            (s.experience->totals[10]&255u)|(unsigned(*p.display_flags)<<8));
    }
}
void script(ClassicOriginalPenaltyAdvance& out,std::uint8_t id) {
    out.presentation.push_back({ControlPresentationKind::script,id});
}
FieldPlayerRecord record(const FieldPhaseState& f,std::uint8_t id) {
    const auto& p=f.roster[id];return {id,p.type,static_cast<std::uint8_t>(p.stamina),
        static_cast<std::uint8_t>(p.stamina>>8),p.level};
}
void select_kicker(ClassicOriginalPenaltyAdvance& out) {
    auto& s=out.state;const auto& p=*s.original_penalty;
    s.current.field.ball_owner=select_classic_penalty_order_kicker({p.order431},
        s.control->last_carrier_cell,s.current.field.side);
    s.original_penalty->stage=Stage::kicker_presentation;script(out,34);
}
void open_action_menu(ClassicOriginalPenaltyAdvance& out,const ClassicOriginalPenaltyContent& c) {
    if(!c.menus || (out.state.current.field.side && !c.away_menu))
        invalid("Original PK action menu needs its owning presentation provider");
    auto& s=out.state;s.recovery->attack_subtype=0;s.recovery->ball_variant=0;
    if(!s.special_move_context)s.special_move_context=SpecialMoveSessionContext{};
    s.special_move_context->defense_subtype43e=std::uint8_t{0};
    //C600 redraws player statistics and reuses32/33 for UI values. This
    // adapter does not model that loader; D717/9524 can establish it later.
    s.special_move_context->prepared_strength32.reset();
    s.action->menu_route=5;s.current.clock.ball_mode=0;s.action->auxiliary=0;s.action->cursor=0;
    s.original_penalty->stage=Stage::action_menu;
    out.presentation.push_back({ControlPresentationKind::display,
        s.current.field.side?c.away_menu->away_background:c.menus->backgrounds[5]});
    out.presentation.push_back({ControlPresentationKind::display,
        s.current.field.side?c.away_menu->away_title:c.menus->titles[5]});
}
void inspect_home_attack(PhaseSessionState& s,const ClassicOriginalPenaltyContent& c) {
    if(!c.goal || !c.field || !c.curve)invalid("Original PK D717 needs its field stat providers");
    validate_goal_foul_content(*c.goal);
    const auto slot=unsigned(s.action->action)-7u;
    const auto& move=c.goal->attack_moves[slot];
    const auto profile=resolve_field_player_profile(record(s.current.field,s.current.field.ball_owner),*c.field);
    const auto skill=c.goal->attack_skill_selectors[slot][0];
    const auto index=standard_skill_index(profile.skills[skill],
        s.current.field.roster[s.current.field.ball_owner].level,move.skill_modifier);
    if(!s.special_move_context)s.special_move_context=SpecialMoveSessionContext{};
    auto& x=*s.special_move_context;
    x.move_cost43f=static_cast<std::uint16_t>(unsigned(move.cost_low)|((unsigned(move.cost_high_flags)&3u)<<8));
    x.prepared_strength32=static_cast<std::uint16_t>((*c.curve)[index]);
    s.action->move_effect=move.effect;s.action->move_flags=static_cast<std::uint8_t>(move.cost_high_flags>>3);
    s.recovery->attack_subtype=0;s.original_penalty->count430=std::uint8_t{0};
}
void redraw_order_stat_actor(PhaseSessionState& s,unsigned count) {
    const auto& order=s.original_penalty->order431;std::array<bool,11> selected{};
    for(unsigned i=0;i<count;++i)selected[order[i]]=true;
    //986D seeds441=1.24:8C04 skips selected IDs in49, and8C43 stores
    // one past each available ID. Reaching11 while skipping returns WITHOUT
    // another store, so trailing selected IDs change the final actor.
    std::uint8_t actor=1;
    for(std::uint8_t id=1;id<=10;++id)if(!selected[id])actor=static_cast<std::uint8_t>(id+1u);
    s.current.field.ball_owner=actor;
}
void poll_order(PhaseSessionState& s,std::uint8_t pressed) {
    auto& p=*s.original_penalty;auto count=unsigned(*p.count430),cursor=unsigned(*p.cursor624);bool redraw=false;
    if(pressed&12u) {
        if(pressed&4u)cursor=std::min(cursor+1u,9u-count);
        else if(cursor)--cursor;
    }
    if((pressed&64u) && count){--count;redraw=true;}
    if(pressed&128u) {
        if(count==5) {
            std::array<std::uint8_t,5> selected{};std::copy_n(p.order431.begin(),5,selected.begin());
            p.order431=complete_classic_penalty_kicker_order(selected).ids;
            p.order_known_mask=1023;p.count430=std::uint8_t{10};p.cursor624=static_cast<std::uint8_t>(cursor);
            p.stage=Stage::order_returned;s.control->display_parameter=0;
            if(s.experience)s.experience->totals[10]=static_cast<std::uint16_t>((s.experience->totals[10]&255u)|256u);
            return;
        }
        std::array<bool,11> selected{};
        for(unsigned i=0;i<count;++i)selected[p.order431[i]]=true;
        unsigned remaining=cursor;std::uint8_t id=1;
        for(;id<=10;++id)if(!selected[id]) {if(!remaining)break;--remaining;}
        p.order431[count]=id;p.order_known_mask|=static_cast<std::uint16_t>(1u<<count);++count;
        cursor=std::min(cursor,9u-count);redraw=true;
    }
    p.count430=static_cast<std::uint8_t>(count);p.cursor624=static_cast<std::uint8_t>(cursor);
    if(redraw)redraw_order_stat_actor(s,count);
}
void poll_action(ClassicOriginalPenaltyAdvance& out,const ClassicOriginalPenaltyInput& input,
    const ClassicOriginalPenaltyContent& c) {
    if(!c.menus)invalid("Original PK action polling needs the route5 direction provider");
    auto& s=out.state;auto& a=*s.action;auto& f=s.current.field;
    const auto directions=static_cast<std::uint8_t>(input.pressed&15u);
    if(directions) {
        unsigned direction=0;while(!(directions&(1u<<direction)))++direction;
        const auto action=c.menus->directions[5][direction];
        if(action!=255) {
            if(!physical_action(action))invalid("Original PK direction needs a physical action7..9");
            if(f.side)s.keeper_menu_action=action;else a.action=action;
            a.cursor=static_cast<std::uint8_t>(((a.cursor&3u)==direction?a.cursor:direction)|128u);
        }
    }
    if((input.pressed&128u) && (a.cursor&128u)) {
        if(!input.observed.selector_random || !c.goal)invalid("Original PK selector13 needs its actual random pair and content");
        const auto human=f.side?s.keeper_menu_action.value_or(255):a.action;
        if(!physical_action(human))invalid("Original PK confirmation has no selected physical action");
        if(!f.side)inspect_home_attack(s,c);
        const auto random=*input.observed.selector_random;
        const auto actions=choose_goal_foul_actions(f.side,human,random[0],random[1],*c.goal);
        f.random_first=random[0];f.random_second=random[1];a.action=actions.attack;s.keeper_menu_action=actions.defense;
        s.original_penalty->stage=Stage::actions_selected;
    } else {
        if(input.observed.selector_random)invalid("Original PK polling did not consume selector13 random values");
        if(a.cursor&128u) {
            if(!(a.cursor&32u)){a.cursor|=32u;a.flash_counter=0;}
            if(a.flash_counter)--a.flash_counter;
            else {
                a.flash_counter=13;a.cursor^=64u;
                const auto action=f.side?s.keeper_menu_action.value_or(255):a.action;
                if(!physical_action(action))invalid("Original PK icon has no selected physical action");
                out.presentation.push_back({ControlPresentationKind::sprite,static_cast<std::uint8_t>(
                    c.menus->icons[action]|((a.cursor&64u)?0u:128u))});
            }
        }
    }
}
}
bool is_classic_original_penalty_state(const PhaseSessionState& s) noexcept {
    return s.original_penalty && (s.phase==FieldSessionPhase::penalty_shootout_pending ||
        (s.phase==FieldSessionPhase::match_result_pending && s.original_penalty->stage==Stage::complete));
}
void validate_classic_original_penalty_state(const PhaseSessionState& s) {
    if(!is_classic_original_penalty_state(s))invalid("Original PK context is outside its owning phase");
    const auto& p=*s.original_penalty;const auto stage=p.stage;const auto& f=s.current.field;
    if(stage>Stage::complete || (stage==Stage::complete)!=(s.phase==FieldSessionPhase::match_result_pending) ||
       !s.score || !s.control || !s.action || !s.recovery || !side_valid(f.side) || f.ball_owner>21 ||
       s.control->controlled_player>21 || s.recovery->ball_variant>2 ||
       f.selected_defenders>5 || (f.selected_defenders && !s.scheduling) || (p.order_known_mask&~1023u) ||
       p.regulation_goals[0]!=p.regulation_goals[1])invalid("Invalid original PK owning state");
    if(s.scheduling)for(unsigned i=0;i<f.selected_defenders;++i)
        if(s.scheduling->selected_ids[i]>21)invalid("Original PK retained prefix has an invalid physical ID");
    if(s.pending || s.shot_progress || s.clearance_flight || s.clearance_race || s.restart_options ||
       s.boundary_restart || s.shot_flight || s.sampled_field_pass || s.human_pass_cursor || s.ordinary_pass_candidates ||
       s.ordinary_pass_recipient || s.ordinary_pass_defenses || s.ball_trajectory || s.keeper_decision ||
       s.kickoff_formation || s.kickoff_receiver || s.keeper_area || s.area_defense || s.area_special_option ||
       s.area_special_decision || s.area_ai_target || s.area_contact || s.area_action4_restart ||
       s.area_action4_restart_power || s.area_action4_restart_pass_counter || s.area_pass_contact)
        invalid("Original PK has an unrelated active field adapter");
    if(s.special_move_context && (empty_special(*s.special_move_context) || s.special_move_context->menu))
        invalid("Original PK has an empty or active special menu context");
    if(s.experience)validate_experience_state(*s.experience);
    const auto expected_score=stage>=Stage::final_presentation?
        merge_classic_penalty_scores(p.regulation_goals,p.goals610):p.regulation_goals;
    if(s.score->left_goals!=expected_score[0] || s.score->right_goals!=expected_score[1])
        invalid("Original PK regulation or merged score contradicts its stage");
    if(stage==Stage::order_menu) {
        if(!p.count430 || !p.cursor624 || *p.count430>5 || *p.cursor624>9u-*p.count430)
            invalid("Original PK order cursor/count is outside the remaining list");
        std::array<bool,11> used{};
        for(unsigned i=0;i<*p.count430;++i) {
            const auto id=p.order431[i];
            if(!(p.order_known_mask&(1u<<i)) || id<1 || id>10 || used[id])
                invalid("Original PK active order selection is unknown or duplicated");
            used[id]=true;
        }
    } else if(stage>=Stage::order_returned) {
        if(p.order_known_mask!=1023 || !p.count430 || !p.cursor624 || *p.count430>10)
            invalid("Original PK completed order lost its physical knowledge");
        validate_classic_penalty_kicker_order({p.order431});
        if(stage<=Stage::opening_presentation && *p.count430!=10)
            invalid("Original PK setup altered its completed order count");
    }
    if(stage>=Stage::opening_presentation) {
        if(!p.first_side619 || !side_valid(*p.first_side619))invalid("Original PK lost its first-side store");
        const auto counter=stage>=Stage::merge_score?static_cast<std::uint8_t>(s.area_defender_cursor-1u):s.area_defender_cursor;
        const auto expected_side=static_cast<std::uint8_t>(*p.first_side619^((counter&1u)?11u:0u));
        if(f.side!=expected_side)invalid("Original PK side contradicts first side and counter parity");
        if(stage>=Stage::sudden_death_presentation && s.control->last_carrier_cell!=classic_penalty_pair_index(counter))
            invalid("Original PK617 contradicts its last owning9615 write");
        if(stage>=Stage::kicker_presentation && f.ball_owner!=select_classic_penalty_order_kicker(
           {p.order431},classic_penalty_pair_index(counter),f.side))invalid("Original PK lost its selected kicker");
    }
    if(stage>=Stage::action_menu && (s.action->menu_route!=5 || s.recovery->ball_variant || s.current.clock.ball_mode))
        invalid("Original PK9509 route/subtype entry writes are absent");
    if(stage>=Stage::actions_selected) {
        if(!physical_action(s.action->action) || !s.keeper_menu_action || !physical_action(*s.keeper_menu_action) ||
           (s.recovery->attack_subtype&127u))invalid("Original PK has invalid selected physical actions");
        if(!f.side && *p.count430)invalid("Original PK HOME catalog did not own its count430 clear");
    }
    if(stage>=Stage::result_presentation) {
        if(s.area_sequence_result>2 || !s.special_move_context || !s.special_move_context->move_cost43f ||
           !s.special_move_context->prepared_strength32 || *s.special_move_context->prepared_strength32>255 ||
           !s.special_move_context->defense_effect445 || !s.special_move_context->defense_subtype43e ||
           (*s.special_move_context->defense_subtype43e&127u))
            invalid("Original PK numeric result lost its owning aliases");
    }
    if(stage>=Stage::merge_score) {
        const auto previous=static_cast<std::uint8_t>(s.area_defender_cursor-1u);
        if(advance_classic_penalty_round({previous,f.side,p.goals610}).continues)
            invalid("Original PK terminal stage still has an unfinished shootout");
    }
}
PhaseSessionState begin_classic_original_penalty_session(const PhaseSessionState& source,
    const ClassicOriginalPenaltyEntry& e) {
    if(source.original_penalty || source.phase!=FieldSessionPhase::penalty_shootout_pending || !source.score ||
       source.score->left_goals!=source.score->right_goals || !e.actual_goals610 ||
       *e.actual_goals610!=std::array<std::uint8_t,2>{0,0})invalid("Original PK entry needs actual observed zero tallies and a tied result");
    auto s=source;s.original_penalty=ClassicOriginalPenaltyContext{};auto& p=*s.original_penalty;
    p.count430=e.count430;p.cursor624=e.cursor624;p.first_side619=e.first_side619;
    p.retained_distance62b=e.retained_distance62b;p.order431=e.order431;p.order_known_mask=e.order_known_mask;
    p.goals610=*e.actual_goals610;p.regulation_goals={source.score->left_goals,source.score->right_goals};
    validate_classic_original_penalty_state(s);return s;
}
ClassicOriginalPenaltyAdvance advance_classic_original_penalty_session(const PhaseSessionState& source,
    const ClassicOriginalPenaltyInput& input,const ClassicOriginalPenaltyContent& c) {
    validate_classic_original_penalty_state(source);
    ClassicOriginalPenaltyAdvance out{source};auto& s=out.state;auto& p=*s.original_penalty;
    auto& f=s.current.field;
    switch(p.stage) {
    case Stage::order_entry:
        input_for(input,Event::tick);p.count430=std::uint8_t{0};p.cursor624=std::uint8_t{0};
        redraw_order_stat_actor(s,0);
        //96F8/96FD own469 only;468 and the independent8E byte survive.
        if(s.experience)s.experience->totals[10]=static_cast<std::uint16_t>(s.experience->totals[10]&255u);
        if(s.special_move_context) {
            s.special_move_context->prepared_strength32.reset();
            if(empty_special(*s.special_move_context))s.special_move_context.reset();
        }
        p.stage=Stage::order_menu;break;
    case Stage::order_menu:
        input_for(input,Event::buttons);poll_order(s,input.pressed);break;
    case Stage::order_returned:
        input_for(input,Event::tick);s.area_defender_cursor=0;
        for(auto& keeper:f.keepers){keeper.penalty=0;keeper.stun=0;}
        out.keeper_position_alias_written=true;p.stage=Stage::opening_sample;break;
    case Stage::opening_sample:
        input_for(input,Event::tick,1);
        if(!input.observed.opening_e2)invalid("Original PK opening needs actual current E2");
        f.random_first=*input.observed.opening_e2;f.side=classic_penalty_order_first_side(f.random_first,0);
        p.first_side619=f.side;p.stage=Stage::opening_presentation;script(out,57);break;
    case Stage::select_kicker:
        input_for(input,Event::tick);s.control->last_carrier_cell=classic_penalty_pair_index(s.area_defender_cursor);
        if(s.control->last_carrier_cell==5 && !(s.area_defender_cursor&1u)) {
            p.stage=Stage::sudden_death_presentation;script(out,69);
        } else select_kicker(out);
        break;
    case Stage::opening_presentation:
    case Stage::sudden_death_presentation:
    case Stage::kicker_presentation:
    case Stage::result_presentation:
    case Stage::final_presentation: {
        input_for(input,Event::presentation_complete,16);
        if(!input.observed.presentation)invalid("Original PK presentation requires its actual postconditions");
        presentation(s,*input.observed.presentation);
        switch(p.stage) {
        case Stage::opening_presentation:p.stage=Stage::select_kicker;break;
        case Stage::sudden_death_presentation:select_kicker(out);break;
        case Stage::kicker_presentation:open_action_menu(out,c);break;
        case Stage::result_presentation:p.stage=Stage::credit_result;break;
        default:
            p.stage=Stage::complete;s.phase=FieldSessionPhase::match_result_pending;
            if(s.lifecycle)s.lifecycle->stage=ClassicMatchLifecycleStage::result_pending;
            out.complete=true;break;
        }
        break;
    }
    case Stage::action_menu:input_for(input,Event::buttons,2);poll_action(out,input,c);break;
    case Stage::actions_selected: {
        input_for(input,Event::tick,12);
        if(!input.observed.attack_random || !input.observed.comparison_random || !p.retained_distance62b ||
           !c.field || !c.keepers || !c.curve || !c.goal)invalid("Original PK numeric duel needs its observations and providers");
        const auto keeper_id=static_cast<std::uint8_t>(f.side^11u);const auto& keeper=f.keepers[f.side?0:1];
        ClassicPenaltyDuelInput duel{};duel.side=f.side;duel.attacker=record(f,f.ball_owner);duel.keeper=record(f,keeper_id);
        duel.attack_action=s.action->action;duel.defense_action=*s.keeper_menu_action;
        duel.attack_random=*input.observed.attack_random;duel.comparison_random=*input.observed.comparison_random;
        duel.keeper_timer=keeper.timer;duel.keeper_penalty=keeper.penalty;duel.retained_distance62b=*p.retained_distance62b;
        const auto result=resolve_classic_penalty_duel(duel,*c.field,*c.keepers,*c.curve,*c.goal);
        f.roster[f.ball_owner].stamina=result.attack.energy.stamina;
        s.action->power=result.attack.action_power.power;s.action->move_effect=result.attack.preparation.move_effect;
        s.action->move_flags=result.attack.move_flags;s.recovery->attack_subtype=result.attack.action_power.subtype;
        if(!s.special_move_context)s.special_move_context=SpecialMoveSessionContext{};
        auto& x=*s.special_move_context;x.move_cost43f=result.keeper.stamina_cost;
        x.prepared_strength32=result.comparison.keeper_power;x.defense_effect445=result.keeper.move_effect;
        x.defense_subtype43e=result.comparison.subtype;s.area_sequence_result=result.comparison.result;
        f.random_first=duel.comparison_random[0];f.random_second=duel.comparison_random[1];
        p.stage=Stage::result_presentation;script(out,35);break;
    }
    case Stage::credit_result:
        input_for(input,Event::tick);p.goals610=credit_classic_penalty_result(
            {s.area_defender_cursor,f.side,p.goals610},s.area_sequence_result).goals610;p.stage=Stage::decide_round;break;
    case Stage::decide_round: {
        input_for(input,Event::tick);const auto next=advance_classic_penalty_round({s.area_defender_cursor,f.side,p.goals610});
        s.area_defender_cursor=next.state.counter616;f.side=next.state.current_side;
        p.stage=next.continues?Stage::select_kicker:Stage::merge_score;break;
    }
    case Stage::merge_score: {
        input_for(input,Event::tick);const auto score=merge_classic_penalty_scores(p.regulation_goals,p.goals610);
        s.score->left_goals=score[0];s.score->right_goals=score[1];p.stage=Stage::final_presentation;script(out,51);break;
    }
    default:invalid("Original PK has no continuation after its actual96A0 endpoint");
    }
    validate_classic_original_penalty_state(s);return out;
}
bool classic_original_penalty_needs_acknowledgement(const PhaseSessionState& s) noexcept {
    if(!is_classic_original_penalty_state(s))return false;
    const auto stage=s.original_penalty->stage;
    return stage==Stage::opening_presentation || stage==Stage::sudden_death_presentation ||
        stage==Stage::kicker_presentation || stage==Stage::result_presentation || stage==Stage::final_presentation;
}
bool classic_original_penalty_needs_buttons(const PhaseSessionState& s) noexcept {
    return is_classic_original_penalty_state(s) && (s.original_penalty->stage==Stage::order_menu ||
        s.original_penalty->stage==Stage::action_menu);
}
}
