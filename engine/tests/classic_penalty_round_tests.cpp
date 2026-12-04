#include "captain/classic_penalty_round.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
template<class F> void rejects(F run) {
    bool rejected=false;try{run();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Malformed penalty round was accepted");
}
bool same(const ClassicPenaltyRoundState& a,const ClassicPenaltyRoundState& b) {
    return a.counter616==b.counter616 && a.current_side==b.current_side && a.goals610==b.goals610;
}
struct Fixture {
    FieldPlayerProfiles field{};
    GoalkeeperProfiles keepers{};
    std::array<std::uint8_t,192> curve{};
    GoalFoulContent content{};
    Fixture() {
        field.ordinary.fill(0);field.skills.resize(1);field.skills[0].fill(16);
        keepers.ordinary.fill(0);keepers.skills.resize(1);keepers.skills[0].fill(16);
        curve.fill(64);curve[116]=192;
        content.opponent_thresholds={{{200,100,0},{180,80,0}}};
        content.attack_skill_selectors={{{1,255,255},{2,255,255},{3,255,255}}};
        content.attack_moves={{{1,0,20,8},{2,0,30,16},{3,0,40,24}}};
        content.keeper_skill_selectors={23,24,25};
        content.keeper_moves={{{4,100,40,0},{5,100,50,0},{6,100,60,0}}};
        content.comparison_variation={1,128};
    }
};
ClassicPenaltyDuelInput duel(std::uint8_t side=0) {
    ClassicPenaltyDuelInput input{};
    input.side=side;input.attacker={static_cast<std::uint8_t>(side+2),4,144,1,0};
    input.keeper={static_cast<std::uint8_t>(side^11u),4,144,1,0};
    input.attack_action=7;input.defense_action=7;return input;
}
ClassicPenaltyDuelResult resolve(const Fixture& f,const ClassicPenaltyDuelInput& input) {
    return resolve_classic_penalty_duel(input,f.field,f.keepers,f.curve,f.content);
}
void duel_prepares_attacker_once_and_keeper_without_energy() {
    const Fixture f;const auto input=duel();const auto out=resolve(f,input);
    require(out.attack.energy.stamina==380 && out.attack.energy.cost==20 &&
        out.attack.action_power.power==64 && out.attack.action_power.subtype==128,
        "9509 duplicated attacker energy or used an ordinary directional duel");
    require(out.keeper.stamina_cost==40 && out.keeper.base_strength==192 &&
        out.comparison.keeper_power==192 && out.comparison.strength==96 && out.comparison.score==128 &&
        out.comparison.result==1,"9524 keeper stats or9533 prepared comparison changed");
    require(input.attacker.flags==144 && input.attacker.alternate_type==1 &&
        input.keeper.flags==144 && input.keeper.alternate_type==1,"Duel mutated input records");
    const auto away=resolve(f,duel(11));
    require(away.attack.energy.stamina==400 && away.keeper.stamina_cost==40,
        "AI attacker or keeper incurred an invented energy debit");
}
void duel_uses_current_compare_rng_and_physical_actions() {
    const Fixture f;auto input=duel();input.defense_action=9;
    require(resolve(f,input).comparison.result==2,"Mismatched physical actions lost the E2<31 result2 branch");
    input.comparison_random={31,0};const auto current=resolve(f,input);
    require(current.comparison.result==0 && current.attack.action_power.power==64 &&
        current.keeper.stamina_cost==60,"Duel reused preparation RNG or lost the final keeper cost scratch");
    input.attack_action=8;input.comparison_random={0,0};
    require(resolve(f,input).comparison.result==0 && resolve(f,input).attack.energy.stamina==370,
        "Physical action8 was mapped to a provisional direction or its own row was lost");
    input.comparison_random={0,248};input.keeper_timer=10;input.retained_distance62b=20;input.keeper_penalty=7;
    const auto critical=resolve(f,input);
    require(critical.comparison.critical && critical.comparison.subtype==128 &&
        critical.comparison.score==55,"Current keeper critical/bonus/distance inputs were discarded");
}
void result_credit_is_goal_only_and_wraps_one_byte() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        const ClassicPenaltyRoundState source{7,side,{255,255}};const auto original=source;
        for(const auto code:{std::uint8_t{1},std::uint8_t{2}})
            require(same(credit_classic_penalty_result(source,code),source),"A missed kick changed the tally/counter/side");
        const auto scored=credit_classic_penalty_result(source,0);
        require(scored.counter616==7 && scored.current_side==side &&
            scored.goals610==(side?std::array<std::uint8_t,2>{255,0}:std::array<std::uint8_t,2>{0,255}),
            "Goal credit saturated, touched both teams, or advanced the next kick early");
        require(same(source,original),"Result credit modified the source tally");
    }
}
void old_counter_and_parity_own_early_finish_and_side_flip() {
    struct Row{std::uint8_t counter,home,away,bound;bool continues;};
    constexpr Row rows[]={{0,0,5,6,true},{0,0,6,6,false},{1,0,5,5,false},
        {2,4,0,5,true},{3,4,0,4,false},{6,3,0,3,false},{7,1,0,2,true},
        {8,1,0,2,true},{9,1,0,1,false},{9,3,3,1,true},{10,6,4,2,false},
        {254,1,0,2,true},{255,4,4,1,true},{255,255,0,1,false}};
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto& row:rows) {
        const ClassicPenaltyRoundState source{row.counter,side,{row.home,row.away}};const auto original=source;
        const auto out=advance_classic_penalty_round(source);
        require(out.state.counter616==static_cast<std::uint8_t>(unsigned(row.counter)+1) &&
            out.remaining_bound3a==row.bound && out.continues==row.continues,
            "965A used incremented616, lost parity, or compared the wrong remaining bound");
        require(out.state.current_side==(row.continues?static_cast<std::uint8_t>(side^11u):side) &&
            out.state.goals610==source.goals610,"Termination flipped side or changed goal bytes");
        require(same(source,original),"Counter continuation mutated the source tally");
    }
}
void score_merge_wraps_independently_without_cross_team_carry() {
    require(merge_classic_penalty_scores({255,1},{1,255})==std::array<std::uint8_t,2>{0,0},
        "Final score merge saturated or carried from the home byte into the away byte");
    require(merge_classic_penalty_scores({2,3},{4,5})==std::array<std::uint8_t,2>{6,8},
        "Final score merge discarded the existing match score");
}
void a_six_kick_series_credits_only_real_goal_codes() {
    ClassicPenaltyRoundState state{};
    constexpr std::uint8_t codes[]={2,0,2,0,2,0};
    constexpr std::uint8_t sides[]={0,11,0,11,0,11};
    for(unsigned i=0;i<6;++i) {
        require(state.current_side==sides[i] && state.counter616==i,"Six-kick sequence changed the actual side/counter order");
        state=credit_classic_penalty_result(state,codes[i]);const auto next=advance_classic_penalty_round(state);
        require(next.continues==(i<5),"Remaining-kick bound ended the retained six-kick series at the wrong point");state=next.state;
    }
    require(state.counter616==6 && state.current_side==11 && state.goals610==std::array<std::uint8_t,2>{0,3},
        "Six-kick series has the wrong final byte tally or terminal side");
}
void malformed_active_inputs_reject_without_partial_output() {
    for(const auto side:{1u,10u,12u,255u}) {
        const ClassicPenaltyRoundState bad{255,static_cast<std::uint8_t>(side),{3,7}};const auto original=bad;
        rejects([&]{validate_classic_penalty_round(bad);});
        rejects([&]{(void)credit_classic_penalty_result(bad,0);});
        rejects([&]{(void)advance_classic_penalty_round(bad);});
        require(same(bad,original),"Rejected side changed the source state");
    }
    const ClassicPenaltyRoundState valid{255,11,{255,0}};
    for(const auto result:{3u,4u,128u,255u})rejects([&]{(void)credit_classic_penalty_result(valid,static_cast<std::uint8_t>(result));});
    const Fixture f;auto invalid=duel();invalid.keeper.player_id=0;rejects([&]{(void)resolve(f,invalid);});
    invalid=duel();invalid.attack_action=6;rejects([&]{(void)resolve(f,invalid);});
    invalid=duel();invalid.side=1;rejects([&]{(void)resolve(f,invalid);});
    validate_classic_penalty_round(valid);
}
void private_observations(const char* path) {
    std::ifstream input(path);require(bool(input),"Private penalty round observations unavailable");
    const auto number=[&](unsigned maximum){unsigned v=0;require(bool(input>>v) && v<=maximum,"Malformed private penalty round observation");return v;};
    const auto byte=[&](){return static_cast<std::uint8_t>(number(255));};
    const auto decisions=number(1000000);
    for(unsigned i=0;i<decisions;++i) {
        ClassicPenaltyRoundState source{};source.counter616=byte();source.current_side=byte();for(auto& goal:source.goals610)goal=byte();
        const auto counter=byte(),side=byte(),bound=byte();const auto continues=number(1);const auto out=advance_classic_penalty_round(source);
        require(out.state.counter616==counter && out.state.current_side==side && out.remaining_bound3a==bound &&
            out.continues==bool(continues) && out.state.goals610==source.goals610,"Original965A continuation mismatch");
    }
    const auto tallies=number(1000000);
    for(unsigned i=0;i<tallies;++i) {
        ClassicPenaltyRoundState source{};source.counter616=byte();source.current_side=byte();const auto result=byte();
        for(auto& goal:source.goals610)goal=byte();std::array<std::uint8_t,2> expected{};for(auto& goal:expected)goal=byte();
        const auto out=credit_classic_penalty_result(source,result);
        require(out.counter616==source.counter616 && out.current_side==source.current_side && out.goals610==expected,
            "Original96AE tally mismatch");
    }
    const auto merges=number(1000000);
    for(unsigned i=0;i<merges;++i) {
        std::array<std::uint8_t,2> baseline{},penalties{},expected{};
        for(auto& goal:baseline)goal=byte();for(auto& goal:penalties)goal=byte();for(auto& goal:expected)goal=byte();
        require(merge_classic_penalty_scores(baseline,penalties)==expected,"Original96A3 score merge mismatch");
    }
    input>>std::ws;require(input.eof(),"Trailing private penalty round observations");
    std::cout<<"PASS private penalty observations decisions="<<decisions<<" tallies="<<tallies<<" merges="<<merges<<'\n';
}
}
int main(int argc,char** argv)try {
    if(argc!=1){require(argc==3 && std::string(argv[1])=="--private-observations",
        "Usage: classic-penalty-round-tests [--private-observations FILE]");private_observations(argv[2]);return 0;}
    const std::pair<const char*,void(*)()> tests[]={
        {"duel_energy",duel_prepares_attacker_once_and_keeper_without_energy},
        {"duel_rng",duel_uses_current_compare_rng_and_physical_actions},
        {"goal_credit",result_credit_is_goal_only_and_wraps_one_byte},
        {"counter_parity",old_counter_and_parity_own_early_finish_and_side_flip},
        {"score_merge",score_merge_wraps_independently_without_cross_team_carry},
        {"six_kicks",a_six_kick_series_credits_only_real_goal_codes},
        {"malformed",malformed_active_inputs_reject_without_partial_output}};
    unsigned failures=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& error){++failures;std::cerr<<"FAIL "<<test.first<<": "<<error.what()<<'\n';}
    return failures?1:0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
