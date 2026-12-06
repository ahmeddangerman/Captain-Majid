#define main captain_embedded_opponent_area_unit_main
#include "opponent_area_shot_session_tests.cpp"
#undef main
#include "captain/match_client.hpp"
#include "captain/classic_area_dribble_session.hpp"
#include "captain/classic_control_history.hpp"
#include "captain/classic_direct_keeper_session.hpp"
#include "captain/control_input.hpp"
#include "captain/special_move_phase.hpp"
#include "captain/classic_wait_scheduler.hpp"

namespace runtime_cases {
using namespace captain;
const MatchContentIdentity identity=match_content_identity("synthetic-away-area-runtime",{},{});
std::string saved(const MatchRuntimeState& state) {
    std::ostringstream out(std::ios::binary);write_match_save(out,state,identity);return out.str();
}
MatchRuntimeState restored(const MatchRuntimeState& state) {
    const auto raw=saved(state);std::istringstream input(raw,std::ios::binary);
    auto out=load_match_save(input,identity);require(saved(out)==raw,"Away event reload changed bytes");return out;
}
MatchRuntimeState source(bool acknowledgement) {
    MatchRuntimeState state{};state.session=event_source(acknowledgement);
    state.mode=MatchTimingMode::original_backed;state.random_values_known=true;
    state.retained_defense_action=std::uint8_t{8};state.ball_fraction=MatchBallFraction{17,211};
    state.action5_projection=MatchAction5Projection{0,250,240};return state;
}
MatchContent content(bool acknowledgement) {
    MatchContent c{};c.data=lifecycle_content();c.ball_velocity=event_velocity();
    c.data->field_encounter_comparison=FieldEncounterComparisonContent{};
    c.data->field_encounter_flow=FieldEncounterFlowContent{};
    c.field_encounter_observation=FieldEncounterObservation{};
    if(acknowledgement)c.field_encounter_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{1}};
    return c;
}
MatchRuntimeState project(const MatchRuntimeState& state,const MatchContent& c) {
    const auto before=saved(state);const auto input=client_input(state,0,0);
    const auto result=step_match(state,input,c);
    require(!result.unsupported,result.diagnostic.empty()?"Away event runtime was unsupported":result.diagnostic.c_str());
    require(result.state.session.phase==FieldSessionPhase::keeper_event_projected &&
        result.state.session.current.field.ball_x==94 && result.state.session.current.field.ball_y==145 &&
        result.state.session.current.field.ball_cell==41 && result.state.ball_fraction->x==17 &&
        result.state.ball_fraction->y==211 && result.state.action5_projection->direction==0 &&
        result.state.action5_projection->x_fraction==250 && result.state.action5_projection->y_fraction==240 &&
        result.state.last_sequence==input.sequence && saved(state)==before,
        "Runtime confused retained velocity with ball fractions, recomputed the cell or mutated its source");
    return restored(result.state);
}
void source_into(MatchRuntimeState& out,bool acknowledgement){out=source(acknowledgement);}
void content_into(MatchContent& out,bool acknowledgement){out=content(acknowledgement);}
void restore_into(MatchRuntimeState& out,const MatchRuntimeState& state){out=restored(state);}
void project_into(MatchRuntimeState& out,const MatchRuntimeState& state,const MatchContent& c){out=project(state,c);}
void step_into(MatchStepResult& out,const MatchRuntimeState& state,const MatchInput& input,const MatchContent& c){
    out=step_match(state,input,c);
}
void lifecycle_attack_into(PhaseSessionState& out,std::uint8_t action){out=lifecycle_attack_continuation(action);}
void ack_opp_area_into(PhaseSessionState& out,const PhaseSessionState& s,const ShotContent& rules){
    out=acknowledge_opponent_area_shot_attack(s,{},rules).state;
}
void prep_area_dribble_into(PhaseSessionState& out,const PhaseSessionState& s,const FieldEncounterPresentation& p){
    out=prepare_classic_area_dribble_control(s,p).state;
}
void poll_control_into(PhaseSessionState& out,const PhaseSessionState& s,
    const FieldPlayerProfiles& sk,const FieldPhaseContent& mv){
    out=poll_session_control(s,0,0,sk,mv,ControlMovementContent{}).state;
}
void load_phase_into(PhaseSessionState& out,std::istream& input){out=load_phase_session(input);}
void open_direct_menu_into(PhaseSessionState& out,const PhaseSessionState& s,
    const ClassicDirectKeeperMenuContent& menu,const FieldEncounterPresentation& p){
    out=open_classic_direct_keeper_menu(s,menu,p).state;
}
void physical_cache_survives_general_lifecycle_saves() {
    for(bool ack:{false,true}) {
        auto state=source(ack);state=restored(state);
        require(state.action5_projection->x_fraction==250 && state.action5_projection->y_fraction==240,
            "Lifecycle save lost independently known physical velocity LOW bytes");
    }
}
void both_event_roles_use_real_client_input_and_current_runtime() {
    for(bool ack:{false,true}) {
        const auto state=restored(source(ack));const auto input=client_input(state,0,0);
        require(input.kind==(ack?MatchInputKind::presentation_complete:MatchInputKind::tick) && !input.held && !input.pressed,
            "Client mapped the keeper event to the wrong acknowledgement or buttons");
        const auto out=project(state,content(ack));
        require(out.session.control->display_parameter==(ack?0u:109u) &&
            out.session.experience->totals[10]==(ack?0x01a5u:0x55a5u),
            "Runtime invented a skipped66 presentation or lost actual66 writes");
    }
}
void strict_missing_or_unconsumed_inputs_and_replays_are_atomic() {
    auto state=std::make_unique<MatchRuntimeState>();
    auto input=std::make_unique<MatchRuntimeState>();
    auto scratch=std::make_unique<MatchRuntimeState>();
    auto c_ptr=std::make_unique<MatchContent>();
    auto data_ptr=std::make_unique<MatchContent>();
    auto rejected=std::make_unique<MatchStepResult>();
    for(bool ack:{false,true}) {
        source_into(*scratch,ack);restore_into(*state,*scratch);
        content_into(*c_ptr,ack);const auto& c=*c_ptr;project_into(*scratch,*state,c);
        for(unsigned which=0;which<5;++which) {
            *input=*state;*data_ptr=c;auto& data=*data_ptr;auto event=client_input(*input,0,0);
            if(which==0)input->action5_projection.reset();
            if(which==1)data.ball_velocity.reset();
            if(which==2)event.kind=ack?MatchInputKind::tick:MatchInputKind::presentation_complete;
            if(which==3)event.sequence=input->last_sequence;
            if(which==4) {
                if(ack)data.field_encounter_observation->presentation.reset();
                else data.field_encounter_observation->presentation=FieldEncounterPresentation{};
            }
            const auto before=saved(*input);step_into(*rejected,*input,event,data);
            require(rejected->unsupported.has_value() && saved(rejected->state)==before && saved(*input)==before,
                "Missing, contradictory or stale event inputs changed state or were accepted");
        }
    }
}
void field_encounters_retain_physical_cache_and_reject_logical_pass_adapters() {
    MatchRuntimeState state{};state.mode=MatchTimingMode::original_backed;state.random_values_known=true;
    auto& s=state.session;s.phase=FieldSessionPhase::field_attack_prepared;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{};s.action->action=2;s.control=ControlContext{};s.control->controlled_player=1;
    s.recovery=RecoveryContext{};s.recovery->ball_variant=2;s.scheduling=SchedulingContext{};
    s.scheduling->selected_ids={1,4,0,0,0};s.experience=ExperienceState{};s.score=MatchScoreContext{};
    s.current.clock.remaining=137;s.current.field.side=11;s.current.field.ball_owner=17;
    s.current.field.ball_x=100;s.current.field.ball_y=120;s.current.field.ball_cell=field_cell_at(100,120);
    s.current.field.selected_defenders=2;s.area_defender_cursor=5;s.area_sequence_result=3;
    for(auto& player:s.current.field.roster)player={4,0,400};
    for(auto& player:s.current.field.motion){player.x=100u<<8;player.y=120u<<8;}
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={0,2,255,255,255};
    state.retained_defense_action=std::uint8_t{2};state.ball_fraction=MatchBallFraction{17,211};
    state.action5_projection=MatchAction5Projection{77,182,238};
    const auto out=restored(state);
    require(out.action5_projection->direction==77 && out.action5_projection->x_fraction==182 &&
        out.action5_projection->y_fraction==238,"Field save discarded independently retained velocity bytes");
    auto bad=state;bad.target_chooser=MatchTargetChooser{};rejects([&]{(void)saved(bad);});
    bad=state;bad.pass_trajectory=BallTrajectoryContext{};rejects([&]{(void)saved(bad);});
}
void lifecycle_content_into(ShotContent& out){out=lifecycle_content();}
void action4_control_consumes_actual_e233_observation_without_clock_rng_or_movement() {
    auto s=std::make_unique<PhaseSessionState>();
    auto pending=std::make_unique<PhaseSessionState>();
    auto rules_ptr=std::make_unique<ShotContent>();
    auto data_ptr=std::make_unique<MatchContent>();
    auto alt_data_ptr=std::make_unique<MatchContent>();
    auto state_ptr=std::make_unique<MatchRuntimeState>();
    auto result_ptr=std::make_unique<MatchStepResult>();
    auto out_ptr=std::make_unique<MatchRuntimeState>();
    auto rejected_ptr=std::make_unique<MatchStepResult>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}) {
        lifecycle_attack_into(*s,4);s->keeper_menu_action=std::uint8_t{3};
        s->area_defense->actions[0]=3;s->area_defense->actions[1]=3;
        s->human_defense_choices->actions[0]=3;s->human_defense_choices->actions[1]=3;
        lifecycle_content_into(*rules_ptr);auto& rules=*rules_ptr;rules.contact->field_elapsed.fill(0);
        ack_opp_area_into(*pending,*s,rules);
        require(pending->phase==FieldSessionPhase::area_action4_control_pending,"Synthetic dribble did not take actual unfiltered E0DF caller");
        *state_ptr=MatchRuntimeState{};auto& state=*state_ptr;
        state.session=*pending;state.mode=mode;
        state.demo_rng=mode==MatchTimingMode::provisional_demo?3u:0u;state.random_values_known=false;
        state.retained_defense_action=std::uint8_t{3};state.ball_fraction=MatchBallFraction{17,211};
        restore_into(state,state);
        *data_ptr=MatchContent{};auto& data=*data_ptr;
        data.data=rules;data.data->field_encounter_comparison=FieldEncounterComparisonContent{};
        data.data->field_encounter_flow=FieldEncounterFlowContent{};
        data.field_encounter_observation=FieldEncounterObservation{};
        data.field_encounter_observation->presentation=FieldEncounterPresentation{0,0,std::uint8_t{1}};
        require(is_placeholder_presentation_pending(state.session),"Actual action4 E233 boundary is not exposed to the host presenter");
        const auto input=client_input(state,0,0,true);
        require(input.kind==MatchInputKind::presentation_complete,"Action4 client did not select its coalesced E233 acknowledgement");
        const auto before=saved(state);step_into(*result_ptr,state,input,data);
        const auto& result=*result_ptr;
        require(!result.unsupported,result.diagnostic.empty()?"Action4 control runtime unsupported":result.diagnostic.c_str());
        restore_into(*out_ptr,result.state);const auto& out=*out_ptr;
        require(out.session.phase==FieldSessionPhase::control_ready && !out.session.current.field.selected_defenders &&
            out.session.scheduling->selected_ids==state.session.scheduling->selected_ids &&
            out.session.human_defense_choices->actions==state.session.human_defense_choices->actions &&
            out.session.human_defense_choices->subtypes==state.session.human_defense_choices->subtypes &&
            out.retained_defense_action==3 && out.session.keeper_menu_action==3 &&
            out.session.action->action==4 && out.session.action->menu_route==1 &&
            out.session.area_defender_cursor==state.session.area_defender_cursor &&
            out.session.area_sequence_result==state.session.area_sequence_result &&
            out.session.current.clock.remaining==state.session.current.clock.remaining &&
            out.demo_rng==state.demo_rng && out.session.current.field.random_first==state.session.current.field.random_first &&
            out.session.current.field.random_second==state.session.current.field.random_second &&
            !out.session.control->motion_requested && out.session.control->display_parameter==2 && saved(state)==before,
            "E233 changed action/history/RNG/clock or lost its actual final observed control fields");
        for(unsigned n=0;n<state.session.current.field.motion.size();++n)require(
            out.session.current.field.motion[n].x==state.session.current.field.motion[n].x &&
            out.session.current.field.motion[n].y==state.session.current.field.motion[n].y &&
            out.session.current.field.motion[n].status==state.session.current.field.motion[n].status,
            "Action4 runtime repeated C606 movement at its direct control entry");
        if(mode==MatchTimingMode::original_backed) {
            *alt_data_ptr=data;alt_data_ptr->field_encounter_observation->presentation.reset();
            step_into(*rejected_ptr,state,input,*alt_data_ptr);
            require(rejected_ptr->unsupported && saved(rejected_ptr->state)==before,"Strict E233 invented its coalesced observation");
        }
        *alt_data_ptr=data;alt_data_ptr->field_encounter_observation->presentation->effect_random_first=std::uint8_t{0};
        step_into(*rejected_ptr,state,input,*alt_data_ptr);
        require(rejected_ptr->unsupported && saved(rejected_ptr->state)==before,"E233 consumed an unowned effect callback sample");
    }
}
void action4_control_keeps_independent_history_without_an_inner_menu_view() {
    auto s=std::make_unique<PhaseSessionState>();
    auto pending=std::make_unique<PhaseSessionState>();
    auto rules_ptr=std::make_unique<ShotContent>();
    auto data_ptr=std::make_unique<MatchContent>();
    auto state_ptr=std::make_unique<MatchRuntimeState>();
    auto result_ptr=std::make_unique<MatchStepResult>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto out_ptr=std::make_unique<MatchRuntimeState>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto physical:std::array<std::optional<std::uint8_t>,3>{{std::nullopt,std::uint8_t{1},std::uint8_t{3}}}) {
        lifecycle_content_into(*rules_ptr);auto& rules=*rules_ptr;rules.contact->field_elapsed.fill(0);
        lifecycle_attack_into(*s,4);
        s->keeper_menu_action=std::uint8_t{3};
        s->area_defense->actions[0]=s->area_defense->actions[1]=3;
        s->human_defense_choices->actions[0]=s->human_defense_choices->actions[1]=3;
        ack_opp_area_into(*pending,*s,rules);
        require(pending->phase==FieldSessionPhase::area_action4_control_pending,"History case did not enter103");
        pending->keeper_menu_action.reset();
        *state_ptr=MatchRuntimeState{};auto& state=*state_ptr;
        state.session=*pending;state.mode=mode;
        state.demo_rng=mode==MatchTimingMode::provisional_demo?3u:0u;
        state.random_values_known=false;state.retained_defense_action=physical;
        state.ball_fraction=MatchBallFraction{17,211};restore_into(state,state);
        const auto before=saved(state);
        *data_ptr=MatchContent{};auto& data=*data_ptr;
        data.data=rules;data.data->field_encounter_comparison=FieldEncounterComparisonContent{};
        data.data->field_encounter_flow=FieldEncounterFlowContent{};
        data.field_encounter_observation=FieldEncounterObservation{};
        data.field_encounter_observation->presentation=FieldEncounterPresentation{0,0,std::uint8_t{1}};
        step_into(*result_ptr,state,client_input(state,0,0,true),data);
        const auto& result=*result_ptr;
        require(!result.unsupported,"Independent043D control return was unsupported");
        require(result.state.session.phase==FieldSessionPhase::control_ready &&
            !result.state.session.keeper_menu_action && result.state.retained_defense_action==physical,
            "E0DF/E233 manufactured a menu view or changed physical043D knownness");
        std::ostringstream phase(std::ios::binary);write_phase_session(phase,result.state.session);
        std::istringstream phase_input(phase.str(),std::ios::binary);
        *scratch_ptr=result.state;load_phase_into(scratch_ptr->session,phase_input);
        restore_into(*out_ptr,*scratch_ptr);const auto& out=*out_ptr;
        require(saved(out)==saved(result.state) && out.retained_defense_action==physical &&
            !out.session.keeper_menu_action && saved(state)==before,
            "Independent history changed through both codecs or mutated its source");
        *scratch_ptr=out;scratch_ptr->session.keeper_menu_action=std::uint8_t{2};
        rejects([&]{(void)saved(*scratch_ptr);});
        *scratch_ptr=out;scratch_ptr->session.keeper_menu_action=std::uint8_t{3};
        scratch_ptr->retained_defense_action=std::uint8_t{1};
        rejects([&]{(void)saved(*scratch_ptr);});
    }
}
void action4_goal_box_clock_preserves_independently_known_ball_fraction() {
    auto s_ptr=std::make_unique<PhaseSessionState>();
    auto rules_ptr=std::make_unique<ShotContent>();
    auto content_ptr=std::make_unique<MatchContent>();
    auto missing_ptr=std::make_unique<MatchContent>();
    auto state_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto rejected_ptr=std::make_unique<MatchStepResult>();
    auto advanced_ptr=std::make_unique<MatchStepResult>();
    for(const bool known:{false,true}) {
        lifecycle_content_into(*rules_ptr);auto& rules=*rules_ptr;
        rules.contact->field_elapsed.fill(0);rules.world_step=WorldStepContent{};
        lifecycle_attack_into(*s_ptr,4);
        s_ptr->keeper_menu_action=std::uint8_t{3};
        s_ptr->area_defense->actions[0]=s_ptr->area_defense->actions[1]=3;
        s_ptr->human_defense_choices->actions[0]=s_ptr->human_defense_choices->actions[1]=3;
        ack_opp_area_into(*s_ptr,*s_ptr,rules);
        prep_area_dribble_into(*s_ptr,*s_ptr,FieldEncounterPresentation{0,0,std::uint8_t{1}});
        auto& s=*s_ptr;
        s.phase=FieldSessionPhase::control_clock_pending;s.kickoff_formation=KickoffFormationContext{{132,132}};
        s.current.field.ball_x=52;s.current.field.ball_y=127;s.current.field.ball_cell=field_cell_at(52,127);
        s.control->last_carrier_cell=s.current.field.ball_cell;s.keeper_menu_action.reset();
        *state_ptr=MatchRuntimeState{};auto& state=*state_ptr;
        state.session=s;state.mode=MatchTimingMode::provisional_demo;
        state.demo_rng=3;state.retained_defense_action=std::uint8_t{1};
        if(known)state.ball_fraction=MatchBallFraction{17,211};restore_into(state,state);
        *content_ptr=MatchContent{};content_ptr->data=rules;const auto& content=*content_ptr;
        const auto before=saved(state);const auto input=client_input(state,0,0);
        require(input.kind==MatchInputKind::tick,"Goal-box clock did not request its public numeric tick");
        *missing_ptr=content;missing_ptr->data->world_step.reset();
        step_into(*rejected_ptr,state,input,*missing_ptr);
        require(rejected_ptr->unsupported && saved(rejected_ptr->state)==before && saved(state)==before,
            "Missing goal-box clock content changed its source");
        step_into(*advanced_ptr,state,input,content);
        const auto& advanced=*advanced_ptr;
        require(!advanced.unsupported,advanced.diagnostic.empty()?"Goal-box public clock was rejected":advanced.diagnostic.c_str());
        const auto& out=advanced.state;
        require(out.session.phase==FieldSessionPhase::goal_area_action && out.ball_fraction.has_value()==known &&
            (!known || (out.ball_fraction->x==17 && out.ball_fraction->y==211)) &&
            out.retained_defense_action==1 && !out.session.keeper_menu_action &&
            out.session.current.clock.remaining+1u==state.session.current.clock.remaining &&
            out.session.scheduling->selected_ids==state.session.scheduling->selected_ids &&
            out.session.human_defense_choices->actions==state.session.human_defense_choices->actions &&
            out.session.human_defense_choices->subtypes==state.session.human_defense_choices->subtypes &&
            out.session.area_defender_cursor==state.session.area_defender_cursor &&
            out.session.area_sequence_result==state.session.area_sequence_result && saved(state)==before,
            "Goal-box clock discarded or invented ball LOW/043D/history before a direct-keeper writer");
        restore_into(*scratch_ptr,out);
    }
}
MatchRuntimeState direct_keeper_prefix_source(std::uint8_t side,std::uint8_t slot,
    MatchTimingMode mode,bool known_low) {
    auto rules=lifecycle_content();rules.contact->field_elapsed.fill(0);
    auto state=std::make_unique<MatchRuntimeState>();
    auto& s=state->session;
    s=lifecycle_attack_continuation(4);s.keeper_menu_action=std::uint8_t{3};
    s.area_defense->actions[0]=s.area_defense->actions[1]=3;
    s.human_defense_choices->actions[0]=s.human_defense_choices->actions[1]=3;
    s=acknowledge_opponent_area_shot_attack(s,{},rules).state;
    s=prepare_classic_area_dribble_control(s,FieldEncounterPresentation{0,0,std::uint8_t{1}}).state;
    // Declare an independent actual E27D-return input, not a simulated clock
    // or a direct-keeper result. Only the subsequent public tick owns86F6.
    s.phase=FieldSessionPhase::goal_area_action;s.current.clock.ball_mode=0;s.current.clock.script_flags=0;
    auto& f=s.current.field;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+slot);
    f.ball_x=side?52:204;f.ball_y=127;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
    f.selected_defenders=0;f.random_first=173;f.random_second=211;
    f.keepers[side?0u:1u].stun=0;
    auto& owner=f.motion[field_motion_index(f.ball_owner)];
    owner.x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|17u);
    owner.y=static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|211u);
    s.control->controlled_player=3;s.control->facing=side?0:64;
    s.scheduling->selected_ids={250,1,2,177,99};s.area_defender_cursor=216;s.area_sequence_result=93;
    s.human_defense_choices->actions={4,3,255,244,6};s.human_defense_choices->subtypes={255,128,127,0,83};
    if(s.area_defense)for(unsigned i=0;i<4;++i) {
        s.area_defense->actions[i]=s.human_defense_choices->actions[i];
        s.area_defense->subtypes[i]=s.human_defense_choices->subtypes[i];
    }
    s.keeper_menu_action.reset();s.special_move_context->prepared_strength32=std::uint16_t{321};
    require(s.keeper_area && s.keeper_area->selection_counter==255 &&
        !s.special_move_context->retained_area_counter61a && is_saved_classic_control(s),
        "Direct-prefix source lost its real low-control/unique61A ownership");
    validate_phase_session(s);
    state->mode=mode;
    state->demo_rng=mode==MatchTimingMode::provisional_demo?3u:0u;
    state->random_values_known=mode==MatchTimingMode::original_backed;
    state->retained_defense_action=std::uint8_t{197};
    if(known_low)state->ball_fraction=MatchBallFraction{17,211};
    // Seed the already represented source roster/motion memory. The public
    // prefix reprojects that same field; this is not a random-frame sample.
    project_field_random_memory(state->session.current.field,state->random_memory);
    return *state;
}
MatchRuntimeState direct_keeper_prefix_codecs(const MatchRuntimeState& source) {
    const auto before=saved(source);
    std::ostringstream bare(std::ios::binary);write_phase_session(bare,source.session);
    std::istringstream input(bare.str(),std::ios::binary);auto with_phase=source;
    with_phase.session=load_phase_session(input);
    require(saved(with_phase)==before,"Direct-prefix standalone session reload changed physical owners");
    const auto out=restored(with_phase);
    require(saved(out)==before && saved(source)==before,"Direct-prefix joint codecs changed bytes or source");
    return out;
}
void direct_goal_box_prefix_is_a_public_numeric_operation_without_a_sampler() {
    auto source_ptr=std::make_unique<MatchRuntimeState>();
    auto rejected_ptr=std::make_unique<MatchStepResult>();
    auto advanced_ptr=std::make_unique<MatchStepResult>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto slot:{std::uint8_t{2},std::uint8_t{7}})
    for(const bool known_low:{false,true}) {
        *source_ptr=direct_keeper_prefix_codecs(direct_keeper_prefix_source(side,slot,mode,known_low));
        const auto& source=*source_ptr;
        const auto before=saved(source);const auto input=client_input(source,0,0);const MatchContent no_content{};
        require(input.kind==MatchInputKind::tick && !input.held && !input.pressed,
            "Actual16 prefix did not request a neutral public numeric tick");
        for(unsigned which=0;which<4;++which) {
            auto bad=input;
            if(which==0)bad.sequence=source.last_sequence;
            if(which==1)bad.kind=MatchInputKind::presentation_complete;
            if(which==2)bad.held=1;
            if(which==3)bad.pressed=128;
            *rejected_ptr=step_match(source,bad,no_content);
            require(rejected_ptr->unsupported && rejected_ptr->events.empty() && saved(rejected_ptr->state)==before && saved(source)==before,
                "Invalid direct-prefix input changed state/events or was accepted");
            (void)direct_keeper_prefix_codecs(rejected_ptr->state);
        }
        *advanced_ptr=step_match(source,input,no_content);
        const auto& advanced=*advanced_ptr;
        require(!advanced.unsupported,"Actual16 numeric prefix is missing from public runtime");
        const auto& out=advanced.state;const auto& s=out.session;const auto& old=source.session;
        const auto keeper=static_cast<std::uint8_t>(side^11u);
        require(s.phase==FieldSessionPhase::direct_keeper_entry && is_saved_classic_direct_keeper(s) &&
            s.action->menu_route==3 && s.current.field.selected_defenders==1 &&
            s.scheduling->selected_ids[0]==keeper && s.recovery->opposing_player==keeper &&
            !s.keeper_area && !s.area_ai_target && s.special_move_context->retained_area_counter61a &&
            *s.special_move_context->retained_area_counter61a==old.keeper_area->selection_counter,
            "Direct prefix did not write its actual four aliases and transfer unique61A");
        for(unsigned i=1;i<5;++i)require(s.scheduling->selected_ids[i]==old.scheduling->selected_ids[i],
            "Direct prefix cleared or compacted an unwritten raw601 tail");
        require(advanced.events.empty() && !s.keeper_menu_action && out.retained_defense_action==197 &&
            s.human_defense_choices->actions==old.human_defense_choices->actions &&
            s.human_defense_choices->subtypes==old.human_defense_choices->subtypes &&
            s.area_defender_cursor==old.area_defender_cursor && s.area_sequence_result==old.area_sequence_result &&
            s.recovery->ball_variant==old.recovery->ball_variant && s.recovery->attack_subtype==old.recovery->attack_subtype &&
            s.action->action==old.action->action && s.action->power==old.action->power &&
            s.action->move_effect==old.action->move_effect && s.action->move_flags==old.action->move_flags &&
            s.special_move_context->prepared_strength32==321 &&
            s.special_move_context->move_cost43f==old.special_move_context->move_cost43f &&
            s.special_move_context->defense_effect445==old.special_move_context->defense_effect445 &&
            s.special_move_context->defense_subtype43e==old.special_move_context->defense_subtype43e &&
            s.current.field.ball_owner==old.current.field.ball_owner && s.current.field.side==side &&
            s.current.field.ball_x==old.current.field.ball_x && s.current.field.ball_y==old.current.field.ball_y &&
            s.current.field.ball_cell==old.current.field.ball_cell && s.current.field.elapsed==old.current.field.elapsed &&
            s.current.clock.remaining==old.current.clock.remaining && s.current.clock.extra_time==old.current.clock.extra_time &&
            s.current.clock.ball_mode==old.current.clock.ball_mode && s.current.clock.script_flags==old.current.clock.script_flags &&
            s.experience->totals==old.experience->totals && out.demo_rng==source.demo_rng &&
            out.random_values_known==source.random_values_known && out.random_index==source.random_index &&
            out.random_memory.bytes==source.random_memory.bytes && out.random_memory.known==source.random_memory.known &&
            s.current.field.random_first==old.current.field.random_first && s.current.field.random_second==old.current.field.random_second &&
            out.ball_fraction.has_value()==known_low && (!known_low || (out.ball_fraction->x==17 && out.ball_fraction->y==211)) &&
            out.last_sequence==input.sequence && saved(source)==before,
            "Numeric86F6 repeated AI/presentation/RNG/time/debit or rewrote known physical history");
        for(std::size_t i=0;i<s.current.field.roster.size();++i)
            require(s.current.field.roster[i].stamina==old.current.field.roster[i].stamina,"Direct prefix charged stamina");
        (void)direct_keeper_prefix_codecs(out);
    }
}
ShotContent direct_keeper_runtime_content() {
    auto c=lifecycle_content();c.ai_field_choice=AiFieldChoiceContent{};
    c.ai_field_choice->rows.resize(1);c.ai_field_choice->rows[0].fill(17);
    for(unsigned i=0;i<c.ai_field_choice->low_x_categories.size();++i)
        c.ai_field_choice->low_x_categories[i]={static_cast<std::uint8_t>(i),4};
    c.ai_field_choice->profile_rows.fill(0);
    c.ai_area_choice=AiAreaChoiceContent{};c.ai_area_choice->recipient_rows.resize(1);
    c.ai_area_choice->recipient_rows[0].fill(24);
    auto keeper=std::make_shared<AiKeeperContent>();keeper->team_id=3;keeper->rows[0].fill(85);
    c.ai_keeper_choice=keeper;c.goalkeepers.generic_slot_offsets.fill(0);c.goalkeepers.team_types={35};
    auto empty=std::make_shared<SpecialMoveContent>();empty->predicates={29,41,4,0,3,8};
    empty->dispatch={{0,1,2,3},{4,5,6},127,0};empty->home_keeper.action=2;
    validate_special_move_content(*empty);c.special_moves=empty;
    c.action_menu=ActionMenuContent{};c.action_menu->titles[3]=41;c.action_menu->backgrounds[3]=42;
    c.direct_keeper_flow=ClassicDirectKeeperFlowContent{};
    c.direct_keeper_flow->human_keeper_menu_headers={53,54};
    c.direct_keeper_flow->dribble_comparisons[0]={4,37,229,true,{{211,91,19,0}}};
    c.direct_keeper_flow->dribble_comparisons[1]={5,113,19,false,{{211,91,19,0}}};
    validate_classic_direct_keeper_flow_content(*c.direct_keeper_flow);return c;
}
MatchRuntimeState direct_keeper_selector_source(std::uint8_t side,MatchTimingMode mode) {
    auto state=direct_keeper_prefix_source(side,7,mode,true);
    state.session.current.field.roster[11]={0,0,64};
    state.session.action->cursor=197;state.session.action->auxiliary=5;
    state.session.control->display_parameter=77;
    state.session.experience->totals[10]=static_cast<std::uint16_t>((state.session.experience->totals[10]&0xff00u)|43u);
    if(state.session.area_defense){state.session.area_defense->pressed=128;state.session.area_defense->blink=197;}
    project_field_random_memory(state.session.current.field,state.random_memory);
    validate_phase_session(state.session);
    state.session=begin_classic_direct_keeper(state.session);
    return direct_keeper_prefix_codecs(state);
}
MatchRuntimeState direct_keeper_menu_source(std::uint8_t side,MatchTimingMode mode,const ShotContent& c) {
    auto state=direct_keeper_selector_source(side,mode);
    state.session=choose_classic_direct_keeper_ai(state.session,c);
    // This is a declared input built through the real pure selector. Only the
    // home selector wrote043D; its outer representation must own that write.
    if(!side)state.retained_defense_action=state.session.keeper_menu_action;
    return direct_keeper_prefix_codecs(state);
}
void direct_runtime_rejects_atomically(const MatchRuntimeState& source,const MatchInput& input,const MatchContent& c) {
    const auto before=saved(source);const auto result=step_match(source,input,c);
    require(result.unsupported && result.events.empty() && saved(result.state)==before && saved(source)==before,
        "Rejected direct selector/menu operation changed state/events or was accepted");
    (void)direct_keeper_prefix_codecs(result.state);
}
void direct_runtime_keeps_unconsumed_history(const MatchRuntimeState& result,const MatchRuntimeState& source) {
    const auto& s=result.session;const auto& old=source.session;
    require(s.scheduling->selected_ids==old.scheduling->selected_ids && s.current.field.selected_defenders==1 &&
        s.area_defender_cursor==old.area_defender_cursor && s.area_sequence_result==old.area_sequence_result &&
        s.recovery->ball_variant==old.recovery->ball_variant && s.action->power==old.action->power &&
        s.action->move_effect==old.action->move_effect && s.action->move_flags==old.action->move_flags &&
        s.special_move_context->move_cost43f==old.special_move_context->move_cost43f &&
        s.special_move_context->defense_effect445==old.special_move_context->defense_effect445 &&
        s.special_move_context->retained_area_counter61a==old.special_move_context->retained_area_counter61a &&
        !s.keeper_area && !s.shot_flight && !s.ball_trajectory && s.current.field.side==old.current.field.side &&
        s.current.field.ball_owner==old.current.field.ball_owner && s.current.field.ball_x==old.current.field.ball_x &&
        s.current.field.ball_y==old.current.field.ball_y && s.current.field.ball_cell==old.current.field.ball_cell &&
        s.current.field.elapsed==old.current.field.elapsed && s.current.clock.remaining==old.current.clock.remaining &&
        s.current.clock.extra_time==old.current.clock.extra_time && result.ball_fraction &&
        result.ball_fraction->x==17 && result.ball_fraction->y==211,
        "Direct selector/menu changed unconsumed physical history, position, power, cost or time");
    for(unsigned i=1;i<5;++i)require(s.human_defense_choices->actions[i]==old.human_defense_choices->actions[i] &&
        s.human_defense_choices->subtypes[i]==old.human_defense_choices->subtypes[i],"Direct selector/menu changed inactive HDC tails");
    for(std::size_t i=0;i<s.current.field.roster.size();++i)
        require(s.current.field.roster[i].stamina==old.current.field.roster[i].stamina,"Direct selector/menu repeated an energy debit");
    for(unsigned i=0;i<10;++i)require(s.experience->totals[i]==old.experience->totals[i],"Direct menu changed persistent XP");
}
void direct_keeper_client_maps_only_owned_numeric_and_acknowledgement_inputs() {
    const auto c=direct_keeper_runtime_content();
    auto state_ptr=std::make_unique<MatchRuntimeState>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(unsigned stage=0;stage<3;++stage) {
        *state_ptr=stage==0?direct_keeper_prefix_source(side,7,mode,true):stage==1?
            direct_keeper_selector_source(side,mode):direct_keeper_menu_source(side,mode,c);
        const auto& state=*state_ptr;
        const auto before=saved(state);const auto input=client_input(state,255,255,true);
        require(input.kind==(stage==2?MatchInputKind::presentation_complete:MatchInputKind::tick) &&
            !input.held && !input.pressed && input.sequence==state.last_sequence+1 && saved(state)==before,
            "Client confused16/611 numeric work or612 acknowledgement with a new human selection");
        const auto pending=client_input(state,255,255,false);
        require(pending.kind==MatchInputKind::tick && !pending.held && !pending.pressed &&
            pending.sequence==state.last_sequence+1 && saved(state)==before,
            "Client invented a direct-keeper presentation completion before its host acknowledgement");
    }
}
void direct_codecs_into(MatchRuntimeState& out,const MatchRuntimeState& src){out=direct_keeper_prefix_codecs(src);}
void direct_selector_src_into(MatchRuntimeState& out,std::uint8_t side,MatchTimingMode mode){
    out=direct_keeper_selector_source(side,mode);
}
void direct_menu_src_into(MatchRuntimeState& out,std::uint8_t side,MatchTimingMode mode,const ShotContent& c){
    out=direct_keeper_menu_source(side,mode,c);
}
void direct_keeper_runtime_content_into(ShotContent& out){out=direct_keeper_runtime_content();}
void direct_keeper_selector_runtime_owns_only_its_role_writes_and_current_sample() {
    auto c_ptr=std::make_unique<ShotContent>();
    direct_keeper_runtime_content_into(*c_ptr);
    const auto& c=*c_ptr;
    auto source_ptr=std::make_unique<MatchRuntimeState>();
    auto unknown_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto content_ptr=std::make_unique<MatchContent>();
    auto alt_content_ptr=std::make_unique<MatchContent>();
    auto result_ptr=std::make_unique<MatchStepResult>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const bool supplied:{false,true}) {
        direct_selector_src_into(*source_ptr,side,mode);const auto& source=*source_ptr;
        const auto before=saved(source);
        *content_ptr=MatchContent{};auto& content=*content_ptr;content.data=c;
        if(supplied){content.field_encounter_observation=FieldEncounterObservation{};
            content.field_encounter_observation->random_values=std::array<std::uint8_t,2>{9,23};}
        const MatchInput tick{MatchInputKind::tick,source.last_sequence+1};
        for(unsigned which=0;which<4;++which) {
            auto bad=tick;if(which==0)bad.sequence=source.last_sequence;if(which==1)bad.kind=MatchInputKind::presentation_complete;
            if(which==2)bad.held=1;if(which==3)bad.pressed=128;direct_runtime_rejects_atomically(source,bad,content);
        }
        *alt_content_ptr=MatchContent{};
        direct_runtime_rejects_atomically(source,tick,*alt_content_ptr);
        *alt_content_ptr=content;if(side)alt_content_ptr->data->ai_field_choice.reset();else alt_content_ptr->data->ai_keeper_choice.reset();
        direct_runtime_rejects_atomically(source,tick,*alt_content_ptr);
        *alt_content_ptr=content;if(!alt_content_ptr->field_encounter_observation)alt_content_ptr->field_encounter_observation=FieldEncounterObservation{};
        alt_content_ptr->field_encounter_observation->presentation=FieldEncounterPresentation{};
        alt_content_ptr->field_encounter_observation->presentation->effect_random_first=std::uint8_t{0};
        direct_runtime_rejects_atomically(source,tick,*alt_content_ptr);
        if(mode==MatchTimingMode::original_backed && !supplied) {
            *unknown_ptr=source;unknown_ptr->random_values_known=false;unknown_ptr->random_index.reset();
            direct_runtime_rejects_atomically(*unknown_ptr,tick,content);
            // The home C515 wait precedes the selection-time read even when
            // the earlier prefix has known samples. Away has no such wait.
            if(!side){direct_runtime_rejects_atomically(source,tick,content);continue;}
        }
        step_into(*result_ptr,source,tick,content);const auto& result=*result_ptr;
        require(!result.unsupported,"Direct611 selector is missing from public runtime");
        const auto& out=result.state;const auto& s=out.session;const auto& old=source.session;
        require(s.phase==FieldSessionPhase::direct_keeper_menu_pending && s.special_move_context->prepared_strength32==321 &&
            out.last_sequence==tick.sequence && result.events.size()==1 &&
            result.events[0].presentation.kind==ControlPresentationKind::script && result.events[0].presentation.id==49,
            "Selector2 did not enter612 with exactly one pending49 request or retired32 early");
        if(side)require(s.action->action==0 && s.recovery->attack_subtype==0 && !s.area_ai_target &&
            !s.keeper_menu_action && out.retained_defense_action==197 &&
            s.human_defense_choices->actions==old.human_defense_choices->actions &&
            s.human_defense_choices->subtypes==old.human_defense_choices->subtypes,
            "Away selector changed independent043D/HDC or used another AI provider");
        else require(s.keeper_menu_action==5 && out.retained_defense_action==5 &&
            s.special_move_context->defense_subtype43e==0 && s.human_defense_choices->actions[0]==5 &&
            s.human_defense_choices->subtypes[0]==0 && s.action->action==old.action->action &&
            s.recovery->attack_subtype==old.recovery->attack_subtype,
            "Home selector did not synchronize its actual043D/slot0 write or changed old attacker aliases");
        if(supplied)require(s.current.field.random_first==9 && s.current.field.random_second==23 && out.demo_rng==source.demo_rng,
            "Explicit selection-time sample was ignored or also drew provisional randomness");
        else if(mode==MatchTimingMode::original_backed)require(s.current.field.random_first==old.current.field.random_first &&
            s.current.field.random_second==old.current.field.random_second && out.demo_rng==source.demo_rng,
            "Wait-free away selector changed known actual samples");
        else require(out.demo_rng && out.demo_rng!=source.demo_rng && !out.random_values_known,
            "Provisional selector failed to declare its logical sample or claimed original provenance");
        direct_runtime_keeps_unconsumed_history(out,source);direct_codecs_into(*scratch_ptr,out);
        require(saved(source)==before,"Direct selector mutated its immutable source");
    }
}
void direct_keeper_menu_runtime_acknowledges49_once_and_retires_only_actual_ui_aliases() {
    auto c_ptr=std::make_unique<ShotContent>();
    direct_keeper_runtime_content_into(*c_ptr);
    const auto& c=*c_ptr;
    auto source_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto content_ptr=std::make_unique<MatchContent>();
    auto alt_content_ptr=std::make_unique<MatchContent>();
    auto result_ptr=std::make_unique<MatchStepResult>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const bool samples:{false,true}) {
        direct_menu_src_into(*source_ptr,side,mode,c);const auto& source=*source_ptr;
        const auto before=saved(source);
        *content_ptr=MatchContent{};auto& content=*content_ptr;
        content.data=c;content.field_encounter_observation=FieldEncounterObservation{};
        if(mode==MatchTimingMode::original_backed)
            content.field_encounter_observation->presentation=FieldEncounterPresentation{64,73,std::uint8_t{161}};
        if(samples)content.field_encounter_observation->random_values=std::array<std::uint8_t,2>{71,83};
        const MatchInput ack{MatchInputKind::presentation_complete,source.last_sequence+1};
        for(unsigned which=0;which<4;++which) {
            auto bad=ack;if(which==0)bad.sequence=source.last_sequence;if(which==1)bad.kind=MatchInputKind::tick;
            if(which==2)bad.held=1;if(which==3)bad.pressed=128;direct_runtime_rejects_atomically(source,bad,content);
        }
        *alt_content_ptr=content;alt_content_ptr->data->action_menu.reset();direct_runtime_rejects_atomically(source,ack,*alt_content_ptr);
        if(side){*alt_content_ptr=content;alt_content_ptr->data->direct_keeper_flow.reset();direct_runtime_rejects_atomically(source,ack,*alt_content_ptr);}
        if(mode==MatchTimingMode::original_backed) {
            *alt_content_ptr=content;alt_content_ptr->field_encounter_observation->presentation.reset();direct_runtime_rejects_atomically(source,ack,*alt_content_ptr);
        }
        for(unsigned which=0;which<3;++which) {
            *alt_content_ptr=content;alt_content_ptr->field_encounter_observation->presentation=FieldEncounterPresentation{0,0,std::uint8_t{1}};
            auto& p=*alt_content_ptr->field_encounter_observation->presentation;
            if(which==0)p.facing=1;if(which==1)p.effect_random_first=std::uint8_t{0};
            if(which==2)p.result_effect_random_first=std::array<std::uint8_t,2>{0,0};
            direct_runtime_rejects_atomically(source,ack,*alt_content_ptr);
        }
        step_into(*result_ptr,source,ack,content);const auto& result=*result_ptr;
        require(!result.unsupported,"Direct612 menu ACK is missing from public runtime");
        const auto& out=result.state;const auto& s=out.session;const auto& old=source.session;
        require(s.phase==FieldSessionPhase::human_action_menu && s.action->menu_route==3 && !s.action->cursor &&
            !s.action->auxiliary && !s.control->display_parameter && !s.current.clock.ball_mode &&
            !s.special_move_context->prepared_strength32 && result.events.size()==3 &&
            result.events[0].presentation.kind==ControlPresentationKind::clear_overlay &&
            result.events[0].presentation.id==0 && result.events[1].presentation.kind==ControlPresentationKind::display &&
            result.events[1].presentation.id==(side?53:41) && result.events[2].presentation.kind==ControlPresentationKind::display &&
            result.events[2].presentation.id==(side?54:42),
            "Menu ACK repeated49, chose the wrong role labels or skipped actual UI alias writes");
        require(s.action->action==old.action->action && s.recovery->attack_subtype==old.recovery->attack_subtype &&
            s.keeper_menu_action==old.keeper_menu_action && out.retained_defense_action==source.retained_defense_action &&
            s.human_defense_choices->actions==old.human_defense_choices->actions &&
            s.human_defense_choices->subtypes==old.human_defense_choices->subtypes &&
            s.special_move_context->defense_subtype43e==(side?std::optional<std::uint8_t>{std::uint8_t{0}}:old.special_move_context->defense_subtype43e) &&
            s.area_defense->pressed==old.area_defense->pressed && s.area_defense->blink==old.area_defense->blink &&
            s.control->facing==(mode==MatchTimingMode::original_backed?64:0) &&
            s.control->motion_requested==(mode==MatchTimingMode::original_backed?73:0) &&
            s.experience->totals[10]==static_cast<std::uint16_t>((old.experience->totals[10]&255u)|
                (unsigned(mode==MatchTimingMode::original_backed?161u:1u)<<8u)) &&
            out.demo_rng==source.demo_rng && out.random_values_known==(mode==MatchTimingMode::original_backed && samples) &&
            out.last_sequence==ack.sequence,
            "Coalesced menu ACK changed role history, ignored actual P, drew RNG or retained stale sample provenance");
        if(samples)require(s.current.field.random_first==71 && s.current.field.random_second==83,"Post-menu actual samples were ignored");
        else require(s.current.field.random_first==old.current.field.random_first && s.current.field.random_second==old.current.field.random_second,
            "No-sample ACK changed numerical E2/E3 while retiring only their knownness");
        direct_runtime_keeps_unconsumed_history(out,source);direct_codecs_into(*scratch_ptr,out);
        require(saved(source)==before,"Menu ACK mutated its immutable source");
    }
}
void direct_keeper_runtime_polls_fresh_buttons_without_repeating_ai_or_preparation() {
    auto c_ptr=std::make_unique<ShotContent>();
    direct_keeper_runtime_content_into(*c_ptr);
    auto& c=*c_ptr;c.action_menu->directions[3]={2,0,255,1};
    c.action_menu->icons={11,12,13,14,15,16,17,18,19,20};
    c.action_menu->keeper_directions=std::array<std::uint8_t,4>{0,1,255,0};
    c.direct_keeper_flow->human_keeper_directions=std::array<std::uint8_t,4>{6,5,255,6};
    c.direct_keeper_flow->dribble_result_thresholds=std::array<std::uint8_t,3>{177,43,0};
    c.area_defense_menu=AreaDefenseMenuContent{};
    c.area_defense_menu->home_keeper_icons=std::array<std::uint8_t,7>{51,52,53,54,55,56,57};
    auto source_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto data_ptr=std::make_unique<MatchContent>();
    auto alt_data_ptr=std::make_unique<MatchContent>();
    auto idle_ptr=std::make_unique<MatchStepResult>();
    auto chosen_ptr=std::make_unique<MatchStepResult>();
    auto confirmed_ptr=std::make_unique<MatchStepResult>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        direct_menu_src_into(*source_ptr,side,mode,c);auto& source=*source_ptr;
        ClassicDirectKeeperMenuContent menu{*c.action_menu,c.direct_keeper_flow->human_keeper_menu_headers};
        open_direct_menu_into(source.session,source.session,menu,FieldEncounterPresentation{});
        source.random_values_known=false;source.random_index.reset();direct_codecs_into(source,source);
        const auto before=saved(source);*data_ptr=MatchContent{};auto& data=*data_ptr;data.data=c;
        // The host supplies fresh001E independently of held001C. A held
        // direction at a new panel must not become a newly selected action.
        const auto held=client_input(source,1,0);
        require(held.kind==MatchInputKind::tick && held.held==1 && !held.pressed,
            "Direct menu client discarded or fabricated human button intent");
        step_into(*idle_ptr,source,held,data);const auto& idle=*idle_ptr;
        require(!idle.unsupported && !idle.state.session.action->cursor && idle.events.empty() &&
            idle.state.session.action->action==source.session.action->action &&
            idle.state.session.keeper_menu_action==source.session.keeper_menu_action,
            "A held-only direct menu sample selected a choice or was unsupported");
        const auto select=client_input(source,1,1);step_into(*chosen_ptr,source,select,data);
        const auto& chosen=*chosen_ptr;
        require(!chosen.unsupported,"Direct menu fresh direction is missing from public runtime");
        const auto& out=chosen.state;const auto& s=out.session;const auto& old=source.session;
        require(s.phase==FieldSessionPhase::human_action_menu && (s.action->cursor&128u) &&
            (s.action->cursor&3u)==0 && chosen.events.size()==1 &&
            chosen.events[0].presentation.kind==ControlPresentationKind::sprite &&
            chosen.events[0].presentation.id==(side?57:13) && out.last_sequence==select.sequence &&
            s.human_defense_choices->actions==old.human_defense_choices->actions &&
            s.human_defense_choices->subtypes==old.human_defense_choices->subtypes &&
            s.area_defense->blink==old.area_defense->blink && s.area_defense->pressed==old.area_defense->pressed,
            "Direct direction used another menu/icon namespace or wrote inactive defense history");
        if(side)require(s.keeper_menu_action==6 && out.retained_defense_action==6 &&
            s.action->action==old.action->action && s.recovery->attack_subtype==old.recovery->attack_subtype,
            "Human GK direction rewrote the attacker or failed to own043D");
        else require(s.action->action==2 && s.keeper_menu_action==old.keeper_menu_action &&
            out.retained_defense_action==source.retained_defense_action,
            "Home attack direction overwrote its AI goalkeeper choice");
        direct_runtime_keeps_unconsumed_history(out,source);direct_codecs_into(*scratch_ptr,out);
        if(mode==MatchTimingMode::provisional_demo)require(out.demo_rng!=source.demo_rng && !out.random_values_known,
            "Provisional direct menu poll lost its declared logical input frame");
        else require(out.demo_rng==source.demo_rng && !out.random_values_known &&
            s.current.field.random_first==old.current.field.random_first && s.current.field.random_second==old.current.field.random_second,
            "Strict numeric menu poll invented random samples");
        const auto confirm=client_input(out,128,128);step_into(*confirmed_ptr,out,confirm,data);
        const auto& confirmed=*confirmed_ptr;
        require(!confirmed.unsupported && confirmed.state.session.phase==FieldSessionPhase::attack_choice_pending &&
            confirmed.events.empty(),"Direct menu A did not stop before inspection, overlay or8F72");
        direct_runtime_keeps_unconsumed_history(confirmed.state,out);direct_codecs_into(*scratch_ptr,confirmed.state);
        for(unsigned which=0;which<5;++which) {
            auto bad=select;if(which==0)bad.sequence=source.last_sequence;if(which==1)bad.kind=MatchInputKind::presentation_complete;
            if(which==2)bad.action=MatchAction::shot;if(which==3)bad.target=std::uint8_t{0};
            *alt_data_ptr=data;if(which==4) {
                if(side)alt_data_ptr->data->area_defense_menu.reset();else alt_data_ptr->data->action_menu.reset();
            }
            direct_runtime_rejects_atomically(source,bad,*alt_data_ptr);
        }
        *alt_data_ptr=data;alt_data_ptr->field_encounter_observation=FieldEncounterObservation{};
        alt_data_ptr->field_encounter_observation->presentation=FieldEncounterPresentation{};
        direct_runtime_rejects_atomically(source,select,*alt_data_ptr);
        if(side) {
            for(unsigned which=0;which<3;++which) {
                *alt_data_ptr=data;if(which==0)alt_data_ptr->data->direct_keeper_flow.reset();
                if(which==1){alt_data_ptr->data->direct_keeper_flow->human_keeper_directions.reset();
                    alt_data_ptr->data->direct_keeper_flow->dribble_result_thresholds.reset();}
                if(which==2)alt_data_ptr->data->area_defense_menu->home_keeper_icons.reset();
                direct_runtime_rejects_atomically(source,select,*alt_data_ptr);
            }
        }
        require(saved(source)==before,"Direct human polling mutated its immutable source");
    }
}
void new_cell_ai_retires_area_roles_and_prepares_only_a_new_non_dribble_action() {
    auto s_ptr=std::make_unique<PhaseSessionState>();
    auto work_ptr=std::make_unique<PhaseSessionState>();
    auto rules_ptr=std::make_unique<ShotContent>();
    auto data_ptr=std::make_unique<MatchContent>();
    auto state_ptr=std::make_unique<MatchRuntimeState>();
    auto result_ptr=std::make_unique<MatchStepResult>();
    auto out_ptr=std::make_unique<MatchRuntimeState>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto xy:std::array<std::array<std::uint8_t,2>,2>{{{54,128},{100,124}}})
    for(const unsigned candidate:{3u,1u})for(const bool known_strength:{false,true}) {
        lifecycle_content_into(*rules_ptr);auto& rules=*rules_ptr;
        rules.contact->field_elapsed.fill(0);rules.movement=FieldPhaseContent{};
        rules.movement->profiles.speeds.resize(1);
        lifecycle_attack_into(*s_ptr,4);auto& s=*s_ptr;s.keeper_menu_action=std::uint8_t{3};
        s.area_defense->actions[0]=3;s.area_defense->actions[1]=3;
        s.human_defense_choices->actions[0]=3;s.human_defense_choices->actions[1]=3;
        s.current.field.roster[s.current.field.ball_owner].stamina=200;
        s.action->power=91;s.action->move_effect=17;s.action->move_flags=23;
        s.special_move_context->move_cost43f=std::uint16_t{77};
        ack_opp_area_into(*work_ptr,s,rules);
        prep_area_dribble_into(s,*work_ptr,FieldEncounterPresentation{0,0,std::uint8_t{1}});
        if(known_strength)s.special_move_context->prepared_strength32=std::uint16_t{199};
        s.control->decision_timer=0;
        auto& carrier=s.current.field.motion[field_motion_index(s.current.field.ball_owner)];
        carrier.x=static_cast<std::uint16_t>((unsigned(xy[0])<<8)|17u);
        carrier.y=static_cast<std::uint16_t>((unsigned(xy[1])<<8)|211u);
        poll_control_into(s,s,rules.field_players,*rules.movement);
        require(s.phase==FieldSessionPhase::ai_cell_decision,"Actual neutral poll did not produce the new-cell AI point");
        *state_ptr=MatchRuntimeState{};auto& state=*state_ptr;
        state.session=s;state.mode=mode;state.random_values_known=mode==MatchTimingMode::original_backed;
        state.demo_rng=mode==MatchTimingMode::provisional_demo?3u:0u;
        state.retained_defense_action=std::uint8_t{3};state.ball_fraction=MatchBallFraction{17,211};
        restore_into(state,state);
        *data_ptr=MatchContent{};auto& data=*data_ptr;
        data.data=rules;data.data->special_moves.reset();
        data.data->field_encounter_comparison=FieldEncounterComparisonContent{};
        data.data->field_encounter_flow=FieldEncounterFlowContent{};
        data.data->ai_field_choice=AiFieldChoiceContent{};auto& field=*data.data->ai_field_choice;
        field.rows.resize(1);field.rows[0].fill(static_cast<std::uint8_t>(candidate*17u));
        for(unsigned n=0;n<field.low_x_categories.size();++n)field.low_x_categories[n]={static_cast<std::uint8_t>(n),0};
        field.empty_action2_options=std::array<std::uint8_t,118>{};field.empty_action2_options->fill(1);
        auto keeper=std::make_shared<AiKeeperContent>();keeper->team_id=3;data.data->ai_keeper_choice=keeper;
        data.data->attack.moves[0]={{0,0,37,0}};data.data->attack.moves[2]={{0,0,37,0}};
        data.field_encounter_observation=FieldEncounterObservation{};
        data.field_encounter_observation->random_values=std::array<std::uint8_t,2>{13,27};
        const auto before=saved(state);step_into(*result_ptr,state,client_input(state,0,0),data);
        require(!result_ptr->unsupported,result_ptr->diagnostic.empty()?"General new-cell AI was unsupported":result_ptr->diagnostic.c_str());
        restore_into(*out_ptr,result_ptr->state);const auto& out=*out_ptr;const auto& next=out.session;
        require(!next.keeper_area && !next.area_defense && !next.keeper_menu_action && next.action->menu_route==0 &&
            next.special_move_context->retained_area_counter61a==s.keeper_area->selection_counter &&
            next.scheduling->selected_ids==s.scheduling->selected_ids && next.human_defense_choices &&
            next.human_defense_choices->actions==s.human_defense_choices->actions &&
            next.human_defense_choices->subtypes==s.human_defense_choices->subtypes && out.retained_defense_action==3 &&
            next.area_defender_cursor==s.area_defender_cursor && next.area_sequence_result==s.area_sequence_result &&
            next.current.clock.remaining==s.current.clock.remaining && saved(state)==before,
            "New-cell AI re-entered the area, normalized physical history or advanced time");
        if(candidate==3)require(next.phase==FieldSessionPhase::control_clock_pending && next.action->action==2 &&
            !next.recovery->attack_subtype && next.current.field.roster[s.current.field.ball_owner].stamina==200 &&
            next.action->power==91 && next.action->move_effect==17 && next.action->move_flags==23 &&
            next.special_move_context->move_cost43f==77 &&
            next.special_move_context->prepared_strength32==s.special_move_context->prepared_strength32 &&
            next.current.clock.ball_mode==128 && next.current.clock.script_flags==128,
            "Continuing AI dribble repeated preparation/energy or overwrote unconsumed power/cost/clock flags");
        else require(next.phase==FieldSessionPhase::field_attack_prepared && !next.action->action &&
            next.current.field.roster[s.current.field.ball_owner].stamina==200 && next.special_move_context->move_cost43f==37 &&
            next.special_move_context->prepared_strength32 && !next.current.clock.ball_mode && !next.current.clock.script_flags,
            ("New non-dribble AI action failed: phase="+std::to_string(static_cast<unsigned>(next.phase))+
             " stamina="+std::to_string(next.current.field.roster[s.current.field.ball_owner].stamina)+
             " cost="+std::to_string(next.special_move_context->move_cost43f.value_or(65535))+
             " ball_mode="+std::to_string(next.current.clock.ball_mode)+
             " flags="+std::to_string(next.current.clock.script_flags)).c_str());
    }
}
void action4_filtered_encounters_both_codecs(MatchRuntimeState& input) {
    const auto phase_bytes=[](const PhaseSessionState& state) {
        std::ostringstream output(std::ios::binary);write_phase_session(output,state);return output.str();
    };
    const auto phase=phase_bytes(input.session);std::istringstream bare(phase,std::ios::binary);
    try{load_phase_into(input.session,bare);}
    catch(const std::exception& error){throw std::runtime_error("Action4 bare phase "+std::to_string(static_cast<unsigned>(input.session.phase))+": "+error.what());}
    require(phase_bytes(input.session)==phase,"Action4 field handoff bare phase reload changed history");
    try{restore_into(input,input);}
    catch(const std::exception& error){throw std::runtime_error("Action4 match phase "+std::to_string(static_cast<unsigned>(input.session.phase))+": "+error.what());}
}
void apply_field_encounter_into(PhaseSessionState& out,const PhaseSessionState& s,const FieldEncounterPresentation& p) {
    out=apply_field_encounter_presentation(s,p);
}
void action4_filtered_encounters_ack_then_open_field_menu_with_retained_blink_and_history() {
    // This is the coherent route first. A naturally stale5FE remains a valid
    // pending102 input, but its later field ownership is a separate contract.
    auto s_ptr=std::make_unique<PhaseSessionState>();
    auto pending_ptr=std::make_unique<PhaseSessionState>();
    auto rules_ptr=std::make_unique<ShotContent>();
    auto data_ptr=std::make_unique<MatchContent>();
    auto alt_data_ptr=std::make_unique<MatchContent>();
    auto initial_ptr=std::make_unique<MatchRuntimeState>();
    auto stale_ptr=std::make_unique<MatchRuntimeState>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    auto expected_ptr=std::make_unique<MatchRuntimeState>();
    auto field_ptr=std::make_unique<MatchRuntimeState>();
    auto out_ptr=std::make_unique<MatchRuntimeState>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const bool explicit_blink:{false,true}) {
        lifecycle_content_into(*rules_ptr);auto& rules=*rules_ptr;rules.contact->field_elapsed.fill(0);
        lifecycle_attack_into(*s_ptr,4);auto& s=*s_ptr;
        s.current.field.selected_defenders=3;s.area_defender_cursor=3;
        s.scheduling->selected_ids={0,1,2,77,88};s.keeper_menu_action=std::uint8_t{3};
        s.area_defense->actions={4,5,3,255};s.area_defense->blink=7;
        s.human_defense_choices->actions={4,5,3,255,6};
        s.human_defense_choices->subtypes={0,0,0,128,154};
        s.area_defense->subtypes={0,0,0,128};
        s.action->power=91;s.action->move_effect=17;s.action->move_flags=23;
        s.special_move_context->move_cost43f=std::uint16_t{77};s.experience->totals[10]=0x01a5;
        validate_phase_session(s);
        const auto dispatched=acknowledge_opponent_area_shot_attack(s,{},rules);
        *pending_ptr=dispatched.state;const auto& pending=*pending_ptr;
        require(pending.phase==FieldSessionPhase::area_action4_encounters_pending &&
            pending.current.field.selected_defenders==1 &&
            pending.scheduling->selected_ids==std::array<std::uint8_t,5>{1,1,2,77,88} &&
            !dispatched.presentation.empty() && dispatched.presentation.back().kind==ControlPresentationKind::script &&
            dispatched.presentation.back().id==46,
            "Intent5 filtering did not establish actual102/script46 before the runtime test");
        validate_phase_session(pending);
        *initial_ptr=MatchRuntimeState{};auto& initial=*initial_ptr;
        initial.session=pending;initial.mode=mode;
        initial.demo_rng=mode==MatchTimingMode::provisional_demo?3u:0u;initial.random_values_known=false;
        initial.retained_defense_action=std::uint8_t{3};initial.ball_fraction=MatchBallFraction{17,211};
        project_field_random_memory(initial.session.current.field,initial.random_memory);
        action4_filtered_encounters_both_codecs(initial);
        // The retained stale5FE boundary is admitted at102. Do not assert a
        // later field15 result for it before its separate owning contract.
        *stale_ptr=initial;auto& stale_field=stale_ptr->session.current.field;
        stale_field.ball_x=48;stale_field.ball_y=96;stale_field.ball_cell=6;
        auto& stale_carrier=stale_field.motion[field_motion_index(stale_field.ball_owner)];
        stale_carrier.x=static_cast<std::uint16_t>((48u<<8)|17u);
        stale_carrier.y=static_cast<std::uint16_t>((96u<<8)|211u);
        require(field_cell_at(48,96)==2,"Stale102 fixture lost its discriminating actual geometry");
        validate_phase_session(stale_ptr->session);action4_filtered_encounters_both_codecs(*stale_ptr);
        *data_ptr=MatchContent{};auto& data=*data_ptr;
        data.data=rules;data.data->field_encounter_comparison=FieldEncounterComparisonContent{};
        data.data->field_encounter_flow=FieldEncounterFlowContent{};data.data->area_defense_menu=AreaDefenseMenuContent{};
        data.data->area_defense_menu->field_icons=std::array<std::uint8_t,7>{};
        data.field_encounter_observation=FieldEncounterObservation{};
        const FieldEncounterPresentation actual_p{64,0,std::uint8_t{1}};
        data.field_encounter_observation->presentation=actual_p;
        require(is_placeholder_presentation_pending(initial.session),"Saved102 script46 has no real host acknowledgement");
        const auto ack=client_input(initial,0,0,true);
        require(ack.kind==MatchInputKind::presentation_complete && !ack.held && !ack.pressed,
            "Action4 encounter client did not acknowledge the actual46 boundary");
        const auto before=saved(initial);
        for(unsigned bad_case=0;bad_case<4;++bad_case) {
            if(bad_case==0 && mode==MatchTimingMode::provisional_demo)continue; // Declared native46 completion policy.
            *alt_data_ptr=data;auto bad_input=ack;
            if(bad_case==0)alt_data_ptr->field_encounter_observation->presentation.reset();
            if(bad_case==1)alt_data_ptr->field_encounter_observation->presentation->effect_random_first=std::uint8_t{0};
            if(bad_case==2)alt_data_ptr->field_encounter_observation->presentation->result_effect_random_first=
                std::array<std::uint8_t,2>{0,0};
            if(bad_case==3)bad_input.kind=MatchInputKind::tick;
            step_into(*step_ptr,initial,bad_input,*alt_data_ptr);
            require(step_ptr->unsupported && step_ptr->events.empty() && saved(step_ptr->state)==before && saved(initial)==before,
                "102 missingP/unowned callback/wrong input partially advanced its field handoff");
        }
        step_into(*step_ptr,initial,ack,data);
        require(!step_ptr->unsupported,step_ptr->diagnostic.empty()?"Actual46 ACK did not enter field15":step_ptr->diagnostic.c_str());
        *expected_ptr=initial;auto& e=expected_ptr->session;e.phase=FieldSessionPhase::field_contact_pending;
        const auto old_counter=e.keeper_area->selection_counter;
        e.keeper_area.reset();e.keeper_menu_action.reset();e.area_ai_target.reset();e.action->menu_route=0;
        e.special_move_context->retained_area_counter61a=old_counter;
        apply_field_encounter_into(e,e,actual_p);expected_ptr->last_sequence=ack.sequence;
        require(saved(step_ptr->state)==saved(*expected_ptr) && saved(initial)==before && step_ptr->events.empty(),
            "46 ACK ran C600/RNG/clock/preparation or discarded physical620/HDC/601/616/612/cost/power/history");
        *field_ptr=step_ptr->state;action4_filtered_encounters_both_codecs(*field_ptr);const auto& field=*field_ptr;
        require(field.session.phase==FieldSessionPhase::field_contact_pending && !field.defense_menu &&
            field.session.area_defense && field.session.area_defense->blink==7 &&
            field.retained_defense_action==3 && !field.session.keeper_menu_action &&
            field.session.action->action==4 && !field.session.action->menu_route,
            "Action4 field15 did not retain the inactive area view or043D until its next real owner");
        *alt_data_ptr=data;
        if(explicit_blink)alt_data_ptr->field_encounter_observation->opening_blink=std::uint8_t{19};
        const auto opening=client_input(field,0,0,true);
        require(opening.kind==MatchInputKind::presentation_complete,"Field15 prompt was not a separate host operation");
        const auto field_before=saved(field);step_into(*step_ptr,field,opening,*alt_data_ptr);
        require(!step_ptr->unsupported,step_ptr->diagnostic.empty()?"Actual field prompt did not inherit physical620":step_ptr->diagnostic.c_str());
        *out_ptr=step_ptr->state;action4_filtered_encounters_both_codecs(*out_ptr);const auto& out=*out_ptr;const auto& next=out.session;
        require(next.phase==FieldSessionPhase::field_contact_pending && out.defense_menu &&
            out.defense_menu->stage==MatchDefenseStage::polling && out.defense_menu->defender_count==1 &&
            out.defense_menu->poll.defense.blink==(explicit_blink?19u:7u) && !next.area_defense &&
            out.retained_defense_action==3 && !next.keeper_menu_action && next.action->action==4 && !next.action->menu_route &&
            next.action->power==field.session.action->power && next.action->move_effect==field.session.action->move_effect &&
            next.action->move_flags==field.session.action->move_flags &&
            next.scheduling->selected_ids==field.session.scheduling->selected_ids &&
            next.area_defender_cursor==field.session.area_defender_cursor &&
            next.area_sequence_result==field.session.area_sequence_result &&
            next.special_move_context->move_cost43f==field.session.special_move_context->move_cost43f &&
            next.special_move_context->defense_effect445==field.session.special_move_context->defense_effect445 &&
            next.special_move_context->defense_subtype43e==field.session.special_move_context->defense_subtype43e &&
            next.special_move_context->retained_area_counter61a==old_counter,
            "Field prompt normalized old action/history or dropped043D before actualD3C7");
        require(next.human_defense_choices && next.human_defense_choices->actions==
            std::array<std::uint8_t,5>{255,255,255,255,6} &&
            next.human_defense_choices->subtypes==field.session.human_defense_choices->subtypes,
            "D378 did not clear exactly four actions or overwrote fifth/all subtype bytes");
        for(unsigned n=0;n<4;++n)require(out.defense_menu->poll.defense.actions[n]==255 &&
            out.defense_menu->poll.defense.subtypes[n]==field.session.human_defense_choices->subtypes[n],
            "Field menu did not inherit its actual four subtype bytes");
        require(next.current.clock.remaining==field.session.current.clock.remaining &&
            next.current.clock.extra_time==field.session.current.clock.extra_time &&
            next.current.field.elapsed==field.session.current.field.elapsed &&
            next.experience->totals==field.session.experience->totals && out.demo_rng==field.demo_rng &&
            out.random_values_known==field.random_values_known && out.random_index==field.random_index &&
            out.random_memory.bytes==field.random_memory.bytes && out.random_memory.known==field.random_memory.known &&
            next.current.field.random_first==field.session.current.field.random_first &&
            next.current.field.random_second==field.session.current.field.random_second &&
            out.ball_fraction->x==17 && out.ball_fraction->y==211 && saved(field)==field_before,
            "Field prompt repeated C606/XP/time/RNG or changed its source/fractions");
    }
}
ShotContent direct_keeper_inspection_rules(bool special=false) {
    auto c=direct_keeper_runtime_content();
    c.action_menu->directions[3]={0,2,255,1};
    c.action_menu->icons={11,12,13,14,15,16,17,18,19,20};
    c.direct_keeper_flow->human_keeper_directions=std::array<std::uint8_t,4>{6,5,255,6};
    c.direct_keeper_flow->dribble_result_thresholds=std::array<std::uint8_t,3>{177,43,0};
    c.area_defense_menu=AreaDefenseMenuContent{};
    c.area_defense_menu->home_keeper_icons=std::array<std::uint8_t,7>{51,52,53,54,55,56,57};
    c.field_players.ordinary.fill(0);c.field_players.skills.resize(1);
    c.field_players.skills[0][1]=4;c.field_players.skills[0][2]=9;c.field_players.skills[0][3]=15;
    for(auto& selectors:c.attack.skill_selectors)selectors={1,2,3};
    for(auto& rows:c.attack.moves)rows.resize(4);
    for(unsigned i=0;i<c.attack.strength_curve.size();++i)c.attack.strength_curve[i]=static_cast<std::uint8_t>(i);
    c.attack.moves[0][0]={29,3,80,8};c.attack.moves[1][0]={37,4,20,32};
    c.attack.moves[2][0]={31,5,40,16};c.attack.moves[3][0]={41,6,60,40};
    c.attack.moves[0][3]={43,7,120,24};
    auto rules=std::make_shared<SpecialMoveContent>(*c.special_moves);
    rules->types[2].first_slot_kind=SpecialMoveFirstSlotKind::field_shot_list;
    if(special)rules->types[2].slots[0]={{3,{},SpecialMovePredicateKind::always,{}}};
    validate_special_move_content(*rules);c.special_moves=rules;return c;
}
MatchRuntimeState direct_keeper_confirmed_source(std::uint8_t side,std::uint8_t action,
    MatchTimingMode mode,const ShotContent& c) {
    auto source=direct_keeper_menu_source(side,mode,c);
    // Independent declared confirmed-handler inputs, like the pure inspection
    // fixture: no claim that this toy profile came from the normal-input run.
    source.session.current.field.roster[source.session.current.field.ball_owner]={2,2,600};
    source.session.current.field.elapsed=3;source.session.recovery->ball_variant=0;
    source.session.action->power=0xbabe;source.session.special_move_context->move_cost43f=std::uint16_t{0xbeef};
    ClassicDirectKeeperMenuContent menu{*c.action_menu,c.direct_keeper_flow->human_keeper_menu_headers};
    source.session=open_classic_direct_keeper_menu(source.session,menu,
        FieldEncounterPresentation{0,0,std::uint8_t{1}}).state;
    if(side)source.session.action->action=action;
    const auto direction=static_cast<std::uint8_t>(!side && action==2?2:1);
    source.session=poll_classic_direct_keeper_menu(source.session,direction,c).state;
    source.session=poll_classic_direct_keeper_menu(source.session,128,c).state;
    // The real away direction wrote043D. This declared runtime input must
    // carry that returned byte in its independent outer physical view.
    if(side)source.retained_defense_action=source.session.keeper_menu_action;
    // Pass/one-two are separate declared HOME handler inputs, not fake613s.
    if(!side && action!=0 && action!=2) {
        source.session.action->action=action;source.session.action->cursor=static_cast<std::uint8_t>(224u|action);
    }
    source.session.recovery->attack_subtype=side?std::uint8_t{0}:std::uint8_t{128};
    source.random_values_known=false;source.random_index.reset();
    project_field_random_memory(source.session.current.field,source.random_memory);
    require(source.session.phase==FieldSessionPhase::attack_choice_pending &&
        source.session.action->action==action && !source.session.special_move_context->menu,
        "Confirmed direct-handler constructor did not reach its actual19 owner");
    validate_match_runtime(source);return direct_keeper_prefix_codecs(source);
}
void require_direct_handler_history(const MatchRuntimeState& out,const MatchRuntimeState& source,
    bool allow_attacker_stamina=false) {
    const auto& s=out.session;const auto& old=source.session;
    require(out.retained_defense_action==source.retained_defense_action && s.keeper_menu_action==old.keeper_menu_action &&
        s.human_defense_choices->actions==old.human_defense_choices->actions &&
        s.human_defense_choices->subtypes==old.human_defense_choices->subtypes &&
        s.scheduling->selected_ids==old.scheduling->selected_ids &&
        s.current.field.selected_defenders==old.current.field.selected_defenders &&
        s.area_defender_cursor==old.area_defender_cursor && s.area_sequence_result==old.area_sequence_result &&
        s.special_move_context->retained_area_counter61a==old.special_move_context->retained_area_counter61a &&
        s.special_move_context->defense_effect445==old.special_move_context->defense_effect445 &&
        s.special_move_context->defense_subtype43e==old.special_move_context->defense_subtype43e &&
        s.current.field.side==old.current.field.side && s.current.field.ball_owner==old.current.field.ball_owner &&
        s.current.field.ball_cell==old.current.field.ball_cell && s.current.field.ball_x==old.current.field.ball_x &&
        s.current.field.ball_y==old.current.field.ball_y && s.current.clock.remaining==old.current.clock.remaining &&
        s.current.field.elapsed==old.current.field.elapsed &&
        out.ball_fraction && source.ball_fraction && out.ball_fraction->x==source.ball_fraction->x &&
        out.ball_fraction->y==source.ball_fraction->y,
        "Direct handler/preparation lost physical history, LOW, clock or unique61A");
    for(std::size_t i=0;i<s.current.field.roster.size();++i)
        if(!allow_attacker_stamina || i!=s.current.field.ball_owner)
            require(s.current.field.roster[i].stamina==old.current.field.roster[i].stamina,
                "Direct handler repeated an unrelated energy debit");
    for(unsigned i=0;i<10;++i)require(s.experience->totals[i]==old.experience->totals[i],
        "Direct handler/preparation changed persistent XP");
}
void direct_confirmed_src_into(MatchRuntimeState& out,std::uint8_t side,std::uint8_t action,
    MatchTimingMode mode,const ShotContent& c){out=direct_keeper_confirmed_source(side,action,mode,c);}
