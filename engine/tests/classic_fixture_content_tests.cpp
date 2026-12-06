#include "captain/classic_fixture_content.hpp"
#include "captain/memory_arena.hpp"
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {
using namespace captain;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F>void rejects(F run) {
    bool failed=false;try{run();}catch(const std::invalid_argument&){failed=true;}
    require(failed,"Missing or contradictory fixture view was accepted");
}
ShotContent fixture() {
    ShotContent data{};auto catalog=std::make_shared<ClassicFixtureCatalog>();
    for(unsigned i=0;i<46;++i)catalog->home_seeds[i]=1;
    catalog->home_seeds[11]=0;catalog->home_seeds[23]=1;catalog->home_seeds[45]=3;
    catalog->team_records[0]=std::vector<std::uint8_t>{0,0,35,36,37,38,160,0,1,15};
    catalog->team_records[1]=std::vector<std::uint8_t>{3,0,39,40,41,42,144,1,2,9,62,10,63,15};
    data.classic_fixtures=catalog;auto keeper=std::make_shared<AiKeeperContent>();keeper->team_id=3;
    data.ai_keeper_choice=keeper;data.field_players.team_types=*catalog->team_records[0];
    data.goalkeepers.team_types=data.field_players.team_types;
    data.field_players.alternate.resize(221);data.goalkeepers.alternate.resize(221);
    for(auto& offset:data.field_players.generic_slot_offsets)offset=3;
    data.field_players.generic_slot_offsets[0]=2;data.goalkeepers.generic_slot_offsets=data.field_players.generic_slot_offsets;
    data.ai_field_choice=AiFieldChoiceContent{};data.ai_field_choice->rows.resize(2);
    data.ai_field_choice->rows[0].fill(0x33);data.ai_field_choice->rows[1].fill(0x44);
    auto restarts=std::make_shared<ClassicFixtureRestartRows>();
    restarts->action_rows[0].fill(0x11);restarts->action_rows[1].fill(0x22);
    restarts->recipient_rows[2].fill(0x54);data.classic_fixture_restarts=restarts;
    data.boundary_restart=BoundaryRestartContent{};auto& b=*data.boundary_restart;
    b.throw_in_takers.fill(1);for(auto& row:b.taker_navigation)row.fill(1);
    b.corner_team_flags=160;b.corner_action_row=0;b.corner_recipient_row=1;b.corner_action_choices.fill(0x11);
    data.ai_area_choice=AiAreaChoiceContent{};data.ai_area_choice->recipient_rows.resize(2);
    data.selected_classic_stage=std::uint8_t{0};return data;
}
void all_selected_views_change_as_one_operation() {
    const auto data=std::make_unique<ShotContent>(fixture());
    const auto next=std::make_unique<ShotContent>(select_classic_fixture_content(*data,1));
    const auto& record=*data->classic_fixtures->team_records[1];
    require(next->selected_classic_stage==1 && next->field_players.team_types==record && next->goalkeepers.team_types==record &&
        next->ai_keeper_choice->team_id==4 && next->ai_keeper_choice!=data->ai_keeper_choice &&
        next->boundary_restart->corner_team_flags==144 && next->boundary_restart->corner_action_row==1 &&
        next->boundary_restart->corner_recipient_row==2 && next->boundary_restart->corner_action_choices==
            std::array<std::uint8_t,4>{0x22,0x22,0x22,0x22},"Fixture selection left an old team-specific view active");
    require(next->ai_area_choice->recipient_rows.size()==48 && next->ai_area_choice->recipient_rows[2]==
        data->classic_fixture_restarts->recipient_rows[2],"Corner recipient selection retained a profile-bounded row pool");
    require(data->ai_keeper_choice->team_id==3 && data->selected_classic_stage==0 &&
        data->field_players.team_types!=next->field_players.team_types && data->boundary_restart->corner_action_row==0,
        "Selecting a fixture mutated the immutable source provider");
}
void named_and_generic_namespaces_remain_distinct() {
    const auto data=std::make_unique<ShotContent>(fixture());
    const auto next=std::make_unique<ShotContent>(select_classic_fixture_content(*data,1));
    const auto generic=resolve_player_profile_reference({12,0,0,0,5},next->field_players);
    const auto keeper=resolve_player_profile_reference({11,0,0,0,5},next->goalkeepers);
    require(generic.effective_type==40 && keeper.effective_type==39 && next->field_players.team_types.at(9)==9 &&
        next->field_players.team_types.at(10)==62,"Selected team record normalized raw generic types or named slot order");
}
void missing_stage_or_consumed_row_rejects_atomically() {
    const auto data=std::make_unique<ShotContent>(fixture());
    rejects([&]{(void)select_classic_fixture_content(*data,2);});
    auto bad=std::make_unique<ShotContent>();
    for(unsigned n=0;n<5;++n) {
        *bad=*data;
        if(n==0)bad->classic_fixtures.reset();
        if(n==1)bad->ai_keeper_choice.reset();
        if(n==2)bad->boundary_restart.reset();
        if(n==3)bad->classic_fixture_restarts.reset();
        if(n==4)bad->ai_area_choice.reset();
        rejects([&]{(void)select_classic_fixture_content(*bad,1);});
        require(data->ai_keeper_choice->team_id==3 && data->boundary_restart->corner_action_row==0,
            "Rejected fixture selection changed the original provider");
    }
}
void restart_pool_reader_is_bounded_and_preserves_unselected_raw_rows() {
    std::string wire(512,static_cast<char>(255));wire.push_back(static_cast<char>(0xaa));
    std::istringstream in(wire,std::ios::binary);const auto pool=read_classic_fixture_restart_rows(in);
    require(pool.action_rows[31][3]==255 && pool.recipient_rows[47][7]==255 && in.get()==0xaa,
        "Raw unselected corner rows were normalized or read beyond their section");
    for(unsigned size=0;size<512;++size)rejects([&]{std::istringstream short_input(wire.substr(0,size),std::ios::binary);
        (void)read_classic_fixture_restart_rows(short_input);});
    auto bad=std::make_unique<ShotContent>(fixture());auto pool_copy=std::make_shared<ClassicFixtureRestartRows>(*bad->classic_fixture_restarts);
    pool_copy->action_rows[1][0]=0;bad->classic_fixture_restarts=pool_copy;
    rejects([&]{(void)select_classic_fixture_content(*bad,1);});
}
void shared_global_data_and_consistent_base_identity_survive() {
    const auto data=std::make_unique<ShotContent>(fixture());
    const auto next=std::make_unique<ShotContent>(select_classic_fixture_content(*data,0));
    require(next->source_payload_sha256==data->source_payload_sha256 && next->classic_fixtures==data->classic_fixtures &&
        next->field_players.ordinary==data->field_players.ordinary && next->field_players.generic_slot_offsets==data->field_players.generic_slot_offsets &&
        next->ai_field_choice->rows==data->ai_field_choice->rows,"Fixture selection altered global tables or provider identity");
}
void into_atomicity_and_arena_stage_cache_hit() {
    const auto data=std::make_unique<ShotContent>(fixture());
    const auto out=std::make_unique<ShotContent>(fixture());
    select_classic_fixture_content_into(*data,1,*out);
    require(out->selected_classic_stage==1 && out->ai_keeper_choice->team_id==4,"select_classic_fixture_content_into failed");
    rejects([&]{select_classic_fixture_content_into(*data,2,*out);});
    require(out->selected_classic_stage==1 && out->ai_keeper_choice->team_id==4,"Failed select_classic_fixture_content_into mutated out");
    select_classic_fixture_content_into(*out,0,*out);
    require(out->selected_classic_stage==0 && out->ai_keeper_choice->team_id==3 && out->boundary_restart->corner_action_row==0,
        "In-place select_classic_fixture_content_into failed");

    auto template_content=std::make_unique<MatchContent>();
    template_content->data=*data;
    MatchPersistentArena persistent(256u*1024u);
    require(persistent.build_stage_slice_cache(*template_content)!=nullptr,"Slice cache build failed");
    auto stage_content=std::make_unique<MatchContent>();
    require(persistent.populate_stage_match_content(1,*template_content,*stage_content),
        "populate_stage_match_content failed on full fixture providers");
    require(stage_content->data && stage_content->data->selected_classic_stage==1 &&
        stage_content->data->ai_keeper_choice && stage_content->data->ai_keeper_choice->team_id==4 &&
        stage_content->data->field_players.team_types==*data->classic_fixtures->team_records[1] &&
        stage_content->data->goalkeepers.team_types==*data->classic_fixtures->team_records[1] &&
        stage_content->data->boundary_restart->corner_action_row==1 &&
        stage_content->data->ai_area_choice->recipient_rows[2]==data->classic_fixture_restarts->recipient_rows[2],
        "populate_stage_match_content did not select full fixture views");
    require(!persistent.populate_stage_match_content(2,*template_content,*stage_content) &&
        stage_content->data->selected_classic_stage==1,"Missing stage mutated prior stage content");
    require(template_content->data->selected_classic_stage==0 && template_content->data->ai_keeper_choice->team_id==3,
        "populate_stage_match_content mutated template_content");
}
void private_pack(const char* name) {
    std::ifstream input(name,std::ios::binary);const auto data=std::make_unique<ShotContent>(load_shot_content(input));
    require(data->classic_fixtures && data->classic_result_routes && data->classic_progression,"Private W pack lacks a typed suffix");
    auto selected=std::make_unique<ShotContent>();
    for(unsigned stage=0;stage<34;++stage)if(data->classic_fixtures->team_records[stage]) {
        *selected=select_classic_fixture_content(*data,static_cast<std::uint8_t>(stage));
        require(selected->ai_keeper_choice->team_id==stage+3 && selected->field_players.team_types==*data->classic_fixtures->team_records[stage] &&
            selected->goalkeepers.team_types==selected->field_players.team_types,"Private pack selected conflicting team views");
    }
    std::cout<<"PASS private fixture views\n";
}
}
int main(int argc,char** argv) {
    if(argc==3 && std::string(argv[1])=="--private-pack")try{private_pack(argv[2]);return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    if(argc!=1)return 2;
    const std::pair<const char*,void(*)()> tests[]={
        {"atomic_views",all_selected_views_change_as_one_operation},{"namespaces",named_and_generic_namespaces_remain_distinct},
        {"missing",missing_stage_or_consumed_row_rejects_atomically},{"global_data",shared_global_data_and_consistent_base_identity_survive},
        {"restart_rows",restart_pool_reader_is_bounded_and_preserves_unselected_raw_rows},
        {"into_arena_cache",into_atomicity_and_arena_stage_cache_hit}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
