#include "captain/opponent_area_shot_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/field_state_io.hpp"
#include "captain/recovery_session.hpp"
#include "captain/keeper_outcome_session.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/match_save.hpp"
#include <iostream>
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
    auto s=terminal(3);CaptureClearanceContent target{};target.destinations.fill({76,92});target.distance_adjustment=0;
    const auto placed=prepare_opponent_area_shot_deflection(s,target,std::uint8_t{0});
    rejects([&]{(void)prepare_opponent_area_shot_deflection(s,target);});
    require(placed.state.phase==FieldSessionPhase::capture_clearance_flight && placed.state.current.field.side==0 &&
        placed.state.current.field.ball_owner==12 && placed.state.current.field.ball_x==76 && placed.state.current.field.ball_y==92 &&
        placed.requested_task==2 && placed.state.current.field.selected_defenders==2 && !placed.state.ball_trajectory,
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
        {"malformed",malformed_role_and_prefix_reject_atomically}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
    catch(const std::exception& error){++failed;std::cerr<<"FAIL "<<test.first<<": "<<error.what()<<'\n';}
    return failed?1:0;
}