void direct_keeper_inspection_rules_into(ShotContent& out,bool special=false){
    out=direct_keeper_inspection_rules(special);
}
void direct_keeper_away_confirmation_is_an_owned_presentation_boundary_without_inspection() {
    auto c_ptr=std::make_unique<ShotContent>();
    direct_keeper_inspection_rules_into(*c_ptr);
    const auto& c=*c_ptr;
    auto source_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto observed_ptr=std::make_unique<MatchContent>();
    auto alt_ptr=std::make_unique<MatchContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto action:{std::uint8_t{0},std::uint8_t{2}}) {
        direct_confirmed_src_into(*source_ptr,11,action,mode,c);const auto& source=*source_ptr;
        const auto before=saved(source);
        const auto wait=client_input(source,255,255,false),ack=client_input(source,255,255,true);
        require(wait.kind==MatchInputKind::tick && !wait.held && !wait.pressed &&
            ack.kind==MatchInputKind::presentation_complete && !ack.held && !ack.pressed &&
            ack.sequence==source.last_sequence+1,"AWAY confirmed19 did not require its explicit host ACK");
        *observed_ptr=MatchContent{};auto& observed=*observed_ptr;
        observed.field_encounter_observation=FieldEncounterObservation{};
        observed.field_encounter_observation->presentation=FieldEncounterPresentation{64,73,std::uint8_t{161}};
        if(mode==MatchTimingMode::original_backed){*alt_ptr=MatchContent{};direct_runtime_rejects_atomically(source,ack,*alt_ptr);}
        step_into(*step_ptr,source,ack,observed);const auto& advanced=*step_ptr;
        require(!advanced.unsupported && advanced.events.empty() &&
            advanced.state.session.phase==FieldSessionPhase::direct_keeper_attack_ready &&
            !advanced.state.session.special_move_context->menu && !advanced.state.session.special_move_context->prepared_strength32 &&
            advanced.state.session.action->power==0xbabe && advanced.state.session.special_move_context->move_cost43f==0xbeef &&
            advanced.state.session.current.field.roster[advanced.state.session.current.field.ball_owner].stamina==600 &&
            advanced.state.demo_rng==source.demo_rng &&
            advanced.state.session.current.field.random_first==source.session.current.field.random_first &&
            advanced.state.session.current.field.random_second==source.session.current.field.random_second,
            "AWAY CC46 did not stop613 or performed HOME inspection, RNG or8F72 early");
        require_direct_handler_history(advanced.state,source);direct_codecs_into(*scratch_ptr,advanced.state);
        if(mode==MatchTimingMode::provisional_demo) {
            *alt_ptr=MatchContent{};
            step_into(*step_ptr,source,ack,*alt_ptr);const auto& defaults=*step_ptr;
            require(!defaults.unsupported && defaults.state.session.phase==FieldSessionPhase::direct_keeper_attack_ready &&
                defaults.state.demo_rng==source.demo_rng,"Provisional CC46 needs its native defaultP without an RNG draw");
            direct_codecs_into(*scratch_ptr,defaults.state);
        }
        for(unsigned which=0;which<7;++which) {
            auto bad=ack;*alt_ptr=observed;
            if(which==0)bad.sequence=source.last_sequence;
            if(which==1)bad.kind=MatchInputKind::action;
            if(which==2)bad.held=1;if(which==3)bad.pressed=128;
            if(which==4)alt_ptr->field_encounter_observation->presentation->facing=1;
            if(which==5)alt_ptr->field_encounter_observation->presentation->effect_random_first=std::uint8_t{128};
            if(which==6)alt_ptr->field_encounter_observation->presentation->result_effect_random_first=std::array<std::uint8_t,2>{0,0};
            direct_runtime_rejects_atomically(source,bad,*alt_ptr);
        }
        require(saved(source)==before,"AWAY handler mutated its confirmed source");
    }
}
void begin_direct_menu_into(PhaseSessionState& out,const PhaseSessionState& s,const ShotContent& c){
    out=begin_classic_direct_keeper_attack_menu(s,c);
}
void inspect_direct_menu_into(PhaseSessionState& out,const PhaseSessionState& s,const ShotContent& c){
    out=inspect_classic_direct_keeper_attack_menu(s,c);
}
void direct_keeper_home_inspects_then_normalizes_then_acknowledges_without_preparing() {
    auto c_ptr=std::make_unique<ShotContent>();
    direct_keeper_inspection_rules_into(*c_ptr);
    const auto& c=*c_ptr;
    auto content_ptr=std::make_unique<MatchContent>();content_ptr->data=c;const auto& content=*content_ptr;
    auto observed_ptr=std::make_unique<MatchContent>();
    auto source_ptr=std::make_unique<MatchRuntimeState>();
    auto current_ptr=std::make_unique<MatchRuntimeState>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto action:{std::uint8_t{0},std::uint8_t{2}}) {
        direct_confirmed_src_into(*source_ptr,0,action,mode,c);const auto& source=*source_ptr;
        const auto before=saved(source);
        const auto begin=client_input(source,255,255,true);
        require(begin.kind==MatchInputKind::tick && !begin.held && !begin.pressed,
            "HOME handler began as a fake presentation acknowledgement");
        step_into(*step_ptr,source,begin,content);require(!step_ptr->unsupported,
            "HOME confirmed19 cannot begin its real attack menu in runtime");
        direct_codecs_into(*current_ptr,step_ptr->state);auto& current=*current_ptr;
        require(current.session.phase==FieldSessionPhase::attack_choice_pending &&
            current.session.special_move_context->menu && !current.session.special_move_context->menu->uses_chooser &&
            current.session.special_move_context->menu->stage==SpecialMoveMenuStage::raw_returned &&
            !current.session.recovery->attack_subtype && !current.session.special_move_context->prepared_strength32,
            "Empty catalog invented a chooser or loaded D717 in the begin step");
        const auto inspect_input=client_input(current,255,255,true);
        require(inspect_input.kind==MatchInputKind::tick && !inspect_input.held && !inspect_input.pressed,
            "Raw inspection client did not request a neutral numeric step");
        step_into(*step_ptr,current,inspect_input,content);require(!step_ptr->unsupported,"HOME D717 runtime inspection is missing");
        direct_codecs_into(current,step_ptr->state);
        require(current.session.special_move_context->menu->stage==SpecialMoveMenuStage::inspected &&
            current.session.special_move_context->prepared_strength32==static_cast<std::uint16_t>(11u+action) &&
            current.session.special_move_context->move_cost43f==(action?40:80) &&
            current.session.action->move_effect==(action?31:29) && current.session.action->power==0xbabe &&
            current.session.current.field.roster[current.session.current.field.ball_owner].stamina==600 &&
            !current.session.recovery->attack_subtype,
            "D717 failed its independent stats write or debited/rolled/normalized early");
        if(!action) {
            const auto normalize_input=client_input(current,255,255,true);
            require(normalize_input.kind==MatchInputKind::tick && !normalize_input.held && !normalize_input.pressed,
                "Inspected shot must normalize in a separate numeric tick");
            step_into(*step_ptr,current,normalize_input,content);require(!step_ptr->unsupported,"Shot normalization runtime tick is missing");
            direct_codecs_into(current,step_ptr->state);
            require(current.session.special_move_context->menu->stage==SpecialMoveMenuStage::normalized &&
                current.session.action->power==0xbabe,"Shot normalization prepared true power");
        }
        const auto no_ack=client_input(current,255,255,false),ack=client_input(current,255,255,true);
        require(no_ack.kind==MatchInputKind::tick && ack.kind==MatchInputKind::presentation_complete &&
            !ack.held && !ack.pressed,"Ready inspected handler did not require explicit actual-return ACK");
        *observed_ptr=content;observed_ptr->field_encounter_observation=FieldEncounterObservation{};
        observed_ptr->field_encounter_observation->presentation=FieldEncounterPresentation{64,73,std::uint8_t{161}};
        if(mode==MatchTimingMode::original_backed)direct_runtime_rejects_atomically(current,ack,content);
        step_into(*step_ptr,current,ack,*observed_ptr);const auto& ready=*step_ptr;
        require(!ready.unsupported &&
            ready.state.session.phase==FieldSessionPhase::direct_keeper_attack_ready &&
            !ready.state.session.special_move_context->menu && ready.state.session.action->power==0xbabe &&
            ready.state.session.special_move_context->prepared_strength32==static_cast<std::uint16_t>(11u+action) &&
            ready.state.session.current.field.roster[ready.state.session.current.field.ball_owner].stamina==600 &&
            ready.state.demo_rng==source.demo_rng &&
            ready.state.session.current.field.random_first==source.session.current.field.random_first &&
            ready.state.session.current.field.random_second==source.session.current.field.random_second,
            "HOME return ACK crossed8F72 or lost its inspected base");
        require_direct_handler_history(ready.state,source);direct_codecs_into(*scratch_ptr,ready.state);
        require(saved(source)==before,"HOME handler mutated its confirmed source");
    }
    auto special_ptr=std::make_unique<ShotContent>();
    direct_keeper_inspection_rules_into(*special_ptr,true);
    const auto& special=*special_ptr;
    direct_confirmed_src_into(*current_ptr,0,0,MatchTimingMode::original_backed,special);
    begin_direct_menu_into(current_ptr->session,current_ptr->session,special);
    direct_codecs_into(*current_ptr,*current_ptr);
    require(current_ptr->session.special_move_context->menu->stage==SpecialMoveMenuStage::choosing,"Nonempty synthetic catalog did not create its actual chooser");
    const auto buttons=client_input(*current_ptr,4,4,true);
    require(buttons.kind==MatchInputKind::tick && buttons.held==4 && buttons.pressed==4,
        "Confirmed19 special chooser discarded fresh human buttons");
    for(const auto action:{std::uint8_t{1},std::uint8_t{3}}) {
        direct_confirmed_src_into(*current_ptr,0,action,MatchTimingMode::original_backed,c);
        begin_direct_menu_into(current_ptr->session,current_ptr->session,c);
        inspect_direct_menu_into(current_ptr->session,current_ptr->session,c);
        direct_codecs_into(*current_ptr,*current_ptr);
        const auto input=client_input(*current_ptr,0,0,true);
        require(input.kind==MatchInputKind::tick,"Pass/one-two inspection invented a ready presentation boundary");
        auto forced=input;forced.kind=MatchInputKind::presentation_complete;
        direct_runtime_rejects_atomically(*current_ptr,forced,content);
    }
}
MatchRuntimeState direct_keeper_preparation_source(std::uint8_t side,std::uint8_t action,
    MatchTimingMode mode,const ShotContent& c) {
    auto s=std::make_unique<MatchRuntimeState>();
    direct_confirmed_src_into(*s,side,action,mode,c);
    const FieldEncounterPresentation p{64,73,std::uint8_t{161}};
    if(side)s->session=acknowledge_classic_direct_keeper_confirmation(s->session,p);
    else {
        begin_direct_menu_into(s->session,s->session,c);
        inspect_direct_menu_into(s->session,s->session,c);
        if(!action)s->session=normalize_session_special_move_attack(s->session);
        s->session=finish_classic_direct_keeper_attack_menu(s->session,p);
    }
    return direct_keeper_prefix_codecs(*s);
}
void direct_prep_src_into(MatchRuntimeState& out,std::uint8_t side,std::uint8_t action,
    MatchTimingMode mode,const ShotContent& c){out=direct_keeper_preparation_source(side,action,mode,c);}
