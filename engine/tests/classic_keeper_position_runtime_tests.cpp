#include "captain/classic_kickoff_session.hpp"
#include "captain/control_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <array>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
const auto identity=match_content_identity("synthetic-native-keeper-position",{},{});
std::string bytes(const MatchRuntimeState& state){
    std::ostringstream out(std::ios::binary);write_match_save(out,state,identity);return out.str();
}
MatchRuntimeState reload_both(MatchRuntimeState state){
    const auto expected=state.native_away_keeper_y;
    std::ostringstream phase(std::ios::binary);write_phase_session(phase,state.session);
    std::istringstream phase_in(phase.str(),std::ios::binary);state.session=load_phase_session(phase_in);
    std::ostringstream phase_again(std::ios::binary);write_phase_session(phase_again,state.session);
    require(phase_again.str()==phase.str(),"Bare phase continuation changed its bytes");
    require(state.native_away_keeper_y==expected,"Bare phase continuation erased outer native position knowledge");
    const auto full=bytes(state);std::istringstream input(full,std::ios::binary);
    const auto decoded=load_match_save(input,identity);
    require(decoded.native_away_keeper_y==expected,"Full save lost native position presence or value");
    require(bytes(decoded)==full,"Full save continuation changed exact bytes");return decoded;
}
MatchRuntimeState step(const MatchRuntimeState& state,const MatchContent& content){
    const auto before=bytes(state);const auto result=step_match(state,client_input(state,0,0),content);
    require(!result.unsupported,(std::string("Valid keeper-position step: ")+result.diagnostic).c_str());
    require(result.state.last_sequence==state.last_sequence+1,"Keeper-position step lost its sequence");
    require(bytes(state)==before,"Keeper-position step mutated its input");return result.state;
}

MatchContent kickoff_content(){
    MatchContent content{};content.data=ShotContent{};
    auto kickoff=std::make_shared<RuntimeKickoffContent>();
    // Synthetic, replaceable table rows exercise several real numeric outputs.
    for(unsigned index=0;index<44;++index){
        kickoff->formation.on_ball[index]=static_cast<std::uint8_t>((index*17u+13u)%240u);
        kickoff->formation.off_ball[index]=static_cast<std::uint8_t>((index*19u+29u)%240u);
    }
    kickoff->receivers={1,2,3,4,5};content.data->kickoff=std::move(kickoff);return content;
}
MatchRuntimeState kickoff_source(MatchTimingMode mode,std::uint8_t side,std::uint8_t formation){
    MatchRuntimeState state{};auto& s=state.session;s.phase=FieldSessionPhase::goal_kickoff_pending;s.area_sequence_result=0;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->stage=ClassicMatchLifecycleStage::timed_match;
    s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=side;s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{};s.recovery=RecoveryContext{};s.control=ControlContext{};s.scheduling=SchedulingContext{};
    s.experience=ExperienceState{};s.score=MatchScoreContext{};s.current.clock={180,0,0,0,0};
    auto& f=s.current.field;f.side=side;f.teams[0].formation=formation;f.teams[1].formation=formation;
    f.ball_owner=0;f.ball_x=0;f.ball_y=0;f.ball_cell=0;f.elapsed=0;f.selected_defenders=0;f.movement_region=0;
    for(auto& player:f.roster)player={1,0,120};
    for(auto& motion:f.motion){motion.x=0x6d17;motion.y=0x5b2f;motion.status=0;}
    f.keepers[0]={17,197,0,0};f.keepers[1]={211,197,0,0};
    state.mode=mode;state.demo_rng=mode==MatchTimingMode::provisional_demo?3u:0u;
    state.random_values_known=mode==MatchTimingMode::original_backed;
    validate_saved_classic_kickoff(s);validate_match_runtime(state);return state;
}

