#include "captain/classic_field_pass_session.hpp"
#include "captain/phase_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/ball_flight_session.hpp"
#include "captain/field_encounter_session.hpp"
#include "captain/field_state_io.hpp"
#include "captain/control_session.hpp"
#include "captain/classic_control_history.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/match_save.hpp"
#include "captain/match_client.hpp"
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F>void rejects(F run) {
    bool rejected=false;try{run();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Malformed saved field pass was accepted");
}
PhaseSessionState fixture(FieldSessionPhase phase=FieldSessionPhase::ordinary_pass_flight_ready,
    std::uint8_t side=0,std::uint8_t action=1) {
    PhaseSessionState s{};s.phase=phase;s.lifecycle=ClassicMatchLifecycleContext{};
    s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{4};
    s.action=ActionContext{};s.action->action=action;s.action->power=91;s.action->move_flags=7;
    s.recovery=RecoveryContext{};s.recovery->x_jitter_control=64;
    s.control=ControlContext{};s.control->controlled_player=3;
    s.scheduling=SchedulingContext{};s.experience=ExperienceState{};s.experience->opponent_stage=1;
    s.score=MatchScoreContext{2,1,199};s.current.clock.remaining=123;
    auto& f=s.current.field;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+6);
    f.ball_x=108;f.ball_y=120;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
    for(auto& m:f.motion)m={static_cast<std::uint16_t>(132u<<8),static_cast<std::uint16_t>(132u<<8),0,0};
    s.area_ai_target=PhaseSessionState::AreaAiTarget{static_cast<std::uint8_t>(side+7),101,0};
    s.shot_flight=ShotFlightContext{9,101,255,false};s.saved_ball_flight_flag=1;
    s.area_defender_cursor=4;s.area_sequence_result=3;
    if(phase==FieldSessionPhase::ordinary_pass_flight_arrival || phase==FieldSessionPhase::ordinary_pass_received ||
       phase==FieldSessionPhase::ordinary_free_pass_contest_winner) {
        f.ball_x=116;f.ball_y=124;f.ball_cell=101;
    }
    if(phase==FieldSessionPhase::ordinary_pass_received || phase==FieldSessionPhase::ordinary_pass_recipient_positioned ||
       phase==FieldSessionPhase::ordinary_free_pass_contest_winner)f.ball_owner=static_cast<std::uint8_t>(side+7);
    if(phase==FieldSessionPhase::ordinary_pass_recipient_positioned) {
        f.ball_x=132;f.ball_y=132;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
    }
    if(phase==FieldSessionPhase::ordinary_free_pass_contest_winner){s.area_ai_target->recipient=255;f.elapsed=1;}
    s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|17u),
        static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|211u),256,0,64,1};
    return s;
}
void classifier_has_no_legacy_overlay() {
    auto s=fixture();require(is_saved_classic_field_pass(s),"Typed saved flight was not recognized");
    auto bad=s;bad.lifecycle.reset();require(!is_saved_classic_field_pass(bad),"Legacy flight acquired new admission");
    bad=s;bad.action.reset();require(!is_saved_classic_field_pass(bad),"Missing action acquired flight ownership");
    bad=s;bad.action->action=0;require(!is_saved_classic_field_pass(bad),"Shot acquired pass ownership");
    bad=s;bad.saved_ball_flight_flag=0;require(!is_saved_classic_field_pass(bad),"Flag0 acquired pass ownership");
    bad=s;bad.phase=FieldSessionPhase::ordinary_pass_control_entry;
    require(is_saved_classic_field_pass(bad),"Stale control tuple escaped validation");
    bad.area_ai_target.reset();bad.shot_flight.reset();bad.ball_trajectory.reset();
    require(!is_saved_classic_field_pass(bad),"Actual tuple-free control350 acquired flight ownership");
}
void owning_phases_both_sides_and_actions() {
    for(const auto side:{0,11})for(const auto action:{1,3})
        for(const auto phase:{FieldSessionPhase::ordinary_pass_flight_ready,FieldSessionPhase::ordinary_pass_flight_callback,
            FieldSessionPhase::ordinary_pass_flight_arrival,FieldSessionPhase::ordinary_pass_received,
            FieldSessionPhase::ordinary_pass_recipient_positioned,FieldSessionPhase::ordinary_free_pass_contest_winner}) {
            const auto s=fixture(phase,static_cast<std::uint8_t>(side),static_cast<std::uint8_t>(action));
            require(is_saved_classic_field_pass(s),"Actual pass phase lost typed ownership");validate_saved_classic_field_pass(s);
        }
}
void recipient_position_is_a_later_writer_than_the_target() {
    auto s=fixture(FieldSessionPhase::ordinary_pass_recipient_positioned);
    require(s.current.field.ball_cell!=s.area_ai_target->cell,"Fixture did not retain a stale target");
    validate_saved_classic_field_pass(s);s.ball_trajectory->x^=0x100u;
    rejects([&]{validate_saved_classic_field_pass(s);});
    s=fixture(FieldSessionPhase::ordinary_free_pass_contest_winner);s.current.field.elapsed=0;
    auto& owner=s.current.field.motion[field_motion_index(s.current.field.ball_owner)];
    owner.x=static_cast<std::uint16_t>(unsigned(s.current.field.ball_x)<<8);
    owner.y=static_cast<std::uint16_t>(unsigned(s.current.field.ball_y)<<8);
    validate_saved_classic_field_pass(s);owner.x^=0x100u;rejects([&]{validate_saved_classic_field_pass(s);});
}
void active_prefixes_have_side_specific_capacity() {
    for(const auto side:{0,11}) {
        auto s=fixture(FieldSessionPhase::ordinary_pass_flight_callback,static_cast<std::uint8_t>(side));
        const auto count=side==0?5u:4u;s.current.field.selected_defenders=static_cast<std::uint8_t>(count);
        for(unsigned n=0;n<count;++n)s.scheduling->selected_ids[n]=static_cast<std::uint8_t>((side==0?12u:1u)+n);
        validate_saved_classic_field_pass(s);
        s.scheduling->selected_ids[1]=s.scheduling->selected_ids[0];
        validate_saved_classic_field_pass(s); // Different cell selections can append the same defender.
        auto bad=s;bad.current.field.selected_defenders=static_cast<std::uint8_t>(count+1);
        rejects([&]{validate_saved_classic_field_pass(bad);});
        bad=s;bad.scheduling->selected_ids[0]=static_cast<std::uint8_t>(side^11);
        rejects([&]{validate_saved_classic_field_pass(bad);});
    }
}
void inactive_physical_history_is_not_a_menu() {
    auto s=fixture();s.keeper_menu_action=std::uint8_t{254};s.area_sequence_result=197;s.area_defender_cursor=255;
    s.scheduling->selected_ids.fill(255);s.recovery->attack_subtype=129;
    s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->cursor622=std::uint8_t{255};
    s.special_move_context->defense_subtype43e=std::uint8_t{154};s.shot_flight->distance=0;
    require(!s.current.field.selected_defenders && !s.current.field.elapsed && !s.area_contact,
        "Inactive history fixture unexpectedly owns a current comparison");
    validate_saved_classic_field_pass(s);
}
void tuple_and_projection_mismatches_reject() {
    const auto good=fixture();validate_saved_classic_field_pass(good);
    for(unsigned which=0;which<10;++which) {
        auto s=good;
        switch(which) {
        case 0:s.area_ai_target.reset();break;case 1:s.shot_flight.reset();break;case 2:s.ball_trajectory.reset();break;
        case 3:s.area_ai_target->cell=240;break;case 4:s.shot_flight->destination=100;break;
        case 5:s.ball_trajectory->flags=0;break;case 6:s.ball_trajectory->direction=63;break;
        case 7:s.current.field.ball_cell=240;break;case 8:s.current.field.ball_x=40;break;
        default:s.area_ai_target->cost=1;break;
        }rejects([&]{validate_saved_classic_field_pass(s);});
    }
}
void physical_owners_and_unrelated_operations_reject() {
    const auto good=fixture();validate_saved_classic_field_pass(good);
    for(unsigned which=0;which<14;++which) {
        auto s=good;
        switch(which) {
        case 0:s.current.field.side=15;break;case 1:s.current.field.ball_owner=0;break;
        case 2:s.area_ai_target->recipient=12;break;case 3:s.current.field.teams[1].formation=4;break;
        case 4:s.current.field.teams[0].defense_tactic=3;break;case 5:s.recovery->ball_variant=3;break;
        case 6:s.recovery->game_mode=6;break;case 7:s.area_contact.emplace();break;
        case 8:s.keeper_area.emplace();break;case 9:s.original_penalty.emplace();break;
        case 10:s.boundary_restart.emplace();break;case 11:s.ordinary_pass_candidates.emplace();break;
        case 12:s.special_move_context.emplace();break;
        default:s.special_move_context.emplace();s.special_move_context->menu.emplace();break;
        }rejects([&]{validate_saved_classic_field_pass(s);});
    }
}
void reception_winner_and_control_ownership_are_distinct() {
    auto received=fixture(FieldSessionPhase::ordinary_pass_received);validate_saved_classic_field_pass(received);
    auto bad=received;bad.current.field.ball_owner=6;rejects([&]{validate_saved_classic_field_pass(bad);});
    bad=received;bad.area_ai_target->recipient=255;rejects([&]{validate_saved_classic_field_pass(bad);});
    bad=received;bad.current.field.selected_defenders=1;bad.scheduling->selected_ids[0]=12;
    rejects([&]{validate_saved_classic_field_pass(bad);});
    auto race=fixture(FieldSessionPhase::ordinary_free_pass_contest_winner);validate_saved_classic_field_pass(race);
    bad=race;bad.area_ai_target->recipient=7;rejects([&]{validate_saved_classic_field_pass(bad);});
    bad=race;bad.current.field.elapsed=2;rejects([&]{validate_saved_classic_field_pass(bad);});
    bad=fixture();bad.phase=FieldSessionPhase::ordinary_pass_control_entry;
    rejects([&]{validate_saved_classic_field_pass(bad);});
}
std::string phase_bytes(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
std::string match_bytes(const MatchRuntimeState& s,const MatchContentIdentity& identity) {
    std::ostringstream out(std::ios::binary);write_match_save(out,s,identity);return out.str();
}
void retained_control_codecs(const PhaseSessionState& s) {
    const std::array<std::uint8_t,5> actions{4,3,255,244,6},subtypes{255,128,127,0,244};
    require(s.human_defense_choices && s.human_defense_choices->actions==actions &&
        s.human_defense_choices->subtypes==subtypes && s.keeper_menu_action==197,
        "Pass-to-control discarded physical HDC/fifth choice or inactive043D");
    validate_phase_session(s);const auto bare=phase_bytes(s);std::istringstream phase(bare,std::ios::binary);
    require(phase_bytes(load_phase_session(phase))==bare,"Pass-to-control HDC/043D changed through CMJSESSION");
    auto m=std::make_unique<MatchRuntimeState>();m->session=s;m->mode=MatchTimingMode::original_backed;m->random_values_known=false;
    m->retained_defense_action=std::uint8_t{197};m->ball_fraction=MatchBallFraction{17,211};const MatchContentIdentity identity{{91}};
    const auto full=match_bytes(*m,identity);m.reset();
    std::istringstream saved(full,std::ios::binary);const auto restored=std::make_unique<MatchRuntimeState>(load_match_save(saved,identity));
    require(match_bytes(*restored,identity)==full && phase_bytes(restored->session)==bare &&
        restored->retained_defense_action==197 && restored->session.keeper_menu_action==197 &&
        restored->ball_fraction->x==17 && restored->ball_fraction->y==211,
        "Pass-to-control CMJMATCH changed all-ten HDC transport, physical043D or independent LOW fractions");
}
void positioned_pass_retires_flight_then_prepares_control(std::uint8_t side,std::uint8_t action) {
    auto s=fixture(FieldSessionPhase::ordinary_pass_recipient_positioned,side,action);
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={4,3,255,244,6};
    s.human_defense_choices->subtypes={255,128,127,0,244};s.keeper_menu_action=std::uint8_t{197};
    s.scheduling->selected_ids={250,0,11,255,83};s.current.field.random_first=173;s.current.field.random_second=211;
    for(auto& p:s.current.field.roster)p={2,0,440};
    s.experience->totals[0]=1234;s.experience->totals[10]=0x022b;
    s.current.clock.script_flags=16;s.current.clock.ball_mode=32;
    s.control->last_carrier_cell=128;s.control->travel_accumulator=199;s.control->motion_requested=23;
    s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->flags448=std::uint8_t{0};
    s.special_move_context->move_cost43f=std::uint16_t{79};s.special_move_context->defense_subtype43e=std::uint8_t{154};
    require(is_saved_classic_field_pass(s),"Positioned pass fixture did not own an actual flight tuple");
    validate_saved_classic_field_pass(s);retained_control_codecs(s);const auto before=phase_bytes(s);
    rejects([&]{(void)continue_ordinary_pass_control(s,32);});
    require(phase_bytes(s)==before,"Rejected control facing mutated its valid positioned-pass input");
    // This is the numeric post-presentation handoff. The explicit64 does not
    // stand in for execution of the original presentation engine.
    const auto continued=continue_ordinary_pass_control(s,64);
    require(phase_bytes(s)==before,"Pass continuation changed its positioned predecessor");
    require(continued.phase==FieldSessionPhase::ordinary_pass_control_entry && continued.control->facing==64 &&
        !continued.area_ai_target && !continued.shot_flight && !continued.ball_trajectory &&
        !is_saved_classic_field_pass(continued),
        "Control350 retained a live pass tuple or acquired active field-pass ownership");
    rejects([&]{validate_saved_classic_field_pass(continued);});
    auto expected=s;expected.phase=FieldSessionPhase::ordinary_pass_control_entry;expected.control->facing=64;
    expected.area_ai_target.reset();expected.shot_flight.reset();expected.ball_trajectory.reset();
    require(phase_bytes(continued)==phase_bytes(expected),
        "Positioned-pass handoff wrote RNG, clock, preparation or raw history beyond retiring its flight tuple");
    retained_control_codecs(continued);const auto control_before=phase_bytes(continued);
    const auto setup=prepare_session_control(continued);const auto& out=setup.state;
    require(phase_bytes(continued)==control_before,"Control setup mutated its actual350 predecessor");
    require(out.phase==FieldSessionPhase::control_ready && is_saved_classic_control(out) &&
        !out.area_ai_target && !out.shot_flight && !out.ball_trajectory && !is_saved_classic_field_pass(out),
        "E233 setup did not leave the retired flight at generic control9");
    require(out.current.clock.remaining==s.current.clock.remaining && out.current.clock.extra_time==s.current.clock.extra_time &&
        out.current.clock.script_flags==128 && out.current.clock.ball_mode==128 && !out.current.field.elapsed &&
        out.current.field.random_first==173 && out.current.field.random_second==211 &&
        out.current.field.ball_owner==s.current.field.ball_owner && out.current.field.side==side &&
        out.current.field.ball_x==s.current.field.ball_x && out.current.field.ball_y==s.current.field.ball_y &&
        out.current.field.ball_cell==s.current.field.ball_cell && out.action->action==action && out.action->power==91 &&
        out.action->move_flags==7 && out.special_move_context->move_cost43f==79 &&
        !out.special_move_context->prepared_strength32 && out.special_move_context->flags448==0 &&
        out.special_move_context->defense_subtype43e==154 && out.experience->totals[0]==1234 &&
        out.experience->totals[10]==0x012b && out.scheduling->selected_ids==s.scheduling->selected_ids &&
        out.area_defender_cursor==s.area_defender_cursor && out.area_sequence_result==s.area_sequence_result &&
        out.control->facing==(side?0:64) && out.control->motion_requested==0 && out.control->decision_timer==10,
        "Control setup repeated RNG/time/energy preparation or changed unread history beyond E233's owning writes");
    for(const auto& p:out.current.field.roster)require(p.stamina==440,"Pass/control setup debited player stamina");
    retained_control_codecs(out);
}
void positioned_home_pass_to_control(){positioned_pass_retires_flight_then_prepares_control(0,1);}
void positioned_away_pass_to_control(){positioned_pass_retires_flight_then_prepares_control(11,1);}
void positioned_home_one_two_to_control(){positioned_pass_retires_flight_then_prepares_control(0,3);}
void positioned_away_one_two_to_control(){positioned_pass_retires_flight_then_prepares_control(11,3);}
struct CachedPassPoint {std::uint8_t side,x,y,cached;};
const std::array<CachedPassPoint,3> cached_pass_points{{{11,48,96,6},{0,72,112,47},{11,120,136,113}}};
PhaseSessionState cached_pass_source(CachedPassPoint p,bool free_target){
    auto s=fixture(FieldSessionPhase::field_action_handoff,p.side,1);s.shot_flight.reset();s.ball_trajectory.reset();
    auto& f=s.current.field;f.ball_x=p.x;f.ball_y=p.y;f.ball_cell=p.cached;f.selected_defenders=1;
    for(auto& player:f.roster)player={2,0,440};
    const auto defender=static_cast<std::uint8_t>((p.side^11u)+2u);
    s.scheduling->selected_ids={defender,0,11,255,83};s.area_defender_cursor=1;s.area_sequence_result=0;
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={1,6,255,244,0};
    s.human_defense_choices->subtypes={0,17,128,239,63};s.control->last_carrier_cell=128;
    s.recovery->ball_variant=1;s.recovery->attack_subtype=128;
    s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->flags448=std::uint8_t{0};
    s.special_move_context->move_cost43f=std::uint16_t{79};
    auto& receiver=f.motion[field_motion_index(s.area_ai_target->recipient)];
    receiver.x=static_cast<std::uint16_t>((unsigned(p.x+24u)<<8u)|31u);
    receiver.y=static_cast<std::uint16_t>((unsigned(p.y+16u)<<8u)|29u);
    if(free_target){s.area_ai_target->recipient=255;s.area_ai_target->cell=p.cached;}
    require(field_cell_at(p.x,p.y)!=255 && field_cell_at(p.x,p.y)!=p.cached,
        "Cached pass fixture is outside or accidentally coherent");
    validate_phase_session(s);return s;
}
void cached_pass_codecs(const PhaseSessionState& s,const PhaseSessionState& source){
    require(s.human_defense_choices && s.human_defense_choices->actions==source.human_defense_choices->actions &&
        s.human_defense_choices->subtypes==source.human_defense_choices->subtypes &&
        s.scheduling->selected_ids==source.scheduling->selected_ids && s.area_defender_cursor==source.area_defender_cursor &&
        s.area_sequence_result==source.area_sequence_result,"Pass setup/first cell step compacted physical601/HDC/cursor/result history");
    validate_phase_session(s);const auto raw=phase_bytes(s);std::istringstream phase(raw,std::ios::binary);
    const auto standalone=load_phase_session(phase);
    require(phase_bytes(standalone)==raw && standalone.human_defense_choices &&
        standalone.human_defense_choices->actions==source.human_defense_choices->actions &&
        standalone.human_defense_choices->subtypes==source.human_defense_choices->subtypes,
        "Stale pass CMJSESSION lost cached cell or full HDC knownness");
    auto m=std::make_unique<MatchRuntimeState>();m->session=s;m->mode=MatchTimingMode::original_backed;m->random_values_known=false;
    m->retained_defense_action=std::uint8_t{1};m->ball_fraction=MatchBallFraction{17,211};const MatchContentIdentity identity{{92}};
    if(s.ball_trajectory)m->ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(s.ball_trajectory->x),static_cast<std::uint8_t>(s.ball_trajectory->y)};
    const auto full=match_bytes(*m,identity);std::istringstream saved(full,std::ios::binary);
    const auto restored=std::make_unique<MatchRuntimeState>(load_match_save(saved,identity));
    require(match_bytes(*restored,identity)==full && phase_bytes(restored->session)==raw && restored->retained_defense_action==1 &&
        restored->ball_fraction->x==m->ball_fraction->x && restored->ball_fraction->y==m->ball_fraction->y,
        "Stale pass CMJMATCH lost physical LOW/cell/HDC/043D transport");
}
MovementGeometryContent cached_pass_geometry(){MovementGeometryContent c{};c.direction_thresholds.fill(65535);return c;}
BallVelocityContent cached_pass_velocity(){BallVelocityContent c{};c.quarter_wave.fill(256);return c;}
void named_pass_retains_cached_cell_until_first_numeric_step(){
    require(field_cell_at(48,96)==2,"v145-shaped stale6 fixture no longer differs from geometry2");
    const auto geometry=cached_pass_geometry();const auto velocity=cached_pass_velocity();
    for(const auto p:cached_pass_points){
        const auto source=cached_pass_source(p,false);cached_pass_codecs(source,source);const auto before=phase_bytes(source);
        // Actual owning target helper reads the supplied receiver position;
        // no expected cell/output RAM is inserted after the operation begins.
        const auto target=prepare_field_encounter_pass_target(source,AiPassDefenseContent{});
        require(phase_bytes(source)==before && target.area_ai_target->cell==current_pass_receiver_position(source.current.field,
            source.area_ai_target->recipient).cell,"Pass target helper substituted a guessed destination or mutated input");
        cached_pass_codecs(target,source);const auto target_before=phase_bytes(target);
        const auto ready=begin_field_encounter_pass_flight(target,{17,211,0x1234,0xfedc},13,geometry,velocity);
        require(phase_bytes(target)==target_before && ready.phase==FieldSessionPhase::ordinary_pass_flight_ready &&
            ready.current.field.ball_cell==p.cached && ready.current.field.ball_x==p.x && ready.current.field.ball_y==p.y &&
            !ready.current.field.selected_defenders && ready.ball_trajectory->x==static_cast<std::uint16_t>((unsigned(p.x)<<8)|17u) &&
            ready.ball_trajectory->y==static_cast<std::uint16_t>((unsigned(p.y)<<8)|211u) &&
            ready.ball_trajectory->vx==256 && ready.ball_trajectory->vy==256 && ready.shot_flight->counter==255 &&
            ready.shot_flight->distance==13 && ready.action->power==source.action->power &&
            ready.current.clock.remaining==source.current.clock.remaining && !ready.special_move_context->prepared_strength32,
            "Ordinary pass setup normalized cached5FE, placed the ball early or repeated preparation/clock");
        cached_pass_codecs(ready,source);const auto ready_before=phase_bytes(ready);
        const auto step=advance_ordinary_pass_ball_cell(ready);
        require(phase_bytes(ready)==ready_before && step.state.phase==FieldSessionPhase::ordinary_pass_flight_callback &&
            step.step.event==BallStepEvent::cell_changed && step.step.additions==1 && !step.step.forced_destination &&
            step.state.current.field.ball_cell==field_cell_at(static_cast<std::uint8_t>(p.x+1u),static_cast<std::uint8_t>(p.y+1u)) &&
            step.state.current.field.ball_cell!=p.cached && step.state.current.field.ball_x==p.x+1u &&
            step.state.current.field.ball_y==p.y+1u && !step.state.current.field.selected_defenders &&
            step.state.current.clock.remaining==source.current.clock.remaining && step.state.action->power==source.action->power,
            "First numeric ordinary-pass addition did not own the cached-cell replacement/callback");
        if(p.x==48 && p.y==96)require(step.state.current.field.ball_cell==2,"First numeric v145-shaped pass step failed cached6-to-computed2");
        cached_pass_codecs(step.state,source);
    }
}
void free_pass_cached_equal_arrives_without_geometry_snap(){
    const auto geometry=cached_pass_geometry();const auto velocity=cached_pass_velocity();
    for(const auto p:cached_pass_points){
        const auto source=cached_pass_source(p,true);cached_pass_codecs(source,source);const auto before=phase_bytes(source);
        const auto arrived=begin_field_encounter_pass_flight(source,{17,211,0x1234,0xfedc},7,geometry,velocity);
        require(phase_bytes(source)==before && arrived.phase==FieldSessionPhase::ordinary_pass_flight_arrival &&
            arrived.current.field.ball_cell==p.cached && arrived.current.field.ball_x==p.x && arrived.current.field.ball_y==p.y &&
            arrived.area_ai_target->recipient==255 && arrived.shot_flight->destination==p.cached &&
            arrived.ball_trajectory->x==static_cast<std::uint16_t>((unsigned(p.x)<<8)|17u) &&
            arrived.ball_trajectory->y==static_cast<std::uint16_t>((unsigned(p.y)<<8)|211u) &&
            arrived.ball_trajectory->vx==0x1234 && arrived.ball_trajectory->vy==0xfedc &&
            !arrived.current.field.selected_defenders && arrived.current.clock.remaining==source.current.clock.remaining,
            "E746-style cached-equal pass performed a geometry snap, numeric step or new velocity lookup");
        cached_pass_codecs(arrived,source);const auto arrival_before=phase_bytes(arrived);
        rejects([&]{(void)advance_ordinary_pass_ball_cell(arrived);});
        require(phase_bytes(arrived)==arrival_before,"Rejected numeric step after cached-equal arrival mutated the state");
    }
}
void stale_pass_admission_keeps_default_and_legacy_coherence(){
    const auto geometry=cached_pass_geometry();const auto velocity=cached_pass_velocity();
    auto coherent=cached_pass_source(cached_pass_points[0],false);coherent.lifecycle.reset();
    coherent.score->kickoff=4;
    coherent.current.field.ball_cell=field_cell_at(coherent.current.field.ball_x,coherent.current.field.ball_y);
    coherent.scheduling->selected_ids={coherent.scheduling->selected_ids[0],0,0,0,0};coherent.recovery->attack_subtype=0;
    validate_phase_session(coherent);const auto before=phase_bytes(coherent);
    const auto targeted=prepare_field_encounter_pass_target(coherent,AiPassDefenseContent{});
    const auto ready=begin_field_encounter_pass_flight(targeted,{17,211,0,0},13,geometry,velocity);
    require(phase_bytes(coherent)==before && !ready.human_defense_choices && !ready.lifecycle &&
        ready.current.field.ball_cell==field_cell_at(coherent.current.field.ball_x,coherent.current.field.ball_y),
        "Coherent no-LIFE pass changed its established admission or logical HDC cleanup");
    auto invalid=coherent;invalid.current.field.ball_cell=6;
    std::ostringstream raw_before(std::ios::binary);write_field_state(raw_before,invalid.current.field);
    rejects([&]{validate_phase_session(invalid);});
    rejects([&]{(void)begin_field_encounter_pass_flight(invalid,{17,211,0,0},13,geometry,velocity);});
    std::ostringstream raw_after(std::ios::binary);write_field_state(raw_after,invalid.current.field);
    require(raw_after.str()==raw_before.str() && !invalid.ball_trajectory && !invalid.shot_flight && invalid.human_defense_choices,
        "Rejected legacy stale pass partially changed its predecessor");
    BallStepInput old{static_cast<std::uint16_t>((48u<<8)|17u),static_cast<std::uint16_t>((96u<<8)|211u),{256,256},2,77};
    const auto advanced=advance_ball_to_next_cell(old);require(advanced.additions>1 && advanced.cell!=2,
        "Default coherent numeric ball step stopped at its first same-cell addition");
    old.current_cell=6;rejects([&]{(void)advance_ball_to_next_cell(old);});old.destination=6;
    rejects([&]{(void)advance_ball_to_next_cell(old);});
}
MatchRuntimeState runtime_cached_free_pass(std::uint8_t side,std::uint8_t destination) {
    auto s=fixture(FieldSessionPhase::ordinary_pass_flight_ready,side,1);
    auto& f=s.current.field;f.ball_x=48;f.ball_y=96;f.ball_cell=6;f.selected_defenders=0;f.elapsed=0;
    for(auto& player:f.roster)player={2,0,440};
    s.area_ai_target=PhaseSessionState::AreaAiTarget{255,destination,0};
    s.shot_flight=ShotFlightContext{7,destination,255,false};
    s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((48u<<8)|17u),
        static_cast<std::uint16_t>((96u<<8)|211u),256,256,64,1};
    s.human_defense_choices=HumanDefenseChoices{};
    s.human_defense_choices->actions={1,6,255,244,0};s.human_defense_choices->subtypes={0,17,128,239,63};
    s.scheduling->selected_ids={250,0,11,255,83};s.area_defender_cursor=1;s.area_sequence_result=0;
    s.keeper_menu_action=std::uint8_t{1};
    s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->flags448=std::uint8_t{0};
    s.special_move_context->move_cost43f=std::uint16_t{79};
    auto& winner=f.motion[field_motion_index(static_cast<std::uint8_t>(side+7u))];
    winner.x=static_cast<std::uint16_t>(49u<<8);winner.y=static_cast<std::uint16_t>(97u<<8);
    require(field_cell_at(f.ball_x,f.ball_y)==2 && f.ball_cell!=2,"Public free-pass fixture lost its stale cell");
    validate_phase_session(s);
    MatchRuntimeState m{};m.session=s;m.mode=MatchTimingMode::provisional_demo;m.demo_rng=3;
    m.random_values_known=false;m.retained_defense_action=std::uint8_t{1};m.ball_fraction=MatchBallFraction{17,211};
    return m;
}
MatchRuntimeState reload_cached_free_pass(const MatchRuntimeState& input) {
    const MatchContentIdentity identity{{93}};const auto source=match_bytes(input,identity);
    const auto phase=phase_bytes(input.session);std::istringstream bare(phase,std::ios::binary);
    auto with_phase=input;with_phase.session=load_phase_session(bare);
    require(phase_bytes(with_phase.session)==phase && match_bytes(with_phase,identity)==source,
        "Public free-pass CMJSESSION continuation changed its actual runtime");
    std::istringstream saved(source,std::ios::binary);auto restored=load_match_save(saved,identity);
    require(match_bytes(restored,identity)==source && match_bytes(input,identity)==source,
        "Public free-pass CMJMATCH continuation changed bytes or its source");
    return restored;
}
MatchContent minimal_cached_free_pass_content(bool race_content) {
    auto content=std::make_unique<MatchContent>();content->data=ShotContent{};
    if(race_content) {
        FieldPhaseContent movement{};movement.geometry=cached_pass_geometry();movement.profiles.speeds.resize(1);
        content->data->movement=std::move(movement);
        content->data->pass_race=std::make_shared<const ClearanceRaceContent>(ClearanceRaceContent{});
    }
    require(!content->data->field_encounter_flow && !content->data->field_encounter_comparison,
        "Free-pass adapter regression accidentally selected the general field dispatcher");
    return *content;
}
void require_free_pass_rejection_atomic(const MatchRuntimeState& state,const MatchInput& input,const MatchContent& content) {
    const MatchContentIdentity identity{{93}};const auto before=match_bytes(state,identity);
    const auto rejected=step_match(state,input,content);
    require(rejected.unsupported && rejected.events.empty() && match_bytes(rejected.state,identity)==before &&
        match_bytes(state,identity)==before,"Rejected public free-pass operation changed saved state or events");
    (void)reload_cached_free_pass(rejected.state);
}
void require_free_pass_history(const MatchRuntimeState& out,const MatchRuntimeState& source) {
    const auto& s=out.session;const auto& old=source.session;
    require(s.human_defense_choices && s.human_defense_choices->actions==old.human_defense_choices->actions &&
        s.human_defense_choices->subtypes==old.human_defense_choices->subtypes &&
        s.scheduling->selected_ids==old.scheduling->selected_ids && s.area_defender_cursor==old.area_defender_cursor &&
        s.area_sequence_result==old.area_sequence_result && s.keeper_menu_action==old.keeper_menu_action &&
        out.retained_defense_action==source.retained_defense_action && out.ball_fraction &&
        out.ball_fraction->x==17 && out.ball_fraction->y==211 && s.action->power==old.action->power &&
        s.special_move_context->move_cost43f==old.special_move_context->move_cost43f &&
        s.current.clock.remaining==old.current.clock.remaining && s.experience->totals==old.experience->totals,
        "Public free-pass step rewrote physical history, LOW fractions, cost/power, XP or time");
}
void public_free_pass_stale_cell_preview_uses_the_saved_owner() {
    const auto content=std::make_unique<MatchContent>(minimal_cached_free_pass_content(false));
    const auto empty_content=std::make_unique<MatchContent>();
    auto source=std::make_unique<MatchRuntimeState>();
    auto result=std::make_unique<MatchStepResult>();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        *source=reload_cached_free_pass(runtime_cached_free_pass(side,77));
        const MatchContentIdentity identity{{93}};const auto before=match_bytes(*source,identity);
        auto input=client_input(*source,0,0);require(input.kind==MatchInputKind::tick,"Free flight did not request its public tick");
        auto stale=input;stale.sequence=source->last_sequence;require_free_pass_rejection_atomic(*source,stale,*content);
        require_free_pass_rejection_atomic(*source,input,*empty_content);
        *result=step_match(*source,input,*content);
        require(!result->unsupported,"Public free-target preview rejected a valid retained-cell flight");
        require(result->state.session.phase==FieldSessionPhase::ordinary_pass_flight_callback &&
            result->state.session.current.field.ball_x==49 && result->state.session.current.field.ball_y==97 &&
            result->state.session.current.field.ball_cell==2 && result->state.session.ball_trajectory->vx==256 &&
            result->state.session.ball_trajectory->vy==256 && result->state.session.shot_flight->destination==77 &&
            result->state.last_sequence==input.sequence && match_bytes(*source,identity)==before,
            "Public free-target preview did not perform exactly its first numeric cell replacement");
        require_free_pass_history(result->state,*source);(void)reload_cached_free_pass(result->state);
    }
}
void public_free_pass_stale_cell_first_addition_arrives_into_the_race() {
    const auto content=std::make_unique<MatchContent>(minimal_cached_free_pass_content(true));
    auto missing=std::make_unique<MatchContent>();
    auto source=std::make_unique<MatchRuntimeState>();
    auto result=std::make_unique<MatchStepResult>();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        *source=reload_cached_free_pass(runtime_cached_free_pass(side,2));
        const MatchContentIdentity identity{{93}};const auto before=match_bytes(*source,identity);
        const auto input=client_input(*source,0,0);
        auto stale=input;stale.sequence=source->last_sequence;require_free_pass_rejection_atomic(*source,stale,*content);
        *missing=*content;missing->data->movement.reset();require_free_pass_rejection_atomic(*source,input,*missing);
        *missing=*content;missing->data->pass_race.reset();require_free_pass_rejection_atomic(*source,input,*missing);
        *result=step_match(*source,input,*content);
        require(!result->unsupported,"Public free-target arrival fallback rejected the retained-cell numeric owner");
        const auto& out=result->state.session;
        require(out.phase==FieldSessionPhase::ordinary_free_pass_contest_winner &&
            out.current.field.side==side && out.current.field.ball_owner==side+7u && out.current.field.ball_cell==2 &&
            !out.current.field.selected_defenders && out.area_ai_target->recipient==255 && out.shot_flight->destination==2 &&
            result->state.last_sequence==input.sequence && match_bytes(*source,identity)==before,
            "First-addition free arrival did not reach its actual same-side in-cell race winner");
        require_free_pass_history(result->state,*source);(void)reload_cached_free_pass(result->state);
    }
}
void require_free_numeric_arrival_only(const PhaseSessionState& out,const PhaseSessionState& source) {
    require(out.phase==FieldSessionPhase::ordinary_pass_flight_arrival && out.current.field.ball_cell==2 &&
        out.current.field.ball_x==52 && out.current.field.ball_y==100 && !out.current.field.elapsed &&
        !out.current.field.selected_defenders && out.current.field.side==source.current.field.side &&
        out.current.field.ball_owner==source.current.field.ball_owner && out.area_ai_target->recipient==255 &&
        out.shot_flight->destination==2 && out.shot_flight->counter==source.shot_flight->counter &&
        out.shot_flight->distance==source.shot_flight->distance && out.ball_trajectory &&
        out.ball_trajectory->x==static_cast<std::uint16_t>((52u<<8)|17u) &&
        out.ball_trajectory->y==static_cast<std::uint16_t>((100u<<8)|211u) &&
        out.ball_trajectory->vx==256 && out.ball_trajectory->vy==256 &&
        out.current.field.random_first==source.current.field.random_first &&
        out.current.field.random_second==source.current.field.random_second,
        "Numeric free arrival did not stop after its owning HIGH snap, before race/recovery or RNG");
    for(std::size_t i=0;i<out.current.field.motion.size();++i) {
        const auto& a=out.current.field.motion[i];const auto& b=source.current.field.motion[i];
        require(a.x==b.x && a.y==b.y && a.target_cell==b.target_cell && a.status==b.status,
            "Numeric free arrival performed a field movement or race");
    }
    for(std::size_t i=0;i<out.current.field.roster.size();++i)
        require(out.current.field.roster[i].stamina==source.current.field.roster[i].stamina,
            "Numeric free arrival repeated an energy debit");
}
void pure_life_free_arrival_precedes_contest_and_preserves_legacy_rejection() {
    // Keep a coherent NoLife adapter on its existing explicit contest boundary.
    auto legacy=cached_pass_source(cached_pass_points[0],false);legacy.lifecycle.reset();legacy.score->kickoff=4;
    legacy.current.field.ball_cell=field_cell_at(legacy.current.field.ball_x,legacy.current.field.ball_y);
    legacy.scheduling->selected_ids={legacy.scheduling->selected_ids[0],0,0,0,0};legacy.recovery->attack_subtype=0;
    legacy.area_ai_target=PhaseSessionState::AreaAiTarget{255,15,0};validate_phase_session(legacy);
    const auto old=begin_field_encounter_pass_flight(legacy,{17,211,0,0},7,cached_pass_geometry(),cached_pass_velocity());
    validate_phase_session(old);const auto old_bytes=phase_bytes(old);
    require(!old.lifecycle && !old.current.field.selected_defenders && old.area_ai_target->recipient==255 &&
        old.ball_trajectory->vx==256 && old.ball_trajectory->vy==256,
        "Legacy empty-free arrival control has invalid numeric preconditions");
    rejects([&]{(void)advance_ordinary_pass_ball_cell(old);});
    require(phase_bytes(old)==old_bytes,"Rejected legacy free arrival changed its source");
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        const auto source=reload_cached_free_pass(runtime_cached_free_pass(side,2));
        const MatchContentIdentity identity{{93}};const auto before=match_bytes(source,identity);
        const auto advanced=advance_ordinary_pass_ball_cell(source.session);
        require(advanced.step.event==BallStepEvent::arrived && advanced.step.additions==1 && !advanced.step.forced_destination,
            "Pure LIFE free arrival did not own exactly its first numeric addition");
        require_free_numeric_arrival_only(advanced.state,source.session);
        auto result=source;result.session=advanced.state;
        require_free_pass_history(result,source);(void)reload_cached_free_pass(result);
        require(match_bytes(source,identity)==before,"Pure numeric arrival mutated the immutable runtime source");
    }
}
void strict_public_general_field_free_arrival_stops_before_contest() {
    auto content=std::make_unique<MatchContent>(minimal_cached_free_pass_content(false));
    content->data->field_encounter_flow=FieldEncounterFlowContent{};
    content->data->field_encounter_comparison=FieldEncounterComparisonContent{};
    require(!content->data->movement && !content->data->pass_race,
        "Strict numeric arrival fixture accidentally supplies a contest implementation");
    const auto empty_content=std::make_unique<MatchContent>();
    auto source=std::make_unique<MatchRuntimeState>();
    auto advanced=std::make_unique<MatchStepResult>();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        *source=runtime_cached_free_pass(side,2);source->mode=MatchTimingMode::original_backed;
        source->demo_rng=0;source->random_values_known=true;
        *source=reload_cached_free_pass(*source);
        const MatchContentIdentity identity{{93}};const auto before=match_bytes(*source,identity);
        const auto input=client_input(*source,0,0);require(input.kind==MatchInputKind::tick,"Strict saved flight did not request a numeric tick");
        auto stale=input;stale.sequence=source->last_sequence;require_free_pass_rejection_atomic(*source,stale,*content);
        require_free_pass_rejection_atomic(*source,input,*empty_content);
        *advanced=step_match(*source,input,*content);
        require(!advanced->unsupported,"Strict general-field numeric free arrival incorrectly demanded its later contest");
        require(advanced->events.empty() && advanced->state.last_sequence==input.sequence &&
            advanced->state.random_values_known && advanced->state.demo_rng==source->demo_rng &&
            advanced->state.random_index==source->random_index,
            "Strict numeric arrival emitted a presentation or manufactured an implicit random frame");
        require_free_numeric_arrival_only(advanced->state.session,source->session);
        require_free_pass_history(advanced->state,*source);(void)reload_cached_free_pass(advanced->state);
        require(match_bytes(*source,identity)==before,"Strict numeric arrival mutated the immutable source");
    }
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]={
        {"classifier",classifier_has_no_legacy_overlay},{"phases",owning_phases_both_sides_and_actions},
        {"projection",recipient_position_is_a_later_writer_than_the_target},{"prefix",active_prefixes_have_side_specific_capacity},
        {"inactive",inactive_physical_history_is_not_a_menu},{"tuple",tuple_and_projection_mismatches_reject},
        {"owners",physical_owners_and_unrelated_operations_reject},{"reception",reception_winner_and_control_ownership_are_distinct},
        {"home_pass_control",positioned_home_pass_to_control},{"away_pass_control",positioned_away_pass_to_control},
        {"home_one_two_control",positioned_home_one_two_to_control},{"away_one_two_control",positioned_away_one_two_to_control},
        {"stale_pass_named",named_pass_retains_cached_cell_until_first_numeric_step},
        {"stale_pass_cached_equal",free_pass_cached_equal_arrives_without_geometry_snap},
        {"stale_pass_coherence_controls",stale_pass_admission_keeps_default_and_legacy_coherence},
        {"runtime_free_stale_step",public_free_pass_stale_cell_preview_uses_the_saved_owner},
        {"runtime_free_stale_arrival",public_free_pass_stale_cell_first_addition_arrives_into_the_race},
        {"life_free_numeric_arrival",pure_life_free_arrival_precedes_contest_and_preserves_legacy_rejection},
        {"strict_free_numeric_arrival",strict_public_general_field_free_arrival_stops_before_contest}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
