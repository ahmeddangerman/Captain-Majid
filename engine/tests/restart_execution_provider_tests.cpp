#include "captain/restart_execution_provider.hpp"
#include "captain/match_save.hpp"
#include "captain/shot_content.hpp"
#include <iostream>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
void require(bool value,const char* message) {
    if(!value)throw std::runtime_error(message);
}
template<class F> void rejects(F run) {
    try {run();}catch(const std::invalid_argument&) {return;}
    throw std::runtime_error("Invalid or unrelated restart provider was accepted");
}
struct Pack {
    std::string bytes="CMJSHOTl";
    std::size_t team_offset=0;
    void zeros(unsigned count){bytes.append(count,'\0');}
    void repeat(unsigned count,unsigned value){bytes.append(count,static_cast<char>(value));}
    void byte(unsigned value){repeat(1,value);}
    void word(unsigned value){byte(value&255u);byte(value>>8);}
    void vector(unsigned count,unsigned value=0){word(count);repeat(count,value);}
    void comparison(){byte(17);zeros(6);}
    void field(){zeros(15+5+192);}
};
// Reuse the entirely constructed section layout of field_encounter_content_tests;
// no ROM, private pack, original tables or precomputed content hashes are used.
Pack legacy_pack(unsigned team) {
    Pack p;
    p.zeros(32+35);p.vector(0);p.zeros(11);p.vector(1,35);
    p.word(1);p.zeros(31);p.word(1);p.zeros(8);
    p.field();p.field();p.zeros(4+4+192);
    p.zeros(10);p.vector(256,128);p.word(1);p.byte(17);p.byte(19);p.zeros(4);
    p.byte(17);p.zeros(1+4+8);
    p.zeros(14+36);p.zeros(2+2+4+8);
    p.zeros(128+8+105);p.word(0);p.word(1);p.zeros(4+15+4800);
    p.zeros(14+14+7);p.zeros(3+70+48+68);p.zeros(512+512+192);
    p.zeros(24+10+6+6);p.zeros(3+12+7);
    p.word(1);p.byte(0);p.zeros(2+1+1);
    p.vector(1);p.zeros(32);p.word(1);p.zeros(48);
    p.vector(1);p.word(1);p.repeat(8,60);
    p.repeat(3,1);p.byte(2);p.zeros(8);
    p.zeros(7+5);for(unsigned i=0;i<10;++i){p.byte(17);p.byte(19);}
    p.zeros(4+7);p.zeros(768);p.word(1);p.zeros(48);p.zeros(118);
    p.comparison();p.zeros(1024);
    p.team_offset=p.bytes.size();p.byte(team);p.zeros(663+132+236);
    p.zeros(88);p.repeat(5,1);p.zeros(118+118+6);
    p.zeros(256);p.vector(117);p.word(1);p.zeros(48);
    p.word(118);p.zeros(118);p.comparison();
    p.word(118);p.zeros(118);p.comparison();
    p.repeat(11,1);p.zeros(3);p.comparison();
    p.zeros(121);p.word(1);p.zeros(48);p.comparison();
    p.comparison();p.comparison();
    for(unsigned row=0;row<8;++row)
        for(unsigned id=0;id<22;++id)p.byte(id==0 || id==11?255:0);
    p.zeros(8+4+7);p.comparison();
    p.repeat(2,23);p.zeros(8);
    for(unsigned i=0;i<2;++i){p.byte(17);p.zeros(2);}
    p.zeros(4);p.repeat(3,1);p.byte(1);p.zeros(4);
    for(unsigned id=0;id<22;++id)p.byte(id==0 || id==11?255:0);
    p.zeros(1+9);
    return p;
}
std::string field_extension() {
    Pack p;p.bytes.clear();
    for(unsigned i=0;i<16;++i){p.byte(i%4==3?0:31+i);p.byte(i%4==3?0:71+i);}
    for(unsigned i=0;i<16;++i)p.byte(i%4==3?0:(i&1?127:128));
    for(unsigned defense=0;defense<3;++defense){p.byte(220-defense);p.byte(120-defense);p.byte(60-defense);p.byte(0);}
    p.repeat(4,9);p.repeat(4,2);p.repeat(118,1);
    return p.bytes;
}
std::string restart_extension() {
    Pack p;p.bytes.clear();
    for(unsigned id=1;id<=4;++id)p.byte(id);
    for(unsigned id=1;id<=10;++id)p.repeat(4,id);
    p.byte(0x20);p.byte(0);p.byte(0);p.repeat(4,0x22);
    return p.bytes;
}
struct Fixture {
    Pack l;
    std::string m,n;
    explicit Fixture(unsigned team=4):l(legacy_pack(team)),m(l.bytes) {
        m[7]='m';m+=field_extension();n=m;n[7]='n';n+=restart_extension();
    }
};
void valid_explicit_supplements() {
    for(unsigned team=3;team<=6;++team) {
        const Fixture f(team);
        for(const auto& base:{f.l.bytes,f.m}) {
            const auto original_base=base,original_provider=f.n;
            const auto value=captain::load_restart_execution_provider(base,f.n);
            require(value.selected_team==team,"Selected team was fabricated or restricted to one fixture");
            require(value.restart.throw_in_takers[3]==4 && value.restart.taker_navigation[9][3]==10 &&
                    value.restart.corner_team_flags==0x20 && value.restart.corner_action_choices[2]==0x22,
                    "Verified provider omitted its genuine parsed restart section");
            require(value.base_content_identity==captain::match_content_identity(base,{},{}) &&
                    value.provider_content_identity==captain::match_content_identity(f.n,{},{}),
                    "Provider identities must name the exact separate pack-only content buffers");
            require(value.base_content_identity!=value.provider_content_identity,
                    "Supplemental execution identity was confused with declared legacy content");
            require(base==original_base && f.n==original_provider,"Supplier mutated a caller buffer");
        }
    }
}
void missing_malformed_and_ambiguous_reject() {
    const Fixture f;
    rejects([&]{captain::load_restart_execution_provider({},f.n);});
    rejects([&]{captain::load_restart_execution_provider(f.m,{});});
    rejects([&]{captain::load_restart_execution_provider(f.n,f.n);});
    rejects([&]{captain::load_restart_execution_provider(f.m,f.m);});
    rejects([&]{captain::load_restart_execution_provider(f.l.bytes,f.l.bytes);});
    for(unsigned missing=1;missing<=51;++missing)
        rejects([&]{captain::load_restart_execution_provider(f.m,f.n.substr(0,f.n.size()-missing));});
    rejects([&]{captain::load_restart_execution_provider(f.m,f.n+'\0');});
    rejects([&]{captain::load_restart_execution_provider(f.m+'\0',f.n);});
    rejects([&]{auto bad=f.m;bad[7]='k';captain::load_restart_execution_provider(bad,f.n);});
    rejects([&]{auto bad=f.n;bad[7]='o';captain::load_restart_execution_provider(f.m,bad);});
    rejects([&]{auto bad=f.n;bad.back()=0;captain::load_restart_execution_provider(f.m,bad);});
}
void common_content_and_team_reject() {
    const Fixture f;
    // Both inputs remain valid packs, but their selected-team records disagree.
    const Fixture other_team(5);
    rejects([&]{captain::load_restart_execution_provider(f.m,other_team.n);});
    for(unsigned bad_team:{0u,2u,7u,255u})rejects([&]{
        auto bad=f.n;bad[f.l.team_offset]=static_cast<char>(bad_team);
        captain::load_restart_execution_provider(f.m,bad);
    });
    rejects([&]{auto bad=f.n;bad[8]^=1;captain::load_restart_execution_provider(f.m,bad);});
    // A valid last common goalkeeper-cell byte differs: not a source/team hash check.
    for(const auto& base:{f.l.bytes,f.m})rejects([&]{
        auto bad=f.n;bad[f.l.bytes.size()-1]=1;
        std::istringstream stream(bad);(void)captain::load_shot_content(stream);
        captain::load_restart_execution_provider(base,bad);
    });
    // An m-only positive empty-option fact must also match an m base exactly.
    rejects([&]{auto bad=f.n;bad[f.m.size()-1]=0;
        std::istringstream stream(bad);(void)captain::load_shot_content(stream);
        captain::load_restart_execution_provider(f.m,bad);
    });
    // The provider's new section is supplied data; a different valid selection
    // table is not rejected merely because it differs from one captured fixture.
    auto changed=f.n;changed[f.m.size()]=7;
    require(captain::load_restart_execution_provider(f.m,changed).restart.throw_in_takers[0]==7,
            "Supplier hardcoded one provider extension instead of validating supplied content");
}
void foul_region_parser() {
    const Fixture f;
    auto bytes=f.n;bytes[7]='o';
    const std::string tail{char(2),char(1),char(0),char(0),char(1),char(168),char(180),char(168),char(239)};
    bytes+=tail;
    std::istringstream input(bytes);const auto parsed=captain::load_shot_content(input);
    require(parsed.boundary_restart && parsed.boundary_foul_regions &&
            parsed.boundary_foul_regions->cells[0]==std::vector<std::uint8_t>{168,180} &&
            parsed.boundary_foul_regions->cells[1]==std::vector<std::uint8_t>{168} &&
            parsed.boundary_foul_regions->cells[2].empty() &&
            parsed.boundary_foul_regions->cells[4]==std::vector<std::uint8_t>{239},
            "New foul region provider must preserve five lengths and ordered cell lists");
    std::istringstream old(f.n);require(!captain::load_shot_content(old).boundary_foul_regions,
            "Old n format must not fabricate missing foul regions");
    const auto invalid=[&](const std::string& data){rejects([&]{std::istringstream stream(data);captain::load_shot_content(stream);});};
    for(std::size_t missing=1;missing<=tail.size();++missing)invalid(bytes.substr(0,bytes.size()-missing));
    invalid(bytes+'\0');
    auto bad=bytes;bad[f.n.size()+5]=static_cast<char>(240);invalid(bad);
    bad=bytes;bad[f.n.size()]=static_cast<char>(241);invalid(bad);
}
std::string goal_foul_pack() {
    const Fixture f;
    auto bytes=f.n;bytes[7]='p';bytes.append(5,'\0');
    Pack tail;tail.bytes.clear();
    for(auto value:{200u,100u,0u,190u,90u,0u})tail.byte(value);
    for(unsigned i=0;i<3;++i){tail.byte(i+1);tail.byte(255);tail.byte(255);}
    tail.repeat(12,255);
    for(unsigned i=0;i<3;++i)tail.byte(23+i);
    tail.repeat(12,254);tail.byte(1);tail.byte(255);
    require(tail.bytes.size()==44,"Synthetic goal-foul section must have44 typed bytes");
    bytes+=tail.bytes;
    return bytes;
}
void goal_foul_parser() {
    const auto bytes=goal_foul_pack();
    std::istringstream input(bytes);const auto parsed=captain::load_shot_content(input);
    require(parsed.goal_foul && parsed.boundary_foul_regions && parsed.boundary_restart &&
            parsed.goal_foul->attack_skill_selectors[2][0]==3 &&
            parsed.goal_foul->attack_moves[1].cost_high_flags==255 &&
            parsed.goal_foul->keeper_skill_selectors[2]==25 &&
            parsed.goal_foul->keeper_moves[0].effect==254 &&
            parsed.goal_foul->comparison_variation[1]==255,
            "Goal-foul parser must retain separate physical action7..9 content");
    auto old=bytes.substr(0,bytes.size()-44);old[7]='o';
    std::istringstream previous(old);require(!captain::load_shot_content(previous).goal_foul,
            "Old O region provider must not fabricate goal-foul action content");
    const auto invalid=[&](const std::string& data){rejects([&]{std::istringstream stream(data);captain::load_shot_content(stream);});};
    for(std::size_t missing=1;missing<=44;++missing)invalid(bytes.substr(0,bytes.size()-missing));
    invalid(bytes+'\0');
    const auto start=bytes.size()-44;
    for(const auto offset:{2u,6u,7u,27u,42u}) {
        auto bad=bytes;bad[start+offset]=offset==2?1:0;
        invalid(bad);
    }
}
void foul_wall_parser() {
    const auto previous=goal_foul_pack();
    auto bytes=previous;bytes[7]='q';
    const std::string tail{char(9),char(250),char(240),char(150),char(100),char(0),char(0),char(255)};
    bytes+=tail;
    std::istringstream input(bytes);const auto parsed=captain::load_shot_content(input);
    require(parsed.boundary_foul_wall && parsed.goal_foul &&
            parsed.boundary_foul_wall->comparison_variation==std::array<std::uint8_t,2>{9,250} &&
            parsed.goal_foul->comparison_variation==std::array<std::uint8_t,2>{1,255} &&
            parsed.boundary_foul_wall->thresholds==std::array<std::uint8_t,4>{240,150,100,0} &&
            parsed.goal_foul_menu && parsed.goal_foul_menu->away_background==0 && parsed.goal_foul_menu->away_title==255,
            "Q wall provider must retain its distinct A10 pair, never alias goal-foul A9");
    std::istringstream old(previous);const auto old_content=captain::load_shot_content(old);
    require(!old_content.boundary_foul_wall && !old_content.goal_foul_menu,
            "Old p pack fabricated foul-wall or away menu content");
    const auto invalid=[&](const std::string& data){rejects([&]{std::istringstream stream(data);captain::load_shot_content(stream);});};
    for(std::size_t missing=1;missing<=8;++missing)invalid(bytes.substr(0,bytes.size()-missing));
    invalid(bytes+'\0');
    auto bad=bytes;bad[previous.size()]=0;invalid(bad);
    bad=bytes;bad[previous.size()+5]=1;invalid(bad);
    bad=bytes;bad[previous.size()+3]=static_cast<char>(250);invalid(bad);
}
std::string read_private_file(const char* name) {
    std::ifstream input(name,std::ios::binary);
    if(!input)throw std::runtime_error("Cannot open supplied provider test file");
    std::string bytes{std::istreambuf_iterator<char>(input),{}};
    if(input.bad())throw std::runtime_error("Cannot read supplied provider test file");
    return bytes;
}
}

