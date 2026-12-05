#include "captain/classic_area_menu_session.hpp"
#include "captain/action_menu.hpp"
#include "captain/field_encounter_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/special_move_session.hpp"
#include "captain/recovery_session.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {
using namespace captain;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F>void rejects(F run) {
    bool rejected=false;try{run();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Unsupported area menu operation was accepted");
}
PhaseSessionState fixture(std::uint8_t side=0,std::uint8_t route=1) {
    PhaseSessionState s{};s.phase=FieldSessionPhase::keeper_area_prepared;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{4};
    s.action=ActionContext{7,route,199,42,17,153,7,96};
    s.recovery=RecoveryContext{12,128,77,2,0,221};s.control=ControlContext{9,0,3,88,123,7,11};
    s.scheduling=SchedulingContext{};s.scheduling->selected_ids=side==0?
        std::array<std::uint8_t,5>{12,13,77,88,99}:std::array<std::uint8_t,5>{1,2,77,88,99};
    s.experience=ExperienceState{};s.experience->opponent_stage=1;s.experience->totals[10]=0x6d2b;
    s.score=MatchScoreContext{2,1,199};s.current.clock.remaining=150;s.current.clock.ball_mode=129;
    auto& f=s.current.field;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+8);f.ball_y=124;
    f.ball_x=(route==1)==(side==0)?196:60;f.ball_cell=207;f.selected_defenders=2;
    f.random_first=0;f.random_second=214;
    const auto hi=[](unsigned v){return static_cast<std::uint16_t>(v<<8);};
    if(side==0){for(unsigned i=10;i<12;++i)f.motion[i]={hi(f.ball_x),hi(f.ball_y),0,0};}
    else{for(unsigned i=0;i<2;++i)f.motion[i]={hi(f.ball_x),hi(f.ball_y),0,0};}
    s.keeper_area=KeeperAreaContext{};s.keeper_menu_action=std::uint8_t{8};
    s.area_defender_cursor=255;s.area_sequence_result=197;
    s.human_defense_choices=HumanDefenseChoices{};
    s.human_defense_choices->actions={4,3,255,255,6};s.human_defense_choices->subtypes={1,2,3,4,154};
    s.special_move_context=SpecialMoveSessionContext{};auto& c=*s.special_move_context;
    c.story_stage2b=std::uint8_t{4};c.flags448=std::uint8_t{129};c.cursor622=std::uint8_t{255};
    c.defense_effect445=std::uint8_t{169};c.defense_subtype43e=std::uint8_t{129};
    c.move_cost43f=std::uint16_t{0xbeef};c.prepared_strength32=std::uint16_t{3333};return s;
}
ShotContent content() {
    ShotContent c{};c.action_menu=ActionMenuContent{};c.action_menu->titles[1]=23;c.action_menu->backgrounds[1]=41;
    c.goal_area_keeper_cells=std::array<std::uint8_t,9>{};c.goal_area_keeper_cells->fill(239);
    c.goal_area_keeper_cells->at(0)=17;return c;
}
FieldEncounterPresentation observed(){return {64,0,std::uint8_t{1}};}
std::string stamp(const PhaseSessionState& s) {
    std::ostringstream o;const auto put=[&](auto x){o<<static_cast<unsigned>(x)<<',';};
    const auto& f=s.current.field;
    for(auto x:{static_cast<unsigned>(s.phase),unsigned(f.side),unsigned(f.ball_owner),unsigned(f.ball_x),unsigned(f.ball_y),
        unsigned(f.ball_cell),unsigned(f.selected_defenders),unsigned(s.area_defender_cursor),unsigned(s.area_sequence_result)})put(x);
    for(auto x:s.scheduling->selected_ids)put(x);for(auto x:s.human_defense_choices->actions)put(x);
    for(auto x:s.human_defense_choices->subtypes)put(x);
    const auto& a=*s.action;for(auto x:{a.action,a.menu_route,a.cursor,a.flash_counter,a.auxiliary,a.move_effect,a.move_flags})put(x);
    put(a.power);put(s.recovery->attack_subtype);put(s.recovery->ball_variant);put(s.recovery->game_mode);
    put(s.keeper_menu_action.value_or(0));put(s.current.clock.ball_mode);put(s.experience->totals[10]);
    put(s.control->facing);put(s.control->motion_requested);return o.str();
}
unsigned requests(const ActionMenuResult& r,ControlPresentationKind kind,std::uint8_t id) {
    unsigned n=0;for(const auto& x:r.presentation)if(x.kind==kind && x.id==id)++n;return n;
}
void classifier_is_explicit() {
    auto s=fixture();require(is_saved_classic_area_menu(s),"Typed65 not recognized");
    auto boundary=s;boundary.boundary_restart=BoundaryRestartContext{};
    require(!is_saved_classic_area_menu(boundary),"Saved area role stole an active boundary caller");
    s.phase=FieldSessionPhase::keeper_interaction;require(is_saved_classic_area_menu(s),"Typed7 not recognized");
    s.phase=FieldSessionPhase::human_action_menu;require(is_saved_classic_area_menu(s),"Typed home18 not recognized");
    s.phase=FieldSessionPhase::attack_choice_pending;require(is_saved_classic_area_menu(s),"Typed home19 not recognized");
    s.current.field.side=11;require(!is_saved_classic_area_menu(s),"Away human-menu role incorrectly admitted");
    s=fixture();s.lifecycle.reset();require(!is_saved_classic_area_menu(s),"Legacy65 acquired new validator");
}
void all_four_prepared_roles_preserve_inactive_bytes() {
    for(const auto side:{0,11})for(const auto route:{1,2}) {
        const auto s=fixture(static_cast<std::uint8_t>(side),static_cast<std::uint8_t>(route));
        validate_saved_classic_area_menu(s);
    }
}
void recovered_input_owns_only_the_geometry_gate() {
    for(const auto side:{0,11})for(const auto route:{1,2}) {
        auto s=fixture(static_cast<std::uint8_t>(side),static_cast<std::uint8_t>(route));
        s.phase=FieldSessionPhase::keeper_interaction;s.keeper_area.reset();s.action->menu_route=199;
        validate_saved_classic_area_menu(s);
        auto bad=s;bad.current.field.ball_x=175;rejects([&]{validate_saved_classic_area_menu(bad);});
        bad=s;bad.current.field.ball_y=160;rejects([&]{validate_saved_classic_area_menu(bad);});
        bad=s;bad.current.field.ball_y=95;rejects([&]{validate_saved_classic_area_menu(bad);});
    }
}
void opening_preserves_aliases_and_rescans_radius10() {
    const auto s=fixture();const auto before=stamp(s);const auto r=open_saved_classic_home_area_menu(s,content(),observed());
    const auto& t=r.state;require(t.phase==FieldSessionPhase::human_action_menu && t.action->menu_route==1 &&
        t.recovery->ball_variant==2 && t.current.field.ball_cell==207 && t.area_defender_cursor==255 && t.area_sequence_result==197,
        "Opening rewrote retained geometry, variant or cursor/result");
    require(t.current.field.selected_defenders==3 && t.scheduling->selected_ids==std::array<std::uint8_t,5>{11,12,13,88,99},
        "Home route1 opening lost rescanned defenders, keeper insertion, or inactive prefix tails");
    require(t.action->action==7 && t.recovery->attack_subtype==128 && t.keeper_menu_action==8 &&
        t.special_move_context->defense_subtype43e==129 && t.special_move_context->move_cost43f==0xbeef &&
        t.special_move_context->cursor622==255 && !t.special_move_context->prepared_strength32 &&
        t.human_defense_choices->actions==s.human_defense_choices->actions && t.human_defense_choices->subtypes==s.human_defense_choices->subtypes,
        "Opening normalized inactive action/HDC/cost history or fabricated prepared32");
    require(!t.current.clock.ball_mode && !t.action->auxiliary && !t.action->cursor && t.action->flash_counter==42 &&
        t.control->facing==64 && !t.control->motion_requested && t.experience->totals[10]==0x012b && stamp(s)==before,
        "Opening missed actual C600/menu/P writers or changed source");
    require(requests(r,ControlPresentationKind::script,47)==1 && requests(r,ControlPresentationKind::script,63)==0 &&
        requests(r,ControlPresentationKind::display,23)==1 && requests(r,ControlPresentationKind::display,41)==1,
        "Home route1 opening used the wrong script or menu rows");
}
void keeper_insertion_respects_rng_capacity_and_status() {
    auto s=fixture();s.current.field.random_first=134;const auto no=open_saved_classic_home_area_menu(s,content(),observed());
    require(no.state.current.field.selected_defenders==2 && no.state.scheduling->selected_ids==s.scheduling->selected_ids,
        "Keeper was forced despite actual selection predicate");
    s=fixture();s.current.field.selected_defenders=5;s.scheduling->selected_ids={12,13,14,15,16};
    for(unsigned i=10;i<15;++i)s.current.field.motion[i]={static_cast<std::uint16_t>(unsigned(s.current.field.ball_x)<<8),
        static_cast<std::uint16_t>(unsigned(s.current.field.ball_y)<<8),0,0};
    require(open_saved_classic_home_area_menu(s,content(),observed()).state.scheduling->selected_ids==s.scheduling->selected_ids,
        "Keeper insertion overflowed full prefix");
    s=fixture();s.current.field.keepers[1].stun=3;
    const auto stunned=open_saved_classic_home_area_menu(s,content(),observed());
    require(stunned.state.current.field.selected_defenders==2 && requests(stunned,ControlPresentationKind::script,64)==1 &&
        requests(stunned,ControlPresentationKind::script,65)==0,"Stunned keeper selection or64 precedence differs");
}
void penalty_announcement_consumes_count_before_first_id() {
    auto s=fixture();s.current.field.keepers[1].penalty=24;
    const auto inserted=open_saved_classic_home_area_menu(s,content(),observed());
    require(requests(inserted,ControlPresentationKind::script,65)==0,"Active first GK did not suppress penalty65");
    s.current.field.random_first=134;const auto not_inserted=open_saved_classic_home_area_menu(s,content(),observed());
    require(requests(not_inserted,ControlPresentationKind::script,65)==1,"Field-first route1 skipped penalty65");
    s.current.field.selected_defenders=0;s.scheduling->selected_ids[0]=11;
    s.current.field.motion[10].status=1;s.current.field.motion[11].status=1;
    const auto inactive=open_saved_classic_home_area_menu(s,content(),observed());
    require(requests(inactive,ControlPresentationKind::script,65)==1,
        "Inactive601 GK incorrectly suppressed65 when600 was zero");
}
void rescan_runs_unconditionally_before_goal_area_keeper() {
    auto s=fixture();s.current.field.selected_defenders=0;
    s.scheduling->selected_ids={77,78,79,80,99};
    for(auto& m:s.current.field.motion)m={};
    const auto bx=static_cast<unsigned>(s.current.field.ball_x);const auto by=static_cast<unsigned>(s.current.field.ball_y);
    const auto hi=[](unsigned v){return static_cast<std::uint16_t>(v<<8);};
    s.current.field.motion[10]={hi(bx),hi(by),0,0};
    s.current.field.motion[11]={hi(bx+9u),hi(by),0,0};
    s.current.field.motion[12]={hi(bx),hi(by-9u),0,0};
    s.current.field.motion[13]={hi(bx),hi(by),0,2};
    s.current.field.motion[14]={hi(bx+10u),hi(by),0,0};
    const auto stale_empty=open_saved_classic_home_area_menu(s,content(),observed());
    require(stale_empty.state.current.field.selected_defenders==4 &&
        stale_empty.state.scheduling->selected_ids==std::array<std::uint8_t,5>{11,12,13,14,99},
        "Home route1 failed to rescan radius-10 defenders before keeper insertion");

    auto stale_full=fixture();stale_full.current.field.selected_defenders=5;
    stale_full.scheduling->selected_ids={12,13,14,15,16};
    for(auto& m:stale_full.current.field.motion)m={};
    stale_full.current.field.random_first=134;
    const auto cleared=open_saved_classic_home_area_menu(stale_full,content(),observed());
    require(cleared.state.current.field.selected_defenders==0 &&
        cleared.state.scheduling->selected_ids==stale_full.scheduling->selected_ids,
        "Home route1 kept stale nonempty count when physical field rescan was empty");
    stale_full.current.field.random_first=0;
    const auto freed_keeper=open_saved_classic_home_area_menu(stale_full,content(),observed());
    require(freed_keeper.state.current.field.selected_defenders==1 &&
        freed_keeper.state.scheduling->selected_ids==std::array<std::uint8_t,5>{11,13,14,15,16},
        "Select_goal_area_keeper used stale count instead of rescanned count");
}
void optional_presentation_knowledge_is_not_fabricated() {
    const auto s=fixture();auto p=observed();p.display_flags.reset();
    require(open_saved_classic_home_area_menu(s,content(),p).state.experience->totals[10]==0x6d2b,
        "Absent display observation became an invented store");
    p.display_flags=std::uint8_t{0};
    require(open_saved_classic_home_area_menu(s,content(),p).state.experience->totals[10]==0x002b,
        "Known-zero display observation was discarded");
    auto only=s;only.special_move_context=SpecialMoveSessionContext{};only.special_move_context->prepared_strength32=std::uint16_t{0};
    require(!open_saved_classic_home_area_menu(only,content(),p).state.special_move_context,
        "Retiring sole32 alias left empty unreadable context or fabricated another value");
}
void invalid_owners_and_missing_content_are_atomic() {
    const auto s=std::make_unique<PhaseSessionState>(fixture());const auto before=stamp(*s);
    const auto c=std::make_unique<ShotContent>(content());
    (void)open_saved_classic_home_area_menu(*s,*c,observed());
    auto bad=std::make_unique<PhaseSessionState>();
    auto missing=std::make_unique<ShotContent>();
    for(unsigned which=0;which<6;++which) {
        *bad=*s;*missing=*c;auto p=observed();
        switch(which) {
        case 0:missing->goal_area_keeper_cells.reset();break;case 1:missing->action_menu.reset();break;
        case 2:bad->recovery->game_mode=4;break;case 3:p.facing=12;break;
        case 4:bad->pending.emplace();break;default:bad->current.field.side=11;break;
        }rejects([&]{(void)open_saved_classic_home_area_menu(*bad,*missing,p);});
        require(stamp(*s)==before,"Rejected opening changed caller state");
    }
}
void saved_home_menu_choices_and_prefixes_are_bounded() {
    auto s=std::make_unique<PhaseSessionState>(fixture());s->phase=FieldSessionPhase::human_action_menu;s->action->cursor=0;validate_saved_classic_area_menu(*s);
    s->phase=FieldSessionPhase::attack_choice_pending;s->action->action=0;s->action->cursor=128;validate_saved_classic_area_menu(*s);
    auto bad=std::make_unique<PhaseSessionState>(*s);bad->current.field.selected_defenders=6;rejects([&]{validate_saved_classic_area_menu(*bad);});
    *bad=*s;bad->scheduling->selected_ids[0]=0;rejects([&]{validate_saved_classic_area_menu(*bad);});
    *bad=*s;bad->keeper_area->selection_counter=0;rejects([&]{validate_saved_classic_area_menu(*bad);});
    *bad=*s;bad->area_contact.emplace();rejects([&]{validate_saved_classic_area_menu(*bad);});
    auto ordinary=std::make_unique<PhaseSessionState>(*s);ordinary->action->action=1;ordinary->recovery->attack_subtype=0;
    ordinary->special_move_context->menu=begin_ordinary_move_inspection(ordinary->current.field.ball_owner,1);
    validate_special_move_menu_state(*ordinary->special_move_context->menu);
    validate_saved_classic_area_menu(*ordinary);
    auto shot=std::make_unique<PhaseSessionState>(*s);shot->current.field.roster[shot->current.field.ball_owner]={2,4,600};shot->recovery->attack_subtype=0;
    auto rules=std::make_unique<SpecialMoveContent>();rules->predicates={29,41,4,4,201,8};rules->dispatch={{0,1,2,3},{4,5,6},65,0};
    rules->home_keeper.action=2;rules->types[2].first_slot_kind=SpecialMoveFirstSlotKind::field_shot_list;
    rules->types[2].slots[0]={{5,{},SpecialMovePredicateKind::always,{}}};
    SpecialMoveSelectionInput q{};q.raw_type=2;q.ball_variant=shot->recovery->ball_variant;
    shot->special_move_context->menu=begin_special_move_menu(shot->current.field.ball_owner,q,*rules);
    shot->special_move_context->cursor622=shot->special_move_context->menu->chooser.cursor;
    validate_special_move_menu_state(*shot->special_move_context->menu);validate_saved_classic_area_menu(*shot);
    *bad=*shot;bad->special_move_context->menu->actor_slot=7;rejects([&]{validate_saved_classic_area_menu(*bad);});
    *bad=*shot;bad->special_move_context->menu->name_space=SpecialMoveNamespace::field_defense;
    rejects([&]{validate_saved_classic_area_menu(*bad);});
    *bad=*shot;bad->phase=FieldSessionPhase::keeper_area_prepared;rejects([&]{validate_saved_classic_area_menu(*bad);});
}

