#include "captain/special_move_phase.hpp"
#include "captain/special_shot_story.hpp"
#include "captain/field_encounter_session.hpp"
#include "captain/goal_session.hpp"
#include "captain/restart_options.hpp"
#include "captain/kickoff_session.hpp"
#include "captain/match_save.hpp"
#include "captain/match_client.hpp"
#include "captain/phase_session_io.hpp"
#include <fstream>
#include <filesystem>
#include <iomanip>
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
    if(s.action->menu_route==1)s.keeper_area=KeeperAreaContext{r[0x61a]};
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
    return s;
}
void project(const PhaseSessionState& s, const BallTrajectoryContext& t, unsigned retained,bool score_projection,bool special_projection) {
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
    if(special_projection) {
        const auto& special=*s.special_move_context;
        require(special.story_stage2b && special.flags448 && special.cursor622 && special.defense_effect445 &&
            special.defense_subtype43e && special.move_cost43f && special.prepared_strength32,
            "Full special projection requires the captured physical bytes");
        emit(*special.story_stage2b);emit(*special.flags448);emit(*special.cursor622);emit(*special.defense_effect445);
        emit(*special.defense_subtype43e);emit(*special.move_cost43f);emit(*special.prepared_strength32);
    }
    if(score_projection){require(bool(s.score),"Missing captured score");emit(s.score->left_goals);emit(s.score->right_goals);emit(s.score->kickoff);}
    std::cout << '\n';
}

