#include "captain/classic_penalty_round.hpp"
#include <stdexcept>

namespace captain {
ClassicPenaltyDuelResult resolve_classic_penalty_duel(const ClassicPenaltyDuelInput& input,
    const FieldPlayerProfiles& field,const GoalkeeperProfiles& keepers,
    const std::array<std::uint8_t,192>& curve,const GoalFoulContent& content) {
    const auto attack=prepare_goal_foul_attack(input.attacker,input.side,input.attack_action,
        input.attack_random[0],input.attack_random[1],field,curve,content);
    const auto keeper=prepare_goal_foul_keeper(input.keeper,input.side,input.defense_action,keepers,curve,content);
    const auto comparison=compare_goal_foul({attack.action_power.power,keeper.base_strength,input.side,
        input.attack_action,input.defense_action,input.comparison_random[0],input.comparison_random[1],
        input.keeper_timer,input.keeper_penalty,input.retained_distance62b},content);
    return {attack,keeper,comparison};
}
void validate_classic_penalty_round(const ClassicPenaltyRoundState& state) {
    if(state.current_side!=0 && state.current_side!=11)
        throw std::invalid_argument("Penalty round requires current side0/11");
}
ClassicPenaltyRoundState credit_classic_penalty_result(const ClassicPenaltyRoundState& state,std::uint8_t result) {
    validate_classic_penalty_round(state);
    if(result>2)throw std::invalid_argument("Penalty credit requires the actual9509 result0..2");
    auto next=state;
    if(!result) {
        auto& goals=next.goals610[state.current_side?1:0];
        goals=static_cast<std::uint8_t>(unsigned(goals)+1u);
    }
    return next;
}
ClassicPenaltyRoundAdvance advance_classic_penalty_round(const ClassicPenaltyRoundState& state) {
    validate_classic_penalty_round(state);
    const unsigned pair=unsigned(state.counter616)>>1;
    const auto bound=static_cast<std::uint8_t>((pair<=3?5u-pair:1u)+((state.counter616&1u)?0u:1u));
    const unsigned home=state.goals610[0],away=state.goals610[1];
    const unsigned difference=home>away?home-away:away-home;
    const bool continues=difference<bound;
    auto next=state;next.counter616=static_cast<std::uint8_t>(unsigned(state.counter616)+1u);
    if(continues)next.current_side^=11u;
    return {next,bound,continues};
}
std::array<std::uint8_t,2> merge_classic_penalty_scores(
    const std::array<std::uint8_t,2>& match_score,const std::array<std::uint8_t,2>& penalty_score) noexcept {
    return {static_cast<std::uint8_t>(unsigned(match_score[0])+penalty_score[0]),
        static_cast<std::uint8_t>(unsigned(match_score[1])+penalty_score[1])};
}
}
