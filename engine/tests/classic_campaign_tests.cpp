#include "captain/classic_campaign.hpp"

#include <cassert>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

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

struct BridgeProviders {
    captain::ClassicOriginalPasswordContent pwd{};
    captain::ClassicProgressionContent progression{};
    captain::ExperienceContent xp{};
    captain::ClassicFixtureCatalog fixtures{};
};

BridgeProviders make_bridge_providers() {
    BridgeProviders p{};
    for (unsigned i = 0; i < 64u; ++i) {
        const auto threshold = static_cast<std::uint16_t>(100u * i);
        p.pwd.level_thresholds[i] = threshold;
        p.progression.levels.thresholds[i] = threshold;
        p.pwd.permutation[i] = static_cast<std::uint8_t>((7u * i + 3u) % 64u);
    }
    p.pwd.encoder_adjacent_cap_word = 6400u;
    p.pwd.checksum_bias = 0x555u;
    p.pwd.mode_threshold = 1u;
    p.pwd.restored_mode = 5u;
    p.pwd.confirmation_marker = 64u;
    for (unsigned i = 0; i < 18u; ++i) {
        p.pwd.packed_offsets[i] = static_cast<std::uint8_t>((6u * i) / 8u);
    }

    for (std::size_t row = 0; row < 3u; ++row) {
        for (std::size_t slot = 0; slot < 10u; ++slot) {
            p.progression.xp_remaps.source_slots[row][slot] = static_cast<std::uint8_t>(slot);
        }
    }
    for (std::uint8_t stage = 0; stage < 34u; ++stage) {
        p.progression.campaign_by_stage[stage] =
            stage >= 16u ? 2u : (stage >= 6u && stage < 12u ? 1u : 0u);
    }

    p.xp.campaign_offsets = {0u, 35u, 35u};
    p.xp.player_mappings.fill(0xFFu);
    for (std::uint8_t type = 1u; type <= 34u; ++type) {
        p.xp.player_mappings[type] = static_cast<std::uint8_t>((type - 1u) % 10u);
        p.xp.player_mappings[35u + type] = static_cast<std::uint8_t>((34u - type) % 10u);
    }

    // Synthetic A86E-shaped seeds: distinct active 0..11, 12..23, 24..34 and bench 35..44.
    const std::array<std::uint8_t, 11> act0{2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 1u, 11u};
    const std::array<std::uint8_t, 11> act1{15u, 13u, 14u, 20u, 16u, 12u, 19u, 18u, 21u, 17u, 22u};
    const std::array<std::uint8_t, 11> act2{34u, 27u, 28u, 20u, 29u, 23u, 24u, 17u, 26u, 1u, 21u};
    const std::array<std::uint8_t, 10> res2{25u, 31u, 16u, 18u, 19u, 22u, 30u, 32u, 33u, 15u};
    for (std::size_t i = 0; i < 11u; ++i) {
        p.fixtures.home_seeds[i] = act0[i];
        p.fixtures.home_seeds[12u + i] = act1[i];
        p.fixtures.home_seeds[24u + i] = act2[i];
    }
    p.fixtures.home_seeds[11] = 0u;
    p.fixtures.home_seeds[23] = 2u;
    p.fixtures.home_seeds[45] = 1u;
    for (std::size_t i = 0; i < 10u; ++i) {
        p.fixtures.home_seeds[35u + i] = res2[i];
    }
    p.fixtures.team_records[0] = std::vector<std::uint8_t>{0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 15u};
    return p;
}