// This is the public synthetic initial-area pass/catch owning fixture used by
// classic_home_area_runtime_tests, without any original RAM or saved-profile import.
MatchRuntimeState catch_source(MatchTimingMode mode,std::uint8_t incoming_ball_y=121){
    MatchRuntimeState state{};auto& s=state.session;s.phase=FieldSessionPhase::keeper_possession;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{1,1,0,42,17,153,7,91};s.recovery=RecoveryContext{11,128,0,1,0,221};
    s.control=ControlContext{9,64,3,88,123,7,0};s.scheduling=SchedulingContext{4,1,0,{11,77,88,99,254}};
    s.experience=ExperienceState{};s.experience->totals[10]=376;s.score=MatchScoreContext{2,1,199};
    auto& f=s.current.field;f.side=11;f.ball_owner=11;f.ball_x=180;f.ball_y=incoming_ball_y;
    f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.selected_defenders=1;f.random_first=134;f.random_second=214;
    for(auto& player:f.roster)player={2,0,120};f.roster[6].type=1;
    for(auto& motion:f.motion)motion={static_cast<std::uint16_t>((196u<<8u)|17u),
        static_cast<std::uint16_t>((124u<<8u)|211u),77,0};
    f.keepers[1].penalty_duration=196;f.keepers[1].stun=5;
    s.current.clock={137,2,128,0,129};s.area_defender_cursor=0;s.area_sequence_result=3;
    s.keeper_area=KeeperAreaContext{255};s.area_ai_target=PhaseSessionState::AreaAiTarget{255,221,20};
    s.area_contact=AreaContactContext{0,3,0,0,57,20,36,9,130,3,false};
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={3,3,255,255,6};
    s.human_defense_choices->subtypes={0,2,3,4,154};
    s.special_move_context=SpecialMoveSessionContext{};auto& special=*s.special_move_context;
    special.story_stage2b=std::uint8_t{3};special.flags448=std::uint8_t{129};special.cursor622=std::uint8_t{255};
    special.defense_effect445=std::uint8_t{0};special.defense_subtype43e=std::uint8_t{0};
    special.move_cost43f=std::uint16_t{20};s.keeper_menu_action=std::uint8_t{3};
    state.retained_defense_action=std::uint8_t{3};state.ball_fraction=MatchBallFraction{17,211};
    state.mode=mode;state.demo_rng=mode==MatchTimingMode::provisional_demo?3u:0u;
    state.random_values_known=mode==MatchTimingMode::original_backed;validate_match_runtime(state);return state;
}
MatchContent catch_content(){
    MatchContent content{};content.data=ShotContent{};
    content.data->field_encounter_comparison=FieldEncounterComparisonContent{};
    content.data->field_encounter_flow=FieldEncounterFlowContent{};
    content.field_encounter_observation=FieldEncounterObservation{};
    content.field_encounter_observation->random_values=std::array<std::uint8_t,2>{134,214};return content;
}
void require_atomic_unknown(const MatchRuntimeState& state,const MatchContent& content){
    const auto before=bytes(state);const auto result=step_match(state,client_input(state,0,0),content);
    require(result.unsupported.has_value(),"Unobserved keeper outlet invented a current Y");
    require(result.events.empty() && result.state.last_sequence==state.last_sequence &&
        bytes(result.state)==before && bytes(state)==before,"Unknown keeper position partially changed its state");
}

