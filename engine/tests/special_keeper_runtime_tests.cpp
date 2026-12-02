#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/keeper_session.hpp"
#include "captain/boundary_restart_session.hpp"
#include "captain/defender_selection.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using namespace captain;
void require(bool value,const std::string& why){if(!value)throw std::runtime_error(why);}
MatchContent content(bool eligible=true) {
    MatchContent c{};c.data=ShotContent{};auto& d=*c.data;
    d.field_encounter_comparison=FieldEncounterComparisonContent{};d.field_encounter_flow=FieldEncounterFlowContent{};
    d.goalkeepers.alternate.resize(83);d.goalkeepers.skills.resize(1);d.goalkeepers.skills[0].fill(20);
    d.keeper.skill_selectors={25,26,25,28};d.keeper.strength_curve.fill(80);
    for(auto& moves:d.keeper.moves)moves.resize(4,FieldDefenseMove{77,0,20,0});
    d.keeper.moves[2][0].cost_low=40;d.keeper_range=128;d.keeper_offset=128;
    d.experience=ExperienceContent{};d.punch_intervals.fill(7);
    auto rules=std::make_shared<SpecialMoveContent>();rules->predicates.flag449_mask=1;rules->predicates.flag448_mask=1;
    rules->dispatch={{0,1,2,3},{4,5,6},127,0};rules->home_keeper.action=2;rules->home_keeper.eligible[34]=eligible?1:0;
    d.special_moves=rules;auto ai=std::make_shared<AiKeeperContent>();ai->team_id=3;d.ai_keeper_choice=ai;
    d.action_menu=ActionMenuContent{};d.action_menu->keeper_directions=std::array<std::uint8_t,4>{0,1,2,1};
    d.action_menu->keeper_icons=std::array<std::uint8_t,2>{5,6};return c;
}
std::string bytes(const MatchRuntimeState& m) {
    MatchContentIdentity identity{};identity[0]=59;std::ostringstream out(std::ios::binary);write_match_save(out,m,identity);return out.str();
}
MatchRuntimeState reload(const MatchRuntimeState& m) {
    validate_phase_session(m.session);const auto expected=bytes(m);MatchContentIdentity identity{};identity[0]=59;
    std::istringstream input(expected,std::ios::binary);auto restored=load_match_save(input,identity);
    std::ostringstream encoded(std::ios::binary);write_phase_session(encoded,restored.session);
    std::istringstream phase(encoded.str(),std::ios::binary);restored.session=load_phase_session(phase);
    require(bytes(restored)==expected,"Special keeper fixture lost state across decoded codecs");return restored;
}
MatchRuntimeState source() {
    // Same valid shot-origin domain as special_keeper_execution_tests, with a
    // real human menu entered by the client rather than an injected choice.
    MatchRuntimeState m{};m.mode=MatchTimingMode::original_backed;auto& s=m.session;auto& f=s.current.field;
    s.phase=FieldSessionPhase::keeper_presentation_pending;f.side=11;f.ball_owner=18;f.ball_x=52;f.ball_y=124;
    f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.selected_defenders=1;f.random_first=31;f.random_second=71;
    for(auto& p:f.roster)p={32,0,100};f.roster[0].type=34;f.roster[11].type=82;
    f.keepers[0]={0,196,0,0};s.current.clock.remaining=159;s.action=ActionContext{};s.action->power=1;s.action->move_flags=4;
    s.control=ControlContext{};s.control->controlled_player=1;s.control->last_carrier_cell=128;
    s.recovery=RecoveryContext{};s.recovery->opposing_player=0;s.recovery->ball_variant=2;
    s.scheduling=SchedulingContext{};s.scheduling->selected_ids[0]=0;s.experience=ExperienceState{};s.score=MatchScoreContext{};
    s.human_defense_choices=HumanDefenseChoices{};s.shot_flight=ShotFlightContext{7,f.ball_cell,255,false};
    s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|167u),
        static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|47u),17,19,0,0};
    m.ball_fraction=MatchBallFraction{167,47};return reload(m);
}
MatchContent observed(const MatchContent& c,bool presentation=false) {
    auto result=c;result.field_encounter_observation=FieldEncounterObservation{};
    result.field_encounter_observation->random_values=std::array<std::uint8_t,2>{31,71};
    if(presentation)result.field_encounter_observation->presentation=FieldEncounterPresentation{0,0,std::nullopt};return result;
}
MatchRuntimeState tick(const MatchRuntimeState& m,const MatchContent& c,std::uint8_t pressed=0) {
    const auto next=step_match(m,client_input(m,pressed,pressed),c);
    require(!next.unsupported,"Valid keeper user flow rejected: "+next.diagnostic);return reload(next.state);
}
MatchRuntimeState opened(const MatchContent& c) {
    const auto m=tick(source(),observed(c,true));require(m.session.phase==FieldSessionPhase::keeper_presentation_pending &&
        m.session.action->menu_route==4 && !m.session.keeper_decision,"Keeper script ACK did not enter its human menu");return m;
}
MatchRuntimeState restart_source() {
    auto m=source();auto& s=m.session;
    // Constructed restart shot domain: actual corner flight counter/prefix,
    // with neither an invented human-defense menu nor a preselected save.
    s.boundary_restart=BoundaryRestartContext{};
    s.boundary_restart->caller=BoundaryRestartCaller::corner;
    s.boundary_restart->cursor624=std::uint8_t{0};s.boundary_restart->raw626=std::uint8_t{7};s.boundary_restart->depth627=std::uint8_t{8};
    s.shot_flight->counter=102;s.human_defense_choices.reset();return reload(m);
}
MatchContent restart_observed(const MatchContent& c,bool presentation=false) {
    auto result=c;result.boundary_restart_observation=BoundaryRestartObservation{};
    result.boundary_restart_observation->random_values=std::array<std::uint8_t,2>{31,71};
    if(presentation)result.boundary_restart_observation->presentation=BoundaryRestartPresentation{0,0,std::uint8_t{1}};
    return result;
}
MatchRuntimeState restart_opened(const MatchContent& c) {
    const auto m=tick(restart_source(),restart_observed(c,true));
    require(m.session.phase==FieldSessionPhase::keeper_presentation_pending && m.session.action->menu_route==4 &&
        m.session.boundary_restart && !m.session.keeper_decision,"Restart script ACK did not enter its human keeper menu");return m;
}
void rejected_atomic(const MatchRuntimeState& m,const MatchContent& c,std::uint8_t pressed) {
    const auto before=bytes(reload(m));const auto failed=step_match(m,client_input(m,pressed,pressed),c);
    require(failed.unsupported.has_value(),"Unsupported keeper input/content was accepted");
    require(bytes(failed.state)==before && bytes(m)==before,"Rejected keeper operation changed CMJMATCH bytes");
}
void client_down_then_a_selects_the_data_backed_special_once() {
    const auto c=content();const auto initial=source();const auto original=bytes(initial);auto m=opened(c);
    const auto down=client_input(m,4,4);require(down.kind==MatchInputKind::tick && down.pressed==4,"Client swallowed keeper Down");
    m=tick(m,observed(c),4);
    require(m.retained_defense_action==2 && !m.session.keeper_decision && !m.session.special_move_context &&
        m.session.current.field.roster[0].stamina==100 && m.session.action->power==1 && m.session.action->move_flags==4,
        "Keeper selection invoked D717, debited stamina or compared before A");
    const auto confirm=client_input(m,128,128);require(confirm.kind==MatchInputKind::tick && confirm.pressed==128,"Client swallowed keeper confirmation");
    m=tick(m,observed(c),128);
    require(m.session.phase==FieldSessionPhase::keeper_decided && m.session.keeper_decision &&
        m.session.keeper_decision->defense_action==2 && !(m.session.keeper_decision->defense_subtype&63u) &&
        m.session.keeper_decision->effect==77 && m.session.current.field.roster[0].stamina==60,
        "Selected home action2 used scalar/field chooser data or failed its single cost debit");
    require(m.session.current.clock.remaining==159 && m.session.action->power==1 && m.session.action->move_flags==4 &&
        !m.session.special_move_context,"Keeper comparison repeated attack preparation or invented D717 metadata");
    bool rejected=false;try{(void)resolve_prepared_session_keeper(m.session,2,0,3,*c.data);}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Completed keeper comparison accepted a second debit");
    m=tick(m,observed(c,true));require(m.session.current.field.roster[0].stamina==60,"Keeper outcome debited the selected save again");
    require(bytes(initial)==original,"Keeper flow mutated its source");
}
void unavailable_data_eligibility_is_ignored_without_a_comparison() {
    const auto c=content(false);auto m=opened(c);m=tick(m,observed(c),4);m=tick(m,observed(c),128);
    require(!m.retained_defense_action && !m.session.keeper_decision && !(m.session.action->cursor&128u) &&
        m.session.phase==FieldSessionPhase::keeper_presentation_pending && m.session.current.field.roster[0].stamina==100,
        "Unavailable data-driven special choice was accepted or compared");
}
void missing_rng_and_missing_special_content_reject_atomically() {
    const auto c=content();auto m=opened(c);
    invalidate_unmodeled_random_frame_inputs(m.random_memory,m.random_index,m.random_values_known);m=reload(m);
    rejected_atomic(m,c,4);m=tick(m,observed(c),4);
    auto absent=observed(c);absent.data->special_moves.reset();rejected_atomic(m,absent,128);
    auto missing_row=observed(c);missing_row.data->keeper.moves[2].clear();rejected_atomic(m,missing_row,128);
    m=tick(m,observed(c),128);require(m.session.current.field.roster[0].stamina==60,"Rejected save attempts consumed keeper energy");
}
void restart_client_selects_the_data_backed_special_once() {
    const auto c=content();const auto initial=restart_source();const auto original=bytes(initial);
    auto m=restart_opened(c);m=tick(m,restart_observed(c),4);
    require(m.retained_defense_action==2 && (m.session.action->cursor&128u) && !m.session.keeper_decision &&
        !m.session.special_move_context && m.session.current.field.roster[0].stamina==100 &&
        m.session.action->power==1 && m.session.action->move_flags==4,
        "Restart special selection ran D717, comparison or an early debit");
    m=tick(m,restart_observed(c),128);
    require(m.session.phase==FieldSessionPhase::keeper_decided && m.session.keeper_decision &&
        m.session.keeper_decision->defense_action==2 && !(m.session.keeper_decision->defense_subtype&63u) &&
        m.session.keeper_decision->effect==77 && m.session.current.field.roster[0].stamina==60 &&
        m.session.current.clock.remaining==159 && m.session.action->power==1 && m.session.action->move_flags==4,
        "Restart action2 lost its owning ordinary-subtype save or single debit");
    bool repeated=false;try{(void)resolve_prepared_session_keeper(m.session,2,0,3,*c.data);}
    catch(const std::invalid_argument&){repeated=true;}
    require(repeated && bytes(initial)==original,"Restart save compared twice or mutated its source");
}
void restart_unavailable_special_is_ignored() {
    const auto c=content(false);auto m=restart_opened(c);m=tick(m,restart_observed(c),4);
    m=tick(m,restart_observed(c),128);
    require(!m.retained_defense_action && !m.session.keeper_decision && !(m.session.action->cursor&128u) &&
        m.session.current.field.roster[0].stamina==100 && !m.session.special_move_context &&
        m.session.phase==FieldSessionPhase::keeper_presentation_pending,
        "Unavailable restart action2 was selected, compared or debited");
}
void restart_ordinary_choices_remain_unchanged_without_special_provider() {
    auto c=content();c.data->special_moves.reset();
    for(const std::uint8_t action:{std::uint8_t{0},std::uint8_t{1}}) {
        auto m=restart_opened(c);m=tick(m,restart_observed(c),action?2:1);
        require(m.retained_defense_action==action && !m.session.keeper_decision &&
            m.session.current.field.roster[0].stamina==100,"Ordinary restart choice compared before confirmation");
        m=tick(m,restart_observed(c),128);
        require(m.session.phase==FieldSessionPhase::keeper_decided && m.session.keeper_decision &&
            m.session.keeper_decision->defense_action==action && !(m.session.keeper_decision->defense_subtype&63u) &&
            m.session.current.field.roster[0].stamina==80 && !m.session.special_move_context,
            "Ordinary restart save changed its one data-fed cost when the special provider was absent");
    }
}
}
int main() {
    unsigned failed=0;const std::pair<const char*,void(*)()> tests[]={
        {"client_special",client_down_then_a_selects_the_data_backed_special_once},
        {"unavailable",unavailable_data_eligibility_is_ignored_without_a_comparison},
        {"atomic",missing_rng_and_missing_special_content_reject_atomically},
        {"restart_client_special",restart_client_selects_the_data_backed_special_once},
        {"restart_unavailable",restart_unavailable_special_is_ignored},
        {"restart_ordinary",restart_ordinary_choices_remain_unchanged_without_special_provider}};
    for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
