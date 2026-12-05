#include "captain/classic_lifecycle.hpp"
#include "captain/match_runtime.hpp"
#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {
using namespace captain;
using Stage=ClassicMatchLifecycleStage;
void require(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
std::string bytes(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
std::string bytes(const MatchRuntimeState& s) {
    std::ostringstream out(std::ios::binary);write_match_save(out,s,MatchContentIdentity{{31}});return out.str();
}
PhaseSessionState reload(const PhaseSessionState& s) {
    const auto raw=bytes(s);std::istringstream in(raw,std::ios::binary);auto result=load_phase_session(in);
    require(bytes(result)==raw,"Standalone period reload changed bytes");return result;
}
MatchRuntimeState reload(const MatchRuntimeState& s) {
    const auto raw=bytes(s);std::istringstream in(raw,std::ios::binary);auto result=load_match_save(in,MatchContentIdentity{{31}});
    require(bytes(result)==raw,"Runtime period reload changed bytes");return result;
}
PhaseSessionState fixture(std::uint8_t period=0) {
    PhaseSessionState s{};s.phase=FieldSessionPhase::observed_period_dispatch;
    s.current.clock={0,1,128,0,0};auto& f=s.current.field;
    f.side=11;f.ball_owner=17;f.ball_x=61;f.ball_y=158;f.ball_cell=117;f.elapsed=2;f.movement_region=129;
    f.keepers[0]={23,24,25,6};f.motion[0]={2048,4096,19,2};
    for(unsigned id=0;id<=10;++id)f.roster[id]={1,0,200};
    f.roster[0]={1,0,170};f.roster[2]={32,0,200};
    s.score=MatchScoreContext{2,2,0};s.experience=ExperienceState{};s.experience->totals[10]=0x78;
    s.action=ActionContext{5,2,7,4,3,2,8,12};s.recovery=RecoveryContext{5,7,8,1,0,9};
    s.control=ControlContext{4,0,7,37,0x8978,0,0};s.scheduling=SchedulingContext{4,1,0,{}};
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=period;
    s.lifecycle->opening44f=std::uint8_t{11};s.lifecycle->opponent2b=std::uint8_t{3};
    validate_phase_session(s);return s;
}
ClassicPeriodSessionInput context(std::uint8_t period) {
    ClassicPeriodSessionInput value{};value.finished_period=static_cast<ClassicMatchPeriod>(period);
    value.original={0,3,11,{}};value.kickoff_display_travel=std::uint16_t{0};return value;
}
MatchContent content() {
    MatchContent c{};c.data=ShotContent{};c.data->field_players.skills.resize(1);
    c.data->goalkeepers.skills.resize(1);c.data->world_step=WorldStepContent{};
    c.data->world_step->stamina_curve.fill(400);return c;
}
PeriodSessionResult standalone(const PhaseSessionState& s,const ClassicPeriodSessionInput& input) {
    const auto c=content();return transition_classic_period_session(s,ClassicPeriodEvent::presentation_complete,
        input,c.data->field_players,c.data->goalkeepers,&*c.data->world_step);
}
MatchRuntimeState advance(const MatchRuntimeState& s,const MatchContent& c,bool acknowledge=true) {
    const auto result=step_match(s,client_input(s,0,0,acknowledge),c);
    if(result.unsupported)throw std::runtime_error(std::string("Valid saved period stopped at ")+
        std::to_string(static_cast<unsigned>(s.session.phase))+": "+capability_name(*result.unsupported)+" "+result.diagnostic);
    require(result.state.last_sequence==s.last_sequence+1,"Period step did not consume sequence");
    return reload(result.state);
}
void dispatcher_binds_source_before_stamina_and_does_not_repeat_it() {
    const auto s=fixture();const auto before=bytes(s);const auto c=context(0);
    const auto recovered=standalone(s,c).state;
    require(recovered.lifecycle && recovered.lifecycle->stage==Stage::interval && recovered.lifecycle->period27==1 &&
        recovered.lifecycle->dispatch && recovered.lifecycle->dispatch->finished_period27==0 &&
        recovered.current.field.roster[1].stamina==250,"Dispatcher did not bind old source before actual halftime recovery");
    const auto restart=standalone(reload(recovered),c).state;
    require(restart.lifecycle && restart.lifecycle->period27==1 && restart.current.field.roster[1].stamina==250,
        "Interval reset lost provenance or awarded stamina again");
    const auto kicked=standalone(reload(restart),c).state;
    require(kicked.lifecycle && kicked.lifecycle->stage==Stage::timed_match && kicked.lifecycle->period27==1 &&
        kicked.lifecycle->opening44f==11 && !kicked.lifecycle->dispatch && kicked.current.field.side==0 &&
        kicked.current.field.roster[1].stamina==250,"Actual kickoff did not retire consumed source exactly once");
    require(bytes(s)==before,"Valid standalone period changed caller state");
}
void interval_preserves_unwritten_special_aliases_and_clears_the_actual_cursor() {
    auto s=fixture();s.special_move_context=SpecialMoveSessionContext{};auto& special=*s.special_move_context;
    special.story_stage2b=std::uint8_t{3};special.flags448=std::uint8_t{0xa1};special.cursor622=std::uint8_t{0xc3};
    special.defense_effect445=std::uint8_t{0xa7};special.defense_subtype43e=std::uint8_t{0x8d};
    special.move_cost43f=std::uint16_t{0xbeef};special.prepared_strength32=std::uint16_t{0x6d55};
    const auto recovered=standalone(reload(s),context(0)).state;
    require(recovered.special_move_context && !recovered.special_move_context->prepared_strength32,
        "Stamina loader retained numeric knowledge after repurposing32");
    const auto restarted=standalone(reload(recovered),context(0)).state;
    require(restarted.special_move_context && restarted.special_move_context->story_stage2b==3 &&
        restarted.special_move_context->flags448==0xa1 && restarted.special_move_context->cursor622==0 &&
        restarted.special_move_context->defense_effect445==0xa7 && restarted.special_move_context->defense_subtype43e==0x8d &&
        restarted.special_move_context->move_cost43f==0xbeef && !restarted.special_move_context->menu &&
        restarted.recovery->game_mode==s.recovery->game_mode && restarted.action->move_flags==s.action->move_flags,
        "Interval fabricated writes or lost unchanged special aliases");
    auto skipped=fixture(2);skipped.special_move_context=SpecialMoveSessionContext{};
    skipped.special_move_context->prepared_strength32=std::uint16_t{0x6d55};
    const auto no_stamina=standalone(skipped,context(2)).state;
    require(no_stamina.special_move_context->prepared_strength32==0x6d55 &&
        no_stamina.current.field.roster[1].stamina==200,"No-stamina route invented a32 write or recovery");
}
void runtime_resumes_saved_source_with_strict_operation_observations() {
    auto s=std::make_unique<MatchRuntimeState>();s->session=fixture();s->ball_fraction=MatchBallFraction{17,211};
    auto c=std::make_unique<MatchContent>(content());*s=advance(*s,*c);require(s->session.lifecycle->period27==1,"Runtime required redundant raw period context");
    *s=advance(*s,*c);require(s->ball_fraction && !s->ball_fraction->x && !s->ball_fraction->y && s->session.phase==FieldSessionPhase::observed_interval_restart,
        "Runtime reset did not clear consumed outer field adapters");
    const auto before=bytes(*s);const auto missing=std::make_unique<MatchStepResult>(step_match(*s,client_input(*s,0,0,true),*c));
    require(missing->unsupported && bytes(missing->state)==before && bytes(*s)==before,
        "Strict interval guessed absent travel or mutated source");
    c->period_observation=ClassicLifecyclePeriodObservation{};c->period_observation->kickoff_display_travel=std::uint16_t{0};
    *s=advance(*s,*c);require(s->session.phase==FieldSessionPhase::goal_kickoff_pending &&
        s->session.control->travel_accumulator==0 && s->session.lifecycle->opening44f==11 &&
        s->session.lifecycle->stage==Stage::timed_match && s->demo_rng==0,
        "Known zero travel or opening side was lost through runtime continuation");
}
void runtime_rejects_conflicts_and_duplicate_sequences_atomically() {
    auto s=std::make_unique<MatchRuntimeState>();s->session=fixture(1);const auto raw=bytes(*s);
    auto c=std::make_unique<MatchContent>(content());
    c->period_transition=context(0);
    const auto rejected=std::make_unique<MatchStepResult>(step_match(*s,client_input(*s,0,0,true),*c));
    require(rejected->unsupported && bytes(rejected->state)==raw && bytes(*s)==raw,
        "Conflicting supplied period overwrote saved27");
    c->period_transition.reset();const auto recovered=std::make_unique<MatchRuntimeState>(advance(*s,*c));
    auto duplicate=client_input(*recovered,0,0,true);duplicate.sequence=recovered->last_sequence;
    const auto replay=std::make_unique<MatchStepResult>(step_match(*recovered,duplicate,*c));
    require(replay->unsupported==UnsupportedCapability::input_sequence && bytes(replay->state)==bytes(*recovered),
        "Duplicate interval ACK changed state or repeated stamina");
}
void terminal_routes_keep_raw_period_and_apply_draw_stage_store_once() {
    auto win=fixture(1);win.score->left_goals=3;
    const auto ended=standalone(win,context(1)).state;
    require(ended.lifecycle && ended.lifecycle->stage==Stage::result_pending && ended.lifecycle->period27==1 &&
        ended.lifecycle->dispatch && ended.score->left_goals==3,"Result inferred period from629 or lost score");
    auto pk=fixture(3);const auto penalties=standalone(pk,context(3)).state;
    require(penalties.lifecycle && penalties.lifecycle->stage==Stage::penalties && penalties.lifecycle->period27==4 &&
        penalties.phase==FieldSessionPhase::penalty_shootout_pending && penalties.score->kickoff==0,
        "PK dispatch did not perform original27=4 or rewrote opaque629");
    auto draw=fixture(3);draw.experience->opponent_stage=32;draw.lifecycle->opponent2b=std::uint8_t{35};
    auto dc=context(3);dc.original.stage=32;dc.original.opponent_team=35;
    const auto finished=standalone(draw,dc).state;
    require(finished.experience->opponent_stage==33 && finished.lifecycle->dispatch->stage26==32 &&
        finished.lifecycle->period27==3,"Advance-after-draw lost old source or omitted actual26 increment");
    const auto saved=reload(finished);const auto raw=bytes(saved);bool rejected=false;
    try{(void)standalone(saved,dc);}catch(const std::invalid_argument&){rejected=true;}
    require(rejected && bytes(saved)==raw,"Terminal reload re-entered dispatcher or repeated stage increment");
}
void provisional_interval_timing_is_explicit_and_repeatable() {
    auto s=std::make_unique<MatchRuntimeState>();s->session=fixture();
    s->mode=MatchTimingMode::provisional_demo;s->demo_rng=7654321;
    const auto c=std::make_unique<MatchContent>(content());
    *s=advance(*s,*c);*s=advance(*s,*c);const auto saved=std::make_unique<MatchRuntimeState>(reload(*s));
    const auto first=std::make_unique<MatchRuntimeState>(advance(*s,*c));
    const auto again=std::make_unique<MatchRuntimeState>(advance(*saved,*c));
    require(bytes(*first)==bytes(*again) && first->mode==MatchTimingMode::provisional_demo &&
        first->session.lifecycle->period27==1 && first->demo_rng==s->demo_rng,
        "Native interval presentation changed provenance or consumed unrelated demo RNG");
}
void highest_stage_changes_only_after_the_actual_interval_menu() {
    auto s=std::make_unique<MatchRuntimeState>();
    auto c=std::make_unique<MatchContent>(content());
    auto stopped=std::make_unique<MatchStepResult>();
    for(const bool known:{false,true})for(const std::uint8_t old:std::array<std::uint8_t,4>{0,1,2,255}) {
        *s=MatchRuntimeState{};s->session=fixture();s->session.experience->opponent_stage=1;
        s->session.lifecycle->opponent2b=std::uint8_t{4};
        s->random_memory.bytes[0xe4]=old;s->random_memory.known[0xe4]=known;
        *s=advance(*s,*c);
        require(s->random_memory.bytes[0xe4]==old && s->random_memory.known[0xe4]==known,
            "Dispatcher moved highest-stage marker before actual interval menu");
        *s=advance(*s,*c);const auto expected=known?std::max(old,std::uint8_t{1}):old;
        require(s->random_memory.bytes[0xe4]==expected && s->random_memory.known[0xe4]==known,
            "Post-menu highest-stage store lost byte/max/knownness semantics");
        const auto raw=bytes(*s);*stopped=step_match(*s,client_input(*s,0,0,true),*c);
        require(stopped->unsupported && bytes(stopped->state)==raw,"Rejected missing travel changed highest stage");
    }
}
void saved_period_waits_for_the_host_to_acknowledge_its_panel() {
    auto s=std::make_unique<MatchRuntimeState>();s->session=fixture();
    const auto c=std::make_unique<MatchContent>(content());
    auto stopped=std::make_unique<MatchStepResult>();
    for(unsigned boundary=0;boundary<3;++boundary) {
        require(is_placeholder_presentation_pending(s->session),"Typed period was absent from host render gate");
        const auto neutral=client_input(*s,128,128,false);
        require(neutral.kind==MatchInputKind::tick && !neutral.held && !neutral.pressed,
            "Typed period automatically acknowledged an unrendered panel");
        const auto raw=bytes(*s);*stopped=step_match(*s,neutral,*c);
        require(stopped->unsupported && bytes(stopped->state)==raw,"Unrendered period panel advanced lifecycle");
        if(boundary<2)*s=advance(*s,*c);
    }
}
void stamina_retirement_removes_a_context_with_no_remaining_known_bytes() {
    auto s=fixture();s.special_move_context=SpecialMoveSessionContext{};
    s.special_move_context->prepared_strength32=std::uint16_t{0x6d55};
    validate_phase_session(s);const auto recovered=standalone(reload(s),context(0)).state;
    require(!recovered.special_move_context,"Last retired special observation left an empty context");
    const auto restarted=standalone(reload(recovered),context(0)).state;
    require(restarted.special_move_context && restarted.special_move_context->cursor622==0,
        "Actual interval clear did not establish its new cursor observation");
}
void header_stat_callback_retires_only_its_consumed_numeric_role() {
    for(const bool away:{false,true}) {
        auto s=fixture(2);auto c=context(2);
        if(away){s.lifecycle->opening44f=std::uint8_t{0};c.original.opening_kickoff_side=0;}
        s.special_move_context=SpecialMoveSessionContext{};
        s.special_move_context->prepared_strength32=std::uint16_t{0x6d55};
        s=standalone(s,c).state;s=standalone(reload(s),c).state;
        require(s.special_move_context->prepared_strength32==0x6d55,
            "No-stamina path retired32 before its actual header callback");
        if(away) {
            const auto kicked=standalone(reload(s),c).state;
            require(!kicked.special_move_context->prepared_strength32,
                "Away header stat loader retained the previous numeric32 role");
        }else {
            const auto raw=bytes(s);bool rejected=false;
            try{(void)standalone(s,c);}catch(const std::invalid_argument&){rejected=true;}
            require(rejected && bytes(s)==raw,"Home header inferred original held1C from an ACK");
            for(const std::uint8_t held:std::array<std::uint8_t,3>{0,160,161}) {
                c.kickoff_field_task_held1c=held;const auto kicked=standalone(reload(s),c).state;
                require(bool(kicked.special_move_context->prepared_strength32)==!(held&15u),
                    "Header callback ignored the actual held-direction guard");
            }
        }
    }
}
void interval_preserves_campaign_reserves_and_known_zero_health_flag() {
    auto s=fixture();s.campaign=ClassicCampaignSessionContext{};
    s.campaign->misugi44d=std::uint8_t{0};s.campaign->reserves=std::array<FieldPlayerState,10>{};
    for(unsigned i=0;i<10;++i)s.campaign->reserves->at(i)={static_cast<std::uint8_t>(i+22),
        static_cast<std::uint8_t>(i+40),static_cast<std::uint16_t>(0x3456+i)};
    const auto original=*s.campaign->reserves;
    for(unsigned boundary=0;boundary<3;++boundary) {
        s=standalone(reload(s),context(0)).state;s=reload(s);
        require(s.campaign && s.campaign->misugi44d==0 && s.campaign->reserves,
            "Ordinary interval dropped a persistent campaign owner");
        for(unsigned i=0;i<10;++i)require(s.campaign->reserves->at(i).type==original[i].type &&
            s.campaign->reserves->at(i).level==original[i].level && s.campaign->reserves->at(i).stamina==original[i].stamina,
            "Interval clear changed a reserve record outside its owned range");
    }
}
void fresh_lifecycle(const char* path) {
    std::ifstream in(path,std::ios::binary);auto c=std::make_unique<MatchContent>(content());c->data=load_shot_content(in);
    require(bool(c->data->classic_progression),"Fresh lifecycle comparison needs explicit V progression data");
    const auto started=std::make_unique<MatchStepResult>(create_first_match(3,*c));
    require(!started->unsupported,"Fresh V factory rejected available content");
    auto s=std::make_unique<MatchRuntimeState>(reload(started->state));
    require(s->session.lifecycle && s->session.lifecycle->stage==Stage::opening_kickoff &&
        s->session.lifecycle->period27==0 && s->session.lifecycle->opponent2b==3 &&
        !s->session.lifecycle->opening44f && s->random_memory.known[0xe4] && s->random_memory.bytes[0xe4]==0,
        "Fresh V factory omitted owning reset observations or guessed opening44F too soon");
    require(s->session.campaign && s->session.campaign->misugi44d==0 && s->session.campaign->reserves,
        "Fresh reset did not establish44D and reserve knowledge");
    for(const auto& player:*s->session.campaign->reserves)require(!player.type && !player.level && !player.stamina,
        "Fresh C667 reserve record retained unexplained data");
    *s=advance(*s,*c,false);
    require(s->session.lifecycle && s->session.lifecycle->stage==Stage::timed_match &&
        s->session.lifecycle->opening44f==0 && s->session.phase==FieldSessionPhase::kickoff_formation_placed,
        "Actual opening side selection did not persist44F at formation entry");
    for(unsigned n=0;n<4;++n)*s=advance(*s,*c);
    require(s->session.phase==FieldSessionPhase::control_ready && s->session.lifecycle->period27==0 &&
        s->session.lifecycle->opening44f==0,"Fresh lifecycle did not continue through actual kickoff operations");
    // A context-absent old pack still constructs its historical save format.
    c->data->classic_progression.reset();const auto legacy=std::make_unique<MatchStepResult>(create_first_match(3,*c));
    require(!legacy->unsupported && !legacy->state.session.lifecycle && !legacy->state.session.campaign && !legacy->state.random_memory.known[0xe4],
        "Old content acquired new lifecycle/reset observations");
}
void interval_kickoff_reaches_control_with_retained_physical_action(const char* path) {
    std::ifstream in(path,std::ios::binary);auto c=std::make_unique<MatchContent>();c->data=load_shot_content(in);
    auto s=std::make_unique<MatchRuntimeState>();s->session=fixture();s->mode=MatchTimingMode::provisional_demo;s->demo_rng=7654321;
    for(unsigned boundary=0;boundary<3;++boundary)*s=advance(*s,*c);
    require(s->session.phase==FieldSessionPhase::goal_kickoff_pending && s->session.action->action==5,
        "Interval did not preserve the actual inactive43B byte before kickoff");
    for(unsigned step=0;step<5;++step)*s=advance(*s,*c);
    require(s->session.phase==FieldSessionPhase::control_ready && s->session.lifecycle &&
        s->session.lifecycle->period27==1 && s->session.lifecycle->opening44f==11 &&
        s->session.action->action==5,"General interval kickoff lost its inactive action or failed to reach control");
    // Controlled DAAA cuts retain these physical aliases through E233/firstE145.
    // They are input observations here, not a claim that the preceding fixture chose PK.
    auto aliases=std::make_unique<MatchRuntimeState>();aliases->session=fixture();aliases->mode=MatchTimingMode::provisional_demo;aliases->demo_rng=7654321;
    for(unsigned boundary=0;boundary<3;++boundary)*aliases=advance(*aliases,*c);
    for(unsigned step=0;step<3;++step)*aliases=advance(*aliases,*c);
    const auto pending_bytes=bytes(*aliases);
    auto step_res=std::make_unique<MatchStepResult>(step_match(*aliases,client_input(*aliases,0,0,false),*c));
    require(step_res->unsupported==UnsupportedCapability::presentation && bytes(step_res->state)==pending_bytes,
        "Saved kickoff display advanced before an explicit host acknowledgement");
    auto strict=std::make_unique<MatchRuntimeState>(*aliases);strict->mode=MatchTimingMode::original_backed;strict->demo_rng=0;strict->random_values_known=false;
    const auto strict_bytes=bytes(*strict);*step_res=step_match(*strict,client_input(*strict,0,0,true),*c);
    require(step_res->unsupported && bytes(step_res->state)==strict_bytes,
        "Strict saved kickoff inferred unobserved display writes");
    auto observed=std::make_unique<MatchContent>(*c);observed->kickoff_observation=ClassicKickoffObservation{};
    observed->kickoff_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{1}};
    *strict=advance(*strict,*observed);const auto control_bytes=bytes(*strict);
    *step_res=step_match(*strict,client_input(*strict,0,0,true),*c);
    require(step_res->unsupported && bytes(step_res->state)==control_bytes,
        "Strict control handoff inferred unobserved script/scheduler writes");
    *strict=advance(*strict,*observed);
    require(strict->session.phase==FieldSessionPhase::control_ready,"Observed strict kickoff did not reach control");
    *aliases=MatchRuntimeState{};aliases->session=fixture();aliases->mode=MatchTimingMode::provisional_demo;aliases->demo_rng=7654321;
    for(unsigned boundary=0;boundary<3;++boundary)*aliases=advance(*aliases,*c);
    aliases->session.action->action=7;aliases->session.recovery->attack_subtype=128;
    aliases->session.keeper_menu_action=std::uint8_t{8};aliases->retained_defense_action=std::uint8_t{8};
    for(unsigned step=0;step<5;++step)*aliases=advance(reload(*aliases),*c);
    require(aliases->session.action->action==7 && aliases->session.recovery->attack_subtype==128 &&
        aliases->session.keeper_menu_action==8 && aliases->retained_defense_action==8,
        "Kickoff normalized physical action aliases instead of retaining their inactive history");
}
MatchContent verified_reset_content() {
    // ROM-free provider patterned after the existing kickoff/fixture tests.
    // The factory/period helpers perform all state writes; no output state or
    // fifth choice is supplied by the test to repair a reset.
    auto c=content();c.data->first_match_lineup=std::array<std::uint8_t,11>{};
    c.data->first_match_lineup->fill(1);
    auto keeper=std::make_shared<AiKeeperContent>();keeper->team_id=3;c.data->ai_keeper_choice=keeper;
    auto kickoff=std::make_shared<RuntimeKickoffContent>();
    kickoff->formation.on_ball.fill(87);kickoff->formation.off_ball.fill(13);
    kickoff->receivers={5,6,7,9,10};c.data->kickoff=kickoff;
    auto progression=std::make_shared<ClassicProgressionContent>();
    for(unsigned i=0;i<64;++i)progression->levels.thresholds[i]=static_cast<std::uint16_t>(i*100u);
    for(auto& row:progression->xp_remaps.source_slots)
        for(unsigned i=0;i<10;++i)row[i]=static_cast<std::uint8_t>(i);
    c.data->classic_progression=progression;
    c.period_observation=ClassicLifecyclePeriodObservation{};
    c.period_observation->kickoff_display_travel=std::uint16_t{0};
    return c;
}
MatchRuntimeState reset_reload_both(MatchRuntimeState s) {
    s.session=reload(s.session);return reload(s);
}
void require_known_zero_hdc(const PhaseSessionState& s,const char* message) {
    require(s.human_defense_choices.has_value(),message);
    require(s.human_defense_choices->actions==std::array<std::uint8_t,5>{} &&
        s.human_defense_choices->subtypes==std::array<std::uint8_t,5>{},
        "Verified scratch reset did not write exactly all ten zero HDC bytes");
}
void fresh_scratch_reset_establishes_full_zero_hdc_through_kickoff() {
    const auto c=std::make_unique<MatchContent>(verified_reset_content());
    const auto created=std::make_unique<MatchStepResult>(create_first_match(3,*c));
    require(!created->unsupported,"Synthetic complete provider was rejected before testing fresh HDC knownness");
    require(created->state.session.lifecycle && created->state.session.phase==FieldSessionPhase::goal_kickoff_pending,
        "Synthetic factory did not reach its real lifecycle reset boundary");
    require_known_zero_hdc(created->state.session,"Fresh CF1F did not establish known full HDC zeros");
    auto s=std::make_unique<MatchRuntimeState>(reset_reload_both(created->state));require_known_zero_hdc(s->session,"Fresh reset codecs lost full HDC");
    for(unsigned step=0;step<5;++step) {
        *s=advance(*s,*c);*s=reset_reload_both(*s);
        require_known_zero_hdc(s->session,"Kickoff operation or codec discarded CF1F-established HDC knowledge");
    }
    require(s->session.phase==FieldSessionPhase::control_ready,"Fresh HDC history did not continue through five kickoff operations");
}
void interval_actual_reset_establishes_hdc_even_from_unknown_input() {
    const auto c=std::make_unique<MatchContent>(verified_reset_content());
    auto s=std::make_unique<MatchRuntimeState>();s->session=fixture();
    s->mode=MatchTimingMode::provisional_demo;s->demo_rng=7654321;
    require(!s->session.human_defense_choices,"Unknown interval fixture invented input HDC values");
    *s=reset_reload_both(*s);require(!s->session.human_defense_choices,"Loading absent pre-reset HDC fabricated zeros");
    *s=advance(*s,*c);*s=reset_reload_both(*s);
    require(!s->session.human_defense_choices,"Period dispatch/stamina established HDC before actual CF1F");
    *s=advance(*s,*c);
    require(s->session.phase==FieldSessionPhase::observed_interval_restart,
        "Interval test did not cross actual scratch reset before its header");
    require_known_zero_hdc(s->session,"Actual interval CF1F did not establish known full HDC zeros");
    *s=reset_reload_both(*s);require_known_zero_hdc(s->session,"Interval reset codecs lost its ten known zero bytes");
    *s=advance(*s,*c);*s=reset_reload_both(*s);
    require(s->session.phase==FieldSessionPhase::goal_kickoff_pending,"Interval header did not reach actual kickoff entry");
    require_known_zero_hdc(s->session,"Interval header discarded freshly reset HDC knowledge");
    for(unsigned step=0;step<5;++step) {
        *s=advance(*s,*c);*s=reset_reload_both(*s);
        require_known_zero_hdc(s->session,"Interval kickoff/control failed to retain reset HDC through both codecs");
    }
    require(s->session.phase==FieldSessionPhase::control_ready && s->session.lifecycle->period27==1,
        "Known interval HDC did not reach the next period's control boundary");
}
void loaded_hdc_absence_is_not_a_reset_observation() {
    const auto c=std::make_unique<MatchContent>(verified_reset_content());
    const auto created=std::make_unique<MatchStepResult>(create_first_match(3,*c));
    require(!created->unsupported,"Synthetic provider cannot construct the old-save absence fixture");
    auto old=std::make_unique<MatchRuntimeState>(created->state);
    // Model an older loaded save whose physical HDC bytes were unrepresented.
    // DAE9/formation/display/control do not repeat CF1F or establish them.
    old->session.human_defense_choices.reset();validate_phase_session(old->session);
    *old=reset_reload_both(*old);require(!old->session.human_defense_choices,"Old absent HDC became known during load");
    for(unsigned step=0;step<5;++step) {
        *old=advance(*old,*c);*old=reset_reload_both(*old);
        require(!old->session.human_defense_choices,"Nonreset kickoff invented a full HDC value for an older save");
    }
    require(old->session.phase==FieldSessionPhase::control_ready,"Absent old-save history prevented an unrelated valid kickoff");
}
}
int main(int argc,char** argv) {
    if(argc==3 && std::string(argv[1])=="--period-kickoff")try {
        interval_kickoff_reaches_control_with_retained_physical_action(argv[2]);std::cout<<"PASS period_kickoff\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL period_kickoff: "<<e.what()<<'\n';return 1;}
    if(argc==3 && std::string(argv[1])=="--fresh-lifecycle")try {
        fresh_lifecycle(argv[2]);std::cout<<"PASS fresh_lifecycle\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL fresh_lifecycle: "<<e.what()<<'\n';return 1;}
    if(argc!=1)return 2;
    const std::pair<const char*,void(*)()> tests[]={
        {"dispatch",dispatcher_binds_source_before_stamina_and_does_not_repeat_it},
        {"aliases",interval_preserves_unwritten_special_aliases_and_clears_the_actual_cursor},
        {"runtime_resume",runtime_resumes_saved_source_with_strict_operation_observations},
        {"runtime_atomic",runtime_rejects_conflicts_and_duplicate_sequences_atomically},
        {"terminal",terminal_routes_keep_raw_period_and_apply_draw_stage_store_once},
        {"demo",provisional_interval_timing_is_explicit_and_repeatable},
        {"highest_stage",highest_stage_changes_only_after_the_actual_interval_menu},
        {"host_ack",saved_period_waits_for_the_host_to_acknowledge_its_panel},
        {"last_alias",stamina_retirement_removes_a_context_with_no_remaining_known_bytes},
        {"header_callback",header_stat_callback_retires_only_its_consumed_numeric_role},
        {"campaign_carry",interval_preserves_campaign_reserves_and_known_zero_health_flag},
        {"fresh_hdc_reset",fresh_scratch_reset_establishes_full_zero_hdc_through_kickoff},
        {"interval_hdc_reset",interval_actual_reset_establishes_hdc_even_from_unknown_input},
        {"loaded_hdc_absence",loaded_hdc_absence_is_not_a_reset_observation}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
