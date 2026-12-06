#include "captain/classic_away_area_menu_session.hpp"
#include "captain/classic_area_menu_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F>void rejects(F operation) {
    bool failed=false;try{operation();}catch(const std::invalid_argument&){failed=true;}
    require(failed,"Unsupported away menu operation was accepted");
}
PhaseSessionState fixture(std::uint8_t count=2) {
    PhaseSessionState s{};s.phase=FieldSessionPhase::keeper_area_prepared;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{7,1,216,91,9,153,7,96};
    s.recovery=RecoveryContext{2,128,77,1,0,221};s.control=ControlContext{9,64,3,88,123,109,11};
    s.scheduling=SchedulingContext{4,5,171,{1,2,77,88,99}};
    for(unsigned n=0;n<count && n<4;++n)s.scheduling->selected_ids[n]=static_cast<std::uint8_t>(n+1u);
    s.experience=ExperienceState{};s.experience->totals[0]=1234;s.experience->totals[10]=0x6d2b;
    s.score=MatchScoreContext{2,1,199};s.current.clock={150,2,128,0,129};
    auto& f=s.current.field;f.side=11;f.ball_owner=19;f.ball_x=76;f.ball_y=127;
    f.ball_cell=107;f.elapsed=3;f.selected_defenders=count;f.movement_region=129;
    f.random_first=134;f.random_second=30;
    for(auto& player:f.roster)player={2,4,100};f.roster[0]={33,0,100};f.roster[11]={82,0,100};
    for(unsigned i=0;i<f.motion.size();++i)
        f.motion[i]={76u<<8,127u<<8,0,static_cast<std::uint8_t>(i<count && i<4?0:7)};
    s.keeper_area=KeeperAreaContext{255};s.keeper_menu_action=std::uint8_t{8};
    s.area_defender_cursor=5;s.area_sequence_result=3;s.saved_ball_flight_flag=1;
    s.human_defense_choices=HumanDefenseChoices{};
    s.human_defense_choices->actions={4,3,2,1,6};s.human_defense_choices->subtypes={1,2,3,4,154};
    s.special_move_context=SpecialMoveSessionContext{};auto& x=*s.special_move_context;
    x.story_stage2b=std::uint8_t{3};x.flags448=std::uint8_t{129};x.cursor622=std::uint8_t{255};
    x.defense_effect445=std::uint8_t{169};x.defense_subtype43e=std::uint8_t{129};
    x.move_cost43f=std::uint16_t{0xbeef};x.prepared_strength32=std::uint16_t{3333};
    validate_saved_classic_area_menu(s);return s;
}
ShotContent content() {
    ShotContent c{};c.goal_area_keeper_cells=std::array<std::uint8_t,9>{};c.goal_area_keeper_cells->fill(239);
    c.goal_area_keeper_cells->at(0)=17;c.area_defense_menu=AreaDefenseMenuContent{};
    auto& m=*c.area_defense_menu;m.titles={22,23,24};m.directions[1]={3,2,6,5};m.directions[2]={4,2,6,5};
    m.field_icons=std::array<std::uint8_t,7>{41,42,43,44,45,46,47};
    m.home_keeper_directions=std::array<std::uint8_t,4>{0,1,2,3};
    m.home_keeper_icons=std::array<std::uint8_t,7>{51,52,53,54,55,56,57};return c;
}
ClassicAwayAreaMenuObservation observed() {
    ClassicAwayAreaMenuObservation o{};o.presentation={0,0,std::uint8_t{1}};o.blink620=std::uint8_t{5};return o;
}
std::string stamp(const PhaseSessionState& s) {
    std::ostringstream out;const auto put=[&](auto v){out<<static_cast<unsigned>(v)<<',';};
    const auto& f=s.current.field;
    put(s.phase);for(auto v:{f.side,f.ball_owner,f.ball_x,f.ball_y,f.ball_cell,f.elapsed,f.selected_defenders,f.random_first,f.random_second})put(v);
    for(auto v:s.scheduling->selected_ids)put(v);
    if(s.human_defense_choices){for(auto v:s.human_defense_choices->actions)put(v);for(auto v:s.human_defense_choices->subtypes)put(v);}
    if(s.area_defense){for(auto v:s.area_defense->actions)put(v);for(auto v:s.area_defense->subtypes)put(v);put(s.area_defense->blink);put(s.area_defense->pressed);}
    const auto& a=*s.action;for(auto v:{a.action,a.menu_route,a.cursor,a.flash_counter,a.auxiliary,a.move_effect,a.move_flags})put(v);put(a.power);
    put(s.recovery->opposing_player);put(s.recovery->attack_subtype);put(s.recovery->ball_variant);put(s.recovery->game_mode);
    put(s.current.clock.remaining);put(s.current.clock.extra_time);put(s.current.clock.ball_mode);
    put(s.control->facing);put(s.control->motion_requested);put(s.control->display_parameter);
    put(s.area_defender_cursor);put(s.area_sequence_result);put(s.experience->totals[10]);
    if(s.keeper_menu_action)put(*s.keeper_menu_action);
    if(s.special_move_context){const auto& x=*s.special_move_context;
        if(x.defense_subtype43e)put(*x.defense_subtype43e);if(x.move_cost43f)put(*x.move_cost43f);
        if(x.prepared_strength32)put(*x.prepared_strength32);}
    return out.str();
}
unsigned requests(const ActionMenuResult& result,ControlPresentationKind kind,std::uint8_t id) {
    unsigned count=0;for(const auto& r:result.presentation)if(r.kind==kind && r.id==id)++count;return count;
}
PhaseSessionState opened(std::uint8_t count=2) {return open_saved_classic_away_area_menu(fixture(count),content(),observed()).state;}
PhaseSessionState roundtrip(const PhaseSessionState& s) {
    validate_saved_classic_away_area_menu(s);std::ostringstream bare(std::ios::binary);write_phase_session(bare,s);
    std::istringstream input(bare.str(),std::ios::binary);
    auto m=std::make_unique<MatchRuntimeState>();m->session=load_phase_session(input);
    std::ostringstream again(std::ios::binary);write_phase_session(again,m->session);
    require(again.str()==bare.str(),"Away menu changed through CMJSESSION");
    m->retained_defense_action=m->session.keeper_menu_action;
    m->ball_fraction=MatchBallFraction{17,211};const MatchContentIdentity identity{{31}};
    std::ostringstream full(std::ios::binary);write_match_save(full,*m,identity);m.reset();
    std::istringstream matched(full.str(),std::ios::binary);
    const auto loaded=std::make_unique<MatchRuntimeState>(load_match_save(matched,identity));
    std::ostringstream second(std::ios::binary);write_match_save(second,*loaded,identity);
    require(second.str()==full.str() && loaded->ball_fraction && loaded->ball_fraction->x==17 && loaded->ball_fraction->y==211,
        "Away menu lost outer043D or fractional bytes through CMJMATCH");return loaded->session;
}
PhaseSessionState route2_fixture(std::uint8_t count=2,std::uint8_t ball_x=196) {
    auto s=fixture(count);s.action->menu_route=2;s.current.field.ball_x=ball_x;
    for(auto& motion:s.current.field.motion)motion.x=static_cast<std::uint16_t>(ball_x)<<8;
    validate_saved_classic_area_menu(s);return s;
}
void owning_classifier_handles_away_routes_without_stealing_foreign_roles() {
    auto s=fixture();require(is_saved_classic_away_area_menu(s),"Saved away route1 menu owner is unrepresented");
    auto r2=route2_fixture();require(is_saved_classic_away_area_menu(r2),"Saved away route2 menu owner is unrepresented");
    auto boundary=s;boundary.boundary_restart=BoundaryRestartContext{};
    require(!is_saved_classic_away_area_menu(boundary),"Saved away area role stole an active boundary caller");
    boundary=r2;boundary.boundary_restart=BoundaryRestartContext{};
    require(!is_saved_classic_away_area_menu(boundary),"Saved away route2 role stole an active boundary caller");
    validate_saved_classic_away_area_menu(s);validate_saved_classic_away_area_menu(r2);
    auto other=s;other.lifecycle.reset();require(!is_saved_classic_away_area_menu(other),"Legacy menu was captured by the new owner");
    other=r2;other.lifecycle.reset();require(!is_saved_classic_away_area_menu(other),"Legacy route2 menu was captured by the new owner");
    other=s;other.current.field.side=0;require(!is_saved_classic_away_area_menu(other),"Home menu was captured as away");
    other=r2;other.current.field.side=0;require(!is_saved_classic_away_area_menu(other),"Home route2 menu was captured as away");
    for(const std::uint8_t bad_route:{std::uint8_t{0},std::uint8_t{3}}) {
        other=s;other.action->menu_route=bad_route;
        require(!is_saved_classic_away_area_menu(other),"Foreign menu route was captured by saved away area menu");
    }
    for(const auto phase:{FieldSessionPhase::keeper_area_choices_done,FieldSessionPhase::keeper_area_defense_ready,
        FieldSessionPhase::keeper_area_defense_poll,FieldSessionPhase::keeper_area_defense_preparation,FieldSessionPhase::keeper_area_defense_complete}) {
        other=s;other.phase=phase;require(is_saved_classic_away_area_menu(other),"Saved away route1 menu operation has no positive owner");
        other=r2;other.phase=phase;require(is_saved_classic_away_area_menu(other),"Saved away route2 menu operation has no positive owner");
    }
}
void nonempty_opening_owns_only_four_action_bytes_and_actual_common_stores() {
    const auto s=fixture();const auto before=stamp(s);const auto result=open_saved_classic_away_area_menu(s,content(),observed());
    const auto& t=result.state;
    require(t.phase==FieldSessionPhase::keeper_area_defense_ready && t.area_defense && !t.action->cursor &&
        t.area_defense->actions==std::array<std::uint8_t,4>{255,255,255,255} &&
        t.area_defense->subtypes==std::array<std::uint8_t,4>{1,2,3,4} && t.area_defense->blink==5 &&
        t.action->flash_counter==91 && t.human_defense_choices->actions==std::array<std::uint8_t,5>{255,255,255,255,6} &&
        t.human_defense_choices->subtypes==s.human_defense_choices->subtypes,
        "D378 reset608/subtypes/fifth action/blink instead of only60B..60E and61E");
    require(!t.current.clock.ball_mode && !t.action->auxiliary && !t.control->facing && !t.control->motion_requested &&
        !t.control->display_parameter && t.experience->totals[10]==0x012b && !t.special_move_context->prepared_strength32 &&
        t.area_defender_cursor==5 && t.area_sequence_result==3 && t.recovery->attack_subtype==128 &&
        t.special_move_context->defense_subtype43e==129 && t.keeper_menu_action==8 && t.action->action==7 &&
        t.scheduling->selected_ids==s.scheduling->selected_ids && t.current.field.ball_cell==107 && stamp(s)==before,
        "Opener invented action/43E/history/cell writes or missed D575/D578 and actual VM8E clear");
    require(requests(result,ControlPresentationKind::script,47)==1 && requests(result,ControlPresentationKind::script,63)==0 &&
        requests(result,ControlPresentationKind::display,19)==1 && requests(result,ControlPresentationKind::display,23)==1,
        "Away route1 opener used route2 or omitted its real count/title UI");(void)roundtrip(t);
}
void keeper_insertion_rescans_before_goal_area_keeper() {
    auto s=fixture();s.current.field.ball_x=60;s.current.field.ball_y=124;s.current.field.random_first=0;
    for(unsigned i=0;i<2;++i){s.current.field.motion[i].x=60u<<8;s.current.field.motion[i].y=124u<<8;}
    const auto result=open_saved_classic_away_area_menu(s,content(),observed());
    require(result.state.current.field.selected_defenders==3 && result.state.scheduling->selected_ids==
        std::array<std::uint8_t,5>{0,1,2,88,99} && result.state.current.field.ball_cell==107 &&
        requests(result,ControlPresentationKind::display,13)==1,"848F failed its GK0 prepend after physical rescan");
    s.current.field.keepers[0].stun=3;
    const auto stunned=open_saved_classic_away_area_menu(s,content(),observed());
    require(stunned.state.current.field.selected_defenders==2 && requests(stunned,ControlPresentationKind::script,64)==1,
        "Stunned home goalkeeper was forced into the away attacking menu");
    s=fixture(4);s.scheduling->selected_ids={1,2,3,4,99};s.current.field.ball_x=60;s.current.field.ball_y=124;s.current.field.random_first=0;
    for(unsigned i=0;i<4;++i){s.current.field.motion[i].x=60u<<8;s.current.field.motion[i].y=124u<<8;}
    const auto full=open_saved_classic_away_area_menu(s,content(),observed());
    require(full.state.scheduling->selected_ids==s.scheduling->selected_ids && full.state.current.field.selected_defenders==4,
        "Keeper insertion overflowed the physical four-slot capacity");
}
void empty_prefix_returns_before_cursor_reset_ui_or_subtype_observations() {
    const auto s=fixture(0);auto c=content();c.area_defense_menu.reset();auto p=observed();p.blink620.reset();
    const auto out=open_saved_classic_away_area_menu(s,c,p);
    require(out.state.phase==FieldSessionPhase::keeper_area_choices_done && !out.state.area_defense &&
        out.state.action->cursor==216 && out.state.action->flash_counter==91 &&
        out.state.human_defense_choices->actions==s.human_defense_choices->actions &&
        out.state.human_defense_choices->subtypes==s.human_defense_choices->subtypes &&
        out.state.scheduling->selected_ids==s.scheduling->selected_ids && out.state.special_move_context->prepared_strength32==3333 &&
        !out.state.current.clock.ball_mode && !out.state.action->auxiliary && !out.state.control->display_parameter &&
        requests(out,ControlPresentationKind::display,17)==0,
        "Empty D378 fabricated cursor/HDC/UI writes or missed the preceding common clears");(void)roundtrip(out.state);
    auto unknown=s;unknown.human_defense_choices.reset();
    const auto absent=open_saved_classic_away_area_menu(unknown,c,p).state;
    require(!absent.human_defense_choices && !absent.area_defense && absent.action->cursor==216,
        "Empty menu invented unknown defensive storage");(void)roundtrip(absent);
}
void nonempty_history_requires_consumed_observations_and_never_fabricates_a_fifth() {
    auto s=fixture();s.human_defense_choices.reset();auto p=observed();
    rejects([&]{(void)open_saved_classic_away_area_menu(s,content(),p);});
    p.retained_subtypes606=std::array<std::uint8_t,4>{9,8,7,6};
    const auto out=open_saved_classic_away_area_menu(s,content(),p).state;
    require(out.area_defense && out.area_defense->subtypes==*p.retained_subtypes606 && !out.human_defense_choices &&
        out.area_defense->blink==5,"Partial raw606 observation fabricated full HDC/fifth bytes");(void)roundtrip(out);
    p.blink620.reset();rejects([&]{(void)open_saved_classic_away_area_menu(s,content(),p);});
    auto conflict=observed();conflict.retained_subtypes606=std::array<std::uint8_t,4>{1,2,99,4};
    rejects([&]{(void)open_saved_classic_away_area_menu(fixture(),content(),conflict);});
    s=fixture();s.area_defense=KeeperAreaDefenseContext{};s.area_defense->actions={4,3,2,1};
    s.area_defense->subtypes={1,2,3,4};s.area_defense->blink=37;
    conflict=observed();conflict.blink620=std::uint8_t{38};
    rejects([&]{(void)open_saved_classic_away_area_menu(s,content(),conflict);});
    conflict.blink620.reset();const auto retained=open_saved_classic_away_area_menu(s,content(),conflict).state;
    require(retained.area_defense->blink==37,"Opener replaced a known retained620 byte with a default");
}
void real_poll_priority_confirms_043d_and_442_before_catalog_without_43e_write() {
    auto s=opened();s=poll_saved_classic_away_area_menu(s,129,content()).state;
    require(s.phase==FieldSessionPhase::keeper_area_defense_poll && s.area_defense->actions[0]==3 &&
        !s.area_defense->subtypes[0] && s.action->flash_counter==192 && s.area_defense->blink==13 &&
        s.human_defense_choices->actions[0]==3 && !s.human_defense_choices->subtypes[0],
        "Real direction poll lost the owning row, raw reset or blink arithmetic");
    const auto confirmed=poll_saved_classic_away_area_menu(s,194,content()).state;
    require(confirmed.phase==FieldSessionPhase::keeper_area_defense_preparation && confirmed.action->cursor==0 &&
        confirmed.keeper_menu_action==3 && confirmed.recovery->opposing_player==1 && confirmed.area_defense->actions[0]==3 &&
        confirmed.special_move_context->defense_subtype43e==129,
        "A did not outrank B/direction or confirmation invented a raw43E store");
    const auto registered=register_saved_classic_away_area_choice(confirmed,content()).state;
    require(registered.phase==FieldSessionPhase::keeper_area_defense_poll && registered.action->cursor==1 &&
        !registered.area_defense->subtypes[0] && !registered.human_defense_choices->subtypes[0] &&
        registered.special_move_context->defense_subtype43e==129 && registered.special_move_context->move_cost43f==0xbeef &&
        registered.special_move_context->defense_effect445==169 && registered.action->power==96 &&
        registered.current.field.roster[1].stamina==100,"Empty D424 registered ordinary0 by loading/debiting or changing physical43E");
    (void)roundtrip(registered);
}
void completed_cursor_requires_another_a_and_backtracking_preserves_history() {
    auto s=opened();const auto c=content();
    for(unsigned slot=0;slot<2;++slot) {
        s=poll_saved_classic_away_area_menu(s,1,c).state;s=poll_saved_classic_away_area_menu(s,128,c).state;
        s=register_saved_classic_away_area_choice(s,c).state;
    }
    require(s.action->cursor==2 && s.phase==FieldSessionPhase::keeper_area_defense_poll,
        "Final registration skipped the original completed-prefix input boundary");
    // $1F:D45F..$D49F writes trailing $060B+count/$0606+count when cursor==count on direction input.
    const auto trailing=poll_saved_classic_away_area_menu(s,1,c).state;
    require(trailing.action->cursor==2 && trailing.area_defense->actions[2]==3 &&
        trailing.area_defense->subtypes[2]==0 && trailing.human_defense_choices->actions[2]==3 &&
        trailing.action->flash_counter==0 && trailing.human_defense_choices->actions[4]==6 &&
        trailing.human_defense_choices->subtypes[4]==154,"Trailing confirm-slot direction disagreed with 1F:D45F");
    const auto back=poll_saved_classic_away_area_menu(trailing,64,c).state;
    require(back.action->cursor==1 && back.human_defense_choices->actions[4]==6 &&
        back.human_defense_choices->subtypes[4]==154,"B backtracking erased fifth-slot history");
    const auto done=poll_saved_classic_away_area_menu(s,128,c).state;
    require(done.phase==FieldSessionPhase::keeper_area_defense_complete && done.action->cursor==2 &&
        done.action->action==7 && done.recovery->attack_subtype==128 && done.area_defender_cursor==5 && done.area_sequence_result==3,
        "Completed human menu selected AI early or normalized inactive attack/cursor/result bytes");(void)roundtrip(done);
}
void keeper_direction_row_and_all_high_empty_actions_skip_loader_and_energy() {
    auto s=fixture();s.current.field.ball_x=60;s.current.field.ball_y=124;s.current.field.random_first=0;
    for(unsigned i=0;i<2;++i){s.current.field.motion[i].x=60u<<8;s.current.field.motion[i].y=124u<<8;}
    s=open_saved_classic_away_area_menu(s,content(),observed()).state;
    s=poll_saved_classic_away_area_menu(s,8,content()).state;
    require(s.area_defense->actions[0]==3,"Keeper0 did not use its actual independent direction row");
    s=poll_saved_classic_away_area_menu(s,128,content()).state;
    const auto keeper=register_saved_classic_away_area_choice(s,content()).state;
    require(keeper.action->cursor==1 && keeper.recovery->opposing_player==0 && keeper.keeper_menu_action==3 &&
        keeper.current.field.roster[0].stamina==100 && keeper.special_move_context->defense_subtype43e==129,
        "Initial area keeper ordinary registration performed a normalGK loader or debit");
    for(const std::uint8_t action:{std::uint8_t{3},std::uint8_t{4},std::uint8_t{5},std::uint8_t{6}}) {
        auto c=content();c.area_defense_menu->directions[1][0]=action;
        auto field=poll_saved_classic_away_area_menu(opened(),1,c).state;
        field=poll_saved_classic_away_area_menu(field,128,c).state;
        const auto out=register_saved_classic_away_area_choice(field,c).state;
        require(out.action->cursor==1 && out.current.field.roster[1].stamina==100 &&
            out.special_move_context->defense_subtype43e==129,"High area action consumed an absent catalog/stat provider");
    }
}
void bounded_nonempty_catalog_and_invalid_owners_reject_atomically() {
    auto c=std::make_unique<ShotContent>(content());auto rules=std::make_shared<SpecialMoveContent>();rules->predicates={29,41,4,4,201,8};
    rules->dispatch={{0,1,2,3},{4,5,6},65,0};rules->home_keeper.action=2;
    rules->types[2].slots[6]={{1,{},SpecialMovePredicateKind::always,{}}};c->special_moves=rules;
    auto s=std::make_unique<PhaseSessionState>(poll_saved_classic_away_area_menu(opened(),2,*c).state);
    *s=poll_saved_classic_away_area_menu(*s,128,*c).state;
    const auto before=stamp(*s);rejects([&]{(void)register_saved_classic_away_area_choice(*s,*c);});
    require(stamp(*s)==before && s->phase==FieldSessionPhase::keeper_area_defense_preparation &&
        s->special_move_context->defense_subtype43e==129,"Pending nonempty chooser committed an unchosen raw subtype");
    const auto base=std::make_unique<PhaseSessionState>(fixture());const auto baseline=stamp(*base);
    auto bad=std::make_unique<PhaseSessionState>();
    for(unsigned which=0;which<5;++which) {
        *bad=*base;*c=content();auto p=observed();
        if(which==0)c->goal_area_keeper_cells.reset();
        if(which==1)bad->recovery->game_mode=4;
        if(which==2)p.presentation.facing=12;
        if(which==3)bad->action->menu_route=2;
        if(which==4)p.presentation.effect_random_first=std::uint8_t{0};
        rejects([&]{(void)open_saved_classic_away_area_menu(*bad,*c,p);});
    }
    require(stamp(*base)==baseline,"Rejected away opening mutated source aliases");
}
void route2_empty_opening_emits_script63_clear_overlay_and_reads_keepers0() {
    auto s=route2_fixture(0,196);s.current.field.ball_y=124;s.current.field.random_first=0;
    s.current.field.keepers[1].stun=1;s.current.field.keepers[1].penalty=24;
    auto c=content();c.goal_area_keeper_cells.reset();
    const auto opened_empty=open_saved_classic_away_area_menu(s,c,observed());
    require(opened_empty.state.phase==FieldSessionPhase::keeper_area_choices_done &&
        opened_empty.state.current.field.selected_defenders==0 &&
        opened_empty.presentation.size()==2 &&
        opened_empty.presentation[0].kind==ControlPresentationKind::script && opened_empty.presentation[0].id==63 &&
        opened_empty.presentation[1].kind==ControlPresentationKind::clear_overlay && opened_empty.presentation[1].id==0,
        "Route2 empty opening failed to emit Script63+clear_overlay or mirrored keeper0 into away goal area");
    (void)roundtrip(opened_empty.state);
    auto stunned=s;stunned.current.field.keepers[0].stun=1;
    const auto stun_res=open_saved_classic_away_area_menu(stunned,c,observed());
    require(requests(stun_res,ControlPresentationKind::script,63)==1 &&
        requests(stun_res,ControlPresentationKind::script,64)==1 &&
        requests(stun_res,ControlPresentationKind::script,65)==0 &&
        requests(stun_res,ControlPresentationKind::clear_overlay,0)==1,
        "Route2 opening did not read keepers[0] stun for Script64");
    auto penalized=s;penalized.current.field.keepers[0].penalty=24;
    const auto pen_res=open_saved_classic_away_area_menu(penalized,c,observed());
    require(requests(pen_res,ControlPresentationKind::script,63)==1 &&
        requests(pen_res,ControlPresentationKind::script,64)==0 &&
        requests(pen_res,ControlPresentationKind::script,65)==1 &&
        requests(pen_res,ControlPresentationKind::clear_overlay,0)==1,
        "Route2 opening did not read keepers[0] penalty for Script65");
}
void route2_full_flow_with_tackle_high_actions_and_defender_counts() {
    auto c=std::make_unique<ShotContent>(content());c->goal_area_keeper_cells.reset();
    auto empty_rules=std::make_shared<SpecialMoveContent>();empty_rules->predicates={29,41,4,4,201,8};
    empty_rules->dispatch={{0,1,2,3},{4,5,6},65,0};empty_rules->home_keeper.action=2;
    c->special_moves=empty_rules;
    auto base=std::make_unique<PhaseSessionState>();
    auto s=std::make_unique<PhaseSessionState>();
    auto res=std::make_unique<ActionMenuResult>();
    for(const std::uint8_t count:{std::uint8_t{1},std::uint8_t{2},std::uint8_t{3},std::uint8_t{4}}) {
        *base=route2_fixture(count,196);base->current.field.ball_y=124;base->current.field.random_first=0;
        *res=open_saved_classic_away_area_menu(*base,*c,observed());
        *s=res->state;
        require(s->phase==FieldSessionPhase::keeper_area_defense_ready &&
            s->current.field.selected_defenders==count && s->scheduling->selected_ids[0]==1 &&
            requests(*res,ControlPresentationKind::script,63)==1 &&
            requests(*res,ControlPresentationKind::script,47)==0 &&
            requests(*res,ControlPresentationKind::clear_overlay,0)==1 &&
            requests(*res,ControlPresentationKind::display,static_cast<std::uint8_t>(17u+count))==1 &&
            requests(*res,ControlPresentationKind::sprite,29)==count &&
            requests(*res,ControlPresentationKind::display,24)==1,
            "Route2 nonempty opening lost Script63, defender count, or titles[2]");
        const std::array<std::uint8_t,4> presses{1,2,4,8};
        const std::array<std::uint8_t,4> expected_actions{4,2,6,5};
        for(unsigned slot=0;slot<count;++slot) {
            *res=poll_saved_classic_away_area_menu(*s,presses[slot],*c);
            *s=res->state;
            require(s->phase==FieldSessionPhase::keeper_area_defense_poll &&
                s->area_defense->actions[slot]==expected_actions[slot],
                "Route2 did not use directions[2] = {4, 2, 6, 5}");
            *res=poll_saved_classic_away_area_menu(*s,128,*c);
            require(res->confirmed && res->state.phase==FieldSessionPhase::keeper_area_defense_preparation &&
                res->state.keeper_menu_action==expected_actions[slot] &&
                res->state.recovery->opposing_player==static_cast<std::uint8_t>(slot+1u),
                "Route2 A confirmation did not capture direction choice");
            *res=register_saved_classic_away_area_choice(res->state,*c);
            *s=res->state;
            require(s->phase==FieldSessionPhase::keeper_area_defense_poll &&
                s->action->cursor==static_cast<std::uint8_t>(slot+1u) &&
                !s->area_defense->subtypes[slot] &&
                requests(*res,ControlPresentationKind::sprite,static_cast<std::uint8_t>(41u+expected_actions[slot]))==1 &&
                (slot+1u<count ? requests(*res,ControlPresentationKind::display,24)==1 : requests(*res,ControlPresentationKind::display,24)==0),
                "Route2 ordinary registration failed for direction row 2");
        }
        *res=poll_saved_classic_away_area_menu(*s,64,*c);
        require(res->state.action->cursor==static_cast<std::uint8_t>(count-1u) &&
            requests(*res,ControlPresentationKind::display,24)==1,
            "Route2 B backtrack did not emit titles[2]");
        *res=poll_saved_classic_away_area_menu(res->state,128,*c);
        *s=register_saved_classic_away_area_choice(res->state,*c).state;
        *res=poll_saved_classic_away_area_menu(*s,128,*c);
        require(res->confirmed && res->state.phase==FieldSessionPhase::keeper_area_defense_complete &&
            res->state.action->cursor==count,"Route2 failed to reach keeper_area_defense_complete");
        (void)roundtrip(res->state);
    }
    auto rules=std::make_shared<SpecialMoveContent>();rules->predicates={29,41,4,4,201,8};
    rules->dispatch={{0,1,2,3},{4,5,6},65,0};rules->home_keeper.action=2;
    rules->types[2].slots[6]={{1,{},SpecialMovePredicateKind::always,{}}};c->special_moves=rules;
    *base=route2_fixture(2,196);base->recovery->ball_variant=1;
    *s=open_saved_classic_away_area_menu(*base,*c,observed()).state;
    *s=poll_saved_classic_away_area_menu(*s,2,*c).state;
    *s=poll_saved_classic_away_area_menu(*s,128,*c).state;
    const auto before_tackle=stamp(*s);
    rejects([&]{(void)register_saved_classic_away_area_choice(*s,*c);});
    require(stamp(*s)==before_tackle,
        "Route2 special tackle (action==2) failed to stop cleanly at pending chooser boundary or mutated input");
    *s=open_saved_classic_away_area_menu(*base,*c,observed()).state;
    for(const std::uint8_t press:{std::uint8_t{1},std::uint8_t{4},std::uint8_t{8}}) {
        auto polled=std::make_unique<PhaseSessionState>(poll_saved_classic_away_area_menu(*s,press,*c).state);
        *polled=poll_saved_classic_away_area_menu(*polled,128,*c).state;
        const auto reg=std::make_unique<PhaseSessionState>(register_saved_classic_away_area_choice(*polled,*c).state);
        require(reg->phase==FieldSessionPhase::keeper_area_defense_poll && reg->action->cursor==1 &&
            !reg->area_defense->subtypes[0],"Route2 actions 4/5/6 failed to bypass special catalog as empty");
    }
}
void route2_rejects_keeper_id_zero_and_out_of_area_coordinates_atomically() {
    const auto c=std::make_unique<ShotContent>(content());
    auto ready=std::make_unique<PhaseSessionState>(open_saved_classic_away_area_menu(route2_fixture(2,196),*c,observed()).state);
    auto polled=std::make_unique<PhaseSessionState>(poll_saved_classic_away_area_menu(*ready,1,*c).state);
    auto prep=std::make_unique<PhaseSessionState>(poll_saved_classic_away_area_menu(*polled,128,*c).state);
    auto step1=std::make_unique<PhaseSessionState>(register_saved_classic_away_area_choice(*prep,*c).state);
    *step1=poll_saved_classic_away_area_menu(*step1,4,*c).state;
    *step1=poll_saved_classic_away_area_menu(*step1,128,*c).state;
    *step1=register_saved_classic_away_area_choice(*step1,*c).state;
    auto done=std::make_unique<PhaseSessionState>(poll_saved_classic_away_area_menu(*step1,128,*c).state);
    step1.reset();
    auto bad=std::make_unique<PhaseSessionState>();
    for(const auto* base_ptr:{ready.get(),polled.get(),prep.get(),done.get()}) {
        for(unsigned slot=0;slot<2;++slot) {
            *bad=*base_ptr;bad->scheduling->selected_ids[slot]=0;
            if(bad->phase==FieldSessionPhase::keeper_area_defense_preparation && slot==bad->action->cursor)
                bad->recovery->opposing_player=0;
            rejects([&]{validate_saved_classic_away_area_menu(*bad);});
        }
    }
    *bad=route2_fixture(2,196);bad->scheduling->selected_ids[0]=0;
    const auto entry_stamp=stamp(*bad);
    rejects([&]{(void)open_saved_classic_away_area_menu(*bad,*c,observed());});
    require(stamp(*bad)==entry_stamp,"Rejected route2 id==0 opening mutated input");
    for(const std::uint8_t bad_x:{std::uint8_t{76},std::uint8_t{175}}) {
        *bad=route2_fixture(1,196);bad->current.field.ball_x=bad_x;
        const auto s0=stamp(*bad);rejects([&]{(void)open_saved_classic_away_area_menu(*bad,*c,observed());});
        require(stamp(*bad)==s0,"Rejected route2 low ball_x mutated input");
    }
    for(const std::uint8_t bad_y:{std::uint8_t{95},std::uint8_t{160}}) {
        *bad=route2_fixture(1,196);bad->current.field.ball_y=bad_y;
        rejects([&]{(void)open_saved_classic_away_area_menu(*bad,*c,observed());});
    }
    *bad=fixture(1);bad->current.field.ball_x=196;
    const auto s1=stamp(*bad);rejects([&]{(void)open_saved_classic_away_area_menu(*bad,*c,observed());});
    require(stamp(*bad)==s1,"Rejected route1 high ball_x mutated input");
}
void opening_rescans_radius10_for_both_routes() {
    auto c=std::make_unique<ShotContent>(content());
    auto s=std::make_unique<PhaseSessionState>(fixture(2));
    s->current.field.motion[0].status=1;s->current.field.motion[1].x=87u<<8;
    auto no_menu=std::make_unique<ShotContent>(*c);no_menu->area_defense_menu.reset();
    auto res=std::make_unique<ActionMenuResult>(open_saved_classic_away_area_menu(*s,*no_menu,observed()));
    require(res->state.phase==FieldSessionPhase::keeper_area_choices_done &&
        !res->state.current.field.selected_defenders && !res->state.area_defense,
        "Away route1 failed to rescan stale nonempty prefix down to keeper_area_choices_done");
    (void)roundtrip(res->state);

    *s=fixture(4);s->scheduling->selected_ids={1,2,3,4,99};
    s->current.field.ball_x=60;s->current.field.ball_y=124;s->current.field.random_first=0;
    for(auto& m:s->current.field.motion)m={60u<<8,124u<<8,0,7};
    s->current.field.motion[2]={60u<<8,124u<<8,0,0};
    s->current.field.motion[5]={69u<<8,124u<<8,0,0};
    s->current.field.motion[6]={70u<<8,124u<<8,0,0};
    *res=open_saved_classic_away_area_menu(*s,*c,observed());
    require(res->state.phase==FieldSessionPhase::keeper_area_defense_ready &&
        res->state.current.field.selected_defenders==3 &&
        res->state.scheduling->selected_ids==std::array<std::uint8_t,5>{0,3,6,4,99},
        "Away route1 did not rescan radius-10 defenders before GK0 insertion");
    (void)roundtrip(res->state);

    *s=route2_fixture(2,196);s->current.field.random_first=0;
    s->current.field.ball_y=124;
    for(auto& m:s->current.field.motion)m.status=1;
    *res=open_saved_classic_away_area_menu(*s,*no_menu,observed());
    require(res->state.phase==FieldSessionPhase::keeper_area_choices_done &&
        !res->state.current.field.selected_defenders &&
        requests(*res,ControlPresentationKind::script,63)==1 &&
        requests(*res,ControlPresentationKind::clear_overlay,0)==1,
        "Away route2 failed to rescan stale nonempty prefix down to keeper_area_choices_done");
    (void)roundtrip(res->state);

    *s=route2_fixture(0,196);s->current.field.random_first=0;
    s->current.field.ball_y=124;
    s->current.field.motion[0]={196u<<8,124u<<8,0,1};
    s->current.field.motion[1]={196u<<8,124u<<8,0,0};
    s->current.field.motion[2]={206u<<8,124u<<8,0,0};
    s->current.field.motion[3]={196u<<8,133u<<8,0,0};
    *res=open_saved_classic_away_area_menu(*s,*c,observed());
    require(res->state.phase==FieldSessionPhase::keeper_area_defense_ready &&
        res->state.current.field.selected_defenders==2 &&
        res->state.scheduling->selected_ids==std::array<std::uint8_t,5>{2,4,77,88,99} &&
        requests(*res,ControlPresentationKind::script,63)==1 &&
        requests(*res,ControlPresentationKind::clear_overlay,0)==1,
        "Away route2 failed to rescan radius-10 defenders without GK0 insertion");
    (void)roundtrip(res->state);
}
void retained_special_cursor_625_opens_away_area_menu() {
    for(const std::uint8_t cursor:{std::uint8_t{1},std::uint8_t{8},std::uint8_t{64},std::uint8_t{65}}) {
        auto s=fixture();s.area_special_cursor=cursor;
        const auto out=open_saved_classic_away_area_menu(s,content(),observed()).state;
        require(out.phase==FieldSessionPhase::keeper_area_defense_ready && out.area_special_cursor==cursor,
            "Retained $0625 cursor blocked saved away area menu opening");
        validate_phase_session(out);
        (void)roundtrip(out);
    }
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]={
        {"role",owning_classifier_handles_away_routes_without_stealing_foreign_roles},
        {"opening",nonempty_opening_owns_only_four_action_bytes_and_actual_common_stores},
        {"keeper_insert",keeper_insertion_rescans_before_goal_area_keeper},
        {"empty",empty_prefix_returns_before_cursor_reset_ui_or_subtype_observations},
        {"knownness",nonempty_history_requires_consumed_observations_and_never_fabricates_a_fifth},
        {"poll_register",real_poll_priority_confirms_043d_and_442_before_catalog_without_43e_write},
        {"complete_back",completed_cursor_requires_another_a_and_backtracking_preserves_history},
        {"keeper_high",keeper_direction_row_and_all_high_empty_actions_skip_loader_and_energy},
        {"atomic_caps",bounded_nonempty_catalog_and_invalid_owners_reject_atomically},
        {"route2_empty_script63",route2_empty_opening_emits_script63_clear_overlay_and_reads_keepers0},
        {"route2_full_flow",route2_full_flow_with_tackle_high_actions_and_defender_counts},
        {"route2_rejects_id0_and_area",route2_rejects_keeper_id_zero_and_out_of_area_coordinates_atomically},
        {"rescan",opening_rescans_radius10_for_both_routes},
        {"retained_special_cursor_625",retained_special_cursor_625_opens_away_area_menu}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
