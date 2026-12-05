#include "captain/boundary_restart_session.hpp"
#include "captain/classic_area_menu_session.hpp"
#include "captain/classic_away_area_menu_session.hpp"
#include "captain/recovery_session.hpp"
#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/defender_selection.hpp"
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {
using namespace captain;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F>void rejects(F run){bool caught=false;try{run();}catch(const std::invalid_argument&){caught=true;}
    require(caught,"Unsupported restart-area ownership was accepted");}
const MatchContentIdentity identity=match_content_identity("synthetic-restart-area-handoff",{},{});
std::string bytes(const PhaseSessionState& s){std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();}
std::string bytes(const MatchRuntimeState& m){std::ostringstream out(std::ios::binary);write_match_save(out,m,identity);return out.str();}
MatchRuntimeState reload(MatchRuntimeState m){
    const auto phase=bytes(m.session);std::istringstream in_phase(phase,std::ios::binary);m.session=load_phase_session(in_phase);
    require(bytes(m.session)==phase,"Restart-area phase reload changed bytes");
    const auto raw=bytes(m);std::istringstream in(raw,std::ios::binary);const auto restored=load_match_save(in,identity);
    require(bytes(restored)==raw,"Restart-area match reload changed bytes");return restored;
}
void add_lifecycle_history(PhaseSessionState& s){
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.keeper_menu_action=std::uint8_t{8};s.human_defense_choices=HumanDefenseChoices{};
    s.human_defense_choices->actions={4,3,255,255,6};s.human_defense_choices->subtypes={1,2,3,4,154};
    s.special_move_context=SpecialMoveSessionContext{};auto& c=*s.special_move_context;
    c.story_stage2b=std::uint8_t{3};c.flags448=std::uint8_t{129};c.cursor622=std::uint8_t{17};
    c.defense_effect445=std::uint8_t{169};c.defense_subtype43e=std::uint8_t{129};
    c.move_cost43f=std::uint16_t{77};
}
PhaseSessionState receipt(std::uint8_t side=0,std::uint8_t x=196,std::uint8_t y=124,bool lifecycle=true){
    // Admitted DE6C keeper-outlet receipt: actual counter26, field recipient,
    // completed flight tuple and no remaining contact/clock operation.
    PhaseSessionState s{};s.phase=FieldSessionPhase::restart_area_entry;
    s.action=ActionContext{1,4,6,42,17,153,7,57};s.recovery=RecoveryContext{side,0,0,2,0,91};
    s.control=ControlContext{9,0,3,88,123,7,0};s.scheduling=SchedulingContext{};
    s.experience=ExperienceState{};s.experience->totals[10]=376;s.score=MatchScoreContext{2,1,199};
    auto& f=s.current.field;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+6u);f.ball_x=x;f.ball_y=y;
    f.ball_cell=field_cell_at(x,y);f.random_first=134;f.random_second=211;
    for(auto& p:f.roster)p={4,0,400};
    for(auto& p:f.motion)p={static_cast<std::uint16_t>((100u<<8u)|17u),static_cast<std::uint16_t>((132u<<8u)|211u),77,0};
    auto& owner=f.motion[field_motion_index(f.ball_owner)];owner.x=static_cast<std::uint16_t>((unsigned(x)<<8u)|31u);
    owner.y=static_cast<std::uint16_t>((unsigned(y)<<8u)|29u);
    s.current.clock={137,2,128,0,0};s.area_defender_cursor=4;s.area_sequence_result=0;s.saved_ball_flight_flag=1;
    s.area_ai_target=PhaseSessionState::AreaAiTarget{f.ball_owner,f.ball_cell,0};s.shot_flight=ShotFlightContext{7,f.ball_cell,26,false};
    s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((unsigned(x)<<8u)|17u),
        static_cast<std::uint16_t>((unsigned(y)<<8u)|211u),0x1234,0x5678,91,1};
    s.boundary_restart=BoundaryRestartContext{};auto& caller=*s.boundary_restart;caller.caller=BoundaryRestartCaller::keeper_outlet;
    caller.cursor624=std::uint8_t{64};caller.raw626=std::uint8_t{19};caller.depth627=std::uint8_t{203};caller.recipient5fc=f.ball_owner;
    caller.retained_distance62b=std::uint8_t{45};
    if(lifecycle){add_lifecycle_history(s);s.scheduling->selected_ids={77,88,99,254,255};}
    validate_phase_session(s);return s;
}
PhaseSessionState keeper_recovery(std::uint8_t side=0,std::uint8_t x=196,std::uint8_t y=124){
    auto s=receipt(side,x,y);s.action->action=9;s.action->menu_route=5;s.action->cursor=224;
    s.boundary_restart->caller=BoundaryRestartCaller::goal_foul;s.boundary_restart->foul_formation=std::uint8_t{5};
    s.boundary_restart->retained_distance62b=std::uint8_t{7};s.keeper_menu_action=std::uint8_t{9};
    s.shot_flight.reset();s.area_ai_target.reset();s.saved_ball_flight_flag=0;s.ball_trajectory->flags=0;
    s.current.field.selected_defenders=2;
    const auto opposing=static_cast<std::uint8_t>(side^11u);
    s.scheduling->selected_ids={static_cast<std::uint8_t>(opposing+1u),static_cast<std::uint8_t>(opposing+2u),77,88,99};
    s.recovery->opposing_player=static_cast<std::uint8_t>(opposing+1u);s.area_defender_cursor=1;s.area_sequence_result=1;
    s.area_contact=AreaContactContext{5,9,0,0,64,40,32,0,80,1,false};
    s.special_move_context->defense_effect445=std::uint8_t{0};s.special_move_context->defense_subtype43e=std::uint8_t{0};
    s.special_move_context->move_cost43f=std::uint16_t{40};validate_phase_session(s);return s;
}
MatchRuntimeState runtime(PhaseSessionState s,MatchTimingMode mode=MatchTimingMode::original_backed){
    MatchRuntimeState m{};m.session=std::move(s);m.mode=mode;m.ball_fraction=MatchBallFraction{17,211};
    m.retained_defense_action=m.session.keeper_menu_action;
    if(mode==MatchTimingMode::provisional_demo)m.demo_rng=1234567;else m.random_values_known=true;
    return reload(m);
}
MatchContent content(std::uint8_t side){
    MatchContent c{};c.data=ShotContent{};c.data->action_menu=ActionMenuContent{};
    c.data->action_menu->titles[1]=23;c.data->action_menu->backgrounds[1]=41;
    c.data->area_defense_menu=AreaDefenseMenuContent{};
    c.data->area_defense_menu->field_icons=std::array<std::uint8_t,7>{};
    c.data->goal_area_keeper_cells=std::array<std::uint8_t,9>{};c.data->goal_area_keeper_cells->fill(239);
    c.data->field_encounter_comparison=FieldEncounterComparisonContent{};c.data->field_encounter_flow=FieldEncounterFlowContent{};
    c.field_encounter_observation=FieldEncounterObservation{};
    c.field_encounter_observation->random_values=std::array<std::uint8_t,2>{134,211};
    const FieldEncounterPresentation p{static_cast<std::uint8_t>(side?0:64),0,std::uint8_t{1}};
    c.field_encounter_observation->presentation=p;
    c.away_area_menu_observation=ClassicAwayAreaMenuObservation{p,std::uint8_t{0},{}};return c;
}
void physical_history(const PhaseSessionState& before,const PhaseSessionState& after){
    require(after.action->action==before.action->action && after.recovery->attack_subtype==before.recovery->attack_subtype &&
        after.keeper_menu_action==before.keeper_menu_action && after.action->power==before.action->power &&
        after.action->move_effect==before.action->move_effect && after.action->move_flags==before.action->move_flags &&
        after.area_defender_cursor==before.area_defender_cursor && after.area_sequence_result==before.area_sequence_result &&
        after.saved_ball_flight_flag==before.saved_ball_flight_flag && after.current.field.ball_cell==before.current.field.ball_cell &&
        after.scheduling->selected_ids==before.scheduling->selected_ids && after.human_defense_choices &&
        after.human_defense_choices->actions==before.human_defense_choices->actions &&
        after.human_defense_choices->subtypes==before.human_defense_choices->subtypes,
        "New area setup normalized physical action/history/prefix bytes");
    require(after.special_move_context && after.special_move_context->defense_subtype43e==before.special_move_context->defense_subtype43e &&
        after.special_move_context->defense_effect445==before.special_move_context->defense_effect445 &&
        after.special_move_context->move_cost43f==before.special_move_context->move_cost43f &&
        after.special_move_context->cursor622==before.special_move_context->cursor622 &&
        after.special_move_context->flags448==before.special_move_context->flags448 &&
        after.current.clock.remaining==before.current.clock.remaining && after.current.clock.extra_time==before.current.clock.extra_time &&
        after.current.field.random_first==before.current.field.random_first && after.current.field.random_second==before.current.field.random_second &&
        after.experience->totals==before.experience->totals,"Area handoff changed retained aliases, XP, time or random samples");
    for(unsigned i=0;i<22;++i)require(after.current.field.roster[i].stamina==before.current.field.roster[i].stamina,
        "Area handoff repeated energy debit");
}
void retired(const PhaseSessionState& s){
    require(!s.boundary_restart && !s.shot_flight && !s.ball_trajectory && !s.area_ai_target && !s.area_contact &&
        s.keeper_area && s.keeper_area->selection_counter==255 && s.phase==FieldSessionPhase::keeper_area_prepared &&
        s.action->menu_route==1,"New801E area setup retained consumed restart/flight/contact owners");
}
void classifiers_decline_the_active_restart_owner(){
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}){
        auto old=prepare_session_keeper_area(receipt(side,side?60:196,124,false));
        validate_phase_session(old);add_lifecycle_history(old);
        require(!is_saved_classic_area_menu(old) && !is_saved_classic_away_area_menu(old),
            "Generic area classifier stole an archived active boundary65 owner");
    }
}
void direct_setup_retains_physical_history_and_retires_only_logical_caches(){
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(bool keeper:{false,true})for(unsigned position=0;position<2;++position){
        const auto x=static_cast<std::uint8_t>(side?(position?76:60):(position?188:196));
        const auto y=static_cast<std::uint8_t>(position?108:124);
        const auto input=keeper?keeper_recovery(side,x,y):receipt(side,x,y);const auto before=bytes(input);
        const auto out=prepare_session_keeper_area(input);retired(out);physical_history(input,out);
        require(bytes(input)==before,"Pure new-area setup changed its source");(void)reload(runtime(out));
    }
}
void public_runtime_reloads_then_opens_the_correct_route1_menu(){
    auto old=std::make_unique<MatchRuntimeState>();
    auto m=std::make_unique<MatchRuntimeState>();
    auto c=std::make_unique<MatchContent>();
    auto setup_content=std::make_unique<MatchContent>();
    auto step_res=std::make_unique<MatchStepResult>();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}){
        *m=runtime(receipt(side,side?60:196),mode);*c=content(side);*setup_content=*c;
        setup_content->field_encounter_observation.reset();setup_content->away_area_menu_observation.reset();
        *old=*m;*step_res=step_match(*m,client_input(*m,0,0),*setup_content);
        require(!step_res->unsupported,step_res->diagnostic.empty()?"Valid556 area handoff was unsupported":step_res->diagnostic.c_str());
        retired(step_res->state.session);physical_history(old->session,step_res->state.session);
        require(step_res->events.empty() && step_res->state.demo_rng==old->demo_rng && step_res->state.retained_defense_action==old->retained_defense_action,
            "801E area setup requested a script or generated another random sample");
        *m=reload(step_res->state);*step_res=step_match(*m,client_input(*m,0,0,true),*c);
        require(!step_res->unsupported,step_res->diagnostic.empty()?"Generic route1 opener was unsupported":step_res->diagnostic.c_str());
        require(step_res->state.session.phase==(side?FieldSessionPhase::keeper_area_choices_done:FieldSessionPhase::human_action_menu) &&
            !step_res->state.session.boundary_restart && step_res->state.retained_defense_action==old->retained_defense_action &&
            step_res->state.session.area_defender_cursor==old->session.area_defender_cursor &&
            step_res->state.session.area_sequence_result==old->session.area_sequence_result,
            "Generic opener ran another setup or reused the consumed restart");
        (void)reload(step_res->state);
    }
}
void legacy_boundary65_keeps_its_unchanged_owner(){
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}){
        const auto initial=receipt(side,side?60:196,124,false);const auto out=prepare_session_keeper_area(initial);
        require(out.boundary_restart && out.shot_flight && out.shot_flight->counter==255 && out.ball_trajectory && out.area_ai_target &&
            !out.lifecycle && !is_saved_classic_area_menu(out) && !is_saved_classic_away_area_menu(out),
            "Legacy noLIFE boundary65 acquired new logical retirement");
        (void)reload(runtime(out));
    }
}
void archived_lifecycle65_retires_metadata_before_its_separate_opener(){
    auto initial=std::make_unique<PhaseSessionState>();
    auto archived=std::make_unique<PhaseSessionState>();
    auto m=std::make_unique<MatchRuntimeState>();
    auto c=std::make_unique<MatchContent>();
    auto empty_c=std::make_unique<MatchContent>();
    auto step_res=std::make_unique<MatchStepResult>();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}){
        *initial=receipt(side,side?60:196,124,false);
        const auto defender=static_cast<std::uint8_t>((side^11u)+1u);
        auto& selected=initial->current.field.motion[field_motion_index(defender)];
        selected.x=static_cast<std::uint16_t>((unsigned(initial->current.field.ball_x)<<8u)|77u);
        selected.y=static_cast<std::uint16_t>((unsigned(initial->current.field.ball_y)<<8u)|99u);
        *archived=prepare_session_keeper_area(*initial);validate_phase_session(*archived);
        require(archived->current.field.selected_defenders==1 && archived->scheduling->selected_ids[0]==defender,
            "Legacy constructor did not establish the independent archived prefix");
        add_lifecycle_history(*archived);archived->scheduling->selected_ids={defender,77,88,99,254};
        // Saved65 owns this already selected prefix. Current random memory is
        // an independent retained observation, not permission to select again.
        archived->current.field.random_first=134;archived->current.field.random_second=134;
        *m=runtime(*archived,mode);const auto before=bytes(*m);
        const auto event=client_input(*m,128,128,true);
        require(event.kind==MatchInputKind::tick && !event.held && !event.pressed,
            "Archived area retirement requested a presentation or consumed menu buttons");
        *step_res=step_match(*m,event,*empty_c);
        require(!step_res->unsupported,step_res->diagnostic.empty()?"Archived65 metadata retirement was unsupported":step_res->diagnostic.c_str());
        retired(step_res->state.session);physical_history(m->session,step_res->state.session);
        require(step_res->state.session.current.field.selected_defenders==1 && step_res->events.empty() &&
            step_res->state.retained_defense_action==m->retained_defense_action && step_res->state.demo_rng==m->demo_rng &&
            step_res->state.random_values_known==m->random_values_known && bytes(*m)==before,
            "Archived area retirement reran selection, presentation, random generation or time");
        *m=reload(step_res->state);*c=content(side);
        c->field_encounter_observation->random_values=std::array<std::uint8_t,2>{134,134};
        *step_res=step_match(*m,client_input(*m,0,0,true),*c);
        require(!step_res->unsupported && step_res->state.session.phase==(side?FieldSessionPhase::keeper_area_defense_ready:FieldSessionPhase::human_action_menu) &&
            step_res->state.session.current.field.selected_defenders==1 && step_res->state.session.scheduling->selected_ids[0]==defender,
            "Separate archived65 opening lost its already selected prefix");
        (void)reload(step_res->state);
    }
}
void missing_opening_content_and_invalid_owners_are_atomic(){
    auto c=std::make_unique<MatchContent>();
    auto missing=std::make_unique<MatchContent>();
    auto m=std::make_unique<MatchRuntimeState>();
    auto rejected=std::make_unique<MatchStepResult>();
    auto bad=std::make_unique<PhaseSessionState>();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}){
        *c=content(side);*m=runtime(prepare_session_keeper_area(receipt(side,side?60:196)));
        const auto before=bytes(*m);*missing=*c;missing->data->goal_area_keeper_cells.reset();
        *rejected=step_match(*m,client_input(*m,0,0,true),*missing);
        require(rejected->unsupported && bytes(rejected->state)==before && bytes(*m)==before,
            "Missing owning opener content changed the prepared area state");
        *bad=receipt(side,side?60:196);bad->current.field.ball_owner=static_cast<std::uint8_t>(side^11u);
        rejects([&]{(void)prepare_session_keeper_area(*bad);});
        std::ostringstream output(std::ios::binary);output<<"unchanged";
        rejects([&]{write_phase_session(output,*bad);});require(output.str()=="unchanged","Invalid owner emitted a partial session");
    }
}
void route2_rejects_home_opener_and_opens_away_route2(){
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}){
        auto initial=receipt(side,side?196:60);const auto prepared=prepare_session_keeper_area(initial);
        require(prepared.action->menu_route==2,"Own-goal area was relabeled route1");
        auto c=content(side);
        rejects([&]{(void)open_saved_classic_home_area_menu(prepared,*c.data,*c.field_encounter_observation->presentation);});
        if(side==0){
            rejects([&]{(void)open_saved_classic_away_area_menu(prepared,*c.data,*c.away_area_menu_observation);});
        }else{
            const auto opened=open_saved_classic_away_area_menu(prepared,*c.data,*c.away_area_menu_observation);
            require(opened.state.phase==FieldSessionPhase::keeper_area_choices_done &&
                opened.state.action->menu_route==2 && !opened.state.current.field.selected_defenders &&
                !opened.presentation.empty() && opened.presentation[0].kind==ControlPresentationKind::script &&
                opened.presentation[0].id==63,
                "Away own-goal area route2 failed to open");
            (void)reload(runtime(opened.state));
        }
    }
}
}
int main(){
    const std::pair<const char*,void(*)()> tests[]={
        {"classifiers",classifiers_decline_the_active_restart_owner},
        {"pure_setup",direct_setup_retains_physical_history_and_retires_only_logical_caches},
        {"runtime_opening",public_runtime_reloads_then_opens_the_correct_route1_menu},
        {"legacy65",legacy_boundary65_keeps_its_unchanged_owner},
        {"archived65",archived_lifecycle65_retires_metadata_before_its_separate_opener},
        {"atomic",missing_opening_content_and_invalid_owners_are_atomic},
        {"route2",route2_rejects_home_opener_and_opens_away_route2}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
