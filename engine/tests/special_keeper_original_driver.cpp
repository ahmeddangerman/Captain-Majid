#include "captain/special_move_phase.hpp"
#include "captain/home_area_shot_session.hpp"
#include "captain/keeper_session.hpp"
#include "captain/keeper_outcome_session.hpp"
#include "captain/match_save.hpp"
#include "captain/match_client.hpp"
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
    // SchedulingContext represents the active prefix. Physical unused601
    // tail bytes are outside this projection; zero means no modeled slot.
    for (unsigned i = 0; i != 5; ++i) s.scheduling->selected_ids[i] = i<f.selected_defenders?r[0x601+i]:std::uint8_t{0};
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
    // Retired scratch32 switches the endpoint from237 to230 columns. The
    // three score bytes are retained in both projections.
    if(!s.special_move_context || !s.special_move_context->prepared_strength32) {
        emit(s.score->left_goals);emit(s.score->right_goals);emit(s.score->kickoff);std::cout << '\n';return;
    }
    const auto& special=*s.special_move_context;
    require(special.story_stage2b && special.flags448 && special.cursor622 && special.defense_effect445 &&
        special.defense_subtype43e && special.move_cost43f && special.prepared_strength32,
        "Full special projection requires the captured physical bytes");
    emit(*special.story_stage2b);emit(*special.flags448);emit(*special.cursor622);emit(*special.defense_effect445);
    emit(*special.defense_subtype43e);emit(*special.move_cost43f);emit(*special.prepared_strength32);
    emit(s.score->left_goals);emit(s.score->right_goals);emit(s.score->kickoff);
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
    // This declared lower fixture has an actual incoming shot trajectory.
    match.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(observed_cache.x),
        static_cast<std::uint8_t>(observed_cache.y)};
    std::ostringstream saved(std::ios::binary);write_match_save(saved,match,identity);
    std::istringstream saved_input(saved.str(),std::ios::binary);const auto restored=load_match_save(saved_input,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
    require(saved.str()==again.str(),"Special match codec changed serialized bytes");
    require(bool(restored.retained_defense_action),"Special match lost the observed043D byte");
    require(restored.ball_fraction && restored.ball_fraction->x==static_cast<std::uint8_t>(observed_cache.x) &&
        restored.ball_fraction->y==static_cast<std::uint8_t>(observed_cache.y),"Special match lost the observed ball low bytes");
    require(bool(restored.session.ball_trajectory),"Keeper fixture lost its represented incoming trajectory cache");
    observed_cache=*restored.session.ball_trajectory;
    retained=*restored.retained_defense_action;if(decoded)*decoded=restored;return restored.session;
}
MatchRuntimeState continue_runtime_codecs(const MatchRuntimeState& source,const MatchContentIdentity& identity) {
    auto state=source;std::ostringstream phase_bytes(std::ios::binary);write_phase_session(phase_bytes,state.session);
    std::istringstream phase_input(phase_bytes.str(),std::ios::binary);state.session=load_phase_session(phase_input);
    std::ostringstream phase_again(std::ios::binary);write_phase_session(phase_again,state.session);
    require(phase_bytes.str()==phase_again.str(),"Keeper runtime phase codec changed bytes");
    std::ostringstream saved(std::ios::binary);write_match_save(saved,state,identity);
    std::istringstream input(saved.str(),std::ios::binary);auto restored=load_match_save(input,identity);
    std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
    require(saved.str()==again.str(),"Keeper runtime outer codec changed bytes");return restored;
}
}


