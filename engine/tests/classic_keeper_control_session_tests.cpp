#include "captain/classic_keeper_control_session.hpp"
#include "captain/classic_control_history.hpp"
#include "captain/classic_keeper_event_recovery.hpp"
#include "captain/defender_selection.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <array>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
using Phase=FieldSessionPhase;
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
template<class F>void rejects(F operation) {
    bool failed=false;try{operation();}catch(const std::invalid_argument&){failed=true;}
    require(failed,"Unsupported keeper control caller or observation was accepted");
}
std::string encode(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
PhaseSessionState decode(const std::string& raw) {
    std::istringstream in(raw,std::ios::binary);return load_phase_session(in);
}
void place(PhaseSessionState& s,std::uint8_t x,std::uint8_t y) {
    auto& f=s.current.field;f.ball_x=x;f.ball_y=y;f.ball_cell=field_cell_at(x,y);
    auto& owner=f.motion[field_motion_index(f.ball_owner)];
    owner.x=static_cast<std::uint16_t>((unsigned(x)<<8)|47u);
    owner.y=static_cast<std::uint16_t>((unsigned(y)<<8)|95u);
    auto& nearest=f.motion[field_motion_index(3)];
    nearest.x=static_cast<std::uint16_t>((unsigned(x)<<8)|17u);
    nearest.y=static_cast<std::uint16_t>((unsigned(y)<<8)|211u);
}
PhaseSessionState race(std::uint8_t side=11,bool winner=true) {
    PhaseSessionState s{};s.phase=Phase::keeper_event_field_pending;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{1,1,2,91,0,252,153,80};s.recovery=RecoveryContext{};
    s.recovery->opposing_player=2;s.recovery->ball_variant=2;s.recovery->x_jitter_control=77;
    s.control=ControlContext{3,64,4,0,513,9,7};s.scheduling=SchedulingContext{3,1,0,{2,4,227,191,83}};
    s.keeper_area=KeeperAreaContext{255};s.keeper_menu_action=std::uint8_t{2};
    s.experience=ExperienceState{};s.experience->totals[0]=1234;s.experience->totals[10]=0x6a2b;
    s.score=MatchScoreContext{2,1,199};s.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,80};
    s.area_defense=KeeperAreaDefenseContext{};s.area_defense->actions={5,5,253,244};
    s.area_defense->subtypes={37,38,127,255};s.area_defense->blink=197;s.area_defense->pressed=128;
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={5,5,253,244,6};
    s.human_defense_choices->subtypes={37,38,127,255,83};
    s.special_move_context=SpecialMoveSessionContext{};auto& c=*s.special_move_context;
    c.story_stage2b=std::uint8_t{3};c.flags448=std::uint8_t{0};c.cursor622=std::uint8_t{7};
    c.defense_effect445=std::uint8_t{0};c.defense_subtype43e=std::uint8_t{0};c.move_cost43f=std::uint16_t{80};
    s.area_defender_cursor=2;s.area_sequence_result=static_cast<std::uint8_t>(winner?1:0);s.saved_ball_flight_flag=1;
    s.clearance_race=ClearanceRaceContext{static_cast<std::uint8_t>(winner?2:0),17,4};
    auto& f=s.current.field;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side?17:4);
    f.selected_defenders=2;f.elapsed=static_cast<std::uint8_t>(winner?1:0);f.random_first=173;f.random_second=211;
    for(auto& p:f.roster)p={2,0,440};
    for(auto& p:f.motion){p.x=static_cast<std::uint16_t>((172u<<8)|19u);p.y=static_cast<std::uint16_t>((92u<<8)|233u);p.target_cell=50;}
    f.motion[field_motion_index(8)].status=9;place(s,108,124);
    s.current.clock={130,5,0,0,0};validate_classic_keeper_event_recovery(s);return s;
}
PhaseSessionState contact(std::uint8_t result,std::uint8_t side=0) {
    auto s=race(side);s.clearance_race.reset();s.area_defender_cursor=0;s.area_sequence_result=result;
    s.current.field.selected_defenders=static_cast<std::uint8_t>(result==2?0:2);s.current.field.elapsed=0;
    s.area_contact=AreaContactContext{0,2,0,0,25,50,12,3,53,result,false};
    s.recovery->opposing_player=2;s.special_move_context->move_cost43f=std::uint16_t{50};
    if(result==3) {
        s.current.field.side=0;s.current.field.ball_owner=2;place(s,68,142);
        auto& owner=s.current.field.motion[field_motion_index(2)];
        owner.x=static_cast<std::uint16_t>((76u<<8)|47u);owner.y=static_cast<std::uint16_t>((126u<<8)|95u);
    }
    validate_classic_keeper_event_recovery(s);return s;
}
PhaseSessionState pending(PhaseSessionState s) {s.phase=Phase::keeper_event_control_presentation;return s;}
FieldEncounterPresentation observed(std::uint8_t side) {return {static_cast<std::uint8_t>(side?0:64),0,std::uint8_t{1}};}
PhaseSessionState codec(const PhaseSessionState& s) {
    validate_phase_session(s);const auto raw=encode(s);const auto n=decode(raw);
    require(encode(n)==raw,"Keeper control CMJSESSION changed its retained caller or physical history");
    MatchRuntimeState m{};m.session=n;m.mode=MatchTimingMode::original_backed;m.random_values_known=false;
    m.retained_defense_action=s.keeper_menu_action;m.ball_fraction=MatchBallFraction{17,211};
    const MatchContentIdentity identity{{79}};std::ostringstream saved(std::ios::binary);write_match_save(saved,m,identity);
    std::istringstream input(saved.str(),std::ios::binary);const auto resumed=load_match_save(input,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,resumed,identity);
    require(saved.str()==again.str() && resumed.retained_defense_action==s.keeper_menu_action &&
        resumed.ball_fraction->x==17 && resumed.ball_fraction->y==211 && encode(resumed.session)==raw,
        "Keeper control CMJMATCH lost inactive043D, caller provenance or external LOW fractions");
    return resumed.session;
}
void request_is(const ControlSetupResult& out,std::uint8_t script) {
    require(out.presentation.size()==1 && out.presentation[0].kind==ControlPresentationKind::script &&
        out.presentation[0].id==script && !out.presentation[0].slot && !out.defender && !out.special_owner_cleared,
        "Keeper control begin invented numeric work or chose the wrong owning caller request");
}
void begin_is(const PhaseSessionState& s,std::uint8_t script) {
    const auto before=encode(s);const auto out=begin_classic_keeper_control(s);request_is(out,script);
    require(out.state.phase==Phase::keeper_event_control_presentation,"Caller did not stop at its genuine610 boundary");
    auto back=out.state;back.phase=Phase::keeper_event_field_pending;
    require(encode(back)==before && encode(s)==before,"Begin changed608 bytes before the actual E0DF/presentation writer");
    validate_classic_keeper_control(out.state);(void)codec(out.state);
}
PhaseSessionState expected_control(const PhaseSessionState& s,const FieldEncounterPresentation& p) {
    auto n=s;auto& f=n.current.field;const auto& owner=f.motion[field_motion_index(f.ball_owner)];
    f.ball_x=static_cast<std::uint8_t>(owner.x>>8);f.ball_y=static_cast<std::uint8_t>(owner.y>>8);
    f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.movement_region=255;f.selected_defenders=0;
    n.current.clock.ball_mode=128;n.current.clock.script_flags=128;n.recovery->ball_variant=0;
    n.control->decision_timer=10;n.control->travel_accumulator=0;n.control->display_parameter=2;
    n.control->facing=p.facing;n.control->motion_requested=p.motion;
    n.experience->totals[10]=static_cast<std::uint16_t>((n.experience->totals[10]&255u)|
        (unsigned(p.display_flags.value_or(std::uint8_t{1}))<<8));
    if(f.side==11) {
        n.recovery->opposing_player=0;n.control->controlled_player=3;n.control->last_carrier_cell=f.ball_cell;
        f.motion[field_motion_index(f.ball_owner)].target_cell=5;
    }
    if(!n.special_move_context)n.special_move_context=SpecialMoveSessionContext{};
    n.special_move_context->retained_area_counter61a=n.keeper_area->selection_counter;n.keeper_area.reset();
    n.area_contact.reset();n.clearance_race.reset();n.area_ai_target.reset();n.keeper_decision.reset();
    n.phase=Phase::control_ready;return n;
}
void e233_requests(const ControlSetupResult& out,std::uint8_t side) {
    const std::array<ControlPresentationKind,8> kinds{ControlPresentationKind::display,ControlPresentationKind::display,
        ControlPresentationKind::script,ControlPresentationKind::field_map,ControlPresentationKind::display,
        ControlPresentationKind::display,ControlPresentationKind::display,ControlPresentationKind::display};
    const std::array<std::uint8_t,8> away{0,1,30,0,49,50,49,50};
    const std::array<std::uint8_t,6> home{0,1,30,0,48,48};
    require(out.presentation.size()==(side?away.size():home.size()),"Control ACK repeated a preliminary caller script or omitted E233 work");
    for(unsigned i=0;i<out.presentation.size();++i)
        require(out.presentation[i].kind==kinds[i] && out.presentation[i].id==(side?away[i]:home[i]) && !out.presentation[i].slot,
            "Control ACK changed the actual E233/fieldmap/status request order");
}
ControlSetupResult ack_is(const PhaseSessionState& s,const FieldEncounterPresentation& p) {
    const auto before=encode(s);const auto out=prepare_classic_keeper_control(s,p);const auto expected=expected_control(s,p);
    require(encode(out.state)==encode(expected) && encode(s)==before,
        "Control ACK changed clock/RNG/XP/energy/power/cost/32/history or failed an actual E0DF/E233 write");
    require(is_saved_classic_control(out.state) && !out.state.keeper_area && !out.state.area_contact &&
        !out.state.clearance_race && !out.state.area_ai_target && !out.special_owner_cleared,
        "Control ACK retained active keeper caller caches or lost general low-control ownership");
    if(s.current.field.side==11)require(out.defender && out.defender->player_id==3,"Away control skipped actual CE99 nearest-player selection");
    else require(!out.defender,"Home control invented an away CE99 selection");
    e233_requests(out,s.current.field.side);(void)codec(out.state);return out;
}
void classifier_owns610_only_and_excludes_legacy_or_missing_owners() {
    for(const auto& source:{race(),race(0),race(0,false),contact(2),contact(3)}) {
        require(!is_classic_keeper_control(source),"Control classifier captured active608 recovery");
        auto s=pending(source);require(is_classic_keeper_control(s),"Actual610 caller has no control owner");
        s.phase=Phase::control_ready;require(!is_classic_keeper_control(s),"Pending610 classifier captured general low control");
    }
    auto s=pending(race());s.lifecycle.reset();require(!is_classic_keeper_control(s),"Legacy state acquired a LIFE control owner");
    s=pending(race());s.keeper_area.reset();require(!is_classic_keeper_control(s),"Missing area61A owner acquired610");
    s=pending(race());s.action.reset();require(!is_classic_keeper_control(s),"Missing action acquired610");
}
void validator_reuses_retained608_provenance_without_global_recursion() {
    for(const auto& source:{race(),race(0),race(11,false),race(0,false),contact(2),contact(2,11),contact(3)}) {
        validate_classic_keeper_event_recovery(source);const auto s=pending(source);validate_classic_keeper_control(s);
        (void)codec(s);
    }
    auto bad=pending(race());bad.clearance_race.reset();rejects([&]{validate_classic_keeper_control(bad);});
    bad=pending(race());bad.area_contact=AreaContactContext{};rejects([&]{validate_classic_keeper_control(bad);});
    bad=pending(race());bad.special_move_context->prepared_strength32=std::uint16_t{0};
    rejects([&]{validate_classic_keeper_control(bad);});
}
void winner_begin_requests28_or62_without_consuming_history_or_rng() {begin_is(race(),28);begin_is(race(0),62);}
void recovery_begin_requests44_for_timeout_and_result2_on_either_side() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {begin_is(race(side,false),44);begin_is(contact(2,side),44);}
}
void direct_interception_inside_goal_area_bypasses801e_and_preliminary_scripts() {
    const auto s=contact(3);begin_is(s,30);const auto out=ack_is(pending(s),observed(0));
    require(out.state.current.field.ball_x==76 && out.state.current.field.ball_y==126 &&
        out.state.current.field.ball_cell==field_cell_at(76,126) && out.state.recovery->opposing_player==2 &&
        out.state.control->controlled_player==4 && out.state.control->last_carrier_cell==0,
        "Direct C60F repeated area selection/movement or replaced inactive home control bytes");
    auto nonarea=s;place(nonarea,116,156);validate_classic_keeper_event_recovery(nonarea);begin_is(nonarea,30);
}
void winner_and_recovery_routes_do_not_use_a_sampled_player_or_coordinate_whitelist() {
    const std::array<std::array<std::uint8_t,2>,3> points{{{52,84},{116,148},{172,172}}};
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(std::uint8_t slot=1;slot<=10;++slot)
    for(const auto& xy:points) {
        auto s=race(side);s.current.field.ball_owner=static_cast<std::uint8_t>(side+slot);
        if(side)s.clearance_race->active_candidate=s.current.field.ball_owner;
        else s.clearance_race->opposing_candidate=s.current.field.ball_owner;
        place(s,xy[0],xy[1]);validate_classic_keeper_event_recovery(s);begin_is(s,static_cast<std::uint8_t>(side?28:62));
    }
}
void shared_e0df_admits_actual610_and_retires_only_logical_caller_contexts() {
    for(const auto& s:{pending(race()),pending(race(0)),pending(contact(3))}) {
        validate_classic_keeper_control(s);const auto before=encode(s);const auto out=prepare_session_control(s);
        const auto p=observed(s.current.field.side);const auto expected=expected_control(s,p);
        require(encode(out.state)==encode(expected) && encode(s)==before,
            "Shared E0DF rejected actual610, substituted a phase or discarded physical61A/HDC/043D history");
        // This is numeric setup, not evidence of a VM script30 return.
        (void)codec(out.state);
    }
}
void home_ack_preserves_old_opponent_controlled_player_and617() {
    for(const auto& source:{race(0),race(0,false),contact(2),contact(3)}) {
        const auto out=ack_is(pending(source),observed(0));
        require(out.state.recovery->opposing_player==source.recovery->opposing_player &&
            out.state.control->controlled_player==source.control->controlled_player &&
            out.state.control->last_carrier_cell==source.control->last_carrier_cell,
            "Home E0DF rewrote inactive442/5FD/617 as current owner or cell");
    }
}
void away_ack_performs_ce99_and_asymmetric_control_without_c606_or_repreparation() {
    for(const auto& source:{race(),race(11,false),contact(2,11)}) {
        const auto out=ack_is(pending(source),observed(11));
        require(out.state.control->controlled_player==3 && !out.state.recovery->opposing_player &&
            out.state.control->last_carrier_cell==out.state.current.field.ball_cell &&
            out.state.current.field.motion[field_motion_index(out.state.current.field.ball_owner)].target_cell==5,
            "Away E127/CE99/E145 failed its own writes");
    }
}
void ack_applies_explicit_coalesced_p_instead_of_inventing_a_script30_return() {
    auto s=pending(race());const FieldEncounterPresentation p{64,9,std::uint8_t{7}};const auto out=ack_is(s,p);
    require(out.state.control->facing==64 && out.state.control->motion_requested==9 &&
        out.state.experience->totals[10]==0x072b,"Actual coalesced P was replaced by numeric E233 defaults");
}
void sparse_hdc_and_special_knownness_survive610_and_both_codecs() {
    for(unsigned view=0;view<3;++view)for(const bool sparse:{false,true}) {
        auto source=race();if(view)source.human_defense_choices.reset();
        if(view==2){source.area_defense.reset();source.current.field.selected_defenders=0;source.area_defender_cursor=216;}
        if(sparse)source.special_move_context.reset();
        validate_classic_keeper_event_recovery(source);const auto saved=codec(pending(source));
        const auto next=ack_is(saved,observed(11)).state;
        require(next.human_defense_choices.has_value()==(view==0) && next.area_defense.has_value()==(view<2) &&
            next.area_defender_cursor==source.area_defender_cursor && next.area_sequence_result==source.area_sequence_result &&
            next.scheduling->selected_ids==source.scheduling->selected_ids &&
            next.special_move_context && next.special_move_context->retained_area_counter61a==255 &&
            !next.special_move_context->prepared_strength32 && next.special_move_context->flags448.has_value()!=sparse,
            "Control fabricated a fifth HDC/32/flags value, lost four-known history or normalized raw616/601");
    }
}
void bad_ack_observations_and_wrong_area_begin_reject_atomically() {
    const auto s=pending(race());const auto before=encode(s);
    rejects([&]{(void)prepare_classic_keeper_control(s);});
    auto p=observed(11);p.facing=1;rejects([&]{(void)prepare_classic_keeper_control(s,p);});
    p=observed(11);p.effect_random_first=std::uint8_t{73};rejects([&]{(void)prepare_classic_keeper_control(s,p);});
    p=observed(11);p.result_effect_random_first=std::array<std::uint8_t,2>{37,222};
    rejects([&]{(void)prepare_classic_keeper_control(s,p);});
    require(encode(s)==before,"Rejected coalesced P mutated its caller, RNG, aliases or physical history");
    rejects([&]{(void)prepare_classic_keeper_control(race(),observed(11));});
    rejects([&]{(void)begin_classic_keeper_control(s);});
    for(auto source:{race(),race(0),race(11,false),race(0,false),contact(2),contact(2,11)}) {
        place(source,60,124);validate_classic_keeper_event_recovery(source);const auto raw=encode(source);
        rejects([&]{(void)begin_classic_keeper_control(source);});
        require(encode(source)==raw,"Rejected goal-area801E path changed its caller");
        auto wrong=pending(source);rejects([&]{validate_classic_keeper_control(wrong);});
    }
    auto outside_carrier=s;auto& owner=outside_carrier.current.field.motion[field_motion_index(outside_carrier.current.field.ball_owner)];
    owner.x=47u<<8;auto prior=outside_carrier;prior.phase=Phase::keeper_event_field_pending;
    validate_classic_keeper_event_recovery(prior);const auto raw=encode(prior);
    rejects([&]{(void)prepare_classic_keeper_control(outside_carrier,observed(11));});
    auto after=outside_carrier;after.phase=Phase::keeper_event_field_pending;
    require(encode(after)==raw,"Invalid carrier rejected after partially applying control setup");
}
void malformed610_codecs_and_writers_reject_without_partial_output() {
    const MatchContentIdentity identity{{79}};
    const auto atomic=[&](const PhaseSessionState& bad) {
        std::ostringstream bare(std::ios::binary);bare<<"unchanged";rejects([&]{write_phase_session(bare,bad);});
        require(bare.str()=="unchanged","Rejected610 phase writer emitted partial bytes");
        MatchRuntimeState m{};m.session=bad;m.mode=MatchTimingMode::original_backed;m.random_values_known=false;
        m.retained_defense_action=bad.keeper_menu_action;std::ostringstream saved(std::ios::binary);saved<<"unchanged";
        rejects([&]{write_match_save(saved,m,identity);});require(saved.str()=="unchanged","Rejected610 match writer emitted partial bytes");
    };
    auto bad=pending(race());bad.lifecycle.reset();atomic(bad);
    bad=pending(race());bad.special_move_context->retained_area_counter61a=std::uint8_t{0};atomic(bad);
    bad=pending(race());bad.special_move_context->prepared_strength32=std::uint16_t{0};atomic(bad);
    bad=pending(race());bad.clearance_race.reset();atomic(bad);
    bad=pending(race());bad.clearance_flight=ClearanceFlightContext{4};atomic(bad);
    bad=pending(race());bad.area_defense->actions[0]=4;atomic(bad);
    const auto raw=encode(codec(pending(contact(3))));
    rejects([&]{(void)decode(raw.substr(0,raw.size()-1));});rejects([&]{(void)decode(raw+std::string(1,'x'));});
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]{
        {"classifier",classifier_owns610_only_and_excludes_legacy_or_missing_owners},
        {"validator",validator_reuses_retained608_provenance_without_global_recursion},
        {"race",winner_begin_requests28_or62_without_consuming_history_or_rng},
        {"recovery",recovery_begin_requests44_for_timeout_and_result2_on_either_side},
        {"direct",direct_interception_inside_goal_area_bypasses801e_and_preliminary_scripts},
        {"general",winner_and_recovery_routes_do_not_use_a_sampled_player_or_coordinate_whitelist},
        {"shared610",shared_e0df_admits_actual610_and_retires_only_logical_caller_contexts},
        {"home",home_ack_preserves_old_opponent_controlled_player_and617},
        {"away",away_ack_performs_ce99_and_asymmetric_control_without_c606_or_repreparation},
        {"coalescedP",ack_applies_explicit_coalesced_p_instead_of_inventing_a_script30_return},
        {"knownness",sparse_hdc_and_special_knownness_survive610_and_both_codecs},
        {"api_atomic",bad_ack_observations_and_wrong_area_begin_reject_atomically},
        {"codec_atomic",malformed610_codecs_and_writers_reject_without_partial_output}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
