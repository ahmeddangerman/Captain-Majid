#include "captain/boundary_restart_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/ball_flight_session.hpp"
#include "captain/restart_options.hpp"
#include "captain/pass_target.hpp"
#include "captain/general_pass_session.hpp"
#include "captain/goal_foul_session.hpp"
#include "captain/foul_wall_session.hpp"
#include "captain/special_move_phase.hpp"
#include <algorithm>
#include <stdexcept>

namespace captain {
namespace {
void synchronize_restart_ball_position(PhaseSessionState& s) {
 if(!s.ball_trajectory)return;
 auto& t=*s.ball_trajectory;const auto& f=s.current.field;
 t.x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|(t.x&255u));
 t.y=static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|(t.y&255u));
}
void apply_active_added_time_control(PhaseSessionState& s,std::vector<ControlPresentationRequest>& presentation,
 const char* legacy_error) {
 if(!(s.current.clock.script_flags&128u))return;
 if(!s.lifecycle)throw std::invalid_argument(legacy_error);
 if(!s.control || !s.experience)throw std::invalid_argument("Added-time active-control requires control and XP owners");
 presentation.push_back({ControlPresentationKind::script,30});
 presentation.push_back({ControlPresentationKind::field_map,0});
 if(s.current.field.side==0)presentation.push_back({ControlPresentationKind::display,48});
 else {
  presentation.push_back({ControlPresentationKind::display,49});
  presentation.push_back({ControlPresentationKind::display,50});
 }
 s.current.clock.script_flags=128;s.current.clock.ball_mode=128;
 s.control->travel_accumulator=0;s.control->display_parameter=2;s.control->motion_requested=0;
 s.experience->totals[10]=static_cast<std::uint16_t>((s.experience->totals[10]&255u)|256u);
}
std::uint8_t actual_restart_recipient(const PhaseSessionState& s) {
 if(s.boundary_restart->recipient5fc)return *s.boundary_restart->recipient5fc;
 if(s.area_ai_target)return s.area_ai_target->recipient;
 throw std::invalid_argument("Restart confirmation requires the actual retained05FC byte");
}
// ROM $9C0F saves WRAM $05FC->$0626 before formation confirmation/editor and $DD02 shots keep it idle.
// Live matches entering a boundary restart after an open-play shot leave both optional adapters unset,
// matching physical RAM $05FC == 0 until a pass target or editor selection overwrites it.
std::uint8_t retained_restart_recipient(const PhaseSessionState& s) {
 if(s.boundary_restart->recipient5fc)return *s.boundary_restart->recipient5fc;
 if(s.area_ai_target)return s.area_ai_target->recipient;
 return 0;
}
void require_ordinary_restart_shot(const PhaseSessionState& s,const ShotContent& content) {
 const auto type=s.current.field.roster[s.current.field.ball_owner].type;
 if(s.recovery->ball_variant || !content.ai_field_choice || !content.ai_field_choice->no_variant_zero_shot_options ||
    type>=content.ai_field_choice->no_variant_zero_shot_options->size() ||
    (*content.ai_field_choice->no_variant_zero_shot_options)[type]!=1)
  throw std::invalid_argument("Restart shot requires its positively empty actual variant0 special-option filter");
}
void require_ordinary_restart_pass(const PhaseSessionState& s,const ShotContent& content) {
 const auto type=s.current.field.roster[s.current.field.ball_owner].type;
 if(!content.ai_field_choice || !content.ai_field_choice->empty_pass_options ||
    type>=content.ai_field_choice->empty_pass_options->size() || (*content.ai_field_choice->empty_pass_options)[type]!=1)
  throw std::invalid_argument("Restart pass special-option pointer is missing or nonempty");
}
void select_corner_taker(BoundaryRestartAdvance& out,const BoundaryRestartObservation& observation,const ShotContent& content) {
 auto& s=out.state;auto& f=s.current.field;
 if(!content.boundary_restart)throw std::invalid_argument("Corner taker requires its owning original content");
 s.action->cursor=static_cast<std::uint8_t>((f.ball_y&128u)?7:6);
 if(f.side==0) {
  f.ball_owner=1;s.phase=FieldSessionPhase::restart_taker_poll;
  out.presentation.push_back({ControlPresentationKind::display,27});
 } else {
  if(!observation.random_values)throw std::invalid_argument("Corner selector9 requires actual current E2/E3");
  const auto chosen=choose_boundary_corner(s.action->cursor,f.random_first,*content.boundary_restart);
  s.action->cursor=chosen.formation;f.ball_owner=chosen.taker;
  s.recovery->attack_subtype=0;
  if(chosen.candidate==1) {
   if(content.special_moves) {
    const auto options=session_special_move_options(s,f.ball_owner,SpecialMoveNamespace::field_attack,0,content);
    s.recovery->attack_subtype=options.empty()?std::uint8_t{0}:options.front();
   } else require_ordinary_restart_shot(s,content);
   s.action->action=0;
  }
  else {
   if(!content.ai_area_choice || chosen.recipient_row>=content.ai_area_choice->recipient_rows.size())
    throw std::invalid_argument("Corner selector9 requires its genuine owning recipient row");
   const auto recipient=select_boundary_corner_recipient(content.ai_area_choice->recipient_rows[chosen.recipient_row],
    f.ball_owner,f.random_first,f.random_second);
   const auto receiver=current_pass_receiver_position(f,recipient);
   s.boundary_restart->recipient5fc=recipient;
   s.area_ai_target=PhaseSessionState::AreaAiTarget{recipient,receiver.cell,0};s.action->action=1;
  }
  s.phase=FieldSessionPhase::restart_formation_ready;
 }
}
void place_restart_formation_and_confirm(BoundaryRestartAdvance& out,const ShotContent& content) {
 auto& s=out.state;auto& f=s.current.field;
 const auto selection=s.boundary_restart->caller==BoundaryRestartCaller::corner?s.action->cursor:
  s.boundary_restart->foul_formation.value_or(255);
 const bool extended=(selection==8 || selection==9);
 if(!content.restart_formations ||
    (selection>=8 && !(extended && content.restart_formations->extended_corner_cells && content.restart_formations->extended_corner_taker_cells)))
  throw std::invalid_argument("Corner formation requires its actual supported original row");
 const auto& row=extended ? (*content.restart_formations->extended_corner_cells)[selection-8] : content.restart_formations->cells[selection];
 if(row[0]!=255 || row[11]!=255)
  throw std::invalid_argument("Corner formation requires actual preserved keeper coordinates");
 std::array<KickoffPosition,22> positions{};
 for(std::uint8_t id=1;id<22;++id)if(id!=11) {
  const auto& p=f.motion[field_motion_index(id)];positions[id]={p.x,p.y};
 }
 const auto placed=place_restart_formation(positions,f.side,f.ball_owner,selection,*content.restart_formations);
 for(std::uint8_t id=1;id<22;++id)if(id!=11) {
  auto& p=f.motion[field_motion_index(id)];p.x=placed[id].x;p.y=placed[id].y;
 }
 const auto& taker=f.motion[field_motion_index(f.ball_owner)];f.ball_x=static_cast<std::uint8_t>(taker.x>>8);
 f.ball_y=static_cast<std::uint8_t>(taker.y>>8);f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
 synchronize_restart_ball_position(s);
 if(s.boundary_restart->caller==BoundaryRestartCaller::goal_foul) {
  if(!content.action_menu)throw std::invalid_argument("Goal foul requires its owning route5 menu content");
  s.recovery->attack_subtype=0;s.recovery->ball_variant=0;
  if(s.area_contact)s.area_contact->defense_subtype=0;
  s.action->menu_route=5;s.action->auxiliary=0;s.action->cursor=0;
  s.phase=FieldSessionPhase::restart_goal_foul_choice;
  if(!f.side) {
   out.presentation.push_back({ControlPresentationKind::display,content.action_menu->backgrounds[5]});
   out.presentation.push_back({ControlPresentationKind::display,content.action_menu->titles[5]});
  } else {
   if(!content.goal_foul_menu)throw std::invalid_argument("Goal foul keeper menu requires its distinct owning presentation content");
   out.presentation.push_back({ControlPresentationKind::display,content.goal_foul_menu->away_background});
   out.presentation.push_back({ControlPresentationKind::display,content.goal_foul_menu->away_title});
  }
  return;
 }
 const auto recipient=retained_restart_recipient(s);s.boundary_restart->recipient5fc=recipient;
 s.boundary_restart->raw626=recipient;s.boundary_restart->cursor624=static_cast<std::uint8_t>(0);
 s.phase=FieldSessionPhase::restart_formation_confirm;
 out.presentation.push_back({ControlPresentationKind::display,40});
}
void open_corner_action(BoundaryRestartAdvance& out,const ShotContent& content) {
 auto& s=out.state;
 if(s.current.field.side==11){s.phase=FieldSessionPhase::restart_attack_prepare;return;}
 if(!content.action_menu)throw std::invalid_argument("Home corner action menu requires actual route4 content");
 s.action->menu_route=4;s.action->auxiliary=0;s.action->cursor=0;s.current.clock.ball_mode=0;
 s.phase=FieldSessionPhase::restart_action_poll;
 out.presentation.push_back({ControlPresentationKind::display,content.action_menu->backgrounds[4]});
 out.presentation.push_back({ControlPresentationKind::display,content.action_menu->titles[4]});
}
void open_foul_style(BoundaryRestartAdvance& out,std::uint8_t initial) {
 auto& s=out.state;s.area_sequence_result=initial;s.phase=FieldSessionPhase::restart_foul_style_poll;
 out.presentation.push_back({ControlPresentationKind::display,static_cast<std::uint8_t>(initial+40u)});
 if(!s.current.field.side)out.presentation.push_back({ControlPresentationKind::display,3});
}
void finish_restart_confirmation(BoundaryRestartAdvance& out,const ShotContent& content,bool cancelled) {
 auto& s=out.state;const auto recipient=*s.boundary_restart->raw626;
 s.boundary_restart->recipient5fc=recipient;if(s.area_ai_target)s.area_ai_target->recipient=recipient;
 if(s.boundary_restart->caller==BoundaryRestartCaller::field_foul) {
  if(cancelled){s.current.field.ball_owner=s.current.field.side?20:1;
   s.phase=s.current.field.side?FieldSessionPhase::restart_formation_ready:FieldSessionPhase::restart_taker_poll;}
  else if(s.current.field.side)open_foul_style(out,3);
  else open_corner_action(out,content);
 } else if(cancelled && s.current.field.side==0) {s.current.field.ball_owner=1;s.phase=FieldSessionPhase::restart_taker_poll;}
 else open_corner_action(out,content);
}
std::uint8_t random_regional_foul_recipient(std::uint8_t owner,std::uint8_t first,std::uint8_t second) {
 auto value=(unsigned(first)+second)&15u;if(value>=10)value-=10;
 auto recipient=value+12u;
 // CMP#31 supplied carry0 on entry; the helper's CMPowner supplies carry1
 // to its later ADC#1, so an owner match skips by two.
 if(recipient==owner){recipient+=2u;if(recipient>=22)recipient=12;}
 return static_cast<std::uint8_t>(recipient);
}
std::uint8_t move_restart_editor_cursor(std::uint8_t cursor,std::uint8_t pressed) {
 const auto directions=pressed&15u;if(!directions)return cursor;
 unsigned direction=0;while(direction<3u && !(directions&(1u<<direction)))++direction;
 constexpr std::array<unsigned,4> deltas{12,244,1,255};
 if(direction>=deltas.size())return cursor;
 const auto proposed=static_cast<std::uint8_t>(unsigned(cursor)+deltas[direction]);
 return proposed<240?proposed:cursor;
}
void scan_restart_editor_player(BoundaryRestartAdvance& out) {
 auto& s=out.state;const auto& f=s.current.field;std::uint8_t chosen=255;
 for(std::uint8_t id=1;id<=10;++id) {
  if(id==f.ball_owner)continue;const auto& p=f.motion[field_motion_index(id)];
  if(field_cell_at(static_cast<std::uint8_t>(p.x>>8),static_cast<std::uint8_t>(p.y>>8))==s.boundary_restart->cursor624){chosen=id;break;}
 }
 s.boundary_restart->recipient5fc=chosen;if(s.area_ai_target)s.area_ai_target->recipient=chosen;
 out.presentation.push_back({ControlPresentationKind::display,static_cast<std::uint8_t>(chosen==255?28:29)});
}
void position_restart_editor_player(PhaseSessionState& s) {
 const auto cell=*s.boundary_restart->cursor624;const auto id=*s.boundary_restart->recipient5fc;
 if(id<1 || id>10 || id==s.current.field.ball_owner)
  throw std::invalid_argument("Restart editor requires its selected actual home field player");
 auto& p=s.current.field.motion[field_motion_index(id)];
 p.x=static_cast<std::uint16_t>(((52u+8u*(cell/12u))<<8)|(p.x&255u));
 p.y=static_cast<std::uint16_t>(((84u+8u*(cell%12u))<<8)|(p.y&255u));
}
void set_throw_recipient(PhaseSessionState& state,std::uint8_t recipient) {
 state.boundary_restart->recipient5fc=recipient;
 if(state.area_ai_target)state.area_ai_target->recipient=recipient;
}
std::uint8_t highlighted_throw_recipient(const PhaseSessionState& state) {
 const auto& candidates=*state.boundary_restart->target_candidates;const auto index=state.area_special_cursor;
 if(index>=4 || !(candidates.known_mask&(1u<<index)))
  throw std::invalid_argument("Throw chooser requires the actual retained candidate byte it reads");
 return candidates.ids[index];
}
void scan_throw_candidates(PhaseSessionState& state) {
 const auto& f=state.current.field;std::array<std::array<std::uint8_t,2>,22> positions{};
 for(unsigned id=1;id<22;++id) {if(id==11)continue;const auto& player=f.motion[field_motion_index(static_cast<std::uint8_t>(id))];
  positions[id]={{static_cast<std::uint8_t>(player.x>>8),static_cast<std::uint8_t>(player.y>>8)}};}
 const auto selected=select_ordinary_pass_candidates(f.ball_owner,*state.boundary_restart->cursor624,positions);
 BoundaryRestartTargetCandidates candidates{};candidates.known_mask=0;
 if(state.boundary_restart->target_candidates)candidates=*state.boundary_restart->target_candidates;
 candidates.count=selected.count;
 for(unsigned i=0;i<selected.count;++i){candidates.ids[i]=selected.ids[i];candidates.known_mask|=static_cast<std::uint8_t>(1u<<i);}
 state.boundary_restart->target_candidates=candidates;
 state.area_special_cursor=selected.allied_count;
 if(selected.allied_count==1)set_throw_recipient(state,selected.ids[0]);
}
void confirm_throw_target(BoundaryRestartAdvance& out,std::uint8_t recipient) {
 if(recipient!=255 && (!recipient || recipient==11 || recipient>21))
  throw std::invalid_argument("Throw selection requires an actual field recipient or free target");
 auto& s=out.state;set_throw_recipient(s,recipient);
 s.area_ai_target=PhaseSessionState::AreaAiTarget{recipient,*s.boundary_restart->cursor624,0};
 s.current.clock.ball_mode=0;
 if(s.boundary_restart->caller==BoundaryRestartCaller::field_foul) {
  if(s.boundary_restart->foul_formation)s.phase=FieldSessionPhase::restart_attack_prepare;
  else {s.action->action=1;s.recovery->attack_subtype=0;s.phase=FieldSessionPhase::restart_foul_attack_pending;
   out.presentation.push_back({ControlPresentationKind::script,24});}
 } else if(s.boundary_restart->caller==BoundaryRestartCaller::corner)s.phase=FieldSessionPhase::restart_attack_prepare;
 else {s.phase=FieldSessionPhase::restart_attack_ready;out.presentation.push_back({ControlPresentationKind::script,42});}
}
void prepare_restart_contact(BoundaryRestartAdvance& out,const ShotContent& content) {
 auto& s=out.state;auto& f=s.current.field;const auto id=s.scheduling->selected_ids[s.area_defender_cursor];
 const auto defense=static_cast<std::uint8_t>(s.saved_ball_flight_flag?2:0);
 if(!defense && (!content.flight || content.flight->defense_actions[0]!=0))
  throw std::invalid_argument("Restart shot requires its actual flag0 defense0 content");
 const auto& player=f.roster[id];
 s.boundary_restart->saved_variant44e=s.recovery->ball_variant;s.recovery->ball_variant=0;
 const auto prepared=prepare_profiled_field_defender({id,player.type,static_cast<std::uint8_t>(player.stamina),
  static_cast<std::uint8_t>(player.stamina>>8),player.level},content.field_players,defense,0,0,content.defense);
 if(prepared.move_effect)throw std::invalid_argument("Restart flight ordinary defender has an unmodeled move effect");
 s.recovery->opposing_player=id;
 if(s.special_move_context) {
  auto& aliases=*s.special_move_context;
  aliases.defense_effect445=prepared.move_effect;aliases.defense_subtype43e=std::uint8_t{0};
  aliases.move_cost43f=prepared.stamina_cost;aliases.prepared_strength32=prepared.base_strength;
 } else s.action->move_effect=prepared.move_effect;
 s.area_contact=AreaContactContext{s.area_defender_cursor,defense,0,prepared.move_effect,prepared.base_strength,
  prepared.stamina_cost,0,0,0,255,false};
 s.phase=FieldSessionPhase::restart_contact_prepared;
 // Old snapshots retain their historical split adapter. Typed sessions use
 // C54B selector7 as a numeric operation, with no presentation script7.
 if(!s.special_move_context)out.presentation.push_back({ControlPresentationKind::script,7});
}
void compare_restart_contact(PhaseSessionState& s,const ShotContent& content) {
 PassFlightComparisonContent rule{};
 if(s.saved_ball_flight_flag)rule=general_pass_comparison_content(s.action->action,s.saved_ball_flight_flag,content);
 else {
  if(!content.flight || content.flight->defense_actions[0]!=0)
   throw std::invalid_argument("Restart shot comparison requires its actual flag0 content");
  rule={content.flight->variation[0][0],content.flight->variation[0][1],content.flight->eligibility[0],content.flight->thresholds[0]};
 }
 auto& c=*s.area_contact;const auto& f=s.current.field;
 const auto compared=compare_defender_contact({s.action->power,c.defender_power,f.random_first,f.random_second,
  rule.range,rule.offset,false,bool(rule.eligibility&128u),0,s.recovery->opposing_player,0,rule.thresholds});
 c.defender_power=compared.defender_power;c.strength=compared.strength;c.loss=compared.loss;
 c.score=compared.score;c.result=compared.result_code;c.defense_subtype=compared.subtype;
 s.area_sequence_result=compared.result_code;
 if(s.special_move_context) {
  s.special_move_context->prepared_strength32=compared.defender_power;
  s.special_move_context->defense_subtype43e=compared.subtype;
 }
 s.phase=FieldSessionPhase::restart_contact_compared;
}
void request_restart_contact_result(BoundaryRestartAdvance& out) {
 auto& s=out.state;
 s.recovery->ball_variant=*s.boundary_restart->saved_variant44e;s.boundary_restart->saved_variant44e.reset();
 s.phase=FieldSessionPhase::restart_contact_result;out.presentation.push_back({ControlPresentationKind::script,11});
}
GeneralPassComparison retained_restart_comparison(const PhaseSessionState& s) {
 const auto& c=*s.area_contact;GeneralPassComparison compared{};
 compared.defender=s.recovery->opposing_player;compared.defense_action=c.defense_action;
 compared.preparation.move_effect=c.effect;compared.preparation.base_strength=static_cast<std::uint8_t>(c.defender_power);
 compared.preparation.stamina_cost=c.cost;
 compared.contact.defender_power=c.defender_power;compared.contact.strength=c.strength;compared.contact.loss=c.loss;
 compared.contact.score=c.score;compared.contact.result_code=c.result;compared.contact.subtype=c.defense_subtype;
 compared.contact.incoming_power=s.action->power;return compared;
}
void apply_restart_contact_route(BoundaryRestartAdvance& out,GeneralPassContactAdvance result) {
 out.state=std::move(result.state);out.clock=result.clock;
 switch(result.route) {
 case GeneralPassContactRoute::next_defender:out.state.phase=FieldSessionPhase::restart_contact_next;break;
 case GeneralPassContactRoute::loop_complete:out.state.phase=FieldSessionPhase::restart_flight_arrival;break;
 case GeneralPassContactRoute::blocked_ball:out.state.phase=FieldSessionPhase::restart_ball_recovery;break;
 case GeneralPassContactRoute::intercepted:out.state.phase=FieldSessionPhase::restart_intercepted_control;break;
 case GeneralPassContactRoute::added_time:
  out.state.phase=FieldSessionPhase::restart_contact_added_time;
  out.presentation.push_back({ControlPresentationKind::display,67});break;
 case GeneralPassContactRoute::period_end:out.state.phase=FieldSessionPhase::period_end;break;
 }
}
void recover_restart_loose_ball(BoundaryRestartAdvance& out,const ShotContent& content,bool jitter_before_field=true) {
 auto& s=out.state;auto& f=s.current.field;
 if(!content.movement)throw std::invalid_argument("Restart loose-ball recovery requires actual field movement content");
 if(jitter_before_field) {
  // Actual9070 clears physical044C and player20 stamina LOW, retaining HIGH.
  if((s.recovery->special_owner_flags&128u) && f.ball_owner==20) {
   s.recovery->special_owner_flags=0;f.roster[20].stamina&=0xff00u;
  }
  const auto ball=jitter_loose_ball(f.ball_x,f.ball_y,f.random_first,f.random_second);
  f.ball_x=ball.x;f.ball_y=ball.y;s.recovery->x_jitter_control=ball.x_jitter_control;
  synchronize_restart_ball_position(s);if(s.ball_trajectory)s.ball_trajectory->direction=ball.x_jitter_control;
  if(!ball.inside_field) {
   auto boundary=s;boundary.boundary_restart.reset();boundary.phase=FieldSessionPhase::boundary_restart;
   BoundaryRestartObservation entry{};entry.caller_mode=std::uint8_t{0}; // Real8C8C..8C8E.
   out=begin_boundary_restart(boundary,entry,content);return;
  }
 }
 // Interior8CA4 returns BEFORE CF4F. C606 is still an owning field move.
 f=advance_field_phase(f,content.field_players,*content.movement).state;
 BallRecoveryInput choice{f.ball_x,f.ball_y,f.ball_owner,s.recovery->opposing_player,
  f.random_first,f.random_second,f.elapsed!=0,{}, {}};
 for(unsigned i=0;i<f.motion.size();++i){const auto& p=f.motion[i];choice.players[i]={
  static_cast<std::uint8_t>(p.x>>8),static_cast<std::uint8_t>(p.y>>8),p.status!=0};}
 if(f.selected_defenders && !s.human_defense_choices)
  throw std::invalid_argument("Restart recovery requires its actual retained060B defender actions");
 for(unsigned i=0;i<f.selected_defenders;++i) {
  const auto action=s.human_defense_choices->actions[i];
  if(action>6)throw std::invalid_argument("Restart recovery has an unsupported retained field-defender action");
  choice.selected_defenders.push_back({s.scheduling->selected_ids[i],action});
 }
 const auto owner=recover_stationary_ball(choice);f.side=owner.possession_side;f.ball_owner=owner.ball_owner;
 auto& player=f.motion[field_motion_index(f.ball_owner)];
 player.x=static_cast<std::uint16_t>((player.x&255u)|(unsigned(f.ball_x)<<8));
 player.y=static_cast<std::uint16_t>((player.y&255u)|(unsigned(f.ball_y)<<8));
 s.recovery->attack_subtype=0;
 if(!s.recovery->ball_variant)s.recovery->ball_variant=static_cast<std::uint8_t>((f.random_first&1u)+1u);
 s.phase=FieldSessionPhase::restart_area_entry;
}
void recover_goal_foul_result(BoundaryRestartAdvance& out,const ShotContent& content) {
 auto& s=out.state;auto& f=s.current.field;
 if(s.area_sequence_result==2) {
  if(!content.experience)throw std::invalid_argument("Goal-foul result2 requires its actual XP content");
  // 8BC8 reads the retained0442; selector8 never replaced it with the keeper.
  const auto rewarded=s.recovery->opposing_player;
  s.experience=award_player_experience(*s.experience,f.roster[rewarded].type,
   static_cast<std::uint8_t>(rewarded==0 || rewarded==11?3:2),*content.experience).state;
  f.selected_defenders=0;s.scheduling->selected_ids.fill(0);
  auto& keeper=f.keepers[f.side?0:1];
  const auto updated=update_keeper_state({keeper.timer,keeper.penalty,keeper.penalty_duration,
   s.action->move_flags,f.random_first,true,true});
  keeper.timer=updated.timer;keeper.penalty=updated.penalty;keeper.penalty_duration=updated.penalty_duration;
  if(s.area_defender_cursor){f.ball_x=f.side?80:176;f.ball_y=128;}
 }
 recover_restart_loose_ball(out,content);
}
void finish_wall_capture(BoundaryRestartAdvance& out,const ShotContent& content) {
 auto& s=out.state;auto& f=s.current.field;
 if(!content.movement)throw std::invalid_argument("Wall capture requires actual C606 movement content");
 const auto id=s.recovery->opposing_player;f.side=id<11?0:11;f.ball_owner=id;
 f=advance_field_phase(f,content.field_players,*content.movement).state;
 s.phase=FieldSessionPhase::restart_intercepted_control;
}
void race_restart_free_target(BoundaryRestartAdvance& out,const ShotContent& content) {
 auto& s=out.state;const auto old_side=s.current.field.side;
 auto raced=race_general_free_pass(s,*s.ball_trajectory,s.shot_flight->distance,content);
 s=std::move(raced.state);s.ball_trajectory=raced.trajectory;
 s.clearance_race=ClearanceRaceContext{raced.race.remaining,raced.race.active_candidate,raced.race.opposing_candidate};
 // DE96 reuses0430/431/432. The untouched433/434 and their knownness survive.
 BoundaryRestartTargetCandidates physical{};physical.known_mask=0;
 if(s.boundary_restart->target_candidates)physical=*s.boundary_restart->target_candidates;
 physical.count=raced.race.remaining;physical.ids[0]=raced.race.active_candidate;physical.ids[1]=raced.race.opposing_candidate;
 physical.known_mask|=3u;s.boundary_restart->target_candidates=physical;
 if(raced.race.winner) {
  out.side_music_requested=old_side!=s.current.field.side;
  // DF1C calls801E BEFORE the saved28/62 presentation atDF20.
  s.phase=FieldSessionPhase::restart_area_entry;
 } else {
  s.phase=FieldSessionPhase::restart_free_timeout_pending;
  out.presentation.push_back({ControlPresentationKind::script,52});
 }
}
}
SessionBallStepResult advance_boundary_restart_flight(const PhaseSessionState& input) {
 validate_phase_session(input);
 if(input.phase!=FieldSessionPhase::restart_flight_ready || !input.boundary_restart)
  throw std::invalid_argument("Restart numeric flight requires an acknowledged frame boundary");
 auto state=input;auto& t=*state.ball_trajectory;auto& f=state.current.field;
 const auto origin=(state.boundary_restart->caller==BoundaryRestartCaller::goal_kick ||
  state.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet)?
  BallStepOrigin::boundary_keeper_release:BallStepOrigin::field;
 const auto step=advance_ball_to_next_cell({t.x,t.y,{t.vx,t.vy},f.ball_cell,state.shot_flight->destination},origin);
 t.x=step.x;t.y=step.y;f.ball_x=step.x>>8;f.ball_y=step.y>>8;f.ball_cell=step.cell;
 state.phase=step.event==BallStepEvent::cell_changed?FieldSessionPhase::restart_flight_callback:
  FieldSessionPhase::restart_flight_arrival;
 validate_phase_session(state);return {std::move(state),step};
}
PhaseSessionState resolve_boundary_restart_flight_cell(const PhaseSessionState& input) {
 validate_phase_session(input);
 if(input.phase!=FieldSessionPhase::restart_flight_callback || !input.boundary_restart)
  throw std::invalid_argument("Restart defender selection requires an actual cell callback");
 const auto& f=input.current.field;FlightDefenderSelectionInput selection{};
 selection.possession_side=f.side;selection.ball_cell=f.ball_cell;selection.random_first=f.random_first;
 selection.random_second=f.random_second;selection.threshold=input.shot_flight->counter;
 for(unsigned i=0;i<f.motion.size();++i){const auto& m=f.motion[i];
  selection.players[i]={static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8),m.status!=0};}
 const std::vector<std::uint8_t> prefix(input.scheduling->selected_ids.begin(),
  input.scheduling->selected_ids.begin()+f.selected_defenders);
 const auto selected=accumulate_flight_defenders(selection,prefix);auto state=input;
 state.current.field.selected_defenders=static_cast<std::uint8_t>(selected.size());
 state.scheduling->selected_ids.fill(0);std::copy(selected.begin(),selected.end(),state.scheduling->selected_ids.begin());
 state.phase=FieldSessionPhase::restart_flight_ready;validate_phase_session(state);return state;
}
PhaseSessionState begin_boundary_restart_flight(const PhaseSessionState& input,
 const BoundaryRestartObservation& observation,const MovementGeometryContent& geometry,const BallVelocityContent& velocity) {
 validate_phase_session(input);
 const bool prepared=input.boundary_restart && (input.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet ||
  input.boundary_restart->caller==BoundaryRestartCaller::corner ||
  input.boundary_restart->caller==BoundaryRestartCaller::field_foul);
 if(!input.boundary_restart || !observation.position ||
    (prepared?(input.phase!=FieldSessionPhase::restart_flight_setup || !input.shot_flight):
     (input.phase!=FieldSessionPhase::restart_delivery_ready || !observation.retained_flight_distance ||
      (input.boundary_restart->caller!=BoundaryRestartCaller::goal_kick && input.boundary_restart->caller!=BoundaryRestartCaller::throw_in))))
  throw std::invalid_argument("Restart flight requires its actual caller, fractions and retained062B");
 auto state=input;auto& f=state.current.field;const auto& position=*observation.position;
 const bool throwing=state.boundary_restart->caller==BoundaryRestartCaller::throw_in;
 if(throwing) {
  const auto origin=state.action->cursor;f.ball_x=static_cast<std::uint8_t>(52u+8u*(origin/12u));
  f.ball_y=static_cast<std::uint8_t>(84u+8u*(origin%12u));f.ball_cell=origin;
  auto& taker=f.motion[field_motion_index(f.ball_owner)];
  taker.x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|(taker.x&255u));
  taker.y=static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|(taker.y&255u));
  state.area_ai_target=PhaseSessionState::AreaAiTarget{*state.boundary_restart->recipient5fc,*state.boundary_restart->cursor624,0};
  state.recovery->attack_subtype=0;
 }
 if(!prepared) {
  retire_session_area_counter_history(state);
  state.shot_flight=ShotFlightContext{*observation.retained_flight_distance,state.area_ai_target->cell,
   static_cast<std::uint8_t>(throwing?0:26),false};
 }
 const auto flag=static_cast<std::uint8_t>(prepared?state.action->action:1);
 BallTrajectoryContext trajectory{static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|position.x_fraction),
  static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|position.y_fraction),position.prior_vx,position.prior_vy,
  state.recovery->x_jitter_control,flag};
 const bool arrived=f.ball_cell==state.shot_flight->destination;
 if(!arrived) {
  trajectory.direction=calculate_player_direction({trajectory.x,trajectory.y,state.shot_flight->destination,0},f.ball_cell,geometry);
  const auto projected=calculate_ball_velocity(trajectory.direction,velocity);trajectory.vx=projected.x;trajectory.vy=projected.y;
 }
 state.ball_trajectory=trajectory;state.saved_ball_flight_flag=flag;state.recovery->x_jitter_control=trajectory.direction;
 f.elapsed=0;f.selected_defenders=0;state.scheduling->selected_ids.fill(0);
 state.phase=arrived?FieldSessionPhase::restart_flight_arrival:FieldSessionPhase::restart_flight_ready;
 validate_phase_session(state);return state;
}
bool boundary_restart_needs_acknowledgement(FieldSessionPhase p) noexcept {
 return p==FieldSessionPhase::restart_options_pending || p==FieldSessionPhase::restart_clock_added_time ||
  p==FieldSessionPhase::restart_possession_pending || p==FieldSessionPhase::restart_target_opening ||
  p==FieldSessionPhase::restart_attack_ready || p==FieldSessionPhase::restart_contact_prepared ||
  p==FieldSessionPhase::restart_contact_result || p==FieldSessionPhase::restart_contact_added_time ||
  p==FieldSessionPhase::restart_editor_opening || p==FieldSessionPhase::restart_delivery_presentation ||
  p==FieldSessionPhase::restart_foul_attack_pending || p==FieldSessionPhase::restart_foul_formation_pending ||
  p==FieldSessionPhase::restart_wall_result_pending || p==FieldSessionPhase::restart_wall_capture_added_time ||
  p==FieldSessionPhase::restart_shot_loose_pending || p==FieldSessionPhase::restart_free_timeout_pending ||
  p==FieldSessionPhase::keeper_outlet_pending;
}
BoundaryRestartAdvance advance_boundary_restart(const PhaseSessionState& input,const BoundaryRestartObservation& observation,const ShotContent& content,
 const PassDistanceContent* distance) {
 validate_phase_session(input);
 if(!input.boundary_restart)throw std::invalid_argument("Restart continuation requires its actual caller");
 BoundaryRestartAdvance out{input};auto& s=out.state;auto& f=s.current.field;auto& caller=*s.boundary_restart;
 const bool pass_contact=caller.caller==BoundaryRestartCaller::goal_kick || caller.caller==BoundaryRestartCaller::keeper_outlet ||
  ((caller.caller==BoundaryRestartCaller::corner || caller.caller==BoundaryRestartCaller::field_foul) && s.action->action==1);
 const bool shot_contact=(caller.caller==BoundaryRestartCaller::corner || caller.caller==BoundaryRestartCaller::field_foul) &&
  s.action->action==0;
 const bool flight_contact=pass_contact || shot_contact;
 if(observation.random_values){f.random_first=(*observation.random_values)[0];f.random_second=(*observation.random_values)[1];}
 if(observation.presentation) {
  s.control->facing=observation.presentation->facing;s.control->motion_requested=observation.presentation->motion;
  if(observation.presentation->display_flags)s.experience->totals[10]=static_cast<std::uint16_t>(
   (s.experience->totals[10]&255u)|(unsigned(*observation.presentation->display_flags)<<8));
 }
 if(caller.caller==BoundaryRestartCaller::keeper_outlet && input.phase==FieldSessionPhase::keeper_outlet_pending) {
  if(!observation.presentation || !distance)
   throw std::invalid_argument("Keeper outlet requires actual script58 postconditions and DF8B content");
  const auto recipient=actual_restart_recipient(s);
  const auto receiver=current_pass_receiver_position(f,recipient);
  const int target_x=52+8*(receiver.cell/12),target_y=84+8*(receiver.cell%12);
  const auto dx=static_cast<unsigned>(target_x>=f.ball_x?target_x-f.ball_x:f.ball_x-target_x);
  const auto dy=static_cast<unsigned>(target_y>=f.ball_y?target_y-f.ball_y:f.ball_y-target_y);
  const auto band=(std::max)(dx,dy)/8u;
  const auto computed=(s.lifecycle && (f.ball_x<48 || f.ball_x>=208) && f.ball_y>=80 && f.ball_y<176)
   ? distance->values[(std::min<std::size_t>)(band,distance->values.size()-1u)]
   : calculate_keeper_outlet_distance(f.ball_x,f.ball_y,receiver.cell,*distance);
  s.area_ai_target=PhaseSessionState::AreaAiTarget{recipient,receiver.cell,0};
  retire_session_area_counter_history(s);s.shot_flight=ShotFlightContext{computed,receiver.cell,26,false};
  caller.retained_distance62b=computed;s.saved_ball_flight_flag=1;
  if(s.ball_trajectory)s.ball_trajectory->flags=1;
  if(s.special_move_context && (!s.keeper_area || s.human_defense_choices)) {
   // This outlet has consumed the initial-area or direct-keeper setup.
   // Retained HDC / 062B bytes still belong to RAM; a trajectory starts only at actualE73E.
   s.keeper_area.reset();s.area_defense.reset();s.area_contact.reset();
  }
  s.phase=FieldSessionPhase::restart_flight_setup;
 } else if(input.phase==FieldSessionPhase::restart_options_pending) {
  if(!observation.presentation)throw std::invalid_argument("Restart options require actual opening-script postconditions");
  const auto opened=open_prepared_restart_options(s);out.state=opened.state;out.presentation=opened.presentation;
 } else if(input.phase==FieldSessionPhase::restart_options_done) {
  caller.cursor624=s.restart_options->cursor;s.restart_options.reset();s.phase=FieldSessionPhase::restart_position_ready;
 } else if(caller.caller==BoundaryRestartCaller::goal_foul && input.phase==FieldSessionPhase::restart_position_ready) {
  if(observation.retained_flight_distance)caller.retained_distance62b=*observation.retained_flight_distance;
  caller.foul_formation=std::uint8_t{5};f.ball_owner=f.side?20:1;
  s.phase=f.side?FieldSessionPhase::restart_formation_ready:FieldSessionPhase::restart_taker_poll;
  if(!f.side)out.presentation.push_back({ControlPresentationKind::display,47});
 } else if(caller.caller==BoundaryRestartCaller::goal_foul && input.phase==FieldSessionPhase::restart_formation_ready) {
  s.phase=FieldSessionPhase::restart_foul_formation_pending;
  out.presentation.push_back({ControlPresentationKind::script,32});
 } else if(caller.caller==BoundaryRestartCaller::goal_foul && input.phase==FieldSessionPhase::restart_foul_formation_pending) {
  if(!observation.presentation)throw std::invalid_argument("Goal foul formation requires actual script32 postconditions");
  place_restart_formation_and_confirm(out,content);
 } else if(caller.caller==BoundaryRestartCaller::goal_foul && input.phase==FieldSessionPhase::restart_goal_foul_choice) {
  if(!observation.buttons || !content.action_menu)throw std::invalid_argument("Goal route5 requires actual input and owning menu content");
  const auto pressed=(*observation.buttons)[1],directions=static_cast<std::uint8_t>(pressed&15u);
  if(directions) {
   unsigned direction=0;while(!(directions&(1u<<direction)))++direction;
   // Both owning route5 rows have the same bytes, independently checked.
   const auto action=content.action_menu->directions[5][direction];
   if(action!=255) {
    if(action<7 || action>9)throw std::invalid_argument("Goal route5 selected an unsupported physical action");
    if(f.side)s.keeper_menu_action=action;else s.action->action=action;
    s.action->cursor=static_cast<std::uint8_t>(((s.action->cursor&3u)==direction?s.action->cursor:direction)|128u);
   }
  }
  if((pressed&128u) && (s.action->cursor&128u)) {
   if(!observation.random_values || !content.goal_foul)
    throw std::invalid_argument("Goal foul preparation requires actual current E2/E3 and owning selector content");
   const auto human=f.side?s.keeper_menu_action.value_or(255):s.action->action;
   const auto actions=choose_goal_foul_actions(f.side,human,f.random_first,f.random_second,*content.goal_foul);
   s.action->action=actions.attack;s.keeper_menu_action=actions.defense;
   const auto& actor=f.roster[f.ball_owner];
   const auto attack=prepare_goal_foul_attack({f.ball_owner,actor.type,static_cast<std::uint8_t>(actor.stamina),
    static_cast<std::uint8_t>(actor.stamina>>8),actor.level},f.side,actions.attack,f.random_first,f.random_second,
    content.field_players,content.attack.strength_curve,*content.goal_foul);
   f.roster[f.ball_owner].stamina=attack.energy.stamina;s.action->power=attack.action_power.power;
   s.action->move_flags=attack.move_flags;s.recovery->attack_subtype=attack.action_power.subtype;
   const auto keeper_id=static_cast<std::uint8_t>(f.side^11u);const auto& keeper=f.roster[keeper_id];
   const auto prepared=prepare_goal_foul_keeper({keeper_id,keeper.type,static_cast<std::uint8_t>(keeper.stamina),
    static_cast<std::uint8_t>(keeper.stamina>>8),keeper.level},f.side,actions.defense,content.goalkeepers,
    content.attack.strength_curve,*content.goal_foul);
   s.action->move_effect=prepared.move_effect;
   s.area_contact=AreaContactContext{s.area_defender_cursor,actions.defense,0,prepared.move_effect,
    prepared.base_strength,prepared.stamina_cost,0,0,0,255,false};
   s.phase=FieldSessionPhase::restart_goal_foul_keeper_prepared;
  } else if(s.action->cursor&128u) {
   if(!(s.action->cursor&32u)){s.action->cursor|=32u;s.action->flash_counter=0;}
   if(s.action->flash_counter)--s.action->flash_counter;
   else {s.action->flash_counter=13;s.action->cursor^=64u;
    const auto action=f.side?s.keeper_menu_action.value_or(255):s.action->action;
    if(action>9)throw std::invalid_argument("Goal icon requires its selected actual action");
    out.presentation.push_back({ControlPresentationKind::sprite,static_cast<std::uint8_t>(content.action_menu->icons[action]|
     ((s.action->cursor&64u)?0u:128u))});}
  }
 } else if(caller.caller==BoundaryRestartCaller::goal_foul && input.phase==FieldSessionPhase::restart_goal_foul_keeper_prepared) {
  if(!observation.random_values || !content.goal_foul || !caller.retained_distance62b)
   throw std::invalid_argument("Goal comparison requires current E2/E3, actual retained062B and owning content");
  const auto& keeper=f.keepers[f.side?0:1];auto& contact=*s.area_contact;
  const auto compared=compare_goal_foul({s.action->power,contact.defender_power,f.side,s.action->action,
   *s.keeper_menu_action,f.random_first,f.random_second,keeper.timer,keeper.penalty,*caller.retained_distance62b},*content.goal_foul);
  contact.defender_power=compared.keeper_power;contact.strength=compared.strength;contact.defense_subtype=compared.subtype;
  contact.score=compared.score;contact.result=compared.result;s.area_sequence_result=compared.result;
  s.phase=FieldSessionPhase::restart_goal_foul_compared;
 } else if(caller.caller==BoundaryRestartCaller::goal_foul && input.phase==FieldSessionPhase::restart_goal_foul_compared) {
  s.phase=FieldSessionPhase::restart_foul_attack_pending;out.presentation.push_back({ControlPresentationKind::script,33});
 } else if(caller.caller==BoundaryRestartCaller::goal_foul && input.phase==FieldSessionPhase::restart_delivery_ready) {
  s.area_defender_cursor=1;s.phase=FieldSessionPhase::restart_foul_result_ready;
 } else if(caller.caller==BoundaryRestartCaller::goal_foul && input.phase==FieldSessionPhase::restart_foul_result_ready &&
   (s.area_sequence_result==1 || s.area_sequence_result==2)) {
  if(!observation.random_values)throw std::invalid_argument("Goal-foul recovery requires actual current E2/E3");
  recover_goal_foul_result(out,content);
 } else if(shot_contact && input.phase==FieldSessionPhase::restart_shot_loose_pending) {
  if(!observation.presentation)throw std::invalid_argument("Loose shot requires actual script45 postconditions before801B");
  s.phase=FieldSessionPhase::restart_shot_loose_entry;
 } else if(shot_contact && input.phase==FieldSessionPhase::restart_shot_loose_entry) {
  if(!observation.random_values)throw std::invalid_argument("Actual801B recovery requires current E2/E3");
  recover_restart_loose_ball(out,content,false);
 } else if(input.phase==FieldSessionPhase::restart_free_timeout_pending) {
  if(!observation.presentation)throw std::invalid_argument("Free timeout requires actual script52 postconditions before801B");
  s.phase=FieldSessionPhase::restart_free_recovery_entry;
 } else if(input.phase==FieldSessionPhase::restart_free_recovery_entry) {
  if(!observation.random_values)throw std::invalid_argument("Free timeout801B recovery requires current E2/E3");
  recover_restart_loose_ball(out,content,false);
  // Only the logical timeout intent is consumed. Physical430..434 stay saved.
  s.clearance_race.reset();
 } else if(caller.caller==BoundaryRestartCaller::field_foul && input.phase==FieldSessionPhase::restart_position_ready) {
  const auto x=f.side?static_cast<std::uint8_t>(0u-f.ball_x):f.ball_x;
  std::optional<std::uint8_t> region{};
  if(x>=160) {
   if(!content.boundary_foul_regions)throw std::invalid_argument("Regional field foul requires its owning ordered region content");
   region=select_boundary_foul_formation(f.side,f.ball_x,f.ball_y,*content.boundary_foul_regions);
  }
  caller.foul_formation=region;
  if(region) {
   s.area_sequence_result=*region;f.ball_owner=f.side?20:1;
   s.phase=f.side?FieldSessionPhase::restart_formation_ready:FieldSessionPhase::restart_taker_poll;
   if(!f.side)out.presentation.push_back({ControlPresentationKind::display,39});
  } else if(!f.side) {s.phase=FieldSessionPhase::restart_target_opening;out.presentation.push_back({ControlPresentationKind::script,56});}
  else {
   if(!observation.random_values)throw std::invalid_argument("Plain away foul requires actual current E2");
   auto recipient=static_cast<std::uint8_t>(12u+(f.random_first&15u)%10u);
   if(recipient==f.ball_owner){++recipient;if(recipient>=22)recipient=12;}
   caller.recipient5fc=recipient;if(s.area_ai_target)s.area_ai_target->recipient=recipient;
   s.action->action=1;s.recovery->attack_subtype=0;s.phase=FieldSessionPhase::restart_foul_attack_pending;
   out.presentation.push_back({ControlPresentationKind::script,24});
  }
 } else if((caller.caller==BoundaryRestartCaller::field_foul || caller.caller==BoundaryRestartCaller::goal_foul) &&
   input.phase==FieldSessionPhase::restart_foul_attack_pending) {
  if(!observation.presentation)throw std::invalid_argument("Field foul attack script requires actual presentation postconditions");
  s.phase=FieldSessionPhase::restart_clock_ready;
 } else if(caller.caller==BoundaryRestartCaller::field_foul && input.phase==FieldSessionPhase::restart_delivery_ready) {
  if(s.action->action==0) {
   if(!observation.random_values || !content.boundary_foul_wall || !f.selected_defenders || s.recovery->attack_subtype)
    throw std::invalid_argument("Regional wall requires actual E2/E3, A10 content, retained prefix and unprepared ordinary subtype");
   const auto defender=select_foul_wall_defender(f.side,f.random_first);const auto& actor=f.roster[f.ball_owner];
   const auto& wall=f.roster[defender];
   const auto prepared=prepare_foul_wall({f.ball_owner,actor.type,static_cast<std::uint8_t>(actor.stamina),
    static_cast<std::uint8_t>(actor.stamina>>8),actor.level},{defender,wall.type,static_cast<std::uint8_t>(wall.stamina),
    static_cast<std::uint8_t>(wall.stamina>>8),wall.level},f.side,f.random_first,f.random_second,
    content.field_players,content.attack,content.defense);
   if(prepared.attack.preparation.move_effect || prepared.defense.move_effect)
    throw std::invalid_argument("Regional wall ordinary preparation has an unsupported move effect");
   const auto compared=compare_foul_wall({prepared.attack.action_power.power,prepared.defense.base_strength,
    f.side,f.random_first,f.random_second,s.area_sequence_result,prepared.attack.energy.weakened},*content.boundary_foul_wall);
   f.roster[f.ball_owner].stamina=prepared.attack.energy.stamina;s.action->power=prepared.attack.action_power.power;
   s.action->move_flags=prepared.attack.move_flags;s.action->move_effect=prepared.defense.move_effect;
   s.recovery->attack_subtype=prepared.attack.action_power.subtype;s.recovery->ball_variant=0;s.recovery->opposing_player=defender;
   s.scheduling->selected_ids[0]=defender;
   s.area_contact=AreaContactContext{s.area_defender_cursor,0,compared.subtype,prepared.defense.move_effect,
    compared.defender_power,prepared.defense.stamina_cost,compared.strength,compared.loss,compared.score,compared.result_code,false};
   s.area_sequence_result=compared.result_code;s.phase=FieldSessionPhase::restart_wall_result_pending;
   out.presentation.push_back({ControlPresentationKind::script,20});
  } else {
   if(!distance)throw std::invalid_argument("Field foul pass requires actual DF8B distance content");
   const auto recipient=actual_restart_recipient(s);
   if(recipient==255 && !s.area_ai_target)throw std::invalid_argument("Free foul pass requires its actual selected0638");
   const auto cell=recipient==255?s.area_ai_target->cell:current_pass_receiver_position(f,recipient).cell;
   f.ball_cell=field_cell_at(f.ball_x,f.ball_y);synchronize_restart_ball_position(s);
   s.area_ai_target=PhaseSessionState::AreaAiTarget{recipient,cell,0};s.action->auxiliary=0;
   retire_session_area_counter_history(s);
   s.shot_flight=ShotFlightContext{calculate_pass_distance(f.ball_x,f.ball_y,cell,*distance),cell,255,false};
   s.saved_ball_flight_flag=1;if(s.ball_trajectory)s.ball_trajectory->flags=1;
   s.phase=FieldSessionPhase::restart_flight_setup;
  }
 } else if(caller.caller==BoundaryRestartCaller::field_foul && input.phase==FieldSessionPhase::restart_wall_result_pending) {
  if(!observation.presentation)throw std::invalid_argument("Wall result requires actual script20 postconditions");
  if(s.shot_flight){retire_session_area_counter_history(s);s.shot_flight->counter=0;}
  f.elapsed=2;s.phase=FieldSessionPhase::restart_wall_result_ready;
 } else if(caller.caller==BoundaryRestartCaller::field_foul && input.phase==FieldSessionPhase::restart_wall_capture_added_time) {
  if(!observation.presentation || !observation.random_values)
   throw std::invalid_argument("Wall capture added-time requires actual supported script67 and current RNG postconditions");
  apply_active_added_time_control(s,out.presentation,
   "Wall capture added-time requires actual supported script67 and current RNG postconditions");
  finish_wall_capture(out,content);
 } else if(caller.caller==BoundaryRestartCaller::field_foul && input.phase==FieldSessionPhase::restart_wall_result_ready) {
  if(!observation.random_values)throw std::invalid_argument("Wall dispatch requires actual current E2/E3");
  if(s.area_sequence_result==2)recover_restart_loose_ball(out,content);
  else if(s.area_sequence_result==3) {
   if(!content.experience || !content.contact)throw std::invalid_argument("Wall capture requires actual field XP and contact content");
   const auto id=s.recovery->opposing_player;
   s.experience=award_player_experience(*s.experience,f.roster[id].type,2,*content.experience).state;
   const auto clock=apply_contact_prelude({s.current,id,0,false},*content.contact);
   s.current=clock.state;out.clock=clock.clock.continuation;
   if(out.clock==ClockContinuation::period_end)s.phase=FieldSessionPhase::period_end;
   else if(out.clock==ClockContinuation::added_time_presentation) {
    s.phase=FieldSessionPhase::restart_wall_capture_added_time;
    out.presentation.push_back({ControlPresentationKind::display,67});
   } else finish_wall_capture(out,content);
  } else {
   if(!content.approach)throw std::invalid_argument("Wall DD02 requires actual approach content");
   const auto approach=calculate_shot_approach({f.ball_x,f.ball_y,f.side,s.recovery->attack_subtype,f.random_first},*content.approach);
   f.random_first=approach.random_first;s.area_ai_target=PhaseSessionState::AreaAiTarget{retained_restart_recipient(s),approach.destination_cell,0};
   retire_session_area_counter_history(s);
   s.shot_flight=ShotFlightContext{approach.distance_adjustment,approach.destination_cell,0,approach.loose_ball};
   s.saved_ball_flight_flag=0;if(s.ball_trajectory)s.ball_trajectory->flags=0;
   s.phase=FieldSessionPhase::restart_flight_setup;
  }
 } else if(caller.caller==BoundaryRestartCaller::corner && input.phase==FieldSessionPhase::restart_position_ready) {
  select_corner_taker(out,observation,content);
 } else if((caller.caller==BoundaryRestartCaller::corner || caller.caller==BoundaryRestartCaller::goal_foul ||
   (caller.caller==BoundaryRestartCaller::field_foul && caller.foul_formation)) &&
   input.phase==FieldSessionPhase::restart_taker_poll) {
  if(!observation.buttons || !content.boundary_restart)
   throw std::invalid_argument("Corner taker poll requires actual input and owning navigation data");
  const auto pressed=(*observation.buttons)[1];
  const auto next=navigate_boundary_restart_taker(f.ball_owner,pressed,*content.boundary_restart);
  if(pressed&15u)f.ball_owner=next;
  else if(pressed&128u)s.phase=FieldSessionPhase::restart_formation_ready;
 } else if((caller.caller==BoundaryRestartCaller::corner || (caller.caller==BoundaryRestartCaller::field_foul && caller.foul_formation)) &&
   input.phase==FieldSessionPhase::restart_formation_ready) {
  place_restart_formation_and_confirm(out,content);
 } else if((caller.caller==BoundaryRestartCaller::corner || (caller.caller==BoundaryRestartCaller::field_foul && caller.foul_formation)) &&
   input.phase==FieldSessionPhase::restart_formation_confirm) {
  if(!observation.buttons)throw std::invalid_argument("Corner confirmation requires actual logical input");
  const auto pressed=(*observation.buttons)[1];
  if(pressed&12u)caller.cursor624=static_cast<std::uint8_t>(*caller.cursor624^64u);
  // The redraw yields before the later B/A read; a fresh edge confirms it.
  else if(pressed&64u)finish_restart_confirmation(out,content,true);
  else if(pressed&128u) {
   if(*caller.cursor624&64u) {s.phase=FieldSessionPhase::restart_editor_opening;
    out.presentation.push_back({ControlPresentationKind::script,56});}
   else finish_restart_confirmation(out,content,false);
  }
 } else if((caller.caller==BoundaryRestartCaller::corner || (caller.caller==BoundaryRestartCaller::field_foul && caller.foul_formation)) &&
   input.phase==FieldSessionPhase::restart_editor_opening) {
  if(!observation.presentation)throw std::invalid_argument("Corner editor requires actual script56 postconditions");
  s.control->motion_requested=0; // Actual9C69 JSR9D1B redraw after the script.
  s.area_special_cursor=1;caller.cursor624=f.ball_cell;s.phase=FieldSessionPhase::restart_editor_options;
  out.presentation.push_back({ControlPresentationKind::display,41});
 } else if((caller.caller==BoundaryRestartCaller::corner || (caller.caller==BoundaryRestartCaller::field_foul && caller.foul_formation)) &&
   input.phase==FieldSessionPhase::restart_editor_options) {
  if(!observation.buttons)throw std::invalid_argument("Corner editor options require actual input");
  const auto pressed=(*observation.buttons)[1];s.current.clock.ball_mode=132;
  if(pressed&12u)s.area_special_cursor^=64u;
  else if(pressed&128u) {
   if(s.area_special_cursor&64u){s.current.clock.ball_mode=0;finish_restart_confirmation(out,content,false);}
   else {s.current.clock.ball_mode=129;scan_restart_editor_player(out);s.phase=FieldSessionPhase::restart_editor_player;}
  }
 } else if((caller.caller==BoundaryRestartCaller::corner || (caller.caller==BoundaryRestartCaller::field_foul && caller.foul_formation)) &&
   input.phase==FieldSessionPhase::restart_editor_player) {
  if(!observation.buttons)throw std::invalid_argument("Corner player editor requires actual pressed input");
  const auto pressed=(*observation.buttons)[1];const auto cell=move_restart_editor_cursor(*caller.cursor624,pressed);
  if(cell!=caller.cursor624){caller.cursor624=cell;scan_restart_editor_player(out);}
  if(pressed&64u)s.phase=FieldSessionPhase::restart_editor_options;
  else if((pressed&128u) && caller.recipient5fc!=std::optional<std::uint8_t>{std::uint8_t{255}}) {
   s.area_defender_cursor=*caller.cursor624;s.phase=FieldSessionPhase::restart_editor_move;
  }
 } else if((caller.caller==BoundaryRestartCaller::corner || (caller.caller==BoundaryRestartCaller::field_foul && caller.foul_formation)) &&
   input.phase==FieldSessionPhase::restart_editor_move) {
  if(!observation.buttons)throw std::invalid_argument("Corner position editor requires actual pressed input");
  const auto pressed=(*observation.buttons)[1];const auto cell=move_restart_editor_cursor(*caller.cursor624,pressed);
  if(cell!=caller.cursor624){caller.cursor624=cell;position_restart_editor_player(s);}
  if(pressed&64u){caller.cursor624=s.area_defender_cursor;position_restart_editor_player(s);s.phase=FieldSessionPhase::restart_editor_player;}
  else if(pressed&128u)s.phase=FieldSessionPhase::restart_editor_options;
 } else if((caller.caller==BoundaryRestartCaller::corner || (caller.caller==BoundaryRestartCaller::field_foul && caller.foul_formation)) &&
   input.phase==FieldSessionPhase::restart_action_poll) {
  if(!observation.buttons || !content.action_menu)throw std::invalid_argument("Corner route4 requires actual input and menu content");
  const auto pressed=(*observation.buttons)[1],directions=static_cast<std::uint8_t>(pressed&15u);
  if(directions) {
   unsigned direction=0;while(!(directions&(1u<<direction)))++direction;
   const auto action=content.action_menu->directions[4][direction];
   if(action!=255) {
    if(action>1)throw std::invalid_argument("Corner route4 content selected an unsupported action");
    s.action->action=action;
    s.action->cursor=static_cast<std::uint8_t>(((s.action->cursor&3u)==direction?s.action->cursor:direction)|128u);
   }
  }
  if((pressed&128u) && (s.action->cursor&128u)) {
   s.recovery->attack_subtype=0;
   if(s.action->action) {
    if(!content.special_moves)require_ordinary_restart_pass(s,content);
    // 28:8C28 clears $0430 when scanning pass special-move options before 30:D7E8 script 56.
    if(caller.target_candidates)caller.target_candidates->count=0;
    s.phase=FieldSessionPhase::restart_target_opening;
    out.presentation.push_back({ControlPresentationKind::script,56});
   } else if(content.special_moves && caller.caller==BoundaryRestartCaller::corner) {
    if(s.lifecycle && s.lifecycle->opponent2b) {
     if(!s.special_move_context)s.special_move_context=SpecialMoveSessionContext{};
     if(!s.special_move_context->story_stage2b)s.special_move_context->story_stage2b=s.lifecycle->opponent2b;
    }
    if(!session_special_move_options(s,f.ball_owner,SpecialMoveNamespace::field_attack,0,content).empty()) {
     s=begin_session_special_move_menu(s,f.ball_owner,SpecialMoveNamespace::field_attack,0,content);
    } else {
     s.current.clock.ball_mode=0;
     s.phase=FieldSessionPhase::restart_attack_prepare;
    }
   } else {
    if(!content.special_moves)require_ordinary_restart_shot(s,content);
    // 28:8C28 clears $0430 when checking empty shot special options before 26:949B style poll.
    if(caller.target_candidates)caller.target_candidates->count=0;
    s.current.clock.ball_mode=0;
    if(caller.caller==BoundaryRestartCaller::field_foul)open_foul_style(out,2);
    else s.phase=FieldSessionPhase::restart_attack_prepare;
   }
  } else if(s.action->cursor&128u) {
   if(!(s.action->cursor&32u)){s.action->cursor|=32u;s.action->flash_counter=0;}
   if(s.action->flash_counter)--s.action->flash_counter;
   else {s.action->flash_counter=13;s.action->cursor^=64u;
    out.presentation.push_back({ControlPresentationKind::sprite,static_cast<std::uint8_t>(content.action_menu->icons[s.action->action]|
     ((s.action->cursor&64u)?0u:128u))});}
  }
 } else if((caller.caller==BoundaryRestartCaller::corner || caller.caller==BoundaryRestartCaller::field_foul) &&
   input.phase==FieldSessionPhase::restart_target_opening) {
  if(!observation.presentation)throw std::invalid_argument("Corner pass target requires actual script56 postconditions");
  const auto carrier=current_pass_receiver_position(f,f.ball_owner);f.ball_x=carrier.x;f.ball_y=carrier.y;f.ball_cell=carrier.cell;
  synchronize_restart_ball_position(s);
  caller.cursor624=f.ball_cell;s.area_special_cursor=0;s.current.clock.ball_mode=129;
  s.phase=FieldSessionPhase::restart_target_poll;out.presentation.push_back({ControlPresentationKind::display,15});
 } else if(caller.caller==BoundaryRestartCaller::field_foul && input.phase==FieldSessionPhase::restart_foul_style_poll) {
  if(!observation.buttons)throw std::invalid_argument("Regional foul style requires actual pressed input");
  const auto pressed=(*observation.buttons)[1];
  if(pressed&12u)s.area_sequence_result^=64u;
  else if(pressed&64u){if(f.side)open_foul_style(out,3);else open_corner_action(out,content);}
  else if(pressed&128u){s.area_sequence_result=static_cast<std::uint8_t>(bool(s.area_sequence_result&64u));s.phase=FieldSessionPhase::restart_attack_prepare;}
 } else if(caller.caller==BoundaryRestartCaller::field_foul && input.phase==FieldSessionPhase::restart_attack_prepare) {
  if(!observation.random_values)throw std::invalid_argument("Regional foul selector14 requires actual current E2/E3");
  if(f.side) {
   s.recovery->attack_subtype=0;if(s.area_contact)s.area_contact->defense_subtype=0;
   s.action->action=static_cast<std::uint8_t>(f.random_first<31?1:0);
   if(s.action->action) {
    const auto recipient=random_regional_foul_recipient(f.ball_owner,f.random_first,f.random_second);
    const auto receiver=current_pass_receiver_position(f,recipient);caller.recipient5fc=recipient;
    s.area_ai_target=PhaseSessionState::AreaAiTarget{recipient,receiver.cell,0};
    if(!content.special_moves)require_ordinary_restart_pass(s,content);
   } else if(!content.special_moves)require_ordinary_restart_shot(s,content);
   if(caller.target_candidates)caller.target_candidates->count=0;
  }
  s.area_sequence_result^=static_cast<std::uint8_t>(f.random_second&1u);
  s.phase=FieldSessionPhase::restart_foul_attack_pending;
  out.presentation.push_back({ControlPresentationKind::script,static_cast<std::uint8_t>(s.action->action==1?24:29)});
 } else if(caller.caller==BoundaryRestartCaller::corner && input.phase==FieldSessionPhase::restart_attack_prepare) {
  if(!observation.random_values)throw std::invalid_argument("Corner preparation requires actual current E2/E3");
  const auto& actor=f.roster[f.ball_owner];
  const auto prepared=prepare_attacking_action({{f.ball_owner,actor.type,static_cast<std::uint8_t>(actor.stamina),
   static_cast<std::uint8_t>(actor.stamina>>8),actor.level},s.action->action,0,s.recovery->attack_subtype,f.side,
   f.selected_defenders,f.random_first,f.random_second,false},content.field_players,content.attack);
  f.roster[f.ball_owner].stamina=prepared.energy.stamina;s.action->power=prepared.action_power.power;
  s.action->move_effect=prepared.preparation.move_effect;s.action->move_flags=prepared.move_flags;
  s.recovery->attack_subtype=prepared.action_power.subtype;s.phase=FieldSessionPhase::restart_clock_ready;
 } else if(caller.caller==BoundaryRestartCaller::corner && input.phase==FieldSessionPhase::restart_delivery_ready) {
  s.phase=FieldSessionPhase::restart_delivery_presentation;
  out.presentation.push_back({ControlPresentationKind::script,static_cast<std::uint8_t>(s.action->action?38:37)});
 } else if(caller.caller==BoundaryRestartCaller::corner && input.phase==FieldSessionPhase::restart_delivery_presentation) {
  if(!observation.presentation)throw std::invalid_argument("Corner delivery requires actual script37/38 postconditions");
  if(s.action->action) {
   if(!distance || !s.area_ai_target)throw std::invalid_argument("Corner pass requires actual DF8B distance content and target");
   const auto recipient=actual_restart_recipient(s);
   const auto cell=recipient==255?s.area_ai_target->cell:current_pass_receiver_position(f,recipient).cell;
   s.area_ai_target=PhaseSessionState::AreaAiTarget{recipient,cell,0};
   retire_session_area_counter_history(s);
   s.shot_flight=ShotFlightContext{calculate_pass_distance(f.ball_x,f.ball_y,cell,*distance),cell,77,false};
  } else {
   if(!content.approach || !observation.random_values)throw std::invalid_argument("Corner shot approach requires its actual content and current E2");
   const auto approach=calculate_shot_approach({f.ball_x,f.ball_y,f.side,s.recovery->attack_subtype,f.random_first},*content.approach);
   f.random_first=approach.random_first;
   s.area_ai_target=PhaseSessionState::AreaAiTarget{retained_restart_recipient(s),approach.destination_cell,0};
   retire_session_area_counter_history(s);
   s.shot_flight=ShotFlightContext{approach.distance_adjustment,approach.destination_cell,102,approach.loose_ball};
  }
  s.saved_ball_flight_flag=s.action->action;if(s.ball_trajectory)s.ball_trajectory->flags=s.action->action;
  s.phase=FieldSessionPhase::restart_flight_setup;
 } else if(caller.caller==BoundaryRestartCaller::throw_in && input.phase==FieldSessionPhase::restart_position_ready) {
  if(!content.boundary_restart)throw std::invalid_argument("Throw-in position requires its actual taker table");
  f.ball_x=static_cast<std::uint8_t>((f.ball_x&248u)+4u);
  const bool bottom=(f.ball_y&128u)!=0;f.ball_y=bottom?180:76;
  synchronize_restart_ball_position(s);
  f.ball_owner=select_boundary_throw_in_taker(f.side,f.ball_x,f.ball_y,*content.boundary_restart);
  auto& taker=f.motion[field_motion_index(f.ball_owner)];
  taker.x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|(taker.x&255u));
  taker.y=static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|(taker.y&255u));
  s.action->cursor=field_cell_at(f.ball_x,static_cast<std::uint8_t>(bottom?172:84));
  caller.cursor624=s.action->cursor;
  if(f.side==0) {
   caller.raw626=std::uint8_t{0};caller.depth627=std::uint8_t{0};s.current.clock.ball_mode=129;
   s.phase=FieldSessionPhase::restart_target_opening;
   out.presentation.push_back({ControlPresentationKind::script,56});
   out.presentation.push_back({ControlPresentationKind::display,15});
  } else s.phase=FieldSessionPhase::restart_target_poll;
 } else if(caller.caller==BoundaryRestartCaller::throw_in && input.phase==FieldSessionPhase::restart_target_opening) {
  if(!observation.presentation)throw std::invalid_argument("Home throw target needs actual opening presentation postconditions");
  s.phase=FieldSessionPhase::restart_target_poll;
 } else if((caller.caller==BoundaryRestartCaller::throw_in || caller.caller==BoundaryRestartCaller::corner || caller.caller==BoundaryRestartCaller::field_foul) &&
   input.phase==FieldSessionPhase::restart_target_poll && f.side==0) {
  if(!observation.buttons)throw std::invalid_argument("Home throw target requires actual logical input");
  const auto held=(*observation.buttons)[0],pressed=(*observation.buttons)[1];
  bool scanned=false;
  if(caller.caller==BoundaryRestartCaller::throw_in) {
   const auto moved=move_boundary_throw_target(s.action->cursor,*caller.raw626,*caller.depth627,(f.ball_y&128u)!=0,held);
   caller.cursor624=moved.cell;caller.raw626=moved.horizontal_offset;caller.depth627=moved.depth;
   if(moved.scan_candidates){scan_throw_candidates(s);scanned=true;}
  } else {
   const auto cell=advance_ordinary_pass_cursor(*caller.cursor624,held);
   if(cell!=caller.cursor624){caller.cursor624=cell;scan_throw_candidates(s);scanned=true;}
  }
  if(!scanned && !caller.target_candidates && observation.retained_target_candidates)caller.target_candidates=observation.retained_target_candidates;
  if(caller.caller==BoundaryRestartCaller::field_foul && (pressed&64u)) {
   if(caller.foul_formation){const auto mode=s.current.clock.ball_mode;open_corner_action(out,content);s.current.clock.ball_mode=mode;}
   else {s.phase=FieldSessionPhase::restart_target_opening;out.presentation.push_back({ControlPresentationKind::script,56});}
  } else if(caller.caller==BoundaryRestartCaller::corner && (pressed&64u)) {
   const auto mode=s.current.clock.ball_mode;open_corner_action(out,content);s.current.clock.ball_mode=mode;
  } else if(pressed&128u) {
   if(s.lifecycle && s.area_special_cursor && !caller.target_candidates)scan_throw_candidates(s);
   if(!s.area_special_cursor)confirm_throw_target(out,255);
   else {
    if(!caller.target_candidates)throw std::invalid_argument("Initial throw A requires actual retained candidate RAM");
    if(caller.target_candidates->count==1)confirm_throw_target(out,caller.target_candidates->ids[0]);
    else {s.area_special_cursor=0;s.phase=FieldSessionPhase::restart_target_choice;
     set_throw_recipient(s,highlighted_throw_recipient(s));
     out.presentation.push_back({ControlPresentationKind::display,static_cast<std::uint8_t>(caller.target_candidates->count+34u)});}
   }
  }
 } else if((caller.caller==BoundaryRestartCaller::throw_in || caller.caller==BoundaryRestartCaller::corner || caller.caller==BoundaryRestartCaller::field_foul) &&
   input.phase==FieldSessionPhase::restart_target_choice) {
  if(!observation.buttons || !caller.target_candidates)throw std::invalid_argument("Throw candidate chooser requires its actual RAM and input");
  const auto pressed=(*observation.buttons)[1];const auto count=caller.target_candidates->count;
  if(pressed&64u) {scan_throw_candidates(s);s.phase=FieldSessionPhase::restart_target_poll;
   out.presentation.push_back({ControlPresentationKind::display,15});}
  else {
   if(pressed&4u) {if(unsigned(s.area_special_cursor)+1u<count)++s.area_special_cursor;}
   else if((pressed&8u) && s.area_special_cursor)--s.area_special_cursor;
   set_throw_recipient(s,highlighted_throw_recipient(s));
   if(pressed&128u)confirm_throw_target(out,highlighted_throw_recipient(s));
  }
 } else if(caller.caller==BoundaryRestartCaller::throw_in && input.phase==FieldSessionPhase::restart_target_poll && f.side==11) {
  std::uint8_t recipient=20;bool found=false;
  for(std::uint8_t id=12;id<22;++id) {
   const auto& player=f.motion[field_motion_index(id)];const auto x=player.x>>8,y=player.y>>8;
   const auto dx=x<f.ball_x?f.ball_x-x:x-f.ball_x,dy=y<f.ball_y?f.ball_y-y:y-f.ball_y;
   if(dx<32 && dy<32){recipient=id;found=true;break;}
  }
  if(!found) {auto& player=f.motion[field_motion_index(recipient)];const auto cell=s.action->cursor;
   player.x=static_cast<std::uint16_t>(((52u+8u*(cell/12u))<<8)|(player.x&255u));
   player.y=static_cast<std::uint16_t>(((84u+8u*(cell%12u))<<8)|(player.y&255u));}
  caller.recipient5fc=recipient;if(s.area_ai_target)s.area_ai_target->recipient=recipient;
  s.phase=FieldSessionPhase::restart_attack_ready;out.presentation.push_back({ControlPresentationKind::script,42});
 } else if(caller.caller==BoundaryRestartCaller::goal_kick && input.phase==FieldSessionPhase::restart_position_ready) {
  s.phase=FieldSessionPhase::restart_formation_ready;
 } else if(caller.caller==BoundaryRestartCaller::goal_kick && input.phase==FieldSessionPhase::restart_formation_ready) {
  if(!content.goal_kick_formation || !observation.random_values)
   throw std::invalid_argument("Goal-kick formation and recipient require original content and current RNG");
  const auto keeper_y=f.side==0?observation.home_keeper_y:observation.away_keeper_y;
  if(!keeper_y)throw std::invalid_argument("Goal kick requires CURRENT keeper Y, never historical kickoff coordinates");
  const auto& cells=*content.goal_kick_formation;
  if(cells[0]!=255 || cells[11]!=255)throw std::invalid_argument("Goal-kick content must preserve keeper coordinates");
  for(unsigned id=1;id<22;++id) {
   if(id==11)continue;
   const auto cell=cells[id%11+(id<11?f.side:(f.side^11u))];if(cell==255)continue;
   if(cell>=240)throw std::invalid_argument("Goal-kick formation has an invalid field cell");
   auto x=static_cast<std::uint8_t>(52u+8u*(cell/12u)),y=static_cast<std::uint8_t>(84u+8u*(cell%12u));
   if(f.side==11){x=static_cast<std::uint8_t>(0u-x);y=static_cast<std::uint8_t>(0u-y);}
   auto& player=f.motion[field_motion_index(static_cast<std::uint8_t>(id))];
   player.x=static_cast<std::uint16_t>((unsigned(x)<<8)|(player.x&255u));
   player.y=static_cast<std::uint16_t>((unsigned(y)<<8)|(player.y&255u));
  }
  f.ball_x=f.keepers[f.side==0?0:1].penalty_duration;f.ball_y=*keeper_y;
  f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
  synchronize_restart_ball_position(s);
  const auto recipient=static_cast<std::uint8_t>(f.side+1u+(f.random_first&15u)%10u);
  const auto receiver=current_pass_receiver_position(f,recipient);
  s.area_ai_target=PhaseSessionState::AreaAiTarget{recipient,receiver.cell,0};
  s.action->action=1;s.recovery->attack_subtype=0;
  s.phase=FieldSessionPhase::restart_attack_ready;
  out.presentation.push_back({ControlPresentationKind::script,40});
 } else if((caller.caller==BoundaryRestartCaller::goal_kick || caller.caller==BoundaryRestartCaller::throw_in) &&
   input.phase==FieldSessionPhase::restart_attack_ready) {
  if(!observation.presentation)throw std::invalid_argument("Restart pre-clock script requires actual postconditions");
  s.phase=FieldSessionPhase::restart_clock_ready;
 } else if((caller.caller==BoundaryRestartCaller::goal_kick || caller.caller==BoundaryRestartCaller::throw_in ||
   caller.caller==BoundaryRestartCaller::corner || caller.caller==BoundaryRestartCaller::field_foul ||
   caller.caller==BoundaryRestartCaller::goal_foul) &&
   input.phase==FieldSessionPhase::restart_clock_ready) {
  if(!observation.random_values)throw std::invalid_argument("Restart clock requires current random provenance");
  const auto elapsed=static_cast<std::uint8_t>(caller.caller==BoundaryRestartCaller::goal_foul?0:caller.caller==BoundaryRestartCaller::goal_kick?12:
   (caller.caller==BoundaryRestartCaller::corner || caller.caller==BoundaryRestartCaller::field_foul)?18:10);
  const auto extra=caller.caller==BoundaryRestartCaller::goal_foul?5u:caller.caller==BoundaryRestartCaller::corner?1u:
   caller.caller==BoundaryRestartCaller::field_foul?4u:2u;
  s.current.clock.extra_time=static_cast<std::uint8_t>(unsigned(s.current.clock.extra_time)+extra);
  f.elapsed=static_cast<std::uint8_t>(unsigned(f.elapsed)+elapsed);
  const auto recovered=advance_keeper_recovery({f.keepers,s.current.shared_recovery_flags,s.current.shared_recovery_timer},elapsed);
  f.keepers=recovered.keepers;s.current.shared_recovery_flags=recovered.shared_flags;s.current.shared_recovery_timer=recovered.shared_timer;
  const auto clock=advance_match_clock(s.current.clock,elapsed,f.random_first);s.current.clock=clock.state;out.clock=clock.continuation;
  s.phase=out.clock==ClockContinuation::period_end?FieldSessionPhase::period_end:
   out.clock==ClockContinuation::added_time_presentation?FieldSessionPhase::restart_clock_added_time:FieldSessionPhase::restart_delivery_ready;
  if(out.clock==ClockContinuation::added_time_presentation)out.presentation.push_back({ControlPresentationKind::display,67});
 } else if((caller.caller==BoundaryRestartCaller::goal_kick || caller.caller==BoundaryRestartCaller::throw_in ||
   caller.caller==BoundaryRestartCaller::corner || caller.caller==BoundaryRestartCaller::field_foul ||
   caller.caller==BoundaryRestartCaller::goal_foul) &&
   input.phase==FieldSessionPhase::restart_clock_added_time) {
  apply_active_added_time_control(s,out.presentation,"Restart active-control added-time acknowledgement remains unobserved");
  s.phase=FieldSessionPhase::restart_delivery_ready;
 } else if((caller.caller==BoundaryRestartCaller::goal_kick || caller.caller==BoundaryRestartCaller::keeper_outlet || caller.caller==BoundaryRestartCaller::throw_in ||
   caller.caller==BoundaryRestartCaller::corner || caller.caller==BoundaryRestartCaller::field_foul) &&
   input.phase==FieldSessionPhase::restart_flight_arrival) {
  if(f.selected_defenders) {
   if(!flight_contact)throw std::invalid_argument("True throw counter0 cannot produce an arrival prefix");
   s.area_defender_cursor=0;s.phase=FieldSessionPhase::restart_contact_wait;
   if(s.special_move_context)out.presentation.push_back({ControlPresentationKind::wait_frames,1});
   validate_phase_session(s);return out;
  } else if(shot_contact) {
   // DD11 restores the approach carry before consulting the CURRENT opposing
   // keeper's physical record+10. No receipt/area pass operation runs here.
   s.phase=s.shot_flight->loose_ball?FieldSessionPhase::restart_shot_loose_pending:
    f.keepers[f.side?0:1].stun?FieldSessionPhase::restart_shot_stunned_keeper_entry:FieldSessionPhase::restart_shot_keeper_entry;
   if(s.shot_flight->loose_ball)out.presentation.push_back({ControlPresentationKind::script,45});
   validate_phase_session(s);return out;
  }
  if(caller.caller!=BoundaryRestartCaller::goal_kick) {
   if(s.area_ai_target->recipient==255) {
    race_restart_free_target(out,content);validate_phase_session(s);return out;
   }
   const auto received=receive_general_pass(s,*s.ball_trajectory,s.area_ai_target->recipient);
   s=received.state;s.ball_trajectory=received.trajectory;
   s.phase=FieldSessionPhase::restart_area_entry;
  } else {
   f.ball_owner=s.area_ai_target->recipient;s.phase=FieldSessionPhase::restart_possession_pending;
   out.presentation.push_back({ControlPresentationKind::script,28});
  }
 } else if((caller.caller==BoundaryRestartCaller::goal_kick || caller.caller==BoundaryRestartCaller::keeper_outlet || caller.caller==BoundaryRestartCaller::throw_in ||
   caller.caller==BoundaryRestartCaller::corner || caller.caller==BoundaryRestartCaller::field_foul ||
   caller.caller==BoundaryRestartCaller::goal_foul) &&
   input.phase==FieldSessionPhase::restart_possession_pending) {
  if(!observation.presentation)throw std::invalid_argument("Restart possession requires actual script28 postconditions");
  s.phase=FieldSessionPhase::restart_control_entry;
 } else if(flight_contact &&
   (input.phase==FieldSessionPhase::restart_contact_wait || input.phase==FieldSessionPhase::restart_contact_next)) {
  if(input.phase==FieldSessionPhase::restart_contact_next) {
   s.phase=FieldSessionPhase::restart_contact_wait;
   if(s.special_move_context)out.presentation.push_back({ControlPresentationKind::wait_frames,1});
  } else if(s.special_move_context) {
   if(!observation.random_values)throw std::invalid_argument("Restart numeric selector7 requires actual current E2/E3 after wait1");
   prepare_restart_contact(out,content);compare_restart_contact(s,content);request_restart_contact_result(out);
  } else prepare_restart_contact(out,content);
 } else if(flight_contact && input.phase==FieldSessionPhase::restart_contact_prepared) {
  if(!observation.presentation)throw std::invalid_argument("Restart defender script7 requires actual postconditions");
  s.phase=FieldSessionPhase::restart_contact_comparison_ready;
 } else if(flight_contact && input.phase==FieldSessionPhase::restart_contact_comparison_ready) {
  if(!observation.random_values)throw std::invalid_argument("Restart comparison requires actual current E2/E3");
  compare_restart_contact(s,content);
 } else if(flight_contact && input.phase==FieldSessionPhase::restart_contact_compared) {
  request_restart_contact_result(out);
 } else if(flight_contact && input.phase==FieldSessionPhase::restart_contact_result) {
  if(!observation.presentation || !observation.random_values)
   throw std::invalid_argument("Restart contact result requires actual script11 and clock observations");
  apply_restart_contact_route(out,acknowledge_general_flight_contact(s,retained_restart_comparison(s),
   s.saved_ball_flight_flag,content,observation.presentation->effect_random_first));
 } else if(flight_contact && input.phase==FieldSessionPhase::restart_contact_added_time) {
  if(!observation.presentation)
   throw std::invalid_argument("Restart contact added-time needs an observed supported acknowledgement");
  apply_active_added_time_control(s,out.presentation,"Restart contact added-time needs an observed supported acknowledgement");
  s.phase=FieldSessionPhase::restart_contact_clock_resumed;
 } else if(flight_contact && input.phase==FieldSessionPhase::restart_contact_clock_resumed) {
  apply_restart_contact_route(out,resume_general_flight_contact_after_clock(s,s.saved_ball_flight_flag,content));
 } else if(flight_contact && input.phase==FieldSessionPhase::restart_ball_recovery) {
  if(!observation.random_values)throw std::invalid_argument("Restart blocked-ball recovery requires actual current E2/E3");
  const auto recovered=recover_general_blocked_pass(s,*s.ball_trajectory,content);
  if(recovered.restart) {
   auto boundary=recovered.state;boundary.ball_trajectory=recovered.trajectory;
   boundary.boundary_restart.reset();boundary.phase=FieldSessionPhase::boundary_restart;
   BoundaryRestartObservation entry{};entry.caller_mode=std::uint8_t{0}; // Actual8C8C LDA#0 before8C8E JSR8CA4.
   out=begin_boundary_restart(boundary,entry,content);
  } else {s=recovered.state;s.ball_trajectory=recovered.trajectory;s.phase=FieldSessionPhase::restart_area_entry;}
 } else throw std::invalid_argument("Unsupported restart continuation operation");
 validate_phase_session(s);return out;
}
BoundaryRestartAdvance begin_boundary_restart(const PhaseSessionState& input,const BoundaryRestartObservation& observation,const ShotContent&) {
 validate_phase_session(input);
 if(input.phase!=FieldSessionPhase::boundary_restart || !input.control || !input.action || !input.recovery ||
    !input.scheduling || !input.experience || !observation.caller_mode)
  throw std::invalid_argument("Boundary entry requires its actual8CA4 caller mode and current contexts");
 const auto& old=input.current.field;
 if(old.ball_x>=48 && old.ball_x<208 && old.ball_y>=80 && old.ball_y<176)
  throw std::invalid_argument("Boundary restart requires an actually out-of-play ball");
 BoundaryRestartAdvance out{input};auto& s=out.state;auto& f=s.current.field;
 if(*observation.caller_mode&1u)f.side^=11u;
 for(auto& p:f.motion)p.status=0;
 // Physical+7 is both the keeper penalty role and current Y-low; +9 is a
 // different byte. CF4F clears+7/+10 while preserving+5/+6/+8/+9.
 for(auto& k:f.keepers){k.stun=0;k.penalty=0;}
 out.keeper_y_low_cleared=true;
 s.area_contact.reset();s.shot_progress.reset();s.pending.reset();
 s.keeper_area.reset();s.area_defense.reset();s.keeper_decision.reset();s.keeper_menu_action.reset();
 s.boundary_restart=BoundaryRestartContext{};
 std::uint8_t script=41;
 if(f.ball_x>=48 && f.ball_x<208) {
  out.boundary=BoundaryRestartKind::throw_in;s.boundary_restart->caller=BoundaryRestartCaller::throw_in;
 } else if((f.ball_x&128u)==(f.side==11?128u:0u)) {
  out.boundary=BoundaryRestartKind::goal_kick;s.boundary_restart->caller=BoundaryRestartCaller::goal_kick;
  f.ball_owner=f.side;f.ball_cell=f.side==0?5:233;
  f.ball_x=static_cast<std::uint8_t>(52u+8u*(f.ball_cell/12u));f.ball_y=static_cast<std::uint8_t>(84u+8u*(f.ball_cell%12u));script=39;
  synchronize_restart_ball_position(s);
 } else {
  out.boundary=BoundaryRestartKind::corner;s.boundary_restart->caller=BoundaryRestartCaller::corner;
  s.recovery->ball_variant=0;script=36;
 }
 s.phase=FieldSessionPhase::restart_options_pending;
 out.presentation.push_back({ControlPresentationKind::script,script});
 validate_phase_session(s);return out;
}
}
