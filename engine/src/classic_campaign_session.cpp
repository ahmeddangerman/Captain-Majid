#include "captain/classic_campaign_session.hpp"
#include "captain/phase_session.hpp"
#include "captain/classic_result.hpp"
#include "captain/classic_penalty_round.hpp"
#include <stdexcept>

namespace captain {
namespace {
[[noreturn]] void invalid(const char* message){throw std::invalid_argument(message);}
}
void validate_session_campaign(const PhaseSessionState& state) {
    if(!state.campaign)return;
    const auto& context=*state.campaign;
    if(!context.reserves && !context.misugi44d && !context.last_result)
        invalid("Campaign context has no observed or historical values");
    // Inactive reserve records are physical bytes. Validate their domains
    // when a later roster/profile operation actually consumes them.
    if(!context.last_result)return;
    const auto& result=*context.last_result;using Stage=ClassicCompletedMatchStage;
    const bool win=result.route==ClassicResultRoute::home_win_scene;
    const bool loss=result.route==ClassicResultRoute::loss_scene;
    const bool draw=result.route==ClassicResultRoute::replay_after_draw || result.route==ClassicResultRoute::advance_after_draw;
    if(result.stage>Stage::ending || result.finished_stage26>=34 ||
        (result.finished_period27!=1 && result.finished_period27!=3 && result.finished_period27!=4) ||
        (!win && !loss && !draw) || result.changed_types.size()>21 ||
        (result.resumed_stage26 && *result.resumed_stage26>=34))
        invalid("Invalid completed Classic match record");
    if((win && result.goals[0]<=result.goals[1]) ||
        (loss && result.goals[0]>result.goals[1]) ||
        (draw && (result.goals[0]!=result.goals[1] || result.finished_period27==4)))
        invalid("Completed result route contradicts the original final goal bytes");
    // Some original regulation draws enter a loss scene. The pending
    // record is reconciled with its consumed dispatcher below.
    if((result.route==ClassicResultRoute::advance_after_draw && result.finished_stage26!=32) ||
        (result.route==ClassicResultRoute::replay_after_draw && result.finished_stage26==32))
        invalid("Completed draw route contradicts the consumed stage decision");
    if(bool(result.penalties)!=(result.finished_period27==4))
        invalid("Original penalty result requires its exact raw shootout facts");
    if(result.penalties) {
        const auto& pk=*result.penalties;
        const auto old_counter=static_cast<std::uint8_t>(pk.counter616-1u);
        const auto side=static_cast<std::uint8_t>(pk.first_side619^((old_counter&1u)?11u:0u));
        if((pk.first_side619!=0 && pk.first_side619!=11) || pk.regulation_goals[0]!=pk.regulation_goals[1] ||
            pk.pair617!=(old_counter>>1u) ||
            merge_classic_penalty_scores(pk.regulation_goals,pk.goals610)!=result.goals ||
            advance_classic_penalty_round({old_counter,side,pk.goals610}).continues)
            invalid("Completed penalty summary contradicts original counter/score facts");
    }
    if(result.stage==Stage::summary) {
        if(result.resumed_stage26 || result.awarded_base || !result.changed_types.empty() ||
            state.phase!=FieldSessionPhase::match_result_pending || !state.lifecycle ||
            state.lifecycle->period27!=std::optional<std::uint8_t>{result.finished_period27} || !state.score ||
            result.goals!=std::array<std::uint8_t,2>{state.score->left_goals,state.score->right_goals} || !state.experience)
            invalid("Pending result summary is outside its unchanged result owner");
        const auto expected_stage=static_cast<std::uint8_t>(result.finished_stage26+
            (result.route==ClassicResultRoute::advance_after_draw?1u:0u));
        if(state.experience->opponent_stage!=expected_stage)
            invalid("Pending result source contradicts the current campaign stage");
        if(result.penalties) {
            if(!state.original_penalty || state.original_penalty->stage!=ClassicOriginalPenaltyStage::complete)
                invalid("Pending penalty summary has no completed shootout owner");
            const auto& pk=*result.penalties;const auto& live=*state.original_penalty;
            if(pk.regulation_goals!=live.regulation_goals || pk.goals610!=live.goals610 ||
                pk.counter616!=state.area_defender_cursor || !state.control || pk.pair617!=state.control->last_carrier_cell ||
                live.first_side619!=std::optional<std::uint8_t>{pk.first_side619})
                invalid("Pending penalty summary disagrees with retained physical facts");
        } else {
            if(state.original_penalty || !state.lifecycle->dispatch)
                invalid("Pending period summary has no consumed dispatcher source");
            const auto& source=*state.lifecycle->dispatch;
            const auto decision=resolve_original_classic_period_end(static_cast<ClassicMatchPeriod>(source.finished_period27),
                *state.score,{source.stage26,source.opponent2b,source.opening44f,{}});
            if(source.finished_period27!=result.finished_period27 || source.stage26!=result.finished_stage26 ||
                source.goals!=result.goals || decision.action!=ClassicPeriodActionKind::finish_match || decision.result_route!=result.route)
                invalid("Pending result summary contradicts the original dispatcher decision");
        }
    } else {
        if((result.stage==Stage::continued)!=bool(result.resumed_stage26) ||
            bool(result.awarded_base)!=(win || loss) ||
            (result.stage==Stage::ending && (!win || !result.changed_types.empty())))
            invalid("Applied result record has inconsistent continuation facts");
        if(result.stage==Stage::ending && (state.phase!=FieldSessionPhase::match_result_pending || !state.lifecycle ||
            state.lifecycle->stage!=ClassicMatchLifecycleStage::ending || state.lifecycle->period27!=std::optional<std::uint8_t>{std::uint8_t{5}} ||
            !state.experience || state.experience->opponent_stage!=result.finished_stage26))
            invalid("Ending result is outside its retained-stage ending owner");
    }
}
void validate_classic_ending_session(const PhaseSessionState& state) {
    if(!state.lifecycle || state.lifecycle->stage!=ClassicMatchLifecycleStage::ending ||
        state.phase!=FieldSessionPhase::match_result_pending || !state.campaign || !state.campaign->last_result ||
        state.campaign->last_result->stage!=ClassicCompletedMatchStage::ending || state.original_penalty ||
        !state.experience || !state.score || !state.action || !state.recovery || !state.control || !state.scheduling)
        invalid("Classic ending requires its committed result and retained physical owners");
    const auto& field=state.current.field;const auto& clock=state.current.clock;
    if((field.side!=0 && field.side!=11) || field.ball_owner>21 || clock.remaining || clock.script_flags || clock.ball_mode ||
        state.campaign->last_result->goals!=std::array<std::uint8_t,2>{state.score->left_goals,state.score->right_goals})
        invalid("Classic ending contradicts its unchanged final score or stopped clock");
    validate_experience_state(*state.experience);
    // Ending does not run the next-fixture clear. Counter/action aliases are
    // inactive history, not an area-defender cursor or a current keeper menu.
}
}
