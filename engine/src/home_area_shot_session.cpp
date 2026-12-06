#include "captain/home_area_shot_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/prepared_attack.hpp"
#include "captain/special_move_phase.hpp"
#include "captain/defender_outcome.hpp"
#include "captain/shot_power.hpp"
#include "captain/area_shot_terminal.hpp"
#include "captain/area_shot_continuation.hpp"
#include "captain/ball_flight_session.hpp"
#include "captain/ball_velocity.hpp"
#include "captain/classic_field_pass_session.hpp"
#include "captain/initial_area_actions.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace captain {
HomeAreaShotEffectResult apply_home_area_shot_presentation_effect(std::uint16_t stamina,std::uint8_t effect,std::uint8_t random) {
    const auto range=static_cast<std::uint8_t>((effect&252u)>>1);
    const auto mapped=range?unsigned(random%range)+range:0u;
    if(mapped<128)return {stamina,false};
    const auto decreased=static_cast<std::uint16_t>(stamina-64u);
    return {static_cast<std::uint16_t>((decreased&32768u)?0u:decreased),true};
}
namespace {
using P=FieldSessionPhase;
void wrong(){throw std::invalid_argument("Invalid home area shot owning state");}
HomeAreaShotAdvance checked(HomeAreaShotAdvance result) {
    validate_home_area_shot_session_state(result.state);return result;
}
void observe(PhaseSessionState& s,const HomeAreaShotPresentation& observation) {
    if(observation.facing!=0 && observation.facing!=64)
        throw std::invalid_argument("Home area presentation needs an observed facing byte");
    s.control->facing=observation.facing;s.control->motion_requested=observation.motion;
    if(observation.display_flags)s.experience->totals[10]=static_cast<std::uint16_t>(
        (s.experience->totals[10]&255u)|(unsigned(*observation.display_flags)<<8));
}
std::uint8_t candidate_type(const PhaseSessionState& s,std::uint8_t id,const PlayerProfileMappings& profiles) {
    const auto& player=s.current.field.roster[id];auto type=player.type;
    if(!type) {
        const auto slot=profiles.generic_slot_offsets[id-11];
        if(slot>=profiles.team_types.size())throw std::invalid_argument("Missing home area AI generic profile");
        type=profiles.team_types[slot];
    }
    if(player.stamina&128u)type=static_cast<std::uint8_t>(player.stamina>>8);
    return type;
}
FieldDefenderPreparationResult keeper_stat(const FieldPlayerRecord& player,std::uint8_t action,
    std::uint8_t raw,const ShotContent& content) {
    if(action>=content.keeper.moves.size())throw std::invalid_argument("Missing home area keeper action");
    const auto skill=content.keeper.skill_selectors[action];
    if(skill<23 || skill>30)throw std::invalid_argument("Invalid home area keeper skill selector");
    const auto profile=resolve_player_profile_reference(player,content.goalkeepers);
    if(profile.profile_id>=content.goalkeepers.skills.size() || (raw&63u)>=content.keeper.moves[action].size())
        throw std::invalid_argument("Missing home area keeper stat row");
    const auto& move=content.keeper.moves[action][raw&63u];
    const auto index=standard_skill_index(content.goalkeepers.skills[profile.profile_id][skill-23],player.level,move.skill_modifier);
    return {skill,index,content.keeper.strength_curve[index],move.effect,
        static_cast<std::uint16_t>(move.cost_low|((unsigned(move.cost_high_flags)&3u)<<8))};
}
void result_presentations(HomeAreaShotAdvance& result) {
    result.presentation.push_back({ControlPresentationKind::script,
        static_cast<std::uint8_t>(result.state.area_contact->result<2?6:5)});
    result.presentation.push_back({ControlPresentationKind::script,7});
}
void chosen_defenses(const PhaseSessionState& s) {
    for(unsigned i=0;i<s.current.field.selected_defenders;++i) {
        const auto id=s.scheduling->selected_ids[i],action=s.human_defense_choices->actions[i],raw=s.human_defense_choices->subtypes[i];
        if(id==11?action>4:action>6)wrong();
        const bool skip=id==11?action==4:action==5 || action==6;
        if(!skip && raw>=64)wrong();
    }
}
void pass_target(const PhaseSessionState& s) {
    if(!s.lifecycle || !s.area_ai_target || s.area_ai_target->cell>=240 || s.area_ai_target->cost ||
       (s.area_ai_target->recipient!=255 && (s.area_ai_target->recipient<1 || s.area_ai_target->recipient>10)))wrong();
    validate_session_lifecycle(s);
}
bool is_away_keeper_goal_mouth_outlet_position(const PhaseSessionState& s) noexcept {
    const auto& f=s.current.field;
    return s.lifecycle && s.phase==P::keeper_possession &&
        f.side==11 && f.ball_owner==11 &&
        s.action && s.action->action==1 && s.recovery && !s.recovery->attack_subtype &&
        !s.action->auxiliary && f.ball_x==f.keepers[1].penalty_duration &&
        (f.ball_x>=208 || f.ball_x<48) && f.ball_y>=80 && f.ball_y<176 && f.ball_cell==255;
}
}
bool is_home_area_shot_session_state(const PhaseSessionState& s) noexcept {
    if(!s.special_move_context || s.current.field.side!=0 || !s.action || s.action->menu_route!=1)return false;
    const auto act=s.action->action;
    const bool allowed=!act || (s.lifecycle && (act==1 || act==4 || act==5));
    return allowed && s.phase>=P::keeper_area_ai_chosen && s.phase<=P::keeper_area_attack_continuation;
}
bool home_area_shot_needs_acknowledgement(const PhaseSessionState& s) noexcept {
    if(is_home_area_shot_continuation_state(s))return s.phase==P::selected_defense_animation ||
        s.phase==P::clearance_race_timeout || s.phase==P::attack_clock_added_time || s.phase==P::restart_possession_pending ||
        s.phase==P::keeper_event_pending || s.phase==P::area_action4_encounters_pending || s.phase==P::area_action4_control_pending;
    if(!is_home_area_shot_session_state(s))return false;
    return s.phase==P::keeper_area_defense_entry || s.phase==P::keeper_area_contact_clock_done ||
        s.phase==P::keeper_area_contact_added_time || s.phase==P::keeper_area_prefix_added_time ||
        s.phase==P::keeper_area_attack_continuation;
}
bool is_home_area_shot_continuation_state(const PhaseSessionState& s) noexcept {
    if(!s.special_move_context || !s.action)return false;
    if(s.lifecycle && s.action->action==4 && s.action->menu_route==2 && !s.current.field.side && !s.boundary_restart && s.area_defense &&
       (s.phase==P::area_action4_encounters_pending || s.phase==P::area_action4_control_pending))return true;
    if(!s.keeper_area || !s.human_defense_choices)return false;
    if(s.action->action==1) {
        if(s.phase==P::keeper_possession || s.phase==P::keeper_outlet_pending)return true;
        if(!s.lifecycle)return false;
        if(!s.current.field.side && s.action->menu_route==1 &&
            (s.phase==P::ordinary_pass_flight_target || s.phase==P::attack_clock_added_time || s.phase==P::period_end))return true;
        if(!s.area_contact)return false;
        switch(s.phase) {
        case P::ball_recovery:case P::player_control:case P::control_ready:case P::restart_area_entry:case P::boundary_restart:
        case P::keeper_area_prepared:case P::restart_possession_pending:case P::restart_control_entry:
        case P::capture_clearance_flight:case P::clearance_race_timeout:case P::clearance_recovery_ready:
        case P::selected_defense_animation:case P::field_restart_pending:return true;
        default:return false;
        }
    }
    if(s.lifecycle && s.action->menu_route==1 && s.action->action==4) {
        if(!s.current.field.side &&
           (s.phase==P::area_action4_encounters_pending || s.phase==P::area_action4_control_pending ||
            s.phase==P::attack_clock_added_time || s.phase==P::period_end))return true;
        if(!s.area_contact || !s.recovery || s.recovery->opposing_player<11)return false;
        switch(s.phase) {
        case P::ball_recovery:case P::player_control:case P::control_ready:case P::restart_area_entry:case P::boundary_restart:
        case P::keeper_area_prepared:case P::restart_possession_pending:case P::restart_control_entry:
        case P::capture_clearance_flight:case P::clearance_race_timeout:case P::clearance_recovery_ready:
        case P::selected_defense_animation:case P::field_restart_pending:case P::keeper_possession:return true;
        default:return false;
        }
    }
    if(s.lifecycle && s.action->menu_route==1 && s.action->action==5) {
        if(!s.current.field.side &&
           (s.phase==P::keeper_event_pending || s.phase==P::keeper_event_projection_pending ||
            s.phase==P::keeper_event_projected || s.phase==P::attack_clock_added_time || s.phase==P::period_end))return true;
        if(!s.area_contact || !s.recovery || s.recovery->opposing_player<11)return false;
        switch(s.phase) {
        case P::ball_recovery:case P::player_control:case P::control_ready:case P::restart_area_entry:case P::boundary_restart:
        case P::keeper_area_prepared:case P::restart_possession_pending:case P::restart_control_entry:
        case P::capture_clearance_flight:case P::clearance_race_timeout:case P::clearance_recovery_ready:
        case P::selected_defense_animation:case P::field_restart_pending:case P::keeper_possession:return true;
        default:return false;
        }
    }
    if(s.action->action)return false;
    switch(s.phase) {
    case P::period_end:case P::attack_clock_added_time:case P::ball_recovery:case P::player_control:case P::control_ready:
    case P::restart_area_entry:case P::boundary_restart:
    case P::keeper_area_prepared:case P::restart_possession_pending:case P::restart_control_entry:
    case P::capture_clearance_flight:case P::clearance_race_timeout:case P::clearance_recovery_ready:
    case P::selected_defense_animation:case P::field_restart_pending:case P::keeper_outlet_entry:return true;
    default:return s.phase>=P::shot_approach_ready && s.phase<=P::goal_celebration_pending;
    }
}
void validate_home_area_shot_continuation_state(const PhaseSessionState& s) {
    const auto& f=s.current.field;const auto p=s.phase;
    const bool route2_action4=s.lifecycle && s.action && s.action->menu_route==2 && s.action->action==4 &&
        (p==P::area_action4_encounters_pending || p==P::area_action4_control_pending);
    if(!is_home_area_shot_continuation_state(s) || !s.recovery || !s.control || !s.scheduling || !s.experience ||
       (!route2_action4 && s.keeper_area->selection_counter!=255) ||
       f.side>11 || (f.side!=0 && f.side!=11) ||
       f.ball_owner>21 || f.selected_defenders>5 || s.recovery->opposing_player>21 ||
       s.recovery->ball_variant>2 || (s.recovery->attack_subtype&64u) || s.saved_ball_flight_flag>1 ||
       s.control->controlled_player>10 || (s.control->facing!=0 && s.control->facing!=64))wrong();
    if(s.pending || s.shot_progress || (!route2_action4 && s.area_defense) || s.area_pass_contact || s.ordinary_pass_defenses ||
       s.ordinary_pass_candidates || s.ordinary_pass_recipient || s.human_pass_cursor || s.human_pass_steps ||
       (s.special_move_context && s.special_move_context->menu))wrong();
    validate_experience_state(*s.experience);
    for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)wrong();
    std::array<bool,22> seen{};
    for(unsigned i=0;i<f.selected_defenders;++i) {
        const auto id=s.scheduling->selected_ids[i];if(id>21 || seen[id])wrong();seen[id]=true;
    }
    const bool initial_nonshot_terminal=s.lifecycle && (s.action->action==1 || s.action->action==4 || s.action->action==5) &&
        (p==P::ball_recovery || p==P::player_control || p==P::selected_defense_animation ||
            (p==P::keeper_possession && s.area_contact) || p==P::field_restart_pending);
    if(initial_nonshot_terminal) {
        if(!s.area_contact || s.area_defender_cursor>=f.selected_defenders || s.action->menu_route!=1 ||
            s.area_contact->cursor!=s.area_defender_cursor || s.area_contact->result!=s.area_sequence_result ||
            s.area_sequence_result<2 || s.area_sequence_result>4 || f.elapsed ||
            (f.ball_cell>=240 && !is_away_keeper_goal_mouth_outlet_position(s)) ||
            s.recovery->opposing_player!=s.scheduling->selected_ids[s.area_defender_cursor] ||
            s.area_contact->defense_action!=s.human_defense_choices->actions[s.area_defender_cursor] ||
            (s.area_contact->defense_subtype&63u)!=(s.human_defense_choices->subtypes[s.area_defender_cursor]&63u) ||
            s.area_contact->defender_power>255 || s.area_contact->cost>1023 || s.area_contact->weakened ||
            s.special_move_context->prepared_strength32 || s.shot_flight || s.ball_trajectory || s.clearance_flight ||
            s.clearance_race || s.keeper_decision || s.boundary_restart)wrong();
        const auto& contact=*s.area_contact;const auto& aliases=*s.special_move_context;
        if((aliases.move_cost43f && *aliases.move_cost43f!=contact.cost) ||
            (aliases.defense_effect445 && *aliases.defense_effect445!=contact.effect) ||
            (aliases.defense_subtype43e && *aliases.defense_subtype43e!=contact.defense_subtype))wrong();
        const auto defender=s.recovery->opposing_player;const auto code=s.area_sequence_result;
        const auto expected=code==2?P::ball_recovery:code==4?P::field_restart_pending:
            defender==11?P::keeper_possession:contact.defense_action==2?P::player_control:P::selected_defense_animation;
        if(p!=expected || defender<11 || defender>21)wrong();
        if(p==P::keeper_possession || p==P::player_control) {
            if(f.side!=11 || f.ball_owner!=defender)wrong();
        } else if(f.side || f.ball_owner<1 || f.ball_owner>10)wrong();
        // C633/DDFD has not run yet. In particular43B1,43C,628, keeper
        // stun and the old ball XY/cell are physical history, not outlet setup.
        return;
    }
    if(s.action->action==4 && !f.side &&
       (p==P::area_action4_encounters_pending || p==P::area_action4_control_pending ||
        p==P::attack_clock_added_time || p==P::period_end)) {
        if(f.ball_owner<1 || f.ball_owner>10 || s.area_contact || s.special_move_context->prepared_strength32 ||
           s.shot_flight || s.ball_trajectory || s.clearance_flight || s.clearance_race || s.keeper_decision ||
           s.area_sequence_result>1 || f.ball_cell>=240 || (!s.lifecycle && field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell))wrong();
        const bool filtered=p==P::area_action4_encounters_pending || p==P::area_action4_control_pending;
        if(filtered) {
            if(s.recovery->ball_variant || s.area_defender_cursor<f.selected_defenders ||
               (p==P::area_action4_encounters_pending && !f.selected_defenders))wrong();
            for(unsigned i=0;i<f.selected_defenders;++i)
                if(s.scheduling->selected_ids[i]<12 || s.scheduling->selected_ids[i]>21)wrong();
        } else {
            if(f.selected_defenders && s.area_defender_cursor!=f.selected_defenders)wrong();
            for(unsigned i=0;i<f.selected_defenders;++i)
                if(s.scheduling->selected_ids[i]<11 || s.scheduling->selected_ids[i]>21)wrong();
        }
        if(p==P::attack_clock_added_time && (s.current.clock.remaining || !s.current.clock.extra_time ||
            !f.elapsed || s.current.clock.ball_mode || (s.current.clock.script_flags&64u)))wrong();
        if(p==P::period_end && (s.current.clock.remaining ||
            !(static_cast<std::uint8_t>(s.current.clock.extra_time-f.elapsed)&128u)))wrong();
        return;
    }
    if(s.action->action==5 && !f.side &&
       (p==P::keeper_event_pending || p==P::keeper_event_projection_pending ||
        p==P::keeper_event_projected || p==P::attack_clock_added_time || p==P::period_end)) {
        if(s.action->menu_route!=1 || f.ball_owner<1 || f.ball_owner>10 || s.area_contact ||
           s.special_move_context->prepared_strength32 || s.shot_flight || s.ball_trajectory ||
           s.clearance_flight || s.clearance_race || s.keeper_decision || s.area_sequence_result>1 ||
           (f.selected_defenders && s.area_defender_cursor!=f.selected_defenders) ||
           f.ball_cell>=240 || (!s.lifecycle && field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell))wrong();
        for(unsigned i=0;i<f.selected_defenders;++i)
            if(s.scheduling->selected_ids[i]<11 || s.scheduling->selected_ids[i]>21)wrong();
        if((p==P::keeper_event_pending && (f.keepers[1].penalty_duration!=4 || f.keepers[1].penalty>=128)) ||
           (p==P::keeper_event_projection_pending && f.random_first<224))wrong();
        if(p==P::attack_clock_added_time && (s.current.clock.remaining || !s.current.clock.extra_time ||
            !f.elapsed || s.current.clock.ball_mode || (s.current.clock.script_flags&64u)))wrong();
        if(p==P::period_end && (s.current.clock.remaining ||
            !(static_cast<std::uint8_t>(s.current.clock.extra_time-f.elapsed)&128u)))wrong();
        return;
    }
    if(s.action->action==1 && !f.side &&
        (p==P::ordinary_pass_flight_target || p==P::attack_clock_added_time || p==P::period_end)) {
        pass_target(s);
        if(s.action->menu_route!=1 || f.ball_owner<1 || f.ball_owner>10 || s.area_contact ||
           s.special_move_context->prepared_strength32 || s.shot_flight || s.ball_trajectory ||
           s.clearance_flight || s.clearance_race || s.keeper_decision || s.area_sequence_result>1 ||
           (f.selected_defenders && s.area_defender_cursor!=f.selected_defenders) ||
           f.ball_cell>=240 || (!s.lifecycle && field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell))wrong();
        for(unsigned i=0;i<f.selected_defenders;++i)
            if(s.scheduling->selected_ids[i]<11 || s.scheduling->selected_ids[i]>21)wrong();
        if(p==P::attack_clock_added_time && (s.current.clock.remaining || !s.current.clock.extra_time ||
            !f.elapsed || s.current.clock.ball_mode || (s.current.clock.script_flags&64u)))wrong();
        if(p==P::period_end && (s.current.clock.remaining ||
            !(static_cast<std::uint8_t>(s.current.clock.extra_time-f.elapsed)&128u)))wrong();
        return;
    }
    const bool deflection=p==P::capture_clearance_flight || p==P::clearance_race_timeout || p==P::clearance_recovery_ready;
    const bool deflection_history=deflection || p==P::restart_area_entry || p==P::keeper_area_prepared ||
        p==P::restart_possession_pending || p==P::restart_control_entry || p==P::player_control || p==P::control_ready;
    if((s.clearance_flight || s.clearance_race) && !deflection_history)wrong();
    if(deflection && (!s.clearance_flight || s.area_sequence_result!=3 || !s.area_contact ||
        s.area_contact->result!=3 || f.side!=11 || f.ball_owner<1 || f.ball_owner>10 || s.action->menu_route!=1 ||
        f.ball_cell>=240 || field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell || s.shot_flight || s.ball_trajectory))wrong();
    if(p==P::capture_clearance_flight && s.clearance_race)wrong();
    if(p==P::clearance_race_timeout || p==P::clearance_recovery_ready) {
        if(!s.clearance_race || s.clearance_race->remaining || f.elapsed!=1)wrong();
    }
    if(s.clearance_race) {
        const auto& race=*s.clearance_race;
        if(!s.clearance_flight || race.active_candidate<12 || race.active_candidate>21 ||
            race.opposing_candidate<1 || race.opposing_candidate>10)wrong();
    }
    // The initial-area prefix is physical history after83F5. Its HDC bytes,
    // cursor and keeper participation are not a new field-defense decision.
    const bool pre_approach=p==P::shot_approach_ready || p==P::attack_clock_added_time || p==P::period_end;
    if(pre_approach) {
        if(f.side || f.ball_owner<1 || f.ball_owner>10 || s.shot_flight || s.ball_trajectory ||
           s.area_contact || s.special_move_context->prepared_strength32 || s.area_sequence_result>1 ||
           (f.selected_defenders && s.area_defender_cursor!=f.selected_defenders) ||
           s.action->menu_route!=(p==P::shot_approach_ready?0:1) ||
           f.ball_cell>=240 || (!s.lifecycle && field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell))wrong();
    }
    if(p==P::attack_clock_added_time && (s.current.clock.remaining || !s.current.clock.extra_time ||
        !f.elapsed || s.current.clock.ball_mode || (s.current.clock.script_flags&64u)))wrong();
    if(p==P::period_end && (s.current.clock.remaining ||
        !(static_cast<std::uint8_t>(s.current.clock.extra_time-f.elapsed)&128u)))wrong();
    if(p==P::shot_flight_pending && (!s.shot_flight || s.ball_trajectory || s.action->menu_route ||
        s.shot_flight->counter!=255 || s.special_move_context->prepared_strength32))wrong();
    if(p>=P::ball_advance_ready && p<=P::ball_already_arrived) {
        if(!s.shot_flight || !s.ball_trajectory || s.action->menu_route || f.elapsed ||
           s.saved_ball_flight_flag || s.shot_flight->counter!=255 || s.shot_flight->destination>=240)wrong();
    }
    if(s.ball_trajectory) {
        const auto& ball=*s.ball_trajectory;
        if((ball.x>>8)!=f.ball_x || (ball.y>>8)!=f.ball_y || ball.direction!=s.recovery->x_jitter_control ||
            ball.flags!=s.saved_ball_flight_flag)wrong();
    }
    if(p==P::stunned_keeper_pending) {
        if(f.side || f.ball_owner<1 || f.ball_owner>10 || s.recovery->opposing_player!=11 ||
            !f.keepers[1].stun || s.keeper_decision || bool(s.shot_flight)!=bool(s.ball_trajectory))wrong();
        if(!s.shot_flight && (s.action->menu_route!=1 || !s.control->last_carrier_cell ||
            s.special_move_context->prepared_strength32))wrong();
    }
    if(p==P::keeper_decided || p==P::stunned_keeper_decided) {
        if(!s.keeper_decision || s.area_defender_cursor || s.keeper_decision->result_code>3 ||
            (s.keeper_decision->defense_subtype&64u))wrong();
        if(p==P::stunned_keeper_decided && (s.keeper_decision->result_code>1 ||
            s.keeper_decision->defense_action || s.keeper_decision->defense_subtype))wrong();
    }
    if(p==P::goal_celebration_pending && !s.score)wrong();
    if(p==P::keeper_area_prepared) {
        // 8B4A selects against the retained5FE byte. Recovery may have moved
        // the integer ball without writing that cell; area setup preserves it.
        if(f.ball_owner<=f.side || f.ball_owner>f.side+10 || !in_field_goal_area(f.ball_x,f.ball_y) ||
            f.ball_cell>=240 || !s.recovery->ball_variant ||
            s.action->menu_route!=((f.ball_x<80?0:11)==f.side?2:1) || f.selected_defenders>(f.side?4u:5u))wrong();
        const auto other=f.side^11u;
        for(unsigned i=0;i<f.selected_defenders;++i)if(s.scheduling->selected_ids[i]<=other || s.scheduling->selected_ids[i]>other+10u)wrong();
    }
    if((p==P::restart_possession_pending || p==P::restart_control_entry) &&
        (f.ball_owner<=f.side || f.ball_owner>f.side+10 || field_cell_at(f.ball_x,f.ball_y)>=240 ||
            in_field_goal_area(f.ball_x,f.ball_y)))wrong();
    if(p==P::control_ready && (f.selected_defenders || f.ball_owner<=f.side || f.ball_owner>f.side+10 ||
        f.ball_cell>=240 || field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell || s.recovery->ball_variant))wrong();
    if(p==P::keeper_possession && (f.side!=11 || f.ball_owner!=11 || s.recovery->opposing_player!=11 || s.keeper_decision))wrong();
    if(p==P::keeper_outlet_entry && (f.side!=11 || f.ball_owner<1 || f.ball_owner>10 ||
        s.recovery->opposing_player!=11 || (s.recovery->attack_subtype&63u)<3 || s.area_defender_cursor ||
        s.area_sequence_result!=1 || s.keeper_decision))wrong();
    if(p==P::field_restart_pending && (f.side || f.ball_owner<1 || f.ball_owner>10 || s.area_sequence_result!=4 ||
        !s.area_contact || s.area_contact->result!=4))wrong();
    if(p==P::restart_area_entry && (f.ball_owner<=f.side || f.ball_owner>f.side+10 ||
        (s.clearance_race?s.area_sequence_result!=3:(s.recovery->attack_subtype ||
            (s.area_sequence_result!=2 && !(s.area_sequence_result==3 && s.clearance_flight))))))wrong();
    if(p==P::boundary_restart) {
        if(field_cell_at(f.ball_x,f.ball_y)!=255 || s.area_sequence_result!=2 ||
            f.side || f.ball_owner<1 || f.ball_owner>10)wrong();
        for(const auto& player:f.motion)if(player.status)wrong();
        for(const auto& keeper:f.keepers)if(keeper.penalty || keeper.stun)wrong();
    }
    if(s.action->action==1 && (p==P::keeper_outlet_pending ||
       (p==P::keeper_possession && (!s.lifecycle || !s.area_contact || s.area_contact->result!=3)))) {
        if(f.side!=11 || f.ball_owner!=11 || s.recovery->opposing_player!=11 || s.recovery->attack_subtype ||
           s.action->auxiliary || f.ball_x!=f.keepers[1].penalty_duration ||
           (!is_away_keeper_goal_mouth_outlet_position(s) &&
            (f.ball_cell>=240 || field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell)) ||
           s.keeper_decision)wrong();
    }
}
bool home_area_shot_consumes_random(const PhaseSessionState& s) noexcept {
    if(is_home_area_shot_continuation_state(s))return s.phase==P::ball_recovery || s.phase==P::selected_defense_animation ||
        s.phase==P::clearance_recovery_ready || s.phase==P::shot_approach_ready || s.phase==P::restart_area_entry;
    if(!is_home_area_shot_session_state(s))return false;
    switch(s.phase) {
    case P::keeper_area_ai_chosen:case P::keeper_area_defender_compared:case P::keeper_area_prefix_done:
    case P::keeper_area_terminal_result:case P::keeper_area_prefix_clock_done:case P::keeper_area_attack_continuation:return true;
    case P::keeper_area_defenders_announced:case P::keeper_area_defender_next:
        if(!s.scheduling || !s.human_defense_choices || s.area_defender_cursor>=s.current.field.selected_defenders || s.area_defender_cursor>=5)return false;
        return s.scheduling->selected_ids[s.area_defender_cursor]==11?
            s.human_defense_choices->actions[s.area_defender_cursor]!=4:
            s.human_defense_choices->actions[s.area_defender_cursor]!=5 && s.human_defense_choices->actions[s.area_defender_cursor]!=6;
    default:return false;
    }
}
void validate_home_area_shot_session_state(const PhaseSessionState& s) {
    if(!is_home_area_shot_session_state(s) || !s.recovery || !s.control || !s.scheduling || !s.experience ||
       !s.human_defense_choices || s.current.field.ball_owner<1 || s.current.field.ball_owner>10 ||
       s.recovery->ball_variant>2 || (s.recovery->attack_subtype&64u) || s.current.field.selected_defenders>5 ||
       s.recovery->opposing_player>21 || s.control->controlled_player<1 || s.control->controlled_player>10 ||
       (s.control->facing!=0 && s.control->facing!=64) || s.saved_ball_flight_flag>1)wrong();
    const auto& f=s.current.field;const auto count=f.selected_defenders;
    // Lifecycle 8B4A retains pre-recovery 5FE (<240) when integer recovery moves (ball_x, ball_y).
    if(f.ball_cell>=240 || (!s.lifecycle && field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell))wrong();
    if(s.action->action==1) {
        pass_target(s);
        if(s.shot_flight || s.ball_trajectory || s.keeper_decision || s.shot_progress)wrong();
    }
    validate_experience_state(*s.experience);
    for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)wrong();
    std::array<bool,22> seen{};
    for(unsigned i=0;i<count;++i) {
        const auto id=s.scheduling->selected_ids[i];
        if(id<11 || id>21 || seen[id])wrong();
        seen[id]=true;
    }
    // At the8298 selector2 entry these bytes still belong to the previous
    // encounter. Only the completed selector output is consumed by829D.
    if(s.phase!=P::keeper_area_ai_chosen)chosen_defenses(s);
    const bool contact=(s.phase>=P::keeper_area_defender_compared && s.phase<=P::keeper_area_contact_presented) ||
        s.phase==P::keeper_area_terminal_result;
    if(contact) {
        if(!s.area_contact || s.area_defender_cursor>=count)wrong();
        const auto& c=*s.area_contact;const auto slot=s.area_defender_cursor;
        if(c.cursor!=slot || c.defense_action!=s.human_defense_choices->actions[slot] ||
           (c.defense_subtype&63u)!=(s.human_defense_choices->subtypes[slot]&63u) ||
           s.recovery->opposing_player!=s.scheduling->selected_ids[slot] || c.result>4 ||
           c.result!=s.area_sequence_result || c.cost>1023 || c.defender_power>255 || c.weakened)wrong();
        const auto& aliases=*s.special_move_context;
        if((aliases.prepared_strength32 && *aliases.prepared_strength32!=c.defender_power) ||
           (aliases.move_cost43f && *aliases.move_cost43f!=c.cost) ||
           (aliases.defense_subtype43e && *aliases.defense_subtype43e!=c.defense_subtype) ||
           (aliases.defense_effect445 && *aliases.defense_effect445!=c.effect))wrong();
    }
    if((s.phase==P::keeper_area_defenders_announced || s.phase==P::keeper_area_defender_next) &&
       (!count || s.area_defender_cursor>=count))wrong();
    if(s.phase==P::keeper_area_prefix_done || s.phase==P::keeper_area_prefix_clock_done ||
       s.phase==P::keeper_area_prefix_added_time || s.phase==P::keeper_area_prefix_period_end ||
       s.phase==P::keeper_area_attack_continuation) {
        if(s.area_sequence_result>1 || (count && s.area_defender_cursor!=count))wrong();
    }
}
SpecialMoveChoice choose_home_area_shot_defense_choice(const PhaseSessionState& s,std::uint8_t id,const ShotContent& content) {
    validate_home_area_shot_session_state(s);
    if(s.phase!=P::keeper_area_ai_chosen || id<11 || id>21)
        throw std::invalid_argument("Home area AI choice needs its actual opposing defender");
    if(id==11) {
        if(!content.ai_keeper_choice)throw std::invalid_argument("Missing home area keeper candidate content");
        const auto& ai=*content.ai_keeper_choice;const auto type=candidate_type(s,id,content.goalkeepers);
        if(type<35 || unsigned(type-35)>=ai.profile_rows.size())
            throw std::invalid_argument("Missing home area keeper AI profile");
        const auto row=ai.profile_rows[type-35][1];
        if(row>=ai.rows.size())throw std::invalid_argument("Missing home area keeper AI row");
        std::array<std::uint8_t,4> choices{};
        for(unsigned i=0;i<4;++i)choices[i]=ai.rows[row][4+i];
        const auto action=choose_ai_action_candidate(choices,s.current.field.random_first);
        if(action>4)throw std::invalid_argument("Home area keeper candidate has no owning action");
        if(action)return {action,0};
        const auto options=session_special_move_options(s,id,SpecialMoveNamespace::keeper,action,content);
        return {action,options.empty()?std::uint8_t{0}:options.front()};
    }
    if(!content.ai_area_choice || !content.ai_pass_defense || !content.home_area_defense_profile_rows)
        throw std::invalid_argument("Missing home area field candidate content");
    const auto& ai=*content.ai_pass_defense;const auto type=candidate_type(s,id,content.field_players);
    if(!type || unsigned(type-1)>=content.home_area_defense_profile_rows->size())throw std::invalid_argument("Missing home area field AI profile");
    // 868E starts at profile+7; context2's8ADE addition reads+9. Only
    // the B8AE candidate rows are shared with the pass-defense provider.
    const auto row=(*content.home_area_defense_profile_rows)[type-1];
    if(row>=ai.rows.size())throw std::invalid_argument("Missing home area field AI row");
    const auto& f=s.current.field;
    const auto x=static_cast<std::uint8_t>(f.ball_x&128u?f.ball_x^255u:f.ball_x);
    const auto y=static_cast<std::uint8_t>(f.ball_y&128u?f.ball_y^255u:f.ball_y);
    if(x<48 || x>=208 || y<80 || y>=176)throw std::invalid_argument("Home area AI position is outside its cell map");
    const auto cell=static_cast<std::uint8_t>(((x-48u)/8u)*12u+(y-80u)/8u);
    std::optional<unsigned> category;
    for(const auto& entry:content.ai_area_choice->cells)if(entry[0]==cell){category=unsigned(entry[1])+12u;break;}
    if(!category || *category>44)throw std::invalid_argument("Missing home area AI cell category");
    std::array<std::uint8_t,4> choices{};
    for(unsigned i=0;i<4;++i)choices[i]=ai.rows[row][*category+i];
    const auto candidate=choose_ai_action_candidate(choices,f.random_first);
    if(candidate==0)return {5,0};
    if(candidate==1)return {3,0};
    if(candidate==3)return {3,1};
    if(candidate!=2)throw std::invalid_argument("Home area field candidate has no owning action");
    const auto options=session_special_move_options(s,id,SpecialMoveNamespace::field_defense,2,content);
    return {2,options.empty()?std::uint8_t{0}:options.front()};
}
HomeAreaShotAdvance prepare_home_area_shot_attack(const PhaseSessionState& input,const ShotContent& content) {
    validate_home_area_shot_session_state(input);
    if(input.phase!=P::keeper_area_ai_chosen)throw std::invalid_argument("Home area attack has already been prepared");
    chosen_defenses(input);
    HomeAreaShotAdvance result{input};auto& s=result.state;auto& f=s.current.field;const auto& actor=f.roster[f.ball_owner];
    if(s.action->action==5 && !content.area_attack5)throw std::invalid_argument("Missing initial-area action5 numeric content");
    const auto& numeric=s.action->action==5?*content.area_attack5:content.attack;
    const auto prepared=prepare_attacking_action({{f.ball_owner,actor.type,static_cast<std::uint8_t>(actor.stamina),
        static_cast<std::uint8_t>(actor.stamina>>8),actor.level},static_cast<std::uint8_t>(s.action->action==5?0:s.action->action),
        s.recovery->ball_variant,s.recovery->attack_subtype,0,f.selected_defenders,f.random_first,f.random_second,false},
        content.field_players,numeric);
    f.roster[f.ball_owner].stamina=prepared.energy.stamina;s.action->power=prepared.action_power.power;
    s.action->move_effect=prepared.preparation.move_effect;s.action->move_flags=prepared.move_flags;
    s.recovery->attack_subtype=prepared.action_power.subtype;
    s.special_move_context->prepared_strength32=prepared.action_power.base;s.special_move_context->move_cost43f=prepared.energy.cost;
    s.area_contact.reset();s.phase=P::keeper_area_attack_prepared;return checked(std::move(result));
}
HomeAreaShotAdvance begin_home_area_shot_prefix(const PhaseSessionState& input) {
    validate_home_area_shot_session_state(input);
    if(input.phase!=P::keeper_area_attack_prepared)throw std::invalid_argument("Home area prefix requires its once-prepared attack");
    HomeAreaShotAdvance result{input};auto& s=result.state;s.phase=P::keeper_area_defense_entry;
    result.presentation.push_back({ControlPresentationKind::script,1});
    const auto count=s.current.field.selected_defenders;
    for(unsigned i=0;i<count;++i)if(s.scheduling->selected_ids[i]==11 || s.human_defense_choices->actions[i]!=6) {
        result.presentation.push_back({ControlPresentationKind::script,2,s.scheduling->selected_ids[i]});
        result.presentation.push_back({ControlPresentationKind::wait_frames,20});
    }
    if(count) {
        result.presentation.push_back({ControlPresentationKind::script,4});
        result.presentation.push_back({ControlPresentationKind::wait_frames,1});
    }
    return checked(std::move(result));
}
HomeAreaShotAdvance acknowledge_home_area_shot_prefix(const PhaseSessionState& input,const HomeAreaShotPresentation& observation) {
    validate_home_area_shot_session_state(input);
    if(input.phase!=P::keeper_area_defense_entry)throw std::invalid_argument("Home area prefix acknowledgement has no pending presentation");
    HomeAreaShotAdvance result{input};auto& s=result.state;observe(s,observation);
    const auto count=s.current.field.selected_defenders;
    if(count) {
        s.area_defender_cursor=0;s.recovery->opposing_player=s.scheduling->selected_ids[count-1];
        s.special_move_context->defense_subtype43e=s.human_defense_choices->subtypes[count-1];
    }
    s.control->last_carrier_cell=0;s.area_sequence_result=0;
    s.phase=count?P::keeper_area_defenders_announced:P::keeper_area_prefix_done;
    return checked(std::move(result));
}
HomeAreaShotAdvance compare_home_area_shot_defender(const PhaseSessionState& input,const ShotContent& content) {
    validate_home_area_shot_session_state(input);
    if(input.phase!=P::keeper_area_defenders_announced && input.phase!=P::keeper_area_defender_next)
        throw std::invalid_argument("Home area comparison requires its next announced defender");
    HomeAreaShotAdvance result{input};auto& s=result.state;auto& f=s.current.field;
    const auto cursor=s.area_defender_cursor,id=s.scheduling->selected_ids[cursor];
    const auto action=s.human_defense_choices->actions[cursor],raw=s.human_defense_choices->subtypes[cursor];
    s.recovery->opposing_player=id;s.area_sequence_result=0;s.special_move_context->defense_subtype43e=raw;
    if(id==11?action==4:action==5 || action==6) {
        ++s.area_defender_cursor;s.area_contact.reset();
        s.phase=s.area_defender_cursor==f.selected_defenders?P::keeper_area_prefix_done:P::keeper_area_defender_next;
        if(s.phase==P::keeper_area_defender_next)result.presentation.push_back({ControlPresentationKind::wait_frames,1});
        return checked(std::move(result));
    }
    const auto& p=f.roster[id];const FieldPlayerRecord player{id,p.type,static_cast<std::uint8_t>(p.stamina),
        static_cast<std::uint8_t>(p.stamina>>8),p.level};
    // The area caller invokes selector8/7, then side0 bypasses8FF3's debit.
    // Its keeper comparison still uses the shared64ratio path at8EE9.
    const auto prepared=id==11?keeper_stat(player,action,raw,content):
        prepare_profiled_field_defender(player,content.field_players,action,s.recovery->ball_variant,raw,content.defense);
    const auto compared=compare_defender_contact(configure_field_comparison({s.action->power,prepared.base_strength,
        f.random_first,f.random_second,0,0,false,false,s.action->menu_route,id,raw,{}},s.action->action,action,id,content.field_comparison,
        s.lifecycle && s.action->action==5?std::optional<std::uint8_t>{initial_area_attack_group(content,s.action->action)}:std::optional<std::uint8_t>{}));
    const auto code=postcompare_defender_result(compared.result_code,f.selected_defenders,id,action,f.ball_x,f.ball_y,f.random_first);
    if(code==4 && compared.result_code==0) {
        for(auto& pstate:f.motion)pstate.status=0;
        for(auto& keeper:f.keepers){keeper.stun=0;keeper.penalty=0;}
    }
    s.special_move_context->prepared_strength32=compared.defender_power;s.special_move_context->move_cost43f=prepared.stamina_cost;
    s.special_move_context->defense_effect445=prepared.move_effect;s.special_move_context->defense_subtype43e=compared.subtype;
    s.area_sequence_result=code;s.area_contact=AreaContactContext{cursor,action,compared.subtype,prepared.move_effect,
        compared.defender_power,prepared.stamina_cost,compared.strength,compared.loss,compared.score,code,false};
    s.phase=P::keeper_area_defender_compared;return checked(std::move(result));
}
HomeAreaShotAdvance advance_home_area_shot_contact_clock(const PhaseSessionState& input,const ShotContent& content) {
    validate_home_area_shot_session_state(input);
    if(input.phase!=P::keeper_area_defender_compared || !content.contact)
        throw std::invalid_argument("Home area contact clock requires its compared result/content");
    HomeAreaShotAdvance result{input};auto& s=result.state;const auto& c=*s.area_contact;
    const auto applied=apply_contact_prelude({s.current,s.recovery->opposing_player,c.defense_action,c.result<2},*content.contact);
    s.current=applied.state;result.clock=applied.clock.continuation;
    if(result.clock==ClockContinuation::period_end)s.phase=P::keeper_area_contact_period_end;
    else if(result.clock==ClockContinuation::added_time_presentation) {
        s.phase=P::keeper_area_contact_added_time;result.presentation.push_back({ControlPresentationKind::display,67});
    } else {
        s.phase=P::keeper_area_contact_clock_done;
        result_presentations(result);
    }
    return checked(std::move(result));
}
HomeAreaShotAdvance resume_home_area_shot_contact_clock(const PhaseSessionState& input) {
    validate_home_area_shot_session_state(input);
    if(input.phase!=P::keeper_area_contact_added_time)throw std::invalid_argument("Home area clock has no pending added-time presentation");
    HomeAreaShotAdvance result{input};result.state.phase=P::keeper_area_contact_clock_done;result_presentations(result);
    return checked(std::move(result));
}
HomeAreaShotAdvance acknowledge_home_area_shot_contact(const PhaseSessionState& input,const HomeAreaShotPresentation& observation) {
    validate_home_area_shot_session_state(input);
    if(input.phase!=P::keeper_area_contact_clock_done)throw std::invalid_argument("Home area contact has no pending result presentation");
    const auto effect=input.area_contact->result<2?input.action->move_effect:input.area_contact->effect;
    if((effect&252u)>=132u && !observation.result_effect_random_first)
        throw std::invalid_argument("Home area result5/6 and7 require their explicit F3 random samples");
    HomeAreaShotAdvance result{input};auto& s=result.state;
    // This owning area pair executes F3 once in5/6, then once in7. It is a
    // separate presentation effect, not another selector8FF3 energy charge.
    if(observation.result_effect_random_first) {
        const auto target=input.area_contact->result<2?input.recovery->opposing_player:input.current.field.ball_owner;
        for(const auto random:*observation.result_effect_random_first) {
            auto& stamina=s.current.field.roster[target].stamina;
            stamina=apply_home_area_shot_presentation_effect(stamina,effect,random).stamina;
        }
    }
    observe(s,observation);s.phase=P::keeper_area_contact_presented;
    return checked(std::move(result));
}
HomeAreaShotAdvance advance_home_area_shot_defender(const PhaseSessionState& input) {
    validate_home_area_shot_session_state(input);
    if(input.phase!=P::keeper_area_contact_presented)throw std::invalid_argument("Home area defender advance needs its completed presentation");
    HomeAreaShotAdvance result{input};auto& s=result.state;const auto& c=*s.area_contact;
    if(c.result<3 && s.recovery->opposing_player==11 && c.defense_action==3)
        s.control->last_carrier_cell=static_cast<std::uint8_t>(s.control->last_carrier_cell+1u);
    if(c.result>=2)s.phase=P::keeper_area_terminal_result;
    else {
        ++s.area_defender_cursor;s.area_contact.reset();
        s.phase=s.area_defender_cursor==s.current.field.selected_defenders?P::keeper_area_prefix_done:P::keeper_area_defender_next;
        if(s.phase==P::keeper_area_defender_next)result.presentation.push_back({ControlPresentationKind::wait_frames,1});
    }
    return checked(std::move(result));
}
HomeAreaShotAdvance advance_home_area_shot_prefix_clock(const PhaseSessionState& input,const ShotContent& content) {
    validate_home_area_shot_session_state(input);
    const bool empty=!input.current.field.selected_defenders;
    const bool pass=input.action->action==1;
    const bool initial_nonshot=empty && input.lifecycle && (input.action->action==4 || input.action->action==5);
    if(input.phase!=P::keeper_area_prefix_done ||
       ((!empty || (!pass && !initial_nonshot)) && !content.area_prefix_elapsed) ||
       (empty && pass && !content.field_encounter_flow) ||
       (initial_nonshot && !content.initial_area_actions))
        throw std::invalid_argument("Home area prefix clock requires its completed prefix and elapsed content");
    HomeAreaShotAdvance result{input};auto& s=result.state;
    // The nonempty prefix reads908E[43B]. Empty90DD reads9109[43B];
    // preserve the established shot0 one-tick path and consume the pass row.
    const auto elapsed=!empty?(*content.area_prefix_elapsed)[s.action->action]:
        pass?content.field_encounter_flow->empty_elapsed[1]:
        initial_nonshot?initial_area_empty_elapsed(content,s.action->action):std::uint8_t{1};
    s.current.field.elapsed=static_cast<std::uint8_t>(s.current.field.elapsed+elapsed);
    const auto recovery=advance_keeper_recovery({s.current.field.keepers,s.current.shared_recovery_flags,s.current.shared_recovery_timer},elapsed);
    s.current.field.keepers=recovery.keepers;s.current.shared_recovery_flags=recovery.shared_flags;s.current.shared_recovery_timer=recovery.shared_timer;
    const auto clock=advance_match_clock(s.current.clock,elapsed,s.current.field.random_first);s.current.clock=clock.state;
    result.clock=clock.continuation;
    s.phase=result.clock==ClockContinuation::period_end?P::keeper_area_prefix_period_end:
        result.clock==ClockContinuation::added_time_presentation?P::keeper_area_prefix_added_time:P::keeper_area_prefix_clock_done;
    if(result.clock==ClockContinuation::added_time_presentation)result.presentation.push_back({ControlPresentationKind::display,67});
    return checked(std::move(result));
}
HomeAreaShotAdvance resume_home_area_shot_prefix_clock(const PhaseSessionState& input) {
    validate_home_area_shot_session_state(input);
    if(input.phase!=P::keeper_area_prefix_added_time)throw std::invalid_argument("Home area prefix has no pending added-time presentation");
    HomeAreaShotAdvance result{input};result.state.phase=P::keeper_area_prefix_clock_done;return checked(std::move(result));
}
HomeAreaShotAdvance dispatch_home_area_shot(const PhaseSessionState& input,const ShotContent& content) {
    validate_home_area_shot_session_state(input);
    const bool terminal=input.phase==P::keeper_area_terminal_result;
    if((input.phase!=P::keeper_area_prefix_clock_done && !terminal) || !content.movement)
        throw std::invalid_argument("Home area dispatch requires its completed prefix and movement content");
    const auto code=input.area_sequence_result;
    if((terminal?code<2 || code>4:code>1) || (terminal && !input.keeper_area))wrong();
    if((terminal?code!=4:bool(input.current.field.selected_defenders)) && !content.experience)
        throw std::invalid_argument("Home area completed attack requires its original experience content");
    HomeAreaShotAdvance result{input};auto& s=result.state;
    s.current.field=advance_field_phase(s.current.field,content.field_players,*content.movement).state;
    // C606 has reused32/33 as a generic pointer. Other aliases retain their
    // independently represented physical values through this operation.
    s.special_move_context->prepared_strength32.reset();
    if(terminal) {
        const auto id=s.recovery->opposing_player;
        if(code!=4)s.experience=award_player_experience(*s.experience,s.current.field.roster[id].type,
            static_cast<std::uint8_t>(id==11?3:2),*content.experience).state;
        if(code==2) {
            if(s.control->last_carrier_cell)s.current.field.keepers[1].stun=6;
            s.phase=P::ball_recovery;
        } else if(code==4)s.phase=P::field_restart_pending;
        else if(id==11 || s.area_contact->defense_action==2) {
            s.current.field.ball_owner=id;s.current.field.side=11;
            s.phase=id==11?P::keeper_possession:P::player_control;
        } else s.phase=P::selected_defense_animation;
        validate_home_area_shot_continuation_state(s);return result;
    }
    if(s.current.field.selected_defenders)s.experience=award_player_experience(*s.experience,
        s.current.field.roster[s.current.field.ball_owner].type,1,*content.experience).state;
    s.phase=P::keeper_area_attack_continuation;result.presentation.push_back({ControlPresentationKind::script,8});
    return checked(std::move(result));
}
HomeAreaShotAdvance dispatch_home_area_shot(const PhaseSessionState& input,const ShotContent& content,
    std::optional<std::uint8_t> observed_motion) {
    auto result=dispatch_home_area_shot(input,content);
    if(observed_motion)result.state.control->motion_requested=*observed_motion;
    if(is_home_area_shot_session_state(result.state))validate_home_area_shot_session_state(result.state);
    else validate_home_area_shot_continuation_state(result.state);
    return result;
}
namespace {
HomeAreaShotAdvance attack_clock_ready(HomeAreaShotAdvance result) {
    auto& s=result.state;
    if(s.control->last_carrier_cell)s.current.field.keepers[1].stun=6;
    if(s.action->action==1) {
        s.phase=P::ordinary_pass_flight_target;
        validate_home_area_shot_continuation_state(s);return result;
    }
    if(s.action->action==4) {
        std::array<std::uint8_t,5> filtered{};unsigned count=0;
        for(unsigned n=0;n<s.current.field.selected_defenders && n<5u;++n) {
            const auto id=s.scheduling->selected_ids[n];
            if(id>=12 && id<=21 && s.human_defense_choices->actions[n]==5)filtered[count++]=id;
        }
        s.recovery->ball_variant=0;
        if(count) {
            s.current.field.selected_defenders=static_cast<std::uint8_t>(count);
            s.scheduling->selected_ids=filtered;
            s.phase=P::area_action4_encounters_pending;
            result.presentation.push_back({ControlPresentationKind::script,46});
        } else s.phase=P::area_action4_control_pending;
        validate_home_area_shot_continuation_state(s);return result;
    }
    if(s.action->action==5) {
        if(s.action->menu_route!=1)wrong();
        if(s.current.field.random_first<224) {
            auto& keeper=s.current.field.keepers[1];
            const auto penalty=static_cast<std::uint8_t>(unsigned(keeper.penalty)+26u);
            keeper.penalty=penalty>=128?std::uint8_t{127}:penalty;
            keeper.penalty_duration=4;s.phase=P::keeper_event_pending;
            result.presentation.push_back({ControlPresentationKind::script,66});
        } else s.phase=P::keeper_event_projection_pending;
        validate_home_area_shot_continuation_state(s);return result;
    }
    if(s.control->last_carrier_cell) {
        s.recovery->opposing_player=11;
        s.phase=P::stunned_keeper_pending;
    } else {s.action->menu_route=0;s.phase=P::shot_approach_ready;}
    validate_home_area_shot_continuation_state(s);return result;
}
}
HomeAreaShotAdvance acknowledge_home_area_shot_attack(const PhaseSessionState& input,const HomeAreaShotPresentation& observation,
    const ShotContent& content,std::optional<std::uint8_t> unopposed) {
    validate_home_area_shot_session_state(input);
    const bool keeper=input.recovery->opposing_player==0 || input.recovery->opposing_player==11;
    if(input.phase!=P::keeper_area_attack_continuation || !input.keeper_area || !content.contact ||
        bool(input.current.field.selected_defenders)==bool(unopposed) ||
        (unopposed && (*unopposed>(input.lifecycle?9u:6u) ||
            (*unopposed>=7u && !keeper && !content.initial_area_actions))))
        throw std::invalid_argument("Home area script8 requires its actual last defense action and contact content");
    HomeAreaShotAdvance result{input};auto& s=result.state;observe(s,observation);
    const auto count=s.current.field.selected_defenders;
    const auto defense=count?s.human_defense_choices->actions[count-1]:*unopposed;
    const auto clock=apply_contact_prelude({s.current,s.recovery->opposing_player,defense,true},*content.contact,
        content.initial_area_actions?std::optional<std::array<std::uint8_t,6>>{content.initial_area_actions->empty_elapsed}:std::nullopt);
    s.current=clock.state;result.clock=clock.clock.continuation;
    if(result.clock==ClockContinuation::period_end) {
        s.phase=P::period_end;validate_home_area_shot_continuation_state(s);return result;
    }
    if(result.clock==ClockContinuation::added_time_presentation) {
        s.phase=P::attack_clock_added_time;result.presentation.push_back({ControlPresentationKind::display,67});
        validate_home_area_shot_continuation_state(s);return result;
    }
    return attack_clock_ready(std::move(result));
}
HomeAreaShotAdvance resume_home_area_shot_attack_clock(const PhaseSessionState& input) {
    validate_home_area_shot_continuation_state(input);
    if(input.phase!=P::attack_clock_added_time)throw std::invalid_argument("Home area attack clock has no pending added-time presentation");
    return attack_clock_ready({input});
}
PhaseSessionState begin_home_area_pass_flight(const PhaseSessionState& input,
    const AreaShotFlightPosition& position,std::uint8_t distance,const MovementGeometryContent& geometry,
    const BallVelocityContent& velocity) {
    validate_home_area_shot_continuation_state(input);
    if(input.phase!=P::ordinary_pass_flight_target || input.action->action!=1 || input.current.field.side)
        throw std::invalid_argument("Home pass flight requires its actual C612/DE5E target handoff");
    auto s=input;auto& f=s.current.field;
    // DE5E calls E059 for a named recipient. A free255 target retains638.
    if(s.area_ai_target->recipient!=255)
        s.area_ai_target->cell=current_pass_receiver_position(f,s.area_ai_target->recipient).cell;
    const auto target=s.area_ai_target->cell;
    retire_session_area_counter_history(s);
    s.shot_flight=ShotFlightContext{distance,target,
        static_cast<std::uint8_t>((s.action->auxiliary&128u)?38:255),false};
    if(s.lifecycle)s.physical_ball_distance62b=distance;
    // New ShotFlight owns actual61A. E73E clears600/5FF, without writing
    // the inactive601 tails, HDC,616/612/617, route1 or the retained043D.
    s.keeper_area.reset();s.area_contact.reset();s.saved_ball_flight_flag=1;
    f.selected_defenders=0;f.elapsed=0;
    BallTrajectoryContext trajectory{
        static_cast<std::uint16_t>((unsigned(f.ball_x)<<8u)|position.x_fraction),
        static_cast<std::uint16_t>((unsigned(f.ball_y)<<8u)|position.y_fraction),
        position.prior_vx,position.prior_vy,s.recovery->x_jitter_control,1};
    if(f.ball_cell==target)s.phase=P::ordinary_pass_flight_arrival;
    else {
        trajectory.direction=calculate_player_direction({trajectory.x,trajectory.y,target,0},f.ball_cell,geometry);
        const auto moved=calculate_ball_velocity(trajectory.direction,velocity);
        trajectory.vx=moved.x;trajectory.vy=moved.y;s.recovery->x_jitter_control=trajectory.direction;
        s.phase=P::ordinary_pass_flight_ready;
    }
    s.ball_trajectory=trajectory;validate_saved_classic_field_pass(s);return s;
}
ControlSetupResult prepare_home_area_shot_control(const PhaseSessionState& input) {
    validate_home_area_shot_continuation_state(input);
    if(input.phase!=P::player_control && input.phase!=P::restart_control_entry)
        throw std::invalid_argument("Home area control requires its actual E0DF handoff");
    return prepare_session_control(input);
}
HomeAreaShotRecovery recover_home_area_shot_ball(const PhaseSessionState& input,const ShotContent& content) {
    validate_home_area_shot_continuation_state(input);
    const bool jitter=input.phase==P::ball_recovery;
    if(jitter?(input.area_sequence_result!=2 || input.current.field.side ||
        input.current.field.ball_owner<1 || input.current.field.ball_owner>10):input.phase!=P::clearance_recovery_ready)
        throw std::invalid_argument("Home area recovery requires its genuine8BDF or8BE5 entry");
    HomeAreaShotRecovery result{input};auto& s=result.state;auto& f=s.current.field;
    const auto ball=jitter?jitter_loose_ball(f.ball_x,f.ball_y,f.random_first,f.random_second):
        LooseBallPosition{f.ball_x,f.ball_y,s.recovery->x_jitter_control,field_cell_at(f.ball_x,f.ball_y)<240};
    f.ball_x=ball.x;f.ball_y=ball.y;s.recovery->x_jitter_control=ball.x_jitter_control;
    if(!ball.inside_field) {
        for(auto& player:f.motion)player.status=0;
        for(auto& keeper:f.keepers){keeper.stun=0;keeper.penalty=0;}
        result.restart=f.ball_x>=48 && f.ball_x<208?BoundaryRestartKind::throw_in:
            ((f.ball_x&128u)?BoundaryRestartKind::corner:BoundaryRestartKind::goal_kick);
        s.phase=P::boundary_restart;
    } else {
        if(!content.movement)throw std::invalid_argument("Interior area recovery needs original movement content");
        f=advance_field_phase(f,content.field_players,*content.movement).state;
        s.special_move_context->prepared_strength32.reset();
        BallRecoveryInput choice{f.ball_x,f.ball_y,f.ball_owner,s.recovery->opposing_player,
            f.random_first,f.random_second,f.elapsed!=0,{}, {}};
        for(unsigned i=0;i<f.motion.size();++i) {
            const auto& player=f.motion[i];choice.players[i]={static_cast<std::uint8_t>(player.x>>8),
                static_cast<std::uint8_t>(player.y>>8),player.status!=0};
        }
        for(unsigned i=0;i<f.selected_defenders;++i)
            choice.selected_defenders.push_back({s.scheduling->selected_ids[i],s.human_defense_choices->actions[i]});
        const auto owner=recover_stationary_ball(choice);result.side_music_requested=f.side!=owner.possession_side;
        f.side=owner.possession_side;f.ball_owner=owner.ball_owner;s.recovery->attack_subtype=owner.attack_subtype;
        auto& player=f.motion[field_motion_index(f.ball_owner)];
        player.x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|(player.x&255u));
        player.y=static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|(player.y&255u));
        if(!s.recovery->ball_variant)s.recovery->ball_variant=static_cast<std::uint8_t>((f.random_first&1u)+1u);
        if(!jitter)s.clearance_race.reset();
        s.phase=P::restart_area_entry;
    }
    if(s.ball_trajectory) {
        auto& t=*s.ball_trajectory;t.x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|(t.x&255u));
        t.y=static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|(t.y&255u));t.direction=s.recovery->x_jitter_control;
    }
    validate_home_area_shot_continuation_state(s);return result;
}
CaptureClearanceResult prepare_home_area_shot_deflection(const PhaseSessionState& input,const CaptureClearanceContent& content) {
    validate_home_area_shot_continuation_state(input);
    if(input.phase!=P::selected_defense_animation || !input.area_contact || input.area_sequence_result!=3 ||
        input.recovery->opposing_player<12 || input.area_contact->defense_action==2)
        throw std::invalid_argument("Home area deflection requires its actual non-intercept C630 result");
    auto s=input;apply_capture_clearance_placement(s.current.field,content);
    s.clearance_flight=ClearanceFlightContext{content.distance_adjustment};s.phase=P::capture_clearance_flight;
    if(s.lifecycle)s.physical_ball_distance62b=content.distance_adjustment;
    validate_home_area_shot_continuation_state(s);return {std::move(s),true,2};
}
ClearanceRaceResult resolve_home_area_shot_deflection_race(const PhaseSessionState& input,const ShotContent& content) {
    validate_home_area_shot_continuation_state(input);
    if(input.phase!=P::capture_clearance_flight || !content.movement || !content.pass_race)
        throw std::invalid_argument("Home area deflection race requires its actual placement and race content");
    auto s=input;const auto numeric=resolve_field_loose_ball_race(s.current.field,s.recovery->opposing_player,
        s.clearance_flight->distance_adjustment,content.field_players,*content.movement,*content.pass_race);
    s.current.field=numeric.field;s.clearance_race=ClearanceRaceContext{numeric.remaining,numeric.active_candidate,numeric.opposing_candidate};
    bool music=false;std::uint8_t script=52;
    if(numeric.winner) {
        auto& f=s.current.field;const auto side=static_cast<std::uint8_t>(*numeric.winner<11?0:11);
        music=side!=f.side;script=static_cast<std::uint8_t>(music?62:28);f.side=side;f.ball_owner=*numeric.winner;
        auto& owner=f.motion[field_motion_index(f.ball_owner)];
        owner.x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|(owner.x&255u));
        owner.y=static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|(owner.y&255u));
        s.phase=P::restart_area_entry; // DF1C area gate precedes the saved28/62.
    } else s.phase=P::clearance_race_timeout;
    validate_home_area_shot_continuation_state(s);
    return {std::move(s),numeric.rounds,numeric.winner,music,script};
}
HomeAreaShotAdvance acknowledge_home_area_shot_deflection_timeout(const PhaseSessionState& input,const HomeAreaShotPresentation& observation) {
    validate_home_area_shot_continuation_state(input);
    if(input.phase!=P::clearance_race_timeout)throw std::invalid_argument("Home area deflection has no pending52 timeout presentation");
    HomeAreaShotAdvance result{input};observe(result.state,observation);result.state.phase=P::clearance_recovery_ready;
    validate_home_area_shot_continuation_state(result.state);return result;
}
}
