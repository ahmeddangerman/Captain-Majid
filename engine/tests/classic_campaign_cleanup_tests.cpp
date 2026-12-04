#include "captain/classic_campaign_cleanup.hpp"
#include <array>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
template<class F> void rejects(F run) {
    bool rejected=false;try{run();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Invalid consumed cleanup observation was accepted");
}
void campaigns_zero_and_one_preserve_all_flag_bytes() {
    for(const auto campaign:{std::uint8_t{0},std::uint8_t{1}})for(unsigned flag=0;flag<256;++flag) {
        const auto actual=static_cast<std::uint8_t>(flag);
        require(resolve_classic_campaign_cleanup_flag(campaign,actual,{})==actual,
            "Early-return campaign cleared or normalized an unchanged44D byte");
    }
}
void early_return_preserves_unknown_flag_without_stamina() {
    for(const auto campaign:{std::uint8_t{0},std::uint8_t{1}}) {
        require(!resolve_classic_campaign_cleanup_flag(campaign,{},{}),
            "Unknown unchanged44D became a fabricated zero");
        require(!resolve_classic_campaign_cleanup_flag(campaign,{},std::uint16_t{65535}),
            "Unused stamina created flag knowledge on an early-return campaign");
        require(resolve_classic_campaign_cleanup_flag(campaign,std::uint8_t{128},std::uint16_t{0})==128,
            "Early-return campaign consumed stamina or cleared a nonzero flag");
    }
}
void campaign_two_clears_each_nonzero_flag() {
    for(unsigned flag=1;flag<256;++flag)for(const auto stamina:{std::uint16_t{0},std::uint16_t{100},std::uint16_t{65535}})
        require(resolve_classic_campaign_cleanup_flag(2,static_cast<std::uint8_t>(flag),stamina)==0,
            "Nonzero44D did not produce its actual known-zero store");
}
void zero_flag_uses_wrapped_word_subtraction_and_sign_bit() {
    struct Row {std::uint16_t stamina;std::uint8_t expected;};
    const Row rows[]={{0,1},{1,1},{99,1},{100,0},{101,0},{32767,0},{32768,0},{32867,0},{32868,1},{65535,1}};
    for(const auto& row:rows)require(resolve_classic_campaign_cleanup_flag(2,std::uint8_t{0},row.stamina)==row.expected,
        "Cleanup used an unsigned threshold or mathematical negative instead of the wrapped result sign");
    for(unsigned stamina=0;stamina<65536;++stamina) {
        const auto expected=static_cast<std::uint8_t>(stamina<100 || stamina>=32868?1:0);
        require(resolve_classic_campaign_cleanup_flag(2,std::uint8_t{0},static_cast<std::uint16_t>(stamina))==expected,
            "Cleanup differs at a full-word arithmetic boundary");
    }
}
void campaign_two_rejects_missing_observations_without_defaults() {
    require(resolve_classic_campaign_cleanup_flag(2,std::uint8_t{0},std::uint16_t{0})==1,
        "Known zero stamina was treated as unknown");
    rejects([]{(void)resolve_classic_campaign_cleanup_flag(2,{},{});});
    rejects([]{(void)resolve_classic_campaign_cleanup_flag(2,{},std::uint16_t{100});});
    rejects([]{(void)resolve_classic_campaign_cleanup_flag(2,std::uint8_t{0},{});});
    rejects([]{(void)resolve_classic_campaign_cleanup_flag(2,std::uint8_t{255},{});});
}
void campaign_domain_is_exact_and_rejected_inputs_stay_unchanged() {
    const std::optional<std::uint8_t> flag{std::uint8_t{0}};
    const std::optional<std::uint16_t> stamina{std::uint16_t{32868}};
    require(resolve_classic_campaign_cleanup_flag(2,flag,stamina)==1,"Valid campaign2 fixture failed");
    for(unsigned campaign=3;campaign<256;++campaign)
        rejects([&]{(void)resolve_classic_campaign_cleanup_flag(static_cast<std::uint8_t>(campaign),flag,stamina);});
    require(flag==0 && stamina==32868,"Rejected cleanup operation mutated its observed inputs");
}
unsigned number(std::istream& in,unsigned maximum=255) {
    unsigned value=0;require(bool(in>>value) && value<=maximum,"Malformed private cleanup number");return value;
}
void token(std::istream& in,const char* expected) {
    std::string actual;require(bool(in>>actual) && actual==expected,"Malformed private cleanup structure");
}
void private_observations(const char* filename) {
    std::ifstream in(filename);require(bool(in),"Cannot read private cleanup observations");
    token(in,"CMJCAMPAIGNCLEANUP1");const auto count=number(in,100000);require(count>0,"Private cleanup scope is empty");
    for(unsigned i=0;i<count;++i) {
        token(in,"F");const auto campaign=static_cast<std::uint8_t>(number(in));
        const auto flag_known=number(in,1);const auto flag=static_cast<std::uint8_t>(number(in));
        const auto stamina_known=number(in,1);const auto stamina=static_cast<std::uint16_t>(number(in,65535));
        const auto expected_known=number(in,1);const auto expected=static_cast<std::uint8_t>(number(in));
        const auto result=resolve_classic_campaign_cleanup_flag(campaign,
            flag_known?std::optional<std::uint8_t>{flag}:std::nullopt,
            stamina_known?std::optional<std::uint16_t>{stamina}:std::nullopt);
        require(result==(expected_known?std::optional<std::uint8_t>{expected}:std::nullopt),
            "Private original cleanup flag differs");
    }
    token(in,"END");std::string extra;require(!(in>>extra),"Trailing private cleanup observations");
    std::cout<<"PASS private cleanup="<<count<<'\n';
}
}
int main(int argc,char** argv) {
    const std::pair<const char*,void(*)()> tests[]={
        {"preserve",campaigns_zero_and_one_preserve_all_flag_bytes},
        {"unknown",early_return_preserves_unknown_flag_without_stamina},
        {"clear_nonzero",campaign_two_clears_each_nonzero_flag},
        {"word_sign",zero_flag_uses_wrapped_word_subtraction_and_sign_bit},
        {"missing",campaign_two_rejects_missing_observations_without_defaults},
        {"domain",campaign_domain_is_exact_and_rejected_inputs_stay_unchanged}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& error){++failed;std::cerr<<"FAIL "<<test.first<<": "<<error.what()<<'\n';}
    if(failed)return 1;
    try {
        if(argc==3 && std::string(argv[1])=="--private-observations")private_observations(argv[2]);
        else if(argc!=1)throw std::invalid_argument("Expected --private-observations FILE");
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
    return 0;
}
