#pragma once
#include "captain/experience.hpp"
#include "captain/field_phase.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace captain {
struct ShotContent;
struct ClassicFixtureRosterState {
    FieldPhaseState field;
    std::optional<std::array<FieldPlayerState,10>> reserves{};
    ExperienceState experience;
    std::uint8_t game_mode=0;
    std::vector<std::uint8_t> changed_types{};
};
// A855 home types/formation plus selected away record stores. Neither levels
// nor stamina high bytes are initialized by this operation.
ClassicFixtureRosterState setup_classic_original_fixture_roster(
    const ClassicFixtureRosterState&,const ShotContent& selected_target,
    std::optional<std::uint8_t> actual_highestE4);
// A580/A611 assignment, using the already established NEW campaign. There is
// no observation for graphics alias468, so a consumed mapping10 is rejected.
ClassicFixtureRosterState apply_classic_original_fixture_levels(
    const ClassicFixtureRosterState&,const ShotContent& selected_target);
// DB62 only: reserves31..22 iff new campaign2, then home10..0. CE08 maximum
// precedes a raw32/nonzero44D zero store. Away records are never restored.
ClassicFixtureRosterState restore_classic_original_fixture_stamina(
    const ClassicFixtureRosterState&,const ShotContent& selected_target,
    std::optional<std::uint8_t> observed44d);
}
