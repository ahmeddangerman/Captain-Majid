#include "captain/classic_direct_keeper_session.hpp"
#include "captain/classic_field_attack_choice.hpp"
#include "captain/classic_control_history.hpp"
#include "captain/control_tick.hpp"
#include "captain/defender_selection.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/special_move_phase.hpp"
#include <array>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
using Phase=FieldSessionPhase;
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
template<class F>void rejects(F operation) {
    bool failed=false;try{operation();}catch(const std::invalid_argument&){failed=true;}
    require(failed,"Unsupported direct-keeper source or unfinished operation was accepted");
}
std::string bytes(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
PhaseSessionState fixture(std::uint8_t side=11,std::uint8_t slot=4,
    std::uint8_t x=52,std::uint8_t y=124) {
    PhaseSessionState s{};s.phase=Phase::goal_area_action;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{4,1,197,255,3,169,155,0xbabe};
    s.recovery=RecoveryContext{7,128,129,2,5,219};
    s.control=ControlContext{10,static_cast<std::uint8_t>(side?0:64),3,77,65535,7,83};
    s.scheduling=SchedulingContext{5,1,0,{250,0,11,255,83}};
    s.experience=ExperienceState{};s.experience->totals[0]=1234;s.experience->totals[10]=0x012b;
    s.score=MatchScoreContext{2,1,199};s.keeper_menu_action=std::uint8_t{197};
    s.area_defender_cursor=216;s.area_sequence_result=93;s.saved_ball_flight_flag=1;
    s.keeper_area=KeeperAreaContext{255};s.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,80};
    s.area_defense=KeeperAreaDefenseContext{};s.area_defense->actions={4,3,255,244};
    s.area_defense->subtypes={255,128,127,0};s.area_defense->blink=197;s.area_defense->pressed=128;
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={4,3,255,244,6};
    s.human_defense_choices->subtypes={255,128,127,0,83};
    s.special_move_context=SpecialMoveSessionContext{};auto& c=*s.special_move_context;
    c.story_stage2b=std::uint8_t{3};c.flags448=std::uint8_t{128};c.cursor622=std::uint8_t{255};
    c.defense_effect445=std::uint8_t{169};c.defense_subtype43e=std::uint8_t{255};
    c.move_cost43f=std::uint16_t{0xbeef};c.prepared_strength32=std::uint16_t{0x1234};
    auto& f=s.current.field;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+slot);
    f.ball_x=x;f.ball_y=y;f.ball_cell=field_cell_at(x,y);f.random_first=173;f.random_second=211;
    for(auto& p:f.roster)p={2,0,440};for(auto& p:f.motion){p.x=112u<<8;p.y=132u<<8;}
    auto& owner=f.motion[field_motion_index(f.ball_owner)];
    owner.x=static_cast<std::uint16_t>((unsigned(x)<<8)|17u);
    owner.y=static_cast<std::uint16_t>((unsigned(y)<<8)|211u);
    f.keepers[side?1:0].stun=6;f.keepers[side?0:1].stun=0;
    s.current.clock={132,0,0,0,0};return s;
}
void source_is_valid(const PhaseSessionState& s) {
    require(is_saved_classic_control(s) && control_keeper_challenge_available(s.current.field),
        "Synthetic parent does not represent the real E27D goal-box boundary");
    validate_saved_classic_control(s);validate_phase_session(s);
}
PhaseSessionState expected_prefix(const PhaseSessionState& source) {
    auto s=source;s.phase=Phase::direct_keeper_entry;s.action->menu_route=3;
    s.current.field.selected_defenders=1;
    const auto keeper=static_cast<std::uint8_t>(s.current.field.side^11u);
    s.scheduling->selected_ids[0]=keeper;s.recovery->opposing_player=keeper;
    if(s.keeper_area) {
        if(!s.special_move_context)s.special_move_context=SpecialMoveSessionContext{};
        s.special_move_context->retained_area_counter61a=s.keeper_area->selection_counter;
        s.keeper_area.reset();
    }
    s.area_ai_target.reset();return s;
}
PhaseSessionState begin_checked(const PhaseSessionState& source) {
    source_is_valid(source);const auto before=bytes(source);const auto out=begin_classic_direct_keeper(source);
    require(is_saved_classic_direct_keeper(out),"Actual86F6 output has no saved direct-keeper owner");
    validate_saved_classic_direct_keeper(out);validate_phase_session(out);
    require(bytes(out)==bytes(expected_prefix(source)) && bytes(source)==before,
        "86F6 changed more than its actual prefix stores and logical ownership transfer");
    return out;
}
PhaseSessionState codecs_and_constructor(const PhaseSessionState& s) {
    const auto raw=bytes(s);std::istringstream in(raw,std::ios::binary);
    auto config=std::make_unique<MatchConfig>();config->initial=load_phase_session(in);
    require(bytes(*config->initial)==raw,"CMJSESSION changed direct-keeper raw history or knownness");
    config->mode=MatchTimingMode::original_backed;
    config->random_values_known=true;config->retained_defense_action=s.keeper_menu_action;
    config->ball_fraction=MatchBallFraction{17,211};
    auto content=std::make_unique<MatchContent>();content->data=ShotContent{};
    auto made=std::make_unique<MatchStepResult>(create_match(*config,*content));
    config.reset();content.reset();
    require(!made->unsupported,"Public constructor rejected an independently valid direct-keeper prefix");
    MatchContentIdentity identity{{67}};std::ostringstream saved(std::ios::binary);write_match_save(saved,made->state,identity);
    made.reset();
    std::istringstream saved_input(saved.str(),std::ios::binary);
    const auto loaded=std::make_unique<MatchRuntimeState>(load_match_save(saved_input,identity));
    std::ostringstream again(std::ios::binary);write_match_save(again,*loaded,identity);
    require(saved.str()==again.str() && bytes(loaded->session)==raw && loaded->retained_defense_action==s.keeper_menu_action &&
        loaded->ball_fraction && loaded->ball_fraction->x==17 && loaded->ball_fraction->y==211,
        "CMJMATCH lost independent043D/fractions or rewrote the route3 prefix");
    return loaded->session;
}
void classifier_selects_saved_prefix_without_capturing_legacy_or_other_domains() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        const auto parent=fixture(side,4,static_cast<std::uint8_t>(side?52:204));source_is_valid(parent);
        auto s=expected_prefix(parent);require(is_saved_classic_direct_keeper(s),"General611 prefix lacks its LIFE owner");
        validate_saved_classic_direct_keeper(s);s.lifecycle.reset();
        require(!is_saved_classic_direct_keeper(s),"Legacy direct-GK fixture acquired the new LIFE owner");
        s=parent;require(!is_saved_classic_direct_keeper(s),"Prefix owner captured pre86F6 phase16");
        s=expected_prefix(parent);s.phase=Phase::direct_keeper_prepared;
        require(!is_saved_classic_direct_keeper(s),"First-slice classifier captured unproved execution508");
        s=expected_prefix(parent);s.action.reset();require(!is_saved_classic_direct_keeper(s),"Missing action acquired prefix ownership");
    }
}
void prefix_is_general_for_both_sides_players_and_goalbox_edges() {
    const std::array<std::uint8_t,3> xs{{196,200,204}},ys{{116,127,139}};
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(std::uint8_t slot=1;slot<=10;++slot)
    for(unsigned n=0;n<xs.size();++n) {
        const auto x=side?static_cast<std::uint8_t>(0u-xs[n]):xs[n];auto s=fixture(side,slot,x,ys[n]);
        s.current.clock.remaining=static_cast<std::uint16_t>(91u+slot);s.lifecycle->opponent2b=std::uint8_t{4};
        s.special_move_context->story_stage2b=std::uint8_t{4};s.experience->opponent_stage=1;
        s.current.field.roster[s.current.field.ball_owner].type=static_cast<std::uint8_t>(slot+2u);
        const auto out=begin_checked(s);
        require(out.scheduling->selected_ids[0]==(side^11u) && out.recovery->opposing_player==(side^11u) &&
            out.current.field.selected_defenders==1 && out.action->menu_route==3,
            "Prefix selected a sampled keeper/side/actor instead of actual CD77 side arithmetic");
    }
}
void prefix_preserves_all_inactive_physical_history_and_both_codecs() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        const auto s=fixture(side,7,static_cast<std::uint8_t>(side?56:200));const auto out=codecs_and_constructor(begin_checked(s));
        require(out.scheduling->selected_ids==std::array<std::uint8_t,5>{static_cast<std::uint8_t>(side^11u),0,11,255,83} &&
            out.human_defense_choices->actions==s.human_defense_choices->actions &&
            out.human_defense_choices->subtypes==s.human_defense_choices->subtypes && out.keeper_menu_action==197 &&
            out.area_defense->blink==197 && out.area_defense->pressed==128 && out.area_defender_cursor==216 &&
            out.area_sequence_result==93 && out.recovery->ball_variant==2 && out.special_move_context->defense_subtype43e==255,
            "Before C600, prefix cleared unread601/HDC/043D/43E/616/612/44E or physical620/61E");
    }
}
void cd77_prefix_preserves_known_zero_nonzero_and_absent_semantic32() {
    for(unsigned known=0;known<3;++known) {
        auto s=fixture();if(!known)s.special_move_context->prepared_strength32.reset();
        else s.special_move_context->prepared_strength32=static_cast<std::uint16_t>(known==1?0:0x7abc);
        const auto out=codecs_and_constructor(begin_checked(s));
        require(out.special_move_context->prepared_strength32==s.special_move_context->prepared_strength32 &&
            out.special_move_context->move_cost43f==0xbeef && out.action->power==0xbabe &&
            out.action->move_effect==169 && out.action->move_flags==155 && out.current.field.roster[15].stamina==440,
            "CD77/86F6 inferred a32 writer, energy charge, attack power/effect or cost");
    }
}
void partial_unknown_choices_and_counter_owner_absence_remain_distinct() {
    for(unsigned view=0;view<4;++view)for(unsigned counter=0;counter<5;++counter) {
        auto s=fixture();if(view==1)s.human_defense_choices.reset();
        if(view==2)s.area_defense.reset();if(view==3){s.human_defense_choices.reset();s.area_defense.reset();}
        if(counter) {
            s.keeper_area.reset();
            if(counter<4)s.special_move_context->retained_area_counter61a=
                static_cast<std::uint8_t>(counter==1?0:counter==2?93:255);
        }
        const auto out=codecs_and_constructor(begin_checked(s));
        require(bool(out.human_defense_choices)==bool(s.human_defense_choices) && bool(out.area_defense)==bool(s.area_defense) &&
            !out.keeper_area && out.special_move_context->retained_area_counter61a==
                (counter?s.special_move_context->retained_area_counter61a:std::optional<std::uint8_t>{std::uint8_t{255}}),
            "Prefix fabricated an unknown fifth choice/counter or retained duplicate61A owners");
    }
    auto sparse=fixture();sparse.keeper_area.reset();sparse.area_ai_target.reset();sparse.special_move_context.reset();
    const auto out=codecs_and_constructor(begin_checked(sparse));
    require(!out.special_move_context,"Prefix invented an absent semantic32/43E/61A context");
}
void validator_rejects_bad_prefix_and_active_contexts_without_reading_raw_tails() {
    const auto parent=fixture();source_is_valid(parent);const auto good=expected_prefix(parent);
    validate_saved_classic_direct_keeper(good);auto bad=good;bad.current.field.selected_defenders=0;
    rejects([&]{validate_saved_classic_direct_keeper(bad);});
    bad=good;bad.scheduling->selected_ids[0]=11;rejects([&]{validate_saved_classic_direct_keeper(bad);});
    bad=good;bad.recovery->opposing_player=11;rejects([&]{validate_saved_classic_direct_keeper(bad);});
    bad=good;bad.action->menu_route=1;rejects([&]{validate_saved_classic_direct_keeper(bad);});
    bad=good;bad.keeper_area=KeeperAreaContext{255};rejects([&]{validate_saved_classic_direct_keeper(bad);});
    bad=good;bad.human_defense_choices->subtypes[0]=static_cast<std::uint8_t>(bad.human_defense_choices->subtypes[0]^1u);
    rejects([&]{validate_saved_classic_direct_keeper(bad);});
    bad=good;bad.sampled_field_pass=SampledFieldPassContext{};rejects([&]{validate_saved_classic_direct_keeper(bad);});
    bad=good;bad.ball_trajectory=BallTrajectoryContext{};rejects([&]{validate_saved_classic_direct_keeper(bad);});
    bad=good;bad.special_move_context->menu=SpecialMoveMenuState{};rejects([&]{validate_saved_classic_direct_keeper(bad);});
    require(bytes(good)==bytes(expected_prefix(parent)),"Independent validation mutated its valid source");
}
void begin_rejects_wrong_geometry_stun_active_domains_and_replay_atomically() {
    const auto parent=fixture();source_is_valid(parent);const auto before=bytes(parent);
    auto bad=parent;bad.current.field.keepers[0].stun=1;rejects([&]{(void)begin_classic_direct_keeper(bad);});
    bad=parent;bad.current.field.ball_x=61;bad.current.field.ball_cell=field_cell_at(61,bad.current.field.ball_y);
    rejects([&]{(void)begin_classic_direct_keeper(bad);});
    bad=parent;bad.current.field.ball_y=140;bad.current.field.ball_cell=field_cell_at(bad.current.field.ball_x,140);
    rejects([&]{(void)begin_classic_direct_keeper(bad);});
    bad=parent;bad.special_move_context->retained_area_counter61a=std::uint8_t{255};
    rejects([&]{(void)begin_classic_direct_keeper(bad);});
    bad=parent;bad.shot_flight=ShotFlightContext{};rejects([&]{(void)begin_classic_direct_keeper(bad);});
    bad=parent;bad.lifecycle.reset();rejects([&]{(void)begin_classic_direct_keeper(bad);});
    bad=parent;bad.current.clock.script_flags=128;rejects([&]{(void)begin_classic_direct_keeper(bad);});
    const auto out=begin_checked(parent);const auto prefix=bytes(out);
    rejects([&]{(void)begin_classic_direct_keeper(out);});
    require(bytes(parent)==before && bytes(out)==prefix,"Failed/repeated prefix changed a valid input snapshot");
}
void unproved_selector_menu_and_poll_stay_explicitly_unsupported() {
    const auto parent=fixture();source_is_valid(parent);const auto s=expected_prefix(parent);
    // Missing provider data and a menu/poll event before its own boundary
    // remain errors after the selector/menu implementation is added.
    rejects([&]{(void)choose_classic_direct_keeper_ai(s,ShotContent{});});
    rejects([&]{(void)open_classic_direct_keeper_menu(s,ClassicDirectKeeperMenuContent{},FieldEncounterPresentation{});});
    rejects([&]{(void)poll_classic_direct_keeper_menu(s,128,ShotContent{});});
    require(parent.phase==Phase::goal_area_action && s.phase==Phase::direct_keeper_entry &&
        s.action->action==parent.action->action && s.recovery->attack_subtype==parent.recovery->attack_subtype,
        "Unproved UI/AI placeholders changed phase or injected a chosen outcome");
}
ShotContent chooser_content(std::uint8_t candidate=1,bool with_catalog=true) {
    ShotContent c{};c.ai_field_choice=AiFieldChoiceContent{};c.ai_field_choice->rows.resize(2);
    c.ai_field_choice->rows[0].fill(static_cast<std::uint8_t>(candidate*17u));
    c.ai_field_choice->rows[1].fill(51);
    for(unsigned n=0;n<c.ai_field_choice->low_x_categories.size();++n)
        c.ai_field_choice->low_x_categories[n]={static_cast<std::uint8_t>(n),4};
    c.ai_field_choice->profile_rows.fill(0);c.ai_field_choice->profile_rows[36]=1;
    c.ai_field_choice->recipient_profile_rows.fill(0);
    c.ai_field_choice->empty_pass_options=std::array<std::uint8_t,118>{};c.ai_field_choice->empty_pass_options->fill(1);
    c.ai_field_choice->empty_action2_options=std::array<std::uint8_t,118>{};c.ai_field_choice->empty_action2_options->fill(1);
    c.field_encounter_one_two_options=std::array<std::uint8_t,118>{};c.field_encounter_one_two_options->fill(1);
    c.ai_area_choice=AiAreaChoiceContent{};c.ai_area_choice->recipient_rows.resize(1);
    c.ai_area_choice->recipient_rows[0].fill(24); // Synthetic preferred field ID16, strategy0.
    c.field_players.generic_slot_offsets.fill(0);c.field_players.team_types={35};
    c.goalkeepers.generic_slot_offsets.fill(0);c.goalkeepers.team_types={35};
    auto keeper=std::make_shared<AiKeeperContent>();keeper->team_id=3;
    keeper->rows[0].fill(86); // Synthetic packed5/6 alternation, not a ROM row.
    c.ai_keeper_choice=keeper;
    if(with_catalog) {
        auto rules=std::make_shared<SpecialMoveContent>();rules->predicates={29,41,4,0,3,8};
        rules->dispatch={{0,1,2,3},{4,5,6},127,0};rules->home_keeper.action=2;
        rules->types[0].first_slot_kind=SpecialMoveFirstSlotKind::field_shot_list;
        validate_special_move_content(*rules);c.special_moves=rules;
    }
    return c;
}
PhaseSessionState choice_source(std::uint8_t side=11) {
    auto s=fixture(side,7,static_cast<std::uint8_t>(side?52:204));s.recovery->ball_variant=0;
    s.current.field.roster[side?s.current.field.ball_owner:std::uint8_t{11}]={0,13,64};
    auto& recipient=s.current.field.motion[field_motion_index(16)];
    recipient.x=static_cast<std::uint16_t>((100u<<8)|29u);recipient.y=static_cast<std::uint16_t>((124u<<8)|31u);
    return begin_checked(s);
}
void choice_is(const ClassicFieldAttackChoice& got,std::uint8_t action,std::uint8_t subtype,std::uint8_t random,
    std::optional<std::uint8_t> recipient={},std::optional<std::uint8_t> cell={}) {
    require(got.action==action && got.raw_subtype==subtype && got.random_first==random &&
        got.recipient==recipient && got.cell==cell,"Common field chooser lost final-action/subtype/target or returned E2 law");
}
PhaseSessionState expected_choice(PhaseSessionState s,std::uint8_t action,std::uint8_t subtype,
    std::optional<std::uint8_t> recipient={},std::optional<std::uint8_t> cell={}) {
    s.phase=Phase::direct_keeper_menu_pending;
    if(s.current.field.side) {
        s.action->action=action;s.recovery->attack_subtype=subtype;s.area_ai_target.reset();
        if(recipient && cell)s.area_ai_target=PhaseSessionState::AreaAiTarget{*recipient,*cell,0};
    } else {
        s.keeper_menu_action=action;s.special_move_context->defense_subtype43e=subtype;
        if(s.human_defense_choices){s.human_defense_choices->actions[0]=action;s.human_defense_choices->subtypes[0]=subtype;}
        if(s.area_defense){s.area_defense->actions[0]=action;s.area_defense->subtypes[0]=subtype;}
    }
    return s;
}
PhaseSessionState choose_checked(const PhaseSessionState& s,const ShotContent& c,const PhaseSessionState& expected) {
    validate_phase_session(s);const auto before=bytes(s);const auto out=choose_classic_direct_keeper_ai(s,c);
    validate_saved_classic_direct_keeper(out);validate_phase_session(out);
    require(bytes(out)==bytes(expected) && bytes(s)==before,"Selector2 changed unrelated state, physical role ownership or its source");
    return codecs_and_constructor(out);
}
void common_field_law_preserves_catalog_order_route_and_candidate_final_mapping() {
    const auto s=std::make_unique<PhaseSessionState>(choice_source());const auto before=bytes(*s);
    auto c=std::make_unique<ShotContent>();
    for(const auto candidate:{std::uint8_t{0},std::uint8_t{1},std::uint8_t{3},std::uint8_t{5},std::uint8_t{6}}) {
        *c=chooser_content(candidate);const auto got=choose_classic_field_attack(*s,*c);
        choice_is(got,candidate==3?std::uint8_t{2}:std::uint8_t{0},
            candidate>=5?static_cast<std::uint8_t>(candidate+7u):std::uint8_t{0},s->current.field.random_first);
    }
    *c=chooser_content(3);auto rules=std::make_shared<SpecialMoveContent>(*c->special_moves);
    rules->types[0].slots[2]={{9,{},SpecialMovePredicateKind::route_story_or_flag448,{}},
        {11,{},SpecialMovePredicateKind::always,{}}};c->special_moves=rules;
    choice_is(choose_classic_field_attack(*s,*c),2,9,s->current.field.random_first);
    auto alt=std::make_unique<PhaseSessionState>(*s);alt->phase=Phase::control_ready;alt->action->menu_route=0;alt->current.field.selected_defenders=0;
    validate_phase_session(*alt);const auto low_before=bytes(*alt);
    choice_is(choose_classic_field_attack(*alt,*c),2,11,alt->current.field.random_first);
    require(bytes(*alt)==low_before,"Value-only common chooser wrote phase/route/power/energy or input history");
    *alt=*s;alt->current.field.random_first=0;alt->recovery->ball_variant=2;*c=chooser_content(0);
    rules=std::make_shared<SpecialMoveContent>(*c->special_moves);rules->types[0].slots[0]={{7,{},SpecialMovePredicateKind::always,{}}};
    c->special_moves=rules;validate_phase_session(*alt);
    choice_is(choose_classic_field_attack(*alt,*c),0,2,0);alt->current.field.random_first=32;
    choice_is(choose_classic_field_attack(*alt,*c),0,7,32);
    require(bytes(*s)==before,"Value-only common chooser mutated input history");
}
void common_field_law_handles_targets_fallbacks_types_and_legacy_catalog_absence() {
    auto s=choice_source();auto c=chooser_content(2);const auto target=field_cell_at(100,124);
    choice_is(choose_classic_field_attack(s,c),1,0,s.current.field.random_first,std::uint8_t{16},target);
    auto alternative=s;alternative.current.field.roster[alternative.current.field.ball_owner]={35,13,0x2480};
    validate_phase_session(alternative);choice_is(choose_classic_field_attack(alternative,c),2,0,alternative.current.field.random_first);
    auto fallback=s;fallback.phase=Phase::control_ready;fallback.current.field.selected_defenders=0;
    fallback.current.field.ball_x=116;fallback.current.field.ball_cell=field_cell_at(116,124);fallback.current.field.random_first=6;
    c.ai_area_choice->recipient_rows[0].fill(25);auto& receiver=fallback.current.field.motion[field_motion_index(16)];receiver.x=150u<<8;
    auto rules=std::make_shared<SpecialMoveContent>(*c.special_moves);rules->types[0].slots[2]={{9,{},SpecialMovePredicateKind::always,{}}};
    c.special_moves=rules;validate_phase_session(fallback);
    choice_is(choose_classic_field_attack(fallback,c),2,0,131); // Failed retry skips the dribble catalog.
    auto one_two=s;auto& partner=one_two.current.field.motion[field_motion_index(12)];partner.x=60u<<8;partner.y=124u<<8;
    c=chooser_content(4);choice_is(choose_classic_field_attack(one_two,c),3,0,one_two.current.field.random_first,
        std::uint8_t{12},field_cell_at(60,124));
    rules=std::make_shared<SpecialMoveContent>(*c.special_moves);rules->types[0].slots[3]={{5,{},SpecialMovePredicateKind::always,{}}};
    c.special_moves=rules;choice_is(choose_classic_field_attack(one_two,c),3,5,one_two.current.field.random_first);
    for(const auto candidate:{std::uint8_t{1},std::uint8_t{2},std::uint8_t{3},std::uint8_t{4}}) {
        c=chooser_content(candidate,false);const auto got=choose_classic_field_attack(one_two,c);
        if(candidate==2)choice_is(got,1,0,one_two.current.field.random_first,std::uint8_t{16},target);
        else if(candidate==4)choice_is(got,3,0,one_two.current.field.random_first,std::uint8_t{12},field_cell_at(60,124));
        else choice_is(got,candidate==1?std::uint8_t{0}:std::uint8_t{2},0,one_two.current.field.random_first);
    }
}
void home_selector_writes_gk_and_slot0_only_preserving_attacker_and_known32() {
    const auto c=chooser_content();
    for(unsigned n=0;n<8;++n)for(unsigned view=0;view<3;++view) {
        auto s=choice_source(0);s.current.field.random_first=static_cast<std::uint8_t>(n);
        if(view==1)s.human_defense_choices.reset();if(view==2)s.area_defense.reset();
        const auto action=static_cast<std::uint8_t>((n&1u)?6:5);
        const auto out=choose_checked(s,c,expected_choice(s,action,0));
        require(out.keeper_menu_action==action && out.action->action==4 && out.recovery->attack_subtype==128 &&
            out.special_move_context->prepared_strength32==0x1234 && out.area_defender_cursor==216 && out.area_sequence_result==93,
            "Home selector2 replaced inactive attacker history, retired32 early or performed an outcome tail");
    }
}
void away_selector_uses_field_provider_and_records_only_a_real_pass_target() {
    for(const auto candidate:{std::uint8_t{1},std::uint8_t{2},std::uint8_t{3}}) {
        auto s=choice_source();auto c=chooser_content(candidate);c.ai_goal_area_choice=AiGoalAreaChoiceContent{};
        c.ai_goal_area_choice->rows.resize(1);c.ai_goal_area_choice->rows[0].fill(119); // Wrong +5 provider is poisoned.
        const auto action=candidate==1?std::uint8_t{0}:candidate==2?std::uint8_t{1}:std::uint8_t{2};
        const auto expected=candidate==2?expected_choice(s,action,0,std::uint8_t{16},field_cell_at(100,124)):expected_choice(s,action,0);
        const auto out=choose_checked(s,c,expected);
        require(out.keeper_menu_action==197 && out.human_defense_choices->actions==s.human_defense_choices->actions &&
            out.human_defense_choices->subtypes==s.human_defense_choices->subtypes && out.action->menu_route==3 &&
            out.special_move_context->prepared_strength32==0x1234 && bool(out.area_ai_target)==(candidate==2),
            "Away selector used goal-area rows, rewrote GK/HDC, invented target0 or altered semantic32");
    }
}
void selector_and_common_helper_reject_missing_providers_and_unrepresentable_histories_atomically() {
    const auto away=choice_source();const auto home=choice_source(0);const auto a=bytes(away),h=bytes(home);
    auto c=chooser_content();c.ai_field_choice.reset();rejects([&]{(void)choose_classic_field_attack(away,c);});
    rejects([&]{(void)choose_classic_direct_keeper_ai(away,c);});
    c=chooser_content();c.ai_area_choice.reset();rejects([&]{(void)choose_classic_field_attack(away,c);});
    c=chooser_content(9);rejects([&]{(void)choose_classic_field_attack(away,c);});
    c=chooser_content();c.field_players.team_types.clear();rejects([&]{(void)choose_classic_direct_keeper_ai(away,c);});
    c=chooser_content();c.ai_keeper_choice.reset();rejects([&]{(void)choose_classic_direct_keeper_ai(home,c);});
    auto unknown=home;unknown.human_defense_choices.reset();unknown.area_defense.reset();validate_phase_session(unknown);
    const auto unknown_before=bytes(unknown);c=chooser_content();rejects([&]{(void)choose_classic_direct_keeper_ai(unknown,c);});
    auto bad=home;bad.current.field.roster[11].type=0;c.goalkeepers.team_types.clear();validate_phase_session(bad);
    rejects([&]{(void)choose_classic_direct_keeper_ai(bad,c);}); // Missing generic GK profile rejects atomically.
    require(bytes(away)==a && bytes(home)==h && bytes(unknown)==unknown_before,
        "Rejected selector/helper changed input or fabricated unknown partial HDC bytes");
}
PhaseSessionState menu_source(std::uint8_t side) {
    const auto s=choice_source(side);return expected_choice(s,static_cast<std::uint8_t>(side?0:5),0);
}
ClassicDirectKeeperMenuContent menu_content() {
    ClassicDirectKeeperMenuContent c{};c.actions.titles[3]=41;c.actions.backgrounds[3]=42;
    c.human_keeper_labels=std::array<std::uint8_t,2>{53,54};return c;
}
FieldEncounterPresentation menu_observation(std::uint8_t facing=0,std::uint8_t motion=0,std::uint8_t display=1) {
    FieldEncounterPresentation p{};p.facing=facing;p.motion=motion;p.display_flags=display;return p;
}
PhaseSessionState expected_menu(PhaseSessionState s,const FieldEncounterPresentation& p) {
    s.phase=Phase::human_action_menu;s.current.clock.ball_mode=0;s.action->auxiliary=0;s.action->cursor=0;
    s.control->display_parameter=0;s.control->facing=p.facing;s.control->motion_requested=p.motion;
    if(p.display_flags)s.experience->totals[10]=static_cast<std::uint16_t>((s.experience->totals[10]&255u)|(unsigned(*p.display_flags)<<8));
    s.special_move_context->prepared_strength32.reset();
    if(s.current.field.side)s.special_move_context->defense_subtype43e=std::uint8_t{0};return s;
}
void menu_requests(const ActionMenuResult& out,const ClassicDirectKeeperMenuContent& c) {
    require(out.presentation.size()==4 && !out.confirmed && !out.special_cursor && !out.special_cursor_y,
        "Menu opener omitted a proved request, confirmed early or fabricated chooser/render work");
    const auto labels=out.state.current.field.side?*c.human_keeper_labels:
        std::array<std::uint8_t,2>{c.actions.titles[3],c.actions.backgrounds[3]};
    const std::array<ControlPresentationKind,4> kinds{ControlPresentationKind::script,ControlPresentationKind::clear_overlay,
        ControlPresentationKind::display,ControlPresentationKind::display};
    const std::array<std::uint8_t,4> ids{49,0,labels[0],labels[1]};
    for(unsigned n=0;n<ids.size();++n)require(out.presentation[n].kind==kinds[n] && out.presentation[n].id==ids[n] &&
        !out.presentation[n].slot,"Direct menu changed49/clear/title/background ordering or aliased the two label providers");
}
void independently_constructed_ai_return_and_menu_boundaries_validate_and_roundtrip() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        const auto s=menu_source(side);require(is_saved_classic_direct_keeper(s),"Actual selector2 return612 lacks a saved owner");
        validate_saved_classic_direct_keeper(s);(void)codecs_and_constructor(s);
        const auto menu=expected_menu(s,menu_observation());
        require(is_saved_classic_direct_keeper(menu),"Route3 first human menu18 lacks a general saved owner");
        validate_saved_classic_direct_keeper(menu);(void)codecs_and_constructor(menu);
    }
}
void home_menu_preserves_old_attacker_action_and_retires32_only_at_actual_ui() {
    auto s=menu_source(0);validate_phase_session(s);const auto before=bytes(s);auto c=menu_content();c.human_keeper_labels.reset();
    for(const auto& p:{menu_observation(),menu_observation(64,73,161)}) {
        const auto out=open_classic_direct_keeper_menu(s,c,p);menu_requests(out,c);
        require(bytes(out.state)==bytes(expected_menu(s,p)) && bytes(s)==before,
            "Home C600 changed old43B4/C128, HDC/61F/620/616/612/61A or failed explicit presentation/32 retirement");
        (void)codecs_and_constructor(out.state);
    }
}
void away_menu_clears_only_actual43e_cursor_and_uses_separate_keeper_labels() {
    auto s=menu_source(11);s.current.field.keepers[0].penalty=200;validate_phase_session(s);
    const auto before=bytes(s);const auto c=menu_content();const auto p=menu_observation();
    const auto out=open_classic_direct_keeper_menu(s,c,p);menu_requests(out,c);
    require(bytes(out.state)==bytes(expected_menu(s,p)) && bytes(s)==before && out.state.keeper_menu_action==197 &&
        out.state.special_move_context->defense_subtype43e==0 && out.state.area_defense->pressed==128 &&
        out.state.area_defense->blink==197 && !out.state.special_move_context->prepared_strength32,
        "Away C600 cleared043D/old input cache, inferred prepared32 or used route0 low-guts65");
    (void)codecs_and_constructor(out.state);
}
void menu_rejects_missing_or_unused_observations_content_and_replay_atomically() {
    const auto s=menu_source(11);validate_phase_session(s);const auto before=bytes(s);auto c=menu_content();
    rejects([&]{(void)open_classic_direct_keeper_menu(s,c);});
    auto p=menu_observation();p.facing=1;rejects([&]{(void)open_classic_direct_keeper_menu(s,c,p);});
    p=menu_observation();p.effect_random_first=std::uint8_t{0};rejects([&]{(void)open_classic_direct_keeper_menu(s,c,p);});
    p=menu_observation();p.result_effect_random_first=std::array<std::uint8_t,2>{0,0};
    rejects([&]{(void)open_classic_direct_keeper_menu(s,c,p);});
    c.human_keeper_labels.reset();rejects([&]{(void)open_classic_direct_keeper_menu(s,c,menu_observation());});
    c=menu_content();const auto menu=expected_menu(s,menu_observation());validate_phase_session(menu);const auto raw=bytes(menu);
    rejects([&]{(void)open_classic_direct_keeper_menu(menu,c,menu_observation());});
    rejects([&]{(void)choose_classic_direct_keeper_ai(menu,chooser_content());});
    rejects([&]{(void)poll_classic_direct_keeper_menu(menu,128,ShotContent{});});
    require(bytes(s)==before && bytes(menu)==raw,"Failed/replayed presentation wrote partial UI state, history or power");
}
ShotContent poll_content() {
    ShotContent c{};c.action_menu=ActionMenuContent{};
    for(auto& row:c.action_menu->directions)row.fill(3);
    c.action_menu->directions[3]={0,1,255,2};c.action_menu->directions[5]={1,1,1,1};
    c.action_menu->icons.fill(97);c.action_menu->icons[0]=17;c.action_menu->icons[1]=18;c.action_menu->icons[2]=19;
    c.action_menu->keeper_directions=std::array<std::uint8_t,4>{0,0,0,0}; // Deliberately wrong route4 namespace.
    c.action_menu->keeper_icons=std::array<std::uint8_t,2>{77,78};
    c.area_defense_menu=AreaDefenseMenuContent{};
    c.area_defense_menu->home_keeper_icons=std::array<std::uint8_t,7>{21,22,23,24,25,26,27};
    c.direct_keeper_flow=ClassicDirectKeeperFlowContent{};
    const std::array<std::uint8_t,4> cuts{211,91,19,0};
    c.direct_keeper_flow->dribble_comparisons={FieldComparisonSelection{4,37,23,true,cuts},FieldComparisonSelection{5,11,7,false,cuts}};
    // Synthetic distinct choices exercise namespace and raw-type gating;
    // these are supplied provider bytes rather than a copied original row.
    c.direct_keeper_flow->human_keeper_directions=std::array<std::uint8_t,4>{5,6,255,2};
    c.direct_keeper_flow->dribble_result_thresholds=std::array<std::uint8_t,3>{200,100,0};
    validate_classic_direct_keeper_flow_content(*c.direct_keeper_flow);return c;
}
PhaseSessionState first_poll(std::uint8_t side) {
    auto s=expected_menu(menu_source(side),menu_observation());validate_phase_session(s);return s;
}
PhaseSessionState selected_poll(std::uint8_t side,std::uint8_t flash=7) {
    auto s=first_poll(side);s.action->cursor=224;s.action->flash_counter=flash;
    if(side)s.keeper_menu_action=std::uint8_t{5};else s.action->action=0;return s;
}
ActionMenuResult poll_checked(const PhaseSessionState& s,std::uint8_t pressed,const ShotContent& c,
    const PhaseSessionState& expected,bool confirmed=false,std::optional<std::uint8_t> icon={}) {
    validate_phase_session(s);const auto before=bytes(s);const auto out=poll_classic_direct_keeper_menu(s,pressed,c);
    validate_saved_classic_direct_keeper(out.state);validate_phase_session(out.state);
    require(bytes(out.state)==bytes(expected) && bytes(s)==before && out.confirmed==confirmed && !out.special_cursor && !out.special_cursor_y,
        "Menu poll changed inactive history/energy/RNG/P or failed role/cursor/confirmation ownership");
    require(out.presentation.size()==(icon?1u:0u),"Menu poll emitted a script/stat/ACK or lost an actual sprite request");
    if(icon)require(out.presentation[0].kind==ControlPresentationKind::sprite && out.presentation[0].id==*icon && !out.presentation[0].slot,
        "Menu poll used the wrong action/icon namespace or high-bit blink phase");
    (void)codecs_and_constructor(out.state);return out;
}
void home_poll_selects_data_driven_actions_and_keeps_old_subtype_until_d67c() {
    const auto s=first_poll(0);auto c=poll_content();c.direct_keeper_flow.reset();c.area_defense_menu.reset();
    const std::array<std::uint8_t,4> buttons{1,2,4,8};
    for(unsigned n=0;n<buttons.size();++n) {
        auto expected=s;const auto action=c.action_menu->directions[3][n];
        if(action==255)(void)poll_checked(s,buttons[n],c,expected);
        else {
            expected.action->action=action;expected.action->cursor=static_cast<std::uint8_t>(224u|n);expected.action->flash_counter=13;
            const auto out=poll_checked(s,buttons[n],c,expected,false,c.action_menu->icons[action]);
            require(out.state.recovery->attack_subtype==128 && out.state.keeper_menu_action==5,
                "HOME direction cleared43C before D67C or changed AI GK choice");
        }
    }
    for(const auto pressed:{std::uint8_t{0},std::uint8_t{32},std::uint8_t{64},std::uint8_t{128}})
        (void)poll_checked(s,pressed,c,s);
}
void away_poll_uses_Z_directions_and_seven_icons_without_copying_HDC() {
    const auto s=first_poll(11);const auto c=poll_content();
    for(unsigned n=0;n<3;++n) {
        auto expected=s;const auto action=(*c.direct_keeper_flow->human_keeper_directions)[n];
        if(action==255)(void)poll_checked(s,static_cast<std::uint8_t>(1u<<n),c,expected);
        else {
            expected.keeper_menu_action=action;expected.action->cursor=static_cast<std::uint8_t>(224u|n);expected.action->flash_counter=13;
            const auto out=poll_checked(s,static_cast<std::uint8_t>(1u<<n),c,expected,false,(*c.area_defense_menu->home_keeper_icons)[action]);
            require(out.state.action->action==0 && out.state.human_defense_choices->actions==s.human_defense_choices->actions &&
                out.state.human_defense_choices->subtypes==s.human_defense_choices->subtypes && out.state.area_defense->pressed==128,
                "AWAY selection overwrote AIattack/HDC or rewrote the old input cache");
        }
    }
}
void unavailable_keeper_action_ignores_direction_but_still_processes_A() {
    auto s=first_poll(11);const auto c=poll_content();
    // Raw home-GK type2 is not34: synthetic direction8's action2 is ignored.
    (void)poll_checked(s,8,c,s);(void)poll_checked(s,136,c,s);
    s=selected_poll(11);validate_phase_session(s);auto confirmed=s;confirmed.phase=Phase::attack_choice_pending;
    (void)poll_checked(s,136,c,confirmed,true); // Disallowed direction, previous selection confirms.
    (void)poll_checked(s,132,c,confirmed,true); // Reserved direction likewise preserves previous selection.
    s=first_poll(11);s.current.field.roster[0].type=34;validate_phase_session(s);auto expected=s;
    expected.keeper_menu_action=std::uint8_t{2};expected.action->cursor=227;expected.action->flash_counter=13;
    (void)poll_checked(s,8,c,expected,false,(*c.area_defense_menu->home_keeper_icons)[2]);
}
void confirmation_uses_lowest_direction_first_and_stops19_before_stats_or_ACK() {
    const auto c=poll_content();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        const auto s=first_poll(side);auto expected=s;expected.phase=Phase::attack_choice_pending;
        expected.action->cursor=static_cast<std::uint8_t>(side?128:129); // A returns before any blink initialization.
        if(side)expected.keeper_menu_action=std::uint8_t{5};else expected.action->action=1;
        (void)poll_checked(s,static_cast<std::uint8_t>(side?129:130),c,expected,true);
        const auto selected=selected_poll(side);validate_phase_session(selected);expected=selected;expected.phase=Phase::attack_choice_pending;
        (void)poll_checked(selected,192,c,expected,true); // Ordinary B has no cancellation priority over A.
    }
    auto s=first_poll(0);auto expected=s;expected.action->action=0;expected.action->cursor=224;expected.action->flash_counter=13;
    (void)poll_checked(s,9,c,expected,false,std::uint8_t{17});
    s=first_poll(11);expected=s;expected.keeper_menu_action=std::uint8_t{6};expected.action->cursor=225;expected.action->flash_counter=13;
    (void)poll_checked(s,10,c,expected,false,std::uint8_t{27});
}
void active_blink_uses_61f_and_direction_changes_reset_only_owned_bits() {
    const auto c=poll_content();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        auto s=selected_poll(side,2);validate_phase_session(s);auto expected=s;expected.action->flash_counter=1;
        auto out=poll_checked(s,0,c,expected);s=out.state;expected=s;expected.action->flash_counter=0;
        out=poll_checked(s,0,c,expected);s=out.state;expected=s;expected.action->flash_counter=13;expected.action->cursor=160;
        const auto icon=static_cast<std::uint8_t>((side?(*c.area_defense_menu->home_keeper_icons)[5]:c.action_menu->icons[0])|128u);
        (void)poll_checked(s,0,c,expected,false,icon);
        s=selected_poll(side,7);expected=s;expected.action->flash_counter=6;
        (void)poll_checked(s,64,c,expected);(void)poll_checked(s,1,c,expected);
        expected=s;expected.action->cursor=225;expected.action->flash_counter=13;
        if(side)expected.keeper_menu_action=std::uint8_t{6};else expected.action->action=1;
        (void)poll_checked(s,2,c,expected,false,side?std::optional<std::uint8_t>{std::uint8_t{27}}:std::optional<std::uint8_t>{std::uint8_t{18}});
    }
}
void selected18_and_confirmed19_validate_without_equating_away_HDC_to_new43D() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        auto s=selected_poll(side);require(is_saved_classic_direct_keeper(s),"Selected direct menu lost general ownership");
        validate_saved_classic_direct_keeper(s);(void)codecs_and_constructor(s);
        s.phase=Phase::attack_choice_pending;require(is_saved_classic_direct_keeper(s),"Confirmed direct19 lacks a general owner");
        validate_saved_classic_direct_keeper(s);(void)codecs_and_constructor(s);
        auto bad=s;bad.action->cursor=0;rejects([&]{validate_saved_classic_direct_keeper(bad);});
        bad=s;bad.action->cursor=132;rejects([&]{validate_saved_classic_direct_keeper(bad);});
        bad=s;bad.phase=Phase::human_action_menu;bad.action->cursor=64;rejects([&]{validate_saved_classic_direct_keeper(bad);});
        bad=s;bad.phase=Phase::attack_prepared;require(!is_saved_classic_direct_keeper(bad),"Polling owner captured unproved execution20");
    }
}
void polling_requires_its_role_providers_and_rejects_bad_boundaries_atomically() {
    const auto home=first_poll(0),away=first_poll(11);const auto h=bytes(home),a=bytes(away);
    auto c=poll_content();c.action_menu.reset();rejects([&]{(void)poll_classic_direct_keeper_menu(home,1,c);});
    c=poll_content();c.direct_keeper_flow->human_keeper_directions.reset();rejects([&]{(void)poll_classic_direct_keeper_menu(away,1,c);});
    c=poll_content();c.area_defense_menu->home_keeper_icons.reset();rejects([&]{(void)poll_classic_direct_keeper_menu(away,1,c);});
    c=poll_content();c.direct_keeper_flow->human_keeper_directions=std::array<std::uint8_t,4>{9,6,255,2};
    rejects([&]{(void)poll_classic_direct_keeper_menu(away,1,c);});
    c=poll_content();const auto before=menu_source(11);validate_phase_session(before);
    rejects([&]{(void)poll_classic_direct_keeper_menu(before,1,c);});
    auto done=selected_poll(0);done.phase=Phase::attack_choice_pending;validate_phase_session(done);
    rejects([&]{(void)poll_classic_direct_keeper_menu(done,1,c);});
    require(bytes(home)==h && bytes(away)==a,"Failed polling modified a valid source before rejecting");
}
ShotContent inspection_content(bool special=false) {
    auto c=chooser_content();c.field_players.ordinary.fill(0);c.field_players.skills.resize(1);
    c.field_players.skills[0][1]=4;c.field_players.skills[0][2]=9;c.field_players.skills[0][3]=15;
    for(auto& selectors:c.attack.skill_selectors)selectors={1,2,3};
    for(auto& rows:c.attack.moves)rows.resize(4);
    for(unsigned n=0;n<c.attack.strength_curve.size();++n)c.attack.strength_curve[n]=static_cast<std::uint8_t>(n);
    c.attack.moves[0][0]={29,3,80,8};c.attack.moves[1][0]={37,4,20,32};
    c.attack.moves[2][0]={31,5,40,16};c.attack.moves[3][0]={41,6,60,40};
    c.attack.moves[0][3]={43,7,120,24};
    auto rules=std::make_shared<SpecialMoveContent>(*c.special_moves);
    rules->types[2].first_slot_kind=SpecialMoveFirstSlotKind::field_shot_list;
    if(special)rules->types[2].slots[0]={{3,{},SpecialMovePredicateKind::always,{}}};
    c.special_moves=rules;return c;
}
PhaseSessionState attack_confirmed(std::uint8_t side=0,std::uint8_t action=0) {
    auto s=selected_poll(side);s.phase=Phase::attack_choice_pending;s.action->action=action;
    if(!side)s.action->cursor=static_cast<std::uint8_t>(224u|(action==2?3u:action));
    s.current.field.roster[s.current.field.ball_owner]={2,2,600};s.current.field.elapsed=3;
    s.recovery->attack_subtype=side?std::uint8_t{0}:std::uint8_t{128};
    validate_phase_session(s);return s;
}
PhaseSessionState raw_inspection(std::uint8_t action=0) {
    auto s=attack_confirmed(0,action);s.recovery->attack_subtype=0;
    s.special_move_context->menu=begin_ordinary_move_inspection(s.current.field.ball_owner,action);return s;
}
PhaseSessionState loaded_inspection(std::uint8_t action=0,bool normalized=false) {
    auto s=raw_inspection(action);const auto c=inspection_content();auto& context=*s.special_move_context;
    context.menu=inspect_special_move_menu(*context.menu,s.current.field.roster[s.current.field.ball_owner].stamina,c.attack.moves[action]);
    const auto& p=s.current.field.roster[s.current.field.ball_owner];
    const auto loaded=prepare_profiled_field_defender({s.current.field.ball_owner,p.type,static_cast<std::uint8_t>(p.stamina),
        static_cast<std::uint8_t>(p.stamina>>8),p.level},c.field_players,action,s.recovery->ball_variant,0,c.attack);
    context.prepared_strength32=loaded.base_strength;context.move_cost43f=loaded.stamina_cost;
    s.action->move_effect=loaded.move_effect;s.action->move_flags=context.menu->inspection->flags;
    if(normalized){context.menu=normalize_special_move_attack(*context.menu,s.recovery->ball_variant);s.recovery->attack_subtype=*context.menu->normalized_subtype;}
    return s;
}
PhaseSessionState attack_ready(std::uint8_t side=0,std::uint8_t action=0) {
    auto s=side?attack_confirmed(side,action):loaded_inspection(action,action==0);
    s.phase=Phase::direct_keeper_attack_ready;if(s.special_move_context)s.special_move_context->menu.reset();return s;
}
void home_attack_begin_clears_raw_subtype_without_loading_stats_or_charging_energy() {
    const auto c=inspection_content();
    for(const auto action:{std::uint8_t{0},std::uint8_t{1},std::uint8_t{2}}) {
        const auto s=attack_confirmed(0,action);const auto before=bytes(s);const auto out=begin_classic_direct_keeper_attack_menu(s,c);
        validate_phase_session(out);auto expected=raw_inspection(action);
        require(bytes(out)==bytes(expected) && bytes(s)==before && !out.special_move_context->prepared_strength32 &&
            out.action->power==0xbabe && out.current.field.roster[out.current.field.ball_owner].stamina==600,
            "D67C begin loaded strength, changed true power or debited energy before D717/8F72");
        (void)codecs_and_constructor(out);
    }
}
void home_D717_inspection_writes_stats_only_and_normalization_remains_separate() {
    const auto c=inspection_content();
    for(const auto action:{std::uint8_t{0},std::uint8_t{1},std::uint8_t{2}}) {
        const auto s=raw_inspection(action);validate_phase_session(s);const auto before=bytes(s);
        const auto out=inspect_classic_direct_keeper_attack_menu(s,c);const auto expected=loaded_inspection(action);
        require(bytes(out)==bytes(expected) && bytes(s)==before && out.action->power==0xbabe &&
            out.current.field.roster[out.current.field.ball_owner].stamina==600 && !out.recovery->attack_subtype &&
            out.special_move_context->prepared_strength32==static_cast<std::uint16_t>(11u+action),
            "D717 overwrote WORD61C/energy, skipped its row writer or normalized before D792");
        (void)codecs_and_constructor(out);
        if(!action){const auto normalized=normalize_session_special_move_attack(out);require(bytes(normalized)==bytes(loaded_inspection(0,true)),
            "Direct shot normalization did more than the existing D792 owner");(void)codecs_and_constructor(normalized);}
    }
}
void direct_special_menu_preserves_catalog_stages_and_denial_or_cancel_never_prepares() {
    const auto c=std::make_unique<ShotContent>(inspection_content(true));
    const auto source=std::make_unique<PhaseSessionState>(attack_confirmed());const auto original=bytes(*source);
    const auto begun=std::make_unique<PhaseSessionState>(begin_classic_direct_keeper_attack_menu(*source,*c));
    require(begun->special_move_context->menu && begun->special_move_context->menu->uses_chooser &&
        begun->special_move_context->menu->chooser.special_options==std::vector<std::uint8_t>{3} && !begun->recovery->attack_subtype &&
        begun->special_move_context->cursor622==0,"Direct D77A entry lost its ordered catalog or actual D684 raw clear");
    auto s=std::make_unique<PhaseSessionState>(poll_session_special_move_menu(*begun,4));
    *s=poll_session_special_move_menu(*s,128);
    *s=inspect_classic_direct_keeper_attack_menu(*s,*c);
    require(s->special_move_context->menu->stage==SpecialMoveMenuStage::inspected && s->recovery->attack_subtype==3 &&
        s->special_move_context->prepared_strength32==15 && s->special_move_context->move_cost43f==120 &&
        s->action->move_effect==43 && s->action->move_flags==3 && s->action->power==0xbabe &&
        s->current.field.roster[s->current.field.ball_owner].stamina==600,"Special D717 inspection performed an attack roll or energy charge");
    (void)codecs_and_constructor(*s);
    *s=poll_session_special_move_menu(*begun,64);*s=inspect_classic_direct_keeper_attack_menu(*s,*c);
    require(s->special_move_context->menu->stage==SpecialMoveMenuStage::canceled && !s->special_move_context->prepared_strength32 &&
        s->special_move_context->move_cost43f==0xbeef && s->action->power==0xbabe,"Canceled raw128 ran the move row loader");
    rejects([&]{(void)finish_classic_direct_keeper_attack_menu(*s,menu_observation());});
    *s=*source;s->current.field.roster[s->current.field.ball_owner].stamina=50;validate_phase_session(*s);
    *s=begin_classic_direct_keeper_attack_menu(*s,*c);*s=poll_session_special_move_menu(*s,4);*s=poll_session_special_move_menu(*s,128);
    *s=inspect_classic_direct_keeper_attack_menu(*s,*c);
    require(s->special_move_context->menu->stage==SpecialMoveMenuStage::denied && s->special_move_context->prepared_strength32==15 &&
        s->current.field.roster[s->current.field.ball_owner].stamina==50 && s->action->power==0xbabe,
        "Unaffordable inspection lost its real stats writer or charged/clamped stamina");
    rejects([&]{(void)finish_classic_direct_keeper_attack_menu(*s,menu_observation());});
    require(bytes(*source)==original,"Special chooser changed the confirmed input");
}
void home_handler_return_owns_readiness_and_preserves_inspected_strength_and_old_power() {
    for(const auto action:{std::uint8_t{0},std::uint8_t{2}}) {
        const auto s=loaded_inspection(action,action==0);validate_phase_session(s);const auto before=bytes(s);const auto p=menu_observation(64,73,161);
        const auto out=finish_classic_direct_keeper_attack_menu(s,p);auto expected=attack_ready(0,action);
        expected=apply_field_encounter_presentation(expected,p);
        require(bytes(out)==bytes(expected) && bytes(s)==before && !out.special_move_context->menu &&
            out.special_move_context->prepared_strength32==s.special_move_context->prepared_strength32 && out.action->power==0xbabe &&
            out.current.field.roster[out.current.field.ball_owner].stamina==600,"HOME return8718 prepared energy/power or lost D717-owned32");
        (void)codecs_and_constructor(out);
    }
}
void away_CC46_return_requires_actual_P_and_skips_all_home_inspection() {
    for(const auto action:{std::uint8_t{0},std::uint8_t{2}}) {
        const auto s=attack_confirmed(11,action);const auto before=bytes(s);const auto p=menu_observation(64,73,161);
        const auto out=acknowledge_classic_direct_keeper_confirmation(s,p);auto expected=attack_ready(11,action);
        expected=apply_field_encounter_presentation(expected,p);
        require(bytes(out)==bytes(expected) && bytes(s)==before && !out.special_move_context->menu && !out.special_move_context->prepared_strength32 &&
            out.special_move_context->move_cost43f==0xbeef && out.action->power==0xbabe && out.current.field.roster[out.current.field.ball_owner].stamina==600,
            "AWAY CC46 ran HOME D717, inferred UI32 or performed8F72 before readiness");
        (void)codecs_and_constructor(out);
    }
}
void one_8F72_preparation_uses_actual_samples_and_charges_only_home_once() {
    auto c=std::make_unique<ShotContent>(inspection_content());const std::array<std::uint8_t,2> sample{0,0};
    auto s=std::make_unique<PhaseSessionState>();
    auto expected=std::make_unique<PhaseSessionState>();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto action:{std::uint8_t{0},std::uint8_t{2}}) {
        *s=attack_ready(side,action);validate_phase_session(*s);const auto before=bytes(*s);
        const auto out=prepare_classic_direct_keeper_attack(*s,*c,sample);const auto& f=s->current.field;const auto& p=f.roster[f.ball_owner];
        const auto numeric=prepare_attacking_action({{f.ball_owner,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},
            action,s->recovery->ball_variant,s->recovery->attack_subtype,side,f.selected_defenders,0,0,false},c->field_players,c->attack);
        *expected=*s;expected->phase=Phase::attack_prepared;expected->current.field.random_first=0;expected->current.field.random_second=0;
        expected->current.field.roster[f.ball_owner].stamina=numeric.energy.stamina;expected->action->power=numeric.action_power.power;
        expected->action->move_effect=numeric.preparation.move_effect;expected->action->move_flags=numeric.move_flags;
        expected->recovery->attack_subtype=numeric.action_power.subtype;expected->special_move_context->move_cost43f=numeric.energy.cost;
        expected->special_move_context->prepared_strength32=numeric.action_power.base;
        require(bytes(out.state)==bytes(*expected) && bytes(*s)==before && out.state.action->power==static_cast<std::uint16_t>(11u+action) &&
            out.state.recovery->attack_subtype==128 && out.preparation.energy.stamina==static_cast<std::uint16_t>(side?600:action?560:520),
            "8F72 skipped/repeated energy, used raw443 as power, or lost owning32/critical subtype/sample law");
        (void)codecs_and_constructor(out.state);const auto prepared=bytes(out.state);
        rejects([&]{(void)prepare_classic_direct_keeper_attack(out.state,*c,sample);});
        require(bytes(out.state)==prepared,"Replayed8F72 applied a second charge or roll");
    }
    *s=attack_ready();
    {
        const auto varied=prepare_classic_direct_keeper_attack(*s,*c,std::array<std::uint8_t,2>{16,0});
        require(varied.state.action->power==5 && !varied.state.recovery->attack_subtype && varied.state.current.field.random_first==16 &&
            !varied.state.current.field.random_second,"Preparation ignored fresh samples or invented a carry/frame input dependency");
    }
    c->attack.strength_curve.fill(0);
    {
        const auto known_zero=prepare_classic_direct_keeper_attack(*s,*c,sample);
        require(known_zero.state.special_move_context->prepared_strength32==0 && !known_zero.state.action->power,
            "A real prepared32 zero became absent or inherited the old UI word");(void)codecs_and_constructor(known_zero.state);
    }
}
void new_inspection_ready_and_prepared_boundaries_have_independent_codec_ownership() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        auto s=attack_ready(side);require(is_saved_classic_direct_keeper(s),"Actual8718 readiness has no general613 owner");
        validate_saved_classic_direct_keeper(s);(void)codecs_and_constructor(s);
        if(side){s.human_defense_choices.reset();s.area_defense.reset();(void)codecs_and_constructor(s);}
    }
    const auto c=inspection_content();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(unsigned known=0;known<4;++known) {
        auto source=attack_ready(side);
        if(!known)source.special_move_context->retained_area_counter61a.reset();
        else source.special_move_context->retained_area_counter61a=static_cast<std::uint8_t>(known==1?0:known==2?93:255);
        if(!side)source.human_defense_choices.reset(); // Four known choices, no invented fifth.
        else {source.human_defense_choices.reset();source.area_defense.reset();}
        validate_phase_session(source);const auto out=prepare_classic_direct_keeper_attack(source,c,std::array<std::uint8_t,2>{0,0});
        require(out.state.special_move_context->retained_area_counter61a==source.special_move_context->retained_area_counter61a &&
            bool(out.state.human_defense_choices)==bool(source.human_defense_choices) && bool(out.state.area_defense)==bool(source.area_defense),
            "Preparation normalized61A0/93/255/absence or fabricated unknown HDC history");(void)codecs_and_constructor(out.state);
    }
    auto s=loaded_inspection();require(is_saved_classic_direct_keeper(s),"D717 inspection lost qualified19 ownership");
    validate_saved_classic_direct_keeper(s);(void)codecs_and_constructor(s);
    auto bad=s;bad.special_move_context->menu->actor_slot=1;rejects([&]{validate_saved_classic_direct_keeper(bad);});
    bad=s;bad.special_move_context->menu->name_space=SpecialMoveNamespace::field_defense;rejects([&]{validate_saved_classic_direct_keeper(bad);});
    bad=s;bad.keeper_area=KeeperAreaContext{255};rejects([&]{validate_saved_classic_direct_keeper(bad);});
}
void missing_observations_target_boundaries_and_wrong_stages_reject_atomically() {
    const auto c=inspection_content();const auto away=attack_confirmed(11),home=loaded_inspection(0,true),ready=attack_ready(11);
    validate_phase_session(home);validate_phase_session(ready);const auto a=bytes(away),h=bytes(home),r=bytes(ready);
    rejects([&]{(void)acknowledge_classic_direct_keeper_confirmation(away);});
    rejects([&]{(void)finish_classic_direct_keeper_attack_menu(home);});
    auto p=menu_observation();p.facing=1;rejects([&]{(void)acknowledge_classic_direct_keeper_confirmation(away,p);});
    p=menu_observation();p.effect_random_first=std::uint8_t{0};rejects([&]{(void)finish_classic_direct_keeper_attack_menu(home,p);});
    p=menu_observation();p.result_effect_random_first=std::array<std::uint8_t,2>{0,0};
    rejects([&]{(void)acknowledge_classic_direct_keeper_confirmation(away,p);});
    rejects([&]{(void)prepare_classic_direct_keeper_attack(ready,c);});
    rejects([&]{(void)prepare_classic_direct_keeper_attack(ready,ShotContent{},std::array<std::uint8_t,2>{0,0});});
    rejects([&]{(void)prepare_classic_direct_keeper_attack(away,c,std::array<std::uint8_t,2>{0,0});});
    rejects([&]{(void)begin_classic_direct_keeper_attack_menu(away,c);});
    for(const auto action:{std::uint8_t{1},std::uint8_t{3}}) {
        const auto target_pending=loaded_inspection(action);validate_phase_session(target_pending);const auto before=bytes(target_pending);
        rejects([&]{(void)finish_classic_direct_keeper_attack_menu(target_pending,menu_observation());});
        require(bytes(target_pending)==before && !target_pending.area_ai_target && !target_pending.human_pass_cursor,
            "Unwired route3 targetscreen fabricated a recipient/cursor or changed the inspected input");
    }
    auto raw=raw_inspection();validate_phase_session(raw);rejects([&]{(void)finish_classic_direct_keeper_attack_menu(raw,menu_observation());});
    rejects([&]{(void)finish_classic_direct_keeper_attack_menu(loaded_inspection(),menu_observation());}); // Shot still needs D792.
    require(bytes(away)==a && bytes(home)==h && bytes(ready)==r,"Rejected inspection/ACK/preparation changed an actual input");
}
ShotContent defense_content() {
    auto c=inspection_content();c.goalkeepers.ordinary.fill(0);c.goalkeepers.skills.resize(1);
    c.goalkeepers.skills[0][0]=4;c.goalkeepers.skills[0][1]=9;
    for(unsigned n=0;n<c.keeper.strength_curve.size();++n)c.keeper.strength_curve[n]=static_cast<std::uint8_t>(2u*n);
    c.direct_keeper_challenge=DirectKeeperChallengeContent{};auto& direct=*c.direct_keeper_challenge;
    direct.moves.skill_selectors={23,24};direct.moves.ordinary_moves={FieldDefenseMove{152,3,50,0},FieldDefenseMove{153,5,70,0}};
    const std::array<std::uint8_t,4> cuts{200,100,30,0};
    direct.shot_comparisons={FieldComparisonSelection{0,1,128,false,cuts},FieldComparisonSelection{1,1,192,false,cuts}};
    c.direct_keeper_flow=ClassicDirectKeeperFlowContent{};
    c.direct_keeper_flow->dribble_comparisons={FieldComparisonSelection{4,1,64,false,cuts},FieldComparisonSelection{5,1,224,false,cuts}};
    c.direct_keeper_flow->human_keeper_directions=std::array<std::uint8_t,4>{5,6,255,2};
    c.direct_keeper_flow->dribble_result_thresholds=std::array<std::uint8_t,3>{255,1,0}; // Later13 cuts deliberately differ.
    validate_classic_direct_keeper_flow_content(*c.direct_keeper_flow);return c;
}
PhaseSessionState attack_for_defense(std::uint8_t side=0,std::uint8_t action=0,std::uint8_t keeper_action=5) {
    auto ready=attack_ready(side,action);const auto keeper=static_cast<std::uint8_t>(side^11u);
    ready.current.field.roster[keeper]={2,2,300};ready.keeper_menu_action=keeper_action;
    if(!side) {
        if(ready.human_defense_choices)ready.human_defense_choices->actions[0]=keeper_action;
        if(ready.area_defense)ready.area_defense->actions[0]=keeper_action;
    }
    validate_phase_session(ready);return prepare_classic_direct_keeper_attack(ready,defense_content(),std::array<std::uint8_t,2>{0,0}).state;
}
ClassicDirectKeeperDefensePreparation expected_defense(const PhaseSessionState& input,const ShotContent& c) {
    const auto id=input.recovery->opposing_player;const auto& p=input.current.field.roster[id];
    const auto prep=prepare_direct_keeper_action({id,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},
        *input.keeper_menu_action,*input.special_move_context->defense_subtype43e,c.goalkeepers,c.direct_keeper_challenge->moves,c.keeper.strength_curve);
    const auto energy=calculate_energy({p.stamina,prep.stamina_cost,p.type,input.current.field.side,input.action->action,
        input.recovery->attack_subtype,true,false});
    auto s=input;s.phase=Phase::direct_keeper_prepared;s.current.field.roster[id].stamina=energy.stamina;
    s.special_move_context->prepared_strength32=prep.base_strength;s.special_move_context->move_cost43f=energy.cost;
    s.special_move_context->defense_effect445=prep.move_effect;
    // GK preparation retains616/612; its later comparison owns619.
    s.area_contact=AreaContactContext{s.area_defender_cursor,*s.keeper_menu_action,*s.special_move_context->defense_subtype43e,
        prep.move_effect,prep.base_strength,energy.cost,0,0,0,s.area_sequence_result,energy.weakened};
    return {s,prep,energy};
}
PhaseSessionState defense_prepared(std::uint8_t side=0,std::uint8_t action=0,std::uint8_t keeper_action=5) {
    return expected_defense(attack_for_defense(side,action,keeper_action),defense_content()).state;
}
ClassicDirectKeeperComparisonObservation comparison_observation(std::uint8_t first=0,std::uint8_t second=0,std::uint8_t delta=77) {
    ClassicDirectKeeperComparisonObservation o{};o.random_values=std::array<std::uint8_t,2>{first,second};o.retained62b=delta;return o;
}
GoalkeeperResult expected_comparison(const PhaseSessionState& s,const ShotContent& c,const ClassicDirectKeeperComparisonObservation& o) {
    const auto slot=static_cast<unsigned>(*s.keeper_menu_action-5u);
    const auto& row=s.action->action==0?c.direct_keeper_challenge->shot_comparisons[slot]:c.direct_keeper_flow->dribble_comparisons[slot];
    const auto& keeper=s.current.field.keepers[s.current.field.side?0:1];const auto& contact=*s.area_contact;
    return calculate_direct_keeper_challenge({s.action->power,{contact.defender_power,(*o.random_values)[0],(*o.random_values)[1],
        row.range,row.offset,contact.weakened,row.eligible,s.action->menu_route,s.recovery->opposing_player,*s.special_move_context->defense_subtype43e},
        0,keeper.timer,*o.retained62b,keeper.penalty,row.thresholds});
}
PhaseSessionState compared_state(const PhaseSessionState& source,const GoalkeeperResult& numeric,
    const ClassicDirectKeeperComparisonObservation& o) {
    auto s=source;s.phase=Phase::direct_keeper_compared;s.current.field.random_first=(*o.random_values)[0];s.current.field.random_second=(*o.random_values)[1];
    s.physical_ball_distance62b=*o.retained62b;
    s.special_move_context->prepared_strength32=numeric.base;s.special_move_context->defense_subtype43e=numeric.subtype;
    auto& contact=*s.area_contact;contact.defender_power=numeric.base;contact.strength=numeric.strength;contact.score=numeric.score;
    contact.loss=static_cast<std::uint8_t>(numeric.strength>>2);contact.defense_subtype=numeric.subtype;
    contact.result=numeric.result_code;s.area_sequence_result=numeric.result_code;return s;
}
PhaseSessionState classified(std::uint8_t side,std::uint8_t result,std::uint8_t first=0,std::uint8_t keeper_action=5) {
    auto s=defense_prepared(side,0,keeper_action);const std::array<std::uint16_t,4> powers{1000,26,11,0};s.action->power=powers[result];
    const auto o=comparison_observation(first);const auto numeric=expected_comparison(s,defense_content(),o);
    require(numeric.result_code==result,"Synthetic classified lower initializer did not calculate its declared numeric result");
    return compared_state(s,numeric,o);
}
void direct_GK_preparation_replaces_only_its_owned_stats_and_debits_the_opposing_keeper() {
    const auto c=defense_content();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto action:{std::uint8_t{0},std::uint8_t{2}})
    for(const auto defense:{std::uint8_t{5},std::uint8_t{6}})for(unsigned known=0;known<3;++known) {
        auto s=attack_for_defense(side,action,defense);
        if(known)s.physical_ball_distance62b=static_cast<std::uint8_t>(known==1?0:93);
        validate_phase_session(s);const auto before=bytes(s);
        const auto out=prepare_classic_direct_keeper_defense(s,c);const auto expected=expected_defense(s,c);
        require(bytes(out.state)==bytes(expected.state) && bytes(s)==before && out.preparation.base_strength==(defense==5?22:36) &&
            out.preparation.move_effect==(defense==5?152:153) && out.energy.stamina==static_cast<std::uint16_t>(side?(defense==5?250:230):300) &&
            out.state.action->power==s.action->power && out.state.area_sequence_result==93 && out.state.area_defender_cursor==216 &&
            out.state.physical_ball_distance62b==s.physical_ball_distance62b,
            "Selector8/8FF3 charged the actor, changed unconsumed62B, reset inactive612/616 or missed an owned GK stat");
        (void)codecs_and_constructor(out.state);const auto saved=bytes(out.state);
        rejects([&]{(void)prepare_classic_direct_keeper_defense(out.state,c);});require(bytes(out.state)==saved,"Replayed GK energy changed its input");
    }
}
void defensive_energy_skip_type_guard_and_fresh_weakness_do_not_reuse_actor_state() {
    const auto c=defense_content();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        auto s=attack_for_defense(side);s.current.field.roster[s.recovery->opposing_player].type=32;validate_phase_session(s);
        const auto out=prepare_classic_direct_keeper_defense(s,c);
        require(out.energy.cost==static_cast<std::uint16_t>(side?75:50) && out.energy.stamina==static_cast<std::uint16_t>(side?225:300),
            "8FF3 did not skip the entire side0 energy/type guard or lost the existing Type32 arithmetic");
        require(out.state.current.field.roster[s.current.field.ball_owner].stamina==s.current.field.roster[s.current.field.ball_owner].stamina,
            "GK defensive wrapper debited attack energy a second time");
    }
    auto s=attack_for_defense(11);s.current.field.roster[0].stamina=10;validate_phase_session(s);
    const auto weak=prepare_classic_direct_keeper_defense(s,c);
    require(weak.energy.weakened && !weak.energy.stamina && weak.state.area_contact->weakened &&
        weak.state.special_move_context->prepared_strength32==22,"Fresh GK shortage failed to own weakness independently of the actor");
    (void)codecs_and_constructor(weak.state);
}
void direct_comparison_uses_shot_and_dribble_rows_and_owns_quarter_loss_without_power_debit() {
    const auto c=std::make_unique<ShotContent>(defense_content());const auto o=comparison_observation();
    auto scratch_c=std::make_unique<ShotContent>(*c);scratch_c->direct_keeper_flow.reset();
    auto s=std::make_unique<PhaseSessionState>(defense_prepared());validate_phase_session(*s);
    {
        const auto h=compare_classic_direct_keeper_defense(*s,*scratch_c,o);
        require(h.comparison.result_code==2,"An h-only shot comparison required unconsumed Y/Z content");
    }
    *scratch_c=*c;scratch_c->direct_keeper_challenge.reset();scratch_c->goalkeepers.skills.clear();
    *s=defense_prepared(0,2);validate_phase_session(*s);
    require(compare_classic_direct_keeper_defense(*s,*scratch_c,o).comparison.result_code==1,
        "An already prepared Y dribble comparison reran GK stats or required the unconsumed shot rows");
    scratch_c.reset();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto action:{std::uint8_t{0},std::uint8_t{2}})
    for(const auto defense:{std::uint8_t{5},std::uint8_t{6}}) {
        *s=defense_prepared(side,action,defense);s->area_contact->loss=93;validate_phase_session(*s);const auto before=bytes(*s);
        const auto out=compare_classic_direct_keeper_defense(*s,*c,o);const auto numeric=expected_comparison(*s,*c,o);
        require(bytes(out.state)==bytes(compared_state(*s,numeric,o)) && bytes(*s)==before &&
            out.comparison.result_code==(defense==6?3:action?1:2) && numeric.strength>=4 &&
            out.state.area_contact->loss==static_cast<std::uint8_t>(numeric.strength>>2) && out.state.area_contact->loss!=93 &&
            out.state.current.field.keepers[side?1:0].stun==6 && out.state.area_defender_cursor==216 && out.state.action->power==s->action->power,
            "Mode4 used a wrong row/ratio, missed619 quarter loss, debited61C, reset616 or ran8E33 before raw classification");
        require(out.state.area_sequence_result<4,"Numeric8771 fabricated the later foul4");(void)codecs_and_constructor(out.state);
    }
}
void comparison_requires_retained62B_and_distinguishes_it_from_5FF_or_zero() {
    auto s=defense_prepared();auto& keeper=s.current.field.keepers[1];keeper.timer=100;keeper.penalty=12;
    s.current.field.elapsed=1;validate_phase_session(s);const auto before=bytes(s);const auto c=defense_content();
    const auto actual=compare_classic_direct_keeper_defense(s,c,comparison_observation(0,0,77));
    const auto zero=compare_classic_direct_keeper_defense(s,c,comparison_observation(0,0,0));
    const auto field=compare_classic_direct_keeper_defense(s,c,comparison_observation(0,0,1));
    require(actual.comparison.state_adjustment==8 && zero.comparison.state_adjustment==28 && field.comparison.state_adjustment==27 &&
        bytes(s)==before && !s.physical_ball_distance62b && actual.state.current.field.elapsed==1 &&
        actual.state.current.field.keepers[1].timer==100 && actual.state.physical_ball_distance62b==77 &&
        zero.state.physical_ball_distance62b==0 && field.state.physical_ball_distance62b==1,
        "Direct timer subtraction substituted global5FF/default0 for actual062B or updated the stored keeper timer");
    (void)codecs_and_constructor(actual.state);(void)codecs_and_constructor(zero.state);
    auto known=s;known.physical_ball_distance62b=std::uint8_t{77};validate_phase_session(known);const auto saved=bytes(known);
    const auto same=compare_classic_direct_keeper_defense(known,c,comparison_observation(0,0,77));
    require(same.state.physical_ball_distance62b==77,"A matching actual observation lost known physical62B");
    rejects([&]{(void)compare_classic_direct_keeper_defense(known,c,comparison_observation(0,0,0));});
    require(bytes(known)==saved,"Contradictory62B observation changed a valid source");
}
void direct_critical_subtype_is_independent_of_HDC_and_owns_rolled_quarter_loss() {
    auto c=defense_content();for(auto& row:c.direct_keeper_challenge->shot_comparisons)row.eligible=true;
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        auto s=defense_prepared(side);s.area_contact->loss=93;validate_phase_session(s);const auto o=comparison_observation(0,248);
        const auto out=compare_classic_direct_keeper_defense(s,c,o);
        require(out.comparison.special && out.comparison.subtype==128 && out.state.special_move_context->defense_subtype43e==128 &&
            out.state.area_contact->defense_subtype==128 && out.state.human_defense_choices->subtypes==s.human_defense_choices->subtypes &&
            out.state.area_defense->subtypes==s.area_defense->subtypes && out.state.area_contact->loss>0 &&
            out.state.area_contact->loss==static_cast<std::uint8_t>(out.comparison.strength>>2) && out.state.action->power==s.action->power &&
            out.state.area_defender_cursor==216,
            "Context4 copied critical43E into HDC, missed619 quarter loss, debited61C or treated216 as a601 index");
        (void)codecs_and_constructor(out.state);
    }
}
void direct_roll_uses_actual_route3_and_only_high_E3_triggers_eligible_critical() {
    auto c=defense_content();for(auto& row:c.direct_keeper_challenge->shot_comparisons)row.eligible=true;
    for(auto& row:c.direct_keeper_flow->dribble_comparisons)row.eligible=true;
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto action:{std::uint8_t{0},std::uint8_t{2}})
    for(const auto defense:{std::uint8_t{5},std::uint8_t{6}}) {
        const auto s=defense_prepared(side,action,defense);validate_phase_session(s);const auto before=bytes(s);
        require(s.action->menu_route==3,"Route regression lost its actual direct menu context");
        const auto ordinary=static_cast<std::uint8_t>(defense==5?(action?5:11):(action?31:27));
        for(const auto second:{std::uint8_t{0},std::uint8_t{30},std::uint8_t{247}}) {
            const auto out=compare_classic_direct_keeper_defense(s,c,comparison_observation(0,second));
            require(!out.comparison.special && !out.comparison.subtype && out.comparison.strength==ordinary &&
                out.state.special_move_context->defense_subtype43e==0 && out.state.area_contact->loss==ordinary/4 &&
                out.state.action->power==s.action->power && out.state.action->menu_route==3 &&
                out.state.human_defense_choices->actions==s.human_defense_choices->actions &&
                out.state.human_defense_choices->subtypes==s.human_defense_choices->subtypes &&
                out.state.area_defense->actions==s.area_defense->actions && out.state.area_defense->subtypes==s.area_defense->subtypes,
                "Variation mode4 was mistaken for physical621 route3 and forced an eligible GK critical");
            (void)codecs_and_constructor(out.state);
        }
        const auto critical=compare_classic_direct_keeper_defense(s,c,comparison_observation(0,248));
        require(critical.comparison.special && critical.comparison.subtype==128 &&
            critical.comparison.strength==static_cast<std::uint8_t>(defense==5?32:53) &&
            critical.state.special_move_context->defense_subtype43e==128 &&
            critical.state.human_defense_choices->subtypes==s.human_defense_choices->subtypes &&
            critical.state.area_defense->subtypes==s.area_defense->subtypes && bytes(s)==before,
            "Route3 high-E3 critical boundary or its independent HDC/input ownership changed");
        (void)codecs_and_constructor(critical.state);
    }
}
void zero_weak_wrap_threshold_and_state_clamps_follow_existing_direct_math() {
    auto c=std::make_unique<ShotContent>(defense_content());
    auto s=std::make_unique<PhaseSessionState>(attack_for_defense(11));s->current.field.roster[0].stamina=10;
    *s=expected_defense(*s,*c).state;validate_phase_session(*s);const auto o=comparison_observation();
    {
        const auto weakened=compare_classic_direct_keeper_defense(*s,*c,o);
        require(weakened.comparison.base==1 && !weakened.comparison.strength && weakened.comparison.ratio==255 &&
            weakened.state.special_move_context->prepared_strength32==1 && weakened.state.area_contact->weakened,
            "Comparison read overwritten3A scratch instead of logical fresh GK weakness");
    }
    c->keeper.strength_curve.fill(0);*s=expected_defense(attack_for_defense(),*c).state;validate_phase_session(*s);
    {
        const auto divided=compare_classic_direct_keeper_defense(*s,*c,o);
        require(divided.state.special_move_context->prepared_strength32==0 && divided.comparison.ratio==255,
            "A known zero GK base became unknown or lost the original zero-denominator quotient");(void)codecs_and_constructor(divided.state);
    }
    *c=defense_content();*s=defense_prepared();s->action->power=1024;validate_phase_session(*s);
    {
        const auto wrapped=compare_classic_direct_keeper_defense(*s,*c,o);
        require(!wrapped.comparison.ratio && wrapped.comparison.result_code==3,"Direct numerator used wide power*64 instead of original word wrap");
    }
    const std::array<std::uint8_t,4> cuts{200,64,30,0};
    for(auto& row:c->direct_keeper_challenge->shot_comparisons)row.thresholds=cuts;
    for(auto& row:c->direct_keeper_flow->dribble_comparisons)row.thresholds=cuts;
    *s=defense_prepared();
    {
        const auto equal=compare_classic_direct_keeper_defense(*s,*c,o);
        require(equal.comparison.score==64 && equal.comparison.result_code==1,"Threshold equality advanced past the owning classifier row");
    }
    s->current.field.keepers[1].timer=255;s->current.field.keepers[1].penalty=255;validate_phase_session(*s);
    const auto clamp=compare_classic_direct_keeper_defense(*s,*c,comparison_observation(0,0,0));
    require(clamp.comparison.state_adjustment==63,"Timer/penalty clamp did not precede the quarter adjustment");
}
void direct_foul_postcheck_is_unconditional_and_separate_from_classifier_and_VM() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto defense:{std::uint8_t{5},std::uint8_t{6}}) {
        // Keeper6 needs a correspondingly larger declared lower power for result0;
        // use a true numeric result from that row, never a612 assignment.
        auto source=defense_prepared(side,0,defense);source.action->power=1000;
        source.control->last_carrier_cell=128;source.current.field.keepers[0].penalty=17;source.current.field.keepers[1].penalty=29;
        source.current.field.motion[0].status=7;source.area_contact->loss=93;
        const auto o=comparison_observation();source=compared_state(source,expected_comparison(source,defense_content(),o),o);
        require(!source.area_sequence_result,"Synthetic raw classifier must be0 before its independent foul postcheck");
        validate_phase_session(source);const auto before=bytes(source);
        const auto out=postcheck_classic_direct_keeper_defense(source);auto expected=source;expected.phase=Phase::direct_keeper_result_pending;
        expected.area_sequence_result=4;expected.area_contact->result=4;
        for(auto& keeper:expected.current.field.keepers){keeper.stun=0;keeper.penalty=0;}for(auto& player:expected.current.field.motion)player.status=0;
        require(bytes(out.state)==bytes(expected) && bytes(source)==before && out.presentation.size()==1 &&
            out.presentation[0].kind==ControlPresentationKind::script && out.presentation[0].id==10 && !out.confirmed,
            "Direct8E33 used the617 field gate/GK5/6 exemption or ran result VM/rewards/energy early");
        (void)codecs_and_constructor(out.state);const auto saved=bytes(out.state);
        rejects([&]{(void)postcheck_classic_direct_keeper_defense(out.state);});require(bytes(out.state)==saved,"Replayed postcheck changed an input");
    }
    for(const auto code:{std::uint8_t{1},std::uint8_t{2},std::uint8_t{3}}) {
        const auto source=classified(0,code);validate_phase_session(source);const auto out=postcheck_classic_direct_keeper_defense(source);
        auto expected=source;expected.phase=Phase::direct_keeper_result_pending;
        require(bytes(out.state)==bytes(expected),"8E33 overrode a nonzero numeric classifier or changed its statuses");
    }
    const auto high=classified(0,0,16);validate_phase_session(high);auto expected=high;expected.phase=Phase::direct_keeper_result_pending;
    require(bytes(postcheck_classic_direct_keeper_defense(high).state)==bytes(expected),"Goal-area foul threshold accepted E2above15");
}
void GK_numeric_snapshots_keep_raw_history_and_validate_each_independent_boundary() {
    const auto c=defense_content();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(unsigned view=0;view<4;++view) {
        if(!side && view==3)continue;
        auto s=defense_prepared(side);if(view==1 || view==3)s.human_defense_choices.reset();if(view==2 || view==3)s.area_defense.reset();
        if(view==3)s.special_move_context->retained_area_counter61a.reset();
        else s.special_move_context->retained_area_counter61a=static_cast<std::uint8_t>(view==0?0:view==1?93:255);
        if(view)s.physical_ball_distance62b=static_cast<std::uint8_t>(view==1?0:view==2?77:255);
        s.area_contact->loss=93;require(is_saved_classic_direct_keeper(s),"Actual GK873A has no generic508 owner");
        validate_saved_classic_direct_keeper(s);(void)codecs_and_constructor(s);
        const auto o=comparison_observation(0,0,s.physical_ball_distance62b.value_or(std::uint8_t{77}));
        s=compared_state(s,expected_comparison(s,c,o),o);
        require(is_saved_classic_direct_keeper(s),"Raw8771 has no generic509 owner");(void)codecs_and_constructor(s);
        s.phase=Phase::direct_keeper_result_pending;require(is_saved_classic_direct_keeper(s),"Post8774 has no generic614 owner");
        (void)codecs_and_constructor(s);
    }
}
void GK_missing_observations_wrong_namespaces_pass_and_replays_reject_atomically() {
    const auto c=std::make_unique<ShotContent>(defense_content());
    const auto s=std::make_unique<PhaseSessionState>(defense_prepared());validate_phase_session(*s);const auto before=bytes(*s);
    rejects([&]{(void)compare_classic_direct_keeper_defense(*s,*c);});
    auto o=comparison_observation();o.retained62b.reset();rejects([&]{(void)compare_classic_direct_keeper_defense(*s,*c,o);});
    o=comparison_observation();o.random_values.reset();rejects([&]{(void)compare_classic_direct_keeper_defense(*s,*c,o);});
    auto tmp=std::make_unique<PhaseSessionState>(*s);tmp->physical_ball_distance62b=std::uint8_t{77};validate_phase_session(*tmp);const auto known_before=bytes(*tmp);
    rejects([&]{(void)compare_classic_direct_keeper_defense(*tmp,*c,comparison_observation(0,0,1));});
    require(bytes(*tmp)==known_before,"Contradictory canonical62B input was not atomic");
    auto wrong=std::make_unique<ShotContent>(*c);wrong->direct_keeper_challenge->shot_comparisons[0].table_index=4;
    rejects([&]{(void)compare_classic_direct_keeper_defense(*s,*wrong,comparison_observation());});
    *wrong=*c;wrong->direct_keeper_flow.reset();*tmp=defense_prepared(0,2);validate_phase_session(*tmp);
    rejects([&]{(void)compare_classic_direct_keeper_defense(*tmp,*wrong,comparison_observation());});
    *wrong=ShotContent{};*tmp=attack_for_defense();
    rejects([&]{(void)prepare_classic_direct_keeper_defense(*tmp,*wrong);});
    wrong.reset();
    *tmp=classified(0,2);validate_phase_session(*tmp);
    rejects([&]{(void)compare_classic_direct_keeper_defense(*tmp,*c,comparison_observation());});
    tmp->physical_ball_distance62b.reset();
    rejects([&]{validate_saved_classic_direct_keeper(*tmp);});rejects([&]{validate_phase_session(*tmp);});
    tmp->phase=Phase::direct_keeper_result_pending;
    rejects([&]{validate_saved_classic_direct_keeper(*tmp);});rejects([&]{validate_phase_session(*tmp);});
    *tmp=attack_ready(11);tmp->action->action=1;tmp->area_ai_target=PhaseSessionState::AreaAiTarget{16,field_cell_at(100,124),0};
    validate_phase_session(*tmp);*tmp=prepare_classic_direct_keeper_attack(*tmp,*c,std::array<std::uint8_t,2>{0,0}).state;validate_phase_session(*tmp);
    rejects([&]{(void)prepare_classic_direct_keeper_defense(*tmp,*c);});
    require(bytes(*s)==before,"Rejected numeric comparison changed its actual GK preparation input");
}
void story_prelude_and_named_route3_keeper_checks() {
    auto s=std::make_unique<PhaseSessionState>(choice_source(11));
    s->scheduling->special_flags=0;s->recovery->special_owner_flags=0;
    for(const auto candidate:{std::uint8_t{7},std::uint8_t{8}}) {
        const auto c=std::make_unique<ShotContent>(chooser_content(candidate));
        auto work=*s;
        const auto chosen=choose_classic_field_attack(work,*c);
        require(chosen.action==2 && chosen.raw_subtype==0 && chosen.story_candidate==candidate,
            "Story prelude candidate did not select action2 story trigger");
        work.current.clock.script_flags=64;
        const auto script=apply_classic_field_ai_story_prelude(work,chosen.story_candidate);
        require(script==std::optional<std::uint8_t>{candidate==7?std::uint8_t{21}:std::uint8_t{22}} &&
            !(work.current.clock.script_flags&64u),
            "Story prelude did not return original script or clear clock bit 6");
        if(candidate==7) {
            require(work.scheduling->special_flags==128 &&
                work.current.field.roster[12].stamina==static_cast<std::uint16_t>((200u<<8)|128u) &&
                work.current.field.roster[21].stamina==static_cast<std::uint16_t>((200u<<8)|128u),
                "Candidate 7 prelude did not arm special_flags and away roster stamina");
        } else {
            require(work.recovery->special_owner_flags==128 &&
                work.current.field.roster[20].stamina==static_cast<std::uint16_t>((201u<<8)|128u),
                "Candidate 8 prelude did not arm special_owner_flags and roster20 stamina");
        }
        require(!apply_classic_field_ai_story_prelude(work,chosen.story_candidate),
            "Story prelude repeated after its guard bit was already set");
    }
    auto home=std::make_unique<PhaseSessionState>(choice_source(0));
    home->current.field.roster[11].type=35;
    const auto kc=std::make_unique<ShotContent>(chooser_content(1,false));
    const auto gk=choose_classic_direct_keeper_ai(*home,*kc);
    require(gk.keeper_menu_action && (*gk.keeper_menu_action==5 || *gk.keeper_menu_action==6),
        "Named route3 keeper did not support AI action5/6");
    // Unrefreshed 05FE from an action2 goal_area_action predecessor remains valid after selector2 overwrites 043B.
    {
        auto src=fixture(11,10,52,136);
        src.action->action=2;
        src.current.field.ball_cell=5; // unrefreshed cell (field_cell_at(52,136) == 7)
        const auto entered=begin_checked(src);
        const auto c=std::make_unique<ShotContent>(chooser_content(0));
        const auto next=choose_classic_direct_keeper_ai(entered,*c);
        require(next.phase==Phase::direct_keeper_menu_pending && next.action->action==0 && next.current.field.ball_cell==5,
            "Direct keeper AI selector2 rejected overwritten action with unrefreshed action2 ball_cell");
    }
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]{
        {"classifier",classifier_selects_saved_prefix_without_capturing_legacy_or_other_domains},
        {"general_prefix",prefix_is_general_for_both_sides_players_and_goalbox_edges},
        {"raw_history_codecs",prefix_preserves_all_inactive_physical_history_and_both_codecs},
        {"semantic32",cd77_prefix_preserves_known_zero_nonzero_and_absent_semantic32},
        {"sparse_knownness",partial_unknown_choices_and_counter_owner_absence_remain_distinct},
        {"invalid_prefix",validator_rejects_bad_prefix_and_active_contexts_without_reading_raw_tails},
        {"begin_atomic",begin_rejects_wrong_geometry_stun_active_domains_and_replay_atomically},
        {"unsupported_scope",unproved_selector_menu_and_poll_stay_explicitly_unsupported},
        {"field_common_catalog",common_field_law_preserves_catalog_order_route_and_candidate_final_mapping},
        {"field_common_targets",common_field_law_handles_targets_fallbacks_types_and_legacy_catalog_absence},
        {"selector_home",home_selector_writes_gk_and_slot0_only_preserving_attacker_and_known32},
        {"selector_away",away_selector_uses_field_provider_and_records_only_a_real_pass_target},
        {"selector_atomic",selector_and_common_helper_reject_missing_providers_and_unrepresentable_histories_atomically},
        {"pending_menu_codecs",independently_constructed_ai_return_and_menu_boundaries_validate_and_roundtrip},
        {"menu_home",home_menu_preserves_old_attacker_action_and_retires32_only_at_actual_ui},
        {"menu_away",away_menu_clears_only_actual43e_cursor_and_uses_separate_keeper_labels},
        {"menu_atomic",menu_rejects_missing_or_unused_observations_content_and_replay_atomically},
        {"poll_home",home_poll_selects_data_driven_actions_and_keeps_old_subtype_until_d67c},
        {"poll_away",away_poll_uses_Z_directions_and_seven_icons_without_copying_HDC},
        {"poll_type_guard",unavailable_keeper_action_ignores_direction_but_still_processes_A},
        {"poll_confirm",confirmation_uses_lowest_direction_first_and_stops19_before_stats_or_ACK},
        {"poll_blink",active_blink_uses_61f_and_direction_changes_reset_only_owned_bits},
        {"poll_saved",selected18_and_confirmed19_validate_without_equating_away_HDC_to_new43D},
        {"poll_atomic",polling_requires_its_role_providers_and_rejects_bad_boundaries_atomically},
        {"inspection_begin",home_attack_begin_clears_raw_subtype_without_loading_stats_or_charging_energy},
        {"inspection_stats",home_D717_inspection_writes_stats_only_and_normalization_remains_separate},
        {"inspection_special",direct_special_menu_preserves_catalog_stages_and_denial_or_cancel_never_prepares},
        {"home_ready",home_handler_return_owns_readiness_and_preserves_inspected_strength_and_old_power},
        {"away_ready",away_CC46_return_requires_actual_P_and_skips_all_home_inspection},
        {"single_preparation",one_8F72_preparation_uses_actual_samples_and_charges_only_home_once},
        {"preparation_codecs",new_inspection_ready_and_prepared_boundaries_have_independent_codec_ownership},
        {"preparation_atomic",missing_observations_target_boundaries_and_wrong_stages_reject_atomically},
        {"GK_prepare",direct_GK_preparation_replaces_only_its_owned_stats_and_debits_the_opposing_keeper},
        {"GK_energy",defensive_energy_skip_type_guard_and_fresh_weakness_do_not_reuse_actor_state},
        {"GK_compare",direct_comparison_uses_shot_and_dribble_rows_and_owns_quarter_loss_without_power_debit},
        {"GK_62B",comparison_requires_retained62B_and_distinguishes_it_from_5FF_or_zero},
        {"GK_critical",direct_critical_subtype_is_independent_of_HDC_and_owns_rolled_quarter_loss},
        {"GK_route",direct_roll_uses_actual_route3_and_only_high_E3_triggers_eligible_critical},
        {"GK_arithmetic",zero_weak_wrap_threshold_and_state_clamps_follow_existing_direct_math},
        {"GK_postcheck",direct_foul_postcheck_is_unconditional_and_separate_from_classifier_and_VM},
        {"GK_codecs",GK_numeric_snapshots_keep_raw_history_and_validate_each_independent_boundary},
        {"GK_atomic",GK_missing_observations_wrong_namespaces_pass_and_replays_reject_atomically},
        {"story_prelude_and_named_gk",story_prelude_and_named_route3_keeper_checks}
    };
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
    catch(const std::exception& error){++failed;std::cerr<<"FAIL "<<test.first<<": "<<error.what()<<'\n';}
    return failed?1:0;
}
