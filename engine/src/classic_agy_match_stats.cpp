#include "captain/classic_agy_match_stats.hpp"
#include "captain/match_runtime.hpp"

#include <limits>
#include <stdexcept>

namespace captain {
namespace {

std::size_t team_index(std::uint8_t side) {
    if (side == 0u) return 0u;
    if (side == 11u) return 1u;
    throw std::invalid_argument("Classic stat side must be 0 (home) or 11 (away)");
}

void bump(std::uint16_t& counter) noexcept {
    if (counter < std::numeric_limits<std::uint16_t>::max()) ++counter;
}

void bump(std::uint32_t& counter) noexcept {
    if (counter < std::numeric_limits<std::uint32_t>::max()) ++counter;
}

void validate_player(const ClassicStatEvent& event) {
    if (event.player_id > 21u) {
        throw std::invalid_argument("Classic stat player slot must be in 0..21");
    }
    const std::uint8_t owner_side = event.player_id < 11u ? 0u : 11u;
    if (owner_side != event.side) {
        throw std::invalid_argument("Classic stat player slot does not belong to the acting side");
    }
}

} // namespace

ClassicMatchStats record_classic_stat_event(const ClassicMatchStats& stats, const ClassicStatEvent& event) {
    const auto index = team_index(event.side);
    if (static_cast<unsigned>(event.period) > static_cast<unsigned>(ClassicMatchPeriod::extra_second_half)) {
        throw std::invalid_argument("Invalid Classic stat period");
    }
    if (static_cast<unsigned>(event.kind) > static_cast<unsigned>(ClassicStatEventKind::special_move)) {
        throw std::invalid_argument("Unsupported Classic stat event kind");
    }
    if (event.kind != ClassicStatEventKind::possession_tick) {
        validate_player(event);
    }
    if (event.kind == ClassicStatEventKind::keeper_save && event.player_id != 0u && event.player_id != 11u) {
        throw std::invalid_argument("Keeper save must be credited to goalkeeper slot 0 or 11");
    }

    ClassicMatchStats next = stats;
    auto& team = next.teams[index];
    switch (event.kind) {
    case ClassicStatEventKind::possession_tick:
        bump(team.possession_ticks);
        break;
    case ClassicStatEventKind::shot:
        bump(team.shots);
        break;
    case ClassicStatEventKind::shot_on_target:
        bump(team.shots);
        bump(team.shots_on_target);
        break;
    case ClassicStatEventKind::goal:
        bump(team.shots);
        bump(team.shots_on_target);
        bump(team.goals);
        next.goals.push_back({event.side, event.player_id, event.player_type, event.period, event.clock_remaining});
        break;
    case ClassicStatEventKind::keeper_save:
        bump(team.keeper_saves);
        break;
    case ClassicStatEventKind::pass_attempt:
        bump(team.passes_attempted);
        break;
    case ClassicStatEventKind::pass_complete:
        bump(team.passes_attempted);
        bump(team.passes_completed);
        break;
    case ClassicStatEventKind::interception:
        bump(team.interceptions);
        break;
    case ClassicStatEventKind::special_move:
        bump(team.special_moves);
        break;
    }
    return next;
}

std::uint8_t classic_possession_percent(const ClassicMatchStats& stats, std::uint8_t side) {
    const auto index = team_index(side);
    const std::uint64_t mine = stats.teams[index].possession_ticks;
    const std::uint64_t total = mine + stats.teams[1u - index].possession_ticks;
    if (total == 0u) return 50u;
    return static_cast<std::uint8_t>((mine * 200u + total) / (total * 2u));
}

void verify_classic_stats_against_score(const ClassicMatchStats& stats, const MatchScoreContext& score) {
    if (stats.teams[0].goals != score.left_goals || stats.teams[1].goals != score.right_goals) {
        throw std::invalid_argument("Classic stat goal totals disagree with the match score");
    }
    std::size_t home_records = 0u;
    std::size_t away_records = 0u;
    for (const auto& goal : stats.goals) {
        if (goal.side == 0u) {
            ++home_records;
        } else if (goal.side == 11u) {
            ++away_records;
        } else {
            throw std::invalid_argument("Classic goal record has an invalid side");
        }
    }
    if (home_records != score.left_goals || away_records != score.right_goals) {
        throw std::invalid_argument("Classic goal records disagree with the match score");
    }
}

namespace {

ClassicMatchPeriod resolve_stats_period(const PhaseSessionState& s) noexcept {
    if (s.lifecycle && s.lifecycle->dispatch && s.lifecycle->dispatch->finished_period27 <= 3u) {
        return static_cast<ClassicMatchPeriod>(s.lifecycle->dispatch->finished_period27);
    }
    if (s.lifecycle && s.lifecycle->period27 && *s.lifecycle->period27 <= 3u) {
        return static_cast<ClassicMatchPeriod>(*s.lifecycle->period27);
    }
    if (s.score && s.score->kickoff <= 3u) {
        return static_cast<ClassicMatchPeriod>(s.score->kickoff);
    }
    return ClassicMatchPeriod::first_half;
}

bool valid_player_for_side(std::uint8_t side, std::uint8_t player_id) noexcept {
    if (player_id > 21u) return false;
    return (player_id < 11u ? 0u : 11u) == side;
}

void emit_event(
    ClassicMatchStats& stats,
    ClassicStatEventKind kind,
    std::uint8_t side,
    std::uint8_t player_id,
    const FieldPhaseState& field,
    ClassicMatchPeriod period,
    std::uint16_t clock) {
    if (side != 0u && side != 11u) return;
    std::uint8_t player_type = 0u;
    if (kind != ClassicStatEventKind::possession_tick) {
        if (!valid_player_for_side(side, player_id)) return;
        if (kind == ClassicStatEventKind::keeper_save && player_id != 0u && player_id != 11u) return;
        player_type = field.roster[player_id].type;
    }
    stats = record_classic_stat_event(
        stats,
        ClassicStatEvent{kind, side, player_id, player_type, period, clock});
}

std::uint8_t choose_actor(
    const FieldPhaseState& preferred,
    const FieldPhaseState& fallback,
    std::uint8_t side) noexcept {
    if (preferred.side == side && valid_player_for_side(side, preferred.ball_owner)) {
        return preferred.ball_owner;
    }
    if (fallback.side == side && valid_player_for_side(side, fallback.ball_owner)) {
        return fallback.ball_owner;
    }
    return side == 0u ? std::uint8_t{10} : std::uint8_t{20};
}

std::uint8_t choose_defender(
    const FieldPhaseState& before_field,
    const PhaseSessionState& after_session,
    std::uint8_t def_side) noexcept {
    const auto& af = after_session.current.field;
    if (af.side == def_side && valid_player_for_side(def_side, af.ball_owner)) {
        return af.ball_owner;
    }
    if (after_session.recovery && valid_player_for_side(def_side, after_session.recovery->opposing_player)) {
        return after_session.recovery->opposing_player;
    }
    if (before_field.side == def_side && valid_player_for_side(def_side, before_field.ball_owner)) {
        return before_field.ball_owner;
    }
    return def_side;
}

} // namespace

void observe_classic_match_stats_step(
    const MatchRuntimeState& before,
    const MatchRuntimeState& after,
    ClassicMatchStats& stats) {
    if (after.last_sequence <= before.last_sequence) return;

    const auto& bs = before.session;
    const auto& as = after.session;
    if (bs.original_penalty || as.original_penalty) return;
    if ((bs.lifecycle && bs.lifecycle->stage == ClassicMatchLifecycleStage::ending) ||
        (as.lifecycle && as.lifecycle->stage == ClassicMatchLifecycleStage::ending)) {
        return;
    }

    const auto bp = bs.phase;
    const auto ap = as.phase;
    if (is_classic_period_session_phase(bp) || is_classic_period_session_phase(ap)) return;

    const auto& bf = bs.current.field;
    const auto& af = as.current.field;
    const auto period = resolve_stats_period(bs);
    const std::uint16_t clock = as.current.clock.remaining;
    using P = FieldSessionPhase;

    // 1. Possession ticks weighted by elapsed match clock units.
    std::uint16_t clock_ticks = 0u;
    if (as.current.clock.remaining < bs.current.clock.remaining) {
        clock_ticks = static_cast<std::uint16_t>(bs.current.clock.remaining - as.current.clock.remaining);
    } else if (bs.current.clock.remaining == 0u && as.current.clock.remaining == 0u &&
               as.current.clock.extra_time < bs.current.clock.extra_time) {
        clock_ticks = static_cast<std::uint16_t>(bs.current.clock.extra_time - as.current.clock.extra_time);
    }
    if (clock_ticks > 0u && (bf.side == 0u || bf.side == 11u)) {
        for (std::uint16_t t = 0u; t < clock_ticks; ++t) {
            emit_event(stats, ClassicStatEventKind::possession_tick, bf.side, 0u, bf, period, clock);
        }
    }

    // 2. Goals (automatically record shot and shot_on_target via record_classic_stat_event).
    bool scored_goal = false;
    if (as.score) {
        const std::uint8_t prev_left = bs.score ? bs.score->left_goals : 0u;
        const std::uint8_t prev_right = bs.score ? bs.score->right_goals : 0u;
        if (as.score->left_goals > prev_left) {
            scored_goal = true;
            const std::uint8_t scorer = choose_actor(bf, af, 0u);
            const auto& scorer_field = (bf.side == 0u && valid_player_for_side(0u, bf.ball_owner)) ? bf : af;
            const unsigned count = unsigned(as.score->left_goals) - unsigned(prev_left);
            for (unsigned i = 0u; i < count; ++i) {
                emit_event(stats, ClassicStatEventKind::goal, 0u, scorer, scorer_field, period, clock);
            }
        }
        if (as.score->right_goals > prev_right) {
            scored_goal = true;
            const std::uint8_t scorer = choose_actor(bf, af, 11u);
            const auto& scorer_field = (bf.side == 11u && valid_player_for_side(11u, bf.ball_owner)) ? bf : af;
            const unsigned count = unsigned(as.score->right_goals) - unsigned(prev_right);
            for (unsigned i = 0u; i < count; ++i) {
                emit_event(stats, ClassicStatEventKind::goal, 11u, scorer, scorer_field, period, clock);
            }
        }
    }

    // 3. Non-goal shots, shots on target, and goalkeeper saves.
    if (!scored_goal && (bf.side == 0u || bf.side == 11u)) {
        const std::uint8_t shooter = bf.ball_owner;
        const std::uint8_t def_side = static_cast<std::uint8_t>(bf.side ^ 11u);
        if ((bp == P::keeper_decided || bp == P::stunned_keeper_decided) && ap != bp) {
            if (ap == P::keeper_possession || ap == P::keeper_punch_recovery || ap == P::keeper_outlet_entry) {
                emit_event(stats, ClassicStatEventKind::shot_on_target, bf.side, shooter, bf, period, clock);
                emit_event(stats, ClassicStatEventKind::keeper_save, def_side, def_side, af, period, clock);
            } else if (ap == P::direct_keeper_recovery_pending) {
                if (as.recovery && (as.recovery->opposing_player == 0u || as.recovery->opposing_player == 11u)) {
                    emit_event(stats, ClassicStatEventKind::shot_on_target, bf.side, shooter, bf, period, clock);
                    emit_event(stats, ClassicStatEventKind::keeper_save, def_side, def_side, af, period, clock);
                } else {
                    emit_event(stats, ClassicStatEventKind::shot, bf.side, shooter, bf, period, clock);
                }
            } else if (ap == P::ball_recovery || ap == P::boundary_restart) {
                emit_event(stats, ClassicStatEventKind::shot, bf.side, shooter, bf, period, clock);
            }
        } else if (bp == P::direct_keeper_result_pending && ap != bp && bs.action && bs.action->action == 0u) {
            if (ap == P::keeper_possession || ap == P::keeper_outlet_entry ||
                (ap == P::direct_keeper_recovery_pending && as.area_sequence_result == 1u)) {
                emit_event(stats, ClassicStatEventKind::shot_on_target, bf.side, shooter, bf, period, clock);
                emit_event(stats, ClassicStatEventKind::keeper_save, def_side, def_side, af, period, clock);
            } else if (ap == P::direct_keeper_recovery_pending) {
                emit_event(stats, ClassicStatEventKind::shot, bf.side, shooter, bf, period, clock);
            }
        } else if (bp == P::area_action4_keeper_dispatch_entry && ap == P::area_action4_keeper_result1_recovery) {
            emit_event(stats, ClassicStatEventKind::shot_on_target, bf.side, shooter, bf, period, clock);
            emit_event(stats, ClassicStatEventKind::keeper_save, def_side, def_side, af, period, clock);
        } else if ((bp == P::sampled_shot_keeper_compared || bp == P::sampled_player19_return_keeper_compared ||
                    bp == P::sampled_score23_keeper_compared || bp == P::ordinary_return_goal_area_keeper_compared ||
                    bp == P::player3_area_keeper_decided) &&
                   ap != bp) {
            if (ap == P::keeper_possession || ap == P::keeper_punch_recovery || ap == P::keeper_outlet_entry) {
                emit_event(stats, ClassicStatEventKind::shot_on_target, bf.side, shooter, bf, period, clock);
                emit_event(stats, ClassicStatEventKind::keeper_save, def_side, def_side, af, period, clock);
            } else if (ap == P::sampled_keeper_result4_restart || ap == P::ball_recovery || ap == P::boundary_restart) {
                emit_event(stats, ClassicStatEventKind::shot, bf.side, shooter, bf, period, clock);
            }
        } else if (bp == P::restart_foul_result_ready && ap != bp) {
            if (bs.area_sequence_result == 2u) {
                emit_event(stats, ClassicStatEventKind::shot_on_target, bf.side, shooter, bf, period, clock);
                emit_event(stats, ClassicStatEventKind::keeper_save, def_side, def_side, af, period, clock);
            } else if (bs.area_sequence_result == 1u) {
                emit_event(stats, ClassicStatEventKind::shot, bf.side, shooter, bf, period, clock);
            }
        } else if (bp != P::shot_loose_recovery && ap == P::shot_loose_recovery) {
            emit_event(stats, ClassicStatEventKind::shot, bf.side, shooter, bf, period, clock);
        } else if (bp == P::restart_shot_loose_pending && ap == P::restart_shot_loose_entry) {
            emit_event(stats, ClassicStatEventKind::shot, bf.side, shooter, bf, period, clock);
        } else if (bp == P::restart_wall_result_ready && ap != bp && ap != P::restart_flight_setup &&
                   bs.action && bs.action->action == 0u) {
            emit_event(stats, ClassicStatEventKind::shot, bf.side, shooter, bf, period, clock);
            emit_event(stats, ClassicStatEventKind::interception, def_side, choose_defender(bf, as, def_side), af, period, clock);
        } else if (bp == P::keeper_area_terminal_result && ap != bp && bs.action && bs.action->action == 0u &&
                   (ap == P::ball_recovery || ap == P::selected_defense_animation || ap == P::boundary_restart ||
                    ap == P::recovered_owner || ap == P::capture_clearance_flight)) {
            emit_event(stats, ClassicStatEventKind::shot, bf.side, shooter, bf, period, clock);
            const std::uint8_t def_id = choose_defender(bf, as, def_side);
            if (def_id != 0u && def_id != 11u) {
                emit_event(stats, ClassicStatEventKind::interception, def_side, def_id, af, period, clock);
            }
        } else if (bp == P::shot_pass_result_handler_entry && ap != bp &&
                   (ap == P::ball_recovery || ap == P::selected_defense_animation || ap == P::boundary_restart ||
                    ap == P::recovered_owner || (ap == P::player_control && af.side != bf.side))) {
            emit_event(stats, ClassicStatEventKind::shot, bf.side, shooter, bf, period, clock);
            const std::uint8_t def_id = choose_defender(bf, as, def_side);
            if (def_id != 0u && def_id != 11u) {
                emit_event(stats, ClassicStatEventKind::interception, def_side, def_id, af, period, clock);
            }
        }
    }

    // 4. Passes attempted/completed and outfield interceptions/tackles.
    if (bf.side == 0u || bf.side == 11u) {
        const std::uint8_t actor = bf.ball_owner;
        const std::uint8_t def_side = static_cast<std::uint8_t>(bf.side ^ 11u);
        const bool external_arrived = (bp == P::field || bp == P::player_control) &&
            (before.pass_stage == MatchPassStage::flight_arrived ||
             (before.defense_menu && before.defense_menu->stage == MatchDefenseStage::ai_flight_arrived));
        const bool external_in_flight =
            (before.pass_stage == MatchPassStage::flight_cell || before.pass_stage == MatchPassStage::flight_arrived ||
             (before.defense_menu &&
              (before.defense_menu->stage == MatchDefenseStage::ai_flight_cell ||
               before.defense_menu->stage == MatchDefenseStage::ai_flight_arrived))) ||
            (bp == P::pass_contact_added_time && bs.action && (bs.action->action == 1u || bs.action->action == 3u));

        if (external_arrived &&
            (ap == P::keeper_interaction || ap == P::player_control || ap == P::story_transition || ap == P::control_ready) &&
            af.side == bf.side && after.pass_stage == MatchPassStage::none &&
            !as.boundary_restart && !as.area_contact) {
            emit_event(stats, ClassicStatEventKind::pass_complete, bf.side, actor, bf, period, clock);
        } else if (external_in_flight && after.pass_stage == MatchPassStage::none &&
                   (ap == P::boundary_restart || ap == P::ball_recovery || ap == P::recovered_owner ||
                    (ap == P::player_control && af.side != bf.side))) {
            emit_event(stats, ClassicStatEventKind::pass_attempt, bf.side, actor, bf, period, clock);
            emit_event(stats, ClassicStatEventKind::interception, def_side, choose_defender(bf, as, def_side), af, period, clock);
        } else if (bp != P::ordinary_pass_received && ap == P::ordinary_pass_received) {
            emit_event(stats, ClassicStatEventKind::pass_complete, bf.side, actor, bf, period, clock);
        } else if ((bp == P::ordinary_pass_flight_arrival || bp == P::ordinary_pass_flight_target) &&
                   ap == P::ordinary_free_pass_contest_winner) {
            if (af.side == bf.side) {
                emit_event(stats, ClassicStatEventKind::pass_complete, bf.side, actor, bf, period, clock);
            } else {
                emit_event(stats, ClassicStatEventKind::pass_attempt, bf.side, actor, bf, period, clock);
                emit_event(stats, ClassicStatEventKind::interception, def_side, choose_defender(bf, as, def_side), af, period, clock);
            }
        } else if (bp == P::ordinary_pass_flight_arrival && ap != P::ordinary_pass_received &&
                   ap != P::ordinary_free_pass_contest_winner &&
                   (ap == P::boundary_restart || ap == P::ball_recovery || ap == P::recovered_owner ||
                    (ap == P::player_control && af.side != bf.side))) {
            if (!scored_goal && bs.action && bs.action->action == 0u) {
                emit_event(stats, ClassicStatEventKind::shot, bf.side, actor, bf, period, clock);
            } else {
                emit_event(stats, ClassicStatEventKind::pass_attempt, bf.side, actor, bf, period, clock);
            }
            emit_event(stats, ClassicStatEventKind::interception, def_side, choose_defender(bf, as, def_side), af, period, clock);
        } else if ((bp == P::ordinary_pass_defender_compared || bp == P::ordinary_pass_next_defender_compared) &&
                   ap == P::player_control && af.side != bf.side) {
            if (!scored_goal && bs.action && bs.action->action == 0u) {
                emit_event(stats, ClassicStatEventKind::shot, bf.side, actor, bf, period, clock);
            } else {
                emit_event(stats, ClassicStatEventKind::pass_attempt, bf.side, actor, bf, period, clock);
            }
            emit_event(stats, ClassicStatEventKind::interception, def_side, choose_defender(bf, as, def_side), af, period, clock);
        } else if (bp != P::area_pass_received && ap == P::area_pass_received) {
            emit_event(stats, ClassicStatEventKind::pass_complete, bf.side, actor, bf, period, clock);
        } else if ((bp == P::area_pass_terminal_clock_done && ap == P::area_pass_defender_captured) ||
                   (bp == P::area_pass_result_handler_entry && ap == P::area_pass_blocked_positioned)) {
            emit_event(stats, ClassicStatEventKind::pass_attempt, bf.side, actor, bf, period, clock);
            emit_event(stats, ClassicStatEventKind::interception, def_side, choose_defender(bf, as, def_side), af, period, clock);
        } else if (bp != P::direct_keeper_outlet_received && ap == P::direct_keeper_outlet_received) {
            emit_event(stats, ClassicStatEventKind::pass_complete, bf.side, actor, bf, period, clock);
        } else if ((bp == P::flight_contact_result || bp == P::flight_contact_added_time) &&
                   ap != bp && ap != P::flight_contact_added_time &&
                   (ap == P::ball_recovery || (ap == P::player_control && af.side != bf.side) ||
                    (ap == P::restart_control_entry && af.side != bf.side))) {
            if (!scored_goal && bs.action && bs.action->action == 0u) {
                emit_event(stats, ClassicStatEventKind::shot, bf.side, actor, bf, period, clock);
            } else {
                emit_event(stats, ClassicStatEventKind::pass_attempt, bf.side, actor, bf, period, clock);
            }
            emit_event(stats, ClassicStatEventKind::interception, def_side, choose_defender(bf, as, def_side), af, period, clock);
        } else if (bp == P::restart_flight_arrival &&
                   (ap == P::restart_possession_pending || ap == P::restart_area_entry || ap == P::clearance_race_winner)) {
            if (ap != P::clearance_race_winner || af.side == bf.side) {
                emit_event(stats, ClassicStatEventKind::pass_complete, bf.side, actor, bf, period, clock);
            } else {
                emit_event(stats, ClassicStatEventKind::pass_attempt, bf.side, actor, bf, period, clock);
                emit_event(stats, ClassicStatEventKind::interception, def_side, choose_defender(bf, as, def_side), af, period, clock);
            }
        } else if ((bp == P::restart_contact_result || bp == P::restart_contact_clock_resumed) &&
                   (ap == P::restart_ball_recovery || ap == P::restart_intercepted_control)) {
            if (!scored_goal && bs.action && bs.action->action == 0u) {
                emit_event(stats, ClassicStatEventKind::shot, bf.side, actor, bf, period, clock);
            } else {
                emit_event(stats, ClassicStatEventKind::pass_attempt, bf.side, actor, bf, period, clock);
            }
            emit_event(stats, ClassicStatEventKind::interception, def_side, choose_defender(bf, as, def_side), af, period, clock);
        } else if ((bp == P::field_contact_result || bp == P::field_contact_added_time) &&
                   ap != bp && ap != P::field_contact_added_time &&
                   (ap == P::field_ball_recovery || (ap == P::player_control && af.side != bf.side))) {
            if (!scored_goal && bs.action && bs.action->action == 0u) {
                emit_event(stats, ClassicStatEventKind::shot, bf.side, actor, bf, period, clock);
            }
            emit_event(stats, ClassicStatEventKind::interception, def_side, choose_defender(bf, as, def_side), af, period, clock);
        } else if (bp != P::keeper_event_intercepted && ap == P::keeper_event_intercepted &&
                   (af.side == 0u || af.side == 11u)) {
            emit_event(stats, ClassicStatEventKind::interception, af.side, choose_defender(bf, as, af.side), af, period, clock);
        }
    }

    // 5. Special moves (attacking subtype transitions and defending field/keeper subtypes).
    if (af.side == 0u || af.side == 11u) {
        const std::uint8_t before_atk = bs.recovery
            ? static_cast<std::uint8_t>(bs.recovery->attack_subtype & 63u)
            : 0u;
        const std::uint8_t after_atk = as.recovery
            ? static_cast<std::uint8_t>(as.recovery->attack_subtype & 63u)
            : 0u;
        if (after_atk != 0u &&
            (before_atk == 0u || bf.ball_owner != af.ball_owner ||
             (after_atk != before_atk &&
              (ap == P::field_attack_prepared || ap == P::keeper_area_attack_prepared ||
               ap == P::direct_keeper_attack_ready)))) {
            emit_event(stats, ClassicStatEventKind::special_move, af.side, af.ball_owner, af, period, clock);
        }

        const std::uint8_t def_side = static_cast<std::uint8_t>(af.side ^ 11u);
        const std::uint8_t before_def = bs.area_contact
            ? static_cast<std::uint8_t>(bs.area_contact->defense_subtype & 63u)
            : 0u;
        const std::uint8_t after_def = as.area_contact
            ? static_cast<std::uint8_t>(as.area_contact->defense_subtype & 63u)
            : 0u;
        if (after_def != 0u &&
            (!bs.area_contact || bs.area_contact->cursor != as.area_contact->cursor || before_def == 0u)) {
            const bool goal_foul =
                (as.boundary_restart && as.boundary_restart->caller == BoundaryRestartCaller::goal_foul) ||
                (bs.boundary_restart && bs.boundary_restart->caller == BoundaryRestartCaller::goal_foul);
            const std::uint8_t def_id = goal_foul ? def_side : choose_defender(bf, as, def_side);
            emit_event(stats, ClassicStatEventKind::special_move, def_side, def_id, af, period, clock);
        }

        const bool new_keeper_special = as.keeper_decision &&
            (as.keeper_decision->defense_subtype & 63u) != 0u &&
            (!bs.keeper_decision || (bs.keeper_decision->defense_subtype & 63u) == 0u);
        const bool new_direct_keeper_special = ap == P::direct_keeper_result_pending &&
            bp != P::direct_keeper_result_pending &&
            as.special_move_context && as.special_move_context->defense_subtype43e &&
            (*as.special_move_context->defense_subtype43e & 63u) != 0u;
        if (new_keeper_special || new_direct_keeper_special) {
            emit_event(stats, ClassicStatEventKind::special_move, def_side, def_side, af, period, clock);
        }
    }
}

} // namespace captain
