#include "captain/opponent_area_shot_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/home_area_shot_session.hpp"
#include "captain/ball_recovery.hpp"
#include "captain/classic_campaign_session.hpp"
#include "captain/classic_field_pass_session.hpp"
#include "captain/ball_flight_session.hpp"
#include "captain/ball_velocity.hpp"
#include "captain/capture_clearance.hpp"
#include "captain/player_movement.hpp"
#include <stdexcept>

namespace captain {
namespace {
[[noreturn]] void invalid(){throw std::invalid_argument("Invalid opponent special area shot owning state");}
using P=FieldSessionPhase;
void choice_aliases(const PhaseSessionState& s) {
    if(s.area_defense && s.human_defense_choices)for(unsigned i=0;i<4;++i)
        if(s.area_defense->actions[i]!=s.human_defense_choices->actions[i] ||
            s.area_defense->subtypes[i]!=s.human_defense_choices->subtypes[i])invalid();
}
bool lifecycle_action(std::uint8_t route,std::uint8_t action) {
    return route==2?(action==1 || action==4 || action==6):
        (action==0 || action==1 || action==4 || action==5);
}
std::array<std::array<std::uint8_t,2>,10> opposing_teammates(const FieldPhaseState& f) {
    std::array<std::array<std::uint8_t,2>,10> teammates{};
    for(std::uint8_t id=12;id<=21;++id) {
        const auto& motion=f.motion[field_motion_index(id)];
        teammates[id-12]={static_cast<std::uint8_t>(motion.x>>8),static_cast<std::uint8_t>(motion.y>>8)};
    }
    return teammates;
}
void lifecycle_common(const PhaseSessionState& s,bool choosing) {
    const bool action4_ground=s.action && s.action->action==4 &&
        (s.phase==P::area_action4_encounters_pending || s.phase==P::area_action4_control_pending);
    const bool action6_destination=s.action && s.action->menu_route==2 && s.action->action==6 &&
        s.phase==P::area_action6_destination_pending;
    if(!s.lifecycle || !s.special_move_context || s.special_move_context->menu || !s.action ||
        (s.action->menu_route!=1 && s.action->menu_route!=2) ||
        (!choosing && !lifecycle_action(s.action->menu_route,s.action->action)) || !s.recovery || !s.control || !s.scheduling ||
        !s.experience || (action6_destination?(bool(s.keeper_area) || !s.physical_ball_distance62b):
            (!s.keeper_area || s.keeper_area->selection_counter!=255)) ||
        s.current.field.side!=11 || s.current.field.ball_owner<12 || s.current.field.ball_owner>21 ||
        (!s.recovery->ball_variant && !action4_ground) || s.recovery->ball_variant>2 ||
        s.recovery->game_mode>5 || s.control->controlled_player>10 ||
        (s.control->facing!=0 && s.control->facing!=64) || s.recovery->opposing_player>21 ||
        s.current.field.selected_defenders>4 || (s.current.field.selected_defenders && !s.area_defense) ||
        s.current.field.ball_cell>=240 || s.saved_ball_flight_flag>1 ||
        (!choosing && ((s.recovery->attack_subtype&64u) || !s.area_ai_target)))invalid();
    validate_session_lifecycle(s);validate_session_campaign(s);validate_experience_state(*s.experience);choice_aliases(s);
    const auto& f=s.current.field;
    for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)invalid();
    std::array<bool,11> seen{};
    for(unsigned n=0;n<f.selected_defenders;++n) {
        const auto id=s.scheduling->selected_ids[n];
        if(id>10 || seen[id] || (!id && (n || s.action->menu_route==2)))invalid();seen[id]=true;
        const auto action=s.area_defense->actions[n],raw=s.area_defense->subtypes[n];
        if(action>(id?6u:4u) || (raw&64u) || (!(id?action==5 || action==6:action==4) && raw>=64))invalid();
    }
    if(!choosing) {
        const auto& target=*s.area_ai_target;
        if(target.cost>1023)invalid();
        if(s.action->action==1) {
            if(target.recipient<12 || target.recipient>21 || target.recipient==f.ball_owner || target.cell>=240 ||
                (s.recovery->attack_subtype&127u))invalid();
        } else {
            const auto expected_cell=action6_destination?f.ball_cell:std::uint8_t{0};
            const auto max_subtype=s.action->action==0?63u:s.action->action==6?1u:0u;
            if(target.recipient || target.cell!=expected_cell ||
                (s.recovery->attack_subtype&127u)>max_subtype)invalid();
        }
    }
    if(s.pending || s.original_penalty || s.shot_progress || s.shot_flight || s.ball_trajectory || s.boundary_restart ||
        s.keeper_decision || s.clearance_flight || s.clearance_race || s.restart_options || s.sampled_field_pass ||
        s.ordinary_pass_candidates || s.ordinary_pass_recipient || s.ordinary_pass_defenses || s.human_pass_cursor ||
        s.human_pass_steps || s.area_pass_contact || s.kickoff_receiver || s.area_special_option || s.area_special_pressed ||
        s.area_special_decision ||
        (s.area_special_cursor>8 && s.area_special_cursor!=64 && s.area_special_cursor!=65) ||
        s.area_action4_restart || s.area_action4_restart_power ||
        s.area_action4_restart_pass_counter)invalid();
}
void common(const PhaseSessionState& s,bool choosing=false) {
    if(s.lifecycle){lifecycle_common(s,choosing);return;}
    if(!s.special_move_context || s.special_move_context->menu || !s.action || (!choosing && s.action->action) ||
        !s.recovery || !s.control || !s.scheduling || !s.experience || !s.keeper_area ||
        (s.current.field.selected_defenders && !s.area_defense) || (!choosing && !s.area_ai_target) ||
        s.current.field.side!=11 || s.current.field.ball_owner<12 || s.current.field.ball_owner>21 ||
        s.action->menu_route!=1 || s.keeper_area->selection_counter!=255 || s.recovery->opposing_player>10 ||
        s.recovery->ball_variant<1 || s.recovery->ball_variant>2 || (s.recovery->attack_subtype&64u) ||
        s.control->controlled_player>10 || (s.control->facing!=0 && s.control->facing!=64) ||
        (!choosing && (s.area_ai_target->recipient || s.area_ai_target->cell || s.area_ai_target->cost>1023)) ||
        s.current.field.selected_defenders>4 || s.saved_ball_flight_flag>1)invalid();
    if(s.pending || s.shot_progress || s.shot_flight || s.ball_trajectory || s.boundary_restart ||
        s.keeper_decision || s.keeper_menu_action || s.clearance_flight || s.clearance_race || s.restart_options ||
        s.sampled_field_pass || s.ordinary_pass_candidates || s.ordinary_pass_recipient || s.ordinary_pass_defenses ||
        s.human_pass_cursor || s.human_pass_steps || s.area_pass_contact || s.kickoff_receiver ||
        s.area_special_option || s.area_special_pressed || s.area_special_decision || s.area_action4_restart ||
        s.area_action4_restart_power || s.area_action4_restart_pass_counter)invalid();
    choice_aliases(s);const auto& f=s.current.field;
    if(f.ball_cell>=240 || field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell)invalid();
    for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)invalid();
    validate_experience_state(*s.experience);std::array<bool,11> seen{};
    for(unsigned i=0;i<s.scheduling->selected_ids.size();++i) {
        const auto id=s.scheduling->selected_ids[i];
        if(i>=f.selected_defenders){if(id)invalid();continue;}
        if(id>10 || seen[id])invalid();seen[id]=true;
        const auto action=s.area_defense->actions[i],raw=s.area_defense->subtypes[i];
        if(action>(id?6u:4u) || (raw&64u) || (!(id?action==5 || action==6:action==4) && raw>=64))invalid();
    }
}
OpponentAreaShotAdvance checked(OpponentAreaShotAdvance out) {validate_opponent_area_shot_session_state(out.state);return out;}
void result_presentations(OpponentAreaShotAdvance& out) {
    out.presentation.push_back({ControlPresentationKind::script,static_cast<std::uint8_t>(out.state.area_contact->result<2?6:5)});
    out.presentation.push_back({ControlPresentationKind::script,7});
}
FieldDefenderPreparationResult keeper_stat(const FieldPlayerRecord& player,std::uint8_t action,std::uint8_t raw,
    const ShotContent& content) {
    if(action>=content.keeper.moves.size())invalid();const auto skill=content.keeper.skill_selectors[action];
    if(skill<23 || skill>30)invalid();const auto profile=resolve_player_profile_reference(player,content.goalkeepers);
    if(profile.profile_id>=content.goalkeepers.skills.size() || (raw&63u)>=content.keeper.moves[action].size())invalid();
    const auto& move=content.keeper.moves[action][raw&63u];
    const auto index=standard_skill_index(content.goalkeepers.skills[profile.profile_id][skill-23],player.level,move.skill_modifier);
    return {skill,index,content.keeper.strength_curve[index],move.effect,
        static_cast<std::uint16_t>(move.cost_low|((unsigned(move.cost_high_flags)&3u)<<8))};
}
void observe(PhaseSessionState& s,const FieldEncounterPresentation& p) {
    if(p.facing!=0 && p.facing!=64)invalid();
    s.control->facing=p.facing;s.control->motion_requested=p.motion;
    if(p.display_flags)s.experience->totals[10]=static_cast<std::uint16_t>((s.experience->totals[10]&255u)|(unsigned(*p.display_flags)<<8));
}
std::vector<std::uint8_t> attack_options(const PhaseSessionState& s,const ShotContent& content) {
    SpecialMoveSelectionInput q{};q.name_space=SpecialMoveNamespace::field_attack;q.action=0;
    q.raw_type=s.current.field.roster[s.current.field.ball_owner].type;q.ball_variant=s.recovery->ball_variant;
    q.mode446=s.recovery->game_mode;q.route621=s.action->menu_route;q.flags449=s.current.shared_recovery_flags;
    for(unsigned i=0;i<10;++i)q.home_types[i]=s.current.field.roster[i+1].type;
    const auto& c=*s.special_move_context;q.story2b=c.story_stage2b.value_or(0);q.flags448=c.flags448.value_or(0);
    const auto selected=select_special_move_options(q,*content.special_moves);
    for(unsigned story=0;story<(c.story_stage2b?1u:2u);++story)for(unsigned flags=0;flags<(c.flags448?1u:2u);++flags) {
        auto candidate=q;if(!c.story_stage2b)candidate.story2b=story?std::uint8_t{255}:std::uint8_t{0};
        if(!c.flags448)candidate.flags448=flags?std::uint8_t{255}:std::uint8_t{0};
        if(select_special_move_options(candidate,*content.special_moves)!=selected)
            throw std::invalid_argument("Away area catalog depends on unobserved story2B or flag448");
    }
    return selected;
}
}
bool is_opponent_area_shot_session_state(const PhaseSessionState& s) noexcept {
    if(!s.special_move_context || s.boundary_restart || s.current.field.side!=11 || !s.action ||
        !(s.lifecycle?(s.action->menu_route==1 || s.action->menu_route==2):s.action->menu_route==1) || !s.keeper_area ||
        (s.current.field.selected_defenders && !s.area_defense))return false;
    if(s.phase==P::keeper_area_choices_done || s.phase==P::keeper_area_defense_complete)return true;
    return (s.lifecycle?lifecycle_action(s.action->menu_route,s.action->action):!s.action->action) && s.area_ai_target &&
        s.phase>=P::keeper_area_ai_chosen && s.phase<=P::keeper_area_attack_continuation;
}
void validate_opponent_area_shot_session_state(const PhaseSessionState& s) {
    if(!is_opponent_area_shot_session_state(s))invalid();
    if(s.phase==P::keeper_area_choices_done || s.phase==P::keeper_area_defense_complete) {
        common(s,true);if(s.area_contact || (s.phase==P::keeper_area_choices_done?bool(s.current.field.selected_defenders):!s.current.field.selected_defenders))invalid();
        return;
    }
    common(s);
    const auto p=s.phase;const auto count=s.current.field.selected_defenders;
    const bool contact=p==P::keeper_area_defender_compared || p==P::keeper_area_contact_clock_done ||
        p==P::keeper_area_contact_added_time || p==P::keeper_area_contact_period_end ||
        p==P::keeper_area_contact_presented || p==P::keeper_area_terminal_result;
    if(contact) {
        if(!s.area_contact || s.area_defender_cursor>=count)invalid();
        const auto& c=*s.area_contact;const auto& aliases=*s.special_move_context;
        if(c.cursor!=s.area_defender_cursor || c.defense_action!=s.area_defense->actions[c.cursor] ||
            (c.defense_subtype&63u)!=(s.area_defense->subtypes[c.cursor]&63u) ||
            s.recovery->opposing_player!=s.scheduling->selected_ids[c.cursor] || c.result>4 ||
            c.result!=s.area_sequence_result || c.defender_power>255 || c.cost>1023 ||
            aliases.move_cost43f!=std::optional<std::uint16_t>{c.cost} ||
            aliases.prepared_strength32!=std::optional<std::uint16_t>{c.defender_power} ||
            aliases.defense_effect445!=std::optional<std::uint8_t>{c.effect} ||
            aliases.defense_subtype43e!=std::optional<std::uint8_t>{c.defense_subtype})invalid();
        if(s.lifecycle && s.keeper_menu_action!=std::optional<std::uint8_t>{c.defense_action})invalid();
    } else if(s.area_contact)invalid();
    if((p==P::keeper_area_defenders_announced || p==P::keeper_area_defender_next) && s.area_defender_cursor>=count)invalid();
    if(p==P::keeper_area_prefix_done || p==P::keeper_area_prefix_clock_done || p==P::keeper_area_prefix_added_time ||
        p==P::keeper_area_prefix_period_end || p==P::keeper_area_attack_continuation) {
        if(s.area_sequence_result>1 || (count && s.area_defender_cursor!=count))invalid();
    }
    if((p==P::keeper_area_contact_added_time || p==P::keeper_area_prefix_added_time) &&
        (s.current.clock.remaining || !s.current.clock.extra_time || !s.current.field.elapsed ||
            s.current.clock.ball_mode || (s.current.clock.script_flags&64u)))invalid();
    if((p==P::keeper_area_contact_period_end || p==P::keeper_area_prefix_period_end) &&
        (s.current.clock.remaining || !(static_cast<std::uint8_t>(s.current.clock.extra_time-s.current.field.elapsed)&128u)))invalid();
}
bool opponent_area_shot_needs_acknowledgement(const PhaseSessionState& s) noexcept {
    if(is_opponent_area_shot_session_continuation(s))return s.phase==P::attack_clock_added_time || s.phase==P::stunned_keeper_decided ||
        s.phase==P::selected_defense_animation || s.phase==P::clearance_race_timeout || s.phase==P::restart_possession_pending ||
        s.phase==P::keeper_event_pending || s.phase==P::area_action4_encounters_pending || s.phase==P::area_action4_control_pending;
    if(!is_opponent_area_shot_session_state(s))return false;
    return s.phase==P::keeper_area_defense_entry || s.phase==P::keeper_area_contact_clock_done ||
        s.phase==P::keeper_area_contact_added_time || s.phase==P::keeper_area_prefix_added_time || s.phase==P::keeper_area_attack_continuation;
}
bool opponent_area_shot_consumes_random(const PhaseSessionState& s) noexcept {
    if(is_opponent_area_shot_session_continuation(s))return s.phase==P::shot_approach_ready ||
        s.phase==P::ball_recovery || s.phase==P::selected_defense_animation || s.phase==P::stunned_keeper_pending ||
        s.phase==P::capture_clearance_flight || s.phase==P::clearance_recovery_ready || s.phase==P::boundary_restart || s.phase==P::restart_area_entry ||
        s.phase==P::keeper_outlet_entry || (s.phase==P::keeper_possession && !s.action->action);
    if(!is_opponent_area_shot_session_state(s))return false;
    switch(s.phase) {
    case P::keeper_area_choices_done:case P::keeper_area_defense_complete:case P::keeper_area_ai_chosen:
    case P::keeper_area_defender_compared:case P::keeper_area_prefix_done:case P::keeper_area_terminal_result:
    case P::keeper_area_prefix_clock_done:case P::keeper_area_attack_continuation:return true;
    case P::keeper_area_defenders_announced:case P::keeper_area_defender_next:
        if(!s.area_defense || !s.scheduling || s.area_defender_cursor>=s.current.field.selected_defenders || s.area_defender_cursor>=4)return false;
        return s.scheduling->selected_ids[s.area_defender_cursor]?s.area_defense->actions[s.area_defender_cursor]!=5 &&
            s.area_defense->actions[s.area_defender_cursor]!=6:s.area_defense->actions[s.area_defender_cursor]!=4;
    default:return false;
    }
}
bool is_opponent_area_shot_session_continuation(const PhaseSessionState& s) noexcept {
    if(!s.special_move_context || s.boundary_restart || !s.action)return false;
    if(s.lifecycle && s.current.field.side==11 && s.action->menu_route==2 &&
        s.action->action==6 && s.phase==P::area_action6_destination_pending && !s.keeper_area)return true;
    if(!s.keeper_area)return false;
    const auto route=s.action->menu_route;
    if(s.lifecycle && s.current.field.side==11) {
        if((s.action->action==1 && s.phase==P::ordinary_pass_flight_target) ||
            (s.action->action==4 && (s.phase==P::area_action4_encounters_pending || s.phase==P::area_action4_control_pending)) ||
            (route==1 && s.action->action==5 && (s.phase==P::keeper_event_pending || s.phase==P::keeper_event_projection_pending ||
                s.phase==P::keeper_event_projected)) ||
            (s.action->action && lifecycle_action(route,s.action->action) &&
                (s.phase==P::period_end || s.phase==P::attack_clock_added_time)))return true;
    }
    if(!s.lifecycle && s.action->action==1)return s.phase==P::keeper_possession && bool(s.area_defense);
    if(s.action->action && !(s.lifecycle && lifecycle_action(route,s.action->action)))return false;
    const bool shot=!s.action->action;
    switch(s.phase) {
    case P::period_end:case P::attack_clock_added_time:case P::shot_approach_ready:case P::shot_flight_pending:
    case P::ball_advance_ready:case P::ball_cell_callback:case P::ball_arrival_callback:case P::ball_already_arrived:
    case P::stunned_keeper_pending:case P::stunned_keeper_decided:return shot && s.current.field.side==11;
    case P::ball_recovery:case P::selected_defense_animation:case P::player_control:case P::keeper_possession:
    case P::field_restart_pending:case P::capture_clearance_flight:case P::clearance_race_timeout:case P::clearance_recovery_ready:
    case P::boundary_restart:case P::restart_area_entry:case P::keeper_area_prepared:case P::restart_possession_pending:
    case P::restart_control_entry:case P::control_ready:
        return (s.area_defense && s.area_contact) ||
            (s.lifecycle && s.action->action==1 && s.phase==P::keeper_possession && bool(s.area_defense));
    case P::keeper_outlet_entry:return shot && bool(s.area_defense);
    default:return false;
    }
}
void validate_opponent_area_shot_session_continuation(const PhaseSessionState& s) {
    const auto p=s.phase;
    if(s.lifecycle && s.action && s.action->action && s.current.field.side==11 &&
        (p==P::ordinary_pass_flight_target || p==P::area_action4_encounters_pending || p==P::area_action4_control_pending ||
            p==P::area_action6_destination_pending ||
            p==P::keeper_event_pending || p==P::keeper_event_projection_pending || p==P::keeper_event_projected ||
            p==P::period_end || p==P::attack_clock_added_time)) {
        if(!is_opponent_area_shot_session_continuation(s))invalid();
        lifecycle_common(s,false);
        if(s.area_contact || s.area_sequence_result>1 || s.special_move_context->prepared_strength32)invalid();
        if(p==P::area_action6_destination_pending &&
            (field_cell_at(s.current.field.ball_x,s.current.field.ball_y)!=s.current.field.ball_cell ||
                s.recovery->opposing_player>21))invalid();
        const auto count=s.current.field.selected_defenders;
        const bool filtered=p==P::area_action4_encounters_pending || p==P::area_action4_control_pending;
        if(filtered) {
            if(s.recovery->ball_variant ||
                (count ? (s.area_defender_cursor>4 || s.area_defender_cursor<count)
                       : (!s.lifecycle && s.area_defender_cursor>4)) ||
                (p==P::area_action4_encounters_pending && !count))invalid();
            if(p==P::area_action4_encounters_pending)
                for(unsigned n=0;n<count;++n)if(!s.scheduling->selected_ids[n])invalid();
        } else if(count && s.area_defender_cursor!=count)invalid();
        // The saved phase owns the66 decision. Current E2 at597 can already
        // be a post-presentation sample and cannot decide that branch again.
        if((p==P::keeper_event_pending && (s.current.field.keepers[0].penalty_duration!=4 ||
                s.current.field.keepers[0].penalty>=128)) ||
            (p==P::keeper_event_projection_pending && s.current.field.random_first<224))invalid();
        if((p==P::period_end || p==P::attack_clock_added_time) && (s.current.clock.remaining ||
            (p==P::period_end?!(static_cast<std::uint8_t>(s.current.clock.extra_time-s.current.field.elapsed)&128u):
                (!s.current.field.elapsed || !s.current.clock.extra_time || s.current.clock.ball_mode ||
                    (s.current.clock.script_flags&64u)))))invalid();
        return;
    }
    const bool later=p==P::capture_clearance_flight || p==P::clearance_race_timeout || p==P::clearance_recovery_ready ||
        p==P::boundary_restart || p==P::restart_area_entry || p==P::keeper_area_prepared ||
        p==P::restart_possession_pending || p==P::restart_control_entry || p==P::control_ready;
    if(!is_opponent_area_shot_session_continuation(s) || !s.recovery || !s.control || !s.scheduling || !s.experience ||
        s.keeper_area->selection_counter!=255 || s.special_move_context->menu || s.special_move_context->prepared_strength32 ||
        (s.current.field.side!=0 && s.current.field.side!=11) || s.current.field.ball_owner>21 ||
        s.recovery->opposing_player>(s.lifecycle?21u:10u) || (s.recovery->attack_subtype&64u) || s.recovery->ball_variant>2 ||
        (p!=P::control_ready && !s.recovery->ball_variant) ||
        s.current.field.selected_defenders>(p==P::keeper_area_prepared && !s.current.field.side?5u:4u) || s.control->controlled_player>10 ||
        (s.control->facing!=0 && s.control->facing!=64) || s.saved_ball_flight_flag>1 ||
        s.pending || s.shot_progress || s.boundary_restart ||
        (s.phase==P::stunned_keeper_decided?!s.keeper_decision:bool(s.keeper_decision)) || (!s.lifecycle && s.keeper_menu_action) ||
        ((!later) && (s.clearance_flight || s.clearance_race)) || s.restart_options || s.sampled_field_pass || s.ordinary_pass_defenses ||
        s.ordinary_pass_candidates || s.ordinary_pass_recipient || s.human_pass_cursor || s.human_pass_steps ||
        s.area_pass_contact || s.kickoff_receiver || s.area_special_option || s.area_special_pressed || s.area_special_decision ||
        s.area_action4_restart || s.area_action4_restart_power || s.area_action4_restart_pass_counter)invalid();
    validate_experience_state(*s.experience);choice_aliases(s);const auto& f=s.current.field;
    for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)invalid();
    const bool pre_step_cell_cache=s.lifecycle && (p==P::keeper_area_attack_continuation ||
        p==P::attack_clock_added_time || p==P::shot_approach_ready || p==P::shot_flight_pending ||
        p==P::ball_advance_ready || p==P::ball_already_arrived || p==P::stunned_keeper_pending ||
        p==P::stunned_keeper_decided || p==P::keeper_outlet_entry || p==P::period_end || p==P::ball_recovery ||
        p==P::selected_defense_animation || p==P::player_control ||
        (p==P::keeper_possession && s.area_contact) || p==P::field_restart_pending);
    const bool keeper_outlet_position=s.lifecycle && p==P::keeper_possession && !f.side && !f.ball_owner &&
        s.action->action==1 && f.ball_x==f.keepers[0].penalty_duration &&
        f.ball_x<48 && f.ball_y>=80 && f.ball_y<176 && f.ball_cell==255;
    if((f.ball_cell>=240 && !keeper_outlet_position) ||
       ((pre_step_cell_cache && !keeper_outlet_position)?field_cell_at(f.ball_x,f.ball_y)>=240:(!later && field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell)))invalid();
    if(later) {
        if(!s.area_defense || !s.area_contact || s.shot_flight || s.ball_trajectory)invalid();
        const auto& c=*s.area_contact;const auto& a=*s.special_move_context;
        if(c.cursor>=4 || c.cursor!=s.area_defender_cursor || (c.result!=2 && c.result!=3) || c.result!=s.area_sequence_result ||
            c.defense_action!=s.area_defense->actions[c.cursor] || (c.defense_subtype&64u) ||
            (c.defense_subtype&63u)!=(s.area_defense->subtypes[c.cursor]&63u) || c.defender_power>255 ||
            c.cost>1023 || c.loss!=c.strength/4u || a.move_cost43f!=std::optional<std::uint16_t>{c.cost} ||
            a.defense_effect445!=std::optional<std::uint8_t>{c.effect} || a.defense_subtype43e!=std::optional<std::uint8_t>{c.defense_subtype})invalid();
        const bool race_setup=p==P::capture_clearance_flight;
        const bool timeout=p==P::clearance_race_timeout || p==P::clearance_recovery_ready;
        if((race_setup || timeout || s.clearance_flight || s.clearance_race) && c.result!=3)invalid();
        if(s.clearance_race && (!s.clearance_flight || s.clearance_race->active_candidate<1 ||
            s.clearance_race->active_candidate>10 || s.clearance_race->opposing_candidate<12 || s.clearance_race->opposing_candidate>21))invalid();
        if(race_setup || timeout) {
            if(!s.clearance_flight || f.side || f.ball_owner<12 ||
                (s.lifecycle?(s.action->menu_route!=1 && s.action->menu_route!=2):s.action->menu_route!=1) ||
                field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell ||
                (race_setup?bool(s.clearance_race):(!s.clearance_race || s.clearance_race->remaining || f.elapsed!=1)))invalid();
        } else if(p==P::boundary_restart) {
            if(c.result!=2 || f.side!=11 || f.ball_owner<12 || field_cell_at(f.ball_x,f.ball_y)!=255)invalid();
            for(const auto& motion:f.motion)if(motion.status)invalid();for(const auto& keeper:f.keepers)if(keeper.penalty || keeper.stun)invalid();
        } else {
            if(f.ball_owner<=f.side || f.ball_owner>f.side+10 || field_cell_at(f.ball_x,f.ball_y)>=240 ||
                (s.clearance_race?(f.elapsed!=1):bool(f.elapsed)))invalid();
            if(p==P::keeper_area_prepared) {
                if(!in_field_goal_area(f.ball_x,f.ball_y) || s.action->menu_route!=((f.ball_x<80?0:11)==f.side?2:1))invalid();
            } else if(p==P::control_ready) {
                const auto& owner=f.motion[field_motion_index(f.ball_owner)];
                if(f.selected_defenders || s.recovery->ball_variant || s.control->decision_timer>10 ||
                    field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell || (owner.x>>8)!=f.ball_x || (owner.y>>8)!=f.ball_y)invalid();
            } else if((p==P::restart_possession_pending || p==P::restart_control_entry) && in_field_goal_area(f.ball_x,f.ball_y))invalid();
            if(!s.clearance_race && !(s.lifecycle && (race_setup || timeout ||
                (p==P::control_ready && s.area_contact->result==3))) && s.recovery->attack_subtype)invalid();
        }
        std::array<bool,22> used{};
        for(unsigned i=0;i<s.scheduling->selected_ids.size();++i) {
            const auto id=s.scheduling->selected_ids[i];if(i>=f.selected_defenders){if(id && !s.lifecycle)invalid();continue;}
            if(id>21 || used[id])invalid();used[id]=true;
            if(p==P::keeper_area_prepared) {const auto other=f.side^11u;if(id<=other || id>other+10u)invalid();}
            else if(id>10 || (!id && s.lifecycle && s.action->menu_route==2))invalid();
        }
        return;
    }
    std::array<bool,11> seen{};for(unsigned i=0;i<s.scheduling->selected_ids.size();++i) {
        const auto id=s.scheduling->selected_ids[i];if(i>=f.selected_defenders){if(id && !s.lifecycle)invalid();continue;}
        if(id>10 || seen[id] || (!id && s.action->menu_route==2))invalid();seen[id]=true;
    }
    if(p==P::keeper_outlet_entry || (p==P::keeper_possession && s.action->action==1)) {
        // 26:$8605 -> 30:$C633 -> 30:$DDFD -> 31:$E6EC preserves $05FA (elapsed)
        // on direct stunned-keeper turnover (!area_contact).
        if(!s.area_defense || s.shot_flight || s.ball_trajectory || s.keeper_decision || f.side ||
            s.recovery->opposing_player || s.action->menu_route!=1 || (s.area_contact && f.elapsed))invalid();
        if(p==P::keeper_outlet_entry) {
            // Actual8605/C633 after the initial-area stunned resolver flips
            // only5FB. It neither transfers441 nor rewrites43D/43E/cost.
            if(f.ball_owner<12 || f.ball_owner>21 || s.area_contact || s.area_sequence_result!=1 ||
                s.area_defender_cursor || (s.recovery->attack_subtype&63u)<3 || !s.control->last_carrier_cell ||
                !f.keepers[0].stun)invalid();
        } else {
            // DDFD owns this temporary positioned keeper state. The caller
            // can retire the initial-area containers only when complete HDC
            // history represents their physical aliases at the next handoff.
            if(f.ball_owner || s.recovery->attack_subtype || s.action->auxiliary ||
                (s.area_sequence_result!=1 && s.area_sequence_result!=3) || f.keepers[0].stun ||
                ((!s.lifecycle || !s.area_contact || s.area_contact->result!=3) &&
                 f.ball_x!=f.keepers[0].penalty_duration))invalid();
            if(s.area_contact) {
                const auto& c=*s.area_contact;const auto& a=*s.special_move_context;
                if(c.cursor>=4 || c.cursor!=s.area_defender_cursor || c.result!=3 ||
                    c.defense_action!=s.area_defense->actions[c.cursor] || (c.defense_subtype&64u) ||
                    (c.defense_subtype&63u)!=(s.area_defense->subtypes[c.cursor]&63u) || c.cost>1023 ||
                    a.move_cost43f!=std::optional<std::uint16_t>{c.cost} || a.defense_effect445!=std::optional<std::uint8_t>{c.effect} ||
                    a.defense_subtype43e!=std::optional<std::uint8_t>{c.defense_subtype})invalid();
            } else if(s.area_sequence_result!=1 || s.area_defender_cursor || !s.control->last_carrier_cell)invalid();
        }
        return;
    }
    const bool terminal=p==P::ball_recovery || p==P::selected_defense_animation || p==P::player_control ||
        p==P::keeper_possession || p==P::field_restart_pending;
    if(terminal) {
        if(s.shot_flight || s.ball_trajectory || !s.area_defense || !s.area_contact ||
            s.area_defender_cursor>=f.selected_defenders || s.area_contact->cursor!=s.area_defender_cursor ||
            s.area_contact->result!=s.area_sequence_result || s.recovery->opposing_player!=s.scheduling->selected_ids[s.area_defender_cursor] ||
            (s.lifecycle?(s.action->menu_route!=1 && s.action->menu_route!=2):s.action->menu_route!=1))invalid();
        const auto expected=p==P::ball_recovery?2u:p==P::field_restart_pending?4u:3u;
        if(s.area_sequence_result!=expected)invalid();
        const auto& c=*s.area_contact;const auto& aliases=*s.special_move_context;
        if(c.defense_action!=s.area_defense->actions[c.cursor] || (c.defense_subtype&64u) ||
            (c.defense_subtype&63u)!=(s.area_defense->subtypes[c.cursor]&63u) ||
            c.defender_power>255 || c.cost>1023 || c.loss!=c.strength/4u ||
            aliases.move_cost43f!=std::optional<std::uint16_t>{c.cost} ||
            aliases.defense_effect445!=std::optional<std::uint8_t>{c.effect} ||
            aliases.defense_subtype43e!=std::optional<std::uint8_t>{c.defense_subtype})invalid();
        if(p==P::player_control || p==P::keeper_possession) {
            if(f.side || f.ball_owner!=s.recovery->opposing_player || (p==P::keeper_possession?f.ball_owner!=0:!f.ball_owner))invalid();
        } else if(f.side!=11 || f.ball_owner<12)invalid();
        return;
    }
    if(f.side!=11 || f.ball_owner<12 || f.ball_owner>21 || s.area_contact || s.area_sequence_result>1)invalid();
    const bool flight=p>=P::ball_advance_ready && p<=P::ball_already_arrived;
    const bool target=p==P::shot_flight_pending || flight;
    const bool clock=p==P::period_end || p==P::attack_clock_added_time;
    const bool stunned=p==P::stunned_keeper_pending || p==P::stunned_keeper_decided;
    if(s.action->menu_route!=((clock || stunned)?1:0) ||
        (f.selected_defenders && !flight && p!=P::stunned_keeper_decided && s.area_defender_cursor!=f.selected_defenders) ||
        (!flight && f.selected_defenders && !s.area_defense) ||
        bool(s.shot_flight)!=target || bool(s.ball_trajectory)!=flight)invalid();
    if(clock && (s.current.clock.remaining ||
        (p==P::period_end?!(static_cast<std::uint8_t>(s.current.clock.extra_time-f.elapsed)&128u):
            (!f.elapsed || !s.current.clock.extra_time || s.current.clock.ball_mode || (s.current.clock.script_flags&64u)))))invalid();
    if(stunned) {
        if(!s.control->last_carrier_cell || !f.keepers[0].stun || s.recovery->opposing_player)invalid();
        if(p==P::stunned_keeper_decided && (s.area_defender_cursor || s.keeper_decision->cursor ||
            s.keeper_decision->result_code>1 || s.keeper_decision->result_code!=s.area_sequence_result ||
            s.keeper_decision->defense_action || s.keeper_decision->defense_subtype || s.keeper_decision->effect))invalid();
    } else if(!clock && s.control->last_carrier_cell)invalid();
    if(target && (s.shot_flight->counter!=255 || s.shot_flight->destination>=240 || s.shot_flight->loose_ball))invalid();
    if(flight) {
        const auto& t=*s.ball_trajectory;
        if(f.elapsed || s.saved_ball_flight_flag || t.flags || (t.x>>8)!=f.ball_x || (t.y>>8)!=f.ball_y ||
            t.direction!=s.recovery->x_jitter_control)invalid();
    }
}
OpponentAreaShotAdvance choose_opponent_area_shot_attack(const PhaseSessionState& input,const ShotContent& content) {
    common(input,true);
    const bool route2=input.action->menu_route==2;
    if((input.phase!=P::keeper_area_defense_complete && input.phase!=P::keeper_area_choices_done) ||
        (input.phase==P::keeper_area_choices_done && input.current.field.selected_defenders) || input.area_contact ||
        !content.ai_area_choice || (!route2 && (!content.special_moves || !content.ai_goal_area_choice)))invalid();
    const auto& f=input.current.field;const auto id=f.ball_owner;const auto& actor=f.roster[id];auto type=actor.type;
    if(!type) {
        const auto offset=content.field_players.generic_slot_offsets[id-11];
        if(offset>=content.field_players.team_types.size())invalid();type=content.field_players.team_types[offset];
    }
    // Candidate profile8A62 reads physical+1/+2 even for a named raw type.
    // Catalog and numeric stat loading keep their separate raw namespaces.
    if(actor.stamina&128u)type=static_cast<std::uint8_t>(actor.stamina>>8);
    OpponentAreaShotAdvance out{input};auto& s=out.state;s.area_ai_target=PhaseSessionState::AreaAiTarget{};
    if(route2) {
        const auto plan=plan_ai_area_action(type,0,0,id,f.ball_x,f.ball_y,f.random_first,f.random_second,
            input.recovery->ball_variant,opposing_teammates(f),*content.ai_area_choice);
        s.action->action=plan.action;s.recovery->attack_subtype=plan.subtype;s.current.field.random_first=plan.random_first;
        if(plan.recipient) {
            if(!plan.cell || *plan.cell>=240)invalid();
            s.area_ai_target=PhaseSessionState::AreaAiTarget{*plan.recipient,*plan.cell,0};
        }
    } else {
        const auto& ai=*content.ai_goal_area_choice;if(type>=ai.profile_rows.size())invalid();
        const auto row=ai.profile_rows[type];if(row>=ai.rows.size())invalid();
        const auto x=static_cast<std::uint8_t>((f.ball_x&128u)?f.ball_x^255u:f.ball_x);
        const auto y=static_cast<std::uint8_t>((f.ball_y&128u)?f.ball_y^255u:f.ball_y);
        const auto cell=field_cell_at(x,y);std::optional<std::uint8_t> category{};
        for(const auto& entry:content.ai_area_choice->cells)if(entry[0]==cell){category=entry[1];break;}
        if(!category || *category>44)invalid();std::array<std::uint8_t,4> choices{};
        for(unsigned i=0;i<4;++i)choices[i]=ai.rows[row][*category+i];
        const auto candidate=choose_ai_action_candidate(choices,f.random_first);
        if(!input.lifecycle && candidate!=0)
            throw std::invalid_argument("Away area non-shot candidate retains its owning continuation");
        if(candidate==0) {
            const auto options=attack_options(input,content);
            s.action->action=0;s.recovery->attack_subtype=options.empty()?s.recovery->ball_variant:options.front();
        } else if(candidate==1 || candidate==3) {
            s.action->action=candidate==1?std::uint8_t{5}:std::uint8_t{4};s.recovery->attack_subtype=0;
        } else if(candidate==2) {
            const auto target=choose_profiled_ai_area_recipient(type,0,0,id,f.ball_x,f.random_first,f.random_second,
                opposing_teammates(f),*content.ai_area_choice);
            s.action->action=target.action;s.recovery->attack_subtype=0;s.current.field.random_first=target.random_first;
            if(target.recipient) {
                if(!target.cell || *target.cell>=240)invalid();
                s.area_ai_target=PhaseSessionState::AreaAiTarget{*target.recipient,*target.cell,0};
            }
        } else invalid();
    }
    s.phase=P::keeper_area_ai_chosen;
    validate_opponent_area_shot_session_state(s);return out;
}
OpponentAreaShotAdvance prepare_opponent_area_shot_attack(const PhaseSessionState& input,const ShotContent& content) {
    validate_opponent_area_shot_session_state(input);if(input.phase!=P::keeper_area_ai_chosen)invalid();
    const auto id=input.current.field.ball_owner;const auto& actor=input.current.field.roster[id];
    const auto action=input.action->action;
    if(action==5 && !content.area_attack5)throw std::invalid_argument("Missing initial-area action5 numeric content");
    if(action==6 && !content.area_attack6)throw std::invalid_argument("Missing initial-area action6 numeric content");
    const auto& numeric=action==5?*content.area_attack5:action==6?*content.area_attack6:content.attack;
    const auto prepared=prepare_attacking_action({{id,actor.type,static_cast<std::uint8_t>(actor.stamina),
        static_cast<std::uint8_t>(actor.stamina>>8),actor.level},static_cast<std::uint8_t>(action==5 || action==6?0:action),
        input.recovery->ball_variant,input.recovery->attack_subtype,
        11,input.current.field.selected_defenders,input.current.field.random_first,input.current.field.random_second,false},
        content.field_players,numeric);
    OpponentAreaShotAdvance out{input};auto& s=out.state;s.action->power=prepared.action_power.power;
    s.action->move_effect=prepared.preparation.move_effect;s.action->move_flags=prepared.move_flags;
    s.recovery->attack_subtype=prepared.action_power.subtype;s.special_move_context->prepared_strength32=prepared.action_power.base;
    s.special_move_context->move_cost43f=prepared.energy.cost;s.area_ai_target->cost=prepared.preparation.stamina_cost;
    s.phase=P::keeper_area_attack_prepared;validate_opponent_area_shot_session_state(s);return out;
}
OpponentAreaShotAdvance begin_opponent_area_shot_prefix(const PhaseSessionState& input) {
    validate_opponent_area_shot_session_state(input);if(input.phase!=P::keeper_area_attack_prepared)invalid();
    OpponentAreaShotAdvance out{input};auto& s=out.state;s.phase=P::keeper_area_defense_entry;
    out.presentation.push_back({ControlPresentationKind::script,1});
    for(unsigned i=0;i<s.current.field.selected_defenders;++i)if(!s.scheduling->selected_ids[i] || s.area_defense->actions[i]!=6) {
        out.presentation.push_back({ControlPresentationKind::script,2,s.scheduling->selected_ids[i]});
        out.presentation.push_back({ControlPresentationKind::wait_frames,20});
    }
    if(s.current.field.selected_defenders) {
        out.presentation.push_back({ControlPresentationKind::script,4});out.presentation.push_back({ControlPresentationKind::wait_frames,1});
    }
    return checked(std::move(out));
}
OpponentAreaShotAdvance acknowledge_opponent_area_shot_prefix(const PhaseSessionState& input,const FieldEncounterPresentation& p) {
    validate_opponent_area_shot_session_state(input);if(input.phase!=P::keeper_area_defense_entry)invalid();
    OpponentAreaShotAdvance out{input};auto& s=out.state;observe(s,p);const auto count=s.current.field.selected_defenders;
    if(count){s.area_defender_cursor=0;s.recovery->opposing_player=s.scheduling->selected_ids[count-1];}
    s.control->last_carrier_cell=0;s.area_sequence_result=0;
    s.phase=count?P::keeper_area_defenders_announced:P::keeper_area_prefix_done;return checked(std::move(out));
}
OpponentAreaShotAdvance compare_opponent_area_shot_defender(const PhaseSessionState& input,const ShotContent& content) {
    validate_opponent_area_shot_session_state(input);
    if(input.phase!=P::keeper_area_defenders_announced && input.phase!=P::keeper_area_defender_next)invalid();
    OpponentAreaShotAdvance out{input};auto& s=out.state;auto& f=s.current.field;const auto cursor=s.area_defender_cursor;
    const auto id=s.scheduling->selected_ids[cursor],action=s.area_defense->actions[cursor],raw=s.area_defense->subtypes[cursor];
    s.recovery->opposing_player=id;s.area_sequence_result=0;s.special_move_context->defense_subtype43e=raw;
    if(id?action==5 || action==6:action==4) {
        ++s.area_defender_cursor;s.phase=s.area_defender_cursor==f.selected_defenders?P::keeper_area_prefix_done:P::keeper_area_defender_next;
        if(s.phase==P::keeper_area_defender_next)out.presentation.push_back({ControlPresentationKind::wait_frames,1});return checked(std::move(out));
    }
    if(s.lifecycle)s.keeper_menu_action=action;
    const auto& p=f.roster[id];const FieldPlayerRecord player{id,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level};
    const auto prepared=id?prepare_profiled_field_defender(player,content.field_players,action,s.recovery->ball_variant,raw,content.defense):
        keeper_stat(player,action,raw,content);
    const auto attack=s.action->action;
    const auto energy=calculate_energy({p.stamina,prepared.stamina_cost,p.type,11,attack,s.recovery->attack_subtype,true,false});
    const auto compared=[&] {
        if(s.action->menu_route==2) {
            if(!content.area_comparison)throw std::invalid_argument("Missing area comparison content");
            const auto selected=select_area_comparison(attack,action,*content.area_comparison,content.field_comparison.eligibility);
            return compare_defender_contact({s.action->power,prepared.base_strength,
                f.random_first,f.random_second,selected.range,selected.offset,energy.weakened,selected.eligible,
                s.action->menu_route,id,raw,selected.thresholds});
        }
        return compare_defender_contact(configure_field_comparison({s.action->power,prepared.base_strength,
            f.random_first,f.random_second,0,0,energy.weakened,false,s.action->menu_route,id,raw,{}},
            attack,action,id,content.field_comparison,
            s.lifecycle?std::optional<std::uint8_t>{initial_area_attack_group(content,attack)}:std::optional<std::uint8_t>{}));
    }();
    const auto code=postcompare_defender_result(compared.result_code,f.selected_defenders,id,action,f.ball_x,f.ball_y,f.random_first);
    f.roster[id].stamina=energy.stamina;
    if(code==4 && compared.result_code==0) {
        for(auto& pstate:f.motion)pstate.status=0;for(auto& keeper:f.keepers){keeper.stun=0;keeper.penalty=0;}
    }
    auto& aliases=*s.special_move_context;aliases.prepared_strength32=compared.defender_power;aliases.move_cost43f=energy.cost;
    aliases.defense_effect445=prepared.move_effect;aliases.defense_subtype43e=compared.subtype;
    s.area_sequence_result=code;s.area_contact=AreaContactContext{cursor,action,compared.subtype,prepared.move_effect,
        compared.defender_power,energy.cost,compared.strength,compared.loss,compared.score,code,energy.weakened};
    s.phase=P::keeper_area_defender_compared;return checked(std::move(out));
}
OpponentAreaShotAdvance advance_opponent_area_shot_contact_clock(const PhaseSessionState& input,const ShotContent& content) {
    validate_opponent_area_shot_session_state(input);if(input.phase!=P::keeper_area_defender_compared || !content.contact)invalid();
    OpponentAreaShotAdvance out{input};auto& s=out.state;const auto& c=*s.area_contact;
    const auto applied=apply_contact_prelude({s.current,s.recovery->opposing_player,c.defense_action,c.result<2},*content.contact);
    s.current=applied.state;out.clock=applied.clock.continuation;
    s.phase=out.clock==ClockContinuation::period_end?P::keeper_area_contact_period_end:
        out.clock==ClockContinuation::added_time_presentation?P::keeper_area_contact_added_time:P::keeper_area_contact_clock_done;
    if(out.clock==ClockContinuation::added_time_presentation)out.presentation.push_back({ControlPresentationKind::display,67});
    else if(out.clock==ClockContinuation::ready)result_presentations(out);return checked(std::move(out));
}
OpponentAreaShotAdvance resume_opponent_area_shot_contact_clock(const PhaseSessionState& input) {
    validate_opponent_area_shot_session_state(input);if(input.phase!=P::keeper_area_contact_added_time)invalid();
    OpponentAreaShotAdvance out{input};out.state.phase=P::keeper_area_contact_clock_done;result_presentations(out);return checked(std::move(out));
}
OpponentAreaShotAdvance acknowledge_opponent_area_shot_contact(const PhaseSessionState& input,const FieldEncounterPresentation& p) {
    validate_opponent_area_shot_session_state(input);if(input.phase!=P::keeper_area_contact_clock_done)invalid();
    const auto effect=input.area_contact->result<2?input.action->move_effect:input.area_contact->effect;
    if((effect&252u)>=132u && !p.result_effect_random_first)
        throw std::invalid_argument("Away area result5/6 then7 require both actual F3 samples");
    OpponentAreaShotAdvance out{input};auto& s=out.state;
    if(p.result_effect_random_first) {
        const auto target=input.area_contact->result<2?input.recovery->opposing_player:input.current.field.ball_owner;
        for(const auto sample:*p.result_effect_random_first) {
            auto& stamina=s.current.field.roster[target].stamina;
            stamina=apply_home_area_shot_presentation_effect(stamina,effect,sample).stamina;
        }
    }
    observe(s,p);s.phase=P::keeper_area_contact_presented;validate_opponent_area_shot_session_state(s);return out;
}
OpponentAreaShotAdvance advance_opponent_area_shot_defender(const PhaseSessionState& input) {
    validate_opponent_area_shot_session_state(input);if(input.phase!=P::keeper_area_contact_presented)invalid();
    OpponentAreaShotAdvance out{input};auto& s=out.state;const auto& c=*s.area_contact;
    if(c.result<3 && !s.recovery->opposing_player && c.defense_action==3)
        s.control->last_carrier_cell=static_cast<std::uint8_t>(s.control->last_carrier_cell+1u);
    if(c.result>=2)s.phase=P::keeper_area_terminal_result;
    else {
        ++s.area_defender_cursor;s.area_contact.reset();s.phase=s.area_defender_cursor==s.current.field.selected_defenders?P::keeper_area_prefix_done:P::keeper_area_defender_next;
        if(s.phase==P::keeper_area_defender_next)out.presentation.push_back({ControlPresentationKind::wait_frames,1});
    }
    return checked(std::move(out));
}
OpponentAreaShotAdvance advance_opponent_area_shot_prefix_clock(const PhaseSessionState& input,const ShotContent& content) {
    validate_opponent_area_shot_session_state(input);
    if(input.phase!=P::keeper_area_prefix_done ||
        ((input.current.field.selected_defenders || !input.lifecycle) && !content.area_prefix_elapsed))invalid();
    OpponentAreaShotAdvance out{input};auto& s=out.state;
    const auto elapsed=s.current.field.selected_defenders?(*content.area_prefix_elapsed)[s.action->action]:
        // $9109[6] = 1 for empty route2 action6; InitialAreaActionContent has size 6.
        s.lifecycle?(s.action->action==6?std::uint8_t{1}:initial_area_empty_elapsed(content,s.action->action)):std::uint8_t{1};
    s.current.field.elapsed=static_cast<std::uint8_t>(s.current.field.elapsed+elapsed);
    const auto recovered=advance_keeper_recovery({s.current.field.keepers,s.current.shared_recovery_flags,s.current.shared_recovery_timer},elapsed);
    s.current.field.keepers=recovered.keepers;s.current.shared_recovery_flags=recovered.shared_flags;s.current.shared_recovery_timer=recovered.shared_timer;
    const auto clock=advance_match_clock(s.current.clock,elapsed,s.current.field.random_first);s.current.clock=clock.state;out.clock=clock.continuation;
    s.phase=out.clock==ClockContinuation::period_end?P::keeper_area_prefix_period_end:
        out.clock==ClockContinuation::added_time_presentation?P::keeper_area_prefix_added_time:P::keeper_area_prefix_clock_done;
    if(out.clock==ClockContinuation::added_time_presentation)out.presentation.push_back({ControlPresentationKind::display,67});return checked(std::move(out));
}
OpponentAreaShotAdvance resume_opponent_area_shot_prefix_clock(const PhaseSessionState& input) {
    validate_opponent_area_shot_session_state(input);if(input.phase!=P::keeper_area_prefix_added_time)invalid();
    OpponentAreaShotAdvance out{input};out.state.phase=P::keeper_area_prefix_clock_done;return checked(std::move(out));
}
OpponentAreaShotAdvance dispatch_opponent_area_shot(const PhaseSessionState& input,const ShotContent& content,std::optional<std::uint8_t> motion) {
    validate_opponent_area_shot_session_state(input);
    const bool terminal=input.phase==P::keeper_area_terminal_result;
    if((input.phase!=P::keeper_area_prefix_clock_done && !terminal) || !motion || !content.movement ||
        ((terminal?input.area_sequence_result!=4:bool(input.current.field.selected_defenders)) && !content.experience))invalid();
    OpponentAreaShotAdvance out{input};auto& s=out.state;s.current.field=advance_field_phase(s.current.field,content.field_players,*content.movement).state;
    s.special_move_context->prepared_strength32.reset();if(motion)s.control->motion_requested=*motion;
    if(terminal) {
        const auto code=s.area_sequence_result,id=s.recovery->opposing_player;
        if(code<2 || code>4)invalid();
        if(code!=4)s.experience=award_player_experience(*s.experience,s.current.field.roster[id].type,
            static_cast<std::uint8_t>(id?2:3),*content.experience).state;
        if(code==2) {
            if(s.control->last_carrier_cell)s.current.field.keepers[0].stun=6;
            s.phase=P::ball_recovery;
        }
        else if(code==4)s.phase=P::field_restart_pending;
        else if(!id || s.area_contact->defense_action==2) {
            s.current.field.ball_owner=id;s.current.field.side=0;s.phase=id?P::player_control:P::keeper_possession;
        } else s.phase=P::selected_defense_animation;
        validate_opponent_area_shot_session_continuation(s);return out;
    }
    if(s.current.field.selected_defenders)s.experience=award_player_experience(*s.experience,
        s.current.field.roster[s.current.field.ball_owner].type,1,*content.experience).state;
    s.phase=P::keeper_area_attack_continuation;out.presentation.push_back({ControlPresentationKind::script,8});return checked(std::move(out));
}
namespace {
OpponentAreaShotAdvance attack_ready(OpponentAreaShotAdvance out,const CaptureClearanceContent* clearance) {
    auto& s=out.state;
    if(s.lifecycle && s.action->action) {
        if(s.control->last_carrier_cell)s.current.field.keepers[0].stun=6;
        if(s.action->action==1)s.phase=P::ordinary_pass_flight_target;
        else if(s.action->action==4) {
            unsigned count=0;
            for(unsigned n=0;n<s.current.field.selected_defenders && n<5u;++n) {
                if(s.scheduling->selected_ids[n] && s.area_defense->actions[n]==5 && count<5u) {
                    const auto dst=count;
                    ++count;
                    s.scheduling->selected_ids[dst]=s.scheduling->selected_ids[n];
                }
            }
            s.recovery->ball_variant=0;
            if(count) {
                s.current.field.selected_defenders=static_cast<std::uint8_t>(count);
                s.phase=P::area_action4_encounters_pending;out.presentation.push_back({ControlPresentationKind::script,46});
            } else s.phase=P::area_action4_control_pending;
        } else if(s.action->action==5) {
            if(s.action->menu_route!=1)invalid();
            if(s.current.field.random_first<224) {
                auto& keeper=s.current.field.keepers[0];
                const auto penalty=static_cast<std::uint8_t>(unsigned(keeper.penalty)+26u);
                keeper.penalty=penalty>=128?std::uint8_t{127}:penalty;
                keeper.penalty_duration=4;s.phase=P::keeper_event_pending;
                out.presentation.push_back({ControlPresentationKind::script,66});
            } else s.phase=P::keeper_event_projection_pending;
        } else if(s.action->action==6) {
            if(s.action->menu_route!=2 || !clearance)
                throw std::invalid_argument("Opponent area action6 continuation requires capture clearance content");
            apply_capture_clearance_placement(s.current.field,*clearance);
            // 1F:E688 uses E6CF/E6C8 for destination and dist62B while retaining side11 possession.
            s.current.field.side=11;
            s.area_ai_target->cell=s.current.field.ball_cell;
            s.physical_ball_distance62b=clearance->distance_adjustment;
            s.keeper_area.reset();
            s.phase=P::area_action6_destination_pending;
        } else invalid();
        validate_opponent_area_shot_session_continuation(s);return out;
    }
    if(s.control->last_carrier_cell) {
        s.current.field.keepers[0].stun=6;s.recovery->opposing_player=0;s.phase=P::stunned_keeper_pending;
    } else {s.action->menu_route=0;s.phase=P::shot_approach_ready;}
    validate_opponent_area_shot_session_continuation(s);return out;
}
}
OpponentAreaShotAdvance acknowledge_opponent_area_shot_attack(const PhaseSessionState& input,const FieldEncounterPresentation& p,
    const ShotContent& content,std::optional<std::uint8_t> unopposed) {
    validate_opponent_area_shot_session_state(input);
    const bool keeper=input.recovery->opposing_player==0 || input.recovery->opposing_player==11;
    if(input.phase!=P::keeper_area_attack_continuation || !content.contact ||
        bool(input.current.field.selected_defenders)==bool(unopposed) ||
        (unopposed && (*unopposed>(input.lifecycle?9u:6u) ||
            (*unopposed>=7u && !keeper && !content.initial_area_actions))))invalid();
    OpponentAreaShotAdvance out{input};auto& s=out.state;observe(s,p);const auto count=s.current.field.selected_defenders;
    // Actual script8's ED53 store owns8E independently of observed0469.
    // The earlier no-lifecycle Task009 interface retains its exact contract.
    if(s.lifecycle)s.control->display_parameter=0;
    const auto defense=count?s.area_defense->actions[count-1]:*unopposed;
    const auto applied=apply_contact_prelude({s.current,s.recovery->opposing_player,defense,true},*content.contact,
        content.initial_area_actions?std::optional<std::array<std::uint8_t,6>>{content.initial_area_actions->empty_elapsed}:std::nullopt);
    s.current=applied.state;out.clock=applied.clock.continuation;
    if(out.clock==ClockContinuation::period_end) {s.phase=P::period_end;validate_opponent_area_shot_session_continuation(s);return out;}
    if(out.clock==ClockContinuation::added_time_presentation) {
        s.phase=P::attack_clock_added_time;out.presentation.push_back({ControlPresentationKind::display,67});
        validate_opponent_area_shot_session_continuation(s);return out;
    }
    return attack_ready(std::move(out),content.capture_clearance?&*content.capture_clearance:nullptr);
}
OpponentAreaShotAdvance resume_opponent_area_shot_attack_clock(const PhaseSessionState& input,
    const CaptureClearanceContent* clearance) {
    validate_opponent_area_shot_session_continuation(input);if(input.phase!=P::attack_clock_added_time)invalid();return attack_ready({input},clearance);
}
OpponentAreaShotAdvance project_opponent_area_keeper_event(const PhaseSessionState& input,
    std::optional<FieldEncounterPresentation> after66,std::optional<OpponentAreaKeeperEventProjection> projection,
    const BallVelocityContent& velocity) {
    const bool home_continuation=is_home_area_shot_continuation_state(input);
    if(home_continuation)validate_home_area_shot_continuation_state(input);
    else validate_opponent_area_shot_session_continuation(input);
    if(!input.lifecycle || input.action->action!=5 ||
        (input.phase!=P::keeper_event_pending && input.phase!=P::keeper_event_projection_pending) ||
        bool(after66)!=(input.phase==P::keeper_event_pending) || !projection ||
        projection->direction!=input.recovery->x_jitter_control ||
        (after66 && (after66->effect_random_first || after66->result_effect_random_first)))
        throw std::invalid_argument("Keeper event requires its saved66 boundary and explicit velocity LOW observations");
    OpponentAreaShotAdvance out{input};auto& s=out.state;
    if(after66) {
        observe(s,*after66);
        // Actual66's ED53 store is separate from the optional0469 observation.
        s.control->display_parameter=0;
    }
    const auto point=project_action5_ball(s.current.field.ball_x,s.current.field.ball_y,
        projection->velocity_x_low,projection->velocity_y_low,projection->direction,velocity);
    s.current.field.ball_x=point.x;s.current.field.ball_y=point.y;
    // E5CC has not called8CA4 or E5E9 yet: keep stale5FE and the actual
    // fractions, velocity facts, prefix/HDC, time and keeper records unchanged.
    s.phase=P::keeper_event_projected;
    if(home_continuation)validate_home_area_shot_continuation_state(s);
    else validate_opponent_area_shot_session_continuation(s);
    return out;
}
SessionApproachResult prepare_opponent_area_shot_approach(const PhaseSessionState& input,const ShotApproachContent& content) {
    validate_opponent_area_shot_session_continuation(input);if(input.phase!=P::shot_approach_ready)invalid();
    const auto& f=input.current.field;const auto approach=calculate_shot_approach({f.ball_x,f.ball_y,f.side,input.recovery->attack_subtype,f.random_first},content);
    auto s=input;s.current.field.random_first=approach.random_first;
    retire_session_area_counter_history(s);
    s.shot_flight=ShotFlightContext{approach.distance_adjustment,approach.destination_cell,255,approach.loose_ball};
    if(s.lifecycle)s.physical_ball_distance62b=approach.distance_adjustment;
    s.phase=P::shot_flight_pending;validate_opponent_area_shot_session_continuation(s);return {std::move(s),approach};
}
PhaseSessionState begin_opponent_area_shot_flight(const PhaseSessionState& input,const AreaShotFlightPosition& p,
    const MovementGeometryContent& geometry,const BallVelocityContent& velocity) {
    validate_opponent_area_shot_session_continuation(input);if(input.phase!=P::shot_flight_pending)invalid();
    auto prepared=input;prepared.saved_ball_flight_flag=0;
    const auto& f=prepared.current.field;
    if(prepared.lifecycle) {
        if(field_cell_at(f.ball_x,f.ball_y)>=240)invalid();
        BallTrajectoryContext t{static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|p.x_fraction),
            static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|p.y_fraction),0,0,prepared.recovery->x_jitter_control,0};
        prepared.current.field.selected_defenders=0;prepared.current.field.elapsed=0;prepared.shot_progress.reset();
        prepared.area_defense.reset();prepared.area_ai_target.reset();prepared.keeper_area.reset();
        if(f.ball_cell==prepared.shot_flight->destination) {
            t.vx=p.prior_vx;t.vy=p.prior_vy;prepared.phase=P::ball_already_arrived;
        } else {
            t.direction=calculate_player_direction({t.x,t.y,prepared.shot_flight->destination,0},f.ball_cell,geometry);
            const auto v=calculate_ball_velocity(t.direction,velocity);t.vx=v.x;t.vy=v.y;
            prepared.recovery->x_jitter_control=t.direction;prepared.phase=P::ball_advance_ready;
        }
        prepared.ball_trajectory=t;validate_phase_session(prepared);return prepared;
    }
    auto s=begin_prepared_session_ball_flight(prepared,p.x_fraction,p.y_fraction,geometry,velocity);
    if(s.phase==P::ball_already_arrived){s.ball_trajectory->vx=p.prior_vx;s.ball_trajectory->vy=p.prior_vy;}
    // E73E owns the new600 selection. The initial-area arrays are consumed,
    // while any independently known physical HDC bytes remain untouched.
    s.area_defense.reset();s.area_ai_target.reset();s.keeper_area.reset();validate_phase_session(s);return s;
}
PhaseSessionState begin_opponent_area_pass_flight(const PhaseSessionState& input,const AreaShotFlightPosition& position,
    std::uint16_t distance,const MovementGeometryContent& geometry,const BallVelocityContent& velocity) {
    validate_opponent_area_shot_session_continuation(input);
    if(input.phase!=P::ordinary_pass_flight_target || input.action->action!=1 ||
        input.current.field.side!=11 || distance>255)
        throw std::invalid_argument("Opponent pass flight requires its actual C612/DE5E target handoff");
    auto s=input;auto& f=s.current.field;
    // DE5E calls E059 for a named recipient. A free255 target retains638.
    if(s.area_ai_target->recipient!=255)
        s.area_ai_target->cell=current_pass_receiver_position(f,s.area_ai_target->recipient).cell;
    s.area_ai_target->cost=0;
    const auto target=s.area_ai_target->cell;
    const auto pass_distance=static_cast<std::uint8_t>(distance);
    retire_session_area_counter_history(s);
    s.shot_flight=ShotFlightContext{pass_distance,target,
        static_cast<std::uint8_t>((s.action->auxiliary&128u)?38:255),false};
    if(s.lifecycle)s.physical_ball_distance62b=pass_distance;
    // New ShotFlight owns actual61A. E73E clears600/5FF and consumed area
    // containers without writing inactive601 tails, HDC,616/612/617 or 043D.
    s.keeper_area.reset();s.area_defense.reset();s.area_contact.reset();s.saved_ball_flight_flag=1;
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
OpponentAreaShotRecovery recover_opponent_area_shot_ball(const PhaseSessionState& input,const ShotContent& content,std::optional<std::uint8_t> motion) {
    validate_opponent_area_shot_session_continuation(input);const bool jitter=input.phase==P::ball_recovery;
    if((!jitter && input.phase!=P::clearance_recovery_ready) || !content.movement)invalid();
    OpponentAreaShotRecovery out{input};auto& s=out.state;auto& f=s.current.field;
    if(jitter && (s.recovery->special_owner_flags&128u) && f.ball_owner==20) {
        s.recovery->special_owner_flags=0;f.roster[20].stamina&=0xff00u;
    }
    const auto ball=jitter?jitter_loose_ball(f.ball_x,f.ball_y,f.random_first,f.random_second):
        LooseBallPosition{f.ball_x,f.ball_y,s.recovery->x_jitter_control,field_cell_at(f.ball_x,f.ball_y)<240};
    f.ball_x=ball.x;f.ball_y=ball.y;s.recovery->x_jitter_control=ball.x_jitter_control;
    if(!ball.inside_field) {
        for(auto& p:f.motion)p.status=0;for(auto& keeper:f.keepers){keeper.penalty=0;keeper.stun=0;}
        out.restart=f.ball_x>=48 && f.ball_x<208?BoundaryRestartKind::throw_in:
            ((f.ball_x&128u)==(f.side==11?128u:0u)?BoundaryRestartKind::goal_kick:BoundaryRestartKind::corner);
        s.phase=P::boundary_restart;
    } else {
        if(!motion)throw std::invalid_argument("Opponent recovery C606 requires its actual scheduler motion postcondition");
        f=advance_field_phase(f,content.field_players,*content.movement).state;s.special_move_context->prepared_strength32.reset();
        s.control->motion_requested=*motion;
        BallRecoveryInput choice{f.ball_x,f.ball_y,f.ball_owner,s.recovery->opposing_player,
            f.random_first,f.random_second,f.elapsed!=0,{}, {}};
        for(unsigned i=0;i<f.motion.size();++i) {
            const auto& p=f.motion[i];choice.players[i]={static_cast<std::uint8_t>(p.x>>8),static_cast<std::uint8_t>(p.y>>8),p.status!=0};
        }
        // The four area slots are the actual first four HDC bytes. A missing
        // fifth byte is neither read nor made known by the owning8C42 scan.
        for(unsigned i=0;i<f.selected_defenders;++i)choice.selected_defenders.push_back({s.scheduling->selected_ids[i],s.area_defense->actions[i]});
        const auto owner=recover_stationary_ball(choice);out.side_music_requested=f.side!=owner.possession_side;
        f.side=owner.possession_side;f.ball_owner=owner.ball_owner;s.recovery->attack_subtype=owner.attack_subtype;
        auto& player=f.motion[field_motion_index(f.ball_owner)];
        player.x=static_cast<std::uint16_t>((player.x&255u)|(unsigned(f.ball_x)<<8));
        player.y=static_cast<std::uint16_t>((player.y&255u)|(unsigned(f.ball_y)<<8));
        if(!s.recovery->ball_variant)s.recovery->ball_variant=static_cast<std::uint8_t>((f.random_first&1u)+1u);
        if(!jitter)s.clearance_race.reset(); // Logical timeout consumed; no RAM clear is projected.
        s.phase=P::restart_area_entry;
    }
    validate_opponent_area_shot_session_continuation(s);return out;
}
CaptureClearanceResult prepare_opponent_area_shot_deflection(const PhaseSessionState& input,const CaptureClearanceContent& content,
    std::optional<std::uint8_t> motion) {
    validate_opponent_area_shot_session_continuation(input);
    if(input.phase!=P::selected_defense_animation || !input.recovery->opposing_player || input.area_contact->defense_action==2 || !motion)invalid();
    auto s=input;apply_capture_clearance_placement(s.current.field,content);
    s.control->motion_requested=*motion;s.clearance_flight=ClearanceFlightContext{content.distance_adjustment};s.phase=P::capture_clearance_flight;
    if(s.lifecycle)s.physical_ball_distance62b=content.distance_adjustment;
    validate_opponent_area_shot_session_continuation(s);return {std::move(s),true,2};
}
ClearanceRaceResult resolve_opponent_area_shot_deflection_race(const PhaseSessionState& input,const ShotContent& content,
    std::optional<std::uint8_t> motion) {
    validate_opponent_area_shot_session_continuation(input);
    if(input.phase!=P::capture_clearance_flight || !content.movement || !content.pass_race || !motion)invalid();
    auto s=input;const auto numeric=resolve_field_loose_ball_race(s.current.field,s.recovery->opposing_player,
        s.clearance_flight->distance_adjustment,content.field_players,*content.movement,*content.pass_race);
    s.current.field=numeric.field;s.clearance_race=ClearanceRaceContext{numeric.remaining,numeric.active_candidate,numeric.opposing_candidate};
    s.control->motion_requested=*motion;bool music=false;std::uint8_t script=52;
    if(numeric.winner) {
        auto& f=s.current.field;const auto side=static_cast<std::uint8_t>(*numeric.winner<11?0:11);music=f.side!=side;
        script=static_cast<std::uint8_t>(music?62:28);f.side=side;f.ball_owner=*numeric.winner;
        auto& player=f.motion[field_motion_index(f.ball_owner)];
        player.x=static_cast<std::uint16_t>((player.x&255u)|(unsigned(f.ball_x)<<8));
        player.y=static_cast<std::uint16_t>((player.y&255u)|(unsigned(f.ball_y)<<8));
        s.phase=P::restart_area_entry;
    } else s.phase=P::clearance_race_timeout;
    validate_opponent_area_shot_session_continuation(s);return {std::move(s),numeric.rounds,numeric.winner,music,script};
}
OpponentAreaShotAdvance acknowledge_opponent_area_shot_timeout(const PhaseSessionState& input,const FieldEncounterPresentation& p) {
    validate_opponent_area_shot_session_continuation(input);if(input.phase!=P::clearance_race_timeout)invalid();
    OpponentAreaShotAdvance out{input};observe(out.state,p);out.state.phase=P::clearance_recovery_ready;
    validate_opponent_area_shot_session_continuation(out.state);return out;
}
ControlSetupResult prepare_opponent_area_shot_control(const PhaseSessionState& input) {
    validate_opponent_area_shot_session_continuation(input);if(input.phase!=P::player_control && input.phase!=P::restart_control_entry)invalid();
    return prepare_session_control(input);
}
}
