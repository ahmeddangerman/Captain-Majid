#include "captain/special_move_phase.hpp"
#include "captain/home_area_shot_session.hpp"
#include "captain/keeper_session.hpp"
#include "captain/keeper_outcome_session.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <cctype>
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
std::string read_bytes(const char* path) {
    std::ifstream input(path,std::ios::binary);require(bool(input),"Missing explicit proof content file");
    const std::string bytes{std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
    require(!input.bad(),"Cannot read explicit proof content file");return bytes;
}
std::filesystem::path prepare_export_directory(const std::filesystem::path& requested) {
    if(requested.empty())return {};
    const auto path=std::filesystem::weakly_canonical(std::filesystem::absolute(requested));
    bool private_path=false;
    for(auto ancestor=path;ancestor!=ancestor.parent_path();ancestor=ancestor.parent_path()) {
        require(!std::filesystem::exists(ancestor/".git"),"Proof exports cannot be inside a Git checkout");
        auto name=ancestor.filename().string();
        for(auto& c:name)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if(name=="captain-majid-analysis" && ancestor!=path)private_path=true;
    }
    require(private_path,"Proof exports must be inside the explicit private Captain-Majid-analysis tree");
    require(!std::filesystem::exists(path) || (std::filesystem::is_directory(path) && std::filesystem::is_empty(path)),
        "Proof export directory must be new or empty");
    std::filesystem::create_directories(path);return path;
}
void export_decoded(const std::filesystem::path& directory,unsigned row,const MatchRuntimeState& state,
    const MatchContentIdentity& identity) {
    if(directory.empty())return;
    std::ostringstream stem;stem<<"row-"<<std::setfill('0')<<std::setw(6)<<row;
    const auto phase_path=directory/(stem.str()+".cmjsession"),match_path=directory/(stem.str()+".cmjmatch");
    require(!std::filesystem::exists(phase_path) && !std::filesystem::exists(match_path),
        "Refusing to overwrite an existing proof export");
    std::ostringstream phase(std::ios::binary),match(std::ios::binary);
    write_phase_session(phase,state.session);write_match_save(match,state,identity);
    std::ofstream phase_file(phase_path,std::ios::binary),match_file(match_path,std::ios::binary);
    require(bool(phase_file) && bool(match_file),"Cannot create explicit private proof export");
    const auto phase_bytes=phase.str(),match_bytes=match.str();
    phase_file.write(phase_bytes.data(),static_cast<std::streamsize>(phase_bytes.size()));
    match_file.write(match_bytes.data(),static_cast<std::streamsize>(match_bytes.size()));
    phase_file.flush();match_file.flush();
    require(bool(phase_file) && bool(match_file),"Cannot write explicit private proof export");
}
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
    s.keeper_area=KeeperAreaContext{r[0x61a]};
    return s;
}
void project(const PhaseSessionState& s, const BallTrajectoryContext& t, unsigned retained) {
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
    // The C606 handoff retires the prepared32 alias. This explicitly switches
    // that endpoint to core227; assertions below verify retained knownness.
    if(!s.special_move_context || !s.special_move_context->prepared_strength32) {
        std::cout << '\n';return;
    }
    const auto& special=*s.special_move_context;
    require(special.story_stage2b && special.flags448 && special.cursor622 && special.defense_effect445 &&
        special.defense_subtype43e && special.move_cost43f && special.prepared_strength32,
        "Full special projection requires the captured physical bytes");
    emit(*special.story_stage2b);emit(*special.flags448);emit(*special.cursor622);emit(*special.defense_effect445);
    emit(*special.defense_subtype43e);emit(*special.move_cost43f);emit(*special.prepared_strength32);
    std::cout << '\n';
}

