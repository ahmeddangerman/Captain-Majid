#pragma once
#include "captain/boundary_restart_content.hpp"
#include "captain/goal_foul_content.hpp"
#include "captain/field_comparison_content.hpp"
#include "captain/initial_area_actions.hpp"
#include "captain/prepared_keeper.hpp"
#include "captain/shot_approach.hpp"
#include "captain/flight_contact.hpp"
#include "captain/field_phase.hpp"
#include "captain/contact_prelude.hpp"
#include "captain/experience.hpp"
#include "captain/control_input.hpp"
#include "captain/control_tick.hpp"
#include "captain/action_menu.hpp"
#include "captain/ai_action_candidate.hpp"
#include "captain/clearance_race.hpp"
#include "captain/kickoff_formation.hpp"
#include "captain/special_move_content.hpp"
#include "captain/capture_clearance.hpp"
#include "captain/classic_progression_content.hpp"
#include "captain/classic_fixture_catalog.hpp"
#include "captain/classic_result_routes.hpp"
#include "captain/classic_fixture_restart_content.hpp"
#include "captain/classic_direct_keeper_content.hpp"
#include <istream>
#include <memory>
#include <optional>

namespace captain {
struct RuntimeKickoffContent { KickoffFormationContent formation{}; std::array<std::uint8_t,5> receivers{}; };
struct DirectKeeperChallengeContent {
    DirectKeeperMoveContent moves{};
    std::array<FieldComparisonSelection,2> shot_comparisons{};
};
struct ShotContent {
    std::shared_ptr<const SpecialMoveContent> special_moves{};
    std::shared_ptr<const AiKeeperContent> ai_keeper_choice{};
    std::optional<AiPassDefenseContent> ai_pass_defense{};
    // Independent context2 (+9) profile rows; pass-defense context0 uses+7.
    std::optional<std::array<std::uint8_t,120>> home_area_defense_profile_rows{};
    std::optional<FieldComparisonSelection> ordinary_pass_defender_comparison{};
    std::optional<FieldComparisonSelection> ordinary_pass_block_comparison{};
    std::optional<FieldComparisonSelection> ordinary_pass_intercept_comparison{};
    std::optional<FieldComparisonSelection> area_shot_keeper_comparison{};
    std::optional<std::array<FieldComparisonSelection,2>> area_shot_field_comparisons{};
    std::optional<std::array<std::uint8_t,11>> first_match_lineup{};
    std::shared_ptr<const RuntimeKickoffContent> kickoff{};
    std::optional<RestartFormationContent> restart_formations{};
    std::optional<std::array<std::uint8_t,22>> goal_kick_formation{};
    std::optional<std::array<std::uint8_t,9>> goal_area_keeper_cells{};
    std::optional<AiAreaChoiceContent> ai_area_choice{};
    std::optional<AiGoalAreaChoiceContent> ai_goal_area_choice{};
    std::optional<AiFieldChoiceContent> ai_field_choice{};
    std::optional<FieldDefenseContent> area_attack6{};
    std::optional<FieldDefenseContent> area_attack5{};
    std::optional<AreaComparisonContent> area_comparison{};
    std::optional<std::array<std::uint8_t,7>> area_prefix_elapsed{};
    std::array<std::uint8_t, 32> source_payload_sha256;
    FieldPlayerProfiles field_players;
    GoalkeeperProfiles goalkeepers;
    FieldDefenseContent attack, defense;
    GoalkeeperMoveContent keeper;
    FieldComparisonContent field_comparison;
    std::optional<FieldEncounterComparisonContent> field_encounter_comparison{};
    std::optional<FieldEncounterFlowContent> field_encounter_flow{};
    // Positive raw-type group+6 pointer emptiness; a pass gate cannot prove it.
    std::optional<std::array<std::uint8_t,118>> field_encounter_one_two_options{};
    std::optional<BoundaryRestartContent> boundary_restart{};
    std::optional<BoundaryFoulRegionsContent> boundary_foul_regions{};
    std::optional<GoalFoulContent> goal_foul{};
    std::optional<BoundaryFoulWallContent> boundary_foul_wall{};
    std::optional<GoalFoulMenuContent> goal_foul_menu{};
    std::uint8_t keeper_range, keeper_offset;
    std::array<std::uint8_t, 4> keeper_thresholds;
    std::array<std::uint8_t, 8> punch_intervals;
    std::optional<ShotApproachContent> approach{};
    std::optional<FlightContactContent> flight{};
    std::optional<CaptureClearanceContent> capture_clearance{};
    std::optional<PassFlightComparisonContent> pass_flight_comparison{};
    std::optional<PassFlightComparisonContent> one_two_flight_comparison{};
    std::optional<DirectKeeperChallengeContent> direct_keeper_challenge{};
    std::optional<ClassicDirectKeeperFlowContent> direct_keeper_flow{};
    std::shared_ptr<const ClearanceRaceContent> pass_race{};
    std::optional<FieldPhaseContent> movement{};
    std::optional<ContactPreludeContent> contact{};
    std::optional<ExperienceContent> experience{};
    std::optional<ControlMovementContent> control_movement{};
    std::optional<WorldStepContent> world_step{};
    std::optional<ActionMenuContent> action_menu{};
    std::optional<AreaDefenseMenuContent> area_defense_menu{};
    std::optional<std::array<std::uint8_t,2>> stunned_keeper_thresholds{};
    std::shared_ptr<const ClassicProgressionContent> classic_progression{};
    std::shared_ptr<const ClassicFixtureCatalog> classic_fixtures{};
    std::shared_ptr<const ClassicOriginalResultRoutes> classic_result_routes{};
    std::shared_ptr<const ClassicFixtureRestartRows> classic_fixture_restarts{};
    // Immutable provider selection, independent of live possession/period.
    std::optional<std::uint8_t> selected_classic_stage{};
    std::optional<InitialAreaActionContent> initial_area_actions{};
    // Script12's82BA callback owns this opaque7x5 scan table. Interior255
    // sentinels make some rows nonmonotone; consume only a bounded row scan.
    std::optional<std::array<std::array<std::uint8_t,5>,7>> direct_keeper_shot_script{};
};

// Development CMJSHOT1..9/A..Z/a..x content formats. Reject truncated/oversized sections,
// unsupported versions and trailing data; simulation receives ordinary values.
ShotContent load_shot_content(std::istream& input);
}
