#include "captain/classic_area_menu_session.hpp"
#include "captain/classic_away_area_menu_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/keeper_outcome_session.hpp"
#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/recovery_session.hpp"
#include <array>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {
using namespace captain;
using Phase=FieldSessionPhase;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F>void rejects(F run){bool caught=false;try{run();}catch(const std::invalid_argument&){caught=true;}
    require(caught,"Invalid keeper reentry owner was accepted");}
const MatchContentIdentity identity=match_content_identity("synthetic-keeper-reentry-runtime",{},{});
std::string bytes(const PhaseSessionState& s){std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();}
std::string bytes(const MatchRuntimeState& m){std::ostringstream out(std::ios::binary);write_match_save(out,m,identity);return out.str();}
MatchRuntimeState reload(MatchRuntimeState m){
    const auto phase=bytes(m.session);std::istringstream p(phase,std::ios::binary);m.session=load_phase_session(p);
    require(bytes(m.session)==phase,"Keeper reentry CMJSESSION changed bytes");
    const auto encoded=bytes(m);std::istringstream input(encoded,std::ios::binary);auto out=load_match_save(input,identity);
    require(bytes(out)==encoded,"Keeper reentry CMJMATCH changed bytes");return out;
}
struct Point {std::uint8_t side,x,y;bool stale;};
const std::array<Point,6> points{{{0,188,108,false},{0,196,124,false},{0,196,124,true},
    {11,60,124,false},{11,76,108,false},{11,48,96,true}}};
