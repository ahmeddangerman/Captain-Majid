#include "captain/classic_area_dribble_session.hpp"
#include "captain/classic_campaign_session.hpp"
#include "captain/classic_control_history.hpp"
#include "captain/defender_selection.hpp"
#include "captain/home_area_shot_session.hpp"
#include "captain/opponent_area_shot_session.hpp"
#include <array>
#include <stdexcept>

namespace captain {
namespace {
using Phase=FieldSessionPhase;
[[noreturn]] void invalid() {throw std::invalid_argument("Invalid saved classic area dribble control");}
}
bool is_classic_area_dribble_control(const PhaseSessionState& s) noexcept {
    if(!s.lifecycle || s.boundary_restart || !s.action ||
       (s.current.field.side!=0 && s.current.field.side!=11) ||
       (s.current.field.side==0 && (s.current.field.ball_owner<1 || s.current.field.ball_owner>10)) ||
       s.action->action!=4 || (s.action->menu_route!=1 && s.action->menu_route!=2) || s.area_contact)return false;
    switch(s.phase) {
    case Phase::control_ready:case Phase::control_clock_pending:case Phase::field_round_pending:
    case Phase::ai_cell_decision:case Phase::action_menu_pending:case Phase::field_contact_pending:return true;
    default:return false;
    }
}
void validate_classic_area_dribble_control(const PhaseSessionState& s) {
    if(!is_classic_area_dribble_control(s) || !s.recovery || !s.control || !s.scheduling || !s.experience ||
        s.current.field.ball_owner<=s.current.field.side || s.current.field.ball_owner>s.current.field.side+10u ||
        s.current.field.selected_defenders>(s.current.field.side?4u:5u) ||
        s.recovery->opposing_player>21 || s.recovery->ball_variant || s.recovery->game_mode>5 ||
        s.control->controlled_player<1 || s.control->controlled_player>10 || s.control->decision_timer>10 ||
        (s.control->facing!=0 && s.control->facing!=64) || s.saved_ball_flight_flag>1 ||
        field_cell_at(s.current.field.ball_x,s.current.field.ball_y)==255 ||
        field_cell_at(s.current.field.ball_x,s.current.field.ball_y)!=s.current.field.ball_cell)
        invalid();
    validate_session_lifecycle(s);validate_session_campaign(s);validate_experience_state(*s.experience);
    for(const auto& team:s.current.field.teams)if(team.formation>=4 || team.defense_tactic>=3)invalid();
    //600 alone owns whether601 is an active field selection. Old HDC and
    //616/612/043C-D-E remain uninterpreted until the next action/menu owner.
    const auto opposing=static_cast<std::uint8_t>(s.current.field.side^11u);
    std::array<bool,22> seen{};
    for(unsigned n=0;n<s.current.field.selected_defenders;++n) {
        const auto id=s.scheduling->selected_ids[n];
        if(id<=opposing || id>opposing+10u || seen[id])invalid();seen[id]=true;
    }
    if(s.area_defense && s.human_defense_choices)for(unsigned n=0;n<4;++n)
        if(s.area_defense->actions[n]!=s.human_defense_choices->actions[n] ||
            s.area_defense->subtypes[n]!=s.human_defense_choices->subtypes[n])invalid();
    if(s.pending || s.original_penalty || s.boundary_restart || s.shot_progress || s.shot_flight || s.ball_trajectory ||
        s.clearance_flight || s.clearance_race || s.restart_options || s.sampled_field_pass || s.human_pass_cursor ||
        s.human_pass_steps || s.ordinary_pass_candidates || s.ordinary_pass_recipient || s.ordinary_pass_defenses ||
        s.keeper_decision || s.area_contact || s.area_pass_contact || s.area_special_option || s.area_special_decision ||
        (s.lifecycle ? (s.area_special_cursor>8 && s.area_special_cursor!=64 && s.area_special_cursor!=65) : s.area_special_cursor!=0) ||
        s.area_special_pressed || s.area_action4_restart || s.area_action4_restart_power ||
        s.area_action4_restart_pass_counter || s.kickoff_receiver)invalid();
    if(s.area_ai_target && (s.area_ai_target->recipient || s.area_ai_target->cell || s.area_ai_target->cost>1023))invalid();
    if(s.special_move_context) {
        const auto& c=*s.special_move_context;
        if(c.menu || !has_special_move_context_data(c))invalid();
    }
}
ControlSetupResult prepare_classic_area_dribble_control(const PhaseSessionState& input,
    std::optional<FieldEncounterPresentation> observation) {
    if(input.phase!=Phase::area_action4_control_pending || !input.lifecycle || !input.action || input.action->action!=4)
        throw std::invalid_argument("Classic area dribble entry requires its actual103 caller");
    if(is_home_area_shot_continuation_state(input))validate_home_area_shot_continuation_state(input);
    else validate_opponent_area_shot_session_continuation(input);
    if(!observation || (observation->facing!=0 && observation->facing!=64) ||
        observation->effect_random_first || observation->result_effect_random_first)
        throw std::invalid_argument("Classic area dribble entry requires actual coalesced post-fieldmap/E233 P without effect samples");
    auto out=prepare_session_control(input);
    out.state=apply_field_encounter_presentation(out.state,*observation);
    validate_classic_area_dribble_control(out.state);return out;
}
PhaseSessionState acknowledge_classic_area_dribble_encounters(const PhaseSessionState& input,
    std::optional<FieldEncounterPresentation> observation) {
    if(input.phase!=Phase::area_action4_encounters_pending || !input.lifecycle || !input.action || input.action->action!=4)
        throw std::invalid_argument("Classic dribble field handoff requires its actual LIFE102 caller");
    if(is_home_area_shot_continuation_state(input))validate_home_area_shot_continuation_state(input);
    else validate_opponent_area_shot_session_continuation(input);
    if(!input.human_defense_choices)
        throw std::invalid_argument("Classic dribble field handoff requires full retained HDC without a fabricated fifth byte");
    if(!observation || (observation->facing!=0 && observation->facing!=64) ||
        observation->effect_random_first || observation->result_effect_random_first)
        throw std::invalid_argument("Classic dribble field handoff requires actual post46 P without effect samples");
    auto s=apply_field_encounter_presentation(input,*observation);
    //803E/8041 own only44E/621. C600 has not initialized the next menu or
    // written strength/cursors/HDC/blink, and this caller does not store5FE.
    s.recovery->ball_variant=0;s.action->menu_route=0;
    retain_session_area_counter(s);s.area_ai_target.reset();s.keeper_menu_action.reset();
    s.phase=Phase::field_contact_pending;
    if(!s.area_special_pressed && !s.area_special_option && !s.area_special_decision &&
       (s.area_special_cursor<=8 || s.area_special_cursor==64 || s.area_special_cursor==65)) {
        auto normalized=s;normalized.area_special_cursor=0;
        validate_saved_classic_control(normalized);
    } else validate_saved_classic_control(s);
    return s;
}
}
