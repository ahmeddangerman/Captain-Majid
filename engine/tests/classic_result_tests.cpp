#include "captain/classic_result.hpp"

#include <iostream>
#include <stdexcept>

using namespace captain;

namespace {
void require(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}
} // namespace

int main() {
    try {
        // 1. Period-end transitions: 1st half -> 2nd half (away kickoff, halftime stamina index 1)
        const auto halftime = resolve_classic_period_end(
            ClassicMatchPeriod::first_half, MatchScoreContext{1, 0, 0});
        require(halftime.action == ClassicPeriodActionKind::start_next_period &&
                halftime.next_period == ClassicMatchPeriod::second_half &&
                halftime.next_clock_remaining == 180 &&
                halftime.next_kickoff_side == 11 &&
                halftime.stamina_recovery_index == 1,
                "halftime resolution mismatch");

        // 2. Second half end: win finishes match, draw enters ET1 (home kickoff, stamina index 2)
        const auto reg_win = resolve_classic_period_end(
            ClassicMatchPeriod::second_half, MatchScoreContext{2, 1, 1});
        require(reg_win.action == ClassicPeriodActionKind::finish_match &&
                reg_win.outcome == ClassicMatchOutcome::home_win,
                "regulation win mismatch");

        const auto reg_draw_to_et = resolve_classic_period_end(
            ClassicMatchPeriod::second_half, MatchScoreContext{1, 1, 1});
        require(reg_draw_to_et.action == ClassicPeriodActionKind::start_next_period &&
                reg_draw_to_et.next_period == ClassicMatchPeriod::extra_first_half &&
                reg_draw_to_et.next_clock_remaining == 90 &&
                reg_draw_to_et.next_kickoff_side == 0 &&
                reg_draw_to_et.stamina_recovery_index == 2,
                "ET1 transition mismatch");

        // 3. ET1 -> ET2 (away kickoff, NO stamina recovery) -> PK shootout if still tied
        const auto et_half = resolve_classic_period_end(
            ClassicMatchPeriod::extra_first_half, MatchScoreContext{1, 1, 0});
        require(et_half.action == ClassicPeriodActionKind::start_next_period &&
                et_half.next_period == ClassicMatchPeriod::extra_second_half &&
                et_half.next_clock_remaining == 90 &&
                et_half.next_kickoff_side == 11 &&
                et_half.stamina_recovery_index == 0,
                "ET2 transition mismatch");

        const auto et_draw_to_pk = resolve_classic_period_end(
            ClassicMatchPeriod::extra_second_half, MatchScoreContext{2, 2, 1});
        require(et_draw_to_pk.action == ClassicPeriodActionKind::start_penalty_shootout,
                "ET2 tied must enter penalty shootout");

        const auto extended_halftime = resolve_original_classic_period_end(
            ClassicMatchPeriod::first_half, {1, 2, 4}, {11, 14, 11});
        require(extended_halftime.next_clock_remaining == 210 && extended_halftime.next_kickoff_side == 0,
                "original extended regulation or opening side mismatch");

        const auto direct_penalties = resolve_original_classic_period_end(
            ClassicMatchPeriod::second_half, {2, 2, 0}, {7, 10, 0, std::uint8_t{128}});
        require(direct_penalties.action == ClassicPeriodActionKind::start_penalty_shootout &&
                direct_penalties.penalty_first_kicker_side == 11 && !direct_penalties.next_period && !direct_penalties.outcome,
                "original direct penalty branch or captured first side mismatch");

        const auto stage_loss = resolve_original_classic_period_end(
            ClassicMatchPeriod::second_half, {0, 0, 0}, {22, 25, 0});
        const auto stage_advance = resolve_original_classic_period_end(
            ClassicMatchPeriod::extra_second_half, {1, 1, 0}, {32, 35, 0});
        require(stage_loss.outcome == ClassicMatchOutcome::draw && stage_loss.result_route == ClassicResultRoute::loss_scene &&
                stage_advance.outcome == ClassicMatchOutcome::draw && stage_advance.result_route == ClassicResultRoute::advance_after_draw,
                "original tied stage routing mismatch");

        const ClassicPeriodConfig custom{51, 18, ClassicTiebreakerRule::allow_draw};
        const auto custom_interval = resolve_classic_period_end(ClassicMatchPeriod::first_half, {0, 0, 0}, custom);
        const auto custom_tie = resolve_classic_period_end(ClassicMatchPeriod::second_half, {0, 0, 0}, custom);
        require(custom_interval.next_clock_remaining == 51 && custom_tie.action == ClassicPeriodActionKind::finish_match &&
                custom_tie.outcome == ClassicMatchOutcome::draw && !custom_tie.result_route,
                "custom period duration or draw policy mismatch");

        // 4. Next-period field preparation clears stun/penalties & applies interval stamina
        FieldPhaseState field{};
        FieldPlayerProfiles field_profiles{};
        GoalkeeperProfiles keeper_profiles{};
        WorldStepContent world{};
        field_profiles.ordinary.fill(0);
        field_profiles.skills.resize(1);
        keeper_profiles.ordinary.fill(0);
        keeper_profiles.skills.resize(1);
        world.stamina_curve.fill(400);

        for (unsigned id = 0; id <= 10; ++id) field.roster[id] = {1, 0, 200};
        field.roster[1] = {1, 0, 200};  // Normal player (max 400 -> +50 at halftime = 250)
        field.roster[2] = {32, 0, 200}; // Misugi type 32 (max 400 -> +25 at halftime = 225)
        field.motion[0].status = 5;
        field.keepers[0].penalty = 79;
        field.keepers[0].stun = 3;
        field.ball_x = 120;
        field.ball_y = 132;
        field.selected_defenders = 2;

        const auto after_ht_field = prepare_classic_next_period_field(
            field, halftime, field_profiles, keeper_profiles, world);
        require(after_ht_field.side == 11 && after_ht_field.ball_x == 0 && after_ht_field.selected_defenders == 0,
                "next-period ball/side reset mismatch");
        require(after_ht_field.motion[0].status == 0 && after_ht_field.keepers[0].penalty == 0 && after_ht_field.keepers[0].stun == 0,
                "next-period stun/penalty clear mismatch");
        require(after_ht_field.roster[1].stamina == 250 && after_ht_field.roster[2].stamina == 225,
                "halftime stamina recovery mismatch");

        // 5. Penalty shootout: mathematical early clinch (3-0 after 3 rounds) & sudden death (round 6)
        auto pk_clinch = begin_classic_penalty_shootout(0);
        for (int i = 0; i < 3; ++i) {
            pk_clinch = record_classic_penalty_kick(pk_clinch, true);  // Home scores (1, 2, 3)
            require(!pk_clinch.complete || i == 2, "premature clinch before away 3rd miss");
            if (!pk_clinch.complete) {
                pk_clinch = record_classic_penalty_kick(pk_clinch, false); // Away misses (0, 0, 0)
            }
        }
        require(pk_clinch.complete && pk_clinch.winner == ClassicMatchOutcome::home_win &&
                pk_clinch.home_scored == 3 && pk_clinch.away_scored == 0,
                "3-0 early PK clinch failed");

        auto pk_sd = begin_classic_penalty_shootout(0);
        for (int i = 0; i < 5; ++i) {
            pk_sd = record_classic_penalty_kick(pk_sd, true);
            pk_sd = record_classic_penalty_kick(pk_sd, true);
        }
        require(!pk_sd.complete && pk_sd.home_scored == 5 && pk_sd.away_scored == 5,
                "5-5 tied shootout should enter sudden death");
        pk_sd = record_classic_penalty_kick(pk_sd, false); // Home misses #6
        require(!pk_sd.complete, "sudden death must give second kicker their attempt");
        pk_sd = record_classic_penalty_kick(pk_sd, true);  // Away scores #6 -> wins 6-5!
        require(pk_sd.complete && pk_sd.winner == ClassicMatchOutcome::away_win,
                "sudden death away win mismatch");

        const auto pk_summary = summarize_classic_match_result(
            ClassicMatchPeriod::extra_second_half, MatchScoreContext{2, 2, 1}, pk_clinch);
        require(pk_summary.outcome == ClassicMatchOutcome::home_win &&
                pk_summary.decided_by_penalties &&
                !pk_summary.decided_by_extra_time &&
                pk_summary.campaign_advances,
                "PK match result summary mismatch");

        // 6. Post-match XP -> Level progression (never lowers higher existing level; skips generic type 0)
        ExperienceContent xp_content{};
        xp_content.campaign_offsets = {0, 0, 0};
        xp_content.player_mappings.fill(15); // unmapped sentinel
        xp_content.player_mappings[10] = 0;  // player type 10 -> xp slot 0
        xp_content.player_mappings[7] = 1;   // player type 7  -> xp slot 1

        ExperienceState xp{};
        xp.campaign = 0;
        xp.opponent_stage = 0;
        xp.totals[0] = 250; // crosses 100 and 200 -> level 2
        xp.totals[1] = 50;  // below 100 -> level 0, must not lower existing level 3!

        FieldRoster roster{};
        roster[0] = {0, 0, 300};  // Generic type 0 -> skipped
        roster[9] = {10, 0, 500}; // Tsubasa-like slot -> 0 -> 2
        roster[6] = {7, 3, 450};  // Already level 3 -> stays 3

        const ClassicLevelCurve curve{{100, 200, 350, 550}};
        const auto progressed = apply_classic_post_match_levels(roster, xp, xp_content, curve);
        require(progressed.roster[9].level == 2 && progressed.roster[6].level == 3 && progressed.roster[0].level == 0,
                "post-match roster levels mismatch");
        require(progressed.level_ups.size() == 1 &&
                progressed.level_ups[0].roster_slot == 9 &&
                progressed.level_ups[0].old_level == 0 &&
                progressed.level_ups[0].new_level == 2,
                "level-up event record mismatch");

        std::cout << "PASS classic_result_tests\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
