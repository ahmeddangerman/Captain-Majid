#include "research_protocol.hpp"
#include "captain/action_strength.hpp"
#include "captain/defender_contact.hpp"
#include "captain/shot_power.hpp"
#include "captain/goalkeeper.hpp"
#include "captain/energy.hpp"
#include "captain/keeper_state.hpp"
#include "captain/reference_random.hpp"
#include "captain/shot_outcome.hpp"
#include "captain/defender_outcome.hpp"
#include "captain/ball_recovery.hpp"
#include "captain/defender_selection.hpp"
#include "captain/field_defender_preparation.hpp"
#include "captain/player_movement.hpp"
#include "captain/match_clock.hpp"
#include "captain/field_interruption.hpp"
#include "captain/keeper_outcome_session.hpp"
#include "captain/classic_agy_tactics.hpp"
#include "captain/classic_penalty_order.hpp"
#include "captain/classic_penalty_round.hpp"
#include "captain/classic_result.hpp"
#include "captain/special_move_selection.hpp"
#include "captain/special_move_session.hpp"
#include "captain/contact_prelude.hpp"
#include "captain/kickoff_formation.hpp"
#include "captain/boundary_restart_content.hpp"
#include "captain/boundary_restart_session.hpp"
#include "captain/capture_clearance.hpp"
#include "captain/classic_agy_tactics.hpp"
#include "captain/classic_fixture_content.hpp"
#include "captain/classic_level_progression.hpp"
#include "captain/classic_match_completion.hpp"
#include "captain/classic_original_roster_progression.hpp"
#include "captain/approach_session.hpp"
#include "captain/attack_clock.hpp"
#include "captain/classic_field_attack_choice.hpp"
#include "captain/ball_step.hpp"
#include "captain/ball_velocity.hpp"
#include "captain/boundary_restart_session.hpp"
#include "captain/classic_agy_match_flow.hpp"
#include "captain/classic_agy_match_stats.hpp"
#include "captain/classic_agy_password.hpp"
#include "captain/classic_original_password.hpp"
#include "captain/field_encounter_session.hpp"
#include "captain/flight_contact.hpp"
#include "captain/general_pass_session.hpp"
#include "captain/match_save.hpp"
#include "captain/match_client.hpp"
#include "captain/period_session.hpp"
#include "captain/classic_direct_keeper_result.hpp"
#include "captain/classic_direct_keeper_session.hpp"
#include "captain/complete_prepared_shot.hpp"
#include "captain/control_tick.hpp"
#include "captain/field_handoff.hpp"
#include "captain/field_phase.hpp"
#include "captain/field_player_profile.hpp"
#include "captain/field_targets.hpp"
#include "captain/foul_wall_session.hpp"
#include "captain/goal_foul_session.hpp"
#include "captain/keeper_save_session.hpp"
#include "captain/keeper_session.hpp"
#include "captain/pass_distance.hpp"
#include "captain/prepared_field_shot.hpp"
#include "captain/prepared_keeper.hpp"
#include "captain/selected_dispatch.hpp"
#include "captain/shot_content.hpp"
#include "captain/classic_roster_setup.hpp"
#include "captain/classic_agy_save_slots.hpp"
#include "captain/prepared_attack.hpp"
#include "captain/restart_options.hpp"
#include "captain/classic_penalty_session.hpp"
#include "captain/classic_original_penalty_session.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/match_runtime.hpp"
#include "captain/classic_fixture_catalog.hpp"
#include "captain/classic_fixture_roster.hpp"
#include "captain/classic_lifecycle.hpp"
#include "captain/classic_campaign.hpp"
#include "captain/classic_original_campaign_progression.hpp"
#include "captain/field_comparison_content.hpp"
#include "captain/special_move_phase.hpp"
#include "captain/classic_result_routes.hpp"

#include <array>
#include <charconv>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace {
bool number(const std::string& token, std::uint32_t& value) {
    if (token.empty()) return false;
    // from_chars rejects signs/overflow; require consumption of the entire token.
    const auto parsed = std::from_chars(token.data(), token.data() + token.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == token.data() + token.size();
}

bool next_number(std::istringstream& stream, std::uint32_t& value,
                 std::uint32_t maximum = 255) {
    std::string token;
    return (stream >> token) && number(token, value) && value <= maximum;
}

template<std::size_t N>
bool read_fields(std::istringstream& stream, std::array<std::uint32_t, N>& values,
                 std::size_t word_fields = 0) {
    std::string token;
    for (std::size_t i = 0; i < N; ++i) {
        if (!(stream >> token) || !number(token, values[i]) ||
            values[i] > (i < word_fields ? 65535u : 255u)) return false;
    }
    return !(stream >> token);
}

template<std::size_t N>
std::string format_fields(const std::array<unsigned, N>& values) {
    std::string result;
    for (std::size_t i = 0; i < N; ++i) {
        if (i) result += ' ';
        result += std::to_string(values[i]);
    }
    return result;
}

bool defender_input(std::istringstream& stream, captain::DefenderContactInput& input) {
    std::array<std::uint32_t, 15> values{};
    if (!read_fields(stream, values, 2) || values[6] > 1 || values[7] > 1) return false;
    input = {static_cast<std::uint16_t>(values[0]), static_cast<std::uint16_t>(values[1]),
             static_cast<std::uint8_t>(values[2]), static_cast<std::uint8_t>(values[3]),
             static_cast<std::uint8_t>(values[4]), static_cast<std::uint8_t>(values[5]),
             values[6] != 0, values[7] != 0,
             static_cast<std::uint8_t>(values[8]), static_cast<std::uint8_t>(values[9]),
             static_cast<std::uint8_t>(values[10]),
             {static_cast<std::uint8_t>(values[11]), static_cast<std::uint8_t>(values[12]),
              static_cast<std::uint8_t>(values[13]), static_cast<std::uint8_t>(values[14])}};
    return true;
}

bool defender_output(std::istringstream& stream, std::string& output) {
    captain::DefenderContactInput input{};
    if (!defender_input(stream, input)) return false;
    try {
        const auto result = captain::calculate_defender_contact(input);
        const std::array<unsigned, 8> values{result.defender_power, result.strength, result.loss,
            result.score, result.result_code, result.incoming_power, result.subtype,
            result.special ? 1u : 0u};
        output = format_fields(values);
        return true;
    } catch (const std::invalid_argument&) {
        return false;
    }
}

bool research_output(const std::string& command, std::istringstream& stream, std::string& output) {
    if (command == "misugifatigue") {
        std::array<std::uint32_t, 44> v{};
        std::string token;
        for (std::size_t i = 0; i < v.size(); ++i) {
            const std::uint32_t max_val = (i >= 2u && (i - 2u) % 2u == 1u) ? 65535u : 255u;
            if (!(stream >> token) || !number(token, v[i]) || v[i] > max_val) return false;
        }
        if (stream >> token) return false;
        auto active = std::make_unique<captain::FieldRoster>();
        auto bench = std::make_unique<captain::ClassicBenchState>();
        bench->campaign = static_cast<std::uint8_t>(v[0]);
        for (std::size_t i = 0; i < 11u; ++i) {
            (*active)[i].type = static_cast<std::uint8_t>(v[2u + 2u * i]);
            (*active)[i].stamina = static_cast<std::uint16_t>(v[3u + 2u * i]);
        }
        for (std::size_t i = 0; i < 10u; ++i) {
            bench->slots[i].type = static_cast<std::uint8_t>(v[24u + 2u * i]);
            bench->slots[i].stamina = static_cast<std::uint16_t>(v[25u + 2u * i]);
        }
        try {
            const auto next44d = captain::apply_classic_post_match_misugi_fatigue(
                *active, *bench, static_cast<std::uint8_t>(v[1]));
            output = std::to_string(static_cast<unsigned>(next44d));
            return true;
        } catch (const std::invalid_argument&) { return false; }
    }
    if (command == "keeperrecovery") {
        std::array<std::uint32_t, 9> v{};
        if (!read_fields(stream, v)) return false;
        captain::KeeperRecoverySnapshot snapshot{};
        snapshot.keepers[0] = {0u, static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[0])};
        snapshot.keepers[1] = {0u, static_cast<std::uint8_t>(v[5]), static_cast<std::uint8_t>(v[4]), static_cast<std::uint8_t>(v[3])};
        snapshot.shared_flags = static_cast<std::uint8_t>(v[6]);
        snapshot.shared_timer = static_cast<std::uint8_t>(v[7]);
        const auto next = captain::advance_keeper_recovery(snapshot, static_cast<std::uint8_t>(v[8]));
        output = format_fields(std::array<unsigned, 8>{
            next.keepers[0].stun, next.keepers[0].penalty, next.keepers[0].penalty_duration,
            next.keepers[1].stun, next.keepers[1].penalty, next.keepers[1].penalty_duration,
            next.shared_flags, next.shared_timer});
        return true;
    }
    if (command == "clockstep") {
        std::array<std::uint32_t, 7> values{};
        if (!read_fields(stream, values, 1)) return false;
        const auto result = captain::advance_match_clock({static_cast<std::uint16_t>(values[0]),
            static_cast<std::uint8_t>(values[1]), static_cast<std::uint8_t>(values[2]),
            static_cast<std::uint8_t>(values[3]), static_cast<std::uint8_t>(values[4])},
            static_cast<std::uint8_t>(values[5]), static_cast<std::uint8_t>(values[6]));
        output = format_fields(std::array<unsigned, 8>{result.state.remaining, result.state.extra_time,
            result.state.flags, result.state.script_flags, result.state.ball_mode,
            static_cast<unsigned>(result.continuation), result.request_clock_display ? 1u : 0u,
            result.request_warning_cue ? 1u : 0u});
        return true;
    }
    if (command == "playermove") {
        std::array<std::uint32_t, 7> prefix{};
        for (std::size_t i = 0; i < prefix.size(); ++i)
            if (!next_number(stream, prefix[i], i < 3 ? 65535 : 255)) return false;
        captain::MovementGeometryContent content{};
        std::uint32_t value{};
        for (auto& threshold : content.direction_thresholds) {
            if (!next_number(stream, value, 65535)) return false;
            threshold = static_cast<std::uint16_t>(value);
        }
        for (auto& sign : content.axis_signs) {
            if (!next_number(stream, value, 2)) return false;
            sign = static_cast<std::uint8_t>(value);
        }
        std::string extra;
        if (stream >> extra) return false;
        try {
            const auto result = captain::advance_field_player({
                {static_cast<std::uint16_t>(prefix[0]), static_cast<std::uint16_t>(prefix[1]),
                 static_cast<std::uint8_t>(prefix[3]), static_cast<std::uint8_t>(prefix[4])},
                static_cast<std::uint16_t>(prefix[2]), static_cast<std::uint8_t>(prefix[5]),
                static_cast<std::uint8_t>(prefix[6])}, content);
            output = format_fields(std::array<unsigned, 6>{result.player.x, result.player.y,
                result.player.target_cell, result.player.status, result.direction, result.iterations});
            return true;
        } catch (const std::invalid_argument&) { return false; }
    }
    if (command == "fieldaxis") {
        std::array<std::uint32_t, 3> values{};
        if (!read_fields(stream, values, 2) || values[2] > 1) return false;
        output = std::to_string(captain::advance_field_coordinate(
            static_cast<std::uint16_t>(values[0]), static_cast<std::uint16_t>(values[1]),
            static_cast<captain::FieldAxis>(values[2])));
        return true;
    }
    if (command == "defenderprep") {
        std::array<std::uint32_t, 4> prefix{};
        for (auto& value : prefix)
            if (!next_number(stream, value)) return false;
        captain::FieldDefenderPreparationInput input{};
        input.defense_action = static_cast<std::uint8_t>(prefix[0]);
        input.situation = static_cast<std::uint8_t>(prefix[1]);
        input.subtype = static_cast<std::uint8_t>(prefix[2]);
        input.level = static_cast<std::uint8_t>(prefix[3]);
        std::uint32_t value{};
        for (auto& skill : input.base_skills) {
            if (!next_number(stream, value)) return false;
            skill = static_cast<std::uint8_t>(value);
        }
        captain::FieldDefenseContent content{};
        for (auto& selectors : content.skill_selectors)
            for (auto& selector : selectors) {
                if (!next_number(stream, value)) return false;
                selector = static_cast<std::uint8_t>(value);
            }
        for (auto& moves : content.moves) {
            std::uint32_t count{};
            if (!next_number(stream, count, 64)) return false;
            for (std::uint32_t i = 0; i < count; ++i) {
                std::array<std::uint32_t, 4> fields{};
                for (auto& field : fields)
                    if (!next_number(stream, field)) return false;
                moves.push_back({static_cast<std::uint8_t>(fields[0]),
                    static_cast<std::uint8_t>(fields[1]), static_cast<std::uint8_t>(fields[2]),
                    static_cast<std::uint8_t>(fields[3])});
            }
        }
        for (auto& strength : content.strength_curve) {
            if (!next_number(stream, value)) return false;
            strength = static_cast<std::uint8_t>(value);
        }
        std::string extra;
        if (stream >> extra) return false;
        try {
            const auto r = captain::prepare_field_defender(input, content);
            output = format_fields(std::array<unsigned, 5>{r.skill_selector, r.skill_index,
                r.base_strength, r.move_effect, r.stamina_cost});
            return true;
        } catch (const std::invalid_argument&) { return false; }
    }
    if (command == "defenderselection") {
        std::array<std::uint32_t, 4> prefix{};
        for (auto& value : prefix)
            if (!next_number(stream, value)) return false;
        if (prefix[0] != 0 && prefix[0] != 11) return false;
        captain::DefenderSelectionInput input{};
        input.possession_side = static_cast<std::uint8_t>(prefix[0]);
        input.ball_x = static_cast<std::uint8_t>(prefix[1]);
        input.ball_y = static_cast<std::uint8_t>(prefix[2]);
        input.radius = static_cast<std::uint8_t>(prefix[3]);
        for (auto& player : input.players) {
            std::array<std::uint32_t, 3> fields{};
            if (!next_number(stream, fields[0]) || !next_number(stream, fields[1]) ||
                !next_number(stream, fields[2], 1)) return false;
            player = {static_cast<std::uint8_t>(fields[0]),
                static_cast<std::uint8_t>(fields[1]), fields[2] != 0};
        }
        std::string extra;
        if (stream >> extra) return false;
        try {
            const auto selected = captain::select_field_defenders(input);
            output = std::to_string(selected.size());
            for (const auto player_id : selected) {
                output += ' ';
                output += std::to_string(player_id);
            }
            return true;
        } catch (const std::invalid_argument&) { return false; }
    }
    if (command == "ballrecovery") {
        std::array<std::uint32_t, 8> prefix{};
        for (std::size_t i = 0; i < prefix.size(); ++i) {
            const auto maximum = i == 6 ? 1u : (i == 7 ? 10u : 255u);
            if (!next_number(stream, prefix[i], maximum)) return false;
        }
        captain::BallRecoveryInput input{};
        input.ball_x = static_cast<std::uint8_t>(prefix[0]);
        input.ball_y = static_cast<std::uint8_t>(prefix[1]);
        input.ball_owner = static_cast<std::uint8_t>(prefix[2]);
        input.opposing_player = static_cast<std::uint8_t>(prefix[3]);
        input.random_e2 = static_cast<std::uint8_t>(prefix[4]);
        input.random_e3 = static_cast<std::uint8_t>(prefix[5]);
        input.ball_update_active = prefix[6] != 0;
        for (auto& player : input.players) {
            std::array<std::uint32_t, 3> fields{};
            if (!next_number(stream, fields[0]) || !next_number(stream, fields[1]) ||
                !next_number(stream, fields[2], 1)) return false;
            player = {static_cast<std::uint8_t>(fields[0]),
                static_cast<std::uint8_t>(fields[1]), fields[2] != 0};
        }
        for (std::uint32_t i = 0; i < prefix[7]; ++i) {
            std::array<std::uint32_t, 2> fields{};
            if (!next_number(stream, fields[0], 21) || !next_number(stream, fields[1])) return false;
            input.selected_defenders.push_back({static_cast<std::uint8_t>(fields[0]),
                static_cast<std::uint8_t>(fields[1])});
        }
        std::string extra;
        if (stream >> extra) return false;
        try {
            const auto result = captain::recover_ball(input);
            output = format_fields(std::array<unsigned, 6>{result.ball_x, result.ball_y,
                result.ball_owner, result.possession_side, result.attack_subtype,
                result.direct_defender_capture ? 1u : 0u});
            return true;
        } catch (const std::invalid_argument&) { return false; }
    }
    if (command == "defenderoutcome") {
        std::array<std::uint32_t, 5> v{};
        if (!read_fields(stream, v) || v[0] > 3) return false;
        try {
            const auto r = captain::resolve_defender_outcome({
                static_cast<std::uint8_t>(v[0]), static_cast<std::uint8_t>(v[1]),
                static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[3]),
                static_cast<std::uint8_t>(v[4])});
            output = format_fields(std::array<unsigned, 3>{static_cast<unsigned>(r.route),
                r.possession_side, r.ball_owner});
            return true;
        } catch (const std::invalid_argument&) { return false; }
    }
    if (command == "fieldinterruption") {
        std::array<std::uint32_t, 32> v{};
        if (!read_fields(stream, v)) return false;
        captain::FieldInterruptionInput input{};
        input.result_code = static_cast<std::uint8_t>(v[0]);
        input.selected_defenders = static_cast<std::uint8_t>(v[1]);
        input.defender_id = static_cast<std::uint8_t>(v[2]);
        input.defense_action = static_cast<std::uint8_t>(v[3]);
        input.possession_side = static_cast<std::uint8_t>(v[4]);
        input.ball_x = static_cast<std::uint8_t>(v[5]);
        input.ball_y = static_cast<std::uint8_t>(v[6]);
        input.random_first = static_cast<std::uint8_t>(v[7]);
        for (std::size_t i = 0; i < 22u; ++i) {
            input.state.status[i] = static_cast<std::uint8_t>(v[8u + i]);
        }
        input.state.keeper_penalties[0] = static_cast<std::uint8_t>(v[30]);
        input.state.keeper_penalties[1] = static_cast<std::uint8_t>(v[31]);
        try {
            const auto r = captain::resolve_field_interruption(input);
            std::array<unsigned, 29> out{};
            out[0] = r.result_code;
            out[1] = r.triggered ? 1u : 0u;
            out[2] = r.restart.has_value() ? 1u : 0u;
            out[3] = r.restart ? static_cast<unsigned>(r.restart->route) : 255u;
            out[4] = r.restart ? r.restart->situation : 255u;
            for (std::size_t i = 0; i < 22u; ++i) out[5u + i] = r.state.status[i];
            out[27] = r.state.keeper_penalties[0];
            out[28] = r.state.keeper_penalties[1];
            output = format_fields(out);
            return true;
        } catch (const std::invalid_argument&) { return false; }
    }
    if (command == "reboundboundary") {
        std::array<std::uint32_t, 34> v{};
        if (!read_fields(stream, v)) return false;
        const auto side = static_cast<std::uint8_t>(v[0]);
        const auto owner = static_cast<std::uint8_t>(v[1]);
        const auto ball_x = static_cast<std::uint8_t>(v[2]);
        const auto ball_y = static_cast<std::uint8_t>(v[3]);
        if (ball_x < 48 || ball_x >= 208 || ball_y < 80 || ball_y >= 176) return false;
        auto state = std::make_unique<captain::PhaseSessionState>();
        state->phase = captain::FieldSessionPhase::ball_recovery;
        state->action = captain::ActionContext{};
        state->control = captain::ControlContext{};
        state->control->controlled_player = 1;
        state->scheduling = captain::SchedulingContext{};
        state->experience = captain::ExperienceState{};
        state->recovery = captain::RecoveryContext{
            static_cast<std::uint8_t>(v[6]), 0, static_cast<std::uint8_t>(v[7]), 0, 0, 0};
        auto& f = state->current.field;
        f.side = side;
        f.ball_owner = owner;
        f.ball_x = ball_x;
        f.ball_y = ball_y;
        f.ball_cell = captain::field_cell_at(ball_x, ball_y);
        f.random_first = static_cast<std::uint8_t>(v[4]);
        f.random_second = static_cast<std::uint8_t>(v[5]);
        f.keepers[0] = {0, 0, static_cast<std::uint8_t>(v[9]), static_cast<std::uint8_t>(v[8])};
        f.keepers[1] = {0, 0, static_cast<std::uint8_t>(v[11]), static_cast<std::uint8_t>(v[10])};
        for (auto& p : f.roster) p = {1, 0, 379};
        for (std::size_t idx = 0; idx < f.motion.size(); ++idx) {
            const std::uint8_t pid = static_cast<std::uint8_t>(idx < 10u ? idx + 1u : idx + 2u);
            const std::uint16_t px = static_cast<std::uint16_t>((pid < 11u ? 100u : 156u) << 8u);
            const std::uint16_t py = static_cast<std::uint16_t>(124u << 8u);
            f.motion[idx] = {px, py, 0, static_cast<std::uint8_t>(v[12u + pid])};
        }
        state->ball_trajectory = captain::BallTrajectoryContext{
            static_cast<std::uint16_t>(unsigned(ball_x) << 8u),
            static_cast<std::uint16_t>(unsigned(ball_y) << 8u),
            0, 0, 0, 0};
        auto content = std::make_unique<captain::ShotContent>();
        content->field_players.ordinary.fill(0);
        content->movement = captain::FieldPhaseContent{};
        content->movement->profiles.speeds.push_back({0, 0});
        content->movement->geometry.direction_thresholds.fill(65535);
        for (auto& row : content->movement->targets.on_ball) row.fill(240);
        for (auto& row : content->movement->targets.off_ball) row.fill(240);
        try {
            const auto r = captain::advance_session_keeper_recovery(*state, *content, 0);
            const auto& rf = r.recovery.state.current.field;
            std::array<unsigned, 34> out{};
            out[0] = r.restart.has_value() ? 1u : 0u;
            out[1] = r.restart ? static_cast<unsigned>(*r.restart) : 255u;
            out[2] = rf.ball_x;
            out[3] = rf.ball_y;
            out[4] = r.recovery.state.recovery->x_jitter_control;
            out[5] = r.recovery.special_owner_cleared ? 1u : 0u;
            out[6] = rf.side;
            out[7] = rf.ball_owner;
            out[8] = rf.keepers[0].stun;
            out[9] = rf.keepers[0].penalty;
            out[10] = rf.keepers[1].stun;
            out[11] = rf.keepers[1].penalty;
            for (std::size_t idx = 0; idx < rf.motion.size(); ++idx) {
                const std::uint8_t pid = static_cast<std::uint8_t>(idx < 10u ? idx + 1u : idx + 2u);
                out[12u + pid] = rf.motion[idx].status;
            }
            out[12u + 0u] = rf.keepers[0].stun;
            out[12u + 11u] = rf.keepers[1].stun;
            output = format_fields(out);
            return true;
        } catch (const std::invalid_argument&) { return false; }
    }
    if (command == "outcome") {
        std::array<std::uint32_t, 29> v{};
        if (!read_fields(stream, v)) return false;
        try {
            const auto r = captain::resolve_shot_outcome({
                static_cast<std::uint8_t>(v[0]), static_cast<std::uint8_t>(v[1]),
                static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[3]),
                static_cast<std::uint8_t>(v[4]), static_cast<std::uint8_t>(v[5]),
                static_cast<std::uint8_t>(v[6]), static_cast<std::uint8_t>(v[7]),
                static_cast<std::uint8_t>(v[8]), static_cast<std::uint8_t>(v[9]),
                static_cast<std::uint8_t>(v[10]), static_cast<std::uint8_t>(v[11]),
                static_cast<std::uint8_t>(v[12]), static_cast<std::uint8_t>(v[13]),
                static_cast<std::uint8_t>(v[14]), static_cast<std::uint8_t>(v[15]),
                static_cast<std::uint8_t>(v[16]), static_cast<std::uint8_t>(v[17]),
                static_cast<std::uint8_t>(v[18]), static_cast<std::uint8_t>(v[19]),
                static_cast<std::uint8_t>(v[20]),
                {static_cast<std::uint8_t>(v[21]), static_cast<std::uint8_t>(v[22]),
                 static_cast<std::uint8_t>(v[23]), static_cast<std::uint8_t>(v[24]),
                 static_cast<std::uint8_t>(v[25]), static_cast<std::uint8_t>(v[26]),
                 static_cast<std::uint8_t>(v[27]), static_cast<std::uint8_t>(v[28])}});
            output = format_fields(std::array<unsigned, 15>{static_cast<unsigned>(r.event),
                r.result_code, r.possession_side, r.ball_owner, r.left_goals, r.right_goals,
                r.keeper_timer, r.keeper_penalty, r.keeper_penalty_duration, r.keeper_stun,
                r.ball_x, r.ball_y, r.defenders, r.ball_active, r.kickoff});
            return true;
        } catch (const std::invalid_argument&) { return false; }
    }
    if (command == "energy") {
        std::array<std::uint32_t, 8> v{};
        if (!read_fields(stream, v, 2) || v[6] > 1 || v[7] > 1) return false;
        const auto r = captain::calculate_energy({static_cast<std::uint16_t>(v[0]),
            static_cast<std::uint16_t>(v[1]), static_cast<std::uint8_t>(v[2]),
            static_cast<std::uint8_t>(v[3]), static_cast<std::uint8_t>(v[4]),
            static_cast<std::uint8_t>(v[5]), v[6] != 0, v[7] != 0});
        output = format_fields(std::array<unsigned, 4>{r.stamina, r.cost,
            r.weakened ? 1u : 0u, r.carry ? 1u : 0u});
        return true;
    }
    if (command == "story") {
        std::array<std::uint32_t, 6> v{};
        if (!read_fields(stream, v)) return false;
        const auto r = captain::apply_keeper_story_override({static_cast<std::uint8_t>(v[0]),
            static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2]),
            static_cast<std::uint8_t>(v[3]), static_cast<std::uint8_t>(v[4]),
            static_cast<std::uint8_t>(v[5])});
        output = format_fields(std::array<unsigned, 3>{r.result_code, r.overridden ? 1u : 0u, r.defender_index});
        return true;
    }
    if (command == "keeperstate") {
        std::array<std::uint32_t, 7> v{};
        if (!read_fields(stream, v) || v[5] > 1 || v[6] > 1) return false;
        const auto r = captain::update_keeper_state({static_cast<std::uint8_t>(v[0]),
            static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2]),
            static_cast<std::uint8_t>(v[3]), static_cast<std::uint8_t>(v[4]), v[5] != 0, v[6] != 0});
        output = format_fields(std::array<unsigned, 3>{r.timer, r.penalty, r.penalty_duration});
        return true;
    }
    if (command == "random") {
        std::array<std::uint32_t, 7> v{};
        if (!read_fields(stream, v) || v[6] > 1) return false;
        const auto r = captain::advance_reference_random({static_cast<std::uint8_t>(v[0]),
            static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2])},
            {static_cast<std::uint8_t>(v[3]), static_cast<std::uint8_t>(v[4]),
             static_cast<std::uint8_t>(v[5]), v[6] != 0});
        output = format_fields(std::array<unsigned, 4>{r.state.index, r.state.first,
            r.state.second, r.carry ? 1u : 0u});
        return true;
    }
    if (command == "defender") return defender_output(stream, output);
    if (command == "subeligibility") {
        std::array<std::uint32_t, 14> v{};
        std::string token;
        for (std::size_t i = 0; i < v.size(); ++i) {
            const std::uint32_t max_val = (i == 7 || i == 10) ? 65535u : 255u;
            if (!(stream >> token) || !number(token, v[i]) || v[i] > max_val) return false;
        }
        if (stream >> token) return false;

        const auto campaign = static_cast<std::uint8_t>(v[0]);
        const auto subs_used = static_cast<std::uint8_t>(v[1]);
        const auto max_subs = static_cast<std::uint8_t>(v[2]);
        const auto active_slot = static_cast<std::uint8_t>(v[3]);
        const auto bench_index = static_cast<std::size_t>(v[4]);
        const auto out_type = static_cast<std::uint8_t>(v[5]);
        const auto out_lvl = static_cast<std::uint8_t>(v[6]);
        const auto out_stam = static_cast<std::uint16_t>(v[7]);
        const auto in_type = static_cast<std::uint8_t>(v[8]);
        const auto in_lvl = static_cast<std::uint8_t>(v[9]);
        const auto in_stam = static_cast<std::uint16_t>(v[10]);

        auto field = std::make_unique<captain::FieldPhaseState>();
        auto bench = std::make_unique<captain::ClassicBenchState>();
        bench->campaign = campaign;
        bench->substitutions_used = subs_used;
        bench->max_substitutions = max_subs;
        std::array<bool, 35> reserved{};
        const auto mark = [&](std::uint8_t t) {
            if (t > 0u && t < 35u) reserved[t] = true;
        };
        mark(out_type);
        mark(in_type);
        for (std::size_t i = 11; i < 14; ++i) {
            if (v[i] > 0u) {
                const auto st = static_cast<std::uint8_t>(v[i]);
                mark(st);
                bench->subbed_out_types.push_back(st);
            }
        }
        std::uint8_t next_unused = 1u;
        const auto alloc_unused = [&]() -> std::uint8_t {
            while (next_unused < 35u && reserved[next_unused]) ++next_unused;
            if (next_unused < 35u) {
                reserved[next_unused] = true;
                return next_unused++;
            }
            return 34u;
        };
        for (std::size_t slot = 0; slot < 11u; ++slot) {
            if (slot == active_slot) {
                field->roster[slot] = {out_type, out_lvl, out_stam};
            } else {
                field->roster[slot] = {alloc_unused(), 1u, 300u};
            }
        }
        for (std::size_t idx = 0; idx < captain::kClassicBenchSlotCount; ++idx) {
            if (idx == bench_index) {
                bench->slots[idx] = {in_type, in_lvl, in_stam};
            } else {
                bench->slots[idx] = {alloc_unused(), 1u, 250u};
            }
        }
        const bool eligible = captain::is_classic_bench_slot_eligible(*bench, active_slot, bench_index);
        try {
            const auto res = captain::substitute_classic_bench_player(*field, *bench, active_slot, bench_index);
            output = format_fields(std::array<unsigned, 7>{
                eligible ? 1u : 0u,
                1u,
                res.field.roster[active_slot].type,
                res.field.roster[active_slot].stamina,
                res.bench.slots[bench_index].type,
                res.bench.slots[bench_index].stamina,
                res.bench.substitutions_used});
        } catch (const std::invalid_argument&) {
            output = format_fields(std::array<unsigned, 7>{
                eligible ? 1u : 0u, 0u, 0u, 0u, 0u, 0u, 0u});
        }
        return true;
    }
    if (command == "perioddispatch") {
        std::array<std::uint32_t, 7> v{};
        if (!read_fields(stream, v)) return false;
        if (v[0] > 3u || v[3] >= 34u || (v[5] != 0u && v[5] != 11u)) return false;
        const auto period = static_cast<captain::ClassicMatchPeriod>(v[0]);
        const captain::MatchScoreContext score{static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2])};
        const captain::ClassicOriginalPeriodContext original{
            static_cast<std::uint8_t>(v[3]),
            static_cast<std::uint8_t>(v[4]),
            static_cast<std::uint8_t>(v[5]),
            static_cast<std::uint8_t>(v[6])};
        const auto res = captain::resolve_original_classic_period_end(period, score, original);
        const auto reg_clock = captain::original_classic_regulation_half_clock(original.opponent_team);
        output = format_fields(std::array<unsigned, 9>{
            static_cast<unsigned>(res.action),
            res.next_period ? static_cast<unsigned>(*res.next_period) : 255u,
            res.next_clock_remaining,
            res.next_kickoff_side,
            res.stamina_recovery_index,
            res.outcome ? static_cast<unsigned>(*res.outcome) : 255u,
            res.result_route ? static_cast<unsigned>(*res.result_route) : 255u,
            res.penalty_first_kicker_side ? static_cast<unsigned>(*res.penalty_first_kicker_side) : 255u,
            reg_clock});
        return true;
    }
    if (command == "penaltyround") {
        std::array<std::uint32_t, 7> v{};
        if (!read_fields(stream, v) || (v[1] != 0u && v[1] != 11u) || v[4] > 2u) return false;
        const captain::ClassicPenaltyRoundState before{
            static_cast<std::uint8_t>(v[0]),
            static_cast<std::uint8_t>(v[1]),
            {static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[3])}};
        const auto credited = captain::credit_classic_penalty_result(before, static_cast<std::uint8_t>(v[4]));
        const auto adv = captain::advance_classic_penalty_round(credited);
        const auto merged = captain::merge_classic_penalty_scores(
            {static_cast<std::uint8_t>(v[5]), static_cast<std::uint8_t>(v[6])},
            adv.state.goals610);
        output = format_fields(std::array<unsigned, 8>{
            adv.state.counter616,
            adv.state.current_side,
            adv.state.goals610[0],
            adv.state.goals610[1],
            adv.remaining_bound3a,
            adv.continues ? 1u : 0u,
            merged[0],
            merged[1]});
        return true;
    }
    if (command == "penaltyorder") {
        std::array<std::uint32_t, 10> v{};
        if (!read_fields(stream, v)) return false;
        try {
            const std::array<std::uint8_t, 5> sel{
                static_cast<std::uint8_t>(v[0]), static_cast<std::uint8_t>(v[1]),
                static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[3]),
                static_cast<std::uint8_t>(v[4])};
            const auto order = captain::complete_classic_penalty_kicker_order(sel);
            const auto pair = captain::classic_penalty_pair_index(static_cast<std::uint8_t>(v[5]));
            const auto kicker = captain::select_classic_penalty_order_kicker(
                order, static_cast<std::uint8_t>(v[6]), static_cast<std::uint8_t>(v[7]));
            const auto first_side = captain::classic_penalty_order_first_side(
                static_cast<std::uint8_t>(v[8]), static_cast<std::uint8_t>(v[9]));
            output = format_fields(std::array<unsigned, 13>{
                kicker, pair, first_side,
                order.ids[0], order.ids[1], order.ids[2], order.ids[3], order.ids[4],
                order.ids[5], order.ids[6], order.ids[7], order.ids[8], order.ids[9]});
        } catch (const std::invalid_argument&) {
            output = "reject";
        }
        return true;
    }
    if (command == "specialmenu") {
        std::array<std::uint32_t, 8> v{};
        std::string token;
        for (std::size_t i = 0; i < v.size(); ++i) {
            const std::uint32_t max_val = (i == 6u) ? 65535u : 255u;
            if (!(stream >> token) || !number(token, v[i]) || v[i] > max_val) return false;
        }
        if (stream >> token) return false;

        const bool is_attack = v[0] != 0u;
        const auto action = static_cast<std::uint8_t>(v[1]);
        const auto raw_subtype = static_cast<std::uint8_t>(v[2]);
        const auto cost_low = static_cast<std::uint8_t>(v[3]);
        const auto cost_high_flags = static_cast<std::uint8_t>(v[4]);
        const auto effect = static_cast<std::uint8_t>(v[5]);
        const auto stamina = static_cast<std::uint16_t>(v[6]);
        const auto ball_variant = static_cast<std::uint8_t>(v[7]);
        if (v[0] > 1u || action >= (is_attack ? 4u : 3u) || raw_subtype > 63u || ball_variant > 2u) return false;

        captain::SpecialMoveMenuState menu{};
        menu.actor_slot = 0u;
        menu.name_space = is_attack ? captain::SpecialMoveNamespace::field_attack
                                    : captain::SpecialMoveNamespace::field_defense;
        menu.action = action;
        menu.stage = captain::SpecialMoveMenuStage::raw_returned;
        if (raw_subtype == 0u && is_attack) {
            menu.uses_chooser = false;
            menu.chooser.result = std::uint8_t{0};
        } else if (raw_subtype == 0u) {
            menu.uses_chooser = true;
            menu.chooser.special_options = {std::uint8_t{1}};
            menu.chooser.cursor = 0u;
            menu.chooser.result = std::uint8_t{0};
        } else {
            menu.uses_chooser = true;
            menu.chooser.special_options = {raw_subtype};
            menu.chooser.cursor = 1u;
            menu.chooser.result = raw_subtype;
        }

        std::vector<captain::FieldDefenseMove> moves(static_cast<std::size_t>(raw_subtype) + 1u);
        moves[raw_subtype] = captain::FieldDefenseMove{effect, 0u, cost_low, cost_high_flags};
        const auto inspected = captain::inspect_special_move_menu(menu, stamina, moves);
        unsigned normalized = 255u;
        if (is_attack && action == 0u && inspected.inspection && inspected.inspection->affordable) {
            const auto norm = captain::normalize_special_move_attack(inspected, ball_variant);
            if (norm.normalized_subtype) normalized = *norm.normalized_subtype;
        }
        output = format_fields(std::array<unsigned, 5>{
            (inspected.inspection && inspected.inspection->affordable) ? 1u : 0u,
            inspected.inspection ? inspected.inspection->raw_cost : 0u,
            inspected.inspection ? inspected.inspection->effect : 0u,
            inspected.inspection ? inspected.inspection->flags : 0u,
            normalized});
        return true;
    }
    if (command == "contactprelude") {
        std::array<std::uint32_t, 63> v{};
        std::string token;
        for (std::size_t i = 0; i < v.size(); ++i) {
            const std::uint32_t max_val = (i == 5u) ? 65535u : 255u;
            if (!(stream >> token) || !number(token, v[i]) || v[i] > max_val) return false;
        }
        if (stream >> token) return false;

        auto in = std::make_unique<captain::ContactPreludeInput>();
        in->state.field.side = static_cast<std::uint8_t>(v[0]);
        in->state.field.ball_owner = static_cast<std::uint8_t>(v[1]);
        in->defender_id = static_cast<std::uint8_t>(v[2]);
        in->defense_action = static_cast<std::uint8_t>(v[3]);
        in->affect_defender = v[4] != 0u;
        in->state.clock.remaining = static_cast<std::uint16_t>(v[5]);
        in->state.clock.extra_time = static_cast<std::uint8_t>(v[6]);
        in->state.clock.flags = static_cast<std::uint8_t>(v[7]);
        in->state.clock.script_flags = static_cast<std::uint8_t>(v[8]);
        in->state.clock.ball_mode = static_cast<std::uint8_t>(v[9]);
        in->state.field.random_first = static_cast<std::uint8_t>(v[10]);
        if (in->state.field.ball_owner != 0u && in->state.field.ball_owner != 11u &&
            in->state.field.ball_owner <= 21u) {
            in->state.field.motion[captain::field_motion_index(in->state.field.ball_owner)].status =
                static_cast<std::uint8_t>(v[11]);
        }
        if (in->defender_id != 0u && in->defender_id != 11u && in->defender_id <= 21u) {
            in->state.field.motion[captain::field_motion_index(in->defender_id)].status =
                static_cast<std::uint8_t>(v[12]);
        }
        in->state.field.keepers[0] = {0u, static_cast<std::uint8_t>(v[14]), static_cast<std::uint8_t>(v[15]),
            static_cast<std::uint8_t>(v[13])};
        in->state.field.keepers[1] = {0u, static_cast<std::uint8_t>(v[17]), static_cast<std::uint8_t>(v[18]),
            static_cast<std::uint8_t>(v[16])};
        in->state.shared_recovery_flags = static_cast<std::uint8_t>(v[19]);
        in->state.shared_recovery_timer = static_cast<std::uint8_t>(v[20]);
        in->state.field.elapsed = static_cast<std::uint8_t>(v[21]);

        captain::ContactPreludeContent content{};
        for (std::size_t i = 0; i < 14u; ++i) content.field_elapsed[i] = static_cast<std::uint8_t>(v[22u + i]);
        for (std::size_t i = 0; i < 14u; ++i) content.keeper_elapsed[i] = static_cast<std::uint8_t>(v[36u + i]);
        for (std::size_t i = 0; i < 7u; ++i) content.defender_status[i] = static_cast<std::uint8_t>(v[50u + i]);
        std::array<std::uint8_t, 6> empty_elapsed{};
        for (std::size_t i = 0; i < 6u; ++i) empty_elapsed[i] = static_cast<std::uint8_t>(v[57u + i]);

        try {
            const auto r = captain::apply_contact_prelude(*in, content, empty_elapsed);
            const unsigned out_owner_status =
                (r.state.field.ball_owner != 0u && r.state.field.ball_owner != 11u)
                    ? r.state.field.motion[captain::field_motion_index(r.state.field.ball_owner)].status
                    : 0u;
            const unsigned out_def_status =
                (in->defender_id != 0u && in->defender_id != 11u)
                    ? r.state.field.motion[captain::field_motion_index(in->defender_id)].status
                    : 0u;
            output = format_fields(std::array<unsigned, 17>{
                r.elapsed_step,
                out_owner_status,
                out_def_status,
                r.state.field.keepers[0].stun,
                r.state.field.keepers[0].penalty_duration,
                r.state.field.keepers[0].penalty,
                r.state.field.keepers[1].stun,
                r.state.field.keepers[1].penalty_duration,
                r.state.field.keepers[1].penalty,
                r.state.shared_recovery_flags,
                r.state.shared_recovery_timer,
                r.clock.state.remaining,
                r.clock.state.extra_time,
                r.clock.state.flags,
                r.clock.state.script_flags,
                r.clock.state.ball_mode,
                r.state.field.elapsed});
            return true;
        } catch (const std::invalid_argument&) { return false; }
    }
    if (command == "restartformation") {
        // 3 header fields + 220 cell bytes (10x22) + 10 taker_cells + 44 position words (22x2) = 277 ints.
        std::uint32_t side = 0, taker = 0, selection = 0;
        if (!next_number(stream, side) || !next_number(stream, taker) || !next_number(stream, selection)) {
            return false;
        }
        auto content = std::make_unique<captain::RestartFormationContent>();
        content->extended_corner_cells.emplace();
        content->extended_corner_taker_cells.emplace();
        std::uint32_t val = 0;
        for (std::size_t row = 0; row < 10u; ++row) {
            for (std::size_t slot = 0; slot < 22u; ++slot) {
                if (!next_number(stream, val)) return false;
                if (row < 8u) content->cells[row][slot] = static_cast<std::uint8_t>(val);
                else (*content->extended_corner_cells)[row - 8u][slot] = static_cast<std::uint8_t>(val);
            }
        }
        for (std::size_t row = 0; row < 10u; ++row) {
            if (!next_number(stream, val)) return false;
            if (row < 8u) content->taker_cells[row] = static_cast<std::uint8_t>(val);
            else (*content->extended_corner_taker_cells)[row - 8u] = static_cast<std::uint8_t>(val);
        }
        std::array<captain::KickoffPosition, 22> positions{};
        for (auto& pos : positions) {
            std::uint32_t x16 = 0, y16 = 0;
            if (!next_number(stream, x16, 65535u) || !next_number(stream, y16, 65535u)) return false;
            pos = {static_cast<std::uint16_t>(x16), static_cast<std::uint16_t>(y16)};
        }
        std::string extra;
        if (stream >> extra) return false;
        try {
            const auto placed = captain::place_restart_formation(
                positions, static_cast<std::uint8_t>(side), static_cast<std::uint8_t>(taker),
                static_cast<std::uint8_t>(selection), *content);
            output.clear();
            for (std::size_t i = 0; i < 22u; ++i) {
                if (i) output += ' ';
                output += std::to_string(placed[i].x);
                output += ' ';
                output += std::to_string(placed[i].y);
            }
            return true;
        } catch (const std::invalid_argument&) { return false; }
    }
    if (command == "skill") {
        std::array<std::uint32_t, 3> v{};
        if (!read_fields(stream, v)) return false;
        output = std::to_string(captain::standard_skill_index(v[0], v[1], v[2]));
        return true;
    }
    if (command == "action") {
        std::array<std::uint32_t, 6> v{};
        if (!read_fields(stream, v, 1) || v[3] > 1 || v[5] > 1) return false;
        const auto result = captain::calculate_action_power({static_cast<std::uint16_t>(v[0]),
            static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2]), v[3] != 0,
            static_cast<std::uint8_t>(v[4]), v[5] != 0});
        output = format_fields(std::array<unsigned, 4>{result.base, result.multiplier, result.power, result.subtype});
        return true;
    }
    if (command == "keeper") {
        std::array<std::uint32_t, 18> v{};
        if (!read_fields(stream, v, 2) || v[6] > 1) return false;
        try {
            const auto result = captain::calculate_goalkeeper({static_cast<std::uint16_t>(v[0]),
                {static_cast<std::uint16_t>(v[1]), static_cast<std::uint8_t>(v[2]),
                 static_cast<std::uint8_t>(v[3]), static_cast<std::uint8_t>(v[4]),
                 static_cast<std::uint8_t>(v[5]), v[6] != 0, false,
                 static_cast<std::uint8_t>(v[8]), static_cast<std::uint8_t>(v[9]),
                 static_cast<std::uint8_t>(v[10])},
                static_cast<std::uint8_t>(v[7]), static_cast<std::uint8_t>(v[11]),
                static_cast<std::uint8_t>(v[12]), static_cast<std::uint8_t>(v[13]),
                {static_cast<std::uint8_t>(v[14]), static_cast<std::uint8_t>(v[15]),
                 static_cast<std::uint8_t>(v[16]), static_cast<std::uint8_t>(v[17])}});
            output = format_fields(std::array<unsigned, 8>{result.base, result.strength, result.ratio,
                result.state_adjustment, result.score, result.result_code, result.subtype,
                result.special ? 1u : 0u});
            return true;
        } catch (const std::invalid_argument&) { return false; }
    }
    return false;
}

}

namespace captain::research {
std::optional<std::string> evaluate(std::string_view command, std::string_view fields) {
    std::istringstream input{std::string(fields)};
    std::string output;
    if (!research_output(std::string(command), input, output)) return std::nullopt;
    return output;
}

int run_special_selection_batch(const char* suffix_path) {
    if (!suffix_path) return 2;
    std::ifstream source(suffix_path, std::ios::binary);
    if (!source) return 2;
    auto content = std::make_unique<captain::SpecialMoveContent>();
    try {
        captain::read_special_move_content(source, *content);
    } catch (const std::invalid_argument&) {
        return 2;
    }
    if (source.peek() != std::char_traits<char>::eof() || source.bad()) return 2;

    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::array<std::uint32_t, 19> v{};
        if (!read_fields(stream, v) || v[0] > 2u) return 1;
        captain::SpecialMoveSelectionInput query{};
        query.name_space = static_cast<captain::SpecialMoveNamespace>(v[0]);
        query.action = static_cast<std::uint8_t>(v[1]);
        query.raw_type = static_cast<std::uint8_t>(v[2]);
        query.ball_variant = static_cast<std::uint8_t>(v[3]);
        query.mode446 = static_cast<std::uint8_t>(v[4]);
        query.route621 = static_cast<std::uint8_t>(v[5]);
        query.story2b = static_cast<std::uint8_t>(v[6]);
        query.flags448 = static_cast<std::uint8_t>(v[7]);
        query.flags449 = static_cast<std::uint8_t>(v[8]);
        for (std::size_t i = 0; i < 10u; ++i) {
            query.home_types[i] = static_cast<std::uint8_t>(v[9u + i]);
        }
        try {
            const auto options = captain::select_special_move_options(query, *content);
            std::cout << options.size();
            for (const auto opt : options) std::cout << ' ' << static_cast<unsigned>(opt);
            std::cout << '\n';
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_aerial_loose_batch(const captain::ShotContent& content) {
    if (!content.approach || !content.movement || !content.experience) return 2;
    auto state = std::make_unique<captain::PhaseSessionState>();
    auto primary = std::make_unique<captain::PlayerProfileMappings>();
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "approach") {
                std::array<std::uint32_t, 5> v{};
                if (!read_fields(stream, v)) return 1;
                *state = captain::PhaseSessionState{};
                state->phase = captain::FieldSessionPhase::shot_approach_ready;
                state->experience = captain::ExperienceState{};
                state->recovery = captain::RecoveryContext{};
                state->recovery->attack_subtype = static_cast<std::uint8_t>(v[3]);
                state->recovery->opposing_player = static_cast<std::uint8_t>(v[0] ? 2u : 12u);
                state->control = captain::ControlContext{};
                state->control->controlled_player = 1u;
                state->scheduling = captain::SchedulingContext{};
                state->scheduling->selected_ids = {static_cast<std::uint8_t>(v[0] ? 2u : 12u), 0, 0, 0, 0};
                state->action = captain::ActionContext{};
                state->shot_progress = captain::ShotContactProgress{1u, 0u, static_cast<std::uint8_t>(v[0] ? 2u : 12u), 0u, 0u};
                auto& f = state->current.field;
                f.side = static_cast<std::uint8_t>(v[0]);
                f.ball_owner = static_cast<std::uint8_t>(v[0] + 2u);
                f.ball_x = static_cast<std::uint8_t>(v[1]);
                f.ball_y = static_cast<std::uint8_t>(v[2]);
                f.selected_defenders = 1u;
                f.random_first = static_cast<std::uint8_t>(v[4]);
                state->current.clock.remaining = 448u;
                const auto r = std::make_unique<captain::SessionApproachResult>(
                    captain::prepare_session_shot_approach(*state, *content.approach));
                std::cout << static_cast<unsigned>(r->state.phase) << ' '
                          << static_cast<unsigned>(r->approach.distance_adjustment) << ' '
                          << static_cast<unsigned>(r->approach.destination_cell) << ' '
                          << static_cast<unsigned>(r->approach.target_x) << ' '
                          << static_cast<unsigned>(r->approach.target_y) << ' '
                          << static_cast<unsigned>(r->approach.random_first) << ' '
                          << (r->approach.loose_ball ? 1u : 0u) << '\n';
            } else if (cmd == "handoff") {
                std::array<std::uint32_t, 12> v{};
                if (!read_fields(stream, v, 2)) return 1;
                auto in = std::make_unique<captain::FieldContactHandoffInput>();
                in->incoming_power = static_cast<std::uint16_t>(v[0]);
                in->initial_result_code = static_cast<std::uint8_t>(v[1]);
                in->possession_side = static_cast<std::uint8_t>(v[2]);
                in->ball_owner = static_cast<std::uint8_t>(v[3]);
                in->defender_id = static_cast<std::uint8_t>(v[4]);
                in->defense_action = static_cast<std::uint8_t>(v[5]);
                if (v[6] != 0u) {
                    in->contacts.push_back({
                        static_cast<std::uint16_t>(v[7]), static_cast<std::uint16_t>(v[8]),
                        static_cast<std::uint8_t>(v[9]), static_cast<std::uint8_t>(v[10]),
                        16u, 0u, false, false, 0u, static_cast<std::uint8_t>(v[4]),
                        0u, {200u, 140u, 80u, 0u}});
                }
                if (v[11] != 0u) {
                    captain::BallRecoveryInput bri{};
                    bri.ball_x = 140u;
                    bri.ball_y = 120u;
                    bri.ball_owner = static_cast<std::uint8_t>(v[3]);
                    bri.opposing_player = static_cast<std::uint8_t>(v[4]);
                    bri.random_e2 = 128u;
                    bri.random_e3 = 0u;
                    bri.ball_update_active = false;
                    for (auto& pl : bri.players) pl = {100u, 100u, false};
                    if (v[4] >= 1u && v[4] <= 21u && v[4] != 11u) {
                        bri.players[captain::field_motion_index(static_cast<std::uint8_t>(v[4]))] = {140u, 120u, false};
                    }
                    bri.selected_defenders = {{static_cast<std::uint8_t>(v[4]), static_cast<std::uint8_t>(v[5])}};
                    in->recovery = bri;
                }
                const auto r = std::make_unique<captain::FieldContactHandoffResult>(
                    captain::resolve_field_contact_handoff(*in));
                std::cout << static_cast<unsigned>(r->field.result_code) << ' '
                          << static_cast<unsigned>(r->field.remaining_power) << ' '
                          << (r->field.stopped ? 1u : 0u) << ' '
                          << static_cast<unsigned>(r->outcome.route) << ' '
                          << static_cast<unsigned>(r->outcome.possession_side) << ' '
                          << static_cast<unsigned>(r->outcome.ball_owner) << ' '
                          << (r->outcome.recovery ? 1u : 0u) << '\n';
            } else if (cmd == "seldispatch") {
                std::array<std::uint32_t, 7> v{};
                if (!read_fields(stream, v)) return 1;
                *state = captain::PhaseSessionState{};
                state->phase = captain::FieldSessionPhase::shot_dispatch_ready;
                state->experience = captain::ExperienceState{};
                state->recovery = captain::RecoveryContext{};
                state->control = captain::ControlContext{};
                state->control->controlled_player = 1u;
                state->scheduling = captain::SchedulingContext{};
                state->action = captain::ActionContext{};
                const auto def_id = static_cast<std::uint8_t>(v[2]);
                state->shot_progress = captain::ShotContactProgress{
                    1u, static_cast<std::uint8_t>(v[0]), def_id,
                    static_cast<std::uint8_t>(v[1]), 0u};
                state->scheduling->selected_ids = {def_id, 0u, 0u, 0u, 0u};
                auto& f = state->current.field;
                f.side = static_cast<std::uint8_t>(v[3]);
                f.ball_owner = static_cast<std::uint8_t>(v[3] + 2u);
                f.ball_x = static_cast<std::uint8_t>(v[4]);
                f.ball_y = static_cast<std::uint8_t>(v[5]);
                f.ball_cell = captain::field_cell_at(f.ball_x, f.ball_y);
                f.elapsed = 1u;
                f.selected_defenders = 1u;
                state->current.clock.remaining = 449u;
                for (auto& p : f.roster) p = {1u, 0u, 200u};
                f.roster[def_id].type = static_cast<std::uint8_t>(v[6]);
                for (auto& m : f.motion) { m.x = 120u << 8u; m.y = 100u << 8u; }
                *primary = content.field_players;
                const auto r = std::make_unique<captain::SelectedDispatchResult>(
                    captain::resolve_session_selected_result(
                        *state, *primary, *content.movement, *content.experience));
                std::cout << static_cast<unsigned>(r->state.phase) << ' '
                          << (r->reward ? static_cast<unsigned>(r->reward->award) : 0u) << ' '
                          << static_cast<unsigned>(r->state.current.field.side) << ' '
                          << static_cast<unsigned>(r->state.current.field.ball_owner) << ' '
                          << (r->request_possession_sound ? 1u : 0u) << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_direct_keeper_batch(const captain::ShotContent& content) {
    if (!content.direct_keeper_challenge || !content.direct_keeper_flow) return 2;
    auto s = std::make_unique<captain::PhaseSessionState>();
    auto scratch = std::make_unique<captain::PhaseSessionState>();
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::array<std::uint32_t, 19> v{};
        std::string token;
        for (std::size_t i = 0; i < v.size(); ++i) {
            const std::uint32_t max_val = (i == 5u || i == 9u) ? 65535u : 255u;
            if (!(stream >> token) || !number(token, v[i]) || v[i] > max_val) return 1;
        }
        if (stream >> token) return 1;
        try {
            const auto side = static_cast<std::uint8_t>(v[0]);
            const auto action = static_cast<std::uint8_t>(v[1]);
            const auto gk_act = static_cast<std::uint8_t>(v[2]);
            const auto bx = static_cast<std::uint8_t>(side ? 52u : 196u);
            const auto by = static_cast<std::uint8_t>(124u);
            *s = captain::PhaseSessionState{};
            s->phase = captain::FieldSessionPhase::goal_area_action;
            s->lifecycle = captain::ClassicMatchLifecycleContext{};
            s->lifecycle->period27 = 0u;
            s->lifecycle->opening44f = 0u;
            s->lifecycle->opponent2b = 3u;
            s->action = captain::ActionContext{4u, 1u, 197u, 255u, 3u, 169u, 155u, 0xbabe};
            s->recovery = captain::RecoveryContext{7u, 128u, 129u, 0u, 5u, 219u};
            s->control = captain::ControlContext{10u, static_cast<std::uint8_t>(side ? 0u : 64u), 3u, 77u, 65535u, 7u, 83u};
            s->scheduling = captain::SchedulingContext{5u, 1u, 0u, {250u, 0u, 11u, 255u, 83u}};
            s->experience = captain::ExperienceState{};
            s->score = captain::MatchScoreContext{2u, 1u, 199u};
            s->keeper_menu_action = std::uint8_t{197u};
            s->area_defender_cursor = 216u;
            s->area_sequence_result = 93u;
            s->saved_ball_flight_flag = 1u;
            s->keeper_area = captain::KeeperAreaContext{255u};
            s->area_ai_target = captain::PhaseSessionState::AreaAiTarget{0u, 0u, 80u};
            s->area_defense = captain::KeeperAreaDefenseContext{};
            s->area_defense->actions = {gk_act, 3u, 255u, 244u};
            s->area_defense->subtypes = {0u, 128u, 127u, 0u};
            s->human_defense_choices = captain::HumanDefenseChoices{};
            s->human_defense_choices->actions = {gk_act, 3u, 255u, 244u, 6u};
            s->human_defense_choices->subtypes = {0u, 128u, 127u, 0u, 83u};
            s->special_move_context = captain::SpecialMoveSessionContext{};
            s->special_move_context->story_stage2b = std::uint8_t{3u};
            s->special_move_context->flags448 = std::uint8_t{128u};
            s->special_move_context->cursor622 = std::uint8_t{255u};
            s->special_move_context->defense_effect445 = std::uint8_t{169u};
            s->special_move_context->defense_subtype43e = std::uint8_t{0u};
            s->special_move_context->move_cost43f = std::uint16_t{0u};
            s->special_move_context->prepared_strength32 = std::uint16_t{0u};
            auto& f = s->current.field;
            f.side = side;
            f.ball_owner = static_cast<std::uint8_t>(side + 4u);
            f.ball_x = bx;
            f.ball_y = by;
            f.ball_cell = captain::field_cell_at(bx, by);
            for (auto& p : f.roster) p = {2u, 0u, 440u};
            f.roster[f.ball_owner] = {static_cast<std::uint8_t>(v[3]), static_cast<std::uint8_t>(v[4]), static_cast<std::uint16_t>(v[5])};
            const auto gk_id = static_cast<std::uint8_t>(side ^ 11u);
            f.roster[gk_id] = {static_cast<std::uint8_t>(v[7]), static_cast<std::uint8_t>(v[8]), static_cast<std::uint16_t>(v[9])};
            for (auto& m : f.motion) { m.x = 112u << 8u; m.y = 132u << 8u; }
            auto& om = f.motion[captain::field_motion_index(f.ball_owner)];
            om.x = static_cast<std::uint16_t>(unsigned(bx) << 8u);
            om.y = static_cast<std::uint16_t>(unsigned(by) << 8u);
            const std::size_t opp_k = side ? 0u : 1u;
            f.keepers[side ? 1u : 0u].stun = 6u;
            f.keepers[opp_k].timer = static_cast<std::uint8_t>(v[10]);
            f.keepers[opp_k].penalty = static_cast<std::uint8_t>(v[11]);
            f.keepers[opp_k].stun = 0u;
            s->current.clock = {132u, 0u, 0u, 0u, 0u};

            *s = captain::begin_classic_direct_keeper(*s);
            s->action->action = action;
            s->action->auxiliary = 0u;
            s->action->cursor = static_cast<std::uint8_t>(224u | (action == 2u ? 3u : action));
            s->action->move_flags = 0u;
            s->control->display_parameter = 0u;
            s->recovery->attack_subtype = static_cast<std::uint8_t>(v[6]);
            s->keeper_menu_action = gk_act;
            if (side == 11u) {
                s->special_move_context->prepared_strength32.reset();
            } else {
                s->special_move_context->prepared_strength32 = std::uint16_t{0u};
                s->special_move_context->move_cost43f = std::uint16_t{0u};
            }
            s->phase = captain::FieldSessionPhase::direct_keeper_attack_ready;

            unsigned atk_power = 0u, atk_stam = 0u, def_base = 0u, def_cost = 0u, def_stam = 0u;
            unsigned cmp_str = 0u, cmp_score = 0u, cmp_code = 0u, cmp_crit = 0u;
            {
                auto atk = std::make_unique<captain::SessionAttackResult>(
                    captain::prepare_classic_direct_keeper_attack(
                        *s, content, std::array<std::uint8_t, 2>{static_cast<std::uint8_t>(v[14]), static_cast<std::uint8_t>(v[15])}));
                atk_power = atk->state.action->power;
                atk_stam = atk->state.current.field.roster[f.ball_owner].stamina;
                *scratch = std::move(atk->state);
            }
            {
                auto def = std::make_unique<captain::ClassicDirectKeeperDefensePreparation>(
                    captain::prepare_classic_direct_keeper_defense(*scratch, content));
                def_base = def->preparation.base_strength;
                def_cost = def->energy.cost;
                def_stam = def->energy.stamina;
                *scratch = std::move(def->state);
            }
            {
                captain::ClassicDirectKeeperComparisonObservation cmp_obs{};
                cmp_obs.random_values = std::array<std::uint8_t, 2>{static_cast<std::uint8_t>(v[16]), static_cast<std::uint8_t>(v[17])};
                cmp_obs.retained62b = static_cast<std::uint8_t>(v[13]);
                auto cmp = std::make_unique<captain::ClassicDirectKeeperDefenseComparison>(
                    captain::compare_classic_direct_keeper_defense(*scratch, content, cmp_obs));
                cmp_str = cmp->comparison.strength;
                cmp_score = cmp->comparison.score;
                cmp_code = cmp->comparison.result_code;
                cmp_crit = cmp->comparison.special ? 1u : 0u;
                *scratch = std::move(cmp->state);
            }
            scratch->current.field.random_first = static_cast<std::uint8_t>(v[18]);
            const auto post = std::make_unique<captain::ActionMenuResult>(
                captain::postcheck_classic_direct_keeper_defense(*scratch));
            std::cout << atk_power << ' '
                      << atk_stam << ' '
                      << def_base << ' '
                      << def_cost << ' '
                      << def_stam << ' '
                      << cmp_str << ' '
                      << cmp_score << ' '
                      << cmp_code << ' '
                      << cmp_crit << ' '
                      << static_cast<unsigned>(post->state.area_sequence_result) << ' '
                      << static_cast<unsigned>(post->state.current.field.keepers[0].stun) << ' '
                      << static_cast<unsigned>(post->state.current.field.keepers[1].stun) << ' '
                      << static_cast<unsigned>(post->state.phase) << '\n';
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_stage_pursuit_batch(const captain::ShotContent& content) {
    auto selected = std::make_unique<captain::ShotContent>();
    auto field = std::make_unique<captain::FieldPhaseState>();
    auto dsel = std::make_unique<captain::DefenderSelectionInput>();
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::array<std::uint32_t, 5> v{};
        if (!read_fields(stream, v)) return 1;
        try {
            captain::select_classic_fixture_content_into(content, static_cast<std::uint8_t>(v[0]), *selected);
            if (!selected->movement) return 2;
            *field = captain::FieldPhaseState{};
            field->side = 0u;
            field->ball_owner = 3u;
            field->ball_x = static_cast<std::uint8_t>(v[1]);
            field->ball_y = static_cast<std::uint8_t>(v[2]);
            field->ball_cell = captain::field_cell_at(field->ball_x, field->ball_y);
            field->elapsed = static_cast<std::uint8_t>(v[4]);
            const auto& rec = selected->field_players.team_types;
            for (std::size_t s = 0; s < 11u; ++s) {
                field->roster[s] = {static_cast<std::uint8_t>(s + 1u), 1u, 300u};
            }
            field->roster[11] = {rec.size() > 2u ? rec[2] : std::uint8_t{1u}, 1u, 300u};
            const std::uint8_t away_default = rec.size() > 3u ? rec[3] : std::uint8_t{2u};
            for (std::size_t s = 12u; s < 22u; ++s) {
                field->roster[s] = {away_default, 1u, 300u};
            }
            for (std::size_t k = 9u; k + 1u < rec.size(); k += 2u) {
                if (rec[k] >= 11u && rec[k] < 22u) {
                    field->roster[rec[k]].type = rec[k + 1u];
                }
            }
            if (!rec.empty()) {
                field->teams[1].formation = static_cast<std::uint8_t>(rec[0] & 3u);
            }
            *dsel = captain::DefenderSelectionInput{0u, field->ball_x, field->ball_y, 24u, {}};
            for (std::size_t idx = 0; idx < 20u; ++idx) {
                const std::uint8_t pid = static_cast<std::uint8_t>(idx < 10u ? idx + 1u : idx + 2u);
                const auto px = static_cast<std::uint8_t>(pid < 11u ? 96u + pid * 4u : 120u + (pid - 11u) * 8u);
                const auto py = static_cast<std::uint8_t>(100u + (idx % 5u) * 12u);
                field->motion[idx] = {
                    static_cast<std::uint16_t>(unsigned(px) << 8u),
                    static_cast<std::uint16_t>(unsigned(py) << 8u),
                    static_cast<std::uint8_t>(v[3]), 0u};
                dsel->players[idx] = {px, py, false};
            }
            const auto defs = captain::select_field_defenders(*dsel);
            const auto adv = std::make_unique<captain::FieldPhaseResult>(
                captain::advance_field_phase(*field, selected->field_players, *selected->movement));
            const auto& m12 = adv->state.motion[captain::field_motion_index(12u)];
            std::cout << (rec.empty() ? 0u : static_cast<unsigned>(rec[0] & 3u)) << ' '
                      << (rec.size() > 2u ? static_cast<unsigned>(rec[2]) : 1u) << ' '
                      << defs.size() << ' '
                      << (defs.size() > 0u ? unsigned(defs[0]) : 255u) << ' '
                      << (defs.size() > 1u ? unsigned(defs[1]) : 255u) << ' '
                      << static_cast<unsigned>(m12.x >> 8u) << ' '
                      << static_cast<unsigned>(m12.y >> 8u) << ' '
                      << static_cast<unsigned>(m12.target_cell) << ' '
                      << static_cast<unsigned>(m12.status) << '\n';
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_wall_block_batch(const captain::ShotContent& content) {
    if (!content.boundary_foul_wall || !content.world_step) return 2;
    auto shot_in = std::make_unique<captain::PreparedFieldShotInput>();
    auto shot_res = std::make_unique<captain::PreparedFieldShotResult>();
    auto recovery = std::make_unique<captain::BallRecoveryInput>();
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "blockshot") {
                std::array<std::uint32_t, 21> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if ((v[0] != 0u && v[0] != 11u) || v[6] > 3u || v[10] > 6u || v[20] > 2u) return 1;
                *shot_in = captain::PreparedFieldShotInput{};
                const auto side = static_cast<std::uint8_t>(v[0]);
                const auto opp_first = static_cast<std::uint8_t>(side == 0u ? 12u : 1u);
                const auto atk_slot = static_cast<std::uint8_t>(side == 0u ? 10u : 20u);
                const auto keeper_slot = static_cast<std::uint8_t>(side ^ 11u);
                shot_in->roster.fill({4u, 20u, 300u});
                shot_in->roster[atk_slot] = {
                    static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[3]),
                    static_cast<std::uint16_t>(v[2])};
                shot_in->roster[keeper_slot] = {20u, 15u, 400u};
                shot_in->ball_owner = atk_slot;
                shot_in->context.side = side;
                shot_in->context.attack_action = 0u;
                shot_in->context.attack_subtype = static_cast<std::uint8_t>(v[4]);
                shot_in->context.incoming_power = static_cast<std::uint16_t>(v[5]);
                shot_in->context.comparison_content = content.field_comparison;
                if (v[14] != 0u) {
                    captain::FieldInterruptionContext inter{};
                    inter.ball_x = static_cast<std::uint8_t>(v[15]);
                    inter.ball_y = static_cast<std::uint8_t>(v[16]);
                    shot_in->context.interruption = inter;
                }
                for (std::uint32_t i = 0; i < v[6]; ++i) {
                    const auto did = static_cast<std::uint8_t>(opp_first + i);
                    shot_in->roster[did] = {
                        static_cast<std::uint8_t>(v[7]), static_cast<std::uint8_t>(v[9]),
                        static_cast<std::uint16_t>(v[8])};
                    captain::FieldDefenseChoice ch{};
                    ch.player_id = did;
                    ch.action = static_cast<std::uint8_t>(v[10]);
                    ch.situation = 0u;
                    ch.subtype = static_cast<std::uint8_t>(v[11]);
                    ch.comparison.random_first = static_cast<std::uint8_t>(v[17] != 0u && i == 0u ? v[17] : v[12]);
                    ch.comparison.random_second = static_cast<std::uint8_t>(v[13]);
                    shot_in->choices.push_back(ch);
                }
                if (v[18] != 0u) {
                    *recovery = captain::BallRecoveryInput{};
                    recovery->ball_x = static_cast<std::uint8_t>(v[15]);
                    recovery->ball_y = static_cast<std::uint8_t>(v[16]);
                    recovery->ball_owner = atk_slot;
                    recovery->opposing_player = opp_first;
                    recovery->players.fill({0u, 0u, true});
                    // Active recovery candidates outside excluded actor & opposing defender
                    const auto same_cand = static_cast<std::uint8_t>(side + 4u);
                    const auto opp_cand = static_cast<std::uint8_t>((side ^ 11u) + 5u);
                    recovery->players[same_cand < 11u ? same_cand - 1u : same_cand - 2u] = {recovery->ball_x, recovery->ball_y, false};
                    recovery->players[opp_cand < 11u ? opp_cand - 1u : opp_cand - 2u] = {recovery->ball_x, recovery->ball_y, false};
                    recovery->random_e2 = static_cast<std::uint8_t>(v[19]);
                    shot_in->recovery = *recovery;
                }
                auto& cont = shot_in->continuation;
                cont.keeper.roll.random_first = static_cast<std::uint8_t>(v[12]);
                cont.keeper.roll.random_second = static_cast<std::uint8_t>(v[13]);
                cont.keeper.roll.range = content.keeper_range;
                cont.keeper.roll.offset = content.keeper_offset;
                cont.keeper.roll.context = 3u;
                cont.keeper.roll.defender_slot = keeper_slot;
                cont.keeper.roll.base = 48u;
                cont.keeper.roll.subtype = 0u;
                cont.keeper.thresholds = content.keeper_thresholds;
                cont.outcome.defense_action = static_cast<std::uint8_t>(v[20]);
                cont.outcome.punch_intervals = content.punch_intervals;

                *shot_res = captain::resolve_prepared_field_shot(*shot_in, content.field_players, content.defense);
                const unsigned inter_res = (!shot_res->field.contacts.empty() && shot_res->field.contacts.back().interruption)
                    ? (shot_res->field.contacts.back().interruption->triggered ? 1u : 0u) : 255u;
                const unsigned rec_owner = shot_res->field_outcome.recovery
                    ? static_cast<unsigned>(shot_res->field_outcome.recovery->ball_owner) : 255u;
                const unsigned def0_stam = v[6] > 0u ? shot_res->field.roster[opp_first].stamina : 0u;
                const unsigned def1_stam = v[6] > 1u ? shot_res->field.roster[static_cast<std::size_t>(opp_first + 1u)].stamina : 0u;
                const unsigned kres = (shot_res->continuation && shot_res->continuation->keeper)
                    ? shot_res->continuation->keeper->result_code : 255u;
                const unsigned ev = (shot_res->continuation && shot_res->continuation->outcome)
                    ? static_cast<unsigned>(shot_res->continuation->outcome->event) : 255u;
                std::cout << shot_res->field.contacts.size() << ' '
                          << static_cast<unsigned>(shot_res->field.result_code) << ' '
                          << shot_res->field.remaining_power << ' '
                          << (shot_res->field.stopped ? 1u : 0u) << ' '
                          << inter_res << ' '
                          << static_cast<unsigned>(shot_res->field_outcome.route) << ' '
                          << static_cast<unsigned>(shot_res->field_outcome.possession_side) << ' '
                          << static_cast<unsigned>(shot_res->field_outcome.ball_owner) << ' '
                          << rec_owner << ' '
                          << def0_stam << ' '
                          << def1_stam << ' '
                          << (shot_res->continuation ? 1u : 0u) << ' '
                          << kres << ' '
                          << ev << '\n';
            } else if (cmd == "wallclear") {
                std::array<std::uint32_t, 15> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] != 0u && v[0] != 11u) return 1;
                const auto side = static_cast<std::uint8_t>(v[0]);
                const auto first = static_cast<std::uint8_t>(v[8]);
                const auto second = static_cast<std::uint8_t>(v[9]);
                const auto style = static_cast<std::uint8_t>(v[10]);
                const auto atk_id = static_cast<std::uint8_t>(v[1]);
                const auto wall_id = captain::select_foul_wall_defender(side, first);
                const captain::FieldPlayerRecord actor{
                    atk_id, static_cast<std::uint8_t>(v[2]),
                    static_cast<std::uint8_t>(v[3] & 255u), static_cast<std::uint8_t>(v[3] >> 8u),
                    static_cast<std::uint8_t>(v[4])};
                const captain::FieldPlayerRecord wall{
                    wall_id, static_cast<std::uint8_t>(v[5]),
                    static_cast<std::uint8_t>(v[6] & 255u), static_cast<std::uint8_t>(v[6] >> 8u),
                    static_cast<std::uint8_t>(v[7])};
                const auto prep = captain::prepare_foul_wall(
                    actor, wall, side, first, second, content.field_players, content.attack, content.defense);
                const auto cmp = captain::compare_foul_wall(
                    {prep.attack.action_power.power, prep.defense.base_strength, side, first, second, style,
                     prep.attack.energy.weakened},
                    *content.boundary_foul_wall);
                std::optional<captain::BallRecoveryInput> opt_rec;
                if (cmp.result_code == 2u) {
                    *recovery = captain::BallRecoveryInput{};
                    recovery->ball_x = static_cast<std::uint8_t>(v[11]);
                    recovery->ball_y = static_cast<std::uint8_t>(v[12]);
                    recovery->ball_owner = atk_id;
                    recovery->opposing_player = wall_id;
                    recovery->players.fill({0u, 0u, true});
                    const auto same_cand = static_cast<std::uint8_t>(side + 6u);
                    const auto opp_cand = static_cast<std::uint8_t>((side ^ 11u) + 7u);
                    recovery->players[same_cand < 11u ? same_cand - 1u : same_cand - 2u] = {recovery->ball_x, recovery->ball_y, false};
                    recovery->players[opp_cand < 11u ? opp_cand - 1u : opp_cand - 2u] = {recovery->ball_x, recovery->ball_y, false};
                    recovery->random_e2 = static_cast<std::uint8_t>(v[14]);
                    opt_rec = *recovery;
                }
                const auto outcome = captain::resolve_defender_outcome(
                    {cmp.result_code, side, atk_id, wall_id, 0u, opt_rec});
                std::cout << static_cast<unsigned>(wall_id) << ' '
                          << static_cast<unsigned>(prep.attack.energy.stamina) << ' '
                          << static_cast<unsigned>(cmp.result_code) << ' '
                          << static_cast<unsigned>(cmp.incoming_power) << ' '
                          << static_cast<unsigned>(outcome.route) << ' '
                          << static_cast<unsigned>(outcome.possession_side) << ' '
                          << static_cast<unsigned>(outcome.ball_owner) << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_added_time_batch(const captain::ShotContent& content) {
    if (!content.contact || !content.world_step || !content.classic_result_routes) return 2;
    auto sess = std::make_unique<captain::PhaseSessionState>();
    auto field = std::make_unique<captain::FieldPhaseState>();
    auto res_out = std::make_unique<captain::StagedShotResult>(captain::StagedShotResult{*sess});
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "attackclock") {
                std::array<std::uint32_t, 12> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if ((v[0] != 0u && v[0] != 11u) || v[1] > 65535u || v[2] > 255u) return 1;
                *sess = captain::PhaseSessionState{};
                sess->phase = captain::FieldSessionPhase::selected_attack_presentation;
                sess->experience = captain::ExperienceState{};
                sess->recovery = captain::RecoveryContext{};
                sess->control = captain::ControlContext{};
                sess->control->controlled_player = 1u;
                sess->scheduling = captain::SchedulingContext{};
                sess->action = captain::ActionContext{};
                sess->shot_progress = captain::ShotContactProgress{
                    static_cast<std::uint8_t>(v[9] ? 1u : 0u),
                    0u,
                    static_cast<std::uint8_t>(v[9] ? v[8] : 0u),
                    static_cast<std::uint8_t>(v[9] ? v[10] : 0u),
                    0u};
                sess->current.field.side = static_cast<std::uint8_t>(v[0]);
                sess->current.field.ball_owner = static_cast<std::uint8_t>(v[0] + 9u);
                sess->current.field.ball_x = 120u;
                sess->current.field.ball_y = 100u;
                sess->current.field.selected_defenders = v[9] ? 1u : 0u;
                sess->scheduling->selected_ids = {static_cast<std::uint8_t>(v[9] ? v[8] : 0u), 0u, 0u, 0u, 0u};
                sess->recovery->opposing_player = static_cast<std::uint8_t>(v[8]);
                sess->current.clock.remaining = static_cast<std::uint16_t>(v[1]);
                sess->current.clock.extra_time = static_cast<std::uint8_t>(v[2]);
                sess->current.clock.flags = static_cast<std::uint8_t>(v[3]);
                sess->current.clock.script_flags = static_cast<std::uint8_t>(v[4]);
                sess->current.clock.ball_mode = static_cast<std::uint8_t>(v[5]);
                sess->current.field.random_first = static_cast<std::uint8_t>(v[6]);
                sess->current.field.elapsed = static_cast<std::uint8_t>(v[7]);
                std::optional<std::uint8_t> unopposed;
                if (!v[9]) unopposed = static_cast<std::uint8_t>(v[11]);

                *res_out = captain::continue_prepared_session_attack(*sess, *content.contact, unopposed);
                unsigned resumed_phase = 0u;
                if (res_out->state.phase == captain::FieldSessionPhase::attack_clock_added_time) {
                    resumed_phase = static_cast<unsigned>(
                        captain::resume_session_attack_clock(res_out->state).phase);
                }
                const auto& clk = *res_out->clock;
                std::cout << static_cast<unsigned>(res_out->state.phase) << ' '
                          << clk.state.remaining << ' '
                          << static_cast<unsigned>(clk.state.extra_time) << ' '
                          << static_cast<unsigned>(clk.continuation) << ' '
                          << (clk.continuation == captain::ClockContinuation::added_time_presentation ? 1u : 0u) << ' '
                          << (clk.request_warning_cue ? 1u : 0u) << ' '
                          << resumed_phase << ' '
                          << static_cast<unsigned>(res_out->state.current.field.elapsed) << '\n';
            } else if (cmd == "periodend") {
                std::array<std::uint32_t, 7> v{};
                if (!read_fields(stream, v)) return 1;
                if (v[0] > 3u || v[3] >= 34u || (v[5] != 0u && v[5] != 11u)) return 1;
                const auto period = static_cast<captain::ClassicMatchPeriod>(v[0]);
                const captain::MatchScoreContext score{static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2])};
                const captain::ClassicOriginalPeriodContext orig{
                    static_cast<std::uint8_t>(v[3]),
                    static_cast<std::uint8_t>(v[4]),
                    static_cast<std::uint8_t>(v[5]),
                    static_cast<std::uint8_t>(v[6])};
                const auto decision = captain::resolve_original_classic_period_end(period, score, orig);
                unsigned next_clk = 0u;
                unsigned next_side = 255u;
                unsigned home_stam = 0u;
                unsigned motion_clr = 1u;
                if (decision.action == captain::ClassicPeriodActionKind::start_next_period) {
                    *field = captain::FieldPhaseState{};
                    for (std::uint8_t s = 0u; s < 22u; ++s) {
                        field->roster[s] = {static_cast<std::uint8_t>((s % 11u) + 1u), 5u, 40u};
                    }
                    field->motion[0].status = 4u;
                    field->motion[15].status = 9u;
                    const auto next = captain::prepare_classic_next_period_field(
                        *field, decision, content.field_players, content.goalkeepers,
                        *content.world_step, orig, 0u);
                    next_clk = decision.next_clock_remaining;
                    next_side = next.side;
                    home_stam = next.roster[5].stamina;
                    for (const auto& m : next.motion) {
                        if (m.status != 0u) { motion_clr = 0u; break; }
                    }
                }
                std::cout << static_cast<unsigned>(decision.action) << ' '
                          << (decision.next_period ? static_cast<unsigned>(*decision.next_period) : 255u) << ' '
                          << decision.next_clock_remaining << ' '
                          << static_cast<unsigned>(decision.next_kickoff_side) << ' '
                          << static_cast<unsigned>(decision.stamina_recovery_index) << ' '
                          << (decision.outcome ? static_cast<unsigned>(*decision.outcome) : 255u) << ' '
                          << next_clk << ' '
                          << next_side << ' '
                          << home_stam << ' '
                          << motion_clr << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_xp_stats_batch(const captain::ShotContent& content) {
    if (!content.experience || !content.classic_progression) return 2;
    auto xp = std::make_unique<captain::ExperienceState>();
    auto roster = std::make_unique<captain::FieldRoster>();
    auto stats = std::make_unique<captain::ClassicMatchStats>();
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "xpaward") {
                std::array<std::uint32_t, 6> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] >= 3u || v[1] >= 34u || v[2] > 255u || v[3] >= 8u || v[4] > 65535u || v[5] > 255u) return 1;
                *xp = captain::ExperienceState{};
                xp->campaign = static_cast<std::uint8_t>(v[0]);
                xp->opponent_stage = static_cast<std::uint8_t>(v[1]);
                const auto ptype = static_cast<std::uint8_t>(v[2]);
                const auto sel = static_cast<std::uint8_t>(v[3]);
                for (auto& t : xp->totals) t = static_cast<std::uint16_t>(v[4]);
                const auto res = captain::award_player_experience(*xp, ptype, sel, *content.experience);
                const unsigned slot = res.slot ? static_cast<unsigned>(*res.slot) : 255u;
                const std::uint16_t new_total = res.slot ? res.state.totals[*res.slot] : static_cast<std::uint16_t>(v[4]);
                const auto lvl = captain::assign_classic_level(
                    static_cast<std::uint8_t>(v[5]), new_total, content.classic_progression->levels);
                std::cout << (res.slot ? 1u : 0u) << ' '
                          << slot << ' '
                          << static_cast<unsigned>(res.award) << ' '
                          << (res.saturated ? 1u : 0u) << ' '
                          << new_total << ' '
                          << static_cast<unsigned>(lvl.level) << ' '
                          << (lvl.changed ? 1u : 0u) << '\n';
            } else if (cmd == "postlevels") {
                std::array<std::uint32_t, 35> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] >= 3u || v[1] >= 34u) return 1;
                *xp = captain::ExperienceState{};
                xp->campaign = static_cast<std::uint8_t>(v[0]);
                xp->opponent_stage = static_cast<std::uint8_t>(v[1]);
                *roster = captain::FieldRoster{};
                for (std::size_t i = 0; i < 11u; ++i) {
                    (*roster)[i] = {static_cast<std::uint8_t>(v[2u + 2u * i]),
                                    static_cast<std::uint8_t>(v[3u + 2u * i]), 200u};
                    xp->totals[i] = static_cast<std::uint16_t>(v[24u + i]);
                }
                captain::ClassicLevelCurve curve{};
                curve.thresholds.assign(
                    content.classic_progression->levels.thresholds.begin() + 1,
                    content.classic_progression->levels.thresholds.end());
                const auto res = captain::apply_classic_post_match_levels(
                    *roster, *xp, *content.experience, curve);
                for (std::size_t i = 0; i < 11u; ++i) {
                    std::cout << static_cast<unsigned>(res.roster[i].level) << ' ';
                }
                std::cout << res.level_ups.size() << '\n';
            } else if (cmd == "statsevents") {
                std::array<std::uint32_t, 9> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                *stats = captain::ClassicMatchStats{};
                for (std::uint32_t i = 0; i < v[0]; ++i) {
                    *stats = captain::record_classic_stat_event(*stats, {captain::ClassicStatEventKind::possession_tick, 0u, 0u, 0u, captain::ClassicMatchPeriod::first_half, 400u});
                }
                for (std::uint32_t i = 0; i < v[1]; ++i) {
                    *stats = captain::record_classic_stat_event(*stats, {captain::ClassicStatEventKind::possession_tick, 11u, 0u, 0u, captain::ClassicMatchPeriod::first_half, 400u});
                }
                for (std::uint32_t i = 0; i < v[2]; ++i) {
                    *stats = captain::record_classic_stat_event(*stats, {captain::ClassicStatEventKind::pass_complete, 0u, 9u, 1u, captain::ClassicMatchPeriod::first_half, 350u});
                }
                for (std::uint32_t i = 0; i < v[3]; ++i) {
                    *stats = captain::record_classic_stat_event(*stats, {captain::ClassicStatEventKind::pass_attempt, 0u, 9u, 1u, captain::ClassicMatchPeriod::first_half, 340u});
                }
                for (std::uint32_t i = 0; i < v[4]; ++i) {
                    *stats = captain::record_classic_stat_event(*stats, {captain::ClassicStatEventKind::shot_on_target, 0u, 10u, 1u, captain::ClassicMatchPeriod::first_half, 300u});
                }
                for (std::uint32_t i = 0; i < v[5]; ++i) {
                    *stats = captain::record_classic_stat_event(*stats, {captain::ClassicStatEventKind::goal, 0u, 10u, 1u, captain::ClassicMatchPeriod::first_half, 280u});
                }
                for (std::uint32_t i = 0; i < v[6]; ++i) {
                    *stats = captain::record_classic_stat_event(*stats, {captain::ClassicStatEventKind::keeper_save, 11u, 11u, 20u, captain::ClassicMatchPeriod::first_half, 260u});
                }
                for (std::uint32_t i = 0; i < v[7]; ++i) {
                    *stats = captain::record_classic_stat_event(*stats, {captain::ClassicStatEventKind::interception, 11u, 14u, 4u, captain::ClassicMatchPeriod::second_half, 200u});
                }
                for (std::uint32_t i = 0; i < v[8]; ++i) {
                    *stats = captain::record_classic_stat_event(*stats, {captain::ClassicStatEventKind::special_move, 0u, 10u, 1u, captain::ClassicMatchPeriod::second_half, 180u});
                }
                const captain::MatchScoreContext score{static_cast<std::uint8_t>(v[5]), 0u};
                captain::verify_classic_stats_against_score(*stats, score);
                std::cout << static_cast<unsigned>(captain::classic_possession_percent(*stats, 0u)) << ' '
                          << static_cast<unsigned>(captain::classic_possession_percent(*stats, 11u)) << ' '
                          << stats->teams[0].passes_attempted << ' '
                          << stats->teams[0].passes_completed << ' '
                          << stats->teams[0].shots << ' '
                          << stats->teams[0].shots_on_target << ' '
                          << stats->teams[0].goals << ' '
                          << stats->teams[1].keeper_saves << ' '
                          << stats->teams[1].interceptions << ' '
                          << stats->teams[0].special_moves << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_keeper_crit_batch(const captain::ShotContent& content) {
    if (!content.experience || !content.stunned_keeper_thresholds) return 2;
    auto pk_in = std::make_unique<captain::PreparedKeeperInput>();
    auto sess = std::make_unique<captain::PhaseSessionState>();
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "kcrit") {
                std::array<std::uint32_t, 16> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if ((v[0] != 0u && v[0] != 11u) || v[4] > 3u || v[15] > 2u) return 1;
                const auto side = static_cast<std::uint8_t>(v[0]);
                const auto keeper_slot = static_cast<std::uint8_t>(side ^ 11u);
                const auto ktype = static_cast<std::uint8_t>(v[1]);
                const auto kstam = static_cast<std::uint16_t>(v[2]);
                const auto klvl = static_cast<std::uint8_t>(v[3]);
                const auto act = static_cast<std::uint8_t>(v[4]);
                const auto sub = static_cast<std::uint8_t>(v[5]);
                const auto power = static_cast<std::uint16_t>(v[6]);
                const auto timer = static_cast<std::uint8_t>(v[7]);
                const auto pen = static_cast<std::uint8_t>(v[8]);
                const auto stun = static_cast<std::uint8_t>(v[9]);
                const auto r1 = static_cast<std::uint8_t>(v[10]);
                const auto r2 = static_cast<std::uint8_t>(v[11]);
                const auto opp_team = static_cast<std::uint8_t>(v[12]);
                const auto game_mode = static_cast<std::uint8_t>(v[13]);
                const auto asub = static_cast<std::uint8_t>(v[14]);
                const auto timer_sel = static_cast<std::uint8_t>(v[15]);

                *pk_in = captain::PreparedKeeperInput{};
                pk_in->player = {
                    keeper_slot, ktype,
                    static_cast<std::uint8_t>(kstam & 255u),
                    static_cast<std::uint8_t>(kstam >> 8u),
                    klvl};
                pk_in->side = side;
                pk_in->defense_action = act;
                pk_in->defense_subtype = sub;
                pk_in->attack_action = 0u;
                pk_in->attack_subtype = asub;
                pk_in->incoming_energy_carry = false;
                pk_in->comparison = captain::GoalkeeperInput{
                    power,
                    {0u, r1, r2, content.keeper_range, content.keeper_offset,
                     false, false, 3u, keeper_slot, sub},
                    0u, timer, 0u, pen, content.keeper_thresholds};

                const auto prepared = captain::prepare_goalkeeper(*pk_in, content.goalkeepers, content.keeper);
                const auto story = captain::apply_keeper_story_override({
                    prepared.comparison.result_code, side, opp_team, game_mode, asub, r1});

                captain::ShotOutcomeInput outcome{};
                outcome.comparison_result = story.result_code;
                outcome.possession_side = side;
                outcome.attack_subtype = asub;
                outcome.defense_action = act;
                outcome.random_first = r1;
                outcome.random_second = r2;
                outcome.timer_selector = timer_sel;
                outcome.keeper_timer = timer;
                outcome.keeper_penalty = pen;
                outcome.keeper_stun = stun;
                outcome.ball_owner = static_cast<std::uint8_t>(side == 0u ? 10u : 20u);
                outcome.punch_intervals = content.punch_intervals;
                const auto so = captain::resolve_shot_outcome(outcome);

                std::cout << prepared.comparison.base << ' '
                          << prepared.energy.stamina << ' '
                          << prepared.energy.cost << ' '
                          << (prepared.energy.weakened ? 1u : 0u) << ' '
                          << (prepared.comparison.special ? 1u : 0u) << ' '
                          << static_cast<unsigned>(prepared.comparison.score) << ' '
                          << static_cast<unsigned>(prepared.comparison.result_code) << ' '
                          << static_cast<unsigned>(story.result_code) << ' '
                          << static_cast<unsigned>(so.keeper_timer) << ' '
                          << static_cast<unsigned>(so.keeper_penalty) << ' '
                          << static_cast<unsigned>(so.keeper_stun) << ' '
                          << static_cast<unsigned>(so.event) << '\n';
            } else if (cmd == "kstun") {
                std::array<std::uint32_t, 12> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] >= 34u || (v[1] != 0u && v[1] != 11u) || v[8] > 3u) return 1;
                const auto stage = static_cast<std::uint8_t>(v[0]);
                const auto side = static_cast<std::uint8_t>(v[1]);
                const auto kslot = static_cast<std::uint8_t>(side ^ 11u);
                const auto kidx = static_cast<std::size_t>(kslot / 11u);

                *sess = captain::PhaseSessionState{};
                sess->phase = captain::FieldSessionPhase::shot_keeper_entry;
                sess->experience = captain::ExperienceState{};
                sess->experience->opponent_stage = stage;
                if (content.classic_progression) {
                    sess->experience->campaign = content.classic_progression->campaign_by_stage[stage];
                }
                sess->recovery = captain::RecoveryContext{};
                sess->recovery->opposing_player = kslot;
                sess->recovery->attack_subtype = static_cast<std::uint8_t>(v[9]);
                sess->control = captain::ControlContext{};
                sess->control->controlled_player = 1u;
                sess->scheduling = captain::SchedulingContext{};
                sess->action = captain::ActionContext{};
                sess->action->power = static_cast<std::uint16_t>(v[10]);
                sess->action->move_flags = static_cast<std::uint8_t>(v[11]);
                sess->current.clock.remaining = 300u;
                sess->current.field.side = side;
                sess->current.field.ball_owner = static_cast<std::uint8_t>(side == 0u ? 10u : 20u);
                sess->current.field.ball_x = static_cast<std::uint8_t>(side == 0u ? 204u : 52u);
                sess->current.field.ball_y = 124u;
                sess->current.field.ball_cell = captain::field_cell_at(sess->current.field.ball_x, sess->current.field.ball_y);
                sess->current.field.random_first = static_cast<std::uint8_t>(v[5]);
                sess->current.field.random_second = static_cast<std::uint8_t>(v[6]);
                sess->current.field.keepers[kidx].stun = static_cast<std::uint8_t>(v[7]);
                for (auto& p : sess->current.field.roster) p = {1u, 5u, 200u};
                sess->current.field.roster[kslot] = {
                    static_cast<std::uint8_t>(v[2]),
                    static_cast<std::uint8_t>(v[4]),
                    static_cast<std::uint16_t>(v[3])};
                sess->shot_flight = captain::ShotFlightContext{
                    0u, sess->current.field.ball_cell, 255u, false};
                sess->ball_trajectory = captain::BallTrajectoryContext{
                    static_cast<std::uint16_t>(sess->current.field.ball_x << 8u),
                    static_cast<std::uint16_t>(sess->current.field.ball_y << 8u),
                    256u, 0u, 0u, 0u};

                auto entry = captain::prepare_session_keeper_entry(*sess);
                if (entry.phase == captain::FieldSessionPhase::stunned_keeper_pending) {
                    const auto dec = captain::resolve_session_stunned_keeper(entry, content);
                    std::cout << static_cast<unsigned>(dec.phase) << ' '
                              << static_cast<unsigned>(dec.keeper_decision->result_code) << ' '
                              << 255u << ' '
                              << 0u << ' '
                              << dec.current.field.roster[kslot].stamina << '\n';
                } else {
                    const auto dec = captain::resolve_prepared_session_keeper(
                        entry, static_cast<std::uint8_t>(v[8]), 0u,
                        static_cast<std::uint8_t>(stage + 3u), content);
                    if (dec.keeper_decision->result_code >= 2u) {
                        const auto saved = captain::resolve_session_keeper_save(dec, content);
                        std::cout << static_cast<unsigned>(saved.state.phase) << ' '
                                  << static_cast<unsigned>(dec.keeper_decision->result_code) << ' '
                                  << static_cast<unsigned>(saved.event) << ' '
                                  << static_cast<unsigned>(saved.reward.award) << ' '
                                  << saved.state.current.field.roster[kslot].stamina << '\n';
                    } else {
                        std::cout << static_cast<unsigned>(dec.phase) << ' '
                                  << static_cast<unsigned>(dec.keeper_decision->result_code) << ' '
                                  << 255u << ' '
                                  << 0u << ' '
                                  << dec.current.field.roster[kslot].stamina << '\n';
                    }
                }
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_energy_fatigue_batch(const captain::ShotContent& content) {
    if (!content.world_step || !content.special_moves) return 2;
    auto sess = std::make_unique<captain::PhaseSessionState>();
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "dribble") {
                std::array<std::uint32_t, 12> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] < 1u || v[0] > 10u) return 1;
                const auto owner = static_cast<std::uint8_t>(v[0]);
                const auto ally = static_cast<std::uint8_t>(owner == 1u ? 2u : 1u);
                *sess = captain::PhaseSessionState{};
                sess->phase = captain::FieldSessionPhase::control_clock_pending;
                sess->lifecycle = captain::ClassicMatchLifecycleContext{
                    captain::ClassicMatchLifecycleStage::timed_match, std::uint8_t{0u}, std::uint8_t{0u}};
                sess->experience = captain::ExperienceState{};
                sess->action = captain::ActionContext{};
                sess->recovery = captain::RecoveryContext{};
                sess->control = captain::ControlContext{};
                sess->control->controlled_player = 1u;
                sess->scheduling = captain::SchedulingContext{};
                sess->scheduling->energy_cycle = static_cast<std::uint8_t>(v[5]);
                sess->current.clock.remaining = static_cast<std::uint16_t>(v[3]);
                sess->current.clock.extra_time = static_cast<std::uint8_t>(v[4]);
                sess->current.field.side = 0u;
                sess->current.field.ball_owner = owner;
                sess->current.field.ball_x = static_cast<std::uint8_t>(v[1]);
                sess->current.field.ball_y = static_cast<std::uint8_t>(v[2]);
                sess->current.field.ball_cell = captain::field_cell_at(
                    sess->current.field.ball_x, sess->current.field.ball_y);
                for (auto& p : sess->current.field.roster) p = {1u, 0u, 100u};
                sess->current.field.roster[owner] = {
                    static_cast<std::uint8_t>(v[6]),
                    static_cast<std::uint8_t>(v[7]),
                    static_cast<std::uint16_t>(v[8])};
                sess->current.field.roster[ally] = {
                    static_cast<std::uint8_t>(v[9]),
                    static_cast<std::uint8_t>(v[10]),
                    static_cast<std::uint16_t>(v[11])};

                const auto ticked = captain::advance_control_tick(
                    *sess, content.field_players, content.goalkeepers, *content.world_step);
                std::cout << static_cast<unsigned>(ticked.state.phase) << ' '
                          << ticked.state.current.field.roster[owner].stamina << ' '
                          << ticked.state.current.field.roster[ally].stamina << ' '
                          << ticked.state.current.clock.remaining << ' '
                          << static_cast<unsigned>(ticked.state.current.clock.extra_time) << '\n';
            } else if (cmd == "duelmenu") {
                std::array<std::uint32_t, 8> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if ((v[3] != 0u && v[3] != 11u)) return 1;
                const auto ptype = static_cast<std::uint8_t>(v[0]);
                const auto stam = static_cast<std::uint16_t>(v[1]);
                const auto cost = static_cast<std::uint16_t>(v[2]);
                const auto side = static_cast<std::uint8_t>(v[3]);
                const auto act = static_cast<std::uint8_t>(v[4]);
                const auto sub = static_cast<std::uint8_t>(v[5]);
                const bool skip = v[6] != 0u;
                const bool in_carry = v[7] != 0u;
                const auto en = captain::calculate_energy({stam, cost, ptype, side, act, sub, skip, in_carry});
                unsigned affordable = 1u;
                if (!skip && act < content.attack.moves.size()) {
                    const auto m_idx = static_cast<std::size_t>(sub & 63u);
                    if (m_idx < content.attack.moves[act].size()) {
                        const auto& mv = content.attack.moves[act][m_idx];
                        const auto raw_cost = static_cast<std::uint16_t>(
                            mv.cost_low | ((static_cast<unsigned>(mv.cost_high_flags) & 3u) << 8u));
                        affordable = stam >= raw_cost ? 1u : 0u;
                    }
                }
                std::cout << en.stamina << ' '
                          << en.cost << ' '
                          << (en.weakened ? 1u : 0u) << ' '
                          << (en.carry ? 1u : 0u) << ' '
                          << affordable << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_restart_placement_batch(const captain::ShotContent& content) {
    if (!content.boundary_restart || !content.ai_area_choice) return 2;
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "throwmove") {
                std::array<std::uint32_t, 5> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                const auto res = captain::move_boundary_throw_target(
                    static_cast<std::uint8_t>(v[0]),
                    static_cast<std::uint8_t>(v[1]),
                    static_cast<std::uint8_t>(v[2]),
                    v[3] != 0u,
                    static_cast<std::uint8_t>(v[4]));
                std::cout << static_cast<unsigned>(res.cell) << ' '
                          << static_cast<unsigned>(res.horizontal_offset) << ' '
                          << static_cast<unsigned>(res.depth) << ' '
                          << (res.scan_candidates ? 1u : 0u) << '\n';
            } else if (cmd == "cornerpick") {
                std::array<std::uint32_t, 9> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                const auto side = static_cast<std::uint8_t>(v[0]);
                const auto bx = static_cast<std::uint8_t>(v[1]);
                const auto by = static_cast<std::uint8_t>(v[2]);
                const auto form = static_cast<std::uint8_t>(v[3]);
                const auto cur_taker = static_cast<std::uint8_t>(v[4]);
                const auto pressed = static_cast<std::uint8_t>(v[5]);
                const auto r1 = static_cast<std::uint8_t>(v[6]);
                const auto r2 = static_cast<std::uint8_t>(v[7]);
                const auto custom_byte = static_cast<std::uint8_t>(v[8]);

                const auto throw_taker = captain::select_boundary_throw_in_taker(
                    side, bx, by, *content.boundary_restart);
                const auto nav_taker = captain::navigate_boundary_restart_taker(
                    cur_taker, pressed, *content.boundary_restart);
                const auto choice = captain::choose_boundary_corner(
                    form, r1, *content.boundary_restart);
                const auto pack_recip = captain::select_boundary_corner_recipient(
                    content.ai_area_choice->recipient_rows[choice.recipient_row],
                    choice.taker, r1, r2);
                std::array<std::uint8_t, 8> custom_row{};
                custom_row.fill(custom_byte);
                const auto custom_recip = captain::select_boundary_corner_recipient(
                    custom_row, choice.taker, r1, r2);
                std::cout << static_cast<unsigned>(throw_taker) << ' '
                          << static_cast<unsigned>(nav_taker) << ' '
                          << static_cast<unsigned>(choice.formation) << ' '
                          << static_cast<unsigned>(choice.taker) << ' '
                          << static_cast<unsigned>(choice.candidate) << ' '
                          << static_cast<unsigned>(pack_recip) << ' '
                          << static_cast<unsigned>(custom_recip) << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_rebound_physics_batch(const captain::ShotContent& content) {
    if (!content.approach) return 2;
    auto vel = std::make_unique<captain::BallVelocityContent>();
    auto rec_in = std::make_unique<captain::BallRecoveryInput>();
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "ballbounce") {
                for (std::size_t i = 0; i < 64u; ++i) {
                    std::uint32_t w = 0u;
                    std::string tok;
                    if (!(stream >> tok) || !number(tok, w) || w > 65535u) return 1;
                    vel->quarter_wave[i] = static_cast<std::uint16_t>(w);
                }
                std::array<std::uint32_t, 11> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[7] > 3u || (v[8] != 0u && v[8] != 11u)) return 1;
                const auto dir = static_cast<std::uint8_t>(v[0]);
                const auto bx = static_cast<std::uint8_t>(v[1]);
                const auto by = static_cast<std::uint8_t>(v[2]);
                const auto xf = static_cast<std::uint8_t>(v[3]);
                const auto yf = static_cast<std::uint8_t>(v[4]);
                const auto cur_cell = static_cast<std::uint8_t>(v[5]);
                const auto dest_cell = static_cast<std::uint8_t>(v[6]);
                const auto origin = static_cast<captain::BallStepOrigin>(v[7]);
                const auto side = static_cast<std::uint8_t>(v[8]);
                const auto asub = static_cast<std::uint8_t>(v[9]);
                const auto r1 = static_cast<std::uint8_t>(v[10]);

                const auto bv = captain::calculate_ball_velocity(dir, *vel);
                const auto proj = captain::project_action5_ball(bx, by, xf, yf, dir, *vel);
                const auto step = captain::advance_ball_to_next_cell(
                    {static_cast<std::uint16_t>((unsigned(bx) << 8u) | xf),
                     static_cast<std::uint16_t>((unsigned(by) << 8u) | yf),
                     bv, cur_cell, dest_cell},
                    origin);
                const auto app = captain::calculate_shot_approach(
                    {bx, by, side, asub, r1}, *content.approach);
                std::cout << bv.x << ' ' << bv.y << ' '
                          << static_cast<unsigned>(proj.x) << ' ' << static_cast<unsigned>(proj.y) << ' '
                          << step.x << ' ' << step.y << ' '
                          << static_cast<unsigned>(step.cell) << ' '
                          << step.additions << ' '
                          << static_cast<unsigned>(step.event) << ' '
                          << (step.forced_destination ? 1u : 0u) << ' '
                          << (app.loose_ball ? 1u : 0u) << ' '
                          << static_cast<unsigned>(app.destination_cell) << '\n';
            } else if (cmd == "loosejitter") {
                std::array<std::uint32_t, 6> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                const auto bx = static_cast<std::uint8_t>(v[0]);
                const auto by = static_cast<std::uint8_t>(v[1]);
                const auto e2 = static_cast<std::uint8_t>(v[4]);
                const auto e3 = static_cast<std::uint8_t>(v[5]);
                const auto jit = captain::jitter_loose_ball(bx, by, e2, e3);
                *rec_in = captain::BallRecoveryInput{};
                rec_in->ball_x = bx;
                rec_in->ball_y = by;
                rec_in->ball_owner = static_cast<std::uint8_t>(v[2]);
                rec_in->opposing_player = static_cast<std::uint8_t>(v[3]);
                rec_in->random_e2 = e2;
                rec_in->random_e3 = e3;
                rec_in->players.fill({0u, 0u, true});
                rec_in->players[0] = {jit.x, jit.y, false};
                rec_in->players[10] = {jit.x, jit.y, false};
                unsigned out_bx = 255u, out_by = 255u, out_side = 255u, out_owner = 255u;
                if (jit.inside_field) {
                    const auto rec = captain::recover_ball(*rec_in);
                    out_bx = rec.ball_x;
                    out_by = rec.ball_y;
                    out_side = rec.possession_side;
                    out_owner = rec.ball_owner;
                } else {
                    bool rejected = false;
                    try {
                        (void)captain::recover_ball(*rec_in);
                    } catch (const std::invalid_argument&) {
                        rejected = true;
                    }
                    if (!rejected) return 1;
                }
                std::cout << static_cast<unsigned>(jit.x) << ' '
                          << static_cast<unsigned>(jit.y) << ' '
                          << (jit.inside_field ? 1u : 0u) << ' '
                          << out_bx << ' '
                          << out_by << ' '
                          << out_side << ' '
                          << out_owner << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_ai_counter_batch(const captain::ShotContent& content) {
    if (!content.ai_area_choice || !content.ai_field_choice ||
        !content.ai_goal_area_choice || !content.ai_keeper_choice) return 2;
    auto pdist = std::make_unique<captain::PassDistanceContent>();
    auto pos22 = std::make_unique<std::array<std::array<std::uint8_t, 2>, 22>>();
    auto mates10 = std::make_unique<std::array<std::array<std::uint8_t, 2>, 10>>();
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "aicounterplan") {
                std::array<std::uint32_t, 29> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] < 12u || v[0] > 21u || v[6] > 5u) return 1;
                const auto carrier = static_cast<std::uint8_t>(v[0]);
                const auto flags = static_cast<std::uint8_t>(v[1]);
                const auto alt = static_cast<std::uint8_t>(v[2]);
                const auto bx = static_cast<std::uint8_t>(v[3]);
                const auto by = static_cast<std::uint8_t>(v[4]);
                const auto r1 = static_cast<std::uint8_t>(v[5]);
                const auto r2 = static_cast<std::uint8_t>(v[7]);
                const auto menu_route = static_cast<std::uint8_t>(v[6]);
                const auto variant = static_cast<std::uint8_t>(v[8]);
                for (std::size_t i = 0; i < 10u; ++i) {
                    (*mates10)[i] = {static_cast<std::uint8_t>(v[9u + 2u * i]),
                                     static_cast<std::uint8_t>(v[10u + 2u * i])};
                }
                unsigned fcand_val = 255u;
                try {
                    const auto fcand = captain::choose_generic_ai_field_candidate(
                        carrier, flags, alt, bx, by, r1, content.field_players, *content.ai_field_choice);
                    fcand_val = fcand.candidate;
                } catch (const std::invalid_argument&) {}
                unsigned fpass_act = 255u, fpass_rec = 255u, fpass_cell = 255u;
                try {
                    const auto fpass = captain::plan_generic_ai_field_pass(
                        carrier, flags, alt, bx, by, r1, r2, *mates10,
                        content.field_players, *content.ai_field_choice, *content.ai_area_choice);
                    fpass_act = fpass.action;
                    fpass_rec = fpass.recipient ? static_cast<unsigned>(*fpass.recipient) : 255u;
                    fpass_cell = fpass.cell ? static_cast<unsigned>(*fpass.cell) : 255u;
                } catch (const std::invalid_argument&) {}
                const auto o2 = captain::choose_ordinary_one_two_recipient(carrier, bx, by, *mates10);
                unsigned gk_act = 255u, gk_sub = 255u;
                try {
                    const captain::FieldPlayerRecord gk{11u, 38u, 0u, 0u, 15u};
                    const auto gk_ai = captain::choose_opponent_keeper_action(
                        gk, content.goalkeepers, menu_route, r1, *content.ai_keeper_choice);
                    gk_act = gk_ai.action;
                    gk_sub = gk_ai.subtype;
                } catch (const std::invalid_argument&) {}
                unsigned gplan_act = 255u, gplan_rec = 255u;
                try {
                    const auto gplan = captain::plan_generic_goal_area_pass(
                        carrier, flags, alt, bx, by, r1, r2, variant, *mates10,
                        content.field_players, *content.ai_goal_area_choice, *content.ai_area_choice);
                    gplan_act = gplan.action;
                    gplan_rec = gplan.recipient ? static_cast<unsigned>(*gplan.recipient) : 255u;
                } catch (const std::invalid_argument&) {}
                std::cout << fcand_val << ' '
                          << fpass_act << ' '
                          << fpass_rec << ' '
                          << fpass_cell << ' '
                          << (o2 ? static_cast<unsigned>(*o2) : 255u) << ' '
                          << gk_act << ' '
                          << gk_sub << ' '
                          << gplan_act << ' '
                          << gplan_rec << '\n';
            } else if (cmd == "passtarget") {
                for (std::size_t i = 0; i < 20u; ++i) {
                    std::uint32_t d = 0u;
                    std::string tok;
                    if (!(stream >> tok) || !number(tok, d) || d > 255u) return 1;
                    pdist->values[i] = static_cast<std::uint8_t>(d);
                }
                std::array<std::uint32_t, 52> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                const auto carrier = static_cast<std::uint8_t>(v[0]);
                const auto cursor = static_cast<std::uint8_t>(v[1]);
                const auto held = static_cast<std::uint8_t>(v[2]);
                const auto bx = static_cast<std::uint8_t>(v[3]);
                const auto by = static_cast<std::uint8_t>(v[4]);
                const auto target_cell = static_cast<std::uint8_t>(v[5]);
                const auto prev_cell = static_cast<std::uint8_t>(v[6]);
                const auto outlet_mode = v[7] != 0u;
                for (std::size_t i = 0; i < 22u; ++i) {
                    (*pos22)[i] = {static_cast<std::uint8_t>(v[8u + 2u * i]),
                                   static_cast<std::uint8_t>(v[9u + 2u * i])};
                }
                const auto next_cur = captain::advance_ordinary_pass_cursor(cursor, held);
                const auto cands = captain::select_ordinary_pass_candidates(carrier, next_cur, *pos22);
                const auto rec_id = cands.count > 0u ? cands.ids[0] : static_cast<std::uint8_t>(255u);
                const auto rec_x = rec_id < 22u ? (*pos22)[rec_id][0] : std::uint8_t{0u};
                const auto rec_y = rec_id < 22u ? (*pos22)[rec_id][1] : std::uint8_t{0u};
                const auto resolved_cell = captain::resolve_pass_target_cell(rec_id, prev_cell, rec_x, rec_y);
                const auto dist = outlet_mode
                    ? captain::calculate_keeper_outlet_distance(bx, by, target_cell, *pdist)
                    : captain::calculate_pass_distance(bx, by, target_cell, *pdist);
                std::cout << static_cast<unsigned>(next_cur) << ' '
                          << static_cast<unsigned>(cands.count) << ' '
                          << static_cast<unsigned>(cands.allied_count) << ' '
                          << static_cast<unsigned>(cands.ids[0]) << ' '
                          << static_cast<unsigned>(cands.ids[1]) << ' '
                          << static_cast<unsigned>(resolved_cell) << ' '
                          << static_cast<unsigned>(dist) << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_outlet_clearance_batch(const captain::ShotContent& content) {
    if (!content.capture_clearance || !content.pass_race ||
        !content.movement || !content.ai_area_choice || !content.ai_pass_defense) return 2;
    auto field = std::make_unique<captain::FieldPhaseState>();
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "clearance") {
                std::array<std::uint32_t, 8> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if ((v[0] != 0u && v[0] != 11u) || v[4] > 21u || v[5] == 0u) return 1;
                *field = captain::FieldPhaseState{};
                field->side = static_cast<std::uint8_t>(v[0]);
                field->ball_x = static_cast<std::uint8_t>(v[1]);
                field->ball_y = static_cast<std::uint8_t>(v[2]);
                field->ball_owner = static_cast<std::uint8_t>(field->side == 0u ? 10u : 20u);
                field->random_first = static_cast<std::uint8_t>(v[3]);
                for (std::uint8_t s = 0u; s < 22u; ++s) {
                    field->roster[s] = {
                        static_cast<std::uint8_t>(s == field->ball_owner ? v[6] : v[7]),
                        5u, 0u};
                    if (s != 0u && s != 11u) {
                        const auto mx = static_cast<std::uint8_t>(100u + (s % 10u) * 8u);
                        const auto my = static_cast<std::uint8_t>(100u + (s < 11u ? 0u : 16u));
                        field->motion[captain::field_motion_index(s)].x = static_cast<std::uint16_t>(mx << 8u);
                        field->motion[captain::field_motion_index(s)].y = static_cast<std::uint16_t>(my << 8u);
                    }
                }
                captain::apply_capture_clearance_placement(*field, *content.capture_clearance);
                const auto race = captain::resolve_field_loose_ball_race(
                    *field, static_cast<std::uint8_t>(v[4]), static_cast<std::uint8_t>(v[5]),
                    content.field_players, *content.movement, *content.pass_race);
                std::cout << static_cast<unsigned>(field->side) << ' '
                          << static_cast<unsigned>(field->ball_x) << ' '
                          << static_cast<unsigned>(field->ball_y) << ' '
                          << static_cast<unsigned>(field->ball_cell) << ' '
                          << race.rounds << ' '
                          << static_cast<unsigned>(race.remaining) << ' '
                          << static_cast<unsigned>(race.active_candidate) << ' '
                          << static_cast<unsigned>(race.opposing_candidate) << ' '
                          << (race.winner ? static_cast<unsigned>(*race.winner) : 255u) << '\n';
            } else if (cmd == "goalarea") {
                std::array<std::uint32_t, 9> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] != 0u && v[0] != 11u) return 1;
                *field = captain::FieldPhaseState{};
                field->side = static_cast<std::uint8_t>(v[0]);
                field->ball_x = static_cast<std::uint8_t>(v[1]);
                field->ball_y = static_cast<std::uint8_t>(v[2]);
                field->keepers[field->side == 0u ? 1u : 0u].stun = static_cast<std::uint8_t>(v[3]);
                const bool chal = captain::control_keeper_challenge_available(*field);
                const auto sub = captain::resolve_goal_area_action_subtype(
                    static_cast<std::uint8_t>(v[4]),
                    static_cast<std::uint8_t>(v[5]),
                    static_cast<std::uint8_t>(v[6]));
                const auto id = static_cast<std::uint8_t>(v[7]);
                const auto rnd = static_cast<std::uint8_t>(v[8]);
                unsigned shot_def = 255u;
                unsigned pass_def = 255u;
                try {
                    shot_def = captain::choose_generic_ai_goal_area_shot_defense(
                        id, 0u, 0u, field->ball_x, field->ball_y, rnd,
                        content.field_players, *content.ai_area_choice, *content.ai_pass_defense);
                } catch (const std::invalid_argument&) {}
                try {
                    pass_def = captain::choose_generic_ai_goal_area_pass_defense(
                        id, 0u, 0u, field->ball_x, field->ball_y, rnd,
                        content.field_players, *content.ai_area_choice, *content.ai_pass_defense);
                } catch (const std::invalid_argument&) {}
                std::cout << (chal ? 1u : 0u) << ' '
                          << static_cast<unsigned>(sub) << ' '
                          << shot_def << ' '
                          << pass_def << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_onetwo_intercept_batch(const captain::ShotContent& content) {
    if (!content.flight || !content.field_encounter_comparison) return 2;
    auto field = std::make_unique<captain::FieldPhaseState>();
    auto roster = std::make_unique<captain::FieldRoster>();
    auto mates10 = std::make_unique<std::array<std::array<std::uint8_t, 2>, 10>>();
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "onetwo") {
                std::array<std::uint32_t, 41> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                const auto carrier = static_cast<std::uint8_t>(v[0]);
                if (carrier == 0u || carrier == 11u || carrier > 21u) return 1;
                *field = captain::FieldPhaseState{};
                field->side = carrier < 11u ? 0u : 11u;
                field->ball_owner = carrier;
                for (std::uint8_t s = 1u; s <= 10u; ++s) {
                    const auto mx = static_cast<std::uint8_t>(v[1u + 2u * (s - 1u)]);
                    const auto my = static_cast<std::uint8_t>(v[2u + 2u * (s - 1u)]);
                    field->motion[captain::field_motion_index(s)].x = static_cast<std::uint16_t>(mx << 8u);
                    field->motion[captain::field_motion_index(s)].y = static_cast<std::uint16_t>(my << 8u);
                    field->motion[captain::field_motion_index(s)].status = static_cast<std::uint8_t>((s % 3u) == 0u ? 1u : 0u);
                }
                for (std::uint8_t s = 0u; s < 10u; ++s) {
                    (*mates10)[s] = {
                        static_cast<std::uint8_t>(v[21u + 2u * s]),
                        static_cast<std::uint8_t>(v[22u + 2u * s])};
                }
                if (carrier <= 10u) {
                    const auto partners = captain::field_one_two_partners(*field);
                    std::cout << partners.size();
                    for (const auto p : partners) std::cout << ' ' << static_cast<unsigned>(p);
                    std::cout << '\n';
                } else {
                    const auto& cpos = (*mates10)[carrier - 12u];
                    const auto rec = captain::choose_ordinary_one_two_recipient(
                        carrier, cpos[0], cpos[1], *mates10);
                    std::cout << (rec ? 1u : 0u) << ' ' << (rec ? static_cast<unsigned>(*rec) : 255u) << '\n';
                }
            } else if (cmd == "flightburst") {
                std::array<std::uint32_t, 5> hdr{};
                for (std::size_t i = 0; i < hdr.size(); ++i) {
                    if (!next_number(stream, hdr[i], i == 3u ? 65535u : 255u)) return 1;
                }
                const auto side = static_cast<std::uint8_t>(hdr[0]);
                const auto atk_act = static_cast<std::uint8_t>(hdr[1]);
                const auto flight_flag = static_cast<std::uint8_t>(hdr[2]);
                const auto power = static_cast<std::uint16_t>(hdr[3]);
                const auto count = hdr[4];
                if ((side != 0u && side != 11u) || count > 6u) return 1;
                std::vector<captain::FlightContactChoice> choices;
                choices.reserve(count);
                for (std::size_t i = 0; i < count; ++i) {
                    std::array<std::uint32_t, 4> c{};
                    for (auto& cv : c) {
                        if (!next_number(stream, cv)) return 1;
                    }
                    choices.push_back({
                        static_cast<std::uint8_t>(c[0]), static_cast<std::uint8_t>(c[1]),
                        static_cast<std::uint8_t>(c[2]), static_cast<std::uint8_t>(c[3])});
                }
                std::string extra;
                if (stream >> extra) return 1;
                for (auto& r : *roster) r = {1u, 5u, 0u};
                if ((atk_act == 1u || atk_act == 3u) && flight_flag == 1u) {
                    (void)captain::general_pass_comparison_content(atk_act, flight_flag, content);
                } else {
                    bool rejected = false;
                    try {
                        (void)captain::general_pass_comparison_content(atk_act, flight_flag, content);
                    } catch (const std::invalid_argument&) {
                        rejected = true;
                    }
                    if (!rejected) return 1;
                }
                const auto burst = captain::resolve_prepared_flight_contacts(
                    *roster, choices, content.field_players, content.defense, *content.flight,
                    {side, power});
                const unsigned last_id = burst.contacts.empty() ? 255u : burst.contacts.back().player_id;
                const unsigned last_base = burst.contacts.empty() ? 0u : burst.contacts.back().preparation.base_strength;
                std::cout << (burst.stopped ? 1u : 0u) << ' '
                          << static_cast<unsigned>(burst.result_code) << ' '
                          << static_cast<unsigned>(burst.remaining_power) << ' '
                          << burst.contacts.size() << ' '
                          << last_id << ' '
                          << last_base << '\n';
            } else if (cmd == "interrupt") {
                std::array<std::uint32_t, 8> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                captain::FieldInterruptionState st{};
                st.status.fill(7u);
                st.keeper_penalties = {3u, 5u};
                const auto res = captain::resolve_field_interruption({
                    static_cast<std::uint8_t>(v[0]), static_cast<std::uint8_t>(v[1]),
                    static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[3]),
                    static_cast<std::uint8_t>(v[4]), static_cast<std::uint8_t>(v[5]),
                    static_cast<std::uint8_t>(v[6]), static_cast<std::uint8_t>(v[7]),
                    st});
                const unsigned r_route = res.restart
                    ? (res.restart->route == captain::FieldRestartRoute::goal_area_restart ? 1u : 0u)
                    : 255u;
                const unsigned r_sit = res.restart ? static_cast<unsigned>(res.restart->situation) : 255u;
                std::cout << (res.triggered ? 1u : 0u) << ' '
                          << static_cast<unsigned>(res.result_code) << ' '
                          << r_route << ' '
                          << r_sit << ' '
                          << static_cast<unsigned>(res.state.status[0]) << ' '
                          << static_cast<unsigned>(res.state.keeper_penalties[0]) << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_halftime_tactics_batch(const captain::ShotContent& content) {
    if (!content.world_step || !content.classic_fixtures) return 2;
    auto runtime = std::make_unique<captain::MatchRuntimeState>();
    auto restored = std::make_unique<captain::MatchRuntimeState>();
    auto bench = std::make_unique<captain::ClassicBenchState>();
    const auto id = captain::match_content_identity("halftime-tactics-probe", std::nullopt, std::nullopt);
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "tacflow") {
                std::array<std::uint32_t, 9> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                const auto stage = static_cast<std::uint8_t>(v[0]);
                const auto seen_story = static_cast<std::uint8_t>(v[1]);
                const auto side = static_cast<std::uint8_t>(v[2]);
                const auto form = static_cast<std::uint8_t>(v[3]);
                const auto def_tac = static_cast<std::uint8_t>(v[4]);
                const auto slot_a = static_cast<std::uint8_t>(v[5]);
                const auto slot_b = static_cast<std::uint8_t>(v[6]);
                const auto bench_idx = static_cast<std::size_t>(v[7]);
                const auto campaign = static_cast<std::uint8_t>(v[8]);

                *runtime = captain::MatchRuntimeState{};
                runtime->session.phase = captain::FieldSessionPhase::observed_period_dispatch;
                runtime->session.current.clock = {0u, 1u, 128u, 0u, 0u};
                auto& f = runtime->session.current.field;
                f.side = 0u;
                f.ball_owner = 10u;
                f.ball_x = 128u;
                f.ball_y = 128u;
                f.ball_cell = 126u;
                f.elapsed = 2u;
                f.selected_defenders = 2u;
                f.movement_region = 129u;
                for (std::uint8_t s = 0u; s < 22u; ++s) {
                    const std::uint8_t rtype = s == 0u ? 19u : (s < 11u ? s : static_cast<std::uint8_t>(35u + (s - 11u)));
                    f.roster[s] = {rtype, 5u, 220u};
                    if (s != 0u && s != 11u) {
                        const auto idx = captain::field_motion_index(s);
                        f.motion[idx].x = static_cast<std::uint16_t>((60u + s * 4u) << 8u);
                        f.motion[idx].y = static_cast<std::uint16_t>(100u << 8u);
                    }
                }
                runtime->session.score = captain::MatchScoreContext{2u, 2u, 199u};
                runtime->session.experience = captain::ExperienceState{};
                runtime->session.experience->totals[10] = 120u;
                runtime->session.action = captain::ActionContext{7u, 2u, 199u, 42u, 17u, 153u, 7u, 96u};
                runtime->session.recovery = captain::RecoveryContext{12u, 128u, 77u, 2u, 0u, 221u};
                runtime->session.control = captain::ControlContext{9u, 0u, 3u, 88u, 123u, 7u, 0u};
                runtime->session.scheduling = captain::SchedulingContext{4u, 1u, 0u, {1u, 2u, 77u, 88u, 99u}};
                runtime->session.lifecycle = captain::ClassicMatchLifecycleContext{};
                runtime->session.lifecycle->opponent2b = static_cast<std::uint8_t>(3u + stage);
                runtime->session.lifecycle->period27 = 0u;
                runtime->session.lifecycle->opening44f = 0u;
                runtime->session.human_defense_choices = captain::HumanDefenseChoices{};
                runtime->session.human_defense_choices->actions = {4u, 3u, 255u, 255u, 6u};
                runtime->session.human_defense_choices->subtypes = {1u, 2u, 3u, 4u, 154u};
                runtime->session.keeper_menu_action = std::uint8_t{8u};
                runtime->retained_defense_action = std::uint8_t{8u};
                runtime->session.area_defender_cursor = 255u;
                runtime->session.area_sequence_result = 197u;
                runtime->session.special_move_context = captain::SpecialMoveSessionContext{};
                runtime->session.special_move_context->cursor622 = std::uint8_t{17u};

                f = captain::apply_classic_team_tactics(f, side, {form, def_tac});
                f = captain::swap_classic_active_outfield_slots(f, slot_a, slot_b, false);

                *bench = captain::ClassicBenchState{};
                bench->campaign = campaign;
                for (std::size_t bi = 0u; bi < captain::kClassicOutfieldBenchCount; ++bi) {
                    bench->slots[bi] = {static_cast<std::uint8_t>(25u + bi), 5u, 150u};
                }
                bench->slots[7] = {captain::kClassicMisugiType, 5u, 150u};
                bench->slots[8] = {20u, 5u, 150u};
                bench->slots[9] = {21u, 5u, 150u};
                *bench = captain::initialize_classic_bench_stamina(
                    *bench, 0u, content.field_players, content.goalkeepers, *content.world_step);
                const auto sub = captain::substitute_classic_bench_player(f, *bench, slot_a, bench_idx);
                f = sub.field;
                *bench = sub.bench;

                std::ostringstream saved1(std::ios::binary);
                captain::write_match_save(saved1, *runtime, id);
                std::istringstream in_s(saved1.str(), std::ios::binary);
                *restored = captain::load_match_save(in_s, id);
                std::ostringstream saved2(std::ios::binary);
                captain::write_match_save(saved2, *restored, id);
                const auto team_idx = side == 0u ? 0u : 1u;
                const bool roundtrip_ok = (saved1.str() == saved2.str())
                    && restored->session.current.field.teams[team_idx].formation == form
                    && restored->session.current.field.teams[team_idx].defense_tactic == def_tac
                    && restored->session.current.field.roster[slot_a].type == sub.incoming_type;

                const unsigned comm = captain::classic_halftime_commentary_id(stage);
                const auto story = captain::classic_halftime_story_cutscene_id(stage, seen_story);
                std::cout << comm << ' '
                          << (story ? static_cast<unsigned>(*story) : 255u) << ' '
                          << static_cast<unsigned>(restored->session.current.field.teams[team_idx].formation) << ' '
                          << static_cast<unsigned>(restored->session.current.field.teams[team_idx].defense_tactic) << ' '
                          << static_cast<unsigned>(restored->session.current.field.roster[slot_a].type) << ' '
                          << static_cast<unsigned>(restored->session.current.field.roster[slot_b].type) << ' '
                          << static_cast<unsigned>(bench->substitutions_used) << ' '
                          << (roundtrip_ok ? 1u : 0u) << '\n';
            } else if (cmd == "periodflow") {
                std::array<std::uint32_t, 5> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                captain::ClassicOriginalPeriodContext orig{};
                orig.stage = static_cast<std::uint8_t>(v[0]);
                orig.opponent_team = static_cast<std::uint8_t>(v[1]);
                orig.opening_kickoff_side = 0u;
                auto flow = captain::begin_classic_match_flow(orig);
                const auto hg = static_cast<std::uint8_t>(v[2]);
                const auto ag = static_cast<std::uint8_t>(v[3]);
                for (std::uint8_t g = 0u; g < hg; ++g) flow = captain::record_classic_flow_goal(flow, 0u);
                for (std::uint8_t g = 0u; g < ag; ++g) flow = captain::record_classic_flow_goal(flow, 11u);
                const auto steps = v[4];
                for (std::uint32_t s = 0u; s < steps; ++s) {
                    flow = captain::end_classic_flow_period(flow);
                    if (flow.stage != captain::ClassicMatchFlowStage::interval) break;
                    flow = captain::start_classic_flow_next_period(flow);
                }
                std::cout << static_cast<unsigned>(flow.stage) << ' '
                          << static_cast<unsigned>(flow.period) << ' '
                          << (flow.result_route ? static_cast<unsigned>(*flow.result_route) : 255u) << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_special_duel_matrix_batch(const captain::ShotContent& content) {
    if (!content.special_moves || !content.field_encounter_comparison || !content.area_comparison) return 2;
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "specmenu") {
                std::array<std::uint32_t, 20> v{};
                for (auto& vv : v) {
                    if (!next_number(stream, vv)) return 1;
                }
                const auto ns = static_cast<captain::SpecialMoveNamespace>(v[1]);
                captain::SpecialMoveSelectionInput sel{};
                sel.name_space = ns;
                sel.action = static_cast<std::uint8_t>(v[2]);
                sel.raw_type = static_cast<std::uint8_t>(v[3]);
                sel.ball_variant = static_cast<std::uint8_t>(v[4]);
                sel.mode446 = static_cast<std::uint8_t>(v[5]);
                sel.route621 = static_cast<std::uint8_t>(v[6]);
                sel.story2b = static_cast<std::uint8_t>(v[7]);
                sel.flags448 = static_cast<std::uint8_t>(v[8]);
                sel.flags449 = static_cast<std::uint8_t>(v[9]);
                for (std::size_t i = 0; i < 10u; ++i) sel.home_types[i] = static_cast<std::uint8_t>(v[10u + i]);
                std::array<std::uint32_t, 3> tail{};
                for (std::size_t i = 0; i < tail.size(); ++i) {
                    if (!next_number(stream, tail[i], i == 1u ? 65535u : 255u)) return 1;
                }
                const auto press_count = tail[0];
                const auto stamina = static_cast<std::uint16_t>(tail[1]);
                const auto do_norm = tail[2] != 0u;
                if (press_count > 16u) return 1;
                std::vector<std::uint8_t> presses(press_count);
                for (std::size_t i = 0; i < press_count; ++i) {
                    std::uint32_t pv = 0u;
                    if (!next_number(stream, pv)) return 1;
                    presses[i] = static_cast<std::uint8_t>(pv);
                }
                std::string extra;
                if (stream >> extra) return 1;

                auto menu = captain::begin_special_move_menu(static_cast<std::uint8_t>(v[0]), sel, *content.special_moves);
                const auto opts_n = menu.chooser.special_options.size();
                if (!menu.uses_chooser) {
                    // Unreachable here since begin_special_move_menu sets uses_chooser=true, kept explicit.
                }
                for (const auto p : presses) {
                    if (menu.stage == captain::SpecialMoveMenuStage::choosing) {
                        menu = captain::poll_special_move_menu(menu, p);
                    }
                }
                if (menu.stage == captain::SpecialMoveMenuStage::raw_returned) {
                    const auto& table = ns == captain::SpecialMoveNamespace::field_attack
                        ? content.attack.moves : content.defense.moves;
                    menu = captain::inspect_special_move_menu(menu, stamina, table.at(sel.action));
                    if (do_norm && menu.stage == captain::SpecialMoveMenuStage::inspected &&
                        ns == captain::SpecialMoveNamespace::field_attack && sel.action == 0u) {
                        menu = captain::normalize_special_move_attack(menu, sel.ball_variant);
                    }
                }
                const unsigned raw_res = menu.chooser.result ? static_cast<unsigned>(*menu.chooser.result) : 255u;
                const unsigned aff = menu.inspection ? (menu.inspection->affordable ? 1u : 0u) : 255u;
                const unsigned cost = menu.inspection ? static_cast<unsigned>(menu.inspection->raw_cost) : 0u;
                const unsigned norm = menu.normalized_subtype ? static_cast<unsigned>(*menu.normalized_subtype) : 255u;
                std::cout << opts_n << ' '
                          << static_cast<unsigned>(menu.stage) << ' '
                          << raw_res << ' '
                          << aff << ' '
                          << cost << ' '
                          << norm << '\n';
            } else if (cmd == "cmpmatrix") {
                std::array<std::uint32_t, 4> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                captain::FieldComparisonSelection sel{};
                if (v[0] == 0u) {
                    sel = captain::select_field_encounter_comparison(
                        static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2]),
                        *content.field_encounter_comparison);
                } else if (v[0] == 1u) {
                    sel = captain::select_area_comparison(
                        static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2]),
                        *content.area_comparison, content.field_comparison.eligibility);
                } else if (v[0] == 2u) {
                    sel = captain::select_field_comparison(
                        static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2]),
                        static_cast<std::uint8_t>(v[3]), content.field_comparison);
                } else {
                    return 1;
                }
                std::cout << static_cast<unsigned>(sel.table_index) << ' '
                          << (sel.eligible ? 1u : 0u) << ' '
                          << static_cast<unsigned>(sel.range) << ' '
                          << static_cast<unsigned>(sel.offset) << ' '
                          << static_cast<unsigned>(sel.thresholds[0]) << ' '
                          << static_cast<unsigned>(sel.thresholds[1]) << ' '
                          << static_cast<unsigned>(sel.thresholds[2]) << ' '
                          << static_cast<unsigned>(sel.thresholds[3]) << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_password_edges_batch(const captain::ShotContent& content) {
    (void)content;
    std::unique_ptr<captain::ClassicOriginalPasswordContent> pwd_content;
    std::string cached_pwd_path;
    auto camp = std::make_unique<captain::ClassicCampaignState>();
    auto decoded_camp = std::make_unique<captain::ClassicCampaignState>();
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "origpwd") {
                std::string pwd_path;
                if (!(stream >> pwd_path)) return 1;
                if (!pwd_content || pwd_path != cached_pwd_path) {
                    std::ifstream pf(pwd_path, std::ios::binary);
                    if (!pf) return 2;
                    pwd_content = std::make_unique<captain::ClassicOriginalPasswordContent>(
                        captain::read_classic_original_password_content(pf));
                    cached_pwd_path = pwd_path;
                }
                std::array<std::uint32_t, 17> v{};
                for (std::size_t i = 0; i < v.size(); ++i) {
                    const std::uint32_t max_v = (i >= 6u && i < 16u) ? 65535u : 255u;
                    if (!next_number(stream, v[i], max_v)) return 1;
                }
                std::string extra;
                if (stream >> extra) return 1;
                captain::ClassicOriginalPasswordEncodeInput enc_in{};
                enc_in.stage26 = static_cast<std::uint8_t>(v[0]);
                enc_in.mode446 = static_cast<std::uint8_t>(v[1]);
                enc_in.flags448 = static_cast<std::uint8_t>(v[2]);
                enc_in.misugi44d = static_cast<std::uint8_t>(v[3]);
                enc_in.entropy_e1_e2 = std::array<std::uint8_t, 2>{
                    static_cast<std::uint8_t>(v[4]), static_cast<std::uint8_t>(v[5])};
                for (std::size_t i = 0; i < 10u; ++i) {
                    enc_in.experience[i] = static_cast<std::uint16_t>(v[6u + i]);
                }
                const auto syms = captain::encode_classic_original_password(enc_in, *pwd_content);
                std::vector<std::uint8_t> vec(syms.begin(), syms.end());
                const auto tamper_idx = v[16];
                if (tamper_idx < 18u) {
                    vec[tamper_idx] = static_cast<std::uint8_t>((vec[tamper_idx] + 1u) & 63u);
                } else if (tamper_idx == 18u) {
                    vec.pop_back();
                } else if (tamper_idx == 19u) {
                    vec[0] = 64u;
                }
                const auto dec = captain::decode_classic_original_password(vec, *pwd_content);
                if (!dec) {
                    std::cout << "nullopt\n";
                } else {
                    std::cout << static_cast<unsigned>(dec->stage26) << ' '
                              << static_cast<unsigned>(dec->mode446) << ' '
                              << static_cast<unsigned>(dec->flags448) << ' '
                              << static_cast<unsigned>(dec->misugi44d) << ' '
                              << static_cast<unsigned>(dec->experience[0]) << ' '
                              << static_cast<unsigned>(dec->experience[9]) << '\n';
                }
            } else if (cmd == "origkbd") {
                std::string pwd_path;
                if (!(stream >> pwd_path)) return 1;
                if (!pwd_content || pwd_path != cached_pwd_path) {
                    std::ifstream pf(pwd_path, std::ios::binary);
                    if (!pf) return 2;
                    pwd_content = std::make_unique<captain::ClassicOriginalPasswordContent>(
                        captain::read_classic_original_password_content(pf));
                    cached_pwd_path = pwd_path;
                }
                std::array<std::uint32_t, 4> v{};
                for (auto& vv : v) {
                    if (!next_number(stream, vv)) return 1;
                }
                std::string extra;
                if (stream >> extra) return 1;
                captain::ClassicOriginalPasswordKeyboard kbd{};
                kbd.character_cursor = static_cast<std::uint8_t>(v[0]);
                kbd.caret = static_cast<std::uint8_t>(v[1]);
                const auto res = captain::poll_classic_original_password_keyboard(
                    kbd, static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[3]), *pwd_content);
                std::cout << static_cast<unsigned>(res.operation) << ' '
                          << static_cast<unsigned>(res.state.character_cursor) << ' '
                          << static_cast<unsigned>(res.state.caret) << ' '
                          << static_cast<unsigned>(res.state.symbols[kbd.caret]) << '\n';
            } else if (cmd == "agypwd") {
                std::array<std::uint32_t, 10> v{};
                for (std::size_t i = 0; i < v.size(); ++i) {
                    const std::uint32_t max_v = (i == 2u || i == 6u || i == 7u) ? 65535u : 255u;
                    if (!next_number(stream, v[i], max_v)) return 1;
                }
                std::string extra;
                if (stream >> extra) return 1;
                *camp = captain::ClassicCampaignState{};
                camp->current_stage = static_cast<std::uint8_t>(v[0]);
                camp->completed = v[1] != 0u;
                camp->total_matches_played = static_cast<std::uint16_t>(v[2]);
                camp->retries = static_cast<std::uint8_t>(v[3]);
                camp->player_levels[1] = static_cast<std::uint8_t>(v[4]);
                camp->player_levels[32] = static_cast<std::uint8_t>(v[5]);
                camp->campaign_xp[0][0] = static_cast<std::uint16_t>(v[6]);
                camp->campaign_xp[2][0] = static_cast<std::uint16_t>(v[7]);
                const auto total_stages = static_cast<std::uint8_t>(v[8]);
                const auto fmt_mode = v[9];
                auto code = captain::encode_classic_continue_password(*camp);
                if (fmt_mode == 1u) {
                    for (char& ch : code) {
                        if (ch == '-') ch = ' ';
                        else if (ch == '0') ch = 'o';
                        else if (ch == '1') ch = 'i';
                        else if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
                    }
                } else if (fmt_mode == 2u) {
                    code[0] = (code[0] == '0') ? '1' : '0';
                } else if (fmt_mode == 3u) {
                    code[0] = 'U';
                } else if (fmt_mode == 4u) {
                    // Arabic UTF-8 byte sequence inside Crockford token must reject cleanly.
                    code.replace(0u, 1u, "\xD8\xA3");
                } else if (fmt_mode == 5u) {
                    // Kana UTF-8 byte sequence inside Crockford token must reject cleanly.
                    code.replace(0u, 1u, "\xE3\x82\xA2");
                } else if (fmt_mode == 6u) {
                    // Flip trailing padding bit (bit 0 of final quintet).
                    const char last = code.back();
                    code.back() = (last == '0') ? '1' : '0';
                }
                *decoded_camp = captain::decode_classic_continue_password(code, total_stages);
                std::cout << static_cast<unsigned>(decoded_camp->current_stage) << ' '
                          << (decoded_camp->completed ? 1u : 0u) << ' '
                          << static_cast<unsigned>(decoded_camp->retries) << ' '
                          << static_cast<unsigned>(decoded_camp->player_levels[1]) << ' '
                          << static_cast<unsigned>(decoded_camp->player_levels[32]) << ' '
                          << static_cast<unsigned>(decoded_camp->campaign_xp[0][0]) << ' '
                          << static_cast<unsigned>(decoded_camp->campaign_xp[2][0]) << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_late_whistle_batch(const captain::ShotContent& content) {
    if (!content.world_step) return 2;
    auto session = std::make_unique<captain::PhaseSessionState>();
    auto runtime = std::make_unique<captain::MatchRuntimeState>();
    auto restored = std::make_unique<captain::MatchRuntimeState>();
    const auto id = captain::match_content_identity("late-whistle-probe", std::nullopt, std::nullopt);
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "clockwhistle") {
                std::array<std::uint32_t, 8> v{};
                if (!read_fields(stream, v, 2)) return 1;
                captain::MatchClockState st{};
                st.remaining = static_cast<std::uint16_t>((v[0] & 255u) | ((v[1] & 255u) << 8u));
                st.extra_time = static_cast<std::uint8_t>(v[2]);
                st.flags = static_cast<std::uint8_t>(v[3]);
                st.script_flags = static_cast<std::uint8_t>(v[4]);
                st.ball_mode = static_cast<std::uint8_t>(v[5]);
                const auto res = captain::advance_match_clock(
                    st, static_cast<std::uint8_t>(v[6]), static_cast<std::uint8_t>(v[7]));
                std::cout << static_cast<unsigned>(res.continuation) << ' '
                          << static_cast<unsigned>(res.state.remaining) << ' '
                          << static_cast<unsigned>(res.state.extra_time) << ' '
                          << static_cast<unsigned>(res.state.flags) << ' '
                          << static_cast<unsigned>(res.state.ball_mode) << ' '
                          << static_cast<unsigned>(res.state.script_flags) << ' '
                          << (res.request_clock_display ? 1u : 0u) << ' '
                          << (res.request_warning_cue ? 1u : 0u) << '\n';
            } else if (cmd == "whistlechain") {
                std::array<std::uint32_t, 8> v{};
                if (!read_fields(stream, v)) return 1;
                constexpr std::array<captain::FieldSessionPhase, 10> kTermPhases{{
                    captain::FieldSessionPhase::period_end,
                    captain::FieldSessionPhase::keeper_area_contact_period_end,
                    captain::FieldSessionPhase::keeper_area_prefix_period_end,
                    captain::FieldSessionPhase::area_pass_nonterminal_period_end,
                    captain::FieldSessionPhase::area_pass_terminal_period_end,
                    captain::FieldSessionPhase::area_pass_capture_period_end,
                    captain::FieldSessionPhase::area_pass_blocked_period_end,
                    captain::FieldSessionPhase::shot_pass_period_end,
                    captain::FieldSessionPhase::area_action4_period_end,
                    captain::FieldSessionPhase::area_action4_restart_period_end,
                }};
                const auto pidx = v[0];
                if (pidx >= kTermPhases.size() || v[1] > 3u) return 1;
                const auto p_kind = static_cast<captain::ClassicMatchPeriod>(v[1]);
                const auto stage = static_cast<std::uint8_t>(v[2]);
                const auto opp_team = static_cast<std::uint8_t>(v[3]);
                const auto open_side = static_cast<std::uint8_t>(v[4]);
                const auto lg = static_cast<std::uint8_t>(v[5]);
                const auto rg = static_cast<std::uint8_t>(v[6]);
                const auto rem_clk = static_cast<std::uint8_t>(v[7]);

                *session = captain::PhaseSessionState{};
                session->phase = kTermPhases[pidx];
                session->lifecycle = captain::ClassicMatchLifecycleContext{
                    captain::ClassicMatchLifecycleStage::timed_match,
                    static_cast<std::uint8_t>(v[1]), open_side, opp_team, std::nullopt};
                session->current.clock = {rem_clk, 0u, 0u, 128u, 129u};
                auto& f = session->current.field;
                f.side = 11u;
                f.ball_owner = 17u;
                f.ball_x = 60u;
                f.ball_y = 124u;
                f.ball_cell = (pidx == 0u) ? captain::field_cell_at(f.ball_x, f.ball_y) : std::uint8_t{17u};
                f.elapsed = 1u;
                for (auto& m : f.motion) {
                    m.x = static_cast<std::uint16_t>((60u << 8u) | 17u);
                    m.y = static_cast<std::uint16_t>((124u << 8u) | 211u);
                }
                for (auto& p : f.roster) p = {2u, 0u, 400u};
                session->score = captain::MatchScoreContext{lg, rg, static_cast<std::uint8_t>(v[1])};
                session->action = captain::ActionContext{1u, 1u, 0u, 0u, 0u, 0u, 0u, 5u};
                session->recovery = captain::RecoveryContext{1u, 0u, 0u, 1u, 0u, 3u};
                session->control = captain::ControlContext{1u, 64u, 1u, 0u, 0u, 0u, 0u};
                session->scheduling = captain::SchedulingContext{};
                session->experience = captain::ExperienceState{};
                session->experience->opponent_stage = stage;
                session->experience->totals[10] = 0x0100u;

                if (pidx == 1u || pidx == 2u) {
                    session->action->action = 0u;
                    session->action->cursor = 1u;
                    f.selected_defenders = 1u;
                    session->scheduling->selected_ids = {1u, 0u, 0u, 0u, 0u};
                    session->control->facing = 0u;
                    session->control->motion_requested = 16u;
                    session->keeper_area = captain::KeeperAreaContext{255u};
                    session->area_defense = captain::KeeperAreaDefenseContext{{3u, 255u, 255u, 255u}, {}, 0u, 0u};
                    session->area_ai_target = captain::PhaseSessionState::AreaAiTarget{0u, 0u, 20u};
                    session->area_sequence_result = 1u;
                    session->special_move_context = captain::SpecialMoveSessionContext{};
                    session->special_move_context->move_cost43f = std::uint16_t{20u};
                    session->special_move_context->defense_effect445 = std::uint8_t{0u};
                    session->special_move_context->defense_subtype43e = std::uint8_t{0u};
                    session->keeper_menu_action = std::uint8_t{3u};
                    if (pidx == 1u) {
                        session->area_contact = captain::AreaContactContext{0u, 3u, 0u, 0u, 15u, 20u, 4u, 1u, 80u, 1u, false};
                        session->special_move_context->prepared_strength32 = std::uint16_t{15u};
                    } else {
                        session->area_defender_cursor = 1u;
                    }
                } else if (pidx >= 3u && pidx <= 6u) {
                    session->action->action = 1u;
                    session->saved_ball_flight_flag = 1u;
                    session->area_ai_target = captain::PhaseSessionState::AreaAiTarget{18u, f.ball_cell, 20u};
                    session->shot_flight = captain::ShotFlightContext{4u, f.ball_cell, 255u, false};
                    session->ball_trajectory = captain::BallTrajectoryContext{
                        static_cast<std::uint16_t>((unsigned(f.ball_x) << 8u) | 17u),
                        static_cast<std::uint16_t>((124u << 8u) | 211u), 0u, 0u, 3u, 1u};
                    f.selected_defenders = (pidx == 3u || pidx == 4u) ? 1u : 0u;
                    if (f.selected_defenders) session->scheduling->selected_ids = {1u, 0u, 0u, 0u, 0u};
                    session->area_pass_contact = captain::AreaPassContactContext{1u, 30u};
                    session->area_sequence_result = (pidx == 3u) ? 1u : ((pidx == 5u) ? 3u : 2u);
                    if (pidx >= 5u) { f.side = 0u; f.ball_owner = 1u; session->recovery->ball_variant = 0u; }
                    session->area_contact = captain::AreaContactContext{
                        0u, 2u, 0u, 0u, 12u, 30u, 8u, 2u, 70u,
                        static_cast<std::uint8_t>(pidx == 3u ? 1u : (pidx == 5u ? 3u : 2u)), false};
                } else if (pidx == 7u) {
                    f.side = 0u; f.ball_owner = 7u; f.ball_x = 180u; f.ball_y = 124u; f.ball_cell = 197u;
                    for (auto& m : f.motion) {
                        m.x = static_cast<std::uint16_t>((180u << 8u) | 17u);
                        m.y = static_cast<std::uint16_t>((124u << 8u) | 211u);
                    }
                    session->action->action = 0u; session->action->menu_route = 0u;
                    session->saved_ball_flight_flag = 1u;
                    session->recovery->ball_variant = 0u; session->recovery->opposing_player = 12u;
                    f.selected_defenders = 1u; session->scheduling->selected_ids = {12u, 0u, 0u, 0u, 0u};
                    session->human_defense_choices = captain::HumanDefenseChoices{};
                    session->human_defense_choices->actions = {2u, 255u, 255u, 255u, 255u};
                    session->shot_flight = captain::ShotFlightContext{10u, f.ball_cell, 255u, true};
                    session->ball_trajectory = captain::BallTrajectoryContext{
                        static_cast<std::uint16_t>((180u << 8u) | 17u),
                        static_cast<std::uint16_t>((124u << 8u) | 211u), 0u, 0u, 3u, 1u};
                    session->area_pass_contact = captain::AreaPassContactContext{0u, 32u};
                    session->area_sequence_result = 0u;
                    session->area_defender_cursor = 0u;
                    session->area_contact = captain::AreaContactContext{0u, 2u, 0u, 0u, 16u, 32u, 0u, 0u, 255u, 0u, false};
                } else if (pidx == 8u || pidx == 9u) {
                    session->action->action = 4u;
                    session->action->menu_route = (pidx == 8u) ? 1u : 3u;
                    session->recovery->ball_variant = 0u;
                    session->area_defense = captain::KeeperAreaDefenseContext{};
                    session->area_ai_target = captain::PhaseSessionState::AreaAiTarget{};
                    session->special_move_context = captain::SpecialMoveSessionContext{};
                    session->special_move_context->story_stage2b = opp_team;
                    if (pidx == 9u) {
                        f.ball_owner = 14u; f.elapsed = 19u; session->recovery->opposing_player = 0u;
                        f.selected_defenders = 1u; session->scheduling->selected_ids = {0u, 0u, 0u, 0u, 0u};
                        session->area_sequence_result = 1u;
                        session->area_contact = captain::AreaContactContext{0u, 6u, 0u, 0u, 15u, 20u, 4u, 1u, 90u, 1u, false};
                        session->area_action4_restart = captain::AreaAction4RestartContext{1u, 0u, 6u};
                        session->area_action4_restart_power = captain::AreaAction4RestartPowerContext{20u, 21u};
                    }
                }

                captain::ClassicOriginalPeriodContext orig{};
                orig.stage = stage;
                orig.opponent_team = opp_team;
                orig.opening_kickoff_side = open_side;
                captain::ClassicPeriodSessionInput ctx{p_kind, orig, std::nullopt, std::uint16_t{0x2468u}};
                ctx.kickoff_field_task_held1c = std::uint8_t{0u};

                auto step1 = captain::transition_classic_period_session(
                    *session, captain::ClassicPeriodEvent::tick, {},
                    content.field_players, content.goalkeepers, &*content.world_step);
                auto step2 = captain::transition_classic_period_session(
                    step1.state, captain::ClassicPeriodEvent::presentation_complete, {},
                    content.field_players, content.goalkeepers, &*content.world_step);
                auto step3 = captain::transition_classic_period_session(
                    step2.state, captain::ClassicPeriodEvent::presentation_complete, ctx,
                    content.field_players, content.goalkeepers, &*content.world_step);

                unsigned act = step3.resolution ? static_cast<unsigned>(step3.resolution->action) : 255u;
                unsigned nxt_per = (step3.resolution && step3.resolution->next_period)
                    ? static_cast<unsigned>(*step3.resolution->next_period) : 255u;
                unsigned nxt_clk = step3.resolution ? static_cast<unsigned>(step3.resolution->next_clock_remaining) : 0u;
                unsigned kick_s = step3.resolution ? static_cast<unsigned>(step3.resolution->next_kickoff_side) : 255u;
                unsigned res_rt = (step3.resolution && step3.resolution->result_route)
                    ? static_cast<unsigned>(*step3.resolution->result_route) : 255u;
                unsigned final_phase = static_cast<unsigned>(step3.state.phase);
                if (step3.state.phase == captain::FieldSessionPhase::observed_interval_stamina) {
                    auto step4 = captain::transition_classic_period_session(
                        step3.state, captain::ClassicPeriodEvent::presentation_complete, ctx,
                        content.field_players, content.goalkeepers, &*content.world_step);
                    auto step5 = captain::transition_classic_period_session(
                        step4.state, captain::ClassicPeriodEvent::presentation_complete, ctx,
                        content.field_players, content.goalkeepers, &*content.world_step);
                    final_phase = static_cast<unsigned>(step5.state.phase);
                    *runtime = captain::MatchRuntimeState{};
                    runtime->session = std::move(step5.state);
                    if (runtime->session.keeper_menu_action) {
                        runtime->retained_defense_action = *runtime->session.keeper_menu_action;
                    }
                    std::ostringstream out1(std::ios::binary);
                    captain::write_match_save(out1, *runtime, id);
                    std::istringstream in1(out1.str(), std::ios::binary);
                    *restored = captain::load_match_save(in1, id);
                    std::ostringstream out2(std::ios::binary);
                    captain::write_match_save(out2, *restored, id);
                    if (out1.str() != out2.str()) return 1;
                }
                std::cout << final_phase << ' '
                          << act << ' '
                          << nxt_per << ' '
                          << nxt_clk << ' '
                          << kick_s << ' '
                          << res_rt << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_ai_movement_stats_batch(const captain::ShotContent& content) {
    if (!content.movement || !content.experience || !content.classic_progression || !content.world_step) return 2;
    auto selected = std::make_unique<captain::ShotContent>();
    auto field = std::make_unique<captain::FieldPhaseState>();
    auto rec_in = std::make_unique<captain::BallRecoveryInput>();
    auto xp = std::make_unique<captain::ExperienceState>();
    auto roster = std::make_unique<captain::ClassicOriginalLevelPlayers>();
    auto stats = std::make_unique<captain::ClassicMatchStats>();
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "targetvec") {
                std::array<std::uint32_t, 15> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] >= 34u || v[1] > 255u || v[2] > 255u || v[3] > 255u || v[4] > 255u ||
                    v[5] > 255u || v[6] > 255u || v[7] > 255u || v[8] > 255u || v[9] > 255u ||
                    v[10] > 255u || v[11] > 255u || v[12] > 255u || v[13] > 255u || v[14] > 255u) {
                    return 1;
                }
                captain::select_classic_fixture_content_into(content, static_cast<std::uint8_t>(v[0]), *selected);
                if (!selected->movement) return 2;
                const auto pid = static_cast<std::uint8_t>(v[1]);
                const captain::FieldPlayerRecord rec{
                    pid, static_cast<std::uint8_t>(v[12]),
                    static_cast<std::uint8_t>(v[13]), static_cast<std::uint8_t>(v[14]), 1u};
                const auto prof = captain::load_movement_profile(
                    rec, static_cast<std::uint8_t>(v[2]), selected->field_players, selected->movement->profiles);
                captain::FieldTargetInput tin{};
                tin.player = {
                    static_cast<std::uint16_t>(v[3] << 8u),
                    static_cast<std::uint16_t>(v[4] << 8u), 0u, 0u};
                tin.player_id = pid;
                tin.possession_side = static_cast<std::uint8_t>(v[2]);
                tin.ball_x = static_cast<std::uint8_t>(v[5]);
                tin.ball_y = static_cast<std::uint8_t>(v[6]);
                tin.random_first = static_cast<std::uint8_t>(v[7]);
                tin.decision_threshold = prof.decision_threshold;
                tin.teams[0] = {static_cast<std::uint8_t>(v[8]), static_cast<std::uint8_t>(v[9])};
                tin.teams[1] = {static_cast<std::uint8_t>(v[10]), static_cast<std::uint8_t>(v[11])};
                const auto tout = captain::select_field_target(tin, selected->movement->targets);
                std::cout << static_cast<unsigned>(tout.target_cell) << ' '
                          << static_cast<unsigned>(tout.random_first) << ' '
                          << static_cast<unsigned>(tout.ball_region) << ' '
                          << static_cast<unsigned>(tout.template_region) << ' '
                          << (tout.used_override ? 1u : 0u) << ' '
                          << static_cast<unsigned>(prof.decision_threshold) << ' '
                          << static_cast<unsigned>(prof.speed) << '\n';
            } else if (cmd == "fieldround") {
                std::array<std::uint32_t, 11> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] >= 34u || v[1] > 255u || v[2] > 255u || v[3] > 255u || v[4] > 255u ||
                    v[5] > 255u || v[6] > 255u || v[7] > 3u || v[8] > 2u || v[9] > 3u || v[10] > 2u) {
                    return 1;
                }
                captain::select_classic_fixture_content_into(content, static_cast<std::uint8_t>(v[0]), *selected);
                if (!selected->movement) return 2;
                *field = captain::FieldPhaseState{};
                field->side = static_cast<std::uint8_t>(v[1]);
                field->ball_owner = static_cast<std::uint8_t>(v[2]);
                field->ball_x = static_cast<std::uint8_t>(v[3]);
                field->ball_y = static_cast<std::uint8_t>(v[4]);
                field->ball_cell = captain::field_cell_at(field->ball_x, field->ball_y);
                field->random_first = static_cast<std::uint8_t>(v[5]);
                field->elapsed = static_cast<std::uint8_t>(v[6]);
                field->teams[0] = {static_cast<std::uint8_t>(v[7]), static_cast<std::uint8_t>(v[8])};
                field->teams[1] = {static_cast<std::uint8_t>(v[9]), static_cast<std::uint8_t>(v[10])};
                const auto& rec = selected->field_players.team_types;
                for (std::size_t s = 0; s < 11u; ++s) {
                    field->roster[s] = {static_cast<std::uint8_t>(s + 1u), 1u, 300u};
                }
                field->roster[11] = {rec.size() > 2u ? rec[2] : std::uint8_t{1u}, 1u, 300u};
                const std::uint8_t away_default = rec.size() > 3u ? rec[3] : std::uint8_t{2u};
                for (std::size_t s = 12u; s < 22u; ++s) {
                    field->roster[s] = {away_default, 1u, 300u};
                }
                for (std::size_t k = 9u; k + 1u < rec.size(); k += 2u) {
                    if (rec[k] >= 11u && rec[k] < 22u) {
                        field->roster[rec[k]].type = rec[k + 1u];
                    }
                }
                for (std::size_t idx = 0; idx < 20u; ++idx) {
                    const auto px = static_cast<std::uint8_t>(64u + (idx % 5u) * 28u);
                    const auto py = static_cast<std::uint8_t>(92u + (idx / 5u) * 22u);
                    field->motion[idx] = {
                        static_cast<std::uint16_t>(unsigned(px) << 8u),
                        static_cast<std::uint16_t>(unsigned(py) << 8u), 0u, 0u};
                }
                auto adv = std::make_unique<captain::FieldPhaseResult>(
                    captain::advance_field_phase(*field, selected->field_players, *selected->movement));
                const auto& m1 = adv->state.motion[captain::field_motion_index(1u)];
                const auto& m5 = adv->state.motion[captain::field_motion_index(5u)];
                const auto& m12 = adv->state.motion[captain::field_motion_index(12u)];
                const auto& m16 = adv->state.motion[captain::field_motion_index(16u)];
                std::cout << static_cast<unsigned>(adv->state.movement_region) << ' '
                          << static_cast<unsigned>(adv->state.random_first) << ' '
                          << static_cast<unsigned>(adv->state.elapsed) << ' '
                          << adv->players.size() << ' '
                          << static_cast<unsigned>(m1.target_cell) << ' ' << m1.x << ' ' << m1.y << ' '
                          << static_cast<unsigned>(m5.target_cell) << ' ' << m5.x << ' ' << m5.y << ' '
                          << static_cast<unsigned>(m12.target_cell) << ' ' << m12.x << ' ' << m12.y << ' '
                          << static_cast<unsigned>(m16.target_cell) << ' ' << m16.x << ' ' << m16.y << '\n';
            } else if (cmd == "loosepriority") {
                std::array<std::uint32_t, 14> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                *rec_in = captain::BallRecoveryInput{};
                rec_in->ball_x = static_cast<std::uint8_t>(v[0]);
                rec_in->ball_y = static_cast<std::uint8_t>(v[1]);
                rec_in->ball_owner = static_cast<std::uint8_t>(v[2]);
                rec_in->opposing_player = static_cast<std::uint8_t>(v[3]);
                rec_in->random_e2 = static_cast<std::uint8_t>(v[4]);
                rec_in->random_e3 = static_cast<std::uint8_t>(v[5]);
                for (auto& pl : rec_in->players) {
                    pl = {0u, 0u, true};
                }
                rec_in->players[10] = {static_cast<std::uint8_t>(v[6]), static_cast<std::uint8_t>(v[7]), v[8] != 0u};
                rec_in->players[0] = {static_cast<std::uint8_t>(v[9]), static_cast<std::uint8_t>(v[10]), v[11] != 0u};
                rec_in->players[1] = {205u, 170u, false};
                rec_in->players[11] = {205u, 170u, false};
                if (v[12] != 255u) {
                    rec_in->selected_defenders.push_back({static_cast<std::uint8_t>(v[12]), static_cast<std::uint8_t>(v[13])});
                }
                const auto res = captain::recover_ball(*rec_in);
                std::cout << static_cast<unsigned>(res.ball_x) << ' '
                          << static_cast<unsigned>(res.ball_y) << ' '
                          << static_cast<unsigned>(res.ball_owner) << ' '
                          << static_cast<unsigned>(res.possession_side) << ' '
                          << static_cast<unsigned>(res.attack_subtype) << ' '
                          << (res.direct_defender_capture ? 1u : 0u) << '\n';
            } else if (cmd == "levelstats") {
                std::array<std::uint32_t, 10> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] >= 34u || v[1] >= 3u || v[2] > 255u || v[3] > 255u || v[4] > 255u ||
                    v[5] > 255u || v[6] > 65535u || v[7] >= 5u || v[8] >= 3u || v[9] > 255u) {
                    return 1;
                }
                captain::select_classic_fixture_content_into(content, static_cast<std::uint8_t>(v[0]), *selected);
                const auto assign = captain::assign_classic_level(
                    static_cast<std::uint8_t>(v[5]), static_cast<std::uint16_t>(v[6]),
                    content.classic_progression->levels);
                const captain::FieldPlayerRecord rec{
                    12u, static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[3]),
                    static_cast<std::uint8_t>(v[4]), assign.level};
                const auto prof = captain::resolve_field_player_profile(rec, selected->field_players);
                const auto prep = captain::prepare_profiled_field_defender(
                    rec, selected->field_players, static_cast<std::uint8_t>(v[7]),
                    static_cast<std::uint8_t>(v[8]), static_cast<std::uint8_t>(v[9]), selected->defense);

                *xp = captain::ExperienceState{};
                xp->campaign = static_cast<std::uint8_t>(v[1]);
                xp->opponent_stage = static_cast<std::uint8_t>(v[0]);
                xp->totals.fill(static_cast<std::uint16_t>(v[6]));
                for (std::size_t i = 0; i < roster->size(); ++i) {
                    (*roster)[i] = {static_cast<std::uint8_t>(i + 1u), 0u};
                }
                const auto rprog = captain::apply_classic_original_roster_levels(
                    *roster, *xp, *content.experience, content.classic_progression->levels,
                    static_cast<std::uint16_t>(v[6]));
                std::cout << static_cast<unsigned>(assign.level) << ' '
                          << (assign.changed ? 1u : 0u) << ' '
                          << static_cast<unsigned>(prof.effective_type) << ' '
                          << static_cast<unsigned>(prof.profile_id) << ' '
                          << static_cast<unsigned>(prep.skill_index) << ' '
                          << static_cast<unsigned>(prep.base_strength) << ' '
                          << prep.stamina_cost << ' '
                          << rprog.changed_types.size() << '\n';
            } else if (cmd == "obsstats") {
                *stats = captain::ClassicMatchStats{};
                auto make_rt = [](std::uint64_t seq, captain::FieldSessionPhase phase,
                                  std::uint8_t side, std::uint8_t owner, std::uint16_t clk,
                                  std::uint8_t lg = 0u, std::uint8_t rg = 0u, std::uint8_t p27 = 0u) {
                    auto rt = std::make_unique<captain::MatchRuntimeState>();
                    rt->last_sequence = seq;
                    rt->session.phase = phase;
                    rt->session.current.field.side = side;
                    rt->session.current.field.ball_owner = owner;
                    rt->session.current.field.roster[9].type = 1u;
                    rt->session.current.field.roster[10].type = 2u;
                    rt->session.current.field.roster[11].type = 40u;
                    rt->session.current.field.roster[14].type = 22u;
                    rt->session.current.clock.remaining = clk;
                    rt->session.score = captain::MatchScoreContext{lg, rg, p27};
                    rt->session.action = captain::ActionContext{};
                    rt->session.recovery = captain::RecoveryContext{};
                    rt->session.control = captain::ControlContext{};
                    rt->session.scheduling = captain::SchedulingContext{};
                    rt->session.lifecycle = captain::ClassicMatchLifecycleContext{};
                    rt->session.lifecycle->stage = captain::ClassicMatchLifecycleStage::timed_match;
                    rt->session.lifecycle->period27 = p27;
                    return rt;
                };
                {
                    auto b = make_rt(5u, captain::FieldSessionPhase::player_control, 0u, 9u, 180u);
                    auto a = make_rt(5u, captain::FieldSessionPhase::keeper_decided, 0u, 9u, 175u, 1u, 0u);
                    captain::observe_classic_match_stats_step(*b, *a, *stats);
                    auto pkb = make_rt(6u, captain::FieldSessionPhase::penalty_shootout_pending, 0u, 9u, 0u, 1u, 1u, 4u);
                    pkb->session.lifecycle->stage = captain::ClassicMatchLifecycleStage::penalties;
                    pkb->session.original_penalty = captain::ClassicOriginalPenaltyContext{};
                    auto pka = std::make_unique<captain::MatchRuntimeState>(*pkb);
                    pka->last_sequence = 7u;
                    pka->session.score = captain::MatchScoreContext{5u, 4u, 4u};
                    captain::observe_classic_match_stats_step(*pkb, *pka, *stats);
                }
                {
                    auto b1 = make_rt(10u, captain::FieldSessionPhase::control_clock_pending, 0u, 9u, 180u);
                    auto a1 = make_rt(11u, captain::FieldSessionPhase::field_round_pending, 0u, 9u, 177u);
                    captain::observe_classic_match_stats_step(*b1, *a1, *stats);
                    auto b2 = make_rt(12u, captain::FieldSessionPhase::control_clock_pending, 11u, 20u, 0u, 0u, 0u, 2u);
                    b2->session.current.clock.extra_time = 10u;
                    auto a2 = make_rt(13u, captain::FieldSessionPhase::field_round_pending, 11u, 20u, 0u, 0u, 0u, 2u);
                    a2->session.current.clock.extra_time = 8u;
                    captain::observe_classic_match_stats_step(*b2, *a2, *stats);
                }
                {
                    auto sb = make_rt(14u, captain::FieldSessionPhase::keeper_decided, 0u, 9u, 170u);
                    auto sa = make_rt(15u, captain::FieldSessionPhase::keeper_possession, 11u, 11u, 170u);
                    captain::observe_classic_match_stats_step(*sb, *sa, *stats);
                    auto mb = make_rt(16u, captain::FieldSessionPhase::keeper_decided, 0u, 10u, 168u);
                    auto ma = make_rt(17u, captain::FieldSessionPhase::ball_recovery, 11u, 14u, 168u);
                    captain::observe_classic_match_stats_step(*mb, *ma, *stats);
                    auto gb = make_rt(18u, captain::FieldSessionPhase::keeper_decided, 0u, 9u, 160u, 0u, 0u, 0u);
                    auto ga = make_rt(19u, captain::FieldSessionPhase::goal_kickoff_pending, 0u, 9u, 160u, 1u, 0u, 0u);
                    captain::observe_classic_match_stats_step(*gb, *ga, *stats);
                    auto pb = make_rt(20u, captain::FieldSessionPhase::ordinary_pass_flight_arrival, 0u, 9u, 155u, 1u, 0u, 0u);
                    auto pa = make_rt(21u, captain::FieldSessionPhase::ordinary_pass_received, 0u, 10u, 155u, 1u, 0u, 0u);
                    captain::observe_classic_match_stats_step(*pb, *pa, *stats);
                    auto ib = make_rt(22u, captain::FieldSessionPhase::player_control, 0u, 9u, 150u, 1u, 0u, 0u);
                    ib->pass_stage = captain::MatchPassStage::flight_cell;
                    auto ia = make_rt(23u, captain::FieldSessionPhase::ball_recovery, 0u, 9u, 150u, 1u, 0u, 0u);
                    ia->pass_stage = captain::MatchPassStage::none;
                    ia->session.recovery->opposing_player = 14u;
                    captain::observe_classic_match_stats_step(*ib, *ia, *stats);
                    auto spb = make_rt(24u, captain::FieldSessionPhase::player_control, 0u, 9u, 148u, 1u, 0u, 0u);
                    auto spa = make_rt(25u, captain::FieldSessionPhase::field_attack_prepared, 0u, 9u, 148u, 1u, 0u, 0u);
                    spa->session.recovery->attack_subtype = 3u;
                    captain::observe_classic_match_stats_step(*spb, *spa, *stats);
                }
                captain::verify_classic_stats_against_score(*stats, {1u, 0u, 0u});
                const auto p0 = static_cast<unsigned>(captain::classic_possession_percent(*stats, 0u));
                const auto p1 = static_cast<unsigned>(captain::classic_possession_percent(*stats, 11u));
                captain::ClassicMatchStats near_max{};
                near_max.teams[0].shots = 65535u;
                near_max.teams[0].shots_on_target = 65534u;
                const auto saturated = captain::record_classic_stat_event(
                    near_max, {captain::ClassicStatEventKind::shot_on_target, 0u, 9u, 1u,
                               captain::ClassicMatchPeriod::first_half, 100u});
                unsigned rej = 0u;
                auto check_reject = [&](auto&& fn) {
                    try {
                        fn();
                    } catch (const std::invalid_argument&) {
                        ++rej;
                    }
                };
                check_reject([&] { (void)captain::record_classic_stat_event(*stats, {captain::ClassicStatEventKind::shot, 1u, 9u, 1u, captain::ClassicMatchPeriod::first_half, 10u}); });
                check_reject([&] { (void)captain::record_classic_stat_event(*stats, {captain::ClassicStatEventKind::shot, 0u, 15u, 1u, captain::ClassicMatchPeriod::first_half, 10u}); });
                check_reject([&] { (void)captain::record_classic_stat_event(*stats, {captain::ClassicStatEventKind::shot, 11u, 5u, 1u, captain::ClassicMatchPeriod::first_half, 10u}); });
                check_reject([&] { (void)captain::record_classic_stat_event(*stats, {captain::ClassicStatEventKind::shot, 11u, 22u, 1u, captain::ClassicMatchPeriod::first_half, 10u}); });
                check_reject([&] { (void)captain::record_classic_stat_event(*stats, {captain::ClassicStatEventKind::keeper_save, 0u, 4u, 4u, captain::ClassicMatchPeriod::first_half, 10u}); });
                check_reject([&] { (void)captain::record_classic_stat_event(*stats, {captain::ClassicStatEventKind::keeper_save, 11u, 15u, 4u, captain::ClassicMatchPeriod::first_half, 10u}); });
                check_reject([&] { (void)captain::record_classic_stat_event(*stats, {captain::ClassicStatEventKind::shot, 0u, 9u, 1u, static_cast<captain::ClassicMatchPeriod>(4u), 10u}); });
                check_reject([&] { captain::verify_classic_stats_against_score(*stats, {2u, 0u, 0u}); });
                const bool intact = near_max.teams[0].shots_on_target == 65534u &&
                                    stats->goals.size() == 1u && stats->teams[0].goals == 1u;
                std::cout << (intact ? 1u : 0u) << ' ' << p0 << ' ' << p1 << ' '
                          << stats->teams[0].goals << ' ' << stats->teams[0].shots << ' '
                          << stats->teams[0].shots_on_target << ' ' << stats->teams[1].keeper_saves << ' '
                          << stats->teams[0].passes_attempted << ' ' << stats->teams[0].passes_completed << ' '
                          << stats->teams[1].interceptions << ' ' << stats->teams[0].special_moves << ' '
                          << saturated.teams[0].shots << ' ' << saturated.teams[0].shots_on_target << ' '
                          << rej << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_keeper_combo_batch(const captain::ShotContent& content) {
    if (!content.approach || !content.special_moves) return 2;
    auto selected = std::make_unique<captain::ShotContent>();
    auto pk_in = std::make_unique<captain::PreparedKeeperInput>();
    auto snap = std::make_unique<captain::KeeperRecoverySnapshot>();
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "keeperstage") {
                std::array<std::uint32_t, 14> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] >= 34u || v[1] > 255u || v[2] > 255u || v[3] > 255u ||
                    v[4] > 65535u || v[5] > 255u || v[6] > 255u || v[7] > 255u ||
                    v[8] > 65535u || v[9] > 255u || v[10] > 255u || v[11] > 255u ||
                    v[12] > 255u || v[13] > 255u) {
                    return 1;
                }
                captain::select_classic_fixture_content_into(content, static_cast<std::uint8_t>(v[0]), *selected);
                *pk_in = captain::PreparedKeeperInput{};
                pk_in->player = {
                    static_cast<std::uint8_t>(v[2]),
                    static_cast<std::uint8_t>(v[3]),
                    static_cast<std::uint8_t>(v[4] & 255u),
                    static_cast<std::uint8_t>(v[4] >> 8u),
                    static_cast<std::uint8_t>(v[5])};
                pk_in->side = static_cast<std::uint8_t>(v[1]);
                pk_in->defense_action = static_cast<std::uint8_t>(v[6]);
                pk_in->defense_subtype = static_cast<std::uint8_t>(v[7]);
                pk_in->attack_action = 0u;
                pk_in->attack_subtype = 0u;
                pk_in->incoming_energy_carry = false;
                pk_in->comparison = captain::GoalkeeperInput{
                    static_cast<std::uint16_t>(v[8]),
                    {0u, static_cast<std::uint8_t>(v[12]), static_cast<std::uint8_t>(v[13]),
                     selected->keeper_range, selected->keeper_offset,
                     false, false, 3u, static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[7])},
                    0u, static_cast<std::uint8_t>(v[9]), static_cast<std::uint8_t>(v[10]),
                    static_cast<std::uint8_t>(v[11]), selected->keeper_thresholds};
                const auto prep = captain::prepare_goalkeeper(*pk_in, selected->goalkeepers, selected->keeper);
                std::cout << static_cast<unsigned>(prep.profile.effective_type) << ' '
                          << static_cast<unsigned>(prep.profile.profile_id) << ' '
                          << static_cast<unsigned>(prep.preparation.base_strength) << ' '
                          << (prep.energy.weakened ? 1u : 0u) << ' '
                          << static_cast<unsigned>(prep.comparison.ratio) << ' '
                          << static_cast<unsigned>(prep.comparison.state_adjustment) << ' '
                          << static_cast<unsigned>(prep.comparison.score) << ' '
                          << static_cast<unsigned>(prep.comparison.result_code) << ' '
                          << static_cast<unsigned>(prep.comparison.subtype) << ' '
                          << (prep.comparison.special ? 1u : 0u) << '\n';
            } else if (cmd == "keeperdirect") {
                std::array<std::uint32_t, 13> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] >= 34u || v[1] > 255u || v[2] > 255u || v[3] > 255u ||
                    v[4] > 65535u || v[5] > 255u || v[6] > 255u || v[7] > 255u ||
                    v[8] > 65535u || v[9] > 255u || v[10] > 255u || v[11] > 255u || v[12] > 255u) {
                    return 1;
                }
                captain::select_classic_fixture_content_into(content, static_cast<std::uint8_t>(v[0]), *selected);
                if (!selected->direct_keeper_challenge) return 2;
                const captain::FieldPlayerRecord rec{
                    static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[3]),
                    static_cast<std::uint8_t>(v[4] & 255u), static_cast<std::uint8_t>(v[4] >> 8u),
                    static_cast<std::uint8_t>(v[5])};
                const auto prep = captain::prepare_direct_keeper_action(
                    rec, static_cast<std::uint8_t>(v[6]), static_cast<std::uint8_t>(v[7]),
                    selected->goalkeepers, selected->direct_keeper_challenge->moves,
                    selected->keeper.strength_curve);
                const auto& row = selected->direct_keeper_challenge->shot_comparisons.at(v[6] - 5u);
                captain::GoalkeeperInput gi{
                    static_cast<std::uint16_t>(v[8]),
                    {prep.base_strength, static_cast<std::uint8_t>(v[11]), static_cast<std::uint8_t>(v[12]),
                     row.range, row.offset,
                     false, row.eligible, 4u, static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[7])},
                    0u,
                    static_cast<std::uint8_t>(v[9]), 0u, static_cast<std::uint8_t>(v[10]),
                    row.thresholds};
                const auto cmp = captain::calculate_direct_keeper_challenge(gi);
                std::cout << static_cast<unsigned>(prep.base_strength) << ' '
                          << prep.stamina_cost << ' '
                          << static_cast<unsigned>(cmp.ratio) << ' '
                          << static_cast<unsigned>(cmp.state_adjustment) << ' '
                          << static_cast<unsigned>(cmp.score) << ' '
                          << static_cast<unsigned>(cmp.result_code) << '\n';
            } else if (cmd == "keeperstun") {
                std::array<std::uint32_t, 10> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[9] == 0u || v[9] > 16u) return 1;
                *snap = captain::KeeperRecoverySnapshot{};
                snap->keepers[0] = {0u, static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[0])};
                snap->keepers[1] = {0u, static_cast<std::uint8_t>(v[5]), static_cast<std::uint8_t>(v[4]), static_cast<std::uint8_t>(v[3])};
                snap->shared_flags = static_cast<std::uint8_t>(v[6]);
                snap->shared_timer = static_cast<std::uint8_t>(v[7]);
                const auto el = static_cast<std::uint8_t>(v[8]);
                for (std::uint32_t i = 0; i < v[9]; ++i) {
                    *snap = captain::advance_keeper_recovery(*snap, el);
                }
                std::cout << static_cast<unsigned>(snap->keepers[0].stun) << ' '
                          << static_cast<unsigned>(snap->keepers[0].penalty) << ' '
                          << static_cast<unsigned>(snap->keepers[0].penalty_duration) << ' '
                          << static_cast<unsigned>(snap->keepers[1].stun) << ' '
                          << static_cast<unsigned>(snap->keepers[1].penalty) << ' '
                          << static_cast<unsigned>(snap->keepers[1].penalty_duration) << ' '
                          << static_cast<unsigned>(snap->shared_flags) << ' '
                          << static_cast<unsigned>(snap->shared_timer) << '\n';
            } else if (cmd == "shotdecay") {
                std::array<std::uint32_t, 10> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] > 255u || v[1] > 255u || v[2] > 255u || v[3] > 255u || v[4] > 255u ||
                    v[5] > 65535u || v[6] > 255u || v[7] > 255u || v[9] > 255u) {
                    return 1;
                }
                const auto app = captain::calculate_shot_approach(
                    {static_cast<std::uint8_t>(v[0]), static_cast<std::uint8_t>(v[1]),
                     static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[3]),
                     static_cast<std::uint8_t>(v[4])},
                    *content.approach);
                const auto pwr = captain::calculate_action_power({
                    static_cast<std::uint16_t>(v[5]), static_cast<std::uint8_t>(v[6]),
                    static_cast<std::uint8_t>(v[7]), v[8] != 0u,
                    static_cast<std::uint8_t>(v[3]), false});
                const auto dec = captain::reduce_action_strength(pwr.power, static_cast<std::uint8_t>(v[9]));
                std::cout << static_cast<unsigned>(app.distance_adjustment) << ' '
                          << static_cast<unsigned>(app.destination_cell) << ' '
                          << static_cast<unsigned>(app.target_x) << ' '
                          << static_cast<unsigned>(app.target_y) << ' '
                          << static_cast<unsigned>(app.random_first) << ' '
                          << (app.loose_ball ? 1u : 0u) << ' '
                          << pwr.power << ' '
                          << dec << ' '
                          << static_cast<unsigned>(pwr.subtype) << '\n';
            } else if (cmd == "combomenu") {
                std::array<std::uint32_t, 22> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] > 255u || v[1] > 2u || v[2] > 10u || v[3] > 255u || v[4] > 255u ||
                    v[5] > 255u || v[6] > 255u || v[7] > 255u || v[8] > 255u || v[9] > 255u ||
                    v[10] > 65535u || v[11] > 255u) {
                    return 1;
                }
                captain::SpecialMoveSelectionInput sel{};
                sel.name_space = static_cast<captain::SpecialMoveNamespace>(v[1]);
                sel.action = static_cast<std::uint8_t>(v[2]);
                sel.raw_type = static_cast<std::uint8_t>(v[3]);
                sel.ball_variant = static_cast<std::uint8_t>(v[4]);
                sel.mode446 = static_cast<std::uint8_t>(v[5]);
                sel.route621 = static_cast<std::uint8_t>(v[6]);
                sel.story2b = static_cast<std::uint8_t>(v[7]);
                sel.flags448 = static_cast<std::uint8_t>(v[8]);
                sel.flags449 = static_cast<std::uint8_t>(v[9]);
                for (std::size_t i = 0; i < 10u; ++i) {
                    sel.home_types[i] = static_cast<std::uint8_t>(v[12u + i]);
                }
                const auto opts = captain::select_special_move_options(sel, *content.special_moves);
                if (sel.name_space == captain::SpecialMoveNamespace::keeper) {
                    std::cout << opts.size() << ' ' << (opts.empty() ? 0u : unsigned(opts[0])) << " 0 0 0 0 0\n";
                    continue;
                }
                auto st = opts.empty()
                    ? captain::begin_ordinary_move_inspection(static_cast<std::uint8_t>(v[0]), sel.action)
                    : captain::begin_special_move_menu(static_cast<std::uint8_t>(v[0]), sel, *content.special_moves);
                const auto press = static_cast<std::uint8_t>(v[11]);
                if (st.uses_chooser && press != 0u) {
                    if (press & 4u) {
                        st = captain::poll_special_move_menu(st, 4u);
                    }
                    if ((press & 192u) && st.stage == captain::SpecialMoveMenuStage::choosing) {
                        st = captain::poll_special_move_menu(st, static_cast<std::uint8_t>(press & 192u));
                    }
                }
                if (st.stage == captain::SpecialMoveMenuStage::raw_returned) {
                    const auto& rows = (sel.name_space == captain::SpecialMoveNamespace::field_attack)
                        ? content.attack.moves.at(sel.action)
                        : content.defense.moves.at(sel.action);
                    st = captain::inspect_special_move_menu(st, static_cast<std::uint16_t>(v[10]), rows);
                    if (st.stage == captain::SpecialMoveMenuStage::inspected &&
                        sel.name_space == captain::SpecialMoveNamespace::field_attack &&
                        sel.action == 0u) {
                        st = captain::normalize_special_move_attack(st, sel.ball_variant);
                    }
                }
                const unsigned raw_res = st.chooser.result ? unsigned(*st.chooser.result) : 255u;
                const unsigned sel_sub = st.selected_raw_subtype ? unsigned(*st.selected_raw_subtype) : 255u;
                const unsigned cost = st.inspection ? unsigned(st.inspection->raw_cost) : 0u;
                const unsigned aff = st.inspection ? (st.inspection->affordable ? 1u : 0u) : 0u;
                const unsigned norm_sub = st.normalized_subtype ? unsigned(*st.normalized_subtype) : 255u;
                std::cout << opts.size() << ' '
                          << static_cast<unsigned>(st.stage) << ' '
                          << raw_res << ' ' << sel_sub << ' ' << cost << ' ' << aff << ' ' << norm_sub << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_aerial_wall_captain_batch(const captain::ShotContent& content) {
    if (!content.boundary_foul_regions || !content.boundary_foul_wall ||
        !content.goal_area_keeper_cells || !content.world_step) {
        return 2;
    }
    auto selected = std::make_unique<captain::ShotContent>();
    auto pk_in = std::make_unique<captain::PreparedKeeperInput>();
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "aerialshot") {
                std::array<std::uint32_t, 16> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] > 255u || v[1] > 255u || v[2] > 65535u || v[3] > 255u ||
                    v[4] > 255u || v[5] > 255u || v[6] > 65535u || v[7] > 255u ||
                    v[8] > 255u || v[9] > 255u || v[10] > 255u || v[11] > 255u ||
                    v[12] > 255u || v[13] > 255u || v[14] > 255u || v[15] > 255u) {
                    return 1;
                }
                const auto side = static_cast<std::uint8_t>(v[8]);
                const auto atk_act = static_cast<std::uint8_t>(v[9]);
                const auto atk_sub = static_cast<std::uint8_t>(v[10]);
                const auto bvar = static_cast<std::uint8_t>(v[11]);
                const auto def_id = static_cast<std::uint8_t>(v[4]);
                const auto def_act = static_cast<std::uint8_t>(v[12]);
                const auto def_sub = static_cast<std::uint8_t>(v[13]);
                const auto r1 = static_cast<std::uint8_t>(v[14]);
                const auto r2 = static_cast<std::uint8_t>(v[15]);
                const captain::FieldPlayerRecord actor{
                    static_cast<std::uint8_t>(v[0]), static_cast<std::uint8_t>(v[1]),
                    static_cast<std::uint8_t>(v[2] & 255u), static_cast<std::uint8_t>(v[2] >> 8u),
                    static_cast<std::uint8_t>(v[3])};
                const captain::FieldPlayerRecord def{
                    def_id, static_cast<std::uint8_t>(v[5]),
                    static_cast<std::uint8_t>(v[6] & 255u), static_cast<std::uint8_t>(v[6] >> 8u),
                    static_cast<std::uint8_t>(v[7])};
                const auto atk = captain::prepare_attacking_action(
                    {actor, atk_act, bvar, atk_sub, side, 1u, r1, r2, false},
                    content.field_players, content.attack);
                const auto dfp = captain::prepare_profiled_field_defender(
                    def, content.field_players, def_act, bvar, def_sub, content.defense);
                const auto def_en = captain::calculate_energy({
                    static_cast<std::uint16_t>(v[6]), dfp.stamina_cost, static_cast<std::uint8_t>(v[5]),
                    static_cast<std::uint8_t>(side ^ 11u), def_act, def_sub, true, false});
                const auto cmp = captain::calculate_defender_contact(
                    captain::configure_field_comparison(
                        {atk.action_power.power, dfp.base_strength, r1, r2, 0u, 0u,
                         def_en.weakened, false, 0u, def_id, def_sub, {}},
                        atk_act, def_act, def_id, content.field_comparison));
                std::cout << static_cast<unsigned>(atk.preparation.base_strength) << ' '
                          << atk.action_power.power << ' '
                          << atk.preparation.stamina_cost << ' '
                          << atk.energy.stamina << ' '
                          << (atk.energy.weakened ? 1u : 0u) << ' '
                          << static_cast<unsigned>(atk.action_power.subtype) << ' '
                          << static_cast<unsigned>(dfp.base_strength) << ' '
                          << dfp.stamina_cost << ' '
                          << static_cast<unsigned>(cmp.result_code) << ' '
                          << static_cast<unsigned>(cmp.loss) << ' '
                          << cmp.incoming_power << '\n';
            } else if (cmd == "goalareakeeper") {
                std::array<std::uint32_t, 6> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] > 255u || v[1] > 255u || v[2] > 255u || v[3] > 255u ||
                    v[4] > 255u || v[5] > 255u) {
                    return 1;
                }
                const bool sel = captain::select_goal_area_keeper(
                    {static_cast<std::uint8_t>(v[0]), static_cast<std::uint8_t>(v[1]),
                     static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[3]),
                     static_cast<std::uint8_t>(v[4]), v[5] != 0u},
                    *content.goal_area_keeper_cells);
                std::cout << (sel ? 1u : 0u) << '\n';
            } else if (cmd == "foulregion") {
                std::array<std::uint32_t, 3> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] > 255u || v[1] > 255u || v[2] > 255u) return 1;
                const auto region = captain::select_boundary_foul_formation(
                    static_cast<std::uint8_t>(v[0]), static_cast<std::uint8_t>(v[1]),
                    static_cast<std::uint8_t>(v[2]), *content.boundary_foul_regions);
                std::cout << (region ? static_cast<unsigned>(*region) : 255u) << '\n';
            } else if (cmd == "loosefallback") {
                std::array<std::uint32_t, 4> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] > 255u || v[1] > 255u || v[2] > 255u || v[3] > 255u) return 1;
                const auto pos = captain::jitter_loose_ball(
                    static_cast<std::uint8_t>(v[0]), static_cast<std::uint8_t>(v[1]),
                    static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[3]));
                const unsigned rk = pos.inside_field ? 0u
                    : ((pos.x >= 48u && pos.x < 208u) ? 1u
                        : ((pos.x & 128u) ? 2u : 3u));
                std::cout << static_cast<unsigned>(pos.x) << ' '
                          << static_cast<unsigned>(pos.y) << ' '
                          << static_cast<unsigned>(pos.x_jitter_control) << ' '
                          << (pos.inside_field ? 1u : 0u) << ' '
                          << rk << '\n';
            } else if (cmd == "foulwall") {
                std::array<std::uint32_t, 12> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] > 255u || v[1] > 255u || v[2] > 255u || v[3] > 65535u || v[4] > 255u ||
                    v[5] > 255u || v[6] > 255u || v[7] > 65535u || v[8] > 255u ||
                    v[9] > 255u || v[10] > 255u || v[11] > 255u) {
                    return 1;
                }
                const auto side = static_cast<std::uint8_t>(v[0]);
                const auto first = static_cast<std::uint8_t>(v[9]);
                const auto second = static_cast<std::uint8_t>(v[10]);
                const auto style = static_cast<std::uint8_t>(v[11]);
                const auto sel_wall = captain::select_foul_wall_defender(side, first);
                const captain::FieldPlayerRecord actor{
                    static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2]),
                    static_cast<std::uint8_t>(v[3] & 255u), static_cast<std::uint8_t>(v[3] >> 8u),
                    static_cast<std::uint8_t>(v[4])};
                const captain::FieldPlayerRecord wall{
                    static_cast<std::uint8_t>(v[5]), static_cast<std::uint8_t>(v[6]),
                    static_cast<std::uint8_t>(v[7] & 255u), static_cast<std::uint8_t>(v[7] >> 8u),
                    static_cast<std::uint8_t>(v[8])};
                const auto prep = captain::prepare_foul_wall(
                    actor, wall, side, first, second,
                    content.field_players, content.attack, content.defense);
                const auto cmp = captain::compare_foul_wall(
                    {prep.attack.action_power.power, prep.defense.base_strength, side, first, second,
                     style, prep.attack.energy.weakened},
                    *content.boundary_foul_wall);
                const auto rem_pw = captain::reduce_action_strength(
                    prep.attack.action_power.power, cmp.loss);
                std::cout << static_cast<unsigned>(sel_wall) << ' '
                          << prep.attack.action_power.power << ' '
                          << cmp.defender_power << ' '
                          << prep.attack.energy.stamina << ' '
                          << (prep.attack.energy.weakened ? 1u : 0u) << ' '
                          << static_cast<unsigned>(cmp.result_code) << ' '
                          << static_cast<unsigned>(cmp.loss) << ' '
                          << rem_pw << '\n';
            } else if (cmd == "stagemorale") {
                std::array<std::uint32_t, 13> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] >= 34u || v[1] > 255u || v[2] > 255u || v[3] > 255u ||
                    v[4] > 1u || v[5] > 255u || v[6] > 255u || v[7] > 255u ||
                    v[8] > 255u || v[9] > 255u || v[10] > 255u ||
                    v[11] > 65535u || v[12] > 65535u) {
                    return 1;
                }
                captain::select_classic_fixture_content_into(content, static_cast<std::uint8_t>(v[0]), *selected);
                const auto slot_id = static_cast<std::uint8_t>(v[1]);
                captain::ClassicPlayerSpec spec{
                    static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[3]), std::nullopt};
                if (v[4] != 0u) spec.alternate_override = static_cast<std::uint8_t>(v[5]);
                const auto init_stam = captain::calculate_classic_initial_stamina(
                    slot_id, spec, selected->field_players, selected->goalkeepers, *selected->world_step);
                const auto cur_stam = v[11] == 65535u ? init_stam : static_cast<std::uint16_t>(v[11]);
                const auto side = static_cast<std::uint8_t>(v[6]);
                const auto act = static_cast<std::uint8_t>(v[7]);
                const auto sub = static_cast<std::uint8_t>(v[8]);
                const auto r1 = static_cast<std::uint8_t>(v[9]);
                const auto r2 = static_cast<std::uint8_t>(v[10]);
                const auto energy = captain::calculate_energy({
                    cur_stam, static_cast<std::uint16_t>(v[12]), spec.type,
                    side, act, sub, false, false});
                std::uint8_t base_str = 0u;
                const captain::FieldPlayerRecord rec{
                    slot_id, spec.type,
                    static_cast<std::uint8_t>(v[4] != 0u ? 0x80u : 0u),
                    static_cast<std::uint8_t>(v[4] != 0u ? v[5] : 0u),
                    spec.level};
                if (slot_id == 0u || slot_id == 11u) {
                    *pk_in = captain::PreparedKeeperInput{};
                    pk_in->player = rec;
                    pk_in->side = static_cast<std::uint8_t>(slot_id ^ 11u);
                    pk_in->defense_action = 0u;
                    pk_in->defense_subtype = 0u;
                    pk_in->comparison.roll.range = selected->keeper_range;
                    pk_in->comparison.roll.offset = selected->keeper_offset;
                    pk_in->comparison.thresholds = selected->keeper_thresholds;
                    base_str = captain::prepare_goalkeeper(*pk_in, selected->goalkeepers, selected->keeper).preparation.base_strength;
                } else {
                    base_str = captain::prepare_profiled_field_defender(
                        rec, selected->field_players, act, 0u, sub, selected->attack).base_strength;
                }
                const auto pwr = captain::calculate_action_power({
                    base_str, r1, r2, energy.weakened, sub, energy.carry});
                std::cout << init_stam << ' '
                          << energy.stamina << ' '
                          << energy.cost << ' '
                          << (energy.weakened ? 1u : 0u) << ' '
                          << (energy.carry ? 1u : 0u) << ' '
                          << static_cast<unsigned>(base_str) << ' '
                          << pwr.power << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_et_subs_restart_batch(const captain::ShotContent& content, const char* pack_path) {
    if (!content.world_step || !content.boundary_restart || !content.goal_kick_formation || !content.action_menu) {
        return 2;
    }
    const auto pack_id = captain::match_content_identity(
        pack_path, std::nullopt, std::nullopt);
    auto field = std::make_unique<captain::FieldPhaseState>();
    auto bench = std::make_unique<captain::ClassicBenchState>();
    auto session = std::make_unique<captain::PhaseSessionState>();
    auto runtime = std::make_unique<captain::MatchRuntimeState>();
    auto restored = std::make_unique<captain::MatchRuntimeState>();
    auto selected = std::make_unique<captain::ShotContent>();
    auto slots = std::make_unique<captain::agy::CampaignSaveSlots>();

    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "etrecovery") {
                std::array<std::uint32_t, 13> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] > 255u || v[3] > 99u || v[4] > 99u ||
                    v[7] > 65535u || v[8] > 255u || v[9] > 255u || v[10] > 255u ||
                    v[11] > 255u || v[12] > 255u) {
                    return 1;
                }
                if (v[2] > 3u) throw std::invalid_argument("Invalid classic period index");
                if (v[5] != 0u && v[5] != 11u) throw std::invalid_argument("Invalid opening kickoff side");
                if (v[8] == 250u) {
                    *session = captain::PhaseSessionState{};
                    session->phase = captain::FieldSessionPhase::control_ready;
                    (void)captain::transition_classic_period_session(
                        *session, captain::ClassicPeriodEvent::tick, {},
                        content.field_players, content.goalkeepers, &*content.world_step);
                    return 1;
                }
                const auto period = static_cast<captain::ClassicMatchPeriod>(v[2]);
                captain::ClassicOriginalPeriodContext orig{};
                orig.stage = static_cast<std::uint8_t>(v[0]);
                orig.opponent_team = static_cast<std::uint8_t>(v[1]);
                orig.opening_kickoff_side = static_cast<std::uint8_t>(v[5]);
                if (v[6] != 255u) orig.penalty_start_random = static_cast<std::uint8_t>(v[6]);
                const auto decision = captain::resolve_original_classic_period_end(
                    period, {static_cast<std::uint8_t>(v[3]), static_cast<std::uint8_t>(v[4])}, orig);

                unsigned slot5_stam = 0u, slot9_stam = 0u, motion_clr = 1u, keepers_clr = 1u, post_m44d = 0u;
                if (decision.action == captain::ClassicPeriodActionKind::start_next_period) {
                    *field = captain::FieldPhaseState{};
                    for (std::uint8_t s = 0u; s < 22u; ++s) {
                        const std::uint8_t ptype = (s == 9u) ? 32u : (s == 10u ? 1u : (s < 10u ? std::uint8_t(s + 2u) : std::uint8_t(5u)));
                        const std::uint16_t stam = (s >= 12u)
                            ? static_cast<std::uint16_t>((v[7] & 0xFF00u) | 0x0044u)
                            : static_cast<std::uint16_t>(v[7]);
                        field->roster[s] = {ptype, 5u, stam};
                    }
                    field->motion[0].status = static_cast<std::uint8_t>(v[8]);
                    field->motion[15].status = static_cast<std::uint8_t>(v[8]);
                    field->keepers[0] = {0u, 0u, static_cast<std::uint8_t>(v[10]), static_cast<std::uint8_t>(v[9])};
                    field->keepers[1] = {0u, 0u, static_cast<std::uint8_t>(v[10]), static_cast<std::uint8_t>(v[9])};
                    const auto next = captain::prepare_classic_next_period_field(
                        *field, decision, content.field_players, content.goalkeepers,
                        *content.world_step, orig, static_cast<std::uint8_t>(v[11]));
                    slot5_stam = next.roster[5].stamina;
                    slot9_stam = next.roster[9].stamina;
                    for (const auto& m : next.motion) {
                        if (m.status != 0u) { motion_clr = 0u; break; }
                    }
                    if (next.keepers[0].stun != 0u || next.keepers[0].penalty != 0u ||
                        next.keepers[1].stun != 0u || next.keepers[1].penalty != 0u) {
                        keepers_clr = 0u;
                    }
                    *bench = captain::ClassicBenchState{};
                    bench->campaign = 2u;
                    post_m44d = captain::apply_classic_post_match_misugi_fatigue(
                        next.roster, *bench, static_cast<std::uint8_t>(v[12]));
                }
                std::cout << static_cast<unsigned>(decision.action) << ' '
                          << (decision.next_period ? static_cast<unsigned>(*decision.next_period) : 255u) << ' '
                          << decision.next_clock_remaining << ' '
                          << (decision.action == captain::ClassicPeriodActionKind::start_next_period
                                  ? static_cast<unsigned>(decision.next_kickoff_side) : 255u) << ' '
                          << static_cast<unsigned>(decision.stamina_recovery_index) << ' '
                          << (decision.outcome ? static_cast<unsigned>(*decision.outcome) : 255u) << ' '
                          << (decision.result_route ? static_cast<unsigned>(*decision.result_route) : 255u) << ' '
                          << (decision.penalty_first_kicker_side ? static_cast<unsigned>(*decision.penalty_first_kicker_side) : 255u) << ' '
                          << slot5_stam << ' '
                          << slot9_stam << ' '
                          << motion_clr << ' '
                          << keepers_clr << ' '
                          << post_m44d << '\n';
            } else if (cmd == "subpersist") {
                std::array<std::uint32_t, 10> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] >= 34u) return 1;
                captain::select_classic_fixture_content_into(content, static_cast<std::uint8_t>(v[0]), *selected);
                captain::ClassicMatchFixtureSpec spec{};
                spec.campaign = static_cast<std::uint8_t>(v[1]);
                spec.opponent_stage = static_cast<std::uint8_t>(v[0]);
                spec.half_clock = (v[0] == 14u || v[0] == 18u || v[0] >= 26u) ? 210u : 180u;
                for (std::uint8_t i = 0u; i < 11u; ++i) {
                    spec.home_lineup[i] = {static_cast<std::uint8_t>(i == 10u ? 1u : (i + 2u)), 5u, std::nullopt};
                    spec.away_lineup[i] = {static_cast<std::uint8_t>(i == 0u ? 0u : 5u), 5u, std::nullopt};
                }
                *session = captain::create_classic_match_session(
                    spec, selected->field_players, selected->goalkeepers, *selected->world_step);
                for (std::uint8_t s = 1u; s <= 10u; ++s) {
                    session->current.field.motion[s - 1u].x = static_cast<std::uint16_t>((64u + s) << 8u);
                }
                *bench = captain::ClassicBenchState{};
                bench->campaign = static_cast<std::uint8_t>(v[1]);
                for (std::size_t j = 0u; j < 8u; ++j) {
                    bench->slots[j] = {static_cast<std::uint8_t>(j == 7u ? 32u : (24u + j)), 5u, 0u};
                }
                bench->slots[8] = {20u, 5u, 0u};
                bench->slots[9] = {21u, 5u, 0u};
                *bench = captain::initialize_classic_bench_stamina(
                    *bench, static_cast<std::uint8_t>(v[2]),
                    selected->field_players, selected->goalkeepers, *selected->world_step);
                if (v[9] == 2u) {
                    bench->slots[static_cast<std::size_t>(v[4])] = {0u, 0u, 0u};
                }
                const unsigned bench7_stam = bench->slots[captain::kClassicMisugiBenchIndex].stamina;
                const auto sub1 = captain::substitute_classic_bench_player(
                    session->current.field, *bench, static_cast<std::uint8_t>(v[3]), static_cast<std::size_t>(v[4]));
                *field = sub1.field;
                *bench = sub1.bench;
                if (v[9] == 3u) {
                    bench->substitutions_used = 3u;
                }
                *field = captain::swap_classic_active_outfield_slots(
                    *field, static_cast<std::uint8_t>(v[5]), static_cast<std::uint8_t>(v[6]), false);
                const auto swap_a_type = static_cast<unsigned>(field->roster[static_cast<std::size_t>(v[5])].type);
                const auto swap_b_type = static_cast<unsigned>(field->roster[static_cast<std::size_t>(v[6])].type);
                std::size_t use_b2 = static_cast<std::size_t>(v[8]);
                if (v[9] == 1u) {
                    use_b2 = static_cast<std::size_t>(v[4]); // Re-entry of subbed-out starter!
                }
                const auto sub2 = captain::substitute_classic_bench_player(
                    *field, *bench, static_cast<std::uint8_t>(v[7]), use_b2);
                *field = sub2.field;
                *bench = sub2.bench;
                unsigned coords_ok = 1u;
                for (std::uint8_t s = 1u; s <= 10u; ++s) {
                    if ((field->motion[s - 1u].x >> 8u) != unsigned(64u + s)) coords_ok = 0u;
                }
                *runtime = captain::MatchRuntimeState{};
                runtime->session = *session;
                runtime->session.current.field = *field;
                std::ostringstream out1(std::ios::binary);
                captain::write_match_save(out1, *runtime, pack_id);
                std::istringstream in1(out1.str(), std::ios::binary);
                *restored = captain::load_match_save(in1, pack_id);
                std::ostringstream out2(std::ios::binary);
                captain::write_match_save(out2, *restored, pack_id);
                const unsigned cmjmatch_ok = (out1.str() == out2.str() &&
                    restored->session.current.field.roster[static_cast<std::size_t>(v[7])].type == sub2.incoming_type &&
                    restored->session.current.field.roster[static_cast<std::size_t>(v[5])].type == swap_a_type) ? 1u : 0u;

                *slots = captain::agy::CampaignSaveSlots{};
                captain::agy::CampaignSaveRecord rec{};
                rec.campaign.current_stage = static_cast<std::uint8_t>(v[0]);
                rec.campaign.total_matches_played = static_cast<std::uint16_t>(v[0] + 1u);
                rec.label = "Stage " + std::to_string(v[0] + 1u);
                const std::size_t sidx = static_cast<std::size_t>(v[0] % 8u);
                if (slots->write_slot(sidx, rec) != captain::agy::SaveSlotsError::ok) return 1;
                const auto bin = slots->serialize_binary();
                captain::agy::CampaignSaveSlots slots_back;
                unsigned cmjslots_ok = 0u;
                if (captain::agy::CampaignSaveSlots::parse_binary(bin, slots_back) == captain::agy::SaveSlotsError::ok) {
                    captain::agy::CampaignSaveRecord rec_back{};
                    if (slots_back.read_slot(sidx, rec_back) == captain::agy::SaveSlotsError::ok && rec_back == rec) {
                        cmjslots_ok = 1u;
                    }
                }
                const auto post_m44d = captain::apply_classic_post_match_misugi_fatigue(
                    restored->session.current.field.roster, *bench, static_cast<std::uint8_t>(v[2]));
                std::cout << bench7_stam << ' '
                          << static_cast<unsigned>(sub1.incoming_type) << ' '
                          << swap_a_type << ' '
                          << swap_b_type << ' '
                          << static_cast<unsigned>(sub2.incoming_type) << ' '
                          << static_cast<unsigned>(bench->substitutions_used) << ' '
                          << coords_ok << ' '
                          << cmjmatch_ok << ' '
                          << cmjslots_ok << ' '
                          << static_cast<unsigned>(post_m44d) << '\n';
            } else if (cmd == "restartclock") {
                std::array<std::uint32_t, 13> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                *session = captain::PhaseSessionState{};
                session->phase = captain::FieldSessionPhase::boundary_restart;
                session->action = captain::ActionContext{};
                session->control = captain::ControlContext{};
                session->control->controlled_player = 1u;
                session->scheduling = captain::SchedulingContext{};
                session->experience = captain::ExperienceState{};
                session->recovery = captain::RecoveryContext{};
                session->recovery->ball_variant = static_cast<std::uint8_t>(v[3]);
                session->current.clock = {
                    static_cast<std::uint16_t>(v[5]), static_cast<std::uint8_t>(v[6]), 0u, 0u, 0u};
                auto& f = session->current.field;
                f.side = static_cast<std::uint8_t>(v[0]);
                f.ball_x = static_cast<std::uint8_t>(v[1]);
                f.ball_y = static_cast<std::uint8_t>(v[2]);
                f.ball_cell = 100u;
                for (std::uint8_t s = 0u; s < 22u; ++s) {
                    f.roster[s] = {static_cast<std::uint8_t>((s % 10u) + 1u), 5u, 400u};
                }
                for (std::size_t i = 0u; i < f.motion.size(); ++i) {
                    f.motion[i].x = static_cast<std::uint16_t>((100u << 8u) | 1u);
                    f.motion[i].y = static_cast<std::uint16_t>((120u << 8u) | 1u);
                }
                f.keepers[0] = {0u, 0u, 2u, static_cast<std::uint8_t>(v[9])};
                f.keepers[1] = {0u, 0u, 2u, static_cast<std::uint8_t>(v[10])};
                f.motion[0].status = 3u;
                f.motion[19].status = 5u;

                captain::BoundaryRestartObservation obs{};
                obs.caller_mode = static_cast<std::uint8_t>(v[4]);
                if (v[12] == 3u) {
                    obs.buttons = std::array<std::uint8_t, 2>{0u, 128u};
                    (void)captain::poll_prepared_restart_options(*session, 0u, 128u);
                }
                auto adv = captain::begin_boundary_restart(*session, obs, content);
                const unsigned kind = adv.boundary ? static_cast<unsigned>(*adv.boundary) : 255u;
                const unsigned caller_id = static_cast<unsigned>(adv.state.boundary_restart->caller);
                const unsigned kclr = (adv.keeper_y_low_cleared &&
                    adv.state.current.field.keepers[0].stun == 0u && adv.state.current.field.keepers[0].penalty == 0u &&
                    adv.state.current.field.keepers[1].stun == 0u && adv.state.current.field.keepers[1].penalty == 0u) ? 1u : 0u;

                *session = std::move(adv.state);
                for (unsigned step = 0u; step < 24u && session->phase != captain::FieldSessionPhase::restart_clock_ready; ++step) {
                    if (session->phase == captain::FieldSessionPhase::restart_options) {
                        *session = captain::poll_prepared_restart_options(*session, 128u, 128u).state;
                        adv.presentation.clear();
                        continue;
                    }
                    captain::BoundaryRestartObservation step_obs{};
                    step_obs.random_values = std::array<std::uint8_t, 2>{
                        static_cast<std::uint8_t>(v[7]), static_cast<std::uint8_t>(v[8])};
                    step_obs.home_keeper_y = std::uint8_t{124u};
                    step_obs.away_keeper_y = std::uint8_t{124u};
                    if (!adv.presentation.empty()) {
                        step_obs.presentation = captain::BoundaryRestartPresentation{0u, 0u};
                    }
                    if (session->phase == captain::FieldSessionPhase::restart_taker_poll ||
                        session->phase == captain::FieldSessionPhase::restart_formation_confirm ||
                        session->phase == captain::FieldSessionPhase::restart_target_poll ||
                        session->phase == captain::FieldSessionPhase::restart_target_choice) {
                        step_obs.buttons = std::array<std::uint8_t, 2>{0u, 128u};
                    } else if (session->phase == captain::FieldSessionPhase::restart_action_poll) {
                        std::uint8_t btn = 128u;
                        if (!(session->action->cursor & 128u) && content.action_menu) {
                            btn = 1u;
                            for (std::uint8_t d = 0u; d < 4u; ++d) {
                                if (content.action_menu->directions[4][d] == 1u) {
                                    btn = static_cast<std::uint8_t>(1u << d);
                                    break;
                                }
                            }
                        }
                        step_obs.buttons = std::array<std::uint8_t, 2>{0u, btn};
                    }
                    adv = captain::advance_boundary_restart(*session, step_obs, content);
                    *session = std::move(adv.state);
                }
                if (session->phase != captain::FieldSessionPhase::restart_clock_ready) return 1;
                const unsigned norm_side = session->current.field.side;
                const unsigned norm_owner = session->current.field.ball_owner;
                const unsigned norm_x = session->current.field.ball_x;
                const unsigned norm_y = session->current.field.ball_y;

                captain::BoundaryRestartObservation clk_obs{};
                if (v[12] != 2u) {
                    clk_obs.random_values = std::array<std::uint8_t, 2>{
                        static_cast<std::uint8_t>(v[7]), static_cast<std::uint8_t>(v[8])};
                }
                const auto clk_adv = captain::advance_boundary_restart(*session, clk_obs, content);
                std::cout << kind << ' '
                          << caller_id << ' '
                          << norm_side << ' '
                          << norm_owner << ' '
                          << norm_x << ' '
                          << norm_y << ' '
                          << kclr << ' '
                          << clk_adv.state.current.clock.remaining << ' '
                          << static_cast<unsigned>(clk_adv.state.current.clock.extra_time) << ' '
                          << static_cast<unsigned>(clk_adv.state.current.field.elapsed) << ' '
                          << static_cast<unsigned>(clk_adv.clock) << ' '
                          << static_cast<unsigned>(clk_adv.state.phase) << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_pk_shootout_batch(const captain::ShotContent& content, const char* pack_path) {
    if (!content.goal_foul || !content.action_menu || !content.goal_foul_menu || !content.world_step) {
        return 2;
    }
    const auto pack_id = captain::match_content_identity(
        pack_path, std::nullopt, std::nullopt);
    auto session = std::make_unique<captain::PhaseSessionState>();
    auto alt_session = std::make_unique<captain::PhaseSessionState>();
    auto runtime = std::make_unique<captain::MatchRuntimeState>();
    auto restored = std::make_unique<captain::MatchRuntimeState>();
    auto pk_session = std::make_unique<captain::ClassicPenaltySessionState>();
    auto round_state = std::make_unique<captain::ClassicPenaltyRoundState>();
    auto selected = std::make_unique<captain::ShotContent>();

    const auto make_pk_phase = [](std::uint8_t first_side, std::uint8_t m0, std::uint8_t m1, captain::PhaseSessionState& out) {
        out = captain::PhaseSessionState{};
        out.phase = captain::FieldSessionPhase::penalty_shootout_pending;
        auto& f = out.current.field;
        f.side = first_side;
        f.ball_owner = first_side ? 20u : 2u;
        f.ball_x = 108u;
        f.ball_y = 120u;
        f.ball_cell = captain::field_cell_at(f.ball_x, f.ball_y);
        for (std::uint8_t s = 0u; s < 22u; ++s) {
            f.roster[s] = {static_cast<std::uint8_t>((s % 10u) + 1u), 5u, 400u};
        }
        out.score = captain::MatchScoreContext{m0, m1, 0u};
        out.experience = captain::ExperienceState{};
        out.action = captain::ActionContext{};
        out.recovery = captain::RecoveryContext{};
        out.control = captain::ControlContext{};
        out.control->controlled_player = 1u;
        out.scheduling = captain::SchedulingContext{};
    };

    const auto verify_cmj_roundtrip = [&](const captain::PhaseSessionState& ps, bool& out_match_ok, bool& out_session_ok) {
        std::ostringstream s1(std::ios::binary);
        captain::write_phase_session(s1, ps);
        std::istringstream is1(s1.str(), std::ios::binary);
        *alt_session = captain::load_phase_session(is1);
        std::ostringstream s2(std::ios::binary);
        captain::write_phase_session(s2, *alt_session);
        out_session_ok = (s1.str() == s2.str());

        *runtime = captain::MatchRuntimeState{};
        runtime->session = ps;
        std::ostringstream m1(std::ios::binary);
        captain::write_match_save(m1, *runtime, pack_id);
        std::istringstream im1(m1.str(), std::ios::binary);
        *restored = captain::load_match_save(im1, pack_id);
        std::ostringstream m2(std::ios::binary);
        captain::write_match_save(m2, *restored, pack_id);
        out_match_ok = (m1.str() == m2.str());
    };

    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "pkstep") {
                std::array<std::uint32_t, 13> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                const std::array<std::uint8_t, 5> sel{
                    static_cast<std::uint8_t>(v[8]), static_cast<std::uint8_t>(v[9]),
                    static_cast<std::uint8_t>(v[10]), static_cast<std::uint8_t>(v[11]),
                    static_cast<std::uint8_t>(v[12])};
                const auto order = captain::complete_classic_penalty_kicker_order(sel);
                const auto pair = captain::classic_penalty_pair_index(static_cast<std::uint8_t>(v[0]));
                const auto kicker = captain::select_classic_penalty_order_kicker(
                    order, static_cast<std::uint8_t>(v[7]), static_cast<std::uint8_t>(v[1]));
                const captain::ClassicPenaltyRoundState before{
                    static_cast<std::uint8_t>(v[0]),
                    static_cast<std::uint8_t>(v[1]),
                    {static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[3])}};
                const auto credited = captain::credit_classic_penalty_result(before, static_cast<std::uint8_t>(v[4]));
                const auto adv = captain::advance_classic_penalty_round(credited);
                const auto merged = captain::merge_classic_penalty_scores(
                    {static_cast<std::uint8_t>(v[5]), static_cast<std::uint8_t>(v[6])},
                    adv.state.goals610);
                std::cout << static_cast<unsigned>(pair) << ' '
                          << static_cast<unsigned>(kicker) << ' '
                          << static_cast<unsigned>(adv.state.counter616) << ' '
                          << static_cast<unsigned>(adv.state.current_side) << ' '
                          << static_cast<unsigned>(adv.state.goals610[0]) << ' '
                          << static_cast<unsigned>(adv.state.goals610[1]) << ' '
                          << static_cast<unsigned>(adv.remaining_bound3a) << ' '
                          << (adv.continues ? 1u : 0u) << ' '
                          << static_cast<unsigned>(merged[0]) << ' '
                          << static_cast<unsigned>(merged[1]) << '\n';
            } else if (cmd == "pkledger") {
                std::array<std::uint32_t, 11> v{};
                for (auto& field_val : v) {
                    if (!next_number(stream, field_val, 65535u)) return 1;
                }
                const auto stage = static_cast<std::uint8_t>(v[0]);
                const auto first_side = static_cast<std::uint8_t>(v[1]);
                const std::array<std::uint8_t, 5> sel{
                    static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[3]),
                    static_cast<std::uint8_t>(v[4]), static_cast<std::uint8_t>(v[5]),
                    static_cast<std::uint8_t>(v[6])};
                const auto m0 = static_cast<std::uint8_t>(v[7]);
                const auto m1 = static_cast<std::uint8_t>(v[8]);
                const auto mode = v[9];
                const auto num_kicks = v[10];
                std::vector<std::array<std::uint32_t, 3>> kicks(num_kicks);
                for (std::uint32_t k = 0u; k < num_kicks; ++k) {
                    for (auto& kv : kicks[k]) {
                        if (!next_number(stream, kv, 255u)) return 1;
                    }
                }
                std::string extra;
                if (stream >> extra) return 1;
                const auto korder = captain::complete_classic_penalty_kicker_order(sel);
                captain::ClassicPenaltyOrder pk_order{};
                for (std::size_t idx = 0u; idx < 5u; ++idx) {
                    pk_order.home_kickers[idx] = korder.ids[idx];
                    pk_order.away_kickers[idx] = static_cast<std::uint8_t>(korder.ids[9u - idx] + 11u);
                }
                if (mode == 3u) {
                    (void)captain::start_classic_penalty_session(pk_order, 5u);
                    return 1;
                }
                captain::ClassicOriginalPeriodContext orig{};
                orig.stage = stage;
                orig.opponent_team = static_cast<std::uint8_t>(stage + 3u);
                orig.opening_kickoff_side = 0u;
                orig.penalty_start_random = static_cast<std::uint8_t>(first_side ? 0x80u : 0x00u);
                const auto et_res = captain::resolve_original_classic_period_end(
                    captain::ClassicMatchPeriod::extra_second_half, {m0, m1}, orig);
                if (et_res.action != captain::ClassicPeriodActionKind::start_penalty_shootout ||
                    et_res.penalty_first_kicker_side != std::optional<std::uint8_t>{first_side}) {
                    return 1;
                }

                *pk_session = captain::start_classic_penalty_session(pk_order, first_side);
                *round_state = captain::ClassicPenaltyRoundState{0u, first_side, {0u, 0u}};
                make_pk_phase(first_side, m0, m1, *session);

                bool mid_match_ok = true;
                bool mid_session_ok = true;
                unsigned h_taken_mask = 0u, h_goals_mask = 0u;
                unsigned a_taken_mask = 0u, a_goals_mask = 0u;
                unsigned last_bound = 0u, last_kicker = 0u;
                bool cont = true;
                for (std::uint32_t k = 0u; k < num_kicks; ++k) {
                    if (mode == 2u && k == 0u) {
                        const auto before_tally = pk_session->tally;
                        const auto before_hist = pk_session->history.size();
                        bool threw = false;
                        try {
                            (void)captain::apply_classic_penalty_kick_outcome(
                                *pk_session,
                                static_cast<captain::ClassicPenaltyDirection>(3u),
                                captain::ClassicPenaltyDirection::center,
                                false);
                        } catch (const std::invalid_argument&) {
                            threw = (pk_session->tally.home_taken == before_tally.home_taken &&
                                     pk_session->tally.away_taken == before_tally.away_taken &&
                                     pk_session->history.size() == before_hist);
                        }
                        if (!threw) return 1;
                        throw std::invalid_argument("Atomic invalid direction verified");
                    }
                    const auto kick_side = pk_session->tally.current_side;
                    const auto k_idx = (kick_side == 0u) ? pk_session->tally.home_taken : pk_session->tally.away_taken;
                    const auto pk5_kicker = captain::current_classic_penalty_kicker(*pk_session);
                    last_kicker = captain::select_classic_penalty_order_kicker(
                        korder, static_cast<std::uint8_t>(k_idx), kick_side);
                    if (k_idx < 5u && pk5_kicker != last_kicker) return 1;
                    const auto expected_keeper = captain::current_classic_penalty_keeper(*pk_session);
                    if (expected_keeper != static_cast<std::uint8_t>(kick_side ^ 11u)) return 1;
                    const auto dk = static_cast<captain::ClassicPenaltyDirection>(kicks[k][0]);
                    const auto dkp = static_cast<captain::ClassicPenaltyDirection>(kicks[k][1]);
                    const auto res_code = static_cast<std::uint8_t>(kicks[k][2]);
                    if (res_code > 2u) throw std::invalid_argument("Invalid kick result code");
                    *pk_session = captain::apply_classic_penalty_kick_outcome(*pk_session, dk, dkp, res_code == 0u);
                    const auto credited = captain::credit_classic_penalty_result(*round_state, res_code);
                    const auto adv = captain::advance_classic_penalty_round(credited);
                    *round_state = adv.state;
                    cont = adv.continues;
                    last_bound = adv.remaining_bound3a;
                    if (pk_session->tally.complete != !adv.continues ||
                        pk_session->tally.home_scored != adv.state.goals610[0] ||
                        pk_session->tally.away_scored != adv.state.goals610[1]) {
                        return 1;
                    }
                    if (k_idx < 16u) {
                        if (kick_side == 0u) {
                            h_taken_mask |= (1u << k_idx);
                            if (res_code == 0u) h_goals_mask |= (1u << k_idx);
                        } else {
                            a_taken_mask |= (1u << k_idx);
                            if (res_code == 0u) a_goals_mask |= (1u << k_idx);
                        }
                    }
                    if (k == 2u && !pk_session->tally.complete) {
                        captain::ClassicOriginalPenaltyEntry pe{};
                        pe.actual_goals610 = std::array<std::uint8_t, 2>{0u, 0u};
                        pe.count430 = std::uint8_t{10u};
                        pe.cursor624 = std::uint8_t{0u};
                        pe.first_side619 = first_side;
                        pe.retained_distance62b = std::uint8_t{0u};
                        pe.order431 = korder.ids;
                        pe.order_known_mask = 1023u;
                        *alt_session = captain::begin_classic_original_penalty_session(*session, pe);
                        alt_session->original_penalty->stage = captain::ClassicOriginalPenaltyStage::kicker_presentation;
                        alt_session->original_penalty->goals610 = adv.state.goals610;
                        alt_session->area_defender_cursor = adv.state.counter616;
                        alt_session->current.field.side = adv.state.current_side;
                        alt_session->control->last_carrier_cell = captain::classic_penalty_pair_index(adv.state.counter616);
                        alt_session->current.field.ball_owner = captain::select_classic_penalty_order_kicker(
                            korder, alt_session->control->last_carrier_cell, adv.state.current_side);
                        bool m_ok = false, s_ok = false;
                        verify_cmj_roundtrip(*alt_session, m_ok, s_ok);
                        mid_match_ok = mid_match_ok && m_ok;
                        mid_session_ok = mid_session_ok && s_ok;
                    }
                }
                if (mode == 4u) {
                    const auto before_hist = pk_session->history.size();
                    bool threw = false;
                    try {
                        (void)captain::apply_classic_penalty_kick_outcome(
                            *pk_session, captain::ClassicPenaltyDirection::left,
                            captain::ClassicPenaltyDirection::left, true);
                    } catch (const std::invalid_argument&) {
                        threw = (pk_session->history.size() == before_hist);
                    }
                    if (!threw) return 1;
                    throw std::invalid_argument("Atomic post-completion kick verified");
                }
                if (mode == 5u) {
                    *alt_session = *session;
                    alt_session->phase = captain::FieldSessionPhase::control_ready;
                    std::ostringstream b1(std::ios::binary);
                    captain::write_phase_session(b1, *alt_session);
                    bool threw = false;
                    try {
                        (void)captain::finish_classic_penalty_session(
                            *alt_session, captain::ClassicMatchPeriod::extra_second_half, *pk_session);
                    } catch (const std::invalid_argument&) {
                        std::ostringstream b2(std::ios::binary);
                        captain::write_phase_session(b2, *alt_session);
                        threw = (b1.str() == b2.str());
                    }
                    if (!threw) return 1;
                    throw std::invalid_argument("Atomic wrong-phase finish verified");
                }

                const auto merged = captain::merge_classic_penalty_scores(
                    {m0, m1},
                    std::array<std::uint8_t, 2>{pk_session->tally.home_scored, pk_session->tally.away_scored});
                if (pk_session->tally.complete) {
                    const auto fin = captain::finish_classic_penalty_session(
                        *session, captain::ClassicMatchPeriod::extra_second_half, *pk_session);
                    bool m_ok = false, s_ok = false;
                    verify_cmj_roundtrip(fin.state, m_ok, s_ok);
                    mid_match_ok = mid_match_ok && m_ok;
                    mid_session_ok = mid_session_ok && s_ok;
                }
                std::cout << num_kicks << ' '
                          << (cont ? 1u : 0u) << ' '
                          << (pk_session->tally.complete ? 1u : 0u) << ' '
                          << (pk_session->tally.winner ? static_cast<unsigned>(*pk_session->tally.winner) : 255u) << ' '
                          << static_cast<unsigned>(pk_session->tally.home_scored) << ' '
                          << static_cast<unsigned>(pk_session->tally.away_scored) << ' '
                          << static_cast<unsigned>(merged[0]) << ' '
                          << static_cast<unsigned>(merged[1]) << ' '
                          << h_taken_mask << ' '
                          << h_goals_mask << ' '
                          << a_taken_mask << ' '
                          << a_goals_mask << ' '
                          << last_bound << ' '
                          << last_kicker << ' '
                          << (mid_match_ok ? 1u : 0u) << ' '
                          << (mid_session_ok ? 1u : 0u) << '\n';
            } else if (cmd == "pkduel") {
                std::array<std::uint32_t, 21> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                const auto mode = v[19];
                if (v[20] >= 34u) throw std::invalid_argument("Invalid fixture stage");
                captain::select_classic_fixture_content_into(content, static_cast<std::uint8_t>(v[20]), *selected);
                if (mode == 4u) {
                    make_pk_phase(0u, 1u, 1u, *session);
                    captain::ClassicOriginalPenaltyEntry pe{};
                    pe.actual_goals610 = std::array<std::uint8_t, 2>{0u, 0u};
                    pe.count430 = std::uint8_t{10u};
                    pe.cursor624 = std::uint8_t{0u};
                    pe.first_side619 = std::uint8_t{0u};
                    pe.retained_distance62b = std::uint8_t{0u};
                    pe.order431 = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
                    pe.order_known_mask = 1023u;
                    *session = captain::begin_classic_original_penalty_session(*session, pe);
                    std::ostringstream b1(std::ios::binary);
                    captain::write_phase_session(b1, *session);
                    const captain::ClassicOriginalPenaltyContent pc{
                        &selected->field_players, &selected->goalkeepers, &selected->attack.strength_curve,
                        &*selected->goal_foul, &*selected->action_menu, &*selected->goal_foul_menu};
                    captain::ClassicOriginalPenaltyInput inp{};
                    inp.event = captain::ClassicOriginalPenaltyEvent::buttons;
                    inp.pressed = 128u;
                    bool threw = false;
                    try {
                        (void)captain::advance_classic_original_penalty_session(*session, inp, pc);
                    } catch (const std::invalid_argument&) {
                        std::ostringstream b2(std::ios::binary);
                        captain::write_phase_session(b2, *session);
                        threw = (b1.str() == b2.str());
                    }
                    if (!threw) return 1;
                    throw std::invalid_argument("Atomic wrong-stage advance verified");
                }
                const auto side = static_cast<std::uint8_t>(v[0]);
                const auto act = captain::choose_goal_foul_actions(
                    side, static_cast<std::uint8_t>(v[9]),
                    static_cast<std::uint8_t>(v[10]), static_cast<std::uint8_t>(v[11]),
                    *selected->goal_foul);
                captain::ClassicPenaltyDuelInput duel{};
                duel.side = side;
                duel.attacker = {
                    static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2]),
                    static_cast<std::uint8_t>(v[3] & 255u), static_cast<std::uint8_t>(v[3] >> 8u),
                    static_cast<std::uint8_t>(v[4])};
                duel.keeper = {
                    static_cast<std::uint8_t>(v[5]), static_cast<std::uint8_t>(v[6]),
                    static_cast<std::uint8_t>(v[7] & 255u), static_cast<std::uint8_t>(v[7] >> 8u),
                    static_cast<std::uint8_t>(v[8])};
                duel.attack_action = act.attack;
                duel.defense_action = act.defense;
                duel.attack_random = {static_cast<std::uint8_t>(v[12]), static_cast<std::uint8_t>(v[13])};
                duel.comparison_random = {static_cast<std::uint8_t>(v[14]), static_cast<std::uint8_t>(v[15])};
                duel.keeper_timer = static_cast<std::uint8_t>(v[16]);
                duel.keeper_penalty = static_cast<std::uint8_t>(v[17]);
                duel.retained_distance62b = static_cast<std::uint8_t>(v[18]);
                const auto res = captain::resolve_classic_penalty_duel(
                    duel, selected->field_players, selected->goalkeepers,
                    selected->attack.strength_curve, *selected->goal_foul);
                std::cout << static_cast<unsigned>(act.attack) << ' '
                          << static_cast<unsigned>(act.defense) << ' '
                          << static_cast<unsigned>(res.attack.energy.stamina) << ' '
                          << (res.attack.energy.weakened ? 1u : 0u) << ' '
                          << static_cast<unsigned>(res.attack.action_power.power) << ' '
                          << static_cast<unsigned>(res.keeper.base_strength) << ' '
                          << static_cast<unsigned>(res.keeper.move_effect) << ' '
                          << static_cast<unsigned>(res.keeper.stamina_cost) << ' '
                          << static_cast<unsigned>(res.comparison.strength) << ' '
                          << static_cast<unsigned>(res.comparison.subtype) << ' '
                          << static_cast<unsigned>(res.comparison.score) << ' '
                          << static_cast<unsigned>(res.comparison.result) << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_oob_replay_batch(const captain::ShotContent& content, const char* pack_path) {
    if (!content.boundary_restart || !content.goal_kick_formation || !content.restart_formations ||
        !content.action_menu || !content.world_step || !content.classic_fixtures ||
        !content.goal_foul || !content.goal_foul_menu) {
        return 2;
    }
    const std::string pack_str(pack_path);
    const std::size_t slash_pos = pack_str.find_last_of("/\\");
    const std::string dir_prefix = (slash_pos == std::string::npos) ? std::string() : pack_str.substr(0u, slash_pos + 1u);
    const std::string dist_path = dir_prefix + "pass-distance-20261109.cmjpdist";
    const std::string vel_path = dir_prefix + "shot-velocity-20261111.cmjball";

    auto match_content = std::make_unique<captain::MatchContent>();
    match_content->data = content;
    {
        std::ifstream df(dist_path, std::ios::binary);
        if (df) match_content->pass_distance = captain::read_pass_distance_content(df);
        std::ifstream vf(vel_path, std::ios::binary);
        if (vf) match_content->ball_velocity = captain::read_ball_velocity_content(vf);
    }
    const auto pack_id = captain::match_content_identity(
        pack_path,
        match_content->pass_distance ? std::optional<std::string>(dist_path) : std::nullopt,
        match_content->ball_velocity ? std::optional<std::string>(vel_path) : std::nullopt);

    auto selected = std::make_unique<captain::ShotContent>();
    auto session = std::make_unique<captain::PhaseSessionState>();
    auto alt_session = std::make_unique<captain::PhaseSessionState>();
    auto rt_live = std::make_unique<captain::MatchRuntimeState>();
    auto rt_match = std::make_unique<captain::MatchRuntimeState>();
    auto rt_sess = std::make_unique<captain::MatchRuntimeState>();
    auto roster_state = std::make_unique<captain::ClassicFixtureRosterState>();
    auto fixtures34 = std::make_unique<std::vector<captain::ClassicFixtureRosterState>>();

    const auto serialize_sess = [](const captain::PhaseSessionState& ps) -> std::string {
        std::ostringstream oss(std::ios::binary);
        captain::write_phase_session(oss, ps);
        return oss.str();
    };
    const auto serialize_match = [&](const captain::MatchRuntimeState& rt, const captain::MatchContentIdentity& id) -> std::string {
        std::ostringstream oss(std::ios::binary);
        captain::write_match_save(oss, rt, id);
        return oss.str();
    };
    const auto make_oob_session = [](std::uint8_t side, std::uint8_t bx, std::uint8_t by,
                                     std::uint8_t bvar, captain::PhaseSessionState& out) {
        out = captain::PhaseSessionState{};
        out.phase = captain::FieldSessionPhase::boundary_restart;
        out.action = captain::ActionContext{};
        out.control = captain::ControlContext{};
        out.control->controlled_player = 1u;
        out.scheduling = captain::SchedulingContext{};
        out.experience = captain::ExperienceState{};
        out.recovery = captain::RecoveryContext{};
        out.recovery->ball_variant = bvar;
        out.current.clock = {180u, 0u, 0u, 0u, 0u};
        auto& f = out.current.field;
        f.side = side;
        f.ball_x = bx;
        f.ball_y = by;
        f.ball_cell = 100u;
        for (std::uint8_t s = 0u; s < 22u; ++s) {
            f.roster[s] = {static_cast<std::uint8_t>((s % 10u) + 1u), 5u, 400u};
        }
        for (std::size_t i = 0u; i < f.motion.size(); ++i) {
            f.motion[i].x = static_cast<std::uint16_t>((100u << 8u) | 1u);
            f.motion[i].y = static_cast<std::uint16_t>((120u << 8u) | 1u);
        }
        f.keepers[0] = {0u, 52u, 2u, 10u};
        f.keepers[1] = {0u, 204u, 2u, 20u};
        f.motion[0].status = 3u;
        f.motion[19].status = 5u;
    };

    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "oobspot") {
                std::array<std::uint32_t, 8> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] >= 34u) throw std::invalid_argument("Invalid stage");
                captain::select_classic_fixture_content_into(content, static_cast<std::uint8_t>(v[0]), *selected);
                make_oob_session(static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2]),
                                 static_cast<std::uint8_t>(v[3]), static_cast<std::uint8_t>(v[5]), *session);
                const std::string before_s = serialize_sess(*session);
                captain::BoundaryRestartObservation obs{};
                obs.caller_mode = static_cast<std::uint8_t>(v[4]);
                captain::BoundaryRestartAdvance adv{*session};
                try {
                    adv = captain::begin_boundary_restart(*session, obs, *selected);
                } catch (const std::invalid_argument&) {
                    if (serialize_sess(*session) != before_s) return 1;
                    throw;
                }
                const unsigned kind = adv.boundary ? static_cast<unsigned>(*adv.boundary) : 255u;
                const unsigned caller = static_cast<unsigned>(adv.state.boundary_restart->caller);
                const unsigned norm_side = adv.state.current.field.side;
                const unsigned init_x = adv.state.current.field.ball_x;
                const unsigned init_y = adv.state.current.field.ball_y;
                const unsigned init_cell = adv.state.current.field.ball_cell;

                *session = std::move(adv.state);
                for (unsigned step = 0u; step < 12u; ++step) {
                    if (kind == 0u && (session->phase == captain::FieldSessionPhase::restart_target_opening ||
                                       session->phase == captain::FieldSessionPhase::restart_target_poll)) break;
                    if (kind == 1u && session->phase == captain::FieldSessionPhase::restart_formation_confirm) break;
                    if (kind == 2u && session->phase == captain::FieldSessionPhase::restart_attack_ready) break;
                    if (session->phase == captain::FieldSessionPhase::restart_options) {
                        *session = captain::poll_prepared_restart_options(*session, 128u, 128u).state;
                        adv.presentation.clear();
                        continue;
                    }
                    captain::BoundaryRestartObservation sobs{};
                    sobs.random_values = std::array<std::uint8_t, 2>{
                        static_cast<std::uint8_t>(v[6]), static_cast<std::uint8_t>(v[7])};
                    sobs.home_keeper_y = std::uint8_t{124u};
                    sobs.away_keeper_y = std::uint8_t{124u};
                    if (!adv.presentation.empty()) sobs.presentation = captain::BoundaryRestartPresentation{0u, 0u};
                    if (session->phase == captain::FieldSessionPhase::restart_taker_poll) {
                        sobs.buttons = std::array<std::uint8_t, 2>{0u, 128u};
                    }
                    adv = captain::advance_boundary_restart(*session, sobs, *selected);
                    *session = std::move(adv.state);
                }
                const unsigned post_x = session->current.field.ball_x;
                const unsigned post_y = session->current.field.ball_y;
                const unsigned taker = session->current.field.ball_owner;
                const unsigned form_or_cell = session->action->cursor;
                const unsigned recipient = session->area_ai_target ? session->area_ai_target->recipient : 255u;
                std::cout << kind << ' ' << caller << ' ' << norm_side << ' '
                          << init_x << ' ' << init_y << ' ' << init_cell << ' '
                          << post_x << ' ' << post_y << ' ' << taker << ' '
                          << form_or_cell << ' ' << recipient << '\n';
            } else if (cmd == "oobtarget") {
                std::array<std::uint32_t, 9> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] >= 34u) throw std::invalid_argument("Invalid stage");
                captain::select_classic_fixture_content_into(content, static_cast<std::uint8_t>(v[0]), *selected);
                const auto side = static_cast<std::uint8_t>(v[1]);
                const auto origin_cell = static_cast<std::uint8_t>(v[2]);
                const auto raw_offset = static_cast<std::uint8_t>(v[3]);
                const auto depth = static_cast<std::uint8_t>(v[4]);
                const bool bottom = (v[5] != 0u);
                const auto held = static_cast<std::uint8_t>(v[6]);
                const auto rnd_e2 = static_cast<std::uint8_t>(v[7]);
                const auto mode = v[8];

                if (mode == 1u) {
                    (void)captain::select_boundary_throw_in_taker(5u, 128u, 76u, *selected->boundary_restart);
                    return 1;
                }
                if (mode == 2u) {
                    (void)captain::move_boundary_throw_target(100u, 0u, 0u, false, 1u);
                    return 1;
                }
                if (mode == 3u) {
                    (void)captain::move_boundary_throw_target(origin_cell, 0u, 5u, bottom, held);
                    return 1;
                }
                if (mode == 4u) {
                    (void)captain::choose_boundary_corner(5u, rnd_e2, *selected->boundary_restart);
                    return 1;
                }
                if (mode == 5u) {
                    make_oob_session(side, 128u, 76u, 0u, *session);
                    session->phase = captain::FieldSessionPhase::control_ready;
                    const std::string before_s = serialize_sess(*session);
                    captain::BoundaryRestartObservation obs{};
                    obs.caller_mode = 0u;
                    bool threw = false;
                    try {
                        (void)captain::begin_boundary_restart(*session, obs, *selected);
                    } catch (const std::invalid_argument&) {
                        threw = (serialize_sess(*session) == before_s);
                    }
                    if (!threw) return 1;
                    throw std::invalid_argument("Atomic invalid-phase boundary entry verified");
                }
                const auto mv = captain::move_boundary_throw_target(origin_cell, raw_offset, depth, bottom, held);
                const auto bx_approx = static_cast<std::uint8_t>((origin_cell / 12u) * 8u + 52u);
                const auto ti_taker = captain::select_boundary_throw_in_taker(
                    side, bx_approx, static_cast<std::uint8_t>(bottom ? 180u : 76u), *selected->boundary_restart);
                const auto c_choice = captain::choose_boundary_corner(
                    static_cast<std::uint8_t>(bottom ? 7u : 6u), rnd_e2, *selected->boundary_restart);
                const auto c_rec = captain::select_boundary_corner_recipient(
                    selected->ai_area_choice->recipient_rows[c_choice.recipient_row],
                    c_choice.taker, rnd_e2, static_cast<std::uint8_t>(rnd_e2 ^ 0x55u));
                std::cout << static_cast<unsigned>(mv.cell) << ' '
                          << static_cast<unsigned>(mv.horizontal_offset) << ' '
                          << static_cast<unsigned>(mv.depth) << ' '
                          << (mv.scan_candidates ? 1u : 0u) << ' '
                          << static_cast<unsigned>(ti_taker) << ' '
                          << static_cast<unsigned>(c_choice.formation) << ' '
                          << static_cast<unsigned>(c_choice.taker) << ' '
                          << static_cast<unsigned>(c_choice.candidate) << ' '
                          << static_cast<unsigned>(c_rec) << '\n';
            } else if (cmd == "replaydet") {
                std::array<std::uint32_t, 6> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                if (v[0] >= 34u) throw std::invalid_argument("Invalid stage");
                const auto stage = static_cast<std::uint8_t>(v[0]);
                const std::uint32_t seed = v[1] ? v[1] : 1u;
                const auto pkind = v[2];
                const auto steps = v[3];
                const auto bad_mode = v[4];
                if (fixtures34->empty()) {
                    fixtures34->reserve(34u);
                    *roster_state = captain::ClassicFixtureRosterState{};
                    roster_state->reserves = std::array<captain::FieldPlayerState, 10>{};
                    roster_state->experience.totals.fill(0u);
                    roster_state->experience.totals[10] = 256u;
                    for (unsigned i = 0u; i < 11u; ++i) {
                        roster_state->field.roster[i].type = content.classic_fixtures->home_seeds[i];
                    }
                    roster_state->field.teams[0].formation = content.classic_fixtures->home_seeds[11];
                    std::uint8_t highest_e4 = 0u;
                    for (std::uint8_t st = 0u; st < 34u; ++st) {
                        captain::select_classic_fixture_content_into(content, st, *selected);
                        roster_state->experience.opponent_stage = st;
                        *roster_state = captain::setup_classic_original_fixture_roster(*roster_state, *selected, highest_e4);
                        *roster_state = captain::apply_classic_original_fixture_levels(*roster_state, *selected);
                        *roster_state = captain::restore_classic_original_fixture_stamina(*roster_state, *selected, std::uint8_t{0});
                        highest_e4 = st;
                        fixtures34->push_back(*roster_state);
                    }
                }
                captain::select_classic_fixture_content_into(content, stage, *selected);
                const auto& fx = (*fixtures34)[stage];

                *rt_live = captain::MatchRuntimeState{};
                auto& s = rt_live->session;
                s.current.field = captain::reset_classic_interval_field_scratch(fx.field);
                for (auto& m : s.current.field.motion) m.status = 0u;
                for (auto& k : s.current.field.keepers) { k.penalty = 0u; k.stun = 0u; }
                const auto team = static_cast<std::uint8_t>(stage + 3u);
                const auto reg_clk = captain::original_classic_regulation_half_clock(team);
                s.experience = fx.experience;
                s.recovery = captain::RecoveryContext{};
                s.recovery->game_mode = fx.game_mode;
                s.action = captain::ActionContext{};
                s.control = captain::ControlContext{};
                s.scheduling = captain::SchedulingContext{};
                s.keeper_menu_action = std::uint8_t{0};
                s.human_defense_choices = captain::HumanDefenseChoices{};
                s.physical_ball_distance62b = std::uint8_t{0};
                s.area_sequence_result = 0u;
                s.saved_ball_flight_flag = 0u;
                s.special_move_context = captain::SpecialMoveSessionContext{};
                s.special_move_context->story_stage2b = team;
                s.special_move_context->flags448 = std::uint8_t{0};
                s.special_move_context->cursor622 = std::uint8_t{0};
                s.lifecycle = captain::ClassicMatchLifecycleContext{};
                s.lifecycle->opponent2b = team;
                s.campaign = captain::ClassicCampaignSessionContext{};
                s.campaign->reserves = fx.reserves;
                s.campaign->misugi44d = std::uint8_t{0};
                rt_live->mode = captain::MatchTimingMode::provisional_demo;
                rt_live->demo_rng = seed;
                rt_live->ball_fraction = captain::MatchBallFraction{0u, 0u};
                rt_live->retained_defense_action = std::uint8_t{0};
                rt_live->random_memory.bytes[0xe4] = stage;
                rt_live->random_memory.known[0xe4] = true;
                captain::project_field_random_memory(s.current.field, rt_live->random_memory);
                match_content->period_transition.reset();

                if (pkind == 0u) {
                    s.score = captain::MatchScoreContext{0u, 0u, 0u};
                    s.current.clock = {reg_clk, 0u, 0u, 0u, 0u};
                    s.lifecycle->stage = captain::ClassicMatchLifecycleStage::opening_kickoff;
                    s.lifecycle->period27 = std::uint8_t{0};
                    s.phase = captain::FieldSessionPhase::goal_kickoff_pending;
                } else if (pkind == 1u) {
                    s.score = captain::MatchScoreContext{1u, 1u, 0u};
                    s.current.clock = {0u, 0u, 0u, 0u, 0u};
                    s.current.field.ball_x = 120u;
                    s.current.field.ball_y = 140u;
                    s.current.field.ball_cell = captain::field_cell_at(120u, 140u);
                    s.current.field.elapsed = 1u;
                    s.lifecycle->stage = captain::ClassicMatchLifecycleStage::timed_match;
                    s.lifecycle->period27 = std::uint8_t{0};
                    s.lifecycle->opening44f = std::uint8_t{0};
                    s.phase = captain::FieldSessionPhase::period_end;
                    captain::ClassicPeriodSessionInput pt{};
                    pt.finished_period = captain::ClassicMatchPeriod::first_half;
                    pt.original = captain::ClassicOriginalPeriodContext{stage, team, 0u, std::nullopt};
                    pt.captured_score = captain::MatchScoreContext{1u, 1u, 0u};
                    pt.kickoff_display_travel = std::uint16_t{0x1234u};
                    pt.captured_special_flags = std::uint8_t{0u};
                    match_content->period_transition = pt;
                } else if (pkind == 2u || pkind == 3u || pkind == 4u) {
                    const std::uint8_t per = (pkind == 2u) ? 1u : (pkind == 3u ? 2u : 3u);
                    const std::uint16_t clk = (pkind == 2u) ? reg_clk : 90u;
                    s.score = captain::MatchScoreContext{2u, 2u, 0u};
                    s.current.clock = {clk, 0u, 0u, 0u, 0u};
                    s.lifecycle->stage = captain::ClassicMatchLifecycleStage::timed_match;
                    s.lifecycle->period27 = per;
                    s.phase = captain::FieldSessionPhase::goal_kickoff_pending;
                } else if (pkind == 5u) {
                    s.score = captain::MatchScoreContext{2u, 2u, 4u};
                    s.current.clock = {0u, 0u, 0u, 0u, 0u};
                    s.lifecycle->stage = captain::ClassicMatchLifecycleStage::penalties;
                    s.lifecycle->period27 = std::uint8_t{4};
                    s.phase = captain::FieldSessionPhase::penalty_shootout_pending;
                    captain::ClassicOriginalPenaltyEntry pe{};
                    pe.actual_goals610 = std::array<std::uint8_t, 2>{0u, 0u};
                    pe.count430 = std::uint8_t{0u};
                    pe.cursor624 = std::uint8_t{0u};
                    pe.first_side619 = std::uint8_t{0u};
                    pe.retained_distance62b = std::uint8_t{0u};
                    pe.order431 = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
                    pe.order_known_mask = 1023u;
                    s = captain::begin_classic_original_penalty_session(s, pe);
                } else {
                    throw std::invalid_argument("Invalid period kind");
                }
                captain::validate_match_runtime(*rt_live);

                const std::string raw_m1 = serialize_match(*rt_live, pack_id);
                const std::string raw_s1 = serialize_sess(rt_live->session);
                if (bad_mode != 0u) {
                    bool threw = false;
                    if (bad_mode == 1u || bad_mode == 2u || bad_mode == 3u || bad_mode == 4u) {
                        std::string corrupt = raw_m1;
                        if (bad_mode == 1u) corrupt[0] = 'X';
                        else if (bad_mode == 2u) corrupt.resize(corrupt.size() / 2u);
                        else if (bad_mode == 3u) corrupt[corrupt.size() - 5u] ^= 0x5Au;
                        captain::MatchContentIdentity use_id = pack_id;
                        if (bad_mode == 4u) use_id[0] ^= 0xFFu;
                        std::istringstream bad_in(corrupt, std::ios::binary);
                        try {
                            *rt_match = captain::load_match_save(bad_in, use_id);
                        } catch (const std::exception&) {
                            threw = (serialize_match(*rt_live, pack_id) == raw_m1);
                        }
                    } else if (bad_mode == 5u) {
                        std::string bad_sess = raw_s1;
                        bad_sess[0] ^= 0xFFu;
                        std::istringstream bad_sin(bad_sess, std::ios::binary);
                        try {
                            *alt_session = captain::load_phase_session(bad_sin);
                        } catch (const std::exception&) {
                            threw = (serialize_sess(rt_live->session) == raw_s1);
                        }
                    }
                    if (!threw) return 1;
                    throw std::invalid_argument("Atomic save corruption rejection verified");
                }

                {
                    std::istringstream im(raw_m1, std::ios::binary);
                    *rt_match = captain::load_match_save(im, pack_id);
                    std::istringstream is(raw_s1, std::ios::binary);
                    *alt_session = captain::load_phase_session(is);
                    *rt_sess = *rt_live;
                    rt_sess->session = *alt_session;
                }
                const bool roundtrip_m_ok = (serialize_match(*rt_match, pack_id) == raw_m1);
                const bool roundtrip_s_ok = (serialize_sess(*alt_session) == raw_s1);
                if (!roundtrip_m_ok || !roundtrip_s_ok) return 1;

                match_content->data = *selected;
                if (pkind == 5u) {
                    const captain::ClassicOriginalPenaltyContent pc{
                        &selected->field_players, &selected->goalkeepers, &selected->attack.strength_curve,
                        &*selected->goal_foul, &*selected->action_menu, &*selected->goal_foul_menu};
                    for (std::uint32_t k = 0u; k < steps; ++k) {
                        captain::ClassicOriginalPenaltyInput inp{};
                        const auto st = rt_live->session.original_penalty->stage;
                        if (captain::classic_original_penalty_needs_buttons(rt_live->session)) {
                            inp.event = captain::ClassicOriginalPenaltyEvent::buttons;
                            if (st == captain::ClassicOriginalPenaltyStage::action_menu &&
                                (rt_live->session.action->cursor & 128u)) {
                                inp.pressed = 128u;
                                inp.observed.selector_random = std::array<std::uint8_t, 2>{
                                    static_cast<std::uint8_t>((seed + k) & 255u), 100u};
                            } else {
                                inp.pressed = (st == captain::ClassicOriginalPenaltyStage::order_menu) ? 128u : 1u;
                            }
                        } else if (captain::classic_original_penalty_needs_acknowledgement(rt_live->session)) {
                            inp.event = captain::ClassicOriginalPenaltyEvent::presentation_complete;
                            inp.observed.presentation = captain::FieldEncounterPresentation{64u, 0u, 1u};
                        } else {
                            inp.event = captain::ClassicOriginalPenaltyEvent::tick;
                            if (st == captain::ClassicOriginalPenaltyStage::opening_sample) {
                                inp.observed.opening_e2 = static_cast<std::uint8_t>(seed & 255u);
                            } else if (st == captain::ClassicOriginalPenaltyStage::actions_selected) {
                                inp.observed.attack_random = std::array<std::uint8_t, 2>{120u, 80u};
                                inp.observed.comparison_random = std::array<std::uint8_t, 2>{90u, 110u};
                            }
                        }
                        rt_live->session = captain::advance_classic_original_penalty_session(rt_live->session, inp, pc).state;
                        rt_match->session = captain::advance_classic_original_penalty_session(rt_match->session, inp, pc).state;
                        rt_sess->session = captain::advance_classic_original_penalty_session(rt_sess->session, inp, pc).state;
                    }
                } else {
                    for (std::uint32_t k = 0u; k < steps; ++k) {
                        const auto ph = rt_live->session.phase;
                        const bool ack = (ph == captain::FieldSessionPhase::observed_interval_stamina ||
                                          ph == captain::FieldSessionPhase::observed_interval_restart ||
                                          ph == captain::FieldSessionPhase::goal_kickoff_pending ||
                                          ph == captain::FieldSessionPhase::observed_period_display ||
                                          ph == captain::FieldSessionPhase::observed_period_dispatch);
                        captain::MatchInput inp{
                            ack ? captain::MatchInputKind::presentation_complete : captain::MatchInputKind::tick,
                            rt_live->last_sequence + 1u,
                            static_cast<std::uint8_t>((k & 3u) == 0u ? 1u : 8u),
                            static_cast<std::uint8_t>((k & 1u) ? 128u : 0u),
                            captain::MatchAction::none,
                            std::nullopt};
                        auto r1 = std::make_unique<captain::MatchStepResult>(
                            captain::step_match(*rt_live, inp, *match_content));
                        auto r2 = std::make_unique<captain::MatchStepResult>(
                            captain::step_match(*rt_match, inp, *match_content));
                        auto r3 = std::make_unique<captain::MatchStepResult>(
                            captain::step_match(*rt_sess, inp, *match_content));
                        if (bool(r1->unsupported) != bool(r2->unsupported) ||
                            bool(r1->unsupported) != bool(r3->unsupported)) {
                            return 1;
                        }
                        if (r1->unsupported) break;
                        *rt_live = std::move(r1->state);
                        *rt_match = std::move(r2->state);
                        *rt_sess = std::move(r3->state);
                    }
                }
                const std::string end_m1 = serialize_match(*rt_live, pack_id);
                const std::string end_m2 = serialize_match(*rt_match, pack_id);
                const std::string end_m3 = serialize_match(*rt_sess, pack_id);
                const std::string end_s1 = serialize_sess(rt_live->session);
                const std::string end_s2 = serialize_sess(rt_match->session);
                const std::string end_s3 = serialize_sess(rt_sess->session);
                const bool step_match_eq = (end_m1 == end_m2 && end_m1 == end_m3);
                const bool step_sess_eq = (end_s1 == end_s2 && end_s1 == end_s3);
                std::uint32_t fnv = 2166136261u;
                for (unsigned char c : end_m1) {
                    fnv ^= c;
                    fnv *= 16777619u;
                }
                std::cout << (step_match_eq ? 1u : 0u) << ' '
                          << (step_sess_eq ? 1u : 0u) << ' '
                          << (roundtrip_m_ok ? 1u : 0u) << ' '
                          << (roundtrip_s_ok ? 1u : 0u) << ' '
                          << static_cast<unsigned>(rt_live->session.phase) << ' '
                          << fnv << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::runtime_error&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

std::string serialize_phase_bytes(const captain::PhaseSessionState& ps) {
    std::ostringstream oss(std::ios::binary);
    captain::write_phase_session(oss, ps);
    return oss.str();
}

std::string serialize_match_bytes(const captain::MatchRuntimeState& rt,
                                  const captain::MatchContentIdentity& id) {
    std::ostringstream oss(std::ios::binary);
    captain::write_match_save(oss, rt, id);
    return oss.str();
}

bool bytes_memcmp_equal(const std::string& a, const std::string& b) noexcept {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size()) == 0);
}

bool bytes_memcmp_equal_vec(const std::vector<std::uint8_t>& a,
                            const std::vector<std::uint8_t>& b) noexcept {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size()) == 0);
}

int run_special_shot_chains_batch(const captain::ShotContent& content, const char* pack_path) {
    if (!content.classic_fixtures || !content.boundary_foul_wall || !content.boundary_restart ||
        !content.approach || !content.flight || !content.world_step) {
        return 2;
    }
    const auto pack_id = captain::match_content_identity(pack_path, std::nullopt, std::nullopt);
    auto selected = std::make_unique<captain::ShotContent>();
    auto cp_in = std::make_unique<captain::CompletePreparedShotInput>();
    auto cp_res = std::make_unique<captain::CompletePreparedShotResult>();
    auto rec_in = std::make_unique<captain::BallRecoveryInput>();
    auto pk_in = std::make_unique<captain::PreparedKeeperInput>();
    auto session = std::make_unique<captain::PhaseSessionState>();
    auto sess_copy = std::make_unique<captain::PhaseSessionState>();
    auto rt_live = std::make_unique<captain::MatchRuntimeState>();
    auto rt_copy = std::make_unique<captain::MatchRuntimeState>();

    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "multichain") {
                std::array<std::uint32_t, 34> h{};
                std::string tok;
                for (std::size_t i = 0u; i < h.size(); ++i) {
                    const std::uint32_t max_val = (i == 4u || i == 20u) ? 65535u : 255u;
                    if (!(stream >> tok) || !number(tok, h[i]) || h[i] > max_val) return 1;
                }
                const auto stage = static_cast<std::uint8_t>(h[0]);
                const auto n_defs = h[33];
                if (n_defs > 12u) return 1;
                std::vector<std::array<std::uint32_t, 8>> defs(n_defs);
                for (std::uint32_t i = 0u; i < n_defs; ++i) {
                    for (std::size_t j = 0u; j < 8u; ++j) {
                        const std::uint32_t max_val = (j == 2u) ? 65535u : 255u;
                        if (!(stream >> tok) || !number(tok, defs[i][j]) || defs[i][j] > max_val) return 1;
                    }
                }
                if (stream >> tok) return 1;
                if (stage >= 34u) throw std::invalid_argument("Invalid stage");
                captain::select_classic_fixture_content_into(content, stage, *selected);
                if (!selected->approach || !selected->flight) return 2;

                *cp_in = captain::CompletePreparedShotInput{};
                const auto side = static_cast<std::uint8_t>(h[1]);
                const auto atk_slot = static_cast<std::uint8_t>(h[2]);
                const auto keeper_slot = static_cast<std::uint8_t>(side ^ 11u);
                for (auto& p : cp_in->field.roster) p = {4u, 20u, 300u};
                if (atk_slot <= 21u) {
                    cp_in->field.roster[atk_slot] = {
                        static_cast<std::uint8_t>(h[3]), static_cast<std::uint8_t>(h[5]),
                        static_cast<std::uint16_t>(h[4])};
                }
                if (keeper_slot <= 21u) {
                    cp_in->field.roster[keeper_slot] = {
                        static_cast<std::uint8_t>(h[19]), static_cast<std::uint8_t>(h[21]),
                        static_cast<std::uint16_t>(h[20])};
                }
                cp_in->field.context.side = side;
                cp_in->field.context.attack_action = 0u;
                cp_in->field.context.attack_subtype = static_cast<std::uint8_t>(h[6]);
                cp_in->field.context.comparison_content = selected->field_comparison;
                cp_in->field.ball_owner = atk_slot;
                cp_in->attack_situation = static_cast<std::uint8_t>(h[7]);
                cp_in->attack_random_first = static_cast<std::uint8_t>(h[8]);
                cp_in->attack_random_second = static_cast<std::uint8_t>(h[9]);
                cp_in->attack_carry = false;

                for (std::uint32_t i = 0u; i < n_defs; ++i) {
                    const auto did = static_cast<std::uint8_t>(defs[i][0]);
                    if (did <= 21u) {
                        cp_in->field.roster[did] = {
                            static_cast<std::uint8_t>(defs[i][1]), static_cast<std::uint8_t>(defs[i][3]),
                            static_cast<std::uint16_t>(defs[i][2])};
                    }
                    captain::FieldDefenseChoice ch{};
                    ch.player_id = did;
                    ch.action = static_cast<std::uint8_t>(defs[i][4]);
                    ch.situation = 0u;
                    ch.subtype = static_cast<std::uint8_t>(defs[i][5]);
                    ch.comparison.random_first = static_cast<std::uint8_t>(defs[i][6]);
                    ch.comparison.random_second = static_cast<std::uint8_t>(defs[i][7]);
                    cp_in->field.choices.push_back(ch);
                }

                const auto bx = static_cast<std::uint8_t>(h[11]);
                const auto by = static_cast<std::uint8_t>(h[12]);
                if (h[10] != 0u) {
                    cp_in->approach = captain::ShotApproachContext{
                        bx, by, static_cast<std::uint8_t>(h[13]), *selected->approach};
                }
                if (h[14] != 0u) {
                    cp_in->flight = captain::FlightContactBurst{
                        {{static_cast<std::uint8_t>(h[15]), static_cast<std::uint8_t>(h[16]),
                          static_cast<std::uint8_t>(h[17]), static_cast<std::uint8_t>(h[18])}},
                        *selected->flight};
                }
                if (h[31] != 0u) {
                    *rec_in = captain::BallRecoveryInput{};
                    rec_in->ball_x = bx;
                    rec_in->ball_y = by;
                    rec_in->ball_owner = atk_slot;
                    rec_in->opposing_player = n_defs > 0u ? static_cast<std::uint8_t>(defs[0][0]) : static_cast<std::uint8_t>(side ^ 11u);
                    rec_in->random_e2 = static_cast<std::uint8_t>(h[32]);
                    rec_in->players.fill({0u, 0u, true});
                    const auto same_cand = static_cast<std::uint8_t>(side + 4u);
                    const auto same_cand2 = static_cast<std::uint8_t>(side + 6u);
                    const auto opp_cand = static_cast<std::uint8_t>((side ^ 11u) + 5u);
                    const auto opp_cand2 = static_cast<std::uint8_t>((side ^ 11u) + 7u);
                    rec_in->players[same_cand < 11u ? same_cand - 1u : same_cand - 2u] = {bx, by, false};
                    rec_in->players[same_cand2 < 11u ? same_cand2 - 1u : same_cand2 - 2u] = {bx, by, false};
                    rec_in->players[opp_cand < 11u ? opp_cand - 1u : opp_cand - 2u] = {bx, by, false};
                    rec_in->players[opp_cand2 < 11u ? opp_cand2 - 1u : opp_cand2 - 2u] = {bx, by, false};
                    cp_in->field.recovery = *rec_in;
                }

                cp_in->keeper_action = static_cast<std::uint8_t>(h[22]);
                cp_in->keeper_subtype = static_cast<std::uint8_t>(h[23]);
                cp_in->keeper_energy_carry = false;
                auto& cont = cp_in->field.continuation;
                cont.keeper.roll.random_first = static_cast<std::uint8_t>(h[24]);
                cont.keeper.roll.random_second = static_cast<std::uint8_t>(h[25]);
                cont.keeper.roll.range = selected->keeper_range;
                cont.keeper.roll.offset = selected->keeper_offset;
                cont.keeper.roll.context = 3u;
                cont.keeper.roll.defender_slot = keeper_slot;
                cont.keeper.roll.subtype = cp_in->keeper_subtype;
                cont.keeper.stored_timer = static_cast<std::uint8_t>(h[26]);
                cont.keeper.stored_penalty = static_cast<std::uint8_t>(h[27]);
                cont.keeper.elapsed = static_cast<std::uint8_t>(h[28]);
                cont.keeper.thresholds = selected->keeper_thresholds;
                cont.outcome.opponent_team = static_cast<std::uint8_t>(h[29]);
                cont.outcome.story_state = static_cast<std::uint8_t>(h[30]);
                cont.outcome.ball_x = bx;
                cont.outcome.ball_y = by;
                cont.outcome.punch_intervals = selected->punch_intervals;

                *cp_res = captain::resolve_complete_prepared_shot(
                    *cp_in, selected->field_players, selected->attack, selected->defense,
                    selected->goalkeepers, selected->keeper);
                const unsigned rec_owner = cp_res->flow.field_outcome.recovery
                    ? static_cast<unsigned>(cp_res->flow.field_outcome.recovery->ball_owner) : 255u;
                const unsigned rec_side = cp_res->flow.field_outcome.recovery
                    ? static_cast<unsigned>(cp_res->flow.field_outcome.recovery->possession_side) : 255u;
                const unsigned route_u = cp_res->flow.continuation
                    ? static_cast<unsigned>(cp_res->flow.continuation->route) : 255u;
                const unsigned kc = cp_res->keeper ? 1u : 0u;
                const unsigned kb = cp_res->keeper ? cp_res->keeper->preparation.base_strength : 0u;
                const unsigned kcost = cp_res->keeper ? cp_res->keeper->energy.cost : 0u;
                const unsigned kstam = cp_res->keeper ? cp_res->keeper->energy.stamina : 0u;
                const unsigned kweak = (cp_res->keeper && cp_res->keeper->energy.weakened) ? 1u : 0u;
                const unsigned kres = (cp_res->flow.continuation && cp_res->flow.continuation->keeper)
                    ? cp_res->flow.continuation->keeper->result_code : 255u;
                const unsigned ev = (cp_res->flow.continuation && cp_res->flow.continuation->outcome)
                    ? static_cast<unsigned>(cp_res->flow.continuation->outcome->event) : 255u;
                const unsigned lg = (cp_res->flow.continuation && cp_res->flow.continuation->outcome)
                    ? cp_res->flow.continuation->outcome->left_goals : 0u;
                const unsigned rg = (cp_res->flow.continuation && cp_res->flow.continuation->outcome)
                    ? cp_res->flow.continuation->outcome->right_goals : 0u;
                const unsigned obx = (cp_res->flow.continuation && cp_res->flow.continuation->outcome)
                    ? cp_res->flow.continuation->outcome->ball_x : 0u;
                const unsigned oby = (cp_res->flow.continuation && cp_res->flow.continuation->outcome)
                    ? cp_res->flow.continuation->outcome->ball_y : 0u;
                const unsigned ktimer = (cp_res->flow.continuation && cp_res->flow.continuation->outcome)
                    ? cp_res->flow.continuation->outcome->keeper_timer : 0u;
                const unsigned kpen = (cp_res->flow.continuation && cp_res->flow.continuation->outcome)
                    ? cp_res->flow.continuation->outcome->keeper_penalty : 0u;
                const unsigned fl_rem = cp_res->flight ? cp_res->flight->remaining_power : 65535u;
                const unsigned fl_res = cp_res->flight ? cp_res->flight->result_code : 255u;
                const unsigned d0s = n_defs >= 1u ? cp_res->flow.field.roster[defs[0][0]].stamina : 0u;
                const unsigned d1s = n_defs >= 2u ? cp_res->flow.field.roster[defs[1][0]].stamina : 0u;
                const unsigned d2s = n_defs >= 3u ? cp_res->flow.field.roster[defs[2][0]].stamina : 0u;

                std::cout << static_cast<unsigned>(cp_res->attack.preparation.base_strength) << ' '
                          << static_cast<unsigned>(cp_res->attack.action_power.power) << ' '
                          << static_cast<unsigned>(cp_res->attack.energy.stamina) << ' '
                          << (cp_res->attack.energy.weakened ? 1u : 0u) << ' '
                          << static_cast<unsigned>(cp_res->attack.action_power.subtype) << ' '
                          << cp_res->flow.field.contacts.size() << ' '
                          << static_cast<unsigned>(cp_res->flow.field.result_code) << ' '
                          << static_cast<unsigned>(cp_res->flow.field.remaining_power) << ' '
                          << (cp_res->flow.field.stopped ? 1u : 0u) << ' '
                          << route_u << ' '
                          << rec_owner << ' '
                          << rec_side << ' '
                          << kc << ' ' << kb << ' ' << kcost << ' ' << kstam << ' ' << kweak << ' '
                          << kres << ' ' << ev << ' ' << lg << ' ' << rg << ' ' << obx << ' ' << oby << ' '
                          << ktimer << ' ' << kpen << ' ' << fl_rem << ' ' << fl_res << ' '
                          << d0s << ' ' << d1s << ' ' << d2s << '\n';
            } else if (cmd == "walldeflect") {
                std::array<std::uint32_t, 25> v{};
                std::string tok;
                for (std::size_t i = 0u; i < v.size(); ++i) {
                    const std::uint32_t max_val = (i == 4u || i == 8u || i == 17u) ? 65535u : 255u;
                    if (!(stream >> tok) || !number(tok, v[i]) || v[i] > max_val) return 1;
                }
                if (stream >> tok) return 1;
                const auto stage = static_cast<std::uint8_t>(v[0]);
                if (stage >= 34u) throw std::invalid_argument("Invalid stage");
                captain::select_classic_fixture_content_into(content, stage, *selected);
                if (!selected->boundary_foul_wall) return 2;

                const auto side = static_cast<std::uint8_t>(v[1]);
                const auto atk_slot = static_cast<std::uint8_t>(v[2]);
                const auto first = static_cast<std::uint8_t>(v[10]);
                const auto second = static_cast<std::uint8_t>(v[11]);
                const auto style = static_cast<std::uint8_t>(v[12]);
                const auto bx = static_cast<std::uint8_t>(v[13]);
                const auto by = static_cast<std::uint8_t>(v[14]);
                const auto wall_id = captain::select_foul_wall_defender(side, first);
                const captain::FieldPlayerRecord actor{
                    atk_slot, static_cast<std::uint8_t>(v[3]),
                    static_cast<std::uint8_t>(v[4] & 255u), static_cast<std::uint8_t>(v[4] >> 8u),
                    static_cast<std::uint8_t>(v[5])};
                const captain::FieldPlayerRecord wall{
                    wall_id, static_cast<std::uint8_t>(v[7]),
                    static_cast<std::uint8_t>(v[8] & 255u), static_cast<std::uint8_t>(v[8] >> 8u),
                    static_cast<std::uint8_t>(v[9])};
                const auto prep = captain::prepare_foul_wall(
                    actor, wall, side, first, second,
                    selected->field_players, selected->attack, selected->defense);
                const auto cmp = captain::compare_foul_wall(
                    {prep.attack.action_power.power, prep.defense.base_strength, side, first, second,
                     style, prep.attack.energy.weakened},
                    *selected->boundary_foul_wall);
                const auto rem_pw = cmp.result_code == 1u
                    ? captain::reduce_action_strength(prep.attack.action_power.power, cmp.loss)
                    : prep.attack.action_power.power;

                unsigned out_route = 255u, rec_owner = 255u, rec_side = 255u, bnd_kind = 255u;
                unsigned k_res = 255u, ev = 255u, bx_out = bx, by_out = by;
                if (cmp.result_code == 2u) {
                    const auto jit = captain::jitter_loose_ball(bx, by, static_cast<std::uint8_t>(v[15]), second);
                    bx_out = jit.x;
                    by_out = jit.y;
                    if (jit.inside_field) {
                        *rec_in = captain::BallRecoveryInput{};
                        rec_in->ball_x = jit.x;
                        rec_in->ball_y = jit.y;
                        rec_in->ball_owner = atk_slot;
                        rec_in->opposing_player = wall_id;
                        rec_in->random_e2 = static_cast<std::uint8_t>(v[15]);
                        rec_in->random_e3 = second;
                        rec_in->players.fill({0u, 0u, true});
                        const auto same_cand = static_cast<std::uint8_t>(side + 6u);
                        const auto opp_cand = static_cast<std::uint8_t>((side ^ 11u) + 7u);
                        rec_in->players[same_cand < 11u ? same_cand - 1u : same_cand - 2u] = {jit.x, jit.y, false};
                        rec_in->players[opp_cand < 11u ? opp_cand - 1u : opp_cand - 2u] = {jit.x, jit.y, false};
                        const auto dout = captain::resolve_defender_outcome(
                            {cmp.result_code, side, atk_slot, wall_id, 0u, *rec_in});
                        out_route = static_cast<unsigned>(dout.route);
                        rec_owner = dout.ball_owner;
                        rec_side = dout.possession_side;
                    } else {
                        out_route = 5u;
                        bnd_kind = (jit.x >= 48u && jit.x < 208u) ? 0u
                            : (((jit.x & 128u ? 11u : 0u) == side) ? 2u : 1u);
                    }
                } else {
                    const auto keeper_slot = static_cast<std::uint8_t>(side ^ 11u);
                    *pk_in = captain::PreparedKeeperInput{};
                    pk_in->player = {
                        keeper_slot, static_cast<std::uint8_t>(v[16]),
                        static_cast<std::uint8_t>(v[17] & 255u), static_cast<std::uint8_t>(v[17] >> 8u),
                        static_cast<std::uint8_t>(v[18])};
                    pk_in->side = side;
                    pk_in->defense_action = static_cast<std::uint8_t>(v[19]);
                    pk_in->defense_subtype = static_cast<std::uint8_t>(v[20]);
                    pk_in->attack_action = 0u;
                    pk_in->attack_subtype = static_cast<std::uint8_t>(v[6]);
                    pk_in->comparison.incoming_power = rem_pw;
                    pk_in->comparison.roll = {
                        0u, static_cast<std::uint8_t>(v[21]), static_cast<std::uint8_t>(v[22]),
                        selected->keeper_range, selected->keeper_offset, false, false, 3u,
                        keeper_slot, pk_in->defense_subtype};
                    pk_in->comparison.critical_threshold = 243u;
                    pk_in->comparison.thresholds = selected->keeper_thresholds;
                    const auto kp = captain::prepare_goalkeeper(*pk_in, selected->goalkeepers, selected->keeper);
                    k_res = kp.comparison.result_code;
                    const auto sout = captain::resolve_shot_outcome({
                        kp.comparison.result_code, side,
                        static_cast<std::uint8_t>(v[23]), static_cast<std::uint8_t>(v[24]),
                        static_cast<std::uint8_t>(v[6]), static_cast<std::uint8_t>(v[19]),
                        static_cast<std::uint8_t>(v[21]), static_cast<std::uint8_t>(v[22]),
                        0u, 0u, 0u, 0u, 0u, 0u, 0u, atk_slot, bx, by, 0u, 0u, 0u,
                        selected->punch_intervals});
                    ev = static_cast<unsigned>(sout.event);
                    bx_out = sout.ball_x;
                    by_out = sout.ball_y;
                }

                std::cout << static_cast<unsigned>(wall_id) << ' '
                          << static_cast<unsigned>(prep.attack.action_power.power) << ' '
                          << static_cast<unsigned>(prep.attack.energy.stamina) << ' '
                          << (prep.attack.energy.weakened ? 1u : 0u) << ' '
                          << static_cast<unsigned>(cmp.result_code) << ' '
                          << static_cast<unsigned>(cmp.loss) << ' '
                          << static_cast<unsigned>(rem_pw) << ' '
                          << out_route << ' ' << rec_owner << ' ' << rec_side << ' ' << bnd_kind << ' '
                          << k_res << ' ' << ev << ' ' << bx_out << ' ' << by_out << '\n';
            } else if (cmd == "keeperspecial") {
                std::array<std::uint32_t, 20> v{};
                std::string tok;
                for (std::size_t i = 0u; i < v.size(); ++i) {
                    const std::uint32_t max_val = (i == 3u || i == 8u) ? 65535u : 255u;
                    if (!(stream >> tok) || !number(tok, v[i]) || v[i] > max_val) return 1;
                }
                if (stream >> tok) return 1;
                const auto stage = static_cast<std::uint8_t>(v[0]);
                if (stage >= 34u) throw std::invalid_argument("Invalid stage");
                captain::select_classic_fixture_content_into(content, stage, *selected);

                const auto side = static_cast<std::uint8_t>(v[1]);
                const auto keeper_slot = static_cast<std::uint8_t>(side ^ 11u);
                const auto k_type = static_cast<std::uint8_t>(v[2]);
                const auto k_stam = static_cast<std::uint16_t>(v[3]);
                const auto k_lv = static_cast<std::uint8_t>(v[4]);
                const auto k_act = static_cast<std::uint8_t>(v[5]);
                const auto k_sub = static_cast<std::uint8_t>(v[6]);
                const auto atk_sub = static_cast<std::uint8_t>(v[7]);
                const auto in_pw = static_cast<std::uint16_t>(v[8]);
                const auto kr1 = static_cast<std::uint8_t>(v[9]);
                const auto kr2 = static_cast<std::uint8_t>(v[10]);

                *pk_in = captain::PreparedKeeperInput{};
                pk_in->player = {
                    keeper_slot, k_type, static_cast<std::uint8_t>(k_stam & 255u),
                    static_cast<std::uint8_t>(k_stam >> 8u), k_lv};
                pk_in->side = side;
                pk_in->defense_action = k_act;
                pk_in->defense_subtype = k_sub;
                pk_in->attack_action = 0u;
                pk_in->attack_subtype = atk_sub;
                pk_in->comparison.incoming_power = in_pw;
                pk_in->comparison.roll = {
                    0u, kr1, kr2, selected->keeper_range, selected->keeper_offset,
                    false, false, 3u, keeper_slot, k_sub};
                pk_in->comparison.critical_threshold = 243u;
                pk_in->comparison.stored_timer = static_cast<std::uint8_t>(v[11]);
                pk_in->comparison.elapsed = static_cast<std::uint8_t>(v[12]);
                pk_in->comparison.stored_penalty = static_cast<std::uint8_t>(v[13]);
                pk_in->comparison.thresholds = selected->keeper_thresholds;
                const auto kp = captain::prepare_goalkeeper(*pk_in, selected->goalkeepers, selected->keeper);

                const auto bx = static_cast<std::uint8_t>(v[18]);
                const auto by = static_cast<std::uint8_t>(v[19]);
                const auto atk_slot = static_cast<std::uint8_t>(side == 0u ? 10u : 20u);
                const auto sout = captain::resolve_shot_outcome({
                    kp.comparison.result_code, side,
                    static_cast<std::uint8_t>(v[14]), static_cast<std::uint8_t>(v[15]),
                    atk_sub, k_act, kr1, kr2, 0u,
                    static_cast<std::uint8_t>(v[11]), static_cast<std::uint8_t>(v[13]), 2u, 0u,
                    0u, 0u, atk_slot, bx, by, 1u, 0u, 0u, selected->punch_intervals});

                unsigned rec_owner = 255u, rec_side = 255u;
                if (sout.event == captain::ShotEvent::keeper_punch) {
                    *rec_in = captain::BallRecoveryInput{};
                    rec_in->ball_x = sout.ball_x;
                    rec_in->ball_y = sout.ball_y;
                    rec_in->ball_owner = atk_slot;
                    rec_in->opposing_player = keeper_slot;
                    rec_in->random_e2 = static_cast<std::uint8_t>(v[16]);
                    rec_in->random_e3 = static_cast<std::uint8_t>(v[17]);
                    rec_in->players.fill({0u, 0u, true});
                    rec_in->players[3] = {sout.ball_x, sout.ball_y, false};
                    rec_in->players[14] = {sout.ball_x, sout.ball_y, false};
                    const auto rec = captain::recover_ball(*rec_in);
                    rec_owner = rec.ball_owner;
                    rec_side = rec.possession_side;
                }

                // Atomic PhaseSessionState & CMJMATCH rejection check on invalid keeper handoff.
                bool atomic_ok = true;
                *session = captain::PhaseSessionState{};
                session->phase = captain::FieldSessionPhase::player_control;
                session->current.field.side = side;
                session->current.field.ball_owner = atk_slot;
                session->action = captain::ActionContext{};
                session->recovery = captain::RecoveryContext{};
                session->control = captain::ControlContext{};
                session->scheduling = captain::SchedulingContext{};
                const std::string before_s = serialize_phase_bytes(*session);
                *sess_copy = *session;
                try {
                    (void)captain::resolve_session_keeper_outcome(*sess_copy, {0u, 0u, 0u}, *selected);
                    atomic_ok = false;
                } catch (const std::invalid_argument&) {
                    atomic_ok = atomic_ok && bytes_memcmp_equal(serialize_phase_bytes(*sess_copy), before_s);
                }
                *rt_live = captain::MatchRuntimeState{};
                rt_live->mode = captain::MatchTimingMode::provisional_demo;
                rt_live->demo_rng = 77u + stage;
                rt_live->session = *session;
                const std::string before_m = serialize_match_bytes(*rt_live, pack_id);
                std::string bad_m = before_m;
                bad_m[bad_m.size() / 2u] ^= 0x3Cu;
                std::istringstream ibm(bad_m, std::ios::binary);
                *rt_copy = *rt_live;
                try {
                    *rt_copy = captain::load_match_save(ibm, pack_id);
                    atomic_ok = false;
                } catch (const std::exception&) {
                    atomic_ok = atomic_ok && bytes_memcmp_equal(serialize_match_bytes(*rt_copy, pack_id), before_m);
                }

                std::cout << static_cast<unsigned>(kp.preparation.skill_selector) << ' '
                          << static_cast<unsigned>(kp.preparation.base_strength) << ' '
                          << static_cast<unsigned>(kp.energy.cost) << ' '
                          << static_cast<unsigned>(kp.energy.stamina) << ' '
                          << (kp.energy.weakened ? 1u : 0u) << ' '
                          << static_cast<unsigned>(kp.comparison.base) << ' '
                          << static_cast<unsigned>(kp.comparison.strength) << ' '
                          << static_cast<unsigned>(kp.comparison.score) << ' '
                          << static_cast<unsigned>(kp.comparison.result_code) << ' '
                          << static_cast<unsigned>(kp.comparison.subtype) << ' '
                          << (kp.comparison.special ? 1u : 0u) << ' '
                          << static_cast<unsigned>(sout.event) << ' '
                          << static_cast<unsigned>(sout.result_code) << ' '
                          << static_cast<unsigned>(sout.possession_side) << ' '
                          << static_cast<unsigned>(sout.ball_owner) << ' '
                          << static_cast<unsigned>(sout.left_goals) << ' '
                          << static_cast<unsigned>(sout.right_goals) << ' '
                          << static_cast<unsigned>(sout.ball_x) << ' '
                          << static_cast<unsigned>(sout.ball_y) << ' '
                          << static_cast<unsigned>(sout.keeper_timer) << ' '
                          << static_cast<unsigned>(sout.keeper_penalty) << ' '
                          << rec_owner << ' ' << rec_side << ' '
                          << (atomic_ok ? 1u : 0u) << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::runtime_error&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_ai_defender_branching_batch(const captain::ShotContent& content, const char* /*pack_path*/) {
    if (!content.classic_fixtures || !content.goal_area_keeper_cells || !content.ai_field_choice ||
        !content.ai_area_choice || !content.ai_goal_area_choice || !content.ai_pass_defense ||
        !content.field_encounter_comparison || !content.world_step) {
        return 2;
    }
    auto selected = std::make_unique<captain::ShotContent>();
    auto def_in = std::make_unique<captain::DefenderSelectionInput>();
    auto fl_in = std::make_unique<captain::FlightDefenderSelectionInput>();
    auto mates10 = std::make_unique<std::array<std::array<std::uint8_t, 2>, 10>>();
    auto htypes10 = std::make_unique<std::array<std::uint8_t, 10>>();
    auto session = std::make_unique<captain::PhaseSessionState>();

    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "defselect") {
                std::uint32_t kind = 0u;
                std::string tok;
                if (!(stream >> tok) || !number(tok, kind)) return 1;
                if (kind == 0u) {
                    std::array<std::uint32_t, 64> v{};
                    if (!read_fields(stream, v, v.size())) return 1;
                    *def_in = captain::DefenderSelectionInput{};
                    def_in->possession_side = static_cast<std::uint8_t>(v[0]);
                    def_in->ball_x = static_cast<std::uint8_t>(v[1]);
                    def_in->ball_y = static_cast<std::uint8_t>(v[2]);
                    def_in->radius = static_cast<std::uint8_t>(v[3]);
                    for (std::size_t i = 0u; i < 20u; ++i) {
                        def_in->players[i] = {
                            static_cast<std::uint8_t>(v[4u + 3u * i]),
                            static_cast<std::uint8_t>(v[5u + 3u * i]),
                            v[6u + 3u * i] != 0u};
                    }
                    const auto sel = captain::select_field_defenders(*def_in);
                    std::cout << sel.size();
                    for (const auto id : sel) std::cout << ' ' << static_cast<unsigned>(id);
                    std::cout << '\n';
                } else if (kind == 1u) {
                    std::array<std::uint32_t, 6> v{};
                    if (!read_fields(stream, v, v.size())) return 1;
                    const bool gk_sel = captain::select_goal_area_keeper(
                        {static_cast<std::uint8_t>(v[0]), static_cast<std::uint8_t>(v[1]),
                         static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[3]),
                         static_cast<std::uint8_t>(v[4]), v[5] != 0u},
                        *content.goal_area_keeper_cells);
                    std::cout << (gk_sel ? 1u : 0u) << '\n';
                } else if (kind == 2u) {
                    std::array<std::uint32_t, 6> h{};
                    for (std::size_t i = 0u; i < 6u; ++i) {
                        if (!(stream >> tok) || !number(tok, h[i]) || h[i] > 255u) return 1;
                    }
                    const auto prior_cnt = h[5];
                    if (prior_cnt > 10u) return 1;
                    std::vector<std::uint8_t> prior;
                    prior.reserve(prior_cnt);
                    for (std::uint32_t i = 0u; i < prior_cnt; ++i) {
                        std::uint32_t pid = 0u;
                        if (!(stream >> tok) || !number(tok, pid) || pid > 255u) return 1;
                        prior.push_back(static_cast<std::uint8_t>(pid));
                    }
                    *fl_in = captain::FlightDefenderSelectionInput{};
                    fl_in->possession_side = static_cast<std::uint8_t>(h[0]);
                    fl_in->ball_cell = static_cast<std::uint8_t>(h[1]);
                    fl_in->random_first = static_cast<std::uint8_t>(h[2]);
                    fl_in->random_second = static_cast<std::uint8_t>(h[3]);
                    fl_in->threshold = static_cast<std::uint8_t>(h[4]);
                    for (std::size_t i = 0u; i < 20u; ++i) {
                        std::array<std::uint32_t, 3> p{};
                        for (std::size_t j = 0u; j < 3u; ++j) {
                            if (!(stream >> tok) || !number(tok, p[j]) || p[j] > 255u) return 1;
                        }
                        fl_in->players[i] = {
                            static_cast<std::uint8_t>(p[0]),
                            static_cast<std::uint8_t>(p[1]),
                            p[2] != 0u};
                    }
                    if (stream >> tok) return 1;
                    const auto out = captain::accumulate_flight_defenders(*fl_in, prior);
                    std::cout << out.size();
                    for (const auto id : out) std::cout << ' ' << static_cast<unsigned>(id);
                    std::cout << '\n';
                } else {
                    return 1;
                }
            } else if (cmd == "aibranch34") {
                std::array<std::uint32_t, 39> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                const auto stage = static_cast<std::uint8_t>(v[0]);
                if (stage >= 34u) throw std::invalid_argument("Invalid stage");
                captain::select_classic_fixture_content_into(content, stage, *selected);
                if (!selected->ai_field_choice || !selected->ai_area_choice ||
                    !selected->ai_goal_area_choice || !selected->ai_pass_defense) {
                    return 2;
                }
                const auto carrier = static_cast<std::uint8_t>(v[1]);
                const auto flags = static_cast<std::uint8_t>(v[2]);
                const auto alt = static_cast<std::uint8_t>(v[3]);
                const auto bx = static_cast<std::uint8_t>(v[4]);
                const auto by = static_cast<std::uint8_t>(v[5]);
                const auto r1 = static_cast<std::uint8_t>(v[6]);
                const auto r2 = static_cast<std::uint8_t>(v[7]);
                const auto variant = static_cast<std::uint8_t>(v[8]);
                for (std::size_t i = 0u; i < 10u; ++i) {
                    (*mates10)[i] = {static_cast<std::uint8_t>(v[9u + 2u * i]),
                                     static_cast<std::uint8_t>(v[10u + 2u * i])};
                    (*htypes10)[i] = static_cast<std::uint8_t>(v[29u + i]);
                }

                unsigned f_cat = 255u, f_row = 255u, f_cand = 255u;
                try {
                    const auto fc = captain::choose_generic_ai_field_candidate(
                        carrier, flags, alt, bx, by, r1, selected->field_players, *selected->ai_field_choice);
                    f_cat = fc.category;
                    f_row = fc.row;
                    f_cand = fc.candidate;
                } catch (const std::invalid_argument&) {}

                unsigned fp_act = 255u, fp_sub = 255u, fp_rec = 255u, fp_cell = 255u;
                try {
                    const auto fp = captain::plan_generic_ai_field_pass(
                        carrier, flags, alt, bx, by, r1, r2, *mates10,
                        selected->field_players, *selected->ai_field_choice, *selected->ai_area_choice);
                    fp_act = fp.action;
                    fp_sub = fp.subtype;
                    fp_rec = fp.recipient ? static_cast<unsigned>(*fp.recipient) : 255u;
                    fp_cell = fp.cell ? static_cast<unsigned>(*fp.cell) : 255u;
                } catch (const std::invalid_argument&) {}

                const auto o2 = captain::choose_ordinary_one_two_recipient(carrier, bx, by, *mates10);

                unsigned g_cat = 255u, g_row = 255u, g_cand = 255u;
                try {
                    const auto gc = captain::choose_generic_goal_area_candidate(
                        carrier, flags, alt, bx, by, r1, selected->field_players,
                        *selected->ai_goal_area_choice, *selected->ai_area_choice);
                    g_cat = gc.category;
                    g_row = gc.row;
                    g_cand = gc.candidate;
                } catch (const std::invalid_argument&) {}

                unsigned gp_act = 255u, gp_sub = 255u, gp_rec = 255u, gp_cell = 255u;
                try {
                    const auto gp = captain::plan_generic_goal_area_pass(
                        carrier, flags, alt, bx, by, r1, r2, variant, *mates10,
                        selected->field_players, *selected->ai_goal_area_choice, *selected->ai_area_choice);
                    gp_act = gp.action;
                    gp_sub = gp.subtype;
                    gp_rec = gp.recipient ? static_cast<unsigned>(*gp.recipient) : 255u;
                    gp_cell = gp.cell ? static_cast<unsigned>(*gp.cell) : 255u;
                } catch (const std::invalid_argument&) {}

                unsigned pd_act = 255u, gsd_act = 255u, gpd_act = 255u;
                try {
                    pd_act = captain::choose_generic_ai_pass_defense(
                        carrier, flags, alt, bx, by, r1, variant, *htypes10,
                        selected->field_players, *selected->ai_pass_defense);
                } catch (const std::invalid_argument&) {}
                try {
                    gsd_act = captain::choose_generic_ai_goal_area_shot_defense(
                        carrier, flags, alt, bx, by, r1, selected->field_players,
                        *selected->ai_area_choice, *selected->ai_pass_defense);
                } catch (const std::invalid_argument&) {}
                try {
                    gpd_act = captain::choose_generic_ai_goal_area_pass_defense(
                        carrier, flags, alt, bx, by, r1, selected->field_players,
                        *selected->ai_area_choice, *selected->ai_pass_defense);
                } catch (const std::invalid_argument&) {}

                std::cout << f_cat << ' ' << f_row << ' ' << f_cand << ' '
                          << fp_act << ' ' << fp_sub << ' ' << fp_rec << ' ' << fp_cell << ' '
                          << (o2 ? static_cast<unsigned>(*o2) : 255u) << ' '
                          << g_cat << ' ' << g_row << ' ' << g_cand << ' '
                          << gp_act << ' ' << gp_sub << ' ' << gp_rec << ' ' << gp_cell << ' '
                          << pd_act << ' ' << gsd_act << ' ' << gpd_act << '\n';
            } else if (cmd == "staminaduel34") {
                std::array<std::uint32_t, 18> v{};
                std::string tok;
                for (std::size_t i = 0u; i < v.size(); ++i) {
                    const std::uint32_t max_val = (i == 3u || i == 11u) ? 65535u : 255u;
                    if (!(stream >> tok) || !number(tok, v[i]) || v[i] > max_val) return 1;
                }
                if (stream >> tok) return 1;
                const auto stage = static_cast<std::uint8_t>(v[0]);
                if (stage >= 34u) throw std::invalid_argument("Invalid stage");
                captain::select_classic_fixture_content_into(content, stage, *selected);

                const auto atk_slot = static_cast<std::uint8_t>(v[1]);
                const auto atk_type = static_cast<std::uint8_t>(v[2]);
                const auto atk_stam = static_cast<std::uint16_t>(v[3]);
                const auto atk_lv = static_cast<std::uint8_t>(v[4]);
                const auto side = static_cast<std::uint8_t>(v[5]);
                const auto atk_act = static_cast<std::uint8_t>(v[6]);
                const auto atk_sub = static_cast<std::uint8_t>(v[7]);
                const auto bv = static_cast<std::uint8_t>(v[8]);
                const auto def_slot = static_cast<std::uint8_t>(v[9]);
                const auto def_type = static_cast<std::uint8_t>(v[10]);
                const auto def_stam = static_cast<std::uint16_t>(v[11]);
                const auto def_lv = static_cast<std::uint8_t>(v[12]);
                const auto def_act = static_cast<std::uint8_t>(v[13]);
                const auto def_sub = static_cast<std::uint8_t>(v[14]);
                const auto r1 = static_cast<std::uint8_t>(v[15]);
                const auto r2 = static_cast<std::uint8_t>(v[16]);
                const auto ecycle = static_cast<std::uint8_t>(v[17]);

                if ((side != 0u && side != 11u) || atk_slot == 0u || atk_slot == 11u || atk_slot > 21u ||
                    def_slot == 0u || def_slot == 11u || def_slot > 21u || atk_act > 3u || def_act > 2u) {
                    throw std::invalid_argument("Invalid duel slot/action");
                }

                // Control-tick stamina regen (+1 Misugi / +2 others) & carrier dribble drain (-5 Misugi / -3 others)
                *session = captain::PhaseSessionState{};
                session->phase = captain::FieldSessionPhase::control_clock_pending;
                session->current.clock = {180u, 0u, 0u, 0u, 0u};
                session->current.field.side = 0u;
                session->current.field.ball_owner = atk_slot < 11u ? atk_slot : std::uint8_t{10u};
                session->current.field.ball_x = 128u;
                session->current.field.ball_y = 124u;
                session->current.field.ball_cell = captain::field_cell_at(128u, 124u);
                session->current.field.random_first = r1;
                session->current.field.random_second = r2;
                for (auto& p : session->current.field.roster) p = {4u, 10u, 200u};
                session->current.field.roster[0] = {33u, 10u, 200u};
                session->current.field.roster[11] = {34u, 10u, 200u};
                const auto owner_slot = session->current.field.ball_owner;
                const auto mate_slot = static_cast<std::uint8_t>(owner_slot == 1u ? 2u : 1u);
                session->current.field.roster[owner_slot] = {atk_type, atk_lv, atk_stam};
                session->current.field.roster[mate_slot] = {32u, atk_lv, atk_stam};
                session->action = captain::ActionContext{};
                session->recovery = captain::RecoveryContext{};
                session->control = captain::ControlContext{};
                session->control->controlled_player = 1u;
                session->scheduling = captain::SchedulingContext{};
                session->scheduling->energy_cycle = ecycle;
                session->experience = captain::ExperienceState{};
                const auto tick_res = captain::advance_control_tick(
                    *session, selected->field_players, selected->goalkeepers, *selected->world_step);
                const unsigned tick_owner_stam = tick_res.state.current.field.roster[owner_slot].stamina;
                const unsigned tick_mate_stam = tick_res.state.current.field.roster[mate_slot].stamina;

                // Duel energy + power + encounter comparison
                const captain::FieldPlayerRecord atk_rec{
                    atk_slot, atk_type, static_cast<std::uint8_t>(atk_stam & 255u),
                    static_cast<std::uint8_t>(atk_stam >> 8u), atk_lv};
                const auto atk = captain::prepare_attacking_action(
                    {atk_rec, atk_act, bv, atk_sub, side, 1u, r1, r2, false},
                    selected->field_players, selected->attack);

                const captain::FieldPlayerRecord def_rec{
                    def_slot, def_type, static_cast<std::uint8_t>(def_stam & 255u),
                    static_cast<std::uint8_t>(def_stam >> 8u), def_lv};
                const auto def_prep = captain::prepare_profiled_field_defender(
                    def_rec, selected->field_players, def_act, bv, def_sub, selected->defense);
                const auto def_en = captain::calculate_energy({
                    def_stam, def_prep.stamina_cost, def_type,
                    static_cast<std::uint8_t>(def_slot < 11u ? 0u : 11u),
                    atk_act, atk_sub, false, false});
                const auto cmp = captain::calculate_defender_contact(
                    captain::configure_field_encounter_comparison(
                        {atk.action_power.power, def_prep.base_strength, r1, r2, 0u, 0u,
                         def_en.weakened, false, 0u, def_slot, def_sub, {}},
                        atk_act, def_act, def_slot, *selected->field_encounter_comparison));

                std::cout << tick_owner_stam << ' '
                          << tick_mate_stam << ' '
                          << static_cast<unsigned>(atk.preparation.base_strength) << ' '
                          << static_cast<unsigned>(atk.energy.cost) << ' '
                          << static_cast<unsigned>(atk.energy.stamina) << ' '
                          << (atk.energy.weakened ? 1u : 0u) << ' '
                          << static_cast<unsigned>(atk.action_power.power) << ' '
                          << static_cast<unsigned>(def_prep.base_strength) << ' '
                          << static_cast<unsigned>(def_en.cost) << ' '
                          << static_cast<unsigned>(def_en.stamina) << ' '
                          << (def_en.weakened ? 1u : 0u) << ' '
                          << static_cast<unsigned>(cmp.strength) << ' '
                          << static_cast<unsigned>(cmp.loss) << ' '
                          << static_cast<unsigned>(cmp.score) << ' '
                          << static_cast<unsigned>(cmp.result_code) << ' '
                          << static_cast<unsigned>(cmp.incoming_power) << ' '
                          << (cmp.special ? 1u : 0u) << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::runtime_error&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_campaign_full_loop_batch(const captain::ShotContent& content, const char* pack_path) {
    if (!content.world_step || !content.classic_progression || !content.classic_fixtures ||
        !content.classic_result_routes || !content.experience || !content.goal_foul) {
        return 2;
    }
    const auto pack_id = captain::match_content_identity(pack_path, std::nullopt, std::nullopt);
    auto selected = std::make_unique<captain::ShotContent>();
    auto stage_def = std::make_unique<captain::ClassicStageDefinition>();
    auto camp = std::make_unique<captain::ClassicCampaignState>();
    auto flow = std::make_unique<captain::ClassicMatchFlowState>();
    auto flow_copy = std::make_unique<captain::ClassicMatchFlowState>();
    auto session = std::make_unique<captain::PhaseSessionState>();
    auto sess_reload = std::make_unique<captain::PhaseSessionState>();
    auto rt_live = std::make_unique<captain::MatchRuntimeState>();
    auto rt_reload = std::make_unique<captain::MatchRuntimeState>();
    auto cont_state = std::make_unique<captain::ClassicOriginalCampaignContinueState>();
    auto cont_copy = std::make_unique<captain::ClassicOriginalCampaignContinueState>();
    auto slots = std::make_unique<captain::agy::CampaignSaveSlots>();
    auto slots_reload = std::make_unique<captain::agy::CampaignSaveSlots>();
    auto match_content = std::make_unique<captain::MatchContent>();
    match_content->data = content;

    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "stageflow") {
                std::array<std::uint32_t, 13> v{};
                {
                    std::string tok;
                    for (std::size_t i = 0u; i < v.size(); ++i) {
                        if (!(stream >> tok) || !number(tok, v[i]) || v[i] > 255u) return 1;
                    }
                }
                const auto stage = static_cast<std::uint8_t>(v[0]);
                const auto open_side = static_cast<std::uint8_t>(v[1]);
                const auto h1 = static_cast<std::uint8_t>(v[2]);
                const auto a1 = static_cast<std::uint8_t>(v[3]);
                const auto h2 = static_cast<std::uint8_t>(v[4]);
                const auto a2 = static_cast<std::uint8_t>(v[5]);
                const auto et1h = static_cast<std::uint8_t>(v[6]);
                const auto et1a = static_cast<std::uint8_t>(v[7]);
                const auto et2h = static_cast<std::uint8_t>(v[8]);
                const auto et2a = static_cast<std::uint8_t>(v[9]);
                const auto pk_rand = static_cast<std::uint8_t>(v[10]);
                const auto first_kicker = static_cast<std::uint8_t>(v[11]);
                const auto num_kicks = v[12];
                if (num_kicks > 16u) return 1;
                std::vector<std::array<std::uint32_t, 3>> kicks(num_kicks);
                for (std::uint32_t k = 0u; k < num_kicks; ++k) {
                    std::string tok;
                    for (std::size_t j = 0u; j < 3u; ++j) {
                        if (!(stream >> tok) || !number(tok, kicks[k][j]) || kicks[k][j] > 255u) return 1;
                    }
                }
                {
                    std::string extra;
                    if (stream >> extra) return 1;
                }

                if (stage >= 34u) throw std::invalid_argument("Invalid stage");
                captain::select_classic_fixture_content_into(content, stage, *selected);
                const auto team = static_cast<std::uint8_t>(stage + 3u);
                const auto half_clock = captain::classic_regulation_half_clock(team);

                *camp = captain::ClassicCampaignState{};
                camp->current_stage = stage;
                *stage_def = captain::ClassicStageDefinition{};
                stage_def->stage = stage;
                stage_def->campaign = content.classic_progression->campaign_by_stage[stage];
                stage_def->opponent_team = team;
                for (std::size_t i = 0u; i < 11u; ++i) {
                    stage_def->away_lineup[i] = {static_cast<std::uint8_t>(i == 0u ? 19u : 5u), 5u, std::nullopt};
                }
                const auto fix_spec = captain::build_classic_campaign_fixture(*camp, *stage_def, open_side);
                *session = captain::create_classic_match_session(
                    fix_spec, selected->field_players, selected->goalkeepers, *selected->world_step);

                captain::ClassicOriginalPeriodContext orig{stage, team, open_side, pk_rand};
                *flow = captain::begin_classic_match_flow(orig);

                bool atomic_ok = true;
                // Atomic check 1: cannot start next period or penalties while playing.
                *flow_copy = *flow;
                try {
                    (void)captain::start_classic_flow_next_period(*flow);
                    atomic_ok = false;
                } catch (const std::invalid_argument&) {
                    atomic_ok = atomic_ok && (flow->stage == flow_copy->stage && flow->period == flow_copy->period);
                }

                // 1H goals and end of 1H -> HT interval.
                for (std::uint8_t g = 0u; g < h1; ++g) *flow = captain::record_classic_flow_goal(*flow, 0u);
                for (std::uint8_t g = 0u; g < a1; ++g) *flow = captain::record_classic_flow_goal(*flow, 11u);
                *flow = captain::end_classic_flow_period(*flow);
                const unsigned after_1h_stage = static_cast<unsigned>(flow->stage);

                // Atomic check 2: cannot record goals while in interval.
                *flow_copy = *flow;
                try {
                    (void)captain::record_classic_flow_goal(*flow, 0u);
                    atomic_ok = false;
                } catch (const std::invalid_argument&) {
                    atomic_ok = atomic_ok && (flow->stage == flow_copy->stage &&
                        flow->home_goals == flow_copy->home_goals && flow->away_goals == flow_copy->away_goals);
                }

                // HT -> 2H goals and end of 2H.
                *flow = captain::start_classic_flow_next_period(*flow);
                for (std::uint8_t g = h1; g < h2; ++g) *flow = captain::record_classic_flow_goal(*flow, 0u);
                for (std::uint8_t g = a1; g < a2; ++g) *flow = captain::record_classic_flow_goal(*flow, 11u);
                *flow = captain::end_classic_flow_period(*flow);
                const unsigned after_2h_stage = static_cast<unsigned>(flow->stage);
                const unsigned after_2h_period = static_cast<unsigned>(
                    (flow->last_resolution && flow->last_resolution->next_period)
                        ? static_cast<unsigned>(*flow->last_resolution->next_period) : 255u);

                unsigned et1_reached = 0u, et2_reached = 0u, pk_reached = 0u, pk_winner = 255u;
                if (flow->stage == captain::ClassicMatchFlowStage::interval &&
                    flow->last_resolution && flow->last_resolution->next_period == captain::ClassicMatchPeriod::extra_first_half) {
                    et1_reached = 1u;
                    *flow = captain::start_classic_flow_next_period(*flow);
                    for (std::uint8_t g = h2; g < et1h; ++g) *flow = captain::record_classic_flow_goal(*flow, 0u);
                    for (std::uint8_t g = a2; g < et1a; ++g) *flow = captain::record_classic_flow_goal(*flow, 11u);
                    *flow = captain::end_classic_flow_period(*flow);
                }
                if (flow->stage == captain::ClassicMatchFlowStage::interval &&
                    flow->last_resolution && flow->last_resolution->next_period == captain::ClassicMatchPeriod::extra_second_half) {
                    et2_reached = 1u;
                    *flow = captain::start_classic_flow_next_period(*flow);
                    for (std::uint8_t g = et1h; g < et2h; ++g) *flow = captain::record_classic_flow_goal(*flow, 0u);
                    for (std::uint8_t g = et1a; g < et2a; ++g) *flow = captain::record_classic_flow_goal(*flow, 11u);
                    *flow = captain::end_classic_flow_period(*flow);
                }
                if (flow->stage == captain::ClassicMatchFlowStage::penalties) {
                    pk_reached = 1u;
                    const captain::ClassicPenaltyOrder order{};
                    // Atomic check 3: mismatched first kicker throws cleanly without mutating flow.
                    *flow_copy = *flow;
                    try {
                        (void)captain::begin_classic_flow_penalties(
                            *flow, order, static_cast<std::uint8_t>(first_kicker ^ 11u));
                        atomic_ok = false;
                    } catch (const std::invalid_argument&) {
                        atomic_ok = atomic_ok && (flow->stage == flow_copy->stage && !flow->penalties);
                    }
                    *flow = captain::begin_classic_flow_penalties(*flow, order, first_kicker);
                    for (std::uint32_t k = 0u; k < num_kicks && flow->stage == captain::ClassicMatchFlowStage::penalties; ++k) {
                        *flow = captain::record_classic_flow_penalty(
                            *flow,
                            static_cast<captain::ClassicPenaltyDirection>(kicks[k][0]),
                            static_cast<captain::ClassicPenaltyDirection>(kicks[k][1]),
                            kicks[k][2] != 0u);
                    }
                    if (flow->penalties && flow->penalties->tally.winner) {
                        pk_winner = (*flow->penalties->tally.winner == captain::ClassicMatchOutcome::home_win) ? 0u : 11u;
                    }
                }
                if (flow->stage == captain::ClassicMatchFlowStage::finished) {
                    // Atomic check 4: cannot record kick/goal after finished.
                    *flow_copy = *flow;
                    try {
                        (void)captain::record_classic_flow_goal(*flow, 0u);
                        atomic_ok = false;
                    } catch (const std::invalid_argument&) {
                        atomic_ok = atomic_ok && (flow->stage == flow_copy->stage &&
                            flow->result_route == flow_copy->result_route);
                    }
                }

                // Live MatchRuntimeState 1H -> HT period transition + CMJSESSION/CMJMATCH roundtrip & atomic corruptions.
                *rt_live = captain::MatchRuntimeState{};
                rt_live->mode = captain::MatchTimingMode::provisional_demo;
                rt_live->demo_rng = static_cast<std::uint32_t>(stage + 101u);
                rt_live->session = *session;
                rt_live->ball_fraction = captain::MatchBallFraction{0u, 0u};
                rt_live->session.experience->totals[10] &= 255u;
                rt_live->session.score = captain::MatchScoreContext{h1, a1, 0u};
                rt_live->session.current.clock = {0u, 0u, 0u, 0u, 0u};
                rt_live->session.current.field.side = 0u;
                rt_live->session.current.field.ball_owner = 1u;
                rt_live->session.current.field.ball_x = 120u;
                rt_live->session.current.field.ball_y = 140u;
                rt_live->session.current.field.ball_cell = captain::field_cell_at(120u, 140u);
                rt_live->session.current.field.elapsed = 1u;
                rt_live->session.lifecycle = captain::ClassicMatchLifecycleContext{};
                rt_live->session.lifecycle->stage = captain::ClassicMatchLifecycleStage::timed_match;
                rt_live->session.lifecycle->period27 = std::uint8_t{0};
                rt_live->session.lifecycle->opening44f = open_side;
                rt_live->session.lifecycle->opponent2b = team;
                rt_live->session.phase = captain::FieldSessionPhase::period_end;
                rt_live->random_memory.bytes[0xe4] = stage;
                rt_live->random_memory.known[0xe4] = true;
                captain::project_field_random_memory(rt_live->session.current.field, rt_live->random_memory);
                captain::validate_match_runtime(*rt_live);

                captain::ClassicPeriodSessionInput pt{};
                pt.finished_period = captain::ClassicMatchPeriod::first_half;
                pt.original = orig;
                pt.original.penalty_start_random.reset();
                pt.captured_score = captain::MatchScoreContext{h1, a1, 0u};
                pt.kickoff_display_travel = std::uint16_t{0x0400u};
                pt.captured_special_flags = std::uint8_t{0};
                match_content->data = *selected;
                match_content->period_transition = pt;

                // Step period_end -> observed_period_display -> observed_period_dispatch -> observed_interval_stamina.
                for (int s = 0; s < 6 && rt_live->session.phase != captain::FieldSessionPhase::observed_interval_stamina; ++s) {
                    const auto ph = rt_live->session.phase;
                    const bool ack = (ph == captain::FieldSessionPhase::observed_period_display ||
                                      ph == captain::FieldSessionPhase::observed_period_dispatch);
                    auto res = std::make_unique<captain::MatchStepResult>(captain::step_match(
                        *rt_live,
                        {ack ? captain::MatchInputKind::presentation_complete : captain::MatchInputKind::tick,
                         rt_live->last_sequence + 1u, 0u, 0u, captain::MatchAction::none, std::nullopt},
                        *match_content));
                    if (res->unsupported) {
                        break;
                    }
                    *rt_live = std::move(res->state);
                }

                const std::string raw_m = serialize_match_bytes(*rt_live, pack_id);
                const std::string raw_s = serialize_phase_bytes(rt_live->session);
                bool cmj_ok = (rt_live->session.phase == captain::FieldSessionPhase::observed_interval_stamina);
                {
                    std::istringstream im(raw_m, std::ios::binary);
                    *rt_reload = captain::load_match_save(im, pack_id);
                    std::istringstream is(raw_s, std::ios::binary);
                    *sess_reload = captain::load_phase_session(is);
                    cmj_ok = cmj_ok && bytes_memcmp_equal(serialize_match_bytes(*rt_reload, pack_id), raw_m) &&
                             bytes_memcmp_equal(serialize_phase_bytes(*sess_reload), raw_s);
                }
                // Atomic corrupt save / wrong-sequence rejections preserve byte equality.
                {
                    std::string bad_m = raw_m;
                    bad_m[bad_m.size() / 2u] ^= 0x5Au;
                    std::istringstream ibm(bad_m, std::ios::binary);
                    try {
                        *rt_reload = captain::load_match_save(ibm, pack_id);
                        atomic_ok = false;
                    } catch (const std::exception&) {
                        atomic_ok = atomic_ok && bytes_memcmp_equal(serialize_match_bytes(*rt_reload, pack_id), raw_m);
                    }
                    std::string bad_s = raw_s;
                    bad_s[0] ^= 0xFFu;
                    std::istringstream ibs(bad_s, std::ios::binary);
                    try {
                        *sess_reload = captain::load_phase_session(ibs);
                        atomic_ok = false;
                    } catch (const std::exception&) {
                        atomic_ok = atomic_ok && bytes_memcmp_equal(serialize_phase_bytes(*sess_reload), raw_s);
                    }
                    // Atomic invalid transition_classic_period_session on wrong phase.
                    *sess_reload = *session;
                    sess_reload->current.field.side = 0u;
                    sess_reload->current.field.ball_owner = 1u;
                    sess_reload->current.field.ball_x = 120u;
                    sess_reload->current.field.ball_y = 140u;
                    sess_reload->current.field.ball_cell = captain::field_cell_at(120u, 140u);
                    sess_reload->phase = captain::FieldSessionPhase::control_ready;
                    const std::string ctrl_before = serialize_phase_bytes(*sess_reload);
                    try {
                        (void)captain::transition_classic_period_session(
                            *sess_reload, captain::ClassicPeriodEvent::tick, pt,
                            selected->field_players, selected->goalkeepers, &*selected->world_step);
                        atomic_ok = false;
                    } catch (const std::invalid_argument&) {
                        atomic_ok = atomic_ok && bytes_memcmp_equal(serialize_phase_bytes(*sess_reload), ctrl_before);
                    }
                }

                const unsigned final_stage = static_cast<unsigned>(flow->stage);
                const unsigned final_route = flow->result_route ? static_cast<unsigned>(*flow->result_route) : 255u;
                std::cout << half_clock << ' '
                          << after_1h_stage << ' '
                          << after_2h_stage << ' '
                          << after_2h_period << ' '
                          << et1_reached << ' '
                          << et2_reached << ' '
                          << pk_reached << ' '
                          << pk_winner << ' '
                          << final_stage << ' '
                          << final_route << ' '
                          << static_cast<unsigned>(flow->home_goals) << ' '
                          << static_cast<unsigned>(flow->away_goals) << ' '
                          << (cmj_ok ? 1u : 0u) << ' '
                          << (atomic_ok ? 1u : 0u) << '\n';
            } else if (cmd == "campaignchain") {
                std::string pwd_path;
                std::uint32_t e1 = 0u, e2 = 0u, nsteps = 0u;
                {
                    std::string tok1, tok2, tok3;
                    if (!(stream >> pwd_path >> tok1 >> tok2 >> tok3) ||
                        !number(tok1, e1) || e1 > 255u ||
                        !number(tok2, e2) || e2 > 255u ||
                        !number(tok3, nsteps) || nsteps == 0u || nsteps > 12u) {
                        return 1;
                    }
                }
                std::ifstream pf(pwd_path, std::ios::binary);
                if (!pf) return 2;
                const auto pwd_content = captain::read_classic_original_password_content(pf);

                struct ChainStep { std::uint8_t stage, route, misugi44d; std::uint16_t stam32; };
                std::vector<ChainStep> steps(nsteps);
                for (std::uint32_t i = 0u; i < nsteps; ++i) {
                    std::array<std::uint32_t, 4> sv{};
                    std::string tok;
                    for (std::size_t j = 0u; j < 4u; ++j) {
                        if (!(stream >> tok) || !number(tok, sv[j]) || sv[j] > (j == 3u ? 65535u : 255u)) return 1;
                    }
                    steps[i] = {static_cast<std::uint8_t>(sv[0]), static_cast<std::uint8_t>(sv[1]),
                                static_cast<std::uint8_t>(sv[2]), static_cast<std::uint16_t>(sv[3])};
                }
                {
                    std::string extra;
                    if (stream >> extra) return 1;
                }

                *camp = captain::ClassicCampaignState{};
                camp->current_stage = steps[0].stage;
                *slots = captain::agy::CampaignSaveSlots{};

                for (std::uint32_t i = 0u; i < nsteps; ++i) {
                    const auto st = steps[i].stage;
                    const auto rt = static_cast<captain::ClassicResultRoute>(steps[i].route);
                    if (st >= 34u || steps[i].route > 3u) throw std::invalid_argument("Invalid chain step");
                    if (camp->current_stage != st) return 1;
                    captain::select_classic_fixture_content_into(content, st, *selected);

                    *stage_def = captain::ClassicStageDefinition{};
                    stage_def->stage = st;
                    stage_def->campaign = content.classic_progression->campaign_by_stage[st];
                    stage_def->opponent_team = static_cast<std::uint8_t>(st + 3u);
                    for (std::size_t k = 0u; k < 11u; ++k) {
                        stage_def->away_lineup[k] = {static_cast<std::uint8_t>(k == 0u ? 19u : 5u), 5u, std::nullopt};
                    }
                    const auto fix_spec = captain::build_classic_campaign_fixture(*camp, *stage_def, 0u);
                    *session = captain::create_classic_match_session(
                        fix_spec, selected->field_players, selected->goalkeepers, *selected->world_step);

                    session->phase = captain::FieldSessionPhase::match_result_pending;
                    session->current.clock = {};
                    session->experience->totals[10] &= 255u;
                    const std::uint8_t hg = (rt == captain::ClassicResultRoute::home_win_scene) ? 3u
                        : (rt == captain::ClassicResultRoute::loss_scene ? 1u : 2u);
                    const std::uint8_t ag = (rt == captain::ClassicResultRoute::home_win_scene) ? 1u
                        : (rt == captain::ClassicResultRoute::loss_scene ? 3u : 2u);
                    const std::uint8_t per27 = (rt == captain::ClassicResultRoute::replay_after_draw ||
                                                rt == captain::ClassicResultRoute::advance_after_draw) ? 3u : 1u;
                    session->score = captain::MatchScoreContext{hg, ag, 199u};
                    session->experience->campaign = stage_def->campaign;
                    session->experience->opponent_stage = static_cast<std::uint8_t>(
                        st + (rt == captain::ClassicResultRoute::advance_after_draw ? 1u : 0u));
                    session->current.field.side = 0u;
                    session->current.field.ball_owner = 1u;
                    session->current.field.ball_x = 120u;
                    session->current.field.ball_y = 140u;
                    session->current.field.ball_cell = captain::field_cell_at(120u, 140u);
                    session->lifecycle = captain::ClassicMatchLifecycleContext{};
                    session->lifecycle->stage = captain::ClassicMatchLifecycleStage::result_pending;
                    session->lifecycle->period27 = per27;
                    session->lifecycle->opening44f = std::uint8_t{0};
                    session->lifecycle->opponent2b = static_cast<std::uint8_t>(st + 3u);
                    session->lifecycle->dispatch = captain::ClassicPeriodDispatchContext{
                        per27, st, static_cast<std::uint8_t>(st + 3u), 0u, {hg, ag}};
                    session->campaign = captain::ClassicCampaignSessionContext{};
                    auto& cctx = *session->campaign;
                    cctx.misugi44d = steps[i].misugi44d;
                    cctx.reserves = std::array<captain::FieldPlayerState, 10>{};
                    for (auto& rp : *cctx.reserves) rp = {4u, 20u, 100u};
                    if (stage_def->campaign == 2u) {
                        (*cctx.reserves)[0] = {32u, 20u, steps[i].stam32};
                    }
                    captain::ClassicCompletedMatchRecord rec{};
                    rec.stage = captain::ClassicCompletedMatchStage::summary;
                    rec.finished_stage26 = st;
                    rec.finished_period27 = per27;
                    rec.route = rt;
                    rec.goals = {hg, ag};
                    cctx.last_result = rec;

                    const auto rewards = captain::resolve_classic_original_match_rewards(
                        *session, *content.classic_result_routes, *content.experience,
                        content.classic_progression->xp_remaps);

                    // Sync campaign XP/advancement via apply_classic_campaign_match_outcome on resolved XP.
                    captain::ExperienceState post_xp = rewards.experience;
                    post_xp.opponent_stage = st;
                    captain::ClassicLevelCurve lvl_curve{};
                    lvl_curve.thresholds.assign(
                        content.classic_progression->levels.thresholds.begin() + 1,
                        content.classic_progression->levels.thresholds.end());
                    const auto adv = captain::apply_classic_campaign_match_outcome(
                        *camp, session->current.field.roster, post_xp, rt,
                        *content.experience, lvl_curve);
                    *camp = adv.state;

                    // Verify CMJSESSION & CMJMATCH persistence on post-result session.
                    *rt_live = captain::MatchRuntimeState{};
                    rt_live->mode = captain::MatchTimingMode::provisional_demo;
                    rt_live->demo_rng = static_cast<std::uint32_t>(101u + st);
                    rt_live->session = *session;
                    rt_live->random_memory.bytes[0xe4] = st;
                    rt_live->random_memory.known[0xe4] = true;
                    captain::project_field_random_memory(rt_live->session.current.field, rt_live->random_memory);
                    const std::string raw_s = serialize_phase_bytes(*session);
                    const std::string raw_m = serialize_match_bytes(*rt_live, pack_id);
                    bool atomic_ok = true;
                    {
                        std::istringstream is(raw_s, std::ios::binary);
                        *sess_reload = captain::load_phase_session(is);
                        std::istringstream im(raw_m, std::ios::binary);
                        *rt_reload = captain::load_match_save(im, pack_id);
                        if (!bytes_memcmp_equal(serialize_phase_bytes(*sess_reload), raw_s) ||
                            !bytes_memcmp_equal(serialize_match_bytes(*rt_reload, pack_id), raw_m)) {
                            atomic_ok = false;
                        }
                    }

                    // Verify password encode -> continue restore + corrupt checksum & invalid symbol atomic rejections.
                    unsigned pwd_ok = 1u;
                    const std::uint8_t next_m44d = rewards.misugi44d.value_or(0u);
                    if (!camp->completed) {
                        const std::uint8_t exp_act = content.classic_progression->campaign_by_stage[camp->current_stage];
                        // Ensure campaign_xp for new act holds remapped totals matching original ROM $B050.
                        for (std::size_t k = 0u; k < 11u; ++k) {
                            camp->campaign_xp[exp_act][k] = rewards.experience.totals[k];
                        }
                        const auto syms = captain::encode_classic_campaign_original_password(
                            *camp, *content.classic_progression, pwd_content,
                            std::array<std::uint8_t, 2>{static_cast<std::uint8_t>(e1), static_cast<std::uint8_t>(e2)},
                            rewards.plan.mode446_written.value_or(0u), next_m44d);
                        *cont_state = captain::ClassicOriginalCampaignContinueState{};
                        const bool applied = captain::apply_classic_original_password(
                            *cont_state, syms, pwd_content, *content.classic_progression,
                            *content.experience, *content.classic_fixtures);
                        if (!applied || cont_state->campaign.current_stage != camp->current_stage ||
                            cont_state->opponent_team != static_cast<std::uint8_t>(camp->current_stage + 3u) ||
                            cont_state->campaign_act != exp_act || cont_state->misugi44d != next_m44d) {
                            pwd_ok = 0u;
                        }
                        // Atomic checksum failure: returns false & memcmp == 0 on continue state.
                        *cont_copy = *cont_state;
                        auto bad_syms = syms;
                        bad_syms[0] = static_cast<std::uint8_t>((bad_syms[0] + 1u) % 64u);
                        const bool bad_applied = captain::apply_classic_original_password(
                            *cont_state, bad_syms, pwd_content, *content.classic_progression,
                            *content.experience, *content.classic_fixtures);
                        if (bad_applied ||
                            cont_state->campaign.current_stage != cont_copy->campaign.current_stage ||
                            cont_state->home_players[0].level != cont_copy->home_players[0].level ||
                            cont_state->campaign.campaign_xp != cont_copy->campaign.campaign_xp) {
                            atomic_ok = false;
                        }
                        // Atomic invalid symbol >= 65 throws & leaves cont_state unchanged.
                        auto inv_syms = std::vector<std::uint8_t>(syms.begin(), syms.end());
                        inv_syms[2] = 65u;
                        try {
                            (void)captain::apply_classic_original_password(
                                *cont_state, inv_syms, pwd_content, *content.classic_progression,
                                *content.experience, *content.classic_fixtures);
                            atomic_ok = false;
                        } catch (const std::invalid_argument&) {
                            atomic_ok = atomic_ok &&
                                (cont_state->campaign.current_stage == cont_copy->campaign.current_stage &&
                                 cont_state->campaign.campaign_xp == cont_copy->campaign.campaign_xp);
                        }
                    } else {
                        // Completed campaign cannot encode an active password.
                        try {
                            (void)captain::encode_classic_campaign_original_password(
                                *camp, *content.classic_progression, pwd_content, {0u, 0u});
                            atomic_ok = false;
                        } catch (const std::invalid_argument&) {
                        }
                    }

                    // Verify CMJSLOTS binary + JSON roundtrip and corrupt CRC atomic rejection.
                    captain::agy::CampaignSaveRecord srec{};
                    srec.campaign = *camp;
                    srec.label = "Chain-" + std::to_string(st);
                    const std::size_t sidx = static_cast<std::size_t>(i % 8u);
                    unsigned slots_ok = (slots->write_slot(sidx, srec) == captain::agy::SaveSlotsError::ok) ? 1u : 0u;
                    const auto sbin = slots->serialize_binary();
                    const auto sjson = slots->serialize_json();
                    if (captain::agy::CampaignSaveSlots::parse_binary(sbin, *slots_reload) != captain::agy::SaveSlotsError::ok ||
                        !bytes_memcmp_equal_vec(slots_reload->serialize_binary(), sbin) ||
                        captain::agy::CampaignSaveSlots::parse_json(sjson, *slots_reload) != captain::agy::SaveSlotsError::ok ||
                        !bytes_memcmp_equal_vec(slots_reload->serialize_binary(), sbin)) {
                        slots_ok = 0u;
                    }
                    auto bad_sbin = sbin;
                    bad_sbin.back() ^= 0x55u;
                    if (captain::agy::CampaignSaveSlots::parse_binary(bad_sbin, *slots_reload) !=
                            captain::agy::SaveSlotsError::checksum_mismatch ||
                        !bytes_memcmp_equal_vec(slots_reload->serialize_binary(), sbin)) {
                        atomic_ok = false;
                    }

                    // Atomic invalid stage mismatch in build_classic_campaign_fixture.
                    auto bad_def = *stage_def;
                    bad_def.stage = static_cast<std::uint8_t>((camp->current_stage + 1u) % 34u);
                    if (!camp->completed) {
                        try {
                            (void)captain::build_classic_campaign_fixture(*camp, bad_def, 0u);
                            atomic_ok = false;
                        } catch (const std::invalid_argument&) {
                        }
                    }

                    const auto lv0 = captain::assign_classic_level(
                        0u, rewards.experience.totals[0], content.classic_progression->levels);
                    const auto lv9 = captain::assign_classic_level(
                        0u, rewards.experience.totals[9], content.classic_progression->levels);
                    if (i) std::cout << ' ';
                    std::cout << (rewards.plan.ending ? 1u : 0u) << ' '
                              << static_cast<unsigned>(camp->current_stage) << ' '
                              << (rewards.awarded_base ? static_cast<unsigned>(*rewards.awarded_base) : 0u) << ' '
                              << static_cast<unsigned>(rewards.experience.totals[0]) << ' '
                              << static_cast<unsigned>(rewards.experience.totals[9]) << ' '
                              << static_cast<unsigned>(lv0.level) << ' '
                              << static_cast<unsigned>(lv9.level) << ' '
                              << static_cast<unsigned>(next_m44d) << ' '
                              << pwd_ok << ' '
                              << slots_ok << ' '
                              << (atomic_ok ? 1u : 0u);
                }
                std::cout << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::runtime_error&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_special_matchups_keeper_batch(const captain::ShotContent& content, const char* pack_path) {
    if (!content.field_encounter_comparison || !content.area_comparison || !content.special_moves ||
        !content.goal_foul || !content.direct_keeper_challenge || !content.world_step ||
        !content.classic_fixtures) {
        return 2;
    }
    const auto pack_id = captain::match_content_identity(pack_path, std::nullopt, std::nullopt);
    auto selected = std::make_unique<captain::ShotContent>();
    auto session = std::make_unique<captain::PhaseSessionState>();
    auto sess_copy = std::make_unique<captain::PhaseSessionState>();
    auto rt_live = std::make_unique<captain::MatchRuntimeState>();
    auto rt_copy = std::make_unique<captain::MatchRuntimeState>();
    auto field_snap = std::make_unique<captain::FieldPhaseState>();

    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) return 1;
        try {
            if (cmd == "matchupcurve") {
                std::uint32_t kind = 0u;
                {
                    std::string tok;
                    if (!(stream >> tok) || !number(tok, kind)) return 1;
                }
                if (kind == 0u) {
                    std::array<std::uint32_t, 18> v{};
                    if (!read_fields(stream, v, v.size())) return 1;
                    const auto side = static_cast<std::uint8_t>(v[0]);
                    const auto actor_slot = static_cast<std::uint8_t>(v[1]);
                    const auto raw_type = static_cast<std::uint8_t>(v[2]);
                    const auto level = static_cast<std::uint8_t>(v[3]);
                    const auto stamina = static_cast<std::uint16_t>(v[4]);
                    const auto bv = static_cast<std::uint8_t>(v[5]);
                    const auto atk_act = static_cast<std::uint8_t>(v[6]);
                    const auto atk_sub = static_cast<std::uint8_t>(v[7]);
                    const auto def_slot = static_cast<std::uint8_t>(v[8]);
                    const auto def_type = static_cast<std::uint8_t>(v[9]);
                    const auto def_lv = static_cast<std::uint8_t>(v[10]);
                    const auto def_stam = static_cast<std::uint16_t>(v[11]);
                    const auto def_act = static_cast<std::uint8_t>(v[12]);
                    const auto def_sub = static_cast<std::uint8_t>(v[13]);
                    const auto ar1 = static_cast<std::uint8_t>(v[14]);
                    const auto ar2 = static_cast<std::uint8_t>(v[15]);
                    const auto dr1 = static_cast<std::uint8_t>(v[16]);
                    const auto dr2 = static_cast<std::uint8_t>(v[17]);

                    const captain::FieldPlayerRecord atk_rec{
                        actor_slot, raw_type, static_cast<std::uint8_t>(stamina & 255u),
                        static_cast<std::uint8_t>(stamina >> 8u), level};
                    const auto atk = captain::prepare_attacking_action(
                        {atk_rec, atk_act, bv, atk_sub, side, 1u, ar1, ar2, false},
                        content.field_players, content.attack);

                    const captain::FieldPlayerRecord def_rec{
                        def_slot, def_type, static_cast<std::uint8_t>(def_stam & 255u),
                        static_cast<std::uint8_t>(def_stam >> 8u), def_lv};
                    const auto def_prep = captain::prepare_profiled_field_defender(
                        def_rec, content.field_players, def_act, 0u, def_sub, content.defense);
                    const std::uint8_t def_side = def_slot < 11u ? 0u : 11u;
                    const auto def_en = captain::calculate_energy(
                        {def_stam, def_prep.stamina_cost, def_type, def_side, atk_act, atk_sub, false, false});
                    const auto sel = captain::select_field_encounter_comparison(
                        atk_act, def_act, *content.field_encounter_comparison);
                    const auto cmp = captain::calculate_defender_contact(
                        captain::configure_field_encounter_comparison(
                            {atk.action_power.power, def_prep.base_strength, dr1, dr2, 0u, 0u,
                             def_en.weakened, false, 0u, def_slot, def_sub, {}},
                            atk_act, def_act, def_slot, *content.field_encounter_comparison));

                    std::cout << static_cast<unsigned>(atk.preparation.base_strength) << ' '
                              << static_cast<unsigned>(atk.action_power.power) << ' '
                              << static_cast<unsigned>(atk.energy.stamina) << ' '
                              << (atk.energy.weakened ? 1u : 0u) << ' '
                              << static_cast<unsigned>(def_prep.base_strength) << ' '
                              << static_cast<unsigned>(def_en.stamina) << ' '
                              << (def_en.weakened ? 1u : 0u) << ' '
                              << static_cast<unsigned>(sel.table_index) << ' '
                              << static_cast<unsigned>(cmp.strength) << ' '
                              << static_cast<unsigned>(cmp.loss) << ' '
                              << static_cast<unsigned>(cmp.score) << ' '
                              << static_cast<unsigned>(cmp.result_code) << ' '
                              << static_cast<unsigned>(cmp.incoming_power) << ' '
                              << static_cast<unsigned>(cmp.subtype) << ' '
                              << (cmp.special ? 1u : 0u) << '\n';
                } else if (kind == 1u) {
                    std::array<std::uint32_t, 10> v{};
                    if (!read_fields(stream, v, v.size())) return 1;
                    const auto atk_act = static_cast<std::uint8_t>(v[0]);
                    const auto def_act = static_cast<std::uint8_t>(v[1]);
                    const auto def_slot = static_cast<std::uint8_t>(v[2]);
                    const std::optional<std::uint8_t> grp = v[3] ? std::optional<std::uint8_t>(static_cast<std::uint8_t>(v[4])) : std::nullopt;
                    const auto sel = captain::select_field_comparison(
                        atk_act, def_act, def_slot, content.field_comparison, grp);
                    const auto cmp = captain::calculate_defender_contact(
                        captain::configure_field_comparison(
                            {static_cast<std::uint16_t>(v[6]), static_cast<std::uint16_t>(v[5]),
                             static_cast<std::uint8_t>(v[7]), static_cast<std::uint8_t>(v[8]),
                             0u, 0u, v[9] != 0u, false, 0u, def_slot, 0u, {}},
                            atk_act, def_act, def_slot, content.field_comparison, grp));
                    std::cout << static_cast<unsigned>(sel.table_index) << ' '
                              << static_cast<unsigned>(sel.range) << ' '
                              << static_cast<unsigned>(sel.offset) << ' '
                              << (sel.eligible ? 1u : 0u) << ' '
                              << static_cast<unsigned>(cmp.strength) << ' '
                              << static_cast<unsigned>(cmp.loss) << ' '
                              << static_cast<unsigned>(cmp.score) << ' '
                              << static_cast<unsigned>(cmp.result_code) << ' '
                              << static_cast<unsigned>(cmp.incoming_power) << ' '
                              << (cmp.special ? 1u : 0u) << '\n';
                } else if (kind == 2u) {
                    std::array<std::uint32_t, 8> v{};
                    if (!read_fields(stream, v, v.size())) return 1;
                    const auto sel = captain::select_area_comparison(
                        static_cast<std::uint8_t>(v[0]), static_cast<std::uint8_t>(v[1]),
                        *content.area_comparison, content.field_comparison.eligibility);
                    captain::DefenderContactInput cin{};
                    cin.incoming_power = static_cast<std::uint16_t>(v[3]);
                    cin.defender_power = static_cast<std::uint16_t>(v[2]);
                    cin.random_first = static_cast<std::uint8_t>(v[4]);
                    cin.random_second = static_cast<std::uint8_t>(v[5]);
                    cin.range = sel.range;
                    cin.offset = sel.offset;
                    cin.weakened = (v[6] != 0u);
                    cin.eligible = sel.eligible;
                    cin.context = 0u;
                    cin.defender_slot = 12u;
                    cin.subtype = static_cast<std::uint8_t>(v[7]);
                    cin.thresholds = sel.thresholds;
                    const auto cmp = captain::calculate_defender_contact(cin);
                    std::cout << static_cast<unsigned>(sel.table_index) << ' '
                              << static_cast<unsigned>(sel.range) << ' '
                              << static_cast<unsigned>(sel.offset) << ' '
                              << (sel.eligible ? 1u : 0u) << ' '
                              << static_cast<unsigned>(cmp.strength) << ' '
                              << static_cast<unsigned>(cmp.loss) << ' '
                              << static_cast<unsigned>(cmp.score) << ' '
                              << static_cast<unsigned>(cmp.result_code) << ' '
                              << static_cast<unsigned>(cmp.incoming_power) << ' '
                              << (cmp.special ? 1u : 0u) << '\n';
                } else if (kind == 3u) {
                    std::array<std::uint32_t, 5> v{};
                    if (!read_fields(stream, v, v.size())) return 1;
                    const bool is_gk = (v[0] != 0u);
                    const std::size_t pid = v[1];
                    const std::size_t sslot = v[2];
                    const auto lvl = static_cast<std::uint8_t>(v[3]);
                    const auto smod = static_cast<std::uint8_t>(v[4]);
                    std::uint8_t base_skill = 0u;
                    if (is_gk) {
                        if (pid >= content.goalkeepers.skills.size() || sslot < 23u || sslot > 30u) {
                            throw std::invalid_argument("Invalid keeper profile/skill");
                        }
                        base_skill = content.goalkeepers.skills[pid][sslot - 23u];
                    } else {
                        if (pid >= content.field_players.skills.size() || sslot == 0u || sslot > 30u) {
                            throw std::invalid_argument("Invalid field profile/skill");
                        }
                        base_skill = content.field_players.skills[pid][sslot];
                    }
                    const auto idx = captain::standard_skill_index(base_skill, lvl, smod);
                    const auto val = is_gk ? content.keeper.strength_curve[idx] : content.attack.strength_curve[idx];
                    std::cout << static_cast<unsigned>(base_skill) << ' '
                              << static_cast<unsigned>(idx) << ' '
                              << static_cast<unsigned>(val) << '\n';
                } else {
                    return 1;
                }
            } else if (cmd == "keeperweak") {
                std::array<std::uint32_t, 16> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                const auto mode = v[0];
                const auto side = static_cast<std::uint8_t>(v[1]);
                const auto kid = static_cast<std::uint8_t>(side ^ 11u);
                const auto ktype = static_cast<std::uint8_t>(v[2]);
                const auto stam = static_cast<std::uint16_t>(v[3]);
                const auto klvl = static_cast<std::uint8_t>(v[4]);
                const auto def_act = static_cast<std::uint8_t>(v[5]);
                const auto def_sub = static_cast<std::uint8_t>(v[6]);
                const auto atk_act = static_cast<std::uint8_t>(v[7]);
                const auto atk_sub = static_cast<std::uint8_t>(v[8]);
                const bool carry = (v[9] != 0u);
                const auto in_pw = static_cast<std::uint16_t>(v[10]);
                const auto r1 = static_cast<std::uint8_t>(v[11]);
                const auto r2 = static_cast<std::uint8_t>(v[12]);
                const auto timer = static_cast<std::uint8_t>(v[13]);
                const auto elapsed = static_cast<std::uint8_t>(v[14]);
                const auto pen = static_cast<std::uint8_t>(v[15]);
                const captain::FieldPlayerRecord krec{
                    kid, ktype, static_cast<std::uint8_t>(stam & 255u),
                    static_cast<std::uint8_t>(stam >> 8u), klvl};

                if (mode == 0u) {
                    captain::PreparedKeeperInput in{};
                    in.player = krec;
                    in.side = side;
                    in.defense_action = def_act;
                    in.defense_subtype = def_sub;
                    in.attack_action = atk_act;
                    in.attack_subtype = atk_sub;
                    in.incoming_energy_carry = carry;
                    in.comparison.incoming_power = in_pw;
                    in.comparison.roll = {0u, r1, r2, content.keeper_range, content.keeper_offset,
                                          false, false, 3u, kid, def_sub};
                    in.comparison.critical_threshold = 243u;
                    in.comparison.stored_timer = timer;
                    in.comparison.elapsed = elapsed;
                    in.comparison.stored_penalty = pen;
                    in.comparison.thresholds = content.keeper_thresholds;
                    const auto res = captain::prepare_goalkeeper(in, content.goalkeepers, content.keeper);
                    std::cout << static_cast<unsigned>(res.profile.profile_id) << ' '
                              << static_cast<unsigned>(res.preparation.skill_selector) << ' '
                              << static_cast<unsigned>(res.preparation.base_strength) << ' '
                              << static_cast<unsigned>(res.preparation.stamina_cost) << ' '
                              << static_cast<unsigned>(res.energy.stamina) << ' '
                              << (res.energy.weakened ? 1u : 0u) << ' '
                              << static_cast<unsigned>(res.comparison.base) << ' '
                              << static_cast<unsigned>(res.comparison.strength) << ' '
                              << static_cast<unsigned>(res.comparison.ratio) << ' '
                              << static_cast<unsigned>(res.comparison.state_adjustment) << ' '
                              << static_cast<unsigned>(res.comparison.score) << ' '
                              << static_cast<unsigned>(res.comparison.result_code) << ' '
                              << static_cast<unsigned>(res.comparison.subtype) << ' '
                              << (res.comparison.special ? 1u : 0u) << '\n';
                } else if (mode == 1u) {
                    const auto prep = captain::prepare_direct_keeper_action(
                        krec, def_act, def_sub, content.goalkeepers,
                        content.direct_keeper_challenge->moves, content.keeper.strength_curve);
                    const auto en = captain::calculate_energy(
                        {stam, prep.stamina_cost, ktype, side, atk_act, atk_sub, true, carry});
                    const auto& sc = (atk_act == 2u && content.direct_keeper_flow)
                        ? content.direct_keeper_flow->dribble_comparisons.at(def_act - 5u)
                        : content.direct_keeper_challenge->shot_comparisons.at(def_act - 5u);
                    const auto res = captain::calculate_direct_keeper_challenge(
                        {in_pw, {prep.base_strength, r1, r2, sc.range, sc.offset, en.weakened,
                                 sc.eligible, 4u, kid, def_sub},
                         243u, timer, elapsed, pen, sc.thresholds});
                    std::cout << static_cast<unsigned>(prep.skill_selector) << ' '
                              << static_cast<unsigned>(prep.base_strength) << ' '
                              << static_cast<unsigned>(prep.stamina_cost) << ' '
                              << static_cast<unsigned>(en.stamina) << ' '
                              << (en.weakened ? 1u : 0u) << ' '
                              << static_cast<unsigned>(res.base) << ' '
                              << static_cast<unsigned>(res.strength) << ' '
                              << static_cast<unsigned>(res.ratio) << ' '
                              << static_cast<unsigned>(res.state_adjustment) << ' '
                              << static_cast<unsigned>(res.score) << ' '
                              << static_cast<unsigned>(res.result_code) << ' '
                              << static_cast<unsigned>(res.subtype) << ' '
                              << (res.special ? 1u : 0u) << '\n';
                } else if (mode == 2u) {
                    const auto prep = captain::prepare_goal_foul_keeper(
                        krec, side, def_act, content.goalkeepers,
                        content.attack.strength_curve, *content.goal_foul);
                    const auto cmp = captain::compare_goal_foul(
                        {in_pw, prep.base_strength, side, atk_act, def_act, r1, r2, timer, pen, elapsed},
                        *content.goal_foul);
                    std::cout << static_cast<unsigned>(prep.skill_selector) << ' '
                              << static_cast<unsigned>(prep.base_strength) << ' '
                              << static_cast<unsigned>(prep.stamina_cost) << ' '
                              << static_cast<unsigned>(cmp.keeper_power) << ' '
                              << static_cast<unsigned>(cmp.strength) << ' '
                              << static_cast<unsigned>(cmp.score) << ' '
                              << static_cast<unsigned>(cmp.result) << ' '
                              << (cmp.critical ? 1u : 0u) << '\n';
                } else {
                    return 1;
                }
            } else if (cmd == "combocancel") {
                std::array<std::uint32_t, 18> v{};
                if (!read_fields(stream, v, v.size())) return 1;
                const auto stage = static_cast<std::uint8_t>(v[0]);
                if (stage >= 34u) throw std::invalid_argument("Invalid stage");
                captain::select_classic_fixture_content_into(content, stage, *selected);
                const auto side = static_cast<std::uint8_t>(v[1]);
                const auto actor_slot = static_cast<std::uint8_t>(v[2]);
                const auto raw_type = static_cast<std::uint8_t>(v[3]);
                const auto stamina = static_cast<std::uint16_t>(v[4]);
                const auto bv = static_cast<std::uint8_t>(v[5]);
                const auto action = static_cast<std::uint8_t>(v[6]);
                const auto menu_mode = v[7];

                *session = captain::PhaseSessionState{};
                session->action = captain::ActionContext{};
                session->action->action = action;
                session->recovery = captain::RecoveryContext{};
                session->recovery->ball_variant = bv;
                session->control = captain::ControlContext{};
                session->control->controlled_player = 1u;
                session->scheduling = captain::SchedulingContext{};
                session->experience = captain::ExperienceState{};
                session->special_move_context = captain::SpecialMoveSessionContext{};
                session->special_move_context->story_stage2b = static_cast<std::uint8_t>(stage + 3u);
                session->special_move_context->flags448 = std::uint8_t{1};

                auto& f = session->current.field;
                f.side = side;
                f.ball_x = 140u;
                f.ball_y = 120u;
                f.ball_cell = captain::field_cell_at(140u, 120u);
                for (std::size_t i = 0u; i < 10u; ++i) {
                    f.roster[1u + i] = {static_cast<std::uint8_t>(v[8u + i]), 10u, stamina};
                }
                for (std::size_t i = 12u; i < 22u; ++i) {
                    f.roster[i] = {static_cast<std::uint8_t>(i - 10u), 10u, stamina};
                }
                if (actor_slot >= 22u) throw std::invalid_argument("Invalid actor slot");
                f.roster[actor_slot] = {raw_type, 10u, stamina};

                const auto ns = (side == 0u) ? captain::SpecialMoveNamespace::field_attack
                                             : captain::SpecialMoveNamespace::field_defense;
                if (side == 0u) {
                    f.ball_owner = actor_slot;
                    f.selected_defenders = 1u;
                    session->scheduling->selected_ids[0] = 12u;
                    session->phase = captain::FieldSessionPhase::attack_choice_pending;
                } else {
                    f.ball_owner = 12u;
                    f.selected_defenders = 1u;
                    session->scheduling->selected_ids[0] = actor_slot;
                    session->human_defense_choices = captain::HumanDefenseChoices{};
                    session->human_defense_choices->actions[0] = action;
                    session->phase = captain::FieldSessionPhase::field_contact_pending;
                }
                captain::validate_phase_session(*session);

                *field_snap = session->current.field;
                *session = captain::begin_session_special_move_menu(*session, actor_slot, ns, action, *selected);
                const auto& opts = session->special_move_context->menu->chooser.special_options;
                const unsigned opt_count = static_cast<unsigned>(opts.size());
                const unsigned opt0 = opt_count ? opts[0] : 255u;

                bool cancel_memcmp_ok = (std::memcmp(&session->current.field, &*field_snap, sizeof(*field_snap)) == 0);
                bool atomic_ok = true;

                if (menu_mode == 0u) {
                    // B-cancel preserves field, stamina, ball coords, and rejects post-cancel poll/inspect/normalize atomically.
                    if (session->special_move_context->menu->uses_chooser) {
                        *session = captain::poll_session_special_move_menu(*session, 64u); // B button = 64
                    }
                    *session = captain::inspect_session_special_move_menu(*session, *selected);
                    cancel_memcmp_ok = cancel_memcmp_ok &&
                        (std::memcmp(&session->current.field, &*field_snap, sizeof(*field_snap)) == 0);

                    const std::string before_s = serialize_phase_bytes(*session);
                    *rt_live = captain::MatchRuntimeState{};
                    rt_live->mode = captain::MatchTimingMode::provisional_demo;
                    rt_live->demo_rng = static_cast<std::uint32_t>(101u + stage);
                    rt_live->session = *session;
                    rt_live->random_memory.bytes[0xe4] = stage;
                    rt_live->random_memory.known[0xe4] = true;
                    captain::project_field_random_memory(rt_live->session.current.field, rt_live->random_memory);
                    const std::string before_m = serialize_match_bytes(*rt_live, pack_id);

                    // Atomic check A: polling after canceled throws & CMJSESSION memcmp == 0.
                    try {
                        (void)captain::poll_session_special_move_menu(*session, 128u);
                        atomic_ok = false;
                    } catch (const std::invalid_argument&) {
                        atomic_ok = atomic_ok && bytes_memcmp_equal(serialize_phase_bytes(*session), before_s);
                    }
                    // Atomic check B: inspecting canceled menu again throws & CMJSESSION memcmp == 0.
                    try {
                        (void)captain::inspect_session_special_move_menu(*session, *selected);
                        atomic_ok = false;
                    } catch (const std::invalid_argument&) {
                        atomic_ok = atomic_ok && bytes_memcmp_equal(serialize_phase_bytes(*session), before_s);
                    }
                    // Atomic check C: normalizing canceled menu throws & CMJSESSION memcmp == 0.
                    try {
                        (void)captain::normalize_session_special_move_attack(*session);
                        atomic_ok = false;
                    } catch (const std::invalid_argument&) {
                        atomic_ok = atomic_ok && bytes_memcmp_equal(serialize_phase_bytes(*session), before_s);
                    }
                    // Atomic check D: corrupt CMJMATCH / CMJSESSION reload preserves target state memcmp == 0.
                    {
                        std::string bad_m = before_m;
                        bad_m[bad_m.size() / 2u] ^= 0x5Au;
                        std::istringstream ibm(bad_m, std::ios::binary);
                        *rt_copy = *rt_live;
                        try {
                            *rt_copy = captain::load_match_save(ibm, pack_id);
                            atomic_ok = false;
                        } catch (const std::exception&) {
                            atomic_ok = atomic_ok && bytes_memcmp_equal(serialize_match_bytes(*rt_copy, pack_id), before_m);
                        }
                        std::string bad_s = before_s;
                        bad_s[0] ^= 0xFFu;
                        std::istringstream ibs(bad_s, std::ios::binary);
                        *sess_copy = *session;
                        try {
                            *sess_copy = captain::load_phase_session(ibs);
                            atomic_ok = false;
                        } catch (const std::exception&) {
                            atomic_ok = atomic_ok && bytes_memcmp_equal(serialize_phase_bytes(*sess_copy), before_s);
                        }
                    }
                } else {
                    if (session->special_move_context->menu->uses_chooser) {
                        *session = captain::poll_session_special_move_menu(*session, 4u); // cursor -> opts[0]
                        if (opt_count > 1u && menu_mode == 2u) {
                            *session = captain::poll_session_special_move_menu(*session, 4u); // cursor -> opts[1]
                        }
                        *session = captain::poll_session_special_move_menu(*session, 128u); // A button = 128
                    }
                    *session = captain::inspect_session_special_move_menu(*session, *selected);
                    const bool aff = session->special_move_context->menu->inspection &&
                                     session->special_move_context->menu->inspection->affordable;
                    if (aff && side == 0u && action == 0u) {
                        // Verify invalid ball_variant = 3 throws atomically before valid normalize.
                        const auto& mref = *session->special_move_context->menu;
                        try {
                            (void)captain::normalize_special_move_attack(mref, 3u);
                            atomic_ok = false;
                        } catch (const std::invalid_argument&) {
                        }
                        *session = captain::normalize_session_special_move_attack(*session);
                    } else if (!aff) {
                        // Denied menu cannot be normalized!
                        const std::string before_s = serialize_phase_bytes(*session);
                        try {
                            (void)captain::normalize_session_special_move_attack(*session);
                            atomic_ok = false;
                        } catch (const std::invalid_argument&) {
                            atomic_ok = atomic_ok && bytes_memcmp_equal(serialize_phase_bytes(*session), before_s);
                        }
                    }
                    // Unopposed dribble rejection check & keeper namespace rejection check.
                    *sess_copy = *session;
                    sess_copy->phase = captain::FieldSessionPhase::attack_choice_pending;
                    sess_copy->current.field.side = 0u;
                    sess_copy->current.field.ball_owner = 10u;
                    sess_copy->current.field.selected_defenders = 0u;
                    sess_copy->scheduling->selected_ids.fill(0u);
                    sess_copy->action->action = 2u;
                    sess_copy->special_move_context->menu.reset();
                    const std::string unopp_before = serialize_phase_bytes(*sess_copy);
                    try {
                        (void)captain::begin_session_special_move_menu(
                            *sess_copy, 10u, captain::SpecialMoveNamespace::field_attack, 2u, *selected);
                        atomic_ok = false;
                    } catch (const std::invalid_argument&) {
                        atomic_ok = atomic_ok && bytes_memcmp_equal(serialize_phase_bytes(*sess_copy), unopp_before);
                    }
                    try {
                        (void)captain::begin_session_special_move_menu(
                            *sess_copy, 0u, captain::SpecialMoveNamespace::keeper, 0u, *selected);
                        atomic_ok = false;
                    } catch (const std::invalid_argument&) {
                        atomic_ok = atomic_ok && bytes_memcmp_equal(serialize_phase_bytes(*sess_copy), unopp_before);
                    }
                }

                const auto& final_menu = *session->special_move_context->menu;
                const unsigned aff_u = (final_menu.inspection && final_menu.inspection->affordable) ? 1u : 0u;
                const unsigned norm_u = final_menu.normalized_subtype ? static_cast<unsigned>(*final_menu.normalized_subtype) : 255u;
                const unsigned stam_after = session->current.field.roster[actor_slot].stamina;
                std::cout << opt_count << ' '
                          << opt0 << ' '
                          << static_cast<unsigned>(final_menu.stage) << ' '
                          << aff_u << ' '
                          << norm_u << ' '
                          << stam_after << ' '
                          << (cancel_memcmp_ok ? 1u : 0u) << ' '
                          << (atomic_ok ? 1u : 0u) << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::runtime_error&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_late_boss_subs_batch(const captain::ShotContent& content, const char* pack_path) {
    if (!content.world_step || !content.ai_field_choice || !content.ai_area_choice ||
        !content.ai_goal_area_choice || !content.ai_keeper_choice ||
        !content.classic_fixtures || !content.classic_fixture_restarts) {
        return 2;
    }

    auto read_raw_file = [](const char* path) -> std::string {
        std::ifstream f(path, std::ios::binary);
        if (!f) throw std::invalid_argument("Missing content file");
        return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    };
    auto try_read_raw = [](const std::string& path) -> std::optional<std::string> {
        std::ifstream f(path, std::ios::binary);
        if (!f) return std::nullopt;
        return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    };
    const std::string pack_str(pack_path);
    const auto slash_pos = pack_str.find_last_of("/\\");
    const std::string pack_dir = slash_pos == std::string::npos ? std::string() : pack_str.substr(0u, slash_pos + 1u);
    const std::string raw_pack = read_raw_file(pack_path);
    const auto raw_pdist = try_read_raw(pack_dir + "pass-distance-20261109.cmjpdist");
    const auto raw_vel = try_read_raw(pack_dir + "shot-velocity-20261111.cmjball");
    const auto pack_id = captain::match_content_identity(raw_pack, raw_pdist, raw_vel);
    std::optional<captain::PassDistanceContent> pdist_content;
    if (raw_pdist) {
        std::istringstream is(*raw_pdist, std::ios::binary);
        pdist_content = captain::read_pass_distance_content(is);
    }
    std::optional<captain::BallVelocityContent> vel_content;
    if (raw_vel) {
        std::istringstream is(*raw_vel, std::ios::binary);
        vel_content = captain::read_ball_velocity_content(is);
    }

    auto number = [](const std::string& token, std::uint32_t& out) -> bool {
        if (token.empty()) return false;
        unsigned long value = 0;
        const auto parsed = std::from_chars(token.data(), token.data() + token.size(), value);
        if (parsed.ec != std::errc{} || parsed.ptr != token.data() + token.size()) return false;
        out = static_cast<std::uint32_t>(value);
        return true;
    };
    auto read_fields = [&](std::istream& stream, std::vector<std::uint32_t>& out, std::size_t n) -> bool {
        out.assign(n, 0u);
        std::string tok;
        for (std::size_t i = 0u; i < n; ++i) {
            const std::uint32_t max_v = 65535u;
            if (!(stream >> tok) || !number(tok, out[i]) || out[i] > max_v) return false;
        }
        return !(stream >> tok);
    };

    auto selected = std::make_unique<captain::ShotContent>();
    auto mates10 = std::make_unique<std::array<std::array<std::uint8_t, 2>, 10>>();
    auto field = std::make_unique<captain::FieldPhaseState>();
    auto bench = std::make_unique<captain::ClassicBenchState>();
    auto runtime = std::make_unique<captain::MatchRuntimeState>();
    auto reloaded = std::make_unique<captain::MatchRuntimeState>();
    std::vector<std::uint32_t> v;

    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) continue;
        try {
            if (cmd == "bossai") {
                if (!read_fields(stream, v, 30u)) return 1;
                const auto stage = static_cast<std::uint8_t>(v[0]);
                if (stage < 24u || stage >= 34u) throw std::invalid_argument("Late boss stage out of range 24..33");
                captain::select_classic_fixture_content_into(content, stage, *selected);

                const auto carrier = static_cast<std::uint8_t>(v[1]);
                const auto flags = static_cast<std::uint8_t>(v[2]);
                const auto alt = static_cast<std::uint8_t>(v[3]);
                const auto bx = static_cast<std::uint8_t>(v[4]);
                const auto by = static_cast<std::uint8_t>(v[5]);
                const auto r1 = static_cast<std::uint8_t>(v[6]);
                const auto r2 = static_cast<std::uint8_t>(v[7]);
                const auto variant = static_cast<std::uint8_t>(v[8]);
                const auto gk_route = static_cast<std::uint8_t>(v[9]);
                for (std::size_t i = 0u; i < 10u; ++i) {
                    (*mates10)[i] = {static_cast<std::uint8_t>(v[10u + 2u * i]),
                                     static_cast<std::uint8_t>(v[11u + 2u * i])};
                }

                unsigned f_cat = 255u, f_row = 255u, f_cand = 255u;
                try {
                    const auto fc = captain::choose_generic_ai_field_candidate(
                        carrier, flags, alt, bx, by, r1, selected->field_players, *selected->ai_field_choice);
                    f_cat = fc.category; f_row = fc.row; f_cand = fc.candidate;
                } catch (const std::invalid_argument&) {}

                unsigned fp_act = 255u, fp_sub = 255u, fp_rec = 255u, fp_cell = 255u;
                try {
                    const auto fp = captain::plan_generic_ai_field_pass(
                        carrier, flags, alt, bx, by, r1, r2, *mates10,
                        selected->field_players, *selected->ai_field_choice, *selected->ai_area_choice);
                    fp_act = fp.action; fp_sub = fp.subtype;
                    fp_rec = fp.recipient ? static_cast<unsigned>(*fp.recipient) : 255u;
                    fp_cell = fp.cell ? static_cast<unsigned>(*fp.cell) : 255u;
                } catch (const std::invalid_argument&) {}

                unsigned g_cat = 255u, g_row = 255u, g_cand = 255u;
                try {
                    const auto gc = captain::choose_generic_goal_area_candidate(
                        carrier, flags, alt, bx, by, r1, selected->field_players,
                        *selected->ai_goal_area_choice, *selected->ai_area_choice);
                    g_cat = gc.category; g_row = gc.row; g_cand = gc.candidate;
                } catch (const std::invalid_argument&) {}

                unsigned gp_act = 255u, gp_sub = 255u, gp_rec = 255u, gp_cell = 255u;
                try {
                    const auto gp = captain::plan_generic_goal_area_pass(
                        carrier, flags, alt, bx, by, r1, r2, variant, *mates10,
                        selected->field_players, *selected->ai_goal_area_choice, *selected->ai_area_choice);
                    gp_act = gp.action; gp_sub = gp.subtype;
                    gp_rec = gp.recipient ? static_cast<unsigned>(*gp.recipient) : 255u;
                    gp_cell = gp.cell ? static_cast<unsigned>(*gp.cell) : 255u;
                } catch (const std::invalid_argument&) {}

                unsigned gk_act = 255u, gk_sub = 255u;
                try {
                    const captain::FieldPlayerRecord gk{11u, 0u, flags, alt, 15u};
                    const auto gka = captain::choose_opponent_keeper_action(
                        gk, selected->goalkeepers, gk_route, r1, *selected->ai_keeper_choice);
                    gk_act = gka.action; gk_sub = gka.subtype;
                } catch (const std::invalid_argument&) {}

                const unsigned corner_flags = selected->boundary_restart ? selected->boundary_restart->corner_team_flags : 255u;
                const unsigned corner_act_row = selected->boundary_restart ? selected->boundary_restart->corner_action_row : 255u;
                const unsigned corner_rec_row = selected->boundary_restart ? selected->boundary_restart->corner_recipient_row : 255u;
                const unsigned half_clock = captain::original_classic_regulation_half_clock(static_cast<std::uint8_t>(stage + 3u));

                std::cout << f_cat << ' ' << f_row << ' ' << f_cand << ' '
                          << fp_act << ' ' << fp_sub << ' ' << fp_rec << ' ' << fp_cell << ' '
                          << g_cat << ' ' << g_row << ' ' << g_cand << ' '
                          << gp_act << ' ' << gp_sub << ' ' << gp_rec << ' ' << gp_cell << ' '
                          << gk_act << ' ' << gk_sub << ' '
                          << corner_flags << ' ' << corner_act_row << ' ' << corner_rec_row << ' ' << half_clock << '\n';
            } else if (cmd == "misugidrain") {
                if (!read_fields(stream, v, 11u)) return 1;
                const auto campaign = static_cast<std::uint8_t>(v[0]);
                const auto misugi44d = static_cast<std::uint8_t>(v[1]);
                const auto active_or_bench = static_cast<std::uint8_t>(v[2]);
                const auto misugi_lv = static_cast<std::uint8_t>(v[3]);
                const auto atk_act = static_cast<std::uint8_t>(v[4]);
                const auto atk_sub = static_cast<std::uint8_t>(v[5]);
                const auto bv = static_cast<std::uint8_t>(v[6]);
                const auto atk_stam = static_cast<std::uint16_t>(v[7]);
                const auto r1 = static_cast<std::uint8_t>(v[8]);
                const auto r2 = static_cast<std::uint8_t>(v[9]);
                const auto period_u = static_cast<std::uint8_t>(v[10]);

                *field = captain::FieldPhaseState{};
                field->side = 0u;
                field->ball_owner = 1u;
                field->ball_x = 128u;
                field->ball_y = 124u;
                field->ball_cell = captain::field_cell_at(128u, 124u);
                for (std::size_t s = 0u; s < 11u; ++s) {
                    field->roster[s] = {static_cast<std::uint8_t>(s == 0u ? 33u : s), misugi_lv, atk_stam};
                }
                for (std::size_t s = 11u; s < 22u; ++s) {
                    field->roster[s] = {static_cast<std::uint8_t>(s == 11u ? 34u : (s + 40u)), misugi_lv, atk_stam};
                }

                *bench = captain::ClassicBenchState{};
                bench->campaign = campaign;
                for (std::size_t i = 0u; i < captain::kClassicOutfieldBenchCount; ++i) {
                    bench->slots[i] = {static_cast<std::uint8_t>(25u + i), misugi_lv, 200u};
                }
                bench->slots[7] = {captain::kClassicMisugiType, misugi_lv, atk_stam};
                bench->slots[8] = {20u, misugi_lv, 200u};
                bench->slots[9] = {21u, misugi_lv, 200u};

                const auto init_bench = captain::initialize_classic_bench_stamina(
                    *bench, misugi44d, content.field_players, content.goalkeepers, *content.world_step);
                const unsigned init_bench7_stam = init_bench.slots[7].stamina;

                if (active_or_bench == 0u) {
                    field->roster[2] = {captain::kClassicMisugiType, misugi_lv, atk_stam};
                    bench->slots[7] = {24u, misugi_lv, atk_stam};
                } else {
                    bench->slots[7] = {captain::kClassicMisugiType, misugi_lv, atk_stam};
                }
                const unsigned next44d = captain::apply_classic_post_match_misugi_fatigue(
                    field->roster, *bench, misugi44d);

                const captain::FieldPlayerRecord misugi_rec{
                    2u, captain::kClassicMisugiType,
                    static_cast<std::uint8_t>(atk_stam & 255u),
                    static_cast<std::uint8_t>(atk_stam >> 8u), misugi_lv};
                const captain::FieldPlayerRecord norm_rec{
                    1u, 1u,
                    static_cast<std::uint8_t>(atk_stam & 255u),
                    static_cast<std::uint8_t>(atk_stam >> 8u), misugi_lv};
                const auto misugi_atk = captain::prepare_attacking_action(
                    {misugi_rec, atk_act, bv, atk_sub, 0u, 1u, r1, r2, false},
                    content.field_players, content.attack);
                const auto norm_atk = captain::prepare_attacking_action(
                    {norm_rec, atk_act, bv, atk_sub, 0u, 1u, r1, r2, false},
                    content.field_players, content.attack);

                // Period stamina recovery check (period 0->1 halftime, 1->2 pre-ET)
                field->roster[2] = {captain::kClassicMisugiType, misugi_lv, atk_stam};
                field->roster[1] = {1u, misugi_lv, atk_stam};
                const auto finished = period_u == 0u
                    ? captain::ClassicMatchPeriod::first_half
                    : captain::ClassicMatchPeriod::second_half;
                const captain::MatchScoreContext tie{1u, 1u, 0u};
                const captain::ClassicOriginalPeriodContext orig{28u, 31u, 0u, std::nullopt};
                const auto res = captain::resolve_original_classic_period_end(finished, tie, orig);
                const auto next_f = captain::prepare_classic_next_period_field(
                    *field, res, content.field_players, content.goalkeepers, *content.world_step, orig, 0u);

                std::cout << init_bench7_stam << ' '
                          << next44d << ' '
                          << static_cast<unsigned>(misugi_atk.energy.cost) << ' '
                          << static_cast<unsigned>(misugi_atk.energy.stamina) << ' '
                          << (misugi_atk.energy.weakened ? 1u : 0u) << ' '
                          << static_cast<unsigned>(norm_atk.energy.cost) << ' '
                          << static_cast<unsigned>(norm_atk.energy.stamina) << ' '
                          << (norm_atk.energy.weakened ? 1u : 0u) << ' '
                          << static_cast<unsigned>(next_f.roster[2].stamina) << ' '
                          << static_cast<unsigned>(next_f.roster[1].stamina) << ' '
                          << static_cast<unsigned>(res.stamina_recovery_index) << '\n';
            } else if (cmd == "halftimesub") {
                if (!read_fields(stream, v, 9u)) return 1;
                const auto campaign = static_cast<std::uint8_t>(v[0]);
                const auto misugi44d = static_cast<std::uint8_t>(v[1]);
                const std::array<std::uint8_t, 3> act_slots{
                    static_cast<std::uint8_t>(v[2]),
                    static_cast<std::uint8_t>(v[3]),
                    std::uint8_t{3u}};
                const std::array<std::size_t, 3> bench_idxs{v[4], v[5], v[6]};
                const auto swap_a = static_cast<std::uint8_t>(v[7]);
                const auto swap_b = static_cast<std::uint8_t>(v[8]);

                *field = captain::FieldPhaseState{};
                field->side = 0u;
                field->ball_owner = 1u;
                field->ball_x = 128u;
                field->ball_y = 124u;
                field->ball_cell = captain::field_cell_at(128u, 124u);
                for (std::uint8_t s = 0u; s < 11u; ++s) {
                    field->roster[s] = {static_cast<std::uint8_t>(s == 0u ? 33u : (s + 1u)), 10u, 300u};
                }
                for (std::uint8_t s = 11u; s < 22u; ++s) {
                    field->roster[s] = {static_cast<std::uint8_t>(s == 11u ? 34u : (s + 40u)), 10u, 300u};
                }
                for (std::size_t s = 0u; s < field->motion.size(); ++s) {
                    field->motion[s].x = static_cast<std::uint16_t>((80u + 4u * s) << 8u);
                    field->motion[s].y = static_cast<std::uint16_t>((92u + 3u * s) << 8u);
                    field->motion[s].status = static_cast<std::uint8_t>(s & 1u);
                }
                const auto orig_motion = field->motion;

                *bench = captain::ClassicBenchState{};
                bench->campaign = campaign;
                for (std::size_t i = 0u; i < captain::kClassicOutfieldBenchCount; ++i) {
                    bench->slots[i] = {static_cast<std::uint8_t>(25u + i), 8u, 220u};
                }
                bench->slots[7] = {captain::kClassicMisugiType, 8u, 220u};
                bench->slots[8] = {20u, 8u, 220u};
                bench->slots[9] = {21u, 8u, 220u};
                *bench = captain::initialize_classic_bench_stamina(
                    *bench, misugi44d, content.field_players, content.goalkeepers, *content.world_step);

                std::array<unsigned, 3> step_ok{{0u, 0u, 0u}};
                std::size_t out_b = 99u;
                for (std::size_t k = 0u; k < 3u; ++k) {
                    if (captain::is_classic_bench_slot_eligible(*bench, act_slots[k], bench_idxs[k])) {
                        try {
                            const auto sr = captain::substitute_classic_bench_player(
                                *field, *bench, act_slots[k], bench_idxs[k]);
                            *field = sr.field;
                            *bench = sr.bench;
                            step_ok[k] = 1u;
                            if (k == 0u) out_b = bench_idxs[0];
                        } catch (const std::invalid_argument&) {}
                    }
                }
                const unsigned reentry_blocked = (out_b < captain::kClassicBenchSlotCount &&
                    !captain::is_classic_bench_slot_eligible(*bench, out_b >= captain::kClassicOutfieldBenchCount ? 0u : 1u, out_b)) ? 1u : 0u;
                unsigned fourth_blocked = 1u;
                try {
                    (void)captain::substitute_classic_bench_player(*field, *bench, 4u, 3u);
                    fourth_blocked = 0u;
                } catch (const std::invalid_argument&) {}

                *field = captain::swap_classic_active_outfield_slots(*field, swap_a, swap_b, false);
                bool coords_ok = true;
                for (std::size_t s = 0u; s < field->motion.size(); ++s) {
                    if (field->motion[s].x != orig_motion[s].x ||
                        field->motion[s].y != orig_motion[s].y ||
                        field->motion[s].status != orig_motion[s].status) {
                        coords_ok = false;
                    }
                }

                *runtime = captain::MatchRuntimeState{};
                runtime->mode = captain::MatchTimingMode::provisional_demo;
                runtime->demo_rng = 3601u;
                runtime->ball_fraction = captain::MatchBallFraction{0u, 0u};
                runtime->retained_defense_action = std::uint8_t{0u};
                runtime->session.phase = captain::FieldSessionPhase::observed_period_dispatch;
                runtime->session.current.clock = {0u, 1u, 128u, 0u, 0u};
                runtime->session.current.field = *field;
                runtime->session.score = captain::MatchScoreContext{1u, 1u, 1u};
                runtime->session.experience = captain::ExperienceState{};
                runtime->session.control = captain::ControlContext{9u, 0u, 3u, 88u, 123u, 7u, 0u};
                runtime->session.action = captain::ActionContext{7u, 2u, 199u, 42u, 17u, 153u, 7u, 96u};
                runtime->session.recovery = captain::RecoveryContext{12u, 128u, 77u, 2u, 0u, 221u};
                runtime->session.scheduling = captain::SchedulingContext{4u, 1u, 0u, {1u, 2u, 77u, 88u, 99u}};
                runtime->session.lifecycle = captain::ClassicMatchLifecycleContext{};
                runtime->session.lifecycle->opponent2b = 30u;
                runtime->session.human_defense_choices = captain::HumanDefenseChoices{};
                runtime->session.keeper_menu_action = std::uint8_t{0u};
                const std::string m_bytes = serialize_match_bytes(*runtime, pack_id);
                std::istringstream m_in(m_bytes, std::ios::binary);
                *reloaded = captain::load_match_save(m_in, pack_id);
                const unsigned cmj_ok = bytes_memcmp_equal(serialize_match_bytes(*reloaded, pack_id), m_bytes) ? 1u : 0u;

                std::cout << static_cast<unsigned>(bench->substitutions_used) << ' '
                          << step_ok[0] << ' ' << step_ok[1] << ' ' << step_ok[2] << ' '
                          << reentry_blocked << ' ' << fourth_blocked << ' '
                          << (coords_ok ? 1u : 0u) << ' ' << cmj_ok << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::runtime_error&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_password_xp_batch(const captain::ShotContent& content) {
    if (!content.experience || !content.classic_progression) return 2;
    auto number = [](const std::string& token, std::uint32_t& out) -> bool {
        if (token.empty()) return false;
        unsigned long value = 0;
        const auto parsed = std::from_chars(token.data(), token.data() + token.size(), value);
        if (parsed.ec != std::errc{} || parsed.ptr != token.data() + token.size()) return false;
        out = static_cast<std::uint32_t>(value);
        return true;
    };

    std::string cached_pwd_path;
    std::unique_ptr<captain::ClassicOriginalPasswordContent> pwd_content;
    auto load_pwd = [&](const std::string& path) {
        if (!pwd_content || path != cached_pwd_path) {
            std::ifstream pf(path, std::ios::binary);
            if (!pf) throw std::invalid_argument("Missing CMJPWD01 file");
            pwd_content = std::make_unique<captain::ClassicOriginalPasswordContent>(
                captain::read_classic_original_password_content(pf));
            cached_pwd_path = path;
        }
    };

    auto xp_state = std::make_unique<captain::ExperienceState>();
    auto players21 = std::make_unique<captain::ClassicOriginalLevelPlayers>();

    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) continue;
        try {
            if (cmd == "pwdround") {
                std::string pwd_path;
                if (!(stream >> pwd_path)) return 1;
                load_pwd(pwd_path);
                std::array<std::uint32_t, 16> v{};
                std::string tok;
                for (std::size_t i = 0u; i < v.size(); ++i) {
                    const std::uint32_t max_v = i >= 6u ? 65535u : 255u;
                    if (!(stream >> tok) || !number(tok, v[i]) || v[i] > max_v) return 1;
                }
                if (stream >> tok) return 1;
                captain::ClassicOriginalPasswordEncodeInput enc{};
                enc.stage26 = static_cast<std::uint8_t>(v[0]);
                enc.mode446 = static_cast<std::uint8_t>(v[1]);
                enc.flags448 = static_cast<std::uint8_t>(v[2]);
                enc.misugi44d = static_cast<std::uint8_t>(v[3]);
                enc.entropy_e1_e2 = std::array<std::uint8_t, 2>{
                    static_cast<std::uint8_t>(v[4]), static_cast<std::uint8_t>(v[5])};
                for (std::size_t i = 0u; i < 10u; ++i) enc.experience[i] = static_cast<std::uint16_t>(v[6u + i]);
                const auto syms = captain::encode_classic_original_password(enc, *pwd_content);
                std::vector<std::uint8_t> vec(syms.begin(), syms.end());
                const auto dec = captain::decode_classic_original_password(vec, *pwd_content);
                if (!dec) {
                    std::cout << "nullopt\n";
                    continue;
                }
                std::cout << static_cast<unsigned>(dec->stage26) << ' '
                          << static_cast<unsigned>(dec->mode446) << ' '
                          << static_cast<unsigned>(dec->flags448) << ' '
                          << static_cast<unsigned>(dec->misugi44d);
                for (std::size_t i = 0u; i < 10u; ++i) {
                    std::cout << ' ' << dec->experience[i];
                }
                for (std::size_t i = 0u; i < 18u; ++i) {
                    std::cout << ' ' << static_cast<unsigned>(syms[i]);
                }
                std::cout << '\n';
            } else if (cmd == "pwdedge") {
                std::string pwd_path;
                if (!(stream >> pwd_path)) return 1;
                load_pwd(pwd_path);
                std::uint32_t kind = 0u;
                std::string tok;
                if (!(stream >> tok) || !number(tok, kind)) return 1;
                if (kind == 0u) {
                    std::uint32_t xp_val = 0u;
                    if (!(stream >> tok) || !number(tok, xp_val) || xp_val > 65535u || (stream >> tok)) return 1;
                    const auto q = captain::compress_classic_original_password_experience(
                        static_cast<std::uint16_t>(xp_val), *pwd_content);
                    const auto exp_xp = captain::expand_classic_original_password_experience(q, *pwd_content);
                    std::cout << static_cast<unsigned>(q) << ' ' << exp_xp << '\n';
                } else if (kind == 1u) {
                    std::uint32_t len = 0u;
                    if (!(stream >> tok) || !number(tok, len) || len > 32u) return 1;
                    std::vector<std::uint8_t> vec(len, 0u);
                    for (std::size_t i = 0u; i < len; ++i) {
                        std::uint32_t s = 0u;
                        if (!(stream >> tok) || !number(tok, s) || s > 255u) return 1;
                        vec[i] = static_cast<std::uint8_t>(s);
                    }
                    if (stream >> tok) return 1;
                    const auto dec = captain::decode_classic_original_password(vec, *pwd_content);
                    std::cout << (dec ? 1u : 0u) << '\n';
                } else {
                    return 1;
                }
            } else if (cmd == "xpcurve") {
                std::array<std::uint32_t, 58> v{};
                std::string tok;
                for (std::size_t i = 0u; i < v.size(); ++i) {
                    const std::uint32_t max_v = (i >= 5u && i < 16u) ? 65535u : 255u;
                    if (!(stream >> tok) || !number(tok, v[i]) || v[i] > max_v) return 1;
                }
                if (stream >> tok) return 1;
                *xp_state = captain::ExperienceState{};
                xp_state->campaign = static_cast<std::uint8_t>(v[0]);
                xp_state->opponent_stage = static_cast<std::uint8_t>(v[1]);
                for (std::size_t i = 0u; i < 11u; ++i) xp_state->totals[i] = static_cast<std::uint16_t>(v[5u + i]);
                for (std::size_t i = 0u; i < 21u; ++i) {
                    (*players21)[i] = {static_cast<std::uint8_t>(v[16u + 2u * i]),
                                       static_cast<std::uint8_t>(v[17u + 2u * i])};
                }
                const auto single = captain::award_player_experience(
                    *xp_state, static_cast<std::uint8_t>(v[3]), static_cast<std::uint8_t>(v[4]), *content.experience);
                const auto camp_res = v[2] == 0u
                    ? captain::ClassicOriginalCampaignResult::win
                    : captain::ClassicOriginalCampaignResult::loss;
                auto after_match = captain::award_classic_original_campaign_experience(
                    single.state, camp_res, *content.experience);
                after_match.totals = captain::remap_classic_original_campaign_experience(
                    after_match.totals, xp_state->opponent_stage, content.classic_progression->xp_remaps);
                const auto prog = captain::apply_classic_original_roster_levels(
                    *players21, after_match, *content.experience, content.classic_progression->levels,
                    after_match.totals[10]);
                std::cout << static_cast<unsigned>(single.award) << ' ' << prog.changed_types.size();
                for (std::size_t i = 0u; i < 11u; ++i) std::cout << ' ' << after_match.totals[i];
                for (std::size_t i = 0u; i < 21u; ++i) std::cout << ' ' << static_cast<unsigned>(prog.players[i].level);
                std::cout << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::runtime_error&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_story_prelude_batch(const captain::ShotContent& content) {
    if (!content.ai_field_choice || !content.ai_area_choice) return 2;
    unsigned pid, ptype, flags, alt, bx, by, r1, r2, sp_flags, sp_owner, script_flags, again;
    while (std::cin >> pid >> ptype >> flags >> alt >> bx >> by >> r1 >> r2 >> sp_flags >> sp_owner >> script_flags >> again) {
        if (pid < 12 || pid > 21 || ptype > 255 || flags > 255 || alt > 255 || bx > 255 || by > 255 ||
            r1 > 255 || r2 > 255 || sp_flags > 255 || sp_owner > 255 || script_flags > 255 || again > 1) {
            return 2;
        }
        try {
            auto s = std::make_unique<captain::PhaseSessionState>();
            s->phase = captain::FieldSessionPhase::field_defense_menu;
            s->action = captain::ActionContext{};
            s->recovery = captain::RecoveryContext{};
            s->control = captain::ControlContext{};
            s->control->controlled_player = 1;
            s->scheduling = captain::SchedulingContext{};
            s->experience = captain::ExperienceState{};
            s->current.clock.remaining = 200;
            s->current.clock.script_flags = static_cast<std::uint8_t>(script_flags);
            s->scheduling->special_flags = static_cast<std::uint8_t>(sp_flags);
            s->recovery->special_owner_flags = static_cast<std::uint8_t>(sp_owner);
            auto& f = s->current.field;
            f.side = 11;
            f.ball_owner = static_cast<std::uint8_t>(pid);
            f.ball_x = static_cast<std::uint8_t>(bx);
            f.ball_y = static_cast<std::uint8_t>(by);
            f.ball_cell = captain::field_cell_at(f.ball_x, f.ball_y);
            f.random_first = static_cast<std::uint8_t>(r1);
            f.random_second = static_cast<std::uint8_t>(r2);
            for (auto& m : f.motion) {
                m.x = 180u << 8;
                m.y = 120u << 8;
            }
            f.roster[pid] = {static_cast<std::uint8_t>(ptype), 4,
                             static_cast<std::uint16_t>(flags | (alt << 8))};
            f.selected_defenders = 1;
            s->scheduling->selected_ids = {5, 0, 0, 0, 0};
            s->human_defense_choices = captain::HumanDefenseChoices{};
            s->human_defense_choices->actions = {6, 255, 255, 255, 255};
            captain::validate_phase_session(*s);
            const auto chosen = captain::choose_classic_field_attack(*s, content);
            const auto script = captain::apply_classic_field_ai_story_prelude(*s, chosen.story_candidate);
            const auto repeat = again ? captain::apply_classic_field_ai_story_prelude(*s, chosen.story_candidate)
                                      : std::optional<std::uint8_t>{};
            std::cout << unsigned(chosen.action) << ' ' << unsigned(chosen.raw_subtype) << ' '
                      << (chosen.story_candidate ? unsigned(*chosen.story_candidate) : 0u) << ' '
                      << (script ? int(*script) : -1) << ' '
                      << (repeat ? int(*repeat) : -1) << ' '
                      << unsigned(s->scheduling->special_flags) << ' '
                      << unsigned(s->recovery->special_owner_flags) << ' '
                      << unsigned(s->current.clock.script_flags) << ' '
                      << unsigned(s->current.field.roster[12].stamina) << ' '
                      << unsigned(s->current.field.roster[20].stamina) << ' '
                      << unsigned(s->current.field.roster[21].stamina) << '\n';
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_replay_checkpoint_batch(const captain::ShotContent& content, const char* pack_path) {
    if (!content.world_step || !content.classic_fixtures || !content.classic_progression ||
        !content.classic_fixture_restarts || !content.action_menu || !content.goal_foul ||
        !content.goal_foul_menu || !content.experience) {
        return 2;
    }

    auto read_raw_file = [](const char* path) -> std::string {
        std::ifstream f(path, std::ios::binary);
        if (!f) throw std::invalid_argument("Missing pack file");
        return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    };
    auto try_read_raw = [](const std::string& path) -> std::optional<std::string> {
        std::ifstream f(path, std::ios::binary);
        if (!f) return std::nullopt;
        return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    };
    const std::string pack_str(pack_path);
    const auto slash_pos = pack_str.find_last_of("/\\");
    const std::string pack_dir = slash_pos == std::string::npos ? std::string() : pack_str.substr(0u, slash_pos + 1u);
    const std::string raw_pack = read_raw_file(pack_path);
    const auto raw_pdist = try_read_raw(pack_dir + "pass-distance-20261109.cmjpdist");
    const auto raw_vel = try_read_raw(pack_dir + "shot-velocity-20261111.cmjball");
    const auto pack_id = captain::match_content_identity(raw_pack, raw_pdist, raw_vel);
    std::optional<captain::PassDistanceContent> pdist_content;
    if (raw_pdist) {
        std::istringstream is(*raw_pdist, std::ios::binary);
        pdist_content = captain::read_pass_distance_content(is);
    }
    std::optional<captain::BallVelocityContent> vel_content;
    if (raw_vel) {
        std::istringstream is(*raw_vel, std::ios::binary);
        vel_content = captain::read_ball_velocity_content(is);
    }

    auto number = [](const std::string& token, std::uint32_t& out) -> bool {
        if (token.empty()) return false;
        unsigned long value = 0;
        const auto parsed = std::from_chars(token.data(), token.data() + token.size(), value);
        if (parsed.ec != std::errc{} || parsed.ptr != token.data() + token.size()) return false;
        out = static_cast<std::uint32_t>(value);
        return true;
    };

    auto selected = std::make_unique<captain::ShotContent>();
    auto match_content = std::make_unique<captain::MatchContent>();
    auto roster_state = std::make_unique<captain::ClassicFixtureRosterState>();
    auto rt_live = std::make_unique<captain::MatchRuntimeState>();
    auto rt_ckpt = std::make_unique<captain::MatchRuntimeState>();
    auto rt_reload = std::make_unique<captain::MatchRuntimeState>();
    auto sess_reload = std::make_unique<captain::PhaseSessionState>();

    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        std::istringstream stream(line);
        std::string cmd;
        if (!(stream >> cmd)) continue;
        try {
            if (cmd == "matchflow") {
                std::array<std::uint32_t, 4> hdr{};
                std::string tok;
                for (std::size_t i = 0u; i < hdr.size(); ++i) {
                    const std::uint32_t max_v = i == 1u ? 0xFFFFFFFFu : 1024u;
                    if (!(stream >> tok) || !number(tok, hdr[i]) || hdr[i] > max_v) return 1;
                }
                const auto stage = static_cast<std::uint8_t>(hdr[0]);
                const std::uint32_t seed = hdr[1];
                const std::size_t steps = hdr[2];
                const std::size_t ckpt = hdr[3];
                if (stage >= 34u || steps == 0u || ckpt >= steps) throw std::invalid_argument("Invalid matchflow bounds");
                std::vector<std::uint8_t> masks(steps, 0u);
                for (std::size_t i = 0u; i < steps; ++i) {
                    std::uint32_t m = 0u;
                    if (!(stream >> tok) || !number(tok, m) || m > 255u) return 1;
                    masks[i] = static_cast<std::uint8_t>(m);
                }
                if (stream >> tok) return 1;

                *roster_state = captain::ClassicFixtureRosterState{};
                roster_state->reserves = std::array<captain::FieldPlayerState, 10>{};
                roster_state->experience.totals.fill(0u);
                roster_state->experience.totals[10] = 256u;
                for (std::uint8_t id = 0u; id < 11u; ++id) {
                    roster_state->field.roster[id].type = content.classic_fixtures->home_seeds[id];
                }
                roster_state->field.teams[0].formation = content.classic_fixtures->home_seeds[11];
                std::uint8_t highest_e4 = 0u;
                for (std::uint8_t s = 0u; s <= stage; ++s) {
                    captain::select_classic_fixture_content_into(content, s, *selected);
                    roster_state->experience.opponent_stage = s;
                    *roster_state = captain::setup_classic_original_fixture_roster(*roster_state, *selected, highest_e4);
                    *roster_state = captain::apply_classic_original_fixture_levels(*roster_state, *selected);
                    *roster_state = captain::restore_classic_original_fixture_stamina(*roster_state, *selected, std::uint8_t{0u});
                    highest_e4 = s;
                }
                *match_content = captain::MatchContent{};
                match_content->data = *selected;
                match_content->pass_distance = pdist_content;
                match_content->ball_velocity = vel_content;

                *rt_live = captain::MatchRuntimeState{};
                {
                    auto& s = rt_live->session;
                    const auto team = static_cast<std::uint8_t>(stage + 3u);
                    s.current.field = captain::reset_classic_interval_field_scratch(roster_state->field);
                    for (auto& m : s.current.field.motion) m.status = 0u;
                    for (auto& k : s.current.field.keepers) { k.penalty = 0u; k.stun = 0u; }
                    s.current.clock = {captain::original_classic_regulation_half_clock(team), 0u, 0u, 0u, 0u};
                    s.experience = roster_state->experience;
                    s.recovery = captain::RecoveryContext{};
                    s.recovery->game_mode = roster_state->game_mode;
                    s.action = captain::ActionContext{};
                    s.control = captain::ControlContext{};
                    s.scheduling = captain::SchedulingContext{};
                    s.score = captain::MatchScoreContext{};
                    s.keeper_menu_action = std::uint8_t{0u};
                    s.human_defense_choices = captain::HumanDefenseChoices{};
                    s.physical_ball_distance62b = std::uint8_t{0u};
                    s.area_sequence_result = 0u;
                    s.saved_ball_flight_flag = 0u;
                    s.special_move_context = captain::SpecialMoveSessionContext{};
                    s.special_move_context->story_stage2b = team;
                    s.special_move_context->flags448 = std::uint8_t{0u};
                    s.special_move_context->cursor622 = std::uint8_t{0u};
                    s.lifecycle = captain::ClassicMatchLifecycleContext{};
                    s.lifecycle->stage = captain::ClassicMatchLifecycleStage::opening_kickoff;
                    s.lifecycle->period27 = std::uint8_t{0u};
                    s.lifecycle->opponent2b = team;
                    s.campaign = captain::ClassicCampaignSessionContext{};
                    s.campaign->reserves = roster_state->reserves;
                    s.campaign->misugi44d = std::uint8_t{0u};
                    s.phase = captain::FieldSessionPhase::goal_kickoff_pending;

                    rt_live->mode = captain::MatchTimingMode::provisional_demo;
                    rt_live->demo_rng = seed ? seed : 1u;
                    rt_live->ball_fraction = captain::MatchBallFraction{0u, 0u};
                    rt_live->retained_defense_action = std::uint8_t{0u};
                    rt_live->random_memory.bytes[0xe4] = stage;
                    rt_live->random_memory.known[0xe4] = true;
                    captain::project_field_random_memory(s.current.field, rt_live->random_memory);
                }
                match_content->period_transition.reset();
                captain::validate_match_runtime(*rt_live);
                std::string ckpt_match_bytes;
                std::string ckpt_sess_bytes;
                bool ckpt_captured = false;
                bool ckpt_roundtrip_ok = true;
                bool atomic_corrupt_ok = true;
                std::size_t actual_steps = 0u;

                captain::ClientButtons buttons_live{};
                captain::ClientButtons buttons_ckpt{};
                for (std::size_t i = 0u; i < steps; ++i) {
                    buttons_live.clear();
                    if (masks[i]) buttons_live.press(masks[i]);
                    const auto smp = buttons_live.take(*rt_live);
                    if (!captain::classic_host_can_step(rt_live->session, smp.pressed)) break;
                    const bool ack = captain::is_placeholder_presentation_pending(rt_live->session);
                    const auto inp = captain::client_input(*rt_live, smp.held, smp.pressed, ack);
                    auto res = std::make_unique<captain::MatchStepResult>(captain::step_match(*rt_live, inp, *match_content));
                    if (res->unsupported) break;
                    *rt_live = std::move(res->state);
                    ++actual_steps;

                    if (i == ckpt) {
                        ckpt_match_bytes = serialize_match_bytes(*rt_live, pack_id);
                        ckpt_sess_bytes = serialize_phase_bytes(rt_live->session);
                        std::istringstream im(ckpt_match_bytes, std::ios::binary);
                        *rt_ckpt = captain::load_match_save(im, pack_id);
                        std::istringstream is(ckpt_sess_bytes, std::ios::binary);
                        *sess_reload = captain::load_phase_session(is);
                        ckpt_roundtrip_ok = bytes_memcmp_equal(serialize_match_bytes(*rt_ckpt, pack_id), ckpt_match_bytes) &&
                                            bytes_memcmp_equal(serialize_phase_bytes(*sess_reload), ckpt_sess_bytes);
                        buttons_ckpt = buttons_live;

                        // Atomic corrupt CMJMATCH & CMJSESSION rejection checks
                        *rt_reload = *rt_ckpt;
                        std::string bad_m = ckpt_match_bytes;
                        bad_m[bad_m.size() / 2u] ^= 0x5Au;
                        try {
                            std::istringstream ibm(bad_m, std::ios::binary);
                            *rt_reload = captain::load_match_save(ibm, pack_id);
                            atomic_corrupt_ok = false;
                        } catch (const std::exception&) {
                            atomic_corrupt_ok = atomic_corrupt_ok &&
                                bytes_memcmp_equal(serialize_match_bytes(*rt_reload, pack_id), ckpt_match_bytes);
                        }
                        std::string bad_s = ckpt_sess_bytes;
                        bad_s[0] ^= 0xFFu;
                        try {
                            std::istringstream ibs(bad_s, std::ios::binary);
                            *sess_reload = captain::load_phase_session(ibs);
                            atomic_corrupt_ok = false;
                        } catch (const std::exception&) {
                            atomic_corrupt_ok = atomic_corrupt_ok &&
                                bytes_memcmp_equal(serialize_phase_bytes(*sess_reload), ckpt_sess_bytes);
                        }
                        ckpt_captured = true;
                    } else if (ckpt_captured) {
                        buttons_ckpt.clear();
                        if (masks[i]) buttons_ckpt.press(masks[i]);
                        const auto smp_c = buttons_ckpt.take(*rt_ckpt);
                        if (!captain::classic_host_can_step(rt_ckpt->session, smp_c.pressed)) {
                            ckpt_roundtrip_ok = false;
                            break;
                        }
                        const bool ack_c = captain::is_placeholder_presentation_pending(rt_ckpt->session);
                        const auto inp_c = captain::client_input(*rt_ckpt, smp_c.held, smp_c.pressed, ack_c);
                        auto res_c = std::make_unique<captain::MatchStepResult>(captain::step_match(*rt_ckpt, inp_c, *match_content));
                        if (res_c->unsupported) {
                            ckpt_roundtrip_ok = false;
                            break;
                        }
                        *rt_ckpt = std::move(res_c->state);
                    }
                }

                bool final_replay_ok = ckpt_captured && ckpt_roundtrip_ok;
                if (final_replay_ok) {
                    const std::string live_end = serialize_match_bytes(*rt_live, pack_id);
                    const std::string ckpt_end = serialize_match_bytes(*rt_ckpt, pack_id);
                    const std::string live_send = serialize_phase_bytes(rt_live->session);
                    const std::string ckpt_send = serialize_phase_bytes(rt_ckpt->session);
                    final_replay_ok = bytes_memcmp_equal(live_end, ckpt_end) &&
                                      bytes_memcmp_equal(live_send, ckpt_send);
                }

                std::cout << actual_steps << ' '
                          << static_cast<unsigned>(rt_live->session.phase) << ' '
                          << static_cast<unsigned>(rt_live->session.current.clock.remaining) << ' '
                          << static_cast<unsigned>(rt_live->session.current.field.ball_x) << ' '
                          << static_cast<unsigned>(rt_live->session.current.field.ball_y) << ' '
                          << (ckpt_captured ? 1u : 0u) << ' '
                          << (final_replay_ok ? 1u : 0u) << ' '
                          << (atomic_corrupt_ok ? 1u : 0u) << '\n';
            } else if (cmd == "periodetpk") {
                std::array<std::uint32_t, 6> v{};
                std::string tok;
                for (std::size_t i = 0u; i < v.size(); ++i) {
                    if (!(stream >> tok) || !number(tok, v[i]) || v[i] > 255u) return 1;
                }
                if (stream >> tok) return 1;
                const auto stage = static_cast<std::uint8_t>(v[0]);
                if (stage >= 34u) throw std::invalid_argument("Invalid stage");
                const auto h_goals = static_cast<std::uint8_t>(v[1]);
                const auto a_goals = static_cast<std::uint8_t>(v[2]);
                const auto r1 = static_cast<std::uint8_t>(v[3]);
                const auto pk_mask_h = static_cast<std::uint8_t>(v[4]);
                const auto pk_mask_a = static_cast<std::uint8_t>(v[5]);

                captain::select_classic_fixture_content_into(content, stage, *selected);
                captain::ClassicMatchFixtureSpec spec{};
                spec.campaign = content.classic_progression->campaign_by_stage[stage];
                spec.opponent_stage = stage;
                spec.half_clock = captain::original_classic_regulation_half_clock(static_cast<std::uint8_t>(stage + 3u));
                for (std::uint8_t i = 0u; i < 11u; ++i) {
                    spec.home_lineup[i] = {static_cast<std::uint8_t>(i == 10u ? 1u : (i + 2u)), 5u, std::nullopt};
                    spec.away_lineup[i] = {static_cast<std::uint8_t>(i == 0u ? 0u : 5u), 5u, std::nullopt};
                }
                *sess_reload = captain::create_classic_match_session(
                    spec, selected->field_players, selected->goalkeepers, *selected->world_step);
                sess_reload->current.clock.remaining = 0u;

                const captain::MatchScoreContext score{h_goals, a_goals, 0u};
                const captain::ClassicOriginalPeriodContext orig{stage, static_cast<std::uint8_t>(stage + 3u), 0u, r1};

                bool memcmp_all_ok = true;
                std::array<unsigned, 4> actions{255u, 255u, 255u, 255u};
                std::array<unsigned, 4> next_clocks{0u, 0u, 0u, 0u};
                captain::FieldPhaseState fstate = sess_reload->current.field;

                static constexpr std::array<captain::ClassicMatchPeriod, 4> kPeriods{
                    captain::ClassicMatchPeriod::first_half,
                    captain::ClassicMatchPeriod::second_half,
                    captain::ClassicMatchPeriod::extra_first_half,
                    captain::ClassicMatchPeriod::extra_second_half,
                };
                std::optional<captain::ClassicPeriodResolution> last_res;
                for (std::size_t p = 0u; p < 4u; ++p) {
                    const auto res = captain::resolve_original_classic_period_end(kPeriods[p], score, orig);
                    actions[p] = static_cast<unsigned>(res.action);
                    next_clocks[p] = res.next_clock_remaining;
                    last_res = res;
                    if (res.action == captain::ClassicPeriodActionKind::start_next_period) {
                        fstate = captain::prepare_classic_next_period_field(
                            fstate, res, selected->field_players, selected->goalkeepers, *selected->world_step, orig, 0u);
                        *rt_live = captain::MatchRuntimeState{};
                        rt_live->mode = captain::MatchTimingMode::provisional_demo;
                        rt_live->demo_rng = 700u + static_cast<std::uint32_t>(p);
                        rt_live->session = *sess_reload;
                        rt_live->session.current.field = fstate;
                        rt_live->session.current.field.ball_owner = static_cast<std::uint8_t>(fstate.side == 0u ? 9u : 20u);
                        rt_live->session.current.clock.remaining = res.next_clock_remaining;
                        rt_live->session.score = score;
                        rt_live->session.action->action = std::uint8_t{1u};
                        rt_live->session.lifecycle->stage = captain::ClassicMatchLifecycleStage::timed_match;
                        rt_live->session.lifecycle->period27 = static_cast<std::uint8_t>(*res.next_period);
                        rt_live->session.phase = captain::FieldSessionPhase::field;
                        rt_live->ball_fraction = captain::MatchBallFraction{0u, 0u};
                        rt_live->retained_defense_action = std::uint8_t{0u};
                        rt_live->random_memory.bytes[0xe4] = stage;
                        rt_live->random_memory.known[0xe4] = true;
                        captain::project_field_random_memory(rt_live->session.current.field, rt_live->random_memory);
                        const std::string b_m = serialize_match_bytes(*rt_live, pack_id);
                        std::istringstream i_m(b_m, std::ios::binary);
                        *rt_reload = captain::load_match_save(i_m, pack_id);
                        memcmp_all_ok = memcmp_all_ok && bytes_memcmp_equal(serialize_match_bytes(*rt_reload, pack_id), b_m);
                    } else {
                        break;
                    }
                }

                unsigned pk_winner = 255u, pk_h = 0u, pk_a = 0u, pk_first = 255u;
                if (last_res && last_res->action == captain::ClassicPeriodActionKind::start_penalty_shootout) {
                    pk_first = last_res->penalty_first_kicker_side ? static_cast<unsigned>(*last_res->penalty_first_kicker_side) : 255u;
                    auto pk = captain::begin_classic_penalty_shootout(static_cast<std::uint8_t>(pk_first == 11u ? 11u : 0u));
                    for (unsigned turn = 0u; turn < 16u && !pk.complete; ++turn) {
                        const bool is_home = (pk.current_side == 0u);
                        const unsigned idx = is_home ? pk.home_taken : pk.away_taken;
                        const bool scored = ((is_home ? pk_mask_h : pk_mask_a) >> (idx & 7u)) & 1u;
                        pk = captain::record_classic_penalty_kick(pk, scored);
                    }
                    pk_h = pk.home_scored;
                    pk_a = pk.away_scored;
                    pk_winner = pk.winner ? static_cast<unsigned>(*pk.winner) : 255u;
                }

                std::cout << actions[0] << ' ' << actions[1] << ' ' << actions[2] << ' ' << actions[3] << ' '
                          << next_clocks[0] << ' ' << next_clocks[1] << ' ' << next_clocks[2] << ' '
                          << pk_first << ' ' << pk_h << ' ' << pk_a << ' ' << pk_winner << ' '
                          << (memcmp_all_ok ? 1u : 0u) << '\n';
            } else {
                return 1;
            }
        } catch (const std::invalid_argument&) {
            std::cout << "reject\n";
        } catch (const std::runtime_error&) {
            std::cout << "reject\n";
        } catch (const std::out_of_range&) {
            std::cout << "reject\n";
        }
    }
    return std::cin.bad() ? 1 : 0;
}

int run_foul_and_clock_pack_batch(const char* mode, const char* pack_path) {
    if (!mode || !pack_path) return 2;
    const std::string mode_str(mode);
    std::ifstream source(pack_path, std::ios::binary);
    if (!source) return 2;
    std::unique_ptr<captain::ShotContent> content;
    try {
        content = std::make_unique<captain::ShotContent>(captain::load_shot_content(source));
    } catch (const std::invalid_argument&) {
        return 2;
    }
    if (mode_str == "foulregion") {
        if (!content->boundary_foul_regions) return 2;
        std::string line;
        while (std::getline(std::cin, line)) {
            std::istringstream stream(line);
            std::array<std::uint32_t, 3> v{};
            if (!read_fields(stream, v)) return 1;
            try {
                const auto region = captain::select_boundary_foul_formation(
                    static_cast<std::uint8_t>(v[0]), static_cast<std::uint8_t>(v[1]),
                    static_cast<std::uint8_t>(v[2]), *content->boundary_foul_regions);
                std::cout << (region ? static_cast<unsigned>(*region) : 255u) << '\n';
            } catch (const std::invalid_argument&) {
                std::cout << "reject\n";
            }
        }
        return std::cin.bad() ? 1 : 0;
    }
    if (mode_str == "foulwall") {
        if (!content->boundary_foul_wall) return 2;
        std::string line;
        while (std::getline(std::cin, line)) {
            std::istringstream stream(line);
            std::array<std::uint32_t, 11> v{};
            std::string token;
            for (std::size_t i = 0; i < v.size(); ++i) {
                const std::uint32_t max_val = (i == 3u || i == 6u) ? 65535u : 255u;
                if (!(stream >> token) || !number(token, v[i]) || v[i] > max_val) return 1;
            }
            if (stream >> token) return 1;
            try {
                const auto side = static_cast<std::uint8_t>(v[0]);
                const auto first = static_cast<std::uint8_t>(v[8]);
                const auto second = static_cast<std::uint8_t>(v[9]);
                const auto style = static_cast<std::uint8_t>(v[10]);
                const auto wall_id = captain::select_foul_wall_defender(side, first);
                const captain::FieldPlayerRecord actor{
                    static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2]),
                    static_cast<std::uint8_t>(v[3] & 255u), static_cast<std::uint8_t>(v[3] >> 8u),
                    static_cast<std::uint8_t>(v[4])};
                const captain::FieldPlayerRecord wall{
                    wall_id, static_cast<std::uint8_t>(v[5]),
                    static_cast<std::uint8_t>(v[6] & 255u), static_cast<std::uint8_t>(v[6] >> 8u),
                    static_cast<std::uint8_t>(v[7])};
                const auto prep = captain::prepare_foul_wall(
                    actor, wall, side, first, second, content->field_players, content->attack, content->defense);
                const auto cmp = captain::compare_foul_wall(
                    {prep.attack.action_power.power, prep.defense.base_strength, side, first, second, style,
                     prep.attack.energy.weakened},
                    *content->boundary_foul_wall);
                std::cout << static_cast<unsigned>(wall_id) << ' '
                          << static_cast<unsigned>(prep.attack.energy.stamina) << ' '
                          << static_cast<unsigned>(prep.attack.action_power.power) << ' '
                          << static_cast<unsigned>(prep.attack.action_power.subtype) << ' '
                          << static_cast<unsigned>(cmp.defender_power) << ' '
                          << static_cast<unsigned>(cmp.strength) << ' '
                          << static_cast<unsigned>(cmp.score) << ' '
                          << static_cast<unsigned>(cmp.result_code) << ' '
                          << (cmp.special ? 1u : 0u) << '\n';
            } catch (const std::invalid_argument&) {
                std::cout << "reject\n";
            }
        }
        return std::cin.bad() ? 1 : 0;
    }
    if (mode_str == "goalfoul") {
        if (!content->goal_foul) return 2;
        const auto& goal = *content->goal_foul;
        std::string line;
        while (std::getline(std::cin, line)) {
            std::istringstream stream(line);
            std::string cmd;
            if (!(stream >> cmd)) return 1;
            try {
                if (cmd == "choose") {
                    std::array<std::uint32_t, 4> v{};
                    if (!read_fields(stream, v)) return 1;
                    const auto r = captain::choose_goal_foul_actions(
                        static_cast<std::uint8_t>(v[0]), static_cast<std::uint8_t>(v[1]),
                        static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[3]), goal);
                    std::cout << static_cast<unsigned>(r.attack) << ' '
                              << static_cast<unsigned>(r.defense) << '\n';
                } else if (cmd == "attack") {
                    std::array<std::uint32_t, 9> v{};
                    if (!read_fields(stream, v)) return 1;
                    const captain::FieldPlayerRecord actor{
                        static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2]),
                        static_cast<std::uint8_t>(v[3]), static_cast<std::uint8_t>(v[4]),
                        static_cast<std::uint8_t>(v[5])};
                    const auto prepared = captain::prepare_goal_foul_attack(
                        actor, static_cast<std::uint8_t>(v[0]), static_cast<std::uint8_t>(v[6]),
                        static_cast<std::uint8_t>(v[7]), static_cast<std::uint8_t>(v[8]),
                        content->field_players, content->attack.strength_curve, goal);
                    const auto& p = prepared.preparation;
                    const auto& e = prepared.energy;
                    std::cout << static_cast<unsigned>(prepared.profile.effective_type) << ' '
                              << static_cast<unsigned>(prepared.profile.profile_id) << ' '
                              << static_cast<unsigned>(p.skill_selector) << ' '
                              << static_cast<unsigned>(p.skill_index) << ' '
                              << static_cast<unsigned>(p.base_strength) << ' '
                              << static_cast<unsigned>(p.move_effect) << ' '
                              << static_cast<unsigned>(p.stamina_cost) << ' '
                              << static_cast<unsigned>(e.stamina) << ' '
                              << static_cast<unsigned>(e.cost) << ' '
                              << (e.weakened ? 1u : 0u) << ' '
                              << (e.carry ? 1u : 0u) << ' '
                              << static_cast<unsigned>(prepared.move_flags) << ' '
                              << static_cast<unsigned>(prepared.action_power.power) << ' '
                              << static_cast<unsigned>(prepared.action_power.subtype) << '\n';
                } else if (cmd == "keeper") {
                    std::array<std::uint32_t, 7> v{};
                    if (!read_fields(stream, v)) return 1;
                    const captain::FieldPlayerRecord keeper{
                        static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2]),
                        static_cast<std::uint8_t>(v[3]), static_cast<std::uint8_t>(v[4]),
                        static_cast<std::uint8_t>(v[5])};
                    const auto p = captain::prepare_goal_foul_keeper(
                        keeper, static_cast<std::uint8_t>(v[0]), static_cast<std::uint8_t>(v[6]),
                        content->goalkeepers, content->attack.strength_curve, goal);
                    std::cout << static_cast<unsigned>(p.skill_selector) << ' '
                              << static_cast<unsigned>(p.skill_index) << ' '
                              << static_cast<unsigned>(p.base_strength) << ' '
                              << static_cast<unsigned>(p.move_effect) << ' '
                              << static_cast<unsigned>(p.stamina_cost) << '\n';
                } else if (cmd == "compare") {
                    std::array<std::uint32_t, 10> v{};
                    if (!read_fields(stream, v, 2)) return 1;
                    captain::GoalFoulComparisonInput sample{};
                    sample.attack_power = static_cast<std::uint16_t>(v[0]);
                    sample.keeper_power = static_cast<std::uint16_t>(v[1]);
                    sample.side = static_cast<std::uint8_t>(v[2]);
                    sample.attack_action = static_cast<std::uint8_t>(v[3]);
                    sample.defense_action = static_cast<std::uint8_t>(v[4]);
                    sample.first = static_cast<std::uint8_t>(v[5]);
                    sample.second = static_cast<std::uint8_t>(v[6]);
                    sample.keeper_timer = static_cast<std::uint8_t>(v[7]);
                    sample.keeper_penalty = static_cast<std::uint8_t>(v[8]);
                    sample.retained_distance = static_cast<std::uint8_t>(v[9]);
                    const auto r = captain::compare_goal_foul(sample, goal);
                    std::cout << static_cast<unsigned>(r.keeper_power) << ' '
                              << static_cast<unsigned>(r.strength) << ' '
                              << static_cast<unsigned>(r.subtype) << ' '
                              << static_cast<unsigned>(r.score) << ' '
                              << static_cast<unsigned>(r.result) << ' '
                              << (r.critical ? 1u : 0u) << '\n';
                } else {
                    return 1;
                }
            } catch (const std::invalid_argument&) {
                std::cout << "reject\n";
            }
        }
        return std::cin.bad() ? 1 : 0;
    }
    if (mode_str == "preparedkeeper") {
        std::string line;
        while (std::getline(std::cin, line)) {
            std::istringstream stream(line);
            std::array<std::uint32_t, 15> v{};
            std::string token;
            for (std::size_t i = 0; i < v.size(); ++i) {
                const std::uint32_t max_val = (i == 2u || i == 9u) ? 65535u : 255u;
                if (!(stream >> token) || !number(token, v[i]) || v[i] > max_val) return 1;
            }
            if (stream >> token) return 1;
            try {
                const auto side = static_cast<std::uint8_t>(v[0]);
                const auto keeper_id = static_cast<std::uint8_t>(side ^ 11u);
                captain::PreparedKeeperInput in{};
                in.player = {keeper_id, static_cast<std::uint8_t>(v[1]),
                    static_cast<std::uint8_t>(v[2] & 255u), static_cast<std::uint8_t>(v[2] >> 8u),
                    static_cast<std::uint8_t>(v[3])};
                in.side = side;
                in.defense_action = static_cast<std::uint8_t>(v[4]);
                in.defense_subtype = static_cast<std::uint8_t>(v[5]);
                in.attack_action = static_cast<std::uint8_t>(v[6]);
                in.attack_subtype = static_cast<std::uint8_t>(v[7]);
                in.incoming_energy_carry = v[8] != 0u;
                in.comparison.incoming_power = static_cast<std::uint16_t>(v[9]);
                in.comparison.roll = {0u, static_cast<std::uint8_t>(v[10]), static_cast<std::uint8_t>(v[11]),
                    content->keeper_range, content->keeper_offset, false, false, 3u, keeper_id, in.defense_subtype};
                in.comparison.critical_threshold = 243u;
                in.comparison.stored_timer = static_cast<std::uint8_t>(v[12]);
                in.comparison.elapsed = static_cast<std::uint8_t>(v[13]);
                in.comparison.stored_penalty = static_cast<std::uint8_t>(v[14]);
                in.comparison.thresholds = content->keeper_thresholds;

                const auto res = captain::prepare_goalkeeper(in, content->goalkeepers, content->keeper);
                std::cout << static_cast<unsigned>(res.profile.profile_id) << ' '
                          << static_cast<unsigned>(res.preparation.skill_selector) << ' '
                          << static_cast<unsigned>(res.preparation.base_strength) << ' '
                          << static_cast<unsigned>(res.preparation.stamina_cost) << ' '
                          << static_cast<unsigned>(res.energy.stamina) << ' '
                          << (res.energy.weakened ? 1u : 0u) << ' '
                          << static_cast<unsigned>(res.comparison.base) << ' '
                          << static_cast<unsigned>(res.comparison.strength) << ' '
                          << static_cast<unsigned>(res.comparison.score) << ' '
                          << static_cast<unsigned>(res.comparison.result_code) << ' '
                          << static_cast<unsigned>(res.comparison.subtype) << ' '
                          << (res.comparison.special ? 1u : 0u) << '\n';
            } catch (const std::invalid_argument&) {
                std::cout << "reject\n";
            }
        }
        return std::cin.bad() ? 1 : 0;
    }
    if (mode_str == "stunnedkeeper") {
        if (!content->stunned_keeper_thresholds || !content->direct_keeper_flow ||
            !content->direct_keeper_flow->dribble_result_thresholds) return 2;
        const auto stunned_th = (*content->stunned_keeper_thresholds)[0];
        const auto& dth = *content->direct_keeper_flow->dribble_result_thresholds;
        const std::array<std::uint8_t, 4> direct_cuts{dth[0], dth[1], dth[2], 0u};
        std::string line;
        while (std::getline(std::cin, line)) {
            std::istringstream stream(line);
            std::array<std::uint32_t, 1> v{};
            if (!read_fields(stream, v)) return 1;
            const auto r1 = static_cast<std::uint8_t>(v[0]);
            const unsigned stunned_res = r1 < stunned_th ? 1u : 0u;
            const unsigned direct_res = captain::classify_score(r1, direct_cuts);
            std::cout << stunned_res << ' ' << direct_res << '\n';
        }
        return std::cin.bad() ? 1 : 0;
    }
    if (mode_str == "fixtureselect") {
        auto selected = std::make_unique<captain::ShotContent>();
        std::string line;
        while (std::getline(std::cin, line)) {
            std::istringstream stream(line);
            std::array<std::uint32_t, 3> v{};
            if (!read_fields(stream, v)) return 1;
            try {
                captain::select_classic_fixture_content_into(*content, static_cast<std::uint8_t>(v[0]), *selected);
                const auto chosen = captain::choose_boundary_corner(
                    static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2]), *selected->boundary_restart);
                const auto& rec = selected->field_players.team_types;
                std::cout << v[0] << ' ' << static_cast<unsigned>(rec[0] & 3u) << ' '
                          << static_cast<unsigned>(rec[6]) << ' ' << static_cast<unsigned>(rec[7]) << ' '
                          << static_cast<unsigned>(rec[8]) << ' ' << static_cast<unsigned>(chosen.formation) << ' '
                          << static_cast<unsigned>(chosen.taker) << ' ' << static_cast<unsigned>(chosen.candidate) << ' '
                          << static_cast<unsigned>(chosen.recipient_row) << ' ' << rec.size() << '\n';
            } catch (const std::invalid_argument&) {
                std::cout << "reject\n";
            }
        }
        return std::cin.bad() ? 1 : 0;
    }
    if (mode_str == "periodstamina") {
        if (!content->world_step) return 2;
        auto field = std::make_unique<captain::FieldPhaseState>();
        std::string line;
        while (std::getline(std::cin, line)) {
            std::istringstream stream(line);
            std::array<std::uint32_t, 67> v{};
            std::string token;
            for (std::size_t i = 0; i < v.size(); ++i) {
                const std::uint32_t max_val = (i >= 1u && (i - 1u) % 3u == 2u) ? 65535u : 255u;
                if (!(stream >> token) || !number(token, v[i]) || v[i] > max_val) return 1;
            }
            if (stream >> token) return 1;
            *field = captain::FieldPhaseState{};
            for (std::size_t slot = 0; slot < 22u; ++slot) {
                field->roster[slot] = {
                    static_cast<std::uint8_t>(v[1u + 3u * slot]),
                    static_cast<std::uint8_t>(v[2u + 3u * slot]),
                    static_cast<std::uint16_t>(v[3u + 3u * slot])};
            }
            try {
                const auto next = captain::restore_period_stamina(
                    *field, static_cast<std::uint8_t>(v[0]),
                    content->field_players, content->goalkeepers, *content->world_step);
                for (std::size_t slot = 0; slot < 22u; ++slot) {
                    if (slot) std::cout << ' ';
                    std::cout << static_cast<unsigned>(next.roster[slot].stamina);
                }
                std::cout << '\n';
            } catch (const std::invalid_argument&) {
                std::cout << "reject\n";
            }
        }
        return std::cin.bad() ? 1 : 0;
    }
    if (mode_str == "xpcurve") {
        if (!content->classic_progression) return 2;
        const auto& levels = content->classic_progression->levels;
        std::string line;
        while (std::getline(std::cin, line)) {
            std::istringstream stream(line);
            std::array<std::uint32_t, 2> v{};
            std::string token;
            if (!(stream >> token) || !number(token, v[0]) || v[0] > 255u) return 1;
            if (!(stream >> token) || !number(token, v[1]) || v[1] > 65535u) return 1;
            if (stream >> token) return 1;
            try {
                const auto r = captain::assign_classic_level(
                    static_cast<std::uint8_t>(v[0]), static_cast<std::uint16_t>(v[1]), levels);
                std::cout << static_cast<unsigned>(r.level) << ' ' << (r.changed ? 1u : 0u) << '\n';
            } catch (const std::invalid_argument&) {
                std::cout << "reject\n";
            }
        }
        return std::cin.bad() ? 1 : 0;
    }
    if (mode_str == "rosterlevels") {
        if (!content->classic_progression || !content->experience) return 2;
        auto players = std::make_unique<captain::ClassicOriginalLevelPlayers>();
        auto xp = std::make_unique<captain::ExperienceState>();
        std::string line;
        while (std::getline(std::cin, line)) {
            std::istringstream stream(line);
            std::array<std::uint32_t, 55> v{};
            std::string token;
            for (std::size_t i = 0; i < v.size(); ++i) {
                const std::uint32_t max_val = ((i >= 1u && i <= 11u) || i == 54u) ? 65535u : 255u;
                if (!(stream >> token) || !number(token, v[i]) || v[i] > max_val) return 1;
            }
            if (stream >> token) return 1;
            *xp = captain::ExperienceState{};
            if (v[0] >= 34u) return 1;
            xp->opponent_stage = static_cast<std::uint8_t>(v[0]);
            xp->campaign = content->classic_progression->campaign_by_stage[v[0]];
            for (std::size_t i = 0; i < 11u; ++i) {
                xp->totals[i] = static_cast<std::uint16_t>(v[1u + i]);
            }
            for (std::size_t i = 0; i < 21u; ++i) {
                (*players)[i].type = static_cast<std::uint8_t>(v[12u + 2u * i]);
                (*players)[i].level = static_cast<std::uint8_t>(v[13u + 2u * i]);
            }
            try {
                const auto prog = captain::apply_classic_original_roster_levels(
                    *players, *xp, *content->experience, content->classic_progression->levels,
                    static_cast<std::uint16_t>(v[54]));
                for (std::size_t i = 0; i < 21u; ++i) {
                    if (i) std::cout << ' ';
                    std::cout << static_cast<unsigned>(prog.players[i].level);
                }
                std::cout << ' ' << prog.changed_types.size();
                for (const auto t : prog.changed_types) {
                    std::cout << ' ' << static_cast<unsigned>(t);
                }
                std::cout << '\n';
            } catch (const std::invalid_argument&) {
                std::cout << "reject\n";
            }
        }
        return std::cin.bad() ? 1 : 0;
    }
    if (mode_str == "captureclearance") {
        if (!content->capture_clearance) return 2;
        auto field = std::make_unique<captain::FieldPhaseState>();
        std::string line;
        while (std::getline(std::cin, line)) {
            std::istringstream stream(line);
            std::array<std::uint32_t, 4> v{};
            if (!read_fields(stream, v)) return 1;
            *field = captain::FieldPhaseState{};
            field->side = static_cast<std::uint8_t>(v[0]);
            field->ball_x = static_cast<std::uint8_t>(v[1]);
            field->ball_y = static_cast<std::uint8_t>(v[2]);
            field->random_first = static_cast<std::uint8_t>(v[3]);
            try {
                captain::apply_capture_clearance_placement(*field, *content->capture_clearance);
                std::cout << static_cast<unsigned>(field->side) << ' '
                          << static_cast<unsigned>(field->ball_x) << ' '
                          << static_cast<unsigned>(field->ball_y) << ' '
                          << static_cast<unsigned>(field->ball_cell) << ' '
                          << static_cast<unsigned>(content->capture_clearance->distance_adjustment) << '\n';
            } catch (const std::invalid_argument&) {
                std::cout << "reject\n";
            }
        }
        return std::cin.bad() ? 1 : 0;
    }
    if (mode_str == "postmatch") {
        if (!content->classic_result_routes || !content->experience || !content->classic_progression) return 2;
        auto state = std::make_unique<captain::PhaseSessionState>();
        std::string line;
        while (std::getline(std::cin, line)) {
            std::istringstream stream(line);
            std::array<std::uint32_t, 27> v{};
            std::string token;
            for (std::size_t i = 0; i < v.size(); ++i) {
                const std::uint32_t max_val = (i >= 4u && i <= 15u) ? 65535u : 255u;
                if (!(stream >> token) || !number(token, v[i]) || v[i] > max_val) return 1;
            }
            if (stream >> token) return 1;
            if (v[2] > 2u || v[3] > 1u) return 1;
            try {
                if (v[0] >= 34u || v[1] > 3u) {
                    (void)captain::resolve_classic_original_result_plan(
                        static_cast<std::uint8_t>(v[0]),
                        static_cast<captain::ClassicResultRoute>(v[1]),
                        *content->classic_result_routes);
                    return 1;
                }
                const auto stage = static_cast<std::uint8_t>(v[0]);
                const auto route = static_cast<captain::ClassicResultRoute>(v[1]);
                *state = captain::PhaseSessionState{};
                state->phase = captain::FieldSessionPhase::match_result_pending;
                auto& f = state->current.field;
                f.side = 0u;
                f.ball_owner = 1u;
                f.ball_x = 128u;
                f.ball_y = 124u;
                f.ball_cell = captain::field_cell_at(128u, 124u);
                for (unsigned id = 0; id < 22u; ++id) f.roster[id] = {4u, 20u, 100u};
                state->action = captain::ActionContext{};
                state->recovery = captain::RecoveryContext{};
                state->control = captain::ControlContext{};
                state->control->controlled_player = 1u;
                state->scheduling = captain::SchedulingContext{};
                const std::uint8_t home_g = route == captain::ClassicResultRoute::home_win_scene ? 3u
                    : (route == captain::ClassicResultRoute::loss_scene ? 1u : 2u);
                const std::uint8_t away_g = route == captain::ClassicResultRoute::home_win_scene ? 1u
                    : (route == captain::ClassicResultRoute::loss_scene ? 3u : 2u);
                const std::uint8_t period27 = (route == captain::ClassicResultRoute::replay_after_draw ||
                                               route == captain::ClassicResultRoute::advance_after_draw) ? 3u : 1u;
                state->score = captain::MatchScoreContext{home_g, away_g, 199u};
                auto xp = captain::ExperienceState{};
                xp.campaign = static_cast<std::uint8_t>(v[2]);
                xp.opponent_stage = static_cast<std::uint8_t>(
                    stage + (route == captain::ClassicResultRoute::advance_after_draw ? 1u : 0u));
                for (std::size_t i = 0; i < 11u; ++i) xp.totals[i] = static_cast<std::uint16_t>(v[5u + i]);
                state->experience = xp;
                state->lifecycle = captain::ClassicMatchLifecycleContext{};
                state->lifecycle->stage = captain::ClassicMatchLifecycleStage::result_pending;
                state->lifecycle->period27 = period27;
                state->lifecycle->opening44f = std::uint8_t{0};
                state->lifecycle->opponent2b = std::uint8_t{3};
                state->lifecycle->dispatch = captain::ClassicPeriodDispatchContext{
                    period27, stage, 3u, 0u, {home_g, away_g}};
                auto camp = captain::ClassicCampaignSessionContext{};
                camp.misugi44d = static_cast<std::uint8_t>(v[3]);
                camp.reserves = std::array<captain::FieldPlayerState, 10>{};
                for (auto& p : *camp.reserves) p = {4u, 20u, 100u};
                if (xp.campaign == 2u) {
                    (*camp.reserves)[0] = {32u, 20u, static_cast<std::uint16_t>(v[4])};
                }
                captain::ClassicCompletedMatchRecord rec{};
                rec.stage = captain::ClassicCompletedMatchStage::summary;
                rec.finished_stage26 = stage;
                rec.finished_period27 = period27;
                rec.route = route;
                rec.goals = {home_g, away_g};
                camp.last_result = rec;
                state->campaign = camp;

                const auto rewards = captain::resolve_classic_original_match_rewards(
                    *state, *content->classic_result_routes, *content->experience,
                    content->classic_progression->xp_remaps);
                std::cout << (rewards.plan.ending ? 1u : 0u) << ' '
                          << (rewards.plan.stage26_written ? static_cast<unsigned>(*rewards.plan.stage26_written) : 255u) << ' '
                          << (rewards.plan.run_c578 ? 1u : 0u) << ' '
                          << (rewards.plan.run_b050 ? 1u : 0u) << ' '
                          << (rewards.plan.mode446_written ? static_cast<unsigned>(*rewards.plan.mode446_written) : 255u) << ' '
                          << (rewards.awarded_base ? static_cast<unsigned>(*rewards.awarded_base) : 0u) << ' '
                          << (rewards.misugi44d ? static_cast<unsigned>(*rewards.misugi44d) : 255u);
                for (std::size_t i = 0; i < 11u; ++i) {
                    std::cout << ' ' << static_cast<unsigned>(rewards.experience.totals[i]);
                }
                for (std::size_t i = 0; i < 10u; ++i) {
                    const auto lv = captain::assign_classic_level(
                        static_cast<std::uint8_t>(v[16u + i]),
                        rewards.experience.totals[i],
                        content->classic_progression->levels);
                    std::cout << ' ' << static_cast<unsigned>(lv.level);
                }
                std::cout << '\n';
            } catch (const std::invalid_argument&) {
                std::cout << "reject\n";
            }
        }
        return std::cin.bad() ? 1 : 0;
    }
    if (mode_str == "specialencounter") {
        if (!content->special_moves || !content->field_encounter_comparison) return 2;
        std::string line;
        while (std::getline(std::cin, line)) {
            std::istringstream stream(line);
            std::array<std::uint32_t, 26> v{};
            std::string token;
            for (std::size_t i = 0; i < v.size(); ++i) {
                const std::uint32_t max_val = (i == 6u) ? 65535u : 255u;
                if (!(stream >> token) || !number(token, v[i]) || v[i] > max_val) return 1;
            }
            if (stream >> token) return 1;
            try {
                const auto ns_val = v[0];
                const auto ns = ns_val == 0u ? captain::SpecialMoveNamespace::field_attack
                    : (ns_val == 1u ? captain::SpecialMoveNamespace::field_defense
                                    : captain::SpecialMoveNamespace::keeper);
                if (ns_val > 2u) { std::cout << "reject\n"; continue; }
                const auto action = static_cast<std::uint8_t>(v[1]);
                const auto atk_action = static_cast<std::uint8_t>(v[2]);
                const auto actor_slot = static_cast<std::uint8_t>(v[3]);
                const auto raw_type = static_cast<std::uint8_t>(v[4]);
                const auto ball_variant = static_cast<std::uint8_t>(v[5]);
                const auto stamina = static_cast<std::uint16_t>(v[6]);
                const auto level = static_cast<std::uint8_t>(v[7]);
                const auto raw_subtype = static_cast<std::uint8_t>(v[8]);
                if (ball_variant > 2u || raw_subtype > 63u || actor_slot > 21u ||
                    (ns != captain::SpecialMoveNamespace::keeper && (actor_slot == 0u || actor_slot == 11u))) {
                    std::cout << "reject\n";
                    continue;
                }
                captain::SpecialMoveSelectionInput sel_in{};
                sel_in.name_space = ns;
                sel_in.action = action;
                sel_in.raw_type = raw_type;
                sel_in.ball_variant = ball_variant;
                sel_in.mode446 = static_cast<std::uint8_t>(v[9]);
                sel_in.route621 = static_cast<std::uint8_t>(v[10]);
                sel_in.story2b = static_cast<std::uint8_t>(v[11]);
                sel_in.flags448 = static_cast<std::uint8_t>(v[12]);
                sel_in.flags449 = static_cast<std::uint8_t>(v[13]);
                for (std::size_t i = 0; i < 10u; ++i) sel_in.home_types[i] = static_cast<std::uint8_t>(v[16u + i]);
                const auto opts = captain::select_special_move_options(sel_in, *content->special_moves);
                if (ns == captain::SpecialMoveNamespace::keeper) {
                    std::cout << opts.size();
                    for (std::size_t i = 0; i < 4u; ++i) std::cout << ' ' << (i < opts.size() ? unsigned(opts[i]) : 255u);
                    std::cout << " 0 0 0 0 255 0 0 0 0 0 0\n";
                    continue;
                }
                captain::SpecialMoveMenuState menu{};
                menu.actor_slot = actor_slot;
                menu.name_space = ns;
                menu.action = action;
                menu.stage = captain::SpecialMoveMenuStage::raw_returned;
                if (raw_subtype == 0u && ns == captain::SpecialMoveNamespace::field_attack) {
                    menu.uses_chooser = false;
                    menu.chooser.result = std::uint8_t{0};
                } else if (raw_subtype == 0u) {
                    menu.uses_chooser = true;
                    menu.chooser.special_options = opts.empty() ? std::vector<std::uint8_t>{1u} : opts;
                    menu.chooser.cursor = 0u;
                    menu.chooser.result = std::uint8_t{0};
                } else {
                    menu.uses_chooser = true;
                    menu.chooser.special_options = {raw_subtype};
                    menu.chooser.cursor = 1u;
                    menu.chooser.result = raw_subtype;
                }
                const auto& table = ns == captain::SpecialMoveNamespace::field_attack ? content->attack : content->defense;
                const auto inspected = captain::inspect_special_move_menu(menu, stamina, table.moves.at(action));
                const bool aff = inspected.inspection && inspected.inspection->affordable;
                unsigned norm_sub = 255u;
                if (ns == captain::SpecialMoveNamespace::field_attack && action == 0u && aff) {
                    const auto nrm = captain::normalize_special_move_attack(inspected, ball_variant);
                    if (nrm.normalized_subtype) norm_sub = *nrm.normalized_subtype;
                }
                const auto stat_sub = static_cast<std::uint8_t>(
                    (ns == captain::SpecialMoveNamespace::field_defense && action == 0u && raw_subtype == 1u && atk_action != 0u)
                    ? 0u : raw_subtype);
                const auto prep = captain::prepare_profiled_field_defender(
                    {actor_slot, raw_type, static_cast<std::uint8_t>(stamina), static_cast<std::uint8_t>(stamina >> 8u), level},
                    content->field_players, action, ball_variant, stat_sub, table);
                const std::uint8_t side = actor_slot < 11u ? 0u : 11u;
                const auto en = captain::calculate_energy(
                    {stamina, prep.stamina_cost, raw_type, side, atk_action, raw_subtype, false, false});
                const auto cmp_atk = ns == captain::SpecialMoveNamespace::field_attack ? action : atk_action;
                const auto cmp_def = ns == captain::SpecialMoveNamespace::field_defense ? action : std::uint8_t{0};
                const auto cmp = captain::compare_defender_contact(captain::configure_field_encounter_comparison(
                    {40u, prep.base_strength, static_cast<std::uint8_t>(v[14]), static_cast<std::uint8_t>(v[15]),
                     0u, 0u, en.weakened, false, 0u, actor_slot, raw_subtype, {}},
                    cmp_atk, cmp_def, actor_slot, *content->field_encounter_comparison));
                std::cout << opts.size();
                for (std::size_t i = 0; i < 4u; ++i) std::cout << ' ' << (i < opts.size() ? unsigned(opts[i]) : 255u);
                std::cout << ' ' << (aff ? 1u : 0u)
                          << ' ' << static_cast<unsigned>(inspected.inspection ? inspected.inspection->raw_cost : 0u)
                          << ' ' << static_cast<unsigned>(inspected.inspection ? inspected.inspection->effect : 0u)
                          << ' ' << static_cast<unsigned>(inspected.inspection ? inspected.inspection->flags : 0u)
                          << ' ' << norm_sub
                          << ' ' << static_cast<unsigned>(prep.base_strength)
                          << ' ' << static_cast<unsigned>(en.cost)
                          << ' ' << static_cast<unsigned>(en.stamina)
                          << ' ' << (en.weakened ? 1u : 0u)
                          << ' ' << static_cast<unsigned>(cmp.strength)
                          << ' ' << (cmp.special ? 1u : 0u)
                          << '\n';
            } catch (const std::invalid_argument&) {
                std::cout << "reject\n";
            } catch (const std::out_of_range&) {
                std::cout << "reject\n";
            }
        }
        return std::cin.bad() ? 1 : 0;
    }
    if (mode_str == "shotchain") {
        auto in = std::make_unique<captain::CompletePreparedShotInput>();
        std::string line;
        while (std::getline(std::cin, line)) {
            std::istringstream stream(line);
            std::array<std::uint32_t, 23> v{};
            std::string token;
            for (std::size_t i = 0; i < v.size(); ++i) {
                const std::uint32_t max_val = (i == 3u || i == 10u || i == 11u || i == 17u) ? 65535u : 255u;
                if (!(stream >> token) || !number(token, v[i]) || v[i] > max_val) return 1;
            }
            if (stream >> token) return 1;
            if ((v[0] != 0u && v[0] != 11u) || v[8] > 3u) { std::cout << "reject\n"; continue; }
            try {
                *in = captain::CompletePreparedShotInput{};
                const auto side = static_cast<std::uint8_t>(v[0]);
                const auto atk_slot = static_cast<std::uint8_t>(v[1]);
                const auto opp_first = static_cast<std::uint8_t>(side == 0u ? 12u : 1u);
                const auto keeper_slot = static_cast<std::uint8_t>(side ^ 11u);
                for (auto& p : in->field.roster) p = {4u, 20u, 200u};
                if (atk_slot <= 21u) {
                    in->field.roster[atk_slot] = {static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[4]),
                                                  static_cast<std::uint16_t>(v[3])};
                }
                in->field.roster[keeper_slot] = {static_cast<std::uint8_t>(v[16]), static_cast<std::uint8_t>(v[18]),
                                                 static_cast<std::uint16_t>(v[17])};
                in->field.context.side = side;
                in->field.context.attack_action = 0u;
                in->field.context.attack_subtype = static_cast<std::uint8_t>(v[5]);
                in->field.context.comparison_content = content->field_comparison;
                in->field.ball_owner = atk_slot;
                in->attack_situation = 0u;
                in->attack_random_first = static_cast<std::uint8_t>(v[6]);
                in->attack_random_second = static_cast<std::uint8_t>(v[7]);
                in->attack_carry = false;
                for (std::uint32_t i = 0; i < v[8]; ++i) {
                    const auto did = static_cast<std::uint8_t>(opp_first + i);
                    const auto dstam = static_cast<std::uint16_t>(i == 1u ? v[11] : v[10]);
                    in->field.roster[did] = {static_cast<std::uint8_t>(v[9]), static_cast<std::uint8_t>(v[12]), dstam};
                    captain::FieldDefenseChoice ch{};
                    ch.player_id = did;
                    ch.action = static_cast<std::uint8_t>(v[13]);
                    ch.situation = 0u;
                    ch.subtype = 0u;
                    ch.comparison.random_first = static_cast<std::uint8_t>(v[14]);
                    ch.comparison.random_second = static_cast<std::uint8_t>(v[15]);
                    in->field.choices.push_back(ch);
                }
                in->keeper_action = static_cast<std::uint8_t>(v[19]);
                in->keeper_subtype = static_cast<std::uint8_t>(v[20]);
                in->keeper_energy_carry = false;
                auto& cont = in->field.continuation;
                cont.keeper.roll.random_first = static_cast<std::uint8_t>(v[21]);
                cont.keeper.roll.random_second = static_cast<std::uint8_t>(v[22]);
                cont.keeper.roll.range = content->keeper_range;
                cont.keeper.roll.offset = content->keeper_offset;
                cont.keeper.roll.context = 3u;
                cont.keeper.roll.defender_slot = keeper_slot;
                cont.keeper.roll.subtype = in->keeper_subtype;
                cont.keeper.thresholds = content->keeper_thresholds;
                cont.outcome.punch_intervals = content->punch_intervals;

                const auto r = captain::resolve_complete_prepared_shot(
                    *in, content->field_players, content->attack, content->defense,
                    content->goalkeepers, content->keeper);
                const unsigned kc = r.keeper ? 1u : 0u;
                const unsigned kb = r.keeper ? r.keeper->preparation.base_strength : 0u;
                const unsigned kcost = r.keeper ? r.keeper->energy.cost : 0u;
                const unsigned kstam = r.keeper ? r.keeper->energy.stamina : 0u;
                const unsigned kweak = (r.keeper && r.keeper->energy.weakened) ? 1u : 0u;
                const unsigned kres = (r.flow.continuation && r.flow.continuation->keeper)
                    ? r.flow.continuation->keeper->result_code : 255u;
                const unsigned ev = (r.flow.continuation && r.flow.continuation->outcome)
                    ? static_cast<unsigned>(r.flow.continuation->outcome->event) : 255u;
                const unsigned gdelta = (r.flow.continuation && r.flow.continuation->outcome)
                    ? (side == 0u ? r.flow.continuation->outcome->left_goals
                                  : r.flow.continuation->outcome->right_goals) : 0u;
                const unsigned bx = (r.flow.continuation && r.flow.continuation->outcome)
                    ? r.flow.continuation->outcome->ball_x : 0u;
                const unsigned by = (r.flow.continuation && r.flow.continuation->outcome)
                    ? r.flow.continuation->outcome->ball_y : 0u;
                const unsigned d0s = in->field.choices.size() >= 1u
                    ? r.flow.field.roster[in->field.choices[0].player_id].stamina : 0u;
                const unsigned d1s = in->field.choices.size() >= 2u
                    ? r.flow.field.roster[in->field.choices[1].player_id].stamina : 0u;
                std::cout << static_cast<unsigned>(r.attack.action_power.power) << ' '
                          << static_cast<unsigned>(r.attack.action_power.subtype) << ' '
                          << static_cast<unsigned>(r.attack.energy.stamina) << ' '
                          << (r.attack.energy.weakened ? 1u : 0u) << ' '
                          << static_cast<unsigned>(r.flow.field.result_code) << ' '
                          << static_cast<unsigned>(r.flow.field.remaining_power) << ' '
                          << r.flow.field.contacts.size() << ' '
                          << (r.flow.field.stopped ? 1u : 0u) << ' '
                          << kc << ' ' << kb << ' ' << kcost << ' ' << kstam << ' ' << kweak << ' '
                          << kres << ' ' << ev << ' ' << gdelta << ' ' << bx << ' ' << by << ' '
                          << d0s << ' ' << d1s << '\n';
            } catch (const std::invalid_argument&) {
                std::cout << "reject\n";
            } catch (const std::out_of_range&) {
                std::cout << "reject\n";
            }
        }
        return std::cin.bad() ? 1 : 0;
    }
    if (mode_str == "boundaryedges") {
        if (!content->boundary_restart) return 2;
        auto state = std::make_unique<captain::PhaseSessionState>();
        auto empty_shot = std::make_unique<captain::ShotContent>();
        std::string line;
        while (std::getline(std::cin, line)) {
            std::istringstream stream(line);
            std::array<std::uint32_t, 11> v{};
            if (!read_fields(stream, v)) return 1;
            *state = captain::PhaseSessionState{};
            state->phase = captain::FieldSessionPhase::boundary_restart;
            state->action = captain::ActionContext{};
            state->control = captain::ControlContext{};
            state->control->controlled_player = 1u;
            state->scheduling = captain::SchedulingContext{};
            state->experience = captain::ExperienceState{};
            state->recovery = captain::RecoveryContext{};
            state->recovery->ball_variant = static_cast<std::uint8_t>(v[3]);
            auto& f = state->current.field;
            f.side = static_cast<std::uint8_t>(v[0]);
            f.ball_x = static_cast<std::uint8_t>(v[1]);
            f.ball_y = static_cast<std::uint8_t>(v[2]);
            f.ball_cell = 255u;
            f.keepers[0] = {0u, 0u, static_cast<std::uint8_t>(v[6]), static_cast<std::uint8_t>(v[5])};
            f.keepers[1] = {0u, 0u, static_cast<std::uint8_t>(v[8]), static_cast<std::uint8_t>(v[7])};
            f.motion[0].status = 3u;
            f.motion[19].status = 5u;
            try {
                captain::BoundaryRestartObservation obs{};
                obs.caller_mode = static_cast<std::uint8_t>(v[4]);
                const auto adv = captain::begin_boundary_restart(*state, obs, *empty_shot);
                const auto& af = adv.state.current.field;
                bool motion_cleared = true;
                for (const auto& m : af.motion) {
                    if (m.status != 0u) { motion_cleared = false; break; }
                }
                const bool keepers_cleared = adv.keeper_y_low_cleared
                    && af.keepers[0].stun == 0u && af.keepers[0].penalty == 0u
                    && af.keepers[1].stun == 0u && af.keepers[1].penalty == 0u;
                const auto throw_taker = captain::select_boundary_throw_in_taker(
                    af.side, static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2]),
                    *content->boundary_restart);
                unsigned corner_taker = 255u;
                if (v[9] == 6u || v[9] == 7u) {
                    corner_taker = captain::choose_boundary_corner(
                        static_cast<std::uint8_t>(v[9]), static_cast<std::uint8_t>(v[10]),
                        *content->boundary_restart).taker;
                }
                std::cout << (adv.boundary ? static_cast<unsigned>(*adv.boundary) : 255u) << ' '
                          << static_cast<unsigned>(adv.state.boundary_restart->caller) << ' '
                          << static_cast<unsigned>(af.side) << ' '
                          << static_cast<unsigned>(af.ball_owner) << ' '
                          << static_cast<unsigned>(af.ball_x) << ' '
                          << static_cast<unsigned>(af.ball_y) << ' '
                          << static_cast<unsigned>(af.ball_cell) << ' '
                          << static_cast<unsigned>(adv.state.recovery->ball_variant) << ' '
                          << (adv.presentation.empty() ? 255u : static_cast<unsigned>(adv.presentation[0].id)) << ' '
                          << (motion_cleared ? 1u : 0u) << ' '
                          << (keepers_cleared ? 1u : 0u) << ' '
                          << static_cast<unsigned>(throw_taker) << ' '
                          << corner_taker << '\n';
            } catch (const std::invalid_argument&) {
                std::cout << "reject\n";
            }
        }
        return std::cin.bad() ? 1 : 0;
    }
    if (mode_str == "tacticssubs") {
        if (!content->world_step) return 2;
        auto field = std::make_unique<captain::FieldPhaseState>();
        auto bench = std::make_unique<captain::ClassicBenchState>();
        std::string line;
        while (std::getline(std::cin, line)) {
            std::istringstream stream(line);
            std::string cmd;
            if (!(stream >> cmd)) return 1;
            try {
                if (cmd == "init") {
                    std::array<std::uint32_t, 21> v{};
                    if (!read_fields(stream, v)) return 1;
                    *bench = captain::ClassicBenchState{};
                    bench->campaign = 2u;
                    for (std::size_t j = 0; j < captain::kClassicBenchSlotCount; ++j) {
                        bench->slots[j] = {static_cast<std::uint8_t>(v[1u + 2u * j]),
                                           static_cast<std::uint8_t>(v[2u + 2u * j]), 0u};
                    }
                    const auto next = captain::initialize_classic_bench_stamina(
                        *bench, static_cast<std::uint8_t>(v[0]),
                        content->field_players, content->goalkeepers, *content->world_step);
                    for (std::size_t j = 0; j < captain::kClassicBenchSlotCount; ++j) {
                        if (j) std::cout << ' ';
                        std::cout << static_cast<unsigned>(next.slots[j].stamina);
                    }
                    std::cout << '\n';
                } else if (cmd == "swap") {
                    std::array<std::uint32_t, 3> v{};
                    if (!read_fields(stream, v)) return 1;
                    *field = captain::FieldPhaseState{};
                    for (std::uint8_t s = 1u; s <= 10u; ++s) {
                        field->roster[s] = {static_cast<std::uint8_t>(s + 1u), 5u, static_cast<std::uint16_t>(100u + s)};
                        field->motion[s - 1u].x = static_cast<std::uint16_t>((50u + s) << 8u);
                    }
                    const auto next = captain::swap_classic_active_outfield_slots(
                        *field, static_cast<std::uint8_t>(v[0]), static_cast<std::uint8_t>(v[1]), v[2] != 0u);
                    const auto sa = static_cast<std::size_t>(v[0]);
                    const auto sb = static_cast<std::size_t>(v[1]);
                    std::cout << static_cast<unsigned>(next.roster[sa].type) << ' '
                              << static_cast<unsigned>(next.roster[sb].type) << ' '
                              << static_cast<unsigned>(next.motion[sa - 1u].x >> 8u) << ' '
                              << static_cast<unsigned>(next.motion[sb - 1u].x >> 8u) << '\n';
                } else if (cmd == "shape") {
                    std::array<std::uint32_t, 3> v{};
                    if (!read_fields(stream, v)) return 1;
                    *field = captain::FieldPhaseState{};
                    const auto next = captain::apply_classic_team_tactics(
                        *field, static_cast<std::uint8_t>(v[0]),
                        {static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2])});
                    std::cout << static_cast<unsigned>(next.teams[0].formation) << ' '
                              << static_cast<unsigned>(next.teams[0].defense_tactic) << ' '
                              << static_cast<unsigned>(next.teams[1].formation) << ' '
                              << static_cast<unsigned>(next.teams[1].defense_tactic) << '\n';
                } else if (cmd == "rotate") {
                    std::array<std::uint32_t, 8> v{};
                    if (!read_fields(stream, v)) return 1;
                    *field = captain::FieldPhaseState{};
                    *bench = captain::ClassicBenchState{};
                    bench->campaign = static_cast<std::uint8_t>(v[0]);
                    for (std::uint8_t s = 0u; s < 11u; ++s) {
                        field->roster[s] = {static_cast<std::uint8_t>(s + 1u), 5u, static_cast<std::uint16_t>(200u + s)};
                        if (s > 0u) field->motion[s - 1u].x = static_cast<std::uint16_t>((64u + s) << 8u);
                    }
                    for (std::size_t j = 0; j < 8u; ++j) {
                        bench->slots[j] = {static_cast<std::uint8_t>(25u + j), 5u, 0u};
                    }
                    bench->slots[8] = {20u, 5u, 0u};
                    bench->slots[9] = {21u, 5u, 0u};
                    *bench = captain::initialize_classic_bench_stamina(
                        *bench, static_cast<std::uint8_t>(v[1]),
                        content->field_players, content->goalkeepers, *content->world_step);
                    const unsigned bench7_init = bench->slots[captain::kClassicMisugiBenchIndex].stamina;
                    std::array<unsigned, 3> step_ok{};
                    unsigned reentry_rejected_ok = 0u;
                    bool coords_ok = true;
                    for (std::size_t k = 0; k < 3u; ++k) {
                        const auto act = static_cast<std::uint8_t>(v[2u + 2u * k]);
                        const auto bi = static_cast<std::size_t>(v[3u + 2u * k]);
                        try {
                            const auto res = captain::substitute_classic_bench_player(*field, *bench, act, bi);
                            *field = res.field;
                            *bench = res.bench;
                            step_ok[k] = 1u;
                            if (act >= 1u && act <= 10u && (field->motion[act - 1u].x >> 8u) != unsigned(64u + act)) {
                                coords_ok = false;
                            }
                        } catch (const std::invalid_argument&) {
                            step_ok[k] = 0u;
                        }
                    }
                    // Verify re-entry of a subbed-out player and 4th substitution are both rejected cleanly.
                    if (!bench->subbed_out_types.empty()) {
                        std::size_t out_b = 0u;
                        while (out_b < captain::kClassicBenchSlotCount
                               && bench->slots[out_b].type != bench->subbed_out_types[0]) {
                            ++out_b;
                        }
                        if (out_b < captain::kClassicBenchSlotCount) {
                            const std::uint8_t role_slot = out_b >= captain::kClassicOutfieldBenchCount ? 0u : 1u;
                            reentry_rejected_ok = captain::is_classic_bench_slot_eligible(*bench, role_slot, out_b) ? 0u : 1u;
                        }
                    }
                    unsigned misugi_stam = 9999u;
                    for (std::uint8_t s = 0u; s < 11u; ++s) {
                        if (field->roster[s].type == captain::kClassicMisugiType) misugi_stam = field->roster[s].stamina;
                    }
                    const unsigned next44d = captain::apply_classic_post_match_misugi_fatigue(
                        field->roster, *bench, static_cast<std::uint8_t>(v[1]));
                    std::cout << static_cast<unsigned>(bench->substitutions_used) << ' '
                              << bench7_init << ' '
                              << step_ok[0] << ' ' << step_ok[1] << ' ' << step_ok[2] << ' '
                              << reentry_rejected_ok << ' '
                              << misugi_stam << ' '
                              << next44d << ' '
                              << (coords_ok ? 1u : 0u) << '\n';
                } else {
                    return 1;
                }
            } catch (const std::invalid_argument&) {
                std::cout << "reject\n";
            }
        }
        return std::cin.bad() ? 1 : 0;
    }
    if (mode_str == "aerialloose") return run_aerial_loose_batch(*content);
    if (mode_str == "directkeeper") return run_direct_keeper_batch(*content);
    if (mode_str == "stagepursuit") return run_stage_pursuit_batch(*content);
    if (mode_str == "wallblock") return run_wall_block_batch(*content);
    if (mode_str == "addedtime") return run_added_time_batch(*content);
    if (mode_str == "xpstats") return run_xp_stats_batch(*content);
    if (mode_str == "keepercrit") return run_keeper_crit_batch(*content);
    if (mode_str == "energyfatigue") return run_energy_fatigue_batch(*content);
    if (mode_str == "restartplacement") return run_restart_placement_batch(*content);
    if (mode_str == "reboundphysics") return run_rebound_physics_batch(*content);
    if (mode_str == "aicounter") return run_ai_counter_batch(*content);
    if (mode_str == "outletclearance") return run_outlet_clearance_batch(*content);
    if (mode_str == "onetwointercept") return run_onetwo_intercept_batch(*content);
    if (mode_str == "halftimetactics") return run_halftime_tactics_batch(*content);
    if (mode_str == "specialduelmatrix") return run_special_duel_matrix_batch(*content);
    if (mode_str == "passwordedges") return run_password_edges_batch(*content);
    if (mode_str == "latewhistle") return run_late_whistle_batch(*content);
    if (mode_str == "aimovementstats") return run_ai_movement_stats_batch(*content);
    if (mode_str == "keepercombo") return run_keeper_combo_batch(*content);
    if (mode_str == "aerialwallcaptain") return run_aerial_wall_captain_batch(*content);
    if (mode_str == "etsubsrestart") return run_et_subs_restart_batch(*content, pack_path);
    if (mode_str == "pkshootout") return run_pk_shootout_batch(*content, pack_path);
    if (mode_str == "oobreplay") return run_oob_replay_batch(*content, pack_path);
    if (mode_str == "campaignfullloop") return run_campaign_full_loop_batch(*content, pack_path);
    if (mode_str == "specialmatchupskeeper") return run_special_matchups_keeper_batch(*content, pack_path);
    if (mode_str == "specialshotchains") return run_special_shot_chains_batch(*content, pack_path);
    if (mode_str == "aidefenderbranching") return run_ai_defender_branching_batch(*content, pack_path);
    if (mode_str == "latebosssubs") return run_late_boss_subs_batch(*content, pack_path);
    if (mode_str == "passwordxp") return run_password_xp_batch(*content);
    if (mode_str == "replaycheckpoint") return run_replay_checkpoint_batch(*content, pack_path);
    if (mode_str == "storyprelude") return run_story_prelude_batch(*content);
    return 2;
}
}
