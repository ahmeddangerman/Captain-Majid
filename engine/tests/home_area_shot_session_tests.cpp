#include "captain/home_area_shot_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/match_save.hpp"
#include "captain/area_shot_terminal.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace captain;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F> void rejects(F f){bool rejected=false;try{f();}catch(const std::invalid_argument&){rejected=true;}require(rejected,"Malformed/replayed home-area operation was accepted");}
PhaseSessionState state() {
    PhaseSessionState s{};s.phase=FieldSessionPhase::keeper_area_ai_chosen;
    s.action=ActionContext{};s.action->action=0;s.action->menu_route=1;s.action->power=91;
    s.recovery=RecoveryContext{};s.recovery->attack_subtype=3;s.recovery->ball_variant=2;
    s.control=ControlContext{};s.control->controlled_player=1;
    s.scheduling=SchedulingContext{};s.scheduling->selected_ids={11,12,0,0,0};
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={3,3,255,255,255};
    s.human_defense_choices->subtypes={0,0,7,8,9};s.experience=ExperienceState{};s.score=MatchScoreContext{};
    auto& f=s.current.field;f.side=0;f.ball_owner=6;f.ball_x=196;f.ball_y=124;
    f.ball_cell=field_cell_at(196,124);f.random_first=20;f.random_second=31;f.selected_defenders=2;
    for(auto& player:f.roster)player={2,4,600};
    for(auto& player:f.motion){player.x=static_cast<std::uint16_t>((196u<<8)|17u);player.y=static_cast<std::uint16_t>((124u<<8)|211u);}
    s.current.clock.remaining=137;s.special_move_context=SpecialMoveSessionContext{};
    s.special_move_context->move_cost43f=std::uint16_t{77};s.special_move_context->prepared_strength32=std::uint16_t{83};
    return s;
}
ShotContent content() {
    ShotContent c{};c.field_players.ordinary.fill(0);c.field_players.skills.resize(1);c.field_players.skills[0][1]=7;
    for(auto& selectors:c.attack.skill_selectors)selectors={1,1,1};
    c.attack.moves[0].resize(4);c.attack.moves[0][3]={93,5,17,57};
    for(unsigned i=0;i<c.attack.strength_curve.size();++i)c.attack.strength_curve[i]=static_cast<std::uint8_t>(i+40u);
    c.contact=ContactPreludeContent{};c.contact->field_elapsed.fill(2);c.contact->keeper_elapsed.fill(1);
    c.contact->defender_status.fill(4);return c;
}
ShotContent choice_content(unsigned candidate) {
    auto c=content();c.ai_area_choice=AiAreaChoiceContent{};c.ai_area_choice->cells[0]={17,0};
    c.home_area_defense_profile_rows=std::array<std::uint8_t,120>{};
    c.ai_pass_defense=AiPassDefenseContent{};c.ai_pass_defense->profile_rows.resize(118);c.ai_pass_defense->rows.resize(1);
    c.ai_pass_defense->rows[0].fill(static_cast<std::uint8_t>(candidate*17u));c.field_players.team_types={2};
    auto rules=std::make_shared<SpecialMoveContent>();rules->predicates={29,41,4,4,201,8};
    rules->dispatch={{0,1,2,3},{4,5,6},65,0};rules->home_keeper.action=2;
    rules->types[2].slots[6]={{7,{},SpecialMovePredicateKind::always,{}},{6,{},SpecialMovePredicateKind::always,{}}};
    rules->types[0].slots[6]={{9,{},SpecialMovePredicateKind::always,{}}};
    rules->types[82].first_slot_kind=SpecialMoveFirstSlotKind::keeper_scalar;rules->types[82].keeper_subtype=2;
    c.special_moves=rules;return c;
}
PhaseSessionState roundtrip(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);
    std::istringstream in(out.str(),std::ios::binary);auto restored=load_phase_session(in);
    std::ostringstream again(std::ios::binary);write_phase_session(again,restored);
    require(out.str()==again.str(),"Home area phase roundtrip changed represented bytes");
    MatchRuntimeState m{};m.session=restored;m.mode=MatchTimingMode::original_backed;
    m.retained_defense_action=std::uint8_t{6};
    if(restored.area_contact)m.retained_defense_action=restored.area_contact->defense_action;
    else if(restored.current.field.selected_defenders && restored.phase>=FieldSessionPhase::keeper_area_defenders_announced) {
        const auto count=restored.current.field.selected_defenders;
        const auto previous=restored.area_defender_cursor?restored.area_defender_cursor-1u:count-1u;
        m.retained_defense_action=restored.human_defense_choices->actions[previous];
    }
    m.ball_fraction=MatchBallFraction{17,211};MatchContentIdentity id{};id[0]=1;
    std::ostringstream saved(std::ios::binary);write_match_save(saved,m,id);
    std::istringstream input(saved.str(),std::ios::binary);auto matched=load_match_save(input,id);
    std::ostringstream second(std::ios::binary);write_match_save(second,matched,id);
    require(saved.str()==second.str() && matched.ball_fraction->x==17 && matched.ball_fraction->y==211,
        "Home area match roundtrip changed state or physical fractions");return matched.session;
}
ShotContent comparison_content() {
    auto c=content();
    for(auto& selectors:c.defense.skill_selectors)selectors={1,1,1};
    c.defense.moves[3]={{29,0,44,1}};c.defense.strength_curve.fill(128);
    c.goalkeepers.ordinary.fill(0);c.goalkeepers.skills.resize(1);c.goalkeepers.skills[0].fill(3);
    c.keeper.skill_selectors.fill(23);c.keeper.moves[3]={{47,0,99,2}};c.keeper.strength_curve.fill(128);
    c.field_comparison.attack_groups.fill(0);c.field_comparison.defense_groups.fill(1);
    c.field_comparison.eligibility={0,0,0};c.field_comparison.variation={{{1,1}},{{255,0}},{{255,0}}};
    c.field_comparison.thresholds={200,60,20,0};return c;
}
ShotContent dispatch_content() {
    auto c=content();c.movement=FieldPhaseContent{};c.movement->profiles.speeds.push_back({0,0});
    c.movement->geometry.direction_thresholds.fill(65535);
    for(auto& row:c.movement->targets.on_ball)row.fill(240);
    for(auto& row:c.movement->targets.off_ball)row.fill(240);
    c.experience=ExperienceContent{};c.experience->player_mappings[2]=5;
    c.experience->reward_factors[1]=12;c.experience->stage_bases[0]=64;return c;
}
void owning_home_role_admits_keeper_first_and_full_five_slot_storage() {
    auto s=state();require(is_home_area_shot_session_state(s),"Genuine home area shot role is unrepresented");
    validate_home_area_shot_session_state(s);
    s.current.field.selected_defenders=5;s.scheduling->selected_ids={11,12,13,14,15};
    s.human_defense_choices->actions={3,3,3,3,3};s.human_defense_choices->subtypes={0,0,0,0,0};
    validate_home_area_shot_session_state(s);
    auto bad=s;bad.scheduling->selected_ids[2]=11;rejects([&]{validate_home_area_shot_session_state(bad);});
    bad=s;bad.scheduling->selected_ids[0]=0;rejects([&]{validate_home_area_shot_session_state(bad);});
}
void preparation_spends_once_and_keeps_actual_retained_defense_choices() {
    const auto s=state();const auto prepared=prepare_home_area_shot_attack(s,content()).state;
    require(prepared.phase==FieldSessionPhase::keeper_area_attack_prepared && prepared.current.field.roster[6].stamina==327 &&
        prepared.action->power==36 && prepared.recovery->attack_subtype==3,"Home area attack preparation lost once-only actual energy/power");
    require(prepared.special_move_context->move_cost43f==273 && prepared.special_move_context->prepared_strength32==60,
        "Home area preparation did not update physical cost/strength aliases");
    require(prepared.human_defense_choices->actions==s.human_defense_choices->actions &&
        prepared.human_defense_choices->subtypes==s.human_defense_choices->subtypes,"Attack preparation reselected/cleared the canonical HDC prefix");
    rejects([&]{(void)prepare_home_area_shot_attack(prepared,content());});
    require(s.current.field.roster[6].stamina==600 && s.action->power==91,"Pure area preparation mutated its input");
}
void initial_area_result_one_preserves_power_and_xp_before_its_owned_clock() {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_defender_compared;s.area_defender_cursor=1;
    s.recovery->opposing_player=12;s.area_sequence_result=1;s.current.field.elapsed=1;
    s.area_contact=AreaContactContext{1,3,0,0,57,20,36,9,130,1,false};s.action->power=80;
    s.special_move_context->prepared_strength32=std::uint16_t{57};s.special_move_context->move_cost43f=std::uint16_t{20};
    const auto result=advance_home_area_shot_contact_clock(s,content());
    require(result.state.action->power==80 && result.state.experience->totals==s.experience->totals,
        "Initial-area result1 incorrectly executed field819C power-loss/XP logic");
    require(result.state.current.clock.remaining==135 && result.state.current.field.elapsed==3 &&
        result.state.current.field.motion[field_motion_index(12)].status==4,
        "Area status/clock did not run before its result presentation");
    require(result.state.phase==FieldSessionPhase::keeper_area_contact_clock_done,"Area result clock reached the wrong owning boundary");
}
void keeper_action_three_increments_617_only_at_post_presentation_advance() {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_contact_presented;s.area_defender_cursor=0;
    s.recovery->opposing_player=11;s.area_sequence_result=1;s.control->last_carrier_cell=4;
    s.area_contact=AreaContactContext{0,3,0,0,57,20,36,9,130,1,false};
    s.special_move_context->prepared_strength32=std::uint16_t{57};s.special_move_context->move_cost43f=std::uint16_t{20};
    const auto next=advance_home_area_shot_defender(s).state;
    require(next.control->last_carrier_cell==5 && next.area_defender_cursor==1 &&
        next.phase==FieldSessionPhase::keeper_area_defender_next,"Initial keeper action3 lost its physical617 increment or next-slot route");
    require(next.action->power==91,"Keeper area result1 applied unowned shot power loss");
}
void area_context_two_keeps_its_own_defensive_mapping_and_first_intercept() {
    auto s=state();const std::uint8_t actions[]={5,3,2,3},subtypes[]={0,0,7,1};
    for(unsigned candidate=0;candidate<4;++candidate) {
        const auto selected=choose_home_area_shot_defense_choice(s,12,choice_content(candidate));
        require(selected.action==actions[candidate] && selected.raw_subtype==subtypes[candidate],
            "Area context2 reused field/pass mappings or lost the first intercept option");
    }
    s.current.field.roster[12].type=0;
    require(choose_home_area_shot_defense_choice(s,12,choice_content(2)).raw_subtype==9,
        "Area generic AI profile replaced raw type0 catalog identity");
    require(s.current.field.roster[12].stamina==600,"Area AI selection consumed stamina");
}
void area_keeper_skip_four_and_scalar_namespace_do_not_use_the_ordinary_guard() {
    auto s=state();s.current.field.roster[11].type=82;s.current.field.roster[11].stamina=0;
    auto c=choice_content(0);auto keeper=std::make_shared<AiKeeperContent>();
    for(unsigned i=4;i<8;++i)keeper->rows[0][i]=68;
    c.ai_keeper_choice=keeper;
    auto choice=choose_home_area_shot_defense_choice(s,11,c);
    require(choice.action==4 && choice.raw_subtype==0,"Genuine route1 goalkeeper action4 was rejected or translated");
    for(unsigned i=4;i<8;++i)keeper->rows[0][i]=0;
    choice=choose_home_area_shot_defense_choice(s,11,c);
    require(choice.action==0 && choice.raw_subtype==2,"Area keeper action0 failed its typed scalar helper");
    require(s.current.field.roster[11].stamina==0,"Area keeper AI selection applied a cost gate/debit");
}
void area_ai_does_not_validate_inactive_output_choices_before_its_actual_writes() {
    auto s=state();s.current.field.selected_defenders=5;s.scheduling->selected_ids={11,12,13,14,15};
    s.human_defense_choices->actions.fill(255);s.human_defense_choices->subtypes.fill(255);
    const auto choice=choose_home_area_shot_defense_choice(s,12,choice_content(2));
    require(choice.action==2 && choice.raw_subtype==7,"Area AI consumed old HDC output before selecting its actual new choice");
    require(s.human_defense_choices->actions[0]==255 && s.human_defense_choices->subtypes[4]==255,
        "Area AI initialized fake output choices instead of leaving its input unchanged");
}
void area_context_two_requires_its_distinct_plus_nine_profile_mapping() {
    auto c=choice_content(0);c.ai_pass_defense->rows.resize(2);c.ai_pass_defense->rows[1].fill(34);
    (*c.home_area_defense_profile_rows)[1]=1;c.ai_pass_defense->profile_rows[1]=0;
    const auto selected=choose_home_area_shot_defense_choice(state(),12,c);
    require(selected.action==2 && selected.raw_subtype==7,
        "Area context2 incorrectly used the pass-defense plus7 profile instead of its owning plus9 map");
    c.home_area_defense_profile_rows.reset();
    rejects([&]{(void)choose_home_area_shot_defense_choice(state(),12,c);});
}
void prefix_batch_preserves_unowned_cursor_until_observed_completion() {
    auto prepared=prepare_home_area_shot_attack(state(),content()).state;prepared.area_defender_cursor=5;
    prepared.control->last_carrier_cell=74;
    const auto pending=begin_home_area_shot_prefix(prepared);
    require(pending.state.phase==FieldSessionPhase::keeper_area_defense_entry && pending.state.area_defender_cursor==5 &&
        pending.state.control->last_carrier_cell==74,"Prefix request invented post-presentation616/617 writes");
    const std::uint8_t scripts[]={1,2,2,4};unsigned count=0;
    for(const auto& request:pending.presentation)if(request.kind==ControlPresentationKind::script) {
        require(count<4 && request.id==scripts[count],"Prefix request translated or reordered actual C54E script IDs");++count;
    }
    require(count==4,"Prefix presentation omitted a selected keeper/field defender");
    const auto ready=acknowledge_home_area_shot_prefix(pending.state,{64,3,std::uint8_t{7}}).state;
    require(ready.phase==FieldSessionPhase::keeper_area_defenders_announced && ready.area_defender_cursor==0 &&
        ready.control->last_carrier_cell==0 && ready.control->facing==64 && ready.control->motion_requested==3,
        "Prefix acknowledgement lost observed presentation or numeric82F4 resets");
}
void field_area_comparison_keeps_canonical_choices_and_never_debits_defender() {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_defenders_announced;s.area_defender_cursor=1;
    s.current.field.random_first=128;s.current.field.random_second=128;s.action->power=64;
    validate_home_area_shot_session_state(s);const auto result=compare_home_area_shot_defender(s,comparison_content()).state;
    require(result.phase==FieldSessionPhase::keeper_area_defender_compared && result.area_sequence_result==1 &&
        result.area_contact->score==64 && result.area_contact->strength==64 && result.area_contact->loss==16,
        "Home area comparison lost its grouped64ratio result");
    require(result.current.field.roster[12].stamina==600 && result.action->power==64 && result.area_contact->cost==300,
        "Home area contact charged opposing AI stamina or applied candidate power loss");
    require(result.special_move_context->prepared_strength32==128 && result.special_move_context->move_cost43f==300 &&
        result.special_move_context->defense_effect445==29 && result.special_move_context->defense_subtype43e==0 &&
        result.human_defense_choices->subtypes==s.human_defense_choices->subtypes,
        "Area selector7 aliases or canonical raw choices were lost");
    (void)roundtrip(result);rejects([&]{(void)compare_home_area_shot_defender(result,comparison_content());});
}
void initial_keeper_comparison_uses64ratio_without_normal_keeper_state_bonus() {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_defenders_announced;s.area_defender_cursor=0;
    s.current.field.random_first=128;s.current.field.random_second=128;s.action->power=64;
    s.current.field.keepers[1].stun=5;s.current.field.keepers[1].penalty=7;s.current.field.keepers[1].penalty_duration=9;
    validate_home_area_shot_session_state(s);const auto result=compare_home_area_shot_defender(s,comparison_content()).state;
    require(result.area_sequence_result==1 && result.area_contact->score==64 && result.area_contact->strength==64 &&
        result.area_contact->cost==611 && result.special_move_context->defense_effect445==47,
        "Initial area keeper incorrectly used ordinary192ratio/timer/penalty arithmetic");
    require(result.current.field.keepers[1].stun==5 && result.current.field.keepers[1].penalty==7 &&
        result.current.field.roster[11].stamina==600,"Initial keeper comparison mutated keeper status or stamina");
    (void)roundtrip(result);
}
void skipped_area_choice_preserves_stat_aliases_but_clears_prior_result() {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_defenders_announced;s.area_sequence_result=3;
    s.human_defense_choices->actions[0]=4;s.human_defense_choices->subtypes[0]=255;
    validate_home_area_shot_session_state(s);const auto result=compare_home_area_shot_defender(s,ShotContent{}).state;
    require(result.phase==FieldSessionPhase::keeper_area_defender_next && result.area_defender_cursor==1 &&
        result.area_sequence_result==0 && !result.area_contact && result.recovery->opposing_player==11 &&
        result.special_move_context->defense_subtype43e==255,"Skipped keeper action lost actual raw/612/cursor writes");
    require(result.special_move_context->move_cost43f==77 && result.special_move_context->prepared_strength32==83,
        "Skipped area choice fabricated a stat loader");(void)roundtrip(result);
}
void added_time_ack_and_result_ack_do_not_repeat_clock_or_reward() {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_defender_compared;s.area_defender_cursor=1;
    s.recovery->opposing_player=12;s.area_sequence_result=1;s.current.clock.remaining=2;s.current.field.random_first=128;
    s.area_contact=AreaContactContext{1,3,0,0,57,20,36,9,130,1,false};
    s.special_move_context->prepared_strength32=std::uint16_t{57};s.special_move_context->move_cost43f=std::uint16_t{20};
    validate_home_area_shot_session_state(s);const auto pending=advance_home_area_shot_contact_clock(s,content());
    require(pending.state.phase==FieldSessionPhase::keeper_area_contact_added_time && pending.clock==ClockContinuation::added_time_presentation,
        "Area contact lost actual added-time presentation boundary");
    const auto resumed=resume_home_area_shot_contact_clock(pending.state);
    require(resumed.presentation.size()==2 && resumed.presentation[0].id==6 && resumed.presentation[1].id==7 &&
        resumed.state.current.field.elapsed==pending.state.current.field.elapsed,"Added time ACK repeated clock or lost actual area result scripts");
    const auto presented=acknowledge_home_area_shot_contact(roundtrip(resumed.state),{64,2,std::uint8_t{11}}).state;
    require(presented.phase==FieldSessionPhase::keeper_area_contact_presented && presented.control->motion_requested==2 &&
        presented.experience->totals[10]==2816 && presented.action->power==91,"Contact ACK lost explicit observations or mutated incoming power");
    const auto next=advance_home_area_shot_defender(roundtrip(presented)).state;
    require(next.phase==FieldSessionPhase::keeper_area_prefix_done && next.area_defender_cursor==2,"Contact ACK failed to finish its canonical prefix");
    (void)roundtrip(next);rejects([&]{(void)resume_home_area_shot_contact_clock(resumed.state);});
}
void prefix_clock_runs_once_after_all_contacts_and_empty_prefix_retains616() {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_prefix_done;s.area_defender_cursor=2;s.area_sequence_result=1;
    auto c=content();c.area_prefix_elapsed=std::array<std::uint8_t,7>{2,1,3,4,5,6,7};
    validate_home_area_shot_session_state(s);const auto elapsed=advance_home_area_shot_prefix_clock(s,c).state;
    require(elapsed.phase==FieldSessionPhase::keeper_area_prefix_clock_done && elapsed.current.clock.remaining==135 &&
        elapsed.current.field.elapsed==2 && elapsed.action->power==91,"Area prefix clock repeated comparison or changed power");
    (void)roundtrip(elapsed);rejects([&]{(void)advance_home_area_shot_prefix_clock(elapsed,c);});
    auto empty=state();empty.current.field.selected_defenders=0;empty.area_defender_cursor=65;
    const auto pending=begin_home_area_shot_prefix(prepare_home_area_shot_attack(empty,content()).state);
    require(pending.presentation.size()==1 && pending.presentation[0].id==1,"Empty prefix fabricated defender announcements");
    const auto done=acknowledge_home_area_shot_prefix(pending.state,{0,0,{}}).state;
    require(done.phase==FieldSessionPhase::keeper_area_prefix_done && done.area_defender_cursor==65 && !done.control->last_carrier_cell,
        "Empty area prefix fabricated616zero instead of preserving inactive byte");(void)roundtrip(done);
    const auto empty_clock=advance_home_area_shot_prefix_clock(done,c).state;
    require(empty_clock.current.clock.remaining==136 && empty_clock.current.field.elapsed==1,
        "Empty area prefix incorrectly reused nonempty shot timing instead of actual90DDone");
}
void represented_contact_aliases_must_match_the_actual_prepared_comparison() {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_defender_compared;s.area_defender_cursor=1;
    s.recovery->opposing_player=12;s.area_sequence_result=1;
    s.area_contact=AreaContactContext{1,3,0,9,57,20,36,9,130,1,false};
    auto& c=*s.special_move_context;c.prepared_strength32=std::uint16_t{57};c.move_cost43f=std::uint16_t{20};
    c.defense_subtype43e=std::uint8_t{0};c.defense_effect445=std::uint8_t{9};validate_home_area_shot_session_state(s);
    auto bad=s;bad.special_move_context->prepared_strength32=std::uint16_t{58};rejects([&]{validate_home_area_shot_session_state(bad);});
    bad=s;bad.special_move_context->move_cost43f=std::uint16_t{21};rejects([&]{validate_home_area_shot_session_state(bad);});
    bad=s;bad.special_move_context->defense_subtype43e=std::uint8_t{2};rejects([&]{validate_home_area_shot_session_state(bad);});
    bad=s;bad.special_move_context->defense_effect445=std::uint8_t{10};rejects([&]{validate_home_area_shot_session_state(bad);});
    require(s.special_move_context->prepared_strength32==57 && s.area_contact->cost==20,"Malformed-state checks mutated their input");
}
void home_area_phase_contracts_keep_acknowledgements_and_random_observations_explicit() {
    auto s=state();
    for(auto phase:{FieldSessionPhase::keeper_area_defense_entry,FieldSessionPhase::keeper_area_contact_clock_done,
        FieldSessionPhase::keeper_area_contact_added_time,FieldSessionPhase::keeper_area_prefix_added_time,
        FieldSessionPhase::keeper_area_attack_continuation}) {
        s.phase=phase;require(home_area_shot_needs_acknowledgement(s),"Home area phase lost a required actual presentation acknowledgement");
    }
    for(auto phase:{FieldSessionPhase::keeper_area_ai_chosen,FieldSessionPhase::keeper_area_defenders_announced,
        FieldSessionPhase::keeper_area_defender_compared,FieldSessionPhase::keeper_area_defender_next,
        FieldSessionPhase::keeper_area_prefix_done,FieldSessionPhase::keeper_area_terminal_result,
        FieldSessionPhase::keeper_area_prefix_clock_done,FieldSessionPhase::keeper_area_attack_continuation}) {
        s.phase=phase;require(home_area_shot_consumes_random(s),"Home area phase lost an owning random observation");
    }
    s.phase=FieldSessionPhase::keeper_area_defenders_announced;s.human_defense_choices->actions[0]=4;
    require(!home_area_shot_consumes_random(s),"Skipped keeper area action invented random consumption");
    s.phase=FieldSessionPhase::keeper_area_contact_presented;
    require(!home_area_shot_needs_acknowledgement(s) && !home_area_shot_consumes_random(s),"Post-presentation cursor advance sampled or acknowledged twice");
    s.action->menu_route=0;require(!home_area_shot_needs_acknowledgement(s) && !home_area_shot_consumes_random(s),"Home area predicates consumed an unrelated caller");
}
void completed_area_dispatch_moves_then_awards_once_before_actual_script_eight() {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_prefix_clock_done;s.area_defender_cursor=2;
    s.area_sequence_result=1;s.current.field.elapsed=2;
    const auto result=dispatch_home_area_shot(roundtrip(s),dispatch_content());
    require(result.state.phase==FieldSessionPhase::keeper_area_attack_continuation && result.state.current.field.elapsed==0 &&
        result.state.experience->totals[5]==3 && result.state.action->power==91,
        "Completed area prefix did not move and award attacker XP exactly once");
    require(!result.state.special_move_context->prepared_strength32 && result.state.special_move_context->move_cost43f==77 &&
        result.state.current.field.selected_defenders==2 && result.state.scheduling->selected_ids==s.scheduling->selected_ids &&
        result.state.human_defense_choices->subtypes==s.human_defense_choices->subtypes,
        "Area C606 kept pointer scratch as strength or erased physical prefix history");
    require(result.presentation.size()==1 && result.presentation[0].kind==ControlPresentationKind::script && result.presentation[0].id==8,
        "Area dispatch translated the actual script8 request");
    (void)roundtrip(result.state);rejects([&]{(void)dispatch_home_area_shot(result.state,dispatch_content());});
    require(s.experience->totals[5]==0 && s.current.field.elapsed==2,"Area dispatch mutated its input");
}
void empty_area_dispatch_preserves_stale_cursor_and_does_not_award_attacker_xp() {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_prefix_clock_done;s.area_defender_cursor=65;
    s.area_sequence_result=0;s.current.field.selected_defenders=0;s.current.field.elapsed=2;
    auto c=dispatch_content();c.experience.reset();
    const auto result=dispatch_home_area_shot(roundtrip(s),c).state;
    require(result.phase==FieldSessionPhase::keeper_area_attack_continuation && result.area_defender_cursor==65 &&
        result.experience->totals==s.experience->totals && !result.special_move_context->prepared_strength32,
        "Empty area prefix invented active616 or attacker experience");(void)roundtrip(result);
}
PhaseSessionState post_dispatch() {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_attack_continuation;s.area_defender_cursor=2;
    s.area_sequence_result=1;s.current.field.elapsed=0;s.recovery->opposing_player=12;
    s.special_move_context->prepared_strength32.reset();s.keeper_area=KeeperAreaContext{255};return s;
}
void script_eight_ack_applies_contact_clock_before_real_shot_approach_handoff() {
    auto s=post_dispatch();const auto ready=acknowledge_home_area_shot_attack(s,{64,3,std::uint8_t{7}},content()).state;
    require(ready.phase==FieldSessionPhase::shot_approach_ready && ready.action->menu_route==0 &&
        ready.current.clock.remaining==135 && ready.current.field.elapsed==2 && ready.control->facing==64 &&
        ready.control->motion_requested==3 && ready.experience->totals[10]==1792,
        "Script8 acknowledgement skipped its actual SEC9095/621write");
    require(ready.current.field.selected_defenders==2 && ready.area_defender_cursor==2 &&
        ready.human_defense_choices->actions==s.human_defense_choices->actions && !ready.shot_flight && !ready.ball_trajectory,
        "Shot approach handoff erased old physical prefix or fabricated active flight");
    require(is_home_area_shot_continuation_state(ready),"Home area shot approach origin is unrepresented");
    validate_home_area_shot_continuation_state(ready);(void)roundtrip(ready);
}
void participating_keeper_goes_directly_to_stunned_entry_without_shot_flight() {
    auto s=post_dispatch();s.control->last_carrier_cell=1;
    const auto ready=acknowledge_home_area_shot_attack(s,{0,2,{}},content()).state;
    require(ready.phase==FieldSessionPhase::stunned_keeper_pending && ready.current.field.keepers[1].stun==6 &&
        ready.recovery->opposing_player==11 && ready.area_defender_cursor==2 && ready.control->last_carrier_cell==1 &&
        !ready.shot_flight && !ready.ball_trajectory,"Keeper participation invented a flight or lost actual88F3entry");
    validate_home_area_shot_continuation_state(ready);(void)roundtrip(ready);
}
void empty_attack_ack_requires_actual_retained_defense_action_and_added_time_resumes_once() {
    auto s=post_dispatch();s.current.field.selected_defenders=0;s.area_defender_cursor=65;
    rejects([&]{(void)acknowledge_home_area_shot_attack(s,{0,0,{}},content());});
    auto c=content();c.contact->field_elapsed[13]=0;
    const auto ready=acknowledge_home_area_shot_attack(s,{0,0,{}},c,std::uint8_t{6}).state;
    require(ready.phase==FieldSessionPhase::shot_approach_ready && ready.area_defender_cursor==65 &&
        ready.current.clock.remaining==137,"Empty area attack invented a defense0 timing rule");
    s=post_dispatch();s.current.clock.remaining=2;s.current.field.random_first=128;
    const auto pending=acknowledge_home_area_shot_attack(s,{64,1,{}},content());
    require(pending.state.phase==FieldSessionPhase::attack_clock_added_time && pending.clock==ClockContinuation::added_time_presentation &&
        pending.state.action->menu_route==1 && pending.presentation.size()==1 && pending.presentation[0].id==67,
        "Post8 added-time handoff prematurely cleared621or847F");
    const auto resumed=resume_home_area_shot_attack_clock(pending.state).state;
    require(resumed.phase==FieldSessionPhase::shot_approach_ready && resumed.current.clock.extra_time==12 &&
        resumed.current.field.elapsed==2,"Post8 added-time acknowledgement repeated SEC9095clock");
    (void)roundtrip(resumed);rejects([&]{(void)resume_home_area_shot_attack_clock(resumed);});
}
PhaseSessionState terminal(std::uint8_t code,std::uint8_t id,std::uint8_t action) {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_terminal_result;s.area_defender_cursor=1;
    s.scheduling->selected_ids={13,id,0,0,0};s.human_defense_choices->actions[1]=action;
    s.recovery->opposing_player=id;s.area_sequence_result=code;s.current.field.elapsed=2;s.keeper_area=KeeperAreaContext{255};
    s.area_contact=AreaContactContext{1,action,0,9,57,20,36,9,130,code,false};
    auto& c=*s.special_move_context;c.prepared_strength32=std::uint16_t{57};c.move_cost43f=std::uint16_t{20};
    c.defense_subtype43e=std::uint8_t{0};c.defense_effect445=std::uint8_t{9};return s;
}
void terminal_area_results_preserve_physical_history_and_dispatch_their_actual_caller() {
    auto c=dispatch_content();c.experience->reward_factors[2]=16;c.experience->reward_factors[3]=20;
    const auto blocked=dispatch_home_area_shot(terminal(2,12,3),c).state;
    require(blocked.phase==FieldSessionPhase::ball_recovery && blocked.current.field.side==0 && blocked.current.field.ball_owner==6 &&
        blocked.experience->totals[5]==4 && blocked.current.field.selected_defenders==2 && !blocked.special_move_context->prepared_strength32,
        "Area result2 lost defender XP or invented an early recovery/empty prefix");
    const auto stolen=dispatch_home_area_shot(terminal(3,12,2),c).state;
    require(stolen.phase==FieldSessionPhase::player_control && stolen.current.field.side==11 && stolen.current.field.ball_owner==12 &&
        stolen.experience->totals[5]==4 && stolen.area_sequence_result==3 && stolen.area_defender_cursor==1,
        "Area intercept result3 lost its actual side/owner transfer");
    const auto deflected=dispatch_home_area_shot(terminal(3,12,3),c).state;
    require(deflected.phase==FieldSessionPhase::selected_defense_animation && deflected.current.field.ball_owner==6 &&
        deflected.current.field.side==0,"Non-intercept area result3 fabricated an ownership transfer");
    const auto caught=dispatch_home_area_shot(terminal(3,11,3),c).state;
    require(caught.phase==FieldSessionPhase::keeper_possession && caught.current.field.side==11 && caught.current.field.ball_owner==11 &&
        caught.experience->totals[5]==5,"Area keeper result3 lost kind3 reward or direct C633ownership");
    auto f=terminal(4,12,3);auto no_reward=c;no_reward.experience.reset();
    const auto foul=dispatch_home_area_shot(f,no_reward).state;
    require(foul.phase==FieldSessionPhase::field_restart_pending && foul.experience->totals==f.experience->totals &&
        foul.current.field.ball_owner==6 && foul.current.field.selected_defenders==2,"Area foul dispatch incorrectly awarded XP or erased its9366history");
    for(const auto& s:{blocked,stolen,deflected,caught,foul}) {
        validate_home_area_shot_continuation_state(s);(void)roundtrip(s);
    }
}
void lower_handoffs_reject_unrelated_contexts_and_incoherent_current_ball_bytes() {
    auto s=post_dispatch();s.phase=FieldSessionPhase::shot_approach_ready;s.action->menu_route=0;
    validate_home_area_shot_continuation_state(s);
    auto bad=s;bad.current.field.ball_cell=255;rejects([&]{validate_home_area_shot_continuation_state(bad);});
    bad=s;bad.area_defense.emplace();rejects([&]{validate_home_area_shot_continuation_state(bad);});
    bad=s;bad.special_move_context->prepared_strength32=std::uint16_t{0};rejects([&]{validate_home_area_shot_continuation_state(bad);});
    bad=s;bad.action->menu_route=1;rejects([&]{validate_home_area_shot_continuation_state(bad);});
    bad=s;bad.phase=FieldSessionPhase::stunned_keeper_decided;rejects([&]{validate_home_area_shot_continuation_state(bad);});
    require(!s.special_move_context->prepared_strength32 && s.current.field.ball_cell!=255,"Lower invalid-state checks mutated source knowledge");
}
void current_keeper_outlet_preserves_home_origin_and_requires_its_actual_action_bytes() {
    auto s=post_dispatch();s.phase=FieldSessionPhase::keeper_possession;s.current.field.side=11;s.current.field.ball_owner=11;
    s.recovery->opposing_player=11;s.action->action=1;s.action->auxiliary=0;s.recovery->attack_subtype=0;
    s.current.field.keepers[1].penalty_duration=s.current.field.ball_x;
    require(is_home_area_shot_continuation_state(s),"Actual prepared keeper pass lost its retained home-area origin");
    validate_home_area_shot_continuation_state(s);
    auto bad=s;bad.action->auxiliary=1;rejects([&]{validate_home_area_shot_continuation_state(bad);});
    bad=s;bad.recovery->attack_subtype=1;rejects([&]{validate_home_area_shot_continuation_state(bad);});
    bad=s;bad.current.field.ball_owner=12;rejects([&]{validate_home_area_shot_continuation_state(bad);});
    s.phase=FieldSessionPhase::keeper_outlet_pending;
    require(is_home_area_shot_continuation_state(s),"Actual592after58request was rejected as a home-area pass origin");
    validate_home_area_shot_continuation_state(s);
    require(s.current.field.selected_defenders==2 && s.human_defense_choices->actions[0]==3 && s.area_defender_cursor==2,
        "Prepared outlet validation cleared inactive physical prefix history");
}
void lower_result_handoffs_keep_their_actual_owner_and_classified_result() {
    auto caught=dispatch_home_area_shot(terminal(3,11,3),dispatch_content()).state;
    validate_home_area_shot_continuation_state(caught);
    auto bad=caught;bad.current.field.ball_owner=6;rejects([&]{validate_home_area_shot_continuation_state(bad);});
    auto special=post_dispatch();special.phase=FieldSessionPhase::keeper_outlet_entry;special.current.field.side=11;
    special.current.field.ball_owner=6;special.recovery->opposing_player=11;special.area_defender_cursor=0;
    special.area_sequence_result=1;validate_home_area_shot_continuation_state(special);
    bad=special;bad.current.field.ball_owner=11;rejects([&]{validate_home_area_shot_continuation_state(bad);});
    bad=special;bad.recovery->attack_subtype=2;rejects([&]{validate_home_area_shot_continuation_state(bad);});
    bad=special;bad.area_sequence_result=0;rejects([&]{validate_home_area_shot_continuation_state(bad);});
    auto foul=dispatch_home_area_shot(terminal(4,12,3),dispatch_content()).state;
    bad=foul;bad.area_sequence_result=0;rejects([&]{validate_home_area_shot_continuation_state(bad);});
}
void actual_area_intercept_enters_general_control_without_erasing_inactive_history() {
    const auto entry=dispatch_home_area_shot(terminal(3,12,2),dispatch_content()).state;
    const auto setup=prepare_home_area_shot_control(roundtrip(entry));const auto& s=setup.state;
    require(s.phase==FieldSessionPhase::control_ready && s.current.field.ball_owner==12 && s.current.field.side==11 &&
        !s.current.field.selected_defenders && s.scheduling->selected_ids==std::array<std::uint8_t,5>{},
        "Area intercept skipped actual E0DF control setup/physical prefix clear");
    require(s.current.field.ball_x==196 && s.current.field.ball_y==124 && s.control->decision_timer==10 &&
        s.current.clock.ball_mode==128 && s.current.clock.script_flags==128 && s.recovery->ball_variant==0,
        "Area intercept control setup lost its current carrier or original input clock");
    require(s.area_defender_cursor==1 && s.area_sequence_result==3 && s.human_defense_choices->actions==entry.human_defense_choices->actions &&
        s.human_defense_choices->subtypes==entry.human_defense_choices->subtypes && s.keeper_area->selection_counter==255 &&
        !s.special_move_context->prepared_strength32,"Area control erased physical616/612/HDC/61A or fabricated strength");
    (void)roundtrip(s);rejects([&]{(void)prepare_home_area_shot_control(s);});
}
void area_recovery_uses_real_skip_five_prefix_before_nearest_player_search() {
    auto s=dispatch_home_area_shot(terminal(2,12,3),dispatch_content()).state;
    s.human_defense_choices->actions[0]=5;s.current.field.random_first=0;s.current.field.random_second=0;
    const auto result=recover_home_area_shot_ball(s,dispatch_content());const auto& f=result.state.current.field;
    require(!result.restart && result.state.phase==FieldSessionPhase::restart_area_entry && f.ball_owner==13 && f.side==11 &&
        result.side_music_requested && result.state.recovery->attack_subtype==0,
        "Area recovery discarded real HDCaction5 and chose the nearest-player fallback");
    require(f.selected_defenders==2 && result.state.scheduling->selected_ids==s.scheduling->selected_ids &&
        result.state.area_defender_cursor==1 && result.state.area_sequence_result==2 && !result.state.ball_trajectory &&
        result.state.human_defense_choices->actions==s.human_defense_choices->actions,
        "Area recovery erased physical history or fabricated an active trajectory");
    require((f.motion[field_motion_index(13)].x&255u)==17 && (f.motion[field_motion_index(13)].y&255u)==211,
        "Recovery placement changed the chosen player's retained fractional position");
    (void)roundtrip(result.state);
}
void outside_area_recovery_preserves_old_cell_and_applies_actual_boundary_cleanup_only() {
    auto s=dispatch_home_area_shot(terminal(2,12,3),dispatch_content()).state;
    s.current.field.ball_x=200;s.current.field.ball_cell=field_cell_at(200,s.current.field.ball_y);
    s.current.field.random_first=0;s.current.field.random_second=1;
    s.current.field.keepers[0]={7,9,11,13};s.current.field.keepers[1]={17,19,21,23};
    for(auto& p:s.current.field.motion)p.status=5;
    const auto result=recover_home_area_shot_ball(s,ShotContent{});const auto& f=result.state.current.field;
    require(result.restart==BoundaryRestartKind::corner && result.state.phase==FieldSessionPhase::boundary_restart &&
        f.ball_x==208 && f.ball_cell==s.current.field.ball_cell && f.ball_owner==6 && f.side==0,
        "Outside recovery invented a cell/owner update before actual8CA4");
    for(const auto& p:f.motion)require(!p.status,"Boundary recovery missed CF4F field-status cleanup");
    require(!f.keepers[0].stun && !f.keepers[0].penalty && !f.keepers[1].stun && !f.keepers[1].penalty &&
        f.keepers[0].timer==7 && f.keepers[0].penalty_duration==9 && f.keepers[1].timer==17 && f.keepers[1].penalty_duration==19,
        "Outside recovery cleared unrelated keeper fields or retained physical+7/+10");
    (void)roundtrip(result.state);
}
void presentation_effect_uses_owning_byte_range_and_signed_word_clamp() {
    require(!apply_home_area_shot_presentation_effect(400,132,61).hit &&
        apply_home_area_shot_presentation_effect(400,132,62).stamina==336,
        "Presentation F3 effect lost its masked range or actual hit boundary");
    for(unsigned random=0;random<256;++random)for(unsigned effect=128;effect<132;++effect)
        require(!apply_home_area_shot_presentation_effect(400,static_cast<std::uint8_t>(effect),static_cast<std::uint8_t>(random)).hit,
            "An effect with no possible F3 hit charged stamina");
    for(const auto& pair:std::array<std::array<std::uint16_t,2>,6>{{{63,0},{64,0},{65,1},{400,336},{32768,32704},{65535,0}}}) {
        const auto result=apply_home_area_shot_presentation_effect(pair[0],132,62);
        require(result.hit && result.stamina==pair[1],"F3 debit replaced original signed16 clamp with host saturation");
    }
}
PhaseSessionState pending_effect(std::uint8_t result_code) {
    auto s=terminal(result_code,12,3);s.phase=FieldSessionPhase::keeper_area_contact_clock_done;
    s.current.field.roster[6].stamina=400;s.current.field.roster[12].stamina=400;
    s.action->move_effect=132;return s;
}
void contact_effect_requires_explicit_call_samples_and_charges_only_the_actual_target() {
    auto s=pending_effect(1);rejects([&]{(void)acknowledge_home_area_shot_contact(s,{0,0,{} });});
    HomeAreaShotPresentation observed{0,0,{}};observed.result_effect_random_first=std::array<std::uint8_t,2>{62,61};
    const auto result=acknowledge_home_area_shot_contact(s,observed).state;
    require(result.current.field.roster[12].stamina==336 && result.current.field.roster[6].stamina==400 &&
        result.action->power==s.action->power && result.current.clock.remaining==s.current.clock.remaining,
        "Result presentation effect charged preparation cost or the wrong target/clock");
    s.action->move_effect=138;observed.result_effect_random_first=std::array<std::uint8_t,2>{128,128};
    require(acknowledge_home_area_shot_contact(s,observed).state.current.field.roster[12].stamina==272,
        "Actual5/6then7 F3 calls were collapsed into one effect");
    s=pending_effect(2);s.area_contact->effect=200;s.special_move_context->defense_effect445=std::uint8_t{200};
    observed.result_effect_random_first=std::array<std::uint8_t,2>{32,255};
    const auto lost=acknowledge_home_area_shot_contact(s,observed).state;
    require(lost.current.field.roster[6].stamina==272 && lost.current.field.roster[12].stamina==400,
        "Losing presentation did not use actual445 effect and441 target");
    require(s.current.field.roster[6].stamina==400,"Effect acknowledgement mutated its input");(void)roundtrip(lost);
}
void c606_motion_is_an_explicit_observation_and_not_an_invented_numeric_side_effect() {
    auto s=state();s.phase=FieldSessionPhase::keeper_area_prefix_clock_done;s.area_defender_cursor=2;
    s.area_sequence_result=1;s.current.field.elapsed=2;s.control->motion_requested=16;
    require(dispatch_home_area_shot(s,dispatch_content()).state.control->motion_requested==16,
        "Pure numeric C606 invented the scheduler postcondition");
    require(dispatch_home_area_shot(s,dispatch_content(),std::uint8_t{0}).state.control->motion_requested==0,
        "C606 lost its explicit observed scheduler motion");
}
CaptureClearanceContent clearance_content() {
    CaptureClearanceContent c{};for(auto& pair:c.destinations)pair={70,110};c.distance_adjustment=4;return c;
}
void deflection_placement_flips_side_but_preserves_actual_old_owner_and_prefix() {
    const auto old=dispatch_home_area_shot(terminal(3,12,3),dispatch_content()).state;
    const auto placed=prepare_home_area_shot_deflection(old,clearance_content());const auto& s=placed.state;
    require(s.phase==FieldSessionPhase::capture_clearance_flight && s.current.field.side==11 && s.current.field.ball_owner==6 &&
        s.current.field.ball_x==185 && s.current.field.ball_y==110 && s.current.field.ball_cell==field_cell_at(185,110) &&
        s.clearance_flight->distance_adjustment==4 && placed.request_side_music && placed.requested_task==2,
        "C630 deflection lost owning E688 placement/side toggle or requested task");
    require(s.current.field.selected_defenders==2 && s.area_defender_cursor==1 && s.area_sequence_result==3 &&
        s.human_defense_choices->actions==old.human_defense_choices->actions && !s.shot_flight && !s.ball_trajectory,
        "Deflection placement erased the physical prefix or fabricated E73E flight");(void)roundtrip(s);
}
void deflection_race_winner_positions_before_area_gate_and_defers_actual_script() {
    auto placed=prepare_home_area_shot_deflection(dispatch_home_area_shot(terminal(3,12,3),dispatch_content()).state,clearance_content()).state;
    auto& p=placed.current.field.motion[field_motion_index(13)];p.x=static_cast<std::uint16_t>((185u<<8)|17u);p.y=static_cast<std::uint16_t>((110u<<8)|211u);
    auto c=dispatch_content();c.pass_race=std::make_shared<ClearanceRaceContent>();
    const auto winner=resolve_home_area_shot_deflection_race(placed,c);
    require(winner.state.phase==FieldSessionPhase::restart_area_entry && winner.winner==13 && winner.rounds==1 &&
        winner.state.current.field.side==11 && winner.state.current.field.ball_owner==13 && winner.pending_script==28 &&
        !winner.request_side_music && winner.state.clearance_race->remaining==4,
        "Deflection race missed active-side-first order or played28before actual801E area gate");
    require(winner.state.current.clock.remaining==placed.current.clock.remaining &&
        winner.state.current.field.selected_defenders==2 && winner.state.recovery->attack_subtype==3,
        "Deflection race invented clock/subtype/prefix writes");(void)roundtrip(winner.state);
}
void deflection_timeout_ack_then_recovery_never_repeats_jitter_or_caps_distance_zero() {
    auto placed=prepare_home_area_shot_deflection(dispatch_home_area_shot(terminal(3,12,3),dispatch_content()).state,clearance_content()).state;
    auto c=dispatch_content();c.pass_race=std::make_shared<ClearanceRaceContent>();
    const auto timed=resolve_home_area_shot_deflection_race(placed,c);
    require(timed.state.phase==FieldSessionPhase::clearance_race_timeout && !timed.winner && timed.rounds==4 &&
        !timed.state.clearance_race->remaining && timed.pending_script==52,"Deflection race lost its actual countdown timeout");
    const auto ack=acknowledge_home_area_shot_deflection_timeout(timed.state,{64,3,std::uint8_t{1}}).state;
    require(ack.phase==FieldSessionPhase::clearance_recovery_ready && ack.current.field.elapsed==1,
        "Timeout52 acknowledgement performed stationary recovery too early");
    const auto recovered=recover_home_area_shot_ball(ack,c).state;
    require(recovered.phase==FieldSessionPhase::restart_area_entry && recovered.current.field.ball_x==185 && recovered.current.field.ball_y==110 &&
        !recovered.clearance_race && recovered.current.field.selected_defenders==2,
        "Deflection timeout recovery jittered twice or erased physical prefix");(void)roundtrip(recovered);
    placed.clearance_flight->distance_adjustment=0;
    require(resolve_home_area_shot_deflection_race(placed,c).rounds==256,"Zero deflection distance was silently capped instead of byte-wrapping");
}
void fresh_area_and_no_area_presentation_handoffs_keep_old_contacts_inactive() {
    auto base=dispatch_home_area_shot(terminal(2,12,3),dispatch_content()).state;
    base.human_defense_choices->actions[0]=5;base.current.field.random_first=0;base.current.field.random_second=0;
    auto area=recover_home_area_shot_ball(base,dispatch_content()).state;
    area.phase=FieldSessionPhase::keeper_area_prepared;area.current.field.selected_defenders=0;
    area.scheduling->selected_ids.fill(0);area.current.field.ball_cell=field_cell_at(area.current.field.ball_x,area.current.field.ball_y);
    area.action->menu_route=2;
    require(is_home_area_shot_continuation_state(area),"Fresh65 area setup lost its truthful retained home-origin role");
    validate_home_area_shot_continuation_state(area);(void)roundtrip(area);
    require(area.area_contact && area.area_contact->cursor==1 && area.human_defense_choices->actions[0]==5,
        "Fresh area validation treated old contact/HDC history as a new active choice");
    auto bad=area;bad.action->menu_route=1;rejects([&]{validate_home_area_shot_continuation_state(bad);});
    base.current.field.ball_x=180;base.current.field.ball_cell=field_cell_at(180,base.current.field.ball_y);
    base.current.field.random_second=129;
    auto plain=recover_home_area_shot_ball(base,dispatch_content()).state;
    require(!in_field_goal_area(plain.current.field.ball_x,plain.current.field.ball_y),"Synthetic no-area handoff accidentally stayed in the area");
    plain.phase=FieldSessionPhase::restart_possession_pending;
    validate_home_area_shot_continuation_state(plain);(void)roundtrip(plain);
    require(home_area_shot_needs_acknowledgement(plain),"Actual551 lost the pending44/28/62 acknowledgement");
    plain.phase=FieldSessionPhase::restart_control_entry;validate_home_area_shot_continuation_state(plain);(void)roundtrip(plain);
    require(!home_area_shot_needs_acknowledgement(plain),"Actual552 acknowledged the same possession script twice");
    require(prepare_home_area_shot_control(plain).state.phase==FieldSessionPhase::control_ready,
        "Actual552 possession acknowledgement could not enter the shared C60F control operation");
}
void fresh_area_keeps_the_saved_cell_after_recovery_moved_the_ball() {
    auto base=dispatch_home_area_shot(terminal(2,12,3),dispatch_content()).state;
    base.human_defense_choices->actions[0]=5;base.current.field.random_first=0;base.current.field.random_second=0;
    auto area=recover_home_area_shot_ball(base,dispatch_content()).state;
    area.phase=FieldSessionPhase::keeper_area_prepared;area.current.field.selected_defenders=0;
    area.scheduling->selected_ids.fill(0);area.action->menu_route=2;
    const auto actual_cell=field_cell_at(area.current.field.ball_x,area.current.field.ball_y);
    const auto saved_cell=static_cast<std::uint8_t>((unsigned(actual_cell)+1u)%240u);
    area.current.field.ball_cell=saved_cell;
    validate_home_area_shot_continuation_state(area);
    const auto restored=roundtrip(area);
    require(restored.current.field.ball_cell==saved_cell && restored.current.field.ball_cell!=actual_cell &&
        restored.current.field.ball_x==area.current.field.ball_x && restored.current.field.ball_y==area.current.field.ball_y &&
        restored.human_defense_choices->actions==area.human_defense_choices->actions &&
        restored.human_defense_choices->subtypes==area.human_defense_choices->subtypes,
        "Fresh area setup recomputed the preserved cell or erased inactive defender history");
    auto invalid=area;invalid.current.field.ball_cell=240;
    rejects([&]{validate_home_area_shot_continuation_state(invalid);});
    invalid=area;invalid.action->menu_route=1;
    rejects([&]{validate_home_area_shot_continuation_state(invalid);});
}
void owned_terminal_operations_expose_acknowledgement_and_random_dependencies() {
    const auto deflected=dispatch_home_area_shot(terminal(3,12,3),dispatch_content()).state;
    require(home_area_shot_needs_acknowledgement(deflected) && home_area_shot_consumes_random(deflected),
        "C630 task2 lost its actual callback/RNG boundary");
    auto c=dispatch_content();c.pass_race=std::make_shared<ClearanceRaceContent>();
    const auto timed=resolve_home_area_shot_deflection_race(prepare_home_area_shot_deflection(deflected,clearance_content()).state,c).state;
    require(home_area_shot_needs_acknowledgement(timed),"Deflection timeout omitted its actual52 acknowledgement");
    const auto ready=acknowledge_home_area_shot_deflection_timeout(timed,{0,0,{}}).state;
    require(home_area_shot_consumes_random(ready) && !home_area_shot_needs_acknowledgement(ready),
        "Stationary8BE5 recovery omitted current RNG or repeated52");
    const auto blocked=dispatch_home_area_shot(terminal(2,12,3),dispatch_content()).state;
    require(home_area_shot_consumes_random(blocked),"Result2 8BDF jitter omitted current E2/E3");
    const auto gate=recover_home_area_shot_ball(ready,c).state;
    require(home_area_shot_consumes_random(gate),"Actual556 area selection omitted its current random input");
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]={
        {"role",owning_home_role_admits_keeper_first_and_full_five_slot_storage},
        {"prepare",preparation_spends_once_and_keeps_actual_retained_defense_choices},
        {"result_one",initial_area_result_one_preserves_power_and_xp_before_its_owned_clock},
        {"keeper_counter",keeper_action_three_increments_617_only_at_post_presentation_advance},
        {"area_ai",area_context_two_keeps_its_own_defensive_mapping_and_first_intercept},
        {"keeper_ai",area_keeper_skip_four_and_scalar_namespace_do_not_use_the_ordinary_guard},
        {"inactive_ai",area_ai_does_not_validate_inactive_output_choices_before_its_actual_writes},
        {"area_profile",area_context_two_requires_its_distinct_plus_nine_profile_mapping},
        {"prefix",prefix_batch_preserves_unowned_cursor_until_observed_completion},
        {"field_compare",field_area_comparison_keeps_canonical_choices_and_never_debits_defender},
        {"keeper_compare",initial_keeper_comparison_uses64ratio_without_normal_keeper_state_bonus},
        {"skip",skipped_area_choice_preserves_stat_aliases_but_clears_prior_result},
        {"contact_ack",added_time_ack_and_result_ack_do_not_repeat_clock_or_reward},
        {"prefix_clock",prefix_clock_runs_once_after_all_contacts_and_empty_prefix_retains616},
        {"contact_aliases",represented_contact_aliases_must_match_the_actual_prepared_comparison},
        {"phase_contracts",home_area_phase_contracts_keep_acknowledgements_and_random_observations_explicit},
        {"dispatch",completed_area_dispatch_moves_then_awards_once_before_actual_script_eight},
        {"empty_dispatch",empty_area_dispatch_preserves_stale_cursor_and_does_not_award_attacker_xp},
        {"attack_ack",script_eight_ack_applies_contact_clock_before_real_shot_approach_handoff},
        {"direct_stunned",participating_keeper_goes_directly_to_stunned_entry_without_shot_flight},
        {"attack_clock",empty_attack_ack_requires_actual_retained_defense_action_and_added_time_resumes_once},
        {"terminal_dispatch",terminal_area_results_preserve_physical_history_and_dispatch_their_actual_caller},
        {"lower_guards",lower_handoffs_reject_unrelated_contexts_and_incoherent_current_ball_bytes},
        {"prepared_outlet",current_keeper_outlet_preserves_home_origin_and_requires_its_actual_action_bytes},
        {"result_guards",lower_result_handoffs_keep_their_actual_owner_and_classified_result},
        {"control",actual_area_intercept_enters_general_control_without_erasing_inactive_history},
        {"recovery_prefix",area_recovery_uses_real_skip_five_prefix_before_nearest_player_search},
        {"recovery_outside",outside_area_recovery_preserves_old_cell_and_applies_actual_boundary_cleanup_only},
        {"effect_math",presentation_effect_uses_owning_byte_range_and_signed_word_clamp},
        {"effect_ack",contact_effect_requires_explicit_call_samples_and_charges_only_the_actual_target},
        {"c606_motion",c606_motion_is_an_explicit_observation_and_not_an_invented_numeric_side_effect},
        {"deflection",deflection_placement_flips_side_but_preserves_actual_old_owner_and_prefix},
        {"deflection_winner",deflection_race_winner_positions_before_area_gate_and_defers_actual_script},
        {"deflection_timeout",deflection_timeout_ack_then_recovery_never_repeats_jitter_or_caps_distance_zero},
        {"gate_roles",fresh_area_and_no_area_presentation_handoffs_keep_old_contacts_inactive},
        {"area_retained_cell",fresh_area_keeps_the_saved_cell_after_recovery_moved_the_ball},
        {"tail_dependencies",owned_terminal_operations_expose_acknowledgement_and_random_dependencies}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
