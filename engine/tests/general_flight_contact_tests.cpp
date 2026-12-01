#include "captain/general_pass_session.hpp"
#include "captain/field_state_io.hpp"
#include "opponent_area_shot_session_tests.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace captain;
using opponent_area_shot_tests::require;
template<class F>void rejects(F run) {
    try{run();}catch(const std::invalid_argument&){return;}
    throw std::runtime_error("Mismatched flight contact was accepted");
}
ShotContent content() {
    auto c=opponent_area_shot_tests::synthetic_content();
    c.field_players.skills[0].fill(16);
    c.defense.skill_selectors[0]={1,1,1};c.defense.moves[0]={{0,0,255,3}};
    c.defense.skill_selectors[2]={2,2,2};c.defense.moves[2]={{0,3,19,2}};
    c.flight=FlightContactContent{};c.flight->defense_actions={0,2};
    c.flight->eligibility={0,128};c.flight->variation={{{1,0},{1,255}}};
    c.flight->thresholds={{{200,100,50,0},{255,220,200,0}}};
    c.pass_flight_comparison=PassFlightComparisonContent{1,0,0,{200,100,50,0}};
    c.one_two_flight_comparison=PassFlightComparisonContent{1,255,0,{200,100,50,0}};
    c.contact->field_elapsed[0]=2;c.contact->field_elapsed[1]=1;c.contact->defender_status[0]=6;
    c.contact->field_elapsed[4]=2;c.contact->field_elapsed[5]=1;c.contact->defender_status[2]=9;
    c.movement->profiles.speeds.resize(1);c.movement->geometry.direction_thresholds.fill(65535);
    return c;
}
PhaseSessionState state(unsigned side,unsigned action=0) {
    auto s=opponent_area_shot_tests::fixture();auto& f=s.current.field;
    f.side=static_cast<std::uint8_t>(side);f.ball_owner=static_cast<std::uint8_t>(side+2);
    f.elapsed=0;f.selected_defenders=2;s.area_defender_cursor=0;
    s.action->action=static_cast<std::uint8_t>(action);s.action->power=17;
    const auto first=static_cast<std::uint8_t>(side==0?12:1);
    s.scheduling->selected_ids={first,static_cast<std::uint8_t>(first+1),0,0,0};
    for(auto& p:f.roster)p={4,0,400};
    for(auto& p:f.motion){p.x=100u<<8;p.y=124u<<8;p.status=0;}
    s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((53u<<8)|17u),
        static_cast<std::uint16_t>((132u<<8)|34u),7,11,3,0};
    return s;
}
GeneralPassComparison comparison(const PhaseSessionState& s,unsigned defense,unsigned code) {
    GeneralPassComparison c{};c.defender=s.scheduling->selected_ids[s.area_defender_cursor];
    c.defense_action=static_cast<std::uint8_t>(defense);
    c.contact.result_code=static_cast<std::uint8_t>(code);c.contact.loss=2;return c;
}
std::string field_bytes(const PhaseSessionState& s) {
    std::ostringstream stream(std::ios::binary);write_field_state(stream,s.current.field);return stream.str();
}
void no_energy(const PhaseSessionState& before,const PhaseSessionState& after) {
    for(unsigned i=0;i<before.current.field.roster.size();++i)
        require(before.current.field.roster[i].stamina==after.current.field.roster[i].stamina,
            "Numeric flight contact spent actor or defender stamina");
}
void shot_finish_missing_red() {
    const auto c=content();const auto s=state(0);
    // The witnessed RED used the old pass-only API, which must keep rejecting
    // defense0. The new explicit shot/flag API admits this physical operation.
    const auto out=finish_general_flight_contact(s,comparison(s,0,0),0,c);
    require(out.route==GeneralPassContactRoute::next_defender,"Ordinary shot contact did not advance its prefix");
}
void shot_comparison_uses_slot_zero() {
    const auto c=content();
    for(unsigned side:{0u,11u}) {
        const auto s=state(side);const auto id=s.scheduling->selected_ids[0];
        const auto value=compare_general_flight_defender(s,id,0,c);
        require(value.defender==id && value.defense_action==0 && value.preparation.skill_selector==1 &&
                value.preparation.stamina_cost==1023 && value.contact.result_code==0,
                "Shot flight did not use slot0 and ordinary defense0 stat preparation");
    }
}
void shot_loops_and_terminals() {
    const auto c=content();
    for(unsigned side:{0u,11u}) {
        auto s=state(side);const auto original=s;
        for(unsigned cursor=0;cursor<2;++cursor) {
            const auto out=finish_general_flight_contact(s,comparison(s,0,0),0,c);
            require(out.state.experience->totals[0]==32*(cursor+1) && out.state.current.clock.remaining==176-cursor,
                "Shot nonterminal XP or one-tick prelude was applied incorrectly");
            require(out.state.current.field.motion[field_motion_index(s.scheduling->selected_ids[cursor])].status==6,
                "Shot nonterminal physical defense0 did not write its status6");
            require(out.route==(cursor==0?GeneralPassContactRoute::next_defender:GeneralPassContactRoute::loop_complete),
                "Shot defender loop ended at the wrong boundary");
            s=out.state;no_energy(original,s);
        }
        require(s.area_defender_cursor==2 && !s.current.field.selected_defenders && !s.current.field.elapsed &&
                s.action->power==17 && s.ball_trajectory->vx==7 && s.ball_trajectory->vy==11,
                "Shot successful loop lost retained cursor/power/velocity or completion clears");
        s=state(side);const auto cell=s.current.field.ball_cell;
        const auto blocked=finish_general_flight_contact(s,comparison(s,0,2),0,c);
        require(blocked.route==GeneralPassContactRoute::blocked_ball && blocked.state.experience->totals[0]==64 &&
                blocked.state.current.clock.remaining==175 && !blocked.state.current.field.selected_defenders &&
                !blocked.state.area_defender_cursor && blocked.state.current.field.ball_x==100 &&
                blocked.state.current.field.ball_y==124 && blocked.state.current.field.ball_cell==cell &&
                (blocked.state.ball_trajectory->x&255u)==17 && (blocked.state.ball_trajectory->y&255u)==34,
                "Shot result2 lost double XP, two-tick clock, current defender snap or stale cell/fractions");
        no_energy(s,blocked.state);
        // Synthetic shared-body checks only: the current corner-shot original
        // matrix observes results0/2, not shot-specific result1/3 examples.
        const auto reduced=finish_general_flight_contact(s,comparison(s,0,1),0,c);
        require(reduced.state.action->power==15 && reduced.state.current.clock.remaining==176 &&
                reduced.state.experience->totals[0]==32,"Shared result1 arithmetic changed");
        const auto intercepted=finish_general_flight_contact(s,comparison(s,0,3),0,c);
        require(intercepted.route==GeneralPassContactRoute::intercepted &&
                intercepted.state.current.field.ball_owner==s.scheduling->selected_ids[0],
                "Shared result3 owner-transfer body changed");
    }
}
void added_time_and_guards() {
    const auto c=content();auto s=state(0);s.current.field.selected_defenders=1;
    s.scheduling->selected_ids[1]=0;s.current.clock.remaining=1;s.current.field.random_first=128;
    const auto pending=finish_general_flight_contact(s,comparison(s,0,0),0,c);
    require(pending.route==GeneralPassContactRoute::added_time && pending.state.experience->totals[0]==32 &&
            pending.state.current.clock.remaining==0 && pending.state.current.clock.extra_time==12 &&
            !pending.state.area_defender_cursor,"Shot added-time boundary lost its already-applied effects");
    const auto resumed=resume_general_flight_contact_after_clock(pending.state,0,c);
    require(resumed.route==GeneralPassContactRoute::loop_complete && resumed.state.experience->totals[0]==32 &&
            resumed.state.current.clock.extra_time==12,"Shot resume repeated XP or clock effects");
    rejects([&]{resume_general_flight_contact_after_clock(resumed.state,0,c);});
    const auto before=field_bytes(s);
    rejects([&]{finish_general_pass_contact(s,comparison(s,0,0),c);});
    rejects([&]{compare_general_flight_defender(s,s.scheduling->selected_ids[0],1,c);});
    rejects([&]{finish_general_flight_contact(s,comparison(s,0,0),1,c);});
    rejects([&]{finish_general_flight_contact(s,comparison(s,2,0),0,c);});
    rejects([&]{resume_general_flight_contact_after_clock(pending.state,1,c);});
    auto bad=c;bad.flight->defense_actions[0]=3;
    rejects([&]{compare_general_flight_defender(s,s.scheduling->selected_ids[0],0,bad);});
    bad=c;bad.flight.reset();rejects([&]{finish_general_flight_contact(s,comparison(s,0,0),0,bad);});
    auto pass=s;pass.action->action=1;rejects([&]{compare_general_flight_defender(pass,pass.scheduling->selected_ids[0],0,c);});
    require(field_bytes(s)==before,"Rejected general flight operation changed its input");
}
void old_pass_apis_match_all_results() {
    const auto c=content();
    for(unsigned side:{0u,11u})for(unsigned action:{1u,3u})for(unsigned code=0;code<4;++code) {
        const auto s=state(side,action);const auto prepared=comparison(s,2,code);
        const auto old=finish_general_pass_contact(s,prepared,c);
        const auto shared=finish_general_flight_contact(s,prepared,1,c);
        require(old.route==shared.route && old.clock==shared.clock && field_bytes(old.state)==field_bytes(shared.state) &&
                old.state.current.clock.remaining==shared.state.current.clock.remaining &&
                old.state.experience->totals==shared.state.experience->totals &&
                old.state.area_defender_cursor==shared.state.area_defender_cursor &&
                old.state.area_sequence_result==shared.state.area_sequence_result && old.state.action->power==shared.state.action->power,
                "Existing pass/one-two result0..3 behavior changed when sharing the numeric body");
        const auto a=compare_general_pass_defender(s,prepared.defender,1,c);
        const auto b=compare_general_flight_defender(s,prepared.defender,1,c);
        require(a.defense_action==b.defense_action && a.contact.result_code==b.contact.result_code &&
                a.contact.strength==b.contact.strength && a.preparation.stamina_cost==b.preparation.stamina_cost,
                "General flight pass comparison diverged from the original public API");
    }
}
}
int main() try {
    shot_finish_missing_red();shot_comparison_uses_slot_zero();shot_loops_and_terminals();
    added_time_and_guards();old_pass_apis_match_all_results();
    std::cout<<"General flight contact checks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
