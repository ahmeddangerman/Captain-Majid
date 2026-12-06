#include "captain/classic_keeper_control_session.hpp"
#include "captain/classic_control_history.hpp"
#include "captain/classic_keeper_event_recovery.hpp"
#include "captain/defender_selection.hpp"
#include <stdexcept>

namespace captain {
namespace {
using Phase=FieldSessionPhase;
bool direct_interception(const PhaseSessionState& s) noexcept {
    return s.area_contact && s.area_contact->result==3;
}
}
bool is_classic_keeper_control(const PhaseSessionState& s) noexcept {
    return s.lifecycle && s.action && s.keeper_area && s.phase==Phase::keeper_event_control_presentation;
}
void validate_classic_keeper_control(const PhaseSessionState& s) {
    if(!is_classic_keeper_control(s))
        throw std::invalid_argument("Classic keeper control requires its saved610 caller and physical owners");
    auto caller=s;caller.phase=Phase::keeper_event_field_pending;
    validate_classic_keeper_event_recovery(caller);
    // C60F jumps directly to E0DF. Other proved callers first test8B4A;
    // goal-area selection and an actual out-of-play restart remain elsewhere.
    if(!direct_interception(s) && (field_cell_at(s.current.field.ball_x,s.current.field.ball_y)==255 ||
        in_field_goal_area(s.current.field.ball_x,s.current.field.ball_y)))
        throw std::invalid_argument("Keeper race or recovery control requires its actual nonarea return");
}
ControlSetupResult begin_classic_keeper_control(const PhaseSessionState& input) {
    if(input.phase!=Phase::keeper_event_field_pending)
        throw std::invalid_argument("Keeper control begin requires the actual608 caller boundary");
    ControlSetupResult out{input};out.state.phase=Phase::keeper_event_control_presentation;
    validate_classic_keeper_control(out.state);
    std::uint8_t script=44;
    if(direct_interception(input))script=30;
    else if(input.clearance_race && input.clearance_race->remaining) {
        // Defender-side turnover selects 62; retained attacker side selects 28.
        const bool same_side=(input.current.field.side<11u)==(input.clearance_race->active_candidate<11u);
        script=static_cast<std::uint8_t>(same_side?28:62);
    }
    out.presentation.push_back({ControlPresentationKind::script,script});return out;
}
ControlSetupResult prepare_classic_keeper_control(const PhaseSessionState& input,
    std::optional<FieldEncounterPresentation> observation) {
    validate_classic_keeper_control(input);
    if(!observation || (observation->facing!=0 && observation->facing!=64) ||
        observation->effect_random_first || observation->result_effect_random_first)
        throw std::invalid_argument("Keeper control requires actual coalesced post-fieldmap/E233 P without effect samples");
    auto out=prepare_session_control(input);
    out.state=apply_field_encounter_presentation(out.state,*observation);
    if(out.state.keeper_area || !out.state.special_move_context ||
        out.state.special_move_context->retained_area_counter61a!=
            std::optional<std::uint8_t>{input.keeper_area->selection_counter})
        throw std::invalid_argument("Keeper control setup lost the transferred physical61A owner");
    if(!out.state.area_special_pressed && !out.state.area_special_option && !out.state.area_special_decision &&
       (out.state.area_special_cursor<=8 || out.state.area_special_cursor==64 || out.state.area_special_cursor==65)) {
        auto normalized=out.state;normalized.area_special_cursor=0;
        validate_saved_classic_control(normalized);
    } else validate_saved_classic_control(out.state);
    return out;
}
}