unsigned bounded(std::istream& input,unsigned maximum) {
    unsigned value=0;require(bool(input>>value) && value<=maximum,"Expected bounded unsigned command input");return value;
}
PhaseSessionState continue_codecs(const PhaseSessionState& state,unsigned& retained,
    const MatchContentIdentity& identity,BallTrajectoryContext& observed_cache,MatchRuntimeState* decoded=nullptr) {
    std::ostringstream first(std::ios::binary);write_phase_session(first,state);
    std::istringstream input(first.str(),std::ios::binary);const auto phase=load_phase_session(input);
    std::ostringstream second(std::ios::binary);write_phase_session(second,phase);
    require(first.str()==second.str(),"Special phase codec changed serialized bytes");
    MatchRuntimeState match{};match.session=phase;match.mode=MatchTimingMode::original_backed;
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
    retained=*restored.retained_defense_action;if(decoded)*decoded=restored;return restored.session;
}
MatchRuntimeState continue_runtime_codecs(const MatchRuntimeState& source,const MatchContentIdentity& identity) {
    auto state=source;std::ostringstream phase_bytes(std::ios::binary);write_phase_session(phase_bytes,state.session);
    std::istringstream phase_input(phase_bytes.str(),std::ios::binary);state.session=load_phase_session(phase_input);
    std::ostringstream saved(std::ios::binary);write_match_save(saved,state,identity);
    std::istringstream input(saved.str(),std::ios::binary);const auto restored=load_match_save(input,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
    require(saved.str()==again.str(),"Home runtime outer codec changed serialized bytes");return restored;
}
}

