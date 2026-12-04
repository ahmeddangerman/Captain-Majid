#include "captain/classic_area_menu_session.hpp"
#include "captain/action_menu.hpp"
#include "captain/field_encounter_session.hpp"
#include "captain/classic_campaign_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/special_move_session.hpp"
#include <array>
#include <stdexcept>
namespace captain {
bool is_saved_classic_area_menu(const PhaseSessionState& s) noexcept {
    return s.lifecycle && !s.boundary_restart && (s.phase==FieldSessionPhase::keeper_interaction ||
        s.phase==FieldSessionPhase::keeper_area_prepared ||
        (!s.current.field.side && s.action && (s.action->menu_route==1 || s.action->menu_route==2) &&
         (s.phase==FieldSessionPhase::human_action_menu || s.phase==FieldSessionPhase::attack_choice_pending)));
}
void validate_saved_classic_area_menu(const PhaseSessionState& s) {
    if(!is_saved_classic_area_menu(s) || !s.action || !s.recovery || !s.control || !s.scheduling || !s.experience)
        throw std::invalid_argument("Saved area menu requires its lifecycle and physical owners");
    validate_session_lifecycle(s);validate_session_campaign(s);validate_experience_state(*s.experience);
    const auto& f=s.current.field;const bool entry=s.phase==FieldSessionPhase::keeper_interaction;
    const bool prepared=s.phase==FieldSessionPhase::keeper_area_prepared;
    if((f.side!=0 && f.side!=11) || f.ball_owner<=f.side || f.ball_owner>f.side+10u ||
        !in_field_goal_area(f.ball_x,f.ball_y) || f.ball_cell>=240 ||
        s.recovery->opposing_player>21 || s.recovery->ball_variant>2 || s.recovery->game_mode>5 ||
        s.control->controlled_player>10)
        throw std::invalid_argument("Saved area entry lost its physical carrier or geometry gate");
    for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)
        throw std::invalid_argument("Saved area menu has an invalid team shape");
    if(!entry) {
        const auto route=static_cast<std::uint8_t>((f.ball_x<80?0:11)==f.side?2:1);
        if(!s.keeper_area || s.keeper_area->selection_counter!=255 || s.action->menu_route!=route ||
            (!prepared && (f.side || (route!=1 && route!=2))) || f.selected_defenders>(f.side==0?5u:4u) ||
            (s.phase==FieldSessionPhase::attack_choice_pending && s.action->action>6))
            throw std::invalid_argument("Saved area menu lost its owning route, counter or current choice");
        const auto opposing=static_cast<std::uint8_t>(f.side^11u);std::array<bool,22> seen{};
        for(unsigned n=0;n<f.selected_defenders;++n) {
            const auto id=s.scheduling->selected_ids[n];
            if(id<opposing || id>opposing+10u || seen[id] || ((prepared || route==2) && id==opposing) ||
                (!prepared && id==opposing && n!=0))
                throw std::invalid_argument("Saved area menu has an invalid active opposing prefix");
            seen[id]=true;
        }
    }
    // 8B55 replaces600 before consuming the new prefix. Input7's old prefix,
    // and all phases' inactive601 tails/HDC/43B-C-D-E/616/612, are history.
    if(s.pending || s.original_penalty || s.boundary_restart || s.shot_progress || s.shot_flight || s.ball_trajectory ||
        s.clearance_flight || s.clearance_race || s.restart_options || s.sampled_field_pass || s.human_pass_cursor ||
        s.human_pass_steps || s.ordinary_pass_candidates || s.ordinary_pass_recipient || s.ordinary_pass_defenses ||
        s.keeper_decision || s.area_defense || s.area_contact || s.area_ai_target || s.area_special_option ||
        s.area_special_decision || s.area_action4_restart || s.area_action4_restart_power ||
        s.area_action4_restart_pass_counter || s.area_pass_contact || s.kickoff_receiver)
        throw std::invalid_argument("Saved area entry retained an unrelated active operation");
    if(s.special_move_context) {
        const auto& c=*s.special_move_context;
        if(c.menu) {
            if(s.phase!=FieldSessionPhase::attack_choice_pending ||
                c.menu->name_space!=SpecialMoveNamespace::field_attack ||
                c.menu->actor_slot!=f.ball_owner || c.menu->action!=s.action->action)
                throw std::invalid_argument("Saved area choice has an unrelated special menu owner");
            validate_special_move_menu_state(*c.menu);
        }
        if(!has_special_move_context_data(c))
            throw std::invalid_argument("Saved area entry has an active or empty special menu context");
    }
}
ActionMenuResult open_saved_classic_home_area_menu(const PhaseSessionState& input,
    const ShotContent& content,const FieldEncounterPresentation& observation) {
    validate_saved_classic_area_menu(input);
    if(input.phase!=FieldSessionPhase::keeper_area_prepared || input.current.field.side || input.action->menu_route!=1 ||
        input.recovery->game_mode==4 || (observation.facing!=0 && observation.facing!=64))
        throw std::invalid_argument("Home route1 opening requires its actual presentation and supported return");
    if(!content.action_menu || !content.goal_area_keeper_cells)
        throw std::invalid_argument("Home area opening requires its owning menu and keeper-cell content");
    const auto& before=input.current.field;const auto& keeper=before.keepers[1];
    DefenderSelectionInput scan{before.side,before.ball_x,before.ball_y,10,{}};
    for(unsigned i=0;i<before.motion.size();++i) {
        const auto& m=before.motion[i];
        scan.players[i]={static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8),m.status!=0};
    }
    const auto selected=select_field_defenders(scan);
    ActionMenuResult result{input};auto& s=result.state;auto& f=s.current.field;
    f.selected_defenders=static_cast<std::uint8_t>(selected.size());
    for(unsigned i=0;i<selected.size();++i)s.scheduling->selected_ids[i]=selected[i];
    const bool insert=select_goal_area_keeper({before.side,before.ball_x,before.ball_y,before.random_first,
        f.selected_defenders,keeper.stun!=0},*content.goal_area_keeper_cells);
    if(insert) {
        const auto count=f.selected_defenders;
        for(unsigned n=count;n>0;--n)s.scheduling->selected_ids[n]=s.scheduling->selected_ids[n-1];
        s.scheduling->selected_ids[0]=11;++f.selected_defenders;
    }
    result.presentation.push_back({ControlPresentationKind::script,47});
    // D573 checks stun first. Count0 skips the first601 read entirely.
    if(keeper.stun)result.presentation.push_back({ControlPresentationKind::script,64});
    else if(keeper.penalty>=24 && !(f.selected_defenders && s.scheduling->selected_ids[0]==11))
        result.presentation.push_back({ControlPresentationKind::script,65});
    result.presentation.push_back({ControlPresentationKind::clear_overlay,0});
    result.presentation.push_back({ControlPresentationKind::display,content.action_menu->titles[1]});
    result.presentation.push_back({ControlPresentationKind::display,content.action_menu->backgrounds[1]});
    s.control->facing=observation.facing;s.control->motion_requested=observation.motion;
    if(observation.display_flags)s.experience->totals[10]=static_cast<std::uint16_t>(
        (s.experience->totals[10]&255u)|(unsigned(*observation.display_flags)<<8u));
    s.current.clock.ball_mode=0;s.action->auxiliary=0;s.action->cursor=0;
    if(s.special_move_context) {
        auto& c=*s.special_move_context;c.prepared_strength32.reset();
        if(!has_special_move_context_data(c))s.special_move_context.reset();
    }
    s.phase=FieldSessionPhase::human_action_menu;validate_saved_classic_area_menu(s);return result;
}
}
