#include "captain/restart_route.hpp"
#include "captain/opponent_area_shot_session.hpp"
#include "captain/home_area_shot_session.hpp"
#include <stdexcept>
#include <utility>
namespace captain {
SelectedRestartRouteResult route_session_selected_restart(const PhaseSessionState& input) {
    validate_phase_session(input);
    if(input.phase==FieldSessionPhase::field_restart_pending) {
        const bool area=is_opponent_area_shot_session_continuation(input) ||
            (input.lifecycle && is_home_area_shot_continuation_state(input));
        if(area && !input.human_defense_choices)
            throw std::invalid_argument("Area foul handoff requires complete captured physical choice history");
        const auto& f=input.current.field;const auto& contact=*input.area_contact;
        const auto resolved=resolve_field_interruption({4,f.selected_defenders,input.recovery->opposing_player,
            contact.defense_action,f.side,f.ball_x,f.ball_y,f.random_first,{}});
        const auto restart=resolved.restart.value();auto state=input;
        state.recovery->ball_variant=restart.situation;
        state.boundary_restart=BoundaryRestartContext{};
        state.boundary_restart->caller=restart.route==FieldRestartRoute::field_restart
            ? BoundaryRestartCaller::field_foul : BoundaryRestartCaller::goal_foul;
        if(area) {
            // The physical first four choices remain in captured HDC. These
            // containers describe the consumed initial-area operation only.
            state.keeper_area.reset();state.area_defense.reset();state.area_ai_target.reset();state.area_contact.reset();
        }
        state.phase=FieldSessionPhase::restart_options_pending;
        validate_phase_session(state);return {std::move(state),restart};
    }
    if(input.phase!=FieldSessionPhase::selected_restart_entry)
        throw std::invalid_argument("Restart routing requires the selected restart entry");
    const auto& f=input.current.field;const auto& p=*input.shot_progress;
    const auto resolved=resolve_field_interruption({4,f.selected_defenders,p.defender_id,
        p.defense_action,f.side,f.ball_x,f.ball_y,f.random_first,{}});
    const auto restart=resolved.restart.value();
    auto state=input;state.recovery->ball_variant=restart.situation;
    state.phase=restart.route==FieldRestartRoute::field_restart
        ? FieldSessionPhase::selected_field_restart : FieldSessionPhase::selected_goal_restart;
    validate_phase_session(state);return {std::move(state),restart};
}
}
