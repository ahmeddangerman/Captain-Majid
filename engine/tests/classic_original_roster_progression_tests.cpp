#include "captain/classic_original_roster_progression.hpp"
#include "captain/shot_content.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using namespace captain;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F> void rejects(F operation) {
    bool rejected=false;try{operation();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Malformed consumed level input was accepted");
}
struct Fixture {
    ClassicOriginalLevelPlayers players{};ExperienceState xp{};
    ExperienceContent content{};ClassicLevelProgressionContent levels{};
    Fixture() {
        for(unsigned n=0;n<64;++n)levels.thresholds[n]=static_cast<std::uint16_t>(n*100u);
        content.campaign_offsets={0,10,20};
        for(auto& player:players)player={1,0};
    }
    ClassicOriginalRosterProgression apply(std::optional<std::uint16_t> alias={})const {
        return apply_classic_original_roster_levels(players,xp,content,levels,alias);
    }
};
void campaign_mapping_ignores_the_reward_nibble() {
    Fixture f;f.xp.campaign=2;f.content.player_mappings[21]=0xF2;f.xp.totals[2]=700;
    const auto out=f.apply();
    for(unsigned n=0;n<11;++n)require(out.players[n].level==7,"A611 used the wrong campaign or reward nibble");
    require(f.xp.campaign==2 && f.players[0].level==0,"Level application mutated its inputs");
}
void equality_increase_decrease_and_order_are_distinct() {
    Fixture f;f.players[0]={1,0};f.players[1]={2,255};f.players[2]={3,5};
    for(unsigned n=3;n<21;++n)f.players[n]={4,0};
    f.content.player_mappings[1]=1;f.content.player_mappings[2]=2;f.content.player_mappings[3]=3;
    f.xp.totals[1]=600;f.xp.totals[2]=300;f.xp.totals[3]=500;
    const auto out=f.apply();require(out.players[0].level==6 && out.players[1].level==3 &&
        out.players[2].level==5 && out.changed_types==std::vector<std::uint8_t>{1,2},
        "A611 changed equality, failed a decrease or reordered changed raw types");
}
void reserves_follow_the_original_stage_comparison() {
    Fixture f;f.content.player_mappings[1]=1;f.xp.totals[1]=500;
    for(const auto stage:{0u,15u,16u,17u,33u,34u,255u}) {
        f.xp.opponent_stage=static_cast<std::uint8_t>(stage);const auto out=f.apply();
        require(out.changed_types.size()==(stage<16?11u:21u),"Reserve processing inferred a campaign partition");
        for(unsigned n=0;n<21;++n)require(out.players[n].level==(n<11 || stage>=16?5:0),
            "Reserve comparison changed an inactive record");
    }
    f.xp.opponent_stage=0;for(unsigned n=11;n<21;++n)f.players[n]={250,255};
    const auto ignored=f.apply();require(ignored.players[20].type==250 && ignored.players[20].level==255,
        "Inactive reserve data was consumed");
}
void mapping_addition_wraps_before_provider_bounds() {
    Fixture f;f.content.campaign_offsets[0]=1;f.players[0]={255,0};
    f.content.player_mappings[0]=4;f.xp.totals[4]=400;
    require(f.apply().players[0].level==4,"Mapping addition did not retain original byte wrap");
}
void physical_alias_requires_explicit_knownness_including_zero() {
    Fixture f;f.content.player_mappings[1]=10;f.xp.totals[10]=6300;
    rejects([&]{(void)f.apply();});
    require(f.apply(std::uint16_t{0}).players[0].level==0,"Known-zero physical alias was replaced by old XP history");
    require(f.apply(std::uint16_t{6300}).players[0].level==63,"Explicit physical alias was not consumed");
    f.content.player_mappings[1]=0;require(f.apply().players[0].level==0,
        "Unused physical alias was unnecessarily required");
}
void invalid_consumed_inputs_reject_without_partial_input_changes() {
    Fixture f;f.players[0].level=255;const auto before=f.players;
    f.xp.campaign=3;rejects([&]{(void)f.apply();});f.xp.campaign=0;
    f.players[10].type=70;rejects([&]{(void)f.apply();});f.players[10]=before[10];
    f.content.player_mappings[1]=11;rejects([&]{(void)f.apply();});f.content.player_mappings[1]=0;
    f.levels.thresholds[4]=f.levels.thresholds[3];rejects([&]{(void)f.apply();});
    for(unsigned n=0;n<21;++n)require(f.players[n].type==before[n].type && f.players[n].level==before[n].level,
        "Rejected level operation changed caller records");
}
void changed_type_list_keeps_duplicates_in_processing_order() {
    Fixture f;f.xp.opponent_stage=16;f.content.player_mappings[1]=1;f.xp.totals[1]=200;
    const auto out=f.apply();require(out.changed_types==std::vector<std::uint8_t>(21,1),
        "A611 incorrectly deduplicated changed player types");
}
unsigned number(std::istream& input,unsigned maximum) {
    std::string token;if(!(input>>token) || token.empty() || token.size()>10)
        throw std::invalid_argument("Missing or oversized roster input number");
    unsigned value=0;
    for(const auto character:token) {
        if(character<'0' || character>'9')throw std::invalid_argument("Invalid roster input number");
        const auto digit=static_cast<unsigned>(character-'0');
        if(digit>maximum || value>(maximum-digit)/10u)
            throw std::invalid_argument("Roster input number exceeds its physical width");
        value=value*10u+digit;
    }
    return value;
}
int roster_batch(const char* path) {
    std::ifstream source(path,std::ios::binary);if(!source)throw std::invalid_argument("Unable to open roster content pack");
    const auto content=load_shot_content(source);
    if(!content.experience || !content.classic_progression)
        throw std::invalid_argument("Original roster batch requires explicit XP and progression providers");
    std::string line;unsigned rows=0;
    while(std::getline(std::cin,line)) {
        std::istringstream input(line);std::string tag;input>>tag;
        if(tag!="ROSTER1")throw std::invalid_argument("Unsupported roster observation format");
        ExperienceState xp{};xp.campaign=static_cast<std::uint8_t>(number(input,255));
        xp.opponent_stage=static_cast<std::uint8_t>(number(input,255));
        const auto alias_known=number(input,1),alias_value=number(input,65535);
        if(!alias_known && alias_value)throw std::invalid_argument("Absent roster alias has a value");
        for(unsigned n=0;n<10;++n)xp.totals[n]=static_cast<std::uint16_t>(number(input,65535));
        ClassicOriginalLevelPlayers players{};
        for(auto& player:players) {
            player.type=static_cast<std::uint8_t>(number(input,255));
            player.level=static_cast<std::uint8_t>(number(input,255));
        }
        if(input>>tag)throw std::invalid_argument("Trailing roster observation fields");
        const auto alias=alias_known?std::optional<std::uint16_t>{static_cast<std::uint16_t>(alias_value)}:std::nullopt;
        const auto result=apply_classic_original_roster_levels(players,xp,*content.experience,
            content.classic_progression->levels,alias);
        std::cout<<"LEVELS1";
        for(const auto& player:result.players)std::cout<<' '<<unsigned(player.level);
        std::cout<<' '<<result.changed_types.size();
        for(const auto type:result.changed_types)std::cout<<' '<<unsigned(type);
        std::cout<<'\n';++rows;
    }
    if(std::cin.bad() || !rows)throw std::invalid_argument("Empty or unreadable roster observations");
    return 0;
}
}
int main(int argc,char** argv) {
    if(argc!=1) {
        try {
            if(argc!=3 || std::string(argv[1])!="--roster-batch")
                throw std::invalid_argument("Usage: classic-original-roster-progression-tests [--roster-batch PACK]");
            return roster_batch(argv[2]);
        }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    unsigned failed=0;const auto run=[&](const char* name,auto test) {
        try{test();std::cout<<"PASS "<<name<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<name<<": "<<e.what()<<'\n';}
    };
    run("campaign_slots",campaign_mapping_ignores_the_reward_nibble);
    run("ordered_changes",equality_increase_decrease_and_order_are_distinct);
    run("reserve_gating",reserves_follow_the_original_stage_comparison);
    run("byte_wrap",mapping_addition_wraps_before_provider_bounds);
    run("alias_knownness",physical_alias_requires_explicit_knownness_including_zero);
    run("invalid_atomic",invalid_consumed_inputs_reject_without_partial_input_changes);
    run("duplicate_types",changed_type_list_keeps_duplicates_in_processing_order);
    return failed?1:0;
}
