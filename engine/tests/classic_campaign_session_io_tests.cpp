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
using ResultStage=ClassicCompletedMatchStage;
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
template<class F>void rejects(F run) {
    bool failed=false;try{run();}catch(const std::invalid_argument&){failed=true;}
    require(failed,"Malformed campaign context was accepted");
}
std::string encode(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
PhaseSessionState decode(const std::string& raw) {
    std::istringstream in(raw,std::ios::binary);return load_phase_session(in);
}
PhaseSessionState fixture() {
    PhaseSessionState s{};s.phase=FieldSessionPhase::period_end;
    auto& f=s.current.field;f.side=0;f.ball_owner=1;f.ball_x=108;f.ball_y=120;
    f.ball_cell=field_cell_at(f.ball_x,f.ball_y);for(auto& p:f.roster)p={4,0,400};
    s.score=MatchScoreContext{3,1,199};s.experience=ExperienceState{};
    s.action=ActionContext{};s.recovery=RecoveryContext{};s.control=ControlContext{};
    s.scheduling=SchedulingContext{};validate_phase_session(s);return s;
}
PhaseSessionState pending() {
    auto s=fixture();s.phase=FieldSessionPhase::match_result_pending;
    s.lifecycle=ClassicMatchLifecycleContext{};auto& life=*s.lifecycle;
    life.stage=ClassicMatchLifecycleStage::result_pending;life.period27=std::uint8_t{1};
    life.opening44f=std::uint8_t{0};life.opponent2b=std::uint8_t{3};
    life.dispatch=ClassicPeriodDispatchContext{1,0,3,0,{3,1}};
    s.campaign=ClassicCampaignSessionContext{};s.campaign->last_result=ClassicCompletedMatchRecord{};
    auto& result=*s.campaign->last_result;result.goals={3,1};return s;
}
void sparse_knownness_and_reserve_words_roundtrip() {
    for(unsigned flags=1;flags<4;++flags)for(const std::uint8_t flag:std::array<std::uint8_t,2>{0,255}) {
        auto s=fixture();s.campaign=ClassicCampaignSessionContext{};auto& c=*s.campaign;
        if(flags&1u)c.misugi44d=flag;
        if(flags&2u) {
            c.reserves=std::array<FieldPlayerState,10>{};
            for(unsigned i=0;i<10;++i)c.reserves->at(i)={static_cast<std::uint8_t>(i*25),
                static_cast<std::uint8_t>(255-i),static_cast<std::uint16_t>(0xffffu-i*257u)};
        }
        const auto raw=encode(s);require(static_cast<unsigned char>(raw.at(10))==159,"Campaign owner has no159 envelope");
        const auto read=decode(raw);require(read.campaign && encode(read)==raw && read.campaign->misugi44d==c.misugi44d &&
            bool(read.campaign->reserves)==bool(c.reserves),"Reserve or known-zero44D provenance was lost");
        if(c.reserves)for(unsigned i=0;i<10;++i)require(read.campaign->reserves->at(i).type==c.reserves->at(i).type &&
            read.campaign->reserves->at(i).level==c.reserves->at(i).level &&
            read.campaign->reserves->at(i).stamina==c.reserves->at(i).stamina,"Inactive reserve record was normalized");
    }
}
void summary_and_historical_next_fixture_roundtrip_through_both_codecs() {
    auto s=pending();s.campaign->misugi44d=std::uint8_t{0};const auto raw=encode(s);
    const auto restored=decode(raw);require(restored.campaign && restored.campaign->last_result &&
        restored.campaign->last_result->goals==std::array<std::uint8_t,2>{3,1} && encode(restored)==raw,
        "Pending summary was dropped by159/158 nesting");
    s=fixture();s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opponent2b=std::uint8_t{4};s.experience->opponent_stage=1;s.score=MatchScoreContext{0,0,0};
    s.campaign=restored.campaign;auto& last=*s.campaign->last_result;last.stage=ResultStage::continued;
    last.resumed_stage26=std::uint8_t{1};last.awarded_base=std::uint16_t{200};last.changed_types={4,4,32};
    MatchRuntimeState match{};match.session=s;match.random_memory.known[0xe4]=true;match.random_memory.bytes[0xe4]=1;
    const MatchContentIdentity identity{{31}};std::ostringstream out(std::ios::binary);write_match_save(out,match,identity);
    std::istringstream in(out.str(),std::ios::binary);const auto read=load_match_save(in,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,read,identity);
    require(out.str()==again.str() && read.session.campaign && read.session.campaign->last_result &&
        read.session.campaign->last_result->goals==std::array<std::uint8_t,2>{3,1} && read.session.score->left_goals==0 &&
        read.session.campaign->last_result->changed_types==std::vector<std::uint8_t>{4,4,32},
        "Completed historical summary was confused with current goals or unique player types");
}
void original_penalty_summary_keeps_raw_facts_without_invented_taken_counts() {
    auto s=pending();s.score=MatchScoreContext{5,2,4};s.lifecycle->period27=std::uint8_t{4};
    s.lifecycle->dispatch=ClassicPeriodDispatchContext{3,0,3,0,{2,2}};
    s.original_penalty=ClassicOriginalPenaltyContext{};auto& pk=*s.original_penalty;
    pk.stage=ClassicOriginalPenaltyStage::complete;pk.regulation_goals={2,2};pk.goals610={3,0};
    pk.order431={1,2,3,4,5,6,7,8,9,10};pk.order_known_mask=1023;
    pk.count430=std::uint8_t{0};pk.cursor624=std::uint8_t{0};pk.first_side619=std::uint8_t{0};
    s.area_defender_cursor=6;s.area_sequence_result=1;s.control->last_carrier_cell=2;s.current.field.side=11;s.current.field.ball_owner=19;
    s.action->menu_route=5;s.action->action=7;s.keeper_menu_action=std::uint8_t{7};
    s.special_move_context=SpecialMoveSessionContext{};auto& special=*s.special_move_context;
    special.defense_effect445=std::uint8_t{0};special.defense_subtype43e=std::uint8_t{0};
    special.move_cost43f=std::uint16_t{40};special.prepared_strength32=std::uint16_t{192};
    auto& summary=*s.campaign->last_result;summary.finished_period27=4;summary.goals={5,2};
    summary.penalties=ClassicOriginalPenaltySummary{{2,2},{3,0},6,2,0};
    validate_phase_session(s);
    const auto raw=encode(s);const auto read=decode(raw);
    require(read.original_penalty && read.campaign && read.campaign->last_result && read.campaign->last_result->penalties &&
        read.campaign->last_result->penalties->counter616==6 && read.campaign->last_result->penalties->pair617==2 &&
        read.campaign->last_result->penalties->first_side619==0 && encode(read)==raw,
        "159/158/157 nested save lost actual original PK facts");
}
void contradictory_pending_summary_rejects_before_writing() {
    const auto good=pending();(void)encode(good);
    for(unsigned n=0;n<8;++n) {
        auto bad=good;auto& result=*bad.campaign->last_result;
        if(n==0)result.goals[0]=4;
        if(n==1)result.finished_stage26=1;
        if(n==2)result.finished_period27=3;
        if(n==3)result.route=ClassicResultRoute::loss_scene;
        if(n==4)result.resumed_stage26=std::uint8_t{1};
        if(n==5)result.awarded_base=std::uint16_t{0};
        if(n==6)result.changed_types={4};
        if(n==7)bad.phase=FieldSessionPhase::period_end;
        std::ostringstream out(std::ios::binary);out<<"unchanged";
        rejects([&]{write_phase_session(out,bad);});require(out.str()=="unchanged","Rejected summary emitted partial bytes");
    }
    auto empty=fixture();empty.campaign=ClassicCampaignSessionContext{};rejects([&]{(void)encode(empty);});
}
void malformed_prefix_lengths_flags_and_nested_contexts_reject() {
    const auto raw=encode(pending());require(static_cast<unsigned char>(raw[10])==159,"No valid159 envelope for malformed tests");
    for(std::size_t n=0;n<raw.size();++n)rejects([&]{(void)decode(raw.substr(0,n));});
    rejects([&]{(void)decode(raw+"x");});
    for(const auto size:{0u,4097u,0xffffffffu}) {
        auto bad=raw;for(unsigned n=0;n<4;++n)bad[11+n]=static_cast<char>(size>>(8*n));
        rejects([&]{(void)decode(bad);});
    }
    for(const auto flag:{0,128,255}) {
        auto bad=raw;bad[15]=static_cast<char>(flag);rejects([&]{(void)decode(bad);});
    }
    std::uint32_t length=0;for(unsigned n=0;n<4;++n)length|=std::uint32_t(static_cast<unsigned char>(raw[11+n]))<<(8*n);
    auto nested=raw.substr(0,15+length);for(unsigned n=0;n<4;++n)nested.push_back(static_cast<char>(raw.size()>>(8*n)));
    nested+=raw;rejects([&]{(void)decode(nested);});
}
void context_absence_keeps_older_writer_bytes() {
    const auto s=fixture();const auto old=encode(s);require(encode(decode(old))==old,"Legacy context-absent writer changed");
    auto new_state=s;new_state.campaign=ClassicCampaignSessionContext{};new_state.campaign->misugi44d=std::uint8_t{0};
    const auto raw=encode(new_state);const auto restored=decode(raw);require(bool(restored.campaign),"New sparse context was lost");
    auto retired=restored;retired.campaign.reset();require(encode(retired)==old,"Retiring campaign envelope changed old payload");
}
void original_draw_can_enter_its_consumed_loss_scene() {
    auto s=pending();s.score=MatchScoreContext{2,2,199};s.experience->opponent_stage=22;
    s.lifecycle->opponent2b=std::uint8_t{25};
    s.lifecycle->dispatch=ClassicPeriodDispatchContext{1,22,25,0,{2,2}};
    auto& record=*s.campaign->last_result;record.finished_stage26=22;
    record.route=ClassicResultRoute::loss_scene;record.goals={2,2};
    const auto raw=encode(s);const auto restored=decode(raw);
    require(restored.campaign && restored.campaign->last_result &&
        restored.campaign->last_result->route==ClassicResultRoute::loss_scene && encode(restored)==raw,
        "Original regulation draw/loss route was reclassified from goals");
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]={
        {"knownness",sparse_knownness_and_reserve_words_roundtrip},
        {"summary",summary_and_historical_next_fixture_roundtrip_through_both_codecs},
        {"original_pk",original_penalty_summary_keeps_raw_facts_without_invented_taken_counts},
        {"atomic",contradictory_pending_summary_rejects_before_writing},
        {"prefix",malformed_prefix_lengths_flags_and_nested_contexts_reject},
        {"legacy",context_absence_keeps_older_writer_bytes},
        {"draw_loss",original_draw_can_enter_its_consumed_loss_scene}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