void numeric_placement_establishes_only_native_provisional_position(){
    const auto content=std::make_unique<MatchContent>(kickoff_content());std::array<bool,256> values{};
    auto input=std::make_unique<MatchRuntimeState>();
    auto output=std::make_unique<MatchRuntimeState>();
    for(const auto mode:{MatchTimingMode::provisional_demo,MatchTimingMode::original_backed})
        for(const std::uint8_t side:{std::uint8_t{0},std::uint8_t{11}})
            for(std::uint8_t formation=0;formation<4;++formation){
                *input=kickoff_source(mode,side,formation);
                require(!input->native_away_keeper_y,"Kickoff initializer fabricated position before placement");
                *output=step(*input,*content);
                require(output->session.phase==FieldSessionPhase::kickoff_formation_placed && output->session.kickoff_formation,
                    "Numeric placement did not produce its saved keeper coordinates");
                const auto actual=output->session.kickoff_formation->keeper_y[1];
                require(output->session.current.field.keepers[1].timer==211 &&
                    output->session.current.field.keepers[1].penalty_duration!=197,
                    "Numeric placement lost X-low or omitted its actual X-high writer");
                if(mode==MatchTimingMode::provisional_demo){
                    require(output->native_away_keeper_y==std::optional<std::uint8_t>{actual},
                        "Provisional numeric placement did not retain the actual away Y");values[actual]=true;
                }else require(!output->native_away_keeper_y,"Strict placement established a provisional position tracker");
                (void)reload_both(*output);
            }
    unsigned distinct=0;for(const bool seen:values)if(seen)++distinct;
    require(distinct>1,"Synthetic placement coverage did not vary the actual native away Y");
}
void new_optional_position_survives_both_codecs_including_known_zero(){
    auto state=std::make_unique<MatchRuntimeState>();
    auto restored=std::make_unique<MatchRuntimeState>();
    auto absent=std::make_unique<MatchRuntimeState>();
    auto cleared=std::make_unique<MatchRuntimeState>();
    for(const std::uint8_t value:{std::uint8_t{0},std::uint8_t{93},std::uint8_t{149}}){
        *state=catch_source(MatchTimingMode::provisional_demo);state->native_away_keeper_y=value;
        const auto raw=bytes(*state);require(static_cast<unsigned char>(raw.at(8))==21,"Present native position did not select CMJMATCH21");
        *restored=reload_both(*state);
        require(restored->native_away_keeper_y==std::optional<std::uint8_t>{value},"Known-zero/present position became absent");
        *absent=*state;absent->native_away_keeper_y.reset();const auto old=bytes(*absent);
        *cleared=*restored;cleared->native_away_keeper_y.reset();
        require(bytes(*cleared)==old && static_cast<unsigned char>(old.at(8))==18,
            "Removing the new optional position changed the absent legacy serialization");
    }
}
void absent_position_preserves_old18_19_20_serialization(){
    auto config=std::make_unique<MatchConfig>();config->initial=PhaseSessionState{};config->random_index=std::uint8_t{17};
    auto content=std::make_unique<MatchContent>();content->data=ShotContent{};
    auto made=std::make_unique<MatchStepResult>(create_match(*config,*content));
    config.reset();content.reset();
    require(!made->unsupported,"Legacy save fixture initialization failed");
    auto old18=std::make_unique<MatchRuntimeState>(made->state);made.reset();
    auto old20=std::make_unique<MatchRuntimeState>(*old18);old20->random_values_known=true;
    auto old19=std::make_unique<MatchRuntimeState>(*old18);old19->mode=MatchTimingMode::provisional_demo;old19->demo_rng=1;
    old19->session.current.field.side=11;old19->session.current.field.ball_owner=12;
    old19->session.recovery=RecoveryContext{};old19->session.scheduling=SchedulingContext{};old19->session.action=ActionContext{};
    old19->session.action->action=3;auto& menu=old19->defense_menu.emplace();menu.stage=MatchDefenseStage::ai_chosen;
    menu.ai_pass_target=MatchAiPassTarget{13,30};menu.one_two_runner=std::uint8_t{12};
    auto restored=std::make_unique<MatchRuntimeState>();
    for(const auto& entry:std::array<std::pair<const MatchRuntimeState*,unsigned>,3>{{{old18.get(),18},{old19.get(),19},{old20.get(),20}}}){
        const auto raw=bytes(*entry.first);
        require(static_cast<unsigned>(static_cast<unsigned char>(raw.at(8)))==entry.second,"Absent native position changed an old save version");
        *restored=reload_both(*entry.first);
        require(!restored->native_away_keeper_y && bytes(*restored)==raw,"Old save acquired native position or changed bytes");
    }
}
void provisional_outlet_uses_known_position_and_never_infers_it_from_ball(){
    const auto content=std::make_unique<MatchContent>(catch_content());
    auto state=std::make_unique<MatchRuntimeState>();
    auto output=std::make_unique<MatchRuntimeState>();
    for(const std::uint8_t current_y:{std::uint8_t{93},std::uint8_t{149}})
        for(const std::uint8_t ball_y:{std::uint8_t{101},std::uint8_t{157}}){
            *state=catch_source(MatchTimingMode::provisional_demo,ball_y);state->native_away_keeper_y=current_y;
            *state=reload_both(*state);*output=step(*state,*content);const auto& s=output->session;
            require(s.phase==FieldSessionPhase::keeper_outlet_pending && s.boundary_restart &&
                s.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet &&
                s.current.field.ball_x==state->session.current.field.keepers[1].penalty_duration &&
                s.current.field.ball_y==current_y && s.current.field.ball_y!=ball_y &&
                s.current.field.ball_cell==field_cell_at(s.current.field.ball_x,current_y),
                "Provisional DDFD ignored its known native Y or inferred it from the ball");
            require(output->native_away_keeper_y==state->native_away_keeper_y && output->ball_fraction &&
                output->ball_fraction->x==17 && output->ball_fraction->y==211,
                "Outlet changed native position knowledge or unowned ball fractions");
            (void)reload_both(*output);
        }
    *state=catch_source(MatchTimingMode::provisional_demo);
    state->session.kickoff_formation=KickoffFormationContext{{112,156}};
    require_atomic_unknown(reload_both(*state),*content);
}
void strict_outlet_requires_current_observation_even_with_native_and_historical_positions(){
    auto content=std::make_unique<MatchContent>(catch_content());
    auto state=std::make_unique<MatchRuntimeState>(catch_source(MatchTimingMode::original_backed));
    state->native_away_keeper_y=std::uint8_t{149};state->session.kickoff_formation=KickoffFormationContext{{112,156}};
    *state=reload_both(*state);require_atomic_unknown(*state,*content);
    content->boundary_restart_observation=BoundaryRestartObservation{};
    content->boundary_restart_observation->away_keeper_y=std::uint8_t{117};
    const auto output=std::make_unique<MatchRuntimeState>(step(*state,*content));
    require(output->session.phase==FieldSessionPhase::keeper_outlet_pending && output->session.current.field.ball_y==117 &&
        output->native_away_keeper_y==state->native_away_keeper_y,"Strict DDFD used a native/history coordinate instead of actual current Y");
    (void)reload_both(*output);
}
MatchRuntimeState outlet_control_callback(){
    MatchRuntimeState state{};state.mode=MatchTimingMode::provisional_demo;state.demo_rng=3;
    state.native_away_keeper_y=std::uint8_t{149};state.retained_defense_action=std::uint8_t{3};
    state.ball_fraction=MatchBallFraction{17,211};auto& s=state.session;s.phase=FieldSessionPhase::restart_control_entry;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->stage=ClassicMatchLifecycleStage::timed_match;
    s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.action=ActionContext{1,1,225,12,0,0,0,5};s.recovery=RecoveryContext{11,0,1,0,0,0};
    s.control=ControlContext{10,0,3,0,0,0,0};s.scheduling=SchedulingContext{};
    s.experience=ExperienceState{};s.score=MatchScoreContext{};s.current.clock={149,0,0,0,0};
    auto& f=s.current.field;f.side=11;f.ball_owner=16;f.ball_x=112;f.ball_y=134;
    f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.selected_defenders=0;f.elapsed=0;
    for(auto& player:f.roster)player={1,0,120};
    for(auto& motion:f.motion)motion={static_cast<std::uint16_t>((112u<<8u)|17u),
        static_cast<std::uint16_t>((134u<<8u)|211u),0,0};
    s.area_ai_target=PhaseSessionState::AreaAiTarget{16,f.ball_cell,0};
    s.shot_flight=ShotFlightContext{7,f.ball_cell,26,false};
    s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((112u<<8u)|17u),
        static_cast<std::uint16_t>((134u<<8u)|211u),0,0,0,1};
    s.saved_ball_flight_flag=1;s.area_sequence_result=3;s.area_defender_cursor=0;
    s.boundary_restart=BoundaryRestartContext{};s.boundary_restart->caller=BoundaryRestartCaller::keeper_outlet;
    s.boundary_restart->recipient5fc=std::uint8_t{16};s.boundary_restart->retained_distance62b=std::uint8_t{7};
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={3,4,2,1,6};
    s.human_defense_choices->subtypes={0,128,19,7,154};s.keeper_menu_action=std::uint8_t{3};
    validate_match_runtime(state);return state;
}
void boundary_wrapped_low_phase_preserves_keeper_history_and_rejects_bad_envelopes(){
    // A declared valid numeric keeper-outlet receipt, followed by the real
    // E0DF control kernel. No ROM bytes or reached-save fixture are imported.
    auto state=std::make_unique<MatchRuntimeState>(reload_both(outlet_control_callback()));
    const auto actions=state->session.human_defense_choices->actions;
    const auto subtypes=state->session.human_defense_choices->subtypes;
    state->session=prepare_session_control(state->session).state;
    require(state->session.phase==FieldSessionPhase::control_ready,"Control kernel did not reach its low phase");
    std::ostringstream encoded(std::ios::binary);write_phase_session(encoded,state->session);const auto raw=encoded.str();
    const auto read32=[&](std::size_t at){
        std::uint32_t value=0;for(unsigned i=0;i<4;++i)
            value|=std::uint32_t(static_cast<unsigned char>(raw.at(at+i)))<<(8u*i);
        return value;
    };
    require(static_cast<unsigned char>(raw.at(10))==158,"Fixture lost its lifecycle envelope");
    const auto restart=std::size_t{19}+read32(11);
    require(static_cast<unsigned char>(raw.at(restart+10))==153 && raw.at(restart+11)==1,
        "Fixture must exercise boundary153 carrying its own HDC presence");
    const auto base=restart+16;const auto base_size=read32(restart+12);
    require(static_cast<unsigned char>(raw.at(base+10))==145,"Fixture did not use extended keeper base145");
    const auto rejects_phase=[](const std::string& bad){
        bool rejected=false;try{std::istringstream input(bad,std::ios::binary);(void)load_phase_session(input);}
        catch(const std::invalid_argument&){rejected=true;}
        require(rejected,"Malformed/unowned low-phase keeper envelope was accepted");
    };
    rejects_phase(raw.substr(base,base_size)); // Bare145 has no owning lifecycle/history envelope.
    auto unknown=raw;const auto flags=base+base_size+1;
    unknown.at(flags+1)=static_cast<char>(static_cast<unsigned char>(unknown.at(flags+1))|128u);
    rejects_phase(unknown);
    auto missing=raw;missing.at(restart+11)=0;rejects_phase(missing);
    auto invalid_presence=raw;invalid_presence.at(restart+11)=2;rejects_phase(invalid_presence);
    auto current=std::make_unique<MatchRuntimeState>();
    auto restored=std::make_unique<MatchRuntimeState>();
    for(const auto phase:{FieldSessionPhase::control_ready,FieldSessionPhase::ai_cell_decision}){
        *current=*state;current->session.phase=phase;validate_match_runtime(*current);
        *restored=reload_both(*current);
        require(restored->session.human_defense_choices && restored->session.human_defense_choices->actions==actions &&
            restored->session.human_defense_choices->subtypes==subtypes && restored->session.keeper_menu_action==3 &&
            restored->retained_defense_action==3 && restored->session.boundary_restart &&
            restored->session.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet &&
            restored->native_away_keeper_y==state->native_away_keeper_y,
            "Low-phase boundary continuation lost HDC10, retained043D, caller or native position");
    }
}
void field_round_selection_preserves_unwritten_physical_defense_action(){
    auto state=std::make_unique<MatchRuntimeState>(outlet_control_callback());
    state->session=prepare_session_control(state->session).state;
    state->session.phase=FieldSessionPhase::control_clock_pending;
    state->session.scheduling->field_cycle=4;
    auto& field=state->session.current.field;
    field.movement_region=field_ball_region(field.ball_x,field.ball_y);
    // A stationary synthetic field leaves exactly IDs3/4 available to the
    // actual selector. Other players retain a status after this round.
    for(auto& actor:field.motion){actor.target_cell=field.ball_cell;actor.status=2;}
    field.motion[field_motion_index(3)].status=0;
    field.motion[field_motion_index(4)].status=0;
    auto content=std::make_unique<MatchContent>();content->data=ShotContent{};
    content->data->movement=FieldPhaseContent{};content->data->movement->profiles.speeds.resize(1);
    content->data->control_movement=ControlMovementContent{};content->data->world_step=WorldStepContent{};
    content->data->field_players.skills.resize(1);content->data->goalkeepers.skills.resize(1);
    content->data->world_step->stamina_curve.fill(120);
    *state=reload_both(*state);
    const auto clock=std::make_unique<MatchRuntimeState>(step(*state,*content));
    require(clock->session.phase==FieldSessionPhase::field_round_pending &&
        clock->session.scheduling->field_cycle==5 && clock->retained_defense_action==3 &&
        clock->session.keeper_menu_action==3,"Control clock changed unwritten043D or failed to schedule selection");
    const auto round=std::make_unique<MatchRuntimeState>(step(reload_both(*clock),*content));
    require(round->session.phase==FieldSessionPhase::field_contact_pending &&
        round->session.current.field.selected_defenders==2 &&
        round->session.scheduling->selected_ids==std::array<std::uint8_t,5>{3,4,0,0,0},
        "Actual field round did not create the new selected defender prefix");
    require(round->retained_defense_action==3 && round->session.keeper_menu_action==3,
        "Field selection erased known043D without an owning action write");
    require(round->session.boundary_restart &&
        round->session.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet &&
        round->session.human_defense_choices &&
        round->session.human_defense_choices->actions==state->session.human_defense_choices->actions &&
        round->session.human_defense_choices->subtypes==state->session.human_defense_choices->subtypes,
        "Field selection retired keeper history or rewrote unrelated choice bytes");
    (void)reload_both(*round);
}
}
int main(){
    const std::pair<const char*,void(*)()> tests[]={
        {"numeric_placement",numeric_placement_establishes_only_native_provisional_position},
        {"new_position_codec",new_optional_position_survives_both_codecs_including_known_zero},
        {"old_absent_codec",absent_position_preserves_old18_19_20_serialization},
        {"provisional_outlet",provisional_outlet_uses_known_position_and_never_infers_it_from_ball},
        {"strict_outlet",strict_outlet_requires_current_observation_even_with_native_and_historical_positions},
        {"boundary_low_phase_codec",boundary_wrapped_low_phase_preserves_keeper_history_and_rejects_bad_envelopes},
        {"field_round_retained_action",field_round_selection_preserves_unwritten_physical_defense_action}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& error){++failed;std::cerr<<"FAIL "<<test.first<<": "<<error.what()<<'\n';}
    return failed?1:0;
}
