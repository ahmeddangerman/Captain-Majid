#include "captain/opponent_area_shot_session.hpp"
#include "captain/ball_flight_session.hpp"
#include "captain/classic_field_pass_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/field_state_io.hpp"
#include "captain/recovery_session.hpp"
#include "captain/keeper_outcome_session.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/match_save.hpp"
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace {
using namespace captain;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F>void rejects(F operation){bool rejected=false;try{operation();}catch(const std::invalid_argument&){rejected=true;}require(rejected,"Malformed opponent area operation was accepted");}
PhaseSessionState state(std::uint8_t variant=1) {
    PhaseSessionState s{};s.phase=FieldSessionPhase::keeper_area_ai_chosen;
    s.action=ActionContext{};s.action->menu_route=1;
    s.recovery=RecoveryContext{};s.recovery->attack_subtype=16;s.recovery->ball_variant=variant;
    s.control=ControlContext{};s.control->controlled_player=1;
    s.scheduling=SchedulingContext{};s.scheduling->selected_ids={1,2,0,0,0};
    s.keeper_area=KeeperAreaContext{};s.area_defense=KeeperAreaDefenseContext{};
    s.area_defense->actions={3,3,255,255};s.area_defense->subtypes={0,0,131,128};
    s.area_ai_target=PhaseSessionState::AreaAiTarget{};s.experience=ExperienceState{};s.score=MatchScoreContext{};
    s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->story_stage2b=std::uint8_t{33};
    s.special_move_context->flags448=std::uint8_t{0};s.special_move_context->cursor622=std::uint8_t{7};
    s.special_move_context->move_cost43f=std::uint16_t{90};s.special_move_context->prepared_strength32=std::uint16_t{12};
    s.special_move_context->defense_effect445=std::uint8_t{9};s.special_move_context->defense_subtype43e=std::uint8_t{128};
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={3,3,255,255,0};
    s.human_defense_choices->subtypes={0,0,131,128,3};
    auto& f=s.current.field;f.side=11;f.ball_owner=12;f.ball_x=60;f.ball_y=124;
    f.ball_cell=field_cell_at(60,124);f.selected_defenders=2;
    for(auto& player:f.roster)player={2,0,400};
    for(auto& player:f.motion){player.x=static_cast<std::uint16_t>((60u<<8)|17u);player.y=static_cast<std::uint16_t>((124u<<8)|211u);}
    s.current.clock.remaining=137;s.area_defender_cursor=224;s.area_sequence_result=3;return s;
}
ShotContent content() {
    ShotContent c{};auto rules=std::make_shared<SpecialMoveContent>();
    rules->predicates={29,41,4,4,201,8};
    rules->dispatch={{0,1,2,3},{4,5,6},65,0};rules->home_keeper.action=2;
    rules->types[2].first_slot_kind=SpecialMoveFirstSlotKind::field_shot_list;
    rules->types[2].slots[0]={{16,std::uint8_t{1},SpecialMovePredicateKind::always,{}},
        {15,std::uint8_t{2},SpecialMovePredicateKind::always,{}}};c.special_moves=rules;
    c.field_players.ordinary.fill(0);c.field_players.skills.resize(1);
    for(auto& selector:c.attack.skill_selectors)selector={1,1,1};
    c.attack.moves[0].resize(17);c.attack.moves[0][16]={252,0,200,32};c.attack.strength_curve.fill(80);
    c.ai_goal_area_choice=AiGoalAreaChoiceContent{};c.ai_goal_area_choice->rows.resize(2);
    c.ai_goal_area_choice->profile_rows[1]=1;c.ai_goal_area_choice->rows[0].fill(17);
    c.ai_goal_area_choice->rows[1].fill(0);c.ai_area_choice=AiAreaChoiceContent{};
    c.ai_area_choice->cells[0]={17,0};
    for(auto& selector:c.defense.skill_selectors)selector={1,1,1};
    c.defense.moves[3].resize(2);c.defense.moves[3][1]={0,0,80,0};c.defense.strength_curve.fill(80);
    c.field_comparison.attack_groups.fill(0);c.field_comparison.defense_groups.fill(0);
    c.field_comparison.eligibility.resize(3);c.field_comparison.variation.resize(3,{1,128});
    c.field_comparison.thresholds={200,100,50,0};
    c.contact=ContactPreludeContent{};c.contact->field_elapsed.fill(2);c.contact->keeper_elapsed.fill(1);
    c.contact->defender_status.fill(6);c.area_prefix_elapsed=std::array<std::uint8_t,7>{};
    (*c.area_prefix_elapsed)[0]=2;
    c.experience=ExperienceContent{};c.experience->player_mappings[2]=0;
    c.experience->stage_bases[0]=64;c.experience->reward_factors[1]=12;
    c.movement=FieldPhaseContent{};c.movement->profiles.speeds.push_back({0,0});
    c.movement->geometry.direction_thresholds.fill(65535);
    for(auto& row:c.movement->targets.on_ball)row.fill(240);
    for(auto& row:c.movement->targets.off_ball)row.fill(240);
    return c;
}
std::string bytes(const PhaseSessionState&);
void chooser_uses_context_one_profile_and_raw_catalog_identity() {
    for(auto variant:{std::uint8_t{1},std::uint8_t{2}}) {
        auto s=state(variant);s.phase=FieldSessionPhase::keeper_area_defense_complete;s.action->action=1;
        s.recovery->attack_subtype=0;
        const auto original=bytes(s);const auto out=choose_opponent_area_shot_attack(s,content()).state;
        require(out.phase==FieldSessionPhase::keeper_area_ai_chosen && !out.action->action &&
            out.recovery->attack_subtype==(variant==1?16:15) && out.current.field.roster[12].stamina==400 &&
            !out.area_ai_target->recipient && !out.area_ai_target->cell,
            "Area chooser used home context2/+9, ignored named-record candidate alias, or queried the alias as raw catalog type");
        require(bytes(s)==original && s.action->action==1,"Chooser changed its input before accepting the candidate");
        auto nonshot=content();nonshot.ai_goal_area_choice->rows[1].fill(17);
        rejects([&]{(void)choose_opponent_area_shot_attack(s,nonshot);});
    }
}
std::string bytes(const PhaseSessionState& s){std::ostringstream out(std::ios::binary);write_field_state(out,s.current.field);return out.str();}
void typed_role_preserves_the_four_active_slots_and_inactive_hdc() {
    for(auto variant:{std::uint8_t{1},std::uint8_t{2}}) {
        auto s=state(variant);s.current.field.selected_defenders=4;s.scheduling->selected_ids={0,1,2,3,0};
        s.area_defense->actions={2,0,1,2};s.area_defense->subtypes={0,5,7,9};
        for(unsigned i=0;i<4;++i){s.human_defense_choices->actions[i]=s.area_defense->actions[i];s.human_defense_choices->subtypes[i]=s.area_defense->subtypes[i];}
        validate_opponent_area_shot_session_state(s);
        require(is_opponent_area_shot_session_state(s),"Known R away aerial state has no positive typed role");
        require(s.area_defender_cursor==224 && s.area_sequence_result==3 && s.human_defense_choices->subtypes[4]==3,
            "Typed role cleared inactive physical history before its owning write");
    }
}
void opponent_preparation_uses_the_selected_special_once_without_debiting_ai_stamina() {
    const auto input=state();const auto original=bytes(input);const auto out=prepare_opponent_area_shot_attack(input,content()).state;
    require(out.phase==FieldSessionPhase::keeper_area_attack_prepared && out.action->power==80 &&
        out.recovery->attack_subtype==144 && out.action->move_effect==252 && out.action->move_flags==4 &&
        out.special_move_context->prepared_strength32==80 && out.special_move_context->move_cost43f==200 &&
        out.current.field.roster[12].stamina==400 && out.current.clock.remaining==137,
        "Away special preparation normalized the selected shot, debited AI stamina, or missed actual loader aliases");
    require(bytes(input)==original && input.recovery->attack_subtype==16,"Preparation mutated its source");
    rejects([&]{(void)prepare_opponent_area_shot_attack(out,content());});
}
void contact_acknowledgement_applies_two_separate_effect_calls_then_rejects_replay() {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_contact_clock_done;s.action->power=80;s.action->move_effect=252;
    s.area_defender_cursor=0;s.area_sequence_result=1;s.recovery->opposing_player=1;
    s.area_contact=AreaContactContext{0,3,0,0,40,20,20,5,128,1,false};
    s.special_move_context->move_cost43f=std::uint16_t{20};s.special_move_context->prepared_strength32=std::uint16_t{40};
    s.special_move_context->defense_effect445=std::uint8_t{0};s.special_move_context->defense_subtype43e=std::uint8_t{0};
    FieldEncounterPresentation p{};p.facing=64;p.display_flags=std::uint8_t{1};
    p.result_effect_random_first=std::array<std::uint8_t,2>{128,128};
    const auto out=acknowledge_opponent_area_shot_contact(s,p).state;
    require(out.phase==FieldSessionPhase::keeper_area_contact_presented && out.current.field.roster[1].stamina==272 &&
        out.current.field.roster[12].stamina==400 && out.action->power==80 && out.current.clock.remaining==137 &&
        out.control->facing==64 && out.experience->totals[10]==256,
        "Area result pair reused field11/keeper9 single-call targeting or charged the attacker");
    rejects([&]{(void)acknowledge_opponent_area_shot_contact(out,p);});
}
void malformed_role_and_prefix_reject_atomically() {
    const auto good=state();const auto original=bytes(good);
    auto bad=good;bad.scheduling->selected_ids[1]=1;rejects([&]{validate_opponent_area_shot_session_state(bad);});
    bad=good;bad.current.field.side=0;rejects([&]{validate_opponent_area_shot_session_state(bad);});
    bad=good;bad.special_move_context.reset();rejects([&]{validate_opponent_area_shot_session_state(bad);});
    bad=good;bad.action->action=1;rejects([&]{(void)prepare_opponent_area_shot_attack(bad,content());});
    require(bytes(good)==original,"Rejected area operation changed source bytes");
}
void empty_selection_does_not_fabricate_unknown_human_slots() {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_choices_done;s.action->action=1;
    s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);s.area_defense.reset();s.human_defense_choices.reset();
    s.area_ai_target.reset();
    const auto chosen=choose_opponent_area_shot_attack(s,content()).state;
    require(!chosen.area_defense && !chosen.human_defense_choices && chosen.recovery->attack_subtype==16,
        "Empty away choice manufactured a complete raw defense array");
    const auto prepared=prepare_opponent_area_shot_attack(chosen,content()).state;
    const auto prefix=begin_opponent_area_shot_prefix(prepared);
    require(prefix.presentation.size()==1 && prefix.presentation[0].id==1,"Empty prefix invented defenders or script4");
    FieldEncounterPresentation p{};const auto done=acknowledge_opponent_area_shot_prefix(prefix.state,p).state;
    require(done.phase==FieldSessionPhase::keeper_area_prefix_done && done.area_defender_cursor==224 &&
        !done.area_sequence_result && !done.area_defense && !done.human_defense_choices,
        "Empty prefix cleared inactive616 or made unknown HDC bytes known");
    const auto clock=advance_opponent_area_shot_prefix_clock(done,content()).state;
    require(clock.current.clock.remaining==136 && clock.current.field.elapsed==1,"Empty prefix did not take actual90DD one tick");
}
void prefix_and_numeric_contact_keep_raw_choices_and_debit_each_human_defender_once() {
    auto s=state();s.area_defense->subtypes[0]=1;s.human_defense_choices->subtypes[0]=1;
    const auto prepared=prepare_opponent_area_shot_attack(s,content()).state;
    const auto entry=begin_opponent_area_shot_prefix(prepared);
    require(entry.presentation.size()==7 && entry.presentation[0].id==1 && entry.presentation[1].id==2 &&
        entry.presentation[3].id==2 && entry.presentation[5].id==4,"Area prefix substituted legacy14/15 for actual1/2/4");
    FieldEncounterPresentation p{};p.facing=64;p.motion=16;
    const auto announced=acknowledge_opponent_area_shot_prefix(entry.state,p).state;
    require(!announced.area_defender_cursor && !announced.area_sequence_result &&
        announced.recovery->opposing_player==2,"Prefix acknowledgement skipped its actual cursor/result/last announcement writes");
    const auto compared=compare_opponent_area_shot_defender(announced,content()).state;
    require(compared.area_contact->result==1 && compared.area_contact->strength==40 && compared.area_contact->score==128 &&
        compared.current.field.roster[1].stamina==320 && compared.current.field.roster[12].stamina==400 &&
        compared.action->power==80 && compared.area_contact->defense_subtype==1 &&
        compared.special_move_context->move_cost43f==80 && compared.special_move_context->prepared_strength32==80 &&
        compared.special_move_context->defense_effect445==0 && compared.special_move_context->defense_subtype43e==1,
        "Numeric area contact reselected raw defense, used a192ratio, missed debit, or applied field result1 loss");
    require(compared.current.clock.remaining==137 && compared.experience->totals[0]==0,
        "Numeric contact awarded XP or ran its following clock early");
    rejects([&]{(void)compare_opponent_area_shot_defender(compared,content());});
}
void duplicate_physical_choice_views_cannot_disagree_even_in_inactive_slots() {
    const auto good=state();validate_opponent_area_shot_session_state(good);
    for(unsigned slot=0;slot<4;++slot) {
        auto bad=good;bad.human_defense_choices->actions[slot]^=1;
        rejects([&]{validate_opponent_area_shot_session_state(bad);});
        bad=good;bad.human_defense_choices->subtypes[slot]^=1;
        rejects([&]{validate_opponent_area_shot_session_state(bad);});
    }
    auto fifth=good;fifth.human_defense_choices->actions[4]=255;fifth.human_defense_choices->subtypes[4]=128;
    validate_opponent_area_shot_session_state(fifth);
}
void e73e_retires_the_consumed_initial_area_containers_without_losing_physical_counter() {
    auto s=state();s.phase=FieldSessionPhase::shot_flight_pending;s.action->menu_route=0;
    s.area_defender_cursor=2;s.area_sequence_result=0;s.control->last_carrier_cell=0;
    s.special_move_context->prepared_strength32.reset();s.shot_flight=ShotFlightContext{18,5,255,false};
    s.saved_ball_flight_flag=1;
    MovementGeometryContent geometry{};geometry.direction_thresholds.fill(65535);
    BallVelocityContent velocity{};velocity.quarter_wave.fill(256);
    const auto out=begin_opponent_area_shot_flight(s,{17,211,42,43},geometry,velocity);
    require(out.phase==FieldSessionPhase::ball_advance_ready && out.shot_flight->counter==255 &&
        !out.keeper_area && !out.area_defense && !out.area_ai_target && out.ball_trajectory &&
        !out.saved_ball_flight_flag && !out.ball_trajectory->flags && out.human_defense_choices &&
        out.human_defense_choices->subtypes[4]==3,
        "E73E retained a consumed initial-area role or lost counter255/known fifth HDC history");
    require(is_field_shot_session_state(out),"Fresh trajectory did not hand off to the generic field-shot family");
}
void clock_and_movement_boundaries_require_their_actual_pending_conditions() {
    auto prefix=state();prefix.phase=FieldSessionPhase::keeper_area_prefix_added_time;prefix.area_defender_cursor=2;prefix.area_sequence_result=1;
    rejects([&]{validate_opponent_area_shot_session_state(prefix);});
    prefix.phase=FieldSessionPhase::keeper_area_prefix_period_end;
    rejects([&]{validate_opponent_area_shot_session_state(prefix);});
    prefix.phase=FieldSessionPhase::keeper_area_prefix_clock_done;
    rejects([&]{(void)dispatch_opponent_area_shot(prefix,content());});
    auto contact=state();contact.phase=FieldSessionPhase::keeper_area_contact_added_time;contact.area_defender_cursor=0;contact.area_sequence_result=1;
    contact.recovery->opposing_player=1;contact.area_contact=AreaContactContext{0,3,0,0,40,20,20,5,128,1,false};
    contact.special_move_context->move_cost43f=std::uint16_t{20};contact.special_move_context->prepared_strength32=std::uint16_t{40};
    contact.special_move_context->defense_effect445=std::uint8_t{0};contact.special_move_context->defense_subtype43e=std::uint8_t{0};
    rejects([&]{validate_opponent_area_shot_session_state(contact);});
    contact.current.clock.remaining=0;contact.current.clock.extra_time=2;contact.current.field.elapsed=2;
    validate_opponent_area_shot_session_state(contact);
    auto invalid=contact;invalid.current.clock.script_flags=64;
    rejects([&]{validate_opponent_area_shot_session_state(invalid);});
}
void direct_stunned_keeper_uses_current_rng_then_script_twelve_without_an_effect_call() {
    auto s=state();s.phase=FieldSessionPhase::stunned_keeper_pending;s.area_defender_cursor=2;s.area_sequence_result=1;
    s.special_move_context->prepared_strength32.reset();s.control->last_carrier_cell=1;s.current.field.keepers[0].stun=6;
    validate_opponent_area_shot_session_continuation(s);
    require(opponent_area_shot_consumes_random(s) && !opponent_area_shot_needs_acknowledgement(s),
        "Direct stunned resolver skipped its current RNG input or invented an acknowledgement before comparison");
    s.phase=FieldSessionPhase::stunned_keeper_decided;s.area_defender_cursor=0;s.keeper_decision=KeeperDecisionContext{0,1,0,0,0};
    validate_opponent_area_shot_session_continuation(s);
    require(opponent_area_shot_needs_acknowledgement(s) && !opponent_area_shot_consumes_random(s) &&
        !s.shot_flight && !s.ball_trajectory && s.action->menu_route==1,
        "Script12 inherited a script9 F3 call or fabricated a flight/route reset");
}
void only_blocked_area_dispatch_calls_the_keeper_stun_helper() {
    for(unsigned code:{2u,3u,4u}) {
        auto s=state();s.phase=FieldSessionPhase::keeper_area_terminal_result;s.scheduling->selected_ids={0,1,0,0,0};
        s.area_defender_cursor=1;s.area_sequence_result=static_cast<std::uint8_t>(code);s.control->last_carrier_cell=1;
        s.recovery->opposing_player=1;s.area_contact=AreaContactContext{1,3,0,0,40,20,20,5,128,static_cast<std::uint8_t>(code),false};
        s.special_move_context->move_cost43f=std::uint16_t{20};s.special_move_context->prepared_strength32=std::uint16_t{40};
        s.special_move_context->defense_effect445=std::uint8_t{0};s.special_move_context->defense_subtype43e=std::uint8_t{0};
        const auto out=dispatch_opponent_area_shot(s,content(),std::uint8_t{0}).state;
        require(out.current.field.keepers[0].stun==(code==2?6:0),
            "Area result3/4 incorrectly called847F instead of its owning844B/847C dispatch");
    }
}
void empty_unknown_choice_history_can_handoff_only_after_a_real_trajectory_exists() {
    auto s=state();s.phase=FieldSessionPhase::shot_flight_pending;s.action->menu_route=0;
    s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);s.area_defense.reset();s.human_defense_choices.reset();
    s.area_sequence_result=0;s.special_move_context->prepared_strength32.reset();s.shot_flight=ShotFlightContext{18,5,255,false};
    MovementGeometryContent geometry{};geometry.direction_thresholds.fill(65535);
    BallVelocityContent velocity{};velocity.quarter_wave.fill(256);
    const auto out=begin_opponent_area_shot_flight(s,{17,211,42,43},geometry,velocity);
    require(out.ball_trajectory && out.shot_flight->counter==255 && !out.human_defense_choices && !out.area_defense &&
        !out.keeper_area && is_field_shot_session_state(out),
        "Actual E73E demanded fabricated HDC bytes to identify its known R trajectory role");
}
PhaseSessionState terminal(unsigned code) {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_terminal_result;s.area_defender_cursor=1;
    s.recovery->opposing_player=2;s.area_sequence_result=static_cast<std::uint8_t>(code);
    s.area_contact=AreaContactContext{1,3,0,0,40,20,20,5,128,static_cast<std::uint8_t>(code),false};
    s.special_move_context->move_cost43f=std::uint16_t{20};s.special_move_context->prepared_strength32=std::uint16_t{40};
    s.special_move_context->defense_effect445=std::uint8_t{0};s.special_move_context->defense_subtype43e=std::uint8_t{0};
    return dispatch_opponent_area_shot(s,content(),std::uint8_t{0}).state;
}
void blocked_recovery_reads_four_known_actions_without_fabricating_a_fifth() {
    auto s=terminal(2);s.area_defense->actions[0]=5;s.human_defense_choices.reset();
    auto& preferred=s.current.field.motion[field_motion_index(1)];preferred.x=static_cast<std::uint16_t>((180u<<8)|9u);
    preferred.y=static_cast<std::uint16_t>((84u<<8)|13u);
    const auto out=recover_opponent_area_shot_ball(s,content(),std::uint8_t{0});
    require(!out.restart && out.state.phase==FieldSessionPhase::restart_area_entry && out.state.current.field.ball_owner==1 &&
        out.state.current.field.side==0 && !out.state.human_defense_choices && out.state.area_defense->actions[0]==5 &&
        out.state.current.field.selected_defenders==2 && out.state.area_defender_cursor==1 && out.state.area_sequence_result==2 &&
        !out.state.recovery->attack_subtype && !out.state.shot_flight && !out.state.ball_trajectory,
        "Area recovery discarded the actual action5 preference or fabricated a trajectory/fifth choice");
    require(out.state.keeper_area->selection_counter==255 && !out.state.special_move_context->prepared_strength32 &&
        out.state.special_move_context->move_cost43f==20,"Recovery changed the physical counter/cost or invented prepared32");
    rejects([&]{(void)recover_opponent_area_shot_ball(s,content());});
}
void outside_recovery_cleans_status_before_restart_without_a_second_movement() {
    auto s=terminal(2);s.current.field.ball_x=48;s.current.field.ball_y=124;s.current.field.ball_cell=field_cell_at(48,124);
    s.current.field.random_second=129;s.current.field.motion[0].status=7;s.current.field.keepers[0].penalty=9;
    const auto out=recover_opponent_area_shot_ball(s,content());
    require(out.restart && out.state.phase==FieldSessionPhase::boundary_restart && out.state.current.field.ball_x==40 &&
        out.state.current.field.ball_cell==5 && out.state.current.field.ball_owner==12 &&
        !out.state.current.field.motion[0].status && !out.state.current.field.keepers[0].penalty &&
        !out.state.special_move_context->prepared_strength32 && out.state.area_sequence_result==2,
        "Outside area recovery moved a player/recomputed5FE or missed actualCF4F cleanup");
}
void deflection_zero_countdown_wraps_and_timeout_recovery_does_not_jitter() {
    auto s=terminal(3);s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.physical_ball_distance62b=std::uint8_t{77};
    CaptureClearanceContent target{};target.destinations.fill({76,92});target.distance_adjustment=0;
    const auto placed=prepare_opponent_area_shot_deflection(s,target,std::uint8_t{0});
    rejects([&]{(void)prepare_opponent_area_shot_deflection(s,target);});
    require(placed.state.phase==FieldSessionPhase::capture_clearance_flight && placed.state.current.field.side==0 &&
        placed.state.current.field.ball_owner==12 && placed.state.current.field.ball_x==76 && placed.state.current.field.ball_y==92 &&
        placed.requested_task==2 && placed.state.current.field.selected_defenders==2 && !placed.state.ball_trajectory &&
        placed.state.physical_ball_distance62b==std::uint8_t{0} && s.physical_ball_distance62b==std::uint8_t{77},
        "C630 placement lost its old owner/prefix, task2, or fabricated active flight");
    auto c=content();c.pass_race=std::make_shared<ClearanceRaceContent>();
    const auto race=resolve_opponent_area_shot_deflection_race(placed.state,c,std::uint8_t{0});
    require(race.rounds==256 && !race.winner && race.pending_script==52 && race.state.phase==FieldSessionPhase::clearance_race_timeout &&
        race.state.clearance_race->remaining==0 && race.state.current.field.elapsed==1,
        "Distance0 was replaced with1 or inferred as an immediate winner/timeout without the actual loop");
    FieldEncounterPresentation p{};p.facing=64;p.display_flags=std::uint8_t{1};
    auto ready=acknowledge_opponent_area_shot_timeout(race.state,p).state;
    ready.current.field.random_second=129;const auto out=recover_opponent_area_shot_ball(ready,c,std::uint8_t{0});
    require(out.state.phase==FieldSessionPhase::restart_area_entry && out.state.current.field.ball_x==76 &&
        out.state.current.field.ball_y==92 && out.state.area_sequence_result==3 && !out.state.clearance_race &&
        out.state.clearance_flight && out.state.current.field.selected_defenders==2,
        "Actual801B/8BE5 timeout recovery added9070 jitter or cleared the preserved physical prefix");
}
void recovered_area_gate_preserves_the_old_cell_with_only_four_known_choice_slots() {
    auto s=terminal(2);s.human_defense_choices.reset();
    s.current.field.ball_x=68;s.current.field.ball_y=100;s.current.field.ball_cell=field_cell_at(68,100);
    s.current.field.random_second=214;
    const auto recovered=recover_opponent_area_shot_ball(s,content(),std::uint8_t{0}).state;
    require(recovered.current.field.ball_x==52 && recovered.current.field.ball_y==100 && recovered.current.field.ball_cell==26,
        "Synthetic interior recovery failed to preserve the actual stale cell");
    const auto area=prepare_session_keeper_area(recovered);
    require(area.phase==FieldSessionPhase::keeper_area_prepared && area.current.field.ball_cell==26 &&
        !area.human_defense_choices && area.area_defense->actions==s.area_defense->actions &&
        area.keeper_area->selection_counter==255 && area.area_sequence_result==2 && area.area_defender_cursor==1,
        "New area setup demanded a fabricated fifth choice or cleared the old actual prefix history");
}
void post_possession_control_preserves_unknown_fifth_and_actual_result_cursor() {
    auto s=terminal(2);s.human_defense_choices.reset();s.current.field.ball_x=132;s.current.field.ball_y=124;
    s.current.field.ball_cell=field_cell_at(132,124);
    auto acknowledged=recover_opponent_area_shot_ball(s,content(),std::uint8_t{0}).state;
    acknowledged.phase=FieldSessionPhase::restart_control_entry;acknowledged.control->facing=64;
    validate_opponent_area_shot_session_continuation(acknowledged);
    const auto ready=prepare_opponent_area_shot_control(acknowledged).state;
    require(ready.phase==FieldSessionPhase::control_ready && !ready.current.field.selected_defenders &&
        ready.current.field.ball_cell==field_cell_at(ready.current.field.ball_x,ready.current.field.ball_y) &&
        !ready.human_defense_choices && ready.area_defense->actions==s.area_defense->actions &&
        ready.area_sequence_result==2 && ready.area_defender_cursor==1 && ready.keeper_area->selection_counter==255 &&
        !ready.recovery->ball_variant && ready.control->decision_timer==10,
        "E0DF cleared physical choice/result/cursor history or required an invented fifth slot");
}
PhaseSessionState direct_stunned_decision(bool full_history) {
    auto s=state();s.phase=FieldSessionPhase::stunned_keeper_decided;s.scheduling->selected_ids={0,1,0,0,0};
    s.current.field.keepers[0].penalty_duration=60;s.current.field.keepers[0].stun=6;
    s.control->last_carrier_cell=1;s.area_defender_cursor=0;s.area_sequence_result=1;
    s.special_move_context->prepared_strength32.reset();s.keeper_decision=KeeperDecisionContext{0,1,0,0,0};
    if(!full_history)s.human_defense_choices.reset();
    validate_opponent_area_shot_session_continuation(s);return s;
}
PhaseSessionState turnover_roundtrip(const PhaseSessionState& state) {
    std::ostringstream phase(std::ios::binary);write_phase_session(phase,state);
    std::istringstream phase_input(phase.str(),std::ios::binary);auto restored=load_phase_session(phase_input);
    require(bool(restored.human_defense_choices)==bool(state.human_defense_choices) && restored.area_defense &&
        restored.area_defense->actions==state.area_defense->actions,"Phase codec changed the known four/five choice boundary");
    MatchRuntimeState match{};match.session=restored;match.mode=MatchTimingMode::original_backed;
    match.random_values_known=true;match.retained_defense_action=std::uint8_t{3};match.ball_fraction=MatchBallFraction{17,211};
    MatchContentIdentity identity{};identity[0]=1;
    std::ostringstream saved(std::ios::binary);write_match_save(saved,match,identity);
    std::istringstream saved_input(saved.str(),std::ios::binary);auto result=load_match_save(saved_input,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,result,identity);
    require(saved.str()==again.str() && result.retained_defense_action==3 &&
        bool(result.session.human_defense_choices)==bool(state.human_defense_choices) && result.session.area_defense &&
        result.session.special_move_context->defense_subtype43e==128 && result.ball_fraction->x==17 && result.ball_fraction->y==211,
        "Match codec fabricated the fifth choice, replaced actual43D3, or lost unconsumed43E/fractions");
    return result.session;
}
void direct_keeper_result_one_preserves_the_original_side_only_turnover() {
    const auto s=direct_stunned_decision(true);const auto out=turnover_roundtrip(acknowledge_session_keeper_outcome(s,*s.score,content()).state);
    require(out.phase==FieldSessionPhase::keeper_outlet_entry && out.current.field.side==0 && out.current.field.ball_owner==12 &&
        out.current.field.keepers[0].timer==0 && out.current.field.keepers[0].stun==6 && !out.keeper_decision &&
        !out.shot_flight && !out.ball_trajectory && out.area_defense && out.human_defense_choices &&
        out.area_sequence_result==1 && !out.area_defender_cursor && out.action->menu_route==1 &&
        out.special_move_context->defense_subtype43e==128 && out.special_move_context->move_cost43f==90,
        "Direct script12 result1 ran catch XP/timer/owner transfer or cleared actual initial-area history");
    validate_opponent_area_shot_session_continuation(out);
    require(opponent_area_shot_consumes_random(out) && !opponent_area_shot_needs_acknowledgement(out),
        "Actual DDFD outlet reads current E2 and must remain a numeric tick");
    const auto outlet=turnover_roundtrip(prepare_session_keeper_outlet(out,std::uint8_t{100}).state);
    require(outlet.phase==FieldSessionPhase::keeper_possession && outlet.current.field.side==0 && !outlet.current.field.ball_owner &&
        outlet.action->action==1 && !outlet.recovery->attack_subtype && outlet.current.field.ball_x==60 &&
        outlet.current.field.ball_y==100 && outlet.area_defense && outlet.human_defense_choices && !outlet.ball_trajectory &&
        !outlet.current.field.keepers[0].stun && outlet.area_sequence_result==1,
        "Actual DDFD temporary handoff fabricated flight or discarded the four known physical choice aliases");
    require(!opponent_area_shot_consumes_random(outlet),"Positioned DDFD temporary state requested a second random operation");
}
void direct_keeper_result_one_with_nonzero_elapsed_preserves_outlet_handoff() {
    auto s=direct_stunned_decision(true);s.current.field.elapsed=2;
    const auto out=turnover_roundtrip(acknowledge_session_keeper_outcome(s,*s.score,content()).state);
    require(out.phase==FieldSessionPhase::keeper_outlet_entry && out.current.field.side==0 &&
        out.current.field.elapsed==2 && out.current.field.keepers[0].stun==6 && !out.area_contact,
        "Direct stunned keeper result1 rejected preserved field elapsed on outlet entry");
    validate_opponent_area_shot_session_continuation(out);
    const auto outlet=turnover_roundtrip(prepare_session_keeper_outlet(out,std::uint8_t{100}).state);
    require(outlet.phase==FieldSessionPhase::keeper_possession && outlet.current.field.elapsed==2 &&
        outlet.action->action==1 && !outlet.current.field.ball_owner,
        "Direct DDFD keeper outlet rejected preserved field elapsed");
    validate_opponent_area_shot_session_continuation(outlet);
}
void unknown_fifth_remains_valid_at_the_direct_turnover_save_boundary() {
    const auto s=direct_stunned_decision(false);const auto out=turnover_roundtrip(acknowledge_session_keeper_outcome(s,*s.score,content()).state);
    require(out.phase==FieldSessionPhase::keeper_outlet_entry && !out.human_defense_choices && out.area_defense &&
        out.current.field.side==0 && out.current.field.ball_owner==12 && out.current.field.keepers[0].stun==6,
        "Direct keeper outcome required fabricated unknown raw choice bytes");
    validate_opponent_area_shot_session_continuation(out);
}
void scored_direct_keeper_result_requires_complete_raw_history_before_context_retirement() {
    auto known=direct_stunned_decision(true);known.area_sequence_result=0;known.keeper_decision->result_code=0;
    const auto goal=acknowledge_session_keeper_outcome(known,*known.score,content()).state;
    require(goal.phase==FieldSessionPhase::goal_celebration_pending && goal.score->right_goals==1 &&
        goal.boundary_restart && goal.boundary_restart->caller==BoundaryRestartCaller::scored_goal &&
        goal.human_defense_choices && !goal.area_defense,"Known raw history fixture failed its valid direct scored-goal handoff");
    for(unsigned i=0;i<4;++i)require(goal.human_defense_choices->actions[i]==known.area_defense->actions[i] &&
        goal.human_defense_choices->subtypes[i]==known.area_defense->subtypes[i],"Scored handoff discarded represented physical choices");
    auto partial=known;partial.human_defense_choices.reset();
    std::ostringstream original(std::ios::binary);write_phase_session(original,partial);
    rejects([&]{(void)acknowledge_session_keeper_outcome(partial,*partial.score,content());});
    std::ostringstream unchanged(std::ios::binary);write_phase_session(unchanged,partial);
    require(original.str()==unchanged.str() && partial.area_defense && !partial.human_defense_choices &&
        !partial.score->right_goals,"Rejected partial-history score changed its input or fabricated a fifth slot");
}
void completed_contact_preserves_power_then_advances_clock_and_cursor() {
    auto s=state();s.action->power=80;s.phase=FieldSessionPhase::keeper_area_defender_compared;
    s.area_defender_cursor=0;s.area_sequence_result=1;s.recovery->opposing_player=1;
    s.area_contact=AreaContactContext{0,3,0,0,40,20,20,5,128,1,false};
    s.special_move_context->move_cost43f=std::uint16_t{20};s.special_move_context->prepared_strength32=std::uint16_t{40};
    s.special_move_context->defense_effect445=std::uint8_t{0};s.special_move_context->defense_subtype43e=std::uint8_t{0};
    const auto clock=advance_opponent_area_shot_contact_clock(s,content());
    require(clock.state.current.clock.remaining==135 && clock.state.current.field.elapsed==2 &&
        clock.presentation.size()==2 && clock.presentation[0].id==6 && clock.presentation[1].id==7,
        "Area result clock lost the actual6 then7 presentation pair");
    FieldEncounterPresentation p{};
    const auto next=advance_opponent_area_shot_defender(acknowledge_opponent_area_shot_contact(clock.state,p).state).state;
    require(next.phase==FieldSessionPhase::keeper_area_defender_next && next.area_defender_cursor==1 &&
        !next.area_contact && next.action->power==80 && !next.experience->totals[0],
        "Initial area result1 incorrectly reduced power/awardedXP or retained an active consumed contact");
}
void exhausted_prefix_movement_retires_only_pointer_scratch_before_script_eight() {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_prefix_done;s.area_defender_cursor=2;s.area_sequence_result=1;
    s.action->power=80;s.recovery->opposing_player=2;
    const auto clock=advance_opponent_area_shot_prefix_clock(s,content()).state;
    require(clock.current.clock.remaining==135 && clock.current.field.elapsed==2,"Nonempty prefix did not use its provider timing");
    const auto out=dispatch_opponent_area_shot(clock,content(),std::uint8_t{0});
    require(out.state.phase==FieldSessionPhase::keeper_area_attack_continuation && out.presentation.size()==1 &&
        out.presentation[0].id==8 && !out.state.special_move_context->prepared_strength32 &&
        out.state.special_move_context->move_cost43f==90 && out.state.experience->totals[0]==3 &&
        !out.state.current.field.elapsed && !out.state.control->motion_requested,
        "C606/script8 dispatch preserved a fictitious32 strength or lost once-only attacker XP");
}
void attack_eight_acknowledgement_reaches_the_actual_approach_with_history_intact() {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_attack_continuation;s.area_defender_cursor=2;s.area_sequence_result=1;
    s.special_move_context->prepared_strength32.reset();s.recovery->opposing_player=2;
    FieldEncounterPresentation p{};p.facing=64;p.display_flags=std::uint8_t{1};
    const auto out=acknowledge_opponent_area_shot_attack(s,p,content()).state;
    require(out.phase==FieldSessionPhase::shot_approach_ready && !out.action->menu_route &&
        out.current.clock.remaining==135 && out.current.field.elapsed==2 && out.current.field.selected_defenders==2 &&
        out.area_defender_cursor==2 && out.area_sequence_result==1 && out.area_defense->actions[0]==3 &&
        out.human_defense_choices->subtypes[3]==128,"Script8 cleared physical prefix history or omitted its actual contact prelude");
    require(is_opponent_area_shot_session_continuation(out),"Typed away special approach has no independent continuation role");
    validate_opponent_area_shot_session_continuation(out);
    ShotApproachContent approach{};approach.inner_distance.fill(2);approach.outer_distance.fill(2);
    const auto target=prepare_opponent_area_shot_approach(out,approach).state;
    require(target.phase==FieldSessionPhase::shot_flight_pending && target.shot_flight->distance==18 &&
        target.shot_flight->destination==5 && target.shot_flight->counter==255 && !target.shot_flight->loose_ball &&
        target.current.field.selected_defenders==2 && target.area_defense && target.keeper_area && target.saved_ball_flight_flag==0,
        "Approach lost the actual initial-area prefix before E73E or inferred a loose special shot");
}
void terminal_dispatch_preserves_prefix_and_uses_the_actual_result_handler() {
    for(unsigned code:{2u,3u,4u}) {
        auto s=state();s.phase=FieldSessionPhase::keeper_area_terminal_result;s.area_defender_cursor=0;s.area_sequence_result=static_cast<std::uint8_t>(code);
        s.recovery->opposing_player=1;s.area_contact=AreaContactContext{0,3,0,0,40,20,20,5,128,static_cast<std::uint8_t>(code),false};
        s.special_move_context->move_cost43f=std::uint16_t{20};s.special_move_context->prepared_strength32=std::uint16_t{40};
        s.special_move_context->defense_effect445=std::uint8_t{0};s.special_move_context->defense_subtype43e=std::uint8_t{0};
        const auto out=dispatch_opponent_area_shot(s,content(),std::uint8_t{0}).state;
        require(out.phase==(code==2?FieldSessionPhase::ball_recovery:code==3?FieldSessionPhase::selected_defense_animation:
            FieldSessionPhase::field_restart_pending) && !out.special_move_context->prepared_strength32 &&
            out.current.field.selected_defenders==2 && out.scheduling->selected_ids[0]==1 &&
            out.area_contact->result==code && out.area_defender_cursor==0 && !out.ball_trajectory && !out.shot_flight,
            "Area terminal dispatch invented flight, erased the prefix, or chose the field action3 transfer branch");
        validate_opponent_area_shot_session_continuation(out);
        auto bad=out;bad.area_contact->defense_action=2;
        rejects([&]{validate_opponent_area_shot_session_continuation(bad);});
        bad=out;bad.area_contact->defense_subtype=1;
        rejects([&]{validate_opponent_area_shot_session_continuation(bad);});
        bad=out;bad.special_move_context->move_cost43f=std::uint16_t{21};
        rejects([&]{validate_opponent_area_shot_session_continuation(bad);});
        bad=out;bad.special_move_context->defense_effect445=std::uint8_t{1};
        rejects([&]{validate_opponent_area_shot_session_continuation(bad);});
        bad=out;bad.special_move_context->defense_subtype43e=std::uint8_t{1};
        rejects([&]{validate_opponent_area_shot_session_continuation(bad);});
    }
}
PhaseSessionState lifecycle_state(std::uint8_t action=0) {
    auto s=state();s.lifecycle=ClassicMatchLifecycleContext{};
    s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=std::uint8_t{0};
    s.lifecycle->opponent2b=std::uint8_t{3};s.special_move_context->story_stage2b=std::uint8_t{3};
    s.current.field.ball_x=76;s.current.field.ball_y=127;s.current.field.ball_cell=field_cell_at(76,127);
    for(auto& motion:s.current.field.motion){motion.x=static_cast<std::uint16_t>((76u<<8)|17u);motion.y=static_cast<std::uint16_t>((127u<<8)|211u);}
    s.current.field.roster[12].stamina=100;s.scheduling->selected_ids={1,2,77,88,99};
    s.action->action=action;s.recovery->attack_subtype=action?std::uint8_t{0}:std::uint8_t{16};
    s.keeper_menu_action=std::uint8_t{8};
    if(action==1)s.area_ai_target=PhaseSessionState::AreaAiTarget{13,66,0};
    return s;
}
ShotContent lifecycle_content() {
    auto c=content();c.ai_area_choice->cells[0]={41,0};
    c.field_players.generic_slot_offsets.fill(0);c.field_players.team_types={35};c.field_players.alternate={0};
    c.ai_goal_area_choice->profile_rows[35]=1;
    c.ai_area_choice->recipient_profile_rows={0};c.ai_area_choice->recipient_rows.resize(1);
    c.ai_area_choice->recipient_rows[0].fill(12); // Encoded preferred teammate13, strategy0.
    c.attack.moves[1]={{18,0,17,8}};c.attack.moves[4]={{19,0,23,16}};
    c.area_attack5=c.attack;c.area_attack5->moves[0]={{21,0,29,24}};c.area_attack5->strength_curve.fill(96);
    c.area_prefix_elapsed=std::array<std::uint8_t,7>{3,5,0,0,7,9,0};
    c.field_encounter_flow=FieldEncounterFlowContent{};c.field_encounter_flow->empty_elapsed[1]=4;
    return c;
}
void lifecycle_category_one_maps_candidates_to_actual_actions_and_retains_physical_history() {
    const std::array<std::uint8_t,4> actions{0,5,1,4};
    for(unsigned candidate=0;candidate<actions.size();++candidate) {
        auto s=lifecycle_state();s.phase=FieldSessionPhase::keeper_area_defense_complete;
        s.action->action=7;s.recovery->attack_subtype=128;s.current.field.roster[12].type=0;
        auto& receiver=s.current.field.motion[field_motion_index(13)];receiver.x=92u<<8;receiver.y=132u<<8;
        auto c=lifecycle_content();c.ai_goal_area_choice->rows[1].fill(static_cast<std::uint8_t>(candidate*17u));
        const auto old=bytes(s);const auto out=choose_opponent_area_shot_attack(s,c).state;
        require(out.phase==FieldSessionPhase::keeper_area_ai_chosen && out.action->action==actions[candidate] &&
            out.recovery->attack_subtype==(candidate?0:1) && out.keeper_menu_action==8 &&
            out.scheduling->selected_ids==s.scheduling->selected_ids && out.area_defender_cursor==224 &&
            out.area_sequence_result==3 && out.human_defense_choices->actions==s.human_defense_choices->actions &&
            out.special_move_context->defense_subtype43e==128 && bytes(s)==old,
            "Lifecycle category1 confused raw candidates with actions or normalized inactive043D/prefix/HDC");
        if(candidate==2)require(out.area_ai_target->recipient==13 && out.area_ai_target->cell==66,
            "Actual category1 pass failed its owning recipient selection");
        else require(!out.area_ai_target->recipient && !out.area_ai_target->cell,
            "A non-pass category1 choice fabricated a live recipient");
    }
}
void lifecycle_roles_accept_only_the_actual_four_actions_without_retiring_legacy_history() {
    for(const std::uint8_t action:{std::uint8_t{0},std::uint8_t{1},std::uint8_t{4},std::uint8_t{5}}) {
        auto s=lifecycle_state(action);require(is_opponent_area_shot_session_state(s),"Lifecycle category1 final action has no typed role");
        validate_opponent_area_shot_session_state(s);
        auto malformed=s;malformed.human_defense_choices->actions[3]=1;
        rejects([&]{validate_opponent_area_shot_session_state(malformed);});
    }
    auto bad=lifecycle_state(2);rejects([&]{validate_opponent_area_shot_session_state(bad);});
    bad=lifecycle_state(3);rejects([&]{validate_opponent_area_shot_session_state(bad);});
    auto legacy=state();legacy.action->action=1;
    rejects([&]{(void)prepare_opponent_area_shot_attack(legacy,lifecycle_content());});
}
void lifecycle_preparation_uses_each_actual_action_table_and_away_energy_policy_once() {
    const std::array<std::uint8_t,3> actions{1,4,5},effects{18,19,21},costs{17,23,29},flags{1,2,3};
    for(unsigned i=0;i<actions.size();++i) {
        const auto s=lifecycle_state(actions[i]);const auto old=bytes(s);
        const auto out=prepare_opponent_area_shot_attack(s,lifecycle_content()).state;
        require(out.phase==FieldSessionPhase::keeper_area_attack_prepared && out.action->action==actions[i] &&
            out.recovery->attack_subtype==128 && out.action->move_effect==effects[i] && out.action->move_flags==flags[i] &&
            out.special_move_context->move_cost43f==costs[i] && out.area_ai_target->cost==costs[i] &&
            out.action->power==(actions[i]==5?96:80) && out.special_move_context->prepared_strength32==out.action->power &&
            out.current.field.roster[12].stamina==100 && out.keeper_menu_action==8 && bytes(s)==old,
            "Category1 preparation used an action0 surrogate/provider, debited AI stamina or overwrote unrelated043D");
        rejects([&]{(void)prepare_opponent_area_shot_attack(out,lifecycle_content());});
    }
    auto missing=lifecycle_content();missing.area_attack5.reset();const auto s=lifecycle_state(5);
    rejects([&]{(void)prepare_opponent_area_shot_attack(s,missing);});
}
void lifecycle_pass_comparison_consumes_the_actual_group_and_one_human_debit() {
    auto s=lifecycle_state(1);s.phase=FieldSessionPhase::keeper_area_defenders_announced;
    s.action->power=80;s.area_defender_cursor=0;s.area_sequence_result=0;
    auto c=lifecycle_content();c.defense.moves[3][0]={0,0,37,0};
    c.field_comparison.attack_groups[1]=1;c.field_comparison.variation.resize(5,{1,128});
    c.field_comparison.eligibility.resize(5);c.field_comparison.variation[4]={1,64};
    const auto old=bytes(s);const auto out=compare_opponent_area_shot_defender(s,c).state;
    require(out.area_contact && out.area_contact->strength==20 && out.area_contact->score==255 &&
        out.area_contact->cost==37 && out.current.field.roster[1].stamina==363 &&
        out.current.field.roster[12].stamina==100 && out.action->power==80 && out.keeper_menu_action==3 &&
        out.special_move_context->move_cost43f==37 && out.special_move_context->defense_subtype43e==0 && bytes(s)==old,
        "Pass comparison spoofed shot0 grouping, omitted actual043D, or repeated/deferred the human debit");
}
void lifecycle_prefix_clocks_are_data_fed_by_the_actual_final_action() {
    const std::array<std::uint8_t,4> actions{0,1,4,5},elapsed{3,5,7,9};
    for(unsigned i=0;i<actions.size();++i) {
        auto s=lifecycle_state(actions[i]);s.phase=FieldSessionPhase::keeper_area_prefix_done;
        s.area_defender_cursor=2;s.area_sequence_result=0;s.current.field.elapsed=0;
        const auto out=advance_opponent_area_shot_prefix_clock(s,lifecycle_content()).state;
        require(out.phase==FieldSessionPhase::keeper_area_prefix_clock_done && out.current.field.elapsed==elapsed[i] &&
            out.current.clock.remaining==137u-elapsed[i] && out.action->action==actions[i] &&
            out.keeper_menu_action==8 && out.scheduling->selected_ids==s.scheduling->selected_ids,
            "Area prefix clock indexed shot0 rather than the actual final action");
    }
}
void lifecycle_empty_pass_uses_its_empty_flow_operand_and_preserves_unknown_history() {
    auto s=lifecycle_state(1);s.phase=FieldSessionPhase::keeper_area_prefix_done;s.area_sequence_result=0;
    s.current.field.selected_defenders=0;s.current.field.elapsed=0;s.area_defense.reset();s.human_defense_choices.reset();
    auto c=lifecycle_content();c.area_prefix_elapsed.reset();
    const auto out=advance_opponent_area_shot_prefix_clock(s,c).state;
    require(out.current.clock.remaining==133 && out.current.field.elapsed==4 && out.area_defender_cursor==224 &&
        !out.area_defense && !out.human_defense_choices && out.scheduling->selected_ids==s.scheduling->selected_ids,
        "Empty pass invented a shot tick, a nonempty-table read, a cursor reset or unknown HDC bytes");
    c.field_encounter_flow.reset();rejects([&]{(void)advance_opponent_area_shot_prefix_clock(s,c);});
}
PhaseSessionState lifecycle_attack_continuation(std::uint8_t action) {
    auto s=lifecycle_state(action);s.phase=FieldSessionPhase::keeper_area_attack_continuation;
    s.area_defender_cursor=2;s.area_sequence_result=0;s.special_move_context->prepared_strength32.reset();
    return s;
}
void lifecycle_pass_dispatch_reaches_c612_with_its_target_and_history() {
    auto s=lifecycle_attack_continuation(1);auto c=lifecycle_content();c.contact->field_elapsed.fill(0);
    const auto old=bytes(s);const auto out=acknowledge_opponent_area_shot_attack(s,{},c).state;
    require(out.phase==FieldSessionPhase::ordinary_pass_flight_target && out.action->action==1 && out.action->menu_route==1 &&
        out.area_ai_target->recipient==13 && out.area_ai_target->cell==66 && out.keeper_area->selection_counter==255 &&
        out.scheduling->selected_ids==s.scheduling->selected_ids && out.human_defense_choices->actions==s.human_defense_choices->actions &&
        out.keeper_menu_action==8 && out.area_defender_cursor==2 && bytes(s)==old,
        "Action1 used shot approach/E0DF or erased its C612 target and retained physical history");
    validate_opponent_area_shot_session_continuation(out);
}
void lifecycle_action4_compacts_only_the_physical_ids_and_clears_the_variant() {
    auto s=lifecycle_attack_continuation(4);s.current.field.selected_defenders=3;s.area_defender_cursor=3;
    s.scheduling->selected_ids={0,1,2,77,88};s.area_defense->actions={4,5,3,255};
    s.human_defense_choices->actions={4,5,3,255,0};s.area_defense->subtypes.fill(0);s.human_defense_choices->subtypes.fill(0);
    s.keeper_menu_action=std::uint8_t{3};auto c=lifecycle_content();c.contact->field_elapsed.fill(0);
    const auto out=acknowledge_opponent_area_shot_attack(s,{},c);
    require(out.state.phase==FieldSessionPhase::area_action4_encounters_pending && out.state.current.field.selected_defenders==1 &&
        out.state.scheduling->selected_ids==std::array<std::uint8_t,5>{1,1,2,77,88} &&
        out.state.human_defense_choices->actions==s.human_defense_choices->actions &&
        out.state.area_defense->actions==s.area_defense->actions && !out.state.recovery->ball_variant &&
        out.state.action->action==4 && out.state.keeper_menu_action==3 && out.state.area_defender_cursor==3 &&
        !out.presentation.empty() && out.presentation.back().kind==ControlPresentationKind::script && out.presentation.back().id==46,
        "Action4 compacted HDC/tails instead of only qualifying601 IDs, or missed realvariant0/script46");
    validate_opponent_area_shot_session_continuation(out.state);
}
unsigned event_requests(const OpponentAreaShotAdvance& result,std::uint8_t script) {
    unsigned count=0;for(const auto& p:result.presentation)
        if(p.kind==ControlPresentationKind::script && p.id==script)++count;
    return count;
}
void action5_status_wraps_before_the_signed_clamp_and_requests_only_the_actual_66() {
    const std::array<std::uint8_t,5> old{0,101,229,230,250},expected{26,127,127,0,20};
    for(const std::uint8_t random:{std::uint8_t{0},std::uint8_t{223}})for(unsigned n=0;n<old.size();++n) {
        auto s=lifecycle_attack_continuation(5);s.current.field.random_first=random;
        s.current.field.keepers[0]={7,99,old[n],0};s.current.field.keepers[1]={8,77,19,0};
        auto c=lifecycle_content();c.contact->field_elapsed.fill(0);c.contact->keeper_elapsed.fill(0);
        const auto before=bytes(s);const auto out=acknowledge_opponent_area_shot_attack(s,{},c);
        require(out.state.phase==FieldSessionPhase::keeper_event_pending && event_requests(out,66)==1 &&
            out.state.current.field.keepers[0].penalty==expected[n] && out.state.current.field.keepers[0].penalty_duration==4 &&
            out.state.current.field.keepers[0].timer==7 && out.state.current.field.keepers[1].penalty==19 &&
            out.state.current.field.keepers[1].penalty_duration==77 && out.state.current.field.keepers[1].timer==8 &&
            out.state.current.field.roster[12].stamina==100 && out.state.current.clock.remaining==137 && bytes(s)==before,
            "E596 replaced bytewrap-before-clamp with fullinteger saturation, charged stamina or skipped66");
    }
}
void action5_high_random_skips_status_and_66_but_keeps_the_numeric_projection_pending() {
    for(const std::uint8_t random:{std::uint8_t{224},std::uint8_t{255}}) {
        auto s=lifecycle_attack_continuation(5);s.current.field.random_first=random;
        s.current.field.keepers[0]={7,99,250,0};auto c=lifecycle_content();
        c.contact->field_elapsed.fill(0);c.contact->keeper_elapsed.fill(0);
        const auto out=acknowledge_opponent_area_shot_attack(s,{},c);
        require(out.state.phase==FieldSessionPhase::keeper_event_projection_pending && !event_requests(out,66) &&
            out.state.current.field.keepers[0].penalty==250 && out.state.current.field.keepers[0].penalty_duration==99 &&
            out.state.current.field.keepers[0].timer==7 && out.state.current.field.ball_x==76 &&
            out.state.current.field.ball_y==127 && out.state.current.field.ball_cell==41,
            "High E2 skipped the bank20 numeric event or manufactured status/presentation/XY writes");
    }
}
PhaseSessionState event_source(bool presentation_pending) {
    auto s=lifecycle_attack_continuation(5);
    s.phase=presentation_pending?FieldSessionPhase::keeper_event_pending:FieldSessionPhase::keeper_event_projection_pending;
    s.current.field.random_first=255;s.current.field.random_second=127;
    s.current.field.keepers[0]={7,4,26,0};s.current.field.keepers[1]={8,77,19,0};
    s.control->facing=64;s.control->motion_requested=169;s.control->display_parameter=109;
    s.experience->totals[10]=0x55a5;s.recovery->x_jitter_control=0;
    return s;
}
BallVelocityContent event_velocity() {BallVelocityContent c{};c.quarter_wave.fill(257);return c;}
void action5_actual66_ack_uses_explicit_velocity_lows_then_preserves_cell_and_other_physical_facts() {
    const auto s=event_source(true);const auto before=bytes(s);
    FieldEncounterPresentation p{64,0,std::uint8_t{1}};
    const auto out=project_opponent_area_keeper_event(s,p,OpponentAreaKeeperEventProjection{250,240,0},event_velocity()).state;
    require(out.phase==FieldSessionPhase::keeper_event_projected && out.current.field.ball_x==94 &&
        out.current.field.ball_y==145 && out.current.field.ball_cell==41 && out.current.field.random_first==255 &&
        out.current.field.random_second==127 && out.control->facing==64 && !out.control->motion_requested &&
        !out.control->display_parameter && out.experience->totals[10]==0x01a5 &&
        out.current.clock.remaining==137 && out.current.field.keepers[0].timer==7 &&
        out.current.field.keepers[0].penalty==26 && out.current.field.keepers[0].penalty_duration==4 &&
        out.current.field.keepers[1].penalty==19 && out.scheduling->selected_ids==s.scheduling->selected_ids &&
        out.human_defense_choices->actions==s.human_defense_choices->actions &&
        out.human_defense_choices->subtypes==s.human_defense_choices->subtypes &&
        out.keeper_area->selection_counter==255 && out.keeper_menu_action==8 &&
        out.area_defender_cursor==2 && out.area_sequence_result==0 && !out.ball_trajectory && !out.shot_flight && bytes(s)==before,
        "66 re-decided its saved branch from new RNG, projected from ballfractions, or claimed the later5FE/field boundary");
    validate_opponent_area_shot_session_continuation(out);
    p.display_flags.reset();const auto unknown=project_opponent_area_keeper_event(s,p,
        OpponentAreaKeeperEventProjection{250,240,0},event_velocity()).state;
    require(unknown.experience->totals[10]==0x55a5 && !unknown.control->display_parameter,
        "66 inferred an unobserved469 byte or lost its independently owned8E0 store");
    rejects([&]{(void)project_opponent_area_keeper_event(out,p,OpponentAreaKeeperEventProjection{250,240,0},event_velocity());});
}
void action5_skipped66_projects_without_consuming_or_inventing_a_presentation() {
    const auto s=event_source(false);const auto before=bytes(s);
    const auto out=project_opponent_area_keeper_event(s,{},OpponentAreaKeeperEventProjection{250,240,0},event_velocity()).state;
    require(out.phase==FieldSessionPhase::keeper_event_projected && out.current.field.ball_x==94 && out.current.field.ball_y==145 &&
        out.current.field.ball_cell==41 && out.control->facing==64 && out.control->motion_requested==169 &&
        out.control->display_parameter==109 && out.experience->totals[10]==0x55a5 &&
        out.current.field.random_first==255 && out.current.field.random_second==127 && bytes(s)==before,
        "Skipped66 invented its dirty8E/F/M/469 writes or omitted numericprojection");
    rejects([&]{(void)project_opponent_area_keeper_event(s,FieldEncounterPresentation{},
        OpponentAreaKeeperEventProjection{250,240,0},event_velocity());});
    rejects([&]{(void)project_opponent_area_keeper_event(s,{},std::nullopt,event_velocity());});
    rejects([&]{(void)project_opponent_area_keeper_event(s,{},OpponentAreaKeeperEventProjection{250,240,1},event_velocity());});
}
void action5_saved_event_roles_resume_both_codecs_without_changing_the_saved_branch() {
    for(const bool pending:{false,true}) {
        const auto input=event_source(pending);
        require(is_opponent_area_shot_session_continuation(input) &&
            opponent_area_shot_needs_acknowledgement(input)==pending && !opponent_area_shot_consumes_random(input),
            "Saved keeper event has no distinct ACK/numeric role");
        validate_opponent_area_shot_session_continuation(input);
        const auto restore=[](const PhaseSessionState& s) {
            std::ostringstream bare(std::ios::binary);write_phase_session(bare,s);
            std::istringstream bare_input(bare.str(),std::ios::binary);auto phase=load_phase_session(bare_input);
            MatchRuntimeState m{};m.session=phase;m.mode=MatchTimingMode::original_backed;
            m.random_values_known=true;m.retained_defense_action=std::uint8_t{8};m.ball_fraction=MatchBallFraction{17,211};
            const MatchContentIdentity identity{{23}};std::ostringstream full(std::ios::binary);write_match_save(full,m,identity);
            std::istringstream full_input(full.str(),std::ios::binary);const auto saved=load_match_save(full_input,identity);
            std::ostringstream again(std::ios::binary);write_match_save(again,saved,identity);
            require(full.str()==again.str() && saved.ball_fraction->x==17 && saved.ball_fraction->y==211 &&
                saved.retained_defense_action==8,"Event codec fabricated the fifth history byte, fractions or active043D");
            return saved.session;
        };
        const auto saved=restore(input);
        const auto out=project_opponent_area_keeper_event(saved,pending?
            std::optional<FieldEncounterPresentation>{FieldEncounterPresentation{64,0,std::uint8_t{1}}}:std::nullopt,
            OpponentAreaKeeperEventProjection{250,240,0},event_velocity()).state;
        const auto projected=restore(out);
        require(projected.phase==FieldSessionPhase::keeper_event_projected && projected.current.field.ball_cell==41 &&
            !opponent_area_shot_needs_acknowledgement(projected) && !opponent_area_shot_consumes_random(projected),
            "Projected event resumed as an ACK/random/cell-recompute operation");
    }
}
void action5_projection_rejects_missing_contradictory_or_unconsumed_observations_atomically() {
    const auto s=event_source(true);const auto before=bytes(s);const OpponentAreaKeeperEventProjection projection{250,240,0};
    const auto good=project_opponent_area_keeper_event(s,FieldEncounterPresentation{},projection,event_velocity()).state;
    require(good.phase==FieldSessionPhase::keeper_event_projected,"Valid event failed before atomic-observation checks");
    rejects([&]{(void)project_opponent_area_keeper_event(s,{},projection,event_velocity());});
    rejects([&]{(void)project_opponent_area_keeper_event(s,FieldEncounterPresentation{},std::nullopt,event_velocity());});
    auto p=FieldEncounterPresentation{};p.effect_random_first=std::uint8_t{0};
    rejects([&]{(void)project_opponent_area_keeper_event(s,p,projection,event_velocity());});
    p.effect_random_first.reset();p.result_effect_random_first=std::array<std::uint8_t,2>{0,0};
    rejects([&]{(void)project_opponent_area_keeper_event(s,p,projection,event_velocity());});
    auto bad=s;bad.lifecycle.reset();rejects([&]{(void)project_opponent_area_keeper_event(bad,FieldEncounterPresentation{},projection,event_velocity());});
    bad=s;bad.action->action=4;rejects([&]{(void)project_opponent_area_keeper_event(bad,FieldEncounterPresentation{},projection,event_velocity());});
    bad=s;bad.human_defense_choices->actions[3]=1;
    rejects([&]{(void)project_opponent_area_keeper_event(bad,FieldEncounterPresentation{},projection,event_velocity());});
    require(bytes(s)==before && s.control->display_parameter==109 && s.experience->totals[10]==0x55a5,
        "Rejected event changed its immutable physical source");
}
void lifecycle_script8_clears_its_actual_display_parameter_independently_of_469_and_66() {
    for(const std::uint8_t action:{std::uint8_t{1},std::uint8_t{4},std::uint8_t{5}}) {
        auto s=lifecycle_attack_continuation(action);s.control->display_parameter=109;
        s.current.field.random_first=255;s.experience->totals[10]=0x55a5;
        auto c=lifecycle_content();c.contact->field_elapsed.fill(0);
        const auto out=acknowledge_opponent_area_shot_attack(s,FieldEncounterPresentation{64,0,std::uint8_t{1}},c).state;
        require(!out.control->display_parameter && out.experience->totals[10]==0x01a5 && out.control->facing==64 &&
            !out.control->motion_requested && s.control->display_parameter==109 && s.experience->totals[10]==0x55a5,
            "Lifecycle script8 missed its independent ED53 clear or reused0469 as8E");
    }
}
void lifecycle_attack_continuation_and_flight_preserve_stale_retained_cell() {
    auto c=std::make_unique<ShotContent>(lifecycle_content());c->contact->field_elapsed.fill(0);c->contact->keeper_elapsed.fill(0);
    c->approach=ShotApproachContent{};c->approach->outer_distance.fill(18);c->approach->inner_distance.fill(18);
    MovementGeometryContent geometry{};geometry.direction_thresholds.fill(65535);
    BallVelocityContent velocity{};velocity.quarter_wave.fill(256);
    auto s=std::make_unique<PhaseSessionState>();
    auto tmp=std::make_unique<PhaseSessionState>();
    auto aux=std::make_unique<PhaseSessionState>();
    for(const bool with_hdc:{true,false}) {
        *s=lifecycle_attack_continuation(0);
        s->keeper_menu_action.reset();
        auto& f=s->current.field;
        f.ball_x=48;f.ball_y=96;f.ball_cell=6; // Retained stale 05FE from prior 801E while (48,96) -> cell 2.
        if(!with_hdc) {
            f.selected_defenders=0;s->area_defender_cursor=0;
            s->area_defense.reset();s->human_defense_choices.reset();
        }
        std::ostringstream out93(std::ios::binary);write_phase_session(out93,*s);
        std::istringstream in93(out93.str(),std::ios::binary);
        std::ostringstream rt93(std::ios::binary);write_phase_session(rt93,load_phase_session(in93));
        require(rt93.str()==out93.str(),"Stale-cell phase93 codec roundtrip failed");
        *tmp=acknowledge_opponent_area_shot_attack(*s,FieldEncounterPresentation{64,0,std::uint8_t{1}},*c,
            with_hdc?std::nullopt:std::optional<std::uint8_t>{std::uint8_t{3}}).state;
        require(tmp->phase==FieldSessionPhase::shot_approach_ready && tmp->current.field.ball_x==48 &&
            tmp->current.field.ball_y==96 && tmp->current.field.ball_cell==6,
            "Lifecycle stale-cell continuation failed to reach shot_approach_ready cleanly");
        *tmp=prepare_opponent_area_shot_approach(*tmp,*c->approach).state;
        require(tmp->phase==FieldSessionPhase::shot_flight_pending && tmp->current.field.ball_cell==6,
            "Lifecycle stale-cell approach failed to reach shot_flight_pending");
        *aux=begin_opponent_area_shot_flight(*tmp,{0,0,0,0},geometry,velocity);
        require(aux->phase==FieldSessionPhase::ball_advance_ready && aux->ball_trajectory &&
            aux->current.field.ball_x==48 && aux->current.field.ball_y==96 && aux->current.field.ball_cell==6 &&
            !aux->area_defense && !aux->keeper_area && !aux->area_ai_target &&
            aux->human_defense_choices.has_value()==with_hdc,
            "Lifecycle E73E failed on stale retained 05FE cell");
        *aux=advance_prepared_session_ball_cell(*aux).state;
        require((aux->phase==FieldSessionPhase::ball_cell_callback || aux->phase==FieldSessionPhase::ball_arrival_callback) &&
            aux->current.field.ball_cell==field_cell_at(aux->current.field.ball_x,aux->current.field.ball_y),
            "Lifecycle stale-cell ball step failed to resolve fresh cell");
        aux->current.field.ball_cell=6;
        if(aux->current.field.ball_cell!=field_cell_at(aux->current.field.ball_x,aux->current.field.ball_y))
            rejects([&]{validate_opponent_area_shot_session_continuation(*aux);});
        // Destination == retained cell enters ball_already_arrived directly.
        tmp->shot_flight->destination=6;
        *aux=begin_opponent_area_shot_flight(*tmp,{0,0,12,34},geometry,velocity);
        require(aux->phase==FieldSessionPhase::ball_already_arrived && aux->ball_trajectory &&
            aux->ball_trajectory->vx==12 && aux->ball_trajectory->vy==34,
            "Lifecycle stale-cell immediate arrival did not preserve prior velocities");
    }
    {
        *s=lifecycle_attack_continuation(0);
        s->keeper_menu_action.reset();
        s->current.field.ball_x=60;s->current.field.ball_y=116;
        s->current.field.ball_cell=field_cell_at(60,116);
        s->current.field.selected_defenders=0;s->area_defender_cursor=0;
        s->area_defense.reset();s->scheduling->selected_ids={3,0,0,0,0};
        *tmp=acknowledge_opponent_area_shot_attack(*s,FieldEncounterPresentation{64,0,std::uint8_t{1}},*c,
            std::uint8_t{3}).state;
        *tmp=prepare_opponent_area_shot_approach(*tmp,*c->approach).state;
        *aux=begin_opponent_area_shot_flight(*tmp,{0,0,0,0},geometry,velocity);
        require(aux->phase==FieldSessionPhase::ball_advance_ready &&
            aux->scheduling->selected_ids==std::array<std::uint8_t,5>{3,0,0,0,0} &&
            !aux->area_defense && !aux->keeper_area && !aux->area_ai_target &&
            is_field_shot_session_state(*aux),
            "Lifecycle coherent-cell E73E wiped inactive selected_ids tail or lost field-shot handoff");
    }
    *s=state(1);s->phase=FieldSessionPhase::keeper_area_attack_continuation;
    s->action->menu_route=0;s->area_defender_cursor=2;s->area_sequence_result=0;
    s->special_move_context->prepared_strength32.reset();
    s->current.field.ball_x=48;s->current.field.ball_y=96;s->current.field.ball_cell=6;
    rejects([&]{validate_opponent_area_shot_session_continuation(*s);});
    *s=lifecycle_attack_continuation(0);
    s->current.field.ball_x=40;s->current.field.ball_y=96;s->current.field.ball_cell=6;
    rejects([&]{validate_opponent_area_shot_session_continuation(*s);});
}
std::string session_bytes(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
PhaseSessionState session_roundtrip(const PhaseSessionState& s) {
    const auto raw=session_bytes(s);
    std::istringstream in(raw,std::ios::binary);auto loaded=load_phase_session(in);
    require(session_bytes(loaded)==raw,"CMJSESSION roundtrip changed opponent area pass bytes");
    return loaded;
}
PhaseSessionState pass_flight_match_roundtrip(const PhaseSessionState& s) {
    MatchRuntimeState match{};match.session=s;match.mode=MatchTimingMode::original_backed;
    match.random_values_known=true;
    if(s.keeper_menu_action)match.retained_defense_action=*s.keeper_menu_action;
    match.ball_fraction=MatchBallFraction{17,211};
    MatchContentIdentity identity{};identity[0]=1;
    std::ostringstream saved(std::ios::binary);write_match_save(saved,match,identity);
    std::istringstream saved_input(saved.str(),std::ios::binary);auto result=load_match_save(saved_input,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,result,identity);
    require(saved.str()==again.str() &&
        bool(result.session.human_defense_choices)==bool(s.human_defense_choices) &&
        !result.session.area_defense && !result.session.keeper_area && !result.session.area_contact &&
        result.session.keeper_menu_action==s.keeper_menu_action &&
        result.session.physical_ball_distance62b==s.physical_ball_distance62b &&
        result.ball_fraction->x==17 && result.ball_fraction->y==211,
        "CMJMATCH roundtrip changed opponent area pass flight bytes or physical history");
    return result.session;
}
void lifecycle_pass_flight_retires_area_containers_handles_ready_arrival_and_rejects_atomically() {
    auto c=std::make_unique<ShotContent>(lifecycle_content());c->contact->field_elapsed.fill(0);
    MovementGeometryContent geometry{};geometry.direction_thresholds.fill(65535);
    BallVelocityContent velocity{};velocity.quarter_wave.fill(256);

    auto cont=std::make_unique<PhaseSessionState>();
    auto target_state=std::make_unique<PhaseSessionState>();
    auto work=std::make_unique<PhaseSessionState>();
    auto out_s=std::make_unique<PhaseSessionState>();
    for(const bool with_hdc:{true,false}) {
        *cont=lifecycle_attack_continuation(1);
        cont->area_ai_target->cost=17;
        cont->special_move_context->move_cost43f=std::uint16_t{17};
        cont->special_move_context->retained_area_counter61a=std::nullopt;
        cont->recovery->x_jitter_control=19;
        if(!with_hdc) {
            cont->current.field.selected_defenders=0;cont->area_defender_cursor=0;
            cont->area_defense=KeeperAreaDefenseContext{}; // Retained area_defense even with count 0 must still retire.
            cont->human_defense_choices.reset();cont->keeper_menu_action.reset();
        }
        *target_state=acknowledge_opponent_area_shot_attack(*cont,{},*c,
            with_hdc?std::nullopt:std::optional<std::uint8_t>{std::uint8_t{3}}).state;
        require(target_state->phase==FieldSessionPhase::ordinary_pass_flight_target,"Expected C612 target handoff");

        // 1) Ready branch: move named recipient 13 to cell 141 (!= ball_cell 41).
        *work=*target_state;
        work->current.field.motion[field_motion_index(13)].x=140u<<8;
        work->current.field.motion[field_motion_index(13)].y=120u<<8;
        const auto expected_dest=field_cell_at(140,120);
        const auto ready_in_raw=session_bytes(*work);
        *out_s=session_roundtrip(begin_opponent_area_pass_flight(
            *work,{17,211,0x1234,0x5678},std::uint16_t{7},geometry,velocity));
        require(session_bytes(*work)==ready_in_raw,"begin_opponent_area_pass_flight mutated input");
        require(out_s->phase==FieldSessionPhase::ordinary_pass_flight_ready &&
            is_saved_classic_field_pass(*out_s) && !is_opponent_area_shot_session_continuation(*out_s) &&
            !out_s->keeper_area && !out_s->area_defense && !out_s->area_contact &&
            out_s->saved_ball_flight_flag==1 && !out_s->current.field.selected_defenders && !out_s->current.field.elapsed &&
            out_s->shot_flight && out_s->shot_flight->distance==7 && out_s->shot_flight->destination==expected_dest &&
            out_s->shot_flight->counter==255 && !out_s->shot_flight->loose_ball &&
            out_s->physical_ball_distance62b==std::uint8_t{7} &&
            out_s->area_ai_target && out_s->area_ai_target->recipient==13 &&
            out_s->area_ai_target->cell==expected_dest && !out_s->area_ai_target->cost &&
            out_s->ball_trajectory &&
            out_s->ball_trajectory->x==static_cast<std::uint16_t>((76u<<8)|17u) &&
            out_s->ball_trajectory->y==static_cast<std::uint16_t>((127u<<8)|211u) &&
            out_s->ball_trajectory->flags==1 &&
            out_s->ball_trajectory->direction==out_s->recovery->x_jitter_control &&
            out_s->scheduling->selected_ids==target_state->scheduling->selected_ids &&
            out_s->area_defender_cursor==target_state->area_defender_cursor &&
            out_s->area_sequence_result==target_state->area_sequence_result &&
            out_s->special_move_context->move_cost43f==std::uint16_t{17} &&
            out_s->current.field.roster[12].stamina==100 &&
            out_s->human_defense_choices.has_value()==with_hdc &&
            out_s->keeper_menu_action==target_state->keeper_menu_action,
            "Opponent area pass ready flight lost history, failed area_defense retirement, or missed trajectory setup");
        if(with_hdc) {
            require(out_s->human_defense_choices->actions==target_state->human_defense_choices->actions &&
                out_s->human_defense_choices->subtypes==target_state->human_defense_choices->subtypes,
                "Opponent area pass ready flight altered retained HDC");
        }
        (void)pass_flight_match_roundtrip(*out_s);
        validate_saved_classic_field_pass(*out_s);
        *work=advance_ordinary_pass_ball_cell(*out_s).state;
        require((work->phase==FieldSessionPhase::ordinary_pass_flight_callback ||
            work->phase==FieldSessionPhase::ordinary_pass_flight_arrival) &&
            work->current.field.ball_cell==field_cell_at(work->current.field.ball_x,work->current.field.ball_y),
            "Opponent area pass ready flight did not advance cleanly through ordinary pass ball step");

        // 2) Arrival branch: recipient 13 in the same cell as ball_cell (41), plus auxiliary counter 38.
        *work=*target_state;
        work->action->auxiliary=128;
        work->current.field.motion[field_motion_index(13)].x=76u<<8;
        work->current.field.motion[field_motion_index(13)].y=127u<<8;
        *out_s=session_roundtrip(begin_opponent_area_pass_flight(
            *work,{17,211,0x1234,0x5678},std::uint16_t{3},geometry,velocity));
        require(out_s->phase==FieldSessionPhase::ordinary_pass_flight_arrival &&
            is_saved_classic_field_pass(*out_s) && !is_opponent_area_shot_session_continuation(*out_s) &&
            !out_s->keeper_area && !out_s->area_defense && !out_s->area_contact &&
            out_s->saved_ball_flight_flag==1 && !out_s->current.field.selected_defenders &&
            !out_s->current.field.elapsed && out_s->shot_flight && out_s->shot_flight->distance==3 &&
            out_s->shot_flight->destination==out_s->current.field.ball_cell &&
            out_s->shot_flight->counter==38 && !out_s->shot_flight->loose_ball &&
            out_s->physical_ball_distance62b==std::uint8_t{3} &&
            out_s->area_ai_target && !out_s->area_ai_target->cost &&
            out_s->ball_trajectory && out_s->ball_trajectory->vx==0x1234 &&
            out_s->ball_trajectory->vy==0x5678 && out_s->ball_trajectory->direction==19 &&
            out_s->recovery->x_jitter_control==19 && out_s->ball_trajectory->flags==1,
            "Opponent area pass arrival flight lost prior velocity/direction or retained consumed containers");
        (void)pass_flight_match_roundtrip(*out_s);
        validate_saved_classic_field_pass(*out_s);
        *work=continue_ordinary_pass_reception(*out_s);
        require(work->phase==FieldSessionPhase::ordinary_pass_received && work->current.field.ball_owner==13,
            "Opponent area pass arrival did not hand off to ordinary reception");

        // 3) Stale retained ball_cell (ball at (48,96) -> cell 2, retained ball_cell=6) preserves cached arrival/ready.
        *work=*target_state;
        work->current.field.ball_x=48;work->current.field.ball_y=96;work->current.field.ball_cell=6;
        work->current.field.motion[field_motion_index(13)].x=48u<<8;
        work->current.field.motion[field_motion_index(13)].y=128u<<8; // cell 6
        *out_s=session_roundtrip(begin_opponent_area_pass_flight(
            *work,{0,0,12,34},std::uint16_t{4},geometry,velocity));
        require(out_s->phase==FieldSessionPhase::ordinary_pass_flight_arrival &&
            out_s->current.field.ball_cell==6 && out_s->shot_flight->destination==6 &&
            out_s->ball_trajectory->vx==12 && out_s->ball_trajectory->vy==34,
            "Stale retained cell did not preserve immediate arrival");
        work->current.field.motion[field_motion_index(13)].x=140u<<8;
        work->current.field.motion[field_motion_index(13)].y=120u<<8; // cell 141 != 6
        *out_s=session_roundtrip(begin_opponent_area_pass_flight(
            *work,{0,0,12,34},std::uint16_t{4},geometry,velocity));
        require(out_s->phase==FieldSessionPhase::ordinary_pass_flight_ready &&
            out_s->current.field.ball_cell==6 && out_s->shot_flight->destination==expected_dest,
            "Stale retained cell did not preserve ready flight");
    }

    // 3) Atomic rejections.
    *work=acknowledge_opponent_area_shot_attack(lifecycle_attack_continuation(1),{},*c).state;
    work->current.field.motion[field_motion_index(13)].x=140u<<8;
    work->current.field.motion[field_motion_index(13)].y=120u<<8;
    const auto good_raw=session_bytes(*work);

    rejects([&]{(void)begin_opponent_area_pass_flight(*work,{17,211,0,0},std::uint16_t{256},geometry,velocity);});
    {
        *out_s=*work;out_s->phase=FieldSessionPhase::keeper_area_attack_continuation;
        rejects([&]{(void)begin_opponent_area_pass_flight(*out_s,{17,211,0,0},std::uint16_t{3},geometry,velocity);});
        *out_s=*work;out_s->current.field.side=0;
        rejects([&]{(void)begin_opponent_area_pass_flight(*out_s,{17,211,0,0},std::uint16_t{3},geometry,velocity);});
        *out_s=*work;out_s->action->action=0;
        rejects([&]{(void)begin_opponent_area_pass_flight(*out_s,{17,211,0,0},std::uint16_t{3},geometry,velocity);});
        *out_s=*work;out_s->lifecycle.reset();
        rejects([&]{(void)begin_opponent_area_pass_flight(*out_s,{17,211,0,0},std::uint16_t{3},geometry,velocity);});
        *out_s=*work;out_s->area_defense.reset();
        rejects([&]{(void)begin_opponent_area_pass_flight(*out_s,{17,211,0,0},std::uint16_t{3},geometry,velocity);});
        *out_s=*work;out_s->current.field.ball_x=40;
        rejects([&]{(void)begin_opponent_area_pass_flight(*out_s,{17,211,0,0},std::uint16_t{3},geometry,velocity);});
        *out_s=*work;out_s->current.field.motion[field_motion_index(13)].x=40u<<8;
        rejects([&]{(void)begin_opponent_area_pass_flight(*out_s,{17,211,0,0},std::uint16_t{3},geometry,velocity);});
        *out_s=*work;out_s->human_defense_choices->actions[0]^=1;
        rejects([&]{(void)begin_opponent_area_pass_flight(*out_s,{17,211,0,0},std::uint16_t{3},geometry,velocity);});
        *out_s=*work;out_s->area_contact=AreaContactContext{};
        rejects([&]{(void)begin_opponent_area_pass_flight(*out_s,{17,211,0,0},std::uint16_t{3},geometry,velocity);});
        *out_s=begin_opponent_area_pass_flight(*work,{17,211,0,0},std::uint16_t{3},geometry,velocity);
        rejects([&]{(void)begin_opponent_area_pass_flight(*out_s,{17,211,0,0},std::uint16_t{3},geometry,velocity);});
    }
    require(session_bytes(*work)==good_raw,"Rejected opponent area pass flight mutated source bytes");
}
PhaseSessionState route2_state(std::uint8_t action=4,std::uint8_t ball_x=183,std::uint8_t ball_y=152) {
    auto s=lifecycle_state(action);
    s.action->menu_route=2;
    s.current.field.ball_x=ball_x;s.current.field.ball_y=ball_y;
    s.current.field.ball_cell=field_cell_at(ball_x,ball_y);
    for(auto& motion:s.current.field.motion) {
        motion.x=static_cast<std::uint16_t>((unsigned(ball_x)<<8)|17u);
        motion.y=static_cast<std::uint16_t>((unsigned(ball_y)<<8)|211u);
    }
    s.area_defense->actions={2,4,255,255};
    s.human_defense_choices->actions={2,4,255,255,0};
    return s;
}
ShotContent route2_content() {
    auto c=lifecycle_content();
    c.special_moves.reset();
    c.ai_goal_area_choice.reset();
    const auto cell=field_cell_at(static_cast<std::uint8_t>(183u^255u),static_cast<std::uint8_t>(152u^255u));
    c.ai_area_choice->cells[0]={cell,0};
    c.ai_area_choice->profile_rows={1};
    c.ai_area_choice->rows.resize(2);
    c.area_attack6=c.attack;
    c.area_attack6->moves[0]={{252,0,17,0},{252,0,0,8}};
    c.area_attack6->strength_curve.fill(88);
    c.area_comparison=AreaComparisonContent{};
    c.area_comparison->attack_groups={0,0,0,0,1,0,2};
    c.area_comparison->defense_groups={0,0,0,0,1};
    c.area_comparison->thresholds={200,100,50,0};
    c.area_comparison->variation.fill({1,64});
    c.field_comparison.eligibility.assign(10,128);
    c.defense.moves[2].resize(2);c.defense.moves[2][0]={0,0,50,0};
    c.defense.moves[4].resize(2);c.defense.moves[4][0]={0,0,40,0};
    (*c.area_prefix_elapsed)[6]=2;
    c.capture_clearance=CaptureClearanceContent{};
    c.capture_clearance->destinations.fill({76,84});
    c.capture_clearance->distance_adjustment=4;
    return c;
}
void route2_roles_and_guardrails() {
    {
        auto empty=route2_state();
        empty.phase=FieldSessionPhase::keeper_area_choices_done;
        empty.current.field.selected_defenders=0;
        empty.scheduling->selected_ids={};
        empty.area_defense.reset();empty.human_defense_choices.reset();
        empty.area_ai_target.reset();
        require(is_opponent_area_shot_session_state(empty),"Empty route2 choices_done state missing role");
        validate_opponent_area_shot_session_state(empty);

        auto done=route2_state();
        done.phase=FieldSessionPhase::keeper_area_defense_complete;
        done.area_ai_target.reset();
        require(is_opponent_area_shot_session_state(done),"Defended route2 defense_complete state missing role");
        validate_opponent_area_shot_session_state(done);

        auto bad_keeper_id=done;
        bad_keeper_id.scheduling->selected_ids[0]=0;
        bad_keeper_id.area_defense->actions[0]=4;
        bad_keeper_id.human_defense_choices->actions[0]=4;
        rejects([&]{validate_opponent_area_shot_session_state(bad_keeper_id);});
    }
    for(const std::uint8_t action:{std::uint8_t{1},std::uint8_t{4},std::uint8_t{6}}) {
        auto s=route2_state(action);
        require(is_opponent_area_shot_session_state(s),"Route2 action missing opponent area role");
        validate_opponent_area_shot_session_state(s);
        if(action==6) {
            s.recovery->attack_subtype=1;validate_opponent_area_shot_session_state(s);
            s.recovery->attack_subtype=129;validate_opponent_area_shot_session_state(s);
            auto bad_sub=s;bad_sub.recovery->attack_subtype=2;
            rejects([&]{validate_opponent_area_shot_session_state(bad_sub);});
        }
        auto keeper_slot=route2_state(action);
        keeper_slot.scheduling->selected_ids[0]=0;
        keeper_slot.area_defense->actions[0]=4;
        keeper_slot.human_defense_choices->actions[0]=4;
        rejects([&]{validate_opponent_area_shot_session_state(keeper_slot);});
    }
    for(const std::uint8_t disallowed:{std::uint8_t{0},std::uint8_t{5}}) {
        auto bad=route2_state(disallowed);
        if(disallowed==0)bad.recovery->attack_subtype=1;
        require(!is_opponent_area_shot_session_state(bad),"Route2 admitted route1-only action");
        rejects([&]{validate_opponent_area_shot_session_state(bad);});
    }
    auto no_life=state();
    no_life.action->menu_route=2;
    require(!is_opponent_area_shot_session_state(no_life),"Legacy non-lifecycle admitted menu_route 2");
    rejects([&]{validate_opponent_area_shot_session_state(no_life);});
    rejects([&]{(void)choose_opponent_area_shot_attack(no_life,route2_content());});
}
void route2_chooser_plans_actions_and_fallback() {
    const std::array<std::uint8_t,4> candidates{0,1,2,3};
    const std::array<std::uint8_t,4> actions{4,6,1,6};
    const std::array<std::uint8_t,4> subtypes{0,0,0,1};
    auto s=std::make_unique<PhaseSessionState>();
    auto c=std::make_unique<ShotContent>();
    auto out=std::make_unique<PhaseSessionState>();
    for(unsigned i=0;i<candidates.size();++i) {
        *s=route2_state(1);
        s->phase=FieldSessionPhase::keeper_area_choices_done;
        s->current.field.selected_defenders=0;
        s->scheduling->selected_ids={};
        s->area_defense.reset();s->human_defense_choices.reset();
        s->area_ai_target.reset();
        s->current.field.roster[12].type=0;
        auto& recv=s->current.field.motion[field_motion_index(13)];
        recv.x=92u<<8;recv.y=132u<<8;
        *c=route2_content();
        c->ai_area_choice->rows[1][12]=static_cast<std::uint8_t>(candidates[i]*17u);
        const auto old=bytes(*s);
        *out=choose_opponent_area_shot_attack(*s,*c).state;
        require(out->phase==FieldSessionPhase::keeper_area_ai_chosen &&
            out->action->menu_route==2 && out->action->action==actions[i] &&
            out->recovery->attack_subtype==subtypes[i] && bytes(*s)==old,
            "Route2 chooser mismatched 1C:875D candidate->(action,subtype)");
        if(candidates[i]==2) {
            require(out->area_ai_target && out->area_ai_target->recipient==13 &&
                out->area_ai_target->cell==field_cell_at(92,132),
                "Route2 candidate 2 pass missed recipient 13 target");
        } else {
            require(out->area_ai_target && !out->area_ai_target->recipient && !out->area_ai_target->cell,
                "Route2 non-pass candidate populated pass target");
        }
    }
    // Candidate 2 fallback to (4, 0) preserves (random>>1)|128 when no recipient qualifies.
    *s=route2_state(1);
    s->phase=FieldSessionPhase::keeper_area_defense_complete;
    s->area_ai_target.reset();
    s->current.field.roster[12].type=0;
    s->current.field.random_first=16;s->current.field.random_second=0;
    for(unsigned id=12;id<=21;++id) {
        s->current.field.motion[field_motion_index(static_cast<std::uint8_t>(id))].x=200u<<8;
        s->current.field.motion[field_motion_index(static_cast<std::uint8_t>(id))].y=124u<<8;
    }
    *c=route2_content();
    c->ai_area_choice->rows[1][12]=2u<<4;
    c->ai_area_choice->recipient_rows[0].fill(13); // strategy 1, target 13 (ahead at 200 > 183)
    *out=choose_opponent_area_shot_attack(*s,*c).state;
    require(out->phase==FieldSessionPhase::keeper_area_ai_chosen && out->action->action==4 &&
        !out->recovery->attack_subtype && out->current.field.random_first==136 &&
        !out->area_ai_target->recipient && !out->area_ai_target->cell,
        "Route2 candidate 2 fallback lost action 4 or random mutation");
    c->ai_area_choice.reset();
    rejects([&]{(void)choose_opponent_area_shot_attack(*s,*c);});
}
void route2_prepare_compare_clock_and_dispatch() {
    auto c=std::make_unique<ShotContent>(route2_content());
    auto s=std::make_unique<PhaseSessionState>();
    auto tmp=std::make_unique<PhaseSessionState>();
    auto scratch_c=std::make_unique<ShotContent>();
    // 1) Action 6 prepare preserves subtype 1 (+ bit 7 when random_first < 8) and does not debit side 11 stamina.
    for(const std::uint8_t sub:{std::uint8_t{0},std::uint8_t{1}}) {
        *s=route2_state(6);
        s->recovery->attack_subtype=sub;
        s->current.field.random_first=sub?std::uint8_t{0}:std::uint8_t{8};
        s->current.field.random_second=0;
        const auto old=bytes(*s);
        *tmp=prepare_opponent_area_shot_attack(*s,*c).state;
        require(tmp->phase==FieldSessionPhase::keeper_area_attack_prepared && tmp->action->action==6 &&
            tmp->recovery->attack_subtype==static_cast<std::uint8_t>(sub?(sub|128u):0u) &&
            tmp->action->power==(sub?88u:45u) && tmp->action->move_flags==(sub?1u:0u) &&
            tmp->current.field.roster[12].stamina==100 &&
            tmp->area_ai_target->cost==(sub?0u:17u) && bytes(*s)==old,
            "Route2 action6 prepare altered stamina or dropped area_attack6 subtype/flags");
    }
    *scratch_c=*c;scratch_c->area_attack6.reset();
    rejects([&]{(void)prepare_opponent_area_shot_attack(route2_state(6),*scratch_c);});

    // 2) Prefix clock: empty route2 action6 uses $9109[6] == 1; non-empty uses area_prefix_elapsed[6].
    {
        *s=route2_state(6);
        s->phase=FieldSessionPhase::keeper_area_prefix_done;
        s->current.field.selected_defenders=0;
        s->area_defender_cursor=0;s->area_sequence_result=0;
        s->area_defense.reset();s->human_defense_choices.reset();
        s->scheduling->selected_ids={};s->current.field.elapsed=0;
        *scratch_c=*c;scratch_c->area_prefix_elapsed.reset();scratch_c->initial_area_actions.reset();scratch_c->field_encounter_flow.reset();
        *tmp=advance_opponent_area_shot_prefix_clock(*s,*scratch_c).state;
        require(tmp->phase==FieldSessionPhase::keeper_area_prefix_clock_done && tmp->current.field.elapsed==1 &&
            tmp->current.clock.remaining==136,"Route2 empty action6 did not apply $9109[6] == 1");
    }
    {
        *s=route2_state(6);
        s->phase=FieldSessionPhase::keeper_area_prefix_done;
        s->area_defender_cursor=2;s->area_sequence_result=0;s->current.field.elapsed=0;
        *tmp=advance_opponent_area_shot_prefix_clock(*s,*c).state;
        require(tmp->current.field.elapsed==2 && tmp->current.clock.remaining==135,
            "Route2 non-empty action6 did not index area_prefix_elapsed[6]");
    }

    // 3) Compare via select_area_comparison (skip 5/6, compare 2/4) & terminal player_control/deflection on route 2.
    {
        *s=route2_state(6);
        s->phase=FieldSessionPhase::keeper_area_defenders_announced;
        s->action->power=20;s->area_defender_cursor=0;s->area_sequence_result=0;
        s->recovery->attack_subtype=129;
        s->area_defense->actions={6,4,255,255};
        s->human_defense_choices->actions={6,4,255,255,0};
        *s=compare_opponent_area_shot_defender(*s,*c).state;
        require(s->phase==FieldSessionPhase::keeper_area_defender_next &&
            s->area_defender_cursor==1 && !s->area_contact &&
            s->current.field.roster[1].stamina==400,"Route2 skip action 6 debited or compared");
        *scratch_c=*c;scratch_c->area_comparison.reset();
        rejects([&]{(void)compare_opponent_area_shot_defender(*s,*scratch_c);});
        *s=compare_opponent_area_shot_defender(*s,*c).state;
        require(s->phase==FieldSessionPhase::keeper_area_defender_compared && s->area_contact &&
            s->area_contact->defense_action==4 && s->current.field.roster[2].stamina==360 &&
            s->keeper_menu_action==std::uint8_t{4},"Route2 action 4 did not compare via select_area_comparison");
        // Terminal result 3 with defense_action 2 -> player_control (side 0, menu_route 2, action 6).
        s->area_contact->defense_action=2;s->area_defense->actions[1]=2;s->human_defense_choices->actions[1]=2;
        s->keeper_menu_action=std::uint8_t{2};
        s->area_contact->result=3;s->area_sequence_result=3;
        s->phase=FieldSessionPhase::keeper_area_terminal_result;
        *tmp=dispatch_opponent_area_shot(*s,*c,std::uint8_t{0}).state;
        require(tmp->phase==FieldSessionPhase::player_control && tmp->current.field.side==0 &&
            tmp->current.field.ball_owner==2 && tmp->action->menu_route==2 && tmp->action->action==6,
            "Route2 tackle turnover did not hand control cleanly under continuation");
        // Terminal result 3 with defense_action 4 -> selected_defense_animation -> deflection clearance.
        s->area_contact->defense_action=4;s->area_defense->actions[1]=4;s->human_defense_choices->actions[1]=4;
        s->keeper_menu_action=std::uint8_t{4};
        *tmp=dispatch_opponent_area_shot(*s,*c,std::uint8_t{0}).state;
        require(tmp->phase==FieldSessionPhase::selected_defense_animation && tmp->action->menu_route==2,
            "Route2 block result 3 failed continuation validation");
        const auto defl=prepare_opponent_area_shot_deflection(*tmp,*c->capture_clearance,std::uint8_t{0});
        require(defl.state.phase==FieldSessionPhase::capture_clearance_flight && defl.state.action->menu_route==2,
            "Route2 block deflection rejected continuation");
    }

    // 4) Action 6 -> area_action6_destination_pending (phase 104) with E6CF/E6C8 + side 11 retained + roundtrip.
    {
        *s=route2_state(6);
        s->phase=FieldSessionPhase::keeper_area_attack_continuation;
        s->area_defender_cursor=2;s->area_sequence_result=0;
        s->special_move_context->prepared_strength32.reset();
        s->recovery->attack_subtype=129;
        s->current.field.random_first=51;
        c->contact->field_elapsed.fill(0);
        const auto old=bytes(*s);
        *tmp=acknowledge_opponent_area_shot_attack(*s,{},*c).state;
        require(tmp->phase==FieldSessionPhase::area_action6_destination_pending &&
            tmp->current.field.side==11 && tmp->current.field.ball_x==179 && tmp->current.field.ball_y==171 &&
            tmp->current.field.ball_cell==field_cell_at(179,171) &&
            tmp->area_ai_target && !tmp->area_ai_target->recipient &&
            tmp->area_ai_target->cell==tmp->current.field.ball_cell &&
            tmp->physical_ball_distance62b==std::uint8_t{4} && !tmp->keeper_area && !tmp->area_contact &&
            tmp->area_defense && tmp->keeper_menu_action==std::uint8_t{8} && bytes(*s)==old,
            "Route2 action6 acknowledgement failed to enter area_action6_destination_pending cleanly");
        validate_phase_session(*tmp);
        *tmp=session_roundtrip(*tmp);
        require(tmp->phase==FieldSessionPhase::area_action6_destination_pending &&
            tmp->current.field.ball_x==179 && tmp->area_ai_target->cell==tmp->current.field.ball_cell,
            "Route2 action6 CMJSESSION roundtrip failed");
        auto match=std::make_unique<MatchRuntimeState>();match->session=*tmp;match->mode=MatchTimingMode::original_backed;
        match->random_values_known=true;match->retained_defense_action=std::uint8_t{8};
        MatchContentIdentity identity{};identity[0]=1;
        std::ostringstream saved(std::ios::binary);write_match_save(saved,*match,identity);match.reset();
        std::istringstream in(saved.str(),std::ios::binary);
        const auto loaded=std::make_unique<MatchRuntimeState>(load_match_save(in,identity));
        require(loaded->session.phase==FieldSessionPhase::area_action6_destination_pending &&
            loaded->session.physical_ball_distance62b==std::uint8_t{4},
            "Route2 action6 CMJMATCH roundtrip failed");

        *scratch_c=*c;scratch_c->capture_clearance.reset();
        rejects([&]{(void)acknowledge_opponent_area_shot_attack(*s,{},*scratch_c);});
        *tmp=*s;tmp->phase=FieldSessionPhase::attack_clock_added_time;
        tmp->current.clock.remaining=0;tmp->current.clock.extra_time=5;tmp->current.field.elapsed=1;
        rejects([&]{(void)resume_opponent_area_shot_attack_clock(*tmp);});
        const auto resumed=resume_opponent_area_shot_attack_clock(*tmp,&*c->capture_clearance).state;
        require(resumed.phase==FieldSessionPhase::area_action6_destination_pending &&
            resumed.current.field.ball_x==179 && resumed.physical_ball_distance62b==std::uint8_t{4},
            "Route2 action6 added-time resume with capture_clearance failed");
        require(bytes(*s)==old,"Rejected route2 action6 mutated input");
    }

    // 5) Action 1 -> 344 -> pass flight, and Action 4 -> area_action4 on route 2.
    {
        *scratch_c=*c;scratch_c->contact->field_elapsed.fill(0);
        *s=route2_state(1);s->phase=FieldSessionPhase::keeper_area_attack_continuation;
        s->area_defender_cursor=2;s->area_sequence_result=0;s->special_move_context->prepared_strength32.reset();
        *tmp=acknowledge_opponent_area_shot_attack(*s,{},*scratch_c).state;
        require(tmp->phase==FieldSessionPhase::ordinary_pass_flight_target && tmp->action->menu_route==2,
            "Route2 action1 did not reach ordinary_pass_flight_target");
        *s=route2_state(4);s->phase=FieldSessionPhase::keeper_area_attack_continuation;
        s->area_defender_cursor=2;s->area_sequence_result=0;s->special_move_context->prepared_strength32.reset();
        s->area_defense->actions={5,2,255,255};s->human_defense_choices->actions={5,2,255,255,0};
        *tmp=acknowledge_opponent_area_shot_attack(*s,{},*scratch_c).state;
        require(tmp->phase==FieldSessionPhase::area_action4_encounters_pending && tmp->action->menu_route==2 &&
            tmp->current.field.selected_defenders==1,"Route2 action4 did not reach encounters_pending");
    }
}
void lifecycle_unopposed_retained_keeper_actions_seven_to_nine() {
    const auto field_base=std::make_unique<PhaseSessionState>(lifecycle_attack_continuation(0));
    field_base->current.field.selected_defenders=0;field_base->area_defender_cursor=0;
    field_base->area_defense.reset();field_base->human_defense_choices.reset();
    field_base->scheduling->selected_ids.fill(0);
    auto c=std::make_unique<ShotContent>(lifecycle_content());
    c->contact->field_elapsed.fill(99);
    c->contact->keeper_elapsed={0,2,0,3,0,4,0,0,0,0,0,0,0,0};
    c->contact->defender_status={0,5,0,6,0,7,0};
    c->initial_area_actions=InitialAreaActionContent{};
    c->initial_area_actions->empty_elapsed={11,12,13,14,15,16};
    auto no_empty=std::make_unique<ShotContent>(*c);no_empty->initial_area_actions.reset();
    auto tmp_s=std::make_unique<PhaseSessionState>();
    auto out_s=std::make_unique<PhaseSessionState>();
    for(const std::uint8_t action:{std::uint8_t{7},std::uint8_t{8},std::uint8_t{9}}) {
        const unsigned offset=unsigned(action)*2u+1u-14u;
        *tmp_s=*field_base;tmp_s->recovery->opposing_player=1;
        const auto old_field=session_bytes(*tmp_s);
        *out_s=acknowledge_opponent_area_shot_attack(*tmp_s,{},*c,action).state;
        const auto field_step=c->contact->keeper_elapsed[offset];
        require(out_s->phase==FieldSessionPhase::shot_approach_ready &&
            out_s->current.field.elapsed==field_step &&
            out_s->current.clock.remaining==137u-field_step &&
            out_s->current.field.motion[field_motion_index(1)].status==
                c->initial_area_actions->empty_elapsed[action-7u] &&
            session_bytes(*tmp_s)==old_field,
            "Opponent lifecycle unopposed 7..9 field action missed keeper_elapsed or empty_elapsed status");
        rejects([&]{(void)acknowledge_opponent_area_shot_attack(*tmp_s,{},*no_empty,action);});

        *tmp_s=*field_base;tmp_s->recovery->opposing_player=0;
        *out_s=acknowledge_opponent_area_shot_attack(*tmp_s,{},*no_empty,action).state;
        const auto keeper_step=c->contact->defender_status[offset];
        require(out_s->phase==FieldSessionPhase::shot_approach_ready &&
            out_s->current.field.elapsed==keeper_step &&
            out_s->current.clock.remaining==137u-keeper_step,
            "Opponent lifecycle unopposed 7..9 keeper action missed defender_status elapsed");

        *tmp_s=state();
        tmp_s->phase=FieldSessionPhase::keeper_area_attack_continuation;
        tmp_s->current.field.selected_defenders=0;tmp_s->area_defender_cursor=0;
        tmp_s->area_defense.reset();tmp_s->human_defense_choices.reset();
        tmp_s->scheduling->selected_ids.fill(0);
        tmp_s->area_sequence_result=0;tmp_s->special_move_context->prepared_strength32.reset();
        tmp_s->recovery->opposing_player=0;
        rejects([&]{(void)acknowledge_opponent_area_shot_attack(*tmp_s,{},*c,action);});
    }
    rejects([&]{(void)acknowledge_opponent_area_shot_attack(*field_base,{},*c,std::uint8_t{10});});
}
void lifecycle_unopposed_shot_preserves_retained_opposing_player_up_to_21() {
    auto c=std::make_unique<ShotContent>(lifecycle_content());
    c->contact=ContactPreludeContent{};
    c->contact->field_elapsed={1,2,3,4,5,6,7,8,9,10,11,12,13,14};
    c->contact->keeper_elapsed={1,2,3,4,5,6,7,8,9,10,11,12,13,14};
    c->contact->defender_status={1,2,3,4,5,6,7};
    c->approach=ShotApproachContent{};
    c->approach->outer_distance.fill(18);
    c->approach->inner_distance.fill(18);
    MovementGeometryContent geometry{};
    geometry.direction_thresholds.fill(65535);
    geometry.axis_signs.fill(1);
    BallVelocityContent velocity{};
    velocity.quarter_wave.fill(256);

    auto base=std::make_unique<PhaseSessionState>(lifecycle_attack_continuation(0));
    base->lifecycle->period27=std::uint8_t{1};
    base->score=MatchScoreContext{3,0,4};
    base->current.clock={114,0,0,0,0};
    base->current.field.ball_owner=21;
    base->current.field.ball_x=63;
    base->current.field.ball_y=148;
    base->current.field.ball_cell=30;
    base->current.field.elapsed=0;
    base->current.field.selected_defenders=0;
    base->current.field.random_first=138;
    base->action->cursor=224;
    base->action->flash_counter=12;
    base->action->power=7;
    base->recovery->opposing_player=13;
    base->recovery->attack_subtype=1;
    base->recovery->ball_variant=1;
    base->control->decision_timer=10;
    base->control->controlled_player=3;
    base->area_defender_cursor=1;
    base->area_sequence_result=0;
    base->scheduling->selected_ids={1,2,77,88,99};
    validate_opponent_area_shot_session_state(*base);

    const auto old_base=session_bytes(*base);
    const auto approach=std::make_unique<PhaseSessionState>(acknowledge_opponent_area_shot_attack(*base,{},*c,std::uint8_t{2}).state);
    require(approach->phase==FieldSessionPhase::shot_approach_ready &&
        !approach->action->menu_route &&
        approach->recovery->opposing_player==13 &&
        approach->current.field.motion[field_motion_index(13)].status==c->contact->defender_status[2] &&
        session_bytes(*base)==old_base,
        "Lifecycle unopposed shot continuation rejected valid prior opposing_player 13");
    (void)session_roundtrip(*approach);

    auto scratch=std::make_unique<PhaseSessionState>(prepare_opponent_area_shot_approach(*approach,*c->approach).state);
    require(scratch->phase==FieldSessionPhase::shot_flight_pending &&
        scratch->recovery->opposing_player==13,
        "Lifecycle unopposed shot approach failed with retained opposing_player 13");
    *scratch=begin_opponent_area_shot_flight(*scratch,{0,0,0,0},geometry,velocity);
    require((scratch->phase==FieldSessionPhase::ball_advance_ready ||
        scratch->phase==FieldSessionPhase::ball_already_arrived) &&
        scratch->recovery->opposing_player==13,
        "Lifecycle unopposed shot flight failed with retained opposing_player 13");

    *scratch=*base;scratch->current.clock={1,0,0,0,0};
    *scratch=acknowledge_opponent_area_shot_attack(*scratch,{},*c,std::uint8_t{2}).state;
    require(scratch->phase==FieldSessionPhase::attack_clock_added_time &&
        scratch->recovery->opposing_player==13,
        "Lifecycle added-time continuation rejected retained opposing_player 13");

    *scratch=*base;scratch->current.clock={0,1,0,0,0};
    *scratch=acknowledge_opponent_area_shot_attack(*scratch,{},*c,std::uint8_t{2}).state;
    require(scratch->phase==FieldSessionPhase::period_end &&
        scratch->recovery->opposing_player==13,
        "Lifecycle period-end continuation rejected retained opposing_player 13");

    const auto old_approach=session_bytes(*approach);
    *scratch=*approach;scratch->recovery->opposing_player=22;
    rejects([&]{validate_opponent_area_shot_session_continuation(*scratch);});
    require(scratch->recovery->opposing_player==22,"Rejected opposing_player > 21 modified opposing_player");
    scratch->recovery->opposing_player=13;
    require(session_bytes(*scratch)==old_approach,"Rejected opposing_player > 21 mutated state");

    *scratch=state();
    scratch->phase=FieldSessionPhase::shot_approach_ready;
    scratch->action->menu_route=0;
    scratch->current.field.selected_defenders=0;
    scratch->area_defense.reset();scratch->human_defense_choices.reset();
    scratch->scheduling->selected_ids.fill(0);
    scratch->area_defender_cursor=0;scratch->area_sequence_result=0;
    scratch->special_move_context->prepared_strength32.reset();
    scratch->recovery->opposing_player=13;
    rejects([&]{validate_opponent_area_shot_session_continuation(*scratch);});
}
void lifecycle_action4_keeper_catch_enters_goal_mouth_outlet_pending() {
    auto s=lifecycle_attack_continuation(4);
    s.phase=FieldSessionPhase::keeper_possession;
    s.current.clock={0,16,128,0,0};
    auto& f=s.current.field;
    f.side=0;f.ball_owner=0;f.ball_x=60;f.ball_y=140;f.ball_cell=19;
    f.elapsed=0;f.selected_defenders=2;f.movement_region=133;
    f.keepers[0].penalty_duration=4;f.keepers[0].stun=0;
    s.scheduling->selected_ids={0,2,0,0,0};
    s.action->action=4;s.action->menu_route=1;s.action->cursor=2;
    s.action->flash_counter=192;s.action->auxiliary=0;s.action->move_effect=0;
    s.action->move_flags=0;s.action->power=6;
    s.recovery->opposing_player=0;s.recovery->x_jitter_control=0;
    s.recovery->ball_variant=2;s.recovery->attack_subtype=0;
    s.control->decision_timer=10;s.control->facing=0;
    s.control->controlled_player=2;s.control->last_carrier_cell=0;
    s.area_defender_cursor=0;s.area_sequence_result=3;
    s.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,0};
    s.area_defense->actions={3,2,255,255};s.area_defense->subtypes={0,0,0,0};
    s.human_defense_choices->actions={3,2,255,255,0};s.human_defense_choices->subtypes={0,0,0,0,0};
    s.area_contact=AreaContactContext{0,3,0,0,57,70,36,9,0,3,false};
    s.special_move_context->move_cost43f=std::uint16_t{70};
    s.special_move_context->defense_effect445=std::uint8_t{0};
    s.special_move_context->defense_subtype43e=std::uint8_t{0};
    s.special_move_context->prepared_strength32.reset();
    s.keeper_menu_action.reset();
    validate_opponent_area_shot_session_continuation(s);

    const auto before=session_bytes(s);
    const auto outlet=prepare_session_keeper_outlet(s,std::uint8_t{124});
    const auto& out=outlet.state;
    require(out.phase==FieldSessionPhase::keeper_outlet_pending && out.boundary_restart &&
        out.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet &&
        out.boundary_restart->recipient5fc==outlet.recipient &&
        out.current.field.side==0 && out.current.field.ball_owner==0 &&
        out.current.field.ball_x==4 && out.current.field.ball_y==124 &&
        out.current.field.ball_cell==255 && out.action->action==1 &&
        out.action->menu_route==1 && out.area_sequence_result==3 &&
        out.area_contact && out.area_contact->result==3 &&
        session_bytes(s)==before,
        "Action4 keeper catch with goal-line keeper X failed keeper_outlet_pending transition");
    (void)session_roundtrip(out);
    MatchRuntimeState match{};match.session=out;match.mode=MatchTimingMode::original_backed;
    match.random_values_known=true;match.retained_defense_action=std::uint8_t{3};match.ball_fraction=MatchBallFraction{17,211};
    const MatchContentIdentity identity{{31}};std::ostringstream saved(std::ios::binary);write_match_save(saved,match,identity);
    std::istringstream saved_input(saved.str(),std::ios::binary);const auto loaded=load_match_save(saved_input,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,loaded,identity);
    require(saved.str()==again.str() && loaded.retained_defense_action==3 && loaded.ball_fraction->x==17 &&
        loaded.ball_fraction->y==211,"Goal-mouth action4 outlet codec lost independent043D or fractional bytes");

    // Strict !lifecycle check: ball_cell == 255 at keeper_possession remains rejected without lifecycle.
    auto strict=out;
    strict.phase=FieldSessionPhase::keeper_possession;
    strict.boundary_restart.reset();
    strict.lifecycle.reset();
    strict.scheduling->selected_ids={0,2,0,0,0};
    strict.area_contact.reset();
    strict.area_sequence_result=1;
    strict.control->last_carrier_cell=19;
    rejects([&]{validate_opponent_area_shot_session_continuation(strict);});
}
void wave2_retained_special_cursor_race_elapsed_and_stale_terminal_cell() {
    for(const auto p:{FieldSessionPhase::keeper_area_choices_done,FieldSessionPhase::keeper_area_defense_complete}) {
        for(const std::uint8_t cursor:{std::uint8_t{1},std::uint8_t{8},std::uint8_t{64},std::uint8_t{65}}) {
            auto s=lifecycle_state();s.phase=p;s.action->action=7;s.recovery->attack_subtype=128;
            s.area_ai_target.reset();
            if(p==FieldSessionPhase::keeper_area_choices_done)s.current.field.selected_defenders=0;
            s.area_special_cursor=cursor;
            validate_opponent_area_shot_session_state(s);
            auto ai=s;ai.phase=FieldSessionPhase::keeper_area_ai_chosen;
            ai.action->action=0;ai.recovery->attack_subtype=16;
            ai.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,0};
            ai.current.field.selected_defenders=2;
            validate_phase_session(ai);
        }
        auto bad=lifecycle_state();bad.phase=p;bad.action->action=7;bad.recovery->attack_subtype=128;
        bad.area_ai_target.reset();
        if(p==FieldSessionPhase::keeper_area_choices_done)bad.current.field.selected_defenders=0;
        bad.area_special_cursor=std::uint8_t{99};
        bool rejected=false;try{validate_opponent_area_shot_session_state(bad);}catch(const std::invalid_argument&){rejected=true;}
        require(rejected,"Out-of-range $0625 cursor was accepted in opponent area shot");
    }
    auto mk_later=[&](FieldSessionPhase p) {
        auto s=lifecycle_attack_continuation(4);
        s.phase=p;s.current.field.side=11;s.current.field.ball_owner=16;
        s.current.field.ball_x=60;s.current.field.ball_y=148;
        s.current.field.ball_cell=field_cell_at(60,148);
        s.current.field.elapsed=0;s.current.field.selected_defenders=1;
        s.current.field.motion[field_motion_index(16)]={60u<<8,148u<<8,0,0};
        s.scheduling->selected_ids={4,0,0,0,0};s.recovery->opposing_player=4;
        s.area_defender_cursor=0;s.area_sequence_result=3;
        s.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,0};
        s.area_defense->actions={3,255,255,255};s.area_defense->subtypes={0,0,0,0};
        s.human_defense_choices->actions={3,255,255,255,0};s.human_defense_choices->subtypes={0,0,0,0,0};
        s.area_contact=AreaContactContext{0,3,0,0,57,70,36,9,0,3,false};
        s.special_move_context->move_cost43f=std::uint16_t{70};
        s.special_move_context->defense_effect445=std::uint8_t{0};
        s.special_move_context->defense_subtype43e=std::uint8_t{0};
        s.special_move_context->prepared_strength32.reset();
        s.keeper_menu_action=std::uint8_t{3};
        return s;
    };
    {
        auto ctl=mk_later(FieldSessionPhase::control_ready);
        ctl.current.field.selected_defenders=0;ctl.recovery->ball_variant=0;
        for(const std::uint8_t timer:{std::uint8_t{0},std::uint8_t{5},std::uint8_t{9}}) {
            ctl.control->decision_timer=timer;
            validate_opponent_area_shot_session_continuation(ctl);
        }
        ctl.control->decision_timer=11;
        bool rejected=false;try{validate_opponent_area_shot_session_continuation(ctl);}catch(const std::invalid_argument&){rejected=true;}
        require(rejected,"control_ready decision_timer>10 was accepted");
    }
    {
        auto race=mk_later(FieldSessionPhase::restart_area_entry);
        race.clearance_flight=ClearanceFlightContext{0};
        race.clearance_race=ClearanceRaceContext{0,1,16};
        race.current.field.elapsed=1;
        validate_opponent_area_shot_session_continuation(race);
        race.current.field.elapsed=0;
        bool rejected=false;try{validate_opponent_area_shot_session_continuation(race);}catch(const std::invalid_argument&){rejected=true;}
        require(rejected,"clearance_race restart_area_entry with elapsed=0 was accepted");
    }
    {
        auto term=mk_later(FieldSessionPhase::selected_defense_animation);
        term.current.field.ball_cell=6;
        term.current.field.elapsed=1;
        validate_opponent_area_shot_session_continuation(term);
        term.phase=FieldSessionPhase::ball_recovery;
        term.area_sequence_result=2;term.area_contact->result=2;
        validate_opponent_area_shot_session_continuation(term);
    }
}
void lifecycle_action4_empty_defenders_tolerates_stale_cursor_five() {
    auto s=lifecycle_attack_continuation(4);
    s.current.field.selected_defenders=0;
    s.area_defense.reset();
    s.human_defense_choices.reset();
    s.scheduling->selected_ids.fill(0);
    s.area_defender_cursor=5;
    s.area_ai_target->recipient=0;
    s.area_ai_target->cell=0;
    auto c=lifecycle_content();
    c.contact->field_elapsed.fill(0);
    const auto out=acknowledge_opponent_area_shot_attack(s,{},c,std::uint8_t{0}).state;
    require(out.phase==FieldSessionPhase::area_action4_control_pending &&
        !out.recovery->ball_variant && out.area_defender_cursor==5,
        "Empty action4 did not reach area_action4_control_pending cleanly with stale cursor");
    validate_opponent_area_shot_session_continuation(out);
    (void)session_roundtrip(out);
}
void lifecycle_special_shot_intercept_enters_control_ready() {
    auto s=lifecycle_attack_continuation(0);
    s.phase=FieldSessionPhase::keeper_area_terminal_result;
    s.action->menu_route=1;
    s.recovery->attack_subtype=18;
    s.current.field.selected_defenders=1;
    s.scheduling->selected_ids={4,0,0,0,0};
    s.area_defense->actions={2,255,255,255};s.area_defense->subtypes={0,0,0,0};
    s.human_defense_choices->actions={2,255,255,255,0};s.human_defense_choices->subtypes={0,0,0,0,0};
    s.area_defender_cursor=0;s.area_sequence_result=3;
    s.recovery->opposing_player=4;s.keeper_menu_action=std::uint8_t{2};
    s.area_contact=AreaContactContext{0,2,0,0,57,70,36,9,0,3,false};
    s.special_move_context->prepared_strength32=std::uint16_t{57};
    s.special_move_context->move_cost43f=std::uint16_t{70};
    s.special_move_context->defense_effect445=std::uint8_t{0};
    s.special_move_context->defense_subtype43e=std::uint8_t{0};
    auto c=lifecycle_content();
    c.experience=content().experience;
    const auto intercepted=dispatch_opponent_area_shot(s,c,std::uint8_t{0}).state;
    require(intercepted.phase==FieldSessionPhase::player_control &&
        intercepted.current.field.side==0 && intercepted.current.field.ball_owner==4 &&
        intercepted.recovery->attack_subtype==18,
        "Special shot intercept lost player_control or retained attack_subtype");
    const auto ready=prepare_opponent_area_shot_control(session_roundtrip(intercepted)).state;
    require(ready.phase==FieldSessionPhase::control_ready && !ready.current.field.selected_defenders &&
        ready.recovery->attack_subtype==18 && ready.keeper_area && ready.keeper_area->selection_counter==255,
        "Special shot intercept control_ready lost valid continuation or keeper_area");
    validate_opponent_area_shot_session_continuation(ready);
    (void)session_roundtrip(ready);
    auto bad_nonlife=ready;bad_nonlife.lifecycle.reset();bad_nonlife.keeper_menu_action.reset();
    rejects([&]{validate_opponent_area_shot_session_continuation(bad_nonlife);});
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]={
        {"structure",typed_role_preserves_the_four_active_slots_and_inactive_hdc},
        {"chooser",chooser_uses_context_one_profile_and_raw_catalog_identity},
        {"preparation",opponent_preparation_uses_the_selected_special_once_without_debiting_ai_stamina},
        {"effect_pair",contact_acknowledgement_applies_two_separate_effect_calls_then_rejects_replay},
        {"empty",empty_selection_does_not_fabricate_unknown_human_slots},
        {"numeric",prefix_and_numeric_contact_keep_raw_choices_and_debit_each_human_defender_once},
        {"contact_clock",completed_contact_preserves_power_then_advances_clock_and_cursor},
        {"dispatch",exhausted_prefix_movement_retires_only_pointer_scratch_before_script_eight},
        {"attack_ack",attack_eight_acknowledgement_reaches_the_actual_approach_with_history_intact},
        {"terminal",terminal_dispatch_preserves_prefix_and_uses_the_actual_result_handler},
        {"choice_aliases",duplicate_physical_choice_views_cannot_disagree_even_in_inactive_slots},
        {"flight_origin",e73e_retires_the_consumed_initial_area_containers_without_losing_physical_counter},
        {"clock_guards",clock_and_movement_boundaries_require_their_actual_pending_conditions},
        {"direct_stunned",direct_stunned_keeper_uses_current_rng_then_script_twelve_without_an_effect_call},
        {"terminal_stun",only_blocked_area_dispatch_calls_the_keeper_stun_helper},
        {"unknown_flight_history",empty_unknown_choice_history_can_handoff_only_after_a_real_trajectory_exists},
        {"recovery_prefix",blocked_recovery_reads_four_known_actions_without_fabricating_a_fifth},
        {"outside_recovery",outside_recovery_cleans_status_before_restart_without_a_second_movement},
        {"deflection_timeout",deflection_zero_countdown_wraps_and_timeout_recovery_does_not_jitter},
        {"recovered_area_gate",recovered_area_gate_preserves_the_old_cell_with_only_four_known_choice_slots},
        {"recovered_control",post_possession_control_preserves_unknown_fifth_and_actual_result_cursor},
        {"direct_turnover",direct_keeper_result_one_preserves_the_original_side_only_turnover},
        {"partial_turnover",unknown_fifth_remains_valid_at_the_direct_turnover_save_boundary},
        {"partial_score",scored_direct_keeper_result_requires_complete_raw_history_before_context_retirement},
        {"malformed",malformed_role_and_prefix_reject_atomically},
        {"life_choice",lifecycle_category_one_maps_candidates_to_actual_actions_and_retains_physical_history},
        {"life_role",lifecycle_roles_accept_only_the_actual_four_actions_without_retiring_legacy_history},
        {"life_preparation",lifecycle_preparation_uses_each_actual_action_table_and_away_energy_policy_once},
        {"life_pass_compare",lifecycle_pass_comparison_consumes_the_actual_group_and_one_human_debit},
        {"life_prefix_clock",lifecycle_prefix_clocks_are_data_fed_by_the_actual_final_action},
        {"life_empty_pass",lifecycle_empty_pass_uses_its_empty_flow_operand_and_preserves_unknown_history},
        {"life_pass_dispatch",lifecycle_pass_dispatch_reaches_c612_with_its_target_and_history},
        {"life_action4_dispatch",lifecycle_action4_compacts_only_the_physical_ids_and_clears_the_variant},
        {"event_status",action5_status_wraps_before_the_signed_clamp_and_requests_only_the_actual_66},
        {"event_skip",action5_high_random_skips_status_and_66_but_keeps_the_numeric_projection_pending},
        {"event_projection",action5_actual66_ack_uses_explicit_velocity_lows_then_preserves_cell_and_other_physical_facts},
        {"event_no_presentation",action5_skipped66_projects_without_consuming_or_inventing_a_presentation},
        {"event_codecs",action5_saved_event_roles_resume_both_codecs_without_changing_the_saved_branch},
        {"event_atomic",action5_projection_rejects_missing_contradictory_or_unconsumed_observations_atomically},
        {"life_script8_display",lifecycle_script8_clears_its_actual_display_parameter_independently_of_469_and_66},
        {"life_stale_cell_flight",lifecycle_attack_continuation_and_flight_preserve_stale_retained_cell},
        {"life_pass_flight",lifecycle_pass_flight_retires_area_containers_handles_ready_arrival_and_rejects_atomically},
        {"route2_roles_and_guardrails",route2_roles_and_guardrails},
        {"route2_chooser",route2_chooser_plans_actions_and_fallback},
        {"route2_prepare_compare_clock_dispatch",route2_prepare_compare_clock_and_dispatch},
        {"unopposed_keeper_overflow",lifecycle_unopposed_retained_keeper_actions_seven_to_nine},
        {"unopposed_opposing_player_21",lifecycle_unopposed_shot_preserves_retained_opposing_player_up_to_21},
        {"action4_keeper_goal_mouth_outlet",lifecycle_action4_keeper_catch_enters_goal_mouth_outlet_pending},
        {"wave2_cursor_race_elapsed_terminal",wave2_retained_special_cursor_race_elapsed_and_stale_terminal_cell},
        {"action4_empty_stale_cursor",lifecycle_action4_empty_defenders_tolerates_stale_cursor_five},
        {"special_shot_intercept_control_ready",lifecycle_special_shot_intercept_enters_control_ready},
        {"direct_stunned_nonzero_elapsed_outlet",direct_keeper_result_one_with_nonzero_elapsed_preserves_outlet_handoff}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
    catch(const std::exception& error){++failed;std::cerr<<"FAIL "<<test.first<<": "<<error.what()<<'\n';}
    return failed?1:0;
}
