#include "captain/classic_original_penalty_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
template<class F> void rejects(F operation) {
    bool rejected=false;try {operation();}catch(const std::invalid_argument&) {rejected=true;}
    require(rejected,"Malformed PK session was accepted");
}
std::string encode(const PhaseSessionState& state) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,state);return out.str();
}
PhaseSessionState decode(const std::string& raw) {
    std::istringstream in(raw,std::ios::binary);return load_phase_session(in);
}
PhaseSessionState entry_state() {
    PhaseSessionState s{};s.phase=FieldSessionPhase::penalty_shootout_pending;
    auto& f=s.current.field;f.side=11;f.ball_owner=17;f.ball_x=108;f.ball_y=120;
    f.ball_cell=field_cell_at(f.ball_x,f.ball_y);for(auto& p:f.roster)p={4,0,400};
    s.score=MatchScoreContext{2,2,4};s.experience=ExperienceState{};
    s.action=ActionContext{};s.recovery=RecoveryContext{};s.control=ControlContext{};
    s.scheduling=SchedulingContext{};s.original_penalty=ClassicOriginalPenaltyContext{};
    s.original_penalty->regulation_goals={2,2};s.original_penalty->order431.fill(19);
    return s;
}
std::size_t payload_offset(const std::string& raw) {
    require(raw.size()>16 && static_cast<unsigned char>(raw[10])==157,"PK context has no157 envelope");
    std::uint32_t length=0;for(unsigned i=0;i<4;++i)
        length|=std::uint32_t(static_cast<unsigned char>(raw[12+i]))<<(8u*i);
    const auto offset=std::size_t{16}+length;
    require(offset<raw.size(),"PK envelope has no context payload");return offset;
}
void optional_physical_history_roundtrips_without_inferred_zero() {
    for(unsigned flags=0;flags<16;++flags)for(const auto value:{std::uint8_t{0},std::uint8_t{255}}) {
        auto s=entry_state();auto& p=*s.original_penalty;
        p.order_known_mask=341;
        if(flags&1u)p.count430=value;
        if(flags&2u)p.cursor624=value;
        if(flags&4u)p.first_side619=value;
        if(flags&8u)p.retained_distance62b=value;
        const auto raw=encode(s);(void)payload_offset(raw);const auto restored=decode(raw);
        require(encode(restored)==raw && restored.original_penalty &&
            restored.original_penalty->count430==p.count430 &&
            restored.original_penalty->cursor624==p.cursor624 &&
            restored.original_penalty->first_side619==p.first_side619 &&
            restored.original_penalty->retained_distance62b==p.retained_distance62b &&
            restored.original_penalty->order_known_mask==341 &&
            restored.original_penalty->order431==p.order431,
            "PK optional zero/unknown/inactive history changed");
    }
}
void special_aliases_can_be_nested_under_pk_without_early_legacy_validation() {
    auto s=entry_state();s.keeper_menu_action=std::uint8_t{19};
    s.special_move_context=SpecialMoveSessionContext{};
    s.special_move_context->defense_effect445=std::uint8_t{0};
    s.special_move_context->move_cost43f=std::uint16_t{65535};
    const auto raw=encode(s);const auto restored=decode(raw);
    require(encode(restored)==raw && restored.keeper_menu_action==19 &&
        restored.special_move_context && restored.special_move_context->defense_effect445==0 &&
        restored.special_move_context->move_cost43f==65535,
        "PK nesting lost inactive raw choice or known-zero aliases");
    s.human_defense_choices=HumanDefenseChoices{};
    s.human_defense_choices->actions={4,3,255,255,0};
    const auto full=encode(s);const auto known=decode(full);
    require(encode(known)==full && known.human_defense_choices &&
        known.human_defense_choices->actions==s.human_defense_choices->actions,
        "PK special envelope lost known full inactive defender history");
}
void inactive_full_defender_history_survives_without_a_special_wrapper() {
    for(const bool keeper_choice:{false,true}) {
        auto s=entry_state();s.human_defense_choices=HumanDefenseChoices{};
        s.human_defense_choices->actions={4,3,255,255,0};
        if(keeper_choice)s.keeper_menu_action=std::uint8_t{19};
        const auto raw=encode(s);const auto restored=decode(raw);
        require(encode(restored)==raw && !restored.special_move_context &&
            restored.human_defense_choices && restored.human_defense_choices->actions==
            s.human_defense_choices->actions,"Bare PK envelope lost known inactive defender bytes");
    }
}
void truncated_oversized_nested_and_corrupt_envelopes_reject() {
    const auto raw=encode(entry_state());const auto offset=payload_offset(raw);
    for(std::size_t length=0;length<raw.size();++length)rejects([&]{(void)decode(raw.substr(0,length));});
    rejects([&]{(void)decode(raw+std::string(1,'x'));});
    for(unsigned i=0;i<4;++i) {
        auto corrupt=raw;for(unsigned n=0;n<4;++n)corrupt[12+n]=0;
        if(i==1)corrupt[14]=32;
        if(i==2)corrupt[15]=1;
        if(i==3)corrupt[12]=1;
        rejects([&]{(void)decode(corrupt);});
    }
    for(const auto pair:{std::pair<std::size_t,unsigned>{offset,255},
        {offset+1,128},{offset+3,128}}) {
        auto corrupt=raw;corrupt[pair.first]=static_cast<char>(pair.second);
        rejects([&]{(void)decode(corrupt);});
    }
    std::string nested="CMJSESSION";nested.push_back(static_cast<char>(157));
    nested.push_back(0);
    for(unsigned i=0;i<4;++i)nested.push_back(static_cast<char>(raw.size()>>(8u*i)));
    nested+=raw;nested+=raw.substr(offset);
    rejects([&]{(void)decode(nested);});
    for(const auto flag:{1,2,255}) {
        auto corrupt=raw;corrupt[11]=static_cast<char>(flag);
        rejects([&]{(void)decode(corrupt);});
    }
    for(const auto version:{155u,156u,152u,153u,154u}) {
        std::string mixed="CMJSESSION";mixed.push_back(static_cast<char>(version));
        if(version!=155u)mixed.push_back(0);
        for(unsigned i=0;i<4;++i)mixed.push_back(static_cast<char>(raw.size()>>(8u*i)));
        mixed+=raw;mixed.append(32,0);
        rejects([&]{(void)decode(mixed);});
    }
}
void invalid_write_is_atomic_and_absent_context_keeps_old_encoding() {
    auto s=entry_state();s.original_penalty.reset();const auto old=encode(s);
    require(static_cast<unsigned char>(old[10])==143 && encode(decode(old))==old,
        "Context-absent session changed legacy encoding");
    s=entry_state();s.original_penalty->stage=static_cast<ClassicOriginalPenaltyStage>(255);
    std::ostringstream output(std::ios::binary);output<<"unchanged";
    rejects([&]{write_phase_session(output,s);});require(output.str()=="unchanged","Invalid write emitted partial bytes");
    s=entry_state();s.special_move_context=SpecialMoveSessionContext{};
    rejects([&]{write_phase_session(output,s);});
    require(output.str()=="unchanged","Empty nested special context emitted unreadable bytes");
}
void match_envelope_preserves_pk_and_rejects_conflicting_outer_action() {
    MatchRuntimeState runtime{};runtime.session=entry_state();runtime.session.keeper_menu_action=std::uint8_t{19};
    runtime.retained_defense_action=std::uint8_t{19};runtime.ball_fraction=MatchBallFraction{17,211};
    const MatchContentIdentity identity{{31}};std::ostringstream saved(std::ios::binary);
    write_match_save(saved,runtime,identity);std::istringstream input(saved.str(),std::ios::binary);
    const auto restored=load_match_save(input,identity);std::ostringstream again(std::ios::binary);
    write_match_save(again,restored,identity);
    require(saved.str()==again.str() && restored.session.original_penalty && restored.ball_fraction &&
        restored.ball_fraction->x==17 && restored.ball_fraction->y==211,
        "Match save changed PK or low ball-position bytes");
    runtime.retained_defense_action=std::uint8_t{18};std::ostringstream bad(std::ios::binary);bad<<"unchanged";
    rejects([&]{write_match_save(bad,runtime,identity);});
    require(bad.str()=="unchanged","Conflicting PK outer alias emitted bytes");
    runtime.retained_defense_action=std::uint8_t{19};
    const auto base=runtime;
    for(unsigned kind=0;kind<10;++kind) {
        runtime=base;
        switch(kind) {
        case 0:runtime.target_chooser=MatchTargetChooser{0};break;
        case 1:runtime.pass_stage=MatchPassStage::awaiting_presentation;break;
        case 2:runtime.pass_target=MatchPassTarget{};break;
        case 3:runtime.pass_trajectory=BallTrajectoryContext{};break;
        case 4:runtime.pass_cell=std::uint8_t{0};break;
        case 5:runtime.defense_menu=MatchDefenseMenu{};break;
        case 6:runtime.flight_defenders.push_back(12);break;
        case 7:runtime.processed_flight_defenders.push_back(12);break;
        case 8:runtime.keeper_outlet_recipient=std::uint8_t{1};break;
        case 9:runtime.action5_projection=MatchAction5Projection{};break;
        }
        rejects([&]{write_match_save(bad,runtime,identity);});
        require(bad.str()=="unchanged","Foreign PK adapter emitted partial bytes");
    }
}
}
int main() {
    unsigned failed=0;const auto run=[&](const char* name,auto test) {
        try {test();std::cout<<"PASS "<<name<<'\n';}
        catch(const std::exception& error) {++failed;std::cerr<<name<<": "<<error.what()<<'\n';}
    };
    run("optional_history",optional_physical_history_roundtrips_without_inferred_zero);
    run("special_nesting",special_aliases_can_be_nested_under_pk_without_early_legacy_validation);
    run("bare_hdc",inactive_full_defender_history_survives_without_a_special_wrapper);
    run("corrupt_envelopes",truncated_oversized_nested_and_corrupt_envelopes_reject);
    run("atomic_legacy",invalid_write_is_atomic_and_absent_context_keeps_old_encoding);
    run("match_outer",match_envelope_preserves_pk_and_rejects_conflicting_outer_action);
    if(failed)return 1;std::cout<<"Original PK session IO: 6 groups passed\n";return 0;
}
