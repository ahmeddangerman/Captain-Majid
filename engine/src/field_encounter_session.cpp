#include "captain/field_encounter_session.hpp"
#include "captain/prepared_attack.hpp"
#include "captain/action_strength.hpp"
#include "captain/defender_selection.hpp"
#include "captain/field_interruption.hpp"
#include "captain/ball_flight_session.hpp"
#include "captain/general_pass_session.hpp"
#include "captain/special_move_phase.hpp"
#include "captain/home_area_shot_session.hpp"
#include <algorithm>
#include <stdexcept>
namespace captain {
std::vector<std::uint8_t> field_one_two_partners(const FieldPhaseState& field) {
 if(field.side || field.ball_owner<1 || field.ball_owner>10)throw std::invalid_argument("One-two human partner list requires a home field carrier");
 const auto& carrier=field.motion[field_motion_index(field.ball_owner)];
 std::vector<std::uint8_t> ids;
 for(std::uint8_t id=1;id<=10;++id) {
  if(id==field.ball_owner)continue;
  const auto& p=field.motion[field_motion_index(id)];
  const auto dx=int(p.x>>8)-int(carrier.x>>8),dy=int(p.y>>8)-int(carrier.y>>8);
  if(dx>-20 && dx<20 && dy>-20 && dy<20)ids.push_back(id);
 }
 return ids;
}
PhaseSessionState prepare_field_encounter_pass_target(const PhaseSessionState& input,const AiPassDefenseContent& content) {
 validate_phase_session(input);
 if(input.phase!=FieldSessionPhase::field_action_handoff || !input.area_ai_target || input.action->action!=1)
  throw std::invalid_argument("Field pass target requires its prepared named/free choice");
 auto s=input;auto& target=*s.area_ai_target;
 if(target.recipient!=255)target.cell=current_pass_receiver_position(s.current.field,target.recipient).cell;
 s.action->auxiliary=0;
 if(s.recovery->attack_subtype&63u)return s;
 auto category=[&](std::uint8_t x,std::uint8_t y)->std::optional<std::uint8_t> {
  const auto fx=static_cast<std::uint8_t>(s.current.field.side==0?x^255u:x);
  if(fx>=96)return {}; //84BE returns nonlocally from selector10.
  const auto fy=static_cast<std::uint8_t>((y&128u)?y^255u:y);
  if(fx<48 || fy<80 || fy>=176)throw std::invalid_argument("Field pass classification is outside its original cell grid");
  const auto cell=((unsigned(fx)-48u)/8u)*12u+(unsigned(fy)-80u)/8u;
  for(const auto& row:content.cells)if(row[0]==cell)return row[1];
  return content.cells[0][1];
 };
 const auto current=category(s.current.field.ball_x,s.current.field.ball_y);
 if(!current || *current)return s;
 const auto destination=category(static_cast<std::uint8_t>(52u+8u*(target.cell/12u)),static_cast<std::uint8_t>(84u+8u*(target.cell%12u)));
 if(destination && *destination && *destination!=4)s.action->auxiliary=128;
 return s;
}
PhaseSessionState begin_field_encounter_pass_flight(const PhaseSessionState& input,const AreaShotFlightPosition& position,
 std::uint8_t distance,const MovementGeometryContent& geometry,const BallVelocityContent& velocity) {
 validate_phase_session(input);
 if(input.phase!=FieldSessionPhase::field_action_handoff || !input.area_ai_target ||
    (input.action->action!=1 && input.action->action!=3) || !(input.control->last_carrier_cell&128u))
  throw std::invalid_argument("Prepared field flight requires its completed8170 operation");
 auto s=input;const auto& f=s.current.field;
 // DFD9 runs E059 after field movement, immediately before counter255/E73E.
 if(s.action->action==3)s.area_ai_target->cell=current_pass_receiver_position(f,s.area_ai_target->recipient).cell;
 const auto target=s.area_ai_target->cell;
 s.human_defense_choices.reset();s.area_contact.reset();s.saved_ball_flight_flag=1;
 s.shot_flight=ShotFlightContext{distance,target,static_cast<std::uint8_t>(s.action->action==1 && (s.action->auxiliary&128u)?38:255),false};
 BallTrajectoryContext t{static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|position.x_fraction),
  static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|position.y_fraction),position.prior_vx,position.prior_vy,s.recovery->x_jitter_control,1};
 s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);s.current.field.elapsed=0;
 if(f.ball_cell==target)s.phase=FieldSessionPhase::ordinary_pass_flight_arrival;
 else {
  t.direction=calculate_player_direction({t.x,t.y,target,0},f.ball_cell,geometry);
  const auto v=calculate_ball_velocity(t.direction,velocity);t.vx=v.x;t.vy=v.y;
  s.recovery->x_jitter_control=t.direction;s.phase=FieldSessionPhase::ordinary_pass_flight_ready;
 }
 s.ball_trajectory=t;validate_phase_session(s);return s;
}
PhaseSessionState begin_field_encounter_one_two_return(const PhaseSessionState& input,
 const MovementGeometryContent& geometry,const BallVelocityContent& velocity) {
 validate_phase_session(input);
 if(input.phase!=FieldSessionPhase::ordinary_pass_flight_arrival || input.action->action!=3 ||
    input.current.field.selected_defenders || !input.area_ai_target || !input.shot_flight || !input.ball_trajectory)
  throw std::invalid_argument("One-two return requires its completed first-leg flight");
 const auto returned=prepare_general_one_two_return(input,input.area_ai_target->recipient);auto s=returned.state;
 auto t=*input.ball_trajectory;s.current.field.ball_x=static_cast<std::uint8_t>(t.x>>8);s.current.field.ball_y=static_cast<std::uint8_t>(t.y>>8);
 s.area_ai_target=PhaseSessionState::AreaAiTarget{returned.recipient,returned.destination,0};
 s.shot_flight->destination=returned.destination;s.shot_flight->counter=255;
 if(s.current.field.ball_cell==returned.destination)s.phase=FieldSessionPhase::ordinary_pass_flight_arrival;
 else {
  t.direction=calculate_player_direction({t.x,t.y,returned.destination,0},s.current.field.ball_cell,geometry);
  const auto v=calculate_ball_velocity(t.direction,velocity);t.vx=v.x;t.vy=v.y;
  s.recovery->x_jitter_control=t.direction;s.phase=FieldSessionPhase::ordinary_pass_flight_ready;
 }
 s.ball_trajectory=t;validate_phase_session(s);return s;
}
namespace {
void contexts(const PhaseSessionState& s,bool ordinary=true) {
 if(!s.action || !s.recovery || !s.control || !s.scheduling || !s.experience ||
    (s.current.field.side!=0 && s.current.field.side!=11) || (ordinary && s.action->action>3) ||
    s.current.field.ball_owner<=s.current.field.side || s.current.field.ball_owner>s.current.field.side+10 ||
    (ordinary && (s.recovery->attack_subtype&64u)!=0))
  throw std::invalid_argument("Field encounter requires its current carrier/action contexts");
}
void prefix(const PhaseSessionState& s,bool active,bool ordinary=true) {
 contexts(s,ordinary);const auto& f=s.current.field;const auto count=f.selected_defenders;
 if(!s.human_defense_choices || count>(f.side==0?5:4) || (active && (!count || s.area_defender_cursor>=count)))
  throw std::invalid_argument("Field encounter requires its bounded canonical defender prefix");
 for(unsigned i=0;i<count;++i) {
  const auto id=s.scheduling->selected_ids[i],action=s.human_defense_choices->actions[i];
  if((f.side==0?(id<12 || id>21):(id<1 || id>10)) || (action>2 && action!=6) || s.human_defense_choices->subtypes[i]>=64)
   throw std::invalid_argument("Field encounter choices contain an unsupported defender/action");
 }
}
void phase(const PhaseSessionState& s,FieldSessionPhase expected) {
 if(s.phase!=expected)throw std::invalid_argument("Field encounter operation has the wrong original checkpoint");
 validate_phase_session(s);
}
FieldEncounterAdvance checked(FieldEncounterAdvance result) {validate_phase_session(result.state);return result;}
void clear_active(PhaseSessionState& s) {s.area_contact.reset();s.human_defense_choices.reset();}
void advance_field_movement(PhaseSessionState& s,const ShotContent& content) {
 if(!content.movement)throw std::invalid_argument("Field movement requires original content");
 s.current.field=advance_field_phase(s.current.field,content.field_players,*content.movement).state;
 // C606 and its ownership continuation reuse32/33 as pointer scratch.
 // The prepared-strength alias no longer represents that physical word.
 if(s.special_move_context)s.special_move_context->prepared_strength32.reset();
}
void reset_unused_prefix(PhaseSessionState& s) {if(!s.current.field.selected_defenders)s.scheduling->selected_ids.fill(0);}
FieldEncounterAdvance period(FieldEncounterAdvance result) {
 auto& s=result.state;clear_active(s);s.area_ai_target.reset();s.phase=FieldSessionPhase::period_end;
 result.boundary=FieldEncounterBoundary::period_end;return checked(std::move(result));
}
FieldRestartDecision interruption_route(const FieldPhaseState& f) {
 const bool area=in_field_goal_area(f.ball_x,f.ball_y);
 return {area && (f.ball_x<80?0:11)!=f.side?FieldRestartRoute::goal_area_restart:FieldRestartRoute::field_restart,0};
}
bool special_block_result(const PhaseSessionState& s) {
 return !s.action->action && !s.area_contact->defense_action && (s.area_contact->defense_subtype&127u)==1;
}
void spend_special_block_energy(PhaseSessionState& s) {
 // Actual81ED..8222 bypasses8FF3's side0 exemption and calls8FFB directly.
 auto& defender=s.current.field.roster[s.recovery->opposing_player];
 const auto spent=calculate_energy({defender.stamina,80,defender.type,s.current.field.side,
  s.action->action,s.recovery->attack_subtype,false,false});
 defender.stamina=spent.stamina;s.area_contact->cost=spent.cost;
 if(s.special_move_context)s.special_move_context->move_cost43f=spent.cost;
}
FieldEncounterAdvance contact_continuation(const PhaseSessionState& input,const ShotContent& content) {
 FieldEncounterAdvance result{input};auto& s=result.state;auto& f=s.current.field;
 const auto code=s.area_sequence_result,id=s.recovery->opposing_player;
 if(code<2) {
  ++s.area_defender_cursor;s.area_contact.reset();
  const bool complete=s.area_defender_cursor==f.selected_defenders;
  s.phase=complete?FieldSessionPhase::field_prefix_done:FieldSessionPhase::field_contact_ready;
  result.boundary=complete?FieldEncounterBoundary::prefix_done:FieldEncounterBoundary::next_defender;
 } else if(code==2) {
  if(special_block_result(s))spend_special_block_energy(s);
  f.selected_defenders=0;s.phase=FieldSessionPhase::field_ball_recovery;result.boundary=FieldEncounterBoundary::ball_recovery;
 } else if(code==3) {
  if(!content.movement)throw std::invalid_argument("Field steal requires original movement content");
  // The direct field caller moves before8E6E changes the carrier/side.
  advance_field_movement(s,content);
  if(special_block_result(s)) {
   spend_special_block_energy(s);f.selected_defenders=0;s.phase=FieldSessionPhase::field_ball_recovery;
   result.boundary=FieldEncounterBoundary::ball_recovery;
  } else {
   f.ball_owner=id;f.side=id<11?0:11;clear_active(s);s.phase=FieldSessionPhase::player_control;
   result.boundary=FieldEncounterBoundary::control;
  }
 } else {
  s.phase=FieldSessionPhase::field_restart_pending;result.boundary=FieldEncounterBoundary::restart;
  result.field_restart=interruption_route(f);
 }
 return checked(std::move(result));
}
}
bool field_encounter_needs_acknowledgement(FieldSessionPhase p) {
 return p==FieldSessionPhase::field_attack_presentation || p==FieldSessionPhase::field_contact_result ||
  p==FieldSessionPhase::field_contact_added_time || p==FieldSessionPhase::field_prefix_added_time;
}
void require_ordinary_field_encounter_defense(const PhaseSessionState& s,std::uint8_t id,std::uint8_t action,const ShotContent& content) {
 if(id==0 || id==11 || id>21 || (action>2 && action!=6))throw std::invalid_argument("Invalid ordinary field defense choice");
 if(action==6)return;
 const auto type=s.current.field.roster[id].type;
 const auto teammate_present=[&](std::optional<std::uint8_t> teammate) {
  if(!teammate)return true;
  for(unsigned player=1;player<=10;++player)if(s.current.field.roster[player].type==*teammate)return true;
  return false;
 };
 if(action==2) {
  if(!content.area_defense_menu || !content.area_defense_menu->special_options ||
     type>=content.area_defense_menu->special_options->field_action2.size())
   throw std::invalid_argument("Missing original field action2 special-option rules");
  const auto& rule=content.area_defense_menu->special_options->field_action2[type];
  if(rule && teammate_present(rule->teammate_type))throw std::invalid_argument("Field defensive special chooser remains pending");
 } else {
  if(!content.ai_pass_defense)throw std::invalid_argument("Missing original field tackle/block special-option rules");
  const auto& rules=action==0?content.ai_pass_defense->block_options:content.ai_pass_defense->tackle_options;
  if(type>=rules.size())throw std::invalid_argument("Missing field defensive raw-type option entry");
  const auto& rule=rules[type];if(rule && teammate_present(rule->teammate_type))throw std::invalid_argument("Field defensive special chooser remains pending");
 }
}
namespace {
std::uint8_t field_ai_candidate_type(const FieldPhaseState& field,std::uint8_t id,const PlayerProfileMappings& profiles) {
 const auto type=field.roster[id].type;if(type)return type;
 const auto slot=profiles.generic_slot_offsets[id-11];
 if(slot>=profiles.team_types.size())throw std::invalid_argument("Missing generic field candidate team profile");
 return profiles.team_types[slot];
}
}
SpecialMoveChoice choose_field_encounter_defense_choice(const PhaseSessionState& s,std::uint8_t id,const ShotContent& content) {
 if(!content.special_moves)return {choose_field_encounter_defense(s,id,content),0};
 const auto& f=s.current.field;
 if(f.side!=0 || id<12 || id>21 || !content.ai_pass_defense)
  throw std::invalid_argument("Field AI defense requires an opposing field player and original candidate content");
 const auto& p=f.roster[id];
 const auto candidate=choose_ai_pass_defense_candidate(field_ai_candidate_type(f,id,content.field_players),
  static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),f.ball_x,f.ball_y,
  f.random_first,*content.ai_pass_defense).candidate;
 if(candidate==3)return {1,5}; //86E0 owns this direct pair without8D58.
 if(candidate>2)throw std::invalid_argument("Field AI defense candidate belongs to a different original caller");
 const auto action=static_cast<std::uint8_t>(candidate==0?1:candidate==1?2:0);
 const auto options=session_special_move_options(s,id,SpecialMoveNamespace::field_defense,action,content);
 return {action,options.empty()?std::uint8_t{0}:options.front()};
}
std::uint8_t choose_field_encounter_defense(const PhaseSessionState& s,std::uint8_t id,const ShotContent& content) {
 if(content.special_moves) {
  const auto choice=choose_field_encounter_defense_choice(s,id,content);
  if(choice.raw_subtype)throw std::invalid_argument("Nonzero field AI subtype requires the typed choice API");
  return choice.action;
 }
 const auto& f=s.current.field;
 if(f.side!=0 || id<12 || id>21 || !content.ai_pass_defense)
  throw std::invalid_argument("Field AI defense requires an opposing field player and original candidate content");
 const auto& p=f.roster[id];auto type=p.type;
 if(!type) {
  const auto slot=content.field_players.generic_slot_offsets[id-11];
  if(slot>=content.field_players.team_types.size())throw std::invalid_argument("Missing generic field defender team profile");
  type=content.field_players.team_types[slot];
 }
 const auto choice=choose_ai_pass_defense_candidate(type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),
  f.ball_x,f.ball_y,f.random_first,*content.ai_pass_defense);
 if(choice.candidate>2)throw std::invalid_argument("Special field AI defense remains pending");
 const auto action=static_cast<std::uint8_t>(choice.candidate==0?1:choice.candidate==1?2:0);
 require_ordinary_field_encounter_defense(s,id,action,content);return action;
}
FieldEncounterAdvance choose_field_encounter_attack(const PhaseSessionState& input,const ShotContent& content) {
 phase(input,FieldSessionPhase::field_defense_menu);prefix(input,false,false);
 const auto& f=input.current.field;const auto& p=f.roster[f.ball_owner];
 if(f.side!=11 || !content.ai_field_choice || !content.ai_area_choice)
  throw std::invalid_argument("Field AI carrier requires original field candidate/recipient content");
 const auto flags=static_cast<std::uint8_t>(p.stamina),alternate=static_cast<std::uint8_t>(p.stamina>>8);
 const auto choice=p.type?choose_ai_field_candidate(p.type,flags,alternate,f.ball_x,f.ball_y,f.random_first,*content.ai_field_choice):
  choose_generic_ai_field_candidate(f.ball_owner,flags,alternate,f.ball_x,f.ball_y,f.random_first,content.field_players,*content.ai_field_choice);
 std::array<std::array<std::uint8_t,2>,10> teammates{};
 for(unsigned id=12;id<=21;++id){const auto& m=f.motion[field_motion_index(static_cast<std::uint8_t>(id))];teammates[id-12]={static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8)};}
 FieldEncounterAdvance out{input};auto& s=out.state;s.area_ai_target.reset();s.recovery->attack_subtype=0;
 if(content.special_moves) {
  const auto first=[&](std::uint8_t action) {
   const auto options=session_special_move_options(s,f.ball_owner,SpecialMoveNamespace::field_attack,action,content);
   return options.empty()?std::uint8_t{0}:options.front();
  };
  if(choice.candidate==0 || choice.candidate==1) {
   s.action->action=0;
   //87DF optionally bypasses8A3F;87E9 always establishes the ordinary
   // shot/variant before the ordered catalog can replace its subtype.
   s.recovery->attack_subtype=s.recovery->ball_variant;
   if(choice.candidate==1 || (f.random_first&32u)) {
    const auto special=first(0);if(special)s.recovery->attack_subtype=special;
   }
  } else if(choice.candidate==3) {
   s.action->action=2;s.recovery->attack_subtype=first(2);
  } else if(choice.candidate==2) {
   auto type=field_ai_candidate_type(f,f.ball_owner,content.field_players);if(flags&128u)type=alternate;
   const auto row=content.ai_field_choice->recipient_profile_rows[type];
   if(row>=content.ai_area_choice->recipient_rows.size())throw std::invalid_argument("Missing field AI recipient row");
   const auto target=choose_ai_area_recipient(content.ai_area_choice->recipient_rows[row][f.random_first&7u],
    f.ball_owner,f.ball_x,f.random_first,f.random_second,teammates);
   s.current.field.random_first=target.random_first;
   if(target.recipient) {
    if(!target.cell || *target.cell>=240)throw std::invalid_argument("Field AI recipient is outside the field");
    s.action->action=1;s.area_ai_target=PhaseSessionState::AreaAiTarget{*target.recipient,*target.cell};
    s.recovery->attack_subtype=first(1);
   } else s.action->action=2; //89B5 skips the dribble catalog on this return.
  } else if(choice.candidate==4) {
   s.action->action=3;s.recovery->attack_subtype=first(3);
   if(!s.recovery->attack_subtype) {
    const auto recipient=choose_ordinary_one_two_recipient(f.ball_owner,f.ball_x,f.ball_y,teammates);
    if(recipient) {
     const auto& partner=f.motion[field_motion_index(*recipient)];
     const auto cell=field_cell_at(static_cast<std::uint8_t>(partner.x>>8),static_cast<std::uint8_t>(partner.y>>8));
     if(cell>=240)throw std::invalid_argument("Field one-two partner is outside the field");
     s.area_ai_target=PhaseSessionState::AreaAiTarget{*recipient,cell};
    } else {s.action->action=2;s.recovery->attack_subtype=first(2);}
   }
  } else if(choice.candidate==5 || choice.candidate==6) {
   s.action->action=0;s.recovery->attack_subtype=static_cast<std::uint8_t>(choice.candidate+7u);
  } else throw std::invalid_argument("Field AI story prelude requires its separate original continuation");
  s.action->menu_route=0;out.boundary=FieldEncounterBoundary::attack_chosen;return checked(std::move(out));
 }
 if(choice.candidate==1) {
  if(!content.ai_keeper_choice || p.type>=content.ai_keeper_choice->special_options.size() ||
     content.ai_keeper_choice->special_options[p.type]!=std::array<std::uint8_t,2>{0,0})
   throw std::invalid_argument("Field shot special-option pointer is missing or nonempty");
  s.action->action=0;
 } else if(choice.candidate==3) {
  if(!content.ai_field_choice->empty_action2_options || p.type>=content.ai_field_choice->empty_action2_options->size() ||
     (*content.ai_field_choice->empty_action2_options)[p.type]!=1)
   throw std::invalid_argument("Field dribble special-option rules are missing or nonempty");
  s.action->action=2;
 } else if(choice.candidate==2) {
  const auto plan=p.type?plan_ai_field_pass_candidate(p.type,flags,alternate,f.ball_owner,f.ball_x,f.ball_y,f.random_first,f.random_second,
   teammates,*content.ai_field_choice,*content.ai_area_choice):
   plan_generic_ai_field_pass(f.ball_owner,flags,alternate,f.ball_x,f.ball_y,f.random_first,f.random_second,teammates,content.field_players,*content.ai_field_choice,*content.ai_area_choice);
  s.action->action=plan.action;s.recovery->attack_subtype=plan.subtype;s.current.field.random_first=plan.random_first;
  if(plan.recipient && plan.cell)s.area_ai_target=PhaseSessionState::AreaAiTarget{*plan.recipient,*plan.cell};
 } else if(choice.candidate==4) {
  if(!content.field_encounter_one_two_options || p.type>=content.field_encounter_one_two_options->size() ||
     (*content.field_encounter_one_two_options)[p.type]!=1)
   throw std::invalid_argument("Field one-two special-option rules are missing or nonempty");
  const auto recipient=choose_ordinary_one_two_recipient(f.ball_owner,f.ball_x,f.ball_y,teammates);
  if(!recipient)throw std::invalid_argument("Field one-two has no eligible ordinary partner");
  const auto& partner=f.motion[field_motion_index(*recipient)];
  const auto target=field_cell_at(static_cast<std::uint8_t>(partner.x>>8),static_cast<std::uint8_t>(partner.y>>8));
  if(target>=240)throw std::invalid_argument("Field one-two partner is outside the field");
  s.action->action=3;s.area_ai_target=PhaseSessionState::AreaAiTarget{*recipient,target};
 } else throw std::invalid_argument("Unsupported original field AI carrier candidate");
 s.action->menu_route=0;out.boundary=FieldEncounterBoundary::attack_chosen;return checked(std::move(out));
}
FieldEncounterAdvance prepare_field_encounter_attack(const PhaseSessionState& input,const ShotContent& content) {
 phase(input,FieldSessionPhase::field_defense_menu);prefix(input,false);
 if(!content.field_encounter_comparison || !content.field_encounter_flow)
  throw std::invalid_argument("General field encounter requires original raw selector0 and flow content");
 FieldEncounterAdvance out{input};auto& s=out.state;auto& f=s.current.field;const auto& actor=f.roster[f.ball_owner];
 const auto prepared=prepare_attacking_action({{f.ball_owner,actor.type,static_cast<std::uint8_t>(actor.stamina),
  static_cast<std::uint8_t>(actor.stamina>>8),actor.level},s.action->action,s.recovery->ball_variant,s.recovery->attack_subtype,f.side,
  f.selected_defenders,f.random_first,f.random_second,false},content.field_players,content.attack);
 f.roster[f.ball_owner].stamina=prepared.energy.stamina;s.action->power=prepared.action_power.power;
 s.action->move_effect=prepared.preparation.move_effect;s.action->move_flags=prepared.move_flags;
 s.recovery->attack_subtype=prepared.action_power.subtype;s.area_contact.reset();
 if(s.special_move_context || content.special_moves) {
  if(!s.special_move_context)s.special_move_context=SpecialMoveSessionContext{};
  s.special_move_context->prepared_strength32=prepared.action_power.base;
  s.special_move_context->move_cost43f=prepared.energy.cost;
 }
 s.phase=FieldSessionPhase::field_attack_prepared;out.boundary=FieldEncounterBoundary::attack_prepared;return checked(std::move(out));
}
FieldEncounterAdvance initialize_field_encounter_prefix(const PhaseSessionState& input) {
 phase(input,FieldSessionPhase::field_attack_prepared);prefix(input,false);
 FieldEncounterAdvance out{input};auto& s=out.state;const auto count=s.current.field.selected_defenders;
 //8223 stops at the first owning raw type, even when its remaining guards
 // fail. When selected, all three physical prefix arrays move together.
 for(unsigned i=0;i<count;++i) {
  const auto type=s.current.field.roster[s.scheduling->selected_ids[i]].type;
  if(type!=20 && type!=73)continue;
  if(!s.action->action && !s.human_defense_choices->actions[i] && s.human_defense_choices->subtypes[i]==1) {
   std::swap(s.scheduling->selected_ids[i],s.scheduling->selected_ids[count-1u]);
   std::swap(s.human_defense_choices->actions[i],s.human_defense_choices->actions[count-1u]);
   std::swap(s.human_defense_choices->subtypes[i],s.human_defense_choices->subtypes[count-1u]);
  }
  break;
 }
 if(!count) {s.control->last_carrier_cell=0;s.phase=FieldSessionPhase::field_prefix_done;out.boundary=FieldEncounterBoundary::prefix_done;}
 else {s.area_defender_cursor=0;s.control->last_carrier_cell=static_cast<std::uint8_t>((s.current.field.random_first&7u)%count);
  s.phase=FieldSessionPhase::field_contact_ready;out.boundary=FieldEncounterBoundary::contact_ready;}
 return checked(std::move(out));
}
FieldEncounterAdvance prepare_field_encounter_contact(const PhaseSessionState& input,const ShotContent& content) {
 phase(input,FieldSessionPhase::field_contact_ready);prefix(input,true);
 FieldEncounterAdvance out{input};auto& s=out.state;auto& f=s.current.field;
 const auto cursor=s.area_defender_cursor,flag=s.control->last_carrier_cell;
 if(s.action->action!=2 && !(flag&128u) && flag==cursor) {
  if(!content.field_encounter_flow)throw std::invalid_argument("Field attack presentation requires original script content");
  s.phase=FieldSessionPhase::field_attack_presentation;out.boundary=FieldEncounterBoundary::attack_presentation;
  out.presentation.push_back({ControlPresentationKind::script,content.field_encounter_flow->attack_scripts[s.action->action]});
  return checked(std::move(out));
 }
 const auto action=s.human_defense_choices->actions[cursor];
 if(action==6) {
  ++s.area_defender_cursor;const bool complete=s.area_defender_cursor==f.selected_defenders;
  s.phase=complete?FieldSessionPhase::field_prefix_done:FieldSessionPhase::field_contact_ready;
  out.boundary=complete?FieldEncounterBoundary::prefix_done:FieldEncounterBoundary::next_defender;return checked(std::move(out));
 }
 if(!content.field_encounter_comparison)throw std::invalid_argument("Field defender preparation requires raw comparison content");
 const auto id=s.scheduling->selected_ids[cursor];const auto& player=f.roster[id];
 const auto raw_subtype=s.human_defense_choices->subtypes[cursor];
 //80A8 temporarily selects ordinary block stats for subtype1 against a
 // nonshot.80BF restores the canonical raw byte before this80C2 return.
 const auto stat_subtype=static_cast<std::uint8_t>(action==0 && raw_subtype==1 && s.action->action!=0?0:raw_subtype);
 const auto prepared=prepare_profiled_field_defender({id,player.type,static_cast<std::uint8_t>(player.stamina),
  static_cast<std::uint8_t>(player.stamina>>8),player.level},content.field_players,action,s.recovery->ball_variant,
  stat_subtype,content.defense);
 const auto energy=calculate_energy({player.stamina,prepared.stamina_cost,player.type,f.side,s.action->action,
  s.recovery->attack_subtype,true,false});
 f.roster[id].stamina=energy.stamina;s.recovery->opposing_player=id;
 s.area_contact=AreaContactContext{cursor,action,raw_subtype,prepared.move_effect,prepared.base_strength,energy.cost,0,0,0,0,energy.weakened};
 if(s.special_move_context || content.special_moves) {
  if(!s.special_move_context)s.special_move_context=SpecialMoveSessionContext{};
  auto& context=*s.special_move_context;
  context.prepared_strength32=prepared.base_strength;context.move_cost43f=energy.cost;
  context.defense_subtype43e=raw_subtype;context.defense_effect445=prepared.move_effect;
 }
 s.phase=FieldSessionPhase::field_contact_prepared;out.boundary=FieldEncounterBoundary::contact_prepared;return checked(std::move(out));
}
PhaseSessionState apply_field_encounter_presentation(const PhaseSessionState& input,const FieldEncounterPresentation& capture) {
 if(!input.control || !input.experience)throw std::invalid_argument("Field presentation needs represented control and XP aliases");
 auto s=input;s.control->facing=capture.facing;s.control->motion_requested=capture.motion;
 if(capture.display_flags)s.experience->totals[10]=static_cast<std::uint16_t>((s.experience->totals[10]&255u)|(unsigned(*capture.display_flags)<<8));
 return s;
}
FieldEncounterAdvance acknowledge_field_encounter_attack(const PhaseSessionState& input,const FieldEncounterPresentation& capture) {
 phase(input,FieldSessionPhase::field_attack_presentation);contexts(input);
 FieldEncounterAdvance out{apply_field_encounter_presentation(input,capture)};auto& s=out.state;
 s.recovery->ball_variant=s.action->move_effect&3u;
 if(!s.recovery->ball_variant)s.recovery->ball_variant=static_cast<std::uint8_t>((s.current.field.random_first&1u)+1u);
 s.control->last_carrier_cell|=128u;s.phase=s.current.field.selected_defenders?FieldSessionPhase::field_contact_ready:FieldSessionPhase::field_action_handoff;
 out.boundary=s.current.field.selected_defenders?FieldEncounterBoundary::contact_ready:FieldEncounterBoundary::dispatch_ready;return checked(std::move(out));
}
FieldEncounterAdvance compare_field_encounter_contact(const PhaseSessionState& input,const ShotContent& content) {
 phase(input,FieldSessionPhase::field_contact_prepared);prefix(input,true);
 if(!input.area_contact || !content.field_encounter_comparison)throw std::invalid_argument("Field comparison requires its prepared contact and raw content");
 FieldEncounterAdvance out{input};auto& s=out.state;auto& c=*s.area_contact;const auto& f=s.current.field;
 const auto compared=compare_defender_contact(configure_field_encounter_comparison({s.action->power,c.defender_power,f.random_first,
  f.random_second,0,0,c.weakened,false,0,s.recovery->opposing_player,c.defense_subtype,{}},
  s.action->action,c.defense_action,s.recovery->opposing_player,*content.field_encounter_comparison));
 c.strength=compared.strength;c.loss=compared.loss;c.score=compared.score;c.result=compared.result_code;c.defense_subtype=compared.subtype;
 if(s.special_move_context || content.special_moves) {
  if(!s.special_move_context)s.special_move_context=SpecialMoveSessionContext{};
  s.special_move_context->prepared_strength32=compared.defender_power;
  s.special_move_context->defense_subtype43e=compared.subtype;
 }
 s.area_sequence_result=c.result;s.phase=FieldSessionPhase::field_contact_compared;out.boundary=FieldEncounterBoundary::contact_compared;
 return checked(std::move(out));
}
FieldEncounterAdvance postcheck_field_encounter_contact(const PhaseSessionState& input) {
 phase(input,FieldSessionPhase::field_contact_compared);prefix(input,true);
 if(!input.area_contact)throw std::invalid_argument("Field postcheck requires the raw comparison");
 FieldEncounterAdvance out{input};auto& s=out.state;auto& f=s.current.field;auto& c=*s.area_contact;
 if(!(s.control->last_carrier_cell&128u)) {
  FieldInterruptionState status{};status.status[0]=f.keepers[0].stun;status.status[11]=f.keepers[1].stun;
  for(unsigned id=1;id<22;++id)if(id!=11)status.status[id]=f.motion[field_motion_index(static_cast<std::uint8_t>(id))].status;
  status.keeper_penalties={f.keepers[0].penalty,f.keepers[1].penalty};
  const auto checked_result=resolve_field_interruption({c.result,f.selected_defenders,s.recovery->opposing_player,c.defense_action,
   f.side,f.ball_x,f.ball_y,f.random_first,status});
  c.result=checked_result.result_code;
  if(checked_result.triggered) {
   f.keepers[0].stun=checked_result.state.status[0];f.keepers[1].stun=checked_result.state.status[11];
   for(unsigned id=1;id<22;++id)if(id!=11)f.motion[field_motion_index(static_cast<std::uint8_t>(id))].status=checked_result.state.status[id];
   for(unsigned i=0;i<2;++i)f.keepers[i].penalty=checked_result.state.keeper_penalties[i];
  }
 }
 s.area_sequence_result=c.result;s.phase=FieldSessionPhase::field_contact_result;out.boundary=FieldEncounterBoundary::contact_result;
 out.presentation.push_back({ControlPresentationKind::script,0});return checked(std::move(out));
}
FieldEncounterAdvance finish_field_encounter_contact(const PhaseSessionState& input,const ShotContent& content) {
 phase(input,FieldSessionPhase::field_contact_result);prefix(input,true);
 if(!input.area_contact || !content.experience || !content.contact)throw std::invalid_argument("Field result requires its captured contact/XP/clock content");
 FieldEncounterAdvance out{input};auto& s=out.state;const auto& c=*s.area_contact;
 if(c.result==4)return contact_continuation(s,content);
 const auto rewarded=c.result<2?s.current.field.ball_owner:s.recovery->opposing_player;
 s.experience=award_player_experience(*s.experience,s.current.field.roster[rewarded].type,c.result<2?1:2,*content.experience).state;
 if(c.result==1)s.action->power=reduce_action_strength(s.action->power,c.loss);
 const auto clock=apply_contact_prelude({s.current,s.recovery->opposing_player,c.defense_action,c.result<2},*content.contact);
 s.current=clock.state;out.clock=clock.clock.continuation;
 if(out.clock==ClockContinuation::period_end)return period(std::move(out));
 if(out.clock==ClockContinuation::added_time_presentation) {s.phase=FieldSessionPhase::field_contact_added_time;out.boundary=FieldEncounterBoundary::added_time;
  out.presentation.push_back({ControlPresentationKind::display,67});return checked(std::move(out));}
 return contact_continuation(s,content);
}
FieldEncounterAdvance acknowledge_field_encounter_result(const PhaseSessionState& input,
 const FieldEncounterPresentation& observation,const ShotContent& content) {
 phase(input,FieldSessionPhase::field_contact_result);prefix(input,true);
 if(!input.area_contact)throw std::invalid_argument("Field script0 requires its actual pending comparison");
 const auto effect=input.action->move_effect;
 if((effect&252u)>=132u && !observation.effect_random_first)
  throw std::invalid_argument("Field script0 requires its actual single F3 invocation sample");
 auto state=apply_field_encounter_presentation(input,observation);
 if(observation.effect_random_first) {
  const auto id=state.recovery->opposing_player;
  // Both8677 and the area's822C call the same8138/8150 arithmetic.8677
  // always reads444 and targets442, independently of the comparison result.
  state.current.field.roster[id].stamina=apply_home_area_shot_presentation_effect(
   state.current.field.roster[id].stamina,effect,*observation.effect_random_first).stamina;
 }
 return finish_field_encounter_contact(state,content);
}
FieldEncounterAdvance resume_field_encounter_contact_after_clock(const PhaseSessionState& input,const ShotContent& content) {
 phase(input,FieldSessionPhase::field_contact_added_time);prefix(input,true);
 if(input.current.clock.script_flags&128u)throw std::invalid_argument("Field added-time E233 active-control presentation remains unobserved");
 if(!input.area_contact || input.area_sequence_result>3)throw std::invalid_argument("Field clock resume lost its completed result");
 return contact_continuation(input,content);
}
FieldEncounterAdvance advance_field_encounter_prefix_clock(const PhaseSessionState& input,const ShotContent& content) {
 phase(input,FieldSessionPhase::field_prefix_done);prefix(input,false);
 const bool empty=input.current.field.selected_defenders==0;
 if(!content.area_prefix_elapsed || (empty && !content.field_encounter_flow))throw std::invalid_argument("Field prefix timing requires original full/empty tables");
 FieldEncounterAdvance out{input};auto& s=out.state;
 const auto elapsed=empty?content.field_encounter_flow->empty_elapsed[s.action->action]:(*content.area_prefix_elapsed)[s.action->action];
 s.current.field.elapsed=static_cast<std::uint8_t>(unsigned(s.current.field.elapsed)+elapsed);
 const auto recovered=advance_keeper_recovery({s.current.field.keepers,s.current.shared_recovery_flags,s.current.shared_recovery_timer},elapsed);
 s.current.field.keepers=recovered.keepers;s.current.shared_recovery_flags=recovered.shared_flags;s.current.shared_recovery_timer=recovered.shared_timer;
 const auto clock=advance_match_clock(s.current.clock,elapsed,s.current.field.random_first);s.current.clock=clock.state;out.clock=clock.continuation;
 if(out.clock==ClockContinuation::period_end)return period(std::move(out));
 if(out.clock==ClockContinuation::added_time_presentation){s.phase=FieldSessionPhase::field_prefix_added_time;out.boundary=FieldEncounterBoundary::added_time;
  out.presentation.push_back({ControlPresentationKind::display,67});return checked(std::move(out));}
 if(empty)s.control->last_carrier_cell=0;
 s.phase=FieldSessionPhase::field_dispatch_ready;out.boundary=FieldEncounterBoundary::dispatch_ready;return checked(std::move(out));
}
FieldEncounterAdvance resume_field_encounter_prefix_after_clock(const PhaseSessionState& input,const ShotContent&) {
 phase(input,FieldSessionPhase::field_prefix_added_time);prefix(input,false);
 if(input.current.clock.script_flags&128u)throw std::invalid_argument("Field prefix E233 active-control presentation remains unobserved");
 FieldEncounterAdvance out{input};
 if(!out.state.current.field.selected_defenders)out.state.control->last_carrier_cell=0;
 out.state.phase=FieldSessionPhase::field_dispatch_ready;out.boundary=FieldEncounterBoundary::dispatch_ready;return checked(std::move(out));
}
FieldEncounterAdvance dispatch_field_encounter(const PhaseSessionState& input,const ShotContent& content) {
 phase(input,FieldSessionPhase::field_dispatch_ready);prefix(input,false);
 if(!content.movement)throw std::invalid_argument("Field dispatch requires movement content");
 FieldEncounterAdvance out{input};auto& s=out.state;advance_field_movement(s,content);
 s.area_contact.reset();if(s.action->action==2)s.human_defense_choices.reset();
 s.phase=s.action->action==2?FieldSessionPhase::player_control:FieldSessionPhase::field_action_handoff;
 out.boundary=s.action->action==2?FieldEncounterBoundary::control:FieldEncounterBoundary::dispatch_ready;return checked(std::move(out));
}
FieldEncounterAdvance recover_field_encounter_ball(const PhaseSessionState& input,const ShotContent& content) {
 phase(input,FieldSessionPhase::field_ball_recovery);contexts(input);
 if(!content.movement)throw std::invalid_argument("Field loose recovery requires movement content");
 FieldEncounterAdvance out{input};auto& s=out.state;auto& f=s.current.field;
 const auto ball=jitter_loose_ball(f.ball_x,f.ball_y,f.random_first,f.random_second);f.ball_x=ball.x;f.ball_y=ball.y;s.recovery->x_jitter_control=ball.x_jitter_control;
 if(!ball.inside_field) {
  for(auto& p:f.motion)p.status=0;for(auto& k:f.keepers){k.stun=0;k.penalty=0;}
  out.restart=f.ball_x>=48 && f.ball_x<208?BoundaryRestartKind::throw_in:
   ((f.ball_x&128u)==(f.side==11?128u:0u)?BoundaryRestartKind::goal_kick:BoundaryRestartKind::corner);
  s.phase=FieldSessionPhase::boundary_restart;out.boundary=FieldEncounterBoundary::restart;
 } else {
  advance_field_movement(s,content);
  BallRecoveryInput recovery{f.ball_x,f.ball_y,f.ball_owner,s.recovery->opposing_player,f.random_first,f.random_second,f.elapsed!=0,{},{}};
  for(unsigned i=0;i<f.motion.size();++i){const auto& p=f.motion[i];recovery.players[i]={static_cast<std::uint8_t>(p.x>>8),static_cast<std::uint8_t>(p.y>>8),p.status!=0};}
  const auto owner=recover_stationary_ball(recovery);f.side=owner.possession_side;f.ball_owner=owner.ball_owner;s.recovery->attack_subtype=owner.attack_subtype;
  auto& p=f.motion[field_motion_index(f.ball_owner)];p.x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|(p.x&255u));p.y=static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|(p.y&255u));
  if(!s.recovery->ball_variant)s.recovery->ball_variant=static_cast<std::uint8_t>((f.random_first&1u)+1u);
  s.phase=in_field_goal_area(f.ball_x,f.ball_y)?FieldSessionPhase::keeper_interaction:FieldSessionPhase::player_control;
  out.boundary=s.phase==FieldSessionPhase::player_control?FieldEncounterBoundary::control:FieldEncounterBoundary::dispatch_ready;
 }
 clear_active(s);reset_unused_prefix(s);return checked(std::move(out));
}
}
