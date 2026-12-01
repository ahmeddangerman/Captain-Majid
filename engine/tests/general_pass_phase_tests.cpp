#include "captain/ball_flight_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/match_save.hpp"
#include "captain/period_session.hpp"
#include "captain/area_ai_session.hpp"
#include "captain/area_shot_continuation.hpp"
#include "captain/keeper_session.hpp"
#include "captain/recovery_session.hpp"
#include "opponent_area_shot_session_tests.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
std::string bytes(const captain::PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary); captain::write_phase_session(out,s); return out.str();
}
template<class F> void rejects_at(unsigned line,F operation) {
    bool invalid=false;try {operation();}catch(const std::invalid_argument&){invalid=true;}
    if(!invalid)throw std::runtime_error("Malformed general pass state accepted at line "+std::to_string(line));
}
#define rejects(...) rejects_at(__LINE__, __VA_ARGS__)
captain::PhaseSessionState arrival(unsigned side, unsigned action, unsigned cursor) {
    using namespace captain;
    PhaseSessionState s{};
    s.phase=FieldSessionPhase::ordinary_pass_flight_arrival;
    auto& f=s.current.field;
    f.side=static_cast<std::uint8_t>(side);f.ball_owner=static_cast<std::uint8_t>(side+2);
    f.ball_x=132;f.ball_y=124;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
    s.current.clock.remaining=203;
    s.action=ActionContext{};s.action->action=static_cast<std::uint8_t>(action);s.action->power=7;
    s.recovery=RecoveryContext{};s.control=ControlContext{};s.control->controlled_player=1;
    s.scheduling=SchedulingContext{};s.experience=ExperienceState{};
    s.area_defender_cursor=static_cast<std::uint8_t>(cursor);s.area_sequence_result=255;s.saved_ball_flight_flag=1;
    const auto recipient=static_cast<std::uint8_t>(side+7);
    s.area_ai_target=PhaseSessionState::AreaAiTarget{recipient,f.ball_cell,0};
    s.shot_flight=ShotFlightContext{5,f.ball_cell,255,false};
    s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((132u<<8)|17u),static_cast<std::uint16_t>((124u<<8)|211u),256,0,0,1};
    for(auto& m:f.motion) {m.x=(128u<<8)|37u;m.y=(124u<<8)|199u;}
    auto& m=f.motion[field_motion_index(recipient)];m.x=(140u<<8)|91u;m.y=(132u<<8)|83u;
    return s;
}
void reception_and_roundtrip() {
    using namespace captain;
    for(const auto side:{0u,11u})for(const auto action:{1u,3u})for(unsigned cursor=0;cursor<=5;++cursor) {
        auto s=arrival(side,action,cursor);
        validate_phase_session(s);
        const auto before=bytes(s);
        const auto received=continue_ordinary_pass_reception(s);
        require(bytes(s)==before,"Reception mutated its input");
        const auto positioned=position_ordinary_pass_recipient(received);
        const auto& f=positioned.current.field;
        require(f.ball_owner==side+7 && f.ball_x==140 && f.ball_y==132 && f.ball_cell==field_cell_at(140,132),"Recipient must use current motion XY/cell");
        require((positioned.ball_trajectory->x&255u)==17 && (positioned.ball_trajectory->y&255u)==211,"Reception changed ball fractions");
        const auto& m=f.motion[field_motion_index(f.ball_owner)];
        require((m.x&255u)==91 && (m.y&255u)==83,"Reception changed player fractions");
        const auto entered=continue_ordinary_pass_control(positioned,64);
        require(entered.area_defender_cursor==cursor && entered.saved_ball_flight_flag==1 && !entered.ball_trajectory && !entered.area_ai_target,"Control did not retain numeric residue");
        std::istringstream saved(bytes(entered),std::ios::binary);
        require(bytes(load_phase_session(saved))==bytes(entered),"General pass snapshot did not roundtrip");
        rejects([&]{continue_ordinary_pass_reception(received);});
    }
}
void malformed_and_atomic() {
    using namespace captain;
    auto s=arrival(11,3,5);validate_phase_session(s);const auto before=bytes(s);
    for(unsigned mutation=0;mutation<7;++mutation) {
        auto bad=s;
        if(mutation==0)bad.area_ai_target->recipient=3;
        if(mutation==1)bad.area_defender_cursor=6;
        if(mutation==2)bad.action->action=2;
        if(mutation==3)bad.ball_trajectory->x^=256;
        if(mutation==4)bad.shot_flight->destination^=1;
        if(mutation==5)bad.current.field.selected_defenders=5;
        if(mutation==6){bad.current.field.selected_defenders=1;bad.scheduling->selected_ids[0]=15;}
        rejects([&]{validate_phase_session(bad);});
    }
    auto blocked=s;blocked.current.field.selected_defenders=1;blocked.scheduling->selected_ids[0]=3;
    validate_phase_session(blocked);const auto blocked_before=bytes(blocked);
    rejects([&]{continue_ordinary_pass_reception(blocked);});
    require(bytes(blocked)==blocked_before && bytes(s)==before,"Failed reception changed input");
    auto received=continue_ordinary_pass_reception(s);received.current.field.motion[field_motion_index(18)].x=20u<<8;
    const auto invalid_before=bytes(received);
    rejects([&]{position_ordinary_pass_recipient(received);});
    require(bytes(received)==invalid_before,"Failed recipient placement changed input");
}
void inactive_residue_and_active_queue() {
    using namespace captain;
    for(const auto side:{0u,11u})for(const auto action:{1u,3u})for(unsigned cursor=0;cursor<=5;++cursor) {
        const auto positioned=position_ordinary_pass_recipient(continue_ordinary_pass_reception(arrival(side,action,cursor)));
        auto control=continue_ordinary_pass_control(positioned,0);
        for(const auto phase:{FieldSessionPhase::player_control,FieldSessionPhase::control_ready,
                             FieldSessionPhase::action_menu_pending,FieldSessionPhase::control_clock_pending}) {
            control.phase=phase;
            validate_phase_session(control);
            const auto encoded=bytes(control);std::istringstream saved(encoded,std::ios::binary);
            require(bytes(load_phase_session(saved))==encoded,"Inactive pass residue snapshot changed");
        }
        auto retained=control;retained.area_defender_cursor=65;
        const auto encoded=bytes(retained);std::istringstream saved(encoded,std::ios::binary);
        require(bytes(load_phase_session(saved))==encoded,"Inactive cursor was constrained as an active defender index");
    }
    for(const auto side:{0u,11u})for(unsigned count=2;count<=(side==0?5u:4u);++count) {
        auto s=arrival(side,3,0);s.area_ai_target->recipient=255;s.current.field.selected_defenders=static_cast<std::uint8_t>(count);
        for(unsigned i=0;i<count;++i)s.scheduling->selected_ids[i]=static_cast<std::uint8_t>((side==0?12:1)+i);
        for(unsigned cursor=1;cursor<count;++cursor) {
            s.area_defender_cursor=static_cast<std::uint8_t>(cursor);s.current.field.elapsed=static_cast<std::uint8_t>(cursor);
            validate_phase_session(s);
            auto bad=s;bad.area_defender_cursor=static_cast<std::uint8_t>(count);
            rejects([&]{validate_phase_session(bad);});
            bad=s;bad.current.field.elapsed=static_cast<std::uint8_t>(cursor+1);
            rejects([&]{validate_phase_session(bad);});
        }
    }
}
void completed_nonterminal_result_is_retained() {
    using namespace captain;
    for(const auto side:{0u,11u})for(const auto action:{1u,3u})for(const auto result:{0u,1u}) {
        auto s=arrival(side,action,3);s.area_sequence_result=static_cast<std::uint8_t>(result);
        validate_phase_session(s);
        const auto entered=continue_ordinary_pass_control(position_ordinary_pass_recipient(continue_ordinary_pass_reception(s)),64);
        require(entered.area_sequence_result==result,"Reception cleared the completed original contact result");
    }
    // Empty field prefixes do not write0612 before the next pass. These are
    // inactive prior results, not a newly compared terminal contact.
    for(const auto side:{0u,11u})for(const auto action:{1u,3u})for(const auto residue:{2u,3u,4u}) {
        auto inactive=arrival(side,action,5);inactive.area_sequence_result=static_cast<std::uint8_t>(residue);
        const auto entered=continue_ordinary_pass_control(position_ordinary_pass_recipient(continue_ordinary_pass_reception(inactive)),64);
        require(entered.area_sequence_result==residue && entered.area_defender_cursor==5,
                "Reception cleared original inactive empty-prefix residue");
        std::istringstream saved(bytes(entered),std::ios::binary);
        require(bytes(load_phase_session(saved))==bytes(entered),"Inactive pass residue did not roundtrip");
    }
    auto malformed=arrival(0,1,1);malformed.area_sequence_result=5;
    rejects([&]{continue_ordinary_pass_reception(malformed);});
}
void away_flight_accumulation_stops_at_four() {
    using namespace captain;
    auto s=arrival(11,3,3);s.phase=FieldSessionPhase::ordinary_pass_flight_callback;
    s.area_ai_target->cell=137;s.shot_flight->destination=137;
    s.current.field.random_first=1;s.current.field.selected_defenders=3;s.scheduling->selected_ids={7,8,9,0,0};
    for(const auto id:{7u,8u,9u}) {auto& m=s.current.field.motion[field_motion_index(static_cast<std::uint8_t>(id))];m.x=80u<<8;m.y=80u<<8;}
    const auto before=bytes(s);
    const auto accumulated=resolve_ordinary_pass_ball_cell(s);
    require(accumulated.current.field.selected_defenders==4 && accumulated.scheduling->selected_ids==std::array<std::uint8_t,5>{7,8,9,1,0},"Away flight accumulation exceeded four slots");
    require(bytes(s)==before,"Flight accumulation changed input");
}
void match_save_roundtrip() {
    using namespace captain;
    MatchContentIdentity identity{};identity[0]=1;
    for(const auto side:{0u,11u})for(const auto action:{1u,3u})for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed}) {
        MatchRuntimeState state{};state.session=arrival(side,action,5);
        state.mode=mode;state.demo_rng=mode==MatchTimingMode::provisional_demo?1:0;
        state.retained_defense_action=2;state.ball_fraction=MatchBallFraction{17,211};
        for(unsigned step=0;step<2;++step) {
            std::ostringstream encoded(std::ios::binary);write_match_save(encoded,state,identity);
            const auto before=encoded.str();std::istringstream source(before,std::ios::binary);
            const auto restored=load_match_save(source,identity);
            std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
            require(before==again.str(),"General pass CMJMATCH changed on reload");
            std::istringstream truncated(before.substr(0,before.size()-1),std::ios::binary);
            rejects([&]{load_match_save(truncated,identity);});
            auto mismatch=identity;mismatch[0]=2;std::istringstream wrong(before,std::ios::binary);
            rejects([&]{load_match_save(wrong,mismatch);});
            if(step==0)state.session=continue_ordinary_pass_control(position_ordinary_pass_recipient(continue_ordinary_pass_reception(state.session)),64);
        }
    }
}
void external_away_flight_retained_action_roundtrip() {
    using namespace captain;
    MatchContentIdentity identity{};identity[0]=1;
    for(const auto action:{1u,3u}) {
        MatchRuntimeState state{};state.session=arrival(11,action,1);
        auto& s=state.session;s.phase=FieldSessionPhase::field;s.area_sequence_result=1;
        const auto target=*s.area_ai_target;const auto trajectory=*s.ball_trajectory;
        s.area_ai_target.reset();s.shot_flight.reset();s.ball_trajectory.reset();
        state.mode=MatchTimingMode::provisional_demo;state.demo_rng=1;state.retained_defense_action=2;
        state.defense_menu=MatchDefenseMenu{};auto& menu=*state.defense_menu;
        menu.stage=MatchDefenseStage::ai_flight_arrived;menu.ai_pass_target=MatchAiPassTarget{target.recipient,target.cell};
        menu.ai_pass_distance=5;menu.ai_trajectory=trajectory;menu.ai_ball_cell=target.cell;menu.attack_cost=80;
        if(action==3)menu.one_two_runner=s.current.field.ball_owner;
        else {menu.defender_count=1;menu.poll.cursor=1;menu.poll.defense.actions[0]=6;}
        std::ostringstream encoded(std::ios::binary);write_match_save(encoded,state,identity);
        const auto before=encoded.str();std::istringstream source(before,std::ios::binary);
        const auto restored=load_match_save(source,identity);
        std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
        require(before==again.str(),"External away flight lost its actual defensive action on reload");
    }
}
void pending_clock_and_period_snapshots() {
    using namespace captain;
    for(const auto side:{0u,11u})for(const auto action:{1u,3u})for(unsigned code=0;code<4;++code) {
        auto s=arrival(side,action,1);s.phase=FieldSessionPhase::pass_contact_added_time;
        s.current.clock.remaining=0;s.current.clock.extra_time=12;
        s.current.field.selected_defenders=3;
        for(unsigned i=0;i<3;++i)s.scheduling->selected_ids[i]=static_cast<std::uint8_t>((side==0?12:1)+i);
        s.recovery->opposing_player=s.scheduling->selected_ids[1];s.area_sequence_result=static_cast<std::uint8_t>(code);
        s.current.field.elapsed=static_cast<std::uint8_t>(1+(code<2?1:2));
        if(code==2)s.current.field.ball_x=128;
        validate_phase_session(s);
        const auto encoded=bytes(s);std::istringstream source(encoded,std::ios::binary);
        require(bytes(load_phase_session(source))==encoded,"Pending pass snapshot changed on reload");
        MatchContentIdentity identity{};identity[0]=1;
        MatchRuntimeState match{};match.session=s;match.retained_defense_action=2;match.ball_fraction=MatchBallFraction{17,211};
        std::ostringstream full(std::ios::binary);write_match_save(full,match,identity);
        std::istringstream full_source(full.str(),std::ios::binary);const auto restored=load_match_save(full_source,identity);
        std::ostringstream full_again(std::ios::binary);write_match_save(full_again,restored,identity);
        require(full_again.str()==full.str(),"Strict pending pass match snapshot changed");
        for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed}) {
            auto bad=match;bad.mode=mode;bad.demo_rng=mode==MatchTimingMode::provisional_demo?1:0;
            bad.retained_defense_action=3;
            rejects([&]{std::ostringstream out;write_match_save(out,bad,identity);});
        }
        for(unsigned mutation=0;mutation<15;++mutation) {
            auto bad=s;
            if(mutation==0)bad.current.clock.remaining=1;
            if(mutation==1)bad.current.clock.extra_time=0;
            if(mutation==2)bad.area_defender_cursor=3;
            if(mutation==3)bad.recovery->opposing_player=static_cast<std::uint8_t>(side+2);
            if(mutation==4)bad.area_sequence_result=4;
            if(mutation==5)bad.current.field.elapsed=0;
            if(mutation==6)bad.ball_trajectory.reset();
            if(mutation==7)bad.current.field.ball_x=20;
            if(mutation==8)bad.pending=PendingTerminalContact{};
            if(mutation==9)bad.scheduling->selected_ids[0]=static_cast<std::uint8_t>(side+2);
            if(mutation==10)bad.current.field.selected_defenders=0;
            if(mutation==11)bad.current.clock.script_flags=64;
            if(mutation==12)bad.ball_trajectory->flags=0;
            if(mutation==13)bad.area_ai_target->recipient=static_cast<std::uint8_t>((side^11u)+2);
            if(mutation==14)bad.human_pass_cursor=90;
            rejects([&]{validate_phase_session(bad);});
        }
    }
    auto ended=continue_ordinary_pass_control(position_ordinary_pass_recipient(continue_ordinary_pass_reception(arrival(11,3,5))),64);
    ended.phase=FieldSessionPhase::period_end;ended.current.clock.remaining=0;
    ended.score=MatchScoreContext{};ended.kickoff_formation=KickoffFormationContext{{124,132}};
    validate_phase_session(ended);const auto before=bytes(ended);
    FieldPlayerProfiles field{};GoalkeeperProfiles keeper{};
    const auto display=transition_classic_period_session(ended,ClassicPeriodEvent::tick,{},field,keeper,nullptr);
    require(display.state.phase==FieldSessionPhase::observed_period_display && display.state.area_defender_cursor==5 && display.state.kickoff_formation->keeper_y[0]==124,"Period display lost pass residue or historical keeper positions");
    require(bytes(ended)==before,"Period entry mutated input");
    std::istringstream old(before,std::ios::binary);require(bytes(load_phase_session(old))==before,"Period pass snapshot changed on reload");
}
void intercepted_prefix_match_snapshot() {
    using namespace captain;
    for(const auto side:{0u,11u})for(const auto action:{1u,3u})for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed}) {
        auto s=arrival(side^11u,action,0);s.phase=FieldSessionPhase::player_control;
        s.current.field.side=static_cast<std::uint8_t>(side);s.current.field.ball_owner=static_cast<std::uint8_t>(side+1);
        s.current.field.selected_defenders=1;s.scheduling->selected_ids[0]=s.current.field.ball_owner;
        s.recovery->opposing_player=s.current.field.ball_owner;s.area_sequence_result=3;
        s.area_ai_target.reset();s.shot_flight.reset();s.ball_trajectory.reset();
        MatchRuntimeState state{};state.session=s;state.mode=mode;state.demo_rng=mode==MatchTimingMode::provisional_demo?1:0;state.retained_defense_action=2;
        MatchContentIdentity identity{};identity[0]=1;
        std::ostringstream encoded(std::ios::binary);write_match_save(encoded,state,identity);
        std::istringstream source(encoded.str(),std::ios::binary);const auto restored=load_match_save(source,identity);
        std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
        require(again.str()==encoded.str(),"Interception prefix/defensive action snapshot changed");
        if(side==0) {auto bad=state;bad.session.recovery->opposing_player=2;
            rejects([&]{std::ostringstream out;write_match_save(out,bad,identity);});}
    }
}
void timed_out_free_pass_resolves_after_stationary_recovery() {
    using namespace captain;
    auto s=arrival(0,1,5);s.phase=FieldSessionPhase::ordinary_free_pass_contest_winner;
    s.area_ai_target->recipient=255;s.current.field.ball_owner=1;s.current.field.elapsed=0;
    s.current.field.motion[field_motion_index(1)].x=static_cast<std::uint16_t>((132u<<8)|37u);
    s.current.field.motion[field_motion_index(1)].y=static_cast<std::uint16_t>((124u<<8)|199u);
    validate_phase_session(s);const auto before=bytes(s);
    const auto control=continue_ordinary_pass_control(s,64);
    require(control.current.field.elapsed==0 && control.current.field.ball_owner==1,"Timeout recovery invented a race movement tick");
    require(bytes(s)==before,"Timeout resolution changed input");
    auto bad=s;bad.current.field.elapsed=2;rejects([&]{validate_phase_session(bad);});
    bad=s;bad.current.field.motion[field_motion_index(1)].x^=256;rejects([&]{validate_phase_session(bad);});
}
void unopposed_pass_preserves_known_defensive_action() {
    using namespace captain;
    MatchContentIdentity identity{};identity[0]=1;
    for(const auto side:{0u,11u})for(const auto action:{1u,3u})for(const auto cursor:{0u,5u})
    for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed})
    for(unsigned retained=0;retained<=6;++retained) {
        MatchRuntimeState state{};state.session=arrival(side,action,cursor);
        state.mode=mode;state.demo_rng=mode==MatchTimingMode::provisional_demo?1:0;
        state.retained_defense_action=static_cast<std::uint8_t>(retained);
        for(unsigned step=0;step<3;++step) {
            if(step==2) {
                state.session=arrival(side,action,0);state.session.area_sequence_result=0;
                state.session.current.field.selected_defenders=1;
                state.session.scheduling->selected_ids[0]=static_cast<std::uint8_t>((side==0?12:1));
            }
            std::ostringstream encoded(std::ios::binary);write_match_save(encoded,state,identity);
            std::istringstream in(encoded.str(),std::ios::binary);const auto restored=load_match_save(in,identity);
            std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
            require(again.str()==encoded.str(),"Unopposed pass changed the retained defensive action");
            auto bad=state;bad.session.current.field.side=1;
            std::ostringstream invalid(std::ios::binary);
            rejects([&]{write_match_save(invalid,bad,identity);});
            require(invalid.str().empty(),"Invalid pass possession side wrote partial match output");
            if(!step) {
                state.session=continue_ordinary_pass_control(position_ordinary_pass_recipient(continue_ordinary_pass_reception(state.session)),64);
                state.session.phase=FieldSessionPhase::player_control;
            }
        }
    }
}
void compared_pass_period_end_keeps_active_prefix() {
    using namespace captain;
    MatchContentIdentity identity{};identity[0]=1;
    for(const auto side:{0u,11u})for(const auto action:{1u,3u}) {
        MatchRuntimeState state{};auto& s=state.session;s=arrival(side,action,0);
        s.phase=FieldSessionPhase::period_end;s.current.clock.remaining=0;s.current.clock.extra_time=0;
        s.current.field.selected_defenders=1;s.scheduling->selected_ids[0]=static_cast<std::uint8_t>((side==0?12:1));
        s.recovery->opposing_player=s.scheduling->selected_ids[0];s.current.field.elapsed=1;s.area_sequence_result=0;
        s.area_ai_target.reset();s.shot_flight.reset();s.ball_trajectory.reset();
        state.retained_defense_action=2;
        std::ostringstream encoded(std::ios::binary);write_match_save(encoded,state,identity);
        std::istringstream in(encoded.str(),std::ios::binary);const auto restored=load_match_save(in,identity);
        std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
        require(again.str()==encoded.str(),"Period end changed the active pass prefix");
    }
}
void blocked_pass_boundary_restart_match_snapshot() {
    using namespace captain;
    MatchContentIdentity identity{};identity[0]=1;
    for(const auto side:{0u,11u})for(const auto action:{1u,3u}) {
        MatchRuntimeState state{};auto& s=state.session;s=arrival(side,action,0);
        s.phase=FieldSessionPhase::boundary_restart;s.area_sequence_result=2;s.current.field.elapsed=2;
        s.current.field.ball_x=224;s.recovery->opposing_player=static_cast<std::uint8_t>((side==0?12:1));
        s.area_ai_target.reset();s.shot_flight.reset();s.ball_trajectory.reset();
        state.retained_defense_action=2;
        std::ostringstream encoded(std::ios::binary);write_match_save(encoded,state,identity);
        std::istringstream in(encoded.str(),std::ios::binary);const auto restored=load_match_save(in,identity);
        std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
        require(again.str()==encoded.str(),"Blocked pass restart changed its defensive action");
        auto bad=state;bad.session.area_sequence_result=0;
        rejects([&]{std::ostringstream out;write_match_save(out,bad,identity);});
        bad=state;bad.retained_defense_action=3;
        rejects([&]{std::ostringstream out;write_match_save(out,bad,identity);});
    }
}
void pass_goal_area_handoff_retains_inactive_cursor() {
    using namespace captain;
    MatchContentIdentity identity{};identity[0]=1;
    for(const auto side:{0u,11u})for(const auto action:{1u,3u})for(unsigned cursor=0;cursor<=5;++cursor) {
        MatchRuntimeState state{};auto& s=state.session;s=arrival(side,action,cursor);
        s.phase=FieldSessionPhase::keeper_interaction;s.area_sequence_result=0;
        s.current.field.ball_x=static_cast<std::uint8_t>(side==0?184:72);s.current.field.ball_y=132;
        s.current.field.ball_cell=field_cell_at(s.current.field.ball_x,s.current.field.ball_y);
        s.area_ai_target.reset();s.shot_flight.reset();s.ball_trajectory.reset();
        for(unsigned retained=0;retained<=6;++retained) {
            state.retained_defense_action=static_cast<std::uint8_t>(retained);
            std::ostringstream encoded(std::ios::binary);write_match_save(encoded,state,identity);
            std::istringstream in(encoded.str(),std::ios::binary);const auto restored=load_match_save(in,identity);
            std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
            require(again.str()==encoded.str(),"Goal-area pass handoff changed inactive residue");
        }
        auto retained=state;retained.session.area_defender_cursor=65;
        std::ostringstream encoded(std::ios::binary);write_match_save(encoded,retained,identity);
        std::istringstream input(encoded.str(),std::ios::binary);const auto restored=load_match_save(input,identity);
        std::ostringstream repeated(std::ios::binary);write_match_save(repeated,restored,identity);
        require(restored.session.area_defender_cursor==65 && repeated.str()==encoded.str(),
            "Goal-area pass handoff constrained an inactive cursor as an active index");
        auto bad=s;bad.area_defender_cursor=1;bad.saved_ball_flight_flag=0;rejects([&]{validate_phase_session(bad);});
        bad=s;bad.current.field.selected_defenders=1;bad.scheduling->selected_ids[0]=static_cast<std::uint8_t>((side==0?12:1));
        bad.area_defender_cursor=1;rejects([&]{validate_phase_session(bad);});
    }
}
void pass_residue_survives_area_choice_until_actual_initialization() {
    using namespace captain;
    MatchContentIdentity identity{};identity[0]=1;
    for(const auto action:{0u,1u})for(unsigned cursor=0;cursor<=5;++cursor)
    for(const auto phase:{FieldSessionPhase::keeper_area_ai_chosen,FieldSessionPhase::keeper_area_attack_prepared,
                         FieldSessionPhase::keeper_area_prefix_clock_done,FieldSessionPhase::keeper_area_attack_continuation}) {
        MatchRuntimeState state{};auto& s=state.session;s=arrival(11,1,cursor);s.phase=phase;
        s.current.field.ball_x=72;s.current.field.ball_y=132;s.current.field.ball_cell=field_cell_at(72,132);
        s.action->action=static_cast<std::uint8_t>(action);s.action->menu_route=1;s.action->cursor=0;
        s.recovery->attack_subtype=static_cast<std::uint8_t>(action==0?1:0);s.recovery->ball_variant=1;
        s.area_sequence_result=phase==FieldSessionPhase::keeper_area_ai_chosen || phase==FieldSessionPhase::keeper_area_attack_prepared?1:0;
        s.shot_flight.reset();s.ball_trajectory.reset();s.keeper_area=KeeperAreaContext{};
        s.area_ai_target=action==0?PhaseSessionState::AreaAiTarget{}:PhaseSessionState::AreaAiTarget{18,field_cell_at(140,132),0};
        if(phase!=FieldSessionPhase::keeper_area_ai_chosen)s.area_ai_target->cost=5;
        for(unsigned retained=0;retained<=6;++retained) {
            state.retained_defense_action=static_cast<std::uint8_t>(retained);
            std::ostringstream out(std::ios::binary);write_match_save(out,state,identity);
            std::istringstream in(out.str(),std::ios::binary);const auto restored=load_match_save(in,identity);
            std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
            require(out.str()==again.str(),"Area choice/preparation changed inactive pass residue");
        }
        auto bad=s;bad.area_defender_cursor=6;rejects([&]{validate_phase_session(bad);});
        bad=s;bad.phase=FieldSessionPhase::keeper_area_defenders_announced;
        bad.current.field.selected_defenders=1;bad.scheduling->selected_ids[0]=1;
        bad.action->cursor=1;bad.area_defense=KeeperAreaDefenseContext{};bad.area_defense->actions[0]=3;
        bad.area_defender_cursor=1;rejects([&]{validate_phase_session(bad);});
    }
    // This existing nonempty area fixture reaches the real82B8 initializer.
    for(unsigned cursor=0;cursor<=5;++cursor) {
        auto s=arrival(11,1,cursor);s.phase=FieldSessionPhase::keeper_area_attack_prepared;
        s.current.field.ball_owner=12;s.current.field.ball_x=53;s.current.field.ball_y=132;
        s.current.field.ball_cell=field_cell_at(53,132);s.current.clock.remaining=113;
        s.current.field.selected_defenders=2;s.scheduling->selected_ids={0,2,0,0,0};
        s.action->action=0;s.action->menu_route=1;s.action->cursor=2;
        s.recovery->attack_subtype=1;s.recovery->ball_variant=1;s.recovery->opposing_player=2;
        s.area_sequence_result=1;s.keeper_area=KeeperAreaContext{};
        s.area_defense=KeeperAreaDefenseContext{};s.area_defense->actions={4,3,255,255};
        s.area_ai_target=PhaseSessionState::AreaAiTarget{};s.shot_flight.reset();s.ball_trajectory.reset();
        const auto before=bytes(s);const auto initialized=begin_prepared_area_defense(s).state;
        require(initialized.phase==FieldSessionPhase::keeper_area_defense_entry &&
                !initialized.area_defender_cursor && !initialized.area_sequence_result,
                "Nonempty area initialization must perform the original cursor/result reset");
        require(bytes(s)==before,"Area initialization changed its input");
    }
}
void zero_prefix_shot_continues_to_keeper_without_resetting_pass_residue() {
    using namespace captain;
    auto content=opponent_area_shot_tests::synthetic_content();
    content.goalkeepers.skills.resize(1);content.goalkeepers.skills[0].fill(20);
    content.keeper.skill_selectors={25,26,25,28};content.keeper.strength_curve.fill(240);
    for(auto& moves:content.keeper.moves)moves={{0,0,10,0}};
    content.keeper_range=255;content.keeper_offset=128;content.keeper_thresholds={200,180,100,0};
    ShotApproachContent approach{};approach.outer_distance.fill(2);approach.inner_distance.fill(3);approach.inner_distance_next=3;
    MovementGeometryContent geometry{};geometry.direction_thresholds.fill(65535);
    BallVelocityContent velocity{};velocity.quarter_wave.fill(256);
    const auto roundtrip=[](const PhaseSessionState& s) {
        const auto raw=bytes(s);std::istringstream in(raw,std::ios::binary);
        require(bytes(load_phase_session(in))==raw,"Zero-prefix area-shot snapshot changed");
    };
    for(unsigned cursor=0;cursor<=5;++cursor) {
        auto s=opponent_area_shot_tests::fixture();s.phase=FieldSessionPhase::keeper_area_attack_continuation;
        s.current.field.selected_defenders=0;s.current.field.ball_x=68;s.current.field.ball_y=132;
        s.current.field.ball_cell=field_cell_at(68,132);s.current.field.random_first=1;
        s.scheduling->selected_ids.fill(0);s.action->cursor=0;s.area_defense->actions.fill(255);
        s.area_defender_cursor=static_cast<std::uint8_t>(cursor);s.saved_ball_flight_flag=1;
        s.control->last_carrier_cell=0;s.recovery->opposing_player=0;
        s.current.field.roster[0]={1,0,400};
        for(auto& player:s.current.field.motion)player.status=1;
        roundtrip(s);const auto before=bytes(s);
        auto next=continue_session_opponent_area_shot_after_presentation(s,64,0,*content.contact,3).state;
        require(bytes(s)==before && next.area_defender_cursor==cursor,"Zero-prefix shot reset cursor before area continuation");roundtrip(next);
        next=prepare_session_opponent_area_shot_approach(next,approach).state;roundtrip(next);
        next=begin_session_opponent_area_shot_flight(next,{17,211,0,0},geometry,velocity);roundtrip(next);
        require(!next.saved_ball_flight_flag && next.area_defender_cursor==cursor,"Flight setup lost retained cursor when clearing the pass flag");
        unsigned callbacks=0;
        for(unsigned guard=0;next.phase==FieldSessionPhase::ball_advance_ready && guard<128;++guard) {
            next=advance_session_opponent_area_shot_ball_cell(next).state;roundtrip(next);
            if(next.phase==FieldSessionPhase::ball_cell_callback) {
                next=resolve_session_opponent_area_shot_ball_cell(next);++callbacks;roundtrip(next);
            }
            require(next.area_defender_cursor==cursor,"Moving area-shot flight reset the incoming cursor");
        }
        require(callbacks && next.phase==FieldSessionPhase::ball_arrival_callback,"Zero-prefix moving flight did not reach keeper entry");
        next=enter_session_opponent_area_shot_keeper(next);roundtrip(next);
        next=prepare_session_keeper_entry(next);roundtrip(next);
        require(next.area_defender_cursor==cursor,"Keeper entry reset the cursor before comparison");
        next.action->menu_route=4;next.action->cursor=128;roundtrip(next);
        require(next.area_defender_cursor==cursor,"Keeper menu acknowledgement reset the cursor before comparison");
        const auto compared=resolve_prepared_session_keeper(next,0,0,4,content);roundtrip(compared);
        require(!compared.area_defender_cursor,"Keeper comparison must reset the retained cursor");
        auto bad=compared;bad.area_defender_cursor=1;rejects([&]{validate_phase_session(bad);});
    }
}
void general_pass_receipt_enters_original_goal_area_setup() {
    using namespace captain;
    for(const auto side:{0u,11u})for(unsigned offset=1;offset<=10;++offset)for(const auto action:{1u,3u})
    for(const auto x:{72u,184u})for(const auto cursor:{0u,5u})for(const auto route:{0u,4u})
    for(const auto variant:{0u,2u})for(const auto selected:{false,true}) {
        auto s=arrival(side,action,cursor);s.phase=FieldSessionPhase::keeper_interaction;
        auto& f=s.current.field;f.ball_owner=static_cast<std::uint8_t>(side+offset);
        f.ball_x=static_cast<std::uint8_t>(x);f.ball_y=132;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
        f.random_first=3;f.random_second=0;s.action->menu_route=static_cast<std::uint8_t>(route);
        s.recovery->ball_variant=static_cast<std::uint8_t>(variant);s.area_sequence_result=1;
        s.area_ai_target.reset();s.shot_flight.reset();s.ball_trajectory.reset();
        for(unsigned id=1;id<=21;++id)if(id!=11) {
            auto& player=f.motion[field_motion_index(static_cast<std::uint8_t>(id))];
            player.x=static_cast<std::uint16_t>((x<<8)|91);player.y=(132u<<8)|83u;
            player.status=static_cast<std::uint8_t>(selected && ((id<11)!=(side==0))?0:1);
        }
        require(is_goal_area_pass_receipt(s) && is_opponent_goal_area_pass_receipt(s),"Coherent pass receipt was not recognized");
        const auto before=bytes(s);const auto prepared=prepare_session_keeper_area(s);
        require(bytes(s)==before,"Goal-area receipt setup changed its input");
        require(prepared.phase==FieldSessionPhase::keeper_area_prepared && prepared.keeper_area &&
                prepared.action->menu_route==(((x<80?0u:11u)==side)?2:1) && prepared.recovery->ball_variant==2 &&
                prepared.area_defender_cursor==cursor && prepared.area_sequence_result==1 && prepared.saved_ball_flight_flag==1,
                "Goal-area receipt setup changed the original route/variant/residue");
        const auto count=selected?(side==0?5u:4u):0u;
        require(prepared.current.field.selected_defenders==count,"Goal-area receipt did not select its current cell prefix");
        for(unsigned i=0;i<5;++i)require(prepared.scheduling->selected_ids[i]==(i<count?(side==0?12u:1u)+i:0u),"Goal-area receipt selected an invalid prefix");
        const auto encoded=bytes(prepared);std::istringstream in(encoded,std::ios::binary);
        require(bytes(load_phase_session(in))==encoded,"Goal-area receipt setup snapshot changed");
        MatchRuntimeState match{};match.session=prepared;match.retained_defense_action=2;
        MatchContentIdentity identity{};identity[0]=1;
        std::ostringstream full(std::ios::binary);write_match_save(full,match,identity);
        std::istringstream saved(full.str(),std::ios::binary);const auto restored=load_match_save(saved,identity);
        std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
        require(full.str()==again.str(),"Goal-area receipt setup CMJMATCH changed");
    }
    auto s=arrival(11,3,0);s.phase=FieldSessionPhase::keeper_interaction;
    s.current.field.ball_x=72;s.current.field.ball_y=132;s.current.field.ball_cell=field_cell_at(72,132);
    s.area_ai_target.reset();s.shot_flight.reset();s.ball_trajectory.reset();
    for(unsigned mutation=0;mutation<7;++mutation) {
        auto bad=s;
        if(mutation==0)bad.area_defender_cursor=6;
        if(mutation==1)bad.action->action=2;
        if(mutation==2)bad.current.field.ball_x=100;
        if(mutation==3)bad.ball_trajectory=BallTrajectoryContext{};
        if(mutation==4)bad.control.reset();
        if(mutation==5)bad.area_sequence_result=5;
        if(mutation==6)bad.area_contact=AreaContactContext{};
        require(!is_goal_area_pass_receipt(bad),"Malformed active/context receipt was recognized");
        rejects([&]{prepare_session_keeper_area(bad);});
    }
}
}
int main() {try {reception_and_roundtrip();malformed_and_atomic();inactive_residue_and_active_queue();completed_nonterminal_result_is_retained();away_flight_accumulation_stops_at_four();match_save_roundtrip();external_away_flight_retained_action_roundtrip();pending_clock_and_period_snapshots();intercepted_prefix_match_snapshot();timed_out_free_pass_resolves_after_stationary_recovery();unopposed_pass_preserves_known_defensive_action();compared_pass_period_end_keeps_active_prefix();blocked_pass_boundary_restart_match_snapshot();pass_goal_area_handoff_retains_inactive_cursor();pass_residue_survives_area_choice_until_actual_initialization();zero_prefix_shot_continues_to_keeper_without_resetting_pass_residue();general_pass_receipt_enters_original_goal_area_setup();std::cout<<"PASS general_pass_phase_tests\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
