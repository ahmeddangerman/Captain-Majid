#include "captain/classic_result.hpp"

#include <stdexcept>

namespace captain {
namespace {

void validate_side(std::uint8_t side) {
    if (side != 0u && side != 11u) {
        throw std::invalid_argument("Classic side must be 0 (home) or 11 (away)");
    }
}

std::uint8_t opposite_side(std::uint8_t side) {
    validate_side(side);
    return side == 0u ? 11u : 0u;
}

ClassicMatchOutcome score_outcome(const MatchScoreContext& score) noexcept {
    if (score.left_goals > score.right_goals) return ClassicMatchOutcome::home_win;
    if (score.left_goals < score.right_goals) return ClassicMatchOutcome::away_win;
    return ClassicMatchOutcome::draw;
}

ClassicPeriodResolution finish_period_with_result(ClassicMatchOutcome outcome) {
    ClassicPeriodResolution result{};
    result.outcome = outcome;
    if (outcome == ClassicMatchOutcome::home_win) result.result_route = ClassicResultRoute::home_win_scene;
    if (outcome == ClassicMatchOutcome::away_win) result.result_route = ClassicResultRoute::loss_scene;
    return result;
}

void validate_next_period(const ClassicPeriodResolution& resolution) {
    if (resolution.action != ClassicPeriodActionKind::start_next_period || !resolution.next_period ||
        !resolution.next_clock_remaining || resolution.outcome || resolution.result_route ||
        resolution.penalty_first_kicker_side) {
        throw std::invalid_argument("Next-period field setup requires a timed next-period resolution");
    }
    const auto period = static_cast<unsigned>(*resolution.next_period);
    if (period < 1u || period > 3u || resolution.stamina_recovery_index != (period == 3u ? 0u : period)) {
        throw std::invalid_argument("Invalid Classic next period/stamina recovery index");
    }
    validate_side(resolution.next_kickoff_side);
}

void validate_original_period_context(const ClassicOriginalPeriodContext& original) {
    validate_side(original.opening_kickoff_side);
    if (original.stage >= 34u) throw std::invalid_argument("Classic stage outside original period table");
}

} // namespace

ClassicPeriodResolution resolve_classic_period_end(
    ClassicMatchPeriod finished_period,
    const MatchScoreContext& score,
    const ClassicPeriodConfig& config) {
    if (config.regulation_half_clock == 0 || config.extra_time_half_clock == 0) {
        throw std::invalid_argument("Classic period clock durations must be positive");
    }
    if (static_cast<unsigned>(config.tiebreaker) > static_cast<unsigned>(ClassicTiebreakerRule::allow_draw)) {
        throw std::invalid_argument("Unsupported Classic tiebreaker rule");
    }

    ClassicPeriodResolution out{};
    switch (finished_period) {
    case ClassicMatchPeriod::first_half:
        out.action = ClassicPeriodActionKind::start_next_period;
        out.next_period = ClassicMatchPeriod::second_half;
        out.next_clock_remaining = config.regulation_half_clock;
        out.next_kickoff_side = 11u; // Away kicks off second half.
        out.stamina_recovery_index = 1u;
        return out;

    case ClassicMatchPeriod::second_half: {
        const auto regulation = score_outcome(score);
        if (regulation != ClassicMatchOutcome::draw) {
            return finish_period_with_result(regulation);
        }
        if (config.tiebreaker == ClassicTiebreakerRule::allow_draw) {
            return finish_period_with_result(ClassicMatchOutcome::draw);
        }
        if (config.tiebreaker == ClassicTiebreakerRule::penalties_immediately) {
            out.action = ClassicPeriodActionKind::start_penalty_shootout;
            return out;
        }
        out.action = ClassicPeriodActionKind::start_next_period;
        out.next_period = ClassicMatchPeriod::extra_first_half;
        out.next_clock_remaining = config.extra_time_half_clock;
        out.next_kickoff_side = 0u; // Home kicks off extra-time first half.
        out.stamina_recovery_index = 2u;
        return out;
    }

    case ClassicMatchPeriod::extra_first_half:
        out.action = ClassicPeriodActionKind::start_next_period;
        out.next_period = ClassicMatchPeriod::extra_second_half;
        out.next_clock_remaining = config.extra_time_half_clock;
        out.next_kickoff_side = 11u; // Away kicks off extra-time second half.
        out.stamina_recovery_index = 0u; // Original restore_period_stamina only restores on 1 and 2.
        return out;

    case ClassicMatchPeriod::extra_second_half: {
        const auto after_et = score_outcome(score);
        if (after_et != ClassicMatchOutcome::draw) {
            return finish_period_with_result(after_et);
        }
        if (config.tiebreaker == ClassicTiebreakerRule::allow_draw) {
            return finish_period_with_result(ClassicMatchOutcome::draw);
        }
        out.action = ClassicPeriodActionKind::start_penalty_shootout;
        return out;
    }
    }
    throw std::invalid_argument("Unsupported Classic match period");
}

std::uint16_t original_classic_regulation_half_clock(std::uint8_t team) noexcept {
    return team==14u || team==18u || team>=26u?210u:180u;
}

ClassicPeriodResolution resolve_original_classic_period_end(
    ClassicMatchPeriod finished_period,
    const MatchScoreContext& score,
    const ClassicOriginalPeriodContext& original) {
    validate_original_period_context(original);

    ClassicPeriodConfig config{};
    // Bank30:$D155..$D193 uses the extended regulation row for these opponents.
    config.regulation_half_clock = original_classic_regulation_half_clock(original.opponent_team);

    // Bank0:$818B..$81D8 uses the campaign-stage policy table at $83BA.
    if (original.stage >= 6u && original.stage <= 10u) {
        config.tiebreaker = ClassicTiebreakerRule::penalties_immediately;
    }
    if (score_outcome(score) == ClassicMatchOutcome::draw) {
        if (finished_period == ClassicMatchPeriod::second_half && original.stage == 22u) {
            auto result = finish_period_with_result(ClassicMatchOutcome::draw);
            result.result_route = ClassicResultRoute::loss_scene;
            return result;
        }
        if (finished_period == ClassicMatchPeriod::extra_second_half) {
            if (original.stage == 32u) {
                auto result = finish_period_with_result(ClassicMatchOutcome::draw);
                result.result_route = ClassicResultRoute::advance_after_draw;
                return result;
            }
            if (original.stage == 22u || config.tiebreaker == ClassicTiebreakerRule::penalties_immediately) {
                auto result = finish_period_with_result(ClassicMatchOutcome::draw);
                result.result_route = ClassicResultRoute::replay_after_draw;
                return result;
            }
        }
    }

    auto result = resolve_classic_period_end(finished_period, score, config);
    if (result.action == ClassicPeriodActionKind::start_next_period) {
        result.next_kickoff_side = *result.next_period == ClassicMatchPeriod::extra_first_half
            ? original.opening_kickoff_side : opposite_side(original.opening_kickoff_side);
    }
    if (result.action == ClassicPeriodActionKind::start_penalty_shootout && original.penalty_start_random) {
        // Bank26:$95F5..$9602 samples the random byte after shootout setup.
        result.penalty_first_kicker_side = *original.penalty_start_random & 128u ? std::uint8_t{11} : std::uint8_t{0};
    }
    return result;
}

FieldPhaseState prepare_classic_next_period_field(
    const FieldPhaseState& field,
    const ClassicPeriodResolution& resolution,
    const FieldPlayerProfiles& field_profiles,
    const GoalkeeperProfiles& keeper_profiles,
    const WorldStepContent& world_step,
    const ClassicOriginalPeriodContext& original,
    std::uint8_t special_flags) {
    validate_next_period(resolution);
    FieldPhaseState next = field;
    if (resolution.stamina_recovery_index) {
        next = restore_period_stamina(
            next,
            resolution.stamina_recovery_index,
            field_profiles,
            keeper_profiles,
            world_step);
    }
    return apply_classic_interval_kickoff_setup(
        reset_classic_interval_field_scratch(next), resolution, original, special_flags);
}

FieldPhaseState reset_classic_interval_field_scratch(const FieldPhaseState& field) {
    auto next = field;
    next.side = 0;
    next.ball_x = 0;
    next.ball_y = 0;
    next.ball_cell = 0;
    next.elapsed = 0;
    next.selected_defenders = 0;
    next.movement_region = 0;
    return next;
}

FieldPhaseState apply_classic_interval_kickoff_setup(
    const FieldPhaseState& field,
    const ClassicPeriodResolution& resolution,
    const ClassicOriginalPeriodContext& original,
    std::uint8_t special_flags) {
    validate_next_period(resolution);
    validate_original_period_context(original);
    auto next = field;
    next.side = resolution.next_kickoff_side;
    // Bank30:$CF4F clears both sides' status and goalkeeper Y fractions.
    for (auto& motion : next.motion) {
        motion.status = 0;
    }
    for (auto& keeper : next.keepers) {
        keeper.penalty = 0;
        keeper.stun = 0;
    }
    // Bank26:$904E removes the temporary away-team change before kickoff.
    if (special_flags & 128u) {
        next.teams[1].defense_tactic = 0;
        for (unsigned id = 12; id < 22; ++id) next.roster[id].stamina &= 0xff00u;
    }
    // Bank30:$DB9E..$DBE9 applies these opponent changes at regulation halftime.
    if (resolution.next_period == ClassicMatchPeriod::second_half) {
        switch (original.opponent_team) {
        case 35:
            next.roster[20].type = 117;
            break;
        case 12:
            next.roster[20].type = 52;
            for (unsigned id = 12; id < 22; ++id) {
                if (id != 20u) next.roster[id].stamina = 0xcb80u;
            }
            break;
        case 18:
            next.roster[21].type = 69;
            break;
        }
    }
    return next;
}

ClassicPenaltyShootoutState begin_classic_penalty_shootout(std::uint8_t first_kicker_side) {
    validate_side(first_kicker_side);
    ClassicPenaltyShootoutState state{};
    state.first_kicker_side = first_kicker_side;
    state.current_side = first_kicker_side;
    return state;
}

ClassicPenaltyShootoutState record_classic_penalty_kick(
    const ClassicPenaltyShootoutState& state,
    bool goal_scored) {
    if (state.complete || state.winner.has_value()) {
        throw std::invalid_argument("Cannot record kick on a completed penalty shootout");
    }
    validate_side(state.first_kicker_side);
    validate_side(state.current_side);
    if (state.home_taken == 255u || state.away_taken == 255u) {
        throw std::invalid_argument("Penalty shootout kick count overflow");
    }

    ClassicPenaltyShootoutState next = state;
    if (next.current_side == 0u) {
        ++next.home_taken;
        if (goal_scored) ++next.home_scored;
    } else {
        ++next.away_taken;
        if (goal_scored) ++next.away_scored;
    }
    next.current_side = opposite_side(next.current_side);

    // Initial 5-kick series: terminate immediately if one team has mathematically clinched.
    if (next.home_taken <= 5u && next.away_taken <= 5u) {
        const unsigned home_remaining = 5u - next.home_taken;
        const unsigned away_remaining = 5u - next.away_taken;
        if (unsigned(next.home_scored) > unsigned(next.away_scored) + away_remaining) {
            next.complete = true;
            next.winner = ClassicMatchOutcome::home_win;
            return next;
        }
        if (unsigned(next.away_scored) > unsigned(next.home_scored) + home_remaining) {
            next.complete = true;
            next.winner = ClassicMatchOutcome::away_win;
            return next;
        }
        if (next.home_taken == 5u && next.away_taken == 5u && next.home_scored != next.away_scored) {
            next.complete = true;
            next.winner = next.home_scored > next.away_scored
                ? ClassicMatchOutcome::home_win
                : ClassicMatchOutcome::away_win;
            return next;
        }
        return next;
    }

    // Sudden death (beyond 5 kicks): evaluate after both sides have taken the same number of kicks.
    if (next.home_taken == next.away_taken && next.home_scored != next.away_scored) {
        next.complete = true;
        next.winner = next.home_scored > next.away_scored
            ? ClassicMatchOutcome::home_win
            : ClassicMatchOutcome::away_win;
    }
    return next;
}

ClassicMatchResultSummary summarize_classic_match_result(
    ClassicMatchPeriod final_period,
    const MatchScoreContext& score,
    const std::optional<ClassicPenaltyShootoutState>& penalties) {
    if (static_cast<unsigned>(final_period) > static_cast<unsigned>(ClassicMatchPeriod::extra_second_half)) {
        throw std::invalid_argument("Invalid final match period");
    }

    ClassicMatchResultSummary out{};
    out.home_goals = score.left_goals;
    out.away_goals = score.right_goals;
    out.decided_by_extra_time =
        (final_period == ClassicMatchPeriod::extra_first_half ||
         final_period == ClassicMatchPeriod::extra_second_half) &&
        !penalties.has_value() &&
        score.left_goals != score.right_goals;

    if (penalties.has_value()) {
        if (score.left_goals != score.right_goals) {
            throw std::invalid_argument("Penalty shootout summary requires tied match goals");
        }
        if (!penalties->complete || !penalties->winner.has_value() ||
            *penalties->winner == ClassicMatchOutcome::draw) {
            throw std::invalid_argument("Penalty shootout summary requires a completed winner");
        }
        out.outcome = *penalties->winner;
        out.decided_by_penalties = true;
        out.penalties = penalties;
    } else {
        out.outcome = score_outcome(score);
    }
    out.campaign_advances = (out.outcome == ClassicMatchOutcome::home_win);
    return out;
}

void validate_classic_level_curve(const ClassicLevelCurve& curve) {
    if (curve.thresholds.empty() || curve.thresholds.size() > 127u) {
        throw std::invalid_argument("Classic level curve must contain 1..127 thresholds");
    }
    for (std::size_t i = 1; i < curve.thresholds.size(); ++i) {
        if (curve.thresholds[i] <= curve.thresholds[i - 1]) {
            throw std::invalid_argument("Classic level curve thresholds must be strictly increasing");
        }
    }
}

std::uint8_t calculate_classic_level_for_xp(std::uint16_t total_xp, const ClassicLevelCurve& curve) {
    validate_classic_level_curve(curve);
    std::uint8_t level = 0;
    for (std::size_t i = 0; i < curve.thresholds.size(); ++i) {
        if (total_xp >= curve.thresholds[i]) {
            level = static_cast<std::uint8_t>(i + 1u);
        } else {
            break;
        }
    }
    return level;
}

ClassicRosterProgressionResult apply_classic_post_match_levels(
    const FieldRoster& roster,
    const ExperienceState& experience,
    const ExperienceContent& content,
    const ClassicLevelCurve& curve) {
    validate_experience_state(experience);
    validate_classic_level_curve(curve);

    ClassicRosterProgressionResult out{roster, {}};
    for (std::uint8_t id = 0; id < 11u; ++id) {
        const std::uint8_t player_type = out.roster[id].type;
        if (player_type == 0u || player_type >= 35u) {
            continue; // Generic unnamed players do not accumulate individual campaign XP.
        }
        const unsigned mapping_index = unsigned(content.campaign_offsets[experience.campaign]) + player_type;
        if (mapping_index >= content.player_mappings.size()) {
            throw std::invalid_argument("Player experience mapping outside content bounds");
        }
        const std::uint8_t xp_slot = static_cast<std::uint8_t>(content.player_mappings[mapping_index] & 15u);
        if (xp_slot >= experience.totals.size()) {
            continue; // Unmapped in current campaign.
        }
        const std::uint16_t total_xp = experience.totals[xp_slot];
        const std::uint8_t computed_level = calculate_classic_level_for_xp(total_xp, curve);
        const std::uint8_t old_level = out.roster[id].level;
        if (computed_level > old_level) {
            out.roster[id].level = computed_level;
            out.level_ups.push_back({id, player_type, old_level, computed_level, total_xp});
        }
    }
    return out;
}

} // namespace captain
