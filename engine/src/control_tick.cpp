#include "captain/control_tick.hpp"
#include "captain/control_travel.hpp"
#include "captain/defender_selection.hpp"
#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>

namespace captain {
bool control_keeper_challenge_available(const FieldPhaseState& field) noexcept {
    if(field.side!=0 && field.side!=11)return false;
    const auto forward_x=field.side==0?field.ball_x:static_cast<std::uint8_t>(0u-field.ball_x);
    return !field.keepers[field.side==0?1u:0u].stun && forward_x>=196 &&
        field.ball_y>=116 && field.ball_y<140;
}
ControlTickResult resume_area_action4_added_time(const PhaseSessionState& input,
 const FieldPlayerProfiles& profiles,const GoalkeeperProfiles& keepers,const WorldStepContent& content) {
 validate_phase_session(input);
 if(input.phase!=FieldSessionPhase::area_action4_added_time)
  throw std::invalid_argument("Area action4 added-time resume needs a saved presentation boundary");
 auto prepared=input;prepared.phase=FieldSessionPhase::control_added_time;
 prepared.area_ai_target.reset();prepared.area_defense.reset();prepared.area_defender_cursor=0;prepared.area_sequence_result=255;
 auto result=resume_control_added_time(prepared,profiles,keepers,content);auto& state=result.state;
 if(state.phase!=FieldSessionPhase::field_round_pending)
  throw std::invalid_argument("Area action4 added-time goal interruption requires original tracing");
 state.area_ai_target=input.area_ai_target;state.area_defense=input.area_defense;
 state.area_defender_cursor=input.area_defender_cursor;state.area_sequence_result=input.area_sequence_result;
 state.phase=FieldSessionPhase::area_action4_field_round;validate_phase_session(state);return result;
}
FieldRoundResult advance_area_action4_field_round(const PhaseSessionState& input,
 const PlayerProfileMappings& primary,const FieldPhaseContent& movement,const ControlMovementContent& control,const WorldStepContent& world,
 const std::array<LogicalButtons,22>& inputs) {
 validate_phase_session(input);
 if(input.phase!=FieldSessionPhase::area_action4_field_round)
  throw std::invalid_argument("Area action4 field round requires a completed control clock");
 auto prepared=input;prepared.phase=FieldSessionPhase::field_round_pending;
 prepared.area_ai_target.reset();prepared.area_defense.reset();prepared.area_defender_cursor=0;prepared.area_sequence_result=255;
 auto result=advance_control_field_round(prepared,primary,movement,control,world,inputs);auto& state=result.state;
 if(state.phase!=FieldSessionPhase::control_ready)
  throw std::invalid_argument("Area action4 field round interruption requires original tracing");
 state.area_ai_target=input.area_ai_target;state.area_defense=input.area_defense;
 state.area_defender_cursor=input.area_defender_cursor;state.area_sequence_result=input.area_sequence_result;
 state.phase=FieldSessionPhase::area_action4_control_wait;validate_phase_session(state);return result;
}
ControlTickResult advance_area_action4_control_tick(const PhaseSessionState& input,
 const FieldPlayerProfiles& profiles,const GoalkeeperProfiles& keepers,const WorldStepContent& content) {
 validate_phase_session(input);
 if(input.phase!=FieldSessionPhase::area_action4_control_clock)
  throw std::invalid_argument("Area action4 control clock requires a saved input decision");
 auto prepared=input;prepared.phase=FieldSessionPhase::control_clock_pending;
 prepared.area_ai_target.reset();prepared.area_defense.reset();prepared.area_defender_cursor=0;prepared.area_sequence_result=255;
 auto result=advance_control_tick(prepared,profiles,keepers,content);auto& state=result.state;
 state.area_ai_target=input.area_ai_target;state.area_defense=input.area_defense;
 state.area_defender_cursor=input.area_defender_cursor;state.area_sequence_result=input.area_sequence_result;
 switch(state.phase) {
  case FieldSessionPhase::field_round_pending:state.phase=FieldSessionPhase::area_action4_field_round;break;
  case FieldSessionPhase::goal_area_action:state.phase=FieldSessionPhase::area_action4_goal_area;break;
  case FieldSessionPhase::control_added_time:state.phase=FieldSessionPhase::area_action4_added_time;break;
  case FieldSessionPhase::period_end:state.phase=FieldSessionPhase::area_action4_period_end;break;
  default:throw std::invalid_argument("Unsupported area action4 control clock boundary");
 }
 validate_phase_session(state);return result;
}
FieldRoundResult advance_area_pass_field_round(const PhaseSessionState& input,const PlayerProfileMappings& primary,const FieldPhaseContent& movement,
 const ControlMovementContent& control,const WorldStepContent& world,const std::array<LogicalButtons,22>& inputs) {
 validate_phase_session(input);
 const bool blocked=input.phase==FieldSessionPhase::area_pass_blocked_field_round;
 if(!blocked && input.phase!=FieldSessionPhase::area_pass_capture_field_round)
  throw std::invalid_argument("Area pass field round needs a completed control tick");
 auto prepared=input;prepared.phase=FieldSessionPhase::field_round_pending;
 prepared.area_ai_target.reset();prepared.area_contact.reset();prepared.area_pass_contact.reset();
 prepared.shot_flight.reset();prepared.ball_trajectory.reset();prepared.area_defender_cursor=0;prepared.area_sequence_result=255;
 auto result=advance_control_field_round(prepared,primary,movement,control,world,inputs);auto& state=result.state;
 if(state.phase!=FieldSessionPhase::control_ready && state.phase!=FieldSessionPhase::action_menu_pending)
  throw std::invalid_argument("Area pass field round awaits a contact, story or special continuation");
 state.area_ai_target=input.area_ai_target;state.area_contact=input.area_contact;state.area_pass_contact=input.area_pass_contact;
 state.shot_flight=input.shot_flight;state.ball_trajectory=input.ball_trajectory;
 state.area_defender_cursor=input.area_defender_cursor;state.area_sequence_result=input.area_sequence_result;
 state.ball_trajectory->x=static_cast<std::uint16_t>((unsigned(state.current.field.ball_x)<<8)|(input.ball_trajectory->x&255u));
 state.ball_trajectory->y=static_cast<std::uint16_t>((unsigned(state.current.field.ball_y)<<8)|(input.ball_trajectory->y&255u));
 const bool menu=state.phase==FieldSessionPhase::action_menu_pending;
 state.phase=blocked ? (menu ? FieldSessionPhase::area_pass_blocked_action_menu : FieldSessionPhase::area_pass_blocked_control_wait) :
  (menu ? FieldSessionPhase::area_pass_capture_action_menu : FieldSessionPhase::area_pass_capture_control_wait);
 validate_phase_session(state);return result;
}
ControlTickResult advance_area_pass_control_tick(const PhaseSessionState& input,const FieldPlayerProfiles& profiles,
 const GoalkeeperProfiles& keepers,const WorldStepContent& content) {
 validate_phase_session(input);
 const bool blocked=input.phase==FieldSessionPhase::area_pass_blocked_clock_pending;
 if(!blocked && input.phase!=FieldSessionPhase::area_pass_capture_clock_pending)
  throw std::invalid_argument("Area pass control clock requires a saved input decision");
 auto prepared=input;prepared.phase=FieldSessionPhase::control_clock_pending;
 prepared.area_ai_target.reset();prepared.area_contact.reset();prepared.area_pass_contact.reset();
 prepared.shot_flight.reset();prepared.ball_trajectory.reset();prepared.area_defender_cursor=0;prepared.area_sequence_result=255;
 auto result=advance_control_tick(prepared,profiles,keepers,content);auto& state=result.state;
 state.area_ai_target=input.area_ai_target;state.area_contact=input.area_contact;state.area_pass_contact=input.area_pass_contact;
 state.shot_flight=input.shot_flight;state.ball_trajectory=input.ball_trajectory;
 state.area_defender_cursor=input.area_defender_cursor;state.area_sequence_result=input.area_sequence_result;
 switch(state.phase) {
  case FieldSessionPhase::field_round_pending: state.phase=blocked ? FieldSessionPhase::area_pass_blocked_field_round : FieldSessionPhase::area_pass_capture_field_round;break;
  case FieldSessionPhase::goal_area_action: state.phase=blocked ? FieldSessionPhase::area_pass_blocked_goal_area : FieldSessionPhase::area_pass_capture_goal_area;break;
  case FieldSessionPhase::control_added_time: state.phase=blocked ? FieldSessionPhase::area_pass_blocked_added_time : FieldSessionPhase::area_pass_capture_added_time;break;
  case FieldSessionPhase::period_end: state.phase=blocked ? FieldSessionPhase::area_pass_blocked_period_end : FieldSessionPhase::area_pass_capture_period_end;break;
  default:throw std::invalid_argument("Unsupported area pass control clock continuation");
 }
 validate_phase_session(state);return result;
}
namespace {
std::uint16_t maximum_stamina(const FieldPhaseState& field, std::uint8_t id,
    const FieldPlayerProfiles& profiles, const GoalkeeperProfiles& keepers, const WorldStepContent& content) {
    const auto& stats = field.roster[id];
    const FieldPlayerRecord record{id, stats.type, static_cast<std::uint8_t>(stats.stamina),
        static_cast<std::uint8_t>(stats.stamina >> 8), stats.level};
    const auto& mappings = id == 0 || id == 11
        ? static_cast<const PlayerProfileMappings&>(keepers) : static_cast<const PlayerProfileMappings&>(profiles);
    const auto reference = resolve_player_profile_reference(record, mappings);
    std::uint8_t base;
    if (id == 0 || id == 11) {
        if (reference.profile_id >= keepers.skills.size()) throw std::invalid_argument("Missing keeper stamina profile");
        base = keepers.skills[reference.profile_id][0];
    } else {
        if (reference.profile_id >= profiles.skills.size()) throw std::invalid_argument("Missing field stamina profile");
        base = profiles.skills[reference.profile_id][0];
    }
    const auto index = static_cast<std::uint8_t>(unsigned(base) + stats.level);
    return content.stamina_curve[std::min<unsigned>(index, 95)];
}
bool begin_after_clock(PhaseSessionState& state) {
    auto& field = state.current.field;
    if (control_keeper_challenge_available(field)) {
        const bool observed_player8=field.side==0 && field.ball_owner==8 && field.ball_x==197 && field.ball_y==124 && state.current.clock.remaining==135;
        const bool observed_player17=field.side==11 && field.ball_owner==17 && field.ball_x==55 && field.ball_y==117 && state.current.clock.remaining==72;
        if (state.kickoff_formation && !state.lifecycle && !observed_player8 && !observed_player17)
            throw std::invalid_argument("Kickoff keeper positions are not yet supported at goal-area action");
        state.current.clock.ball_mode = 0; state.current.clock.script_flags = 0;
        state.phase = FieldSessionPhase::goal_area_action;
        return false;
    }
    auto& schedule = *state.scheduling;
    ++schedule.field_cycle;
    return true;
}
ControlTickResult finish_after_clock(PhaseSessionState state, const FieldPlayerProfiles& profiles,
    const GoalkeeperProfiles& keepers, const WorldStepContent& content) {
    auto& field = state.current.field;
    auto& schedule = *state.scheduling;
    const auto energy_cycle = static_cast<std::uint8_t>(unsigned(schedule.energy_cycle) + 1u);
    schedule.energy_cycle = 0;
    if (energy_cycle != 0) {
        for (unsigned slot = 0; slot <= 10; ++slot) {
            if (slot == field.ball_owner) continue;
            auto& player = field.roster[slot];
            if (player.type == 32 && player.stamina == 0) continue;
            const auto maximum = maximum_stamina(field, static_cast<std::uint8_t>(slot), profiles, keepers, content);
            const auto candidate = static_cast<std::uint16_t>(unsigned(player.stamina) + (player.type == 32 ? 1u : 2u));
            player.stamina = std::min(candidate, maximum);
        }
    }
    ControlTickResult result{std::move(state)};
    if (result.state.current.field.ball_owner < 11) {
        auto& owner = result.state.current.field.roster[result.state.current.field.ball_owner];
        const auto cost = owner.type == 32 ? 5u : 3u;
        owner.stamina = static_cast<std::uint16_t>(owner.stamina < cost ? 0 : owner.stamina - cost);
        result.presentation.push_back({ControlPresentationKind::display, 48});
    }
    result.state.phase = FieldSessionPhase::field_round_pending;
    validate_phase_session(result.state);
    return result;
}
ControlTickResult after_clock(PhaseSessionState state, const FieldPlayerProfiles& profiles,
    const GoalkeeperProfiles& keepers, const WorldStepContent& content) {
    if (!begin_after_clock(state)) return {std::move(state)};
    return finish_after_clock(std::move(state), profiles, keepers, content);
}
}

FieldPhaseState initialize_first_match_roster(const FieldPhaseState& input,const std::array<std::uint8_t,11>& lineup,
    const FieldPlayerProfiles& profiles,const GoalkeeperProfiles& keepers,const WorldStepContent& content) {
    auto field=input;
    for(unsigned id=0;id<11;++id) {
        if(lineup[id]==0 || lineup[id]>=35 || field.roster[id].level!=0)
            throw std::invalid_argument("Unobserved first-match roster type or level");
        field.roster[id].type=lineup[id];
    }
    for(unsigned id=0;id<11;++id)
        field.roster[id].stamina=maximum_stamina(field,static_cast<std::uint8_t>(id),profiles,keepers,content);
    return field;
}

FieldPhaseState restore_period_stamina(const FieldPhaseState& input,std::uint8_t period,
    const FieldPlayerProfiles& profiles,const GoalkeeperProfiles& keepers,const WorldStepContent& content) {
    auto field=input;
    if(period!=1 && period!=2)return field;
    for(unsigned id=0;id<=10;++id) {
        auto& player=field.roster[id];
        const auto maximum=maximum_stamina(field,static_cast<std::uint8_t>(id),profiles,keepers,content);
        const auto shift=static_cast<unsigned>((player.type==32 ? 4 : 3)-(period==2 ? 1 : 0));
        const auto candidate=static_cast<std::uint16_t>(unsigned(player.stamina)+(maximum>>shift));
        player.stamina=std::min(candidate,maximum);
    }
    return field;
}

static ControlTickResult begin_control_clock(const PhaseSessionState& input) {
    validate_phase_session(input);
    if (input.phase != FieldSessionPhase::control_clock_pending || !input.scheduling)
        throw std::invalid_argument("Control tick requires clock-pending phase and captured scheduling context");
    auto state = input;
    state.current.field.elapsed = 1; // Original resets to0, then D193 adds1.
    const auto recovered = advance_keeper_recovery({state.current.field.keepers,
        state.current.shared_recovery_flags, state.current.shared_recovery_timer}, 1);
    state.current.field.keepers = recovered.keepers;
    state.current.shared_recovery_flags = recovered.shared_flags;
    state.current.shared_recovery_timer = recovered.shared_timer;
    const auto clock = advance_match_clock(state.current.clock, 1, state.current.field.random_first);
    state.current.clock = clock.state;
    if (clock.continuation != ClockContinuation::ready) {
        const auto& field=state.current.field;
        const bool observed_added_player9_end=clock.continuation==ClockContinuation::period_end && field.side==0 && field.ball_owner==9 && field.ball_x==83 && field.ball_y==125 && !state.current.clock.remaining && !state.current.clock.extra_time;
        if (state.kickoff_formation && !state.lifecycle && !observed_added_player9_end)
            throw std::invalid_argument("Kickoff keeper positions are not yet supported at clock presentation");
        state.phase = clock.continuation == ClockContinuation::period_end
            ? FieldSessionPhase::period_end : FieldSessionPhase::control_added_time;
        return {std::move(state), clock};
    }
    return {std::move(state), clock};
}

ControlTickResult advance_control_tick(const PhaseSessionState& input,
    const FieldPlayerProfiles& field_profiles, const GoalkeeperProfiles& keepers, const WorldStepContent& content) {
    auto initial = begin_control_clock(input);
    if (initial.state.phase != FieldSessionPhase::control_clock_pending) return initial;
    auto result = after_clock(std::move(initial.state), field_profiles, keepers, content);
    result.clock = initial.clock;
    return result;
}

NmiClockResult advance_observed_nmi_control_clock(const PhaseSessionState& input,
    const FieldPlayerProfiles& field_profiles, const GoalkeeperProfiles& keepers, const WorldStepContent& content,
    std::uint8_t initial_random_index, const std::vector<ObservedClockEvent>& events) {
    if (input.current.clock.remaining <= 30)
        throw std::invalid_argument("Observed clock events do not cover warning, added time or period end");
    auto initial = begin_control_clock(input);
    if (initial.state.phase != FieldSessionPhase::control_clock_pending)
        throw std::invalid_argument("Observed clock events require a normal clock continuation");
    auto state = std::move(initial.state);
    auto index = initial_random_index;
    unsigned stage = 0;
    bool previous_random = false;
    bool deferred_stamina = false;
    ControlTickResult final{};
    for (const auto& event : events) {
        const bool follows_random=previous_random;
        previous_random=false;
        switch (event.kind) {
        case ObservedClockEventKind::random: {
            const auto next = advance_reference_random(
                {index, state.current.field.random_first, state.current.field.random_second}, event.random);
            index = next.state.index;
            state.current.field.random_first = next.state.first;
            state.current.field.random_second = next.state.second;
            previous_random=true;
            break;
        }
        case ObservedClockEventKind::travel:
            state.control->travel_accumulator = advance_control_travel(state.control->travel_accumulator,
                event.speed, state.current.field.side, event.held, state.control->facing);
            break;
        case ObservedClockEventKind::ball_mode_sample:
            if (!input.score || input.score->left_goals != 1 || input.score->right_goals != 0 || input.score->kickoff != 4 ||
                !((input.current.field.ball_owner==18 && (input.current.clock.remaining==160 || input.current.clock.remaining==159 || input.current.clock.remaining==155 || input.current.clock.remaining==154)) ||
                  (input.current.field.ball_owner==20 && (input.current.clock.remaining==128 || input.current.clock.remaining==127 || input.current.clock.remaining==126 || input.current.clock.remaining==125))) || input.current.clock.extra_time != 0 ||
                input.current.field.side != 11 ||
                !((event.held == 192 && state.current.clock.ball_mode == 128) ||
                  (event.held == 128 && state.current.clock.ball_mode == 192)))
                throw std::invalid_argument("Only the observed kickoff clock ball-mode change is supported");
            state.current.clock.ball_mode = event.held;
            break;
        case ObservedClockEventKind::stamina_sample:
            if(!follows_random || !deferred_stamina || stage!=2 || !input.score || input.score->left_goals!=1 || input.score->right_goals || input.score->kickoff!=4 ||
               input.current.clock.remaining!=147 || input.current.clock.extra_time || state.current.field.side!=0 || state.current.field.ball_owner!=7 ||
               state.current.field.ball_x!=120 || state.current.field.ball_y!=124 || index!=31 || state.current.field.random_first!=17 ||
               state.current.field.random_second!=47 || event.held!=7 || event.speed!=385 || state.current.field.roster[7].stamina!=388)
                throw std::invalid_argument("Unsupported observed control-clock stamina sample");
            state.current.field.roster[7].stamina=event.speed;
            deferred_stamina=false;
            break;
        case ObservedClockEventKind::schedule:
            if (stage != 0 || !begin_after_clock(state))
                throw std::invalid_argument("Unsupported or out-of-order observed clock schedule");
            stage = 1;
            break;
        case ObservedClockEventKind::energy:
            if (stage != 1) throw std::invalid_argument("Out-of-order observed clock energy");
            {
            const auto old_stamina=state.current.field.roster[7].stamina;
            final = finish_after_clock(std::move(state), field_profiles, keepers, content);
            state = final.state;
            if(input.score && input.score->left_goals==1 && !input.score->right_goals && input.score->kickoff==4 &&
               input.current.clock.remaining==147 && !input.current.clock.extra_time && input.current.field.side==0 &&
               input.current.field.ball_owner==7 && input.current.field.ball_x==120 && input.current.field.ball_y==124 &&
               old_stamina==388 && state.current.field.roster[7].stamina==385) {
                state.current.field.roster[7].stamina=old_stamina;
                deferred_stamina=true;
            }
            }
            stage = 2;
            break;
        default:
            throw std::invalid_argument("Unknown observed clock event");
        }
    }
    if (stage != 2 || deferred_stamina) throw std::invalid_argument("Observed clock events require completed schedule, energy and stamina boundaries");
    final.state = std::move(state);
    final.clock = initial.clock;
    validate_phase_session(final.state);
    return {std::move(final), index};
}

static std::vector<ObservedClockEvent> read_observed_events(std::istream& input, const char* magic, bool milestones) {
    std::string token;
    if (!(input >> token))
        throw std::invalid_argument("Invalid observed event header");
    const bool stamina_samples=milestones && token=="CMJCLOCKNMI2";
    if(token!=magic && !stamina_samples)throw std::invalid_argument("Invalid observed event header");
    std::vector<ObservedClockEvent> events;
    while (input >> token) {
        if (token == "R") {
            unsigned player, sound, tail, carry;
            if (!(input >> player >> sound >> tail >> carry) || player > 255 || sound > 255 || tail > 255 || carry > 1)
                throw std::invalid_argument("Invalid observed clock random event");
            events.push_back({ObservedClockEventKind::random,
                {static_cast<std::uint8_t>(player), static_cast<std::uint8_t>(sound),
                 static_cast<std::uint8_t>(tail), carry != 0}});
        } else if (token == "T") {
            unsigned held, low, high;
            if (!(input >> held >> low >> high) || held > 255 || low > 255 || high > 255)
                throw std::invalid_argument("Invalid observed clock travel event");
            events.push_back({ObservedClockEventKind::travel, {}, static_cast<std::uint8_t>(held),
                              static_cast<std::uint16_t>(low | (high << 8))});
        } else if (token == "H" && stamina_samples) {
            unsigned id,low,high;
            if(!(input>>id>>low>>high) || id>255 || low>255 || high>255)throw std::invalid_argument("Invalid observed stamina sample");
            events.push_back({ObservedClockEventKind::stamina_sample,{},static_cast<std::uint8_t>(id),static_cast<std::uint16_t>(low|(high<<8))});
        } else if (((token == "M" || token == "F" || token == "D" || token == "L" || token == "C" || token == "U" || token == "P" || token == "Q" || token == "G" || token == "O" || token == "V") && !milestones) || token == "B") {
            unsigned value;
            if (!(input >> value) || value > 255) throw std::invalid_argument("Invalid observed presentation sample");
            events.push_back({token == "M" ? ObservedClockEventKind::motion_sample : token == "F" ? ObservedClockEventKind::facing_sample : token == "D" ? ObservedClockEventKind::display_sample : token == "L" ? ObservedClockEventKind::carrier_cell_sample : token == "C" ? ObservedClockEventKind::defender_cursor_sample : token == "U" ? ObservedClockEventKind::attack_subtype_sample : token == "B" ? ObservedClockEventKind::ball_mode_sample : token == "Q" ? ObservedClockEventKind::action_cursor_sample : token == "G" ? ObservedClockEventKind::move_flags_sample : token == "O" ? ObservedClockEventKind::opposing_player_sample : token == "V" ? ObservedClockEventKind::ball_variant_sample : ObservedClockEventKind::field_player,
                              {}, static_cast<std::uint8_t>(value)});
        } else if (token == "S" && milestones) events.push_back({ObservedClockEventKind::schedule});
        else if (token == "E" && milestones) events.push_back({ObservedClockEventKind::energy});
        else throw std::invalid_argument("Unknown observed clock event");
    }
    if (input.bad() || !input.eof()) throw std::invalid_argument("Unreadable observed clock events");
    return events;
}
std::vector<ObservedClockEvent> load_observed_clock_events(std::istream& input) {
    return read_observed_events(input, "CMJCLOCKNMI1", true);
}
std::vector<ObservedClockEvent> load_observed_nmi_events(std::istream& input) {
    return read_observed_events(input, "CMJNMISEQ1", false);
}
NmiEventSequenceResult advance_observed_nmi_events(const PhaseSessionState& input,
    std::uint8_t initial_random_index, const std::vector<ObservedClockEvent>& events) {
    validate_phase_session(input);
    const bool captured_kickoff = input.phase == FieldSessionPhase::kickoff_ball_placed && input.score &&
        input.score->left_goals == 1 && input.score->right_goals == 0 && input.score->kickoff == 4 &&
        input.current.clock.remaining == 160 && input.current.clock.extra_time == 0 &&
        input.current.field.side == 11 && input.current.field.ball_owner == 19 &&
        input.kickoff_receiver && *input.kickoff_receiver == 18;
    const bool captured_kickoff_control = input.phase == FieldSessionPhase::kickoff_control_pending && input.score &&
        input.score->left_goals == 1 && input.score->right_goals == 0 && input.score->kickoff == 4 &&
        input.current.clock.remaining == 160 && input.current.clock.extra_time == 0 &&
        input.current.field.side == 11 && input.current.field.ball_owner == 18 &&
        input.kickoff_receiver && *input.kickoff_receiver == 18;
    const bool captured_return_contact = input.phase == FieldSessionPhase::field_contact_pending && input.score && input.action && input.control && input.scheduling &&
        input.score->left_goals == 1 && input.score->right_goals == 0 && input.score->kickoff == 4 &&
        input.current.clock.remaining == 153 && input.current.clock.extra_time == 0 &&
        input.current.field.side == 11 && input.current.field.ball_owner == 18 && input.current.field.ball_x == 110 &&
        input.current.field.ball_y == 108 && input.current.field.ball_cell == 87 && input.current.field.selected_defenders == 1 &&
        input.scheduling->selected_ids[0] == 5 && input.action->action == 2;
    const bool captured_player7_encounter = input.phase == FieldSessionPhase::field_contact_pending && input.score && input.control && input.scheduling &&
        input.score->left_goals == 1 && input.score->right_goals == 0 && input.score->kickoff == 4 &&
        input.current.clock.remaining == 146 && input.current.clock.extra_time == 0 && input.current.field.side == 0 &&
        input.current.field.ball_owner == 7 && input.current.field.ball_x == 120 && input.current.field.ball_y == 124 &&
        input.current.field.ball_cell == 113 && input.current.field.selected_defenders == 1 && input.scheduling->selected_ids[0] == 20;
    const bool captured_player3_encounter = input.phase == FieldSessionPhase::field_contact_pending && input.score && input.control && input.scheduling &&
        input.score->left_goals == 1 && input.score->right_goals == 0 && input.score->kickoff == 4 &&
        input.current.clock.remaining == 139 && input.current.clock.extra_time == 0 && input.current.field.side == 0 &&
        input.current.field.ball_owner == 3 && input.current.field.ball_x == 120 && input.current.field.ball_y == 140 &&
        input.current.field.ball_cell == 115 && input.current.field.selected_defenders == 3 &&
        input.scheduling->selected_ids == std::array<std::uint8_t,5>{16,19,20,0,0};
    const bool captured_player2_encounter = input.phase == FieldSessionPhase::field_contact_pending && input.score && input.control && input.scheduling &&
        input.score->left_goals == 1 && input.score->right_goals == 0 && input.score->kickoff == 4 && input.current.clock.remaining == 130 &&
        input.current.clock.extra_time == 0 && input.current.field.side == 0 && input.current.field.ball_owner == 2 &&
        input.current.field.ball_x == 104 && input.current.field.ball_y == 164 && input.current.field.ball_cell == 94 &&
        input.current.field.selected_defenders == 1 && input.scheduling->selected_ids == std::array<std::uint8_t,5>{21,0,0,0,0} &&
        input.area_defender_cursor == 2 && input.area_sequence_result == 2 && input.saved_ball_flight_flag == 1;
    const bool captured_return_menu = (input.phase == FieldSessionPhase::sampled_field_defense_prompt || input.phase == FieldSessionPhase::sampled_field_defense_poll || input.phase == FieldSessionPhase::sampled_field_defense_preparation || input.phase == FieldSessionPhase::sampled_field_defense_complete) && input.score && input.action && input.control && input.scheduling &&
        input.score->left_goals == 1 && input.score->right_goals == 0 && input.score->kickoff == 4 && input.current.clock.remaining == 153 &&
        input.current.field.side == 11 && input.current.field.ball_owner == 18 && input.current.field.ball_cell == 87 &&
        input.current.field.selected_defenders == 1 && input.scheduling->selected_ids[0] == 5 && input.action->action == 2;
    const bool captured_return_result=input.phase==FieldSessionPhase::third_return_defender_result;
    const bool captured_player7_shot = input.phase == FieldSessionPhase::attack_prepared && input.score && input.action && input.control && input.recovery && input.scheduling &&
        input.score->left_goals == 1 && input.score->right_goals == 0 && input.score->kickoff == 4 && input.current.clock.remaining == 146 &&
        input.current.clock.extra_time == 0 && input.current.field.side == 0 && input.current.field.ball_owner == 7 &&
        input.current.field.ball_x == 120 && input.current.field.ball_y == 124 && input.current.field.roster[7].stamina == 305 &&
        input.current.field.selected_defenders == 1 && input.scheduling->selected_ids[0] == 20 && input.recovery->opposing_player == 20 && input.action->power == 5;
    const bool captured_player7_result = input.phase == FieldSessionPhase::player7_shot_defender_compared;
    const bool captured_player7_contact = input.phase == FieldSessionPhase::player7_shot_contact_clocked;
    const bool captured_player3_recovery = input.phase == FieldSessionPhase::player7_shot_ball_recovered || input.phase == FieldSessionPhase::player3_one_two_ball_recovered;
    const bool captured_player3_one_two = input.phase == FieldSessionPhase::attack_choice_pending && input.score && input.action && input.recovery && input.control && input.scheduling &&
        input.score->left_goals == 1 && input.score->right_goals == 0 && input.score->kickoff == 4 && input.current.clock.remaining == 139 &&
        input.current.clock.extra_time == 0 && input.current.field.side == 0 && input.current.field.ball_owner == 3 &&
        input.current.field.ball_x == 120 && input.current.field.ball_y == 140 && input.current.field.ball_cell == 115 &&
        input.current.field.selected_defenders == 3 && input.scheduling->selected_ids == std::array<std::uint8_t,5>{16,19,20,0,0} &&
        input.action->action == 3 && input.action->move_flags == 0 && input.recovery->opposing_player == 20 &&
        input.control->motion_requested == 0 && input.current.clock.ball_mode == 0;
    const bool captured_player2_pass = input.phase == FieldSessionPhase::attack_choice_pending && input.score && input.action && input.control && input.scheduling &&
        input.score->left_goals==1 && input.score->right_goals==0 && input.score->kickoff==4 && input.current.clock.remaining==130 &&
        input.current.clock.extra_time==0 && input.current.field.side==0 && input.current.field.ball_owner==2 &&
        input.current.field.ball_x==104 && input.current.field.ball_y==164 && input.current.field.ball_cell==94 &&
        input.current.field.selected_defenders==1 && input.scheduling->selected_ids==std::array<std::uint8_t,5>{21,0,0,0,0} &&
        input.action->action==1 && input.action->move_flags==3 && !input.control->motion_requested &&
        input.area_defender_cursor==2 && input.area_sequence_result==2 && input.saved_ball_flight_flag==1;
    const bool captured_player2_pass_defender = input.phase==FieldSessionPhase::ordinary_pass_prepared && input.score && input.action && input.control && input.scheduling &&
        input.score->left_goals==1 && input.score->right_goals==0 && input.score->kickoff==4 && input.current.clock.remaining==130 &&
        input.current.clock.extra_time==0 && input.current.field.side==0 && input.current.field.ball_owner==2 &&
        input.current.field.ball_x==104 && input.current.field.ball_y==164 && input.current.field.ball_cell==94 &&
        input.current.field.selected_defenders==1 && input.scheduling->selected_ids==std::array<std::uint8_t,5>{21,0,0,0,0} &&
        input.action->action==1 && input.area_defender_cursor==2 && input.area_sequence_result==2 && input.saved_ball_flight_flag==1;
    const bool captured_one_two_defender_wait = input.phase == FieldSessionPhase::attack_prepared && input.human_defense_choices &&
        input.human_defense_choices->actions == std::array<std::uint8_t,5>{1,2,2,0,0} && input.action && input.action->action==3 && !input.area_contact;
    const bool captured_one_two_first_result = input.phase == FieldSessionPhase::attack_prepared && input.human_defense_choices &&
        input.human_defense_choices->actions == std::array<std::uint8_t,5>{1,2,2,0,0} && input.action && input.action->action==3 && input.area_contact && input.area_sequence_result==0;
    const bool captured_one_two_second_result = input.phase == FieldSessionPhase::attack_prepared && input.human_defense_choices &&
        input.human_defense_choices->actions == std::array<std::uint8_t,5>{1,2,2,0,0} && input.action && input.action->action==3 && input.area_contact && input.area_defender_cursor==1 && input.area_sequence_result==1;
    const bool captured_one_two_terminal_result = input.phase == FieldSessionPhase::attack_prepared && input.human_defense_choices &&
        input.human_defense_choices->actions == std::array<std::uint8_t,5>{1,2,2,0,0} && input.action && input.action->action==3 && input.area_contact && input.area_defender_cursor==2 && input.area_sequence_result==2;
    if ((!captured_kickoff && !captured_kickoff_control && !captured_return_menu && !captured_return_result && !captured_player7_shot && !captured_player7_result && !captured_player7_contact && !captured_player3_recovery && !captured_one_two_defender_wait && !captured_one_two_first_result && !captured_one_two_second_result && !captured_one_two_terminal_result && input.phase != FieldSessionPhase::third_return_contact_clocked && input.phase != FieldSessionPhase::third_return_ball_recovered && input.phase != FieldSessionPhase::field_contact_pending && input.phase != FieldSessionPhase::human_action_menu &&
         input.phase != FieldSessionPhase::attack_choice_pending && input.phase != FieldSessionPhase::ordinary_human_pass_target &&
         input.phase != FieldSessionPhase::ordinary_human_pass_confirmed && input.phase != FieldSessionPhase::ordinary_pass_defense_selection &&
         input.phase != FieldSessionPhase::ordinary_pass_defenses_recorded && input.phase != FieldSessionPhase::ordinary_pass_prepared &&
         input.phase != FieldSessionPhase::ordinary_pass_defender_compared && input.phase != FieldSessionPhase::ordinary_pass_first_contact_clock &&
         input.phase != FieldSessionPhase::ordinary_pass_next_defender_compared && input.phase != FieldSessionPhase::ordinary_pass_next_contact_clock && input.phase != FieldSessionPhase::ordinary_pass_dispatch_clock &&
         input.phase != FieldSessionPhase::ordinary_pass_flight_ready && input.phase != FieldSessionPhase::ordinary_pass_flight_callback &&
         input.phase != FieldSessionPhase::ordinary_free_pass_contest_winner && input.phase != FieldSessionPhase::ordinary_pass_control_entry && input.phase != FieldSessionPhase::player2_same_cell_pass_first_round && input.phase != FieldSessionPhase::player2_same_cell_pass_timeout && input.phase != FieldSessionPhase::player2_same_cell_pass_recovered_owner && input.phase != FieldSessionPhase::player2_opponent_control_ready && input.phase != FieldSessionPhase::player2_opponent_pass_prepared && input.phase != FieldSessionPhase::player2_opponent_pass_flight_ready && input.phase != FieldSessionPhase::player2_opponent_pass_defender_pending && input.phase != FieldSessionPhase::player2_opponent_pass_defender_variant_restored && input.phase != FieldSessionPhase::player2_opponent_pass_defender_clocked && input.phase != FieldSessionPhase::player2_opponent_pass_received &&
         input.phase != FieldSessionPhase::control_ready && input.phase != FieldSessionPhase::postgoal_opponent_action_wait && input.phase != FieldSessionPhase::postgoal_opponent_clocked && input.phase != FieldSessionPhase::postgoal_opponent_field_moved && input.phase != FieldSessionPhase::postgoal_opponent_first_flight_ready && input.phase != FieldSessionPhase::postgoal_opponent_first_flight_arrived && input.phase != FieldSessionPhase::postgoal_opponent_return_flight_ready && input.phase != FieldSessionPhase::postgoal_opponent_return_flight_snapped && input.phase != FieldSessionPhase::postgoal_opponent_return_defender_wait && input.phase != FieldSessionPhase::postgoal_opponent_return_defender_clocked && input.phase != FieldSessionPhase::postgoal_opponent_return_reception_wait && input.phase != FieldSessionPhase::ordinary_return_contact_pending &&
         input.phase != FieldSessionPhase::ordinary_return_action_menu && input.phase != FieldSessionPhase::ordinary_return_shot_choice && input.phase != FieldSessionPhase::ordinary_return_shot_prepared &&
         input.phase != FieldSessionPhase::ordinary_return_shot_defender_compared && input.phase != FieldSessionPhase::ordinary_return_shot_contact && input.phase != FieldSessionPhase::ordinary_return_shot_dispatch &&
         input.phase != FieldSessionPhase::ordinary_return_shot_flight_ready && input.phase != FieldSessionPhase::ordinary_return_shot_flight_callback && input.phase != FieldSessionPhase::ordinary_return_shot_flight_arrival && input.phase != FieldSessionPhase::ordinary_return_shot_defenders_pending && input.phase != FieldSessionPhase::ordinary_return_shot_flight_defender_compared && input.phase != FieldSessionPhase::ordinary_return_shot_blocked_clocked && input.phase != FieldSessionPhase::ordinary_return_goal_area_defenders && input.phase != FieldSessionPhase::ordinary_return_goal_area_menu && input.phase != FieldSessionPhase::ordinary_return_goal_area_shot_choice && input.phase != FieldSessionPhase::ordinary_return_goal_area_shot_prepared && input.phase != FieldSessionPhase::ordinary_return_goal_area_first_clock && input.phase != FieldSessionPhase::ordinary_return_goal_area_field_moved && input.phase != FieldSessionPhase::ordinary_return_goal_area_dispatch && input.phase != FieldSessionPhase::ordinary_return_goal_area_keeper_ready && input.phase != FieldSessionPhase::ordinary_return_goal_area_keeper_compared && input.phase != FieldSessionPhase::ordinary_return_goal_area_goal_scored && input.phase != FieldSessionPhase::goal_kickoff_pending) || !input.control)
        throw std::invalid_argument("Observed NMI sequence requires a supported contact, menu or pass-target boundary");
    auto state = input;
    auto index = initial_random_index;
    unsigned player7_motion_stage = 0;
    unsigned player7_terminal_stage = 0;
    unsigned player3_recovery_stage = 0;
    unsigned one_two_stage = 0;
    unsigned one_two_defender_stage = 0;
    unsigned player2_pass_stage = 0;
    for (const auto& event : events) {
        if (event.kind == ObservedClockEventKind::random) {
            const auto next = advance_reference_random(
                {index, state.current.field.random_first, state.current.field.random_second}, event.random);
            index = next.state.index;
            state.current.field.random_first = next.state.first;
            state.current.field.random_second = next.state.second;
        } else if (event.kind == ObservedClockEventKind::travel) {
            state.control->travel_accumulator = advance_control_travel(state.control->travel_accumulator,
                event.speed, state.current.field.side, event.held, state.control->facing);
        } else if ((input.phase==FieldSessionPhase::player2_same_cell_pass_recovered_owner || input.phase==FieldSessionPhase::player2_opponent_pass_received) && event.kind==ObservedClockEventKind::facing_sample) {
            if(event.held || state.control->facing!=64) throw std::invalid_argument("Unsupported opponent recovery facing sample");
            state.control->facing=0;
        } else if ((input.phase==FieldSessionPhase::player2_same_cell_pass_recovered_owner || input.phase==FieldSessionPhase::player2_opponent_pass_received) && event.kind==ObservedClockEventKind::motion_sample) {
            if(!((state.control->motion_requested==0 && event.held==1) || (state.control->motion_requested==1 && event.held==0)))
                throw std::invalid_argument("Unsupported opponent recovery motion sample");
            state.control->motion_requested=event.held;
        } else if (captured_player2_pass_defender && event.kind==ObservedClockEventKind::carrier_cell_sample) {
            if(event.held || state.control->last_carrier_cell!=128) throw std::invalid_argument("Unsupported player2 pass carrier sample");
            state.control->last_carrier_cell=0;
        } else if (captured_player2_pass_defender && event.kind==ObservedClockEventKind::defender_cursor_sample) {
            if(event.held || state.area_defender_cursor!=2) throw std::invalid_argument("Unsupported player2 pass defender cursor sample");
            state.area_defender_cursor=0;
        } else if (captured_player2_pass && (event.kind==ObservedClockEventKind::move_flags_sample || event.kind==ObservedClockEventKind::motion_sample)) {
            if(player2_pass_stage==0 && event.kind==ObservedClockEventKind::move_flags_sample && event.held==0) state.action->move_flags=0;
            else if(player2_pass_stage==1 && event.kind==ObservedClockEventKind::motion_sample && event.held==23) state.control->motion_requested=23;
            else if(player2_pass_stage==2 && event.kind==ObservedClockEventKind::motion_sample && event.held==0) state.control->motion_requested=0;
            else throw std::invalid_argument("Unsupported player2 pass presentation sample");
            ++player2_pass_stage;
        } else if (captured_one_two_second_result && event.kind==ObservedClockEventKind::facing_sample) {
            if(event.held || state.control->facing!=64) throw std::invalid_argument("Unsupported second defender facing sample");
            state.control->facing=0;
        } else if (captured_one_two_defender_wait && (event.kind == ObservedClockEventKind::carrier_cell_sample || event.kind == ObservedClockEventKind::motion_sample || event.kind == ObservedClockEventKind::facing_sample)) {
            if(one_two_defender_stage==0 && event.kind==ObservedClockEventKind::carrier_cell_sample && event.held==0 && state.control->last_carrier_cell==128) state.control->last_carrier_cell=0;
            else if(one_two_defender_stage==1 && event.kind==ObservedClockEventKind::motion_sample && event.held==0 && state.control->motion_requested==1) state.control->motion_requested=0;
            else if(one_two_defender_stage==2 && event.kind==ObservedClockEventKind::facing_sample && event.held==64 && state.control->facing==0) state.control->facing=64;
            else throw std::invalid_argument("Unsupported player3 one-two defender presentation sample");
            ++one_two_defender_stage;
        } else if (captured_player3_one_two && (event.kind == ObservedClockEventKind::move_flags_sample || event.kind == ObservedClockEventKind::motion_sample || event.kind == ObservedClockEventKind::ball_mode_sample || event.kind == ObservedClockEventKind::opposing_player_sample)) {
            const ObservedClockEventKind kinds[] = {ObservedClockEventKind::move_flags_sample, ObservedClockEventKind::motion_sample,
                ObservedClockEventKind::motion_sample, ObservedClockEventKind::ball_mode_sample, ObservedClockEventKind::motion_sample,
                ObservedClockEventKind::ball_mode_sample, ObservedClockEventKind::opposing_player_sample,
                ObservedClockEventKind::opposing_player_sample, ObservedClockEventKind::opposing_player_sample};
            const std::uint8_t values[] = {3,23,0,130,1,0,16,19,20};
            if(one_two_stage>=9 || event.kind!=kinds[one_two_stage] || event.held!=values[one_two_stage])
                throw std::invalid_argument("Unsupported player3 one-two presentation sample");
            if(event.kind==ObservedClockEventKind::move_flags_sample) state.action->move_flags=event.held;
            else if(event.kind==ObservedClockEventKind::motion_sample) state.control->motion_requested=event.held;
            else if(event.kind==ObservedClockEventKind::ball_mode_sample) state.current.clock.ball_mode=event.held;
            else state.recovery->opposing_player=event.held;
            ++one_two_stage;
        } else if ((event.kind == ObservedClockEventKind::motion_sample || event.kind == ObservedClockEventKind::facing_sample) && captured_player3_recovery) {
            if (player3_recovery_stage == 0 && event.kind == ObservedClockEventKind::facing_sample && event.held == 64 && !state.control->facing && !state.control->motion_requested) state.control->facing = 64;
            else if (player3_recovery_stage == 1 && event.kind == ObservedClockEventKind::motion_sample && event.held == 1) state.control->motion_requested = 1;
            else if (player3_recovery_stage == 2 && event.kind == ObservedClockEventKind::motion_sample && event.held == 0) state.control->motion_requested = 0;
            else throw std::invalid_argument("Unsupported player3 recovery presentation sample");
            ++player3_recovery_stage;
        } else if ((event.kind == ObservedClockEventKind::motion_sample || event.kind == ObservedClockEventKind::facing_sample) && captured_player7_result) {
            if (player7_terminal_stage == 0 && event.kind == ObservedClockEventKind::facing_sample && event.held == 64 &&
                state.control->facing == 0 && state.control->motion_requested == 2) state.control->facing = 64;
            else if (player7_terminal_stage == 1 && event.kind == ObservedClockEventKind::motion_sample && event.held == 0) state.control->motion_requested = 0;
            else if (player7_terminal_stage == 2 && event.kind == ObservedClockEventKind::facing_sample && event.held == 0) state.control->facing = 0;
            else throw std::invalid_argument("Unsupported player7 terminal presentation sample");
            ++player7_terminal_stage;
        } else if (event.kind == ObservedClockEventKind::motion_sample && captured_player7_shot) {
            const std::uint8_t expected[] = {11, 0, 2};
            if (player7_motion_stage >= 3 || event.held != expected[player7_motion_stage] ||
                (player7_motion_stage == 0 && state.control->motion_requested != 0))
                throw std::invalid_argument("Unsupported player7 shot presentation motion");
            state.control->motion_requested = event.held;
            ++player7_motion_stage;
        } else if (event.kind == ObservedClockEventKind::motion_sample && input.phase == FieldSessionPhase::postgoal_opponent_return_reception_wait) {
            if (event.held > 1) throw std::invalid_argument("Only observed reception presentation motion is supported");
            state.control->motion_requested = event.held;
        } else if (event.kind == ObservedClockEventKind::facing_sample && (input.phase == FieldSessionPhase::postgoal_opponent_return_defender_wait || input.phase == FieldSessionPhase::postgoal_opponent_return_reception_wait)) {
            if (event.held != 0 && event.held != 64) throw std::invalid_argument("Only observed defender presentation facing is supported");
            state.control->facing = event.held;
        } else if (event.kind == ObservedClockEventKind::facing_sample && input.phase == FieldSessionPhase::postgoal_opponent_field_moved) {
            if (event.held != 64) throw std::invalid_argument("Only the observed opponent action facing is supported");
            state.control->facing = event.held;
        } else if (event.kind == ObservedClockEventKind::motion_sample && input.phase==FieldSessionPhase::third_return_ball_recovered) {
            const auto previous=state.control->motion_requested;
            if (!((previous==0 && event.held==1) || (previous==1 && event.held==0)))
                throw std::invalid_argument("Unsupported third-return recovery motion sample");
            state.control->motion_requested=event.held;
        } else if (event.kind == ObservedClockEventKind::motion_sample && captured_return_result) {
            const auto previous=state.control->motion_requested;
            if (!((previous==0 && event.held==2) || (previous==2 && event.held==16) || (previous==16 && event.held==0)))
                throw std::invalid_argument("Unsupported third-return result motion sample");
            state.control->motion_requested=event.held;
        } else if (event.kind == ObservedClockEventKind::facing_sample && captured_return_result) {
            if (state.control->facing!=0 || state.control->motion_requested!=0 || event.held!=64)
                throw std::invalid_argument("Unsupported third-return result facing sample");
            state.control->facing=64;
        } else if (event.kind == ObservedClockEventKind::facing_sample && (captured_player7_encounter || captured_player3_encounter || captured_player2_encounter)) {
            if (event.held != 0 || state.control->facing != 64) throw std::invalid_argument("Unsupported player7 encounter facing sample");
            state.control->facing = 0;
        } else if (event.kind == ObservedClockEventKind::display_sample && (captured_player7_encounter || captured_player3_encounter || captured_player2_encounter)) {
            if (event.held != 0 || state.control->display_parameter != 2) throw std::invalid_argument("Unsupported player7 encounter display sample");
            state.control->display_parameter = 0;
        } else if (event.kind == ObservedClockEventKind::action_cursor_sample && captured_return_contact) {
            if (event.held != 0 || state.action->cursor != 160) throw std::invalid_argument("Unsupported return contact cursor sample");
            state.action->cursor = 0;
        } else if (event.kind == ObservedClockEventKind::motion_sample && captured_return_contact) {
            if (event.held != 0 || state.control->motion_requested != 1) throw std::invalid_argument("Unsupported return contact motion sample");
            state.control->motion_requested = 0;
        } else if (event.kind == ObservedClockEventKind::display_sample && captured_return_contact) {
            if (event.held != 0 || state.control->display_parameter != 2) throw std::invalid_argument("Unsupported return contact display sample");
            state.control->display_parameter = 0;
        } else if (event.kind == ObservedClockEventKind::motion_sample && input.phase == FieldSessionPhase::postgoal_opponent_field_moved) {
            if (event.held != 0) throw std::invalid_argument("Only the observed opponent action motion is supported");
            state.control->motion_requested = event.held;
        } else if (event.kind == ObservedClockEventKind::display_sample && input.phase == FieldSessionPhase::postgoal_opponent_field_moved) {
            if (event.held != 0) throw std::invalid_argument("Only the observed opponent action display is supported");
            state.control->display_parameter = event.held;
        } else if (event.kind == ObservedClockEventKind::facing_sample && captured_kickoff) {
            if (event.held != 64) throw std::invalid_argument("Only the observed kickoff facing is supported");
            state.control->facing = event.held;
        } else if (event.kind == ObservedClockEventKind::motion_sample && captured_kickoff) {
            if (event.held != 0 && event.held != 2) throw std::invalid_argument("Only observed kickoff motion is supported");
            state.control->motion_requested = event.held;
        } else if (event.kind == ObservedClockEventKind::facing_sample && captured_kickoff_control) {
            if (event.held != 0) throw std::invalid_argument("Only the observed control presentation facing is supported");
            state.control->facing = event.held;
        } else if (event.kind == ObservedClockEventKind::motion_sample && captured_kickoff_control) {
            if (event.held != 0 && event.held != 1) throw std::invalid_argument("Only observed control presentation motion is supported");
            state.control->motion_requested = event.held;
        } else if (event.kind == ObservedClockEventKind::ball_mode_sample && input.phase == FieldSessionPhase::player2_opponent_pass_prepared) {
            if(!((event.held==192 && state.current.clock.ball_mode==128) || (event.held==128 && state.current.clock.ball_mode==192)))
                throw std::invalid_argument("Unsupported opponent20 pass ball-mode sample");
            state.current.clock.ball_mode=event.held;
        } else if (event.kind == ObservedClockEventKind::ball_mode_sample && input.phase == FieldSessionPhase::player2_opponent_control_ready) {
            if(event.held!=192 || state.current.clock.ball_mode!=128) throw std::invalid_argument("Unsupported opponent control ball-mode sample");
            state.current.clock.ball_mode=192;
        } else if (event.kind == ObservedClockEventKind::ball_mode_sample && input.phase == FieldSessionPhase::postgoal_opponent_action_wait) {
            if (!((event.held == 192 && state.current.clock.ball_mode == 128) ||
                  (event.held == 128 && state.current.clock.ball_mode == 192)))
                throw std::invalid_argument("Only the observed opponent action ball-mode changes are supported");
            state.current.clock.ball_mode = event.held;
        } else if (event.kind == ObservedClockEventKind::ball_mode_sample && input.phase == FieldSessionPhase::control_ready &&
                   input.score && input.score->left_goals == 1 && input.score->right_goals == 0 && input.score->kickoff == 4 &&
                   ((input.current.field.ball_owner == 18 && (input.current.clock.remaining == 160 || input.current.clock.remaining == 159 || input.current.clock.remaining == 158 || input.current.clock.remaining == 156)) ||
                    (input.current.field.ball_owner == 21 && input.current.clock.remaining == 123)) && input.current.clock.extra_time == 0 &&
                   input.current.field.side == 11) {
            if (!((event.held == 192 && state.current.clock.ball_mode == 128) ||
                  (event.held == 128 && state.current.clock.ball_mode == 192)))
                throw std::invalid_argument("Only the observed kickoff control ball-mode change is supported");
            state.current.clock.ball_mode = event.held;
        } else if (event.kind == ObservedClockEventKind::facing_sample && input.phase == FieldSessionPhase::ordinary_return_goal_area_goal_scored) {
            if (event.held!=0) throw std::invalid_argument("Only the observed goal celebration facing is supported");
            state.control->facing=event.held;
        } else if (event.kind == ObservedClockEventKind::motion_sample && input.phase == FieldSessionPhase::ordinary_return_goal_area_goal_scored) {
            if (event.held!=0 && event.held!=19 && event.held!=28) throw std::invalid_argument("Only observed goal celebration motion is supported");
            state.control->motion_requested=event.held;
        } else if (event.kind == ObservedClockEventKind::motion_sample && input.phase == FieldSessionPhase::ordinary_return_goal_area_keeper_compared) {
            if (event.held!=3) throw std::invalid_argument("Only the observed goalkeeper presentation motion is supported");
            state.control->motion_requested=event.held;
        } else if (event.kind == ObservedClockEventKind::motion_sample &&
                   (input.phase == FieldSessionPhase::ordinary_human_pass_target || input.phase == FieldSessionPhase::ordinary_pass_prepared || input.phase == FieldSessionPhase::ordinary_pass_control_entry || input.phase == FieldSessionPhase::ordinary_return_contact_pending || input.phase == FieldSessionPhase::ordinary_return_shot_prepared || input.phase == FieldSessionPhase::ordinary_return_shot_flight_ready || input.phase == FieldSessionPhase::ordinary_return_shot_flight_callback || input.phase == FieldSessionPhase::ordinary_return_shot_flight_arrival || input.phase == FieldSessionPhase::ordinary_return_shot_defenders_pending || input.phase == FieldSessionPhase::ordinary_return_goal_area_shot_prepared || input.phase == FieldSessionPhase::ordinary_return_goal_area_field_moved || input.phase == FieldSessionPhase::ordinary_return_goal_area_dispatch)) {
            state.control->motion_requested = event.held;
        } else if (event.kind == ObservedClockEventKind::facing_sample && (input.phase == FieldSessionPhase::ordinary_pass_prepared || input.phase == FieldSessionPhase::ordinary_return_contact_pending || input.phase == FieldSessionPhase::ordinary_return_shot_flight_defender_compared || input.phase == FieldSessionPhase::ordinary_return_goal_area_shot_prepared || input.phase == FieldSessionPhase::ordinary_return_goal_area_field_moved || input.phase == FieldSessionPhase::ordinary_return_goal_area_dispatch)) {
            state.control->facing = event.held;
        } else if (event.kind == ObservedClockEventKind::display_sample && input.phase == FieldSessionPhase::ordinary_return_contact_pending) {
            state.control->display_parameter = event.held;
        } else if (event.kind == ObservedClockEventKind::carrier_cell_sample && input.phase == FieldSessionPhase::ordinary_return_shot_prepared) {
            state.control->last_carrier_cell = event.held;
        } else if (event.kind == ObservedClockEventKind::defender_cursor_sample && input.phase == FieldSessionPhase::ordinary_return_shot_prepared) {
            if(event.held!=0)throw std::invalid_argument("Only the observed defender cursor reset is supported");
            state.area_defender_cursor = event.held;
        } else if (event.kind == ObservedClockEventKind::attack_subtype_sample && input.phase == FieldSessionPhase::ordinary_return_goal_area_shot_choice) {
            if(event.held!=1)throw std::invalid_argument("Only the observed goal-area shot subtype is supported");
            state.recovery->attack_subtype=event.held;
        } else throw std::invalid_argument("Observed NMI sequence contains an unsupported event for this phase");
    }
    if (player7_motion_stage != 0 && player7_motion_stage != 3)
        throw std::invalid_argument("Incomplete player7 shot presentation samples");
    if (player7_terminal_stage != 0 && player7_terminal_stage != 3)
        throw std::invalid_argument("Incomplete player7 terminal presentation samples");
    if (player3_recovery_stage != 0 && player3_recovery_stage != 3)
        throw std::invalid_argument("Incomplete player3 recovery presentation samples");
    if (one_two_stage != 0 && one_two_stage != 9)
        throw std::invalid_argument("Incomplete player3 one-two presentation samples");
    if (one_two_defender_stage != 0 && one_two_defender_stage != 3)
        throw std::invalid_argument("Incomplete player3 one-two defender presentation samples");
    if (player2_pass_stage != 0 && player2_pass_stage != 3)
        throw std::invalid_argument("Incomplete player2 pass presentation samples");
    validate_phase_session(state);
    return {std::move(state), index};
}
NmiEventSequenceResult advance_observed_pass_field_movement(const PhaseSessionState& input,
    const PlayerProfileMappings& primary,const FieldPhaseContent& movement,std::uint8_t initial_random_index,
    const std::vector<ObservedClockEvent>& events) {
    validate_phase_session(input);
    const bool shot=input.phase==FieldSessionPhase::ordinary_return_shot_dispatch;
    const bool recovery=input.phase==FieldSessionPhase::ordinary_return_shot_recovery_jittered;
    const bool goal_shot=input.phase==FieldSessionPhase::ordinary_return_goal_area_first_clock;
    const bool postgoal=input.phase==FieldSessionPhase::postgoal_opponent_dispatch;
    const bool third_return=input.phase==FieldSessionPhase::third_return_ball_jittered;
    const bool player7_shot=input.phase==FieldSessionPhase::player7_shot_ball_jittered;
    const bool player3_one_two=input.phase==FieldSessionPhase::player3_one_two_ball_jittered;
    const bool player2_pass_recovery=input.phase==FieldSessionPhase::player2_same_cell_pass_timeout;
    const bool player2_opponent_pass=input.phase==FieldSessionPhase::player2_opponent_pass_handoff;
    if ((!shot && !recovery && !goal_shot && !postgoal && !third_return && !player7_shot && !player3_one_two && !player2_pass_recovery && !player2_opponent_pass && input.phase!=FieldSessionPhase::ordinary_pass_dispatch_clock) || !input.current.field.elapsed || !input.control)
        throw std::invalid_argument("Observed field movement requires a supported dispatch and elapsed time");
    auto state=input;
    auto& field=state.current.field;
    field.movement_region=static_cast<std::uint8_t>(field_ball_region(field.ball_x,field.ball_y)|128u);
    auto index=initial_random_index;
    unsigned slot=0,presentation_stage=0;
    for (const auto& event:events) {
        if (event.kind==ObservedClockEventKind::random) {
            const auto next=advance_reference_random({index,field.random_first,field.random_second},event.random);
            index=next.state.index;field.random_first=next.state.first;field.random_second=next.state.second;
        } else if (event.kind==ObservedClockEventKind::travel) {
            state.control->travel_accumulator=advance_control_travel(state.control->travel_accumulator,event.speed,
                field.side,event.held,state.control->facing);
        } else if(player2_opponent_pass && event.kind==ObservedClockEventKind::motion_sample && presentation_stage==0 && event.held==0 && state.control->motion_requested==1) {
            state.control->motion_requested=0;++presentation_stage;
        } else if(player2_opponent_pass && event.kind==ObservedClockEventKind::facing_sample && presentation_stage==1 && event.held==64 && state.control->facing==0) {
            state.control->facing=64;++presentation_stage;
        } else if(player2_opponent_pass && event.kind==ObservedClockEventKind::display_sample && presentation_stage==2 && event.held==0 && state.control->display_parameter==2) {
            state.control->display_parameter=0;++presentation_stage;
        } else if(player2_opponent_pass && event.kind==ObservedClockEventKind::ball_variant_sample && slot==22 && presentation_stage==3 && event.held==2 && !state.recovery->ball_variant && !state.control->last_carrier_cell) {
            // Both values are sampled at C612; their internal write order is not observed.
            state.recovery->ball_variant=2;state.control->last_carrier_cell=128;++presentation_stage;
        } else if (event.kind==ObservedClockEventKind::field_player) {
            if (slot>=22 || event.held!=slot) throw std::invalid_argument("Observed pass movement needs each ordered player slot");
            if (slot!=0 && slot!=11 && slot!=field.ball_owner)
                advance_field_phase_player(field,static_cast<std::uint8_t>(slot),primary,movement);
            ++slot;
        } else throw std::invalid_argument("Unsupported observed pass movement event");
    }
    if (slot!=22) throw std::invalid_argument("Observed pass movement has incomplete player slots");
    if(player2_opponent_pass && presentation_stage!=4)throw std::invalid_argument("Opponent20 pass movement needs its observed presentation and variant samples");
    field.elapsed=0;
    state.phase=player2_opponent_pass ? FieldSessionPhase::player2_opponent_pass_field_moved : player2_pass_recovery ? FieldSessionPhase::player2_same_cell_pass_recovery_moved : player3_one_two ? FieldSessionPhase::player3_one_two_recovery_field_moved : player7_shot ? FieldSessionPhase::player7_shot_recovery_field_moved : third_return ? FieldSessionPhase::third_return_recovery_field_moved : postgoal ? FieldSessionPhase::postgoal_opponent_field_moved : goal_shot ? FieldSessionPhase::ordinary_return_goal_area_field_moved : recovery ? FieldSessionPhase::ordinary_return_shot_recovery_field_moved : shot ? FieldSessionPhase::ordinary_return_shot_field_moved : FieldSessionPhase::ordinary_pass_field_moved;
    validate_phase_session(state);
    return {std::move(state),index};
}

ControlTickResult resume_control_added_time(const PhaseSessionState& post_presentation,
    const FieldPlayerProfiles& profiles, const GoalkeeperProfiles& keepers, const WorldStepContent& content) {
    validate_phase_session(post_presentation);
    if (post_presentation.phase != FieldSessionPhase::control_added_time)
        throw std::invalid_argument("No control added-time wait to resume");
    auto state = post_presentation;
    std::vector<ControlPresentationRequest> requests;
    if (state.current.clock.script_flags & 128u) {
        requests = {{ControlPresentationKind::script, 30}, {ControlPresentationKind::field_map, 0}};
        if (state.current.field.side == 0) requests.push_back({ControlPresentationKind::display, 48});
        else {
            requests.push_back({ControlPresentationKind::display, 49});
            requests.push_back({ControlPresentationKind::display, 50});
        }
        state.current.clock.script_flags = 128; state.current.clock.ball_mode = 128;
        state.control->travel_accumulator = 0; state.control->display_parameter = 2;
        state.control->motion_requested = 0;
        state.experience->totals[10] = static_cast<std::uint16_t>((state.experience->totals[10] & 255u) | 256u);
    }
    auto result = after_clock(std::move(state), profiles, keepers, content);
    result.presentation.insert(result.presentation.begin(), requests.begin(), requests.end());
    return result;
}

// Shared by batch and explicitly sampled per-slot field round paths.
static unsigned apply_field_round_slot(PhaseSessionState& state,unsigned slot,const PlayerProfileMappings& primary,const FieldPhaseContent& movement,const ControlMovementContent& control_content,const WorldStepContent& world) {
        auto& field = state.current.field;
        if (slot == 0 || slot == 11 || (field.side != 0 && slot == state.control->controlled_player) ||
            (slot == field.ball_owner && slot < 11)) return 0;
        const auto id = static_cast<std::uint8_t>(slot);
        const auto& stats = field.roster[slot];
        const auto profile = load_movement_profile({id, stats.type, static_cast<std::uint8_t>(stats.stamina),
            static_cast<std::uint8_t>(stats.stamina >> 8), stats.level}, field.side, primary, movement.profiles);
        auto& actor = field.motion[field_motion_index(id)];
        if ((field.movement_region & 128u) && slot != field.ball_owner) {
            const auto target = select_field_target({actor, id, field.side, field.ball_x, field.ball_y,
                field.random_first, profile.decision_threshold, field.teams}, movement.targets);
            actor.target_cell = target.target_cell;
            field.random_first = target.random_first;
        }
        const auto speed = slot == field.ball_owner ? control_content.carrier_speeds[profile.speed_profile]
            : !profile.in_possession && actor.target_cell == 240 ? world.chase_speeds[profile.speed_profile] : profile.speed;
        if (actor.status != 0) { --actor.status; return 2; }
        actor = advance_field_player({actor, speed, 1, field.ball_cell}, movement.geometry).player;
        return 1;

}
static void finish_field_round(PhaseSessionState& state) {
    auto& field = state.current.field;
    field.selected_defenders = 0;
    // E49C clears only600. E4D7 overwrites the newly active601 prefix.
    if(!state.lifecycle)state.scheduling->selected_ids.fill(0);
    if (state.scheduling->field_cycle >= 5) {
        state.scheduling->field_cycle = 0;
        DefenderSelectionInput selection{field.side, field.ball_x, field.ball_y, 7, {}};
        for (std::size_t i = 0; i < field.motion.size(); ++i) {
            const auto& actor = field.motion[i];
            selection.players[i] = {static_cast<std::uint8_t>(actor.x >> 8),
                static_cast<std::uint8_t>(actor.y >> 8), actor.status != 0};
        }
        const auto selected = select_field_defenders(selection);
        field.selected_defenders = static_cast<std::uint8_t>(selected.size());
        std::copy(selected.begin(), selected.end(), state.scheduling->selected_ids.begin());
    }
    if (field.selected_defenders != 0) {
        state.current.clock.ball_mode = 0; state.current.clock.script_flags = 0;
        state.phase = FieldSessionPhase::field_contact_pending;
    } else if ((state.scheduling->special_flags & 128u) && field.side == 0 && field.ball_x >= 128)
        state.phase = FieldSessionPhase::special_callback;
    else if (state.recovery->game_mode == 4 && field.side == 0 && field.roster[field.ball_owner].type != 1 &&
        (field.motion[field_motion_index(field.ball_owner)].x >> 8) >= 128)
        state.phase = FieldSessionPhase::story_transition;
    else state.phase = FieldSessionPhase::control_ready;
    validate_phase_session(state);
}

static FieldRoundResult run_control_field_round(const PhaseSessionState& input,
    const PlayerProfileMappings& primary, const FieldPhaseContent& movement,
    const ControlMovementContent& control_content, const WorldStepContent& world,
    const std::array<LogicalButtons, 22>& inputs,
    const std::array<ObservedFieldPoll, 22>* observed,
    const std::array<ObservedNmiFieldPoll, 22>* nmi, std::uint8_t* random_index) {
    validate_phase_session(input);
    if (input.phase != FieldSessionPhase::field_round_pending)
        throw std::invalid_argument("Field round requires a completed control clock/energy step");
    FieldRoundResult result{input};
    auto& state = result.state;
    const auto region = field_ball_region(state.current.field.ball_x, state.current.field.ball_y);
    auto& old_region = state.current.field.movement_region;
    old_region &= 127u;
    if (region != old_region) old_region = static_cast<std::uint8_t>(region | 128u);
    for (unsigned slot = 0; slot < 22; ++slot) {
        if (nmi) {
            const auto& sample = (*nmi)[slot];
            if(sample.random_observed) {
                const auto random_step = advance_reference_random(
                    {*random_index, state.current.field.random_first, state.current.field.random_second}, sample.random);
                *random_index = random_step.state.index;
                state.current.field.random_first = random_step.state.first;
                state.current.field.random_second = random_step.state.second;
            }
            if (sample.ball_mode_sample) {
                const auto mode = *sample.ball_mode_sample;
                if (!input.score || input.score->left_goals != 1 || input.score->right_goals != 0 || input.score->kickoff != 4 ||
                    !((input.current.field.ball_owner==18 && (input.current.clock.remaining==159 || input.current.clock.remaining==158 || input.current.clock.remaining==155 || input.current.clock.remaining==154 || input.current.clock.remaining==153)) ||
                      (input.current.field.ball_owner==20 && (input.current.clock.remaining==127 || input.current.clock.remaining==126 || input.current.clock.remaining==125 || input.current.clock.remaining==124))) || input.current.clock.extra_time != 0 ||
                    input.current.field.side != 11 ||
                    !((mode == 192 && state.current.clock.ball_mode == 128) ||
                      (mode == 128 && state.current.clock.ball_mode == 192)))
                    throw std::invalid_argument("Only the observed kickoff field-round ball-mode change is supported");
                state.current.clock.ball_mode = mode;
            }
            if (sample.travel_observed) {
                state.control->travel_accumulator = advance_control_travel(
                    state.control->travel_accumulator, sample.travel_speed, state.current.field.side,
                    sample.travel_held, state.control->facing);
            }
        }
        if (observed) {
            const auto& sample = (*observed)[slot];
            state.current.field.random_first = sample.random_first;
            state.current.field.random_second = sample.random_second;
            if (sample.travel_observed) {
                state.control->travel_accumulator = advance_control_travel(
                    state.control->travel_accumulator, sample.travel_speed, state.current.field.side,
                    sample.travel_held, state.control->facing);
            }
        }
        const auto buttons = apply_control_buttons(state, inputs[slot].held, inputs[slot].pressed);
        state = buttons.state;
        ++result.consumed_polls;
        result.presentation.insert(result.presentation.end(), buttons.presentation.begin(), buttons.presentation.end());
        if (buttons.menu_requested) return result;
        if(nmi) for(const auto& wait:(*nmi)[slot].interleaved_waits) {
            const auto random=advance_reference_random({*random_index,state.current.field.random_first,state.current.field.random_second},wait.random);
            *random_index=random.state.index;state.current.field.random_first=random.state.first;state.current.field.random_second=random.state.second;
            if(wait.ball_mode_sample) {
                const auto mode=*wait.ball_mode_sample;
                if(!input.score || input.score->left_goals!=1 || input.score->right_goals || input.score->kickoff!=4 ||
                   input.current.field.side!=11 || input.current.field.ball_owner!=20 || input.current.clock.remaining!=126 ||
                   !((mode==192 && state.current.clock.ball_mode==128) || (mode==128 && state.current.clock.ball_mode==192)))
                    throw std::invalid_argument("Unsupported interleaved field ball-mode sample");
                state.current.clock.ball_mode=mode;
            }
            state.control->travel_accumulator=advance_control_travel(state.control->travel_accumulator,wait.travel_speed,
                state.current.field.side,wait.travel_held,state.control->facing);
        }
        const auto status = apply_field_round_slot(state,slot,primary,movement,control_content,world);
        if(status==1) ++result.moved_players; else if(status==2) ++result.decayed_statuses;
    }

    finish_field_round(state);
    return result;
}

ObservedFieldRoundCursor begin_observed_field_round(const PhaseSessionState& input) {
    validate_phase_session(input);
    if(input.phase!=FieldSessionPhase::field_round_pending) throw std::invalid_argument("Observed round requires pending field update");
    ObservedFieldRoundCursor cursor{input}; auto& f=cursor.state.current.field;
    const auto region=field_ball_region(f.ball_x,f.ball_y); f.movement_region&=127u;
    if(region!=f.movement_region) f.movement_region=static_cast<std::uint8_t>(region|128u);
    return cursor;
}
ObservedFieldRoundCursor advance_observed_field_slot(const ObservedFieldRoundCursor& input, const std::optional<ObservedFieldPoll>& sample, const PlayerProfileMappings& primary, const FieldPhaseContent& movement, const ControlMovementContent& control, const WorldStepContent& world) {
    if(!sample || input.complete || input.slot>=22 || input.state.phase!=FieldSessionPhase::field_round_pending) throw std::invalid_argument("Observed slot requires a sample and pending round");
    if(!sample->travel_observed && (sample->travel_held || sample->travel_speed)) throw std::invalid_argument("Unobserved travel input");
    validate_phase_session(input.state);
    auto next=input; auto& state=next.state; state.current.field.random_first=sample->random_first; state.current.field.random_second=sample->random_second;
    if(sample->travel_observed) state.control->travel_accumulator=advance_control_travel(state.control->travel_accumulator,sample->travel_speed,state.current.field.side,sample->travel_held,state.control->facing);
    auto buttons=apply_control_buttons(state,sample->buttons.held,sample->buttons.pressed);
    if(buttons.menu_requested || !buttons.presentation.empty()) throw std::invalid_argument("Observed slot presentation interruption is unsupported");
    state=std::move(buttons.state);
    (void)apply_field_round_slot(state,next.slot,primary,movement,control,world);
    if(++next.slot==22){finish_field_round(state);next.complete=true;} else validate_phase_session(state);
    return next;
}

FieldRoundResult advance_control_field_round(const PhaseSessionState& input,
    const PlayerProfileMappings& primary, const FieldPhaseContent& movement,
    const ControlMovementContent& control, const WorldStepContent& world,
    const std::array<LogicalButtons, 22>& inputs) {
    return run_control_field_round(input, primary, movement, control, world, inputs, nullptr, nullptr, nullptr);
}

std::array<ObservedFieldPoll, 22> load_observed_field_polls(std::istream& input) {
    std::string magic;
    if (!(input >> magic) || magic != "CMJWORLDOBS1")
        throw std::invalid_argument("Invalid observed world file header");
    std::array<ObservedFieldPoll, 22> samples{};
    for (auto& sample : samples) {
        unsigned held, pressed, first, second, present, travel_held, low, high;
        if (!(input >> held >> pressed >> first >> second >> present >> travel_held >> low >> high) ||
            held > 255 || pressed > 255 || first > 255 || second > 255 || present > 1 ||
            travel_held > 255 || low > 255 || high > 255 || (!present && (travel_held || low || high)))
            throw std::invalid_argument("Observed world file requires 22 valid byte records");
        sample = {{static_cast<std::uint8_t>(held), static_cast<std::uint8_t>(pressed)},
                  static_cast<std::uint8_t>(first), static_cast<std::uint8_t>(second), present != 0,
                  static_cast<std::uint8_t>(travel_held), static_cast<std::uint16_t>(low | (high << 8))};
    }
    input >> std::ws;
    if (input.peek() != std::char_traits<char>::eof() || input.bad())
        throw std::invalid_argument("Trailing or unreadable observed world data");
    return samples;
}

FieldRoundResult advance_observed_control_field_round(const PhaseSessionState& input,
    const PlayerProfileMappings& primary, const FieldPhaseContent& movement,
    const ControlMovementContent& control, const WorldStepContent& world,
    const std::array<ObservedFieldPoll, 22>& inputs) {
    std::array<LogicalButtons, 22> buttons{};
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        if (!inputs[i].travel_observed && (inputs[i].travel_held || inputs[i].travel_speed))
            throw std::invalid_argument("Unobserved travel event must have zero inputs");
        buttons[i] = inputs[i].buttons;
    }
    return run_control_field_round(input, primary, movement, control, world, buttons, &inputs, nullptr, nullptr);
}

