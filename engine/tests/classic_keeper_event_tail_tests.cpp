#include "captain/classic_keeper_event_tail.hpp"
#include "captain/opponent_area_shot_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/general_pass_session.hpp"
#include "captain/field_state_io.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F>void rejects(F operation) {
    bool failed=false;try{operation();}catch(const std::invalid_argument&){failed=true;}
    require(failed,"Unsupported keeper event tail input was accepted");
}
PhaseSessionState projected() {
    PhaseSessionState s{};s.phase=FieldSessionPhase::keeper_event_projected;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{5,1,2,91,0,173,153,80};
    s.recovery=RecoveryContext{};s.recovery->opposing_player=2;s.recovery->attack_subtype=128;
    s.recovery->ball_variant=2;s.recovery->x_jitter_control=77;
    s.control=ControlContext{};s.control->controlled_player=1;
    s.scheduling=SchedulingContext{};s.scheduling->selected_ids={1,2,77,88,99};
    s.keeper_area=KeeperAreaContext{255};s.keeper_menu_action=std::uint8_t{8};
    s.experience=ExperienceState{};s.experience->totals[0]=1234;s.experience->totals[10]=0x012b;
    s.score=MatchScoreContext{2,1,199};s.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,40};
    s.area_defense=KeeperAreaDefenseContext{};s.area_defense->actions={5,5,255,255};
    s.area_defense->subtypes={37,38,7,8};s.area_defense->blink=5;
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={5,5,255,255,6};
    s.human_defense_choices->subtypes={37,38,7,8,9};
    s.special_move_context=SpecialMoveSessionContext{};auto& c=*s.special_move_context;
    c.story_stage2b=std::uint8_t{3};c.flags448=std::uint8_t{0};c.cursor622=std::uint8_t{7};
    c.defense_effect445=std::uint8_t{9};c.defense_subtype43e=std::uint8_t{129};c.move_cost43f=std::uint16_t{40};
    s.area_defender_cursor=2;s.area_sequence_result=1;s.saved_ball_flight_flag=1;
    auto& f=s.current.field;f.side=11;f.ball_owner=19;f.ball_x=94;f.ball_y=145;f.ball_cell=41;f.selected_defenders=2;
    for(auto& player:f.roster)player={2,0,440};
    for(auto& motion:f.motion){motion.x=static_cast<std::uint16_t>((112u<<8)|17u);motion.y=static_cast<std::uint16_t>((132u<<8)|211u);}
    s.current.clock.remaining=132;validate_opponent_area_shot_session_continuation(s);return s;
}
ShotContent content() {
    ShotContent c{};c.field_players.ordinary.fill(0);c.field_players.skills.resize(1);
    c.field_players.skills[0][2]=5;c.field_players.skills[0][3]=9;
    c.defense.skill_selectors[2]={1,2,3};c.defense.moves[2]={{0,0,50,0}};
    c.defense.strength_curve.fill(91);c.defense.strength_curve[5]=11;c.defense.strength_curve[9]=21;
    c.pass_flight_comparison=PassFlightComparisonContent{1,128,0,{200,100,50,0}};
    return c;
}
std::string stamp(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_field_state(out,s.current.field);
    const auto byte=[&](auto v){out<<':'<<static_cast<unsigned>(v);};
    byte(s.phase);byte(s.area_defender_cursor);byte(s.area_sequence_result);byte(s.saved_ball_flight_flag);
    byte(s.action->action);byte(s.action->power);byte(s.action->move_effect);byte(s.action->move_flags);
    byte(s.recovery->attack_subtype);byte(s.recovery->ball_variant);byte(s.recovery->opposing_player);
    for(auto v:s.scheduling->selected_ids)byte(v);
    if(s.human_defense_choices){for(auto v:s.human_defense_choices->actions)byte(v);for(auto v:s.human_defense_choices->subtypes)byte(v);}
    for(auto v:s.experience->totals)byte(v);byte(s.current.clock.remaining);
    if(s.keeper_menu_action)byte(*s.keeper_menu_action);
    if(s.special_move_context->prepared_strength32)byte(*s.special_move_context->prepared_strength32);
    if(s.special_move_context->move_cost43f)byte(*s.special_move_context->move_cost43f);
    if(s.special_move_context->defense_subtype43e)byte(*s.special_move_context->defense_subtype43e);
    return out.str();
}
void classifier_owns_only_its_saved_tail_phases_and_not_legacy_flight() {
    auto s=projected();require(!is_classic_keeper_event_tail(s),"New contact owner captured its existing598 caller");
    for(const auto phase:{FieldSessionPhase::keeper_event_contacts_ready,FieldSessionPhase::keeper_event_contact_compared,
        FieldSessionPhase::keeper_event_contact_added_time,FieldSessionPhase::keeper_event_contact_resolved,
        FieldSessionPhase::keeper_event_recovery_pending}) {
        s.phase=phase;require(is_classic_keeper_event_tail(s),"Saved keeper event contact phase has no positive owner");
    }
    auto other=s;other.lifecycle.reset();require(!is_classic_keeper_event_tail(other),"Legacy session acquired the new event owner");
    other=s;other.current.field.side=0;require(!is_classic_keeper_event_tail(other),"Home-origin shot acquired the away event owner");
    other=s;other.phase=FieldSessionPhase::flight_contact_pending;
    require(!is_classic_keeper_event_tail(other),"Shared realflight594 was captured as an action5 contact");
    other=s;other.phase=FieldSessionPhase::keeper_event_intercepted;other.current.field.side=0;
    require(is_classic_keeper_event_tail(other),"Actual result3 lost the saved event owner after possession transfer");
}
void inside_entry_recomputes_cell_then_resets_only_the_owning_cursor() {
    const auto s=projected();const auto before=stamp(s);const auto out=begin_keeper_event_contacts(s);
    require(out.phase==FieldSessionPhase::keeper_event_contacts_ready && !out.area_defender_cursor &&
        out.current.field.ball_cell==field_cell_at(94,145) && out.current.field.ball_x==94 && out.current.field.ball_y==145 &&
        out.area_sequence_result==1 && out.action->action==5 && out.recovery->attack_subtype==128 &&
        out.keeper_menu_action==8 && out.special_move_context->defense_subtype43e==129 &&
        out.special_move_context->move_cost43f==40 && !out.special_move_context->prepared_strength32 &&
        out.scheduling->selected_ids==s.scheduling->selected_ids && out.human_defense_choices->actions==s.human_defense_choices->actions &&
        out.human_defense_choices->subtypes==s.human_defense_choices->subtypes && stamp(s)==before,
        "Inside8CA4/E5E9 reset unrelated action/result/prefix/HDC/stat facts or changed its input");
    validate_classic_keeper_event_tail(out);
}
void gate_accepts_general_inside_edges_and_rejects_outside_without_phase_or_position_overlays() {
    const std::array<std::array<std::uint8_t,2>,4> corners{{{48,80},{48,175},{207,80},{207,175}}};
    for(const auto& point:corners) {
        auto s=projected();s.current.field.ball_x=point[0];s.current.field.ball_y=point[1];
        const auto out=begin_keeper_event_contacts(s);
        require(out.current.field.ball_cell==field_cell_at(point[0],point[1]),"Inside gate used a captured-coordinate whitelist");
    }
    for(const auto& point:std::array<std::array<std::uint8_t,2>,4>{{{47,100},{208,100},{100,79},{100,176}}}) {
        auto s=projected();s.current.field.ball_x=point[0];s.current.field.ball_y=point[1];const auto before=stamp(s);
        rejects([&]{(void)begin_keeper_event_contacts(s);});require(stamp(s)==before,"Unproved outside dispatch changed the source");
    }
    const auto ready=begin_keeper_event_contacts(projected());rejects([&]{(void)begin_keeper_event_contacts(ready);});
}
void selector_five_uses_current_variant_and_bonus_before_pair_six_without_energy_or_hdc_changes() {
    for(const std::uint8_t variant:{std::uint8_t{1},std::uint8_t{2}})for(const std::uint8_t flag:{std::uint8_t{0},std::uint8_t{1}}) {
        auto s=projected();s.recovery->ball_variant=variant;s.saved_ball_flight_flag=flag;
        const auto ready=begin_keeper_event_contacts(s);const auto before=stamp(ready);
        const auto advance=compare_next_keeper_event_contact(ready,content());const auto& out=advance.state;
        const auto base=static_cast<std::uint16_t>(variant==1?15:25);
        require(!advance.prefix_complete && out.phase==FieldSessionPhase::keeper_event_contact_compared && out.area_contact &&
            out.area_contact->cursor==0 && out.area_contact->defense_action==2 && out.area_contact->defender_power==base &&
            out.area_contact->strength==(variant==1?7:12) && out.area_contact->score==255 && !out.area_contact->result &&
            out.action->action==1 && !out.recovery->attack_subtype && out.keeper_menu_action==2 &&
            out.recovery->opposing_player==1 && out.recovery->ball_variant==variant &&
            out.special_move_context->prepared_strength32==base && out.special_move_context->move_cost43f==50 &&
            out.special_move_context->defense_effect445==0 && out.special_move_context->defense_subtype43e==0 &&
            out.current.field.roster[1].stamina==440 && out.current.field.roster[19].stamina==440 &&
            out.action->move_effect==173 && out.action->move_flags==153 && out.action->power==80 &&
            out.current.clock.remaining==132 && out.experience->totals==ready.experience->totals &&
            out.human_defense_choices->actions==ready.human_defense_choices->actions && out.human_defense_choices->actions[0]==5 &&
            out.human_defense_choices->subtypes==ready.human_defense_choices->subtypes &&
            out.scheduling->selected_ids==ready.scheduling->selected_ids && !out.ball_trajectory && !out.shot_flight &&
            advance.presentation.size()==1 && advance.presentation[0].kind==ControlPresentationKind::script && advance.presentation[0].id==11 &&
            stamp(ready)==before,"Selector5 used situation0, skipped+4, read61B as a dispatcher, debited energy or spoofed HDC/flight");
        validate_classic_keeper_event_tail(out);
    }
}
void low_strength_bonus_saturates_at_byte255_without_wrapping_or_changing_the_word_owner() {
    const std::array<std::uint8_t,3> initial{250,251,253},expected{254,255,255};
    for(unsigned n=0;n<initial.size();++n) {
        auto c=content();c.defense.strength_curve[9]=initial[n];
        const auto out=compare_next_keeper_event_contact(begin_keeper_event_contacts(projected()),c).state;
        require(out.area_contact->defender_power==expected[n] && out.special_move_context->prepared_strength32==expected[n],
            "LOW32+4 wrapped or exceeded255 instead of the actual byte overflow clamp");
    }
}
void intent_scan_skips_nonmatching_slots_and_keeps_the_physical_prefix_on_completion() {
    auto s=projected();s.current.field.selected_defenders=3;s.area_defender_cursor=3;
    s.scheduling->selected_ids={0,1,2,77,88};s.area_defense->actions={4,3,5,255};
    s.human_defense_choices->actions={4,3,5,255,6};s.area_defense->subtypes.fill(0);s.human_defense_choices->subtypes.fill(0);
    const auto ready=begin_keeper_event_contacts(s);const auto out=compare_next_keeper_event_contact(ready,content()).state;
    require(out.area_defender_cursor==2 && out.recovery->opposing_player==2 && out.area_contact->cursor==2 &&
        out.current.field.selected_defenders==3 && out.scheduling->selected_ids==ready.scheduling->selected_ids &&
        out.human_defense_choices->actions==ready.human_defense_choices->actions,
        "Event scan treated GK/ordinary intent as fieldaction5 or compacted the selected prefix");
    s.area_defense->actions[2]=6;s.human_defense_choices->actions[2]=6;
    const auto all_skipped=begin_keeper_event_contacts(s);const auto done=compare_next_keeper_event_contact(all_skipped,ShotContent{});
    require(done.prefix_complete && done.state.phase==FieldSessionPhase::keeper_event_contacts_ready &&
        done.state.area_defender_cursor==3 && done.state.area_sequence_result==1 && done.state.current.field.selected_defenders==3 &&
        done.state.scheduling->selected_ids==s.scheduling->selected_ids && done.state.action->action==5 &&
        done.presentation.empty() && !done.state.area_contact && !done.state.clearance_flight,
        "Exhausted scan read unused numeric providers, cleared600/601/result or invented a race/ACK");
}
void empty_or_partial_choice_history_never_fabricates_a_fifth_or_requires_unused_observations() {
    auto s=projected();s.current.field.selected_defenders=0;s.area_defender_cursor=216;
    s.human_defense_choices.reset();s.area_defense.reset();
    const auto begin=begin_keeper_event_contacts(s);const auto empty=compare_next_keeper_event_contact(begin,ShotContent{});
    require(begin.area_defender_cursor==216 && empty.prefix_complete && empty.state.area_defender_cursor==216 &&
        !begin.human_defense_choices && !begin.area_defense && !empty.state.human_defense_choices && !empty.state.area_defense &&
        empty.state.scheduling->selected_ids==s.scheduling->selected_ids && empty.presentation.empty() && !empty.state.area_contact,
        "Empty event reset unconsumed raw616, fabricated HDC/area bytes or read a numeric provider");
    s=projected();s.human_defense_choices.reset();
    const auto partial=compare_next_keeper_event_contact(begin_keeper_event_contacts(s),content()).state;
    require(!partial.human_defense_choices && partial.area_defense->actions==s.area_defense->actions &&
        partial.area_defense->subtypes==s.area_defense->subtypes,"Four known choice bytes were expanded into fabricated five-slot history");
}
void malformed_aliases_missing_consumed_content_and_replayed_comparison_reject_atomically() {
    const auto ready=begin_keeper_event_contacts(projected());validate_classic_keeper_event_tail(ready);
    const auto before=stamp(ready);auto missing=content();missing.pass_flight_comparison.reset();
    rejects([&]{(void)compare_next_keeper_event_contact(ready,missing);});
    missing=content();missing.defense.moves[2].clear();rejects([&]{(void)compare_next_keeper_event_contact(ready,missing);});
    auto bad=ready;bad.area_defense->subtypes[3]=99;rejects([&]{validate_classic_keeper_event_tail(bad);});
    bad=ready;bad.human_defense_choices.reset();bad.area_defense.reset();rejects([&]{validate_classic_keeper_event_tail(bad);});
    bad=ready;bad.shot_flight=ShotFlightContext{};rejects([&]{validate_classic_keeper_event_tail(bad);});
    const auto compared=compare_next_keeper_event_contact(ready,content()).state;
    rejects([&]{(void)compare_next_keeper_event_contact(compared,content());});
    bad=compared;bad.area_contact->defense_action=5;rejects([&]{validate_classic_keeper_event_tail(bad);});
    bad=compared;bad.special_move_context->move_cost43f=std::uint16_t{51};rejects([&]{validate_classic_keeper_event_tail(bad);});
    require(stamp(ready)==before,"Rejected event comparison changed the immutable source");
}
ShotContent tail_content() {
    auto c=content();c.contact=ContactPreludeContent{};c.contact->field_elapsed[4]=2;c.contact->field_elapsed[5]=1;
    c.contact->defender_status[2]=6;
    c.experience=ExperienceContent{};c.experience->player_mappings[2]=3;
    c.experience->stage_bases[0]=64;c.experience->reward_factors[1]=16;c.experience->reward_factors[2]=16;
    c.movement=FieldPhaseContent{};c.movement->profiles.speeds.resize(1);
    c.movement->geometry.direction_thresholds.fill(65535);return c;
}
PhaseSessionState compared(std::uint16_t power=80,std::uint8_t effect=0) {
    auto s=projected();s.action->power=power;s.action->move_effect=effect;
    return compare_next_keeper_event_contact(begin_keeper_event_contacts(s),tail_content()).state;
}
PhaseSessionState codec_resume(const PhaseSessionState& s) {
    validate_classic_keeper_event_tail(s);
    std::ostringstream bare(std::ios::binary);write_phase_session(bare,s);
    std::istringstream input(bare.str(),std::ios::binary);const auto phase=load_phase_session(input);
    std::ostringstream bare_again(std::ios::binary);write_phase_session(bare_again,phase);
    require(bare.str()==bare_again.str(),"Keeper event CMJSESSION changed represented bytes");
    MatchRuntimeState m{};m.session=phase;m.mode=MatchTimingMode::original_backed;m.random_values_known=true;
    m.retained_defense_action=s.keeper_menu_action;m.ball_fraction=MatchBallFraction{17,211};
    const MatchContentIdentity identity{{41}};std::ostringstream full(std::ios::binary);write_match_save(full,m,identity);
    std::istringstream saved_input(full.str(),std::ios::binary);const auto saved=load_match_save(saved_input,identity);
    std::ostringstream full_again(std::ios::binary);write_match_save(full_again,saved,identity);
    require(full.str()==full_again.str() && saved.ball_fraction->x==17 && saved.ball_fraction->y==211 &&
        saved.retained_defense_action==s.keeper_menu_action &&
        saved.session.human_defense_choices->actions==s.human_defense_choices->actions &&
        saved.session.human_defense_choices->subtypes==s.human_defense_choices->subtypes,
        "Keeper event CMJMATCH confused043D2 with HDCintent5 or lost fractions/history");
    return saved.session;
}
void ready_and_compared_contact_codecs_keep_independent_043d_and_hdc_owners() {
    const auto ready=begin_keeper_event_contacts(projected());const auto restored=codec_resume(ready);
    require(restored.keeper_menu_action==8 && restored.human_defense_choices->actions[0]==5 &&
        !restored.special_move_context->prepared_strength32,"Ready600 codec fabricated current defender facts");
    const auto numeric=codec_resume(compare_next_keeper_event_contact(restored,content()).state);
    require(numeric.phase==FieldSessionPhase::keeper_event_contact_compared && numeric.keeper_menu_action==2 &&
        numeric.area_contact->defense_action==2 && numeric.human_defense_choices->actions[0]==5 &&
        numeric.special_move_context->prepared_strength32==25 && numeric.area_defender_cursor==0,
        "Compared601 codec failed actualstat/HDC/cursor ownership");
}
GeneralPassComparison retained_comparison(const PhaseSessionState& s) {
    const auto& c=*s.area_contact;GeneralPassComparison result{};
    result.defender=s.recovery->opposing_player;result.defense_action=c.defense_action;
    result.preparation.base_strength=static_cast<std::uint8_t>(c.defender_power);
    result.preparation.move_effect=c.effect;result.preparation.stamina_cost=c.cost;
    result.contact={c.defender_power,c.strength,c.loss,c.score,c.result,s.action->power,c.defense_subtype,false};
    return result;
}
void shared_numeric_tail_commits_only_the_result_and_clock_without_caller_routing() {
    const std::array<std::uint16_t,4> powers{80,20,10,1};
    for(unsigned code=0;code<powers.size();++code) {
        const auto s=compared(powers[code],252);require(s.area_contact->result==code,"Invalid synthetic numeric tail result");
        const auto before=stamp(s);auto c=tail_content();c.movement.reset();
        const auto out=apply_general_flight_result_tail(s,retained_comparison(s),2,c);
        require(out.clock==ClockContinuation::ready && out.state.phase==s.phase &&
            out.state.current.field.side==11 && out.state.current.field.ball_owner==19 &&
            out.state.current.field.selected_defenders==2 && !out.state.area_defender_cursor &&
            out.state.scheduling->selected_ids==s.scheduling->selected_ids && out.state.area_contact &&
            out.state.special_move_context->prepared_strength32==25 &&
            out.state.current.field.elapsed==(code<2?1:2) && out.state.current.clock.remaining==(code<2?131:130) &&
            out.state.action->power==(code==1?17:powers[code]) && out.state.experience->totals[3]==(code==2?8:4) &&
            out.state.current.field.roster[1].stamina==440 && out.state.current.field.roster[19].stamina==440 &&
            stamp(s)==before,"Numeric tail dispatched callbacks/C606 or advanced/cleared the caller's prefix");
        if(code==2)require(out.state.current.field.ball_x==112 && out.state.current.field.ball_y==132 &&
            out.state.current.field.ball_cell==s.current.field.ball_cell,"Result2 lost defender high-byte placement or invented a cell write");
    }
}
void actual_script11_returns_without_damage_then_applies_xp_status_and_clock_once() {
    const auto s=compared(80,252);const auto before=stamp(s);FieldEncounterPresentation p{64,0,std::uint8_t{1}};
    const auto out=acknowledge_keeper_event_contact(s,p,tail_content());
    require(out.state.phase==FieldSessionPhase::keeper_event_contact_resolved && out.clock==ClockContinuation::ready &&
        out.state.current.field.roster[1].stamina==440 && out.state.current.field.roster[19].stamina==440 &&
        out.state.experience->totals[3]==4 && out.state.experience->totals[0]==1234 &&
        out.state.current.field.motion[field_motion_index(1)].status==6 && out.state.current.clock.remaining==131 &&
        out.state.current.field.elapsed==1 && !out.state.area_defender_cursor && out.state.area_contact->result==0 &&
        out.state.action->power==80 && out.state.current.field.selected_defenders==2 &&
        out.state.scheduling->selected_ids==s.scheduling->selected_ids &&
        out.state.human_defense_choices->actions==s.human_defense_choices->actions && out.presentation.empty() &&
        out.state.control->facing==64 && !out.state.control->motion_requested && stamp(s)==before,
        "Script11 ignored043B1's callback guard, repeatedenergy, advancedcursor or clearedprefix/elapsed");
    rejects([&]{(void)acknowledge_keeper_event_contact(out.state,p,tail_content());});
}
void effect_observations_reject_as_unconsumed_for_all_results_even_with_effect252() {
    for(const auto power:{std::uint16_t{80},std::uint16_t{20},std::uint16_t{10},std::uint16_t{1}})
        for(const auto effect:{std::uint8_t{0},std::uint8_t{252}}) {
            const auto s=compared(power,effect);const auto before=stamp(s);
            for(const auto sample:{std::uint8_t{0},std::uint8_t{128}}) {
                FieldEncounterPresentation p{};p.effect_random_first=sample;
                rejects([&]{(void)acknowledge_keeper_event_contact(s,p,tail_content());});
                p.effect_random_first.reset();p.result_effect_random_first=std::array<std::uint8_t,2>{sample,sample};
                rejects([&]{(void)acknowledge_keeper_event_contact(s,p,tail_content());});
            }
            const auto out=acknowledge_keeper_event_contact(s,{},tail_content()).state;
            for(unsigned id=0;id<out.current.field.roster.size();++id)
                require(out.current.field.roster[id].stamina==s.current.field.roster[id].stamina,
                    "Guarded script11 consumed a damage effect without an8677 callback");
            require(out.experience->totals[3]==(s.area_contact->result==2?8:4) && stamp(s)==before,
                "No-sample script11 failed numericresult or a rejected sample changed its immutable source");
        }
}
void caller_e603_increment_retains_the_original_prefix_and_elapsed_through_two_contacts() {
    auto s=compared();const auto hdc=*s.human_defense_choices;const auto ids=s.scheduling->selected_ids;
    for(unsigned n=0;n<2;++n) {
        const auto resolved=acknowledge_keeper_event_contact(s,{},tail_content()).state;
        require(resolved.area_defender_cursor==n && resolved.current.field.selected_defenders==2 &&
            resolved.area_contact && resolved.area_contact->cursor==n,"88A8 performed the caller's E603 cursor write early");
        const auto advanced=advance_keeper_event_contact(resolved);const auto& next=advanced.state;
        require(next.phase==FieldSessionPhase::keeper_event_contacts_ready && next.area_defender_cursor==n+1u &&
            advanced.prefix_complete==(n==1) && !next.area_contact && next.current.field.selected_defenders==2 &&
            next.scheduling->selected_ids==ids && next.human_defense_choices->actions==hdc.actions &&
            next.human_defense_choices->subtypes==hdc.subtypes && next.current.field.elapsed==n+1u &&
            next.current.clock.remaining==131u-n && next.experience->totals[3]==4u*(n+1u) &&
            next.special_move_context->prepared_strength32==25,
            "E603 reused the8835 prefixclear policy or repeated/skipped clock/XP");
        rejects([&]{(void)advance_keeper_event_contact(next);});
        if(n==0)s=compare_next_keeper_event_contact(next,tail_content()).state;
    }
}
void added_time_resumes_already_applied_numeric_tails_after_both_codecs() {
    const std::array<std::uint16_t,4> powers{80,20,10,1};
    for(unsigned code=0;code<powers.size();++code) {
        auto s=compared(powers[code],252);require(s.area_contact->result==code,"Invalid synthetic addedtime result");
        s.current.field.random_first=128;s.current.clock.remaining=1;s.current.clock.extra_time=2;s.current.clock.script_flags=64;
        const auto pending=acknowledge_keeper_event_contact(s,{},tail_content());
        require(pending.state.phase==FieldSessionPhase::keeper_event_contact_added_time &&
            pending.clock==ClockContinuation::added_time_presentation && !pending.state.current.clock.remaining &&
            pending.state.current.clock.extra_time==14 && pending.state.current.field.elapsed==(code<2?1:2) &&
            pending.state.action->power==(code==1?17:powers[code]) && pending.state.current.field.roster[1].stamina==440 &&
            pending.state.experience->totals[3]==(code==2?8:4) && !pending.state.area_defender_cursor &&
            pending.state.current.field.selected_defenders==2 && pending.state.current.field.side==11 &&
            pending.state.current.field.ball_owner==19 && pending.state.special_move_context->prepared_strength32==25 &&
            pending.presentation.size()==1 && pending.presentation[0].kind==ControlPresentationKind::display && pending.presentation[0].id==67,
            "Addedtime advanced the caller before67 or lost its already-applied numeric result");
        const auto saved=codec_resume(pending.state);const auto resumed=resume_keeper_event_contact_clock(saved,tail_content());
        const auto phase=code<2?FieldSessionPhase::keeper_event_contact_resolved:
            (code==2?FieldSessionPhase::keeper_event_recovery_pending:FieldSessionPhase::keeper_event_intercepted);
        require(resumed.state.phase==phase && resumed.clock==ClockContinuation::ready &&
            resumed.state.action->power==saved.action->power && resumed.state.current.field.roster[1].stamina==440 &&
            resumed.state.experience->totals==saved.experience->totals && resumed.state.current.clock.extra_time==14 &&
            resumed.state.current.field.elapsed==(code==3?0:(code<2?1:2)) && !resumed.state.area_defender_cursor &&
            resumed.state.current.field.selected_defenders==(code==2?0:2) &&
            resumed.state.scheduling->selected_ids==saved.scheduling->selected_ids && resumed.presentation.empty(),
            "67 ACK repeated numeric effects or lost the result's actual caller continuation");
        const auto resolved=codec_resume(resumed.state);
        rejects([&]{(void)resume_keeper_event_contact_clock(resolved,tail_content());});
        if(code<2) {
            const auto next=advance_keeper_event_contact(resolved).state;
            require(next.area_defender_cursor==1 && next.current.field.selected_defenders==2 && next.current.field.elapsed==1,
                "Resolved67 nonterminal could not resume the actual E603 caller");
        } else rejects([&]{(void)advance_keeper_event_contact(resolved);});
    }
}
void period_end_retains_unconsumed_cursor_prefix_and_numeric_aliases_for_all_results() {
    for(const auto power:{std::uint16_t{80},std::uint16_t{20},std::uint16_t{10},std::uint16_t{1}}) {
        auto s=compared(power,252);s.current.clock.remaining=0;s.current.clock.extra_time=0;
        const auto out=acknowledge_keeper_event_contact(s,{},tail_content());const auto code=s.area_contact->result;
        require(out.clock==ClockContinuation::period_end && out.state.phase==FieldSessionPhase::period_end &&
            !out.state.current.clock.remaining && !out.state.current.clock.extra_time && out.state.current.field.elapsed==(code<2?1:2) &&
            !out.state.area_defender_cursor && out.state.current.field.selected_defenders==2 && out.state.area_contact &&
            out.state.current.field.side==11 && out.state.current.field.ball_owner==19 &&
            out.state.special_move_context->prepared_strength32==25 && out.state.experience->totals[3]==(code==2?8:4) &&
            out.state.current.field.roster[1].stamina==440 && out.state.scheduling->selected_ids==s.scheduling->selected_ids &&
            out.state.human_defense_choices->actions==s.human_defense_choices->actions,
            "Periodend ran the unfinished terminal owner or retired prefix/stat facts before its owning write");
        validate_classic_keeper_event_tail(out.state);(void)codec_resume(out.state);
        rejects([&]{(void)resume_keeper_event_contact_clock(out.state,tail_content());});
    }
}
void terminal_results_keep_raw_history_and_missing_consumed_providers_reject_atomically() {
    auto content=std::make_unique<decltype(tail_content())>(tail_content());
    auto s=std::make_unique<PhaseSessionState>();
    auto out=std::make_unique<decltype(acknowledge_keeper_event_contact(*s,{},*content))>();
    auto missing=std::make_unique<decltype(tail_content())>();
    for(const std::uint16_t power:{std::uint16_t{10},std::uint16_t{1}}) {
        *s=compared(power,252);require(s->area_contact->result>=2,"Synthetic terminalnumeric setup is invalid");
        const auto before=stamp(*s);*out=acknowledge_keeper_event_contact(*s,{},*content);
        const auto code=s->area_contact->result;const auto& next=out->state;
        require(next.phase==(code==2?FieldSessionPhase::keeper_event_recovery_pending:FieldSessionPhase::keeper_event_intercepted) &&
            out->clock==ClockContinuation::ready && next.area_contact && next.area_contact->result==code &&
            !next.area_defender_cursor && next.current.field.selected_defenders==(code==2?0:2) &&
            next.scheduling->selected_ids==s->scheduling->selected_ids && next.human_defense_choices->actions==s->human_defense_choices->actions &&
            next.human_defense_choices->subtypes==s->human_defense_choices->subtypes && next.area_defense->actions==s->area_defense->actions &&
            next.area_defense->subtypes==s->area_defense->subtypes && next.current.clock.remaining==130 &&
            next.current.field.roster[1].stamina==440 && next.experience->totals[3]==(code==2?8:4) &&
            next.current.field.elapsed==(code==2?2:0) && out->presentation.empty() && !next.clearance_race &&
            !next.clearance_flight && !next.ball_trajectory && stamp(*s)==before,
            "Terminal88A8 reused generic prefixclear, fabricated a race/control ACK or lost physical history");
        if(code==2)require(next.current.field.side==11 && next.current.field.ball_owner==19 &&
            next.current.field.ball_x==112 && next.current.field.ball_y==132 && next.current.field.ball_cell==s->current.field.ball_cell &&
            next.special_move_context->prepared_strength32==25,"Result2 changed ballcell/possession or discarded the unconsumed prepared strength");
        else require(next.current.field.side==0 && next.current.field.ball_owner==1 &&
            next.current.field.ball_x==s->current.field.ball_x && next.current.field.ball_y==s->current.field.ball_y &&
            next.current.field.movement_region==static_cast<std::uint8_t>(field_ball_region(s->current.field.ball_x,s->current.field.ball_y)|128u) &&
            !next.special_move_context->prepared_strength32,"Result3 missed ownership/C606 or retained repurposed numeric32 knownness");
        (void)codec_resume(next);rejects([&]{(void)advance_keeper_event_contact(next);});
        rejects([&]{(void)acknowledge_keeper_event_contact(next,{},*content);});
        if(code==3) {
            *missing=*content;missing->movement.reset();
            rejects([&]{(void)acknowledge_keeper_event_contact(*s,{},*missing);});
            require(stamp(*s)==before,"Missing C606 movement partially committed terminal XP/clock/owner");
        }
    }
    *s=compared();*missing=*content;missing->contact.reset();
    rejects([&]{(void)acknowledge_keeper_event_contact(*s,{},*missing);});
    *missing=*content;missing->experience.reset();rejects([&]{(void)acknowledge_keeper_event_contact(*s,{},*missing);});
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]{
        {"role",classifier_owns_only_its_saved_tail_phases_and_not_legacy_flight},
        {"entry",inside_entry_recomputes_cell_then_resets_only_the_owning_cursor},
        {"inside_gate",gate_accepts_general_inside_edges_and_rejects_outside_without_phase_or_position_overlays},
        {"selector_five",selector_five_uses_current_variant_and_bonus_before_pair_six_without_energy_or_hdc_changes},
        {"strength_bonus",low_strength_bonus_saturates_at_byte255_without_wrapping_or_changing_the_word_owner},
        {"intent_scan",intent_scan_skips_nonmatching_slots_and_keeps_the_physical_prefix_on_completion},
        {"knownness",empty_or_partial_choice_history_never_fabricates_a_fifth_or_requires_unused_observations},
        {"atomic",malformed_aliases_missing_consumed_content_and_replayed_comparison_reject_atomically},
        {"contact_codecs",ready_and_compared_contact_codecs_keep_independent_043d_and_hdc_owners},
        {"numeric_tail",shared_numeric_tail_commits_only_the_result_and_clock_without_caller_routing},
        {"script11",actual_script11_returns_without_damage_then_applies_xp_status_and_clock_once},
        {"effect_observation",effect_observations_reject_as_unconsumed_for_all_results_even_with_effect252},
        {"caller_cursor",caller_e603_increment_retains_the_original_prefix_and_elapsed_through_two_contacts},
        {"added_time",added_time_resumes_already_applied_numeric_tails_after_both_codecs},
        {"period_end",period_end_retains_unconsumed_cursor_prefix_and_numeric_aliases_for_all_results},
        {"terminal_tails",terminal_results_keep_raw_history_and_missing_consumed_providers_reject_atomically}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
