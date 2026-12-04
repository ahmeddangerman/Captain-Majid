#include "captain/period_runtime.hpp"
#include "captain/match_save.hpp"
#include "captain/classic_kickoff_session.hpp"
#include "captain/kickoff_session.hpp"
#include "captain/kickoff_selection.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace captain {
MatchStepResult step_classic_kickoff_runtime(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
    MatchStepResult result{input};
    if(event.sequence<=input.last_sequence){result.unsupported=UnsupportedCapability::input_sequence;return result;}
    if(!content.data || !content.data->kickoff){result.unsupported=UnsupportedCapability::content;return result;}
    try {
        validate_match_runtime(input);
        if(!is_saved_classic_kickoff(input.session) || event.action!=MatchAction::none || event.target || event.held || event.pressed)
            throw std::invalid_argument("Saved kickoff requires neutral intent");
        const auto p=input.session.phase;
        if(event.kind!=(p==FieldSessionPhase::kickoff_ball_placed?MatchInputKind::presentation_complete:MatchInputKind::tick)) {
            result.unsupported=UnsupportedCapability::presentation;return result;
        }
        auto next=input;const auto& data=*content.data->kickoff;
        const auto observed=content.kickoff_observation.value_or(ClassicKickoffObservation{});
        const auto random=[&]() -> std::uint8_t {
            if(observed.random_e2)return *observed.random_e2;
            if(input.mode==MatchTimingMode::original_backed && !input.random_values_known)
                throw std::invalid_argument("Original kickoff selection requires observedE2");
            return input.session.current.field.random_first;
        };
        if(p==FieldSessionPhase::goal_kickoff_pending) {
            auto side=input.session.current.field.side;
            if(input.session.lifecycle->stage==ClassicMatchLifecycleStage::opening_kickoff) {
                if(!input.session.lifecycle->opponent2b)throw std::invalid_argument("Opening selection requires actual opponent2B");
                const auto team=*input.session.lifecycle->opponent2b;
                side=select_kickoff_side(team,team==3?0:random());
            }
            next.session=prepare_session_kickoff_formation(input.session,side,data.formation,true);
            next.home_keeper_y=next.session.kickoff_formation->keeper_y[0];next.home_keeper_y_tracked=true;
            if(next.mode==MatchTimingMode::provisional_demo)
                next.native_away_keeper_y=next.session.kickoff_formation->keeper_y[1];
        } else if(p==FieldSessionPhase::kickoff_formation_placed) {
            next.session=prepare_session_kickoff_receiver(input.session,random(),data.receivers);
        } else if(p==FieldSessionPhase::kickoff_receiver_selected) {
            next.session=prepare_session_kickoff_ball(input.session);
            result.events.push_back({{ControlPresentationKind::display,36}});
        } else if(p==FieldSessionPhase::kickoff_ball_placed) {
            auto presentation=observed.presentation;
            if(!presentation && input.mode==MatchTimingMode::provisional_demo)
                presentation=FieldEncounterPresentation{64,0,std::uint8_t{1}};
            if(!presentation)throw std::invalid_argument("Original kickoff display requires observed presentation writes");
            next.session=continue_prepared_session_kickoff(apply_field_encounter_presentation(input.session,*presentation));
        } else if(p==FieldSessionPhase::kickoff_control_pending) {
            // E233 invokes scripts before its numeric handoff. In strict
            // mode the unmodeled scheduler's post-8024 writes are explicit.
            if(input.mode==MatchTimingMode::original_backed &&
                (!observed.presentation || observed.presentation->motion))
                throw std::invalid_argument("Original kickoff control requires observed post-script motion0");
            auto prepared=prepare_session_control(input.session);next.session=std::move(prepared.state);
            for(const auto& request:prepared.presentation)result.events.push_back({request});
        } else throw std::invalid_argument("Unsupported saved kickoff boundary");
        next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);
        validate_match_runtime(next);result.state=std::move(next);return result;
    }catch(const std::invalid_argument& error){result.unsupported=UnsupportedCapability::initialization;result.diagnostic=error.what();return result;}
}
MatchStepResult step_classic_period_runtime(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
    MatchStepResult result{input};
    if(event.sequence<=input.last_sequence){result.unsupported=UnsupportedCapability::input_sequence;return result;}
    if(!content.data){result.unsupported=UnsupportedCapability::content;return result;}
    const auto phase=input.session.phase;
    const bool display=is_classic_period_end_phase(phase);
    if(event.kind!=(display?MatchInputKind::tick:MatchInputKind::presentation_complete)) {
        result.unsupported=UnsupportedCapability::presentation;return result;
    }
    const bool needs_context=!display && phase!=FieldSessionPhase::observed_period_display;
    if(needs_context && !input.session.lifecycle && !content.period_transition) {
        result.unsupported=UnsupportedCapability::period_transition;return result;
    }
    try {
        if(input.session.lifecycle) {
            if(event.action!=MatchAction::none || event.target || event.held || event.pressed)
                throw std::invalid_argument("Period acknowledgement requires neutral intent");
            if((input.mode!=MatchTimingMode::original_backed && input.mode!=MatchTimingMode::provisional_demo) ||
                (input.mode==MatchTimingMode::original_backed && input.demo_rng) ||
                (input.mode==MatchTimingMode::provisional_demo && (!input.demo_rng || input.random_values_known)))
                throw std::invalid_argument("Invalid period timing provenance");
            validate_match_runtime(input);
        }
        auto observed=content.period_observation.value_or(ClassicLifecyclePeriodObservation{});
        if(input.session.lifecycle && input.mode==MatchTimingMode::provisional_demo &&
            phase==FieldSessionPhase::observed_interval_restart && !observed.kickoff_display_travel &&
            (!content.period_transition || !content.period_transition->kickoff_display_travel)) {
            // The native interval panel pauses movement. This zero-travel
            // policy is explicitly demo timing, never an original observation.
            observed.kickoff_display_travel=std::uint16_t{0};
        }
        if(input.session.lifecycle && input.mode==MatchTimingMode::provisional_demo &&
            phase==FieldSessionPhase::observed_interval_restart && !observed.kickoff_field_task_held1c &&
            (!content.period_transition || !content.period_transition->kickoff_field_task_held1c)) {
            // Native paused-panel policy only; original callbacks supply1C.
            observed.kickoff_field_task_held1c=std::uint8_t{0};
        }
        const auto context=input.session.lifecycle && needs_context?
            make_saved_classic_period_input(input.session,observed,content.period_transition):
            content.period_transition.value_or(ClassicPeriodSessionInput{});
        auto transitioned=transition_classic_period_session(input.session,
            display?ClassicPeriodEvent::tick:ClassicPeriodEvent::presentation_complete,context,
            content.data->field_players,content.data->goalkeepers,content.data->world_step?&*content.data->world_step:nullptr);
        auto next=input;next.session=std::move(transitioned.state);next.last_sequence=event.sequence;
        if(next.session.phase==FieldSessionPhase::observed_interval_restart) {
            // Actual CF32 clears0634/0636. A bare kickoff never owns this
            // low-byte write; context-absent historical saves stay unchanged.
            if(input.session.lifecycle)next.ball_fraction=MatchBallFraction{0,0};else next.ball_fraction.reset();
            next.pass_stage=MatchPassStage::none;next.pass_target.reset();
            next.pass_trajectory.reset();next.pass_cell.reset();next.defense_menu.reset();next.target_chooser.reset();
            next.flight_defenders.clear();next.processed_flight_defenders.clear();
            if(!input.session.lifecycle)next.retained_defense_action.reset();
            next.keeper_outlet_recipient.reset();next.action5_projection.reset();
            // Actual8170/8178 occurs after the first-half interval menu,
            // before8017 restarts the match. UnknownE4 stays unknown.
            if(input.session.lifecycle && input.session.lifecycle->dispatch &&
                input.session.lifecycle->dispatch->finished_period27==static_cast<std::uint8_t>(ClassicMatchPeriod::first_half) &&
                next.random_memory.known[0xe4]) {
                next.random_memory.bytes[0xe4]=std::max(next.random_memory.bytes[0xe4],context.original.stage);
            }
        }
        if(input.session.lifecycle && phase==FieldSessionPhase::observed_interval_restart &&
            next.session.phase==FieldSessionPhase::goal_kickoff_pending) {
            // The actual kickoff status setup has overwritten keeper+7.
            next.home_keeper_y.reset();next.home_keeper_y_tracked=false;
            next.native_away_keeper_y.reset();
        }
        for(const auto& presentation:transitioned.presentation)result.events.push_back({presentation});
        result.period_resolution=std::move(transitioned.resolution);
        project_field_random_memory(next.session.current.field,next.random_memory);
        if(next.session.lifecycle)validate_match_runtime(next);
        result.state=std::move(next);return result;
    }catch(const std::invalid_argument& error) {
        result.unsupported=UnsupportedCapability::period_transition;result.diagnostic=error.what();return result;
    }
}
}
