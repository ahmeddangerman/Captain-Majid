#include "captain/phase_session.hpp"
#include "captain/classic_campaign_session.hpp"
#include "captain/classic_kickoff_session.hpp"
#include "captain/classic_field_pass_session.hpp"
#include "captain/classic_area_menu_session.hpp"
#include "captain/classic_home_pass_target_session.hpp"
#include "captain/classic_away_area_menu_session.hpp"
#include "captain/classic_keeper_event_tail.hpp"
#include "captain/classic_keeper_event_recovery.hpp"
#include "captain/classic_area_dribble_session.hpp"
#include "captain/classic_control_history.hpp"
#include "captain/classic_direct_keeper_session.hpp"
#include "captain/classic_direct_keeper_result.hpp"
#include "captain/classic_keeper_control_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/defense_affordability.hpp"
#include "captain/pass_target.hpp"
#include "captain/area_shot_continuation.hpp"
#include "captain/area_shot_terminal.hpp"
#include "captain/keeper_session.hpp"
#include "captain/keeper_outcome_session.hpp"
#include "captain/period_session.hpp"
#include "captain/field_encounter_session.hpp"
#include "captain/home_area_shot_session.hpp"
#include "captain/opponent_area_shot_session.hpp"
#include "captain/special_flight_session.hpp"
#include "captain/classic_original_penalty_session.hpp"
#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>

namespace captain {
namespace {
void validate_lifecycle_context(const PhaseSessionState& state) {
 if(!state.lifecycle)return;
 const auto& c=*state.lifecycle;using Stage=ClassicMatchLifecycleStage;
 if(c.stage>Stage::ending || (!c.period27 && !c.opening44f && !c.opponent2b && !c.dispatch) ||
    (c.period27 && *c.period27>5) || (c.opening44f && *c.opening44f!=0 && *c.opening44f!=11) ||
    (c.opponent2b && (*c.opponent2b<3 || *c.opponent2b>36)))
  throw std::invalid_argument("Invalid lifecycle metadata or empty knowledge context");
 if(c.stage!=Stage::timed_match && !c.period27)
  throw std::invalid_argument("Lifecycle operation needs its known physical period");
 if(c.period27 &&
    ((c.stage==Stage::opening_kickoff && *c.period27!=0) ||
     (c.stage==Stage::timed_match && *c.period27>3) ||
     (c.stage==Stage::interval && (*c.period27<1 || *c.period27>3)) ||
     (c.stage==Stage::penalties && *c.period27!=4) ||
     (c.stage==Stage::result_pending && *c.period27!=1 && *c.period27!=3 && *c.period27!=4) ||
     (c.stage==Stage::ending && *c.period27!=5)))
  throw std::invalid_argument("Lifecycle role contradicts its physical period");
 auto opponent=c.opponent2b;
 if(!opponent && c.dispatch)opponent=c.dispatch->opponent2b;
 if(opponent && state.special_move_context && state.special_move_context->story_stage2b &&
    opponent!=state.special_move_context->story_stage2b)
  throw std::invalid_argument("Lifecycle opponent contradicts its known special-move projection");
 const auto phase=state.phase;
 const unsigned phase_u=static_cast<unsigned>(phase);
 if((phase_u>=111u && phase_u<=112u) || (phase_u>=188u && phase_u<=330u) ||
    (phase_u>=392u && phase_u<=503u) || (phase_u>=518u && phase_u<=520u))
  throw std::invalid_argument("Classic lifecycle state cannot enter legacy-only phases");
 const bool completed_penalties=state.original_penalty &&
  state.original_penalty->stage==ClassicOriginalPenaltyStage::complete && phase==FieldSessionPhase::match_result_pending;
 if((state.original_penalty && c.stage!=Stage::penalties && c.stage!=Stage::result_pending) ||
    (c.stage==Stage::opening_kickoff && phase!=FieldSessionPhase::goal_kickoff_pending) ||
    (c.stage==Stage::timed_match && (phase==FieldSessionPhase::penalty_shootout_pending ||
      phase==FieldSessionPhase::match_result_pending || phase==FieldSessionPhase::observed_interval_stamina ||
      phase==FieldSessionPhase::observed_interval_restart)) ||
    (c.stage==Stage::interval && phase!=FieldSessionPhase::observed_interval_stamina &&
      phase!=FieldSessionPhase::observed_interval_restart) ||
    (c.stage==Stage::penalties && phase!=FieldSessionPhase::penalty_shootout_pending && !completed_penalties) ||
    ((c.stage==Stage::result_pending || c.stage==Stage::ending) && phase!=FieldSessionPhase::match_result_pending) ||
    (c.stage==Stage::ending && state.original_penalty))
  throw std::invalid_argument("Lifecycle role is outside its owning session phase");
 if(!c.dispatch) {
  if(c.stage==Stage::interval)throw std::invalid_argument("Lifecycle interval has no consumed dispatcher source");
  return;
 }
 const auto& d=*c.dispatch;
 if(d.finished_period27>3 || d.stage26>=34 || d.opponent2b<3 || d.opponent2b>36 ||
    (d.opening44f!=0 && d.opening44f!=11) ||
    (c.opening44f && *c.opening44f!=d.opening44f) || (c.opponent2b && *c.opponent2b!=d.opponent2b) ||
    c.stage==Stage::opening_kickoff || c.stage==Stage::timed_match)
  throw std::invalid_argument("Lifecycle dispatcher source contradicts its bound metadata");
 const auto resolution=resolve_original_classic_period_end(static_cast<ClassicMatchPeriod>(d.finished_period27),
  MatchScoreContext{d.goals[0],d.goals[1],0},ClassicOriginalPeriodContext{d.stage26,d.opponent2b,d.opening44f,{}});
 if(c.period27 && *c.period27==4 && resolution.action!=ClassicPeriodActionKind::start_penalty_shootout)
  throw std::invalid_argument("Lifecycle penalty source does not select the original shootout route");
 if((c.stage==Stage::result_pending || c.stage==Stage::ending) &&
    resolution.action!=ClassicPeriodActionKind::finish_match &&
    !(completed_penalties && c.period27==std::optional<std::uint8_t>{std::uint8_t{4}} &&
      resolution.action==ClassicPeriodActionKind::start_penalty_shootout))
  throw std::invalid_argument("Lifecycle result source still requires another period or shootout");
 const auto expected_stage=static_cast<std::uint8_t>(unsigned(d.stage26)+
  ((c.stage==Stage::result_pending || c.stage==Stage::ending) &&
   resolution.result_route==ClassicResultRoute::advance_after_draw?1u:0u));
 if(state.experience && state.experience->opponent_stage!=expected_stage)
  throw std::invalid_argument("Lifecycle dispatcher source contradicts the current stage");
 const auto goals=state.original_penalty?state.original_penalty->regulation_goals:
  state.score?std::array<std::uint8_t,2>{state.score->left_goals,state.score->right_goals}:
   throw std::invalid_argument("Lifecycle dispatcher source has no score owner");
 if(goals!=d.goals)throw std::invalid_argument("Lifecycle dispatcher source contradicts its consumed goals");
 if(c.stage==Stage::interval &&
    (resolution.action!=ClassicPeriodActionKind::start_next_period || !resolution.next_period ||
     *c.period27!=static_cast<std::uint8_t>(*resolution.next_period)))
  throw std::invalid_argument("Lifecycle interval contradicts its consumed period decision");
}
struct ObservedFieldClock {
 std::uint8_t side;
 std::uint8_t owner;
 std::uint8_t x;
 std::uint8_t y;
 std::uint16_t clock;
};
bool matches_field_clock(const FieldPhaseState& f,const MatchClockState& c,
 const ObservedFieldClock& entry) noexcept {
 return f.side==entry.side && f.ball_owner==entry.owner &&
  f.ball_x==entry.x && f.ball_y==entry.y && c.remaining==entry.clock;
}
// Shared boundary predicate for the legacy route1 clock-113 presentation phases.
bool is_route1_pending_presentation_boundary(const PhaseSessionState& state) noexcept {
 static constexpr ObservedFieldClock kRoute1PendingBoundary{11,12,53,132,113};
 const auto& f=state.current.field;
 return matches_field_clock(f,state.current.clock,kRoute1PendingBoundary) &&
  state.action && state.action->action==0 &&
  state.action->menu_route==1 && state.action->power==7 && state.recovery &&
  state.recovery->attack_subtype==1 && state.recovery->ball_variant==1 &&
  state.area_defense && state.area_defense->actions[0]==4 &&
  state.area_defense->actions[1]==3 && state.scheduling &&
  f.selected_defenders==2 && state.scheduling->selected_ids[0]==0 &&
  state.scheduling->selected_ids[1]==2;
}
// Shared predicate for the legacy non-lifecycle captured interval kickoff fixture.
bool is_captured_interval_kickoff_base(const PhaseSessionState& state) noexcept {
 return state.score && state.score->kickoff==1 && state.score->left_goals<=1 &&
  !state.score->right_goals && state.current.clock.remaining==180 &&
  state.current.field.side==11;
}
void validate_restart_context_structure(const BoundaryRestartContext& c) {
 if(static_cast<unsigned>(c.caller)>static_cast<unsigned>(BoundaryRestartCaller::scored_goal) ||
    (c.target_candidates && (c.target_candidates->known_mask&~15u)) ||
    (c.saved_variant44e && *c.saved_variant44e>2))
  throw std::invalid_argument("Invalid restart context caller or physical-byte knownness");
 if(c.foul_formation && (c.caller==BoundaryRestartCaller::field_foul?*c.foul_formation>4:
    c.caller==BoundaryRestartCaller::goal_foul?*c.foul_formation!=5:true))
  throw std::invalid_argument("Foul continuation has an invalid owning formation branch");
}
void validate_restart_numeric_flight(const PhaseSessionState& s,std::uint8_t counter,bool keeper) {
 const auto& f=s.current.field;const auto p=s.phase;
 const bool received=p==FieldSessionPhase::restart_possession_pending || p==FieldSessionPhase::restart_control_entry ||
  p==FieldSessionPhase::restart_area_entry;
 if(!s.area_ai_target || !s.shot_flight || !s.ball_trajectory || s.shot_flight->counter!=counter || s.shot_flight->loose_ball ||
    s.shot_flight->destination!=s.area_ai_target->cell || s.saved_ball_flight_flag!=1 || s.ball_trajectory->flags!=1 ||
    s.ball_trajectory->direction!=s.recovery->x_jitter_control || f.elapsed ||
    (s.ball_trajectory->x>>8)!=f.ball_x || (s.ball_trajectory->y>>8)!=f.ball_y ||
    f.ball_cell!=field_cell_at(f.ball_x,f.ball_y) ||
    (!received && (keeper?f.ball_owner!=f.side:(f.ball_owner<=f.side || f.ball_owner>f.side+10))) ||
    ((p==FieldSessionPhase::restart_flight_ready || p==FieldSessionPhase::restart_flight_callback) && f.ball_cell==s.shot_flight->destination) ||
    (p==FieldSessionPhase::restart_flight_arrival && f.ball_cell!=s.shot_flight->destination) ||
    (received && (f.selected_defenders || (keeper && f.ball_cell!=s.shot_flight->destination) || f.ball_owner!=s.area_ai_target->recipient)))
  throw std::invalid_argument("Restart flight has incoherent physical trajectory or caller bytes");
 if(f.selected_defenders>(f.side==0?5u:4u))throw std::invalid_argument("Fresh restart flight exceeds its actual prefix capacity");
 for(unsigned i=0;i<f.selected_defenders;++i) {
  const auto id=s.scheduling->selected_ids[i];
  if(f.side==0?(id<12 || id>21):(id<1 || id>10))
   throw std::invalid_argument("Fresh restart flight prefix requires opposing field players");
 }
}
void validate_restart_contact(const PhaseSessionState& s) {
 const auto& f=s.current.field;const auto& caller=*s.boundary_restart;const auto p=s.phase;
 const bool corner=caller.caller==BoundaryRestartCaller::corner;
 const bool foul=caller.caller==BoundaryRestartCaller::field_foul;
 const bool shot=s.action && s.action->action==0;
 const auto flight_flag=static_cast<std::uint8_t>(shot?0:1);
 const bool waiting=p==FieldSessionPhase::restart_contact_wait || p==FieldSessionPhase::restart_contact_next;
 const bool stack=p==FieldSessionPhase::restart_contact_prepared || p==FieldSessionPhase::restart_contact_comparison_ready ||
  p==FieldSessionPhase::restart_contact_compared;
 const bool transferred=p==FieldSessionPhase::restart_intercepted_control || p==FieldSessionPhase::restart_area_entry;
 const bool blocked=p==FieldSessionPhase::restart_ball_recovery || (p==FieldSessionPhase::restart_area_entry && s.area_sequence_result==2);
 if((caller.caller!=BoundaryRestartCaller::goal_kick && caller.caller!=BoundaryRestartCaller::keeper_outlet && !corner && !foul) ||
    ((corner || foul)?(!caller.cursor624 || (corner && !caller.raw626)):
     (caller.caller==BoundaryRestartCaller::goal_kick &&
      (caller.cursor624!=std::optional<std::uint8_t>{std::uint8_t{4}} || caller.raw626 || caller.depth627))) ||
    (!shot && s.action->action!=1) || s.saved_ball_flight_flag!=flight_flag ||
    !s.area_ai_target || s.area_ai_target->cell>=240 || s.area_ai_target->cost || !s.shot_flight ||
    s.shot_flight->counter!=(shot?102:corner?77:foul?255:26) || (!shot && s.shot_flight->loose_ball) || s.shot_flight->destination!=s.area_ai_target->cell ||
    !s.ball_trajectory || s.ball_trajectory->flags!=flight_flag || (s.ball_trajectory->x>>8)!=f.ball_x ||
    (s.ball_trajectory->y>>8)!=f.ball_y ||
    (!transferred && ((corner || foul)?(f.ball_owner<=f.side || f.ball_owner>f.side+10):f.ball_owner!=f.side)) ||
    (transferred && (f.ball_owner<=f.side || f.ball_owner>f.side+10)) ||
    bool(caller.saved_variant44e)!=stack || (stack && s.recovery->ball_variant) ||
    (!waiting && !s.area_contact))
  throw std::invalid_argument("Invalid restart-owned flight contact or saved variant");
 if(blocked) {
  if(f.selected_defenders || s.area_sequence_result!=2 || s.area_contact->result!=2)
   throw std::invalid_argument("Blocked restart continuation has no completed result2");
 } else {
  const auto capacity=p==FieldSessionPhase::restart_intercepted_control?(f.side==0?4u:5u):(f.side==0?5u:4u);
  if(!f.selected_defenders || f.selected_defenders>capacity || s.area_defender_cursor>=f.selected_defenders)
   throw std::invalid_argument("Restart contact lost its actual active prefix/cursor");
  for(unsigned i=0;i<f.selected_defenders;++i) {
   const auto id=s.scheduling->selected_ids[i];const auto expected=p==FieldSessionPhase::restart_intercepted_control?f.side:(f.side^11u);
   if(id<=expected || id>expected+10)throw std::invalid_argument("Restart contact selected a non-field or wrong-side defender");
  }
  if(!waiting && s.scheduling->selected_ids[s.area_defender_cursor]!=s.recovery->opposing_player)
   throw std::invalid_argument("Restart contact defender disagrees with its original prefix");
 }
 if(s.area_contact && !waiting) {
  const auto& contact=*s.area_contact;
  if(contact.defense_action!=(shot?0:2) || (contact.defense_subtype&127u) || contact.effect || contact.weakened ||
     contact.defender_power>255 || (!waiting && contact.cursor!=s.area_defender_cursor))
   throw std::invalid_argument("Restart contact has invalid ordinary interception preparation");
  const bool pending=p==FieldSessionPhase::restart_contact_prepared || p==FieldSessionPhase::restart_contact_comparison_ready;
  if(pending?contact.result!=255:(contact.result>3 || (!waiting && contact.result!=s.area_sequence_result)))
   throw std::invalid_argument("Restart comparison result is missing or premature");
 }
 if(p==FieldSessionPhase::restart_intercepted_control &&
    (s.area_sequence_result!=3 || s.recovery->opposing_player!=f.ball_owner))
  throw std::invalid_argument("Restart interception did not transfer to the actual defender");
}
void validate_corner_restart(const PhaseSessionState& s) {
 const auto& f=s.current.field;const auto& c=*s.boundary_restart;const auto p=s.phase;
 const bool taker=p==FieldSessionPhase::restart_taker_poll || p==FieldSessionPhase::restart_formation_ready;
 const bool editor=p>=FieldSessionPhase::restart_editor_opening && p<=FieldSessionPhase::restart_editor_move;
 const bool target=p==FieldSessionPhase::restart_target_opening || p==FieldSessionPhase::restart_target_poll ||
  p==FieldSessionPhase::restart_target_choice;
 const bool returned=p==FieldSessionPhase::restart_area_entry || p==FieldSessionPhase::restart_possession_pending ||
  p==FieldSessionPhase::restart_control_entry;
 const bool prepared=p==FieldSessionPhase::restart_clock_ready || p==FieldSessionPhase::restart_clock_added_time ||
  p==FieldSessionPhase::restart_delivery_ready || p==FieldSessionPhase::restart_delivery_presentation ||
  p==FieldSessionPhase::restart_flight_setup;
 const bool flight=p==FieldSessionPhase::restart_flight_ready || p==FieldSessionPhase::restart_flight_callback ||
  p==FieldSessionPhase::restart_flight_arrival;
 if(!taker && !editor && !target && !prepared && !flight && !returned && p!=FieldSessionPhase::restart_formation_confirm &&
    p!=FieldSessionPhase::restart_action_poll && p!=FieldSessionPhase::restart_attack_prepare && p!=FieldSessionPhase::period_end)
  throw std::invalid_argument("Unsupported corner operation boundary");
 if(f.ball_owner<=f.side || f.ball_owner>f.side+10 ||
    ((!f.side && (taker || editor || p==FieldSessionPhase::restart_formation_confirm)) ?
     (s.action->cursor!=6 && s.action->cursor!=7) :
     (f.side && (s.action->cursor<6 || s.action->cursor>9))) ||
    !c.cursor624 || (c.recipient5fc && *c.recipient5fc>21 && *c.recipient5fc!=255))
  throw std::invalid_argument("Corner requires its actual taker, formation and physical scratch");
 if(taker) {
  const bool first=c.cursor624==std::optional<std::uint8_t>{std::uint8_t{4}};
  const bool returned_cursor=c.raw626 && (*c.cursor624==0 || *c.cursor624==64);
  if((!first && !returned_cursor) ||
     (p==FieldSessionPhase::restart_taker_poll && f.side))
   throw std::invalid_argument("Corner taker stage has premature confirmation scratch");
  return;
 }
 if(!c.raw626 || *c.cursor624>=240 ||
    (p==FieldSessionPhase::restart_formation_confirm && *c.cursor624!=0 && *c.cursor624!=64) ||
    (p==FieldSessionPhase::restart_editor_opening && *c.cursor624!=64))
  throw std::invalid_argument("Corner confirmation lost its saved05FC or actual cursor");
 if(p==FieldSessionPhase::restart_editor_player || p==FieldSessionPhase::restart_editor_move) {
  if(!c.recipient5fc || (s.area_special_cursor!=1 && s.area_special_cursor!=65) ||
     (*c.recipient5fc!=255 && (*c.recipient5fc<1 || *c.recipient5fc>10 || *c.recipient5fc==f.ball_owner)) ||
     (p==FieldSessionPhase::restart_editor_move && (*c.recipient5fc==255 || s.area_defender_cursor>=240)))
   throw std::invalid_argument("Corner editor selection or saved original cell is invalid");
 }
 if(p==FieldSessionPhase::restart_action_poll && (f.side || s.action->menu_route!=4))
  throw std::invalid_argument("Corner action menu requires the actual home route4");
 if(target && (f.side || s.action->action!=1 || s.action->menu_route!=4 ||
    (p!=FieldSessionPhase::restart_target_opening && s.current.clock.ball_mode!=129) ||
    (p==FieldSessionPhase::restart_target_choice && (!c.target_candidates ||
     s.area_special_cursor>=(c.target_candidates->count?c.target_candidates->count:1u)))))
  throw std::invalid_argument("Corner pass target has invalid actual menu or candidate scratch");
 if((prepared || flight || p==FieldSessionPhase::restart_attack_prepare) && s.action->action>1)
  throw std::invalid_argument("Corner delivery requires its actual pass or shot action");
 if(prepared && (s.recovery->attack_subtype&127u) && (!s.lifecycle || s.action->action!=0 || (s.recovery->attack_subtype&63u)>=64))
  throw std::invalid_argument("Corner ordinary delivery has an unsupported special subtype");
 if(p==FieldSessionPhase::restart_flight_setup || flight) {
  if(!s.area_ai_target || s.area_ai_target->cell>=240 || !s.shot_flight ||
     s.shot_flight->destination!=s.area_ai_target->cell ||
     s.shot_flight->counter!=(s.action->action?77:102))
   throw std::invalid_argument("Corner flight lost its actual target, distance or delivery counter");
 }
 if(flight) {
  if(!s.ball_trajectory || s.ball_trajectory->flags!=s.action->action || s.saved_ball_flight_flag!=s.action->action ||
     (s.ball_trajectory->x>>8)!=f.ball_x || (s.ball_trajectory->y>>8)!=f.ball_y || f.elapsed ||
     s.ball_trajectory->direction!=s.recovery->x_jitter_control || f.ball_cell!=field_cell_at(f.ball_x,f.ball_y) ||
     (p==FieldSessionPhase::restart_flight_arrival?f.ball_cell!=s.shot_flight->destination:f.ball_cell==s.shot_flight->destination) ||
     f.selected_defenders>(f.side?4u:5u))
   throw std::invalid_argument("Corner numeric flight disagrees with its represented physical bytes");
  for(unsigned i=0;i<f.selected_defenders;++i) {
   const auto id=s.scheduling->selected_ids[i];const auto opposing=f.side^11u;
   if(id<=opposing || id>opposing+10)throw std::invalid_argument("Corner flight selected a non-opposing field defender");
  }
 }
 if(returned) {
  if(s.action->action!=1 || !c.recipient5fc || !s.area_ai_target ||
     s.area_ai_target->recipient!=c.recipient5fc)
   throw std::invalid_argument("Corner receipt lost its genuine confirmed target");
  validate_restart_numeric_flight(s,77,false);
 }
}
void validate_field_foul_restart(const PhaseSessionState& s) {
 const auto& f=s.current.field;const auto& c=*s.boundary_restart;const auto p=s.phase;
 const bool regional=c.foul_formation.has_value();
 const bool wall=p==FieldSessionPhase::restart_wall_result_pending || p==FieldSessionPhase::restart_wall_result_ready ||
  p==FieldSessionPhase::restart_wall_capture_added_time;
 const bool shot=regional && s.action->action==0;
 const bool wall_return=shot && s.area_contact && !s.area_contact->defense_action &&
  ((s.area_contact->result==2 && (p==FieldSessionPhase::restart_area_entry ||
    p==FieldSessionPhase::restart_possession_pending || p==FieldSessionPhase::restart_control_entry)) ||
   (s.area_contact->result==3 && p==FieldSessionPhase::restart_intercepted_control));
 if(wall_return) {
  if(s.area_contact->result!=s.area_sequence_result || f.ball_owner<=f.side || f.ball_owner>f.side+10 ||
     f.elapsed || f.ball_x<48 || f.ball_x>=208 || f.ball_y<80 || f.ball_y>=176 ||
     (p==FieldSessionPhase::restart_intercepted_control && f.ball_owner!=s.recovery->opposing_player) ||
     (s.ball_trajectory && ((s.ball_trajectory->x>>8)!=f.ball_x || (s.ball_trajectory->y>>8)!=f.ball_y)))
   throw std::invalid_argument("Regional wall recovery/capture lost its actual result or current field owner");
  return;
 }
 const bool taker=p==FieldSessionPhase::restart_taker_poll || p==FieldSessionPhase::restart_formation_ready;
 const bool editor=p>=FieldSessionPhase::restart_editor_opening && p<=FieldSessionPhase::restart_editor_move;
 const bool selection=taker || editor || p==FieldSessionPhase::restart_formation_confirm ||
  p==FieldSessionPhase::restart_action_poll || p==FieldSessionPhase::restart_attack_prepare ||
  p==FieldSessionPhase::restart_foul_style_poll;
 const bool target=p==FieldSessionPhase::restart_target_opening || p==FieldSessionPhase::restart_target_poll ||
  p==FieldSessionPhase::restart_target_choice;
 const bool delivery=p==FieldSessionPhase::restart_foul_attack_pending || p==FieldSessionPhase::restart_clock_ready ||
  p==FieldSessionPhase::restart_clock_added_time || p==FieldSessionPhase::restart_delivery_ready ||
  p==FieldSessionPhase::restart_flight_setup || p==FieldSessionPhase::period_end;
 const bool flight=p==FieldSessionPhase::restart_flight_ready || p==FieldSessionPhase::restart_flight_callback ||
  p==FieldSessionPhase::restart_flight_arrival || p==FieldSessionPhase::restart_area_entry ||
  p==FieldSessionPhase::restart_possession_pending || p==FieldSessionPhase::restart_control_entry;
 if((!target && !delivery && !flight && !wall && !(regional && selection)) || f.ball_owner<=f.side || f.ball_owner>f.side+10 || !c.cursor624 ||
    *c.cursor624>=240 || f.ball_cell>=240)
  throw std::invalid_argument("Invalid field-foul operation or current carrier");
 if(wall) {
  if(!shot || !s.area_contact || s.area_contact->defense_action || s.area_contact->result>3 ||
     s.area_contact->result!=s.area_sequence_result || s.recovery->opposing_player!=s.scheduling->selected_ids[0] ||
     (s.recovery->attack_subtype&127u) ||
     (p==FieldSessionPhase::restart_wall_result_ready &&
      (f.elapsed!=2 || (s.shot_flight && s.shot_flight->counter))) ||
     (p==FieldSessionPhase::restart_wall_capture_added_time &&
      (s.area_sequence_result!=3 || f.elapsed!=4 || s.current.clock.remaining || !s.current.clock.extra_time ||
       s.current.clock.ball_mode || (s.current.clock.script_flags&64u))))
   throw std::invalid_argument("Regional foul wall lost its actual preparation/result or counter/elapsed writes");
  return;
 }
 if(regional && selection) {
  if((p==FieldSessionPhase::restart_taker_poll && f.side) ||
     ((p==FieldSessionPhase::restart_formation_confirm || editor) && !c.raw626) ||
     (p==FieldSessionPhase::restart_formation_confirm && *c.cursor624!=0 && *c.cursor624!=64) ||
     (p==FieldSessionPhase::restart_editor_opening && *c.cursor624!=64) ||
     (p==FieldSessionPhase::restart_action_poll && (f.side || s.action->menu_route!=4)) ||
     (p==FieldSessionPhase::restart_foul_style_poll && s.area_sequence_result!=2 && s.area_sequence_result!=3 &&
      s.area_sequence_result!=66 && s.area_sequence_result!=67))
   throw std::invalid_argument("Regional foul lost its actual taker, confirmation or style scratch");
  if(p==FieldSessionPhase::restart_editor_player || p==FieldSessionPhase::restart_editor_move) {
   if(!c.recipient5fc || (s.area_special_cursor!=1 && s.area_special_cursor!=65) ||
      (*c.recipient5fc!=255 && (*c.recipient5fc<1 || *c.recipient5fc>10 || *c.recipient5fc==f.ball_owner)) ||
      (p==FieldSessionPhase::restart_editor_move && (*c.recipient5fc==255 || s.area_defender_cursor>=240)))
    throw std::invalid_argument("Regional foul editor lost its actual selected home player or saved cell");
  }
  return;
 }
 if(target && (f.side || (p!=FieldSessionPhase::restart_target_opening && s.current.clock.ball_mode!=129) ||
    (p==FieldSessionPhase::restart_target_choice && (!c.target_candidates ||
     s.area_special_cursor>=(c.target_candidates->count?c.target_candidates->count:1u)))))
  throw std::invalid_argument("Field-foul target chooser lacks its actual input scratch");
 const bool delivery_active_added=s.lifecycle && p==FieldSessionPhase::restart_delivery_ready &&
  s.current.clock.ball_mode==128 && (s.current.clock.script_flags&128u);
 if((delivery || flight) && ((s.action->action!=1 && !shot) ||
    (shot?(s.recovery->attack_subtype&127u):s.recovery->attack_subtype) ||
    (s.current.clock.ball_mode && !delivery_active_added) ||
    (!shot && (!c.recipient5fc || (*c.recipient5fc!=255 && (!*c.recipient5fc || *c.recipient5fc==11 || *c.recipient5fc>21))))))
  throw std::invalid_argument("Field-foul pass lost its actual recipient/action without preparation");
 if(p==FieldSessionPhase::restart_flight_setup || flight) {
  if(shot) {
   if(!s.area_ai_target || s.area_ai_target->cell>=240 || !s.shot_flight || s.shot_flight->counter ||
      s.shot_flight->destination!=s.area_ai_target->cell || s.saved_ball_flight_flag ||
      (flight && (!s.ball_trajectory || s.ball_trajectory->flags || f.elapsed || f.selected_defenders ||
       (s.ball_trajectory->x>>8)!=f.ball_x || (s.ball_trajectory->y>>8)!=f.ball_y ||
       f.ball_cell!=field_cell_at(f.ball_x,f.ball_y) ||
       (p==FieldSessionPhase::restart_flight_arrival?f.ball_cell!=s.shot_flight->destination:f.ball_cell==s.shot_flight->destination))))
    throw std::invalid_argument("Regional wall shot lost its actual zero-counter flight or retained physical target");
   return;
  }
  if(!s.area_ai_target || s.area_ai_target->cell>=240 || s.area_ai_target->recipient!=c.recipient5fc ||
     !s.shot_flight || s.shot_flight->counter!=255 || s.shot_flight->destination!=s.area_ai_target->cell ||
     s.saved_ball_flight_flag!=1 || s.action->auxiliary)
   throw std::invalid_argument("Field-foul full DE52 pass tail is missing its actual counter, target or auxiliary clear");
 }
 if(flight)validate_restart_numeric_flight(s,255,false);
}
void validate_restart_shot_keeper(const PhaseSessionState& s) {
 const auto& f=s.current.field;const auto& c=*s.boundary_restart;const auto p=s.phase;
 const auto keeper=static_cast<std::uint8_t>(f.side^11u);
 const bool dispatch=(p>=FieldSessionPhase::restart_shot_keeper_entry && p<=FieldSessionPhase::restart_shot_stunned_keeper_entry) ||
  p==FieldSessionPhase::restart_shot_loose_pending;
 const bool normal=p==FieldSessionPhase::keeper_presentation_pending || p==FieldSessionPhase::keeper_decided;
 const bool decided=p==FieldSessionPhase::keeper_decided || p==FieldSessionPhase::stunned_keeper_decided;
 if((c.caller!=BoundaryRestartCaller::corner && c.caller!=BoundaryRestartCaller::field_foul) ||
    !s.action || !s.control || !s.recovery || !s.scheduling || !s.experience ||
    (f.side!=0 && f.side!=11) || f.ball_owner<=f.side || f.ball_owner>f.side+10 ||
    s.action->action || (s.recovery->attack_subtype&64u) || s.action->menu_route>=6 ||
    s.recovery->ball_variant>2 || s.recovery->opposing_player>21 ||
    s.control->controlled_player<1 || s.control->controlled_player>10 ||
    (s.control->facing!=0 && s.control->facing!=64) ||
    !s.shot_flight || !s.ball_trajectory || s.shot_flight->counter!=(c.caller==BoundaryRestartCaller::corner?102:0) ||
    s.shot_flight->destination>=240 || s.saved_ball_flight_flag || s.ball_trajectory->flags ||
    (s.ball_trajectory->x>>8)!=f.ball_x || (s.ball_trajectory->y>>8)!=f.ball_y ||
    f.ball_cell!=field_cell_at(f.ball_x,f.ball_y) || f.ball_cell!=s.shot_flight->destination || f.elapsed ||
    c.saved_variant44e || s.pending || s.shot_progress || s.clearance_flight || s.clearance_race ||
    s.keeper_area || s.area_defense || s.keeper_menu_action || s.restart_options ||
    bool(s.keeper_decision)!=decided || (decided?s.area_defender_cursor!=0:s.area_defender_cursor>5) ||
    f.selected_defenders!=(normal?1:0) || (!dispatch && s.recovery->opposing_player!=keeper))
  throw std::invalid_argument("Restart shot keeper boundary lost its actual flight, prefix or numeric contexts");
 for(unsigned i=0;i<s.scheduling->selected_ids.size();++i)
  if(s.scheduling->selected_ids[i]!=(normal && !i?keeper:0))
   throw std::invalid_argument("Restart shot keeper prefix disagrees with actual84F8");
 if(dispatch) {
  const bool loose=p==FieldSessionPhase::restart_shot_loose_entry || p==FieldSessionPhase::restart_shot_loose_pending;
  if(s.shot_flight->loose_ball!=loose || (!loose &&
     (p==FieldSessionPhase::restart_shot_stunned_keeper_entry)!=(f.keepers[keeper/11u].stun!=0)))
   throw std::invalid_argument("Restart shot DD11 dispatch contradicts saved carry or opposing keeper stun");
 } else if(s.shot_flight->loose_ball)
  throw std::invalid_argument("Loose restart shot cannot enter ordinary keeper operations");
 if(decided && (s.keeper_decision->cursor || s.keeper_decision->result_code>(normal?3:1) ||
    (!normal && (s.keeper_decision->defense_action || s.keeper_decision->defense_subtype || s.keeper_decision->effect)) ||
    (normal && !is_supported_session_keeper_choice(f.side,s.keeper_decision->defense_action,s.keeper_decision->defense_subtype))))
  throw std::invalid_argument("Restart shot keeper result has an invalid owning action/result");
 validate_experience_state(*s.experience);
}
void validate_restart_race_bytes(const PhaseSessionState& s) {
 const auto& race=*s.clearance_race;const auto& c=*s.boundary_restart;
 const auto field_id=[](std::uint8_t id){return (id>=1 && id<=10) || (id>=12 && id<=21);};
 if(!c.target_candidates || (c.target_candidates->known_mask&~15u) || (c.target_candidates->known_mask&3u)!=3u ||
    c.target_candidates->count!=race.remaining || c.target_candidates->ids[0]!=race.active_candidate ||
    c.target_candidates->ids[1]!=race.opposing_candidate || !field_id(race.active_candidate) || !field_id(race.opposing_candidate) ||
    (race.active_candidate<11)==(race.opposing_candidate<11))
  throw std::invalid_argument("Restart free race lost actual0430/431/432 or candidate knownness");
}
void validate_restart_free_return(const PhaseSessionState& s) {
 const auto& c=*s.boundary_restart;const auto& f=s.current.field;const auto p=s.phase;
 const bool pending=p==FieldSessionPhase::restart_free_timeout_pending || p==FieldSessionPhase::restart_free_recovery_entry;
 if((c.caller!=BoundaryRestartCaller::throw_in && c.caller!=BoundaryRestartCaller::corner && c.caller!=BoundaryRestartCaller::field_foul) ||
    !s.action || !s.control || !s.recovery || !s.scheduling || !s.experience ||
    (f.side!=0 && f.side!=11) || f.ball_owner<=f.side || f.ball_owner>f.side+10 || f.selected_defenders ||
    s.action->action>9 || (c.caller!=BoundaryRestartCaller::throw_in && s.action->action!=1) ||
    !s.area_ai_target || s.area_ai_target->recipient!=255 || s.area_ai_target->cell>=240 ||
    !s.shot_flight || s.shot_flight->counter!=(c.caller==BoundaryRestartCaller::throw_in?0:c.caller==BoundaryRestartCaller::corner?77:255) ||
    s.shot_flight->destination!=s.area_ai_target->cell || s.shot_flight->loose_ball ||
    !s.ball_trajectory || s.ball_trajectory->flags!=1 || s.saved_ball_flight_flag!=1 ||
    (s.ball_trajectory->x>>8)!=f.ball_x || (s.ball_trajectory->y>>8)!=f.ball_y ||
    f.ball_cell!=s.shot_flight->destination || f.ball_cell!=field_cell_at(f.ball_x,f.ball_y) || f.elapsed>1 ||
    s.recovery->opposing_player>21 || s.recovery->ball_variant>2 || c.saved_variant44e ||
    (pending && (!s.clearance_race || s.clearance_race->remaining || f.elapsed!=1)) ||
    (!pending && s.clearance_race && f.ball_owner!=s.clearance_race->active_candidate && f.ball_owner!=s.clearance_race->opposing_candidate))
  throw std::invalid_argument("Restart free target lost its actual race/timeout return or physical ball bytes");
 for(const auto id:s.scheduling->selected_ids)if(id)throw std::invalid_argument("Free restart retained a nonempty flight prefix");
 validate_experience_state(*s.experience);
}
void validate_scored_restart(const PhaseSessionState& s) {
 const auto& c=*s.boundary_restart;const auto& f=s.current.field;const auto p=s.phase;
 const bool mini=c.caller==BoundaryRestartCaller::goal_foul;
 const bool general=c.caller==BoundaryRestartCaller::scored_goal;
 const bool direct_keeper=general && s.lifecycle && !s.keeper_decision &&
  s.keeper_menu_action && (*s.keeper_menu_action==5 || *s.keeper_menu_action==6) && s.area_contact;
 const bool scripted=general && !s.keeper_decision && !direct_keeper;
 const bool options=p==FieldSessionPhase::restart_options || p==FieldSessionPhase::restart_tactics || p==FieldSessionPhase::restart_options_done;
 const bool kickoff=p>=FieldSessionPhase::goal_kickoff_pending && p<=FieldSessionPhase::kickoff_control_pending;
 const bool placed=kickoff && p>=FieldSessionPhase::kickoff_receiver_selected;
 const bool selected=kickoff && p>=FieldSessionPhase::kickoff_receiver_selected;
 const auto attack_side=static_cast<std::uint8_t>(kickoff?f.side^11u:f.side);
 if(!c.scored_goal || (c.caller!=BoundaryRestartCaller::corner && c.caller!=BoundaryRestartCaller::field_foul && !mini && !general) ||
    (!options && !kickoff && p!=FieldSessionPhase::goal_celebration_pending) ||
    !s.score || !s.action || !s.control || !s.recovery || !s.scheduling || !s.experience ||
    (f.side!=0 && f.side!=11) || f.ball_owner>21 || f.selected_defenders>5 || (p!=FieldSessionPhase::goal_celebration_pending && s.current.clock.ball_mode) ||
    s.action->menu_route>=6 || (s.recovery->attack_subtype&(mini?127u:64u)) || s.recovery->opposing_player>21 || s.recovery->ball_variant>2 ||
    ((direct_keeper && !attack_side)?s.control->controlled_player>10:(s.control->controlled_player<1 || s.control->controlled_player>10)) ||
    (s.control->facing!=0 && s.control->facing!=64) ||
    s.pending || s.shot_progress || s.keeper_area || (!direct_keeper && s.area_defense) ||
    bool(s.restart_options)!=options || (kickoff && s.score->kickoff!=4) ||
    (placed && !s.kickoff_formation) || bool(s.kickoff_receiver)!=selected ||
    (s.kickoff_receiver && (*s.kickoff_receiver<=f.side || *s.kickoff_receiver>f.side+10)))
  throw std::invalid_argument("Scored restart lost its actual score/options/kickoff caller");
 if(mini) {
  if(c.foul_formation!=5 || s.action->action<7 || s.action->action>9 || !s.keeper_menu_action ||
     *s.keeper_menu_action<7 || *s.keeper_menu_action>9 || !s.area_contact || s.area_contact->result ||
     s.area_sequence_result || s.area_defender_cursor!=1 || s.keeper_decision)
   throw std::invalid_argument("Scored goal-foul lost its actual mini-game actions/result");
 } else if(direct_keeper) {
  const auto& contact=*s.area_contact;
  const auto context=s.special_move_context;
  const auto subtype=context && context->defense_subtype43e?*context->defense_subtype43e:std::uint8_t{255};
  const auto history_subtype=static_cast<std::uint8_t>(subtype&127u);
  const bool valid_history=attack_side!=0 || s.human_defense_choices || s.area_defense;
  const bool valid_hdc=!s.human_defense_choices || attack_side!=0 ||
   (s.human_defense_choices->actions[0]==*s.keeper_menu_action && s.human_defense_choices->subtypes[0]==history_subtype);
  const bool valid_ad=!s.area_defense || attack_side!=0 ||
   (s.area_defense->actions[0]==*s.keeper_menu_action && s.area_defense->subtypes[0]==history_subtype);
  const bool pre_receiver=options || p==FieldSessionPhase::goal_celebration_pending ||
   p==FieldSessionPhase::goal_kickoff_pending || p==FieldSessionPhase::kickoff_formation_placed;
  const auto expected_owner_side=pre_receiver?attack_side:f.side;
  if(s.action->menu_route!=3 || s.action->action || !(s.action->cursor&128u) || s.action->move_flags>31 ||
     !s.physical_ball_distance62b || !context || !context->defense_subtype43e ||
     !context->defense_effect445 || !context->prepared_strength32 || !context->move_cost43f ||
     s.area_sequence_result>1 || s.area_defender_cursor>5 || contact.result ||
     contact.defense_action!=*s.keeper_menu_action || (contact.defense_subtype&127u) ||
     contact.defense_subtype!=*context->defense_subtype43e ||
     contact.effect!=*context->defense_effect445 ||
     contact.defender_power!=*context->prepared_strength32 ||
     contact.cost!=*context->move_cost43f ||
     contact.loss!=static_cast<std::uint8_t>(contact.strength>>2) ||
     !valid_history || !valid_hdc || !valid_ad ||
     f.ball_owner<=expected_owner_side || f.ball_owner>expected_owner_side+10)
   throw std::invalid_argument("Direct keeper goal restart lost its actual keeper contact or history");
 } else if(scripted) {
  if(s.action->action || s.keeper_decision || s.keeper_menu_action || s.area_contact ||
     !s.special_move_context || !s.special_move_context->flags448 || !*s.special_move_context->flags448 ||
     (s.recovery->attack_subtype&63u)!=18)
   throw std::invalid_argument("Scripted goal lost its actual direct-goal caller or retained special shot");
 } else if(s.action->action || !s.keeper_decision || s.keeper_decision->result_code>1 ||
    (s.keeper_decision->result_code==1 && (s.recovery->attack_subtype&63u)>=3) ||
    s.area_defender_cursor || s.keeper_decision->cursor || (!s.lifecycle && s.keeper_menu_action) ||
    !is_supported_session_keeper_choice(attack_side,
     s.keeper_decision->defense_action,s.keeper_decision->defense_subtype))
  throw std::invalid_argument("Scored restart shot lost its actual ordinary keeper goal result");
 if(options && (s.restart_options->goal_area!=mini ||
    (p==FieldSessionPhase::restart_options && s.restart_options->cursor!=4 && s.restart_options->cursor!=68) ||
    (p==FieldSessionPhase::restart_tactics && s.restart_options->cursor) ||
    (p==FieldSessionPhase::restart_options_done && s.restart_options->cursor!=4)))
  throw std::invalid_argument("Scored restart options have invalid current physical cursor");
 for(unsigned i=0;i<s.scheduling->selected_ids.size();++i)
  if(i<f.selected_defenders?s.scheduling->selected_ids[i]>21:(!s.lifecycle && s.scheduling->selected_ids[i]!=0))
   throw std::invalid_argument("Scored restart has invalid inactive prefix slots");
 for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)
  throw std::invalid_argument("Scored restart has invalid team formation/tactic");
 if(c.saved_variant44e || (c.target_candidates && ((c.target_candidates->known_mask&~15u) || c.target_candidates->count>4)))
  throw std::invalid_argument("Scored restart has conflicting pending comparison/candidate bytes");
 validate_experience_state(*s.experience);
}
void validate_goal_foul_kickoff(const PhaseSessionState& s) {
 const auto& f=s.current.field;const auto p=s.phase;
 const bool placed=p>=FieldSessionPhase::kickoff_formation_placed;
 const bool received=p>=FieldSessionPhase::kickoff_receiver_selected;
 if(s.boundary_restart->caller!=BoundaryRestartCaller::goal_foul || s.boundary_restart->foul_formation!=5 ||
    !s.score || s.score->kickoff!=4 || !s.action || !s.control || !s.recovery || !s.scheduling || !s.experience ||
    (f.side!=0 && f.side!=11) || f.ball_owner>21 || f.selected_defenders>5 ||
    s.action->action<7 || s.action->action>9 || s.action->menu_route!=5 ||
    !s.keeper_menu_action || *s.keeper_menu_action<7 || *s.keeper_menu_action>9 ||
    !s.area_contact || s.area_contact->result || s.area_sequence_result || s.area_defender_cursor!=1 ||
    s.recovery->opposing_player>21 || s.recovery->ball_variant || (s.recovery->attack_subtype&127u) ||
    s.control->controlled_player<1 || s.control->controlled_player>10 ||
    (s.control->facing!=0 && s.control->facing!=64) || s.pending || s.shot_progress || s.restart_options ||
    s.keeper_decision || s.keeper_area || s.area_defense || s.clearance_flight || s.clearance_race ||
    (placed && !s.kickoff_formation) || bool(s.kickoff_receiver)!=received ||
    (s.kickoff_receiver && (*s.kickoff_receiver<=f.side || *s.kickoff_receiver>f.side+10)) ||
    (placed && f.ball_owner!=(p==FieldSessionPhase::kickoff_control_pending?*s.kickoff_receiver:f.side+8u)))
  throw std::invalid_argument("Goal-foul kickoff lost its real score, retained actions or formation/receiver stage");
 for(unsigned i=0;i<s.scheduling->selected_ids.size();++i)
  if(i<f.selected_defenders?s.scheduling->selected_ids[i]>21:s.scheduling->selected_ids[i]!=0)
   throw std::invalid_argument("Goal-foul kickoff has invalid inactive prefix bytes");
 if(placed)for(const auto y:s.kickoff_formation->keeper_y)
  if(y<80 || y>=176)throw std::invalid_argument("Goal-foul kickoff has an invalid actual keeper formation coordinate");
 validate_experience_state(*s.experience);
}
void validate_goal_foul_restart(const PhaseSessionState& s) {
 const auto& f=s.current.field;const auto& c=*s.boundary_restart;const auto p=s.phase;
 const bool returned=p==FieldSessionPhase::restart_area_entry || p==FieldSessionPhase::restart_possession_pending ||
  p==FieldSessionPhase::restart_control_entry;
 if(returned) {
  if(c.foul_formation!=5 || f.ball_owner<=f.side || f.ball_owner>f.side+10 ||
     s.action->action<7 || s.action->action>9 || !s.keeper_menu_action ||
     *s.keeper_menu_action<7 || *s.keeper_menu_action>9 || !s.area_contact ||
     s.area_sequence_result<1 || s.area_sequence_result>2 || s.area_contact->result!=s.area_sequence_result ||
     s.area_defender_cursor!=1 || f.elapsed ||
     f.ball_x<48 || f.ball_x>=208 || f.ball_y<80 || f.ball_y>=176 ||
     (s.ball_trajectory && ((s.ball_trajectory->x>>8)!=f.ball_x || (s.ball_trajectory->y>>8)!=f.ball_y)))
   throw std::invalid_argument("Goal-foul recovery lost its actual result, field owner or retained actions");
  return;
 }
 const bool taker=p==FieldSessionPhase::restart_taker_poll || p==FieldSessionPhase::restart_formation_ready;
 const bool prepared=p==FieldSessionPhase::restart_goal_foul_keeper_prepared ||
  p==FieldSessionPhase::restart_goal_foul_compared || p==FieldSessionPhase::restart_foul_attack_pending ||
  p==FieldSessionPhase::restart_clock_ready || p==FieldSessionPhase::restart_clock_added_time ||
  p==FieldSessionPhase::restart_delivery_ready || p==FieldSessionPhase::restart_foul_result_ready ||
  p==FieldSessionPhase::goal_celebration_pending || p==FieldSessionPhase::period_end;
 if((!taker && !prepared && p!=FieldSessionPhase::restart_foul_formation_pending &&
     p!=FieldSessionPhase::restart_goal_foul_choice) || c.foul_formation!=5 ||
    f.ball_owner<=f.side || f.ball_owner>f.side+10 || !c.cursor624 ||
    (p==FieldSessionPhase::restart_taker_poll && f.side))
  throw std::invalid_argument("Goal-foul operation lost its actual formation5 or taker");
 if(taker || p==FieldSessionPhase::restart_foul_formation_pending)return;
 const bool delivery_active_added=s.lifecycle && p==FieldSessionPhase::restart_delivery_ready &&
  s.current.clock.ball_mode==128 && (s.current.clock.script_flags&128u);
 if(s.action->menu_route!=5 || (s.current.clock.ball_mode && !delivery_active_added) || s.recovery->ball_variant ||
    (s.recovery->attack_subtype&127u))
  throw std::invalid_argument("Goal-foul chooser/preparation requires the actual ordinary route5");
 if(!prepared)return;
 if(s.action->action<7 || s.action->action>9 || !s.keeper_menu_action ||
    *s.keeper_menu_action<7 || *s.keeper_menu_action>9 || !s.area_contact)
  throw std::invalid_argument("Goal-foul preparation lost physical actions7..9 or keeper preparation");
 const auto& contact=*s.area_contact;
 if(contact.defense_action!=*s.keeper_menu_action || (contact.defense_subtype&127u) || contact.weakened)
  throw std::invalid_argument("Goal-foul keeper preparation contradicts its actual choice");
 const bool pending=p==FieldSessionPhase::restart_goal_foul_keeper_prepared;
 if(pending?contact.result!=255:(contact.result>2 || contact.result!=s.area_sequence_result))
  throw std::invalid_argument("Goal-foul result is missing or precedes the actual comparison");
 if(!pending && !c.retained_distance62b)
  throw std::invalid_argument("Goal-foul comparison requires the actual retained062B byte");
 if(p==FieldSessionPhase::restart_foul_result_ready && s.area_defender_cursor!=1)
  throw std::invalid_argument("Goal-foul result dispatch requires actual616=1");
 if(p==FieldSessionPhase::goal_celebration_pending &&
    (!s.score || s.area_sequence_result || s.area_defender_cursor!=1))
  throw std::invalid_argument("Goal-foul celebration requires the scored result0 and actual score");
}
void validate_boundary_restart_session(const PhaseSessionState& s) {
 const auto& f=s.current.field;const auto& c=*s.boundary_restart;const auto p=s.phase;
 const bool foul=c.caller==BoundaryRestartCaller::field_foul || c.caller==BoundaryRestartCaller::goal_foul;
 const bool options=p==FieldSessionPhase::restart_options || p==FieldSessionPhase::restart_tactics ||
  p==FieldSessionPhase::restart_options_done;
 const bool contact_caller=c.caller==BoundaryRestartCaller::goal_kick || c.caller==BoundaryRestartCaller::keeper_outlet || c.caller==BoundaryRestartCaller::corner ||
  (c.caller==BoundaryRestartCaller::field_foul && s.action && s.action->action==1);
 const bool contact_stage=contact_caller &&
  ((p>=FieldSessionPhase::restart_contact_prepared && p<=FieldSessionPhase::restart_contact_clock_resumed) ||
   (p==FieldSessionPhase::period_end && s.area_contact && s.area_contact->result<=3) ||
   (p==FieldSessionPhase::restart_area_entry && s.area_contact && s.area_sequence_result==2));
 const bool contact_history=contact_caller && s.area_contact &&
  (c.caller!=BoundaryRestartCaller::field_foul || s.area_contact->result!=4) &&
  (contact_stage || p==FieldSessionPhase::restart_flight_arrival || p==FieldSessionPhase::restart_possession_pending ||
   p==FieldSessionPhase::restart_control_entry || p==FieldSessionPhase::restart_area_entry);
 const bool field_foul_scratch=c.caller==BoundaryRestartCaller::field_foul && c.foul_formation &&
  (s.area_sequence_result<=5 || (p==FieldSessionPhase::restart_foul_style_poll &&
   (s.area_sequence_result==66 || s.area_sequence_result==67)));
 const bool goal_foul_scratch=c.caller==BoundaryRestartCaller::goal_foul && c.foul_formation==5 &&
  s.area_sequence_result==5;
 if(static_cast<unsigned>(c.caller)>static_cast<unsigned>(BoundaryRestartCaller::keeper_outlet) ||
    (f.side!=0 && f.side!=11) || f.ball_owner>21 || f.selected_defenders>5 ||
    !s.action || !s.control || !s.recovery || !s.scheduling || !s.experience ||
    s.action->action>9 || s.action->menu_route>=6 || s.recovery->ball_variant>2 ||
    s.recovery->opposing_player>21 || s.control->controlled_player<1 || s.control->controlled_player>10 ||
    (s.control->facing!=0 && s.control->facing!=64) ||
    (!s.lifecycle && c.caller!=BoundaryRestartCaller::corner && !c.foul_formation && s.area_defender_cursor>5) ||
    (!field_foul_scratch && !goal_foul_scratch && s.area_sequence_result>4 && s.area_sequence_result!=255) || s.saved_ball_flight_flag>1 ||
    (f.ball_cell>=240 && f.ball_cell!=255))
  throw std::invalid_argument("Invalid general restart caller or saved physical state");
 validate_experience_state(*s.experience);
 if(c.caller==BoundaryRestartCaller::keeper_outlet &&
    (options || p==FieldSessionPhase::restart_options_pending || p==FieldSessionPhase::restart_position_ready))
  throw std::invalid_argument("Keeper outlet cannot enter out-of-play options or formation selection");
 const bool saved_stack=p==FieldSessionPhase::restart_contact_prepared || p==FieldSessionPhase::restart_contact_comparison_ready ||
  p==FieldSessionPhase::restart_contact_compared;
 if(bool(c.saved_variant44e)!=saved_stack || (c.saved_variant44e && *c.saved_variant44e>2))
  throw std::invalid_argument("Restart saved variant does not describe a genuine pending stack value");
 if(c.target_candidates && ((c.target_candidates->known_mask&~15u) ||
    (c.caller!=BoundaryRestartCaller::keeper_outlet && (c.target_candidates->count>4 ||
     (c.target_candidates->known_mask&((1u<<c.target_candidates->count)-1u))!=((1u<<c.target_candidates->count)-1u)))))
  throw std::invalid_argument("Restart candidate RAM exceeds its physical slots or lacks an active byte");
 for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)
  throw std::invalid_argument("Invalid restart team shape");
 // The lifecycle caller retains unused601 bytes and physical043D. Active
 // prefix entries and the later goal-foul comparator validate their own
 // consumed bytes; legacy snapshots retain their original canonical tails.
 for(unsigned i=0;i<s.scheduling->selected_ids.size();++i)
  if(i<f.selected_defenders?s.scheduling->selected_ids[i]>21:(!s.lifecycle && s.scheduling->selected_ids[i]!=0))
   throw std::invalid_argument("Invalid inactive restart prefix or normalized unused slot");
 if(s.pending || s.shot_progress || s.clearance_flight || s.clearance_race || s.keeper_decision ||
    (s.keeper_menu_action && !s.lifecycle && (c.caller!=BoundaryRestartCaller::goal_foul ||
      *s.keeper_menu_action<7 || *s.keeper_menu_action>9)) || s.kickoff_receiver || s.keeper_area || s.area_defense || s.area_special_option ||
    s.area_special_pressed || s.area_special_decision || s.area_action4_restart || s.area_action4_restart_power ||
    s.area_action4_restart_pass_counter || s.area_pass_contact || s.sampled_field_pass || s.human_pass_cursor ||
    s.human_pass_steps || s.ordinary_pass_candidates || s.ordinary_pass_recipient || s.ordinary_pass_defenses ||
    (!foul && s.area_contact && !contact_history) || bool(s.restart_options)!=options)
  throw std::invalid_argument("General restart has conflicting active contexts");
 if(contact_stage){validate_restart_contact(s);return;}
 const bool blocked_return=(s.phase==FieldSessionPhase::restart_area_entry ||
   s.phase==FieldSessionPhase::restart_possession_pending || s.phase==FieldSessionPhase::restart_control_entry) &&
  s.area_sequence_result==2 && s.area_contact->result==2 && s.area_contact->cursor==s.area_defender_cursor && !f.selected_defenders;
 if(contact_history && !blocked_return &&
    (s.area_sequence_result>1 || s.area_contact->result!=s.area_sequence_result ||
     !s.area_defender_cursor || s.area_contact->cursor+1u!=s.area_defender_cursor || f.selected_defenders))
  throw std::invalid_argument("Restart goal return has an uncompleted defender contact");
 // Completed foul choices/contact and previous numeric flight bytes are inactive.
 // The original entry does not clear them or require a current comparator match.
 const bool post_goal=c.caller==BoundaryRestartCaller::goal_foul && c.foul_formation==5 && s.score &&
  !s.area_sequence_result && s.area_defender_cursor==1;
 if((p==FieldSessionPhase::restart_options_pending || options) && !post_goal && (c.cursor624 || c.raw626 || c.depth627))
  throw std::invalid_argument("Restart opening has no newly initialized target scratch");
 if(p==FieldSessionPhase::restart_options_pending) {
  if(!foul) {
   if(std::any_of(f.motion.begin(),f.motion.end(),[](const auto& player){return player.status!=0;}) ||
      std::any_of(f.keepers.begin(),f.keepers.end(),[](const auto& keeper){return keeper.stun!=0;}))
    throw std::invalid_argument("Boundary restart entry has not completed its status cleanup");
   if(c.caller==BoundaryRestartCaller::goal_kick &&
      (f.ball_owner!=f.side || f.ball_cell!=(f.side==0?5:233)))
    throw std::invalid_argument("Goal-kick opening requires its actual keeper and provisional cell");
  }
 } else if(options) {
  const auto& menu=*s.restart_options;
  if(menu.goal_area!=(c.caller==BoundaryRestartCaller::goal_foul) || s.current.clock.ball_mode ||
     (p==FieldSessionPhase::restart_options && menu.cursor!=4 && menu.cursor!=68) ||
     (p==FieldSessionPhase::restart_tactics && menu.cursor) ||
     (p==FieldSessionPhase::restart_options_done && menu.cursor!=4))
   throw std::invalid_argument("Invalid shared restart options or tactics boundary");
 } else if(p==FieldSessionPhase::restart_position_ready) {
  if(c.cursor624!=std::optional<std::uint8_t>{std::uint8_t{4}} ||
     ((c.caller==BoundaryRestartCaller::throw_in || c.caller==BoundaryRestartCaller::goal_kick) &&
      (c.raw626 || c.depth627)))
   throw std::invalid_argument("Restart position must retain the completed options cursor");
 } else if(c.caller==BoundaryRestartCaller::keeper_outlet) {
  const bool setup=p==FieldSessionPhase::restart_flight_setup;
  const bool direct_setup=setup && s.special_move_context && !s.ball_trajectory &&
   f.selected_defenders==1 && s.scheduling->selected_ids[0]==f.side;
  const bool area_setup=setup && s.special_move_context && s.human_defense_choices && f.selected_defenders && !direct_setup;
  const bool returning=p==FieldSessionPhase::restart_area_entry || p==FieldSessionPhase::restart_possession_pending ||
   p==FieldSessionPhase::restart_control_entry;
  if((!setup && !returning && p!=FieldSessionPhase::restart_flight_ready && p!=FieldSessionPhase::restart_flight_callback &&
      p!=FieldSessionPhase::restart_flight_arrival) || c.scored_goal || c.foul_formation ||
     !c.recipient5fc || !s.area_ai_target || s.area_ai_target->recipient!=c.recipient5fc ||
     *c.recipient5fc<=f.side || *c.recipient5fc>f.side+10 || s.area_ai_target->cell>=240 || s.area_ai_target->cost ||
     s.action->action!=1 || s.recovery->attack_subtype || !s.shot_flight || s.shot_flight->counter!=26 ||
     s.shot_flight->destination!=s.area_ai_target->cell || s.shot_flight->loose_ball ||
     (!s.ball_trajectory && !area_setup && !direct_setup) ||
     s.saved_ball_flight_flag!=1 || (s.ball_trajectory && s.ball_trajectory->flags!=1))
   throw std::invalid_argument("Keeper outlet lost its actual DE5E pass target or counter");
  if(setup) {
   if(f.ball_owner!=f.side || (area_setup?!f.selected_defenders:
      direct_setup?false:
      ((f.selected_defenders!=1 && !(s.lifecycle && !f.selected_defenders)) ||
       (f.selected_defenders==1 && s.scheduling->selected_ids[0]!=f.side) || f.elapsed)) ||
      f.ball_cell!=field_cell_at(f.ball_x,f.ball_y) || (s.ball_trajectory && ((s.ball_trajectory->x>>8)!=f.ball_x ||
      (s.ball_trajectory->y>>8)!=f.ball_y)))
    throw std::invalid_argument("Keeper outlet setup must precede actual E73E prefix clearing");
   if(area_setup)for(unsigned i=0;i<f.selected_defenders;++i)
    if(s.scheduling->selected_ids[i]<f.side || s.scheduling->selected_ids[i]>f.side+10u)
     throw std::invalid_argument("Area keeper outlet lost its retained defending-side prefix");
  } else validate_restart_numeric_flight(s,26,true);
 } else if(c.caller==BoundaryRestartCaller::corner) {
  validate_corner_restart(s);
 } else if(c.caller==BoundaryRestartCaller::field_foul) {
  validate_field_foul_restart(s);
 } else if(c.caller==BoundaryRestartCaller::goal_foul) {
  validate_goal_foul_restart(s);

 } else if(c.caller==BoundaryRestartCaller::throw_in &&
   (p==FieldSessionPhase::restart_target_opening || p==FieldSessionPhase::restart_target_poll ||
    p==FieldSessionPhase::restart_target_choice || p==FieldSessionPhase::restart_attack_ready ||
    p==FieldSessionPhase::restart_clock_ready || p==FieldSessionPhase::restart_clock_added_time ||
    p==FieldSessionPhase::restart_delivery_ready || p==FieldSessionPhase::period_end)) {
  const bool bottom=(f.ball_y&128u)!=0;
  const bool selected=p==FieldSessionPhase::restart_attack_ready || p==FieldSessionPhase::restart_clock_ready ||
   p==FieldSessionPhase::restart_clock_added_time || p==FieldSessionPhase::restart_delivery_ready || p==FieldSessionPhase::period_end;
  if(f.ball_x<48 || f.ball_x>=208 || (f.ball_x&7u)!=4 || f.ball_y!=(bottom?180:76) ||
     f.ball_owner<=f.side || f.ball_owner>f.side+10 || !c.cursor624 || *c.cursor624>=240 ||
     s.action->cursor!=field_cell_at(f.ball_x,static_cast<std::uint8_t>(bottom?172:84)) ||
     (f.side==11 && c.cursor624!=s.action->cursor) ||
     (f.side==0 && (!c.raw626 || !c.depth627 || *c.depth627>4 || (!selected && s.current.clock.ball_mode!=129))) ||
     (p==FieldSessionPhase::restart_target_opening && (f.side!=0 || *c.raw626 || *c.depth627)))
   throw std::invalid_argument("Throw target requires its true boundary origin and physical scratch");
  if(f.side==0) {
   const auto expected=move_boundary_throw_target(s.action->cursor,*c.raw626,*c.depth627,bottom,0);
   if(c.cursor624!=expected.cell)throw std::invalid_argument("Throw target disagrees with its retained physical offsets");
  }
  if(p==FieldSessionPhase::restart_target_choice && (f.side!=0 || !c.target_candidates ||
     s.area_special_cursor>=(c.target_candidates->count?c.target_candidates->count:1u)))
   throw std::invalid_argument("Throw candidate chooser has an invalid original index");
  const bool delivery_active_added=s.lifecycle && p==FieldSessionPhase::restart_delivery_ready &&
   s.current.clock.ball_mode==128 && (s.current.clock.script_flags&128u);
  if(selected && (!c.recipient5fc || (*c.recipient5fc!=255 && (!*c.recipient5fc || *c.recipient5fc==11 || *c.recipient5fc>21)) ||
     (s.current.clock.ball_mode && !delivery_active_added) || (f.side==0 && (!s.area_ai_target || s.area_ai_target->recipient!=c.recipient5fc ||
      s.area_ai_target->cell!=c.cursor624))))
   throw std::invalid_argument("Throw delivery has no actual confirmed recipient or target");
 } else if(c.caller==BoundaryRestartCaller::throw_in &&
   (p==FieldSessionPhase::restart_flight_ready || p==FieldSessionPhase::restart_flight_callback ||
    p==FieldSessionPhase::restart_flight_arrival || p==FieldSessionPhase::restart_possession_pending ||
    p==FieldSessionPhase::restart_control_entry || p==FieldSessionPhase::restart_area_entry)) {
  if(s.action->cursor>=240 || (s.action->cursor%12u!=0 && s.action->cursor%12u!=11) ||
     !c.cursor624 || !c.recipient5fc || !s.area_ai_target || s.area_ai_target->recipient!=c.recipient5fc ||
     s.area_ai_target->cell!=c.cursor624 || s.area_ai_target->cell>=240 || s.area_ai_target->cost ||
     s.recovery->attack_subtype || s.current.clock.ball_mode)
   throw std::invalid_argument("Throw flight requires its genuine inside origin and confirmed target");
  if(f.side==0 && (!c.raw626 || !c.depth627 ||
     move_boundary_throw_target(s.action->cursor,*c.raw626,*c.depth627,s.action->cursor%12u==11,0).cell!=c.cursor624))
   throw std::invalid_argument("Throw flight target disagrees with its saved offsets");
  validate_restart_numeric_flight(s,0,false);
 } else if(c.caller==BoundaryRestartCaller::goal_kick &&
   (p==FieldSessionPhase::restart_position_ready || p==FieldSessionPhase::restart_formation_ready ||
    p==FieldSessionPhase::restart_attack_ready || p==FieldSessionPhase::restart_clock_added_time ||
    p==FieldSessionPhase::restart_clock_ready ||
    p==FieldSessionPhase::restart_delivery_ready || p==FieldSessionPhase::restart_flight_ready ||
    p==FieldSessionPhase::restart_flight_callback || p==FieldSessionPhase::restart_flight_arrival ||
    p==FieldSessionPhase::restart_possession_pending || p==FieldSessionPhase::restart_control_entry ||
    p==FieldSessionPhase::period_end)) {
  const bool received=p==FieldSessionPhase::restart_possession_pending || p==FieldSessionPhase::restart_control_entry;
  if(c.cursor624!=std::optional<std::uint8_t>{std::uint8_t{4}} || c.raw626 || c.depth627 ||
     (!received && f.ball_owner!=f.side) || (received && (!s.area_ai_target || f.ball_owner!=s.area_ai_target->recipient)))
   throw std::invalid_argument("Invalid goal-kick caller or retained options scratch");
  const bool placed=p!=FieldSessionPhase::restart_position_ready && p!=FieldSessionPhase::restart_formation_ready;
  if(placed && (!s.area_ai_target || s.area_ai_target->recipient<=f.side || s.area_ai_target->recipient>f.side+10 ||
     s.area_ai_target->cell>=240 || s.area_ai_target->cost || s.action->action!=1 || s.recovery->attack_subtype ||
     f.ball_cell!=field_cell_at(f.ball_x,f.ball_y)))
   throw std::invalid_argument("Goal-kick delivery requires its actual recipient and current keeper position");
  const bool flight=p==FieldSessionPhase::restart_flight_ready || p==FieldSessionPhase::restart_flight_callback ||
   p==FieldSessionPhase::restart_flight_arrival || received;
  if(flight)validate_restart_numeric_flight(s,26,true);
 } else throw std::invalid_argument("Unsupported general restart operation boundary");
}
void validate_contact(const FieldPhaseState& field, const PendingTerminalContact& contact) {
    if ((contact.result_code != 2 && contact.result_code != 3) ||
        (contact.defense_action != 0 && contact.defense_action != 2) ||
        (contact.defense_subtype != 0 && contact.defense_subtype != 128))
        throw std::invalid_argument("Unsupported terminal contact");
    field_motion_index(contact.defender_id);
    if ((contact.defender_id < 11 ? 0 : 11) == field.side)
        throw std::invalid_argument("Terminal contact requires an opposing field player");
}
void validate_field_encounter_session(const PhaseSessionState& s) {
 const auto p=s.phase;const auto& f=s.current.field;
 const bool prechoice=p==FieldSessionPhase::field_defense_menu;
 const bool handoff=p==FieldSessionPhase::field_action_handoff;
 const bool recovery=p==FieldSessionPhase::field_ball_recovery;
 const bool prepared=p==FieldSessionPhase::field_contact_prepared;
 const bool compared=p==FieldSessionPhase::field_contact_compared || p==FieldSessionPhase::field_contact_result ||
  p==FieldSessionPhase::field_contact_added_time || recovery || p==FieldSessionPhase::field_restart_pending;
 const bool contact=prepared || compared;
 if((f.side!=0 && f.side!=11) || f.ball_owner<=f.side || f.ball_owner>f.side+10 ||
    !s.action || !s.recovery || !s.control || !s.scheduling || !s.experience ||
    s.action->action>(prechoice?6:3) || s.action->menu_route || s.recovery->opposing_player>21 ||
    s.recovery->ball_variant>2 || (!prechoice && (s.recovery->attack_subtype&64u)) ||
    s.control->controlled_player<1 || s.control->controlled_player>10 ||
    (s.control->facing!=0 && s.control->facing!=64) || s.saved_ball_flight_flag>1 ||
    (s.area_sequence_result>4 && s.area_sequence_result!=255) ||
    //8044 through the field encounter consumes cached5FE. Preparation,
    //comparison and C606 do not refresh it from the displayed coordinates.
    f.ball_cell>=240 || (s.lifecycle?
      field_cell_at(f.ball_x,f.ball_y)==255:field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell) ||
    !s.human_defense_choices || bool(s.area_contact)!=contact)
  throw std::invalid_argument("Invalid general field encounter contexts or ordinary actions");
 validate_experience_state(*s.experience);
 for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)
  throw std::invalid_argument("Invalid general field encounter team shape");
 if(s.pending || s.shot_progress || s.shot_flight || s.ball_trajectory || s.clearance_flight || s.clearance_race ||
    s.restart_options || s.keeper_decision || s.keeper_menu_action || s.kickoff_receiver || s.keeper_area ||
    s.area_defense || s.area_special_option || s.area_special_pressed || s.area_special_decision ||
    s.area_action4_restart || s.area_action4_restart_power || s.area_action4_restart_pass_counter || s.area_pass_contact ||
    s.sampled_field_pass || s.human_pass_cursor || s.human_pass_steps || s.ordinary_pass_candidates ||
    s.ordinary_pass_recipient || s.ordinary_pass_defenses)
  throw std::invalid_argument("General field encounter has unrelated active contexts");
 if(s.area_ai_target && ((s.action->action!=1 && s.action->action!=3) || s.area_ai_target->cost ||
    s.area_ai_target->cell>=240 || (s.area_ai_target->recipient!=255 &&
    (s.area_ai_target->recipient<=f.side || s.area_ai_target->recipient>f.side+10))))
  throw std::invalid_argument("Invalid captured field pass or one-two target");
 const unsigned capacity=f.side==0?5:4;
 unsigned count=f.selected_defenders;
 if(recovery) {
  if(count)throw std::invalid_argument("Field recovery must retain the cleared selected count");
  if(!s.lifecycle) {
   while(count<s.scheduling->selected_ids.size() && s.scheduling->selected_ids[count])++count;
  } else {
   // ROM $81CE/$81D1 clears $0600 (selected_defenders) before recovery while $0601..$060F retain prior slots.
   const unsigned slot=s.control->last_carrier_cell&127u;
   count=(s.area_defender_cursor>slot?s.area_defender_cursor:slot)+1u;
  }
 }
 if(count>capacity || (recovery && !count))throw std::invalid_argument("Invalid general field selected prefix length");
 for(unsigned i=0;i<s.scheduling->selected_ids.size();++i) {
  const auto id=s.scheduling->selected_ids[i];
  if(i<count ? (f.side==0?(id<12 || id>21):(id<1 || id>10)) : (!s.lifecycle && id!=0))
   throw std::invalid_argument("Invalid general field selected defender or unused slot");
  if(i<count) {
   const auto action=s.human_defense_choices->actions[i],subtype=s.human_defense_choices->subtypes[i];
   const bool unselected=p==FieldSessionPhase::field_defense_menu && action==255;
   if(!unselected && ((action>2 && action!=6) || subtype>=64))
    throw std::invalid_argument("General field encounter requires registered defender choices");
  }
 }
 const bool inactive=p==FieldSessionPhase::field_defense_menu || p==FieldSessionPhase::field_attack_prepared;
 const bool prefix=p==FieldSessionPhase::field_prefix_done || p==FieldSessionPhase::field_prefix_added_time ||
  p==FieldSessionPhase::field_dispatch_ready || handoff;
 const bool empty_presentation=p==FieldSessionPhase::field_attack_presentation && !count;
 const bool all_skipped=count && std::all_of(s.human_defense_choices->actions.begin(),
  s.human_defense_choices->actions.begin()+count,[](auto n){return n==6;});
 if(inactive || (prefix && !count) || empty_presentation) {
  // 0616 is not written until a nonempty805F prefix initializes its cursor.
 } else if(prefix) {
  if(s.area_defender_cursor!=count || (s.area_sequence_result>1 && !all_skipped))
   throw std::invalid_argument("Completed field prefix requires its exhausted nonterminal cursor");
 } else if(!count || s.area_defender_cursor>=count)
  throw std::invalid_argument("Active field encounter cursor exceeds its prefix");
 if(!inactive) {
  const auto slot=s.control->last_carrier_cell&127u;
  if(count?slot>=count:slot!=0)throw std::invalid_argument("Invalid field encounter presentation slot");
 }
 if(p==FieldSessionPhase::field_attack_presentation &&
    (s.action->action==2 || (s.control->last_carrier_cell&128u) || (!empty_presentation &&
     s.area_defender_cursor!=(s.control->last_carrier_cell&127u))))
  throw std::invalid_argument("Field attack presentation must precede its actual selected slot");
 if(contact) {
  const auto& c=*s.area_contact;const auto cursor=s.area_defender_cursor;
  if(c.cursor!=cursor || c.defense_action>2 || c.defense_action!=s.human_defense_choices->actions[cursor] ||
     s.recovery->opposing_player!=s.scheduling->selected_ids[cursor] || c.defender_power>255 ||
     (c.defense_subtype&64u) || (c.defense_subtype&63u)!=s.human_defense_choices->subtypes[cursor] ||
     (prepared?((c.defense_subtype&128u) || c.strength || c.loss || c.score || c.result):
      (c.loss!=c.strength/4 || c.result>4 || c.result!=s.area_sequence_result)))
   throw std::invalid_argument("Invalid prepared or compared general field contact");
 }
 const bool special_block=recovery && s.area_contact && !s.action->action &&
  !s.area_contact->defense_action && (s.area_contact->defense_subtype&127u)==1;
 if(special_block) {
  const auto type=f.roster[s.recovery->opposing_player].type;
  const auto cost=static_cast<std::uint16_t>(type==32 && (f.side || s.recovery->attack_subtype<3)?120:80);
  if(s.area_contact->cost!=cost || (s.special_move_context &&
     ((s.special_move_context->move_cost43f && *s.special_move_context->move_cost43f!=cost) ||
      (s.area_sequence_result==3 && s.special_move_context->prepared_strength32))))
   throw std::invalid_argument("Special field block recovery lost its direct energy cost or movement scratch knownness");
 }
 if((recovery && s.area_sequence_result!=2 && !(special_block && s.area_sequence_result==3)) ||
    (p==FieldSessionPhase::field_restart_pending && s.area_sequence_result!=4) ||
    (p==FieldSessionPhase::field_contact_added_time && s.area_sequence_result>3) || (handoff && f.elapsed))
  throw std::invalid_argument("Invalid general field result handoff");
 if((p==FieldSessionPhase::field_contact_added_time || p==FieldSessionPhase::field_prefix_added_time) &&
    (s.current.clock.remaining || !s.current.clock.extra_time || s.current.clock.ball_mode || (s.current.clock.script_flags&64u)))
  throw std::invalid_argument("Invalid general field pending clock");
}
void validate_field_one_two_partner(const PhaseSessionState& s) {
 const auto& f=s.current.field;
 if(f.side || f.ball_owner<1 || f.ball_owner>10 || !s.action || !s.recovery || !s.control ||
    !s.scheduling || !s.experience || s.action->action!=3 || s.action->menu_route ||
    s.recovery->attack_subtype || s.recovery->opposing_player>21 || s.recovery->ball_variant>2 ||
    s.current.clock.ball_mode!=130 || s.saved_ball_flight_flag>1 || s.area_defender_cursor>5 ||
    (s.area_sequence_result>4 && s.area_sequence_result!=255) ||
    s.control->controlled_player<1 || s.control->controlled_player>10 ||
    (s.control->facing!=0 && s.control->facing!=64) ||
    f.ball_cell>=240 || f.ball_cell!=field_cell_at(f.ball_x,f.ball_y) || f.selected_defenders>5 ||
    s.area_special_cursor>8 || (s.area_ai_target && (s.area_ai_target->cost || s.area_ai_target->recipient<1 ||
    s.area_ai_target->recipient>10 || s.area_ai_target->recipient==f.ball_owner || s.area_ai_target->cell>=240)))
  throw std::invalid_argument("Invalid ordinary field one-two partner contexts");
 validate_experience_state(*s.experience);
 for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)
  throw std::invalid_argument("Invalid field one-two team shape");
 for(unsigned i=0;i<s.scheduling->selected_ids.size();++i) {
  const auto id=s.scheduling->selected_ids[i];
  if(i<f.selected_defenders?(id<12 || id>21):(!s.lifecycle && id!=0))
   throw std::invalid_argument("Invalid retained field one-two selected prefix");
 }
 const auto& owner=f.motion[field_motion_index(f.ball_owner)];
 const auto partners=field_one_two_partners(f);
 if((owner.x>>8)!=f.ball_x || (owner.y>>8)!=f.ball_y ||
    (partners.empty()?bool(s.area_ai_target):!s.area_ai_target) ||
    (partners.empty() && s.area_special_cursor))
  throw std::invalid_argument("Field one-two dialog must retain its actual empty or selected partner context");
 if(s.area_ai_target) {
  const auto& partner=f.motion[field_motion_index(s.area_ai_target->recipient)];
  if(std::find(partners.begin(),partners.end(),s.area_ai_target->recipient)==partners.end() ||
     s.area_special_cursor>=partners.size() || partners[s.area_special_cursor]!=s.area_ai_target->recipient ||
     s.area_ai_target->cell!=field_cell_at(static_cast<std::uint8_t>(partner.x>>8),static_cast<std::uint8_t>(partner.y>>8)))
   throw std::invalid_argument("Field one-two partner must retain its current eligible position and raw cursor");
 }
 if(s.pending || s.shot_progress || s.shot_flight || s.ball_trajectory || s.clearance_flight || s.clearance_race ||
    s.restart_options || s.keeper_decision || s.keeper_menu_action || s.kickoff_receiver || s.keeper_area ||
    s.area_defense || s.area_special_option || s.area_special_cursor>8 || s.area_special_pressed || s.area_special_decision ||
    s.area_action4_restart || s.area_action4_restart_power || s.area_action4_restart_pass_counter || s.area_pass_contact ||
    s.sampled_field_pass || s.human_pass_cursor || s.human_pass_steps || s.ordinary_pass_candidates ||
    s.ordinary_pass_recipient || s.ordinary_pass_defenses || s.human_defense_choices || s.area_contact)
  throw std::invalid_argument("Field one-two picker has unrelated active contexts");
}
void validate_field_shot_session(const PhaseSessionState& s) {
 const auto p=s.phase;const auto& f=s.current.field;const auto keeper=static_cast<std::uint8_t>(f.side^11u);
 const bool flight=p>=FieldSessionPhase::ball_advance_ready;
 const bool cached_setup=s.lifecycle && (p==FieldSessionPhase::shot_approach_ready ||
  p==FieldSessionPhase::shot_flight_pending || p==FieldSessionPhase::ball_advance_ready ||
  p==FieldSessionPhase::ball_already_arrived || p==FieldSessionPhase::shot_keeper_entry ||
  p==FieldSessionPhase::stunned_keeper_pending || p==FieldSessionPhase::stunned_keeper_decided ||
  p==FieldSessionPhase::keeper_presentation_pending || p==FieldSessionPhase::keeper_decided);
 const bool decided=p==FieldSessionPhase::stunned_keeper_decided || p==FieldSessionPhase::keeper_decided;
 const bool keeper_prefix=p==FieldSessionPhase::keeper_presentation_pending || p==FieldSessionPhase::keeper_decided;
 if((f.side!=0 && f.side!=11) || f.ball_owner<=f.side || f.ball_owner>f.side+10 ||
    !s.action || !s.recovery || !s.control || !s.scheduling || !s.experience || s.action->action ||
    (s.recovery->attack_subtype&64u) || s.recovery->opposing_player>21 || s.recovery->ball_variant>2 ||
    s.control->controlled_player<1 || s.control->controlled_player>10 ||
    (s.control->facing!=0 && s.control->facing!=64) || f.elapsed || s.saved_ball_flight_flag>1 ||
    (s.area_sequence_result>4 && s.area_sequence_result!=255) || f.ball_cell>=240 ||
    (cached_setup?field_cell_at(f.ball_x,f.ball_y)==255:field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell) ||
    bool(s.shot_flight)!=(p!=FieldSessionPhase::shot_approach_ready) || bool(s.ball_trajectory)!=flight ||
    bool(s.keeper_decision)!=decided || (decided && s.area_defender_cursor!=0))
  throw std::invalid_argument("Invalid ordinary field shot handoff or numeric contexts");
 validate_experience_state(*s.experience);
 for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)
  throw std::invalid_argument("Invalid field shot team shape");
 if(s.pending || s.shot_progress || s.area_contact || s.keeper_area || s.area_defense || s.area_ai_target ||
    s.clearance_flight || s.clearance_race || s.restart_options || (!s.lifecycle && s.keeper_menu_action) || s.kickoff_receiver ||
    s.area_special_option || s.area_special_pressed || s.area_special_decision ||
    s.area_action4_restart || s.area_action4_restart_power || s.area_action4_restart_pass_counter || s.area_pass_contact ||
    s.sampled_field_pass || s.human_pass_cursor || s.human_pass_steps || s.ordinary_pass_candidates ||
    s.ordinary_pass_recipient || s.ordinary_pass_defenses)
  throw std::invalid_argument("Ordinary field shot has unrelated active contexts");
 const bool acknowledged=p==FieldSessionPhase::keeper_presentation_pending && f.side==11 && s.action->menu_route==4;
 if(s.action->menu_route!=((p==FieldSessionPhase::keeper_decided && f.side==11)?4:0) && !acknowledged)
  throw std::invalid_argument("Invalid field shot menu route");
 if(acknowledged && (s.action->cursor&28u))throw std::invalid_argument("Invalid acknowledged field keeper cursor");
 if(!flight) {
  const bool all_skipped=s.human_defense_choices && f.selected_defenders && f.selected_defenders<=s.human_defense_choices->actions.size() && std::all_of(s.human_defense_choices->actions.begin(),
   s.human_defense_choices->actions.begin()+f.selected_defenders,[](auto n){return n==6;});
  if(f.selected_defenders>(f.side==0?5:4) ||
     (f.selected_defenders && (s.area_defender_cursor!=f.selected_defenders || (s.area_sequence_result>1 && !all_skipped))))
   throw std::invalid_argument("Field shot must leave its completed nonterminal encounter");
 }
 if(p<=FieldSessionPhase::shot_keeper_entry && (s.control->last_carrier_cell&127u)>=5)
  throw std::invalid_argument("Invalid retained field shot presentation slot");
 const bool clear_prefix=p==FieldSessionPhase::ball_already_arrived || p==FieldSessionPhase::shot_loose_recovery ||
  p==FieldSessionPhase::shot_keeper_entry || p==FieldSessionPhase::stunned_keeper_pending || p==FieldSessionPhase::stunned_keeper_decided;
 if(f.selected_defenders>(keeper_prefix?1u:(f.side==0?5u:4u)) || (clear_prefix && f.selected_defenders) ||
    (keeper_prefix && (f.selected_defenders!=1 || s.scheduling->selected_ids[0]!=keeper)))
  throw std::invalid_argument("Invalid field shot flight or keeper prefix");
 for(unsigned i=0;i<s.scheduling->selected_ids.size();++i) {
  const auto id=s.scheduling->selected_ids[i];
  if(i<f.selected_defenders ? (keeper_prefix?id!=keeper:(f.side==0?(id<12 || id>21):(id<1 || id>10))) : (!s.lifecycle && id!=0))
   throw std::invalid_argument("Invalid field shot selected defender or unused slot");
 }
 if(s.shot_flight && (s.shot_flight->destination>=240 || s.shot_flight->counter!=255 ||
    (!s.shot_flight->loose_ball && s.shot_flight->destination!=(f.side==0?233:5) &&
     s.shot_flight->destination!=(f.side==0?234:6))))
  throw std::invalid_argument("Invalid ordinary field shot destination");
 if(flight) {
  const auto& t=*s.ball_trajectory;
  if(s.saved_ball_flight_flag || t.flags || (t.x>>8)!=f.ball_x || (t.y>>8)!=f.ball_y ||
     t.direction!=s.recovery->x_jitter_control ||
     ((p==FieldSessionPhase::ball_advance_ready || p==FieldSessionPhase::ball_cell_callback) &&
      (f.ball_cell==s.shot_flight->destination || (!t.vx && !t.vy))))
   throw std::invalid_argument("Invalid ordinary field shot trajectory");
  if(p>=FieldSessionPhase::ball_arrival_callback && f.ball_cell!=s.shot_flight->destination)
   throw std::invalid_argument("Field shot arrival has not reached its destination");
 }
 if((p==FieldSessionPhase::shot_loose_recovery && !s.shot_flight->loose_ball) ||
    (p>=FieldSessionPhase::shot_keeper_entry && s.shot_flight->loose_ball) ||
    (p>=FieldSessionPhase::keeper_presentation_pending && s.recovery->opposing_player!=keeper))
  throw std::invalid_argument("Invalid field shot keeper or loose-ball handoff");
 if(s.keeper_decision) {
  const auto& d=*s.keeper_decision;
  if(d.cursor || d.result_code>(p==FieldSessionPhase::stunned_keeper_decided?1:3) ||
     (p==FieldSessionPhase::stunned_keeper_decided?(d.defense_action || d.defense_subtype || d.effect):
      !is_supported_session_keeper_choice(f.side,d.defense_action,d.defense_subtype)))
   throw std::invalid_argument("Field keeper comparison must retain its result and reset cursor");
 }
}
void validate_pending_pass_clock(const PhaseSessionState& s) {
 const auto& f=s.current.field;const auto& clock=s.current.clock;
 if((f.side!=0 && f.side!=11) || f.ball_owner<=f.side || f.ball_owner>f.side+10 ||
    !s.action || !s.recovery || !s.control || !s.scheduling || !s.experience ||
    (s.action->action!=1 && s.action->action!=3) || s.action->menu_route>=6 ||
    s.saved_ball_flight_flag!=1 || s.area_sequence_result>3 || clock.remaining || !clock.extra_time ||
    clock.ball_mode || (clock.script_flags&64u) || !f.selected_defenders ||
    f.selected_defenders>(f.side==0?5:4) || s.area_defender_cursor>=f.selected_defenders ||
    f.elapsed!=s.area_defender_cursor+(s.area_sequence_result<2?1:2) ||
    s.recovery->opposing_player!=s.scheduling->selected_ids[s.area_defender_cursor] ||
    (f.side==11 && (s.control->controlled_player<1 || s.control->controlled_player>10)))
  throw std::invalid_argument("Invalid pending pass contact clock/result/prefix");
 validate_experience_state(*s.experience);
 for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)
  throw std::invalid_argument("Invalid pending pass team shape");
 for(unsigned i=0;i<s.scheduling->selected_ids.size();++i) {
  const auto id=s.scheduling->selected_ids[i];
  if(i<f.selected_defenders ? (f.side==0?(id<12 || id>21):(id<1 || id>10)) : (!s.lifecycle && id!=0))
   throw std::invalid_argument("Invalid pending pass selected defender prefix");
 }
 const bool numeric=bool(s.area_ai_target);
 if(s.pending || s.shot_progress || s.clearance_flight || s.clearance_race || s.restart_options ||
    s.sampled_field_pass || ((!s.lifecycle || !numeric) && s.human_defense_choices) || s.human_pass_steps || s.keeper_decision ||
    s.keeper_menu_action || s.kickoff_receiver || s.keeper_area || s.area_defense ||
    s.area_special_option ||
    (s.lifecycle ? (s.area_special_cursor>8 && s.area_special_cursor!=64 && s.area_special_cursor!=65)
                 : s.area_special_cursor>8) ||
    s.area_special_pressed || s.area_special_decision ||
    s.area_contact || s.area_action4_restart || s.area_action4_restart_power ||
    s.area_action4_restart_pass_counter || s.area_pass_contact)
  throw std::invalid_argument("Pending pass has unrelated active contexts");
 if(bool(s.shot_flight)!=numeric || bool(s.ball_trajectory)!=numeric)
  throw std::invalid_argument("Pending numeric pass needs target/flight/trajectory together");
 const bool ordinary=bool(s.ordinary_pass_recipient);
 if(bool(s.human_pass_cursor)!=ordinary || bool(s.ordinary_pass_candidates)!=ordinary ||
    bool(s.ordinary_pass_defenses)!=ordinary || (numeric && ordinary) || (!numeric && !ordinary && f.side!=11))
  throw std::invalid_argument("Invalid pending pass representation contexts");
 if(numeric) {
  const auto& target=*s.area_ai_target;const auto& flight=*s.shot_flight;const auto& t=*s.ball_trajectory;
  if((target.recipient!=255 && (target.recipient<=f.side || target.recipient>f.side+10)) || target.cell>=240 ||
     target.cost || flight.destination!=target.cell || flight.loose_ball || f.ball_cell!=target.cell ||
     t.flags!=1 || t.direction!=s.recovery->x_jitter_control ||
     (s.area_sequence_result!=2 && ((t.x>>8)!=f.ball_x || (t.y>>8)!=f.ball_y)))
   throw std::invalid_argument("Invalid pending numeric pass target/trajectory");
 }
 if(ordinary) {
  const auto& candidates=s.ordinary_pass_candidates->candidates;const auto& defense=*s.ordinary_pass_defenses;
  if(f.side!=0 || *s.human_pass_cursor>=240 || defense.count>5 || candidates.count>4 ||
     candidates.allied_count>candidates.count || (candidates.allied_count && candidates.allied_count!=candidates.count) ||
     (!s.ordinary_pass_candidates->scanned && candidates.count) ||
     (*s.ordinary_pass_recipient!=255 && (*s.ordinary_pass_recipient<1 || *s.ordinary_pass_recipient>10)))
   throw std::invalid_argument("Invalid pending external pass target/choices");
  for(unsigned i=0;i<5;++i)
   if(i<defense.count ? (defense.actions[i]>6 || defense.subtypes[i]) : (defense.actions[i] || defense.subtypes[i]))
    throw std::invalid_argument("Invalid pending external pass defensive choices");
  for(unsigned i=0;i<4;++i) {
   const auto id=candidates.ids[i];
   if(i<candidates.count ? (!id || id==11 || id>21 || id==f.ball_owner ||
      (i && id<=candidates.ids[i-1]) || ((i<candidates.allied_count)!=(id<11))) : id!=0)
    throw std::invalid_argument("Invalid pending external pass candidates");
  }
 }
 if(f.ball_cell>=240 || field_cell_at(f.ball_x,f.ball_y)==255)
  throw std::invalid_argument("Pending pass ball must stay in the field");
}
// Bank26's normal opponent-area shot loop reuses the general area phases. Its
// validity depends on the selected prefix and saved stage, never match routes.
void validate_opponent_area_shot(const PhaseSessionState& s) {
 const auto phase=s.phase;const auto& f=s.current.field;
 if(f.ball_owner<12 || f.ball_owner>21 || !s.recovery || !s.control || !s.scheduling ||
    !s.action || !s.experience || !s.area_defense || !s.area_ai_target || !s.keeper_area ||
    s.pending || s.shot_progress || s.shot_flight || s.ball_trajectory || s.area_pass_contact ||
    s.ordinary_pass_defenses || s.ordinary_pass_candidates || s.human_defense_choices ||
    s.clearance_flight || s.clearance_race || s.keeper_decision || s.area_action4_restart ||
    s.area_action4_restart_power || s.area_action4_restart_pass_counter || s.restart_options ||
    s.sampled_field_pass || s.human_pass_cursor || s.human_pass_steps || s.ordinary_pass_recipient ||
    s.keeper_menu_action || s.kickoff_receiver || s.area_special_option || s.area_special_cursor ||
    s.area_special_pressed || s.area_special_decision)
  throw std::invalid_argument("Opponent area shot requires only its captured area contexts");
 validate_experience_state(*s.experience);
 if((s.recovery->attack_subtype!=1 && s.recovery->attack_subtype!=2) ||
    (s.recovery->ball_variant!=1 && s.recovery->ball_variant!=2) ||
    s.recovery->opposing_player>10 || s.action->menu_route!=1 || f.selected_defenders>4 ||
    s.action->cursor!=f.selected_defenders || s.area_ai_target->recipient || s.area_ai_target->cell ||
    s.area_ai_target->cost>1023 || s.keeper_area->selection_counter!=255 ||
    s.control->controlled_player<1 || s.control->controlled_player>10 ||
    (s.control->facing!=0 && s.control->facing!=64) || s.area_sequence_result>4)
  throw std::invalid_argument("Invalid opponent area-shot prefix or action context");
 for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)
  throw std::invalid_argument("Invalid opponent area-shot team context");
 std::array<bool,11> selected{};
 for(unsigned i=0;i<s.scheduling->selected_ids.size();++i) {
  const auto id=s.scheduling->selected_ids[i];
  if(i>=f.selected_defenders) {
   if(id || (i<4 && (s.area_defense->actions[i]!=255 || s.area_defense->subtypes[i])))
    throw std::invalid_argument("Nonzero unused area defender or choice");
   continue;
  }
  if(id>10 || selected[id] || s.area_defense->actions[i]>6 || s.area_defense->subtypes[i])
   throw std::invalid_argument("Invalid opponent area-shot selected defender");
  selected[id]=true;
 }
 const bool prefix=phase==FieldSessionPhase::keeper_area_attack_continuation || phase==FieldSessionPhase::keeper_area_prefix_done ||
  phase==FieldSessionPhase::keeper_area_prefix_clock_done || phase==FieldSessionPhase::keeper_area_prefix_added_time ||
  phase==FieldSessionPhase::keeper_area_prefix_period_end;
 const bool compared=phase==FieldSessionPhase::keeper_area_defender_compared ||
  phase==FieldSessionPhase::keeper_area_contact_clock_done || phase==FieldSessionPhase::keeper_area_contact_added_time ||
  phase==FieldSessionPhase::keeper_area_contact_period_end || phase==FieldSessionPhase::keeper_area_contact_presented ||
  phase==FieldSessionPhase::keeper_area_terminal_result;
 const bool empty_prefix_residue=prefix && !f.selected_defenders && s.saved_ball_flight_flag==1 && s.area_defender_cursor<=5;
 if((!empty_prefix_residue && (s.area_defender_cursor>f.selected_defenders ||
    (prefix ? s.area_defender_cursor!=f.selected_defenders : s.area_defender_cursor>=f.selected_defenders))) ||
    (phase==FieldSessionPhase::keeper_area_defenders_announced && (s.area_defender_cursor || s.area_sequence_result)) ||
    (phase==FieldSessionPhase::keeper_area_defender_next && (!s.area_defender_cursor || s.area_sequence_result>1)) ||
    (prefix && s.area_sequence_result>1) || bool(s.area_contact)!=compared)
  throw std::invalid_argument("Invalid opponent area-shot comparison stage or cursor");
 if(compared) {
  const auto& c=*s.area_contact;const auto id=s.scheduling->selected_ids[s.area_defender_cursor];
  if(!id || c.cursor!=s.area_defender_cursor || c.defense_action!=3 ||
     s.area_defense->actions[c.cursor]!=3 || s.recovery->opposing_player!=id ||
     (c.defense_subtype!=0 && c.defense_subtype!=128) || c.result!=s.area_sequence_result || c.result>4 ||
     c.loss!=c.strength/4 ||
     (phase==FieldSessionPhase::keeper_area_terminal_result && c.result<2))
   throw std::invalid_argument("Invalid opponent area-shot saved comparison");
 }
 const bool added=phase==FieldSessionPhase::keeper_area_contact_added_time || phase==FieldSessionPhase::keeper_area_prefix_added_time;
 const bool ended=phase==FieldSessionPhase::keeper_area_contact_period_end || phase==FieldSessionPhase::keeper_area_prefix_period_end;
 if((added && (s.current.clock.remaining || !s.current.clock.extra_time || s.current.clock.ball_mode || (s.current.clock.script_flags&64u))) ||
    (ended && s.current.clock.remaining))throw std::invalid_argument("Invalid opponent area-shot clock boundary");
}
PhaseSessionResult finish(PhaseSessionState state, PendingTerminalContact contact,
    const PlayerProfileMappings& primary, const FieldPhaseContent& movement) {
    state.pending.reset();
    TerminalFlightPhaseResult terminal;
    if (contact.result_code == 2) {
        // Placement happened before the clock. Do not re-read the defender's
        // position after a deferred presentation; preserve that earlier write.
        state.current.field.selected_defenders = 0;
        if (state.scheduling) state.scheduling->selected_ids.fill(0);
        terminal = {state.current.field, TerminalFlightNextPhase::ball_recovery, std::nullopt};
        state.phase = FieldSessionPhase::ball_recovery;
    } else {
        terminal = resolve_prepared_terminal_flight({state.current.field, contact.result_code,
            contact.defender_id, contact.defense_action, contact.defense_subtype}, primary, movement);
        state.current.field = terminal.state;
        state.phase = FieldSessionPhase::player_control;
    }
    return {std::move(state), std::nullopt, std::move(terminal)};
}
}

bool is_field_encounter_session_phase(FieldSessionPhase phase) noexcept {
    return phase>=FieldSessionPhase::field_defense_menu && phase<=FieldSessionPhase::field_action_handoff;
}
bool is_field_shot_session_state(const PhaseSessionState& s) noexcept {
 return (s.human_defense_choices || (s.special_move_context && s.ball_trajectory)) &&
  s.phase>=FieldSessionPhase::shot_approach_ready && s.phase<=FieldSessionPhase::keeper_decided &&
  s.action && !s.action->action && s.recovery && !(s.recovery->attack_subtype&64u) &&
  !s.shot_progress && !s.keeper_area && !s.area_defense && !s.area_contact;
}
namespace {
bool is_lifecycle_loose_shot_defender_phase(const PhaseSessionState& s,
    bool include_contact_phases=true) noexcept {
 if(!s.lifecycle || !s.shot_flight || !s.shot_flight->loose_ball ||
    s.current.field.side!=0 || !s.action || s.action->action)
  return false;
 const auto p=s.phase;
 const bool pending_or_done=
  (p>=FieldSessionPhase::shot_pass_defenders_pending &&
   p<=FieldSessionPhase::shot_pass_defender_prepared) ||
  p==FieldSessionPhase::shot_pass_defenders_done;
 const bool active_contact=
  (p>=FieldSessionPhase::shot_pass_defender_compared &&
   p<=FieldSessionPhase::shot_pass_nonterminal_done) ||
  p==FieldSessionPhase::shot_pass_added_time ||
  p==FieldSessionPhase::shot_pass_period_end;
 return pending_or_done || (include_contact_phases && active_contact);
}
bool inactive_classic_choices_on_return(const PhaseSessionState& state) noexcept {
 const bool post_control_home_menu=state.action && !state.action->menu_route && !state.current.field.side &&
  !state.pending && !state.keeper_decision && !state.shot_progress && !state.ordinary_pass_defenses &&
  (state.phase==FieldSessionPhase::human_action_menu || state.phase==FieldSessionPhase::attack_choice_pending ||
   state.phase==FieldSessionPhase::ordinary_human_pass_target ||
   state.phase==FieldSessionPhase::ordinary_human_pass_confirmed ||
   state.phase==FieldSessionPhase::field_one_two_partner);
 return state.lifecycle && (state.human_defense_choices || state.keeper_menu_action) && !state.area_contact && !state.area_defense &&
  !state.keeper_area && !state.boundary_restart && (state.phase==FieldSessionPhase::field_one_two_partner || !state.area_ai_target) &&
  (post_control_home_menu ||
   is_lifecycle_loose_shot_defender_phase(state,false) ||
   state.phase==FieldSessionPhase::period_end ||
   state.phase==FieldSessionPhase::keeper_interaction ||
   state.phase==FieldSessionPhase::story_transition ||
   state.phase==FieldSessionPhase::special_callback ||
   state.phase==FieldSessionPhase::player_control || state.phase==FieldSessionPhase::ordinary_pass_control_entry ||
   state.phase==FieldSessionPhase::ball_recovery || state.phase==FieldSessionPhase::recovered_owner ||
   state.phase==FieldSessionPhase::keeper_area_recovered_owner ||
   state.phase==FieldSessionPhase::keeper_punch_recovery);
}
PhaseSessionState strip_retired_restart_control_bytes(const PhaseSessionState& state,
    bool keep_one_two_target=false) {
 auto active=state;active.boundary_restart.reset();
 if(!keep_one_two_target)active.area_ai_target.reset();
 active.area_contact.reset();
 active.keeper_menu_action.reset();
 active.keeper_decision.reset();
 if(!active.special_move_context || !active.special_move_context->menu ||
    active.special_move_context->menu->name_space!=SpecialMoveNamespace::field_defense)
  active.human_defense_choices.reset();
 active.clearance_race.reset();
 active.shot_flight.reset();active.ball_trajectory.reset();
 active.area_defender_cursor=0;active.area_sequence_result=255;
 if(!keep_one_two_target)active.area_special_cursor=0;
 return active;
}
bool inactive_special_cursor_state(const PhaseSessionState& s) noexcept {
    return s.lifecycle && s.area_special_cursor &&
        (s.area_special_cursor<=8 || s.area_special_cursor==64 || s.area_special_cursor==65) &&
        !s.area_special_pressed && !s.area_special_option && !s.area_special_decision;
}
bool is_normalized_saved_classic_control(const PhaseSessionState& s) noexcept {
    if(is_saved_classic_control(s))return true;
    if(!inactive_special_cursor_state(s) || !s.action || s.action->action>6 ||
       is_home_area_shot_continuation_state(s) || is_opponent_area_shot_session_continuation(s))
        return false;
    auto normalized=s;normalized.area_special_cursor=0;
    return is_saved_classic_control(normalized);
}
}
bool is_retained_defense_action_inactive(const PhaseSessionState& s) noexcept {
 if(is_saved_classic_direct_keeper(s))return true;
 if(is_classic_direct_keeper_result(s))return true;
 if(inactive_classic_choices_on_return(s))return true;
 if(is_saved_classic_field_pass(s))return true;
 if(is_classic_keeper_control(s))return true;
 if(is_normalized_saved_classic_control(s))return true;
 if(is_classic_area_dribble_control(s))return true;
 if(is_classic_keeper_event_recovery(s))return true;
 if(is_classic_keeper_event_tail(s) && !s.area_contact)return true;
 // Goal registration does not write043D. In particular the stunned keeper's
 // zero decision metadata is not a new physical defensive action.
 if(s.lifecycle && s.boundary_restart && !s.area_contact &&
    s.boundary_restart->caller==BoundaryRestartCaller::scored_goal)return true;
 if(s.lifecycle && (s.phase==FieldSessionPhase::period_end || is_classic_period_session_phase(s.phase)))return true;
 if(is_saved_classic_area_menu(s))return true;
 if(is_saved_classic_away_area_menu(s))return true;
 if(is_saved_classic_home_pass_target(s))return true;
 if(is_saved_classic_kickoff(s))return true;
 if(s.lifecycle && s.lifecycle->stage==ClassicMatchLifecycleStage::ending &&
    s.phase==FieldSessionPhase::match_result_pending)return true;
 // Original E233/firstE145 do not consume or overwrite43B/C/D/E.
 // A live chooser/contact supplies a new owner before interpreting them.
 if(s.lifecycle && s.action && !s.action->menu_route && s.control && s.recovery && s.scheduling && s.experience &&
    (s.phase==FieldSessionPhase::control_ready || s.phase==FieldSessionPhase::player_control ||
     s.phase==FieldSessionPhase::control_clock_pending || s.phase==FieldSessionPhase::field_round_pending ||
     s.phase==FieldSessionPhase::ai_cell_decision || s.phase==FieldSessionPhase::control_added_time ||
     s.phase==FieldSessionPhase::goal_area_action) &&
    !s.pending && !s.area_contact && !s.keeper_decision && !s.shot_progress && !s.keeper_area && !s.area_defense &&
    !s.ordinary_pass_defenses && !s.shot_flight && !s.ball_trajectory && !s.clearance_flight && !s.clearance_race &&
    !s.area_ai_target && !s.ordinary_pass_candidates && !s.ordinary_pass_recipient &&
    !s.human_pass_cursor)return true;
 // $8917/script12 records only the stunned comparison result. Its zero
 // decision metadata is not a store to the retained physical $043D byte.
 if(s.special_move_context && s.phase==FieldSessionPhase::stunned_keeper_decided)return true;
 if(is_special_flight_session_state(s) && s.phase==FieldSessionPhase::flight_contact_pending && !s.area_contact)return true;
 if((is_opponent_area_shot_session_state(s) ||
     (s.lifecycle && is_opponent_area_shot_session_continuation(s))) &&
    !s.area_contact && !s.keeper_decision)return true;
 const auto p=s.phase;
 // Inactive pre-turn $043D survives route2 action6 clearance preparation,
 // skipped/post-contact continuation, destination race, timeout recovery, and area recovery.
 if(s.lifecycle && p==FieldSessionPhase::keeper_area_recovered_owner &&
    !s.pending && !s.area_contact && !s.keeper_decision && !s.shot_progress)return true;
 if(s.lifecycle && s.action && s.action->menu_route==2 &&
    (s.action->action==6 || (s.action->action==4 && !s.current.field.side)) &&
    !s.pending && !s.area_contact && !s.keeper_decision && !s.shot_progress &&
    ((p>=FieldSessionPhase::keeper_area_ai_chosen && p<=FieldSessionPhase::keeper_area_recovery_ready) ||
     p==FieldSessionPhase::area_action6_destination_pending ||
     (p>=FieldSessionPhase::area_action6_race_winner && p<=FieldSessionPhase::area_action6_recovered_control) ||
     p==FieldSessionPhase::area_action6_control_ready))return true;
 // D67C's home aerial menu has a setup61A, while043D still belongs to
 // the preceding action. It is not a current goalkeeper choice.
 if(s.special_move_context && s.action && s.action->menu_route==1 && !s.current.field.side &&
    (p==FieldSessionPhase::human_action_menu || p==FieldSessionPhase::attack_choice_pending) &&
    !s.pending && !s.area_contact && !s.keeper_decision && !s.keeper_menu_action && !s.area_defense)return true;
 if((is_home_area_shot_session_state(s) ||
     (s.lifecycle && is_home_area_shot_continuation_state(s) &&
      p!=FieldSessionPhase::keeper_possession && p!=FieldSessionPhase::keeper_outlet_pending &&
      p!=FieldSessionPhase::keeper_outlet_entry)) &&
    !s.area_contact && !s.keeper_decision &&
    (!s.keeper_menu_action || s.lifecycle))return true;
 const bool loose_shot_idle=is_lifecycle_loose_shot_defender_phase(s,false);
 if(s.pending || s.area_contact || s.keeper_decision || (s.keeper_menu_action && (!s.lifecycle || (!is_field_shot_session_state(s) && !loose_shot_idle))) || s.shot_progress ||
    s.keeper_area || s.area_defense || s.ordinary_pass_defenses)return false;
 if(s.special_move_context && s.action && !s.action->menu_route && s.current.field.side==0 &&
    (p==FieldSessionPhase::action_menu_pending || p==FieldSessionPhase::human_action_menu ||
     p==FieldSessionPhase::attack_choice_pending))return true;
 if(s.special_move_context && s.action && !s.action->menu_route &&
    (p==FieldSessionPhase::ordinary_human_pass_target || p==FieldSessionPhase::ordinary_human_pass_confirmed))return true;
 if(s.boundary_restart)return p==FieldSessionPhase::control_ready || p==FieldSessionPhase::control_clock_pending ||
  p==FieldSessionPhase::field_round_pending || p==FieldSessionPhase::ai_cell_decision ||
  p==FieldSessionPhase::action_menu_pending || p==FieldSessionPhase::human_action_menu ||
  p==FieldSessionPhase::attack_choice_pending || p==FieldSessionPhase::field_contact_pending ||
  p==FieldSessionPhase::ordinary_human_pass_target || p==FieldSessionPhase::ordinary_human_pass_confirmed ||
  p==FieldSessionPhase::field_one_two_partner;
 if(is_field_encounter_session_phase(p))return true;
 if(p==FieldSessionPhase::field_one_two_partner || p==FieldSessionPhase::ordinary_human_pass_target ||
    p==FieldSessionPhase::ordinary_human_pass_confirmed)return true;
 if(is_field_shot_session_state(s))return p!=FieldSessionPhase::keeper_decided && !(p==FieldSessionPhase::keeper_presentation_pending &&
  s.current.field.side==11 && s.action->menu_route==4 && (s.action->cursor&128u));
 if(loose_shot_idle)return true;
 const bool field_control=p==FieldSessionPhase::player_control || p==FieldSessionPhase::keeper_interaction || p==FieldSessionPhase::control_ready ||
  p==FieldSessionPhase::control_clock_pending || p==FieldSessionPhase::field_round_pending ||
  p==FieldSessionPhase::ai_cell_decision || p==FieldSessionPhase::action_menu_pending ||
  p==FieldSessionPhase::human_action_menu || p==FieldSessionPhase::attack_choice_pending ||
  p==FieldSessionPhase::special_callback || p==FieldSessionPhase::period_end;
 if(p==FieldSessionPhase::player_control && s.saved_ball_flight_flag==1 && s.area_sequence_result==3 &&
    s.area_defender_cursor<s.current.field.selected_defenders &&
    (!s.scheduling || !s.recovery ||
     s.scheduling->selected_ids[s.area_defender_cursor]!=s.current.field.ball_owner ||
     s.recovery->opposing_player!=s.current.field.ball_owner))return false;
 if(field_control && s.action && s.action->action<=3 && s.control && s.recovery && s.scheduling && s.experience &&
    s.current.field.ball_owner>s.current.field.side && s.current.field.ball_owner<=s.current.field.side+10 &&
    !s.human_defense_choices && !s.shot_flight && !s.ball_trajectory && !s.clearance_flight && !s.clearance_race &&
    !s.area_ai_target && !s.ordinary_pass_candidates && !s.ordinary_pass_recipient && !s.human_pass_cursor)return true;
 return p>=FieldSessionPhase::ordinary_pass_flight_ready && p<=FieldSessionPhase::ordinary_free_pass_contest_winner;
}

void validate_session_lifecycle(const PhaseSessionState& state) {
    validate_lifecycle_context(state);
    if(state.special_move_context && state.special_move_context->retained_area_counter61a &&
       (!state.lifecycle || state.keeper_area || state.shot_flight || state.sampled_field_pass ||
        state.area_action4_restart_pass_counter))
        throw std::invalid_argument("Retained area61A needs a lifecycle and a unique physical owner");
}
void retain_session_area_counter(PhaseSessionState& state) {
    if(!state.keeper_area)return;
    if(!state.lifecycle || state.shot_flight || state.sampled_field_pass || state.area_action4_restart_pass_counter ||
       (state.special_move_context && state.special_move_context->retained_area_counter61a))
        throw std::invalid_argument("Area61A transfer requires its sole current physical owner");
    if(!state.special_move_context)state.special_move_context=SpecialMoveSessionContext{};
    state.special_move_context->retained_area_counter61a=state.keeper_area->selection_counter;
    state.keeper_area.reset();
}
void retire_session_area_counter_history(PhaseSessionState& state) noexcept {
    if(!state.special_move_context)return;
    state.special_move_context->retained_area_counter61a.reset();
    if(!has_special_move_context_data(*state.special_move_context))state.special_move_context.reset();
}
void validate_phase_session(const PhaseSessionState& state) {
    if(state.physical_ball_distance62b && !state.lifecycle)
        throw std::invalid_argument("Current physical ball history requires its Classic lifecycle owner");
    validate_session_campaign(state);
    validate_session_lifecycle(state);
    if(inactive_classic_choices_on_return(state)) {
        //606..60F are unread physical history at these possession/recovery
        //returns. Validate the current operation without making that history
        //an active legacy encounter; the saved original bytes remain intact.
        auto active=state;active.human_defense_choices.reset();active.keeper_menu_action.reset();
        validate_phase_session(active);return;
    }
    if(state.lifecycle && state.lifecycle->stage==ClassicMatchLifecycleStage::ending) {
        validate_classic_ending_session(state);return;
    }
    if(is_saved_classic_kickoff(state)){validate_saved_classic_kickoff(state);return;}
    if(is_saved_classic_field_pass(state)){validate_saved_classic_field_pass(state);return;}
    if(is_saved_classic_direct_keeper(state)){validate_saved_classic_direct_keeper(state);return;}
    if(is_classic_direct_keeper_result(state)){validate_classic_direct_keeper_result(state);return;}
    if(is_classic_area_dribble_control(state)){validate_classic_area_dribble_control(state);return;}
    if(is_saved_classic_control(state)){validate_saved_classic_control(state);return;}
    if(inactive_special_cursor_state(state) && state.action && state.action->action<=6 &&
       !is_home_area_shot_continuation_state(state) && !is_opponent_area_shot_session_continuation(state)) {
        // $D9DC / $D862 leave $0625 physically in RAM across return to control.
        auto normalized=state;normalized.area_special_cursor=0;
        if(is_saved_classic_control(normalized)){validate_saved_classic_control(normalized);return;}
    }
    if(is_classic_keeper_control(state)){validate_classic_keeper_control(state);return;}
    if(is_classic_keeper_event_recovery(state)){validate_classic_keeper_event_recovery(state);return;}
    if(is_classic_keeper_event_tail(state)){validate_classic_keeper_event_tail(state);return;}
    if(state.original_penalty) {
        validate_classic_original_penalty_state(state);return;
    }
    if(state.special_move_context) {
        const auto& context=*state.special_move_context;
        if(!has_special_move_context_data(context))
            throw std::invalid_argument("Empty special move context has no observed bytes");
        if(state.phase==FieldSessionPhase::keeper_decided && state.keeper_decision &&
           ((context.defense_effect445 && *context.defense_effect445!=state.keeper_decision->effect) ||
            (context.defense_subtype43e && *context.defense_subtype43e!=state.keeper_decision->defense_subtype)))
            throw std::invalid_argument("Keeper comparison contradicts its observed445 or43E alias");
        if(context.menu) {
            const auto& menu=*context.menu;validate_special_move_menu_state(menu);
            if(!state.action || !state.recovery ||
               (menu.uses_chooser && (!context.cursor622 || *context.cursor622!=menu.chooser.cursor)) ||
               menu.actor_slot<1 || menu.actor_slot>10 ||
               (menu.name_space==SpecialMoveNamespace::field_attack?
                ((state.phase!=FieldSessionPhase::attack_choice_pending &&
                  !(state.boundary_restart && state.phase==FieldSessionPhase::restart_action_poll)) ||
                 state.current.field.side ||
                 menu.actor_slot!=state.current.field.ball_owner || menu.action!=state.action->action):
                ((state.phase!=FieldSessionPhase::field_contact_pending &&
                  !(state.phase==FieldSessionPhase::keeper_area_defense_preparation &&
                    is_saved_classic_away_area_menu(state))) ||
                 state.current.field.side!=11)))
                throw std::invalid_argument("Special move menu disagrees with its current owning caller");
            if(menu.name_space==SpecialMoveNamespace::field_defense) {
                const auto slot=state.action->cursor;
                const bool away_area=state.phase==FieldSessionPhase::keeper_area_defense_preparation;
                if(!state.scheduling || (away_area?!state.area_defense:!state.human_defense_choices) ||
                   slot>=state.current.field.selected_defenders ||
                   slot>=state.scheduling->selected_ids.size() || state.scheduling->selected_ids[slot]!=menu.actor_slot ||
                   (away_area?state.area_defense->actions[slot]:state.human_defense_choices->actions[slot])!=menu.action ||
                   (menu.chooser.result && *menu.chooser.result!=128u &&
                    (!context.defense_subtype43e || *context.defense_subtype43e!=*menu.chooser.result)))
                    throw std::invalid_argument("Special defense menu lost its selected defender or raw return");
            } else {
                const auto raw=menu.normalized_subtype?*menu.normalized_subtype:
                    menu.chooser.result && *menu.chooser.result!=128u?*menu.chooser.result:std::uint8_t{0};
                if(menu.stage==SpecialMoveMenuStage::story_prepared?
                   ((state.recovery->attack_subtype&64u) || (state.recovery->attack_subtype&63u)!=raw):
                   state.recovery->attack_subtype!=raw)
                    throw std::invalid_argument("Special attack menu lost its actual subtype store");
                if(menu.normalized_subtype && *menu.selected_raw_subtype<3 &&
                   *menu.normalized_subtype!=state.recovery->ball_variant)
                    throw std::invalid_argument("Special shot normalization disagrees with the current ball variant");
            }
            if(menu.inspection && (!context.move_cost43f || *context.move_cost43f!=menu.inspection->raw_cost ||
               !context.prepared_strength32 ||
               (menu.name_space==SpecialMoveNamespace::field_attack?
                (state.action->move_effect!=menu.inspection->effect || state.action->move_flags!=menu.inspection->flags):
                (!context.defense_effect445 || *context.defense_effect445!=menu.inspection->effect))))
                throw std::invalid_argument("Special move inspection lost its actual loader writes");
        }
    }
    if(is_saved_classic_away_area_menu(state)){
        if(state.special_move_context && state.special_move_context->menu) {
            auto outer=state;outer.special_move_context->menu.reset();outer.special_move_context->prepared_strength32.reset();
            if(inactive_special_cursor_state(outer))outer.area_special_cursor=0;
            validate_saved_classic_away_area_menu(outer);return;
        }
        if(inactive_special_cursor_state(state)) {
            auto normalized=state;normalized.area_special_cursor=0;validate_saved_classic_away_area_menu(normalized);return;
        }
        validate_saved_classic_away_area_menu(state);return;
    }
    if(is_saved_classic_area_menu(state)){validate_saved_classic_area_menu(state);return;}
    if(is_saved_classic_home_pass_target(state)){validate_saved_classic_home_pass_target(state);return;}
    if(state.boundary_restart)validate_restart_context_structure(*state.boundary_restart);
    if(state.boundary_restart && state.phase==FieldSessionPhase::keeper_outlet_pending) {
        const auto& c=*state.boundary_restart;const auto& f=state.current.field;
        if(c.caller!=BoundaryRestartCaller::keeper_outlet || c.scored_goal || c.foul_formation || c.saved_variant44e ||
           !c.recipient5fc || *c.recipient5fc<=f.side || *c.recipient5fc>f.side+10 ||
           !state.action || !state.recovery || state.action->action!=1 || state.recovery->ball_variant<1 || state.recovery->ball_variant>2 ||
           (c.target_candidates && (c.target_candidates->known_mask&~15u)))
            throw std::invalid_argument("Keeper outlet pending requires its actual DDFD recipient and ordinary pass");
        auto active=state;active.boundary_restart.reset();active.phase=FieldSessionPhase::keeper_possession;
        validate_session_keeper_outcome_handoff(active);return;
    }
    if(state.boundary_restart && state.clearance_race)validate_restart_race_bytes(state);
    if(state.boundary_restart && state.boundary_restart->caller!=BoundaryRestartCaller::goal_foul &&
       state.area_ai_target && state.area_ai_target->recipient==255 && state.shot_flight && state.ball_trajectory &&
       state.saved_ball_flight_flag==1 && state.ball_trajectory->flags==1 &&
       !(state.area_contact && state.area_contact->result==2 && state.area_sequence_result==2) &&
       state.shot_flight->counter==(state.boundary_restart->caller==BoundaryRestartCaller::throw_in?0:
        state.boundary_restart->caller==BoundaryRestartCaller::corner?77:255) &&
       (state.phase==FieldSessionPhase::restart_free_timeout_pending || state.phase==FieldSessionPhase::restart_free_recovery_entry ||
        state.phase==FieldSessionPhase::restart_area_entry || state.phase==FieldSessionPhase::restart_possession_pending ||
        state.phase==FieldSessionPhase::restart_control_entry)) {
        validate_restart_free_return(state);return;
    }
    if(state.boundary_restart && state.boundary_restart->scored_goal &&
       (state.phase==FieldSessionPhase::goal_celebration_pending || state.phase==FieldSessionPhase::restart_options ||
        state.phase==FieldSessionPhase::restart_tactics || state.phase==FieldSessionPhase::restart_options_done ||
        (state.phase>=FieldSessionPhase::goal_kickoff_pending && state.phase<=FieldSessionPhase::kickoff_control_pending))) {
        validate_scored_restart(state);return;
    }
    if(state.boundary_restart && state.boundary_restart->scored_goal)
        throw std::invalid_argument("Scored restart caller is outside its goal/options/kickoff operation");
    if(state.boundary_restart && state.shot_flight && state.shot_flight->loose_ball && state.action && !state.action->action &&
       (state.phase==FieldSessionPhase::restart_area_entry || state.phase==FieldSessionPhase::restart_possession_pending ||
        state.phase==FieldSessionPhase::restart_control_entry)) {
        const auto& f=state.current.field;
        if((state.boundary_restart->caller!=BoundaryRestartCaller::corner && state.boundary_restart->caller!=BoundaryRestartCaller::field_foul) ||
           (f.side!=0 && f.side!=11) || f.ball_owner<=f.side || f.ball_owner>f.side+10 ||
           f.elapsed || !state.recovery || !state.control || !state.scheduling || !state.experience ||
           state.recovery->ball_variant<1 || state.recovery->ball_variant>2 || state.saved_ball_flight_flag ||
           !state.ball_trajectory || state.ball_trajectory->flags ||
           (state.ball_trajectory->x>>8)!=f.ball_x || (state.ball_trajectory->y>>8)!=f.ball_y ||
           f.ball_x<48 || f.ball_x>=208 || f.ball_y<80 || f.ball_y>=176)
            throw std::invalid_argument("Loose restart shot return lost actual8BE5 owner, flight carry or physical position");
        validate_experience_state(*state.experience);return;
    }
    if(state.boundary_restart && !state.keeper_menu_action && !state.keeper_decision &&
       !state.area_contact && (!state.human_defense_choices || state.lifecycle) && is_session_keeper_outcome_handoff(state)) {
        auto active=state;active.boundary_restart.reset();
        validate_session_keeper_outcome_handoff(active);return;
    }
    if(state.boundary_restart && !state.shot_flight && !state.area_ai_target && !state.area_contact &&
       !state.keeper_decision && !state.keeper_menu_action && (!state.human_defense_choices || state.lifecycle) &&
       (state.phase==FieldSessionPhase::restart_area_entry || state.phase==FieldSessionPhase::restart_possession_pending ||
        state.phase==FieldSessionPhase::restart_control_entry)) {
        auto active=state;active.boundary_restart.reset();active.phase=FieldSessionPhase::recovered_owner;
        validate_session_keeper_outcome_handoff(active);return;
    }
    if(state.boundary_restart && state.boundary_restart->foul_formation) {
        const auto& c=*state.boundary_restart;const auto formation=*c.foul_formation;
        if((c.caller==BoundaryRestartCaller::field_foul?formation>4:
            c.caller==BoundaryRestartCaller::goal_foul?formation!=5:true))
            throw std::invalid_argument("Foul continuation has an invalid owning formation branch");
    }
    if(!state.boundary_restart && state.phase>=FieldSessionPhase::player21_corner_setup &&
       state.phase<=FieldSessionPhase::player21_corner_clocked) {
        const auto& f=state.current.field;const auto p=state.phase;
        if(!state.action || !state.recovery || !state.control || !state.experience || !state.scheduling ||
           f.side!=11 || f.ball_owner>21 || state.recovery->ball_variant || f.selected_defenders ||
           state.control->controlled_player<1 || state.control->controlled_player>10 ||
           (state.control->facing!=0 && state.control->facing!=64) || state.recovery->opposing_player>21 ||
           state.area_defender_cursor>5 || state.saved_ball_flight_flag>1 ||
           (state.area_sequence_result>4 && state.area_sequence_result!=255) || state.action->menu_route>=6 ||
           (p!=FieldSessionPhase::player21_corner_setup && state.action->cursor!=6 && state.action->cursor!=7) ||
           (p>=FieldSessionPhase::player21_corner_taker_chosen &&
            (f.ball_owner<=f.side || f.ball_owner>f.side+10 || state.action->action>1)))
            throw std::invalid_argument("Invalid legacy corner operation context");
        if(p<=FieldSessionPhase::player21_corner_taker_chosen) {
            if(f.ball_x>=48 || (f.ball_cell>=240 && f.ball_cell!=255))
                throw std::invalid_argument("Legacy away corner requires its actual out-of-play entry");
        } else {
            const auto& taker=f.motion[field_motion_index(f.ball_owner)];
            if(f.ball_cell>=240 || f.ball_cell!=field_cell_at(f.ball_x,f.ball_y) ||
               f.ball_x!=(taker.x>>8) || f.ball_y!=(taker.y>>8))
                throw std::invalid_argument("Legacy corner formation lost the actual current taker position");
        }
        for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)
            throw std::invalid_argument("Invalid legacy corner team shape");
        for(auto id:state.scheduling->selected_ids)if(id)
            throw std::invalid_argument("Legacy corner retains an active defender slot");
        validate_experience_state(*state.experience);return;
    }
    if(state.boundary_restart && state.boundary_restart->caller==BoundaryRestartCaller::goal_foul &&
       state.phase>=FieldSessionPhase::goal_kickoff_pending && state.phase<=FieldSessionPhase::kickoff_control_pending) {
        validate_goal_foul_kickoff(state);return;
    }
    if(state.boundary_restart &&
       ((state.phase>=FieldSessionPhase::restart_shot_keeper_entry && state.phase<=FieldSessionPhase::restart_shot_stunned_keeper_entry) ||
        state.phase==FieldSessionPhase::restart_shot_loose_pending ||
        (state.phase>=FieldSessionPhase::shot_keeper_entry && state.phase<=FieldSessionPhase::keeper_decided))) {
        validate_restart_shot_keeper(state);return;
    }
    if(state.boundary_restart && state.phase==FieldSessionPhase::keeper_area_prepared) {
        const auto& f=state.current.field;
        const bool goal_recovery=state.boundary_restart->caller==BoundaryRestartCaller::goal_foul &&
         state.area_contact && state.area_sequence_result>=1 && state.area_sequence_result<=2 &&
         state.area_contact->result==state.area_sequence_result;
        const bool wall_recovery=state.boundary_restart->caller==BoundaryRestartCaller::field_foul &&
         state.boundary_restart->foul_formation && state.action && !state.action->action &&
         state.area_contact && !state.area_contact->defense_action && state.area_sequence_result==2 &&
         state.area_contact->result==2;
        const bool keeper_recovery=!state.shot_flight && !state.area_ai_target && !state.area_contact &&
         state.area_sequence_result>=2 && state.area_sequence_result<=3;
        const bool blocked=goal_recovery || keeper_recovery || (state.shot_flight && state.shot_flight->loose_ball && state.action && !state.action->action) ||
         (state.area_contact && state.area_contact->result==2 && state.area_sequence_result==2);
        if((f.side!=0 && f.side!=11) || f.ball_owner<=f.side || f.ball_owner>f.side+10 ||
           !state.control || !state.recovery || !state.action || !state.experience || !state.scheduling ||
           !state.keeper_area || state.keeper_area->selection_counter!=255 ||
           !in_field_goal_area(f.ball_x,f.ball_y) || (!blocked && f.ball_cell!=field_cell_at(f.ball_x,f.ball_y)) ||
           state.action->menu_route!=(((f.ball_x<80?0:11)==f.side)?2:1) ||
           state.recovery->ball_variant<1 || state.recovery->ball_variant>2 ||
           f.selected_defenders>(f.side?4u:5u) || state.area_defense || state.pending || state.shot_progress ||
           (state.shot_flight && state.shot_flight->counter!=255) ||
           (state.ball_trajectory && ((state.ball_trajectory->x>>8)!=f.ball_x || (state.ball_trajectory->y>>8)!=f.ball_y)))
            throw std::invalid_argument("Restart area setup lost actual8B4A output or current physical bytes");
        for(unsigned i=0;i<state.scheduling->selected_ids.size();++i) {
            const auto id=state.scheduling->selected_ids[i],opposing=static_cast<std::uint8_t>(f.side^11u);
            if(i<f.selected_defenders?((goal_recovery || wall_recovery)?id>21:(id<=opposing || id>opposing+10)):(!state.lifecycle && id!=0))
                throw std::invalid_argument("Restart area setup has an invalid active opposing prefix");
        }
        validate_experience_state(*state.experience);return;
    }
    if(state.boundary_restart &&
       (state.phase==FieldSessionPhase::control_ready || state.phase==FieldSessionPhase::control_clock_pending ||
        state.phase==FieldSessionPhase::control_added_time || state.phase==FieldSessionPhase::field_round_pending ||
        state.phase==FieldSessionPhase::ai_cell_decision ||
        state.phase==FieldSessionPhase::action_menu_pending || state.phase==FieldSessionPhase::human_action_menu ||
        state.phase==FieldSessionPhase::attack_choice_pending || state.phase==FieldSessionPhase::field_contact_pending ||
        state.phase==FieldSessionPhase::ordinary_human_pass_target || state.phase==FieldSessionPhase::ordinary_human_pass_confirmed ||
        state.phase==FieldSessionPhase::field_one_two_partner)) {
        if(!state.control || !state.recovery || !state.scheduling || !state.experience || !state.action ||
           static_cast<unsigned>(state.boundary_restart->caller)>static_cast<unsigned>(BoundaryRestartCaller::scored_goal) ||
           state.boundary_restart->saved_variant44e ||
           state.current.field.ball_owner<=state.current.field.side ||
           state.current.field.ball_owner>state.current.field.side+10 ||
           ((state.phase==FieldSessionPhase::control_ready || state.phase==FieldSessionPhase::control_clock_pending ||
             state.phase==FieldSessionPhase::control_added_time || state.phase==FieldSessionPhase::field_round_pending ||
             state.phase==FieldSessionPhase::ai_cell_decision) && state.current.field.selected_defenders) ||
           state.recovery->ball_variant || state.current.field.ball_cell!=field_cell_at(state.current.field.ball_x,state.current.field.ball_y) ||
           (state.ball_trajectory && ((state.ball_trajectory->x>>8)!=state.current.field.ball_x ||
             (state.ball_trajectory->y>>8)!=state.current.field.ball_y)))
            throw std::invalid_argument("Restart control return has incoherent current carrier bytes");
        // These contexts retain physical bytes after their caller has returned.
        // Validate the current control operation without treating them as active.
        validate_phase_session(strip_retired_restart_control_bytes(state,state.phase==FieldSessionPhase::field_one_two_partner));return;
    }
    if(state.boundary_restart &&
       (state.boundary_restart->caller==BoundaryRestartCaller::goal_kick ||
        state.boundary_restart->caller==BoundaryRestartCaller::corner ||
        state.boundary_restart->caller==BoundaryRestartCaller::field_foul ||
        state.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet) &&
       state.area_contact && state.area_contact->result==2 &&
       (state.phase==FieldSessionPhase::restart_possession_pending || state.phase==FieldSessionPhase::restart_control_entry)) {
        auto recovery=state;recovery.phase=FieldSessionPhase::restart_area_entry;
        validate_boundary_restart_session(recovery);return;
    }
    if(state.lifecycle && state.boundary_restart && state.phase==FieldSessionPhase::period_end &&
       !state.boundary_restart->scored_goal && state.control && state.recovery && state.action &&
       state.scheduling && state.experience &&
       static_cast<unsigned>(state.boundary_restart->caller)<=static_cast<unsigned>(BoundaryRestartCaller::scored_goal) &&
       !state.boundary_restart->saved_variant44e &&
       !state.keeper_area && !state.area_defense && !state.pending && !state.shot_progress &&
       !state.current.clock.remaining && !state.current.field.selected_defenders &&
       !state.recovery->ball_variant && state.current.field.elapsed<=1 &&
       state.current.field.ball_owner>state.current.field.side &&
       state.current.field.ball_owner<=state.current.field.side+10 &&
       state.current.field.ball_cell<240 &&
       state.current.field.ball_cell==field_cell_at(state.current.field.ball_x,state.current.field.ball_y) &&
       (!state.ball_trajectory || ((state.ball_trajectory->x>>8)==state.current.field.ball_x &&
         (state.ball_trajectory->y>>8)==state.current.field.ball_y)) &&
       !(state.boundary_restart->caller==BoundaryRestartCaller::goal_foul &&
         state.boundary_restart->foul_formation==5 && state.area_contact && state.action->menu_route==5)) {
        validate_phase_session(strip_retired_restart_control_bytes(state));return;
    }
    if(state.boundary_restart) {validate_boundary_restart_session(state);return;}
    if(state.phase==FieldSessionPhase::boundary_restart && state.control && state.action &&
       state.recovery && state.scheduling && state.experience) {
        const auto& f=state.current.field;
        if((f.side!=0 && f.side!=11) || f.ball_owner>21 || f.selected_defenders>5 ||
           (f.ball_x>=48 && f.ball_x<208 && f.ball_y>=80 && f.ball_y<176) ||
           (f.ball_cell>=240 && f.ball_cell!=255) || state.action->action>9 || state.action->menu_route>=6 ||
           state.control->controlled_player<1 || state.control->controlled_player>10 ||
           (state.control->facing!=0 && state.control->facing!=64) || state.recovery->ball_variant>2 ||
           state.recovery->opposing_player>21 || (!state.lifecycle && state.area_defender_cursor>5) || state.saved_ball_flight_flag>1 ||
           (state.area_sequence_result>4 && state.area_sequence_result!=255))
            throw std::invalid_argument("Invalid physical out-of-play entry");
        for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)
            throw std::invalid_argument("Invalid out-of-play team shape");
        for(unsigned i=0;i<state.scheduling->selected_ids.size();++i)
            if(i<f.selected_defenders?state.scheduling->selected_ids[i]>21:(!state.lifecycle && state.scheduling->selected_ids[i]!=0))
                throw std::invalid_argument("Invalid out-of-play prefix slots");
        // 8CA4 consumes the boundary coordinates and caller mode. Previously
        // prepared target/contact/flight bytes are inactive and survive entry.
        validate_experience_state(*state.experience);return;
    }
    if(state.special_move_context && state.action && state.action->menu_route==1 &&
       (state.phase==FieldSessionPhase::human_action_menu || state.phase==FieldSessionPhase::attack_choice_pending)) {
        const auto& f=state.current.field;const auto opposing=static_cast<std::uint8_t>(f.side^11u);
        if(f.side || f.ball_owner<1 || f.ball_owner>10 || !state.control || !state.recovery || !state.scheduling ||
           !state.experience || !state.keeper_area || state.keeper_area->selection_counter!=255 ||
           f.selected_defenders>5 || state.action->action>6 || !state.recovery->ball_variant || state.recovery->ball_variant>2 ||
           state.recovery->opposing_player>21 || !in_field_goal_area(f.ball_x,f.ball_y) ||
           f.ball_cell>=240 || f.ball_cell!=field_cell_at(f.ball_x,f.ball_y) ||
           state.control->controlled_player<1 || state.control->controlled_player>10 ||
           (state.control->facing!=0 && state.control->facing!=64) || state.pending || state.shot_progress ||
           state.area_defense || state.area_contact || state.keeper_decision || state.keeper_menu_action ||
           state.human_pass_cursor || state.ordinary_pass_candidates || state.ordinary_pass_recipient ||
           state.ordinary_pass_defenses || state.restart_options || state.clearance_flight || state.clearance_race ||
           (state.ball_trajectory && ((state.ball_trajectory->x>>8)!=f.ball_x || (state.ball_trajectory->y>>8)!=f.ball_y)))
            throw std::invalid_argument("Home area menu lost its current aerial-shot caller or captured setup");
        for(unsigned i=0;i<state.scheduling->selected_ids.size();++i) {
            const auto id=state.scheduling->selected_ids[i];
            if(i<f.selected_defenders?(id<opposing || id>opposing+10):(!state.lifecycle && id!=0))
                throw std::invalid_argument("Home area menu lost its opposing keeper/field prefix");
        }
        for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)
            throw std::invalid_argument("Invalid home area menu team shape");
        validate_experience_state(*state.experience);return;
    }
    if(state.special_move_context && state.action && !state.action->menu_route &&
       (state.phase==FieldSessionPhase::action_menu_pending || state.phase==FieldSessionPhase::human_action_menu ||
        state.phase==FieldSessionPhase::attack_choice_pending)) {
        const auto& f=state.current.field;
        if(f.side || f.ball_owner<1 || f.ball_owner>10 || !state.control || !state.recovery ||
           !state.scheduling || !state.experience || f.selected_defenders>5 ||
           (state.phase==FieldSessionPhase::attack_choice_pending?state.action->action>3:state.action->action>9) ||
           state.control->controlled_player<1 || state.control->controlled_player>10 ||
           (state.control->facing!=0 && state.control->facing!=64) || state.recovery->ball_variant>2 ||
           state.recovery->opposing_player>21 || f.ball_cell>=240 ||
           f.ball_cell!=field_cell_at(f.ball_x,f.ball_y) || state.saved_ball_flight_flag>1 ||
           state.pending || state.shot_progress || state.shot_flight || state.ball_trajectory ||
           state.keeper_area || state.area_defense || state.area_contact || state.area_ai_target ||
           state.keeper_decision || state.keeper_menu_action || state.restart_options || state.clearance_flight ||
           state.clearance_race || state.human_pass_cursor || state.ordinary_pass_candidates ||
           state.ordinary_pass_recipient || state.ordinary_pass_defenses)
            throw std::invalid_argument("Special field menu lost its current carrier and owning action context");
        for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)
            throw std::invalid_argument("Invalid special field menu team shape");
        for(unsigned i=0;i<state.scheduling->selected_ids.size();++i) {
            const auto id=state.scheduling->selected_ids[i];
            if(i<f.selected_defenders?(id<12 || id>21):(!state.lifecycle && id!=0))
                throw std::invalid_argument("Invalid selected prefix at the special field menu");
        }
        // 0606/060B and043D are inactive history until8047/805F owns them.
        // D67C and its menu/loader must retain every unconsumed raw byte.
        validate_experience_state(*state.experience);return;
    }
    if(state.special_move_context && state.action && !state.action->menu_route &&
       (state.phase==FieldSessionPhase::ordinary_human_pass_target || state.phase==FieldSessionPhase::ordinary_human_pass_confirmed) &&
       state.current.field.ball_owner>state.current.field.side) {
        const auto& f=state.current.field;
        const bool confirmed=state.phase==FieldSessionPhase::ordinary_human_pass_confirmed;
        if(f.side || f.ball_owner>10 || !state.control || !state.recovery || !state.scheduling || !state.experience ||
           state.action->action!=1 || state.recovery->attack_subtype>=64 || state.current.clock.ball_mode!=129 ||
           !state.human_pass_cursor || *state.human_pass_cursor>=240 || state.human_pass_steps ||
           !state.ordinary_pass_candidates || bool(state.ordinary_pass_recipient)!=confirmed ||
           f.selected_defenders>5 || f.ball_cell>=240 || f.ball_cell!=field_cell_at(f.ball_x,f.ball_y) ||
           (f.motion[field_motion_index(f.ball_owner)].x>>8)!=f.ball_x ||
           (f.motion[field_motion_index(f.ball_owner)].y>>8)!=f.ball_y || state.ordinary_pass_defenses ||
           state.area_contact || state.shot_progress || state.shot_flight || state.ball_trajectory || state.pending ||
           state.keeper_area || state.area_defense || state.keeper_decision || state.keeper_menu_action ||
           state.restart_options || state.clearance_flight || state.clearance_race)
            throw std::invalid_argument("Selected field pass lost its current target or pre-energy action context");
        const auto& context=*state.ordinary_pass_candidates;const auto& candidates=context.candidates;
        if(candidates.count>4 || candidates.allied_count>candidates.count ||
           (!context.scanned && (candidates.count || candidates.allied_count)) ||
           (candidates.allied_count && candidates.allied_count!=candidates.count))
            throw std::invalid_argument("Invalid selected pass candidate counts");
        for(unsigned i=0;i<candidates.ids.size();++i) {
            const auto id=candidates.ids[i];
            if(i>=candidates.count?id!=0:id==f.ball_owner || !id || id>21 || id==11 ||
               (i && id<=candidates.ids[i-1]) || ((i<candidates.allied_count)!=(id<11)))
                throw std::invalid_argument("Selected pass candidates lost their ordered home/opponent prefix");
        }
        if(confirmed) {
            bool found=*state.ordinary_pass_recipient==255 && !candidates.allied_count;
            for(unsigned i=0;i<candidates.allied_count;++i)if(candidates.ids[i]==*state.ordinary_pass_recipient)found=true;
            if(!found)throw std::invalid_argument("Selected pass recipient is absent from its actual candidate list");
        }
        for(unsigned i=0;i<state.scheduling->selected_ids.size();++i) {
            const auto id=state.scheduling->selected_ids[i];
            if(i<f.selected_defenders?(id<12 || id>21):(!state.lifecycle && id!=0))
                throw std::invalid_argument("Selected pass has an invalid opposing defender prefix");
        }
        validate_experience_state(*state.experience);return;
    }
    if(is_special_flight_session_state(state)) {validate_special_flight_session_state(state);return;}
    if(is_special_flight_terminal_state(state)) {validate_special_flight_terminal_state(state);return;}
    if(is_opponent_area_shot_session_state(state)) {validate_opponent_area_shot_session_state(state);return;}
    if(is_opponent_area_shot_session_continuation(state)) {validate_opponent_area_shot_session_continuation(state);return;}
    if(is_home_area_shot_session_state(state)) {validate_home_area_shot_session_state(state);return;}
    if(is_home_area_shot_continuation_state(state)) {validate_home_area_shot_continuation_state(state);return;}
    if(state.phase==FieldSessionPhase::field_one_two_partner) {validate_field_one_two_partner(state);return;}
    if(is_field_encounter_session_phase(state.phase)) {validate_field_encounter_session(state);return;}
    if(is_field_shot_session_state(state)) {validate_field_shot_session(state);return;}
    if(state.phase==FieldSessionPhase::field_contact_pending && state.human_defense_choices) {
        auto menu=state;menu.phase=FieldSessionPhase::field_defense_menu;validate_field_encounter_session(menu);return;
    }
    if(state.phase==FieldSessionPhase::pass_contact_added_time) {validate_pending_pass_clock(state);return;}
    if(state.phase==FieldSessionPhase::route1_defender_presentation_pending || state.phase==FieldSessionPhase::route1_defender_wait_pending) {
        auto entry=state;entry.phase=FieldSessionPhase::keeper_area_defense_entry;
        if(!entry.control)throw std::invalid_argument("Missing route1 defender control");
        entry.control->motion_requested=2;validate_phase_session(entry);
        if(!is_route1_pending_presentation_boundary(state) || state.recovery->opposing_player!=0 || state.area_defender_cursor!=0 ||
           state.control->motion_requested!=(state.phase==FieldSessionPhase::route1_defender_presentation_pending ? 2 : 0))
            throw std::invalid_argument("Unsupported route1 defender presentation boundary");
        return;
    }
    if(state.phase==FieldSessionPhase::route1_shot_presentation_pending) {
        auto prepared=state;prepared.phase=FieldSessionPhase::keeper_area_attack_prepared;
        validate_phase_session(prepared);
        if(!is_route1_pending_presentation_boundary(state))
            throw std::invalid_argument("Unsupported pending route1 shot presentation");
        return;
    }
    if(state.saved_ball_flight_flag>1)throw std::invalid_argument("Unsupported saved ball flight flag");
    if ((state.current.field.side != 0 && state.current.field.side != 11) ||
        state.current.field.ball_owner > 21)
        throw std::invalid_argument("Unsupported phase session state");
    const auto phase = static_cast<unsigned>(state.phase);
    if(is_classic_period_session_phase(state.phase) || is_classic_interval_kickoff(state)) {validate_classic_period_session(state);return;}
    if(is_session_keeper_outcome_handoff(state)) {validate_session_keeper_outcome_handoff(state);return;}
    if(is_general_keeper_session_state(state)) {validate_general_keeper_session_state(state);return;}
    if(is_opponent_area_shot_terminal_state(state)) {validate_opponent_area_shot_terminal_state(state);return;}
    if(is_opponent_area_shot_continuation_state(state)) {validate_opponent_area_shot_continuation_state(state);return;}
    if(phase>=81 && phase<=93 && state.current.field.side==11 && state.action && state.action->action==0 && state.area_defense) {
        validate_opponent_area_shot(state);return;
    }
    const bool player14_pass=phase>=256 && phase<=261;
    const bool player19_return_shot=phase>=262 && phase<=267;
    const bool player19_return_keeper=phase>=268 && phase<=275;
    const bool player19_goal_possession=phase==274 || phase==275;
    const bool score23_human_pass=phase>=276 && phase<=284;
    const bool score23_defender=phase>=280 && phase<=284;
    const bool score23_shot_preflight=phase>=285 && phase<=290;
    const bool score23_shot_flight=phase>=291 && phase<=294;
    const bool score23_keeper=phase>=295 && phase<=302;
    const bool score23_opponent_shot=score23_shot_preflight || score23_shot_flight || score23_keeper;
    const bool score24_dribble=phase>=303 && phase<=309;
    const bool score25_human_pass=phase>=310 && phase<=326;
    const bool score36_human_pass=score25_human_pass && state.score && state.score->left_goals==3 && state.score->right_goals==6;
    const bool score25_shot=phase>=327 && phase<=330;
    const bool ordinary_human_target=phase>=331 && phase<=344;
    const bool area_human_pass=state.keeper_area && state.action && state.action->menu_route==2;
    const bool paused_result4_pass=phase==337 && state.area_sequence_result==4 && state.area_contact && state.area_contact->result==0;
    const bool mixed_ordinary_ball_mode=(phase>=333 && phase<=341) && (area_human_pass || paused_result4_pass);
    if (state.ordinary_pass_candidates && !ordinary_human_target)
        throw std::invalid_argument("Ordinary pass candidate context requires the target phase");
    if (bool(state.ordinary_pass_recipient) != (phase>=332 && phase<=344))
        throw std::invalid_argument("Ordinary pass recipient requires the confirmed target phase");
    if (bool(state.ordinary_pass_defenses) != (phase>=333 && phase<=344))
        throw std::invalid_argument("Ordinary pass defense context requires its selection phase");
    const bool score35_opponent_shot=state.score && state.score->left_goals==3 && (state.score->right_goals==5 || (phase>=300 && state.score->right_goals==6));
    const bool player17_score24=state.score && state.score->left_goals==2 && state.score->right_goals==(phase>=300 ? 5 : 4);
    const bool player17_keeper=score23_keeper && player17_score24;
    const bool postgoal_opponent_action=phase>=392 && phase<=414;
    const bool extended_opponent=player14_pass || player19_return_shot || player19_return_keeper || score23_opponent_shot || postgoal_opponent_action;
    if(phase>255 && !(phase>=415 && phase<=517) && !(phase>=345 && phase<=391) && !extended_opponent && !score23_human_pass && !score24_dribble && !score25_human_pass && !score25_shot && !ordinary_human_target)throw std::invalid_argument("Unsupported extended phase session state");
    if (ordinary_human_target) {
        const auto& field = state.current.field;
        if (!state.action || !state.recovery || !state.control || !state.experience || !state.scheduling ||
            !state.human_pass_cursor || state.human_pass_steps || field.side != 0 || (!field.ball_owner ? phase != 331 : field.ball_owner > 10) || field.selected_defenders > 5 ||
            state.action->action != 1 || (state.action->menu_route != 0 && !area_human_pass) || (phase <= 332 ? state.current.clock.ball_mode != 129 : mixed_ordinary_ball_mode ? (state.current.clock.ball_mode != 0 && state.current.clock.ball_mode != 129) : state.current.clock.ball_mode != 0) ||
            (state.special_move_context && phase<=332?state.recovery->attack_subtype>=64:
             phase>=335 ? (state.recovery->attack_subtype != 0 && state.recovery->attack_subtype != 128) : state.recovery->attack_subtype != 0) || *state.human_pass_cursor >= 240 ||
            field_cell_at(field.ball_x, field.ball_y) != field.ball_cell ||
            (!field.ball_owner ? field.keepers[0].penalty_duration != field.ball_x :
             ((field.motion[field_motion_index(field.ball_owner)].x >> 8) != field.ball_x ||
              (field.motion[field_motion_index(field.ball_owner)].y >> 8) != field.ball_y)))
            throw std::invalid_argument("Invalid ordinary human pass target boundary");
        for (unsigned i = 0; i < field.selected_defenders; ++i)
            if (state.scheduling->selected_ids[i] < 12 || state.scheduling->selected_ids[i] > 21)
                throw std::invalid_argument("Ordinary pass target requires opposing field defenders");
        if (state.ordinary_pass_candidates) {
            const auto& context = *state.ordinary_pass_candidates;
            const auto& candidates = context.candidates;
            if (candidates.count > 4 || candidates.allied_count > candidates.count ||
                (!context.scanned && (candidates.count || candidates.allied_count)))
                throw std::invalid_argument("Invalid ordinary pass candidate counts");
            for (unsigned i = 0; i < 4; ++i) {
                const auto id = candidates.ids[i];
                if (i >= candidates.count) {
                    if (id) throw std::invalid_argument("Unused pass candidates must be zero");
                } else if (id == field.ball_owner || id == 0 || id == 11 || id > 21 ||
                           (i && id <= candidates.ids[i-1]) ||
                           ((i < candidates.allied_count) != (id < 11)))
                    throw std::invalid_argument("Invalid ordinary pass candidate prefix");
            }
            if (candidates.allied_count && candidates.allied_count != candidates.count)
                throw std::invalid_argument("Allied pass candidates exclude opponents");
        }
        if (phase>=332) {
            if (!state.ordinary_pass_candidates)
                throw std::invalid_argument("Confirmed ordinary pass requires known candidates");
            const auto& candidates = state.ordinary_pass_candidates->candidates;
            bool allowed=!candidates.allied_count && *state.ordinary_pass_recipient==255;
            for(unsigned i=0;i<candidates.allied_count;++i)if(candidates.ids[i]==*state.ordinary_pass_recipient)allowed=true;
            if (!allowed && !paused_result4_pass)
                throw std::invalid_argument("Confirmed ordinary pass recipient disagrees with saved candidates");
        }
        const bool exhausted_ordinary_pass=(phase>=342 && phase<=344) && field.selected_defenders>0 && state.area_defender_cursor==field.selected_defenders;
        const auto active_defender_cursor=exhausted_ordinary_pass ? unsigned(field.selected_defenders-1u) : unsigned(state.area_defender_cursor);
        if (state.ordinary_pass_defenses) {
            const auto& defense = *state.ordinary_pass_defenses;
            if ((!field.selected_defenders && phase!=335) || defense.count > field.selected_defenders ||
                (phase==333 && defense.count >= field.selected_defenders) ||
                (phase>=334 && defense.count != field.selected_defenders) ||
                (phase>=336 && state.area_defender_cursor>=defense.count && !exhausted_ordinary_pass) ||
                (defense.count && state.recovery->opposing_player != state.scheduling->selected_ids[phase>=336 ? active_defender_cursor : defense.count-1]))
                throw std::invalid_argument("Invalid ordinary pass defender selection cursor");
            for (unsigned i=0; i<5; ++i)
                if (defense.subtypes[i] || (i < defense.count ? (defense.actions[i]>2 && !(area_human_pass && defense.actions[i]==4)) : defense.actions[i]!=0))
                    throw std::invalid_argument("Unsupported ordinary defense action");
        }
        if ((phase>=336 && phase<=344) && (!state.area_contact || (state.area_defender_cursor>=field.selected_defenders && !exhausted_ordinary_pass) ||
            (phase<342 && ((phase<=338) != (state.area_defender_cursor==0))) ||
            (paused_result4_pass ? false :
             (phase==336 || phase==339) ? (state.area_sequence_result!=255 || state.area_contact->result!=0) :
             (((phase==338 || phase==341 || phase>=342) ? state.area_contact->result>1 : state.area_contact->result>3) ||
              state.area_sequence_result!=state.area_contact->result)) ||
            state.area_contact->cursor!=active_defender_cursor || state.area_contact->defense_action!=state.ordinary_pass_defenses->actions[active_defender_cursor] ||
            (state.area_contact->defense_subtype && !(phase==340 && state.area_contact->defense_subtype==128)) ||
            ((phase==336 || phase==339) && (state.area_contact->strength || state.area_contact->loss || state.area_contact->score)) ||
            ((phase==337 || phase==338 || (phase>=340 && phase<=344)) && state.area_contact->loss!=state.area_contact->strength/4) ||
            state.area_contact->weakened ||
            (state.control->motion_requested!=0 && state.control->motion_requested!=2 &&
             !(area_human_pass && state.control->motion_requested==16)) ||
            (!area_human_pass && ((state.control->facing!=0 && state.control->facing!=64) ||
             (state.recovery->ball_variant!=1 && state.recovery->ball_variant!=2)))))
            throw std::invalid_argument("Invalid ordinary pass defender preparation");
    }
    if(score25_shot && (!state.action || !state.recovery || !state.control || !state.experience || !state.score || !state.scheduling || !state.kickoff_formation ||
       !state.shot_flight || state.shot_flight->distance!=99 || state.shot_flight->destination!=233 || state.shot_flight->counter!=255 || state.shot_flight->loose_ball ||
       !state.current.clock.remaining || !state.area_defender_cursor || state.area_defender_cursor>5 || state.score->kickoff!=4 || state.current.clock.extra_time!=13 ||
       state.current.field.side!=0 || state.current.field.ball_owner<1 || state.current.field.ball_owner>10 || state.current.field.elapsed || state.current.field.movement_region!=135 ||
       (phase==327 && (state.current.field.ball_cell!=103 || state.current.field.selected_defenders!=(state.score->left_goals==3 ? 4 : 5))) ||
       (phase>=328 && state.current.field.selected_defenders) || state.action->action!=0 || state.action->power!=22 ||
       state.recovery->attack_subtype!=128 || state.saved_ball_flight_flag!=(phase==327 ? 1 : 0) || state.human_defense_choices))
        throw std::invalid_argument("Invalid player7 shot target or flight");
    if(score25_human_pass && (!state.action || !state.recovery || !state.control || !state.experience || !state.score || !state.scheduling || !state.kickoff_formation ||
       !state.human_pass_cursor || state.human_pass_steps>5 ||
       (state.human_pass_steps<=5 && *state.human_pass_cursor!=std::array<std::uint8_t,6>{87,99,100,101,102,103}[state.human_pass_steps]) ||
       ((phase==311 || phase>=313) && state.human_pass_steps!=5) || (phase==312 && state.human_pass_steps) ||
       state.current.field.side!=0 || state.current.field.ball_owner<1 || state.current.field.ball_owner>10 ||
       state.current.field.ball_cell!=87 || state.current.field.elapsed!=(phase>=325 ? 0 : phase==324 ? 5 : phase==323 ? 4 : phase>=320 ? 3 : phase>=317 ? 2 : 1) || state.current.field.selected_defenders!=3 ||
       state.scheduling->selected_ids!=std::array<std::uint8_t,5>{17,19,20,0,0} || state.current.field.roster[state.current.field.ball_owner].type!=23 ||
       (phase<=313 ? state.current.field.roster[state.current.field.ball_owner].stamina>(score36_human_pass ? 10 : 0) : state.current.field.roster[state.current.field.ball_owner].stamina!=0) ||
       !state.current.clock.remaining || state.current.clock.extra_time!=13 ||
       state.current.clock.ball_mode!=(phase>=313 ? 0 : 129) || (!score36_human_pass && (state.score->left_goals!=2 || state.score->right_goals!=5)) || state.score->kickoff!=4 ||
       state.action->action!=1 || state.action->cursor!=225 || state.action->menu_route || state.action->power!=(phase>=314 ? 0 : 22) ||
       state.recovery->opposing_player!=(phase>=321 ? 20 : phase>=318 ? 19 : phase>=315 ? 17 : phase>=313 ? 20 : 4) || state.recovery->attack_subtype || state.saved_ball_flight_flag || state.area_defender_cursor!=(phase>=324 ? 3 : phase>=321 ? 2 : phase>=318 ? 1 : 0) ||
       state.human_defense_choices || state.keeper_menu_action || bool(state.sampled_field_pass)!=(phase==326) || state.area_action4_restart ||
       state.area_action4_restart_power || state.area_action4_restart_pass_counter))
        throw std::invalid_argument("Invalid sampled 2-5 human pass target");
    if(phase>=315 && phase<=317 && (state.current.field.roster[17].type!=23 || state.current.field.roster[17].stamina!=100 ||
       state.recovery->ball_variant!=1 || state.control->facing!=64 || !state.area_contact || state.area_contact->cursor ||
       state.area_contact->defense_action!=1 || state.area_contact->defense_subtype || state.area_contact->effect ||
       state.area_contact->defender_power!=18 || state.area_contact->cost!=60 || state.area_contact->strength ||
       state.area_contact->loss || state.area_contact->score!=(phase>=316 ? 255 : 0) || state.area_contact->result || state.area_contact->weakened ||
       state.area_sequence_result!=(phase>=316 ? 0 : 255) || state.current.field.motion[field_motion_index(17)].status!=(phase==317 ? 6 : 0)))
        throw std::invalid_argument("Invalid sampled player7 first defender preparation");
    if(phase>=318 && phase<=326 && (!state.area_contact || state.area_contact->cursor!=(phase>=321 ? 2 : 1) || state.area_contact->defense_action!=1 ||
       state.area_contact->defense_subtype || state.area_contact->effect || state.area_contact->defender_power!=18 ||
       state.area_contact->cost!=60 || state.area_contact->strength || state.area_contact->loss || state.area_contact->score!=((phase==318 || phase==321) ? 0 : 255) ||
       state.area_contact->result || state.area_contact->weakened || state.area_sequence_result!=0 ||
       state.recovery->ball_variant!=1 || state.control->facing!=64 || (phase<=324 && (state.current.field.motion[field_motion_index(17)].status!=6 ||
       state.current.field.motion[field_motion_index(19)].status!=(phase>=320 ? 6 : 0) ||
       (phase>=321 && state.current.field.motion[field_motion_index(20)].status!=(phase>=323 ? 6 : 0))))))
        throw std::invalid_argument("Invalid sampled player7 second defender preparation");
    if(score25_human_pass && phase<=324 && (phase==311 || phase>=313) &&
       field_cell_at(static_cast<std::uint8_t>(state.current.field.motion[field_motion_index(7)].x>>8),
                     static_cast<std::uint8_t>(state.current.field.motion[field_motion_index(7)].y>>8))!=103)
        throw std::invalid_argument("Sampled player7 recipient is not in the observed target cell");
    if(score24_dribble && (!state.action || !state.recovery || !state.control || !state.experience || !state.score || !state.scheduling || !state.kickoff_formation ||
       state.current.field.side!=(phase==309 ? 11 : 0) ||
       (phase==309 ? (state.current.field.ball_owner<12 || state.current.field.ball_owner>21) : (state.current.field.ball_owner<1 || state.current.field.ball_owner>10)) ||
       state.current.field.ball_cell!=87 || state.current.field.elapsed!=(phase>=308 ? 0 : phase==307 ? 2 : 1) || state.current.field.selected_defenders!=1 ||
       state.scheduling->selected_ids!=std::array<std::uint8_t,5>{17,0,0,0,0} || state.current.field.roster[5].type!=23 ||
       state.current.field.roster[5].stamina || state.current.field.roster[17].type!=23 || state.current.field.roster[17].stamina!=100 ||
       !state.current.clock.remaining || state.current.clock.extra_time!=13 ||
       state.score->left_goals!=2 || state.score->right_goals!=4 || state.score->kickoff!=4 || state.action->action!=2 ||
       state.action->cursor!=227 || state.action->menu_route || state.action->power!=(phase==303 ? 22 : 0) ||
       state.recovery->opposing_player!=17 || state.recovery->attack_subtype || state.saved_ball_flight_flag || state.area_defender_cursor ||
       (phase>=305 && state.control->last_carrier_cell) || (phase>=307 && (state.control->facing!=64 || state.current.field.motion[field_motion_index(5)].status!=5)) ||
       (phase>=308 && state.current.field.movement_region!=129) || state.human_defense_choices || state.human_pass_cursor || state.keeper_menu_action ||
       state.sampled_field_pass || state.area_action4_restart || state.area_action4_restart_power || state.area_action4_restart_pass_counter))
        throw std::invalid_argument("Invalid sampled 2-4 dribble state");
    if(phase>=305 && phase<=309 && (!state.area_contact || state.area_contact->cursor || state.area_contact->defense_action!=1 ||
       state.area_contact->defense_subtype || state.area_contact->effect || state.area_contact->defender_power!=18 || state.area_contact->cost!=60 ||
       state.area_contact->strength!=(phase>=306 ? 4 : 0) || state.area_contact->loss!=(phase>=306 ? 1 : 0) ||
       state.area_contact->score || state.area_contact->result!=(phase>=306 ? 3 : 0) || state.area_contact->weakened ||
       (phase>=306 && state.area_sequence_result!=3)))
        throw std::invalid_argument("Invalid sampled 2-4 dribble defender comparison");
    if(score23_human_pass && (!state.action || !state.recovery || !state.control || !state.experience || !state.score || !state.scheduling || !state.kickoff_formation ||
       !state.human_pass_cursor || state.human_pass_steps>1 ||
       (state.human_pass_steps==0 && *state.human_pass_cursor!=87) ||
       (state.human_pass_steps==1 && *state.human_pass_cursor!=99 && *state.human_pass_cursor!=75 && *state.human_pass_cursor!=88 && *state.human_pass_cursor!=86) ||
       (phase!=276 && state.human_pass_steps) || state.current.field.side!=0 || state.current.field.ball_owner<1 || state.current.field.ball_owner>10 ||
       state.current.field.ball_cell!=87 || state.current.field.elapsed!=(phase==284 ? 0 : phase==283 ? 3 : phase==282 ? 2 : 1) ||
       state.current.field.selected_defenders!=1 || state.scheduling->selected_ids!=std::array<std::uint8_t,5>{17,0,0,0,0} ||
       state.current.field.roster[state.current.field.ball_owner].type!=23 || state.current.field.roster[state.current.field.ball_owner].stamina ||
       !state.current.clock.remaining || state.current.clock.extra_time!=13 || state.current.clock.ball_mode!=(phase>=279 ? 0 : 129) ||
       state.score->left_goals!=2 || state.score->right_goals!=3 || state.score->kickoff!=4 || state.saved_ball_flight_flag ||
       state.action->action!=1 || state.action->cursor!=225 || state.action->menu_route || state.action->power!=(phase>=279 ? 0 : 22) ||
       state.recovery->attack_subtype || state.recovery->opposing_player!=(phase>=279 ? 17 : 5) || state.human_defense_choices ||
       state.sampled_field_pass || state.keeper_menu_action || state.area_action4_restart || state.area_action4_restart_power || state.area_action4_restart_pass_counter))
        throw std::invalid_argument("Invalid sampled 2-3 human pass state");
    if(score23_defender && (state.current.field.roster[17].stamina!=100 || state.recovery->ball_variant!=1 || state.control->facing!=64 ||
       !state.area_contact || state.area_contact->cursor || state.area_contact->defense_action!=1 || state.area_contact->defense_subtype ||
       state.area_contact->effect || state.area_contact->defender_power!=18 || state.area_contact->cost!=60 || state.area_contact->strength ||
       state.area_contact->loss || state.area_contact->weakened || state.area_contact->score!=(phase>=281 ? 255 : 0) ||
       state.area_contact->result || state.area_sequence_result!=(phase>=281 ? 0 : 255) ||
       state.current.field.motion[field_motion_index(17)].status!=(phase>=282 ? 6 : 0) || state.area_defender_cursor!=(phase>=283 ? 1 : 0) ||
       (phase==284 && state.current.field.movement_region!=129)))
        throw std::invalid_argument("Invalid sampled 2-3 defender comparison at phase "+std::to_string(phase)+
            ", status "+std::to_string(state.current.field.motion[field_motion_index(17)].status)+
            ", cursor "+std::to_string(state.area_defender_cursor));
    if(score23_shot_preflight && !score35_opponent_shot && (!state.action || !state.recovery || !state.control || !state.experience || !state.score || !state.scheduling || !state.kickoff_formation ||
       state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 ||
       state.current.field.ball_cell!=63 || state.current.field.elapsed!=(phase>=289 ? 0 : phase==288 ? 2 : 1) || state.current.field.selected_defenders ||
       state.current.field.roster[state.current.field.ball_owner].type!=23 || state.current.field.roster[state.current.field.ball_owner].stamina!=100 ||
       state.experience->opponent_stage || !state.current.clock.remaining || state.current.clock.extra_time!=13 ||
       state.current.clock.script_flags!=(phase>=287 ? 0 : 128) || state.current.clock.ball_mode!=(phase>=287 ? 0 : 128) ||
       state.score->left_goals!=2 || state.score->right_goals!=(player17_score24 ? 4 : 3) || state.score->kickoff!=4 || state.action->action ||
       state.action->power!=(phase==285 ? 0 : 22) || state.recovery->attack_subtype!=(phase==285 ? 0 : 128) ||
       state.recovery->opposing_player || state.recovery->ball_variant!=(phase==290 ? 1 : 0) || state.control->controlled_player!=(player17_score24 ? 9 : 5) ||
       state.control->last_carrier_cell!=(phase==290 ? 128 : phase==289 ? 0 : 63) || state.control->facing ||
       (phase>=289 && state.current.field.movement_region!=129) ||
       (phase==290 && (state.control->display_parameter || state.control->motion_requested!=2)) ||
       state.area_defender_cursor!=(player17_score24 ? 0 : 1) || state.saved_ball_flight_flag!=(player17_score24 ? 0 : 1) ||
       state.human_defense_choices || state.human_pass_cursor || state.sampled_field_pass || state.keeper_menu_action ||
       state.area_action4_restart || state.area_action4_restart_power || state.area_action4_restart_pass_counter))
        throw std::invalid_argument("Invalid sampled 2-3 opponent shot state");
    if(score23_shot_preflight && score35_opponent_shot && (!state.action || !state.recovery || !state.control || !state.experience || !state.scheduling || !state.kickoff_formation ||
       state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 || state.current.field.ball_cell!=57 ||
       state.current.field.elapsed!=(phase>=289 ? 0 : phase==288 ? 2 : 1) || state.current.field.selected_defenders ||
       state.current.field.roster[state.current.field.ball_owner].type!=23 || state.current.field.roster[state.current.field.ball_owner].stamina!=100 ||
       state.experience->opponent_stage || !state.current.clock.remaining || state.current.clock.extra_time!=13 ||
       state.current.clock.script_flags!=(phase>=287 ? 0 : 128) || state.current.clock.ball_mode!=(phase>=287 ? 0 : 128) || state.score->kickoff!=4 || state.action->action ||
       state.action->power!=(phase==285 ? 21 : 22) || state.recovery->attack_subtype!=(phase==285 ? 0 : 128) || state.recovery->opposing_player ||
       state.recovery->ball_variant!=(phase==290 ? 1 : 0) || state.control->controlled_player!=2 ||
       state.control->last_carrier_cell!=(phase==290 ? 128 : phase==289 ? 0 : 57) || state.control->facing ||
       (phase>=289 && state.current.field.movement_region!=139) || (phase==290 && (state.control->display_parameter || state.control->motion_requested!=2)) ||
       state.area_defender_cursor || state.saved_ball_flight_flag!=1 || state.human_defense_choices || state.human_pass_cursor || state.sampled_field_pass || state.keeper_menu_action ||
       state.area_action4_restart || state.area_action4_restart_power || state.area_action4_restart_pass_counter))
        throw std::invalid_argument("Invalid sampled 3-5 opponent shot state");
    if(score23_shot_flight && !score35_opponent_shot && (!state.action || !state.recovery || !state.control || !state.experience || !state.score || !state.scheduling || !state.kickoff_formation ||
       !state.shot_flight || state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 || state.current.field.selected_defenders ||
       state.current.field.elapsed || state.current.field.movement_region!=129 ||
       !state.current.clock.remaining || state.current.clock.extra_time!=13 || state.current.clock.script_flags || state.current.clock.ball_mode ||
       state.score->left_goals!=2 || state.score->right_goals!=(player17_score24 ? 4 : 3) || state.score->kickoff!=4 || state.action->action || state.action->power!=22 ||
       state.recovery->attack_subtype!=128 || state.recovery->opposing_player || state.recovery->ball_variant!=1 || state.control->controlled_player!=(player17_score24 ? 9 : 5) ||
       state.control->last_carrier_cell!=128 || state.control->display_parameter || state.control->motion_requested!=2 || state.control->facing ||
       state.area_defender_cursor!=(player17_score24 ? 0 : 1) || state.saved_ball_flight_flag!=((phase==291 && !player17_score24) ? 1 : 0) || state.shot_flight->distance!=45 ||
       state.shot_flight->destination!=5 || state.shot_flight->counter!=255 || state.shot_flight->loose_ball ||
       (phase==291 && state.current.field.ball_cell!=63) ||
       ((phase==292 || phase==293) && state.current.field.ball_cell==5) ||
       (phase==294 && state.current.field.ball_cell!=5)))
        throw std::invalid_argument("Invalid sampled 2-3 numeric shot flight");
    if(score23_shot_flight && score35_opponent_shot && (!state.action || !state.recovery || !state.control || !state.experience || !state.scheduling || !state.kickoff_formation ||
       !state.shot_flight || state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 || state.current.field.selected_defenders || state.current.field.elapsed ||
       state.current.field.movement_region!=139 ||
       !state.current.clock.remaining || state.current.clock.extra_time!=13 || state.current.clock.script_flags || state.current.clock.ball_mode ||
       state.score->kickoff!=4 || state.action->action || state.action->power!=22 || state.recovery->attack_subtype!=128 || state.recovery->opposing_player ||
       state.recovery->ball_variant!=1 || state.control->controlled_player!=2 || state.control->last_carrier_cell!=128 || state.control->display_parameter ||
       state.control->motion_requested!=2 || state.control->facing || state.area_defender_cursor || state.saved_ball_flight_flag!=(phase==291 ? 1 : 0) ||
       state.shot_flight->distance!=36 || state.shot_flight->destination!=5 || state.shot_flight->counter!=255 || state.shot_flight->loose_ball ||
       (phase==291 && state.current.field.ball_cell!=57) ||
       ((phase==292 || phase==293) && state.current.field.ball_cell==5) || (phase==294 && state.current.field.ball_cell!=5)))
        throw std::invalid_argument("Invalid sampled 3-5 opponent numeric shot flight");
    if(score23_keeper && score35_opponent_shot && (!state.action || !state.recovery || !state.control || !state.experience || !state.scheduling || !state.kickoff_formation ||
       state.current.field.side!=(phase>=301 ? 0 : 11) || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 || state.current.field.ball_cell!=5 ||
       state.current.field.elapsed || state.current.field.selected_defenders!=1 || state.current.field.roster[0].stamina!=(phase>=299 ? 64 : 84) ||
       !state.current.clock.remaining || state.current.clock.extra_time!=13 ||
       state.current.clock.script_flags || state.current.clock.ball_mode || state.score->kickoff!=4 || state.score->right_goals!=(phase>=300 ? 6 : 5) || state.action->action || state.action->power!=22 ||
       state.action->menu_route!=4 || state.action->cursor!=(phase==295 ? 0 : 224) || state.recovery->attack_subtype!=128 || state.recovery->opposing_player!=(phase>=300 ? 4 : 0) ||
       state.recovery->ball_variant!=1 || state.recovery->x_jitter_control!=159 || state.control->controlled_player!=2 ||
       state.control->last_carrier_cell!=128 || state.control->display_parameter || state.control->motion_requested!=(phase==300 ? 3 : 0) || state.control->facing!=(phase>=300 ? 64 : 0) ||
       state.area_defender_cursor || state.saved_ball_flight_flag || (phase==295 ? bool(state.keeper_menu_action) : state.keeper_menu_action!=0) || state.shot_flight || state.ball_trajectory))
        throw std::invalid_argument("Invalid sampled 3-5 goalkeeper prompt");
    if(score23_keeper && !score35_opponent_shot && (!state.action || !state.recovery || !state.control || !state.experience || !state.score || !state.scheduling || !state.kickoff_formation ||
       state.current.field.side!=(phase>=301 ? 0 : 11) || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 ||
       state.current.field.ball_cell!=5 || state.current.field.elapsed || state.current.field.selected_defenders!=1 ||
       state.current.field.roster[0].stamina!=(player17_keeper ? (phase>=299 ? 24 : 44) : (phase>=299 ? 22 : 42)) ||
       !state.current.clock.remaining || state.current.clock.extra_time!=13 || state.current.clock.script_flags || state.current.clock.ball_mode ||
       state.score->left_goals!=2 || state.score->right_goals!=(player17_keeper ? (phase>=300 ? 5 : 4) : (phase>=300 ? 4 : 3)) || state.score->kickoff!=4 || state.action->action || state.action->power!=22 ||
       state.action->menu_route!=4 || state.action->cursor!=(phase==295 ? 0 : 224) || state.recovery->attack_subtype!=128 || state.recovery->opposing_player!=(phase>=300 ? (player17_keeper ? 4 : 1) : 0) ||
       state.recovery->ball_variant!=1 || state.recovery->x_jitter_control!=(player17_keeper ? 111 : 113) || state.control->controlled_player!=(player17_keeper ? 9 : 5) ||
       state.control->last_carrier_cell!=128 || state.control->display_parameter || state.control->motion_requested!=(phase==300 ? 3 : 0) || state.control->facing ||
       state.area_defender_cursor!=((phase>=300 || player17_keeper) ? 0 : 1) || state.saved_ball_flight_flag ||
       (phase==295 ? bool(state.keeper_menu_action) : state.keeper_menu_action!=0) || state.shot_flight || state.ball_trajectory))
        throw std::invalid_argument("Invalid sampled 2-3 goalkeeper prompt");
    if(player19_return_keeper && (!state.action || !state.recovery || !state.control || !state.experience || !state.score || !state.scheduling || !state.kickoff_formation ||
       state.current.field.side!=(player19_goal_possession ? 0 : 11) || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 ||
       state.current.field.ball_cell!=5 || state.current.field.elapsed || state.current.field.selected_defenders!=1 ||
       state.current.field.roster[0].type!=1 || state.current.field.roster[0].stamina!=(phase>=272 ? 24 : 44) || state.scheduling->selected_ids!=std::array<std::uint8_t,5>{} ||
       state.experience->opponent_stage || !state.current.clock.remaining || state.current.clock.extra_time!=13 || state.current.clock.script_flags || state.current.clock.ball_mode ||
       state.score->left_goals!=2 || state.score->right_goals!=(phase>=273 ? 3 : 2) || state.score->kickoff!=4 || state.action->action || state.action->power!=22 ||
       state.action->menu_route!=4 || state.action->cursor!=(phase==268 ? 0 : 224) || state.recovery->attack_subtype!=128 || state.recovery->opposing_player!=(phase>=273 ? 5 : 0) ||
       state.recovery->ball_variant!=1 || state.recovery->x_jitter_control!=110 || state.control->last_carrier_cell!=128 ||
       state.control->motion_requested!=(phase==273 ? 3 : 0) || state.control->facing || state.saved_ball_flight_flag ||
       (phase==268 ? bool(state.keeper_menu_action) : (state.keeper_menu_action!=0 || state.action->flash_counter!=13)) ||
       state.human_defense_choices || state.human_pass_cursor || state.sampled_field_pass || state.area_action4_restart ||
       state.area_action4_restart_power || state.area_action4_restart_pass_counter))
        throw std::invalid_argument("Invalid sampled player19 return keeper prompt");
    if(player19_return_shot && (!state.action || !state.recovery || !state.control || !state.experience || !state.score || !state.scheduling || !state.kickoff_formation ||
       state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 ||
       state.current.field.ball_cell!=51 || state.current.field.elapsed!=(phase>=266 ? 0 : phase==265 ? 2 : 1) || state.current.field.selected_defenders ||
       state.current.field.roster[state.current.field.ball_owner].type!=23 || state.current.field.roster[state.current.field.ball_owner].stamina!=100 ||
       state.experience->opponent_stage || !state.current.clock.remaining || state.current.clock.extra_time!=13 ||
       state.current.clock.script_flags!=(phase>=264 ? 0 : 128) || state.current.clock.ball_mode!=(phase>=264 ? 0 : 128) || state.score->left_goals!=2 || state.score->right_goals!=2 || state.score->kickoff!=4 ||
       state.control->controlled_player!=7 || state.control->last_carrier_cell!=(phase==267 ? 128 : phase>=265 ? 0 : 51) || state.control->display_parameter!=(phase==267 ? 0 : 2) || state.control->motion_requested!=(phase==267 ? 2 : 1) ||
       state.action->action!=0 || state.action->power!=(phase==262 ? 21 : 22) || state.recovery->attack_subtype!=(phase==262 ? 0 : 128) ||
       state.saved_ball_flight_flag!=1 || state.human_defense_choices || state.human_pass_cursor || state.sampled_field_pass ||
       state.area_action4_restart || state.area_action4_restart_power || state.area_action4_restart_pass_counter || state.keeper_menu_action))
        throw std::invalid_argument("Invalid sampled player19 return shot state");
    if(player19_return_shot && phase>=266 && (state.current.field.movement_region!=129 || state.control->facing!=0 || state.recovery->ball_variant!=(phase==267 ? 1 : 0)))
        throw std::invalid_argument("Invalid sampled player19 return shot handoff");
    if(player14_pass && (!state.action || !state.recovery || !state.control || !state.experience || !state.score || !state.scheduling || !state.kickoff_formation ||
       state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 ||
       state.current.field.ball_cell!=75 || state.current.field.elapsed!=(phase>=260 ? 0 : 1) || state.current.field.selected_defenders ||
       state.current.field.roster[state.current.field.ball_owner].type!=23 || state.current.field.roster[state.current.field.ball_owner].stamina!=100 ||
       state.experience->opponent_stage || !state.current.clock.remaining || state.current.clock.extra_time!=13 || state.current.clock.script_flags!=(phase>=258 ? 0 : 128) || state.current.clock.ball_mode!=(phase>=258 ? 0 : 128) ||
       state.score->left_goals!=2 || state.score->right_goals!=2 || state.score->kickoff!=4 || state.control->controlled_player!=9 ||
       state.control->last_carrier_cell!=(phase>=260 ? 128 : phase==259 ? 0 : 75) || state.control->display_parameter!=(phase>=260 ? 0 : 2) || state.control->motion_requested!=(phase>=260 ? 0 : 1) ||
       state.action->action!=1 || state.action->power!=(phase==256 ? 0 : 21) || state.recovery->attack_subtype!=(phase==256 ? 0 : 128) ||
       state.saved_ball_flight_flag!=1 || state.human_defense_choices || state.human_pass_cursor || bool(state.sampled_field_pass)!=(phase==261) ||
       state.area_action4_restart || state.area_action4_restart_power || state.area_action4_restart_pass_counter || state.keeper_menu_action))
        throw std::invalid_argument("Invalid sampled player14 pass state");
    if(phase>=260 && phase<=261 && (state.current.field.movement_region!=129 || state.recovery->ball_variant!=1 || state.control->facing!=0))
        throw std::invalid_argument("Invalid sampled player14 pass handoff");
    const bool shot_pass_context=(phase>=152 && phase<=156) || phase==158 || phase==159;
    const bool shot_pass_compared=(phase>=153 && phase<=156) || phase==158 || phase==159;
    const bool area_flight=(phase>=96 && phase<=101) || phase==105 || (phase>=114 && phase<=149) || (phase>=345 && phase<=349) || phase==351;
    const bool pass_capture_tick=phase>=142 && phase<=145;
    const bool pass_blocked_tick=phase>=146 && phase<=149;
    const bool area_action4=phase==102 || phase==103 || (phase>=160 && phase<=187) || phase==190 || phase==191 || phase==192 || phase==193;
    if(bool(state.area_action4_restart)!=((phase>=179 && phase<=186) || phase==192 || phase==193) ||
       (state.area_action4_restart && ((phase==192 || phase==193) ? (state.area_action4_restart->action!=9 || state.area_action4_restart->subtype!=128 || state.area_action4_restart->choice!=5 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21) :
       (state.area_action4_restart->action!=1 || state.area_action4_restart->subtype || state.area_action4_restart->choice!=6 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21))))
        throw std::invalid_argument("Invalid captured action4 restart choice");
    if(bool(state.area_action4_restart_power)!=((phase>=181 && phase<=186) || phase==192 || phase==193) ||
       (state.area_action4_restart_power && (state.area_action4_restart_power->cost!=((phase==192 || phase==193) ? 40 : 20) || state.area_action4_restart_power->power!=21)))
        throw std::invalid_argument("Invalid action4 restart action power");
    if(bool(state.area_action4_restart_pass_counter)!=(phase==186) ||
       (state.area_action4_restart_pass_counter && *state.area_action4_restart_pass_counter!=77))
        throw std::invalid_argument("Invalid action4 restart pass counter");
    const bool area_action6=phase==104 || (phase>=106 && phase<=110) || phase==113;
    const bool area_action6_race=(phase>=106 && phase<=110) || phase==113;
    const bool area_setup=phase==65 || phase==105;
    const bool goal_restart_area=phase==90 && state.current.field.side==0 && !state.current.field.ball_owner && state.action && state.recovery && state.recovery->ball_variant==1;
    const bool home_area_pass=state.current.field.side==0 && state.action && state.action->menu_route==2 && state.action->action==1 && state.recovery && state.recovery->ball_variant==1;
    const bool area_shot_route_menu=state.keeper_area && state.action && state.action->menu_route==1 && !state.action->action && state.current.field.side==0 && state.current.field.ball_owner>=1 && state.current.field.ball_owner<=10;
    const bool area_menu=(phase>=66 && phase<=94) || ((phase==18 || phase==19 || (phase>=485 && phase<=492) || (phase>=478 && phase<=483) || (phase>=474 && phase<=476) || (phase>=467 && phase<=472)) && state.keeper_area);
    if((phase>=474 && phase<=476) && (!area_shot_route_menu || state.current.field.selected_defenders || !state.recovery || state.recovery->attack_subtype!=2 || state.recovery->ball_variant!=2 || state.action->power!=9 || state.area_defender_cursor!=1 || state.saved_ball_flight_flag!=1 || state.current.field.random_first!=(phase==476 ? 0 : 34) || state.current.field.random_second!=217))throw std::invalid_argument("Invalid player6 area shot preparation");
    if(phase==477 && (!state.action || !state.recovery || !state.control || state.keeper_area || state.current.field.side!=0 || state.current.field.ball_owner<1 || state.current.field.ball_owner>10 || state.current.field.selected_defenders || state.current.field.elapsed!=1 || state.current.field.random_first!=0 || state.current.field.random_second!=217 || state.action->action || state.action->menu_route || state.action->power!=9 || state.recovery->attack_subtype!=2 || state.recovery->opposing_player<12 || state.recovery->opposing_player>21 || state.area_defender_cursor!=1 || state.saved_ball_flight_flag!=1))throw std::invalid_argument("Invalid player6 area shot dispatch");
    const bool area_state=area_setup || area_menu || area_human_pass;
    const bool empty_action6_area=(phase==78 || phase==79 || phase==80 || phase==88 || (phase>=90 && phase<=93)) &&
       state.action && state.action->menu_route==2 && state.action->action==6 && !state.current.field.selected_defenders;
    const bool empty_attacking_area=((phase==68 || phase==78 || phase==79 || phase==90 || phase==93) && state.action && state.action->menu_route==1 && state.current.field.side==11 && !state.current.field.selected_defenders) || empty_action6_area;
    const bool empty_area_attack5=empty_attacking_area && (phase==78 || phase==79 || phase==90) &&
       state.action->action==5 && state.recovery && state.recovery->ball_variant==1;
    const bool keeper_area_direct_menu=area_shot_route_menu && state.current.field.selected_defenders==1 && state.scheduling && state.scheduling->selected_ids[0]==11;
    const bool player3_area_menu=area_shot_route_menu && (phase==18 || phase==19 || (phase>=485 && phase<=492)) && state.current.field.selected_defenders==4 && state.scheduling && ((phase>=488 && phase<=490) ? state.area_defender_cursor<4 : (phase==491 || phase==492) ? state.area_defender_cursor==4 : !state.area_defender_cursor) && !state.saved_ball_flight_flag;
    if(phase>=485 && phase<=487) {
        if(!player3_area_menu || !state.area_defense || !state.recovery || state.recovery->attack_subtype!=2 || state.recovery->ball_variant!=2 || state.action->power!=(phase==487 ? 11 : 6))throw std::invalid_argument("Invalid player3 area shot boundary");
        const std::array<std::uint8_t,4> wanted{2,3,2,2};unsigned count=0;
        for(unsigned i=0;i<4;++i){const auto choice=state.area_defense->actions[i];if(choice==255){for(unsigned j=i;j<4;++j)if(state.area_defense->actions[j]!=255)throw std::invalid_argument("Noncontiguous player3 defender choices");break;}if(choice!=wanted[i] || state.area_defense->subtypes[i])throw std::invalid_argument("Unobserved player3 defender choice");++count;}
        if(!count || (phase==485 ? count>=4 : count!=4) || state.recovery->opposing_player!=state.scheduling->selected_ids[count-1])throw std::invalid_argument("Invalid player3 defender choice progress");
        const std::array<std::uint8_t,4> first{193,68,121,241},second{234,154,64,204};
        if(state.current.field.random_first!=first[count-1] || state.current.field.random_second!=second[count-1])throw std::invalid_argument("Invalid player3 defender random sample");
    }
    if((phase>=478 && phase<=483) && (!keeper_area_direct_menu || state.area_defender_cursor || state.saved_ball_flight_flag || !state.recovery || state.recovery->opposing_player!=11 || state.recovery->ball_variant!=2 || state.recovery->attack_subtype!=2 || state.action->power!=(phase==478 ? 9 : 6) || state.current.field.random_first!=(phase>=482 ? 0 : 164) || state.current.field.random_second!=142))throw std::invalid_argument("Invalid player4 area shot boundary");
    if(phase>=488 && phase<=491) {
        if(!player3_area_menu || !state.area_defense || state.area_defense->actions!=std::array<std::uint8_t,4>{2,3,2,2} || !state.recovery || state.recovery->attack_subtype!=2 || state.recovery->ball_variant!=2 || state.current.field.random_first!=241 || state.current.field.random_second!=204 || state.action->power!=11 || state.area_sequence_result!=0)throw std::invalid_argument("Invalid player3 area contact boundary");
        const auto cursor=phase==491 ? 3u : unsigned(state.area_defender_cursor);
        if(state.recovery->opposing_player!=state.scheduling->selected_ids[cursor] || !state.control || state.control->facing!=64 || state.control->last_carrier_cell || state.control->motion_requested!=16)throw std::invalid_argument("Invalid player3 area contact defender");
        const std::array<std::uint8_t,4> before_elapsed{0,1,1,2},after_elapsed{1,1,2,3};
        if(state.current.field.elapsed!=(phase==491 ? 5 : phase==490 ? after_elapsed[cursor] : before_elapsed[cursor]))throw std::invalid_argument("Invalid player3 area contact clock");
        if(phase!=491){
            const std::array<std::uint16_t,4> strength{8,9,8,8},cost{50,80,50,50};const std::array<std::uint8_t,4> rolled{2,3,2,2},score{255,234,255,255};
            if(!state.area_contact || state.area_contact->cursor!=cursor || state.area_contact->defense_action!=state.area_defense->actions[cursor] || state.area_contact->defense_subtype || state.area_contact->effect || state.area_contact->defender_power!=strength[cursor] || state.area_contact->cost!=cost[cursor] || state.area_contact->result || state.area_contact->weakened || state.area_contact->loss || state.area_contact->strength!=(phase==488 ? 0 : rolled[cursor]) || state.area_contact->score!=(phase==488 ? 0 : score[cursor]))throw std::invalid_argument("Invalid player3 saved area contact");
        }
    }
    if(phase>=492 && phase<=498) {
        const auto& f=state.current.field;
        if(!state.action || !state.recovery || !state.control || !state.scheduling || f.side!=0 || f.ball_owner<1 || f.ball_owner>10 || f.ball_cell!=233 || f.random_first || f.random_second!=204 || f.elapsed!=(phase==493 || phase==494 ? 1 : 0) || state.action->action || state.action->power!=11 || state.action->menu_route!=(phase==492 ? 1 : 0) || state.recovery->attack_subtype!=2 || state.area_defender_cursor!=(phase>=497 ? 0 : 4) || state.saved_ball_flight_flag)throw std::invalid_argument("Invalid player3 same-cell shot boundary");
        if(phase==492 && (!player3_area_menu || !state.keeper_area))throw std::invalid_argument("Missing player3 area movement context");
        if(phase>=493 && state.keeper_area)throw std::invalid_argument("Player3 shot dispatch retains area context");
        if(phase<=494 && (f.selected_defenders!=4 || !state.area_defense || state.area_defense->actions!=std::array<std::uint8_t,4>{2,3,2,2} || state.recovery->opposing_player!=21))throw std::invalid_argument("Invalid player3 exhausted defender prefix");
        if(phase==495 && (f.selected_defenders || state.area_defense || state.recovery->opposing_player!=21))throw std::invalid_argument("Invalid player3 same-cell arrival");
        if(phase>=496 && (f.selected_defenders!=1 || state.area_defense || state.scheduling->selected_ids[0]!=11 || state.recovery->opposing_player!=11 || f.keepers[1].stun))throw std::invalid_argument("Invalid player3 same-cell goalkeeper");
        if(phase>=494 && (!state.shot_flight || state.shot_flight->destination!=233 || state.shot_flight->distance!=27 || state.shot_flight->loose_ball))throw std::invalid_argument("Invalid player3 same-cell target");
        if(phase>=497 && (!state.keeper_decision || state.keeper_decision->result_code || state.keeper_decision->defense_action!=1))throw std::invalid_argument("Invalid player3 goalkeeper result");
        if(phase==498 && (!state.score || state.score->left_goals!=1 || state.score->right_goals || state.control->motion_requested!=3))throw std::invalid_argument("Invalid player3 scored goal");
    }
    if((phase>=467 && phase<=472) && (!keeper_area_direct_menu || !state.recovery || state.recovery->opposing_player!=11 || state.recovery->ball_variant!=2 || state.recovery->attack_subtype!=2 || state.action->power!=(phase==467 ? 5 : 11) || state.current.field.random_first!=(phase>=471 ? 0 : 248) || state.current.field.random_second!=243 || (phase>=469 && (state.area_defender_cursor || state.area_sequence_result!=2))))throw std::invalid_argument("Invalid player8 goal-area shot boundary");
    if((((phase>=65 && phase<=94) || phase==105) && !state.keeper_area) || (state.keeper_area && !area_state))
        throw std::invalid_argument("Keeper-area setup needs exactly one captured selection counter");
    if(state.keeper_area && (!state.action || !state.recovery || !state.scheduling ||
       state.keeper_area->selection_counter!=255 || !state.recovery->ball_variant ||
       (phase==90 ? (state.current.field.ball_y<80 || state.current.field.ball_y>=176) : (state.current.field.ball_y<96 || state.current.field.ball_y>=160)) ||
       (state.current.field.ball_x>=80 && state.current.field.ball_x<176) ||
       (!goal_restart_area && state.action->menu_route!=(((state.current.field.ball_x<80 ? 0 : 11)==state.current.field.side)?2:1))))
        throw std::invalid_argument("Keeper-area setup requires its original area and route (phase " + std::to_string(phase) + ", ball " + std::to_string(state.current.field.ball_x) + "," + std::to_string(state.current.field.ball_y) + ", side " + std::to_string(state.current.field.side) + ", route " + std::to_string(state.action ? state.action->menu_route : 255) + ")");
    if(area_menu && state.action->menu_route==2 &&
       (phase>=66 ? (state.current.field.side!=11 && state.action->action!=6 && !home_area_pass && !area_human_pass) : state.current.field.side!=0))
        throw std::invalid_argument("Prepared own-area menu requires its matching attack or defense side");
    if(bool(state.area_defense)!=(((phase>=485 && phase<=494) || (phase>=415 && phase<=420) || (phase>=238 && phase<=243) || ((phase>=202 && phase<=208) || ((phase>=215 && phase<=218) || phase==227 || (phase==228 || phase==229))) || phase==67 || ((phase>=69 && phase<=92) && !empty_attacking_area) || phase==94 || area_action4 || ((phase==93 || area_action6) && state.action && (state.action->action==4 || state.action->action==6) && state.area_defense) || (empty_action6_area && state.area_defense))))
        throw std::invalid_argument("Initial area defense requires its captured choice arrays");
    if((phase>=415 && phase<=420) && (!state.action || !state.recovery || !state.control || !state.score || !state.scheduling || !state.area_defense ||
       state.current.field.side!=(phase==420 ? 0 : 11) ||
       (phase==420 ? (state.current.field.ball_owner<1 || state.current.field.ball_owner>10) : (state.current.field.ball_owner<12 || state.current.field.ball_owner>21)) ||
       state.current.field.ball_cell!=87 || state.current.field.selected_defenders!=(phase>=418 ? 0 : 1) ||
       state.scheduling->selected_ids!=(phase>=418 ? std::array<std::uint8_t,5>{0,0,0,0,0} : std::array<std::uint8_t,5>{5,0,0,0,0}) ||
       !state.current.clock.remaining || state.current.clock.extra_time ||
       state.score->left_goals!=1 || state.score->right_goals || state.score->kickoff!=4 || state.action->action!=2 || state.action->power!=4 ||
       state.current.field.roster[5].type!=7 || state.current.field.roster[5].stamina!=330 || state.recovery->opposing_player!=5 ||
       state.area_defense->actions!=std::array<std::uint8_t,4>{0,255,255,255}))
        throw std::invalid_argument("Invalid third-return defender comparison");
    if((phase==415 && state.area_sequence_result!=255) || ((phase>=416 && phase<=420) && state.area_sequence_result!=2))
        throw std::invalid_argument("Invalid third-return defender classification");
    if((phase>=417 && phase<=420) && (state.current.field.elapsed!=(phase>=419 ? 0 : 3) || state.current.field.motion[field_motion_index(18)].status!=5 ||
       !state.control || state.control->facing!=64 || (phase==420 ? state.control->motion_requested>1 : state.control->motion_requested!=0)))
        throw std::invalid_argument("Invalid third-return contact clock");
    if(phase==420 && (state.recovery->ball_variant!=2 ||
       (state.current.field.motion[field_motion_index(state.current.field.ball_owner)].x>>8)!=state.current.field.ball_x ||
       (state.current.field.motion[field_motion_index(state.current.field.ball_owner)].y>>8)!=state.current.field.ball_y))
        throw std::invalid_argument("Invalid third-return recovered owner");
    if((phase>=418 && phase<=420) && state.recovery->x_jitter_control!=0)throw std::invalid_argument("Invalid third-return loose ball jitter");
    if(phase==93 && state.area_defense)for(unsigned i=0;i<(std::min)(unsigned(state.current.field.selected_defenders),4u);++i)
        if(state.area_defense->actions[i]>6)throw std::invalid_argument("Area continuation needs all captured defender choices");
    if(area_action4 && (!state.action || state.action->action!=4 || !state.recovery || state.recovery->ball_variant || state.current.field.side!=11 || ((phase>=162 && phase<=168) ? state.current.field.selected_defenders!=0 : !state.current.field.selected_defenders) || state.current.field.selected_defenders>4))
        throw std::invalid_argument("Area action4 boundary needs its retained defender choices");
    if(phase==160 && state.action->menu_route!=0)
        throw std::invalid_argument("Area action4 field entry needs its reset comparison route");
    if(phase==165 && state.current.field.elapsed!=1)
        throw std::invalid_argument("Area action4 field round requires elapsed1");
    if(phase==166 && (state.current.field.elapsed!=1 || state.current.clock.ball_mode || state.current.clock.script_flags))
        throw std::invalid_argument("Area action4 goal-area boundary requires its cleared control flags");
    if(phase==167 && (state.current.clock.remaining || !state.current.clock.extra_time || state.current.clock.ball_mode || (state.current.clock.script_flags&64u)))
        throw std::invalid_argument("Invalid area action4 added-time boundary");
    if(phase==168 && state.current.clock.remaining)throw std::invalid_argument("Invalid area action4 period-end boundary");
    if(((phase>=169 && phase<=187) || phase==190 || phase==191 || phase==192 || phase==193) && (!state.scheduling || state.current.field.selected_defenders!=1 || state.scheduling->selected_ids[0]!=0 ||
       state.recovery->opposing_player!=0 || state.action->menu_route!=3 || state.current.field.elapsed!=((phase>=182 && phase<=186)?19:1)))
        throw std::invalid_argument("Area action4 keeper entry requires the selected side0 goalkeeper");
    if(phase==170 && (!state.control || (state.control->facing!=0 && state.control->facing!=64)))
        throw std::invalid_argument("Area action4 keeper presentation requires captured facing");
    if(phase==67 || phase==69) {
        if(!state.current.field.selected_defenders || state.current.field.selected_defenders>4 || state.action->cursor || state.area_defense->pressed)
            throw std::invalid_argument("Area defense initialization requires a nonempty prefix and cursor0");
        for(unsigned i=0;i<4;++i)if(state.area_defense->actions[i]!=255 || state.area_defense->subtypes[i])
            throw std::invalid_argument("Initial defense actions must be unselected with unused subtypes zero");
    }
    if(((phase>=70 && phase<=92) || phase==94) && !empty_attacking_area && !(goal_restart_area && state.action->action==1 && !state.current.field.selected_defenders)) {
        const auto count=state.current.field.selected_defenders;
        const bool own_area_action6=state.action && state.action->menu_route==2 &&
            (state.action->action==6 || (state.action->action==4 && state.lifecycle)) && !state.current.field.side;
        const bool own_area_pass_terminal=state.action && state.action->menu_route==2 && state.action->action==1 && !state.current.field.side &&
            (phase==83 || phase==84 || phase==86 || phase==89 || phase==94);
        const unsigned max_count=(own_area_action6 || own_area_pass_terminal) ? 5u : 4u;
        if(!count || count>max_count || (state.action->cursor>count && !own_area_pass_terminal) || ((phase==71 || (phase>=73 && phase<=76)) && state.action->cursor==count))
            throw std::invalid_argument("Defensive poll requires a valid selected cursor");
        for(unsigned i=0;i<4;++i) {
            const auto action=state.area_defense->actions[i];
            if((action!=255 && action>6) || (state.area_defense->subtypes[i] && (state.area_defense->subtypes[i]!=1 || !(action==2 || (own_area_action6 && action==4)))) || (i>=count && action!=255))
                throw std::invalid_argument("Defensive poll supports ordinary field actions in the active prefix");
        }
        if(((phase==70 || phase==72 || (phase>=73 && phase<=77)) && state.area_defense->pressed) || (phase==71 && !(state.area_defense->pressed&128u)))
            throw std::invalid_argument("Pending defensive preparation requires the captured confirm input");
        if(phase==72 && state.action->cursor!=count)
            throw std::invalid_argument("Completed defense requires the full selected prefix");
        if(state.action->cursor==count)for(unsigned i=0;i<(std::min)(unsigned(count),4u);++i)
            if(state.area_defense->actions[i]==255)
                throw std::invalid_argument("Full defensive prefix requires selected actions");
        const bool advanced=phase==77 && state.area_special_decision && state.area_special_decision->status==0;
        if(advanced && !state.action->cursor)throw std::invalid_argument("Accepted special redraw requires advanced cursor");
        const auto chosen=state.action->cursor-(advanced?1u:0u);
        if((phase==71 || (phase>=73 && phase<=77)) && (chosen>=count || chosen>=4u || state.area_defense->actions[chosen]==255 ||
           state.recovery->opposing_player!=state.scheduling->selected_ids[chosen]))
            throw std::invalid_argument("Pending defensive preparation requires a confirmed selected field player");
    }
    if(bool(state.area_special_option)!=(phase>=73 && phase<=77) ||
       (state.area_special_option && (*state.area_special_option>127 ||
        state.area_defense->actions[state.action->cursor-((phase==77 && state.area_special_decision && state.area_special_decision->status==0)?1u:0u)]!=2)))
        throw std::invalid_argument("Special chooser requires its captured option and action2");
    const bool inactive_ordinary_special_cursor=!state.area_special_pressed &&
        !state.area_special_option && !state.area_special_decision && state.action && state.action->action<=6 &&
        state.recovery && state.control && state.scheduling && state.experience &&
        state.current.field.ball_owner>state.current.field.side && state.current.field.ball_owner<=state.current.field.side+10 &&
        !(phase>=73 && phase<=77);
    if(!inactive_ordinary_special_cursor && ((phase<73 && (state.area_special_cursor || state.area_special_pressed)) ||
       (phase>=73 && (state.area_special_cursor>1 || (phase==73 && state.area_special_cursor) ||
        (phase!=75 && phase!=76 && phase!=77 && state.area_special_pressed) || ((phase==75 || phase==76 || phase==77) && !(state.area_special_pressed&192u))))))
        throw std::invalid_argument("Invalid special chooser cursor or sampled input");
    if(bool(state.area_special_decision)!=(phase==76 || phase==77))
        throw std::invalid_argument("Special inspection needs its decision context");
    if(state.area_special_decision) {
        const auto& d=*state.area_special_decision;
        const bool cancel=!(state.area_special_pressed&128u);
        const auto subtype=state.area_special_cursor ? *state.area_special_option : 0;
        if(d.status>2 || (cancel ? (d.status!=2 || d.subtype || d.cost || d.effect) :
           (d.status==2 || d.subtype!=subtype || (d.subtype==0 && d.status!=0))))
            throw std::invalid_argument("Invalid special inspection decision");
        if(phase==77 && d.status==0 && state.area_defense->subtypes[state.action->cursor-1]!=d.subtype)
            throw std::invalid_argument("Accepted special redraw must retain chosen subtype");
        if(!cancel && (state.recovery->opposing_player>21 || d.cost>1023 ||
           (d.status==0)!=can_select_defense_move(state.current.field.roster[state.recovery->opposing_player].stamina,d.cost,d.subtype)))
            throw std::invalid_argument("Special inspection decision disagrees with stamina");
    }
    if(bool(state.area_ai_target)!=((phase>=78 && phase<=94) || area_flight || area_action4 || area_action6 || postgoal_opponent_action || phase==451 || phase==452 || phase==453 || phase==454 || phase==455 || phase==456 || phase==457 || phase==458 || phase==459 || (phase>=460 && phase<=466)))throw std::invalid_argument("Area AI choice needs saved target context at phase "+std::to_string(phase));
    if(postgoal_opponent_action && (!state.action || !state.score || !state.recovery || !state.control || !state.scheduling || !state.experience || !state.kickoff_formation ||
       state.score->left_goals!=1 || state.score->right_goals!=0 || state.score->kickoff!=4 ||
       !state.current.clock.remaining || state.current.clock.extra_time ||
       (phase>=395 ? (state.current.clock.ball_mode || state.current.clock.script_flags) :
        (state.current.clock.script_flags!=128 || (state.current.clock.ball_mode!=128 && !(phase==394 && state.current.clock.ball_mode==192)))) ||
       state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 ||
       (phase<400 && state.current.field.ball_cell!=135) ||
       state.current.field.roster[18].type || state.current.field.roster[18].stamina || state.current.field.roster[18].level ||
       state.current.field.elapsed!=(phase==411 ? 1 : phase>=398 ? 0 : phase>=396 ? 2 : 1) ||
       (phase<405 ? state.current.field.selected_defenders!=0 : state.current.field.selected_defenders>1) ||
       (phase>=405 && state.current.field.selected_defenders && state.scheduling->selected_ids[0]!=8) ||
       ((phase==399 || phase>=400) && ((phase<=409 ? state.control->facing!=64 : (state.control->facing!=64 && state.control->facing!=0)) || state.control->display_parameter || (phase==414 ? state.control->motion_requested>1 : state.control->motion_requested!=0) || state.recovery->ball_variant!=1)) ||
       state.control->controlled_player!=10 || state.control->last_carrier_cell!=(phase>=399 ? 128 : phase>=397 ? 0 : 135) || state.action->action!=3 || state.action->move_effect || state.recovery->attack_subtype ||
       state.area_ai_target->recipient!=(phase>=404 ? 18 : 14) || state.area_ai_target->cell!=(phase>=405 ? 99 : phase>=400 ? 148 : 161) || state.area_ai_target->cost!=(phase>=393 ? 60 : 0) ||
       state.action->power!=(phase>=393 ? 12 : 11) || state.action->move_flags!=(phase>=393 ? 3 : 0)))
        throw std::invalid_argument("Invalid captured post-goal opponent action");
    if(phase>=400 && phase<=404 && (!state.shot_flight || !state.ball_trajectory || state.shot_flight->distance!=18 ||
       state.shot_flight->destination!=148 || state.shot_flight->counter!=255 || state.shot_flight->loose_ball ||
       state.ball_trajectory->direction!=34 || state.ball_trajectory->vx!=162 || state.ball_trajectory->vy!=185 ||
       state.ball_trajectory->flags!=1 || state.saved_ball_flight_flag!=1 ||
       (phase==400 && state.current.field.ball_cell!=135 && state.current.field.ball_cell!=147) ||
       (phase==401 && state.current.field.ball_cell!=147) || (phase>=402 && state.current.field.ball_cell!=148)))
        throw std::invalid_argument("Invalid captured post-goal first flight");
    if(phase>=405 && phase<=414 && (!state.shot_flight || !state.ball_trajectory || state.shot_flight->distance!=18 ||
       state.shot_flight->destination!=99 || state.shot_flight->counter!=255 || state.shot_flight->loose_ball ||
       state.ball_trajectory->direction!=137 || state.ball_trajectory->vx!=65290 || state.ball_trajectory->vy!=65487 ||
       state.ball_trajectory->flags!=1 || state.saved_ball_flight_flag!=1 ||
       (phase==405 && state.current.field.ball_cell!=148 && state.current.field.ball_cell!=136 && state.current.field.ball_cell!=124 && state.current.field.ball_cell!=112 && state.current.field.ball_cell!=111) ||
       (phase==406 && state.current.field.ball_cell!=136 && state.current.field.ball_cell!=124 && state.current.field.ball_cell!=112 && state.current.field.ball_cell!=111) ||
       (phase>=407 && (state.current.field.ball_cell!=99 || state.current.field.selected_defenders!=(phase>=412 ? 0 : 1) ||
        (state.ball_trajectory->x&255u)!=248 || (state.ball_trajectory->y&255u)!=152))))
        throw std::invalid_argument("Invalid captured post-goal return flight");
    if((phase>=409 && phase<=414) && (!state.area_contact || state.area_contact->cursor || state.area_contact->defense_action!=2 ||
       state.area_contact->defense_subtype || state.area_contact->effect || state.area_contact->defender_power!=8 ||
       state.area_contact->cost!=50 || state.area_contact->strength!=4 || state.area_contact->loss!=1 ||
       state.area_contact->score!=192 || state.area_contact->result || state.area_contact->weakened ||
       state.area_sequence_result!=0 || state.recovery->opposing_player!=8 ||
       state.area_defender_cursor!=(phase>=412 ? 1 : 0) ||
       (phase>=411 && ((phase<=413 && state.control->facing!=0) || state.current.field.motion[field_motion_index(8)].status!=6)) ||
       ((phase==412 || phase==413) && state.scheduling->selected_ids[0])))
        throw std::invalid_argument("Invalid captured post-goal defender comparison");
    const bool area_action6_home=(phase==104 || phase==107) ?
       (state.current.field.side==0 && state.action && state.action->menu_route==2) :
       (state.action && state.action->menu_route==2 && state.clearance_race &&
        state.clearance_race->active_candidate>=1 && state.clearance_race->active_candidate<=10);
    if(area_action6 && (!state.action || state.action->action!=6 || !state.area_ai_target || state.area_ai_target->recipient || state.area_ai_target->cell!=state.current.field.ball_cell || ((phase==104 || phase==107) && state.current.field.side!=11 && !(state.current.field.side==0 && state.action->menu_route==2)) || state.current.field.selected_defenders>(area_action6_home?5u:4u)))
        throw std::invalid_argument("Area action6 destination needs its captured target cell");
    const bool sampled_player7_flight=area_flight && state.score && state.score->kickoff==4 && state.current.field.side==0 &&
        state.current.field.ball_owner>=1 && state.current.field.ball_owner<=10 && state.area_defender_cursor==3 &&
        state.saved_ball_flight_flag==1 && state.area_ai_target && state.area_ai_target->recipient>=1 &&
        state.area_ai_target->recipient<=10 && state.area_ai_target->cell==103;
    const bool ordinary_pass_flight=((phase>=345 && phase<=349) || phase==351) && state.saved_ball_flight_flag==1 && state.area_ai_target &&
        (state.area_ai_target->recipient==255 || (state.area_ai_target->recipient>state.current.field.side && state.area_ai_target->recipient<=state.current.field.side+10)) && !state.area_ai_target->cost;
    const bool inactive_pass_result=ordinary_pass_flight && !state.current.field.selected_defenders &&
        (phase==351 ? state.current.field.elapsed<=1 : !state.current.field.elapsed) &&
        !state.area_contact && state.area_sequence_result<=4;
    if(area_flight && (!state.action || (state.action->action!=1 && !(ordinary_pass_flight && state.action->action==3)) || !state.area_ai_target || (!sampled_player7_flight && !ordinary_pass_flight && (state.area_ai_target->recipient<12 || state.area_ai_target->recipient>21)) || state.area_ai_target->cell>=240 || state.area_ai_target->cost>1023 || (!sampled_player7_flight && !ordinary_pass_flight && phase<135 && state.current.field.side!=((phase>=128 && phase<=133) ? 0 : 11)) || ((pass_capture_tick || pass_blocked_tick) && state.current.field.side!=0) || state.current.field.selected_defenders>(ordinary_pass_flight && state.current.field.side==0 ? 5 : 4) || (phase<114 && state.area_defender_cursor && !sampled_player7_flight && !ordinary_pass_flight) || (ordinary_pass_flight && state.area_defender_cursor>5) || (((phase>=117 && phase<=122) || (phase>=124 && phase<=149)) ? state.area_sequence_result>((phase>=120 && phase<=122) ? 1 : 3) : (state.area_sequence_result!=255 && !(ordinary_pass_flight && (state.area_sequence_result<=1 || inactive_pass_result))))))
        throw std::invalid_argument("Area flight requires its captured recipient and cleared sequence");
    if (phase>=345 && phase<=349 && (!ordinary_pass_flight || (phase>=348 && state.current.field.selected_defenders) ||
        (phase>=348 && state.area_ai_target->recipient==255) || (phase>=348 && state.current.field.ball_owner!=state.area_ai_target->recipient)))
        throw std::invalid_argument("Unsupported ordinary pass flight context");
    if (phase==351 && (!ordinary_pass_flight || !state.shot_flight || state.area_ai_target->recipient!=255 || state.current.field.selected_defenders ||
        state.current.field.ball_owner<=state.current.field.side || state.current.field.ball_owner>state.current.field.side+10 || state.current.field.elapsed>1 ||
        state.current.field.ball_cell!=state.shot_flight->destination))
        throw std::invalid_argument("Invalid free pass contest winner");
    // A race winner retains elapsed1. The timeout's stationary recovery clears
    // elapsed and places its recovered owner at the same ball high bytes.
    if(phase==351 && !state.current.field.elapsed) {
        const auto& owner=state.current.field.motion[field_motion_index(state.current.field.ball_owner)];
        if((owner.x>>8)!=state.current.field.ball_x || (owner.y>>8)!=state.current.field.ball_y)
            throw std::invalid_argument("Free pass timeout owner has not been positioned");
    }
    if (phase==350 && (!state.action || !state.recovery || !state.control || !state.scheduling ||
        state.current.field.ball_owner<=state.current.field.side || state.current.field.ball_owner>state.current.field.side+10 ||
        state.current.field.selected_defenders || state.area_defender_cursor>5 ||
        (state.area_sequence_result!=255 && state.area_sequence_result>1 &&
         (state.current.field.elapsed>1 || state.area_sequence_result>4)) ||
        state.saved_ball_flight_flag!=1 || (state.action->action!=1 && state.action->action!=3)))
        throw std::invalid_argument("Invalid ordinary pass control entry");
    if ((phase==352 || phase==353) && (!state.action || !state.recovery || !state.control || !state.scheduling ||
        state.current.field.ball_owner<=state.current.field.side || state.current.field.ball_owner>state.current.field.side+10 ||
        state.current.field.selected_defenders || !state.area_defender_cursor || state.area_defender_cursor>5 ||
        (state.area_sequence_result!=255 && state.area_sequence_result>1) || state.saved_ball_flight_flag!=1 || (state.action->action!=1 && state.action->action!=3)))
        throw std::invalid_argument("Invalid ordinary returned control boundary");
    if (phase==354 && (!state.action || !state.recovery || !state.control || !state.scheduling ||
        state.current.field.ball_owner<=state.current.field.side || state.current.field.ball_owner>state.current.field.side+10 ||
        !state.current.field.selected_defenders || state.current.field.selected_defenders>5 || !state.area_defender_cursor ||
        state.area_defender_cursor>5 || (state.area_sequence_result!=255 && state.area_sequence_result>1) || state.saved_ball_flight_flag!=1 ||
        state.current.clock.ball_mode || state.current.clock.script_flags || (state.action->action!=1 && state.action->action!=3)))
        throw std::invalid_argument("Invalid ordinary returned encounter boundary");
    if ((phase==355 || phase==356) && (!state.action || !state.recovery || !state.control || !state.scheduling ||
        state.current.field.ball_owner<=state.current.field.side || state.current.field.ball_owner>state.current.field.side+10 ||
        !state.current.field.selected_defenders || state.current.field.selected_defenders>5 || !state.area_defender_cursor ||
        state.area_defender_cursor>5 || (state.area_sequence_result!=255 && state.area_sequence_result>1) || state.saved_ball_flight_flag!=1 ||
        state.current.clock.ball_mode || state.current.clock.script_flags || state.action->action>=10 || state.action->menu_route ||
        (phase==356 && (state.action->action!=0 || !(state.action->cursor&128u))) ||
        state.control->facing || state.control->display_parameter || state.control->motion_requested))
        throw std::invalid_argument("Invalid ordinary returned action menu");
    if ((phase==357 || phase==358) && (!state.action || !state.recovery || !state.control || !state.scheduling || !state.area_contact ||
        state.current.field.side!=0 || state.current.field.ball_owner<1 || state.current.field.ball_owner>10 ||
        state.current.field.selected_defenders!=1 || state.recovery->opposing_player!=state.scheduling->selected_ids[0] ||
        (phase==357 && !state.area_defender_cursor) || state.area_defender_cursor>5 || state.area_sequence_result!=255 || state.saved_ball_flight_flag!=1 ||
        state.current.clock.ball_mode || state.current.clock.script_flags || state.action->action || state.action->menu_route ||
        state.area_contact->cursor || state.area_contact->defense_action!=1 || state.area_contact->defense_subtype ||
        state.area_contact->effect || state.area_contact->defender_power || state.area_contact->cost || state.area_contact->strength ||
        state.area_contact->loss || state.area_contact->score || state.area_contact->result || state.area_contact->weakened))
        throw std::invalid_argument("Invalid ordinary returned shot defense or preparation");
    if ((phase>=427 && phase<=429) && (!state.score || !state.action || !state.recovery || !state.control || !state.scheduling || state.area_contact || state.human_defense_choices ||
        state.score->left_goals!=1 || state.score->right_goals || state.score->kickoff!=4 || !state.current.clock.remaining || state.current.clock.extra_time ||
        state.current.field.side || state.current.field.ball_owner<1 || state.current.field.ball_owner>10 ||
        state.current.field.selected_defenders || state.scheduling->selected_ids!=std::array<std::uint8_t,5>{} || state.recovery->opposing_player!=20 ||
        state.recovery->ball_variant!=2 || state.recovery->x_jitter_control!=130 || state.current.field.elapsed!=(phase>=428 ? 0 : 5) ||
        (phase==429 && ((state.current.field.motion[field_motion_index(state.current.field.ball_owner)].x>>8)!=state.current.field.ball_x || (state.current.field.motion[field_motion_index(state.current.field.ball_owner)].y>>8)!=state.current.field.ball_y)) ||
        state.current.field.motion[field_motion_index(3)].status!=5 || state.action->action!=3 || state.action->power!=7 ||
        (phase==429 ? (state.control->facing!=0 && state.control->facing!=64) : state.control->facing!=0) ||
        state.control->motion_requested || state.area_defender_cursor!=2 || state.area_sequence_result!=2 || state.saved_ball_flight_flag!=1))
        throw std::invalid_argument("Invalid player3 one-two loose ball");
    if ((phase>=421 && phase<=426) && (!state.score || !state.action || !state.recovery || !state.control || !state.scheduling || !state.area_contact ||
        state.score->left_goals!=1 || state.score->right_goals || state.score->kickoff!=4 || !state.current.clock.remaining || state.current.clock.extra_time ||
        state.current.field.side || state.current.field.ball_owner<1 || state.current.field.ball_owner>10 ||
        state.current.field.selected_defenders!=(phase>=424 ? 0 : 1) || state.scheduling->selected_ids[0]!=(phase>=424 ? 0 : 20) || state.recovery->opposing_player!=20 ||
        state.current.field.roster[7].stamina!=305 || state.action->action || state.action->power!=5 ||
        (phase==421 ? state.control->motion_requested!=2 : phase>=423 ? state.control->motion_requested!=0 : (state.control->motion_requested!=0 && state.control->motion_requested!=2)) ||
        (phase>=423 && (state.current.field.elapsed!=(phase>=425 ? 0 : 3) || state.current.field.motion[field_motion_index(7)].status!=5 ||
          (phase==426 ? (state.control->facing!=0 && state.control->facing!=64) : state.control->facing!=0))) ||
        (phase==426 && ((state.current.field.motion[field_motion_index(state.current.field.ball_owner)].x>>8)!=state.current.field.ball_x || (state.current.field.motion[field_motion_index(state.current.field.ball_owner)].y>>8)!=state.current.field.ball_y)) ||
        state.control->last_carrier_cell!=128 || state.recovery->ball_variant!=1 || state.area_defender_cursor || state.area_sequence_result!=(phase==421 ? 255 : 2) ||
        state.area_contact->cursor || state.area_contact->defense_action!=2 || state.area_contact->defense_subtype ||
        (phase==421 && (state.area_contact->strength || state.area_contact->loss || state.area_contact->score || state.area_contact->result)) ||
        (phase>=422 && (state.area_contact->strength!=4 || state.area_contact->loss!=1 || state.area_contact->score!=80 || state.area_contact->result!=2)) || state.area_contact->weakened))
        throw std::invalid_argument("Invalid player7 shot defender preparation");
    if ((phase>=359 && phase<=364) && (!state.action || !state.recovery || !state.control || !state.scheduling || !state.area_contact ||
        state.current.field.side!=0 || state.current.field.ball_owner<1 || state.current.field.ball_owner>10 ||
        state.current.field.selected_defenders!=1 || state.recovery->opposing_player!=state.scheduling->selected_ids[0] ||
        state.area_defender_cursor!=(phase>=362 ? 1 : 0) || state.area_sequence_result!=(phase==359 ? 255 : 0) ||
        (phase>=363 && state.current.field.elapsed) ||
        state.saved_ball_flight_flag!=1 || state.current.clock.ball_mode || state.current.clock.script_flags || state.action->action || state.action->menu_route ||
        state.area_contact->cursor || state.area_contact->defense_action!=1 || state.area_contact->defense_subtype ||
        state.area_contact->result || state.area_contact->weakened || (phase==359 && (state.area_contact->strength || state.area_contact->loss || state.area_contact->score)) ||
        (phase>=360 && state.area_contact->loss!=state.area_contact->strength/4) || state.control->last_carrier_cell!=128 ||
        state.control->motion_requested!=2 || (state.recovery->ball_variant!=1 && state.recovery->ball_variant!=2)))
        throw std::invalid_argument("Invalid ordinary returned shot defender comparison");
    if ((phase>=365 && phase<=391) && (!state.action || !state.recovery || !state.control || !state.scheduling || !state.shot_flight || !state.ball_trajectory ||
        state.current.field.side!=0 || state.current.field.ball_owner<1 || state.current.field.ball_owner>10 || state.current.field.selected_defenders>5 ||
        state.current.field.elapsed!=((phase>=372 && phase<=374) ? 2 : (phase==383 || phase==385 || phase==386 || phase==387) ? 1 : 0) || state.area_defender_cursor!=(phase>=368 ? 0 : 1) || (phase>=368 && phase<=372 && !state.current.field.selected_defenders) || (phase>=373 && phase<=376 && state.current.field.selected_defenders) ||
        state.area_sequence_result!=((phase>=370 && phase<=381) ? 2 : 0) || state.saved_ball_flight_flag || state.action->action || state.action->menu_route!=((phase>=377 && phase<=385) ? 1 : 0) ||
        bool(state.area_contact)!=(phase>=369) || (state.shot_flight->loose_ball && !((phase>=365 && phase<=367) && state.shot_flight->destination==221 && state.shot_flight->distance==99)) || (phase>=379 && phase<=387 && state.current.field.selected_defenders) || (phase>=380 && !(state.action->cursor&128u)) || (phase>=381 && state.recovery->attack_subtype!=1) ||
        (phase>=369 && ((phase<373 && state.recovery->opposing_player!=state.scheduling->selected_ids[0]) ||
          state.recovery->ball_variant!=(phase==369 ? 0 : 1) || state.area_contact->cursor || state.area_contact->defense_action ||
          state.area_contact->defense_subtype || state.area_contact->weakened || state.area_contact->result!=(phase>=370 ? 2 : 0) ||
          (phase==369 && (state.area_contact->strength || state.area_contact->loss || state.area_contact->score)) ||
          (phase>=370 && state.area_contact->loss!=state.area_contact->strength/4)))))
        throw std::invalid_argument("Invalid ordinary returned shot flight setup or defender");
    if(((phase>=114 && phase<=122) || (phase>=124 && phase<=129)) && !state.current.field.selected_defenders)
        throw std::invalid_argument("Defended area arrival needs a selected defender");
    if(((phase>=114 && phase<=122) || (phase>=124 && phase<=129)) && state.area_defender_cursor>=state.current.field.selected_defenders)
        throw std::invalid_argument("Invalid queued pass defender cursor");
    if(phase==123 && (state.current.field.selected_defenders || !state.area_defender_cursor || state.area_defender_cursor>4 || state.current.field.elapsed))
        throw std::invalid_argument("Completed pass defenders need cleared selection and time");
    if(bool(state.area_pass_contact)!=((phase>=116 && phase<=122) || (phase>=124 && phase<=149) || shot_pass_context || (phase>=461 && phase<=466)))throw std::invalid_argument("Prepared pass defender needs saved context");
    if(shot_pass_context && (!state.recovery || !state.scheduling || state.area_pass_contact->saved_ball_variant!=0 ||
       state.recovery->ball_variant!=0 || state.area_defender_cursor>=state.current.field.selected_defenders ||
       state.recovery->opposing_player!=state.scheduling->selected_ids[state.area_defender_cursor]))
        throw std::invalid_argument("Shot pass defender preparation needs its zero stacked variant and selected defender");
    if(((phase>=116 && phase<=122) || (phase>=124 && phase<=149)) && (!state.recovery || !state.scheduling || state.area_pass_contact->saved_ball_variant<1 || state.area_pass_contact->saved_ball_variant>2 ||
       (phase>=118 ? (((phase>=130 && phase<=133) || phase>=138) ? state.recovery->ball_variant!=0 : state.recovery->ball_variant!=state.area_pass_contact->saved_ball_variant) : state.recovery->ball_variant!=0) || (((phase>=130 && phase<=133) || pass_capture_tick) ? state.recovery->opposing_player!=state.current.field.ball_owner : phase>=138 ? state.recovery->opposing_player>10 : phase>=134 ? (state.recovery->opposing_player<1 || state.recovery->opposing_player>10) : state.recovery->opposing_player!=state.scheduling->selected_ids[state.area_defender_cursor])))
        throw std::invalid_argument("Invalid prepared pass defender context");
    if(phase>=78 && phase<=94) {
        const auto& target=*state.area_ai_target;
        const auto subtype=phase>=79 ? state.recovery->attack_subtype&127u : state.recovery->attack_subtype;
        const bool terminal_presentation=(phase==86 || phase==89 || phase==94) && state.area_contact && state.area_contact->result>=2;
        if((phase>=81 && phase<=94) && !empty_attacking_area && ((terminal_presentation ? state.control->motion_requested!=0 : (state.control->motion_requested!=0 && state.control->motion_requested!=2 && state.control->motion_requested!=16)) ||
           (state.control->facing!=0 && state.control->facing!=64)))throw std::invalid_argument("Invalid announced area presentation state");
        if(phase==80 && state.control->motion_requested!=(state.recovery->ball_variant==1 ? 2 : 0))throw std::invalid_argument("Area defense entry needs acknowledged motion request");
        if(target.cost>1023 || (phase==78 && target.cost))throw std::invalid_argument("Invalid prepared area cost");
        if((state.action->cursor!=state.current.field.selected_defenders && !empty_attacking_area && !home_area_pass && !goal_restart_area) ||
           (state.action->action!=0 && state.action->action!=1 && state.action->action!=3 && state.action->action!=4 && state.action->action!=5 && state.action->action!=6) ||
           (state.recovery->ball_variant!=1 && state.recovery->ball_variant!=2) ||
           (state.action->action==1 && !goal_restart_area ? ((home_area_pass ? ((target.recipient<1 || target.recipient>10) && target.recipient!=255) : (target.recipient<12 || target.recipient>21)) || subtype) :
            (target.recipient || (target.cell && !((state.action->action==6 || (state.action->action==4 && !state.current.field.side)) && state.action->menu_route==2 && target.cell==state.current.field.ball_cell)) ||
             ((state.action->action==4 || (state.action->action==6 && !state.current.field.side)) ? subtype!=0 : subtype>1))))
            throw std::invalid_argument("Unsupported saved area AI choice");
        if(state.action->action==1 && !home_area_pass && !goal_restart_area) {
            const auto& m=state.current.field.motion[field_motion_index(target.recipient)];
            if(phase!=93 && target.cell!=field_cell_at(static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8)))
                throw std::invalid_argument("Area AI target cell disagrees with saved player position");
        }
    }
    const bool player5_dribble_contact=phase==20 && state.human_defense_choices && state.area_contact && state.action && state.action->action==2;
    const bool player7_shot_contact=phase==20 && state.human_defense_choices && state.area_contact && state.action && state.action->action==0;
    const bool player3_one_two_contact=phase==20 && state.human_defense_choices && state.area_contact && state.action && state.action->action==3;
    const bool player5_dribble_possession=player5_dribble_contact && state.area_sequence_result==3 &&
        !state.current.field.elapsed && state.current.field.side==11 && state.current.field.ball_owner>=12 && state.current.field.ball_owner<=21;
    if(bool(state.area_contact)!=((phase==508 || phase==509 || phase==510 || phase==511 || phase==512 || phase==513 || phase==514 || phase==515 || phase==516 || phase==517) || (phase>=488 && phase<=490) || (phase>=461 && phase<=466) || (phase>=421 && phase<=426) || (phase>=409 && phase<=414) || (phase>=336 && phase<=344) || phase==357 || phase==358 || phase==359 || phase==360 || phase==361 || phase==362 || phase==363 || phase==364 || phase==369 || phase==370 || phase==371 || phase==372 || phase==373 || phase==374 || phase==375 || phase==376 || phase==377 || phase==378 || phase==379 || phase==380 || phase==381 || phase==382 || phase==383 || phase==384 || phase==385 || phase==386 || phase==387 || phase==388 || (phase==389 || phase==390 || phase==391) || (phase>=82 && phase<=86) || phase==89 || phase==94 || (phase==111 || phase==112) || (phase>=117 && phase<=122) || (phase>=124 && phase<=149) || shot_pass_compared || player7_shot_contact || player3_one_two_contact || phase==171 || phase==172 || phase==173 || phase==174 || phase==175 || phase==176 || phase==177 || phase==178 || phase==179 || phase==180 || phase==181 || phase==182 || phase==183 || phase==184 || phase==185 || phase==186 || phase==187 || phase==189 || phase==190 || phase==191 || phase==192 || phase==193 || (phase>=252 && phase<=255) || (phase>=305 && phase<=309) || (phase>=315 && phase<=326) || score23_defender || player5_dribble_contact))throw std::invalid_argument("Area comparison requires saved contact context");
    if((phase==508 || phase==509 || phase==510 || phase==511 || phase==512 || phase==513 || phase==514 || phase==515 || phase==516 || phase==517) && (!state.action || !state.recovery || !state.scheduling || state.current.field.side!=(phase>=510 ? 11 : 0) || (phase>=516 ? (state.current.field.ball_owner<12 || state.current.field.ball_owner>21) : phase>=510 ? state.current.field.ball_owner!=11 : (state.current.field.ball_owner<1 || state.current.field.ball_owner>10)) || (phase>=512 && state.recovery->ball_variant!=2) || state.current.field.selected_defenders!=(phase>=515 ? 0 : 1) || state.recovery->opposing_player!=11 || state.scheduling->selected_ids[0]!=(phase>=515 ? 0 : 11) || (phase>=510 && (!state.control || state.control->facing!=64)) || state.action->menu_route!=3 || state.action->action!=(phase>=513 ? 1 : 0) || state.action->power!=4 || state.area_contact->cursor || state.area_contact->defense_action!=5 || state.area_contact->defense_subtype || state.area_contact->effect!=152 || state.area_contact->defender_power!=8 || state.area_contact->cost!=50 || state.area_contact->loss || (phase==508 ? (state.area_contact->strength || state.area_contact->score || state.area_contact->result) : (state.area_contact->strength!=4 || state.area_contact->score!=64 || state.area_contact->result!=3 || state.area_sequence_result!=3)) || state.area_contact->weakened))throw std::invalid_argument("Invalid direct goalkeeper preparation or comparison");
    if((phase==171 || phase==172) && (state.area_contact->cursor || state.area_contact->defense_action!=6 || state.area_contact->defense_subtype ||
       state.area_contact->effect || state.area_contact->strength || state.area_contact->loss || state.area_contact->score ||
       state.area_contact->result || (phase==171 && state.area_contact->weakened)))
        throw std::invalid_argument("Invalid captured action4 goalkeeper preparation");
    if(((phase>=173 && phase<=187) || phase==190 || phase==191 || phase==192 || phase==193) && (state.area_contact->cursor || state.area_contact->defense_action!=6 ||
       (state.area_contact->defense_subtype!=0 && state.area_contact->defense_subtype!=128) ||
       state.area_contact->effect || state.area_contact->loss!=state.area_contact->strength/4 ||
       (state.area_contact->result>1 && state.area_contact->result!=4) || state.area_sequence_result!=state.area_contact->result))
        throw std::invalid_argument("Invalid action4 goalkeeper comparison context");
    if(((phase==175 || phase==187) && state.area_contact->result!=0) || ((phase>=176 && phase<=186) && state.area_contact->result!=1))
        throw std::invalid_argument("Action4 goalkeeper handler requires its corresponding result");
    if((phase==190 || phase==191 || phase==192 || phase==193) && state.area_contact->result!=4)throw std::invalid_argument("Sampled keeper restart requires result4");
    if((phase==191 || phase==192 || phase==193) && (state.current.field.ball_owner<12 || state.current.field.ball_owner>21 || state.current.field.ball_cell!=30))throw std::invalid_argument("Invalid captured result4 restart formation");
    if(phase==187 && (!state.score || state.score->left_goals!=0 || state.score->right_goals!=1 || state.score->kickoff!=0))throw std::invalid_argument("Invalid sampled result0 goal score");
    if(phase==183 && (state.current.clock.remaining || !state.current.clock.extra_time || state.current.clock.ball_mode || (state.current.clock.script_flags&64u)))
        throw std::invalid_argument("Invalid action4 restart added-time boundary");
    if(phase==184 && state.current.clock.remaining)throw std::invalid_argument("Invalid action4 restart period-end boundary");
    if(shot_pass_compared && (!state.action || !state.area_pass_contact || state.area_contact->cursor!=state.area_defender_cursor || state.area_contact->defense_action!=2 ||
       state.area_contact->defense_subtype || state.area_contact->effect || state.area_contact->cost!=state.area_pass_contact->captured_cost ||
       state.area_contact->strength || state.area_contact->loss || state.area_contact->score!=255 || state.area_contact->result ||
       state.area_contact->weakened || state.area_sequence_result || state.action->menu_route))
        throw std::invalid_argument("Invalid shot pass zero-range comparison");
    if(phase==84 && (state.current.clock.remaining || !state.current.clock.extra_time ||
       state.current.clock.ball_mode || (state.current.clock.script_flags&64u)))
        throw std::invalid_argument("Invalid area contact added-time boundary");
    if(phase==91 && (state.current.clock.remaining || !state.current.clock.extra_time || state.current.clock.ball_mode || (state.current.clock.script_flags&64u)))throw std::invalid_argument("Invalid area prefix added-time boundary");
    if(phase==92 && state.current.clock.remaining)throw std::invalid_argument("Area prefix period end requires exhausted match clock");
    if(phase==85 && state.current.clock.remaining)
        throw std::invalid_argument("Area period end requires exhausted match clock");
    // The sampled pass winner retains $0616 after its selection count clears;
    // Field entry, input, clock, movement, contact and its menu retain one.
    // $8835 does not reset the previous pass cursor for an empty loop;
    // $8877 retains the completed count after clearing selected/elapsed.
    // In field/control/menu preparation this is inactive residue, even when
    // possession changed or a new opposing prefix was just selected. Active
    // contact contexts below continue to enforce their own cursor bounds.
    const bool ordinary_field_owner=(state.current.field.side==0 || state.current.field.side==11) &&
        state.current.field.ball_owner>state.current.field.side && state.current.field.ball_owner<=state.current.field.side+10;
    const bool pass_goal_area_handoff=phase==7 && state.action &&
        (state.action->action==1 || state.action->action==3) && !state.current.field.selected_defenders &&
        ordinary_field_owner;
    const bool inactive_pass_cursor=(phase==0 || phase==1 || phase==2 || phase==4 || phase==6 || pass_goal_area_handoff ||
        (phase>=9 && phase<=13) || (phase>=15 && phase<=19)) &&
        state.saved_ball_flight_flag==1 && state.area_defender_cursor<=5 &&
        state.action && state.control && state.recovery && state.experience &&
        !state.area_contact && !state.ordinary_pass_defenses && !state.area_defense &&
        !state.shot_progress && !state.shot_flight && !state.ball_trajectory;
    const bool inactive_field_cursor=(phase==0 || phase==1 || phase==2 || phase==4 || phase==5 || phase==6 || phase==7 ||
        (phase>=9 && phase<=13) || (phase>=15 && phase<=20)) &&
        ordinary_field_owner && state.action && state.action->action<=3 && state.control && state.recovery &&
        state.scheduling && state.experience && state.saved_ball_flight_flag<=1 &&
        !(phase==7 && (state.action->action==1 || state.action->action==3) &&
          (!state.saved_ball_flight_flag || (state.current.field.selected_defenders &&
           (state.scheduling->selected_ids[0]<11 ? 0 : 11)!=state.current.field.side))) &&
        !state.area_contact && !state.keeper_area && !state.area_defense && !state.area_ai_target &&
        !state.ordinary_pass_defenses && !state.ordinary_pass_candidates && !state.ordinary_pass_recipient &&
        !state.human_pass_cursor && !state.shot_progress && !state.shot_flight && !state.ball_trajectory;
    const bool legacy_active_field_contact=phase==20 && state.human_defense_choices && state.area_contact &&
        ordinary_field_owner && state.action && state.action->action<=3 && state.recovery && state.scheduling &&
        !state.keeper_area && !state.area_defense && state.current.field.selected_defenders<=(state.current.field.side==0?5:4) &&
        state.area_defender_cursor<state.current.field.selected_defenders &&
        state.area_contact->cursor==state.area_defender_cursor && state.area_contact->defense_action<=2 &&
        state.area_contact->defense_action==state.human_defense_choices->actions[state.area_defender_cursor] &&
        state.recovery->opposing_player==state.scheduling->selected_ids[state.area_defender_cursor];
    const bool recovery_result3_cursor=((phase>=0 && phase<=13) || phase==65 || phase==67 || (phase>=69 && phase<=72) || phase==78 || phase==79) &&
        state.area_defender_cursor<=5 && state.area_sequence_result==3 && ordinary_field_owner &&
        !state.area_contact && !state.shot_flight && !state.ball_trajectory;
    const bool loose_area_shot_cursor=((phase==6 || phase==7 || phase==65 || ((phase==18 || phase==19) && state.keeper_area)) &&
        state.area_defender_cursor<=5 && !state.saved_ball_flight_flag && state.current.field.side==0 &&
        state.action && (!state.action->action || (state.recovery && state.recovery->opposing_player!=0)));
    // Area choice/preparation precedes82B8. With an empty prefix82A5 skips
    // that initializer altogether, preserving the incoming pass or ground-contact cursor.
    const bool inactive_lifecycle_action6_cursor=state.lifecycle && state.action &&
        state.action->menu_route==2 && (state.action->action==6 || (state.action->action==4 && !state.current.field.side)) &&
        !state.current.field.selected_defenders && state.saved_ball_flight_flag<=1 &&
        ((phase>=65 && phase<=79) || empty_action6_area);
    const bool inactive_area_pass_cursor=((((phase>=65 && phase<=79) ||
        ((phase==18 || phase==19) && state.action && state.action->menu_route==1 && !state.current.field.selected_defenders) ||
        ((phase==90 || phase==93) && empty_attacking_area)) &&
        state.saved_ball_flight_flag==1) || inactive_lifecycle_action6_cursor) &&
        state.keeper_area && state.area_defender_cursor<=5 &&
        state.action && state.control && state.recovery && state.scheduling && state.experience &&
        !state.area_contact && !state.ordinary_pass_defenses && !state.shot_progress &&
        !state.shot_flight && !state.ball_trajectory;
    const bool shot_flight_cursor_residue=(phase==15 || phase==20 || phase==27 || phase==43 || (phase>=45 && phase<=49) ||
        (phase>=52 && phase<=54) || (phase==55 && state.score && state.score->kickoff==4 && state.shot_flight && !state.shot_flight->loose_ball) || phase==56) &&
        state.area_defender_cursor<=5 && ordinary_field_owner && state.action && !state.action->action &&
        !state.area_contact && (!state.shot_progress || ((phase==27 || phase==43 || phase==45 || phase==46) && !state.current.field.selected_defenders)) &&
        state.recovery && state.scheduling &&
        (phase<47 || state.shot_flight || phase==56);
    const bool keeper_caught_cursor=phase==57 && state.area_defender_cursor<=5 && state.current.field.side==0 && !state.current.field.ball_owner;
    if((phase<82 && state.area_defender_cursor && !inactive_pass_cursor && !inactive_field_cursor && !legacy_active_field_contact && !inactive_area_pass_cursor && !shot_flight_cursor_residue && !recovery_result3_cursor && !loose_area_shot_cursor && !keeper_caught_cursor && !player3_one_two_contact) ||
       (phase>=82 && phase<=94 && !inactive_area_pass_cursor && !(empty_area_attack5 && state.area_defender_cursor<=5) && !(goal_restart_area && state.action->action==1 && !state.current.field.selected_defenders && state.area_defender_cursor==1) && (state.area_defender_cursor>state.current.field.selected_defenders ||
        ((phase==88 || (phase>=90 && phase<=93)) ? state.area_defender_cursor!=state.current.field.selected_defenders :
         state.area_defender_cursor>=state.current.field.selected_defenders))) ||
       (phase==87 && !state.area_defender_cursor) ||
       (phase==89 && state.area_contact->result<2))
        throw std::invalid_argument("Invalid saved area defender cursor or exit at phase "+std::to_string(phase)+
            ", owner "+std::to_string(state.current.field.ball_owner)+", x "+std::to_string(state.current.field.ball_x)+", y "+std::to_string(state.current.field.ball_y)+", clock "+std::to_string(state.current.clock.remaining));
    const bool player5_dribble_terminal=player5_dribble_contact && state.area_sequence_result==3 &&
        (state.current.field.elapsed==2 || (state.current.field.elapsed==0 && state.current.field.movement_region==129));
    bool area_action6_defense_choices=(area_action6 || (phase>=78 && phase<=94)) &&
       state.lifecycle && state.action && state.action->menu_route==2 &&
       (state.action->action==6 || (state.action->action==4 && !state.current.field.side)) &&
       state.human_defense_choices;
    if(area_action6_defense_choices && state.area_defense) {
       for(unsigned i=0;i<4;++i) {
          if(state.area_defense->actions[i]!=state.human_defense_choices->actions[i] ||
             state.area_defense->subtypes[i]!=state.human_defense_choices->subtypes[i]) {
             area_action6_defense_choices=false;
             break;
          }
       }
    }
    const bool loose_shot_defender_choices=is_lifecycle_loose_shot_defender_phase(state) && state.human_defense_choices;
    const bool general_human_defense_choices=state.human_defense_choices && (phase==19 || phase==20) && state.score &&
       state.action && state.recovery && state.scheduling && state.control && state.experience &&
       (player5_dribble_possession || (state.current.field.side==0 && state.current.field.ball_owner>=1 && state.current.field.ball_owner<=10)) &&
       state.current.field.selected_defenders>0 && state.current.field.selected_defenders<=5 &&
       state.action->action<=3 && state.area_defender_cursor<=state.current.field.selected_defenders &&
       state.saved_ball_flight_flag<=1 && (state.action->action!=2 || !state.area_contact || player5_dribble_contact) &&
       std::all_of(state.human_defense_choices->actions.begin(),
                   state.human_defense_choices->actions.begin()+state.current.field.selected_defenders,
                   [](std::uint8_t a){return a<=6;}) &&
       std::all_of(state.human_defense_choices->subtypes.begin(),
                   state.human_defense_choices->subtypes.end(),
                   [&](std::uint8_t s){return state.special_move_context ? s<64 : s==0;});
    if(state.human_defense_choices && !area_action6_defense_choices && !loose_shot_defender_choices && !general_human_defense_choices)
        throw std::invalid_argument("Invalid sampled five-defender dribble context at phase " + std::to_string(phase));
    if(player3_one_two_contact && (state.recovery->ball_variant!=2 || (state.area_defender_cursor ? (state.control->facing!=0 && state.control->facing!=64) : state.control->facing!=64) || state.control->motion_requested || state.control->last_carrier_cell!=128 ||
       state.area_contact->cursor!=state.area_defender_cursor || state.area_contact->defense_action!=(state.area_defender_cursor ? 2 : 1) || state.area_contact->defense_subtype || state.area_contact->effect ||
       state.area_contact->defender_power!=8 || state.area_contact->cost!=(state.area_defender_cursor ? 50 : 60) || state.area_contact->weakened ||
       (state.area_sequence_result==255 ? (state.area_contact->strength || state.area_contact->loss || state.area_contact->score || state.area_contact->result) :
         state.area_defender_cursor==2 ? (state.area_sequence_result!=2 || state.area_contact->strength!=6 || state.area_contact->loss!=1 || state.area_contact->score!=74 || state.area_contact->result!=2) :
         state.area_defender_cursor==1 ? (state.area_sequence_result!=1 || state.area_contact->strength!=5 || state.area_contact->loss!=1 || state.area_contact->score!=102 || state.area_contact->result!=1) :
         (state.area_sequence_result!=0 || state.area_contact->strength!=1 || state.area_contact->loss || state.area_contact->score!=255 || state.area_contact->result))))
        throw std::invalid_argument("Invalid player3 one-two first defender comparison");
    if(player7_shot_contact && (state.area_defender_cursor>=5 || state.recovery->ball_variant!=1 || state.control->last_carrier_cell!=128 ||
       state.control->motion_requested!=((state.area_defender_cursor==0 && state.current.field.motion[field_motion_index(state.recovery->opposing_player)].status==0) ? 2 : 0) ||
       state.area_contact->cursor!=state.area_defender_cursor || state.area_contact->defense_action!=1 ||
       state.area_contact->defense_subtype || state.area_contact->effect || state.area_contact->defender_power!=18 || state.area_contact->cost!=60 ||
       state.area_contact->strength || state.area_contact->loss || state.area_contact->score!=(state.area_sequence_result==0 ? 255 : 0) || state.area_contact->result ||
       state.area_contact->weakened || (state.area_sequence_result!=255 && state.area_sequence_result!=0)))
        throw std::invalid_argument("Invalid player7 defender preparation");
    if(player5_dribble_terminal && ((state.current.field.elapsed!=2 && (state.current.field.elapsed!=0 || state.current.field.movement_region!=129)) || state.current.field.motion[field_motion_index(5)].status!=5 || state.control->facing!=64))
        throw std::invalid_argument("Invalid sampled player5 terminal clock state");
    if(player5_dribble_contact && (state.area_defender_cursor || state.area_contact->cursor || state.area_contact->defense_action!=1 ||
       state.area_contact->defense_subtype || state.area_contact->effect || state.area_contact->defender_power!=18 || state.area_contact->cost!=60 ||
       state.area_contact->weakened || state.area_contact->score ||
       (state.area_sequence_result==255 ? (state.area_contact->strength || state.area_contact->loss || state.area_contact->result) :
        (state.area_sequence_result!=3 || state.area_contact->strength!=4 || state.area_contact->loss!=1 || state.area_contact->result!=3))))
        throw std::invalid_argument("Invalid sampled player5 dribble defender comparison");
    if(state.area_contact && !((phase==508 || phase==509 || phase==510 || phase==511 || phase==512 || phase==513 || phase==514 || phase==515 || phase==516 || phase==517) || (phase>=488 && phase<=490) || (phase>=461 && phase<=466) || (phase>=421 && phase<=426) || (phase>=409 && phase<=414) || (phase>=336 && phase<=344) || phase==357 || phase==358 || phase==359 || phase==360 || phase==361 || phase==362 || phase==363 || phase==364 || phase==369 || phase==370 || phase==371 || phase==372 || phase==373 || phase==374 || phase==375 || phase==376 || phase==377 || phase==378 || phase==379 || phase==380 || phase==381 || phase==382 || phase==383 || phase==384 || phase==385 || phase==386 || phase==387 || phase==388 || (phase==389 || phase==390 || phase==391) || player5_dribble_contact || player7_shot_contact || player3_one_two_contact || score23_defender || (phase>=315 && phase<=326) || (phase>=305 && phase<=309) || (phase==111 || phase==112) || (phase>=117 && phase<=122) || (phase>=124 && phase<=149) || shot_pass_compared || phase==171 || phase==172 || phase==173 || phase==174 || phase==175 || phase==176 || phase==177 || phase==178 || phase==179 || phase==180 || phase==181 || phase==182 || phase==183 || phase==184 || phase==185 || phase==186 || phase==187 || phase==189 || phase==190 || phase==191 || phase==192 || phase==193 || (phase>=252 && phase<=255))) {
        const auto& c=*state.area_contact;
        const bool area_five_def=state.lifecycle && state.action && state.action->menu_route==2 &&
            (state.action->action==6 || (state.action->action==4 && !state.current.field.side)) &&
            state.human_defense_choices;
        if(c.cursor!=state.area_defender_cursor || c.cursor>=state.current.field.selected_defenders || c.cursor>=(area_five_def?5u:4u))
            throw std::invalid_argument("Invalid saved area comparison");
        const auto defense_action=c.cursor<4u?state.area_defense->actions[c.cursor]:state.human_defense_choices->actions[4];
        const auto defense_subtype=c.cursor<4u?state.area_defense->subtypes[c.cursor]:state.human_defense_choices->subtypes[4];
        if(state.recovery->opposing_player!=state.scheduling->selected_ids[c.cursor] ||
           c.defense_action!=defense_action ||
           (c.defense_action < 2 || c.defense_action > 4) ||
           (c.defense_subtype&127u)!=defense_subtype ||
           c.result>3 || c.cost>1534 || c.loss!=c.strength/4)
            throw std::invalid_argument("Invalid saved area comparison");
    }
    if(((phase>=117 && phase<=122) || (phase>=124 && phase<=149)) && (state.area_contact->cursor!=state.area_defender_cursor || state.area_contact->defense_action!=2 ||
       (state.area_contact->defense_subtype!=0 && state.area_contact->defense_subtype!=128) ||
       state.area_contact->result!=state.area_sequence_result || state.area_contact->weakened ||
       state.area_contact->loss!=state.area_contact->strength/4))
        throw std::invalid_argument("Invalid pass defender comparison context");
    if(phase==124 && state.area_sequence_result!=2)throw std::invalid_argument("Positioned blocked pass requires result2");
    if(phase>=125 && phase<=127 && state.area_sequence_result<2)throw std::invalid_argument("Pass terminal clock requires result2 or3");
    if((phase>=128 && phase<=133) && (state.area_sequence_result!=3 || state.current.field.ball_owner!=state.recovery->opposing_player || ((phase==129 || phase==130) && state.current.field.elapsed) || ((phase>=131 && phase<=133) && state.current.field.elapsed>1) || (phase>=130 && state.current.field.selected_defenders)))
        throw std::invalid_argument("Captured pass requires the defending player as owner");
    if((phase>=134 && phase<=141) && (state.area_sequence_result!=2 || state.current.field.selected_defenders || state.area_defender_cursor>3 || ((phase==135 || phase==137 || phase==138) && state.current.field.elapsed) || ((phase>=139 && phase<=141) && state.current.field.elapsed>1) || (phase>=139 && state.current.field.side!=0)))
        throw std::invalid_argument("Blocked pass recovery needs a cleared defender queue");
    if(phase==136 && state.current.field.ball_x>=48 && state.current.field.ball_x<208 && state.current.field.ball_y>=80 && state.current.field.ball_y<176)
        throw std::invalid_argument("Blocked pass boundary requires an out-of-play ball");
    if((pass_capture_tick || pass_blocked_tick) && (state.area_sequence_result!=(pass_capture_tick ? 3 : 2) || state.current.field.selected_defenders || state.current.field.elapsed!=1))
        throw std::invalid_argument("Area pass control tick requires its completed clock state");
    if((phase==81 && state.area_sequence_result!=0) ||
       (phase>=82 && phase<=86 && state.area_sequence_result!=state.area_contact->result) ||
       (phase==89 && state.area_sequence_result!=state.area_contact->result) ||
       ((phase==87 || phase==88 || (phase>=90 && phase<=92)) &&
        state.area_sequence_result!=255 && state.area_sequence_result>1) ||
       (phase==93 && state.area_sequence_result>1) ||
       (phase==94 && state.area_sequence_result!=state.area_contact->result) ||
       (phase==95 && state.area_sequence_result!=255 && !(home_area_pass && state.action->menu_route==2 && state.area_sequence_result<=4)))
        throw std::invalid_argument("Invalid saved final area sequence result");
    if(phase==68 && state.current.field.selected_defenders)
        throw std::invalid_argument("Empty area defense completion requires no selected players");
    if (bool(state.shot_flight) != ((phase >= 494 && phase <= 498) || (phase >= 46 && phase <= 56) || phase==59 || (phase>=150 && phase<=159) || phase==188 || phase==189 || phase==243 || phase==364 || phase==455 || phase==456 || phase==457 || phase==458 || phase==459 || (phase>=460 && phase<=466) || (phase>=400 && phase<=414) || (phase>=365 && phase<=391) || score23_shot_flight || score25_shot || area_flight))
        throw std::invalid_argument("Flight setup requires exactly one shot context");
    if (state.shot_flight && (state.shot_flight->destination >= 240 || (state.shot_flight->counter != 255 && !(area_flight && (state.shot_flight->counter==38 || state.shot_flight->counter==77))) || (area_flight && (state.shot_flight->destination!=state.area_ai_target->cell || state.shot_flight->loose_ball))))
        throw std::invalid_argument("Unsupported initial shot flight context");
    const bool trajectory=(phase>=456 && phase<=466) || (phase>=47 && phase<=56) || phase==59 || (phase>=150 && phase<=159) || phase==188 || phase==189 || (phase>=400 && phase<=414) || (phase>=292 && phase<=294) || (phase>=328 && phase<=330) || (phase>=365 && phase<=391) || area_flight;
    if(bool(state.ball_trajectory)!=trajectory)
        throw std::invalid_argument("Numeric flight requires exactly one trajectory context");
    if(state.ball_trajectory) {
        const auto& t=*state.ball_trajectory;const auto& f=state.current.field;
        const bool observed_rebound_cell=f.ball_cell==5 &&
            ((phase==96 && state.action && state.action->menu_route==1 && state.area_ai_target) ||
             (((phase>=50 && phase<=56) || phase==59) && state.shot_flight && state.shot_flight->destination==5));
        if(!state.recovery || !state.scheduling || t.flags!=(area_flight?1:state.saved_ball_flight_flag) || t.direction!=state.recovery->x_jitter_control ||
            (t.x>>8)!=f.ball_x || (t.y>>8)!=f.ball_y ||
            (!(observed_rebound_cell || (((phase>=124 && phase<=127) || (phase>=134 && phase<=137)) && state.area_sequence_result==2) || phase==371 || phase==372 || phase==373 || phase==374 || phase==375 || phase==376 || phase==377 || phase==378 || phase==379 || phase==380 || phase==381 || phase==382 || phase==383 || phase==384 || phase==385 || phase==386 || phase==387 || phase==388 || (phase==389 || phase==390 || phase==391)) && field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell) || (f.elapsed && !((phase==347 && f.selected_defenders && state.area_defender_cursor<f.selected_defenders && f.elapsed==state.area_defender_cursor) || phase==464 || phase==411 || phase==351 || phase==372 || phase==373 || phase==374 || phase==383 || phase==385 || phase==386 || phase==387 || phase==388 || (phase==389 || phase==390 || phase==391) || (phase>=114 && phase<=122) || (phase>=124 && phase<=128) || (phase>=131 && phase<=133) || phase==134 || phase==136 || (phase>=139 && phase<=141) || (phase>=150 && phase<=156) || phase==158 || phase==159 || pass_capture_tick || pass_blocked_tick)) ||
            ((phase==50 || phase==51 || phase==52 || phase==54 || phase==55) && f.selected_defenders) ||
            ((phase==47 || phase==328) && (!t.vx && !t.vy)) ||
            ((phase==47 || phase==328) && f.ball_cell==state.shot_flight->destination) ||
            ((phase==48 || phase==329) && f.ball_cell==state.shot_flight->destination) ||
            (((phase>=49 && phase<=56) || phase==59 || phase==97 || (phase>=150 && phase<=159) || phase==188 || phase==189 || phase==330) && f.ball_cell!=state.shot_flight->destination) ||
            (phase==96 && (f.ball_cell==state.shot_flight->destination || (!t.vx && !t.vy))) ||
            (phase==97 && f.selected_defenders) ||
            (phase==98 && f.ball_cell==state.shot_flight->destination) ||
            (phase==99 && f.ball_cell!=state.shot_flight->destination) ||
            ((phase==365 || phase==366) && f.ball_cell==state.shot_flight->destination) ||
            (phase==365 && !t.vx && !t.vy) ||
            ((phase>=367 && phase<=391) && f.ball_cell!=state.shot_flight->destination) ||
            (phase==345 && (f.ball_cell==state.shot_flight->destination || (!t.vx && !t.vy))) ||
            (phase==346 && f.ball_cell==state.shot_flight->destination) ||
            (phase==347 && f.ball_cell!=state.shot_flight->destination) ||
            (phase==348 && f.ball_cell!=state.shot_flight->destination) ||
            (phase==100 && (f.ball_cell!=state.shot_flight->destination || f.selected_defenders || f.ball_owner!=state.area_ai_target->recipient)) ||
            (phase==101 && (f.selected_defenders || f.ball_owner!=state.area_ai_target->recipient)) ||
            (phase==50 && (t.vx || t.vy)))
            throw std::invalid_argument("Unsupported numeric flight boundary");
    }
    const bool sampled_kickoff_loose_defenders=(phase==150 || phase==151 || phase==188 || phase==189) && !state.saved_ball_flight_flag && state.shot_flight && state.shot_flight->loose_ball &&
       state.current.field.side==0 && state.current.field.ball_owner>=1 && state.current.field.ball_owner<=10 &&
       state.current.field.selected_defenders==2 && state.scheduling && state.scheduling->selected_ids[0]==19 && state.scheduling->selected_ids[1]==14 &&
       state.score && state.score->kickoff==4 && state.kickoff_formation;
    const bool lifecycle_loose_shot_defenders=is_lifecycle_loose_shot_defender_phase(state);
    if(((phase>=150 && phase<=156) || phase==158 || phase==159 || phase==188 || phase==189) && ((!state.saved_ball_flight_flag && !sampled_kickoff_loose_defenders && (phase==188 || phase==189 || !lifecycle_loose_shot_defenders)) || state.current.field.side!=0 ||
       !state.current.field.selected_defenders || state.current.field.selected_defenders>5 || state.area_defender_cursor>=state.current.field.selected_defenders))
        throw std::invalid_argument("Shot pass defenders require a nonempty side0 prefix and valid cursor");
    if((phase==188 || phase==189) && (!sampled_kickoff_loose_defenders || state.area_defender_cursor || state.area_sequence_result!=(phase==188 ? 255 : 2) ||
       !state.recovery || state.recovery->opposing_player!=19 || state.recovery->ball_variant))
        throw std::invalid_argument("Prepared sampled loose-shot defender requires the first observed player");
    if(phase==189 && (!state.area_contact || state.area_contact->cursor || state.area_contact->defense_action || state.area_contact->defense_subtype ||
       state.area_contact->effect || state.area_contact->defender_power!=19 || state.area_contact->cost || state.area_contact->strength!=9 ||
       state.area_contact->loss!=2 || state.area_contact->score!=78 || state.area_contact->result!=2 || state.area_contact->weakened))
        throw std::invalid_argument("Unsupported sampled loose-shot comparison");
    if(phase>=150 && phase<=152 && state.area_sequence_result!=255)
        throw std::invalid_argument("Pending shot pass defender must not retain the prior result");
    if(phase==157 && ((!state.saved_ball_flight_flag && !lifecycle_loose_shot_defenders) || state.current.field.side!=0 || state.current.field.selected_defenders ||
       state.current.field.elapsed || !state.area_defender_cursor || state.area_defender_cursor>5 || state.area_sequence_result!=255))
        throw std::invalid_argument("Completed shot pass defenders require a cleared prefix and elapsed time");
    if(phase==158 && (state.current.clock.remaining || !state.current.clock.extra_time || state.current.clock.ball_mode || (state.current.clock.script_flags&64u)))
        throw std::invalid_argument("Invalid shot pass added-time boundary");
    if(phase==159 && state.current.clock.remaining)throw std::invalid_argument("Invalid shot pass period-end boundary");
    if(phase==155 && (!state.control || (state.control->facing!=0 && state.control->facing!=64)))
        throw std::invalid_argument("Shot pass result needs captured facing");
    if((phase==51 && !state.shot_flight->loose_ball) || (((phase>=52 && phase<=56) || phase==59) && state.shot_flight->loose_ball))
        throw std::invalid_argument("Flight return phase does not match saved loose/keeper route");
    if(bool(state.keeper_decision)!=(phase==55 || phase==56 || phase==59 || phase==390 || phase==391 || phase==497 || phase==498) ||
       (state.keeper_decision && (state.keeper_decision->cursor ||
        state.keeper_decision->result_code>(phase==55?1:(phase==390 || phase==391)?0:3) || state.keeper_decision->defense_action>3 ||
        ((phase==55 || phase==390 || phase==391) && (state.keeper_decision->defense_action || state.keeper_decision->defense_subtype || state.keeper_decision->effect)))))
        throw std::invalid_argument("Stunned keeper decision needs one valid result/cursor context");
    if((phase>=194 && phase<=200) && (!state.action || !state.recovery || !state.control || !state.experience || !state.score ||
       !state.kickoff_formation || state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 ||
       state.current.field.ball_cell!=140 ||
       state.current.field.roster[state.current.field.ball_owner].type!=23 || state.current.field.selected_defenders ||
       state.experience->opponent_stage || !state.current.clock.remaining ||
       state.control->last_carrier_cell!=(phase>=199 ? 128 : phase>=197 ? 0 : 140) || state.score->kickoff!=4 ||
       state.current.clock.script_flags!=(phase>=196 ? 0 : 128) || state.current.clock.ball_mode!=(phase>=196 ? 0 : 128) ||
       (phase>=198 && (state.current.field.elapsed!=0 || state.current.field.movement_region!=140)) ||
       (phase>=199 && (state.recovery->special_owner_flags!=0 || state.recovery->ball_variant!=1 || state.control->facing!=((state.score->left_goals==3 && state.score->right_goals==5) ? 0 : 64) || state.control->display_parameter!=0 || state.control->motion_requested!=0)) ||
       state.action->action!=1 || state.action->power!=(phase==194 ? 22 : 21) || state.recovery->attack_subtype!=(phase==194 ? 0 : 128)))
        throw std::invalid_argument("Invalid sampled opponent AI choice state");
    if(bool(state.sampled_field_pass)!=(phase==112 || phase==200 || phase==229 || phase==235 || phase==261 || phase==326 || phase==344 || phase==514 || phase==515 || phase==516 || phase==517) || (state.sampled_field_pass && phase!=344 && phase!=514 && phase!=515 && phase!=516 && phase!=517 &&
       (state.sampled_field_pass->recipient!=(phase==326 ? 7 : phase==112 ? 255 : phase==229 ? 12 : 19) || state.sampled_field_pass->destination!=((phase==200 && state.score && state.score->left_goals==3 && state.score->right_goals==5) ? 70 : phase==112 ? 87 : phase==261 ? 63 : phase==235 ? 79 : phase==229 ? 142 : 103) ||
        state.sampled_field_pass->counter!=255 || state.sampled_field_pass->distance!=((phase==200 && state.score && state.score->left_goals==3 && state.score->right_goals==5) ? 4 : phase==112 ? 2 : 3))))
        throw std::invalid_argument("Invalid sampled opponent pass target context");
    if((phase==514 || phase==515 || phase==516 || phase==517) && (state.sampled_field_pass->recipient!=21 || state.sampled_field_pass->destination!=174 || state.sampled_field_pass->counter!=26 || state.sampled_field_pass->distance!=4))throw std::invalid_argument("Invalid direct goalkeeper outlet target");
    if(phase==514 || phase==515 || phase==516 || phase==517) {const auto& receiver=state.current.field.motion[field_motion_index(21)];if(field_cell_at(static_cast<std::uint8_t>(receiver.x>>8),static_cast<std::uint8_t>(receiver.y>>8))!=state.sampled_field_pass->destination)throw std::invalid_argument("Direct goalkeeper outlet target disagrees with receiver position");}
    if(phase==344) {
        const auto recipient=state.sampled_field_pass->recipient;
        std::uint8_t x=0,y=0;
        if(recipient!=255 && recipient==*state.ordinary_pass_recipient) {
            const auto& actor=state.current.field.motion[field_motion_index(recipient)];
            x=static_cast<std::uint8_t>(actor.x>>8);y=static_cast<std::uint8_t>(actor.y>>8);
        }
        if(recipient!=*state.ordinary_pass_recipient || state.sampled_field_pass->counter!=255 ||
           state.sampled_field_pass->destination>=240 || state.sampled_field_pass->destination!=resolve_pass_target_cell(recipient,*state.human_pass_cursor,x,y))
            throw std::invalid_argument("Invalid resolved ordinary pass target");
    }
    if(phase==200 || phase==229 || phase==235 || phase==261) {
        const auto& recipient=state.current.field.motion[field_motion_index(state.sampled_field_pass->recipient)];
        if(field_cell_at(static_cast<std::uint8_t>(recipient.x>>8),static_cast<std::uint8_t>(recipient.y>>8))!=state.sampled_field_pass->destination)
            throw std::invalid_argument("Sampled opponent pass target disagrees with receiver position");
    }
    const bool postgoal_mixed=(phase==205 || (phase>=215 && phase<=218) || phase==227 || phase==228 || phase==229) && state.area_defense &&
       state.area_defense->actions==std::array<std::uint8_t,4>{0,6,6,255};
    const bool postgoal_skipped=(phase>=205 && phase<=207) && state.area_defense &&
       state.area_defense->actions==std::array<std::uint8_t,4>{6,6,6,255};
    const bool postgoal_field_contact=((phase>=201 && phase<=204) || postgoal_mixed || postgoal_skipped) && state.action && state.recovery && state.control && state.experience && state.score && state.scheduling &&
       state.kickoff_formation && state.saved_ball_flight_flag==1 && state.current.field.side==11 && state.current.field.ball_owner>=12 && state.current.field.ball_owner<=21 &&
       state.current.field.ball_cell==91 && state.current.field.elapsed==((phase==228 || phase==229) ? 19 : 1) &&
       state.current.field.selected_defenders==3 && state.scheduling->selected_ids==std::array<std::uint8_t,5>{3,8,9,0,0} &&
       !state.experience->opponent_stage &&
       state.current.clock.remaining>0 && state.current.clock.extra_time==((phase==228 || phase==229) ? 13 : 9) && !state.current.clock.script_flags && !state.current.clock.ball_mode &&
       state.score->left_goals==2 && state.score->right_goals==1 && state.score->kickoff==4 &&
       !state.control->display_parameter && !state.control->motion_requested && state.action->action==((phase==228 || phase==229) ? 1 : 2) &&
       state.action->power==((phase==207 || (phase>=216 && phase<=218) || phase==227 || phase==228 || phase==229) ? 24 : 21) && (phase<206 || state.recovery->attack_subtype==((phase==206 || phase==215 || phase==228 || phase==229) ? 0 : 128));
    const bool third_return_contact=(phase>=201 && phase<=207) && state.action && state.recovery && state.control && state.experience && state.score && state.scheduling &&
       state.current.field.side==11 && state.current.field.ball_owner>=12 && state.current.field.ball_owner<=21 && state.current.field.ball_cell==87 &&
       state.current.field.elapsed==1 && state.current.field.selected_defenders==1 && state.scheduling->selected_ids==std::array<std::uint8_t,5>{5,0,0,0,0} &&
       state.current.clock.remaining>0 && !state.current.clock.extra_time &&
       !state.current.clock.script_flags && !state.current.clock.ball_mode && state.score->left_goals==1 && !state.score->right_goals && state.score->kickoff==4 &&
       !state.control->display_parameter && !state.control->motion_requested && state.action->action==2 && state.action->power==(phase==207 ? 4 : 12);
    if(((phase>=201 && phase<=208) || ((phase>=215 && phase<=218) || phase==227 || (phase==228 || phase==229))) && !postgoal_field_contact && !third_return_contact && (!state.action || !state.recovery || !state.control || !state.experience || !state.score || !state.scheduling ||
       !state.kickoff_formation || state.saved_ball_flight_flag!=1 || state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 ||
       state.current.field.ball_cell!=103 || state.current.field.elapsed!=((phase==228 || phase==229) ? 19 : phase==208 ? 0 : 1) ||
       state.current.field.selected_defenders!=3 || state.scheduling->selected_ids!=std::array<std::uint8_t,5>{3,7,8,0,0} ||
       state.experience->opponent_stage ||
       !state.current.clock.remaining || state.current.clock.extra_time!=((phase==228 || phase==229) ? 9 : 5) || state.current.clock.script_flags || state.current.clock.ball_mode ||
       state.score->left_goals!=1 || state.score->right_goals!=0 || state.score->kickoff!=4 ||
       state.control->display_parameter || state.control->motion_requested || state.action->action!=((phase==228 || phase==229) ? 1 : phase>=206 ? 2 : 1) || state.action->power!=(((phase>=207 && phase<=208) || ((phase>=216 && phase<=218) || phase==227 || (phase==228 || phase==229))) ? 24 : 21) ||
       ((phase==206 || phase==215) && state.recovery->attack_subtype!=0) || (((phase>=207 && phase<=208) || ((phase>=216 && phase<=218) || phase==227)) && state.recovery->attack_subtype!=128)))
        throw std::invalid_argument("Invalid sampled opponent contact presentation");
    if((phase==217 || phase==218 || phase==227 || (phase==228 || phase==229)) && (state.recovery->opposing_player!=3 || state.control->last_carrier_cell!=0 || ((phase==218 || phase==227 || (phase==228 || phase==229)) && state.current.field.roster[3].stamina!=0)))
        throw std::invalid_argument("Invalid sampled mixed defender preparation");
    if((phase==227 || (phase==228 || phase==229)) && state.area_sequence_result!=4)throw std::invalid_argument("Invalid sampled mixed defender result");
    if((phase==228 || phase==229) && (state.recovery->attack_subtype!=0 || state.control->facing!=(postgoal_field_contact ? 0 : 64)))throw std::invalid_argument("Invalid sampled result4 pass handoff");
    if(phase==202 && (!state.area_defense || state.action->cursor!=0 || state.action->menu_route!=0 || state.action->auxiliary!=0 ||
       state.action->flash_counter!=(third_return_contact ? 192 : postgoal_field_contact ? 13 : 128) || state.area_defense->blink!=((postgoal_field_contact || third_return_contact) ? 13 : 7) || state.area_defense->pressed || state.area_defense->actions!=std::array<std::uint8_t,4>{255,255,255,255} ||
       state.area_defense->subtypes!=std::array<std::uint8_t,4>{0,0,0,0}))
        throw std::invalid_argument("Invalid sampled field defense prompt");
    if((phase==203 || phase==204) && third_return_contact && (!state.area_defense || state.action->cursor>(phase==203 ? 1 : 0) || (state.action->flash_counter!=128 && state.action->flash_counter!=192) ||
       (state.area_defense->actions!=std::array<std::uint8_t,4>{0,255,255,255} && state.area_defense->actions!=std::array<std::uint8_t,4>{255,255,255,255}) ||
       state.area_defense->subtypes!=std::array<std::uint8_t,4>{0,0,0,0} ||
       (state.action->cursor==1 && (state.area_defense->actions[0]!=0 || state.area_defense->blink!=0 || state.action->flash_counter!=128))))
        throw std::invalid_argument("Invalid third-return defense selection");
    if((phase>=203 && phase<=208) || ((phase>=215 && phase<=218) || phase==227 || (phase==228 || phase==229))) {
        const auto& defense=*state.area_defense;const auto cursor=state.action->cursor;
        if(state.action->menu_route!=0 || state.action->auxiliary!=0 || cursor>3 || defense.blink>13 ||
           (phase==204 ? (!(defense.pressed&128u) || cursor>=3 || defense.actions[cursor]==255 ||
                          state.recovery->opposing_player!=state.scheduling->selected_ids[cursor]) : defense.pressed!=0) ||
           (phase>=205 && cursor!=(third_return_contact ? 1 : 3)) ||
           ((phase>=206 && phase<=208) && defense.actions!=(third_return_contact ? std::array<std::uint8_t,4>{0,255,255,255} : std::array<std::uint8_t,4>{6,6,6,255})) ||
           (((phase>=215 && phase<=218) || phase==227 || (phase==228 || phase==229)) && defense.actions!=std::array<std::uint8_t,4>{0,6,6,255}))
            throw std::invalid_argument("Invalid sampled field defense poll");
        for(unsigned i=0;i<4;++i)
            if((defense.actions[i]!=255 && defense.actions[i]>6) || defense.subtypes[i]!=0 ||
               (i>=3 && defense.actions[i]!=255) || (i<cursor && defense.actions[i]==255))
                throw std::invalid_argument("Invalid sampled field defense choices");
    }
    const bool postgoal_sampled_shot=(phase>=211 && phase<=214 && state.current.clock.extra_time==13);
    const bool later_sampled_shot=(phase>=211 && phase<=214 && (state.current.clock.extra_time==9 || postgoal_sampled_shot));
    if((phase>=209 && phase<=214) && (!state.action || !state.recovery || !state.control || !state.experience || !state.score || !state.scheduling ||
       !state.kickoff_formation || state.saved_ball_flight_flag!=1 || state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 ||
       state.current.field.ball_cell!=67 || state.current.field.elapsed!=(phase==212 ? 2 : phase>=213 ? 0 : 1) ||
       state.current.field.selected_defenders || state.current.field.roster[state.current.field.ball_owner].type!=23 ||
       state.experience->opponent_stage || !state.current.clock.remaining || state.current.clock.extra_time!=(postgoal_sampled_shot ? 13 : later_sampled_shot ? 9 : 5) ||
       state.control->controlled_player!=(later_sampled_shot ? 4 : 2) || state.control->last_carrier_cell!=(phase==214 ? 128 : phase>=212 ? 0 : 67) || state.score->left_goals!=(postgoal_sampled_shot ? 2 : 1) || state.score->right_goals!=(postgoal_sampled_shot ? 1 : 0) ||
       state.score->kickoff!=4 || state.action->action!=0 || state.action->power!=(phase==209 ? 24 : 22) || state.recovery->attack_subtype!=(phase==209 ? 0 : 128) ||
       state.current.clock.script_flags!=(phase>=211 ? 0 : 128) || state.current.clock.ball_mode!=(phase>=211 ? 0 : 128) ||
       (phase==214 && (state.recovery->ball_variant!=1 || state.control->display_parameter!=0 || state.control->motion_requested!=2))))
        throw std::invalid_argument("Invalid sampled opponent shot choice");
    if((phase>=230 && phase<=235) && (!state.action || !state.recovery || !state.control || !state.experience || !state.score || !state.scheduling || !state.kickoff_formation ||
       state.saved_ball_flight_flag!=1 || state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 ||
       state.current.field.ball_cell!=130 || state.current.field.elapsed!=((phase==234 || phase==235) ? 0 : 1) ||
       state.current.field.roster[state.current.field.ball_owner].type!=23 || state.current.field.selected_defenders ||
       state.experience->opponent_stage || !state.current.clock.remaining ||
       state.current.clock.script_flags!=(phase>=232 ? 0 : 128) || state.current.clock.ball_mode!=(phase>=232 ? 0 : 128) || state.control->controlled_player!=6 ||
       state.control->last_carrier_cell!=((phase==234 || phase==235) ? 128 : phase==233 ? 0 : 130) || state.control->display_parameter!=((phase==234 || phase==235) ? 0 : 2) || state.control->motion_requested!=((phase==234 || phase==235) ? 0 : 1) ||
       state.score->kickoff!=4 || state.action->action!=1 ||
       state.action->power!=(phase==230 ? 24 : 21) || state.recovery->attack_subtype!=(phase==230 ? 0 : 128)))
        throw std::invalid_argument("Invalid sampled player12 pass choice");
    if((phase==234 || phase==235) && (state.current.field.movement_region!=140 || state.recovery->ball_variant!=1 || state.control->facing!=64))throw std::invalid_argument("Invalid sampled player12 pass handoff");
    if((phase==236 || phase==237) && (!state.action || !state.recovery || !state.control || !state.experience || !state.score || !state.scheduling || !state.kickoff_formation ||
       state.saved_ball_flight_flag!=1 || state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 ||
       state.current.field.ball_cell!=67 || state.current.field.elapsed!=1 ||
       state.current.field.roster[state.current.field.ball_owner].type!=23 || state.current.field.selected_defenders ||
       state.experience->opponent_stage || !state.current.clock.remaining ||
       state.current.clock.script_flags!=128 || state.current.clock.ball_mode!=128 || state.control->controlled_player!=4 ||
       state.control->last_carrier_cell!=67 || state.control->display_parameter!=2 || state.control->motion_requested!=1 ||
       state.score->kickoff!=4 || state.action->action!=0 ||
       state.action->power!=(phase==236 ? 21 : 22) || state.recovery->attack_subtype!=(phase==236 ? 0 : 128)))
        throw std::invalid_argument("Invalid sampled player19 shot choice");
    if((phase>=238 && phase<=243) && (!state.action || !state.recovery || !state.control || !state.experience || !state.score || !state.scheduling || !state.kickoff_formation || !state.area_defense ||
       state.saved_ball_flight_flag!=1 || state.current.field.side!=0 || state.current.field.ball_owner<1 || state.current.field.ball_owner>10 || state.current.field.ball_cell!=87 ||
       state.current.field.elapsed!=(phase>=242 ? 0 : phase==241 ? 4 : phase==240 ? 2 : 1) || state.current.field.selected_defenders!=1 || state.scheduling->selected_ids!=std::array<std::uint8_t,5>{17,0,0,0,0} ||
       state.current.field.roster[state.current.field.ball_owner].stamina!=15 || state.current.field.roster[17].type!=23 || state.current.field.roster[17].stamina!=100 ||
       !state.current.clock.remaining || state.current.clock.extra_time!=9 ||
       state.score->left_goals!=1 || state.score->right_goals!=1 || state.score->kickoff!=4 || state.action->action!=0 || state.action->power!=22 ||
       state.recovery->opposing_player!=17 || state.recovery->attack_subtype!=128 || state.recovery->ball_variant!=(phase>=239 ? 1 : 0) || state.control->motion_requested!=(phase==239 ? 2 : 0) || state.area_sequence_result!=(phase>=239 ? 0 : 255) ||
       state.area_defense->actions!=std::array<std::uint8_t,4>{1,6,6,255} || state.area_defense->subtypes!=std::array<std::uint8_t,4>{0,0,0,0} || state.area_defense->blink!=13 || state.area_defense->pressed))
        throw std::invalid_argument("Invalid sampled home shot defender choice");
    if((phase>=240 && phase<=243) && (state.current.field.roster[state.current.field.ball_owner].type!=23 || state.current.field.motion[field_motion_index(17)].status!=6 || state.control->facing!=64))throw std::invalid_argument("Invalid sampled home contact clock");
    if((phase>=241 && phase<=243) && state.area_defender_cursor!=1)throw std::invalid_argument("Invalid sampled home shot defender cursor");
    if((phase==242 || phase==243) && state.current.field.movement_region!=129)throw std::invalid_argument("Invalid sampled home shot movement capture");
    if(phase==243 && (!state.shot_flight || state.shot_flight->distance!=108 || state.shot_flight->destination!=233 || state.shot_flight->counter!=255 || state.shot_flight->loose_ball))throw std::invalid_argument("Invalid sampled home shot target");
    if((phase>=219 && phase<=226) && (!state.action || !state.recovery || !state.control || !state.experience || !state.score || !state.scheduling ||
       !state.kickoff_formation || state.saved_ball_flight_flag!=(state.current.clock.extra_time==13 ? 0 : 1) || state.current.field.side!=(phase>=225 ? 0 : 11) ||
       state.current.field.ball_owner<12 || state.current.field.ball_owner>21 || state.current.field.ball_cell!=5 || state.current.field.elapsed ||
       state.current.field.selected_defenders!=1 || state.current.field.roster[0].type!=1 || state.scheduling->selected_ids!=std::array<std::uint8_t,5>{0,0,0,0,0} ||
       state.experience->opponent_stage ||
       !state.current.clock.remaining || (state.current.clock.extra_time!=5 && state.current.clock.extra_time!=9 && state.current.clock.extra_time!=13) || state.current.clock.script_flags || state.current.clock.ball_mode ||
       state.score->left_goals!=(state.current.clock.extra_time==13 ? 2 : 1) || state.score->right_goals!=(state.current.clock.extra_time==13 ? (phase>=224 ? 2 : 1) : phase>=224 ? 1 : 0) || state.score->kickoff!=4 ||
       state.action->action!=0 || state.action->power!=22 || state.action->menu_route!=4 ||
       (phase==219 ? state.action->cursor!=0 : (state.action->cursor!=224 && state.action->cursor!=225 && state.action->cursor!=227)) ||
       state.recovery->attack_subtype!=128 || state.recovery->opposing_player!=(phase>=224 ? 1 : 0) || state.recovery->ball_variant!=1 ||
       state.recovery->x_jitter_control!=(state.current.clock.extra_time==13 ? 144 : 142) || state.control->last_carrier_cell!=128 ||
       state.control->motion_requested!=(phase==224 ? 3 : 0) || (phase>=224 && state.control->facing!=64)))
        throw std::invalid_argument("Invalid sampled goalkeeper prompt");
    if(!is_retained_defense_action_inactive(state) && !lifecycle_loose_shot_defenders && (bool(state.keeper_menu_action)!=((phase>=220 && phase<=226) || (phase>=269 && phase<=275) || (phase>=296 && phase<=302)) ||
       (state.keeper_menu_action && (*state.keeper_menu_action>1 || state.action->flash_counter!=13 ||
         (*state.keeper_menu_action==1)!=(state.action->cursor==227)))))
        throw std::invalid_argument("Invalid sampled goalkeeper menu choice");
    if((phase>=223 && phase<=226) && ((state.keeper_menu_action!=0 && !(state.current.clock.extra_time==9 && state.keeper_menu_action==1)) || state.current.field.roster[0].stamina!=(state.current.clock.extra_time==13 ? 10 : 0)))
        throw std::invalid_argument("Invalid sampled home goalkeeper comparison");
    if(phase==226 && (state.current.field.keepers[0].timer || state.current.field.keepers[0].penalty || state.current.field.keepers[0].stun))
        throw std::invalid_argument("Invalid sampled opponent goal restart");
    const bool keeper_selected=((phase==18 || phase==19 || phase==20 || phase==508 || phase==509) && state.current.field.side==0 && state.current.field.selected_defenders==1 && state.scheduling && state.scheduling->selected_ids[0]==11) || ((phase==473 || phase==1 || phase==484 || phase==7) && state.current.field.side==0 && state.current.field.selected_defenders==1 && state.scheduling && state.scheduling->selected_ids[0]==11 && state.recovery && state.recovery->opposing_player==11 && state.recovery->attack_subtype==0) || (phase>=467 && phase<=472) || (phase>=478 && phase<=483) || phase==496 || phase==497 || phase==498 || phase==388 || (phase==389 || phase==390 || phase==391) || score23_keeper || player19_return_keeper || (phase>=219 && phase<=226) || phase==53 || phase==56 || ((phase>=169 && phase<=187) || phase==190 || phase==191 || phase==192 || phase==193) || (phase==59 && !state.current.field.keepers[state.current.field.side==0?1:0].stun);
    if((phase==388 || (phase==389 || phase==390 || phase==391)) && (state.current.field.selected_defenders!=1 || state.scheduling->selected_ids[0]!=11 || state.current.field.keepers[1].stun || ((phase==389 || phase==390 || phase==391) && state.recovery->opposing_player!=11)))
        throw std::invalid_argument("Same-cell goalkeeper arrival requires the selected unstunned keeper");
    const bool keeper_possession=phase==57 || phase==510 || phase==511 || phase==512 || phase==513 || phase==514 || phase==515;
    const bool goal_restart=phase==60;
    const bool kickoff_placed=phase>=61 && phase<=64;
    const bool kickoff_shot=phase==4 || (phase==508 || phase==509 || phase==510 || phase==511 || phase==512 || phase==513 || phase==514 || phase==515 || phase==516 || phase==517) || (phase>=415 && phase<=466) || phase==473 || phase==477 || phase==484 || (phase>=493 && phase<=498) || phase==350 || phase==352 || phase==353 || phase==354 || phase==355 || phase==356 || phase==357 || phase==358 || phase==359 || phase==360 || phase==361 || phase==362 || phase==363 || phase==364 || (phase>=365 && phase<=391) || score25_shot || extended_opponent || score23_human_pass || score24_dribble || score25_human_pass || (phase==111 || phase==112) || (phase>=194 && phase<=255) || phase==15 || phase==1 || phase==2 || phase==6 || phase==7 || (phase==8 && state.current.field.selected_defenders) || phase==27 || phase==43 || (phase>=45 && phase<=53) || (phase>=56 && phase<=60) || phase==95 || (phase>=150 && phase<=159) || phase==188 || phase==189 || area_flight || area_action4 || area_action6 || area_state;
    if((kickoff_placed && !state.kickoff_formation) ||
       (!kickoff_placed && phase!=0 && phase!=5 && phase!=16 && phase!=17 && !(phase>=9 && phase<=13) && !(phase>=18 && phase<=20) && !ordinary_human_target && !kickoff_shot && !(phase>=499 && phase<=503) && state.kickoff_formation))
        throw std::invalid_argument("Kickoff formation phase needs captured keeper positions");
    if (bool(state.kickoff_receiver)!=(phase>=62 && phase<=64) ||
        (state.kickoff_receiver && (*state.kickoff_receiver<=state.current.field.side ||
         *state.kickoff_receiver>state.current.field.side+10)))
        throw std::invalid_argument("Kickoff receiver requires a field player on the selected side");
    if (phase==63) {
        const auto& field=state.current.field;
        const auto& owner=field.motion[field_motion_index(field.ball_owner)];
        if(field.ball_x!=(owner.x>>8) || field.ball_y!=(owner.y>>8) ||
           field.ball_cell!=field_cell_at(field.ball_x,field.ball_y))
            throw std::invalid_argument("Kickoff ball must be at the initial carrier");
    }
    if(kickoff_placed && (!state.score || (state.score->kickoff!=0 && state.score->kickoff!=4 && !is_captured_interval_kickoff_base(state)) || !state.scheduling ||
       (phase==64 ? state.current.field.ball_owner!=*state.kickoff_receiver :
                    state.current.field.ball_owner!=state.current.field.side+8) || state.current.field.elapsed>(state.score->kickoff==4 ? 1u : 0u) ||
       state.current.field.selected_defenders>1 || (state.current.field.selected_defenders && state.scheduling->selected_ids[0]!=state.current.field.side)))
        throw std::invalid_argument("Prepared kickoff formation requires the selected side and initial carrier");
    if(phase==64 && (!state.control || state.control->controlled_player!=1))
        throw std::invalid_argument("Kickoff control handoff needs the initialized controlled player");
    if(phase>=53 && phase<=56) {
        const auto& f=state.current.field;
        const auto keeper=f.side^11u;
        if(!state.recovery || state.recovery->opposing_player!=keeper ||
           (keeper_selected && (f.selected_defenders!=1 || !state.scheduling ||
             state.scheduling->selected_ids[0]!=keeper || f.keepers[f.side==0?1:0].stun)) ||
           (!keeper_selected && (!f.keepers[f.side==0?1:0].stun || !state.action || state.action->action)))
            throw std::invalid_argument("Keeper phase does not match opposing keeper setup/status");
    }
    if(phase==57 && ((state.current.field.side!=0 && state.current.field.side!=11) || state.current.field.ball_owner!=state.current.field.side ||
       !state.scheduling || (state.current.field.selected_defenders!=1 && !(state.current.field.selected_defenders==0 && state.action && state.action->action==1 && state.saved_ball_flight_flag)) ||
       state.scheduling->selected_ids[0]!=state.current.field.side || !state.recovery || state.recovery->opposing_player!=state.current.field.side || state.current.field.elapsed || state.current.field.keepers[state.current.field.side==0?0:1].stun))
        throw std::invalid_argument("Keeper possession requires its own captured keeper and selected prefix");
    if(phase==58 && ((state.current.field.side!=0 && state.current.field.side!=11) || state.current.field.selected_defenders || state.current.field.elapsed!=1 ||
       !state.recovery || state.recovery->opposing_player!=(state.current.field.side^11u)))
        throw std::invalid_argument("Punch recovery requires the prepared empty no-jitter handoff");
    if(phase==59 && (!state.score || !state.keeper_decision || state.keeper_decision->result_code>1 ||
       !state.recovery || state.recovery->opposing_player!=(state.current.field.side^11u) ||
       (state.keeper_decision->result_code==1 && (state.recovery->attack_subtype&63u)>=3) ||
       state.current.field.selected_defenders!=(state.current.field.keepers[state.current.field.side==0?1:0].stun?0:1) ||
       (state.current.field.selected_defenders && (!state.scheduling || state.scheduling->selected_ids[0]!=(state.current.field.side^11u))) ||
       (state.current.field.keepers[state.current.field.side==0?1:0].stun && (state.keeper_decision->defense_action || state.keeper_decision->defense_subtype || state.keeper_decision->effect))))
        throw std::invalid_argument("Goal celebration needs a scored keeper result and matching normal/stunned prefix");
    // $DAE9 runs the same opening placement for either prepared side. Campaign,
    // stage and the fixture's positive half clock do not change this boundary.
    const bool captured_initial_kickoff=goal_restart && state.score && !state.score->kickoff && !state.score->left_goals && !state.score->right_goals &&
       state.current.clock.remaining>0 && !state.current.clock.extra_time && !state.current.clock.ball_mode &&
       (state.current.field.side==0 || state.current.field.side==11) && state.current.field.ball_owner==state.current.field.side &&
       !state.current.field.selected_defenders && !state.current.field.elapsed && state.scheduling && state.recovery && state.experience &&
       std::all_of(state.current.field.motion.begin(),state.current.field.motion.end(),[](const auto& player){return player.status==0;}) &&
       std::all_of(state.current.field.keepers.begin(),state.current.field.keepers.end(),[](const auto& keeper){return keeper.penalty==0 && keeper.stun==0;});
    const bool captured_interval_kickoff=(phase>=60 && phase<=64) && is_captured_interval_kickoff_base(state) && state.action && state.action->action==1;
    if(goal_restart && !captured_initial_kickoff && !captured_interval_kickoff && (!state.score || state.score->kickoff!=4 || state.current.clock.ball_mode!=0 ||
       (state.current.field.side==11 ? (state.current.field.ball_owner<1 || state.current.field.ball_owner>10) : (state.current.field.side!=0 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21)) ||
       state.current.field.elapsed>(state.score->kickoff==4 ? 1u : 0u) || state.current.field.selected_defenders>1 || !state.scheduling || !state.recovery ||
       state.recovery->opposing_player!=state.current.field.side || state.current.field.keepers[state.current.field.side==0?0:1].timer || state.current.field.keepers[state.current.field.side==0?0:1].penalty ||
       state.current.field.keepers[state.current.field.side==0?0:1].stun || (state.current.field.selected_defenders && state.scheduling->selected_ids[0]!=state.current.field.side)))
        throw std::invalid_argument("Post-goal kickoff requires switched side, saved score and cleared keeper");
    const bool restart_options = phase >= 40 && phase <= 42;
    if (bool(state.restart_options) != restart_options)
        throw std::invalid_argument("Restart options require exactly one menu context");
    if (state.restart_options) {
        const auto cursor = state.restart_options->cursor;
        if ((state.phase == FieldSessionPhase::restart_options && cursor != 4 && cursor != 68) ||
            (state.phase == FieldSessionPhase::restart_tactics && cursor != 0) ||
            (state.phase == FieldSessionPhase::restart_options_done && cursor != 4) ||
            state.current.clock.ball_mode != 0)
            throw std::invalid_argument("Invalid restart menu boundary");
    }
    if((phase>=434 && phase<=437) && (!state.score || state.score->left_goals!=1 || state.score->right_goals || state.score->kickoff!=4 ||
       !state.action || state.action->action!=1 || !state.recovery || state.recovery->opposing_player || !state.control ||
       state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 ||
       state.current.field.ball_cell!=94 || state.current.field.elapsed!=((phase==436 || phase==437) ? 1 : 0) || state.current.field.selected_defenders ||
       !state.current.clock.remaining || state.area_defender_cursor!=1 || state.area_sequence_result!=255 || state.saved_ball_flight_flag!=1))
        throw std::invalid_argument("Invalid opponent20 recovered control");
    if((phase>=438 && phase<=441) && (!state.score || state.score->left_goals!=1 || state.score->right_goals || state.score->kickoff!=4 ||
       !state.action || state.action->action!=(phase==438 ? 1 : 2) || !state.recovery || state.recovery->opposing_player || !state.control ||
       state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 ||
       state.current.field.ball_cell!=82 || state.current.field.elapsed!=1 || state.current.field.selected_defenders || !state.current.clock.remaining ||
       state.area_defender_cursor!=1 || state.area_sequence_result!=255 || state.saved_ball_flight_flag!=1))
        throw std::invalid_argument("Invalid observed opponent20 cell decision");
    if((phase>=442 && phase<=445) && (!state.score || state.score->left_goals!=1 || state.score->right_goals || state.score->kickoff!=4 ||
       !state.action || state.action->action!=2 || !state.recovery || state.recovery->opposing_player || !state.control ||
       state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 ||
       state.current.field.ball_cell!=81 || state.current.field.elapsed!=1 || state.current.field.selected_defenders || !state.current.clock.remaining ||
       state.area_defender_cursor!=1 || state.area_sequence_result!=255 || state.saved_ball_flight_flag!=1))
        throw std::invalid_argument("Invalid observed opponent20 next cell decision");
    if((phase>=446 && phase<=449) && (!state.score || state.score->left_goals!=1 || state.score->right_goals || state.score->kickoff!=4 ||
       !state.action || state.action->action!=2 || !state.recovery || state.recovery->opposing_player || !state.control ||
       state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 ||
       state.current.field.ball_cell!=69 || state.current.field.elapsed!=1 || state.current.field.selected_defenders || !state.current.clock.remaining ||
       state.area_defender_cursor!=1 || state.area_sequence_result!=255 || state.saved_ball_flight_flag!=1))
        throw std::invalid_argument("Invalid observed opponent20 fourth cell decision");
    if((phase>=450 && phase<=455) && (!state.score || state.score->left_goals!=1 || state.score->right_goals || state.score->kickoff!=4 ||
       !state.action || state.action->action!=(phase==450 ? 2 : 1) || !state.recovery || state.recovery->opposing_player || !state.control ||
       state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 ||
       state.current.field.ball_cell!=68 || state.current.field.elapsed!=(phase>=454 ? 0 : 1) || state.current.field.selected_defenders || !state.current.clock.remaining ||
       state.area_defender_cursor!=1 || state.area_sequence_result!=255 || state.saved_ball_flight_flag!=1 ||
       (phase>=454 && state.recovery->ball_variant!=2) ||
       (phase>=451 && (!state.area_ai_target || state.area_ai_target->recipient!=21 || state.area_ai_target->cell!=94 || state.area_ai_target->cost!=(phase>=452 ? 20 : 0)))))
        throw std::invalid_argument("Invalid observed opponent20 pass choice");
    if(phase==453 && (state.current.clock.ball_mode || state.current.clock.script_flags || state.control->last_carrier_cell))
        throw std::invalid_argument("Invalid observed opponent20 pass handoff");
    if((phase>=455 && phase<=466) && (!state.shot_flight || state.shot_flight->distance!=3 || state.shot_flight->destination!=94 ||
       state.shot_flight->counter!=255 || state.shot_flight->loose_ball))
        throw std::invalid_argument("Invalid observed opponent20 pass target");
    if((phase>=456 && phase<=459) && (!state.score || state.score->left_goals!=1 || state.score->right_goals || state.score->kickoff!=4 ||
       !state.action || state.action->action!=1 || !state.recovery || state.recovery->ball_variant!=2 || !state.control || !state.scheduling ||
       !state.area_ai_target || state.area_ai_target->recipient!=21 || state.area_ai_target->cell!=94 || state.area_ai_target->cost!=20 ||
       state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 || state.current.field.elapsed || !state.current.clock.remaining ||
       (state.current.field.ball_cell!=68 && state.current.field.ball_cell!=69 && state.current.field.ball_cell!=81 && state.current.field.ball_cell!=82 && state.current.field.ball_cell!=94) ||
       ((phase>=458)!=(state.current.field.ball_cell==94)) ||
       state.current.field.selected_defenders!=((phase>=458 || (phase==456 && state.current.field.ball_cell==82)) ? 1 : 0) ||
       (state.current.field.selected_defenders && state.scheduling->selected_ids[0]!=2) || state.area_defender_cursor!=1 || state.area_sequence_result!=255 || state.saved_ball_flight_flag!=1))
        throw std::invalid_argument("Invalid observed opponent20 pass crossing");
    if((phase>=460 && phase<=463) && (!state.score || state.score->left_goals!=1 || state.score->right_goals || state.score->kickoff!=4 ||
       !state.action || state.action->action!=1 || !state.recovery || !state.control || !state.scheduling || !state.area_ai_target ||
       state.area_ai_target->recipient!=21 || state.area_ai_target->cell!=94 || state.area_ai_target->cost!=20 ||
       state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 ||
       state.current.field.ball_cell!=94 || state.current.field.elapsed || state.current.field.selected_defenders!=1 || state.scheduling->selected_ids[0]!=2 ||
       !state.current.clock.remaining || state.area_defender_cursor || state.area_sequence_result!=(phase>=462 ? 1 : 255) || state.saved_ball_flight_flag!=1 ||
       state.recovery->ball_variant!=((phase==460 || phase==463) ? 2 : 0) || state.recovery->opposing_player!=(phase==460 ? 0 : 2) ||
       (phase>=461 && (!state.area_contact || !state.area_pass_contact || state.area_contact->cursor || state.area_contact->defense_action!=2 ||
        state.area_contact->defender_power!=8 || state.area_contact->cost!=50 || state.area_pass_contact->saved_ball_variant!=2 || state.area_pass_contact->captured_cost!=50 ||
        (phase==461 && (state.area_contact->strength || state.area_contact->loss || state.area_contact->score || state.area_contact->result)) ||
        (phase>=462 && (state.area_contact->strength!=4 || state.area_contact->loss!=1 || state.area_contact->score!=96 || state.area_contact->result!=1))))))
        throw std::invalid_argument("Invalid observed opponent20 pass defender preparation");
    if((phase==464 || phase==465) && (!state.score || state.score->left_goals!=1 || state.score->right_goals || !state.action || state.action->action!=1 || state.action->power!=5 || !state.recovery || !state.control || !state.scheduling || !state.area_ai_target || !state.area_contact || !state.area_pass_contact || state.area_ai_target->recipient!=21 || state.area_ai_target->cell!=94 || state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 || state.current.field.ball_cell!=94 || !state.current.clock.remaining || state.current.field.elapsed!=(phase==464 ? 1 : 0) || state.current.field.selected_defenders!=(phase==464 ? 1 : 0) || state.area_defender_cursor!=(phase==464 ? 0 : 1) || state.area_sequence_result!=1 || state.recovery->ball_variant!=2 || state.recovery->opposing_player!=2 || state.area_contact->result!=1 || state.area_contact->loss!=1 || state.saved_ball_flight_flag!=1))
        throw std::invalid_argument("Invalid observed opponent20 defender completion");
    if(phase==466 && (!state.action || state.action->action!=1 || state.action->power!=5 || !state.recovery || !state.scheduling || !state.area_ai_target || state.current.field.side!=11 || state.current.field.ball_owner!=state.area_ai_target->recipient || state.current.field.ball_owner<12 || state.current.field.ball_owner>21 || state.current.field.ball_cell!=94 || !state.current.clock.remaining || state.current.field.elapsed || state.current.field.selected_defenders || state.area_defender_cursor!=1 || state.area_sequence_result!=1 || state.recovery->ball_variant!=2 || state.saved_ball_flight_flag!=1))
        throw std::invalid_argument("Invalid observed opponent20 pass reception");
    const bool sampled_pass_race = (phase==112 || (phase>=430 && phase<=433)) && bool(state.clearance_race);
    const bool race_pending = (phase>=34 && phase<=37) || area_action6_race || sampled_pass_race;
    const bool clearance = state.phase == FieldSessionPhase::capture_clearance_flight || (race_pending && !sampled_pass_race);
    const bool transitional_clearance = state.phase == FieldSessionPhase::capture_clearance_flight ||
        state.phase == FieldSessionPhase::clearance_race_timeout || state.phase == FieldSessionPhase::clearance_recovery_ready;
    const bool post_possession = goal_restart_area || (phase==516 || phase==517) || (phase>=433 && phase<=466) || player19_goal_possession || phase==301 || phase==302 || phase==309 || player5_dribble_possession || (phase==225 || phase==226) || area_flight || area_action4 || area_action6 || ((state.phase == FieldSessionPhase::keeper_interaction || state.phase == FieldSessionPhase::story_transition) && state.current.field.selected_defenders != 0) || state.phase == FieldSessionPhase::selected_recovered_owner ||
        state.phase == FieldSessionPhase::keeper_area_recovered_owner || clearance || keeper_possession || goal_restart || kickoff_placed;
    if (bool(state.clearance_flight) != clearance)
        throw std::invalid_argument("Clearance flight phase requires exactly one setup context");
    if (transitional_clearance && (state.current.field.side != 11 || !state.current.field.ball_owner || state.current.field.ball_owner >= 11))
        throw std::invalid_argument("Clearance requires the original side0 carrier and active side11");
    if (bool(state.clearance_race) != race_pending)
        throw std::invalid_argument("Race handoff requires exactly one race context");
    if (state.clearance_race) {
        const auto& r = *state.clearance_race;
        const bool reverse_action6 = area_action6_race && state.action && state.action->menu_route == 2 &&
            r.active_candidate >= 1 && r.active_candidate <= 10 && r.opposing_candidate >= 12 && r.opposing_candidate <= 21 &&
            (phase != 107 || state.current.field.side == 0);
        const bool forward_candidates =
            r.active_candidate >= 12 && r.active_candidate <= 21 && r.opposing_candidate >= 1 && r.opposing_candidate <= 10 &&
            (!area_action6_race || phase != 107 || state.current.field.side == 11);
        if ((phase>=430 && phase<=433) ? (r.remaining!=(phase==430 ? 1 : 0) || r.active_candidate!=3 || r.opposing_candidate!=20 || state.current.field.elapsed!=(phase>=432 ? 0 : 1) ||
             state.current.field.selected_defenders ||
             (phase==433 ? (state.current.field.side!=11 || state.current.field.ball_owner<12 || state.current.field.ball_owner>21) :
                           (state.current.field.side!=0 || state.current.field.ball_owner<1 || state.current.field.ball_owner>10)) ||
             state.current.field.ball_cell!=94 ||
             !state.score || state.score->left_goals!=1 || state.score->right_goals || state.score->kickoff!=4 ||
             !state.current.clock.remaining || !state.action || state.action->action!=1 || !state.recovery || state.recovery->opposing_player!=21 ||
             (phase<432 && (state.current.field.motion[field_motion_index(3)].target_cell!=94 || state.current.field.motion[field_motion_index(20)].target_cell!=94)) ||
             state.area_defender_cursor!=1 || state.area_sequence_result!=255 || state.saved_ball_flight_flag!=1) :
            sampled_pass_race ? (r.remaining!=2 || r.active_candidate!=5 || r.opposing_candidate!=19 ||
             state.current.field.elapsed!=1 || state.current.field.selected_defenders!=0 ||
             field_cell_at(static_cast<std::uint8_t>(state.current.field.motion[field_motion_index(r.active_candidate)].x>>8),
                           static_cast<std::uint8_t>(state.current.field.motion[field_motion_index(r.active_candidate)].y>>8))!=state.current.field.ball_cell ||
             (state.current.field.ball_owner==r.active_candidate &&
              ((state.current.field.motion[field_motion_index(r.active_candidate)].x>>8)!=state.current.field.ball_x ||
               (state.current.field.motion[field_motion_index(r.active_candidate)].y>>8)!=state.current.field.ball_y)) ||
             state.current.field.motion[field_motion_index(r.active_candidate)].target_cell!=state.current.field.ball_cell ||
             state.current.field.motion[field_motion_index(r.opposing_candidate)].target_cell!=state.current.field.ball_cell) :
            (!(forward_candidates || reverse_action6) ||
            (phase==113 ? state.current.field.elapsed>1 : state.current.field.elapsed != ((state.phase == FieldSessionPhase::clearance_recovered_owner || phase==109 || phase==110) ? 0 : 1)) ||
            (((phase>=35 && phase<=37) || phase==107 || phase==109 || phase==110) && r.remaining != 0) ||
            (state.phase == FieldSessionPhase::clearance_race_winner &&
             state.current.field.ball_owner != r.active_candidate && state.current.field.ball_owner != r.opposing_candidate)))
            throw std::invalid_argument("Unsupported clearance race handoff");
    }
    const bool staged = phase >= 23 && phase <= 46;
    const bool area_to_shot_presentation = (phase >= 43 && phase <= 46) && !state.shot_progress && state.action && state.action->action == 0 && state.recovery &&
        ((phase == 46 && state.shot_flight && state.recovery->attack_subtype >= 1 && state.recovery->attack_subtype <= 2) ||
         (state.current.field.side == 11 && state.current.field.ball_owner >= 20 && state.area_defender_cursor <= 5));
    if (staged != bool(state.shot_progress) && !area_to_shot_presentation && !(state.phase == FieldSessionPhase::period_end && state.shot_progress))
        throw std::invalid_argument("Staged shot phase requires exactly one progress context");
    const bool generic_opponent_shot=state.current.field.side==11 && state.current.field.ball_owner>=12 && state.current.field.ball_owner<=21 && state.action && state.action->action==0 &&
        (phase==20 || phase==27 || phase==43 || (phase>=45 && phase<=50) || (phase>=52 && phase<=56) || phase==58 || phase==59);
    if (state.shot_progress) {
        const auto& p = *state.shot_progress;
        const auto count = state.current.field.selected_defenders;
        if (!state.scheduling || !state.action || !state.recovery || !state.control || !state.experience ||
            (state.current.field.side != 0 && !post_possession && !generic_opponent_shot) || state.action->action != 0 || count > 5 ||
            p.cursor > count || p.result_code > 4 ||
            (p.defense_action != 0 && p.defense_action != 2) ||
            (p.defense_subtype != 0 && p.defense_subtype != 128))
            throw std::invalid_argument("Unsupported shot progress context");
        if ((state.phase == FieldSessionPhase::selected_ball_recovery && p.result_code != 2) ||
            (state.phase == FieldSessionPhase::selected_defense_animation &&
             (p.result_code != 3 || p.defense_action != 0)) ||
            (state.phase == FieldSessionPhase::selected_restart_entry && p.result_code != 4) ||
            ((state.phase == FieldSessionPhase::selected_recovered_owner ||
              state.phase == FieldSessionPhase::selected_boundary_restart) && p.result_code != 2) ||
            (clearance && (p.result_code != 3 || p.defense_action != 0)) ||
            (phase>=38 && phase<=42 && p.result_code!=4) ||
            (phase >= 28 && phase<=42 && p.cursor == 0))
            throw std::invalid_argument("Selected handoff phase does not match its terminal result");
        if (phase >= 43 && phase <= 46 &&
            (p.result_code >= 2 || p.cursor != count))
            throw std::invalid_argument("Attacking presentation requires a completed nonterminal prefix");
        if (phase >= 44 && ((state.control->last_carrier_cell && !(generic_opponent_shot && phase>=45 && state.control->last_carrier_cell==128)) ||
            state.action->menu_route || (p.cursor && state.recovery->opposing_player != p.defender_id)))
            throw std::invalid_argument("Attack clock state needs ordinary selected field context");
        if (p.cursor == 0) {
            if (p.result_code || p.defender_id || p.defense_action || p.defense_subtype)
                throw std::invalid_argument("Unused shot contact data must be zero");
        } else if (p.defender_id != state.scheduling->selected_ids[p.cursor - 1])
            throw std::invalid_argument("Shot cursor must retain the last selected defender");
        if (state.phase == FieldSessionPhase::shot_defender_next && (p.cursor >= count || p.result_code >= 2))
            throw std::invalid_argument("No next selected defender");
        if (state.phase == FieldSessionPhase::shot_contact_added_time && p.cursor == 0)
            throw std::invalid_argument("Contact clock pause requires a completed contact");
        if ((state.phase == FieldSessionPhase::shot_dispatch_clock ||
             state.phase == FieldSessionPhase::shot_dispatch_added_time ||
             state.phase == FieldSessionPhase::shot_dispatch_ready) &&
            p.result_code < 2 && p.cursor != count)
            throw std::invalid_argument("Nonterminal dispatch requires the completed prefix");
        if ((state.phase == FieldSessionPhase::shot_dispatch_clock ||
             state.phase == FieldSessionPhase::shot_dispatch_added_time) && p.result_code >= 2)
            throw std::invalid_argument("Terminal contact skips final dispatch clock");
    }
    if ((state.phase == FieldSessionPhase::added_time) != bool(state.pending))
        throw std::invalid_argument("Added-time session needs exactly one pending terminal contact");
    if (state.pending) validate_contact(state.current.field, *state.pending);
    if (state.experience) validate_experience_state(*state.experience);
    if (state.recovery && state.recovery->opposing_player > 21)
        throw std::invalid_argument("Unsupported recovery opposing player");
    if (static_cast<unsigned>(state.phase) >= 5 && !state.recovery)
        throw std::invalid_argument("Recovery continuation needs captured recovery context");
    const bool selected_phase = state.phase == FieldSessionPhase::field_contact_pending ||
        ((state.phase == FieldSessionPhase::keeper_interaction || state.phase == FieldSessionPhase::story_transition) && state.current.field.selected_defenders != 0) || static_cast<unsigned>(state.phase) >= 18;
    if ((state.phase == FieldSessionPhase::keeper_interaction || state.phase == FieldSessionPhase::story_transition) && state.current.field.selected_defenders && !state.scheduling)
        throw std::invalid_argument("Selected recovery continuation needs saved scheduling context");
    if (static_cast<unsigned>(state.phase) >= 5 && !selected_phase &&
        state.current.field.selected_defenders != 0)
        throw std::invalid_argument("Recovery continuation requires zero selected defenders");
    if (static_cast<unsigned>(state.phase) >= 6 && state.phase != FieldSessionPhase::selected_boundary_restart) {
        if(!goal_restart_area && !keeper_possession && !captured_initial_kickoff && !((state.phase==FieldSessionPhase::control_ready || state.phase==FieldSessionPhase::action_menu_pending || state.phase==FieldSessionPhase::human_action_menu || state.phase==FieldSessionPhase::attack_choice_pending || state.phase==FieldSessionPhase::ordinary_human_pass_target) && state.current.field.side==0 && !state.current.field.ball_owner)) field_motion_index(state.current.field.ball_owner);
        if (!transitional_clearance && !goal_restart && !player19_goal_possession && phase!=301 && phase!=302 && phase!=225 && phase!=226 && (state.current.field.ball_owner < 11 ? 0 : 11) != state.current.field.side)
            throw std::invalid_argument("Recovered owner must belong to the possession side");
        const auto& field = state.current.field;
        // A caught ball is placed at the keeper's own coordinates for the outlet.
        // The home keeper can stand outside the playable field-cell grid.
        const bool keeper_outlet_position=phase==57 && field.side==0 && !field.ball_owner &&
            state.action && state.action->action==1 && field.ball_x==field.keepers[0].penalty_duration &&
            field.ball_x<48 && field.ball_y>=80 && field.ball_y<176 && field.ball_cell==255;
        // Before kickoff placement, the original can still hold an uninitialized ball position.
        if (!captured_initial_kickoff && !captured_interval_kickoff && !(phase==90 && field.side==11 && state.action && state.action->action==5 && field.ball_x<48 && field.ball_y>=80 && field.ball_y<176) && !(goal_restart_area && field.ball_x<48) && !keeper_outlet_position && phase!=136 && phase!=499 && phase!=500 && phase!=501 && phase!=61 && phase!=62 && phase!=177 && phase!=178 && phase!=179 && (field.ball_x < 48 || field.ball_x >= 208 || field.ball_y < 80 || field.ball_y >= 176))
            throw std::invalid_argument("Recovered-owner continuation requires an interior ball");
    }
    if (static_cast<unsigned>(state.phase) >= 9 && (!state.control || !state.experience))
        throw std::invalid_argument("Control-ready state needs captured control/experience context (phase " + std::to_string(phase) + ", control " + std::to_string(bool(state.control)) + ", experience " + std::to_string(bool(state.experience)) + ")");
    if (static_cast<unsigned>(state.phase) >= 9 && !post_possession && !captured_initial_kickoff && !kickoff_placed && state.current.field.side == 11 &&
        (state.control->controlled_player < 1 || state.control->controlled_player > 10))
        throw std::invalid_argument("Opposing control-ready state needs a side0 field defender");
    if (static_cast<unsigned>(state.phase) >= 13 && !state.scheduling)
        throw std::invalid_argument("Control-cycle continuation needs captured scheduling context");
    if ((state.phase == FieldSessionPhase::field_round_pending || state.phase == FieldSessionPhase::control_added_time) &&
        state.current.field.elapsed != 1)
        throw std::invalid_argument("Control-cycle continuation requires elapsed1");
    if (state.scheduling) {
        const auto count = state.current.field.selected_defenders;
        if (count > 5) throw std::invalid_argument("Selected defender prefix exceeds five slots");
        for (unsigned i = 0; i < 5; ++i) {
            if (i < count && !keeper_selected && !keeper_possession && !goal_restart && !kickoff_placed && !(((phase>=66 && phase<=94) && (state.current.field.side==11 || goal_restart_area)) && i==0 && state.scheduling->selected_ids[i]==0)) field_motion_index(state.scheduling->selected_ids[i]);
            else if (i < count) { /* Keeper prefix checked above; not a field-motion slot. */ }
            else if (!state.lifecycle && state.scheduling->selected_ids[i] != 0)
                throw std::invalid_argument("Nonzero unused selected defender slot");
        }
    }
    if (selected_phase) {
        const auto& field = state.current.field;
        if ((state.phase == FieldSessionPhase::field_contact_pending && field.selected_defenders == 0) ||
            field.selected_defenders > (field.side == 0 || post_possession ? 5 : 4))
            throw std::invalid_argument("Field-contact continuation needs a selected opposing prefix");
        for (unsigned i = 0; i < field.selected_defenders; ++i)
            if (area_flight && (ordinary_pass_flight && state.current.field.side==0 ? (state.scheduling->selected_ids[i]<12 || state.scheduling->selected_ids[i]>21) : (state.scheduling->selected_ids[i]<1 || state.scheduling->selected_ids[i]>10)))
                throw std::invalid_argument("Area flight selected players must oppose possession");
            else if (!post_possession &&
                (state.scheduling->selected_ids[i] < 11 ? 0 : 11) == field.side)
                throw std::invalid_argument("Selected contact player must oppose possession");
    }
    if (state.action && state.action->action > 9 &&
        (static_cast<unsigned>(state.phase) >= 19 ||
         (state.phase == FieldSessionPhase::human_action_menu && (state.action->cursor & 128u))))
        throw std::invalid_argument("Unsupported captured action ID");
    if (static_cast<unsigned>(state.phase) >= 18 && (!state.action || (state.current.field.side != 0 && !(phase>=345 && phase<=354) && phase!=499 && phase!=500 && phase!=501 && phase!=502 && phase!=503 && !generic_opponent_shot && !(phase>=415 && phase<=420) && !post_possession && !area_state && !extended_opponent && !(phase>=194 && phase<=243)) || state.action->menu_route >= 6))
        throw std::invalid_argument("Human attacking menu requires captured action context and side0");
    if(bool(state.human_pass_cursor)!=(ordinary_human_target || score23_human_pass || score25_human_pass || (phase==111 || phase==112) || (phase>=244 && phase<=255)) || (!state.human_pass_cursor && state.human_pass_steps) || (state.human_pass_cursor && phase>=244 && phase<=248 &&
       ((state.human_pass_steps==0 && *state.human_pass_cursor!=87) ||
        (state.human_pass_steps==1 && *state.human_pass_cursor!=99 && *state.human_pass_cursor!=75 && *state.human_pass_cursor!=88 && *state.human_pass_cursor!=86) ||
        (state.human_pass_steps==2 && *state.human_pass_cursor!=87 && *state.human_pass_cursor!=111 && *state.human_pass_cursor!=100 && *state.human_pass_cursor!=98 && *state.human_pass_cursor!=63 && *state.human_pass_cursor!=76 && *state.human_pass_cursor!=74 && *state.human_pass_cursor!=89 && *state.human_pass_cursor!=85) || state.human_pass_steps>2 || (phase>=245 && state.human_pass_steps!=0) ||
        !state.score || state.score->left_goals!=2 || state.score->right_goals!=2 || state.score->kickoff!=4 ||
        !state.current.clock.remaining || state.current.clock.extra_time!=13 || state.current.clock.ball_mode!=(phase>=247 ? 0 : 129) || state.saved_ball_flight_flag!=0 ||
        state.current.field.side!=0 || state.current.field.ball_owner<1 || state.current.field.ball_owner>10 || state.current.field.ball_cell!=87 ||
        state.current.field.roster[state.current.field.ball_owner].type!=23 || state.current.field.roster[state.current.field.ball_owner].stamina!=(phase>=247 ? 11 : 31) || state.current.field.selected_defenders ||
        state.action->action!=1 || state.action->cursor!=225 || state.action->menu_route!=0 || state.recovery->attack_subtype!=(phase>=247 ? 128 : 0) || (phase>=247 && state.action->power!=21) || (phase>=247 && state.recovery->ball_variant!=(phase==248 ? 1 : 0)))))
        throw std::invalid_argument("Invalid sampled human pass target cursor");
    if(((phase==111 || phase==112) || (phase>=249 && phase<=255)) && (!state.score || !state.recovery || !state.scheduling || !state.action ||
       !state.human_pass_cursor || *state.human_pass_cursor!=87 || state.human_pass_steps || state.score->left_goals!=2 || state.score->right_goals!=2 || state.score->kickoff!=4 ||
       !state.current.clock.remaining || state.current.clock.extra_time!=13 || state.current.clock.ball_mode!=(((phase==111 || phase==112) || phase>=251) ? 0 : 129) || state.saved_ball_flight_flag!=1 ||
       state.current.field.side!=0 || state.current.field.ball_owner<1 || state.current.field.ball_owner>10 || state.current.field.ball_cell!=87 ||
       state.current.field.elapsed!=(sampled_pass_race ? 1 : (phase==111 || phase==112) ? 0 : phase==255 ? 3 : phase==254 ? 2 : 1) || ((phase==111 || phase==112) && state.current.field.movement_region!=129) ||
       state.current.field.roster[3].type!=23 || state.current.field.roster[3].stamina || state.current.field.selected_defenders!=(sampled_pass_race ? 0 : 1) || state.scheduling->selected_ids!=(sampled_pass_race ? std::array<std::uint8_t,5>{} : std::array<std::uint8_t,5>{17,0,0,0,0}) ||
       state.action->action!=1 || state.action->cursor!=225 || state.action->menu_route!=0 || state.action->power!=(((phase==111 || phase==112) || phase>=251) ? 0 : 21) ||
       state.recovery->attack_subtype || state.recovery->opposing_player!=(((phase==111 || phase==112) || phase>=251) ? 17 : 1) ||
       (((phase==111 || phase==112) || phase>=252) && (state.recovery->ball_variant!=1 || state.control->facing!=64 || state.current.field.roster[17].stamina!=100)) ||
       (((phase==111 || phase==112) || phase>=252) && state.current.field.motion[field_motion_index(17)].status!=(((phase==111 || phase==112) || phase>=254) ? 6 : 0)) || state.area_defender_cursor!=(((phase==111 || phase==112) || phase==255) ? 1 : 0)))
        throw std::invalid_argument("Invalid sampled player3 pass target");
    if(((phase==111 || phase==112) || (phase>=252 && phase<=255)) && (state.area_contact->cursor || state.area_contact->defense_action!=1 || state.area_contact->defense_subtype || state.area_contact->effect ||
       state.area_contact->defender_power!=18 || state.area_contact->cost!=60 || state.area_contact->strength || state.area_contact->loss || state.area_contact->weakened ||
       state.area_contact->score!=(((phase==111 || phase==112) || phase>=253) ? 255 : 0) || state.area_contact->result || state.area_sequence_result!=(((phase==111 || phase==112) || phase>=253) ? 0 : 255)))
        throw std::invalid_argument("Invalid sampled player3 defender comparison");
    if (static_cast<unsigned>(state.phase) >= 20 && phase!=513 && phase!=514 && phase!=515 && phase!=516 && phase!=517 && !(phase>=499 && phase<=503) && !(phase>=427 && phase<=466) && !(phase>=415 && phase<=420) && phase!=350 && phase!=352 && phase!=353 && phase!=354 && phase!=355 && phase!=356 && phase!=357 && phase!=358 && phase!=359 && phase!=360 && phase!=361 && phase!=362 && phase!=363 && phase!=364 && !(phase>=365 && phase<=391) && !postgoal_opponent_action && !ordinary_human_target && !score23_human_pass && !score24_dribble && !score25_human_pass && !player14_pass && !state.human_defense_choices && !(phase>=194 && phase<=255) && phase!=111 && phase!=112 && !area_flight && !area_action4 && !area_action6 && !(phase>=65 && phase<=95) && !captured_interval_kickoff && !(phase==57 && state.current.field.side==0 && !state.current.field.ball_owner && state.action->action==1 && (state.recovery->ball_variant==1 || state.recovery->ball_variant==2)) && state.action->action != 0)
        throw std::invalid_argument("Only ordinary shots are supported at attack-prepared phase");
}

PhaseSessionResult resolve_session_terminal(const PhaseSessionState& input,
    PendingTerminalContact contact, const PlayerProfileMappings& primary,
    const FieldPhaseContent& movement, const ContactPreludeContent& prelude) {
    validate_phase_session(input);
    if (input.phase != FieldSessionPhase::field && input.phase != FieldSessionPhase::player_control &&
        input.phase != FieldSessionPhase::ball_recovery && input.phase != FieldSessionPhase::attack_prepared)
        throw std::invalid_argument("Session is waiting at a continuation boundary");
    validate_contact(input.current.field, contact);
    auto state = input;
    if (state.recovery) state.recovery->opposing_player = contact.defender_id;
    if (contact.result_code == 2) {
        const auto& defender = state.current.field.motion[field_motion_index(contact.defender_id)];
        state.current.field.ball_x = static_cast<std::uint8_t>(defender.x >> 8);
        state.current.field.ball_y = static_cast<std::uint8_t>(defender.y >> 8);
    }
    auto applied = apply_contact_prelude({state.current, contact.defender_id, contact.defense_action, false}, prelude);
    state.current = applied.state;
    if (applied.clock.continuation == ClockContinuation::period_end) {
        state.phase = FieldSessionPhase::period_end;
        state.pending.reset();
        return {std::move(state), std::move(applied), std::nullopt};
    }
    if (applied.clock.continuation == ClockContinuation::added_time_presentation) {
        state.phase = FieldSessionPhase::added_time;
        state.pending = contact;
        return {std::move(state), std::move(applied), std::nullopt};
    }
    auto result = finish(std::move(state), contact, primary, movement);
    result.prelude = std::move(applied);
    return result;
}

PhaseSessionResult resume_session_terminal(const PhaseSessionState& post_presentation,
    const PlayerProfileMappings& primary, const FieldPhaseContent& movement) {
    validate_phase_session(post_presentation);
    if (post_presentation.phase != FieldSessionPhase::added_time || !post_presentation.pending)
        throw std::invalid_argument("No added-time terminal contact to resume");
    return finish(post_presentation, *post_presentation.pending, primary, movement);
}

PhaseSessionResult resolve_session_rewarded_terminal(const PhaseSessionState& input,
    PendingTerminalContact contact, const PlayerProfileMappings& primary,
    const FieldPhaseContent& movement, const ContactPreludeContent& prelude,
    const ExperienceContent& experience) {
    validate_phase_session(input);
    validate_contact(input.current.field, contact);
    if (!input.experience) throw std::invalid_argument("Rewarded contact needs captured experience context");
    auto state = input;
    std::vector<ExperienceRewardResult> rewards;
    const auto count = contact.result_code == 2 ? 2u : 1u;
    for (unsigned i = 0; i < count; ++i) {
        auto reward = award_player_experience(*state.experience,
            state.current.field.roster[contact.defender_id].type, 2, experience);
        state.experience = reward.state;
        rewards.push_back(std::move(reward));
    }
    auto result = resolve_session_terminal(state, contact, primary, movement, prelude);
    result.rewards = std::move(rewards);
    return result;
}
}
