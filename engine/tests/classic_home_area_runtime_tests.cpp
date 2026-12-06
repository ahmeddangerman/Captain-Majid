#include "captain/classic_home_pass_target_session.hpp"
#include "captain/home_area_shot_session.hpp"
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
const MatchContentIdentity identity=match_content_identity("synthetic-home-area-runtime",{},{});
std::string bytes(const MatchRuntimeState& m){std::ostringstream out(std::ios::binary);write_match_save(out,m,identity);return out.str();}
MatchRuntimeState reload(MatchRuntimeState m){
    std::ostringstream phase(std::ios::binary);write_phase_session(phase,m.session);
    std::istringstream in_phase(phase.str(),std::ios::binary);m.session=load_phase_session(in_phase);
    std::ostringstream again(std::ios::binary);write_phase_session(again,m.session);
    require(again.str()==phase.str(),"Home area session reload changed bytes");
    const auto raw=bytes(m);std::istringstream in(raw,std::ios::binary);const auto restored=load_match_save(in,identity);
    require(bytes(restored)==raw,"Home area match reload changed bytes");return restored;
}
MatchRuntimeState source(bool special=true,bool keeper=true){
    MatchRuntimeState m{};auto& s=m.session;s.phase=FieldSessionPhase::ordinary_human_pass_confirmed;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{1,1,0,42,17,153,7,91};s.recovery=RecoveryContext{12,0,0,1,0,221};
    s.control=ControlContext{9,64,3,88,123,7,0};s.scheduling=SchedulingContext{4,1,0,{12,77,88,99,254}};
    s.experience=ExperienceState{};s.experience->totals[10]=376;s.score=MatchScoreContext{2,1,199};
    auto& f=s.current.field;f.side=0;f.ball_owner=6;f.ball_x=196;f.ball_y=124;
    f.ball_cell=field_cell_at(196,124);f.selected_defenders=1;f.random_first=134;f.random_second=214;
    for(auto& p:f.roster)p={2,0,120};f.roster[6].type=1;
    for(auto& p:f.motion)p={static_cast<std::uint16_t>((196u<<8u)|17u),static_cast<std::uint16_t>((124u<<8u)|211u),77,0};
    s.current.clock={137,2,128,0,129};s.human_pass_cursor=f.ball_cell;
    s.ordinary_pass_candidates=OrdinaryPassCandidateContext{};s.ordinary_pass_recipient=std::uint8_t{255};
    s.keeper_area=KeeperAreaContext{};s.area_defender_cursor=255;s.area_sequence_result=197;
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={4,3,255,255,6};
    s.human_defense_choices->subtypes={1,2,3,4,154};
    if(special){s.special_move_context=SpecialMoveSessionContext{};auto& c=*s.special_move_context;
        c.story_stage2b=std::uint8_t{3};c.flags448=std::uint8_t{129};c.cursor622=std::uint8_t{255};
        c.defense_effect445=std::uint8_t{169};c.defense_subtype43e=std::uint8_t{129};c.move_cost43f=std::uint16_t{77};}
    if(keeper){s.keeper_menu_action=std::uint8_t{8};m.retained_defense_action=std::uint8_t{8};}
    m.ball_fraction=MatchBallFraction{17,211};m.random_values_known=true;
    validate_saved_classic_home_pass_target(s);return reload(m);
}
MatchContent content(){
    MatchContent c{};c.data=ShotContent{};auto& d=*c.data;
    d.field_encounter_comparison=FieldEncounterComparisonContent{};d.field_encounter_flow=FieldEncounterFlowContent{};
    d.field_players.ordinary.fill(0);d.field_players.skills.resize(1);d.field_players.skills[0].fill(7);
    d.attack.skill_selectors[1]={2,3,4};d.attack.moves[1]={{11,0,20,0}};d.attack.strength_curve.fill(35);
    d.ai_area_choice=AiAreaChoiceContent{};d.ai_area_choice->cells[0]={17,0};
    d.home_area_defense_profile_rows=std::vector<std::uint8_t>(120,0);
    d.ai_pass_defense=AiPassDefenseContent{};d.ai_pass_defense->rows.resize(1);d.ai_pass_defense->rows[0].fill(0);
    auto rules=std::make_shared<SpecialMoveContent>();rules->predicates={29,41,4,4,201,8};
    rules->dispatch={{0,1,2,3},{4,5,6},65,0};rules->home_keeper.action=2;d.special_moves=rules;
    d.movement=FieldPhaseContent{};d.movement->profiles.speeds.push_back({0,0});
    d.movement->geometry.direction_thresholds.fill(65535);
    for(auto& row:d.movement->targets.on_ball)row.fill(240);for(auto& row:d.movement->targets.off_ball)row.fill(240);
    c.field_encounter_observation=FieldEncounterObservation{};
    c.field_encounter_observation->random_values=std::array<std::uint8_t,2>{134,214};return c;
}
MatchRuntimeState prepare(const MatchRuntimeState& input,const MatchContent& c){
    const auto before=bytes(input);const auto out=step_match(input,client_input(input,0,0),c);
    require(!out.unsupported,out.diagnostic.empty()?"Valid332 preparation was unsupported":out.diagnostic.c_str());
    const auto& s=out.state.session;
    require(s.phase==FieldSessionPhase::keeper_area_attack_prepared && s.action->action==1 && s.action->menu_route==1 &&
        s.current.field.roster[6].stamina==100 && s.current.field.roster[12].stamina==120 &&
        s.special_move_context && s.special_move_context->move_cost43f==20 && s.special_move_context->prepared_strength32==35,
        "Confirmed area pass did not prepare actual action1/cost exactly once");
    require(s.keeper_menu_action==5 && out.state.retained_defense_action==5 && s.human_defense_choices->actions[0]==5 &&
        s.human_defense_choices->subtypes[0]==0 && s.special_move_context->defense_subtype43e==0,
        "Selector2's actual043D/43E writes disagree with saved inner/outer ownership");
    require(s.current.clock.remaining==137 && s.experience->totals==input.session.experience->totals &&
        s.area_ai_target && s.area_ai_target->recipient==255 && s.area_ai_target->cell==input.session.current.field.ball_cell &&
        !s.human_pass_cursor && !s.ordinary_pass_candidates && !s.ordinary_pass_recipient && bytes(input)==before,
        "Preparation repeated clock/XP/target setup or mutated its source");
    auto restored=reload(out.state);const auto duplicate=step_match(restored,client_input(restored,0,0),c);
    require(duplicate.state.session.current.field.roster[6].stamina==100,"Next boundary repeated action1 energy debit");
    return restored;
}
void known_history_is_replaced_only_by_actual_selector_writes(){(void)prepare(source(),content());}
void absent_special_context_is_established_without_fabricated_bytes(){
    for(bool keeper:{false,true}){
        const auto out=prepare(source(false,keeper),content());const auto& s=*out.session.special_move_context;
        require(s.story_stage2b==3 && !s.flags448 && !s.cursor622 && !s.defense_effect445,
            "Preparation fabricated unrelated unknown physical aliases");
    }
}
void missing_consumers_reject_atomically_before_any_debit(){
    auto input=std::make_unique<MatchRuntimeState>(source());const auto before=bytes(*input);
    auto base_c=std::make_unique<MatchContent>(content());
    (void)prepare(*input,*base_c);
    auto c=std::make_unique<MatchContent>();
    auto out=std::make_unique<MatchStepResult>();
    for(unsigned which=0;which<4;++which){*c=*base_c;
        if(which==0)c->data->ai_pass_defense.reset();if(which==1)c->data->home_area_defense_profile_rows.reset();
        if(which==2)c->data->ai_area_choice.reset();if(which==3)c->data->attack.moves[1].clear();
        *out=step_match(*input,client_input(*input,0,0),*c);
        require(out->unsupported && bytes(out->state)==before && bytes(*input)==before,
            "Missing consumed home-pass content partially changed history, energy or sequence");
    }
}
void terminal_pass_result4_hands_off_without_a_shot_surrogate(){
    auto c=std::make_unique<MatchContent>(content());
    auto m=std::make_unique<MatchRuntimeState>(prepare(source(),*c));
    auto& s=m->session;
    // A declared valid numeric terminal boundary tests its owning dispatch,
    // not a new original comparison/result-generation claim.
    s.phase=FieldSessionPhase::keeper_area_terminal_result;s.area_defender_cursor=0;s.area_sequence_result=4;
    s.recovery->opposing_player=12;s.human_defense_choices->actions[0]=3;s.human_defense_choices->subtypes[0]=0;
    s.keeper_menu_action=std::uint8_t{3};m->retained_defense_action=std::uint8_t{3};
    s.area_contact=AreaContactContext{0,3,0,0,57,20,36,9,130,4,false};
    s.special_move_context->prepared_strength32=std::uint16_t{57};s.special_move_context->move_cost43f=std::uint16_t{20};
    s.special_move_context->defense_effect445=std::uint8_t{0};s.special_move_context->defense_subtype43e=std::uint8_t{0};
    *m=reload(*m);const auto old_xp=m->session.experience->totals;const auto old_clock=m->session.current.clock.remaining;
    auto dispatched=std::make_unique<decltype(dispatch_home_area_shot(m->session,*c->data,std::uint8_t{0}))>(
        dispatch_home_area_shot(m->session,*c->data,std::uint8_t{0}));
    require(dispatched->state.phase==FieldSessionPhase::field_restart_pending &&
        dispatched->state.action->action==1 && dispatched->state.experience->totals==old_xp &&
        dispatched->state.current.clock.remaining==old_clock,"Area pass foul did not retain its actual terminal result");
    m->session=std::move(dispatched->state);dispatched.reset();
    *m=reload(*m);
    auto out=std::make_unique<MatchStepResult>(step_match(*m,client_input(*m,0,0),*c));
    require(!out->unsupported,(std::string("Area pass foul restart: ")+out->diagnostic).c_str());
    require(!out->unsupported && out->state.session.phase==FieldSessionPhase::restart_options_pending &&
        out->state.session.boundary_restart && !out->state.session.keeper_area && !out->state.session.area_contact &&
        !out->state.session.area_ai_target && out->state.session.human_defense_choices &&
        out->state.session.area_sequence_result==4 && out->state.session.keeper_menu_action==3 &&
        out->state.retained_defense_action==3 && out->state.session.experience->totals==old_xp &&
        out->state.session.current.clock.remaining==old_clock,"Area pass foul retained logical area owners or lost physical history");
    (void)reload(out->state);
}
void initial_pass_keeper_catch_uses_the_away_keeper_observation_for_its_outlet(){
    auto m=std::make_unique<MatchRuntimeState>(source());auto& s=m->session;
    s.phase=FieldSessionPhase::keeper_possession;s.current.field.side=11;s.current.field.ball_owner=11;
    s.current.field.ball_x=180;s.current.field.ball_y=121;s.current.field.ball_cell=field_cell_at(180,121);
    s.current.field.selected_defenders=1;s.current.field.elapsed=0;s.scheduling->selected_ids[0]=11;
    s.current.field.keepers[1].penalty_duration=196;s.current.field.keepers[1].stun=5;
    s.area_defender_cursor=0;s.area_sequence_result=3;s.recovery->opposing_player=11;s.recovery->attack_subtype=128;
    s.human_defense_choices->actions[0]=3;s.human_defense_choices->subtypes[0]=0;
    s.human_pass_cursor.reset();s.ordinary_pass_candidates.reset();s.ordinary_pass_recipient.reset();
    s.area_ai_target=PhaseSessionState::AreaAiTarget{255,221,20};s.keeper_area=KeeperAreaContext{255};
    s.area_contact=AreaContactContext{0,3,0,0,57,20,36,9,130,3,false};
    s.special_move_context->prepared_strength32.reset();s.special_move_context->move_cost43f=std::uint16_t{20};
    s.special_move_context->defense_effect445=std::uint8_t{0};s.special_move_context->defense_subtype43e=std::uint8_t{0};
    s.keeper_menu_action=std::uint8_t{3};m->retained_defense_action=std::uint8_t{3};*m=reload(*m);
    auto c=std::make_unique<MatchContent>(content());c->boundary_restart_observation=BoundaryRestartObservation{};
    c->boundary_restart_observation->away_keeper_y=std::uint8_t{117};
    const auto before=bytes(*m);
    auto out=std::make_unique<MatchStepResult>(step_match(*m,client_input(*m,0,0),*c));
    require(!out->unsupported,(std::string("Initial pass keeper outlet: ")+out->diagnostic).c_str());
    require(out->state.session.phase==FieldSessionPhase::keeper_outlet_pending && out->state.session.boundary_restart &&
        out->state.session.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet &&
        out->state.session.current.field.ball_x==196 && out->state.session.current.field.ball_y==117 &&
        out->state.session.action->action==1 && !out->state.session.action->auxiliary &&
        !out->state.session.current.field.keepers[1].stun && out->state.session.area_contact->result==3 &&
        out->state.session.human_defense_choices->subtypes[4]==154 && bytes(*m)==before,
        "Initial pass catch used a home keeper coordinate, lost history or repeated preparation");
    (void)reload(out->state);
    c->boundary_restart_observation->away_keeper_y.reset();
    *out=step_match(*m,client_input(*m,0,0),*c);
    require(out->unsupported.has_value() && bytes(out->state)==before && bytes(*m)==before,
        "Strict initial catch guessed an unobserved keeper Y");
}
void own_area_clearance_clears_stale_defender_cursor(){
    auto m=std::make_unique<MatchRuntimeState>(source());
    auto& s=m->session;
    s.phase=FieldSessionPhase::attack_choice_pending;
    s.action->action=4;s.action->menu_route=2;
    s.saved_ball_flight_flag=0;
    s.area_defender_cursor=1;
    s.area_sequence_result=255;
    s.area_ai_target.reset();
    s.human_pass_cursor.reset();
    s.ordinary_pass_candidates.reset();
    s.ordinary_pass_recipient.reset();
    auto& f=s.current.field;
    f.ball_x=60;f.ball_y=124;f.ball_cell=field_cell_at(60,124);
    for(auto& p:f.motion){
        p.x=static_cast<std::uint16_t>(60u<<8u);
        p.y=static_cast<std::uint16_t>(124u<<8u);
    }
    *m=reload(*m);
    auto c=std::make_unique<MatchContent>(content());
    c->data->attack.skill_selectors[4]={2,3,4};
    c->data->attack.moves[4]={{11,0,20,0}};
    auto out=std::make_unique<MatchStepResult>(step_match(*m,client_input(*m,0,0),*c));
    require(!out->unsupported,(std::string("Own-area clearance failed: ")+out->diagnostic).c_str());
    require(out->state.session.phase==FieldSessionPhase::keeper_area_attack_prepared &&
        out->state.session.area_defender_cursor==0,
        "Own-area clearance retained stale nonzero area_defender_cursor");
    (void)reload(out->state);
}
}
int main(){
    const std::pair<const char*,void(*)()> tests[]={
        {"known_alias",known_history_is_replaced_only_by_actual_selector_writes},
        {"unknown_context",absent_special_context_is_established_without_fabricated_bytes},
        {"missing_atomic",missing_consumers_reject_atomically_before_any_debit},
        {"result4_handoff",terminal_pass_result4_hands_off_without_a_shot_surrogate},
        {"initial_catch_outlet",initial_pass_keeper_catch_uses_the_away_keeper_observation_for_its_outlet},
        {"own_area_clearance_cursor",own_area_clearance_clears_stale_defender_cursor}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
