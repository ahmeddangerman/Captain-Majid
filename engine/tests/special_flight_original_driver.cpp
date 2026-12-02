#include "captain/special_flight_session.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/recovery_session.hpp"
#include "captain/control_session.hpp"
#include "captain/defender_selection.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using namespace captain;
using Ram=std::array<std::uint8_t,2048>;
void require(bool condition,const char* message){if(!condition)throw std::invalid_argument(message);}
unsigned word(const Ram& r,unsigned a){return unsigned(r[a])|(unsigned(r[a+1])<<8);}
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
}

int main(int argc,char** argv)try {
    using namespace captain;
    require(argc==2,"Usage: special-flight-original-driver PACK < private-commands");
    std::ifstream pack(argv[1],std::ios::binary);require(bool(pack),"Missing private shot content");
    const std::string bytes{std::istreambuf_iterator<char>(pack),std::istreambuf_iterator<char>()};
    require(!pack.bad(),"Cannot read private shot content");
    std::istringstream input(bytes,std::ios::binary);const auto content=load_shot_content(input);
    const auto identity=match_content_identity(bytes,{},{});
    PhaseSessionState state{};BallTrajectoryContext cache{};unsigned retained=255;bool started=false;
    std::optional<GeneralPassContactRoute> last_route{};std::string command;
    while(std::cin>>command) {
        if(command=="start-flight") {
            std::string hex;require(bool(std::cin>>hex),"Missing actual8835 caller RAM");
            const auto ram=decode(hex);state=captured(ram);retained=ram[0x43d];
            require(ram[0x61a]==255 && !ram[0x61b] && !ram[0x43b] && !ram[0x621],
                "Declared generic shot contact requires actual action0/flag0/counter255/route0");
            // This initializer declares the non-loose approach caller role.
            // It does not infer the saved approach carry from coordinates.
            state.phase=FieldSessionPhase::ball_arrival_callback;
            state.shot_flight=ShotFlightContext{ram[0x62b],ram[0x638],ram[0x61a],false};
            cache={static_cast<std::uint16_t>(word(ram,0x634)),static_cast<std::uint16_t>(word(ram,0x636)),
                static_cast<std::uint16_t>(word(ram,0x639)),static_cast<std::uint16_t>(word(ram,0x63b)),ram[0x62c],ram[0x61b]};
            state.ball_trajectory=cache;started=true;last_route.reset();
        } else {
            require(started,"Missing declared actual8835 shot caller");
            const auto random=[&](){state.current.field.random_first=static_cast<std::uint8_t>(bounded(std::cin,255));
                state.current.field.random_second=static_cast<std::uint8_t>(bounded(std::cin,255));};
            const auto map_route=[&](GeneralPassContactAdvance out) {
                state=std::move(out.state);last_route=out.route;
                switch(out.route) {
                case GeneralPassContactRoute::next_defender:state.phase=FieldSessionPhase::flight_contact_pending;break;
                case GeneralPassContactRoute::loop_complete:
                    state.phase=FieldSessionPhase::ball_arrival_callback;state.area_contact.reset();break;
                case GeneralPassContactRoute::blocked_ball:state.phase=FieldSessionPhase::ball_recovery;break;
                case GeneralPassContactRoute::intercepted:state.phase=FieldSessionPhase::player_control;break;
                case GeneralPassContactRoute::added_time:state.phase=FieldSessionPhase::flight_contact_added_time;break;
                case GeneralPassContactRoute::period_end:state.phase=FieldSessionPhase::period_end;break;
                }
            };
            if(command=="flight-enter")state=begin_special_flight_contacts(state);
            else if(command=="flight-compare") {random();state=compare_special_flight_contact(state,content);retained=0;}
            else if(command=="flight-result-effect") {
                FieldEncounterPresentation observed{};observed.effect_random_first=static_cast<std::uint8_t>(bounded(std::cin,255));
                observed.facing=static_cast<std::uint8_t>(bounded(std::cin,255));observed.motion=static_cast<std::uint8_t>(bounded(std::cin,255));
                observed.display_flags=static_cast<std::uint8_t>(bounded(std::cin,255));random();
                map_route(finish_special_flight_contact(state,observed,content));
            } else if(command=="flight-clock-resume" || command=="flight-clock-resume-post") {
                if(command=="flight-clock-resume-post") {
                    state.control->facing=static_cast<std::uint8_t>(bounded(std::cin,255));
                    state.control->motion_requested=static_cast<std::uint8_t>(bounded(std::cin,255));
                    const auto display=bounded(std::cin,255);
                    state.experience->totals[10]=static_cast<std::uint16_t>((state.experience->totals[10]&255u)|(display<<8u));
                }
                random();map_route(resume_special_flight_contact_after_clock(state,content));
            } else if(command=="flight-recovery-post") {
                const auto motion=static_cast<std::uint8_t>(bounded(std::cin,255));random();
                require(state.phase==FieldSessionPhase::ball_recovery && is_special_flight_terminal_state(state),
                    "Flight recovery requires its actual blocked numeric contact");
                const auto recovered=recover_general_blocked_pass(state,*state.ball_trajectory,content);
                state=recovered.state;state.ball_trajectory=recovered.trajectory;
                state.phase=recovered.restart?FieldSessionPhase::boundary_restart:FieldSessionPhase::restart_area_entry;
                if(!recovered.restart) {
                    // Actual8BE5/C606 changes scratch32 to an unmodeled pointer.
                    state.special_move_context->prepared_strength32.reset();state.control->motion_requested=motion;
                }
            } else if(command=="flight-area") {
                random();require(state.phase==FieldSessionPhase::restart_area_entry && is_special_flight_terminal_state(state),
                    "Flight area gate requires its actual recovered556 parent");
                if(in_field_goal_area(state.current.field.ball_x,state.current.field.ball_y))
                    state=prepare_session_keeper_area(state);
                else state.phase=FieldSessionPhase::restart_possession_pending;
            } else if(command=="flight-possession-ack") {
                require(state.phase==FieldSessionPhase::restart_possession_pending && is_special_flight_terminal_state(state),
                    "Flight possession acknowledgement requires actual44 pending");
                state.control->facing=static_cast<std::uint8_t>(bounded(std::cin,255));
                state.control->motion_requested=static_cast<std::uint8_t>(bounded(std::cin,255));
                const auto display=bounded(std::cin,255);random();
                state.experience->totals[10]=static_cast<std::uint16_t>((state.experience->totals[10]&255u)|(display<<8u));
                state.phase=FieldSessionPhase::restart_control_entry;
            } else if(command=="flight-control") {
                state=prepare_session_control(state).state;
            }
            else if(command=="assert-choices") {
                require(bool(state.human_defense_choices),"Shot flight lost actual HDC history");
                for(auto value:state.human_defense_choices->actions)require(value==bounded(std::cin,255),"Actual060B shot history mismatch");
                for(auto value:state.human_defense_choices->subtypes)require(value==bounded(std::cin,255),"Actual0606 shot history mismatch");
            } else if(command=="assert-flight") {
                require(bool(state.shot_flight),"Shot flight lost its actual flight bytes");
                require(state.shot_flight->counter==bounded(std::cin,255),"Actual61A mismatch");
                require(state.shot_flight->distance==bounded(std::cin,255),"Actual62B mismatch");
                require(state.shot_flight->destination==bounded(std::cin,255),"Actual638 mismatch");
            } else if(command=="assert-route")require(last_route && static_cast<unsigned>(*last_route)==bounded(std::cin,255),"Wrong numeric flight route");
            else throw std::invalid_argument("Unknown special flight proof command");
        }
        state=continue_codecs(state,retained,identity,cache);project(state,cache,retained);
    }
    require(std::cin.eof(),"Malformed special flight proof command");return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