namespace observations {
using Ram=std::array<std::uint8_t,2048>;
unsigned word(const Ram& r,unsigned a){return unsigned(r[a])|(unsigned(r[a+1])<<8u);}
unsigned number(std::istream& input,unsigned maximum) {
    std::string token;require(bool(input>>token) && !token.empty() && token.size()<=10,"Missing bounded observation number");
    unsigned value=0;for(char c:token){require(c>='0' && c<='9',"Invalid observation number");
        const auto digit=unsigned(c-'0');require(digit<=maximum && value<=(maximum-digit)/10u,"Observation number overflow");
        value=value*10u+digit;}return value;
}
void tag(std::istream& input,const char* expected){std::string value;require(bool(input>>value) && value==expected,"Incorrect area observation tag");}
Ram decode(const std::string& hex) {
    require(hex.size()==4096,"Expected exact private2048-byte area RAM");
    const auto nibble=[](char c)->unsigned{if(c>='0'&&c<='9')return unsigned(c-'0');
        if(c>='a'&&c<='f')return unsigned(c-'a'+10);throw std::invalid_argument("Malformed area RAM hex");};
    Ram r{};for(unsigned i=0;i<r.size();++i)r[i]=static_cast<std::uint8_t>(16*nibble(hex[2*i])+nibble(hex[2*i+1]));return r;
}
Ram read_ram(std::istream& input){std::string hex;require(bool(input>>hex),"Missing area entry RAM");return decode(hex);}
void line_end(std::istream& input){std::string extra;require(!(input>>extra),"Trailing area observation fields");}
std::string line(){std::string value;require(bool(std::getline(std::cin,value)) && !value.empty(),"Missing area observation line");return value;}
PhaseSessionState captured(const Ram& r) {
    PhaseSessionState s{};
    auto& f = s.current.field;
    f.side = r[0x5fb]; f.ball_owner = r[0x441]; f.ball_x = r[0x635]; f.ball_y = r[0x637]; f.ball_cell = r[0x5fe];
    f.elapsed = r[0x5ff]; f.random_first = r[0xe2]; f.random_second = r[0xe3];
    f.selected_defenders = r[0x600]; f.movement_region = r[0x62a];
    f.teams = {{{r[0x2c], r[0x2d]}, {r[0x2e], r[0x2f]}}};
    for (unsigned id = 0; id != 22; ++id) {
        const auto b = 0x300u + id * 12u;
        f.roster[id] = {r[b], r[b + 3], static_cast<std::uint16_t>(word(r, b + 1))};
        if (id == 0 || id == 11) f.keepers[id == 0 ? 0 : 1] = {r[b + 5], r[b + 6], r[b + 7], r[b + 10]};
        else f.motion[field_motion_index(static_cast<std::uint8_t>(id))] = {
            static_cast<std::uint16_t>(word(r, b + 5)), static_cast<std::uint16_t>(word(r, b + 7)), r[b + 9], r[b + 10]};
    }
    s.current.clock = {static_cast<std::uint16_t>(word(r, 0x5f7)), r[0x5f9], r[0x63e], r[0x615], r[0x62d]};
    s.current.shared_recovery_flags = r[0x449]; s.current.shared_recovery_timer = r[0x44a];
    s.experience = ExperienceState{}; s.experience->campaign = r[0x2a]; s.experience->opponent_stage = r[0x26];
    for (unsigned i = 0; i != 11; ++i) s.experience->totals[i] = static_cast<std::uint16_t>(word(r, 0x454 + i * 2));
    s.recovery = RecoveryContext{r[0x442], r[0x43c], r[0x44c], r[0x44e], r[0x446], r[0x62c]};
    s.control = ControlContext{r[0x614], r[0x517], r[0x5fd], r[0x617], static_cast<std::uint16_t>(word(r, 0x642)), r[0x8e], r[0x532]};
    s.scheduling = SchedulingContext{r[0x613], r[0x618], r[0x44b], {}};
    for (unsigned i = 0; i != 5; ++i) s.scheduling->selected_ids[i] = r[0x601 + i];
    s.action = ActionContext{r[0x43b], r[0x621], r[0x61e], r[0x61f], r[0x628], r[0x444], r[0x443], static_cast<std::uint16_t>(word(r, 0x61c))};

    s.area_defender_cursor = r[0x616]; s.area_sequence_result = r[0x612]; s.saved_ball_flight_flag = r[0x61b];
    s.score=MatchScoreContext{r[0x28],r[0x29],r[0x629]};
    s.human_defense_choices=HumanDefenseChoices{};
    for(unsigned i=0;i<5;++i) {
        s.human_defense_choices->actions[i]=r[0x60b+i];
        s.human_defense_choices->subtypes[i]=r[0x606+i];
    }
    s.special_move_context=SpecialMoveSessionContext{};auto& context=*s.special_move_context;
    context.story_stage2b=r[0x2b];context.flags448=r[0x448];context.cursor622=r[0x622];
    context.defense_effect445=r[0x445];context.defense_subtype43e=r[0x43e];
    context.move_cost43f=static_cast<std::uint16_t>(word(r,0x43f));
    context.prepared_strength32=static_cast<std::uint16_t>(word(r,0x32));
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=r[0x27];
    s.lifecycle->opening44f=r[0x44f];s.lifecycle->opponent2b=r[0x2b];
    s.keeper_menu_action=r[0x43d];return s;
}
std::vector<unsigned> projection(const PhaseSessionState& s,const BallTrajectoryContext& t,unsigned retained,bool strength,unsigned counter) {
    std::vector<unsigned> values;const auto emit=[&](auto value){values.push_back(static_cast<unsigned>(value));};
    const auto& f = s.current.field;
    for (auto v : {f.side, f.ball_owner, f.ball_x, f.ball_y, f.ball_cell, f.elapsed,
                   f.random_first, f.random_second, f.selected_defenders, f.movement_region}) emit(v);
    for (const auto& team : f.teams) { emit(team.formation); emit(team.defense_tactic); }
    for (const auto& p : f.roster) { emit(p.type); emit(p.level); emit(p.stamina); }
    for (const auto& p : f.motion) { emit(p.x); emit(p.y); emit(p.target_cell); emit(p.status); }
    for (const auto& p : f.keepers) { emit(p.timer); emit(p.penalty_duration); emit(p.penalty); emit(p.stun); }
    emit(s.current.clock.remaining); emit(s.current.clock.extra_time); emit(s.current.clock.flags);
    emit(s.current.clock.script_flags); emit(s.current.clock.ball_mode);
    emit(s.current.shared_recovery_flags); emit(s.current.shared_recovery_timer);
    emit(s.experience->campaign); emit(s.experience->opponent_stage);
    for (auto total : s.experience->totals) emit(total);
    const auto& r = *s.recovery;
    for (auto v : {r.opposing_player, r.attack_subtype, r.special_owner_flags, r.ball_variant, r.game_mode, r.x_jitter_control}) emit(v);
    const auto& c = *s.control;
    for (auto v : {c.decision_timer, c.facing, c.controlled_player, c.last_carrier_cell}) emit(v);
    emit(c.travel_accumulator); emit(c.display_parameter); emit(c.motion_requested);
    emit(s.scheduling->field_cycle); emit(s.scheduling->energy_cycle); emit(s.scheduling->special_flags);
    // Core227 retains its established inactive-prefix display convention.
    // The five additional physical columns below independently expose every tail byte.
    for(unsigned i=0;i<5;++i)emit(i<f.selected_defenders?s.scheduling->selected_ids[i]:0);
    const auto& a = *s.action;
    for (auto v : {a.action, a.menu_route, a.cursor, a.flash_counter, a.auxiliary, a.move_effect, a.move_flags}) emit(v);
    emit(a.power); emit(s.area_defender_cursor); emit(s.keeper_decision?s.keeper_decision->result_code:s.area_sequence_result); emit(s.saved_ball_flight_flag); emit(retained);
    emit(t.x); emit(t.y); emit(t.vx); emit(t.vy); emit(t.direction); emit(t.flags);
    require(bool(s.score) && bool(s.special_move_context) && bool(s.human_defense_choices),
        "Area projection lost required physical owners");
    emit(s.score->left_goals);emit(s.score->right_goals);emit(s.score->kickoff);
    const auto& special=*s.special_move_context;
    require(special.story_stage2b && special.flags448 && special.cursor622 && special.defense_effect445 &&
        special.defense_subtype43e && special.move_cost43f,"Area projection lost known aliases");
    emit(*special.story_stage2b);emit(*special.flags448);emit(*special.cursor622);emit(*special.defense_effect445);
    emit(*special.defense_subtype43e);emit(*special.move_cost43f);
    require(special.prepared_strength32.has_value()==strength,"Area UI32 knownness differs from operation ownership");
    if(strength)emit(*special.prepared_strength32);
    for(auto id:s.scheduling->selected_ids)emit(id);
    for(auto subtype:s.human_defense_choices->subtypes)emit(subtype);
    for(auto action:s.human_defense_choices->actions)emit(action);
    emit(counter);
    require(values.size()==(strength?253u:252u),"Area projection has an incorrect width");return values;
}
PhaseSessionState continue_area_codecs(const PhaseSessionState& state,unsigned& retained,
    const MatchContentIdentity& identity,BallTrajectoryContext& observed_cache,MatchRuntimeState* runtime_state=nullptr) {
    std::ostringstream first(std::ios::binary);write_phase_session(first,state);
    std::istringstream input(first.str(),std::ios::binary);
    auto phase=std::make_unique<PhaseSessionState>(load_phase_session(input));
    std::ostringstream second(std::ios::binary);write_phase_session(second,*phase);
    require(first.str()==second.str(),"Special phase codec changed serialized bytes");
    auto match=runtime_state?std::make_unique<MatchRuntimeState>(*runtime_state):std::make_unique<MatchRuntimeState>();
    match->session=std::move(*phase);phase.reset();
    match->mode=MatchTimingMode::original_backed;
    match->random_values_known=true;match->retained_defense_action=static_cast<std::uint8_t>(retained);
    // Menu operations do not own an active flight or its cached velocity.
    // Actual low bytes remain explicit outer match observations instead.
    match->ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(observed_cache.x),
        static_cast<std::uint8_t>(observed_cache.y)};
    std::ostringstream saved(std::ios::binary);write_match_save(saved,*match,identity);match.reset();
    std::istringstream saved_input(saved.str(),std::ios::binary);
    auto restored=std::make_unique<MatchRuntimeState>(load_match_save(saved_input,identity));
    std::ostringstream again(std::ios::binary);write_match_save(again,*restored,identity);
    require(saved.str()==again.str(),"Special match codec changed serialized bytes");
    require(bool(restored->retained_defense_action),"Special match lost the observed043D byte");
    require(restored->ball_fraction && restored->ball_fraction->x==static_cast<std::uint8_t>(observed_cache.x) &&
        restored->ball_fraction->y==static_cast<std::uint8_t>(observed_cache.y),"Special match lost the observed ball low bytes");
    // Continue modeled aliases from the decoded native state. Only the two
    // unused velocity words remain unchanged external RAM reference columns.
    observed_cache.x=static_cast<std::uint16_t>((unsigned(restored->session.current.field.ball_x)<<8u)|restored->ball_fraction->x);
    observed_cache.y=static_cast<std::uint16_t>((unsigned(restored->session.current.field.ball_y)<<8u)|restored->ball_fraction->y);
    observed_cache.direction=restored->session.recovery->x_jitter_control;
    observed_cache.flags=restored->session.saved_ball_flight_flag;
    retained=*restored->retained_defense_action;if(runtime_state)*runtime_state=*restored;return restored->session;
}
BallTrajectoryContext cache(const Ram& r){return {static_cast<std::uint16_t>(word(r,0x634)),
    static_cast<std::uint16_t>(word(r,0x636)),static_cast<std::uint16_t>(word(r,0x639)),
    static_cast<std::uint16_t>(word(r,0x63b)),r[0x62c],r[0x61b]};}
