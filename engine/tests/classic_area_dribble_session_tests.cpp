#include "captain/classic_area_dribble_session.hpp"
#include "captain/classic_control_history.hpp"
#include "captain/control_tick.hpp"
#include "captain/defender_selection.hpp"
#include "captain/field_state_io.hpp"
#include "captain/match_save.hpp"
#include "captain/opponent_area_shot_session.hpp"
#include "captain/phase_session_io.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
void require(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
template<class F>void rejects(F operation) {
    bool failed=false;try{operation();}catch(const std::invalid_argument&){failed=true;}
    require(failed,"Unsupported area dribble control input was accepted");
}
PhaseSessionState entry() {
    PhaseSessionState s{};s.phase=FieldSessionPhase::area_action4_control_pending;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{4,1,2,91,0,173,153,80};
    s.recovery=RecoveryContext{};s.recovery->opposing_player=2;s.recovery->attack_subtype=128;s.recovery->ball_variant=0;
    s.control=ControlContext{};s.control->controlled_player=1;s.control->motion_requested=7;s.control->facing=64;
    s.control->travel_accumulator=513;s.control->display_parameter=9;s.control->decision_timer=3;
    s.scheduling=SchedulingContext{};s.scheduling->selected_ids={1,2,77,88,99};
    s.keeper_area=KeeperAreaContext{255};s.keeper_menu_action=std::uint8_t{3};
    s.experience=ExperienceState{};s.experience->totals[0]=1234;s.experience->totals[10]=0x6a2b;
    s.score=MatchScoreContext{2,1,199};s.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,80};
    s.area_defense=KeeperAreaDefenseContext{};s.area_defense->actions={4,3,255,255};s.area_defense->subtypes={0,0,7,8};
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={4,3,255,255,6};
    s.human_defense_choices->subtypes={0,0,7,8,9};
    s.special_move_context=SpecialMoveSessionContext{};auto& c=*s.special_move_context;
    c.story_stage2b=std::uint8_t{3};c.flags448=std::uint8_t{0};c.cursor622=std::uint8_t{7};
    c.defense_effect445=std::uint8_t{9};c.defense_subtype43e=std::uint8_t{129};c.move_cost43f=std::uint16_t{80};
    s.area_defender_cursor=2;s.area_sequence_result=1;s.saved_ball_flight_flag=1;
    auto& f=s.current.field;f.side=11;f.ball_owner=19;f.ball_x=72;f.ball_y=136;
    f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.selected_defenders=2;f.random_first=173;f.random_second=211;
    for(auto& player:f.roster)player={2,0,440};
    for(auto& motion:f.motion) {motion.x=120u<<8;motion.y=132u<<8;motion.target_cell=50;}
    f.motion[field_motion_index(f.ball_owner)].x=static_cast<std::uint16_t>((84u<<8)|17u);
    f.motion[field_motion_index(f.ball_owner)].y=static_cast<std::uint16_t>((144u<<8)|211u);
    s.current.clock.remaining=132;validate_opponent_area_shot_session_continuation(s);return s;
}
std::string stamp(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_field_state(out,s.current.field);
    const auto value=[&](auto v){out<<':'<<static_cast<unsigned>(v);};
    value(s.phase);value(s.area_defender_cursor);value(s.area_sequence_result);value(s.current.clock.remaining);
    value(s.current.clock.ball_mode);value(s.current.clock.script_flags);value(s.action->action);value(s.action->menu_route);
    value(s.action->power);value(s.action->move_effect);value(s.action->move_flags);value(s.recovery->attack_subtype);
    value(s.recovery->opposing_player);value(s.recovery->ball_variant);value(s.control->controlled_player);
    value(s.control->motion_requested);value(s.control->travel_accumulator);value(s.control->decision_timer);
    for(auto id:s.scheduling->selected_ids)value(id);
    for(auto xp:s.experience->totals)value(xp);
    if(s.human_defense_choices) {
        for(auto a:s.human_defense_choices->actions)value(a);
        for(auto a:s.human_defense_choices->subtypes)value(a);
    }
    if(s.keeper_menu_action)value(*s.keeper_menu_action);
    if(s.special_move_context && s.special_move_context->prepared_strength32)value(*s.special_move_context->prepared_strength32);
    return out.str();
}
void history_equal(const PhaseSessionState& n,const PhaseSessionState& s,bool ids=true) {
    require((!ids || n.scheduling->selected_ids==s.scheduling->selected_ids) && n.area_defender_cursor==s.area_defender_cursor &&
        n.area_sequence_result==s.area_sequence_result && n.keeper_menu_action==s.keeper_menu_action &&
        n.action->action==s.action->action && n.action->menu_route==s.action->menu_route &&
        n.action->power==s.action->power && n.action->move_effect==s.action->move_effect && n.action->move_flags==s.action->move_flags &&
        n.recovery->attack_subtype==s.recovery->attack_subtype &&
        n.human_defense_choices.has_value()==s.human_defense_choices.has_value() && n.area_defense.has_value()==s.area_defense.has_value(),
        "Area dribble setup/control rewrote inactive action/prefix/cursor/result history");
    if(s.human_defense_choices)require(n.human_defense_choices->actions==s.human_defense_choices->actions &&
        n.human_defense_choices->subtypes==s.human_defense_choices->subtypes,"Area dribble rewrote full raw HDC history");
    if(s.area_defense)require(n.area_defense->actions==s.area_defense->actions && n.area_defense->subtypes==s.area_defense->subtypes,
        "Area dribble discarded or normalized four known HDC bytes");
}
PhaseSessionState codec(const PhaseSessionState& s) {
    validate_phase_session(s);std::ostringstream bare(std::ios::binary);write_phase_session(bare,s);
    std::istringstream source(bare.str(),std::ios::binary);const auto decoded=load_phase_session(source);
    std::ostringstream again(std::ios::binary);write_phase_session(again,decoded);
    require(bare.str()==again.str(),"Area dribble CMJSESSION changed represented bytes");
    MatchRuntimeState m{};m.session=decoded;m.mode=MatchTimingMode::original_backed;m.random_values_known=true;
    m.retained_defense_action=s.keeper_menu_action;m.ball_fraction=MatchBallFraction{17,211};
    MatchContentIdentity identity{{61}};std::ostringstream saved(std::ios::binary);write_match_save(saved,m,identity);
    std::istringstream input(saved.str(),std::ios::binary);const auto resumed=load_match_save(input,identity);
    std::ostringstream saved_again(std::ios::binary);write_match_save(saved_again,resumed,identity);
    require(saved.str()==saved_again.str() && resumed.ball_fraction->x==17 && resumed.ball_fraction->y==211 &&
        resumed.retained_defense_action==s.keeper_menu_action,"Area dribble CMJMATCH lost inactive043D or external fractions");
    history_equal(resumed.session,s);return resumed.session;
}
FieldEncounterPresentation final_presentation() {return {0,0,std::uint8_t{1}};}
PhaseSessionState ready() {return prepare_classic_area_dribble_control(entry(),final_presentation()).state;}
struct PollContent {
    FieldPlayerProfiles players{};GoalkeeperProfiles keepers{};FieldPhaseContent movement{};
    ControlMovementContent control{};WorldStepContent world{};
    PollContent() {
        players.ordinary.fill(0);players.skills.resize(1);keepers.ordinary.fill(0);keepers.skills.resize(1);
        movement.profiles.speeds.resize(1);movement.geometry.direction_thresholds.fill(65535);world.stamina_curve.fill(600);
    }
};
void classifier_owns_general_low_control_states_and_excludes_current_area103() {
    auto s=entry();require(!is_classic_area_dribble_control(s),"Low-control owner captured its live103 area caller");
    for(const auto phase:{FieldSessionPhase::control_ready,FieldSessionPhase::control_clock_pending,
        FieldSessionPhase::field_round_pending,FieldSessionPhase::ai_cell_decision,
        FieldSessionPhase::action_menu_pending,FieldSessionPhase::field_contact_pending}) {
        s.phase=phase;require(is_classic_area_dribble_control(s),"Area action4 low-control phase has no positive owner");
    }
    auto other=s;other.lifecycle.reset();require(!is_classic_area_dribble_control(other),"Legacy control acquired a LIFE dribble owner");
    other=s;other.current.field.side=0;require(!is_classic_area_dribble_control(other),"Home control acquired an away dribble owner");
    other=s;other.action->action=1;require(!is_classic_area_dribble_control(other),"New field action was still owned by stale dribble history");
    other=s;other.action->menu_route=0;require(!is_classic_area_dribble_control(other),"Field menu route was captured by old area action4");
}
void shared_e0df_accepts_the_actual103_source_and_preserves_life_raw_ids() {
    const auto s=entry();const auto before=stamp(s);const auto out=prepare_session_control(s);
    require(out.state.phase==FieldSessionPhase::control_ready && !out.state.current.field.selected_defenders &&
        out.state.scheduling->selected_ids==s.scheduling->selected_ids && stamp(s)==before,
        "Shared E0DF rejected real103, substituted a legacy phase or cleared inactive LIFE601 history");
    history_equal(out.state,s);
}
void direct103_entry_applies_only_e0df_e233_writes_without_rng_movement_or_debits() {
    const auto s=entry();const auto before=stamp(s);const auto out=prepare_classic_area_dribble_control(s,final_presentation());const auto& n=out.state;
    require(n.phase==FieldSessionPhase::control_ready && n.current.field.ball_owner==19 && n.current.field.side==11 &&
        n.current.field.ball_x==84 && n.current.field.ball_y==144 && n.current.field.ball_cell==field_cell_at(84,144) &&
        !n.current.field.selected_defenders && !n.recovery->ball_variant && !n.recovery->opposing_player &&
        n.current.clock.remaining==132 && n.current.clock.ball_mode==128 && n.current.clock.script_flags==128 &&
        !n.current.field.elapsed && n.current.field.random_first==173 && n.current.field.random_second==211 &&
        n.current.field.movement_region==255 && n.control->decision_timer==10 && !n.control->travel_accumulator &&
        n.control->display_parameter==2 && !n.control->motion_requested && !n.control->facing &&
        n.control->controlled_player==1 && n.control->last_carrier_cell==n.current.field.ball_cell &&
        n.current.field.motion[field_motion_index(19)].target_cell==5 && n.experience->totals[10]==0x012b &&
        n.experience->totals[0]==1234 && !n.special_move_context->prepared_strength32 && stamp(s)==before,
        "Action4 direct control repeated C606/time/XP/RNG or failed the actual E0DF/E233 writes");
    for(unsigned id=0;id<n.current.field.roster.size();++id)
        require(n.current.field.roster[id].stamina==s.current.field.roster[id].stamina,"Direct control repeated an energy debit");
    for(unsigned i=0;i<n.current.field.motion.size();++i)require(n.current.field.motion[i].x==s.current.field.motion[i].x &&
        n.current.field.motion[i].y==s.current.field.motion[i].y,"Direct E0DF entered C606 movement");
    const std::array<ControlPresentationKind,8> kinds{ControlPresentationKind::display,ControlPresentationKind::display,
        ControlPresentationKind::script,ControlPresentationKind::field_map,ControlPresentationKind::display,
        ControlPresentationKind::display,ControlPresentationKind::display,ControlPresentationKind::display};
    const std::array<std::uint8_t,8> ids{0,1,30,0,49,50,49,50};
    require(out.presentation.size()==ids.size(),"E233 presentation sequence has an invented or omitted request");
    for(unsigned i=0;i<ids.size();++i)require(out.presentation[i].kind==kinds[i] && out.presentation[i].id==ids[i],
        "Direct dribble presentation bypassed actual E233 order");
    history_equal(n,s);validate_classic_area_dribble_control(n);
}
void entry_is_general_over_away_carriers_and_ordinary_inside_coordinates() {
    for(std::uint8_t id=12;id<=21;++id)for(const auto point:std::array<std::array<std::uint8_t,2>,3>{{{48,80},{111,151},{207,175}}}) {
        auto s=entry();s.current.field.ball_owner=id;auto& p=s.current.field.motion[field_motion_index(id)];
        p.x=static_cast<std::uint16_t>((unsigned(point[0])<<8)|17u);p.y=static_cast<std::uint16_t>((unsigned(point[1])<<8)|211u);
        const auto n=prepare_classic_area_dribble_control(s,final_presentation()).state;
        require(n.current.field.ball_owner==id && n.current.field.ball_x==point[0] && n.current.field.ball_y==point[1] &&
            n.current.field.ball_cell==field_cell_at(point[0],point[1]) && n.control->controlled_player>=1 &&
            n.control->controlled_player<=10 && n.current.clock.remaining==132,"E0DF used a sampled carrier/coordinate whitelist");
        history_equal(n,s);
    }
}
void full_partial_and_unknown_hdc_views_roundtrip_without_fabricating_a_fifth() {
    for(unsigned view=0;view<3;++view) {
        auto s=entry();if(view)s.human_defense_choices.reset();
        if(view==2){s.area_defense.reset();s.current.field.selected_defenders=0;}
        const auto before=codec(s);const auto n=prepare_classic_area_dribble_control(before,final_presentation()).state;const auto restored=codec(n);
        require(restored.human_defense_choices.has_value()==(view==0) && restored.area_defense.has_value()==(view<2) &&
            restored.scheduling->selected_ids==s.scheduling->selected_ids && restored.area_defender_cursor==2 &&
            restored.area_sequence_result==1,"Control transport fabricated or lost independently known HDC/cursor bytes");
        history_equal(restored,s);
    }
}
void zero_count_keeps_arbitrary_raw_prefix_cursor_result_and_inactive_action_aliases() {
    for(const auto raw:{std::uint8_t{0},std::uint8_t{216},std::uint8_t{255}}) {
        auto s=ready();s.scheduling->selected_ids={250,0,11,255,83};s.area_defender_cursor=raw;s.area_sequence_result=raw;
        s.recovery->attack_subtype=raw;s.keeper_menu_action=raw;
        s.area_defense->actions={255,244,0,9};s.area_defense->subtypes={255,0,127,128};
        for(unsigned n=0;n<4;++n) {
            s.human_defense_choices->actions[n]=s.area_defense->actions[n];s.human_defense_choices->subtypes[n]=s.area_defense->subtypes[n];
        }
        s.special_move_context->prepared_strength32=std::uint16_t{0};const auto before=stamp(s);
        validate_classic_area_dribble_control(s);const auto n=codec(s);
        require(stamp(s)==before && n.area_defender_cursor==raw && n.area_sequence_result==raw &&
            n.recovery->attack_subtype==raw && n.keeper_menu_action==raw &&
            n.special_move_context->prepared_strength32==0,"Inactive raw bytes or known-zero32 were normalized or interpreted as current decisions");
        history_equal(n,s);
    }
}
void a_new_field_prefix_checks_only_its_active_ids_before_any_new_hdc_menu() {
    auto s=ready();s.phase=FieldSessionPhase::field_contact_pending;s.current.field.selected_defenders=3;
    s.current.clock.ball_mode=0;s.current.clock.script_flags=0;
    s.scheduling->selected_ids={2,5,9,88,99};s.area_defender_cursor=216;s.area_sequence_result=255;
    s.human_defense_choices.reset();s.area_defense.reset();validate_classic_area_dribble_control(s);(void)codec(s);
    auto bad=s;bad.scheduling->selected_ids[2]=5;rejects([&]{validate_classic_area_dribble_control(bad);});
    bad=s;bad.scheduling->selected_ids[0]=0;rejects([&]{validate_classic_area_dribble_control(bad);});
    bad=s;bad.scheduling->selected_ids[1]=12;rejects([&]{validate_classic_area_dribble_control(bad);});
    require(!s.human_defense_choices && !s.area_defense,"New field selection fabricated its unread defensive choices");
}
void normal_polling_preserves_old_history_through_the_first_real_clock_step() {
    auto s=ready();const auto initial=s;PollContent c{};
    for(unsigned n=0;n<10;++n) {
        const auto out=poll_session_control(s,0,0,c.players,c.movement,c.control);s=out.state;
        require(s.phase==FieldSessionPhase::control_ready && s.control->decision_timer==9u-n &&
            !out.decision_step && s.current.clock.remaining==132,"Control entry consumed a controller poll or decremented the timer early");
        history_equal(s,initial);
    }
    const auto poll=poll_session_control(codec(s),0,0,c.players,c.movement,c.control);
    require(poll.decision_step && poll.state.phase==FieldSessionPhase::control_clock_pending &&
        poll.state.current.field.random_first==173 && poll.state.current.field.random_second==211,
        "The eleventh control poll failed to retain its real clock-pending boundary");
    history_equal(poll.state,initial);
    const auto clock=advance_control_tick(codec(poll.state),c.players,c.keepers,c.world);
    require(clock.state.phase==FieldSessionPhase::field_round_pending && clock.state.current.clock.remaining==131 &&
        clock.state.current.field.elapsed==1 && clock.state.action->action==4,"Normal dribble clock did not follow generic field scheduling");
    history_equal(clock.state,initial);(void)codec(clock.state);
}
void normal_field_selection_overwrites_active_ids_and_retains_inactive_tails_and_hdc() {
    auto s=ready();s.phase=FieldSessionPhase::field_round_pending;s.current.field.elapsed=1;s.scheduling->field_cycle=5;
    for(const auto id:{std::uint8_t{3},std::uint8_t{6}}) {
        auto& p=s.current.field.motion[field_motion_index(id)];p.x=85u<<8;p.y=145u<<8;
    }
    const auto before=s;PollContent c{};
    const auto round=advance_control_field_round(codec(s),c.players,c.movement,c.control,c.world,{});const auto& n=round.state;
    require(n.phase==FieldSessionPhase::field_contact_pending && n.current.field.selected_defenders==2 &&
        n.scheduling->selected_ids==std::array<std::uint8_t,5>{3,6,77,88,99} && n.current.clock.remaining==132 &&
        n.action->action==4 && !n.recovery->ball_variant,"New field scan cleared inactive LIFE601 bytes or faked a new action4 interpretation");
    history_equal(n,before,false);(void)codec(n);
}
void normal_goal_box_clock_keeps_kickoff_and_physical_history() {
    PollContent content{};
    for(const auto xy:std::array<std::array<std::uint8_t,2>,3>{{{52,127},{60,116},{48,139}}}) {
        auto s=ready();s.phase=FieldSessionPhase::control_clock_pending;
        s.kickoff_formation=KickoffFormationContext{{132,132}};
        s.current.field.ball_x=xy[0];s.current.field.ball_y=xy[1];
        s.current.field.ball_cell=field_cell_at(xy[0],xy[1]);
        s.control->last_carrier_cell=s.current.field.ball_cell;
        const auto source=codec(s);const auto before=stamp(source);
        const auto result=advance_control_tick(source,content.players,content.keepers,content.world);
        const auto& out=result.state;
        require(out.phase==FieldSessionPhase::goal_area_action && out.current.clock.remaining==131 &&
            !out.current.clock.ball_mode && !out.current.clock.script_flags && out.current.field.elapsed==1 &&
            out.kickoff_formation && out.kickoff_formation->keeper_y==source.kickoff_formation->keeper_y &&
            !out.current.field.selected_defenders && out.current.field.ball_x==xy[0] && out.current.field.ball_y==xy[1],
            "E27D goal-box branch rejected kickoff history or repeated a field/menu operation");
        history_equal(out,source);require(stamp(source)==before,"Goal-box control clock mutated its source");
        (void)codec(out);
        auto invalid=out;invalid.current.clock.ball_mode=128;
        rejects([&]{validate_phase_session(invalid);});
        invalid=out;invalid.current.field.ball_y=140;
        invalid.current.field.ball_cell=field_cell_at(invalid.current.field.ball_x,140);
        rejects([&]{validate_phase_session(invalid);});
    }
}
void active_adapters_missing_contexts_and_replayed_entry_reject_atomically() {
    const auto s=ready();const auto before=stamp(s);auto bad=s;bad.ball_trajectory=BallTrajectoryContext{};
    rejects([&]{validate_classic_area_dribble_control(bad);});bad=s;bad.shot_flight=ShotFlightContext{};
    rejects([&]{validate_classic_area_dribble_control(bad);});bad=s;bad.original_penalty=ClassicOriginalPenaltyContext{};
    rejects([&]{validate_classic_area_dribble_control(bad);});bad=s;bad.boundary_restart=BoundaryRestartContext{};
    rejects([&]{validate_classic_area_dribble_control(bad);});bad=s;bad.area_defense->subtypes[0]=99;
    rejects([&]{validate_classic_area_dribble_control(bad);});bad=s;bad.control.reset();
    rejects([&]{validate_classic_area_dribble_control(bad);});
    rejects([&]{(void)prepare_classic_area_dribble_control(s);});require(stamp(s)==before,"Rejected dribble step changed its source");
}
void coalesced_e233_observation_is_required_and_transported_independently_of_script30() {
    const auto s=entry();const auto before=stamp(s);rejects([&]{(void)prepare_classic_area_dribble_control(s);});
    auto p=final_presentation();p.effect_random_first=std::uint8_t{0};
    rejects([&]{(void)prepare_classic_area_dribble_control(s,p);});
    p=final_presentation();p.result_effect_random_first=std::array<std::uint8_t,2>{0,0};
    rejects([&]{(void)prepare_classic_area_dribble_control(s,p);});
    p=final_presentation();p.facing=1;rejects([&]{(void)prepare_classic_area_dribble_control(s,p);});
    const auto n=prepare_classic_area_dribble_control(s,FieldEncounterPresentation{64,9,std::uint8_t{3}}).state;
    require(n.control->facing==64 && n.control->motion_requested==9 && n.experience->totals[10]==0x032b &&
        n.current.field.random_first==173 && n.current.field.random_second==211 && stamp(s)==before,
        "Coalesced actualE233 P was ignored, overwritten by defaults or confused with an F3/RNG sample");
    history_equal(n,s);(void)codec(n);
}
PhaseSessionState encounters(bool stale_cell=false) {
    auto s=entry();s.phase=FieldSessionPhase::area_action4_encounters_pending;
    s.current.field.selected_defenders=1;s.scheduling->selected_ids={1,1,2,177,99};
    s.area_defender_cursor=3;s.area_defense->actions={4,5,3,255};s.area_defense->blink=13;s.area_defense->pressed=128;
    s.human_defense_choices->actions={4,5,3,255,0};
    if(stale_cell){s.current.field.ball_x=48;s.current.field.ball_y=96;s.current.field.ball_cell=6;}
    validate_opponent_area_shot_session_continuation(s);validate_phase_session(s);return s;
}
std::string encounter_bytes(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
PhaseSessionState expected_encounters(const PhaseSessionState& source,const FieldEncounterPresentation& p) {
    auto s=source;s.phase=FieldSessionPhase::field_contact_pending;s.action->menu_route=0;s.recovery->ball_variant=0;
    s.control->facing=p.facing;s.control->motion_requested=p.motion;
    if(p.display_flags)s.experience->totals[10]=static_cast<std::uint16_t>((s.experience->totals[10]&255u)|(unsigned(*p.display_flags)<<8));
    s.special_move_context->retained_area_counter61a=s.keeper_area->selection_counter;
    s.keeper_area.reset();s.area_ai_target.reset();s.keeper_menu_action.reset();return s;
}
PhaseSessionState encounters_codec(const PhaseSessionState& s,std::uint8_t retained43d) {
    validate_phase_session(s);const auto raw=encounter_bytes(s);
    std::istringstream input(raw,std::ios::binary);const auto decoded=load_phase_session(input);
    require(encounter_bytes(decoded)==raw,"Post46 CMJSESSION rewrote raw prefix/HDC or cached5FE");
    MatchRuntimeState m{};m.session=decoded;m.mode=MatchTimingMode::original_backed;m.random_values_known=false;
    m.retained_defense_action=retained43d;m.ball_fraction=MatchBallFraction{17,211};
    const MatchContentIdentity identity{{83}};std::ostringstream saved(std::ios::binary);write_match_save(saved,m,identity);
    std::istringstream outer(saved.str(),std::ios::binary);const auto resumed=load_match_save(outer,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,resumed,identity);
    require(saved.str()==again.str() && encounter_bytes(resumed.session)==raw &&
        resumed.retained_defense_action==retained43d && resumed.ball_fraction->x==17 && resumed.ball_fraction->y==211,
        "Post46 match save discarded retired-menu043D, LOW fractions or independent physical history");
    return resumed.session;
}
void post46_bridge_stops_before_c600_and_preserves_every_unowned_physical_byte() {
    const auto s=encounters();const auto before=encounter_bytes(s);const FieldEncounterPresentation p{0,0,std::uint8_t{1}};
    const auto n=acknowledge_classic_area_dribble_encounters(s,p);const auto expected=expected_encounters(s,p);
    require(encounter_bytes(n)==encounter_bytes(expected) && encounter_bytes(s)==before && is_saved_classic_control(n) &&
        n.phase==FieldSessionPhase::field_contact_pending && n.action->action==4 && !n.action->menu_route &&
        !n.keeper_area && !n.area_ai_target && !n.keeper_menu_action && n.special_move_context->retained_area_counter61a==255 &&
        n.area_defense && n.area_defense->blink==13 && n.area_defense->pressed==128 &&
        n.human_defense_choices->actions==s.human_defense_choices->actions && !n.special_move_context->prepared_strength32,
        "Post46 bridge compacted601/HDC, prepared a new action, ran C606/time/AI or lost inactive620/61A history");
}
void post46_bridge_uses_general_filtered_field_prefixes_without_compacting_hdc_again() {
    for(std::uint8_t count=1;count<=4;++count)for(std::uint8_t carrier=12;carrier<=21;++carrier) {
        auto s=encounters();s.current.field.ball_owner=carrier;s.current.field.selected_defenders=count;
        s.scheduling->selected_ids={1,2,7,9,177};s.area_defender_cursor=count<3?std::uint8_t{3}:count;
        s.area_defense->actions={4,5,3,6};s.human_defense_choices->actions={4,5,3,6,0};
        validate_opponent_area_shot_session_continuation(s);validate_phase_session(s);
        const FieldEncounterPresentation p{64,5,std::uint8_t{1}};const auto n=acknowledge_classic_area_dribble_encounters(s,p);
        require(encounter_bytes(n)==encounter_bytes(expected_encounters(s,p)) && n.current.field.selected_defenders==count &&
            n.area_defender_cursor==s.area_defender_cursor && n.scheduling->selected_ids==s.scheduling->selected_ids &&
            n.human_defense_choices->actions==s.human_defense_choices->actions,
            "Post46 handoff used a sampled carrier/count or reapplied the already-owned filter");
    }
}
void post46_requires_actual_p_rejects_unused_effect_samples_and_applies_all_observed_aliases() {
    const auto s=encounters();const auto before=encounter_bytes(s);
    rejects([&]{(void)acknowledge_classic_area_dribble_encounters(s);});
    auto p=FieldEncounterPresentation{0,0,std::uint8_t{1}};p.facing=1;
    rejects([&]{(void)acknowledge_classic_area_dribble_encounters(s,p);});
    p={0,0,std::uint8_t{1}};p.effect_random_first=std::uint8_t{0};
    rejects([&]{(void)acknowledge_classic_area_dribble_encounters(s,p);});
    p={0,0,std::uint8_t{1}};p.result_effect_random_first=std::array<std::uint8_t,2>{0,0};
    rejects([&]{(void)acknowledge_classic_area_dribble_encounters(s,p);});
    p={64,9,std::uint8_t{7}};const auto n=acknowledge_classic_area_dribble_encounters(s,p);
    require(n.control->facing==64 && n.control->motion_requested==9 && n.experience->totals[10]==0x072b &&
        encounter_bytes(n)==encounter_bytes(expected_encounters(s,p)) && encounter_bytes(s)==before,
        "Post46 observation was ignored, confused with later script30 or used as an effect/RNG provider");
}
void post46_rejects_partial_hdc_invalid_sources_and_replayed_entries_atomically() {
    const FieldEncounterPresentation p{0,0,std::uint8_t{1}};auto partial=encounters();partial.human_defense_choices.reset();
    validate_opponent_area_shot_session_continuation(partial);validate_phase_session(partial);const auto before=encounter_bytes(partial);
    rejects([&]{(void)acknowledge_classic_area_dribble_encounters(partial,p);});
    require(encounter_bytes(partial)==before && partial.area_defense && !partial.human_defense_choices,
        "Unsupported four-known post46 entry fabricated a fifth choice or mutated the source");
    const auto wrong=entry();validate_phase_session(wrong);
    rejects([&]{(void)acknowledge_classic_area_dribble_encounters(wrong,p);});
    auto bad=encounters();bad.lifecycle.reset();rejects([&]{(void)acknowledge_classic_area_dribble_encounters(bad,p);});
    bad=encounters();bad.area_defense->subtypes[0]=63;rejects([&]{(void)acknowledge_classic_area_dribble_encounters(bad,p);});
    bad=encounters();bad.special_move_context->prepared_strength32=std::uint16_t{0};
    rejects([&]{(void)acknowledge_classic_area_dribble_encounters(bad,p);});
    bad=encounters();bad.ball_trajectory=BallTrajectoryContext{};
    rejects([&]{(void)acknowledge_classic_area_dribble_encounters(bad,p);});
    auto replay=expected_encounters(encounters(),p);validate_phase_session(replay);
    rejects([&]{(void)acknowledge_classic_area_dribble_encounters(replay,p);});
}
void post46_both_codecs_retain_outer043d_and_raw620_until_the_real_field_opener() {
    const auto source=encounters();const auto saved=encounters_codec(source,*source.keeper_menu_action);
    const FieldEncounterPresentation p{0,0,std::uint8_t{1}};
    const auto n=acknowledge_classic_area_dribble_encounters(saved,p);const auto restored=encounters_codec(n,*source.keeper_menu_action);
    require(!restored.keeper_menu_action && restored.area_defense->blink==13 && restored.area_defense->pressed==128 &&
        restored.scheduling->selected_ids==source.scheduling->selected_ids &&
        restored.human_defense_choices->actions==source.human_defense_choices->actions &&
        restored.human_defense_choices->subtypes==source.human_defense_choices->subtypes &&
        restored.special_move_context->move_cost43f==80 && restored.special_move_context->defense_subtype43e==129 &&
        restored.special_move_context->flags448==0 && !restored.special_move_context->prepared_strength32,
        "Post46 codecs discarded physical history before new D3C7/C600 ownership");
}
void post46_preserves_valid_source_stale5fe_without_normalizing_ball_or_carrier_coordinates() {
    const auto source=encounters(true);require(source.current.field.ball_cell==6 && field_cell_at(48,96)!=6,
        "Stale5FE regression source accidentally has a coherent cell");
    validate_opponent_area_shot_session_continuation(source);validate_phase_session(source);
    const auto before=encounter_bytes(source);const FieldEncounterPresentation p{0,0,std::uint8_t{1}};
    const auto n=acknowledge_classic_area_dribble_encounters(source,p);
    require(n.current.field.ball_x==48 && n.current.field.ball_y==96 && n.current.field.ball_cell==6 &&
        encounter_bytes(n)==encounter_bytes(expected_encounters(source,p)) && encounter_bytes(source)==before,
        "803E/8041 handoff invented an owning5FE/E6EC store or moved the ball/carrier");
    (void)encounters_codec(n,*source.keeper_menu_action);
}
void route2_dribble_control_accepted_and_area_contact_excluded() {
    auto s=ready();s.action->menu_route=2;
    validate_classic_area_dribble_control(s);
    validate_phase_session(s);
    auto with_contact=s;with_contact.area_contact=AreaContactContext{};
    rejects([&]{validate_classic_area_dribble_control(with_contact);});
}
void restart_control_entry_with_retired_route2_action4_strips_boundary_cleanly() {
    auto s=ready();s.action->menu_route=2;s.action->cursor=120;
    s.keeper_area.reset();s.area_defense.reset();s.human_defense_choices.reset();
    s.current.field.elapsed=0;s.current.clock.ball_mode=0;s.recovery->x_jitter_control=0;s.recovery->attack_subtype=0;
    s.current.field.ball_x=132;s.current.field.ball_y=84;s.current.field.ball_cell=120;
    s.current.field.motion[field_motion_index(19)].x=static_cast<std::uint16_t>(132u<<8);
    s.current.field.motion[field_motion_index(19)].y=static_cast<std::uint16_t>(84u<<8);
    s.phase=FieldSessionPhase::restart_control_entry;
    s.boundary_restart=BoundaryRestartContext{};
    s.boundary_restart->caller=BoundaryRestartCaller::throw_in;
    s.boundary_restart->cursor624=std::uint8_t{120};
    s.boundary_restart->raw626=std::uint8_t{0};
    s.boundary_restart->depth627=std::uint8_t{0};
    s.boundary_restart->recipient5fc=std::uint8_t{19};
    s.area_ai_target=PhaseSessionState::AreaAiTarget{19,120,0};
    s.shot_flight=ShotFlightContext{0,120,0,false};
    s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>(132u<<8),static_cast<std::uint16_t>(84u<<8),0,0,0,1};
    s.saved_ball_flight_flag=1;
    s.area_special_cursor=0;
    require(!is_classic_area_dribble_control(s),"Boundary restart entry claimed by dribble control");
    const auto ctrl=prepare_session_control(s);
    require(ctrl.state.phase==FieldSessionPhase::control_ready && ctrl.state.boundary_restart.has_value(),
        "Restart control return lost its boundary context before validation");
    require(!is_classic_area_dribble_control(ctrl.state),
        "Boundary restart control_ready bypassed strip_retired_restart_control_bytes");
    validate_phase_session(ctrl.state);
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]{
        {"role",classifier_owns_general_low_control_states_and_excludes_current_area103},
        {"shared103",shared_e0df_accepts_the_actual103_source_and_preserves_life_raw_ids},
        {"entry",direct103_entry_applies_only_e0df_e233_writes_without_rng_movement_or_debits},
        {"generality",entry_is_general_over_away_carriers_and_ordinary_inside_coordinates},
        {"knownness_codecs",full_partial_and_unknown_hdc_views_roundtrip_without_fabricating_a_fifth},
        {"inactive_history",zero_count_keeps_arbitrary_raw_prefix_cursor_result_and_inactive_action_aliases},
        {"active_prefix",a_new_field_prefix_checks_only_its_active_ids_before_any_new_hdc_menu},
        {"normal_poll",normal_polling_preserves_old_history_through_the_first_real_clock_step},
        {"normal_field_scan",normal_field_selection_overwrites_active_ids_and_retains_inactive_tails_and_hdc},
        {"normal_goal_box_clock",normal_goal_box_clock_keeps_kickoff_and_physical_history},
        {"atomic",active_adapters_missing_contexts_and_replayed_entry_reject_atomically},
        {"e233_observation",coalesced_e233_observation_is_required_and_transported_independently_of_script30},
        {"post46_bridge",post46_bridge_stops_before_c600_and_preserves_every_unowned_physical_byte},
        {"post46_general",post46_bridge_uses_general_filtered_field_prefixes_without_compacting_hdc_again},
        {"post46_observation",post46_requires_actual_p_rejects_unused_effect_samples_and_applies_all_observed_aliases},
        {"post46_atomic",post46_rejects_partial_hdc_invalid_sources_and_replayed_entries_atomically},
        {"post46_codecs",post46_both_codecs_retain_outer043d_and_raw620_until_the_real_field_opener},
        {"post46_stale5fe",post46_preserves_valid_source_stale5fe_without_normalizing_ball_or_carrier_coordinates},
        {"route2_dribble_control",route2_dribble_control_accepted_and_area_contact_excluded},
        {"restart_control_route2_dribble",restart_control_entry_with_retired_route2_action4_strips_boundary_cleanly}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
