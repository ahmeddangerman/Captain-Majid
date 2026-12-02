#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/defender_selection.hpp"
#include "captain/home_area_shot_session.hpp"
#include "captain/special_flight_session.hpp"
#include "captain/opponent_area_shot_session.hpp"
#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#include <stdlib.h>
#endif
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace captain;
void require(bool value,const std::string& message){if(!value)throw std::runtime_error(message);}
MatchContent content() {
    MatchContent c{};c.data=ShotContent{};auto& data=*c.data;
    data.field_encounter_comparison=FieldEncounterComparisonContent{};data.field_encounter_flow=FieldEncounterFlowContent{};
    data.field_players.skills.resize(1);data.field_players.skills[0].fill(20);
    for(auto* table:{&data.attack,&data.defense}) {
        for(auto& selectors:table->skill_selectors)selectors.fill(1);
        table->strength_curve.fill(30);
        for(auto& moves:table->moves)moves.resize(4,FieldDefenseMove{11,0,80,0});
    }
    data.attack.moves[0][3]={138,0,200,32};data.defense.moves[2][3]={91,0,100,0};
    auto rules=std::make_shared<SpecialMoveContent>();rules->predicates.flag449_mask=1;rules->predicates.flag448_mask=1;
    rules->dispatch={{0,1,2,3},{4,5,6},127,0};rules->home_keeper.action=2;
    rules->types[2].first_slot_kind=SpecialMoveFirstSlotKind::field_shot_list;
    rules->types[2].slots[0]={{3,{},SpecialMovePredicateKind::always,{}}};
    rules->types[2].slots[6]={{3,{},SpecialMovePredicateKind::always,{}}};data.special_moves=rules;
    data.area_defense_menu=AreaDefenseMenuContent{};
    data.area_defense_menu->field_icons=std::array<std::uint8_t,7>{1,2,3,4,5,6,7};
    return c;
}
MatchRuntimeState state(bool defense=false) {
    MatchRuntimeState m{};m.mode=MatchTimingMode::original_backed;auto& s=m.session;auto& f=s.current.field;
    s.phase=defense?FieldSessionPhase::field_contact_pending:FieldSessionPhase::attack_choice_pending;
    f.side=defense?11:0;f.ball_owner=defense?17:6;f.ball_x=108;f.ball_y=120;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
    f.random_first=64;f.random_second=91;for(auto& p:f.roster)p={2,0,300};
    for(auto& p:f.motion){p.x=108u<<8;p.y=120u<<8;}
    s.current.clock.remaining=157;s.action=ActionContext{};s.action->power=17;
    s.recovery=RecoveryContext{};s.control=ControlContext{};s.control->controlled_player=1;
    s.scheduling=SchedulingContext{};s.experience=ExperienceState{};s.score=MatchScoreContext{};
    m.ball_fraction=MatchBallFraction{17,211};
    if(defense) {
        f.selected_defenders=1;s.scheduling->selected_ids[0]=5;s.human_defense_choices=HumanDefenseChoices{};
        s.human_defense_choices->actions[0]=2;m.retained_defense_action=std::uint8_t{2};
        m.defense_menu=MatchDefenseMenu{};m.defense_menu->stage=MatchDefenseStage::choice_confirmed;
        m.defense_menu->defender_count=1;m.defense_menu->poll.defense.actions[0]=2;
        m.defense_menu->poll.defense.pressed=128;
        for(unsigned i=0;i<4;++i)s.human_defense_choices->actions[i]=m.defense_menu->poll.defense.actions[i];
    }
    validate_phase_session(s);return m;
}
std::string bytes(const MatchRuntimeState& s) {
    MatchContentIdentity identity{};identity[0]=31;std::ostringstream out(std::ios::binary);write_match_save(out,s,identity);return out.str();
}
MatchRuntimeState reload(const MatchRuntimeState& s) {
    const auto encoded=bytes(s);MatchContentIdentity identity{};identity[0]=31;
    std::istringstream in(encoded,std::ios::binary);auto restored=load_match_save(in,identity);
    require(bytes(restored)==encoded,"Special runtime snapshot changed on reload");return restored;
}
MatchRuntimeState tick(const MatchRuntimeState& s,const MatchContent& c,std::uint8_t pressed=0) {
    const auto event=client_input(s,pressed,pressed);const auto next=step_match(s,event,c);
    require(!next.unsupported,"Special runtime step rejected: "+next.diagnostic);return reload(next.state);
}
void attack_menu_preserves_buttons_and_once_only_energy() {
    const auto c=content();const auto source=state();const auto original=bytes(source);
    auto selected=tick(source,c);
    require(selected.session.special_move_context && selected.session.special_move_context->menu &&
        selected.session.special_move_context->menu->stage==SpecialMoveMenuStage::choosing,
        "Typed field shot did not enter its original chooser");
    const auto input=client_input(selected,4,4);
    require(input.kind==MatchInputKind::tick && input.held==4 && input.pressed==4,
        "Client action synthesis swallowed the inner chooser buttons");
    selected=tick(selected,c,4);selected=tick(selected,c,128);
    require(selected.session.recovery->attack_subtype==3 && selected.session.current.field.roster[6].stamina==300 &&
        selected.session.action->power==17,"Confirmation performed energy or power preparation");
    selected=tick(selected,c);selected=tick(selected,c);
    require(selected.session.special_move_context->menu->stage==SpecialMoveMenuStage::normalized &&
        selected.session.special_move_context->move_cost43f==200 && selected.session.action->move_effect==138 &&
        selected.session.action->move_flags==4 && selected.session.current.clock.remaining==157,
        "Menu inspection/normalization lost the original loader writes");
    auto sampled=c;sampled.field_encounter_observation=FieldEncounterObservation{};
    sampled.field_encounter_observation->random_values=std::array<std::uint8_t,2>{64,91};
    selected=tick(selected,sampled);
    require(selected.session.phase==FieldSessionPhase::field_attack_prepared &&
        !selected.session.special_move_context->menu && selected.session.current.field.roster[6].stamina==100 &&
        (selected.session.recovery->attack_subtype&63u)==3 && selected.session.current.clock.remaining==157,
        "Accepted special was reset, charged twice or advanced time before its attack");
    selected=tick(selected,sampled);
    require(selected.session.current.field.roster[6].stamina==100,"Prefix initialization repeated special energy");
    require(bytes(source)==original,"Special runtime mutated its source");
}
void defense_registration_waits_for_accepted_inspection() {
    const auto c=content();auto initial=state(true);initial.retained_defense_action=std::uint8_t{6};initial=reload(initial);
    auto selected=tick(initial,c);
    require(selected.session.special_move_context && selected.session.special_move_context->menu &&
        selected.defense_menu->poll.cursor==0 && selected.retained_defense_action==2 &&
        selected.session.recovery->opposing_player==5,
        "D3C7/D3D1 did not store43D/442 before entering its unregistered defensive chooser");
    selected=tick(selected,c,132);selected=tick(selected,c);
    require(selected.session.special_move_context->menu->stage==SpecialMoveMenuStage::inspected &&
        selected.session.human_defense_choices->subtypes[0]==0 && selected.session.current.field.roster[5].stamina==300,
        "D746 inspection performed later registration or energy");
    selected=tick(selected,c);
    require(!selected.session.special_move_context->menu && selected.defense_menu->poll.cursor==1 &&
        selected.session.human_defense_choices->subtypes[0]==3 && selected.defense_menu->poll.defense.subtypes[0]==3 &&
        selected.session.current.field.roster[5].stamina==300 && !selected.session.special_move_context->prepared_strength32,
        "Accepted defense lost its raw subtype, retained unmodeled redraw scratch or advanced before affordability");
}
void story_shot_prepares_once_then_scores_without_a_keeper_comparison() {
    auto c=content();auto rules=std::make_shared<SpecialMoveContent>(*c.data->special_moves);
    rules->types[2].slots[0]={{18,{},SpecialMovePredicateKind::always,{}}};c.data->special_moves=rules;
    c.data->attack.moves[0].resize(19,FieldDefenseMove{91,0,100,0});
    c.data->experience=ExperienceContent{};c.data->experience->stage_bases[0]=128;
    c.data->experience->reward_factors[0]=64;
    auto m=state();m.session.special_move_context=SpecialMoveSessionContext{};
    m.session.special_move_context->flags448=std::uint8_t{0};m.session.special_move_context->story_stage2b=std::uint8_t{32};
    m.session.score=MatchScoreContext{4,7,4};m.session.experience->totals[0]=5;m.session.experience->totals[10]=256;
    m.retained_defense_action=std::uint8_t{6};m.session.action->auxiliary=9;
    m.session.area_sequence_result=3;m.session.area_defender_cursor=5;
    m.session.human_defense_choices=HumanDefenseChoices{{4,3,255,255,0},{0,0,0,0,0}};
    m=reload(m);m=tick(m,c);m=tick(m,c,132);m=tick(m,c);
    m.session.current.clock.ball_mode=130;m=reload(m);
    auto normalized=step_match(m,client_input(m,0,0),c);
    require(!normalized.unsupported,"Story normalization rejected: "+normalized.diagnostic);
    require(normalized.events.size()==1 && normalized.events[0].presentation.id==70,
        "First-use story shot did not request70 before any stamina debit");
    m=reload(normalized.state);
    require(m.session.special_move_context->menu->stage==SpecialMoveMenuStage::story_pending &&
        m.session.special_move_context->flags448==1 && !m.session.current.clock.ball_mode &&
        m.session.action->auxiliary==9 && m.session.current.field.roster[6].stamina==300,
        "Story event changed the wrong physical byte or prepared early");
    const auto pending=bytes(m);const auto missing=step_match(m,client_input(m,0,0),c);
    require(missing.unsupported && bytes(missing.state)==pending,"Missing story acknowledgement changed input");
    auto observed=c;observed.field_encounter_observation=FieldEncounterObservation{};
    observed.field_encounter_observation->presentation=FieldEncounterPresentation{0,3,std::uint8_t{1}};
    observed.field_encounter_observation->random_values=std::array<std::uint8_t,2>{0,64};
    m=tick(m,observed);
    require(m.session.special_move_context->menu->stage==SpecialMoveMenuStage::story_prepared &&
        m.session.current.field.roster[6].stamina==200 && m.session.recovery->attack_subtype==146 &&
        m.session.score->left_goals==4 && m.session.experience->totals[0]==5,
        "Story preparation skipped its critical subtype or performed goal/reward early");
    auto goal=step_match(m,client_input(m,0,0),c);
    require(!goal.unsupported,"Direct story goal rejected: "+goal.diagnostic);
    require(goal.events.size()==1 && goal.events[0].presentation.id==48,"Direct goal lost its48 request");
    m=reload(goal.state);
    require(m.session.phase==FieldSessionPhase::goal_celebration_pending && m.session.boundary_restart &&
        m.session.boundary_restart->caller==BoundaryRestartCaller::scored_goal &&
        !m.session.keeper_decision && !m.session.keeper_menu_action && !m.session.special_move_context->menu &&
        m.session.score->left_goals==5 && m.session.experience->totals[0]==37 && m.session.experience->totals[10]==256 &&
        m.session.current.field.roster[6].stamina==200 && m.session.recovery->attack_subtype==146 &&
        m.session.area_sequence_result==3 && m.session.area_defender_cursor==5 && m.retained_defense_action==6 &&
        m.session.current.clock.remaining==157 && m.ball_fraction->x==17 && m.ball_fraction->y==211,
        "Direct story goal fabricated a keeper result, repeated the debit or erased retained bytes");
}
void home_aerial_special_uses_its_area_prefix_and_retained_keeper_choice() {
    auto c=content();auto keeper=std::make_shared<AiKeeperContent>();
    for(auto& row:keeper->rows)row.fill(68);c.data->ai_keeper_choice=keeper;
    c.data->area_prefix_elapsed=std::array<std::uint8_t,7>{2,0,0,0,0,0,0};
    c.field_encounter_observation=FieldEncounterObservation{};
    c.field_encounter_observation->random_values=std::array<std::uint8_t,2>{64,91};
    for(const auto variant:{std::uint8_t{1},std::uint8_t{2}}) {
        auto m=state();auto& s=m.session;s.action->menu_route=1;s.recovery->ball_variant=variant;
        s.keeper_area=KeeperAreaContext{255};s.current.field.ball_x=196;s.current.field.ball_y=124;
        s.current.field.ball_cell=field_cell_at(196,124);s.current.field.selected_defenders=1;
        s.current.field.roster[11].type=35;s.scheduling->selected_ids[0]=11;
        for(auto& player:s.current.field.motion){player.x=196u<<8;player.y=124u<<8;}
        s.human_defense_choices=HumanDefenseChoices{{4,255,255,255,0},{0,7,8,9,10}};
        s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->flags448=std::uint8_t{0};
        m.retained_defense_action=std::uint8_t{6};m=reload(m);
        m=tick(m,c);m=tick(m,c,132);m=tick(m,c);m=tick(m,c);m=tick(m,c);
        require(m.session.phase==FieldSessionPhase::keeper_area_attack_prepared &&
            m.session.current.field.roster[6].stamina==100 && m.session.recovery->attack_subtype==3 &&
            m.session.human_defense_choices->actions[0]==4 && m.retained_defense_action==4 &&
            m.session.recovery->ball_variant==variant,
            "Aerial special used the ground AI/preparation path or replaced its selected subtype");
        m=tick(m,c);require(m.session.phase==FieldSessionPhase::keeper_area_defense_entry,
            "Aerial shot did not request its actual area prefix");
        auto observed=c;observed.field_encounter_observation->presentation=FieldEncounterPresentation{0,3,std::uint8_t{1}};
        m=tick(m,observed);require(m.session.phase==FieldSessionPhase::keeper_area_defenders_announced,
            "Area prefix acknowledgement did not reach its genuine comparison boundary");
        m=tick(m,c);require(m.session.phase==FieldSessionPhase::keeper_area_prefix_done &&
            m.session.area_defender_cursor==1 && !m.session.area_contact && m.session.action->power &&
            m.session.current.field.roster[6].stamina==100 && m.session.human_defense_choices->actions[0]==4,
            "Skipped area keeper choice fabricated an ordinary keeper comparison or repeated energy");
        m=tick(m,c);require(m.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done &&
            m.session.current.clock.remaining==155 && m.session.current.field.elapsed==2,
            "Aerial special lost its owning once-only prefix clock");
    }
}
void field_ai_choice_updates_its_actual_defense_subtype() {
    auto c=content();c.field_encounter_observation=FieldEncounterObservation{};
    c.field_encounter_observation->random_values=std::array<std::uint8_t,2>{64,91};
    c.data->ai_pass_defense=AiPassDefenseContent{};c.data->ai_pass_defense->profile_rows.resize(2);
    c.data->ai_pass_defense->rows.resize(1);
    auto rules=std::make_shared<SpecialMoveContent>(*c.data->special_moves);
    rules->types[2].slots[5]={{3,{},SpecialMovePredicateKind::always,{}}};c.data->special_moves=rules;
    auto m=state();m.session.current.field.selected_defenders=1;m.session.scheduling->selected_ids[0]=12;
    m.session.special_move_context=SpecialMoveSessionContext{};m.session.special_move_context->defense_subtype43e=std::uint8_t{0};
    m=reload(m);m=tick(m,c);m=tick(m,c,132);m=tick(m,c);m=tick(m,c);m=tick(m,c);
    require(m.session.phase==FieldSessionPhase::field_attack_prepared && m.session.human_defense_choices &&
        m.session.human_defense_choices->actions[0]==1 && m.session.human_defense_choices->subtypes[0]==3 &&
        m.session.special_move_context->defense_subtype43e==3 && m.retained_defense_action==1 &&
        m.session.recovery->opposing_player==12,"8047 AI selection lost its actual43D/43E/442 stores");
}
MatchContent home_tail_content() {
    auto c=content();c.data->movement=FieldPhaseContent{};
    c.data->movement->profiles.speeds.push_back({0,0});
    c.data->movement->geometry.direction_thresholds.fill(65535);
    for(auto& row:c.data->movement->targets.on_ball)row.fill(240);
    for(auto& row:c.data->movement->targets.off_ball)row.fill(240);
    c.data->experience=ExperienceContent{};c.data->pass_race=std::make_shared<ClearanceRaceContent>();
    c.field_encounter_observation=FieldEncounterObservation{};
    c.field_encounter_observation->random_values=std::array<std::uint8_t,2>{0,0};
    c.field_encounter_observation->movement_motion532=std::uint8_t{0};
    return c;
}
MatchRuntimeState home_terminal(std::uint8_t result,const MatchContent& c) {
    auto m=state();auto& s=m.session;
    s.phase=FieldSessionPhase::keeper_area_terminal_result;s.action->menu_route=1;
    s.current.field.selected_defenders=1;s.current.field.elapsed=1;
    s.scheduling->selected_ids[0]=12;s.human_defense_choices=HumanDefenseChoices{};
    s.human_defense_choices->actions[0]=3;s.recovery->opposing_player=12;
    s.recovery->attack_subtype=3;s.recovery->ball_variant=2;
    s.keeper_area=KeeperAreaContext{255};s.special_move_context=SpecialMoveSessionContext{};
    s.special_move_context->flags448=std::uint8_t{0};
    s.area_sequence_result=result;s.area_contact=AreaContactContext{0,3,0,0,83,5,36,9,130,result,false};
    m.retained_defense_action=std::uint8_t{3};
    s=dispatch_home_area_shot(s,*c.data,std::uint8_t{0}).state;
    return reload(m);
}
void home_deflection_uses_immutable_clearance_and_roundtrips_its_timeout() {
    auto c=home_tail_content();auto m=home_terminal(3,c);
    c.field_encounter_observation->presentation=FieldEncounterPresentation{64,3,std::uint8_t{1}};
    const auto original=bytes(m);
    const auto unavailable=step_match(m,client_input(m,0,0),c);
    require(unavailable.unsupported && bytes(unavailable.state)==original,
        "Missing immutable clearance content changed the home deflection");
    c.data->capture_clearance=CaptureClearanceContent{};
    for(auto& pair:c.data->capture_clearance->destinations)pair={70,110};
    c.data->capture_clearance->distance_adjustment=4;
    const auto button=client_input(m,128,128);
    require(button.kind==MatchInputKind::presentation_complete && !button.held && !button.pressed,
        "Home deflection consumed buttons before its presentation acknowledgement");
    m=tick(m,c);
    require(m.session.phase==FieldSessionPhase::capture_clearance_flight && m.session.current.field.side==11 &&
        m.session.current.field.ball_owner==6 && !m.session.ball_trajectory &&
        m.session.current.field.ball_x==70 && m.session.current.field.ball_y==110 &&
        m.session.human_defense_choices->actions[0]==3 && m.ball_fraction->x==17 && m.ball_fraction->y==211,
        "Home deflection did not use the immutable table while preserving the old owner and fractions");
    auto ambiguous=c;ambiguous.area_shot_clearance=*c.data->capture_clearance;
    const auto collision=step_match(home_terminal(3,c),client_input(home_terminal(3,c),0,0),ambiguous);
    require(bool(collision.unsupported),"Two clearance providers were accepted");
    c.field_encounter_observation->presentation.reset();
    const auto race=step_match(m,client_input(m,0,0),c);
    require(!race.unsupported,"Home deflection race rejected: "+race.diagnostic);
    require(race.state.session.phase==FieldSessionPhase::clearance_race_timeout &&
        race.events.size()==1 && race.events[0].presentation.id==52 &&
        race.state.session.clearance_race && !race.state.session.clearance_race->remaining,
        "Home deflection timeout did not request its actual52 presentation");
    m=reload(race.state);c.field_encounter_observation->presentation=FieldEncounterPresentation{64,3,std::uint8_t{1}};
    m=tick(m,c);
    require(m.session.phase==FieldSessionPhase::clearance_recovery_ready && m.session.current.field.ball_x==70 &&
        m.session.current.field.ball_y==110,"Timeout acknowledgement performed recovery or jitter early");
    c.field_encounter_observation->presentation.reset();m=tick(m,c);
    require(m.session.phase==FieldSessionPhase::restart_area_entry && !m.session.clearance_race &&
        m.session.current.field.ball_x==70 && m.session.current.field.ball_y==110 &&
        m.session.current.field.selected_defenders==1,"Timeout recovery lost physical history or jittered twice");
    require(bytes(home_terminal(3,c))==original,"Pure home deflection input changed");
}
void home_loose_recovery_reenters_control_with_its_real_prefix_and_fractions() {
    auto c=home_tail_content();auto m=home_terminal(2,c);const auto old=bytes(m);
    const auto sample=client_input(m,128,128);
    require(sample.kind==MatchInputKind::tick && !sample.held && !sample.pressed,
        "Home loose-ball recovery was converted into the legacy presentation acknowledgement");
    auto missing=c;missing.field_encounter_observation->movement_motion532.reset();
    const auto rejected=step_match(m,client_input(m,0,0),missing);
    require(rejected.unsupported && bytes(rejected.state)==old,
        "Strict home recovery invented its C606 scheduler motion");
    m=tick(m,c);
    require(m.session.phase==FieldSessionPhase::restart_area_entry && m.session.current.field.selected_defenders==1 &&
        m.session.human_defense_choices->actions[0]==3 && !m.session.ball_trajectory &&
        m.ball_fraction->x==17 && m.ball_fraction->y==211,"Home recovery erased retained prefix or fractional position");
    const auto routed=step_match(m,client_input(m,0,0),c);
    require(!routed.unsupported,"Home recovered area check rejected: "+routed.diagnostic);
    require(routed.state.session.phase==FieldSessionPhase::restart_possession_pending &&
        routed.events.size()==1 && routed.events[0].presentation.id==44,
        "Home recovered possession skipped its actual44 presentation");
    m=reload(routed.state);c.field_encounter_observation->presentation=FieldEncounterPresentation{0,3,std::uint8_t{1}};
    m=tick(m,c);require(m.session.phase==FieldSessionPhase::restart_control_entry,"Recovered44 ACK entered control too early");
    c.field_encounter_observation->presentation.reset();m=tick(m,c);
    require(m.session.phase==FieldSessionPhase::control_ready && !m.session.current.field.selected_defenders &&
        m.session.scheduling->selected_ids==std::array<std::uint8_t,5>{} && m.session.control->decision_timer==10 &&
        m.session.human_defense_choices->actions[0]==3 && m.session.area_sequence_result==2 &&
        m.ball_fraction->x==17 && m.ball_fraction->y==211,"Home control setup lost history or repeated recovery");
}
void home_area_reentry_selects_with_the_retained_cell_before_a_new_position_write() {
    auto c=home_tail_content();c.field_encounter_observation->random_values=std::array<std::uint8_t,2>{1,0};
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        auto m=home_terminal(2,c);auto& s=m.session;auto& f=s.current.field;
        s.phase=FieldSessionPhase::restart_area_entry;f.side=side;f.ball_owner=side?17:6;
        f.ball_x=side?60:196;f.ball_y=108;f.ball_cell=field_cell_at(108,120);
        s.recovery->attack_subtype=0;
        for(auto& player:f.motion)player.status=1;
        const auto old_cell_defender=static_cast<std::uint8_t>(side?1:12);
        const auto new_cell_defender=static_cast<std::uint8_t>(old_cell_defender+1);
        auto& old_player=f.motion[field_motion_index(old_cell_defender)];old_player.status=0;
        old_player.x=(108u<<8)|17u;old_player.y=(120u<<8)|211u;
        auto& new_player=f.motion[field_motion_index(new_cell_defender)];new_player.status=0;
        new_player.x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|17u);
        new_player.y=static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|211u);
        const auto retained_cell=f.ball_cell;const auto old_choices=*s.human_defense_choices;m=reload(m);
        const auto routed=step_match(m,client_input(m,0,0),c);
        require(!routed.unsupported,"Retained-cell area re-entry rejected: "+routed.diagnostic);
        const auto restored=reload(routed.state);
        require(restored.session.phase==FieldSessionPhase::keeper_area_prepared &&
            restored.session.current.field.ball_cell==retained_cell &&
            restored.session.current.field.selected_defenders==1 &&
            restored.session.scheduling->selected_ids[0]==old_cell_defender &&
            restored.session.human_defense_choices->actions==old_choices.actions &&
            restored.session.human_defense_choices->subtypes==old_choices.subtypes &&
            restored.ball_fraction->x==17 && restored.ball_fraction->y==211,
            "Area selection recomputed the retained cell or lost physical history before the owning write");
    }
}
void field_result_applies_its_single_vm_effect_before_reward_and_clock() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        auto c=home_tail_content();c.data->contact=ContactPreludeContent{};
        c.data->experience->stage_bases[0]=64;c.data->experience->reward_factors[1]=16;
        auto m=state();auto& s=m.session;auto& f=s.current.field;
        s.phase=FieldSessionPhase::field_contact_result;f.side=side;f.ball_owner=side?17:6;
        f.selected_defenders=1;s.scheduling->selected_ids[0]=side?5:12;
        s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions[0]=1;
        s.recovery->opposing_player=s.scheduling->selected_ids[0];s.recovery->attack_subtype=3;
        s.action->move_effect=168;s.control->last_carrier_cell=128;
        s.area_sequence_result=0;s.area_contact=AreaContactContext{0,1,0,0,83,5,36,9,130,0,false};
        s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->flags448=std::uint8_t{0};
        f.roster[s.recovery->opposing_player].stamina=400;m.retained_defense_action=std::uint8_t{1};
        m=reload(m);const auto before=bytes(m);
        c.field_encounter_observation->presentation=FieldEncounterPresentation{0,3,std::uint8_t{1}};
        auto observed=c;observed.field_encounter_observation->presentation->effect_random_first=std::uint8_t{128};
        const MatchInput acknowledged{MatchInputKind::presentation_complete,m.last_sequence+1,0,0};
        const auto advanced=step_match(m,acknowledged,observed);
        require(!advanced.unsupported,"Field VM effect acknowledgement rejected: "+advanced.diagnostic);
        const auto restored=reload(advanced.state);
        require(restored.session.current.field.roster[s.recovery->opposing_player].stamina==336 &&
            restored.session.current.field.roster[f.ball_owner].stamina==300 &&
            restored.session.current.field.random_first==0 && restored.session.phase!=FieldSessionPhase::field_contact_result,
            "Field script0 omitted, duplicated or inferred its one F3 hit from post-presentation E2");
        bool repeated=false;
        try{(void)acknowledge_field_encounter_result(restored.session,*observed.field_encounter_observation->presentation,*c.data);}
        catch(const std::invalid_argument&){repeated=true;}
        require(repeated,"Decoded completed field result accepted a second F3 acknowledgement");
        const auto missing=step_match(m,acknowledged,c);
        require(missing.unsupported && bytes(missing.state)==before,
            "Missing field F3 sample committed stamina, reward or clock writes");
        auto no_hit=observed;no_hit.field_encounter_observation->presentation->effect_random_first=std::uint8_t{0};
        const auto missed=step_match(m,acknowledged,no_hit);
        require(!missed.unsupported && missed.state.session.current.field.roster[s.recovery->opposing_player].stamina==400,
            "Field VM effect charged stamina without its actual hit predicate");
        require(bytes(m)==before,"Field VM acknowledgement mutated its input");
    }
}
void shot_flight_runtime_uses_actual_wait_numeric_selector_and_eleven_ack() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto observed_choices:{false,true}) {
        auto c=home_tail_content();auto& data=*c.data;
        data.flight=FlightContactContent{};data.flight->defense_actions={0,2};
        data.flight->variation={{{1,128},{1,0}}};data.flight->thresholds[0]={200,100,50,0};
        data.defense.moves[0]={{0,0,23,1}};data.defense.strength_curve.fill(78);
        data.contact=ContactPreludeContent{};data.contact->field_elapsed[1]=1;data.contact->defender_status[0]=6;
        data.experience->stage_bases[0]=64;data.experience->reward_factors[1]=12;
        auto m=state();auto& s=m.session;auto& f=s.current.field;
        s.phase=FieldSessionPhase::ball_arrival_callback;f.side=side;f.ball_owner=side?17:6;
        f.ball_x=side?52:204;f.ball_y=124;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.selected_defenders=1;
        s.scheduling->selected_ids[0]=side?1:12;s.area_defender_cursor=224;s.area_sequence_result=3;
        s.action->power=61;s.action->move_effect=252;s.action->move_flags=101;
        s.recovery->attack_subtype=131;s.recovery->ball_variant=2;s.recovery->x_jitter_control=3;
        if(observed_choices)s.human_defense_choices=HumanDefenseChoices{{4,3,255,255,0},{3,128,9,255,7}};
        s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->flags448=std::uint8_t{0};
        for(auto& player:f.roster)player.stamina=400;f.roster[f.ball_owner].stamina=500;
        for(auto& player:f.motion){player.x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|17u);player.y=(124u<<8)|211u;}
        s.shot_flight=ShotFlightContext{18,f.ball_cell,255,false};
        s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|17u),
            static_cast<std::uint16_t>((124u<<8)|211u),7,11,3,0};
        m.retained_defense_action=std::uint8_t{3};m=reload(m);
        c.field_encounter_observation->presentation=FieldEncounterPresentation{0,0,std::uint8_t{1}};
        const MatchInput arrive{MatchInputKind::presentation_complete,1,0,0};
        const auto begun=step_match(m,arrive,c);
        require(!begun.unsupported,"Shot with a flight prefix rejected: "+begun.diagnostic);
        require(begun.state.session.phase==FieldSessionPhase::flight_contact_pending &&
            begun.events.size()==1 && begun.events[0].presentation.kind==ControlPresentationKind::wait_frames &&
            begun.events[0].presentation.id==1 && begun.state.retained_defense_action==3,
            "Shot flight did not preserve old043D until its actual wait1/stat boundary");
        m=reload(begun.state);c.field_encounter_observation->presentation.reset();
        const auto compared=step_match(m,client_input(m,128,128),c);
        require(!compared.unsupported,"Flight numeric selector rejected: "+compared.diagnostic);
        require(compared.state.session.phase==FieldSessionPhase::flight_contact_result &&
            compared.events.size()==1 && compared.events[0].presentation.kind==ControlPresentationKind::script &&
            compared.events[0].presentation.id==11 && compared.state.retained_defense_action==0 &&
            compared.state.session.action->move_effect==252 && compared.state.session.action->power==61 &&
            compared.state.session.recovery->ball_variant==2,
            "Flight numeric7 fabricated a script7 ACK or changed its attack/variant before11");
        m=reload(compared.state);c.field_encounter_observation->presentation=FieldEncounterPresentation{64,2,std::uint8_t{3}};
        c.field_encounter_observation->presentation->effect_random_first=std::uint8_t{128};
        const auto finished=step_match(m,client_input(m,128,128),c);
        require(!finished.unsupported,"Flight11 acknowledgement rejected: "+finished.diagnostic);
        m=reload(finished.state);
        require(bool(m.session.human_defense_choices)==observed_choices,
            "Shot flight manufactured or lost unconsumed defensive history");
        require(m.session.phase==FieldSessionPhase::ball_arrival_callback && !m.session.current.field.selected_defenders &&
            m.session.area_defender_cursor==1 && m.session.action->power==52 &&
            m.session.current.field.roster[side?1:12].stamina==336 &&
            m.session.current.field.roster[side?17:6].stamina==500 &&
            m.ball_fraction->x==17 && m.ball_fraction->y==211,
            "Flight11 repeated preparation, omitted damage/loss, or lost its physical lows");
        c.field_encounter_observation->presentation->effect_random_first.reset();
        const MatchInput continue_arrival{MatchInputKind::presentation_complete,m.last_sequence+1,0,0};
        const auto keeper=step_match(m,continue_arrival,c);
        require(!keeper.unsupported && keeper.state.session.phase==FieldSessionPhase::shot_keeper_entry &&
            keeper.state.session.action->power==52 && keeper.state.session.current.field.roster[side?1:12].stamina==336,
            "Completed flight prefix did not enter its keeper without repeated11 effects");
        (void)reload(keeper.state);
    }
}
void blocked_flight_recovery_reaches_control_without_repeating_contact() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        auto c=home_tail_content();auto& data=*c.data;
        data.flight=FlightContactContent{};data.flight->defense_actions={0,2};
        data.flight->variation={{{1,128},{1,0}}};data.flight->thresholds[0]={255,254,1,0};
        data.defense.moves[0]={{0,0,23,1}};data.defense.strength_curve.fill(78);
        data.contact=ContactPreludeContent{};data.contact->field_elapsed[1]=1;
        auto m=state();auto& s=m.session;auto& f=s.current.field;
        s.phase=FieldSessionPhase::ball_arrival_callback;f.side=side;f.ball_owner=side?17:6;
        f.ball_x=204;f.ball_y=124;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.selected_defenders=1;
        s.scheduling->selected_ids[0]=side?1:12;
        s.action->power=61;s.action->move_effect=252;s.action->move_flags=101;
        s.recovery->attack_subtype=131;s.recovery->ball_variant=2;s.recovery->x_jitter_control=3;
        s.human_defense_choices=HumanDefenseChoices{{4,3,255,255,0},{3,128,9,255,7}};
        const auto retained_choices=*s.human_defense_choices;
        s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->flags448=std::uint8_t{0};
        for(auto& player:f.roster)player.stamina=400;
        for(auto& player:f.motion){player.x=(132u<<8)|17u;player.y=(124u<<8)|211u;}
        s.shot_flight=ShotFlightContext{18,f.ball_cell,255,false};
        s.ball_trajectory=BallTrajectoryContext{(204u<<8)|17u,(124u<<8)|211u,7,11,3,0};
        s=begin_special_flight_contacts(s);s=compare_special_flight_contact(s,data);
        FieldEncounterPresentation observed{64,0,std::uint8_t{1}};observed.effect_random_first=std::uint8_t{128};
        auto contact=finish_special_flight_contact(s,observed,data);
        require(contact.route==GeneralPassContactRoute::blocked_ball,"Blocked runtime fixture did not reach actual result2");
        s=std::move(contact.state);s.phase=FieldSessionPhase::ball_recovery;m.retained_defense_action=std::uint8_t{0};
        m=reload(m);const auto before=bytes(m);const auto xp=m.session.experience->totals;
        const auto clock=m.session.current.clock.remaining;const auto old_cell=m.session.current.field.ball_cell;
        auto missing=c;missing.field_encounter_observation->movement_motion532.reset();
        const auto rejected=step_match(m,client_input(m,128,128),missing);
        require(rejected.unsupported && bytes(rejected.state)==before,"Missing blocked-flight C606 observation changed state");
        m=tick(m,c,128);
        require(m.session.phase==FieldSessionPhase::restart_area_entry &&
            !m.session.special_move_context->prepared_strength32 && m.session.current.field.ball_cell==old_cell &&
            m.session.experience->totals==xp && m.session.current.clock.remaining==clock &&
            m.session.human_defense_choices->actions==retained_choices.actions &&
            m.session.human_defense_choices->subtypes==retained_choices.subtypes &&
            m.session.ball_trajectory->vx==7 && m.session.ball_trajectory->vy==11 &&
            m.ball_fraction->x==17 && m.ball_fraction->y==211,
            "Blocked-flight movement lost physical history or repeated contact rewards/time");
        m=tick(m,c,128);
        require(m.session.phase==FieldSessionPhase::restart_possession_pending,
            "Interior blocked-flight area gate did not request actual44");
        const auto ack=client_input(m,128,128);
        require(ack.kind==MatchInputKind::presentation_complete && !ack.held && !ack.pressed,
            "Blocked-flight44 consumed gameplay input before its acknowledgement");
        c.field_encounter_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{1}};
        m=tick(m,c,128);require(m.session.phase==FieldSessionPhase::restart_control_entry,
            "Blocked-flight44 did not resume its direct E0DF entry");
        c.field_encounter_observation->presentation.reset();m=tick(m,c,128);
        require(m.session.phase==FieldSessionPhase::control_ready &&
            m.session.current.field.ball_cell==field_cell_at(m.session.current.field.ball_x,m.session.current.field.ball_y) &&
            m.session.experience->totals[0]==xp[0] && m.session.current.clock.remaining==clock &&
            m.session.human_defense_choices->actions==retained_choices.actions &&
            m.session.action->move_effect==252 && m.session.action->move_flags==101 &&
            m.session.ball_trajectory->vx==7 && m.session.ball_trajectory->vy==11,
            "Recovered flight control changed rewards/time or erased inactive physical history");
    }
}
MatchRuntimeState opponent_stunned_state(bool full_history) {
    auto m=state();auto& s=m.session;auto& f=s.current.field;
    s.phase=FieldSessionPhase::stunned_keeper_decided;s.action->menu_route=1;s.action->power=80;
    f.side=11;f.ball_owner=12;f.ball_x=60;f.ball_y=124;f.ball_cell=field_cell_at(60,124);
    f.selected_defenders=2;f.keepers[0].penalty_duration=60;f.keepers[0].stun=6;
    s.scheduling->selected_ids={0,1,0,0,0};s.recovery->attack_subtype=16;s.recovery->ball_variant=1;
    s.control->last_carrier_cell=1;s.area_defender_cursor=0;s.area_sequence_result=1;
    s.keeper_area=KeeperAreaContext{255};s.area_defense=KeeperAreaDefenseContext{};
    s.area_defense->actions={3,3,255,255};s.area_defense->subtypes={0,0,131,128};
    s.area_ai_target=PhaseSessionState::AreaAiTarget{};
    if(full_history)s.human_defense_choices=HumanDefenseChoices{{3,3,255,255,0},{0,0,131,128,3}};
    s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->move_cost43f=std::uint16_t{90};
    s.special_move_context->defense_effect445=std::uint8_t{9};s.special_move_context->defense_subtype43e=std::uint8_t{128};
    s.keeper_decision=KeeperDecisionContext{0,1,0,0,0};m.retained_defense_action=std::uint8_t{3};
    return reload(m);
}
void stunned_keeper_initialization_retains_the_unwritten_defensive_action() {
    for(const bool full_history:{false,true}) {
        const auto m=opponent_stunned_state(full_history);MatchConfig config{};
        config.initial=m.session;config.mode=MatchTimingMode::original_backed;config.seed=0;
        config.retained_defense_action=m.retained_defense_action;config.ball_fraction=m.ball_fraction;
        config.random_values_known=true;const auto initialized=create_match(config,content());
        require(!initialized.unsupported && initialized.state.retained_defense_action==3,
            "Typed script12 initialization replaced actual043D with synthetic keeper metadata");
        require(bytes(reload(initialized.state))==bytes(initialized.state),"Typed script12 initialization lost codec provenance");
    }
}
void opponent_stunned_entry_emits_script_twelve_without_a_vm_effect_sample() {
    for(const bool full_history:{false,true}) {
        auto m=opponent_stunned_state(full_history);m.session.phase=FieldSessionPhase::stunned_keeper_pending;
        m.session.keeper_decision.reset();m.session.area_defender_cursor=2;m=reload(m);auto c=content();
        c.area_shot_observation=AreaShotPipelineInput{};
        c.area_shot_observation->stunned_thresholds=std::array<std::uint8_t,2>{64,0};
        c.field_encounter_observation=FieldEncounterObservation{};
        c.field_encounter_observation->random_values=std::array<std::uint8_t,2>{0,91};
        const auto result=step_match(m,client_input(m,0,0),c);
        require(!result.unsupported,"Typed stunned entry rejected: "+result.diagnostic);
        const auto out=reload(result.state);bool script12=false;
        for(const auto& event:result.events)script12|=event.presentation.kind==ControlPresentationKind::script && event.presentation.id==12;
        require(script12 && out.session.phase==FieldSessionPhase::stunned_keeper_decided && out.retained_defense_action==3 &&
            !out.session.area_defender_cursor && out.session.current.field.roster[12].stamina==300 &&
            out.session.special_move_context->defense_subtype43e==128 && out.session.special_move_context->move_cost43f==90,
            "Typed stunned entry omitted12, applied a nonexistent F3, or replaced actual physical aliases");
    }
}
void opponent_stunned_keeper_runtime_preserves_history_until_the_actual_outlet() {
    for(const bool full_history:{false,true}) {
        auto m=opponent_stunned_state(full_history);auto c=content();
        c.field_encounter_observation=FieldEncounterObservation{};
        c.field_encounter_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{1}};
        const auto event=client_input(m,128,128);
        require(event.kind==MatchInputKind::presentation_complete && !event.held && !event.pressed,
            "Typed script12 did not request its actual acknowledgement");
        m=tick(m,c,128);
        require(m.session.phase==FieldSessionPhase::keeper_outlet_entry && !m.session.current.field.side &&
            m.session.current.field.ball_owner==12 && m.session.current.field.keepers[0].stun==6 &&
            m.session.current.field.keepers[0].timer==0 && m.retained_defense_action==3 &&
            m.session.special_move_context->defense_subtype43e==128 && m.session.special_move_context->move_cost43f==90 &&
            m.session.area_defense && bool(m.session.human_defense_choices)==full_history &&
            !m.session.keeper_decision && !m.session.ball_trajectory,
            "Typed script12 changed physical aliases, charged ordinary catch, or required a fabricated fifth choice");
        c.field_encounter_observation->presentation.reset();
        c.field_encounter_observation->random_values=std::array<std::uint8_t,2>{0,91};
        c.field_encounter_observation->current_home_keeper_y=std::uint8_t{100};
        const auto before=bytes(m);const auto next=step_match(m,client_input(m,0,0),c);
        if(!full_history) {
            require(next.unsupported && bytes(next.state)==before && bytes(m)==before,
                "Partial area history was fabricated or discarded at the boundary outlet handoff");
        } else {
            require(!next.unsupported,"Known-history actual DDFD outlet rejected: "+next.diagnostic);
            m=reload(next.state);
            require(m.session.phase==FieldSessionPhase::keeper_outlet_pending && !m.session.current.field.ball_owner &&
                m.session.current.field.ball_x==60 && m.session.current.field.ball_y==100 &&
                m.session.boundary_restart && m.session.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet &&
                m.session.boundary_restart->recipient5fc==5 && m.session.area_defense && m.session.keeper_area &&
                m.session.area_ai_target && m.session.human_defense_choices->subtypes[4]==3 &&
                m.retained_defense_action==3 && m.ball_fraction->x==17 && m.ball_fraction->y==211,
                "DDFD outlet failed to transfer owner once while retaining physical history and fractions");
            bool script58=false;for(const auto& emitted:next.events)
                script58|=emitted.presentation.kind==ControlPresentationKind::script && emitted.presentation.id==58;
            require(script58,"Actual DDFD outlet omitted script58");
            c.boundary_restart_observation=BoundaryRestartObservation{};
            c.boundary_restart_observation->presentation=BoundaryRestartPresentation{64,0,std::uint8_t{1}};
            c.pass_distance=PassDistanceContent{};c.pass_distance->values.fill(4);
            auto completed=client_input(m,0,0);completed.kind=MatchInputKind::presentation_complete;
            const auto post58=step_match(m,completed,c);
            require(!post58.unsupported,"Actual script58 completion rejected: "+post58.diagnostic);
            m=reload(post58.state);
            require(m.session.phase==FieldSessionPhase::restart_flight_setup && m.session.shot_flight &&
                m.session.shot_flight->counter==26 && m.session.shot_flight->destination==field_cell_at(108,120) &&
                !m.session.area_defense && !m.session.keeper_area && m.session.human_defense_choices->subtypes[4]==3 &&
                m.retained_defense_action==3 && !m.session.ball_trajectory,
                "Actual post58 setup discarded known history or invented flight before E73E");
        }
    }
}
void stunned_keeper_runtime_uses_owning_content_without_observation_inference() {
    for(const bool full_history:{false,true})for(const auto first:{std::uint8_t{0},std::uint8_t{15},std::uint8_t{16},std::uint8_t{255}}) {
        auto m=opponent_stunned_state(full_history);m.session.phase=FieldSessionPhase::stunned_keeper_pending;
        m.session.keeper_decision.reset();m.session.area_defender_cursor=2;m=reload(m);auto c=content();
        c.data->stunned_keeper_thresholds=std::array<std::uint8_t,2>{16,0};
        c.field_encounter_observation=FieldEncounterObservation{};
        c.field_encounter_observation->random_values=std::array<std::uint8_t,2>{first,91};
        const auto expected=static_cast<std::uint8_t>(first<16);const auto before=bytes(m);
        const auto result=step_match(m,client_input(m,0,0),c);
        require(!result.unsupported,"Content-backed stunned entry rejected: "+result.diagnostic);
        const auto out=reload(result.state);
        require(out.session.keeper_decision && out.session.keeper_decision->result_code==expected &&
            out.session.area_sequence_result==expected && out.retained_defense_action==3 && !out.session.area_defender_cursor &&
            out.session.special_move_context->defense_subtype43e==128 && out.session.special_move_context->move_cost43f==90,
            "Owning stunned table lost actual612/616 writes or inferred043D/43E/cost");
        auto conflict=c;conflict.area_shot_observation=AreaShotPipelineInput{};
        conflict.area_shot_observation->stunned_thresholds=std::array<std::uint8_t,2>{17,0};
        const auto rejected=step_match(m,client_input(m,0,0),conflict);
        require(rejected.unsupported && bytes(rejected.state)==before && bytes(m)==before,
            "Contradicting observed threshold table replaced immutable content or changed the source");
    }
}
void home_stunned_keeper_host_acknowledges_twelve_without_random_or_button_consumption() {
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}) {
        auto m=opponent_stunned_state(true);auto& s=m.session;auto& f=s.current.field;
        f.side=0;f.ball_owner=6;f.keepers[0].stun=0;f.keepers[1].stun=6;s.recovery->opposing_player=11;
        s.scheduling->selected_ids={11,12,0,0,0};s.area_defense.reset();s.area_ai_target.reset();
        m.mode=mode;m.demo_rng=mode==MatchTimingMode::provisional_demo?7u:0u;m=reload(m);
        const auto prior_rng=m.demo_rng;const auto prior_clock=m.session.current.clock.remaining;
        const auto prior_xp=m.session.experience->totals;const auto event=client_input(m,128,128);
        require(event.kind==MatchInputKind::presentation_complete && !event.held && !event.pressed,
            "Validated typed HOME55 omitted actual script12 acknowledgement or consumed held attack input");
        auto c=content();c.field_encounter_observation=FieldEncounterObservation{};
        c.field_encounter_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{0}};
        const auto advanced=step_match(m,event,c);
        require(!advanced.unsupported,"Typed HOME55 host acknowledgement rejected: "+advanced.diagnostic);
        const auto out=reload(advanced.state);
        require(out.session.phase==FieldSessionPhase::keeper_outlet_entry && out.session.current.field.side==11 &&
            out.session.current.field.ball_owner==6 && out.session.current.field.keepers[1].stun==6 &&
            out.retained_defense_action==3 && out.demo_rng==prior_rng &&
            out.session.current.clock.remaining==prior_clock && out.session.experience->totals==prior_xp &&
            out.session.special_move_context->defense_subtype43e==128 && out.session.special_move_context->move_cost43f==90 &&
            !out.session.keeper_decision && !out.session.ball_trajectory && out.session.human_defense_choices,
            "Actual script12 acknowledgement sampled an unused RNG, charged a normal catch, or rewrote retained aliases");
    }
}
void opponent_aerial_special_runs_its_real_prefix_and_two_callback_results() {
    for(const auto variant:{std::uint8_t{1},std::uint8_t{2}}) {
        auto c=home_tail_content();auto& data=*c.data;
        auto rules=std::make_shared<SpecialMoveContent>(*data.special_moves);
        rules->types[2].slots[0]={{16,std::uint8_t{1},SpecialMovePredicateKind::always,{}},
            {15,std::uint8_t{2},SpecialMovePredicateKind::always,{}}};data.special_moves=rules;
        data.attack.moves[0].resize(17);data.attack.moves[0][16]={252,0,200,32};
        data.attack.moves[0][15]=data.attack.moves[0][16];data.attack.strength_curve.fill(80);
        data.defense.moves[3].resize(3);data.defense.moves[3][1]={0,0,80,0};
        data.defense.moves[3][2]=data.defense.moves[3][1];data.defense.strength_curve.fill(80);
        data.ai_goal_area_choice=AiGoalAreaChoiceContent{};data.ai_goal_area_choice->rows.resize(2);
        data.ai_goal_area_choice->profile_rows[1]=1;data.ai_goal_area_choice->rows[0].fill(17);
        data.ai_goal_area_choice->rows[1].fill(0);data.ai_area_choice=AiAreaChoiceContent{};
        data.ai_area_choice->cells[0]={17,0};
        data.field_comparison.attack_groups.fill(0);data.field_comparison.defense_groups.fill(0);
        data.field_comparison.eligibility.resize(3);data.field_comparison.variation.resize(3,{1,128});
        data.field_comparison.thresholds={200,100,50,0};
        data.contact=ContactPreludeContent{};data.contact->field_elapsed.fill(2);data.contact->keeper_elapsed.fill(1);
        data.contact->defender_status.fill(6);data.area_prefix_elapsed=std::array<std::uint8_t,7>{};
        (*data.area_prefix_elapsed)[0]=2;data.experience->stage_bases[0]=64;data.experience->reward_factors[1]=12;
        auto m=state();auto& s=m.session;auto& f=s.current.field;
        s.phase=FieldSessionPhase::keeper_area_defense_complete;s.action->action=1;s.action->menu_route=1;s.action->cursor=2;
        f.side=11;f.ball_owner=12;f.ball_x=60;f.ball_y=124;f.ball_cell=field_cell_at(60,124);
        f.selected_defenders=2;f.random_first=f.random_second=0;
        for(auto& player:f.roster)player={2,0,400};
        for(auto& player:f.motion){player.x=(60u<<8)|17u;player.y=(124u<<8)|211u;}
        s.recovery->attack_subtype=0;s.recovery->ball_variant=variant;
        s.scheduling->selected_ids={1,2,0,0,0};s.keeper_area=KeeperAreaContext{255};
        s.area_defense=KeeperAreaDefenseContext{};s.area_defense->actions={3,3,255,255};
        s.area_defense->subtypes={0,0,131,128};s.area_ai_target=PhaseSessionState::AreaAiTarget{};
        s.human_defense_choices=HumanDefenseChoices{{3,3,255,255,0},{0,0,131,128,7}};
        const auto history=*s.human_defense_choices;s.area_defender_cursor=224;s.area_sequence_result=3;
        s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->story_stage2b=std::uint8_t{33};
        s.special_move_context->flags448=std::uint8_t{0};s.special_move_context->cursor622=std::uint8_t{7};
        s.special_move_context->move_cost43f=std::uint16_t{90};s.special_move_context->prepared_strength32=std::uint16_t{12};
        s.special_move_context->defense_effect445=std::uint8_t{9};s.special_move_context->defense_subtype43e=std::uint8_t{128};
        m.retained_defense_action=std::uint8_t{3};m=reload(m);unsigned callbacks=0,steps=0;
        while(m.session.phase!=FieldSessionPhase::shot_approach_ready && steps++<24) {
            const auto phase=m.session.phase;const auto event=client_input(m,128,128);
            require(!event.held && !event.pressed,"Typed opponent numeric flow consumed attacking buttons");
            c.field_encounter_observation->presentation.reset();
            if(event.kind==MatchInputKind::presentation_complete)
                c.field_encounter_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{1}};
            if(phase==FieldSessionPhase::keeper_area_contact_clock_done) {
                const auto before=bytes(m);const auto missing=step_match(m,event,c);
                require(missing.unsupported && bytes(missing.state)==before,"Missing opponent two-F3 observation was not atomic");
                c.field_encounter_observation->presentation->result_effect_random_first=std::array<std::uint8_t,2>{128,128};
                ++callbacks;
            }
            m=tick(m,c,128);
            if(phase==FieldSessionPhase::keeper_area_ai_chosen)
                require(m.session.action->power==80 && m.session.action->move_flags==4 &&
                    m.session.recovery->attack_subtype==(variant==1?144:143) &&
                    m.session.current.field.roster[12].stamina==400,
                    "Opponent special preparation used an ordinary row or charged AI energy");
            if(m.session.phase==FieldSessionPhase::keeper_area_defender_compared) {
                MatchConfig config{};config.initial=m.session;config.mode=MatchTimingMode::original_backed;config.seed=0;
                config.ball_fraction=m.ball_fraction;config.random_values_known=true;
                const auto restored=create_match(config,c);
                require(!restored.unsupported && restored.state.retained_defense_action==std::optional<std::uint8_t>{std::uint8_t{3}},
                    "Match initialization did not bind the actual typed opponent contact action");
            }
        }
        require(m.session.phase==FieldSessionPhase::shot_approach_ready && callbacks==2 &&
            m.session.current.field.roster[1].stamina==192 && m.session.current.field.roster[2].stamina==192 &&
            m.session.current.field.roster[12].stamina==400 && m.session.action->power==80 &&
            m.session.current.clock.remaining==149 && m.session.experience->totals[0]==3 &&
            !m.session.special_move_context->prepared_strength32 && m.session.special_move_context->move_cost43f==80 &&
            m.session.human_defense_choices->actions==history.actions && m.session.human_defense_choices->subtypes==history.subtypes &&
            m.ball_fraction->x==17 && m.ball_fraction->y==211,
            "Opponent aerial runtime lost a callback, repeated loss/XP/time, or erased physical choice/fraction history");
    }
}
}
int main() {
#if defined(_MSC_VER) && defined(_DEBUG)
    _CrtSetReportMode(_CRT_ASSERT,_CRTDBG_MODE_FILE);_CrtSetReportFile(_CRT_ASSERT,_CRTDBG_FILE_STDERR);
    _set_abort_behavior(0,_WRITE_ABORT_MSG|_CALL_REPORTFAULT);
#endif
    unsigned failed=0;
    for(const auto& test:{std::pair<const char*,void(*)()>{"attack",attack_menu_preserves_buttons_and_once_only_energy},
        {"defense",defense_registration_waits_for_accepted_inspection},
        {"story",story_shot_prepares_once_then_scores_without_a_keeper_comparison},
        {"aerial",home_aerial_special_uses_its_area_prefix_and_retained_keeper_choice},
        {"ai_scratch",field_ai_choice_updates_its_actual_defense_subtype},
        {"home_deflection_tail",home_deflection_uses_immutable_clearance_and_roundtrips_its_timeout},
        {"home_recovery_tail",home_loose_recovery_reenters_control_with_its_real_prefix_and_fractions},
        {"home_retained_cell",home_area_reentry_selects_with_the_retained_cell_before_a_new_position_write},
        {"field_single_vm",field_result_applies_its_single_vm_effect_before_reward_and_clock},
        {"shot_flight_runtime",shot_flight_runtime_uses_actual_wait_numeric_selector_and_eleven_ack},
        {"blocked_flight_runtime",blocked_flight_recovery_reaches_control_without_repeating_contact},
        {"opponent_aerial_runtime",opponent_aerial_special_runs_its_real_prefix_and_two_callback_results},
        {"stunned_initialization",stunned_keeper_initialization_retains_the_unwritten_defensive_action},
        {"opponent_stunned_entry",opponent_stunned_entry_emits_script_twelve_without_a_vm_effect_sample},
        {"stunned_content",stunned_keeper_runtime_uses_owning_content_without_observation_inference},
        {"home_stunned_host",home_stunned_keeper_host_acknowledges_twelve_without_random_or_button_consumption},
        {"opponent_stunned_runtime",opponent_stunned_keeper_runtime_preserves_history_until_the_actual_outlet}}) {
        try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& error){++failed;std::cerr<<"FAIL "<<test.first<<": "<<error.what()<<'\n';}
    }
    return failed?1:0;
}
