#include "captain/special_move_phase.hpp"
#include "captain/field_encounter_session.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <fstream>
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
    // This projection compares the active prefix. Retained inactive physical
    // IDs stay in the session/codecs and have their separate explicit check.
    for (unsigned i=0;i<s.scheduling->selected_ids.size();++i)
        emit(i<f.selected_defenders?s.scheduling->selected_ids[i]:std::uint8_t{0});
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
    const MatchContentIdentity& identity,BallTrajectoryContext& observed_cache) {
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
    retained=*restored.retained_defense_action;return restored.session;
}
}
int main(int argc,char** argv)try {
    using namespace captain;
    require(argc==2,"Usage: special-move-execution-original-driver PACK < private-commands");
    std::ifstream pack(argv[1],std::ios::binary);require(bool(pack),"Missing private content");
    const std::string pack_bytes{std::istreambuf_iterator<char>(pack),std::istreambuf_iterator<char>()};
    require(!pack.bad(),"Cannot read private content");
    std::istringstream content_input(pack_bytes,std::ios::binary);const auto content=load_shot_content(content_input);
    const auto identity=match_content_identity(pack_bytes,{},{});
    PhaseSessionState state{};BallTrajectoryContext observed_cache{};unsigned retained=255;bool started=false;
    std::vector<ControlPresentationRequest> requests{};
    std::string command;
    while(std::cin>>command) {
        if(command=="start" || command=="start-execution" || command=="start-ai" || command=="start-contact") {
            std::string name="attack",hex;
            if(command=="start")require(bool(std::cin>>name>>hex),"Missing original caller cut");
            else require(bool(std::cin>>hex),"Missing original execution cut");
            const auto ns=name_space(name);require(ns!=SpecialMoveNamespace::keeper,"Keeper menu has a separate owning caller");
            const auto ram=decode(hex);state=captured(ram);retained=ram[0x43d];
            observed_cache={static_cast<std::uint16_t>(word(ram,0x634)),static_cast<std::uint16_t>(word(ram,0x636)),
                static_cast<std::uint16_t>(word(ram,0x639)),static_cast<std::uint16_t>(word(ram,0x63b)),ram[0x62c],ram[0x61b]};
            state.phase=ns==SpecialMoveNamespace::field_attack?FieldSessionPhase::attack_choice_pending:FieldSessionPhase::field_contact_pending;
            if(command=="start-execution" || command=="start-ai")state.phase=FieldSessionPhase::field_defense_menu;
            if(command=="start-contact")state.phase=FieldSessionPhase::field_contact_ready;
            requests.clear();started=true;
        } else {
            require(started,"Missing original caller start");
            const auto random=[&]() {
                state.current.field.random_first=static_cast<std::uint8_t>(bounded(std::cin,255));
                state.current.field.random_second=static_cast<std::uint8_t>(bounded(std::cin,255));
            };
            const auto presentation=[&]() {
                FieldEncounterPresentation observed{};
                observed.facing=static_cast<std::uint8_t>(bounded(std::cin,255));
                observed.motion=static_cast<std::uint8_t>(bounded(std::cin,255));
                observed.display_flags=static_cast<std::uint8_t>(bounded(std::cin,255));
                random();return observed;
            };
            const auto advanced=[&](const FieldEncounterAdvance& next) {state=next.state;requests=next.presentation;};
            if(command=="prepare") {random();advanced(prepare_field_encounter_attack(state,content));}
            else if(command=="prefix") {random();advanced(initialize_field_encounter_prefix(state));}
            else if(command=="contact") {
                const auto cursor=state.area_defender_cursor,flag=state.control->last_carrier_cell;
                const bool attack_script=state.action->action!=2 && !(flag&128u) && flag==cursor;
                if(!attack_script && state.human_defense_choices && cursor<state.current.field.selected_defenders)
                    retained=state.human_defense_choices->actions[cursor];
                advanced(prepare_field_encounter_contact(state,content));
            } else if(command=="attack-ack") {const auto observed=presentation();advanced(acknowledge_field_encounter_attack(state,observed));}
            else if(command=="compare") {random();advanced(compare_field_encounter_contact(state,content));}
            else if(command=="postcheck")advanced(postcheck_field_encounter_contact(state));
            else if(command=="result" || command=="result-effect") {
                auto observed=presentation();
                if(command=="result-effect")observed.effect_random_first=static_cast<std::uint8_t>(bounded(std::cin,255));
                advanced(acknowledge_field_encounter_result(state,observed,content));
            } else if(command=="prefix-clock") {random();advanced(advance_field_encounter_prefix_clock(state,content));}
            else if(command=="contact-clock-ack") {
                const auto observed=presentation();state=apply_field_encounter_presentation(state,observed);
                advanced(resume_field_encounter_contact_after_clock(state,content));
            } else if(command=="prefix-clock-ack") {
                const auto observed=presentation();state=apply_field_encounter_presentation(state,observed);
                advanced(resume_field_encounter_prefix_after_clock(state,content));
            } else if(command=="dispatch") {random();advanced(dispatch_field_encounter(state,content));}
            else if(command=="ai-attack") {random();advanced(choose_field_encounter_attack(state,content));}
            else if(command=="ai-defense") {
                const auto id=static_cast<std::uint8_t>(bounded(std::cin,255));
                const auto choice=choose_field_encounter_defense_choice(state,id,content);
                state=continue_codecs(state,retained,identity,observed_cache);
                std::cout<<unsigned(choice.action)<<' '<<unsigned(choice.raw_subtype)<<'\n';continue;
            } else if(command=="assert-strength-unknown") {
                require(state.special_move_context && !state.special_move_context->prepared_strength32,
                    "Movement handoff retained or fabricated prepared32 knownness");
            } else if(command=="assert-retained-scratch") {
                require(bool(state.special_move_context),"Missing retained special aliases");
                const auto& scratch=*state.special_move_context;
                require(scratch.move_cost43f && *scratch.move_cost43f==bounded(std::cin,65535),"Actual retained43F mismatch");
                require(scratch.defense_subtype43e && *scratch.defense_subtype43e==bounded(std::cin,255),"Actual retained43E mismatch");
                require(scratch.defense_effect445 && *scratch.defense_effect445==bounded(std::cin,255),"Actual retained445 mismatch");
            } else if(command=="assert-script") {
                const auto script=bounded(std::cin,255);bool found=false;
                for(const auto& request:requests)if(request.kind==ControlPresentationKind::script && request.id==script)found=true;
                require(found,"Missing actual pending script request");
            } else if(command=="assert-retained-prefix") {
                const auto count=bounded(std::cin,5);
                require(bool(state.scheduling),"Missing retained physical prefix");
                for(unsigned i=0;i<count;++i)require(state.scheduling->selected_ids[i]==bounded(std::cin,255),
                    "Retained inactive physical601 prefix mismatch");
            } else if(command=="assert-target") {
                require(bool(state.area_ai_target),"Missing actual AI recipient target");
                require(state.area_ai_target->recipient==bounded(std::cin,255) && state.area_ai_target->cell==bounded(std::cin,255),
                    "Actual AI recipient/destination mismatch");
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
        state=continue_codecs(state,retained,identity,observed_cache);
        require(!state.ball_trajectory,"Non-flight execution proof invented an active flight context");
        project(state,observed_cache,retained);
    }
    require(std::cin.eof(),"Malformed special phase proof input");return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
