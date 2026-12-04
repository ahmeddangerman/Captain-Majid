#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/defender_selection.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F> void rejects(F operation) {
    bool rejected=false;try{operation();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Malformed lifecycle context was accepted");
}
std::string encode(const PhaseSessionState& state) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,state);return out.str();
}
PhaseSessionState decode(const std::string& raw) {
    std::istringstream input(raw,std::ios::binary);return load_phase_session(input);
}
PhaseSessionState fixture() {
    PhaseSessionState s{};s.phase=FieldSessionPhase::period_end;
    auto& f=s.current.field;f.side=0;f.ball_owner=1;f.ball_x=108;f.ball_y=120;
    f.ball_cell=field_cell_at(f.ball_x,f.ball_y);for(auto& p:f.roster)p={4,0,400};
    s.score=MatchScoreContext{2,2,4};s.experience=ExperienceState{};
    s.action=ActionContext{};s.recovery=RecoveryContext{};s.control=ControlContext{};
    s.scheduling=SchedulingContext{};return s;
}
void raw_period_opening_and_team_knownness_roundtrip() {
    for(unsigned flags=1;flags<8;++flags)for(const auto period:{0u,1u,2u,3u,4u,5u}) {
        auto s=fixture();s.lifecycle=ClassicMatchLifecycleContext{};auto& c=*s.lifecycle;
        if(flags&1u)c.period27=static_cast<std::uint8_t>(period);
        if(flags&2u)c.opening44f=std::uint8_t{11};
        if(flags&4u)c.opponent2b=std::uint8_t{3};
        if(period==4 && (flags&1u)){c.stage=ClassicMatchLifecycleStage::penalties;s.phase=FieldSessionPhase::penalty_shootout_pending;}
        if(period==5 && (flags&1u)){
            c.stage=ClassicMatchLifecycleStage::ending;s.phase=FieldSessionPhase::match_result_pending;
            // Ending is an applied result owner, not merely a raw27 value.
            // The other knownness combinations remain ordinary period fixtures.
            s.score->right_goals=1;s.experience->campaign=2;s.experience->opponent_stage=32;
            s.campaign=ClassicCampaignSessionContext{};ClassicCompletedMatchRecord result{};
            result.stage=ClassicCompletedMatchStage::ending;result.finished_stage26=32;
            result.finished_period27=1;result.goals={2,1};result.awarded_base=std::uint16_t{17};
            s.campaign->last_result=result;
        }
        const auto raw=encode(s);require(static_cast<unsigned char>(raw[10])==(s.campaign?159:158),"Lifecycle metadata lost its owning envelope");
        const auto restored=decode(raw);
        require(restored.lifecycle && encode(restored)==raw && restored.lifecycle->period27==c.period27 &&
            restored.lifecycle->opening44f==c.opening44f && restored.lifecycle->opponent2b==c.opponent2b &&
            restored.score->kickoff==4 && restored.current.field.side==0 &&
            restored.campaign.has_value()==s.campaign.has_value(),
            "Lifecycle metadata was lost, defaulted or confused with restart/possession");
    }
}
PhaseSessionState nested() {
    auto s=fixture();s.phase=FieldSessionPhase::penalty_shootout_pending;
    s.original_penalty=ClassicOriginalPenaltyContext{};s.original_penalty->regulation_goals={2,2};
    s.original_penalty->order431.fill(19);s.original_penalty->order_known_mask=341;
    s.keeper_menu_action=std::uint8_t{19};s.human_defense_choices=HumanDefenseChoices{};
    s.human_defense_choices->actions={4,3,255,255,0};
    s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->story_stage2b=std::uint8_t{3};
    s.special_move_context->defense_effect445=std::uint8_t{0};
    s.lifecycle=ClassicMatchLifecycleContext{};auto& c=*s.lifecycle;
    c.stage=ClassicMatchLifecycleStage::penalties;c.period27=std::uint8_t{4};
    c.opening44f=std::uint8_t{11};c.opponent2b=std::uint8_t{3};
    c.dispatch=ClassicPeriodDispatchContext{3,0,3,11,{2,2}};return s;
}
void bound_decision_survives_all_nested_readers_and_match_save() {
    const auto s=nested();const auto raw=encode(s);const auto restored=decode(raw);
    require(encode(restored)==raw && restored.lifecycle && restored.lifecycle->dispatch &&
        restored.lifecycle->dispatch->finished_period27==3 && restored.original_penalty &&
        restored.human_defense_choices && restored.human_defense_choices->actions[1]==3 &&
        restored.special_move_context->defense_effect445==0,"158/157/156/145 nesting lost a saved owner");
    MatchRuntimeState state{};state.session=restored;state.retained_defense_action=std::uint8_t{19};
    state.ball_fraction=MatchBallFraction{17,211};const MatchContentIdentity identity{{31}};
    std::ostringstream out(std::ios::binary);write_match_save(out,state,identity);
    std::istringstream input(out.str(),std::ios::binary);const auto match=load_match_save(input,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,match,identity);
    require(out.str()==again.str() && match.session.lifecycle && match.ball_fraction->x==17,
        "Match save lost lifecycle or unrelated fractional state");
}
void corrupt_or_conflicting_context_rejects_atomically() {
    const auto s=nested();const auto raw=encode(s);
    for(std::size_t length=0;length<raw.size();++length)rejects([&]{(void)decode(raw.substr(0,length));});
    rejects([&]{(void)decode(raw+"x");});
    for(unsigned kind=0;kind<5;++kind) {
        auto bad=s;
        if(kind==0)bad.lifecycle->period27=std::uint8_t{255};
        if(kind==1)bad.lifecycle->opening44f=std::uint8_t{1};
        if(kind==2)bad.lifecycle->opponent2b=std::uint8_t{4};
        if(kind==3)bad.lifecycle->dispatch->goals[0]=3;
        if(kind==4)bad.lifecycle->dispatch->finished_period27=1;
        std::ostringstream out(std::ios::binary);out<<"unchanged";
        rejects([&]{write_phase_session(out,bad);});require(out.str()=="unchanged","Invalid lifecycle write emitted bytes");
    }
    auto empty=fixture();empty.lifecycle=ClassicMatchLifecycleContext{};
    rejects([&]{(void)encode(empty);});
    auto legacy=s;legacy.lifecycle.reset();const auto old=encode(legacy);
    require(static_cast<unsigned char>(old[10])==157 && encode(decode(old))==old,
        "Context-absent PK encoding changed");
}
void consumed_opponent_remains_bound_when_current_projection_is_absent() {
    auto bad=nested();bad.lifecycle->opponent2b.reset();
    bad.special_move_context->story_stage2b=std::uint8_t{4};
    std::ostringstream out(std::ios::binary);out<<"unchanged";
    rejects([&]{write_phase_session(out,bad);});
    require(out.str()=="unchanged","Conflicting consumed opponent emitted bytes");
}
void lifecycle_roles_cannot_move_to_unrelated_field_phases() {
    auto bad=nested();bad.lifecycle->stage=ClassicMatchLifecycleStage::timed_match;
    bad.lifecycle->period27=std::uint8_t{3};bad.lifecycle->dispatch.reset();
    rejects([&]{(void)encode(bad);});
    bad=fixture();bad.lifecycle=ClassicMatchLifecycleContext{};
    bad.lifecycle->stage=ClassicMatchLifecycleStage::ending;bad.lifecycle->period27=std::uint8_t{5};
    rejects([&]{(void)encode(bad);});
    bad.phase=FieldSessionPhase::match_result_pending;
    // Correct phase/raw27 alone still cannot fabricate a committed ending.
    rejects([&]{(void)encode(bad);});
}
void result_role_cannot_consume_an_unfinished_period_decision() {
    for(const std::uint8_t period:std::array<std::uint8_t,2>{1,3}) {
        auto bad=fixture();bad.phase=FieldSessionPhase::match_result_pending;
        bad.lifecycle=ClassicMatchLifecycleContext{};auto& c=*bad.lifecycle;
        c.stage=ClassicMatchLifecycleStage::result_pending;c.period27=period;
        c.opening44f=std::uint8_t{0};c.opponent2b=std::uint8_t{3};
        c.dispatch=ClassicPeriodDispatchContext{period,0,3,0,{2,2}};
        std::ostringstream out(std::ios::binary);out<<"unchanged";
        rejects([&]{write_phase_session(out,bad);});
        require(out.str()=="unchanged","Unfinished decision emitted a terminal lifecycle envelope");
    }
}
void prefix_bounds_flags_and_mixed_nesting_reject() {
    const auto raw=encode(nested());
    for(const auto value:{0u,4097u,0xffffffffu}) {
        auto bad=raw;for(unsigned n=0;n<4;++n)bad[11+n]=static_cast<char>(value>>(8u*n));
        rejects([&]{(void)decode(bad);});
    }
    for(const auto pair:{std::pair<std::size_t,unsigned>{15,255},{16,0},{16,128},{17,255}}) {
        auto bad=raw;bad[pair.first]=static_cast<char>(pair.second);rejects([&]{(void)decode(bad);});
    }
    std::uint32_t length=0;for(unsigned n=0;n<4;++n)
        length|=std::uint32_t(static_cast<unsigned char>(raw[11+n]))<<(8u*n);
    std::string duplicate=raw.substr(0,15u+length);
    for(unsigned n=0;n<4;++n)duplicate.push_back(static_cast<char>(raw.size()>>(8u*n)));
    duplicate+=raw;rejects([&]{(void)decode(duplicate);});
    for(const auto version:{155u,156u,157u}) {
        std::string mixed="CMJSESSION";mixed.push_back(static_cast<char>(version));
        if(version!=155u)mixed.push_back(0);
        for(unsigned n=0;n<4;++n)mixed.push_back(static_cast<char>(raw.size()>>(8u*n)));
        mixed+=raw;mixed.append(32,0);rejects([&]{(void)decode(mixed);});
    }
}
}
int main() {
    unsigned failed=0;const auto run=[&](const char* name,auto test) {
        try{test();std::cout<<"PASS "<<name<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<name<<": "<<e.what()<<'\n';}
    };
    run("knownness",raw_period_opening_and_team_knownness_roundtrip);
    run("nested_decision",bound_decision_survives_all_nested_readers_and_match_save);
    run("corrupt_atomic",corrupt_or_conflicting_context_rejects_atomically);
    run("consumed_opponent",consumed_opponent_remains_bound_when_current_projection_is_absent);
    run("role_phase",lifecycle_roles_cannot_move_to_unrelated_field_phases);
    run("terminal_source",result_role_cannot_consume_an_unfinished_period_decision);
    run("prefix_bounds",prefix_bounds_flags_and_mixed_nesting_reject);
    return failed?1:0;
}
