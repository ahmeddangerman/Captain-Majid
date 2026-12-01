#include "captain/defender_outcome.hpp"

#include <stdexcept>

namespace captain {
std::uint8_t postcompare_defender_result(std::uint8_t result_code, std::uint8_t selected_count,
    std::uint8_t defender_id, std::uint8_t defense_action, std::uint8_t ball_x,
    std::uint8_t ball_y, std::uint8_t random_first) {
    if (!selected_count || result_code ||
        ((defender_id == 0 || defender_id == 11) ? defense_action == 4 :
         defense_action == 5 || defense_action == 6)) return result_code;
    const bool keeper_area = ball_y >= 96 && ball_y < 160 && (ball_x < 80 || ball_x >= 176);
    return random_first <= (keeper_area ? 15 : 63) ? 4 : result_code;
}

DefenderOutcomeResult resolve_defender_outcome(const DefenderOutcomeInput& input) {
    if ((input.possession_side != 0 && input.possession_side != 11) || input.result_code > 4) {
        throw std::invalid_argument("Defender outcome needs a valid side and result code");
    }
    DefenderOutcomeResult result{DefenderRoute::continue_action,
        input.possession_side, input.ball_owner, std::nullopt};
    if (input.result_code < 2) return result;
    if (input.result_code == 4) {
        result.route = DefenderRoute::restart_decision;
        return result;
    }
    if (input.result_code == 2) {
        result.route = DefenderRoute::recover_ball;
        if (input.recovery) {
            result.recovery = recover_ball(*input.recovery);
            result.possession_side = result.recovery->possession_side;
            result.ball_owner = result.recovery->ball_owner;
        }
        return result;
    }
    if (input.defender_id == 0 || input.defender_id == 11) {
        result.route = DefenderRoute::keeper_control;
    } else if (input.defense_action == 2) {
        result.route = DefenderRoute::player_control;
    } else {
        result.route = DefenderRoute::defense_animation;
        return result;
    }
    result.ball_owner = input.defender_id;
    result.possession_side = input.defender_id < 11 ? 0 : 11;
    return result;
}
}
