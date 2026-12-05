#include "captain/keeper_session.hpp"
#include "captain/area_shot_continuation.hpp"
#include "captain/special_move_selection.hpp"
#include <algorithm>
#include <stdexcept>

namespace captain {
namespace {
FieldPlayerRecord keeper_record(const PhaseSessionState& input) {
    const auto& field = input.current.field;
    const auto id = static_cast<std::uint8_t>(field.side ^ 11u);
    const auto& player = field.roster[id];
    return {id, player.type, static_cast<std::uint8_t>(player.stamina),
        static_cast<std::uint8_t>(player.stamina >> 8), player.level};
}

PreparedKeeperResult compare_keeper(const PhaseSessionState& input, std::uint8_t action,
    std::uint8_t distance, const ShotContent& content,std::uint8_t subtype=0) {
    const auto& field = input.current.field;
    const auto player = keeper_record(input);
    const auto& status = field.keepers[player.player_id / 11u];
    // The human chooser sets $0621 to 4 at $8529. The away AI leaves
    // the earlier menu route in $0621.
    const auto context = field.side == 11 ? std::uint8_t{4} : input.action->menu_route;
    const GoalkeeperInput comparison{input.action->power,
        {0, field.random_first, field.random_second, content.keeper_range, content.keeper_offset,
         false, false, context, player.player_id, 0},
        0, status.timer, distance, status.penalty, content.keeper_thresholds};
    return prepare_goalkeeper({player, field.side, action, subtype, input.action->action,
        input.recovery->attack_subtype, false, comparison}, content.goalkeepers, content.keeper);
}
}

bool is_supported_session_keeper_choice(std::uint8_t side,std::uint8_t action,std::uint8_t subtype) noexcept {
    if((side!=0 && side!=11) || (subtype&64u))return false;
    const auto raw=subtype&63u;
    if(action==0)return side==0 || !raw;
    if(action==1)return !raw;
    if(action==2)return !raw;
    return action==3 && side==0 && !raw;
}

bool is_general_keeper_session_state(const PhaseSessionState& state) noexcept {
    return state.phase >= FieldSessionPhase::shot_keeper_entry &&
        state.phase <= FieldSessionPhase::keeper_decided &&
        (state.area_defense || state.keeper_area);
}

void validate_general_keeper_session_state(const PhaseSessionState& state) {
    if (!is_general_keeper_session_state(state))
        throw std::invalid_argument("Expected an area-origin keeper phase");
    const bool compared = state.phase == FieldSessionPhase::keeper_decided;
    const bool stunned = state.phase == FieldSessionPhase::stunned_keeper_decided;
    const bool acknowledged = state.phase == FieldSessionPhase::keeper_presentation_pending &&
        state.action && state.action->menu_route == 4;
    if (!compared && !stunned && !acknowledged) {
        validate_opponent_area_shot_continuation_state(state);
        return;
    }
    if (!state.action || !state.area_defense)
        throw std::invalid_argument("Missing completed area prefix for the keeper");
    const auto& choices = state.area_defense->actions;
    const auto prefix = static_cast<std::uint8_t>(std::find(choices.begin(), choices.end(), 255) - choices.begin());
    if (acknowledged) {
        const bool empty_prefix_residue = !prefix && state.area_defender_cursor <= 5;
        if (state.keeper_decision || (!empty_prefix_residue && state.area_defender_cursor != prefix) ||
            (state.action->cursor & 28u))
            throw std::invalid_argument("Invalid confirmed keeper menu context");
    } else {
        if (!state.keeper_decision || state.area_defender_cursor || state.keeper_decision->cursor)
            throw std::invalid_argument("Keeper comparison must write the reset defender cursor");
        const auto& decision = *state.keeper_decision;
        if (compared) {
            const auto direction = decision.defense_action == 1 ? 3u : 0u;
            if (state.action->menu_route != 4 || decision.result_code > 3 ||
                !is_supported_session_keeper_choice(state.current.field.side,decision.defense_action,decision.defense_subtype) ||
                (state.action->cursor != prefix && (state.action->cursor & 31u) != direction))
                throw std::invalid_argument("Invalid ordinary goalkeeper decision");
        } else if (state.action->menu_route || state.action->cursor != prefix || decision.result_code > 1 ||
                   decision.defense_action || decision.defense_subtype || decision.effect) {
            throw std::invalid_argument("Invalid stunned goalkeeper decision");
        }
    }

    // The original overwrites $0612 and resets $0616. The completed attack
    // prefix remains represented by the area choices and their retained result.
    // The human menu may have reused its original action cursor in $061E.
    auto entry = state;
    entry.phase = stunned ? FieldSessionPhase::stunned_keeper_pending :
                            FieldSessionPhase::keeper_presentation_pending;
    entry.action->menu_route = 0;
    entry.area_defender_cursor = entry.action->cursor = prefix;
    entry.keeper_decision.reset();
    validate_opponent_area_shot_continuation_state(entry);
}

PhaseSessionState compare_sampled_home_goalkeeper(const PhaseSessionState& input,
    const ShotContent& content) {
    validate_phase_session(input);
    auto state = input;
    switch (input.phase) {
    case FieldSessionPhase::sampled_shot_keeper_precompare:
        state.phase = FieldSessionPhase::sampled_shot_keeper_compared;
        break;
    case FieldSessionPhase::sampled_player19_return_keeper_precompare:
        state.phase = FieldSessionPhase::sampled_player19_return_keeper_compared;
        break;
    case FieldSessionPhase::sampled_score23_keeper_precompare:
        state.phase = FieldSessionPhase::sampled_score23_keeper_compared;
        break;
    default:
        throw std::invalid_argument("Expected a saved home keeper overlay acknowledgement");
    }
    // Historical precompare snapshots store the acknowledged overlay rather
    // than the preceding trajectory. Their paired reader keeps the prior
    // area cursor and records only the stamina write.
    const auto result = compare_keeper(input, *input.keeper_menu_action, 0, content);
    if (result.comparison.result_code != 0)
        throw std::invalid_argument("The historical keeper checkpoint requires the goal continuation");
    state.current.field.roster[0].stamina = result.energy.stamina;
    validate_phase_session(state);
    return state;
}

PhaseSessionState prepare_session_keeper_entry(const PhaseSessionState& input) {
    validate_phase_session(input);
    auto state = input;
    if (input.phase == FieldSessionPhase::ordinary_return_goal_area_keeper_arrival) {
        state.recovery->opposing_player = 11;
        state.phase = FieldSessionPhase::ordinary_return_goal_area_keeper_ready;
    } else if (input.phase == FieldSessionPhase::ordinary_return_goal_area_target) {
        if (input.current.field.keepers[1].stun)
            throw std::invalid_argument("Stunned goal-area keeper route is unsupported");
        state.current.field.elapsed = 0;
        state.current.field.selected_defenders = 1;
        state.scheduling->selected_ids[0] = 11;
        state.phase = FieldSessionPhase::ordinary_return_goal_area_keeper_arrival;
    } else {
        const bool restart=input.boundary_restart &&
            (input.phase==FieldSessionPhase::restart_shot_keeper_entry || input.phase==FieldSessionPhase::restart_shot_stunned_keeper_entry);
        if (input.phase != FieldSessionPhase::shot_keeper_entry && !restart)
            throw std::invalid_argument("Keeper entry requires completed keeper-bound flight");
        const auto keeper = keeper_record(input).player_id;
        state.recovery->opposing_player = keeper;
        if (input.current.field.keepers[keeper / 11u].stun) {
            state.action->action = 0;
            state.phase = FieldSessionPhase::stunned_keeper_pending;
        } else {
            state.current.field.selected_defenders = 1;
            state.scheduling->selected_ids[0] = keeper;
            state.phase = FieldSessionPhase::keeper_presentation_pending;
        }
        // Neither normal $84F8 nor stunned $88F3 entry writes $0616.
    }
    validate_phase_session(state);
    return state;
}

PhaseSessionState resolve_session_stunned_keeper(const PhaseSessionState& input,
    const std::array<std::uint8_t, 2>& thresholds) {
    validate_phase_session(input);
    if (input.phase != FieldSessionPhase::stunned_keeper_pending || thresholds[1])
        throw std::invalid_argument("Stunned keeper needs pending entry and descending thresholds ending zero");
    const auto result = static_cast<std::uint8_t>(input.current.field.random_first < thresholds[0]);
    auto state = input;
    state.area_defender_cursor = 0; // $8914
    state.keeper_decision = KeeperDecisionContext{0, result};
    if(state.special_move_context)state.area_sequence_result=result; // Actual $890E stores $0612.
    state.phase = FieldSessionPhase::stunned_keeper_decided;
    validate_phase_session(state);
    return state;
}

PhaseSessionState resolve_session_stunned_keeper(const PhaseSessionState& input,
    const ShotContent& content,std::optional<std::array<std::uint8_t,2>> observed) {
    if(content.stunned_keeper_thresholds && observed && *content.stunned_keeper_thresholds!=*observed)
        throw std::invalid_argument("Observed stunned keeper thresholds contradict owning content");
    const auto thresholds=content.stunned_keeper_thresholds?content.stunned_keeper_thresholds:observed;
    if(!thresholds)throw std::invalid_argument("Stunned keeper requires owning threshold content or an explicit original observation");
    return resolve_session_stunned_keeper(input,*thresholds);
}

PhaseSessionState resolve_prepared_session_keeper(const PhaseSessionState& input,
    std::uint8_t action, std::uint8_t subtype, std::uint8_t opponent_team,
    const ShotContent& content) {
    validate_phase_session(input);
    const bool returned = input.phase == FieldSessionPhase::ordinary_return_goal_area_keeper_ready;
    if (input.phase != FieldSessionPhase::keeper_presentation_pending && !returned)
        throw std::invalid_argument("Prepared keeper comparison requires the saved normal keeper entry");
    const auto& field = input.current.field;
    if (subtype>=64 || !is_supported_session_keeper_choice(field.side,action,subtype))
        throw std::invalid_argument("Unsupported keeper choice");
    if(subtype || (field.side==11 && action==2)) {
        if(!content.special_moves)throw std::invalid_argument("Special keeper choice requires its original typed provider");
        const auto raw_type=field.roster[field.side^11u].type;
        if(field.side==11) {
            const auto special=home_keeper_special_choice(raw_type,*content.special_moves);
            if(!special || special->action!=action || special->raw_subtype!=subtype)
                throw std::invalid_argument("Unavailable human keeper special choice");
        } else {
            SpecialMoveSelectionInput query{};query.name_space=SpecialMoveNamespace::keeper;
            query.action=action;query.raw_type=raw_type;
            const auto options=select_special_move_options(query,*content.special_moves);
            if(options.empty() || options.front()!=subtype)
                throw std::invalid_argument("Unavailable opposing keeper scalar choice");
        }
    }

    const auto prepared = compare_keeper(input, action, input.shot_flight->distance, content,subtype);
    const auto story = apply_keeper_story_override({prepared.comparison.result_code, field.side,
        opponent_team, input.recovery->game_mode, input.recovery->attack_subtype, field.random_first});
    auto state = input;
    state.current.field.roster[field.side ^ 11u].stamina = prepared.energy.stamina;
    state.area_defender_cursor = 0; // $8596, after the result and any story override.
    if (field.side == 11) state.action->menu_route = 4;
    state.keeper_decision = KeeperDecisionContext{0, story.result_code, action,
        prepared.comparison.subtype, prepared.preparation.move_effect};
    if(state.lifecycle){
        state.area_sequence_result=story.result_code; // Actual852F/8590 owns612 before8596 resets616.
        if(state.keeper_menu_action)state.keeper_menu_action=action;
    }
    if(state.special_move_context) {
        auto& aliases=*state.special_move_context;aliases.move_cost43f=prepared.energy.cost;
        aliases.prepared_strength32=prepared.comparison.base;
        aliases.defense_effect445=prepared.preparation.move_effect;aliases.defense_subtype43e=prepared.comparison.subtype;
    }
    state.phase = returned ? FieldSessionPhase::ordinary_return_goal_area_keeper_compared :
                             FieldSessionPhase::keeper_decided;
    validate_phase_session(state);
    return state;
}

PhaseSessionState resolve_session_ai_keeper(const PhaseSessionState& input,
    const ShotContent& content) {
    validate_phase_session(input);
    if (input.phase != FieldSessionPhase::keeper_presentation_pending ||
        input.current.field.side != 0 || !content.ai_keeper_choice)
        throw std::invalid_argument("AI keeper requires the saved away keeper entry and choice content");
    const auto& ai = *content.ai_keeper_choice;
    const auto choice = choose_opponent_keeper_action(keeper_record(input), content.goalkeepers,
        input.action->menu_route, input.current.field.random_first, ai);
    return resolve_prepared_session_keeper(input, choice.action, choice.subtype, ai.team_id, content);
}
}
