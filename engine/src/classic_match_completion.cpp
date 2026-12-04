#include "captain/classic_match_completion.hpp"
#include "captain/classic_campaign_cleanup.hpp"
#include "captain/classic_result.hpp"
#include <stdexcept>

namespace captain {
namespace {
[[noreturn]] void invalid(const char* message) {throw std::invalid_argument(message);}
std::optional<std::uint16_t> raw32_stamina(const PhaseSessionState& state) {
    if(!state.campaign || !state.campaign->reserves)
        invalid("Campaign2 cleanup needs all ten captured reserve records");
    unsigned matches=0;std::optional<std::uint16_t> stamina;
    const auto inspect=[&](const FieldPlayerState& player) {
        if(player.type==32){++matches;stamina=player.stamina;}
    };
    for(unsigned id=0;id<=10;++id)inspect(state.current.field.roster[id]);
    for(const auto& player:*state.campaign->reserves)inspect(player);
    if(matches!=1)invalid("Campaign2 cleanup requires one actual raw32 record in its known21-slot domain");
    return stamina;
}
}
PhaseSessionState prepare_classic_original_match_summary(const PhaseSessionState& state) {
    validate_phase_session(state);
    if(state.phase!=FieldSessionPhase::match_result_pending || !state.lifecycle || !state.lifecycle->period27 ||
       !state.score || !state.experience)
        invalid("Original match summary needs its actual completed match owners");
    const auto period=*state.lifecycle->period27;
    if(period!=1 && period!=3 && period!=4)invalid("Original match summary has no finished1/3/4 period");
    if(state.campaign && state.campaign->last_result &&
       state.campaign->last_result->stage!=ClassicCompletedMatchStage::continued)
        invalid("Original match summary is already pending or ending");
    ClassicCompletedMatchRecord record{};record.finished_period27=period;
    record.goals={state.score->left_goals,state.score->right_goals};
    if(state.original_penalty) {
        const auto& pk=*state.original_penalty;
        if(period!=4 || pk.stage!=ClassicOriginalPenaltyStage::complete || !pk.first_side619 || !state.control)
            invalid("Original penalty summary needs its completed physical shootout facts");
        record.finished_stage26=state.experience->opponent_stage;
        record.route=record.goals[0]>record.goals[1]?ClassicResultRoute::home_win_scene:ClassicResultRoute::loss_scene;
        record.penalties=ClassicOriginalPenaltySummary{pk.regulation_goals,pk.goals610,state.area_defender_cursor,
            state.control->last_carrier_cell,*pk.first_side619};
    } else {
        if(period==4 || !state.lifecycle->dispatch)invalid("Original period result has no consumed dispatcher source");
        const auto& source=*state.lifecycle->dispatch;
        if(source.finished_period27!=period)invalid("Finished period no longer matches its consumed dispatcher source");
        const auto decision=resolve_original_classic_period_end(static_cast<ClassicMatchPeriod>(source.finished_period27),
            MatchScoreContext{source.goals[0],source.goals[1],state.score->kickoff},
            {source.stage26,source.opponent2b,source.opening44f,{}});
        if(decision.action!=ClassicPeriodActionKind::finish_match || !decision.result_route)
            invalid("Original period source still requires another period or shootout");
        record.finished_stage26=source.stage26;record.route=*decision.result_route;
    }
    auto out=state;if(!out.campaign)out.campaign=ClassicCampaignSessionContext{};
    out.campaign->last_result=record;validate_phase_session(out);return out;
}

ClassicOriginalMatchRewards resolve_classic_original_match_rewards(
    const PhaseSessionState& state,const ClassicOriginalResultRoutes& routes,const ExperienceContent& content,
    const ClassicOriginalCampaignRemapContent& remap) {
    validate_phase_session(state);
    if(state.phase!=FieldSessionPhase::match_result_pending || !state.campaign || !state.campaign->last_result ||
       state.campaign->last_result->stage!=ClassicCompletedMatchStage::summary || !state.experience)
        invalid("Original match rewards require a canonical pending summary");
    const auto& record=*state.campaign->last_result;
    ClassicOriginalMatchRewards out{};out.plan=resolve_classic_original_result_plan(record.finished_stage26,record.route,routes);
    if(out.plan.stage26_written && *out.plan.stage26_written>=content.stage_bases.size())
        invalid("Original result would advance beyond the available stage provider");
    out.experience=*state.experience;out.misugi44d=state.campaign->misugi44d;
    if(out.plan.award) {
        auto old_stage=*state.experience;old_stage.opponent_stage=record.finished_stage26;
        out.experience=award_classic_original_campaign_experience(old_stage,*out.plan.award,content);
        out.experience.opponent_stage=state.experience->opponent_stage;
        out.awarded_base=static_cast<std::uint16_t>(content.stage_bases[record.finished_stage26]>>
            (*out.plan.award==ClassicOriginalCampaignResult::loss?2u:0u));
    }
    // The original award helper exposes all eleven physical words. The
    // persistent reward proposal owns only454..467, not graphics/UI scratch.
    out.experience.totals[10]=state.experience->totals[10];
    if(out.plan.run_c578) {
        const auto stamina=state.experience->campaign==2?raw32_stamina(state):std::optional<std::uint16_t>{};
        out.misugi44d=resolve_classic_campaign_cleanup_flag(state.experience->campaign,state.campaign->misugi44d,stamina);
    }
    if(out.plan.stage26_written)out.experience.opponent_stage=*out.plan.stage26_written;
    if(out.plan.run_b050)out.experience.totals=remap_classic_original_campaign_experience(
        out.experience.totals,out.experience.opponent_stage,remap);
    validate_experience_state(out.experience);return out;
}
}
