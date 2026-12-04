#include "captain/classic_match_completion.hpp"
#include "captain/defender_selection.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
using ResultStage=ClassicCompletedMatchStage;
void require(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
template<class F> void rejects(F run) {
    bool rejected=false;try{run();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Invalid completed-match operation was accepted");
}
std::string bytes(const PhaseSessionState& state) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,state);return out.str();
}
PhaseSessionState roundtrip(const PhaseSessionState& state) {
    const auto raw=bytes(state);std::istringstream in(raw,std::ios::binary);const auto decoded=load_phase_session(in);
    require(bytes(decoded)==raw,"Completed match changed through standalone codec");
    MatchRuntimeState runtime{};runtime.session=decoded;runtime.ball_fraction=MatchBallFraction{17,211};
    if(decoded.keeper_menu_action)runtime.retained_defense_action=decoded.keeper_menu_action;
    const MatchContentIdentity identity{{31}};std::ostringstream saved(std::ios::binary);write_match_save(saved,runtime,identity);
    std::istringstream input(saved.str(),std::ios::binary);const auto restored=load_match_save(input,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
    require(saved.str()==again.str() && bytes(restored.session)==raw && restored.ball_fraction &&
        restored.ball_fraction->x==17 && restored.ball_fraction->y==211,"Completed match changed through outer codec");
    return restored.session;
}
PhaseSessionState base() {
    PhaseSessionState state{};state.phase=FieldSessionPhase::period_end;auto& field=state.current.field;
    field.side=0;field.ball_owner=1;field.ball_x=108;field.ball_y=120;field.ball_cell=field_cell_at(field.ball_x,field.ball_y);
    for(auto& player:field.roster)player={4,7,400};
    state.score=MatchScoreContext{3,1,199};state.experience=ExperienceState{};
    for(unsigned i=0;i<10;++i)state.experience->totals[i]=static_cast<std::uint16_t>(100+10*i);
    state.experience->totals[10]=0x00a5;
    state.action=ActionContext{};state.recovery=RecoveryContext{};state.control=ControlContext{};state.scheduling=SchedulingContext{};
    return state;
}
PhaseSessionState source(std::uint8_t stage=0,std::uint8_t period=1,std::uint8_t home=3,std::uint8_t away=1,
    std::optional<std::uint8_t> current_stage={}) {
    auto state=base();state.phase=FieldSessionPhase::match_result_pending;
    state.score=MatchScoreContext{home,away,199};state.experience->opponent_stage=current_stage.value_or(stage);
    state.lifecycle=ClassicMatchLifecycleContext{};auto& life=*state.lifecycle;
    life.stage=ClassicMatchLifecycleStage::result_pending;life.period27=period;life.opening44f=std::uint8_t{0};
    life.opponent2b=static_cast<std::uint8_t>(stage+3u);
    life.dispatch=ClassicPeriodDispatchContext{period,stage,*life.opponent2b,0,{home,away}};
    validate_phase_session(state);return state;
}
ClassicOriginalResultRoutes routes() {
    ClassicOriginalResultRoutes content{};
    for(unsigned i=0;i<34;++i)content.loss_destination[i]=static_cast<std::uint8_t>(i);
    return content;
}
ExperienceContent experience_content() {
    ExperienceContent content{};content.stage_bases.fill(800);content.stage_bases[5]=200;
    content.stage_bases[6]=999;content.stage_bases[22]=400;content.stage_bases[32]=600;return content;
}
ClassicOriginalCampaignRemapContent remap_content() {
    ClassicOriginalCampaignRemapContent content{};
    content.source_slots[0]={9,0,8,1,7,2,6,3,5,4};
    content.source_slots[1].fill(0);content.source_slots[2].fill(9);return content;
}
void non_penalty_summary_uses_consumed_source_and_preserves_opaque629() {
    auto state=source(16);const auto before=bytes(state);const auto prepared=prepare_classic_original_match_summary(state);
    require(prepared.campaign && prepared.campaign->last_result,"Summary was not inserted");
    const auto& record=*prepared.campaign->last_result;
    require(record.stage==ResultStage::summary && record.finished_stage26==16 && record.finished_period27==1 &&
        record.route==ClassicResultRoute::home_win_scene && record.goals==std::array<std::uint8_t,2>{3,1} &&
        !record.penalties && !record.resumed_stage26 && !record.awarded_base && record.changed_types.empty(),
        "Summary invented rewards or lost its immutable completed source");
    require(prepared.score->kickoff==199 && prepared.experience->totals==state.experience->totals && bytes(state)==before,
        "Preparing summary mutated source goals, XP or opaque629");
    const auto restored=roundtrip(prepared);require(restored.campaign->last_result->finished_stage26==16,
        "Decoded summary lost its source stage");
}
void stage22_draw_keeps_owning_loss_route_and_quarter_award() {
    const auto state=prepare_classic_original_match_summary(source(22,1,2,2));
    require(state.campaign->last_result->route==ClassicResultRoute::loss_scene,"Stage22 draw was reclassified from goals alone");
    auto content=routes();content.loss_destination[22]=6;auto remap=remap_content();remap.source_slots[0].fill(255);
    const auto reward=resolve_classic_original_match_rewards(roundtrip(state),content,experience_content(),remap);
    require(reward.plan.award==ClassicOriginalCampaignResult::loss && reward.awarded_base==100 &&
        reward.experience.opponent_stage==6 && reward.experience.campaign==0 && !reward.plan.run_b050,
        "Loss omitted quarter award or consumed an unused remap row");
    for(unsigned i=0;i<10;++i)require(reward.experience.totals[i]==state.experience->totals[i]+100u,"Loss XP amount differs");
    require(reward.experience.totals[10]==0x00a5,"Loss awarded the inactive display scratchword");
}
void draw32_already_committed33_does_not_repeat_rewards_or_stage_write() {
    auto source_state=source(32,3,2,2,std::uint8_t{33});source_state.experience->campaign=2;
    const auto state=roundtrip(prepare_classic_original_match_summary(source_state));
    require(state.campaign->last_result->finished_stage26==32 &&
        state.campaign->last_result->route==ClassicResultRoute::advance_after_draw,"Draw summary forgot its old32 source");
    auto unused=routes();unused.loss_destination.fill(255);auto remap=remap_content();for(auto& row:remap.source_slots)row.fill(255);
    const auto reward=resolve_classic_original_match_rewards(state,unused,experience_content(),remap);
    require(!reward.plan.award && !reward.awarded_base && !reward.plan.stage26_written && !reward.plan.run_c578 &&
        !reward.plan.run_b050 && reward.experience.opponent_stage==33 && reward.experience.campaign==2 &&
        reward.experience.totals==state.experience->totals && !reward.misugi44d,
        "Draw consumed unneeded campaign2 observations or advanced/awarded twice");
}
PhaseSessionState penalty_source() {
    auto state=base();state.phase=FieldSessionPhase::match_result_pending;
    state.lifecycle=ClassicMatchLifecycleContext{};state.lifecycle->period27=std::uint8_t{4};
    state.lifecycle->opening44f=std::uint8_t{0};state.lifecycle->opponent2b=std::uint8_t{3};
    state.lifecycle->dispatch=ClassicPeriodDispatchContext{3,0,3,0,{255,255}};
    state.lifecycle->stage=ClassicMatchLifecycleStage::penalties;state.score=MatchScoreContext{0,255,199};
    state.original_penalty=ClassicOriginalPenaltyContext{};auto& pk=*state.original_penalty;
    pk.stage=ClassicOriginalPenaltyStage::complete;pk.regulation_goals={255,255};pk.goals610={1,0};
    pk.order431={1,2,3,4,5,6,7,8,9,10};pk.order_known_mask=1023;pk.count430=std::uint8_t{0};
    pk.cursor624=std::uint8_t{0};pk.first_side619=std::uint8_t{0};pk.retained_distance62b=std::uint8_t{3};
    state.area_defender_cursor=10;state.control->last_carrier_cell=4;state.area_sequence_result=1;
    state.current.field.side=11;state.current.field.ball_owner=17;state.action->menu_route=5;state.action->action=7;
    state.keeper_menu_action=std::uint8_t{7};state.special_move_context=SpecialMoveSessionContext{};
    auto& special=*state.special_move_context;special.move_cost43f=std::uint16_t{40};special.prepared_strength32=std::uint16_t{192};
    special.defense_effect445=std::uint8_t{0};special.defense_subtype43e=std::uint8_t{0};
    validate_phase_session(state);return state;
}
void penalty_summary_uses_merged_byte_scores_and_exact_raw_facts() {
    const auto state=penalty_source();const auto before=bytes(state);const auto prepared=roundtrip(prepare_classic_original_match_summary(state));
    const auto& record=*prepared.campaign->last_result;
    require(record.finished_period27==4 && record.route==ClassicResultRoute::loss_scene &&
        record.goals==std::array<std::uint8_t,2>{0,255} && record.penalties &&
        record.penalties->regulation_goals==std::array<std::uint8_t,2>{255,255} &&
        record.penalties->goals610==std::array<std::uint8_t,2>{1,0} && record.penalties->counter616==10 &&
        record.penalties->pair617==4 && record.penalties->first_side619==0 && bytes(state)==before,
        "Summary used raw tally winner, invented taken counts, or lost wrapped merged goals");
}
void win_rewards_old_stage_remap_saved_image_and_preserve_slot10() {
    const auto state=roundtrip(prepare_classic_original_match_summary(source(5)));const auto before=bytes(state);
    const auto remap=remap_content();const auto reward=resolve_classic_original_match_rewards(state,routes(),experience_content(),remap);
    require(reward.awarded_base==200 && reward.plan.award==ClassicOriginalCampaignResult::win &&
        reward.plan.run_c578 && reward.plan.run_b050 && reward.plan.mode446_written==5 &&
        reward.experience.opponent_stage==6 && reward.experience.campaign==0,
        "Win used the new-stage award or advanced campaign metadata before A855");
    for(unsigned i=0;i<10;++i)require(reward.experience.totals[i]==state.experience->totals[remap.source_slots[0][i]]+200u,
        "Win remap did not use the awarded saved ten-word image");
    require(reward.experience.totals[10]==0x00a5 && !reward.misugi44d && bytes(state)==before,
        "Rewards mutated source roster/state or awarded scratchword10");
}
void campaign_two_cleanup_uses_exact_single_known_main_or_reserve32() {
    auto state=source(16);state.experience->campaign=2;state.campaign=ClassicCampaignSessionContext{};
    state.campaign->misugi44d=std::uint8_t{0};state.campaign->reserves=std::array<FieldPlayerState,10>{};
    for(auto& player:*state.campaign->reserves)player={4,200,600};state.campaign->reserves->at(7)={32,200,99};
    auto pending=roundtrip(prepare_classic_original_match_summary(state));const auto before=bytes(pending);
    auto reward=resolve_classic_original_match_rewards(pending,routes(),experience_content(),remap_content());
    require(reward.misugi44d==1 && reward.experience.campaign==2 && bytes(pending)==before,
        "Campaign2 cleanup invented a raw32 record or mutated its stamina");
    pending.campaign->reserves->at(7).type=4;pending.current.field.roster[6]={32,7,32768};
    reward=resolve_classic_original_match_rewards(pending,routes(),experience_content(),remap_content());
    require(reward.misugi44d==0,"Main raw32 cleanup ignored wrapped signed subtraction");
    pending.campaign->misugi44d=std::uint8_t{255};
    require(resolve_classic_original_match_rewards(pending,routes(),experience_content(),remap_content()).misugi44d==0,
        "Nonzero cleanup flag did not produce its owning zero store");
}
void summary_rejects_missing_source_duplicates_and_ending_but_replaces_continued_history() {
    auto state=source();const auto prepared=prepare_classic_original_match_summary(state);const auto before=bytes(prepared);
    rejects([&]{(void)prepare_classic_original_match_summary(prepared);});require(bytes(prepared)==before,"Duplicate summary changed state");
    state.lifecycle->dispatch.reset();validate_phase_session(state);rejects([&]{(void)prepare_classic_original_match_summary(state);});
    state=source();state.campaign=ClassicCampaignSessionContext{};state.campaign->last_result=ClassicCompletedMatchRecord{};
    auto& old=*state.campaign->last_result;old.stage=ResultStage::continued;old.goals={0,1};old.route=ClassicResultRoute::loss_scene;
    old.resumed_stage26=std::uint8_t{0};old.awarded_base=std::uint16_t{50};validate_phase_session(state);
    const auto fresh=prepare_classic_original_match_summary(state);
    require(fresh.campaign->last_result->stage==ResultStage::summary && fresh.campaign->last_result->goals==std::array<std::uint8_t,2>{3,1},
        "New match end could not replace already continued historical summary");
    state=source(32);state.lifecycle->stage=ClassicMatchLifecycleStage::ending;state.lifecycle->period27=std::uint8_t{5};
    state.campaign=ClassicCampaignSessionContext{};state.campaign->last_result=ClassicCompletedMatchRecord{};
    auto& ending=*state.campaign->last_result;ending.stage=ResultStage::ending;ending.finished_stage26=32;
    ending.goals={3,1};ending.awarded_base=std::uint16_t{600};validate_phase_session(state);
    rejects([&]{(void)prepare_classic_original_match_summary(state);});
}
void rewards_reject_unproved_cleanup_and_unavailable_stage_without_mutation() {
    auto state=roundtrip(prepare_classic_original_match_summary(source(16)));state.experience->campaign=2;
    const auto no_roster=bytes(state);rejects([&]{(void)resolve_classic_original_match_rewards(state,routes(),experience_content(),remap_content());});
    require(bytes(state)==no_roster,"Missing cleanup observations changed state");
    state.campaign->misugi44d=std::uint8_t{0};state.campaign->reserves=std::array<FieldPlayerState,10>{};
    for(auto& player:*state.campaign->reserves)player={4,7,600};
    rejects([&]{(void)resolve_classic_original_match_rewards(state,routes(),experience_content(),remap_content());});
    state.current.field.roster[1].type=32;state.campaign->reserves->at(1).type=32;const auto duplicate=bytes(state);
    rejects([&]{(void)resolve_classic_original_match_rewards(state,routes(),experience_content(),remap_content());});
    require(bytes(state)==duplicate,"Duplicate raw32 rejection mutated physical records");
    state=roundtrip(prepare_classic_original_match_summary(source(33)));const auto unavailable=bytes(state);
    rejects([&]{(void)resolve_classic_original_match_rewards(state,routes(),experience_content(),remap_content());});
    require(bytes(state)==unavailable,"Unexportable stage34 partially committed rewards");
}
void ending_awards_old_stage_without_cleanup_or_fixture_transition() {
    auto state=source(32);state.experience->campaign=2;const auto prepared=roundtrip(prepare_classic_original_match_summary(state));
    auto content=routes();content.win_event[32]=7;const auto reward=resolve_classic_original_match_rewards(
        prepared,content,experience_content(),remap_content());
    require(reward.plan.ending && reward.awarded_base==600 && reward.experience.opponent_stage==32 &&
        reward.experience.campaign==2 && !reward.plan.run_c578 && !reward.plan.run_b050 &&
        !reward.plan.stage26_written && !reward.misugi44d && reward.experience.totals[10]==0x00a5,
        "Ending consumed unknown cleanup data or constructed another fixture");
    for(unsigned i=0;i<10;++i)require(reward.experience.totals[i]==prepared.experience->totals[i]+600u,"Ending omitted old-stage win award");
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]={
        {"summary",non_penalty_summary_uses_consumed_source_and_preserves_opaque629},
        {"draw_loss",stage22_draw_keeps_owning_loss_route_and_quarter_award},
        {"draw_advance",draw32_already_committed33_does_not_repeat_rewards_or_stage_write},
        {"penalty_wrap",penalty_summary_uses_merged_byte_scores_and_exact_raw_facts},
        {"win_rewards",win_rewards_old_stage_remap_saved_image_and_preserve_slot10},
        {"cleanup",campaign_two_cleanup_uses_exact_single_known_main_or_reserve32},
        {"summary_atomic",summary_rejects_missing_source_duplicates_and_ending_but_replaces_continued_history},
        {"rewards_atomic",rewards_reject_unproved_cleanup_and_unavailable_stage_without_mutation},
        {"ending",ending_awards_old_stage_without_cleanup_or_fixture_transition}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& error){++failed;std::cerr<<"FAIL "<<test.first<<": "<<error.what()<<'\n';}
    return failed?1:0;
}