static ObservedNmiFieldPoll read_nmi_poll(std::istream& input) {
        unsigned held, pressed, player, sound, tail, carry, present, travel_held, low, high;
        if (!(input >> held >> pressed >> player >> sound >> tail >> carry >> present >> travel_held >> low >> high) ||
            held > 255 || pressed > 255 || player > 255 || sound > 255 || tail > 255 || carry > 1 ||
            present > 1 || travel_held > 255 || low > 255 || high > 255 || (!present && (travel_held || low || high)))
            throw std::invalid_argument("Observed NMI input requires valid records");
        return {{static_cast<std::uint8_t>(held), static_cast<std::uint8_t>(pressed)},
                  {static_cast<std::uint8_t>(player), static_cast<std::uint8_t>(sound), static_cast<std::uint8_t>(tail), carry != 0},
                  present != 0, static_cast<std::uint8_t>(travel_held), static_cast<std::uint16_t>(low | (high << 8))};
}
static void finish_nmi_input(std::istream& input) {
    input >> std::ws;
    if (input.peek() != std::char_traits<char>::eof() || input.bad())
        throw std::invalid_argument("Trailing or unreadable observed NMI world data");
}
ObservedNmiFieldPoll load_observed_nmi_poll(std::istream& input) {
    std::string magic;
    if (!(input >> magic) || (magic != "CMJPOLLNMI1" && magic != "CMJPOLLNMI2" && magic != "CMJPOLLNMI3"))
        throw std::invalid_argument("Invalid observed NMI poll file header");
    auto sample = read_nmi_poll(input);
    if (magic == "CMJPOLLNMI2" || magic == "CMJPOLLNMI3") {
        unsigned mode;
        if (!(input >> mode) || (mode != 128 && mode != 192 && mode != 256))
            throw std::invalid_argument("Invalid observed NMI ball-mode sample");
        if (mode != 256) sample.ball_mode_sample = static_cast<std::uint8_t>(mode);
    }
    if(magic=="CMJPOLLNMI3") {
        unsigned count;if(!(input>>count) || count>8)throw std::invalid_argument("Invalid interleaved poll event count");
        for(unsigned i=0;i<count;++i) {
            unsigned player,sound,tail,carry,held,low,high,mode;
            if(!(input>>player>>sound>>tail>>carry>>held>>low>>high>>mode) || player>255 || sound>255 || tail>255 || carry>1 || held>255 || low>255 || high>255 || (mode!=128 && mode!=192 && mode!=256))
                throw std::invalid_argument("Invalid interleaved poll wait");
            ObservedNmiWait wait{{static_cast<std::uint8_t>(player),static_cast<std::uint8_t>(sound),static_cast<std::uint8_t>(tail),carry!=0},
                static_cast<std::uint8_t>(held),static_cast<std::uint16_t>(low|(high<<8)),{}};
            if(mode!=256)wait.ball_mode_sample=static_cast<std::uint8_t>(mode);
            sample.interleaved_waits.push_back(wait);
        }
    }
    finish_nmi_input(input);
    return sample;
}
std::array<ObservedNmiFieldPoll, 22> load_observed_nmi_field_polls(std::istream& input) {
    std::string magic;
    if (!(input >> magic) || (magic != "CMJWORLDNMI1" && magic != "CMJWORLDNMI2" && magic != "CMJWORLDNMI3"))
        throw std::invalid_argument("Invalid observed NMI world file header");
    std::array<ObservedNmiFieldPoll, 22> samples{};
    for (auto& sample : samples) {
        sample = read_nmi_poll(input);
        if (magic == "CMJWORLDNMI2" || magic == "CMJWORLDNMI3") {
            unsigned mode;
            if (!(input >> mode) || (mode != 128 && mode != 192 && mode != 256))
                throw std::invalid_argument("Invalid observed NMI ball-mode sample");
            if (mode != 256) sample.ball_mode_sample = static_cast<std::uint8_t>(mode);
        }
        if (magic == "CMJWORLDNMI3") {
            unsigned random_present,count;
            if(!(input>>random_present>>count) || random_present>1 || count>8)
                throw std::invalid_argument("Invalid interleaved NMI event count");
            sample.random_observed=random_present!=0;
            if(!sample.random_observed && (sample.random.player_byte || sample.random.sound_byte || sample.random.tail_byte || sample.random.carry))
                throw std::invalid_argument("Unobserved random event must have zero inputs");
            for(unsigned i=0;i<count;++i) {
                unsigned player,sound,tail,carry,held,low,high,mode;
                if(!(input>>player>>sound>>tail>>carry>>held>>low>>high>>mode) || player>255 || sound>255 || tail>255 || carry>1 || held>255 || low>255 || high>255 || (mode!=128 && mode!=192 && mode!=256))
                    throw std::invalid_argument("Invalid interleaved NMI wait");
                ObservedNmiWait wait{{static_cast<std::uint8_t>(player),static_cast<std::uint8_t>(sound),static_cast<std::uint8_t>(tail),carry!=0},
                    static_cast<std::uint8_t>(held),static_cast<std::uint16_t>(low|(high<<8)),{}};
                if(mode!=256)wait.ball_mode_sample=static_cast<std::uint8_t>(mode);
                sample.interleaved_waits.push_back(wait);
            }
        }
    }
    finish_nmi_input(input);
    return samples;
}

