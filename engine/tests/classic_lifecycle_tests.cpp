#include "captain/classic_lifecycle.hpp"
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
using Stage=ClassicMatchLifecycleStage;
void require(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
template<class F> void rejects(F operation) {
    bool failed=false;try{operation();}catch(const std::invalid_argument&){failed=true;}
    require(failed,"Contradictory saved period operation was accepted");
}
std::string bytes(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
PhaseSessionState roundtrip(const PhaseSessionState& s) {
    const auto raw=bytes(s);std::istringstream input(raw,std::ios::binary);const auto loaded=load_phase_session(input);
    require(bytes(loaded)==raw,"Lifecycle standalone session changed on reload");
    MatchRuntimeState match{};match.session=loaded;match.ball_fraction=MatchBallFraction{17,211};
    const MatchContentIdentity identity{{31}};std::ostringstream saved(std::ios::binary);write_match_save(saved,match,identity);
    std::istringstream matched(saved.str(),std::ios::binary);const auto restored=load_match_save(matched,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
    require(saved.str()==again.str() && bytes(restored.session)==raw,
        "Lifecycle match wrapper or consumed source changed on reload");return restored.session;
}
PhaseSessionState fixture() {
    PhaseSessionState s{};s.phase=FieldSessionPhase::observed_period_dispatch;
    s.current.clock={0,1,128,0,0};auto& f=s.current.field;
    f.side=11;f.ball_owner=17;f.ball_x=61;f.ball_y=158;f.ball_cell=117;f.elapsed=2;f.movement_region=129;
    f.keepers[0]={23,24,25,6};f.motion[0]={2048,4096,19,2};
    for(unsigned id=0;id<=10;++id)f.roster[id]={1,0,200};
    f.roster[0]={1,0,170};f.roster[2]={32,0,200};
    s.score=MatchScoreContext{2,2,4};s.experience=ExperienceState{};s.experience->totals[10]=0x78;
    s.action=ActionContext{5,2,7,4,3,2,8,12};s.recovery=RecoveryContext{5,7,8,1,0,9};
    s.control=ControlContext{4,0,7,37,0x8978,0,0};s.scheduling=SchedulingContext{4,1,0,{}};
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{11};s.lifecycle->opponent2b=std::uint8_t{3};
    validate_phase_session(s);return s;
}
ClassicPeriodResolution resolution(const ClassicPeriodSessionInput& input) {
    require(bool(input.captured_score),"Synthetic effective period input has no score");
    return resolve_original_classic_period_end(input.finished_period,*input.captured_score,input.original);
}
void raw_period_and_opening_do_not_come_from_restart_clock_or_possession() {
    auto s=fixture();s.lifecycle->period27=std::uint8_t{2};s.score->kickoff=0;
    s.current.field.side=0;s.current.field.ball_owner=3;
    const auto effective=make_saved_classic_period_input(s);
    require(effective.finished_period==ClassicMatchPeriod::extra_first_half && effective.original.stage==0 &&
        effective.original.opening_kickoff_side==11 && effective.original.opponent_team==3,
        "Period helper inferred27/44F from629, clock, current side or a default");
    s.lifecycle->opening44f=std::uint8_t{0};s.current.field.side=11;s.current.field.ball_owner=17;
    require(make_saved_classic_period_input(s).original.opening_kickoff_side==0,"Known zero44F was treated as absent");
    s.lifecycle->period27.reset();s.score->kickoff=2;
    rejects([&]{(void)make_saved_classic_period_input(s);});
}
void operation_observations_preserve_zero_and_reject_conflicts() {
    const auto s=fixture();ClassicLifecyclePeriodObservation observed{};
    observed.score=MatchScoreContext{2,2,199};observed.kickoff_display_travel=std::uint16_t{0};
    observed.special_flags=std::uint8_t{0};
    observed.kickoff_field_task_held1c=std::uint8_t{0};
    const auto effective=make_saved_classic_period_input(s,observed);
    require(effective.captured_score && effective.captured_score->kickoff==199 &&
        effective.kickoff_display_travel==0 && effective.captured_special_flags==0 &&
        effective.kickoff_field_task_held1c==0,
        "Observed zero or opaque629 was dropped or overwritten");
    require(!make_saved_classic_period_input(s).kickoff_display_travel,
        "Old control travel was guessed as the next display's observation");
    require(!make_saved_classic_period_input(s).kickoff_field_task_held1c,
        "Unobserved field-task input was inferred from host/control state");
    observed.kickoff_field_task_held1c=std::uint8_t{160};
    require(make_saved_classic_period_input(s,observed).kickoff_field_task_held1c==160,
        "Actual field-task input160 was replaced by host/default input");
    observed.special_flags=std::uint8_t{128};rejects([&]{(void)make_saved_classic_period_input(s,observed);});
    observed.special_flags=std::uint8_t{0};observed.score=MatchScoreContext{3,2,4};
    rejects([&]{(void)make_saved_classic_period_input(s,observed);});
}
void legacy_context_establishes_only_missing_facts_and_never_forecasts_pk() {
    auto s=fixture();s.lifecycle.reset();ClassicPeriodSessionInput legacy{};
    legacy.original={0,3,11,{}};legacy.kickoff_display_travel=std::uint16_t{0};
    legacy.captured_special_flags=std::uint8_t{0};
    legacy.kickoff_field_task_held1c=std::uint8_t{0};
    const auto effective=make_saved_classic_period_input(s,{},legacy);
    require(effective.finished_period==ClassicMatchPeriod::first_half && effective.original.opening_kickoff_side==11 &&
        effective.kickoff_display_travel==0 && effective.captured_special_flags==0 &&
        effective.kickoff_field_task_held1c==0,
        "Explicit legacy facts did not establish absent persisted observations");
    s=fixture();legacy.finished_period=ClassicMatchPeriod::second_half;
    rejects([&]{(void)make_saved_classic_period_input(s,{},legacy);});
    legacy.finished_period=ClassicMatchPeriod::first_half;legacy.original.stage=1;
    rejects([&]{(void)make_saved_classic_period_input(s,{},legacy);});
    legacy.original.stage=0;legacy.original.penalty_start_random=std::uint8_t{0};
    rejects([&]{(void)make_saved_classic_period_input(s,{},legacy);});
    legacy.original.penalty_start_random.reset();legacy.kickoff_display_travel=std::uint16_t{7};
    ClassicLifecyclePeriodObservation observed{};observed.kickoff_display_travel=std::uint16_t{0};
    rejects([&]{(void)make_saved_classic_period_input(s,observed,legacy);});
    legacy.kickoff_display_travel=std::uint16_t{0};legacy.kickoff_field_task_held1c=std::uint8_t{160};
    observed.kickoff_field_task_held1c=std::uint8_t{0};const auto before=bytes(s);
    rejects([&]{(void)make_saved_classic_period_input(s,observed,legacy);});
    require(bytes(s)==before,"Rejected field-task declarations changed saved state");
    observed.kickoff_field_task_held1c=std::uint8_t{160};
    require(make_saved_classic_period_input(s,observed,legacy).kickoff_field_task_held1c==160,
        "Agreeing operation and legacy field-task observations were lost");
    s.experience.reset();rejects([&]{(void)make_saved_classic_period_input(s);});
}
void consumed_source_wins_after_interval_reload() {
    auto s=fixture();const auto effective=make_saved_classic_period_input(s);
    const auto commit=commit_classic_period_dispatch(s,effective,resolution(effective));
    s.lifecycle=commit.lifecycle;s.phase=FieldSessionPhase::observed_interval_stamina;s=roundtrip(s);
    require(s.lifecycle->period27==1 && s.lifecycle->dispatch && s.lifecycle->dispatch->finished_period27==0,
        "Interval lost the independent old source and new period bytes");
    const auto resumed=make_saved_classic_period_input(s);
    require(resumed.finished_period==ClassicMatchPeriod::first_half && resumed.original.stage==0 &&
        resumed.original.opening_kickoff_side==11,"Reload reinterpreted the new period as a fresh dispatcher source");
    auto conflict=effective;conflict.finished_period=ClassicMatchPeriod::second_half;
    rejects([&]{(void)make_saved_classic_period_input(s,{},conflict);});
    s.lifecycle->dispatch->goals[0]=3;rejects([&]{(void)make_saved_classic_period_input(s);});
}
void commit_maps_original_routes_without_mutating_score_or_stage() {
    struct Row{std::uint8_t period,stage,home,away,output_period;Stage role;};
    const Row rows[]={{0,0,2,2,1,Stage::interval},{1,0,2,2,2,Stage::interval},
        {2,0,2,2,3,Stage::interval},{1,7,2,2,4,Stage::penalties},
        {1,0,3,1,1,Stage::result_pending},{3,22,2,2,3,Stage::result_pending}};
    for(const auto& row:rows) {
        auto s=fixture();s.lifecycle->period27=row.period;s.experience->opponent_stage=row.stage;
        s.score->left_goals=row.home;s.score->right_goals=row.away;const auto before=bytes(s);
        const auto effective=make_saved_classic_period_input(s);const auto committed=commit_classic_period_dispatch(s,effective,resolution(effective));
        require(committed.lifecycle.stage==row.role && committed.lifecycle.period27==row.output_period &&
            committed.lifecycle.dispatch && committed.lifecycle.dispatch->stage26==row.stage &&
            committed.lifecycle.dispatch->goals==std::array<std::uint8_t,2>{row.home,row.away} &&
            !committed.stage26_written && bytes(s)==before,"Period commit changed live score/stage or selected an invented route");
    }
}
void contradictory_decision_and_replayed_commit_reject_atomically() {
    auto s=fixture();const auto effective=make_saved_classic_period_input(s);const auto expected=resolution(effective);
    const auto before=bytes(s);
    for(unsigned field=0;field<5;++field) {
        auto wrong=expected;
        if(field==0)wrong.next_clock_remaining=777;
        if(field==1)wrong.next_kickoff_side=11;
        if(field==2)wrong.stamina_recovery_index=0;
        if(field==3)wrong.penalty_first_kicker_side=std::uint8_t{0};
        if(field==4)wrong.result_route=ClassicResultRoute::home_win_scene;
        rejects([&]{(void)commit_classic_period_dispatch(s,effective,wrong);});
        require(bytes(s)==before,"Rejected decision changed the source session");
    }
    for(unsigned field=0;field<5;++field) {
        auto forged=effective;
        if(field==0)forged.finished_period=ClassicMatchPeriod::second_half;
        if(field==1)forged.original.stage=1;
        if(field==2)forged.original.opponent_team=4;
        if(field==3)forged.original.opening_kickoff_side=0;
        if(field==4)forged.captured_score->left_goals=3;
        const auto internally_consistent=resolution(forged);
        rejects([&]{(void)commit_classic_period_dispatch(s,forged,internally_consistent);});
        require(bytes(s)==before,"Forged effective input replaced the actual saved dispatcher source");
    }
    const auto committed=commit_classic_period_dispatch(s,effective,expected);
    s.lifecycle=committed.lifecycle;s.phase=FieldSessionPhase::observed_interval_stamina;
    const auto consumed=bytes(s);rejects([&]{(void)commit_classic_period_dispatch(s,effective,expected);});
    require(bytes(s)==consumed,"Replayed dispatch altered an already consumed snapshot");
}
void draw_stage_write_is_reported_once_and_source_remains_old_after_reload() {
    auto s=fixture();s.lifecycle->period27=std::uint8_t{3};s.experience->opponent_stage=32;
    s.lifecycle->opponent2b=std::uint8_t{35};const auto effective=make_saved_classic_period_input(s);
    const auto committed=commit_classic_period_dispatch(s,effective,resolution(effective));
    require(committed.stage26_written==33 && committed.lifecycle.period27==3 &&
        committed.lifecycle.stage==Stage::result_pending && committed.lifecycle.dispatch &&
        committed.lifecycle.dispatch->stage26==32 &&
        s.experience->opponent_stage==32,"Draw commit incremented its source or omitted the actual one-byte26 write");
    s.lifecycle=committed.lifecycle;s.experience->opponent_stage=*committed.stage26_written;
    s.phase=FieldSessionPhase::match_result_pending;s=roundtrip(s);
    const auto resumed=make_saved_classic_period_input(s);
    require(resumed.original.stage==32 && resumed.finished_period==ClassicMatchPeriod::extra_second_half,
        "Reload lost the consumed stage32 source after the actual current-stage33 write");
    rejects([&]{(void)commit_classic_period_dispatch(s,resumed,resolution(resumed));});
    require(s.experience->opponent_stage==33,"Repeated commit incremented the stage again");
}
void finishing_interval_promotes_unchanged_facts_and_retires_only_dispatch() {
    auto s=fixture();const auto effective=make_saved_classic_period_input(s);const auto decided=resolution(effective);
    s.lifecycle=commit_classic_period_dispatch(s,effective,decided).lifecycle;
    s.phase=FieldSessionPhase::observed_interval_restart;s.current.field=reset_classic_interval_field_scratch(s.current.field);
    s.current.clock={decided.next_clock_remaining,0,0,0,0};s.score->kickoff=1;s.experience->totals[10]=256;
    s.recovery->x_jitter_control=0;*s.control={};s.scheduling->field_cycle=0;s.scheduling->energy_cycle=0;
    s.scheduling->selected_ids.fill(0);s.action->menu_route=0;s.action->cursor=0;s.action->flash_counter=0;
    s.action->auxiliary=0;s.action->power=0;s.area_sequence_result=0;s.saved_ball_flight_flag=0;
    s.lifecycle->opening44f.reset();s.lifecycle->opponent2b.reset();s=roundtrip(s);const auto before=bytes(s);
    const auto finished=finish_classic_period_interval(s);
    require(finished.stage==Stage::timed_match && finished.period27==1 && finished.opening44f==11 &&
        finished.opponent2b==3 && !finished.dispatch && bytes(s)==before,
        "Interval finish lost unchanged observations or mutated field/score before actual kickoff");
    s.phase=FieldSessionPhase::observed_interval_stamina;rejects([&]{(void)finish_classic_period_interval(s);});
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]={
        {"raw_source",raw_period_and_opening_do_not_come_from_restart_clock_or_possession},
        {"observations",operation_observations_preserve_zero_and_reject_conflicts},
        {"legacy",legacy_context_establishes_only_missing_facts_and_never_forecasts_pk},
        {"saved_source",consumed_source_wins_after_interval_reload},
        {"commit_routes",commit_maps_original_routes_without_mutating_score_or_stage},
        {"commit_atomic",contradictory_decision_and_replayed_commit_reject_atomically},
        {"draw_once",draw_stage_write_is_reported_once_and_source_remains_old_after_reload},
        {"finish_interval",finishing_interval_promotes_unchanged_facts_and_retires_only_dispatch}};
    unsigned failures=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failures;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failures?1:0;
}
