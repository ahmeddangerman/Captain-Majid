#include "captain/classic_keeper_event_recovery.hpp"
#include "captain/defender_selection.hpp"
#include "captain/field_state_io.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
void require(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
template<class F>void rejects(F operation) {
    bool failed=false;try{operation();}catch(const std::invalid_argument&){failed=true;}
    require(failed,"Unsupported keeper event recovery input was accepted");
}
PhaseSessionState exhausted() {
    PhaseSessionState s{};s.phase=FieldSessionPhase::keeper_event_contacts_ready;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{1,1,2,91,0,252,153,80};
    s.recovery=RecoveryContext{};s.recovery->opposing_player=2;s.recovery->ball_variant=2;s.recovery->x_jitter_control=77;
    s.control=ControlContext{};s.control->controlled_player=1;s.control->motion_requested=7;
    s.scheduling=SchedulingContext{};s.scheduling->selected_ids={1,2,77,88,99};
    s.keeper_area=KeeperAreaContext{255};s.keeper_menu_action=std::uint8_t{2};
    s.experience=ExperienceState{};s.experience->totals[0]=1234;s.experience->totals[10]=0x012b;
    s.score=MatchScoreContext{2,1,199};s.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,40};
    s.area_defense=KeeperAreaDefenseContext{};s.area_defense->actions={5,5,255,255};
    s.area_defense->subtypes={37,38,7,8};s.human_defense_choices=HumanDefenseChoices{};
    s.human_defense_choices->actions={5,5,255,255,6};s.human_defense_choices->subtypes={37,38,7,8,9};
    s.special_move_context=SpecialMoveSessionContext{};auto& c=*s.special_move_context;
    c.story_stage2b=std::uint8_t{3};c.flags448=std::uint8_t{0};c.cursor622=std::uint8_t{7};
    c.defense_effect445=std::uint8_t{0};c.defense_subtype43e=std::uint8_t{0};
    c.move_cost43f=std::uint16_t{50};c.prepared_strength32=std::uint16_t{25};
    s.area_defender_cursor=2;s.area_sequence_result=1;s.saved_ball_flight_flag=1;
    auto& f=s.current.field;f.side=11;f.ball_owner=19;f.ball_x=72;f.ball_y=136;
    f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.selected_defenders=2;f.elapsed=2;
    f.random_first=173;f.random_second=211;
    for(auto& player:f.roster)player={2,0,440};
    for(auto& motion:f.motion) {
        motion.x=static_cast<std::uint16_t>((154u<<8)|17u);
        motion.y=static_cast<std::uint16_t>((112u<<8)|211u);motion.target_cell=50;
    }
    f.motion[field_motion_index(1)].status=5;s.current.clock.remaining=132;
    validate_classic_keeper_event_tail(s);return s;
}
ShotContent content() {
    ShotContent c{};c.field_players.ordinary.fill(0);c.field_players.skills.resize(1);
    c.movement=FieldPhaseContent{};c.movement->profiles.speeds.resize(1);
    c.movement->geometry.direction_thresholds.fill(65535);
    c.pass_race=std::make_shared<ClearanceRaceContent>();return c;
}
std::string stamp(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_field_state(out,s.current.field);
    const auto value=[&](auto v){out<<':'<<static_cast<unsigned>(v);};
    value(s.phase);value(s.area_defender_cursor);value(s.area_sequence_result);value(s.current.clock.remaining);
    value(s.current.clock.extra_time);value(s.action->action);value(s.action->menu_route);value(s.action->power);
    value(s.recovery->attack_subtype);value(s.recovery->opposing_player);value(s.recovery->x_jitter_control);
    value(s.control->facing);value(s.control->motion_requested);
    for(auto id:s.scheduling->selected_ids)value(id);
    for(auto xp:s.experience->totals)value(xp);
    if(s.human_defense_choices) {
        for(auto a:s.human_defense_choices->actions)value(a);
        for(auto a:s.human_defense_choices->subtypes)value(a);
    }
    value(s.keeper_menu_action.has_value());if(s.keeper_menu_action)value(*s.keeper_menu_action);
    value(s.special_move_context->prepared_strength32.has_value());
    if(s.special_move_context->prepared_strength32)value(*s.special_move_context->prepared_strength32);
    if(s.clearance_race) {
        value(s.clearance_race->remaining);value(s.clearance_race->active_candidate);value(s.clearance_race->opposing_candidate);
    }
    return out.str();
}
void history_equal(const PhaseSessionState& next,const PhaseSessionState& old) {
    require(next.scheduling->selected_ids==old.scheduling->selected_ids && next.area_defender_cursor==old.area_defender_cursor &&
        next.area_sequence_result==old.area_sequence_result && next.keeper_menu_action==old.keeper_menu_action &&
        next.action->action==old.action->action && next.action->power==old.action->power &&
        next.action->move_effect==old.action->move_effect && next.action->move_flags==old.action->move_flags &&
        next.human_defense_choices.has_value()==old.human_defense_choices.has_value(),
        "Event recovery rewrote retained prefix/cursor/result/action history");
    if(old.human_defense_choices)require(next.human_defense_choices->actions==old.human_defense_choices->actions &&
        next.human_defense_choices->subtypes==old.human_defense_choices->subtypes,"Event recovery rewrote raw HDC history");
}
PhaseSessionState codec(const PhaseSessionState& s) {
    validate_phase_session(s);
    std::ostringstream bare(std::ios::binary);write_phase_session(bare,s);
    std::istringstream source(bare.str(),std::ios::binary);const auto decoded=load_phase_session(source);
    std::ostringstream again(std::ios::binary);write_phase_session(again,decoded);
    require(bare.str()==again.str(),"Keeper recovery CMJSESSION bytes changed after decode");
    MatchRuntimeState m{};m.session=decoded;m.mode=MatchTimingMode::original_backed;m.random_values_known=true;
    m.retained_defense_action=s.keeper_menu_action;m.ball_fraction=MatchBallFraction{17,211};
    MatchContentIdentity identity{{53}};std::ostringstream saved(std::ios::binary);write_match_save(saved,m,identity);
    std::istringstream input(saved.str(),std::ios::binary);const auto resumed=load_match_save(input,identity);
    std::ostringstream saved_again(std::ios::binary);write_match_save(saved_again,resumed,identity);
    require(saved.str()==saved_again.str() && resumed.ball_fraction->x==17 && resumed.ball_fraction->y==211 &&
        resumed.retained_defense_action==s.keeper_menu_action,"Keeper recovery CMJMATCH lost physical aliases or external fractions");
    history_equal(resumed.session,s);return resumed.session;
}
PhaseSessionState timeout() {return race_keeper_event_ball(exhausted(),content()).state;}
PhaseSessionState acknowledged() {
    return acknowledge_keeper_event_timeout(timeout(),FieldEncounterPresentation{64,9,std::uint8_t{3}},
        std::array<std::uint8_t,2>{37,222}).state;
}
PhaseSessionState blocked() {
    auto s=exhausted();s.phase=FieldSessionPhase::keeper_event_recovery_pending;
    s.current.field.selected_defenders=0;s.area_defender_cursor=0;s.area_sequence_result=2;s.recovery->opposing_player=1;
    s.area_contact=AreaContactContext{0,2,0,0,25,50,12,3,53,2,false};
    s.current.field.ball_x=128;s.current.field.ball_y=120;s.current.field.random_first=0;s.current.field.random_second=1;
    validate_classic_keeper_event_tail(s);return s;
}
void classifier_assigns_only_the_new_recovery_phases() {
    auto s=exhausted();require(!is_classic_keeper_event_recovery(s),"Recovery classifier captured the existing600 scan");
    for(const auto phase:{FieldSessionPhase::keeper_event_race_timeout,FieldSessionPhase::keeper_event_race_recovery_pending,
        FieldSessionPhase::keeper_event_field_pending}) {
        s.phase=phase;require(is_classic_keeper_event_recovery(s),"New event recovery phase has no positive owner");
    }
    s.lifecycle.reset();require(!is_classic_keeper_event_recovery(s),"Legacy session acquired an event recovery owner");
}
void exhausted_prefix_runs_four_actual_pairs_without_clock_rng_or_history_rewrites() {
    const auto s=exhausted();const auto before=stamp(s);const auto out=race_keeper_event_ball(s,content());const auto& n=out.state;
    require(n.phase==FieldSessionPhase::keeper_event_race_timeout && out.rounds==4 && !out.winner &&
        n.clearance_race && !n.clearance_race->remaining && n.clearance_race->active_candidate==12 &&
        n.clearance_race->opposing_candidate==3 && n.current.field.elapsed==1 && n.current.field.selected_defenders==2 &&
        n.current.field.side==11 && n.current.field.ball_owner==19 && n.current.field.random_first==173 &&
        n.current.field.random_second==211 && n.current.clock.remaining==132 && n.experience->totals==s.experience->totals &&
        !n.special_move_context->prepared_strength32 && out.presentation.size()==1 &&
        out.presentation[0].kind==ControlPresentationKind::script && out.presentation[0].id==52 &&
        !n.clearance_flight && !n.ball_trajectory && !n.shot_flight && stamp(s)==before,
        "DE96 changed clock/RNG/history, fabricated flight or missed its actual52 timeout");
    for(const auto id:{std::uint8_t{12},std::uint8_t{3}})
        require(n.current.field.motion[field_motion_index(id)].target_cell==s.current.field.ball_cell,
            "DF4A failed to set the selected candidate's target cell");
    history_equal(n,s);validate_classic_keeper_event_recovery(n);
}
void empty_prefix_retains_any_raw_cursor_and_unknown_choices_through_the_race() {
    for(const auto cursor:{std::uint8_t{0},std::uint8_t{216},std::uint8_t{255}}) {
        auto s=exhausted();s.current.field.selected_defenders=0;s.area_defender_cursor=cursor;
        s.human_defense_choices.reset();s.area_defense.reset();s.special_move_context->prepared_strength32.reset();
        s.action->action=5;s.recovery->attack_subtype=128;
        const auto out=race_keeper_event_ball(s,content());
        require(out.state.area_defender_cursor==cursor && !out.state.current.field.selected_defenders &&
            !out.state.human_defense_choices && !out.state.area_defense && out.state.action->action==5 &&
            out.state.recovery->attack_subtype==128 && !out.state.special_move_context->prepared_strength32,
            "Empty DE96 read unused HDC or reset raw616/action/strength knownness");
        history_equal(out.state,s);(void)codec(out.state);
    }
}
void actual_winners_transfer_and_position_before_any_area_or28_62_presentation() {
    const std::array<std::array<std::uint8_t,2>,3> points{{{72,136},{184,120},{104,104}}};
    for(const auto id:{std::uint8_t{12},std::uint8_t{15},std::uint8_t{21},std::uint8_t{3},std::uint8_t{4},std::uint8_t{10}})
        for(const auto point:points) {
            auto s=exhausted();s.current.field.ball_x=point[0];s.current.field.ball_y=point[1];
            s.current.field.ball_cell=field_cell_at(point[0],point[1]);
            auto& selected=s.current.field.motion[field_motion_index(id)];
            selected.x=static_cast<std::uint16_t>((unsigned(point[0])<<8)|29u);
            selected.y=static_cast<std::uint16_t>((unsigned(point[1])<<8)|91u);
            const auto out=race_keeper_event_ball(s,content());const auto& n=out.state;
            require(out.winner==id && out.rounds==1 && n.phase==FieldSessionPhase::keeper_event_field_pending &&
                n.current.field.ball_owner==id && n.current.field.side==(id<11?0:11) && n.current.field.selected_defenders==2 &&
                n.current.field.elapsed==1 && n.current.field.random_first==s.current.field.random_first &&
                n.current.field.random_second==s.current.field.random_second && out.presentation.empty() &&
                !n.special_move_context->prepared_strength32 && !n.clearance_flight && !n.ball_trajectory,
                "Race winner invented presentation/C606 or missed general owner transfer");
            const auto& positioned=n.current.field.motion[field_motion_index(id)];
            require(positioned.x==selected.x && positioned.y==selected.y,"Winner positioning lost its fractions");
            history_equal(n,s);(void)codec(n);
        }
}
void race_rejects_unfinished_prefix_missing_content_and_unavailable_candidates_atomically() {
    auto s=exhausted();s.area_defender_cursor=1;const auto before=stamp(s);
    rejects([&]{(void)race_keeper_event_ball(s,content());});require(stamp(s)==before,"Unfinished event prefix partially ran race");
    s=exhausted();auto missing=content();missing.pass_race.reset();rejects([&]{(void)race_keeper_event_ball(s,missing);});
    missing=content();missing.movement.reset();rejects([&]{(void)race_keeper_event_ball(s,missing);});
    for(auto& p:s.current.field.motion)p.status=1;const auto unavailable=stamp(s);
    rejects([&]{(void)race_keeper_event_ball(s,content());});
    require(stamp(s)==unavailable && s.special_move_context->prepared_strength32==25,
        "Missing candidates fabricated player0 or retired strength before an actual stat loader");
}
void timeout_ack_uses_separate_actual_random_and_display_aliases_without_movement() {
    const auto s=timeout();const auto before=stamp(s);FieldEncounterPresentation p{64,9,std::uint8_t{3}};
    const auto n=acknowledge_keeper_event_timeout(codec(s),p,std::array<std::uint8_t,2>{37,222}).state;
    require(n.phase==FieldSessionPhase::keeper_event_race_recovery_pending && n.current.field.random_first==37 &&
        n.current.field.random_second==222 && n.control->facing==64 && n.control->motion_requested==9 &&
        n.experience->totals[10]==0x032b && n.current.field.elapsed==1 && n.current.clock.remaining==132 &&
        n.recovery->x_jitter_control==77 && !n.special_move_context->prepared_strength32 && stamp(s)==before,
        "52 ACK inferred random, ran movement/jitter or lost0469 alias ownership");
    history_equal(n,s);(void)codec(n);
    rejects([&]{(void)acknowledge_keeper_event_timeout(s,p);});
    p.effect_random_first=std::uint8_t{0};rejects([&]{(void)acknowledge_keeper_event_timeout(s,p,std::array<std::uint8_t,2>{0,0});});
    rejects([&]{(void)acknowledge_keeper_event_timeout(n,{},std::array<std::uint8_t,2>{0,0});});
}
void timeout_recovery_bypasses_jitter_runs_c606_once_and_retains_raw_capture_history() {
    const auto s=acknowledged();const auto before=stamp(s);
    const auto out=recover_keeper_event_ball(codec(s),content(),std::uint8_t{5});const auto& n=out.state;
    require(n.phase==FieldSessionPhase::keeper_event_field_pending && !out.restart && out.presentation.empty() &&
        n.current.field.ball_x==s.current.field.ball_x && n.current.field.ball_y==s.current.field.ball_y &&
        n.recovery->x_jitter_control==77 && !n.current.field.elapsed && n.current.clock.remaining==132 &&
        n.current.field.ball_owner==1 && !n.current.field.side && n.current.field.selected_defenders==2 &&
        n.control->motion_requested==5 && !n.special_move_context->prepared_strength32 &&
        n.experience->totals==s.experience->totals && stamp(s)==before,
        "8BE5 repeated8BDF jitter or failed actual rawaction5 capture after one C606");
    history_equal(n,s);(void)codec(n);
    rejects([&]{(void)recover_keeper_event_ball(s,content());});
    auto missing=content();missing.movement.reset();rejects([&]{(void)recover_keeper_event_ball(s,missing,std::uint8_t{0});});
    rejects([&]{(void)recover_keeper_event_ball(n,content(),std::uint8_t{0});});
}
void result2_recovery_jitters_once_preserves_count0_history_and_reports_boundary_before_c606() {
    const auto s=blocked();const auto before=stamp(s);const auto out=recover_keeper_event_ball(s,content(),std::uint8_t{6});
    require(out.state.phase==FieldSessionPhase::keeper_event_field_pending && !out.restart &&
        out.state.current.field.ball_x==136 && out.state.current.field.ball_y==120 &&
        out.state.recovery->x_jitter_control==1 && !out.state.current.field.elapsed &&
        !out.state.current.field.selected_defenders && out.state.control->motion_requested==6 &&
        !out.state.special_move_context->prepared_strength32 && out.state.current.clock.remaining==132 && stamp(s)==before,
        "Result2 failed its one jitter/C606 or reused generic IDs/prefix clearing");
    history_equal(out.state,s);(void)codec(out.state);
    auto edge=s;edge.current.field.ball_x=204;edge.current.field.ball_y=120;edge.current.field.random_second=1;
    const auto boundary=recover_keeper_event_ball(edge,ShotContent{});
    require(boundary.restart==BoundaryRestartKind::goal_kick && boundary.state.phase==FieldSessionPhase::keeper_event_field_pending &&
        boundary.state.current.field.ball_x==212 && boundary.state.current.field.side==11 &&
        boundary.state.current.field.elapsed==2 && boundary.state.control->motion_requested==edge.control->motion_requested &&
        boundary.state.special_move_context->prepared_strength32==25 && boundary.presentation.empty(),
        "Outside jitter ran C606, required unused movement/motion or retired strength before its owner");
    history_equal(boundary.state,edge);(void)codec(boundary.state);
}
void result3_continuation_observes_motion_without_repeating_c606() {
    auto s=blocked();s.phase=FieldSessionPhase::keeper_event_intercepted;s.current.field.selected_defenders=2;
    s.current.field.side=0;s.current.field.ball_owner=1;s.current.field.ball_x=72;s.current.field.ball_y=136;
    s.current.field.ball_cell=field_cell_at(72,136);s.current.field.elapsed=0;s.area_sequence_result=3;s.area_contact->result=3;
    s.special_move_context->prepared_strength32.reset();s.current.field.random_first=149;
    validate_classic_keeper_event_tail(s);const auto before=stamp(s);
    const auto n=continue_keeper_event_interception(codec(s),std::uint8_t{13}).state;
    require(n.phase==FieldSessionPhase::keeper_event_field_pending && n.control->motion_requested==13 &&
        n.current.field.random_first==149 && !n.current.field.elapsed && n.current.field.ball_owner==1 &&
        n.current.field.selected_defenders==2 && !n.special_move_context->prepared_strength32 && stamp(s)==before,
        "Result3 continuation repeated C606 or changed already-proved ownership");
    history_equal(n,s);(void)codec(n);rejects([&]{(void)continue_keeper_event_interception(s);});
    rejects([&]{(void)continue_keeper_event_interception(n,std::uint8_t{0});});
}
void area_gate_selects_general_goal_area_ids_and_preserves_inactive_physical_bytes() {
    for(const auto id:{std::uint8_t{12},std::uint8_t{3}})for(const auto x:{std::uint8_t{72},std::uint8_t{184}}) {
        auto s=exhausted();s.current.field.ball_x=x;s.current.field.ball_cell=field_cell_at(x,s.current.field.ball_y);
        auto& p=s.current.field.motion[field_motion_index(id)];p.x=static_cast<std::uint16_t>((unsigned(x)<<8)|17u);
        p.y=static_cast<std::uint16_t>((unsigned(s.current.field.ball_y)<<8)|211u);
        const auto won=race_keeper_event_ball(s,content()).state;const auto n=enter_keeper_event_area(codec(won));
        const auto route=static_cast<std::uint8_t>((x<80?0:11)==n.state.current.field.side?2:1);
        require(n.state.phase==FieldSessionPhase::keeper_area_prepared && n.state.action->menu_route==route &&
            !n.state.current.field.selected_defenders && n.state.keeper_area->selection_counter==255 &&
            !n.state.area_contact && !n.state.area_defense && !n.state.area_ai_target && !n.state.clearance_race &&
            n.state.current.field.elapsed==1 && !n.state.special_move_context->prepared_strength32 && n.presentation.empty(),
            "801E skipped area65, ran28/62/C606, or retained logical old event caches");
        history_equal(n.state,won);(void)codec(n.state);
    }
    auto empty=exhausted();empty.current.field.selected_defenders=0;empty.area_defender_cursor=216;
    empty.human_defense_choices.reset();empty.area_defense.reset();
    auto& winner=empty.current.field.motion[field_motion_index(12)];winner.x=72u<<8;winner.y=136u<<8;
    const auto n=enter_keeper_event_area(race_keeper_event_ball(empty,content()).state).state;
    require(n.area_defender_cursor==216 && !n.human_defense_choices,"New goal-area count0 scan rewrote old616 or fabricated HDC");
}
void area_selection_overwrites_only_the_new_active_ids_and_nonarea_rejects_atomically() {
    auto s=exhausted();auto& winner=s.current.field.motion[field_motion_index(12)];winner.x=72u<<8;winner.y=136u<<8;
    auto ready=race_keeper_event_ball(s,content()).state;
    for(const auto id:{std::uint8_t{4},std::uint8_t{7}}) {
        auto& p=ready.current.field.motion[field_motion_index(id)];p.x=73u<<8;p.y=137u<<8;p.status=0;
    }
    ready.current.field.random_first=1;ready.current.field.random_second=0;
    const auto n=enter_keeper_event_area(ready).state;
    require(n.current.field.selected_defenders==2 && n.scheduling->selected_ids[0]==4 && n.scheduling->selected_ids[1]==7 &&
        n.scheduling->selected_ids[2]==77 && n.scheduling->selected_ids[3]==88 && n.scheduling->selected_ids[4]==99 &&
        n.area_defender_cursor==2 && n.area_sequence_result==1 && n.human_defense_choices->actions==ready.human_defense_choices->actions,
        "Area scan cleared inactive601/HDC/cursor/result or failed to write actual selected active IDs");
    ready.current.field.ball_x=104;ready.current.field.ball_y=104;ready.current.field.ball_cell=field_cell_at(104,104);
    const auto before=stamp(ready);rejects([&]{(void)enter_keeper_event_area(ready);});
    require(stamp(ready)==before,"Unproved nonarea28/62 continuation changed its immutable input");
}
void malformed_recovery_states_and_replayed_operations_reject_atomically() {
    auto s=timeout();const auto before=stamp(s);auto bad=s;bad.special_move_context->prepared_strength32=std::uint16_t{25};
    rejects([&]{validate_classic_keeper_event_recovery(bad);});bad=s;bad.clearance_race->active_candidate=0;
    rejects([&]{validate_classic_keeper_event_recovery(bad);});bad=s;bad.current.field.elapsed=0;
    rejects([&]{validate_classic_keeper_event_recovery(bad);});bad=s;bad.ball_trajectory=BallTrajectoryContext{};
    rejects([&]{validate_classic_keeper_event_recovery(bad);});bad=s;bad.area_defense->subtypes[0]=99;
    rejects([&]{validate_classic_keeper_event_recovery(bad);});
    rejects([&]{(void)race_keeper_event_ball(s,content());});require(stamp(s)==before,"Rejected recovery state changed its source");
}
PhaseSessionState scan_without_a_comparison(std::uint8_t raw_result,unsigned view,bool nonempty) {
    // A lower600 initializer: no contact has owned612. The earlier598
    // admission has separate result restrictions and is not overlaid here.
    auto s=exhausted();s.action->action=5;s.recovery->attack_subtype=128;
    s.area_sequence_result=raw_result;s.special_move_context->prepared_strength32.reset();
    s.current.field.selected_defenders=static_cast<std::uint8_t>(nonempty?2:0);
    s.area_defender_cursor=static_cast<std::uint8_t>(nonempty?0:216);
    s.area_defense->blink=187;s.area_defense->pressed=128;
    if(nonempty) {
        s.area_defense->actions[0]=4;s.area_defense->actions[1]=6;
        s.human_defense_choices->actions[0]=4;s.human_defense_choices->actions[1]=6;
    }
    if(view)s.human_defense_choices.reset();if(view==2)s.area_defense.reset();
    validate_classic_keeper_event_tail(s);validate_phase_session(s);const auto before=stamp(s);
    const auto completed=compare_next_keeper_event_contact(s,ShotContent{});
    require(completed.prefix_complete && completed.presentation.empty() && !completed.state.area_contact &&
        completed.state.phase==FieldSessionPhase::keeper_event_contacts_ready &&
        completed.state.area_sequence_result==raw_result && completed.state.action->action==5 &&
        completed.state.recovery->attack_subtype==128 &&
        completed.state.area_defender_cursor==(nonempty?2:216) && stamp(s)==before,
        "No-comparison scan consumed612, required unused comparison content or normalized raw616");
    validate_classic_keeper_event_tail(completed.state);validate_phase_session(completed.state);return completed.state;
}
void inactive_result_history(const PhaseSessionState& n,const PhaseSessionState& s) {
    history_equal(n,s);
    require(n.current.field.selected_defenders==s.current.field.selected_defenders &&
        n.area_defense.has_value()==s.area_defense.has_value() && !n.area_contact &&
        n.current.clock.remaining==s.current.clock.remaining && n.current.clock.extra_time==s.current.clock.extra_time &&
        n.current.clock.flags==s.current.clock.flags && n.current.clock.script_flags==s.current.clock.script_flags &&
        n.current.clock.ball_mode==s.current.clock.ball_mode && n.current.field.random_first==s.current.field.random_first &&
        n.current.field.random_second==s.current.field.random_second && n.experience->totals==s.experience->totals &&
        n.recovery->opposing_player==s.recovery->opposing_player && n.recovery->attack_subtype==128 &&
        n.recovery->ball_variant==s.recovery->ball_variant && n.saved_ball_flight_flag==s.saved_ball_flight_flag &&
        n.scheduling->field_cycle==s.scheduling->field_cycle && n.scheduling->energy_cycle==s.scheduling->energy_cycle &&
        n.scheduling->special_flags==s.scheduling->special_flags &&
        n.special_move_context->move_cost43f==s.special_move_context->move_cost43f &&
        n.special_move_context->defense_effect445==s.special_move_context->defense_effect445 &&
        n.special_move_context->defense_subtype43e==s.special_move_context->defense_subtype43e &&
        !n.special_move_context->prepared_strength32,
        "Race consumed inactive612 or changed unowned clock/RNG/XP/prefix/action/alias bytes");
    if(s.area_defense)require(n.area_defense->actions==s.area_defense->actions &&
        n.area_defense->subtypes==s.area_defense->subtypes && n.area_defense->blink==s.area_defense->blink &&
        n.area_defense->pressed==s.area_defense->pressed,"Race or codec lost four-known HDC/blink/pressed history");
    for(unsigned id=0;id<s.current.field.roster.size();++id)
        require(n.current.field.roster[id].stamina==s.current.field.roster[id].stamina,
            "Inactive-result race repeated an energy debit");
}
void no_comparison_raw_result_survives_race(bool nonempty) {
    for(const auto raw:{std::uint8_t{93},std::uint8_t{255}})
    for(unsigned view=0;view<(nonempty?2u:3u);++view)
    for(const auto phase:{FieldSessionPhase::keeper_event_contacts_ready,FieldSessionPhase::keeper_event_race_pending})
    for(unsigned outcome=0;outcome<3;++outcome) {
        auto s=scan_without_a_comparison(raw,view,nonempty);s.phase=phase;
        if(outcome) {
            const auto id=static_cast<std::uint8_t>(outcome==1?12:3);auto& p=s.current.field.motion[field_motion_index(id)];
            p.x=static_cast<std::uint16_t>((unsigned(s.current.field.ball_x)<<8)|29u);
            p.y=static_cast<std::uint16_t>((unsigned(s.current.field.ball_y)<<8)|91u);
        }
        validate_classic_keeper_event_tail(s);validate_phase_session(s);const auto before=stamp(s);
        const auto out=race_keeper_event_ball(s,content());const auto& n=out.state;
        require(n.area_sequence_result==raw && n.current.field.elapsed==1 && stamp(s)==before && n.clearance_race &&
            !n.shot_flight && !n.ball_trajectory && !n.clearance_flight,
            "Actual DE96 normalized unconsumed raw612, fabricated flight or mutated its valid predecessor");
        if(outcome)require(out.winner==static_cast<std::uint8_t>(outcome==1?12:3) && out.rounds==1 &&
            n.phase==FieldSessionPhase::keeper_event_field_pending && out.presentation.empty() &&
            n.current.field.ball_owner==*out.winner && n.current.field.side==(outcome==1?11:0),
            "Inactive612 suppressed the actual winner608 branch");
        else require(!out.winner && out.rounds==4 && n.phase==FieldSessionPhase::keeper_event_race_timeout &&
            !n.clearance_race->remaining && out.presentation.size()==1 && out.presentation[0].kind==ControlPresentationKind::script &&
            out.presentation[0].id==52,"Inactive612 suppressed the actual timeout606/script52 branch");
        inactive_result_history(n,s);validate_classic_keeper_event_recovery(n);inactive_result_history(codec(n),s);
    }
}
void empty_scan_preserves_raw93_and255_with_full_partial_or_unknown_choices_through_race() {
    no_comparison_raw_result_survives_race(false);
}
void all_skipped_scan_preserves_raw93_and255_with_full_or_partial_choices_through_race() {
    no_comparison_raw_result_survives_race(true);
}
void active_contact_still_rejects_raw_result_mismatch_and_unsupported_contact_results() {
    const auto tail=blocked();validate_classic_keeper_event_tail(tail);
    const auto recovered=recover_keeper_event_ball(tail,content(),std::uint8_t{6}).state;
    validate_classic_keeper_event_recovery(recovered);(void)codec(recovered);
    auto intercepted=tail;intercepted.phase=FieldSessionPhase::keeper_event_intercepted;
    intercepted.current.field.selected_defenders=2;intercepted.current.field.side=0;intercepted.current.field.ball_owner=1;
    intercepted.current.field.ball_x=72;intercepted.current.field.ball_y=136;
    intercepted.current.field.ball_cell=field_cell_at(72,136);intercepted.current.field.elapsed=0;
    intercepted.area_sequence_result=3;intercepted.area_contact->result=3;intercepted.special_move_context->prepared_strength32.reset();
    validate_classic_keeper_event_tail(intercepted);
    const auto direct=continue_keeper_event_interception(intercepted,std::uint8_t{13}).state;
    validate_classic_keeper_event_recovery(direct);(void)codec(direct);
    const auto atomic=[](const PhaseSessionState& bad) {
        rejects([&]{validate_classic_keeper_event_recovery(bad);});
        std::ostringstream phase(std::ios::binary);phase<<"unchanged";rejects([&]{write_phase_session(phase,bad);});
        require(phase.str()=="unchanged","Invalid active contact emitted a partial phase save");
        MatchRuntimeState m{};m.session=bad;m.mode=MatchTimingMode::original_backed;m.random_values_known=false;
        m.retained_defense_action=bad.keeper_menu_action;const MatchContentIdentity identity{{53}};
        std::ostringstream saved(std::ios::binary);saved<<"unchanged";rejects([&]{write_match_save(saved,m,identity);});
        require(saved.str()=="unchanged","Invalid active contact emitted a partial match save");
    };
    for(const auto raw:{std::uint8_t{0},std::uint8_t{93},std::uint8_t{255}}) {
        auto bad=tail;bad.area_sequence_result=raw;rejects([&]{validate_classic_keeper_event_tail(bad);});
        bad=recovered;bad.area_sequence_result=raw;atomic(bad);
    }
    for(const auto raw:{std::uint8_t{0},std::uint8_t{4},std::uint8_t{93},std::uint8_t{255}}) {
        auto bad=direct;bad.area_sequence_result=raw;bad.area_contact->result=raw;atomic(bad);
    }
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]{
        {"role",classifier_assigns_only_the_new_recovery_phases},
        {"timeout_race",exhausted_prefix_runs_four_actual_pairs_without_clock_rng_or_history_rewrites},
        {"empty_race",empty_prefix_retains_any_raw_cursor_and_unknown_choices_through_the_race},
        {"winners",actual_winners_transfer_and_position_before_any_area_or28_62_presentation},
        {"race_atomic",race_rejects_unfinished_prefix_missing_content_and_unavailable_candidates_atomically},
        {"timeout_ack",timeout_ack_uses_separate_actual_random_and_display_aliases_without_movement},
        {"timeout_recovery",timeout_recovery_bypasses_jitter_runs_c606_once_and_retains_raw_capture_history},
        {"result2",result2_recovery_jitters_once_preserves_count0_history_and_reports_boundary_before_c606},
        {"result3",result3_continuation_observes_motion_without_repeating_c606},
        {"area_gate",area_gate_selects_general_goal_area_ids_and_preserves_inactive_physical_bytes},
        {"area_selection",area_selection_overwrites_only_the_new_active_ids_and_nonarea_rejects_atomically},
        {"atomic",malformed_recovery_states_and_replayed_operations_reject_atomically},
        {"empty_inactive612",empty_scan_preserves_raw93_and255_with_full_partial_or_unknown_choices_through_race},
        {"skipped_inactive612",all_skipped_scan_preserves_raw93_and255_with_full_or_partial_choices_through_race},
        {"active612",active_contact_still_rejects_raw_result_mismatch_and_unsupported_contact_results}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
