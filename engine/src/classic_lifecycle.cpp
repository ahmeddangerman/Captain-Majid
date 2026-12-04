#include "captain/classic_lifecycle.hpp"
#include <stdexcept>

namespace captain {
namespace {
using Stage=ClassicMatchLifecycleStage;
[[noreturn]] void invalid(const char* message) {throw std::invalid_argument(message);}
template<class T> std::optional<T> merge(std::optional<T> saved,const std::optional<T>& observed,
    const char* message) {
    if(saved && observed && *saved!=*observed)invalid(message);
    return saved?saved:observed;
}
bool same_goals(const MatchScoreContext& a,const MatchScoreContext& b) {
    return a.left_goals==b.left_goals && a.right_goals==b.right_goals;
}
bool same_resolution(const ClassicPeriodResolution& a,const ClassicPeriodResolution& b) {
    return a.action==b.action && a.next_period==b.next_period && a.next_clock_remaining==b.next_clock_remaining &&
        a.next_kickoff_side==b.next_kickoff_side && a.stamina_recovery_index==b.stamina_recovery_index &&
        a.outcome==b.outcome && a.result_route==b.result_route && a.penalty_first_kicker_side==b.penalty_first_kicker_side;
}
}
ClassicPeriodSessionInput make_saved_classic_period_input(const PhaseSessionState& state,
    const ClassicLifecyclePeriodObservation& observation,const std::optional<ClassicPeriodSessionInput>& legacy) {
    if(legacy && legacy->original.penalty_start_random)
        invalid("Saved period input cannot forecast the later95F5 random sample");
    // An explicitly supplied score may establish the absent score owner.
    // This temporary validation view does not change the caller's state.
    auto checked=state;
    if(!checked.score) {
        if(observation.score)checked.score=observation.score;
        else if(legacy && legacy->captured_score)checked.score=legacy->captured_score;
    }
    validate_session_lifecycle(checked);
    const auto* bound=state.lifecycle && state.lifecycle->dispatch?&*state.lifecycle->dispatch:nullptr;
    std::optional<std::uint8_t> period,stage,opponent,opening;
    if(bound) {
        period=bound->finished_period27;stage=bound->stage26;
        opponent=bound->opponent2b;opening=bound->opening44f;
    } else {
        if(state.lifecycle) {
            period=state.lifecycle->period27;opponent=state.lifecycle->opponent2b;opening=state.lifecycle->opening44f;
        }
        if(state.experience)stage=state.experience->opponent_stage;
        if(state.special_move_context && state.special_move_context->story_stage2b)
            opponent=merge(opponent,state.special_move_context->story_stage2b,
                "Saved period opponent disagrees with the known2B projection");
    }
    if(legacy) {
        const auto value=static_cast<unsigned>(legacy->finished_period);
        if(value>3)invalid("Legacy period observation is outside the timed periods");
        period=merge(period,std::optional<std::uint8_t>{static_cast<std::uint8_t>(value)},
            "Legacy finished period contradicts the saved dispatcher source");
        stage=merge(stage,std::optional<std::uint8_t>{legacy->original.stage},
            "Legacy stage contradicts the saved dispatcher source");
        opponent=merge(opponent,std::optional<std::uint8_t>{legacy->original.opponent_team},
            "Legacy opponent contradicts the saved dispatcher source");
        opening=merge(opening,std::optional<std::uint8_t>{legacy->original.opening_kickoff_side},
            "Legacy opening side contradicts the saved dispatcher source");
    }
    if(!period || !stage || !opponent || !opening)
        invalid("Saved period input requires observed27,26,2B and44F");
    if(*period>3 || *stage>=34 || *opponent<3 || *opponent>36 || (*opening!=0 && *opening!=11))
        invalid("Saved period source is outside its original metadata domain");

    const auto legacy_score=legacy?legacy->captured_score:std::optional<MatchScoreContext>{};
    if(observation.score && legacy_score && !same_goals(*observation.score,*legacy_score))
        invalid("Period score observations contradict each other");
    auto score=observation.score?observation.score:legacy_score?legacy_score:state.score;
    if(!score)invalid("Saved period input requires observed match goals");
    std::optional<MatchScoreContext> source_score=state.score;
    if(bound) {
        source_score=*score;
        source_score->left_goals=bound->goals[0];source_score->right_goals=bound->goals[1];
    }
    if(source_score && ((observation.score && !same_goals(*observation.score,*source_score)) ||
       (legacy_score && !same_goals(*legacy_score,*source_score))))
        invalid("Period score observation contradicts the consumed or current goals");
    // Preserve opaque629 from the chosen observation/current score. Only
    // the two consumed goal bytes come from a historical dispatch snapshot.
    if(bound) {score->left_goals=bound->goals[0];score->right_goals=bound->goals[1];}

    std::optional<std::uint8_t> flags;
    if(state.scheduling)flags=state.scheduling->special_flags;
    if(legacy)flags=merge(flags,legacy->captured_special_flags,
        "Legacy special flags contradict saved044B");
    flags=merge(flags,observation.special_flags,"Observed special flags contradict known044B");
    const auto travel=merge(legacy?legacy->kickoff_display_travel:std::optional<std::uint16_t>{},
        observation.kickoff_display_travel,"Kickoff display travel observations contradict each other");
    const auto held=merge(legacy?legacy->kickoff_field_task_held1c:std::optional<std::uint8_t>{},
        observation.kickoff_field_task_held1c,"Kickoff field-task1C observations contradict each other");

    ClassicPeriodSessionInput out{};
    out.finished_period=static_cast<ClassicMatchPeriod>(*period);
    out.original={*stage,*opponent,*opening,{}};out.captured_score=score;
    out.kickoff_display_travel=travel;out.captured_special_flags=flags;
    out.kickoff_field_task_held1c=held;return out;
}
ClassicPeriodDispatchCommit commit_classic_period_dispatch(const PhaseSessionState& state,
    const ClassicPeriodSessionInput& effective,const ClassicPeriodResolution& decision) {
    if(state.phase!=FieldSessionPhase::observed_period_dispatch ||
       (state.lifecycle && state.lifecycle->dispatch))
        invalid("Classic period dispatch has already been consumed or is outside its owning phase");
    // Treat caller-supplied effective facts as observations and reconcile
    // them against actual saved owners before trusting even a consistent
    // recomputation supplied by that caller.
    const auto source=make_saved_classic_period_input(state,{},effective);
    const auto expected=resolve_original_classic_period_end(source.finished_period,*source.captured_score,source.original);
    if(!same_resolution(decision,expected))invalid("Period decision does not match its original saved source");
    ClassicPeriodDispatchCommit out{};
    if(state.lifecycle)out.lifecycle=*state.lifecycle;
    const auto finished=static_cast<std::uint8_t>(source.finished_period);
    auto& c=out.lifecycle;c.opening44f=source.original.opening_kickoff_side;c.opponent2b=source.original.opponent_team;
    c.dispatch=ClassicPeriodDispatchContext{finished,source.original.stage,source.original.opponent_team,
        source.original.opening_kickoff_side,{source.captured_score->left_goals,source.captured_score->right_goals}};
    switch(expected.action) {
    case ClassicPeriodActionKind::start_next_period:
        c.stage=Stage::interval;c.period27=static_cast<std::uint8_t>(*expected.next_period);break;
    case ClassicPeriodActionKind::start_penalty_shootout:
        c.stage=Stage::penalties;c.period27=std::uint8_t{4};break;
    case ClassicPeriodActionKind::finish_match:
        c.stage=Stage::result_pending;c.period27=finished;
        if(expected.result_route==ClassicResultRoute::advance_after_draw)
            out.stage26_written=static_cast<std::uint8_t>(unsigned(source.original.stage)+1u);
        break;
    }
    return out;
}
ClassicMatchLifecycleContext finish_classic_period_interval(const PhaseSessionState& state) {
    if(state.phase!=FieldSessionPhase::observed_interval_restart || !state.lifecycle ||
       state.lifecycle->stage!=Stage::interval || !state.lifecycle->dispatch)
        invalid("Classic interval finish requires its owning restart and consumed source");
    validate_session_lifecycle(state);
    auto out=*state.lifecycle;
    if(!out.opening44f)out.opening44f=out.dispatch->opening44f;
    if(!out.opponent2b)out.opponent2b=out.dispatch->opponent2b;
    out.dispatch.reset();out.stage=Stage::timed_match;return out;
}
}
