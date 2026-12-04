#include "captain/classic_penalty_launch.hpp"
#include "captain/classic_original_penalty_session.hpp"
#include "captain/classic_result.hpp"
#include <stdexcept>

namespace captain {
PhaseSessionState prepare_saved_classic_penalty_launch(
    const PhaseSessionState& input,const FieldEncounterPresentation& after_intro) {
    if(input.phase!=FieldSessionPhase::penalty_shootout_pending || input.original_penalty ||
       !input.lifecycle || input.lifecycle->stage!=ClassicMatchLifecycleStage::penalties ||
       input.lifecycle->period27!=std::optional<std::uint8_t>{std::uint8_t{4}} ||
       !input.lifecycle->dispatch || !input.score || !input.experience || !input.action ||
       !input.recovery || !input.scheduling)
        throw std::invalid_argument("Saved PK launch needs its consumed period source and retained physical owners");
    validate_phase_session(input);
    const auto& source=*input.lifecycle->dispatch;
    const auto decision=resolve_original_classic_period_end(
        static_cast<ClassicMatchPeriod>(source.finished_period27),
        MatchScoreContext{source.goals[0],source.goals[1],0},
        ClassicOriginalPeriodContext{source.stage26,source.opponent2b,source.opening44f,{}});
    if(decision.action!=ClassicPeriodActionKind::start_penalty_shootout)
        throw std::invalid_argument("Saved PK launch source does not select the original shootout");
    if(after_intro.effect_random_first || after_intro.result_effect_random_first)
        throw std::invalid_argument("PK launch intro has no declared VM effect-call operation");

    // CF1F owns003B..00DF and0468..06FE. A fresh value retires logical
    // adapters; only represented physical bytes outside those ranges survive.
    // In particular, this operation does not run CF4F's player/status clear.
    PhaseSessionState state{};state.phase=FieldSessionPhase::penalty_shootout_pending;
    state.current=input.current;
    state.current.field=reset_classic_interval_field_scratch(input.current.field);
    state.current.clock={};
    state.experience=input.experience;state.experience->totals[10]=0;
    state.recovery=input.recovery;state.recovery->x_jitter_control=0;
    state.control=ControlContext{};
    state.scheduling=input.scheduling;
    state.scheduling->field_cycle=0;state.scheduling->energy_cycle=0;
    state.scheduling->selected_ids.fill(0);
    state.action=input.action;state.action->menu_route=0;state.action->cursor=0;
    state.action->flash_counter=0;state.action->auxiliary=0;state.action->power=0;
    state.human_defense_choices=HumanDefenseChoices{};
    state.keeper_menu_action=input.keeper_menu_action;
    state.score=input.score;state.score->kickoff=0;
    state.area_defender_cursor=0;state.area_sequence_result=0;state.saved_ball_flight_flag=0;
    state.lifecycle=input.lifecycle;state.campaign=input.campaign;
    state.special_move_context=input.special_move_context.value_or(SpecialMoveSessionContext{});
    state.special_move_context->retained_area_counter61a.reset();
    state.special_move_context->cursor622=std::uint8_t{0};
    state.special_move_context->menu.reset();
    //32/33 is not cleared by CF1F, but the intervening intro UI reuses it.
    state.special_move_context->prepared_strength32.reset();

    ClassicOriginalPenaltyEntry entry{};
    entry.actual_goals610=std::array<std::uint8_t,2>{0,0};
    entry.cursor624=std::uint8_t{0};entry.first_side619=std::uint8_t{0};
    entry.retained_distance62b=std::uint8_t{0};
    //430 and431..43A lie outside the clear and have no retained owner here.
    // Their absence/mask0 does not claim a RAM write or observed zero.
    state=begin_classic_original_penalty_session(state,entry);
    state.control->facing=after_intro.facing;
    state.control->motion_requested=after_intro.motion;
    if(after_intro.display_flags)
        state.experience->totals[10]=static_cast<std::uint16_t>(unsigned(*after_intro.display_flags)<<8u);
    validate_phase_session(state);return state;
}
}
