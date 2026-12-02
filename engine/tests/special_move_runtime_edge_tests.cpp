#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/special_move_phase.hpp"
#include "captain/defender_selection.hpp"
#include "captain/general_pass_session.hpp"
#include "captain/boundary_restart_session.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using namespace captain;
void require(bool value,const std::string& why){if(!value)throw std::runtime_error(why);}
MatchContent content() {
    MatchContent c{};c.data=ShotContent{};auto& d=*c.data;
    d.field_encounter_comparison=FieldEncounterComparisonContent{};d.field_encounter_flow=FieldEncounterFlowContent{};
    d.field_players.skills.resize(1);d.field_players.skills[0].fill(20);
    for(auto* table:{&d.attack,&d.defense}) {
        for(auto& selectors:table->skill_selectors)selectors.fill(1);
        table->strength_curve.fill(30);
        for(auto& moves:table->moves)moves.resize(4,FieldDefenseMove{11,0,80,0});
    }
    d.attack.moves[0][3]={138,0,200,32};d.attack.moves[1][3]={55,0,40,40};d.attack.moves[2][0]={67,0,80,40};
    auto rules=std::make_shared<SpecialMoveContent>();rules->predicates.flag449_mask=1;rules->predicates.flag448_mask=1;
    rules->dispatch={{0,1,2,3},{4,5,6},127,0};rules->home_keeper.action=2;
    rules->types[2].first_slot_kind=SpecialMoveFirstSlotKind::field_shot_list;
    rules->types[2].slots[0]={{3,{},SpecialMovePredicateKind::always,{}}};
    rules->types[2].slots[1]={{3,{},SpecialMovePredicateKind::always,{}}};d.special_moves=rules;
    d.action_menu=ActionMenuContent{};
    return c;
}
std::string bytes(const MatchRuntimeState& s) {
    MatchContentIdentity identity{};identity[0]=47;std::ostringstream out(std::ios::binary);write_match_save(out,s,identity);return out.str();
}
MatchRuntimeState reload(const MatchRuntimeState& s) {
    validate_phase_session(s.session);
    const auto expected=bytes(s);MatchContentIdentity identity{};identity[0]=47;
    std::istringstream input(expected,std::ios::binary);auto restored=load_match_save(input,identity);
    require(bytes(restored)==expected,"Runtime edge fixture changed full-save bytes on reload");
    std::ostringstream phase(std::ios::binary);write_phase_session(phase,restored.session);
    std::istringstream encoded(phase.str(),std::ios::binary);restored.session=load_phase_session(encoded);
    require(bytes(restored)==expected,"Runtime edge fixture changed after decoded phase continuation");return restored;
}
MatchRuntimeState source(std::uint8_t action=0,std::uint16_t stamina=300) {
    MatchRuntimeState m{};m.mode=MatchTimingMode::original_backed;auto& s=m.session;auto& f=s.current.field;
    s.phase=FieldSessionPhase::attack_choice_pending;f.ball_owner=6;f.ball_x=108;f.ball_y=120;
    f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.random_first=64;f.random_second=91;
    for(auto& p:f.roster)p={2,0,300};f.roster[6].stamina=stamina;
    for(auto& p:f.motion){p.x=108u<<8;p.y=120u<<8;}
    s.current.clock.remaining=157;s.action=ActionContext{};s.action->action=action;s.action->power=17;
    s.recovery=RecoveryContext{};s.control=ControlContext{};s.control->controlled_player=1;
    s.scheduling=SchedulingContext{};s.experience=ExperienceState{};s.score=MatchScoreContext{};
    s.special_move_context=SpecialMoveSessionContext{};auto& context=*s.special_move_context;
    context.cursor622=std::uint8_t{9};context.move_cost43f=std::uint16_t{77};
    context.prepared_strength32=std::uint16_t{83};context.defense_effect445=std::uint8_t{97};
    m.ball_fraction=MatchBallFraction{17,211};return reload(m);
}
MatchStepResult accepted(const MatchRuntimeState& s,const MatchContent& c,std::uint8_t pressed=0,bool presented=false) {
    const auto result=step_match(s,client_input(s,pressed,pressed,presented),c);
    require(!result.unsupported,"Valid runtime edge step rejected at phase "+std::to_string(static_cast<unsigned>(s.session.phase))+
        " sequence "+std::to_string(s.last_sequence)+": "+result.diagnostic);
    auto next=result;next.state=reload(next.state);return next;
}
MatchRuntimeState tick(const MatchRuntimeState& s,const MatchContent& c,std::uint8_t pressed=0){return accepted(s,c,pressed).state;}
MatchContent presentation(const MatchContent& c) {
    auto observed=c;observed.field_encounter_observation=FieldEncounterObservation{};
    observed.field_encounter_observation->presentation=FieldEncounterPresentation{0,0,std::nullopt};return observed;
}
MatchContent random(const MatchContent& c) {
    auto observed=c;observed.field_encounter_observation=FieldEncounterObservation{};
    observed.field_encounter_observation->random_values=std::array<std::uint8_t,2>{64,91};return observed;
}
void rejected_atomic(const MatchRuntimeState& s,const MatchInput& input,const MatchContent& c) {
    const auto before=bytes(reload(s));const auto failed=step_match(s,input,c);
    require(failed.unsupported.has_value(),"Unsupported runtime operation was accepted");
    require(bytes(failed.state)==before && bytes(s)==before,"Rejected runtime operation changed CMJMATCH bytes");
}
unsigned scripts(const MatchStepResult& result,std::uint8_t id) {
    unsigned count=0;for(const auto& e:result.events)if(e.presentation.kind==ControlPresentationKind::script && e.presentation.id==id)++count;return count;
}
void cancel_returns_to_the_outer_menu_without_loading_or_energy() {
    const auto c=content();const auto initial=source();const auto before=bytes(initial);
    auto m=tick(initial,c);m=tick(m,c,68);
    require(m.session.special_move_context->menu->chooser.result==128,"Cancel did not return original raw128");
    m=tick(m,c);require(m.session.special_move_context->menu->stage==SpecialMoveMenuStage::canceled,"Cancel ran an inspection");
    m=tick(m,c);
    require(m.session.phase==FieldSessionPhase::human_action_menu && !m.session.special_move_context->menu &&
        m.session.current.field.roster[6].stamina==300 && m.session.special_move_context->move_cost43f==77 &&
        m.session.special_move_context->prepared_strength32==83,"Cancel lost outer retry or changed energy/loader bytes");
    m=tick(m,c,129);require(m.session.phase==FieldSessionPhase::attack_choice_pending,"Actual outer direction/Z did not retry choice");
    m=tick(m,c);require(m.session.special_move_context->menu->stage==SpecialMoveMenuStage::choosing &&
        m.session.current.field.roster[6].stamina==300 && m.session.special_move_context->move_cost43f==77,"Retry loaded or charged before confirmation");
    require(bytes(initial)==before,"Cancel flow mutated its original source");
}
void shortage_emits_one61_then_acknowledges_one_retry() {
    const auto c=content();auto m=tick(source(0,100),c);m=tick(m,c,132);
    const auto denied=accepted(m,c);require(scripts(denied,61)==1,"Shortage did not request exactly one script61");m=denied.state;
    require(m.session.special_move_context->menu->stage==SpecialMoveMenuStage::denied &&
        m.session.special_move_context->move_cost43f==200 && m.session.action->move_effect==138 &&
        m.session.action->move_flags==4 && m.session.current.field.roster[6].stamina==100,"Denied selection discarded raw loader fields or debited energy");
    rejected_atomic(m,{MatchInputKind::tick,m.last_sequence+1},c);
    const auto retried=accepted(m,presentation(c));require(!scripts(retried,61),"ACK repeated script61");m=retried.state;
    require(m.session.phase==FieldSessionPhase::human_action_menu && !m.session.special_move_context->menu &&
        m.session.recovery->attack_subtype==3 && m.session.special_move_context->move_cost43f==200 &&
        m.session.action->move_flags==4 && m.session.current.field.roster[6].stamina==100,"Shortage ACK lost retry/raw fields");
    rejected_atomic(m,{MatchInputKind::presentation_complete,m.last_sequence+1},c);
    m=tick(m,c,129);m=tick(m,c);
    require(m.session.special_move_context->menu->stage==SpecialMoveMenuStage::choosing &&
        m.session.current.field.roster[6].stamina==100 && m.session.special_move_context->move_cost43f==200,"Retry repeated debit or discarded stale cost");
}
void empty_catalog_preserves_cursor_and_has_no_chooser_poll() {
    auto c=content();auto rules=std::make_shared<SpecialMoveContent>(*c.data->special_moves);
    rules->types[2].first_slot_kind=SpecialMoveFirstSlotKind::empty;rules->types[2].slots[0].clear();c.data->special_moves=rules;
    for(const bool known:{false,true}) {
        auto m=source();if(!known)m.session.special_move_context->cursor622.reset();m=reload(m);
        const auto cursor=m.session.special_move_context->cursor622;m=tick(m,c);
        require(!m.session.special_move_context->menu->uses_chooser &&
            m.session.special_move_context->menu->stage==SpecialMoveMenuStage::raw_returned &&
            m.session.special_move_context->cursor622==cursor,"Empty catalog invented chooser/cursor writes");
        bool rejected=false;try{(void)poll_session_special_move_menu(m.session,128);}catch(const std::invalid_argument&){rejected=true;}
        require(rejected,"Bypassed catalog accepted a chooser poll");m=tick(m,c);
        require(!m.session.special_move_context->menu->uses_chooser && m.session.special_move_context->move_cost43f==80 &&
            m.session.special_move_context->cursor622==cursor && m.session.current.field.roster[6].stamina==300,"Ordinary inspection wrote622 or energy");
    }
}
void unopposed_dribble_skips_catalog_and_loader_before_preparation() {
    auto c=content();auto rules=std::make_shared<SpecialMoveContent>(*c.data->special_moves);
    rules->predicates.excluded_route=13;rules->predicates.minimum_story=201;
    rules->types[2].slots[2]={{3,{},SpecialMovePredicateKind::route_story_or_flag448,{}}};c.data->special_moves=rules;
    const auto original=source(2);const auto initial=bytes(original);auto m=tick(original,random(c));
    require(m.session.phase==FieldSessionPhase::field_attack_prepared && !m.session.special_move_context->menu &&
        m.session.special_move_context->cursor622==9 && m.session.special_move_context->move_cost43f==0 &&
        m.session.special_move_context->prepared_strength32==30,"Unopposed dribble lost actual8F72 scratch or changed622");
    require(m.session.current.field.roster[6].stamina==300 && m.session.action->move_effect==67 &&
        m.session.action->move_flags==5 && m.session.current.clock.remaining==157,"Actual8F72 preparation did not retain its no-energy branch");
    require(bytes(original)==initial,"Dribble flow mutated its source fixture");
}
void missing_fresh_rng_and_missing_move_rows_are_atomic() {
    const auto c=content();auto m=tick(source(),c);m=tick(m,c,132);
    auto bad=c;bad.data->attack.moves[0].resize(1);rejected_atomic(m,client_input(m,0,0),bad);
    m=tick(m,c);m=tick(m,c);
    require(m.session.special_move_context->menu->stage==SpecialMoveMenuStage::normalized,"Fixture did not reach accepted normalized selection");
    const auto missing=step_match(m,client_input(m,0,0),c);
    require(missing.unsupported==UnsupportedCapability::random_state,"Missing fresh attack RNG was not rejected as provenance");
    require(bytes(missing.state)==bytes(m),"Missing RNG changed full serialized state");
    m=tick(m,random(c));require(m.session.current.field.roster[6].stamina==100,"Accepted retry charged special energy incorrectly");
}
void selected_special_pass_survives_the_actual_target_grid() {
    const auto c=content();auto m=tick(source(1),c);m=tick(m,c,132);m=tick(m,c);
    require(m.session.recovery->attack_subtype==3 && m.session.action->move_flags==5,"Pass fixture lost selected raw subtype before target entry");
    m=tick(m,presentation(c));
    require(m.session.phase==FieldSessionPhase::ordinary_human_pass_target && m.session.recovery->attack_subtype==3 &&
        m.session.action->move_flags==5,"Actual target entry reset selected special pass43C/443");
    m=tick(m,c,1);require(m.session.recovery->attack_subtype==3 && m.session.action->move_flags==5,"Target-grid direction lost special pass aliases");
    m=tick(m,c,128);require(m.session.phase==FieldSessionPhase::ordinary_human_pass_confirmed &&
        m.session.recovery->attack_subtype==3 && m.session.action->move_flags==5,"Target confirmation lost special pass aliases");
    m=tick(m,random(c));require(m.session.phase==FieldSessionPhase::field_attack_prepared &&
        (m.session.recovery->attack_subtype&63u)==3 && m.session.action->move_flags==5 &&
        m.session.current.field.roster[6].stamina==260,"Selected special pass was reset or charged as ordinary after target confirmation");
}
void special_pass_target_preserves_all_five_inactive_defense_slots() {
    const auto c=content();auto m=source(1);
    // Constructed retained physical bytes; no selected defender consumes them.
    const HumanDefenseChoices retained{{6,1,2,0,255},{9,3,7,5,11}};
    m.session.human_defense_choices=retained;m=reload(m);
    const auto check=[&](const MatchRuntimeState& s) {
        require(s.session.human_defense_choices && s.session.human_defense_choices->actions==retained.actions &&
            s.session.human_defense_choices->subtypes==retained.subtypes,"Special pass target/save dropped one of five inactive HDC slots");
    };
    check(m);m=tick(m,c);check(m);m=tick(m,c,132);check(m);m=tick(m,c);check(m);
    m=tick(m,presentation(c));check(m);
    require(m.session.phase==FieldSessionPhase::ordinary_human_pass_target,"Special pass did not reach target grid");
    m=tick(m,c,1);check(m);m=tick(m,c,128);check(m);
    require(m.session.phase==FieldSessionPhase::ordinary_human_pass_confirmed,"Special pass did not confirm its actual target");
}
MatchRuntimeState saved_special_pass_arrival(std::uint8_t side,std::uint8_t action,std::uint8_t result) {
    auto m=source(action,400);auto& s=m.session;auto& f=s.current.field;
    s.phase=FieldSessionPhase::ordinary_pass_flight_arrival;f.side=side;f.ball_owner=side?17:6;
    f.ball_x=132;f.ball_y=124;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
    f.random_first=f.random_second=0;f.selected_defenders=1;f.elapsed=0;
    for(auto& player:f.roster)player={2,0,400};
    for(auto& player:f.motion){player.x=128u<<8;player.y=124u<<8;player.status=0;}
    s.action->power=result?64:200;s.action->move_effect=168;s.action->move_flags=5;
    s.recovery->attack_subtype=3;s.recovery->ball_variant=0;
    s.scheduling->selected_ids={static_cast<std::uint8_t>(side?1:12),0,0,0,0};
    s.area_defender_cursor=0;s.area_sequence_result=255;s.saved_ball_flight_flag=1;
    s.area_ai_target=PhaseSessionState::AreaAiTarget{static_cast<std::uint8_t>(side+7),f.ball_cell,0};
    s.shot_flight=ShotFlightContext{5,f.ball_cell,255,false};
    s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((132u<<8)|17u),
        static_cast<std::uint16_t>((124u<<8)|211u),256,0,0,1};
    s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->flags448=std::uint8_t{0};
    s.special_move_context->cursor622=std::uint8_t{3};s.experience->totals[0]=7;
    m.retained_defense_action=std::uint8_t{2};return reload(m);
}
MatchContent saved_special_pass_content() {
    auto c=content();auto& d=*c.data;
    d.attack.moves[1][3].effect=168;d.attack.moves[3][3]={168,0,40,40};
    auto rules=std::make_shared<SpecialMoveContent>(*d.special_moves);
    rules->types[2].slots[3]={{3,{},SpecialMovePredicateKind::always,{}}};d.special_moves=rules;
    d.defense.moves[2][0]={0,0,80,0};
    d.pass_flight_comparison=PassFlightComparisonContent{1,255,0,{200,100,50,0}};
    d.one_two_flight_comparison=d.pass_flight_comparison;
    d.contact=ContactPreludeContent{};d.contact->field_elapsed[4]=2;d.contact->field_elapsed[5]=1;
    d.contact->defender_status[2]=9;d.experience=ExperienceContent{};
    d.experience->stage_bases.fill(128);d.experience->reward_factors.fill(64);
    c.general_pass_observation=GeneralPassObservation{};
    c.general_pass_observation->random_values=std::array<std::uint8_t,2>{0,0};
    c.general_pass_observation->presentation=GeneralPassPresentation{64,0,std::nullopt,std::uint8_t{128}};
    return c;
}
MatchStepResult saved_pass11_acknowledged(const MatchRuntimeState& s,const MatchContent& c) {
    // The saved-flight adapter consumes the actual script11 completion. This
    // explicit observation does not model its NMI/presentation producer.
    const auto out=step_match(s,{MatchInputKind::presentation_complete,s.last_sequence+1,0,0},c);
    require(!out.unsupported,"Saved pass11 actual ACK rejected: "+out.diagnostic);
    auto restored=out;restored.state=reload(out.state);return restored;
}
void saved_special_pass11_effect_precedes_once_only_numeric_continuation() {
    const auto c=saved_special_pass_content();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto action:{std::uint8_t{1},std::uint8_t{3}})
    for(const auto code:{std::uint8_t{0},std::uint8_t{1}}) {
        const auto m=saved_special_pass_arrival(side,action,code);const auto before=bytes(m);
        const auto defender=m.session.scheduling->selected_ids[0];
        const auto compared=compare_general_pass_defender(m.session,defender,1,*c.data);
        require(compared.contact.result_code==code,"Saved pass11 fixture did not select its intended nonterminal result");
        const auto result=saved_pass11_acknowledged(m,c);const auto& s=result.state.session;
        for(unsigned id=0;id<s.current.field.roster.size();++id)
            require(s.current.field.roster[id].stamina==(id==defender?336:400),
                "Saved special pass/one-two script11 omitted its one F3 defender hit or charged another actor");
        require(s.current.field.random_first==0 && s.experience->totals[0]==39 &&
            s.current.clock.remaining==156 && s.action->power==(code?64-compared.contact.loss:200) &&
            s.current.field.motion[field_motion_index(defender)].status==9 &&
            s.recovery->attack_subtype==3 && s.action->move_effect==168,
            "Saved script11 did not apply F3 then one XP/loss/status/clock continuation with post-E2=0");
        auto no_hit=c;no_hit.general_pass_observation->presentation->effect_random_first=std::uint8_t{0};
        const auto missed=saved_pass11_acknowledged(m,no_hit).state;
        require(missed.session.current.field.roster[defender].stamina==400 &&
            missed.session.experience->totals==s.experience->totals &&
            missed.session.current.clock.remaining==s.current.clock.remaining && missed.session.action->power==s.action->power,
            "Saved script11 hit predicate changed reward/clock/loss or inferred a hit from final E2");
        auto receipt=c;receipt.general_pass_observation->presentation->effect_random_first.reset();
        const auto continued=saved_pass11_acknowledged(result.state,receipt).state;
        require(continued.session.phase==FieldSessionPhase::ordinary_pass_received &&
            continued.session.current.field.roster[defender].stamina==336 &&
            continued.session.experience->totals==s.experience->totals &&
            continued.session.current.clock.remaining==s.current.clock.remaining && continued.session.action->power==s.action->power,
            "Decoded completed script11 repeated the effect, XP, loss or clock during receipt");
        require(bytes(m)==before,"Saved script11 regression mutated its original fixture");
    }
}
void saved_special_pass11_missing_effect_sample_is_atomic() {
    auto c=saved_special_pass_content();c.general_pass_observation->presentation->effect_random_first.reset();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto action:{std::uint8_t{1},std::uint8_t{3}})
    for(const auto code:{std::uint8_t{0},std::uint8_t{1}}) {
        const auto m=saved_special_pass_arrival(side,action,code);
        const auto compared=compare_general_pass_defender(m.session,m.session.scheduling->selected_ids[0],1,*c.data);
        require(compared.contact.result_code==code,"Missing-sample fixture did not select its intended result");
        rejected_atomic(m,{MatchInputKind::presentation_complete,m.last_sequence+1,0,0},c);
    }
}
MatchRuntimeState typed_boundary_flight_arrival(std::uint8_t side,std::uint8_t action) {
    auto m=source(action,400);auto& s=m.session;auto& f=s.current.field;
    s.phase=FieldSessionPhase::restart_flight_arrival;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+4);
    f.ball_x=100;f.ball_y=132;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
    f.random_first=f.random_second=0;f.selected_defenders=1;f.elapsed=0;
    for(auto& player:f.roster)player={2,0,400};
    for(auto& player:f.motion){player.x=100u<<8;player.y=132u<<8;player.status=0;}
    s.action->power=200;s.action->move_effect=168;s.action->move_flags=19;s.action->cursor=7;
    s.recovery->attack_subtype=0;s.recovery->ball_variant=2;
    s.scheduling->selected_ids={static_cast<std::uint8_t>((side^11u)+1u),0,0,0,0};
    s.area_defender_cursor=0;s.area_sequence_result=255;
    s.saved_ball_flight_flag=static_cast<std::uint8_t>(action?1:0);
    s.area_ai_target=PhaseSessionState::AreaAiTarget{static_cast<std::uint8_t>(side+7),f.ball_cell,0};
    s.shot_flight=ShotFlightContext{static_cast<std::uint8_t>(action?77:102),f.ball_cell,
        static_cast<std::uint8_t>(action?77:102),false};
    s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((100u<<8)|17u),
        static_cast<std::uint16_t>((132u<<8)|211u),0,0,0,s.saved_ball_flight_flag};
    s.boundary_restart=BoundaryRestartContext{};auto& caller=*s.boundary_restart;
    caller.caller=BoundaryRestartCaller::corner;caller.cursor624=std::uint8_t{0};
    caller.raw626=std::uint8_t{7};caller.depth627=std::uint8_t{8};caller.recipient5fc=s.area_ai_target->recipient;
    s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->flags448=std::uint8_t{0};
    m.retained_defense_action=std::uint8_t{2};return reload(m);
}
void typed_boundary_flight_uses_wait_then_numeric_seven_and_single_eleven_effect() {
    auto c=saved_special_pass_content();c.data->flight=FlightContactContent{};
    c.data->flight->defense_actions={0,2};c.data->flight->variation={{{1,255},{1,255}}};
    c.data->flight->thresholds={{{200,100,50,0},{200,100,50,0}}};
    c.data->defense.moves[0][0]={0,0,80,0};
    c.data->contact->field_elapsed[1]=1;
    // Validate all four initial roles through both codecs before any behavior
    // assertion can stop the first case and conceal a later fixture mistake.
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
        for(const auto action:{std::uint8_t{0},std::uint8_t{1}})
            (void)typed_boundary_flight_arrival(side,action);
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto action:{std::uint8_t{0},std::uint8_t{1}}) {
        auto m=typed_boundary_flight_arrival(side,action);const auto original=bytes(m);
        const auto defender=m.session.scheduling->selected_ids[0];
        BoundaryRestartObservation numeric{};numeric.random_values=std::array<std::uint8_t,2>{0,0};
        const auto waiting=advance_boundary_restart(m.session,numeric,*c.data);
        require(waiting.state.phase==FieldSessionPhase::restart_contact_wait && waiting.presentation.size()==1 &&
            waiting.presentation[0].kind==ControlPresentationKind::wait_frames && waiting.presentation[0].id==1,
            "Typed restart flight did not request its actual wait1 before numeric selector7");
        m.session=waiting.state;m=reload(m);
        const auto compared=advance_boundary_restart(m.session,numeric,*c.data);
        require(compared.state.phase==FieldSessionPhase::restart_contact_result && compared.presentation.size()==1 &&
            compared.presentation[0].kind==ControlPresentationKind::script && compared.presentation[0].id==11,
            "Typed restart selector7 became a script7 ACK or delayed its atomic comparison/script11 boundary");
        require(compared.state.action->move_effect==168 && compared.state.action->move_flags==19 &&
            compared.state.recovery->ball_variant==2 && !compared.state.boundary_restart->saved_variant44e &&
            compared.state.current.field.roster[defender].stamina==400 &&
            compared.state.current.clock.remaining==157 && compared.state.experience->totals==m.session.experience->totals,
            "Numeric restart selector7 overwrote attack444/443, retained44E on a fake stack or charged before11");
        m.session=compared.state;
        // The pure phase API returns the physical043D action in its contact;
        // the runtime adapter owns the separate full-match retained alias.
        m.retained_defense_action=compared.state.area_contact->defense_action;
        m=reload(m);const auto pending=bytes(m);
        BoundaryRestartObservation observed=numeric;
        observed.presentation=BoundaryRestartPresentation{64,0,std::nullopt,std::nullopt,std::uint8_t{128}};
        const auto finished=advance_boundary_restart(m.session,observed,*c.data);
        auto loaded=m;loaded.session=finished.state;loaded=reload(loaded);
        for(unsigned id=0;id<loaded.session.current.field.roster.size();++id)
            require(loaded.session.current.field.roster[id].stamina==(id==defender?336:400),
                "Typed restart script11 omitted its single defender F3 hit or debited another actor");
        require(loaded.session.current.field.random_first==0 && loaded.session.current.clock.remaining==156 &&
            loaded.session.experience->totals[0]==m.session.experience->totals[0]+32 &&
            loaded.session.action->move_effect==168 && loaded.session.action->move_flags==19,
            "Typed restart11 callback used post-E2 or repeated energy, reward or clock");
        auto absent=observed;absent.presentation->effect_random_first.reset();bool rejected=false;
        try{(void)advance_boundary_restart(m.session,absent,*c.data);}catch(const std::invalid_argument&){rejected=true;}
        require(rejected && bytes(m)==pending,"Typed restart missing11 sample was accepted or mutated pending bytes");
        require(bytes(typed_boundary_flight_arrival(side,action))==original,"Typed restart source changed during pure advancement");
        // Exercise the owning full-match adapter separately: it owns043D,
        // actual ACK admission, observation provenance and input suppression.
        auto runtime=typed_boundary_flight_arrival(side,action);auto observed_content=c;
        observed_content.boundary_restart_observation=BoundaryRestartObservation{};
        observed_content.boundary_restart_observation->random_values=std::array<std::uint8_t,2>{0,0};
        const auto arrival_input=client_input(runtime,0,0);
        require(arrival_input.kind==MatchInputKind::tick,"Typed boundary arrival was turned into a fabricated script ACK");
        const auto entered=accepted(runtime,observed_content);runtime=entered.state;
        require(runtime.session.phase==FieldSessionPhase::restart_contact_wait && entered.events.size()==1 &&
            entered.events[0].presentation.kind==ControlPresentationKind::wait_frames && entered.events[0].presentation.id==1,
            "Runtime typed boundary arrival omitted actual wait1");
        auto no_random=observed_content;no_random.boundary_restart_observation->random_values.reset();
        rejected_atomic(runtime,client_input(runtime,0,0),no_random);
        const auto numeric_result=accepted(runtime,observed_content);runtime=numeric_result.state;
        require(runtime.session.phase==FieldSessionPhase::restart_contact_result && numeric_result.events.size()==1 &&
            numeric_result.events[0].presentation.kind==ControlPresentationKind::script && numeric_result.events[0].presentation.id==11 &&
            runtime.retained_defense_action==std::optional<std::uint8_t>{static_cast<std::uint8_t>(action?2:0)} &&
            runtime.session.action->move_effect==168 && runtime.session.action->move_flags==19 &&
            runtime.session.recovery->ball_variant==2 && !runtime.session.boundary_restart->saved_variant44e,
            "Runtime numeric selector7 emitted a fake7 ACK or lost attack/variant/outer043D bytes");
        observed_content.boundary_restart_observation->presentation=
            BoundaryRestartPresentation{64,0,std::uint8_t{1},std::nullopt,std::uint8_t{128}};
        const auto acknowledgement=client_input(runtime,0,0,true);
        require(acknowledgement.kind==MatchInputKind::presentation_complete,
            "Runtime typed boundary script11 did not require its real acknowledgement");
        auto no_effect=observed_content;no_effect.boundary_restart_observation->presentation->effect_random_first.reset();
        rejected_atomic(runtime,acknowledgement,no_effect);
        const auto rewarded=accepted(runtime,observed_content,0,true);runtime=rewarded.state;
        for(unsigned id=0;id<runtime.session.current.field.roster.size();++id)
            require(runtime.session.current.field.roster[id].stamina==(id==defender?336:400),
                "Runtime typed11 did not debit only the compared defender once");
        require(runtime.session.current.field.random_first==0 && runtime.session.current.clock.remaining==156 &&
            runtime.session.action->move_effect==168 && runtime.session.action->move_flags==19 &&
            runtime.ball_fraction && runtime.ball_fraction->x==17 && runtime.ball_fraction->y==211,
            "Runtime typed11 used post-E2, repeated timing or erased attack/fractional bytes");
        const auto rewarded_xp=runtime.session.experience->totals;
        observed_content.boundary_restart_observation->presentation.reset();runtime=accepted(runtime,observed_content).state;
        require(runtime.session.current.field.roster[defender].stamina==336 &&
            runtime.session.experience->totals==rewarded_xp && runtime.session.current.clock.remaining==156,
            "Decoded runtime continuation repeated script11 damage, XP or clock");
    }
}
}
int main() {
    unsigned failed=0;
    const std::pair<const char*,void(*)()> tests[]={
        {"cancel_retry",cancel_returns_to_the_outer_menu_without_loading_or_energy},
        {"shortage_retry",shortage_emits_one61_then_acknowledges_one_retry},
        {"empty_catalog",empty_catalog_preserves_cursor_and_has_no_chooser_poll},
        {"unopposed_dribble",unopposed_dribble_skips_catalog_and_loader_before_preparation},
        {"atomic_reject",missing_fresh_rng_and_missing_move_rows_are_atomic},
        {"special_pass_target",selected_special_pass_survives_the_actual_target_grid},
        {"special_pass_inactive_hdc",special_pass_target_preserves_all_five_inactive_defense_slots},
        {"saved_pass11_effect",saved_special_pass11_effect_precedes_once_only_numeric_continuation},
        {"saved_pass11_missing",saved_special_pass11_missing_effect_sample_is_atomic},
        {"typed_boundary11",typed_boundary_flight_uses_wait_then_numeric_seven_and_single_eleven_effect}};
    for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
