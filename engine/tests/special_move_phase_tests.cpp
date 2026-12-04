#include "captain/special_move_phase.hpp"
#include "captain/defender_selection.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/match_save.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace captain;
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
template<class F> void rejects(F f) {
    bool rejected=false;try {f();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Unsupported special phase operation was accepted");
}
ShotContent content() {
    ShotContent c{};auto rules=std::make_shared<SpecialMoveContent>();
    rules->predicates={29,41,4,4,201,8};rules->dispatch={{0,1,2,3},{4,5,6},65,0};
    rules->home_keeper.action=2;rules->types[2].first_slot_kind=SpecialMoveFirstSlotKind::field_shot_list;
    rules->types[2].slots[0]={{3,{},SpecialMovePredicateKind::always,{}},
        {5,{},SpecialMovePredicateKind::home_type,std::uint8_t{200}}};
    rules->types[2].slots[5]={{5,{},SpecialMovePredicateKind::always,{}}};
    rules->types[2].slots[6]={{5,{},SpecialMovePredicateKind::always,{}}};
    c.special_moves=rules;c.field_players.ordinary.fill(0);c.field_players.skills.resize(1);
    c.field_players.skills[0][1]=7;c.field_players.skills[0][2]=19;c.field_players.skills[0][3]=31;
    for(auto* table:{&c.attack,&c.defense}) {
        for(auto& selectors:table->skill_selectors)selectors={1,2,3};
        for(auto& moves:table->moves)moves.resize(6);
        for(unsigned i=0;i<table->strength_curve.size();++i)table->strength_curve[i]=static_cast<std::uint8_t>(i);
    }
    c.attack.moves[0][0]={11,5,80,24};c.attack.moves[0][3]={37,11,200,33};
    c.attack.moves[0][5]={83,13,17,250};c.defense.moves[1][0]={67,7,80,24};
    c.defense.moves[1][5]={91,3,17,250};c.defense.moves[2][5]={91,3,17,250};return c;
}
PhaseSessionState state(bool defense=false) {
    PhaseSessionState s{};s.phase=defense?FieldSessionPhase::field_contact_pending:FieldSessionPhase::attack_choice_pending;
    s.action=ActionContext{};s.action->move_effect=23;s.action->move_flags=9;s.action->power=121;
    s.recovery=RecoveryContext{};s.recovery->attack_subtype=3;s.recovery->game_mode=29;
    s.control=ControlContext{};s.control->controlled_player=1;s.scheduling=SchedulingContext{};
    s.experience=ExperienceState{};s.score=MatchScoreContext{};s.current.clock.remaining=137;
    auto& f=s.current.field;f.side=defense?11:0;f.ball_owner=defense?17:6;f.ball_x=100;f.ball_y=120;
    f.ball_cell=field_cell_at(100,120);f.random_first=13;f.random_second=27;
    for(auto& p:f.roster)p={2,4,600};
    for(auto& p:f.motion){p.x=static_cast<std::uint16_t>((100u<<8)|17u);p.y=static_cast<std::uint16_t>((120u<<8)|211u);}
    s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->cursor622=std::uint8_t{9};
    s.special_move_context->move_cost43f=std::uint16_t{77};s.special_move_context->prepared_strength32=std::uint16_t{83};
    s.special_move_context->defense_effect445=std::uint8_t{97};
    if(defense) {
        f.selected_defenders=1;s.scheduling->selected_ids={5,0,0,0,0};
        s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={1,255,255,255,255};
        s.human_defense_choices->subtypes={3,7,8,9,10};
    }
    validate_phase_session(s);return s;
}
std::string bytes(const PhaseSessionState& s) {std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();}
PhaseSessionState roundtrip(const PhaseSessionState& s) {
    const auto saved=bytes(s);std::istringstream in(saved,std::ios::binary);const auto phase=load_phase_session(in);
    require(bytes(phase)==saved,"Special menu phase snapshot changed bytes on reload");
    MatchRuntimeState m{};m.session=phase;m.mode=MatchTimingMode::original_backed;
    m.retained_defense_action=std::uint8_t{6};m.ball_fraction=MatchBallFraction{17,211};
    MatchContentIdentity identity{};identity[0]=1;std::ostringstream first(std::ios::binary);write_match_save(first,m,identity);
    std::istringstream input(first.str(),std::ios::binary);const auto restored=load_match_save(input,identity);
    std::ostringstream second(std::ios::binary);write_match_save(second,restored,identity);
    require(first.str()==second.str(),"Special menu match snapshot changed bytes on reload");return restored.session;
}
void absolute_home_and_physical_query_context() {
    auto s=state();s.current.field.roster[9].type=200;
    require(session_special_move_options(s,6,SpecialMoveNamespace::field_attack,0,content())==std::vector<std::uint8_t>({3,5}),
        "Phase query lost absolute home type bytes");
    s.current.field.motion[field_motion_index(9)].status=255;
    require(session_special_move_options(s,6,SpecialMoveNamespace::field_attack,0,content())==std::vector<std::uint8_t>({3,5}),
        "Phase query invented a status condition");
    s.current.field.roster[9].type=2;
    require(session_special_move_options(s,6,SpecialMoveNamespace::field_attack,0,content())==std::vector<std::uint8_t>{3},
        "Phase query used a non-home roster or stale options");
}
void unknown_predicate_bytes_are_required_only_when_decisive() {
    auto s=state();auto c=content();auto rules=std::make_shared<SpecialMoveContent>(*c.special_moves);
    rules->types[2].slots[0].push_back({18,{},SpecialMovePredicateKind::route_story_or_flag448,{}});c.special_moves=rules;
    rejects([&]{(void)session_special_move_options(s,6,SpecialMoveNamespace::field_attack,0,c);});
    s.action->menu_route=4;
    require(session_special_move_options(s,6,SpecialMoveNamespace::field_attack,0,c)==std::vector<std::uint8_t>{3},
        "Excluded route consumed unknown story/flag bytes");
    s.action->menu_route=0;s.special_move_context->story_stage2b=std::uint8_t{201};
    require(session_special_move_options(s,6,SpecialMoveNamespace::field_attack,0,c)==std::vector<std::uint8_t>({3,18}),
        "True known story required an unconsumed flag");
    s.special_move_context->story_stage2b.reset();s.special_move_context->flags448=std::uint8_t{8};
    require(session_special_move_options(s,6,SpecialMoveNamespace::field_attack,0,c)==std::vector<std::uint8_t>({3,18}),
        "True known flag required an unconsumed story byte");
    s.special_move_context->flags448=std::uint8_t{0};
    rejects([&]{(void)session_special_move_options(s,6,SpecialMoveNamespace::field_attack,0,c);});
    s.special_move_context->story_stage2b=std::uint8_t{200};
    require(session_special_move_options(s,6,SpecialMoveNamespace::field_attack,0,c)==std::vector<std::uint8_t>{3},
        "Meaningful known zero was treated as missing");
    rules->types[2].slots[0].back().variant=std::uint8_t{1};
    s.special_move_context->story_stage2b.reset();s.special_move_context->flags448.reset();
    require(session_special_move_options(s,6,SpecialMoveNamespace::field_attack,0,c)==std::vector<std::uint8_t>{3},
        "Rejected variant consumed unknown predicate bytes");
}
void entry_and_cancel_preserve_unowned_physical_bytes() {
    const auto c=content();const auto s=state();const auto initial=bytes(s);
    auto opened=roundtrip(begin_session_special_move_menu(s,6,SpecialMoveNamespace::field_attack,0,c));
    require(opened.phase==s.phase && opened.recovery->attack_subtype==0 && opened.special_move_context->cursor622==0,
        "D67C entry missed43C/622 or invented a new phase");
    require(opened.action->move_effect==23 && opened.action->move_flags==9 && opened.action->power==121 &&
        opened.special_move_context->move_cost43f==77 && opened.special_move_context->prepared_strength32==83,
        "Menu entry ran the later loader");
    auto canceled=roundtrip(poll_session_special_move_menu(opened,68));
    require(canceled.recovery->attack_subtype==0 && canceled.special_move_context->cursor622==1,
        "Cancel stored128 into43C or lost raw cursor");
    canceled=roundtrip(inspect_session_special_move_menu(canceled,c));
    require(canceled.special_move_context->menu->stage==SpecialMoveMenuStage::canceled &&
        canceled.special_move_context->move_cost43f==77 && canceled.action->move_flags==9 &&
        canceled.action->move_effect==23 && canceled.action->power==121,"Canceled chooser ran D717");
    require(bytes(s)==initial,"A pure menu operation mutated its caller input");
}
void attack_loader_writes_once_without_energy_or_clock() {
    auto s=state();const auto c=content();s.recovery->ball_variant=2;
    auto chosen=roundtrip(poll_session_special_move_menu(begin_session_special_move_menu(s,6,SpecialMoveNamespace::field_attack,0,c),128));
    require(chosen.recovery->attack_subtype==0,"Ordinary raw return was normalized before D717");
    const auto loaded=roundtrip(inspect_session_special_move_menu(chosen,c));
    require(loaded.special_move_context->move_cost43f==80 && loaded.special_move_context->prepared_strength32==44 &&
        loaded.action->move_effect==11 && loaded.action->move_flags==3,"D717 used normalized row or wrong selector situation");
    require(loaded.current.field.roster[6].stamina==600 && loaded.action->power==121 &&
        loaded.current.clock.remaining==137 && loaded.current.field.elapsed==s.current.field.elapsed,
        "Inspection consumed energy, rolled power or advanced time");
    const auto normalized=roundtrip(normalize_session_special_move_attack(loaded));
    require(normalized.recovery->attack_subtype==2 && normalized.special_move_context->move_cost43f==80 &&
        normalized.special_move_context->menu->selected_raw_subtype==0,"D792 lost the raw affordability selection");
    rejects([&]{(void)inspect_session_special_move_menu(loaded,c);});
    require(normalized.current.field.motion[5].x==s.current.field.motion[5].x &&
        normalized.current.field.motion[5].y==s.current.field.motion[5].y,
        "Menu/normalization changed the carrier position/fraction aliases");
}
void defense_loader_preserves_attack_scratch_and_canonical_choices() {
    auto s=state(true);s.recovery->ball_variant=2;s.human_defense_choices->actions[0]=2;const auto c=content();
    auto opened=roundtrip(begin_session_special_move_menu(s,5,SpecialMoveNamespace::field_defense,2,c));
    opened=roundtrip(poll_session_special_move_menu(opened,132));
    require(opened.recovery->attack_subtype==3 && opened.human_defense_choices->subtypes[0]==3,
        "Defensive raw return changed attack or registered606 too early");
    const auto loaded=roundtrip(inspect_session_special_move_menu(opened,c));
    require(loaded.special_move_context->move_cost43f==529 && loaded.special_move_context->prepared_strength32==42 &&
        loaded.special_move_context->defense_effect445==91,"D746 used the wrong action/variant/row/profile");
    require(loaded.action->move_effect==23 && loaded.action->move_flags==9 && loaded.action->power==121 &&
        loaded.human_defense_choices->subtypes==s.human_defense_choices->subtypes,
        "D746 overwrote444/443, rolled attack power or performed laterD406");
    auto denied=opened;denied.current.field.roster[5].stamina=528;
    denied=roundtrip(inspect_session_special_move_menu(denied,c));
    require(denied.special_move_context->menu->stage==SpecialMoveMenuStage::denied &&
        denied.special_move_context->defense_effect445==91 && denied.human_defense_choices->subtypes[0]==3,
        "Denied defense lost loader fields or registered a choice");
}
void malformed_roles_and_missing_content_reject_atomically() {
    auto s=state();const auto c=content();const auto before=bytes(s);
    auto absent=c;absent.special_moves.reset();
    rejects([&]{(void)begin_session_special_move_menu(s,6,SpecialMoveNamespace::field_attack,0,absent);});
    rejects([&]{(void)begin_session_special_move_menu(s,7,SpecialMoveNamespace::field_attack,0,c);});
    rejects([&]{(void)begin_session_special_move_menu(s,0,SpecialMoveNamespace::keeper,0,c);});
    rejects([&]{(void)inspect_session_special_move_menu(s,c);});
    require(bytes(s)==before,"Malformed menu input mutated its session");
}
void empty_attack_catalog_preserves_unwritten_cursor_knownness() {
    auto c=content();auto rules=std::make_shared<SpecialMoveContent>(*c.special_moves);
    rules->types[2].first_slot_kind=SpecialMoveFirstSlotKind::empty;rules->types[2].slots[0].clear();c.special_moves=rules;
    for(const bool cursor_known:{false,true}) {
        auto s=state();if(!cursor_known)s.special_move_context->cursor622.reset();
        const auto before=bytes(s);const auto old_cursor=s.special_move_context->cursor622;
        auto opened=roundtrip(begin_session_special_move_menu(s,6,SpecialMoveNamespace::field_attack,0,c));
        require(opened.special_move_context->menu && !opened.special_move_context->menu->uses_chooser &&
            opened.special_move_context->menu->stage==SpecialMoveMenuStage::raw_returned &&
            opened.special_move_context->menu->chooser.special_options.empty() &&
            opened.special_move_context->menu->chooser.result==0 && opened.recovery->attack_subtype==0,
            "Empty attack catalog fabricated a chooser or missed the ordinary raw0 return");
        require(opened.special_move_context->cursor622==old_cursor && opened.action->move_effect==23 &&
            opened.action->move_flags==9 && opened.special_move_context->move_cost43f==77,
            "Empty catalog wrote622 or ran D717 before inspection");
        rejects([&]{(void)poll_session_special_move_menu(opened,128);});
        auto loaded=roundtrip(inspect_session_special_move_menu(opened,c));
        require(!loaded.special_move_context->menu->uses_chooser && loaded.special_move_context->cursor622==old_cursor &&
            loaded.special_move_context->move_cost43f==80 && loaded.current.field.roster[6].stamina==600,
            "Empty-catalog D717 lost raw0/cursor or debited energy");
        auto normalized=roundtrip(normalize_session_special_move_attack(loaded));
        require(!normalized.special_move_context->menu->uses_chooser && normalized.special_move_context->cursor622==old_cursor,
            "Empty-catalog D792 fabricated cursor knownness");
        require(bytes(s)==before,"Empty-catalog operations mutated their input");
    }
    auto dribble=state();dribble.action->action=2;
    rules->types[2].slots[2]={{3,{},SpecialMovePredicateKind::always,{}}};
    const auto before_dribble=bytes(dribble);
    rejects([&]{(void)begin_session_special_move_menu(dribble,6,SpecialMoveNamespace::field_attack,2,c);});
    require(bytes(dribble)==before_dribble,"Earlier unopposed dribble branch changed catalog/loader state");
    dribble.current.field.selected_defenders=1;dribble.scheduling->selected_ids[0]=12;
    rules->types[2].slots[2].clear();
    auto opposed=roundtrip(begin_session_special_move_menu(dribble,6,SpecialMoveNamespace::field_attack,2,c));
    require(!opposed.special_move_context->menu->uses_chooser && opposed.special_move_context->cursor622==9,
        "Opposed ordinary dribble missed its actual empty-catalog loader path");
    opposed=roundtrip(inspect_session_special_move_menu(opposed,c));
    require(opposed.current.field.roster[6].stamina==600 && opposed.special_move_context->menu->stage==SpecialMoveMenuStage::inspected,
        "Opposed ordinary dribble inspection debited energy or skipped the loader");
    auto defense=state(true);rules->types[2].slots[5].clear();
    rejects([&]{(void)begin_session_special_move_menu(defense,5,SpecialMoveNamespace::field_defense,1,c);});
}
void lifecycle_field_menu_keeps_inactive_selected_id_tails() {
    auto s=state();s.recovery->game_mode=0;s.lifecycle=ClassicMatchLifecycleContext{};
    s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.current.field.selected_defenders=2;s.scheduling->selected_ids={12,13,77,88,99};
    const auto restored=roundtrip(s);
    require(restored.scheduling->selected_ids==s.scheduling->selected_ids,"Inactive601 tails changed before special field selection");
    const auto opened=roundtrip(begin_session_special_move_menu(restored,6,SpecialMoveNamespace::field_attack,0,content()));
    require(opened.scheduling->selected_ids==s.scheduling->selected_ids,"Special menu erased unconsumed raw601 tails");
    auto legacy=s;legacy.lifecycle.reset();rejects([&]{validate_phase_session(legacy);});
    auto invalid=s;invalid.scheduling->selected_ids[0]=11;rejects([&]{validate_phase_session(invalid);});
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]={
        {"query",absolute_home_and_physical_query_context},
        {"knownness",unknown_predicate_bytes_are_required_only_when_decisive},
        {"entry_cancel",entry_and_cancel_preserve_unowned_physical_bytes},
        {"attack_loader",attack_loader_writes_once_without_energy_or_clock},
        {"defense_loader",defense_loader_preserves_attack_scratch_and_canonical_choices},
        {"empty_catalog",empty_attack_catalog_preserves_unwritten_cursor_knownness},
        {"malformed",malformed_roles_and_missing_content_reject_atomically},
        {"lifecycle_id_history",lifecycle_field_menu_keeps_inactive_selected_id_tails}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