void direct_keeper_ready_prepares_once_from_actual_or_declared_provisional_samples() {
    auto c_ptr=std::make_unique<ShotContent>();
    direct_keeper_inspection_rules_into(*c_ptr);
    const auto& c=*c_ptr;
    auto numeric_ptr=std::make_unique<ShotContent>();
    numeric_ptr->field_players=c.field_players;numeric_ptr->attack=c.attack;
    auto content_ptr=std::make_unique<MatchContent>();content_ptr->data=*numeric_ptr;
    const auto& content=*content_ptr;
    auto alt_content_ptr=std::make_unique<MatchContent>();
    auto observed_ptr=std::make_unique<MatchContent>();
    auto source_ptr=std::make_unique<MatchRuntimeState>();
    auto prepared_ptr=std::make_unique<MatchStepResult>();
    auto scratch_ptr=std::make_unique<MatchRuntimeState>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    using WaitStep=decltype(step_classic_wait_queue_provisional(build_classic_wait_queue({}),
        source_ptr->session.current.field,0u,source_ptr->random_memory,source_ptr->random_index,false));
    auto wait_ptr=std::make_unique<WaitStep>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto action:{std::uint8_t{0},std::uint8_t{2}}) {
        direct_prep_src_into(*source_ptr,side,action,mode,c);auto& source=*source_ptr;
        source.session.current.field.random_first=0;source.session.current.field.random_second=0;
        source.random_values_known=mode==MatchTimingMode::original_backed;
        project_field_random_memory(source.session.current.field,source.random_memory);
        direct_codecs_into(source,source);const auto before=saved(source);
        const auto input=client_input(source,255,255,true);
        require(input.kind==MatchInputKind::tick && !input.held && !input.pressed,
            "613 preparation did not request a neutral numeric input");
        *observed_ptr=content;observed_ptr->field_encounter_observation=FieldEncounterObservation{};
        observed_ptr->field_encounter_observation->random_values=std::array<std::uint8_t,2>{0,0};
        const auto& observed=*observed_ptr;
        step_into(*prepared_ptr,source,input,observed);const auto& prepared=*prepared_ptr;
        require(!prepared.unsupported && prepared.events.empty() &&
            prepared.state.session.phase==FieldSessionPhase::attack_prepared &&
            prepared.state.session.action->power==static_cast<std::uint16_t>(11u+action) &&
            prepared.state.session.recovery->attack_subtype==128 &&
            prepared.state.session.current.field.roster[prepared.state.session.current.field.ball_owner].stamina==
                static_cast<std::uint16_t>(side?600:action?560:520) &&
            prepared.state.session.special_move_context->prepared_strength32==static_cast<std::uint16_t>(11u+action) &&
            prepared.state.session.special_move_context->move_cost43f==(action?40:80) &&
            prepared.state.demo_rng==source.demo_rng && prepared.state.last_sequence==input.sequence,
            "Actual613 sample did not own one8F72 charge/power/critical roll before20");
        require_direct_handler_history(prepared.state,source,true);direct_codecs_into(*scratch_ptr,prepared.state);
        *scratch_ptr=source;scratch_ptr->random_values_known=false;scratch_ptr->random_index.reset();
        direct_codecs_into(*scratch_ptr,*scratch_ptr);const auto& unknown=*scratch_ptr;
        if(mode==MatchTimingMode::original_backed) {
            direct_runtime_rejects_atomically(unknown,input,content);
            step_into(*step_ptr,source,input,content);const auto& known=*step_ptr;
            require(!known.unsupported && known.state.session.action->power==prepared.state.session.action->power &&
                known.state.session.current.field.roster[known.state.session.current.field.ball_owner].stamina==
                    prepared.state.session.current.field.roster[prepared.state.session.current.field.ball_owner].stamina,
                "Strict known current preparation sample was unnecessarily replaced or rejected");
            direct_codecs_into(*scratch_ptr,known.state);
        } else {
            const auto queue=build_classic_wait_queue({{ControlPresentationKind::wait_frames,1}});
            *wait_ptr=step_classic_wait_queue_provisional(queue,unknown.session.current.field,unknown.demo_rng,
                unknown.random_memory,unknown.random_index,unknown.random_values_known);
            step_into(*step_ptr,unknown,input,content);const auto& sampled=*step_ptr;
            require(!sampled.unsupported &&
                sampled.state.demo_rng==wait_ptr->demo_rng && !sampled.state.random_values_known &&
                sampled.state.session.current.field.random_first==wait_ptr->field.random_first &&
                sampled.state.session.current.field.random_second==wait_ptr->field.random_second,
                "Provisional preparation did not consume exactly one declared logical frame");
            require_direct_handler_history(sampled.state,unknown,true);direct_codecs_into(*scratch_ptr,sampled.state);
        }
        for(unsigned which=0;which<5;++which) {
            *alt_content_ptr=observed;auto bad=input;
            if(which==0)alt_content_ptr->data.reset();if(which==1)alt_content_ptr->data->field_players.skills.clear();
            if(which==2)alt_content_ptr->data->attack.moves[action].clear();
            if(which==3)bad.sequence=source.last_sequence;
            if(which==4)bad.kind=MatchInputKind::presentation_complete;
            direct_runtime_rejects_atomically(source,bad,*alt_content_ptr);
        }
        const auto prepared_before=saved(prepared.state);auto replay=input;replay.sequence=prepared.state.last_sequence+1;
        step_into(*step_ptr,prepared.state,replay,observed);
        require(step_ptr->unsupported && step_ptr->events.empty() && saved(step_ptr->state)==prepared_before,
            "Replayed20 repeated preparation instead of waiting for its separate presentation");
        require(saved(source)==before,"Preparation changed its immutable613 source");
    }
}
void provisional_keeper_event_defaults_velocity_low_and_syncs_jitter() {
    auto state=std::make_unique<MatchRuntimeState>();
    auto c_ptr=std::make_unique<MatchContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    for(bool ack:{false,true}) {
        source_into(*state,ack);
        state->mode=MatchTimingMode::provisional_demo;
        state->demo_rng=1u;
        state->random_values_known=false;
        state->action5_projection.reset();
        content_into(*c_ptr,ack);
        if(ack)c_ptr->field_encounter_observation->presentation.reset();
        const auto input=client_input(*state,0,0);
        step_into(*step_ptr,*state,input,*c_ptr);
        require(!step_ptr->unsupported &&
            step_ptr->state.session.phase==FieldSessionPhase::keeper_event_projected,
            "Provisional keeper_event failed when action5_projection was absent");

        state->action5_projection=MatchAction5Projection{
            static_cast<std::uint8_t>(state->session.recovery->x_jitter_control^1u),0,0};
        step_into(*step_ptr,*state,input,*c_ptr);
        require(!step_ptr->unsupported &&
            step_ptr->state.session.phase==FieldSessionPhase::keeper_event_projected,
            "Provisional keeper_event failed to use recovery->x_jitter_control");
    }
}
void legacy_routes_ignore_lifecycle_sessions() {
    auto state=std::make_unique<MatchRuntimeState>();
    auto c_ptr=std::make_unique<MatchContent>();
    auto step_ptr=std::make_unique<MatchStepResult>();
    state->mode=MatchTimingMode::provisional_demo;
    state->demo_rng=1u;state->random_values_known=false;
    auto& s=state->session;
    s.phase=FieldSessionPhase::keeper_area_prepared;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{};s.action->menu_route=1;s.action->action=1;
    s.control=ControlContext{};s.control->controlled_player=3;s.control->facing=0;
    s.recovery=RecoveryContext{};s.recovery->ball_variant=2;
    s.scheduling=SchedulingContext{};s.scheduling->selected_ids={12,0,0,0,0};
    s.experience=ExperienceState{};s.score=MatchScoreContext{};
    s.keeper_area=KeeperAreaContext{255};
    s.special_move_context=SpecialMoveSessionContext{};
    s.special_move_context->story_stage2b=std::uint8_t{3};
    s.current.clock.remaining=137;
    s.current.field.side=0;
    s.current.field.ball_owner=6;
    s.current.field.ball_x=180;
    s.current.field.ball_y=156;
    s.current.field.ball_cell=field_cell_at(180,156);
    s.current.field.selected_defenders=1;
    state->ball_fraction=MatchBallFraction{17,211};
    content_into(*c_ptr,false);
    c_ptr->data->field_encounter_comparison.reset();
    c_ptr->data->field_encounter_flow.reset();
    const auto before=saved(*state);
    step_into(*step_ptr,*state,client_input(*state,128,128),*c_ptr);
    require(step_ptr->unsupported && saved(step_ptr->state)==before,
        "Legacy route accepted a lifecycle session without general field support");
}
}
#ifndef CAPTAIN_AWAY_RUNTIME_EMBEDDED_TEST
int main() {
    const std::pair<const char*,void(*)()> tests[]={{"physical_cache",runtime_cases::physical_cache_survives_general_lifecycle_saves},
        {"runtime_roles",runtime_cases::both_event_roles_use_real_client_input_and_current_runtime},
        {"runtime_atomic",runtime_cases::strict_missing_or_unconsumed_inputs_and_replays_are_atomic},
        {"field_physical_cache",runtime_cases::field_encounters_retain_physical_cache_and_reject_logical_pass_adapters},
        {"action4_control",runtime_cases::action4_control_consumes_actual_e233_observation_without_clock_rng_or_movement},
        {"action4_independent_history",runtime_cases::action4_control_keeps_independent_history_without_an_inner_menu_view},
        {"action4_goal_box_low",runtime_cases::action4_goal_box_clock_preserves_independently_known_ball_fraction},
        {"new_cell_ai",runtime_cases::new_cell_ai_retires_area_roles_and_prepares_only_a_new_non_dribble_action},
        {"action4_field_prompt",runtime_cases::action4_filtered_encounters_ack_then_open_field_menu_with_retained_blink_and_history},
        {"direct_keeper_prefix",runtime_cases::direct_goal_box_prefix_is_a_public_numeric_operation_without_a_sampler},
        {"direct_keeper_client",runtime_cases::direct_keeper_client_maps_only_owned_numeric_and_acknowledgement_inputs},
        {"direct_keeper_selector",runtime_cases::direct_keeper_selector_runtime_owns_only_its_role_writes_and_current_sample},
        {"direct_keeper_menu_ack",runtime_cases::direct_keeper_menu_runtime_acknowledges49_once_and_retires_only_actual_ui_aliases},
        {"direct_keeper_poll",runtime_cases::direct_keeper_runtime_polls_fresh_buttons_without_repeating_ai_or_preparation},
        {"direct_keeper_away_confirmed",runtime_cases::direct_keeper_away_confirmation_is_an_owned_presentation_boundary_without_inspection},
        {"direct_keeper_home_inspection",runtime_cases::direct_keeper_home_inspects_then_normalizes_then_acknowledges_without_preparing},
        {"direct_keeper_preparation",runtime_cases::direct_keeper_ready_prepares_once_from_actual_or_declared_provisional_samples},
        {"provisional_keeper_event",runtime_cases::provisional_keeper_event_defaults_velocity_low_and_syncs_jitter},
        {"legacy_lifecycle_isolation",runtime_cases::legacy_routes_ignore_lifecycle_sessions}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
#endif