void output(const char* kind,unsigned id,const char* status,const PhaseSessionState& s,const BallTrajectoryContext& t,
    unsigned retained,bool strength,unsigned codecs,unsigned entry_counter) {
    const auto counter=s.keeper_area?unsigned(s.keeper_area->selection_counter):entry_counter;
    const auto values=projection(s,t,retained,strength,counter);
    std::cout<<"{\"kind\":\""<<kind<<"\",\"id\":"<<id<<",\"status\":\""<<status<<"\",\"phase\":"<<unsigned(s.phase)
        <<",\"strength32_known\":"<<(strength?"true":"false")<<",\"codec_operations\":"<<codecs<<",\"values\":[";
    for(std::size_t i=0;i<values.size();++i){if(i)std::cout<<',';std::cout<<values[i];}std::cout<<"]}\n";
}
int run(const char* path) {
    std::ifstream file(path,std::ios::binary);require(bool(file),"Unable to open explicit area observation pack");
    const std::string raw((std::istreambuf_iterator<char>(file)),{});std::istringstream pack(raw,std::ios::binary);
    const auto data=std::make_unique<ShotContent>(load_shot_content(pack));require(data->action_menu && data->goal_area_keeper_cells,"Area observations require owning content");
    const auto identity=match_content_identity(raw,{},{});
    {std::istringstream in(line());tag(in,"CMJAREAMENUOBS1");line_end(in);}
    unsigned entries=0;{std::istringstream in(line());tag(in,"ENTRIES");entries=number(in,10000);line_end(in);}
    std::cout<<"{\"contract\":\"area-menu-observations-v1\",\"continued_codecs\":[\"CMJSESSION\",\"CMJMATCH\"],\"external_columns\":[223,224],"
        "\"oracle_outcomes_consumed\":false,\"core_inactive_prefix\":\"canonical display plus separate five raw columns\","
        "\"opening_ui32\":\"knownness only\",\"script_observation\":\"parsed separate from final-menu observation; no intermediate-state claim\"}\n";
    auto s=std::make_unique<PhaseSessionState>();
    for(unsigned n=0;n<entries;++n){std::istringstream in(line());tag(in,"E");const auto id=number(in,1000000);
        (void)number(in,1);const auto initial=read_ram(in);std::string expected;require(bool(in>>expected),"Missing retained area outcome");
        if(expected!="-")(void)decode(expected);line_end(in); // Oracle-only bytes never enter native state.
        *s=captured(initial);s->phase=FieldSessionPhase::keeper_interaction;auto t=cache(initial);unsigned retained=initial[0x43d];
        if(!in_field_goal_area(s->current.field.ball_x,s->current.field.ball_y)) {
            rejects([&]{(void)prepare_session_keeper_area(*s);});
            output("entry",id,"rejected_geometry",*s,t,retained,true,0,initial[0x61a]);continue;
        }
        *s=continue_area_codecs(*s,retained,identity,t);*s=prepare_session_keeper_area(*s);
        *s=continue_area_codecs(*s,retained,identity,t);output("entry",id,"prepared",*s,t,retained,true,2,initial[0x61a]);
    }
    unsigned openings=0;{std::istringstream in(line());tag(in,"OPENINGS");openings=number(in,10000);line_end(in);}
    for(unsigned n=0;n<openings;++n){std::istringstream in(line());tag(in,"O");const auto id=number(in,1000000);
        (void)number(in,1);const auto initial=read_ram(in);(void)read_ram(in);(void)read_ram(in);
        // Script-return P is retained observation evidence, not a post-state patch.
        for(unsigned i=0;i<3;++i)(void)number(in,255);
        const auto facing=number(in,255),motion=number(in,255),display=number(in,255);line_end(in);
        *s=captured(initial);s->phase=FieldSessionPhase::keeper_area_prepared;s->keeper_area=KeeperAreaContext{initial[0x61a]};
        auto t=cache(initial);unsigned retained=initial[0x43d];*s=continue_area_codecs(*s,retained,identity,t);
        const FieldEncounterPresentation p{static_cast<std::uint8_t>(facing),static_cast<std::uint8_t>(motion),static_cast<std::uint8_t>(display)};
        if(s->current.field.side || s->action->menu_route!=1) {
            rejects([&]{(void)open_saved_classic_home_area_menu(*s,*data,p);});
            output("opening",id,"unsupported_route",*s,t,retained,true,1,initial[0x61a]);continue;
        }
        *s=open_saved_classic_home_area_menu(*s,*data,p).state;*s=continue_area_codecs(*s,retained,identity,t);
        output("opening",id,"opened",*s,t,retained,false,2,initial[0x61a]);
    }
    {std::istringstream in(line());tag(in,"END");line_end(in);}std::string extra;require(!(std::cin>>extra),"Trailing area observation input");return 0;
}
}


