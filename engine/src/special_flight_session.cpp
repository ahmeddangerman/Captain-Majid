#include "captain/special_flight_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/home_area_shot_session.hpp"
#include <stdexcept>
namespace captain {
namespace {
using P=FieldSessionPhase;
void invalid(){throw std::invalid_argument("Invalid special flight contact owning state");}
GeneralPassComparison retained_comparison(const PhaseSessionState& s) {
    const auto& c=*s.area_contact;GeneralPassComparison value{};
    value.defender=s.recovery->opposing_player;value.defense_action=c.defense_action;
    value.preparation={0,0,static_cast<std::uint8_t>(c.defender_power),c.effect,c.cost};
    value.contact={c.defender_power,c.strength,c.loss,c.score,c.result,s.action->power,c.defense_subtype,
        bool(c.defense_subtype&128u)};
    return value;
}
GeneralPassContactAdvance retire_movement_scratch(GeneralPassContactAdvance value) {
    // Actual88E2 C606 repurposes32/33 as an unmodeled pointer. It does not
    // establish a new prepared strength, nor erase the independent aliases.
    if(value.route==GeneralPassContactRoute::intercepted && value.state.special_move_context)
        value.state.special_move_context->prepared_strength32.reset();
    return value;
}
void physical_context(const PhaseSessionState& s) {
    if((!s.lifecycle && !s.special_move_context) || !s.action || !s.control || !s.recovery || !s.scheduling ||
        !s.experience || !s.shot_flight || !s.ball_trajectory ||
        s.action->action || (s.phase!=P::keeper_area_prepared && s.action->menu_route) ||
        (s.special_move_context && s.special_move_context->menu) ||
        s.saved_ball_flight_flag || s.shot_flight->counter!=255 || s.shot_flight->destination>=240 ||
        s.recovery->ball_variant>2 || (s.recovery->attack_subtype&64u) || s.recovery->opposing_player>21 ||
        s.control->controlled_player>10 || (s.control->facing!=0 && s.control->facing!=64) ||
        (s.keeper_area && s.keeper_area->selection_counter!=255))invalid();
    if(s.boundary_restart || s.pending || s.shot_progress || s.keeper_decision ||
        (!s.lifecycle && s.keeper_menu_action) ||
        s.area_defense || s.area_ai_target || s.area_pass_contact || s.clearance_flight || s.clearance_race ||
        s.restart_options || s.kickoff_receiver || s.area_special_option || s.area_special_pressed ||
        s.area_special_decision || s.area_action4_restart || s.area_action4_restart_power ||
        s.area_action4_restart_pass_counter || s.sampled_field_pass || s.human_pass_cursor || s.human_pass_steps ||
        s.ordinary_pass_candidates || s.ordinary_pass_recipient || s.ordinary_pass_defenses)invalid();
    const auto& f=s.current.field;const auto& t=*s.ball_trajectory;
    if((f.side!=0 && f.side!=11) || f.ball_owner<=f.side || f.ball_owner>f.side+10 ||
        (s.phase!=P::control_ready && f.ball_cell!=s.shot_flight->destination) || t.flags ||
        (t.x>>8)!=f.ball_x || (t.y>>8)!=f.ball_y ||
        t.direction!=s.recovery->x_jitter_control)invalid();
    for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)invalid();
    validate_experience_state(*s.experience);
}
void contact_aliases(const PhaseSessionState& s,bool prepared_strength) {
    if(!s.area_contact || (!s.lifecycle && !s.special_move_context))invalid();
    const auto& c=*s.area_contact;
    if(c.cursor>=5 || c.cursor!=s.area_defender_cursor || c.defense_action || (c.defense_subtype&127u) || c.effect || c.weakened ||
        c.defender_power>255 || c.cost>1023 || c.result>3 || c.result!=s.area_sequence_result)invalid();
    if(s.special_move_context) {
        const auto& aliases=*s.special_move_context;
        if(aliases.defense_effect445!=std::optional<std::uint8_t>{c.effect} ||
            aliases.defense_subtype43e!=std::optional<std::uint8_t>{c.defense_subtype} ||
            aliases.move_cost43f!=std::optional<std::uint16_t>{c.cost} ||
            (prepared_strength?aliases.prepared_strength32!=std::optional<std::uint16_t>{c.defender_power}:
                bool(aliases.prepared_strength32)))invalid();
    }
}
void validate_selected_prefix(const PhaseSessionState& s,std::uint8_t team_side) {
    std::array<bool,22> seen{};
    for(unsigned i=0;i<s.scheduling->selected_ids.size();++i) {
        const auto id=s.scheduling->selected_ids[i];
        if(i<s.current.field.selected_defenders) {
            if(id<=team_side || id>team_side+10u || seen[id])invalid();
            seen[id]=true;
        } else if(!s.lifecycle && id)invalid();
    }
}
}
bool is_special_flight_session_state(const PhaseSessionState& s) noexcept {
    return (s.special_move_context || s.lifecycle) && !s.boundary_restart && (s.phase==P::flight_contact_pending ||
        s.phase==P::flight_contact_result || s.phase==P::flight_contact_added_time);
}
bool is_special_flight_terminal_state(const PhaseSessionState& s) noexcept {
    // Shared lower phases also carry keeper, initial-area, and pass history.
    // Only the actual numeric0 flight contact identifies this handler's role.
    return (s.special_move_context || s.lifecycle) && !s.boundary_restart && !s.keeper_decision &&
        s.action && !s.action->action && !s.saved_ball_flight_flag && s.shot_flight &&
        s.shot_flight->counter==255 && s.ball_trajectory && !s.ball_trajectory->flags &&
        s.area_contact && !s.area_contact->defense_action &&
        (s.phase==P::ball_recovery || s.phase==P::player_control || s.phase==P::control_ready || s.phase==P::period_end ||
         s.phase==P::boundary_restart || s.phase==P::restart_area_entry || s.phase==P::keeper_area_prepared ||
         s.phase==P::restart_possession_pending || s.phase==P::restart_control_entry);
}
void validate_special_flight_terminal_state(const PhaseSessionState& s) {
    if(!is_special_flight_terminal_state(s))invalid();physical_context(s);
    const auto& f=s.current.field;const bool blocked=s.phase==P::ball_recovery,period=s.phase==P::period_end;
    const bool outside=s.phase==P::boundary_restart;
    const bool recovered=s.phase==P::restart_area_entry || s.phase==P::keeper_area_prepared ||
        s.phase==P::restart_possession_pending || s.phase==P::restart_control_entry;
    contact_aliases(s,blocked || period || outside);
    if(period) {
        if(s.current.clock.remaining || !(static_cast<std::uint8_t>(s.current.clock.extra_time-f.elapsed)&128u) ||
            !f.selected_defenders || f.selected_defenders>(f.side==0?5u:4u) ||
            s.area_defender_cursor>=f.selected_defenders ||
            s.recovery->opposing_player!=s.scheduling->selected_ids[s.area_defender_cursor])invalid();
        validate_selected_prefix(s,static_cast<std::uint8_t>(f.side^11u));
        return;
    }
    if(s.phase==P::control_ready) {
        if((s.area_sequence_result!=2 && s.area_sequence_result!=3) || f.selected_defenders || f.elapsed ||
            s.recovery->ball_variant || s.control->decision_timer!=10 ||
            field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell)invalid();
        const auto& carrier=f.motion[field_motion_index(f.ball_owner)];
        if((carrier.x>>8)!=f.ball_x || (carrier.y>>8)!=f.ball_y)invalid();
        validate_selected_prefix(s,f.side);
    } else if(outside) {
        if(s.area_sequence_result!=2 || f.selected_defenders || field_cell_at(f.ball_x,f.ball_y)!=255)invalid();
        validate_selected_prefix(s,f.side);
        for(const auto& player:f.motion)if(player.status)invalid();
        for(const auto& keeper:f.keepers)if(keeper.penalty || keeper.stun)invalid();
    } else if(recovered) {
        if(s.area_sequence_result!=2 || f.elapsed || s.recovery->attack_subtype || !s.recovery->ball_variant ||
            field_cell_at(f.ball_x,f.ball_y)>=240)invalid();
        if(s.phase==P::keeper_area_prepared) {
            if(!s.keeper_area || !in_field_goal_area(f.ball_x,f.ball_y) ||
                s.action->menu_route!=((f.ball_x<80?0:11)==f.side?2:1) ||
                f.selected_defenders>(f.side==0?5u:4u))invalid();
            validate_selected_prefix(s,static_cast<std::uint8_t>(f.side^11u));
        } else {
            if(f.selected_defenders || ((s.phase==P::restart_possession_pending || s.phase==P::restart_control_entry) &&
                in_field_goal_area(f.ball_x,f.ball_y)))invalid();
            validate_selected_prefix(s,f.side);
        }
    } else if(blocked) {
        if(s.area_sequence_result!=2)invalid();
        if(f.selected_defenders)invalid();const auto other=f.side^11u;
        if(s.recovery->opposing_player<=other || s.recovery->opposing_player>other+10u)invalid();
        validate_selected_prefix(s,f.side);
    } else {
        if(s.area_sequence_result!=3 || !f.selected_defenders || f.selected_defenders>(f.side==0?4u:5u) ||
            s.area_defender_cursor>=f.selected_defenders || f.elapsed ||
            s.recovery->opposing_player!=f.ball_owner ||
            s.scheduling->selected_ids[s.area_defender_cursor]!=f.ball_owner)invalid();
        validate_selected_prefix(s,f.side);
    }
}
void validate_special_flight_session_state(const PhaseSessionState& s) {
    if(!is_special_flight_session_state(s))invalid();physical_context(s);
    const auto& f=s.current.field;
    const bool blocked_clock=s.phase==P::flight_contact_added_time && s.area_contact && s.area_contact->result==2;
    if(!f.selected_defenders || f.selected_defenders>(f.side==0?5u:4u) ||
        s.area_defender_cursor>=f.selected_defenders ||
        (!blocked_clock && field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell))invalid();
    validate_selected_prefix(s,static_cast<std::uint8_t>(f.side^11u));
    if(s.phase==P::flight_contact_pending) {
        // Before the first stat write the prior result/aliases are residue.
        // A later loop may retain the just-completed nonterminal contact.
        if(s.area_contact && (s.area_contact->cursor+1u!=s.area_defender_cursor ||
            s.area_contact->result>1 || s.area_contact->result!=s.area_sequence_result ||
            s.area_contact->defense_action || (s.area_contact->defense_subtype&127u) ||
            s.area_contact->effect || s.area_contact->weakened))invalid();
        return;
    }
    contact_aliases(s,true);
    if(s.recovery->opposing_player!=s.scheduling->selected_ids[s.area_defender_cursor])invalid();
    if(s.phase==P::flight_contact_added_time && (s.current.clock.remaining || !s.current.clock.extra_time ||
        !f.elapsed || s.current.clock.ball_mode || (s.current.clock.script_flags&64u)))invalid();
}
PhaseSessionState begin_special_flight_contacts(const PhaseSessionState& input) {
    if(input.phase!=P::ball_arrival_callback || input.area_contact || input.current.field.elapsed)invalid();
    auto state=input;state.phase=P::flight_contact_pending;state.area_defender_cursor=0;
    validate_special_flight_session_state(state);return state;
}
PhaseSessionState compare_special_flight_contact(const PhaseSessionState& input,const ShotContent& content) {
    validate_special_flight_session_state(input);if(input.phase!=P::flight_contact_pending)invalid();
    auto state=input;const auto id=state.scheduling->selected_ids[state.area_defender_cursor];
    const auto saved_variant=state.recovery->ball_variant;state.recovery->ball_variant=0;
    state.recovery->opposing_player=id;
    const auto compared=compare_general_flight_defender(state,id,0,content);
    if(compared.preparation.move_effect)throw std::invalid_argument("Unmodeled ordinary flight defender effect");
    const auto& c=compared.contact;const auto& p=compared.preparation;
    state.area_contact=AreaContactContext{state.area_defender_cursor,0,c.subtype,p.move_effect,c.defender_power,
        p.stamina_cost,c.strength,c.loss,c.score,c.result_code,false};
    state.area_sequence_result=c.result_code;
    if(state.special_move_context) {
        auto& aliases=*state.special_move_context;
        aliases.defense_effect445=p.move_effect;aliases.defense_subtype43e=c.subtype;
        aliases.move_cost43f=p.stamina_cost;aliases.prepared_strength32=c.defender_power;
    }
    state.recovery->ball_variant=saved_variant;state.phase=P::flight_contact_result;
    validate_special_flight_session_state(state);return state;
}
GeneralPassContactAdvance finish_special_flight_contact(const PhaseSessionState& input,
    const FieldEncounterPresentation& observed,const ShotContent& content) {
    validate_special_flight_session_state(input);if(input.phase!=P::flight_contact_result)invalid();
    if(observed.facing!=0 && observed.facing!=64)
        throw std::invalid_argument("Flight script11 requires actual facing postconditions");
    const auto effect=input.action->move_effect;
    if((effect&252u)>=132u && !observed.effect_random_first)
        throw std::invalid_argument("Flight script11 requires its actual single8677 invocation sample");
    auto state=input;state.control->facing=observed.facing;state.control->motion_requested=observed.motion;
    if(observed.display_flags)state.experience->totals[10]=static_cast<std::uint16_t>(
        (state.experience->totals[10]&255u)|(unsigned(*observed.display_flags)<<8u));
    if(observed.effect_random_first) {
        const auto id=state.recovery->opposing_player;
        state.current.field.roster[id].stamina=apply_home_area_shot_presentation_effect(
            state.current.field.roster[id].stamina,effect,*observed.effect_random_first).stamina;
    }
    return retire_movement_scratch(finish_general_flight_contact(state,retained_comparison(state),0,content));
}
GeneralPassContactAdvance resume_special_flight_contact_after_clock(const PhaseSessionState& input,const ShotContent& content) {
    validate_special_flight_session_state(input);if(input.phase!=P::flight_contact_added_time)invalid();
    auto state=input;
    if(state.current.clock.script_flags&128u) {
        if(!state.lifecycle)
            throw std::invalid_argument("Flight added-time active-control continuation remains unobserved");
        // $1E:D217 (BIT $0615) -> $1F:E233 sets active control flags and resets
        // travel/display/motion scratch alongside the $0469 display high byte.
        state.current.clock.script_flags=128;state.current.clock.ball_mode=128;
        state.control->travel_accumulator=0;state.control->display_parameter=2;
        state.control->motion_requested=0;
        state.experience->totals[10]=static_cast<std::uint16_t>((state.experience->totals[10]&255u)|256u);
    }
    return retire_movement_scratch(resume_general_flight_contact_after_clock(state,0,content));
}
}
