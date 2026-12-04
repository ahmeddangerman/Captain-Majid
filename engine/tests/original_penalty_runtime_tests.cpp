#include "captain/match_runtime.hpp"
#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/defender_selection.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace captain;
using Stage=ClassicOriginalPenaltyStage;
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
std::string bytes(const MatchRuntimeState& state) {
    std::ostringstream out(std::ios::binary);write_match_save(out,state,MatchContentIdentity{{31}});return out.str();
}
MatchRuntimeState reload(const MatchRuntimeState& state) {
    const auto raw=bytes(state);std::istringstream in(raw,std::ios::binary);
    auto restored=load_match_save(in,MatchContentIdentity{{31}});
    require(bytes(restored)==raw,"Runtime PK save changed on reload");return restored;
}
MatchRuntimeState initial() {
    MatchRuntimeState state{};auto& s=state.session;auto& f=s.current.field;
    s.phase=FieldSessionPhase::penalty_shootout_pending;
    f.side=11;f.ball_owner=17;f.ball_x=108;f.ball_y=120;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
    f.random_first=64;f.random_second=91;for(auto& p:f.roster)p={4,0,400};
    s.score=MatchScoreContext{2,2,4};s.experience=ExperienceState{};
    s.action=ActionContext{};s.recovery=RecoveryContext{};s.recovery->ball_variant=1;
    s.control=ControlContext{};s.scheduling=SchedulingContext{};
    state.ball_fraction=MatchBallFraction{17,211};validate_phase_session(s);return state;
}
MatchContent content() {
    MatchContent data{};data.data=ShotContent{};data.original_penalty_entry=ClassicOriginalPenaltyEntry{};
    data.original_penalty_entry->actual_goals610=std::array<std::uint8_t,2>{0,0};
    data.original_penalty_entry->retained_distance62b=std::uint8_t{3};return data;
}
MatchRuntimeState advance(const MatchRuntimeState& state,const MatchContent& data,
    std::uint8_t held=0,std::uint8_t pressed=0,bool acknowledge=false) {
    const auto event=client_input(state,held,pressed,acknowledge);
    const auto result=step_match(state,event,data);
    if(result.unsupported)throw std::runtime_error(std::string("Valid PK step stopped: ")+capability_name(*result.unsupported)+" "+result.diagnostic);
    require(result.state.last_sequence==state.last_sequence+1,"PK step omitted sequence consumption");
    return reload(result.state);
}
void entry_requires_actual_tallies_and_preserves_atomic_errors() {
    const auto state=initial();const auto before=bytes(state);auto data=content();data.original_penalty_entry.reset();
    auto stopped=step_match(state,{MatchInputKind::tick,1},data);
    require(stopped.unsupported && bytes(stopped.state)==before,"Missing PK entry changed runtime");
    data=content();data.original_penalty_entry->actual_goals610.reset();
    stopped=step_match(state,{MatchInputKind::tick,1},data);
    require(stopped.unsupported && bytes(stopped.state)==before,"Absent zero-tally observation changed runtime");
    const auto entered=advance(state,content());
    require(entered.session.original_penalty && entered.session.original_penalty->stage==Stage::order_entry &&
        entered.session.original_penalty->retained_distance62b==3 && entered.demo_rng==state.demo_rng &&
        entered.session.current.field.random_first==64 && entered.ball_fraction->x==17,
        "Valid strict PK entry guessed bytes, random samples or fractions");
    const auto duplicate=step_match(entered,{MatchInputKind::tick,entered.last_sequence},content());
    require(duplicate.unsupported==UnsupportedCapability::input_sequence && bytes(duplicate.state)==bytes(entered),
        "Duplicate PK sequence changed state");
}
void normal_order_buttons_and_setup_retire_keeper_knowledge_at_the_actual_store() {
    auto state=initial();state.home_keeper_y=std::uint8_t{124};state.home_keeper_y_tracked=true;
    state.session.current.field.keepers[0].penalty=124;state=advance(state,content());
    require(state.home_keeper_y_tracked && state.home_keeper_y==124,"PK entry cleared known keeperY too soon");
    state=advance(state,content());
    for(unsigned n=0;n<6;++n)state=advance(state,content(),128,128);
    require(state.session.original_penalty->stage==Stage::order_returned && state.home_keeper_y_tracked,
        "Actual order inputs skipped return or cleared keeperY before95E4");
    state=advance(state,content());
    require(state.session.original_penalty->stage==Stage::opening_sample && !state.home_keeper_y &&
        !state.home_keeper_y_tracked && !state.session.current.field.keepers[0].penalty &&
        state.ball_fraction && state.ball_fraction->x==17 && state.ball_fraction->y==211,
        "Setup retained overwritten keeperY or changed unrelated fractional bytes");
    auto corrupt=state;corrupt.home_keeper_y=std::uint8_t{124};corrupt.home_keeper_y_tracked=true;
    bool rejected=false;try{(void)bytes(corrupt);}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Post-setup PK save accepted stale tracked keeperY");
}
MatchRuntimeState at_opening(MatchTimingMode mode) {
    auto state=initial();state.mode=mode;if(mode==MatchTimingMode::provisional_demo)state.demo_rng=1234567;
    state=advance(state,content());state=advance(state,content());
    for(unsigned n=0;n<6;++n)state=advance(state,content(),128,128);
    return advance(state,content());
}
void strict_opening_requires_a_sample_and_does_not_advance_demo_rng() {
    const auto state=at_opening(MatchTimingMode::original_backed);const auto before=bytes(state);
    const auto missing=step_match(state,client_input(state,0,0,false),content());
    require(missing.unsupported && bytes(missing.state)==before,"Missing original E2 sample changed state");
    auto data=content();data.original_penalty_observation=ClassicOriginalPenaltyObservation{};
    data.original_penalty_observation->opening_e2=std::uint8_t{128};
    const auto result=step_match(state,client_input(state,0,0,false),data);
    require(!result.unsupported && result.state.session.current.field.side==11 &&
        result.state.session.original_penalty->first_side619==11 && !result.state.demo_rng &&
        result.state.session.original_penalty->stage==Stage::opening_presentation,
        "Strict opening ignored actual sample or invented demo RNG");
    bool requested=false;for(const auto& event:result.events)
        requested=requested || (event.presentation.kind==ControlPresentationKind::script && event.presentation.id==57);
    require(requested,"Opening omitted actual57 presentation");
    const auto pending=reload(result.state);const auto wrong=step_match(pending,client_input(pending,0,0,false),data);
    require(wrong.unsupported && bytes(wrong.state)==bytes(pending),"Presentation advanced before an explicit ACK");
    data.original_penalty_observation->opening_e2.reset();
    data.original_penalty_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{1}};
    const auto acknowledged=advance(pending,data,128,128,true);
    require(acknowledged.session.original_penalty->stage==Stage::select_kicker,
        "Rendered ACK did not continue opening");
}
void provisional_opening_is_explicit_and_replayable() {
    const auto state=at_opening(MatchTimingMode::provisional_demo);
    const auto one=advance(state,content()),two=advance(reload(state),content());
    require(bytes(one)==bytes(two) && one.mode==MatchTimingMode::provisional_demo &&
        one.demo_rng!=state.demo_rng && !one.random_values_known,
        "Provisional opening was not deterministic or claimed original RNG provenance");
}
void unknown_input_kind_rejects_atomically() {
    const auto state=advance(initial(),content());const auto before=bytes(state);
    const MatchInput unknown{static_cast<MatchInputKind>(255),state.last_sequence+1};
    const auto stopped=step_match(state,unknown,content());
    require(stopped.unsupported && bytes(stopped.state)==before,"Unknown PK input kind advanced the session");
}
void malformed_outer_state_cannot_advance_to_an_unsavable_output() {
    const auto base=advance(initial(),content());
    for(unsigned kind=0;kind<3;++kind) {
        auto state=base;
        if(kind==0)state.target_chooser=MatchTargetChooser{0};
        if(kind==1)state.pass_stage=MatchPassStage::awaiting_presentation;
        if(kind==2)state.retained_defense_action=std::uint8_t{19};
        if(kind==2)state.session.keeper_menu_action=std::uint8_t{18};
        const auto stopped=step_match(state,client_input(state,0,0,false),content());
        require(stopped.unsupported && stopped.state.last_sequence==state.last_sequence &&
            stopped.state.session.original_penalty->stage==state.session.original_penalty->stage &&
            bool(stopped.state.target_chooser)==bool(state.target_chooser) &&
            stopped.state.pass_stage==state.pass_stage && stopped.state.retained_defense_action==state.retained_defense_action,
            "Malformed outer PK state published a new unsavable state");
    }
}
void host_detects_each_typed_presentation_without_blocking_order_buttons() {
    auto state=advance(initial(),content());state=advance(state,content());
    require(!is_placeholder_presentation_pending(state.session),"Order menu was blocked as a presentation");
    state=at_opening(MatchTimingMode::original_backed);auto data=content();
    data.original_penalty_observation=ClassicOriginalPenaltyObservation{};
    data.original_penalty_observation->opening_e2=std::uint8_t{0};
    state=advance(state,data);
    require(is_placeholder_presentation_pending(state.session),"Typed PK57 was invisible to the host render gate");
    const auto input=client_input(state,128,128,is_placeholder_presentation_pending(state.session));
    require(input.kind==MatchInputKind::presentation_complete && !input.held && !input.pressed,
        "Host render gate could not acknowledge typed PK presentation");
}
MatchRuntimeState reload_saved_launch(const MatchRuntimeState& state) {
    std::ostringstream bare(std::ios::binary);write_phase_session(bare,state.session);
    const auto original=bytes(state);std::istringstream input(bare.str(),std::ios::binary);auto through=state;
    through.session=load_phase_session(input);std::ostringstream again(std::ios::binary);write_phase_session(again,through.session);
    require(again.str()==bare.str() && bytes(through)==original,"Saved PK launch changed through CMJSESSION");
    const auto out=reload(through);require(bytes(out)==original,"Saved PK launch changed through CMJMATCH");return out;
}
MatchRuntimeState saved_launch_source(MatchTimingMode mode=MatchTimingMode::original_backed) {
    auto m=initial();auto& s=m.session;auto& f=s.current.field;
    m.mode=mode;if(mode==MatchTimingMode::provisional_demo)m.demo_rng=3;
    s.lifecycle=ClassicMatchLifecycleContext{};auto& life=*s.lifecycle;
    life.stage=ClassicMatchLifecycleStage::penalties;life.period27=std::uint8_t{4};
    life.opening44f=std::uint8_t{11};life.opponent2b=std::uint8_t{3};
    life.dispatch=ClassicPeriodDispatchContext{3,0,3,11,{2,2}};
    s.current.clock={0,14,128,0,0};f.elapsed=7;f.movement_region=129;f.selected_defenders=2;
    s.current.shared_recovery_flags=86;s.current.shared_recovery_timer=87;
    f.motion[0]={0x4501,0x7802,31,7};f.keepers={{{23,24,124,6},{33,34,35,7}}};
    s.action=ActionContext{7,2,137,91,9,168,6,1000};
    s.recovery=RecoveryContext{5,128,89,2,5,90};s.control=ControlContext{17,64,7,37,0x8978,109,16};
    s.scheduling=SchedulingContext{41,42,171,{1,2,0,0,0}};
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={4,3,255,255,0};
    s.human_defense_choices->subtypes={1,2,128,5,6};s.area_defender_cursor=4;s.area_sequence_result=3;s.saved_ball_flight_flag=1;
    s.score->kickoff=199;s.experience->totals[0]=1234;s.experience->totals[10]=0x00a5;
    s.keeper_menu_action=std::uint8_t{4};m.retained_defense_action=std::uint8_t{4};
    s.special_move_context=SpecialMoveSessionContext{};auto& x=*s.special_move_context;
    x.story_stage2b=std::uint8_t{3};x.flags448=std::uint8_t{213};x.cursor622=std::uint8_t{19};
    x.defense_effect445=std::uint8_t{77};x.defense_subtype43e=std::uint8_t{129};
    x.move_cost43f=std::uint16_t{65535};x.prepared_strength32=std::uint16_t{880};
    m.home_keeper_y=std::uint8_t{124};m.home_keeper_y_tracked=true;
    validate_match_runtime(m);return reload_saved_launch(m);
}
MatchContent saved_launch_content(bool observed=true) {
    auto data=content();data.original_penalty_entry.reset();
    if(observed) {
        data.original_penalty_observation=ClassicOriginalPenaltyObservation{};
        data.original_penalty_observation->presentation=FieldEncounterPresentation{0,0,std::uint8_t{1}};
    }return data;
}
void saved_strict_launch_requires_intro_observation_instead_of_lower_entry_bytes() {
    const auto state=saved_launch_source();const auto before=bytes(state);
    const auto stopped=step_match(state,client_input(state,0,0,false),saved_launch_content(false));
    require(stopped.unsupported && bytes(stopped.state)==before && bytes(state)==before,
        "Strict saved PK launch accepted absent intro postconditions or changed input");
    const auto entered=advance(state,saved_launch_content());
    require(entered.session.original_penalty && entered.session.original_penalty->stage==Stage::order_entry &&
        entered.session.original_penalty->goals610==std::array<std::uint8_t,2>{0,0} &&
        entered.session.original_penalty->retained_distance62b==0 && !entered.session.original_penalty->count430 &&
        !entered.session.original_penalty->order_known_mask && entered.session.experience->totals[10]==256 &&
        bytes(state)==before,"Saved launch demanded lower-entry observations or lost its CF1F/intro writes");
    (void)reload_saved_launch(entered);
    auto unconsumed=saved_launch_content();unconsumed.original_penalty_observation->opening_e2=std::uint8_t{0};
    const auto extra=step_match(state,client_input(state,0,0,false),unconsumed);
    require(extra.unsupported && bytes(extra.state)==before,"Launch consumed a forecast of later95F5 RNG");
}
void saved_demo_neutral_launch_owns_full_clear_without_advancing_random() {
    const auto state=saved_launch_source(MatchTimingMode::provisional_demo);const auto before=bytes(state);
    const auto entered=advance(state,saved_launch_content(false));const auto& s=entered.session;const auto& f=s.current.field;
    require(s.original_penalty && s.original_penalty->stage==Stage::order_entry && !f.side && !f.ball_x && !f.ball_y &&
        !f.ball_cell && !f.elapsed && !f.selected_defenders && !f.movement_region &&
        s.human_defense_choices && s.human_defense_choices->actions==std::array<std::uint8_t,5>{} &&
        s.human_defense_choices->subtypes==std::array<std::uint8_t,5>{} &&
        s.scheduling->selected_ids==std::array<std::uint8_t,5>{} && !s.scheduling->field_cycle && !s.scheduling->energy_cycle &&
        !s.action->menu_route && !s.action->cursor && !s.action->flash_counter && !s.action->auxiliary && !s.action->power &&
        !s.control->decision_timer && !s.control->facing && !s.control->controlled_player &&
        !s.control->last_carrier_cell && !s.control->travel_accumulator && !s.control->display_parameter &&
        !s.control->motion_requested && !s.recovery->x_jitter_control && !s.score->kickoff &&
        !s.area_defender_cursor && !s.area_sequence_result && !s.saved_ball_flight_flag &&
        !s.current.clock.extra_time && !s.current.clock.flags && s.experience->totals[10]==256 &&
        entered.ball_fraction && !entered.ball_fraction->x && !entered.ball_fraction->y,
        "Demo saved PK launch performed a partial clear or retained old fractional/UI owners");
    require(entered.demo_rng==state.demo_rng && f.random_first==state.session.current.field.random_first &&
        f.random_second==state.session.current.field.random_second && bytes(state)==before,
        "Saved launch advanced RNG or mutated its incoming saved match");
    (void)reload_saved_launch(entered);
}
void saved_launch_preserves_outside_aliases_and_keeper_position_until_95e4() {
    const auto state=saved_launch_source();auto entered=advance(state,saved_launch_content());const auto& s=entered.session;
    require(s.action->action==7 && s.action->move_effect==168 && s.action->move_flags==6 &&
        s.recovery->opposing_player==5 && s.recovery->attack_subtype==128 && s.recovery->special_owner_flags==89 &&
        s.recovery->ball_variant==2 && s.recovery->game_mode==5 && s.scheduling->special_flags==171 &&
        s.current.shared_recovery_flags==86 && s.current.shared_recovery_timer==87 &&
        s.current.field.ball_owner==17 && s.current.field.motion[0].status==7 &&
        s.current.field.roster[1].stamina==400 && s.current.field.keepers[0].penalty==124 &&
        s.current.field.keepers[0].stun==6 && s.current.field.keepers[1].stun==7 &&
        entered.retained_defense_action==4 && s.keeper_menu_action==4 &&
        s.special_move_context->move_cost43f==65535 && s.special_move_context->defense_effect445==77 &&
        s.special_move_context->defense_subtype43e==129 && s.special_move_context->flags448==213 &&
        s.special_move_context->cursor622==0 && !s.special_move_context->prepared_strength32 &&
        s.experience->totals[0]==1234 && s.score->left_goals==2 && s.score->right_goals==2 &&
        entered.home_keeper_y_tracked && entered.home_keeper_y==124,
        "Saved launch ran CF4F, changed outside aliases or retired current keeperY before95E4");
    entered=advance(reload_saved_launch(entered),saved_launch_content(false));
    for(unsigned n=0;n<6;++n)entered=advance(reload_saved_launch(entered),saved_launch_content(false),128,128);
    require(entered.session.original_penalty->stage==Stage::order_returned && entered.home_keeper_y_tracked &&
        entered.home_keeper_y==124 && entered.session.current.field.keepers[0].penalty==124,
        "Order UI retired keeper position before its original95E4 writes");
    entered=advance(reload_saved_launch(entered),saved_launch_content(false));
    require(entered.session.original_penalty->stage==Stage::opening_sample && !entered.home_keeper_y &&
        !entered.home_keeper_y_tracked && !entered.session.current.field.keepers[0].penalty &&
        !entered.session.current.field.keepers[0].stun && !entered.session.current.field.keepers[1].stun &&
        entered.retained_defense_action==4,"Actual95E4 setup did not retire its consumed keeper position/status");
    (void)reload_saved_launch(entered);
}
void saved_launch_wrong_intents_sources_and_duplicates_remain_atomic() {
    const auto state=saved_launch_source();const auto data=saved_launch_content();const auto before=bytes(state);
    for(unsigned which=0;which<4;++which) {
        MatchInput event{MatchInputKind::tick,state.last_sequence+1};
        if(which==0)event.sequence=state.last_sequence;
        if(which==1)event.held=event.pressed=64;
        if(which==2)event.kind=MatchInputKind::presentation_complete;
        if(which==3)event.kind=static_cast<MatchInputKind>(255);
        const auto stopped=step_match(state,event,data);
        require(stopped.unsupported && bytes(stopped.state)==before && bytes(state)==before,
            "Canceled, duplicate or wrong saved launch input changed state");
    }
    auto source_missing=state;source_missing.session.lifecycle->dispatch.reset();
    source_missing=reload_saved_launch(source_missing);const auto missing_before=bytes(source_missing);
    const auto rejected=step_match(source_missing,client_input(source_missing,0,0,false),data);
    require(rejected.unsupported && bytes(rejected.state)==missing_before && bytes(source_missing)==missing_before,
        "Saved launch without consumed PK decision partially reset state");
    const auto lower=initial();const auto declared=advance(lower,content());
    require(declared.session.original_penalty->retained_distance62b==3 && declared.ball_fraction &&
        declared.ball_fraction->x==17 && declared.ball_fraction->y==211 && declared.session.current.field.ball_x==108,
        "New saved-launch path changed old lower95E1 distance3/fraction observations");
    (void)reload_saved_launch(declared);
}
}
int main() {
    unsigned failed=0;const auto run=[&](const char* name,auto test) {
        try{test();}catch(const std::exception& e){++failed;std::cerr<<name<<": "<<e.what()<<'\n';}
    };
    run("entry",entry_requires_actual_tallies_and_preserves_atomic_errors);
    run("order_setup",normal_order_buttons_and_setup_retire_keeper_knowledge_at_the_actual_store);
    run("strict_opening",strict_opening_requires_a_sample_and_does_not_advance_demo_rng);
    run("provisional",provisional_opening_is_explicit_and_replayable);
    run("unknown_kind",unknown_input_kind_rejects_atomically);
    run("outer_invariants",malformed_outer_state_cannot_advance_to_an_unsavable_output);
    run("host_render_gate",host_detects_each_typed_presentation_without_blocking_order_buttons);
    run("saved_launch_strict",saved_strict_launch_requires_intro_observation_instead_of_lower_entry_bytes);
    run("saved_launch_demo",saved_demo_neutral_launch_owns_full_clear_without_advancing_random);
    run("saved_launch_retention",saved_launch_preserves_outside_aliases_and_keeper_position_until_95e4);
    run("saved_launch_atomic",saved_launch_wrong_intents_sources_and_duplicates_remain_atomic);
    if(failed)return 1;std::cout<<"Original PK runtime: 11 groups passed\n";return 0;
}