void retained_hdc_and_keeper_history_roundtrip_without_fabricated_context() {
    const auto identity=match_content_identity("synthetic-area-menu-history",{},{});
    for(bool special:{true,false}) {
        auto s=fixture();if(!special)s.special_move_context.reset();
        validate_saved_classic_area_menu(s);
        BallTrajectoryContext cache{static_cast<std::uint16_t>((196u<<8u)|17u),
            static_cast<std::uint16_t>((124u<<8u)|211u),258,516,221,0};
        unsigned retained=8;
        const auto decoded=observations::continue_area_codecs(s,retained,identity,cache);
        require(decoded.special_move_context.has_value()==special && decoded.lifecycle &&
            decoded.keeper_menu_action==8 && retained==8 && decoded.human_defense_choices &&
            decoded.human_defense_choices->actions==s.human_defense_choices->actions &&
            decoded.human_defense_choices->subtypes==s.human_defense_choices->subtypes,
            "History codec lost HDC/043D or fabricated special context");
        require(decoded.scheduling->selected_ids==s.scheduling->selected_ids &&
            decoded.area_defender_cursor==255 && decoded.area_sequence_result==197,
            "History codec normalized inactive prefix/cursor/result");
        std::ostringstream out(std::ios::binary);write_phase_session(out,s);const auto encoded=out.str();
        require(!encoded.empty(),"History fixture serialized no bytes");
        for(const auto& malformed:{encoded.substr(0,encoded.size()-1),encoded+"x"}) {
            rejects([&]{std::istringstream in(malformed,std::ios::binary);(void)load_phase_session(in);});
        }
    }
}

