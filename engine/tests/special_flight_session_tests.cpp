#include "captain/special_flight_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/field_state_io.hpp"
#include "captain/home_area_shot_session.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/match_save.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {
using namespace captain;
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
template<class F>void rejects(F operation){bool rejected=false;try{operation();}catch(const std::invalid_argument&){rejected=true;}require(rejected,"Malformed special flight operation was accepted");}
PhaseSessionState arrival(unsigned side=0) {
    PhaseSessionState s{};s.phase=FieldSessionPhase::ball_arrival_callback;
    s.action=ActionContext{};s.action->action=0;s.action->power=61;s.action->move_effect=252;s.action->move_flags=101;
    s.control=ControlContext{};s.control->controlled_player=1;
    s.recovery=RecoveryContext{};s.recovery->attack_subtype=131;s.recovery->ball_variant=2;s.recovery->x_jitter_control=3;
    s.scheduling=SchedulingContext{};s.experience=ExperienceState{};s.score=MatchScoreContext{};
    s.special_move_context=SpecialMoveSessionContext{};auto& c=*s.special_move_context;
    c.move_cost43f=std::uint16_t{90};c.prepared_strength32=std::uint16_t{933};
    c.defense_effect445=std::uint8_t{81};c.defense_subtype43e=std::uint8_t{17};
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={4,3,255,255,0};
    s.human_defense_choices->subtypes={3,128,9,255,7};
    auto& f=s.current.field;f.side=static_cast<std::uint8_t>(side);f.ball_owner=static_cast<std::uint8_t>(side+6);
    f.ball_x=side?52:204;f.ball_y=124;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.selected_defenders=2;
    s.scheduling->selected_ids=side?std::array<std::uint8_t,5>{1,2,0,0,0}:std::array<std::uint8_t,5>{12,13,0,0,0};
    for(auto& p:f.roster)p={2,0,400};f.roster[f.ball_owner].stamina=500;
    for(auto& p:f.motion){p.x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|17u);p.y=static_cast<std::uint16_t>((124u<<8)|211u);}
    s.current.clock.remaining=137;s.area_defender_cursor=224;s.area_sequence_result=3;
    s.shot_flight=ShotFlightContext{18,f.ball_cell,255,false};
    s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|17u),
        static_cast<std::uint16_t>((124u<<8)|211u),7,11,3,0};
    validate_phase_session(s);return s;
}
ShotContent content(unsigned result=1) {
    ShotContent c{};c.field_players.ordinary.fill(0);c.field_players.skills.resize(1);
    c.defense.skill_selectors[0]={1,1,1};c.defense.moves[0]={{0,0,23,1}};c.defense.strength_curve.fill(78);
    c.flight=FlightContactContent{};c.flight->defense_actions={0,2};c.flight->eligibility={0,0};
    c.flight->variation={{{1,128},{1,0}}};
    const std::array<std::array<std::uint8_t,4>,4> thresholds{{{80,50,25,0},{200,100,50,0},{220,150,100,0},{230,180,120,0}}};
    c.flight->thresholds[0]=thresholds.at(result);
    c.experience=ExperienceContent{};c.experience->player_mappings[2]=0;
    c.experience->stage_bases[0]=64;c.experience->reward_factors[1]=12;c.experience->reward_factors[2]=12;
    c.contact=ContactPreludeContent{};c.contact->field_elapsed[0]=2;c.contact->field_elapsed[1]=1;c.contact->defender_status[0]=6;
    c.movement=FieldPhaseContent{};c.movement->profiles.speeds.push_back({0,0});
    c.movement->geometry.direction_thresholds.fill(65535);
    for(auto& row:c.movement->targets.on_ball)row.fill(240);
    for(auto& row:c.movement->targets.off_ball)row.fill(240);
    return c;
}
FieldEncounterPresentation observed(std::optional<std::uint8_t> sample=std::uint8_t{128}) {
    FieldEncounterPresentation p{};p.facing=64;p.motion=2;p.display_flags=std::uint8_t{3};p.effect_random_first=sample;return p;
}
std::string field_bytes(const PhaseSessionState& s){std::ostringstream out(std::ios::binary);write_field_state(out,s.current.field);return out.str();}
void entry_only_resets_the_actual_cursor_before_wait_one() {
    const auto source=arrival();const auto unchanged=field_bytes(source);const auto out=begin_special_flight_contacts(source);
    require(out.phase==FieldSessionPhase::flight_contact_pending && !out.area_defender_cursor &&
        out.area_sequence_result==3 && out.current.clock.remaining==137 && out.current.field.roster[6].stamina==500 &&
        !out.area_contact && out.recovery->ball_variant==2 && out.action->move_effect==252,
        "Flight entry prepared/debited a stat or cleared the prior result before actual wait1");
    require(field_bytes(source)==unchanged && source.area_defender_cursor==224,"Flight entry mutated its caller");
    require(is_special_flight_session_state(out),"Actual pending flight contact has no owning role");
    validate_special_flight_session_state(out);
}
void numeric_seven_comparison_preserves_attack_effect_energy_and_low_bytes() {
    for(unsigned side:{0u,11u}) {
        const auto source=begin_special_flight_contacts(arrival(side));const auto unchanged=field_bytes(source);
        const auto out=compare_special_flight_contact(source,content());const auto& aliases=*out.special_move_context;
        const auto id=source.scheduling->selected_ids[0];
        require(out.phase==FieldSessionPhase::flight_contact_result && out.recovery->ball_variant==2 &&
            out.recovery->opposing_player==id && out.area_contact->defense_action==0 && out.area_contact->result==1 &&
            out.area_contact->strength==39 && out.area_contact->loss==9 && out.area_contact->score==100 &&
            aliases.move_cost43f==279 && aliases.prepared_strength32==78 && aliases.defense_effect445==0 && aliases.defense_subtype43e==0,
            "Atomic numeric7/comparison/variant restore lost its actual prepared aliases");
        require(out.action->move_effect==252 && out.action->move_flags==101 && out.action->power==61 &&
            out.current.clock.remaining==137 && field_bytes(out)==unchanged &&
            out.human_defense_choices->subtypes==source.human_defense_choices->subtypes &&
            out.ball_trajectory->x==source.ball_trajectory->x && out.ball_trajectory->y==source.ball_trajectory->y &&
            out.ball_trajectory->vx==7 && out.ball_trajectory->vy==11,
            "Numeric selector7 ran a fabricated script7/debit, applied loss early, or damaged physical history");
        validate_special_flight_session_state(out);
    }
}
void script_eleven_charges_its_target_once_and_then_reduces_result_one_power() {
    const auto compared=compare_special_flight_contact(begin_special_flight_contacts(arrival()),content());
    const auto result=finish_special_flight_contact(compared,observed(),content());
    require(result.route==GeneralPassContactRoute::next_defender && result.state.action->power==52 &&
        result.state.current.field.roster[12].stamina==336 && result.state.current.field.roster[6].stamina==500 &&
        result.state.experience->totals[0]==3 && result.state.current.clock.remaining==136 && result.state.current.field.elapsed==1 &&
        result.state.area_defender_cursor==1 && result.state.current.field.motion[field_motion_index(12)].status==6,
        "Script11/result1 missed single8677 damage, once-only loss, attackerXP, clock, or cursor");
    require(compared.action->power==61 && compared.current.field.roster[12].stamina==400 &&
        result.state.control->facing==64 && result.state.control->motion_requested==2 && result.state.experience->totals[10]==768,
        "Result acknowledgement mutated its input or discarded actual presentation postconditions");
    auto next=result.state;next.phase=FieldSessionPhase::flight_contact_pending;
    validate_special_flight_session_state(next);
    const auto second=compare_special_flight_contact(next,content(0));
    const auto done=finish_special_flight_contact(second,observed(std::uint8_t{0}),content(0));
    require(done.route==GeneralPassContactRoute::loop_complete && !done.state.current.field.selected_defenders &&
        !done.state.current.field.elapsed && done.state.area_defender_cursor==2 && done.state.action->power==52 &&
        done.state.current.field.roster[12].stamina==336 && done.state.current.field.roster[13].stamina==400,
        "Completed flight loop repeated the first defender's effect or cleared its physical cursor");
}
void script_eleven_targets_defender_independently_of_the_comparison_result() {
    for(unsigned code=0;code<4;++code) {
        const auto compared=compare_special_flight_contact(begin_special_flight_contacts(arrival()),content(code));
        require(compared.area_contact->result==code,"Synthetic comparison fixture did not reach its intended result");
        const auto out=finish_special_flight_contact(compared,observed(),content(code));
        require(out.state.current.field.roster[12].stamina==336 && out.state.current.field.roster[6].stamina==500,
            "Flight11 reused keeper/area result-select targeting instead of attack444 to442");
        if(code==2)require(out.route==GeneralPassContactRoute::blocked_ball && out.state.experience->totals[0]==6 &&
            !out.state.current.field.selected_defenders && out.state.current.clock.remaining==135,
            "Blocked flight lost its double defenderXP or two-tick prelude");
        if(code==3)require(out.route==GeneralPassContactRoute::intercepted && out.state.current.field.side==11 &&
            out.state.current.field.ball_owner==12 && !out.state.current.field.elapsed,
            "Flight interception did not return its original control route");
    }
}
void added_time_resume_does_not_repeat_effect_loss_xp_or_clock() {
    auto source=arrival();source.current.clock.remaining=1;source.current.clock.extra_time=2;
    const auto compared=compare_special_flight_contact(begin_special_flight_contacts(source),content());
    const auto pending=finish_special_flight_contact(compared,observed(),content());
    require(pending.route==GeneralPassContactRoute::added_time && pending.state.action->power==52 &&
        pending.state.current.field.roster[12].stamina==336 && pending.state.experience->totals[0]==3 &&
        !pending.state.current.clock.remaining && pending.state.current.clock.extra_time==2 && !pending.state.area_defender_cursor,
        "Added-time boundary discarded already-applied result effects");
    auto ack=pending.state;ack.phase=FieldSessionPhase::flight_contact_added_time;
    validate_special_flight_session_state(ack);
    const auto resumed=resume_special_flight_contact_after_clock(ack,content());
    require(resumed.route==GeneralPassContactRoute::next_defender && resumed.state.action->power==52 &&
        resumed.state.current.field.roster[12].stamina==336 && resumed.state.experience->totals[0]==3 &&
        resumed.state.current.clock.extra_time==2 && resumed.state.area_defender_cursor==1,
        "Added-time resume repeated the script11 effect or result clock/loss/reward");
}
void missing_or_wrong_observations_reject_atomically_and_known_zero_is_retained() {
    const auto compared=compare_special_flight_contact(begin_special_flight_contacts(arrival()),content());const auto unchanged=field_bytes(compared);
    rejects([&]{(void)finish_special_flight_contact(compared,observed({}),content());});
    auto invalid=observed();invalid.facing=3;
    rejects([&]{(void)finish_special_flight_contact(compared,invalid,content());});
    require(field_bytes(compared)==unchanged && compared.action->power==61,"Rejected script11 acknowledgement changed source bytes");
    const auto zero=finish_special_flight_contact(compared,observed(std::uint8_t{0}),content());
    require(zero.state.current.field.roster[12].stamina==400,"Explicit zero F3 sample was treated as absent or as a forced hit");
    auto safe=compared;safe.action->move_effect=128;
    require(finish_special_flight_contact(safe,observed({}),content()).state.current.field.roster[12].stamina==400,
        "Non-hitting masked effect required an invented call sample");
}
void blocked_added_time_retains_the_stale_arrival_cell_after_defender_snap() {
    auto source=arrival();source.current.clock.remaining=1;source.current.clock.extra_time=2;
    auto& defender=source.current.field.motion[field_motion_index(12)];defender.x=static_cast<std::uint16_t>((100u<<8)|9u);
    defender.y=static_cast<std::uint16_t>((100u<<8)|13u);
    const auto compared=compare_special_flight_contact(begin_special_flight_contacts(source),content(2));
    const auto pending=finish_special_flight_contact(compared,observed(),content(2));
    require(pending.route==GeneralPassContactRoute::added_time && pending.state.current.field.ball_x==100 &&
        pending.state.current.field.ball_y==100 && pending.state.current.field.ball_cell==233 &&
        (pending.state.ball_trajectory->x&255u)==17 && (pending.state.ball_trajectory->y&255u)==211,
        "Blocked flight clock recomputed the saved cell or replaced the incoming ball low bytes");
    auto ack=pending.state;ack.phase=FieldSessionPhase::flight_contact_added_time;
    validate_special_flight_session_state(ack);
    const auto resumed=resume_special_flight_contact_after_clock(ack,content(2));
    require(resumed.route==GeneralPassContactRoute::blocked_ball && resumed.state.experience->totals[0]==6 &&
        resumed.state.current.field.roster[12].stamina==336 && resumed.state.current.field.ball_cell==233,
        "Blocked clock resume repeated reward/damage or dropped the actual retained cell");
}
void malformed_phase_prefix_content_and_aliases_are_rejected() {
    const auto source=arrival();auto bad=source;bad.phase=FieldSessionPhase::ball_already_arrived;
    rejects([&]{(void)begin_special_flight_contacts(bad);});
    bad=source;bad.scheduling->selected_ids[1]=12;rejects([&]{(void)begin_special_flight_contacts(bad);});
    bad=source;bad.shot_flight->counter=102;rejects([&]{(void)begin_special_flight_contacts(bad);});
    const auto pending=begin_special_flight_contacts(source);auto c=content();c.flight.reset();
    rejects([&]{(void)compare_special_flight_contact(pending,c);});
    c=content();c.flight->defense_actions[0]=2;rejects([&]{(void)compare_special_flight_contact(pending,c);});
    const auto compared=compare_special_flight_contact(pending,content());
    bad=compared;bad.special_move_context->prepared_strength32=std::uint16_t{79};rejects([&]{validate_special_flight_session_state(bad);});
    bad=compared;bad.ball_trajectory->flags=1;rejects([&]{validate_special_flight_session_state(bad);});
    rejects([&]{(void)compare_special_flight_contact(compared,content());});
    rejects([&]{(void)resume_special_flight_contact_after_clock(compared,content());});
}
void actual_blocked_and_intercepted_handoffs_keep_their_physical_flight_history() {
    for(unsigned code:{2u,3u}) {
        const auto source=compare_special_flight_contact(begin_special_flight_contacts(arrival()),content(code));
        auto terminal=finish_special_flight_contact(source,observed(),content(code)).state;
        terminal.phase=code==2?FieldSessionPhase::ball_recovery:FieldSessionPhase::player_control;
        require(is_special_flight_terminal_state(terminal),"Actual flight terminal has no truthful owning role");
        validate_special_flight_terminal_state(terminal);
        require(terminal.shot_flight && terminal.ball_trajectory && terminal.human_defense_choices &&
            terminal.ball_trajectory->vx==7 && terminal.ball_trajectory->vy==11 &&
            (terminal.ball_trajectory->x&255u)==17 && (terminal.ball_trajectory->y&255u)==211 &&
            terminal.action->move_effect==252 && terminal.action->move_flags==101,
            "Flight terminal fabricated an empty prefix/context or retired modeled trajectory history");
        require(code==2?bool(terminal.special_move_context->prepared_strength32):!terminal.special_move_context->prepared_strength32,
            "Scratch32 knownness was retired before movement or retained after actual C606");
        auto wrong=terminal;wrong.area_sequence_result=static_cast<std::uint8_t>(code==2?3:2);
        rejects([&]{validate_special_flight_terminal_state(wrong);});
        wrong=terminal;wrong.recovery->opposing_player=11;
        rejects([&]{validate_special_flight_terminal_state(wrong);});
    }
}
void prepared_control_replaces_ball_high_bytes_but_keeps_inactive_flight_history() {
    auto ready=finish_special_flight_contact(compare_special_flight_contact(
        begin_special_flight_contacts(arrival()),content(3)),observed(),content(3)).state;
    ready.phase=FieldSessionPhase::control_ready;auto& f=ready.current.field;
    auto& carrier=f.motion[field_motion_index(f.ball_owner)];carrier.x=static_cast<std::uint16_t>((100u<<8)|9u);
    carrier.y=static_cast<std::uint16_t>((108u<<8)|13u);
    f.ball_x=100;f.ball_y=108;f.ball_cell=field_cell_at(100,108);f.selected_defenders=0;f.movement_region=255;
    ready.scheduling->selected_ids.fill(0);ready.recovery->ball_variant=0;ready.recovery->opposing_player=0;
    ready.control->decision_timer=10;ready.control->travel_accumulator=0;ready.control->display_parameter=2;
    ready.control->motion_requested=0;ready.current.clock.script_flags=128;ready.current.clock.ball_mode=128;
    ready.ball_trajectory->x=static_cast<std::uint16_t>((100u<<8)|17u);
    ready.ball_trajectory->y=static_cast<std::uint16_t>((108u<<8)|211u);
    require(is_special_flight_terminal_state(ready),"Prepared control lost its genuine inactive flight history role");
    validate_special_flight_terminal_state(ready);
    require(ready.shot_flight->destination==233 && ready.current.field.ball_cell!=233 &&
        ready.area_sequence_result==3 && ready.area_defender_cursor==0 && ready.human_defense_choices->subtypes[3]==255,
        "Prepared control normalized inactive destination/result/cursor/HDC bytes");
    auto stale=ready;stale.ball_trajectory->x=static_cast<std::uint16_t>((204u<<8)|17u);
    rejects([&]{validate_special_flight_terminal_state(stale);});
    auto invalid=ready;invalid.control->decision_timer=9;
    rejects([&]{validate_special_flight_terminal_state(invalid);});
}
void period_end_keeps_the_active_prefix_and_prepared_strength_before_movement() {
    for(unsigned side:{0u,11u})for(unsigned code=0;code<4;++code) {
        auto source=arrival(side);source.current.clock.remaining=0;source.current.clock.extra_time=0;
        const auto id=source.scheduling->selected_ids[0];
        if(code==2) {
            auto& defender=source.current.field.motion[field_motion_index(id)];
            defender.x=static_cast<std::uint16_t>((100u<<8)|9u);defender.y=static_cast<std::uint16_t>((108u<<8)|13u);
        }
        const auto compared=compare_special_flight_contact(begin_special_flight_contacts(source),content(code));
        const auto out=finish_special_flight_contact(compared,observed(),content(code));
        require(out.route==GeneralPassContactRoute::period_end && out.state.current.field.side==side &&
            out.state.current.field.ball_owner==side+6 && out.state.current.field.selected_defenders==2 &&
            !out.state.area_defender_cursor && out.state.special_move_context->prepared_strength32==78 &&
            out.state.current.field.roster[id].stamina==336,
            "Whistle advanced the flight cursor, transferred possession, or retired32 before C606");
        auto whistle=out.state;whistle.phase=FieldSessionPhase::period_end;
        require(is_special_flight_terminal_state(whistle),"Period dispatch lost the actual active flight history");
        validate_special_flight_terminal_state(whistle);
        auto invalid=whistle;invalid.current.clock.extra_time=invalid.current.field.elapsed;
        rejects([&]{validate_special_flight_terminal_state(invalid);});
        invalid=whistle;invalid.special_move_context->prepared_strength32.reset();
        rejects([&]{validate_special_flight_terminal_state(invalid);});
    }
}
PhaseSessionState recovered_flight(std::uint8_t x,std::uint8_t y,std::uint8_t random_second) {
    auto input=arrival();auto& defender=input.current.field.motion[field_motion_index(12)];
    defender.x=static_cast<std::uint16_t>((unsigned(x)<<8)|9u);defender.y=static_cast<std::uint16_t>((unsigned(y)<<8)|13u);
    auto blocked=finish_special_flight_contact(compare_special_flight_contact(
        begin_special_flight_contacts(input),content(2)),observed(),content(2)).state;
    blocked.phase=FieldSessionPhase::ball_recovery;blocked.current.field.random_first=0;
    blocked.current.field.random_second=random_second;
    const auto recovered=recover_general_blocked_pass(blocked,*blocked.ball_trajectory,content(2));
    auto state=recovered.state;state.ball_trajectory=recovered.trajectory;
    if(recovered.restart)state.phase=FieldSessionPhase::boundary_restart;
    else {state.phase=FieldSessionPhase::restart_area_entry;state.special_move_context->prepared_strength32.reset();}
    return state;
}
void recovered_flight_keeps_stale_cell_and_old_choices_through_its_actual_area_gate() {
    auto area=recovered_flight(196,124,0);
    require(in_field_goal_area(area.current.field.ball_x,area.current.field.ball_y) &&
        area.current.field.ball_cell==233 && field_cell_at(area.current.field.ball_x,area.current.field.ball_y)!=233,
        "Synthetic recovery did not exercise a retained stale arrival cell");
    require(is_special_flight_terminal_state(area),"Actual recovered flight lost its556 owning role");
    validate_special_flight_terminal_state(area);
    area.phase=FieldSessionPhase::keeper_area_prepared;area.keeper_area=KeeperAreaContext{};
    area.action->menu_route=static_cast<std::uint8_t>((area.current.field.ball_x<80?0:11)==area.current.field.side?2:1);
    validate_special_flight_terminal_state(area);
    require(area.human_defense_choices->actions==std::array<std::uint8_t,5>{4,3,255,255,0} &&
        area.area_sequence_result==2 && !area.area_defender_cursor && !area.special_move_context->prepared_strength32,
        "Fresh65 treated old HDC/contact history as active new choices or restored unrepresented32");
    auto invalid=area;invalid.action->menu_route=static_cast<std::uint8_t>(3-area.action->menu_route);
    rejects([&]{validate_special_flight_terminal_state(invalid);});
    auto plain=recovered_flight(132,124,0);
    require(!in_field_goal_area(plain.current.field.ball_x,plain.current.field.ball_y),"Synthetic no-area recovery stayed in the goal area");
    validate_special_flight_terminal_state(plain);
    plain.phase=FieldSessionPhase::restart_possession_pending;validate_special_flight_terminal_state(plain);
    plain.phase=FieldSessionPhase::restart_control_entry;validate_special_flight_terminal_state(plain);
    require(plain.current.field.ball_cell==233 && plain.area_sequence_result==2 && plain.shot_flight->counter==255,
        "No-area44 handoff normalized old physical flight bytes");
    auto outside=recovered_flight(200,124,1);
    require(outside.phase==FieldSessionPhase::boundary_restart && field_cell_at(outside.current.field.ball_x,outside.current.field.ball_y)==255,
        "Synthetic blocked recovery did not reach its genuine outside branch");
    validate_special_flight_terminal_state(outside);
    require(outside.recovery->attack_subtype==131 && outside.special_move_context->prepared_strength32==78,
        "Outside cleanup invented a C606 or cleared the retained special attack subtype");
    invalid=outside;invalid.current.field.motion[0].status=1;
    rejects([&]{validate_special_flight_terminal_state(invalid);});
}
void recovered_flight_control_allows_result_two_after_actual_movement() {
    auto ready=recovered_flight(132,124,0);ready.phase=FieldSessionPhase::control_ready;
    ready.current.field.ball_cell=field_cell_at(ready.current.field.ball_x,ready.current.field.ball_y);
    ready.recovery->ball_variant=0;ready.control->decision_timer=10;
    validate_special_flight_terminal_state(ready);
    require(ready.area_sequence_result==2 && !ready.special_move_context->prepared_strength32 &&
        ready.shot_flight->destination==233 && ready.ball_trajectory->vx==7 && ready.ball_trajectory->vy==11,
        "Recovered control dropped inactive flight metadata or fabricated a new trajectory");
    auto invalid=ready;invalid.area_sequence_result=1;rejects([&]{validate_special_flight_terminal_state(invalid);});
}
void terminal_dispatch_requires_the_actual_shot_field_contact_role() {
    auto home=recovered_flight(132,124,0);
    home.keeper_area=KeeperAreaContext{};
    home.area_contact.reset();
    for(auto phase:{FieldSessionPhase::restart_area_entry,FieldSessionPhase::restart_possession_pending,
                    FieldSessionPhase::restart_control_entry}) {
        home.phase=phase;
        validate_home_area_shot_continuation_state(home);
        require(!is_special_flight_terminal_state(home),
            "Flight dispatch hijacked valid home keeper history without a flight field contact");
    }
    auto late=recovered_flight(132,124,0);late.keeper_area=KeeperAreaContext{};
    require(is_special_flight_terminal_state(late),
        "Shared home-origin late flight contact was rejected despite the actual numeric0 contact role");
    validate_special_flight_terminal_state(late);
    auto pass=late;pass.action->action=1;pass.saved_ball_flight_flag=1;pass.ball_trajectory->flags=1;
    pass.area_contact->defense_action=2;
    require(!is_special_flight_terminal_state(pass),"Shot dispatch hijacked a pass contact handoff");
    auto prefix=late;prefix.area_contact->defense_action=3;
    require(!is_special_flight_terminal_state(prefix),"Shot dispatch hijacked an initial area contact");
    auto keeper=late;keeper.keeper_decision=KeeperDecisionContext{};
    require(!is_special_flight_terminal_state(keeper),"Shot dispatch hijacked an active keeper decision");
}
PhaseSessionState unknown_hdc_roundtrip(const PhaseSessionState& source) {
    std::ostringstream phase(std::ios::binary);write_phase_session(phase,source);
    std::istringstream phase_input(phase.str(),std::ios::binary);const auto restored=load_phase_session(phase_input);
    require(!restored.human_defense_choices,"Phase codec fabricated unknown HDC history");
    MatchRuntimeState match{};match.session=restored;match.mode=MatchTimingMode::original_backed;
    match.random_values_known=true;match.retained_defense_action=std::uint8_t{0};match.ball_fraction=MatchBallFraction{17,211};
    MatchContentIdentity identity{};identity[0]=1;
    std::ostringstream saved(std::ios::binary);write_match_save(saved,match,identity);
    std::istringstream saved_input(saved.str(),std::ios::binary);const auto result=load_match_save(saved_input,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,result,identity);
    require(saved.str()==again.str() && !result.session.human_defense_choices && result.ball_fraction->x==17 &&
        result.ball_fraction->y==211,"Match codec fabricated HDC or changed the actual low bytes");return result.session;
}
void shot_flight_never_requires_or_fabricates_unread_human_choice_history() {
    auto source=arrival();source.human_defense_choices.reset();
    auto& defender=source.current.field.motion[field_motion_index(12)];
    defender.x=static_cast<std::uint16_t>((132u<<8)|9u);defender.y=static_cast<std::uint16_t>((124u<<8)|13u);
    const auto compared=unknown_hdc_roundtrip(compare_special_flight_contact(begin_special_flight_contacts(source),content(2)));
    auto blocked=finish_special_flight_contact(compared,observed(),content(2)).state;blocked.phase=FieldSessionPhase::ball_recovery;
    blocked=unknown_hdc_roundtrip(blocked);
    const auto recovered=recover_general_blocked_pass(blocked,*blocked.ball_trajectory,content(2));
    require(!recovered.restart,"Unknown-HDC synthetic recovery unexpectedly went outside");
    auto inside=recovered.state;inside.ball_trajectory=recovered.trajectory;inside.phase=FieldSessionPhase::restart_area_entry;
    inside.special_move_context->prepared_strength32.reset();inside=unknown_hdc_roundtrip(inside);
    require(!inside.human_defense_choices && inside.area_sequence_result==2 && inside.shot_flight->counter==255 &&
        !inside.special_move_context->prepared_strength32,"Unread raw choice bytes became known during numeric flight/recovery");
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]={
        {"entry",entry_only_resets_the_actual_cursor_before_wait_one},
        {"numeric",numeric_seven_comparison_preserves_attack_effect_energy_and_low_bytes},
        {"result_one",script_eleven_charges_its_target_once_and_then_reduces_result_one_power},
        {"all_results",script_eleven_targets_defender_independently_of_the_comparison_result},
        {"added_time",added_time_resume_does_not_repeat_effect_loss_xp_or_clock},
        {"observations",missing_or_wrong_observations_reject_atomically_and_known_zero_is_retained},
        {"blocked_clock",blocked_added_time_retains_the_stale_arrival_cell_after_defender_snap},
        {"terminal_roles",actual_blocked_and_intercepted_handoffs_keep_their_physical_flight_history},
        {"control_history",prepared_control_replaces_ball_high_bytes_but_keeps_inactive_flight_history},
        {"period_history",period_end_keeps_the_active_prefix_and_prepared_strength_before_movement},
        {"recovery_roles",recovered_flight_keeps_stale_cell_and_old_choices_through_its_actual_area_gate},
        {"recovered_control",recovered_flight_control_allows_result_two_after_actual_movement},
        {"terminal_dispatch",terminal_dispatch_requires_the_actual_shot_field_contact_role},
        {"unknown_hdc",shot_flight_never_requires_or_fabricates_unread_human_choice_history},
        {"guards",malformed_phase_prefix_content_and_aliases_are_rejected}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& error){++failed;std::cerr<<"FAIL "<<test.first<<": "<<error.what()<<'\n';}
    return failed?1:0;
}