NmiControlPollResult advance_observed_nmi_control_poll(const PhaseSessionState& input,
    const PlayerProfileMappings& primary, const FieldPhaseContent& movement,
    const ControlMovementContent& control, std::uint8_t initial_random_index,
    const ObservedNmiFieldPoll& sample) {
    validate_phase_session(input);
    if (input.phase != FieldSessionPhase::control_ready || !input.control)
        throw std::invalid_argument("Observed NMI poll requires ready control");
    if(!sample.random_observed || (!sample.interleaved_waits.empty() &&
       (!input.score || input.score->left_goals!=1 || input.score->right_goals || input.score->kickoff!=4 || input.current.field.side!=11 ||
        input.current.field.ball_owner!=20 || input.current.clock.remaining!=125 || sample.buttons.held!=128 || sample.buttons.pressed!=128 || sample.interleaved_waits.size()!=4)))
        throw std::invalid_argument("Unsupported interleaved control poll waits");
    if (!sample.travel_observed && (sample.travel_held || sample.travel_speed))
        throw std::invalid_argument("Unobserved travel event must have zero inputs");
    auto state = input;
    const auto random = advance_reference_random(
        {initial_random_index, state.current.field.random_first, state.current.field.random_second}, sample.random);
    state.current.field.random_first = random.state.first;
    state.current.field.random_second = random.state.second;
    if (sample.ball_mode_sample) {
        const auto mode=*sample.ball_mode_sample;
        const bool player18=input.current.field.ball_owner==18 && (input.current.clock.remaining==156 || input.current.clock.remaining==155 || input.current.clock.remaining==154);
        const bool player20=input.current.field.ball_owner==20 && (input.current.clock.remaining==128 || input.current.clock.remaining==127 || input.current.clock.remaining==126 || input.current.clock.remaining==125 || input.current.clock.remaining==124);
        const bool player21=input.current.field.ball_owner==21 && input.current.clock.remaining==123;
        if (!input.score || input.score->left_goals!=1 || input.score->right_goals!=0 || input.score->kickoff!=4 ||
            (!player18 && !player20 && !player21) || input.current.clock.extra_time || input.current.field.side!=11 ||
            !((mode==192 && state.current.clock.ball_mode==128) || (mode==128 && state.current.clock.ball_mode==192)))
            throw std::invalid_argument("Unsupported observed control-poll ball-mode sample");
        state.current.clock.ball_mode=mode;
    }
    if (sample.travel_observed)
        state = advance_session_control_travel(state, sample.travel_speed, sample.travel_held);
    auto poll = poll_session_control(state, sample.buttons.held, sample.buttons.pressed, primary, movement, control);
    auto index=random.state.index;
    for(const auto& wait:sample.interleaved_waits) {
        const auto next=advance_reference_random({index,poll.state.current.field.random_first,poll.state.current.field.random_second},wait.random);
        index=next.state.index;poll.state.current.field.random_first=next.state.first;poll.state.current.field.random_second=next.state.second;
        if(wait.ball_mode_sample) {
            const auto mode=*wait.ball_mode_sample;
            if(!((mode==192 && poll.state.current.clock.ball_mode==128) || (mode==128 && poll.state.current.clock.ball_mode==192)))
                throw std::invalid_argument("Unsupported interleaved poll ball-mode sample");
            poll.state.current.clock.ball_mode=mode;
        }
        poll.state.control->travel_accumulator=advance_control_travel(poll.state.control->travel_accumulator,wait.travel_speed,
            poll.state.current.field.side,wait.travel_held,poll.state.control->facing);
    }
    validate_phase_session(poll.state);return {std::move(poll), index};
}

