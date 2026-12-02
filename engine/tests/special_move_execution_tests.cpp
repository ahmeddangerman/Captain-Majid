#include "captain/field_encounter_session.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/defender_selection.hpp"
#include <algorithm>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace captain;
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
template<class F>void rejects(F run) {
    try{run();}catch(const std::invalid_argument&){return;}
    throw std::runtime_error("Completed or malformed special operation was accepted");
}
ShotContent content() {
    ShotContent c{};c.field_players.skills.resize(1);c.field_players.skills[0].fill(20);
    for(auto* table:{&c.attack,&c.defense}) {
        for(auto& selectors:table->skill_selectors)selectors.fill(1);
        table->strength_curve.fill(30);
        for(auto& moves:table->moves)moves.resize(4,FieldDefenseMove{138,0,20,32});
    }
    c.defense.moves[1][3]={91,0,12,0};
    c.field_encounter_comparison=FieldEncounterComparisonContent{};
    c.field_encounter_flow=FieldEncounterFlowContent{};
    return c;
}
PhaseSessionState state(std::uint8_t side) {
    PhaseSessionState s{};s.phase=FieldSessionPhase::field_defense_menu;
    auto& f=s.current.field;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+7);
    f.ball_x=108;f.ball_y=120;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
    f.random_first=64;f.random_second=91;f.selected_defenders=1;
    for(auto& p:f.roster)p={32,0,100};
    for(auto& p:f.motion){p.x=108u<<8;p.y=120u<<8;}
    s.current.clock.remaining=157;s.action=ActionContext{};s.action->action=0;
    s.recovery=RecoveryContext{};s.recovery->attack_subtype=3;
    s.control=ControlContext{};s.control->controlled_player=1;
    s.scheduling=SchedulingContext{};s.scheduling->selected_ids[0]=side?1:12;
    s.experience=ExperienceState{};s.human_defense_choices=HumanDefenseChoices{};
    s.human_defense_choices->actions[0]=1;s.human_defense_choices->subtypes[0]=3;
    return s;
}
std::string session_bytes(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
void roundtrip(const PhaseSessionState& s) {
    const auto encoded=session_bytes(s);std::istringstream in(encoded,std::ios::binary);
    const auto decoded=load_phase_session(in);require(session_bytes(decoded)==encoded,"Special session changed on reload");
    MatchRuntimeState match{};match.session=s;match.mode=MatchTimingMode::original_backed;
    match.retained_defense_action=std::uint8_t{1};MatchContentIdentity identity{};identity[0]=19;
    std::ostringstream full(std::ios::binary);write_match_save(full,match,identity);
    std::istringstream saved(full.str(),std::ios::binary);const auto restored=load_match_save(saved,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
    require(full.str()==again.str(),"Special full-match save changed on reload");
}
void selected_attack_and_defense_execute_once() {
    const auto c=content();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        const auto input=state(side);const auto before=session_bytes(input);
        const auto prepared=prepare_field_encounter_attack(input,c).state;
        const auto owner=input.current.field.ball_owner;
        require(prepared.current.field.roster[owner].stamina==(side?100:80),
            "Special shot lost the actual type32 exemption or debited the AI");
        require(prepared.action->move_effect==138 && prepared.action->move_flags==4 &&
            (prepared.recovery->attack_subtype&63u)==3 && prepared.current.clock.remaining==157,
            "Special attack preparation lost raw subtype/effect/flags or advanced clock");
        roundtrip(prepared);rejects([&]{prepare_field_encounter_attack(prepared,c);});
        require(session_bytes(input)==before,"Special attack mutated its input");
        auto ready=initialize_field_encounter_prefix(prepared).state;
        ready.control->last_carrier_cell|=128u;ready.recovery->ball_variant=2;
        const auto defender=ready.scheduling->selected_ids[0];
        const auto contact=prepare_field_encounter_contact(ready,c).state;
        require(contact.area_contact && contact.area_contact->defense_subtype==3 &&
            contact.area_contact->effect==91 && contact.area_contact->cost==(side?18:12) &&
            contact.current.field.roster[defender].stamina==(side?82:100),
            "Previously selected special defense was re-filtered, normalized or charged incorrectly");
        require(contact.current.clock.remaining==157 && contact.current.field.roster[owner].stamina==(side?100:80),
            "Defender preparation repeated carrier energy or advanced clock");
        roundtrip(contact);rejects([&]{prepare_field_encounter_contact(contact,c);});
    }
}
void special_context_preserves_knownness() {
    for(unsigned mask=1;mask<128;++mask) {
        auto s=state(0);s.special_move_context=SpecialMoveSessionContext{};
        auto& c=*s.special_move_context;
        if(mask&1u)c.story_stage2b=std::uint8_t{0};
        if(mask&2u)c.flags448=std::uint8_t{197};
        if(mask&4u)c.cursor622=std::uint8_t{4};
        if(mask&8u)c.defense_effect445=std::uint8_t{231};
        if(mask&16u)c.move_cost43f=std::uint16_t{529};
        if(mask&32u)c.prepared_strength32=std::uint16_t{65535};
        if(mask&64u)c.defense_subtype43e=std::uint8_t{255};
        const auto encoded=session_bytes(s);
        require(static_cast<unsigned char>(encoded[10])==155,"Special context did not select its bounded envelope");
        std::istringstream in(encoded,std::ios::binary);const auto decoded=load_phase_session(in);
        require(decoded.special_move_context.has_value(),"Special context was dropped on reload");
        const auto& restored=*decoded.special_move_context;
        require(restored.story_stage2b==c.story_stage2b && restored.flags448==c.flags448 &&
            restored.cursor622==c.cursor622 && restored.defense_effect445==c.defense_effect445 &&
            restored.move_cost43f==c.move_cost43f && restored.prepared_strength32==c.prepared_strength32 &&
            restored.defense_subtype43e==c.defense_subtype43e,
            "Special context fabricated or lost an observed byte");
        roundtrip(s);
        for(std::size_t missing=1;missing<=std::min<std::size_t>(encoded.size(),18);++missing)
            rejects([&]{std::istringstream truncated(encoded.substr(0,encoded.size()-missing),std::ios::binary);load_phase_session(truncated);});
        rejects([&]{std::istringstream trailing(encoded+std::string(1,'\0'),std::ios::binary);load_phase_session(trailing);});
    }
}
void active_defense_menu_binds_its_selected_actor() {
    auto s=state(11);s.phase=FieldSessionPhase::field_contact_pending;
    s.special_move_context=SpecialMoveSessionContext{};auto& context=*s.special_move_context;
    context.cursor622=std::uint8_t{0};context.menu=SpecialMoveMenuState{};
    auto& menu=*context.menu;menu.actor_slot=1;menu.name_space=SpecialMoveNamespace::field_defense;
    menu.action=1;menu.chooser=start_raw_special_move_chooser({3});
    const auto before=session_bytes(s);
    for(unsigned mutation=0;mutation<3;++mutation) {
        auto bad=s;
        if(mutation==0)bad.special_move_context->menu->actor_slot=2;
        if(mutation==1)bad.special_move_context->menu->action=2;
        if(mutation==2)bad.action->cursor=1;
        std::ostringstream rejected(std::ios::binary);
        rejects([&]{write_phase_session(rejected,bad);});
        require(rejected.str().empty(),"Invalid special actor emitted a partial session");
    }
    require(session_bytes(s)==before,"Rejected special actor changed its source state");
}
void field_menu_retains_inactive_defensive_history() {
    auto s=state(0);s.phase=FieldSessionPhase::attack_choice_pending;
    s.special_move_context=SpecialMoveSessionContext{};
    s.special_move_context->cursor622=std::uint8_t{9};
    s.human_defense_choices->actions={4,3,255,255,0};
    s.human_defense_choices->subtypes={3,128,3,128,3};
    const auto encoded=session_bytes(s);std::istringstream in(encoded,std::ios::binary);
    const auto restored=load_phase_session(in);
    require(restored.human_defense_choices && restored.human_defense_choices->actions==s.human_defense_choices->actions &&
        restored.human_defense_choices->subtypes==s.human_defense_choices->subtypes,
        "Pre-chooser field menu overwrote inactive defensive scratch");
    roundtrip(s);
}
void selected_special_result_tail_applies_reward_loss_and_clock_once() {
    auto c=content();c.experience=ExperienceContent{};c.experience->stage_bases[0]=16;
    c.experience->reward_factors[1]=128;c.contact=ContactPreludeContent{};
    c.contact->field_elapsed[3]=1;c.contact->defender_status[1]=9;
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        auto s=state(side);s.phase=FieldSessionPhase::field_contact_result;
        s.action->action=2;s.action->power=100;s.control->last_carrier_cell=128;
        s.recovery->opposing_player=s.scheduling->selected_ids[0];
        s.area_contact=AreaContactContext{0,1,131,91,30,12,28,7,128,1,false};s.area_sequence_result=1;
        const auto before=session_bytes(s);const auto advanced=finish_field_encounter_contact(s,c);
        require(advanced.state.action->power==93 && advanced.state.experience->totals[0]==8 &&
            advanced.state.current.clock.remaining==156 && advanced.state.current.field.elapsed==1 &&
            advanced.state.current.field.motion[field_motion_index(s.recovery->opposing_player)].status==9 &&
            advanced.state.area_defender_cursor==1 && advanced.state.phase==FieldSessionPhase::field_prefix_done &&
            advanced.presentation.empty(),"Special result tail lost ordered loss/reward/status/time or invented another script");
        roundtrip(advanced.state);rejects([&]{finish_field_encounter_contact(advanced.state,c);});
        require(session_bytes(s)==before,"Special result tail mutated its input");
    }
}
void first_matching_special_block_moves_the_complete_choice_to_the_end() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto type:{std::uint8_t{20},std::uint8_t{73}}) {
        auto s=state(side);s.phase=FieldSessionPhase::field_attack_prepared;
        const auto first=static_cast<std::uint8_t>((side^11u)+1u);
        s.current.field.selected_defenders=3;s.scheduling->selected_ids={first,static_cast<std::uint8_t>(first+1u),static_cast<std::uint8_t>(first+2u),0,0};
        s.current.field.roster[first].type=type;s.current.field.roster[first+1u].type=2;
        s.current.field.roster[first+2u].type=2;
        s.human_defense_choices->actions={0,1,2,255,6};s.human_defense_choices->subtypes={1,3,2,19,27};
        const auto before=session_bytes(s);const auto result=initialize_field_encounter_prefix(s).state;
        require(result.scheduling->selected_ids==std::array<std::uint8_t,5>{static_cast<std::uint8_t>(first+2u),static_cast<std::uint8_t>(first+1u),first,0,0} &&
            result.human_defense_choices->actions==std::array<std::uint8_t,5>{2,1,0,255,6} &&
            result.human_defense_choices->subtypes==std::array<std::uint8_t,5>{2,3,1,19,27},
            "Special block prefix did not swap ID/action/raw subtype together at actual8223");
        for(unsigned id=0;id<s.current.field.roster.size();++id)
            require(result.current.field.roster[id].stamina==s.current.field.roster[id].stamina &&
                result.current.field.roster[id].type==s.current.field.roster[id].type && result.current.field.roster[id].level==s.current.field.roster[id].level,
                "Special block ordering changed a roster record");
        require(result.current.field.ball_owner==s.current.field.ball_owner &&
            result.action->power==s.action->power && result.current.clock.remaining==s.current.clock.remaining && session_bytes(s)==before,
            "Special block prefix changed energy, owner, power, time or its input");
        auto blocked=s;blocked.human_defense_choices->actions[0]=1;
        blocked.current.field.roster[first+1u].type=type;
        blocked.human_defense_choices->actions[1]=0;blocked.human_defense_choices->subtypes[1]=1;
        const auto stopped=initialize_field_encounter_prefix(blocked).state;
        require(stopped.scheduling->selected_ids==blocked.scheduling->selected_ids &&
            stopped.human_defense_choices->actions==blocked.human_defense_choices->actions &&
            stopped.human_defense_choices->subtypes==blocked.human_defense_choices->subtypes,
            "Prefix continued scanning after the first matching type failed its special-block guard");
        auto pass=s;pass.action->action=1;pass.recovery->attack_subtype=0;
        require(initialize_field_encounter_prefix(pass).state.scheduling->selected_ids==pass.scheduling->selected_ids,
            "Special block ordering was applied to a non-shot attack");
    }
}
void special_block_terminal_debits_eighty_once_and_keeps_possession() {
    auto c=content();c.experience=ExperienceContent{};c.experience->stage_bases[0]=16;
    c.experience->reward_factors[2]=128;c.contact=ContactPreludeContent{};c.contact->field_elapsed[0]=2;
    c.movement=FieldPhaseContent{};c.movement->profiles.speeds.push_back({0,0});
    c.movement->geometry.direction_thresholds.fill(65535);
    for(auto& row:c.movement->targets.on_ball)row.fill(240);
    for(auto& row:c.movement->targets.off_ball)row.fill(240);
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto code:{std::uint8_t{2},std::uint8_t{3}}) {
        auto s=state(side);s.phase=FieldSessionPhase::field_contact_result;s.action->power=100;
        const auto id=s.scheduling->selected_ids[0],owner=s.current.field.ball_owner;
        s.current.field.roster[id]={2,0,400};s.human_defense_choices->actions[0]=0;s.human_defense_choices->subtypes[0]=1;
        s.recovery->opposing_player=id;s.area_sequence_result=code;s.control->last_carrier_cell=128;
        s.area_contact=AreaContactContext{0,0,129,0,30,0,28,7,128,code,false};
        s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->flags448=std::uint8_t{0};
        s.special_move_context->move_cost43f=std::uint16_t{0};s.special_move_context->prepared_strength32=std::uint16_t{30};
        s.special_move_context->defense_effect445=std::uint8_t{0};s.special_move_context->defense_subtype43e=std::uint8_t{129};
        const auto before=session_bytes(s);const auto out=finish_field_encounter_contact(s,c).state;
        require(out.phase==FieldSessionPhase::field_ball_recovery && out.current.field.side==side &&
            out.current.field.ball_owner==owner && !out.current.field.selected_defenders &&
            out.scheduling->selected_ids==s.scheduling->selected_ids && out.human_defense_choices->actions==s.human_defense_choices->actions,
            "Special block result2/3 transferred possession or erased its retained physical prefix");
        require(out.current.field.roster[id].stamina==320 && out.special_move_context->move_cost43f==80 &&
            out.area_contact->cost==80 && out.action->power==100 && out.experience->totals[0]==8 &&
            out.current.clock.remaining==155 && out.current.field.elapsed==(code==3?0:2),
            "Special block omitted its direct once-only80 debit or repeated reward/loss/clock/movement");
        const auto encoded=session_bytes(out);std::istringstream saved(encoded,std::ios::binary);
        const auto restored=load_phase_session(saved);require(session_bytes(restored)==encoded,"Special block recovery changed on reload");
        rejects([&]{(void)finish_field_encounter_contact(restored,c);});
        require(session_bytes(s)==before,"Special block result mutated its input");
    }
}
}
int main() {
    unsigned failed=0;
    for(const auto& test:{std::pair<const char*,void(*)()>{"selected",selected_attack_and_defense_execute_once},
        {"knownness",special_context_preserves_knownness},{"actor",active_defense_menu_binds_its_selected_actor},
        {"history",field_menu_retains_inactive_defensive_history},{"result",selected_special_result_tail_applies_reward_loss_and_clock_once},
        {"block_order",first_matching_special_block_moves_the_complete_choice_to_the_end},
        {"block_result",special_block_terminal_debits_eighty_once_and_keeps_possession}}) {
        try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& error){++failed;std::cerr<<"FAIL "<<test.first<<": "<<error.what()<<'\n';}
    }
    return failed?1:0;
}
