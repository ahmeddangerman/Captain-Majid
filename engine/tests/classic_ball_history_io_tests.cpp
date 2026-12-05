// Reuse independently validated synthetic control/direct sources. The only
// extra CPP include is classic_direct_keeper_session_tests.cpp; its public
// captain headers are resolved normally. Its original main is renamed only in
// this translation unit, and none of its assertions or constructors are edited.
#define main retained_direct_keeper_io_fixture_main
#include "classic_direct_keeper_session_tests.cpp"
#undef main
#include <limits>
#include <memory>
#include <vector>

namespace ball_history_tests {
using namespace captain;
void check(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
std::string encode(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
PhaseSessionState decode(const std::string& raw) {
    std::istringstream in(raw,std::ios::binary);return load_phase_session(in);
}
std::uint32_t word32(const std::string& raw,std::size_t at) {
    check(at+4<=raw.size(),"Test envelope length is truncated");std::uint32_t value=0;
    for(unsigned i=0;i<4;++i)value|=std::uint32_t(static_cast<unsigned char>(raw[at+i]))<<(8u*i);
    return value;
}
void put32(std::string& raw,std::size_t at,std::uint32_t value) {
    check(at+4<=raw.size(),"Test envelope length has no storage");
    for(unsigned i=0;i<4;++i)raw[at+i]=static_cast<char>(value>>(8u*i));
}
std::string history_wire(const std::string& inner,std::uint8_t distance) {
    check(inner.size()<=std::numeric_limits<std::uint32_t>::max(),"Test payload exceeds its wire width");
    std::string raw="CMJSESSION";raw.push_back(static_cast<char>(162));raw.push_back(static_cast<char>(distance));
    raw.append(4,'\0');put32(raw,12,static_cast<std::uint32_t>(inner.size()));raw+=inner;return raw;
}
PhaseSessionState source(std::uint8_t side,bool direct=false,bool special=true) {
    auto s=::fixture(side,4,static_cast<std::uint8_t>(side?52:204));
    ::source_is_valid(s);
    if(direct)s=begin_classic_direct_keeper(s);
    // The parent is already the validated low-control16 boundary. Relabeling
    // its retained area tuple as6 would claim a different dribble operation.
    if(!special) {
        check(!direct,"A direct prefix has its real retained61A special owner");
        s.special_move_context.reset();
    }
    check(!s.physical_ball_distance62b,"Fixture fabricated detached physical062B");
    validate_phase_session(s);return s;
}
std::unique_ptr<MatchRuntimeState> runtime(const PhaseSessionState& s) {
    auto config=std::make_unique<MatchConfig>();config->initial=s;config->mode=MatchTimingMode::original_backed;
    config->random_values_known=true;config->retained_defense_action=s.keeper_menu_action;
    config->ball_fraction=MatchBallFraction{17,211};auto content=std::make_unique<MatchContent>();content->data=ShotContent{};
    auto made=std::make_unique<MatchStepResult>(create_match(*config,*content));check(!made->unsupported,"Valid history fixture failed public construction");
    validate_match_runtime(made->state);return std::make_unique<MatchRuntimeState>(std::move(made->state));
}
const MatchContentIdentity identity{{41,83,127,211}};
std::string match_bytes(const MatchRuntimeState& s) {
    std::ostringstream out(std::ios::binary);write_match_save(out,s,identity);return out.str();
}
void both_codecs(const PhaseSessionState& s) {
    const auto before=encode(s);const auto phase=decode(before);
    check(phase.physical_ball_distance62b==s.physical_ball_distance62b && encode(phase)==before,
        "CMJSESSION lost physical062B knownness or changed other history");
    auto expected=phase;expected.physical_ball_distance62b.reset();auto old=s;old.physical_ball_distance62b.reset();
    check(encode(expected)==encode(old) && bool(phase.special_move_context)==bool(s.special_move_context) &&
        bool(phase.shot_flight)==bool(s.shot_flight),"Physical-byte read fabricated a logical shot or special owner");
    const auto m=runtime(s);const auto saved=match_bytes(*m);
    std::istringstream in(saved,std::ios::binary);auto loaded=std::make_unique<MatchRuntimeState>(load_match_save(in,identity));
    check(match_bytes(*loaded)==saved && encode(loaded->session)==before &&
        loaded->session.physical_ball_distance62b==s.physical_ball_distance62b &&
        loaded->retained_defense_action==m->retained_defense_action && loaded->ball_fraction &&
        loaded->ball_fraction->x==17 && loaded->ball_fraction->y==211 && encode(s)==before,
        "CMJMATCH changed identity, LOW,043D, physical062B or caller state");
}
void rejected_read(const std::string& raw,const PhaseSessionState& good) {
    auto destination=good;const auto before=encode(destination);bool rejected=false;
    try {auto parsed=decode(raw);destination=std::move(parsed);}catch(const std::invalid_argument&){rejected=true;}
    check(rejected && encode(destination)==before &&
        destination.physical_ball_distance62b==good.physical_ball_distance62b,
        "Malformed physical history read succeeded or replaced caller state");
}
void absence_keeps_the_old_writer_and_reader_identity() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const bool direct:{false,true}) {
        const auto s=source(side,direct);const auto old=encode(s);
        check(static_cast<unsigned char>(old[10])!=162,"Absent history opted into the new envelope");
        const auto parsed=decode(old);check(!parsed.physical_ball_distance62b && encode(parsed)==old,
            "An old save acquired a fabricated known-zero062B");
        auto cycle=s;cycle.physical_ball_distance62b=std::uint8_t{77};cycle.physical_ball_distance62b.reset();
        check(encode(cycle)==old && encode(s)==old,"Cleared optional history changed old writer bytes");both_codecs(s);
    }
}
void known_bytes_use_exact_outermost162_with_unchanged_old_payload() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const bool direct:{false,true})
    for(const auto value:{std::uint8_t{0},std::uint8_t{77},std::uint8_t{255}}) {
        auto s=source(side,direct);const auto old=encode(s);s.physical_ball_distance62b=value;
        const auto expected=history_wire(old,value);const auto encoded=encode(s);
        check(encoded==expected && static_cast<unsigned char>(encoded[10])==162 &&
            static_cast<unsigned char>(encoded[11])==value && word32(encoded,12)==old.size() &&
            encoded.substr(16)==old,"Known062B was ignored or changed the specified outer162 framing/base payload");
        const auto loaded=decode(expected);check(loaded.physical_ball_distance62b.has_value() &&
            *loaded.physical_ball_distance62b==value,"Known zero/full-byte history became absent or normalized");
        both_codecs(s);
    }
}
void bare_history_does_not_require_an_unrelated_special_context() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        auto s=source(side,false,false);const auto old=encode(s);s.physical_ball_distance62b=std::uint8_t{0};
        const auto wire=encode(s);check(wire==history_wire(old,0),"Bare history gained a fake special context");
        const auto parsed=decode(wire);check(!parsed.special_move_context && !parsed.shot_flight &&
            parsed.physical_ball_distance62b==std::uint8_t{0},"Bare physical history invented a logical operation");
        both_codecs(s);
    }
}
// Locate a real old envelope's encoded child. The replacement below preserves
// all context bytes and tails; only that child's framing changes for negatives.
struct Child {std::size_t length_at=0,start=0,size=0;};
Child child(const std::string& raw) {
    check(raw.size()>=16 && raw.substr(0,10)=="CMJSESSION","Missing old envelope fixture");
    const auto version=static_cast<unsigned char>(raw[10]);std::size_t length_at=12;
    if(version==158 || version==159)length_at=15u+word32(raw,11);
    else if(version==155)length_at=11;
    else check(version==156 || version==157 || version==160 || version==161 || version==162,
        "Unknown test envelope family");
    const auto size=word32(raw,length_at);const auto start=length_at+4;
    check(size && start+size<=raw.size(),"Malformed old child fixture");return {length_at,start,size};
}
std::string nested162(const std::string& raw,unsigned wanted) {
    const auto c=child(raw);auto inner=raw.substr(c.start,c.size);
    if(static_cast<unsigned char>(raw[10])==wanted)inner=history_wire(inner,77);
    else inner=nested162(inner,wanted);
    auto result=raw.substr(0,c.start)+inner+raw.substr(c.start+c.size);
    put32(result,c.length_at,static_cast<std::uint32_t>(inner.size()));return result;
}
void existing_envelopes_must_not_hide162_inside_their_payload() {
    auto s=source(11);s.physical_ball_distance62b=std::uint8_t{77};
    auto base=source(11);const auto life=encode(base);rejected_read(nested162(life,158),s);
    auto campaign=base;campaign.campaign=ClassicCampaignSessionContext{};
    campaign.campaign->misugi44d=std::uint8_t{0};validate_phase_session(campaign);
    const auto camp=encode(campaign);check(decode(camp).campaign.has_value(),"Campaign negative fixture is not independently valid");
    rejected_read(nested162(camp,159),s);
    // Existing known HDC produces156; direct-prefix61A produces161.
    rejected_read(nested162(life,156),s);
    const auto direct=encode(source(11,true));rejected_read(nested162(direct,161),s);
    auto plain=base;plain.human_defense_choices.reset();plain.area_defense.reset();plain.keeper_menu_action.reset();
    validate_phase_session(plain);const auto special=encode(plain);(void)decode(special);
    rejected_read(nested162(special,155),s);
    const auto bare=encode(source(11,false,false));(void)decode(bare);rejected_read(nested162(bare,160),s);
    rejected_read(history_wire(history_wire(life,77),255),s);
}
void truncated_lengths_magic_and_trailing_data_reject_atomically() {
    auto good=source(0);const auto base=encode(good);good.physical_ball_distance62b=std::uint8_t{77};
    const auto wire=history_wire(base,77);
    for(std::size_t length=0;length<wire.size();++length)rejected_read(wire.substr(0,length),good);
    rejected_read(wire+std::string(1,'\0'),good);rejected_read(wire+"tail",good);
    for(const auto size:{std::uint32_t{0},std::uint32_t{1024u*1024u+1u},std::uint32_t{0xffffffffu}}) {
        auto bad=wire;put32(bad,12,size);rejected_read(bad,good);
    }
    auto short_size=wire;put32(short_size,12,static_cast<std::uint32_t>(base.size()-1));rejected_read(short_size,good);
    auto long_size=wire;put32(long_size,12,static_cast<std::uint32_t>(base.size()+1));rejected_read(long_size,good);
    auto bad_inner=wire;bad_inner[16]='X';rejected_read(bad_inner,good);
    auto bad_outer=wire;bad_outer[0]='X';rejected_read(bad_outer,good);
}
PhaseSessionState legacy_source() {
    PhaseSessionState s{};s.phase=FieldSessionPhase::period_end;
    auto& f=s.current.field;f.side=0;f.ball_owner=1;f.ball_x=108;f.ball_y=120;
    f.ball_cell=field_cell_at(f.ball_x,f.ball_y);for(auto& p:f.roster)p={4,0,400};
    s.score=MatchScoreContext{2,2,4};s.experience=ExperienceState{};s.action=ActionContext{};
    s.recovery=RecoveryContext{};s.control=ControlContext{};s.scheduling=SchedulingContext{};
    validate_phase_session(s);return s;
}
void known_history_without_lifecycle_is_invalid_before_any_write() {
    const auto old=legacy_source();const auto raw=encode(old);check(!decode(raw).physical_ball_distance62b,
        "Legacy absent source invented physical history");
    auto s=old;s.physical_ball_distance62b=std::uint8_t{77};
    bool validation_failed=false;try{validate_phase_session(s);}catch(const std::invalid_argument&){validation_failed=true;}
    check(validation_failed,"NoLIFE state admitted current physical062B without its owner");
    std::ostringstream output(std::ios::binary);output<<"retained-prefix";const auto before=output.str();bool rejected=false;
    try{write_phase_session(output,s);}catch(const std::invalid_argument&){rejected=true;}
    check(rejected && output.str()==before && s.physical_ball_distance62b==std::uint8_t{77},
        "NoLIFE writer failed late or mutated the source");
    auto good=source(0);good.physical_ball_distance62b=std::uint8_t{77};rejected_read(history_wire(raw,77),good);
}
void full_save_identity_rejection_does_not_replace_the_caller() {
    auto s=source(11,true);s.physical_ball_distance62b=std::uint8_t{255};
    auto destination=runtime(s);const auto before=match_bytes(*destination);auto wrong=identity;wrong[3]^=1;
    bool rejected=false;try {
        std::istringstream input(before,std::ios::binary);auto parsed=load_match_save(input,wrong);*destination=std::move(parsed);
    }catch(const std::invalid_argument&){rejected=true;}
    check(rejected && match_bytes(*destination)==before && destination->session.physical_ball_distance62b==std::uint8_t{255},
        "Wrong full-save identity replaced physical history or caller bytes");
}
}
int main() {
    using namespace ball_history_tests;
    const std::pair<const char*,void(*)()> tests[]={
        {"absent_identity",absence_keeps_the_old_writer_and_reader_identity},
        {"known_outer_wire",known_bytes_use_exact_outermost162_with_unchanged_old_payload},
        {"bare_history",bare_history_does_not_require_an_unrelated_special_context},
        {"nested_reject",existing_envelopes_must_not_hide162_inside_their_payload},
        {"malformed_atomic",truncated_lengths_magic_and_trailing_data_reject_atomically},
        {"no_lifecycle",known_history_without_lifecycle_is_invalid_before_any_write},
        {"identity_atomic",full_save_identity_rejection_does_not_replace_the_caller}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
