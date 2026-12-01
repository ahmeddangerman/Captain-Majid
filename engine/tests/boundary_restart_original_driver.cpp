#include "captain/boundary_restart_session.hpp"
#include "captain/control_session.hpp"
#include "captain/control_input.hpp"
#include "captain/match_runtime.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <array>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using namespace captain;
using Ram = std::array<std::uint8_t, 2048>;
void require(bool condition, const char* message) { if (!condition) throw std::invalid_argument(message); }
unsigned word(const Ram& r, unsigned a) { return unsigned(r[a]) | (unsigned(r[a + 1]) << 8); }
Ram decode(const std::string& text) {
    require(text.size() == 4096, "Expected private 2048-byte RAM capture");
    const auto nibble = [](char c) -> unsigned {
        if (c >= '0' && c <= '9') return unsigned(c - '0');
        if (c >= 'a' && c <= 'f') return unsigned(c - 'a' + 10);
        throw std::invalid_argument("Malformed private RAM hex");
    };
    Ram r{};
    for (unsigned i = 0; i != r.size(); ++i) r[i] = static_cast<std::uint8_t>(nibble(text[2 * i]) * 16 + nibble(text[2 * i + 1]));
    return r;
}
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
    return s;
}
BallTrajectoryContext trajectory(const Ram& r) {
    return {static_cast<std::uint16_t>(word(r, 0x634)), static_cast<std::uint16_t>(word(r, 0x636)),
            static_cast<std::uint16_t>(word(r, 0x639)), static_cast<std::uint16_t>(word(r, 0x63b)), r[0x62c], r[0x61b]};
}
void project(const PhaseSessionState& s, const BallTrajectoryContext& t, unsigned retained,bool target=false,bool goal_score=false) {
    const auto emit = [](auto value) { std::cout << +value << ' '; };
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
    for (auto id : s.scheduling->selected_ids) emit(id);
    const auto& a = *s.action;
    for (auto v : {a.action, a.menu_route, a.cursor, a.flash_counter, a.auxiliary, a.move_effect, a.move_flags}) emit(v);
    emit(a.power); emit(s.area_defender_cursor); emit(s.keeper_decision?s.keeper_decision->result_code:s.area_sequence_result); emit(s.saved_ball_flight_flag); emit(retained);
    emit(t.x); emit(t.y); emit(t.vx); emit(t.vy); emit(t.direction); emit(t.flags);
    if(target) {
        const auto& context=*s.boundary_restart;
        require(context.recipient5fc && context.cursor624 && context.raw626 && context.depth627 &&
                context.target_candidates && context.target_candidates->known_mask==15 && s.area_ai_target,
                "Full target projection requires genuine captured physical bytes");
        emit(*context.recipient5fc);emit(s.area_ai_target->cell);
        emit(s.restart_options?s.restart_options->cursor:*context.cursor624);emit(s.area_special_cursor);
        emit(*context.raw626);emit(*context.depth627);emit(context.target_candidates->count);
        for(auto id:context.target_candidates->ids)emit(id);
    }
    if(goal_score) {
        require(bool(s.score),"Goal-foul projection requires captured score bytes");
        emit(s.score->left_goals);emit(s.score->right_goals);emit(s.score->kickoff);
    }
    std::cout << '\n';
}
PhaseSessionState roundtrip(const PhaseSessionState& state) {
    std::ostringstream first(std::ios::binary); write_phase_session(first, state);
    std::istringstream input(first.str(), std::ios::binary);
    const auto loaded = load_phase_session(input);
    std::ostringstream second(std::ios::binary); write_phase_session(second, loaded);
    require(first.str() == second.str(), "Restart snapshot failed byte-identical roundtrip");
    return loaded;
}
PhaseSessionState roundtrip_match(const PhaseSessionState& state,unsigned& retained,
    MatchRuntimeState* continued=nullptr) {
    auto match=continued?*continued:MatchRuntimeState{};match.session=state;match.mode=MatchTimingMode::original_backed;
    match.retained_defense_action=static_cast<std::uint8_t>(retained);
    if(state.ball_trajectory)match.ball_fraction=MatchBallFraction{
        static_cast<std::uint8_t>(state.ball_trajectory->x),static_cast<std::uint8_t>(state.ball_trajectory->y)};
    MatchContentIdentity identity{};identity[0]=1;
    std::ostringstream first(std::ios::binary);write_match_save(first,match,identity);
    std::istringstream input(first.str(),std::ios::binary);const auto loaded=load_match_save(input,identity);
    std::ostringstream second(std::ios::binary);write_match_save(second,loaded,identity);
    require(first.str()==second.str(),"Restart match snapshot failed byte-identical roundtrip");
    if(continued)*continued=loaded;
    retained=loaded.retained_defense_action.value_or(255);return loaded.session;
}

}
int main(int argc,char** argv) try {
 using namespace captain;
 require(argc>=3 && (argc&1),
  "Usage: boundary-restart-original-driver PACK VELOCITY [--distance FILE] [--session-output NEW_PRIVATE.cmjsession] < private-commands");
 const char* session_output=nullptr;const char* distance_path=nullptr;
 for(int i=3;i<argc;i+=2) {
  const std::string option=argv[i];
  if(option=="--session-output" && !session_output)session_output=argv[i+1];
  else if(option=="--distance" && !distance_path)distance_path=argv[i+1];
  else throw std::invalid_argument("Unknown or repeated restart driver option");
 }
 std::ifstream pack(argv[1],std::ios::binary),ball_file(argv[2]);
 require(bool(pack) && bool(ball_file),"Missing private content");
 const auto content=load_shot_content(pack);const auto velocity=read_ball_velocity_content(ball_file);
 std::optional<PassDistanceContent> distance;
 if(distance_path){std::ifstream input(distance_path);require(bool(input),"Missing private distance content");distance=read_pass_distance_content(input);}
 require(bool(content.movement),"Restart flight requires movement geometry content");
 PhaseSessionState state{};BoundaryRestartObservation observed{};BallTrajectoryContext ball{};
 std::optional<MatchRuntimeState> field_runtime{};
 unsigned retained=255;bool started=false,target_mode=false,goal_score=false;std::string command,hex;
 while(std::cin>>command) {
  const auto next_byte=[]() {
   unsigned value=0;require(bool(std::cin>>value) && value<256,"Expected original byte input");
   return static_cast<std::uint8_t>(value);
  };
  if(command=="foul-position" || command=="foul-clock" || command=="foul-prepare" || command=="corner-position" || command=="corner-prepare" || command=="corner-clock")command="corner-random";
  else if(command=="corner-taker" || command=="corner-confirm")command="corner-poll";
  else if(command=="foul-poll")command="corner-poll";
  else if(command=="foul-ack")command="corner-ack";
  else if(command=="foul-delivery" || command=="foul-formation" || command=="corner-formation" || command=="corner-delivery")command="corner-next";
  if(command=="helper-throw") {
   const auto origin=next_byte(),offset=next_byte(),depth=next_byte(),bottom=next_byte(),held=next_byte();
   require(bottom<=1,"Invalid throw edge");const auto result=move_boundary_throw_target(origin,offset,depth,bottom!=0,held);
   std::cout<<+result.cell<<' '<<+result.horizontal_offset<<' '<<+result.depth<<' '<<result.scan_candidates<<'\n';continue;
  }
  if(command=="helper-recipient") {
   const auto owner=next_byte(),first=next_byte(),second=next_byte();std::array<std::uint8_t,8> row{};
   for(auto& value:row)value=next_byte();
   std::cout<<+select_boundary_corner_recipient(row,owner,first,second)<<'\n';continue;
  }
  if(command=="helper-taker") {
   require(bool(content.boundary_restart),"Missing original throw-in taker provider");
   const auto side=next_byte(),x=next_byte(),y=next_byte();
   std::cout<<+select_boundary_throw_in_taker(side,x,y,*content.boundary_restart)<<'\n';continue;
  }
  if(command=="helper-nav" || command=="helper-corner") {
   require(bool(content.boundary_restart),"Missing original boundary providers");
   const auto first=next_byte(),second=next_byte();
   if(command=="helper-nav")std::cout<<+navigate_boundary_restart_taker(first,second,*content.boundary_restart)<<'\n';
   else {const auto choice=choose_boundary_corner(first,second,*content.boundary_restart);
    std::cout<<+choice.formation<<' '<<+choice.taker<<' '<<+choice.candidate<<' '<<+choice.recipient_row<<'\n';}
   continue;
  }
  if(command=="corner-start" || command=="corner-keeper-start" || command=="foul-start" || command=="goal-foul-start") {
   field_runtime.reset();
   require(bool(std::cin>>hex),"Missing private corner caller RAM");const auto r=decode(hex);state=captured(r);ball=trajectory(r);
   state.phase=FieldSessionPhase::restart_position_ready;
   state.boundary_restart=BoundaryRestartContext{};auto& context=*state.boundary_restart;
   const bool goal_foul=command=="goal-foul-start";
   goal_score=goal_foul || command=="corner-keeper-start";
   context.caller=goal_foul?BoundaryRestartCaller::goal_foul:
    command=="foul-start"?BoundaryRestartCaller::field_foul:BoundaryRestartCaller::corner;
   context.cursor624=r[0x624];context.recipient5fc=r[0x5fc];
   context.raw626=r[0x626];context.depth627=r[0x627];context.target_candidates=BoundaryRestartTargetCandidates{};
   if(goal_foul) {
    context.retained_distance62b=r[0x62b];
    state.score=MatchScoreContext{r[0x28],r[0x29],r[0x629]};
   }
   if(context.caller==BoundaryRestartCaller::field_foul || context.caller==BoundaryRestartCaller::goal_foul) {
    state.human_defense_choices=HumanDefenseChoices{};
    for(unsigned i=0;i<5;++i) {
     state.human_defense_choices->actions[i]=r[0x60b+i];
     state.human_defense_choices->subtypes[i]=r[0x606+i];
    }
   }
   context.target_candidates->count=r[0x430];
   for(unsigned i=0;i<4;++i)context.target_candidates->ids[i]=r[0x431+i];
   state.area_ai_target=PhaseSessionState::AreaAiTarget{r[0x5fc],r[0x638],0};state.area_special_cursor=r[0x625];
   observed=BoundaryRestartObservation{};observed.position=AreaShotFlightPosition{r[0x634],r[0x636],
    static_cast<std::uint16_t>(word(r,0x639)),static_cast<std::uint16_t>(word(r,0x63b))};
   if(goal_foul)observed.retained_flight_distance=r[0x62b];
   for(unsigned i=state.current.field.selected_defenders;i<5;++i)state.scheduling->selected_ids[i]=0;
   retained=r[0x43d];started=true;target_mode=true;
  } else if(command=="throw-start" || command=="throw-start-choices") {
   field_runtime.reset();
   goal_score=false;
   require(bool(std::cin>>hex),"Missing private throw-target RAM");const auto r=decode(hex);state=captured(r);ball=trajectory(r);
   if(command=="throw-start-choices") {
    state.human_defense_choices=HumanDefenseChoices{};
    for(unsigned i=0;i<5;++i) {
     state.human_defense_choices->actions[i]=r[0x60b+i];
     state.human_defense_choices->subtypes[i]=r[0x606+i];
    }
   }
   state.phase=FieldSessionPhase::restart_target_poll;state.area_special_cursor=r[0x625];
   state.boundary_restart=BoundaryRestartContext{BoundaryRestartCaller::throw_in,r[0x624],r[0x626],r[0x627]};
   BoundaryRestartTargetCandidates candidates{};candidates.count=r[0x430];
   for(unsigned i=0;i<4;++i)candidates.ids[i]=r[0x431+i];
   state.boundary_restart->target_candidates=candidates;state.boundary_restart->recipient5fc=r[0x5fc];
   state.area_ai_target=PhaseSessionState::AreaAiTarget{r[0x5fc],r[0x638],0};
   observed=BoundaryRestartObservation{};
   observed.position=AreaShotFlightPosition{r[0x634],r[0x636],static_cast<std::uint16_t>(word(r,0x639)),static_cast<std::uint16_t>(word(r,0x63b))};
   observed.retained_flight_distance=r[0x62b];
   for(unsigned i=state.current.field.selected_defenders;i<5;++i)state.scheduling->selected_ids[i]=0;
   retained=r[0x43d];started=true;target_mode=true;
  } else if(command=="goal-start") {
   field_runtime.reset();
   goal_score=false;
   require(bool(std::cin>>hex),"Missing private RAM");const auto r=decode(hex);state=captured(r);ball=trajectory(r);
   state.phase=FieldSessionPhase::restart_delivery_ready;
   state.boundary_restart=BoundaryRestartContext{BoundaryRestartCaller::goal_kick,r[0x624],{}, {}};
   state.area_ai_target=PhaseSessionState::AreaAiTarget{r[0x5fc],r[0x638],0};
   for(unsigned i=state.current.field.selected_defenders;i<5;++i)state.scheduling->selected_ids[i]=0;
   observed=BoundaryRestartObservation{};
   observed.position=AreaShotFlightPosition{r[0x634],r[0x636],static_cast<std::uint16_t>(word(r,0x639)),static_cast<std::uint16_t>(word(r,0x63b))};
   observed.retained_flight_distance=r[0x62b];retained=r[0x43d];started=true;target_mode=false;
  } else {
   require(started,"Restart command requires a captured caller");
   if(command=="corner-next" || command=="corner-poll" || command=="goal-foul-poll" || command=="corner-random" || command=="corner-ack") {
    BoundaryRestartObservation capture{};
    if(command=="corner-poll" || command=="goal-foul-poll")capture.buttons=std::array<std::uint8_t,2>{next_byte(),next_byte()};
    if(command=="corner-ack") {
     const auto facing=next_byte(),motion=next_byte(),display=next_byte();
     capture.presentation=BoundaryRestartPresentation{facing,motion,display};
    }
    if(command=="corner-random" || command=="corner-ack" || command=="goal-foul-poll")
     capture.random_values=std::array<std::uint8_t,2>{next_byte(),next_byte()};
    state=advance_boundary_restart(state,capture,content,distance?&*distance:nullptr).state;
   } else if(command=="throw-poll") {
    BoundaryRestartObservation poll{};const auto held=next_byte(),pressed=next_byte();
    poll.buttons=std::array<std::uint8_t,2>{held,pressed};state=advance_boundary_restart(state,poll,content).state;
   } else if(command=="throw-clock") {
    const auto first=next_byte(),second=next_byte();BoundaryRestartObservation clock{};
    clock.random_values=std::array<std::uint8_t,2>{first,second};state=advance_boundary_restart(state,clock,content).state;
   } else if(command=="throw-ack") {
    const auto facing=next_byte(),motion=next_byte(),display=next_byte();BoundaryRestartObservation ack{};
    ack.presentation=BoundaryRestartPresentation{facing,motion,display};state=advance_boundary_restart(state,ack,content).state;
   } else if(command=="contact-wait")state=advance_boundary_restart(state,{},content).state;
   else if(command=="contact-prepare-pending") {
    require(state.phase==FieldSessionPhase::restart_contact_wait,"Pending defender export requires its genuine wait checkpoint");
    state=advance_boundary_restart(state,{},content).state;retained=state.area_contact->defense_action;
   }
   else if(command=="contact-prepare" || command=="contact-result" || command=="contact-ack") {
    const auto facing=next_byte(),motion=next_byte(),display=next_byte(),first=next_byte(),second=next_byte();
    BoundaryRestartObservation capture{};capture.presentation=BoundaryRestartPresentation{facing,motion,display};
    capture.random_values=std::array<std::uint8_t,2>{first,second};
    if(command!="contact-ack")state=advance_boundary_restart(state,{},content).state;
    state=advance_boundary_restart(state,capture,content).state;
    if(command=="contact-prepare")retained=state.area_contact->defense_action;
   } else if(command=="contact-compare" || command=="contact-tail" || command=="contact-recover") {
    const auto first=next_byte(),second=next_byte();BoundaryRestartObservation capture{};
    capture.random_values=std::array<std::uint8_t,2>{first,second};state=advance_boundary_restart(state,capture,content).state;
   } else if(command=="field-poll") {
    const auto held=next_byte(),pressed=next_byte(),first=next_byte(),second=next_byte();
    require(state.phase==FieldSessionPhase::control_ready && content.control_movement,
     "Post-restart field poll requires actual control-ready and movement content");
    state.current.field.random_first=first;state.current.field.random_second=second;
    state=poll_session_control(state,held,pressed,content.field_players,*content.movement,*content.control_movement).state;
    if(field_runtime){field_runtime->session=state;field_runtime->random_values_known=true;}
    target_mode=false;
   } else if(command=="field-clock") {
    const auto first=next_byte(),second=next_byte();
    require(state.phase==FieldSessionPhase::control_clock_pending && content.world_step,
     "Post-restart field clock requires its genuine pending phase and world content");
    state.current.field.random_first=first;state.current.field.random_second=second;
    state=advance_control_tick(state,content.field_players,content.goalkeepers,*content.world_step).state;
    if(field_runtime){field_runtime->session=state;field_runtime->random_values_known=true;}
    target_mode=false;
   } else if(command=="field-round-idle" || command=="field-round-observed") {
    const auto first=next_byte(),second=next_byte();
    require(state.phase==FieldSessionPhase::field_round_pending && content.control_movement && content.world_step,
     "Field round requires its genuine pending phase and original movement/world content");
    std::array<LogicalButtons,22> inputs{};
    if(command=="field-round-observed")for(auto& input:inputs) {
     input.held=next_byte();input.pressed=next_byte();
    }
    state.current.field.random_first=first;state.current.field.random_second=second;
    state=advance_control_field_round(state,content.field_players,*content.movement,*content.control_movement,
     *content.world_step,inputs).state;
    if(field_runtime){field_runtime->session=state;field_runtime->random_values_known=true;}
    target_mode=false;
   } else if(command=="runtime-field") {
    const auto ack=next_byte(),held=next_byte(),pressed=next_byte();
    const auto facing=next_byte(),motion=next_byte(),display=next_byte(),first=next_byte(),second=next_byte();
    require(ack<=1,"Field runtime capture requires tick0 or presentation-ack1");
    if(!field_runtime)field_runtime=MatchRuntimeState{};
    auto& runtime=*field_runtime;runtime.session=state;runtime.mode=MatchTimingMode::original_backed;
    runtime.retained_defense_action=static_cast<std::uint8_t>(retained);
    runtime.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(ball.x),static_cast<std::uint8_t>(ball.y)};
    MatchContent actual{};actual.data=content;actual.ball_velocity=velocity;
    if(distance)actual.pass_distance=*distance;
    actual.field_encounter_observation=FieldEncounterObservation{};
    auto& capture=*actual.field_encounter_observation;
    capture.random_values=std::array<std::uint8_t,2>{first,second};
    capture.position=AreaShotFlightPosition{static_cast<std::uint8_t>(ball.x),static_cast<std::uint8_t>(ball.y),ball.vx,ball.vy};
    if(ack || state.phase==FieldSessionPhase::action_menu_pending || state.phase==FieldSessionPhase::field_contact_pending)
     capture.presentation=FieldEncounterPresentation{facing,motion,display};
    const auto advanced=step_match(runtime,{ack?MatchInputKind::presentation_complete:MatchInputKind::tick,
     runtime.last_sequence+1u,held,pressed},actual);
    if(advanced.unsupported)throw std::invalid_argument("Post-restart field runtime failed: "+advanced.diagnostic);
    runtime=advanced.state;state=runtime.session;retained=runtime.retained_defense_action.value_or(255);
    target_mode=false;
   } else if(command=="runtime" || command=="runtime-post" || command=="runtime-outlet") {
    const auto ack=next_byte(),held=next_byte(),pressed=next_byte();
    const auto facing=next_byte(),motion=next_byte(),display=next_byte(),first=next_byte(),second=next_byte();
    require(ack<=1,"Runtime capture requires tick0 or presentation-ack1");
    MatchRuntimeState runtime{};runtime.session=state;runtime.mode=MatchTimingMode::original_backed;
    runtime.retained_defense_action=static_cast<std::uint8_t>(retained);
    runtime.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(ball.x),static_cast<std::uint8_t>(ball.y)};
    MatchContent actual{};actual.data=content;actual.ball_velocity=velocity;
    if(distance)actual.pass_distance=*distance;
    actual.boundary_restart_observation=BoundaryRestartObservation{};
    actual.boundary_restart_observation->random_values=std::array<std::uint8_t,2>{first,second};
    actual.boundary_restart_observation->presentation=BoundaryRestartPresentation{facing,motion,display};
    if(command=="runtime-post")actual.boundary_restart_observation->presentation->move_flags=next_byte();
    if(command=="runtime-outlet") {
     const auto y=next_byte();
     if(state.current.field.side)actual.boundary_restart_observation->away_keeper_y=y;
     else actual.boundary_restart_observation->home_keeper_y=y;
    }
    const auto advanced=step_match(runtime,{ack?MatchInputKind::presentation_complete:MatchInputKind::tick,1,held,pressed},actual);
    if(advanced.unsupported)throw std::invalid_argument("Captured runtime operation failed: "+advanced.diagnostic);
    state=advanced.state.session;retained=advanced.state.retained_defense_action.value_or(255);
    if(!state.area_ai_target || state.phase==FieldSessionPhase::keeper_area_prepared)target_mode=false;
   } else if(command=="control") {
    require(state.phase==FieldSessionPhase::restart_control_entry || state.phase==FieldSessionPhase::restart_intercepted_control,
     "Control continuation requires its genuine E0DF caller");
    state=prepare_session_control(state).state;
   } else if(command=="area-route") {
    require(state.phase==FieldSessionPhase::restart_area_entry,"Area route requires the actual DE88/8C31 caller");
    MatchRuntimeState runtime{};runtime.session=state;runtime.mode=MatchTimingMode::original_backed;
    runtime.retained_defense_action=static_cast<std::uint8_t>(retained);
    runtime.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(ball.x),static_cast<std::uint8_t>(ball.y)};
    MatchContent actual{};actual.data=content;actual.boundary_restart_observation=BoundaryRestartObservation{};
    actual.boundary_restart_observation->random_values=std::array<std::uint8_t,2>{state.current.field.random_first,state.current.field.random_second};
    const auto routed=step_match(runtime,{MatchInputKind::tick,1},actual);
    if(routed.unsupported)throw std::invalid_argument("Area route failed: "+routed.diagnostic);
    state=routed.state.session;retained=routed.state.retained_defense_action.value_or(255);target_mode=false;
   } else if(command=="area-ack") {
    const auto facing=next_byte(),motion=next_byte(),display=next_byte();BoundaryRestartObservation ack{};
    ack.presentation=BoundaryRestartPresentation{facing,motion,display};
    state=advance_boundary_restart(state,ack,content).state;
   } else if(command=="assert-flight") {
    const auto counter=next_byte(),flight_distance=next_byte(),destination=next_byte();
    require(state.shot_flight && state.shot_flight->counter==counter && state.shot_flight->distance==flight_distance &&
     state.shot_flight->destination==destination,"Actual flight assertion disagrees with decoded native state");
   } else if(command=="assert-choices") {
    std::array<std::uint8_t,5> actions{},subtypes{};
    for(auto& action:actions)action=next_byte();
    for(auto& subtype:subtypes)subtype=next_byte();
    require(state.human_defense_choices && state.human_defense_choices->actions==actions &&
     state.human_defense_choices->subtypes==subtypes,
     "Actual retained060B/0606 choice assertion disagrees with decoded native state");
   } else if(command=="checkpoint") {
    // An original return with no represented writes may share a native state.
   } else if(command=="begin")state=begin_boundary_restart_flight(state,observed,content.movement->geometry,velocity);
   else if(command=="step")state=advance_boundary_restart_flight(state).state;
   else if(command=="cell") {
    unsigned first,second;require(bool(std::cin>>first>>second) && first<256 && second<256,"Invalid current random observation");
    state.current.field.random_first=static_cast<std::uint8_t>(first);state.current.field.random_second=static_cast<std::uint8_t>(second);
    state=resolve_boundary_restart_flight_cell(state);
   } else if(command=="return") {
    if(target_mode || state.boundary_restart->caller==BoundaryRestartCaller::corner) {
     state=advance_boundary_restart(state,{},content).state;
    } else {
    unsigned facing,motion,display;
    require(bool(std::cin>>facing>>motion>>display) && (facing==0 || facing==64) && motion<256 && display<256,
     "Restart return requires actual script28 postconditions");
    state=advance_boundary_restart(state,{},content).state;
    BoundaryRestartObservation ack{};ack.presentation=BoundaryRestartPresentation{
     static_cast<std::uint8_t>(facing),static_cast<std::uint8_t>(motion),static_cast<std::uint8_t>(display)};
    state=advance_boundary_restart(state,ack,content).state;
    }
   } else throw std::invalid_argument("Unknown restart comparison command");
   if(state.phase==FieldSessionPhase::restart_options_pending && state.boundary_restart)target_mode=false;
   if(state.boundary_restart && state.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet && state.area_ai_target &&
      state.phase==FieldSessionPhase::restart_flight_setup)
    target_mode=true;
   if(state.ball_trajectory)ball=*state.ball_trajectory;
  }
  if(state.keeper_decision)retained=state.keeper_decision->defense_action;
  else if(state.keeper_menu_action)retained=*state.keeper_menu_action;
  else if(state.phase==FieldSessionPhase::restart_wall_result_pending && state.area_contact)
   retained=state.area_contact->defense_action;
  state=roundtrip(state);state=roundtrip_match(state,retained,field_runtime?&*field_runtime:nullptr);
  if(state.ball_trajectory)ball=*state.ball_trajectory;
  else {
   // The cache holds the observed low/velocity bytes;635/637 are always the
   // same physical integer bytes owned by the current field snapshot.
   ball.x=static_cast<std::uint16_t>((unsigned(state.current.field.ball_x)<<8)|(ball.x&255u));
   ball.y=static_cast<std::uint16_t>((unsigned(state.current.field.ball_y)<<8)|(ball.y&255u));
   ball.direction=state.recovery->x_jitter_control;
   ball.flags=state.saved_ball_flight_flag;
  }
  project(state,ball,retained,target_mode,goal_score);
 }
 require(std::cin.eof(),"Malformed restart command stream");
 if(session_output) {
  require(started,"Session export requires a captured caller");
  namespace fs=std::filesystem;
  const auto private_root=fs::weakly_canonical(fs::absolute("../Captain-Majid-analysis"));
  const auto output_path=fs::weakly_canonical(fs::absolute(session_output));
  const auto relative=output_path.lexically_relative(private_root);
  require(!relative.empty() && !relative.is_absolute() && *relative.begin()!=fs::path("..") &&
   output_path.extension()==".cmjsession","Session evidence must remain in private Captain-Majid-analysis");
  auto temporary=output_path;temporary+=".tmp";
  require(!fs::exists(output_path) && !fs::exists(temporary),"Session evidence output must be new");
  std::ostringstream encoded(std::ios::binary);write_phase_session(encoded,state);
  fs::create_directories(output_path.parent_path());
  std::ofstream output(temporary,std::ios::binary);output<<encoded.str();output.close();
  require(!output.fail(),"Unable to write complete private session evidence");fs::rename(temporary,output_path);
 }
 return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
