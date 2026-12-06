#include "captain/classic_direct_keeper_result.hpp"
#include "captain/ball_recovery.hpp"
#include "captain/classic_campaign_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/home_area_shot_session.hpp"
#include "captain/keeper_state.hpp"

#include <array>
#include <cstdint>
#include <stdexcept>
#include <utility>

namespace captain {
namespace {
using Phase = FieldSessionPhase;

[[noreturn]] void invalid_result(const char* message = "Invalid saved classic direct keeper result state") {
    throw std::invalid_argument(message);
}

bool is_result_phase(Phase phase) noexcept {
    switch (phase) {
    case Phase::stunned_keeper_decided:
    case Phase::keeper_possession:
    case Phase::goal_celebration_pending:
    case Phase::keeper_outlet_pending:
    case Phase::keeper_outlet_entry:
    case Phase::direct_keeper_dribble_result_pending:
    case Phase::direct_keeper_recovery_pending:
    case Phase::direct_keeper_foul_pending:
        return true;
    default:
        return false;
    }
}

bool is_side_flipped_result_phase(Phase phase) noexcept {
    return phase == Phase::keeper_possession || phase == Phase::keeper_outlet_pending ||
        phase == Phase::keeper_outlet_entry;
}

bool is_field_player_on_side(std::uint8_t id, std::uint8_t side) noexcept {
    return id > side && id <= static_cast<std::uint8_t>(side + 10u);
}

bool is_keeper_outlet_offgrid_position(const PhaseSessionState& s) noexcept {
    const auto& f = s.current.field;
    const auto keeper_slot = static_cast<std::size_t>(f.side ? 1u : 0u);
    return s.lifecycle && s.phase == Phase::keeper_outlet_pending &&
        f.ball_owner == f.side && s.action && s.action->action == 1 &&
        f.ball_x == f.keepers[keeper_slot].penalty_duration &&
        (f.ball_x < 48u || f.ball_x >= 208u) &&
        f.ball_y >= 80u && f.ball_y < 176u &&
        f.ball_cell == 255u && field_cell_at(f.ball_x, f.ball_y) == 255u;
}

bool has_conflicting_adapter_or_menu(const PhaseSessionState& s) noexcept {
    return s.pending || s.shot_progress || s.clearance_flight || s.clearance_race || s.restart_options ||
        s.shot_flight || s.sampled_field_pass || s.human_pass_cursor || s.human_pass_steps != 0 ||
        s.ordinary_pass_candidates || s.ordinary_pass_recipient || s.ordinary_pass_defenses ||
        s.ball_trajectory || s.keeper_decision || s.kickoff_receiver || s.keeper_area ||
        s.area_special_option ||
        (s.lifecycle ? (s.area_special_cursor > 8u && s.area_special_cursor != 64u && s.area_special_cursor != 65u)
                     : s.area_special_cursor != 0) ||
        s.area_special_pressed != 0 ||
        s.area_special_decision || s.area_ai_target || s.area_action4_restart ||
        s.area_action4_restart_power || s.area_action4_restart_pass_counter || s.area_pass_contact ||
        s.original_penalty || (s.special_move_context && s.special_move_context->menu);
}

void validate_archived_contact(const PhaseSessionState& s) {
    if (!s.area_contact || !s.special_move_context || !s.keeper_menu_action ||
        (*s.keeper_menu_action != 5 && *s.keeper_menu_action != 6) ||
        !s.physical_ball_distance62b) {
        invalid_result("Direct keeper result requires archived physical contact, action and 062B aliases");
    }
    const auto& contact = *s.area_contact;
    const auto& context = *s.special_move_context;
    if (contact.defense_action != *s.keeper_menu_action || (contact.defense_subtype & 127u) != 0 ||
        !context.defense_subtype43e || contact.defense_subtype != *context.defense_subtype43e ||
        !context.defense_effect445 || contact.effect != *context.defense_effect445 ||
        !context.prepared_strength32 || contact.defender_power != *context.prepared_strength32 ||
        !context.move_cost43f || contact.cost != *context.move_cost43f ||
        contact.loss != static_cast<std::uint8_t>(contact.strength >> 2) ||
        contact.result > 4) {
        invalid_result("Direct keeper result archived comparison metadata does not match owning aliases");
    }
}

void validate_keeper_history(const PhaseSessionState& s, std::uint8_t side_before_flip) {
    if (!s.keeper_menu_action || !s.special_move_context || !s.special_move_context->defense_subtype43e) {
        invalid_result();
    }
    const auto action = *s.keeper_menu_action;
    const auto history_subtype = static_cast<std::uint8_t>(*s.special_move_context->defense_subtype43e & 127u);
    if (side_before_flip == 0 && !s.human_defense_choices && !s.area_defense) {
        invalid_result("Home-attack direct keeper result lost its represented GK slot 0 history");
    }
    if (s.human_defense_choices && side_before_flip == 0 &&
        (s.human_defense_choices->actions[0] != action ||
         s.human_defense_choices->subtypes[0] != history_subtype)) {
        invalid_result("Direct keeper result HDC slot 0 history disagrees with 043D/043E");
    }
    if (s.area_defense && side_before_flip == 0 &&
        (s.area_defense->actions[0] != action || s.area_defense->subtypes[0] != history_subtype)) {
        invalid_result("Direct keeper result area slot 0 history disagrees with 043D/043E");
    }
}

void validate_outlet_boundary_restart(const PhaseSessionState& s) {
    const auto& f = s.current.field;
    if (!s.boundary_restart) invalid_result("Direct keeper outlet pending requires its keeper_outlet caller");
    const auto& br = *s.boundary_restart;
    if (br.caller != BoundaryRestartCaller::keeper_outlet || br.scored_goal || br.foul_formation ||
        br.saved_variant44e || br.cursor624 || br.raw626 || br.depth627 || br.retained_distance62b ||
        br.target_candidates || !br.recipient5fc || !is_field_player_on_side(*br.recipient5fc, f.side)) {
        invalid_result("Direct keeper outlet boundary_restart has invalid caller or recipient metadata");
    }
}

void validate_phase_specific_invariants(const PhaseSessionState& s, std::uint8_t side_before_flip) {
    const auto& f = s.current.field;
    const auto attack_side = side_before_flip;
    const auto defending_keeper = static_cast<std::uint8_t>(attack_side ^ 11u);
    const auto keeper_slot = static_cast<std::size_t>(defending_keeper / 11u);
    const auto opposing = s.recovery->opposing_player;
    const auto& contact = *s.area_contact;

    if (s.phase == Phase::keeper_outlet_pending) {
        validate_outlet_boundary_restart(s);
    } else if (s.boundary_restart) {
        invalid_result("Unexpected boundary_restart on non-outlet direct keeper result phase");
    }

    switch (s.phase) {
    case Phase::stunned_keeper_decided:
        if (!is_field_player_on_side(f.ball_owner, attack_side) || !f.keepers[keeper_slot].stun ||
            f.selected_defenders != 1 || s.scheduling->selected_ids[0] != defending_keeper ||
            opposing != defending_keeper || s.action->action != 0 || (s.recovery->attack_subtype & 64u) ||
            s.area_defender_cursor != 0 || s.area_sequence_result > 1 || contact.result != 0) {
            invalid_result("Invalid direct stunned keeper shot decision state");
        }
        break;
    case Phase::direct_keeper_dribble_result_pending:
        if (!is_field_player_on_side(f.ball_owner, attack_side) || !f.keepers[keeper_slot].stun ||
            f.selected_defenders != 1 || s.scheduling->selected_ids[0] != defending_keeper ||
            opposing != defending_keeper || s.action->action != 0 || s.recovery->attack_subtype != 0 ||
            s.area_sequence_result > 2 || contact.result != 0) {
            invalid_result("Invalid direct keeper dribble result state");
        }
        break;
    case Phase::direct_keeper_recovery_pending: {
        const bool valid_keeper_or_defender = opposing == defending_keeper ||
            (f.selected_defenders == 0 && is_field_player_on_side(opposing, defending_keeper));
        const bool from_script10 = f.selected_defenders == 1 &&
            (s.area_sequence_result == 1 || s.area_sequence_result == 2) && contact.result == s.area_sequence_result;
        const bool from_script13 = f.selected_defenders == 1 && s.area_sequence_result == 2 &&
            contact.result == 0 && s.action->action == 0 && s.recovery->attack_subtype == 0;
        const bool from_script12 = f.selected_defenders == 0 && s.area_sequence_result == 2 &&
            contact.result == 0 && s.action->action == 0;
        if (!is_field_player_on_side(f.ball_owner, attack_side) || !f.keepers[keeper_slot].stun ||
            s.scheduling->selected_ids[0] != defending_keeper || !valid_keeper_or_defender ||
            (s.action->action != 0 && s.action->action != 2) ||
            (s.recovery->attack_subtype & 64u) != 0 ||
            !(from_script10 || from_script13 || from_script12)) {
            invalid_result("Invalid direct keeper 8BDF recovery pending state");
        }
        break;
    }
    case Phase::keeper_possession:
        if (f.ball_owner != defending_keeper || opposing != defending_keeper || f.selected_defenders != 1 ||
            s.scheduling->selected_ids[0] != defending_keeper || s.area_sequence_result != 3 ||
            contact.result != 3 || (s.action->action != 0 && s.action->action != 2) ||
            (s.recovery->attack_subtype & 64u) != 0) {
            invalid_result("Invalid direct keeper possession state");
        }
        break;
    case Phase::keeper_outlet_entry:
        if (!is_field_player_on_side(f.ball_owner, attack_side) || opposing != defending_keeper ||
            f.selected_defenders != 1 || s.scheduling->selected_ids[0] != defending_keeper ||
            !f.keepers[keeper_slot].stun || s.action->action != 0 ||
            (s.recovery->attack_subtype & 64u) != 0 || (s.recovery->attack_subtype & 63u) < 3u ||
            s.area_defender_cursor != 0 || s.area_sequence_result != 1 || contact.result != 0) {
            invalid_result("Invalid direct keeper 8605/C633 outlet entry state");
        }
        break;
    case Phase::keeper_outlet_pending:
        if (f.ball_owner != defending_keeper || opposing != defending_keeper || f.selected_defenders != 1 ||
            s.scheduling->selected_ids[0] != defending_keeper || f.keepers[keeper_slot].stun != 0 ||
            s.action->action != 1 || s.action->auxiliary != 0 || s.recovery->attack_subtype != 0 ||
            (s.recovery->ball_variant != 1 && s.recovery->ball_variant != 2) ||
            f.ball_x != f.keepers[keeper_slot].penalty_duration ||
            (!is_keeper_outlet_offgrid_position(s) &&
             (f.ball_cell >= 240 || f.ball_cell != field_cell_at(f.ball_x, f.ball_y)))) {
            invalid_result("Invalid direct keeper outlet pending state");
        }
        break;
    case Phase::goal_celebration_pending: {
        const bool valid_opposing = opposing == defending_keeper ||
            is_field_player_on_side(opposing, defending_keeper);
        if (!s.score || !is_field_player_on_side(f.ball_owner, attack_side) ||
            !f.keepers[keeper_slot].stun || f.selected_defenders != 1 ||
            s.scheduling->selected_ids[0] != defending_keeper || !valid_opposing ||
            s.action->action != 0 || (s.recovery->attack_subtype & 64u) != 0 ||
            s.area_sequence_result > 1 || contact.result != 0) {
            invalid_result("Invalid direct keeper goal celebration pending state");
        }
        break;
    }
    case Phase::direct_keeper_foul_pending:
        if (!is_field_player_on_side(f.ball_owner, attack_side) || f.selected_defenders != 1 ||
            s.scheduling->selected_ids[0] != defending_keeper || opposing != defending_keeper ||
            (s.action->action != 0 && s.action->action != 2) ||
            s.recovery->ball_variant != 0 || (s.recovery->attack_subtype & 64u) != 0 ||
            s.area_sequence_result != 4 || contact.result != 4) {
            invalid_result("Invalid direct keeper foul pending state");
        }
        break;
    default:
        invalid_result();
    }
}

void validate_result_observation_common(const ClassicDirectKeeperResultObservation& observation,
    bool allow_effect_sample, bool allow_shot_script) {
    if (!observation.presentation) {
        invalid_result("Direct keeper acknowledgement requires actual P/motion presentation observation");
    }
    const auto& p = *observation.presentation;
    if ((p.facing != 0 && p.facing != 64) || p.result_effect_random_first) {
        invalid_result("Direct keeper presentation requires valid facing and no double-sample array");
    }
    if (!allow_effect_sample && p.effect_random_first) {
        invalid_result("Direct keeper phase does not consume an 822C/813F effect sample");
    }
    if (!observation.post_script_random) {
        invalid_result("Direct keeper acknowledgement requires actual post-script E2/E3 random pair");
    }
    if (!allow_shot_script && observation.shot_script) {
        invalid_result("Unused script12 callback observation supplied on non-callback branch");
    }
}

void validate_shot_script_table(const std::array<std::array<std::uint8_t, 5>, 7>& table) {
    for (const auto& row : table) {
        if (row[4] != 0) {
            invalid_result("Direct script12 table row must terminate with threshold 0");
        }
    }
}

void apply_presentation_and_random(PhaseSessionState& s,
    const ClassicDirectKeeperResultObservation& observation) {
    s = apply_field_encounter_presentation(s, *observation.presentation);
    s.current.field.random_first = (*observation.post_script_random)[0];
    s.current.field.random_second = (*observation.post_script_random)[1];
}

void update_shot_callback_flags(std::uint8_t direction62c, std::uint8_t& move_flags) {
    if (move_flags == 6u) return;
    auto distance = direction62c;
    if (distance & 128u) distance = static_cast<std::uint8_t>((distance ^ 255u) + 1u);
    if (distance >= 64u) distance = static_cast<std::uint8_t>((distance ^ 255u) & 63u);
    if (distance >= 32u) move_flags = static_cast<std::uint8_t>(move_flags + 1u);
}

std::uint8_t find_nearest_for_side(const FieldPhaseState& f, std::uint8_t search_side,
    std::uint8_t ball_owner, std::uint8_t opposing_player) {
    NearestFieldPlayerInput query{search_side, f.ball_x, f.ball_y, ball_owner, opposing_player, {}};
    for (std::size_t i = 0; i < f.motion.size(); ++i) {
        const auto& m = f.motion[i];
        query.players[i] = {static_cast<std::uint8_t>(m.x >> 8), static_cast<std::uint8_t>(m.y >> 8),
            m.status != 0};
    }
    return find_nearest_field_player(query).player_id;
}

void apply_direct_shot_callback(PhaseSessionState& s, std::uint8_t op) {
    auto& f = s.current.field;
    const auto defending_side = static_cast<std::uint8_t>(f.side ^ 11u);
    switch (op) {
    case 0:
        break;
    case 1:
        s.area_sequence_result = 2;
        s.area_defender_cursor = static_cast<std::uint8_t>(s.area_defender_cursor + 1u);
        break;
    case 2:
        s.recovery->opposing_player = find_nearest_for_side(f, defending_side, f.ball_owner, s.recovery->opposing_player);
        s.area_sequence_result = 2;
        break;
    case 3:
        s.recovery->opposing_player = find_nearest_for_side(f, defending_side, f.ball_owner, s.recovery->opposing_player);
        f.ball_owner = find_nearest_for_side(f, f.side, f.ball_owner, s.recovery->opposing_player);
        s.recovery->attack_subtype = 2;
        break;
    case 4:
        s.recovery->opposing_player = find_nearest_for_side(f, defending_side, f.ball_owner, s.recovery->opposing_player);
        break;
    default:
        invalid_result("Direct script12 callback operation out of range");
    }
}

void apply_goal_85e3(ClassicDirectKeeperResultAdvance& out, std::uint8_t script_id) {
    auto& s = out.state;
    if (!s.score) {
        invalid_result("Direct keeper goal outcome requires score context");
    }
    if (s.current.field.side == 11u && (s.scheduling->special_flags & 128u)) {
        // $1A:904E clears away team special state, tactic, and stamina low bytes.
        s.scheduling->special_flags = 0;
        s.current.field.teams[1].defense_tactic = 0;
        for (unsigned id = 12; id <= 21; ++id) s.current.field.roster[id].stamina &= 0xff00u;
    }
    auto& goals = s.current.field.side ? s.score->right_goals : s.score->left_goals;
    goals = static_cast<std::uint8_t>(unsigned(goals) + 1u);
    s.phase = Phase::goal_celebration_pending;
    out.presentation.push_back({ControlPresentationKind::script, script_id});
}

void apply_goal_outcome(ClassicDirectKeeperResultAdvance& out, const ShotContent& content) {
    auto& s = out.state;
    if (!content.experience || !s.score) {
        invalid_result("Direct keeper goal outcome requires experience content and score context");
    }
    const auto scorer = s.current.field.ball_owner;
    s.experience = award_player_experience(*s.experience, s.current.field.roster[scorer].type,
        0, *content.experience).state;
    apply_goal_85e3(out, 48u);
}
} // namespace

bool is_classic_direct_keeper_result(const PhaseSessionState& s) noexcept {
    const auto& f = s.current.field;
    return s.lifecycle && s.action && s.action->menu_route == 3 && (f.side == 0 || f.side == 11) &&
        is_result_phase(s.phase) &&
        !(s.boundary_restart && s.boundary_restart->scored_goal && !s.area_contact);
}

void validate_classic_direct_keeper_result(const PhaseSessionState& s) {
    if (!is_classic_direct_keeper_result(s) || !s.recovery || !s.control || !s.scheduling ||
        !s.experience || has_conflicting_adapter_or_menu(s)) {
        invalid_result();
    }
    const auto& f = s.current.field;
    const auto side_before_flip = is_side_flipped_result_phase(s.phase)
        ? static_cast<std::uint8_t>(f.side ^ 11u)
        : f.side;
    if (f.ball_owner > 21 || f.selected_defenders > 1 || s.saved_ball_flight_flag > 1 ||
        s.recovery->ball_variant > 2 || s.recovery->game_mode > 5 ||
        s.control->controlled_player > 10 || (side_before_flip == 11 && s.control->controlled_player == 0) ||
        (s.control->facing != 0 && s.control->facing != 64) ||
        !(s.action->cursor & 128u) ||
        s.action->move_flags > 31 || (s.action->action != 0 && s.action->action != 1 && s.action->action != 2) ||
        (f.ball_cell >= 240 && f.ball_cell != 255) ||
        (!is_keeper_outlet_offgrid_position(s) && field_cell_at(f.ball_x, f.ball_y) >= 240)) {
        invalid_result("Direct keeper result field, action or control context is invalid");
    }
    for (const auto& team : f.teams) {
        if (team.formation >= 4 || team.defense_tactic >= 3) {
            invalid_result("Invalid team formation or defense tactic on direct keeper result");
        }
    }
    validate_session_lifecycle(s);
    validate_session_campaign(s);
    validate_experience_state(*s.experience);
    validate_archived_contact(s);
    validate_keeper_history(s, side_before_flip);
    validate_phase_specific_invariants(s, side_before_flip);
}

ClassicDirectKeeperResultAdvance acknowledge_classic_direct_keeper_result(
    const PhaseSessionState& input, const ShotContent& content,
    const ClassicDirectKeeperResultObservation& observation) {
    validate_saved_classic_direct_keeper(input);
    if (input.phase != Phase::direct_keeper_result_pending) {
        invalid_result("Direct script10 acknowledgement requires direct_keeper_result_pending");
    }
    validate_result_observation_common(observation, true, false);

    const auto code = input.area_sequence_result;
    const auto actor = input.current.field.ball_owner;
    const auto keeper = input.recovery->opposing_player;
    const auto effect = code < 2u ? input.action->move_effect : *input.special_move_context->defense_effect445;
    const bool has_effect_sample = (effect & 252u) != 0u;
    if (has_effect_sample != observation.presentation->effect_random_first.has_value()) {
        invalid_result("Direct script10 822C consumes one 813F sample iff (effect & 0xfc) != 0");
    }

    if (code < 4u && !content.experience) {
        invalid_result("Direct script10 non-foul outcome requires experience content");
    }
    if (code == 0u && input.action->action == 0u) {
        if (!content.stunned_keeper_thresholds || (*content.stunned_keeper_thresholds)[1] != 0u) {
            invalid_result("Direct script10 U shot classification requires valid stunned_keeper_thresholds");
        }
    } else if (code == 0u) {
        if (!content.direct_keeper_flow || !content.direct_keeper_flow->dribble_result_thresholds) {
            invalid_result("Direct script10 Z dribble classification requires dribble_result_thresholds");
        }
        const auto& cuts = *content.direct_keeper_flow->dribble_result_thresholds;
        if (cuts[2] != 0u || cuts[0] < cuts[1] || cuts[1] < cuts[2]) {
            invalid_result("Direct dribble_result_thresholds must be nonincreasing and zero-terminated");
        }
    }

    ClassicDirectKeeperResultAdvance out{input};
    auto& s = out.state;

    if (has_effect_sample) {
        const auto target = code < 2u ? keeper : actor;
        s.current.field.roster[target].stamina = apply_home_area_shot_presentation_effect(
            s.current.field.roster[target].stamina, effect,
            *observation.presentation->effect_random_first).stamina;
    }

    apply_presentation_and_random(s, observation);

    if (code < 4u) {
        const auto rewarded_id = code < 2u ? actor : keeper;
        const auto selector = static_cast<std::uint8_t>(code < 2u ? 1u : 3u);
        s.experience = award_player_experience(*s.experience, s.current.field.roster[rewarded_id].type,
            selector, *content.experience).state;
    }
    if (code < 3u) {
        s.current.field.keepers[static_cast<std::size_t>(keeper / 11u)].stun = 6;
    }

    if (code == 0u) {
        if (input.action->action == 0u) {
            s.area_sequence_result = static_cast<std::uint8_t>(
                s.current.field.random_first < (*content.stunned_keeper_thresholds)[0] ? 1u : 0u);
            s.area_defender_cursor = 0;
            s.phase = Phase::stunned_keeper_decided;
            out.presentation.push_back({ControlPresentationKind::script, 12});
        } else {
            s.action->action = 0;
            s.recovery->attack_subtype = 0;
            const auto& cuts = *content.direct_keeper_flow->dribble_result_thresholds;
            std::uint8_t outcome = 0;
            while (s.current.field.random_first < cuts[outcome]) ++outcome;
            s.area_sequence_result = outcome;
            s.phase = Phase::direct_keeper_dribble_result_pending;
            out.presentation.push_back({ControlPresentationKind::script, 13});
        }
    } else if (code < 3u) {
        if (code == 1u && s.current.field.random_first < 64u) {
            auto& penalty = s.current.field.keepers[static_cast<std::size_t>(keeper / 11u)].penalty;
            const auto sum = static_cast<std::uint8_t>(unsigned(penalty) + 36u);
            penalty = (sum & 128u) ? std::uint8_t{127} : sum;
        }
        s.phase = Phase::direct_keeper_recovery_pending;
    } else if (code == 3u) {
        s.current.field.ball_owner = keeper;
        s.current.field.side = keeper;
        s.phase = Phase::keeper_possession;
        out.side_music_requested = true;
    } else {
        s.recovery->ball_variant = 0;
        s.phase = Phase::direct_keeper_foul_pending;
    }

    validate_classic_direct_keeper_result(out.state);
    return out;
}

ClassicDirectKeeperResultAdvance acknowledge_classic_direct_keeper_shot_finish(
    const PhaseSessionState& input, const ShotContent& content,
    const ClassicDirectKeeperResultObservation& observation) {
    validate_classic_direct_keeper_result(input);
    if (input.phase != Phase::stunned_keeper_decided) {
        invalid_result("Direct script12 shot finish requires stunned_keeper_decided");
    }
    const bool runs_callback = input.area_sequence_result == 0u ||
        ((input.recovery->attack_subtype & 127u) < 3u);
    validate_result_observation_common(observation, false, runs_callback);

    ClassicDirectKeeperResultAdvance out{input};
    auto& s = out.state;

    if (runs_callback) {
        if (!observation.shot_script || !observation.shot_script->direction62c ||
            !observation.shot_script->random_second ||
            *observation.shot_script->direction62c != input.recovery->x_jitter_control ||
            !content.direct_keeper_shot_script || s.action->move_flags > 6u) {
            invalid_result("Direct script12 callback requires matching 062C, E3, 0443<=6 and 7x5 script table");
        }
        validate_shot_script_table(*content.direct_keeper_shot_script);
        update_shot_callback_flags(*observation.shot_script->direction62c, s.action->move_flags);
        const auto& row = (*content.direct_keeper_shot_script)[s.action->move_flags];
        const auto sample_e3 = *observation.shot_script->random_second;
        std::uint8_t op = 0;
        while (sample_e3 < row[op]) ++op;
        apply_direct_shot_callback(s, op);
    }

    apply_presentation_and_random(s, observation);

    if (s.area_sequence_result == 0u ||
        (s.area_sequence_result == 1u && (s.recovery->attack_subtype & 63u) < 3u)) {
        apply_goal_outcome(out, content);
    } else if (s.area_sequence_result == 1u) {
        s.current.field.side ^= 11u;
        s.phase = Phase::keeper_outlet_entry;
        out.side_music_requested = true;
    } else if (s.area_sequence_result == 2u) {
        if (!content.experience) {
            invalid_result("Direct script12 861C recovery requires experience content");
        }
        const auto opposing = s.recovery->opposing_player;
        const auto selector = static_cast<std::uint8_t>((opposing == 0u || opposing == 11u) ? 3u : 2u);
        s.experience = award_player_experience(*s.experience, s.current.field.roster[opposing].type,
            selector, *content.experience).state;
        const auto defending_slot = static_cast<std::size_t>(s.current.field.side ? 0u : 1u);
        auto& keeper = s.current.field.keepers[defending_slot];
        const auto updated = update_keeper_state({keeper.timer, keeper.penalty, keeper.penalty_duration,
            s.action->move_flags, s.current.field.random_first, true, true});
        keeper.timer = updated.timer;
        keeper.penalty = updated.penalty;
        keeper.penalty_duration = updated.penalty_duration;
        if (s.area_defender_cursor != 0u) {
            // $1A:862A..863F resets ball XY to the goal-area edge while leaving $05FE untouched.
            s.current.field.ball_x = s.current.field.side ? std::uint8_t{80} : std::uint8_t{176};
            s.current.field.ball_y = std::uint8_t{128};
        }
        s.current.field.selected_defenders = 0;
        s.phase = Phase::direct_keeper_recovery_pending;
    } else {
        invalid_result("Direct script12 post-script result code out of range");
    }

    validate_classic_direct_keeper_result(out.state);
    return out;
}

ClassicDirectKeeperResultAdvance acknowledge_classic_direct_keeper_dribble_finish(
    const PhaseSessionState& input, const ShotContent& content,
    const ClassicDirectKeeperResultObservation& observation) {
    validate_classic_direct_keeper_result(input);
    if (input.phase != Phase::direct_keeper_dribble_result_pending) {
        invalid_result("Direct script13 dribble finish requires direct_keeper_dribble_result_pending");
    }
    validate_result_observation_common(observation, false, false);

    ClassicDirectKeeperResultAdvance out{input};
    auto& s = out.state;
    apply_presentation_and_random(s, observation);

    if (s.area_sequence_result < 2u) {
        if ((s.recovery->special_owner_flags & 128u) && s.current.field.ball_owner == 20u) {
            // $1A:8955..896C: JSR $9070 clears $044C/$03F1, JSR $85E3 scores without $8BD4 XP, runs script 71 ($47).
            s.recovery->special_owner_flags = 0;
            s.current.field.roster[20u].stamina &= 0xff00u;
            apply_goal_85e3(out, 71u);
        } else {
            apply_goal_outcome(out, content);
        }
    } else if (s.area_sequence_result == 2u) {
        s.phase = Phase::direct_keeper_recovery_pending;
    } else {
        invalid_result("Direct script13 result code out of range");
    }

    validate_classic_direct_keeper_result(out.state);
    return out;
}
}
