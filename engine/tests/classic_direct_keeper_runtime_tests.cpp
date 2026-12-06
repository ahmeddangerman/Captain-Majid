// Reuse declared, validated toy controller fixtures, not a captured ROM state.
// The embedded suite itself is unchanged and is not executed by this main.
#define CAPTAIN_AWAY_RUNTIME_EMBEDDED_TEST
#include "classic_away_area_runtime_tests.cpp"
#undef CAPTAIN_AWAY_RUNTIME_EMBEDDED_TEST
#include "captain/area_ai_session.hpp"
#include "captain/ball_recovery.hpp"
#include "captain/classic_direct_keeper_result.hpp"
#include "captain/clearance_race.hpp"
#include "captain/defender_selection.hpp"
#include "captain/goal_session.hpp"
#include "captain/phase_session_io.hpp"

namespace keeper_runtime {
using namespace captain;
using runtime_cases::saved;
using runtime_cases::direct_keeper_prefix_codecs;
using runtime_cases::direct_codecs_into;
using runtime_cases::step_into;
using runtime_cases::direct_runtime_rejects_atomically;
#ifdef _MSC_VER
#define DK_NOINLINE __declspec(noinline)
#else
#define DK_NOINLINE
#endif

std::string session_bytes(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
ShotContent rules(std::uint8_t choice);
MatchRuntimeState prepared_attack(std::uint8_t side,std::uint8_t action,std::uint8_t choice,MatchTimingMode mode,const ShotContent& c);
MatchRuntimeState prepared_keeper(std::uint8_t side,std::uint8_t action,std::uint8_t choice,MatchTimingMode mode,const ShotContent& c);
MatchRuntimeState compared_keeper(std::uint8_t side,std::uint8_t action,std::uint8_t choice,MatchTimingMode mode,const ShotContent& c);
ShotContent result_and_recovery_rules(std::uint8_t choice);
MatchRuntimeState direct_result_pending_source(std::uint8_t side,std::uint8_t action,std::uint8_t choice,
    std::uint8_t desired_result,MatchTimingMode mode,const ShotContent& c);
DK_NOINLINE void dk_rules_into(ShotContent& out,std::uint8_t choice){out=rules(choice);}
DK_NOINLINE void dk_res_rules_into(ShotContent& out,std::uint8_t choice){out=result_and_recovery_rules(choice);}
DK_NOINLINE void dk_prep_atk_into(MatchRuntimeState& out,std::uint8_t side,std::uint8_t action,std::uint8_t choice,
    MatchTimingMode mode,const ShotContent& c){out=prepared_attack(side,action,choice,mode,c);}
DK_NOINLINE void dk_prep_gk_into(MatchRuntimeState& out,std::uint8_t side,std::uint8_t action,std::uint8_t choice,
    MatchTimingMode mode,const ShotContent& c){out=prepared_keeper(side,action,choice,mode,c);}
DK_NOINLINE void dk_comp_gk_into(MatchRuntimeState& out,std::uint8_t side,std::uint8_t action,std::uint8_t choice,
    MatchTimingMode mode,const ShotContent& c){out=compared_keeper(side,action,choice,mode,c);}
DK_NOINLINE void dk_res_pend_into(MatchRuntimeState& out,std::uint8_t side,std::uint8_t action,std::uint8_t choice,
    std::uint8_t desired_result,MatchTimingMode mode,const ShotContent& c){out=direct_result_pending_source(side,action,choice,desired_result,mode,c);}
DK_NOINLINE void dk_cmp_api_into(PhaseSessionState& out,const PhaseSessionState& s,const ShotContent& c,
    const ClassicDirectKeeperComparisonObservation& obs){out=compare_classic_direct_keeper_defense(s,c,obs).state;}
DK_NOINLINE void dk_postcheck_api_into(PhaseSessionState& out,const PhaseSessionState& s){out=postcheck_classic_direct_keeper_defense(s).state;}
DK_NOINLINE void dk_ack_api_into(PhaseSessionState& out,const PhaseSessionState& s,const ShotContent& c,
    const ClassicDirectKeeperResultObservation& o){out=acknowledge_classic_direct_keeper_result(s,c,o).state;}
DK_NOINLINE void dk_shot_finish_api_into(PhaseSessionState& out,const PhaseSessionState& s,const ShotContent& c,
    const ClassicDirectKeeperResultObservation& o){out=acknowledge_classic_direct_keeper_shot_finish(s,c,o).state;}
DK_NOINLINE void dk_dribble_finish_api_into(PhaseSessionState& out,const PhaseSessionState& s,const ShotContent& c,
    const ClassicDirectKeeperResultObservation& o){out=acknowledge_classic_direct_keeper_dribble_finish(s,c,o).state;}
DK_NOINLINE void dk_create_first_into(MatchStepResult& out,std::uint32_t seed,const MatchContent& c){out=create_first_match(seed,c);}
DK_NOINLINE void dk_area_rec_into(PhaseSessionState& out,const PhaseSessionState& s,
    const FieldPlayerProfiles& fp,const FieldPhaseContent& mv){out=advance_session_area_result_recovery(s,fp,mv).state;}
DK_NOINLINE void dk_begin_br_into(BoundaryRestartAdvance& out,const PhaseSessionState& s,
    const BoundaryRestartObservation& obs,const ShotContent& c){out=begin_boundary_restart(s,obs,c);}
DK_NOINLINE void dk_lifecycle_content_into(ShotContent& out){out=lifecycle_content();}
DK_NOINLINE void dk_direct_rules_into(ShotContent& out){out=runtime_cases::direct_keeper_inspection_rules();}
DK_NOINLINE void dk_direct_confirmed_into(MatchRuntimeState& out,std::uint8_t side,std::uint8_t action,
    MatchTimingMode mode,const ShotContent& c){out=runtime_cases::direct_keeper_confirmed_source(side,action,mode,c);}
DK_NOINLINE void dk_rejects_empty(const MatchRuntimeState& s,const MatchInput& in){
    auto empty=std::make_unique<MatchContent>();direct_runtime_rejects_atomically(s,in,*empty);
}
DK_NOINLINE void dk_load_shot_into(std::optional<ShotContent>& out,std::istream& in){out=load_shot_content(in);}
DK_NOINLINE void dk_read_pass_distance_into(std::optional<PassDistanceContent>& out,std::istream& in){out=read_pass_distance_content(in);}
DK_NOINLINE void dk_read_ball_velocity_into(std::optional<BallVelocityContent>& out,std::istream& in){out=read_ball_velocity_content(in);}
DK_NOINLINE void dk_load_save_into(MatchRuntimeState& out,std::istream& in,const MatchContentIdentity& id){out=load_match_save(in,id);}
DK_NOINLINE void dk_load_phase_into(PhaseSessionState& out,std::istream& in){out=load_phase_session(in);}
ShotContent rules(std::uint8_t choice) {
    auto c=runtime_cases::direct_keeper_inspection_rules();
    auto ai=std::make_shared<AiKeeperContent>(*c.ai_keeper_choice);
    ai->rows[0].fill(static_cast<std::uint8_t>(17u*choice));c.ai_keeper_choice=ai;
    // Both roles reach the requested GK choice through their actual selector
    // or direction writer; there is no repair of a returned043D/HDC byte.
    (*c.direct_keeper_flow->human_keeper_directions)[0]=choice;
    c.goalkeepers.ordinary.fill(0);c.goalkeepers.skills.resize(1);
    c.goalkeepers.skills[0][0]=4;c.goalkeepers.skills[0][1]=9;
    for(unsigned i=0;i<c.keeper.strength_curve.size();++i)
        c.keeper.strength_curve[i]=static_cast<std::uint8_t>(2u*i);
    c.direct_keeper_challenge=DirectKeeperChallengeContent{};
    auto& d=*c.direct_keeper_challenge;d.moves.skill_selectors={23,24};
    d.moves.ordinary_moves={FieldDefenseMove{152,3,50,0},FieldDefenseMove{153,5,70,0}};
    const std::array<std::uint8_t,4> cuts{200,100,30,0};
    d.shot_comparisons={FieldComparisonSelection{0,1,128,false,cuts},FieldComparisonSelection{1,1,192,false,cuts}};
    c.direct_keeper_flow->dribble_comparisons={FieldComparisonSelection{4,1,64,false,cuts},FieldComparisonSelection{5,1,224,false,cuts}};
    validate_classic_direct_keeper_flow_content(*c.direct_keeper_flow);return c;
}
MatchRuntimeState prepared_attack(std::uint8_t side,std::uint8_t action,std::uint8_t choice,
    MatchTimingMode mode,const ShotContent& c) {
    auto m=runtime_cases::direct_keeper_preparation_source(side,action,mode,c);
    auto& f=m.session.current.field;const auto keeper=static_cast<std::uint8_t>(side^11u);
    f.roster[keeper]={2,2,300};f.keepers[side?0u:1u].timer=100;
    f.keepers[side?0u:1u].penalty=12;f.elapsed=1;
    m.session.physical_ball_distance62b=std::uint8_t{77};
    m.session=prepare_classic_direct_keeper_attack(m.session,c,std::array<std::uint8_t,2>{0,0}).state;
    require(m.session.keeper_menu_action==choice && m.retained_defense_action==choice,
        "Declared direct source did not obtain its requested actual GK selection");
    m.random_values_known=mode==MatchTimingMode::original_backed;m.random_index.reset();
    project_field_random_memory(m.session.current.field,m.random_memory);
    validate_match_runtime(m);return direct_keeper_prefix_codecs(m);
}
MatchRuntimeState prepared_keeper(std::uint8_t side,std::uint8_t action,std::uint8_t choice,
    MatchTimingMode mode,const ShotContent& c) {
    auto m=prepared_attack(side,action,choice,mode,c);
    m.session=prepare_classic_direct_keeper_defense(m.session,c).state;
    project_field_random_memory(m.session.current.field,m.random_memory);
    validate_match_runtime(m);return direct_keeper_prefix_codecs(m);
}
ClassicDirectKeeperComparisonObservation observed(std::uint8_t distance=77) {
    ClassicDirectKeeperComparisonObservation o{};
    o.random_values=std::array<std::uint8_t,2>{0,0};o.retained62b=distance;return o;
}
MatchRuntimeState compared_keeper(std::uint8_t side,std::uint8_t action,std::uint8_t choice,
    MatchTimingMode mode,const ShotContent& c) {
    auto m=prepared_keeper(side,action,choice,mode,c);
    m.session=compare_classic_direct_keeper_defense(m.session,c,observed()).state;
    project_field_random_memory(m.session.current.field,m.random_memory);
    validate_match_runtime(m);return direct_keeper_prefix_codecs(m);
}
MatchInput numeric(const MatchRuntimeState& s) {
    return {MatchInputKind::tick,s.last_sequence+1,0,0,MatchAction::none,{}};
}
void preserved(const MatchRuntimeState& out,const MatchRuntimeState& old,bool random_unchanged=true,bool keeper_debit=false) {
    const auto& s=out.session;const auto& before=old.session;
    require(out.last_sequence==old.last_sequence+1 && out.mode==old.mode && out.demo_rng==old.demo_rng &&
        out.retained_defense_action==old.retained_defense_action && s.keeper_menu_action==before.keeper_menu_action &&
        out.ball_fraction && old.ball_fraction && out.ball_fraction->x==old.ball_fraction->x &&
        out.ball_fraction->y==old.ball_fraction->y && s.human_defense_choices && before.human_defense_choices &&
        s.human_defense_choices->actions==before.human_defense_choices->actions &&
        s.human_defense_choices->subtypes==before.human_defense_choices->subtypes &&
        s.scheduling->selected_ids==before.scheduling->selected_ids &&
        s.area_defender_cursor==before.area_defender_cursor &&
        s.special_move_context->retained_area_counter61a==before.special_move_context->retained_area_counter61a &&
        s.action->power==before.action->power && s.action->move_effect==before.action->move_effect &&
        s.action->move_flags==before.action->move_flags && s.recovery->attack_subtype==before.recovery->attack_subtype &&
        s.current.field.side==before.current.field.side && s.current.field.ball_owner==before.current.field.ball_owner &&
        s.current.field.ball_x==before.current.field.ball_x && s.current.field.ball_y==before.current.field.ball_y &&
        s.current.field.ball_cell==before.current.field.ball_cell && s.current.field.elapsed==before.current.field.elapsed &&
        s.current.clock.remaining==before.current.clock.remaining && s.current.clock.extra_time==before.current.clock.extra_time,
        "Direct numeric runtime changed retained owners, LOW, attacker power/flags, sequence, time or position");
    for(unsigned i=0;i<10;++i)require(s.experience->totals[i]==before.experience->totals[i],"Direct numeric operation awarded XP");
    const auto actor=s.current.field.ball_owner;
    require(s.current.field.roster[actor].stamina==before.current.field.roster[actor].stamina,
        "GK operation charged the already prepared attacker a second time");
    for(std::size_t i=0;i<s.current.field.roster.size();++i)
        if(!keeper_debit || i!=static_cast<std::size_t>(s.current.field.side^11u))
            require(s.current.field.roster[i].stamina==before.current.field.roster[i].stamina,
                "Numeric keeper operation changed an unowned stamina record");
    // A real stamina/status writer legitimately updates the existing field
    // projection. That projection is not a new random sample or logical frame.
    auto expected_memory=old.random_memory;project_field_random_memory(s.current.field,expected_memory);
    if(random_unchanged)require(out.random_index==old.random_index && out.random_values_known==old.random_values_known &&
        out.random_memory.bytes==expected_memory.bytes && out.random_memory.known==expected_memory.known &&
        s.current.field.random_first==before.current.field.random_first && s.current.field.random_second==before.current.field.random_second,
        "A numeric operation invented a logical random frame or discarded known current samples");
}
void malformed_numeric_inputs(const MatchRuntimeState& s,const MatchContent& c) {
    for(unsigned which=0;which<6;++which) {
        auto input=numeric(s);
        if(which==0)input.sequence=s.last_sequence;
        if(which==1)input.kind=MatchInputKind::presentation_complete;
        if(which==2)input.held=1;
        if(which==3)input.pressed=128;
        if(which==4)input.action=MatchAction::shot;
        if(which==5)input.target=std::uint8_t{7};
        direct_runtime_rejects_atomically(s,input,c);
    }
}
void keeper_preparation_is_numeric_and_charges_only_its_owning_keeper() {
    auto c_ptr=std::make_unique<ShotContent>();
    auto source_ptr=std::make_unique<MatchRuntimeState>();
    auto content_ptr=std::make_unique<MatchContent>();
    auto alt_ptr=std::make_unique<MatchContent>();
    auto out_ptr=std::make_unique<MatchStepResult>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto action:{std::uint8_t{0},std::uint8_t{2}})
    for(const auto choice:{std::uint8_t{5},std::uint8_t{6}}) {
        dk_rules_into(*c_ptr,choice);const auto& c=*c_ptr;
        dk_prep_atk_into(*source_ptr,side,action,choice,mode,c);const auto& source=*source_ptr;
        const auto before=saved(source);*content_ptr=MatchContent{};content_ptr->data=c;const auto& content=*content_ptr;
        const auto input=client_input(source,255,255,true);
        require(input.kind==MatchInputKind::tick && !input.held && !input.pressed && input.sequence==source.last_sequence+1,
            "Prepared20 client did not select a neutral numeric keeper operation");
        step_into(*out_ptr,source,input,content);const auto& out=*out_ptr;
        require(!out.unsupported,out.diagnostic.c_str());
        require(out.events.empty() && out.state.session.phase==FieldSessionPhase::direct_keeper_prepared &&
            out.state.session.current.field.roster[side^11u].stamina==static_cast<std::uint16_t>(side?(choice==5?250:230):300) &&
            out.state.session.special_move_context->defense_effect445==(choice==5?152:153) &&
            out.state.session.area_sequence_result==source.session.area_sequence_result &&
            out.state.session.physical_ball_distance62b==77,
            "20 did not stop after selector8/one defensive debit while preserving612/062B");
        preserved(out.state,source,true,true);direct_codecs_into(*scratch_ptr,out.state);
        malformed_numeric_inputs(source,content);
        dk_rejects_empty(source,numeric(source));
        *alt_ptr=content;alt_ptr->data->direct_keeper_challenge.reset();
        direct_runtime_rejects_atomically(source,numeric(source),*alt_ptr);
        *alt_ptr=content;alt_ptr->field_encounter_observation=FieldEncounterObservation{};
        alt_ptr->field_encounter_observation->presentation=FieldEncounterPresentation{};
        direct_runtime_rejects_atomically(source,numeric(source),*alt_ptr);
        require(saved(source)==before,"Keeper preparation mutated its source");
    }
}
void comparison_consumes_physical_distance_without_wait_reward_or_power_loss() {
    auto c_ptr=std::make_unique<ShotContent>();
    auto source_ptr=std::make_unique<MatchRuntimeState>();
    auto content_ptr=std::make_unique<MatchContent>();
    auto out_ptr=std::make_unique<MatchStepResult>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto pure_ptr=std::make_unique<PhaseSessionState>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto action:{std::uint8_t{0},std::uint8_t{2}})
    for(const auto choice:{std::uint8_t{5},std::uint8_t{6}}) {
        dk_rules_into(*c_ptr,choice);const auto& c=*c_ptr;
        dk_prep_gk_into(*source_ptr,side,action,choice,mode,c);const auto& source=*source_ptr;
        const auto before=saved(source);*content_ptr=MatchContent{};content_ptr->data=c;const auto& content=*content_ptr;
        const auto input=client_input(source,255,255,true);
        require(input.kind==MatchInputKind::tick && !input.held && !input.pressed,"508 client consumed buttons or a presentation ACK");
        step_into(*out_ptr,source,input,content);const auto& out=*out_ptr;require(!out.unsupported,out.diagnostic.c_str());
        const auto& s=out.state.session;
        require(out.events.empty() && s.phase==FieldSessionPhase::direct_keeper_compared && s.physical_ball_distance62b==77 &&
            s.current.field.elapsed==1 && s.area_sequence_result<=3 && s.area_contact->result==s.area_sequence_result &&
            s.area_contact->loss==static_cast<std::uint8_t>(s.area_contact->strength>>2) &&
            s.special_move_context->defense_subtype43e==s.area_contact->defense_subtype,
            "508 omitted its raw classifier/619 store, used elapsed as distance, or ran a result VM");
        preserved(out.state,source);direct_codecs_into(*scratch_ptr,out.state);
        dk_cmp_api_into(*pure_ptr,source.session,c,observed());
        require(session_bytes(s)==session_bytes(*pure_ptr),
            "Public comparison dispatch disagrees with its independently tested pure numeric API");
        malformed_numeric_inputs(source,content);require(saved(source)==before,"Comparison mutated its immutable source");
    }
}
void current_sample_and_distance_knownness_are_independent_atomic_requirements() {
    auto c_ptr=std::make_unique<ShotContent>();
    auto source_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto alt_ptr=std::make_unique<MatchRuntimeState>();
    auto content_ptr=std::make_unique<MatchContent>();
    auto alt_c_ptr=std::make_unique<MatchContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    auto pure_ptr=std::make_unique<PhaseSessionState>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto action:{std::uint8_t{0},std::uint8_t{2}}) {
        dk_rules_into(*c_ptr,5);const auto& c=*c_ptr;
        dk_prep_gk_into(*source_ptr,side,action,5,mode,c);const auto& source=*source_ptr;
        *content_ptr=MatchContent{};content_ptr->data=c;const auto& content=*content_ptr;
        *alt_ptr=source;alt_ptr->random_values_known=false;alt_ptr->random_index.reset();
        direct_codecs_into(*alt_ptr,*alt_ptr);const auto& unknown=*alt_ptr;
        if(mode==MatchTimingMode::original_backed)direct_runtime_rejects_atomically(unknown,numeric(unknown),content);
        else {
            step_into(*step_ptr,unknown,numeric(unknown),content);require(!step_ptr->unsupported,step_ptr->diagnostic.c_str());
            preserved(step_ptr->state,unknown);direct_codecs_into(*scratch_ptr,step_ptr->state);
        }
        *alt_c_ptr=content;alt_c_ptr->field_encounter_observation=FieldEncounterObservation{};
        alt_c_ptr->field_encounter_observation->random_values=std::array<std::uint8_t,2>{0,0};
        step_into(*step_ptr,unknown,numeric(unknown),*alt_c_ptr);const auto& explicit_sample=*step_ptr;
        require(!explicit_sample.unsupported &&
            explicit_sample.state.random_values_known==(mode==MatchTimingMode::original_backed) &&
            explicit_sample.state.demo_rng==unknown.demo_rng && explicit_sample.state.session.current.field.random_first==0 &&
            explicit_sample.state.session.current.field.random_second==0,"Explicit numeric sample was ignored or drew a logical frame");
        preserved(explicit_sample.state,unknown,false);direct_codecs_into(*scratch_ptr,explicit_sample.state);
        *alt_ptr=source;alt_ptr->session.physical_ball_distance62b.reset();direct_codecs_into(*alt_ptr,*alt_ptr);const auto& no_distance=*alt_ptr;
        direct_runtime_rejects_atomically(no_distance,numeric(no_distance),content);
        *alt_c_ptr=content;alt_c_ptr->field_encounter_observation=FieldEncounterObservation{};
        alt_c_ptr->field_encounter_observation->retained_flight_distance=std::uint8_t{77};
        step_into(*step_ptr,no_distance,numeric(no_distance),*alt_c_ptr);
        require(!step_ptr->unsupported && step_ptr->state.session.physical_ball_distance62b==77,
            "An explicit actual062B observation did not establish its independent known byte");
        direct_codecs_into(*scratch_ptr,step_ptr->state);
        alt_c_ptr->field_encounter_observation->retained_flight_distance=std::uint8_t{0};
        direct_runtime_rejects_atomically(source,numeric(source),*alt_c_ptr);
        for(const auto distance:{std::uint8_t{0},std::uint8_t{255}}) {
            *alt_ptr=source;alt_ptr->session.physical_ball_distance62b=distance;
            direct_codecs_into(*alt_ptr,*alt_ptr);const auto& known=*alt_ptr;
            step_into(*step_ptr,known,numeric(known),content);const auto& result=*step_ptr;
            dk_cmp_api_into(*pure_ptr,known.session,c,observed(distance));
            require(!result.unsupported && result.state.session.physical_ball_distance62b==distance &&
                session_bytes(result.state.session)==session_bytes(*pure_ptr),
                "Known zero/high actual062B was treated as absent or replaced with elapsed/default distance");
            preserved(result.state,known);direct_codecs_into(*scratch_ptr,result.state);
        }
        *alt_c_ptr=content;alt_c_ptr->data.reset();direct_runtime_rejects_atomically(source,numeric(source),*alt_c_ptr);
        *alt_c_ptr=content;
        if(!action)alt_c_ptr->data->direct_keeper_challenge.reset();else alt_c_ptr->data->direct_keeper_flow.reset();
        direct_runtime_rejects_atomically(source,numeric(source),*alt_c_ptr);
        *alt_c_ptr=content;alt_c_ptr->field_encounter_observation=FieldEncounterObservation{};
        alt_c_ptr->field_encounter_observation->presentation=FieldEncounterPresentation{};
        alt_c_ptr->field_encounter_observation->presentation->effect_random_first=std::uint8_t{128};
        direct_runtime_rejects_atomically(source,numeric(source),*alt_c_ptr);
    }
}
void postcheck_runs_once_without_content_and_stops_before_script10_ack() {
    auto c_ptr=std::make_unique<ShotContent>();
    auto source_ptr=std::make_unique<MatchRuntimeState>();
    auto pending_ptr=std::make_unique<MatchRuntimeState>();
    auto empty_ptr=std::make_unique<MatchContent>();
    auto out_ptr=std::make_unique<MatchStepResult>();
    auto pure_ptr=std::make_unique<PhaseSessionState>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto action:{std::uint8_t{0},std::uint8_t{2}})
    for(const auto choice:{std::uint8_t{5},std::uint8_t{6}}) {
        dk_rules_into(*c_ptr,choice);const auto& c=*c_ptr;
        dk_comp_gk_into(*source_ptr,side,action,choice,mode,c);const auto& source=*source_ptr;
        const auto before=saved(source);const auto input=client_input(source,255,255,true);
        require(input.kind==MatchInputKind::tick && !input.held && !input.pressed,"509 client invented an ACK before the actual postcheck");
        step_into(*out_ptr,source,input,*empty_ptr);const auto& out=*out_ptr;require(!out.unsupported,out.diagnostic.c_str());
        require(out.state.session.phase==FieldSessionPhase::direct_keeper_result_pending && out.events.size()==1 &&
            out.events[0].presentation.kind==ControlPresentationKind::script && out.events[0].presentation.id==10 &&
            out.state.session.area_sequence_result<=4 && out.state.session.physical_ball_distance62b==77,
            "Postcheck did not request exactly one script10 and stop at614");
        dk_postcheck_api_into(*pure_ptr,source.session);
        require(session_bytes(out.state.session)==session_bytes(*pure_ptr),
            "Runtime postcheck fabricated an outcome instead of using actual8E33");
        preserved(out.state,source);direct_codecs_into(*pending_ptr,out.state);const auto& pending=*pending_ptr;
        require(is_placeholder_presentation_pending(pending.session),"614 is missing its host presentation boundary");
        const auto ack=client_input(pending,255,255,true),tick=client_input(pending,255,255,false);
        require(ack.kind==MatchInputKind::presentation_complete && !ack.held && !ack.pressed &&
            tick.kind==MatchInputKind::tick && !tick.held && !tick.pressed,
            "614 client did not distinguish explicit ACK from an inert neutral tick");
        direct_runtime_rejects_atomically(pending,ack,*empty_ptr);
        direct_runtime_rejects_atomically(pending,tick,*empty_ptr);
        malformed_numeric_inputs(source,*empty_ptr);require(saved(source)==before,"Postcheck changed its source or ran a second reward");
    }
}
ShotContent result_and_recovery_rules(std::uint8_t choice) {
    auto c=rules(choice);
    c.stunned_keeper_thresholds=std::array<std::uint8_t,2>{100,0};
    c.direct_keeper_flow->dribble_result_thresholds=std::array<std::uint8_t,3>{180,60,0};
    c.experience=ExperienceContent{};auto& xp=*c.experience;xp.stage_bases.fill(100);
    xp.player_mappings[2]=2;xp.player_mappings[3]=3;xp.player_mappings[4]=4;
    xp.reward_factors={64,16,8,32,0};
    c.direct_keeper_shot_script=std::array<std::array<std::uint8_t,5>,7>{};
    for(auto& row:*c.direct_keeper_shot_script)row={240,180,100,20,0};
    c.movement=FieldPhaseContent{};c.movement->profiles.speeds.push_back({0,0});
    c.movement->geometry.direction_thresholds.fill(65535);
    for(auto& row:c.movement->targets.on_ball)row.fill(240);
    for(auto& row:c.movement->targets.off_ball)row.fill(240);
    c.boundary_restart=BoundaryRestartContent{};auto& b=*c.boundary_restart;
    b.throw_in_takers.fill(2);b.corner_team_flags=160;b.corner_action_row=30;b.corner_recipient_row=31;
    b.corner_action_choices.fill(34);
    for(unsigned i=0;i<10;++i)b.taker_navigation[i].fill(static_cast<std::uint8_t>(i+1u));
    c.goal_area_keeper_cells=std::array<std::uint8_t,9>{};c.goal_area_keeper_cells->fill(239);
    c.area_defense_menu->titles={41,42};
    c.area_defense_menu->field_icons=std::array<std::uint8_t,7>{61,62,63,64,65,66,67};
    c.action_menu->titles[0]=31;c.action_menu->backgrounds[0]=32;
    c.action_menu->directions[0]={2,0,255,1};
    c.field_encounter_comparison=FieldEncounterComparisonContent{};
    c.field_encounter_flow=FieldEncounterFlowContent{};
    c.ai_field_choice->empty_action2_options=std::array<std::uint8_t,118>{};
    c.ai_field_choice->empty_action2_options->fill(1);
    return c;
}
MatchRuntimeState direct_result_pending_source(std::uint8_t side,std::uint8_t action,std::uint8_t choice,
    std::uint8_t desired_result,MatchTimingMode mode,const ShotContent& c) {
    auto m=prepared_keeper(side,action,choice,mode,c);
    auto& f=m.session.current.field;
    f.roster[f.ball_owner].type=2;f.roster[side?0u:11u].type=3;
    f.keepers[0].penalty_duration=68;f.keepers[1].penalty_duration=188;
    f.keepers[0].timer=100;f.keepers[1].timer=100;
    f.keepers[0].penalty=12;f.keepers[1].penalty=14;
    m.session.action->move_effect=0;
    ClassicDirectKeeperComparisonObservation comp_obs{};
    comp_obs.random_values=std::array<std::uint8_t,2>{static_cast<std::uint8_t>(desired_result==4?0u:132u),0};
    comp_obs.retained62b=std::uint8_t{77};
    bool matched=false;
    for(const std::uint16_t power:{std::uint16_t{0},std::uint16_t{10},std::uint16_t{20},std::uint16_t{30},
        std::uint16_t{45},std::uint16_t{65},std::uint16_t{90},std::uint16_t{130},std::uint16_t{180},std::uint16_t{1000}}) {
        auto candidate=m.session;candidate.action->power=power;
        const auto compared=compare_classic_direct_keeper_defense(candidate,c,comp_obs).state;
        const auto pending=postcheck_classic_direct_keeper_defense(compared).state;
        if(pending.area_sequence_result==desired_result) {
            m.session=pending;matched=true;break;
        }
    }
    require(matched,"Failed to construct desired direct comparison result from pure comparator");
    project_field_random_memory(m.session.current.field,m.random_memory);
    validate_match_runtime(m);return direct_keeper_prefix_codecs(m);
}
void outlet_pending_592_acknowledges_to_574_and_resumes_flight() {
    auto distance_ptr=std::make_unique<PassDistanceContent>();distance_ptr->values.fill(7);const auto& distance=*distance_ptr;
    auto velocity_ptr=std::make_unique<BallVelocityContent>();velocity_ptr->quarter_wave.fill(256);const auto& velocity=*velocity_ptr;
    auto c_ptr=std::make_unique<ShotContent>();
    auto pending10_ptr=std::make_unique<MatchRuntimeState>();
    auto possessed_ptr=std::make_unique<MatchRuntimeState>();
    auto entry_c_ptr=std::make_unique<MatchContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    auto pending592_ptr=std::make_unique<MatchRuntimeState>();
    auto c58_ptr=std::make_unique<MatchContent>();
    auto alt_c_ptr=std::make_unique<MatchContent>();
    auto out_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto action:{std::uint8_t{0},std::uint8_t{2}})
    for(const auto choice:{std::uint8_t{5},std::uint8_t{6}}) {
        dk_res_rules_into(*c_ptr,choice);const auto& c=*c_ptr;
        const std::array<bool,2> hdc_variants{false,true};
        for(unsigned v=0;v<(side==11?2u:1u);++v) {
            const bool drop_home_hdc=hdc_variants[v];
            dk_res_pend_into(*pending10_ptr,side,action,choice,3,mode,c);const auto& pending10=*pending10_ptr;
            ClassicDirectKeeperResultObservation o10{};
            o10.presentation=FieldEncounterPresentation{64,9,std::uint8_t{161}};
            if((*pending10.session.special_move_context->defense_effect445)&252u)
                o10.presentation->effect_random_first=std::uint8_t{132};
            o10.post_script_random=std::array<std::uint8_t,2>{132,30};
            *possessed_ptr=pending10;auto& possessed=*possessed_ptr;
            dk_ack_api_into(possessed.session,pending10.session,c,o10);
            if(drop_home_hdc) {
                possessed.session.human_defense_choices.reset();
                possessed.session.area_defense.reset();
            }
            project_field_random_memory(possessed.session.current.field,possessed.random_memory);
            direct_codecs_into(possessed,possessed);
            const auto owning_side=possessed.session.current.field.side;
            require((owning_side==0)==(side==11),"Direct result 3 did not transfer side to opposing GK");
            *entry_c_ptr=MatchContent{};entry_c_ptr->boundary_restart_observation=BoundaryRestartObservation{};
            if(owning_side)entry_c_ptr->boundary_restart_observation->away_keeper_y=std::uint8_t{117};
            else entry_c_ptr->boundary_restart_observation->home_keeper_y=std::uint8_t{117};
            const auto entry_in=client_input(possessed,255,255,true);
            require(entry_in.kind==MatchInputKind::tick,"57 did not emit neutral tick");
            step_into(*step_ptr,possessed,entry_in,*entry_c_ptr);const auto& entered=*step_ptr;
            require(!entered.unsupported && entered.events.size()==1 &&
                entered.events[0].presentation.kind==ControlPresentationKind::script &&
                entered.events[0].presentation.id==58,
                entered.diagnostic.empty()?"57 did not enter 592 with script 58":entered.diagnostic.c_str());
            direct_codecs_into(*pending592_ptr,entered.state);const auto& pending592=*pending592_ptr;
            require(pending592.session.phase==FieldSessionPhase::keeper_outlet_pending &&
                !pending592.session.keeper_area && pending592.session.special_move_context->retained_area_counter61a==255 &&
                pending592.session.human_defense_choices.has_value()==!drop_home_hdc,
                "57 -> 592 setup lost direct history or retired 61A early");
            require(is_placeholder_presentation_pending(pending592.session),"592 must expose script58 ACK");
            const auto neutral_tick=client_input(pending592,255,255,false);
            const auto ack=client_input(pending592,255,255,true);
            require(neutral_tick.kind==MatchInputKind::tick && ack.kind==MatchInputKind::presentation_complete &&
                !ack.held && !ack.pressed,"592 client must require explicit presentation ACK");
            *c58_ptr=MatchContent{};auto& content58=*c58_ptr;content58.data=c;content58.pass_distance=distance;content58.ball_velocity=velocity;
            if(mode==MatchTimingMode::original_backed) {
                direct_runtime_rejects_atomically(pending592,ack,content58);
                content58.boundary_restart_observation=BoundaryRestartObservation{};
                content58.boundary_restart_observation->presentation=BoundaryRestartPresentation{64,9,{}};
                direct_runtime_rejects_atomically(pending592,ack,content58);
                content58.boundary_restart_observation->presentation->display_flags=std::uint8_t{161};
            }
            direct_runtime_rejects_atomically(pending592,neutral_tick,content58);
            dk_rejects_empty(pending592,ack);
            *alt_c_ptr=content58;alt_c_ptr->pass_distance.reset();
            direct_runtime_rejects_atomically(pending592,ack,*alt_c_ptr);
            for(unsigned which=0;which<9;++which) {
                auto bad_in=ack;*alt_c_ptr=content58;auto& bad_c=*alt_c_ptr;
                if(which==0)bad_in.sequence=pending592.last_sequence;
                else if(which==1)bad_in.held=1;
                else if(which==2)bad_in.pressed=128;
                else if(which==3)bad_in.action=MatchAction::shot;
                else if(which==4)bad_in.target=std::uint8_t{1};
                else if(which==5)bad_c.field_encounter_observation=FieldEncounterObservation{};
                else if(which==6)bad_c.direct_keeper_result_observation=ClassicDirectKeeperResultObservation{};
                else if(which==7) {
                    bad_c.boundary_restart_observation=bad_c.boundary_restart_observation.value_or(BoundaryRestartObservation{});
                    bad_c.boundary_restart_observation->away_keeper_y=std::uint8_t{117};
                } else {
                    bad_c.boundary_restart_observation=bad_c.boundary_restart_observation.value_or(BoundaryRestartObservation{});
                    bad_c.boundary_restart_observation->home_keeper_y=std::uint8_t{79};
                }
                direct_runtime_rejects_atomically(pending592,bad_in,bad_c);
            }
            const auto before592=saved(pending592);
            step_into(*step_ptr,pending592,ack,content58);const auto& stepped=*step_ptr;
            require(!stepped.unsupported && stepped.events.empty(),stepped.diagnostic.c_str());
            direct_codecs_into(*out_ptr,stepped.state);const auto& out=*out_ptr;const auto& os=out.session;
            require(os.phase==FieldSessionPhase::restart_flight_setup && !os.keeper_area && !os.area_defense &&
                !os.area_contact && os.shot_flight && os.shot_flight->counter==26 &&
                !os.special_move_context->retained_area_counter61a &&
                os.boundary_restart->retained_distance62b==os.shot_flight->distance &&
                os.physical_ball_distance62b==pending592.session.physical_ball_distance62b &&
                os.human_defense_choices.has_value()==pending592.session.human_defense_choices.has_value() &&
                os.current.field.elapsed==pending592.session.current.field.elapsed &&
                os.current.field.selected_defenders==1 && os.scheduling->selected_ids[0]==os.current.field.side &&
                os.keeper_menu_action==choice && out.retained_defense_action==choice &&
                out.ball_fraction && out.ball_fraction->x==17 && out.ball_fraction->y==211 &&
                out.demo_rng==pending592.demo_rng && saved(pending592)==before592,
                "592 -> 574 violated direct cleanup, 61A retirement, or fraction/043D/RNG invariants");
            const auto flight_in=client_input(out,0,0,true);
            require(flight_in.kind==MatchInputKind::tick && !flight_in.held && !flight_in.pressed,
                "574 direct setup did not advance with neutral numeric tick");
            *alt_c_ptr=content58;auto& flight_c=*alt_c_ptr;flight_c.boundary_restart_observation.reset();
            if(mode==MatchTimingMode::original_backed) {
                flight_c.boundary_restart_observation=BoundaryRestartObservation{};
                flight_c.boundary_restart_observation->position=AreaShotFlightPosition{17,211,0,0};
                flight_c.boundary_restart_observation->retained_flight_distance=os.shot_flight->distance;
            }
            step_into(*step_ptr,out,flight_in,flight_c);const auto& flight_step=*step_ptr;
            require(!flight_step.unsupported &&
                (flight_step.state.session.phase==FieldSessionPhase::restart_flight_ready ||
                 flight_step.state.session.phase==FieldSessionPhase::restart_flight_arrival) &&
                flight_step.state.session.keeper_menu_action==choice &&
                flight_step.state.retained_defense_action==choice,
                flight_step.diagnostic.c_str());
            direct_codecs_into(*scratch_ptr,flight_step.state);
        }
    }
}
void direct_recovery_616_closes_out_of_play_area_and_control_from_all_origins() {
    auto distance_ptr=std::make_unique<PassDistanceContent>();distance_ptr->values.fill(7);
    const auto& distance=*distance_ptr;
    auto velocity_ptr=std::make_unique<BallVelocityContent>();velocity_ptr->quarter_wave.fill(256);
    const auto& velocity=*velocity_ptr;
    const auto make_616=[&](MatchRuntimeState& out_state,std::uint8_t side,std::uint8_t choice,MatchTimingMode mode,unsigned origin_kind,
        const ShotContent& c) {
        // origin_kind: 0=script10 code 2, 1=script12 op2 (selected_defenders=0), 2=script13 code 2 (cursor=216)
        auto pending10=std::make_unique<MatchRuntimeState>(
            direct_result_pending_source(side,origin_kind==2?2:0,choice,origin_kind==0?2:0,mode,c));
        auto& f=pending10->session.current.field;
        for(auto& p:f.motion){p.x=132u<<8;p.y=124u<<8;p.status=0;}
        if(origin_kind==1) {
            f.motion[field_motion_index(static_cast<std::uint8_t>((side^11u)+2u))].x=130u<<8;
        }
        ClassicDirectKeeperResultObservation o10{};
        o10.presentation=FieldEncounterPresentation{64,9,std::uint8_t{161}};
        const auto effect=pending10->session.area_sequence_result<2?pending10->session.action->move_effect:
            *pending10->session.special_move_context->defense_effect445;
        if(effect&252u)o10.presentation->effect_random_first=std::uint8_t{132};
        o10.post_script_random=std::array<std::uint8_t,2>{origin_kind==2?std::uint8_t{59}:std::uint8_t{132},30};
        auto after10=std::make_unique<MatchRuntimeState>(*pending10);
        after10->session=acknowledge_classic_direct_keeper_result(pending10->session,c,o10).state;
        project_field_random_memory(after10->session.current.field,after10->random_memory);
        direct_codecs_into(*after10,*after10);
        if(origin_kind==0){out_state=std::move(*after10);return;}
        auto next_c=std::make_unique<MatchContent>();next_c->data=c;
        ClassicDirectKeeperResultObservation o_fin{};
        o_fin.presentation=FieldEncounterPresentation{64,9,std::uint8_t{161}};
        o_fin.post_script_random=std::array<std::uint8_t,2>{35,241};
        if(origin_kind==1) {
            o_fin.shot_script=ClassicDirectKeeperShotScriptObservation{after10->session.recovery->x_jitter_control,std::uint8_t{150}};
        }
        next_c->direct_keeper_result_observation=o_fin;
        const auto ack=client_input(*after10,255,255,true);
        auto stepped=std::make_unique<MatchStepResult>();
        step_into(*stepped,*after10,ack,*next_c);
        require(!stepped->unsupported && stepped->state.session.phase==FieldSessionPhase::direct_keeper_recovery_pending,
            stepped->diagnostic.empty()?"Script 12/13 did not reach 616":stepped->diagnostic.c_str());
        direct_codecs_into(out_state,stepped->state);
    };
    const auto prep_content=[&](MatchContent& mc,const ShotContent& c,bool with_motion=true) {
        mc=MatchContent{};mc.data=c;mc.pass_distance=distance;mc.ball_velocity=velocity;
        if(with_motion){mc.field_encounter_observation=FieldEncounterObservation{};
            mc.field_encounter_observation->movement_motion532=std::uint8_t{4};}
    };
    auto c_ptr=std::make_unique<ShotContent>(result_and_recovery_rules(5));
    const auto& c=*c_ptr;
    auto s616_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto out_ptr=std::make_unique<MatchRuntimeState>();
    auto extra_ptr=std::make_unique<MatchRuntimeState>();
    auto mc_ptr=std::make_unique<MatchContent>();
    auto alt_mc_ptr=std::make_unique<MatchContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        // 1. Out-of-play (!inside_field via 9070 jitter) across all 3 origins + throw_in/goal_kick/corner + $9070 owner 20 cleanup:
        for(const unsigned origin:{0u,1u,2u}) {
            struct BoundaryCase{
                std::uint8_t bx,by,r1,r2;
                BoundaryRestartCaller caller;
                std::uint8_t script;
                bool special20;
            };
            const BoundaryCase cases[]{
                {132,84,129,0,BoundaryRestartCaller::throw_in,41,false},
                {static_cast<std::uint8_t>(side==0?52:204),124,0,static_cast<std::uint8_t>(side==0?129:1),
                    BoundaryRestartCaller::goal_kick,39,true},
                {static_cast<std::uint8_t>(side==0?204:52),88,0,static_cast<std::uint8_t>(side==0?1:129),
                    BoundaryRestartCaller::corner,36,false}
            };
            for(const auto& bc:cases) {
                make_616(*s616_ptr,side,5,mode,origin,c);auto& s616=*s616_ptr;
                auto& f=s616.session.current.field;
                f.ball_x=bc.bx;f.ball_y=bc.by;f.ball_cell=field_cell_at(bc.bx,bc.by);
                f.motion[0].status=7;f.keepers[1].penalty=9;
                const bool test_owner20=bc.special20 && side==11;
                if(test_owner20) {
                    f.ball_owner=20;f.roster[20].stamina=0x01ab;
                    s616.session.recovery->special_owner_flags=128;
                }
                prep_content(*mc_ptr,c,false);auto& mc=*mc_ptr;
                if(mode==MatchTimingMode::original_backed) {
                    f.random_first=bc.r1;f.random_second=bc.r2;s616.random_values_known=true;
                    project_field_random_memory(f,s616.random_memory);
                } else {
                    mc.field_encounter_observation=FieldEncounterObservation{};
                    mc.field_encounter_observation->random_values=std::array<std::uint8_t,2>{bc.r1,bc.r2};
                }
                direct_codecs_into(s616,s616);
                const auto old_strength32=s616.session.special_move_context->prepared_strength32;
                const auto in=client_input(s616,255,255,true);
                require(in.kind==MatchInputKind::tick && !in.held && !in.pressed,"616 did not map to tick");
                step_into(*step_ptr,s616,in,mc);const auto& res=*step_ptr;
                require(!res.unsupported && res.events.size()==1 &&
                    res.events[0].presentation.kind==ControlPresentationKind::script &&
                    res.events[0].presentation.id==bc.script,
                    res.diagnostic.empty()?"616 out-of-play did not emit restart script":res.diagnostic.c_str());
                direct_codecs_into(*out_ptr,res.state);const auto& out=*out_ptr;const auto& os=out.session;
                require(os.phase==FieldSessionPhase::restart_options_pending && os.boundary_restart &&
                    os.boundary_restart->caller==bc.caller &&
                    !os.current.field.motion[0].status && !os.current.field.keepers[0].stun &&
                    !os.current.field.keepers[1].stun && !os.current.field.keepers[1].penalty &&
                    !os.area_contact && !os.keeper_menu_action && out.retained_defense_action==5 &&
                    os.special_move_context && os.special_move_context->prepared_strength32==old_strength32 &&
                    (!test_owner20 || (!os.recovery->special_owner_flags && os.current.field.roster[20].stamina==0x0100)),
                    "616 out-of-play failed 8CA4 cleanup, 9070 owner20 handling, or retained history");
            }
        }
        // 2. Interior goal-area ($8C31 -> $801E -> keeper_area_prepared) covering opponent box (menu_route 1) and own box (menu_route 2):
        for(const unsigned origin:{0u,1u,2u})
        for(const std::uint8_t box_x:{std::uint8_t{60},std::uint8_t{196}}) {
            make_616(*s616_ptr,side,5,mode,origin,c);auto& s616=*s616_ptr;
            auto& f=s616.session.current.field;
            f.ball_x=box_x;f.ball_y=124;f.ball_cell=26; // retain stale 05FE cell intentionally
            for(auto& p:f.motion){p.x=box_x<<8;p.y=124u<<8;p.status=0;}
            const auto keeper=static_cast<std::uint8_t>(side^11u);
            f.motion[field_motion_index(static_cast<std::uint8_t>(keeper+1u))].x=200u<<8;
            f.random_first=0;f.random_second=0;
            if(mode==MatchTimingMode::original_backed){s616.random_values_known=true;project_field_random_memory(f,s616.random_memory);}
            direct_codecs_into(s616,s616);
            prep_content(*mc_ptr,c,mode==MatchTimingMode::original_backed);auto& mc=*mc_ptr;
            if(mode==MatchTimingMode::provisional_demo) {
                mc.field_encounter_observation=FieldEncounterObservation{};
                mc.field_encounter_observation->random_values=std::array<std::uint8_t,2>{0,0};
                mc.field_encounter_observation->movement_motion532=std::uint8_t{4};
            }
            step_into(*step_ptr,s616,client_input(s616,255,255,true),mc);const auto& res=*step_ptr;
            require(!res.unsupported && res.events.empty(),res.diagnostic.c_str());
            direct_codecs_into(*out_ptr,res.state);const auto& out=*out_ptr;const auto& os=out.session;
            const auto expected_route=static_cast<std::uint8_t>((box_x<80?0:11)==os.current.field.side?2:1);
            require(os.phase==FieldSessionPhase::keeper_area_prepared && os.keeper_area &&
                os.keeper_area->selection_counter==255 && os.current.field.ball_cell==26 &&
                os.control->motion_requested==4 && !os.area_contact && !os.area_defense && !os.area_ai_target &&
                os.action->menu_route==expected_route &&
                (!os.special_move_context || !os.special_move_context->prepared_strength32) &&
                (!os.special_move_context || !os.special_move_context->retained_area_counter61a) &&
                os.current.field.selected_defenders<=5,
                "616 -> 801E goal-area preparation violated state invariants");
            if(expected_route==1) {
                const auto ack=client_input(out,255,255,true);
                require(ack.kind==MatchInputKind::presentation_complete,"Menu-route 1 area_prepared must expect presentation ACK");
                prep_content(*alt_mc_ptr,c,false);auto& open_c=*alt_mc_ptr;
                if(mode==MatchTimingMode::original_backed) {
                    open_c.field_encounter_observation=FieldEncounterObservation{};
                    open_c.field_encounter_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{161}};
                    open_c.field_encounter_observation->random_values=std::array<std::uint8_t,2>{0,0};
                }
                step_into(*step_ptr,out,ack,open_c);const auto& opened=*step_ptr;
                require(!opened.unsupported &&
                    (opened.state.session.phase==FieldSessionPhase::human_action_menu ||
                     opened.state.session.phase==FieldSessionPhase::keeper_area_choices_done ||
                     opened.state.session.phase==FieldSessionPhase::keeper_area_defense_ready),
                    opened.diagnostic.empty()?"Failed downstream area menu opening from 616 -> 801E":opened.diagnostic.c_str());
                direct_codecs_into(*scratch_ptr,opened.state);
            }
        }
        // 3. Interior non-area ($8C31 -> script 44 -> recovered_owner (5) -> control_ready (9) -> home open play):
        for(const unsigned origin:{0u,1u,2u})
        for(const std::uint8_t winner_side:{std::uint8_t{0},std::uint8_t{11}}) {
            make_616(*s616_ptr,side,5,mode,origin,c);auto& s616=*s616_ptr;
            auto& f=s616.session.current.field;
            f.ball_x=132;f.ball_y=124;f.ball_cell=field_cell_at(132,124);
            for(auto& p:f.motion){p.x=230u<<8;p.y=124u<<8;p.status=0;}
            const auto winner_id=static_cast<std::uint8_t>(winner_side?17u:6u);
            auto& winner=f.motion[field_motion_index(winner_id)];winner.x=132u<<8;winner.y=124u<<8;winner.status=0;
            f.random_first=0;f.random_second=0;
            if(mode==MatchTimingMode::original_backed){s616.random_values_known=true;project_field_random_memory(f,s616.random_memory);}
            direct_codecs_into(s616,s616);
            prep_content(*mc_ptr,c,mode==MatchTimingMode::original_backed);
            step_into(*step_ptr,s616,client_input(s616,255,255,true),*mc_ptr);const auto& res=*step_ptr;
            require(!res.unsupported && res.events.size()==1 &&
                res.events[0].presentation.kind==ControlPresentationKind::script &&
                res.events[0].presentation.id==44,
                res.diagnostic.empty()?"616 interior recovery did not emit script 44":res.diagnostic.c_str());
            direct_codecs_into(*out_ptr,res.state);const auto& rec5=*out_ptr;
            require(rec5.session.phase==FieldSessionPhase::recovered_owner && rec5.session.current.field.side==winner_side &&
                rec5.session.current.field.ball_owner==winner_id && rec5.session.keeper_menu_action==5 &&
                rec5.retained_defense_action==5 && is_placeholder_presentation_pending(rec5.session) &&
                (mode==MatchTimingMode::original_backed || rec5.demo_rng!=s616.demo_rng),
                "616 -> recovered_owner failed invariants or placeholder check");
            const auto wait5=client_input(rec5,255,255,false),ack5=client_input(rec5,255,255,true);
            require(wait5.kind==MatchInputKind::tick && ack5.kind==MatchInputKind::presentation_complete &&
                !ack5.held && !ack5.pressed,"recovered_owner client mapping mismatch");
            prep_content(*mc_ptr,c,false);auto& c5=*mc_ptr;
            if(mode==MatchTimingMode::original_backed) {
                direct_runtime_rejects_atomically(rec5,ack5,c5);
                c5.field_encounter_observation=FieldEncounterObservation{};
                c5.field_encounter_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{161}};
            }
            // Atomic rejections on recovered_owner (5):
            for(unsigned which=0;which<9;++which) {
                auto bad_in=ack5;*alt_mc_ptr=c5;auto& bad_c=*alt_mc_ptr;
                if(which==0)bad_in.sequence=rec5.last_sequence;
                else if(which==1)bad_in.kind=MatchInputKind::tick;
                else if(which==2)bad_in.held=1;
                else if(which==3)bad_in.pressed=128;
                else if(which==4)bad_in.action=MatchAction::shot;
                else if(which==5)bad_in.target=std::uint8_t{2};
                else if(which==6){bad_c.boundary_restart_observation=BoundaryRestartObservation{};}
                else if(which==7){
                    bad_c.field_encounter_observation=bad_c.field_encounter_observation.value_or(FieldEncounterObservation{});
                    bad_c.field_encounter_observation->movement_motion532=std::uint8_t{1};
                } else {
                    bad_c.field_encounter_observation=bad_c.field_encounter_observation.value_or(FieldEncounterObservation{});
                    bad_c.field_encounter_observation->presentation=FieldEncounterPresentation{1,0,std::uint8_t{161}};
                }
                direct_runtime_rejects_atomically(rec5,bad_in,bad_c);
            }
            step_into(*step_ptr,rec5,ack5,c5);
            require(!step_ptr->unsupported && !step_ptr->events.empty(),step_ptr->diagnostic.c_str());
            direct_codecs_into(*extra_ptr,step_ptr->state);auto& ctrl9=*extra_ptr;
            require(ctrl9.session.phase==FieldSessionPhase::control_ready && ctrl9.session.keeper_menu_action==5 &&
                ctrl9.retained_defense_action==5,"recovered_owner -> control_ready failed invariants");
            if(winner_side==0) {
                ctrl9.session.phase=FieldSessionPhase::action_menu_pending;
                ctrl9.session.action->menu_route=0;
                direct_codecs_into(ctrl9,ctrl9);
                ctrl9.session=open_human_action_menu(ctrl9.session,*c.action_menu).state;
                direct_codecs_into(ctrl9,ctrl9);
                require(ctrl9.session.phase==FieldSessionPhase::human_action_menu &&
                    ctrl9.session.keeper_menu_action==5,
                    "control_ready -> human_action_menu broke retained 043D codec");
                *alt_mc_ptr=MatchContent{};auto& dribble_c=*alt_mc_ptr;dribble_c.data=c;
                if(mode==MatchTimingMode::original_backed) {
                    dribble_c.field_encounter_observation=FieldEncounterObservation{};
                    dribble_c.field_encounter_observation->random_values=std::array<std::uint8_t,2>{0,0};
                }
                step_into(*step_ptr,ctrl9,{MatchInputKind::tick,ctrl9.last_sequence+1,129,129},dribble_c);
                require(!step_ptr->unsupported && step_ptr->state.session.phase==FieldSessionPhase::attack_choice_pending &&
                    step_ptr->state.session.keeper_menu_action==5,
                    step_ptr->diagnostic.empty()?"Home action menu poll failed to enter attack_choice_pending":step_ptr->diagnostic.c_str());
                direct_codecs_into(ctrl9,step_ptr->state);
                step_into(*step_ptr,ctrl9,{MatchInputKind::tick,ctrl9.last_sequence+1,0,0},dribble_c);
                require(!step_ptr->unsupported && !step_ptr->state.session.keeper_menu_action,
                    step_ptr->diagnostic.empty()?"Home dribble dispatch did not retire keeper_menu_action cleanly":step_ptr->diagnostic.c_str());
                direct_codecs_into(*scratch_ptr,step_ptr->state);
            }
        }
        // 4. Atomic rejections on 616 (direct_keeper_recovery_pending):
        make_616(*s616_ptr,side,5,mode,0,c);auto& s616=*s616_ptr;
        s616.session.current.field.ball_x=132;s616.session.current.field.ball_y=124;
        s616.session.current.field.ball_cell=field_cell_at(132,124);
        if(mode==MatchTimingMode::original_backed){s616.random_values_known=true;project_field_random_memory(s616.session.current.field,s616.random_memory);}
        direct_codecs_into(s616,s616);
        prep_content(*mc_ptr,c,mode==MatchTimingMode::original_backed);const auto& ok_c=*mc_ptr;
        *alt_mc_ptr=MatchContent{};
        direct_runtime_rejects_atomically(s616,numeric(s616),*alt_mc_ptr);
        for(unsigned which=0;which<9;++which) {
            auto bad_in=numeric(s616);*alt_mc_ptr=ok_c;auto& bad_c=*alt_mc_ptr;
            if(which==0)bad_in.sequence=s616.last_sequence;
            else if(which==1)bad_in.kind=MatchInputKind::presentation_complete;
            else if(which==2)bad_in.held=1;
            else if(which==3)bad_in.pressed=128;
            else if(which==4)bad_in.action=MatchAction::pass;
            else if(which==5)bad_in.target=std::uint8_t{3};
            else if(which==6)bad_c.direct_keeper_result_observation=ClassicDirectKeeperResultObservation{};
            else if(which==7)bad_c.boundary_restart_observation=BoundaryRestartObservation{};
            else {bad_c.field_encounter_observation=bad_c.field_encounter_observation.value_or(FieldEncounterObservation{});
                bad_c.field_encounter_observation->opening_blink=std::uint8_t{7};}
            direct_runtime_rejects_atomically(s616,bad_in,bad_c);
        }
        if(mode==MatchTimingMode::original_backed) {
            *alt_mc_ptr=ok_c;alt_mc_ptr->field_encounter_observation->movement_motion532.reset();
            direct_runtime_rejects_atomically(s616,numeric(s616),*alt_mc_ptr);
            *scratch_ptr=s616;scratch_ptr->random_values_known=false;scratch_ptr->random_index.reset();
            direct_codecs_into(*scratch_ptr,*scratch_ptr);
            direct_runtime_rejects_atomically(*scratch_ptr,numeric(*scratch_ptr),ok_c);
        }
        *alt_mc_ptr=ok_c;alt_mc_ptr->data->movement.reset();
        direct_runtime_rejects_atomically(s616,numeric(s616),*alt_mc_ptr);
    }
}
void outlet_593_to_592_to_574_and_flight() {
    auto distance_ptr=std::make_unique<PassDistanceContent>();distance_ptr->values.fill(7);const auto& distance=*distance_ptr;
    auto velocity_ptr=std::make_unique<BallVelocityContent>();velocity_ptr->quarter_wave.fill(256);const auto& velocity=*velocity_ptr;
    auto c_ptr=std::make_unique<ShotContent>();
    auto pending10_ptr=std::make_unique<MatchRuntimeState>();
    auto decided_ptr=std::make_unique<MatchRuntimeState>();
    auto entry_ptr=std::make_unique<MatchRuntimeState>();
    auto pending592_ptr=std::make_unique<MatchRuntimeState>();
    auto s574_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto entry_c_ptr=std::make_unique<MatchContent>();
    auto bad_y_ptr=std::make_unique<MatchContent>();
    auto c58_ptr=std::make_unique<MatchContent>();
    auto flight_c_ptr=std::make_unique<MatchContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto choice:{std::uint8_t{5},std::uint8_t{6}}) {
        dk_res_rules_into(*c_ptr,choice);auto& c=*c_ptr;
        dk_res_pend_into(*pending10_ptr,side,0,choice,0,mode,c);auto& pending10=*pending10_ptr;
        pending10.session.current.field.ball_cell=field_cell_at(
            pending10.session.current.field.ball_x,pending10.session.current.field.ball_y);
        pending10.session.recovery->attack_subtype=std::uint8_t{3};
        // Force result_code=1 after stunned comparison.
        c.stunned_keeper_thresholds=std::array<std::uint8_t,2>{255,0};
        ClassicDirectKeeperResultObservation o10{};
        o10.presentation=FieldEncounterPresentation{64,9,std::uint8_t{161}};
        const auto eff10=pending10.session.area_sequence_result<2u?
            pending10.session.action->move_effect:*pending10.session.special_move_context->defense_effect445;
        if(eff10&252u)o10.presentation->effect_random_first=std::uint8_t{10};
        o10.post_script_random=std::array<std::uint8_t,2>{10,30};
        *decided_ptr=pending10;auto& decided=*decided_ptr;
        dk_ack_api_into(decided.session,pending10.session,c,o10);
        require(decided.session.phase==FieldSessionPhase::stunned_keeper_decided &&
            decided.session.area_sequence_result==1,
            "Prepared direct stunned shot did not reach result 1");
        ClassicDirectKeeperResultObservation o12{};
        o12.presentation=FieldEncounterPresentation{64,9,std::uint8_t{161}};
        o12.post_script_random=std::array<std::uint8_t,2>{44,21};
        *entry_ptr=decided;auto& entry=*entry_ptr;
        dk_shot_finish_api_into(entry.session,decided.session,c,o12);
        project_field_random_memory(entry.session.current.field,entry.random_memory);
        direct_codecs_into(entry,entry);
        require(entry.session.phase==FieldSessionPhase::keeper_outlet_entry &&
            entry.session.current.field.side==(side^11u) &&
            entry.session.current.field.keepers[static_cast<std::size_t>((side^11u)/11u)].stun!=0,
            "Script12 result 1 special stop did not enter 593 keeper_outlet_entry");
        const auto in=client_input(entry,255,255,true);
        require(in.kind==MatchInputKind::tick && !in.held && !in.pressed,"593 must emit neutral tick");
        *entry_c_ptr=MatchContent{};auto& entry_c=*entry_c_ptr;entry_c.boundary_restart_observation=BoundaryRestartObservation{};
        const auto owning_side=entry.session.current.field.side;
        if(owning_side)entry_c.boundary_restart_observation->away_keeper_y=std::uint8_t{117};
        else entry_c.boundary_restart_observation->home_keeper_y=std::uint8_t{117};
        // Reject missing/bad keeper_y and wrong input atomically.
        dk_rejects_empty(entry,in);
        *bad_y_ptr=entry_c;
        if(owning_side)bad_y_ptr->boundary_restart_observation->away_keeper_y=std::uint8_t{79};
        else bad_y_ptr->boundary_restart_observation->home_keeper_y=std::uint8_t{79};
        direct_runtime_rejects_atomically(entry,in,*bad_y_ptr);
        auto bad_ack=in;bad_ack.kind=MatchInputKind::presentation_complete;
        direct_runtime_rejects_atomically(entry,bad_ack,entry_c);
        step_into(*step_ptr,entry,in,entry_c);const auto& res=*step_ptr;
        require(!res.unsupported && res.events.size()==1 &&
            res.events[0].presentation.kind==ControlPresentationKind::script &&
            res.events[0].presentation.id==58,
            res.diagnostic.empty()?"593 did not transition to 592 with script 58":res.diagnostic.c_str());
        direct_codecs_into(*pending592_ptr,res.state);const auto& pending592=*pending592_ptr;
        require(pending592.session.phase==FieldSessionPhase::keeper_outlet_pending &&
            pending592.session.current.field.ball_owner==owning_side &&
            pending592.session.current.field.keepers[static_cast<std::size_t>(owning_side/11u)].stun==0 &&
            pending592.session.action->action==1 && pending592.session.recovery->attack_subtype==0 &&
            pending592.session.boundary_restart &&
            pending592.session.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet &&
            pending592.session.special_move_context->retained_area_counter61a==255 &&
            pending592.retained_defense_action==choice,
            "593 -> 592 violated DDFD state invariants");
        *c58_ptr=MatchContent{};auto& c58=*c58_ptr;c58.data=c;c58.pass_distance=distance;c58.ball_velocity=velocity;
        if(mode==MatchTimingMode::original_backed) {
            c58.boundary_restart_observation=BoundaryRestartObservation{};
            c58.boundary_restart_observation->presentation=BoundaryRestartPresentation{64,9,std::uint8_t{161}};
        }
        step_into(*step_ptr,pending592,client_input(pending592,255,255,true),c58);const auto& step574=*step_ptr;
        require(!step574.unsupported && step574.state.session.phase==FieldSessionPhase::restart_flight_setup &&
            step574.state.session.shot_flight && step574.state.session.shot_flight->counter==26,
            step574.diagnostic.empty()?"592 from 593 did not reach 574":step574.diagnostic.c_str());
        direct_codecs_into(*s574_ptr,step574.state);const auto& s574=*s574_ptr;
        *flight_c_ptr=c58;auto& flight_c=*flight_c_ptr;flight_c.boundary_restart_observation.reset();
        if(mode==MatchTimingMode::original_backed) {
            flight_c.boundary_restart_observation=BoundaryRestartObservation{};
            flight_c.boundary_restart_observation->position=AreaShotFlightPosition{17,211,0,0};
            flight_c.boundary_restart_observation->retained_flight_distance=s574.session.shot_flight->distance;
        }
        step_into(*step_ptr,s574,client_input(s574,0,0,true),flight_c);const auto& flight=*step_ptr;
        require(!flight.unsupported &&
            (flight.state.session.phase==FieldSessionPhase::restart_flight_ready ||
             flight.state.session.phase==FieldSessionPhase::restart_flight_arrival),
            flight.diagnostic.empty()?"574 from 593 failed to begin E73E flight":flight.diagnostic.c_str());
        direct_codecs_into(*scratch_ptr,flight.state);
    }
}
void foul_617_to_route5_choice_preserving_direct_history() {
    auto c_ptr=std::make_unique<ShotContent>();
    auto pending10_ptr=std::make_unique<MatchRuntimeState>();
    auto foul617_ptr=std::make_unique<MatchRuntimeState>();
    auto s537_ptr=std::make_unique<MatchRuntimeState>();
    auto s40_ptr=std::make_unique<MatchRuntimeState>();
    auto s42_ptr=std::make_unique<MatchRuntimeState>();
    auto s540_ptr=std::make_unique<MatchRuntimeState>();
    auto cur_ptr=std::make_unique<MatchRuntimeState>();
    auto route5_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto mc_ptr=std::make_unique<MatchContent>();
    auto alt_c_ptr=std::make_unique<MatchContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto action:{std::uint8_t{0},std::uint8_t{2}})
    for(const auto choice:{std::uint8_t{5},std::uint8_t{6}}) {
        dk_res_rules_into(*c_ptr,choice);auto& c=*c_ptr;
        c.restart_formations=RestartFormationContent{};
        for(unsigned row=0;row<c.restart_formations->cells.size();++row) {
            c.restart_formations->cells[row].fill(110);
            c.restart_formations->cells[row][0]=255;
            c.restart_formations->cells[row][11]=255;
        }
        c.action_menu->backgrounds[5]=71;c.action_menu->titles[5]=72;
        c.action_menu->directions[5]={7,8,9,255};
        c.goal_foul_menu=GoalFoulMenuContent{73,74};
        dk_res_pend_into(*pending10_ptr,side,action,choice,4,mode,c);const auto& pending10=*pending10_ptr;
        ClassicDirectKeeperResultObservation o10{};
        o10.presentation=FieldEncounterPresentation{64,9,std::uint8_t{161}};
        o10.presentation->effect_random_first=std::uint8_t{132};
        o10.post_script_random=std::array<std::uint8_t,2>{132,30};
        *foul617_ptr=pending10;auto& foul617=*foul617_ptr;
        dk_ack_api_into(foul617.session,pending10.session,c,o10);
        foul617.session.area_defender_cursor=std::uint8_t{2};
        foul617.session.saved_ball_flight_flag=std::uint8_t{1};
        project_field_random_memory(foul617.session.current.field,foul617.random_memory);
        direct_codecs_into(foul617,foul617);
        require(foul617.session.phase==FieldSessionPhase::direct_keeper_foul_pending,"Did not construct 617 state");
        const auto in=client_input(foul617,255,255,true);
        require(in.kind==MatchInputKind::tick && !in.held && !in.pressed,"617 must emit neutral tick");
        *mc_ptr=MatchContent{};mc_ptr->data=c;const auto& mc=*mc_ptr;
        direct_runtime_rejects_atomically(foul617,{MatchInputKind::presentation_complete,in.sequence,0,0},mc);
        *alt_c_ptr=mc;alt_c_ptr->boundary_restart_observation=BoundaryRestartObservation{};
        direct_runtime_rejects_atomically(foul617,in,*alt_c_ptr);
        step_into(*step_ptr,foul617,in,mc);const auto& step537=*step_ptr;
        require(!step537.unsupported && step537.events.size()==2 &&
            step537.events[0].presentation.kind==ControlPresentationKind::script && step537.events[0].presentation.id==31 &&
            step537.events[1].presentation.kind==ControlPresentationKind::script && step537.events[1].presentation.id==55,
            step537.diagnostic.empty()?"617 did not emit scripts 31 & 55":step537.diagnostic.c_str());
        direct_codecs_into(*s537_ptr,step537.state);const auto& s537=*s537_ptr;
        require(s537.session.phase==FieldSessionPhase::restart_options_pending &&
            s537.session.boundary_restart &&
            s537.session.boundary_restart->caller==BoundaryRestartCaller::goal_foul &&
            !s537.session.area_defense &&
            s537.session.human_defense_choices.has_value()==foul617.session.human_defense_choices.has_value() &&
            s537.session.current.field.selected_defenders==1 &&
            s537.session.scheduling->selected_ids[0]==static_cast<std::uint8_t>(side^11u) &&
            s537.session.keeper_menu_action==choice && s537.retained_defense_action==choice &&
            s537.session.physical_ball_distance62b==77 &&
            s537.session.area_contact && s537.session.area_contact->result==4 &&
            s537.session.saved_ball_flight_flag==1 && !s537.session.recovery->ball_variant &&
            s537.session.area_defender_cursor==2 && s537.session.area_sequence_result==4 &&
            s537.session.special_move_context->prepared_strength32==foul617.session.special_move_context->prepared_strength32,
            "617 -> 537 lost retained direct history or failed 94CF invariants");
        auto step_obs=[&](MatchRuntimeState& out_s,const MatchRuntimeState& cur,MatchInput ev) {
            if(mode==MatchTimingMode::original_backed && boundary_restart_needs_acknowledgement(cur.session.phase))
                ev.kind=MatchInputKind::presentation_complete;
            *alt_c_ptr=MatchContent{};alt_c_ptr->data=c;
            if(mode==MatchTimingMode::original_backed) {
                alt_c_ptr->boundary_restart_observation=BoundaryRestartObservation{};
                alt_c_ptr->boundary_restart_observation->presentation=BoundaryRestartPresentation{64,0,std::uint8_t{161}};
            }
            step_into(*step_ptr,cur,ev,*alt_c_ptr);
            if(step_ptr->unsupported)throw std::runtime_error("617 downstream step failed phase="+
                std::to_string(static_cast<unsigned>(cur.session.phase))+" cap="+
                std::to_string(static_cast<unsigned>(*step_ptr->unsupported))+" diag="+step_ptr->diagnostic);
            direct_codecs_into(out_s,step_ptr->state);
        };
        step_obs(*s40_ptr,s537,client_input(s537,0,0,true));const auto& s40=*s40_ptr;
        require(s40.session.phase==FieldSessionPhase::restart_options && s40.session.restart_options &&
            s40.session.restart_options->goal_area && s40.session.saved_ball_flight_flag==1 &&
            !s40.session.recovery->ball_variant,"537 did not open goal-foul restart options 40");
        step_obs(*s42_ptr,s40,client_input(s40,128,128,true));const auto& s42=*s42_ptr;
        require(s42.session.phase==FieldSessionPhase::restart_options_done,"Options confirm did not reach 42");
        step_obs(*s540_ptr,s42,client_input(s42,0,0,true));const auto& s540=*s540_ptr;
        require(s540.session.phase==FieldSessionPhase::restart_position_ready,"42 did not reach 540");
        step_obs(*cur_ptr,s540,client_input(s540,0,0,true));auto& cur=*cur_ptr;
        if(side==0) {
            require(cur.session.phase==FieldSessionPhase::restart_taker_poll,"HOME foul did not stop at taker poll");
            step_obs(*scratch_ptr,cur,client_input(cur,0,128,true));cur=*scratch_ptr;
        }
        require(cur.session.phase==FieldSessionPhase::restart_formation_ready &&
            cur.session.boundary_restart->foul_formation==5,"617 foul did not enter formation 5");
        step_into(*step_ptr,cur,client_input(cur,0,0,true),mc);const auto& s_form=*step_ptr;
        require(!s_form.unsupported && s_form.events.size()==1 &&
            s_form.events[0].presentation.kind==ControlPresentationKind::script &&
            s_form.events[0].presentation.id==32,"Formation 5 did not request script 32");
        direct_codecs_into(*scratch_ptr,s_form.state);
        step_obs(*route5_ptr,*scratch_ptr,client_input(*scratch_ptr,0,0,true));const auto& route5=*route5_ptr;
        require(route5.session.phase==FieldSessionPhase::restart_goal_foul_choice &&
            route5.session.action->menu_route==5 &&
            route5.session.boundary_restart->retained_distance62b==77 &&
            route5.session.area_defender_cursor==2 &&
            route5.session.keeper_menu_action==choice && route5.retained_defense_action==choice &&
            route5.session.area_sequence_result==4 && route5.session.saved_ball_flight_flag==1 &&
            !route5.session.recovery->ball_variant &&
            route5.session.current.field.selected_defenders==1,
            "Route 5 goal foul lost retained 062B/043D/0616/612/600/061B history");
    }
}
void goal_59_boundary2_enforces_options_route_without_fabricating_decision() {
    // Lifecycle goal 59 cannot bypass script 55 + restart_options to jump straight to 60,
    // while non-lifecycle legacy goal 59 still retains its direct 60 shortcut.
    auto c_ptr=std::make_unique<ShotContent>();
    auto pending10_ptr=std::make_unique<MatchRuntimeState>();
    auto decided_ptr=std::make_unique<MatchRuntimeState>();
    auto goal59_ptr=std::make_unique<MatchRuntimeState>();
    auto s40_ptr=std::make_unique<MatchRuntimeState>();
    auto s40_toggled_ptr=std::make_unique<MatchRuntimeState>();
    auto cur_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto legacy_ptr=std::make_unique<PhaseSessionState>();
    auto pure_ptr=std::make_unique<PhaseSessionState>();
    auto mc59_ptr=std::make_unique<MatchContent>();
    auto mc_ptr=std::make_unique<MatchContent>();
    auto step_c_ptr=std::make_unique<MatchContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    {
        dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
        c.stunned_keeper_thresholds=std::array<std::uint8_t,2>{0,0};
        dk_res_pend_into(*pending10_ptr,0,0,5,0,MatchTimingMode::original_backed,c);const auto& pending10=*pending10_ptr;
        ClassicDirectKeeperResultObservation o10{};
        o10.presentation=FieldEncounterPresentation{64,9,std::uint8_t{161}};
        const auto eff10=pending10.session.area_sequence_result<2u?
            pending10.session.action->move_effect:*pending10.session.special_move_context->defense_effect445;
        if(eff10&252u)o10.presentation->effect_random_first=std::uint8_t{10};
        o10.post_script_random=std::array<std::uint8_t,2>{200,30};
        *decided_ptr=pending10;auto& decided=*decided_ptr;
        dk_ack_api_into(decided.session,pending10.session,c,o10);
        decided.session.area_sequence_result=0;
        ClassicDirectKeeperResultObservation o12{};
        o12.presentation=FieldEncounterPresentation{64,9,std::uint8_t{161}};
        o12.post_script_random=std::array<std::uint8_t,2>{44,21};
        o12.shot_script=ClassicDirectKeeperShotScriptObservation{decided.session.recovery->x_jitter_control,std::uint8_t{250}};
        *goal59_ptr=decided;auto& goal59=*goal59_ptr;
        dk_shot_finish_api_into(goal59.session,decided.session,c,o12);
        bool rejected=false;
        try{(void)continue_prepared_goal_restart(goal59.session);}catch(const std::invalid_argument&){rejected=true;}
        require(rejected,"goal_session allowed lifecycle phase 59 to bypass restart_options directly to 60");
        *legacy_ptr=PhaseSessionState{};auto& legacy=*legacy_ptr;legacy.phase=FieldSessionPhase::goal_celebration_pending;
        legacy.experience=ExperienceState{};legacy.recovery=RecoveryContext{};legacy.control=ControlContext{};
        legacy.scheduling=SchedulingContext{};legacy.action=ActionContext{};legacy.keeper_decision=KeeperDecisionContext{};
        legacy.score=MatchScoreContext{1,0,2};
        legacy.current.field.ball_owner=2;legacy.current.field.ball_x=204;legacy.current.field.ball_y=124;legacy.current.field.ball_cell=233;
        legacy.current.field.selected_defenders=1;legacy.scheduling->selected_ids[0]=11;legacy.recovery->opposing_player=11;
        legacy.shot_flight=ShotFlightContext{18,233,255,false};
        legacy.ball_trajectory=BallTrajectoryContext{204<<8,124<<8,256,0,0,0};
        for(auto& p:legacy.current.field.roster)p={1,0,123};
        *pure_ptr=continue_prepared_goal_restart(legacy);
        require(pure_ptr->phase==FieldSessionPhase::goal_kickoff_pending,
            "Non-lifecycle phase 59 shortcut broke legacy goal restart");
    }

    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto action:{std::uint8_t{0},std::uint8_t{2}})
    for(const auto choice:{std::uint8_t{5},std::uint8_t{6}}) {
        dk_res_rules_into(*c_ptr,choice);auto& c=*c_ptr;
        c.stunned_keeper_thresholds=std::array<std::uint8_t,2>{0,0};
        c.direct_keeper_flow->dribble_result_thresholds=std::array<std::uint8_t,3>{0,0,0};
        auto kickoff=std::make_shared<RuntimeKickoffContent>();
        kickoff->formation.on_ball.fill(0);kickoff->formation.off_ball.fill(13);
        kickoff->receivers={5,6,7,9,10};
        c.kickoff=kickoff;

        dk_res_pend_into(*pending10_ptr,side,action,choice,0,mode,c);auto& pending10=*pending10_ptr;
        pending10.session.scheduling->selected_ids[1]=13;
        if(action==2){pending10.session.area_defender_cursor=2;pending10.session.area_contact->cursor=2;}
        ClassicDirectKeeperResultObservation o10{};
        o10.presentation=FieldEncounterPresentation{64,9,std::uint8_t{161}};
        const auto eff10=pending10.session.area_sequence_result<2u?
            pending10.session.action->move_effect:*pending10.session.special_move_context->defense_effect445;
        if(eff10&252u)o10.presentation->effect_random_first=std::uint8_t{10};
        o10.post_script_random=std::array<std::uint8_t,2>{200,30};
        *decided_ptr=pending10;auto& decided=*decided_ptr;
        dk_ack_api_into(decided.session,pending10.session,c,o10);
        decided.session.area_sequence_result=0;

        *goal59_ptr=decided;auto& goal59=*goal59_ptr;
        if(action==0) {
            ClassicDirectKeeperResultObservation o12{};
            o12.presentation=FieldEncounterPresentation{64,9,std::uint8_t{161}};
            o12.post_script_random=std::array<std::uint8_t,2>{44,21};
            o12.shot_script=ClassicDirectKeeperShotScriptObservation{decided.session.recovery->x_jitter_control,std::uint8_t{250}};
            dk_shot_finish_api_into(goal59.session,decided.session,c,o12);
        } else {
            ClassicDirectKeeperResultObservation o13{};
            o13.presentation=FieldEncounterPresentation{64,9,std::uint8_t{161}};
            o13.post_script_random=std::array<std::uint8_t,2>{44,21};
            dk_dribble_finish_api_into(goal59.session,decided.session,c,o13);
        }
        goal59.session.current.clock.ball_mode=0;
        project_field_random_memory(goal59.session.current.field,goal59.random_memory);
        direct_codecs_into(goal59,goal59);
        require(goal59.session.phase==FieldSessionPhase::goal_celebration_pending && !goal59.session.keeper_decision,
            "Did not construct direct 59 goal state cleanly");

        const auto base_strength32=goal59.session.special_move_context?
            goal59.session.special_move_context->prepared_strength32:std::optional<std::uint16_t>{};
        require(base_strength32.has_value(),"Constructed 59 missing physical strength32");
        const auto expect_history=[&](const MatchRuntimeState& m,bool before_control) {
            const auto& s=m.session;
            require(!s.keeper_decision,"Boundary 2 fabricated keeper_decision on a direct goal");
            require(s.keeper_menu_action==choice && m.retained_defense_action==choice &&
                s.area_defender_cursor==(action==2?2:0) &&
                s.physical_ball_distance62b==std::uint8_t{77} &&
                s.special_move_context && s.special_move_context->retained_area_counter61a==std::uint8_t{255} &&
                s.special_move_context->prepared_strength32==base_strength32 &&
                s.scheduling->selected_ids[1]==std::uint8_t{13} &&
                (!before_control || (s.area_contact && s.area_contact->defense_action==choice && !s.area_contact->result)) &&
                (side!=0 || (s.human_defense_choices && s.human_defense_choices->actions[0]==choice)),
                "Boundary 2 altered retained direct contact/HDC/043D/0616/061A/062B/32/601 history");
        };
        expect_history(goal59,true);

        const auto ack59=client_input(goal59,255,255,true);
        require(ack59.kind==MatchInputKind::presentation_complete && !ack59.held && !ack59.pressed,
            "59 must emit presentation ACK");
        *mc59_ptr=MatchContent{};auto& mc59=*mc59_ptr;mc59.data=c;
        if(mode==MatchTimingMode::original_backed) {
            mc59.boundary_restart_observation=BoundaryRestartObservation{};
            mc59.boundary_restart_observation->presentation=BoundaryRestartPresentation{64,0,std::uint8_t{161}};
            dk_rejects_empty(goal59,ack59);
        }
        direct_runtime_rejects_atomically(goal59,{MatchInputKind::tick,ack59.sequence,0,0},mc59);
        step_into(*step_ptr,goal59,ack59,mc59);const auto& step40=*step_ptr;
        require(!step40.unsupported && step40.state.session.phase==FieldSessionPhase::restart_options &&
            step40.events.size()==6 &&
            step40.events[0].presentation.kind==ControlPresentationKind::script &&
            step40.events[0].presentation.id==55 &&
            step40.state.session.boundary_restart &&
            step40.state.session.boundary_restart->caller==BoundaryRestartCaller::scored_goal &&
            step40.state.session.boundary_restart->scored_goal,
            step40.diagnostic.empty()?"59 -> 40 Boundary 2 options handoff failed":step40.diagnostic.c_str());
        direct_codecs_into(*s40_ptr,step40.state);const auto& s40=*s40_ptr;
        expect_history(s40,true);

        // Removing lifecycle or keeper_menu_action at 40 must still reject strictly.
        {
            *pure_ptr=s40.session;pure_ptr->lifecycle.reset();
            bool bad=false;try{validate_phase_session(*pure_ptr);}catch(const std::invalid_argument&){bad=true;}
            require(bad,"Direct scored restart bypassed lifecycle requirement");
            *pure_ptr=s40.session;pure_ptr->keeper_menu_action.reset();
            bad=false;try{validate_phase_session(*pure_ptr);}catch(const std::invalid_argument&){bad=true;}
            require(bad,"Malformed direct restart snuck into scripted branch");
        }

        // Tactics branch check: (0,4) flips cursor 4 -> 68, (128,128) enters restart_tactics (41).
        *mc_ptr=MatchContent{};mc_ptr->data=c;const auto& mc=*mc_ptr;
        step_into(*step_ptr,s40,client_input(s40,0,4,true),mc);const auto& toggle=*step_ptr;
        require(!toggle.unsupported && toggle.state.session.phase==FieldSessionPhase::restart_options &&
            toggle.state.session.restart_options && toggle.state.session.restart_options->cursor==68,
            toggle.diagnostic.empty()?"Boundary 2 options toggle failed":toggle.diagnostic.c_str());
        direct_codecs_into(*s40_toggled_ptr,toggle.state);const auto& s40_toggled=*s40_toggled_ptr;
        step_into(*step_ptr,s40_toggled,client_input(s40_toggled,128,128,true),mc);const auto& tactics=*step_ptr;
        require(!tactics.unsupported && tactics.state.session.phase==FieldSessionPhase::restart_tactics &&
            tactics.state.session.restart_options && tactics.state.session.restart_options->cursor==0,
            tactics.diagnostic.empty()?"Boundary 2 tactics entry failed":tactics.diagnostic.c_str());
        direct_codecs_into(*scratch_ptr,tactics.state);expect_history(*scratch_ptr,true);

        // Confirm branch: 40 -> 42 -> 60 -> 61 -> receiver_selected -> 62 -> 63 -> control_ready.
        step_into(*step_ptr,s40,client_input(s40,128,128,true),mc);const auto& s42_step=*step_ptr;
        require(!s42_step.unsupported && s42_step.state.session.phase==FieldSessionPhase::restart_options_done,
            s42_step.diagnostic.empty()?"Boundary 2 options confirm did not reach 42":s42_step.diagnostic.c_str());
        direct_codecs_into(*cur_ptr,s42_step.state);auto& cur=*cur_ptr;
        expect_history(cur,true);

        const auto advance_step=[&](const char* label,std::optional<std::uint8_t> r0,bool need_pres) {
            *step_c_ptr=MatchContent{};auto& step_c=*step_c_ptr;step_c.data=c;
            if(mode==MatchTimingMode::original_backed && (r0 || need_pres)) {
                step_c.boundary_restart_observation=BoundaryRestartObservation{};
                if(r0)step_c.boundary_restart_observation->random_values=std::array<std::uint8_t,2>{*r0,0};
                if(need_pres)step_c.boundary_restart_observation->presentation=BoundaryRestartPresentation{64,0,std::uint8_t{161}};
            }
            const auto in=client_input(cur,0,0,true);
            require(in.kind==(need_pres?MatchInputKind::presentation_complete:MatchInputKind::tick),label);
            step_into(*step_ptr,cur,in,step_c);
            require(!step_ptr->unsupported,step_ptr->diagnostic.empty()?label:step_ptr->diagnostic.c_str());
            direct_codecs_into(cur,step_ptr->state);
            return step_ptr->events;
        };

        (void)advance_step("42 -> 60",std::nullopt,false);
        require(cur.session.phase==FieldSessionPhase::goal_kickoff_pending &&
            cur.session.current.field.side==(side^11u) && cur.session.score->kickoff==4 &&
            !cur.session.current.field.keepers[side?0u:1u].stun,"Boundary 2 did not reach 60 cleanly");
        expect_history(cur,true);

        (void)advance_step("60 -> 61",std::nullopt,false);
        require(cur.session.phase==FieldSessionPhase::kickoff_formation_placed,"Boundary 2 did not reach 61");
        expect_history(cur,true);

        (void)advance_step("61 -> receiver_selected",std::uint8_t{0},false);
        require(cur.session.phase==FieldSessionPhase::kickoff_receiver_selected && cur.home_keeper_y_tracked,
            "Boundary 2 did not select kickoff receiver");
        expect_history(cur,true);

        (void)advance_step("receiver_selected -> 62",std::nullopt,false);
        require(cur.session.phase==FieldSessionPhase::kickoff_ball_placed,"Boundary 2 did not reach 62");
        expect_history(cur,true);

        const auto ev63=advance_step("62 -> 63",std::nullopt,true);
        require(cur.session.phase==FieldSessionPhase::kickoff_control_pending &&
            ev63.empty(),"Boundary 2 did not reach 63");
        expect_history(cur,true);

        (void)advance_step("63 -> control_ready",std::nullopt,false);
        require(cur.session.phase==FieldSessionPhase::control_ready && cur.session.boundary_restart &&
            !cur.session.boundary_restart->scored_goal && !cur.session.current.field.selected_defenders &&
            cur.session.current.clock.ball_mode==128 && cur.session.current.clock.script_flags==128,
            "Boundary 2 kickoff did not close into control_ready cleanly");
        expect_history(cur,true);
    }
}
void handoff_ball_recovery_v6r6_and_outside_goal_area_runtime() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
    auto ai=std::make_shared<AiKeeperContent>();
    ai->team_id=3;
    c.ai_keeper_choice=ai;
    c.goalkeepers.ordinary.fill(0);c.goalkeepers.skills.resize(4);
    for(unsigned i=0;i<c.keeper.strength_curve.size();++i)c.keeper.strength_curve[i]=10;
    auto m_ptr=std::make_unique<MatchRuntimeState>();
    auto s_ptr=std::make_unique<MatchRuntimeState>();
    auto rec_ptr=std::make_unique<MatchRuntimeState>();
    auto edge_ptr=std::make_unique<MatchRuntimeState>();
    auto br_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto mc_ptr=std::make_unique<MatchContent>();
    auto edge_mc_ptr=std::make_unique<MatchContent>();
    auto br_mc_ptr=std::make_unique<MatchContent>();
    auto ack_c_ptr=std::make_unique<MatchContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    auto build_recovery=[&](MatchRuntimeState& out_m,MatchTimingMode mode,std::uint8_t side,std::uint8_t bx,std::uint8_t by,std::uint8_t defense_action) {
        *m_ptr=MatchRuntimeState{};auto& m=*m_ptr;m.mode=mode;m.demo_rng=mode==MatchTimingMode::provisional_demo?19u:0u;
        m.random_values_known=mode==MatchTimingMode::original_backed;
        m.retained_defense_action=defense_action;
        m.ball_fraction=MatchBallFraction{0,0};
        auto& s=m.session;s.phase=FieldSessionPhase::ball_recovery;
        s.lifecycle=ClassicMatchLifecycleContext{};
        s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
        s.action=ActionContext{0,0,0,0,0,0,0,224};
        s.recovery=RecoveryContext{static_cast<std::uint8_t>(side^11u),2,0,1,0,0};
        s.control=ControlContext{0,0,1,0,0,0,0};
        s.scheduling=SchedulingContext{};
        s.experience=ExperienceState{};s.score=MatchScoreContext{1,0,4};
        s.current.clock={53,1,0,0,0};
        auto& f=s.current.field;f.side=side;
        f.ball_owner=static_cast<std::uint8_t>(side==0?6u:17u);
        f.ball_x=bx;f.ball_y=by;f.ball_cell=field_cell_at(bx,by);
        for(auto& p:f.roster)p={2,0,300};
        for(auto& p:f.motion){p.x=static_cast<std::uint16_t>(unsigned(bx)<<8);p.y=static_cast<std::uint16_t>(unsigned(by)<<8);p.status=0;}
        s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>(unsigned(bx)<<8),
            static_cast<std::uint16_t>(unsigned(by)<<8),256,0,0,0};
        project_field_random_memory(f,m.random_memory);
        validate_match_runtime(m);
        direct_codecs_into(out_m,m);
    };
    // 1. v6-r6 step 1342 pattern (ball_recovery handoff -> tick -> recovered_owner -> 8B4A/801E, and boundary_restart -> 8CA4).
    for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed}) {
        build_recovery(*s_ptr,mode,0,188,132,1);const auto& s=*s_ptr;
        const auto in=client_input(s,0,0,true);
        require(in.kind==MatchInputKind::tick,"Handoff ball_recovery client must emit tick");
        *mc_ptr=MatchContent{};auto& mc=*mc_ptr;mc.data=c;
        if(mode==MatchTimingMode::original_backed) {
            mc.area_shot_observation=AreaShotPipelineInput{};
            mc.area_shot_observation->presentation=AreaShotPresentationObservation{0,0};
            mc.area_shot_observation->random_values=std::array<std::uint8_t,2>{0,0};
        }
        // Wrong presentation_complete (the old v6-r6 failure) must fail atomically with non-empty diagnostic.
        step_into(*step_ptr,s,{MatchInputKind::presentation_complete,in.sequence,0,0},mc);const auto& wrong=*step_ptr;
        require(wrong.unsupported==UnsupportedCapability::action && !wrong.diagnostic.empty() &&
            saved(wrong.state)==saved(s),"Wrong ACK at handoff ball_recovery must diagnose cleanly");
        step_into(*step_ptr,s,in,mc);const auto& step1=*step_ptr;
        if(step1.unsupported || step1.state.session.phase!=FieldSessionPhase::recovered_owner)
            throw std::runtime_error("Handoff ball_recovery failed cap="+
                (step1.unsupported?std::to_string(static_cast<unsigned>(*step1.unsupported)):std::string("none"))+
                " phase="+std::to_string(static_cast<unsigned>(step1.state.session.phase))+
                " diag="+step1.diagnostic);
        direct_codecs_into(*rec_ptr,step1.state);const auto& rec=*rec_ptr;
        const auto in2=client_input(rec,0,0,true);
        require(in2.kind==MatchInputKind::tick,"Goal-area recovered_owner handoff must emit tick");
        step_into(*step_ptr,rec,in2,mc);const auto& area=*step_ptr;
        require(!area.unsupported && area.state.session.phase==FieldSessionPhase::keeper_area_prepared,
            area.diagnostic.empty()?"Goal-area handoff failed 8B4A":area.diagnostic.c_str());
        direct_codecs_into(*scratch_ptr,area.state);

        // Out-of-bounds jitter on v6-r6 (204,132) -> boundary_restart (phase 5) -> 8CA4 restart_options_pending:
        build_recovery(*edge_ptr,mode,0,204,132,1);auto& edge=*edge_ptr;
        edge.session.current.field.random_first=0;edge.session.current.field.random_second=1;
        if(mode==MatchTimingMode::provisional_demo)edge.demo_rng=256u;
        project_field_random_memory(edge.session.current.field,edge.random_memory);
        direct_codecs_into(edge,edge);
        *edge_mc_ptr=MatchContent{};auto& edge_mc=*edge_mc_ptr;edge_mc.data=c;
        if(mode==MatchTimingMode::original_backed) {
            edge_mc.area_shot_observation=AreaShotPipelineInput{};
            edge_mc.area_shot_observation->presentation=AreaShotPresentationObservation{0,0};
            edge_mc.area_shot_observation->random_values=std::array<std::uint8_t,2>{0,1};
        }
        step_into(*step_ptr,edge,client_input(edge,0,0,true),edge_mc);const auto& out_step=*step_ptr;
        require(!out_step.unsupported && out_step.state.session.phase==FieldSessionPhase::boundary_restart,
            out_step.diagnostic.empty()?"Handoff edge ball_recovery did not reach boundary_restart":out_step.diagnostic.c_str());
        direct_codecs_into(*br_ptr,out_step.state);const auto& br=*br_ptr;
        *br_mc_ptr=MatchContent{};auto& br_mc=*br_mc_ptr;br_mc.data=c;
        if(mode==MatchTimingMode::original_backed) {
            br_mc.boundary_restart_observation=BoundaryRestartObservation{};
            br_mc.boundary_restart_observation->caller_mode=std::uint8_t{0};
        }
        step_into(*step_ptr,br,client_input(br,0,0,true),br_mc);const auto& restarted=*step_ptr;
        require(!restarted.unsupported && restarted.state.session.phase==FieldSessionPhase::restart_options_pending,
            restarted.diagnostic.empty()?"Handoff boundary_restart failed 8CA4":restarted.diagnostic.c_str());
        direct_codecs_into(*scratch_ptr,restarted.state);
    }
    // 2. Side-flipped rebound clears incompatible retained_defense_action (0->11 action 3), and outside-box handoff closes in original_backed (11->0 action 2).
    {
        build_recovery(*s_ptr,MatchTimingMode::original_backed,0,132,124,3);auto& s=*s_ptr;
        auto& f=s.session.current.field;
        for(auto& p:f.motion){p.x=220u<<8;p.y=124u<<8;}
        f.motion[field_motion_index(17)].x=132u<<8;f.motion[field_motion_index(17)].y=124u<<8;
        f.random_first=0;f.random_second=0;
        project_field_random_memory(f,s.random_memory);
        direct_codecs_into(s,s);
        *mc_ptr=MatchContent{};auto& mc=*mc_ptr;mc.data=c;
        mc.area_shot_observation=AreaShotPipelineInput{};
        mc.area_shot_observation->presentation=AreaShotPresentationObservation{0,0};
        mc.area_shot_observation->random_values=std::array<std::uint8_t,2>{0,0};
        step_into(*step_ptr,s,client_input(s,0,0,true),mc);const auto& step1=*step_ptr;
        require(!step1.unsupported && step1.state.session.phase==FieldSessionPhase::recovered_owner &&
            step1.state.session.current.field.side==11 && !step1.state.retained_defense_action,
            step1.diagnostic.empty()?"Side-flipped 0->11 rebound failed validation":step1.diagnostic.c_str());
    }
    {
        build_recovery(*s_ptr,MatchTimingMode::original_backed,11,132,124,2);auto& s=*s_ptr;
        auto& f=s.session.current.field;
        for(auto& p:f.motion){p.x=220u<<8;p.y=124u<<8;}
        f.motion[field_motion_index(6)].x=132u<<8;f.motion[field_motion_index(6)].y=124u<<8;
        f.random_first=0;f.random_second=0;
        project_field_random_memory(f,s.random_memory);
        direct_codecs_into(s,s);
        *mc_ptr=MatchContent{};auto& mc=*mc_ptr;mc.data=c;
        mc.area_shot_observation=AreaShotPipelineInput{};
        mc.area_shot_observation->presentation=AreaShotPresentationObservation{0,0};
        mc.area_shot_observation->random_values=std::array<std::uint8_t,2>{0,0};
        step_into(*step_ptr,s,client_input(s,0,0,true),mc);const auto& step1=*step_ptr;
        require(!step1.unsupported && step1.state.session.phase==FieldSessionPhase::recovered_owner &&
            step1.state.session.current.field.side==0 && step1.state.retained_defense_action==std::uint8_t{2},
            step1.diagnostic.empty()?"Side-flipped rebound failed validation":step1.diagnostic.c_str());
        direct_codecs_into(*rec_ptr,step1.state);const auto& rec=*rec_ptr;
        const auto ack=client_input(rec,0,0,true);
        require(ack.kind==MatchInputKind::presentation_complete,"Outside-box recovered_owner must request ACK");
        *ack_c_ptr=MatchContent{};auto& ack_c=*ack_c_ptr;ack_c.data=c;
        direct_runtime_rejects_atomically(rec,ack,ack_c);
        ack_c.field_encounter_observation=FieldEncounterObservation{};
        ack_c.field_encounter_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{161}};
        step_into(*step_ptr,rec,ack,ack_c);const auto& closed=*step_ptr;
        require(!closed.unsupported && closed.state.session.phase==FieldSessionPhase::player_control &&
            closed.state.session.control->facing==64 && !closed.state.session.ball_trajectory,
            closed.diagnostic.empty()?"Outside-box handoff failed in original_backed":closed.diagnostic.c_str());
        direct_codecs_into(*scratch_ptr,closed.state);
    }
}
void script12_op1_862a_resets_ball_edge_preserving_05fe_while_op2_keeps_xy() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
    c.stunned_keeper_thresholds=std::array<std::uint8_t,2>{0,0};
    auto pending10_ptr=std::make_unique<MatchRuntimeState>();
    auto decided_ptr=std::make_unique<MatchRuntimeState>();
    auto runtime_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto out_s_ptr=std::make_unique<PhaseSessionState>();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        dk_res_pend_into(*pending10_ptr,side,0,5,0,MatchTimingMode::original_backed,c);const auto& pending10=*pending10_ptr;
        const std::uint8_t orig_x=pending10.session.current.field.ball_x;
        const std::uint8_t orig_y=pending10.session.current.field.ball_y;
        const std::uint8_t orig_cell=pending10.session.current.field.ball_cell;
        ClassicDirectKeeperResultObservation o10{};
        o10.presentation=FieldEncounterPresentation{64,9,std::uint8_t{161}};
        const auto eff10=pending10.session.area_sequence_result<2u?
            pending10.session.action->move_effect:*pending10.session.special_move_context->defense_effect445;
        if(eff10&252u)o10.presentation->effect_random_first=std::uint8_t{10};
        o10.post_script_random=std::array<std::uint8_t,2>{200,30};
        *decided_ptr=pending10;auto& decided=*decided_ptr;
        dk_ack_api_into(decided.session,pending10.session,c,o10);
        decided.session.area_sequence_result=0;
        // Row format {240,180,100,20,0}: E3=200 -> op 1 ($0616 -> 1, result -> 2), E3=150 -> op 2 ($0616=0, result -> 2).
        for(const bool op1:{true,false}) {
            ClassicDirectKeeperResultObservation o12{};
            o12.presentation=FieldEncounterPresentation{64,9,std::uint8_t{161}};
            o12.post_script_random=std::array<std::uint8_t,2>{44,21};
            o12.shot_script=ClassicDirectKeeperShotScriptObservation{
                decided.session.recovery->x_jitter_control,op1?std::uint8_t{200}:std::uint8_t{150}};
            dk_shot_finish_api_into(*out_s_ptr,decided.session,c,o12);const auto& out_s=*out_s_ptr;
            require(out_s.phase==FieldSessionPhase::direct_keeper_recovery_pending &&
                out_s.area_sequence_result==2 &&
                out_s.area_defender_cursor==(op1?1:0) &&
                out_s.current.field.ball_cell==orig_cell,
                "Script12 op 1/2 should reach 616 recovery while leaving 05FE untouched");
            const std::uint8_t expected_x=op1?(side?std::uint8_t{80}:std::uint8_t{176}):orig_x;
            const std::uint8_t expected_y=op1?std::uint8_t{128}:orig_y;
            require(out_s.current.field.ball_x==expected_x &&
                out_s.current.field.ball_y==expected_y,
                "Script12 op 1 ($1A:862A..863F) vs op 2 ball XY mismatch");
            *runtime_ptr=decided;runtime_ptr->session=out_s;
            project_field_random_memory(runtime_ptr->session.current.field,runtime_ptr->random_memory);
            direct_codecs_into(*scratch_ptr,*runtime_ptr);
        }
    }
}
void home_own_goal_area_prepared_route2_opens_via_general_field_runtime() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
    c.action_menu->titles={31,33,35};
    c.action_menu->backgrounds={32,34,36};
    auto distance_ptr=std::make_unique<PassDistanceContent>();distance_ptr->values.fill(7);const auto& distance=*distance_ptr;
    auto velocity_ptr=std::make_unique<BallVelocityContent>();velocity_ptr->quarter_wave.fill(256);const auto& velocity=*velocity_ptr;
    const MatchInput ack_template{MatchInputKind::presentation_complete,1,0,0,MatchAction::none,{}};
    auto m_ptr=std::make_unique<MatchRuntimeState>();
    auto base_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto mc_ptr=std::make_unique<MatchContent>();
    auto alt_mc_ptr=std::make_unique<MatchContent>();
    auto alt_data_ptr=std::make_unique<ShotContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    auto pure_ptr=std::make_unique<PhaseSessionState>();
    const auto build_route2_prepared=[&](MatchRuntimeState& out_m,MatchTimingMode mode,std::uint8_t owner,std::uint8_t bx,std::uint8_t by,
        std::uint8_t facing,std::uint8_t keeper_stun,std::uint8_t keeper_penalty,std::uint8_t active_mask,
        std::optional<std::uint8_t> retained_action) {
        *m_ptr=MatchRuntimeState{};auto& m=*m_ptr;
        m.mode=mode;
        m.demo_rng=mode==MatchTimingMode::provisional_demo?1565946979u:0u;
        m.random_values_known=false;
        m.retained_defense_action=retained_action;
        m.ball_fraction=MatchBallFraction{0,0};
        auto& s=m.session;
        s.phase=FieldSessionPhase::keeper_area_prepared;
        s.lifecycle=ClassicMatchLifecycleContext{};
        s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
        s.action=ActionContext{0,2,227,12,1,0,0,4};
        s.recovery=RecoveryContext{0,0,0,2,0,0};
        s.control=ControlContext{10,facing,4,128,0,7,3};
        s.scheduling=SchedulingContext{};
        s.experience=ExperienceState{};
        s.experience->totals[10]=0x4d09u;
        s.score=MatchScoreContext{2,1,4};
        s.keeper_area=KeeperAreaContext{255};
        s.current.clock={1,1,128,0,0};
        auto& f=s.current.field;
        f.side=0;f.ball_owner=owner;f.ball_x=bx;f.ball_y=by;f.ball_cell=5; // keep stale cell intentionally
        f.random_first=19;f.random_second=116;
        f.keepers[1].stun=keeper_stun;
        f.keepers[1].penalty=keeper_penalty;
        for(auto& p:f.roster)p={2,0,300};
        for(auto& p:f.motion){p.x=220u<<8;p.y=124u<<8;p.status=0;}
        // Place one stunned opposing field player in-radius; select_field_defenders must skip status!=0.
        auto& stunned=f.motion[field_motion_index(12)];
        stunned.x=static_cast<std::uint16_t>(unsigned(bx)<<8);
        stunned.y=static_cast<std::uint16_t>(unsigned(by)<<8);
        stunned.status=1;
        for(unsigned bit=0;bit<4;++bit) {
            if(active_mask&(1u<<bit)) {
                const auto id=static_cast<std::uint8_t>(13u+bit);
                auto& def=f.motion[field_motion_index(id)];
                def.x=static_cast<std::uint16_t>(unsigned(bx+4u)<<8);
                def.y=static_cast<std::uint16_t>(unsigned(by)<<8);
                def.status=0;
            }
        }
        m.last_sequence=2105;
        project_field_random_memory(f,m.random_memory);
        direct_codecs_into(out_m,m);
    };
    struct Variant {
        std::uint8_t owner,bx,by,facing,stun,penalty,mask;
        std::vector<std::uint8_t> expected_ids;
    };
    const Variant variants[]{
        {1,72,112,0,0,0,0,{}},
        {3,60,156,64,1,0,0b0101u,{13,15}},
        {9,76,128,0,0,24,0b0010u,{14}},
    };
    for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed}) {
        for(const auto& v:variants) {
            build_route2_prepared(*base_ptr,mode,v.owner,v.bx,v.by,v.facing,v.stun,v.penalty,v.mask,std::nullopt);const auto& base=*base_ptr;
            *mc_ptr=MatchContent{};auto& mc=*mc_ptr;mc.data=c;mc.pass_distance=distance;mc.ball_velocity=velocity;
            MatchInput ack=ack_template;ack.sequence=base.last_sequence+1;
            if(mode==MatchTimingMode::original_backed) {
                // Missing presentation capture rejects atomically, whereas no E2/E3 random_values is required for route 2.
                step_into(*step_ptr,base,ack,mc);const auto& missing=*step_ptr;
                require(missing.unsupported==UnsupportedCapability::presentation && saved(missing.state)==saved(base),
                    "original_backed route2 area opening must reject missing presentation atomically");
                mc.field_encounter_observation=FieldEncounterObservation{};
                mc.field_encounter_observation->presentation=FieldEncounterPresentation{v.facing,0,std::uint8_t{1}};
            }
            step_into(*step_ptr,base,ack,mc);const auto& opened=*step_ptr;
            require(!opened.unsupported && opened.state.session.phase==FieldSessionPhase::human_action_menu,
                opened.diagnostic.empty()?"Route2 keeper_area_prepared failed to open human_action_menu":opened.diagnostic.c_str());
            const auto& os=opened.state.session;
            require(os.action->menu_route==2 && os.action->cursor==0 && os.action->auxiliary==0 &&
                os.current.clock.ball_mode==0 && os.current.clock.remaining==1 && os.current.clock.extra_time==1 &&
                os.control->facing==v.facing && os.control->display_parameter==0 && os.control->motion_requested==0 &&
                os.experience->totals[10]==0x0109u && os.current.field.ball_x==v.bx && os.current.field.ball_y==v.by &&
                os.current.field.ball_cell==5 && os.current.field.selected_defenders==v.expected_ids.size() &&
                opened.state.demo_rng==base.demo_rng && os.current.field.random_first==19 && os.current.field.random_second==116,
                "Route2 keeper_area_prepared mutated unmodeled fields or violated $8B73 postconditions");
            for(unsigned i=0;i<v.expected_ids.size();++i) {
                require(os.scheduling->selected_ids[i]==v.expected_ids[i],
                    "Route2 defender prefix mismatch");
            }
            std::vector<ControlPresentationRequest> expected_events{{ControlPresentationKind::script,63,0}};
            if(v.stun)expected_events.push_back({ControlPresentationKind::script,64,0});
            else if(v.penalty>=24)expected_events.push_back({ControlPresentationKind::script,65,0});
            expected_events.push_back({ControlPresentationKind::clear_overlay,0,0});
            expected_events.push_back({ControlPresentationKind::display,35,0});
            expected_events.push_back({ControlPresentationKind::display,36,0});
            require(opened.events.size()==expected_events.size(),"Route2 presentation event count mismatch");
            for(unsigned i=0;i<expected_events.size();++i) {
                const auto& ev=opened.events[i].presentation;
                const auto& ex=expected_events[i];
                require(ev.kind==ex.kind && ev.id==ex.id && ev.slot==ex.slot,
                    "Route2 presentation script/display mismatch");
            }
            direct_codecs_into(*scratch_ptr,opened.state);
        }
    }
    // Verify original_backed also accepts explicit presentation without optional display_flags.
    {
        build_route2_prepared(*base_ptr,MatchTimingMode::original_backed,1,72,112,64,0,0,0b0010u,std::nullopt);const auto& base=*base_ptr;
        *mc_ptr=MatchContent{};auto& mc=*mc_ptr;mc.data=c;mc.pass_distance=distance;mc.ball_velocity=velocity;
        mc.field_encounter_observation=FieldEncounterObservation{};
        mc.field_encounter_observation->presentation=FieldEncounterPresentation{64,0,{}};
        step_into(*step_ptr,base,{MatchInputKind::presentation_complete,base.last_sequence+1,0,0},mc);const auto& opened=*step_ptr;
        require(!opened.unsupported && opened.state.session.phase==FieldSessionPhase::human_action_menu &&
            opened.state.session.experience->totals[10]==0x0109u &&
            opened.state.session.current.field.selected_defenders==1 &&
            opened.state.session.scheduling->selected_ids[0]==14,
            "original_backed route2 opening should allow omitted display_flags since $8B73 writes 1 unconditionally");
        direct_codecs_into(*scratch_ptr,opened.state);
    }
    // Exact v6-r9 step 2106 regression pattern: owner=1 at (72,112), stale cell=5, clock=1/1et, retained43D=1.
    {
        build_route2_prepared(*base_ptr,MatchTimingMode::provisional_demo,1,72,112,0,0,0,0b0010u,std::uint8_t{1});const auto& v6r9=*base_ptr;
        *mc_ptr=MatchContent{};auto& mc=*mc_ptr;mc.data=c;mc.pass_distance=distance;mc.ball_velocity=velocity;
        const MatchInput ack{MatchInputKind::presentation_complete,v6r9.last_sequence+1,0,0};
        step_into(*step_ptr,v6r9,ack,mc);const auto& res=*step_ptr;
        require(!res.unsupported && res.state.session.phase==FieldSessionPhase::human_action_menu &&
            res.state.retained_defense_action==std::uint8_t{1} && res.state.demo_rng==v6r9.demo_rng &&
            res.state.session.current.field.selected_defenders==1 && res.state.session.scheduling->selected_ids[0]==14 &&
            res.events.size()==4 && res.events[0].presentation.kind==ControlPresentationKind::script &&
            res.events[0].presentation.id==63 && res.events[3].presentation.id==36,
            res.diagnostic.empty()?"v6-r9 step 2106 route2 pattern failed to open human_action_menu":res.diagnostic.c_str());
        const auto raw_session=session_bytes(res.state.session);
        std::istringstream in(raw_session,std::ios::binary);dk_load_phase_into(*pure_ptr,in);
        require(session_bytes(*pure_ptr)==raw_session,"v6-r9 step 2106 CMJSESSION roundtrip mismatch");

        // Atomic rejections on input, buttons, sequence, content, facing, motion, display_flags, effect RNG:
        const std::array<MatchInput,6> bad_inputs{{
            {MatchInputKind::tick,v6r9.last_sequence+1,0,0,MatchAction::none,{}},
            {MatchInputKind::presentation_complete,v6r9.last_sequence,0,0,MatchAction::none,{}},
            {MatchInputKind::presentation_complete,v6r9.last_sequence+1,1,0,MatchAction::none,{}},
            {MatchInputKind::presentation_complete,v6r9.last_sequence+1,0,128,MatchAction::none,{}},
            {MatchInputKind::presentation_complete,v6r9.last_sequence+1,0,0,MatchAction::pass,{}},
            {MatchInputKind::presentation_complete,v6r9.last_sequence+1,0,0,MatchAction::none,std::uint8_t{2}}
        }};
        for(const auto& bad_in:bad_inputs)direct_runtime_rejects_atomically(v6r9,bad_in,mc);

        *alt_data_ptr=c;alt_data_ptr->action_menu.reset();
        *alt_mc_ptr=mc;alt_mc_ptr->data=*alt_data_ptr;
        direct_runtime_rejects_atomically(v6r9,ack,*alt_mc_ptr);
    }
    {
        build_route2_prepared(*base_ptr,MatchTimingMode::original_backed,1,72,112,0,0,0,0,std::nullopt);const auto& strict=*base_ptr;
        *mc_ptr=MatchContent{};auto& base_c=*mc_ptr;base_c.data=c;base_c.pass_distance=distance;base_c.ball_velocity=velocity;
        const MatchInput ack{MatchInputKind::presentation_complete,strict.last_sequence+1,0,0};
        for(unsigned kind=0;kind<5;++kind) {
            *alt_mc_ptr=base_c;auto& bad_c=*alt_mc_ptr;
            bad_c.field_encounter_observation=FieldEncounterObservation{};
            auto p=FieldEncounterPresentation{0,0,std::uint8_t{1}};
            if(kind==0)p.facing=17;
            else if(kind==1)p.motion=1;
            else if(kind==2)p.display_flags=std::uint8_t{161};
            else if(kind==3)p.effect_random_first=std::uint8_t{5};
            else p.result_effect_random_first=std::array<std::uint8_t,2>{1,2};
            bad_c.field_encounter_observation->presentation=p;
            direct_runtime_rejects_atomically(strict,ack,bad_c);
        }
    }
}
void home_own_goal_area_menu_route2_polls_and_dispatches_generally() {
    auto c_ptr=std::make_unique<ShotContent>(result_and_recovery_rules(5));
    auto& c=*c_ptr;
    c.action_menu->titles={31,33,35};
    c.action_menu->backgrounds={32,34,36};
    c.action_menu->directions[2]={255,1,2,3};
    c.ai_field_choice->empty_pass_options=std::array<std::uint8_t,118>{};
    c.ai_field_choice->empty_pass_options->fill(1);
    c.field_encounter_one_two_options=std::array<std::uint8_t,118>{};
    c.field_encounter_one_two_options->fill(1);
    c.ai_pass_defense=AiPassDefenseContent{};
    c.ai_pass_defense->profile_rows.resize(118);
    c.ai_pass_defense->rows.resize(1);
    c.ai_pass_defense->rows[0].fill(0);
    c.ai_pass_defense->tackle_options.resize(118);
    c.ai_pass_defense->block_options.resize(118);
    auto ord_ptr=std::make_unique<ShotContent>(c);ord_ptr->special_moves.reset();const auto& ord=*ord_ptr;
    auto sp_ptr=std::make_unique<ShotContent>(c);auto& sp=*sp_ptr;
    {
        auto rules=std::make_shared<SpecialMoveContent>(*sp.special_moves);
        rules->types[2].slots[rules->dispatch.attack_slots[2]]={{3,{},SpecialMovePredicateKind::always,{}}};
        validate_special_move_content(*rules);
        sp.special_moves=rules;
        sp.attack.moves[2][3]={33,5,55,20};
    }
    auto distance_ptr=std::make_unique<PassDistanceContent>();distance_ptr->values.fill(7);
    const auto& distance=*distance_ptr;
    auto velocity_ptr=std::make_unique<BallVelocityContent>();velocity_ptr->quarter_wave.fill(256);
    const auto& velocity=*velocity_ptr;
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto st_ptr=std::make_unique<MatchRuntimeState>();
    auto alt_ptr=std::make_unique<MatchRuntimeState>();
    auto res_ptr=std::make_unique<MatchStepResult>();
    auto mc_ptr=std::make_unique<MatchContent>();
    auto alt_mc_ptr=std::make_unique<MatchContent>();
    auto sc_ptr=std::make_unique<ShotContent>();
    const auto build_route2_menu=[&](MatchRuntimeState& out,MatchTimingMode mode,std::uint8_t owner,std::uint8_t bx,std::uint8_t by,
        bool with_defender,std::optional<std::uint8_t> retained_action,const ShotContent& open_data) {
        auto m_ptr=std::make_unique<MatchRuntimeState>();auto& m=*m_ptr;
        m.mode=mode;
        m.demo_rng=mode==MatchTimingMode::provisional_demo?1565946979u:0u;
        m.random_values_known=false;
        m.retained_defense_action=retained_action;
        m.ball_fraction=MatchBallFraction{0,0};
        auto& s=m.session;
        s.phase=FieldSessionPhase::keeper_area_prepared;
        s.lifecycle=ClassicMatchLifecycleContext{};
        s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
        s.action=ActionContext{0,2,227,12,1,0,0,4};
        s.recovery=RecoveryContext{0,0,0,2,0,0};
        s.control=ControlContext{10,0,4,128,0,7,3};
        s.scheduling=SchedulingContext{};
        s.experience=ExperienceState{};
        s.experience->totals[10]=0x4d09u;
        s.score=MatchScoreContext{2,1,4};
        s.keeper_area=KeeperAreaContext{255};
        s.current.clock={1,1,128,0,0};
        auto& f=s.current.field;
        f.side=0;f.ball_owner=owner;f.ball_x=bx;f.ball_y=by;f.ball_cell=5;
        f.random_first=19;f.random_second=116;
        for(auto& p:f.roster)p={2,0,300};
        for(auto& p:f.motion){p.x=220u<<8;p.y=124u<<8;p.status=0;}
        f.motion[field_motion_index(owner)]={static_cast<std::uint16_t>(unsigned(bx)<<8),
            static_cast<std::uint16_t>(unsigned(by)<<8),0};
        f.motion[field_motion_index(2)]={static_cast<std::uint16_t>(unsigned(bx+12u)<<8),
            static_cast<std::uint16_t>(unsigned(by)<<8),0};
        if(with_defender) {
            f.motion[field_motion_index(14)]={static_cast<std::uint16_t>(unsigned(bx+4u)<<8),
                static_cast<std::uint16_t>(unsigned(by)<<8),0};
        }
        m.last_sequence=2105;
        project_field_random_memory(f,m.random_memory);
        auto mc=std::make_unique<MatchContent>();mc->data=open_data;mc->pass_distance=distance;mc->ball_velocity=velocity;
        if(mode==MatchTimingMode::original_backed) {
            mc->field_encounter_observation=FieldEncounterObservation{};
            mc->field_encounter_observation->presentation=FieldEncounterPresentation{0,0,std::uint8_t{1}};
        }
        auto opened=std::make_unique<MatchStepResult>();
        step_into(*opened,m,{MatchInputKind::presentation_complete,m.last_sequence+1,0,0},*mc);
        require(!opened->unsupported && opened->state.session.phase==FieldSessionPhase::human_action_menu &&
            opened->state.session.action->menu_route==2 && opened->state.session.keeper_area,
            "Failed to open route2 human_action_menu fixture");
        out=std::move(opened->state);
    };
    const auto make_mc=[&](MatchContent& mc,const ShotContent& data) {
        mc=MatchContent{};mc.data=data;mc.pass_distance=distance;mc.ball_velocity=velocity;
    };
    const auto tick_step=[&](MatchStepResult& res,const MatchRuntimeState& st,std::uint8_t pressed,const MatchContent& mc) {
        step_into(res,st,{MatchInputKind::tick,st.last_sequence+1,0,pressed},mc);
        require(!res.unsupported,res.diagnostic.empty()?"Unexpected unsupported route2 step":res.diagnostic.c_str());
    };

    // 1. Unopposed dribble (ord): 18 -> ignore disabled right -> highlight/confirm dribble -> 19 -> 525 -> control_ready.
    {
        build_route2_menu(*st_ptr,MatchTimingMode::provisional_demo,1,72,112,false,std::nullopt,ord);auto& st=*st_ptr;
        make_mc(*mc_ptr,ord);const auto& mc=*mc_ptr;
        direct_codecs_into(*scratch_ptr,st);
        tick_step(*res_ptr,st,1,mc);const auto& disabled=res_ptr->state;
        require(disabled.session.phase==FieldSessionPhase::human_action_menu &&
            disabled.session.action->cursor==0 && disabled.session.action->menu_route==2,
            "Disabled route2 direction should leave menu_route=2 open at cursor 0");
        tick_step(*res_ptr,disabled,4,mc);st=res_ptr->state;
        require(st.session.phase==FieldSessionPhase::human_action_menu &&
            st.session.action->action==2 && st.session.action->menu_route==2,
            "Down should select dribble on route2");
        tick_step(*res_ptr,st,128,mc);st=res_ptr->state;
        require(st.session.phase==FieldSessionPhase::attack_choice_pending &&
            st.session.action->action==2 && st.session.action->menu_route==2 && st.session.keeper_area,
            "Confirming route2 dribble should enter attack_choice_pending with route2 retained");
        direct_codecs_into(*scratch_ptr,st);
        tick_step(*res_ptr,st,0,mc);st=res_ptr->state;
        require(st.session.phase==FieldSessionPhase::field_attack_prepared &&
            !st.session.action->menu_route && !st.session.keeper_area &&
            st.session.special_move_context->retained_area_counter61a==std::uint8_t{255} &&
            st.session.current.field.ball_cell==5 && !st.session.current.field.selected_defenders,
            "Route2 unopposed dribble dispatch did not retire keeper_area to 61A and prepare field attack");
        direct_codecs_into(*scratch_ptr,st);
        for(unsigned iter=0;iter<4 && st.session.phase!=FieldSessionPhase::control_ready;++iter) {
            const auto inp=client_input(st,0,0,st.session.phase==FieldSessionPhase::field_attack_presentation);
            step_into(*res_ptr,st,inp,mc);
            require(!res_ptr->unsupported,res_ptr->diagnostic.empty()?"Route2 unopposed dribble continuation failed":res_ptr->diagnostic.c_str());
            st=res_ptr->state;
        }
        require(st.session.phase==FieldSessionPhase::control_ready && !st.session.action->menu_route && !st.session.keeper_area,
            "Route2 unopposed dribble did not reach control_ready");
    }

    // 2. Opposed dribble (ord) in provisional_demo and original_backed + strict random rejection at 19.
    for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed}) {
        build_route2_menu(*st_ptr,mode,3,60,156,true,std::nullopt,ord);auto& st=*st_ptr;
        make_mc(*mc_ptr,ord);auto& mc=*mc_ptr;
        tick_step(*res_ptr,st,4,mc);st=res_ptr->state;
        tick_step(*res_ptr,st,128,mc);st=res_ptr->state;
        require(st.session.phase==FieldSessionPhase::attack_choice_pending &&
            st.session.action->menu_route==2 && st.session.current.field.selected_defenders==1,
            "Opposed route2 dribble did not retain menu_route=2 at phase 19");
        if(mode==MatchTimingMode::original_backed) {
            step_into(*res_ptr,st,{MatchInputKind::tick,st.last_sequence+1,0,0},mc);
            require(res_ptr->unsupported==UnsupportedCapability::random_state && saved(res_ptr->state)==saved(st),
                "original_backed route2 phase 19 must reject missing random_values atomically");
            mc.field_encounter_observation=FieldEncounterObservation{};
            mc.field_encounter_observation->random_values=std::array<std::uint8_t,2>{11,22};
        }
        tick_step(*res_ptr,st,0,mc);st=res_ptr->state;
        require(st.session.phase==FieldSessionPhase::field_attack_prepared &&
            !st.session.action->menu_route && !st.session.keeper_area &&
            st.session.special_move_context->retained_area_counter61a==std::uint8_t{255} &&
            st.session.human_defense_choices && st.session.human_defense_choices->actions[0]==1 &&
            st.retained_defense_action==std::uint8_t{1} && st.session.current.field.ball_cell==5,
            "Opposed route2 dribble did not run general AI defense selection and retire area context");
        direct_codecs_into(*scratch_ptr,st);
    }

    // 3. Special-move route2: story_stage2b seeded from lifecycle->opponent2b (preserving flags448), B-cancel -> 18, confirm -> 525.
    {
        build_route2_menu(*st_ptr,MatchTimingMode::provisional_demo,9,76,128,true,std::nullopt,sp);auto& st=*st_ptr;
        st.session.special_move_context=SpecialMoveSessionContext{};
        st.session.special_move_context->flags448=std::uint8_t{7};
        make_mc(*mc_ptr,sp);const auto& mc=*mc_ptr;
        tick_step(*res_ptr,st,4,mc);st=res_ptr->state;
        tick_step(*res_ptr,st,128,mc);st=res_ptr->state;
        tick_step(*res_ptr,st,0,mc);st=res_ptr->state;
        require(st.session.phase==FieldSessionPhase::attack_choice_pending &&
            st.session.action->menu_route==2 && st.session.keeper_area &&
            st.session.special_move_context && st.session.special_move_context->menu &&
            st.session.special_move_context->menu->stage==SpecialMoveMenuStage::choosing &&
            st.session.special_move_context->story_stage2b==std::uint8_t{3} &&
            st.session.special_move_context->flags448==std::uint8_t{7},
            "Route2 special entry did not seed story_stage2b from lifecycle->opponent2b or preserve flags448");
        tick_step(*res_ptr,st,64,mc);st=res_ptr->state;
        require(st.session.special_move_context->menu &&
            st.session.special_move_context->menu->stage==SpecialMoveMenuStage::raw_returned &&
            st.session.special_move_context->menu->chooser.result==std::uint8_t{128},
            "Special B-press did not return cancel byte 128");
        tick_step(*res_ptr,st,0,mc);st=res_ptr->state;
        require(st.session.special_move_context->menu &&
            st.session.special_move_context->menu->stage==SpecialMoveMenuStage::canceled,"Special cancel did not reach canceled stage");
        tick_step(*res_ptr,st,0,mc);st=res_ptr->state;
        require(st.session.phase==FieldSessionPhase::human_action_menu &&
            !st.session.special_move_context->menu && st.session.action->menu_route==2 && st.session.keeper_area,
            "Canceling special menu on route2 did not return to human_action_menu with route2 retained");
        tick_step(*res_ptr,st,4,mc);st=res_ptr->state;
        tick_step(*res_ptr,st,128,mc);st=res_ptr->state;
        tick_step(*res_ptr,st,0,mc);st=res_ptr->state;
        tick_step(*res_ptr,st,4,mc);st=res_ptr->state;
        tick_step(*res_ptr,st,128,mc);st=res_ptr->state;
        tick_step(*res_ptr,st,0,mc);st=res_ptr->state;
        require(st.session.special_move_context->menu &&
            st.session.special_move_context->menu->stage==SpecialMoveMenuStage::inspected &&
            st.session.special_move_context->menu->action==2,"Special move confirmation did not reach inspected dribble");
        tick_step(*res_ptr,st,0,mc);st=res_ptr->state;
        require(st.session.phase==FieldSessionPhase::field_attack_prepared &&
            !st.session.action->menu_route && !st.session.keeper_area &&
            st.session.recovery->attack_subtype==3 &&
            st.session.special_move_context->retained_area_counter61a==std::uint8_t{255},
            "Confirmed special route2 dribble did not prepare field attack cleanly");
        direct_codecs_into(*scratch_ptr,st);
    }

    // 4. One-two (action=3, retained43D=1): 18 -> 19 -> 538 (retired area, snapped ball) -> A -> 525 and B -> 18.
    {
        build_route2_menu(*st_ptr,MatchTimingMode::provisional_demo,1,72,112,true,std::uint8_t{1},ord);auto& st=*st_ptr;
        make_mc(*mc_ptr,ord);const auto& mc=*mc_ptr;
        tick_step(*res_ptr,st,8,mc);st=res_ptr->state;
        tick_step(*res_ptr,st,128,mc);st=res_ptr->state;
        require(st.session.phase==FieldSessionPhase::attack_choice_pending &&
            st.session.action->action==3 && st.session.action->menu_route==2,"Route2 one-two confirm should enter phase 19");
        {
            const auto raw_session=session_bytes(st.session);
            std::istringstream in(raw_session,std::ios::binary);
            require(session_bytes(load_phase_session(in))==raw_session,"Route2 phase 19 CMJSESSION roundtrip mismatch");
        }
        tick_step(*res_ptr,st,0,mc);const auto& res538=*res_ptr;
        const auto& s538=res538.state.session;
        require(s538.phase==FieldSessionPhase::field_one_two_partner &&
            !s538.action->menu_route && !s538.keeper_area &&
            s538.special_move_context->retained_area_counter61a==std::uint8_t{255} &&
            s538.current.clock.ball_mode==130 &&
            s538.current.field.ball_cell==field_cell_at(72,112) &&
            res538.state.retained_defense_action==std::uint8_t{1} &&
            res538.state.target_chooser && s538.area_ai_target && s538.area_ai_target->recipient==2 &&
            res538.events.size()==1 && res538.events[0].presentation.kind==ControlPresentationKind::display &&
            res538.events[0].presentation.id==16,
            "Route2 one-two dispatch did not enter field_one_two_partner cleanly");
        direct_codecs_into(*scratch_ptr,res538.state);
        *alt_ptr=res538.state;

        tick_step(*res_ptr,*alt_ptr,128,mc);const auto& confirmed=res_ptr->state;
        require(confirmed.session.phase==FieldSessionPhase::field_attack_prepared &&
            confirmed.session.current.clock.ball_mode==0 && !confirmed.target_chooser &&
            confirmed.session.area_ai_target && confirmed.session.area_ai_target->recipient==2 &&
            confirmed.retained_defense_action==std::uint8_t{1} &&
            confirmed.session.human_defense_choices->actions[0]==1,
            "Route2 one-two confirm did not prepare field attack preserving retained43D");
        direct_codecs_into(*scratch_ptr,confirmed);

        tick_step(*res_ptr,*alt_ptr,64,mc);const auto& canceled=res_ptr->state;
        require(canceled.session.phase==FieldSessionPhase::human_action_menu &&
            !canceled.session.action->menu_route && !canceled.session.keeper_area &&
            !canceled.target_chooser && !canceled.session.area_ai_target &&
            canceled.session.special_move_context->retained_area_counter61a==std::uint8_t{255},
            "Route2 one-two B-cancel did not return cleanly to human_action_menu");
        direct_codecs_into(*scratch_ptr,canceled);
    }

    // 5. Atomic rejections at phases 18 and 19 on route2.
    {
        build_route2_menu(*st_ptr,MatchTimingMode::provisional_demo,1,72,112,false,std::nullopt,ord);const auto& s18=*st_ptr;
        make_mc(*mc_ptr,ord);const auto& mc=*mc_ptr;
        direct_runtime_rejects_atomically(s18,{MatchInputKind::presentation_complete,s18.last_sequence+1,0,0},mc);
        *sc_ptr=ord;sc_ptr->action_menu.reset();make_mc(*alt_mc_ptr,*sc_ptr);
        direct_runtime_rejects_atomically(s18,{MatchInputKind::tick,s18.last_sequence+1,0,0},*alt_mc_ptr);

        tick_step(*res_ptr,s18,4,mc);*alt_ptr=res_ptr->state;
        tick_step(*res_ptr,*alt_ptr,128,mc);*alt_ptr=res_ptr->state;const auto& s19=*alt_ptr;
        direct_runtime_rejects_atomically(s19,{MatchInputKind::presentation_complete,s19.last_sequence+1,0,0},mc);
        *sc_ptr=ord;sc_ptr->ai_field_choice.reset();make_mc(*alt_mc_ptr,*sc_ptr);
        direct_runtime_rejects_atomically(s19,{MatchInputKind::tick,s19.last_sequence+1,0,0},*alt_mc_ptr);
        *sc_ptr=ord;sc_ptr->field_encounter_comparison.reset();make_mc(*alt_mc_ptr,*sc_ptr);
        direct_runtime_rejects_atomically(s19,{MatchInputKind::tick,s19.last_sequence+1,0,0},*alt_mc_ptr);
    }
}
void opponent_area_pass_flight_via_general_field_runtime() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
    c.action_menu->titles={31,33,35};
    c.action_menu->backgrounds={32,34,36};
    auto distance_ptr=std::make_unique<PassDistanceContent>();distance_ptr->values.fill(19);const auto& distance=*distance_ptr;
    auto velocity_ptr=std::make_unique<BallVelocityContent>();velocity_ptr->quarter_wave.fill(256);const auto& velocity=*velocity_ptr;
    auto m_ptr=std::make_unique<MatchRuntimeState>();
    auto distant_ptr=std::make_unique<MatchRuntimeState>();
    auto step1_state_ptr=std::make_unique<MatchRuntimeState>();
    auto same_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto mc_ptr=std::make_unique<MatchContent>();
    auto alt_mc_ptr=std::make_unique<MatchContent>();
    auto alt_data_ptr=std::make_unique<ShotContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();

    const auto build_target=[&](MatchRuntimeState& out_m,MatchTimingMode mode,bool same_cell,std::uint8_t auxiliary) {
        *m_ptr=MatchRuntimeState{};auto& m=*m_ptr;
        m.mode=mode;
        m.demo_rng=mode==MatchTimingMode::provisional_demo?1565946979u:0u;
        m.random_values_known=false;
        m.retained_defense_action=std::uint8_t{2};
        m.ball_fraction=MatchBallFraction{17,29};
        auto& s=m.session;
        s.phase=FieldSessionPhase::ordinary_pass_flight_target;
        s.lifecycle=ClassicMatchLifecycleContext{};
        s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
        s.special_move_context=SpecialMoveSessionContext{};
        s.special_move_context->story_stage2b=std::uint8_t{3};
        s.action=ActionContext{1,1,224,0,auxiliary,0,0,0};
        s.recovery=RecoveryContext{0,0,0,1,0,0};
        s.control=ControlContext{0,64,0,0,0,0,0};
        s.scheduling=SchedulingContext{};
        s.experience=ExperienceState{};
        s.score=MatchScoreContext{2,1,4};
        s.keeper_area=KeeperAreaContext{255};
        s.area_defense=KeeperAreaDefenseContext{};
        s.area_defense->actions={4,5,255,255};
        s.human_defense_choices=HumanDefenseChoices{};
        s.human_defense_choices->actions={4,5,255,255,6};
        s.current.clock={1,1,128,0,0};
        auto& f=s.current.field;
        f.side=11;f.ball_owner=13;f.ball_x=64;f.ball_y=112;f.ball_cell=field_cell_at(64,112);
        f.selected_defenders=2;
        s.area_defender_cursor=2;
        s.area_sequence_result=0;
        s.scheduling->selected_ids={0,2,0,0,0};
        f.random_first=19;f.random_second=116;
        for(auto& p:f.roster)p={2,0,300};
        for(auto& p:f.motion){p.x=128u<<8;p.y=128u<<8;p.status=0;}
        const std::uint8_t rx=same_cell?std::uint8_t{64}:std::uint8_t{116};
        const std::uint8_t ry=same_cell?std::uint8_t{112}:std::uint8_t{124};
        f.motion[field_motion_index(15)]={static_cast<std::uint16_t>(unsigned(rx)<<8),
            static_cast<std::uint16_t>(unsigned(ry)<<8),0};
        s.area_ai_target=PhaseSessionState::AreaAiTarget{15,field_cell_at(128,128),12};
        m.last_sequence=3000;
        project_field_random_memory(f,m.random_memory);
        direct_codecs_into(out_m,m);
    };

    for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed}) {
        build_target(*distant_ptr,mode,false,128);const auto& distant=*distant_ptr;
        *mc_ptr=MatchContent{};auto& mc=*mc_ptr;mc.data=c;mc.pass_distance=distance;mc.ball_velocity=velocity;
        step_into(*step_ptr,distant,{MatchInputKind::tick,distant.last_sequence+1,0,0},mc);const auto& step1=*step_ptr;
        const auto step1_diag=step1.diagnostic.empty()?("phase="+std::to_string(static_cast<unsigned>(step1.state.session.phase))+
            " unsup="+std::to_string(step1.unsupported?static_cast<int>(*step1.unsupported):-1)+
            " dest="+std::to_string(step1.state.session.shot_flight?step1.state.session.shot_flight->destination:255u)+
            " exp="+std::to_string(field_cell_at(116,124))+
            " dist="+std::to_string(step1.state.session.shot_flight?step1.state.session.shot_flight->distance:255u)+
            " ctr="+std::to_string(step1.state.session.shot_flight?step1.state.session.shot_flight->counter:255u)+
            " ka="+std::to_string(step1.state.session.keeper_area?1:0)+
            " ad="+std::to_string(step1.state.session.area_defense?1:0)+
            " flg="+std::to_string(step1.state.session.saved_ball_flight_flag)+
            " def="+std::to_string(step1.state.session.current.field.selected_defenders)+
            " fx="+std::to_string(step1.state.ball_fraction?step1.state.ball_fraction->x:255u)+
            " fy="+std::to_string(step1.state.ball_fraction?step1.state.ball_fraction->y:255u)+
            " ret="+std::to_string(step1.state.retained_defense_action.value_or(255u))+
            " 62b="+std::to_string(step1.state.session.physical_ball_distance62b.value_or(255))):step1.diagnostic;
        require(!step1.unsupported && step1.state.session.phase==FieldSessionPhase::ordinary_pass_flight_ready &&
            !step1.state.session.keeper_area && !step1.state.session.area_defense &&
            step1.state.session.saved_ball_flight_flag==1 &&
            step1.state.session.current.field.selected_defenders==0 &&
            step1.state.session.physical_ball_distance62b==std::uint8_t{19} &&
            step1.state.session.shot_flight && step1.state.session.shot_flight->distance==19 &&
            step1.state.session.shot_flight->destination==field_cell_at(116,124) &&
            step1.state.session.shot_flight->counter==38 &&
            step1.state.session.ball_trajectory &&
            step1.state.ball_fraction && step1.state.ball_fraction->x==17 && step1.state.ball_fraction->y==29 &&
            step1.state.retained_defense_action==std::uint8_t{2},
            step1_diag.c_str());
        direct_codecs_into(*step1_state_ptr,step1.state);const auto& step1_state=*step1_state_ptr;
        step_into(*step_ptr,step1_state,{MatchInputKind::tick,step1_state.last_sequence+1,0,0},mc);const auto& step2=*step_ptr;
        require(!step2.unsupported && step2.state.last_sequence==step1_state.last_sequence+1,
            step2.diagnostic.empty()?"Opponent area pass flight failed after entering ordinary_pass_flight_ready":step2.diagnostic.c_str());

        build_target(*same_ptr,mode,true,0);const auto& same=*same_ptr;
        if(mode==MatchTimingMode::original_backed) {
            direct_runtime_rejects_atomically(same,{MatchInputKind::tick,same.last_sequence+1,0,0},mc);
            mc.field_encounter_observation=FieldEncounterObservation{};
            mc.field_encounter_observation->position=AreaShotFlightPosition{17,29,120,340};
        }
        step_into(*step_ptr,same,{MatchInputKind::tick,same.last_sequence+1,0,0},mc);const auto& arrival=*step_ptr;
        require(!arrival.unsupported && arrival.state.session.phase==FieldSessionPhase::ordinary_pass_flight_arrival &&
            !arrival.state.session.keeper_area && !arrival.state.session.area_defense &&
            arrival.state.session.shot_flight && arrival.state.session.shot_flight->counter==255 &&
            arrival.state.session.ball_trajectory &&
            arrival.state.session.ball_trajectory->vx==(mode==MatchTimingMode::original_backed?std::uint16_t{120}:std::uint16_t{0}) &&
            arrival.state.session.ball_trajectory->vy==(mode==MatchTimingMode::original_backed?std::uint16_t{340}:std::uint16_t{0}),
            arrival.diagnostic.empty()?"Opponent same-cell area pass flight did not enter ordinary_pass_flight_arrival":arrival.diagnostic.c_str());
        direct_codecs_into(*scratch_ptr,arrival.state);
    }

    // Atomic rejections on missing numeric providers and non-tick / non-neutral inputs.
    {
        build_target(*distant_ptr,MatchTimingMode::provisional_demo,false,0);const auto& base=*distant_ptr;
        *mc_ptr=MatchContent{};auto& mc=*mc_ptr;mc.data=c;mc.pass_distance=distance;mc.ball_velocity=velocity;
        const MatchInput ack{MatchInputKind::presentation_complete,base.last_sequence+1,0,0};
        direct_runtime_rejects_atomically(base,ack,mc);
        const MatchInput pressed{MatchInputKind::tick,base.last_sequence+1,0,128};
        direct_runtime_rejects_atomically(base,pressed,mc);
        *alt_mc_ptr=mc;alt_mc_ptr->pass_distance.reset();
        direct_runtime_rejects_atomically(base,{MatchInputKind::tick,base.last_sequence+1,0,0},*alt_mc_ptr);
        *alt_mc_ptr=mc;alt_mc_ptr->ball_velocity.reset();
        direct_runtime_rejects_atomically(base,{MatchInputKind::tick,base.last_sequence+1,0,0},*alt_mc_ptr);
        *alt_mc_ptr=mc;*alt_data_ptr=c;alt_data_ptr->movement.reset();alt_mc_ptr->data=*alt_data_ptr;
        direct_runtime_rejects_atomically(base,{MatchInputKind::tick,base.last_sequence+1,0,0},*alt_mc_ptr);
    }
}
void home_route2_action6_clearance_skips_special_catalog_atomically() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
    c.action_menu->titles={31,33,35};
    c.action_menu->backgrounds={32,34,36};
    c.action_menu->directions[2]={255,1,2,6};
    {
        auto rules=std::make_shared<SpecialMoveContent>(*c.special_moves);
        rules->types[2].slots[rules->dispatch.attack_slots[2]]={{3,{},SpecialMovePredicateKind::always,{}}};
        validate_special_move_content(*rules);
        c.special_moves=rules;
    }
    auto distance_ptr=std::make_unique<PassDistanceContent>();distance_ptr->values.fill(7);const auto& distance=*distance_ptr;
    auto velocity_ptr=std::make_unique<BallVelocityContent>();velocity_ptr->quarter_wave.fill(256);const auto& velocity=*velocity_ptr;

    auto m_ptr=std::make_unique<MatchRuntimeState>();auto& m=*m_ptr;
    m.mode=MatchTimingMode::provisional_demo;
    m.demo_rng=1565946979u;
    m.random_values_known=false;
    m.retained_defense_action=std::uint8_t{1};
    m.ball_fraction=MatchBallFraction{0,0};
    auto& s=m.session;
    s.phase=FieldSessionPhase::keeper_area_prepared;
    s.lifecycle=ClassicMatchLifecycleContext{};
    s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{0,2,227,12,1,0,0,4};
    s.recovery=RecoveryContext{0,0,0,2,0,0};
    s.control=ControlContext{10,0,4,128,0,7,3};
    s.scheduling=SchedulingContext{};
    s.experience=ExperienceState{};
    s.score=MatchScoreContext{2,1,4};
    s.keeper_area=KeeperAreaContext{255};
    s.current.clock={1,1,128,0,0};
    auto& f=s.current.field;
    f.side=0;f.ball_owner=1;f.ball_x=72;f.ball_y=112;f.ball_cell=5;
    for(auto& p:f.roster)p={2,0,300};
    for(auto& p:f.motion){p.x=128u<<8;p.y=128u<<8;p.status=0;}
    f.motion[field_motion_index(1)]={static_cast<std::uint16_t>(72u<<8),static_cast<std::uint16_t>(112u<<8),0};
    m.last_sequence=2105;
    project_field_random_memory(f,m.random_memory);

    auto mc_ptr=std::make_unique<MatchContent>();auto& mc=*mc_ptr;mc.data=c;mc.pass_distance=distance;mc.ball_velocity=velocity;
    auto st_ptr=std::make_unique<MatchRuntimeState>();auto v0_ptr=std::make_unique<MatchRuntimeState>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    step_into(*step_ptr,m,{MatchInputKind::presentation_complete,m.last_sequence+1,0,0},mc);*st_ptr=std::move(step_ptr->state);auto& st=*st_ptr;
    step_into(*step_ptr,st,{MatchInputKind::tick,st.last_sequence+1,0,8},mc);st=std::move(step_ptr->state);
    require(st.session.phase==FieldSessionPhase::human_action_menu &&
        st.session.action->action==6 && st.session.action->menu_route==2,
        "Up should select action 6 clearance on route2");
    step_into(*step_ptr,st,{MatchInputKind::tick,st.last_sequence+1,0,128},mc);st=std::move(step_ptr->state);
    require(st.session.phase==FieldSessionPhase::attack_choice_pending &&
        st.session.action->action==6 && st.session.action->menu_route==2 && !st.session.special_move_context,
        "Confirming action 6 should reach phase 19 on route2 without special context");

    // 1C:8C06 skips special_entry for action >= 4.
    // Missing private area_attack6 / capture_clearance content must reject atomically
    // without touching menu_route or opening special_move_context.
    {
        step_into(*step_ptr,st,{MatchInputKind::tick,st.last_sequence+1,0,0},mc);const auto& missing=*step_ptr;
        require(missing.unsupported==UnsupportedCapability::action &&
            missing.diagnostic.find("catalog")==std::string::npos &&
            missing.diagnostic.find("action >= 4")==std::string::npos &&
            missing.diagnostic.find("area attack6")!=std::string::npos &&
            saved(missing.state)==saved(st) &&
            missing.state.session.action->menu_route==2 && !missing.state.session.special_move_context,
            missing.diagnostic.empty()?"Missing area_attack6 did not reject atomically":missing.diagnostic.c_str());
    }

    // With area_attack6 + capture_clearance, ball_variant == 0 hits the 1C:8203 guard atomically.
    c.area_attack6=FieldDefenseContent{};
    c.area_attack6->skill_selectors[0]={255,1,1};
    c.area_attack6->moves[0]={{0,7,80,0},{252,14,0,0}};
    c.area_attack6->strength_curve.fill(10);
    c.capture_clearance=CaptureClearanceContent{};
    for(auto& pair:c.capture_clearance->destinations)pair={76,84};
    c.capture_clearance->distance_adjustment=4;
    mc.data=c;
    {
        *v0_ptr=st;v0_ptr->session.recovery->ball_variant=0;const auto& v0=*v0_ptr;
        step_into(*step_ptr,v0,{MatchInputKind::tick,v0.last_sequence+1,0,0},mc);const auto& trap=*step_ptr;
        require(trap.unsupported==UnsupportedCapability::action &&
            trap.diagnostic.find("nonzero ball variant")!=std::string::npos &&
            saved(trap.state)==saved(v0),
            trap.diagnostic.empty()?"ball_variant == 0 was not trapped":trap.diagnostic.c_str());
    }

    // Valid dispatch enters prepare_own_area_clearance; until phase_session relaxes side==11/menu_route==2
    // for phases 79..94 and 104..113, validate_phase_session rejects cleanly and atomically.
    {
        step_into(*step_ptr,st,{MatchInputKind::tick,st.last_sequence+1,0,0},mc);const auto& prepared=*step_ptr;
        if(!prepared.unsupported) {
            require(prepared.state.session.phase==FieldSessionPhase::keeper_area_attack_prepared &&
                prepared.state.session.action->menu_route==2 &&
                prepared.state.session.action->action==6 &&
                prepared.state.session.current.field.roster[1].stamina==220 &&
                !prepared.state.session.special_move_context,
                "Own-area clearance dispatch did not prepare home action6 state");
        } else {
            require(prepared.unsupported==UnsupportedCapability::action &&
                prepared.diagnostic.find("matching attack or defense side")!=std::string::npos &&
                saved(prepared.state)==saved(st) &&
                prepared.state.session.action->menu_route==2 &&
                !prepared.state.session.special_move_context,
                prepared.diagnostic.empty()?"Unexpected diagnostic at phase 19 action6":prepared.diagnostic.c_str());
        }
    }
}
void home_route2_action6_energy_defender_and_race_parity() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
    c.area_attack6=FieldDefenseContent{};
    c.area_attack6->skill_selectors[0]={255,1,1};
    c.area_attack6->moves[0]={{0,7,80,0},{252,14,0,0}};
    c.area_attack6->strength_curve.fill(10);
    c.area_comparison=AreaComparisonContent{};
    for(auto& pair:c.area_comparison->variation)pair={100,100};
    c.area_comparison->thresholds={200,100,50,0};
    c.field_comparison.eligibility.resize(10,0);
    c.defense.skill_selectors[2]={1,1,1};
    c.defense.moves[2]={{0,5,50,0}};
    c.defense.skill_selectors[4]={1,1,1};
    c.defense.moves[4]={{0,4,40,0},{252,8,60,0}};
    c.defense.strength_curve.fill(10);
    c.field_players.ordinary.fill(0);
    c.field_players.alternate.assign(20,0);

    // Home action6 1A:8F72 / 1A:8FFB / 1A:8F9E parity.
    const auto healthy=prepare_opponent_area_action(
        {1,3,static_cast<std::uint8_t>(400u&255u),static_cast<std::uint8_t>(400u>>8),0},
        6,2,0,0x55u,0xAAu,c);
    require(healthy.energy.cost==80 && healthy.energy.stamina==320 &&
        !healthy.energy.weakened && healthy.action_power.subtype==0 && healthy.action_power.power==5,
        "Healthy side0 action6 energy/power mismatch");

    const auto crit=prepare_opponent_area_action(
        {1,3,static_cast<std::uint8_t>(400u&255u),static_cast<std::uint8_t>(400u>>8),0},
        6,2,0,0u,0u,c);
    require(crit.energy.stamina==320 && !crit.energy.weakened &&
        crit.action_power.subtype==128 && crit.action_power.power==10,
        "Critical 1A:8F9E carry mismatch on side0 action6");

    const auto weak=prepare_opponent_area_action(
        {1,3,std::uint8_t{40},std::uint8_t{0},0},
        6,2,0,0x55u,0xAAu,c);
    require(weak.energy.stamina==0 && weak.energy.weakened &&
        weak.action_power.power==0 && weak.action_power.subtype==0,
        "Weakened 1A:8FFB stamina clamp/shift mismatch on side0 action6");

    bool rejected_sub1=false;
    try{(void)prepare_opponent_area_action({1,3,100,0,0},6,2,1,0,0,c);}
    catch(const std::invalid_argument&){rejected_sub1=true;}
    require(rejected_sub1,"Home action6 subtype 1 should be rejected");

    // Away defender (id=18) for side0 action6: defense 2 & special defense 4 sub 1 never debit stamina.
    const auto tackled=compare_area_defender(
        {18,48,static_cast<std::uint8_t>(300u&255u),static_cast<std::uint8_t>(300u>>8),0},
        6,0,2,2,0,5,128,128,c);
    require(tackled.defender.energy.stamina==300 && !tackled.defender.energy.weakened &&
        tackled.comparison.incoming_power==5,
        "Side0 action6 tackle comparison must preserve away defender stamina");

    const auto special_blocked=compare_area_defender(
        {18,48,static_cast<std::uint8_t>(300u&255u),static_cast<std::uint8_t>(300u>>8),0},
        6,0,2,4,1,5,128,128,c);
    require(special_blocked.defender.energy.stamina==300 && !special_blocked.defender.energy.weakened &&
        special_blocked.defender.preparation.move_effect==252 && special_blocked.comparison.subtype==1,
        "Side0 action6 special passcut (4,1) comparison mismatch");

    bool rejected_home_block_sub1=false;
    try{(void)prepare_area_defender({1,23,80,0,0},6,0,2,4,1,c);}
    catch(const std::invalid_argument&){rejected_home_block_sub1=true;}
    require(rejected_home_block_sub1,"Home defender defense=4 subtype=1 must remain rejected");

    // Loose-ball race for side0 clearance: active candidate side0 (player 5), opposing candidate side11 (player 12).
    auto rf_ptr=std::make_unique<FieldPhaseState>();auto& rf=*rf_ptr;rf.side=0;rf.ball_owner=1;rf.ball_x=76;rf.ball_y=84;rf.ball_cell=field_cell_at(76,84);
    for(auto& p:rf.roster)p={2,0,300};
    for(auto& p:rf.motion){p.x=200u<<8;p.y=160u<<8;}
    rf.motion[field_motion_index(5)]={static_cast<std::uint16_t>(76u<<8),static_cast<std::uint16_t>(84u<<8),0};
    rf.motion[field_motion_index(12)]={static_cast<std::uint16_t>(160u<<8),static_cast<std::uint16_t>(128u<<8),0};
    auto mv_ptr=std::make_unique<FieldPhaseContent>();mv_ptr->profiles.speeds.resize(1);mv_ptr->geometry.direction_thresholds.fill(65535);
    auto pm_ptr=std::make_unique<PlayerProfileMappings>();auto rc_ptr=std::make_unique<ClearanceRaceContent>();rc_ptr->speeds[0]={256,256};
    const auto raced=resolve_field_loose_ball_race(rf,0,4,*pm_ptr,*mv_ptr,*rc_ptr);
    require(raced.active_candidate==5 && raced.opposing_candidate==12 &&
        raced.winner==std::optional<std::uint8_t>{std::uint8_t{5}},
        "Side0 loose-ball clearance race selected unexpected candidates or winner");
}
void away_area_action6_race_recovery_and_control_runtime() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
    c.area_attack6=FieldDefenseContent{};
    c.area_attack6->skill_selectors[0]={255,1,1};
    c.area_attack6->moves[0]={{0,7,80,0},{252,14,0,0}};
    c.area_attack6->strength_curve.fill(10);
    c.capture_clearance=CaptureClearanceContent{};
    for(auto& pair:c.capture_clearance->destinations)pair={76,84};
    c.capture_clearance->distance_adjustment=4;
    c.experience=ExperienceContent{};
    c.experience->stage_bases[0]=4;c.experience->reward_factors.fill(64);
    c.movement=FieldPhaseContent{};
    c.movement->profiles.speeds.resize(1);
    c.movement->geometry.direction_thresholds.fill(65535);
    c.control_movement=ControlMovementContent{};
    c.control_movement->carrier_speeds.fill(128);
    auto race=std::make_shared<ClearanceRaceContent>();
    race->speeds.fill({256,256});
    c.pass_race=race;
    auto distance_ptr=std::make_unique<PassDistanceContent>();distance_ptr->values.fill(7);const auto& distance=*distance_ptr;
    auto velocity_ptr=std::make_unique<BallVelocityContent>();velocity_ptr->quarter_wave.fill(256);const auto& velocity=*velocity_ptr;
    auto cur_ptr=std::make_unique<MatchRuntimeState>();
    auto mc_ptr=std::make_unique<MatchContent>();
    auto alt_mc_ptr=std::make_unique<MatchContent>();
    auto alt_data_ptr=std::make_unique<ShotContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();

    const auto build_cont=[&](MatchRuntimeState& m,MatchTimingMode mode,std::uint8_t def_count) {
        m=MatchRuntimeState{};
        m.mode=mode;
        m.demo_rng=mode==MatchTimingMode::provisional_demo?1565946979u:0u;
        m.random_values_known=false;
        m.ball_fraction=MatchBallFraction{0,0};
        auto& s=m.session;
        s.phase=FieldSessionPhase::keeper_area_attack_continuation;
        s.lifecycle=ClassicMatchLifecycleContext{};
        s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
        s.action=ActionContext{6,2,def_count,12,0,0,0,7};
        s.recovery=RecoveryContext{static_cast<std::uint8_t>(def_count?2:0),0,0,1,0,0};
        s.control=ControlContext{10,0,4,128,0,0,16};
        s.scheduling=SchedulingContext{};
        s.experience=ExperienceState{};
        s.score=MatchScoreContext{2,1,4};
        s.keeper_area=KeeperAreaContext{255};
        s.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,80};
        s.current.clock={82,0,0,0,0};
        auto& f=s.current.field;
        f.side=11;f.ball_owner=12;f.ball_x=183;f.ball_y=152;f.ball_cell=field_cell_at(183,152);
        f.random_first=0;f.random_second=128;
        for(auto& p:f.roster)p={2,0,300};
        for(auto& p:f.motion){p.x=100u<<8;p.y=120u<<8;p.status=0;}
        f.motion[field_motion_index(12)]={static_cast<std::uint16_t>(183u<<8),static_cast<std::uint16_t>(152u<<8),0};
        s.area_defense=KeeperAreaDefenseContext{};
        if(def_count) {
            f.selected_defenders=1;
            s.scheduling->selected_ids={2,0,0,0,0};
            s.area_defense->actions={6,255,255,255};
            s.area_defender_cursor=1;
            s.area_sequence_result=0;
        } else {
            s.area_sequence_result=0;
        }
        m.last_sequence=1200;
        project_field_random_memory(f,m.random_memory);
        validate_phase_session(s);
    };

    for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed}) {
        // 1. Winner path: 93 -> 104 -> 106 (script 28) -> 108 -> 113 (script 30) -> control_ready (provisional).
        {
            build_cont(*cur_ptr,mode,1);auto& cur=*cur_ptr;
            cur.session.current.field.motion[field_motion_index(13)]={
                static_cast<std::uint16_t>(179u<<8),static_cast<std::uint16_t>(171u<<8),0};
            *mc_ptr=MatchContent{};auto& mc=*mc_ptr;mc.data=c;mc.pass_distance=distance;mc.ball_velocity=velocity;
            if(mode==MatchTimingMode::original_backed) {
                direct_runtime_rejects_atomically(cur,{MatchInputKind::presentation_complete,cur.last_sequence+1,0,0},mc);
                mc.field_encounter_observation=FieldEncounterObservation{};
                mc.field_encounter_observation->presentation=FieldEncounterPresentation{0,0,std::uint8_t{1}};
                mc.field_encounter_observation->random_values=std::array<std::uint8_t,2>{0,128};
            }
            step_into(*step_ptr,cur,{MatchInputKind::presentation_complete,cur.last_sequence+1,0,0},mc);const auto& p104=*step_ptr;
            require(!p104.unsupported && p104.state.session.phase==FieldSessionPhase::area_action6_destination_pending &&
                p104.state.session.current.field.ball_x==179 && p104.state.session.current.field.ball_y==171 &&
                p104.state.session.physical_ball_distance62b==std::uint8_t{4} &&
                p104.state.session.experience->totals[0]==1,
                p104.diagnostic.empty()?"Action6 93->104 failed":p104.diagnostic.c_str());
            cur=std::move(step_ptr->state);

            mc.field_encounter_observation.reset();
            *alt_data_ptr=c;alt_data_ptr->pass_race.reset();
            *alt_mc_ptr=mc;alt_mc_ptr->data=*alt_data_ptr;
            direct_runtime_rejects_atomically(cur,{MatchInputKind::tick,cur.last_sequence+1,0,0},*alt_mc_ptr);

            step_into(*step_ptr,cur,{MatchInputKind::tick,cur.last_sequence+1,0,0},mc);const auto& p106=*step_ptr;
            require(!p106.unsupported && p106.state.session.phase==FieldSessionPhase::area_action6_race_winner &&
                p106.state.session.current.field.ball_owner==13 && p106.state.session.current.field.side==11 &&
                p106.events.size()==1 && p106.events[0].presentation.kind==ControlPresentationKind::script &&
                p106.events[0].presentation.id==28,
                p106.diagnostic.empty()?"Action6 104->106 winner failed":p106.diagnostic.c_str());
            cur=std::move(step_ptr->state);

            if(mode==MatchTimingMode::original_backed) {
                direct_runtime_rejects_atomically(cur,{MatchInputKind::presentation_complete,cur.last_sequence+1,0,0},mc);
                mc.field_encounter_observation=FieldEncounterObservation{};
                mc.field_encounter_observation->presentation=FieldEncounterPresentation{0,0,std::uint8_t{1}};
            }
            step_into(*step_ptr,cur,{MatchInputKind::presentation_complete,cur.last_sequence+1,0,0},mc);const auto& p108=*step_ptr;
            require(!p108.unsupported && p108.state.session.phase==FieldSessionPhase::area_action6_control_pending,
                p108.diagnostic.empty()?"Action6 106->108 failed":p108.diagnostic.c_str());
            cur=std::move(step_ptr->state);

            mc.field_encounter_observation.reset();
            step_into(*step_ptr,cur,{MatchInputKind::tick,cur.last_sequence+1,0,0},mc);const auto& p113=*step_ptr;
            require(!p113.unsupported && p113.state.session.phase==FieldSessionPhase::area_action6_control_ready &&
                p113.state.session.control->decision_timer==10 && p113.events.size()>=4 &&
                p113.events[2].presentation.kind==ControlPresentationKind::script &&
                p113.events[2].presentation.id==30,
                p113.diagnostic.empty()?"Action6 108->113 control setup failed":p113.diagnostic.c_str());
            cur=std::move(step_ptr->state);

            if(mode==MatchTimingMode::provisional_demo) {
                step_into(*step_ptr,cur,{MatchInputKind::tick,cur.last_sequence+1,0,0},mc);const auto& polled=*step_ptr;
                require(!polled.unsupported && polled.state.session.phase==FieldSessionPhase::control_ready &&
                    polled.state.session.control->decision_timer==9 && !polled.state.session.action->menu_route,
                    polled.diagnostic.empty()?"Action6 113 did not transition cleanly into control_ready polling":polled.diagnostic.c_str());
            } else {
                direct_runtime_rejects_atomically(cur,{MatchInputKind::tick,cur.last_sequence+1,0,0},mc);
            }
        }

        // 2. Timeout -> Recovery path (0 defenders -> no XP): 93 -> 104 -> 107 (script 52) -> 109 (script 44) -> 110 -> 113.
        {
            build_cont(*cur_ptr,mode,0);auto& cur=*cur_ptr;
            *mc_ptr=MatchContent{};auto& mc=*mc_ptr;mc.data=c;mc.pass_distance=distance;mc.ball_velocity=velocity;
            if(mode==MatchTimingMode::original_backed) {
                mc.field_encounter_observation=FieldEncounterObservation{};
                mc.field_encounter_observation->presentation=FieldEncounterPresentation{0,0,std::uint8_t{1}};
                mc.field_encounter_observation->random_values=std::array<std::uint8_t,2>{0,128};
            }
            step_into(*step_ptr,cur,{MatchInputKind::presentation_complete,cur.last_sequence+1,0,0},mc);const auto& p104=*step_ptr;
            require(!p104.unsupported && p104.state.session.phase==FieldSessionPhase::area_action6_destination_pending &&
                p104.state.session.experience->totals[0]==0,
                "Action6 0-defender clearance must not award carrier XP");
            cur=std::move(step_ptr->state);

            mc.field_encounter_observation.reset();
            step_into(*step_ptr,cur,{MatchInputKind::tick,cur.last_sequence+1,0,0},mc);const auto& p107=*step_ptr;
            require(!p107.unsupported && p107.state.session.phase==FieldSessionPhase::area_action6_race_timeout &&
                p107.events.size()==1 && p107.events[0].presentation.kind==ControlPresentationKind::script &&
                p107.events[0].presentation.id==52,
                p107.diagnostic.empty()?"Action6 104->107 timeout failed":p107.diagnostic.c_str());
            cur=std::move(step_ptr->state);

            if(mode==MatchTimingMode::original_backed) {
                direct_runtime_rejects_atomically(cur,{MatchInputKind::presentation_complete,cur.last_sequence+1,0,0},mc);
                mc.field_encounter_observation=FieldEncounterObservation{};
                mc.field_encounter_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{1}};
                mc.field_encounter_observation->random_values=std::array<std::uint8_t,2>{5,10};
            }
            step_into(*step_ptr,cur,{MatchInputKind::presentation_complete,cur.last_sequence+1,0,0},mc);const auto& p109=*step_ptr;
            require(!p109.unsupported && p109.state.session.phase==FieldSessionPhase::area_action6_recovered_owner &&
                p109.events.size()==1 && p109.events[0].presentation.kind==ControlPresentationKind::script &&
                p109.events[0].presentation.id==44,
                p109.diagnostic.empty()?"Action6 107->109 recovery failed":p109.diagnostic.c_str());
            cur=std::move(step_ptr->state);

            mc.field_encounter_observation.reset();
            if(mode==MatchTimingMode::original_backed) {
                mc.field_encounter_observation=FieldEncounterObservation{};
                mc.field_encounter_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{1}};
            }
            step_into(*step_ptr,cur,{MatchInputKind::presentation_complete,cur.last_sequence+1,0,0},mc);const auto& p110=*step_ptr;
            require(!p110.unsupported && p110.state.session.phase==FieldSessionPhase::area_action6_recovered_control,
                p110.diagnostic.empty()?"Action6 109->110 failed":p110.diagnostic.c_str());
            cur=std::move(step_ptr->state);

            mc.field_encounter_observation.reset();
            step_into(*step_ptr,cur,{MatchInputKind::tick,cur.last_sequence+1,0,0},mc);const auto& p113=*step_ptr;
            require(!p113.unsupported && p113.state.session.phase==FieldSessionPhase::area_action6_control_ready,
                p113.diagnostic.empty()?"Action6 110->113 failed":p113.diagnostic.c_str());
        }
    }
}
void away_own_goal_area_route2_opens_and_completes_defense_menu() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
    c.goal_area_keeper_cells.reset();
    c.area_defense_menu->titles={41,42,43};
    c.area_defense_menu->directions[2]={4,2,6,5};
    c.action_menu->titles={31,33,35};
    c.action_menu->backgrounds={32,34,36};
    auto distance_ptr=std::make_unique<PassDistanceContent>();distance_ptr->values.fill(7);const auto& distance=*distance_ptr;
    auto velocity_ptr=std::make_unique<BallVelocityContent>();velocity_ptr->quarter_wave.fill(256);const auto& velocity=*velocity_ptr;
    auto m_ptr=std::make_unique<MatchRuntimeState>();
    auto cur_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto mc_ptr=std::make_unique<MatchContent>();
    auto alt_mc_ptr=std::make_unique<MatchContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();

    const auto build_away_route2=[&](MatchRuntimeState& out_m,MatchTimingMode mode,std::uint8_t bx,std::uint8_t by,
        std::uint8_t facing,std::uint8_t keeper_penalty,bool with_defender,bool with_hdc) {
        *m_ptr=MatchRuntimeState{};auto& m=*m_ptr;
        m.mode=mode;
        m.demo_rng=mode==MatchTimingMode::provisional_demo?1565946979u:0u;
        m.random_values_known=false;
        m.retained_defense_action=with_defender?std::optional<std::uint8_t>{}:std::optional<std::uint8_t>{std::uint8_t{2}};
        m.ball_fraction=MatchBallFraction{0,0};
        auto& s=m.session;
        s.phase=FieldSessionPhase::keeper_area_prepared;
        s.lifecycle=ClassicMatchLifecycleContext{};
        s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
        s.action=ActionContext{0,2,227,12,1,0,0,4};
        s.recovery=RecoveryContext{0,0,0,1,0,0};
        s.control=ControlContext{10,facing,4,128,0,7,3};
        s.scheduling=SchedulingContext{};
        s.experience=ExperienceState{};
        s.experience->totals[10]=0x4d09u;
        s.score=MatchScoreContext{2,1,4};
        s.keeper_area=KeeperAreaContext{255};
        s.saved_ball_flight_flag=1;
        s.current.clock={1,1,128,0,0};
        auto& f=s.current.field;
        f.side=11;f.ball_owner=13;f.ball_x=bx;f.ball_y=by;f.ball_cell=field_cell_at(bx,by);
        f.random_first=19;f.random_second=116;
        f.keepers[0].penalty=keeper_penalty;
        for(auto& p:f.roster)p={2,0,300};
        for(auto& p:f.motion){p.x=100u<<8;p.y=124u<<8;p.status=0;}
        f.motion[field_motion_index(13)]={static_cast<std::uint16_t>(unsigned(bx)<<8),static_cast<std::uint16_t>(unsigned(by)<<8),0};
        if(with_defender) {
            f.selected_defenders=1;
            s.scheduling->selected_ids={2,0,0,0,0};
            f.motion[field_motion_index(2)]={static_cast<std::uint16_t>(unsigned(bx+4u)<<8),static_cast<std::uint16_t>(unsigned(by)<<8),0};
        }
        if(with_hdc)s.human_defense_choices=HumanDefenseChoices{};
        m.last_sequence=1191;
        project_field_random_memory(f,m.random_memory);
        direct_codecs_into(out_m,m);
    };

    for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed}) {
        // 1. Empty defender prefix: 65 -> 68 (keeper_area_choices_done), no RNG or keeper cells read.
        {
            build_away_route2(*cur_ptr,mode,196,124,64,24,false,false);const auto& base=*cur_ptr;
            *mc_ptr=MatchContent{};auto& mc=*mc_ptr;mc.data=c;mc.pass_distance=distance;mc.ball_velocity=velocity;
            const MatchInput ack{MatchInputKind::presentation_complete,base.last_sequence+1,0,0};
            if(mode==MatchTimingMode::original_backed) {
                direct_runtime_rejects_atomically(base,ack,mc);
                mc.field_encounter_observation=FieldEncounterObservation{};
                mc.field_encounter_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{1}};
            }
            step_into(*step_ptr,base,ack,mc);const auto& p68=*step_ptr;
            require(!p68.unsupported && p68.state.session.phase==FieldSessionPhase::keeper_area_choices_done &&
                p68.state.session.action->menu_route==2 && p68.state.session.current.field.side==11 &&
                !p68.state.session.current.field.selected_defenders &&
                p68.state.session.experience->totals[10]==0x0109u &&
                p68.state.demo_rng==base.demo_rng &&
                p68.state.session.current.field.random_first==19 && p68.state.session.current.field.random_second==116 &&
                p68.state.retained_defense_action==std::uint8_t{2} &&
                p68.events.size()==3 && p68.events[0].presentation.id==63 &&
                p68.events[1].presentation.id==65 && p68.events[2].presentation.kind==ControlPresentationKind::clear_overlay,
                p68.diagnostic.empty()?"Away route2 empty phase 65 failed to open phase 68":p68.diagnostic.c_str());
            direct_codecs_into(*scratch_ptr,p68.state);
        }

        // 2. Active home defender id=2: 65 -> 69 -> 70 -> 71 -> 70 -> 72 without RNG on 65.
        {
            build_away_route2(*cur_ptr,mode,188,112,0,0,true,false);const auto& base=*cur_ptr;
            *mc_ptr=MatchContent{};auto& mc=*mc_ptr;mc.data=c;mc.pass_distance=distance;mc.ball_velocity=velocity;
            const MatchInput ack{MatchInputKind::presentation_complete,base.last_sequence+1,0,0};
            if(mode==MatchTimingMode::original_backed) {
                mc.away_area_menu_observation=ClassicAwayAreaMenuObservation{
                    FieldEncounterPresentation{0,0,std::uint8_t{1}},std::uint8_t{7},std::array<std::uint8_t,4>{}};
                *alt_mc_ptr=mc;alt_mc_ptr->away_area_menu_observation->blink620.reset();
                direct_runtime_rejects_atomically(base,ack,*alt_mc_ptr);
            }
            step_into(*step_ptr,base,ack,mc);const auto& p69=*step_ptr;
            require(!p69.unsupported && p69.state.session.phase==FieldSessionPhase::keeper_area_defense_ready &&
                p69.state.session.action->menu_route==2 && p69.state.session.current.field.selected_defenders==1 &&
                p69.state.session.scheduling->selected_ids[0]==2 &&
                p69.state.demo_rng==base.demo_rng &&
                p69.state.session.current.field.random_first==19 && p69.state.session.current.field.random_second==116 &&
                p69.events.size()==5 && p69.events[0].presentation.id==63 &&
                p69.events[2].presentation.id==18 && p69.events[3].presentation.id==29 &&
                p69.events[4].presentation.id==43,
                p69.diagnostic.empty()?"Away route2 nonempty phase 65 failed to open phase 69":p69.diagnostic.c_str());
            direct_codecs_into(*cur_ptr,p69.state);

            step_into(*step_ptr,*cur_ptr,{MatchInputKind::tick,cur_ptr->last_sequence+1,0,4},mc);const auto& polled=*step_ptr;
            require(!polled.unsupported && polled.state.session.phase==FieldSessionPhase::keeper_area_defense_poll &&
                polled.state.session.area_defense->actions[0]==6,
                polled.diagnostic.empty()?"Away route2 poll did not select action 6":polled.diagnostic.c_str());
            *cur_ptr=std::move(step_ptr->state);

            step_into(*step_ptr,*cur_ptr,{MatchInputKind::tick,cur_ptr->last_sequence+1,0,128},mc);const auto& confirmed=*step_ptr;
            require(!confirmed.unsupported && confirmed.state.session.phase==FieldSessionPhase::keeper_area_defense_preparation &&
                confirmed.state.retained_defense_action==std::uint8_t{6},
                confirmed.diagnostic.empty()?"Away route2 confirm did not enter preparation 71":confirmed.diagnostic.c_str());
            *cur_ptr=std::move(step_ptr->state);

            step_into(*step_ptr,*cur_ptr,{MatchInputKind::tick,cur_ptr->last_sequence+1,0,0},mc);const auto& reg=*step_ptr;
            require(!reg.unsupported && reg.state.session.phase==FieldSessionPhase::keeper_area_defense_poll &&
                reg.state.session.action->cursor==1,
                reg.diagnostic.empty()?"Away route2 register did not advance cursor":reg.diagnostic.c_str());
            *cur_ptr=std::move(step_ptr->state);

            step_into(*step_ptr,*cur_ptr,{MatchInputKind::tick,cur_ptr->last_sequence+1,0,128},mc);const auto& done=*step_ptr;
            require(!done.unsupported && done.state.session.phase==FieldSessionPhase::keeper_area_defense_complete &&
                done.state.retained_defense_action==std::uint8_t{6},
                done.diagnostic.empty()?"Away route2 completion did not enter phase 72":done.diagnostic.c_str());
            direct_codecs_into(*scratch_ptr,done.state);
        }
    }
}
void unopposed_area_shot_retained_defense_action_guard() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
    c.contact=ContactPreludeContent{};
    c.contact->field_elapsed.fill(1);c.contact->field_elapsed[13]=2;
    c.contact->defender_status.fill(4);c.contact->defender_status[6]=7;
    c.contact->keeper_elapsed.fill(1);
    c.contact->keeper_elapsed[1]=2;c.contact->keeper_elapsed[3]=3;c.contact->keeper_elapsed[5]=4;
    c.initial_area_actions=InitialAreaActionContent{};
    c.initial_area_actions->empty_elapsed={8,9,10,0,0,0};
    auto m_ptr=std::make_unique<MatchRuntimeState>();
    auto cur_ptr=std::make_unique<MatchRuntimeState>();
    auto mc_ptr=std::make_unique<MatchContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    const auto base_home=[&](MatchRuntimeState& out_m,std::optional<std::uint8_t> retained) {
        *m_ptr=MatchRuntimeState{};auto& m=*m_ptr;
        m.mode=MatchTimingMode::provisional_demo;m.demo_rng=1565946979u;
        m.retained_defense_action=retained;
        m.ball_fraction=MatchBallFraction{0,0};
        auto& s=m.session;
        s.phase=FieldSessionPhase::keeper_area_attack_continuation;
        s.lifecycle=ClassicMatchLifecycleContext{};
        s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
        s.action=ActionContext{0,1,0,12,0,0,0,4};
        s.recovery=RecoveryContext{13,1,0,1,0,0};
        s.control=ControlContext{10,0,8,0,0,0,0};
        s.scheduling=SchedulingContext{};
        s.experience=ExperienceState{};
        s.score=MatchScoreContext{0,1,4};
        s.keeper_area=KeeperAreaContext{255};
        s.human_defense_choices=HumanDefenseChoices{};
        s.special_move_context=SpecialMoveSessionContext{};
        s.special_move_context->story_stage2b=std::uint8_t{3};
        s.special_move_context->move_cost43f=std::uint16_t{50};
        s.area_sequence_result=0;
        s.current.clock={137,0,0,0,0};
        auto& f=s.current.field;
        f.side=0;f.ball_owner=8;f.ball_x=180;f.ball_y=140;f.ball_cell=209;
        f.random_first=20;f.random_second=31;f.selected_defenders=0;
        for(auto& p:f.roster)p={2,0,300};
        for(auto& p:f.motion){p.x=100u<<8;p.y=120u<<8;p.status=0;}
        m.last_sequence=2054;
        project_field_random_memory(f,m.random_memory);
        direct_codecs_into(out_m,m);
    };
    const auto base_away=[&](MatchRuntimeState& out_m,std::optional<std::uint8_t> retained) {
        *m_ptr=MatchRuntimeState{};auto& m=*m_ptr;
        m.mode=MatchTimingMode::provisional_demo;m.demo_rng=1565946979u;
        m.retained_defense_action=retained;
        m.ball_fraction=MatchBallFraction{0,0};
        auto& s=m.session;
        s.phase=FieldSessionPhase::keeper_area_attack_continuation;
        s.lifecycle=ClassicMatchLifecycleContext{};
        s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
        s.action=ActionContext{0,1,0,12,0,0,0,4};
        s.recovery=RecoveryContext{2,1,0,1,0,0};
        s.control=ControlContext{10,0,4,0,0,0,0};
        s.scheduling=SchedulingContext{};
        s.experience=ExperienceState{};
        s.score=MatchScoreContext{0,1,4};
        s.keeper_area=KeeperAreaContext{255};
        s.area_defense=KeeperAreaDefenseContext{};
        s.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,80};
        s.special_move_context=SpecialMoveSessionContext{};
        s.special_move_context->story_stage2b=std::uint8_t{3};
        s.area_sequence_result=0;
        s.current.clock={137,0,0,0,0};
        auto& f=s.current.field;
        f.side=11;f.ball_owner=13;f.ball_x=68;f.ball_y=132;f.ball_cell=field_cell_at(68,132);
        f.random_first=20;f.random_second=31;f.selected_defenders=0;
        for(auto& p:f.roster)p={2,0,300};
        for(auto& p:f.motion){p.x=100u<<8;p.y=120u<<8;p.status=0;}
        m.last_sequence=2054;
        project_field_random_memory(f,m.random_memory);
        direct_codecs_into(out_m,m);
    };

    mc_ptr->data=c;const auto& mc=*mc_ptr;
    // 1. Valid unopposed retained 043D <= 6 advances 93 -> 45 through $9095 contact prelude.
    {
        base_home(*cur_ptr,std::uint8_t{6});const auto& m=*cur_ptr;
        step_into(*step_ptr,m,{MatchInputKind::presentation_complete,m.last_sequence+1,0,0},mc);const auto& out=*step_ptr;
        require(!out.unsupported && out.state.session.phase==FieldSessionPhase::shot_approach_ready &&
            out.state.session.current.clock.remaining==135 && out.state.session.current.field.elapsed==2 &&
            out.state.session.current.field.motion[field_motion_index(13)].status==7 &&
            out.state.session.current.field.ball_cell==209,
            out.diagnostic.empty()?"Unopposed home area continuation rejected valid 043D==6":out.diagnostic.c_str());
    }
    {
        base_away(*cur_ptr,std::uint8_t{6});const auto& m=*cur_ptr;
        step_into(*step_ptr,m,{MatchInputKind::presentation_complete,m.last_sequence+1,0,0},mc);const auto& out=*step_ptr;
        require(!out.unsupported && out.state.session.phase==FieldSessionPhase::shot_approach_ready &&
            out.state.session.current.clock.remaining==135 && out.state.session.current.field.elapsed==2 &&
            out.state.session.current.field.motion[field_motion_index(2)].status==7,
            out.diagnostic.empty()?"Unopposed away area continuation rejected valid 043D==6":out.diagnostic.c_str());
    }
    // 1b. Lifecycle unopposed retained $043D in {7, 8, 9} advances 93 -> 45 using exact 1A:8410 overflow tables.
    for(const auto action:{std::uint8_t{7},std::uint8_t{8},std::uint8_t{9}}) {
        const auto expected_elapsed=static_cast<std::uint8_t>(action-5u);
        const auto expected_status=static_cast<std::uint8_t>(action+1u);
        const auto expected_clock=static_cast<std::uint8_t>(137u-expected_elapsed);
        {
            base_home(*cur_ptr,action);const auto& m=*cur_ptr;
            step_into(*step_ptr,m,{MatchInputKind::presentation_complete,m.last_sequence+1,0,0},mc);const auto& out=*step_ptr;
            require(!out.unsupported && out.state.session.phase==FieldSessionPhase::shot_approach_ready &&
                out.state.session.current.clock.remaining==expected_clock &&
                out.state.session.current.field.elapsed==expected_elapsed &&
                out.state.session.current.field.motion[field_motion_index(13)].status==expected_status &&
                out.state.session.current.field.ball_cell==209,
                out.diagnostic.empty()?"Unopposed home area continuation rejected valid 043D in 7..9":out.diagnostic.c_str());
        }
        {
            base_away(*cur_ptr,action);const auto& m=*cur_ptr;
            step_into(*step_ptr,m,{MatchInputKind::presentation_complete,m.last_sequence+1,0,0},mc);const auto& out=*step_ptr;
            require(!out.unsupported && out.state.session.phase==FieldSessionPhase::shot_approach_ready &&
                out.state.session.current.clock.remaining==expected_clock &&
                out.state.session.current.field.elapsed==expected_elapsed &&
                out.state.session.current.field.motion[field_motion_index(2)].status==expected_status,
                out.diagnostic.empty()?"Unopposed away area continuation rejected valid 043D in 7..9":out.diagnostic.c_str());
        }
    }
    // 2. Out-of-range 043D == 10 (> 9) or unknown 043D rejects atomically with defense_action_state (never substitutes 0..9).
    for(const auto invalid_43d:{std::optional<std::uint8_t>{std::uint8_t{10}},std::optional<std::uint8_t>{}}) {
        for(const bool is_away:{false,true}) {
            if(is_away)base_away(*cur_ptr,invalid_43d);else base_home(*cur_ptr,invalid_43d);
            const auto& m=*cur_ptr;
            const auto before=saved(m);
            step_into(*step_ptr,m,{MatchInputKind::presentation_complete,m.last_sequence+1,0,0},mc);const auto& out=*step_ptr;
            require(out.unsupported==UnsupportedCapability::defense_action_state &&
                saved(out.state)==before && out.events.empty(),
                "Unopposed area continuation did not reject unverified/missing 043D atomically with defense_action_state");
        }
    }
}
void keeper_area_recovered_owner_routes_inside_and_outside_goal_area() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
    c.movement=FieldPhaseContent{};
    c.movement->profiles.speeds.resize(1);
    c.movement->geometry.direction_thresholds.fill(65535);
    auto mc_ptr=std::make_unique<MatchContent>();mc_ptr->data=c;const auto& mc=*mc_ptr;
    auto alt_mc_ptr=std::make_unique<MatchContent>();
    auto m_ptr=std::make_unique<MatchRuntimeState>();
    auto m94_ptr=std::make_unique<MatchRuntimeState>();
    auto s95_ptr=std::make_unique<MatchRuntimeState>();
    auto step_ptr=std::make_unique<MatchStepResult>();

    const auto make_94=[&](MatchRuntimeState& out_m,MatchTimingMode mode,std::uint8_t ball_x,std::uint8_t ball_y,std::uint8_t owner_id,std::uint8_t game_mode) {
        *m_ptr=MatchRuntimeState{};auto& m=*m_ptr;
        m.mode=mode;
        m.demo_rng=mode==MatchTimingMode::provisional_demo?1565946979u:0u;
        m.random_values_known=mode==MatchTimingMode::original_backed;
        m.retained_defense_action=std::uint8_t{4};
        auto& s=m.session;
        s.phase=FieldSessionPhase::keeper_area_recovery_ready;
        s.lifecycle=ClassicMatchLifecycleContext{};
        s.lifecycle->period27=std::uint8_t{0};
        s.lifecycle->opening44f=std::uint8_t{0};
        s.lifecycle->opponent2b=std::uint8_t{3};
        const std::uint8_t side=owner_id<11?std::uint8_t{0}:std::uint8_t{11};
        const std::uint8_t def_id=side==0?std::uint8_t{18}:std::uint8_t{2};
        const std::uint8_t route=((ball_x<80?std::uint8_t{0}:std::uint8_t{11})==side)?std::uint8_t{2}:std::uint8_t{1};
        s.action=ActionContext{6,route,1,12,0,0,0,6};
        s.recovery=RecoveryContext{def_id,0,0,1,game_mode,0};
        s.control=ControlContext{10,0,4,128,0,0,0};
        s.scheduling=SchedulingContext{};
        s.scheduling->selected_ids={def_id,0,0,0,0};
        s.experience=ExperienceState{};
        s.score=MatchScoreContext{0,1,4};
        s.keeper_area=KeeperAreaContext{255};
        s.area_defense=KeeperAreaDefenseContext{{4,255,255,255},{0,0,0,0},0,0};
        s.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,80};
        s.area_contact=AreaContactContext{0,4,0,0,10,50,5,1,120,2,false};
        s.area_defender_cursor=0;
        s.area_sequence_result=2;
        s.current.clock={120,0,0,0,0};
        auto& f=s.current.field;
        f.side=side;
        f.ball_owner=owner_id;
        f.ball_x=ball_x;f.ball_y=ball_y;f.ball_cell=field_cell_at(ball_x,ball_y);
        f.selected_defenders=1;
        f.random_first=std::uint8_t{0};f.random_second=std::uint8_t{128};
        for(auto& p:f.roster)p={2,0,300};
        for(auto& p:f.motion)p={static_cast<std::uint16_t>(unsigned(ball_x)<<8),static_cast<std::uint16_t>(unsigned(ball_y)<<8),0};
        m.last_sequence=2119;
        project_field_random_memory(f,m.random_memory);
        direct_codecs_into(out_m,m);
    };

    // 1. Inside goal area (94 -> 95 -> keeper_area_prepared, mirroring v6-r15 step 2119..2120).
    for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed}) {
        make_94(*m94_ptr,mode,48,128,1,0);const auto& m94=*m94_ptr;
        *alt_mc_ptr=mc;
        if(mode==MatchTimingMode::original_backed) {
            alt_mc_ptr->field_encounter_observation=FieldEncounterObservation{};
            alt_mc_ptr->field_encounter_observation->random_values=std::array<std::uint8_t,2>{0,128};
        }
        step_into(*step_ptr,m94,client_input(m94,0,0),*alt_mc_ptr);const auto& s95=*step_ptr;
        require(!s95.unsupported && s95.state.session.phase==FieldSessionPhase::keeper_area_recovered_owner &&
            !s95.state.session.action->action && !s95.state.session.action->menu_route &&
            in_field_goal_area(s95.state.session.current.field.ball_x,s95.state.session.current.field.ball_y) &&
            s95.events.size()==1 && s95.events[0].presentation.kind==ControlPresentationKind::script &&
            s95.events[0].presentation.id==44,
            s95.diagnostic.empty()?"94->95 inside goal area failed":s95.diagnostic.c_str());
        *s95_ptr=std::move(step_ptr->state);const auto& s95_s=*s95_ptr;

        const auto before_bad=saved(s95_s);
        step_into(*step_ptr,s95_s,{MatchInputKind::presentation_complete,s95_s.last_sequence+1,0,0},mc);const auto& bad_kind=*step_ptr;
        require(bad_kind.unsupported==UnsupportedCapability::action && saved(bad_kind.state)==before_bad &&
            bad_kind.events.empty(),"Phase 95 inside goal area must reject presentation_complete atomically");

        step_into(*step_ptr,s95_s,client_input(s95_s,0,0),mc);const auto& s65=*step_ptr;
        require(!s65.unsupported && s65.state.session.phase==FieldSessionPhase::keeper_area_prepared &&
            s65.state.session.action && s65.state.session.keeper_area &&
            s65.state.session.action->menu_route==(s65.state.session.current.field.side==0?std::uint8_t{2}:std::uint8_t{1}),
            s65.diagnostic.empty()?"95->65 inside goal area failed":s65.diagnostic.c_str());
    }
    // Original-backed inside goal area with uninitialized ball_variant and unknown RNG must reject atomically.
    {
        make_94(*m94_ptr,MatchTimingMode::original_backed,48,128,1,0);auto& m95=*m94_ptr;
        dk_area_rec_into(m95.session,m95.session,c.field_players,*c.movement);
        m95.session.recovery->ball_variant=0;
        m95.random_values_known=false;
        const auto before=saved(m95);
        step_into(*step_ptr,m95,client_input(m95,0,0),mc);const auto& rejected=*step_ptr;
        require(rejected.unsupported==UnsupportedCapability::random_state &&
            saved(rejected.state)==before && rejected.events.empty(),
            "Original phase 95 inside goal area with ball_variant==0 must reject unknown RNG atomically");
    }

    // 2. Outside goal area (94 -> 95 -> control_ready, preserving lifecycle $0601 selection).
    for(const std::uint8_t owner_id:{std::uint8_t{4},std::uint8_t{14}}) {
        for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed}) {
            const std::uint8_t start_x=owner_id<11?std::uint8_t{76}:std::uint8_t{180};
            make_94(*m94_ptr,mode,start_x,128,owner_id,0);const auto& m94=*m94_ptr;
            *alt_mc_ptr=mc;
            alt_mc_ptr->field_encounter_observation=FieldEncounterObservation{};
            alt_mc_ptr->field_encounter_observation->random_values=std::array<std::uint8_t,2>{
                static_cast<std::uint8_t>(owner_id<11?0u:128u),
                static_cast<std::uint8_t>(owner_id<11?3u:0x83u)};
            step_into(*step_ptr,m94,client_input(m94,0,0),*alt_mc_ptr);const auto& s95=*step_ptr;
            require(!s95.unsupported && s95.state.session.phase==FieldSessionPhase::keeper_area_recovered_owner &&
                !in_field_goal_area(s95.state.session.current.field.ball_x,s95.state.session.current.field.ball_y),
                s95.diagnostic.empty()?"94->95 outside goal area setup failed":s95.diagnostic.c_str());
            *s95_ptr=std::move(step_ptr->state);const auto& s95_s=*s95_ptr;

            if(mode==MatchTimingMode::original_backed) {
                const auto before=saved(s95_s);
                step_into(*step_ptr,s95_s,client_input(s95_s,0,0),mc);const auto& missing_pres=*step_ptr;
                require(missing_pres.unsupported==UnsupportedCapability::presentation &&
                    saved(missing_pres.state)==before && missing_pres.events.empty(),
                    "Original phase 95 outside goal area must reject missing presentation atomically");
            }

            *alt_mc_ptr=mc;
            const auto side=s95_s.session.current.field.side;
            if(mode==MatchTimingMode::original_backed) {
                alt_mc_ptr->field_encounter_observation=FieldEncounterObservation{};
                alt_mc_ptr->field_encounter_observation->presentation=FieldEncounterPresentation{
                    static_cast<std::uint8_t>(side?0:64),0,std::uint8_t{1}};
            }
            step_into(*step_ptr,s95_s,client_input(s95_s,0,0),*alt_mc_ptr);const auto& sc=*step_ptr;
            require(!sc.unsupported && sc.state.session.phase==FieldSessionPhase::control_ready &&
                sc.state.session.control->facing==(side?0:64) &&
                sc.state.session.scheduling->selected_ids[0]==(side?std::uint8_t{2}:std::uint8_t{18}) &&
                !sc.events.empty(),
                sc.diagnostic.empty()?"95->control_ready outside goal area failed":sc.diagnostic.c_str());
        }
    }

    // 3. Story gate (game_mode == 4, side == 0, non-keeper, carrier_x >= 128) routes 95 -> story_transition.
    {
        make_94(*m94_ptr,MatchTimingMode::provisional_demo,76,128,4,4);auto& m95=*m94_ptr;
        dk_area_rec_into(m95.session,m95.session,c.field_players,*c.movement);
        auto& f=m95.session.current.field;
        f.ball_x=140;f.ball_y=128;f.ball_cell=field_cell_at(140,128);
        f.motion[field_motion_index(f.ball_owner)].x=static_cast<std::uint16_t>(140u<<8);
        m95.retained_defense_action.reset();
        step_into(*step_ptr,m95,client_input(m95,0,0),mc);const auto& st=*step_ptr;
        require(!st.unsupported && st.state.session.phase==FieldSessionPhase::story_transition,
            st.diagnostic.empty()?"95->story_transition failed":st.diagnostic.c_str());
    }
}
void control_added_time_resumes_to_field_round_pending_under_lifecycle() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
    c.world_step=WorldStepContent{};
    c.world_step->stamina_curve.fill(std::uint16_t{300});
    c.world_step->chase_speeds.fill(std::uint8_t{1});
    auto mc_ptr=std::make_unique<MatchContent>();mc_ptr->data=c;const auto& mc=*mc_ptr;
    auto bad_c_ptr=std::make_unique<MatchContent>();
    auto alt_data_ptr=std::make_unique<ShotContent>();
    auto m_ptr=std::make_unique<MatchRuntimeState>();
    auto m10_ptr=std::make_unique<MatchRuntimeState>();
    auto s14_ptr=std::make_unique<MatchRuntimeState>();
    auto strict_ptr=std::make_unique<MatchRuntimeState>();
    auto step_ptr=std::make_unique<MatchStepResult>();

    const auto make_10=[&](MatchRuntimeState& out_m) {
        *m_ptr=MatchRuntimeState{};auto& m=*m_ptr;
        m.mode=MatchTimingMode::provisional_demo;
        m.demo_rng=1565946979u;
        m.retained_defense_action=std::uint8_t{4};
        auto& s=m.session;
        s.phase=FieldSessionPhase::control_clock_pending;
        s.lifecycle=ClassicMatchLifecycleContext{};
        s.lifecycle->period27=std::uint8_t{0};
        s.lifecycle->opening44f=std::uint8_t{0};
        s.lifecycle->opponent2b=std::uint8_t{3};
        s.action=ActionContext{0,0,0,0,0,0,0,0};
        s.recovery=RecoveryContext{18,0,0,1,0,0};
        s.control=ControlContext{10,64,4,0,0,2,0};
        s.scheduling=SchedulingContext{};
        s.experience=ExperienceState{};
        s.score=MatchScoreContext{0,1,4};
        s.current.clock={1,5,128,128,128};
        auto& f=s.current.field;
        f.side=0;f.ball_owner=4;f.ball_x=120;f.ball_y=128;f.ball_cell=field_cell_at(120,128);
        for(auto& p:f.roster)p={2,0,300};
        for(auto& p:f.motion)p={static_cast<std::uint16_t>(120u<<8),static_cast<std::uint16_t>(128u<<8),0};
        m.last_sequence=100;
        project_field_random_memory(f,m.random_memory);
        direct_codecs_into(out_m,m);
    };

    make_10(*m10_ptr);const auto& m10=*m10_ptr;
    step_into(*step_ptr,m10,client_input(m10,0,0),mc);const auto& s14=*step_ptr;
    require(!s14.unsupported && s14.state.session.phase==FieldSessionPhase::control_added_time &&
        s14.state.session.current.clock.remaining==0 &&
        s14.state.session.current.field.elapsed==1,
        s14.diagnostic.empty()?"10->14 control_added_time entry failed":s14.diagnostic.c_str());
    *s14_ptr=std::move(step_ptr->state);const auto& s14_s=*s14_ptr;

    // Atomic rejections on phase 14 (missing world_step, malformed ack, or original_backed mode).
    {
        *alt_data_ptr=c;alt_data_ptr->world_step.reset();
        *bad_c_ptr=MatchContent{};bad_c_ptr->data=*alt_data_ptr;
        direct_runtime_rejects_atomically(s14_s,client_input(s14_s,0,0),*bad_c_ptr);
        direct_runtime_rejects_atomically(s14_s,{MatchInputKind::presentation_complete,s14_s.last_sequence+1,1,0},mc);
        *strict_ptr=s14_s;strict_ptr->mode=MatchTimingMode::original_backed;strict_ptr->demo_rng=0;
        direct_runtime_rejects_atomically(*strict_ptr,client_input(*strict_ptr,0,0),mc);
    }

    step_into(*step_ptr,s14_s,client_input(s14_s,0,0),mc);const auto& s13=*step_ptr;
    require(!s13.unsupported && s13.state.session.phase==FieldSessionPhase::field_round_pending &&
        s13.state.session.current.clock.script_flags==128 &&
        s13.state.session.current.clock.ball_mode==128 &&
        s13.state.session.scheduling->field_cycle==1 &&
        s13.state.retained_defense_action==std::uint8_t{4} &&
        !s13.events.empty(),
        s13.diagnostic.empty()?"14->13 resume_control_added_time via tick failed":s13.diagnostic.c_str());

    step_into(*step_ptr,s14_s,{MatchInputKind::presentation_complete,s14_s.last_sequence+1,0,0},mc);const auto& s13_ack=*step_ptr;
    require(!s13_ack.unsupported && s13_ack.state.session.phase==FieldSessionPhase::field_round_pending,
        s13_ack.diagnostic.empty()?"14->13 via presentation_complete failed":s13_ack.diagnostic.c_str());
}
void boundary_restart_delivery_ready_consumes_retained_062b_and_fractions() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
    c.movement=FieldPhaseContent{};
    c.movement->profiles.speeds.resize(1);
    c.movement->geometry.direction_thresholds.fill(65535);
    c.control_movement=ControlMovementContent{};
    c.control_movement->carrier_speeds.fill(256);
    auto velocity_ptr=std::make_unique<BallVelocityContent>();velocity_ptr->quarter_wave.fill(256);
    auto mc_ptr=std::make_unique<MatchContent>();mc_ptr->data=c;mc_ptr->ball_velocity=*velocity_ptr;auto& mc=*mc_ptr;
    auto m_ptr=std::make_unique<MatchRuntimeState>();
    auto cur_ptr=std::make_unique<MatchRuntimeState>();
    auto step_ptr=std::make_unique<MatchStepResult>();

    const auto make_546=[&](MatchRuntimeState& out_m,MatchTimingMode mode,BoundaryRestartCaller caller,
                            std::optional<MatchBallFraction> fraction,
                            std::optional<std::uint8_t> retained62b) {
        *m_ptr=MatchRuntimeState{};auto& m=*m_ptr;
        m.mode=mode;
        m.demo_rng=mode==MatchTimingMode::provisional_demo?1565946979u:0u;
        m.ball_fraction=fraction;
        m.retained_defense_action=std::uint8_t{4};
        auto& s=m.session;
        s.phase=FieldSessionPhase::restart_delivery_ready;
        s.lifecycle=ClassicMatchLifecycleContext{};
        s.lifecycle->period27=std::uint8_t{1};
        s.lifecycle->opening44f=std::uint8_t{0};
        s.lifecycle->opponent2b=std::uint8_t{3};
        s.physical_ball_distance62b=retained62b;
        s.action=ActionContext{static_cast<std::uint8_t>(caller==BoundaryRestartCaller::goal_kick?1u:0u),
            0,static_cast<std::uint8_t>(caller==BoundaryRestartCaller::throw_in?239u:0u),12,0,0,0,7};
        s.recovery=RecoveryContext{15,0,0,2,0,0};
        s.control=ControlContext{10,64,4,0,0,0,0};
        s.scheduling=SchedulingContext{};
        s.experience=ExperienceState{};
        s.score=MatchScoreContext{0,1,4};
        s.current.clock={93,3,0,0,0};
        s.boundary_restart=BoundaryRestartContext{};
        s.boundary_restart->caller=caller;
        if(caller==BoundaryRestartCaller::throw_in) {
            s.boundary_restart->raw626=std::uint8_t{0};
            s.boundary_restart->depth627=std::uint8_t{1};
            s.boundary_restart->cursor624=move_boundary_throw_target(239,0,1,true,0).cell;
            s.boundary_restart->recipient5fc=std::uint8_t{4};
            s.area_ai_target=PhaseSessionState::AreaAiTarget{4,*s.boundary_restart->cursor624,0};
        } else {
            s.boundary_restart->cursor624=std::uint8_t{4};
            s.area_ai_target=PhaseSessionState::AreaAiTarget{4,132,0};
        }
        auto& f=s.current.field;
        f.side=0;
        f.ball_owner=caller==BoundaryRestartCaller::throw_in?std::uint8_t{7}:std::uint8_t{0};
        f.ball_x=caller==BoundaryRestartCaller::throw_in?std::uint8_t{204}:std::uint8_t{60};
        f.ball_y=caller==BoundaryRestartCaller::throw_in?std::uint8_t{180}:std::uint8_t{128};
        f.ball_cell=caller==BoundaryRestartCaller::throw_in?std::uint8_t{255}:field_cell_at(60,128);
        f.elapsed=static_cast<std::uint8_t>(caller==BoundaryRestartCaller::throw_in?10u:12u);
        for(auto& p:f.roster)p={2,0,300};
        for(auto& p:f.motion)p={static_cast<std::uint16_t>(142u<<8),static_cast<std::uint16_t>(128u<<8),0};
        m.last_sequence=3072;
        project_field_random_memory(f,m.random_memory);
        direct_codecs_into(out_m,m);
    };

    // 1. Provisional lifecycle throw_in and goal_kick at phase 546 consume retained physical $062B
    //    and retain outer ball_fraction (or stationary zero fractions when no prior trajectory is active).
    for(const auto caller:{BoundaryRestartCaller::throw_in,BoundaryRestartCaller::goal_kick}) {
        for(const auto& frac:{std::optional<MatchBallFraction>{MatchBallFraction{17,211}},
                              std::optional<MatchBallFraction>{}}) {
            make_546(*cur_ptr,MatchTimingMode::provisional_demo,caller,frac,std::uint8_t{11});const auto& m=*cur_ptr;
            step_into(*step_ptr,m,client_input(m,0,0),mc);const auto& out=*step_ptr;
            require(!out.unsupported && out.state.session.phase==FieldSessionPhase::restart_flight_ready &&
                out.state.session.shot_flight && out.state.session.shot_flight->distance==11 &&
                out.state.session.ball_trajectory &&
                (out.state.session.ball_trajectory->x&255u)==(frac?frac->x:0u) &&
                (out.state.session.ball_trajectory->y&255u)==(frac?frac->y:0u) &&
                out.state.ball_fraction &&
                out.state.ball_fraction->x==(frac?frac->x:0u) &&
                out.state.ball_fraction->y==(frac?frac->y:0u),
                out.diagnostic.empty()?"Phase 546 restart delivery failed":out.diagnostic.c_str());
        }
        // Missing physical $062B rejects atomically (never fabricates $062B).
        make_546(*cur_ptr,MatchTimingMode::provisional_demo,caller,MatchBallFraction{0,0},std::nullopt);
        direct_runtime_rejects_atomically(*cur_ptr,client_input(*cur_ptr,0,0),mc);
        // Strict original_backed still rejects without explicit boundary_restart_observation.
        make_546(*cur_ptr,MatchTimingMode::original_backed,caller,MatchBallFraction{17,211},std::uint8_t{11});
        direct_runtime_rejects_atomically(*cur_ptr,client_input(*cur_ptr,0,0),mc);
    }

    // 2. Lifecycle control_ready and field_round_pending preserve ball_fraction across ordinary rounds.
    {
        make_546(*cur_ptr,MatchTimingMode::provisional_demo,BoundaryRestartCaller::throw_in,
                 MatchBallFraction{17,211},std::uint8_t{11});
        auto& mctrl=*cur_ptr;
        mctrl.session.phase=FieldSessionPhase::control_ready;
        mctrl.session.boundary_restart.reset();
        mctrl.session.area_ai_target.reset();
        mctrl.session.physical_ball_distance62b=std::uint8_t{11};
        mctrl.session.control->decision_timer=0;
        auto& f=mctrl.session.current.field;
        f.ball_owner=7;f.ball_x=204;f.ball_y=174;f.ball_cell=field_cell_at(204,174);
        f.motion[field_motion_index(7)].x=static_cast<std::uint16_t>((204u<<8)|17u);
        f.motion[field_motion_index(7)].y=static_cast<std::uint16_t>((174u<<8)|211u);
        step_into(*step_ptr,mctrl,client_input(mctrl,4,0),mc);const auto& ticked=*step_ptr;
        require(!ticked.unsupported && ticked.state.session.phase==FieldSessionPhase::control_clock_pending &&
            ticked.state.ball_fraction && ticked.state.ball_fraction->x==17 &&
            ticked.state.ball_fraction->y==211,
            ticked.diagnostic.empty()?"Control polling dropped lifecycle ball_fraction":ticked.diagnostic.c_str());

        *cur_ptr=std::move(step_ptr->state);auto& mround=*cur_ptr;
        mround.session.phase=FieldSessionPhase::field_round_pending;
        mround.session.current.field.selected_defenders=1;
        mround.session.scheduling->selected_ids={18,0,0,0,0};
        mc.data->world_step=WorldStepContent{};
        mc.data->world_step->stamina_curve.fill(std::uint16_t{300});
        mc.data->world_step->chase_speeds.fill(std::uint8_t{1});
        step_into(*step_ptr,mround,client_input(mround,0,0),mc);const auto& rounded=*step_ptr;
        require(!rounded.unsupported && rounded.state.ball_fraction &&
            rounded.state.ball_fraction->x==17 && rounded.state.ball_fraction->y==211,
            rounded.diagnostic.empty()?"Field round dropped lifecycle ball_fraction":rounded.diagnostic.c_str());
    }
}
void lifecycle_retains_physical_043d_across_control_and_keeper_event() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
    c.movement=FieldPhaseContent{};
    c.movement->profiles.speeds.resize(1);
    c.movement->geometry.direction_thresholds.fill(65535);
    c.control_movement=ControlMovementContent{};
    c.control_movement->carrier_speeds.fill(1);
    c.world_step=WorldStepContent{};
    c.world_step->stamina_curve.fill(std::uint16_t{300});
    c.world_step->chase_speeds.fill(std::uint8_t{1});
    c.first_match_lineup=std::array<std::uint8_t,11>{};
    c.first_match_lineup->fill(1);
    auto ai=std::make_shared<AiKeeperContent>();
    ai->team_id=3;
    c.ai_keeper_choice=ai;
    auto kickoff=std::make_shared<RuntimeKickoffContent>();
    kickoff->formation.on_ball.fill(87);
    kickoff->formation.off_ball.fill(13);
    kickoff->receivers={5,6,7,9,10};
    c.kickoff=kickoff;
    auto progression=std::make_shared<ClassicProgressionContent>();
    for(unsigned i=0;i<64;++i)progression->levels.thresholds[i]=static_cast<std::uint16_t>(i*100u);
    for(auto& row:progression->xp_remaps.source_slots)
        for(unsigned i=0;i<10;++i)row[i]=static_cast<std::uint8_t>(i);
    c.classic_progression=progression;

    auto mc_ptr=std::make_unique<MatchContent>();
    auto alt_mc_ptr=std::make_unique<MatchContent>();
    auto cur_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto step_ptr=std::make_unique<MatchStepResult>();

    // 1. Fresh Classic creation initializes retained physical $043D = 0; legacy creation keeps nullopt.
    {
        *mc_ptr=MatchContent{};mc_ptr->data=c;const auto& mc=*mc_ptr;
        dk_create_first_into(*step_ptr,3,mc);const auto& created=*step_ptr;
        require(!created.unsupported && created.state.retained_defense_action==std::uint8_t{0},
            created.diagnostic.empty()?"Fresh Classic kickoff did not initialize physical 043D":created.diagnostic.c_str());
        direct_codecs_into(*scratch_ptr,created.state);

        *alt_mc_ptr=mc;alt_mc_ptr->data->classic_progression.reset();
        dk_create_first_into(*step_ptr,3,*alt_mc_ptr);const auto& legacy=*step_ptr;
        require(!legacy.unsupported && !legacy.state.retained_defense_action,
            "Non-lifecycle kickoff unexpectedly fabricated physical 043D");
    }

    // 2. control_ready preserves physical $043D when lifecycle is active (even with selected_defenders > 0),
    //    while preserving strict legacy reset when lifecycle is absent.
    {
        *mc_ptr=MatchContent{};mc_ptr->data=c;const auto& mc=*mc_ptr;
        dk_create_first_into(*step_ptr,3,mc);*cur_ptr=std::move(step_ptr->state);auto& base=*cur_ptr;
        base.session.phase=FieldSessionPhase::control_ready;
        base.session.lifecycle->stage=ClassicMatchLifecycleStage::timed_match;
        base.session.lifecycle->opening44f=std::uint8_t{0};
        base.session.control->decision_timer=0;
        base.session.control->controlled_player=7;
        base.session.current.field.side=0;
        base.session.current.field.ball_owner=7;
        base.session.current.field.ball_x=140;
        base.session.current.field.ball_y=128;
        base.session.current.field.ball_cell=field_cell_at(140,128);
        base.session.current.field.motion[field_motion_index(7)].x=140u<<8;
        base.session.current.field.motion[field_motion_index(7)].y=128u<<8;
        base.session.current.field.selected_defenders=1;
        base.session.scheduling->selected_ids={18,0,0,0,0};
        base.retained_defense_action=std::uint8_t{8};
        direct_codecs_into(base,base);

        step_into(*step_ptr,base,client_input(base,4,0),mc);const auto& ticked=*step_ptr;
        require(!ticked.unsupported && ticked.state.session.phase==FieldSessionPhase::control_clock_pending &&
            ticked.state.retained_defense_action==std::uint8_t{8},
            ticked.diagnostic.empty()?"Lifecycle control_ready dropped retained physical 043D":ticked.diagnostic.c_str());

        base.session.phase=FieldSessionPhase::action_menu_pending;
        *alt_mc_ptr=mc;
        alt_mc_ptr->data->field_encounter_flow.reset();
        alt_mc_ptr->data->ai_field_choice.reset();
        step_into(*step_ptr,base,client_input(base,0,0),*alt_mc_ptr);const auto& life_menu=*step_ptr;
        require(!life_menu.unsupported && life_menu.state.session.phase==FieldSessionPhase::human_action_menu &&
            life_menu.state.retained_defense_action==std::uint8_t{8},
            life_menu.diagnostic.empty()?"Lifecycle action_menu_pending dropped retained physical 043D":life_menu.diagnostic.c_str());

        base.session.lifecycle.reset();
        base.session.campaign.reset();
        base.session.human_defense_choices.reset();
        base.session.physical_ball_distance62b.reset();
        base.retained_defense_action=std::uint8_t{2};
        step_into(*step_ptr,base,client_input(base,0,0),*alt_mc_ptr);const auto& legacy_ticked=*step_ptr;
        require(!legacy_ticked.unsupported && legacy_ticked.state.session.phase==FieldSessionPhase::human_action_menu &&
            !legacy_ticked.state.retained_defense_action,
            legacy_ticked.diagnostic.empty()?"Legacy action_menu_pending did not keep prior 043D reset policy":legacy_ticked.diagnostic.c_str());
    }

    // 3. keeper_event_field_pending -> enter_keeper_event_area preserves retained $043D when keeper_menu_action is absent,
    //    and unopposed action=5 menu_route=1 later succeeds at phase 93 instead of throwing defense_action_state.
    {
        c.contact=ContactPreludeContent{};
        c.contact->field_elapsed.fill(1);
        c.contact->defender_status.fill(4);
        c.contact->keeper_elapsed.fill(1);
        c.initial_area_actions=InitialAreaActionContent{};
        c.initial_area_actions->empty_elapsed={8,9,10,0,0,0};

        *cur_ptr=MatchRuntimeState{};auto& m=*cur_ptr;
        m.mode=MatchTimingMode::provisional_demo;m.demo_rng=1565946979u;
        m.retained_defense_action=std::uint8_t{4};
        m.ball_fraction=MatchBallFraction{0,0};
        auto& s=m.session;
        s.phase=FieldSessionPhase::keeper_event_field_pending;
        s.lifecycle=ClassicMatchLifecycleContext{};
        s.lifecycle->period27=std::uint8_t{1};
        s.lifecycle->opening44f=std::uint8_t{0};
        s.lifecycle->opponent2b=std::uint8_t{3};
        s.action=ActionContext{5,1,0,12,0,0,0,4};
        s.recovery=RecoveryContext{4,0,0,1,0,0};
        s.control=ControlContext{10,0,8,0,0,0,0};
        s.scheduling=SchedulingContext{};
        s.experience=ExperienceState{};
        s.score=MatchScoreContext{3,1,4};
        s.keeper_area=KeeperAreaContext{255};
        s.clearance_race=ClearanceRaceContext{0,15,4};
        s.current.clock={13,0,128,0,0};
        auto& f=s.current.field;
        f.side=11;f.ball_owner=15;f.ball_x=52;f.ball_y=132;f.ball_cell=field_cell_at(52,132);
        f.random_first=20;f.random_second=31;
        for(auto& p:f.roster)p={2,0,300};
        for(auto& p:f.motion){p.x=100u<<8;p.y=120u<<8;p.status=0;}
        m.last_sequence=4690;
        project_field_random_memory(f,m.random_memory);
        direct_codecs_into(m,m);

        *mc_ptr=MatchContent{};mc_ptr->data=c;const auto& mc=*mc_ptr;
        step_into(*step_ptr,m,client_input(m,0,0,true),mc);const auto& entered=*step_ptr;
        require(!entered.unsupported && entered.state.session.phase==FieldSessionPhase::keeper_area_prepared &&
            entered.state.session.action->menu_route==1 &&
            entered.state.retained_defense_action==std::uint8_t{4},
            entered.diagnostic.empty()?"keeper_event_field_pending wiped retained physical 043D":entered.diagnostic.c_str());
        direct_codecs_into(*cur_ptr,entered.state);

        // Verify the preserved retained_defense_action carries through to phase 93 -> 45 cleanly.
        auto& cont=*cur_ptr;
        cont.session.phase=FieldSessionPhase::keeper_area_attack_continuation;
        cont.session.recovery->attack_subtype=0;
        cont.session.area_defense=KeeperAreaDefenseContext{};
        cont.session.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,80};
        cont.session.special_move_context=SpecialMoveSessionContext{};
        cont.session.special_move_context->story_stage2b=std::uint8_t{3};
        cont.session.area_sequence_result=0;
        cont.session.clearance_race.reset();
        direct_codecs_into(cont,cont);
        step_into(*step_ptr,cont,{MatchInputKind::presentation_complete,cont.last_sequence+1,0,0},mc);const auto& ack93=*step_ptr;
        require(!ack93.unsupported && ack93.state.session.phase==FieldSessionPhase::keeper_event_pending &&
            ack93.state.retained_defense_action==std::uint8_t{4},
            ack93.diagnostic.empty()?"Retained 043D did not carry cleanly through phase 93":ack93.diagnostic.c_str());
    }
}
void loose_shot_defended_arrival_enters_flight_contact_494() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
    c.movement=FieldPhaseContent{};
    c.movement->profiles.speeds.resize(1);
    c.movement->geometry.direction_thresholds.fill(65535);
    c.control_movement=ControlMovementContent{};
    c.control_movement->carrier_speeds.fill(1);
    c.world_step=WorldStepContent{};
    c.world_step->stamina_curve.fill(std::uint16_t{300});
    c.world_step->chase_speeds.fill(std::uint8_t{1});
    c.first_match_lineup=std::array<std::uint8_t,11>{};
    c.first_match_lineup->fill(1);
    auto ai=std::make_shared<AiKeeperContent>();
    ai->team_id=3;
    c.ai_keeper_choice=ai;
    auto kickoff=std::make_shared<RuntimeKickoffContent>();
    kickoff->formation.on_ball.fill(87);
    kickoff->formation.off_ball.fill(13);
    kickoff->receivers={5,6,7,9,10};
    c.kickoff=kickoff;
    auto progression=std::make_shared<ClassicProgressionContent>();
    for(unsigned i=0;i<64;++i)progression->levels.thresholds[i]=static_cast<std::uint16_t>(i*100u);
    for(auto& row:progression->xp_remaps.source_slots)
        for(unsigned i=0;i<10;++i)row[i]=static_cast<std::uint8_t>(i);
    c.classic_progression=progression;
    c.contact=ContactPreludeContent{};
    c.contact->field_elapsed.fill(1);
    c.contact->defender_status.fill(4);
    c.contact->keeper_elapsed.fill(1);
    c.defense.moves[0]={{0,0,23,1}};
    c.flight=FlightContactContent{};
    c.flight->defense_actions={0,2};
    c.flight->eligibility={0,0};

    auto init_mc_ptr=std::make_unique<MatchContent>();
    auto mc_ptr=std::make_unique<MatchContent>();
    auto alt_c_ptr=std::make_unique<ShotContent>();
    auto cur_ptr=std::make_unique<MatchRuntimeState>();
    auto step_ptr=std::make_unique<MatchStepResult>();

    const auto make_loose_arrival=[&](MatchRuntimeState& out_m,bool with_special,bool with_lifecycle,std::uint8_t selected) {
        *init_mc_ptr=MatchContent{};init_mc_ptr->data=c;
        dk_create_first_into(*step_ptr,3,*init_mc_ptr);out_m=std::move(step_ptr->state);auto& m=out_m;
        m.demo_rng=1392488057u;
        m.retained_defense_action=with_lifecycle?std::optional<std::uint8_t>{std::uint8_t{2}}:std::nullopt;
        m.ball_fraction=MatchBallFraction{17,211};
        auto& s=m.session;
        s.phase=FieldSessionPhase::ball_arrival_callback;
        if(with_lifecycle) {
            s.lifecycle->stage=ClassicMatchLifecycleStage::timed_match;
            s.lifecycle->opening44f=std::uint8_t{0};
        } else {
            s.lifecycle.reset();
            s.campaign.reset();
            s.physical_ball_distance62b.reset();
        }
        s.action=ActionContext{0,0,0,7,0,0,0,12};
        s.recovery=RecoveryContext{16,0,2,0,0,0};
        s.control=ControlContext{10,0,1,128,0,0,0};
        s.human_defense_choices=HumanDefenseChoices{};
        s.area_defender_cursor=1;
        s.area_sequence_result=0;
        const auto cell=field_cell_at(196,124);
        s.shot_flight=ShotFlightContext{18,cell,255,true};
        s.ball_trajectory=BallTrajectoryContext{
            static_cast<std::uint16_t>((196u<<8)|17u),static_cast<std::uint16_t>((124u<<8)|211u),0,0,0,0};
        if(with_special) {
            s.special_move_context=SpecialMoveSessionContext{};
            s.special_move_context->flags448=std::uint8_t{0};
        } else {
            s.special_move_context.reset();
        }
        s.current.clock={12,3,128,0,0};
        auto& f=s.current.field;
        f.side=0;f.ball_owner=7;f.ball_x=196;f.ball_y=124;f.ball_cell=cell;
        f.elapsed=0;f.selected_defenders=selected;
        s.scheduling->selected_ids=selected?std::array<std::uint8_t,5>{12,13,0,0,0}:std::array<std::uint8_t,5>{0,0,0,0,0};
        for(auto& player:f.roster)player={2,0,400};
        for(auto& player:f.motion){player.x=(132u<<8)|17u;player.y=(124u<<8)|211u;player.status=0;}
        m.last_sequence=4364;
        project_field_random_memory(f,m.random_memory);
        direct_codecs_into(m,m);
    };

    const auto run_loose_chain=[&](bool with_special,bool with_lifecycle) {
        // Result 0 clear for both defenders 12 and 13 -> returns to phase 49 -> shot_loose_recovery (51).
        *alt_c_ptr=c;auto& clear_c=*alt_c_ptr;
        clear_c.defense.strength_curve.fill(10);
        clear_c.flight->variation={{{1,0},{1,0}}};
        clear_c.flight->thresholds[0]={1,0,0,0};
        *mc_ptr=MatchContent{};mc_ptr->data=clear_c;const auto& mc=*mc_ptr;

        make_loose_arrival(*cur_ptr,with_special,with_lifecycle,2);
        step_into(*step_ptr,*cur_ptr,{MatchInputKind::presentation_complete,cur_ptr->last_sequence+1,0,0},mc);const auto& s494_0=*step_ptr;
        require(!s494_0.unsupported && s494_0.state.session.phase==FieldSessionPhase::flight_contact_pending &&
            s494_0.state.session.area_defender_cursor==0 &&
            s494_0.state.retained_defense_action==std::uint8_t{2} &&
            s494_0.events.size()==1 &&
            s494_0.events[0].presentation.kind==ControlPresentationKind::wait_frames &&
            s494_0.events[0].presentation.id==1,
            s494_0.diagnostic.empty()?"Loose defended arrival did not enter flight_contact_pending 494":s494_0.diagnostic.c_str());
        direct_codecs_into(*cur_ptr,s494_0.state);

        step_into(*step_ptr,*cur_ptr,{MatchInputKind::tick,cur_ptr->last_sequence+1,0,0},mc);const auto& s495_0=*step_ptr;
        require(!s495_0.unsupported && s495_0.state.session.phase==FieldSessionPhase::flight_contact_result &&
            s495_0.state.retained_defense_action==std::uint8_t{0} &&
            s495_0.state.session.area_contact && s495_0.state.session.area_contact->defense_action==0 &&
            s495_0.state.session.recovery->opposing_player==12 &&
            s495_0.events.size()==1 &&
            s495_0.events[0].presentation.kind==ControlPresentationKind::script &&
            s495_0.events[0].presentation.id==11,
            s495_0.diagnostic.empty()?"Loose 494 -> 495 did not write $043D = 0 and script 11":s495_0.diagnostic.c_str());
        direct_codecs_into(*cur_ptr,s495_0.state);

        step_into(*step_ptr,*cur_ptr,{MatchInputKind::presentation_complete,cur_ptr->last_sequence+1,0,0},mc);const auto& s494_1=*step_ptr;
        require(!s494_1.unsupported && s494_1.state.session.phase==FieldSessionPhase::flight_contact_pending &&
            s494_1.state.session.area_defender_cursor==1 &&
            s494_1.state.retained_defense_action==std::uint8_t{0},
            s494_1.diagnostic.empty()?"Loose 495 did not advance to second defender 13":s494_1.diagnostic.c_str());
        direct_codecs_into(*cur_ptr,s494_1.state);

        step_into(*step_ptr,*cur_ptr,{MatchInputKind::tick,cur_ptr->last_sequence+1,0,0},mc);const auto& s495_1=*step_ptr;
        require(!s495_1.unsupported && s495_1.state.session.phase==FieldSessionPhase::flight_contact_result &&
            s495_1.state.session.recovery->opposing_player==13 &&
            s495_1.state.retained_defense_action==std::uint8_t{0},
            s495_1.diagnostic.empty()?"Loose second defender 494 -> 495 failed":s495_1.diagnostic.c_str());
        direct_codecs_into(*cur_ptr,s495_1.state);

        step_into(*step_ptr,*cur_ptr,{MatchInputKind::presentation_complete,cur_ptr->last_sequence+1,0,0},mc);const auto& back49=*step_ptr;
        require(!back49.unsupported && back49.state.session.phase==FieldSessionPhase::ball_arrival_callback &&
            !back49.state.session.current.field.selected_defenders &&
            !back49.state.session.area_contact &&
            back49.state.retained_defense_action==std::uint8_t{0},
            back49.diagnostic.empty()?"Completed loose defenders did not return to arrival 49":back49.diagnostic.c_str());
        direct_codecs_into(*cur_ptr,back49.state);

        step_into(*step_ptr,*cur_ptr,{MatchInputKind::presentation_complete,cur_ptr->last_sequence+1,0,0},mc);const auto& loose51=*step_ptr;
        require(!loose51.unsupported && loose51.state.session.phase==FieldSessionPhase::shot_loose_recovery,
            loose51.diagnostic.empty()?"Cleared loose arrival did not enter shot_loose_recovery 51":loose51.diagnostic.c_str());

        // Result 2 blocked_ball -> ball_recovery (5) -> restart_area_entry (checks special_move_context guard on line 5496).
        *alt_c_ptr=c;auto& block_c=*alt_c_ptr;
        block_c.defense.strength_curve.fill(78);
        block_c.flight->variation={{{1,128},{1,0}}};
        block_c.flight->thresholds[0]={255,254,1,0};
        *mc_ptr=MatchContent{};mc_ptr->data=block_c;const auto& block_mc=*mc_ptr;
        make_loose_arrival(*cur_ptr,with_special,with_lifecycle,2);
        step_into(*step_ptr,*cur_ptr,{MatchInputKind::presentation_complete,cur_ptr->last_sequence+1,0,0},block_mc);const auto& b494=*step_ptr;
        require(!b494.unsupported && b494.state.session.phase==FieldSessionPhase::flight_contact_pending,
            b494.diagnostic.empty()?"Blocked loose arrival 49 -> 494 failed":b494.diagnostic.c_str());
        direct_codecs_into(*cur_ptr,b494.state);
        step_into(*step_ptr,*cur_ptr,{MatchInputKind::tick,cur_ptr->last_sequence+1,0,0},block_mc);const auto& b495=*step_ptr;
        require(!b495.unsupported && b495.state.session.phase==FieldSessionPhase::flight_contact_result &&
            b495.state.session.area_sequence_result==2,
            b495.diagnostic.empty()?"Blocked loose 494 -> 495 did not reach result 2":b495.diagnostic.c_str());
        direct_codecs_into(*cur_ptr,b495.state);
        step_into(*step_ptr,*cur_ptr,{MatchInputKind::presentation_complete,cur_ptr->last_sequence+1,0,0},block_mc);const auto& b5=*step_ptr;
        require(!b5.unsupported && b5.state.session.phase==FieldSessionPhase::ball_recovery,
            b5.diagnostic.empty()?"Blocked loose result 2 did not enter ball_recovery 5":b5.diagnostic.c_str());
        direct_codecs_into(*cur_ptr,b5.state);
        step_into(*step_ptr,*cur_ptr,{MatchInputKind::tick,cur_ptr->last_sequence+1,0,0},block_mc);const auto& brec=*step_ptr;
        require(!brec.unsupported && brec.state.session.phase==FieldSessionPhase::restart_area_entry &&
            (!with_special || !brec.state.session.special_move_context->prepared_strength32),
            brec.diagnostic.empty()?"Blocked loose ball_recovery 5 failed":brec.diagnostic.c_str());
    };

    // Unopposed loose arrival still routes directly to shot_loose_recovery (51).
    {
        *mc_ptr=MatchContent{};mc_ptr->data=c;
        make_loose_arrival(*cur_ptr,false,true,0);
        step_into(*step_ptr,*cur_ptr,{MatchInputKind::presentation_complete,cur_ptr->last_sequence+1,0,0},*mc_ptr);const auto& loose51=*step_ptr;
        require(!loose51.unsupported && loose51.state.session.phase==FieldSessionPhase::shot_loose_recovery,
            loose51.diagnostic.empty()?"Unopposed loose arrival failed to reach shot_loose_recovery 51":loose51.diagnostic.c_str());
    }
    // Non-lifecycle / non-special loose arrival with nonzero selected_defenders and flag0 rejects atomically.
    {
        *mc_ptr=MatchContent{};mc_ptr->data=c;
        make_loose_arrival(*cur_ptr,false,false,2);
        direct_runtime_rejects_atomically(*cur_ptr,{MatchInputKind::presentation_complete,cur_ptr->last_sequence+1,0,0},*mc_ptr);
    }
    // With special_move_context + lifecycle (and without special_move_context under lifecycle for seed=1).
    run_loose_chain(true,true);
    run_loose_chain(false,true);
}
void flight_contact_494_clears_stale_keeper_menu_action() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
    c.movement=FieldPhaseContent{};
    c.movement->profiles.speeds.resize(1);
    c.movement->geometry.direction_thresholds.fill(65535);
    c.control_movement=ControlMovementContent{};
    c.control_movement->carrier_speeds.fill(1);
    c.world_step=WorldStepContent{};
    c.world_step->stamina_curve.fill(std::uint16_t{300});
    c.world_step->chase_speeds.fill(std::uint8_t{1});
    c.first_match_lineup=std::array<std::uint8_t,11>{};
    c.first_match_lineup->fill(1);
    auto ai=std::make_shared<AiKeeperContent>();
    ai->team_id=3;
    c.ai_keeper_choice=ai;
    auto kickoff=std::make_shared<RuntimeKickoffContent>();
    kickoff->formation.on_ball.fill(87);
    kickoff->formation.off_ball.fill(13);
    kickoff->receivers={5,6,7,9,10};
    c.kickoff=kickoff;
    auto progression=std::make_shared<ClassicProgressionContent>();
    for(unsigned i=0;i<64;++i)progression->levels.thresholds[i]=static_cast<std::uint16_t>(i*100u);
    for(auto& row:progression->xp_remaps.source_slots)
        for(unsigned i=0;i<10;++i)row[i]=static_cast<std::uint8_t>(i);
    c.classic_progression=progression;
    c.contact=ContactPreludeContent{};
    c.contact->field_elapsed.fill(1);
    c.contact->defender_status.fill(4);
    c.contact->keeper_elapsed.fill(1);
    c.defense.moves[0]={{0,0,23,1}};
    c.defense.strength_curve.fill(78);
    c.flight=FlightContactContent{};
    c.flight->defense_actions={0,2};
    c.flight->eligibility={0,0};
    c.flight->variation={{{1,128},{1,0}}};
    c.flight->thresholds[0]={255,254,1,0};

    auto mc_ptr=std::make_unique<MatchContent>();mc_ptr->data=c;const auto& mc=*mc_ptr;
    auto cur_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    dk_create_first_into(*step_ptr,3,mc);*cur_ptr=std::move(step_ptr->state);auto& m=*cur_ptr;
    m.demo_rng=1392488057u;
    m.retained_defense_action=std::uint8_t{3};
    m.ball_fraction=MatchBallFraction{17,211};
    auto& s=m.session;
    s.phase=FieldSessionPhase::flight_contact_pending;
    s.lifecycle->stage=ClassicMatchLifecycleStage::timed_match;
    s.lifecycle->opening44f=std::uint8_t{0};
    s.action=ActionContext{0,0,0,7,0,0,0,12};
    s.recovery=RecoveryContext{16,0,2,0,0,0};
    s.control=ControlContext{10,0,1,128,0,0,0};
    s.human_defense_choices=HumanDefenseChoices{};
    s.keeper_menu_action=std::uint8_t{3};
    const auto cell=field_cell_at(192,124);
    s.shot_flight=ShotFlightContext{18,cell,255,true};
    s.ball_trajectory=BallTrajectoryContext{
        static_cast<std::uint16_t>((192u<<8)|17u),static_cast<std::uint16_t>((124u<<8)|211u),0,0,0,0};
    s.area_defender_cursor=0;
    s.area_sequence_result=255;
    s.current.clock={12,3,128,0,0};
    auto& f=s.current.field;
    f.side=0;f.ball_owner=7;f.ball_x=192;f.ball_y=124;f.ball_cell=cell;
    f.elapsed=0;f.selected_defenders=1;
    s.scheduling->selected_ids={12,0,0,0,0};
    for(auto& player:f.roster)player={2,0,400};
    for(auto& player:f.motion){player.x=(192u<<8)|17u;player.y=(124u<<8)|211u;player.status=0;}
    m.last_sequence=2710;
    project_field_random_memory(f,m.random_memory);
    direct_codecs_into(m,m);

    step_into(*step_ptr,m,{MatchInputKind::tick,m.last_sequence+1,0,0},mc);const auto& s495=*step_ptr;
    require(!s495.unsupported && s495.state.session.phase==FieldSessionPhase::flight_contact_result &&
        !s495.state.session.keeper_menu_action &&
        s495.state.retained_defense_action==std::uint8_t{0} &&
        s495.state.session.area_sequence_result==2,
        s495.diagnostic.empty()?"494 -> 495 did not clear stale keeper_menu_action while writing $043D = 0":s495.diagnostic.c_str());
    direct_codecs_into(*cur_ptr,s495.state);

    step_into(*step_ptr,*cur_ptr,{MatchInputKind::presentation_complete,cur_ptr->last_sequence+1,0,0},mc);const auto& b5=*step_ptr;
    require(!b5.unsupported && b5.state.session.phase==FieldSessionPhase::ball_recovery,
        b5.diagnostic.empty()?"Result 2 did not enter ball_recovery 5":b5.diagnostic.c_str());
    direct_codecs_into(*cur_ptr,b5.state);

    step_into(*step_ptr,*cur_ptr,{MatchInputKind::tick,cur_ptr->last_sequence+1,0,0},mc);const auto& r556=*step_ptr;
    require(!r556.unsupported && r556.state.session.phase==FieldSessionPhase::restart_area_entry &&
        in_field_goal_area(r556.state.session.current.field.ball_x,r556.state.session.current.field.ball_y),
        r556.diagnostic.empty()?"Blocked recovery did not land inside goal area at restart_area_entry":r556.diagnostic.c_str());
    direct_codecs_into(*cur_ptr,r556.state);

    step_into(*step_ptr,*cur_ptr,{MatchInputKind::tick,cur_ptr->last_sequence+1,0,0},mc);const auto& area65=*step_ptr;
    require(!area65.unsupported && area65.state.session.phase==FieldSessionPhase::keeper_area_prepared &&
        !area65.state.session.keeper_menu_action &&
        area65.state.retained_defense_action==std::uint8_t{0},
        area65.diagnostic.empty()?"556 -> 65 failed after 494 -> 495 cleared $043D":area65.diagnostic.c_str());
    direct_codecs_into(*scratch_ptr,area65.state);
}
void keeper_event_projected_598_oob_dispatches_caller_mode_1() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
    c.contact=ContactPreludeContent{};
    c.contact->field_elapsed.fill(1);
    c.contact->defender_status.fill(4);
    c.contact->keeper_elapsed.fill(1);
    c.defense.moves[0]={{0,0,23,1}};
    c.defense.strength_curve.fill(10);
    c.pass_flight_comparison=PassFlightComparisonContent{1,0,0,{1,0,0,0}};

    auto m_ptr=std::make_unique<MatchRuntimeState>();
    auto cur_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto mc_ptr=std::make_unique<MatchContent>();
    auto alt_mc_ptr=std::make_unique<MatchContent>();
    auto alt_data_ptr=std::make_unique<ShotContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    auto br_res_ptr=std::make_unique<BoundaryRestartAdvance>();

    const auto make_598=[&](MatchRuntimeState& out_m,MatchTimingMode mode,std::uint8_t bx,std::uint8_t by,std::uint8_t selected) {
        *m_ptr=MatchRuntimeState{};auto& m=*m_ptr;
        m.mode=mode;
        m.demo_rng=mode==MatchTimingMode::provisional_demo?1392488057u:0u;
        m.random_values_known=mode==MatchTimingMode::original_backed;
        m.retained_defense_action=std::uint8_t{2};
        m.ball_fraction=MatchBallFraction{0,0};
        m.action5_projection=MatchAction5Projection{128,0,0};
        auto& s=m.session;
        s.phase=FieldSessionPhase::keeper_event_projected;
        s.lifecycle=ClassicMatchLifecycleContext{};
        s.lifecycle->stage=ClassicMatchLifecycleStage::timed_match;
        s.lifecycle->period27=std::uint8_t{1};
        s.lifecycle->opening44f=std::uint8_t{0};
        s.lifecycle->opponent2b=std::uint8_t{3};
        s.action=ActionContext{5,1,0,7,0,0,0,12};
        s.recovery=RecoveryContext{16,0,0,1,1,0};
        s.control=ControlContext{10,0,1,128,0,0,0};
        s.scheduling=SchedulingContext{};
        s.experience=ExperienceState{};
        s.score=MatchScoreContext{3,1,4};
        s.keeper_area=KeeperAreaContext{255};
        s.area_defense=KeeperAreaDefenseContext{};
        s.area_defense->actions={5,5,255,255};
        s.human_defense_choices=HumanDefenseChoices{};
        s.human_defense_choices->actions={5,5,255,255,255};
        s.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,80};
        s.special_move_context=SpecialMoveSessionContext{};
        s.special_move_context->story_stage2b=std::uint8_t{3};
        s.area_defender_cursor=selected;
        s.area_sequence_result=0;
        s.current.clock={13,0,128,0,0};
        auto& f=s.current.field;
        f.side=11;f.ball_owner=19;f.ball_x=bx;f.ball_y=by;f.ball_cell=5;
        f.selected_defenders=selected;
        if(selected)s.scheduling->selected_ids={2,4,0,0,0};
        for(auto& player:f.roster)player={2,0,400};
        for(auto& player:f.motion){player.x=100u<<8;player.y=120u<<8;player.status=2;}
        f.keepers[0].stun=1;f.keepers[1].penalty=51;
        m.last_sequence=4700;
        project_field_random_memory(f,m.random_memory);
        direct_codecs_into(out_m,m);
    };

    // 1. seed=3 OOB (side=11, x=47, y=139): caller_mode=1 flips side 11 -> 0 -> Goal Kick (script 39),
    //    preserves retained 043D=2, roundtrips CMJMATCH/CMJSESSION, and advances into restart_options.
    for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed}) {
        make_598(*cur_ptr,mode,47,139,2);const auto& m=*cur_ptr;
        *mc_ptr=MatchContent{};auto& mc=*mc_ptr;mc.data=c;
        if(mode==MatchTimingMode::original_backed) {
            direct_runtime_rejects_atomically(m,client_input(m,0,0),mc);
            mc.boundary_restart_observation=BoundaryRestartObservation{};
            direct_runtime_rejects_atomically(m,client_input(m,0,0),mc);
            mc.boundary_restart_observation->caller_mode=std::uint8_t{0};
            direct_runtime_rejects_atomically(m,client_input(m,0,0),mc);
            mc.boundary_restart_observation->caller_mode=std::uint8_t{1};
            *alt_mc_ptr=mc;*alt_data_ptr=c;alt_data_ptr->boundary_restart.reset();alt_mc_ptr->data=*alt_data_ptr;
            direct_runtime_rejects_atomically(m,client_input(m,0,0),*alt_mc_ptr);
        }
        const auto in=client_input(m,0,0);
        require(in.kind==MatchInputKind::tick,"598 projected event did not emit tick");
        step_into(*step_ptr,m,in,mc);const auto& stepped=*step_ptr;
        require(!stepped.unsupported &&
            stepped.state.session.phase==FieldSessionPhase::restart_options_pending &&
            stepped.state.session.boundary_restart &&
            stepped.state.session.boundary_restart->caller==BoundaryRestartCaller::goal_kick &&
            stepped.state.session.current.field.side==0 &&
            stepped.state.session.current.field.ball_owner==0 &&
            stepped.state.session.current.field.ball_cell==5 &&
            stepped.state.session.current.field.ball_x==52 &&
            stepped.state.session.current.field.ball_y==124 &&
            stepped.state.retained_defense_action==std::uint8_t{2} &&
            !stepped.state.session.keeper_area && !stepped.state.session.area_defense &&
            !stepped.state.session.area_ai_target &&
            stepped.events.size()==1 &&
            stepped.events[0].presentation.kind==ControlPresentationKind::script &&
            stepped.events[0].presentation.id==39,
            stepped.diagnostic.empty()?"seed=3 598 OOB did not enter Goal Kick for side 0":stepped.diagnostic.c_str());
        direct_codecs_into(*cur_ptr,stepped.state);const auto& saved_gk=*cur_ptr;

        *alt_mc_ptr=MatchContent{};auto& ack_c=*alt_mc_ptr;ack_c.data=c;
        if(mode==MatchTimingMode::original_backed) {
            ack_c.boundary_restart_observation=BoundaryRestartObservation{};
            ack_c.boundary_restart_observation->presentation=BoundaryRestartPresentation{0,0,std::uint8_t{1}};
        }
        auto opts_in=client_input(saved_gk,0,0,true);
        if(mode==MatchTimingMode::original_backed)opts_in.kind=MatchInputKind::presentation_complete;
        step_into(*step_ptr,saved_gk,opts_in,ack_c);const auto& opts=*step_ptr;
        require(!opts.unsupported && opts.state.session.phase==FieldSessionPhase::restart_options &&
            opts.state.retained_defense_action==std::uint8_t{2},
            opts.diagnostic.empty()?"598 OOB goal_kick failed to advance into restart_options":opts.diagnostic.c_str());
        direct_codecs_into(*scratch_ptr,opts.state);
    }

    // 2. Symmetric side=11 OOB cases through step_match: x=208 -> corner (side 0), y=79/176 -> throw_in (side 0).
    {
        struct Case{std::uint8_t x,y;BoundaryRestartCaller caller;std::uint8_t script;};
        for(const auto& k:{Case{208,139,BoundaryRestartCaller::corner,36},
                           Case{120,79,BoundaryRestartCaller::throw_in,41},
                           Case{120,176,BoundaryRestartCaller::throw_in,41}}) {
            make_598(*cur_ptr,MatchTimingMode::provisional_demo,k.x,k.y,1);const auto& m=*cur_ptr;
            *mc_ptr=MatchContent{};mc_ptr->data=c;
            step_into(*step_ptr,m,client_input(m,0,0),*mc_ptr);const auto& stepped=*step_ptr;
            require(!stepped.unsupported &&
                stepped.state.session.phase==FieldSessionPhase::restart_options_pending &&
                stepped.state.session.boundary_restart &&
                stepped.state.session.boundary_restart->caller==k.caller &&
                stepped.state.session.current.field.side==0 &&
                stepped.state.retained_defense_action==std::uint8_t{2} &&
                stepped.events.size()==1 &&
                stepped.events[0].presentation.kind==ControlPresentationKind::script &&
                stepped.events[0].presentation.id==k.script,
                stepped.diagnostic.empty()?"598 OOB symmetric set-piece dispatch failed":stepped.diagnostic.c_str());
            direct_codecs_into(*scratch_ptr,stepped.state);
        }
    }

    // 3. Direct caller_mode=1 corner flip from side=0, x=47, y=139 -> corner (side 11, script 36).
    {
        make_598(*cur_ptr,MatchTimingMode::original_backed,47,139,0);auto& b=cur_ptr->session;
        b.current.field.side=0;b.current.field.ball_owner=8;
        b.keeper_area.reset();b.area_defense.reset();b.area_ai_target.reset();
        b.phase=FieldSessionPhase::boundary_restart;
        BoundaryRestartObservation obs{};obs.caller_mode=std::uint8_t{1};
        dk_begin_br_into(*br_res_ptr,b,obs,c);const auto& entered=*br_res_ptr;
        require(entered.boundary==BoundaryRestartKind::corner &&
            entered.state.phase==FieldSessionPhase::restart_options_pending &&
            entered.state.boundary_restart->caller==BoundaryRestartCaller::corner &&
            entered.state.current.field.side==11 &&
            entered.presentation.size()==1 && entered.presentation[0].id==36,
            "Direct caller_mode=1 side=0 x=47 did not flip to side 11 corner");
    }

    // 4. Inbounds (48, 139) at 598 still enters begin_keeper_event_contacts.
    {
        make_598(*cur_ptr,MatchTimingMode::provisional_demo,48,139,1);const auto& inbounds=*cur_ptr;
        *mc_ptr=MatchContent{};mc_ptr->data=c;
        step_into(*step_ptr,inbounds,client_input(inbounds,0,0),*mc_ptr);const auto& stepped=*step_ptr;
        require(!stepped.unsupported && stepped.state.session.phase==FieldSessionPhase::keeper_event_contacts_ready &&
            stepped.state.session.current.field.ball_cell==field_cell_at(48,139),
            stepped.diagnostic.empty()?"Inbounds 598 did not enter keeper_event_contacts_ready":stepped.diagnostic.c_str());
    }
}
void keeper_event_field_pending_oob_dispatches_caller_mode_0() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,2);auto& c=*c_ptr;
    c.boundary_restart=BoundaryRestartContent{};
    auto m_ptr=std::make_unique<MatchRuntimeState>();
    auto cur_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto mc_ptr=std::make_unique<MatchContent>();
    auto alt_mc_ptr=std::make_unique<MatchContent>();
    auto alt_data_ptr=std::make_unique<ShotContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();

    const auto make_608_oob=[&](MatchRuntimeState& out_m,MatchTimingMode mode,std::uint8_t side,std::uint8_t bx,std::uint8_t by) {
        *m_ptr=MatchRuntimeState{};auto& m=*m_ptr;
        m.mode=mode;
        m.demo_rng=mode==MatchTimingMode::provisional_demo?1392488057u:0u;
        m.random_values_known=mode==MatchTimingMode::original_backed;
        m.retained_defense_action=std::uint8_t{2};
        m.ball_fraction=MatchBallFraction{0,0};
        auto& s=m.session;
        s.phase=FieldSessionPhase::keeper_event_field_pending;
        s.lifecycle=ClassicMatchLifecycleContext{};
        s.lifecycle->stage=ClassicMatchLifecycleStage::timed_match;
        s.lifecycle->period27=std::uint8_t{1};
        s.lifecycle->opening44f=std::uint8_t{0};
        s.lifecycle->opponent2b=std::uint8_t{3};
        s.action=ActionContext{1,1,0,7,0,0,0,12};
        s.recovery=RecoveryContext{2,0,0,0,1,0};
        s.control=ControlContext{10,0,1,128,0,0,0};
        s.scheduling=SchedulingContext{};
        s.scheduling->selected_ids={2,0,0,0,0};
        s.experience=ExperienceState{};
        s.score=MatchScoreContext{3,1,4};
        s.keeper_area=KeeperAreaContext{255};
        s.keeper_menu_action=std::uint8_t{2};
        s.area_defense=KeeperAreaDefenseContext{};
        s.area_defense->actions={5,255,255,255};
        s.human_defense_choices=HumanDefenseChoices{};
        s.human_defense_choices->actions={5,255,255,255,255};
        s.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,80};
        s.area_contact=AreaContactContext{0,2,0,0,18,60,8,2,70,2,false};
        s.special_move_context=SpecialMoveSessionContext{};
        s.special_move_context->story_stage2b=std::uint8_t{3};
        s.special_move_context->move_cost43f=std::uint16_t{60};
        s.special_move_context->prepared_strength32=std::uint16_t{18};
        s.special_move_context->defense_effect445=std::uint8_t{0};
        s.special_move_context->defense_subtype43e=std::uint8_t{0};
        s.area_defender_cursor=0;
        s.area_sequence_result=2;
        s.current.clock={13,0,128,0,0};
        auto& f=s.current.field;
        f.side=side;f.ball_owner=side?std::uint8_t{19}:std::uint8_t{8};
        f.ball_x=bx;f.ball_y=by;f.ball_cell=5;
        f.selected_defenders=0;
        for(auto& player:f.roster)player={2,0,400};
        for(auto& player:f.motion){player.x=100u<<8;player.y=120u<<8;player.status=2;}
        f.keepers[0].stun=1;f.keepers[1].penalty=51;
        m.last_sequence=4750;
        project_field_random_memory(f,m.random_memory);
        direct_codecs_into(out_m,m);
    };

    // 1. OOB goal-area x (44, 124) with !ball_variant skips RNG & dispatches caller_mode=0:
    //    side=11 -> Corner (side 11, script 36); side=0 -> Goal Kick (side 0, script 39).
    struct Case{std::uint8_t side,x,y;BoundaryRestartCaller caller;std::uint8_t script;};
    for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed}) {
        for(const auto& k:{Case{11,44,124,BoundaryRestartCaller::corner,36},
                           Case{0,44,124,BoundaryRestartCaller::goal_kick,39},
                           Case{11,120,79,BoundaryRestartCaller::throw_in,41}}) {
            make_608_oob(*cur_ptr,mode,k.side,k.x,k.y);const auto& m=*cur_ptr;
            *mc_ptr=MatchContent{};auto& mc=*mc_ptr;mc.data=c;
            if(mode==MatchTimingMode::original_backed) {
                direct_runtime_rejects_atomically(m,client_input(m,0,0),mc);
                mc.boundary_restart_observation=BoundaryRestartObservation{};
                direct_runtime_rejects_atomically(m,client_input(m,0,0),mc);
                mc.boundary_restart_observation->caller_mode=std::uint8_t{1};
                direct_runtime_rejects_atomically(m,client_input(m,0,0),mc);
                mc.boundary_restart_observation->caller_mode=std::uint8_t{0};
                *alt_mc_ptr=mc;*alt_data_ptr=c;alt_data_ptr->boundary_restart.reset();alt_mc_ptr->data=*alt_data_ptr;
                direct_runtime_rejects_atomically(m,client_input(m,0,0),*alt_mc_ptr);
            }
            step_into(*step_ptr,m,client_input(m,0,0),mc);const auto& stepped=*step_ptr;
            require(!stepped.unsupported &&
                stepped.state.session.phase==FieldSessionPhase::restart_options_pending &&
                stepped.state.session.boundary_restart &&
                stepped.state.session.boundary_restart->caller==k.caller &&
                stepped.state.session.current.field.side==k.side &&
                stepped.state.retained_defense_action==std::uint8_t{2} &&
                !stepped.state.session.keeper_area && !stepped.state.session.area_defense &&
                !stepped.state.session.area_contact && !stepped.state.session.area_ai_target &&
                stepped.events.size()==1 &&
                stepped.events[0].presentation.kind==ControlPresentationKind::script &&
                stepped.events[0].presentation.id==k.script,
                stepped.diagnostic.empty()?"608 OOB failed caller_mode=0 boundary restart":stepped.diagnostic.c_str());
            direct_codecs_into(*scratch_ptr,stepped.state);
        }
    }
}
void submodule_period_end_routes_to_classic_period_runtime() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,2);const auto& c=*c_ptr;
    auto m_ptr=std::make_unique<MatchRuntimeState>();
    auto cur_ptr=std::make_unique<MatchRuntimeState>();
    auto mc_ptr=std::make_unique<MatchContent>();mc_ptr->data=c;const auto& mc=*mc_ptr;
    auto step_ptr=std::make_unique<MatchStepResult>();
    const auto make_end=[&](MatchRuntimeState& out_m,FieldSessionPhase phase,bool with_area_contexts) {
        *m_ptr=MatchRuntimeState{};auto& m=*m_ptr;
        m.mode=MatchTimingMode::provisional_demo;
        m.demo_rng=1392488057u;
        m.retained_defense_action=std::uint8_t{2};
        m.ball_fraction=MatchBallFraction{0,0};
        auto& s=m.session;
        s.phase=phase;
        s.lifecycle=ClassicMatchLifecycleContext{};
        s.lifecycle->stage=ClassicMatchLifecycleStage::timed_match;
        s.lifecycle->period27=std::uint8_t{1};
        s.lifecycle->opening44f=std::uint8_t{0};
        s.lifecycle->opponent2b=std::uint8_t{3};
        s.action=ActionContext{0,with_area_contexts?std::uint8_t{1}:std::uint8_t{0},with_area_contexts?std::uint8_t{1}:std::uint8_t{0},0,0,0,0,12};
        s.recovery=RecoveryContext{3,1,0,1,1,0};
        s.control=ControlContext{10,0,1,128,0,0,0};
        s.scheduling=SchedulingContext{};
        s.experience=ExperienceState{};
        s.score=MatchScoreContext{3,1,4};
        s.area_sequence_result=0;
        if(with_area_contexts) {
            s.keeper_area=KeeperAreaContext{255};
            s.area_defense=KeeperAreaDefenseContext{};
            s.area_defense->actions={2,255,255,255};
            s.human_defense_choices=HumanDefenseChoices{};
            s.human_defense_choices->actions={2,255,255,255,255};
            s.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,80};
            s.special_move_context=SpecialMoveSessionContext{};
            s.special_move_context->story_stage2b=std::uint8_t{3};
            s.area_defender_cursor=phase==FieldSessionPhase::keeper_area_contact_period_end?std::uint8_t{0}:std::uint8_t{1};
            s.area_sequence_result=phase==FieldSessionPhase::keeper_area_contact_period_end?std::uint8_t{1}:std::uint8_t{0};
            s.scheduling->selected_ids={3,0,0,0,0};
            if(phase==FieldSessionPhase::keeper_area_contact_period_end) {
                s.keeper_menu_action=std::uint8_t{2};
                s.area_contact=AreaContactContext{0,2,0,0,18,60,8,2,70,1,false};
                s.special_move_context->move_cost43f=std::uint16_t{60};
                s.special_move_context->prepared_strength32=std::uint16_t{18};
                s.special_move_context->defense_effect445=std::uint8_t{0};
                s.special_move_context->defense_subtype43e=std::uint8_t{0};
            }
        }
        s.current.clock={0,0,0,0,0};
        auto& f=s.current.field;
        f.side=11;f.ball_owner=19;f.ball_x=76;f.ball_y=124;f.ball_cell=field_cell_at(76,124);
        f.selected_defenders=with_area_contexts?std::uint8_t{1}:std::uint8_t{0};
        f.elapsed=with_area_contexts?std::uint8_t{1}:std::uint8_t{0};
        for(auto& player:f.roster)player={2,0,400};
        for(auto& player:f.motion){player.x=100u<<8;player.y=120u<<8;player.status=2;}
        m.last_sequence=4800;
        project_field_random_memory(f,m.random_memory);
        direct_codecs_into(out_m,m);
    };

    // 1. Standard period_end routes through is_classic_period_end_phase into observed_period_display.
    {
        make_end(*cur_ptr,FieldSessionPhase::period_end,false);const auto& m=*cur_ptr;
        step_into(*step_ptr,m,{MatchInputKind::tick,m.last_sequence+1,0,0},mc);const auto& out=*step_ptr;
        require(!out.unsupported && out.state.session.phase==FieldSessionPhase::observed_period_display,
            out.diagnostic.empty()?"period_end did not route to observed_period_display":out.diagnostic.c_str());
    }
    // 2. Sub-module *_period_end phases route directly to step_classic_period_runtime
    //    (not into field/action handlers returning UnsupportedCapability::action).
    {
        for(const auto sub_phase:{FieldSessionPhase::keeper_area_prefix_period_end,FieldSessionPhase::keeper_area_contact_period_end}) {
            make_end(*cur_ptr,sub_phase,true);const auto& m=*cur_ptr;
            const auto in=client_input(m,0,0);
            require(in.kind==MatchInputKind::tick,"Sub-module period_end client input must be neutral tick");
            step_into(*step_ptr,m,in,mc);const auto& out=*step_ptr;
            require(!out.unsupported && out.state.session.phase==FieldSessionPhase::observed_period_display,
                out.diagnostic.empty()?"Sub-module period_end did not advance to observed_period_display":out.diagnostic.c_str());
        }
    }
}
void retained_defense_action_syncs_stale_keeper_menu_action() {
    auto c=std::make_unique<ShotContent>();dk_lifecycle_content_into(*c);
    c->defense.skill_selectors[0]={1,1,1};
    c->defense.moves[0]={{0,0,255,3}};
    c->defense.skill_selectors[2]={1,1,1};
    c->defense.moves[2].resize(2);
    c->defense.moves[2][0]={0,0,80,0};
    c->defense.strength_curve.fill(80);
    c->field_encounter_comparison=FieldEncounterComparisonContent{};
    c->area_comparison=AreaComparisonContent{};
    for(auto& pair:c->area_comparison->variation)pair={100,100};
    c->area_comparison->thresholds={200,100,50,0};
    c->boundary_restart=BoundaryRestartContent{};
    c->boundary_foul_wall=BoundaryFoulWallContent{{1,128},{255,0,0,0}};

    const auto init_base=[&](MatchRuntimeState& m,MatchTimingMode mode) {
        m=MatchRuntimeState{};
        m.mode=mode;
        m.demo_rng=mode==MatchTimingMode::provisional_demo?1392488057u:0u;
        m.random_values_known=mode==MatchTimingMode::original_backed;
        m.ball_fraction=MatchBallFraction{0,0};
        auto& s=m.session;
        s.lifecycle=ClassicMatchLifecycleContext{};
        s.lifecycle->stage=ClassicMatchLifecycleStage::timed_match;
        s.lifecycle->period27=std::uint8_t{1};
        s.lifecycle->opening44f=std::uint8_t{0};
        s.lifecycle->opponent2b=std::uint8_t{3};
        s.control=ControlContext{10,0,1,128,0,0,0};
        s.scheduling=SchedulingContext{};
        s.experience=ExperienceState{};
        s.score=MatchScoreContext{3,1,4};
        s.current.clock={120,0,0,0,0};
        for(auto& player:s.current.field.roster)player={2,0,400};
        for(auto& player:s.current.field.motion){player.x=180u<<8;player.y=124u<<8;player.status=0;}
        m.last_sequence=4850;
    };
    auto m=std::make_unique<MatchRuntimeState>();
    auto tmp=std::make_unique<MatchRuntimeState>();
    auto mc=std::make_unique<MatchContent>();
    auto stepped=std::make_unique<MatchStepResult>();

    // 1. home_area keeper_area_defense_entry (5140): updates retained_defense_action=2 & clears stale keeper_menu_action=8.
    {
        init_base(*tmp,MatchTimingMode::provisional_demo);
        tmp->retained_defense_action=std::uint8_t{8};
        auto& s=tmp->session;
        s.phase=FieldSessionPhase::keeper_area_defense_entry;
        s.action=ActionContext{0,1,0,0,0,0,0,12};
        s.recovery=RecoveryContext{12,1,0,1,1,0};
        s.keeper_area=KeeperAreaContext{255};
        s.keeper_menu_action=std::uint8_t{8};
        s.human_defense_choices=HumanDefenseChoices{};
        s.human_defense_choices->actions={2,255,255,255,255};
        s.special_move_context=SpecialMoveSessionContext{};
        s.special_move_context->story_stage2b=std::uint8_t{3};
        s.scheduling->selected_ids={12,0,0,0,0};
        auto& f=s.current.field;
        f.side=0;f.ball_owner=8;f.ball_x=180;f.ball_y=124;f.ball_cell=field_cell_at(180,124);f.selected_defenders=1;
        project_field_random_memory(f,tmp->random_memory);
        runtime_cases::direct_codecs_into(*m,*tmp);
        *mc=MatchContent{};mc->data=*c;
        runtime_cases::step_into(*stepped,*m,{MatchInputKind::presentation_complete,m->last_sequence+1,0,0},*mc);
        require(!stepped->unsupported && stepped->state.session.phase==FieldSessionPhase::keeper_area_defenders_announced &&
            stepped->state.retained_defense_action==std::uint8_t{2} && !stepped->state.session.keeper_menu_action,
            stepped->diagnostic.empty()?"home_area defense entry left stale keeper_menu_action":stepped->diagnostic.c_str());
        runtime_cases::direct_codecs_into(*tmp,stepped->state);
    }

    // 2. action6_area keeper_area_defenders_announced (5190): retained_defense_action=2 with no stale keeper_menu_action.
    {
        init_base(*tmp,MatchTimingMode::provisional_demo);
        tmp->retained_defense_action=std::uint8_t{8};
        auto& s=tmp->session;
        s.phase=FieldSessionPhase::keeper_area_defenders_announced;
        s.action=ActionContext{6,2,1,0,0,0,0,12};
        s.control->motion_requested=16;
        s.recovery=RecoveryContext{10,0,0,1,1,0};
        s.keeper_area=KeeperAreaContext{255};
        s.keeper_menu_action=std::uint8_t{8};
        s.area_ai_target=PhaseSessionState::AreaAiTarget{0,field_cell_at(180,124),0};
        s.area_defense=KeeperAreaDefenseContext{};
        s.area_defense->actions={2,255,255,255};
        s.human_defense_choices=HumanDefenseChoices{};
        s.human_defense_choices->actions={2,255,255,255,255};
        s.area_sequence_result=0;
        s.scheduling->selected_ids={3,0,0,0,0};
        auto& f=s.current.field;
        f.side=11;f.ball_owner=19;f.ball_x=180;f.ball_y=124;f.ball_cell=field_cell_at(180,124);f.selected_defenders=1;
        project_field_random_memory(f,tmp->random_memory);
        runtime_cases::direct_codecs_into(*m,*tmp);
        *mc=MatchContent{};mc->data=*c;
        runtime_cases::step_into(*stepped,*m,{MatchInputKind::tick,m->last_sequence+1,0,0},*mc);
        require(!stepped->unsupported && stepped->state.session.phase==FieldSessionPhase::keeper_area_defender_compared &&
            stepped->state.retained_defense_action==std::uint8_t{2} && !stepped->state.session.keeper_menu_action,
            stepped->diagnostic.empty()?"action6_area defender did not update retained_defense_action":stepped->diagnostic.c_str());
        runtime_cases::direct_codecs_into(*tmp,stepped->state);
    }

    // 3. field_contact_ready -> field_contact_prepared (5738): updates retained_defense_action=2, !keeper_menu_action.
    {
        init_base(*tmp,MatchTimingMode::provisional_demo);
        tmp->retained_defense_action=std::uint8_t{8};
        auto& s=tmp->session;
        s.phase=FieldSessionPhase::field_contact_ready;
        s.action=ActionContext{0,0,0,0,0,0,0,12};
        s.recovery=RecoveryContext{12,0,0,1,1,0};
        s.control->last_carrier_cell=128;
        s.area_sequence_result=0;
        s.human_defense_choices=HumanDefenseChoices{};
        s.human_defense_choices->actions={2,255,255,255,255};
        s.scheduling->selected_ids={12,0,0,0,0};
        auto& f=s.current.field;
        f.side=0;f.ball_owner=8;f.ball_x=180;f.ball_y=124;f.ball_cell=field_cell_at(180,124);f.selected_defenders=1;
        project_field_random_memory(f,tmp->random_memory);
        runtime_cases::direct_codecs_into(*m,*tmp);
        *mc=MatchContent{};mc->data=*c;
        runtime_cases::step_into(*stepped,*m,{MatchInputKind::tick,m->last_sequence+1,0,0},*mc);
        require(!stepped->unsupported && stepped->state.session.phase==FieldSessionPhase::field_contact_prepared &&
            stepped->state.retained_defense_action==std::uint8_t{2} && !stepped->state.session.keeper_menu_action,
            stepped->diagnostic.empty()?"field_contact_prepared did not sync retained_defense_action":stepped->diagnostic.c_str());
        runtime_cases::direct_codecs_into(*tmp,stepped->state);
    }

    // 4. boundary_restart restart_delivery_ready -> restart_wall_result_pending (6578-6586):
    //    must write area_contact->defense_action (0) and clear stale keeper_menu_action (8) instead of shadowing it!
    for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed}) {
        init_base(*tmp,mode);
        tmp->retained_defense_action=std::uint8_t{8};
        tmp->ball_fraction=MatchBallFraction{55,77};
        auto& s=tmp->session;
        s.phase=FieldSessionPhase::restart_delivery_ready;
        s.boundary_restart=BoundaryRestartContext{};
        s.boundary_restart->caller=BoundaryRestartCaller::field_foul;
        s.boundary_restart->cursor624=std::uint8_t{0};
        s.boundary_restart->foul_formation=std::uint8_t{4};
        s.boundary_restart->raw626=std::uint8_t{19};
        s.boundary_restart->recipient5fc=std::uint8_t{19};
        s.action=ActionContext{0,4,0,0,91,0,0,0};
        s.recovery=RecoveryContext{0,0,0,0,0,0};
        s.control->last_carrier_cell=0;
        s.keeper_menu_action=std::uint8_t{8};
        s.human_defense_choices=HumanDefenseChoices{};
        s.human_defense_choices->actions[1]=5;
        s.area_contact=AreaContactContext{0,0,0,0,32,0,0,0,0,4,false};
        s.shot_flight=ShotFlightContext{7,78,255,false};
        s.saved_ball_flight_flag=1;
        s.area_sequence_result=0;
        s.scheduling->selected_ids={12,13,0,0,0};
        auto& f=s.current.field;
        f.side=0;f.ball_owner=2;f.ball_x=180;f.ball_y=124;f.ball_cell=field_cell_at(180,124);
        f.elapsed=18;f.selected_defenders=2;f.roster[2].level=4;f.roster[14].level=5;
        s.current.clock={162,4,0,0,0};
        s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((180u<<8)|55u),(124u<<8)|77u,0x1234,0xfedc,0,1};
        project_field_random_memory(f,tmp->random_memory);
        runtime_cases::direct_codecs_into(*m,*tmp);
        *mc=MatchContent{};mc->data=*c;
        if(mode==MatchTimingMode::original_backed) {
            mc->boundary_restart_observation=BoundaryRestartObservation{};
            mc->boundary_restart_observation->random_values=std::array<std::uint8_t,2>{20,156};
        }
        runtime_cases::step_into(*stepped,*m,{MatchInputKind::tick,m->last_sequence+1,0,0},*mc);
        require(!stepped->unsupported && stepped->state.session.phase==FieldSessionPhase::restart_wall_result_pending &&
            stepped->state.retained_defense_action==std::uint8_t{0} && !stepped->state.session.keeper_menu_action,
            stepped->diagnostic.empty()?"restart_wall_result_pending did not clear stale keeper_menu_action":stepped->diagnostic.c_str());
        runtime_cases::direct_codecs_into(*tmp,stepped->state);
    }
}
void mr_pre_hoisted_legacy_period_dispatch() {
    auto c=std::make_unique<ShotContent>();dk_res_rules_into(*c,2);
    auto m=std::make_unique<MatchRuntimeState>();
    auto tmp=std::make_unique<MatchRuntimeState>();
    auto mc=std::make_unique<MatchContent>();
    auto display=std::make_unique<MatchStepResult>();
    auto dispatch=std::make_unique<MatchStepResult>();
    const auto init_legacy_end=[&](bool with_area_contexts) {
        *tmp=MatchRuntimeState{};
        tmp->mode=MatchTimingMode::provisional_demo;
        tmp->demo_rng=1392488057u;
        tmp->retained_defense_action=std::uint8_t{2};
        tmp->ball_fraction=MatchBallFraction{0,0};
        auto& s=tmp->session;
        s.phase=FieldSessionPhase::period_end;
        s.action=ActionContext{0,with_area_contexts?std::uint8_t{1}:std::uint8_t{0},0,0,0,0,0,12};
        s.recovery=RecoveryContext{3,1,0,1,1,0};
        s.control=ControlContext{10,0,1,128,0,0,0};
        s.scheduling=SchedulingContext{};
        s.experience=ExperienceState{};
        s.score=MatchScoreContext{3,1,4};
        s.area_sequence_result=0;
        if(with_area_contexts) {
            s.keeper_area=KeeperAreaContext{255};
            s.area_defense=KeeperAreaDefenseContext{};
            s.area_defense->actions={2,255,255,255};
            s.human_defense_choices=HumanDefenseChoices{};
            s.human_defense_choices->actions={2,255,255,255,255};
            s.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,80};
            s.special_move_context=SpecialMoveSessionContext{};
            s.special_move_context->story_stage2b=std::uint8_t{3};
        }
        s.current.clock={0,0,0,0,0};
        auto& f=s.current.field;
        f.elapsed=with_area_contexts?std::uint8_t{1}:std::uint8_t{0};
        f.side=11;f.ball_owner=19;f.ball_x=76;f.ball_y=124;f.ball_cell=field_cell_at(76,124);
        for(auto& player:f.roster)player={2,0,400};
        for(auto& player:f.motion){player.x=100u<<8;player.y=120u<<8;player.status=2;}
        tmp->last_sequence=4800;
        project_field_random_memory(f,tmp->random_memory);
    };

    // 1. Legacy !lifecycle period_end without area_shot_observation routes via hoisted step_classic_period_runtime.
    {
        *mc=MatchContent{};mc->data=*c;
        init_legacy_end(false);
        runtime_cases::direct_codecs_into(*m,*tmp);
        runtime_cases::step_into(*display,*m,{MatchInputKind::tick,m->last_sequence+1,0,0},*mc);
        require(!display->unsupported && display->state.session.phase==FieldSessionPhase::observed_period_display &&
            display->events.size()==1 && display->events[0].presentation.kind==ControlPresentationKind::display &&
            display->events[0].presentation.id==51,
            display->diagnostic.empty()?"!lifecycle period_end did not hoist to observed_period_display":display->diagnostic.c_str());
        runtime_cases::step_into(*dispatch,display->state,client_input(display->state,0,0),*mc);
        require(!dispatch->unsupported && dispatch->state.session.phase==FieldSessionPhase::observed_period_dispatch,
            dispatch->diagnostic.empty()?"!lifecycle observed_period_display did not advance to observed_period_dispatch":dispatch->diagnostic.c_str());
    }
    // 2. Legacy !lifecycle period_end matching supports_area_shot_pipeline WITH area_shot_observation
    //    still routes to step_general_area_shot rather than step_classic_period_runtime.
    {
        *mc=MatchContent{};mc->data=*c;mc->area_shot_observation=AreaShotPipelineInput{};
        init_legacy_end(true);
        runtime_cases::direct_codecs_into(*m,*tmp);
        runtime_cases::step_into(*display,*m,{MatchInputKind::tick,m->last_sequence+1,0,0},*mc);
        require(display->unsupported==UnsupportedCapability::opponent_execution &&
            display->state.session.phase==FieldSessionPhase::period_end,
            "area_shot_observation period_end did not preserve step_general_area_shot routing");
    }
    // 3. Lifecycle period_end (both with and without boundary_restart) preserves 6152 period routing.
    for(const bool with_boundary:{false,true}) {
        *mc=MatchContent{};mc->data=*c;
        init_legacy_end(false);
        tmp->session.lifecycle=ClassicMatchLifecycleContext{};
        tmp->session.lifecycle->stage=ClassicMatchLifecycleStage::timed_match;
        tmp->session.lifecycle->period27=std::uint8_t{1};
        tmp->session.lifecycle->opening44f=std::uint8_t{0};
        tmp->session.lifecycle->opponent2b=std::uint8_t{3};
        if(with_boundary) {
            tmp->session.recovery->ball_variant=0;
            tmp->session.current.field.elapsed=1;
            tmp->session.boundary_restart=BoundaryRestartContext{};
            tmp->session.boundary_restart->caller=BoundaryRestartCaller::throw_in;
        }
        runtime_cases::direct_codecs_into(*m,*tmp);
        runtime_cases::step_into(*display,*m,{MatchInputKind::tick,m->last_sequence+1,0,0},*mc);
        require(!display->unsupported && display->state.session.phase==FieldSessionPhase::observed_period_display,
            display->diagnostic.empty()?"lifecycle period_end did not advance to observed_period_display":display->diagnostic.c_str());
    }
}
void route3_directions_and_pass_menu_cancel_denial_and_target_flight() {
    auto c_ptr=std::make_unique<ShotContent>(runtime_cases::direct_keeper_inspection_rules());
    auto& c=*c_ptr;
    c.action_menu->directions[3]={0,1,255,2};
    c.attack.moves[1][0]={37,4,100,32};
    c.attack.moves[2][0]={31,5,100,16};
    auto full_ptr=std::make_unique<ShotContent>(result_and_recovery_rules(5));
    const auto& full=*full_ptr;
    c.movement=full.movement;
    c.experience=full.experience;
    c.field_encounter_comparison=full.field_encounter_comparison;
    c.field_encounter_flow=full.field_encounter_flow;
    c.ai_pass_defense=AiPassDefenseContent{};
    c.ai_pass_defense->profile_rows.resize(118);
    c.ai_pass_defense->rows.resize(1);
    c.ai_pass_defense->rows[0].fill(0);
    c.ai_pass_defense->tackle_options.resize(118);
    c.ai_pass_defense->block_options.resize(118);
    auto distance_ptr=std::make_unique<PassDistanceContent>();distance_ptr->values.fill(7);
    const auto& distance=*distance_ptr;
    auto velocity_ptr=std::make_unique<BallVelocityContent>();velocity_ptr->quarter_wave.fill(256);
    const auto& velocity=*velocity_ptr;

    auto st_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto flight_ptr=std::make_unique<MatchRuntimeState>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    auto mc_ptr=std::make_unique<MatchContent>();
    auto alt_mc_ptr=std::make_unique<MatchContent>();
    auto sp_c_ptr=std::make_unique<ShotContent>();

    const auto open_route3_menu=[&](MatchRuntimeState& out,MatchTimingMode mode) {
        auto pending=std::make_unique<MatchRuntimeState>(runtime_cases::direct_keeper_menu_source(0,mode,c));
        auto mc=std::make_unique<MatchContent>();mc->data=c;
        if(mode==MatchTimingMode::original_backed) {
            mc->field_encounter_observation=FieldEncounterObservation{};
            mc->field_encounter_observation->presentation=FieldEncounterPresentation{0,0,std::uint8_t{1}};
        }
        const auto ack=client_input(*pending,255,255,true);
        auto opened=std::make_unique<MatchStepResult>();
        step_into(*opened,*pending,ack,*mc);
        require(!opened->unsupported && opened->state.session.phase==FieldSessionPhase::human_action_menu,
            opened->diagnostic.empty()?"Failed to open route3 menu":opened->diagnostic.c_str());
        direct_codecs_into(out,opened->state);
    };
    const auto select_action=[&](MatchRuntimeState& out,const MatchRuntimeState& state,std::uint8_t dpad_bit,std::uint8_t expected_action) {
        auto mc=std::make_unique<MatchContent>();mc->data=c;
        auto res=std::make_unique<MatchStepResult>();
        // Down (4 -> 255) is disabled on route3 so One-Two (3) is never selectable.
        step_into(*res,state,{MatchInputKind::tick,state.last_sequence+1,4,4},*mc);
        require(!res->unsupported && res->state.session.phase==FieldSessionPhase::human_action_menu &&
            !(res->state.session.action->cursor&128u),
            "Route3 disabled Down direction unexpectedly selected an action");
        step_into(*res,res->state,{MatchInputKind::tick,res->state.last_sequence+1,dpad_bit,dpad_bit},*mc);
        require(!res->unsupported && res->state.session.phase==FieldSessionPhase::human_action_menu &&
            res->state.session.action->action==expected_action && (res->state.session.action->cursor&128u),
            res->diagnostic.empty()?"Route3 direction did not select expected action":res->diagnostic.c_str());
        step_into(*res,res->state,{MatchInputKind::tick,res->state.last_sequence+1,128,128},*mc);
        require(!res->unsupported && res->state.session.phase==FieldSessionPhase::attack_choice_pending &&
            res->state.session.action->action==expected_action,
            res->diagnostic.empty()?"Route3 A confirmation failed":res->diagnostic.c_str());
        direct_codecs_into(out,res->state);
    };

    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}) {
        const char* stage="step1_chooser_b";
        try {
        // 1. Chooser B-cancel (1E:D6BC) returns to route3 menu preserving retained 043D.
        {
            *sp_c_ptr=c;auto& sp_c=*sp_c_ptr;
            auto sp=std::make_shared<SpecialMoveContent>(*sp_c.special_moves);
            sp->types[2].slots[1]={{5,{},SpecialMovePredicateKind::always,{}}};
            validate_special_move_content(*sp);
            sp_c.special_moves=sp;
            open_route3_menu(*scratch_ptr,mode);
            select_action(*st_ptr,*scratch_ptr,2,1);const auto& handler=*st_ptr;
            const auto retained=handler.retained_defense_action;
            *mc_ptr=MatchContent{};mc_ptr->data=sp_c;const auto& mc=*mc_ptr;
            step_into(*step_ptr,handler,{MatchInputKind::tick,handler.last_sequence+1,0,0},mc);
            require(!step_ptr->unsupported && step_ptr->state.session.special_move_context &&
                step_ptr->state.session.special_move_context->menu &&
                step_ptr->state.session.special_move_context->menu->stage==SpecialMoveMenuStage::choosing,
                "Handler did not open special move chooser");
            step_into(*step_ptr,step_ptr->state,{MatchInputKind::tick,step_ptr->state.last_sequence+1,64,64},mc);
            require(!step_ptr->unsupported && step_ptr->state.session.special_move_context->menu &&
                step_ptr->state.session.special_move_context->menu->stage==SpecialMoveMenuStage::raw_returned &&
                step_ptr->state.session.special_move_context->menu->chooser.result==std::uint8_t{128},
                "Chooser B did not return raw 128");
            step_into(*step_ptr,step_ptr->state,{MatchInputKind::tick,step_ptr->state.last_sequence+1,0,0},mc);
            require(!step_ptr->unsupported && step_ptr->state.session.special_move_context->menu &&
                step_ptr->state.session.special_move_context->menu->stage==SpecialMoveMenuStage::canceled,
                "Inspect of raw 128 did not reach canceled stage");
            step_into(*step_ptr,step_ptr->state,{MatchInputKind::tick,step_ptr->state.last_sequence+1,0,0},mc);
            const auto& returned=*step_ptr;
            require(!returned.unsupported && returned.state.session.phase==FieldSessionPhase::human_action_menu &&
                returned.state.session.action->menu_route==3 && returned.state.session.action->cursor==0 &&
                returned.state.session.recovery->attack_subtype==0 &&
                returned.state.retained_defense_action==retained &&
                (!returned.state.session.special_move_context || !returned.state.session.special_move_context->menu),
                returned.diagnostic.empty()?"Chooser B-cancel did not return to route3 menu":returned.diagnostic.c_str());
            direct_codecs_into(*scratch_ptr,returned.state);
        }

        stage="step2_stamina_denial";
        // 2. Stamina denial (1E:D73E + script 61) returns to route3 menu preserving retained 043D.
        {
            *sp_c_ptr=c;auto& sp_c=*sp_c_ptr;
            auto sp=std::make_shared<SpecialMoveContent>(*sp_c.special_moves);
            sp->types[2].slots[0]={{3,{},SpecialMovePredicateKind::always,{}}};
            validate_special_move_content(*sp);
            sp_c.special_moves=sp;
            open_route3_menu(*st_ptr,mode);auto& low_menu=*st_ptr;
            low_menu.session.current.field.roster[low_menu.session.current.field.ball_owner].stamina=1;
            *mc_ptr=MatchContent{};mc_ptr->data=sp_c;const auto& mc=*mc_ptr;
            step_into(*step_ptr,low_menu,{MatchInputKind::tick,low_menu.last_sequence+1,1,1},mc);
            step_into(*step_ptr,step_ptr->state,{MatchInputKind::tick,step_ptr->state.last_sequence+1,128,128},mc);
            const auto retained=step_ptr->state.retained_defense_action;
            step_into(*step_ptr,step_ptr->state,{MatchInputKind::tick,step_ptr->state.last_sequence+1,0,0},mc);
            step_into(*step_ptr,step_ptr->state,{MatchInputKind::tick,step_ptr->state.last_sequence+1,4,4},mc);
            step_into(*step_ptr,step_ptr->state,{MatchInputKind::tick,step_ptr->state.last_sequence+1,128,128},mc);
            require(!step_ptr->unsupported && step_ptr->state.session.special_move_context->menu->stage==SpecialMoveMenuStage::raw_returned,
                "Special shot A did not return raw_returned");
            step_into(*step_ptr,step_ptr->state,{MatchInputKind::tick,step_ptr->state.last_sequence+1,0,0},mc);
            require(!step_ptr->unsupported && step_ptr->state.session.special_move_context->menu->stage==SpecialMoveMenuStage::denied &&
                step_ptr->events.size()==1 && step_ptr->events[0].presentation.kind==ControlPresentationKind::script &&
                step_ptr->events[0].presentation.id==61,
                step_ptr->diagnostic.empty()?"Denied special move did not emit script 61":step_ptr->diagnostic.c_str());
            step_into(*step_ptr,step_ptr->state,{MatchInputKind::tick,step_ptr->state.last_sequence+1,0,0},mc);
            const auto& retried=*step_ptr;
            require(!retried.unsupported && retried.state.session.phase==FieldSessionPhase::human_action_menu &&
                retried.state.session.action->menu_route==3 && retried.state.session.action->cursor==0 &&
                retried.state.session.recovery->attack_subtype==0 && retried.state.retained_defense_action==retained,
                retried.diagnostic.empty()?"Denied return did not restore route3 human menu":retried.diagnostic.c_str());
            direct_codecs_into(*scratch_ptr,retried.state);
        }

        stage="step3_stamina0_exempt";
        // 3. Stamina-0 ordinary [2, 0] pass & dribble exemption.
        for(const auto exempt_action:{std::uint8_t{1},std::uint8_t{2}}) {
            open_route3_menu(*st_ptr,mode);auto& zero_menu=*st_ptr;
            zero_menu.session.current.field.roster[zero_menu.session.current.field.ball_owner].stamina=0;
            *mc_ptr=MatchContent{};mc_ptr->data=c;const auto& mc=*mc_ptr;
            const std::uint8_t bit=exempt_action==1?std::uint8_t{2}:std::uint8_t{8};
            step_into(*step_ptr,zero_menu,{MatchInputKind::tick,zero_menu.last_sequence+1,bit,bit},mc);
            step_into(*step_ptr,step_ptr->state,{MatchInputKind::tick,step_ptr->state.last_sequence+1,128,128},mc);
            step_into(*step_ptr,step_ptr->state,{MatchInputKind::tick,step_ptr->state.last_sequence+1,0,0},mc);
            step_into(*step_ptr,step_ptr->state,{MatchInputKind::tick,step_ptr->state.last_sequence+1,0,0},mc);
            require(!step_ptr->unsupported && step_ptr->state.session.special_move_context->menu->stage==SpecialMoveMenuStage::inspected &&
                step_ptr->state.session.special_move_context->menu->inspection &&
                step_ptr->state.session.special_move_context->menu->inspection->affordable,
                "Stamina-0 ordinary [2, 0] pass/dribble was wrongly denied");
            *alt_mc_ptr=mc;
            if(exempt_action==2 && mode==MatchTimingMode::original_backed) {
                alt_mc_ptr->field_encounter_observation=FieldEncounterObservation{};
                alt_mc_ptr->field_encounter_observation->presentation=FieldEncounterPresentation{0,0,std::uint8_t{1}};
            }
            step_into(*step_ptr,step_ptr->state,{exempt_action==1?MatchInputKind::tick:MatchInputKind::presentation_complete,
                step_ptr->state.last_sequence+1,0,0},*alt_mc_ptr);
            const auto& next=*step_ptr;
            require(!next.unsupported && next.state.session.phase==(exempt_action==1?
                FieldSessionPhase::ordinary_human_pass_target:FieldSessionPhase::direct_keeper_attack_ready),
                "Stamina-0 ordinary [2, 0] exempt move did not proceed");
        }

        stage="step4_pass_target_flight";
        // 4. Route3 Pass Target (cancel back to 18, empty cell 255, single teammate, launch 1E:DE52 bypassing 1A:8732).
        for(const bool with_teammate:{false,true}) {
            open_route3_menu(*st_ptr,mode);auto& menu_state=*st_ptr;
            auto& f0=menu_state.session.current.field;
            const std::uint8_t recip_id=static_cast<std::uint8_t>(f0.ball_owner==2?4:2);
            for(unsigned id=1;id<22;++id) {
                if(id==11 || id==f0.ball_owner)continue;
                f0.motion[field_motion_index(static_cast<std::uint8_t>(id))]={
                    static_cast<std::uint16_t>(100u<<8),static_cast<std::uint16_t>(100u<<8),0,0};
            }
            if(with_teammate) {
                f0.motion[field_motion_index(recip_id)]={
                    static_cast<std::uint16_t>(unsigned(f0.ball_x-8u)<<8),
                    static_cast<std::uint16_t>(unsigned(f0.ball_y)<<8),
                    field_cell_at(static_cast<std::uint8_t>(f0.ball_x-8u),f0.ball_y),0};
            }
            direct_codecs_into(menu_state,menu_state);
            const auto enter_pass_target=[&](MatchRuntimeState& out,const MatchRuntimeState& st) {
                auto mc=std::make_unique<MatchContent>();mc->data=c;
                auto h=std::make_unique<MatchRuntimeState>();
                select_action(*h,st,2,1);
                auto res=std::make_unique<MatchStepResult>();
                step_into(*res,*h,{MatchInputKind::tick,h->last_sequence+1,0,0},*mc);
                step_into(*res,res->state,{MatchInputKind::tick,res->state.last_sequence+1,0,0},*mc);
                step_into(*res,res->state,{MatchInputKind::tick,res->state.last_sequence+1,0,0},*mc);
                require(!res->unsupported && res->state.session.phase==FieldSessionPhase::ordinary_human_pass_target &&
                    res->events.size()==2 && res->events[0].presentation.kind==ControlPresentationKind::script &&
                    res->events[0].presentation.id==56 && res->events[1].presentation.kind==ControlPresentationKind::display &&
                    res->events[1].presentation.id==15 && res->state.session.current.clock.ball_mode==129 &&
                    res->state.session.human_pass_cursor==res->state.session.current.field.ball_cell &&
                    res->state.session.human_pass_steps==0,
                    res->diagnostic.empty()?"Pass target entry did not emit script 56 / display 15 or initialize cursor":res->diagnostic.c_str());
                direct_codecs_into(out,res->state);
            };
            enter_pass_target(*scratch_ptr,menu_state);const auto& target0=*scratch_ptr;
            *mc_ptr=MatchContent{};mc_ptr->data=c;mc_ptr->pass_distance=distance;mc_ptr->ball_velocity=velocity;
            const auto& mc=*mc_ptr;
            const auto left_in=client_input(target0,2,2,false);
            require(left_in.kind==MatchInputKind::tick && left_in.held==2 && left_in.pressed==2,
                "Route3 pass target client_input did not forward D-pad input");
            step_into(*step_ptr,target0,left_in,mc);
            require(!step_ptr->unsupported && step_ptr->state.session.phase==FieldSessionPhase::ordinary_human_pass_target &&
                step_ptr->state.session.human_pass_cursor!=target0.session.human_pass_cursor,
                "D-pad Left did not update route3 pass target cursor");
            step_into(*step_ptr,step_ptr->state,{MatchInputKind::tick,step_ptr->state.last_sequence+1,64,64},mc);
            require(!step_ptr->unsupported && step_ptr->state.session.phase==FieldSessionPhase::human_action_menu &&
                step_ptr->state.session.current.clock.ball_mode==0 && step_ptr->state.session.action->menu_route==3 &&
                step_ptr->state.session.action->cursor==0 && step_ptr->state.session.recovery->attack_subtype==0 &&
                step_ptr->state.retained_defense_action==target0.retained_defense_action,
                "Route3 pass target B-cancel did not restore route3 menu");
            direct_codecs_into(*scratch_ptr,step_ptr->state);
            enter_pass_target(*scratch_ptr,*scratch_ptr);
            step_into(*step_ptr,*scratch_ptr,{MatchInputKind::tick,scratch_ptr->last_sequence+1,2,2},mc);
            require(!step_ptr->unsupported && step_ptr->state.session.ordinary_pass_candidates &&
                step_ptr->state.session.ordinary_pass_candidates->candidates.allied_count==(with_teammate?1u:0u),
                "Target cursor poll did not refresh pass candidates cleanly");
            step_into(*step_ptr,step_ptr->state,{MatchInputKind::tick,step_ptr->state.last_sequence+1,128,128},mc);
            require(!step_ptr->unsupported && step_ptr->state.session.phase==FieldSessionPhase::ordinary_human_pass_confirmed &&
                step_ptr->state.session.ordinary_pass_recipient==(with_teammate?recip_id:std::uint8_t{255}),
                step_ptr->diagnostic.empty()?"Route3 pass confirm failed":step_ptr->diagnostic.c_str());
            direct_codecs_into(*scratch_ptr,step_ptr->state);
            step_into(*step_ptr,*scratch_ptr,{MatchInputKind::tick,scratch_ptr->last_sequence+1,0,0},mc);
            require(!step_ptr->unsupported && step_ptr->state.session.phase==FieldSessionPhase::direct_keeper_attack_ready &&
                step_ptr->state.session.current.clock.ball_mode==0 && step_ptr->state.session.area_ai_target &&
                step_ptr->state.session.area_ai_target->recipient==(with_teammate?recip_id:std::uint8_t{255}),
                step_ptr->diagnostic.empty()?"D70C pass readiness transition failed":step_ptr->diagnostic.c_str());
            direct_codecs_into(*scratch_ptr,step_ptr->state);
            *alt_mc_ptr=mc;
            if(mode==MatchTimingMode::original_backed) {
                alt_mc_ptr->field_encounter_observation=FieldEncounterObservation{};
                alt_mc_ptr->field_encounter_observation->random_values=std::array<std::uint8_t,2>{29,91};
            }
            step_into(*step_ptr,*scratch_ptr,{MatchInputKind::tick,scratch_ptr->last_sequence+1,0,0},*alt_mc_ptr);
            require(!step_ptr->unsupported && step_ptr->state.session.phase==FieldSessionPhase::attack_prepared,
                step_ptr->diagnostic.empty()?"Direct pass prepare_classic_direct_keeper_attack failed":step_ptr->diagnostic.c_str());
            direct_codecs_into(*scratch_ptr,step_ptr->state);const auto& prepared=*scratch_ptr;
            // Missing required pass-flight content rejects atomically.
            {*alt_mc_ptr=mc;alt_mc_ptr->pass_distance.reset();direct_runtime_rejects_atomically(prepared,{MatchInputKind::tick,prepared.last_sequence+1,0,0},*alt_mc_ptr);}
            {*alt_mc_ptr=mc;alt_mc_ptr->ball_velocity.reset();direct_runtime_rejects_atomically(prepared,{MatchInputKind::tick,prepared.last_sequence+1,0,0},*alt_mc_ptr);}
            {*alt_mc_ptr=mc;alt_mc_ptr->data->ai_pass_defense.reset();direct_runtime_rejects_atomically(prepared,{MatchInputKind::tick,prepared.last_sequence+1,0,0},*alt_mc_ptr);}
            {*alt_mc_ptr=mc;alt_mc_ptr->data->movement.reset();direct_runtime_rejects_atomically(prepared,{MatchInputKind::tick,prepared.last_sequence+1,0,0},*alt_mc_ptr);}

            const auto expected_dest=prepared.session.area_ai_target->recipient==255?
                prepared.session.area_ai_target->cell:
                current_pass_receiver_position(prepared.session.current.field,prepared.session.area_ai_target->recipient).cell;
            const auto expected_dist=calculate_pass_distance(prepared.session.current.field.ball_x,
                prepared.session.current.field.ball_y,expected_dest,distance);
            step_into(*step_ptr,prepared,{MatchInputKind::tick,prepared.last_sequence+1,0,0},mc);const auto& launched=*step_ptr;
            require(!launched.unsupported &&
                launched.state.session.phase==FieldSessionPhase::ordinary_pass_flight_ready &&
                launched.events.size()==1 && launched.events[0].presentation.kind==ControlPresentationKind::script &&
                launched.events[0].presentation.id==24 &&
                launched.state.session.saved_ball_flight_flag==1 &&
                launched.state.session.current.field.selected_defenders==0 &&
                launched.state.session.area_defender_cursor==0 &&
                launched.state.session.recovery->ball_variant==0 &&
                launched.state.session.physical_ball_distance62b==expected_dist &&
                !launched.state.session.keeper_menu_action &&
                launched.state.retained_defense_action==prepared.retained_defense_action,
                launched.diagnostic.empty()?"Direct pass launch failed 1E:DE52 invariants":launched.diagnostic.c_str());
            direct_codecs_into(*flight_ptr,launched.state);auto& flight=*flight_ptr;
            bool entered_callback=false;
            for(unsigned step=0;step<16;++step) {
                step_into(*step_ptr,flight,{MatchInputKind::tick,flight.last_sequence+1,0,0},mc);
                require(!step_ptr->unsupported,
                    step_ptr->diagnostic.empty()?"Launched pass flight failed subsequent tick step":step_ptr->diagnostic.c_str());
                direct_codecs_into(flight,step_ptr->state);
                if(flight.session.phase==FieldSessionPhase::ordinary_pass_flight_callback ||
                   flight.session.phase==FieldSessionPhase::ordinary_pass_flight_arrival) {
                    entered_callback=true;
                    break;
                }
                require(flight.session.phase==FieldSessionPhase::ordinary_pass_flight_ready,
                    "Unexpected intermediate pass flight phase after 1E:DE52 launch");
            }
            require(entered_callback,"Launched pass flight never reached cell callback or arrival within 16 steps");
        }

        stage="step5_multi_and_same_cell";
        // 5. Same-cell launch hits ordinary_pass_flight_arrival directly when ball_cell == destination,
        //    and >=2 candidates open target_chooser cleanly in step_match, roundtrip CMJMATCH/CMJSESSION, and confirm.
        {
            open_route3_menu(*st_ptr,mode);auto& multi=*st_ptr;
            auto& f0=multi.session.current.field;
            const std::uint8_t t1=static_cast<std::uint8_t>(f0.ball_owner==2?4:2);
            const std::uint8_t t2=static_cast<std::uint8_t>(f0.ball_owner==3?5:3);
            for(unsigned id=1;id<22;++id) {
                if(id==11 || id==f0.ball_owner)continue;
                f0.motion[field_motion_index(static_cast<std::uint8_t>(id))]={
                    static_cast<std::uint16_t>(100u<<8),static_cast<std::uint16_t>(100u<<8),0,0};
            }
            f0.motion[field_motion_index(t1)]={static_cast<std::uint16_t>(unsigned(f0.ball_x)<<8),
                static_cast<std::uint16_t>(unsigned(f0.ball_y)<<8),f0.ball_cell,0};
            f0.motion[field_motion_index(t2)]={static_cast<std::uint16_t>(unsigned(f0.ball_x)<<8),
                static_cast<std::uint16_t>(unsigned(f0.ball_y)<<8),f0.ball_cell,0};
            direct_codecs_into(multi,multi);
            *mc_ptr=MatchContent{};mc_ptr->data=c;mc_ptr->pass_distance=distance;mc_ptr->ball_velocity=velocity;
            auto& mc=*mc_ptr;
            select_action(*scratch_ptr,multi,2,1);
            step_into(*step_ptr,*scratch_ptr,{MatchInputKind::tick,scratch_ptr->last_sequence+1,0,0},mc);
            step_into(*step_ptr,step_ptr->state,{MatchInputKind::tick,step_ptr->state.last_sequence+1,0,0},mc);
            step_into(*step_ptr,step_ptr->state,{MatchInputKind::tick,step_ptr->state.last_sequence+1,0,0},mc);
            require(step_ptr->state.session.ordinary_pass_candidates->candidates.allied_count>=2,
                "Expected >=2 allied candidates at target cell");
            const auto expected_recip=step_ptr->state.session.ordinary_pass_candidates->candidates.ids[1];
            direct_codecs_into(*scratch_ptr,step_ptr->state);
            step_into(*step_ptr,*scratch_ptr,{MatchInputKind::tick,scratch_ptr->last_sequence+1,128,128},mc);
            require(!step_ptr->unsupported && step_ptr->events.empty() &&
                step_ptr->state.session.phase==FieldSessionPhase::ordinary_human_pass_target &&
                step_ptr->state.target_chooser && step_ptr->state.target_chooser->index==0,
                step_ptr->diagnostic.empty()?"Multi-candidate A did not open target_chooser in step_match":step_ptr->diagnostic.c_str());
            direct_codecs_into(*scratch_ptr,step_ptr->state);
            const auto nav_in=client_input(*scratch_ptr,4,4,false);
            require(nav_in.kind==MatchInputKind::tick && nav_in.pressed==4,
                "target_chooser client_input did not forward D-pad Down");
            step_into(*step_ptr,*scratch_ptr,nav_in,mc);
            require(!step_ptr->unsupported && step_ptr->state.target_chooser &&
                step_ptr->state.target_chooser->index==1,
                step_ptr->diagnostic.empty()?"target_chooser D-pad Down did not advance index":step_ptr->diagnostic.c_str());
            direct_codecs_into(*scratch_ptr,step_ptr->state);
            step_into(*step_ptr,*scratch_ptr,{MatchInputKind::tick,scratch_ptr->last_sequence+1,128,128},mc);
            require(!step_ptr->unsupported &&
                step_ptr->state.session.phase==FieldSessionPhase::ordinary_human_pass_confirmed &&
                !step_ptr->state.target_chooser &&
                step_ptr->state.session.ordinary_pass_recipient==expected_recip,
                step_ptr->diagnostic.empty()?"Multi-candidate target_chooser confirm failed":step_ptr->diagnostic.c_str());

            // Launch same-cell route3 pass via D70C -> prepare -> launch -> ordinary_pass_flight_arrival.
            direct_codecs_into(*scratch_ptr,step_ptr->state);
            step_into(*step_ptr,*scratch_ptr,{MatchInputKind::tick,scratch_ptr->last_sequence+1,0,0},mc);
            require(!step_ptr->unsupported && step_ptr->state.session.phase==FieldSessionPhase::direct_keeper_attack_ready,
                step_ptr->diagnostic.empty()?"Multi-candidate D70C failed":step_ptr->diagnostic.c_str());
            *alt_mc_ptr=mc;
            if(mode==MatchTimingMode::original_backed) {
                alt_mc_ptr->field_encounter_observation=FieldEncounterObservation{};
                alt_mc_ptr->field_encounter_observation->random_values=std::array<std::uint8_t,2>{11,22};
            }
            direct_codecs_into(*scratch_ptr,step_ptr->state);
            step_into(*step_ptr,*scratch_ptr,{MatchInputKind::tick,scratch_ptr->last_sequence+1,0,0},*alt_mc_ptr);
            require(!step_ptr->unsupported && step_ptr->state.session.phase==FieldSessionPhase::attack_prepared,
                "Same-cell pass preparation failed");
            if(mode==MatchTimingMode::original_backed) {
                mc.field_encounter_observation=FieldEncounterObservation{};
                mc.field_encounter_observation->position=AreaShotFlightPosition{17,211,0,0};
            }
            step_into(*step_ptr,step_ptr->state,{MatchInputKind::tick,step_ptr->state.last_sequence+1,0,0},mc);const auto& arrival=*step_ptr;
            require(!arrival.unsupported &&
                arrival.state.session.phase==FieldSessionPhase::ordinary_pass_flight_arrival &&
                arrival.events.size()==1 && arrival.events[0].presentation.id==24,
                arrival.diagnostic.empty()?"Same-cell direct pass did not arrive directly":arrival.diagnostic.c_str());
        }
        } catch(const std::exception& e) {
            throw std::runtime_error(std::string(stage)+": "+e.what());
        }
    }
}
void away_direct_keeper_pass_flight_bypasses_keeper_challenge() {
    auto c=std::make_unique<ShotContent>();dk_direct_rules_into(*c);
    auto full=std::make_unique<ShotContent>();dk_res_rules_into(*full,5);
    c->movement=full->movement;
    c->experience=full->experience;
    c->field_encounter_comparison=full->field_encounter_comparison;
    c->field_encounter_flow=full->field_encounter_flow;
    c->ai_pass_defense=AiPassDefenseContent{};
    c->ai_pass_defense->profile_rows.resize(118);
    c->ai_pass_defense->rows.resize(1);
    c->ai_pass_defense->rows[0].fill(0);
    c->ai_pass_defense->tackle_options.resize(118);
    c->ai_pass_defense->block_options.resize(118);
    c->attack.moves[1][0]={37,4,20,32};
    auto distance=std::make_unique<PassDistanceContent>();distance->values.fill(7);
    auto velocity=std::make_unique<BallVelocityContent>();velocity->quarter_wave.fill(256);
    auto source=std::make_unique<MatchRuntimeState>();
    auto tmp=std::make_unique<MatchRuntimeState>();
    auto mc=std::make_unique<MatchContent>();
    auto ack_mc=std::make_unique<MatchContent>();
    auto prep_mc=std::make_unique<MatchContent>();
    auto d70c=std::make_unique<MatchStepResult>();
    auto prep=std::make_unique<MatchStepResult>();
    auto launched=std::make_unique<MatchStepResult>();

    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}) {
        dk_direct_confirmed_into(*tmp,11,0,mode,*c);
        tmp->session.action->action=1;
        auto& f=tmp->session.current.field;
        const auto recipient=static_cast<std::uint8_t>(f.ball_owner==14?15:14);
        f.motion[field_motion_index(recipient)]={static_cast<std::uint16_t>(172u<<8),static_cast<std::uint16_t>(116u<<8),
            field_cell_at(172,116),0};
        tmp->session.area_ai_target=PhaseSessionState::AreaAiTarget{recipient,field_cell_at(172,116),0};
        runtime_cases::direct_codecs_into(*source,*tmp);

        *mc=MatchContent{};mc->data=*c;mc->pass_distance=*distance;mc->ball_velocity=*velocity;
        *ack_mc=*mc;
        if(mode==MatchTimingMode::original_backed) {
            ack_mc->field_encounter_observation=FieldEncounterObservation{};
            ack_mc->field_encounter_observation->presentation=FieldEncounterPresentation{0,0,std::uint8_t{1}};
        }
        runtime_cases::step_into(*d70c,*source,{MatchInputKind::presentation_complete,source->last_sequence+1,0,0},*ack_mc);
        require(!d70c->unsupported && d70c->state.session.phase==FieldSessionPhase::direct_keeper_attack_ready &&
            d70c->state.retained_defense_action==source->retained_defense_action,
            d70c->diagnostic.empty()?"Away direct pass ACK failed":d70c->diagnostic.c_str());
        *prep_mc=*mc;
        if(mode==MatchTimingMode::original_backed) {
            prep_mc->field_encounter_observation=FieldEncounterObservation{};
            prep_mc->field_encounter_observation->random_values=std::array<std::uint8_t,2>{19,53};
        }
        runtime_cases::direct_codecs_into(*tmp,d70c->state);
        runtime_cases::step_into(*prep,*tmp,{MatchInputKind::tick,d70c->state.last_sequence+1,0,0},*prep_mc);
        require(!prep->unsupported && prep->state.session.phase==FieldSessionPhase::attack_prepared,
            prep->diagnostic.empty()?"Away direct pass prepare failed":prep->diagnostic.c_str());
        runtime_cases::direct_codecs_into(*tmp,prep->state);
        runtime_cases::step_into(*launched,*tmp,{MatchInputKind::tick,tmp->last_sequence+1,0,0},*mc);
        require(!launched->unsupported &&
            launched->state.session.phase==FieldSessionPhase::ordinary_pass_flight_ready &&
            launched->events.size()==1 && launched->events[0].presentation.kind==ControlPresentationKind::script &&
            launched->events[0].presentation.id==24 &&
            launched->state.session.saved_ball_flight_flag==1 &&
            launched->state.session.current.field.selected_defenders==0 &&
            !launched->state.session.keeper_menu_action &&
            launched->state.retained_defense_action==tmp->retained_defense_action,
            launched->diagnostic.empty()?"Away direct pass failed 1E:DE52 bypass of 1A:8732":launched->diagnostic.c_str());
        runtime_cases::direct_codecs_into(*tmp,launched->state);
    }
}
void direct_keeper_story_shots_17_and_18_lifecycle() {
    auto c_ptr=std::make_unique<ShotContent>(runtime_cases::direct_keeper_inspection_rules());
    auto& c=*c_ptr;
    auto full_ptr=std::make_unique<ShotContent>(result_and_recovery_rules(5));
    const auto& full=*full_ptr;
    c.experience=full.experience;
    c.boundary_restart=full.boundary_restart;
    c.goal_area_keeper_cells=full.goal_area_keeper_cells;
    c.ai_area_choice->recipient_rows.resize(32);
    for(auto& row:c.ai_area_choice->recipient_rows)row.fill(24);
    c.attack.moves[0].resize(20);
    c.attack.moves[0][17]={43,7,60,24};
    c.attack.moves[0][18]={43,7,60,24};
    c.attack.skill_selectors[0]={17,18,3};

    auto st_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto sc_ptr=std::make_unique<ShotContent>();
    auto mc_ptr=std::make_unique<MatchContent>();
    auto alt_mc_ptr=std::make_unique<MatchContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();

    const auto make_story_inspected=[&](MatchRuntimeState& out_m,ShotContent& out_sc,
        MatchTimingMode mode,std::uint8_t raw_subtype,std::uint8_t flags448) {
        auto m=std::make_unique<MatchRuntimeState>(runtime_cases::direct_keeper_confirmed_source(0,0,mode,c));
        m->session.current.shared_recovery_flags=5;
        m->session.current.shared_recovery_timer=9;
        out_sc=c;
        auto rules_sp=std::make_shared<SpecialMoveContent>(*out_sc.special_moves);
        rules_sp->types[2].slots[0]={{raw_subtype,{},SpecialMovePredicateKind::always,{}}};
        validate_special_move_content(*rules_sp);
        out_sc.special_moves=rules_sp;
        m->session.special_move_context->flags448=flags448;
        direct_codecs_into(*m,*m);
        auto mc=std::make_unique<MatchContent>();mc->data=out_sc;
        auto res=std::make_unique<MatchStepResult>();
        step_into(*res,*m,{MatchInputKind::tick,m->last_sequence+1,0,0},*mc);
        step_into(*res,res->state,{MatchInputKind::tick,res->state.last_sequence+1,4,4},*mc);
        step_into(*res,res->state,{MatchInputKind::tick,res->state.last_sequence+1,128,128},*mc);
        step_into(*res,res->state,{MatchInputKind::tick,res->state.last_sequence+1,0,0},*mc);
        require(!res->unsupported && res->state.session.special_move_context->menu &&
            res->state.session.special_move_context->menu->stage==SpecialMoveMenuStage::inspected &&
            res->state.session.recovery->attack_subtype==raw_subtype,
            res->diagnostic.empty()?"Failed to inspect story subtype":res->diagnostic.c_str());
        direct_codecs_into(out_m,res->state);
    };

    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}) {
        // 1. Special 17 clears 0449/044A -> normalized -> proceeds to 1A:8732 direct_keeper_attack_ready.
        {
            make_story_inspected(*st_ptr,*sc_ptr,mode,17,0);
            *mc_ptr=MatchContent{};mc_ptr->data=*sc_ptr;auto& mc=*mc_ptr;
            step_into(*step_ptr,*st_ptr,{MatchInputKind::tick,st_ptr->last_sequence+1,0,0},mc);
            require(!step_ptr->unsupported && step_ptr->events.empty() &&
                step_ptr->state.session.current.shared_recovery_flags==0 &&
                step_ptr->state.session.current.shared_recovery_timer==0 &&
                step_ptr->state.session.special_move_context->menu &&
                step_ptr->state.session.special_move_context->menu->stage==SpecialMoveMenuStage::normalized,
                step_ptr->diagnostic.empty()?"Story 17 did not zero 0449/044A":step_ptr->diagnostic.c_str());
            if(mode==MatchTimingMode::original_backed) {
                mc.field_encounter_observation=FieldEncounterObservation{};
                mc.field_encounter_observation->presentation=FieldEncounterPresentation{0,0,std::uint8_t{1}};
            }
            direct_codecs_into(*scratch_ptr,step_ptr->state);
            step_into(*step_ptr,*scratch_ptr,{MatchInputKind::presentation_complete,scratch_ptr->last_sequence+1,0,0},mc);
            require(!step_ptr->unsupported && step_ptr->state.session.phase==FieldSessionPhase::direct_keeper_attack_ready,
                step_ptr->diagnostic.empty()?"Story 17 did not enter direct_keeper_attack_ready":step_ptr->diagnostic.c_str());
        }

        // 2. Story 18 fresh (flags448 == 0): emits script 70 -> story_pending -> story_prepared -> goal_celebration_pending (script 48) -> restart_options.
        {
            make_story_inspected(*st_ptr,*sc_ptr,mode,18,0);
            *mc_ptr=MatchContent{};mc_ptr->data=*sc_ptr;const auto& mc=*mc_ptr;
            step_into(*step_ptr,*st_ptr,{MatchInputKind::tick,st_ptr->last_sequence+1,0,0},mc);
            require(!step_ptr->unsupported && step_ptr->events.size()==1 &&
                step_ptr->events[0].presentation.kind==ControlPresentationKind::script &&
                step_ptr->events[0].presentation.id==70 &&
                step_ptr->state.session.current.clock.ball_mode==0 &&
                step_ptr->state.session.special_move_context->flags448==1 &&
                step_ptr->state.session.special_move_context->menu &&
                step_ptr->state.session.special_move_context->menu->stage==SpecialMoveMenuStage::story_pending,
                step_ptr->diagnostic.empty()?"Fresh story 18 did not emit script 70 / story_pending":step_ptr->diagnostic.c_str());
            *alt_mc_ptr=mc;
            if(mode==MatchTimingMode::original_backed) {
                alt_mc_ptr->field_encounter_observation=FieldEncounterObservation{};
                alt_mc_ptr->field_encounter_observation->random_values=std::array<std::uint8_t,2>{41,83};
            }
            direct_codecs_into(*scratch_ptr,step_ptr->state);
            step_into(*step_ptr,*scratch_ptr,{MatchInputKind::tick,scratch_ptr->last_sequence+1,0,0},*alt_mc_ptr);
            require(!step_ptr->unsupported && step_ptr->state.session.special_move_context->menu &&
                step_ptr->state.session.special_move_context->menu->stage==SpecialMoveMenuStage::story_prepared,
                step_ptr->diagnostic.empty()?"Fresh story 18 failed story_prepared":step_ptr->diagnostic.c_str());
            direct_codecs_into(*scratch_ptr,step_ptr->state);
            const auto old_score=scratch_ptr->session.score->left_goals;
            step_into(*step_ptr,*scratch_ptr,{MatchInputKind::tick,scratch_ptr->last_sequence+1,0,0},mc);
            require(!step_ptr->unsupported && step_ptr->state.session.phase==FieldSessionPhase::goal_celebration_pending &&
                !is_classic_direct_keeper_result(step_ptr->state.session) &&
                step_ptr->events.size()==1 && step_ptr->events[0].presentation.kind==ControlPresentationKind::script &&
                step_ptr->events[0].presentation.id==48 &&
                step_ptr->state.session.score->left_goals==old_score+1 &&
                step_ptr->state.session.boundary_restart && step_ptr->state.session.boundary_restart->scored_goal,
                step_ptr->diagnostic.empty()?"Fresh story 18 failed register_session_scripted_goal":step_ptr->diagnostic.c_str());
            direct_codecs_into(*scratch_ptr,step_ptr->state);
            *alt_mc_ptr=mc;
            if(mode==MatchTimingMode::original_backed) {
                alt_mc_ptr->boundary_restart_observation=BoundaryRestartObservation{};
                alt_mc_ptr->boundary_restart_observation->presentation=BoundaryRestartPresentation{0,0,std::uint8_t{1}};
            }
            step_into(*step_ptr,*scratch_ptr,
                {MatchInputKind::presentation_complete,scratch_ptr->last_sequence+1,0,0},*alt_mc_ptr);
            require(!step_ptr->unsupported && step_ptr->state.session.phase==FieldSessionPhase::restart_options,
                step_ptr->diagnostic.empty()?"Story 18 goal celebration did not route to boundary_restart":step_ptr->diagnostic.c_str());
            direct_codecs_into(*scratch_ptr,step_ptr->state);
        }

        // 3. Story 18 repeat (flags448 == 1): skips script 70 and enters normal GK challenge ready.
        {
            make_story_inspected(*st_ptr,*sc_ptr,mode,18,1);
            *mc_ptr=MatchContent{};mc_ptr->data=*sc_ptr;auto& mc=*mc_ptr;
            step_into(*step_ptr,*st_ptr,{MatchInputKind::tick,st_ptr->last_sequence+1,0,0},mc);
            require(!step_ptr->unsupported && step_ptr->events.empty() &&
                step_ptr->state.session.special_move_context->menu &&
                step_ptr->state.session.special_move_context->menu->stage==SpecialMoveMenuStage::normalized,
                step_ptr->diagnostic.empty()?"Repeat story 18 did not normalize without script 70":step_ptr->diagnostic.c_str());
            if(mode==MatchTimingMode::original_backed) {
                mc.field_encounter_observation=FieldEncounterObservation{};
                mc.field_encounter_observation->presentation=FieldEncounterPresentation{0,0,std::uint8_t{1}};
            }
            direct_codecs_into(*scratch_ptr,step_ptr->state);
            step_into(*step_ptr,*scratch_ptr,
                {MatchInputKind::presentation_complete,scratch_ptr->last_sequence+1,0,0},mc);
            require(!step_ptr->unsupported && step_ptr->state.session.phase==FieldSessionPhase::direct_keeper_attack_ready,
                step_ptr->diagnostic.empty()?"Repeat story 18 did not reach direct_keeper_attack_ready":step_ptr->diagnostic.c_str());
        }
    }
}
void home_route2_action6_five_defenders_clearance() {
    auto c_ptr=std::make_unique<ShotContent>();dk_res_rules_into(*c_ptr,5);auto& c=*c_ptr;
    c.area_attack6=FieldDefenseContent{};
    c.area_attack6->skill_selectors[0]={255,1,1};
    c.area_attack6->moves[0]={{0,7,80,0},{252,14,0,0}};
    c.area_attack6->strength_curve.fill(10);
    c.capture_clearance=CaptureClearanceContent{};
    for(auto& pair:c.capture_clearance->destinations)pair={76,84};
    c.capture_clearance->distance_adjustment=4;
    c.home_area_defense_profile_rows=std::vector<std::uint8_t>(20,std::uint8_t{0});
    c.ai_pass_defense=AiPassDefenseContent{};
    c.ai_pass_defense->rows.resize(1);
    c.ai_pass_defense->rows[0].fill(0); // candidate 0 -> action 5 (skip)
    c.ai_area_choice=AiAreaChoiceContent{};
    c.ai_area_choice->cells[0]={static_cast<std::uint8_t>(((72u-48u)/8u)*12u+(112u-80u)/8u),0};

    auto distance_ptr=std::make_unique<PassDistanceContent>();distance_ptr->values.fill(7);
    auto velocity_ptr=std::make_unique<BallVelocityContent>();velocity_ptr->quarter_wave.fill(256);

    auto m_ptr=std::make_unique<MatchRuntimeState>();auto& m=*m_ptr;
    m.mode=MatchTimingMode::provisional_demo;m.demo_rng=1565946979u;m.random_values_known=false;
    m.retained_defense_action=std::uint8_t{1};m.ball_fraction=MatchBallFraction{0,0};
    auto& s=m.session;
    s.phase=FieldSessionPhase::attack_choice_pending;
    s.lifecycle=ClassicMatchLifecycleContext{};
    s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{6,2,227,12,1,0,0,4};
    s.recovery=RecoveryContext{0,0,1,2,0,0};
    s.control=ControlContext{10,0,4,128,0,7,3};
    s.scheduling=SchedulingContext{};s.scheduling->selected_ids={12,13,14,15,16};
    s.experience=ExperienceState{};s.score=MatchScoreContext{2,1,4};
    s.keeper_area=KeeperAreaContext{255};
    s.current.clock={1,1,128,0,0};
    auto& f=s.current.field;
    f.side=0;f.ball_owner=1;f.ball_x=72;f.ball_y=112;f.ball_cell=field_cell_at(72,112);
    f.selected_defenders=5;
    for(auto& p:f.roster)p={2,0,300};
    for(auto& p:f.motion){p.x=128u<<8;p.y=128u<<8;p.status=0;}
    f.motion[field_motion_index(1)]={static_cast<std::uint16_t>(72u<<8),static_cast<std::uint16_t>(112u<<8),0};
    m.last_sequence=2105;project_field_random_memory(f,m.random_memory);

    auto mc_ptr=std::make_unique<MatchContent>();
    mc_ptr->data=c;mc_ptr->pass_distance=*distance_ptr;mc_ptr->ball_velocity=*velocity_ptr;
    auto step_ptr=std::make_unique<MatchStepResult>();
    step_into(*step_ptr,m,{MatchInputKind::tick,m.last_sequence+1,0,0},*mc_ptr);
    require(!step_ptr->unsupported && step_ptr->state.session.phase==FieldSessionPhase::keeper_area_attack_prepared &&
        step_ptr->state.session.current.field.selected_defenders==5 &&
        step_ptr->state.session.human_defense_choices &&
        step_ptr->state.session.human_defense_choices->actions[4]==5 &&
        step_ptr->state.session.area_defense &&
        step_ptr->state.session.area_defense->actions[3]==5,
        step_ptr->diagnostic.empty()?"5-defender own-area clearance failed to prepare phase 79":step_ptr->diagnostic.c_str());
    auto rt_ptr=std::make_unique<MatchRuntimeState>();
    direct_codecs_into(*rt_ptr,step_ptr->state);
}
}

int main() {
    const std::pair<const char*,void(*)()> tests[]{
        {"keeper_preparation",keeper_runtime::keeper_preparation_is_numeric_and_charges_only_its_owning_keeper},
        {"keeper_comparison",keeper_runtime::comparison_consumes_physical_distance_without_wait_reward_or_power_loss},
        {"comparison_observations",keeper_runtime::current_sample_and_distance_knownness_are_independent_atomic_requirements},
        {"postcheck_pending",keeper_runtime::postcheck_runs_once_without_content_and_stops_before_script10_ack},
        {"outlet_592_to_574",keeper_runtime::outlet_pending_592_acknowledges_to_574_and_resumes_flight},
        {"direct_recovery_616",keeper_runtime::direct_recovery_616_closes_out_of_play_area_and_control_from_all_origins},
        {"outlet_593_boundary1",keeper_runtime::outlet_593_to_592_to_574_and_flight},
        {"foul_617_boundary3",keeper_runtime::foul_617_to_route5_choice_preserving_direct_history},
        {"goal_59_boundary2",keeper_runtime::goal_59_boundary2_enforces_options_route_without_fabricating_decision},
        {"handoff_recovery_v6r6",keeper_runtime::handoff_ball_recovery_v6r6_and_outside_goal_area_runtime},
        {"script12_op1_862a",keeper_runtime::script12_op1_862a_resets_ball_edge_preserving_05fe_while_op2_keeps_xy},
        {"home_route2_keeper_area_prepared",keeper_runtime::home_own_goal_area_prepared_route2_opens_via_general_field_runtime},
        {"home_route2_menu_poll_and_dispatch",keeper_runtime::home_own_goal_area_menu_route2_polls_and_dispatches_generally},
        {"opponent_area_pass_flight",keeper_runtime::opponent_area_pass_flight_via_general_field_runtime},
        {"home_route2_action6_clearance_guard",keeper_runtime::home_route2_action6_clearance_skips_special_catalog_atomically},
        {"home_route2_action6_parity",keeper_runtime::home_route2_action6_energy_defender_and_race_parity},
        {"away_area_action6_runtime",keeper_runtime::away_area_action6_race_recovery_and_control_runtime},
        {"away_route2_area_menu",keeper_runtime::away_own_goal_area_route2_opens_and_completes_defense_menu},
        {"unopposed_43d_guard",keeper_runtime::unopposed_area_shot_retained_defense_action_guard},
        {"area_recovered_owner_95",keeper_runtime::keeper_area_recovered_owner_routes_inside_and_outside_goal_area},
        {"control_added_time_14",keeper_runtime::control_added_time_resumes_to_field_round_pending_under_lifecycle},
        {"restart_delivery_546",keeper_runtime::boundary_restart_delivery_ready_consumes_retained_062b_and_fractions},
        {"lifecycle_043d_retention",keeper_runtime::lifecycle_retains_physical_043d_across_control_and_keeper_event},
        {"loose_shot_flight_494",keeper_runtime::loose_shot_defended_arrival_enters_flight_contact_494},
        {"flight_contact_494_clears_043d",keeper_runtime::flight_contact_494_clears_stale_keeper_menu_action},
        {"keeper_event_598_oob",keeper_runtime::keeper_event_projected_598_oob_dispatches_caller_mode_1},
        {"keeper_event_field_oob",keeper_runtime::keeper_event_field_pending_oob_dispatches_caller_mode_0},
        {"submodule_period_end_routing",keeper_runtime::submodule_period_end_routes_to_classic_period_runtime},
        {"retained_043d_menu_sync",keeper_runtime::retained_defense_action_syncs_stale_keeper_menu_action},
        {"mr_pre_hoisted_period_dispatch",keeper_runtime::mr_pre_hoisted_legacy_period_dispatch},
        {"route3_pass_menu_cancel_denial_and_target_flight",keeper_runtime::route3_directions_and_pass_menu_cancel_denial_and_target_flight},
        {"away_direct_keeper_pass_flight_bypasses_keeper_challenge",keeper_runtime::away_direct_keeper_pass_flight_bypasses_keeper_challenge},
        {"direct_keeper_story_shots_17_and_18_lifecycle",keeper_runtime::direct_keeper_story_shots_17_and_18_lifecycle},
        {"home_route2_action6_five_defenders_clearance",keeper_runtime::home_route2_action6_five_defenders_clearance}};
    unsigned failed=0;
    for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
