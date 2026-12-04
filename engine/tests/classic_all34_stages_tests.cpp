#include "captain/ai_action_candidate.hpp"
#include "captain/classic_fixture_catalog.hpp"
#include "captain/classic_fixture_content.hpp"
#include "captain/classic_fixture_roster.hpp"
#include "captain/classic_result.hpp"
#include "captain/classic_special_moves.hpp"
#include "captain/control_tick.hpp"
#include "captain/keeper_state.hpp"
#include "captain/shot_content.hpp"

#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace captain;

void require(bool cond, const char* msg) {
    if (!cond) throw std::runtime_error(msg);
}

void test_synthetic_all34_bounds() {
    // 1. Opponent keeper AI accepts teams 3..36 and rejects <3 and >36.
    PlayerProfileMappings profiles{};
    profiles.generic_slot_offsets[0] = 0;
    profiles.team_types = {199};
    AiKeeperContent keeper{};
    keeper.profile_rows[199 - 35] = {0, 0, 0};
    keeper.rows[0].fill(0x11);
    keeper.special_options.fill({0, 0});

    for (std::uint8_t team = 3; team <= 36; ++team) {
        keeper.team_id = team;
        const auto choice = choose_opponent_keeper_action({11, 0, 0, 0, 1}, profiles, 0, 0, keeper);
        require(choice.action == 1 && choice.subtype == 0, "Keeper AI failed for valid campaign team 3..36");
    }
    for (std::uint8_t bad_team : {std::uint8_t{0}, std::uint8_t{2}, std::uint8_t{37}, std::uint8_t{255}}) {
        keeper.team_id = bad_team;
        bool threw = false;
        try {
            (void)choose_opponent_keeper_action({11, 0, 0, 0, 1}, profiles, 0, 0, keeper);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        require(threw, "Keeper AI accepted out-of-range team ID");
    }

    // 2. Generic types 121..199 work when extended AI profile tables are loaded.
    PlayerProfileMappings field_profiles{};
    field_profiles.generic_slot_offsets.fill(0);
    field_profiles.team_types = {199};
    AiGoalAreaChoiceContent goal_ai{};
    goal_ai.profile_rows.resize(204, 0);
    goal_ai.rows.resize(2);
    goal_ai.rows[1].fill(0x22);
    goal_ai.profile_rows[199] = 1;
    AiAreaChoiceContent area_ai{};
    area_ai.cells.fill({255, 0});
    area_ai.cells[0] = {5, 0}; // cell for (x=52, y=124) -> ((52-48)/8)*12 + (124-80)/8 = 5
    const auto gchoice = choose_generic_goal_area_candidate(12, 0, 0, 52, 124, 0, field_profiles, goal_ai, area_ai);
    require(gchoice.row == 1 && gchoice.candidate == 2, "Extended generic goal-area AI failed for type 199");

    AiPassDefenseContent pass_def{};
    pass_def.profile_rows.resize(203, 0);
    pass_def.profile_rows[199 - 1] = 1;
    pass_def.rows.resize(2);
    pass_def.rows[1][16] = 0x11;
    pass_def.tackle_options.resize(118);
    pass_def.block_options.resize(118);
    std::array<std::uint8_t, 10> home_types{};
    const auto pchoice = choose_generic_ai_pass_defense(12, 0, 0, 108, 124, 0, 0, home_types, field_profiles, pass_def);
    require(pchoice == 2, "Extended generic pass-defense AI failed for type 199");

    // 3. Team-5 story keeper override triggers only on team 5 with home possession, nonzero story/subtype.
    const auto team5_override = apply_keeper_story_override({0, 0, 5, 2, 1, 128});
    require(team5_override.result_code == 3 && team5_override.overridden, "Team-5 story override did not trigger");
    const auto team6_normal = apply_keeper_story_override({0, 0, 6, 2, 1, 128});
    require(team6_normal.result_code == 0 && !team6_normal.overridden, "Non-team-5 triggered team-5 story override");
    const auto team36_normal = apply_keeper_story_override({0, 0, 36, 2, 1, 128});
    require(team36_normal.result_code == 0 && !team36_normal.overridden, "Stage 33 triggered team-5 story override");
}

int verify_real_pack_all34(const std::string& pack_path) {
    std::ifstream in(pack_path, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot open content pack: " + pack_path);
    const auto base = load_shot_content(in);
    require(static_cast<bool>(base.classic_fixtures), "Pack must contain classic fixture catalog");
    for (std::size_t s = 0; s < 34; ++s) {
        require(base.classic_fixtures->team_records[s].has_value(),
                "Pack must contain all 34 campaign fixture records");
    }
    require(base.ai_pass_defense && base.ai_pass_defense->profile_rows.size() == 203,
            "Pack must be CMJSHOT| with 203 pass-defense AI profile rows");
    require(base.ai_goal_area_choice && base.ai_goal_area_choice->profile_rows.size() == 204,
            "Pack must be CMJSHOT| with 204 goal-area AI profile rows");
    require(base.home_area_defense_profile_rows && base.home_area_defense_profile_rows->size() == 203,
            "Pack must be CMJSHOT| with 203 home-area defense AI profile rows");
    require(static_cast<bool>(base.special_moves) && base.world_step.has_value() && base.experience.has_value(),
            "Pack missing special_moves, world_step, or experience tables");

    // Walk campaign stages 0..33 sequentially, maintaining home roster & reserves across campaign transitions 0->1->2.
    ClassicFixtureRosterState roster{};
    roster.reserves = std::array<FieldPlayerState, 10>{};
    roster.experience.totals.fill(0);
    roster.experience.totals[10] = 256;
    std::uint8_t highest_e4 = 0;

    for (std::uint8_t stage = 0; stage < 34; ++stage) {
        const auto selected = select_classic_fixture_content(base, stage);
        const auto team_id = static_cast<std::uint8_t>(stage + 3u);
        require(selected.selected_classic_stage == stage, "selected_classic_stage mismatch");
        require(selected.ai_keeper_choice->team_id == team_id, "ai_keeper_choice->team_id mismatch");

        roster.experience.opponent_stage = stage;
        if (stage == 0) {
            // Seed initial stage-0 Sao Paulo lineup from classic_fixtures home_seeds[0..10] + formation[11]
            for (unsigned i = 0; i < 11; ++i) roster.field.roster[i].type = base.classic_fixtures->home_seeds[i];
            roster.field.teams[0].formation = base.classic_fixtures->home_seeds[11];
        }
        roster = setup_classic_original_fixture_roster(roster, selected, highest_e4);
        roster = apply_classic_original_fixture_levels(roster, selected);
        roster = restore_classic_original_fixture_stamina(roster, selected, std::uint8_t{0});
        highest_e4 = stage;

        // Verify Misugi (type 32) stamina zeroing when $044D != 0 if present in active/reserve roster
        const auto misugi_zeroed = restore_classic_original_fixture_stamina(roster, selected, std::uint8_t{1});
        for (unsigned i = 0; i < 11; ++i) {
            if (misugi_zeroed.field.roster[i].type == 32) {
                require(misugi_zeroed.field.roster[i].stamina == 0, "Misugi $044D!=0 did not zero stamina");
            }
        }

        // Emit STAGE line: stage team campaign game_mode home_form away_form away_def corner_flags corner_act corner_rec
        std::cout << "STAGE " << unsigned(stage) << ' ' << unsigned(team_id) << ' '
                  << unsigned(roster.experience.campaign) << ' ' << unsigned(roster.game_mode) << ' '
                  << unsigned(roster.field.teams[0].formation) << ' '
                  << unsigned(roster.field.teams[1].formation) << ' '
                  << unsigned(roster.field.teams[1].defense_tactic) << ' '
                  << unsigned(selected.boundary_restart->corner_team_flags) << ' '
                  << unsigned(selected.boundary_restart->corner_action_row) << ' '
                  << unsigned(selected.boundary_restart->corner_recipient_row);
        for (unsigned id = 0; id < 22; ++id) {
            std::cout << ' ' << unsigned(roster.field.roster[id].type) << ':'
                      << unsigned(roster.field.roster[id].level) << ':'
                      << roster.field.roster[id].stamina;
        }
        std::cout << '\n';

        // Emit GK_AI line for routes 0, 1, 3, 4 x RNG 0..7
        const auto& gk = roster.field.roster[11];
        const FieldPlayerRecord gk_rec{11, gk.type, 0, 0, gk.level};
        std::cout << "GK_AI " << unsigned(stage);
        for (std::uint8_t route : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{3}, std::uint8_t{4}}) {
            for (std::uint8_t rng = 0; rng < 8; ++rng) {
                try {
                    const auto c = choose_opponent_keeper_action(gk_rec, selected.goalkeepers, route, rng, *selected.ai_keeper_choice);
                    std::cout << ' ' << unsigned(c.action) << ':' << unsigned(c.subtype);
                } catch (const std::invalid_argument&) {
                    std::cout << " U";
                }
            }
        }
        std::cout << '\n';

        // Emit GEN_AI line verifying all 10 away outfield slots resolve through field, goal_area, pass_defense, home_area_defense
        std::cout << "GEN_AI " << unsigned(stage);
        for (std::uint8_t id = 12; id <= 21; ++id) {
            const auto raw = roster.field.roster[id].type;
            const auto eff = raw ? raw : selected.field_players.team_types[selected.field_players.generic_slot_offsets[id - 11]];
            const auto f_row = selected.ai_field_choice->profile_rows[eff];
            const auto g_row = selected.ai_goal_area_choice->profile_rows[eff];
            const auto p_row = selected.ai_pass_defense->profile_rows[eff - 1];
            const auto h_row = (*selected.home_area_defense_profile_rows)[eff - 1];
            require(f_row < selected.ai_field_choice->rows.size(), "Field AI row OOB");
            require(g_row < selected.ai_goal_area_choice->rows.size(), "Goal area AI row OOB");
            require(p_row < selected.ai_pass_defense->rows.size(), "Pass defense AI row OOB");
            require(h_row < selected.ai_pass_defense->rows.size(), "Home area defense AI row OOB");
            // Also call choose_generic_goal_area_candidate directly for generic slots!
            if (raw == 0) {
                const auto gc = choose_generic_goal_area_candidate(id, 0, 0, 52, 124, 0, selected.field_players,
                                                                   *selected.ai_goal_area_choice, *selected.ai_area_choice);
                require(gc.row == g_row, "choose_generic_goal_area_candidate row mismatch");
            }
            std::cout << ' ' << unsigned(eff) << ':' << unsigned(f_row) << ':' << unsigned(g_row)
                      << ':' << unsigned(p_row) << ':' << unsigned(h_row);
        }
        std::cout << '\n';

        // Emit SPECIALS line: special shot count for every named player (home 0..10 + away 11..21)
        std::array<std::uint8_t, 11> home_team_types{};
        for (unsigned i = 0; i < 11; ++i) home_team_types[i] = roster.field.roster[i].type;
        std::cout << "SPECIALS " << unsigned(stage);
        for (unsigned id = 0; id < 22; ++id) {
            const auto raw = roster.field.roster[id].type;
            if (raw == 0) {
                std::cout << " 0";
                continue;
            }
            const auto& group = selected.special_moves->types[raw];
            std::cout << ' ' << group.slots[0].size();
        }
        std::cout << '\n';

        // Verify corner AI selection + restart formation placement (including formations 8..9 when TEAM+6 bit 0 is set
        // and Stage 19 action row 0 with nibbles 3/4) across every stage.
        std::array<KickoffPosition, 22> dummy_positions{};
        for (std::uint8_t base_form : {std::uint8_t{6}, std::uint8_t{7}}) {
            for (std::uint8_t rng = 0; rng < 8; ++rng) {
                const auto cc = choose_boundary_corner(base_form, rng, *selected.boundary_restart);
                const auto expected_form = static_cast<std::uint8_t>(base_form + 2u * (selected.boundary_restart->corner_team_flags & 1u));
                require(cc.formation == expected_form, "Corner formation bit-0 shift mismatch");
                (void)place_restart_formation(dummy_positions, 11, cc.taker, cc.formation, *selected.restart_formations);
            }
        }

        // Verify halftime stamina recovery on home roster (drain by 200 then restore_period_stamina)
        auto half_field = roster.field;
        for (unsigned i = 0; i < 11; ++i) {
            half_field.roster[i].stamina = half_field.roster[i].stamina > 200
                ? static_cast<std::uint16_t>(half_field.roster[i].stamina - 200)
                : std::uint16_t{0};
        }
        const auto restored = restore_period_stamina(half_field, std::uint8_t{1}, selected.field_players,
                                                     selected.goalkeepers, *selected.world_step);
        for (unsigned i = 0; i < 11; ++i) {
            require(restored.roster[i].stamina >= half_field.roster[i].stamina,
                    "Halftime stamina recovery decreased stamina");
        }
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) try {
    if (argc == 3 && std::string(argv[1]) == "--verify-pack") {
        return verify_real_pack_all34(argv[2]);
    }
    test_synthetic_all34_bounds();
    std::cout << "PASS classic_all34_stages synthetic checks\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "FAIL classic_all34_stages: " << e.what() << '\n';
    return 1;
}
