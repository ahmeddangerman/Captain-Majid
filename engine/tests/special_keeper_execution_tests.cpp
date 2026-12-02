#include "captain/keeper_session.hpp"
#include "captain/keeper_outcome_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/match_save.hpp"
#include "captain/match_client.hpp"
#include "captain/area_shot_pipeline.hpp"
#include "captain/goal_session.hpp"
#include "captain/restart_options.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#include <cstdlib>
#endif

namespace {
using namespace captain;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F>void rejects(F run){try{run();}catch(const std::invalid_argument&){return;}throw std::runtime_error("Invalid special keeper operation was accepted");}
ShotContent content(unsigned result) {
    ShotContent c{};c.goalkeepers.alternate.resize(83);c.goalkeepers.skills.resize(1);
    c.goalkeepers.skills[0].fill(20);c.keeper.skill_selectors={25,26,25,28};
    c.keeper.strength_curve.fill(80);
    for(auto& moves:c.keeper.moves)moves.resize(4,FieldDefenseMove{77,0,20,0});
    c.keeper.moves[2][0].cost_low=40;c.keeper_range=128;c.keeper_offset=128;
    for(unsigned i=0;i<result;++i)c.keeper_thresholds[i]=255;
    c.experience=ExperienceContent{};c.punch_intervals.fill(7);
    auto special=std::make_shared<SpecialMoveContent>();
    special->predicates.flag449_mask=1;special->predicates.flag448_mask=1;
    special->dispatch={{0,1,2,3},{4,5,6},127,0};special->home_keeper.action=2;
    special->home_keeper.eligible[34]=1;
    special->types[82].first_slot_kind=SpecialMoveFirstSlotKind::keeper_scalar;
    special->types[82].keeper_subtype=1;c.special_moves=special;
    return c;
}
PhaseSessionState ready(std::uint8_t side,std::uint8_t timer=0) {
    PhaseSessionState s{};s.phase=FieldSessionPhase::keeper_presentation_pending;auto& f=s.current.field;
    f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+7);f.ball_x=side?52:204;f.ball_y=124;
    f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.selected_defenders=1;f.random_first=31;f.random_second=71;
    for(auto& p:f.roster)p={32,0,100};f.roster[0].type=34;f.roster[11].type=82;
    f.keepers[side?0:1]={timer,196,0,0};s.current.clock.remaining=159;
    s.action=ActionContext{};s.action->power=1;s.action->move_flags=4;
    s.control=ControlContext{};s.control->controlled_player=1;s.control->last_carrier_cell=128;
    s.recovery=RecoveryContext{};s.recovery->opposing_player=static_cast<std::uint8_t>(side^11u);
    s.recovery->attack_subtype=0;s.recovery->ball_variant=2;
    s.scheduling=SchedulingContext{};s.scheduling->selected_ids[0]=static_cast<std::uint8_t>(side^11u);
    s.experience=ExperienceState{};s.score=MatchScoreContext{};s.human_defense_choices=HumanDefenseChoices{};
    s.shot_flight=ShotFlightContext{7,f.ball_cell,255,false};
    s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|167u),
        static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|47u),17,19,0,0};
    return s;
}
void roundtrip(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);const auto bytes=out.str();
    std::istringstream in(bytes,std::ios::binary);const auto restored=load_phase_session(in);
    std::ostringstream again(std::ios::binary);write_phase_session(again,restored);
    require(bytes==again.str(),"Special keeper session changed on reload");
    MatchRuntimeState match{};match.session=s;match.retained_defense_action=s.keeper_decision?
        std::optional<std::uint8_t>{s.keeper_decision->defense_action}:std::nullopt;
    MatchContentIdentity identity{};identity[0]=23;std::ostringstream full(std::ios::binary);write_match_save(full,match,identity);
    std::istringstream saved(full.str(),std::ios::binary);const auto loaded=load_match_save(saved,identity);
    std::ostringstream repeated(std::ios::binary);write_match_save(repeated,loaded,identity);
    require(repeated.str()==full.str(),"Special keeper full-match save changed on reload");
}
void chosen_special_keepers_compare_once() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(unsigned result=0;result<4;++result) {
        auto input=ready(side);const auto c=content(result);
        input.special_move_context=SpecialMoveSessionContext{};
        input.special_move_context->move_cost43f=std::uint16_t{90};input.special_move_context->prepared_strength32=std::uint16_t{220};
        input.special_move_context->defense_effect445=std::uint8_t{17};input.special_move_context->defense_subtype43e=std::uint8_t{0};
        const auto compared=resolve_prepared_session_keeper(input,side?2:0,side?0:1,3,c);
        require(compared.keeper_decision && compared.keeper_decision->result_code==result &&
            (compared.keeper_decision->defense_subtype&63u)==(side?0:1) &&
            compared.current.field.roster[side^11u].stamina==(side?60:100),
            "Selected home special or away scalar used the wrong keeper row/energy");
        require(compared.current.clock.remaining==159 && compared.action->power==1 &&
            compared.current.field.keepers[side?0:1].timer==0,"Keeper comparison applied outcome or repeated attack preparation");
        require(compared.special_move_context->move_cost43f==(side?40:20) &&
            compared.special_move_context->prepared_strength32==80 && compared.special_move_context->defense_effect445==77 &&
            compared.special_move_context->defense_subtype43e==(side?0:1),
            "Actual keeper preparation did not update43F/32/445/43E aliases");
        roundtrip(compared);rejects([&]{resolve_prepared_session_keeper(compared,side?2:0,side?0:1,3,c);});
    }
}
void special_result_one_preserves_direct_outlet_entry() {
    const auto c=content(1);
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto timer:{std::uint8_t{0},std::uint8_t{80}}) {
        auto incoming=ready(side,timer);incoming.recovery->attack_subtype=3;
        const auto compared=resolve_prepared_session_keeper(incoming,side?2:0,side?0:1,3,c);
        const auto outcome=resolve_session_keeper_outcome(compared,*compared.score,c);
        const auto& s=outcome.state;const auto defending=static_cast<std::uint8_t>(side^11u);
        require(outcome.event==ShotEvent::special_turnover && s.current.field.side==defending &&
            s.current.field.ball_owner==compared.current.field.ball_owner &&
            s.current.field.keepers[side?0:1].timer==timer && s.current.clock.remaining==159 &&
            s.experience->totals==compared.experience->totals && s.action->power==1,
            "Special result1 was converted to a catch or applied reward/timer/clock writes");
        roundtrip(s);rejects([&]{prepare_session_keeper_outlet(s);});
        const auto outlet=prepare_session_keeper_outlet(s,std::uint8_t{123});
        require(outlet.state.current.field.ball_owner==defending && outlet.state.current.field.ball_x==196 &&
            outlet.state.current.field.ball_y==123 && (outlet.state.ball_trajectory->x&255u)==167 &&
            (outlet.state.ball_trajectory->y&255u)==47 &&
            outlet.state.current.field.keepers[side?0:1].timer==timer && outlet.state.action->power==1 &&
            outlet.state.action->action==1 && !outlet.state.recovery->attack_subtype,
            "Actual DDFD outlet lost delayed ownership, fractions or repeated shot preparation");
        roundtrip(outlet.state);
    }
}
void runtime_advances_the_delayed_outlet_with_the_correct_current_keeper() {
    const auto c=content(1);
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        auto incoming=ready(side,80);incoming.recovery->attack_subtype=3;
        const auto compared=resolve_prepared_session_keeper(incoming,side?2:0,side?0:1,3,c);
        const auto outcome=resolve_session_keeper_outcome(compared,*compared.score,c).state;
        require(area_shot_pipeline_consumes_random(outcome),"DDFD random sampling was skipped for special result1");
        MatchRuntimeState m{};m.mode=MatchTimingMode::original_backed;m.session=outcome;
        m.ball_fraction=MatchBallFraction{167,47};m.retained_defense_action=side?2:0;
        m.home_keeper_y=std::uint8_t{129};m.home_keeper_y_tracked=true;
        MatchContent supplied{};supplied.data=c;supplied.area_shot_observation=AreaShotPipelineInput{};
        supplied.area_shot_observation->random_values=std::array<std::uint8_t,2>{31,71};
        if(!side) {
            const auto unsupported=step_match(m,client_input(m,0,0),supplied);
            require(bool(unsupported.unsupported),"Away outlet fabricated its Y from the tracked home keeper");
        }
        supplied.area_shot_observation->current_keeper_y=std::uint8_t{123};
        const auto stepped=step_match(m,client_input(m,0,0),supplied);
        require(!stepped.unsupported,("Special outlet runtime rejected: "+stepped.diagnostic).c_str());
        require(stepped.state.session.phase==FieldSessionPhase::keeper_outlet_pending &&
            stepped.state.session.current.field.ball_owner==(side^11u) &&
            stepped.state.session.current.field.ball_y==123 && stepped.state.session.boundary_restart &&
            stepped.state.session.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet &&
            stepped.state.session.boundary_restart->recipient5fc && !stepped.state.keeper_outlet_recipient &&
            stepped.events.size()==1 && stepped.events[0].presentation.id==58 &&
            stepped.state.session.current.field.keepers[side?0:1].timer==80 &&
            stepped.state.ball_fraction && stepped.state.ball_fraction->x==167 && stepped.state.ball_fraction->y==47,
            "Special outlet runtime lost delayed ownership, current position, timer or fractions");
        roundtrip(stepped.state.session);
    }
}
void direct_area_stunned_result_keeps_its_real_prefix_without_an_invented_flight() {
    for(const auto result:{std::uint8_t{0},std::uint8_t{1}}) {
        auto s=ready(0);s.phase=FieldSessionPhase::stunned_keeper_decided;s.action->menu_route=1;
        s.recovery->attack_subtype=3;s.current.field.keepers[1].stun=6;s.current.field.elapsed=1;
        s.control->last_carrier_cell=1;s.keeper_area=KeeperAreaContext{255};
        s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->defense_subtype43e=std::uint8_t{128};
        for(auto& player:s.current.field.motion){player.x=(108u<<8)|17u;player.y=(120u<<8)|211u;}
        s.shot_flight.reset();s.ball_trajectory.reset();s.keeper_decision=KeeperDecisionContext{0,result};
        validate_phase_session(s);const auto c=content(result);
        const auto stepped=resolve_session_keeper_outcome(s,*s.score,c).state;
        require(!stepped.shot_flight && !stepped.ball_trajectory && stepped.human_defense_choices &&
            stepped.current.field.selected_defenders==1 && stepped.scheduling->selected_ids[0]==11 &&
            stepped.current.field.keepers[1].stun==6 && stepped.current.field.elapsed==1 &&
            stepped.action->menu_route==1 && stepped.current.field.roster[7].stamina==100,
            "Direct stunned result fabricated a flight or erased its real area prefix/history");
        if(result) {
            require(stepped.phase==FieldSessionPhase::keeper_outlet_entry && stepped.current.field.side==11 &&
                stepped.current.field.ball_owner==7,"Direct special stunned result1 changed owner before DDFD");
            const auto outlet=prepare_session_keeper_outlet(stepped,std::uint8_t{123});
            require(!outlet.state.ball_trajectory && outlet.state.current.field.ball_owner==11 &&
                outlet.state.current.field.ball_y==123 && outlet.state.action->action==1,
                "DDFD required invented velocity for a direct stunned area save");
            roundtrip(outlet.state);
            MatchRuntimeState runtime{};runtime.session=stepped;runtime.mode=MatchTimingMode::original_backed;
            runtime.retained_defense_action=std::uint8_t{3};runtime.ball_fraction=MatchBallFraction{17,211};
            MatchContent supplied{};supplied.data=c;supplied.area_shot_observation=AreaShotPipelineInput{};
            supplied.area_shot_observation->current_keeper_y=std::uint8_t{123};
            supplied.area_shot_observation->random_values=std::array<std::uint8_t,2>{31,71};
            const auto released=step_match(runtime,client_input(runtime,0,0),supplied);
            require(!released.unsupported,("Direct outlet runtime rejected: "+released.diagnostic).c_str());
            require(released.state.session.phase==FieldSessionPhase::keeper_outlet_pending &&
                !released.state.session.ball_trajectory,"Direct outlet invented an active velocity before its actual flight");
            supplied.area_shot_observation.reset();supplied.pass_distance=PassDistanceContent{};supplied.pass_distance->values.fill(16);
            supplied.boundary_restart_observation=BoundaryRestartObservation{};
            supplied.boundary_restart_observation->presentation=BoundaryRestartPresentation{0,0,std::uint8_t{1}};
            const MatchInput acknowledged{MatchInputKind::presentation_complete,released.state.last_sequence+1,0,0};
            const auto targeted=step_match(released.state,acknowledged,supplied);
            require(!targeted.unsupported,("Direct outlet script58 rejected: "+targeted.diagnostic).c_str());
            require(targeted.state.session.phase==FieldSessionPhase::restart_flight_setup &&
                targeted.state.session.shot_flight && targeted.state.session.shot_flight->counter==26 &&
                !targeted.state.session.ball_trajectory && targeted.state.session.human_defense_choices &&
                targeted.state.session.current.field.selected_defenders==1 &&
                targeted.state.ball_fraction && targeted.state.ball_fraction->x==17 && targeted.state.ball_fraction->y==211,
                "Script58/DF8B cleared its real prefix or fabricated prior velocity");roundtrip(targeted.state.session);
        } else {
            require(stepped.phase==FieldSessionPhase::goal_celebration_pending && stepped.score->left_goals==1 &&
                stepped.boundary_restart && stepped.boundary_restart->scored_goal,
                "Direct stunned goal did not preserve its general goal/options/kickoff caller");
            const auto opened=open_prepared_restart_options(stepped).state;
            const auto confirmed=poll_prepared_restart_options(opened,128,128).state;
            const auto restarted=continue_prepared_goal_restart(confirmed);
            require(restarted.phase==FieldSessionPhase::goal_kickoff_pending && restarted.current.field.side==11 &&
                restarted.current.field.ball_owner==7 && restarted.score->left_goals==1 &&
                restarted.experience->totals==stepped.experience->totals,
                "Goal options repeated reward or transferred ownership before actual kickoff");roundtrip(restarted);
        }
        roundtrip(stepped);
    }
}
void runtime_keeper_nine_applies_one_observed_result_effect_before_outcome() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(unsigned result=0;result<4;++result) {
        auto c=content(result);c.field_encounter_comparison=FieldEncounterComparisonContent{};
        c.field_encounter_flow=FieldEncounterFlowContent{};
        for(auto& moves:c.keeper.moves)for(auto& move:moves)move.effect=168;
        auto initial=ready(side);initial.recovery->attack_subtype=3;initial.action->move_effect=168;
        initial.special_move_context=SpecialMoveSessionContext{};initial.special_move_context->flags448=std::uint8_t{0};
        for(auto& player:initial.current.field.roster)player.stamina=352;
        const auto compared=resolve_prepared_session_keeper(initial,side?2:0,side?0:1,3,c);
        MatchRuntimeState m{};m.mode=MatchTimingMode::original_backed;m.session=compared;
        m.retained_defense_action=compared.keeper_decision->defense_action;m.ball_fraction=MatchBallFraction{167,47};
        const auto target=result<2?static_cast<std::uint8_t>(side^11u):compared.current.field.ball_owner;
        const auto before=compared.current.field.roster[target].stamina;
        MatchContent supplied{};supplied.data=c;supplied.field_encounter_observation=FieldEncounterObservation{};
        supplied.field_encounter_observation->random_values=std::array<std::uint8_t,2>{0,0};
        supplied.field_encounter_observation->presentation=FieldEncounterPresentation{0,0,std::uint8_t{1}};
        supplied.field_encounter_observation->presentation->effect_random_first=std::uint8_t{128};
        const MatchInput ack{MatchInputKind::presentation_complete,1,0,0};
        const auto advanced=step_match(m,ack,supplied);
        require(!advanced.unsupported,("Keeper9 callback rejected: "+advanced.diagnostic).c_str());
        require(advanced.state.session.current.field.roster[target].stamina==before-64u &&
            advanced.state.session.current.field.random_first==0,
            "Keeper9 omitted its single result-selected822C effect or inferred it from post-ACK E2");
        roundtrip(advanced.state.session);
        auto missing=supplied;missing.field_encounter_observation->presentation->effect_random_first.reset();
        const auto rejected=step_match(m,ack,missing);
        require(rejected.unsupported && rejected.state.session.current.field.roster[target].stamina==before &&
            rejected.state.session.current.clock.remaining==compared.current.clock.remaining &&
            rejected.state.session.score->left_goals==compared.score->left_goals,
            "Missing keeper9 sample committed stamina, clock or goal writes");
        auto missed=supplied;missed.field_encounter_observation->presentation->effect_random_first=std::uint8_t{0};
        const auto no_hit=step_match(m,ack,missed);
        require(!no_hit.unsupported && no_hit.state.session.current.field.roster[target].stamina==before,
            "Keeper9 charged a presentation hit without its actual predicate");
        for(const bool effect_alias:{true,false}) {
            auto contradictory=m;
            if(effect_alias)contradictory.session.special_move_context->defense_effect445=
                static_cast<std::uint8_t>(compared.keeper_decision->effect^4u);
            else contradictory.session.special_move_context->defense_subtype43e=
                static_cast<std::uint8_t>(compared.keeper_decision->defense_subtype^128u);
            const auto invalid=step_match(contradictory,ack,supplied);
            require(invalid.unsupported && invalid.state.session.current.field.roster[target].stamina==before,
                "Contradictory known keeper445/43E aliases were accepted");
            rejects([&]{std::ostringstream out(std::ios::binary);write_phase_session(out,contradictory.session);});
        }
    }
}
}
int main()try {
#if defined(_MSC_VER) && defined(_DEBUG)
    _CrtSetReportMode(_CRT_ASSERT,_CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT,_CRTDBG_FILE_STDERR);
    _set_abort_behavior(0,_WRITE_ABORT_MSG|_CALL_REPORTFAULT);
#endif
    chosen_special_keepers_compare_once();special_result_one_preserves_direct_outlet_entry();
    runtime_advances_the_delayed_outlet_with_the_correct_current_keeper();
    direct_area_stunned_result_keeps_its_real_prefix_without_an_invented_flight();
    runtime_keeper_nine_applies_one_observed_result_effect_before_outcome();
    std::cout<<"PASS special_keeper_execution_tests\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