PhaseSessionState recovered(Point p,bool life=true){
    // Canonical8C31 result: trajectory is the old shot's retained physical
    // position, not a new active flight. The canonical handoff admits no HDC,
    // inner043D or nonzero unused601 tails; do not fabricate those owners.
    PhaseSessionState s{};s.phase=Phase::recovered_owner;
    s.action=ActionContext{0,0,193,42,17,153,7,57};
    s.recovery=RecoveryContext{static_cast<std::uint8_t>(p.side^11u),0,0,2,0,64};
    s.control=ControlContext{9,static_cast<std::uint8_t>(p.side?0:64),3,88,123,7,9};
    s.scheduling=SchedulingContext{};s.experience=ExperienceState{};
    s.experience->totals[0]=321;s.experience->totals[10]=376;s.score=MatchScoreContext{2,1,199};
    if(life){s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
        s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};}
    s.special_move_context=SpecialMoveSessionContext{};auto& c=*s.special_move_context;
    c.story_stage2b=std::uint8_t{3};c.flags448=std::uint8_t{129};c.cursor622=std::uint8_t{17};
    c.defense_subtype43e=std::uint8_t{129};c.defense_effect445=std::uint8_t{169};c.move_cost43f=std::uint16_t{77};
    // C606 has already consumed32 as scratch before this saved6 boundary.
    s.area_sequence_result=3;s.area_defender_cursor=0;s.current.clock={149,2,64,0,0};
    auto& f=s.current.field;f.side=p.side;f.ball_owner=static_cast<std::uint8_t>(p.side+6u);
    f.ball_x=p.x;f.ball_y=p.y;f.ball_cell=p.stale?std::uint8_t{6}:field_cell_at(p.x,p.y);
    f.random_first=134;f.random_second=211;
    for(auto& player:f.roster)player={4,0,400};
    for(auto& motion:f.motion){motion.x=100u<<8;motion.y=132u<<8;motion.status=1;}
    auto& owner=f.motion[field_motion_index(f.ball_owner)];
    owner.x=static_cast<std::uint16_t>((unsigned(p.x)<<8u)|31u);
    owner.y=static_cast<std::uint16_t>((unsigned(p.y)<<8u)|29u);owner.status=0;
    // One opposing field player is in the SAVED cell. On stale cases this
    // discriminates8B55's retained5FE from an invented geometry recomputation.
    auto& defender=f.motion[field_motion_index(static_cast<std::uint8_t>((p.side^11u)+1u))];
    defender.x=static_cast<std::uint16_t>((52u+8u*(f.ball_cell/12u))<<8u);
    defender.y=static_cast<std::uint16_t>((84u+8u*(f.ball_cell%12u))<<8u);defender.status=0;
    s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((unsigned(p.x)<<8u)|17u),
        static_cast<std::uint16_t>((unsigned(p.y)<<8u)|211u),0x1234,0x5678,64,0};
    require(is_session_keeper_outcome_handoff(s),"Constructor is not a canonical keeper outcome handoff");
    validate_phase_session(s);return s;
}
MatchRuntimeState runtime(PhaseSessionState s,MatchTimingMode mode=MatchTimingMode::original_backed){
    MatchRuntimeState m{};m.session=std::move(s);m.mode=mode;m.ball_fraction=MatchBallFraction{17,211};
    m.retained_defense_action=std::uint8_t{1};m.random_values_known=mode==MatchTimingMode::original_backed;
    m.demo_rng=mode==MatchTimingMode::provisional_demo?1234567u:0u;
    return reload(m);
}
PhaseSessionState expected_area(const PhaseSessionState& before){
    auto input=before;input.ball_trajectory.reset();input.phase=Phase::keeper_interaction;
    validate_phase_session(input);return prepare_session_keeper_area(input);
}
MatchRuntimeState enter(const MatchRuntimeState& m){
    const auto before=bytes(m);const auto event=client_input(m,0,0,true);
    require(event.kind==MatchInputKind::tick && !event.held && !event.pressed,
        "Inside-area recovered keeper owner incorrectly requires presentation ACK");
    const auto result=step_match(m,event,MatchContent{});
    require(!result.unsupported,result.diagnostic.empty()?"Canonical keeper6 did not enter numeric area65":result.diagnostic.c_str());
    require(bytes(m)==before && result.events.empty(),"Area-first keeper reentry changed its source or emitted44/30/presentation");
    auto expected=m;expected.session=expected_area(m.session);expected.last_sequence=event.sequence;
    require(bytes(result.state)==bytes(expected),
        "Keeper area reentry changed time/RNG/XP/motions/fractions/history or missed its actual selector writes");
    require(result.state.session.phase==Phase::keeper_area_prepared && result.state.session.keeper_area &&
        result.state.session.keeper_area->selection_counter==255 && !result.state.session.ball_trajectory &&
        !result.state.session.shot_flight && !result.state.session.keeper_decision,
        "New area65 kept the consumed shot adapters or lost actual61A255");
    return reload(result.state);
}
void canonical_sources_validate_before_operations(){
    for(const auto p:points){auto s=recovered(p);const auto m=runtime(s);
        require(bytes(m.session)==bytes(s) && m.retained_defense_action==1 &&
            !m.session.special_move_context->prepared_strength32,
            "Canonical6 source did not retain its actual inactive history");}
}
void both_modes_use_area_first_without_any_content_or_ack(){
    for(const auto p:points)for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
        (void)enter(runtime(recovered(p),mode));
}
void stale_cell_selects_saved_cell_without_a_second_movement_or_selector(){
    for(const auto p:points)if(p.stale){const auto m=runtime(recovered(p));
        require(m.session.current.field.ball_cell!=field_cell_at(p.x,p.y),"Stale-cell fixture is accidentally coherent");
        const auto out=enter(m);const auto& f=out.session.current.field;
        require(f.ball_cell==6 && f.selected_defenders==1 &&
            out.session.scheduling->selected_ids[0]==static_cast<std::uint8_t>((p.side^11u)+1u),
            "8B55 did not consume stale5FE or lost the actual selected field defender");
        require(!is_session_keeper_outcome_handoff(out.session),"New65 still advertises the consumed keeper6 operation");
    }
}
MatchContent opening_content(std::uint8_t side){
    MatchContent c{};c.data=ShotContent{};c.data->action_menu=ActionMenuContent{};
    c.data->action_menu->titles[1]=23;c.data->action_menu->backgrounds[1]=41;
    c.data->area_defense_menu=AreaDefenseMenuContent{};
    c.data->area_defense_menu->field_icons=std::array<std::uint8_t,7>{};
    c.data->goal_area_keeper_cells=std::array<std::uint8_t,9>{};c.data->goal_area_keeper_cells->fill(239);
    c.data->field_encounter_comparison=FieldEncounterComparisonContent{};c.data->field_encounter_flow=FieldEncounterFlowContent{};
    const FieldEncounterPresentation p{static_cast<std::uint8_t>(side?0:64),0,std::uint8_t{1}};
    c.field_encounter_observation=FieldEncounterObservation{};c.field_encounter_observation->presentation=p;
    c.field_encounter_observation->random_values=std::array<std::uint8_t,2>{134,211};
    c.away_area_menu_observation=ClassicAwayAreaMenuObservation{p,std::uint8_t{0},std::array<std::uint8_t,4>{1,2,3,4}};
    return c;
}
void first_generic_opener_is_a_separate_strict_presentation_operation(){
    auto ready=std::make_unique<MatchRuntimeState>();
    auto content=std::make_unique<MatchContent>();
    auto scratch=std::make_unique<MatchContent>();
    auto out=std::make_unique<MatchStepResult>();
    for(const auto p:{points[0],points[3]}){
        *ready=enter(runtime(recovered(p)));const auto raw=bytes(*ready);*content=opening_content(p.side);
        *scratch=*content;scratch->field_encounter_observation.reset();scratch->away_area_menu_observation.reset();
        *out=step_match(*ready,client_input(*ready,0,0,true),*scratch);
        require(out->unsupported && out->events.empty() && bytes(out->state)==raw && bytes(*ready)==raw,
            "Strict65 opener invented its missing owning presentation or mutated on rejection");
        *scratch=*content;scratch->data.reset();
        *out=step_match(*ready,client_input(*ready,0,0,true),*scratch);
        require(out->unsupported && out->events.empty() && bytes(out->state)==raw,
            "Generic65 opener accepted missing content or partially changed the saved area state");
        *out=step_match(*ready,client_input(*ready,0,0,true),*content);
        require(!out->unsupported,out->diagnostic.empty()?"Separate generic65 menu did not open":out->diagnostic.c_str());
        require(out->state.session.phase==(p.side?Phase::keeper_area_defense_ready:Phase::human_action_menu) &&
            out->state.retained_defense_action==ready->retained_defense_action,
            "Generic opener repeated recovery or discarded physical043D");
        (void)reload(out->state);
    }
}
void legacy_and_nonarea_sources_do_not_acquire_this_area_operation(){
    const auto empty_c=std::make_unique<MatchContent>();
    auto s=std::make_unique<MatchRuntimeState>();
    auto out=std::make_unique<MatchStepResult>();
    auto phase_tmp=std::make_unique<PhaseSessionState>();
    for(const auto p:{points[0],points[3]}){
        *s=runtime(recovered(p,false));const auto raw=bytes(*s);
        const auto old_event=client_input(*s,0,0,true);
        require(old_event.kind==MatchInputKind::presentation_complete,"NoLIFE keeper6 silently acquired the new neutral-tick contract");
        *out=step_match(*s,old_event,*empty_c);
        require(out->unsupported && out->events.empty() && bytes(out->state)==raw && bytes(*s)==raw,
            "Empty-content legacy keeper6 changed its established unsupported boundary");
        *phase_tmp=recovered(p);auto& f=phase_tmp->current.field;f.ball_x=116;f.ball_y=148;
        auto& owner=f.motion[field_motion_index(f.ball_owner)];owner.x=116u<<8;owner.y=148u<<8;
        phase_tmp->ball_trajectory->x=static_cast<std::uint16_t>((116u<<8)|17u);
        phase_tmp->ball_trajectory->y=static_cast<std::uint16_t>((148u<<8)|211u);
        require(!in_field_goal_area(f.ball_x,f.ball_y),"Nonarea source is accidentally inside the geometry gate");
        validate_phase_session(*phase_tmp);*s=runtime(*phase_tmp);const auto before=bytes(*s);
        auto tick=client_input(*s,0,0,true);tick.kind=MatchInputKind::tick;
        *out=step_match(*s,tick,*empty_c);
        require(out->unsupported && out->events.empty() && bytes(out->state)==before,
            "Out-of-area keeper6 acquired an unproved area65 side effect");
    }
}
void malformed_inputs_and_wrong_events_are_atomic(){
    const auto m=runtime(recovered(points[0]));const auto raw=bytes(m);
    for(const bool buttons:{false,true}){
        auto event=client_input(m,0,0);event.kind=buttons?MatchInputKind::tick:MatchInputKind::presentation_complete;
        if(buttons){event.held=128;event.pressed=128;}
        const auto out=step_match(m,event,MatchContent{});
        require(out.unsupported && out.events.empty() && bytes(out.state)==raw && bytes(m)==raw,
            "Invalid keeper reentry input committed partial state");
    }
    auto bad=m.session;bad.current.field.ball_owner=11;
    rejects([&]{validate_phase_session(bad);});std::ostringstream output(std::ios::binary);output<<"unchanged";
    rejects([&]{write_phase_session(output,bad);});require(output.str()=="unchanged","Invalid owner writer emitted partial bytes");
}
void movement_retires_only_actual32_knownness_before_saved6(){
    auto c=std::make_unique<ShotContent>();c->movement=FieldPhaseContent{};c->movement->profiles.speeds.resize(1);
    c->movement->geometry.direction_thresholds.fill(65535);
    auto s=std::make_unique<PhaseSessionState>();
    auto out=std::make_unique<AreaShotRecoveryResult>();
    for(const bool life:{false,true})for(const bool known:{false,true}){
        *s=recovered(points[0],life);s->phase=Phase::keeper_punch_recovery;s->current.field.elapsed=1;
        for(auto& motion:s->current.field.motion)motion.status=0;
        if(known)s->special_move_context->prepared_strength32=std::uint16_t{224};
        validate_phase_session(*s);const auto before=bytes(*s);
        *out=advance_session_keeper_recovery(*s,*c,9);const auto& after=out->recovery.state;
        require(after.phase==Phase::recovered_owner && !out->restart && bytes(*s)==before,
            "Actual keeper58 movement did not produce canonical saved6 atomically");
        require(after.special_move_context && after.special_move_context->prepared_strength32==
            (life?std::optional<std::uint16_t>{}:s->special_move_context->prepared_strength32) &&
            after.special_move_context->defense_subtype43e==s->special_move_context->defense_subtype43e &&
            after.special_move_context->defense_effect445==s->special_move_context->defense_effect445 &&
            after.special_move_context->move_cost43f==s->special_move_context->move_cost43f && after.action->power==s->action->power,
            "C606 did not retire LIFE32 knownness or discarded unrelated cost/effect/subtype/power history");
        (void)reload(runtime(after));
    }
}
HumanDefenseChoices punch_history(){
    HumanDefenseChoices h{};h.actions={4,3,255,244,6};h.subtypes={255,128,127,0,244};return h;
}
bool same_low(const std::optional<MatchBallFraction>& a,const std::optional<MatchBallFraction>& b){
    return bool(a)==bool(b) && (!a || (a->x==b->x && a->y==b->y));
}
void punch_history_is(const MatchRuntimeState& m,bool life){
    require(bool(m.session.human_defense_choices)==life && m.retained_defense_action==1,
        "Keeper punch changed HDC knownness or independent physical043D");
    if(life){const auto h=punch_history();require(m.session.human_defense_choices->actions==h.actions &&
        m.session.human_defense_choices->subtypes==h.subtypes,"Keeper punch changed all-ten retained HDC bytes or fifth choice");}
}
MatchRuntimeState punch_source(Point p,bool life,std::optional<MatchBallFraction> low){
    auto s=recovered(p,life);s.phase=Phase::keeper_punch_recovery;s.current.field.elapsed=1;
    s.special_move_context->prepared_strength32=std::uint16_t{224};
    for(auto& motion:s.current.field.motion)motion.status=0;
    if(life)s.human_defense_choices=punch_history();
    // These are explicit lower-boundary observations. Current LOW never
    // comes from a recovered carrier's independent31/29 motion fractions.
    if(low){s.ball_trajectory->x=static_cast<std::uint16_t>((s.ball_trajectory->x&0xff00u)|low->x);
        s.ball_trajectory->y=static_cast<std::uint16_t>((s.ball_trajectory->y&0xff00u)|low->y);}
    validate_phase_session(s);
    MatchRuntimeState m{};m.session=std::move(s);m.mode=MatchTimingMode::provisional_demo;m.demo_rng=1234567u;
    m.random_values_known=false;m.last_sequence=73;m.ball_fraction=low;m.retained_defense_action=std::uint8_t{1};
    const auto before=bytes(m);const auto out=reload(m);punch_history_is(out,life);
    require(bytes(out)==before && same_low(out.ball_fraction,low),"Keeper58 constructor/codec normalized explicit LOW knownness");
    return out;
}
MatchContent punch_content(){
    MatchContent c{};c.data=ShotContent{};c.data->movement=FieldPhaseContent{};
    c.data->movement->profiles.speeds.resize(1);c.data->movement->geometry.direction_thresholds.fill(65535);return c;
}
void punch_return_preserves_observed_low(const MatchRuntimeState& m,bool life){
    punch_history_is(m,life);validate_phase_session(m.session);const auto before=bytes(m);
    const auto c=std::make_unique<MatchContent>(punch_content());
    const auto event=client_input(m,0,0,true);
    require(event.kind==MatchInputKind::presentation_complete && event.sequence==m.last_sequence+1 && !event.held && !event.pressed,
        "Public provisional keeper58 input did not request its actual prepared ACK");
    const auto result=std::make_unique<MatchStepResult>(step_match(m,event,*c));
    require(!result->unsupported,result->diagnostic.empty()?"Public keeper58 ACK did not complete punch recovery":result->diagnostic.c_str());
    require(bytes(m)==before && result->events.empty() && result->state.last_sequence==event.sequence &&
        result->state.session.phase==Phase::recovered_owner,"Keeper58 ACK mutated its predecessor, repeated presentation or skipped saved6");
    const auto& out=result->state;const auto& s=out.session;const auto& old=m.session;
    const auto moved=advance_field_phase(old.current.field,c->data->field_players,*c->data->movement).state;
    punch_history_is(out,life);
    require(s.special_move_context->prepared_strength32==
        (life?std::optional<std::uint16_t>{}:old.special_move_context->prepared_strength32),
        "Keeper punch C606 retained overwritten strength32 knowledge or changed legacy context transport");
    require(same_low(out.ball_fraction,life?m.ball_fraction:std::optional<MatchBallFraction>{}),
        "Keeper58-to6 retired LIFE LOW knowledge, fabricated unknown LOW or changed legacy cleanup");
    require(s.current.field.ball_x==old.current.field.ball_x && s.current.field.ball_y==old.current.field.ball_y &&
        s.current.field.ball_cell==old.current.field.ball_cell && !s.current.field.elapsed &&
        s.current.clock.remaining==old.current.clock.remaining && s.current.clock.extra_time==old.current.clock.extra_time &&
        s.current.clock.flags==old.current.clock.flags && s.current.clock.script_flags==old.current.clock.script_flags &&
        s.current.clock.ball_mode==old.current.clock.ball_mode && out.demo_rng==m.demo_rng &&
        s.current.field.random_first==moved.random_first && s.current.field.random_second==moved.random_second &&
        s.action->power==old.action->power && s.special_move_context->move_cost43f==old.special_move_context->move_cost43f &&
        s.special_move_context->defense_subtype43e==old.special_move_context->defense_subtype43e &&
        s.special_move_context->defense_effect445==old.special_move_context->defense_effect445 &&
        s.experience->totals==old.experience->totals,
        "Keeper punch repeated jitter/clock/preparation/reward work or differed from one actual C606 input transformation");
    for(unsigned id=0;id<s.current.field.roster.size();++id)
        require(s.current.field.roster[id].stamina==old.current.field.roster[id].stamina,"Keeper punch charged stamina again");
    const auto restored=std::make_unique<MatchRuntimeState>(reload(out));punch_history_is(*restored,life);
    require(same_low(restored->ball_fraction,out.ball_fraction) && bytes(*restored)==bytes(out),
        "Keeper punch LOW/fifth HDC/043D changed through both codecs");
}
void public_life_punch_retains_varied_current_low(){
    auto m=std::make_unique<MatchRuntimeState>();
    for(const auto p:{points[0],points[3]})for(const auto low:{MatchBallFraction{17,211},MatchBallFraction{92,147},MatchBallFraction{0,255}})
        {*m=punch_source(p,true,low);punch_return_preserves_observed_low(*m,true);}
}
void public_life_punch_does_not_establish_missing_low(){
    auto m=std::make_unique<MatchRuntimeState>();
    for(const auto p:{points[0],points[3]}){
        *m=punch_source(p,true,{});
        require(!m->ball_fraction && m->session.ball_trajectory && (m->session.ball_trajectory->x&255u)==17 &&
            (m->session.ball_trajectory->y&255u)==211,"Unknown-LOW fixture did not retain independent old shot transport");
        punch_return_preserves_observed_low(*m,true);
    }
}
void public_no_life_punch_keeps_legacy_unknown_result(){
    auto m=std::make_unique<MatchRuntimeState>();
    for(const auto p:{points[0],points[3]}){*m=punch_source(p,false,MatchBallFraction{17,211});punch_return_preserves_observed_low(*m,false);}
}
void public_punch_errors_and_sequence_are_atomic(){
    const auto m=std::make_unique<MatchRuntimeState>(punch_source(points[0],true,MatchBallFraction{92,147}));
    const auto before=bytes(*m);const auto c=std::make_unique<MatchContent>(punch_content());
    const auto event=client_input(*m,0,0,true);
    auto missing=std::make_unique<MatchContent>();
    auto out=std::make_unique<MatchStepResult>();
    for(unsigned which=0;which<3;++which){
        auto bad_event=event;*missing=*c;
        if(which==0)bad_event.kind=MatchInputKind::action;
        else if(which==1)bad_event.sequence=m->last_sequence;
        else missing->data->movement.reset();
        *out=step_match(*m,bad_event,*missing);
        require(out->unsupported && out->events.empty() && bytes(out->state)==before && bytes(*m)==before,
            "Wrong keeper58 event, sequence or missing movement partially committed LOW/history or sequence");
    }
}
}
int main(){
    const std::pair<const char*,void(*)()> tests[]{
        {"sources",canonical_sources_validate_before_operations},
        {"public_area_first",both_modes_use_area_first_without_any_content_or_ack},
        {"stale_cell",stale_cell_selects_saved_cell_without_a_second_movement_or_selector},
        {"separate_opener",first_generic_opener_is_a_separate_strict_presentation_operation},
        {"legacy_nonarea",legacy_and_nonarea_sources_do_not_acquire_this_area_operation},
        {"atomic",malformed_inputs_and_wrong_events_are_atomic},
        {"movement32",movement_retires_only_actual32_knownness_before_saved6},
        {"punch_low_known",public_life_punch_retains_varied_current_low},
        {"punch_low_unknown",public_life_punch_does_not_establish_missing_low},
        {"punch_low_legacy",public_no_life_punch_keeps_legacy_unknown_result},
        {"punch_low_atomic",public_punch_errors_and_sequence_are_atomic}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
