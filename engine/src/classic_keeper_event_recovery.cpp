#include "captain/classic_keeper_event_recovery.hpp"
#include "captain/classic_area_menu_session.hpp"
#include "captain/classic_away_area_menu_session.hpp"
#include "captain/classic_campaign_session.hpp"
#include "captain/defender_selection.hpp"
#include <stdexcept>
#include <utility>

namespace captain {
namespace {
using Phase=FieldSessionPhase;
[[noreturn]] void invalid() {throw std::invalid_argument("Invalid saved classic keeper event recovery");}
std::uint8_t intent(const PhaseSessionState& s,unsigned cursor) {
    return (cursor<4u && s.area_defense)?s.area_defense->actions[cursor]:s.human_defense_choices->actions[cursor];
}
void retire_prepared_strength(PhaseSessionState& s) {
    if(!s.special_move_context)return;
    auto& c=*s.special_move_context;c.prepared_strength32.reset();
    if(!has_special_move_context_data(c))s.special_move_context.reset();
}
void aliases(const PhaseSessionState& s) {
    if(s.area_defense && s.human_defense_choices)for(unsigned n=0;n<4;++n)
        if(s.area_defense->actions[n]!=s.human_defense_choices->actions[n] ||
            s.area_defense->subtypes[n]!=s.human_defense_choices->subtypes[n])invalid();
}
BoundaryRestartKind restart_kind(const FieldPhaseState& f) {
    if(f.ball_x>=48 && f.ball_x<208)return BoundaryRestartKind::throw_in;
    return (f.ball_x&128u)==(f.side==11?128u:0u)?BoundaryRestartKind::goal_kick:BoundaryRestartKind::corner;
}
}
bool is_classic_keeper_event_recovery(const PhaseSessionState& s) noexcept {
    return s.lifecycle && s.action && s.keeper_area &&
        s.phase>=Phase::keeper_event_race_timeout && s.phase<=Phase::keeper_event_field_pending;
}
void validate_classic_keeper_event_recovery(const PhaseSessionState& s) {
    const auto max_def=s.human_defense_choices?5u:4u;
    if(!is_classic_keeper_event_recovery(s) || !s.recovery || !s.control || !s.scheduling || !s.experience ||
        (s.action->action!=1 && s.action->action!=5) || s.action->menu_route!=1 ||
        s.keeper_area->selection_counter!=255 || s.current.field.selected_defenders>max_def ||
        ((s.current.field.selected_defenders || s.area_contact) && !s.area_defense && !s.human_defense_choices) ||
        s.current.field.ball_cell>=240 || s.recovery->opposing_player>21 || s.recovery->game_mode>5 ||
        s.recovery->ball_variant>2 || (s.recovery->attack_subtype&127u) ||
        (s.action->action==1 && s.recovery->attack_subtype) || (s.area_contact && s.area_sequence_result>3) ||
        s.control->controlled_player>10 || (s.control->facing!=0 && s.control->facing!=64) || s.saved_ball_flight_flag>1)
        invalid();
    validate_session_lifecycle(s);validate_session_campaign(s);validate_experience_state(*s.experience);aliases(s);
    const auto& f=s.current.field;
    if((f.side!=0 && f.side!=11) || f.ball_owner<=f.side || f.ball_owner>f.side+10u)invalid();
    for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)invalid();
    const auto defender_side=static_cast<std::uint8_t>(
        s.clearance_race?(s.clearance_race->active_candidate<11?11:0):
        (s.area_contact && s.area_contact->result==3)?f.side:
        s.area_contact?(s.recovery->opposing_player<11?0:11):(f.side^11u));
    std::array<bool,22> seen{};
    for(unsigned n=0;n<f.selected_defenders;++n) {
        const auto id=s.scheduling->selected_ids[n];
        if(id<defender_side || id>defender_side+10u || seen[id] || (id==defender_side && n))invalid();seen[id]=true;
    }
    if(s.pending || s.original_penalty || s.boundary_restart || s.shot_progress || s.shot_flight || s.ball_trajectory ||
        s.clearance_flight || s.restart_options || s.sampled_field_pass || s.human_pass_cursor || s.human_pass_steps ||
        s.ordinary_pass_candidates || s.ordinary_pass_recipient || s.ordinary_pass_defenses || s.keeper_decision ||
        s.area_pass_contact || s.area_special_option || s.area_special_decision ||
        (s.area_special_cursor>8 && s.area_special_cursor!=64 && s.area_special_cursor!=65) ||
        s.area_special_pressed || s.area_action4_restart || s.area_action4_restart_power ||
        s.area_action4_restart_pass_counter || s.kickoff_receiver)invalid();
    if(s.area_ai_target && (s.area_ai_target->recipient || s.area_ai_target->cell || s.area_ai_target->cost>1023))invalid();
    if(s.special_move_context) {
        const auto& c=*s.special_move_context;
        if(c.menu || !has_special_move_context_data(c))invalid();
    }
    const bool before_recovery=s.phase!=Phase::keeper_event_field_pending;
    const bool inside=field_cell_at(f.ball_x,f.ball_y)!=255;
    const bool blocked=s.area_contact && s.area_contact->result==2;
    if(!blocked && (!inside || field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell))invalid();
    if(!inside && (!blocked || before_recovery || f.selected_defenders))invalid();
    if((inside || before_recovery) && s.special_move_context && s.special_move_context->prepared_strength32)invalid();
    if(s.clearance_race) {
        const auto& r=*s.clearance_race;
        const bool away_start=r.active_candidate>=12 && r.active_candidate<=21 &&
            r.opposing_candidate>=1 && r.opposing_candidate<=10;
        const bool home_start=r.active_candidate>=1 && r.active_candidate<=10 &&
            r.opposing_candidate>=12 && r.opposing_candidate<=21;
        if(s.area_contact || r.remaining>4 || (!away_start && !home_start) ||
            (f.selected_defenders && s.area_defender_cursor!=f.selected_defenders))invalid();
        if(before_recovery) {
            if(r.remaining || f.side!=(home_start?0:11) || f.elapsed!=1)invalid();
        } else if(r.remaining) {
            if(f.elapsed!=1 || (f.ball_owner!=r.active_candidate && f.ball_owner!=r.opposing_candidate))invalid();
        } else if(f.elapsed)invalid();
    } else if(before_recovery || !s.area_contact)invalid();
    if(s.area_contact) {
        const auto& c=*s.area_contact;
        if(s.area_defender_cursor>=max_def || c.cursor!=s.area_defender_cursor || c.defense_action!=2 ||
            (c.defense_subtype&127u) || c.weakened || c.defender_power>255 || c.cost>1023 || c.loss!=c.strength/4u ||
            c.result!=s.area_sequence_result || (c.result!=2 && c.result!=3) || s.action->action!=1 ||
            s.scheduling->selected_ids[s.area_defender_cursor]<=defender_side ||
            s.scheduling->selected_ids[s.area_defender_cursor]>defender_side+10u ||
            s.recovery->opposing_player!=s.scheduling->selected_ids[s.area_defender_cursor] || intent(s,s.area_defender_cursor)!=5 ||
            s.keeper_menu_action!=std::optional<std::uint8_t>{std::uint8_t{2}} || !s.special_move_context)invalid();
        const auto& a=*s.special_move_context;
        if(a.move_cost43f!=std::optional<std::uint16_t>{c.cost} ||
            a.defense_effect445!=std::optional<std::uint8_t>{c.effect} ||
            a.defense_subtype43e!=std::optional<std::uint8_t>{c.defense_subtype})invalid();
        if(c.result==2) {
            if(f.selected_defenders || (!inside && a.prepared_strength32!=std::optional<std::uint16_t>{c.defender_power}) ||
                (inside && f.elapsed))invalid();
        } else if(!inside || f.elapsed || s.area_defender_cursor>=f.selected_defenders || f.ball_owner!=s.recovery->opposing_player)
            invalid();
    }
}
ClassicKeeperEventRecoveryAdvance race_keeper_event_ball(const PhaseSessionState& input,const ShotContent& content) {
    validate_classic_keeper_event_tail(input);
    if((input.phase!=Phase::keeper_event_contacts_ready && input.phase!=Phase::keeper_event_race_pending) ||
        (input.current.field.selected_defenders && input.area_defender_cursor!=input.current.field.selected_defenders) ||
        !content.movement || !content.pass_race)
        throw std::invalid_argument("Keeper event race requires its exhausted prefix and actual movement/race content");
    const auto numeric=resolve_field_loose_ball_race(input.current.field,input.recovery->opposing_player,4,
        content.field_players,*content.movement,*content.pass_race);
    ClassicKeeperEventRecoveryAdvance out{input};auto& s=out.state;auto& f=s.current.field;
    f=numeric.field;s.clearance_race=ClearanceRaceContext{numeric.remaining,numeric.active_candidate,numeric.opposing_candidate};
    // At least the active candidate's real CE08 stat loader has run here.
    retire_prepared_strength(s);out.rounds=numeric.rounds;out.winner=numeric.winner;
    if(numeric.winner) {
        f.ball_owner=*numeric.winner;f.side=f.ball_owner<11?0:11;
        auto& owner=f.motion[field_motion_index(f.ball_owner)];
        owner.x=static_cast<std::uint16_t>((owner.x&255u)|(unsigned(f.ball_x)<<8));
        owner.y=static_cast<std::uint16_t>((owner.y&255u)|(unsigned(f.ball_y)<<8));
        s.phase=Phase::keeper_event_field_pending;
    } else {
        s.phase=Phase::keeper_event_race_timeout;out.presentation.push_back({ControlPresentationKind::script,52});
    }
    validate_classic_keeper_event_recovery(s);return out;
}
ClassicKeeperEventRecoveryAdvance acknowledge_keeper_event_timeout(const PhaseSessionState& input,
    const FieldEncounterPresentation& presentation,std::optional<std::array<std::uint8_t,2>> random_values) {
    validate_classic_keeper_event_recovery(input);
    if(input.phase!=Phase::keeper_event_race_timeout || !random_values ||
        (presentation.facing!=0 && presentation.facing!=64) || presentation.effect_random_first || presentation.result_effect_random_first)
        throw std::invalid_argument("Keeper event timeout requires actual52 presentation and separate post52 E2/E3");
    ClassicKeeperEventRecoveryAdvance out{apply_field_encounter_presentation(input,presentation)};
    out.state.current.field.random_first=(*random_values)[0];out.state.current.field.random_second=(*random_values)[1];
    out.state.phase=Phase::keeper_event_race_recovery_pending;validate_classic_keeper_event_recovery(out.state);return out;
}
ClassicKeeperEventRecoveryAdvance recover_keeper_event_ball(const PhaseSessionState& input,const ShotContent& content,
    std::optional<std::uint8_t> observed_motion) {
    const bool jitter=input.phase==Phase::keeper_event_recovery_pending;
    if(jitter)validate_classic_keeper_event_tail(input);else validate_classic_keeper_event_recovery(input);
    if(!jitter && input.phase!=Phase::keeper_event_race_recovery_pending)
        throw std::invalid_argument("Keeper event recovery requires its actual8BDF or8BE5 entry");
    ClassicKeeperEventRecoveryAdvance out{input};auto& s=out.state;auto& f=s.current.field;
    if(jitter) {
        if((s.recovery->special_owner_flags&128u) && f.ball_owner==20) {
            s.recovery->special_owner_flags=0;f.roster[20].stamina&=0xff00u;
        }
        const auto ball=jitter_loose_ball(f.ball_x,f.ball_y,f.random_first,f.random_second);
        f.ball_x=ball.x;f.ball_y=ball.y;s.recovery->x_jitter_control=ball.x_jitter_control;
        if(!ball.inside_field) {
            s.phase=Phase::keeper_event_field_pending;out.restart=restart_kind(f);
            validate_classic_keeper_event_recovery(s);return out;
        }
    }
    if(!content.movement || !observed_motion)
        throw std::invalid_argument("Keeper event C606 requires movement content and its actual scheduler532");
    f=advance_field_phase(f,content.field_players,*content.movement).state;
    retire_prepared_strength(s);s.control->motion_requested=*observed_motion;
    BallRecoveryInput choice{f.ball_x,f.ball_y,f.ball_owner,s.recovery->opposing_player,
        f.random_first,f.random_second,f.elapsed!=0,{},{}};
    for(unsigned n=0;n<f.motion.size();++n) {
        const auto& p=f.motion[n];choice.players[n]={static_cast<std::uint8_t>(p.x>>8),static_cast<std::uint8_t>(p.y>>8),p.status!=0};
    }
    for(unsigned n=0;n<f.selected_defenders;++n)choice.selected_defenders.push_back({s.scheduling->selected_ids[n],intent(s,n)});
    const auto owner=recover_stationary_ball(choice);f.side=owner.possession_side;f.ball_owner=owner.ball_owner;
    s.recovery->attack_subtype=owner.attack_subtype;
    auto& placed=f.motion[field_motion_index(f.ball_owner)];
    placed.x=static_cast<std::uint16_t>((placed.x&255u)|(unsigned(f.ball_x)<<8));
    placed.y=static_cast<std::uint16_t>((placed.y&255u)|(unsigned(f.ball_y)<<8));
    if(!s.recovery->ball_variant)s.recovery->ball_variant=static_cast<std::uint8_t>((f.random_first&1u)+1u);
    s.phase=Phase::keeper_event_field_pending;validate_classic_keeper_event_recovery(s);return out;
}
ClassicKeeperEventRecoveryAdvance continue_keeper_event_interception(const PhaseSessionState& input,
    std::optional<std::uint8_t> observed_motion) {
    validate_classic_keeper_event_tail(input);
    if(input.phase!=Phase::keeper_event_intercepted || !observed_motion)
        throw std::invalid_argument("Keeper event interception requires its already-completed C606 and actual scheduler532");
    ClassicKeeperEventRecoveryAdvance out{input};out.state.control->motion_requested=*observed_motion;
    out.state.phase=Phase::keeper_event_field_pending;validate_classic_keeper_event_recovery(out.state);return out;
}
ClassicKeeperEventRecoveryAdvance enter_keeper_event_area(const PhaseSessionState& input) {
    validate_classic_keeper_event_recovery(input);
    if(input.phase!=Phase::keeper_event_field_pending || !in_field_goal_area(input.current.field.ball_x,input.current.field.ball_y) ||
        field_cell_at(input.current.field.ball_x,input.current.field.ball_y)==255 ||
        (input.area_defense && !input.human_defense_choices))
        throw std::invalid_argument("Keeper event801E requires a goal-area ball and transportable physical HDC history");
    ClassicKeeperEventRecoveryAdvance out{input};auto& s=out.state;auto& f=s.current.field;
    if(!s.recovery->ball_variant)s.recovery->ball_variant=static_cast<std::uint8_t>((f.random_first&1u)+1u);
    s.action->menu_route=static_cast<std::uint8_t>((f.ball_x<80?0:11)==f.side?2:1);
    FlightDefenderSelectionInput selection{f.side,f.ball_cell,f.random_first,f.random_second,255,{}};
    for(unsigned n=0;n<f.motion.size();++n) {
        const auto& p=f.motion[n];selection.players[n]={static_cast<std::uint8_t>(p.x>>8),static_cast<std::uint8_t>(p.y>>8),p.status!=0};
    }
    const auto selected=select_flight_defenders(selection);f.selected_defenders=static_cast<std::uint8_t>(selected.size());
    for(unsigned n=0;n<selected.size();++n)s.scheduling->selected_ids[n]=selected[n];
    // These are consumed logical operations, not zero stores to their raw
    // history. Independent HDC/601/616/612 and043D remain represented.
    s.area_contact.reset();s.area_defense.reset();s.area_ai_target.reset();s.clearance_race.reset();
    retire_session_area_counter_history(s);s.keeper_area=KeeperAreaContext{255};s.phase=Phase::keeper_area_prepared;
    if(is_saved_classic_away_area_menu(s))validate_saved_classic_away_area_menu(s);else validate_saved_classic_area_menu(s);
    return out;
}
}
