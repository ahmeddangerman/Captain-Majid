// ROM-free fixture reuse: decision()/outcome_content() are the existing valid
// public keeper-outcome inputs. The only CPP include is this test suite; its
// opponent_area_shot_session_tests.hpp dependency contains inline helpers.
#define main retained_keeper_outcome_fixture_main
#include "keeper_outcome_session_tests.cpp"
#undef main
#include "captain/capture_clearance.hpp"
#include "captain/clearance_handoff.hpp"
#include "captain/clearance_race.hpp"
#include "captain/ball_flight_session.hpp"
#include "captain/classic_field_pass_session.hpp"
#include "captain/approach_session.hpp"

namespace ball_retirement_tests {
using namespace captain;
void check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
std::string encode(const PhaseSessionState& s){std::ostringstream o(std::ios::binary);write_phase_session(o,s);return o.str();}
void lifecycle(PhaseSessionState& s) {
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
}
void codecs(const PhaseSessionState& s) {
    validate_phase_session(s);const auto before=encode(s);std::istringstream in(before,std::ios::binary);
    const auto loaded=load_phase_session(in);check(encode(loaded)==before &&
        loaded.physical_ball_distance62b==s.physical_ball_distance62b,"Session codec lost independent physical062B");
    MatchRuntimeState m{};m.session=s;m.mode=MatchTimingMode::original_backed;m.random_values_known=true;
    const auto low_x=s.ball_trajectory?static_cast<std::uint8_t>(s.ball_trajectory->x):std::uint8_t{17};
    const auto low_y=s.ball_trajectory?static_cast<std::uint8_t>(s.ball_trajectory->y):std::uint8_t{211};
    m.retained_defense_action=s.keeper_menu_action;m.ball_fraction=MatchBallFraction{low_x,low_y};
    const MatchContentIdentity identity{{29,83,157}};std::ostringstream saved(std::ios::binary);
    write_match_save(saved,m,identity);std::istringstream read(saved.str(),std::ios::binary);const auto n=load_match_save(read,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,n,identity);
    check(saved.str()==again.str() && n.session.physical_ball_distance62b==s.physical_ball_distance62b &&
        n.ball_fraction && n.ball_fraction->x==low_x && n.ball_fraction->y==low_y && encode(s)==before,
        "Full codec changed physical062B, LOW, identity or source state");
}
void keeper_logical_retirement_preserves_only_independently_known_current62b() {
    const auto content=::outcome_content();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto value:{std::optional<std::uint8_t>{},std::optional<std::uint8_t>{std::uint8_t{0}},
        std::optional<std::uint8_t>{std::uint8_t{77}}}) {
        auto s=::decision(side,3,0);lifecycle(s);
        s.action->menu_route=side?4:0;s.recovery->attack_subtype=128;
        s.physical_ball_distance62b=value;
        // Its old logical shot distance18 must not be promoted into known062B
        // or overwrite a separately known current77/0 during C633 retirement.
        check(s.shot_flight && s.shot_flight->distance==18,"Keeper fixture lost its real shot view");
        validate_phase_session(s);codecs(s);const auto before=encode(s);
        const auto result=resolve_session_keeper_outcome(s,*s.score,content);
        check(!result.state.shot_flight && result.state.physical_ball_distance62b==value &&
            result.state.special_move_context && result.state.special_move_context->retained_area_counter61a==255 &&
            result.state.current.clock.remaining==s.current.clock.remaining && encode(s)==before,
            "Keeper retirement inferred/replaced062B or lost independent61A/source ownership");
        codecs(result.state);
    }
}
PhaseSessionState capture_source(std::uint8_t side) {
    // The generic public capture_clearance_tests.cpp selected-animation source,
    // mirrored by role. No operation output phase or RAM is patched here.
    PhaseSessionState s{};s.phase=FieldSessionPhase::selected_defense_animation;
    s.experience=ExperienceState{};s.recovery=RecoveryContext{};s.control=ControlContext{};
    s.scheduling=SchedulingContext{};s.action=ActionContext{};s.score=MatchScoreContext{2,1,199};
    const auto defender=static_cast<std::uint8_t>((side^11u)+1u);
    s.shot_progress=ShotContactProgress{1,3,defender,0,0};s.recovery->opposing_player=defender;
    auto& f=s.current.field;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+2u);
    f.ball_x=95;f.ball_y=100;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
    f.selected_defenders=1;s.scheduling->selected_ids={defender,0,0,0,0};
    for(auto& p:f.roster)p={1,0,123};
    for(auto& m:f.motion)m={static_cast<std::uint16_t>(132u<<8),static_cast<std::uint16_t>(132u<<8),0,0};
    // This player already stands at the future declared data-fed destination;
    // the real race API, rather than a forced phase, establishes its winner.
    const auto winner=static_cast<std::uint8_t>((side^11u)+3u);
    f.motion[field_motion_index(winner)].x=static_cast<std::uint16_t>((128u<<8)|17u);
    f.motion[field_motion_index(winner)].y=static_cast<std::uint16_t>((120u<<8)|211u);
    s.current.clock.remaining=449;s.experience->totals[0]=7;
    // Phase32 has already retired the old logical flight. Its independently
    // known physical byte remains valid without fabricating a flight context.
    lifecycle(s);s.physical_ball_distance62b=std::uint8_t{77};
    validate_phase_session(s);return s;
}
void actual_E688_store_replaces_independently_known_history() {
    // This legacy generic capture owner admits a HOME predecessor. The two
    // area deflection suites cover both roles with their actual constructors.
    const auto side=std::uint8_t{0}; {
        const auto s=capture_source(side);codecs(s);const auto before=encode(s);
        CaptureClearanceContent content{};for(auto& xy:content.destinations)xy={128,120};
        content.distance_adjustment=9;
        // prepare_session_capture_clearance is the proved E688/E6C8 writer,
        // unlike simply attaching a distance to a planned pass adapter.
        const auto placed=prepare_session_capture_clearance(s,content);
        check(placed.state.clearance_flight && !placed.state.shot_flight &&
            placed.state.physical_ball_distance62b==placed.state.clearance_flight->distance_adjustment &&
            placed.state.physical_ball_distance62b==std::uint8_t{9} && encode(s)==before,
            "E688 did not supersede the independently known old canonical062B");
        codecs(placed.state);
        PlayerProfileMappings mappings{};FieldPhaseContent movement{};movement.profiles.speeds.resize(1);
        movement.geometry.direction_thresholds.fill(65535);const auto numeric=resolve_session_clearance_race(
            placed.state,mappings,movement,ClearanceRaceContent{});
        check(numeric.winner && numeric.state.phase==FieldSessionPhase::clearance_race_winner,
            "Independent clearance constructor did not reach a real race winner");
        codecs(numeric.state);const auto returned=continue_session_clearance(numeric.state);
        check(returned.phase==FieldSessionPhase::player_control && !returned.clearance_flight &&
            returned.physical_ball_distance62b==std::uint8_t{9},
            "Clearance retirement restored stale shot distance or lost the actual E688 byte");
        codecs(returned);
    }
}
PhaseSessionState received_pass(std::uint8_t side) {
    // Exact shape of classic_field_pass_session_tests.cpp::fixture at349:
    // already positioned receipt, no fabricated trajectory or pipeline step.
    PhaseSessionState s{};s.phase=FieldSessionPhase::ordinary_pass_recipient_positioned;lifecycle(s);
    s.action=ActionContext{};s.action->action=1;s.action->power=91;s.action->move_flags=7;
    s.recovery=RecoveryContext{};s.recovery->x_jitter_control=64;
    s.control=ControlContext{};s.control->controlled_player=3;s.scheduling=SchedulingContext{};
    s.experience=ExperienceState{};s.score=MatchScoreContext{2,1,199};s.current.clock.remaining=123;
    auto& f=s.current.field;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+7u);
    f.ball_x=132;f.ball_y=132;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
    for(auto& m:f.motion)m={static_cast<std::uint16_t>(132u<<8),static_cast<std::uint16_t>(132u<<8),0,0};
    s.area_ai_target=PhaseSessionState::AreaAiTarget{static_cast<std::uint8_t>(side+7u),101,0};
    s.shot_flight=ShotFlightContext{9,101,255,false};s.saved_ball_flight_flag=1;
    s.area_defender_cursor=4;s.area_sequence_result=3;
    s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((132u<<8)|17u),
        static_cast<std::uint16_t>((132u<<8)|211u),256,0,64,1};
    validate_phase_session(s);return s;
}
void received_pass_retirement_does_not_infer_physical_history_from_its_distance_name() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto value:{std::optional<std::uint8_t>{},std::optional<std::uint8_t>{std::uint8_t{0}},
        std::optional<std::uint8_t>{std::uint8_t{77}}}) {
        auto s=received_pass(side);s.physical_ball_distance62b=value;codecs(s);const auto before=encode(s);
        const auto out=continue_ordinary_pass_control(s,0);
        check(!out.shot_flight && !out.ball_trajectory && !out.area_ai_target &&
            out.phase==FieldSessionPhase::ordinary_pass_control_entry && out.physical_ball_distance62b==value &&
            out.current.clock.remaining==s.current.clock.remaining && encode(s)==before,
            "Received-pass retirement promoted distance9 or changed independently known current062B");
        codecs(out);
    }
}
void no_lifecycle_keeps_the_existing_wire_and_does_not_acquire_history() {
    const auto content=::outcome_content();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        const auto old=::decision(side,3,0);const auto input=encode(old);
        const auto baseline=resolve_session_keeper_outcome(old,*old.score,content).state;
        const auto bytes=encode(baseline);check(static_cast<unsigned char>(bytes[10])!=162 &&
            !baseline.physical_ball_distance62b,"Legacy keeper outcome opted into physical-history transport");
        std::istringstream read(bytes,std::ios::binary);check(encode(load_phase_session(read))==bytes,
            "Legacy context-absent writer/reader changed bytes");
        auto life=old;lifecycle(life);life.action->menu_route=side?4:0;life.recovery->attack_subtype=128;
        life.physical_ball_distance62b=std::uint8_t{77};(void)resolve_session_keeper_outcome(life,*life.score,content);
        check(encode(resolve_session_keeper_outcome(old,*old.score,content).state)==bytes && encode(old)==input,
            "Exercising the LIFE history branch changed legacy bytes or its source");
    }
}
void actual_shot_approach_establishes_current62b_before_flight_retirement() {
    for(const auto previous:{std::optional<std::uint8_t>{},
        std::optional<std::uint8_t>{std::uint8_t{77}}}) {
        auto s=capture_source(0);s.phase=FieldSessionPhase::shot_approach_ready;
        s.shot_progress->result_code=0;s.current.field.ball_x=120;s.current.field.ball_y=100;
        s.current.field.ball_cell=field_cell_at(120,100);s.current.field.random_first=101;
        s.physical_ball_distance62b=previous;validate_phase_session(s);codecs(s);const auto before=encode(s);
        ShotApproachContent c{};c.outer_distance.fill(2);c.inner_distance.fill(3);
        const auto out=prepare_session_shot_approach(s,c);
        // The independent established public approach fixture yields18 here.
        check(out.state.shot_flight && out.state.shot_flight->distance==18 &&
            out.state.physical_ball_distance62b==std::uint8_t{18} && encode(s)==before,
            "Actual shot-approach store did not establish/replace canonical062B");
        codecs(out.state);
    }
}
}
int main() {
    using namespace ball_retirement_tests;
    const std::pair<const char*,void(*)()> tests[]={
        {"keeper_retirement",keeper_logical_retirement_preserves_only_independently_known_current62b},
        {"clearance_writer_and_retirement",actual_E688_store_replaces_independently_known_history},
        {"pass_retirement",received_pass_retirement_does_not_infer_physical_history_from_its_distance_name},
        {"legacy_identity",no_lifecycle_keeps_the_existing_wire_and_does_not_acquire_history},
        {"shot_writer",actual_shot_approach_establishes_current62b_before_flight_retirement}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
