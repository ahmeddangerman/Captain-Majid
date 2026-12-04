#include "captain/classic_direct_keeper_content.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace captain;
void require(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
template<class F>void rejects(F run) {
    bool rejected=false;try{run();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Malformed direct-keeper provider was accepted");
}
const std::array<std::uint8_t,4> thresholds{{211,91,19,0}};
ClassicDirectKeeperFlowContent fixture() {
    return {{{31,219}},{{FieldComparisonSelection{4,37,229,true,thresholds},
        FieldComparisonSelection{5,113,19,false,thresholds}}}};
}
std::string wire() {
    std::string bytes;for(const unsigned v:{31u,219u,37u,229u,1u,113u,19u,0u})
        bytes.push_back(static_cast<char>(v));return bytes;
}
ClassicDirectKeeperFlowContent parse(const std::string& bytes,const std::array<std::uint8_t,4>& cuts=thresholds) {
    std::istringstream input(bytes,std::ios::binary);return read_classic_direct_keeper_flow_content(input,cuts);
}
std::vector<unsigned> snapshot(const ClassicDirectKeeperFlowContent& c) {
    std::vector<unsigned> bytes(c.human_keeper_menu_headers.begin(),c.human_keeper_menu_headers.end());
    for(const auto& row:c.dribble_comparisons) {
        bytes.insert(bytes.end(),{row.table_index,row.range,row.offset,row.eligible?1u:0u});
        for(const auto value:row.thresholds)bytes.push_back(value);
    }
    bytes.push_back(c.human_keeper_directions?1u:0u);
    if(c.human_keeper_directions)for(const auto value:*c.human_keeper_directions)bytes.push_back(value);
    bytes.push_back(c.dribble_result_thresholds?1u:0u);
    if(c.dribble_result_thresholds)for(const auto value:*c.dribble_result_thresholds)bytes.push_back(value);
    return bytes;
}
void typed_validation_accepts_opaque_nonliteral_values() {
    auto c=fixture();const auto before=snapshot(c);validate_classic_direct_keeper_flow_content(c);
    require(snapshot(c)==before,"Validation changed immutable provider data");
    c.human_keeper_menu_headers={0,255};c.dribble_comparisons[0].range=1;c.dribble_comparisons[0].offset=0;
    c.dribble_comparisons[1].range=255;c.dribble_comparisons[1].offset=255;
    validate_classic_direct_keeper_flow_content(c);
}
void exact_eight_bytes_attach_only_the_explicit_owning_thresholds() {
    const auto bytes=wire();require(bytes.size()==8,"Synthetic suffix is not eight bytes");
    const auto decoded=parse(bytes);require(snapshot(decoded)==snapshot(fixture()),
        "Reader changed header order, implicit row indices, variation bytes or eligibility");
    const std::array<std::uint8_t,4> different{{240,170,3,0}};
    const auto changed=parse(bytes,different);
    require(changed.dribble_comparisons[0].thresholds==different && changed.dribble_comparisons[1].thresholds==different &&
        changed.human_keeper_menu_headers==decoded.human_keeper_menu_headers && bytes==wire(),
        "Reader invented thresholds, consumed another wire field or changed source bytes");
}
void threshold_policy_matches_the_existing_comparison_kernel() {
    for(const auto cuts:{std::array<std::uint8_t,4>{{255,255,0,0}},std::array<std::uint8_t,4>{{0,0,0,0}}}) {
        const auto decoded=parse(wire(),cuts);validate_classic_direct_keeper_flow_content(decoded);
        require(decoded.dribble_comparisons[0].thresholds==cuts && decoded.dribble_comparisons[1].thresholds==cuts,
            "Valid tied thresholds were normalized");
        require(classify_score(0,cuts)==(cuts[0]?2:0),"Retained thresholds disagree with owning classification");
    }
    for(const auto cuts:{std::array<std::uint8_t,4>{{13,14,0,0}},std::array<std::uint8_t,4>{{211,91,19,1}}}) {
        rejects([&]{(void)classify_score(0,cuts);});rejects([&]{(void)parse(wire(),cuts);});
        auto c=fixture();for(auto& row:c.dribble_comparisons)row.thresholds=cuts;
        rejects([&]{validate_classic_direct_keeper_flow_content(c);});
    }
}
void every_truncation_and_trailing_byte_rejects() {
    const auto bytes=wire();for(std::size_t length=0;length<bytes.size();++length)
        rejects([&]{(void)parse(bytes.substr(0,length));});
    rejects([&]{(void)parse(bytes+std::string(1,'\0'));});
    rejects([&]{(void)parse(bytes+"extra");});
}
void row_identity_nonzero_range_and_threshold_agreement_are_atomic() {
    const auto good=fixture();const auto before=snapshot(good);
    for(unsigned which=0;which<5;++which) {
        auto c=good;
        if(which==0)c.dribble_comparisons[0].table_index=5;
        if(which==1)c.dribble_comparisons[1].table_index=4;
        if(which==2)c.dribble_comparisons[0].range=0;
        if(which==3)c.dribble_comparisons[1].range=0;
        if(which==4)c.dribble_comparisons[1].thresholds[0]=212;
        const auto malformed=snapshot(c);rejects([&]{validate_classic_direct_keeper_flow_content(c);});
        require(snapshot(c)==malformed && snapshot(good)==before,"Rejected validation mutated a provider");
    }
}
void wire_flags_ranges_and_extreme_opaque_bytes_keep_their_domains() {
    for(const unsigned at:{4u,7u})for(const unsigned value:{2u,128u,255u}) {
        auto bytes=wire();bytes[at]=static_cast<char>(value);rejects([&]{(void)parse(bytes);});
    }
    for(const unsigned at:{2u,5u}) {auto bytes=wire();bytes[at]=0;rejects([&]{(void)parse(bytes);});}
    auto bytes=wire();bytes[0]=0;bytes[1]=static_cast<char>(255);bytes[2]=1;bytes[3]=0;
    bytes[5]=static_cast<char>(255);bytes[6]=static_cast<char>(255);
    const auto decoded=parse(bytes);require(decoded.human_keeper_menu_headers[0]==0 && decoded.human_keeper_menu_headers[1]==255 &&
        decoded.dribble_comparisons[0].range==1 && decoded.dribble_comparisons[1].offset==255,
        "Reader imposed a fixture/display whitelist on opaque provider bytes");
}
void stream_failures_leave_existing_data_and_supplied_thresholds_unchanged() {
    const auto existing=fixture();const auto before=snapshot(existing);auto cuts=thresholds;
    std::istringstream failed(wire(),std::ios::binary);failed.setstate(std::ios::badbit);
    rejects([&]{(void)read_classic_direct_keeper_flow_content(failed,cuts);});
    std::istringstream throwing("",std::ios::binary);throwing.exceptions(std::ios::failbit|std::ios::badbit);
    rejects([&]{(void)read_classic_direct_keeper_flow_content(throwing,cuts);});
    require(snapshot(existing)==before && cuts==thresholds,"Read failure changed caller-owned data");
}
std::string extended_wire() {
    auto bytes=wire();for(const unsigned value:{0u,255u,37u,219u,211u,91u,0u})
        bytes.push_back(static_cast<char>(value));return bytes;
}
ClassicDirectKeeperFlowContent parse_extended(const std::string& bytes) {
    std::istringstream input(bytes,std::ios::binary);
    return read_classic_direct_keeper_flow_content(input,thresholds,true);
}
void extended_reader_keeps_old_eight_bytes_and_adds_exactly_seven() {
    const auto old=parse(wire());require(!old.human_keeper_directions && !old.dribble_result_thresholds,
        "Old Y reader invented a Z direction/result provider");
    const auto decoded=parse_extended(extended_wire());
    require(decoded.human_keeper_directions && *decoded.human_keeper_directions==std::array<std::uint8_t,4>{{0,255,37,219}} &&
        decoded.dribble_result_thresholds && *decoded.dribble_result_thresholds==std::array<std::uint8_t,3>{{211,91,0}} &&
        decoded.human_keeper_menu_headers==old.human_keeper_menu_headers &&
        decoded.dribble_comparisons[0].thresholds==thresholds && decoded.dribble_comparisons[1].thresholds==thresholds &&
        decoded.dribble_comparisons[0].range==37 && decoded.dribble_comparisons[1].offset==19,
        "Z reader changed old Y bytes or confused three result thresholds with four comparison thresholds");
    rejects([&]{(void)parse(extended_wire());});rejects([&]{(void)parse_extended(wire());});
}
void extension_requires_joint_presence_but_directions_are_opaque() {
    auto c=fixture();c.human_keeper_directions=std::array<std::uint8_t,4>{{0,255,37,219}};
    auto before=snapshot(c);rejects([&]{validate_classic_direct_keeper_flow_content(c);});
    require(snapshot(c)==before,"Rejected directions-only provider was changed");
    c=fixture();c.dribble_result_thresholds=std::array<std::uint8_t,3>{{211,91,0}};
    before=snapshot(c);rejects([&]{validate_classic_direct_keeper_flow_content(c);});
    require(snapshot(c)==before,"Rejected thresholds-only provider was changed");
    c.human_keeper_directions=std::array<std::uint8_t,4>{{255,0,255,0}};
    before=snapshot(c);validate_classic_direct_keeper_flow_content(c);
    require(snapshot(c)==before,"Valid opaque direction bytes were normalized");
}
void extended_shape_rejects_every_truncation_and_trailing_bytes() {
    const auto bytes=extended_wire();require(bytes.size()==15,"Synthetic Z suffix is not fifteen bytes");
    for(std::size_t length=0;length<bytes.size();++length)rejects([&]{(void)parse_extended(bytes.substr(0,length));});
    rejects([&]{(void)parse_extended(bytes+std::string(1,'\0'));});
    rejects([&]{(void)parse_extended(bytes+"extra");});
}
void three_result_thresholds_keep_ties_zero_tail_and_atomic_validation() {
    for(const auto cuts:{std::array<std::uint8_t,3>{{255,255,0}},std::array<std::uint8_t,3>{{0,0,0}}}) {
        auto bytes=extended_wire();for(std::size_t i=0;i<cuts.size();++i)bytes[12+i]=static_cast<char>(cuts[i]);
        const auto decoded=parse_extended(bytes);require(decoded.dribble_result_thresholds==cuts,
            "Tied result thresholds were changed or rejected");
        validate_classic_direct_keeper_flow_content(decoded);
    }
    for(const auto cuts:{std::array<std::uint8_t,3>{{13,14,0}},std::array<std::uint8_t,3>{{211,91,1}}}) {
        auto c=fixture();c.human_keeper_directions=std::array<std::uint8_t,4>{{1,9,37,219}};
        c.dribble_result_thresholds=cuts;const auto before=snapshot(c);
        rejects([&]{validate_classic_direct_keeper_flow_content(c);});
        require(snapshot(c)==before,"Invalid result-threshold rejection changed provider data");
        auto bytes=extended_wire();for(std::size_t i=0;i<cuts.size();++i)bytes[12+i]=static_cast<char>(cuts[i]);
        rejects([&]{(void)parse_extended(bytes);});
    }
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]={
        {"typed",typed_validation_accepts_opaque_nonliteral_values},
        {"wire",exact_eight_bytes_attach_only_the_explicit_owning_thresholds},
        {"thresholds",threshold_policy_matches_the_existing_comparison_kernel},
        {"shape",every_truncation_and_trailing_byte_rejects},
        {"row_owners",row_identity_nonzero_range_and_threshold_agreement_are_atomic},
        {"wire_domains",wire_flags_ranges_and_extreme_opaque_bytes_keep_their_domains},
        {"atomic",stream_failures_leave_existing_data_and_supplied_thresholds_unchanged},
        {"extended_wire",extended_reader_keeps_old_eight_bytes_and_adds_exactly_seven},
        {"joint_presence",extension_requires_joint_presence_but_directions_are_opaque},
        {"extended_shape",extended_shape_rejects_every_truncation_and_trailing_bytes},
        {"result_thresholds",three_result_thresholds_keep_ties_zero_tail_and_atomic_validation}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& error){++failed;std::cerr<<"FAIL "<<test.first<<": "<<error.what()<<'\n';}
    return failed?1:0;
}