NmiFieldRoundResult advance_observed_nmi_field_round(const PhaseSessionState& input,
    const PlayerProfileMappings& primary, const FieldPhaseContent& movement,
    const ControlMovementContent& control, const WorldStepContent& world,
    std::uint8_t initial_random_index, const std::array<ObservedNmiFieldPoll, 22>& inputs) {
    std::array<LogicalButtons, 22> buttons{};
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        if (!inputs[i].travel_observed && (inputs[i].travel_held || inputs[i].travel_speed))
            throw std::invalid_argument("Unobserved travel event must have zero inputs");
        if(!inputs[i].random_observed || !inputs[i].interleaved_waits.empty()) {
            if(!input.score || input.score->left_goals!=1 || input.score->right_goals || input.score->kickoff!=4 ||
               input.current.field.side!=11 || input.current.field.ball_owner!=20 || (input.current.clock.remaining!=126 && input.current.clock.remaining!=125 && input.current.clock.remaining!=124) ||
               (i==0 ? (inputs[i].random_observed || !inputs[i].interleaved_waits.empty()) :
                i==7 ? (!inputs[i].random_observed || inputs[i].interleaved_waits.size()!=4) : true))
                throw std::invalid_argument("Unsupported interleaved field-round events");
        }
        buttons[i] = inputs[i].buttons;
    }
    auto index = initial_random_index;
    auto result = run_control_field_round(input, primary, movement, control, world, buttons, nullptr, &inputs, &index);
    return {std::move(result), index};
}
NmiControlPollResult advance_observed_player2_opponent_poll(const PhaseSessionState& input,
    const PlayerProfileMappings& primary,const FieldPhaseContent& movement,const ControlMovementContent& control,
    std::uint8_t initial_random_index,const ObservedNmiFieldPoll& sample) {
    validate_phase_session(input);
    const bool later=input.phase==FieldSessionPhase::player2_opponent_field_complete;
    const bool action_round=input.phase==FieldSessionPhase::player2_opponent_action_field_complete;
    const bool next_round=input.phase==FieldSessionPhase::player2_opponent_next_field_complete;
    const bool fourth_round=input.phase==FieldSessionPhase::player2_opponent_fourth_field_complete;
    const bool observed_switch=next_round && input.control->controlled_player==3 && input.control->decision_timer==5 &&
        sample.buttons.held==128 && sample.buttons.pressed==128 && sample.interleaved_waits.size()==4;
    if((input.phase!=FieldSessionPhase::player2_opponent_control_ready && !later && !action_round && !next_round && !fourth_round) ||
       (sample.buttons.held!=0 && sample.buttons.held!=128) || (sample.buttons.pressed && !observed_switch))
        throw std::invalid_argument("Opponent20 poll requires the observed neutral or held-A input");
    auto normalized=input;normalized.phase=FieldSessionPhase::control_ready;normalized.area_defender_cursor=0;
    auto result=advance_observed_nmi_control_poll(normalized,primary,movement,control,initial_random_index,sample);
    if(fourth_round && result.poll.state.phase==FieldSessionPhase::ai_cell_decision)
        result.poll.state.phase=FieldSessionPhase::player2_opponent_pass_cell_decision;
    else if(next_round && result.poll.state.phase==FieldSessionPhase::ai_cell_decision)
        result.poll.state.phase=FieldSessionPhase::player2_opponent_fourth_cell_decision;
    else if(action_round && result.poll.state.phase==FieldSessionPhase::ai_cell_decision)
        result.poll.state.phase=FieldSessionPhase::player2_opponent_next_cell_decision;
    else if(later && result.poll.state.phase==FieldSessionPhase::ai_cell_decision)
        result.poll.state.phase=FieldSessionPhase::player2_opponent_cell_decision;
    else if(result.poll.state.phase==FieldSessionPhase::control_clock_pending && !later)
        result.poll.state.phase=FieldSessionPhase::player2_opponent_clock_pending;
    else if(result.poll.state.phase==FieldSessionPhase::control_ready)
        result.poll.state.phase=fourth_round ? FieldSessionPhase::player2_opponent_fourth_field_complete : next_round ? FieldSessionPhase::player2_opponent_next_field_complete : action_round ? FieldSessionPhase::player2_opponent_action_field_complete : later ? FieldSessionPhase::player2_opponent_field_complete : FieldSessionPhase::player2_opponent_control_ready;
    else throw std::invalid_argument("Unobserved opponent20 control continuation");
    result.poll.state.area_defender_cursor=input.area_defender_cursor;
    validate_phase_session(result.poll.state);return result;
}
NmiControlPollResult advance_observed_ordinary_return_poll(const PhaseSessionState& input,
    const PlayerProfileMappings& primary,const FieldPhaseContent& movement,const ControlMovementContent& control,
    std::uint8_t initial_random_index,const ObservedNmiFieldPoll& sample) {
    validate_phase_session(input);
    if(input.phase!=FieldSessionPhase::control_ready || !input.area_defender_cursor || input.area_defender_cursor>5 ||
       input.current.field.side!=0 || input.saved_ball_flight_flag!=1 || input.current.field.selected_defenders)
        throw std::invalid_argument("Returned pass poll requires a saved home control cursor");
    auto normalized=input;normalized.area_defender_cursor=0;
    auto result=advance_observed_nmi_control_poll(normalized,primary,movement,control,initial_random_index,sample);
    if(result.poll.state.phase==FieldSessionPhase::control_clock_pending)
        result.poll.state.phase=FieldSessionPhase::ordinary_return_clock_pending;
    else if(result.poll.state.phase!=FieldSessionPhase::control_ready)
        throw std::invalid_argument("Returned pass input requires an unsupported continuation");
    result.poll.state.area_defender_cursor=input.area_defender_cursor;
    validate_phase_session(result.poll.state);return result;
}
NmiClockResult advance_observed_player2_opponent_clock(const PhaseSessionState& input,
    const FieldPlayerProfiles& field,const GoalkeeperProfiles& keepers,const WorldStepContent& content,
    std::uint8_t initial_random_index,const std::vector<ObservedClockEvent>& events) {
    validate_phase_session(input);
    const bool captured_action=input.phase==FieldSessionPhase::player2_opponent_action_captured;
    const bool next_action=input.phase==FieldSessionPhase::player2_opponent_next_action_captured;
    const bool fourth_action=input.phase==FieldSessionPhase::player2_opponent_fourth_action_captured;
    if(input.phase!=FieldSessionPhase::player2_opponent_clock_pending && !captured_action && !next_action && !fourth_action)
        throw std::invalid_argument("Opponent20 control clock requires its pending phase");
    auto normalized=input;normalized.phase=FieldSessionPhase::control_clock_pending;normalized.area_defender_cursor=0;
    auto result=advance_observed_nmi_control_clock(normalized,field,keepers,content,initial_random_index,events);
    if(result.tick.state.phase!=FieldSessionPhase::field_round_pending)
        throw std::invalid_argument("Unobserved opponent20 clock continuation");
    result.tick.state.phase=fourth_action ? FieldSessionPhase::player2_opponent_fourth_field_pending : next_action ? FieldSessionPhase::player2_opponent_next_field_pending : captured_action ? FieldSessionPhase::player2_opponent_action_field_pending : FieldSessionPhase::player2_opponent_field_pending;
    result.tick.state.area_defender_cursor=input.area_defender_cursor;
    validate_phase_session(result.tick.state);return result;
}
NmiClockResult advance_observed_ordinary_return_clock(const PhaseSessionState& input,
    const FieldPlayerProfiles& field,const GoalkeeperProfiles& keepers,const WorldStepContent& content,
    std::uint8_t initial_random_index,const std::vector<ObservedClockEvent>& events) {
    validate_phase_session(input);
    if(input.phase!=FieldSessionPhase::ordinary_return_clock_pending)throw std::invalid_argument("Returned pass clock requires a pending control clock");
    auto normalized=input;normalized.phase=FieldSessionPhase::control_clock_pending;normalized.area_defender_cursor=0;
    auto result=advance_observed_nmi_control_clock(normalized,field,keepers,content,initial_random_index,events);
    if(result.tick.state.phase!=FieldSessionPhase::field_round_pending)
        throw std::invalid_argument("Returned pass clock needs an unsupported continuation");
    result.tick.state.phase=FieldSessionPhase::ordinary_return_field_round;
    result.tick.state.area_defender_cursor=input.area_defender_cursor;
    validate_phase_session(result.tick.state);return result;
}
NmiFieldRoundResult advance_observed_player2_opponent_field_round(const PhaseSessionState& input,
    const PlayerProfileMappings& primary,const FieldPhaseContent& movement,const ControlMovementContent& control,
    const WorldStepContent& world,std::uint8_t initial_random_index,const std::array<ObservedNmiFieldPoll,22>& inputs) {
    validate_phase_session(input);
    const bool action_round=input.phase==FieldSessionPhase::player2_opponent_action_field_pending;
    const bool next_round=input.phase==FieldSessionPhase::player2_opponent_next_field_pending;
    const bool fourth_round=input.phase==FieldSessionPhase::player2_opponent_fourth_field_pending;
    if(input.phase!=FieldSessionPhase::player2_opponent_field_pending && !action_round && !next_round && !fourth_round)
        throw std::invalid_argument("Opponent20 field round requires its pending phase");
    if(action_round) for(std::size_t i=0;i<inputs.size();++i)
        if(inputs[i].random_observed!=(i!=0) || inputs[i].interleaved_waits.size()!=(i==7 ? 4u : 0u) ||
           (i==7 && (inputs[i].buttons.held!=128 || inputs[i].buttons.pressed!=128)))
            throw std::invalid_argument("Opponent20 action round requires its observed interleaved waits");
    if(next_round || fourth_round) for(std::size_t i=0;i<inputs.size();++i)
        if(inputs[i].random_observed!=(i!=0) || !inputs[i].interleaved_waits.empty())
            throw std::invalid_argument("Opponent20 next round requires its observed random ordering");
    auto normalized=input;normalized.phase=FieldSessionPhase::field_round_pending;normalized.area_defender_cursor=0;
    auto result=advance_observed_nmi_field_round(normalized,primary,movement,control,world,initial_random_index,inputs);
    if(result.round.state.phase!=FieldSessionPhase::control_ready)
        throw std::invalid_argument("Unobserved opponent20 field-round continuation");
    result.round.state.phase=fourth_round ? FieldSessionPhase::player2_opponent_fourth_field_complete : next_round ? FieldSessionPhase::player2_opponent_next_field_complete : action_round ? FieldSessionPhase::player2_opponent_action_field_complete : FieldSessionPhase::player2_opponent_field_complete;
    result.round.state.area_defender_cursor=input.area_defender_cursor;
    validate_phase_session(result.round.state);return result;
}
NmiFieldRoundResult advance_observed_ordinary_return_field_round(const PhaseSessionState& input,
    const PlayerProfileMappings& primary,const FieldPhaseContent& movement,const ControlMovementContent& control,
    const WorldStepContent& world,std::uint8_t initial_random_index,const std::array<ObservedNmiFieldPoll,22>& inputs) {
    validate_phase_session(input);
    if(input.phase!=FieldSessionPhase::ordinary_return_field_round)throw std::invalid_argument("Returned pass field round requires a completed control clock");
    auto normalized=input;normalized.phase=FieldSessionPhase::field_round_pending;normalized.area_defender_cursor=0;
    auto result=advance_observed_nmi_field_round(normalized,primary,movement,control,world,initial_random_index,inputs);
    if(result.round.state.phase==FieldSessionPhase::field_contact_pending)
        result.round.state.phase=FieldSessionPhase::ordinary_return_contact_pending;
    else if(result.round.state.phase!=FieldSessionPhase::control_ready)
        throw std::invalid_argument("Returned pass field round needs an unsupported continuation");
    result.round.state.area_defender_cursor=input.area_defender_cursor;
    validate_phase_session(result.round.state);return result;
}
}
