#include "captain/home_area_shot_session.hpp"
#include "captain/classic_area_menu_session.hpp"
#include "captain/recovery_session.hpp"
#include "captain/keeper_outcome_session.hpp"
#include "captain/match_client.hpp"
#include "captain/match_runtime.hpp"
#include "captain/defender_selection.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/match_save.hpp"
#include "captain/area_shot_terminal.hpp"
#include "captain/area_shot_continuation.hpp"
#include "captain/ball_velocity.hpp"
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
    c.home_area_defense_profile_rows=std::vector<std::uint8_t>(120,0);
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
    auto old=dispatch_home_area_shot(terminal(3,12,3),dispatch_content()).state;
    old.lifecycle=ClassicMatchLifecycleContext{};old.lifecycle->period27=std::uint8_t{0};
    old.lifecycle->opening44f=std::uint8_t{0};old.lifecycle->opponent2b=std::uint8_t{3};
    old.physical_ball_distance62b=std::uint8_t{77};
    const auto placed=prepare_home_area_shot_deflection(old,clearance_content());const auto& s=placed.state;
    require(s.phase==FieldSessionPhase::capture_clearance_flight && s.current.field.side==11 && s.current.field.ball_owner==6 &&
        s.current.field.ball_x==185 && s.current.field.ball_y==110 && s.current.field.ball_cell==field_cell_at(185,110) &&
        s.clearance_flight->distance_adjustment==4 && s.physical_ball_distance62b==std::uint8_t{4} &&
        old.physical_ball_distance62b==std::uint8_t{77} && placed.request_side_music && placed.requested_task==2,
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
PhaseSessionState pass_state(std::uint8_t variant=1) {
    auto s=state();s.action->action=1;s.recovery->attack_subtype=0;s.recovery->ball_variant=variant;
    s.current.field.roster[6]={1,0,120};s.current.field.random_first=0;s.current.field.random_second=214;
    s.area_ai_target=PhaseSessionState::AreaAiTarget{255,207,0};s.keeper_area=KeeperAreaContext{255};
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};return s;
}
ShotContent pass_content() {
    auto c=comparison_content();
    // No usable shot row exists. A shot0 surrogate cannot prepare this pass.
    c.attack.moves[0].clear();c.attack.moves[1]={{11,0,20,0}};
    c.attack.skill_selectors[1]={2,3,4};c.field_players.skills[0][2]=5;
    c.field_players.skills[0][3]=7;c.field_players.skills[0][4]=9;
    c.attack.strength_curve.fill(1);c.attack.strength_curve[7]=35;c.attack.strength_curve[9]=45;
    // Genuine action1's grouped comparison has its own owning row. A false
    // action0 comparison requests missing indices, rather than matching it.
    c.field_comparison.attack_groups[0]=1;c.field_comparison.attack_groups[1]=0;
    c.area_prefix_elapsed=std::array<std::uint8_t,7>{9,1,3,4,5,6,7};
    c.field_encounter_flow=FieldEncounterFlowContent{};
    c.field_encounter_flow->empty_elapsed={7,0,8,9};return c;
}
void home_pass_role_keeps_the_already_confirmed_target_without_a_shot_surrogate() {
    auto s=pass_state();require(is_home_area_shot_session_state(s),"Owning home area action1 prefix is unrepresented");
    validate_home_area_shot_session_state(s);
    auto c=choice_content(0);c.attack.moves[0].clear();
    const auto chosen=choose_home_area_shot_defense_choice(s,12,c);
    require(chosen.action==5 && chosen.raw_subtype==0 && s.action->action==1 &&
        s.area_ai_target->recipient==255 && s.area_ai_target->cell==207,
        "Home pass defensive chooser spoofed shot0 or repeated D7E8 target selection");
    auto missing=s;missing.area_ai_target.reset();rejects([&]{validate_home_area_shot_session_state(missing);});
    auto bad=s;bad.area_ai_target->cell=240;rejects([&]{validate_home_area_shot_session_state(bad);});
    (void)roundtrip(s);
}
void home_pass_preparation_uses_action1_and_current_variant_and_debits_only_once() {
    auto s=pass_state();const auto prepared=prepare_home_area_shot_attack(s,pass_content()).state;
    require(prepared.current.field.roster[6].stamina==100 && prepared.action->power==49 &&
        prepared.action->action==1 && prepared.recovery->attack_subtype==128 &&
        prepared.special_move_context->move_cost43f==20 && prepared.special_move_context->prepared_strength32==35 &&
        prepared.action->move_effect==11 && !prepared.action->move_flags && prepared.area_ai_target->cell==207,
        "Home pass preparation used shot0, normalized its situation or repeated energy");
    require(s.current.field.roster[6].stamina==120 && s.action->power==91,
        "Pass preparation mutated the target's pre-energy source");
    auto high=pass_state(2);const auto second=prepare_home_area_shot_attack(high,pass_content()).state;
    require(second.current.field.roster[6].stamina==100 && second.action->power==63 &&
        second.special_move_context->prepared_strength32==45 && second.recovery->ball_variant==2,
        "Pass selector6 did not use its actual physical overhead situation");
    s.current.field.random_first=134;const auto ordinary=prepare_home_area_shot_attack(s,pass_content()).state;
    require(ordinary.action->power==23 && !ordinary.recovery->attack_subtype,
        "Pass random power/critical subtype did not follow its actual shared arithmetic");
    (void)roundtrip(prepared);(void)roundtrip(second);
    rejects([&]{(void)prepare_home_area_shot_attack(prepared,pass_content());});
}
void home_pass_field_and_keeper_comparison_use_action1_groups_without_defender_debit() {
    for(const std::uint8_t slot:{std::uint8_t{0},std::uint8_t{1}}) {
        auto s=pass_state();s.phase=FieldSessionPhase::keeper_area_defenders_announced;s.area_defender_cursor=slot;
        s.current.field.random_first=128;s.current.field.random_second=128;s.action->power=64;
        const auto id=s.scheduling->selected_ids[slot];const auto old=s.current.field.roster[id].stamina;
        const auto compared=compare_home_area_shot_defender(s,pass_content()).state;
        require(compared.area_sequence_result==1 && compared.area_contact->score==64 && compared.area_contact->strength==64 &&
            compared.action->action==1 && compared.action->power==64 && compared.current.field.roster[id].stamina==old &&
            compared.area_ai_target->recipient==255 && compared.area_ai_target->cell==207,
            "Area pass compared as shot0, charged defender energy or changed its retained target");
        require(compared.area_contact->cost==(slot?300:611) &&
            compared.special_move_context->move_cost43f==compared.area_contact->cost,
            "Home pass field/GK selector did not own the actual scratch cost");(void)roundtrip(compared);
    }
}
void home_pass_result1_keeps_power_and_xp_and_counts_keeper_only_after_presentations() {
    auto s=pass_state();s.phase=FieldSessionPhase::keeper_area_defenders_announced;s.area_defender_cursor=0;
    s.current.field.random_first=128;s.current.field.random_second=128;s.action->power=64;
    const auto compared=compare_home_area_shot_defender(s,pass_content()).state;
    const auto xp=compared.experience->totals;const auto stamina=compared.current.field.roster[11].stamina;
    const auto clocked=advance_home_area_shot_contact_clock(compared,pass_content());
    require(clocked.state.action->power==64 && clocked.state.experience->totals==xp &&
        !clocked.state.control->last_carrier_cell && clocked.state.current.field.roster[11].stamina==stamina &&
        clocked.presentation.size()==2 && clocked.presentation[0].id==6 && clocked.presentation[1].id==7,
        "Initial pass result1 applied shot loss/XP or counted GK before its6/7 presentation pair");
    const auto ack=acknowledge_home_area_shot_contact(clocked.state,{0,0,{}}).state;
    const auto next=advance_home_area_shot_defender(ack).state;
    require(next.control->last_carrier_cell==1 && next.area_defender_cursor==1 && next.action->power==64 &&
        next.experience->totals==xp && next.current.field.roster[11].stamina==stamina,
        "Pass GK3 participation changed power/XP/stamina instead of its owning617 increment");(void)roundtrip(next);
}
void home_pass_prefix_clock_uses_action1_full_and_empty_table_entries() {
    auto full=pass_state();full.phase=FieldSessionPhase::keeper_area_prefix_done;full.area_defender_cursor=2;
    full.area_sequence_result=1;full.action->power=49;const auto c=pass_content();
    const auto elapsed=advance_home_area_shot_prefix_clock(full,c).state;
    require(elapsed.current.clock.remaining==136 && elapsed.current.field.elapsed==1 && elapsed.action->power==49,
        "Nonempty pass prefix did not use its own908E[action1] timing");
    auto empty=full;empty.current.field.selected_defenders=0;empty.scheduling->selected_ids.fill(0);
    empty.area_defender_cursor=65;empty.area_sequence_result=0;
    const auto zero=advance_home_area_shot_prefix_clock(empty,c).state;
    require(zero.current.clock.remaining==137 && !zero.current.field.elapsed && zero.area_defender_cursor==65 &&
        zero.action->power==49 && zero.area_ai_target->cell==207,
        "Empty pass used the shot's one-tick constant instead of actual9109[action1] zero");
    auto absent=c;absent.field_encounter_flow.reset();
    rejects([&]{(void)advance_home_area_shot_prefix_clock(empty,absent);});
    (void)roundtrip(elapsed);(void)roundtrip(zero);
}
PhaseSessionState pass_after_dispatch() {
    auto s=pass_state();s.phase=FieldSessionPhase::keeper_area_attack_continuation;
    s.current.field.roster[6].stamina=100;s.action->power=49;s.area_defender_cursor=2;s.area_sequence_result=1;
    s.recovery->opposing_player=12;s.special_move_context->prepared_strength32.reset();return s;
}
void home_pass_script8_dispatches_c612_with_target_even_when_keeper_participated() {
    for(const std::uint8_t participation:{std::uint8_t{0},std::uint8_t{1}}) {
        auto s=pass_after_dispatch();s.control->last_carrier_cell=participation;
        const auto ready=acknowledge_home_area_shot_attack(s,{64,0,std::uint8_t{1}},pass_content()).state;
        require(ready.phase==FieldSessionPhase::ordinary_pass_flight_target && ready.action->action==1 && ready.action->menu_route==1 &&
            ready.area_ai_target && ready.area_ai_target->recipient==255 && ready.area_ai_target->cell==207 &&
            ready.keeper_area && ready.keeper_area->selection_counter==255 && ready.current.field.selected_defenders==2 &&
            ready.area_defender_cursor==2 && ready.recovery->opposing_player==12 &&
            !ready.area_contact && !ready.special_move_context->prepared_strength32 &&
            !ready.shot_flight && !ready.ball_trajectory && ready.action->power==49 && ready.current.field.roster[6].stamina==100,
            "Actual43B1 dispatch entered shot approach/stunned resolver or lost C612's prior D7E8 target");
        require(ready.current.field.keepers[1].stun==(participation?6:0) && ready.current.clock.remaining==135 &&
            ready.current.field.elapsed==2,"Pass script8 skipped SEC9095 or847F's participation-dependent stun");
        require(is_home_area_shot_continuation_state(ready),"Saved home pass C612 continuation is unrepresented");
        validate_home_area_shot_continuation_state(ready);(void)roundtrip(ready);
    }
}
void home_pass_e73e_uses_confirmed_target_and_explicit_position_without_second_energy() {
    auto s=pass_after_dispatch();s.phase=FieldSessionPhase::ordinary_pass_flight_target;
    s.area_ai_target->cell=s.current.field.ball_cell;s.control->last_carrier_cell=1;
    const auto hdc=*s.human_defense_choices;const auto ids=s.scheduling->selected_ids;
    const auto out=begin_home_area_pass_flight(s,{17,211,0x1234,0x5678},3,MovementGeometryContent{},BallVelocityContent{});
    require(out.phase==FieldSessionPhase::ordinary_pass_flight_arrival && out.shot_flight && out.shot_flight->counter==255 &&
        out.shot_flight->distance==3 && out.shot_flight->destination==s.current.field.ball_cell && !out.keeper_area &&
        out.ball_trajectory && out.ball_trajectory->x==static_cast<std::uint16_t>((unsigned(s.current.field.ball_x)<<8)|17u) &&
        out.ball_trajectory->y==static_cast<std::uint16_t>((unsigned(s.current.field.ball_y)<<8)|211u) &&
        out.ball_trajectory->vx==0x1234 && out.ball_trajectory->vy==0x5678 && out.ball_trajectory->flags==1 &&
        out.saved_ball_flight_flag==1 && !out.current.field.selected_defenders && out.scheduling->selected_ids==ids &&
        out.human_defense_choices && out.human_defense_choices->actions==hdc.actions && out.human_defense_choices->subtypes==hdc.subtypes &&
        out.current.field.roster[6].stamina==100 && out.action->power==49 && out.action->action==1,
        "Home pass E73E lost physical history/position, invented shot setup or repeated numeric energy");
    (void)roundtrip(out);
}
PhaseSessionState pass_terminal(std::uint8_t code,std::uint8_t defender,std::uint8_t defense) {
    auto s=terminal(code,defender,defense);s.action->action=1;s.recovery->attack_subtype=128;
    s.area_ai_target=PhaseSessionState::AreaAiTarget{255,207,0};s.lifecycle=ClassicMatchLifecycleContext{};
    s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    validate_home_area_shot_session_state(s);return s;
}
void home_pass_terminal_routes_keep_the_real_contact_instead_of_becoming_a_flight_target() {
    struct Case {std::uint8_t code,id,defense;FieldSessionPhase phase;std::uint8_t side,owner;};
    const Case cases[]{
        {2,11,3,FieldSessionPhase::ball_recovery,0,6},
        {2,12,3,FieldSessionPhase::ball_recovery,0,6},
        {3,11,3,FieldSessionPhase::keeper_possession,11,11},
        {3,12,2,FieldSessionPhase::player_control,11,12},
        {3,12,3,FieldSessionPhase::selected_defense_animation,0,6},
        {4,11,3,FieldSessionPhase::field_restart_pending,0,6},
        {4,12,3,FieldSessionPhase::field_restart_pending,0,6}};
    for(const auto& test:cases) {
        const auto s=roundtrip(pass_terminal(test.code,test.id,test.defense));
        const auto out=dispatch_home_area_shot(s,dispatch_content(),std::uint8_t{0}).state;
        require(out.phase==test.phase && out.current.field.side==test.side && out.current.field.ball_owner==test.owner &&
            out.action->action==1 && out.action->menu_route==1 && out.recovery->attack_subtype==128 &&
            out.area_sequence_result==test.code && out.area_contact && out.area_contact->result==test.code &&
            out.area_contact->defense_action==test.defense && out.recovery->opposing_player==test.id &&
            out.area_defender_cursor==1 && out.current.field.selected_defenders==2 &&
            out.scheduling->selected_ids==s.scheduling->selected_ids &&
            out.human_defense_choices->actions==s.human_defense_choices->actions &&
            out.human_defense_choices->subtypes==s.human_defense_choices->subtypes &&
            out.current.field.ball_x==196 && out.current.field.ball_y==124 && !out.special_move_context->prepared_strength32 &&
            !out.ball_trajectory && !out.shot_flight && s.current.field.ball_owner==6 && !s.current.field.side,
            "Home pass terminal dispatch used the nonterminalC612/outlet shape, fabricated flight, or lost physical history");
        validate_home_area_shot_continuation_state(out);(void)roundtrip(out);
    }
}
void home_pass_keeper_catch_is_valid_before_ddfd_without_an_invented_keeper_position() {
    const auto source=pass_terminal(3,11,3);const auto caught=dispatch_home_area_shot(source,dispatch_content()).state;
    require(caught.phase==FieldSessionPhase::keeper_possession && caught.current.field.ball_owner==11 &&
        caught.current.field.side==11 && caught.recovery->attack_subtype==128 && !caught.boundary_restart &&
        caught.current.field.ball_x!=caught.current.field.keepers[1].penalty_duration &&
        caught.current.field.ball_x==source.current.field.ball_x && caught.current.field.ball_y==source.current.field.ball_y &&
        caught.area_contact->result==3 && caught.keeper_area->selection_counter==255,
        "Initial pass catch was normalized into a prepared DDFD outlet or guessed a keeper Y");
    validate_home_area_shot_continuation_state(caught);(void)roundtrip(caught);
    auto bad=caught;bad.area_contact->result=2;
    rejects([&]{validate_home_area_shot_continuation_state(bad);});
    bad=caught;bad.current.field.ball_owner=12;rejects([&]{validate_home_area_shot_continuation_state(bad);});
    bad=caught;bad.recovery->opposing_player=12;rejects([&]{validate_home_area_shot_continuation_state(bad);});
}
void retired_keeper_outcome_ball_recovery_uses_neutral_tick_and_continues() {
    auto shot_content=dispatch_content();
    shot_content.experience=ExperienceContent{};shot_content.experience->player_mappings[4]=2;
    shot_content.experience->reward_factors.fill(8);shot_content.experience->stage_bases[0]=64;
    shot_content.punch_intervals={2,4,6,8};
    shot_content.ai_keeper_choice=std::make_shared<AiKeeperContent>();
    shot_content.field_encounter_comparison=FieldEncounterComparisonContent{};
    shot_content.field_encounter_flow=FieldEncounterFlowContent{};
    MatchContent match{};match.data=shot_content;

    auto make_decision=[&](std::uint8_t x,std::uint8_t y,std::uint8_t e2,std::uint8_t e3){
        MatchRuntimeState m{};m.mode=MatchTimingMode::provisional_demo;m.demo_rng=0x13572468u;
        m.retained_defense_action=std::uint8_t{1};
        m.ball_fraction=MatchBallFraction{17,211};
        auto& s=m.session;s=state();
        s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
        s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
        s.special_move_context->story_stage2b=std::uint8_t{3};
        s.special_move_context->prepared_strength32.reset();
        s.phase=FieldSessionPhase::keeper_decided;
        s.action->menu_route=0;s.action->power=5;
        s.recovery->opposing_player=11;s.recovery->attack_subtype=0;
        s.current.field.ball_x=x;s.current.field.ball_y=y;s.current.field.ball_cell=field_cell_at(x,y);
        s.current.field.random_first=e2;s.current.field.random_second=e3;
        s.current.field.selected_defenders=1;s.scheduling->selected_ids={11,0,0,0,0};
        s.area_defender_cursor=0;s.area_sequence_result=255;
        s.shot_flight=ShotFlightContext{10,s.current.field.ball_cell,255,false};
        s.ball_trajectory=BallTrajectoryContext{
            static_cast<std::uint16_t>((unsigned(x)<<8u)|17u),
            static_cast<std::uint16_t>((unsigned(y)<<8u)|211u),0,0,s.recovery->x_jitter_control,0};
        s.keeper_decision=KeeperDecisionContext{0,2,1,0,0};
        for(auto& actor:s.current.field.motion){actor.x=static_cast<std::uint16_t>((unsigned(x)<<8u)|17u);actor.y=static_cast<std::uint16_t>((unsigned(y)<<8u)|211u);}
        validate_phase_session(s);return m;
    };

    const auto match_roundtrip=[&](const MatchRuntimeState& m){
        MatchContentIdentity id{};id[0]=1;
        std::ostringstream out(std::ios::binary);write_match_save(out,m,id);
        std::istringstream in(out.str(),std::ios::binary);auto loaded=load_match_save(in,id);
        std::ostringstream again(std::ios::binary);write_match_save(again,loaded,id);
        require(out.str()==again.str(),"Retired keeper outcome match roundtrip changed bytes");
        return out.str();
    };

    // Goal-area rebound: keeper_decided -> ball_recovery (retired keeper_area) -> recovered_owner -> keeper_area_prepared.
    auto area_state=make_decision(204,132,73,225);
    const auto decided_ack=client_input(area_state,0,0,true);
    require(decided_ack.kind==MatchInputKind::presentation_complete,"Keeper decided must acknowledge");
    const auto rebound=step_match(area_state,decided_ack,match);
    require(!rebound.unsupported && rebound.state.session.phase==FieldSessionPhase::ball_recovery &&
        !rebound.state.session.keeper_area && is_session_keeper_outcome_handoff(rebound.state.session) &&
        !is_home_area_shot_continuation_state(rebound.state.session),
        "Retired keeper outcome rebound lost its ball_recovery handoff");
    const auto rebound_bytes=match_roundtrip(rebound.state);
    const auto bad_rebound=step_match(rebound.state,{MatchInputKind::presentation_complete,rebound.state.last_sequence+1,0,0},match);
    require(bad_rebound.unsupported && match_roundtrip(bad_rebound.state)==rebound_bytes,
        "Ball recovery handoff accepted presentation_complete or mutated on rejection");
    const auto rebound_tick=client_input(rebound.state,1,1,true);
    require(rebound_tick.kind==MatchInputKind::tick && !rebound_tick.held && !rebound_tick.pressed,
        "Retired keeper outcome ball_recovery did not emit a neutral tick");
    const auto recovered=step_match(rebound.state,rebound_tick,match);
    require(!recovered.unsupported && recovered.state.session.phase==FieldSessionPhase::recovered_owner &&
        is_session_keeper_outcome_handoff(recovered.state.session),
        "Retired keeper outcome ball_recovery did not reach recovered_owner");
    (void)match_roundtrip(recovered.state);
    if(in_field_goal_area(recovered.state.session.current.field.ball_x,recovered.state.session.current.field.ball_y)) {
        const auto area_tick=client_input(recovered.state,0,0,true);
        require(area_tick.kind==MatchInputKind::tick,"Goal-area recovered_owner must emit tick");
        const auto area_next=step_match(recovered.state,area_tick,match);
        require(!area_next.unsupported && area_next.state.session.phase==FieldSessionPhase::keeper_area_prepared &&
            !area_next.state.session.ball_trajectory,
            "Goal-area recovered_owner failed to retire trajectory and enter keeper_area_prepared");
        (void)match_roundtrip(area_next.state);
    }

    // Out-of-goal-area recovered_owner with retained ball_trajectory -> player_control -> control_ready.
    auto outer=rebound.state;
    outer.session.phase=FieldSessionPhase::recovered_owner;
    outer.session.current.field.ball_x=172;outer.session.current.field.ball_y=132;
    outer.session.ball_trajectory->x=static_cast<std::uint16_t>((172u<<8u)|17u);
    outer.session.ball_trajectory->y=static_cast<std::uint16_t>((132u<<8u)|211u);
    outer.session.recovery->attack_subtype=0;
    auto& owner_motion=outer.session.current.field.motion[field_motion_index(outer.session.current.field.ball_owner)];
    owner_motion.x=outer.session.ball_trajectory->x;owner_motion.y=outer.session.ball_trajectory->y;
    const auto outer_bytes=match_roundtrip(outer);
    const auto bad_outer=step_match(outer,{MatchInputKind::tick,outer.last_sequence+1,0,0},match);
    require(bad_outer.unsupported && match_roundtrip(bad_outer.state)==outer_bytes,
        "Outside recovered_owner accepted wrong tick or mutated on rejection");
    const auto outer_ack=client_input(outer,0,0,true);
    require(outer_ack.kind==MatchInputKind::presentation_complete,
        "Outside recovered_owner must acknowledge");
    const auto controlled=step_match(outer,outer_ack,match);
    require(!controlled.unsupported && controlled.state.session.phase==FieldSessionPhase::player_control &&
        !controlled.state.session.ball_trajectory && controlled.state.ball_fraction &&
        controlled.state.ball_fraction->x==17 && controlled.state.ball_fraction->y==211,
        "Outside recovered_owner failed to reach player_control with retained ball fractions");
    (void)match_roundtrip(controlled.state);
    const auto ready=step_match(controlled.state,client_input(controlled.state,0,0,true),match);
    require(!ready.unsupported && ready.state.session.phase==FieldSessionPhase::control_ready &&
        !ready.state.session.ball_trajectory,
        "Recovered player_control failed to advance to control_ready");
    (void)match_roundtrip(ready.state);
}
void home_area_restart_entry_retires_logical_operations_only_for_lifecycle() {
    const auto add_lifecycle=[](PhaseSessionState& s) {
        s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
        s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
        s.special_move_context->story_stage2b=std::uint8_t{3};
        s.keeper_menu_action=std::uint8_t{3};
    };
    const auto roundtrip_area=[](const PhaseSessionState& s) {
        std::ostringstream out(std::ios::binary);write_phase_session(out,s);
        std::istringstream in(out.str(),std::ios::binary);auto loaded=load_phase_session(in);
        std::ostringstream again(std::ios::binary);write_phase_session(again,loaded);
        require(out.str()==again.str(),"Lifecycle area phase roundtrip changed bytes");
        MatchRuntimeState m{};m.session=loaded;m.mode=MatchTimingMode::original_backed;
        m.random_values_known=true;m.retained_defense_action=loaded.keeper_menu_action.value_or(std::uint8_t{6});
        m.ball_fraction=MatchBallFraction{17,211};
        MatchContentIdentity id{};id[0]=1;
        std::ostringstream sout(std::ios::binary);write_match_save(sout,m,id);
        std::istringstream sin(sout.str(),std::ios::binary);auto mloaded=load_match_save(sin,id);
        std::ostringstream sagain(std::ios::binary);write_match_save(sagain,mloaded,id);
        require(sout.str()==sagain.str(),"Lifecycle area match roundtrip changed bytes");
        return mloaded;
    };

    // Lifecycle action0: 89 -> 2 -> 556 -> 65 -> 18 through step_match.
    auto data=dispatch_content();
    data.field_encounter_comparison=FieldEncounterComparisonContent{};
    data.field_encounter_flow=FieldEncounterFlowContent{};
    data.area_prefix_elapsed=std::array<std::uint8_t,7>{1,1,1,1,1,1,1};
    data.action_menu=ActionMenuContent{};data.action_menu->titles[1]=23;data.action_menu->backgrounds[1]=41;
    data.goal_area_keeper_cells=std::array<std::uint8_t,9>{};data.goal_area_keeper_cells->fill(239);
    MatchContent step_content{};step_content.data=data;
    step_content.field_encounter_observation=FieldEncounterObservation{};
    step_content.field_encounter_observation->random_values=std::array<std::uint8_t,2>{0,0};
    step_content.field_encounter_observation->movement_motion532=std::uint8_t{0};
    auto open_content=step_content;
    open_content.field_encounter_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{1}};

    auto initial_session=terminal(2,12,3);add_lifecycle(initial_session);
    initial_session.current.field.random_first=0;initial_session.current.field.random_second=0;
    auto m=roundtrip_area(initial_session);

    const auto recovery=step_match(m,client_input(m,0,0,true),step_content);
    require(!recovery.unsupported && recovery.state.session.phase==FieldSessionPhase::ball_recovery &&
        bool(recovery.state.session.area_contact),
        recovery.diagnostic.empty()?"Lifecycle 89->2 failed":recovery.diagnostic.c_str());
    const auto entry_in=roundtrip_area(recovery.state.session);
    const auto entry=step_match(entry_in,client_input(entry_in,0,0,true),step_content);
    require(!entry.unsupported && entry.state.session.phase==FieldSessionPhase::restart_area_entry &&
        bool(entry.state.session.area_contact) && !entry.state.session.boundary_restart,
        entry.diagnostic.empty()?"Lifecycle 2->556 failed":entry.diagnostic.c_str());
    const auto prep_in=roundtrip_area(entry.state.session);
    const auto prepared=step_match(prep_in,client_input(prep_in,0,0,true),step_content);
    require(!prepared.unsupported && prepared.state.session.phase==FieldSessionPhase::keeper_area_prepared &&
        !prepared.state.session.area_contact && !prepared.state.session.area_defense &&
        !prepared.state.session.shot_flight && !prepared.state.session.ball_trajectory &&
        is_saved_classic_area_menu(prepared.state.session),
        prepared.diagnostic.empty()?"Lifecycle 556->65 retained consumed logical operation":prepared.diagnostic.c_str());
    const auto& area=prepared.state.session;
    require(area.keeper_area && area.keeper_area->selection_counter==255 && area.action->menu_route==1 &&
        area.keeper_menu_action==std::uint8_t{3} && area.area_defender_cursor==1 && area.area_sequence_result==2 &&
        area.human_defense_choices->actions==m.session.human_defense_choices->actions &&
        area.human_defense_choices->subtypes==m.session.human_defense_choices->subtypes &&
        area.special_move_context->move_cost43f==std::uint16_t{20},
        "Lifecycle 556->65 erased physical history while retiring logical operations");
    validate_saved_classic_area_menu(area);
    const auto open_in=roundtrip_area(area);
    const auto opened=step_match(open_in,client_input(open_in,0,0,true),open_content);
    require(!opened.unsupported && opened.state.session.phase==FieldSessionPhase::human_action_menu &&
        !opened.state.session.area_contact && opened.state.session.keeper_menu_action==std::uint8_t{3},
        opened.diagnostic.empty()?"Lifecycle 65->18 failed after 556->65 retirement":opened.diagnostic.c_str());
    (void)roundtrip_area(opened.state.session);

    // Legacy !lifecycle 556->65 keeps its logical area_contact untouched.
    auto legacy_base=dispatch_home_area_shot(terminal(2,12,3),data).state;
    legacy_base.current.field.random_first=0;legacy_base.current.field.random_second=0;
    const auto legacy_entry=recover_home_area_shot_ball(legacy_base,data).state;
    require(legacy_entry.phase==FieldSessionPhase::restart_area_entry && bool(legacy_entry.area_contact),
        "Legacy 2->556 lost area_contact");
    const auto legacy_area=prepare_session_keeper_area(legacy_entry);
    require(legacy_area.phase==FieldSessionPhase::keeper_area_prepared && legacy_area.area_contact &&
        legacy_area.area_contact->result==2,"Legacy !lifecycle 556->65 unexpectedly retired area_contact");

    // Lifecycle action1 (pass) and deflection (clearance_flight) preserve required operations at 556 and retire them at 65.
    auto pass_src=pass_terminal(2,12,3);pass_src.keeper_menu_action=std::uint8_t{3};
    pass_src.current.field.random_first=0;pass_src.current.field.random_second=0;
    const auto pass_entry=recover_home_area_shot_ball(dispatch_home_area_shot(pass_src,data).state,data).state;
    require(pass_entry.phase==FieldSessionPhase::restart_area_entry && bool(pass_entry.area_contact),
        "Lifecycle pass 2->556 lost required area_contact");
    const auto pass_area=prepare_session_keeper_area(pass_entry);
    require(pass_area.phase==FieldSessionPhase::keeper_area_prepared && !pass_area.area_contact &&
        is_saved_classic_area_menu(pass_area),"Lifecycle pass 556->65 failed to retire area_contact");
    (void)roundtrip_area(pass_area);

    auto defl_src=terminal(3,12,3);add_lifecycle(defl_src);defl_src.physical_ball_distance62b=std::uint8_t{77};
    auto defl_c=data;defl_c.pass_race=std::make_shared<ClearanceRaceContent>();
    const auto placed=prepare_home_area_shot_deflection(dispatch_home_area_shot(defl_src,defl_c).state,clearance_content()).state;
    const auto timed=resolve_home_area_shot_deflection_race(placed,defl_c).state;
    const auto ack=acknowledge_home_area_shot_deflection_timeout(timed,{64,3,std::uint8_t{1}}).state;
    const auto defl_entry=recover_home_area_shot_ball(ack,defl_c).state;
    require(defl_entry.phase==FieldSessionPhase::restart_area_entry && bool(defl_entry.clearance_flight) &&
        bool(defl_entry.area_contact),"Lifecycle deflection 556 lost clearance_flight/area_contact");
    const auto defl_area=prepare_session_keeper_area(defl_entry);
    require(defl_area.phase==FieldSessionPhase::keeper_area_prepared && !defl_area.clearance_flight &&
        !defl_area.clearance_race && !defl_area.area_contact && defl_area.area_sequence_result==3 &&
        defl_area.physical_ball_distance62b==std::uint8_t{4} && defl_area.keeper_menu_action==std::uint8_t{3},
        "Lifecycle deflection 556->65 missed clearance_flight/area_contact retirement or erased 062B/0612 history");
    (void)roundtrip_area(defl_area);

    // Lifecycle flight and opponent restart_area_entry retire shot_flight/ball_trajectory/area_defense/area_contact at 65.
    auto flight=state();flight.lifecycle=ClassicMatchLifecycleContext{};
    flight.lifecycle->period27=std::uint8_t{0};flight.lifecycle->opponent2b=std::uint8_t{3};
    flight.phase=FieldSessionPhase::restart_area_entry;flight.action->menu_route=0;
    flight.current.field.selected_defenders=0;flight.scheduling->selected_ids.fill(0);
    flight.recovery->attack_subtype=0;flight.recovery->ball_variant=2;
    flight.area_defender_cursor=0;flight.area_sequence_result=2;
    flight.shot_flight=ShotFlightContext{7,flight.current.field.ball_cell,255,false};
    flight.ball_trajectory=BallTrajectoryContext{
        static_cast<std::uint16_t>((196u<<8)|17u),static_cast<std::uint16_t>((124u<<8)|211u),0,0,0,0};
    flight.area_contact=AreaContactContext{0,0,0,0,50,10,25,6,100,2,false};
    flight.special_move_context->story_stage2b=std::uint8_t{3};
    flight.special_move_context->prepared_strength32.reset();
    flight.special_move_context->move_cost43f=std::uint16_t{10};
    flight.special_move_context->defense_effect445=std::uint8_t{0};
    flight.special_move_context->defense_subtype43e=std::uint8_t{0};
    const auto flight_area=prepare_session_keeper_area(flight);
    require(flight_area.phase==FieldSessionPhase::keeper_area_prepared && !flight_area.shot_flight &&
        !flight_area.ball_trajectory && !flight_area.area_contact && is_saved_classic_area_menu(flight_area),
        "Lifecycle flight 556->65 missed flight/contact retirement");
    (void)roundtrip_area(flight_area);

    auto opp=state();opp.lifecycle=ClassicMatchLifecycleContext{};
    opp.lifecycle->period27=std::uint8_t{0};opp.lifecycle->opponent2b=std::uint8_t{3};
    opp.phase=FieldSessionPhase::restart_area_entry;
    opp.current.field.side=11;opp.current.field.ball_owner=13;
    opp.current.field.ball_x=52;opp.current.field.ball_y=124;
    opp.current.field.ball_cell=field_cell_at(52,124);
    opp.current.field.selected_defenders=2;opp.scheduling->selected_ids={1,2,0,0,0};
    opp.recovery->opposing_player=1;opp.recovery->attack_subtype=0;opp.recovery->ball_variant=2;
    opp.keeper_area=KeeperAreaContext{255};opp.keeper_menu_action=std::uint8_t{3};
    opp.area_defense=KeeperAreaDefenseContext{};opp.area_defense->actions={3,3,255,255};
    opp.human_defense_choices->actions={3,3,255,255,255};
    opp.human_defense_choices->subtypes={0,0,0,0,9};
    opp.area_defender_cursor=1;opp.area_sequence_result=2;
    opp.area_contact=AreaContactContext{1,3,0,9,57,20,36,9,130,2,false};
    opp.special_move_context->story_stage2b=std::uint8_t{3};
    opp.special_move_context->prepared_strength32.reset();
    opp.special_move_context->move_cost43f=std::uint16_t{20};
    opp.special_move_context->defense_effect445=std::uint8_t{9};
    opp.special_move_context->defense_subtype43e=std::uint8_t{0};
    const auto opp_area=prepare_session_keeper_area(opp);
    require(opp_area.phase==FieldSessionPhase::keeper_area_prepared && !opp_area.area_defense &&
        !opp_area.area_contact && opp_area.keeper_menu_action==std::uint8_t{3},
        "Lifecycle opponent 556->65 missed area_defense/area_contact retirement");
    (void)roundtrip_area(opp_area);
}
void lifecycle_home_area_shot_preserves_retained_5fe_cell_across_prefix() {
    auto data=choice_content(0);
    data.attack.moves[0].resize(4);data.attack.moves[0][0]={50,0,50,0};data.attack.moves[0][1]={93,5,17,57};
    data.field_encounter_comparison=FieldEncounterComparisonContent{};
    data.field_encounter_flow=FieldEncounterFlowContent{};
    data.area_prefix_elapsed=std::array<std::uint8_t,7>{1,1,1,1,1,1,1};
    data.movement=dispatch_content().movement;
    auto non_life=state();
    non_life.current.field.ball_x=180;non_life.current.field.ball_y=140;non_life.current.field.ball_cell=209;
    rejects([&]{validate_home_area_shot_session_state(non_life);});
    auto non_life_approach=post_dispatch();non_life_approach.phase=FieldSessionPhase::shot_approach_ready;
    non_life_approach.action->menu_route=0;non_life_approach.current.field.ball_x=180;
    non_life_approach.current.field.ball_y=140;non_life_approach.current.field.ball_cell=209;
    rejects([&]{validate_home_area_shot_continuation_state(non_life_approach);});

    MatchRuntimeState m{};m.mode=MatchTimingMode::provisional_demo;m.demo_rng=2036801130u;
    m.retained_defense_action=std::uint8_t{6};m.ball_fraction=MatchBallFraction{0,0};
    auto& s=m.session;s=state();
    s.phase=FieldSessionPhase::attack_choice_pending;
    s.lifecycle=ClassicMatchLifecycleContext{};
    s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.keeper_area=KeeperAreaContext{255};
    s.current.field.ball_owner=8;s.current.field.ball_x=180;s.current.field.ball_y=140;s.current.field.ball_cell=209;
    s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);
    s.human_defense_choices.reset();
    s.action->action=0;s.action->menu_route=1;s.action->power=4;
    s.action->move_effect=0;s.action->move_flags=0;
    s.recovery->opposing_player=13;s.recovery->attack_subtype=1;s.recovery->ball_variant=1;
    s.control->controlled_player=8;s.control->last_carrier_cell=2;s.control->facing=0;s.control->motion_requested=0;
    s.score=MatchScoreContext{0,1,4};
    s.special_move_context=SpecialMoveSessionContext{};
    s.special_move_context->story_stage2b=std::uint8_t{3};
    s.special_move_context->move_cost43f=std::uint16_t{50};
    s.special_move_context->prepared_strength32=std::uint16_t{83};
    s.special_move_context->menu=SpecialMoveMenuState{
        8,SpecialMoveNamespace::field_attack,0,{{},0,std::uint8_t{0}},
        SpecialMoveMenuStage::normalized,std::uint8_t{0},
        SpecialMoveMenuInspection{50,0,0,true},std::uint8_t{1},false};
    auto bad_life=s;bad_life.phase=FieldSessionPhase::keeper_area_ai_chosen;
    bad_life.human_defense_choices=HumanDefenseChoices{};bad_life.current.field.ball_cell=240;
    rejects([&]{validate_home_area_shot_session_state(bad_life);});

    MatchContent mc{};mc.data=data;
    const auto p79=step_match(m,client_input(m,0,0,true),mc);
    require(!p79.unsupported && p79.state.session.phase==FieldSessionPhase::keeper_area_attack_prepared &&
        p79.state.session.current.field.ball_cell==209 && p79.state.session.recovery->attack_subtype==1,
        p79.diagnostic.empty()?"Lifecycle retained 5FE 19->79 failed":p79.diagnostic.c_str());

    const auto p80=step_match(p79.state,client_input(p79.state,0,0,true),mc);
    require(!p80.unsupported && p80.state.session.phase==FieldSessionPhase::keeper_area_defense_entry,
        p80.diagnostic.empty()?"Lifecycle retained 5FE 79->80 failed":p80.diagnostic.c_str());

    const auto p88=step_match(p80.state,client_input(p80.state,0,0,true),mc);
    require(!p88.unsupported && p88.state.session.phase==FieldSessionPhase::keeper_area_prefix_done,
        p88.diagnostic.empty()?"Lifecycle retained 5FE 80->88 failed":p88.diagnostic.c_str());

    const auto p90=step_match(p88.state,client_input(p88.state,0,0,true),mc);
    require(!p90.unsupported && p90.state.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done,
        p90.diagnostic.empty()?"Lifecycle retained 5FE 88->90 failed":p90.diagnostic.c_str());

    const auto p93=step_match(p90.state,client_input(p90.state,0,0,true),mc);
    require(!p93.unsupported && p93.state.session.phase==FieldSessionPhase::keeper_area_attack_continuation,
        p93.diagnostic.empty()?"Lifecycle retained 5FE 90->93 failed":p93.diagnostic.c_str());

    const auto p45=step_match(p93.state,client_input(p93.state,0,0,true),mc);
    require(!p45.unsupported && p45.state.session.phase==FieldSessionPhase::shot_approach_ready &&
        p45.state.session.current.field.ball_cell==209 && p45.state.session.action->menu_route==0,
        p45.diagnostic.empty()?"Lifecycle retained 5FE 93->45 failed":p45.diagnostic.c_str());
    validate_home_area_shot_continuation_state(p45.state.session);

    auto life_pass=p93.state.session;life_pass.phase=FieldSessionPhase::ordinary_pass_flight_target;
    life_pass.action->action=1;life_pass.area_ai_target=PhaseSessionState::AreaAiTarget{255,210,0};
    life_pass.action->power=0;
    validate_home_area_shot_continuation_state(life_pass);
}
void unopposed_retained_keeper_actions_seven_to_nine() {
    const auto field_base=[] {
        auto s=post_dispatch();
        s.current.field.selected_defenders=0;s.area_defender_cursor=65;
        s.scheduling->selected_ids.fill(0);
        s.lifecycle=ClassicMatchLifecycleContext{};
        s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
        s.special_move_context->story_stage2b=std::uint8_t{3};
        return s;
    }();
    auto c=content();
    c.contact->field_elapsed.fill(99);
    c.contact->keeper_elapsed={0,2,0,3,0,4,0,0,0,0,0,0,0,0};
    c.contact->defender_status={0,5,0,6,0,7,0};
    c.initial_area_actions=InitialAreaActionContent{};
    c.initial_area_actions->empty_elapsed={11,12,13,14,15,16};
    for(const std::uint8_t action:{std::uint8_t{7},std::uint8_t{8},std::uint8_t{9}}) {
        const unsigned offset=unsigned(action)*2u+1u-14u;
        // Field defender reads keeper_elapsed[offset] and initial_area_actions->empty_elapsed[action-7].
        auto field_s=field_base;field_s.recovery->opposing_player=12;
        const auto field_ready=acknowledge_home_area_shot_attack(field_s,{0,0,{}},c,action).state;
        const auto field_step=c.contact->keeper_elapsed[offset];
        require(field_ready.phase==FieldSessionPhase::shot_approach_ready &&
            field_ready.current.field.elapsed==field_step &&
            field_ready.current.clock.remaining==137u-field_step &&
            field_ready.current.field.motion[field_motion_index(12)].status==
                c.initial_area_actions->empty_elapsed[action-7u],
            "Home lifecycle unopposed 7..9 field action missed keeper_elapsed or empty_elapsed status");
        auto no_empty=c;no_empty.initial_area_actions.reset();
        rejects([&]{(void)acknowledge_home_area_shot_attack(field_s,{0,0,{}},no_empty,action);});

        // Keeper reads defender_status[offset] even without initial_area_actions.
        auto keeper_s=field_base;keeper_s.recovery->opposing_player=11;
        const auto keeper_ready=acknowledge_home_area_shot_attack(keeper_s,{0,0,{}},no_empty,action).state;
        const auto keeper_step=c.contact->defender_status[offset];
        require(keeper_ready.phase==FieldSessionPhase::shot_approach_ready &&
            keeper_ready.current.field.elapsed==keeper_step &&
            keeper_ready.current.clock.remaining==137u-keeper_step,
            "Home lifecycle unopposed 7..9 keeper action missed defender_status elapsed");

        // Legacy !lifecycle rejects unopposed >= 7.
        auto non_life=field_base;non_life.lifecycle.reset();
        rejects([&]{(void)acknowledge_home_area_shot_attack(non_life,{0,0,{}},c,action);});
    }
    rejects([&]{(void)acknowledge_home_area_shot_attack(field_base,{0,0,{}},c,std::uint8_t{10});});
}
void away_keeper_goal_mouth_outlet_position() {
    auto s=post_dispatch();
    s.lifecycle=ClassicMatchLifecycleContext{};
    s.lifecycle->stage=ClassicMatchLifecycleStage::timed_match;
    s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};
    s.lifecycle->opponent2b=std::uint8_t{3};
    s.phase=FieldSessionPhase::keeper_possession;
    s.current.field.side=11;
    s.current.field.ball_owner=11;
    s.recovery->opposing_player=11;
    s.action->action=1;
    s.action->auxiliary=0;
    s.recovery->attack_subtype=0;
    s.current.field.keepers[1].penalty_duration=208;
    s.current.field.ball_x=208;
    s.current.field.ball_y=80;
    s.current.field.ball_cell=255;
    validate_home_area_shot_continuation_state(s);
    validate_home_area_shot_continuation_state(roundtrip(s));

    s.current.field.keepers[1].penalty_duration=220;
    s.current.field.ball_x=220;
    s.current.field.ball_y=175;
    validate_home_area_shot_continuation_state(s);
    validate_home_area_shot_continuation_state(roundtrip(s));

    auto caught=dispatch_home_area_shot(pass_terminal(3,11,3),dispatch_content()).state;
    caught.current.field.keepers[1].penalty_duration=252;
    const auto outlet=prepare_session_keeper_outlet(caught,std::uint8_t{124});
    require(outlet.state.phase==FieldSessionPhase::keeper_outlet_pending &&
        outlet.state.current.field.ball_x==252 && outlet.state.current.field.ball_y==124 &&
        outlet.state.current.field.ball_cell==255 && outlet.state.boundary_restart &&
        outlet.state.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet,
        "Away goal-mouth keeper catch did not prepare keeper_outlet_pending with ball_cell 255");
    (void)roundtrip(outlet.state);
    auto pre_boundary=outlet.state;
    pre_boundary.phase=FieldSessionPhase::keeper_possession;
    pre_boundary.boundary_restart.reset();
    pre_boundary.area_contact.reset();
    validate_home_area_shot_continuation_state(pre_boundary);
    (void)roundtrip(pre_boundary);

    auto bad=s;bad.lifecycle.reset();
    rejects([&]{validate_home_area_shot_continuation_state(bad);});
    bad=s;bad.phase=FieldSessionPhase::keeper_outlet_pending;
    rejects([&]{validate_home_area_shot_continuation_state(bad);});
    bad=s;bad.current.field.keepers[1].penalty_duration=207;bad.current.field.ball_x=207;bad.current.field.ball_y=124;
    rejects([&]{validate_home_area_shot_continuation_state(bad);});
    bad=s;bad.current.field.ball_y=79;
    rejects([&]{validate_home_area_shot_continuation_state(bad);});
    bad=s;bad.current.field.ball_y=176;
    rejects([&]{validate_home_area_shot_continuation_state(bad);});
    bad=s;bad.current.field.ball_x=221;
    rejects([&]{validate_home_area_shot_continuation_state(bad);});
    bad=s;bad.current.field.ball_cell=240;
    rejects([&]{validate_home_area_shot_continuation_state(bad);});
    bad=s;bad.current.field.ball_cell=41;
    rejects([&]{validate_home_area_shot_continuation_state(bad);});
}
void action5_keeper_catch_terminal_preserves_continuation_and_roundtrips() {
    auto s=pass_terminal(3,11,3);
    s.action->action=5;s.action->menu_route=1;s.area_ai_target.reset();
    s.recovery->attack_subtype=128;
    const auto caught=dispatch_home_area_shot(s,dispatch_content()).state;
    require(caught.phase==FieldSessionPhase::keeper_possession &&
        caught.current.field.side==11 && caught.current.field.ball_owner==11 &&
        caught.action->action==5 && caught.area_contact && caught.area_contact->result==3,
        "Action5 keeper catch lost keeper_possession continuation");
    validate_home_area_shot_continuation_state(caught);
    (void)roundtrip(caught);
    auto bad=caught;bad.current.field.ball_owner=12;
    rejects([&]{validate_home_area_shot_continuation_state(bad);});
}
void nonshot_area_intercept_enters_general_control_without_orphaning_keeper_area() {
    for(const std::uint8_t act:{std::uint8_t{1},std::uint8_t{4},std::uint8_t{5}}) {
        auto s=pass_terminal(3,15,2);
        s.scheduling->selected_ids={13,15,0,0,0};
        s.action->action=act;s.action->menu_route=1;
        if(act!=1)s.area_ai_target.reset();
        s.recovery->attack_subtype=static_cast<std::uint8_t>(act==5?128:0);
        const auto intercepted=dispatch_home_area_shot(s,dispatch_content()).state;
        require(intercepted.phase==FieldSessionPhase::player_control &&
            intercepted.current.field.side==11 && intercepted.current.field.ball_owner==15 &&
            intercepted.action->action==act && intercepted.keeper_area &&
            intercepted.keeper_area->selection_counter==255,
            "Non-shot area intercept lost player_control continuation");
        auto bad_entry=intercepted;bad_entry.recovery->opposing_player=0;
        rejects([&]{validate_home_area_shot_continuation_state(bad_entry);});
        const auto setup=prepare_home_area_shot_control(roundtrip(intercepted));
        const auto& ready=setup.state;
        require(ready.phase==FieldSessionPhase::control_ready &&
            ready.current.field.side==11 && ready.current.field.ball_owner==15 &&
            !ready.current.field.selected_defenders && ready.recovery->opposing_player==0 &&
            !ready.recovery->ball_variant && ready.keeper_area && ready.keeper_area->selection_counter==255,
            "Non-shot area intercept control setup lost valid continuation or keeper_area");
        validate_phase_session(ready);
        (void)roundtrip(ready);
        rejects([&]{(void)prepare_home_area_shot_control(ready);});
    }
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
        {"tail_dependencies",owned_terminal_operations_expose_acknowledgement_and_random_dependencies},
        {"pass_role",home_pass_role_keeps_the_already_confirmed_target_without_a_shot_surrogate},
        {"pass_prepare",home_pass_preparation_uses_action1_and_current_variant_and_debits_only_once},
        {"pass_compare",home_pass_field_and_keeper_comparison_use_action1_groups_without_defender_debit},
        {"pass_result1",home_pass_result1_keeps_power_and_xp_and_counts_keeper_only_after_presentations},
        {"pass_prefix_clock",home_pass_prefix_clock_uses_action1_full_and_empty_table_entries},
        {"pass_c612",home_pass_script8_dispatches_c612_with_target_even_when_keeper_participated},
        {"pass_flight",home_pass_e73e_uses_confirmed_target_and_explicit_position_without_second_energy},
        {"pass_terminal_routes",home_pass_terminal_routes_keep_the_real_contact_instead_of_becoming_a_flight_target},
        {"pass_initial_catch",home_pass_keeper_catch_is_valid_before_ddfd_without_an_invented_keeper_position},
        {"retired_outcome_recovery",retired_keeper_outcome_ball_recovery_uses_neutral_tick_and_continues},
        {"lifecycle_restart_area_retirement",home_area_restart_entry_retires_logical_operations_only_for_lifecycle},
        {"lifecycle_retained_5fe",lifecycle_home_area_shot_preserves_retained_5fe_cell_across_prefix},
        {"unopposed_keeper_overflow",unopposed_retained_keeper_actions_seven_to_nine},
        {"away_goal_mouth_outlet",away_keeper_goal_mouth_outlet_position},
        {"action5_keeper_catch_terminal",action5_keeper_catch_terminal_preserves_continuation_and_roundtrips},
        {"nonshot_area_intercept_control",nonshot_area_intercept_enters_general_control_without_orphaning_keeper_area}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
