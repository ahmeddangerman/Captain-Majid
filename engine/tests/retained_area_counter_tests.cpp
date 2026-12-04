#include "captain/classic_control_history.hpp"
#include "captain/approach_session.hpp"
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
template<class F>void rejects(F operation) {
    bool rejected=false;try{operation();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Malformed or multiply-owned retained61A was accepted");
}
PhaseSessionState fixture(bool full=true) {
    PhaseSessionState s{};s.phase=FieldSessionPhase::control_clock_pending;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{2,0,197,255,3,169,155,0xbabe};s.recovery=RecoveryContext{};
    s.control=ControlContext{10,0,3,77,513,2,9};s.scheduling=SchedulingContext{5,1,0,{250,0,11,255,83}};
    s.experience=ExperienceState{};s.experience->totals[0]=1234;s.experience->totals[10]=0x012b;
    s.score=MatchScoreContext{2,1,199};s.keeper_menu_action=std::uint8_t{3};
    s.area_defender_cursor=216;s.area_sequence_result=255;s.saved_ball_flight_flag=1;
    s.area_defense=KeeperAreaDefenseContext{};s.area_defense->actions={4,3,255,244};
    s.area_defense->subtypes={255,128,127,0};s.area_defense->blink=255;s.area_defense->pressed=128;
    if(full) {
        s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={4,3,255,244,6};
        s.human_defense_choices->subtypes={255,128,127,0,244};
    }
    s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->flags448=std::uint8_t{0};
    auto& f=s.current.field;f.side=11;f.ball_owner=15;f.ball_x=104;f.ball_y=124;
    f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.random_first=173;f.random_second=211;
    for(auto& p:f.roster)p={2,0,440};for(auto& p:f.motion){p.x=104u<<8;p.y=124u<<8;}
    s.current.clock={132,0,0,128,128};return s;
}
std::string encode(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
PhaseSessionState decode(const std::string& raw) {
    std::istringstream input(raw,std::ios::binary);return load_phase_session(input);
}
unsigned at(const std::string& raw,std::size_t n) {
    require(n<raw.size(),"Test envelope offset is outside its bytes");return static_cast<unsigned char>(raw[n]);
}
std::uint32_t length(const std::string& raw,std::size_t offset) {
    std::uint32_t result=0;for(unsigned n=0;n<4;++n)result|=std::uint32_t(at(raw,offset+n))<<(8u*n);return result;
}
void put_length(std::string& raw,std::size_t value) {
    for(unsigned n=0;n<4;++n)raw.push_back(static_cast<char>((value>>(8u*n))&255u));
}
struct LifeEnvelope {std::string context,inner;std::optional<std::uint8_t> physical62b{};};
LifeEnvelope unwrap(const std::string& raw) {
    require(raw.compare(0,10,"CMJSESSION")==0,"Test source has no session magic");
    std::string life=raw;std::optional<std::uint8_t> physical{};
    if(at(raw,10)==162) {
        physical=static_cast<std::uint8_t>(at(raw,11));const auto size=length(raw,12);
        require(size && size<=1024u*1024u && std::size_t{16}+size==raw.size(),
            "Test physical162 envelope length is inconsistent");
        life=raw.substr(16,size);
    }
    require(life.compare(0,10,"CMJSESSION")==0 && at(life,10)==158,"Test source is not a lifecycle158 envelope");
    const auto context_size=length(life,11);const auto base_length_offset=std::size_t{15}+context_size;
    const auto base_size=length(life,base_length_offset);const auto base_offset=base_length_offset+4;
    require(base_offset+base_size==life.size(),"Test lifecycle envelope length is inconsistent");
    return {life.substr(15,context_size),life.substr(base_offset,base_size),physical};
}
std::string wrap(const LifeEnvelope& source,const std::string& inner) {
    std::string raw="CMJSESSION";raw.push_back(static_cast<char>(158));put_length(raw,source.context.size());
    raw+=source.context;put_length(raw,inner.size());raw+=inner;
    if(!source.physical62b)return raw;
    std::string outer="CMJSESSION";outer.push_back(static_cast<char>(162));outer.push_back(static_cast<char>(*source.physical62b));
    put_length(outer,raw.size());outer+=raw;return outer;
}
struct SpecialEnvelope {unsigned choices,flags;std::string base,fields;};
SpecialEnvelope old_special(const std::string& raw,bool flags448_only=true) {
    const auto version=at(raw,10);require(version==155 || version==156,"Counter-absent source changed its old155/156 writer path");
    const auto choices=version==156?at(raw,11):0;const std::size_t offset=version==156?12:11;
    const auto base_size=length(raw,offset);const auto base_offset=offset+4;const auto flags_offset=base_offset+base_size;
    const auto flags=at(raw,flags_offset);
    if(flags448_only)require(flags==2 && raw.size()==flags_offset+2 && at(raw,flags_offset+1)==0,
        "Test source must contain only independently known flags448 zero");
    return {choices,flags,raw.substr(base_offset,base_size),raw.substr(flags_offset+1)};
}
std::string manual161(const std::string& old,std::uint8_t counter,bool only_counter=false) {
    const auto source=unwrap(old);const auto prior=old_special(source.inner,false);
    std::string inner="CMJSESSION";inner.push_back(static_cast<char>(161));inner.push_back(static_cast<char>(prior.choices));
    put_length(inner,prior.base.size());inner+=prior.base;
    inner.push_back(static_cast<char>(only_counter?0:prior.flags));inner.push_back(1); // Required bit256, little-endian flags.
    if(!only_counter)inner+=prior.fields;
    inner.push_back(static_cast<char>(counter));return wrap(source,inner);
}
std::size_t context161_offset(const std::string& inner) {
    require(at(inner,10)==161,"Test mutation requires a161 inner envelope");
    return std::size_t{16}+length(inner,12);
}
MatchRuntimeState runtime(const PhaseSessionState& s) {
    MatchRuntimeState m{};m.session=s;m.mode=MatchTimingMode::original_backed;m.random_values_known=true;
    m.retained_defense_action=s.keeper_menu_action;m.ball_fraction=MatchBallFraction{17,211};return m;
}
void cmjsession_roundtrips_known_zero_middle_and_full_byte_without_an_active_area() {
    for(const bool full:{false,true})for(const auto value:{std::uint8_t{0},std::uint8_t{93},std::uint8_t{255}}) {
        auto s=fixture(full);s.special_move_context->retained_area_counter61a=value;
        const auto raw=encode(s);const auto loaded=decode(raw);
        require(loaded.special_move_context && loaded.special_move_context->retained_area_counter61a==value &&
            loaded.special_move_context->flags448==0 && !loaded.keeper_area,
            "CMJSESSION lost retained61A or reactivated a fake keeper-area owner");
        require(at(unwrap(raw).inner,10)==161 && encode(loaded)==raw &&
            loaded.human_defense_choices.has_value()==full && loaded.area_defense->pressed==128 &&
            loaded.scheduling->selected_ids==s.scheduling->selected_ids && loaded.area_defender_cursor==216 &&
            loaded.area_sequence_result==255,"161 changed physical choice-history knownness or inactive bytes");
    }
}
void cmjmatch_roundtrips_counter_and_independent_action_fraction_and_hdc_owners() {
    const MatchContentIdentity identity{{71}};
    for(const bool full:{false,true})for(const auto value:{std::uint8_t{0},std::uint8_t{93},std::uint8_t{255}}) {
        auto s=fixture(full);s.special_move_context->retained_area_counter61a=value;const auto m=runtime(s);
        std::ostringstream saved(std::ios::binary);write_match_save(saved,m,identity);
        std::istringstream input(saved.str(),std::ios::binary);const auto loaded=load_match_save(input,identity);
        require(loaded.session.special_move_context->retained_area_counter61a==value && !loaded.session.keeper_area,
            "CMJMATCH silently omitted retained physical61A");
        std::ostringstream again(std::ios::binary);write_match_save(again,loaded,identity);
        require(saved.str()==again.str() && loaded.retained_defense_action==3 && loaded.ball_fraction->x==17 &&
            loaded.ball_fraction->y==211 && loaded.session.human_defense_choices.has_value()==full &&
            loaded.session.area_defense->subtypes==s.area_defense->subtypes,"Match161 transport lost independent aliases or byte identity");
    }
}
void counter_only_sparse_context_is_nonempty_and_preserves_known_zero() {
    for(const auto value:{std::uint8_t{0},std::uint8_t{255}}) {
        auto s=fixture();s.special_move_context=SpecialMoveSessionContext{};
        s.special_move_context->retained_area_counter61a=value;
        validate_phase_session(s);const auto raw=encode(s);const auto n=decode(raw);
        require(n.special_move_context && n.special_move_context->retained_area_counter61a==value &&
            !n.special_move_context->flags448 && !n.special_move_context->prepared_strength32 && encode(n)==raw,
            "Counter-only context was pruned as empty or acquired fabricated aliases");
    }
}
void absent_counter_keeps_exact155_156_paths_and_does_not_acquire_known_zero() {
    for(const bool full:{false,true}) {
        auto s=fixture(full);const auto before=encode(s);const auto inside=unwrap(before);
        require(at(inside.inner,10)==(full?156u:155u),"CounterNone changed the old writer marker");
        (void)old_special(inside.inner);const auto restored=decode(before);
        require(!restored.special_move_context->retained_area_counter61a && encode(restored)==before,
            "Old155/156 reader fabricated counter zero or changed its bytes");
        s.special_move_context->retained_area_counter61a=std::uint8_t{93};
        s.special_move_context->retained_area_counter61a.reset();require(encode(s)==before,
            "Counter removal failed to restore the exact old writer representation");
    }
}
void independent161_reader_accepts_required_two_byte_flags_and_counter_only_payloads() {
    for(const bool full:{false,true})for(const bool only:{false,true})for(const auto value:{std::uint8_t{0},std::uint8_t{93},std::uint8_t{255}}) {
        const auto raw=manual161(encode(fixture(full)),value,only);const auto n=decode(raw);
        require(n.special_move_context && n.special_move_context->retained_area_counter61a==value &&
            n.special_move_context->flags448.has_value()!=only && n.human_defense_choices.has_value()==full &&
            !n.keeper_area && encode(n)==raw,"Independent161 reader lost required counter flags, sparse presence or HDC knownness");
    }
}
void malformed161_missing_required_counter_flags_unknown_high_bits_and_history_flags_reject() {
    const auto old=encode(fixture());const auto raw=manual161(old,93);const auto life=unwrap(raw);
    const auto offset=context161_offset(life.inner);
    auto corrupt=life.inner;corrupt[offset+1]=0;corrupt.pop_back(); // No counter and no trailing-byte excuse.
    rejects([&]{(void)decode(wrap(life,corrupt));});
    for(const auto high:{3u,129u}) {
        corrupt=life.inner;corrupt[offset+1]=static_cast<char>(high);rejects([&]{(void)decode(wrap(life,corrupt));});
    }
    for(const auto history:{0u,2u,255u}) {
        corrupt=life.inner;corrupt[11]=static_cast<char>(history);rejects([&]{(void)decode(wrap(life,corrupt));});
    }
    rejects([&]{(void)decode(life.inner);}); // Bare161 has no LIFE owner.
    auto duplicate=fixture();duplicate.keeper_area=KeeperAreaContext{255};
    rejects([&]{(void)decode(manual161(encode(duplicate),255));});
}
void truncated_and_trailing161_reject_at_both_nested_and_outer_boundaries() {
    for(unsigned known=0;known<3;++known) {
    auto source=fixture();if(known)source.physical_ball_distance62b=static_cast<std::uint8_t>(known==1?0:77);
    const auto raw=manual161(encode(source),93);const auto life=unwrap(raw);
    require(wrap(life,life.inner)==raw && life.physical62b==source.physical_ball_distance62b,
        "Independent161 construction dropped or rewrote its optional outer162 owner");
    for(std::size_t size=0;size<raw.size();++size)rejects([&]{(void)decode(raw.substr(0,size));});
    for(std::size_t size=0;size<life.inner.size();++size)
        rejects([&]{(void)decode(wrap(life,life.inner.substr(0,size)));});
    rejects([&]{(void)decode(raw+std::string(1,'x'));});
    rejects([&]{(void)decode(wrap(life,life.inner+std::string(1,'x')));});
    }
}
void rejected_counter_writers_are_atomic_for_duplicate_area_and_valid_legacy_sources() {
    const MatchContentIdentity identity{{71}};
    const auto atomic=[&](const PhaseSessionState& bad) {
        std::ostringstream bare(std::ios::binary);bare<<"unchanged";rejects([&]{write_phase_session(bare,bad);});
        require(bare.str()=="unchanged","Rejected retained61A phase writer emitted partial bytes");
        std::ostringstream saved(std::ios::binary);saved<<"unchanged";const auto m=runtime(bad);
        rejects([&]{write_match_save(saved,m,identity);});
        require(saved.str()=="unchanged","Rejected retained61A match writer emitted partial bytes");
    };
    for(const auto value:{std::uint8_t{0},std::uint8_t{255}}) {
        auto duplicate=fixture();duplicate.keeper_area=KeeperAreaContext{255};validate_phase_session(duplicate);
        duplicate.special_move_context->retained_area_counter61a=value;atomic(duplicate);
    }
    auto legacy=fixture(false);legacy.lifecycle.reset();legacy.area_defense.reset();legacy.keeper_menu_action.reset();
    legacy.area_defender_cursor=0;legacy.scheduling->selected_ids.fill(0);legacy.saved_ball_flight_flag=0;
    legacy.current.field.side=0;legacy.current.field.ball_owner=4;legacy.control->controlled_player=0;legacy.control->facing=64;
    validate_phase_session(legacy); // CounterNone is independently valid legacy input.
    legacy.special_move_context->retained_area_counter61a=std::uint8_t{0};atomic(legacy);
}
void check_both_codecs(const PhaseSessionState& s) {
    validate_phase_session(s);const auto raw=encode(s);
    require(encode(decode(raw))==raw,"Counter ownership API result changed through CMJSESSION");
    const MatchContentIdentity identity{{71}};const auto m=runtime(s);validate_match_runtime(m);
    std::ostringstream saved(std::ios::binary);write_match_save(saved,m,identity);
    std::istringstream input(saved.str(),std::ios::binary);const auto loaded=load_match_save(input,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,loaded,identity);
    require(again.str()==saved.str(),"Counter ownership API result changed through CMJMATCH");
}
// Invalid ownership combinations cannot be written directly. Preserve every
// owner field separately, then serialize the otherwise unchanged control body.
std::string transfer_rejection_signature(PhaseSessionState s) {
    std::ostringstream owners;owners<<bool(s.lifecycle)<<'|';
    if(s.keeper_area)owners<<"area:"<<unsigned(s.keeper_area->selection_counter);
    owners<<'|';
    if(s.shot_flight) {
        const auto& f=*s.shot_flight;owners<<"shot:"<<unsigned(f.distance)<<','<<unsigned(f.destination)<<','
            <<unsigned(f.counter)<<','<<f.loose_ball;
    }
    owners<<'|';
    if(s.sampled_field_pass) {
        const auto& p=*s.sampled_field_pass;owners<<"pass:"<<unsigned(p.recipient)<<','<<unsigned(p.destination)<<','
            <<unsigned(p.counter)<<','<<unsigned(p.distance);
    }
    owners<<'|';if(s.area_action4_restart_pass_counter)owners<<unsigned(*s.area_action4_restart_pass_counter);
    s.keeper_area.reset();s.shot_flight.reset();s.sampled_field_pass.reset();s.area_action4_restart_pass_counter.reset();
    if(!s.lifecycle)s.lifecycle=fixture().lifecycle;
    return owners.str()+'|'+encode(s);
}
void retain_api_transfers_actual_zero_and255_without_repreparing_attack_or_history() {
    for(const auto value:{std::uint8_t{0},std::uint8_t{255}}) {
        auto s=fixture();s.keeper_area=KeeperAreaContext{value};
        s.special_move_context->move_cost43f=std::uint16_t{733};
        s.special_move_context->prepared_strength32=value?std::uint16_t{0x246}:std::uint16_t{0};
        validate_session_lifecycle(s);
        // The metadata transfer accepts every known physical byte. Existing
        // low-control admission requires255 while the area adapter is present.
        if(value==255)validate_phase_session(s);
        auto expected=s;expected.keeper_area.reset();expected.special_move_context->retained_area_counter61a=value;
        retain_session_area_counter(s);
        require(!s.keeper_area && s.special_move_context->retained_area_counter61a==value && encode(s)==encode(expected),
            "Area61A transfer changed power, cost, known32, flags, clock or physical history");
        check_both_codecs(s);const auto once=encode(s);retain_session_area_counter(s);
        require(encode(s)==once,"Repeated area retirement changed an already transferred counter");
    }
}
void retain_api_rejects_duplicate_owners_and_nonlife_without_mutating_input() {
    const auto atomic=[](PhaseSessionState s) {
        const auto before=transfer_rejection_signature(s);rejects([&]{retain_session_area_counter(s);});
        require(transfer_rejection_signature(s)==before,"Rejected area61A transfer partially mutated its input");
    };
    auto source=fixture();source.keeper_area=KeeperAreaContext{255};
    source.special_move_context->move_cost43f=std::uint16_t{733};
    source.special_move_context->prepared_strength32=std::uint16_t{0};
    validate_phase_session(source);
    auto bad=source;bad.lifecycle.reset();atomic(bad);
    bad=source;bad.special_move_context->retained_area_counter61a=std::uint8_t{0};atomic(bad);
    bad=source;bad.shot_flight=ShotFlightContext{9,101,38,false};validate_session_lifecycle(bad);atomic(bad);
    bad=source;bad.sampled_field_pass=SampledFieldPassContext{8,101,26,9};validate_session_lifecycle(bad);atomic(bad);
    bad=source;bad.area_action4_restart_pass_counter=std::uint8_t{77};validate_session_lifecycle(bad);atomic(bad);
}
void retire_api_removes_only_alias_and_prunes_only_truly_empty_context() {
    for(const auto value:{std::uint8_t{0},std::uint8_t{255}}) {
        auto sparse=fixture();sparse.special_move_context=SpecialMoveSessionContext{};
        sparse.special_move_context->retained_area_counter61a=value;validate_phase_session(sparse);
        auto empty_expected=sparse;empty_expected.special_move_context.reset();
        retire_session_area_counter_history(sparse);
        require(!sparse.special_move_context && encode(sparse)==encode(empty_expected),
            "Counter-only context survived its owning write or retirement changed other state");
        check_both_codecs(sparse);
        auto known=fixture();auto& c=*known.special_move_context;
        c.story_stage2b=std::uint8_t{3};c.cursor622=std::uint8_t{0};c.defense_effect445=std::uint8_t{0};
        c.defense_subtype43e=std::uint8_t{0};c.move_cost43f=std::uint16_t{0};c.prepared_strength32=std::uint16_t{0};
        c.retained_area_counter61a=value;validate_phase_session(known);
        auto expected=known;expected.special_move_context->retained_area_counter61a.reset();
        retire_session_area_counter_history(known);
        require(known.special_move_context && !known.special_move_context->retained_area_counter61a &&
            known.special_move_context->prepared_strength32==0 && known.special_move_context->move_cost43f==0 &&
            known.special_move_context->flags448==0 && known.special_move_context->cursor622==0 &&
            known.special_move_context->defense_effect445==0 && known.special_move_context->defense_subtype43e==0 &&
            encode(known)==encode(expected),"Alias retirement discarded independent known-zero scratch or action data");
        check_both_codecs(known);const auto once=encode(known);retire_session_area_counter_history(known);
        require(encode(known)==once,"Retirement with no retained counter changed an independent context");
    }
}
PhaseSessionState shot_approach_source(std::uint8_t side) {
    PhaseSessionState s{};s.phase=FieldSessionPhase::shot_approach_ready;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{0,0,197,255,3,169,155,0xbabe};s.recovery=RecoveryContext{};
    s.recovery->attack_subtype=1;s.control=ControlContext{10,0,3,128,513,2,9};
    s.scheduling=SchedulingContext{5,1,0,{250,0,11,255,83}};s.experience=ExperienceState{};
    s.score=MatchScoreContext{2,1,199};s.human_defense_choices=HumanDefenseChoices{};
    s.human_defense_choices->actions={4,3,255,244,6};s.human_defense_choices->subtypes={255,128,127,0,244};
    s.area_defender_cursor=216;s.area_sequence_result=255;s.saved_ball_flight_flag=1;
    s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->flags448=std::uint8_t{0};
    auto& f=s.current.field;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+3u);
    f.ball_x=static_cast<std::uint8_t>(side?100:140);f.ball_y=120;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
    f.random_first=173;f.random_second=211;
    for(auto& p:f.roster)p={2,0,440};for(auto& p:f.motion){p.x=static_cast<std::uint16_t>(unsigned(f.ball_x)<<8);p.y=120u<<8;}
    s.current.clock={132,0,0,128,128};return s;
}
ShotApproachContent approach_content() {
    ShotApproachContent c{};c.outer_distance.fill(3);c.inner_distance.fill(7);c.inner_distance_next=std::uint8_t{7};return c;
}
void actual_shot_approach_overwrites61a_and_preserves_independent_prepared_attack() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto counter:{std::uint8_t{0},std::uint8_t{93},std::uint8_t{255}}) {
        auto s=shot_approach_source(side);s.special_move_context->retained_area_counter61a=counter;
        s.special_move_context->prepared_strength32=counter?std::uint16_t{11}:std::uint16_t{0};
        s.special_move_context->move_cost43f=std::uint16_t{733};check_both_codecs(s);const auto before=encode(s);
        const auto next=prepare_session_shot_approach(s,approach_content()).state;
        require(next.shot_flight && next.shot_flight->counter==255 && next.shot_flight->distance==27 &&
            next.shot_flight->destination==(side?6:234) && !next.shot_flight->loose_ball &&
            next.phase==FieldSessionPhase::shot_flight_pending && !next.keeper_area &&
            next.special_move_context && !next.special_move_context->retained_area_counter61a,
            "Actual shot approach did not replace retained61A with its new255 owner");
        auto expected=s;expected.special_move_context->retained_area_counter61a.reset();
        expected.current.field.random_first=86;expected.shot_flight=ShotFlightContext{27,static_cast<std::uint8_t>(side?6:234),255,false};
        expected.physical_ball_distance62b=std::uint8_t{27};
        expected.phase=FieldSessionPhase::shot_flight_pending;
        require(encode(next)==encode(expected) && encode(s)==before,
            "Shot counter overwrite repeated attack preparation or changed its source/history");
        check_both_codecs(next);
    }
}
void ownership_guard_and161_reader_reject_active_flight_aliases_and_writers_remain_atomic() {
    const MatchContentIdentity identity{{71}};
    const auto source=prepare_session_shot_approach(shot_approach_source(0),approach_content()).state;
    check_both_codecs(source);const auto raw=encode(source);
    for(const auto value:{std::uint8_t{0},std::uint8_t{255}}) {
        rejects([&]{(void)decode(manual161(raw,value));});
        auto bad=source;bad.special_move_context->retained_area_counter61a=value;
        rejects([&]{validate_session_lifecycle(bad);});rejects([&]{validate_phase_session(bad);});
        std::ostringstream phase(std::ios::binary);phase<<"unchanged";
        rejects([&]{write_phase_session(phase,bad);});require(phase.str()=="unchanged","Duplicate-flight phase writer appended bytes");
        std::ostringstream match(std::ios::binary);match<<"unchanged";
        rejects([&]{write_match_save(match,runtime(bad),identity);});
        require(match.str()=="unchanged","Duplicate-flight match writer appended bytes");
    }
    // The metadata guard is independent of the active adapter's phase-domain
    // validator. Each owner alone has valid lifecycle metadata before poisoning.
    for(unsigned owner=0;owner<3;++owner) {
        auto s=fixture();
        if(owner==0)s.sampled_field_pass=SampledFieldPassContext{8,101,255,9};
        else if(owner==1)s.area_action4_restart_pass_counter=std::uint8_t{77};
        else s.keeper_area=KeeperAreaContext{255};
        validate_session_lifecycle(s);s.special_move_context->retained_area_counter61a=std::uint8_t{0};
        rejects([&]{validate_session_lifecycle(s);});
    }
}
MatchRuntimeState outer_pass_target_source() {
    MatchRuntimeState m{};m.mode=MatchTimingMode::provisional_demo;m.demo_rng=17;m.random_values_known=false;
    auto& s=m.session;s.phase=FieldSessionPhase::ordinary_pass_prepared;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    auto& f=s.current.field;f.side=0;f.ball_owner=2;f.ball_x=108;f.ball_y=120;f.ball_cell=field_cell_at(108,120);
    for(auto& p:f.roster)p={2,0,440};for(auto& p:f.motion){p.x=108u<<8;p.y=120u<<8;}
    s.current.clock.remaining=137;s.action=ActionContext{};s.action->action=1;s.action->power=7;
    s.recovery=RecoveryContext{};s.control=ControlContext{};s.control->controlled_player=1;
    s.scheduling=SchedulingContext{};s.experience=ExperienceState{};
    s.ordinary_pass_candidates=OrdinaryPassCandidateContext{};s.ordinary_pass_candidates->scanned=true;
    s.ordinary_pass_candidates->candidates.count=1;s.ordinary_pass_candidates->candidates.allied_count=1;
    s.ordinary_pass_candidates->candidates.ids[0]=8;s.ordinary_pass_recipient=std::uint8_t{8};s.human_pass_cursor=std::uint8_t{100};
    s.ordinary_pass_defenses=OrdinaryPassDefenseContext{};s.saved_ball_flight_flag=1;
    s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->flags448=std::uint8_t{0};
    m.pass_stage=MatchPassStage::target_ready;m.pass_target=MatchPassTarget{8,113,255,4};
    m.ball_fraction=MatchBallFraction{17,211};return m;
}
void outer_pass_target_has_independent_valid_baseline_and_rejects_duplicate61a_atomically() {
    const MatchContentIdentity identity{{71}};const auto source=outer_pass_target_source();
    validate_phase_session(source.session);validate_match_runtime(source);
    std::ostringstream baseline(std::ios::binary);write_match_save(baseline,source,identity);
    std::istringstream input(baseline.str(),std::ios::binary);const auto loaded=load_match_save(input,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,loaded,identity);
    require(again.str()==baseline.str() && loaded.pass_target && loaded.pass_target->counter==255 &&
        !loaded.session.special_move_context->retained_area_counter61a,"Outer-pass baseline is not independently saveable");
    for(const auto value:{std::uint8_t{0},std::uint8_t{255}}) {
        auto bad=source;bad.session.special_move_context->retained_area_counter61a=value;
        validate_phase_session(bad.session); // Only the outer owner creates the contradiction.
        rejects([&]{validate_match_runtime(bad);});std::ostringstream out(std::ios::binary);out<<"unchanged";
        rejects([&]{write_match_save(out,bad,identity);});
        require(out.str()=="unchanged","Outer pass-target conflict emitted a partial match save");
    }
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]{
        {"session",cmjsession_roundtrips_known_zero_middle_and_full_byte_without_an_active_area},
        {"match",cmjmatch_roundtrips_counter_and_independent_action_fraction_and_hdc_owners},
        {"sparse",counter_only_sparse_context_is_nonempty_and_preserves_known_zero},
        {"old_paths",absent_counter_keeps_exact155_156_paths_and_does_not_acquire_known_zero},
        {"reader161",independent161_reader_accepts_required_two_byte_flags_and_counter_only_payloads},
        {"malformed161",malformed161_missing_required_counter_flags_unknown_high_bits_and_history_flags_reject},
        {"truncation",truncated_and_trailing161_reject_at_both_nested_and_outer_boundaries},
        {"writer_atomic",rejected_counter_writers_are_atomic_for_duplicate_area_and_valid_legacy_sources},
        {"retain_api",retain_api_transfers_actual_zero_and255_without_repreparing_attack_or_history},
        {"retain_atomic",retain_api_rejects_duplicate_owners_and_nonlife_without_mutating_input},
        {"retire_api",retire_api_removes_only_alias_and_prunes_only_truly_empty_context},
        {"shot_owner",actual_shot_approach_overwrites61a_and_preserves_independent_prepared_attack},
        {"active_owner",ownership_guard_and161_reader_reject_active_flight_aliases_and_writers_remain_atomic},
        {"outer_owner",outer_pass_target_has_independent_valid_baseline_and_rejects_duplicate61a_atomically}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
