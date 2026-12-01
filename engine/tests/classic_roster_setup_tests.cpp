#include "captain/classic_roster_setup.hpp"
#include "captain/kickoff_session.hpp"
#include "captain/phase_session_io.hpp"

#include <iostream>
#include <stdexcept>
#include <sstream>
#include <string>

namespace {

void check(bool condition, const char* expression, int line) {
    if (!condition) throw std::runtime_error(std::string("Classic roster check failed at line ") +
        std::to_string(line) + ": " + expression);
}
#define REQUIRE(condition) check((condition), #condition, __LINE__)

template <typename Fn>
void expect_invalid(Fn&& fn) {
    bool threw = false;
    try {
        fn();
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    REQUIRE(threw);
}

struct SampleProfiles {
    captain::FieldPlayerProfiles field{};
    captain::GoalkeeperProfiles keeper{};
    captain::WorldStepContent world{};

    SampleProfiles() {
        field.ordinary.fill(0u);
        keeper.ordinary.fill(0u);
        for (std::uint8_t i = 0; i < 11u; ++i) {
            field.generic_slot_offsets[i] = i;
            keeper.generic_slot_offsets[i] = i;
        }
        // Generic team slots 11..21 resolve to ordinary type 0 (profile 0) except slot 20 -> rival star 35.
        field.team_types.assign(11u, 0u);
        field.team_types[9] = 35u;
        keeper.team_types.assign(11u, 0u);

        // Ordinary named types: type 1 (Tsubasa) -> profile 1, type 33 (home GK) -> keeper profile 1.
        field.ordinary[1] = 1u;
        field.ordinary[10] = 2u;
        keeper.ordinary[33] = 1u;

        // Rival/alternate types >= 35: 35 -> profile 3, 36 -> profile 4 (override).
        field.alternate = {3u, 4u};
        keeper.alternate = {2u};

        field.skills.resize(5u);
        field.skills[0][0] = 10u; // generic base stamina skill
        field.skills[1][0] = 24u; // Tsubasa base stamina skill
        field.skills[2][0] = 18u; // home regular base stamina skill
        field.skills[3][0] = 30u; // rival star base stamina skill
        field.skills[4][0] = 85u; // high-stamina alternate override (tests curve clamping at 95)

        keeper.skills.resize(3u);
        keeper.skills[0][0] = 12u; // generic away GK
        keeper.skills[1][0] = 20u; // home GK
        keeper.skills[2][0] = 28u; // rival star GK

        for (std::size_t idx = 0; idx < world.stamina_curve.size(); ++idx) {
            world.stamina_curve[idx] = static_cast<std::uint16_t>(200u + idx * 10u);
        }
    }
};

void test_initial_stamina_levels_and_profiles() {
    const SampleProfiles p{};

    // Home GK (slot 0, type 33 -> keeper profile 1 -> base 20) at level 15 -> curve[35] = 550.
    const auto home_gk = captain::calculate_classic_initial_stamina(
        0u, {33u, 15u, std::nullopt}, p.field, p.keeper, p.world);
    REQUIRE(home_gk == 550u);

    // Tsubasa (slot 9, type 1 -> field profile 1 -> base 24) at level 32 -> curve[56] = 760.
    const auto tsubasa = captain::calculate_classic_initial_stamina(
        9u, {1u, 32u, std::nullopt}, p.field, p.keeper, p.world);
    REQUIRE(tsubasa == 760u);

    // Generic away midfielder (slot 15, type 0 -> generic offset 4 -> type 0 -> profile 0 -> base 10) at level 8 -> curve[18] = 380.
    const auto generic_away = captain::calculate_classic_initial_stamina(
        15u, {0u, 8u, std::nullopt}, p.field, p.keeper, p.world);
    REQUIRE(generic_away == 380u);

    // Generic away forward (slot 20, type 0 -> generic offset 9 -> star type 35 -> profile 3 -> base 30) at level 12 -> curve[42] = 620.
    const auto generic_star = captain::calculate_classic_initial_stamina(
        20u, {0u, 12u, std::nullopt}, p.field, p.keeper, p.world);
    REQUIRE(generic_star == 620u);

    // Rival star with explicit bit-7 alternate override (type 35 overridden to 36 -> profile 4 -> base 85)
    // at level 25 -> 85 + 25 = 110 -> clamped to curve[95] = 1150.
    const auto overridden_star = captain::calculate_classic_initial_stamina(
        21u, {35u, 25u, std::uint8_t{36u}}, p.field, p.keeper, p.world);
    REQUIRE(overridden_star == 1150u);

    // Reject invalid slots, levels > 127, generic/star types on home team, or invalid overrides.
    expect_invalid([&] {
        captain::calculate_classic_initial_stamina(22u, {1u, 0u, std::nullopt}, p.field, p.keeper, p.world);
    });
    expect_invalid([&] {
        captain::calculate_classic_initial_stamina(1u, {1u, 128u, std::nullopt}, p.field, p.keeper, p.world);
    });
    expect_invalid([&] {
        captain::calculate_classic_initial_stamina(2u, {0u, 5u, std::nullopt}, p.field, p.keeper, p.world);
    });
    expect_invalid([&] {
        captain::calculate_classic_initial_stamina(2u, {35u, 5u, std::nullopt}, p.field, p.keeper, p.world);
    });
    expect_invalid([&] {
        captain::calculate_classic_initial_stamina(14u, {10u, 5u, std::uint8_t{35u}}, p.field, p.keeper, p.world);
    });
}

void test_create_classic_match_session_and_kickoff_handoff() {
    const SampleProfiles p{};
    captain::ClassicMatchFixtureSpec fixture{};
    fixture.home_lineup[0] = {33u, 12u, std::nullopt};
    for (std::size_t i = 1; i < 11u; ++i) {
        fixture.home_lineup[i] = {static_cast<std::uint8_t>(i == 9u ? 1u : 10u), 12u, std::nullopt};
    }
    fixture.away_lineup[0] = {35u, 14u, std::nullopt}; // Star away GK
    for (std::size_t i = 1; i < 10u; ++i) {
        fixture.away_lineup[i] = {0u, 14u, std::nullopt};
    }
    fixture.away_lineup[10] = {35u, 18u, std::uint8_t{36u}}; // Rival ace striker with override

    fixture.home_shape = {1u, 2u};
    fixture.away_shape = {2u, 1u};
    fixture.campaign = 1u;
    fixture.opponent_stage = 9u;
    fixture.half_clock = 180u;
    fixture.initial_kickoff_side = 11u;
    fixture.prior_experience_totals = std::array<std::uint16_t, 11>{40u, 12u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 88u, 5u};

    const auto session = captain::create_classic_match_session(fixture, p.field, p.keeper, p.world);
    REQUIRE(session.phase == captain::FieldSessionPhase::goal_kickoff_pending);
    REQUIRE(session.current.clock.remaining == 180u);
    REQUIRE(session.current.field.side == 11u);
    REQUIRE(session.current.field.ball_owner == 11u);
    REQUIRE(session.score.has_value());
    REQUIRE(session.score->left_goals == 0u && session.score->right_goals == 0u && session.score->kickoff == 0u);
    REQUIRE(session.experience.has_value());
    REQUIRE(session.experience->campaign == 1u);
    REQUIRE(session.experience->opponent_stage == 9u);
    REQUIRE(session.experience->totals[0] == 40u);
    // Low byte preserved while $0469 display initialization flag (256u) is set.
    REQUIRE(session.experience->totals[10] == (256u | 5u));
    REQUIRE(session.current.field.roster[9].level == 12u);
    REQUIRE(session.current.field.roster[9].stamina == 560u);
    REQUIRE(session.current.field.roster[21].stamina == 1150u);
    // Every accepted fixture must be usable by the session operations/readers.
    captain::validate_phase_session(session);

    // Verify full validate_phase_session + prepare_session_kickoff_formation on opening fixture (campaign 0, stage 0, side 0).
    auto opening_fixture = fixture;
    opening_fixture.campaign = 0u;
    opening_fixture.opponent_stage = 0u;
    opening_fixture.initial_kickoff_side = 0u;
    const auto opening = captain::create_classic_match_session(opening_fixture, p.field, p.keeper, p.world);
    captain::validate_phase_session(opening);

    captain::KickoffFormationContent formation{};
    formation.on_ball.fill(125u);
    formation.off_ball.fill(125u);
    const auto placed = captain::prepare_session_kickoff_formation(opening, 11u, formation, true);
    REQUIRE(placed.phase == captain::FieldSessionPhase::kickoff_formation_placed);
    REQUIRE(placed.current.field.side == 11u);
    REQUIRE(placed.current.field.ball_owner == 19u);

    // Reject invalid clock, kickoff side, team formation, or campaign/stage.
    auto bad_clock = fixture;
    bad_clock.half_clock = 0u;
    expect_invalid([&] { captain::create_classic_match_session(bad_clock, p.field, p.keeper, p.world); });

    auto bad_side = fixture;
    bad_side.initial_kickoff_side = 1u;
    expect_invalid([&] { captain::create_classic_match_session(bad_side, p.field, p.keeper, p.world); });

    auto bad_shape = fixture;
    bad_shape.home_shape.formation = 4u;
    expect_invalid([&] { captain::create_classic_match_session(bad_shape, p.field, p.keeper, p.world); });

    auto bad_campaign = fixture;
    bad_campaign.campaign = 3u;
    expect_invalid([&] { captain::create_classic_match_session(bad_campaign, p.field, p.keeper, p.world); });
}

void test_all_campaign_openings_are_valid_and_roundtrip() {
    const SampleProfiles p{};
    captain::ClassicMatchFixtureSpec fixture{};
    fixture.home_lineup.fill({1u, 47u, std::nullopt});
    fixture.home_lineup[0].type = 33u;
    fixture.away_lineup.fill({0u, 63u, std::nullopt});
    captain::KickoffFormationContent formation{};
    formation.on_ball.fill(125u);
    formation.off_ball.fill(125u);
    for (unsigned campaign = 0; campaign < 3; ++campaign) {
        for (unsigned stage = 0; stage < 34; ++stage) {
            const unsigned team = stage + 3;
            fixture.campaign = static_cast<std::uint8_t>(campaign);
            fixture.opponent_stage = static_cast<std::uint8_t>(stage);
            fixture.half_clock = team == 14 || team == 18 || team >= 26 ? 210u : 180u;
            for (const unsigned side : {0u, 11u}) {
                fixture.initial_kickoff_side = static_cast<std::uint8_t>(side);
                const auto session = captain::create_classic_match_session(fixture, p.field, p.keeper, p.world);
                captain::validate_phase_session(session);
                std::stringstream saved(std::ios::in | std::ios::out | std::ios::binary);
                captain::write_phase_session(saved, session);
                const auto restored = captain::load_phase_session(saved);
                std::ostringstream encoded(std::ios::binary);
                captain::write_phase_session(encoded, restored);
                REQUIRE(saved.str() == encoded.str());
                const auto placed = captain::prepare_session_kickoff_formation(restored, static_cast<std::uint8_t>(side), formation, true);
                const auto receiver = captain::prepare_session_kickoff_receiver(placed, 4u, {5u, 6u, 7u, 9u, 10u});
                const auto ball = captain::prepare_session_kickoff_ball(receiver);
                REQUIRE(ball.current.field.side == side);
                REQUIRE(ball.current.field.ball_owner == side + 8u);
            }
        }
    }
    // Explicit fixture clocks are supported; validation must not infer a stage whitelist.
    fixture.half_clock = 1u;
    const auto short_fixture = captain::create_classic_match_session(fixture, p.field, p.keeper, p.world);
    captain::validate_phase_session(short_fixture);
    for (unsigned mutation = 0; mutation < 5; ++mutation) {
        auto bad = short_fixture;
        if (mutation == 0) bad.current.clock.remaining = 0;
        if (mutation == 1) bad.current.field.ball_owner = 12;
        if (mutation == 2) bad.current.field.motion[0].status = 1;
        if (mutation == 3) bad.current.field.keepers[0].stun = 1;
        if (mutation == 4) bad.current.clock.ball_mode = 1;
        expect_invalid([&] { captain::validate_phase_session(bad); });
    }
}

} // namespace

int main() {
    try {
        test_initial_stamina_levels_and_profiles();
        test_create_classic_match_session_and_kickoff_handoff();
        test_all_campaign_openings_are_valid_and_roundtrip();
        std::cout << "PASS classic_roster_setup_tests\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
