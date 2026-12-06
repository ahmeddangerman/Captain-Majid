#define main classic_direct_keeper_comparison_embedded_main
#include "classic_direct_keeper_session_tests.cpp"
#undef main
#include "captain/classic_direct_keeper_result.hpp"
#include "captain/ball_recovery.hpp"
#include "captain/home_area_shot_session.hpp"

namespace {
ShotContent result_content() {
    auto c=defense_content();c.stunned_keeper_thresholds=std::array<std::uint8_t,2>{100,0};
    c.direct_keeper_flow->dribble_result_thresholds=std::array<std::uint8_t,3>{180,60,0};
    c.experience=ExperienceContent{};auto& xp=*c.experience;xp.stage_bases.fill(100);
    xp.player_mappings[2]=2;xp.player_mappings[3]=3;xp.player_mappings[4]=4;
    xp.reward_factors[0]=64;xp.reward_factors[1]=16;xp.reward_factors[2]=8;xp.reward_factors[3]=32;
    c.direct_keeper_shot_script=std::array<std::array<std::uint8_t,5>,7>{};
    for(auto& row:*c.direct_keeper_shot_script)row={240,180,100,20,0};
    return c;
}
ClassicDirectKeeperResultObservation result_observation(std::uint8_t first=132,std::uint8_t second=30) {
    ClassicDirectKeeperResultObservation o{};o.presentation=menu_observation(64,9,161);
    o.post_script_random=std::array<std::uint8_t,2>{first,second};return o;
}
ClassicDirectKeeperResultObservation shot_observation(std::uint8_t callback_second=30,std::uint8_t direction=0,
    std::uint8_t first=19,std::uint8_t second=247) {
    auto o=result_observation(first,second);o.shot_script=ClassicDirectKeeperShotScriptObservation{};
    o.shot_script->random_second=callback_second;o.shot_script->direction62c=direction;return o;
}
PhaseSessionState result_source(std::uint8_t side,std::uint8_t result,std::uint8_t attack=0,
    std::uint8_t defense=5,std::uint8_t penalty=0) {
    auto s=defense_prepared(side,attack,defense);s.action->move_effect=0;
    s.current.field.roster[s.current.field.ball_owner].type=2;
    s.current.field.roster[s.recovery->opposing_player].type=3;
    s.current.field.keepers[side?0:1].penalty=penalty;
    const auto code=static_cast<std::uint8_t>(result==4?0:result);
    const auto strength=static_cast<std::uint16_t>(defense==5?(attack?5:11):(attack?31:27));
    s.action->power=code==0?std::uint16_t{1000}:code==1?
        static_cast<std::uint16_t>(defense==5?(attack?9:18):(attack?51:44)):code==2?strength:std::uint16_t{0};
    const auto observed=comparison_observation(static_cast<std::uint8_t>(result==4?0:132));
    validate_phase_session(s);s=compare_classic_direct_keeper_defense(s,result_content(),observed).state;
    require(s.area_sequence_result==code,"Declared lower comparison did not actually produce the requested raw result");
    s=postcheck_classic_direct_keeper_defense(s).state;
    require(s.area_sequence_result==result,"Declared lower postcheck did not produce its requested pending result");
    validate_phase_session(s);return s;
}
ClassicDirectKeeperResultObservation observed_for(const PhaseSessionState& s,std::uint8_t first=132) {
    auto o=result_observation(first);
    const auto effect=s.area_sequence_result<2?s.action->move_effect:*s.special_move_context->defense_effect445;
    if(effect&252u)o.presentation->effect_random_first=std::uint8_t{132};return o;
}
PhaseSessionState expected_result_ack(const PhaseSessionState& input,const ShotContent& c,
    const ClassicDirectKeeperResultObservation& o) {
    auto s=input;const auto code=input.area_sequence_result;const auto actor=input.current.field.ball_owner;
    const auto keeper=input.recovery->opposing_player;
    const auto effect=code<2?input.action->move_effect:*input.special_move_context->defense_effect445;
    if(effect&252u) {
        const auto target=code<2?keeper:actor;
        s.current.field.roster[target].stamina=apply_home_area_shot_presentation_effect(
            s.current.field.roster[target].stamina,effect,*o.presentation->effect_random_first).stamina;
    }
    s=apply_field_encounter_presentation(s,*o.presentation);
    s.current.field.random_first=(*o.post_script_random)[0];s.current.field.random_second=(*o.post_script_random)[1];
    if(code<4)s.experience=award_player_experience(*s.experience,s.current.field.roster[code<2?actor:keeper].type,
        static_cast<std::uint8_t>(code<2?1:3),*c.experience).state;
    if(code<3)s.current.field.keepers[keeper/11u].stun=6;
    if(code==0) {
        if(input.action->action==0) {
            s.area_sequence_result=static_cast<std::uint8_t>(s.current.field.random_first<(*c.stunned_keeper_thresholds)[0]);
            s.area_defender_cursor=0;s.phase=Phase::stunned_keeper_decided;
        } else {
            s.action->action=0;s.recovery->attack_subtype=0;
            const auto& cuts=*c.direct_keeper_flow->dribble_result_thresholds;std::uint8_t outcome=0;
            while(s.current.field.random_first<cuts[outcome])++outcome;
            s.area_sequence_result=outcome;s.phase=Phase::direct_keeper_dribble_result_pending;
        }
    } else if(code<3) {
        if(code==1 && s.current.field.random_first<64) {
            const auto sum=static_cast<std::uint8_t>(unsigned(s.current.field.keepers[keeper/11u].penalty)+36u);
            s.current.field.keepers[keeper/11u].penalty=(sum&128u)?std::uint8_t{127}:sum;
        }
        s.phase=Phase::direct_keeper_recovery_pending;
    } else if(code==3) {
        s.current.field.ball_owner=keeper;s.current.field.side=keeper;s.phase=Phase::keeper_possession;
    } else {s.recovery->ball_variant=0;s.phase=Phase::direct_keeper_foul_pending;}
    return s;
}
PhaseSessionState declared_after10(std::uint8_t side,std::uint8_t result,std::uint8_t attack=0,
    std::uint8_t first=132,std::uint8_t defense=5) {
    const auto s=result_source(side,result,attack,defense);return expected_result_ack(s,result_content(),observed_for(s,first));
}
void result_valid(const PhaseSessionState& s) {
    require(is_classic_direct_keeper_result(s),"Actual direct result boundary has no independent saved owner");
    validate_classic_direct_keeper_result(s);validate_phase_session(s);
}
void requests_are(const ClassicDirectKeeperResultAdvance& out,std::optional<std::uint8_t> script={}) {
    require(out.presentation.size()==(script?1u:0u),"Direct result emitted an extra presentation/clock operation");
    if(script)require(out.presentation[0].kind==ControlPresentationKind::script && out.presentation[0].id==*script,
        "Direct result requested the wrong actual next script");
}
PhaseSessionState expected_goal(PhaseSessionState s) {
    s.experience=award_player_experience(*s.experience,s.current.field.roster[s.current.field.ball_owner].type,0,
        *result_content().experience).state;
    auto& goals=s.current.field.side?s.score->right_goals:s.score->left_goals;
    goals=static_cast<std::uint8_t>(unsigned(goals)+1u);s.phase=Phase::goal_celebration_pending;return s;
}
void all_five_results_apply_only_their_actual_reward_stun_and_handoff() {
    const auto c=result_content();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto keeper:{std::uint8_t{5},std::uint8_t{6}})
    for(std::uint8_t code=0;code<5;++code) {
        const auto s=result_source(side,code,0,keeper);validate_phase_session(s);const auto before=bytes(s);
        const auto o=observed_for(s);const auto out=acknowledge_classic_direct_keeper_result(s,c,o);
        const auto expected=expected_result_ack(s,c,o);
        require(bytes(out.state)==bytes(expected) && bytes(s)==before && out.side_music_requested==(code==3),
            "Script10 reward/stun/possession/foul order changed an unowned scalar or missed its branch");
        requests_are(out,code==0?std::optional<std::uint8_t>{std::uint8_t{12}}:std::nullopt);
        if(code<2)require(out.state.experience->totals[2]==6 && !out.state.experience->totals[3],"Actor reward selector is not1");
        else if(code<4)require(!out.state.experience->totals[2] && out.state.experience->totals[3]==12,"Keeper reward selector is not3");
        else require(!out.state.experience->totals[2] && !out.state.experience->totals[3],"Foul4 ran an ordinary reward branch");
        result_valid(out.state);(void)codecs_and_constructor(out.state);
    }
}
void effect_entry_is_not_an_unconditional_random_read() {
    const auto c=result_content();
    for(const auto code:{std::uint8_t{0},std::uint8_t{1}}) {
        auto s=result_source(0,code);validate_phase_session(s);auto o=observed_for(s);
        const auto out=acknowledge_classic_direct_keeper_result(s,c,o);
        require(out.state.current.field.roster[11].stamina==s.current.field.roster[11].stamina,"Masked-zero effect consumed a damage hit");
        o.presentation->effect_random_first=std::uint8_t{132};rejects([&]{(void)acknowledge_classic_direct_keeper_result(s,c,o);});
        s.action->move_effect=4;validate_phase_session(s);o=observed_for(s);o.presentation->effect_random_first.reset();
        rejects([&]{(void)acknowledge_classic_direct_keeper_result(s,c,o);});
        o.presentation->effect_random_first=std::uint8_t{1};
        require(acknowledge_classic_direct_keeper_result(s,c,o).state.current.field.roster[11].stamina==s.current.field.roster[11].stamina,
            "A consumed small-range read was mistaken for a guaranteed hit");
    }
}
void single_effect_targets_the_old_alias_before_owner_transfer_and_clamps_once() {
    const auto c=result_content();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto code:{std::uint8_t{0},std::uint8_t{1},std::uint8_t{2},std::uint8_t{3},std::uint8_t{4}}) {
        auto s=result_source(side,code);if(code<2)s.action->move_effect=152;
        const auto target=code<2?s.recovery->opposing_player:s.current.field.ball_owner;
        s.current.field.roster[target].stamina=70;validate_phase_session(s);const auto before=bytes(s);
        auto o=observed_for(s);const auto out=acknowledge_classic_direct_keeper_result(s,c,o);
        require(out.state.current.field.roster[target].stamina==6 && bytes(s)==before,
            "Single822C was omitted/repeated, or resolved after changing441/442");
        auto low=s;low.current.field.roster[target].stamina=20;validate_phase_session(low);
        require(!acknowledge_classic_direct_keeper_result(low,c,o).state.current.field.roster[target].stamina,
            "822C signed16-bit stamina clamp wrapped a small balance");
        o.presentation->effect_random_first=std::uint8_t{0};
        require(acknowledge_classic_direct_keeper_result(s,c,o).state.current.field.roster[target].stamina==70,
            "Damage sample was replaced by the postscript pair");
    }
}
void final_p_precedes_xp_and_the_postscript_pair_is_a_distinct_numeric_sample() {
    auto c=result_content();c.experience->player_mappings[2]=10;
    auto s=result_source(0,1);s.experience->totals[10]=0x01fe;validate_phase_session(s);
    auto o=observed_for(s,63);o.presentation->display_flags=std::uint8_t{161};const auto out=acknowledge_classic_direct_keeper_result(s,c,o);
    require(out.state.experience->totals[10]==0xa204 && out.state.current.field.keepers[1].penalty==36 &&
        out.state.control->facing==64 && out.state.control->motion_requested==9 && out.state.current.field.random_first==63 &&
        out.state.current.field.random_second==30,"Postscript P/XP carry or separate numeric sample ownership is wrong");
    result_valid(out.state);(void)codecs_and_constructor(out.state);
}
void result1_penalty_is_byte_addition_without_a_power_loss_debit() {
    const auto c=result_content();const std::array<std::uint8_t,4> initial{0,100,127,255},final{36,127,127,35};
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(unsigned n=0;n<initial.size();++n) {
        const auto s=result_source(side,1,0,5,initial[n]);validate_phase_session(s);require(s.area_contact->loss>0,"619 discriminator is zero");
        const auto out=acknowledge_classic_direct_keeper_result(s,c,observed_for(s,63));
        require(out.state.current.field.keepers[side?0:1].penalty==final[n] && out.state.action->power==s.action->power &&
            out.state.area_contact->loss==s.area_contact->loss && out.state.current.clock.remaining==s.current.clock.remaining,
            "8CF5 lost byte wrap/sign clamp, debited61C by619 or advanced the clock");
        const auto high=acknowledge_classic_direct_keeper_result(s,c,observed_for(s,64));
        require(high.state.current.field.keepers[side?0:1].penalty==initial[n],"E2=64 incorrectly entered the low-E2 penalty branch");
    }
}
void shot_u_result_and_reset616_do_not_overwrite_archived_comparison() {
    const auto c=result_content();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto sample:{std::uint8_t{100},std::uint8_t{99}}) {
        const auto s=result_source(side,0);const auto out=acknowledge_classic_direct_keeper_result(s,c,observed_for(s,sample));
        require(out.state.phase==Phase::stunned_keeper_decided && out.state.area_sequence_result==(sample==100?0:1) &&
            !out.state.area_defender_cursor && out.state.area_contact->cursor==216 && !out.state.area_contact->result &&
            out.state.area_contact->loss==s.area_contact->loss && out.state.recovery->attack_subtype==s.recovery->attack_subtype,
            "Shot U classification was replaced by mode4/Z or forced archived612/616 to follow new writers");
        requests_are(out,std::uint8_t{12});result_valid(out.state);(void)codecs_and_constructor(out.state);
    }
}
void dribble_z_classifies_before13_without_a616_reset_or_second_contact_effect() {
    const auto c=result_content();const std::array<std::uint8_t,3> samples{180,60,59};
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(unsigned code=0;code<samples.size();++code) {
        const auto s=result_source(side,0,2);const auto out=acknowledge_classic_direct_keeper_result(s,c,observed_for(s,samples[code]));
        require(out.state.phase==Phase::direct_keeper_dribble_result_pending && out.state.area_sequence_result==code &&
            !out.state.action->action && !out.state.recovery->attack_subtype && out.state.area_defender_cursor==216 &&
            !out.state.area_contact->result && out.state.area_contact->loss==s.area_contact->loss &&
            out.state.special_move_context->prepared_strength32==s.special_move_context->prepared_strength32,
            "Dribble13 reused U/mode4, reset616, lost typed32/619 or replaced archived comparison with Z result");
        requests_are(out,std::uint8_t{13});result_valid(out.state);(void)codecs_and_constructor(out.state);
    }
}
PhaseSessionState shot_finish_source(std::uint8_t side) {
    auto s=result_source(side,0);s.recovery->x_jitter_control=0;auto& f=s.current.field;
    for(auto& p:f.motion)p.status=1;
    const auto scorer=static_cast<std::uint8_t>(f.ball_owner+1u);
    const auto opponent=static_cast<std::uint8_t>((side^11u)+2u);
    for(const auto id:{f.ball_owner,scorer,opponent}) {
        auto& p=f.motion[field_motion_index(id)];p.status=0;
        p.x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|29u);
        p.y=static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|31u);
    }
    f.roster[scorer].type=4;validate_phase_session(s);
    return expected_result_ack(s,result_content(),observed_for(s));
}
PhaseSessionState shot_finish_expected(const PhaseSessionState& source,const ClassicDirectKeeperResultObservation& o) {
    auto s=apply_field_encounter_presentation(source,*o.presentation);
    s.current.field.random_first=(*o.post_script_random)[0];s.current.field.random_second=(*o.post_script_random)[1];
    s.recovery->opposing_player=static_cast<std::uint8_t>((s.current.field.side^11u)+2u);
    ++s.current.field.ball_owner;s.recovery->attack_subtype=2;return expected_goal(std::move(s));
}
void script12_selects_real_field_aliases_before_the_new_scorer_goal_reward() {
    const auto c=result_content();
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        const auto s=shot_finish_source(side);result_valid(s);const auto before=bytes(s);const auto o=shot_observation();
        const auto out=acknowledge_classic_direct_keeper_shot_finish(s,c,o);const auto expected=shot_finish_expected(s,o);
        require(bytes(out.state)==bytes(expected) && bytes(s)==before && out.state.experience->totals[2]==6 &&
            out.state.experience->totals[4]==25 && out.state.recovery->attack_subtype==2 &&
            out.state.current.field.ball_owner==static_cast<std::uint8_t>(s.current.field.ball_owner+1u) &&
            out.state.area_contact->cursor==216 && !out.state.area_defender_cursor && out.state.area_contact->loss==s.area_contact->loss,
            "Script12 was treated as P-only, chose fixed IDs, rewarded the old scorer or normalized archived physical history");
        requests_are(out,std::uint8_t{48});result_valid(out.state);(void)codecs_and_constructor(out.state);
    }
}
void script13_normal_results_score_once_or_reach_the_real8BDF_boundary() {
    const auto c=result_content();const std::array<std::uint8_t,3> samples{180,60,59};
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(unsigned code=0;code<samples.size();++code) {
        const auto s=declared_after10(side,0,2,samples[code]);result_valid(s);const auto before=bytes(s);
        const auto o=result_observation(35,241);auto expected=apply_field_encounter_presentation(s,*o.presentation);
        expected.current.field.random_first=35;expected.current.field.random_second=241;
        if(code<2)expected=expected_goal(std::move(expected));else expected.phase=Phase::direct_keeper_recovery_pending;
        const auto out=acknowledge_classic_direct_keeper_dribble_finish(s,c,o);
        require(bytes(out.state)==bytes(expected) && bytes(s)==before && out.state.area_defender_cursor==216 &&
            out.state.experience->totals[2]==static_cast<std::uint16_t>(code<2?31:6) &&
            out.state.current.field.roster[s.current.field.ball_owner].stamina==s.current.field.roster[s.current.field.ball_owner].stamina,
            "Script13 reused a damage callback, reset616, applied Z twice or rewarded a recovery outcome");
        requests_are(out,code<2?std::optional<std::uint8_t>{std::uint8_t{48}}:std::nullopt);
        result_valid(out.state);(void)codecs_and_constructor(out.state);
    }
}
void goal_score_wrap_and_p_aliases_preserve_the_observed_order() {
    auto c=result_content();c.experience->player_mappings[2]=10;
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
        auto s=declared_after10(side,0,2,180);s.experience->totals[10]=0x01fe;
        (side?s.score->right_goals:s.score->left_goals)=255;result_valid(s);
        auto o=result_observation();o.presentation->display_flags=std::uint8_t{161};
        const auto out=acknowledge_classic_direct_keeper_dribble_finish(s,c,o);
        require((side?out.state.score->right_goals:out.state.score->left_goals)==0 &&
            out.state.experience->totals[10]==0xa217 && out.state.score->kickoff==s.score->kickoff &&
            out.state.action->power==s.action->power && out.state.current.clock.remaining==s.current.clock.remaining,
            "Goal score used wide arithmetic or applied XP before final469/ran an unowned clock or kickoff operation");
        result_valid(out.state);(void)codecs_and_constructor(out.state);
    }
}
void independently_declared_boundaries_keep_partial_history_and_unique_known_aliases() {
    for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(unsigned view=0;view<3;++view) {
        auto s=declared_after10(side,3);if(view==1)s.human_defense_choices.reset();
        if(view==2){s.area_defense.reset();if(side)s.human_defense_choices.reset();}
        s.special_move_context->retained_area_counter61a=static_cast<std::uint8_t>(view==0?0:view==1?93:255);
        s.physical_ball_distance62b=static_cast<std::uint8_t>(view==1?0:77);
        result_valid(s);const auto loaded=codecs_and_constructor(s);
        require(loaded.current.field.ball_owner==loaded.current.field.side && loaded.current.field.selected_defenders==1 &&
            loaded.scheduling->selected_ids[0]==loaded.current.field.side && !loaded.ball_trajectory && !loaded.shot_flight &&
            loaded.special_move_context->prepared_strength32==s.special_move_context->prepared_strength32 &&
            loaded.area_contact->loss==s.area_contact->loss && loaded.area_contact->cursor==216 &&
            loaded.special_move_context->retained_area_counter61a==s.special_move_context->retained_area_counter61a &&
            loaded.physical_ball_distance62b==s.physical_ball_distance62b,
            "Genuine57 acquired fakeflight, normalized SAME-side history, or lost physical619/61A/62B/32");
    }
    for(const auto phase:{Phase::stunned_keeper_decided,Phase::direct_keeper_dribble_result_pending,
        Phase::direct_keeper_recovery_pending,Phase::direct_keeper_foul_pending}) {
        auto s=phase==Phase::stunned_keeper_decided?declared_after10(0,0):
            phase==Phase::direct_keeper_dribble_result_pending?declared_after10(0,0,2):
            phase==Phase::direct_keeper_foul_pending?declared_after10(0,4):declared_after10(0,1);
        require(s.phase==phase,"Declared result lower initializer has the wrong actual stage");result_valid(s);(void)codecs_and_constructor(s);
    }
}
void classifier_excludes_legacy_and_rejects_active_adapters_without_reinterpreting_history() {
    const auto s=declared_after10(11,3);result_valid(s);const auto before=bytes(s);
    auto bad=s;bad.lifecycle.reset();require(!is_classic_direct_keeper_result(bad),"Legacy result acquired a genuine LIFE origin");
    bad=s;bad.action->menu_route=4;require(!is_classic_direct_keeper_result(bad),"Another action menu route acquired direct-origin ownership");
    bad=s;bad.shot_flight=ShotFlightContext{};rejects([&]{validate_classic_direct_keeper_result(bad);});
    bad=s;bad.ball_trajectory=BallTrajectoryContext{};rejects([&]{validate_classic_direct_keeper_result(bad);});
    bad=s;bad.keeper_area=KeeperAreaContext{};rejects([&]{validate_classic_direct_keeper_result(bad);});
    bad=s;bad.area_contact->loss^=1u;rejects([&]{validate_classic_direct_keeper_result(bad);});
    bad=s;bad.physical_ball_distance62b.reset();rejects([&]{validate_classic_direct_keeper_result(bad);});
    bad=s;bad.scheduling->selected_ids[0]=static_cast<std::uint8_t>(s.current.field.side^11u);
    rejects([&]{validate_classic_direct_keeper_result(bad);});
    require(bytes(s)==before,"Independent result validation changed a valid source");
}
void consumed_content_is_required_only_by_its_actual_result_branch() {
    const auto foul=result_source(0,4);validate_phase_session(foul);
    const auto f=acknowledge_classic_direct_keeper_result(foul,ShotContent{},observed_for(foul));
    require(f.state.phase==Phase::direct_keeper_foul_pending,"Foul handoff required unrelated XP/U/Z data");
    auto c=result_content();c.stunned_keeper_thresholds.reset();c.direct_keeper_flow.reset();
    const auto recovery=result_source(0,2);
    require(acknowledge_classic_direct_keeper_result(recovery,c,observed_for(recovery)).state.experience->totals[3]==12,
        "Defender result required unused U/Z classification data");
    const auto shot=result_source(0,0),dribble=result_source(0,0,2);const auto a=bytes(shot),b=bytes(dribble);
    rejects([&]{(void)acknowledge_classic_direct_keeper_result(shot,c,observed_for(shot));});
    rejects([&]{(void)acknowledge_classic_direct_keeper_result(dribble,c,observed_for(dribble));});
    c=result_content();c.experience.reset();rejects([&]{(void)acknowledge_classic_direct_keeper_result(recovery,c,observed_for(recovery));});
    c=result_content();c.stunned_keeper_thresholds=std::array<std::uint8_t,2>{100,1};
    rejects([&]{(void)acknowledge_classic_direct_keeper_result(shot,c,observed_for(shot));});
    c=result_content();c.direct_keeper_flow->dribble_result_thresholds=std::array<std::uint8_t,3>{60,180,0};
    rejects([&]{(void)acknowledge_classic_direct_keeper_result(dribble,c,observed_for(dribble));});
    require(bytes(shot)==a && bytes(dribble)==b,"Missing/wrong namespace content changed pending10 inputs");
}
void missing_observations_and_replays_are_atomic_and_cannot_repeat_effect_or_rewards() {
    const auto c=result_content();const auto s=result_source(11,3);validate_phase_session(s);const auto before=bytes(s);
    const auto good=observed_for(s);const auto advanced=acknowledge_classic_direct_keeper_result(s,c,good);
    auto o=good;o.presentation.reset();rejects([&]{(void)acknowledge_classic_direct_keeper_result(s,c,o);});
    o=good;o.post_script_random.reset();rejects([&]{(void)acknowledge_classic_direct_keeper_result(s,c,o);});
    o=good;o.presentation->effect_random_first.reset();rejects([&]{(void)acknowledge_classic_direct_keeper_result(s,c,o);});
    o=good;o.presentation->facing=1;rejects([&]{(void)acknowledge_classic_direct_keeper_result(s,c,o);});
    o=good;o.presentation->result_effect_random_first=std::array<std::uint8_t,2>{132,132};
    rejects([&]{(void)acknowledge_classic_direct_keeper_result(s,c,o);});
    const auto decoded=codecs_and_constructor(advanced.state);const auto saved=bytes(decoded);
    rejects([&]{(void)acknowledge_classic_direct_keeper_result(decoded,c,good);});
    rejects([&]{(void)acknowledge_classic_direct_keeper_shot_finish(decoded,c,good);});
    require(bytes(s)==before && bytes(decoded)==saved,"Rejected/misordered/replayed script10 charged effect or XP twice");
}
void followup_observations_reject_unused_effects_and_wrong_saved_stages_atomically() {
    const auto c=result_content();const auto shot=shot_finish_source(0),dribble=declared_after10(11,0,2,180);
    result_valid(shot);result_valid(dribble);const auto a=bytes(shot),b=bytes(dribble);
    auto o=result_observation();o.presentation.reset();rejects([&]{(void)acknowledge_classic_direct_keeper_shot_finish(shot,c,o);});
    o=result_observation();o.post_script_random.reset();rejects([&]{(void)acknowledge_classic_direct_keeper_dribble_finish(dribble,c,o);});
    o=result_observation();o.presentation->effect_random_first=std::uint8_t{132};
    rejects([&]{(void)acknowledge_classic_direct_keeper_shot_finish(shot,c,o);});
    rejects([&]{(void)acknowledge_classic_direct_keeper_dribble_finish(dribble,c,o);});
    o=result_observation();o.presentation->result_effect_random_first=std::array<std::uint8_t,2>{0,0};
    rejects([&]{(void)acknowledge_classic_direct_keeper_dribble_finish(dribble,c,o);});
    rejects([&]{(void)acknowledge_classic_direct_keeper_shot_finish(dribble,c,result_observation());});
    rejects([&]{(void)acknowledge_classic_direct_keeper_dribble_finish(shot,c,result_observation());});
    require(bytes(shot)==a && bytes(dribble)==b,"Rejected followup fabricated P/effects or changed archived comparison aliases");
}
void retained_0625_and_owner20_script71() {
    const auto c=result_content();
    auto rec=result_source(11,1);rec.area_special_cursor=65;
    const auto rec_out=acknowledge_classic_direct_keeper_result(rec,c,observed_for(rec));
    require(rec_out.state.phase==Phase::direct_keeper_recovery_pending && rec_out.state.area_special_cursor==65,
        "Retained physical 0625 was rejected across direct keeper 8BDF handoff");
    auto bad_cursor=rec_out.state;bad_cursor.area_special_cursor=9;
    rejects([&]{validate_classic_direct_keeper_result(bad_cursor);});
    (void)codecs_and_constructor(rec_out.state);

    auto s71=declared_after10(11,0,2,180);
    s71.current.field.ball_owner=20;
    s71.recovery->special_owner_flags=128;
    s71.current.field.roster[20].stamina=0x1234;
    s71.scheduling->special_flags=128;
    s71.current.field.teams[1].defense_tactic=2;
    const auto xp_before=s71.experience->totals;
    const auto goals_before=s71.score->right_goals;
    const auto out71=acknowledge_classic_direct_keeper_dribble_finish(s71,c,result_observation());
    requests_are(out71,std::uint8_t{71});
    require(out71.state.phase==Phase::goal_celebration_pending &&
        out71.state.recovery->special_owner_flags==0 &&
        out71.state.current.field.roster[20].stamina==0x1200 &&
        out71.state.scheduling->special_flags==0 &&
        out71.state.current.field.teams[1].defense_tactic==0 &&
        out71.state.score->right_goals==static_cast<std::uint8_t>(goals_before+1u) &&
        out71.state.experience->totals==xp_before,
        "Direct script13 044C/owner20 branch did not match 1A:8955 script71 semantics");
    (void)codecs_and_constructor(out71.state);
}
void keeper_outlet_offgrid_penalty_duration_accepted() {
    const auto c = result_content();
    const auto src = result_source(0, 3);
    for (const std::uint8_t keeper_x : {std::uint8_t{2}, std::uint8_t{252}}) {
        auto caught = acknowledge_classic_direct_keeper_result(src, c, observed_for(src)).state;
        require(caught.phase == Phase::keeper_possession && caught.current.field.side == 11,
            "Direct keeper result 3 did not reach away keeper possession");
        caught.current.field.keepers[1].penalty_duration = keeper_x;
        const auto outlet = prepare_session_keeper_outlet(caught, std::uint8_t{132});
        require(outlet.state.phase == Phase::keeper_outlet_pending &&
            outlet.state.current.field.ball_x == keeper_x &&
            outlet.state.current.field.ball_y == 132 &&
            outlet.state.current.field.ball_cell == 255,
            "Direct keeper outlet with off-grid penalty_duration failed keeper_outlet_pending");
        validate_classic_direct_keeper_result(outlet.state);
        (void)codecs_and_constructor(outlet.state);
        auto bad_y = outlet.state;
        bad_y.current.field.ball_y = 79;
        rejects([&]{validate_classic_direct_keeper_result(bad_y);});
    }
}
}
int main() {
    const std::pair<const char*,void(*)()> tests[]{
        {"dispatch0_4",all_five_results_apply_only_their_actual_reward_stun_and_handoff},
        {"conditional_read",effect_entry_is_not_an_unconditional_random_read},
        {"effect_target",single_effect_targets_the_old_alias_before_owner_transfer_and_clamps_once},
        {"P_XP_order",final_p_precedes_xp_and_the_postscript_pair_is_a_distinct_numeric_sample},
        {"penalty_byte",result1_penalty_is_byte_addition_without_a_power_loss_debit},
        {"shot_U",shot_u_result_and_reset616_do_not_overwrite_archived_comparison},
        {"dribble_Z",dribble_z_classifies_before13_without_a616_reset_or_second_contact_effect},
        {"script12_goal",script12_selects_real_field_aliases_before_the_new_scorer_goal_reward},
        {"script13_routes",script13_normal_results_score_once_or_reach_the_real8BDF_boundary},
        {"goal_byte",goal_score_wrap_and_p_aliases_preserve_the_observed_order},
        {"saved_owners",independently_declared_boundaries_keep_partial_history_and_unique_known_aliases},
        {"owner_rejects",classifier_excludes_legacy_and_rejects_active_adapters_without_reinterpreting_history},
        {"dependencies",consumed_content_is_required_only_by_its_actual_result_branch},
        {"atomic_replay",missing_observations_and_replays_are_atomic_and_cannot_repeat_effect_or_rewards},
        {"followup_atomic",followup_observations_reject_unused_effects_and_wrong_saved_stages_atomically},
        {"script71_0625",retained_0625_and_owner20_script71},
        {"keeper_outlet_offgrid_x",keeper_outlet_offgrid_penalty_duration_accepted}
    };
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<test.first<<": PASS\n";}
        catch(const std::exception& e){++failed;std::cerr<<test.first<<": FAIL: "<<e.what()<<'\n';}
    return failed?1:0;
}
