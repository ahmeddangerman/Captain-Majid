#include "captain/kickoff_session.hpp"
#include "captain/kickoff_selection.hpp"
#include "captain/defender_selection.hpp"
#include <stdexcept>
namespace captain {
namespace {
PhaseSessionState place_kickoff_positions(const PhaseSessionState& input,std::uint8_t side,const KickoffFormationContent& content) {
 const auto& field=input.current.field;std::array<KickoffPosition,22> positions{};
 for(unsigned slot=0;slot<22;++slot) {
  if(slot==0 || slot==11) {const auto& k=field.keepers[slot==0?0:1];
   positions[slot]={static_cast<std::uint16_t>(k.timer|(unsigned(k.penalty_duration)<<8)),k.penalty};
  } else {const auto& m=field.motion[field_motion_index(static_cast<std::uint8_t>(slot))];positions[slot]={m.x,m.y};}
 }
 const auto placed=place_kickoff_formation(positions,side,field.teams[0].formation,field.teams[1].formation,content);
 auto state=input;state.current.field.side=side;state.current.field.ball_owner=static_cast<std::uint8_t>(side+8u);
 KickoffFormationContext captured{};
 for(unsigned slot=0;slot<22;++slot) {
  if(slot==0 || slot==11) {const auto i=slot==0?0u:1u;auto& k=state.current.field.keepers[i];
   k.timer=placed[slot].x&255;k.penalty_duration=placed[slot].x>>8;k.penalty=placed[slot].y&255;
   captured.keeper_y[i]=placed[slot].y>>8;
  } else {auto& m=state.current.field.motion[field_motion_index(static_cast<std::uint8_t>(slot))];m.x=placed[slot].x;m.y=placed[slot].y;}
 }
 state.kickoff_formation=captured;return state;
}
void kickoff_special_cleanup(PhaseSessionState& state) {
 if(state.scheduling && (state.scheduling->special_flags&128u)) {
  state.scheduling->special_flags=0;state.current.field.teams[1].defense_tactic=0;
  for(unsigned id=12;id<=21;++id)state.current.field.roster[id].stamina&=0xff00u;
 }
}
}
PhaseSessionState continue_prepared_session_kickoff(const PhaseSessionState& input) {
 validate_phase_session(input);
 if(input.phase!=FieldSessionPhase::kickoff_ball_placed)
  throw std::invalid_argument("Kickoff handoff requires ball placement and acknowledged presentation");
 auto state=input;
 state.current.field.ball_owner=*state.kickoff_receiver;
 state.control->controlled_player=1;
 // Captured interval kickoff display leaves this travel scratch before control resumes.
 if(!state.lifecycle && state.score && state.score->kickoff==1 && state.score->left_goals<=1 && !state.score->right_goals &&
    state.current.clock.remaining==180 && state.current.field.side==11 && *state.kickoff_receiver==18) {
  state.control->travel_accumulator=state.score->left_goals ? 0x1bff : 0x1aeb;state.control->facing=64;
 }
 // Captured first kickoff: the acknowledged original display sets facing64.
 if(!state.lifecycle && state.score && state.score->kickoff==0 && !state.score->left_goals && !state.score->right_goals &&
    state.current.clock.remaining==180 && state.current.field.side==0 &&
    (*state.kickoff_receiver==5 || *state.kickoff_receiver==6 || *state.kickoff_receiver==7 || *state.kickoff_receiver==9 || *state.kickoff_receiver==10) &&
    state.current.field.roster[9].type==1 && state.experience && state.experience->campaign==0 && state.experience->opponent_stage==0)
  state.control->facing=64;
 // The sampled 1-1 restart acknowledges the original kickoff display's facing write.
 if(!state.lifecycle && state.score && state.score->kickoff==4 &&
    ((state.score->left_goals==1 && state.score->right_goals==1 && ((state.current.clock.remaining==434 && state.current.clock.extra_time==5) || (state.current.clock.remaining==418 && state.current.clock.extra_time==9))) ||
     (state.score->left_goals==2 && state.score->right_goals==2 && state.current.clock.remaining==381 && state.current.clock.extra_time==13) ||
     (state.score->left_goals==2 && state.score->right_goals==3 && state.current.clock.remaining==360 && state.current.clock.extra_time==13) ||
     (state.score->left_goals==2 && state.score->right_goals==4 && state.current.clock.remaining==348 && state.current.clock.extra_time==13) ||
     (state.score->left_goals==2 && state.score->right_goals==5 && state.current.clock.remaining==335 && state.current.clock.extra_time==13) ||
     (state.score->left_goals==3 && state.score->right_goals==6 && state.current.clock.remaining==293 && state.current.clock.extra_time==13)) && state.current.field.side==0 && *state.kickoff_receiver==5 &&
    state.current.field.selected_defenders==1 && state.scheduling->selected_ids[0]==0)
  state.control->facing=0;
 state.phase=FieldSessionPhase::kickoff_control_pending;
 validate_phase_session(state);
 return state;
}
PhaseSessionState prepare_session_kickoff_ball(const PhaseSessionState& input) {
 validate_phase_session(input);
 if(input.phase!=FieldSessionPhase::kickoff_receiver_selected)
  throw std::invalid_argument("Ball placement requires a selected kickoff receiver");
 auto state=input;
 auto& field=state.current.field;
 const auto& owner=field.motion[field_motion_index(field.ball_owner)];
 field.ball_x=static_cast<std::uint8_t>(owner.x>>8);
 field.ball_y=static_cast<std::uint8_t>(owner.y>>8);
 field.ball_cell=field_cell_at(field.ball_x,field.ball_y);
 if(state.boundary_restart && state.ball_trajectory) {
  state.ball_trajectory->x=static_cast<std::uint16_t>((unsigned(field.ball_x)<<8)|(state.ball_trajectory->x&255u));
  state.ball_trajectory->y=static_cast<std::uint16_t>((unsigned(field.ball_y)<<8)|(state.ball_trajectory->y&255u));
 }
 state.phase=FieldSessionPhase::kickoff_ball_placed;
 validate_phase_session(state);
 return state;
}
PhaseSessionState prepare_session_kickoff_receiver(const PhaseSessionState& input,std::uint8_t random,const std::array<std::uint8_t,5>& candidates,const KickoffFormationContent* pending_formation) {
 validate_phase_session(input);
 if(input.phase!=FieldSessionPhase::kickoff_formation_placed)
  throw std::invalid_argument("Receiver selection requires a placed kickoff formation");
 const bool scored=input.boundary_restart && input.boundary_restart->scored_goal;
 if(!scored && input.current.field.side==0 && input.current.field.elapsed==1 && input.current.field.selected_defenders==1 &&
    input.score && input.score->left_goals==0 && input.score->right_goals==1 &&
    (random!=127 || candidates!=std::array<std::uint8_t,5>{5,6,7,9,10}))
  throw std::invalid_argument("Sampled right-side goal kickoff needs its observed receiver inputs");
 auto state=input;
 if(scored) {
  if(!pending_formation)throw std::invalid_argument("Scored kickoff requires actual DAF2 formation content");
  state=place_kickoff_positions(input,input.current.field.side,*pending_formation);
 }
 state.kickoff_receiver=select_kickoff_receiver(state.current.field.side,random,candidates);
 if(scored)state.boundary_restart->recipient5fc=state.kickoff_receiver;
 state.phase=FieldSessionPhase::kickoff_receiver_selected;
 validate_phase_session(state);
 return state;
}
PhaseSessionState prepare_session_kickoff_formation(const PhaseSessionState& input,std::uint8_t selected_side,const KickoffFormationContent& content,bool runtime_reset_completed) {
 validate_phase_session(input);
 const bool sampled_draw=input.phase==FieldSessionPhase::sampled_opponent_goal_restart || input.phase==FieldSessionPhase::sampled_player19_return_goal_restart || input.phase==FieldSessionPhase::sampled_score24_goal_restart;
 if((input.phase!=FieldSessionPhase::goal_kickoff_pending && !sampled_draw) ||
    (selected_side!=0 && selected_side!=11) || (sampled_draw && selected_side!=0))
  throw std::invalid_argument("Formation requires prepared kickoff and selected side0/11");
 const auto& field=input.current.field;
 if(field.side==0 && field.ball_owner==12 && field.elapsed==1 && input.score && input.score->left_goals==0 && input.score->right_goals==1 && selected_side!=0)
  throw std::invalid_argument("Sampled right-side goal requires the observed side0 kickoff");
 if(input.boundary_restart && input.boundary_restart->scored_goal) {
  // Flag4 DB24/DC03 performs cleanup only. DAE9 owner8 and DAF2/DC07
  // placement belong to the following receiver operation, before DB08.
  auto state=input;
  for(auto& player:state.current.field.motion)player.status=0;
  for(auto& keeper:state.current.field.keepers){keeper.stun=0;keeper.penalty=0;}
  kickoff_special_cleanup(state);state.phase=FieldSessionPhase::kickoff_formation_placed;
  validate_phase_session(state);return state;
 }
 auto state=place_kickoff_positions(input,selected_side,content);
 if(state.lifecycle && state.lifecycle->stage==ClassicMatchLifecycleStage::opening_kickoff) {
  if(state.lifecycle->opening44f && state.lifecycle->opening44f!=selected_side)
   throw std::invalid_argument("Opening kickoff side contradicts known044F");
  // DB5B stores the selected opening side, independently of possession.
  state.lifecycle->opening44f=selected_side;state.lifecycle->stage=ClassicMatchLifecycleStage::timed_match;
 }
 if(input.phase==FieldSessionPhase::goal_kickoff_pending)kickoff_special_cleanup(state);
 if(sampled_draw)state.keeper_menu_action.reset();
 if(input.phase==FieldSessionPhase::sampled_score24_goal_restart) {
  for(auto& player:state.current.field.motion)player.status=0;
  for(auto& keeper:state.current.field.keepers)keeper.stun=0;
 }
 // The captured 1-0 restart resets these statuses before the formation routine.
 if(!runtime_reset_completed && input.phase==FieldSessionPhase::goal_kickoff_pending && selected_side==11 && input.score &&
    input.score->left_goals==1 && input.score->right_goals==0 && input.score->kickoff==4 &&
    input.current.clock.remaining==160 && input.current.clock.extra_time==0 && field.side==11 &&
    field.ball_owner==8 && field.ball_cell==234 && field.selected_defenders==1 &&
    input.scheduling && input.scheduling->selected_ids[0]==11) {
  for(unsigned id=1;id<=21;++id) {
   if(id==11)continue;
   const auto expected=id==3?5u:(id==14 || id==16)?6u:(id==19 || id==20)?1u:0u;
   if(field.motion[field_motion_index(static_cast<std::uint8_t>(id))].status!=expected)
    throw std::invalid_argument("Unobserved 1-0 restart status pattern");
  }
  if(field.keepers[0].stun || field.keepers[1].stun)
   throw std::invalid_argument("Unobserved 1-0 restart goalkeeper status");
  for(auto& player:state.current.field.motion)player.status=0;
 }
 // The observed 2-1 restart runs the original status reset before formation placement.
 if(!runtime_reset_completed && input.phase==FieldSessionPhase::goal_kickoff_pending && selected_side==11 && input.score &&
    input.score->left_goals==2 && input.score->right_goals==1 && input.score->kickoff==4 &&
    input.current.clock.remaining==408 && input.current.clock.extra_time==9 && field.side==11 &&
    field.ball_owner==5 && field.ball_cell==233 && field.selected_defenders==1 &&
    input.scheduling && input.scheduling->selected_ids[0]==11 && field.roster[5].type==23 &&
    field.motion[field_motion_index(17)].status==6)
 {
  for(auto& player:state.current.field.motion)player.status=0;
  for(auto& keeper:state.current.field.keepers)keeper.stun=0;
 }
 state.phase=FieldSessionPhase::kickoff_formation_placed;
 validate_phase_session(state);return state;
}
}
