#include "captain/special_shot_story.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/match_save.hpp"
#include "captain/defender_selection.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace captain;
void require(bool value,const char* why){if(!value)throw std::runtime_error(why);}
template<class F>void rejects(F f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("Repeated or malformed scripted shot accepted");}
std::string bytes(const PhaseSessionState& s){std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();}
void roundtrip(const PhaseSessionState& s) {
    validate_phase_session(s);const auto encoded=bytes(s);std::istringstream in(encoded,std::ios::binary);
    require(bytes(load_phase_session(in))==encoded,"Scripted shot session changed on reload");
    MatchRuntimeState m{};m.session=s;m.mode=MatchTimingMode::original_backed;m.retained_defense_action=std::uint8_t{6};
    m.ball_fraction=MatchBallFraction{17,211};MatchContentIdentity identity{};identity[0]=61;
    std::ostringstream full(std::ios::binary);write_match_save(full,m,identity);std::istringstream saved(full.str(),std::ios::binary);
    std::ostringstream again(std::ios::binary);write_match_save(again,load_match_save(saved,identity),identity);
    require(full.str()==again.str(),"Scripted shot full save changed on reload");
}
ShotContent content() {
    ShotContent c{};c.field_players.skills.resize(1);c.field_players.skills[0][1]=7;
    c.field_players.skills[0][2]=19;c.field_players.skills[0][3]=31;
    for(auto& row:c.attack.skill_selectors)row={1,2,3};
    for(unsigned i=0;i<c.attack.strength_curve.size();++i)c.attack.strength_curve[i]=static_cast<std::uint8_t>(i);
    c.attack.moves[0].resize(19,FieldDefenseMove{91,11,123,40});
    c.experience=ExperienceContent{};c.experience->stage_bases[0]=128;c.experience->reward_factors[0]=64;return c;
}
PhaseSessionState inspected(std::uint8_t raw=18) {
    PhaseSessionState s{};s.phase=FieldSessionPhase::attack_choice_pending;auto& f=s.current.field;
    f.ball_owner=6;f.ball_x=108;f.ball_y=120;f.ball_cell=field_cell_at(108,120);f.random_first=64;f.random_second=91;
    for(auto& p:f.roster)p={2,4,777};for(auto& p:f.motion){p.x=(108u<<8)|17u;p.y=(120u<<8)|211u;}
    s.current.clock.remaining=157;s.current.shared_recovery_flags=197;s.current.shared_recovery_timer=29;
    s.action=ActionContext{};s.action->move_effect=91;s.action->move_flags=5;s.action->power=17;s.action->auxiliary=9;
    s.recovery=RecoveryContext{};s.recovery->attack_subtype=raw;s.recovery->ball_variant=2;
    s.control=ControlContext{};s.control->controlled_player=1;s.scheduling=SchedulingContext{};
    s.experience=ExperienceState{};s.experience->totals[0]=5;s.experience->totals[10]=256;s.score=MatchScoreContext{4,7,4};
    s.area_sequence_result=3;s.area_defender_cursor=5;
    s.human_defense_choices=HumanDefenseChoices{{6,1,2,0,255},{9,3,7,5,11}};
    s.special_move_context=SpecialMoveSessionContext{};auto& c=*s.special_move_context;
    c.flags448=std::uint8_t{0};c.cursor622=std::uint8_t{1};c.move_cost43f=std::uint16_t{123};c.prepared_strength32=std::uint16_t{26};
    c.menu=SpecialMoveMenuState{};auto& m=*c.menu;m.actor_slot=6;m.chooser.special_options={raw};m.chooser.cursor=1;
    m.chooser.result=raw;m.selected_raw_subtype=raw;m.inspection=SpecialMoveMenuInspection{123,91,5,true};m.stage=SpecialMoveMenuStage::inspected;
    roundtrip(s);return s;
}
PhaseSessionState pending() {
    auto s=inspected();auto& c=*s.special_move_context;c.flags448=std::uint8_t{1};c.menu->normalized_subtype=std::uint8_t{18};
    c.menu->stage=SpecialMoveMenuStage::story_pending;s.current.clock.ball_mode=0;roundtrip(s);return s;
}
PhaseSessionState prepared() {
    auto s=pending();s.special_move_context->menu->stage=SpecialMoveMenuStage::story_prepared;
    s.current.field.roster[6].stamina=654;s.action->power=20;roundtrip(s);return s;
}
void normalize_owns_only_its_actual_flag_and_request_writes() {
    auto s=inspected(17);const auto before=bytes(s);const auto cleared=normalize_session_special_shot(s);
    require(!cleared.state.current.shared_recovery_flags && !cleared.state.current.shared_recovery_timer &&
        cleared.state.recovery->attack_subtype==17 && cleared.presentation.empty(),"Raw17 lost its449/44A writes");
    require(cleared.state.current.field.roster[6].stamina==777 && cleared.state.action->power==17 &&
        cleared.state.action->auxiliary==9 && bytes(s)==before,"Normalization ran energy or mutated source");roundtrip(cleared.state);
    s=inspected();s.current.clock.ball_mode=130;roundtrip(s);const auto entered=normalize_session_special_shot(s);
    require(entered.state.special_move_context->flags448==1 && entered.state.action->auxiliary==9 && !entered.state.current.clock.ball_mode &&
        entered.state.special_move_context->menu->stage==SpecialMoveMenuStage::story_pending &&
        entered.presentation.size()==1 && entered.presentation[0].kind==ControlPresentationKind::script &&
        entered.presentation[0].id==70,"First-use18 did not stop at its owning70 request");roundtrip(entered.state);
    for(auto known:{std::uint8_t{1},std::uint8_t{255}}) {
        s=inspected();s.special_move_context->flags448=known;s.current.clock.ball_mode=130;roundtrip(s);const auto ordinary=normalize_session_special_shot(s);
        require(ordinary.state.special_move_context->flags448==known && ordinary.state.action->auxiliary==9 &&
            ordinary.state.current.clock.ball_mode==130 && ordinary.state.special_move_context->menu->stage==SpecialMoveMenuStage::normalized && ordinary.presentation.empty(),"Nonzero448 reran the story event");
    }
    s=inspected();s.special_move_context->flags448.reset();const auto unknown=bytes(s);
    rejects([&]{normalize_session_special_shot(s);});require(bytes(s)==unknown,"Unknown448 reject mutated source");
}
void preparation_is_once_only_and_uses_the_ordinary_numeric_kernel() {
    const auto input=pending();const auto before=bytes(input);const auto c=content();const auto step=prepare_session_scripted_shot(input,c);const auto& s=step.state;
    require(s.special_move_context->menu->stage==SpecialMoveMenuStage::story_prepared && s.current.field.roster[6].stamina==654 &&
        s.action->power==20 && s.special_move_context->prepared_strength32==26 && s.special_move_context->move_cost43f==123 &&
        s.recovery->attack_subtype==18,"Story8F72 used aerial row, wrong cost or repeated energy");
    require(s.area_sequence_result==3 && s.area_defender_cursor==5 && s.experience->totals==input.experience->totals &&
        s.current.clock.remaining==157 && step.presentation.empty(),"Story preparation ran goal/reward/clock or erased history");roundtrip(s);
    rejects([&]{prepare_session_scripted_shot(s,c);});require(bytes(input)==before,"Story preparation mutated source");
    auto missing=c;missing.attack.moves[0].resize(18);
    rejects([&]{prepare_session_scripted_shot(input,missing);});require(bytes(input)==before,"Missing story move row changed input");
    auto critical=input;critical.current.field.random_first=0;critical.current.field.random_second=64;
    const auto rolled=prepare_session_scripted_shot(critical,c).state;
    require(rolled.recovery->attack_subtype==146 && rolled.action->power==29 &&
        rolled.special_move_context->menu->normalized_subtype==18,"Story8F72 lost its actual critical43C write");roundtrip(rolled);
    auto shortage=input;shortage.current.field.roster[6].stamina=100;
    const auto weakened=prepare_session_scripted_shot(shortage,c).state;
    require(!weakened.current.field.roster[6].stamina && weakened.special_move_context->prepared_strength32==1 && !weakened.action->power,
        "Story preparation lost signed shortage or post-weakening32");roundtrip(weakened);
    auto type32=input;type32.current.field.roster[6].type=32;
    require(prepare_session_scripted_shot(type32,c).state.current.field.roster[6].stamina==654,"Existing type32 special surcharge exemption was lost");
}
void direct_goal_has_no_fabricated_keeper_result_or_duplicate_reward() {
    const auto input=prepared();const auto c=content();const auto before=bytes(input);
    const auto step=register_session_scripted_goal(input,*input.score,c);const auto& s=step.state;
    require(s.phase==FieldSessionPhase::goal_celebration_pending && s.boundary_restart &&
        s.boundary_restart->caller==BoundaryRestartCaller::scored_goal && s.boundary_restart->scored_goal &&
        !s.keeper_decision && !s.keeper_menu_action && !s.special_move_context->menu,"Direct goal fabricated a keeper comparison");
    require(s.score->left_goals==5 && s.score->right_goals==7 && s.experience->totals[0]==37 &&
        s.experience->totals[10]==256 && s.current.field.roster[6].stamina==654 && s.action->power==20 && s.recovery->attack_subtype==18 &&
        s.area_sequence_result==3 && s.area_defender_cursor==5 && s.human_defense_choices->actions==input.human_defense_choices->actions &&
        s.human_defense_choices->subtypes==input.human_defense_choices->subtypes,"Direct85AC goal lost history or repeated preparation");
    require(step.presentation.size()==1 && step.presentation[0].kind==ControlPresentationKind::script && step.presentation[0].id==48 &&
        s.current.clock.remaining==157,"Goal did not stop before actual48 acknowledgement");roundtrip(s);
    rejects([&]{register_session_scripted_goal(s,*s.score,c);});require(bytes(input)==before,"Direct goal mutated source");
    auto critical=input;critical.recovery->attack_subtype=146;roundtrip(critical);
    const auto critical_goal=register_session_scripted_goal(critical,*critical.score,c).state;
    require(critical_goal.recovery->attack_subtype==146 && !critical_goal.keeper_decision &&
        critical_goal.experience->totals[10]==256,"Direct goal erased its rolled43C or unrelated XP display alias");roundtrip(critical_goal);
    auto wrap=input;wrap.score->left_goals=255;wrap.experience->totals[0]=65530;
    const auto saturated=register_session_scripted_goal(wrap,*wrap.score,c).state;
    require(!saturated.score->left_goals && saturated.experience->totals[0]==65535,"Score byteINC or XP saturation changed");
    auto wrong=*input.score;++wrong.left_goals;rejects([&]{register_session_scripted_goal(input,wrong,c);});
    auto missing=c;missing.experience.reset();rejects([&]{register_session_scripted_goal(input,*input.score,missing);});
}
}
int main(){unsigned failed=0;const std::pair<const char*,void(*)()> tests[]={
    {"normalization",normalize_owns_only_its_actual_flag_and_request_writes},
    {"preparation",preparation_is_once_only_and_uses_the_ordinary_numeric_kernel},
    {"direct_goal",direct_goal_has_no_fabricated_keeper_result_or_duplicate_reward}};
    for(const auto& t:tests)try{t.second();std::cout<<"PASS "<<t.first<<'\n';}catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<t.first<<": "<<e.what()<<'\n';}return failed?1:0;}
