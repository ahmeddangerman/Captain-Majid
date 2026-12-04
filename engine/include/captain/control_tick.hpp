#pragma once
#include "captain/control_input.hpp"
#include "captain/prepared_keeper.hpp"
#include "captain/reference_random.hpp"
#include <istream>

namespace captain {
// Original E27D tests the opposing keeper and byte-oriented goal-box geometry.
// Kickoff/history metadata does not participate in this numeric branch.
bool control_keeper_challenge_available(const FieldPhaseState&) noexcept;
struct WorldStepContent {
    std::array<std::uint16_t, 256> chase_speeds;
    std::array<std::uint16_t, 96> stamina_curve;
};
// Reconstruct the traced first-match home lineup and initial stamina; other field data is retained.
FieldPhaseState initialize_first_match_roster(const FieldPhaseState& input,const std::array<std::uint8_t,11>& lineup,
    const FieldPlayerProfiles& field,const GoalkeeperProfiles& keepers,const WorldStepContent& content);
// Original interval recovery operates on home IDs0..10; periods other than1/2 are unchanged.
FieldPhaseState restore_period_stamina(const FieldPhaseState& input,std::uint8_t period,
    const FieldPlayerProfiles& field,const GoalkeeperProfiles& keepers,const WorldStepContent& content);
struct ControlTickResult {
    PhaseSessionState state;
    std::optional<MatchClockResult> clock{};
    std::vector<ControlPresentationRequest> presentation{};
};
ControlTickResult advance_control_tick(const PhaseSessionState& input,
    const FieldPlayerProfiles& field, const GoalkeeperProfiles& keepers, const WorldStepContent& content);
ControlTickResult advance_area_pass_control_tick(const PhaseSessionState& input,
    const FieldPlayerProfiles& field, const GoalkeeperProfiles& keepers, const WorldStepContent& content);
ControlTickResult advance_area_action4_control_tick(const PhaseSessionState& input,
    const FieldPlayerProfiles& field, const GoalkeeperProfiles& keepers, const WorldStepContent& content);
ControlTickResult resume_area_action4_added_time(const PhaseSessionState& input,
    const FieldPlayerProfiles& field, const GoalkeeperProfiles& keepers, const WorldStepContent& content);
ControlTickResult resume_control_added_time(const PhaseSessionState& post_presentation,
    const FieldPlayerProfiles& field, const GoalkeeperProfiles& keepers, const WorldStepContent& content);
struct LogicalButtons { std::uint8_t held = 0, pressed = 0; };
struct ObservedFieldPoll {
    LogicalButtons buttons{};
    std::uint8_t random_first = 0, random_second = 0;
    bool travel_observed = false;
    std::uint8_t travel_held = 0;
    std::uint16_t travel_speed = 0;
};
std::array<ObservedFieldPoll, 22> load_observed_field_polls(std::istream& input);
// Controlled observations only; this cursor does not model the frame scheduler.
struct ObservedFieldRoundCursor { PhaseSessionState state; unsigned slot = 0; bool complete = false; };
ObservedFieldRoundCursor begin_observed_field_round(const PhaseSessionState&);
ObservedFieldRoundCursor advance_observed_field_slot(const ObservedFieldRoundCursor&, const std::optional<ObservedFieldPoll>&, const PlayerProfileMappings&, const FieldPhaseContent&, const ControlMovementContent&, const WorldStepContent&);

struct FieldRoundResult {
    PhaseSessionState state;
    std::vector<ControlPresentationRequest> presentation{};
    unsigned consumed_polls = 0, moved_players = 0, decayed_statuses = 0;
};
struct ObservedNmiWait {
    ReferenceRandomInputs random{};
    std::uint8_t travel_held = 0;
    std::uint16_t travel_speed = 0;
    std::optional<std::uint8_t> ball_mode_sample{};
};
struct ObservedNmiFieldPoll {
    LogicalButtons buttons{};
    ReferenceRandomInputs random{};
    bool travel_observed = false;
    std::uint8_t travel_held = 0;
    std::uint16_t travel_speed = 0;
    std::optional<std::uint8_t> ball_mode_sample{};
    bool random_observed = true;
    std::vector<ObservedNmiWait> interleaved_waits{};
};
struct NmiFieldRoundResult {
    FieldRoundResult round;
    std::uint8_t random_index = 0;
};
struct NmiControlPollResult {
    ControlPollResult poll;
    std::uint8_t random_index = 0;
};
enum class ObservedClockEventKind { random, travel, schedule, energy, motion_sample, facing_sample, display_sample, carrier_cell_sample, defender_cursor_sample, attack_subtype_sample, field_player, ball_mode_sample, action_cursor_sample, stamina_sample, move_flags_sample, opposing_player_sample, ball_variant_sample };
struct ObservedClockEvent {
    ObservedClockEventKind kind;
    ReferenceRandomInputs random{};
    std::uint8_t held = 0;
    std::uint16_t speed = 0;
};
struct NmiClockResult {
    ControlTickResult tick;
    std::uint8_t random_index = 0;
};
std::vector<ObservedClockEvent> load_observed_clock_events(std::istream& input);
std::vector<ObservedClockEvent> load_observed_nmi_events(std::istream& input);
struct NmiEventSequenceResult {
    PhaseSessionState state;
    std::uint8_t random_index = 0;
};
NmiEventSequenceResult advance_observed_nmi_events(const PhaseSessionState& input,
    std::uint8_t initial_random_index, const std::vector<ObservedClockEvent>& events);
NmiEventSequenceResult advance_observed_pass_field_movement(const PhaseSessionState& input,
    const PlayerProfileMappings& primary, const FieldPhaseContent& movement,
    std::uint8_t initial_random_index, const std::vector<ObservedClockEvent>& events);
NmiClockResult advance_observed_nmi_control_clock(const PhaseSessionState& input,
    const FieldPlayerProfiles& field, const GoalkeeperProfiles& keepers, const WorldStepContent& content,
    std::uint8_t initial_random_index, const std::vector<ObservedClockEvent>& events);
ObservedNmiFieldPoll load_observed_nmi_poll(std::istream& input);
NmiControlPollResult advance_observed_nmi_control_poll(const PhaseSessionState& input,
    const PlayerProfileMappings& primary, const FieldPhaseContent& movement,
    const ControlMovementContent& control, std::uint8_t initial_random_index,
    const ObservedNmiFieldPoll& sample);
NmiControlPollResult advance_observed_ordinary_return_poll(const PhaseSessionState& input,
    const PlayerProfileMappings& primary,const FieldPhaseContent& movement,const ControlMovementContent& control,
    std::uint8_t initial_random_index,const ObservedNmiFieldPoll& sample);
NmiControlPollResult advance_observed_player2_opponent_poll(const PhaseSessionState& input,
    const PlayerProfileMappings& primary,const FieldPhaseContent& movement,const ControlMovementContent& control,
    std::uint8_t initial_random_index,const ObservedNmiFieldPoll& sample);
NmiClockResult advance_observed_ordinary_return_clock(const PhaseSessionState& input,
    const FieldPlayerProfiles& field,const GoalkeeperProfiles& keepers,const WorldStepContent& content,
    std::uint8_t initial_random_index,const std::vector<ObservedClockEvent>& events);
NmiClockResult advance_observed_player2_opponent_clock(const PhaseSessionState& input,
    const FieldPlayerProfiles& field,const GoalkeeperProfiles& keepers,const WorldStepContent& content,
    std::uint8_t initial_random_index,const std::vector<ObservedClockEvent>& events);
NmiFieldRoundResult advance_observed_ordinary_return_field_round(const PhaseSessionState& input,
    const PlayerProfileMappings& primary,const FieldPhaseContent& movement,const ControlMovementContent& control,
    const WorldStepContent& world,std::uint8_t initial_random_index,const std::array<ObservedNmiFieldPoll,22>& inputs);
NmiFieldRoundResult advance_observed_player2_opponent_field_round(const PhaseSessionState& input,
    const PlayerProfileMappings& primary,const FieldPhaseContent& movement,const ControlMovementContent& control,
    const WorldStepContent& world,std::uint8_t initial_random_index,const std::array<ObservedNmiFieldPoll,22>& inputs);
std::array<ObservedNmiFieldPoll, 22> load_observed_nmi_field_polls(std::istream& input);
NmiFieldRoundResult advance_observed_nmi_field_round(const PhaseSessionState& input,
    const PlayerProfileMappings& primary, const FieldPhaseContent& movement,
    const ControlMovementContent& control, const WorldStepContent& world,
    std::uint8_t initial_random_index, const std::array<ObservedNmiFieldPoll, 22>& inputs);
FieldRoundResult advance_control_field_round(const PhaseSessionState& input,
    const PlayerProfileMappings& primary, const FieldPhaseContent& movement,
    const ControlMovementContent& control, const WorldStepContent& world,
    const std::array<LogicalButtons, 22>& inputs);
// Explicit captured pre-poll events; does not generate frames, random or audio.
FieldRoundResult advance_observed_control_field_round(const PhaseSessionState& input,
    const PlayerProfileMappings& primary, const FieldPhaseContent& movement,
    const ControlMovementContent& control, const WorldStepContent& world,
    const std::array<ObservedFieldPoll, 22>& inputs);
FieldRoundResult advance_area_pass_field_round(const PhaseSessionState& input,
    const PlayerProfileMappings& primary,const FieldPhaseContent& movement,
    const ControlMovementContent& control,const WorldStepContent& world,
    const std::array<LogicalButtons,22>& inputs);
FieldRoundResult advance_area_action4_field_round(const PhaseSessionState& input,
    const PlayerProfileMappings& primary,const FieldPhaseContent& movement,
    const ControlMovementContent& control,const WorldStepContent& world,
    const std::array<LogicalButtons,22>& inputs);
}
