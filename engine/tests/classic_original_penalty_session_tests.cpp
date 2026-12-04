#include "captain/classic_original_penalty_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/match_save.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
using Stage=ClassicOriginalPenaltyStage;
using Event=ClassicOriginalPenaltyEvent;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F> void rejects(F run) {
    bool failed=false;try{run();}catch(const std::invalid_argument&){failed=true;}
    require(failed,"Malformed original PK operation was accepted");
}
std::string bytes(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
PhaseSessionState roundtrip(const PhaseSessionState& s) {
    const auto raw=bytes(s);std::istringstream input(raw,std::ios::binary);const auto restored=load_phase_session(input);
    require(bytes(restored)==raw,"Original PK standalone session bytes changed on reload");
    MatchRuntimeState runtime{};runtime.session=restored;runtime.mode=MatchTimingMode::original_backed;
    runtime.ball_fraction=MatchBallFraction{17,211};
    if(restored.keeper_menu_action)runtime.retained_defense_action=restored.keeper_menu_action;
    const MatchContentIdentity identity{{31}};std::ostringstream saved(std::ios::binary);write_match_save(saved,runtime,identity);
    std::istringstream match_input(saved.str(),std::ios::binary);const auto match=load_match_save(match_input,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,match,identity);
    require(saved.str()==again.str() && match.ball_fraction && match.ball_fraction->x==17 && match.ball_fraction->y==211,
        "Original PK match envelope lost context, physical aliases or ball low bytes");
    return match.session;
}
PhaseSessionState base() {
    PhaseSessionState s{};s.phase=FieldSessionPhase::penalty_shootout_pending;
    auto& f=s.current.field;f.side=11;f.ball_owner=17;f.ball_x=108;f.ball_y=120;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
    f.random_first=64;f.random_second=91;
    for(auto& p:f.roster)p={4,0,400};
    f.keepers[0]={17,23,7,9};f.keepers[1]={29,31,11,13};
    s.score=MatchScoreContext{2,2,4};s.experience=ExperienceState{};
    s.action=ActionContext{};s.action->action=0;s.action->menu_route=1;s.action->move_flags=3;
    s.action->move_effect=6;s.action->power=12;
    s.recovery=RecoveryContext{};s.recovery->opposing_player=4;s.recovery->attack_subtype=1;
    s.recovery->ball_variant=1;s.control=ControlContext{};s.control->controlled_player=1;
    s.control->last_carrier_cell=128;s.scheduling=SchedulingContext{};
    validate_phase_session(s);return s;
}
ClassicOriginalPenaltyEntry entry() {
    ClassicOriginalPenaltyEntry e{};e.actual_goals610=std::array<std::uint8_t,2>{0,0};
    e.count430=std::uint8_t{77};e.cursor624=std::uint8_t{4};e.first_side619=std::uint8_t{248};
    e.retained_distance62b=std::uint8_t{3};
    e.order431.fill(19);e.order_known_mask=1023;return e;
}
struct Fixture {
    FieldPlayerProfiles field{};GoalkeeperProfiles keepers{};std::array<std::uint8_t,192> curve{};
    GoalFoulContent goal{};ActionMenuContent menus{};GoalFoulMenuContent away{73,21};
    Fixture() {
        field.ordinary.fill(0);field.skills.resize(1);field.skills[0].fill(16);
        keepers.ordinary.fill(0);keepers.skills.resize(1);keepers.skills[0].fill(16);
        curve.fill(64);curve[116]=192;
        goal.opponent_thresholds={{{200,100,0},{180,80,0}}};
        goal.attack_skill_selectors={{{1,255,255},{2,255,255},{3,255,255}}};
        goal.attack_moves={{{1,0,20,8},{2,0,30,16},{3,0,40,24}}};
        goal.keeper_skill_selectors={23,24,25};goal.keeper_moves={{{4,100,40,0},{5,100,50,0},{6,100,60,0}}};
        goal.comparison_variation={1,128};menus.directions[5]={9,7,255,8};
        for(unsigned i=0;i<menus.icons.size();++i)menus.icons[i]=static_cast<std::uint8_t>(i+10);
        menus.backgrounds[5]=45;menus.titles[5]=6;
    }
    ClassicOriginalPenaltyContent content() const {return {&field,&keepers,&curve,&goal,&menus,&away};}
    ClassicOriginalPenaltyAdvance advance(const PhaseSessionState& s,const ClassicOriginalPenaltyInput& i={}) const {
        return advance_classic_original_penalty_session(s,i,content());
    }
};
ClassicOriginalPenaltyInput buttons(std::uint8_t pressed) {return {Event::buttons,0,pressed,{}};}
ClassicOriginalPenaltyInput ack(std::uint8_t facing=64) {
    ClassicOriginalPenaltyInput i{};i.event=Event::presentation_complete;
    i.observed.presentation=FieldEncounterPresentation{facing,0,std::uint8_t{1}};return i;
}
bool script(const ClassicOriginalPenaltyAdvance& out,std::uint8_t id) {
    for(const auto& p:out.presentation)if(p.kind==ControlPresentationKind::script && p.id==id)return true;
    return false;
}
PhaseSessionState typed(Stage stage,std::uint8_t counter=0,std::uint8_t side=0) {
    auto s=base();s.original_penalty=ClassicOriginalPenaltyContext{};auto& p=*s.original_penalty;
    p.stage=stage;p.order431={2,8,4,10,6,1,3,5,7,9};p.order_known_mask=1023;
    p.count430=std::uint8_t{0};p.cursor624=std::uint8_t{0};p.first_side619=std::uint8_t{0};p.regulation_goals={2,2};
    p.retained_distance62b=std::uint8_t{0};
    if(stage>=Stage::order_returned && stage<=Stage::opening_presentation)p.count430=std::uint8_t{10};
    s.area_defender_cursor=counter;s.current.field.side=side;s.current.field.ball_owner=side?20:2;
    if(stage>=Stage::opening_sample)for(auto& keeper:s.current.field.keepers){keeper.penalty=0;keeper.stun=0;}
    s.control->last_carrier_cell=static_cast<std::uint8_t>(counter>>1);
    if(stage>=Stage::kicker_presentation) {
        const auto owner_counter=stage>=Stage::merge_score?static_cast<std::uint8_t>(counter-1u):counter;
        s.current.field.ball_owner=select_classic_penalty_order_kicker({p.order431},
            classic_penalty_pair_index(owner_counter),side);
    }
    s.action->action=7;s.action->menu_route=5;s.action->cursor=224;s.action->flash_counter=13;
    s.action->move_effect=1;s.action->move_flags=1;s.action->power=64;
    s.recovery->attack_subtype=128;s.recovery->ball_variant=0;s.keeper_menu_action=std::uint8_t{7};
    s.special_move_context=SpecialMoveSessionContext{};
    s.special_move_context->defense_effect445=std::uint8_t{4};s.special_move_context->defense_subtype43e=std::uint8_t{0};
    s.special_move_context->move_cost43f=std::uint16_t{40};s.special_move_context->prepared_strength32=std::uint16_t{192};
    s.area_sequence_result=1;return s;
}
PhaseSessionState order_returned(const Fixture& f) {
    auto s=begin_classic_original_penalty_session(base(),entry());s=f.advance(s).state;
    require(s.original_penalty->stage==Stage::order_menu && s.original_penalty->count430==0,
        "Order entry did not own its actual count reset");
    for(unsigned i=0;i<5;++i)s=f.advance(s,buttons(128)).state;
    require(s.original_penalty->stage==Stage::order_menu && s.original_penalty->count430==5,
        "Five selections skipped the original sixth confirmation");
    s=f.advance(s,buttons(128)).state;return s;
}
void entry_requires_actual_tally_knowledge_and_preserves_prior_bytes() {
    const auto source=base();const auto before=bytes(source);ClassicOriginalPenaltyEntry missing{};
    rejects([&]{(void)begin_classic_original_penalty_session(source,missing);});
    for(const auto goals:{std::array<std::uint8_t,2>{1,0},std::array<std::uint8_t,2>{0,1},std::array<std::uint8_t,2>{255,255}}) {
        auto bad=entry();bad.actual_goals610=goals;rejects([&]{(void)begin_classic_original_penalty_session(source,bad);});
    }
    const auto s=begin_classic_original_penalty_session(source,entry());
    require(is_classic_original_penalty_state(s) && s.original_penalty->stage==Stage::order_entry &&
        s.original_penalty->count430==77 && s.original_penalty->first_side619==248 &&
        s.original_penalty->order431[0]==19 && s.original_penalty->order_known_mask==1023 &&
        s.current.field.side==11 && s.control->last_carrier_cell==128 &&
        s.current.field.keepers[0].penalty==7 && s.current.field.keepers[1].stun==13,
        "Entry inferred a side, cleared future setup bytes, or rejected inactive captured history");
    require(s.original_penalty->regulation_goals==std::array<std::uint8_t,2>{2,2} && bytes(source)==before,
        "Entry changed regulation goals or mutated the caller");
    (void)roundtrip(s);
}
void order_requires_real_confirmations_and_keeps_unknown_inactive_slots_unknown() {
    const Fixture f;auto e=entry();e.order_known_mask=0;e.count430.reset();e.cursor624.reset();e.first_side619.reset();
    auto s=begin_classic_original_penalty_session(base(),e);s=f.advance(s).state;
    require(s.original_penalty->order_known_mask==0 && s.original_penalty->count430==0 &&
        s.original_penalty->cursor624==0,"Order entry fabricated unknown inactive order bytes");
    s=f.advance(s,buttons(128)).state;
    require(s.original_penalty->count430==1 && s.original_penalty->order431[0]==1 &&
        s.original_penalty->order_known_mask==1,"Order selection did not own exactly one array store");
    s=f.advance(s,buttons(64)).state;
    require(s.original_penalty->count430==0 && s.original_penalty->order431[0]==1 &&
        s.original_penalty->order_known_mask==1,"B undo erased a physical inactive order byte");
    s=order_returned(f);
    require(s.original_penalty->stage==Stage::order_returned && s.original_penalty->count430==10 &&
        s.original_penalty->order431==std::array<std::uint8_t,10>{1,2,3,4,5,6,7,8,9,10},
        "Completed real selections did not fill the remaining five in order");
}
void setup_occurs_after_order_and_clears_only_counter_and_keeper_seven_ten() {
    const Fixture f;auto source=typed(Stage::order_returned);source.area_defender_cursor=37;
    source.control->last_carrier_cell=128;source.original_penalty->first_side619=std::uint8_t{248};
    source.original_penalty->count430=std::uint8_t{10};
    const auto out=f.advance(source);const auto& s=out.state;
    require(s.original_penalty->stage==Stage::opening_sample && !s.area_defender_cursor &&
        !s.current.field.keepers[0].penalty && !s.current.field.keepers[0].stun &&
        !s.current.field.keepers[1].penalty && !s.current.field.keepers[1].stun &&
        s.current.field.keepers[0].timer==17 && s.current.field.keepers[1].timer==29 &&
        s.current.field.keepers[0].penalty_duration==23 && s.current.field.keepers[1].penalty_duration==31 &&
        s.control->last_carrier_cell==128 && s.original_penalty->first_side619==248 &&
        s.original_penalty->goals610==std::array<std::uint8_t,2>{0,0} && out.keeper_position_alias_written,
        "95E4 setup ran early or cleared timer/tally/pair/first-side history");
    require(source.area_defender_cursor==37 && source.current.field.keepers[0].penalty==7,
        "Setup changed its input state");
}
void opening_and_kicker_selection_use_distinct_physical_owners() {
    const Fixture f;auto s=typed(Stage::opening_sample);s.area_defender_cursor=0;
    ClassicOriginalPenaltyInput input{};input.observed.opening_e2=std::uint8_t{128};auto out=f.advance(s,input);
    require(out.state.current.field.side==11 && out.state.original_penalty->first_side619==11 && script(out,57),
        "95F5 opening lost its actual side/619 store or57 request");
    s=typed(Stage::select_kicker,10,0);s.control->last_carrier_cell=2;
    out=f.advance(s);require(out.state.control->last_carrier_cell==5 && script(out,69),
        "Paired sudden death skipped actual617 write or69 before selecting the kicker");
    out=f.advance(out.state,ack());
    require(out.state.current.field.ball_owner==1 && script(out,34) && out.state.original_penalty->first_side619==0,
        "Sixth pair repeated five kickers or rewrote the first-side history");
}
void home_choice_inspects_without_debit_and_clears_only_count430() {
    const Fixture f;auto s=typed(Stage::action_menu);s.action->cursor=0;s.original_penalty->count430=std::uint8_t{10};
    s.recovery->attack_subtype=0;const auto history=s.original_penalty->order431;
    auto pick=buttons(2);s=f.advance(s,pick).state;
    auto confirm=buttons(128);confirm.observed.selector_random=std::array<std::uint8_t,2>{250,0};
    const auto out=f.advance(s,confirm);
    require(out.state.original_penalty->stage==Stage::actions_selected && out.state.action->action==7 &&
        out.state.keeper_menu_action==7 && out.state.original_penalty->count430==0 &&
        out.state.original_penalty->order431==history && out.state.current.field.roster[2].stamina==400 &&
        out.state.special_move_context->move_cost43f==20 && out.state.action->power==64 &&
        out.state.recovery->attack_subtype==0,"Home confirmation charged energy, lost D717 cost, or erased the ten-ID order");
}
void away_keeper_choice_does_not_run_home_catalog_count_store() {
    const Fixture f;auto s=typed(Stage::action_menu,1,11);s.action->cursor=0;s.original_penalty->count430=std::uint8_t{10};
    auto selected=f.advance(s,buttons(8)).state;auto confirmed=buttons(128);
    confirmed.observed.selector_random=std::array<std::uint8_t,2>{250,0};
    const auto out=f.advance(selected,confirmed);
    require(out.state.original_penalty->stage==Stage::actions_selected && out.state.keeper_menu_action==8 &&
        out.state.action->action==7 && out.state.original_penalty->count430==10 &&
        out.state.current.field.roster[0].stamina==400,
        "Away human keeper ran the HOME catalog or incurred a fabricated debit");
}
void numeric_duel_debits_once_and_preserves_clock_xp_and_regulation_score() {
    const Fixture f;auto s=typed(Stage::actions_selected);s.recovery->attack_subtype=0;
    ClassicOriginalPenaltyInput input{};input.observed.attack_random=std::array<std::uint8_t,2>{0,0};
    input.observed.comparison_random=std::array<std::uint8_t,2>{0,0};const auto xp=s.experience->totals;
    const auto out=f.advance(s,input);
    require(out.state.original_penalty->stage==Stage::result_presentation && script(out,35) &&
        out.state.current.field.roster[2].stamina==380 && out.state.current.field.roster[11].stamina==400 &&
        out.state.action->power==64 && out.state.recovery->attack_subtype==128 &&
        out.state.special_move_context->move_cost43f==40 && out.state.special_move_context->prepared_strength32==192 &&
        out.state.area_sequence_result==1 && out.state.experience->totals==xp &&
        out.state.score->left_goals==2 && out.state.score->right_goals==2 && !out.state.current.clock.remaining,
        "Original PK numeric operation charged keeper/XP/clock/score or lost its final physical aliases");
    rejects([&]{(void)f.advance(out.state,input);});(void)roundtrip(out.state);
}
void result_ack_credit_and_round_decision_are_separate_once_only_stages() {
    const Fixture f;auto s=typed(Stage::result_presentation,1,11);s.area_sequence_result=0;
    auto out=f.advance(s,ack());require(out.state.original_penalty->stage==Stage::credit_result &&
        out.state.original_penalty->goals610==std::array<std::uint8_t,2>{0,0},"35 ACK credited a goal before actual96AE");
    out=f.advance(out.state);require(out.state.original_penalty->stage==Stage::decide_round &&
        out.state.original_penalty->goals610==std::array<std::uint8_t,2>{0,1} && out.state.area_defender_cursor==1,
        "96AE credit advanced616 early or failed to credit its result0");
    rejects([&]{(void)f.advance(out.state,ack());});
    out=f.advance(out.state);require(out.state.original_penalty->stage==Stage::select_kicker &&
        out.state.area_defender_cursor==2 && out.state.current.field.side==0 && out.state.control->last_carrier_cell==0,
        "965A changed617 early or skipped old-counter/parity side flip");(void)roundtrip(out.state);
}
void terminal_keeps_last_pair_then_merges_once_before_final_presentation() {
    const Fixture f;auto s=typed(Stage::decide_round,5,11);s.original_penalty->goals610={0,3};
    auto out=f.advance(s);require(out.state.original_penalty->stage==Stage::merge_score &&
        out.state.area_defender_cursor==6 && out.state.control->last_carrier_cell==2 && out.state.current.field.side==11,
        "Terminal counter advance rewrote the old physical pair/side");
    out=f.advance(out.state);require(out.state.original_penalty->stage==Stage::final_presentation && script(out,51) &&
        out.state.score->left_goals==2 && out.state.score->right_goals==5 &&
        out.state.original_penalty->regulation_goals==std::array<std::uint8_t,2>{2,2},
        "96A3 merge discarded the separate regulation score or failed byte addition");
    rejects([&]{(void)f.advance(out.state);});out=f.advance(out.state,ack());
    require(out.complete && out.state.original_penalty->stage==Stage::complete &&
        out.state.phase==FieldSessionPhase::match_result_pending && out.state.experience->opponent_stage==0,
        "Actual96A0 cap invented result/campaign application or omitted the completion handoff");(void)roundtrip(out.state);

    // Lifecycle completion: Stage::penalties -> Stage::result_pending while preserving period27 == 4.
    auto lc=typed(Stage::decide_round,5,11);
    lc.original_penalty->goals610={0,3};
    lc.lifecycle=ClassicMatchLifecycleContext{ClassicMatchLifecycleStage::penalties,std::uint8_t{4},std::uint8_t{0},std::uint8_t{3},
        ClassicPeriodDispatchContext{3,0,3,0,{2,2}}};
    lc=f.advance(lc).state;
    lc=f.advance(lc).state;
    const auto lc_done=f.advance(roundtrip(lc),ack());
    require(lc_done.complete && lc_done.state.original_penalty->stage==Stage::complete &&
        lc_done.state.phase==FieldSessionPhase::match_result_pending &&
        lc_done.state.lifecycle &&
        lc_done.state.lifecycle->stage==ClassicMatchLifecycleStage::result_pending &&
        lc_done.state.lifecycle->period27==std::uint8_t{4},
        "Lifecycle PK completion did not advance stage to result_pending with period27==4");
    (void)roundtrip(lc_done.state);
}
void missing_observations_and_corrupt_active_domains_reject_atomically() {
    const Fixture f;validate_classic_original_penalty_state(typed(Stage::select_kicker));
    auto s=typed(Stage::opening_sample);const auto before=s.current.field.side;
    rejects([&]{(void)f.advance(s);});require(s.current.field.side==before,"Missing opening RNG changed the source side");
    s=typed(Stage::actions_selected);ClassicOriginalPenaltyInput input{};
    input.observed.attack_random=std::array<std::uint8_t,2>{0,0};rejects([&]{(void)f.advance(s,input);});
    s=typed(Stage::result_presentation);input={};input.event=Event::presentation_complete;
    rejects([&]{(void)f.advance(s,input);});input=ack();input.pressed=128;rejects([&]{(void)f.advance(s,input);});
    s=typed(Stage::select_kicker);s.original_penalty->order431[9]=s.original_penalty->order431[0];
    rejects([&]{validate_classic_original_penalty_state(s);});
    s=typed(Stage::merge_score,6,11);s.control->last_carrier_cell=2;s.original_penalty->goals610={0,3};
    s.score->left_goals=3;rejects([&]{(void)f.advance(s);});
}
void distance_is_explicit_and_inactive_history_is_not_an_active_adapter() {
    const Fixture f;auto s=typed(Stage::actions_selected);s.recovery->attack_subtype=0;
    s.original_penalty->retained_distance62b.reset();
    ClassicOriginalPenaltyInput input{};input.observed.attack_random=std::array<std::uint8_t,2>{0,0};
    input.observed.comparison_random=std::array<std::uint8_t,2>{0,0};
    rejects([&]{(void)f.advance(s,input);});
    require(!s.original_penalty->retained_distance62b && s.current.field.roster[2].stamina==400,
        "Missing062B observation changed the source or debited energy");
    s.original_penalty->retained_distance62b=std::uint8_t{3};
    require(f.advance(s,input).state.original_penalty->retained_distance62b==3,
        "Numeric PK discarded its actual retained062B observation");
    s=typed(Stage::order_entry);s.human_defense_choices=HumanDefenseChoices{};
    s.human_defense_choices->actions={4,3,255,255,0};s.human_defense_choices->subtypes={0,0,0,0,0};
    validate_classic_original_penalty_state(s);
    s.special_move_context=SpecialMoveSessionContext{};
    rejects([&]{validate_classic_original_penalty_state(s);});
    s.special_move_context.reset();s.shot_flight=ShotFlightContext{};
    rejects([&]{validate_classic_original_penalty_state(s);});
}
void display469_and_parameter8e_have_distinct_physical_owners() {
    const Fixture f;auto source=base();source.control->display_parameter=99;
    auto s=begin_classic_original_penalty_session(source,entry());s=f.advance(s).state;
    for(unsigned i=0;i<6;++i)s=f.advance(s,buttons(128)).state;
    require(s.control->display_parameter==0 && (s.experience->totals[10]>>8)==1,
        "9820/9824 confused physical8E0 with physical4691");
    s=typed(Stage::result_presentation);s.control->display_parameter=37;s.experience->totals[10]=0x55a5;
    const auto out=f.advance(s,ack());
    require(out.state.control->display_parameter==37 && out.state.experience->totals[10]==0x01a5 &&
        out.state.control->facing==64 && out.state.control->motion_requested==0,
        "Presentation469 observation overwrote independent8E or lost its actual XP high-byte alias");
}
void order_ui_uses_the_last_unselected_stat_actor_and_only_its_display_byte() {
    const Fixture f;auto source=base();source.current.field.ball_owner=19;
    source.experience->totals[10]=0x55a5;source.control->display_parameter=37;
    auto s=begin_classic_original_penalty_session(source,entry());s=f.advance(s).state;
    require(s.current.field.ball_owner==11 && s.experience->totals[10]==0x00a5 && s.control->display_parameter==37,
        "Order UI did not own its final stat actor/high display clear or overwrote468/8E");
    for(unsigned i=0;i<8;++i)s=f.advance(s,buttons(4)).state;
    constexpr std::uint8_t owners[]={11,9,8,7,6};
    for(const auto owner:owners) {
        s=f.advance(s,buttons(128)).state;
        require(s.current.field.ball_owner==owner && s.experience->totals[10]==0x00a5 &&
            s.control->display_parameter==37,"Order redraw used a fixed441 or cleared an unrelated display byte");
    }
    require(s.original_penalty->order431[0]==9 && s.original_penalty->order431[1]==10 &&
        s.original_penalty->order431[4]==6,"Descending fixture did not select the actual available-list tail");
    s=f.advance(s,buttons(128)).state;
    require(s.current.field.ball_owner==6 && s.experience->totals[10]==0x01a5 && s.control->display_parameter==0,
        "Graphics restore rewrote the last stat actor or lost independent9820/9824 stores");
}
void numeric_duel_preserves_inactive_opposing_player_history() {
    const Fixture f;
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        auto s=typed(Stage::actions_selected,side?1:0,side);s.recovery->opposing_player=4;
        ClassicOriginalPenaltyInput input{};input.observed.attack_random=std::array<std::uint8_t,2>{0,0};
        input.observed.comparison_random=std::array<std::uint8_t,2>{0,0};
        const auto out=f.advance(s,input);
        require(out.state.recovery->opposing_player==4 && s.recovery->opposing_player==4,
            "9509 wrote an invented current-keeper442 instead of preserving inactive history");
        (void)roundtrip(out.state);
    }
}
void c600_ui_retires_only_unrepresented_strength_until_an_owning_loader() {
    const Fixture f;
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        auto s=typed(Stage::kicker_presentation,side?1:0,side);
        s.special_move_context->prepared_strength32=std::uint16_t{0x4321};
        s.special_move_context->move_cost43f=std::uint16_t{999};
        s.special_move_context->defense_effect445=std::uint8_t{37};
        auto out=f.advance(s,ack());
        require(out.state.original_penalty->stage==Stage::action_menu && out.state.special_move_context &&
            !out.state.special_move_context->prepared_strength32 &&
            out.state.special_move_context->move_cost43f==999 && out.state.special_move_context->defense_effect445==37,
            "C600 retained an unmodeled UI32 value or discarded independently known aliases");
        s=f.advance(out.state,buttons(side?8:2)).state;
        auto confirm=buttons(128);confirm.observed.selector_random=std::array<std::uint8_t,2>{250,0};
        out=f.advance(s,confirm);
        require(bool(out.state.special_move_context->prepared_strength32)==!side,
            "HOME D717 did not establish32 or AWAY selector13 invented a stat-loader write");
        (void)roundtrip(out.state);
    }
}
void inactive442_accepts_the_full_observed_byte_domain_through_pk() {
    const Fixture f;auto source=base();source.recovery->opposing_player=255;
    const auto entered=begin_classic_original_penalty_session(source,entry());
    require(entered.recovery->opposing_player==255,"PK entry interpreted inactive442 as a selectable field ID");
    (void)roundtrip(entered);
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        auto s=typed(Stage::actions_selected,side?1:0,side);s.recovery->opposing_player=255;
        ClassicOriginalPenaltyInput input{};input.observed.attack_random=std::array<std::uint8_t,2>{0,0};
        input.observed.comparison_random=std::array<std::uint8_t,2>{0,0};
        auto out=f.advance(s,input);require(out.state.recovery->opposing_player==255,"Numeric PK changed inactive442255");
        s=roundtrip(out.state);out=f.advance(s,ack());
        require(out.state.recovery->opposing_player==255,"PK ACK narrowed or rewrote inactive442255");
        (void)roundtrip(out.state);
    }
}
void c600_clears_ball_mode_and_auxiliary_without_clearing_flash_or_opponent() {
    const Fixture f;
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        auto s=typed(Stage::kicker_presentation,side?1:0,side);
        s.current.clock.ball_mode=129;s.action->auxiliary=9;s.action->flash_counter=91;
        s.recovery->opposing_player=255;
        const auto out=f.advance(s,ack(side?0:64));
        require(out.state.original_penalty->stage==Stage::action_menu && out.state.current.clock.ball_mode==0 &&
            out.state.action->auxiliary==0 && out.state.action->cursor==0 &&
            out.state.action->flash_counter==91 && out.state.recovery->opposing_player==255,
            "C600 omitted D575/D578 clears or invented a flash/opposing-player clear");
        require(s.current.clock.ball_mode==129 && s.action->auxiliary==9 && s.action->flash_counter==91 &&
            s.recovery->opposing_player==255,"C600 dirty-entry operation mutated its source");
        (void)roundtrip(out.state);
    }
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]={
        {"entry_knownness",entry_requires_actual_tally_knowledge_and_preserves_prior_bytes},
        {"order_menu",order_requires_real_confirmations_and_keeps_unknown_inactive_slots_unknown},
        {"setup",setup_occurs_after_order_and_clears_only_counter_and_keeper_seven_ten},
        {"opening_kicker",opening_and_kicker_selection_use_distinct_physical_owners},
        {"home_inspection",home_choice_inspects_without_debit_and_clears_only_count430},
        {"away_choice",away_keeper_choice_does_not_run_home_catalog_count_store},
        {"numeric",numeric_duel_debits_once_and_preserves_clock_xp_and_regulation_score},
        {"ack_credit",result_ack_credit_and_round_decision_are_separate_once_only_stages},
        {"terminal",terminal_keeps_last_pair_then_merges_once_before_final_presentation},
        {"malformed",missing_observations_and_corrupt_active_domains_reject_atomically},
        {"distance_history",distance_is_explicit_and_inactive_history_is_not_an_active_adapter},
        {"display_owners",display469_and_parameter8e_have_distinct_physical_owners},
        {"order_ui",order_ui_uses_the_last_unselected_stat_actor_and_only_its_display_byte},
        {"inactive442",numeric_duel_preserves_inactive_opposing_player_history},
        {"menu_ui32",c600_ui_retires_only_unrepresented_strength_until_an_owning_loader},
        {"inactive442_byte",inactive442_accepts_the_full_observed_byte_domain_through_pk},
        {"c600_dirty_entry",c600_clears_ball_mode_and_auxiliary_without_clearing_flash_or_opponent}};
    unsigned failures=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& error){++failures;std::cerr<<"FAIL "<<test.first<<": "<<error.what()<<'\n';}
    return failures?1:0;
}
