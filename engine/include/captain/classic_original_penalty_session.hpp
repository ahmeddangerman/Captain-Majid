#pragma once
#include "captain/classic_original_penalty_context.hpp"
#include "captain/classic_penalty_order.hpp"
#include "captain/classic_penalty_round.hpp"
#include "captain/action_menu.hpp"
#include "captain/field_encounter_session.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace captain {
struct ClassicOriginalPenaltyEntry {
    // Absence MUST NOT imply observed zero.95E1 does not clear610/611.
    std::optional<std::array<std::uint8_t,2>> actual_goals610{};
    std::optional<std::uint8_t> count430{},cursor624{},first_side619{},retained_distance62b{};
    std::array<std::uint8_t,10> order431{};
    std::uint16_t order_known_mask=0;
};
enum class ClassicOriginalPenaltyEvent : std::uint8_t {tick,buttons,presentation_complete};
struct ClassicOriginalPenaltyObservation {
    std::optional<std::uint8_t> opening_e2{};
    std::optional<std::array<std::uint8_t,2>> selector_random{};
    std::optional<std::array<std::uint8_t,2>> attack_random{};
    std::optional<std::array<std::uint8_t,2>> comparison_random{};
    std::optional<FieldEncounterPresentation> presentation{};
};
struct ClassicOriginalPenaltyInput {
    ClassicOriginalPenaltyEvent event=ClassicOriginalPenaltyEvent::tick;
    std::uint8_t held=0,pressed=0;
    ClassicOriginalPenaltyObservation observed{};
};
// Per-call non-owning provider view. A null pointer is absence and is checked
// only by the operation that consumes that particular provider.
struct ClassicOriginalPenaltyContent {
    const FieldPlayerProfiles* field=nullptr;
    const GoalkeeperProfiles* keepers=nullptr;
    const std::array<std::uint8_t,192>* curve=nullptr;
    const GoalFoulContent* goal=nullptr;
    const ActionMenuContent* menus=nullptr;
    const GoalFoulMenuContent* away_menu=nullptr;
};
struct ClassicOriginalPenaltyAdvance {
    PhaseSessionState state;
    std::vector<ControlPresentationRequest> presentation{};
    // Actual95E4 writes keeper+7, a previous position alias. The runtime
    // retires its old tracked-Y metadata; this does not invent a new position.
    bool keeper_position_alias_written=false;
    bool complete=false;
};
bool is_classic_original_penalty_state(const PhaseSessionState&) noexcept;
void validate_classic_original_penalty_state(const PhaseSessionState&);
PhaseSessionState begin_classic_original_penalty_session(
    const PhaseSessionState&,const ClassicOriginalPenaltyEntry&);
ClassicOriginalPenaltyAdvance advance_classic_original_penalty_session(
    const PhaseSessionState&,const ClassicOriginalPenaltyInput&,
    const ClassicOriginalPenaltyContent&);
bool classic_original_penalty_needs_acknowledgement(const PhaseSessionState&) noexcept;
bool classic_original_penalty_needs_buttons(const PhaseSessionState&) noexcept;
}
