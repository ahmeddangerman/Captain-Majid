#include "captain/defender_selection.hpp"
#include "captain/goal_session.hpp"
#include "captain/keeper_session.hpp"
#include "captain/kickoff_session.hpp"
#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/restart_options.hpp"
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using namespace captain;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
const auto identity=match_content_identity("synthetic-scored-restart-runtime",{},{});
std::string bytes(const MatchRuntimeState& state){
    std::ostringstream out(std::ios::binary);write_match_save(out,state,identity);return out.str();
}
std::unique_ptr<MatchRuntimeState> reload_both(const MatchRuntimeState& input){
    auto state=std::make_unique<MatchRuntimeState>(input);
    std::ostringstream out(std::ios::binary);write_phase_session(out,state->session);
    std::istringstream phase(out.str(),std::ios::binary);state->session=load_phase_session(phase);
    std::ostringstream again(std::ios::binary);write_phase_session(again,state->session);
    require(again.str()==out.str(),"Scored restart phase continuation changed exact bytes");
    const auto raw=bytes(*state);std::istringstream full(raw,std::ios::binary);
    auto restored=std::make_unique<MatchRuntimeState>(load_match_save(full,identity));
    require(bytes(*restored)==raw,"Scored restart full continuation changed exact bytes");return restored;
}
// Public constructor data for the existing initial-home-area numeric role.
// These values are synthetic; no ROM, reached save or profile is imported.
MatchRuntimeState source(MatchTimingMode mode){
    MatchRuntimeState state{};state.mode=mode;state.demo_rng=mode==MatchTimingMode::provisional_demo?3u:0u;
    state.random_values_known=mode==MatchTimingMode::original_backed;
    state.retained_defense_action=std::uint8_t{3};state.ball_fraction=MatchBallFraction{17,211};
    auto& s=state.session;s.phase=FieldSessionPhase::stunned_keeper_pending;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{0,1,2,0,0,0,0,120};s.recovery=RecoveryContext{11,130,0,2,0,0};
    s.control=ControlContext{10,0,3,1,0,0,0};s.scheduling=SchedulingContext{2,0,0,{11,0,0,0,0}};
    s.experience=ExperienceState{};s.score=MatchScoreContext{2,1,7};s.current.clock={170,0,0,0,0};
    auto& field=s.current.field;field.side=0;field.ball_owner=6;field.ball_x=196;field.ball_y=124;
    field.ball_cell=field_cell_at(field.ball_x,field.ball_y);field.selected_defenders=1;
    for(auto& player:field.roster)player={1,0,600};
    for(auto& actor:field.motion)actor={static_cast<std::uint16_t>((196u<<8u)|17u),
        static_cast<std::uint16_t>((124u<<8u)|211u),field.ball_cell,0};
    field.keepers[1].stun=5;s.keeper_area=KeeperAreaContext{255};
    s.area_defender_cursor=1;s.area_sequence_result=1;s.keeper_menu_action=std::uint8_t{3};
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={3,6,255,7,154};
    s.human_defense_choices->subtypes={0,1,2,128,255};
    s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->story_stage2b=std::uint8_t{3};
    s.special_move_context->flags448=std::uint8_t{1};s.special_move_context->move_cost43f=std::uint16_t{21};
    validate_match_runtime(state);return state;
}
MatchContent content(std::uint8_t first){
    MatchContent result{};result.data=ShotContent{};auto& data=*result.data;
    data.field_encounter_comparison=FieldEncounterComparisonContent{};
    data.field_encounter_flow=FieldEncounterFlowContent{};data.stunned_keeper_thresholds=std::array<std::uint8_t,2>{64,0};
    data.special_moves=std::make_shared<SpecialMoveContent>();data.experience=ExperienceContent{};
    data.experience->reward_factors.fill(64);data.experience->stage_bases.fill(100);
    result.field_encounter_observation=FieldEncounterObservation{};
    result.field_encounter_observation->random_values=std::array<std::uint8_t,2>{first,29};return result;
}
std::unique_ptr<MatchRuntimeState> advance(const MatchRuntimeState& input,const MatchContent& data,bool ack){
    const auto before=bytes(input);const auto event=client_input(input,0,0,ack);
    require(event.kind==(ack?MatchInputKind::presentation_complete:MatchInputKind::tick),
        "Scored restart client selected the wrong numeric operation");
    auto next=std::make_unique<MatchStepResult>(step_match(input,event,data));
    if(next->unsupported)throw std::runtime_error("Valid scored restart step rejected: "+next->diagnostic);
    require(next->state.last_sequence==input.last_sequence+1 && bytes(input)==before,
        "Scored restart step changed its source or sequence");return std::make_unique<MatchRuntimeState>(std::move(next->state));
}
void require_history(const MatchRuntimeState& state,const MatchRuntimeState& original){
    require(state.retained_defense_action==3 && state.session.keeper_menu_action==3 &&
        state.session.human_defense_choices &&
        state.session.human_defense_choices->actions==original.session.human_defense_choices->actions &&
        state.session.human_defense_choices->subtypes==original.session.human_defense_choices->subtypes &&
        state.ball_fraction && state.ball_fraction->x==17 && state.ball_fraction->y==211,
        "Scored restart erased or reinterpreted unwritten043D/HDC/fraction bytes");
}
void goal_preserves_stunned_physical_history(MatchTimingMode mode,std::uint8_t result){
    auto original_src=std::make_unique<MatchRuntimeState>(source(mode));
    const auto original=reload_both(*original_src);original_src.reset();
    auto data=std::make_unique<MatchContent>(content(result?std::uint8_t{12}:std::uint8_t{200}));
    auto compared=advance(*original,*data,false);
    require(compared->session.phase==FieldSessionPhase::stunned_keeper_decided && compared->session.keeper_decision &&
        compared->session.keeper_decision->result_code==result && !compared->session.keeper_decision->defense_action &&
        !compared->session.keeper_decision->defense_subtype && !compared->session.area_defender_cursor,
        "Actual stunned comparison did not establish the requested ordinary goal result");
    require_history(*compared,*original);compared=reload_both(*compared);
    data->field_encounter_observation->presentation=FieldEncounterPresentation{0,0};
    auto goal=advance(*compared,*data,true);compared.reset();
    require(goal->session.phase==FieldSessionPhase::goal_celebration_pending && goal->session.boundary_restart &&
        goal->session.boundary_restart->caller==BoundaryRestartCaller::scored_goal && goal->session.boundary_restart->scored_goal &&
        goal->session.score->left_goals==3 && goal->session.score->right_goals==1 &&
        goal->session.experience->totals[0]==25 && goal->session.current.clock.remaining==170 &&
        goal->session.keeper_decision->result_code==result && !goal->session.keeper_decision->defense_action,
        "Stunned goal lost its score/reward/current decision or advanced the clock");
    require_history(*goal,*original);goal=reload_both(*goal);
    {
        auto legacy=std::make_unique<PhaseSessionState>(goal->session);legacy->lifecycle.reset();bool rejected=false;
        try{validate_phase_session(*legacy);}catch(const std::invalid_argument&){rejected=true;}
        require(rejected,"Scored restart relaxed the old no-lifecycle physical-choice contract");
    }
    {
        auto wrong_result=std::make_unique<PhaseSessionState>(goal->session);wrong_result->keeper_decision->result_code=2;bool rejected=false;
        try{validate_phase_session(*wrong_result);}catch(const std::invalid_argument&){rejected=true;}
        require(rejected,"Inactive043D allowance admitted a non-goal current keeper result");
    }
    {
        auto contradiction=std::make_unique<MatchRuntimeState>(*goal);contradiction->retained_defense_action=std::uint8_t{0};
        std::ostringstream bad(std::ios::binary);bool rejected=false;
        try{write_match_save(bad,*contradiction,identity);}catch(const std::invalid_argument&){rejected=true;}
        require(rejected && bad.str().empty(),"Scored restart accepted contradictory043D or partially wrote a malformed save");
    }
    auto restart=std::move(goal);
    restart->session=open_prepared_restart_options(restart->session).state;
    require_history(*reload_both(*restart),*original);
    restart->session=poll_prepared_restart_options(restart->session,128,0).state;
    restart=reload_both(*restart);restart->session=continue_prepared_goal_restart(restart->session);
    require(restart->session.phase==FieldSessionPhase::goal_kickoff_pending && restart->session.current.field.side==11 &&
        restart->session.score->kickoff==4 && restart->session.score->left_goals==3 &&
        restart->session.experience->totals[0]==25,"Goal restart repeated its reward/score or lost the real kickoff handoff");
    require_history(*reload_both(*restart),*original);
    auto kickoff=std::make_shared<RuntimeKickoffContent>();kickoff->formation.on_ball.fill(0);
    kickoff->formation.off_ball.fill(13);kickoff->receivers={5,6,7,9,10};data->data->kickoff=kickoff;
    restart->session=prepare_session_kickoff_formation(restart->session,restart->session.current.field.side,kickoff->formation,true);
    require_history(*reload_both(*restart),*original);
    restart->session=prepare_session_kickoff_receiver(restart->session,0,kickoff->receivers,&kickoff->formation);
    require_history(*reload_both(*restart),*original);
    restart->session=prepare_session_kickoff_ball(restart->session);require_history(*reload_both(*restart),*original);
    restart->session=continue_prepared_session_kickoff(restart->session);restart=reload_both(*restart);
    const auto control=advance(*restart,*data,false);
    require(control->session.phase==FieldSessionPhase::control_ready && control->session.boundary_restart &&
        !control->session.boundary_restart->scored_goal,"Actual kickoff control did not retire the scored-goal flag");
    require_history(*reload_both(*control),*original);
}
}
int main(){
    unsigned failed=0;
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
        for(const std::uint8_t result:{std::uint8_t{0},std::uint8_t{1}})try{
            goal_preserves_stunned_physical_history(mode,result);
            std::cout<<"PASS scored_restart mode="<<unsigned(mode)<<" result="<<unsigned(result)<<'\n';
        }catch(const std::exception& error){++failed;
            std::cerr<<"FAIL scored_restart mode="<<unsigned(mode)<<" result="<<unsigned(result)<<": "<<error.what()<<'\n';}
    return failed?1:0;
}
