#include "captain/keeper_outcome_session.hpp"
#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <array>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
template<class F>void rejects(F call) {
    bool rejected=false;try{call();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Invalid or replayed direct DDFD input was accepted");
}
const MatchContentIdentity identity=match_content_identity("synthetic-direct-result3-outlet",{},{});
std::string phase_bytes(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
std::string match_bytes(const MatchRuntimeState& m) {
    std::ostringstream out(std::ios::binary);write_match_save(out,m,identity);return out.str();
}
MatchRuntimeState codecs(const MatchRuntimeState& source) {
    const auto original=match_bytes(source),raw=phase_bytes(source.session);
    std::istringstream p(raw,std::ios::binary);auto m=source;m.session=load_phase_session(p);
    require(phase_bytes(m.session)==raw,"Direct outlet CMJSESSION reload changed known history");
    std::istringstream input(match_bytes(m),std::ios::binary);const auto loaded=load_match_save(input,identity);
    require(match_bytes(loaded)==original && match_bytes(source)==original,
        "Direct outlet CMJMATCH reload repaired owners or changed its immutable source");
    return loaded;
}
MatchRuntimeState source(std::uint8_t receiving_side,std::uint8_t old_attack,std::uint8_t keeper_action,
    MatchTimingMode mode,std::uint8_t random=4,std::uint8_t distance=77) {
    // Declared lower C633/result3 owner, independently of a flight or menu.
    // Private authority: direct-catch-outlet-original-v181 and B result planv1.
    // 8E6E has already transferred441/5FB to the former opposingGK;600 and
    // 601[0] are now SAME-side retained history. No result/XP call is repeated.
    MatchRuntimeState m{};auto& s=m.session;s.phase=FieldSessionPhase::keeper_possession;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{old_attack,3,197,255,93,29,3,223};
    s.recovery=RecoveryContext{receiving_side,128,77,2,0,6};
    s.control=ControlContext{31,64,3,88,123,7,73};
    s.scheduling=SchedulingContext{4,1,0,{receiving_side,2,77,250,99}};
    s.experience=ExperienceState{};s.experience->totals[0]=1234;s.experience->totals[10]=0xa12b;
    s.score=MatchScoreContext{2,1,73};s.keeper_menu_action=keeper_action;
    s.area_defender_cursor=2;s.area_sequence_result=3;s.saved_ball_flight_flag=1;
    s.special_move_context=SpecialMoveSessionContext{};auto& c=*s.special_move_context;
    c.story_stage2b=std::uint8_t{3};c.flags448=std::uint8_t{0};c.cursor622=std::uint8_t{17};
    c.prepared_strength32=std::uint16_t{32};c.move_cost43f=std::uint16_t{73};
    c.defense_effect445=std::uint8_t{152};c.defense_subtype43e=std::uint8_t{128};
    c.retained_area_counter61a=std::uint8_t{255};s.physical_ball_distance62b=distance;
    // Archived comparison retains physical619=9 despite live61C=223. A
    // subsequent numeric setter must not reinterpret this as a power debit.
    s.area_contact=AreaContactContext{2,keeper_action,128,152,32,73,36,9,244,3,false};
    s.human_defense_choices=HumanDefenseChoices{};
    s.human_defense_choices->actions={keeper_action,3,255,244,6};
    s.human_defense_choices->subtypes={0,128,127,0,83};
    s.area_defense=KeeperAreaDefenseContext{};s.area_defense->blink=7;s.area_defense->pressed=128;
    for(unsigned i=0;i<4;++i) {
        s.area_defense->actions[i]=s.human_defense_choices->actions[i];
        s.area_defense->subtypes[i]=s.human_defense_choices->subtypes[i];
    }
    auto& f=s.current.field;f.side=receiving_side;f.ball_owner=receiving_side;
    f.ball_x=receiving_side?204:52;f.ball_y=127;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
    f.selected_defenders=1;f.elapsed=1;f.random_first=random;f.random_second=143;
    for(auto& player:f.roster)player={2,2,400};
    for(auto& motion:f.motion){motion.x=100u<<8;motion.y=120u<<8;}
    f.keepers[0].penalty_duration=68;f.keepers[1].penalty_duration=188;
    f.keepers[0].timer=100;f.keepers[1].timer=91;
    f.keepers[0].penalty=12;f.keepers[1].penalty=14;
    f.keepers[0].stun=receiving_side?9:7;f.keepers[1].stun=receiving_side?7:9;
    s.current.clock={149,2,0,0,0};
    m.retained_defense_action=keeper_action;m.ball_fraction=MatchBallFraction{17,211};
    m.mode=mode;m.demo_rng=mode==MatchTimingMode::provisional_demo?37u:0u;
    m.random_values_known=mode==MatchTimingMode::original_backed;
    project_field_random_memory(f,m.random_memory);
    validate_phase_session(s);validate_match_runtime(m);return codecs(m);
}
void assert_outlet(const PhaseSessionState& out,const PhaseSessionState& old,std::uint8_t receiver) {
    const auto side=old.current.field.side;const auto index=side?1u:0u;
    require(out.phase==FieldSessionPhase::keeper_outlet_pending && out.boundary_restart &&
        out.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet &&
        out.boundary_restart->recipient5fc==receiver && out.current.field.side==side &&
        out.current.field.ball_owner==side && out.current.field.ball_x==(side?188:68) &&
        out.current.field.ball_y==117 && out.current.field.ball_cell==(side?208:28) &&
        out.current.field.keepers[index].stun==0 && out.action->action==1 && !out.action->auxiliary &&
        !out.recovery->attack_subtype && out.recovery->ball_variant==static_cast<std::uint8_t>((old.current.field.random_first&1u)+1u),
        "DDFD did not own its actual recipient/GK XY/cell/stun/action/variant stores before58");
    auto expected=old;expected.phase=FieldSessionPhase::keeper_outlet_pending;
    expected.current.field.ball_owner=side;expected.current.field.ball_x=side?188:68;
    expected.current.field.ball_y=117;expected.current.field.ball_cell=side?208:28;
    expected.current.field.keepers[index].stun=0;expected.action->action=1;expected.action->auxiliary=0;
    expected.recovery->attack_subtype=0;
    expected.recovery->ball_variant=static_cast<std::uint8_t>((old.current.field.random_first&1u)+1u);
    expected.boundary_restart=BoundaryRestartContext{};expected.boundary_restart->caller=BoundaryRestartCaller::keeper_outlet;
    expected.boundary_restart->recipient5fc=receiver;
    require(phase_bytes(out)==phase_bytes(expected),
        "DDFD changed619/62B/32/cost/043D/E/HDC/raw601/616/612/61A/P/XP/time beyond its actual writes");
    require(out.special_move_context->retained_area_counter61a==255 && out.area_contact->loss==9 &&
        out.action->power==223 && out.physical_ball_distance62b==old.physical_ball_distance62b &&
        !out.shot_flight && !out.ball_trajectory && !out.keeper_area && !out.keeper_decision,
        "Pending58 invented a flight/decision, prematurely stored61A26, or applied619 as power loss");
}
void direct_catch_lower_constructors_preserve_archived_comparison_without_fake_flight() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto attack:{std::uint8_t{0},std::uint8_t{2}})
    for(const auto choice:{std::uint8_t{5},std::uint8_t{6}}) {
        const auto m=source(side,attack,choice,MatchTimingMode::original_backed);
        require(m.session.phase==FieldSessionPhase::keeper_possession && m.session.current.field.ball_owner==side &&
            m.session.scheduling->selected_ids[0]==side && m.session.recovery->opposing_player==side &&
            m.session.area_contact->result==3 && m.session.area_contact->loss==9 &&
            m.session.current.field.keepers[side?1u:0u].stun==7,
            "Declared direct57 is not the actual side-transferred result3 history");
    }
}
void pure_ddfd_uses_current_keeper_y_once_and_preserves_unwritten_history() {
    constexpr std::array<std::uint8_t,8> receiver_offsets{5,6,7,8,9,10,5,6};
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto attack:{std::uint8_t{0},std::uint8_t{2}})
    for(const auto choice:{std::uint8_t{5},std::uint8_t{6}})
    for(const auto distance:{std::uint8_t{0},std::uint8_t{77}})
    for(std::uint8_t roll=0;roll<8;++roll) {
        const auto m=source(side,attack,choice,MatchTimingMode::original_backed,roll,distance);
        const auto before=phase_bytes(m.session);
        const auto result=prepare_session_keeper_outlet(m.session,std::uint8_t{117});
        const auto receiver=static_cast<std::uint8_t>(side+receiver_offsets[roll]);
        require(result.recipient==receiver,"DDFD receiver folded E2&7 incorrectly");
        assert_outlet(result.state,m.session,receiver);auto next=m;next.session=result.state;(void)codecs(next);
        require(phase_bytes(m.session)==before,"Pure DDFD mutated its validated source");
        rejects([&]{(void)prepare_session_keeper_outlet(result.state,std::uint8_t{117});});
    }
}
void pure_missing_y_and_invalid_owners_are_atomic_without_formation_defaults() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        const auto m=source(side,2,6,MatchTimingMode::original_backed);
        const auto before=phase_bytes(m.session);rejects([&]{(void)prepare_session_keeper_outlet(m.session);});
        require(phase_bytes(m.session)==before,"Missing currentY changed the direct catch");
        for(unsigned which=0;which<3;++which) {
            auto bad=m.session;
            if(which==0)bad.current.field.ball_owner=static_cast<std::uint8_t>(side+1u);
            if(which==1)bad.scheduling->selected_ids[0]=static_cast<std::uint8_t>(side^11u);
            if(which==2)bad.keeper_decision=KeeperDecisionContext{};
            rejects([&]{(void)prepare_session_keeper_outlet(bad,std::uint8_t{117});});
            std::ostringstream output(std::ios::binary);output<<"unchanged";
            rejects([&]{write_phase_session(output,bad);});
            require(output.str()=="unchanged","Invalid direct owner wrote a partial session");
        }
    }
}
void runtime_rejects(const MatchRuntimeState& m,const MatchInput& input,const MatchContent& c) {
    const auto before=match_bytes(m);const auto out=step_match(m,input,c);
    require(out.unsupported && out.events.empty() && match_bytes(out.state)==before && match_bytes(m)==before,
        "Missing/invalid/replayed direct outlet runtime input changed state or emitted58");
    (void)codecs(out.state);
}
MatchContent observed_y(std::uint8_t side) {
    MatchContent c{};c.boundary_restart_observation=BoundaryRestartObservation{};
    if(side)c.boundary_restart_observation->away_keeper_y=std::uint8_t{117};
    else c.boundary_restart_observation->home_keeper_y=std::uint8_t{117};
    return c;
}
void public_runtime_is_neutral_numeric_then_one_pending58_without_new_samples() {
    for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto attack:{std::uint8_t{0},std::uint8_t{2}})
    for(const auto choice:{std::uint8_t{5},std::uint8_t{6}}) {
        auto m=std::make_unique<MatchRuntimeState>(source(side,attack,choice,mode));
        const auto before=match_bytes(*m);
        const auto input=client_input(*m,255,255,true);
        require(input.kind==MatchInputKind::tick && !input.held && !input.pressed && input.sequence==m->last_sequence+1,
            "Direct57 client did not clear buttons for its neutral DDFD operation");
        auto c=std::make_unique<MatchContent>(observed_y(side));
        auto out=std::make_unique<MatchStepResult>(step_match(*m,input,*c));
        require(!out->unsupported,out->diagnostic.c_str());
        assert_outlet(out->state.session,m->session,static_cast<std::uint8_t>(side+9u));
        require(out->events.size()==1 && out->events[0].presentation.kind==ControlPresentationKind::script &&
            out->events[0].presentation.id==58 && out->state.last_sequence==input.sequence &&
            out->state.retained_defense_action==m->retained_defense_action && out->state.ball_fraction &&
            out->state.ball_fraction->x==17 && out->state.ball_fraction->y==211 &&
            out->state.demo_rng==m->demo_rng && out->state.random_values_known==m->random_values_known &&
            out->state.random_index==m->random_index && out->state.mode==m->mode && match_bytes(*m)==before,
            "Numeric outlet repeated presentation/RNG, dropped authoritative outer043D/LOW, or mutated source");
        auto memory=m->random_memory;project_field_random_memory(out->state.session.current.field,memory);
        require(out->state.random_memory.bytes==memory.bytes && out->state.random_memory.known==memory.known,
            "DDFD invented a random frame instead of projecting its actual field writes");
        auto pending=std::make_unique<MatchRuntimeState>(codecs(out->state));
        out.reset();
        const auto ack=client_input(*pending,255,255,true);
        require(ack.kind==MatchInputKind::presentation_complete && !ack.held && !ack.pressed,
            "Pending592 did not expose its distinct actual58 ACK boundary");
        runtime_rejects(*pending,input,*c);
        pending.reset();
        *c=MatchContent{};
        runtime_rejects(*m,input,*c);
        *c=observed_y(static_cast<std::uint8_t>(side^11u));runtime_rejects(*m,input,*c);
        *c=observed_y(side);
        for(unsigned which=0;which<5;++which) {
            auto bad=input;if(which==0)bad.sequence=m->last_sequence;
            if(which==1)bad.kind=MatchInputKind::presentation_complete;
            if(which==2)bad.held=1;if(which==3)bad.pressed=128;
            if(which==4)bad.action=MatchAction::shot;
            runtime_rejects(*m,bad,*c);
        }
        c->boundary_restart_observation->presentation=BoundaryRestartPresentation{};
        c->boundary_restart_observation->presentation->effect_random_first=std::uint8_t{128};
        runtime_rejects(*m,input,*c);
    }
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]{
        {"direct57_preconditions",direct_catch_lower_constructors_preserve_archived_comparison_without_fake_flight},
        {"pure_ddfd",pure_ddfd_uses_current_keeper_y_once_and_preserves_unwritten_history},
        {"ddfd_atomic",pure_missing_y_and_invalid_owners_are_atomic_without_formation_defaults},
        {"runtime_ddfd",public_runtime_is_neutral_numeric_then_one_pending58_without_new_samples}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