void test_original_password_stage_under_16_and_boundaries() {
    const auto p = make_bridge_providers();

    captain::ClassicOriginalPasswordDecoded decoded{};
    decoded.stage26 = 5u;
    decoded.mode446 = 0u;
    decoded.flags448 = 0u;
    decoded.misugi44d = 0u;
    for (std::size_t i = 0; i < 10u; ++i) {
        decoded.experience[i] = static_cast<std::uint16_t>((i + 2u) * 100u + 25u);
    }

    const auto s5 = captain::restore_classic_campaign_from_original_password(
        decoded, p.progression, p.xp, p.fixtures);
    require(s5.campaign_act == 0u, "Stage 5 must select campaign 0");
    require(s5.opponent_team == 8u, "Stage 5 opponent_team must be stage + 3");
    require(s5.home_formation == 0u, "Stage 5 formation mismatch");
    require(s5.mode446 == 0u && s5.flags448 == 0u && s5.misugi44d == 0u, "Stage 5 metadata mismatch");
    require(s5.campaign.current_stage == 5u && !s5.campaign.completed && s5.campaign.retries == 0u,
            "Stage 5 campaign metadata mismatch");
    for (std::size_t i = 0; i < 11u; ++i) {
        const auto expected_type = p.fixtures.home_seeds[i];
        const auto slot = p.xp.player_mappings[expected_type] & 15u;
        const auto expected_level = static_cast<std::uint8_t>(decoded.experience[slot] / 100u);
        require(s5.home_players[i].type == expected_type && s5.home_players[i].level == expected_level,
                "Stage 5 home player type/level mismatch");
        require(s5.campaign.player_levels[expected_type] == expected_level,
                "Stage 5 persistent home level mismatch");
    }
    for (const auto& reserve : s5.reserve_players) {
        require(reserve.type == 0u && reserve.level == 0u,
                "Stage < 16 must leave all 10 reserve slots zero");
    }
    for (std::size_t t = 12u; t < s5.campaign.player_levels.size(); ++t) {
        require(s5.campaign.player_levels[t] == 0u,
                "Stage < 16 must not populate non-active player levels");
    }

    // 02:A86E boundary: stage 12 belongs to campaign 0 (< 16), NOT campaign 1 or 2!
    decoded.stage26 = 12u;
    const auto s12 = captain::restore_classic_campaign_from_original_password(
        decoded, p.progression, p.xp, p.fixtures);
    require(s12.campaign_act == 0u && s12.opponent_team == 15u && s12.home_formation == 0u,
            "Stage 12 did not follow 02:A86E campaign 0 boundary");
    require(s12.reserve_players[0].type == 0u && s12.reserve_players[9].level == 0u,
            "Stage 12 must leave reserves empty (< 16)");
}

