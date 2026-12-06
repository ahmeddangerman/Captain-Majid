#include "captain/classic_fixture_content.hpp"
#include "captain/classic_match_completion.hpp"
#include "captain/defender_selection.hpp"
#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
using Stage=ClassicCompletedMatchStage;
void require(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
std::string bytes(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();
}
std::string bytes(const MatchRuntimeState& s) {
    std::ostringstream out(std::ios::binary);write_match_save(out,s,MatchContentIdentity{{31}});return out.str();
}
MatchRuntimeState reload(MatchRuntimeState s) {
    const auto inner=bytes(s.session);std::istringstream session(inner,std::ios::binary);
    s.session=load_phase_session(session);require(bytes(s.session)==inner,"Completion changed through CMJSESSION");
    const auto outer=bytes(s);std::istringstream match(outer,std::ios::binary);
    auto out=load_match_save(match,MatchContentIdentity{{31}});
    require(bytes(out)==outer && bytes(out.session)==inner,"Completion changed through CMJMATCH");return out;
}
MatchRuntimeState source(std::uint8_t stage=0,std::uint8_t period=1,std::uint8_t home=3,std::uint8_t away=1,
    std::optional<std::uint8_t> current={}) {
    MatchRuntimeState m{};auto& s=m.session;s.phase=FieldSessionPhase::match_result_pending;
    auto& f=s.current.field;f.side=0;f.ball_owner=1;f.ball_x=108;f.ball_y=120;
    f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
    for(unsigned id=0;id<22;++id)f.roster[id]={4,20,static_cast<std::uint16_t>(0x7701u+id)};
    s.action=ActionContext{};s.recovery=RecoveryContext{};s.control=ControlContext{};s.scheduling=SchedulingContext{};
    s.score=MatchScoreContext{home,away,199};s.experience=ExperienceState{};
    s.experience->opponent_stage=current.value_or(stage);
    for(unsigned i=0;i<10;++i)s.experience->totals[i]=static_cast<std::uint16_t>(100+10*i);
    s.experience->totals[1]=65500;s.experience->totals[10]=0x00a5;
    s.lifecycle=ClassicMatchLifecycleContext{};auto& life=*s.lifecycle;
    life.stage=ClassicMatchLifecycleStage::result_pending;life.period27=period;
    life.opening44f=std::uint8_t{0};life.opponent2b=static_cast<std::uint8_t>(stage+3u);
    life.dispatch=ClassicPeriodDispatchContext{period,stage,*life.opponent2b,0,{home,away}};
    s.campaign=ClassicCampaignSessionContext{};s.campaign->misugi44d=std::uint8_t{0};
    s.campaign->reserves=std::array<FieldPlayerState,10>{};
    for(auto& player:*s.campaign->reserves)player={4,20,0x6621};
    m.ball_fraction=MatchBallFraction{17,211};m.random_memory.known[0xe4]=true;m.random_memory.bytes[0xe4]=stage;
    validate_phase_session(s);return reload(m);
}
struct Fixture {
    std::shared_ptr<ClassicFixtureCatalog> catalog=std::make_shared<ClassicFixtureCatalog>();
    std::shared_ptr<ClassicProgressionContent> progression=std::make_shared<ClassicProgressionContent>();
    std::shared_ptr<ClassicOriginalResultRoutes> routes=std::make_shared<ClassicOriginalResultRoutes>();
    MatchContent c{};
    Fixture() {
        ShotContent d{};catalog->home_seeds.fill(4);
        catalog->home_seeds[11]=0;catalog->home_seeds[23]=1;catalog->home_seeds[45]=2;
        for(unsigned stage=0;stage<34;++stage) {
            catalog->team_records[stage]=std::vector<std::uint8_t>{static_cast<std::uint8_t>(stage%4),0,35,36,37,38,
                160,static_cast<std::uint8_t>(stage%2),static_cast<std::uint8_t>(stage%2),1,
                static_cast<std::uint8_t>(35+stage%2),15};
            routes->loss_destination[stage]=static_cast<std::uint8_t>(stage);
            if(stage==16 || stage==17 || stage==32 || stage==33)progression->campaign_by_stage[stage]=2;
        }
        for(unsigned stage=6;stage<=11;++stage)progression->campaign_by_stage[stage]=1;
        for(unsigned i=0;i<64;++i)progression->levels.thresholds[i]=static_cast<std::uint16_t>(100*i);
        for(auto& row:progression->xp_remaps.source_slots)for(unsigned i=0;i<10;++i)row[i]=static_cast<std::uint8_t>(i);
        d.classic_fixtures=catalog;d.classic_progression=progression;d.classic_result_routes=routes;
        d.field_players.ordinary.fill(0);d.goalkeepers.ordinary.fill(0);
        d.field_players.skills.resize(1);d.goalkeepers.skills.resize(1);
        d.field_players.skills[0].fill(7);d.goalkeepers.skills[0].fill(5);
        d.field_players.alternate.resize(221);d.goalkeepers.alternate.resize(221);
        d.field_players.generic_slot_offsets.fill(3);d.goalkeepers.generic_slot_offsets.fill(3);
        d.field_players.generic_slot_offsets[0]=2;d.goalkeepers.generic_slot_offsets[0]=2;
        d.field_players.team_types=*catalog->team_records[0];d.goalkeepers.team_types=d.field_players.team_types;
        d.world_step=WorldStepContent{};
        for(unsigned i=0;i<96;++i)d.world_step->stamina_curve[i]=static_cast<std::uint16_t>(1000+10*i);
        d.experience=ExperienceContent{};d.experience->campaign_offsets={0,10,20};
        d.experience->player_mappings.fill(0);d.experience->stage_bases.fill(800);
        d.experience->stage_bases[1]=1200;d.experience->stage_bases[22]=400;
        d.experience->stage_bases[32]=600;d.experience->stage_bases[33]=1000;
        d.ai_keeper_choice=std::make_shared<AiKeeperContent>();d.ai_field_choice=AiFieldChoiceContent{};
        d.ai_field_choice->rows.resize(1);d.ai_area_choice=AiAreaChoiceContent{};
        auto restart=std::make_shared<ClassicFixtureRestartRows>();
        for(auto& row:restart->action_rows)row.fill(0x11);
        restart->action_rows[1].fill(0x22);
        for(auto& row:restart->recipient_rows)row.fill(0x14);
        d.classic_fixture_restarts=restart;
        d.boundary_restart=BoundaryRestartContent{};d.boundary_restart->throw_in_takers.fill(1);
        for(auto& row:d.boundary_restart->taker_navigation)row.fill(1);
        d.selected_classic_stage=std::uint8_t{0};c.data=std::move(d);
        // Declared operation-local header acknowledgement, not inferred host travel.
        c.period_observation=ClassicLifecyclePeriodObservation{};
        c.period_observation->kickoff_display_travel=std::uint16_t{0};
    }
};
MatchRuntimeState step(const MatchRuntimeState& input,const MatchContent& c,bool acknowledge) {
    const auto intent=client_input(input,0,0,acknowledge);
    const auto result=step_match(input,intent,c);
    if(result.unsupported)throw std::runtime_error(std::string("Completion operation rejected: ")+
        capability_name(*result.unsupported)+" "+result.diagnostic);
    require(result.state.last_sequence==input.last_sequence+1,"Completion did not consume exactly one input");
    return reload(result.state);
}
MatchRuntimeState summary(const MatchRuntimeState& input,const MatchContent& c) {
    const auto before=bytes(input);const auto intent=client_input(input,0,0,false);
    require(intent.kind==MatchInputKind::tick,"Initial completion neutral input was not a tick");
    auto out=step(input,c,false);
    require(out.session.campaign && out.session.campaign->last_result &&
        out.session.campaign->last_result->stage==Stage::summary,"Neutral tick did not create immutable result summary");
    require(out.session.score->left_goals==input.session.score->left_goals &&
        out.session.score->right_goals==input.session.score->right_goals &&
        out.session.experience->totals==input.session.experience->totals && bytes(input)==before,
        "Summary tick committed rewards or mutated source");return out;
}
MatchRuntimeState commit(const MatchRuntimeState& input,const MatchContent& c) {
    const auto event=client_input(input,0,0,true);
    require(event.kind==MatchInputKind::presentation_complete,"Pending result did not map real ACK intent");
    return step(input,c,true);
}
void rejected_ack_is_atomic(const MatchRuntimeState& s,const MatchContent& c) {
    const auto before=bytes(s);const auto result=step_match(s,client_input(s,0,0,true),c);
    require(result.unsupported && bytes(result.state)==before && bytes(s)==before,
        "Unsupported result transaction partially wrote XP, sequence, RNG or owners");
    (void)reload(s);
}
void no_stale_field_owners(const MatchRuntimeState& s) {
    require(!s.session.original_penalty && !s.session.human_defense_choices &&
        !s.session.area_defense && !s.session.area_contact && !s.session.ball_trajectory && !s.session.keeper_decision &&
        s.pass_stage==MatchPassStage::none && !s.pass_target && !s.pass_trajectory && !s.pass_cell &&
        !s.defense_menu && !s.target_chooser && s.flight_defenders.empty() && s.processed_flight_defenders.empty() &&
        !s.keeper_outlet_recipient && !s.action5_projection,"Result cleanup retained stale field or PK adapters");
    // This optional represents physical043D, not an active logical keeper menu.
    // v62's new-fixture reset leaves it unchanged; outer knownness must agree.
    require(!s.session.keeper_menu_action || s.retained_defense_action==s.session.keeper_menu_action,
        "Retained inactive043D disagrees between the session and outer runtime");
}
void win_and_summary_are_once_only() {
    auto f=std::make_unique<Fixture>();const auto input=std::make_unique<MatchRuntimeState>(source());
    const auto pending=std::make_unique<MatchRuntimeState>(summary(*input,f->c));
    require(pending->session.score->kickoff==199 && pending->session.campaign->last_result->goals==
        std::array<std::uint8_t,2>{3,1},"Summary replaced opaque629 or completed goals");
    const auto out=std::make_unique<MatchRuntimeState>(commit(*pending,f->c));const auto& s=out->session;
    require(s.phase==FieldSessionPhase::goal_kickoff_pending && s.lifecycle->period27==0 &&
        s.experience->opponent_stage==1 && !s.score->left_goals && !s.score->right_goals &&
        s.campaign->last_result->stage==Stage::continued && s.campaign->last_result->resumed_stage26==1 &&
        s.campaign->last_result->awarded_base==800,"Win did not atomically continue to fixture1");
    for(unsigned i=0;i<10;++i)require(s.experience->totals[i]==std::min<unsigned>(65535,input->session.experience->totals[i]+800u),
        "Win awarded new-stage amount, truncated a word or repeated the award");
    require(s.current.field.roster[1].level==9 && s.current.field.roster[1].stamina==1160 &&
        s.current.field.roster[0].stamina==1140,"Level decreases did not precede restored stamina");
    require(s.current.field.roster[11].stamina==0x7700 && s.current.field.roster[11].level==20,
        "Next fixture restored away stamina/high-byte or level");
    require(f->c.data->selected_classic_stage==0 && f->c.data->field_players.team_types==*f->catalog->team_records[0],
        "Completion mutated its source provider while selecting the next fixture");
    no_stale_field_owners(*out);
    require(s.physical_ball_distance62b==std::uint8_t{0},
        "CF32 new-fixture transition did not clear physical 062B");
    const auto duplicate=std::make_unique<MatchStepResult>(step_match(*out,MatchInput{MatchInputKind::presentation_complete,out->last_sequence+1},f->c));
    require(duplicate->unsupported && bytes(duplicate->state)==bytes(*out),
        "Duplicate result ACK repeated continuation after leaving the result owner");
    (void)reload(duplicate->state);
    auto missing=std::make_unique<MatchContent>(f->c);missing->data->classic_fixture_restarts.reset();rejected_ack_is_atomic(*pending,*missing);
}
void loss_and_regulation_draw_use_the_owning_loss_route() {
    auto f=std::make_unique<Fixture>();
    auto initial=std::make_unique<MatchRuntimeState>();
    auto out=std::make_unique<MatchRuntimeState>();
    for(const bool tied:{false,true}) {
        *f=Fixture{};f->routes->loss_destination[tied?22:0]=1;
        *initial=tied?source(22,1,2,2):source(0,1,1,3);
        *out=commit(summary(*initial,f->c),f->c);
        const auto award=tied?100u:200u;
        require(out->session.experience->opponent_stage==1 && out->session.campaign->last_result->route==ClassicResultRoute::loss_scene &&
            out->session.campaign->last_result->awarded_base==award && out->session.experience->totals[0]==100+award,
            "Loss destination/word-quarter or tied regulation loss route differs");
        no_stale_field_owners(*out);
    }
}
void draw_replay_has_no_award_or_cleanup() {
    auto f=std::make_unique<Fixture>();auto initial=std::make_unique<MatchRuntimeState>(source(6,3,2,2));
    initial->session.experience->campaign=1;*initial=reload(*initial);
    const auto out=std::make_unique<MatchRuntimeState>(commit(summary(*initial,f->c),f->c));
    require(out->session.experience->opponent_stage==6 && out->session.experience->totals[0]==100 &&
        !out->session.campaign->last_result->awarded_base && out->session.campaign->last_result->route==ClassicResultRoute::replay_after_draw &&
        out->session.campaign->misugi44d==0,"Draw replay awarded or advanced campaign");
    no_stale_field_owners(*out);
}
void draw32_does_not_advance_a_second_time() {
    auto f=std::make_unique<Fixture>();auto initial=std::make_unique<MatchRuntimeState>(source(32,3,2,2,std::uint8_t{33}));
    initial->session.experience->campaign=2;*initial=reload(*initial);
    const auto out=std::make_unique<MatchRuntimeState>(commit(summary(*initial,f->c),f->c));
    require(out->session.experience->opponent_stage==33 && out->session.experience->totals[0]==100 &&
        out->session.campaign->last_result->finished_stage26==32 && out->session.campaign->last_result->resumed_stage26==33 &&
        !out->session.campaign->last_result->awarded_base && out->session.campaign->last_result->route==ClassicResultRoute::advance_after_draw,
        "Draw32 repeated its dispatcher stage write or awarded XP");
    no_stale_field_owners(*out);
}
void remove_unconsumed_fixture_providers(MatchContent& c) {
    c.period_observation.reset();c.data->classic_fixtures.reset();c.data->classic_progression.reset();
    c.data->world_step.reset();c.data->ai_keeper_choice.reset();c.data->ai_field_choice.reset();
    c.data->ai_area_choice.reset();c.data->boundary_restart.reset();c.data->classic_fixture_restarts.reset();
}
void ending_keeps_stage_and_awards_only_once() {
    auto f=std::make_unique<Fixture>();
    auto initial=std::make_unique<MatchRuntimeState>();
    auto out=std::make_unique<MatchRuntimeState>();
    auto step_res=std::make_unique<MatchStepResult>();
    for(const auto stage:{32,33}) {
        *f=Fixture{};f->routes->win_event[stage]=7;remove_unconsumed_fixture_providers(f->c);
        *initial=source(static_cast<std::uint8_t>(stage));
        initial->session.experience->campaign=2;initial->session.campaign.reset();
        *initial=reload(*initial);*out=commit(summary(*initial,f->c),f->c);
        const auto reward=stage==32?600u:1000u;
        require(out->session.phase==FieldSessionPhase::match_result_pending && out->session.lifecycle->stage==ClassicMatchLifecycleStage::ending &&
            out->session.lifecycle->period27==5 && out->session.experience->opponent_stage==stage &&
            out->session.experience->totals[0]==100+reward && out->session.campaign->last_result->stage==Stage::ending &&
            !out->session.campaign->last_result->resumed_stage26 && !out->session.campaign->misugi44d &&
            out->session.current.field.roster[1].stamina==initial->session.current.field.roster[1].stamina,
            "Ending performed next-fixture cleanup or lost retained-stage ending facts");
        *step_res=step_match(*out,client_input(*out,0,0,true),f->c);
        require(step_res->state.session.experience->totals==out->session.experience->totals &&
            step_res->state.session.lifecycle->period27==5 && step_res->state.session.campaign->last_result->stage==Stage::ending,
            "Ending ACK re-applied the result transaction");
        if(step_res->unsupported)require(bytes(step_res->state)==bytes(*out),"Rejected ending ACK changed state");
        (void)reload(step_res->state);
        *step_res=step_match(*out,client_input(*out,0,0,false),f->c);
        require(step_res->state.session.experience->totals==out->session.experience->totals,
            "Ending neutral tick repeated XP reward");(void)reload(step_res->state);
    }
}
void cleanup_precedes_stamina_and_reserves_have_distinct_owners() {
    auto f=std::make_unique<Fixture>();auto initial=std::make_unique<MatchRuntimeState>(source(16));
    initial->session.experience->campaign=2;initial->session.campaign->reserves->at(7)={32,20,99};
    *initial=reload(*initial);
    const auto out=std::make_unique<MatchRuntimeState>(commit(summary(*initial,f->c),f->c));
    require(out->session.campaign->misugi44d==1 && out->session.campaign->reserves->at(7).stamina==0 &&
        out->session.current.field.roster[1].stamina==1160,
        "C578 consumed restored stamina instead of old raw32 stamina");
    *f=Fixture{};*initial=source(6);initial->session.experience->campaign=1;*initial=reload(*initial);
    const auto preserved=initial->session.campaign->reserves->at(3);
    *out=commit(summary(*initial,f->c),f->c);
    require(out->session.campaign->reserves->at(3).stamina==preserved.stamina &&
        out->session.campaign->reserves->at(3).level==preserved.level,
        "Campaign1 consumed inactive reserve records during main-roster reset");
}
void missing_consumed_e4_and_late_provider_failure_are_atomic() {
    auto f=std::make_unique<Fixture>();auto initial=std::make_unique<MatchRuntimeState>(source());
    initial->random_memory.known[0xe4]=false;*initial=reload(*initial);
    auto pending=std::make_unique<MatchRuntimeState>(summary(*initial,f->c));rejected_ack_is_atomic(*pending,f->c);
    auto good=std::make_unique<MatchRuntimeState>(summary(source(),f->c));
    auto scratch=std::make_unique<MatchContent>(f->c);scratch->data->classic_fixtures.reset();rejected_ack_is_atomic(*good,*scratch);
    *scratch=f->c;scratch->data->world_step.reset();rejected_ack_is_atomic(*good,*scratch);
    *scratch=f->c;scratch->period_observation.reset();rejected_ack_is_atomic(*good,*scratch);
}
MatchRuntimeState penalty_source(std::uint8_t stage=0) {
    auto m=source(stage);auto& s=m.session;s.lifecycle->stage=ClassicMatchLifecycleStage::penalties;
    s.lifecycle->period27=std::uint8_t{4};s.lifecycle->dispatch=ClassicPeriodDispatchContext{3,stage,
        static_cast<std::uint8_t>(stage+3u),0,{0,0}};
    if(stage>=16)s.experience->campaign=2;
    s.score=MatchScoreContext{3,0,199};s.original_penalty=ClassicOriginalPenaltyContext{};
    auto& pk=*s.original_penalty;pk.stage=ClassicOriginalPenaltyStage::complete;pk.regulation_goals={0,0};pk.goals610={3,0};
    pk.order431={1,2,3,4,5,6,7,8,9,10};pk.order_known_mask=1023;pk.count430=std::uint8_t{0};
    pk.cursor624=std::uint8_t{0};pk.first_side619=std::uint8_t{0};pk.retained_distance62b=std::uint8_t{3};
    s.area_defender_cursor=6;s.control->last_carrier_cell=2;s.area_sequence_result=1;
    s.current.field.side=11;s.current.field.ball_owner=19;s.action->menu_route=5;s.action->action=7;
    s.recovery->attack_subtype=128;
    s.keeper_menu_action=std::uint8_t{7};m.retained_defense_action=std::uint8_t{7};
    s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->move_cost43f=std::uint16_t{40};
    s.special_move_context->prepared_strength32=std::uint16_t{192};s.special_move_context->defense_effect445=std::uint8_t{0};
    s.special_move_context->defense_subtype43e=std::uint8_t{0};validate_phase_session(s);return reload(m);
}
void original_penalty_completion_retires_the_old_domain() {
    auto f=std::make_unique<Fixture>();const auto m=std::make_unique<MatchRuntimeState>(penalty_source());
    const auto out=std::make_unique<MatchRuntimeState>(commit(summary(*m,f->c),f->c));no_stale_field_owners(*out);
    const auto& history=*out->session.campaign->last_result;
    require(history.penalties && history.penalties->counter616==6 && history.penalties->pair617==2 &&
        history.penalties->goals610==std::array<std::uint8_t,2>{3,0} && history.goals==std::array<std::uint8_t,2>{3,0},
        "PK continuation fabricated enhanced kick counts or lost raw shootout facts");
    require(out->session.keeper_menu_action==7 && out->retained_defense_action==7 &&
        out->session.action->action==7 && out->session.recovery->attack_subtype==128,
        "PK retirement erased the unwritten inactive43B/43C/43D history");
    // Stage33's tied extra period actually admits PK; stage32 instead advances
    // a draw and must not be used as an invented PK-ending initializer.
    *f=Fixture{};f->routes->win_event[33]=7;remove_unconsumed_fixture_providers(f->c);
    auto pending=std::make_unique<MatchRuntimeState>(penalty_source(33));pending->session.campaign.reset();*pending=reload(*pending);
    const auto ended=std::make_unique<MatchRuntimeState>(commit(summary(*pending,f->c),f->c));no_stale_field_owners(*ended);
    const auto& completed=*ended->session.campaign->last_result;
    require(ended->session.phase==FieldSessionPhase::match_result_pending && ended->session.lifecycle->period27==5 &&
        ended->session.lifecycle->stage==ClassicMatchLifecycleStage::ending && ended->session.experience->opponent_stage==33 &&
        completed.stage==Stage::ending && completed.penalties && completed.penalties->counter616==6 &&
        completed.penalties->pair617==2 && completed.penalties->goals610==std::array<std::uint8_t,2>{3,0} &&
        completed.goals==std::array<std::uint8_t,2>{3,0} && completed.awarded_base==1000 &&
        ended->session.keeper_menu_action==7 && ended->retained_defense_action==7 &&
        ended->session.action->action==7 && ended->session.recovery->attack_subtype==128,
        "PK ending reinterpreted inactive aliases or lost original raw summary facts");
}
void actual_pack(const char* path) {
    std::ifstream input(path,std::ios::binary);auto c=std::make_unique<MatchContent>();c->data=load_shot_content(input);
    c->period_observation=ClassicLifecyclePeriodObservation{};
    c->period_observation->kickoff_display_travel=std::uint16_t{0};
    require(c->data->classic_fixtures && c->data->classic_progression && c->data->classic_result_routes,
        "Actual completion requires the full explicit W providers");
    c->data=select_classic_fixture_content(*c->data,0);
    auto initial=std::make_unique<MatchRuntimeState>(source());
    const auto out=std::make_unique<MatchRuntimeState>(commit(summary(*initial,*c),*c));
    const auto view=std::make_unique<ShotContent>(select_classic_fixture_content(*c->data,1));
    require(out->session.experience->opponent_stage==1 && out->session.lifecycle->opponent2b==4 &&
        out->session.current.field.teams[1].formation==(view->field_players.team_types[0]&15u) &&
        out->session.current.field.teams[1].defense_tactic==(view->field_players.team_types[0]>>4u),
        "Actual W continuation did not switch to stage1 team view");
    auto expected=std::array<std::uint8_t,11>{};
    for(std::size_t n=9;n+1<view->field_players.team_types.size();n+=2)
        expected[view->field_players.team_types[n]-1]=view->field_players.team_types[n+1];
    for(unsigned id=11;id<22;++id)require(out->session.current.field.roster[id].type==expected[id-11],
        "Actual W named override/generic type differs");
    const auto mapping=c->data->experience->player_mappings[4+c->data->experience->campaign_offsets[out->session.experience->campaign]]&15u;
    require(mapping<10,"Actual W test raw4 unexpectedly consumes scratch XP alias");
    const auto xp=out->session.experience->totals[mapping];unsigned level=0;
    for(unsigned n=1;n<64;++n)if(c->data->classic_progression->levels.thresholds[n]<=xp)level=n;
    require(out->session.current.field.roster[1].type==4 && static_cast<unsigned>(out->session.current.field.roster[1].level)==level,
        "Actual W main type or independent threshold level differs");no_stale_field_owners(*out);
    c->kickoff_observation=ClassicKickoffObservation{};
    c->kickoff_observation->random_e2=std::uint8_t{0};
    auto explicit_stage1=std::make_unique<MatchContent>(*c);explicit_stage1->data=*view;
    const auto tick=client_input(*out,0,0,false);const auto before=bytes(*out);
    const auto from_base=std::make_unique<MatchStepResult>(step_match(*out,tick,*c));
    const auto from_selected=std::make_unique<MatchStepResult>(step_match(*out,tick,*explicit_stage1));
    require(!from_base->unsupported && !from_selected->unsupported,
        "Next actual W kickoff did not accept its explicitE2 and selected fixture");
    require(bytes(from_base->state)==bytes(from_selected->state),
        "Runtime retained the original fixture view after the committed stage transition");
    (void)reload(from_base->state);(void)reload(from_selected->state);
    auto absent=std::make_unique<MatchContent>(*c);auto sparse=std::make_shared<ClassicFixtureCatalog>(*c->data->classic_fixtures);
    sparse->team_records[1].reset();absent->data->classic_fixtures=std::move(sparse);
    require(absent->data->selected_classic_stage==0,"Missing-next-stage fixture did not retain original base view");
    const auto rejected=std::make_unique<MatchStepResult>(step_match(*out,tick,*absent));
    require(rejected->unsupported && *rejected->unsupported==UnsupportedCapability::content &&
        bytes(rejected->state)==before && bytes(*out)==before,
        "Next kickoff ignored absent stage1 content or changed state before rejecting it");
    (void)reload(rejected->state);
    require(c->data->selected_classic_stage==0 && c->data->field_players.team_types==*c->data->classic_fixtures->team_records[0],
        "Ephemeral next-fixture selection mutated the original actual W provider");
}
}
int main(int argc,char** argv) {
    if(argc==3 && std::string(argv[1])=="--actual-w")try {
        actual_pack(argv[2]);std::cout<<"PASS actual_w\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL actual_w: "<<e.what()<<'\n';return 1;}
    if(argc!=1){std::cerr<<"Usage: classic-completion-runtime-tests [--actual-w PACK]\n";return 2;}
    const std::pair<const char*,void(*)()> tests[]={
        {"win_once",win_and_summary_are_once_only},
        {"loss_route",loss_and_regulation_draw_use_the_owning_loss_route},
        {"replay",draw_replay_has_no_award_or_cleanup},
        {"draw32",draw32_does_not_advance_a_second_time},
        {"ending",ending_keeps_stage_and_awards_only_once},
        {"cleanup_stamina",cleanup_precedes_stamina_and_reserves_have_distinct_owners},
        {"atomic",missing_consumed_e4_and_late_provider_failure_are_atomic},
        {"pk_retirement",original_penalty_completion_retires_the_old_domain}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
