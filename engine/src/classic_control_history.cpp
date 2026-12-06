#include "captain/classic_control_history.hpp"
#include "captain/classic_campaign_session.hpp"
#include "captain/home_area_shot_session.hpp"
#include "captain/opponent_area_shot_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/control_tick.hpp"
#include <array>
#include <stdexcept>

namespace captain {
namespace {
using Phase=FieldSessionPhase;
[[noreturn]] void invalid() {throw std::invalid_argument("Invalid saved classic control history");}
bool active_operation(const PhaseSessionState& s) noexcept {
    return s.pending || s.original_penalty || s.boundary_restart || s.shot_progress || s.shot_flight || s.ball_trajectory ||
        s.clearance_flight || s.clearance_race || s.restart_options || s.sampled_field_pass || s.human_pass_cursor ||
        s.human_pass_steps || s.ordinary_pass_candidates || s.ordinary_pass_recipient || s.ordinary_pass_defenses ||
        s.keeper_decision || s.area_contact || s.area_pass_contact || s.area_special_option || s.area_special_decision ||
        s.area_special_cursor ||
        s.area_special_pressed || s.area_action4_restart || s.area_action4_restart_power ||
        s.area_action4_restart_pass_counter || s.kickoff_receiver ||
        (s.special_move_context && s.special_move_context->menu) ||
        (s.area_ai_target && (s.area_ai_target->recipient || s.area_ai_target->cell));
}
}
bool is_saved_classic_control(const PhaseSessionState& s) noexcept {
    const auto& f=s.current.field;
    if(!s.lifecycle || (f.side!=0 && f.side!=11) || f.ball_owner<=f.side || f.ball_owner>f.side+10u || active_operation(s))
        return false;
    switch(s.phase) {
    case Phase::control_ready:case Phase::control_clock_pending:case Phase::field_round_pending:
    case Phase::ai_cell_decision:case Phase::action_menu_pending:case Phase::field_contact_pending:
    case Phase::control_added_time:
    case Phase::goal_area_action:return true;
    case Phase::period_end:
        return s.action && s.recovery && s.control && s.scheduling && s.experience &&
            !is_home_area_shot_continuation_state(s) && !is_opponent_area_shot_session_continuation(s);
    default:return false;
    }
}
void validate_saved_classic_control(const PhaseSessionState& s) {
    if(!is_saved_classic_control(s) || !s.action || !s.recovery || !s.control || !s.scheduling || !s.experience ||
        s.current.field.selected_defenders>(s.current.field.side==0?5u:4u) ||
        s.recovery->opposing_player>21 || s.recovery->ball_variant>2 || s.recovery->game_mode>5 ||
        s.control->controlled_player>10 || (s.current.field.side==11 && !s.control->controlled_player) ||
        s.control->decision_timer>10 || (s.control->facing!=0 && s.control->facing!=64) || s.saved_ball_flight_flag>1 ||
        s.current.field.ball_cell>=240 || field_cell_at(s.current.field.ball_x,s.current.field.ball_y)==255 ||
        (s.phase!=Phase::field_contact_pending &&
         !(s.lifecycle &&
           ((!s.current.clock.ball_mode && !s.current.clock.script_flags &&
             s.action->action==2 &&
             (s.phase==Phase::control_clock_pending || s.phase==Phase::control_added_time ||
              s.phase==Phase::field_round_pending || s.phase==Phase::period_end ||
              s.phase==Phase::goal_area_action || s.phase==Phase::control_ready)) ||
            (s.phase==Phase::period_end && !s.action->menu_route && s.action->action<=3))) &&
         field_cell_at(s.current.field.ball_x,s.current.field.ball_y)!=s.current.field.ball_cell))
        invalid();
    //8044/C600 enters the field prompt before an owning E6EC cell refresh, and
    //E1B2->E1E7 (action2) keeps that un-refreshed 05FE until E186/E6EC runs.
    validate_session_lifecycle(s);validate_session_campaign(s);validate_experience_state(*s.experience);
    if(s.phase==Phase::control_added_time && (s.current.field.elapsed!=1 || s.current.clock.remaining))invalid();
    if(s.phase==Phase::period_end && s.current.clock.remaining)invalid();
    if(s.phase==Phase::goal_area_action && (!control_keeper_challenge_available(s.current.field) ||
        s.current.clock.ball_mode || s.current.clock.script_flags))
        invalid();
    for(const auto& team:s.current.field.teams)if(team.formation>=4 || team.defense_tactic>=3)invalid();
    // E49C owns600. Only the active prefix is a current field selection;
    // neither its unread HDC choices nor inactive601 tails acquire a value.
    const auto opposing=static_cast<std::uint8_t>(s.current.field.side^11u);
    std::array<bool,22> seen{};
    for(unsigned n=0;n<s.current.field.selected_defenders;++n) {
        const auto id=s.scheduling->selected_ids[n];
        if(id<=opposing || id>opposing+10u || seen[id])invalid();seen[id]=true;
    }
    if(s.area_defense && s.human_defense_choices)for(unsigned n=0;n<4;++n)
        if(s.area_defense->actions[n]!=s.human_defense_choices->actions[n] ||
            s.area_defense->subtypes[n]!=s.human_defense_choices->subtypes[n])invalid();
    // Optional area views carry only completed/inactive history here. Their
    // raw actions, subtypes, blink and pressed bytes remain uninterpreted.
    if(s.keeper_area && s.keeper_area->selection_counter!=255)invalid();
    if(s.area_ai_target && s.area_ai_target->cost>1023)invalid();
    if(s.special_move_context) {
        const auto& c=*s.special_move_context;
        if(!has_special_move_context_data(c))invalid();
    }
}
}
