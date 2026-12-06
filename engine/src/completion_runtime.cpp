#include "captain/completion_runtime.hpp"
#include "captain/classic_match_completion.hpp"
#include "captain/classic_fixture_content.hpp"
#include "captain/classic_fixture_roster.hpp"
#include "captain/classic_result.hpp"
#include "captain/match_save.hpp"
#include <memory>
#include <stdexcept>
#include <utility>

namespace captain {
namespace {
std::unique_ptr<ShotContent> make_selected_completion_content(const ShotContent& data,std::uint8_t stage) {
    auto selected=std::make_unique<ShotContent>();
    select_classic_fixture_content_into(data,stage,*selected);
    return selected;
}
void step_classic_completion_into(const MatchRuntimeState& input,const MatchInput& event,
    const MatchContent& content,MatchStepResult& result) {
    if(event.sequence<=input.last_sequence){result.unsupported=UnsupportedCapability::input_sequence;return;}
    try {
        validate_match_runtime(input);
        if(!input.session.lifecycle || input.session.phase!=FieldSessionPhase::match_result_pending ||
            event.held || event.pressed || event.action!=MatchAction::none || event.target)
            throw std::invalid_argument("Original completion requires neutral result intent");
        const auto& source=input.session;
        const auto* history=source.campaign && source.campaign->last_result?&*source.campaign->last_result:nullptr;
        if(source.lifecycle->stage==ClassicMatchLifecycleStage::ending ||
            (history && history->stage==ClassicCompletedMatchStage::ending))
            throw std::invalid_argument("Original ending has already committed its result");
        auto next=std::make_unique<MatchRuntimeState>(input);
        if(!history || history->stage==ClassicCompletedMatchStage::continued) {
            if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::presentation;return;}
            next->session=prepare_classic_original_match_summary(source);
        } else {
            if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return;}
            if(!content.data || !content.data->classic_result_routes || !content.data->experience)
                throw std::invalid_argument("Original result requires its immutable award/route providers");
            const auto& data=*content.data;
            const ClassicOriginalCampaignRemapContent unused{};
            const auto rewards=resolve_classic_original_match_rewards(source,*data.classic_result_routes,*data.experience,
                data.classic_progression?data.classic_progression->xp_remaps:unused);
            auto completed=*history;completed.awarded_base=rewards.awarded_base;
            if(rewards.plan.ending) {
                next->session.experience=rewards.experience;
                next->session.campaign->misugi44d=rewards.misugi44d;
                completed.stage=ClassicCompletedMatchStage::ending;
                next->session.campaign->last_result=std::move(completed);
                next->session.original_penalty.reset();
                next->session.lifecycle->dispatch.reset();
                next->session.lifecycle->stage=ClassicMatchLifecycleStage::ending;
                next->session.lifecycle->period27=std::uint8_t{5};
            } else {
                if(!source.action || !source.recovery || !source.control || !source.scheduling)
                    throw std::invalid_argument("New fixture requires retained physical action/control owners");
                if(!data.classic_progression)
                    throw std::invalid_argument("New fixture requires its immutable progression provider");
                auto travel=content.period_observation?content.period_observation->kickoff_display_travel:std::optional<std::uint16_t>{};
                if(!travel && input.mode==MatchTimingMode::provisional_demo)travel=std::uint16_t{0};
                if(!travel)throw std::invalid_argument("Original new-fixture header requires observed display travel");
                const auto selected=make_selected_completion_content(data,rewards.experience.opponent_stage);
                ClassicFixtureRosterState roster{source.current.field,source.campaign->reserves,rewards.experience,
                    rewards.plan.mode446_written.value_or(source.recovery->game_mode),{}};
                const auto highest=input.random_memory.known[0xe4]?
                    std::optional<std::uint8_t>{input.random_memory.bytes[0xe4]}:std::nullopt;
                roster=setup_classic_original_fixture_roster(roster,*selected,highest);
                roster=apply_classic_original_fixture_levels(roster,*selected);
                roster=restore_classic_original_fixture_stamina(roster,*selected,rewards.misugi44d);
                auto session=std::make_unique<PhaseSessionState>();
                session->current=source.current;
                session->current.field=reset_classic_interval_field_scratch(roster.field);
                for(auto& player:session->current.field.motion)player.status=0;
                for(auto& keeper:session->current.field.keepers){keeper.penalty=0;keeper.stun=0;}
                const auto team=static_cast<std::uint8_t>(roster.experience.opponent_stage+3u);
                session->current.clock={original_classic_regulation_half_clock(team),0,0,0,0};
                session->experience=roster.experience;session->experience->totals[10]=256;
                session->recovery=source.recovery;session->recovery->game_mode=roster.game_mode;session->recovery->x_jitter_control=0;
                session->action=source.action;session->action->menu_route=0;session->action->cursor=0;
                session->action->flash_counter=0;session->action->auxiliary=0;session->action->power=0;
                session->control=ControlContext{};session->control->travel_accumulator=*travel;
                session->scheduling=source.scheduling;session->scheduling->field_cycle=0;session->scheduling->energy_cycle=0;
                session->scheduling->selected_ids.fill(0);
                session->keeper_menu_action=source.keeper_menu_action; // Inactive physical043D survives the software clear.
                session->area_sequence_result=0;session->saved_ball_flight_flag=0;session->score=MatchScoreContext{};
                session->physical_ball_distance62b=std::uint8_t{0}; // CF32 also clears physical $062B at match entry.
                session->special_move_context=source.special_move_context.value_or(SpecialMoveSessionContext{});
                session->special_move_context->retained_area_counter61a.reset();
                session->special_move_context->story_stage2b=team;session->special_move_context->cursor622=std::uint8_t{0};
                session->special_move_context->prepared_strength32.reset();session->special_move_context->menu.reset();
                session->lifecycle=ClassicMatchLifecycleContext{};
                session->lifecycle->stage=ClassicMatchLifecycleStage::opening_kickoff;
                session->lifecycle->period27=std::uint8_t{0};session->lifecycle->opponent2b=team;
                session->campaign=source.campaign;session->campaign->reserves=std::move(roster.reserves);
                session->campaign->misugi44d=rewards.misugi44d;
                completed.stage=ClassicCompletedMatchStage::continued;completed.resumed_stage26=roster.experience.opponent_stage;
                completed.changed_types=std::move(roster.changed_types);session->campaign->last_result=std::move(completed);
                session->phase=FieldSessionPhase::goal_kickoff_pending;next->session=std::move(*session);
                next->ball_fraction=MatchBallFraction{0,0};next->pass_stage=MatchPassStage::none;next->pass_target.reset();
                next->pass_trajectory.reset();next->pass_cell.reset();next->defense_menu.reset();next->target_chooser.reset();
                next->flight_defenders.clear();next->processed_flight_defenders.clear();next->keeper_outlet_recipient.reset();
                next->action5_projection.reset();next->home_keeper_y.reset();next->home_keeper_y_tracked=false;
                next->native_away_keeper_y.reset();
            }
        }
        next->last_sequence=event.sequence;project_field_random_memory(next->session.current.field,next->random_memory);
        validate_match_runtime(*next);result.state=std::move(*next);
    }catch(const std::invalid_argument& error){result.unsupported=UnsupportedCapability::period_transition;result.diagnostic=error.what();}
}
}
MatchStepResult step_classic_completion_runtime(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
    auto result=std::make_unique<MatchStepResult>();
    result->state=input;
    step_classic_completion_into(input,event,content,*result);
    return std::move(*result);
}
}