int main(int argc,char** argv)try {
    using namespace captain;
    require(argc>=2,"Usage: home-area-shot-original-driver PACK [--export-dir PRIVATE_DIR] [--pass-distance FILE] [--ball-velocity FILE] < private-commands");
    std::filesystem::path export_directory;std::optional<std::string> pass_bytes,velocity_bytes;
    bool has_export=false;
    for(int i=2;i<argc;++i) {
        const std::string option=argv[i];require(i+1<argc,"Missing proof driver option value");
        if(option=="--export-dir") {require(!has_export,"Repeated export directory");has_export=true;export_directory=argv[++i];require(!export_directory.empty(),"Empty export directory");}
        else if(option=="--pass-distance") {require(!pass_bytes,"Repeated pass distance content");pass_bytes=read_bytes(argv[++i]);}
        else if(option=="--ball-velocity") {require(!velocity_bytes,"Repeated ball velocity content");velocity_bytes=read_bytes(argv[++i]);}
        else throw std::invalid_argument("Unknown proof driver option");
    }
    std::ifstream pack(argv[1],std::ios::binary);require(bool(pack),"Missing private content");
    const std::string pack_bytes{std::istreambuf_iterator<char>(pack),std::istreambuf_iterator<char>()};
    require(!pack.bad(),"Cannot read private content");
    std::istringstream content_input(pack_bytes,std::ios::binary);const auto content=load_shot_content(content_input);
    MatchContent supplied{};supplied.data=content;
    if(pass_bytes){std::istringstream aux(*pass_bytes,std::ios::binary);supplied.pass_distance=read_pass_distance_content(aux);}
    if(velocity_bytes){std::istringstream aux(*velocity_bytes,std::ios::binary);supplied.ball_velocity=read_ball_velocity_content(aux);}
    const auto identity=match_content_identity(pack_bytes,pass_bytes,velocity_bytes);
    export_directory=prepare_export_directory(export_directory);unsigned exported_rows=0;
    PhaseSessionState state{};BallTrajectoryContext observed_cache{};unsigned retained=255;bool started=false;
    std::optional<MatchRuntimeState> runtime{};
    std::vector<ControlPresentationRequest> requests{};std::optional<std::uint8_t> requested_task{};std::string command;
    while(std::cin>>command) {
        if(command=="effect") {
            const auto stamina=static_cast<std::uint16_t>(bounded(std::cin,65535));
            const auto effect=static_cast<std::uint8_t>(bounded(std::cin,255));
            const auto random=static_cast<std::uint8_t>(bounded(std::cin,255));
            const auto result=apply_home_area_shot_presentation_effect(stamina,effect,random);
            std::cout<<result.stamina<<' '<<unsigned(result.hit)<<'\n';continue;
        }
        if(command=="start" || command=="start-ai") {
            std::string hex;require(bool(std::cin>>hex),"Missing actual829D caller cut");
            const auto ram=decode(hex);state=captured(ram);retained=ram[0x43d];
            observed_cache={static_cast<std::uint16_t>(word(ram,0x634)),static_cast<std::uint16_t>(word(ram,0x636)),
                static_cast<std::uint16_t>(word(ram,0x639)),static_cast<std::uint16_t>(word(ram,0x63b)),ram[0x62c],ram[0x61b]};
            state.phase=FieldSessionPhase::keeper_area_ai_chosen;requests.clear();requested_task.reset();started=true;
            runtime.reset();
        } else {
            require(started,"Missing original home-area caller start");
            const auto random=[&]() {
                state.current.field.random_first=static_cast<std::uint8_t>(bounded(std::cin,255));
                state.current.field.random_second=static_cast<std::uint8_t>(bounded(std::cin,255));
            };
            const auto presentation=[&]() {
                HomeAreaShotPresentation observed{};
                observed.facing=static_cast<std::uint8_t>(bounded(std::cin,255));
                observed.motion=static_cast<std::uint8_t>(bounded(std::cin,255));
                observed.display_flags=static_cast<std::uint8_t>(bounded(std::cin,255));random();return observed;
            };
            const auto advanced=[&](const HomeAreaShotAdvance& next){state=next.state;requests=next.presentation;};
            if(command=="prepare") {random();advanced(prepare_home_area_shot_attack(state,content));}
            else if(command=="prefix")advanced(begin_home_area_shot_prefix(state));
            else if(command=="prefix-ack") {
                const auto observed=presentation();
                if(state.current.field.selected_defenders)retained=state.human_defense_choices->actions[state.current.field.selected_defenders-1];
                advanced(acknowledge_home_area_shot_prefix(state,observed));
            } else if(command=="contact") {
                random();retained=state.human_defense_choices->actions[state.area_defender_cursor];
                advanced(compare_home_area_shot_defender(state,content));
            } else if(command=="contact-clock") {random();advanced(advance_home_area_shot_contact_clock(state,content));}
            else if(command=="contact-clock-ack") {random();advanced(resume_home_area_shot_contact_clock(state));}
            else if(command=="result-ack" || command=="result-ack-effects") {
                auto observed=presentation();
                if(command=="result-ack-effects") {
                    const auto first=static_cast<std::uint8_t>(bounded(std::cin,255));
                    const auto second=static_cast<std::uint8_t>(bounded(std::cin,255));
                    observed.result_effect_random_first=std::array<std::uint8_t,2>{first,second};
                }
                advanced(acknowledge_home_area_shot_contact(state,observed));
            }
            else if(command=="next")advanced(advance_home_area_shot_defender(state));
            else if(command=="prefix-clock") {random();advanced(advance_home_area_shot_prefix_clock(state,content));}
            else if(command=="prefix-clock-ack") {random();advanced(resume_home_area_shot_prefix_clock(state));}
            else if(command=="dispatch") {random();advanced(dispatch_home_area_shot(state,content));}
            else if(command=="dispatch-post") {
                const auto motion=static_cast<std::uint8_t>(bounded(std::cin,255));random();
                advanced(dispatch_home_area_shot(state,content,motion));
            }
            else if(command=="attack-ack") {
                const auto observed=presentation();advanced(acknowledge_home_area_shot_attack(state,observed,content,
                    state.current.field.selected_defenders?std::optional<std::uint8_t>{}:static_cast<std::uint8_t>(retained)));
            } else if(command=="attack-clock-ack") {random();advanced(resume_home_area_shot_attack_clock(state));}
            else if(command=="approach") {
                random();require(bool(content.approach),"Missing actual shot approach content");
                state=prepare_session_shot_approach(state,*content.approach).state;requests.clear();
            } else if(command=="stunned") {
                random();const auto first=static_cast<std::uint8_t>(bounded(std::cin,255));
                const auto last=static_cast<std::uint8_t>(bounded(std::cin,255));state=resolve_session_stunned_keeper(state,{first,last});
                requests={{ControlPresentationKind::script,12}};
            } else if(command=="stunned-ack") {
                const auto observed=presentation();state.control->facing=observed.facing;state.control->motion_requested=observed.motion;
                state.experience->totals[10]=static_cast<std::uint16_t>((state.experience->totals[10]&255u)|(unsigned(*observed.display_flags)<<8));
                require(bool(state.score),"Missing actual score baseline");state=resolve_session_keeper_outcome(state,*state.score,content).state;requests.clear();
            } else if(command=="recovery") {
                random();state=recover_home_area_shot_ball(state,content).state;requests.clear();
            } else if(command=="deflection") {
                random();require(bool(content.capture_clearance),"Missing owning T deflection content");
                const auto next=prepare_home_area_shot_deflection(state,*content.capture_clearance);
                state=next.state;requests.clear();requested_task=next.requested_task;
            } else if(command=="race") {
                random();const auto next=resolve_home_area_shot_deflection_race(state,content);state=next.state;requests.clear();
                if(state.phase==FieldSessionPhase::clearance_race_timeout)requests.push_back({ControlPresentationKind::script,52});
            } else if(command=="timeout-ack") {
                const auto observed=presentation();advanced(acknowledge_home_area_shot_deflection_timeout(state,observed));
            } else if(command=="control") {
                const auto next=prepare_home_area_shot_control(state);state=next.state;requests=next.presentation;
            } else if(command=="area-route") {
                random();
                if(!runtime){MatchRuntimeState decoded{};state=continue_codecs(state,retained,identity,observed_cache,&decoded);runtime=decoded;}
                runtime->session=state;
                auto observed=supplied;observed.field_encounter_observation=FieldEncounterObservation{};
                observed.field_encounter_observation->random_values=std::array<std::uint8_t,2>{
                    state.current.field.random_first,state.current.field.random_second};
                const auto next=step_match(*runtime,{MatchInputKind::tick,runtime->last_sequence+1},observed);
                if(next.unsupported)throw std::invalid_argument("Home area route rejected: "+next.diagnostic);
                runtime=next.state;state=runtime->session;require(bool(next.state.retained_defense_action),"Home area route lost actual outer043D");
                retained=*next.state.retained_defense_action;requests.clear();
                for(const auto& event:next.events)requests.push_back(event.presentation);
            } else if(command=="ai-defense") {
                const auto id=static_cast<std::uint8_t>(bounded(std::cin,255));random();
                const auto choice=choose_home_area_shot_defense_choice(state,id,content);
                state=continue_codecs(state,retained,identity,observed_cache);
                std::cout<<unsigned(choice.action)<<' '<<unsigned(choice.raw_subtype)<<'\n';continue;
            } else if(command=="assert-script") {
                const auto script=bounded(std::cin,255);bool found=false;
                for(const auto& request:requests)if(request.kind==ControlPresentationKind::script && request.id==script)found=true;
                require(found,"Missing actual pending area script request");
            } else if(command=="assert-strength-unknown") {
                require(state.special_move_context && !state.special_move_context->prepared_strength32,"C606 retained fabricated strength32");
            } else if(command=="assert-counter") {
                require(state.keeper_area && state.keeper_area->selection_counter==bounded(std::cin,255),"Actual retained61A mismatch");
            } else if(command=="assert-task") {
                require(requested_task && *requested_task==bounded(std::cin,255),"Missing actual requested deflection task");
            } else if(command=="assert-race") {
                require(bool(state.clearance_race),"Missing represented deflection race bytes");
                require(state.clearance_race->remaining==bounded(std::cin,255),"Actual0430 race countdown mismatch");
                require(state.clearance_race->active_candidate==bounded(std::cin,255),"Actual0431 chaser mismatch");
                require(state.clearance_race->opposing_candidate==bounded(std::cin,255),"Actual0432 chaser mismatch");
            } else if(command=="assert-choices") {
                require(bool(state.human_defense_choices),"Missing actual HDC history");
                for(auto value:state.human_defense_choices->actions)require(value==bounded(std::cin,255),"Actual060B choice mismatch");
                for(auto value:state.human_defense_choices->subtypes)require(value==bounded(std::cin,255),"Actual0606 subtype mismatch");
            } else throw std::invalid_argument("Unknown home area proof command");
        }
        MatchRuntimeState decoded{};
        if(runtime) {
            runtime->session=state;runtime->retained_defense_action=static_cast<std::uint8_t>(retained);
            runtime=continue_runtime_codecs(*runtime,identity);decoded=*runtime;state=decoded.session;
            require(bool(decoded.ball_fraction),"Home runtime lost its captured low bytes");
            observed_cache.x=static_cast<std::uint16_t>((unsigned(state.current.field.ball_x)<<8)|decoded.ball_fraction->x);
            observed_cache.y=static_cast<std::uint16_t>((unsigned(state.current.field.ball_y)<<8)|decoded.ball_fraction->y);
            observed_cache.direction=state.recovery->x_jitter_control;observed_cache.flags=state.saved_ball_flight_flag;
        } else state=continue_codecs(state,retained,identity,observed_cache,&decoded);
        export_decoded(export_directory,exported_rows++,decoded,identity);
        require(!state.ball_trajectory,"Preflight home-area proof invented an active trajectory");
        project(state,observed_cache,retained);
    }
    require(std::cin.eof(),"Malformed home area proof command");return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