void test_original_password_stage_16_plus_reserves_misugi_and_round_trip() {
    const auto p = make_bridge_providers();

    captain::ClassicCampaignState initial{};
    initial.current_stage = 16u;
    initial.retries = 3u; // losses & 1 == 1
    for (std::size_t slot = 0; slot < 10u; ++slot) {
        initial.campaign_xp[2][slot] = static_cast<std::uint16_t>((slot + 1u) * 500u + 50u);
    }
    initial.campaign_xp[2][10] = 256u; // $0469 display alias must never be encoded

    const std::array<std::uint8_t, 2> entropy{0x20u, 0x90u};
    const auto enc_input = captain::make_classic_original_password_input(
        initial, p.progression, 5u, 1u, std::nullopt);
    require(!enc_input.entropy_e1_e2.has_value(),
            "make_classic_original_password_input must not fabricate entropy");
    require(enc_input.flags448 == 1u && enc_input.misugi44d == 1u && enc_input.mode446 == 5u,
            "Encoder bridge metadata mismatch");

    const auto symbols = captain::encode_classic_campaign_original_password(
        initial, p.progression, p.pwd, entropy, 5u, 1u);

    captain::ClassicOriginalCampaignContinueState state{};
    require(captain::apply_classic_original_password(
                state, symbols, p.pwd, p.progression, p.xp, p.fixtures),
            "Valid stage-16 password was rejected");
    require(state.campaign.current_stage == 16u && state.campaign_act == 2u,
            "Stage 16 act/stage mismatch");
    require(state.opponent_team == 19u && state.home_formation == 1u,
            "Stage 16 opponent_team/formation mismatch");
    require(state.mode446 == 5u && state.flags448 == 1u && state.campaign.retries == 1u &&
                state.misugi44d == 1u,
            "Stage 16 decoded flags/misugi mismatch");
    require(state.campaign.campaign_xp[2][10] == 0u,
            "Restored password must clear slot-10 display alias");

    for (std::size_t i = 0; i < 11u; ++i) {
        const auto type = p.fixtures.home_seeds[24u + i];
        const auto slot = p.xp.player_mappings[35u + type] & 15u;
        const auto expected_level = static_cast<std::uint8_t>(
            state.campaign.campaign_xp[2][slot] / 100u);
        require(state.home_players[i].type == type && state.home_players[i].level == expected_level,
                "Stage >= 16 home player level mismatch");
        require(state.campaign.player_levels[type] == expected_level,
                "Stage >= 16 persistent active level mismatch");
    }
    for (std::size_t i = 0; i < 10u; ++i) {
        const auto type = p.fixtures.home_seeds[35u + i];
        const auto slot = p.xp.player_mappings[35u + type] & 15u;
        const auto expected_level = static_cast<std::uint8_t>(
            state.campaign.campaign_xp[2][slot] / 100u);
        require(state.reserve_players[i].type == type &&
                    state.reserve_players[i].level == expected_level,
                "Stage >= 16 reserve player level mismatch");
        require(state.campaign.player_levels[type] == expected_level,
                "Stage >= 16 persistent reserve level mismatch");
    }
    // Misugi (type 32, reserve slot 7) keeps his populated level even when misugi44d == 1.
    require(state.reserve_players[7].type == 32u && state.reserve_players[7].level > 0u,
            "Stage 16 must populate Misugi level even when misugi44d == 1");

    // Re-encode directly from ContinueState at stage 32 with misugi44d == 0 and even retries (4 -> 0).
    state.campaign.current_stage = 32u;
    state.campaign.retries = 4u;
    state.flags448 = 0u;
    state.misugi44d = 0u;
    const auto symbols32 = captain::encode_classic_campaign_original_password(
        state, p.progression, p.pwd, entropy);
    captain::ClassicOriginalCampaignContinueState state32{};
    require(captain::apply_classic_original_password(
                state32, symbols32, p.pwd, p.progression, p.xp, p.fixtures),
            "Stage 32 round-trip encode/apply failed");
    require(state32.campaign.current_stage == 32u && state32.opponent_team == 35u &&
                state32.flags448 == 0u && state32.campaign.retries == 0u &&
                state32.misugi44d == 0u && state32.reserve_players[7].type == 32u &&
                state32.reserve_players[7].level > 0u,
            "Stage 32 round-trip fields mismatch");
}