int main(int argc,char** argv)try {
    using namespace captain;
    require(argc>=2,"Usage: special-keeper-original-driver PACK [--export-dir PRIVATE_DIR] [--pass-distance FILE] [--ball-velocity FILE] < private-commands");
    std::filesystem::path export_directory;std::optional<std::string> pass_bytes,velocity_bytes;
    bool has_export=false;
    for(int i=2;i<argc;++i) {
        const std::string option=argv[i];require(i+1<argc,"Missing proof driver option value");
        if(option=="--export-dir") {require(!has_export,"Repeated export directory");has_export=true;export_directory=argv[++i];require(!export_directory.empty(),"Empty export directory");}
        else if(option=="--pass-distance") {require(!pass_bytes,"Repeated pass distance content");pass_bytes=read_bytes(argv[++i]);}
        else if(option=="--ball-velocity") {require(!velocity_bytes,"Repeated ball velocity content");velocity_bytes=read_bytes(argv[++i]);}
        else throw std::invalid_argument("Unknown proof driver option");
    }
    std::ifstream pack(argv[1],std::ios::binary);require(bool(pack),"Missing private keeper content");
    const std::string bytes{std::istreambuf_iterator<char>(pack),std::istreambuf_iterator<char>()};
    std::istringstream input(bytes,std::ios::binary);const auto content=load_shot_content(input);
    MatchContent supplied_content{};supplied_content.data=content;
    if(pass_bytes){std::istringstream aux(*pass_bytes,std::ios::binary);supplied_content.pass_distance=read_pass_distance_content(aux);}
    if(velocity_bytes){std::istringstream aux(*velocity_bytes,std::ios::binary);supplied_content.ball_velocity=read_ball_velocity_content(aux);}
    const auto identity=match_content_identity(bytes,pass_bytes,velocity_bytes);
    export_directory=prepare_export_directory(export_directory);unsigned exported_rows=0;
    PhaseSessionState state{};BallTrajectoryContext cache{};unsigned retained=255;bool started=false;
    std::optional<MatchRuntimeState> runtime{};
    std::string command;
    while(std::cin>>command) {
        if(command=="start-keeper" || command=="start-home-keeper" || command=="start-keeper-menu") {
            std::string hex;require(bool(std::cin>>hex),"Missing actual852F RAM cut");
            const auto ram=decode(hex);state=captured(ram);retained=ram[0x43d];
            require(ram[0x61a]==255,"Declared lower852F flight fixture requires its actual counter255");
            state.phase=FieldSessionPhase::keeper_presentation_pending;
            state.shot_flight=ShotFlightContext{ram[0x62b],ram[0x638],ram[0x61a],false};
            cache={static_cast<std::uint16_t>(word(ram,0x634)),static_cast<std::uint16_t>(word(ram,0x636)),
                static_cast<std::uint16_t>(word(ram,0x639)),static_cast<std::uint16_t>(word(ram,0x63b)),ram[0x62c],ram[0x61b]};
            state.ball_trajectory=cache;
            if(command=="start-home-keeper")state.keeper_area=KeeperAreaContext{ram[0x61a]};
            runtime.reset();
            if(command=="start-keeper-menu") {
                require(state.current.field.side==11 && state.action->menu_route==4,
                    "Declared D2B4 keeper menu needs the actual human route4 context");
                runtime=MatchRuntimeState{};runtime->session=state;runtime->mode=MatchTimingMode::original_backed;
                runtime->random_values_known=true;runtime->retained_defense_action=static_cast<std::uint8_t>(retained);
                runtime->ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(cache.x),static_cast<std::uint8_t>(cache.y)};
            }
            started=true;
        } else {
            require(started,"Missing declared keeper entry fixture");
            if(command=="keeper-runtime-poll") {
                require(bool(runtime),"Keeper runtime poll needs a genuine D2B4 menu initializer");
                const auto held=static_cast<std::uint8_t>(bounded(std::cin,255));
                const auto pressed=static_cast<std::uint8_t>(bounded(std::cin,255));
                const auto first=static_cast<std::uint8_t>(bounded(std::cin,255));
                const auto second=static_cast<std::uint8_t>(bounded(std::cin,255));
                auto supplied=supplied_content;supplied.field_encounter_observation=FieldEncounterObservation{};
                supplied.field_encounter_observation->random_values=std::array<std::uint8_t,2>{first,second};
                const auto event=client_input(*runtime,held,pressed);
                const auto next=step_match(*runtime,event,supplied);
                if(next.unsupported)throw std::invalid_argument("Keeper runtime poll rejected: "+next.diagnostic);
                runtime=next.state;state=runtime->session;
                require(bool(runtime->retained_defense_action),"Keeper runtime lost actual outer043D knownness");
                retained=*runtime->retained_defense_action;
            } else if(command=="keeper-compare") {
                const auto action=static_cast<std::uint8_t>(bounded(std::cin,255));
                const auto subtype=static_cast<std::uint8_t>(bounded(std::cin,255));
                const auto team=static_cast<std::uint8_t>(bounded(std::cin,255));
                retained=action;state=resolve_prepared_session_keeper(state,action,subtype,team,content);
            } else if(command=="keeper-result" || command=="keeper-result-post" || command=="keeper-result-effect-post") {
                std::optional<std::uint8_t> effect_sample{};
                if(command=="keeper-result-effect-post")effect_sample=static_cast<std::uint8_t>(bounded(std::cin,255));
                state.control->facing=static_cast<std::uint8_t>(bounded(std::cin,255));
                state.control->motion_requested=static_cast<std::uint8_t>(bounded(std::cin,255));
                if(command!="keeper-result") {
                    const auto display=bounded(std::cin,255);
                    state.experience->totals[10]=static_cast<std::uint16_t>((state.experience->totals[10]&255u)|(display<<8));
                }
                state.action->move_flags=static_cast<std::uint8_t>(bounded(std::cin,255));
                state.current.field.random_first=static_cast<std::uint8_t>(bounded(std::cin,255));
                state.current.field.random_second=static_cast<std::uint8_t>(bounded(std::cin,255));
                require(bool(state.score),"Keeper result lacks its actual current score baseline");
                state=command=="keeper-result-effect-post"?
                    acknowledge_session_keeper_outcome(state,*state.score,content,effect_sample).state:
                    resolve_session_keeper_outcome(state,*state.score,content).state;
            } else if(command=="assert-choices") {
                require(bool(state.human_defense_choices),"Keeper stage discarded captured HDC history");
                for(auto value:state.human_defense_choices->actions)require(value==bounded(std::cin,255),"Actual keeper060B history mismatch");
                for(auto value:state.human_defense_choices->subtypes)require(value==bounded(std::cin,255),"Actual keeper0606 history mismatch");
            } else if(command=="assert-strength-unknown") {
                require(state.special_move_context && !state.special_move_context->prepared_strength32,"Unrepresented keeper scratch32 remained a fabricated prepared value");
            } else throw std::invalid_argument("Unknown special keeper proof command");
        }
        MatchRuntimeState decoded{};
        if(runtime) {
            runtime->session=state;runtime->retained_defense_action=static_cast<std::uint8_t>(retained);
            runtime=continue_runtime_codecs(*runtime,identity);state=runtime->session;
            require(bool(state.ball_trajectory),"Keeper runtime lost its actual incoming trajectory cache");cache=*state.ball_trajectory;
            retained=*runtime->retained_defense_action;
            decoded=*runtime;
        } else state=continue_codecs(state,retained,identity,cache,&decoded);
        export_decoded(export_directory,exported_rows++,decoded,identity);
        project(state,cache,retained);
    }
    require(std::cin.eof(),"Malformed keeper proof command");return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