int main(int argc,char** argv) try {
    const auto identity=[](const auto& bytes){for(auto byte:bytes)
        std::cout<<std::hex<<std::setfill('0')<<std::setw(2)<<unsigned(byte);std::cout<<std::dec;};
    if(argc==3 && std::string(argv[1])=="--private-content") {
        const auto bytes=read_private_file(argv[2]);std::istringstream input(bytes);
        const auto content=captain::load_shot_content(input);
        std::cout<<"selected_team "<<(content.ai_keeper_choice?unsigned(content.ai_keeper_choice->team_id):0)
                 <<"\nrestart "<<bool(content.boundary_restart)
                 <<"\nfoul_regions "<<bool(content.boundary_foul_regions)
                 <<"\ngoal_foul "<<bool(content.goal_foul)
                 <<"\nfoul_wall "<<bool(content.boundary_foul_wall)
                 <<"\ngoal_foul_menu "<<bool(content.goal_foul_menu)<<"\ncontent_identity ";
        identity(captain::match_content_identity(bytes,{},{}));std::cout<<'\n';return 0;
    }
    if(argc==4 && std::string(argv[1])=="--private") {
        const auto base=read_private_file(argv[2]),provider=read_private_file(argv[3]);
        const auto value=captain::load_restart_execution_provider(base,provider);
        std::cout<<"selected_team "<<unsigned(value.selected_team)<<"\nbase_content_identity ";identity(value.base_content_identity);
        std::cout<<"\nprovider_content_identity ";identity(value.provider_content_identity);std::cout<<'\n';
        return 0;
    }
    if(argc!=1)throw std::invalid_argument("Usage: restart-execution-provider-tests [--private BASE_PACK PROVIDER_PACK | --private-content PACK]");
    valid_explicit_supplements();
    missing_malformed_and_ambiguous_reject();
    common_content_and_team_reject();
    foul_region_parser();
    goal_foul_parser();
    foul_wall_parser();
    std::cout<<"Restart execution provider checks passed\n";
    return 0;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';return 1;
}
