#define main captain_embedded_keeper_event_tail_unit_main
#include "classic_keeper_event_tail_tests.cpp"
#undef main
#include "captain/match_client.hpp"
#include "captain/classic_keeper_event_recovery.hpp"

namespace runtime_cases {
using namespace captain;
const MatchContentIdentity identity=match_content_identity("synthetic-keeper-event-runtime",{},{});
std::string encoded(const MatchRuntimeState& state) {
    std::ostringstream out(std::ios::binary);write_match_save(out,state,identity);return out.str();
}
MatchRuntimeState reload(const MatchRuntimeState& state) {
    const auto raw=encoded(state);std::istringstream input(raw,std::ios::binary);
    auto out=load_match_save(input,identity);require(encoded(out)==raw,"Keeper contact runtime reload changed bytes");
    return out;
}
MatchRuntimeState source(std::uint16_t power=80) {
    MatchRuntimeState state{};state.session=projected();state.session.action->power=power;
    state.mode=MatchTimingMode::original_backed;state.random_values_known=true;
    state.retained_defense_action=state.session.keeper_menu_action;state.ball_fraction=MatchBallFraction{17,211};
    state.action5_projection=MatchAction5Projection{0,250,240};return reload(state);
}
MatchContent runtime_content(bool ack=false) {
    MatchContent out{};out.data=tail_content();
    out.data->field_encounter_comparison=FieldEncounterComparisonContent{};
    out.data->field_encounter_flow=FieldEncounterFlowContent{};
    out.field_encounter_observation=FieldEncounterObservation{};
    if(ack) {
        out.field_encounter_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{1}};
        out.field_encounter_observation->random_values=std::array<std::uint8_t,2>{0,0};
    }
    return out;
}
MatchRuntimeState step(const MatchRuntimeState& state,const MatchContent& content,bool ack=false) {
    const auto before=encoded(state);const auto input=client_input(state,0,0,ack);
    require(input.kind==(ack?MatchInputKind::presentation_complete:MatchInputKind::tick),
        "Keeper contact client selected the wrong numeric/ACK operation");
    const auto out=step_match(state,input,content);
    require(!out.unsupported,out.diagnostic.empty()?"Keeper event runtime step is unsupported":out.diagnostic.c_str());
    require(encoded(state)==before && out.state.last_sequence==input.sequence,"Keeper runtime step changed its source or lost sequence");
    require(out.state.ball_fraction && out.state.ball_fraction->x==17 && out.state.ball_fraction->y==211,
        "Keeper contact invented ball fraction stores");
    return reload(out.state);
}
MatchRuntimeState comparison(std::uint16_t power) {
    auto state=step(source(power),runtime_content());
    require(state.session.phase==FieldSessionPhase::keeper_event_contacts_ready &&
        !state.session.area_defender_cursor && state.session.keeper_menu_action==8,
        "Projected598 did not enter the real cell/cursor contact setup");
    state=step(state,runtime_content());
    require(state.session.phase==FieldSessionPhase::keeper_event_contact_compared &&
        state.retained_defense_action==2 && state.session.keeper_menu_action==2 &&
        state.session.human_defense_choices->actions[0]==5 && state.session.area_contact->defense_action==2,
        "Runtime confused raw HDCintent5 with actual043D2");
    require(is_placeholder_presentation_pending(state.session),"Keeper script11 is not exposed to the real host presenter");
    return state;
}
void nonterminal_contact_and_caller_increment_keep_prefix_and_clock_owners() {
    for(const auto power:{std::uint16_t{80},std::uint16_t{20}}) {
        const auto compared=comparison(power);const auto code=compared.session.area_contact->result;
        const auto result=step(compared,runtime_content(true),true);
        require(code<2 && result.session.phase==FieldSessionPhase::keeper_event_contact_resolved &&
            result.session.current.field.selected_defenders==2 && !result.session.area_defender_cursor &&
            result.session.current.field.elapsed==1 && result.session.current.clock.remaining==131 &&
            result.session.current.field.roster[1].stamina==440,"Nonterminal result changed contact/caller ownership");
        const auto advanced=step(result,runtime_content());
        require(advanced.session.phase==FieldSessionPhase::keeper_event_contacts_ready &&
            advanced.session.area_defender_cursor==1 && advanced.session.current.field.selected_defenders==2 &&
            advanced.session.current.field.elapsed==1 && !advanced.session.area_contact,
            "Runtime skipped/repeated E603 cursor advance or cleared physical prefix");
    }
}
void terminal_results_use_their_own_count_and_movement_owners() {
    for(const auto power:{std::uint16_t{10},std::uint16_t{1}}) {
        const auto compared=comparison(power);const auto code=compared.session.area_contact->result;
        const auto result=step(compared,runtime_content(true),true);const auto& s=result.session;
        require(code>=2 && s.phase==(code==2?FieldSessionPhase::keeper_event_recovery_pending:
            FieldSessionPhase::keeper_event_intercepted) && s.scheduling->selected_ids==compared.session.scheduling->selected_ids &&
            !s.area_defender_cursor && s.current.field.selected_defenders==(code==2?0:2) &&
            s.current.field.elapsed==(code==2?2:0) && s.current.clock.remaining==130 &&
            s.current.field.roster[1].stamina==440 && result.retained_defense_action==2,
            "Terminal contact lost retained history or applied generic loop cleanup");
        if(code==3)require(s.current.field.side==0 && s.current.field.ball_owner==1 &&
            !s.special_move_context->prepared_strength32,"Interception lost C606/32 ownership");
    }
}
void added_time_acknowledgement_never_reapplies_numeric_effects() {
    auto state=std::make_unique<MatchRuntimeState>(comparison(10));
    state->session.current.clock.remaining=1;state->session.current.clock.extra_time=2;
    state->session.current.clock.script_flags=64;state->session.current.field.random_first=128;*state=reload(*state);
    auto observed=std::make_unique<MatchContent>(runtime_content(true));
    observed->field_encounter_observation->random_values=std::array<std::uint8_t,2>{128,0};
    auto pending=std::make_unique<MatchRuntimeState>(step(*state,*observed,true));
    require(pending->session.phase==FieldSessionPhase::keeper_event_contact_added_time &&
        pending->session.current.clock.extra_time==14 && pending->session.current.field.selected_defenders==2,
        "Added time dispatched terminal routing before actual67 ACK");
    require(is_placeholder_presentation_pending(pending->session),"Keeper addedtime is not exposed to the real host presenter");
    *observed=runtime_content(true);
    auto resumed=std::make_unique<MatchRuntimeState>(step(*pending,*observed,true));
    require(resumed->session.phase==FieldSessionPhase::keeper_event_recovery_pending &&
        resumed->session.experience->totals==pending->session.experience->totals &&
        resumed->session.current.field.elapsed==2 && !resumed->session.current.field.selected_defenders,
        "Addedtime ACK repeated XP/clock or failed count-only routing");
}
void strict_missing_and_unconsumed_observations_reject_atomically() {
    auto compared=std::make_unique<MatchRuntimeState>(comparison(80));
    auto content=std::make_unique<MatchContent>();
    auto out=std::make_unique<MatchStepResult>();
    for(unsigned which=0;which<5;++which) {
        *content=runtime_content(true);auto input=client_input(*compared,0,0,true);
        if(which==0)content->field_encounter_observation->presentation.reset();
        if(which==1)content->field_encounter_observation->presentation->effect_random_first=std::uint8_t{0};
        if(which==2)content->field_encounter_observation->presentation->result_effect_random_first=std::array<std::uint8_t,2>{0,0};
        if(which==3)input.kind=MatchInputKind::tick;
        if(which==4)input.sequence=compared->last_sequence;
        const auto before=encoded(*compared);*out=step_match(*compared,input,*content);
        require(out->unsupported && encoded(out->state)==before && encoded(*compared)==before,
            "Missing/unconsumed/replayed keeper contact input was accepted or partially committed");
    }
    *content=runtime_content();
    auto unknown=std::make_unique<MatchRuntimeState>(step(source(),*content));unknown->random_values_known=false;
    const auto before=encoded(*unknown);*out=step_match(*unknown,client_input(*unknown,0,0),*content);
    require(out->unsupported && encoded(out->state)==before,"Strict comparison invented unknown current E2/E3");
}
void scans_without_a_comparison_do_not_require_or_advance_random_state() {
    auto unused=std::make_unique<MatchContent>();unused->data=ShotContent{};
    unused->data->field_encounter_comparison=FieldEncounterComparisonContent{};
    unused->data->field_encounter_flow=FieldEncounterFlowContent{};
    auto state=std::make_unique<MatchRuntimeState>();
    auto out=std::make_unique<MatchStepResult>();
    auto restored=std::make_unique<MatchRuntimeState>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
        for(unsigned which=0;which<3;++which) {
            *state=source();state->session=begin_keeper_event_contacts(state->session);
            state->mode=mode;state->demo_rng=mode==MatchTimingMode::provisional_demo?0x12345678u:0u;
            state->random_values_known=false;state->random_index.reset();
            state->session.current.field.random_first=113;state->session.current.field.random_second=227;
            auto& session=state->session;
            if(which==0) {
                session.current.field.selected_defenders=0;session.area_defender_cursor=216;
                session.human_defense_choices.reset();session.area_defense.reset();
            } else if(which==1) {
                // GK intent5 and field intent6 both skip without a comparison.
                session.scheduling->selected_ids={0,2,77,88,99};
                session.area_defense->actions={5,6,255,255};
                session.human_defense_choices->actions={5,6,255,255,6};
            } else session.area_defender_cursor=session.current.field.selected_defenders;
            // Make the normal snapshot projection idempotent before checking
            // that a scan does not invent a random frame or new RAM samples.
            project_field_random_memory(state->session.current.field,state->random_memory);
            *state=reload(*state);const auto before=encoded(*state);
            *out=step_match(*state,client_input(*state,0,0),*unused);
            require(!out->unsupported,out->diagnostic.empty()?"No-comparison scan required unused RNG/content":out->diagnostic.c_str());
            const auto& next=out->state;
            require(next.last_sequence==state->last_sequence+1 && out->events.empty() && encoded(*state)==before &&
                next.session.phase==FieldSessionPhase::keeper_event_race_pending &&
                next.session.area_defender_cursor==(which==0?216:state->session.current.field.selected_defenders) &&
                next.session.current.field.selected_defenders==state->session.current.field.selected_defenders &&
                next.session.scheduling->selected_ids==state->session.scheduling->selected_ids &&
                !next.session.area_contact && !next.session.shot_flight && !next.session.ball_trajectory,
                "Completed scan fabricated a comparison/flight or changed raw prefix/cursor ownership");
            require(next.demo_rng==state->demo_rng && next.random_index==state->random_index &&
                next.random_values_known==state->random_values_known &&
                next.random_memory.bytes==state->random_memory.bytes && next.random_memory.known==state->random_memory.known &&
                next.session.current.field.random_first==state->session.current.field.random_first &&
                next.session.current.field.random_second==state->session.current.field.random_second,
                "No-comparison scan advanced or fabricated random state");
            require(bool(next.session.human_defense_choices)==bool(state->session.human_defense_choices) &&
                bool(next.session.area_defense)==bool(state->session.area_defense),
                "No-comparison scan fabricated missing choice history");
            if(state->session.human_defense_choices)require(
                next.session.human_defense_choices->actions==state->session.human_defense_choices->actions &&
                next.session.human_defense_choices->subtypes==state->session.human_defense_choices->subtypes,
                "Skipped scan changed retained HDC bytes");
            std::ostringstream phase(std::ios::binary);write_phase_session(phase,next.session);
            std::istringstream input(phase.str(),std::ios::binary);*restored=next;
            restored->session=load_phase_session(input);require(encoded(*restored)==encoded(next),
                "No-comparison scan changed its bare-session continuation");
            (void)reload(*restored);
        }
    auto active=std::make_unique<MatchRuntimeState>(source());active->session=begin_keeper_event_contacts(active->session);active->random_values_known=false;
    const auto before=encoded(*active);*unused=runtime_content();
    *out=step_match(*active,client_input(*active,0,0),*unused);
    require(out->unsupported==UnsupportedCapability::random_state && out->events.empty() &&
        out->state.last_sequence==active->last_sequence && encoded(out->state)==before && encoded(*active)==before,
        "Active intent5 comparison accepted unknown RNG or partially changed its source");
}
void timeout_recovery_uses_real_client_ack_and_enters_area_before_control_presentation() {
    auto state=std::make_unique<MatchRuntimeState>();
    auto content=std::make_unique<MatchContent>();
    auto scratch=std::make_unique<MatchRuntimeState>();
    auto ack_content=std::make_unique<MatchContent>();
    auto out=std::make_unique<MatchStepResult>();
    for(const bool area:{true,false}) {
    *state=source();state->random_values_known=false;
    state->session.current.field.ball_x=area?71:100;state->session.current.field.ball_y=area?143:124;
    state->session.current.field.selected_defenders=0;state->session.area_defender_cursor=216;
    *content=runtime_content();content->data->pass_race=std::make_shared<ClearanceRaceContent>();
    *state=step(reload(*state),*content);
    require(state->session.area_defender_cursor==216,"Empty E5CC reset the caller's raw cursor");
    *state=step(*state,*content);
    require(state->session.phase==FieldSessionPhase::keeper_event_race_pending,"Completed scan did not advance to its actual race entry");
    const auto clock=state->session.current.clock.remaining;const auto ids=state->session.scheduling->selected_ids;
    const auto xp=state->session.experience->totals;const auto rng=state->session.current.field.random_first;
    *scratch=step(*state,*content);
    require(scratch->session.phase==FieldSessionPhase::keeper_event_race_timeout &&
        is_placeholder_presentation_pending(scratch->session) && scratch->session.current.clock.remaining==clock &&
        scratch->session.current.field.random_first==rng && scratch->session.experience->totals==xp &&
        scratch->session.scheduling->selected_ids==ids && scratch->session.area_defender_cursor==216 &&
        !scratch->session.special_move_context->prepared_strength32,
        "Race lost raw history, consumed RNG/clock/XP, or failed to expose actual52");
    *ack_content=runtime_content(true);ack_content->data->pass_race=content->data->pass_race;
    *scratch=step(*scratch,*ack_content,true);
    require(scratch->session.phase==FieldSessionPhase::keeper_event_race_recovery_pending,
        "52 ACK did not stop before the no-jitter recovery entry");
    *ack_content=runtime_content();ack_content->data->pass_race=content->data->pass_race;
    const auto before=encoded(*scratch);*out=step_match(*scratch,client_input(*scratch,0,0),*ack_content);
    require(out->unsupported && encoded(out->state)==before,"Strict recovery invented the scheduler's532 output");
    ack_content->field_encounter_observation->movement_motion532=std::uint8_t{0};
    *scratch=step(*scratch,*ack_content);
    require(scratch->session.phase==FieldSessionPhase::keeper_event_field_pending &&
        scratch->session.current.field.ball_x==(area?71:100) && scratch->session.current.field.ball_y==(area?143:124) &&
        !scratch->session.current.field.elapsed && scratch->session.current.clock.remaining==clock &&
        scratch->session.experience->totals==xp,"Timeout recovery repeated jitter/clock/XP or missed C606");
    *ack_content=runtime_content();
    *scratch=step(*scratch,*ack_content);
    require(scratch->session.phase==(area?FieldSessionPhase::keeper_area_prepared:FieldSessionPhase::keeper_event_control_presentation) &&
        scratch->session.human_defense_choices->actions==state->session.human_defense_choices->actions &&
        scratch->session.human_defense_choices->subtypes==state->session.human_defense_choices->subtypes,
        "801E did not enter area65 before an unrelated control/presentation handoff");
    if(!area) {
        require(is_placeholder_presentation_pending(scratch->session),"Nonarea script44 has no host acknowledgement");
        const auto frozen=encoded(*scratch);*out=step_match(*scratch,client_input(*scratch,0,0,true),*ack_content);
        require(out->unsupported && encoded(out->state)==frozen,"Strict keeper control fabricated final E233 P");
        ack_content->field_encounter_observation->presentation=FieldEncounterPresentation{64,9,std::uint8_t{7}};
        *scratch=step(*scratch,*ack_content,true);
        require(scratch->session.phase==FieldSessionPhase::control_ready && !scratch->session.keeper_area &&
            scratch->session.special_move_context->retained_area_counter61a==255 && scratch->session.control->motion_requested==9 &&
            scratch->session.current.clock.remaining==clock && scratch->session.experience->totals[0]==xp[0] &&
            scratch->session.scheduling->selected_ids==ids && scratch->session.area_defender_cursor==216 &&
            scratch->session.current.clock.ball_mode==128 && scratch->session.current.clock.script_flags==128,
            "Nonarea control repeated clock/selection or lost coalesced P and retained counter history");
    }
    }
}
void interception_returns_directly_to_control_in_both_timing_modes() {
    auto state=std::make_unique<MatchRuntimeState>();
    auto c=std::make_unique<MatchContent>();
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}) {
        *c=runtime_content(true);
        *state=step(comparison(1),*c,true);
        state->mode=mode;state->random_values_known=mode==MatchTimingMode::original_backed;
        state->demo_rng=mode==MatchTimingMode::provisional_demo?3u:0u;*state=reload(*state);
        *c=runtime_content();c->field_encounter_observation->movement_motion532=std::uint8_t{0};
        *state=step(*state,*c);*c=runtime_content();*state=step(*state,*c);
        require(state->session.phase==FieldSessionPhase::keeper_event_control_presentation &&
            is_placeholder_presentation_pending(state->session),"Inside-area C60F incorrectly re-entered801E");
        const auto ids=state->session.scheduling->selected_ids;const auto xp=state->session.experience->totals;
        const auto clock=state->session.current.clock.remaining;const auto rng=state->demo_rng;
        c->field_encounter_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{1}};
        *state=step(*state,*c,true);
        require(state->session.phase==FieldSessionPhase::control_ready && !state->session.keeper_area &&
            !state->session.area_contact && !state->session.clearance_race && !state->session.area_ai_target &&
            state->session.special_move_context->retained_area_counter61a==255 &&
            !state->session.special_move_context->prepared_strength32 && state->session.keeper_menu_action==2 &&
            state->retained_defense_action==2 && state->session.current.clock.remaining==clock &&
            state->session.experience->totals==xp && state->session.scheduling->selected_ids==ids &&
            state->demo_rng==rng,"C60F/E233 repeated numeric effects or lost physical history");
    }
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]={
        {"nonterminal_runtime",runtime_cases::nonterminal_contact_and_caller_increment_keep_prefix_and_clock_owners},
        {"terminal_runtime",runtime_cases::terminal_results_use_their_own_count_and_movement_owners},
        {"added_time_runtime",runtime_cases::added_time_acknowledgement_never_reapplies_numeric_effects},
        {"strict_atomic",runtime_cases::strict_missing_and_unconsumed_observations_reject_atomically},
        {"no_comparison_random",runtime_cases::scans_without_a_comparison_do_not_require_or_advance_random_state},
        {"timeout_runtime",runtime_cases::timeout_recovery_uses_real_client_ack_and_enters_area_before_control_presentation},
        {"interception_control",runtime_cases::interception_returns_directly_to_control_in_both_timing_modes}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& error){++failed;std::cerr<<"FAIL "<<test.first<<": "<<error.what()<<'\n';}
    return failed?1:0;
}