void test_original_password_checksum_and_validation_are_atomic() {
    const auto p = make_bridge_providers();
    const std::array<std::uint8_t, 2> entropy{0x10u, 0x30u};

    captain::ClassicCampaignState valid_camp{};
    valid_camp.current_stage = 16u;
    valid_camp.retries = 1u;
    valid_camp.campaign_xp[2][0] = 1234u;
    const auto valid_symbols = captain::encode_classic_campaign_original_password(
        valid_camp, p.progression, p.pwd, entropy, 5u, 1u);

    // Pre-existing canary state matching contract.md invalid_checksum_stage16 semantics.
    captain::ClassicOriginalCampaignContinueState canary{};
    canary.campaign.current_stage = 1u;
    canary.campaign.retries = 5u;
    canary.campaign.total_matches_played = 12u;
    canary.campaign.player_levels[1] = 42u;
    canary.campaign.campaign_xp[0][0] = 0xAAu;
    canary.campaign_act = 2u;
    canary.opponent_team = 77u;
    canary.home_formation = 3u;
    canary.mode446 = 66u;
    canary.flags448 = 1u;
    canary.misugi44d = 1u;
    canary.home_players[0] = {9u, 11u};
    canary.reserve_players[0] = {15u, 7u};
    const auto expected_unchanged = canary;

    auto assert_canary_intact = [&] {
        require(canary.campaign.current_stage == expected_unchanged.campaign.current_stage &&
                    canary.campaign.completed == expected_unchanged.campaign.completed &&
                    canary.campaign.total_matches_played ==
                        expected_unchanged.campaign.total_matches_played &&
                    canary.campaign.retries == expected_unchanged.campaign.retries &&
                    canary.campaign.player_levels == expected_unchanged.campaign.player_levels &&
                    canary.campaign.campaign_xp == expected_unchanged.campaign.campaign_xp &&
                    canary.campaign_act == expected_unchanged.campaign_act &&
                    canary.opponent_team == expected_unchanged.opponent_team &&
                    canary.home_formation == expected_unchanged.home_formation &&
                    canary.mode446 == expected_unchanged.mode446 &&
                    canary.flags448 == expected_unchanged.flags448 &&
                    canary.misugi44d == expected_unchanged.misugi44d &&
                    canary.home_players[0].type == expected_unchanged.home_players[0].type &&
                    canary.home_players[0].level == expected_unchanged.home_players[0].level &&
                    canary.reserve_players[0].type == expected_unchanged.reserve_players[0].type &&
                    canary.reserve_players[0].level == expected_unchanged.reserve_players[0].level,
                "Failed continue call mutated pre-existing state");
    };

    auto assert_rejected = [&](auto&& fn, const char* message) {
        bool threw = false;
        try {
            fn();
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        require(threw, message);
    };

    // Corrupt symbol #5 -> checksum mismatch -> atomic no-op returning false.
    auto bad_checksum = valid_symbols;
    bad_checksum[5] = static_cast<std::uint8_t>((bad_checksum[5] + 1u) % 64u);
    require(!captain::apply_classic_original_password(
                canary, bad_checksum, p.pwd, p.progression, p.xp, p.fixtures),
            "Bad checksum password was accepted");
    assert_canary_intact();

    // Mechanical 6-bit stage >= 34 must reject in campaign bridge while keeping state unchanged.
    captain::ClassicOriginalPasswordEncodeInput oob{};
    oob.stage26 = 34u;
    oob.entropy_e1_e2 = entropy;
    const auto oob_symbols = captain::encode_classic_original_password(oob, p.pwd);
    assert_rejected([&] {
        (void)captain::apply_classic_original_password(
            canary, oob_symbols, p.pwd, p.progression, p.xp, p.fixtures);
    }, "Stage >= 34 decoded password was accepted by campaign bridge");
    assert_canary_intact();

    // Slot-10 mapping rejection keeps state unchanged.
    auto bad_xp = p.xp;
    bad_xp.player_mappings[p.xp.campaign_offsets[2] + 34u] = 10u;
    assert_rejected([&] {
        (void)captain::apply_classic_original_password(
            canary, valid_symbols, p.pwd, p.progression, bad_xp, p.fixtures);
    }, "Slot-10 XP mapping was accepted by original continue bridge");
    assert_canary_intact();

    // Completed campaign and continue-state mismatches reject cleanly.
    auto completed = valid_camp;
    completed.completed = true;
    assert_rejected([&] {
        (void)captain::make_classic_original_password_input(completed, p.progression);
    }, "Completed campaign was accepted by original password encoder");
    auto mismatched_act = canary;
    mismatched_act.campaign.current_stage = 5u;
    mismatched_act.campaign.retries = 1u;
    mismatched_act.flags448 = 1u;
    mismatched_act.campaign_act = 2u;
    assert_rejected([&] {
        (void)captain::make_classic_original_password_input(mismatched_act, p.progression);
    }, "Mismatched campaign act was accepted");
    mismatched_act.campaign_act = 0u;
    mismatched_act.flags448 = 0u;
    assert_rejected([&] {
        (void)captain::make_classic_original_password_input(mismatched_act, p.progression);
    }, "Mismatched flags448 parity was accepted");
}

} // namespace

int main() {
    test_regulation_clock_and_fixture_builder();
    test_post_match_progression_retry_and_special_stage_routes();
    test_serialization_round_trip_and_corruption_guards();
    test_original_password_stage_under_16_and_boundaries();
    test_original_password_stage_16_plus_reserves_misugi_and_round_trip();
    test_original_password_checksum_and_validation_are_atomic();
    std::cout << "PASS classic_campaign_tests\n";
    return 0;
}
