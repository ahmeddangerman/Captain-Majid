#include "captain/classic_penalty_launch.hpp"
#include "captain/classic_original_penalty_session.hpp"
#include "captain/classic_result.hpp"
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
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
template<class F>void rejects(F operation) {
    bool failed=false;try{operation();}catch(const std::invalid_argument&){failed=true;}
    require(failed,"Unproved saved PK launch was accepted");
}
std::string bytes(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
std::string persistent_field(const FieldPhaseState& f) {
    std::ostringstream out;out<<+f.ball_owner<<' '<<+f.random_first<<' '<<+f.random_second;
    for(const auto& team:f.teams)out<<' '<<+team.formation<<' '<<+team.defense_tactic;
    for(const auto& p:f.roster)out<<' '<<+p.type<<' '<<+p.level<<' '<<p.stamina;
    for(const auto& p:f.motion)out<<' '<<p.x<<' '<<p.y<<' '<<+p.target_cell<<' '<<+p.status;
    for(const auto& k:f.keepers)out<<' '<<+k.timer<<' '<<+k.penalty_duration<<' '<<+k.penalty<<' '<<+k.stun;
    return out.str();
}
std::string reserve_image(const ClassicCampaignSessionContext& c) {
    std::ostringstream out;require(bool(c.reserves),"Synthetic source lost known reserves");
    for(const auto& p:*c.reserves)out<<+p.type<<' '<<+p.level<<' '<<p.stamina<<' ';
    return out.str();
}
PhaseSessionState source() {
    PhaseSessionState s{};s.phase=FieldSessionPhase::penalty_shootout_pending;
    s.current.clock={0,14,128,0,0};auto& f=s.current.field;
    f.side=11;f.ball_owner=17;f.ball_x=61;f.ball_y=158;f.ball_cell=117;
    f.elapsed=9;f.movement_region=129;f.random_first=167;f.random_second=99;
    f.teams={{{2,1},{1,2}}};
    for(unsigned id=0;id<f.roster.size();++id)
        f.roster[id]={static_cast<std::uint8_t>(1u+id%30u),static_cast<std::uint8_t>(id+3u),
            static_cast<std::uint16_t>(0x1200u+17u*id)};
    for(unsigned id=0;id<f.motion.size();++id)
        f.motion[id]={static_cast<std::uint16_t>(0x4500u+id),static_cast<std::uint16_t>(0x7800u+3u*id),
            static_cast<std::uint8_t>(11u+id),static_cast<std::uint8_t>(id+1u)};
    f.keepers={{{23,24,25,6},{33,34,35,7}}};
    s.current.shared_recovery_flags=86;s.current.shared_recovery_timer=87;
    s.action=ActionContext{7,2,137,91,9,168,6,0x4567};
    s.recovery=RecoveryContext{5,128,89,2,5,90};
    s.control=ControlContext{17,64,7,37,0x8978,109,16};
    s.scheduling=SchedulingContext{41,42,171,{}};
    s.human_defense_choices=HumanDefenseChoices{};
    s.human_defense_choices->actions={4,3,255,255,0};
    s.human_defense_choices->subtypes={1,2,128,5,6};
    s.area_defender_cursor=4;s.area_sequence_result=3;s.saved_ball_flight_flag=1;
    s.score=MatchScoreContext{2,2,199};s.experience=ExperienceState{};
    for(unsigned i=0;i<10;++i)s.experience->totals[i]=static_cast<std::uint16_t>(101u+1234u*i);
    s.experience->totals[10]=0x00a5;
    s.lifecycle=ClassicMatchLifecycleContext{};auto& life=*s.lifecycle;
    life.stage=ClassicMatchLifecycleStage::penalties;life.period27=std::uint8_t{4};
    life.opening44f=std::uint8_t{11};life.opponent2b=std::uint8_t{3};
    life.dispatch=ClassicPeriodDispatchContext{3,0,3,11,{2,2}};
    s.special_move_context=SpecialMoveSessionContext{};auto& x=*s.special_move_context;
    x.story_stage2b=std::uint8_t{3};x.flags448=std::uint8_t{213};x.cursor622=std::uint8_t{19};
    x.defense_effect445=std::uint8_t{77};x.defense_subtype43e=std::uint8_t{129};
    x.move_cost43f=std::uint16_t{65535};x.prepared_strength32=std::uint16_t{880};
    s.campaign=ClassicCampaignSessionContext{};s.campaign->misugi44d=std::uint8_t{1};
    s.campaign->reserves=std::array<FieldPlayerState,10>{};
    for(unsigned i=0;i<10;++i)s.campaign->reserves->at(i)={static_cast<std::uint8_t>(21u+i),
        static_cast<std::uint8_t>(30u+i),static_cast<std::uint16_t>(0x5600u+i)};
    ClassicCompletedMatchRecord prior{};prior.stage=ClassicCompletedMatchStage::continued;
    prior.finished_stage26=0;prior.finished_period27=1;prior.route=ClassicResultRoute::home_win_scene;
    prior.goals={3,1};prior.resumed_stage26=std::uint8_t{0};prior.awarded_base=std::uint16_t{700};
    prior.changed_types={4,4,7};s.campaign->last_result=prior;
    validate_phase_session(s);return s;
}
PhaseSessionState launch(const PhaseSessionState& s,const FieldEncounterPresentation& p={}) {
    validate_phase_session(s);const auto before=bytes(s);auto out=prepare_saved_classic_penalty_launch(s,p);
    require(bytes(s)==before,"Saved PK launch mutated its input");validate_phase_session(out);return out;
}
void broad_cf1f_clear_establishes_order_entry_without_a_partial_reset() {
    const auto s=source();const auto out=launch(s);const auto& f=out.current.field;
    require(out.phase==FieldSessionPhase::penalty_shootout_pending && out.original_penalty &&
        out.original_penalty->stage==ClassicOriginalPenaltyStage::order_entry,
        "Saved launch did not enter the actual95E1 order boundary");
    require(!f.side && !f.ball_x && !f.ball_y && !f.ball_cell && !f.elapsed && !f.selected_defenders && !f.movement_region,
        "Launch only cleared PK tallies instead of the full CF1F field scratch");
    const auto& clock=out.current.clock;
    require(!clock.remaining && !clock.extra_time && !clock.flags && !clock.script_flags && !clock.ball_mode,
        "CF1F retained an old clock byte");
    require(out.control && !out.control->decision_timer && !out.control->controlled_player &&
        !out.control->last_carrier_cell && !out.control->travel_accumulator && !out.control->display_parameter &&
        !out.control->facing && !out.control->motion_requested,"CF1F retained a control alias");
    require(out.action && !out.action->menu_route && !out.action->cursor && !out.action->flash_counter &&
        !out.action->auxiliary && !out.action->power,"CF1F retained action menu, cursor, flash or power bytes");
    require(out.scheduling && !out.scheduling->field_cycle && !out.scheduling->energy_cycle &&
        out.scheduling->selected_ids==std::array<std::uint8_t,5>{} && out.recovery && !out.recovery->x_jitter_control &&
        !out.area_defender_cursor && !out.area_sequence_result && !out.saved_ball_flight_flag &&
        !out.area_special_cursor && !out.area_special_pressed && out.score && !out.score->kickoff &&
        out.experience && !out.experience->totals[10],"CF1F left scheduling, UI or final XP scratch dirty");
}
void real_clear_writes_known_zeroes_and_does_not_claim_unwritten_order_bytes() {
    const auto out=launch(source());const auto& pk=*out.original_penalty;
    require(pk.goals610==std::array<std::uint8_t,2>{0,0} && pk.retained_distance62b==0 &&
        pk.cursor624==0 && pk.first_side619==0 && !pk.count430 && !pk.order_known_mask &&
        pk.regulation_goals==std::array<std::uint8_t,2>{2,2},
        "Launch guessed order430/431 or failed to establish owned zero610/619/62B/624");
    require(out.human_defense_choices && out.human_defense_choices->actions==std::array<std::uint8_t,5>{} &&
        out.human_defense_choices->subtypes==std::array<std::uint8_t,5>{} &&
        out.special_move_context && out.special_move_context->cursor622==0 &&
        !out.special_move_context->prepared_strength32 && !out.special_move_context->menu,
        "CF1F did not establish all ten HDC bytes/622 or retained intro UI32 knowledge");
    require(!out.pending && !out.shot_progress && !out.clearance_flight && !out.clearance_race &&
        !out.restart_options && !out.boundary_restart && !out.shot_flight && !out.sampled_field_pass &&
        !out.human_pass_cursor && !out.human_pass_steps && !out.ordinary_pass_candidates &&
        !out.ordinary_pass_recipient && !out.ordinary_pass_defenses && !out.ball_trajectory &&
        !out.keeper_decision && !out.kickoff_formation && !out.kickoff_receiver && !out.keeper_area &&
        !out.area_defense && !out.area_special_option && !out.area_special_decision && !out.area_ai_target &&
        !out.area_contact && !out.area_action4_restart && !out.area_action4_restart_power &&
        !out.area_action4_restart_pass_counter && !out.area_pass_contact,
        "Launch published an unrelated logical field, pass or flight adapter");
}
void outside_action_recovery_and_special_aliases_survive() {
    const auto s=source();const auto out=launch(s);
    require(out.action->action==s.action->action && out.action->move_effect==s.action->move_effect &&
        out.action->move_flags==s.action->move_flags && out.keeper_menu_action==s.keeper_menu_action &&
        out.recovery->opposing_player==s.recovery->opposing_player &&
        out.recovery->attack_subtype==s.recovery->attack_subtype &&
        out.recovery->special_owner_flags==s.recovery->special_owner_flags &&
        out.recovery->ball_variant==s.recovery->ball_variant && out.recovery->game_mode==s.recovery->game_mode &&
        out.scheduling->special_flags==s.scheduling->special_flags &&
        out.current.shared_recovery_flags==s.current.shared_recovery_flags &&
        out.current.shared_recovery_timer==s.current.shared_recovery_timer,
        "Launch normalized or cleared bytes outside CF1F's ranges");
    const auto& a=*s.special_move_context;const auto& b=*out.special_move_context;
    require(b.story_stage2b==a.story_stage2b && b.flags448==a.flags448 &&
        b.defense_effect445==a.defense_effect445 && b.defense_subtype43e==a.defense_subtype43e &&
        b.move_cost43f==a.move_cost43f,"Launch discarded known445/43E/43F/448/2B outside the clear");
}
void roster_motion_keeper_status_and_current_scores_are_not_cf4f_reset() {
    const auto s=source();const auto out=launch(s);
    require(persistent_field(out.current.field)==persistent_field(s.current.field),
        "CF1F changed owner, roster, motion/status, keeper position/status, shape or E2/E3");
    require(out.score->left_goals==2 && out.score->right_goals==2 && out.experience->campaign==s.experience->campaign &&
        out.experience->opponent_stage==s.experience->opponent_stage,"Launch altered goals28/29 or campaign metadata");
    for(unsigned i=0;i<10;++i)require(out.experience->totals[i]==s.experience->totals[i],
        "CF1F cleared a persistent XP word outside468");
}
void absent_history_is_not_invented_while_clear_owned_bytes_become_known() {
    auto s=source();s.keeper_menu_action.reset();s.special_move_context.reset();s.human_defense_choices.reset();
    const auto out=launch(s);
    require(!out.keeper_menu_action && out.special_move_context && out.special_move_context->cursor622==0 &&
        !out.special_move_context->story_stage2b && !out.special_move_context->flags448 &&
        !out.special_move_context->defense_effect445 && !out.special_move_context->defense_subtype43e &&
        !out.special_move_context->move_cost43f && !out.special_move_context->prepared_strength32 &&
        out.human_defense_choices && out.human_defense_choices->actions==std::array<std::uint8_t,5>{},
        "Launch inferred absent outside history or failed to record actual clear-owned zeroes");
}
void intro_observation_is_separate_from_the_clear_and_unused_rng_is_rejected() {
    const auto s=source();FieldEncounterPresentation p{64,16,{}};
    const auto absent=launch(s,p);p.display_flags=std::uint8_t{0};const auto zero=launch(s,p);
    p.display_flags=std::uint8_t{1};const auto one=launch(s,p);
    require(absent.experience->totals[10]==0 && zero.experience->totals[10]==0 && one.experience->totals[10]==256 &&
        one.control->facing==64 && one.control->motion_requested==16 && !one.control->display_parameter &&
        !one.special_move_context->prepared_strength32,
        "Intro469 was inferred, merged with old468, or copied to independent8E");
    p.effect_random_first=std::uint8_t{0};rejects([&]{(void)prepare_saved_classic_penalty_launch(s,p);});
    p.effect_random_first.reset();p.result_effect_random_first=std::array<std::uint8_t,2>{0,0};
    rejects([&]{(void)prepare_saved_classic_penalty_launch(s,p);});
}
void campaign_history_and_consumed_source_survive_both_official_codecs() {
    const auto s=source();const auto out=launch(s,{0,0,std::uint8_t{1}});
    require(out.campaign && reserve_image(*out.campaign)==reserve_image(*s.campaign) &&
        out.campaign->misugi44d==s.campaign->misugi44d && out.campaign->last_result &&
        out.campaign->last_result->changed_types==s.campaign->last_result->changed_types &&
        out.campaign->last_result->awarded_base==s.campaign->last_result->awarded_base &&
        out.campaign->last_result->stage==ClassicCompletedMatchStage::continued &&
        out.lifecycle->stage==ClassicMatchLifecycleStage::penalties && out.lifecycle->period27==4 &&
        out.lifecycle->dispatch && out.lifecycle->dispatch->finished_period27==3 &&
        out.lifecycle->dispatch->goals==std::array<std::uint8_t,2>{2,2},
        "Launch lost reserves, prior result history or its consumed dispatcher source");
    const auto raw=bytes(out);std::istringstream bare(raw,std::ios::binary);const auto phase=load_phase_session(bare);
    require(bytes(phase)==raw,"Launch changed through CMJSESSION");
    MatchRuntimeState m{};m.session=phase;m.retained_defense_action=phase.keeper_menu_action;
    m.ball_fraction=MatchBallFraction{0,0};const MatchContentIdentity identity{{31}};
    std::ostringstream full(std::ios::binary);write_match_save(full,m,identity);
    std::istringstream input(full.str(),std::ios::binary);const auto loaded=load_match_save(input,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,loaded,identity);
    require(again.str()==full.str() && bytes(loaded.session)==raw &&
        loaded.retained_defense_action==s.keeper_menu_action,"Launch changed through full CMJMATCH");
}
void missing_forged_or_lower_only_sources_and_replayed_launch_reject_atomically() {
    const auto s=source();const auto before=bytes(s);
    auto missing=s;missing.lifecycle->dispatch.reset();validate_phase_session(missing);const auto lower_bytes=bytes(missing);
    rejects([&]{(void)prepare_saved_classic_penalty_launch(missing,{});});
    require(bytes(missing)==lower_bytes,"Rejected missing-source launch changed input");
    // The arbitrary lower95E1 entry has its own valid legacy representation;
    // removing lifecycle from dirty stopped-match history is not that fixture.
    PhaseSessionState lower{};lower.phase=FieldSessionPhase::penalty_shootout_pending;
    lower.current.field.side=11;lower.current.field.ball_owner=17;
    lower.current.field.ball_x=108;lower.current.field.ball_y=120;
    lower.current.field.ball_cell=field_cell_at(108,120);
    for(auto& player:lower.current.field.roster)player={4,0,400};
    lower.score=MatchScoreContext{2,2,4};lower.experience=ExperienceState{};
    lower.action=ActionContext{};lower.control=ControlContext{};lower.scheduling=SchedulingContext{};
    lower.recovery=RecoveryContext{};lower.recovery->ball_variant=1;validate_phase_session(lower);
    rejects([&]{(void)prepare_saved_classic_penalty_launch(lower,{});});
    for(unsigned which=0;which<6;++which) {
        auto bad=s;
        if(which==0)bad.phase=FieldSessionPhase::match_result_pending;
        if(which==1)bad.lifecycle->period27=std::uint8_t{3};
        if(which==2)bad.lifecycle->dispatch->goals={1,2};
        if(which==3)bad.lifecycle->dispatch->stage26=1;
        if(which==4)bad.lifecycle->dispatch->finished_period27=0;
        if(which==5)bad.lifecycle->dispatch->opponent2b=4;
        rejects([&]{(void)prepare_saved_classic_penalty_launch(bad,{});});
    }
    const auto entered=launch(s);const auto entered_bytes=bytes(entered);
    rejects([&]{(void)prepare_saved_classic_penalty_launch(entered,{});});
    require(bytes(entered)==entered_bytes && bytes(s)==before,"Rejected replay changed original or entered state");
}
void saved_source_admits_actual_inactive_043d_without_legacy_keeper_reinterpretation() {
    auto s=source();s.keeper_menu_action=std::uint8_t{4};
    // v68's canonical522 retained043D is distinct from an active GK menu.
    // This assertion exposes the shared source-admission defect separately
    // from the eight clean helper-stub RED groups above.
    validate_phase_session(s);const auto before=bytes(s);const auto out=launch(s);
    require(out.keeper_menu_action==4 && bytes(s)==before,"Saved launch discarded or rewrote actual inactive043D");
    MatchRuntimeState m{};m.session=out;m.retained_defense_action=std::uint8_t{4};
    m.ball_fraction=MatchBallFraction{0,0};const MatchContentIdentity identity{{31}};
    std::ostringstream full(std::ios::binary);write_match_save(full,m,identity);
    std::istringstream input(full.str(),std::ios::binary);const auto loaded=load_match_save(input,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,loaded,identity);
    require(again.str()==full.str() && loaded.retained_defense_action==4 && loaded.session.keeper_menu_action==4,
        "Saved PK launch changed retained043D through its outer codec");
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]={
        {"cf1f_broad_clear",broad_cf1f_clear_establishes_order_entry_without_a_partial_reset},
        {"owned_zeroes",real_clear_writes_known_zeroes_and_does_not_claim_unwritten_order_bytes},
        {"outside_aliases",outside_action_recovery_and_special_aliases_survive},
        {"not_cf4f",roster_motion_keeper_status_and_current_scores_are_not_cf4f_reset},
        {"knownness",absent_history_is_not_invented_while_clear_owned_bytes_become_known},
        {"intro_observation",intro_observation_is_separate_from_the_clear_and_unused_rng_is_rejected},
        {"both_codecs",campaign_history_and_consumed_source_survive_both_official_codecs},
        {"source_and_replay",missing_forged_or_lower_only_sources_and_replayed_launch_reject_atomically},
        {"source_admission",saved_source_admits_actual_inactive_043d_without_legacy_keeper_reinterpretation}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
