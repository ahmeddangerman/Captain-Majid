#include "captain/general_pass_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/action_strength.hpp"
#include "captain/home_area_shot_session.hpp"
#include <stdexcept>
namespace captain {
static GeneralPassContactAdvance finish_general_flight_numeric(const PhaseSessionState&,
 const GeneralPassComparison&,const ShotContent&,std::uint8_t defense_action);
static GeneralPassContactAdvance resume_general_flight_numeric(const PhaseSessionState&,const ShotContent&);
static void validate_general_flight_numeric_input(const PhaseSessionState&,
 const GeneralPassComparison&,const ShotContent&,std::uint8_t);
static std::uint8_t coupled_flight_defense_action(std::uint8_t action,std::uint8_t flag,const ShotContent& content) {
 if(flag==1 && (action==1 || action==3))return 2;
 if(flag!=0 || action!=0 || !content.flight || content.flight->defense_actions[0]!=0)
  throw std::invalid_argument("General flight requires shot0/flag0/defense0 or pass1/3/flag1/defense2");
 return content.flight->defense_actions[0];
}
GeneralPassComparison compare_general_flight_defender(const PhaseSessionState& state,
 std::uint8_t id,std::uint8_t flag,const ShotContent& content) {
 if(!state.action)throw std::invalid_argument("General flight requires its attacking action");
 const auto defense=coupled_flight_defense_action(state.action->action,flag,content);
 if(defense==2)return compare_general_pass_defender(state,id,flag,content);
 const auto& f=state.current.field;
 if(!state.recovery || (f.side!=0 && f.side!=11) ||
    f.ball_owner<=f.side || f.ball_owner>f.side+10 || id==(f.side^11u) || id>21 ||
    (f.side==0?(id<12):(id<1 || id>10)))
  throw std::invalid_argument("General flight comparison requires a field carrier and opposing field defender");
 const auto& rules=*content.flight;const auto& p=f.roster[id];
 const auto prepared=prepare_profiled_field_defender({id,p.type,static_cast<std::uint8_t>(p.stamina),
  static_cast<std::uint8_t>(p.stamina>>8),p.level},content.field_players,defense,0,0,content.defense);
 const auto compared=compare_defender_contact({state.action->power,prepared.base_strength,f.random_first,
  f.random_second,rules.variation[0][0],rules.variation[0][1],false,bool(rules.eligibility[0]&128u),0,id,0,rules.thresholds[0]});
 return {id,defense,prepared,compared};
}
GeneralPassContactAdvance finish_general_flight_contact(const PhaseSessionState& state,
 const GeneralPassComparison& compared,std::uint8_t flag,const ShotContent& content) {
 if(!state.action)throw std::invalid_argument("General flight result requires its attacking action");
 return finish_general_flight_numeric(state,compared,content,
  coupled_flight_defense_action(state.action->action,flag,content));
}
GeneralFlightResultTail apply_general_flight_result_tail(const PhaseSessionState& input,
 const GeneralPassComparison& compared,std::uint8_t defense_action,const ShotContent& content) {
 validate_general_flight_numeric_input(input,compared,content,defense_action);
 const auto id=compared.defender;
 GeneralFlightResultTail result{input};auto& state=result.state;auto& f=state.current.field;
 const auto code=compared.contact.result_code;state.area_sequence_result=code;state.recovery->opposing_player=id;
 if(code==1)state.action->power=reduce_action_strength(state.action->power,compared.contact.loss);
 const auto rewarded=code<2?f.ball_owner:id;
 for(unsigned i=0;i<(code==2?2u:1u);++i)
  state.experience=award_player_experience(*state.experience,f.roster[rewarded].type,code<2?1:2,*content.experience).state;
 if(code==2) {
  const auto& defender=f.motion[field_motion_index(id)];
  f.ball_x=static_cast<std::uint8_t>(defender.x>>8);f.ball_y=static_cast<std::uint8_t>(defender.y>>8);
  if(state.ball_trajectory) {
   state.ball_trajectory->x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|(state.ball_trajectory->x&255u));
   state.ball_trajectory->y=static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|(state.ball_trajectory->y&255u));
  }
 }
 const auto clock=apply_contact_prelude({state.current,id,defense_action,code<2},*content.contact);
 state.current=clock.state;result.clock=clock.clock.continuation;
 return result;
}
GeneralPassContactAdvance acknowledge_general_flight_contact(const PhaseSessionState& input,
 const GeneralPassComparison& compared,std::uint8_t flag,const ShotContent& content,
 std::optional<std::uint8_t> sample) {
 if(!input.action)throw std::invalid_argument("Flight acknowledgement requires its actual attacking action");
 const auto defense=coupled_flight_defense_action(input.action->action,flag,content);
 validate_general_flight_numeric_input(input,compared,content,defense);
 const auto effect=input.action->move_effect;
 if((effect&252u)>=132u && !sample)
  throw std::invalid_argument("Flight script11 requires its actual single F3 invocation sample");
 auto state=input;state.recovery->opposing_player=compared.defender;
 if(state.special_move_context) {
  auto& aliases=*state.special_move_context;
  aliases.defense_effect445=compared.preparation.move_effect;
  aliases.defense_subtype43e=compared.contact.subtype;
  aliases.move_cost43f=compared.preparation.stamina_cost;
  aliases.prepared_strength32=compared.contact.defender_power;
 }
 if(sample) {
  auto& stamina=state.current.field.roster[compared.defender].stamina;
  stamina=apply_home_area_shot_presentation_effect(stamina,effect,*sample).stamina;
 }
 return finish_general_flight_numeric(state,compared,content,defense);
}
GeneralPassContactAdvance resume_general_flight_contact_after_clock(const PhaseSessionState& state,
 std::uint8_t flag,const ShotContent& content) {
 if(!state.action)throw std::invalid_argument("General flight resume requires its attacking action");
 (void)coupled_flight_defense_action(state.action->action,flag,content);
 return resume_general_flight_numeric(state,content);
}
const PassFlightComparisonContent& general_pass_comparison_content(std::uint8_t action,
 std::uint8_t flag,const ShotContent& content) {
 if(flag!=1 || (action!=1 && action!=3))throw std::invalid_argument("General pass comparison requires action1/3 and original flight flag1");
 const auto& rules=action==3?content.one_two_flight_comparison:content.pass_flight_comparison;
 if(!rules)throw std::invalid_argument("Missing action-specific general pass comparison content");
 return *rules;
}
GeneralPassComparison compare_general_pass_defender(const PhaseSessionState& state,
 std::uint8_t id,std::uint8_t flag,const ShotContent& content) {
 const auto& f=state.current.field;
 if(!state.action || !state.recovery || (f.side!=0 && f.side!=11) ||
    f.ball_owner<=f.side || f.ball_owner>f.side+10 || id==(f.side^11u) || id>21 ||
    (f.side==0?(id<12):(id<1 || id>10)))
  throw std::invalid_argument("General pass comparison requires a field carrier and opposing field defender");
 const auto& rules=general_pass_comparison_content(state.action->action,flag,content);
 const auto& p=f.roster[id];
 const auto prepared=prepare_profiled_field_defender({id,p.type,static_cast<std::uint8_t>(p.stamina),
  static_cast<std::uint8_t>(p.stamina>>8),p.level},content.field_players,2,0,0,content.defense);
 const auto compared=compare_defender_contact({state.action->power,prepared.base_strength,f.random_first,
  f.random_second,rules.range,rules.offset,false,bool(rules.eligibility&128u),0,id,0,rules.thresholds});
 return {id,2,prepared,compared};
}
static void validate_general_flight_numeric_input(const PhaseSessionState& input,
 const GeneralPassComparison& compared,const ShotContent& content,std::uint8_t defense_action) {
 const auto count=input.current.field.selected_defenders,cursor=input.area_defender_cursor,id=compared.defender;
 const auto side=input.current.field.side,opposing=static_cast<std::uint8_t>(side^11u);
 if(!input.experience || !input.recovery || !input.action || !input.scheduling || !content.experience || !content.contact ||
    (side!=0 && side!=11) || input.current.field.ball_owner>21 || id<=opposing || id>opposing+10u ||
    !count || count>(input.current.field.side==0?5:4) || cursor>=count || input.scheduling->selected_ids[cursor]!=id ||
    compared.defense_action!=defense_action || compared.contact.result_code>3 || compared.preparation.move_effect)
  throw std::invalid_argument("General pass result requires its active original prefix/comparison and clock/XP content");
}
static GeneralPassContactAdvance finish_general_flight_numeric(const PhaseSessionState& input,
 const GeneralPassComparison& compared,const ShotContent& content,std::uint8_t defense_action) {
 const auto numeric=apply_general_flight_result_tail(input,compared,defense_action,content);
 GeneralPassContactAdvance result{numeric.state};result.clock=numeric.clock;
 if(result.clock!=ClockContinuation::ready) {
  result.route=result.clock==ClockContinuation::period_end?GeneralPassContactRoute::period_end:GeneralPassContactRoute::added_time;
  return result;
 }
 return resume_general_flight_numeric(result.state,content);
}
static void advance_pass_field_phase(PhaseSessionState& state,const ShotContent& content) {
 const auto moved=advance_field_phase(state.current.field,content.field_players,*content.movement);
 state.current.field=moved.state;
 // Completed $C606 profile loads reuse $32/$33 as scratch when players move.
 if(state.lifecycle && !moved.players.empty() && state.special_move_context) {
  state.special_move_context->prepared_strength32.reset();
  if(!has_special_move_context_data(*state.special_move_context))state.special_move_context.reset();
 }
}
static GeneralPassContactAdvance resume_general_flight_numeric(const PhaseSessionState& input,const ShotContent& content) {
 if(!input.recovery || !input.scheduling || !input.action || input.area_sequence_result>3 ||
    !input.current.field.selected_defenders || input.area_defender_cursor>=input.current.field.selected_defenders ||
    input.scheduling->selected_ids[input.area_defender_cursor]!=input.recovery->opposing_player)
  throw std::invalid_argument("Pass contact resume requires its retained result, defender and active prefix");
 GeneralPassContactAdvance result{input};auto& state=result.state;auto& f=state.current.field;
 const auto code=state.area_sequence_result,id=state.recovery->opposing_player,count=f.selected_defenders;
 if(code==2) {
  f.selected_defenders=0;state.scheduling->selected_ids.fill(0);result.route=GeneralPassContactRoute::blocked_ball;
 } else if(code==3) {
  if(!content.movement)throw std::invalid_argument("General pass interception requires original movement content");
  f.side=id<11?0:11;f.ball_owner=id;
  advance_pass_field_phase(state,content);
  result.route=GeneralPassContactRoute::intercepted;
 } else {
  ++state.area_defender_cursor;
  if(state.area_defender_cursor==count) {
   f.selected_defenders=0;f.elapsed=0;state.scheduling->selected_ids.fill(0);result.route=GeneralPassContactRoute::loop_complete;
  } else result.route=GeneralPassContactRoute::next_defender;
 }
 return result;
}
GeneralPassContactAdvance finish_general_pass_contact(const PhaseSessionState& state,
 const GeneralPassComparison& compared,const ShotContent& content) {
 return finish_general_flight_numeric(state,compared,content,2);
}
GeneralPassContactAdvance resume_general_pass_contact_after_clock(const PhaseSessionState& state,const ShotContent& content) {
 return resume_general_flight_numeric(state,content);
}
GeneralPassReception receive_general_pass(const PhaseSessionState& input,
 const BallTrajectoryContext& trajectory,std::uint8_t recipient) {
 if(input.current.field.side!=0 && input.current.field.side!=11)
  throw std::invalid_argument("General pass reception requires an original possession side");
 if(recipient<=input.current.field.side || recipient>input.current.field.side+10)
  throw std::invalid_argument("General pass reception requires a same-team field recipient");
 const auto position=current_pass_receiver_position(input.current.field,recipient);
 GeneralPassReception result{input,trajectory};auto& f=result.state.current.field;
 f.ball_owner=recipient;f.ball_x=position.x;f.ball_y=position.y;f.ball_cell=position.cell;
 result.trajectory.x=static_cast<std::uint16_t>((unsigned(position.x)<<8)|(trajectory.x&255u));
 result.trajectory.y=static_cast<std::uint16_t>((unsigned(position.y)<<8)|(trajectory.y&255u));
 return result;
}
GeneralOneTwoReturn prepare_general_one_two_return(const PhaseSessionState& input,std::uint8_t partner) {
 const auto& f=input.current.field;
 if(!input.action || input.action->action!=3 || (f.side!=0 && f.side!=11) || f.ball_owner<=f.side || f.ball_owner>f.side+10 ||
    partner<=f.side || partner>f.side+10 || partner==f.ball_owner)
  throw std::invalid_argument("One-two return requires its original runner and same-team partner");
 GeneralOneTwoReturn result{input,f.ball_owner,0};auto& runner=result.state.current.field.motion[field_motion_index(f.ball_owner)];
 auto offset=static_cast<std::uint8_t>(unsigned(input.action->move_flags)<<3);
 if(f.side==11)offset=static_cast<std::uint8_t>(0u-unsigned(offset));
 auto x=static_cast<std::uint8_t>(unsigned(runner.x>>8)+offset);
 if(x>=208)x=207;if(x<48)x=48;
 runner.x=static_cast<std::uint16_t>((unsigned(x)<<8)|(runner.x&255u));
 result.state.current.field.ball_owner=partner;
 result.destination=field_cell_at(x,static_cast<std::uint8_t>(runner.y>>8));
 if(result.destination>=240)throw std::invalid_argument("One-two runner Y is outside the original field");
 return result;
}
GeneralPassRecovery recover_general_blocked_pass(const PhaseSessionState& input,
 const BallTrajectoryContext& trajectory,const ShotContent& content) {
 if(!input.recovery || !content.movement)throw std::invalid_argument("Blocked pass recovery requires movement/recovery context");
 GeneralPassRecovery result{input,trajectory,{}};auto& state=result.state;auto& f=state.current.field;
 if((state.recovery->special_owner_flags&128u) && f.ball_owner==20) {
  state.recovery->special_owner_flags=0;f.roster[20].stamina&=0xff00u;
 }
 const auto ball=jitter_loose_ball(f.ball_x,f.ball_y,f.random_first,f.random_second);
 f.ball_x=ball.x;f.ball_y=ball.y;state.recovery->x_jitter_control=ball.x_jitter_control;
 if(!ball.inside_field) {
  for(auto& player:f.motion)player.status=0;
  for(auto& keeper:f.keepers){keeper.stun=0;keeper.penalty=0;}
  result.restart=f.ball_x>=48 && f.ball_x<208?BoundaryRestartKind::throw_in:
   ((f.ball_x&128u)==(f.side==11?128u:0u)?BoundaryRestartKind::goal_kick:BoundaryRestartKind::corner);
 } else {
  advance_pass_field_phase(state,content);
  BallRecoveryInput choice{f.ball_x,f.ball_y,f.ball_owner,state.recovery->opposing_player,
   f.random_first,f.random_second,f.elapsed!=0,{}, {}};
  for(unsigned n=0;n<f.motion.size();++n){const auto& p=f.motion[n];choice.players[n]={static_cast<std::uint8_t>(p.x>>8),static_cast<std::uint8_t>(p.y>>8),p.status!=0};}
  const auto owner=recover_stationary_ball(choice);f.side=owner.possession_side;f.ball_owner=owner.ball_owner;
  state.recovery->attack_subtype=owner.attack_subtype;
  auto& player=f.motion[field_motion_index(f.ball_owner)];
  player.x=static_cast<std::uint16_t>((player.x&255u)|(unsigned(f.ball_x)<<8));
  player.y=static_cast<std::uint16_t>((player.y&255u)|(unsigned(f.ball_y)<<8));
  // Original8C2E calls C624/DCDF only after movement and owner placement.
  if(!state.recovery->ball_variant)state.recovery->ball_variant=static_cast<std::uint8_t>((f.random_first&1u)+1u);
 }
 result.trajectory.x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|(trajectory.x&255u));
 result.trajectory.y=static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|(trajectory.y&255u));
 result.trajectory.direction=state.recovery->x_jitter_control;
 return result;
}
GeneralPassRace race_general_free_pass(const PhaseSessionState& input,
 const BallTrajectoryContext& trajectory,std::uint8_t distance,const ShotContent& content) {
 if(!input.recovery || !content.movement || !content.pass_race)
  throw std::invalid_argument("General free pass race requires movement, race and recovery content");
 GeneralPassRace result{input,trajectory,{}};auto& f=result.state.current.field;
 f.ball_x=static_cast<std::uint8_t>(trajectory.x>>8);f.ball_y=static_cast<std::uint8_t>(trajectory.y>>8);
 f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
 result.race=resolve_field_loose_ball_race(f,input.recovery->opposing_player,distance,
  content.field_players,*content.movement,*content.pass_race);
 f=result.race.field;
 if(result.race.winner) {
  f.ball_owner=*result.race.winner;f.side=f.ball_owner<11?0:11;
  auto& player=f.motion[field_motion_index(f.ball_owner)];
  player.x=static_cast<std::uint16_t>((player.x&255u)|(unsigned(f.ball_x)<<8));
  player.y=static_cast<std::uint16_t>((player.y&255u)|(unsigned(f.ball_y)<<8));
 }
 return result;
}
}
