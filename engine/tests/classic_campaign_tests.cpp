#include "captain/classic_campaign.hpp"

#include <cassert>
#include <iostream>
#include <stdexcept>

namespace {

template <typename Fn>
void expect_invalid(Fn&& fn) {
    bool threw = false;
    try {
        fn();
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    assert(threw);
}

captain::ExperienceContent make_sample_xp_content() {
    captain::ExperienceContent c{};
    c.campaign_offsets = {0u, 0u, 0u};
    c.player_mappings.fill(0xFFu); // unmapped by default
    c.player_mappings[1] = 0u;     // Tsubasa (type 1) -> XP slot 0
    c.player_mappings[33] = 1u;    // Home GK (type 33) -> XP slot 1
    c.reward_factors.fill(64u);
    c.stage_bases.fill(100u);
    return c;
}

void test_regulation_clock_and_fixture_builder() {
    assert(captain::classic_regulation_half_clock(3u) == 180u);
    assert(captain::classic_regulation_half_clock(14u) == 210u);
    assert(captain::classic_regulation_half_clock(18u) == 210u);
    assert(captain::classic_regulation_half_clock(25u) == 180u);
    assert(captain::classic_regulation_half_clock(26u) == 210u);

    assert(captain::default_classic_campaign_for_stage(0u) == 0u);
    assert(captain::default_classic_campaign_for_stage(6u) == 1u);
    assert(captain::default_classic_campaign_for_stage(13u) == 2u);
    assert(captain::default_classic_campaign_for_stage(33u) == 2u);
    expect_invalid([] { captain::default_classic_campaign_for_stage(34u); });

    captain::ClassicCampaignState camp{};
    camp.current_stage = 14u;
    camp.player_levels[1] = 22u;  // Tsubasa level 22
    camp.player_levels[33] = 19u; // GK level 19
    camp.campaign_xp[2][0] = 450u;

    captain::ClassicStageDefinition stage_def{};
    stage_def.stage = 14u;
    stage_def.campaign = 2u;
    stage_def.opponent_team = 18u; // 210-tick opponent!
    stage_def.away_lineup.fill({0u, 20u, std::nullopt});

    const auto fixture = captain::build_classic_campaign_fixture(camp, stage_def, 11u);
    assert(fixture.half_clock == 210u);
    assert(fixture.campaign == 2u);
    assert(fixture.opponent_stage == 14u);
    assert(fixture.initial_kickoff_side == 11u);
    assert(fixture.home_lineup[9].type == 1u && fixture.home_lineup[9].level == 22u);
    assert(fixture.home_lineup[0].type == 33u && fixture.home_lineup[0].level == 19u);
    assert(fixture.prior_experience_totals.has_value());
    assert((*fixture.prior_experience_totals)[0] == 450u);
}

void test_post_match_progression_retry_and_special_stage_routes() {
    const auto xp_content = make_sample_xp_content();
    const captain::ClassicLevelCurve curve{{100u, 250u, 500u}};

    captain::ClassicCampaignState camp{};
    camp.current_stage = 22u;

    captain::FieldRoster roster{};
    roster[0] = {33u, 0u, 400u};
    for (std::size_t i = 1; i < 11u; ++i) {
        roster[i] = {static_cast<std::uint8_t>(i == 9u ? 1u : 10u), 0u, 400u};
    }

    captain::ExperienceState xp{};
    xp.campaign = 2u;
    xp.opponent_stage = 22u;
    xp.totals[0] = 260u; // Tsubasa crosses level 2 (250)
    xp.totals[1] = 120u; // GK crosses level 1 (100)
    xp.totals[10] = 256u; // $0469 display flag marker

    // Stage 22 tied regulation -> loss_scene: retains XP & promotes levels, increments retries, stays on stage 22!
    const auto loss_res = captain::apply_classic_campaign_match_outcome(
        camp, roster, xp, captain::ClassicResultRoute::loss_scene, xp_content, curve);
    assert(!loss_res.stage_advanced);
    assert(!loss_res.campaign_finished);
    assert(loss_res.state.current_stage == 22u);
    assert(loss_res.state.retries == 1u);
    assert(loss_res.state.total_matches_played == 1u);
    assert(loss_res.state.player_levels[1] == 2u);
    assert(loss_res.state.player_levels[33] == 1u);
    assert(loss_res.state.campaign_xp[2][0] == 260u);
    // $0469 display marker stripped cleanly!
    assert(loss_res.state.campaign_xp[2][10] == 0u);
    assert(loss_res.level_ups.size() == 2u);

    // Stage 32 tied after ET -> advance_after_draw advances to final stage 33!
    auto stage32 = loss_res.state;
    stage32.current_stage = 32u;
    xp.opponent_stage = 32u;
    xp.totals[0] = 520u; // Tsubasa crosses level 3 (500)
    const auto draw_adv = captain::apply_classic_campaign_match_outcome(
        stage32, roster, xp, captain::ClassicResultRoute::advance_after_draw, xp_content, curve);
    assert(draw_adv.stage_advanced);
    assert(!draw_adv.campaign_finished);
    assert(draw_adv.state.current_stage == 33u);
    assert(draw_adv.state.player_levels[1] == 3u);

    // Clearing final stage 33 marks campaign completed!
    xp.opponent_stage = 33u;
    const auto cleared = captain::apply_classic_campaign_match_outcome(
        draw_adv.state, roster, xp, captain::ClassicResultRoute::home_win_scene, xp_content, curve);
    assert(cleared.campaign_finished);
    assert(cleared.state.completed);
    assert(cleared.state.current_stage == 33u);

    // Further matches on a completed campaign are rejected.
    expect_invalid([&] {
        captain::apply_classic_campaign_match_outcome(
            cleared.state, roster, xp, captain::ClassicResultRoute::home_win_scene, xp_content, curve);
    });
}

void test_serialization_round_trip_and_corruption_guards() {
    captain::ClassicCampaignState state{};
    state.current_stage = 19u;
    state.completed = false;
    state.total_matches_played = 23u;
    state.retries = 4u;
    state.player_levels[1] = 35u;
    state.player_levels[10] = 28u;
    state.campaign_xp[0][0] = 800u;
    state.campaign_xp[2][4] = 1950u;

    const auto bytes = captain::serialize_classic_campaign(state);
    const auto loaded = captain::deserialize_classic_campaign(bytes);
    assert(loaded.current_stage == 19u);
    assert(!loaded.completed);
    assert(loaded.total_matches_played == 23u);
    assert(loaded.retries == 4u);
    assert(loaded.player_levels == state.player_levels);
    assert(loaded.campaign_xp == state.campaign_xp);

    // Corrupted magic, truncated buffer, invalid stage, or level > 127 are rejected atomically.
    auto bad_magic = bytes;
    bad_magic[0] = 'X';
    expect_invalid([&] { captain::deserialize_classic_campaign(bad_magic); });

    auto truncated = bytes;
    truncated.pop_back();
    expect_invalid([&] { captain::deserialize_classic_campaign(truncated); });

    auto bad_stage = bytes;
    bad_stage[9] = 34u;
    expect_invalid([&] { captain::deserialize_classic_campaign(bad_stage); });

    auto bad_level = bytes;
    bad_level[16] = 128u;
    expect_invalid([&] { captain::deserialize_classic_campaign(bad_level); });
}

} // namespace

int main() {
    test_regulation_clock_and_fixture_builder();
    test_post_match_progression_retry_and_special_stage_routes();
    test_serialization_round_trip_and_corruption_guards();
    std::cout << "PASS classic_campaign_tests\n";
    return 0;
}
