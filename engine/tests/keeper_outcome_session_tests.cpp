#include "captain/keeper_outcome_session.hpp"
#include "captain/keeper_session.hpp"
#include "captain/match_save.hpp"
#include "opponent_area_shot_session_tests.hpp"

#include <memory>
#include <string_view>
#include <utility>

namespace {
using namespace captain;
using opponent_area_shot_tests::bytes;
using opponent_area_shot_tests::rejects_unchanged;
using opponent_area_shot_tests::require;
using opponent_area_shot_tests::roundtrip;

PhaseSessionState decision(std::uint8_t side, std::uint8_t result, std::uint8_t action, bool stunned = false) {
    PhaseSessionState state{};
    state.phase = stunned ? FieldSessionPhase::stunned_keeper_decided : FieldSessionPhase::keeper_decided;
    state.experience = ExperienceState{};
    state.recovery = RecoveryContext{};
    state.control = ControlContext{};
    state.scheduling = SchedulingContext{};
    state.action = ActionContext{};
    state.score = MatchScoreContext{255, 255, 2};
    state.keeper_decision = KeeperDecisionContext{0, result, action, 0, 0};
    auto& field = state.current.field;
    field.side = side;
    field.ball_owner = static_cast<std::uint8_t>(side + 3);
    field.ball_x = side == 0 ? 204 : 52;
    field.ball_y = 124;
    field.ball_cell = side == 0 ? 233 : 5;
    field.random_first = 2;
    field.random_second = 143;
    field.selected_defenders = stunned ? 0 : 1;
    const auto keeper = static_cast<std::uint8_t>(side ^ 11u);
    state.scheduling->selected_ids[0] = stunned ? 0 : keeper;
    state.recovery->opposing_player = keeper;
    state.recovery->x_jitter_control = 64;
    state.control->controlled_player = 1;
    state.shot_flight = ShotFlightContext{18, field.ball_cell, 255, false};
    state.ball_trajectory = BallTrajectoryContext{
        static_cast<std::uint16_t>(field.ball_x * 256u + 91u), 31923, 291, 657, 64, 0};
    state.current.clock.remaining = 131;
    field.keepers[0] = {250, 4, 49, static_cast<std::uint8_t>(stunned && side == 11 ? 3 : 0)};
    field.keepers[1] = {250, 204, 49, static_cast<std::uint8_t>(stunned && side == 0 ? 3 : 0)};
    for (auto& player : field.roster) player = {1, 0, 379};
    for (auto& player : field.motion) { player.x = 40011; player.y = 31771; }
    return state;
}

ShotContent outcome_content() {
    ShotContent content{};
    content.experience = ExperienceContent{};
    content.experience->reward_factors.fill(64);
    content.experience->stage_bases.fill(100);
    content.punch_intervals.fill(8);
    content.movement = FieldPhaseContent{};
    content.movement->profiles.speeds.resize(1);
    content.movement->geometry.direction_thresholds.fill(65535);
    return content;
}
void lifecycle_keeper_outcome_retains_full_inactive_defender_history() {
    const auto content=std::make_unique<ShotContent>(outcome_content());
    auto input=std::make_unique<PhaseSessionState>();
    auto match=std::make_unique<MatchRuntimeState>();
    auto loaded=std::make_unique<MatchRuntimeState>();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
    for(const auto code:{std::uint8_t{2},std::uint8_t{3}})
    for(const auto defense:{std::uint8_t{0},std::uint8_t{1}}) {
        *input=decision(side,code,defense);
        input->lifecycle=ClassicMatchLifecycleContext{};
        input->lifecycle->period27=std::uint8_t{0};input->lifecycle->opening44f=std::uint8_t{0};
        input->lifecycle->opponent2b=std::uint8_t{3};
        input->action->menu_route=side?4:0;input->recovery->attack_subtype=128;
        input->scheduling->selected_ids={static_cast<std::uint8_t>(side^11u),1,2,77,88};
        input->human_defense_choices=HumanDefenseChoices{};
        input->human_defense_choices->actions={1,6,255,19,5};
        input->human_defense_choices->subtypes={0,0,255,128,154};
        validate_phase_session(*input);roundtrip(*input);
        const auto before=bytes(*input);
        const auto result=std::make_unique<KeeperSaveResult>(resolve_session_keeper_outcome(*input,*input->score,*content));
        const auto& output=result->state;
        require(output.scheduling->selected_ids==input->scheduling->selected_ids,
            "LIFE keeper outcome erased unread physical601 history while clearing600");
        require(output.special_move_context && output.special_move_context->retained_area_counter61a==input->shot_flight->counter,
            "LIFE keeper outcome lost physical61A when retiring the shot-flight owner");
        require(output.human_defense_choices &&
            output.human_defense_choices->actions==input->human_defense_choices->actions &&
            output.human_defense_choices->subtypes==input->human_defense_choices->subtypes && bytes(*input)==before,
            "LIFE keeper outcome discarded inactive physical HDC, including its independent fifth action/subtype");
        roundtrip(output);
        *match=MatchRuntimeState{};match->session=output;match->mode=MatchTimingMode::original_backed;
        match->random_values_known=true;match->retained_defense_action=defense;
        match->ball_fraction=MatchBallFraction{91,179};const MatchContentIdentity identity{{90}};
        std::ostringstream saved(std::ios::binary);write_match_save(saved,*match,identity);
        std::istringstream encoded(saved.str(),std::ios::binary);*loaded=load_match_save(encoded,identity);
        std::ostringstream again(std::ios::binary);write_match_save(again,*loaded,identity);
        require(again.str()==saved.str() && loaded->session.human_defense_choices &&
            loaded->session.human_defense_choices->actions==input->human_defense_choices->actions &&
            loaded->session.human_defense_choices->subtypes==input->human_defense_choices->subtypes,
            "Keeper outcome codecs lost known inactive HDC history");
        if(output.phase==FieldSessionPhase::keeper_punch_recovery) {
            const auto recovered=std::make_unique<PhaseSessionState>(advance_session_keeper_recovery(output,*content,0).recovery.state);
            require(recovered->human_defense_choices &&
                recovered->human_defense_choices->actions==input->human_defense_choices->actions &&
                recovered->human_defense_choices->subtypes==input->human_defense_choices->subtypes,
                "Keeper punch recovery discarded inactive physical HDC before the next area owner");
            roundtrip(*recovered);
        }
        rejects_unchanged(output,[&]{(void)resolve_session_keeper_outcome(output,*output.score,*content);});
    }
}
void lifecycle_home_area_shot_flight_retires_61a_without_duplicate_error() {
    const auto content=std::make_unique<ShotContent>(outcome_content());
    auto input=std::make_unique<PhaseSessionState>();
    auto scratch=std::make_unique<PhaseSessionState>();
    for(const std::uint8_t code:{std::uint8_t{1},std::uint8_t{2},std::uint8_t{3}}) {
        *input=decision(0,code,0);
        input->lifecycle=ClassicMatchLifecycleContext{};
        input->lifecycle->period27=std::uint8_t{0};input->lifecycle->opening44f=std::uint8_t{0};
        input->lifecycle->opponent2b=std::uint8_t{4};
        input->action->menu_route=0;
        input->recovery->attack_subtype=code==1?std::uint8_t{3}:std::uint8_t{0};
        input->recovery->ball_variant=1;
        input->current.field.ball_owner=7;input->current.field.ball_x=204;input->current.field.ball_y=132;
        input->current.field.ball_cell=234;input->current.clock.remaining=82;
        input->ball_trajectory->y=static_cast<std::uint16_t>((132u<<8)|179u);
        input->current.field.selected_defenders=1;
        input->scheduling->selected_ids={11,12,77,88,99};
        input->keeper_area=KeeperAreaContext{255};
        input->shot_flight=ShotFlightContext{10,234,37,false};
        input->human_defense_choices=HumanDefenseChoices{};
        input->human_defense_choices->actions={2,255,255,255,6};
        input->human_defense_choices->subtypes={0,0,7,8,9};
        input->special_move_context=SpecialMoveSessionContext{};
        input->special_move_context->flags448=std::uint8_t{0};
        input->special_move_context->move_cost43f=std::uint16_t{20};
        validate_phase_session(*input);roundtrip(*input);
        *scratch=*input;scratch->lifecycle.reset();scratch->scheduling->selected_ids={11,0,0,0,0};
        *scratch=resolve_session_keeper_outcome(*scratch,*scratch->score,*content).state;
        require(!scratch->keeper_area && !scratch->shot_flight && !scratch->human_defense_choices &&
            (!scratch->special_move_context || !scratch->special_move_context->retained_area_counter61a),
            "Non-lifecycle shot retirement retained lifecycle 61A or HDC history");
        const auto before=bytes(*input);
        const auto result=std::make_unique<KeeperSaveResult>(resolve_session_keeper_outcome(*input,*input->score,*content));
        const auto& out=result->state;
        require(!out.keeper_area && !out.shot_flight && out.special_move_context &&
            out.special_move_context->retained_area_counter61a==37 &&
            out.human_defense_choices &&
            out.human_defense_choices->actions==input->human_defense_choices->actions &&
            out.human_defense_choices->subtypes==input->human_defense_choices->subtypes &&
            out.scheduling->selected_ids==input->scheduling->selected_ids &&
            bytes(*input)==before,
            "Home-area shot retirement failed to transfer shot_flight->counter as sole 61A owner");
        roundtrip(out);
        if(out.phase==FieldSessionPhase::ball_recovery || out.phase==FieldSessionPhase::keeper_punch_recovery) {
            *scratch=advance_session_keeper_recovery(out,*content,0).recovery.state;
            require(scratch->special_move_context && scratch->special_move_context->retained_area_counter61a==37,
                "Home-area recovery lost retired physical 61A byte");
            roundtrip(*scratch);
        }
    }
    *input=decision(0,0,0);
    input->lifecycle=ClassicMatchLifecycleContext{};
    input->lifecycle->period27=std::uint8_t{0};input->lifecycle->opponent2b=std::uint8_t{4};
    input->action->menu_route=0;input->recovery->attack_subtype=0;
    input->keeper_area=KeeperAreaContext{255};
    input->shot_flight=ShotFlightContext{10,233,42,false};
    input->human_defense_choices=HumanDefenseChoices{};
    input->special_move_context=SpecialMoveSessionContext{};
    input->special_move_context->flags448=std::uint8_t{0};
    *scratch=*input;scratch->special_move_context->retained_area_counter61a=std::uint8_t{5};
    bool dup_rejected=false;
    try{(void)resolve_session_keeper_outcome(*scratch,*scratch->score,*content);}
    catch(const std::invalid_argument&){dup_rejected=true;}
    require(dup_rejected,"Duplicate 61A owner alongside shot_flight was accepted");
    auto with_special=std::make_unique<ShotContent>(*content);with_special->special_moves=std::make_shared<SpecialMoveContent>();
    *scratch=resolve_session_keeper_outcome(*input,*input->score,*with_special).state;
    require(scratch->phase==FieldSessionPhase::goal_celebration_pending && !scratch->keeper_area &&
        scratch->boundary_restart && scratch->boundary_restart->caller==BoundaryRestartCaller::scored_goal,
        "Lifecycle home-area goal failed to clear keeper_area into scored_goal restart");
    roundtrip(*scratch);
}
PhaseSessionState initial_area_pass_catch() {
    PhaseSessionState s{};s.phase=FieldSessionPhase::keeper_possession;
    s.action=ActionContext{};s.action->action=1;s.action->menu_route=1;s.action->power=12;
    s.recovery=RecoveryContext{};s.recovery->opposing_player=11;s.recovery->ball_variant=2;
    s.control=ControlContext{};s.control->controlled_player=1;s.scheduling=SchedulingContext{};
    s.scheduling->selected_ids={11,12,77,88,99};s.experience=ExperienceState{};s.score=MatchScoreContext{2,1,199};
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.keeper_area=KeeperAreaContext{255};s.area_ai_target=PhaseSessionState::AreaAiTarget{255,207,0};
    s.area_contact=AreaContactContext{0,3,0,0,57,70,36,9,0,3,false};s.area_sequence_result=3;
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={3,5,255,255,6};
    s.human_defense_choices->subtypes={0,0,7,8,9};s.special_move_context=SpecialMoveSessionContext{};
    s.special_move_context->story_stage2b=std::uint8_t{3};s.special_move_context->move_cost43f=std::uint16_t{70};
    s.special_move_context->defense_subtype43e=std::uint8_t{0};s.special_move_context->defense_effect445=std::uint8_t{0};
    auto& f=s.current.field;f.side=11;f.ball_owner=11;f.ball_x=196;f.ball_y=124;
    f.ball_cell=field_cell_at(196,124);f.selected_defenders=1;f.random_first=5;f.random_second=143;
    f.keepers[1].penalty_duration=196;for(auto& p:f.roster)p={2,0,100};
    s.current.clock.remaining=149;validate_phase_session(s);return s;
}
void initial_pass_catch_enters_once_only_outlet_with_explicit_current_keeper_y() {
    const auto s=std::make_unique<PhaseSessionState>(initial_area_pass_catch());const auto before=bytes(*s);
    rejects_unchanged(*s,[&]{(void)prepare_session_keeper_outlet(*s);});
    const auto result=prepare_session_keeper_outlet(*s,std::uint8_t{117});const auto& out=result.state;
    require(result.recipient==21 && out.phase==FieldSessionPhase::keeper_outlet_pending && out.boundary_restart &&
        out.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet && out.boundary_restart->recipient5fc==21 &&
        out.current.field.side==11 && out.current.field.ball_owner==11 && out.current.field.ball_x==196 &&
        out.current.field.ball_y==117 && out.current.field.ball_cell==field_cell_at(196,117) &&
        out.action->action==1 && !out.action->auxiliary && !out.recovery->attack_subtype && out.recovery->ball_variant==2 &&
        out.area_contact->result==3 && out.area_sequence_result==3 && out.keeper_area->selection_counter==255 &&
        out.human_defense_choices->actions==s->human_defense_choices->actions &&
        out.human_defense_choices->subtypes==s->human_defense_choices->subtypes &&
        out.scheduling->selected_ids==s->scheduling->selected_ids && out.current.clock.remaining==149 &&
        out.experience->totals==s->experience->totals && bytes(*s)==before,
        "Initial43B1 pass catch was rejected or DDFD missed its explicit592/58 handoff and physical history");
    roundtrip(out);
    auto match=std::make_unique<MatchRuntimeState>();match->session=out;match->mode=MatchTimingMode::original_backed;
    match->random_values_known=true;match->retained_defense_action=std::uint8_t{3};match->ball_fraction=MatchBallFraction{17,211};
    const MatchContentIdentity identity{{29}};std::ostringstream saved(std::ios::binary);write_match_save(saved,*match,identity);match.reset();
    std::istringstream input(saved.str(),std::ios::binary);
    const auto loaded=std::make_unique<MatchRuntimeState>(load_match_save(input,identity));
    std::ostringstream again(std::ios::binary);write_match_save(again,*loaded,identity);
    require(saved.str()==again.str() && loaded->ball_fraction->x==17 && loaded->ball_fraction->y==211 &&
        loaded->retained_defense_action==3,"Initial pass outlet codec lost its independent043D or fractional bytes");
    rejects_unchanged(out,[&]{(void)prepare_session_keeper_outlet(out,std::uint8_t{117});});
}
PhaseSessionState opponent_area_catch_fixture(std::uint8_t action) {
    PhaseSessionState s{};s.phase=FieldSessionPhase::keeper_possession;
    s.action=ActionContext{};s.action->action=action;s.action->menu_route=1;s.action->cursor=2;
    s.action->flash_counter=192;s.action->power=6;
    if(action==5)s.action->auxiliary=9;
    s.recovery=RecoveryContext{};s.recovery->opposing_player=0;s.recovery->ball_variant=2;
    if(action==5)s.recovery->attack_subtype=3;
    s.control=ControlContext{};s.control->controlled_player=1;s.control->last_carrier_cell=19;
    s.scheduling=SchedulingContext{};s.scheduling->selected_ids={0,2,0,0,0};
    s.experience=ExperienceState{};s.score=MatchScoreContext{1,1,199};
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
    s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
    s.keeper_area=KeeperAreaContext{255};s.area_ai_target=PhaseSessionState::AreaAiTarget{0,0,0};
    s.area_defense=KeeperAreaDefenseContext{};s.area_defense->actions={0,6,255,255};
    s.area_contact=AreaContactContext{0,0,0,0,57,70,36,9,0,3,false};s.area_sequence_result=3;
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={0,6,255,255,255};
    s.special_move_context=SpecialMoveSessionContext{};
    s.special_move_context->story_stage2b=std::uint8_t{3};s.special_move_context->move_cost43f=std::uint16_t{70};
    s.special_move_context->defense_subtype43e=std::uint8_t{0};s.special_move_context->defense_effect445=std::uint8_t{0};
    auto& f=s.current.field;f.side=0;f.ball_owner=0;f.ball_x=60;f.ball_y=140;
    f.ball_cell=field_cell_at(60,140);f.selected_defenders=2;f.movement_region=133;
    f.random_first=5;f.random_second=143;f.keepers[0].penalty_duration=60;
    if(action==5)f.keepers[0].stun=1;
    for(auto& p:f.roster)p={2,0,100};
    s.current.clock.remaining=0;s.current.clock.extra_time=16;s.current.clock.flags=128;
    validate_phase_session(s);return s;
}
void opponent_area_catch_enters_once_only_outlet_across_actions() {
    auto s=std::make_unique<PhaseSessionState>();
    auto match=std::make_unique<MatchRuntimeState>();
    auto loaded=std::make_unique<MatchRuntimeState>();
    for(const auto action:{std::uint8_t{0},std::uint8_t{1},std::uint8_t{4},std::uint8_t{5}}) {
        *s=opponent_area_catch_fixture(action);const auto before=bytes(*s);
        rejects_unchanged(*s,[&]{(void)prepare_session_keeper_outlet(*s);});
        const auto result=prepare_session_keeper_outlet(*s,std::uint8_t{140});const auto& out=result.state;
        require(result.recipient==10 && out.phase==FieldSessionPhase::keeper_outlet_pending && out.boundary_restart &&
            out.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet && out.boundary_restart->recipient5fc==10 &&
            out.current.field.side==0 && out.current.field.ball_owner==0 && out.current.field.ball_x==60 &&
            out.current.field.ball_y==140 && out.current.field.ball_cell==field_cell_at(60,140) &&
            !out.current.field.keepers[0].stun && out.action->action==1 && !out.action->auxiliary &&
            !out.recovery->attack_subtype && out.recovery->ball_variant==2 && out.area_contact->result==3 &&
            out.area_sequence_result==3 && out.keeper_area->selection_counter==255 && out.area_defense &&
            bytes(*s)==before,"Opponent area catch failed DDFD transition into keeper_outlet_pending");
        roundtrip(out);
        *match=MatchRuntimeState{};match->session=out;match->mode=MatchTimingMode::original_backed;
        match->random_values_known=true;match->retained_defense_action=std::uint8_t{0};match->ball_fraction=MatchBallFraction{17,211};
        const MatchContentIdentity identity{{29}};std::ostringstream saved(std::ios::binary);write_match_save(saved,*match,identity);
        std::istringstream input(saved.str(),std::ios::binary);*loaded=load_match_save(input,identity);
        std::ostringstream again(std::ios::binary);write_match_save(again,*loaded,identity);
        require(saved.str()==again.str() && loaded->ball_fraction->x==17 && loaded->ball_fraction->y==211 &&
            loaded->retained_defense_action==0,"Opponent area outlet codec lost independent043D or fractional bytes");
        rejects_unchanged(out,[&]{(void)prepare_session_keeper_outlet(out,std::uint8_t{140});});
    }
    *s=opponent_area_catch_fixture(1);
    s->lifecycle.reset();s->area_contact.reset();s->area_sequence_result=1;
    s->area_defender_cursor=0;s->current.field.selected_defenders=1;s->scheduling->selected_ids.fill(0);
    validate_phase_session(*s);
    rejects_unchanged(*s,[&]{(void)prepare_session_keeper_outlet(*s,std::uint8_t{140});});
}

void goals() {
    const auto content = outcome_content();
    for (const auto side : {std::uint8_t{0}, std::uint8_t{11}}) {
        for (const auto code : {std::uint8_t{0}, std::uint8_t{1}}) {
            for (const bool stunned : {false, true}) {
                auto input = decision(side, code, 0, stunned);
                input.recovery->attack_subtype = code == 0 ? 131 : 194;
                input.scheduling->special_flags = 129;
                input.current.field.teams[1].defense_tactic = 2;
                const auto before = bytes(input);
                const auto goal = resolve_session_keeper_outcome(input, *input.score, content);
                require(goal.event == ShotEvent::goal && goal.state.phase == FieldSessionPhase::goal_celebration_pending &&
                    goal.state.score->left_goals == (side == 0 ? 0 : 255) &&
                    goal.state.score->right_goals == (side == 11 ? 0 : 255) && goal.reward.award == 25,
                    "Keeper goal did not wrap the scorer's score byte and award XP once");
                require(goal.state.current.field.side == side && goal.state.scheduling->special_flags == (side == 11 ? 0 : 129) &&
                    goal.state.current.field.teams[1].defense_tactic == (side == 11 ? 0 : 2) &&
                    goal.state.current.field.roster[12].stamina == (side == 11 ? 256 : 379) &&
                    goal.state.current.field.roster[11].stamina == 379,
                    "Opposing goal special-owner cleanup wrote the wrong side, roster or tactic");
                require(bytes(input) == before, "Scoring changed the source snapshot");
                roundtrip(goal.state);
                const auto restart = acknowledge_session_keeper_goal(goal.state, {64, 0, 128});
                const auto keeper = side == 0 ? 1u : 0u;
                require(restart.phase == FieldSessionPhase::goal_kickoff_pending && restart.score->kickoff == 4 &&
                    restart.current.field.side == (side ^ 11u) && !restart.current.field.keepers[keeper].timer &&
                    !restart.current.field.keepers[keeper].penalty && !restart.current.field.keepers[keeper].stun &&
                    restart.current.field.keepers[keeper].penalty_duration == (side == 0 ? 204 : 4) &&
                    restart.ball_trajectory->y == input.ball_trajectory->y && restart.control->facing == 64 &&
                    restart.current.clock.script_flags == 128 && !restart.keeper_decision,
                    "Acknowledged goal lost the keeper record, fractions, or kickoff boundary");
                roundtrip(restart);
                rejects_unchanged(restart, [&] { acknowledge_session_keeper_goal(restart, {0, 0, 0}); });
                rejects_unchanged(goal.state, [&] { resolve_session_keeper_outcome(goal.state, *goal.state.score, content); });
            }
        }
    }
}

void saves_and_outlets() {
    const auto content = outcome_content();
    for (const auto side : {std::uint8_t{0}, std::uint8_t{11}}) {
        auto input = decision(side, 3, 0);
        input.keeper_decision->defense_subtype = 128;
        const auto caught = resolve_session_keeper_outcome(input, *input.score, content);
        require(caught.event == ShotEvent::keeper_catch && caught.request_possession_sound && caught.reward.award == 25 &&
            caught.state.current.field.ball_owner == (side ^ 11u) && caught.state.ball_trajectory->y == 31923 &&
            caught.state.current.field.ball_cell == input.current.field.ball_cell,
            "Catch lost the original position or credited the wrong keeper");
        roundtrip(caught.state);
        rejects_unchanged(caught.state, [&] { prepare_session_keeper_outlet(caught.state); });
        auto known = caught.state;
        known.kickoff_formation = KickoffFormationContext{{133, 107}};
        // Formation coordinates are historical; the keeper can have moved.
        const auto expected_y = std::uint8_t{139};
        const auto outlet = prepare_session_keeper_outlet(known, expected_y);
        require(outlet.recipient == (side == 0 ? 18 : 7) && outlet.state.action->action == 1 &&
            outlet.state.current.field.ball_y == expected_y &&
            outlet.state.current.field.ball_x == (side == 0 ? 204 : 4) &&
            (outlet.state.ball_trajectory->y & 255u) == 179 && outlet.state.recovery->ball_variant == 1,
            "Outlet did not use the recorded keeper coordinates and original receiver rule");
        roundtrip(outlet.state);
        rejects_unchanged(known, [&] { prepare_session_keeper_outlet(known); });
        const auto untracked = prepare_session_keeper_outlet(caught.state, std::uint8_t{107});
        require(untracked.state.current.field.ball_y == 107,
            "Current keeper observation requires no historical formation");
        rejects_unchanged(outlet.state, [&] { prepare_session_keeper_outlet(outlet.state); });

        input.keeper_decision->defense_action = 1;
        const auto punched = resolve_session_keeper_outcome(input, *input.score, content);
        require(punched.event == ShotEvent::keeper_punch && punched.state.phase == FieldSessionPhase::keeper_punch_recovery &&
            punched.state.current.field.ball_cell == input.current.field.ball_cell &&
            (punched.state.ball_trajectory->x & 255u) == 91 && (punched.state.ball_trajectory->y & 255u) == 179 &&
            punched.state.current.field.elapsed == 1 && !punched.state.current.field.selected_defenders,
            "Punch lost the stale cell or original fractions before the recovery scheduler");
        roundtrip(punched.state);
    }
}

void rejected_decisions() {
    const auto content = outcome_content();
    auto unsupported = decision(11, 3, 3);
    rejects_unchanged(unsupported, [&] { resolve_session_keeper_outcome(unsupported, *unsupported.score, content); });
    unsupported = decision(0, 3, 0);
    unsupported.keeper_decision->defense_subtype = 64;
    rejects_unchanged(unsupported, [&] { resolve_session_keeper_outcome(unsupported, *unsupported.score, content); });
    unsupported.keeper_decision->defense_subtype = 0;
    rejects_unchanged(unsupported, [&] { resolve_session_keeper_outcome(unsupported, {0, 0, 2}, content); });
    unsupported.keeper_decision->result_code = 1;
    unsupported.recovery->attack_subtype = 131;
    const auto turnover=resolve_session_keeper_outcome(unsupported,*unsupported.score,content);
    require(turnover.event==ShotEvent::special_turnover && turnover.state.phase==FieldSessionPhase::keeper_outlet_entry &&
        turnover.state.current.field.side==11 && turnover.state.current.field.ball_owner==unsupported.current.field.ball_owner &&
        turnover.state.current.field.keepers[1].timer==250 && turnover.state.experience->totals==unsupported.experience->totals,
        "Special shot result1 lost the distinct direct-outlet continuation");
    roundtrip(turnover.state);
}

void recovery_and_boundary() {
    const auto content = outcome_content();
    for (const auto side : {std::uint8_t{0}, std::uint8_t{11}}) {
        auto input = decision(side, 2, 1);
        input.current.field.random_first = 0;
        input.current.field.random_second = side == 0 ? 3 : 131;
        input.current.field.motion[0].status = 8;
        input.kickoff_formation = KickoffFormationContext{{133, 107}};
        const auto rebound = resolve_session_keeper_outcome(input, *input.score, content).state;
        const auto corner = advance_session_keeper_recovery(rebound, content, 3);
        const auto& restart = corner.recovery.state;
        require(corner.restart == BoundaryRestartKind::corner && restart.phase == FieldSessionPhase::boundary_restart &&
            restart.current.field.ball_x == (side == 0 ? 228 : 28) && restart.current.field.ball_cell == input.current.field.ball_cell &&
            restart.current.field.side == side && !restart.current.field.motion[0].status &&
            !restart.current.field.keepers[0].penalty && !restart.current.field.keepers[1].penalty &&
            (restart.ball_trajectory->x & 255u) == 91 && restart.kickoff_formation->keeper_y[0] == 133,
            "Rebound boundary lost the original side, stale cell, fractions or keeper position");
        roundtrip(restart);
        rejects_unchanged(restart, [&] { advance_session_keeper_recovery(restart, content, 0); });

        auto malformed = bytes(restart);
        const auto field_start = malformed.find("CMJFIELD1");
        require(field_start != std::string::npos, "Rebound snapshot lost its field payload");
        malformed[field_start + 11] = 100; // ball X, leaving cached trajectory X unchanged
        bool rejected = false;
        try { std::istringstream stream(malformed); static_cast<void>(load_phase_session(stream)); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "Rebound snapshot accepted ball position inconsistent with its trajectory");

        auto interior = rebound;
        interior.current.field.random_second = side == 0 ? 129 : 1;
        const auto recovered = advance_session_keeper_recovery(interior, content, 1);
        require(!recovered.restart && recovered.recovery.recipient &&
            recovered.recovery.state.phase == FieldSessionPhase::recovered_owner &&
            recovered.recovery.state.control->motion_requested == 1,
            "Interior rebound failed to reach the recorded recovered-owner boundary");
        roundtrip(recovered.recovery.state);
    }
}

void restart_recovery_retains_inactive_caller() {
    const auto content = std::make_unique<ShotContent>(outcome_content());
    auto input = std::make_unique<PhaseSessionState>();
    auto handoff = std::make_unique<PhaseSessionState>();
    auto scratch = std::make_unique<PhaseSessionState>();
    for (const auto side : {std::uint8_t{0}, std::uint8_t{11}}) {
        for (const auto code : {std::uint8_t{2}, std::uint8_t{3}}) {
            *input = decision(side, code, 1);
            input->current.field.ball_cell = field_cell_at(input->current.field.ball_x, input->current.field.ball_y);
            input->shot_flight->destination = input->current.field.ball_cell;
            input->shot_flight->counter = 102;
            input->action->menu_route = 4;
            input->boundary_restart = BoundaryRestartContext{};
            auto& caller = *input->boundary_restart;
            caller.caller = BoundaryRestartCaller::corner;
            caller.cursor624 = std::uint8_t{64};
            caller.raw626 = std::uint8_t{19};
            caller.depth627 = std::uint8_t{203};
            caller.recipient5fc = std::uint8_t{19};
            input->kickoff_formation = KickoffFormationContext{{133, 107}};
            input->current.field.random_first = 0;
            input->current.field.random_second = side == 0 ? 129 : 1;
            *handoff = resolve_session_keeper_outcome(*input, *input->score, *content).state;
            roundtrip(*handoff);
            const auto before = bytes(*handoff);
            *scratch = *handoff;
            scratch->boundary_restart.reset();
            const auto expected = std::make_unique<AreaShotRecoveryResult>(advance_session_keeper_recovery(*scratch, *content, 3));
            const auto recovered = std::make_unique<AreaShotRecoveryResult>(advance_session_keeper_recovery(*handoff, *content, 3));
            const auto& state = recovered->recovery.state;
            require(state.boundary_restart && state.boundary_restart->caller == BoundaryRestartCaller::corner &&
                state.boundary_restart->cursor624 == 64 && state.boundary_restart->raw626 == 19 &&
                state.boundary_restart->depth627 == 203 && state.boundary_restart->recipient5fc == 19 &&
                state.area_sequence_result == code && state.experience->totals == handoff->experience->totals,
                "Keeper recovery discarded inactive restart bytes, actual0612 or repeated XP");
            require(!recovered->restart && recovered->recovery.recipient &&
                state.phase == FieldSessionPhase::recovered_owner && state.control->motion_requested == 3 &&
                (state.ball_trajectory->x & 255u) == 91 && (state.ball_trajectory->y & 255u) == 179 &&
                state.ball_trajectory->vx == handoff->ball_trajectory->vx &&
                state.ball_trajectory->vy == handoff->ball_trajectory->vy &&
                state.kickoff_formation->keeper_y == handoff->kickoff_formation->keeper_y,
                "Restart keeper recovery lost its numeric8C31 result or physical cache");
            *scratch = state;
            scratch->boundary_restart.reset();
            require(bytes(*scratch) == bytes(expected->recovery.state),
                "Inactive restart caller changed the existing keeper recovery arithmetic");
            require(bytes(*handoff) == before, "Restart keeper recovery mutated its source");
            roundtrip(state);

            if (code == 2) {
                *scratch = *handoff;
                scratch->current.field.random_second = side == 0 ? 3 : 131;
                scratch->current.field.motion[0].status = 8;
                const auto restarted = std::make_unique<AreaShotRecoveryResult>(advance_session_keeper_recovery(*scratch, *content, 3));
                const auto& boundary = restarted->recovery.state;
                require(restarted->restart == BoundaryRestartKind::corner &&
                    boundary.phase == FieldSessionPhase::boundary_restart && boundary.boundary_restart &&
                    boundary.boundary_restart->caller == BoundaryRestartCaller::corner &&
                    boundary.boundary_restart->raw626 == 19 && boundary.area_sequence_result == 2 &&
                    boundary.current.field.ball_cell == handoff->current.field.ball_cell &&
                    boundary.current.field.ball_x == (side == 0 ? 228 : 28) &&
                    !boundary.current.field.motion[0].status &&
                    (boundary.ball_trajectory->x & 255u) == 91,
                    "Outside keeper rebound discarded its saved caller before actual8CA4 reentry");
                roundtrip(boundary);
            }
        }
    }
}

void original_driver(const char* pack_path) {
    std::ifstream pack(pack_path, std::ios::binary);
    const auto content = std::make_unique<ShotContent>(load_shot_content(pack));
    constexpr char digits[] = "0123456789abcdef";
    std::string mode, hex;
    unsigned first, second, third, fourth;
    auto input=std::make_unique<PhaseSessionState>();
    auto state=std::make_unique<PhaseSessionState>();
    while (std::cin >> mode >> first >> second >> third >> fourth >> hex) {
        if (first > 256 || second > 255 || third > 255 || fourth > 255 || hex.size() % 2 != 0)
            throw std::invalid_argument("Invalid original keeper checkpoint input");
        std::string encoded;
        encoded.reserve(hex.size() / 2);
        const auto nibble = [&](char c) {
            const auto found = std::string_view(digits).find(c);
            if (found == std::string_view::npos) throw std::invalid_argument("Invalid keeper checkpoint digit");
            return found;
        };
        for (std::size_t i = 0; i < hex.size(); i += 2)
            encoded.push_back(static_cast<char>(16 * nibble(hex[i]) + nibble(hex[i + 1])));
        std::istringstream source(encoded, std::ios::binary);
        *input = load_phase_session(source);
        *state = *input;
        int event = -1;
        if (mode == "outcome") {
            auto result = resolve_session_keeper_outcome(*input, *input->score, *content);
            event = static_cast<int>(result.event);
            *state = std::move(result.state);
        } else if (mode == "goal") {
            *state = acknowledge_session_keeper_goal(*input, {static_cast<std::uint8_t>(first),
                static_cast<std::uint8_t>(second), static_cast<std::uint8_t>(third), static_cast<std::uint8_t>(fourth)});
        } else if (mode == "recovery") {
            auto result = advance_session_keeper_recovery(*input, *content, static_cast<std::uint8_t>(first));
            if (result.restart) event = static_cast<int>(*result.restart);
            *state = std::move(result.recovery.state);
        } else if (mode == "outlet") {
            auto result = prepare_session_keeper_outlet(*input,
                first == 256 ? std::nullopt : std::optional{static_cast<std::uint8_t>(first)});
            event = result.recipient;
            *state = std::move(result.state);
        } else {
            throw std::invalid_argument("Unknown original keeper checkpoint mode");
        }
        roundtrip(*state);
        std::cout << event << ' ';
        for (const auto value : bytes(*state)) {
            const auto byte = static_cast<unsigned char>(value);
            std::cout << digits[byte >> 4] << digits[byte & 15u];
        }
        std::cout << '\n';
    }
    if (!std::cin.eof()) throw std::invalid_argument("Malformed original keeper checkpoint input");
}
void action2_side0_and_stunned_outlet_checks() {
    const auto content=outcome_content();
    auto action2=decision(0,3,2);
    const auto res=resolve_session_keeper_outcome(action2,*action2.score,content);
    require(res.state.phase==FieldSessionPhase::keeper_punch_recovery ||
        res.state.phase==FieldSessionPhase::ball_recovery ||
        res.state.phase==FieldSessionPhase::keeper_possession,
        "Side0 ordinary keeper action2 did not resolve into a valid recovery phase");
    roundtrip(res.state);
    auto base=decision(0,1,0);
    base.recovery->attack_subtype=131;
    auto stunned=resolve_session_keeper_outcome(base,*base.score,content).state;
    stunned.lifecycle=ClassicMatchLifecycleContext{ClassicMatchLifecycleStage::timed_match,std::uint8_t{1},std::uint8_t{0},std::uint8_t{3},std::nullopt};
    stunned.current.field.selected_defenders=0;stunned.scheduling->selected_ids.fill(0);
    stunned.current.field.keepers[1].stun=1;
    stunned.phase=FieldSessionPhase::keeper_outlet_entry;
    validate_phase_session(stunned);
    roundtrip(stunned);
    auto catch_base=decision(0,3,0);
    auto outlet=resolve_session_keeper_outcome(catch_base,*catch_base.score,content).state;
    outlet.lifecycle=ClassicMatchLifecycleContext{ClassicMatchLifecycleStage::timed_match,std::uint8_t{1},std::uint8_t{0},std::uint8_t{3},std::nullopt};
    outlet.current.field.selected_defenders=0;outlet.scheduling->selected_ids.fill(0);
    outlet.current.field.keepers[1].stun=0;
    outlet.action->action=1;
    outlet.area_sequence_result=1;
    validate_phase_session(outlet);
    roundtrip(outlet);
}
void lifecycle_retained_0625_and_stunned_cached_setup() {
    const auto content=outcome_content();
    auto dec=decision(0,3,0);
    dec.lifecycle=ClassicMatchLifecycleContext{ClassicMatchLifecycleStage::timed_match,std::uint8_t{1},std::uint8_t{0},std::uint8_t{3},std::nullopt};
    dec.area_special_cursor=65;
    auto nonlife=dec;nonlife.lifecycle.reset();
    rejects_unchanged(nonlife,[&]{(void)acknowledge_session_keeper_outcome(nonlife,*nonlife.score,content,std::nullopt);});
    const auto handoff=acknowledge_session_keeper_outcome(dec,*dec.score,content,std::nullopt);
    require(handoff.state.phase==FieldSessionPhase::keeper_possession && handoff.state.area_special_cursor==65,
        "Lifecycle keeper outcome dropped or rejected retained 0625 cursor");
    roundtrip(handoff.state);

    auto shot=decision(11,0,0,true);
    shot.lifecycle=ClassicMatchLifecycleContext{ClassicMatchLifecycleStage::timed_match,std::uint8_t{1},std::uint8_t{0},std::uint8_t{3},std::nullopt};
    shot.phase=FieldSessionPhase::shot_keeper_entry;
    shot.keeper_decision.reset();
    shot.human_defense_choices=HumanDefenseChoices{};
    shot.shot_flight=ShotFlightContext{0,6,255,false};
    shot.current.field.selected_defenders=0;shot.scheduling->selected_ids.fill(0);
    shot.current.field.ball_x=63;shot.current.field.ball_y=121;
    shot.ball_trajectory->x=static_cast<std::uint16_t>((63u<<8)|(shot.ball_trajectory->x&255u));
    shot.ball_trajectory->y=static_cast<std::uint16_t>((121u<<8)|(shot.ball_trajectory->y&255u));
    shot.current.field.ball_cell=6;shot.shot_flight->destination=6;
    const auto pending=prepare_session_keeper_entry(shot);
    require(pending.phase==FieldSessionPhase::stunned_keeper_pending,
        "Lifecycle stunned keeper entry rejected un-snapped arrival coordinates");
    const auto decided=resolve_session_stunned_keeper(pending,{100,0});
    require(decided.phase==FieldSessionPhase::stunned_keeper_decided,"Stunned keeper cached_setup failed validation");
    roundtrip(decided);
}
void post_rebound_simultaneous_xy_oob_prefers_corner_or_goalkick_and_clears_stun() {
    auto c_ptr = std::make_unique<ShotContent>(outcome_content());
    auto s_ptr = std::make_unique<PhaseSessionState>(decision(0, 2, 0));
    *s_ptr = acknowledge_session_keeper_outcome(*s_ptr, {255, 255, 2}, *c_ptr, std::nullopt).state;
    require(s_ptr->phase == FieldSessionPhase::ball_recovery, "Rebound outcome did not enter ball_recovery");
    // Place near top-right corner so both X (>=208) and Y (<80) jitter out of bounds simultaneously:
    // $8CA4 must route to corner/goal_kick (X check precedes Y throw-in) and $CF4F must clear all statuses & penalties.
    auto& f = s_ptr->current.field;
    f.ball_x = 204;
    f.ball_y = 84;
    f.ball_cell = field_cell_at(204, 84);
    f.random_first = 131;  // -24 Y -> 60 (<80)
    f.random_second = 3;   // +24 X -> 228 (>=208)
    s_ptr->ball_trajectory->x = static_cast<std::uint16_t>(204u << 8);
    s_ptr->ball_trajectory->y = static_cast<std::uint16_t>(84u << 8);
    for (auto& m : f.motion) m.status = 3;
    f.keepers[0].stun = 4; f.keepers[0].penalty = 55;
    f.keepers[1].stun = 5; f.keepers[1].penalty = 70;
    const auto out = advance_session_keeper_recovery(*s_ptr, *c_ptr, 0);
    require(out.restart && *out.restart == BoundaryRestartKind::corner,
        "Simultaneous X+Y out-of-bounds post rebound failed to prefer corner over throw_in");
    const auto& rf = out.recovery.state.current.field;
    require(rf.ball_x == 228 && rf.ball_y == 60, "Simultaneous OOB rebound produced wrong jittered coords");
    require(rf.keepers[0].stun == 0 && rf.keepers[0].penalty == 0 &&
            rf.keepers[1].stun == 0 && rf.keepers[1].penalty == 0,
        "OOB post rebound failed to clear keeper stun/penalty via $CF4F");
    for (const auto& m : rf.motion) {
        require(m.status == 0, "OOB post rebound failed to clear player motion status via $CF4F");
    }
    roundtrip(out.recovery.state);
}
}

int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string_view(argv[1]) == "--original") {
            original_driver(argv[2]);
            return 0;
        }
        if (argc != 1) throw std::invalid_argument("Usage: keeper-outcome-session-tests [--original PACK]");
        restart_recovery_retains_inactive_caller();
        goals();
        saves_and_outlets();
        initial_pass_catch_enters_once_only_outlet_with_explicit_current_keeper_y();
        opponent_area_catch_enters_once_only_outlet_across_actions();
        rejected_decisions();
        recovery_and_boundary();
        lifecycle_keeper_outcome_retains_full_inactive_defender_history();
        lifecycle_home_area_shot_flight_retires_61a_without_duplicate_error();
        action2_side0_and_stunned_outlet_checks();
        lifecycle_retained_0625_and_stunned_cached_setup();
        post_rebound_simultaneous_xy_oob_prefers_corner_or_goalkick_and_clears_stun();
        std::cout << "General keeper outcome checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
