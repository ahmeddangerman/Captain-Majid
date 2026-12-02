#include "captain/opponent_area_shot_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/home_area_shot_session.hpp"
#include "captain/ball_recovery.hpp"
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
void common(const PhaseSessionState& s,bool choosing=false) {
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
    if(!s.special_move_context || s.boundary_restart || s.current.field.side!=11 || !s.action || s.action->menu_route!=1 || !s.keeper_area ||
        (s.current.field.selected_defenders && !s.area_defense))return false;
    if(s.phase==P::keeper_area_choices_done || s.phase==P::keeper_area_defense_complete)return true;
    return !s.action->action && s.area_ai_target &&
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
        s.phase==P::selected_defense_animation || s.phase==P::clearance_race_timeout || s.phase==P::restart_possession_pending;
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
    if(!s.special_move_context || s.boundary_restart || !s.keeper_area || !s.action)return false;
    if(s.action->action==1)return s.phase==P::keeper_possession && bool(s.area_defense);
    if(s.action->action)return false;
    switch(s.phase) {
    case P::period_end:case P::attack_clock_added_time:case P::shot_approach_ready:case P::shot_flight_pending:
    case P::ball_advance_ready:case P::ball_cell_callback:case P::ball_arrival_callback:case P::ball_already_arrived:
    case P::stunned_keeper_pending:case P::stunned_keeper_decided:return s.current.field.side==11;
    case P::ball_recovery:case P::selected_defense_animation:case P::player_control:case P::keeper_possession:
    case P::field_restart_pending:case P::capture_clearance_flight:case P::clearance_race_timeout:case P::clearance_recovery_ready:
    case P::boundary_restart:case P::restart_area_entry:case P::keeper_area_prepared:case P::restart_possession_pending:
    case P::restart_control_entry:case P::control_ready:return s.area_defense && s.area_contact;
    case P::keeper_outlet_entry:return bool(s.area_defense);
    default:return false;
    }
}
void validate_opponent_area_shot_session_continuation(const PhaseSessionState& s) {
    const auto p=s.phase;
    const bool later=p==P::capture_clearance_flight || p==P::clearance_race_timeout || p==P::clearance_recovery_ready ||
        p==P::boundary_restart || p==P::restart_area_entry || p==P::keeper_area_prepared ||
        p==P::restart_possession_pending || p==P::restart_control_entry || p==P::control_ready;
    if(!is_opponent_area_shot_session_continuation(s) || !s.recovery || !s.control || !s.scheduling || !s.experience ||
        s.keeper_area->selection_counter!=255 || s.special_move_context->menu || s.special_move_context->prepared_strength32 ||
        (s.current.field.side!=0 && s.current.field.side!=11) || s.current.field.ball_owner>21 ||
        s.recovery->opposing_player>10 || (s.recovery->attack_subtype&64u) || s.recovery->ball_variant>2 ||
        (p!=P::control_ready && !s.recovery->ball_variant) ||
        s.current.field.selected_defenders>(p==P::keeper_area_prepared && !s.current.field.side?5u:4u) || s.control->controlled_player>10 ||
        (s.control->facing!=0 && s.control->facing!=64) || s.saved_ball_flight_flag>1 ||
        s.pending || s.shot_progress || s.boundary_restart ||
        (s.phase==P::stunned_keeper_decided?!s.keeper_decision:bool(s.keeper_decision)) || s.keeper_menu_action ||
        ((!later) && (s.clearance_flight || s.clearance_race)) || s.restart_options || s.sampled_field_pass || s.ordinary_pass_defenses ||
        s.ordinary_pass_candidates || s.ordinary_pass_recipient || s.human_pass_cursor || s.human_pass_steps ||
        s.area_pass_contact || s.kickoff_receiver || s.area_special_option || s.area_special_pressed || s.area_special_decision ||
        s.area_action4_restart || s.area_action4_restart_power || s.area_action4_restart_pass_counter)invalid();
    validate_experience_state(*s.experience);choice_aliases(s);const auto& f=s.current.field;
    for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)invalid();
    if(f.ball_cell>=240 || (!later && field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell))invalid();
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
            if(!s.clearance_flight || f.side || f.ball_owner<12 || s.action->menu_route!=1 ||
                field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell ||
                (race_setup?bool(s.clearance_race):(!s.clearance_race || s.clearance_race->remaining || f.elapsed!=1)))invalid();
        } else if(p==P::boundary_restart) {
            if(c.result!=2 || f.side!=11 || f.ball_owner<12 || field_cell_at(f.ball_x,f.ball_y)!=255)invalid();
            for(const auto& motion:f.motion)if(motion.status)invalid();for(const auto& keeper:f.keepers)if(keeper.penalty || keeper.stun)invalid();
        } else {
            if(f.ball_owner<=f.side || f.ball_owner>f.side+10 || field_cell_at(f.ball_x,f.ball_y)>=240 || f.elapsed)invalid();
            if(p==P::keeper_area_prepared) {
                if(!in_field_goal_area(f.ball_x,f.ball_y) || s.action->menu_route!=((f.ball_x<80?0:11)==f.side?2:1))invalid();
            } else if(p==P::control_ready) {
                const auto& owner=f.motion[field_motion_index(f.ball_owner)];
                if(f.selected_defenders || s.recovery->ball_variant || s.control->decision_timer!=10 ||
                    field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell || (owner.x>>8)!=f.ball_x || (owner.y>>8)!=f.ball_y)invalid();
            } else if((p==P::restart_possession_pending || p==P::restart_control_entry) && in_field_goal_area(f.ball_x,f.ball_y))invalid();
            if(!s.clearance_race && s.recovery->attack_subtype)invalid();
        }
        std::array<bool,22> used{};
        for(unsigned i=0;i<s.scheduling->selected_ids.size();++i) {
            const auto id=s.scheduling->selected_ids[i];if(i>=f.selected_defenders){if(id)invalid();continue;}
            if(id>21 || used[id])invalid();used[id]=true;
            if(p==P::keeper_area_prepared) {const auto other=f.side^11u;if(id<=other || id>other+10u)invalid();}
            else if(id>10)invalid();
        }
        return;
    }
    std::array<bool,11> seen{};for(unsigned i=0;i<s.scheduling->selected_ids.size();++i) {
        const auto id=s.scheduling->selected_ids[i];if(i>=f.selected_defenders){if(id)invalid();continue;}
        if(id>10 || seen[id])invalid();seen[id]=true;
    }
    if(p==P::keeper_outlet_entry || (p==P::keeper_possession && s.action->action==1)) {
        if(!s.area_defense || s.shot_flight || s.ball_trajectory || s.keeper_decision || f.side ||
            s.recovery->opposing_player || s.action->menu_route!=1 || f.elapsed)invalid();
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
                f.ball_x!=f.keepers[0].penalty_duration)invalid();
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
            s.action->menu_route!=1 || f.elapsed)invalid();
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
    if((input.phase!=P::keeper_area_defense_complete && input.phase!=P::keeper_area_choices_done) ||
        (input.phase==P::keeper_area_choices_done && input.current.field.selected_defenders) || input.area_contact || !content.special_moves ||
        !content.ai_goal_area_choice || !content.ai_area_choice)invalid();
    const auto& f=input.current.field;const auto id=f.ball_owner;const auto& actor=f.roster[id];auto type=actor.type;
    if(!type) {
        const auto offset=content.field_players.generic_slot_offsets[id-11];
        if(offset>=content.field_players.team_types.size())invalid();type=content.field_players.team_types[offset];
    }
    // Candidate profile8A62 reads physical+1/+2 even for a named raw type.
    // Catalog and numeric stat loading keep their separate raw namespaces.
    if(actor.stamina&128u)type=static_cast<std::uint8_t>(actor.stamina>>8);
    const auto& ai=*content.ai_goal_area_choice;if(type>=ai.profile_rows.size())invalid();
    const auto row=ai.profile_rows[type];if(row>=ai.rows.size())invalid();
    const auto x=static_cast<std::uint8_t>((f.ball_x&128u)?f.ball_x^255u:f.ball_x);
    const auto y=static_cast<std::uint8_t>((f.ball_y&128u)?f.ball_y^255u:f.ball_y);
    const auto cell=field_cell_at(x,y);std::optional<std::uint8_t> category{};
    for(const auto& entry:content.ai_area_choice->cells)if(entry[0]==cell){category=entry[1];break;}
    if(!category || *category>44)invalid();std::array<std::uint8_t,4> choices{};
    for(unsigned i=0;i<4;++i)choices[i]=ai.rows[row][*category+i];
    if(choose_ai_action_candidate(choices,f.random_first)!=0)
        throw std::invalid_argument("Away area non-shot candidate retains its owning continuation");
    const auto options=attack_options(input,content);OpponentAreaShotAdvance out{input};auto& s=out.state;
    s.action->action=0;s.recovery->attack_subtype=options.empty()?s.recovery->ball_variant:options.front();
    s.area_ai_target=PhaseSessionState::AreaAiTarget{};s.phase=P::keeper_area_ai_chosen;
    validate_opponent_area_shot_session_state(s);return out;
}
OpponentAreaShotAdvance prepare_opponent_area_shot_attack(const PhaseSessionState& input,const ShotContent& content) {
    validate_opponent_area_shot_session_state(input);if(input.phase!=P::keeper_area_ai_chosen)invalid();
    const auto id=input.current.field.ball_owner;const auto& actor=input.current.field.roster[id];
    const auto prepared=prepare_attacking_action({{id,actor.type,static_cast<std::uint8_t>(actor.stamina),
        static_cast<std::uint8_t>(actor.stamina>>8),actor.level},0,input.recovery->ball_variant,input.recovery->attack_subtype,
        11,input.current.field.selected_defenders,input.current.field.random_first,input.current.field.random_second,false},
        content.field_players,content.attack);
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
    const auto& p=f.roster[id];const FieldPlayerRecord player{id,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level};
    const auto prepared=id?prepare_profiled_field_defender(player,content.field_players,action,s.recovery->ball_variant,raw,content.defense):
        keeper_stat(player,action,raw,content);
    const auto energy=calculate_energy({p.stamina,prepared.stamina_cost,p.type,11,0,s.recovery->attack_subtype,true,false});
    const auto compared=compare_defender_contact(configure_field_comparison({s.action->power,prepared.base_strength,
        f.random_first,f.random_second,0,0,energy.weakened,false,s.action->menu_route,id,raw,{}},0,action,id,content.field_comparison));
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
    validate_opponent_area_shot_session_state(input);if(input.phase!=P::keeper_area_prefix_done || !content.area_prefix_elapsed)invalid();
    OpponentAreaShotAdvance out{input};auto& s=out.state;const auto elapsed=s.current.field.selected_defenders?(*content.area_prefix_elapsed)[0]:std::uint8_t{1};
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
OpponentAreaShotAdvance attack_ready(OpponentAreaShotAdvance out) {
    auto& s=out.state;if(s.control->last_carrier_cell) {
        s.current.field.keepers[0].stun=6;s.recovery->opposing_player=0;s.phase=P::stunned_keeper_pending;
    } else {s.action->menu_route=0;s.phase=P::shot_approach_ready;}
    validate_opponent_area_shot_session_continuation(s);return out;
}
}
OpponentAreaShotAdvance acknowledge_opponent_area_shot_attack(const PhaseSessionState& input,const FieldEncounterPresentation& p,
    const ShotContent& content,std::optional<std::uint8_t> unopposed) {
    validate_opponent_area_shot_session_state(input);
    if(input.phase!=P::keeper_area_attack_continuation || !content.contact ||
        bool(input.current.field.selected_defenders)==bool(unopposed) || (unopposed && *unopposed>6))invalid();
    OpponentAreaShotAdvance out{input};auto& s=out.state;observe(s,p);const auto count=s.current.field.selected_defenders;
    const auto defense=count?s.area_defense->actions[count-1]:*unopposed;
    const auto applied=apply_contact_prelude({s.current,s.recovery->opposing_player,defense,true},*content.contact);
    s.current=applied.state;out.clock=applied.clock.continuation;
    if(out.clock==ClockContinuation::period_end) {s.phase=P::period_end;validate_opponent_area_shot_session_continuation(s);return out;}
    if(out.clock==ClockContinuation::added_time_presentation) {
        s.phase=P::attack_clock_added_time;out.presentation.push_back({ControlPresentationKind::display,67});
        validate_opponent_area_shot_session_continuation(s);return out;
    }
    return attack_ready(std::move(out));
}
OpponentAreaShotAdvance resume_opponent_area_shot_attack_clock(const PhaseSessionState& input) {
    validate_opponent_area_shot_session_continuation(input);if(input.phase!=P::attack_clock_added_time)invalid();return attack_ready({input});
}
SessionApproachResult prepare_opponent_area_shot_approach(const PhaseSessionState& input,const ShotApproachContent& content) {
    validate_opponent_area_shot_session_continuation(input);if(input.phase!=P::shot_approach_ready)invalid();
    const auto& f=input.current.field;const auto approach=calculate_shot_approach({f.ball_x,f.ball_y,f.side,input.recovery->attack_subtype,f.random_first},content);
    auto s=input;s.current.field.random_first=approach.random_first;
    s.shot_flight=ShotFlightContext{approach.distance_adjustment,approach.destination_cell,255,approach.loose_ball};
    s.phase=P::shot_flight_pending;validate_opponent_area_shot_session_continuation(s);return {std::move(s),approach};
}
PhaseSessionState begin_opponent_area_shot_flight(const PhaseSessionState& input,const AreaShotFlightPosition& p,
    const MovementGeometryContent& geometry,const BallVelocityContent& velocity) {
    validate_opponent_area_shot_session_continuation(input);if(input.phase!=P::shot_flight_pending)invalid();
    auto prepared=input;prepared.saved_ball_flight_flag=0;
    auto s=begin_prepared_session_ball_flight(prepared,p.x_fraction,p.y_fraction,geometry,velocity);
    if(s.phase==P::ball_already_arrived){s.ball_trajectory->vx=p.prior_vx;s.ball_trajectory->vy=p.prior_vy;}
    // E73E owns the new600 selection. The initial-area arrays are consumed,
    // while any independently known physical HDC bytes remain untouched.
    s.area_defense.reset();s.area_ai_target.reset();s.keeper_area.reset();validate_phase_session(s);return s;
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
