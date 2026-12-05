#include "captain/classic_field_pass_session.hpp"
#include "captain/phase_session.hpp"
#include "captain/classic_campaign_session.hpp"
#include "captain/defender_selection.hpp"
#include <stdexcept>

namespace captain {
bool is_saved_classic_field_pass(const PhaseSessionState& s) noexcept {
    return s.lifecycle && s.action && (s.action->action==1 || s.action->action==3) &&
        s.saved_ball_flight_flag==1 && s.phase>=FieldSessionPhase::ordinary_pass_flight_ready &&
        s.phase<=FieldSessionPhase::ordinary_free_pass_contest_winner &&
        (s.phase!=FieldSessionPhase::ordinary_pass_control_entry || s.area_ai_target || s.shot_flight || s.ball_trajectory);
}
void validate_saved_classic_field_pass(const PhaseSessionState& s) {
    if(!is_saved_classic_field_pass(s) || !s.recovery || !s.control || !s.scheduling || !s.experience ||
        !s.area_ai_target || !s.shot_flight || !s.ball_trajectory)
        throw std::invalid_argument("Saved field pass requires its physical owners and complete flight tuple");
    validate_session_lifecycle(s);validate_session_campaign(s);validate_experience_state(*s.experience);
    if(s.phase==FieldSessionPhase::ordinary_pass_control_entry)
        throw std::invalid_argument("Control350 has already retired the saved pass tuple");
    const auto& f=s.current.field;const auto& target=*s.area_ai_target;
    const auto& flight=*s.shot_flight;const auto& t=*s.ball_trajectory;
    const bool cached_entry=s.phase==FieldSessionPhase::ordinary_pass_flight_ready ||
        s.phase==FieldSessionPhase::ordinary_pass_flight_arrival ||
        s.phase==FieldSessionPhase::ordinary_pass_received;
    if((f.side!=0 && f.side!=11) || f.ball_owner<=f.side || f.ball_owner>f.side+10u ||
        f.ball_cell>=240 || (cached_entry?field_cell_at(f.ball_x,f.ball_y)==255:
            field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell) ||
        s.recovery->opposing_player>21 || s.recovery->ball_variant>2 || s.recovery->game_mode>5 ||
        (s.recovery->attack_subtype&64u) || s.control->controlled_player>10 || s.action->menu_route>5 ||
        target.cell>=240 || target.cost || flight.destination!=target.cell || flight.loose_ball ||
        (target.recipient!=255 && (target.recipient<=f.side || target.recipient>f.side+10u)) ||
        t.flags!=1 || t.direction!=s.recovery->x_jitter_control ||
        (t.x>>8u)!=f.ball_x || (t.y>>8u)!=f.ball_y ||
        f.selected_defenders>(f.side==0?5u:4u))
        throw std::invalid_argument("Saved field pass has inconsistent physical flight or recipient owners");
    for(const auto& shape:f.teams)if(shape.formation>=4 || shape.defense_tactic>=3)
        throw std::invalid_argument("Saved field pass has an invalid team shape");
    const auto defending=static_cast<std::uint8_t>(f.side^11u);
    for(unsigned n=0;n<f.selected_defenders;++n) {
        const auto id=s.scheduling->selected_ids[n];
        if(id<=defending || id>defending+10u)
            throw std::invalid_argument("Saved field pass prefix contains a nonopposing field player");
    }
    // Repeated selected IDs are possible across appended cell selections.
    // Inactive prefix tails and the retained cursor/result are not a new menu.
    if(s.pending || s.original_penalty || s.boundary_restart || s.shot_progress || s.clearance_flight ||
        s.clearance_race || s.restart_options || s.sampled_field_pass || s.human_pass_cursor || s.human_pass_steps ||
        s.ordinary_pass_candidates || s.ordinary_pass_recipient || s.ordinary_pass_defenses ||
        s.keeper_decision || s.keeper_area || s.area_defense || s.area_contact || s.area_special_option ||
        s.area_special_decision || s.area_action4_restart || s.area_action4_restart_power ||
        s.area_action4_restart_pass_counter || s.area_pass_contact || s.kickoff_receiver)
        throw std::invalid_argument("Saved field pass retains an unrelated active operation");
    if(s.special_move_context) {
        const auto& c=*s.special_move_context;
        if(c.menu || !has_special_move_context_data(c))
            throw std::invalid_argument("Saved field pass has an active or empty special move context");
    }
    const auto p=s.phase;
    // Arrival starts at cursor0 when elapsed is zero. Only a resumed active
    // prefix consumes the retained616; the next comparison overwrites612.
    if(p==FieldSessionPhase::ordinary_pass_flight_arrival && f.selected_defenders &&
        f.elapsed && s.area_defender_cursor>=f.selected_defenders)
        throw std::invalid_argument("Saved pass arrival cursor exceeds its consumed active prefix");
    if((p==FieldSessionPhase::ordinary_pass_flight_ready || p==FieldSessionPhase::ordinary_pass_flight_callback) &&
        f.ball_cell==flight.destination)
        throw std::invalid_argument("Saved field pass has not entered its actual arrival phase");
    if((p==FieldSessionPhase::ordinary_pass_flight_arrival || p==FieldSessionPhase::ordinary_pass_received) &&
        f.ball_cell!=flight.destination)
        throw std::invalid_argument("Saved field pass arrival lost its destination-cell write");
    const bool received=p==FieldSessionPhase::ordinary_pass_received || p==FieldSessionPhase::ordinary_pass_recipient_positioned;
    if(received && (f.selected_defenders || target.recipient==255 || f.ball_owner!=target.recipient))
        throw std::invalid_argument("Saved pass reception requires its unopposed named recipient");
    const bool winner=p==FieldSessionPhase::ordinary_free_pass_contest_winner;
    if(winner && (target.recipient!=255 || f.selected_defenders || f.elapsed>1 || f.ball_cell!=flight.destination))
        throw std::invalid_argument("Saved free-pass winner has an inconsistent race endpoint");
    if(p==FieldSessionPhase::ordinary_pass_recipient_positioned || (winner && !f.elapsed)) {
        const auto& owner=f.motion[field_motion_index(f.ball_owner)];
        if((owner.x>>8u)!=f.ball_x || (owner.y>>8u)!=f.ball_y)
            throw std::invalid_argument("Saved pass positioning lost its owning player-coordinate write");
    }
    // 043D and captured defensive subtype arrays are inactive physical history.
    // No profile, velocity, distance or counter sample is inferred here.
}
}
