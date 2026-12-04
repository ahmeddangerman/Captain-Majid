#include "captain/classic_agy_match_flow.hpp"
#include "captain/match_runtime.hpp"

#include <stdexcept>
#include <utility>

namespace captain {
namespace {

void require_stage(const ClassicMatchFlowState& flow, ClassicMatchFlowStage stage, const char* message) {
    if (flow.stage != stage) throw std::invalid_argument(message);
}

ClassicResultRoute route_for(ClassicMatchOutcome outcome) {
    return outcome == ClassicMatchOutcome::home_win ? ClassicResultRoute::home_win_scene
                                                     : ClassicResultRoute::loss_scene;
}

} // namespace

ClassicMatchFlowState begin_classic_match_flow(const ClassicOriginalPeriodContext& original) {
    if (original.opening_kickoff_side != 0u && original.opening_kickoff_side != 11u) {
        throw std::invalid_argument("Opening kickoff side must be 0 or 11");
    }
    if (original.stage >= 34u) throw std::invalid_argument("Classic stage must be in 0..33");
    ClassicMatchFlowState flow{};
    flow.original = original;
    return flow;
}

MatchScoreContext classic_match_flow_score(const ClassicMatchFlowState& flow) noexcept {
    return MatchScoreContext{flow.home_goals, flow.away_goals,
                             static_cast<std::uint8_t>(flow.period)};
}

ClassicMatchFlowState record_classic_flow_goal(const ClassicMatchFlowState& flow, std::uint8_t side) {
    require_stage(flow, ClassicMatchFlowStage::playing, "Goals can only be recorded during play");
    ClassicMatchFlowState next = flow;
    if (side == 0u) {
        if (next.home_goals < 255u) ++next.home_goals;
    } else if (side == 11u) {
        if (next.away_goals < 255u) ++next.away_goals;
    } else {
        throw std::invalid_argument("Goal side must be 0 or 11");
    }
    return next;
}

ClassicMatchFlowState end_classic_flow_period(const ClassicMatchFlowState& flow) {
    require_stage(flow, ClassicMatchFlowStage::playing, "Period end requires active play");
    const auto resolution = resolve_original_classic_period_end(
        flow.period, classic_match_flow_score(flow), flow.original);

    ClassicMatchFlowState next = flow;
    next.last_resolution = resolution;
    switch (resolution.action) {
    case ClassicPeriodActionKind::start_next_period:
        next.stage = ClassicMatchFlowStage::interval;
        break;
    case ClassicPeriodActionKind::start_penalty_shootout:
        next.stage = ClassicMatchFlowStage::penalties;
        break;
    case ClassicPeriodActionKind::finish_match:
        next.stage = ClassicMatchFlowStage::finished;
        next.summary = summarize_classic_match_result(flow.period, classic_match_flow_score(flow));
        next.result_route = resolution.result_route;
        break;
    }
    return next;
}

ClassicMatchFlowState start_classic_flow_next_period(const ClassicMatchFlowState& flow) {
    require_stage(flow, ClassicMatchFlowStage::interval, "Next period requires the interval stage");
    if (!flow.last_resolution || !flow.last_resolution->next_period) {
        throw std::invalid_argument("Interval is missing its resolved next period");
    }
    ClassicMatchFlowState next = flow;
    next.period = *flow.last_resolution->next_period;
    next.stage = ClassicMatchFlowStage::playing;
    return next;
}

ClassicMatchFlowState begin_classic_flow_penalties(
    const ClassicMatchFlowState& flow,
    const ClassicPenaltyOrder& order,
    std::uint8_t first_kicker_side) {
    require_stage(flow, ClassicMatchFlowStage::penalties, "Penalty setup requires the penalties stage");
    if (flow.penalties) throw std::invalid_argument("Penalty shootout already started");
    if (flow.last_resolution && flow.last_resolution->penalty_first_kicker_side &&
        *flow.last_resolution->penalty_first_kicker_side != first_kicker_side) {
        throw std::invalid_argument("First kicker disagrees with the original random sample");
    }
    ClassicMatchFlowState next = flow;
    next.penalties = start_classic_penalty_session(order, first_kicker_side);
    return next;
}

ClassicMatchFlowState record_classic_flow_penalty(
    const ClassicMatchFlowState& flow,
    ClassicPenaltyDirection kick_direction,
    ClassicPenaltyDirection keeper_direction,
    bool goal_scored) {
    require_stage(flow, ClassicMatchFlowStage::penalties, "Penalty kick requires the penalties stage");
    if (!flow.penalties) throw std::invalid_argument("Penalty shootout has not been set up");

    ClassicMatchFlowState next = flow;
    next.penalties = apply_classic_penalty_kick_outcome(*flow.penalties, kick_direction, keeper_direction, goal_scored);
    if (next.penalties->tally.complete) {
        next.stage = ClassicMatchFlowStage::finished;
        next.summary = summarize_classic_match_result(flow.period, classic_match_flow_score(flow), next.penalties->tally);
        next.result_route = route_for(next.summary->outcome);
    }
    return next;
}

std::uint8_t classic_halftime_commentary_id(std::uint8_t stage) {
    if (stage >= 34u) throw std::invalid_argument("Classic stage must be in 0..33");
    if (stage >= 6u && stage <= 11u) return 73u;
    if (stage >= 22u && stage <= 24u) return 75u;
    return 71u;
}

std::optional<std::uint8_t> classic_halftime_story_cutscene_id(
    std::uint8_t stage,
    std::uint8_t seen_story) {
    if (stage >= 34u) throw std::invalid_argument("Classic stage must be in 0..33");
    if (stage <= seen_story) return std::nullopt;
    if (stage == 9u) return std::uint8_t{10};
    if (stage == 32u) return std::uint8_t{33};
    return std::nullopt;
}

namespace {

ClassicMatchPeriod resolve_timed_period(
    const PhaseSessionState& s,
    ClassicMatchPeriod fallback) noexcept {
    if (s.lifecycle && s.lifecycle->period27 && *s.lifecycle->period27 <= 3u) {
        return static_cast<ClassicMatchPeriod>(*s.lifecycle->period27);
    }
    if (s.score && s.score->kickoff <= 3u) {
        return static_cast<ClassicMatchPeriod>(s.score->kickoff);
    }
    return fallback;
}

ClassicOriginalPeriodContext extract_original_context(
    const PhaseSessionState& s,
    const ClassicMatchFlowState& flow) {
    const auto* last_res = (s.campaign && s.campaign->last_result) ? &*s.campaign->last_result : nullptr;
    std::uint8_t stage = flow.original.stage;
    if (s.lifecycle) {
        if ((s.lifecycle->stage == ClassicMatchLifecycleStage::result_pending ||
             s.lifecycle->stage == ClassicMatchLifecycleStage::ending) &&
            last_res && last_res->stage != ClassicCompletedMatchStage::continued) {
            stage = last_res->finished_stage26;
        } else if (s.lifecycle->dispatch) {
            stage = s.lifecycle->dispatch->stage26;
        } else if (s.experience) {
            stage = s.experience->opponent_stage;
        }
    } else if (s.experience) {
        stage = s.experience->opponent_stage;
    }

    std::uint8_t opponent = static_cast<std::uint8_t>(stage + 3u);
    if (s.lifecycle && s.lifecycle->dispatch) {
        opponent = s.lifecycle->dispatch->opponent2b;
    } else if (s.lifecycle && s.lifecycle->opponent2b) {
        opponent = *s.lifecycle->opponent2b;
    } else if (s.special_move_context && s.special_move_context->story_stage2b) {
        opponent = *s.special_move_context->story_stage2b;
    }

    std::uint8_t opening = (flow.original.opening_kickoff_side == 0u || flow.original.opening_kickoff_side == 11u)
        ? flow.original.opening_kickoff_side
        : std::uint8_t{0};
    if (s.lifecycle && s.lifecycle->dispatch) {
        opening = s.lifecycle->dispatch->opening44f;
    } else if (s.lifecycle && s.lifecycle->opening44f) {
        opening = *s.lifecycle->opening44f;
    }

    std::optional<std::uint8_t> pk_random{};
    if (flow.original.stage == stage && flow.original.opening_kickoff_side == opening &&
        flow.original.penalty_start_random) {
        if (!s.original_penalty || !s.original_penalty->first_side619 ||
            select_classic_penalty_first_kicker_side(*flow.original.penalty_start_random) ==
                *s.original_penalty->first_side619) {
            pk_random = flow.original.penalty_start_random;
        }
    }
    return ClassicOriginalPeriodContext{stage, opponent, opening, pk_random};
}

ClassicMatchPeriod infer_pre_pk_period(
    const PhaseSessionState& s,
    const ClassicOriginalPeriodContext& original,
    const std::array<std::uint8_t, 2>& reg_goals) {
    if (s.lifecycle && s.lifecycle->dispatch && s.lifecycle->dispatch->finished_period27 <= 3u) {
        return static_cast<ClassicMatchPeriod>(s.lifecycle->dispatch->finished_period27);
    }
    const auto second_half_res = resolve_original_classic_period_end(
        ClassicMatchPeriod::second_half,
        MatchScoreContext{reg_goals[0], reg_goals[1], 1u},
        original);
    return second_half_res.action == ClassicPeriodActionKind::start_penalty_shootout
        ? ClassicMatchPeriod::second_half
        : ClassicMatchPeriod::extra_second_half;
}

std::optional<ClassicPenaltyOrder> extract_pk_order(const ClassicOriginalPenaltyContext& pk) {
    if (pk.stage < ClassicOriginalPenaltyStage::order_returned || pk.order_known_mask != 1023u) {
        return std::nullopt;
    }
    ClassicPenaltyOrder order{};
    const ClassicPenaltyKickerOrder raw{pk.order431};
    for (std::uint8_t i = 0u; i < 5u; ++i) {
        order.home_kickers[i] = select_classic_penalty_order_kicker(raw, i, 0u);
        order.away_kickers[i] = select_classic_penalty_order_kicker(raw, i, 11u);
    }
    return order;
}

void sync_shootout_flow(
    const PhaseSessionState& s,
    const ClassicOriginalPeriodContext& original,
    const std::optional<ClassicPenaltySessionState>& prev_penalties,
    ClassicMatchFlowState& flow) {
    const auto* last_res = (s.campaign && s.campaign->last_result &&
                            s.campaign->last_result->stage != ClassicCompletedMatchStage::continued)
        ? &*s.campaign->last_result
        : nullptr;
    const auto* pk_summary = (last_res && last_res->penalties) ? &*last_res->penalties : nullptr;

    std::array<std::uint8_t, 2> reg_goals{};
    std::array<std::uint8_t, 2> pk_goals{};
    std::optional<std::uint8_t> first_side{};
    std::uint8_t settled_kicks = 0u;
    std::optional<ClassicPenaltyOrder> order_opt{};
    bool shootout_complete = false;

    if (s.original_penalty) {
        const auto& pk = *s.original_penalty;
        reg_goals = pk.regulation_goals;
        pk_goals = pk.goals610;
        first_side = pk.first_side619;
        settled_kicks = static_cast<std::uint8_t>(
            s.area_defender_cursor +
            (pk.stage == ClassicOriginalPenaltyStage::decide_round ? 1u : 0u));
        order_opt = extract_pk_order(pk);
        shootout_complete = pk.stage >= ClassicOriginalPenaltyStage::merge_score;
    } else if (pk_summary) {
        reg_goals = pk_summary->regulation_goals;
        pk_goals = pk_summary->goals610;
        first_side = pk_summary->first_side619;
        settled_kicks = pk_summary->counter616;
        shootout_complete = true;
    } else {
        throw std::invalid_argument("Penalty flow sync requires original penalty state or summary");
    }

    const auto pre_pk_period = infer_pre_pk_period(s, original, reg_goals);
    ClassicMatchFlowState synced = begin_classic_match_flow(original);
    synced.period = pre_pk_period;
    synced.home_goals = reg_goals[0];
    synced.away_goals = reg_goals[1];
    synced = end_classic_flow_period(synced);

    if (first_side && (*first_side == 0u || *first_side == 11u)) {
        const ClassicPenaltyOrder effective_order = order_opt.value_or(
            prev_penalties ? prev_penalties->order : ClassicPenaltyOrder{});
        const bool same_shootout = prev_penalties &&
            prev_penalties->tally.first_kicker_side == *first_side &&
            (!order_opt || (prev_penalties->order.home_kickers == effective_order.home_kickers &&
                            prev_penalties->order.away_kickers == effective_order.away_kickers));
        if (same_shootout) {
            const unsigned prev_taken = unsigned(prev_penalties->tally.home_taken) +
                unsigned(prev_penalties->tally.away_taken);
            if (prev_taken == settled_kicks &&
                prev_penalties->tally.home_scored == pk_goals[0] &&
                prev_penalties->tally.away_scored == pk_goals[1]) {
                synced.penalties = *prev_penalties;
            } else if (prev_taken + 1u == settled_kicks && !prev_penalties->tally.complete &&
                       s.action && s.action->action >= 7u && s.action->action <= 9u &&
                       s.keeper_menu_action && *s.keeper_menu_action >= 7u && *s.keeper_menu_action <= 9u &&
                       s.area_sequence_result <= 2u) {
                auto updated = apply_classic_penalty_kick_outcome(
                    *prev_penalties,
                    static_cast<ClassicPenaltyDirection>(s.action->action - 7u),
                    static_cast<ClassicPenaltyDirection>(*s.keeper_menu_action - 7u),
                    s.area_sequence_result == 0u);
                if (s.original_penalty && settled_kicks > 10u && !updated.history.empty()) {
                    const std::uint8_t round_idx = classic_penalty_pair_index(
                        static_cast<std::uint8_t>(settled_kicks - 1u));
                    updated.history.back().kicker_id = select_classic_penalty_order_kicker(
                        ClassicPenaltyKickerOrder{s.original_penalty->order431},
                        round_idx,
                        updated.history.back().kicking_side);
                }
                if (updated.tally.home_scored == pk_goals[0] &&
                    updated.tally.away_scored == pk_goals[1]) {
                    synced.penalties = std::move(updated);
                }
            }
        }

        if (!synced.penalties) {
            if (order_opt || !s.original_penalty) {
                auto reconstructed = start_classic_penalty_session(effective_order, *first_side);
                reconstructed.tally.home_taken = static_cast<std::uint8_t>(
                    *first_side == 0u ? (settled_kicks + 1u) / 2u : settled_kicks / 2u);
                reconstructed.tally.away_taken = static_cast<std::uint8_t>(
                    *first_side == 0u ? settled_kicks / 2u : (settled_kicks + 1u) / 2u);
                reconstructed.tally.home_scored = pk_goals[0];
                reconstructed.tally.away_scored = pk_goals[1];
                reconstructed.tally.current_side = static_cast<std::uint8_t>(
                    (settled_kicks & 1u) ? (*first_side ^ 11u) : *first_side);
                if (shootout_complete) {
                    reconstructed.tally.complete = true;
                    if (pk_goals[0] != pk_goals[1]) {
                        reconstructed.tally.winner = pk_goals[0] > pk_goals[1]
                            ? ClassicMatchOutcome::home_win
                            : ClassicMatchOutcome::away_win;
                    }
                }
                synced.penalties = std::move(reconstructed);
            }
        }
    }

    const bool finish_requested = s.phase == FieldSessionPhase::match_result_pending ||
        (s.lifecycle && (s.lifecycle->stage == ClassicMatchLifecycleStage::result_pending ||
                         s.lifecycle->stage == ClassicMatchLifecycleStage::ending)) ||
        (synced.penalties && synced.penalties->tally.complete);
    if (finish_requested && synced.penalties && synced.penalties->tally.complete &&
        synced.penalties->tally.winner && *synced.penalties->tally.winner != ClassicMatchOutcome::draw) {
        synced.stage = ClassicMatchFlowStage::finished;
        synced.summary = summarize_classic_match_result(
            pre_pk_period, classic_match_flow_score(synced), synced.penalties->tally);
        synced.result_route = last_res ? last_res->route : route_for(synced.summary->outcome);
    }

    flow = std::move(synced);
}

} // namespace

void sync_classic_match_flow(const MatchRuntimeState& runtime, ClassicMatchFlowState& flow) {
    const auto& s = runtime.session;
    const auto original = extract_original_context(s, flow);
    const auto* last_res = (s.campaign && s.campaign->last_result &&
                            s.campaign->last_result->stage != ClassicCompletedMatchStage::continued)
        ? &*s.campaign->last_result
        : nullptr;

    if (!s.lifecycle) {
        const auto period = resolve_timed_period(s, flow.period);
        const std::uint8_t left = s.score ? s.score->left_goals : flow.home_goals;
        const std::uint8_t right = s.score ? s.score->right_goals : flow.away_goals;
        if (s.original_penalty) {
            sync_shootout_flow(s, original, flow.penalties, flow);
            return;
        }
        if (is_classic_period_session_phase(s.phase)) {
            ClassicMatchFlowState synced = begin_classic_match_flow(original);
            synced.period = period;
            synced.home_goals = left;
            synced.away_goals = right;
            flow = end_classic_flow_period(synced);
            return;
        }
        flow.original = original;
        flow.stage = ClassicMatchFlowStage::playing;
        flow.period = period;
        flow.home_goals = left;
        flow.away_goals = right;
        flow.penalties.reset();
        flow.summary.reset();
        flow.result_route.reset();
        return;
    }

    const auto& lc = *s.lifecycle;
    switch (lc.stage) {
    case ClassicMatchLifecycleStage::opening_kickoff: {
        ClassicMatchFlowState synced = begin_classic_match_flow(original);
        if (s.score) {
            synced.home_goals = s.score->left_goals;
            synced.away_goals = s.score->right_goals;
        }
        flow = std::move(synced);
        return;
    }
    case ClassicMatchLifecycleStage::timed_match: {
        const auto period = resolve_timed_period(s, flow.period);
        const bool same_match = flow.stage != ClassicMatchFlowStage::finished &&
            flow.original.stage == original.stage &&
            (period != ClassicMatchPeriod::first_half || !flow.last_resolution);
        const auto preserved_resolution = same_match ? flow.last_resolution : std::optional<ClassicPeriodResolution>{};
        ClassicMatchFlowState synced = begin_classic_match_flow(original);
        synced.period = period;
        synced.home_goals = s.score ? s.score->left_goals : 0u;
        synced.away_goals = s.score ? s.score->right_goals : 0u;
        synced.last_resolution = preserved_resolution;
        flow = std::move(synced);
        return;
    }
    case ClassicMatchLifecycleStage::interval: {
        ClassicMatchPeriod finished_period = flow.period;
        if (lc.dispatch && lc.dispatch->finished_period27 <= 3u) {
            finished_period = static_cast<ClassicMatchPeriod>(lc.dispatch->finished_period27);
        } else if (lc.period27 && *lc.period27 <= 3u) {
            finished_period = static_cast<ClassicMatchPeriod>(*lc.period27);
        }
        const std::array<std::uint8_t, 2> goals = lc.dispatch
            ? lc.dispatch->goals
            : (s.score ? std::array<std::uint8_t, 2>{s.score->left_goals, s.score->right_goals}
                       : std::array<std::uint8_t, 2>{flow.home_goals, flow.away_goals});
        ClassicMatchFlowState synced = begin_classic_match_flow(original);
        synced.period = finished_period;
        synced.home_goals = goals[0];
        synced.away_goals = goals[1];
        flow = end_classic_flow_period(synced);
        return;
    }
    case ClassicMatchLifecycleStage::penalties:
        sync_shootout_flow(s, original, flow.penalties, flow);
        return;
    case ClassicMatchLifecycleStage::result_pending:
    case ClassicMatchLifecycleStage::ending: {
        if (s.original_penalty || (last_res && last_res->penalties)) {
            sync_shootout_flow(s, original, flow.penalties, flow);
            return;
        }
        ClassicMatchPeriod finished_period = flow.period;
        if (last_res && last_res->finished_period27 <= 3u) {
            finished_period = static_cast<ClassicMatchPeriod>(last_res->finished_period27);
        } else if (lc.dispatch && lc.dispatch->finished_period27 <= 3u) {
            finished_period = static_cast<ClassicMatchPeriod>(lc.dispatch->finished_period27);
        } else if (lc.period27 && *lc.period27 <= 3u) {
            finished_period = static_cast<ClassicMatchPeriod>(*lc.period27);
        }
        const std::array<std::uint8_t, 2> goals = last_res
            ? last_res->goals
            : (lc.dispatch ? lc.dispatch->goals
                           : (s.score ? std::array<std::uint8_t, 2>{s.score->left_goals, s.score->right_goals}
                                      : std::array<std::uint8_t, 2>{flow.home_goals, flow.away_goals}));
        ClassicMatchFlowState synced = begin_classic_match_flow(original);
        synced.period = finished_period;
        synced.home_goals = goals[0];
        synced.away_goals = goals[1];
        synced = end_classic_flow_period(synced);
        if (last_res) {
            synced.result_route = last_res->route;
        }
        flow = std::move(synced);
        return;
    }
    }
    throw std::invalid_argument("Unsupported Classic match lifecycle stage");
}

} // namespace captain
