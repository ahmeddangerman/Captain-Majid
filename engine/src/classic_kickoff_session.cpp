#include "captain/classic_kickoff_session.hpp"
#include "captain/phase_session.hpp"
#include "captain/defender_selection.hpp"
#include <algorithm>
#include <stdexcept>

namespace captain {
bool is_saved_classic_kickoff(const PhaseSessionState& state) noexcept {
    return state.lifecycle && !state.boundary_restart && state.phase>=FieldSessionPhase::goal_kickoff_pending &&
        state.phase<=FieldSessionPhase::kickoff_control_pending;
}
void validate_saved_classic_kickoff(const PhaseSessionState& state) {
    if(!is_saved_classic_kickoff(state) || !state.lifecycle->period27 || *state.lifecycle->period27>3 ||
        !state.action || !state.recovery || !state.control || !state.scheduling || !state.experience || !state.score)
        throw std::invalid_argument("Saved kickoff requires its period and current physical owners");
    const auto& f=state.current.field;const auto& clock=state.current.clock;const auto p=state.phase;
    const bool formed=p>=FieldSessionPhase::kickoff_formation_placed;
    const bool selected=p>=FieldSessionPhase::kickoff_receiver_selected;
    if((f.side!=0 && f.side!=11) || f.ball_owner>21 || !clock.remaining || clock.extra_time || clock.flags ||
        clock.script_flags || clock.ball_mode || f.elapsed || f.selected_defenders || f.movement_region ||
        state.action->menu_route || state.action->cursor || state.action->flash_counter || state.action->auxiliary ||
        state.action->power || state.control->decision_timer ||
        (p!=FieldSessionPhase::kickoff_control_pending && state.control->controlled_player) ||
        state.control->last_carrier_cell || state.scheduling->field_cycle || state.scheduling->energy_cycle ||
        std::any_of(state.scheduling->selected_ids.begin(),state.scheduling->selected_ids.end(),[](auto id){return id!=0;}) ||
        bool(state.kickoff_formation)!=formed || bool(state.kickoff_receiver)!=selected ||
        state.area_defender_cursor || state.area_sequence_result || state.saved_ball_flight_flag)
        throw std::invalid_argument("Saved kickoff retained cleared field or chooser scratch");
    for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)
        throw std::invalid_argument("Saved kickoff has an invalid team shape");
    for(const auto& player:f.motion)if(player.status)
        throw std::invalid_argument("Saved kickoff retained player status before formation control");
    for(const auto& keeper:f.keepers)if(keeper.stun)
        throw std::invalid_argument("Saved kickoff retained keeper status before formation control");
    if(state.pending || state.shot_progress || state.clearance_flight || state.clearance_race || state.restart_options ||
        state.shot_flight || state.sampled_field_pass || state.human_pass_cursor ||
        state.human_pass_steps || state.ordinary_pass_candidates || state.ordinary_pass_recipient || state.ordinary_pass_defenses ||
        state.ball_trajectory || state.keeper_decision || state.keeper_area || state.area_defense || state.area_special_option ||
        state.area_special_decision || state.area_ai_target || state.area_contact || state.area_action4_restart ||
        state.area_action4_restart_power || state.area_action4_restart_pass_counter || state.area_pass_contact ||
        (state.special_move_context && state.special_move_context->menu))
        throw std::invalid_argument("Saved kickoff has an active operation from the preceding possession");
    if(state.human_defense_choices &&
        (std::any_of(state.human_defense_choices->actions.begin(),state.human_defense_choices->actions.end(),[](auto n){return n!=0;}) ||
         std::any_of(state.human_defense_choices->subtypes.begin(),state.human_defense_choices->subtypes.end(),[](auto n){return n!=0;})))
        throw std::invalid_argument("Saved kickoff retained nonzero choices after the actual CF1F reset");
    if(selected && (*state.kickoff_receiver<=f.side || *state.kickoff_receiver>f.side+10))
        throw std::invalid_argument("Saved kickoff receiver is outside its current side");
    if(formed && f.ball_owner!=(p==FieldSessionPhase::kickoff_control_pending?*state.kickoff_receiver:f.side+8u))
        throw std::invalid_argument("Saved kickoff lost its owning ball-carrier write");
    if(p<=FieldSessionPhase::kickoff_receiver_selected && (f.ball_x || f.ball_y || f.ball_cell))
        throw std::invalid_argument("Saved kickoff has ball coordinates before placement");
    if(p==FieldSessionPhase::kickoff_ball_placed) {
        const auto& owner=f.motion[field_motion_index(f.ball_owner)];
        if(f.ball_x!=(owner.x>>8u) || f.ball_y!=(owner.y>>8u) || f.ball_cell!=field_cell_at(f.ball_x,f.ball_y))
            throw std::invalid_argument("Saved kickoff ball disagrees with its actual placement");
    }
    if(p==FieldSessionPhase::kickoff_control_pending && state.control->controlled_player!=1)
        throw std::invalid_argument("Saved kickoff omitted its control-handoff store");
    validate_experience_state(*state.experience);
    // 43B/C/D/E are inactive physical history here. Original mirrored-read
    // comparisons prove no access through the owning E233/firstE145 epoch.
}
}
