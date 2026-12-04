#include "captain/classic_home_pass_target_session.hpp"
#include "captain/phase_session.hpp"
#include "captain/classic_campaign_session.hpp"
#include "captain/defender_selection.hpp"
#include <array>
#include <stdexcept>
namespace captain {
bool is_saved_classic_home_pass_target(const PhaseSessionState& s) noexcept {
    return s.lifecycle && !s.current.field.side && s.action && s.action->action==1 &&
        (s.action->menu_route==1 || s.action->menu_route==2) &&
        (s.phase==FieldSessionPhase::ordinary_human_pass_target || s.phase==FieldSessionPhase::ordinary_human_pass_confirmed);
}
void validate_saved_classic_home_pass_target(const PhaseSessionState& s) {
    if(!is_saved_classic_home_pass_target(s) || !s.recovery || !s.control || !s.scheduling || !s.experience ||
        !s.keeper_area || !s.human_pass_cursor || !s.ordinary_pass_candidates)
        throw std::invalid_argument("Saved home area pass target requires its owning physical contexts");
    validate_session_lifecycle(s);validate_session_campaign(s);validate_experience_state(*s.experience);
    const auto& f=s.current.field;
    const bool confirmed=s.phase==FieldSessionPhase::ordinary_human_pass_confirmed;
    if(!f.ball_owner || f.ball_owner>10 || f.ball_cell>=240 || f.ball_cell!=field_cell_at(f.ball_x,f.ball_y) ||
        s.recovery->opposing_player>21 || s.recovery->attack_subtype || s.recovery->ball_variant>2 ||
        s.recovery->game_mode>5 || s.control->controlled_player>10 || s.current.clock.ball_mode!=129 ||
        *s.human_pass_cursor>=240 || s.human_pass_steps || s.keeper_area->selection_counter!=255 ||
        f.selected_defenders>5 || bool(s.ordinary_pass_recipient)!=confirmed)
        throw std::invalid_argument("Saved home area pass target lost its current ordinary-pass tuple");
    const auto& carrier=f.motion[field_motion_index(f.ball_owner)];
    if((carrier.x>>8u)!=f.ball_x || (carrier.y>>8u)!=f.ball_y)
        throw std::invalid_argument("Saved home area pass target lost the actual carrier snap");
    for(const auto& shape:f.teams)if(shape.formation>=4 || shape.defense_tactic>=3)
        throw std::invalid_argument("Saved home area pass target has an invalid team shape");
    std::array<bool,22> seen{};
    for(unsigned n=0;n<f.selected_defenders;++n){
        const auto id=s.scheduling->selected_ids[n];
        if(id<11 || id>21 || seen[id] || (id==11 && (s.action->menu_route==2 || n!=0)))
            throw std::invalid_argument("Saved home area pass target lost its opposing area prefix");
        seen[id]=true;
    }
    const auto& context=*s.ordinary_pass_candidates;const auto& candidates=context.candidates;
    if(candidates.count>4 || candidates.allied_count>candidates.count ||
        (!context.scanned && (candidates.count || candidates.allied_count)) ||
        (candidates.allied_count && candidates.allied_count!=candidates.count))
        throw std::invalid_argument("Saved home area pass target has invalid candidate counts");
    for(unsigned n=0;n<candidates.ids.size();++n){
        const auto id=candidates.ids[n];
        if(n>=candidates.count?id!=0:id==f.ball_owner || !id || id>21 || id==11 ||
            (n && id<=candidates.ids[n-1]) || ((n<candidates.allied_count)!=(id<11)))
            throw std::invalid_argument("Saved home area pass target lost its ordered candidate list");
    }
    if(confirmed){
        bool found=*s.ordinary_pass_recipient==255 && !candidates.allied_count;
        for(unsigned n=0;n<candidates.allied_count;++n)if(candidates.ids[n]==*s.ordinary_pass_recipient)found=true;
        if(!found)throw std::invalid_argument("Saved home area pass recipient is absent from its actual candidate list");
    }
    if(s.pending || s.original_penalty || s.boundary_restart || s.shot_progress || s.shot_flight || s.ball_trajectory ||
        s.clearance_flight || s.clearance_race || s.restart_options || s.sampled_field_pass || s.ordinary_pass_defenses ||
        s.keeper_decision || s.area_defense || s.area_contact || s.area_ai_target || s.area_special_option ||
        s.area_special_decision || s.area_action4_restart || s.area_action4_restart_power ||
        s.area_action4_restart_pass_counter || s.area_pass_contact || s.kickoff_receiver)
        throw std::invalid_argument("Saved home area pass target retains an unrelated active operation");
    if(s.special_move_context){const auto& c=*s.special_move_context;
        if(c.menu || !has_special_move_context_data(c))
            throw std::invalid_argument("Saved home area pass target has an active or empty special context");
    }
    // D7E8/E6EC own only the target setup. HDC,043D,616/612 and unused601
    // tails remain physical history; no AI, energy, clock or profile is run.
}
}
