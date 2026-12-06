#include "captain/classic_keeper_event_tail.hpp"
#include "captain/classic_campaign_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/general_pass_session.hpp"
#include "captain/home_area_shot_session.hpp"
#include "captain/opponent_area_shot_session.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace captain {
namespace {
using Phase=FieldSessionPhase;
[[noreturn]] void invalid() {throw std::invalid_argument("Invalid saved classic keeper event tail");}
std::uint8_t intent(const PhaseSessionState& s,unsigned cursor) {
    return (cursor<4u && s.area_defense)?s.area_defense->actions[cursor]:s.human_defense_choices->actions[cursor];
}
void choice_aliases(const PhaseSessionState& s) {
    if(s.area_defense && s.human_defense_choices)for(unsigned n=0;n<4;++n)
        if(s.area_defense->actions[n]!=s.human_defense_choices->actions[n] ||
            s.area_defense->subtypes[n]!=s.human_defense_choices->subtypes[n])invalid();
}
GeneralPassComparison retained_comparison(const PhaseSessionState& s) {
    const auto& c=*s.area_contact;GeneralPassComparison out{};
    out.defender=s.recovery->opposing_player;out.defense_action=c.defense_action;
    out.preparation.base_strength=static_cast<std::uint8_t>(c.defender_power);
    out.preparation.move_effect=c.effect;out.preparation.stamina_cost=c.cost;
    out.contact={c.defender_power,c.strength,c.loss,c.score,c.result,s.action->power,c.defense_subtype,false};
    return out;
}
ClassicKeeperEventContactAdvance continue_contact_tail(PhaseSessionState state,const ShotContent& content) {
    ClassicKeeperEventContactAdvance out{std::move(state)};auto& s=out.state;auto& f=s.current.field;
    switch(s.area_contact->result) {
    case 0:case 1:
        s.phase=Phase::keeper_event_contact_resolved;break;
    case 2:
        //81BC owns only600. Raw601,606 and616 are retained history at8BDF.
        f.selected_defenders=0;s.phase=Phase::keeper_event_recovery_pending;break;
    case 3:
        if(!content.movement)throw std::invalid_argument("Keeper event interception requires actual C606 movement content");
        f.side=s.recovery->opposing_player<11?0:11;f.ball_owner=s.recovery->opposing_player;
        f=advance_field_phase(f,content.field_players,*content.movement).state;
        s.special_move_context->prepared_strength32.reset();s.phase=Phase::keeper_event_intercepted;break;
    default:invalid();
    }
    validate_classic_keeper_event_tail(s);return out;
}
}
bool is_classic_keeper_event_tail(const PhaseSessionState& s) noexcept {
    if(!s.lifecycle || !s.special_move_context || !s.keeper_area || !s.action || s.action->menu_route!=1)return false;
    if(s.current.field.side!=0 && s.current.field.side!=11)return false;
    if(s.phase==Phase::keeper_event_intercepted)return true;
    if(s.current.field.side==0 && (s.current.field.ball_owner<1 || s.current.field.ball_owner>10))return false;
    if(s.phase==Phase::keeper_event_race_pending)return true;
    if(s.phase>=Phase::keeper_event_contacts_ready && s.phase<=Phase::keeper_event_recovery_pending)return true;
    // A stopped9095 keeps its original caller's physical contact. It has not
    // performed81BC's count clear or88DF's ownership/C606 continuation.
    return s.phase==Phase::period_end && s.action->action==1 && s.keeper_area->selection_counter==255 &&
        s.area_contact && s.area_contact->defense_action==2 && s.keeper_menu_action==std::optional<std::uint8_t>{std::uint8_t{2}};
}
void validate_classic_keeper_event_tail(const PhaseSessionState& s) {
    const bool recovered=s.phase==Phase::keeper_event_recovery_pending;
    const bool intercepted=s.phase==Phase::keeper_event_intercepted;
    const bool scan=s.phase==Phase::keeper_event_contacts_ready || s.phase==Phase::keeper_event_race_pending;
    const bool empty_scan=scan && !s.current.field.selected_defenders;
    const auto max_def=s.human_defense_choices?5u:4u;
    if(!is_classic_keeper_event_tail(s) || !s.recovery || !s.control || !s.scheduling || !s.experience ||
        (s.action->action!=1 && s.action->action!=5) || s.special_move_context->menu ||
        s.keeper_area->selection_counter!=255 ||
        s.current.field.ball_owner<=s.current.field.side || s.current.field.ball_owner>s.current.field.side+10u ||
        s.current.field.selected_defenders>max_def || (recovered?(s.current.field.selected_defenders || s.area_defender_cursor>=max_def):
            (!empty_scan && s.area_defender_cursor>s.current.field.selected_defenders)) ||
        ((s.current.field.selected_defenders || recovered) && !s.area_defense && !s.human_defense_choices) ||
        s.current.field.ball_cell>=240 || s.recovery->opposing_player>21 || s.recovery->game_mode>5 ||
        s.recovery->ball_variant<1 || s.recovery->ball_variant>2 ||
        (s.action->action==1?s.recovery->attack_subtype!=0:(s.recovery->attack_subtype&127u)!=0) ||
        s.control->controlled_player>10 || (s.control->facing!=0 && s.control->facing!=64) || s.saved_ball_flight_flag>1)
        invalid();
    validate_session_lifecycle(s);validate_session_campaign(s);validate_experience_state(*s.experience);choice_aliases(s);
    const auto& f=s.current.field;
    for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)invalid();
    const auto defender_side=static_cast<std::uint8_t>(intercepted?f.side:(f.side^11u));
    std::array<bool,22> seen{};
    for(unsigned n=0;n<f.selected_defenders;++n) {
        const auto id=s.scheduling->selected_ids[n];
        if(id<defender_side || id>defender_side+10u || seen[id] || (id==defender_side && n))invalid();seen[id]=true;
    }
    // Slots past600 and all raw606 history are not read by the E5F6 intent
    // scan. An optional full HDC view does not make its fifth byte active.
    if(s.pending || s.original_penalty || s.boundary_restart || s.shot_progress || s.shot_flight || s.ball_trajectory ||
        s.clearance_flight || s.clearance_race || s.restart_options || s.sampled_field_pass || s.human_pass_cursor ||
        s.human_pass_steps || s.ordinary_pass_candidates || s.ordinary_pass_recipient || s.ordinary_pass_defenses ||
        s.keeper_decision || s.area_pass_contact || s.area_special_option || s.area_special_decision ||
        (s.area_special_cursor>8 && s.area_special_cursor!=64 && s.area_special_cursor!=65) ||
        s.area_special_pressed || s.area_action4_restart || s.area_action4_restart_power ||
        s.area_action4_restart_pass_counter || s.kickoff_receiver)invalid();
    if(s.area_ai_target && (s.area_ai_target->recipient || s.area_ai_target->cell || s.area_ai_target->cost>1023))invalid();
    const auto& aliases=*s.special_move_context;
    if(!has_special_move_context_data(aliases))invalid();
    const bool contact=!scan;
    const bool snapped_ball=s.area_contact && s.area_contact->result==2 &&
        (recovered || s.phase==Phase::keeper_event_contact_added_time || s.phase==Phase::period_end);
    if(!snapped_ball && field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell)invalid();
    if(!contact) {
        if(s.area_contact || (aliases.prepared_strength32 && *aliases.prepared_strength32>255))invalid();
        if(s.phase==Phase::keeper_event_race_pending && f.selected_defenders && s.area_defender_cursor!=f.selected_defenders)invalid();
        return;
    }
    if(!s.area_contact || s.action->action!=1 || (!recovered && s.area_defender_cursor>=f.selected_defenders) ||
        s.scheduling->selected_ids[s.area_defender_cursor]<=defender_side ||
        s.scheduling->selected_ids[s.area_defender_cursor]>defender_side+10u ||
        intent(s,s.area_defender_cursor)!=5 || s.recovery->opposing_player!=s.scheduling->selected_ids[s.area_defender_cursor] ||
        s.keeper_menu_action!=std::optional<std::uint8_t>{std::uint8_t{2}})invalid();
    const auto& c=*s.area_contact;
    if(c.cursor!=s.area_defender_cursor || c.defense_action!=2 || (c.defense_subtype&127u) ||
        c.defender_power>255 || c.cost>1023 || c.weakened || c.result>3 || c.result!=s.area_sequence_result ||
        c.loss!=c.strength/4u || (intercepted?bool(aliases.prepared_strength32):
            aliases.prepared_strength32!=std::optional<std::uint16_t>{c.defender_power}) ||
        aliases.move_cost43f!=std::optional<std::uint16_t>{c.cost} ||
        aliases.defense_effect445!=std::optional<std::uint8_t>{c.effect} ||
        aliases.defense_subtype43e!=std::optional<std::uint8_t>{c.defense_subtype})invalid();
    if(s.phase==Phase::keeper_event_contact_added_time && (s.current.clock.remaining || !s.current.clock.extra_time ||
        !f.elapsed || s.current.clock.ball_mode || (s.current.clock.script_flags&64u)))invalid();
    if(s.phase==Phase::keeper_event_contact_resolved && c.result>1)invalid();
    if(recovered && c.result!=2)invalid();
    if(intercepted && (c.result!=3 || f.ball_owner!=s.recovery->opposing_player || f.elapsed))invalid();
    if(s.phase==Phase::period_end && (s.current.clock.remaining || (s.current.clock.extra_time&128u)))invalid();
}
PhaseSessionState begin_keeper_event_contacts(const PhaseSessionState& input) {
    if(is_home_area_shot_continuation_state(input))validate_home_area_shot_continuation_state(input);
    else validate_opponent_area_shot_session_continuation(input);
    if(input.phase!=Phase::keeper_event_projected || !input.lifecycle || input.action->action!=5)
        throw std::invalid_argument("Keeper event contacts require their actual projected598 caller");
    const auto cell=field_cell_at(input.current.field.ball_x,input.current.field.ball_y);
    if(cell==255)throw std::invalid_argument("Projected keeper event outside dispatch is not represented by the inside contact operation");
    auto s=input;s.current.field.ball_cell=cell;
    if(s.current.field.selected_defenders)s.area_defender_cursor=0;
    s.phase=Phase::keeper_event_contacts_ready;
    validate_classic_keeper_event_tail(s);return s;
}
ClassicKeeperEventContactAdvance compare_next_keeper_event_contact(const PhaseSessionState& input,const ShotContent& content) {
    validate_classic_keeper_event_tail(input);
    if(input.phase!=Phase::keeper_event_contacts_ready)
        throw std::invalid_argument("Keeper event comparison needs its unconsumed contact scan");
    ClassicKeeperEventContactAdvance out{input};auto& s=out.state;auto& f=s.current.field;
    while(s.area_defender_cursor<f.selected_defenders) {
        const auto id=s.scheduling->selected_ids[s.area_defender_cursor];
        if(id!=0 && id!=11 && intent(s,s.area_defender_cursor)==5)break;
        ++s.area_defender_cursor;
    }
    if(!f.selected_defenders || s.area_defender_cursor==f.selected_defenders) {
        out.prefix_complete=true;validate_classic_keeper_event_tail(s);return out;
    }
    if(!content.pass_flight_comparison)throw std::invalid_argument("Keeper event comparison requires actual888D pair6 content");
    const auto id=s.scheduling->selected_ids[s.area_defender_cursor];const auto& player=f.roster[id];
    const auto prepared=prepare_profiled_field_defender({id,player.type,static_cast<std::uint8_t>(player.stamina),
        static_cast<std::uint8_t>(player.stamina>>8),player.level},content.field_players,2,s.recovery->ball_variant,0,content.defense);
    const auto base=static_cast<std::uint16_t>(std::min(255u,unsigned(prepared.base_strength)+4u));
    const auto& pair=*content.pass_flight_comparison;
    // E662 calls888D directly with action1/defense2 and context5. It does
    // not dispatch on the retained61B flag or force44E to ground0.
    const auto compared=compare_defender_contact({s.action->power,base,f.random_first,f.random_second,
        pair.range,pair.offset,false,bool(pair.eligibility&128u),5,id,0,pair.thresholds});
    s.action->action=1;s.recovery->attack_subtype=0;s.keeper_menu_action=std::uint8_t{2};s.recovery->opposing_player=id;
    auto& aliases=*s.special_move_context;aliases.prepared_strength32=compared.defender_power;
    aliases.move_cost43f=prepared.stamina_cost;aliases.defense_effect445=prepared.move_effect;
    aliases.defense_subtype43e=compared.subtype;s.area_sequence_result=compared.result_code;
    s.area_contact=AreaContactContext{s.area_defender_cursor,2,compared.subtype,prepared.move_effect,
        compared.defender_power,prepared.stamina_cost,compared.strength,compared.loss,compared.score,compared.result_code,false};
    s.phase=Phase::keeper_event_contact_compared;
    out.presentation.push_back({ControlPresentationKind::script,11});validate_classic_keeper_event_tail(s);return out;
}
ClassicKeeperEventContactAdvance acknowledge_keeper_event_contact(const PhaseSessionState& input,
    const FieldEncounterPresentation& presentation,const ShotContent& content) {
    validate_classic_keeper_event_tail(input);
    if(input.phase!=Phase::keeper_event_contact_compared)
        throw std::invalid_argument("Keeper event acknowledgement requires its unconsumed script11");
    if((presentation.facing!=0 && presentation.facing!=64) || presentation.effect_random_first ||
        presentation.result_effect_random_first)
        throw std::invalid_argument("Keeper event script11 returns before all effect callbacks; effect samples are unconsumed");
    const auto presented=apply_field_encounter_presentation(input,presentation);
    const auto numeric=apply_general_flight_result_tail(presented,retained_comparison(presented),2,content);
    if(numeric.clock==ClockContinuation::ready)return continue_contact_tail(numeric.state,content);
    ClassicKeeperEventContactAdvance out{numeric.state};out.clock=numeric.clock;
    if(numeric.clock==ClockContinuation::period_end)out.state.phase=Phase::period_end;
    else {
        out.state.phase=Phase::keeper_event_contact_added_time;
        out.presentation.push_back({ControlPresentationKind::display,67});
    }
    validate_classic_keeper_event_tail(out.state);return out;
}
ClassicKeeperEventContactAdvance resume_keeper_event_contact_clock(const PhaseSessionState& input,const ShotContent& content) {
    validate_classic_keeper_event_tail(input);
    if(input.phase!=Phase::keeper_event_contact_added_time)
        throw std::invalid_argument("Keeper event clock acknowledgement requires its retained added-time tail");
    return continue_contact_tail(input,content);
}
ClassicKeeperEventContactAdvance advance_keeper_event_contact(const PhaseSessionState& input) {
    validate_classic_keeper_event_tail(input);
    if(input.phase!=Phase::keeper_event_contact_resolved)
        throw std::invalid_argument("Keeper event cursor advance requires its completed E677 return");
    ClassicKeeperEventContactAdvance out{input};auto& s=out.state;
    ++s.area_defender_cursor;s.area_contact.reset();s.phase=Phase::keeper_event_contacts_ready;
    out.prefix_complete=s.area_defender_cursor==s.current.field.selected_defenders;
    validate_classic_keeper_event_tail(s);return out;
}
}
