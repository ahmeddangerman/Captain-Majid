#include "captain/classic_roster_setup.hpp"

#include <algorithm>
#include <stdexcept>

namespace captain {
namespace {

void validate_player_spec(std::uint8_t slot_id, const ClassicPlayerSpec& spec) {
    if (slot_id > 21u) {
        throw std::invalid_argument("Classic roster slot must be in 0..21");
    }
    if (spec.level > 127u) {
        throw std::invalid_argument("Classic player level exceeds 7-bit range (0..127)");
    }
    if (slot_id < 11u) {
        if (spec.type == 0u || spec.type >= 35u || spec.alternate_override.has_value()) {
            throw std::invalid_argument("Home roster slots (0..10) require ordinary named types 1..34");
        }
    } else if (spec.alternate_override.has_value()) {
        if (spec.type < 35u || *spec.alternate_override < 35u) {
            throw std::invalid_argument("Alternate profile override requires an away star type >= 35");
        }
    }
}

} // namespace

std::uint16_t calculate_classic_initial_stamina(
    std::uint8_t slot_id,
    const ClassicPlayerSpec& spec,
    const FieldPlayerProfiles& field_profiles,
    const GoalkeeperProfiles& keeper_profiles,
    const WorldStepContent& world_step) {
    validate_player_spec(slot_id, spec);

    const std::uint8_t flags = spec.alternate_override.has_value() ? 0x80u : 0u;
    const std::uint8_t alt_byte = spec.alternate_override.value_or(0u);
    const FieldPlayerRecord record{slot_id, spec.type, flags, alt_byte, spec.level};

    const bool is_keeper = (slot_id == 0u || slot_id == 11u);
    const auto& mappings = is_keeper
        ? static_cast<const PlayerProfileMappings&>(keeper_profiles)
        : static_cast<const PlayerProfileMappings&>(field_profiles);
    const auto ref = resolve_player_profile_reference(record, mappings);

    std::uint8_t base_stamina_skill = 0;
    if (is_keeper) {
        if (ref.profile_id >= keeper_profiles.skills.size()) {
            throw std::invalid_argument("Missing goalkeeper stamina skill row");
        }
        base_stamina_skill = keeper_profiles.skills[ref.profile_id][0];
    } else {
        if (ref.profile_id >= field_profiles.skills.size()) {
            throw std::invalid_argument("Missing field-player stamina skill row");
        }
        base_stamina_skill = field_profiles.skills[ref.profile_id][0];
    }

    const auto curve_index = static_cast<std::uint8_t>(unsigned(base_stamina_skill) + spec.level);
    return world_step.stamina_curve[std::min<unsigned>(curve_index, 95u)];
}

FieldPhaseState initialize_classic_match_roster(
    const FieldPhaseState& base_field,
    const ClassicMatchFixtureSpec& fixture,
    const FieldPlayerProfiles& field_profiles,
    const GoalkeeperProfiles& keeper_profiles,
    const WorldStepContent& world_step) {
    if (fixture.initial_kickoff_side != 0u && fixture.initial_kickoff_side != 11u) {
        throw std::invalid_argument("Initial kickoff side must be 0 (home) or 11 (away)");
    }
    if (fixture.home_shape.formation >= 4u || fixture.home_shape.defense_tactic >= 3u ||
        fixture.away_shape.formation >= 4u || fixture.away_shape.defense_tactic >= 3u) {
        throw std::invalid_argument("Classic team formation must be 0..3 and defense tactic 0..2");
    }

    FieldPhaseState field = base_field;
    field.teams[0] = fixture.home_shape;
    field.teams[1] = fixture.away_shape;
    field.side = fixture.initial_kickoff_side;
    field.ball_owner = fixture.initial_kickoff_side;
    field.ball_x = 0;
    field.ball_y = 0;
    field.ball_cell = 0;
    field.elapsed = 0;
    field.selected_defenders = 0;
    field.movement_region = 0;

    for (std::uint8_t id = 0; id < 11u; ++id) {
        const auto& spec = fixture.home_lineup[id];
        const auto stamina = calculate_classic_initial_stamina(
            id, spec, field_profiles, keeper_profiles, world_step);
        field.roster[id] = {spec.type, spec.level, stamina};
    }
    for (std::uint8_t offset = 0; offset < 11u; ++offset) {
        const std::uint8_t id = static_cast<std::uint8_t>(11u + offset);
        const auto& spec = fixture.away_lineup[offset];
        const auto stamina = calculate_classic_initial_stamina(
            id, spec, field_profiles, keeper_profiles, world_step);
        field.roster[id] = {spec.type, spec.level, stamina};
    }

    for (auto& motion : field.motion) {
        motion = FieldMotionState{};
    }
    for (auto& keeper : field.keepers) {
        keeper = KeeperRecoveryState{};
    }
    return field;
}

PhaseSessionState create_classic_match_session(
    const ClassicMatchFixtureSpec& fixture,
    const FieldPlayerProfiles& field_profiles,
    const GoalkeeperProfiles& keeper_profiles,
    const WorldStepContent& world_step) {
    if (fixture.half_clock == 0u) {
        throw std::invalid_argument("Match half clock must be positive");
    }

    ExperienceState xp{};
    xp.campaign = fixture.campaign;
    xp.opponent_stage = fixture.opponent_stage;
    if (fixture.prior_experience_totals.has_value()) {
        xp.totals = *fixture.prior_experience_totals;
    }
    validate_experience_state(xp);
    // Original match display initialization sets $0469 = 1 in the high byte of slot 10 when unmapped.
    if (xp.totals[10] < 256u) {
        xp.totals[10] |= 256u;
    }

    PhaseSessionState session{};
    session.current.field = initialize_classic_match_roster(
        session.current.field, fixture, field_profiles, keeper_profiles, world_step);
    session.current.clock.remaining = fixture.half_clock;
    session.phase = FieldSessionPhase::goal_kickoff_pending;
    session.experience = xp;
    session.recovery = RecoveryContext{};
    session.control = ControlContext{};
    session.scheduling = SchedulingContext{};
    session.action = ActionContext{};
    // Opening match kickoff uses period $0027 = 0 and kickoff selector
    // $0629 = 0. The supplied side is independent of the stage/campaign.
    session.score = MatchScoreContext{0u, 0u, 0u};
    validate_phase_session(session);
    return session;
}

} // namespace captain