void route2_home_area_menu_preserves_retained_defense_action() {
    auto s=std::make_unique<PhaseSessionState>(fixture(0,2));
    require(is_saved_classic_area_menu(*s),"Typed route2 prepared65 not recognized");
    s->phase=FieldSessionPhase::human_action_menu;
    require(is_saved_classic_area_menu(*s),"Typed route2 home18 not recognized");
    s->phase=FieldSessionPhase::attack_choice_pending;s->action->action=1;
    require(is_saved_classic_area_menu(*s),"Typed route2 home19 not recognized");
    auto bad=std::make_unique<PhaseSessionState>(*s);bad->boundary_restart=BoundaryRestartContext{};
    require(!is_saved_classic_area_menu(*bad),"Route2 boundary caller stole saved area role");
    *bad=*s;bad->current.field.side=11;
    require(!is_saved_classic_area_menu(*bad),"Away route2 human menu incorrectly admitted");
    *bad=*s;bad->lifecycle.reset();
    require(!is_saved_classic_area_menu(*bad),"Legacy route2 human menu acquired new validator");

    auto valid=std::make_unique<PhaseSessionState>();
    for(const auto phase:{FieldSessionPhase::human_action_menu,FieldSessionPhase::attack_choice_pending}) {
        *valid=fixture(0,2);valid->phase=phase;
        if(phase==FieldSessionPhase::attack_choice_pending)valid->action->action=1;
        validate_saved_classic_area_menu(*valid);validate_phase_session(*valid);
        require(is_retained_defense_action_inactive(*valid),
            "Lifecycle route2 home area menu lost inactive retained defense status");
        *bad=*valid;bad->special_move_context.reset();
        validate_saved_classic_area_menu(*bad);validate_phase_session(*bad);

        *bad=*valid;bad->keeper_area.reset();
        rejects([&]{validate_saved_classic_area_menu(*bad);});
        rejects([&]{validate_phase_session(*bad);});
        *bad=*valid;bad->keeper_area->selection_counter=0;
        rejects([&]{validate_saved_classic_area_menu(*bad);});
        *bad=*valid;bad->current.field.ball_x=196;
        rejects([&]{validate_saved_classic_area_menu(*bad);});
        *bad=*valid;bad->scheduling->selected_ids[0]=11;
        rejects([&]{validate_saved_classic_area_menu(*bad);});
        *bad=*valid;bad->current.field.selected_defenders=6;
        rejects([&]{validate_saved_classic_area_menu(*bad);});
    }
    *bad=fixture(0,2);bad->phase=FieldSessionPhase::attack_choice_pending;bad->action->action=7;
    rejects([&]{validate_saved_classic_area_menu(*bad);});

    *bad=fixture(0,2);bad->phase=FieldSessionPhase::attack_choice_pending;
    bad->action->action=1;bad->recovery->attack_subtype=0;
    bad->special_move_context->menu=begin_ordinary_move_inspection(bad->current.field.ball_owner,1);
    validate_special_move_menu_state(*bad->special_move_context->menu);
    validate_saved_classic_area_menu(*bad);validate_phase_session(*bad);
    bad.reset();valid.reset();s.reset();

    const auto identity=match_content_identity("synthetic-route2-area-menu",{},{});
    auto c=std::make_unique<ShotContent>(content());c->action_menu->titles[2]=35;c->action_menu->backgrounds[2]=36;
    c->action_menu->directions[2]={1,2,3,255};
    c->action_menu->icons={10,11,12,13};
    c->field_encounter_comparison=FieldEncounterComparisonContent{};
    c->field_encounter_flow=FieldEncounterFlowContent{};

    auto prep=std::make_unique<PhaseSessionState>();
    auto m=std::make_unique<MatchRuntimeState>();
    auto mc=std::make_unique<MatchContent>();
    auto mc_tick=std::make_unique<MatchContent>();
    auto step_res=std::make_unique<MatchStepResult>();
    auto opened=std::make_unique<MatchRuntimeState>();
    auto polled=std::make_unique<MatchRuntimeState>();
    auto confirmed=std::make_unique<MatchRuntimeState>();
    auto restored_match=std::make_unique<MatchRuntimeState>();
    auto restored_session=std::make_unique<PhaseSessionState>();
    auto mismatch=std::make_unique<MatchRuntimeState>();
    for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed}) {
        for(const auto retained_value:{std::uint8_t{1},std::uint8_t{8}}) {
            for(const bool keep_session_byte:{true,false}) {
                *prep=fixture(0,2);
                prep->current.field.selected_defenders=0;
                prep->scheduling->selected_ids={77,88,99,111,122};
                prep->current.field.ball_x=60;prep->current.field.ball_y=124;
                prep->current.field.ball_cell=field_cell_at(60,124);
                for(auto& pm:prep->current.field.motion){pm.x=200u<<8;pm.y=124u<<8;pm.status=0;}
                prep->current.field.motion[field_motion_index(13)]={static_cast<std::uint16_t>(62u<<8),static_cast<std::uint16_t>(124u<<8),0,0};
                prep->current.field.motion[field_motion_index(15)]={static_cast<std::uint16_t>(64u<<8),static_cast<std::uint16_t>(126u<<8),0,0};
                prep->keeper_menu_action=keep_session_byte?std::optional<std::uint8_t>{retained_value}:std::nullopt;

                *m=MatchRuntimeState{};
                m->mode=mode;
                m->demo_rng=mode==MatchTimingMode::provisional_demo?1565946979u:0u;
                m->retained_defense_action=retained_value;
                m->ball_fraction=MatchBallFraction{17,211};
                m->session=*prep;
                m->last_sequence=10;

                *mc=MatchContent{};mc->data=*c;
                if(mode==MatchTimingMode::original_backed) {
                    mc->field_encounter_observation=FieldEncounterObservation{};
                    mc->field_encounter_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{1}};
                }
                *step_res=step_match(*m,{MatchInputKind::presentation_complete,11,0,0,MatchAction::none,{}},*mc);
                require(!step_res->unsupported && step_res->state.session.phase==FieldSessionPhase::human_action_menu,
                    step_res->diagnostic.empty()?"Route2 step_match opening failed":step_res->diagnostic.c_str());
                *opened=std::move(step_res->state);
                require(opened->session.action->menu_route==2 && opened->session.keeper_area &&
                    opened->session.current.field.selected_defenders==2 &&
                    opened->session.scheduling->selected_ids==std::array<std::uint8_t,5>{13,15,0,0,0} &&
                    opened->retained_defense_action==retained_value &&
                    opened->session.keeper_menu_action==(keep_session_byte?std::optional<std::uint8_t>{retained_value}:std::nullopt),
                    "Route2 opening altered retained 043D, keeper_area or selected defenders");
                validate_match_runtime(*opened);

                *mc_tick=MatchContent{};mc_tick->data=*c;
                *step_res=step_match(*opened,{MatchInputKind::tick,12,0,1,MatchAction::none,{}},*mc_tick);
                require(!step_res->unsupported && step_res->state.session.phase==FieldSessionPhase::human_action_menu,
                    step_res->diagnostic.empty()?"Route2 step_match direction poll failed":step_res->diagnostic.c_str());
                *polled=std::move(step_res->state);
                validate_match_runtime(*polled);

                *step_res=step_match(*polled,{MatchInputKind::tick,13,0,128,MatchAction::none,{}},*mc_tick);
                require(!step_res->unsupported &&
                    step_res->state.session.phase==FieldSessionPhase::attack_choice_pending &&
                    step_res->state.session.action->action==1 && step_res->state.session.keeper_area &&
                    step_res->state.session.action->menu_route==2,
                    step_res->diagnostic.empty()?"Route2 step_match confirmation failed":step_res->diagnostic.c_str());
                *confirmed=std::move(step_res->state);
                validate_match_runtime(*confirmed);

                for(const auto* state:{opened.get(),polled.get(),confirmed.get()}) {
                    std::ostringstream saved_match(std::ios::binary);
                    write_match_save(saved_match,*state,identity);
                    std::istringstream match_in(saved_match.str(),std::ios::binary);
                    *restored_match=load_match_save(match_in,identity);
                    std::ostringstream resaved_match(std::ios::binary);
                    write_match_save(resaved_match,*restored_match,identity);
                    require(resaved_match.str()==saved_match.str() &&
                        restored_match->retained_defense_action==retained_value &&
                        restored_match->session.keeper_menu_action==state->session.keeper_menu_action,
                        "Route2 CMJMATCH roundtrip altered bytes or retained 043D");

                    std::ostringstream saved_session(std::ios::binary);
                    write_phase_session(saved_session,state->session);
                    std::istringstream session_in(saved_session.str(),std::ios::binary);
                    *restored_session=load_phase_session(session_in);
                    std::ostringstream resaved_session(std::ios::binary);
                    write_phase_session(resaved_session,*restored_session);
                    require(resaved_session.str()==saved_session.str(),
                        "Route2 CMJSESSION roundtrip altered bytes");
                }
                if(keep_session_byte) {
                    *mismatch=*confirmed;
                    mismatch->retained_defense_action=static_cast<std::uint8_t>(retained_value^3u);
                    rejects([&]{validate_match_runtime(*mismatch);});
                    mismatch->retained_defense_action.reset();
                    rejects([&]{validate_match_runtime(*mismatch);});
                }
                *mismatch=*confirmed;
                mismatch->session.lifecycle.reset();
                mismatch->session.keeper_menu_action.reset();
                require(!is_retained_defense_action_inactive(mismatch->session),
                    "Legacy !lifecycle route2 with keeper_area unexpectedly became inactive");
                rejects([&]{validate_match_runtime(*mismatch);});
            }
        }
    }
}

}
int main(int argc,char** argv) {
    if(argc!=1)try{require(argc==3 && std::string(argv[1])=="--observations","Usage: area-menu-tests [--observations PACK] < PRIVATE_OBSERVATIONS");return observations::run(argv[2]);}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    const std::pair<const char*,void(*)()> tests[]={
        {"classifier",classifier_is_explicit},{"prepared_roles",all_four_prepared_roles_preserve_inactive_bytes},
        {"input7",recovered_input_owns_only_the_geometry_gate},{"aliases",opening_preserves_aliases_and_rescans_radius10},
        {"keeper",keeper_insertion_respects_rng_capacity_and_status},{"penalty",penalty_announcement_consumes_count_before_first_id},
        {"rescan",rescan_runs_unconditionally_before_goal_area_keeper},
        {"knownness",optional_presentation_knowledge_is_not_fabricated},{"atomic",invalid_owners_and_missing_content_are_atomic},
        {"menu",saved_home_menu_choices_and_prefixes_are_bounded},
        {"history_codecs",retained_hdc_and_keeper_history_roundtrip_without_fabricated_context},
        {"route2_menu",route2_home_area_menu_preserves_retained_defense_action}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