SpecialMoveNamespace name_space(const std::string& name) {
    if(name=="attack")return SpecialMoveNamespace::field_attack;
    if(name=="defense")return SpecialMoveNamespace::field_defense;
    if(name=="keeper")return SpecialMoveNamespace::keeper;
    throw std::invalid_argument("Unknown special namespace");
}
unsigned bounded(std::istream& input,unsigned maximum) {
    unsigned value=0;require(bool(input>>value) && value<=maximum,"Expected bounded unsigned command input");return value;
}
PhaseSessionState continue_codecs(const PhaseSessionState& state,unsigned& retained,
    const MatchContentIdentity& identity,BallTrajectoryContext& observed_cache,MatchRuntimeState* runtime_state=nullptr) {
    std::ostringstream first(std::ios::binary);write_phase_session(first,state);
    std::istringstream input(first.str(),std::ios::binary);const auto phase=load_phase_session(input);
    std::ostringstream second(std::ios::binary);write_phase_session(second,phase);
    require(first.str()==second.str(),"Special phase codec changed serialized bytes");
    MatchRuntimeState match=runtime_state?*runtime_state:MatchRuntimeState{};
    match.session=phase;match.mode=MatchTimingMode::original_backed;
    match.random_values_known=true;match.retained_defense_action=static_cast<std::uint8_t>(retained);
    // Menu operations do not own an active flight or its cached velocity.
    // Actual low bytes remain explicit outer match observations instead.
    match.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(observed_cache.x),
        static_cast<std::uint8_t>(observed_cache.y)};
    std::ostringstream saved(std::ios::binary);write_match_save(saved,match,identity);
    std::istringstream saved_input(saved.str(),std::ios::binary);const auto restored=load_match_save(saved_input,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
    require(saved.str()==again.str(),"Special match codec changed serialized bytes");
    require(bool(restored.retained_defense_action),"Special match lost the observed043D byte");
    require(restored.ball_fraction && restored.ball_fraction->x==static_cast<std::uint8_t>(observed_cache.x) &&
        restored.ball_fraction->y==static_cast<std::uint8_t>(observed_cache.y),"Special match lost the observed ball low bytes");
    // Continue modeled aliases from the decoded native state. Only the two
    // unused velocity words remain unchanged external RAM reference columns.
    observed_cache.x=static_cast<std::uint16_t>((unsigned(restored.session.current.field.ball_x)<<8u)|restored.ball_fraction->x);
    observed_cache.y=static_cast<std::uint16_t>((unsigned(restored.session.current.field.ball_y)<<8u)|restored.ball_fraction->y);
    observed_cache.direction=restored.session.recovery->x_jitter_control;
    observed_cache.flags=restored.session.saved_ball_flight_flag;
    retained=*restored.retained_defense_action;if(runtime_state)*runtime_state=restored;return restored.session;
}
}
int main(int argc,char** argv)try {
    using namespace captain;
    require(argc>=2,"Usage: special-move-phase-original-driver PACK [--export-dir PRIVATE_DIR] [--pass-distance FILE] [--ball-velocity FILE] < private-commands");
    std::filesystem::path export_directory;std::string pass_bytes,velocity_bytes;
    const auto read_bytes=[](const char* path) {
        std::ifstream input(path,std::ios::binary);require(bool(input),"Missing explicit auxiliary content");
        return std::string{std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
    };
    for(int i=2;i<argc;++i) {
        const std::string option=argv[i];require(i+1<argc,"Missing proof driver option value");
        if(option=="--export-dir")export_directory=argv[++i];
        else if(option=="--pass-distance")pass_bytes=read_bytes(argv[++i]);
        else if(option=="--ball-velocity")velocity_bytes=read_bytes(argv[++i]);
        else throw std::invalid_argument("Unknown proof driver option");
    }
    std::ifstream pack(argv[1],std::ios::binary);require(bool(pack),"Missing private content");
    const std::string pack_bytes{std::istreambuf_iterator<char>(pack),std::istreambuf_iterator<char>()};
    require(!pack.bad(),"Cannot read private content");
    std::istringstream content_input(pack_bytes,std::ios::binary);const auto content=load_shot_content(content_input);
    const auto identity=match_content_identity(pack_bytes,pass_bytes,velocity_bytes);
    if(!export_directory.empty())std::filesystem::create_directories(export_directory);
    unsigned exported_rows=0;
    PhaseSessionState state{};BallTrajectoryContext observed_cache{};unsigned retained=255;bool started=false,score_projection=false,special_projection=true;
    std::optional<MatchRuntimeState> runtime;
    std::vector<ControlPresentationRequest> requests;
    std::string command;
    while(std::cin>>command) {
        if(command=="start" || command=="start-story" || command=="start-runtime") {
            std::string name,hex;require(bool(std::cin>>name>>hex),"Missing original caller cut");
            const auto ns=name_space(name);require(ns!=SpecialMoveNamespace::keeper,"Keeper menu has a separate owning caller");
            const auto ram=decode(hex);state=captured(ram);retained=ram[0x43d];
            observed_cache={static_cast<std::uint16_t>(word(ram,0x634)),static_cast<std::uint16_t>(word(ram,0x636)),
                static_cast<std::uint16_t>(word(ram,0x639)),static_cast<std::uint16_t>(word(ram,0x63b)),ram[0x62c],ram[0x61b]};
            state.phase=ns==SpecialMoveNamespace::field_attack?FieldSessionPhase::attack_choice_pending:FieldSessionPhase::field_contact_pending;
            started=true;score_projection=command=="start-story";special_projection=true;requests.clear();
            runtime.reset();
            if(command=="start-runtime") {
                score_projection=true;runtime=MatchRuntimeState{};runtime->session=state;
                runtime->mode=MatchTimingMode::original_backed;runtime->random_values_known=true;
                runtime->retained_defense_action=static_cast<std::uint8_t>(retained);
                if(ns==SpecialMoveNamespace::field_defense) {
                    runtime->defense_menu=MatchDefenseMenu{};auto& menu=*runtime->defense_menu;
                    menu.stage=MatchDefenseStage::choice_confirmed;menu.defender_count=state.current.field.selected_defenders;
                    menu.poll.cursor=state.action->cursor;menu.poll.flash_counter=state.action->flash_counter;
                    menu.poll.defense.pressed=ram[0x1e];
                    for(unsigned i=0;i<4;++i){menu.poll.defense.actions[i]=ram[0x60b+i];menu.poll.defense.subtypes[i]=ram[0x606+i];}
                }
            }
        } else {
            require(started,"Missing original caller start");
            if(command=="projection-core")special_projection=false;
            else if(command=="projection-full")special_projection=true;
            else if(command=="assert-strength-unknown") {
                require(state.special_move_context && !state.special_move_context->prepared_strength32,
                    "Repurposed32 word is still claimed as modeled strength");
            } else if(command=="runtime-tick" || command=="runtime-ack") {
                require(bool(runtime),"Missing actual runtime caller start");runtime->session=state;
                MatchContent supplied{};supplied.data=content;std::uint8_t held=0,pressed=0;
                if(command=="runtime-tick") {
                    held=static_cast<std::uint8_t>(bounded(std::cin,255));pressed=static_cast<std::uint8_t>(bounded(std::cin,255));
                } else {
                    supplied.field_encounter_observation=FieldEncounterObservation{};
                    auto& observed=*supplied.field_encounter_observation;observed.presentation=FieldEncounterPresentation{};
                    observed.presentation->facing=static_cast<std::uint8_t>(bounded(std::cin,255));
                    observed.presentation->motion=static_cast<std::uint8_t>(bounded(std::cin,255));
                    observed.presentation->display_flags=static_cast<std::uint8_t>(bounded(std::cin,255));
                    const auto first=static_cast<std::uint8_t>(bounded(std::cin,255));
                    const auto second=static_cast<std::uint8_t>(bounded(std::cin,255));observed.random_values=std::array<std::uint8_t,2>{first,second};
                }
                auto step=step_match(*runtime,client_input(*runtime,held,pressed),supplied);
                if(step.unsupported)throw std::invalid_argument("Special runtime proof rejected: "+step.diagnostic);
                *runtime=std::move(step.state);state=runtime->session;retained=*runtime->retained_defense_action;
                requests.clear();for(const auto& event:step.events)requests.push_back(event.presentation);
            } else if(command=="options" || command=="begin") {
                const auto actor=static_cast<std::uint8_t>(bounded(std::cin,255));std::string name;
                require(bool(std::cin>>name),"Missing special namespace");const auto action=static_cast<std::uint8_t>(bounded(std::cin,255));
                if(command=="options") {
                    const auto options=session_special_move_options(state,actor,name_space(name),action,content);
                    std::cout<<options.size();for(auto raw:options)std::cout<<' '<<unsigned(raw);std::cout<<'\n';continue;
                }
                state=begin_session_special_move_menu(state,actor,name_space(name),action,content);
            } else if(command=="poll") {
                state=poll_session_special_move_menu(state,static_cast<std::uint8_t>(bounded(std::cin,255)));
            } else if(command=="inspect")state=inspect_session_special_move_menu(state,content);
            else if(command=="normalize")state=normalize_session_special_move_attack(state);
            else if(command=="normalize-shot") {
                auto step=normalize_session_special_shot(state);state=std::move(step.state);requests=std::move(step.presentation);
            } else if(command=="story-prepare" || command=="goal-options" || command=="kickoff-ack") {
                FieldEncounterPresentation presentation{};presentation.facing=static_cast<std::uint8_t>(bounded(std::cin,255));
                presentation.motion=static_cast<std::uint8_t>(bounded(std::cin,255));
                presentation.display_flags=static_cast<std::uint8_t>(bounded(std::cin,255));
                state=apply_field_encounter_presentation(state,presentation);
                if(command=="story-prepare") {
                    state.current.field.random_first=static_cast<std::uint8_t>(bounded(std::cin,255));
                    state.current.field.random_second=static_cast<std::uint8_t>(bounded(std::cin,255));
                    auto step=prepare_session_scripted_shot(state,content);state=std::move(step.state);requests=std::move(step.presentation);
                } else if(command=="goal-options") {
                    auto step=open_prepared_restart_options(state);state=std::move(step.state);requests=std::move(step.presentation);
                } else state=continue_prepared_session_kickoff(state);
            } else if(command=="story-goal") {
                require(bool(state.score),"Missing actual score baseline");
                auto step=register_session_scripted_goal(state,*state.score,content);state=std::move(step.state);requests=std::move(step.presentation);
            } else if(command=="options-poll") {
                const auto held=static_cast<std::uint8_t>(bounded(std::cin,255));
                const auto pressed=static_cast<std::uint8_t>(bounded(std::cin,255));
                auto step=poll_prepared_restart_options(state,held,pressed);state=std::move(step.state);requests=std::move(step.presentation);
            } else if(command=="goal-restart")state=continue_prepared_goal_restart(state);
            else if(command=="kickoff-cleanup") {
                require(bool(content.kickoff),"Missing actual kickoff content");
                state=prepare_session_kickoff_formation(state,state.current.field.side,content.kickoff->formation,true);
            } else if(command=="kickoff-receiver") {
                require(bool(content.kickoff),"Missing actual kickoff content");
                const auto random=static_cast<std::uint8_t>(bounded(std::cin,255));
                state.current.field.random_first=random;
                state=prepare_session_kickoff_receiver(state,random,content.kickoff->receivers,&content.kickoff->formation);
            } else if(command=="kickoff-ball")state=prepare_session_kickoff_ball(state);
            else if(command=="control") {
                auto step=prepare_session_control(state);state=std::move(step.state);requests=std::move(step.presentation);
            } else if(command=="assert-requests") {
                require(requests.size()==bounded(std::cin,255),"Actual request count mismatch");
                for(const auto& request:requests) {
                    require(static_cast<unsigned>(request.kind)==bounded(std::cin,255) && request.id==bounded(std::cin,255),
                        "Actual request kind/id mismatch");
                }
            }
            else if(command=="assert-choices") {
                require(bool(state.human_defense_choices),"Missing observed canonical choices");
                for(auto raw:state.human_defense_choices->actions)require(raw==bounded(std::cin,255),"Actual060B choice mismatch");
                for(auto raw:state.human_defense_choices->subtypes)require(raw==bounded(std::cin,255),"Actual0606 subtype mismatch");
            } else if(command=="assert-options") {
                require(state.special_move_context && state.special_move_context->menu,"Missing retained raw catalog");
                const auto& options=state.special_move_context->menu->chooser.special_options;
                require(options.size()==bounded(std::cin,255),"Actual0430 catalog count mismatch");
                for(auto raw:options)require(raw==bounded(std::cin,255),"Actual0431 ordered catalog mismatch");
            } else throw std::invalid_argument("Unknown special phase proof command");
        }
        state=continue_codecs(state,retained,identity,observed_cache,runtime?&*runtime:nullptr);
        require(!state.ball_trajectory,"Menu-only proof invented an active flight context");
        if(!export_directory.empty()) {
            std::ostringstream name;name<<"row-"<<std::setfill('0')<<std::setw(6)<<exported_rows++;
            std::ofstream phase_file(export_directory/(name.str()+".cmjsession"),std::ios::binary);
            require(bool(phase_file),"Cannot write explicit private session export");write_phase_session(phase_file,state);
            MatchRuntimeState match=runtime?*runtime:MatchRuntimeState{};match.session=state;
            match.mode=MatchTimingMode::original_backed;match.random_values_known=true;
            match.retained_defense_action=static_cast<std::uint8_t>(retained);
            match.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(observed_cache.x),static_cast<std::uint8_t>(observed_cache.y)};
            std::ofstream match_file(export_directory/(name.str()+".cmjmatch"),std::ios::binary);
            require(bool(match_file),"Cannot write explicit private match export");write_match_save(match_file,match,identity);
            require(bool(phase_file)&&bool(match_file),"Failed writing explicit private proof exports");
        }
        project(state,observed_cache,retained,score_projection,special_projection);
    }
    require(std::cin.eof(),"Malformed special phase proof input");return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
