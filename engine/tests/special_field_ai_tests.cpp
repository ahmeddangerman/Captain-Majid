#include "captain/field_encounter_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/phase_session_io.hpp"
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace {
using namespace captain;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F> void rejects(F f){bool caught=false;try{f();}catch(const std::invalid_argument&){caught=true;}require(caught,"Unsupported AI choice was accepted");}
ShotContent content(unsigned candidate) {
    ShotContent c{};c.ai_field_choice=AiFieldChoiceContent{};c.ai_field_choice->rows.resize(1);
    c.ai_field_choice->rows[0].fill(static_cast<std::uint8_t>(candidate*17u));
    c.ai_area_choice=AiAreaChoiceContent{};c.ai_area_choice->recipient_rows.resize(1);
    c.ai_area_choice->recipient_rows[0].fill(16); // preferred opponent14, strategy0
    c.ai_pass_defense=AiPassDefenseContent{};c.ai_pass_defense->profile_rows.resize(118);
    c.ai_pass_defense->rows.resize(1);c.ai_pass_defense->rows[0].fill(static_cast<std::uint8_t>(candidate*17u));
    c.ai_pass_defense->tackle_options.resize(118);c.ai_pass_defense->block_options.resize(118);
    c.field_players.team_types={2};
    auto rules=std::make_shared<SpecialMoveContent>();rules->predicates={29,41,4,4,201,8};
    rules->dispatch={{0,1,2,3},{4,5,6},65,0};rules->home_keeper.action=2;
    rules->types[2].first_slot_kind=SpecialMoveFirstSlotKind::field_shot_list;
    for(unsigned slot=0;slot<7;++slot) {
        const auto first=static_cast<std::uint8_t>(slot+3u);
        rules->types[2].slots[slot]={{first,{},SpecialMovePredicateKind::always,{}},
            {static_cast<std::uint8_t>(first+10u),{},SpecialMovePredicateKind::always,{}}};
    }
    rules->types[0].slots[2]={{4,{},SpecialMovePredicateKind::always,{}}};
    rules->types[0].slots[5]={{9,{},SpecialMovePredicateKind::always,{}}};
    c.special_moves=rules;return c;
}
PhaseSessionState state(bool defender=false) {
    PhaseSessionState s{};s.phase=FieldSessionPhase::field_defense_menu;
    s.action=ActionContext{};s.recovery=RecoveryContext{};s.control=ControlContext{};
    s.control->controlled_player=1;s.scheduling=SchedulingContext{};s.experience=ExperienceState{};
    s.current.clock.remaining=137;auto& f=s.current.field;f.side=defender?0:11;f.ball_owner=defender?6:17;
    f.ball_x=160;f.ball_y=120;f.ball_cell=field_cell_at(160,120);f.random_first=20;f.random_second=31;
    for(auto& p:f.roster)p={2,4,0};
    for(auto& p:f.motion){p.x=190u<<8;p.y=120u<<8;}
    f.selected_defenders=1;s.scheduling->selected_ids={static_cast<std::uint8_t>(defender?12:5),0,0,0,0};
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={6,255,255,255,255};
    validate_phase_session(s);return s;
}
std::string snapshot(const PhaseSessionState& s){std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();}
void ordinary_candidates_select_the_first_typed_option() {
    const auto s=state(true);const std::uint8_t actions[]={1,2,0},subtypes[]={8,9,7};
    for(unsigned candidate=0;candidate<3;++candidate) {
        const auto selected=choose_field_encounter_defense_choice(s,12,content(candidate));
        require(selected.action==actions[candidate] && selected.raw_subtype==subtypes[candidate],
            "Field defender candidate lost its action or first raw special");
    }
}
void direct_defender_candidate_does_not_run_catalog_or_affordability() {
    const auto s=state(true);auto c=content(3);c.special_moves=std::make_shared<SpecialMoveContent>();
    const auto selected=choose_field_encounter_defense_choice(s,12,c);
    require(selected.action==1 && selected.raw_subtype==5,"Direct defender candidate did not retain tackle/raw5");
    require(s.current.field.roster[12].stamina==0,"AI choice spent stamina");
}
void defender_catalog_uses_raw_type_and_aerial_dispatch() {
    auto s=state(true);s.current.field.roster[12].type=0;
    auto chosen=choose_field_encounter_defense_choice(s,12,content(0));
    require(chosen.action==1 && chosen.raw_subtype==9,"Generic candidate profile substituted for raw special-option type0");
    s.current.field.roster[12].type=2;s.recovery->ball_variant=2;
    chosen=choose_field_encounter_defense_choice(s,12,content(0));
    require(chosen.action==1 && chosen.raw_subtype==0,"Aerial tackle consumed a ground special list");
    chosen=choose_field_encounter_defense_choice(s,12,content(1));
    require(chosen.action==2 && chosen.raw_subtype==9,"Aerial intercept lost its actual list");
}
void carrier_shot_and_dribble_select_first_without_preparation() {
    const auto s=state();const auto before=snapshot(s);
    auto shot=choose_field_encounter_attack(s,content(1)).state;
    require(shot.action->action==0 && shot.recovery->attack_subtype==3,"AI shot lost first typed raw selection");
    auto dribble=choose_field_encounter_attack(s,content(3)).state;
    require(dribble.action->action==2 && dribble.recovery->attack_subtype==5,"AI dribble lost first typed raw selection");
    require(shot.current.clock.remaining==137 && shot.current.field.roster[17].stamina==0 &&
        dribble.current.field.roster[17].stamina==0 && snapshot(s)==before,
        "AI selection prepared, debited, advanced time or changed its input");
}
void direct_carrier_shots_bypass_the_catalog() {
    const auto s=state();for(unsigned candidate:{5u,6u}) {
        auto c=content(candidate);c.special_moves=std::make_shared<SpecialMoveContent>();
        const auto chosen=choose_field_encounter_attack(s,c).state;
        require(chosen.action->action==0 && chosen.recovery->attack_subtype==candidate+7u,
            "Direct AI shot candidate did not own raw12/13");
    }
}
void candidate_zero_uses_the_current_random_bit_before_catalog_lookup() {
    auto s=state();s.current.field.random_first=0;s.recovery->ball_variant=2;
    auto c=content(0);c.special_moves=std::make_shared<SpecialMoveContent>();
    auto chosen=choose_field_encounter_attack(s,c).state;
    require(chosen.action->action==0 && chosen.recovery->attack_subtype==2,
        "Candidate0 clear bit5 consumed the catalog instead of retaining ordinary variant");
    s.current.field.random_first=32;s.recovery->ball_variant=0;
    chosen=choose_field_encounter_attack(s,content(0)).state;
    require(chosen.action->action==0 && chosen.recovery->attack_subtype==3,
        "Candidate0 set bit5 failed to choose its first special");
    c=content(1);auto rules=std::make_shared<SpecialMoveContent>(*c.special_moves);
    rules->types[2].slots[0].clear();c.special_moves=rules;s.recovery->ball_variant=2;
    chosen=choose_field_encounter_attack(s,c).state;
    require(chosen.recovery->attack_subtype==2,"Empty shot catalog lost physical ball-variant fallback");
}
void pass_catalog_is_consumed_only_after_a_successful_recipient() {
    auto s=state();s.current.field.motion[field_motion_index(14)].x=140u<<8;
    const auto passed=choose_field_encounter_attack(s,content(2)).state;
    require(passed.action->action==1 && passed.recovery->attack_subtype==4 && passed.area_ai_target &&
        passed.area_ai_target->recipient==14 && passed.area_ai_target->cell==field_cell_at(140,120),
        "Successful AI recipient did not keep target or first pass special");
    s.current.field.motion[field_motion_index(14)].x=190u<<8;auto c=content(2);
    c.special_moves=std::make_shared<SpecialMoveContent>(); // fallback must never read it
    const auto fallback=choose_field_encounter_attack(s,c).state;
    require(fallback.action->action==2 && fallback.recovery->attack_subtype==0 && !fallback.area_ai_target,
        "Failed AI pass recipient looked up a special dribble or retained a false target");
}
void special_one_two_skips_ordinary_partner_search() {
    const auto s=state();const auto chosen=choose_field_encounter_attack(s,content(4)).state;
    require(chosen.action->action==3 && chosen.recovery->attack_subtype==6 && !chosen.area_ai_target,
        "Special one-two ran the ordinary partner search or invented a target");
}
void empty_one_two_without_a_partner_uses_the_dribble_catalog() {
    const auto s=state();auto c=content(4);auto rules=std::make_shared<SpecialMoveContent>(*c.special_moves);
    rules->types[2].slots[3].clear();c.special_moves=rules;
    auto fallback=choose_field_encounter_attack(s,c).state;
    require(fallback.action->action==2 && fallback.recovery->attack_subtype==5 && !fallback.area_ai_target,
        "Exhausted ordinary one-two search did not choose the first dribble option");
    rules->types[2].slots[2].clear();fallback=choose_field_encounter_attack(s,c).state;
    require(fallback.action->action==2 && fallback.recovery->attack_subtype==0 && !fallback.area_ai_target &&
        fallback.current.field.random_first==20 && fallback.current.field.random_second==31,
        "Empty fallback dribble catalog invented a target, subtype or RNG mutation");
}
void generic_carrier_preserves_raw_catalog_namespace() {
    auto s=state();s.current.field.roster[17].type=0;
    const auto chosen=choose_field_encounter_attack(s,content(3)).state;
    require(chosen.action->action==2 && chosen.recovery->attack_subtype==4,
        "Generic carrier used the resolved candidate type for catalog admission");
}
void legacy_ordinary_path_and_action_only_wrapper_remain_explicit() {
    auto c=std::make_unique<ShotContent>(content(3));c->special_moves.reset();
    c->ai_field_choice->empty_action2_options=std::array<std::uint8_t,118>{};
    c->ai_field_choice->empty_action2_options->fill(1);
    const auto s=std::make_unique<PhaseSessionState>(state());
    const auto ordinary=choose_field_encounter_attack(*s,*c).state;
    require(ordinary.action->action==2 && ordinary.recovery->attack_subtype==0,"Old ordinary pack admission changed");
    auto defense=std::make_unique<PhaseSessionState>(state(true));
    auto ordinary_content=std::make_unique<ShotContent>(content(0));ordinary_content->special_moves.reset();
    require(choose_field_encounter_defense(*defense,12,*ordinary_content)==1,"Old ordinary defense wrapper changed");
    c=std::make_unique<ShotContent>(content(0));
    rejects([&]{(void)choose_field_encounter_defense(*defense,12,*c);});
    c=std::make_unique<ShotContent>(content(9u));
    rejects([&]{(void)choose_field_encounter_attack(*s,*c);});
}
ShotContent scratch_content() {
    auto c=content(3);c.field_players.ordinary.fill(0);c.field_players.skills.resize(1);
    c.field_players.skills[0][1]=7;
    for(auto* table:{&c.attack,&c.defense}) {
        for(auto& selectors:table->skill_selectors)selectors={1,1,1};
        for(auto& moves:table->moves)moves.resize(6);
        for(unsigned i=0;i<table->strength_curve.size();++i)table->strength_curve[i]=static_cast<std::uint8_t>(i+40u);
    }
    c.attack.moves[0][3]={93,5,17,57};c.attack.moves[1][0]={93,5,17,57}; // cost273
    c.defense.moves[1][5]={67,2,3,241}; // cost259
    c.field_encounter_flow=FieldEncounterFlowContent{};c.field_encounter_comparison=FieldEncounterComparisonContent{};
    for(auto& variation:c.field_encounter_comparison->variation)variation={70,20};
    c.field_encounter_comparison->eligibility.fill(128);
    for(auto& thresholds:c.field_encounter_comparison->thresholds)thresholds={192,128,64,0};
    return c;
}
void seed_scratch(PhaseSessionState& s) {
    s.special_move_context=SpecialMoveSessionContext{};auto& c=*s.special_move_context;
    c.prepared_strength32=std::uint16_t{501};c.move_cost43f=std::uint16_t{601};
    c.defense_subtype43e=std::uint8_t{211};c.defense_effect445=std::uint8_t{223};
}
void attack_preparation_updates_owned_strength_and_adjusted_cost_aliases() {
    const auto c=std::make_unique<ShotContent>(scratch_content());
    auto s=std::make_unique<PhaseSessionState>(state());seed_scratch(*s);s->recovery->attack_subtype=3;
    const auto prepared=prepare_field_encounter_attack(*s,*c).state;
    require(prepared.special_move_context->prepared_strength32==60 && prepared.special_move_context->move_cost43f==273,
        "Attack preparation retained old D717 strength/cost instead of actual8F72 writes");
    require(prepared.special_move_context->defense_subtype43e==211 && prepared.special_move_context->defense_effect445==223,
        "Attack preparation overwrote defensive scratch");
    auto home=std::make_unique<PhaseSessionState>(state(true));seed_scratch(*home);home->action->action=1;home->current.field.roster[6].type=32;
    home->current.field.roster[6].stamina=100;
    const auto weak=prepare_field_encounter_attack(*home,*c).state;
    require(weak.special_move_context->move_cost43f==409 && weak.special_move_context->prepared_strength32==3,
        "Physical attack scratch lost adjusted cost or four-bit weakened-base shift");
    auto old=std::make_unique<PhaseSessionState>(*home);old->special_move_context.reset();
    auto legacy=std::make_unique<ShotContent>(*c);legacy->special_moves.reset();
    require(!prepare_field_encounter_attack(*old,*legacy).state.special_move_context,
        "An old ordinary context unexpectedly acquired a new snapshot envelope");
}
void defender_preparation_updates_445_raw_subtype_and_cost_without_attack_writes() {
    auto s=std::make_unique<PhaseSessionState>(state(true));seed_scratch(*s);s->phase=FieldSessionPhase::field_contact_ready;
    s->control->last_carrier_cell=128;s->human_defense_choices->actions[0]=1;s->human_defense_choices->subtypes[0]=5;
    s->action->move_effect=91;s->action->move_flags=17;const auto c=std::make_unique<ShotContent>(scratch_content());
    const auto prepared=prepare_field_encounter_contact(*s,*c).state;
    require(prepared.special_move_context->prepared_strength32==57 && prepared.special_move_context->move_cost43f==259 &&
        prepared.special_move_context->defense_subtype43e==5 && prepared.special_move_context->defense_effect445==67,
        "Selector7/contact preparation retained stale physical scratch");
    require(prepared.action->move_effect==91 && prepared.action->move_flags==17,
        "Defensive selector7 overwrote attack444/443");
    auto home_defender=std::make_unique<PhaseSessionState>(state());seed_scratch(*home_defender);
    home_defender->phase=FieldSessionPhase::field_contact_ready;
    home_defender->control->last_carrier_cell=128;home_defender->human_defense_choices->actions[0]=1;
    home_defender->human_defense_choices->subtypes[0]=5;home_defender->current.field.roster[5].type=32;
    home_defender->current.field.roster[5].stamina=100;
    const auto weak=prepare_field_encounter_contact(*home_defender,*c).state;
    require(weak.area_contact->weakened && weak.special_move_context->move_cost43f==388 &&
        weak.special_move_context->prepared_strength32==57,
        "Defender energy failed to adjust cost or shifted32 before actual comparison");
}
void defender_comparison_owns_weakened_base_and_critical_subtype_aliases() {
    auto s=std::make_unique<PhaseSessionState>(state(true));seed_scratch(*s);s->phase=FieldSessionPhase::field_contact_ready;
    s->control->last_carrier_cell=128;s->human_defense_choices->actions[0]=1;s->human_defense_choices->subtypes[0]=5;
    const auto c=std::make_unique<ShotContent>(scratch_content());auto prepared=prepare_field_encounter_contact(*s,*c).state;
    prepared.special_move_context->prepared_strength32=std::uint16_t{57};
    prepared.special_move_context->defense_subtype43e=std::uint8_t{5};
    prepared.current.field.random_second=248;
    const auto critical=compare_field_encounter_contact(prepared,*c).state;
    require(critical.special_move_context->prepared_strength32==57 && critical.special_move_context->defense_subtype43e==133,
        "Comparison did not retain its actual critical43E write");
    prepared.area_contact->weakened=true;
    const auto weakened=compare_field_encounter_contact(prepared,*c).state;
    require(weakened.special_move_context->prepared_strength32==3 && weakened.special_move_context->defense_subtype43e==5,
        "Comparison scratch confused loader base with weakened base or invented a critical subtype");
    require(weakened.human_defense_choices->subtypes[0]==5,
        "Comparison rewrote the original selected606 subtype");
}
void nonshot_block_subtype_one_uses_temporary_row_zero_then_restores_before_comparison() {
    auto s=std::make_unique<PhaseSessionState>(state(true));seed_scratch(*s);s->phase=FieldSessionPhase::field_contact_ready;
    s->control->last_carrier_cell=128;s->recovery->ball_variant=2;s->action->action=1;
    s->human_defense_choices->actions[0]=0;s->human_defense_choices->subtypes[0]=1;
    auto c=std::make_unique<ShotContent>(scratch_content());c->defense.moves[0][0]={31,2,3,0};c->defense.moves[0][1]={61,9,7,1};
    const auto pass=prepare_field_encounter_contact(*s,*c).state;
    require(pass.special_move_context->defense_subtype43e==1 && pass.special_move_context->move_cost43f==3 &&
        pass.special_move_context->prepared_strength32==57 && pass.special_move_context->defense_effect445==31,
        "Nonshot block subtype1 failed row0 inspection or80BF raw restoration");
    require(pass.area_contact->defense_subtype==1 && pass.human_defense_choices->subtypes[0]==1,
        "Temporary stat-row substitution erased the selected subtype");
    const auto restored=compare_field_encounter_contact(pass,*c).state;
    require(restored.special_move_context->defense_subtype43e==1,"Comparison did not own80BF raw-subtype restoration");
    s->action->action=0;const auto shot=prepare_field_encounter_contact(*s,*c).state;
    require(shot.special_move_context->defense_subtype43e==1 && shot.special_move_context->move_cost43f==263 &&
        shot.special_move_context->prepared_strength32==64 && shot.special_move_context->defense_effect445==61,
        "Shot block subtype1 was incorrectly redirected to row0");
}
void movement_handoff_retires_strength_pointer_knownness_without_inventing_a_value() {
    auto s=std::make_unique<PhaseSessionState>(state(true));seed_scratch(*s);s->phase=FieldSessionPhase::field_contact_result;
    s->control->last_carrier_cell=128;s->human_defense_choices->actions[0]=1;s->human_defense_choices->subtypes[0]=5;
    s->recovery->opposing_player=12;s->area_sequence_result=3;
    s->area_contact=AreaContactContext{0,1,5,67,57,259,20,5,10,3,false};
    s->special_move_context->prepared_strength32=std::uint16_t{57};s->special_move_context->move_cost43f=std::uint16_t{259};
    s->special_move_context->defense_subtype43e=std::uint8_t{5};s->special_move_context->defense_effect445=std::uint8_t{67};
    auto c=std::make_unique<ShotContent>(scratch_content());c->experience=ExperienceContent{};c->contact=ContactPreludeContent{};
    c->contact->field_elapsed.fill(1);c->movement=FieldPhaseContent{};
    c->movement->profiles.speeds.push_back({0,0});c->movement->geometry.direction_thresholds.fill(65535);
    for(auto& row:c->movement->targets.on_ball)row.fill(240);
    for(auto& row:c->movement->targets.off_ball)row.fill(240);
    const auto moved=finish_field_encounter_contact(*s,*c).state;
    require(moved.phase==FieldSessionPhase::player_control && !moved.special_move_context->prepared_strength32,
        "C606 handoff retained a prepared strength after physical32 became unmodeled pointer scratch");
    require(moved.special_move_context->move_cost43f==259 && moved.special_move_context->defense_subtype43e==5 &&
        moved.special_move_context->defense_effect445==67,"Movement discarded independently retained aliases");
    std::istringstream input(snapshot(moved),std::ios::binary);const auto restored=load_phase_session(input);
    require(!restored.special_move_context->prepared_strength32,"Snapshot reload fabricated retired32 knownness");
    auto dispatch=std::make_unique<PhaseSessionState>(state(true));seed_scratch(*dispatch);dispatch->phase=FieldSessionPhase::field_dispatch_ready;
    dispatch->area_defender_cursor=1;dispatch->area_sequence_result=0;dispatch->control->last_carrier_cell=128;
    dispatch->current.field.elapsed=1;
    const auto handed=dispatch_field_encounter(*dispatch,*c).state;
    require(!handed.special_move_context->prepared_strength32,
        "Dispatch C606 retained prepared strength after the movement pointer handoff");
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]={
        {"defense_first",ordinary_candidates_select_the_first_typed_option},
        {"defense_direct",direct_defender_candidate_does_not_run_catalog_or_affordability},
        {"defense_context",defender_catalog_uses_raw_type_and_aerial_dispatch},
        {"carrier_first",carrier_shot_and_dribble_select_first_without_preparation},
        {"carrier_direct",direct_carrier_shots_bypass_the_catalog},
        {"candidate_zero",candidate_zero_uses_the_current_random_bit_before_catalog_lookup},
        {"pass_recipient",pass_catalog_is_consumed_only_after_a_successful_recipient},
        {"one_two",special_one_two_skips_ordinary_partner_search},
        {"one_two_fallback",empty_one_two_without_a_partner_uses_the_dribble_catalog},
        {"generic",generic_carrier_preserves_raw_catalog_namespace},
        {"legacy",legacy_ordinary_path_and_action_only_wrapper_remain_explicit},
        {"attack_scratch",attack_preparation_updates_owned_strength_and_adjusted_cost_aliases},
        {"defender_scratch",defender_preparation_updates_445_raw_subtype_and_cost_without_attack_writes},
        {"comparison_scratch",defender_comparison_owns_weakened_base_and_critical_subtype_aliases},
        {"block_row_restore",nonshot_block_subtype_one_uses_temporary_row_zero_then_restores_before_comparison},
        {"movement_scratch",movement_handoff_retires_strength_pointer_knownness_without_inventing_a_value}};
    unsigned failures=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failures;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failures?1:0;
}
