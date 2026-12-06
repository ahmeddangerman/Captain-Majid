#include "captain/classic_control_history.hpp"
#include "captain/field_encounter_session.hpp"
#include "captain/control_tick.hpp"
#include "captain/defender_selection.hpp"
#include "captain/field_state_io.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/shot_content.hpp"
#include "captain/defender_selection.hpp"
#include "captain/field_state_io.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <functional>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
template<class F>void rejects(F operation) {
    bool failed=false;try{operation();}catch(const std::invalid_argument&){failed=true;}
    require(failed,"Unsupported classic control history was accepted");
}
PhaseSessionState fixture(std::uint8_t side=11) {
    PhaseSessionState s{};s.phase=FieldSessionPhase::control_clock_pending;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{2,0,197,255,3,169,155,0xbabe};
    s.recovery=RecoveryContext{0,0,129,0,0,219};
    s.control=ControlContext{10,static_cast<std::uint8_t>(side?0:64),static_cast<std::uint8_t>(side?3:0),
        77,65535,2,9};
    s.scheduling=SchedulingContext{5,1,0,{250,0,11,255,83}};
    s.experience=ExperienceState{};s.experience->totals[0]=1234;s.experience->totals[10]=0x012b;
    s.score=MatchScoreContext{2,1,199};s.keeper_menu_action=std::uint8_t{3};
    s.area_defender_cursor=216;s.area_sequence_result=255;s.saved_ball_flight_flag=1;
    s.keeper_area=KeeperAreaContext{255};s.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,80};
    s.area_defense=KeeperAreaDefenseContext{};s.area_defense->actions={4,3,255,244};
    s.area_defense->subtypes={255,128,127,0};s.area_defense->blink=255;s.area_defense->pressed=128;
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={4,3,255,244,6};
    s.human_defense_choices->subtypes={255,128,127,0,244};
    s.special_move_context=SpecialMoveSessionContext{};auto& c=*s.special_move_context;
    c.story_stage2b=std::uint8_t{3};c.flags448=std::uint8_t{128};c.cursor622=std::uint8_t{255};
    c.defense_effect445=std::uint8_t{169};c.defense_subtype43e=std::uint8_t{255};c.move_cost43f=std::uint16_t{0xbeef};
    auto& f=s.current.field;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+4);
    f.ball_x=104;f.ball_y=124;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.random_first=173;f.random_second=211;
    for(auto& p:f.roster)p={2,0,440};for(auto& p:f.motion){p.x=112u<<8;p.y=132u<<8;}
    s.current.clock={132,0,0,128,128};return s;
}
std::string bytes(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
PhaseSessionState codec_and_constructor(const PhaseSessionState& s) {
    validate_saved_classic_control(s);const auto before=bytes(s);
    std::istringstream input(before,std::ios::binary);
    auto decoded=std::make_unique<PhaseSessionState>(load_phase_session(input));
    require(bytes(*decoded)==before,"CMJSESSION normalized classic inactive history");
    auto config=std::make_unique<MatchConfig>();config->initial=std::move(*decoded);decoded.reset();
    config->mode=MatchTimingMode::original_backed;
    config->random_values_known=true;config->retained_defense_action=s.keeper_menu_action;
    config->ball_fraction=MatchBallFraction{17,211};
    auto content=std::make_unique<MatchContent>();content->data=ShotContent{};
    auto made=std::make_unique<MatchStepResult>(create_match(*config,*content));
    config.reset();content.reset();
    require(!made->unsupported && made->state.retained_defense_action==s.keeper_menu_action,
        "Constructor rejected or replaced inactive classic control043D");
    const MatchContentIdentity identity{{67}};std::ostringstream saved(std::ios::binary);write_match_save(saved,made->state,identity);
    made.reset();
    std::istringstream source(saved.str(),std::ios::binary);
    auto loaded=std::make_unique<MatchRuntimeState>(load_match_save(source,identity));
    std::ostringstream again(std::ios::binary);write_match_save(again,*loaded,identity);
    require(saved.str()==again.str() && bytes(loaded->session)==before && bytes(s)==before &&
        loaded->ball_fraction->x==17 && loaded->ball_fraction->y==211 && loaded->retained_defense_action==s.keeper_menu_action,
        "CMJMATCH lost raw control history or externally known ball fractions");
    return loaded->session;
}
void classifier_owns_both_sides_and_all_six_low_control_states_without_action_whitelists() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
        for(const auto phase:{FieldSessionPhase::control_ready,FieldSessionPhase::control_clock_pending,
            FieldSessionPhase::field_round_pending,FieldSessionPhase::ai_cell_decision,
            FieldSessionPhase::action_menu_pending,FieldSessionPhase::field_contact_pending})
            for(const auto raw:{std::uint8_t{0},std::uint8_t{2},std::uint8_t{4},std::uint8_t{255}}) {
                auto s=fixture(side);s.phase=phase;s.action->action=raw;s.action->menu_route=raw;
                require(is_saved_classic_control(s),"General classic control has no owner for an inactive action/menu value");
            }
    auto s=fixture();s.lifecycle.reset();require(!is_saved_classic_control(s),"Legacy control acquired LIFE history ownership");
    s=fixture();s.phase=FieldSessionPhase::area_action4_control_pending;
    require(!is_saved_classic_control(s),"General history owner captured current103 area execution");
    s.phase=FieldSessionPhase::keeper_area_prepared;require(!is_saved_classic_control(s),"General history owner captured active area65");
}
void action2_direct_clock_constructor_and_both_codecs_preserve_unconsumed_history() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        const auto s=fixture(side);validate_saved_classic_control(s);const auto before=bytes(s);const auto n=codec_and_constructor(s);
        require(n.action->action==2 && !n.action->menu_route && n.action->power==0xbabe && n.action->move_effect==169 &&
            n.action->move_flags==155 && n.special_move_context->move_cost43f==0xbeef &&
            !n.special_move_context->prepared_strength32 && n.current.clock.script_flags==128 && n.current.clock.ball_mode==128 &&
            n.current.field.roster[n.current.field.ball_owner].stamina==440 && n.scheduling->selected_ids==s.scheduling->selected_ids &&
            n.area_defender_cursor==216 && n.area_sequence_result==255 && n.keeper_menu_action==3 && bytes(s)==before,
            "Action2 direct clock inferred attack preparation, strength, a debit or normalized history");
    }
}
void full_partial_unknown_and_retired_area_views_transport_without_inventing_a_fifth_hdc_byte() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(unsigned view=0;view<4;++view) {
        auto s=fixture(side);
        if(view==1)s.human_defense_choices.reset();
        if(view==2){s.human_defense_choices.reset();s.area_defense.reset();}
        if(view==3){s.area_defense.reset();s.keeper_area.reset();s.area_ai_target.reset();}
        const auto n=codec_and_constructor(s);
        require(n.human_defense_choices.has_value()==s.human_defense_choices.has_value() &&
            n.area_defense.has_value()==s.area_defense.has_value() && n.keeper_area.has_value()==s.keeper_area.has_value() &&
            n.area_ai_target.has_value()==s.area_ai_target.has_value(),"Control transport fabricated a full HDC or lost a partial historical view");
        if(view==1)require(n.area_defense->actions==s.area_defense->actions && n.area_defense->subtypes==s.area_defense->subtypes &&
            n.area_defense->pressed==128,
            "Four known HDC bytes did not survive without an invented fifth");
    }
}
void zero_count_preserves_all_raw_byte_extremes_and_sparse_known_zero_aliases() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto raw:{std::uint8_t{0},std::uint8_t{216},std::uint8_t{255}}) {
        auto s=fixture(side);s.action->action=raw;s.action->menu_route=raw;s.recovery->attack_subtype=raw;
        s.keeper_menu_action=raw;s.area_defender_cursor=raw;s.area_sequence_result=raw;
        s.area_defense->pressed=raw;
        s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->prepared_strength32=std::uint16_t{0};
        const auto n=codec_and_constructor(s);
        require(n.scheduling->selected_ids==s.scheduling->selected_ids && n.area_defender_cursor==raw && n.area_sequence_result==raw &&
            n.action->action==raw && n.action->menu_route==raw && n.recovery->attack_subtype==raw && n.keeper_menu_action==raw &&
            n.special_move_context->prepared_strength32==0 && n.area_defense->pressed==raw,
            "Inactive bytes, rawUIpressed or sparse known-zero32 were normalized or discarded");
    }
}
void active_prefix_uses_side_capacity_and_opposing_field_ids_without_reading_old_hdc() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        auto s=fixture(side);s.phase=FieldSessionPhase::field_contact_pending;s.current.clock.script_flags=0;s.current.clock.ball_mode=0;
        s.current.field.selected_defenders=static_cast<std::uint8_t>(side?4:5);
        s.scheduling->selected_ids=side?std::array<std::uint8_t,5>{1,2,3,4,251}:std::array<std::uint8_t,5>{12,13,14,15,16};
        s.human_defense_choices.reset();s.area_defense.reset();const auto n=codec_and_constructor(s);
        require(n.scheduling->selected_ids==s.scheduling->selected_ids && n.area_defender_cursor==216 && n.area_sequence_result==255 &&
            !n.human_defense_choices && !n.area_defense,"A fresh field selection consumed or fabricated old defensive choices");
        auto bad=s;bad.current.field.selected_defenders=static_cast<std::uint8_t>(side?5:6);rejects([&]{validate_saved_classic_control(bad);});
        bad=s;bad.scheduling->selected_ids[1]=bad.scheduling->selected_ids[0];rejects([&]{validate_saved_classic_control(bad);});
        bad=s;bad.scheduling->selected_ids[0]=static_cast<std::uint8_t>(side?0:11);rejects([&]{validate_saved_classic_control(bad);});
        bad=s;bad.scheduling->selected_ids[0]=static_cast<std::uint8_t>(side?12:1);rejects([&]{validate_saved_classic_control(bad);});
    }
}
void contradictory_aliases_and_noninactive_area_shapes_reject_without_mutating_the_source() {
    const auto s=fixture();validate_saved_classic_control(s);const auto before=bytes(s);auto bad=s;
    bad.area_defense->subtypes[0]=0;rejects([&]{validate_saved_classic_control(bad);});
    bad=s;bad.area_defense->actions[3]=5;rejects([&]{validate_saved_classic_control(bad);});
    bad=s;bad.keeper_area->selection_counter=0;rejects([&]{validate_saved_classic_control(bad);});
    bad=s;bad.area_ai_target->cost=1024;rejects([&]{validate_saved_classic_control(bad);});
    bad=s;bad.special_move_context=SpecialMoveSessionContext{};rejects([&]{validate_saved_classic_control(bad);});
    require(bytes(s)==before,"Rejected contradictory history changed its immutable source");
}
void active_domain_adapters_keep_their_owners_and_never_enter_general_history_validation() {
    const std::function<void(PhaseSessionState&)> active[]{
        [](auto& s){s.pending=PendingTerminalContact{};},[](auto& s){s.boundary_restart=BoundaryRestartContext{};},
        [](auto& s){s.original_penalty=ClassicOriginalPenaltyContext{};},[](auto& s){s.area_contact=AreaContactContext{};},
        [](auto& s){s.shot_progress=ShotContactProgress{};},[](auto& s){s.keeper_decision=KeeperDecisionContext{};},
        [](auto& s){s.special_move_context->menu=SpecialMoveMenuState{};},[](auto& s){s.ball_trajectory=BallTrajectoryContext{};},
        [](auto& s){s.shot_flight=ShotFlightContext{};},[](auto& s){s.clearance_flight=ClearanceFlightContext{};},
        [](auto& s){s.clearance_race=ClearanceRaceContext{};},[](auto& s){s.restart_options=RestartOptionsContext{};},
        [](auto& s){s.sampled_field_pass=SampledFieldPassContext{};},[](auto& s){s.human_pass_cursor=std::uint8_t{0};},
        [](auto& s){s.human_pass_steps=1;},[](auto& s){s.ordinary_pass_candidates=OrdinaryPassCandidateContext{};},
        [](auto& s){s.ordinary_pass_recipient=std::uint8_t{0};},[](auto& s){s.ordinary_pass_defenses=OrdinaryPassDefenseContext{};},
        [](auto& s){s.area_pass_contact=AreaPassContactContext{};},[](auto& s){s.area_special_option=std::uint8_t{0};},
        [](auto& s){s.area_special_decision=PhaseSessionState::SpecialDecision{};},[](auto& s){s.area_special_cursor=1;},
        [](auto& s){s.area_special_pressed=1;},[](auto& s){s.area_action4_restart=AreaAction4RestartContext{};},
        [](auto& s){s.area_action4_restart_power=AreaAction4RestartPowerContext{};},
        [](auto& s){s.area_action4_restart_pass_counter=std::uint8_t{0};},[](auto& s){s.kickoff_receiver=std::uint8_t{1};},
        [](auto& s){s.area_ai_target->recipient=19;s.area_ai_target->cell=31;},
        [](auto& s){s.area_ai_target->recipient=255;s.area_ai_target->cell=31;}
    };
    const auto source=fixture();validate_saved_classic_control(source);const auto before=bytes(source);
    for(const auto& populate:active) {
        auto s=source;populate(s);require(!is_saved_classic_control(s),"General control classifier stole an active adapter");
        rejects([&]{validate_saved_classic_control(s);});
    }
    require(bytes(source)==before,"Active-domain rejection changed the retained control source");
}
void invalid_control_owners_and_missing_current_contexts_are_atomic_errors() {
    const auto s=fixture();validate_saved_classic_control(s);const auto before=bytes(s);
    const std::function<void(PhaseSessionState&)> malformed[]{
        [](auto& x){x.lifecycle.reset();},[](auto& x){x.action.reset();},[](auto& x){x.experience.reset();},
        [](auto& x){x.recovery.reset();},[](auto& x){x.control.reset();},[](auto& x){x.scheduling.reset();},
        [](auto& x){x.current.field.side=7;},[](auto& x){x.current.field.ball_owner=11;},
        [](auto& x){x.current.field.ball_cell=255;},[](auto& x){x.current.field.ball_x=47;},
        [](auto& x){x.current.field.ball_cell^=1;},[](auto& x){x.control->decision_timer=11;},
        [](auto& x){x.control->controlled_player=11;},[](auto& x){x.control->facing=1;},
        [](auto& x){x.recovery->ball_variant=3;},[](auto& x){x.recovery->game_mode=6;},
        [](auto& x){x.current.field.teams[0].formation=4;},[](auto& x){x.current.field.teams[1].defense_tactic=3;}
    };
    for(const auto& change:malformed){auto bad=s;change(bad);rejects([&]{validate_saved_classic_control(bad);});}
    require(bytes(s)==before,"Invalid control input changed a valid immutable source");
}
void lifecycle_control_clock_keeps_kickoff_formation_into_added_time_and_period_end() {
    auto field_profiles=std::make_unique<FieldPlayerProfiles>();field_profiles->skills.resize(1);
    auto keeper_profiles=std::make_unique<GoalkeeperProfiles>();keeper_profiles->skills.resize(1);
    auto world=std::make_unique<WorldStepContent>();world->stamina_curve.fill(400);
    auto shot_content=std::make_unique<ShotContent>();shot_content->field_players=*field_profiles;
    shot_content->goalkeepers=*keeper_profiles;shot_content->world_step=*world;
    auto content=std::make_unique<MatchContent>();content->data=std::move(*shot_content);shot_content.reset();

    auto added_src=std::make_unique<PhaseSessionState>();
    auto end_src=std::make_unique<PhaseSessionState>();
    auto runtime=std::make_unique<MatchRuntimeState>();
    auto step_res=std::make_unique<MatchStepResult>();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        *added_src=fixture(side);added_src->current.clock={1,1,128,128,128};
        added_src->score=MatchScoreContext{2,0,4};added_src->kickoff_formation=KickoffFormationContext{{124,132}};
        auto added=std::make_unique<ControlTickResult>(advance_control_tick(*added_src,*field_profiles,*keeper_profiles,*world));
        require(added->state.phase==FieldSessionPhase::control_added_time &&
            added->clock && added->clock->continuation==ClockContinuation::added_time_presentation &&
            added->state.kickoff_formation && added->state.kickoff_formation->keeper_y==added_src->kickoff_formation->keeper_y,
            "Lifecycle control clock failed to enter control_added_time with kickoff_formation");
        (void)codec_and_constructor(added->state);
        auto resumed=std::make_unique<ControlTickResult>(resume_control_added_time(added->state,*field_profiles,*keeper_profiles,*world));
        added.reset();
        require(resumed->state.phase==FieldSessionPhase::field_round_pending &&
            resumed->state.kickoff_formation && resumed->state.kickoff_formation->keeper_y==added_src->kickoff_formation->keeper_y,
            "Resumed control added time dropped kickoff_formation");
        resumed.reset();

        added_src->lifecycle.reset();
        rejects([&]{(void)advance_control_tick(*added_src,*field_profiles,*keeper_profiles,*world);});

        *end_src=fixture(side);end_src->current.clock={0,0,128,128,128};
        end_src->score=MatchScoreContext{1,1,4};end_src->kickoff_formation=KickoffFormationContext{{124,132}};
        *runtime=MatchRuntimeState{};runtime->session=*end_src;runtime->mode=MatchTimingMode::provisional_demo;
        runtime->demo_rng=1u;runtime->last_sequence=10;runtime->retained_defense_action=end_src->keeper_menu_action;
        *step_res=step_match(*runtime,{MatchInputKind::tick,11},*content);
        require(!step_res->unsupported && step_res->state.session.phase==FieldSessionPhase::period_end &&
            step_res->state.session.kickoff_formation &&
            step_res->state.session.kickoff_formation->keeper_y==end_src->kickoff_formation->keeper_y,
            "Lifecycle control clock failed to enter period_end with kickoff_formation");
        (void)codec_and_constructor(step_res->state.session);
        *runtime=step_res->state;
        *step_res=step_match(*runtime,{MatchInputKind::tick,12},*content);
        require(!step_res->unsupported && step_res->state.session.phase==FieldSessionPhase::observed_period_display &&
            !step_res->state.session.kickoff_formation && !step_res->state.session.keeper_area &&
            step_res->state.session.special_move_context && step_res->state.session.special_move_context->retained_area_counter61a==255,
            "Period end display did not retire kickoff_formation cleanly while preserving 61A");
        *runtime=step_res->state;
        *step_res=step_match(*runtime,{MatchInputKind::presentation_complete,13},*content);
        require(!step_res->unsupported && step_res->state.session.phase==FieldSessionPhase::observed_period_dispatch,
            "Observed period display acknowledgement failed after kickoff_formation period_end");

        auto legacy_end=std::make_unique<PhaseSessionState>(*end_src);legacy_end->lifecycle.reset();
        rejects([&]{(void)advance_control_tick(*legacy_end,*field_profiles,*keeper_profiles,*world);});
    }
}
void inactive_special_cursor_625_and_free_pass_result_three_normalize_cleanly() {
    for(const std::uint8_t side:{std::uint8_t{0},std::uint8_t{11}}) {
        for(const std::uint8_t cursor:{std::uint8_t{1},std::uint8_t{8},std::uint8_t{64},std::uint8_t{65}}) {
            auto s=fixture(side);s.area_special_cursor=cursor;
            validate_phase_session(s);
            auto contact=s;contact.phase=FieldSessionPhase::field_contact_pending;
            contact.action->action=6;contact.action->menu_route=0;
            contact.current.clock.script_flags=0;contact.current.clock.ball_mode=0;
            contact.keeper_area.reset();contact.area_defense.reset();
            contact.area_ai_target.reset();contact.keeper_menu_action.reset();
            require(is_retained_defense_action_inactive(contact),
                "Inactive $0625 on field_contact_pending action6 lost inactive defense provenance");
            auto runtime=std::make_unique<MatchRuntimeState>();
            runtime->session=contact;runtime->mode=MatchTimingMode::provisional_demo;
            runtime->demo_rng=1u;runtime->last_sequence=10;runtime->retained_defense_action=std::uint8_t{2};
            validate_match_runtime(*runtime);
            runtime->session.keeper_menu_action=std::uint8_t{3};
            rejects([&]{validate_match_runtime(*runtime);});
            auto bad_opt=s;bad_opt.area_special_option=std::uint8_t{0};
            rejects([&]{validate_phase_session(bad_opt);});
        }
        auto pass_ctl=fixture(side);
        pass_ctl.phase=FieldSessionPhase::ordinary_pass_control_entry;
        pass_ctl.action->action=1;pass_ctl.action->menu_route=0;
        pass_ctl.area_ai_target.reset();pass_ctl.keeper_area.reset();pass_ctl.area_defense.reset();
        pass_ctl.current.field.selected_defenders=0;pass_ctl.area_defender_cursor=0;
        pass_ctl.area_sequence_result=3;pass_ctl.current.field.elapsed=1;
        pass_ctl.saved_ball_flight_flag=1;
        validate_phase_session(pass_ctl);
        pass_ctl.current.field.elapsed=2;
        rejects([&]{validate_phase_session(pass_ctl);});
    }
}
void field_encounter_prefix_period_end_preserves_cached_cell() {
    auto shot_content=std::make_unique<ShotContent>();
    shot_content->field_encounter_comparison=FieldEncounterComparisonContent{};
    shot_content->field_encounter_flow=FieldEncounterFlowContent{};
    shot_content->area_prefix_elapsed=std::array<std::uint8_t,7>{1,1,1,1,1,1,1};
    auto src=std::make_unique<PhaseSessionState>(fixture(11));
    src->phase=FieldSessionPhase::field_prefix_done;
    src->action->action=1;src->action->menu_route=0;
    src->current.clock={0,0,128,0,0};
    src->current.field.ball_owner=17;
    src->current.field.ball_x=68;src->current.field.ball_y=108;
    src->current.field.ball_cell=field_cell_at(60,108);
    src->current.field.selected_defenders=1;
    src->scheduling->selected_ids={3,0,0,0,0};
    src->area_defender_cursor=1;src->area_sequence_result=1;
    src->control->last_carrier_cell=0;
    src->human_defense_choices=HumanDefenseChoices{};
    src->human_defense_choices->actions={1,255,255,255,255};
    src->human_defense_choices->subtypes={0,0,0,0,0};
    src->area_defense.reset();src->keeper_area.reset();src->area_ai_target.reset();
    src->keeper_menu_action.reset();src->special_move_context.reset();
    const auto advanced=advance_field_encounter_prefix_clock(*src,*shot_content);
    require(advanced.boundary==FieldEncounterBoundary::period_end &&
        advanced.state.phase==FieldSessionPhase::period_end &&
        advanced.state.current.field.ball_cell==src->current.field.ball_cell &&
        advanced.state.action->action==1,
        "Field encounter prefix clock period_end failed with cached 05FE cell");
    validate_saved_classic_control(advanced.state);
    auto bad_route=std::make_unique<PhaseSessionState>(advanced.state);
    bad_route->action->menu_route=1;
    rejects([&]{validate_saved_classic_control(*bad_route);});
    auto bad_control=std::make_unique<PhaseSessionState>(*src);
    bad_control->phase=FieldSessionPhase::control_clock_pending;
    rejects([&]{validate_saved_classic_control(*bad_control);});
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]{
        {"role",classifier_owns_both_sides_and_all_six_low_control_states_without_action_whitelists},
        {"constructor_codecs",action2_direct_clock_constructor_and_both_codecs_preserve_unconsumed_history},
        {"knownness",full_partial_unknown_and_retired_area_views_transport_without_inventing_a_fifth_hdc_byte},
        {"inactive_raw",zero_count_preserves_all_raw_byte_extremes_and_sparse_known_zero_aliases},
        {"active_prefix",active_prefix_uses_side_capacity_and_opposing_field_ids_without_reading_old_hdc},
        {"contradictions",contradictory_aliases_and_noninactive_area_shapes_reject_without_mutating_the_source},
        {"active_domains",active_domain_adapters_keep_their_owners_and_never_enter_general_history_validation},
        {"atomic",invalid_control_owners_and_missing_current_contexts_are_atomic_errors},
        {"clock_kickoff_formation",lifecycle_control_clock_keeps_kickoff_formation_into_added_time_and_period_end},
        {"inactive_625_and_pass_result3",inactive_special_cursor_625_and_free_pass_result_three_normalize_cleanly},
        {"field_prefix_period_end_cell",field_encounter_prefix_period_end_preserves_cached_cell}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
