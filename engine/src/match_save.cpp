#include "captain/match_save.hpp"
#include "captain/home_area_shot_session.hpp"
#include "captain/opponent_area_shot_session.hpp"
#include "captain/classic_keeper_event_tail.hpp"
#include "captain/classic_keeper_event_recovery.hpp"
#include "captain/classic_area_dribble_session.hpp"
#include "captain/classic_control_history.hpp"
#include "captain/classic_direct_keeper_session.hpp"
#include "captain/classic_direct_keeper_result.hpp"
#include "captain/classic_keeper_control_session.hpp"
#include "captain/special_flight_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/field_encounter_session.hpp"
#include "captain/keeper_outcome_session.hpp"
#include "captain/keeper_session.hpp"
#include <algorithm>
#include <sstream>
#include <stdexcept>
#include <string>
#include <limits>

namespace captain {
namespace {
constexpr char magic[]="CMJMATCH";
constexpr std::uint8_t current_version=20;
constexpr std::uint8_t native_keeper_version=21;
constexpr std::uint32_t max_payload=1024*1024;
void put(std::string& out,std::uint64_t n,unsigned bytes) {
 for(unsigned i=0;i<bytes;++i)out.push_back(static_cast<char>((n>>(8*i))&255));
}
struct Reader {
 const std::string& data;std::size_t pos=0;
 std::uint64_t get(unsigned count) {
  if(count>data.size()-pos)throw std::invalid_argument("Truncated match save");
  std::uint64_t result=0;for(unsigned i=0;i<count;++i)result|=std::uint64_t(static_cast<unsigned char>(data[pos++]))<<(8*i);
  return result;
 }
 bool flag() {auto n=get(1);if(n>1)throw std::invalid_argument("Invalid match save flag");return n!=0;}
};
std::uint32_t checksum(const std::string& data) {
 std::uint32_t crc=0xffffffffu;
 for(unsigned char c:data){crc^=c;for(unsigned i=0;i<8;++i)crc=(crc>>1)^(0xedb88320u&static_cast<std::uint32_t>(-static_cast<std::int32_t>(crc&1)));}
 return ~crc;
}
void validate_identity(const MatchContentIdentity& identity) {
 if(std::all_of(identity.begin(),identity.end(),[](std::uint8_t n){return n==0;}))
  throw std::invalid_argument("Match save requires a content identity");
}
bool retained_catch_after_outlet(const MatchRuntimeState& state) {
 const auto& session=state.session;
 const auto& field=session.current.field;
 if(state.retained_defense_action!=0 || !state.home_keeper_y_tracked || !state.ball_fraction ||
    state.pass_stage!=MatchPassStage::none || state.keeper_outlet_recipient || !session.saved_ball_flight_flag ||
    field.side!=0 || field.ball_owner<1 || field.ball_owner>10 || field.ball_x>=80 ||
    !in_field_goal_area(field.ball_x,field.ball_y) || field.ball_cell!=field_cell_at(field.ball_x,field.ball_y) ||
    !session.control || !session.experience || !session.scheduling ||
    !session.recovery || session.recovery->opposing_player || !session.recovery->ball_variant ||
    session.recovery->ball_variant>2 || !session.action || session.action->action!=1 || session.current.clock.ball_mode)
  return false;
 const auto& receiver=field.motion[field_motion_index(field.ball_owner)];
 if((receiver.x>>8)!=field.ball_x || (receiver.y>>8)!=field.ball_y)return false;
 // The catch choice survives receipt and area setup. Opening the new menu clears
 // its cursor, and its first poll discards the previous choice when a defender is present.
 const auto& action=*session.action;
 // The selected direction starts at 128 and flashes between 160 and 224.
 const bool catch_cursor=action.cursor==128 || action.cursor==160 || action.cursor==224;
 if(session.phase==FieldSessionPhase::keeper_interaction)
  return action.menu_route==4 && catch_cursor && !field.selected_defenders && !session.keeper_area;
 if(action.menu_route!=2 || !session.keeper_area)return false;
 return (session.phase==FieldSessionPhase::keeper_area_prepared && catch_cursor) ||
        (session.phase==FieldSessionPhase::human_action_menu && action.cursor==0 && field.selected_defenders);
}
void validate_runtime(const MatchRuntimeState& s) {
 validate_phase_session(s.session);
 if(s.pass_target && s.session.special_move_context && s.session.special_move_context->retained_area_counter61a)
  throw std::invalid_argument("Saved pass target and retained area history both own physical61A");
 if(s.native_away_keeper_y && !s.session.lifecycle)
  throw std::invalid_argument("Native goalkeeper position requires its lifecycle owner");
 if(s.session.lifecycle && s.session.keeper_menu_action && is_retained_defense_action_inactive(s.session) &&
    s.retained_defense_action!=s.session.keeper_menu_action)
  throw std::invalid_argument("Saved inactive043D disagrees with its retained physical value");
 if(s.session.original_penalty) {
  if(s.pass_stage!=MatchPassStage::none || s.pass_target || s.pass_trajectory || s.pass_cell ||
     s.defense_menu || s.target_chooser || !s.flight_defenders.empty() || !s.processed_flight_defenders.empty() ||
     s.keeper_outlet_recipient || s.action5_projection)
   throw std::invalid_argument("Original penalty session has stale external field adapters");
  if(s.session.keeper_menu_action && s.retained_defense_action!=s.session.keeper_menu_action)
   throw std::invalid_argument("Original penalty choice disagrees with the retained physical action");
  if(s.session.original_penalty->stage>=ClassicOriginalPenaltyStage::opening_sample &&
     (s.home_keeper_y || s.home_keeper_y_tracked))
   throw std::invalid_argument("Original penalty setup overwrote prior goalkeeper position knowledge");
 }
 if(is_classic_keeper_event_tail(s.session) || is_classic_keeper_event_recovery(s.session) ||
    is_classic_area_dribble_control(s.session) || is_classic_keeper_control(s.session) ||
    is_saved_classic_direct_keeper(s.session) || is_classic_direct_keeper_result(s.session)) {
  if(s.pass_stage!=MatchPassStage::none || s.pass_target || s.pass_trajectory || s.pass_cell ||
     s.defense_menu || (s.target_chooser && s.session.phase!=FieldSessionPhase::ordinary_human_pass_target) ||
     !s.flight_defenders.empty() || !s.processed_flight_defenders.empty() ||
     s.keeper_outlet_recipient)
   throw std::invalid_argument("Keeper event contact has stale external field adapters");
  // Retired menu views need not own043D. E0DF/E233 preserve a separately
  // known physical byte; a represented menu view must still agree with it.
  if(s.session.keeper_menu_action && s.retained_defense_action!=s.session.keeper_menu_action)
   throw std::invalid_argument("Keeper event contact lost its physical defensive action");
 }
 if(is_saved_classic_control(s.session)) {
  if(s.pass_stage!=MatchPassStage::none || s.pass_target || s.pass_trajectory || s.pass_cell ||
     s.target_chooser || !s.flight_defenders.empty() || !s.processed_flight_defenders.empty() || s.keeper_outlet_recipient ||
     (s.defense_menu && s.session.phase!=FieldSessionPhase::field_contact_pending))
   throw std::invalid_argument("Classic control history has stale external field adapters");
 }
 if(s.session.boundary_restart) {
  if(s.session.keeper_decision && !is_retained_defense_action_inactive(s.session) &&
     s.retained_defense_action!=s.session.keeper_decision->defense_action)
   throw std::invalid_argument("Restart keeper decision disagrees with its actual current defensive action");
  if(s.session.keeper_menu_action && s.retained_defense_action!=s.session.keeper_menu_action)
   throw std::invalid_argument("Goal-foul choice disagrees with its actual current defensive action");
  const bool keeper_poll=s.session.phase==FieldSessionPhase::keeper_presentation_pending && s.session.action &&
   s.session.action->menu_route==4 && (s.session.action->cursor&128u);
  const bool wall_action=s.session.boundary_restart->caller==BoundaryRestartCaller::field_foul &&
   s.session.boundary_restart->foul_formation && s.session.action && !s.session.action->action &&
   s.session.area_contact && !s.session.area_contact->defense_action && s.session.area_contact->result<=3;
  if(!s.session.keeper_decision && !s.session.keeper_menu_action && !keeper_poll &&
     (wall_action || s.session.boundary_restart->caller==BoundaryRestartCaller::goal_kick ||
      s.session.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet ||
      s.session.boundary_restart->caller==BoundaryRestartCaller::corner) && s.session.area_contact &&
     s.retained_defense_action!=std::optional<std::uint8_t>{s.session.area_contact->defense_action})
   throw std::invalid_argument("Restart contact disagrees with its actual current defensive action");
  if(s.ball_fraction && s.session.ball_trajectory &&
     (s.ball_fraction->x!=(s.session.ball_trajectory->x&255u) || s.ball_fraction->y!=(s.session.ball_trajectory->y&255u)))
   throw std::invalid_argument("Restart fractions disagree with their current physical trajectory bytes");
 }
 const bool one_two_picker=s.session.phase==FieldSessionPhase::field_one_two_partner;
 if(one_two_picker && (!s.target_chooser || s.pass_stage!=MatchPassStage::none || s.defense_menu ||
    s.pass_target || s.pass_trajectory || s.pass_cell || !s.flight_defenders.empty() ||
    !s.processed_flight_defenders.empty() || s.keeper_outlet_recipient || (!s.session.lifecycle && s.action5_projection)))
  throw std::invalid_argument("Field one-two picker has missing cursor or stale external adapters");
 if(one_two_picker) {
  const auto ids=field_one_two_partners(s.session.current.field);
  if(s.target_chooser->index!=s.session.area_special_cursor ||
     (ids.empty()?s.target_chooser->index!=0:
      (s.target_chooser->index>=ids.size() || !s.session.area_ai_target || ids[s.target_chooser->index]!=s.session.area_ai_target->recipient)))
   throw std::invalid_argument("Field one-two picker global cursor disagrees with its actual ordered partner");
 }
 const bool pending_pass=s.session.phase==FieldSessionPhase::pass_contact_added_time;
 const bool pending_runner=pending_pass && s.session.area_ai_target && s.session.action &&
  s.session.action->action==3 && s.defense_menu && s.defense_menu->one_two_runner;
 const bool field_encounter=is_field_encounter_session_phase(s.session.phase) ||
  (s.session.phase==FieldSessionPhase::field_contact_pending && s.session.human_defense_choices);
 if(field_encounter && (s.pass_stage!=MatchPassStage::none || s.pass_target || s.pass_trajectory || s.pass_cell ||
    s.target_chooser || !s.flight_defenders.empty() || !s.processed_flight_defenders.empty() ||
    s.keeper_outlet_recipient || (!s.session.lifecycle && s.action5_projection)))
  throw std::invalid_argument("General field encounter has stale external action adapters");
 const bool original_pass=s.mode==MatchTimingMode::original_backed && s.session.action &&
  (s.session.action->action==1 || s.session.action->action==3) &&
  ((s.pass_stage>=MatchPassStage::flight_ready && s.pass_trajectory && s.pass_trajectory->flags==1) ||
   (s.defense_menu && s.defense_menu->stage>=MatchDefenseStage::ai_flight_ready && s.defense_menu->ai_trajectory &&
    s.defense_menu->ai_trajectory->flags==1));
 if(pending_pass) {
  const bool numeric=bool(s.session.area_ai_target);
  const bool home=bool(s.session.ordinary_pass_recipient);
  if(numeric ? (s.pass_stage!=MatchPassStage::none || (s.defense_menu && !pending_runner) || !s.flight_defenders.empty() || !s.processed_flight_defenders.empty()) :
     home ? (s.pass_stage!=MatchPassStage::flight_arrived || s.defense_menu) :
            (!s.defense_menu || s.defense_menu->stage!=MatchDefenseStage::ai_flight_arrived || s.pass_stage!=MatchPassStage::none))
   throw std::invalid_argument("Pending pass runtime adapters disagree with session representation");
  if(!numeric) {
   const auto& ids=s.session.scheduling->selected_ids;
   if(s.processed_flight_defenders.size()!=s.session.area_defender_cursor || s.flight_defenders.empty() ||
      s.processed_flight_defenders.size()+s.flight_defenders.size()!=s.session.current.field.selected_defenders)
    throw std::invalid_argument("Pending pass runtime prefix disagrees with its active cursor");
   unsigned i=0;
   for(auto id:s.processed_flight_defenders)if(ids[i++]!=id)throw std::invalid_argument("Pending processed pass prefix differs");
   for(auto id:s.flight_defenders)if(ids[i++]!=id)throw std::invalid_argument("Pending remaining pass prefix differs");
  }
 }
 if(s.mode==MatchTimingMode::provisional_demo && s.random_values_known)throw std::invalid_argument("Provisional random values cannot have original provenance");
 if(s.home_keeper_y_tracked && !supports_tracked_home_keeper_y(s))throw std::invalid_argument("Tracked home keeper position lacks supported provenance");
 // Lifecycle sessions retain the independently known physical direction and
 // velocity LOW bytes. Their consuming kernel checks the current owner; these
 // observations are not tied to a route, coordinate, clock or timing policy.
 if(s.action5_projection && !s.session.lifecycle){
  const auto phase=s.session.phase;
  const auto& f=s.session.current.field;
  const bool observed_home_area=f.side==0 && f.ball_owner==3 && f.ball_x==76 && f.ball_y==132 && (s.session.current.clock.remaining==119 || s.session.current.clock.remaining==117) && (phase==FieldSessionPhase::keeper_interaction || phase==FieldSessionPhase::keeper_area_prepared || phase==FieldSessionPhase::human_action_menu || phase==FieldSessionPhase::attack_choice_pending || phase==FieldSessionPhase::ordinary_human_pass_target || phase==FieldSessionPhase::ordinary_human_pass_confirmed || phase==FieldSessionPhase::ordinary_pass_defense_selection || phase==FieldSessionPhase::ordinary_pass_defenses_recorded || phase==FieldSessionPhase::ordinary_pass_prepared || phase==FieldSessionPhase::ordinary_pass_defender_compared || phase==FieldSessionPhase::keeper_area_terminal_result || phase==FieldSessionPhase::keeper_area_recovery_ready) && s.session.saved_ball_flight_flag==1 && s.session.action && s.session.action->action==1 && s.action5_projection->direction==241 && s.action5_projection->x_fraction==236 && s.action5_projection->y_fraction==176;
  const bool observed_recovered12_area=(phase==FieldSessionPhase::keeper_area_recovered_owner || phase==FieldSessionPhase::player_control || phase==FieldSessionPhase::control_ready || phase==FieldSessionPhase::control_clock_pending || phase==FieldSessionPhase::field_round_pending || phase==FieldSessionPhase::ai_cell_decision || phase==FieldSessionPhase::field) && f.side==11 && f.ball_owner==12 && (f.ball_x==84 || f.ball_x==80 || f.ball_x==77) && f.ball_y==132 && s.session.current.clock.remaining>=114 && s.session.current.clock.remaining<=117 && s.session.action && (s.session.action->action==1 || (phase==FieldSessionPhase::field && s.session.action->action==3)) && s.action5_projection->direction==1 && s.action5_projection->x_fraction==236 && s.action5_projection->y_fraction==176;
  const bool observed_clock115_one_two=s.mode==MatchTimingMode::provisional_demo && f.side==11 && f.ball_y==132 && s.session.action && s.session.action->action==3 && s.action5_projection->direction==128 && s.action5_projection->x_fraction==0 && s.action5_projection->y_fraction==0 && ((phase==FieldSessionPhase::field && s.defense_menu && s.defense_menu->one_two_runner==12 && ((f.ball_owner==12 && ((f.ball_x==77 && s.session.current.clock.remaining==114) || (f.ball_x==60 && s.session.current.clock.remaining==113))) || (f.ball_owner==13 && f.ball_x==60 && s.session.current.clock.remaining==113))) || ((phase==FieldSessionPhase::keeper_interaction || phase==FieldSessionPhase::keeper_area_prepared || phase==FieldSessionPhase::keeper_area_defense_initial || phase==FieldSessionPhase::keeper_area_defense_ready || phase==FieldSessionPhase::keeper_area_defense_poll || phase==FieldSessionPhase::keeper_area_defense_preparation || phase==FieldSessionPhase::keeper_area_defense_complete) && f.ball_owner==12 && f.ball_x==53 && s.session.current.clock.remaining==113));
  const bool observed_clock113_ai=(phase==FieldSessionPhase::keeper_area_ai_chosen || phase==FieldSessionPhase::keeper_area_attack_prepared || phase==FieldSessionPhase::route1_shot_presentation_pending || phase==FieldSessionPhase::route1_defender_presentation_pending || phase==FieldSessionPhase::route1_defender_wait_pending || phase==FieldSessionPhase::keeper_area_defense_entry) && f.side==11 && f.ball_owner==12 && f.ball_x==53 && f.ball_y==132 && s.session.current.clock.remaining==113 && s.session.action && s.session.action->action==0 && s.action5_projection->direction==128 && !s.action5_projection->x_fraction && !s.action5_projection->y_fraction;
  const bool ordinary_area_pass=f.side==11 && f.ball_owner>=12 && f.ball_owner<=21 &&
   f.ball_x<80 && f.ball_y>=96 && f.ball_y<160 && s.session.saved_ball_flight_flag==1 && s.session.action &&
   ((phase==FieldSessionPhase::keeper_interaction && s.session.action->action==1 && s.session.action->menu_route==0) ||
    (s.session.action->menu_route==1 && ((s.session.action->action==1 && (phase==FieldSessionPhase::keeper_area_prepared ||
      phase==FieldSessionPhase::keeper_area_choices_done)) || (s.session.action->action==5 && !f.selected_defenders &&
      (phase==FieldSessionPhase::keeper_area_ai_chosen || phase==FieldSessionPhase::keeper_area_attack_prepared ||
       phase==FieldSessionPhase::keeper_area_prefix_clock_done)))));
  const bool prefix_done=phase==FieldSessionPhase::keeper_area_prefix_clock_done;
  const auto clock=s.session.current.clock.remaining;
  const bool recorded_opponent=f.side==11 &&
   ((f.ball_owner==15 && (f.ball_x==52 || (prefix_done && f.ball_x==35)) && f.ball_y==131) ||
    (f.ball_owner==21 && f.ball_x==68 && ((f.ball_y==156 && (clock==48 || clock==47)) || (f.ball_y==148 && clock==129))) ||
    (f.ball_owner==12 && ((f.ball_x==54 && f.ball_y==149 && (clock==44 || clock==43)) ||
     (prefix_done && f.ball_x==42 && f.ball_y==161 && clock==43))));
  const bool recorded_restart=prefix_done && f.side==0 && f.ball_owner==0 &&
   (((f.ball_x==52 || f.ball_x==4) && f.ball_y==124) ||
    (f.ball_x==4 && clock==43 && (f.ball_y==112 || f.ball_y==140)) || (f.ball_x==68 && f.ball_y==92));
  const bool recorded_phase=phase==FieldSessionPhase::keeper_interaction || phase==FieldSessionPhase::keeper_area_prepared ||
   (phase>=FieldSessionPhase::keeper_area_defense_initial && phase<=FieldSessionPhase::keeper_area_defense_complete) ||
   phase==FieldSessionPhase::keeper_area_ai_chosen || phase==FieldSessionPhase::keeper_area_attack_prepared || prefix_done;
  if(s.mode!=MatchTimingMode::provisional_demo || !(observed_recovered12_area || observed_clock115_one_two || observed_clock113_ai || observed_home_area || ordinary_area_pass || (recorded_phase && (recorded_opponent || recorded_restart))))
   throw std::invalid_argument("Invalid action5 projection provenance");
 }

 if((s.session.phase==FieldSessionPhase::direct_keeper_outlet_chosen || s.session.phase==FieldSessionPhase::direct_keeper_outlet_placed || s.session.phase==FieldSessionPhase::direct_keeper_outlet_pass || s.session.phase==FieldSessionPhase::direct_keeper_outlet_target || s.session.phase==FieldSessionPhase::direct_keeper_outlet_flight || s.session.phase==FieldSessionPhase::direct_keeper_outlet_received || s.session.phase==FieldSessionPhase::direct_keeper_outlet_control_entry) && s.keeper_outlet_recipient!=21)throw std::invalid_argument("Direct goalkeeper outlet needs its saved recipient");
 if(s.keeper_outlet_recipient && (s.mode!=MatchTimingMode::provisional_demo ||
    !((s.session.phase==FieldSessionPhase::keeper_possession && s.session.current.field.side==0 && *s.keeper_outlet_recipient>=5 && *s.keeper_outlet_recipient<=10) ||
      (s.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && s.session.current.field.side==0 && s.session.current.field.ball_owner==0 && ((s.session.current.field.ball_x==4 && s.session.current.field.ball_y==124) || (s.session.current.field.ball_x==68 && s.session.current.field.ball_y==92)) && (s.session.current.clock.remaining==147 || s.session.current.clock.remaining==135 || s.session.current.clock.remaining==43 || s.session.current.clock.remaining==31) && *s.keeper_outlet_recipient>=1 && *s.keeper_outlet_recipient<=10) ||
      ((s.session.phase==FieldSessionPhase::direct_keeper_outlet_chosen || s.session.phase==FieldSessionPhase::direct_keeper_outlet_placed || s.session.phase==FieldSessionPhase::direct_keeper_outlet_pass || s.session.phase==FieldSessionPhase::direct_keeper_outlet_target || s.session.phase==FieldSessionPhase::direct_keeper_outlet_flight || s.session.phase==FieldSessionPhase::direct_keeper_outlet_received || s.session.phase==FieldSessionPhase::direct_keeper_outlet_control_entry) && s.session.current.field.side==11 && *s.keeper_outlet_recipient==21))))
  throw std::invalid_argument("Invalid home keeper outlet recipient");
 if(s.home_keeper_y && !s.home_keeper_y_tracked){const auto phase=s.session.phase;const auto& field=s.session.current.field;
  const bool entering=field.side==11 && (phase==FieldSessionPhase::shot_keeper_entry || phase==FieldSessionPhase::keeper_presentation_pending || phase==FieldSessionPhase::keeper_decided);
  const bool caught=field.side==0 && field.ball_owner==0 && (phase==FieldSessionPhase::keeper_possession || phase==FieldSessionPhase::control_ready || phase==FieldSessionPhase::action_menu_pending || phase==FieldSessionPhase::human_action_menu || phase==FieldSessionPhase::attack_choice_pending || phase==FieldSessionPhase::ordinary_human_pass_target);
  const bool recorded_continuation=*s.home_keeper_y==124 && ((field.side==0 && field.ball_owner==5 && s.session.current.clock.remaining>=155 && s.session.current.clock.remaining<=158) || (field.side==11 && field.ball_owner==15 && s.session.current.clock.remaining>=147 && s.session.current.clock.remaining<=153) || (field.side==0 && field.ball_owner==0 && phase==FieldSessionPhase::keeper_area_prefix_clock_done && (s.session.current.clock.remaining==147 || s.session.current.clock.remaining==135)) || (field.side==0 && field.ball_owner==1 && s.session.current.clock.remaining==135) || (field.side==11 && field.ball_owner==16 && field.ball_x==60 && field.ball_y==92 && s.session.current.clock.remaining==121) || (field.side==11 && field.ball_owner==21 && field.ball_x==73 && field.ball_y==111 && s.session.current.clock.remaining==120 && (phase==FieldSessionPhase::keeper_interaction || phase==FieldSessionPhase::keeper_area_prepared || phase==FieldSessionPhase::keeper_area_choices_done)) || (field.side==0 && field.ball_owner==8 && field.ball_x==122 && field.ball_y==98 && s.session.current.clock.remaining==118 && phase==FieldSessionPhase::control_ready) || (field.side==0 && field.ball_owner==9 && field.ball_x==102 && field.ball_y==114 && s.session.current.clock.remaining==100 && phase==FieldSessionPhase::control_ready) || (field.side==0 && field.ball_owner==10 && field.ball_x==80 && field.ball_y==115 && ((s.session.current.clock.remaining>=62 && s.session.current.clock.remaining<=65) || s.session.current.clock.remaining==44)) || (s.session.current.clock.remaining==44 && (phase==FieldSessionPhase::player_control || phase==FieldSessionPhase::control_ready) && ((field.side==0 && field.ball_owner==1 && field.ball_x==80 && field.ball_y==115) || (field.side==0 && field.ball_owner==3 && field.ball_x==89 && field.ball_y==117) || (field.side==11 && field.ball_owner==13 && field.ball_x==80 && field.ball_y==115))) || (field.side==11 && field.ball_owner==17 && field.ball_x==55 && field.ball_y==117 && s.session.current.clock.remaining==72 && (phase==FieldSessionPhase::goal_area_action || (phase==FieldSessionPhase::field && s.defense_menu && s.defense_menu->ai_pass_target && s.defense_menu->ai_pass_target->recipient==12 && s.defense_menu->ai_pass_target->cell==64))) || (field.side==11 && field.ball_owner==17 && field.ball_x==59 && field.ball_y==106 && s.session.current.clock.remaining==80 && (phase==FieldSessionPhase::keeper_interaction || phase==FieldSessionPhase::keeper_area_prepared || phase==FieldSessionPhase::keeper_area_defense_initial || phase==FieldSessionPhase::keeper_area_defense_ready)));
  const bool home_goal_kick=phase==FieldSessionPhase::keeper_area_prefix_clock_done && field.side==0 && field.ball_owner==0;
  const bool placed_goal_kick=home_goal_kick && s.session.action && s.session.action->menu_route==1 &&
   (s.session.action->action==5 || s.session.action->action==1) &&
   field.ball_x==field.keepers[0].penalty_duration && field.ball_y==*s.home_keeper_y &&
   field.ball_cell==field_cell_at(field.ball_x,field.ball_y) && *s.home_keeper_y>=80 && *s.home_keeper_y<176;
  const bool observed_goal_kick_entry=home_goal_kick && s.session.current.clock.remaining==43 &&
   (*s.home_keeper_y==112 || *s.home_keeper_y==124 || *s.home_keeper_y==140) && field.ball_x==52 && field.ball_y==124;
  const bool retry_catch_continuation=*s.home_keeper_y==124 && field.side==0 && (field.ball_owner==7 || field.ball_owner==9) && (field.ball_x==121 || (field.ball_owner==7 && field.ball_x==132)) && field.ball_y==140 && s.session.current.clock.remaining==161 && (phase==FieldSessionPhase::player_control || phase==FieldSessionPhase::control_ready || phase==FieldSessionPhase::action_menu_pending || phase==FieldSessionPhase::human_action_menu || phase==FieldSessionPhase::attack_choice_pending || phase==FieldSessionPhase::ordinary_human_pass_target || phase==FieldSessionPhase::ordinary_human_pass_confirmed || phase==FieldSessionPhase::ordinary_pass_prepared);
  const bool retry_goal_area_control=*s.home_keeper_y==124 && field.side==0 && field.ball_owner==3 && field.ball_x==207 && field.ball_y==140 && s.session.current.clock.remaining==138 && (phase==FieldSessionPhase::player_control || phase==FieldSessionPhase::control_ready);
  if(s.mode!=MatchTimingMode::provisional_demo || !(entering || caught || recorded_continuation || placed_goal_kick ||
     observed_goal_kick_entry || retry_catch_continuation || retry_goal_area_control))throw std::invalid_argument("Home keeper position lacks supported provenance");
 }
 if(s.session.phase==FieldSessionPhase::ordinary_human_pass_target && s.session.current.field.ball_owner==0 &&
    (!s.home_keeper_y || *s.home_keeper_y!=s.session.current.field.ball_y))
  throw std::invalid_argument("Home keeper pass target requires known matching keeper position");
 if((s.mode!=MatchTimingMode::original_backed && s.mode!=MatchTimingMode::provisional_demo) ||
    (s.mode==MatchTimingMode::original_backed && s.demo_rng) ||
    (s.mode==MatchTimingMode::provisional_demo && !s.demo_rng) ||
    static_cast<unsigned>(s.pass_stage)>static_cast<unsigned>(MatchPassStage::flight_arrived))
  throw std::invalid_argument("Invalid match runtime mode or pass stage");
 if(s.retained_defense_action){
  const auto phase=s.session.phase;const auto& f=s.session.current.field;
  const bool shot=(f.side==0 || f.side==11) && !f.selected_defenders && s.session.action && s.session.action->action==0 &&
   (phase==FieldSessionPhase::attack_choice_pending || phase==FieldSessionPhase::attack_prepared || phase==FieldSessionPhase::shot_dispatch_ready || phase==FieldSessionPhase::selected_attack_presentation);
  const bool goal=f.side==0 && (phase==FieldSessionPhase::keeper_decided || phase==FieldSessionPhase::goal_celebration_pending);
  const bool kickoff=(f.side==11 || (f.side==0 && *s.retained_defense_action<=1)) && phase>=FieldSessionPhase::goal_kickoff_pending && phase<=FieldSessionPhase::kickoff_control_pending;
  const bool control=!f.selected_defenders && (phase==FieldSessionPhase::control_ready || phase==FieldSessionPhase::control_clock_pending || phase==FieldSessionPhase::field_round_pending ||
   (f.side==11 && phase==FieldSessionPhase::ai_cell_decision) ||
   phase==FieldSessionPhase::player_control ||
   (f.side==0 && (phase==FieldSessionPhase::action_menu_pending || phase==FieldSessionPhase::human_action_menu || phase==FieldSessionPhase::attack_choice_pending)));
  const bool single_interception=phase==FieldSessionPhase::player_control && f.side==11 && f.selected_defenders==1 && s.session.action && s.session.action->action==1 && s.session.recovery && s.session.recovery->opposing_player==f.ball_owner && s.session.scheduling && s.session.scheduling->selected_ids[0]==f.ball_owner;
  const bool unopposed_ai=f.side==11 && !f.selected_defenders && phase==FieldSessionPhase::field && s.defense_menu && !s.defense_menu->defender_count &&
   static_cast<unsigned>(s.defense_menu->stage)>=static_cast<unsigned>(MatchDefenseStage::ai_chosen) && s.flight_defenders.empty() && s.processed_flight_defenders.empty();
  const bool defense_skip=f.side==11 && *s.retained_defense_action==6 && phase==FieldSessionPhase::field_contact_pending && s.defense_menu && s.defense_menu->defender_count;
  const bool skip_return=f.side==11 && *s.retained_defense_action==6 && phase==FieldSessionPhase::player_control && s.session.action && s.session.action->action==2 && !s.defense_menu;
  const bool opponent_shot_keeper=f.side==11 && *s.retained_defense_action<=1 && (phase==FieldSessionPhase::shot_keeper_entry || phase==FieldSessionPhase::keeper_presentation_pending || phase==FieldSessionPhase::keeper_decided || phase==FieldSessionPhase::goal_celebration_pending) && s.session.action && s.session.action->action==0;
  const bool player8_goal_area_keeper=f.side==0 && (f.ball_owner==8 || (phase==FieldSessionPhase::player8_area_recovered_owner && f.ball_owner==9)) && *s.retained_defense_action==3 && (phase==FieldSessionPhase::player8_area_keeper_chosen || phase==FieldSessionPhase::player8_area_shot_prepared || phase==FieldSessionPhase::player8_area_keeper_compared || phase==FieldSessionPhase::player8_area_keeper_clocked || phase==FieldSessionPhase::player8_area_keeper_field_moved || phase==FieldSessionPhase::player8_area_recovery_entry || phase==FieldSessionPhase::player8_area_recovered_owner);
  const bool player4_goal_area_keeper=f.side==0 && (f.ball_owner==4 || (phase==FieldSessionPhase::player4_area_recovered_owner && f.ball_owner==3)) && *s.retained_defense_action==3 && (phase==FieldSessionPhase::player4_area_keeper_chosen || phase==FieldSessionPhase::player4_area_shot_prepared || phase==FieldSessionPhase::player4_area_keeper_compared || phase==FieldSessionPhase::player4_area_keeper_clocked || phase==FieldSessionPhase::player4_area_keeper_field_moved || phase==FieldSessionPhase::player4_area_recovery_entry || phase==FieldSessionPhase::player4_area_recovered_owner);
  const bool player3_goal_area_keeper=f.side==0 && f.ball_owner==3 && *s.retained_defense_action==1 && (phase==FieldSessionPhase::player3_area_keeper_decided || phase==FieldSessionPhase::player3_area_goal_scored);
  const bool direct_player8_keeper=((f.side==0 && f.ball_owner==8) || ((phase==FieldSessionPhase::direct_keeper_possession || phase==FieldSessionPhase::direct_keeper_outlet_chosen || phase==FieldSessionPhase::direct_keeper_outlet_placed || phase==FieldSessionPhase::direct_keeper_outlet_pass || phase==FieldSessionPhase::direct_keeper_outlet_target || phase==FieldSessionPhase::direct_keeper_outlet_flight || phase==FieldSessionPhase::direct_keeper_outlet_received || phase==FieldSessionPhase::direct_keeper_outlet_control_entry) && f.side==11 && f.ball_owner==((phase==FieldSessionPhase::direct_keeper_outlet_received || phase==FieldSessionPhase::direct_keeper_outlet_control_entry) ? 21 : 11))) && ((phase==FieldSessionPhase::direct_keeper_outlet_flight || phase==FieldSessionPhase::direct_keeper_outlet_received || phase==FieldSessionPhase::direct_keeper_outlet_control_entry) ? (f.ball_x>=163 && f.ball_x<=204) : f.ball_x==((phase==FieldSessionPhase::direct_keeper_outlet_placed || phase==FieldSessionPhase::direct_keeper_outlet_pass || phase==FieldSessionPhase::direct_keeper_outlet_target || phase==FieldSessionPhase::direct_keeper_outlet_flight) ? 204 : 197)) && f.ball_y==((phase==FieldSessionPhase::direct_keeper_outlet_placed || phase==FieldSessionPhase::direct_keeper_outlet_pass || phase==FieldSessionPhase::direct_keeper_outlet_target || phase==FieldSessionPhase::direct_keeper_outlet_flight || phase==FieldSessionPhase::direct_keeper_outlet_received || phase==FieldSessionPhase::direct_keeper_outlet_control_entry) ? 132 : 124) && s.session.current.clock.remaining==135 && *s.retained_defense_action==5 && s.session.action && s.session.action->menu_route==3 && (phase==FieldSessionPhase::human_action_menu || phase==FieldSessionPhase::attack_choice_pending || phase==FieldSessionPhase::attack_prepared || phase==FieldSessionPhase::direct_keeper_prepared || phase==FieldSessionPhase::direct_keeper_compared || phase==FieldSessionPhase::direct_keeper_possession || phase==FieldSessionPhase::direct_keeper_outlet_chosen || phase==FieldSessionPhase::direct_keeper_outlet_placed || phase==FieldSessionPhase::direct_keeper_outlet_pass || phase==FieldSessionPhase::direct_keeper_outlet_target || phase==FieldSessionPhase::direct_keeper_outlet_flight || phase==FieldSessionPhase::direct_keeper_outlet_received || phase==FieldSessionPhase::direct_keeper_outlet_control_entry);
  const bool player17_recovered_area=f.side==11 && f.ball_owner==17 && f.ball_x==59 && f.ball_y==106 && s.session.current.clock.remaining==80 && *s.retained_defense_action==2 && (phase==FieldSessionPhase::keeper_interaction || phase==FieldSessionPhase::keeper_area_prepared || phase==FieldSessionPhase::keeper_area_defense_initial || phase==FieldSessionPhase::keeper_area_defense_ready);
  const bool player21_goal_area=f.side==11 && f.ball_owner==21 && f.ball_x==73 && f.ball_y==111 && s.session.current.clock.remaining==120 && *s.retained_defense_action==2 && (phase==FieldSessionPhase::keeper_interaction || phase==FieldSessionPhase::keeper_area_prepared || phase==FieldSessionPhase::keeper_area_choices_done);
  const bool observed_pass_defense=f.side==11 && f.ball_owner==21 && *s.retained_defense_action==2 && phase==FieldSessionPhase::field && s.defense_menu && s.defense_menu->stage==MatchDefenseStage::ai_flight_arrived && s.session.action && s.session.action->action==1 && s.flight_defenders.empty() && s.processed_flight_defenders.empty();
  const bool player15_goal_area=((f.side==11 && f.ball_owner==15 && (f.ball_x==52 || (phase==FieldSessionPhase::keeper_area_prefix_clock_done && f.ball_x==35)) && f.ball_y==131) || (phase==FieldSessionPhase::keeper_area_prefix_clock_done && f.side==0 && f.ball_owner==0 && (((f.ball_x==52 || f.ball_x==4) && f.ball_y==124) || (f.ball_x==68 && f.ball_y==92)))) && *s.retained_defense_action==2 && s.session.action && (s.session.action->action==5 || (f.side==0 && (f.ball_x==4 || f.ball_x==68) && s.session.action->action==1)) && (phase==FieldSessionPhase::keeper_area_ai_chosen || phase==FieldSessionPhase::keeper_area_attack_prepared || phase==FieldSessionPhase::keeper_area_prefix_clock_done);
  const bool retry_blocked_recovery=((phase==FieldSessionPhase::ball_recovery && f.side==0 && f.ball_owner==3) || (phase==FieldSessionPhase::recovered_owner && f.side==11 && f.ball_owner==12)) && f.ball_x==116 && f.ball_y==132 && s.session.current.clock.remaining==167 && *s.retained_defense_action==2 && s.session.recovery && s.session.recovery->opposing_player==17;
  const bool live_player9_block_recovery=f.side==0 && s.session.current.clock.remaining==173 && *s.retained_defense_action==2 && s.session.recovery && s.session.recovery->opposing_player==19 && ((phase==FieldSessionPhase::ball_recovery && f.ball_owner==9 && f.ball_x==124 && f.ball_y==132) || (phase==FieldSessionPhase::recovered_owner && f.ball_owner==3 && f.ball_x==116 && f.ball_y==108));
  const bool live_player2_block_recovery=f.side==0 && s.session.current.clock.remaining==162 && *s.retained_defense_action==2 && s.session.recovery && s.session.recovery->opposing_player==13 && ((phase==FieldSessionPhase::ball_recovery && f.ball_owner==2 && f.ball_x==116 && f.ball_y==148) || (phase==FieldSessionPhase::recovered_owner && f.ball_owner==3 && f.ball_x==124 && f.ball_y==124));
  const bool live_player4_block_recovery=s.session.current.clock.remaining==163 && *s.retained_defense_action==2 && s.session.recovery && s.session.recovery->opposing_player==14 && (f.random_second>=174 && f.random_second<248) && ((phase==FieldSessionPhase::ball_recovery && f.side==0 && f.ball_owner==4 && f.ball_x==116 && f.ball_y==140) || (phase==FieldSessionPhase::recovered_owner && f.side==11 && f.ball_owner==15 && (f.ball_x==92 || f.ball_x==100 || f.ball_x==108 || f.ball_x==116) && f.ball_y==156));
  const bool live_player7_block_recovery=s.session.current.clock.remaining==118 && *s.retained_defense_action==2 && s.session.recovery && s.session.recovery->opposing_player==16 && ((phase==FieldSessionPhase::ball_recovery && f.side==0 && f.ball_owner==7 && f.ball_x==116 && f.ball_y==172) || (phase==FieldSessionPhase::recovered_owner && f.side==0 && f.ball_owner==2 && f.ball_x==132 && f.ball_y==164));
  const bool late_player8_block_recovery=s.session.current.clock.remaining==55 && *s.retained_defense_action==2 && s.session.recovery && s.session.recovery->opposing_player==15 && ((phase==FieldSessionPhase::ball_recovery && f.side==0 && f.ball_owner==8 && f.ball_x==100 && f.ball_y==132) || (phase==FieldSessionPhase::recovered_owner && f.side==0 && f.ball_owner==2 && f.ball_x==84 && f.ball_y==140));
  const bool late_player2_block_recovery=s.session.current.clock.remaining==48 && *s.retained_defense_action==2 && s.session.recovery && s.session.recovery->opposing_player==12 && ((phase==FieldSessionPhase::ball_recovery && f.side==0 && f.ball_owner==2 && f.ball_x==84 && f.ball_y==140) || ((phase==FieldSessionPhase::recovered_owner || phase==FieldSessionPhase::keeper_interaction || phase==FieldSessionPhase::keeper_area_prepared) && f.side==0 && f.ball_owner==3 && f.ball_x==60 && f.ball_y==156));
  const bool late_home_block_control=phase==FieldSessionPhase::player_control && f.ball_y==132 && f.selected_defenders==1 && s.session.scheduling &&
   ((f.side==11 && f.ball_owner==14 && f.ball_x==84 && s.session.current.clock.remaining==64 && *s.retained_defense_action==2 && s.session.scheduling->selected_ids[0]==18) ||
    (f.side==0 && f.ball_owner==8 && f.ball_x==100 && s.session.current.clock.remaining==60 && *s.retained_defense_action==4 && s.session.scheduling->selected_ids[0]==14));
  const bool late_skipped_shot_continuation=(phase==FieldSessionPhase::shot_approach_ready || phase==FieldSessionPhase::shot_flight_pending || phase==FieldSessionPhase::ball_advance_ready || phase==FieldSessionPhase::ball_cell_callback || phase==FieldSessionPhase::ball_arrival_callback || phase==FieldSessionPhase::shot_keeper_entry || phase==FieldSessionPhase::keeper_presentation_pending) && f.side==11 && f.ball_owner==20 && f.ball_x>=52 && f.ball_x<=72 && f.ball_y>=115 && f.ball_y<=124 && s.session.current.clock.remaining==2 && s.session.area_defender_cursor==3 && s.session.action && s.session.action->action==0 && *s.retained_defense_action==6;
  const bool late_player2_area=(phase==FieldSessionPhase::keeper_interaction || phase==FieldSessionPhase::keeper_area_prepared || phase==FieldSessionPhase::human_action_menu || phase==FieldSessionPhase::attack_choice_pending || phase==FieldSessionPhase::ordinary_human_pass_target || phase==FieldSessionPhase::ordinary_human_pass_confirmed || phase==FieldSessionPhase::ordinary_pass_prepared) && f.side==0 && f.ball_owner==2 && f.ball_x==74 && f.ball_y==125 && !s.session.current.clock.remaining && s.session.current.clock.extra_time==3 && *s.retained_defense_action==2;
  const bool caught_defense=phase==FieldSessionPhase::keeper_possession && f.side==0 &&
   f.ball_owner==0 && *s.retained_defense_action==0;
  // The flight loop writes the defensive action only when it actually runs.
  // Named receipt and empty-target contests retain the previous raw action.
  const bool numeric_pass=((phase>=FieldSessionPhase::ordinary_pass_flight_ready && phase<=FieldSessionPhase::ordinary_free_pass_contest_winner) || pending_pass) &&
   s.session.saved_ball_flight_flag==1 && s.session.area_defender_cursor<=5 && s.session.action &&
   (s.session.action->action==1 || s.session.action->action==3);
  const bool external_pass=(s.pass_stage>=MatchPassStage::flight_ready && s.pass_trajectory && s.pass_trajectory->flags==1) ||
   (s.defense_menu && s.defense_menu->stage>=MatchDefenseStage::ai_flight_ready && s.defense_menu->ai_trajectory &&
    s.defense_menu->ai_trajectory->flags==1);
  // An actual pass comparison records action2 in either timing mode. The
  // target, trajectory and pending/processed prefix are checked below.
  bool intercepted_pass=(phase==FieldSessionPhase::player_control || phase==FieldSessionPhase::keeper_interaction ||
   phase==FieldSessionPhase::story_transition) && s.session.recovery && s.session.scheduling &&
   s.session.area_sequence_result==3 && f.selected_defenders && f.selected_defenders<=(f.side==0?4:5) &&
   s.session.area_defender_cursor<f.selected_defenders && s.session.recovery->opposing_player==f.ball_owner &&
   s.session.scheduling->selected_ids[s.session.area_defender_cursor]==f.ball_owner;
  if(intercepted_pass)for(unsigned i=0;i<f.selected_defenders;++i) {
   const auto id=s.session.scheduling->selected_ids[i];
   if(id<=f.side || id>f.side+10)intercepted_pass=false;
  }
  const bool pass_handoff=s.session.saved_ball_flight_flag==1 &&
   (s.session.area_sequence_result<=3 || s.session.area_sequence_result==255) &&
   ((phase==FieldSessionPhase::period_end || is_classic_period_session_phase(phase)) ||
    (!f.selected_defenders && phase==FieldSessionPhase::boundary_restart && s.session.area_sequence_result==2 &&
     f.ball_owner>f.side && f.ball_owner<=f.side+10) ||
    (!f.selected_defenders && (phase==FieldSessionPhase::field || phase==FieldSessionPhase::player_control ||
     (phase==FieldSessionPhase::keeper_interaction && f.ball_owner>f.side && f.ball_owner<=f.side+10) ||
     phase==FieldSessionPhase::ball_recovery || phase==FieldSessionPhase::recovered_owner ||
     phase==FieldSessionPhase::control_ready || phase==FieldSessionPhase::control_clock_pending ||
     phase==FieldSessionPhase::action_menu_pending || phase==FieldSessionPhase::ai_cell_decision ||
     phase==FieldSessionPhase::field_round_pending)));
  const bool preserved_pass_action=*s.retained_defense_action<=6 && !pending_pass && phase!=FieldSessionPhase::boundary_restart &&
   f.ball_owner>f.side && f.ball_owner<=f.side+10 &&
   ((numeric_pass && (!f.selected_defenders || !f.elapsed || s.session.area_sequence_result==255)) || pass_handoff);
  const bool known_area_pass_residue=*s.retained_defense_action<=6 && s.session.keeper_area &&
   s.session.saved_ball_flight_flag==1 && s.session.area_defender_cursor<=5 &&
   f.ball_owner>f.side && f.ball_owner<=f.side+10 && !s.session.area_contact &&
   !s.session.shot_progress && !s.session.shot_flight && !s.session.ball_trajectory &&
   ((phase>=FieldSessionPhase::keeper_area_prepared && phase<=FieldSessionPhase::keeper_area_attack_prepared) ||
    (!f.selected_defenders && (phase==FieldSessionPhase::keeper_area_prefix_clock_done || phase==FieldSessionPhase::keeper_area_attack_continuation)));
  const bool known_field_action=field_encounter && *s.retained_defense_action<=6 &&
   (!s.session.area_contact || *s.retained_defense_action==s.session.area_contact->defense_action);
  const bool known_flight_action=(is_special_flight_session_state(s.session) || is_special_flight_terminal_state(s.session)) &&
   s.session.area_contact && *s.retained_defense_action==s.session.area_contact->defense_action;
  const bool area_action6_phase=(phase>=FieldSessionPhase::keeper_area_ai_chosen && phase<=FieldSessionPhase::keeper_area_recovery_ready) ||
   phase==FieldSessionPhase::area_action6_destination_pending ||
   (phase>=FieldSessionPhase::area_action6_race_winner && phase<=FieldSessionPhase::area_action6_recovered_control) ||
   phase==FieldSessionPhase::area_action6_control_ready;
  const bool known_area_action6=s.session.lifecycle && s.session.action &&
   s.session.action->menu_route==2 && (s.session.action->action==6 || (s.session.action->action==4 && !f.side)) && area_action6_phase &&
   *s.retained_defense_action<=6 &&
   (!s.session.area_contact || *s.retained_defense_action==s.session.area_contact->defense_action);
  const bool inactive_pre_contact=s.session.lifecycle && !s.session.area_contact && !s.session.keeper_decision;
  const bool known_home_area_action=(is_home_area_shot_session_state(s.session) || is_home_area_shot_continuation_state(s.session) ||
   is_opponent_area_shot_session_state(s.session) || is_opponent_area_shot_session_continuation(s.session)) &&
   *s.retained_defense_action<=(inactive_pre_contact &&
    phase!=FieldSessionPhase::keeper_possession && phase!=FieldSessionPhase::keeper_outlet_pending &&
    phase!=FieldSessionPhase::keeper_outlet_entry?9u:6u) &&
   (!s.session.area_contact || *s.retained_defense_action==s.session.area_contact->defense_action);
  const bool active_human_keeper_poll=phase==FieldSessionPhase::keeper_presentation_pending &&
   s.session.action && s.session.action->menu_route==4 && (s.session.action->cursor&128u);
  const bool known_field_shot_action=is_field_shot_session_state(s.session) &&
   *s.retained_defense_action<=(s.session.lifecycle && phase!=FieldSessionPhase::keeper_decided &&
    !(f.side==11 && active_human_keeper_poll)?9u:6u) &&
   (phase==FieldSessionPhase::keeper_decided?*s.retained_defense_action==s.session.keeper_decision->defense_action:
    !(active_human_keeper_poll && !is_supported_session_keeper_choice(f.side,*s.retained_defense_action,0)));
  const bool shot_pass_defenders=phase>=FieldSessionPhase::shot_pass_defenders_pending &&
   phase<=FieldSessionPhase::shot_pass_period_end && s.session.action && !s.session.action->action;
  const bool known_shot_pass_action=shot_pass_defenders && *s.retained_defense_action<=6 &&
   (!s.session.area_contact || *s.retained_defense_action==s.session.area_contact->defense_action);
  const bool unedited_keeper_outlet_action=s.session.lifecycle && !s.session.keeper_decision && !s.session.keeper_menu_action &&
   *s.retained_defense_action<=9u &&
   (phase==FieldSessionPhase::keeper_possession || phase==FieldSessionPhase::keeper_outlet_entry ||
    phase==FieldSessionPhase::keeper_outlet_pending);
  const bool known_keeper_outcome_action=unedited_keeper_outlet_action || (is_session_keeper_outcome_handoff(s.session) &&
   is_supported_session_keeper_choice(static_cast<std::uint8_t>(
    phase==FieldSessionPhase::keeper_possession || phase==FieldSessionPhase::keeper_outlet_entry?f.side^11u:f.side),
    *s.retained_defense_action,0) &&
   (phase!=FieldSessionPhase::goal_celebration_pending ||
    (s.session.keeper_decision && *s.retained_defense_action==s.session.keeper_decision->defense_action)));
  const bool known_field_residue=*s.retained_defense_action<=(s.session.lifecycle?9u:6u) &&
   s.session.action && s.session.action->action<=3 &&
   f.ball_owner>f.side && f.ball_owner<=f.side+10 && s.session.control && s.session.recovery &&
   s.session.scheduling && s.session.experience && s.session.saved_ball_flight_flag<=1 && s.session.area_defender_cursor<=5 &&
   !s.session.area_contact && (!s.session.lifecycle ? !s.session.human_defense_choices : true) && !s.session.keeper_area && !s.session.area_defense &&
   !s.session.shot_progress && !s.session.shot_flight && !s.session.ball_trajectory &&
   !(phase==FieldSessionPhase::player_control && s.session.area_sequence_result==3 &&
     s.session.area_defender_cursor<f.selected_defenders &&
     (s.session.scheduling->selected_ids[s.session.area_defender_cursor]!=f.ball_owner ||
      s.session.recovery->opposing_player!=f.ball_owner)) &&
   (phase==FieldSessionPhase::field || phase==FieldSessionPhase::player_control || phase==FieldSessionPhase::ball_recovery ||
    phase==FieldSessionPhase::period_end || phase==FieldSessionPhase::recovered_owner || phase==FieldSessionPhase::keeper_interaction ||
    phase==FieldSessionPhase::control_ready || phase==FieldSessionPhase::control_clock_pending || phase==FieldSessionPhase::action_menu_pending ||
    phase==FieldSessionPhase::ai_cell_decision || phase==FieldSessionPhase::field_round_pending || phase==FieldSessionPhase::field_contact_pending ||
    phase==FieldSessionPhase::human_action_menu || phase==FieldSessionPhase::attack_choice_pending ||
    phase==FieldSessionPhase::field_one_two_partner);
  const auto retained=*s.retained_defense_action;
  const bool pre_restart_oob=s.session.lifecycle && !s.session.boundary_restart &&
   phase==FieldSessionPhase::boundary_restart && s.session.control && s.session.action &&
   s.session.recovery && s.session.scheduling && s.session.experience &&
   (f.ball_x<48 || f.ball_x>=208 || f.ball_y<80 || f.ball_y>=176) &&
   retained<=9 && (!s.session.area_contact || retained==s.session.area_contact->defense_action) &&
   (!s.session.keeper_menu_action || retained==*s.session.keeper_menu_action);
  const bool known_restart_action=s.session.boundary_restart &&
   (retained<=9 || (!s.session.area_contact && (retained==18 || retained==19)));
  const bool known_penalty_action=s.session.original_penalty.has_value();
  const bool inactive_raw_action=is_retained_defense_action_inactive(s.session);
  const bool known_pass_action=is_classic_keeper_event_tail(s.session) || is_classic_keeper_event_recovery(s.session) || known_penalty_action || inactive_raw_action || known_restart_action || pre_restart_oob || known_field_action || known_flight_action || known_home_area_action || known_area_action6 || known_field_shot_action || known_shot_pass_action || known_keeper_outcome_action || known_field_residue || known_area_pass_residue || ((*s.retained_defense_action==2 || preserved_pass_action) && s.session.action &&
   (s.session.action->action==1 || s.session.action->action==3) &&
   s.session.area_defender_cursor<=5 && (numeric_pass || external_pass || intercepted_pass || pass_handoff));
  const bool retained_after_pass=(numeric_pass && !pending_pass) || (s.session.area_defender_cursor && s.session.area_defender_cursor<=5 &&
   !f.selected_defenders && s.session.action &&
   ((f.side==0 && s.session.action->action==1 &&
     ((phase>=FieldSessionPhase::ordinary_pass_flight_ready && phase<=FieldSessionPhase::ordinary_pass_control_entry) ||
      phase==FieldSessionPhase::ordinary_human_pass_target || phase==FieldSessionPhase::ordinary_human_pass_confirmed ||
      phase==FieldSessionPhase::ordinary_pass_prepared)) ||
    (f.side==11 && s.action5_projection &&
     (phase==FieldSessionPhase::keeper_interaction || phase==FieldSessionPhase::keeper_area_prepared ||
      phase==FieldSessionPhase::keeper_area_choices_done || phase==FieldSessionPhase::keeper_area_ai_chosen ||
      phase==FieldSessionPhase::keeper_area_attack_prepared || phase==FieldSessionPhase::keeper_area_prefix_clock_done))));
  const bool pass=f.side==0 && !f.selected_defenders && s.session.action && s.session.action->action==1 && !s.target_chooser &&
   s.flight_defenders.empty() && s.processed_flight_defenders.empty() &&
   (phase==FieldSessionPhase::ordinary_human_pass_target || ((phase==FieldSessionPhase::ordinary_human_pass_confirmed || phase==FieldSessionPhase::ordinary_pass_prepared) &&
    s.session.ordinary_pass_recipient && *s.session.ordinary_pass_recipient==255));
  const bool observed_home_player3_area=(s.session.phase==FieldSessionPhase::keeper_interaction || s.session.phase==FieldSessionPhase::keeper_area_prepared || s.session.phase==FieldSessionPhase::human_action_menu || s.session.phase==FieldSessionPhase::attack_choice_pending) && s.session.current.field.side==0 && s.session.current.field.ball_owner==3 && s.session.current.field.ball_x==76 && s.session.current.field.ball_y==132 && s.session.current.clock.remaining==119 && *s.retained_defense_action==0;
  if((s.mode!=MatchTimingMode::provisional_demo && !known_pass_action) || (retained>(s.session.lifecycle?9u:6u) && !known_restart_action && !pre_restart_oob && !known_penalty_action && !inactive_raw_action) || !(known_pass_action || observed_home_player3_area || shot || goal || kickoff || control || single_interception || pass || retained_after_pass || caught_defense || retained_catch_after_outlet(s) || unopposed_ai || defense_skip || skip_return || opponent_shot_keeper || player8_goal_area_keeper || player4_goal_area_keeper || player3_goal_area_keeper || direct_player8_keeper || observed_pass_defense || player15_goal_area || player21_goal_area || player17_recovered_area || retry_blocked_recovery || live_player9_block_recovery || live_player2_block_recovery || live_player4_block_recovery || live_player7_block_recovery || late_player8_block_recovery || late_player2_block_recovery || late_home_block_control || late_skipped_shot_continuation || late_player2_area))throw std::invalid_argument("Invalid retained defensive action provenance");
 }
 const bool target=static_cast<unsigned>(s.pass_stage)>=static_cast<unsigned>(MatchPassStage::target_ready);
 const bool flight=static_cast<unsigned>(s.pass_stage)>=static_cast<unsigned>(MatchPassStage::flight_ready);
 const bool ai_flight=s.defense_menu && static_cast<unsigned>(s.defense_menu->stage)>=static_cast<unsigned>(MatchDefenseStage::ai_flight_ready);
 const auto side=s.session.current.field.side;const auto capacity=side==0 ? 5u : 4u;
 if(!s.flight_defenders.empty() && ((s.mode!=MatchTimingMode::provisional_demo && !original_pass) || (!flight && !ai_flight) || (side!=0 && side!=11) || s.flight_defenders.size()>capacity))
  throw std::invalid_argument("Invalid flight defender prefix");
 for(const auto id:s.flight_defenders)if((side==0 && (id<12 || id>21)) || (side==11 && (id<1 || id>10)))
  throw std::invalid_argument("Invalid flight defender ID");
 const bool arrived=s.pass_stage==MatchPassStage::flight_arrived || (s.defense_menu && s.defense_menu->stage==MatchDefenseStage::ai_flight_arrived);
 if(!s.processed_flight_defenders.empty() && ((s.mode!=MatchTimingMode::provisional_demo && !original_pass) || !arrived || (side!=0 && side!=11) || s.flight_defenders.empty() || s.flight_defenders.size()+s.processed_flight_defenders.size()>capacity || s.session.current.field.elapsed!=s.processed_flight_defenders.size()+(pending_pass?(s.session.area_sequence_result<2?1u:2u):0u)))
  throw std::invalid_argument("Invalid processed flight defender prefix");
 for(const auto id:s.processed_flight_defenders)if((side==0 && (id<12 || id>21)) || (side==11 && (id<1 || id>10)))
  throw std::invalid_argument("Invalid processed flight defender ID");
 const bool direct_outlet_flight=(s.session.phase==FieldSessionPhase::direct_keeper_outlet_flight || s.session.phase==FieldSessionPhase::direct_keeper_outlet_received) && s.session.current.field.side==11;
 const bool keeper_target=((s.session.phase==FieldSessionPhase::keeper_possession && s.session.current.field.side==0) || (s.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && s.session.current.field.side==0 && s.session.current.field.ball_owner==0 && (s.session.current.field.ball_x==4 || s.session.current.field.ball_x==68) && (s.session.current.clock.remaining==147 || s.session.current.clock.remaining==135 || s.session.current.clock.remaining==43 || s.session.current.clock.remaining==31)) || direct_outlet_flight) && s.keeper_outlet_recipient &&
    s.session.action && s.session.action->action==1 && s.pass_stage!=MatchPassStage::none;
 if(keeper_target && s.session.current.field.selected_defenders!=(s.pass_stage==MatchPassStage::target_ready ? 1 : 0))
  throw std::invalid_argument("Inconsistent keeper outlet defender count");
 if(bool(s.pass_target)!=target || bool(s.pass_trajectory)!=flight || bool(s.pass_cell)!=flight ||
    (s.pass_stage!=MatchPassStage::none && ((s.mode!=MatchTimingMode::provisional_demo && !original_pass) || (s.session.phase!=FieldSessionPhase::ordinary_pass_prepared && !pending_pass && !keeper_target && !(s.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && s.session.area_sequence_result==4 && (s.pass_stage==MatchPassStage::handoff || s.pass_stage==MatchPassStage::awaiting_presentation))))))
  throw std::invalid_argument("Inconsistent match pass state");
 if(target && ((!keeper_target && (!s.session.ordinary_pass_recipient || s.pass_target->recipient!=*s.session.ordinary_pass_recipient)) ||
    (keeper_target && s.pass_target->recipient!=*s.keeper_outlet_recipient) ||
    (s.pass_target->recipient!=255 && (direct_outlet_flight ? s.pass_target->recipient!=21 : (s.pass_target->recipient<1 || s.pass_target->recipient>10))) || s.pass_target->destination>=240 || s.pass_target->counter!=(keeper_target ? 26 : 255)))
  throw std::invalid_argument("Invalid match pass target");
 const auto& outlet_field=s.session.current.field;
 const bool caught_outside=s.session.phase==FieldSessionPhase::keeper_possession && s.home_keeper_y &&
    outlet_field.ball_y==*s.home_keeper_y && outlet_field.ball_x==outlet_field.keepers[0].penalty_duration &&
    outlet_field.ball_x<48 && outlet_field.ball_cell==255;
 const bool outside_goal_kick=flight && s.pass_cell && *s.pass_cell==255 && keeper_target &&
    (caught_outside || (s.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done &&
     outlet_field.ball_x==4 && outlet_field.ball_y==124 &&
     (s.session.current.clock.remaining==135 || s.session.current.clock.remaining==31)));
 if(flight && ((*s.pass_cell>=240 && !outside_goal_kick) || s.pass_trajectory->flags!=1 || !s.session.saved_ball_flight_flag))
  throw std::invalid_argument("Invalid match flight state");
 if(s.target_chooser && !one_two_picker && ((s.session.phase!=FieldSessionPhase::ordinary_human_pass_target && !(s.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && s.session.area_sequence_result==4)) ||
    s.pass_stage!=MatchPassStage::none || s.defense_menu || !s.session.ordinary_pass_candidates || !s.session.ordinary_pass_candidates->scanned ||
    s.session.ordinary_pass_candidates->candidates.allied_count<2 || s.target_chooser->index>=s.session.ordinary_pass_candidates->candidates.allied_count))
  throw std::invalid_argument("Invalid match target chooser");
 if(s.defense_menu) {
  const auto& m=*s.defense_menu;const auto count=m.defender_count;
  if(field_encounter) {
   const auto& f=s.session.current.field;
   if((s.session.phase!=FieldSessionPhase::field_contact_pending && s.session.phase!=FieldSessionPhase::field_defense_menu) ||
      f.side!=11 || !count || count>4 || f.selected_defenders!=count || !s.session.human_defense_choices ||
      m.stage>MatchDefenseStage::complete || m.poll.cursor>count || m.attack_cost || m.ai_pass_target ||
      m.ai_pass_distance || m.ai_trajectory || m.ai_ball_cell || m.one_two_runner ||
      (m.stage==MatchDefenseStage::complete && m.poll.cursor!=count) ||
      (m.stage==MatchDefenseStage::choice_confirmed ? (m.poll.cursor>=count ||
       m.poll.defense.actions[m.poll.cursor]==255 || !(m.poll.defense.pressed&128u)) : m.poll.defense.pressed!=0))
    throw std::invalid_argument("Invalid general field human defensive menu");
   for(unsigned i=0;i<4;++i) {
    if(m.poll.defense.actions[i]!=s.session.human_defense_choices->actions[i] ||
       m.poll.defense.subtypes[i]!=s.session.human_defense_choices->subtypes[i] ||
       (i<m.poll.cursor && (m.poll.defense.actions[i]==255 || m.poll.defense.subtypes[i]>=64)))
     throw std::invalid_argument("General field human menu disagrees with its canonical choices");
   }
   return;
  }
  const auto phase=s.session.phase;
  const bool canonical_one_two=((phase>=FieldSessionPhase::ordinary_pass_flight_ready &&
   phase<=FieldSessionPhase::ordinary_pass_recipient_positioned) || pending_pass) && s.session.area_ai_target;
  if(canonical_one_two) {
   const auto& f=s.session.current.field;const auto recipient=s.session.area_ai_target->recipient;
   const auto runner=m.one_two_runner.value_or(255);
   const bool before_receipt=phase<=FieldSessionPhase::ordinary_pass_flight_arrival || pending_pass;
   if(!s.session.action || s.session.action->action!=3 ||
      (s.session.recovery->attack_subtype&(s.session.lifecycle?127u:255u)) ||
      runner<=f.side || runner>f.side+10 || recipient<=f.side || recipient>f.side+10 ||
      (before_receipt ? (f.ball_owner==runner?recipient==runner:recipient!=runner) : f.ball_owner!=recipient) ||
      m.stage!=MatchDefenseStage::ai_pass_handoff || count || m.poll.cursor || m.poll.flash_counter ||
      m.poll.defense.blink || m.poll.defense.pressed ||
      std::any_of(m.poll.defense.actions.begin(),m.poll.defense.actions.end(),[](auto n){return n!=255;}) ||
      std::any_of(m.poll.defense.subtypes.begin(),m.poll.defense.subtypes.end(),[](auto n){return n!=0;}) ||
      m.attack_cost || m.ai_pass_target || m.ai_pass_distance || m.ai_trajectory || m.ai_ball_cell ||
      s.pass_stage!=MatchPassStage::none || s.pass_target || s.pass_trajectory || s.pass_cell || s.target_chooser ||
      !s.flight_defenders.empty() || !s.processed_flight_defenders.empty() || s.keeper_outlet_recipient || (!s.session.lifecycle && s.action5_projection))
    throw std::invalid_argument("Invalid canonical one-two runner-only metadata");
   return;
  }
  const bool defense_flight=static_cast<unsigned>(m.stage)>=static_cast<unsigned>(MatchDefenseStage::ai_flight_ready);
  const bool unopposed=!count && (s.session.phase==FieldSessionPhase::field || pending_pass) && static_cast<unsigned>(m.stage)>=static_cast<unsigned>(MatchDefenseStage::ai_chosen);
  const bool player19_action3=unopposed && (static_cast<unsigned>(m.stage)>=static_cast<unsigned>(MatchDefenseStage::ai_chosen) && static_cast<unsigned>(m.stage)<=static_cast<unsigned>(MatchDefenseStage::ai_flight_arrived)) && s.session.action && s.session.action->action==3 && (s.session.current.clock.remaining==77 || s.session.current.clock.remaining==76) && m.ai_pass_target && ((s.session.current.field.ball_owner==19 && s.session.current.field.ball_x==77 && s.session.current.field.ball_y==134 && m.ai_pass_target->recipient==14 && (m.ai_pass_target->cell==78 || m.ai_pass_target->cell==54)) || (s.session.current.field.ball_owner==14 && s.session.current.field.ball_x==84 && s.session.current.field.ball_y==132 && s.session.current.clock.remaining==76 && m.ai_pass_target->recipient==19 && m.ai_pass_target->cell==6));
  const bool player17_action3=unopposed && s.session.action && s.session.action->action==3 && (s.session.current.clock.remaining==171 || s.session.current.clock.remaining==170) && m.ai_pass_target && ((s.session.current.field.ball_owner==17 && s.session.current.field.ball_x==94 && s.session.current.field.ball_y==104 && m.ai_pass_target->recipient==18 && (m.ai_pass_target->cell==88 || m.ai_pass_target->cell==76)) || (s.session.current.clock.remaining==170 && s.session.current.field.ball_owner==18 && s.session.current.field.ball_x==100 && s.session.current.field.ball_y==116 && m.ai_pass_target->recipient==17 && m.ai_pass_target->cell==27));
  const auto& field=s.session.current.field;const auto clock=s.session.current.clock.remaining;
  const bool late_three_skipped_shot=m.stage>=MatchDefenseStage::ai_chosen && m.stage<=MatchDefenseStage::dispatch_pending && count==3 && field.ball_owner==20 && field.ball_x==72 && field.ball_y==115 && (clock==4 || clock==2) && s.session.action && s.session.action->action==0 && m.poll.defense.actions[0]==6 && m.poll.defense.actions[1]==6 && m.poll.defense.actions[2]==6;
  const bool interceptor_action3=unopposed && s.session.action && s.session.action->action==3 && m.ai_pass_target &&
   ((field.ball_owner==17 && field.ball_x==101 && field.ball_y==107 && (clock==158 || clock==157) && m.ai_pass_target->recipient==18 && (m.ai_pass_target->cell==99 || m.ai_pass_target->cell==87)) ||
    (field.ball_owner==18 && field.ball_y==108 && ((clock==157 && field.ball_x==108) || (clock==156 && field.ball_x==76)) && m.ai_pass_target->recipient==17 && m.ai_pass_target->cell==39));
  const bool retry_player12_action3=unopposed && s.session.action && s.session.action->action==3 && m.ai_pass_target &&
   ((field.ball_owner==12 && field.ball_x==109 && field.ball_y==132 && (clock==165 || clock==164) && m.ai_pass_target->recipient==13 && (m.ai_pass_target->cell==89 || m.ai_pass_target->cell==77)) ||
    (field.ball_owner==13 && field.ball_x==100 && field.ball_y==124 && clock==164 && m.ai_pass_target->recipient==12 && m.ai_pass_target->cell==54));
  const bool late_player12_action3=unopposed && s.session.action && s.session.action->action==3 && m.ai_pass_target &&
   ((field.ball_owner==12 && field.ball_x==78 && field.ball_y==149 && (clock==45 || clock==44) && m.ai_pass_target->recipient==13 && (m.ai_pass_target->cell==31 || m.ai_pass_target->cell==19)) ||
    (field.ball_owner==13 && field.ball_x==60 && field.ball_y==140 && clock==44 && m.ai_pass_target->recipient==12 && m.ai_pass_target->cell==8));
  const bool player20_live_action3=unopposed && s.session.action && s.session.action->action==3 && m.ai_pass_target &&
   ((field.ball_owner==20 && field.ball_x==135 && field.ball_y==130 && (clock==145 || clock==144) && m.ai_pass_target->recipient==12 && (m.ai_pass_target->cell==114 || m.ai_pass_target->cell==102)) ||
    (field.ball_owner==12 && field.ball_x==116 && field.ball_y==132 && clock==144 && m.ai_pass_target->recipient==20 && m.ai_pass_target->cell==90));
  const bool player20_goal_action3=unopposed && s.session.action && s.session.action->action==3 && m.ai_pass_target &&
   ((field.ball_owner==20 && field.ball_x==70 && field.ball_y==130 && (clock==132 || clock==131) && m.ai_pass_target->recipient==12 && (m.ai_pass_target->cell==30 || m.ai_pass_target->cell==18)) ||
    (field.ball_owner==12 && field.ball_x==60 && field.ball_y==132 && clock==131 && m.ai_pass_target->recipient==20 && m.ai_pass_target->cell==6));
  const bool player19_live_action3=unopposed && s.session.action && s.session.action->action==3 && m.ai_pass_target &&
   ((field.ball_owner==19 && field.ball_x==141 && field.ball_y==161 && (clock==97 || clock==96) && m.ai_pass_target->recipient==12 && m.ai_pass_target->cell==142) ||
    (field.ball_owner==12 && ((field.ball_x==141 && field.ball_y==161 && clock==96) || (field.ball_x==116 && field.ball_y==164 && clock==95)) && m.ai_pass_target->recipient==19 && m.ai_pass_target->cell==106));
  const bool player21_live_action3=unopposed && s.session.action && s.session.action->action==3 && m.ai_pass_target &&
   ((field.ball_owner==21 && field.ball_x==95 && field.ball_y==161 && (clock==90 || clock==89) && m.ai_pass_target->recipient==16 && (m.ai_pass_target->cell==81 || m.ai_pass_target->cell==69)) ||
    (field.ball_owner==16 && field.ball_x==92 && field.ball_y==156 && clock==89 && m.ai_pass_target->recipient==21 && m.ai_pass_target->cell==34));
  if(m.one_two_runner && (!unopposed || !s.session.action || s.session.action->action!=3 ||
     !s.session.recovery || s.session.recovery->attack_subtype || !m.ai_pass_target ||
     *m.one_two_runner<12 || *m.one_two_runner>21 || field.ball_owner<12 || field.ball_owner>21 ||
     field.ball_owner==m.ai_pass_target->recipient ||
     (field.ball_owner!=*m.one_two_runner && (m.ai_pass_target->recipient!=*m.one_two_runner ||
       m.stage<MatchDefenseStage::ai_pass_handoff))))
   throw std::invalid_argument("Invalid one-two runner and return target");
  const bool observed_clock115_action3=unopposed && static_cast<unsigned>(m.stage)>=static_cast<unsigned>(MatchDefenseStage::ai_chosen) && static_cast<unsigned>(m.stage)<=static_cast<unsigned>(MatchDefenseStage::ai_flight_arrived) && s.session.action && s.session.action->action==3 && field.ball_owner==12 && field.ball_x==77 && field.ball_y==132 && (clock==115 || clock==114) && m.ai_pass_target && m.ai_pass_target->recipient==13 && (m.ai_pass_target->cell==30 || m.ai_pass_target->cell==18);
  const bool observed_action3=observed_clock115_action3 || m.one_two_runner.has_value() || player19_action3 || player17_action3 || interceptor_action3 || retry_player12_action3 || late_player12_action3 || player20_live_action3 || player20_goal_action3 || player19_live_action3 || player21_live_action3;
  if((s.mode!=MatchTimingMode::provisional_demo && !original_pass) || (!unopposed && (defense_flight ? (s.session.phase!=FieldSessionPhase::field && !pending_pass) : s.session.phase!=FieldSessionPhase::field_contact_pending)) ||
     s.session.current.field.side!=11 || s.pass_stage!=MatchPassStage::none || !s.session.scheduling || (!count && !unopposed) || count>4 ||
     (!pending_pass && (unopposed || defense_flight ? s.session.current.field.selected_defenders!=0 : s.session.current.field.selected_defenders!=count)) ||
     static_cast<unsigned>(m.stage)>static_cast<unsigned>(MatchDefenseStage::ai_flight_arrived) || m.poll.cursor>count ||
     (static_cast<unsigned>(m.stage)>=static_cast<unsigned>(MatchDefenseStage::complete) && m.poll.cursor!=count) ||
     (m.stage==MatchDefenseStage::ai_chosen && (!s.session.action || !s.session.recovery || s.session.recovery->attack_subtype!=0)) ||
     (static_cast<unsigned>(m.stage)>=static_cast<unsigned>(MatchDefenseStage::ai_chosen) && (!s.session.action || !s.session.recovery || (s.session.action->action!=1 && s.session.action->action!=2 && !(unopposed && m.stage==MatchDefenseStage::ai_chosen && s.session.action->action==0) && !late_three_skipped_shot && !observed_action3))) ||
     (unopposed && (!s.session.action || (s.session.action->action!=1 && !(m.stage==MatchDefenseStage::ai_chosen && s.session.action->action==0) && !observed_action3))) ||
     (bool(m.ai_pass_target)!=(static_cast<unsigned>(m.stage)>=static_cast<unsigned>(MatchDefenseStage::ai_chosen) && s.session.action && (s.session.action->action==1 || observed_action3))) ||
     (m.ai_pass_target && (m.ai_pass_target->recipient<12 || m.ai_pass_target->recipient>21 || m.ai_pass_target->cell>=240)) ||
     (static_cast<unsigned>(m.stage)>=static_cast<unsigned>(MatchDefenseStage::ai_pass_handoff) && (!s.session.action || (s.session.action->action!=1 && !observed_action3))) ||
     (bool(m.ai_pass_distance)!=(static_cast<unsigned>(m.stage)>=static_cast<unsigned>(MatchDefenseStage::ai_pass_target_ready))) ||
     (bool(m.ai_trajectory)!=defense_flight) || (bool(m.ai_ball_cell)!=defense_flight) ||
     (m.ai_trajectory && (m.ai_trajectory->flags!=1 || *m.ai_ball_cell>=240 || !s.session.saved_ball_flight_flag)) ||
     (m.stage==MatchDefenseStage::ai_flight_arrived && *m.ai_ball_cell!=m.ai_pass_target->cell) ||
     (bool(m.attack_cost)!=(static_cast<unsigned>(m.stage)>=static_cast<unsigned>(MatchDefenseStage::attack_prepared))) ||
     (m.stage==MatchDefenseStage::choice_confirmed && (m.poll.cursor>=count || m.poll.defense.actions[m.poll.cursor]==255 || !(m.poll.defense.pressed&128u))) ||
     (m.stage!=MatchDefenseStage::choice_confirmed && m.poll.defense.pressed))
   throw std::invalid_argument("Invalid match defensive menu state");
  for(unsigned slot=0;slot<count;++slot)
   if(m.poll.defense.actions[slot]!=255 && m.poll.defense.actions[slot]>6)throw std::invalid_argument("Invalid saved defensive action");
  for(unsigned slot=0;slot<m.poll.cursor;++slot)
   if(m.poll.defense.actions[slot]!=6)throw std::invalid_argument("Unregistered saved defensive choice");
 }
}
std::uint32_t rotate(std::uint32_t value,unsigned bits) {return (value>>bits)|(value<<(32-bits));}
MatchContentIdentity sha256(std::string data) {
 static constexpr std::uint32_t k[64]={
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
  0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
  0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
  0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
 if(data.size()>std::numeric_limits<std::uint64_t>::max()/8)throw std::invalid_argument("Content is too large to identify");
 const auto bits=static_cast<std::uint64_t>(data.size())*8;
 data.push_back(static_cast<char>(0x80));while(data.size()%64!=56)data.push_back(0);
 for(int i=7;i>=0;--i)data.push_back(static_cast<char>(bits>>(8*i)));
 std::uint32_t h[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
 for(std::size_t block=0;block<data.size();block+=64){
  std::uint32_t w[64]{};
  for(unsigned i=0;i<16;++i)for(unsigned j=0;j<4;++j)w[i]=(w[i]<<8)|static_cast<unsigned char>(data[block+i*4+j]);
  for(unsigned i=16;i<64;++i){auto a=rotate(w[i-15],7)^rotate(w[i-15],18)^(w[i-15]>>3);auto b=rotate(w[i-2],17)^rotate(w[i-2],19)^(w[i-2]>>10);w[i]=w[i-16]+a+w[i-7]+b;}
  auto a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],z=h[7];
  for(unsigned i=0;i<64;++i){auto s1=rotate(e,6)^rotate(e,11)^rotate(e,25);auto choice=(e&f)^(~e&g);auto t1=z+s1+choice+k[i]+w[i];auto s0=rotate(a,2)^rotate(a,13)^rotate(a,22);auto majority=(a&b)^(a&c)^(b&c);auto t2=s0+majority;z=g;g=f;f=e;e=d+t1;d=c;c=b;b=a;a=t1+t2;}
  h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=z;
 }
 MatchContentIdentity result{};for(unsigned i=0;i<8;++i)for(unsigned j=0;j<4;++j)result[i*4+j]=static_cast<std::uint8_t>(h[i]>>(24-8*j));return result;
}
}
void validate_match_runtime(const MatchRuntimeState& state) {validate_runtime(state);}
MatchContentIdentity match_content_identity(const std::string& pack,const std::optional<std::string>& distance,const std::optional<std::string>& velocity) {
 std::string bytes="CMJCONTENT1";
 const auto append=[&](const std::optional<std::string>& part){put(bytes,part.has_value(),1);if(part){put(bytes,part->size(),8);bytes+=*part;}};
 append(pack);append(distance);append(velocity);return sha256(std::move(bytes));
}
void write_match_save(std::ostream& output,const MatchRuntimeState& s,const MatchContentIdentity& identity) {
 validate_identity(identity);validate_runtime(s);
 std::ostringstream session(std::ios::out|std::ios::binary);write_phase_session(session,s.session);
 const auto session_bytes=session.str();std::string payload;
 payload.append(reinterpret_cast<const char*>(identity.data()),identity.size());
 put(payload,session_bytes.size(),4);payload+=session_bytes;
 put(payload,s.last_sequence,8);put(payload,s.random_index.has_value(),1);put(payload,s.random_index.value_or(0),1);
 for(auto byte:s.random_memory.bytes)put(payload,byte,1);
 for(bool known:s.random_memory.known)put(payload,known,1);
 put(payload,static_cast<unsigned>(s.mode),1);put(payload,s.demo_rng,4);put(payload,static_cast<unsigned>(s.pass_stage),1);
 put(payload,s.pass_target.has_value(),1);if(s.pass_target)for(auto n:{s.pass_target->recipient,s.pass_target->destination,s.pass_target->counter,s.pass_target->distance})put(payload,n,1);
 put(payload,s.ball_fraction.has_value(),1);if(s.ball_fraction){put(payload,s.ball_fraction->x,1);put(payload,s.ball_fraction->y,1);}
 put(payload,s.pass_trajectory.has_value(),1);if(s.pass_trajectory){const auto& t=*s.pass_trajectory;for(auto n:{t.x,t.y,t.vx,t.vy})put(payload,n,2);put(payload,t.direction,1);put(payload,t.flags,1);}
 put(payload,s.pass_cell.has_value(),1);if(s.pass_cell)put(payload,*s.pass_cell,1);
 put(payload,s.defense_menu.has_value(),1);if(s.defense_menu){const auto& m=*s.defense_menu;put(payload,static_cast<unsigned>(m.stage),1);put(payload,m.poll.cursor,1);put(payload,m.poll.flash_counter,1);for(auto n:m.poll.defense.actions)put(payload,n,1);for(auto n:m.poll.defense.subtypes)put(payload,n,1);put(payload,m.poll.defense.blink,1);put(payload,m.poll.defense.pressed,1);put(payload,m.attack_cost.has_value(),1);if(m.attack_cost)put(payload,*m.attack_cost,2);put(payload,m.ai_pass_target.has_value(),1);if(m.ai_pass_target){put(payload,m.ai_pass_target->recipient,1);put(payload,m.ai_pass_target->cell,1);}put(payload,m.ai_pass_distance.has_value(),1);if(m.ai_pass_distance)put(payload,*m.ai_pass_distance,1);put(payload,m.defender_count,1);put(payload,m.ai_trajectory.has_value(),1);if(m.ai_trajectory){const auto& t=*m.ai_trajectory;for(auto n:{t.x,t.y,t.vx,t.vy})put(payload,n,2);put(payload,t.direction,1);put(payload,t.flags,1);}put(payload,m.ai_ball_cell.has_value(),1);if(m.ai_ball_cell)put(payload,*m.ai_ball_cell,1);}
 put(payload,s.target_chooser.has_value(),1);if(s.target_chooser)put(payload,s.target_chooser->index,1);
 put(payload,s.flight_defenders.size(),1);for(const auto id:s.flight_defenders)put(payload,id,1);
 put(payload,s.processed_flight_defenders.size(),1);for(const auto id:s.processed_flight_defenders)put(payload,id,1);
 put(payload,s.retained_defense_action.has_value(),1);if(s.retained_defense_action)put(payload,*s.retained_defense_action,1);
 put(payload,s.home_keeper_y.has_value(),1);if(s.home_keeper_y)put(payload,*s.home_keeper_y,1);
 put(payload,s.keeper_outlet_recipient.has_value(),1);if(s.keeper_outlet_recipient)put(payload,*s.keeper_outlet_recipient,1);
 put(payload,s.action5_projection.has_value(),1);if(s.action5_projection){put(payload,s.action5_projection->direction,1);put(payload,s.action5_projection->x_fraction,1);put(payload,s.action5_projection->y_fraction,1);}
 put(payload,s.home_keeper_y_tracked,1);
 const bool has_runner=s.defense_menu && s.defense_menu->one_two_runner;
 const bool explicit_random=s.random_values_known || s.native_away_keeper_y.has_value();
 if(explicit_random)put(payload,has_runner,1);
 if(has_runner)put(payload,*s.defense_menu->one_two_runner,1);
 if(explicit_random)put(payload,s.random_values_known,1);
 if(s.native_away_keeper_y)put(payload,*s.native_away_keeper_y,1);
 if(payload.size()>max_payload)throw std::invalid_argument("Match save is too large");
 std::string header(magic,sizeof(magic)-1);put(header,s.native_away_keeper_y ? native_keeper_version :
  (s.random_values_known ? current_version : (has_runner ? 19 : 18)),1);put(header,payload.size(),4);put(header,checksum(payload),4);
 output.write(header.data(),header.size());output.write(payload.data(),payload.size());
 if(!output)throw std::invalid_argument("Unable to write match save");
}
MatchRuntimeState load_match_save(std::istream& input,const MatchContentIdentity& identity) {
 validate_identity(identity);
 std::string header(sizeof(magic)+8,'\0');input.read(&header[0],header.size());
 if(input.gcount()!=static_cast<std::streamsize>(header.size()) || header.compare(0,sizeof(magic)-1,magic,sizeof(magic)-1))
  throw std::invalid_argument("Unsupported or truncated match save");
 Reader head{header,sizeof(magic)-1};const auto version=head.get(1);if(version<1 || version>native_keeper_version)throw std::invalid_argument("Unsupported match save version");
 auto size=head.get(4);auto expected=head.get(4);
 if(size>max_payload)throw std::invalid_argument("Match save is too large");
 std::string payload(size,'\0');input.read(payload.data(),size);
 if(input.gcount()!=static_cast<std::streamsize>(size) || input.peek()!=std::char_traits<char>::eof() || checksum(payload)!=expected)
  throw std::invalid_argument("Corrupt or truncated match save");
 Reader r{payload};for(auto n:identity)if(r.get(1)!=n)throw std::invalid_argument("Match save content identity mismatch");
 auto session_size=r.get(4);if(session_size>payload.size()-r.pos)throw std::invalid_argument("Truncated match session");
 std::istringstream session(payload.substr(r.pos,session_size),std::ios::in|std::ios::binary);r.pos+=session_size;
 MatchRuntimeState s{};s.session=load_phase_session(session);
 if(session.peek()!=std::char_traits<char>::eof())throw std::invalid_argument("Unexpected match session data");
 s.last_sequence=r.get(8);const bool random_index=r.flag();auto index=r.get(1);if(random_index)s.random_index=static_cast<std::uint8_t>(index);else if(index)throw std::invalid_argument("Invalid absent random index");
 for(auto& byte:s.random_memory.bytes)byte=static_cast<std::uint8_t>(r.get(1));
 for(auto& known:s.random_memory.known)known=r.flag();
 s.mode=static_cast<MatchTimingMode>(r.get(1));s.demo_rng=static_cast<std::uint32_t>(r.get(4));s.pass_stage=static_cast<MatchPassStage>(r.get(1));
 const auto u8=[&]{return static_cast<std::uint8_t>(r.get(1));};
 const auto u16=[&]{return static_cast<std::uint16_t>(r.get(2));};
 if(r.flag()){MatchPassTarget t{};t.recipient=u8();t.destination=u8();t.counter=u8();t.distance=u8();s.pass_target=t;}
 if(r.flag()){MatchBallFraction f{};f.x=u8();f.y=u8();s.ball_fraction=f;}
 if(r.flag()){BallTrajectoryContext t{};t.x=u16();t.y=u16();t.vx=u16();t.vy=u16();t.direction=u8();t.flags=u8();s.pass_trajectory=t;}
 if(r.flag())s.pass_cell=u8();
 if(version>=2 && r.flag()){MatchDefenseMenu m{};m.stage=static_cast<MatchDefenseStage>(r.get(1));m.poll.cursor=u8();m.poll.flash_counter=u8();for(auto& n:m.poll.defense.actions)n=u8();for(auto& n:m.poll.defense.subtypes)n=u8();m.poll.defense.blink=u8();m.poll.defense.pressed=u8();if(version>=4 && r.flag())m.attack_cost=u16();if(version>=6 && r.flag()){MatchAiPassTarget t{};t.recipient=u8();t.cell=u8();m.ai_pass_target=t;}if(version>=8 && r.flag())m.ai_pass_distance=u8();if(version>=9){m.defender_count=u8();if(r.flag()){BallTrajectoryContext t{};t.x=u16();t.y=u16();t.vx=u16();t.vy=u16();t.direction=u8();t.flags=u8();m.ai_trajectory=t;}if(r.flag())m.ai_ball_cell=u8();}else m.defender_count=s.session.current.field.selected_defenders;s.defense_menu=m;}
 if(version<3 && s.defense_menu && s.defense_menu->stage==MatchDefenseStage::ai_chosen)throw std::invalid_argument("Unsupported saved defense stage");
 if(version<4 && s.defense_menu && s.defense_menu->stage==MatchDefenseStage::attack_prepared)throw std::invalid_argument("Unsupported saved attack stage");
 if(version<5 && s.defense_menu && static_cast<unsigned>(s.defense_menu->stage)>static_cast<unsigned>(MatchDefenseStage::attack_prepared))throw std::invalid_argument("Unsupported saved clock stage");
 if(version<7 && s.defense_menu && static_cast<unsigned>(s.defense_menu->stage)>static_cast<unsigned>(MatchDefenseStage::dispatch_pending))throw std::invalid_argument("Unsupported saved opponent pass stage");
 if(version<8 && s.defense_menu && static_cast<unsigned>(s.defense_menu->stage)>static_cast<unsigned>(MatchDefenseStage::ai_pass_handoff))throw std::invalid_argument("Unsupported saved opponent target stage");
 if(version<9 && s.defense_menu && static_cast<unsigned>(s.defense_menu->stage)>static_cast<unsigned>(MatchDefenseStage::ai_pass_target_ready))throw std::invalid_argument("Unsupported saved opponent flight stage");
 if(version<10 && s.defense_menu && static_cast<unsigned>(s.defense_menu->stage)>static_cast<unsigned>(MatchDefenseStage::ai_flight_ready))throw std::invalid_argument("Unsupported saved opponent flight progression");
 if(version>=11 && r.flag())s.target_chooser=MatchTargetChooser{static_cast<std::uint8_t>(r.get(1))};
 if(version>=12){const auto count=r.get(1);if(count>5)throw std::invalid_argument("Invalid flight defender count");for(unsigned i=0;i<count;++i)s.flight_defenders.push_back(static_cast<std::uint8_t>(r.get(1)));}
 if(version>=13){const auto count=r.get(1);if(count>5)throw std::invalid_argument("Invalid processed flight defender count");for(unsigned i=0;i<count;++i)s.processed_flight_defenders.push_back(static_cast<std::uint8_t>(r.get(1)));}
 if(version>=14 && r.flag())s.retained_defense_action=static_cast<std::uint8_t>(r.get(1));
 if(version>=15 && r.flag())s.home_keeper_y=static_cast<std::uint8_t>(r.get(1));
 if(version>=16 && r.flag())s.keeper_outlet_recipient=static_cast<std::uint8_t>(r.get(1));
 if(version>=17 && r.flag())s.action5_projection=MatchAction5Projection{static_cast<std::uint8_t>(r.get(1)),static_cast<std::uint8_t>(r.get(1)),static_cast<std::uint8_t>(r.get(1))};
 if(version>=18)s.home_keeper_y_tracked=r.flag();
 if(version==19 || (version>=20 && r.flag())) {
  if(!s.defense_menu)throw std::invalid_argument("Saved one-two is missing its pass state");
  s.defense_menu->one_two_runner=static_cast<std::uint8_t>(r.get(1));
 }
 if(version>=20)s.random_values_known=r.flag();
 if(version>=native_keeper_version)s.native_away_keeper_y=static_cast<std::uint8_t>(r.get(1));
 if(r.pos!=payload.size())throw std::invalid_argument("Unexpected match save data");
 validate_runtime(s);return s;
}
}
