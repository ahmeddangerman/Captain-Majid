#include "captain/defender_selection.hpp"
#include "captain/match_save.hpp"
#include "captain/period_runtime.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/match_client.hpp"
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F>void rejects(F operation){
    bool rejected=false;try{operation();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Stopped period admitted an unrelated active operation");
}
PhaseSessionState fixture(FieldSessionPhase phase){
    // These are the stopped post-DA98/post-panel owners, not a pre-whistle
    // active contact whose retirement still belongs to its caller.
    PhaseSessionState s{};s.phase=phase;s.current.clock={0,1,128,0,0};
    auto& f=s.current.field;f.side=11;f.ball_owner=17;f.ball_x=61;f.ball_y=158;
    f.ball_cell=117;f.elapsed=2;f.selected_defenders=2;f.movement_region=129;
    for(auto& p:f.roster)p={4,0,400};
    s.score=MatchScoreContext{2,2,199};s.experience=ExperienceState{};s.experience->totals[10]=120;
    s.action=ActionContext{7,2,199,42,17,153,7,96};s.recovery=RecoveryContext{12,128,77,2,0,221};
    s.control=ControlContext{9,0,3,88,123,7,0};s.scheduling=SchedulingContext{4,1,0,{1,2,77,88,99}};
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{11};s.lifecycle->opponent2b=std::uint8_t{3};
    s.human_defense_choices=HumanDefenseChoices{};
    s.human_defense_choices->actions={4,3,255,255,6};s.human_defense_choices->subtypes={1,2,3,4,154};
    s.keeper_menu_action=std::uint8_t{8};s.area_defender_cursor=255;s.area_sequence_result=197;
    s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->cursor622=std::uint8_t{17};
    validate_phase_session(s);return s;
}
std::string encoded(const PhaseSessionState& s){std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();}
void reject_atomically(const PhaseSessionState& s){
    rejects([&]{validate_phase_session(s);});
    std::ostringstream out(std::ios::binary);out<<"unchanged";
    rejects([&]{write_phase_session(out,s);});require(out.str()=="unchanged","Invalid stopped period emitted partial bytes");
}
constexpr FieldSessionPhase phases[]={FieldSessionPhase::observed_period_display,FieldSessionPhase::observed_period_dispatch};
void inactive_history_roundtrips_without_an_active_field_owner(){
    const auto identity=match_content_identity("synthetic-stopped-period",{},{});
    for(const auto phase:phases){
        const auto s=fixture(phase);const auto raw=encoded(s);std::istringstream input(raw,std::ios::binary);
        const auto decoded=load_phase_session(input);require(encoded(decoded)==raw,"Stopped period changed session bytes");
        require(decoded.keeper_menu_action==8 && decoded.human_defense_choices &&
            decoded.human_defense_choices->actions==s.human_defense_choices->actions &&
            decoded.human_defense_choices->subtypes==s.human_defense_choices->subtypes &&
            decoded.scheduling->selected_ids==s.scheduling->selected_ids && decoded.area_defender_cursor==255 &&
            decoded.area_sequence_result==197 && decoded.special_move_context && decoded.special_move_context->cursor622==17,
            "Stopped period normalized inactive physical history");
        MatchRuntimeState m{};m.session=decoded;m.retained_defense_action=std::uint8_t{8};m.ball_fraction=MatchBallFraction{17,211};
        std::ostringstream saved(std::ios::binary);write_match_save(saved,m,identity);
        std::istringstream in(saved.str(),std::ios::binary);const auto restored=load_match_save(in,identity);
        std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
        require(again.str()==saved.str() && restored.retained_defense_action==8 &&
            restored.ball_fraction && restored.ball_fraction->x==17 && restored.ball_fraction->y==211,
            "Stopped period lost coherent outer043D or unchanged fractions");
    }
}
void pending_terminal_contact_is_not_a_stopped_period_owner(){
    for(const auto phase:phases){auto s=fixture(phase);s.pending=PendingTerminalContact{2,1,0,0};reject_atomically(s);}
}
void active_flight_operations_are_not_inactive_history(){
    for(const auto phase:phases)for(unsigned which=0;which<3;++which){
        auto s=fixture(phase);
        if(which==0)s.shot_flight=ShotFlightContext{3,17,255,false};
        if(which==1)s.ball_trajectory=BallTrajectoryContext{15633,40659,256,128,1,1};
        if(which==2)s.clearance_flight=ClearanceFlightContext{3};
        reject_atomically(s);
    }
}
void active_area_operations_are_not_raw_hdc(){
    for(const auto phase:phases)for(unsigned which=0;which<6;++which){
        auto s=fixture(phase);
        if(which==0)s.keeper_area.emplace();
        if(which==1)s.area_defense.emplace();
        if(which==2)s.area_contact.emplace();
        if(which==3)s.area_ai_target.emplace();
        if(which==4)s.area_special_option=std::uint8_t{7};
        if(which==5)s.human_pass_steps=1;
        reject_atomically(s);
    }
}
void interval_runtime_retains_inactive043d_through_its_owning_clear(){
    const auto identity=match_content_identity("synthetic-interval-history",{},{});
    const auto reload=[&](std::unique_ptr<MatchRuntimeState> m){
        const auto phase_bytes=encoded(m->session);std::istringstream p(phase_bytes,std::ios::binary);
        m->session=load_phase_session(p);require(encoded(m->session)==phase_bytes,"Interval session reload changed bytes");
        std::ostringstream saved(std::ios::binary);write_match_save(saved,*m,identity);
        std::istringstream in(saved.str(),std::ios::binary);auto restored=std::make_unique<MatchRuntimeState>(load_match_save(in,identity));
        std::ostringstream again(std::ios::binary);write_match_save(again,*restored,identity);
        require(again.str()==saved.str(),"Interval match reload changed bytes");return restored;
    };
    const auto match_bytes=[&](const MatchRuntimeState& m){std::ostringstream out(std::ios::binary);
        write_match_save(out,m,identity);return out.str();};
    // Original writer evidence (private, not copied into this synthetic test):
    // newfixture-reset-ownership-v62 observations[0/1],
    // separate_common_reset_cut.writes[471]:30:CF32,062B 3->0.
    // dirty-interval-v36 full-00/full-08 all-ram-writes also records CF32;
    // earlier AA0E/A24F stores mean it was not continuously zero beforehand.
    for(unsigned known=0;known<3;++known) {
    const std::optional<std::uint8_t> initial62b=known?
        std::optional<std::uint8_t>{static_cast<std::uint8_t>(known==1?0:77)}:std::nullopt;
    auto m=std::make_unique<MatchRuntimeState>();m->session=fixture(FieldSessionPhase::observed_period_dispatch);
    m->session.physical_ball_distance62b=initial62b;
    m->retained_defense_action=std::uint8_t{8};m->ball_fraction=MatchBallFraction{17,211};m=reload(std::move(m));
    require(m->session.physical_ball_distance62b==initial62b,"Initial interval reload invented or lost actual062B knowledge");
    auto content=std::make_unique<MatchContent>();content->data=ShotContent{};content->data->field_players.skills.resize(1);
    content->data->goalkeepers.skills.resize(1);content->data->world_step=WorldStepContent{};
    content->data->world_step->stamina_curve.fill(400);
    const auto advance=[&](const MatchRuntimeState& input){
        const auto original=match_bytes(input);
        auto out=std::make_unique<MatchStepResult>(step_match(input,client_input(input,0,0,true),*content));
        require(!out->unsupported,out->diagnostic.empty()?"Valid interval history step was unsupported":out->diagnostic.c_str());
        require(out->state.session.keeper_menu_action==8 && out->state.retained_defense_action==8 &&
            out->state.session.action->action==7 && out->state.session.recovery->attack_subtype==128 &&
            !out->state.session.keeper_decision && !out->state.session.keeper_area,
            "Interval clear discarded raw043D or manufactured a current goalkeeper operation");
        require(match_bytes(input)==original,"Interval operation changed its immutable input");
        return reload(std::make_unique<MatchRuntimeState>(std::move(out->state)));
    };
    m=advance(*m);require(m->session.phase==FieldSessionPhase::observed_interval_stamina,"Dispatcher missed interval stamina");
    require(m->session.physical_ball_distance62b==initial62b,
        "Period dispatch changed062B knowledge before its actual CF32 reset");
    m=advance(*m);require(m->session.phase==FieldSessionPhase::observed_interval_restart && m->session.human_defense_choices &&
        m->session.human_defense_choices->actions==std::array<std::uint8_t,5>{} &&
        m->session.human_defense_choices->subtypes==std::array<std::uint8_t,5>{} &&
        m->ball_fraction && !m->ball_fraction->x && !m->ball_fraction->y,
        "Interval did not retain CF32's known-zero HDC and reset fractions at their owning stores");
    require(m->session.physical_ball_distance62b==std::uint8_t{0},
        "Actual CF32 reset must establish independently known062B zero even from an unknown source");
    const auto before=match_bytes(*m);auto missing=std::make_unique<MatchStepResult>(step_match(*m,client_input(*m,0,0,true),*content));
    require(missing->unsupported && match_bytes(missing->state)==before && match_bytes(*m)==before,
        "Missing strict header-travel observation changed interval history");
    content->period_observation=ClassicLifecyclePeriodObservation{};
    content->period_observation->kickoff_display_travel=std::uint16_t{0};
    m=advance(*m);require(m->session.phase==FieldSessionPhase::goal_kickoff_pending && m->session.lifecycle->period27==1 &&
        m->session.physical_ball_distance62b==std::uint8_t{0},
        "Observed header did not hand off into the next kickoff");
    }
}
void period_runtime_handles_submodule_period_ends(){
    auto content=std::make_unique<MatchContent>();content->data=ShotContent{};
    auto m=std::make_unique<MatchRuntimeState>();
    auto& s=m->session;
    s.phase=FieldSessionPhase::shot_pass_period_end;
    s.current.clock={0,0,128,0,0};
    auto& f=s.current.field;f.side=0;f.ball_owner=7;f.ball_x=124;f.ball_y=124;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
    f.selected_defenders=1;f.movement_region=129;
    for(auto& p:f.roster)p={4,0,400};
    s.score=MatchScoreContext{1,1,0};s.experience=ExperienceState{};
    s.action=ActionContext{0,0,0,4,0,0,0,0};
    s.recovery=RecoveryContext{};s.recovery->opposing_player=12;s.recovery->x_jitter_control=128;s.recovery->ball_variant=0;
    s.control=ControlContext{7,0,0,124,124,0,0};
    s.scheduling=SchedulingContext{1,0,0,{12,0,0,0,0}};
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{11};s.lifecycle->opponent2b=std::uint8_t{3};
    s.human_defense_choices=HumanDefenseChoices{};
    s.human_defense_choices->actions={2,255,255,255,255};
    s.saved_ball_flight_flag=1;s.area_defender_cursor=0;s.area_sequence_result=0;
    s.shot_flight=ShotFlightContext{10,f.ball_cell,255,true};
    s.ball_trajectory=BallTrajectoryContext{
        static_cast<std::uint16_t>((124u<<8)|17u),
        static_cast<std::uint16_t>((124u<<8)|211u),0,0,128,1};
    s.area_pass_contact=AreaPassContactContext{0,32};
    s.area_contact=AreaContactContext{0,2,0,0,16,32,0,0,255,0,false};
    m->retained_defense_action=std::uint8_t{2};m->ball_fraction=MatchBallFraction{17,211};
    m->mode=MatchTimingMode::provisional_demo;m->demo_rng=1;
    const auto ack=client_input(*m,4,128,true);
    require(ack.kind==MatchInputKind::tick && !ack.held && !ack.pressed,
        "Sub-module period_end client_input emitted non-neutral or presentation_complete input");
    auto out=std::make_unique<MatchStepResult>(step_classic_period_runtime(*m,ack,*content));
    if(out->unsupported)
        throw std::runtime_error("step_classic_period_runtime unsupported="+
            std::to_string(static_cast<int>(*out->unsupported))+": "+out->diagnostic);
    require(out->state.session.phase==FieldSessionPhase::observed_period_display &&
        !out->state.session.shot_flight && !out->state.session.ball_trajectory &&
        !out->state.session.area_pass_contact && !out->state.session.area_contact,
        "step_classic_period_runtime failed to retire sub-module period_end into observed_period_display");
}
}
int main(){
    const std::pair<const char*,void(*)()> tests[]={
        {"inactive_history",inactive_history_roundtrips_without_an_active_field_owner},
        {"pending",pending_terminal_contact_is_not_a_stopped_period_owner},
        {"flight",active_flight_operations_are_not_inactive_history},
        {"area",active_area_operations_are_not_raw_hdc},
        {"interval043d",interval_runtime_retains_inactive043d_through_its_owning_clear},
        {"submodule_period_runtime",period_runtime_handles_submodule_period_ends}};
    unsigned failures=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failures;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failures?1:0;
}
