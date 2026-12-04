#include "captain/field_encounter_session.hpp"
#include "captain/match_runtime.hpp"
#include "captain/match_save.hpp"
#include "captain/match_client.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/prepared_attack.hpp"
#include "captain/field_state_io.hpp"
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include "captain/defender_selection.hpp"
#include <stdexcept>
#include <iostream>
using namespace captain;
static void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
namespace {
std::string resume_read_file(const char* path) {
 std::ifstream input(path,std::ios::binary);require(bool(input),"Cannot open explicit resume-field input");
 return {(std::istreambuf_iterator<char>(input)),{}};
}
std::string resume_match_bytes(const MatchRuntimeState& state,const MatchContentIdentity& identity) {
 std::ostringstream out(std::ios::binary);write_match_save(out,state,identity);return out.str();
}
std::string resume_phase_bytes(const PhaseSessionState& state) {
 std::ostringstream out(std::ios::binary);write_phase_session(out,state);return out.str();
}
int resume_field(const char* pack_path,const char* save_path,const char* distance_path,const char* velocity_path) {
 const auto pack_bytes=resume_read_file(pack_path),distance_bytes=resume_read_file(distance_path),velocity_bytes=resume_read_file(velocity_path);
 const auto identity=match_content_identity(pack_bytes,distance_bytes,velocity_bytes);
 std::istringstream pack(pack_bytes,std::ios::binary),distance(distance_bytes,std::ios::binary),velocity(velocity_bytes,std::ios::binary);
 MatchContent content{};content.data=load_shot_content(pack);content.pass_distance=read_pass_distance_content(distance);content.ball_velocity=read_ball_velocity_content(velocity);
 const auto saved=resume_read_file(save_path);std::istringstream file(saved,std::ios::binary);const auto input=load_match_save(file,identity);
 const auto phase=input.session.phase;
 require(phase==FieldSessionPhase::ordinary_human_pass_confirmed || phase==FieldSessionPhase::field_one_two_partner ||
  phase==FieldSessionPhase::field_ball_recovery,
  "Resume-field requires a confirmed pass, one-two partner or field recovery input boundary");
 require(input.session.action && input.session.recovery,"Resume-field has no attack preparation owners");
 const auto before=resume_match_bytes(input,identity);require(before==saved,"Resume-field input was not a canonical exact save");
 const bool one_two=phase==FieldSessionPhase::field_one_two_partner;
 const auto intent=client_input(input,one_two?std::uint8_t{128}:std::uint8_t{0},one_two?std::uint8_t{128}:std::uint8_t{0},false);
 MatchStepResult advanced{};
 try {advanced=step_match(input,intent,content);}
 catch(...) {require(resume_match_bytes(input,identity)==before,"Rejected field preparation changed its input");throw;}
 require(resume_match_bytes(input,identity)==before,"Field preparation mutated its incoming target/choice owners");
 if(advanced.unsupported) {
  require(resume_match_bytes(advanced.state,identity)==before,"Unsupported field preparation returned changed state");
  throw std::runtime_error(std::string("Resume-field unsupported: ")+capability_name(*advanced.unsupported)+": "+advanced.diagnostic);
 }
 const auto& output=advanced.state;const auto& state=output.session;const auto& field=input.session.current.field;
 if(phase==FieldSessionPhase::field_ball_recovery) {
  require((state.phase==FieldSessionPhase::player_control || state.phase==FieldSessionPhase::keeper_interaction ||
   state.phase==FieldSessionPhase::boundary_restart) && output.last_sequence==input.last_sequence+1,
   "Field recovery did not reach its owning control, keeper or boundary handoff");
  require(!state.area_ai_target && !state.human_defense_choices && !state.area_contact,
   "Field recovery retained consumed target, defensive choices or contact owners");
  const auto full=resume_match_bytes(output,identity),bare=resume_phase_bytes(state);
  std::istringstream standalone(bare,std::ios::binary);auto through_phase=output;through_phase.session=load_phase_session(standalone);
  require(resume_phase_bytes(through_phase.session)==bare && resume_match_bytes(through_phase,identity)==full,
   "Field recovery changed through its standalone codec");
  std::istringstream matched(full,std::ios::binary);const auto restored=load_match_save(matched,identity);
  require(resume_match_bytes(restored,identity)==full && resume_phase_bytes(restored.session)==bare &&
   !restored.session.area_ai_target && !restored.session.human_defense_choices && !restored.session.area_contact,
   "Decoded field recovery restored consumed pass or contact owners");
  std::cout<<"{\"input_phase\":"<<static_cast<unsigned>(phase)<<",\"output_phase\":"<<static_cast<unsigned>(state.phase)
   <<",\"input_unchanged\":true,\"consumed_owners_retired\":true,\"both_codecs\":true}\n";
  return 0;
 }
 require(state.phase==FieldSessionPhase::field_attack_prepared && output.last_sequence==input.last_sequence+1,
  "Selected field pass/one-two did not reach its single numeric preparation boundary");
 require(state.action && state.recovery,"Prepared field attack lost its numeric owners");
 const auto carrier=field.ball_owner;require(carrier<field.roster.size(),"Resume-field carrier is outside the captured roster");
 const auto& actor=field.roster[carrier];
 const auto expected=prepare_attacking_action({{carrier,actor.type,static_cast<std::uint8_t>(actor.stamina),
  static_cast<std::uint8_t>(actor.stamina>>8u),actor.level},input.session.action->action,input.session.recovery->ball_variant,
  input.session.recovery->attack_subtype,field.side,field.selected_defenders,state.current.field.random_first,state.current.field.random_second,false},
  content.data->field_players,content.data->attack);
 require(state.current.field.roster[carrier].stamina==expected.energy.stamina && state.action->power==expected.action_power.power &&
  state.action->move_effect==expected.preparation.move_effect && state.action->move_flags==expected.move_flags &&
  state.recovery->attack_subtype==expected.action_power.subtype,"Field preparation differs from one current pre-energy numeric calculation");
 for(unsigned id=0;id<field.roster.size();++id)if(id!=carrier)
  require(state.current.field.roster[id].stamina==field.roster[id].stamina,"NPC option selection charged another player's energy");
 require(state.current.clock.remaining==input.session.current.clock.remaining && state.current.clock.extra_time==input.session.current.clock.extra_time &&
  state.current.field.elapsed==field.elapsed && state.current.field.random_first==field.random_first &&
  state.current.field.random_second==field.random_second && output.demo_rng==input.demo_rng,
  "Single field preparation repeated clock/RNG ownership");
 if(state.special_move_context)require(state.special_move_context->move_cost43f==expected.energy.cost &&
  state.special_move_context->prepared_strength32==expected.action_power.base,"Prepared field scratch aliases differ from the one energy calculation");
 const auto full=resume_match_bytes(output,identity),bare=resume_phase_bytes(state);
 std::istringstream standalone(bare,std::ios::binary);auto through_phase=output;through_phase.session=load_phase_session(standalone);
 require(resume_phase_bytes(through_phase.session)==bare && resume_match_bytes(through_phase,identity)==full,
  "Prepared pass/one-two changed through its standalone codec");
 std::istringstream matched(full,std::ios::binary);const auto restored=load_match_save(matched,identity);
 require(resume_match_bytes(restored,identity)==full && resume_phase_bytes(restored.session)==bare &&
  restored.session.current.field.roster[carrier].stamina==expected.energy.stamina,"Decoded field preparation repeated a debit or changed its target");
 std::cout<<"{\"input_phase\":"<<static_cast<unsigned>(phase)<<",\"output_phase\":"<<static_cast<unsigned>(state.phase)
  <<",\"carrier\":"<<unsigned(carrier)<<",\"stamina_before\":"<<actor.stamina<<",\"stamina_after\":"<<state.current.field.roster[carrier].stamina
  <<",\"energy_cost\":"<<expected.energy.cost<<",\"power\":"<<state.action->power
  <<",\"input_unchanged\":true,\"energy_matches_single_preparation\":true,\"both_codecs\":true}\n";
 return 0;
}
template<class F>void stale_field_rejects(F operation) {
 bool rejected=false;try{operation();}catch(const std::invalid_argument&){rejected=true;}
 require(rejected,"Malformed or no-lifecycle stale field input was accepted");
}
PhaseSessionState stale_field_source(bool stale) {
 PhaseSessionState s{};s.phase=FieldSessionPhase::field_defense_menu;
 s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
 s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
 s.action=ActionContext{4,0,2,192,0,173,153,80};s.recovery=RecoveryContext{};s.recovery->attack_subtype=128;
 s.control=ControlContext{10,0,3,0,0,2,0};s.scheduling=SchedulingContext{3,1,0,{1,1,2,0,0}};
 s.experience=ExperienceState{};s.experience->totals[0]=1234;s.experience->totals[10]=0x012b;s.score=MatchScoreContext{2,1,4};
 s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={1,255,255,255,0};
 s.human_defense_choices->subtypes={0,7,8,9,13};s.area_defender_cursor=3;s.area_sequence_result=1;s.saved_ball_flight_flag=1;
 s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->flags448=std::uint8_t{0};
 s.special_move_context->move_cost43f=std::uint16_t{80};s.special_move_context->retained_area_counter61a=std::uint8_t{255};
 auto& f=s.current.field;f.side=11;f.ball_owner=19;f.ball_x=48;f.ball_y=96;
 f.ball_cell=stale?std::uint8_t{6}:field_cell_at(48,96);f.selected_defenders=1;
 for(auto& p:f.roster)p={2,0,440};
 for(auto& p:f.motion){p.x=static_cast<std::uint16_t>((48u<<8)|47u);p.y=static_cast<std::uint16_t>((96u<<8)|95u);p.target_cell=6;}
 s.current.clock.remaining=130;validate_phase_session(s);return s;
}
ShotContent stale_field_content() {
 ShotContent c{};c.field_players.ordinary.fill(0);c.field_players.skills.resize(1);c.field_players.skills[0].fill(16);
 c.attack.skill_selectors[0]={1,1,1};c.attack.moves[0]={{0,0,20,0}};c.attack.strength_curve.fill(32);
 c.defense.skill_selectors[1]={1,1,1};c.defense.moves[1]={{0,0,7,0}};c.defense.strength_curve.fill(16);
 c.ai_field_choice=AiFieldChoiceContent{};c.ai_field_choice->rows.resize(1);c.ai_field_choice->rows[0].fill(0x11);
 c.ai_field_choice->low_x_categories.fill(std::array<std::uint8_t,2>{field_cell_at(48,96),0});
 c.ai_area_choice=AiAreaChoiceContent{};c.ai_keeper_choice=std::make_shared<AiKeeperContent>();
 c.field_encounter_comparison=FieldEncounterComparisonContent{};
 c.field_encounter_comparison->variation[1]={1,128};c.field_encounter_comparison->thresholds[1]={200,100,50,0};
 c.field_encounter_flow=FieldEncounterFlowContent{};c.field_encounter_flow->attack_scripts[0]=8;
 c.contact=ContactPreludeContent{};c.contact->field_elapsed.fill(1);c.contact->keeper_elapsed.fill(1);
 c.experience=ExperienceContent{};c.experience->reward_factors.fill(64);c.experience->stage_bases.fill(100);
 c.area_prefix_elapsed=std::array<std::uint8_t,7>{};
 c.movement=FieldPhaseContent{};c.movement->profiles.speeds.resize(1);c.movement->geometry.direction_thresholds.fill(65535);
 return c;
}
void stale_field_checkpoint(const PhaseSessionState& s,std::uint8_t cell) {
 require(s.current.field.ball_x==48 && s.current.field.ball_y==96 && s.current.field.ball_cell==cell &&
  s.current.field.side==11 && s.current.field.ball_owner==19 && s.current.field.selected_defenders==1 &&
  s.scheduling->selected_ids==std::array<std::uint8_t,5>{1,1,2,0,0} && s.human_defense_choices &&
  s.human_defense_choices->actions==std::array<std::uint8_t,5>{1,255,255,255,0} &&
  s.special_move_context && s.special_move_context->retained_area_counter61a==255 && !s.shot_flight && !s.ball_trajectory,
  "Observed result0 path repaired5FE, moved the ball, normalized raw history or fabricated a flight owner");
 validate_phase_session(s);const auto raw=resume_phase_bytes(s);std::istringstream phase(raw,std::ios::binary);
 require(resume_phase_bytes(load_phase_session(phase))==raw,"Field5FE lifetime changed through CMJSESSION");
 MatchRuntimeState m{};m.session=s;m.mode=MatchTimingMode::original_backed;m.random_values_known=false;
 m.retained_defense_action=std::uint8_t{1};m.ball_fraction=MatchBallFraction{17,211};const MatchContentIdentity identity{{89}};
 const auto full=resume_match_bytes(m,identity);std::istringstream input(full,std::ios::binary);const auto loaded=load_match_save(input,identity);
 require(resume_match_bytes(loaded,identity)==full && resume_phase_bytes(loaded.session)==raw &&
  loaded.retained_defense_action==1 && loaded.ball_fraction->x==17 && loaded.ball_fraction->y==211,
  "Field5FE lifetime codecs lost physical cached cell, defensive action or independent LOW fractions");
}
template<class F>FieldEncounterAdvance stale_field_step(const PhaseSessionState& input,std::uint8_t cell,const char* checkpoint,F operation) {
 validate_phase_session(input);const auto before=resume_phase_bytes(input);
 FieldEncounterAdvance out{};
 try{out=operation();}
 catch(const std::invalid_argument& error){
  require(resume_phase_bytes(input)==before,"Rejected stale-cell operation mutated its valid predecessor");
  throw std::runtime_error(std::string("LIFE physical5FE rejected at ")+checkpoint+": "+error.what());
 }
 require(resume_phase_bytes(input)==before,"Field operation changed its immutable input");
 stale_field_checkpoint(out.state,cell);return out;
}
void field_result0_cached_cell_pipeline(bool stale) {
 const auto c=stale_field_content();const auto source=stale_field_source(stale);const auto cell=source.current.field.ball_cell;
 require(field_cell_at(48,96)==2 && (!stale || cell==6),"Stale5FE test failed to distinguish actual byte6 from geometry2");
 stale_field_checkpoint(source,cell);
 auto chosen=stale_field_step(source,cell,"8047 attack selection",[&]{return choose_field_encounter_attack(source,c);}).state;
 require(chosen.phase==FieldSessionPhase::field_defense_menu && chosen.action->action==0 && !chosen.recovery->attack_subtype,
  "Synthetic owning selector did not choose the ordinary shot without result injection");
 auto prepared=stale_field_step(chosen,cell,"804F attack preparation",[&]{return prepare_field_encounter_attack(chosen,c);}).state;
 require(prepared.phase==FieldSessionPhase::field_attack_prepared && prepared.action->power==32 &&
  prepared.recovery->attack_subtype==128 && prepared.special_move_context->prepared_strength32==32 &&
  prepared.current.clock.remaining==130 && prepared.current.field.roster[19].stamina==440,
  "Single away ordinary-shot preparation lost its actual owner or repeated energy/clock work");
 auto ready=stale_field_step(prepared,cell,"805F prefix initialization",[&]{return initialize_field_encounter_prefix(prepared);}).state;
 require(ready.phase==FieldSessionPhase::field_contact_ready && !ready.area_defender_cursor,"Nonempty field prefix did not initialize616");
 auto attack=stale_field_step(ready,cell,"8176 attack presentation",[&]{return prepare_field_encounter_contact(ready,c);}).state;
 require(attack.phase==FieldSessionPhase::field_attack_presentation,"Attack presentation was skipped before defender preparation");
 auto shown=stale_field_step(attack,cell,"8188 attack return",[&]{return acknowledge_field_encounter_attack(attack,{0,1,std::uint8_t{1}});}).state;
 auto defense=stale_field_step(shown,cell,"80C2 defender preparation",[&]{return prepare_field_encounter_contact(shown,c);}).state;
 require(defense.phase==FieldSessionPhase::field_contact_prepared && defense.area_contact && defense.area_contact->defense_action==1 &&
  !defense.area_contact->defense_subtype,"Observed ground-defense1 path changed caller or subtype");
 const auto defender_energy=defense.current.field.roster[1].stamina;
 auto compared=stale_field_step(defense,cell,"80D9 raw comparison",[&]{return compare_field_encounter_contact(defense,c);}).state;
 require(compared.phase==FieldSessionPhase::field_contact_compared && compared.area_sequence_result==0 &&
  compared.area_contact->result==0,"Synthetic comparison did not itself produce the reached result0");
 auto pending=stale_field_step(compared,cell,"8154 result0 presentation",[&]{return postcheck_field_encounter_contact(compared);}).state;
 FieldEncounterPresentation miss{0,0,std::uint8_t{1}};miss.effect_random_first=std::uint8_t{0};
 auto done=stale_field_step(pending,cell,"8159 result0 ACK/9095",[&]{return acknowledge_field_encounter_result(pending,miss,c);}).state;
 require(done.phase==FieldSessionPhase::field_prefix_done && done.area_defender_cursor==1 && !done.area_sequence_result &&
  done.current.clock.remaining==129 && done.current.field.roster[1].stamina==defender_energy &&
  done.current.field.roster[19].stamina==440 && done.action->power==prepared.action->power &&
  done.experience->totals[0]==1259,"Result0 tail repeated preparation/effect debit or missed its single reward/clock");
 auto dispatch=stale_field_step(done,cell,"8107 prefix dispatch",[&]{return advance_field_encounter_prefix_clock(done,c);}).state;
 require(dispatch.phase==FieldSessionPhase::field_dispatch_ready && dispatch.current.clock.remaining==129,
  "Nonempty result0 dispatch repeated its completed contact clock");
 auto handoff=stale_field_step(dispatch,cell,"C618 shot handoff",[&]{return dispatch_field_encounter(dispatch,c);}).state;
 require(handoff.phase==FieldSessionPhase::field_action_handoff && handoff.current.field.elapsed==0 &&
  handoff.area_defender_cursor==1 && handoff.area_sequence_result==0 && handoff.action->action==0 &&
  handoff.recovery->attack_subtype==128 && !handoff.special_move_context->prepared_strength32 &&
  handoff.experience->totals[0]==1259 && handoff.current.clock.remaining==129,
  "C606/result0 handoff repaired cell, repeated a debit/reward or retained overwritten semantic32");
 // Stop at the proved C618 entry. No result1/2/3, later shot placement,
 // keeper interaction, original VM/NMI or full-match claim is made here.
}
std::string stale_field_bad_stamp(const PhaseSessionState& s) {
 std::ostringstream out(std::ios::binary);write_field_state(out,s.current.field);
 out<<':'<<static_cast<unsigned>(s.phase)<<':'<<unsigned(s.area_defender_cursor)<<':'<<unsigned(s.area_sequence_result)
  <<':'<<s.current.clock.remaining<<':'<<unsigned(s.current.clock.extra_time)<<':'<<unsigned(s.action->action)<<':'<<s.action->power
  <<':'<<unsigned(s.recovery->attack_subtype)<<':'<<unsigned(s.control->last_carrier_cell);
 for(auto id:s.scheduling->selected_ids)out<<':'<<unsigned(id);
 for(auto xp:s.experience->totals)out<<':'<<xp;return out.str();
}
void field_stale_cell_admission_keeps_legacy_coherence_and_invalid_input_atomics() {
 const auto c=stale_field_content();auto legacy=stale_field_source(false);legacy.lifecycle.reset();
 legacy.special_move_context->retained_area_counter61a.reset();legacy.scheduling->selected_ids={1,0,0,0,0};
 validate_phase_session(legacy);legacy.current.field.ball_cell=6;
 const auto reject=[&](const PhaseSessionState& bad){
  const auto before=stale_field_bad_stamp(bad);stale_field_rejects([&]{validate_phase_session(bad);});
  stale_field_rejects([&]{(void)prepare_field_encounter_attack(bad,c);});
  require(stale_field_bad_stamp(bad)==before,"Invalid field admission changed input before rejecting");
  std::ostringstream out(std::ios::binary);out<<"unchanged";stale_field_rejects([&]{write_phase_session(out,bad);});
  require(out.str()=="unchanged","Invalid field admission emitted a partial phase save");
  MatchRuntimeState m{};m.session=bad;m.mode=MatchTimingMode::original_backed;m.retained_defense_action=std::uint8_t{1};
  const MatchContentIdentity identity{{89}};std::ostringstream saved(std::ios::binary);saved<<"unchanged";
  stale_field_rejects([&]{write_match_save(saved,m,identity);});require(saved.str()=="unchanged","Invalid field admission emitted a partial match save");
 };
 reject(legacy);
 for(const auto cell:{std::uint8_t{240},std::uint8_t{255}}){auto bad=stale_field_source(true);bad.current.field.ball_cell=cell;reject(bad);}
 for(const auto& xy:std::array<std::array<std::uint8_t,2>,4>{{{47,96},{208,96},{48,79},{48,176}}}){
  auto bad=stale_field_source(true);bad.current.field.ball_x=xy[0];bad.current.field.ball_y=xy[1];reject(bad);
 }
}
HumanDefenseChoices field_hdc_history() {
 HumanDefenseChoices h{};h.actions={1,6,255,2,0};h.subtypes={0,17,128,239,63};return h;
}
PhaseSessionState field_hdc_source(FieldSessionPhase phase,std::uint8_t side,std::uint8_t action,bool life) {
 PhaseSessionState s{};s.phase=phase;
 if(life) {
  s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
  s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
 }
 s.action=ActionContext{};s.action->action=action;s.action->power=97;s.action->move_flags=3;
 s.recovery=RecoveryContext{};s.recovery->ball_variant=1;s.recovery->attack_subtype=life?std::uint8_t{128}:std::uint8_t{0};
 s.control=ControlContext{};s.control->controlled_player=3;s.control->last_carrier_cell=128;
 s.scheduling=SchedulingContext{};s.experience=ExperienceState{};s.experience->totals[0]=1234;
 s.score=MatchScoreContext{2,1,4};s.human_defense_choices=field_hdc_history();s.saved_ball_flight_flag=1;
 auto& f=s.current.field;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+7u);
 f.ball_x=100;f.ball_y=124;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.selected_defenders=1;
 const auto defender=static_cast<std::uint8_t>((side^11u)+2u);s.scheduling->selected_ids[0]=defender;
 for(auto& p:f.roster)p={2,0,440};
 for(auto& p:f.motion){p.x=static_cast<std::uint16_t>((100u<<8)|17u);p.y=static_cast<std::uint16_t>((124u<<8)|211u);p.target_cell=f.ball_cell;}
 const auto recipient=static_cast<std::uint8_t>(side+4u);auto& receiver=f.motion[field_motion_index(recipient)];
 receiver.x=static_cast<std::uint16_t>((116u<<8)|31u);receiver.target_cell=field_cell_at(116,124);
 s.area_ai_target=PhaseSessionState::AreaAiTarget{recipient,receiver.target_cell,0};
 s.area_defender_cursor=1;s.area_sequence_result=0;s.current.clock.remaining=131;
 s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->flags448=std::uint8_t{0};
 s.special_move_context->move_cost43f=std::uint16_t{7};s.special_move_context->prepared_strength32=std::uint16_t{16};
 s.special_move_context->defense_subtype43e=std::uint8_t{0};s.special_move_context->defense_effect445=std::uint8_t{0};
 if(life)s.special_move_context->retained_area_counter61a=std::uint8_t{93};
 if(phase==FieldSessionPhase::field_action_handoff)s.special_move_context->prepared_strength32.reset();
 if(phase==FieldSessionPhase::field_ball_recovery || phase==FieldSessionPhase::field_contact_result) {
  s.area_defender_cursor=0;s.area_sequence_result=phase==FieldSessionPhase::field_ball_recovery?std::uint8_t{2}:std::uint8_t{3};
  s.recovery->opposing_player=defender;
  s.area_contact=AreaContactContext{0,1,0,0,16,7,8,2,128,s.area_sequence_result,false};
  f.elapsed=1;if(phase==FieldSessionPhase::field_ball_recovery)f.selected_defenders=0;
 }
 if(action==2)s.area_ai_target.reset();
 validate_phase_session(s);return s;
}
void field_hdc_codecs(const PhaseSessionState& s,bool present) {
 require(bool(s.human_defense_choices)==present,"Field retirement changed HDC knownness");
 if(present) {
  const auto expected=field_hdc_history();
  require(s.human_defense_choices->actions==expected.actions && s.human_defense_choices->subtypes==expected.subtypes,
   "Field retirement changed one of the ten physical HDC bytes, including fifth choice");
 }
 validate_phase_session(s);const auto phase=resume_phase_bytes(s);std::istringstream bare(phase,std::ios::binary);
 const auto through_phase=load_phase_session(bare);
 require(resume_phase_bytes(through_phase)==phase && bool(through_phase.human_defense_choices)==present,
  "Field retirement changed HDC presence or bytes through CMJSESSION");
 MatchRuntimeState m{};m.session=s;m.mode=MatchTimingMode::original_backed;m.random_values_known=false;
 m.retained_defense_action=std::uint8_t{1};m.ball_fraction=MatchBallFraction{17,211};const MatchContentIdentity identity{{90}};
 const auto full=resume_match_bytes(m,identity);std::istringstream saved(full,std::ios::binary);const auto restored=load_match_save(saved,identity);
 require(resume_match_bytes(restored,identity)==full && resume_phase_bytes(restored.session)==phase &&
  bool(restored.session.human_defense_choices)==present && restored.retained_defense_action==1,
  "Field retirement changed raw HDC or physical043D through CMJMATCH");
}
template<class F>PhaseSessionState field_hdc_operation(const PhaseSessionState& input,bool output_present,F operation) {
 field_hdc_codecs(input,bool(input.human_defense_choices));const auto before=resume_phase_bytes(input);
 PhaseSessionState out{};
 try{out=operation();}catch(...){require(resume_phase_bytes(input)==before,"Rejected HDC retirement changed its valid predecessor");throw;}
 require(resume_phase_bytes(input)==before,"HDC retirement mutated its immutable predecessor");
 field_hdc_codecs(out,output_present);return out;
}
PhaseSessionState field_hdc_pass(std::uint8_t side,std::uint8_t action,bool life) {
 auto s=field_hdc_source(FieldSessionPhase::field_action_handoff,side,action,life);
 if(life)s.physical_ball_distance62b=static_cast<std::uint8_t>(action==1?77:9);
 if(action==1) {
  const auto before=resume_phase_bytes(s);const auto targeted=prepare_field_encounter_pass_target(s,AiPassDefenseContent{});
  require(resume_phase_bytes(s)==before,"Pass target selection changed its source");field_hdc_codecs(targeted,true);s=targeted;
 }
 MovementGeometryContent geometry{};geometry.direction_thresholds.fill(65535);BallVelocityContent velocity{};velocity.quarter_wave.fill(256);
 const auto out=field_hdc_operation(s,life,[&]{return begin_field_encounter_pass_flight(s,{17,211,0x1234,0xfedc},9,geometry,velocity);});
 if(life)require(out.scheduling->selected_ids==s.scheduling->selected_ids,
  "LIFE pass setup erased physical601 while E73E only clears600");
 require(out.phase==FieldSessionPhase::ordinary_pass_flight_ready && out.shot_flight && out.ball_trajectory &&
  out.shot_flight->distance==9 && out.shot_flight->destination==field_cell_at(116,124) &&
  !out.area_contact && !out.current.field.selected_defenders && out.area_ai_target &&
  out.area_ai_target->recipient==side+4u && out.action->power==97 && out.current.clock.remaining==131 &&
  out.current.field.random_first==s.current.field.random_first && out.current.field.random_second==s.current.field.random_second &&
  !out.special_move_context->retained_area_counter61a,
  "Field pass/one-two flight lost its actual target/counter ownership or repeated numeric work");
 require(out.physical_ball_distance62b==(life?std::optional<std::uint8_t>{std::uint8_t{9}}:std::nullopt),
  "DF8B did not establish062B or DFD9 lost its actual retained observation");
 if(life && action==3) {
  auto conflicting=s;conflicting.physical_ball_distance62b=std::uint8_t{77};
  const auto before=resume_phase_bytes(conflicting);
  stale_field_rejects([&]{(void)begin_field_encounter_pass_flight(conflicting,{17,211,0x1234,0xfedc},9,geometry,velocity);});
  require(resume_phase_bytes(conflicting)==before,"Contradictory DFD9 observation changed physical062B");
 }
 return out;
}
void field_hdc_recovery(std::uint8_t side,bool life) {
 const auto s=field_hdc_source(FieldSessionPhase::field_ball_recovery,side,1,life);const auto c=stale_field_content();
 const auto out=field_hdc_operation(s,life,[&]{return recover_field_encounter_ball(s,c).state;});
 if(life)require(out.scheduling->selected_ids==s.scheduling->selected_ids,
  "LIFE result2 recovery erased inactive physical601 history");
 require(out.phase==FieldSessionPhase::player_control && !out.area_contact && !out.area_ai_target &&
  !out.current.field.selected_defenders && out.current.field.elapsed==0 && out.current.clock.remaining==131 &&
  out.action->power==s.action->power && out.special_move_context->move_cost43f==7 &&
  !out.special_move_context->prepared_strength32 && out.special_move_context->flags448==0 &&
  out.special_move_context->retained_area_counter61a==s.special_move_context->retained_area_counter61a,
  "Result2 recovery retained active adapters or confused HDC/counter history with overwritten32");
}
void field_hdc_interception(std::uint8_t side,bool life) {
 const auto s=field_hdc_source(FieldSessionPhase::field_contact_result,side,1,life);const auto c=stale_field_content();
 const auto out=field_hdc_operation(s,life,[&]{return finish_field_encounter_contact(s,c).state;});
 require(out.phase==FieldSessionPhase::player_control && out.current.field.ball_owner==s.recovery->opposing_player &&
  out.current.field.side==(side^11u) && !out.area_contact && !out.area_ai_target && out.current.field.elapsed==0 &&
  out.current.clock.remaining==130 && out.action->power==s.action->power &&
  !out.special_move_context->prepared_strength32 && out.special_move_context->move_cost43f==7 &&
  out.special_move_context->retained_area_counter61a==s.special_move_context->retained_area_counter61a,
  "Result3 direct control lost its real transfer or repeated preparation while retiring contact adapters");
}
void field_hdc_dribble_dispatch(std::uint8_t side,bool life) {
 auto s=field_hdc_source(FieldSessionPhase::field_dispatch_ready,side,2,life);s.current.field.elapsed=1;validate_phase_session(s);
 const auto c=stale_field_content();const auto out=field_hdc_operation(s,life,[&]{return dispatch_field_encounter(s,c).state;});
 require(out.phase==FieldSessionPhase::player_control && !out.area_contact && out.current.field.elapsed==0 &&
  out.current.field.ball_owner==s.current.field.ball_owner && out.current.clock.remaining==131 &&
  !out.special_move_context->prepared_strength32 && out.action->power==s.action->power,
  "Action2 field dispatch changed carrier/clock or retained overwritten preparation scratch");
}
void field_hdc_absence_and_admission() {
 MovementGeometryContent geometry{};geometry.direction_thresholds.fill(65535);BallVelocityContent velocity{};velocity.quarter_wave.fill(256);
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const bool life:{false,true}) {
  // A lower first-leg arrival has no HDC capture. E059/E73E do not establish
  // one; this tests knownness without pretending to run an unmodeled flight.
  auto s=field_hdc_source(FieldSessionPhase::field_action_handoff,side,3,life);s.human_defense_choices.reset();
  s.special_move_context->retained_area_counter61a.reset();s.special_move_context->prepared_strength32.reset();
  s.phase=FieldSessionPhase::ordinary_pass_flight_arrival;s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);
  s.current.field.ball_x=116;s.current.field.ball_cell=field_cell_at(116,124);
  s.shot_flight=ShotFlightContext{9,s.current.field.ball_cell,255,false};
  s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((116u<<8)|17u),static_cast<std::uint16_t>((124u<<8)|211u),256,256,0,1};
  const auto out=field_hdc_operation(s,false,[&]{return begin_field_encounter_one_two_return(s,geometry,velocity);});
  require(!out.human_defense_choices && out.current.field.ball_owner==side+4u && out.area_ai_target->recipient==side+7u,
   "One-two return invented HDC knownness or lost actual runner/partner ownership");
  auto missing=field_hdc_source(FieldSessionPhase::field_action_handoff,side,1,life);missing.human_defense_choices.reset();
  stale_field_rejects([&]{validate_phase_session(missing);});
  stale_field_rejects([&]{(void)begin_field_encounter_pass_flight(missing,{17,211,0,0},9,geometry,velocity);});
  require(!missing.human_defense_choices && missing.phase==FieldSessionPhase::field_action_handoff && !missing.ball_trajectory,
   "Rejected field handoff fabricated an HDC capture or flight");
 }
}
void field_hdc_retirement_checks() {
 unsigned failures=0;const auto run=[&](const std::string& name,auto operation) {
  try{operation();std::cout<<"PASS "<<name<<'\n';}
  catch(const std::exception& error){++failures;std::cout<<"FAIL "<<name<<": "<<error.what()<<'\n';}
 };
 run("field_hdc_legacy_retirement",[]{for(const auto side:{std::uint8_t{0},std::uint8_t{11}}){
  for(const auto action:{std::uint8_t{1},std::uint8_t{3}})(void)field_hdc_pass(side,action,false);
  field_hdc_recovery(side,false);field_hdc_interception(side,false);field_hdc_dribble_dispatch(side,false);
 }});
 run("field_hdc_absent_and_missing_admission",[]{field_hdc_absence_and_admission();});
 run("field_sparse_strength_retirement",[]{
  auto s=field_hdc_source(FieldSessionPhase::field_dispatch_ready,0,2,true);
  s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->prepared_strength32=std::uint16_t{77};
  validate_phase_session(s);const auto before=resume_phase_bytes(s);
  const auto out=dispatch_field_encounter(s,stale_field_content()).state;
  require(!out.special_move_context && resume_phase_bytes(s)==before,
   "C606 retained an empty special context after retiring its only known strength32 field");
  field_hdc_codecs(out,true);
 });
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
  const auto suffix=side?"_away":"_home";
  for(const auto action:{std::uint8_t{1},std::uint8_t{3}})
   run(std::string(action==1?"field_hdc_pass":"field_hdc_one_two")+suffix,[=]{(void)field_hdc_pass(side,action,true);});
  run(std::string("field_hdc_result2_recovery")+suffix,[=]{field_hdc_recovery(side,true);});
  run(std::string("field_hdc_result3_control")+suffix,[=]{field_hdc_interception(side,true);});
  run(std::string("field_hdc_action2_dispatch")+suffix,[=]{field_hdc_dribble_dispatch(side,true);});
 }
 require(!failures,"Field HDC retirement regressions failed");
}
void field_recovery_retains_stale_trailing_slots() {
 const auto content=stale_field_content();
 const auto check_recovery_roundtrip=[](const PhaseSessionState& s) {
  validate_phase_session(s);
  const auto phase=resume_phase_bytes(s);
  std::istringstream bare(phase,std::ios::binary);
  const auto through_phase=load_phase_session(bare);
  require(resume_phase_bytes(through_phase)==phase,"Recovery stale-slot CMJSESSION round-trip drifted");
  MatchRuntimeState m{};
  m.session=s;m.mode=MatchTimingMode::original_backed;m.random_values_known=false;
  m.retained_defense_action=s.area_contact->defense_action;
  m.ball_fraction=MatchBallFraction{17,211};
  const MatchContentIdentity identity{{90}};
  const auto full=resume_match_bytes(m,identity);
  std::istringstream saved(full,std::ios::binary);
  const auto restored=load_match_save(saved,identity);
  require(resume_match_bytes(restored,identity)==full,"Recovery stale-slot CMJMATCH round-trip drifted");
 };
 {
  // Reproduces v6-r8 seed=2 step 236 (phase 530 -> 535): selected_defenders=1,
  // retained prior away carrier ID 21 in unused selected_ids[1], action 255 in slot 1.
  auto s=field_hdc_source(FieldSessionPhase::field_contact_result,11,2,true);
  auto& f=s.current.field;
  f.ball_owner=21;f.ball_x=94;f.ball_y=139;f.ball_cell=field_cell_at(94,139);
  s.scheduling->selected_ids={4,21,0,0,0};
  s.human_defense_choices->actions={1,255,255,255,0};
  s.human_defense_choices->subtypes={0,0,0,0,0};
  s.control->last_carrier_cell=0;
  s.recovery->opposing_player=4;
  s.area_sequence_result=2;
  s.area_contact=AreaContactContext{0,1,0,0,16,7,8,2,128,2,false};
  validate_phase_session(s);
  const auto before=resume_phase_bytes(s);
  const auto rec=acknowledge_field_encounter_result(s,FieldEncounterPresentation{},content);
  require(resume_phase_bytes(s)==before,"Acknowledging field result mutated its input");
  require(rec.boundary==FieldEncounterBoundary::ball_recovery &&
   rec.state.phase==FieldSessionPhase::field_ball_recovery &&
   rec.state.current.field.selected_defenders==0 &&
   rec.state.scheduling->selected_ids==s.scheduling->selected_ids &&
   rec.state.human_defense_choices->actions==s.human_defense_choices->actions,
   "Step-236 recovery lost cleared count or retained $0601..$060F history");
  check_recovery_roundtrip(rec.state);
  const auto rec_before=resume_phase_bytes(rec.state);
  const auto out=recover_field_encounter_ball(rec.state,content);
  require(resume_phase_bytes(rec.state)==rec_before,"Loose ball recovery mutated its input");
  validate_phase_session(out.state);
  require(!out.state.area_contact && !out.state.current.field.selected_defenders,
   "Loose ball recovery left active contact or defender count");
 }
 {
  // Home side (capacity 5) with 5 retained opposing-type IDs and unselected actions past cursor 0.
  auto s=field_hdc_source(FieldSessionPhase::field_ball_recovery,0,1,true);
  s.scheduling->selected_ids={12,3,4,5,6};
  s.human_defense_choices->actions={1,255,255,255,255};
  s.human_defense_choices->subtypes={0,64,128,192,255};
  s.control->last_carrier_cell=0;
  s.recovery->opposing_player=12;
  check_recovery_roundtrip(s);
  const auto out=recover_field_encounter_ball(s,content);
  validate_phase_session(out.state);
 }
 {
  // Away side multi-slot active prefix (cursor 1) plus trailing stale IDs past active slots.
  auto s=field_hdc_source(FieldSessionPhase::field_ball_recovery,11,1,true);
  s.scheduling->selected_ids={4,5,21,19,0};
  s.human_defense_choices->actions={6,1,255,255,0};
  s.human_defense_choices->subtypes={17,0,128,64,0};
  s.area_defender_cursor=1;
  s.control->last_carrier_cell=std::uint8_t{128u|1u};
  s.recovery->opposing_player=5;
  s.area_contact->cursor=1;
  check_recovery_roundtrip(s);
  const auto out=recover_field_encounter_ball(s,content);
  validate_phase_session(out.state);
 }
 {
  // slot > cursor: max(cursor, slot) + 1 must validate both active slots while ignoring slot 2+.
  auto valid_slot=field_hdc_source(FieldSessionPhase::field_ball_recovery,11,1,true);
  valid_slot.scheduling->selected_ids={4,5,21,0,0};
  valid_slot.human_defense_choices->actions={1,6,255,255,0};
  valid_slot.control->last_carrier_cell=std::uint8_t{128u|1u};
  valid_slot.recovery->opposing_player=4;
  check_recovery_roundtrip(valid_slot);
  const auto valid_before=resume_phase_bytes(valid_slot);
  auto bad_slot=valid_slot;
  bad_slot.scheduling->selected_ids[1]=21;
  stale_field_rejects([&]{validate_phase_session(bad_slot);});
  stale_field_rejects([&]{(void)recover_field_encounter_ball(bad_slot,content);});
  bad_slot.scheduling->selected_ids[1]=5;
  require(resume_phase_bytes(bad_slot)==valid_before,"Rejected invalid presentation slot mutated its input");
 }
 {
  // Strict !s.lifecycle checks remain unrelaxed for unused/trailing slots at field_ball_recovery.
  const auto strict_reject=[&](auto mutate,auto restore,const char* label) {
   auto bad=field_hdc_source(FieldSessionPhase::field_ball_recovery,11,1,false);
   const auto before=resume_phase_bytes(bad);
   mutate(bad);
   stale_field_rejects([&]{validate_phase_session(bad);});
   std::ostringstream out(std::ios::binary);out<<"unchanged";
   stale_field_rejects([&]{write_phase_session(out,bad);});
   require(out.str()=="unchanged",label);
   stale_field_rejects([&]{(void)recover_field_encounter_ball(bad,content);});
   restore(bad);
   require(resume_phase_bytes(bad)==before,label);
  };
  strict_reject(
   [](PhaseSessionState& s){s.scheduling->selected_ids={2,21,0,0,0};},
   [](PhaseSessionState& s){s.scheduling->selected_ids={2,0,0,0,0};},
   "Strict !lifecycle recovery allowed trailing same-side ID");
  strict_reject(
   [](PhaseSessionState& s){s.scheduling->selected_ids={2,0,21,0,0};},
   [](PhaseSessionState& s){s.scheduling->selected_ids={2,0,0,0,0};},
   "Strict !lifecycle recovery allowed nonzero slot after zero");
  strict_reject(
   [](PhaseSessionState& s){
    s.scheduling->selected_ids={2,5,0,0,0};
    s.human_defense_choices->actions={1,255,255,255,0};
   },
   [](PhaseSessionState& s){
    s.scheduling->selected_ids={2,0,0,0,0};
    s.human_defense_choices=field_hdc_history();
   },
   "Strict !lifecycle recovery allowed unselected second slot");
  strict_reject(
   [](PhaseSessionState& s){s.scheduling->selected_ids={2,5,6,7,8};},
   [](PhaseSessionState& s){s.scheduling->selected_ids={2,0,0,0,0};},
   "Strict !lifecycle recovery allowed 5 away-defense IDs");
 }
 {
  // Invalid s.lifecycle recovery states still fail atomically.
  const auto life_reject=[&](auto mutate,auto restore,const char* label) {
   auto bad=field_hdc_source(FieldSessionPhase::field_ball_recovery,11,1,true);
   const auto before=resume_phase_bytes(bad);
   mutate(bad);
   stale_field_rejects([&]{validate_phase_session(bad);});
   stale_field_rejects([&]{(void)recover_field_encounter_ball(bad,content);});
   restore(bad);
   require(resume_phase_bytes(bad)==before,label);
  };
  life_reject(
   [](PhaseSessionState& s){s.current.field.selected_defenders=1;},
   [](PhaseSessionState& s){s.current.field.selected_defenders=0;},
   "Lifecycle recovery allowed nonzero selected_defenders");
  life_reject(
   [](PhaseSessionState& s){s.scheduling->selected_ids={0,21,0,0,0};},
   [](PhaseSessionState& s){s.scheduling->selected_ids={2,0,0,0,0};},
   "Lifecycle recovery allowed missing active defender");
  life_reject(
   [](PhaseSessionState& s){s.area_defender_cursor=4;s.area_contact->cursor=4;},
   [](PhaseSessionState& s){s.area_defender_cursor=0;s.area_contact->cursor=0;},
   "Lifecycle recovery allowed cursor >= capacity");
  life_reject(
   [](PhaseSessionState& s){s.control->last_carrier_cell=std::uint8_t{128u|4u};},
   [](PhaseSessionState& s){s.control->last_carrier_cell=128;},
   "Lifecycle recovery allowed presentation slot >= capacity");
  life_reject(
   [](PhaseSessionState& s){
    s.scheduling->selected_ids={4,21,0,0,0};
    s.area_defender_cursor=1;s.area_contact->cursor=1;s.recovery->opposing_player=21;
   },
   [](PhaseSessionState& s){
    s.scheduling->selected_ids={2,0,0,0,0};
    s.area_defender_cursor=0;s.area_contact->cursor=0;s.recovery->opposing_player=2;
   },
   "Lifecycle recovery allowed invalid active cursor defender");
 }
}
void verify_field_e233_active_control(const FieldEncounterAdvance& out,std::uint8_t side,std::uint16_t prior_xp10) {
 const auto& s=out.state;
 require(s.current.clock.script_flags==128 && s.current.clock.ball_mode==128 &&
  s.control->travel_accumulator==0 && s.control->display_parameter==2 && s.control->motion_requested==0 &&
  s.experience->totals[10]==static_cast<std::uint16_t>((prior_xp10&255u)|256u),
  "Field 1F:E233 added-time active control lost its clock/control/XP10 state writes");
 if(side==0) {
  require(out.presentation.size()==3 &&
   out.presentation[0].kind==ControlPresentationKind::script && out.presentation[0].id==30 &&
   out.presentation[1].kind==ControlPresentationKind::field_map && out.presentation[1].id==0 &&
   out.presentation[2].kind==ControlPresentationKind::display && out.presentation[2].id==48,
   "Field 1F:E233 side0 added-time emitted the wrong presentation sequence");
 } else {
  require(out.presentation.size()==4 &&
   out.presentation[0].kind==ControlPresentationKind::script && out.presentation[0].id==30 &&
   out.presentation[1].kind==ControlPresentationKind::field_map && out.presentation[1].id==0 &&
   out.presentation[2].kind==ControlPresentationKind::display && out.presentation[2].id==49 &&
   out.presentation[3].kind==ControlPresentationKind::display && out.presentation[3].id==50,
   "Field 1F:E233 side11 added-time emitted the wrong presentation sequence");
 }
}
void field_added_time_bit128_resumes_active_control() {
 auto c=stale_field_content();c.area_prefix_elapsed=std::array<std::uint8_t,7>{1,1,1,1,1,1,1};
 const auto arm=[&](PhaseSessionState& s) {
  s.current.clock.remaining=1;s.current.clock.extra_time=2;s.current.clock.script_flags=192;s.current.clock.ball_mode=128;
  s.current.field.random_first=128;s.control->travel_accumulator=17;s.control->display_parameter=9;s.control->motion_requested=5;
  s.experience->totals[10]=0x005au;
 };
 for(const std::uint8_t side:{std::uint8_t{0},std::uint8_t{11}}) {
  {
   auto legacy=field_hdc_source(FieldSessionPhase::field_contact_result,side,1,false);arm(legacy);
   const auto pending=finish_field_encounter_contact(legacy,c);
   require(pending.state.phase==FieldSessionPhase::field_contact_added_time && pending.boundary==FieldEncounterBoundary::added_time &&
    pending.state.current.clock.script_flags==128 && !pending.state.current.clock.ball_mode &&
    pending.presentation.size()==1 && pending.presentation[0].id==67,"Field contact added-time failed 192->128 or display67");
   const auto before=resume_phase_bytes(pending.state);
   stale_field_rejects([&]{(void)resume_field_encounter_contact_after_clock(pending.state,c);});
   require(resume_phase_bytes(pending.state)==before,"Rejected no-lifecycle field contact added-time mutated input");
  }
  for(const std::uint8_t result:{std::uint8_t{3},std::uint8_t{0}}) {
   auto active=field_hdc_source(FieldSessionPhase::field_contact_result,side,1,true);
   active.area_sequence_result=result;active.area_contact->result=result;arm(active);
   const auto pending=finish_field_encounter_contact(active,c);
   require(pending.state.phase==FieldSessionPhase::field_contact_added_time && pending.state.current.clock.script_flags==128 &&
    !pending.state.current.clock.ball_mode && pending.presentation.size()==1 && pending.presentation[0].id==67,
    "Lifecycle field contact added-time lost display67 or 192->128");
   const auto resumed=resume_field_encounter_contact_after_clock(pending.state,c);
   const auto saved=resume_phase_bytes(resumed.state);std::istringstream in(saved,std::ios::binary);
   require(resume_phase_bytes(load_phase_session(in))==saved,"Field contact E233 state failed CMJSESSION roundtrip");
   require(resumed.state.phase==(result==3?FieldSessionPhase::player_control:FieldSessionPhase::field_prefix_done) &&
    resumed.state.current.field.side==(result==3?static_cast<std::uint8_t>(side^11u):side),
    "Field contact E233 continuation reached wrong phase or side");
   verify_field_e233_active_control(resumed,side,0x005au);
  }
  {
   auto quiet=field_hdc_source(FieldSessionPhase::field_contact_result,side,1,true);
   arm(quiet);quiet.current.clock.script_flags=64;
   const auto pending=finish_field_encounter_contact(quiet,c);
   require(pending.state.current.clock.script_flags==0,"Bit6 clear left stale script flag");
   const auto resumed=resume_field_encounter_contact_after_clock(pending.state,c);
   require(resumed.presentation.empty() && resumed.state.current.clock.ball_mode==0 &&
    resumed.state.control->display_parameter==9 && resumed.state.experience->totals[10]==0x005au,
    "Bit7-clear contact resume ran E233 spuriously");
  }
  {
   auto legacy=field_hdc_source(FieldSessionPhase::field_prefix_done,side,1,false);arm(legacy);
   const auto pending=advance_field_encounter_prefix_clock(legacy,c);
   require(pending.state.phase==FieldSessionPhase::field_prefix_added_time && pending.boundary==FieldEncounterBoundary::added_time &&
    pending.state.current.clock.script_flags==128 && !pending.state.current.clock.ball_mode &&
    pending.presentation.size()==1 && pending.presentation[0].id==67,"Field prefix added-time failed 192->128 or display67");
   const auto before=resume_phase_bytes(pending.state);
   stale_field_rejects([&]{(void)resume_field_encounter_prefix_after_clock(pending.state,c);});
   require(resume_phase_bytes(pending.state)==before,"Rejected no-lifecycle field prefix added-time mutated input");
  }
  {
   auto active=field_hdc_source(FieldSessionPhase::field_prefix_done,side,1,true);arm(active);
   const auto pending=advance_field_encounter_prefix_clock(active,c);
   require(pending.state.phase==FieldSessionPhase::field_prefix_added_time && pending.state.current.clock.script_flags==128 &&
    !pending.state.current.clock.ball_mode && pending.presentation.size()==1 && pending.presentation[0].id==67,
    "Lifecycle field prefix added-time lost display67 or 192->128");
   const auto resumed=resume_field_encounter_prefix_after_clock(pending.state,c);
   const auto saved=resume_phase_bytes(resumed.state);std::istringstream in(saved,std::ios::binary);
   require(resume_phase_bytes(load_phase_session(in))==saved,"Field prefix E233 state failed CMJSESSION roundtrip");
   require(resumed.state.phase==FieldSessionPhase::field_dispatch_ready &&
    resumed.boundary==FieldEncounterBoundary::dispatch_ready,
    "Field prefix E233 resume did not reach field_dispatch_ready");
   verify_field_e233_active_control(resumed,side,0x005au);
  }
 }
}
}
int main(int argc,char** argv){try {
 if(argc!=1) {
  require(argc==6 && std::string(argv[1])=="--resume-field","Expected --resume-field PACK SAVE DISTANCE VELOCITY");
  return resume_field(argv[2],argv[3],argv[4],argv[5]);
 }
 {
  FieldPhaseState f{};f.ball_owner=5;
  for(unsigned id=1;id<=10;++id){auto& m=f.motion[field_motion_index(static_cast<std::uint8_t>(id))];m.x=100u<<8;m.y=120u<<8;m.status=static_cast<std::uint8_t>(id*17);}
  const auto partners=field_one_two_partners(f);
  require(partners==std::vector<std::uint8_t>{1,2,3,4,6,7,8,9,10},"One-two picker truncated or filtered the original nine ordered partners");
  f.motion[field_motion_index(1)].x=120u<<8;f.motion[field_motion_index(2)].y=100u<<8;
  require(field_one_two_partners(f)==std::vector<std::uint8_t>{3,4,6,7,8,9,10},"One-two picker admitted the excluded twenty-pixel box edge");
 }
 for(unsigned side:{0u,11u}) {
  PhaseSessionState s{};s.phase=FieldSessionPhase::field_attack_prepared;
  s.action=ActionContext{};s.control=ControlContext{};s.control->controlled_player=1;s.recovery=RecoveryContext{};
  s.scheduling=SchedulingContext{};s.experience=ExperienceState{};s.score=MatchScoreContext{};
  s.current.clock.remaining=137;s.current.field.ball_x=100;s.current.field.ball_y=120;
  s.current.field.ball_cell=field_cell_at(100,120);
  for(auto& player:s.current.field.motion){player.x=100u<<8;player.y=120u<<8;}
  for(auto& player:s.current.field.roster)player={4,0,400};
  s.current.field.side=static_cast<std::uint8_t>(side);s.current.field.ball_owner=static_cast<std::uint8_t>(side+7);
  s.current.field.selected_defenders=2;s.scheduling->selected_ids=side?std::array<std::uint8_t,5>{1,4,0,0,0}:std::array<std::uint8_t,5>{12,17,0,0,0};
  s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={0,2,255,255,255};
  s.current.field.random_first=13;s.area_defender_cursor=5;s.area_sequence_result=3;s.action->action=2;
  const auto original=s;const auto initialized=initialize_field_encounter_prefix(s);
  require(initialized.state.phase==FieldSessionPhase::field_contact_ready && initialized.state.area_defender_cursor==0 &&
   initialized.state.control->last_carrier_cell==1,"General non-skip field prefix did not initialize at805F..8071");
  require(s.area_defender_cursor==original.area_defender_cursor && s.area_sequence_result==original.area_sequence_result &&
   initialized.state.current.clock.remaining==s.current.clock.remaining,"Field prefix initialization changed input or advanced contact clock");
 }
 // A real non-skip external menu must use canonical choices and saved UI projection.
 MatchRuntimeState runtime{};runtime.mode=MatchTimingMode::provisional_demo;runtime.demo_rng=123;
 auto& menu_state=runtime.session;menu_state.phase=FieldSessionPhase::field_contact_pending;
 menu_state.action=ActionContext{};menu_state.action->action=2;menu_state.control=ControlContext{};menu_state.control->controlled_player=1;
 menu_state.recovery=RecoveryContext{};menu_state.recovery->ball_variant=2;menu_state.scheduling=SchedulingContext{};
 menu_state.experience=ExperienceState{};menu_state.score=MatchScoreContext{};menu_state.area_defender_cursor=5;menu_state.area_sequence_result=3;
 auto& field=menu_state.current.field;field.side=11;field.ball_owner=17;field.ball_x=100;field.ball_y=120;field.ball_cell=field_cell_at(100,120);
 field.selected_defenders=1;menu_state.scheduling->selected_ids={1,0,0,0,0};menu_state.current.clock.remaining=139;
 for(auto& player:field.roster)player={4,0,400};for(auto& player:field.motion){player.x=100u<<8;player.y=120u<<8;}
 MatchContent content{};content.data=ShotContent{};content.data->field_encounter_comparison=FieldEncounterComparisonContent{};
 content.data->field_encounter_flow=FieldEncounterFlowContent{};content.data->area_defense_menu=AreaDefenseMenuContent{};
 auto& menu=*content.data->area_defense_menu;menu.directions[0]={2,1,0,6};menu.field_icons=std::array<std::uint8_t,7>{1,2,3,4,5,6,7};
 menu.titles={21,22,23};menu.special_options=AreaDefenseSpecialOptions{};menu.special_options->field_action2.resize(24);
 const auto opened=step_match(runtime,{MatchInputKind::presentation_complete,1},content);
 require(!opened.unsupported && opened.state.session.phase==FieldSessionPhase::field_contact_pending && opened.state.defense_menu &&
  opened.state.session.human_defense_choices && opened.state.session.recovery->ball_variant==0 &&
  opened.state.session.area_defender_cursor==5 && opened.state.session.area_sequence_result==3,
  "General field defensive entry did not create canonical choices while preserving inactive residue");
 const auto direction=step_match(opened.state,{MatchInputKind::tick,2,1,1},content);
 require(!direction.unsupported && direction.state.defense_menu->poll.defense.actions[0]==2 &&
  direction.state.session.human_defense_choices->actions[0]==2,"General field menu ignored its content-defined non-skip direction");
 const auto confirmed=step_match(direction.state,{MatchInputKind::tick,3,128,128},content);
 require(!confirmed.unsupported && confirmed.state.defense_menu->stage==MatchDefenseStage::choice_confirmed,
  "General field menu did not retain its confirmed non-skip choice");
 auto special=content;special.data->area_defense_menu->special_options->field_action2[4]=AreaDefenseSpecialOption{1,std::nullopt};
 const auto blocked=step_match(confirmed.state,{MatchInputKind::tick,4},special);
 require(blocked.unsupported && blocked.state.last_sequence==confirmed.state.last_sequence &&
  blocked.state.demo_rng==confirmed.state.demo_rng && blocked.state.defense_menu->poll.cursor==0,
  "A pending defensive special chooser changed the ordinary field input");
 const auto registered=step_match(confirmed.state,{MatchInputKind::tick,4},content);
 require(!registered.unsupported && registered.state.defense_menu->poll.cursor==1 &&
  registered.state.session.human_defense_choices->actions[0]==2 && registered.state.session.human_defense_choices->subtypes[0]==0,
  "General field defensive registration remains skip-only");
 MatchContentIdentity identity{};identity[0]=1;std::ostringstream saved(std::ios::binary);write_match_save(saved,registered.state,identity);
 std::istringstream saved_input(saved.str(),std::ios::binary);const auto restored=load_match_save(saved_input,identity);
 std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
 require(saved.str()==again.str(),"General field menu changed its canonical/UI choices on reload");
 auto known=registered.state;known.mode=MatchTimingMode::original_backed;known.demo_rng=0;
 known.home_keeper_y=std::uint8_t{109};known.home_keeper_y_tracked=true;
 require(supports_tracked_home_keeper_y(known),"An authentic current keeper-Y capture was rejected by timing/coordinate profiles");
 {
  auto human=known;human.random_values_known=true;human.defense_menu.reset();human.session.human_defense_choices.reset();
  human.session.current.field.side=0;human.session.current.field.ball_owner=5;human.session.scheduling->selected_ids={12,0,0,0,0};
  auto c=content;c.data->action_menu=ActionMenuContent{};
  const auto blocked_home=step_match(human,{MatchInputKind::tick,human.last_sequence+1},c);
  require(blocked_home.unsupported==UnsupportedCapability::presentation && blocked_home.state.last_sequence==human.last_sequence,
   "Strict home field opening fabricated a completed menu presentation");
  c.field_encounter_observation=FieldEncounterObservation{};
  c.field_encounter_observation->presentation=FieldEncounterPresentation{64,3,std::uint8_t{7}};
  const auto captured=step_match(human,{MatchInputKind::tick,human.last_sequence+1},c);
  require(!captured.unsupported && captured.state.session.phase==FieldSessionPhase::human_action_menu &&
   captured.state.session.control->facing==64 && captured.state.session.control->motion_requested==3 &&
   (captured.state.session.experience->totals[10]>>8)==7 && !captured.state.random_values_known,"Strict home menu overwrote its authentic presentation result or retained stale script RNG provenance");
 }
 {
  auto shot=registered.state;auto& s=shot.session;s.phase=FieldSessionPhase::keeper_presentation_pending;
  shot.defense_menu.reset();s.action->action=0;s.action->cursor=0;s.action->menu_route=0;
  s.current.field.ball_x=52;s.current.field.ball_y=124;s.current.field.ball_cell=5;s.current.field.selected_defenders=1;
  s.scheduling->selected_ids.fill(0);s.saved_ball_flight_flag=0;s.recovery->opposing_player=0;
  s.shot_flight=ShotFlightContext{0,5,255,false};s.ball_trajectory=BallTrajectoryContext{52u<<8,124u<<8,0,0,0,0};
  auto c=content;c.data->action_menu=ActionMenuContent{};
  c.data->action_menu->keeper_directions=std::array<std::uint8_t,4>{0,1,255,255};
  c.data->action_menu->keeper_icons=std::array<std::uint8_t,2>{10,11};
  const auto opened_keeper=step_match(shot,{MatchInputKind::presentation_complete,shot.last_sequence+1},c);
  require(!opened_keeper.unsupported && opened_keeper.state.session.action->menu_route==4,
   "Field-origin shot did not enter the real human goalkeeper menu");
  const auto selected_keeper=step_match(opened_keeper.state,{MatchInputKind::tick,opened_keeper.state.last_sequence+1,2,2},c);
  require(!selected_keeper.unsupported && selected_keeper.state.retained_defense_action==1 &&
   (selected_keeper.state.session.action->cursor&128u),"Field-origin keeper menu ignored its ordinary punch direction");
  auto prepared=shot;prepared.session.phase=FieldSessionPhase::field_action_handoff;
  prepared.session.current.field.selected_defenders=0;prepared.session.shot_flight.reset();prepared.session.ball_trajectory.reset();
  prepared.session.control->last_carrier_cell=128;prepared.ball_fraction=MatchBallFraction{91,37};
  const auto approach=step_match(prepared,{MatchInputKind::tick,prepared.last_sequence+1},c);
  require(!approach.unsupported && approach.state.session.phase==FieldSessionPhase::shot_approach_ready &&
   approach.state.ball_fraction && approach.state.ball_fraction->x==91 && approach.state.ball_fraction->y==37,
   "A non-flight field handoff discarded authentic ball fractions beforeDD0B");
  prepared.ball_fraction.reset();auto observed_position=c;observed_position.field_encounter_observation=FieldEncounterObservation{};
  observed_position.field_encounter_observation->position=AreaShotFlightPosition{91,37,0,0};
  const auto positioned=step_match(prepared,{MatchInputKind::tick,prepared.last_sequence+1},observed_position);
  require(!positioned.unsupported && positioned.state.ball_fraction && positioned.state.ball_fraction->x==91 &&
   positioned.state.ball_fraction->y==37,"An explicit current ball-position observation did not establish its low bytes");
 }
 {
  auto strict=known;strict.defense_menu.reset();strict.session.phase=FieldSessionPhase::field_attack_prepared;
  strict.random_values_known=false;const auto blocked_rng=step_match(strict,{MatchInputKind::tick,strict.last_sequence+1},content);
  require(blocked_rng.unsupported==UnsupportedCapability::random_state && blocked_rng.state.last_sequence==strict.last_sequence,
   "Strict field prefix initialization consumed unknown E2");
  auto observed=content;observed.field_encounter_observation=FieldEncounterObservation{};
  observed.field_encounter_observation->random_values=std::array<std::uint8_t,2>{13,3};
  const auto initialized=step_match(strict,{MatchInputKind::tick,strict.last_sequence+1},observed);
  require(!initialized.unsupported && initialized.state.session.phase==FieldSessionPhase::field_contact_ready &&
   initialized.state.home_keeper_y==109 && initialized.state.home_keeper_y_tracked,
   "Explicit strict prefix sampling lost current keeper position");
  strict.home_keeper_y.reset();strict.home_keeper_y_tracked=false;
  const auto unknown=step_match(strict,{MatchInputKind::tick,strict.last_sequence+1},observed);
  require(!unknown.unsupported && !unknown.state.home_keeper_y && !unknown.state.home_keeper_y_tracked,
   "A field operation reconstructed an unknown current keeper coordinate");
 }
 {
  auto full=known;auto& s=full.session;s.current.field.selected_defenders=4;s.scheduling->selected_ids={1,2,3,4,0};
  s.action->cursor=4;full.defense_menu->defender_count=4;full.defense_menu->poll.cursor=4;
  for(unsigned i=0;i<4;++i){full.defense_menu->poll.defense.actions[i]=6;s.human_defense_choices->actions[i]=6;}
  full.retained_defense_action=std::uint8_t{6};
  const MatchInput input{MatchInputKind::tick,full.last_sequence+1,1,1};
  require(step_match(full,input,content).unsupported.has_value(),"Strict full prefix invented the unused selected-player byte");
  auto observed=content;observed.field_encounter_observation=FieldEncounterObservation{};
  observed.field_encounter_observation->full_prefix_raw_player=std::uint8_t{7};
  require(step_match(full,input,observed).unsupported.has_value(),"Strict count4 invented its raw060F scratch choice");
  observed.field_encounter_observation->fifth_raw_choice=std::uint8_t{255};
  const auto written=step_match(full,input,observed);
  require(!written.unsupported && written.state.session.human_defense_choices->actions[4]==2 &&
   written.state.session.scheduling->selected_ids[4]==0,"Strict field scratch write changed padding or omitted observed060F");
 }
 {
  auto r=runtime;r.defense_menu.reset();r.session.phase=FieldSessionPhase::attack_choice_pending;
  r.session.current.field.side=0;r.session.current.field.ball_owner=5;r.session.current.field.selected_defenders=0;
  r.session.scheduling->selected_ids.fill(0);r.session.action->action=3;r.session.recovery->ball_variant=0;
  r.session.area_defender_cursor=4;r.session.area_sequence_result=2;
  auto c=content;c.data->ai_field_choice=AiFieldChoiceContent{};
  c.data->field_encounter_one_two_options=std::array<std::uint8_t,118>{};c.data->field_encounter_one_two_options->fill(1);
  c.data->attack.moves[3].push_back({0,0,5,24});
  const auto opened_partner=step_match(r,{MatchInputKind::tick,1},c);
  require(!opened_partner.unsupported && opened_partner.state.session.phase==FieldSessionPhase::field_one_two_partner &&
   opened_partner.state.target_chooser && opened_partner.state.session.area_ai_target->recipient==1,
   "Human one-two did not open the actual full-list chooser");
  auto chosen=opened_partner.state;
  for(unsigned cursor=0;cursor<9;++cursor) {
   const auto view=match_teammate_target_view(chosen);
   require(view && view->count==(cursor<8?4:1) && view->index==cursor%4 &&
    view->ids[view->index]==chosen.session.area_ai_target->recipient,"One-two display page lost its full-list global cursor");
   std::ostringstream bytes(std::ios::binary);write_match_save(bytes,chosen,identity);
   std::istringstream reload(bytes.str(),std::ios::binary);chosen=load_match_save(reload,identity);
   const auto right=step_match(chosen,{MatchInputKind::tick,chosen.last_sequence+1,1,1},c);
   require(!right.unsupported,"One-two failed to move through its ninth partner");chosen=right.state;
  }
  require(chosen.target_chooser->index==0 && chosen.session.area_ai_target->recipient==1,"One-two right wrap differs from its original full list");
  const auto left=step_match(chosen,{MatchInputKind::tick,chosen.last_sequence+1,2,2},c);
  require(!left.unsupported && left.state.target_chooser->index==8 && left.state.session.area_ai_target->recipient==10,
   "One-two left wrap truncated the ninth partner");
  const auto cancel=step_match(left.state,{MatchInputKind::tick,left.state.last_sequence+1,64,64},c);
  require(!cancel.unsupported && cancel.state.session.phase==FieldSessionPhase::human_action_menu &&
   !cancel.state.target_chooser && !cancel.state.session.area_ai_target && cancel.state.session.current.clock.remaining==r.session.current.clock.remaining,
   "One-two cancel charged a field preparation or lost the human menu");
  auto empty=r;for(unsigned id=1;id<=10;++id)if(id!=5){auto& m=empty.session.current.field.motion[field_motion_index(static_cast<std::uint8_t>(id))];m.x=180u<<8;m.y=160u<<8;}
  const auto unavailable=step_match(empty,{MatchInputKind::tick,1},c);
  require(!unavailable.unsupported && unavailable.state.session.phase==FieldSessionPhase::field_one_two_partner &&
   !unavailable.state.session.area_ai_target && unavailable.events.size()==1 && unavailable.events[0].presentation.id==17,
   "An empty one-two partner list did not retain the genuine display17 input boundary");
  for(const auto button:{std::uint8_t{64},std::uint8_t{128}}) {
   const auto back=step_match(unavailable.state,{MatchInputKind::tick,2,button,button},c);
   require(!back.unsupported && back.state.session.phase==FieldSessionPhase::human_action_menu &&
    back.state.session.current.field.roster[5].stamina==r.session.current.field.roster[5].stamina,
    "No-partner A/B did not return without a stamina charge");
  }
 }
 {
  auto pass=runtime;auto& s=pass.session;s.phase=FieldSessionPhase::field_action_handoff;
  s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
  s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
  s.action->action=1;s.action->menu_route=0;s.control->last_carrier_cell=128;
  s.current.field.side=0;s.current.field.ball_owner=5;s.current.field.selected_defenders=1;
  s.scheduling->selected_ids={12,0,0,0,0};s.area_defender_cursor=1;s.area_sequence_result=0;
  s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={2,255,255,255,255};
  s.area_ai_target=PhaseSessionState::AreaAiTarget{6,s.current.field.ball_cell,0};
  pass.retained_defense_action=std::uint8_t{2};pass.ball_fraction=MatchBallFraction{91,37};
  auto c=content;c.data->movement=FieldPhaseContent{};c.data->ai_pass_defense=AiPassDefenseContent{};
  c.ball_velocity=BallVelocityContent{};c.pass_distance=PassDistanceContent{};
  const auto before=resume_match_bytes(pass,identity);const auto flight=step_match(pass,client_input(pass,0,0),c);
  require(!flight.unsupported,flight.diagnostic.empty()?"Native same-cell field pass is unsupported":flight.diagnostic.c_str());
  require(flight.state.session.phase==FieldSessionPhase::ordinary_pass_flight_arrival && flight.state.session.ball_trajectory &&
   flight.state.session.ball_trajectory->vx==0 && flight.state.session.ball_trajectory->vy==0 &&
   flight.state.ball_fraction->x==91 && flight.state.ball_fraction->y==37 &&
   flight.state.session.current.clock.remaining==pass.session.current.clock.remaining && resume_match_bytes(pass,identity)==before,
   "Native same-cell field pass lost its declared stationary velocity/fraction policy or repeated its clock");
  for(const auto raw_subtype:{std::uint8_t{0},std::uint8_t{128}}) {
  auto one_two=pass;one_two.session.action->action=3;one_two.session.recovery->attack_subtype=raw_subtype;
  one_two.action5_projection=MatchAction5Projection{77,182,238};
  auto one_two_content=c;one_two_content.field_encounter_observation=FieldEncounterObservation{};
  one_two_content.field_encounter_observation->position=AreaShotFlightPosition{91,37,0x1234,0xfedc};
   const auto unknown_before=resume_match_bytes(one_two,identity);
   const auto missing_distance=step_match(one_two,client_input(one_two,0,0),one_two_content);
   require(missing_distance.unsupported && missing_distance.events.empty() &&
    resume_match_bytes(missing_distance.state,identity)==unknown_before,
    "Native DFD9 fabricated unknown062B from default scratch");
   one_two_content.field_encounter_observation->retained_flight_distance=std::uint8_t{77};
  const auto first_leg=step_match(one_two,client_input(one_two,0,0),one_two_content);
   require(!first_leg.unsupported && first_leg.state.defense_menu && first_leg.state.defense_menu->one_two_runner==5 &&
    first_leg.state.session.physical_ball_distance62b==std::uint8_t{77} && first_leg.state.session.shot_flight->distance==77,
   "Native one-two lost its independently retained runner");
   auto known=one_two;known.session.physical_ball_distance62b=std::uint8_t{77};
   auto known_content=one_two_content;known_content.field_encounter_observation->retained_flight_distance.reset();
   const auto retained=step_match(known,client_input(known,0,0),known_content);
   require(!retained.unsupported && retained.state.session.physical_ball_distance62b==std::uint8_t{77},
    "DFD9 ignored an independently known current062B");
   known_content.field_encounter_observation->retained_flight_distance=std::uint8_t{0};
   const auto known_before=resume_match_bytes(known,identity);
   const auto conflict=step_match(known,client_input(known,0,0),known_content);
   require(conflict.unsupported && conflict.events.empty() && resume_match_bytes(conflict.state,identity)==known_before,
    "Contradictory DFD9 observation replaced a known physical byte");
  const auto full=resume_match_bytes(first_leg.state,identity);std::istringstream first_saved(full,std::ios::binary);
  auto first_restored=load_match_save(first_saved,identity);
  std::istringstream phase_saved(resume_phase_bytes(first_restored.session),std::ios::binary);
  first_restored.session=load_phase_session(phase_saved);
  require(resume_match_bytes(first_restored,identity)==full && first_restored.action5_projection &&
   first_restored.action5_projection->direction==s.recovery->x_jitter_control && first_restored.action5_projection->x_fraction==0x34 &&
   first_restored.action5_projection->y_fraction==0xdc,"Canonical one-two codec discarded independently observed physical velocity LOW bytes");
  require(first_restored.session.recovery->attack_subtype==raw_subtype,"Canonical one-two codec lost its actual weakened-action bit");
  }
  auto strict=pass;strict.mode=MatchTimingMode::original_backed;strict.demo_rng=0;strict.random_values_known=true;
  const auto strict_before=resume_match_bytes(strict,identity);const auto missing=step_match(strict,client_input(strict,0,0),c);
  require(missing.unsupported && resume_match_bytes(missing.state,identity)==strict_before,
   "Strict same-cell flight invented original prior velocity");
  auto observed=c;observed.field_encounter_observation=FieldEncounterObservation{};
  observed.field_encounter_observation->position=AreaShotFlightPosition{91,37,0x1234,0xfedc};
  const auto actual=step_match(strict,client_input(strict,0,0),observed);
  require(!actual.unsupported && actual.state.session.ball_trajectory->vx==0x1234 &&
   actual.state.session.ball_trajectory->vy==0xfedc,"Strict same-cell pass lost explicitly observed prior velocity");
  auto absent=pass;absent.ball_fraction.reset();const auto absent_before=resume_match_bytes(absent,identity);
  const auto unknown=step_match(absent,client_input(absent,0,0),c);
  require(unknown.unsupported && resume_match_bytes(unknown.state,identity)==absent_before,
   "Native field pass invented unknown current fractions");
  auto legacy=pass;legacy.session.lifecycle.reset();
  require(step_match(legacy,client_input(legacy,0,0),c).unsupported.has_value(),
   "Native stationary policy escaped into the old no-lifecycle pass adapter");
 }
 for(const std::uint8_t side:{std::uint8_t{0},std::uint8_t{11}}) {
  auto shot=runtime;auto& s=shot.session;s.lifecycle=ClassicMatchLifecycleContext{};
  s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
  s.phase=FieldSessionPhase::shot_flight_pending;s.action->action=0;s.action->menu_route=0;s.recovery->attack_subtype=0;
  s.control->last_carrier_cell=128;s.current.field.side=side;s.current.field.ball_owner=side?17:5;
  s.current.field.ball_x=side?52:204;s.current.field.ball_y=124;
  s.current.field.ball_cell=field_cell_at(s.current.field.ball_x,s.current.field.ball_y);
  s.current.field.elapsed=0;s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);
  s.human_defense_choices=HumanDefenseChoices{};s.area_defender_cursor=0;s.area_sequence_result=255;
  s.shot_flight=ShotFlightContext{0,s.current.field.ball_cell,255,false};shot.ball_fraction=MatchBallFraction{91,37};
  auto c=content;c.data->movement=FieldPhaseContent{};c.ball_velocity=BallVelocityContent{};
  const auto before=resume_match_bytes(shot,identity);const auto native=step_match(shot,client_input(shot,0,0),c);
  require(!native.unsupported,native.diagnostic.empty()?"Native same-cell shot is unsupported":native.diagnostic.c_str());
  require(native.state.session.ball_trajectory && !native.state.session.ball_trajectory->vx &&
   !native.state.session.ball_trajectory->vy && native.state.ball_fraction->x==91 && native.state.ball_fraction->y==37 &&
   native.state.session.current.clock.remaining==s.current.clock.remaining && resume_match_bytes(shot,identity)==before,
   "Native same-cell shot changed its stationary policy, known fractions, input or clock");
  (void)resume_match_bytes(native.state,identity);
  auto strict=shot;strict.mode=MatchTimingMode::original_backed;strict.demo_rng=0;strict.random_values_known=true;
  const auto strict_before=resume_match_bytes(strict,identity);const auto missing=step_match(strict,client_input(strict,0,0),c);
  require(missing.unsupported && resume_match_bytes(missing.state,identity)==strict_before,
   "Strict same-cell shot fabricated original prior velocity");
  c.field_encounter_observation=FieldEncounterObservation{};
  c.field_encounter_observation->position=AreaShotFlightPosition{91,37,0x1234,0xfedc};
  const auto observed=step_match(strict,client_input(strict,0,0),c);
  require(!observed.unsupported && observed.state.session.ball_trajectory->vx==0x1234 &&
   observed.state.session.ball_trajectory->vy==0xfedc,"Strict same-cell shot discarded actual observed velocity");
  c.field_encounter_observation.reset();auto absent=shot;absent.ball_fraction.reset();
  const auto absent_before=resume_match_bytes(absent,identity);const auto unknown=step_match(absent,client_input(absent,0,0),c);
  require(unknown.unsupported && resume_match_bytes(unknown.state,identity)==absent_before,
   "Native same-cell shot invented unknown current fractions");
  auto legacy=shot;legacy.session.lifecycle.reset();
  require(step_match(legacy,client_input(legacy,0,0),c).unsupported.has_value(),
   "Native stationary shot policy escaped into an old no-lifecycle session");
 }
 field_stale_cell_admission_keeps_legacy_coherence_and_invalid_input_atomics();std::cout<<"PASS stale_field_guards\n";
 field_result0_cached_cell_pipeline(false);std::cout<<"PASS coherent_field_result0_control\n";
 field_result0_cached_cell_pipeline(true);std::cout<<"PASS stale_field_result0_lifetime\n";
 field_hdc_retirement_checks();
 field_recovery_retains_stale_trailing_slots();std::cout<<"PASS field_recovery_stale_trailing_slots\n";
 field_added_time_bit128_resumes_active_control();std::cout<<"PASS field_added_time_bit128\n";
 std::cout<<"Field encounter session checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
