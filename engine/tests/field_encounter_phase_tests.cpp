#include "captain/action_menu.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/match_save.hpp"
#include "captain/defender_selection.hpp"
#include "captain/approach_session.hpp"
#include "captain/ball_flight_session.hpp"
#include "captain/keeper_session.hpp"
#include "captain/keeper_outcome_session.hpp"
#include "captain/recovery_session.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
template<class F> void rejects_at(unsigned line,F operation) {
 bool rejected=false;try{operation();}catch(const std::invalid_argument&){rejected=true;}
 if(!rejected)throw std::runtime_error("Malformed field encounter state accepted at line "+std::to_string(line));
}
#define rejects(...) rejects_at(__LINE__, __VA_ARGS__)
captain::AreaDefenseMenuContent menu_content() {
 captain::AreaDefenseMenuContent content{};content.directions[0]={0,2,6,1};
 content.field_icons=std::array<std::uint8_t,7>{0,1,2,3,4,5,6};
 content.home_keeper_directions=std::array<std::uint8_t,4>{4,4,255,3};
 content.home_keeper_icons=std::array<std::uint8_t,7>{0,1,2,3,4,5,6};return content;
}
void full_field_prefix_keeps_unused_choice_write() {
 using namespace captain;
 for(unsigned count=1;count<=4;++count)for(const auto direction:{1u,2u,8u}) {
  DefenseMenuPollState state{};state.cursor=static_cast<std::uint8_t>(count);
  std::array<std::uint8_t,5> selected{};
  for(unsigned i=0;i<count;++i){selected[i]=static_cast<std::uint8_t>(i+1);state.defense.actions[i]=6;}
  state.flash_counter=192;
  if(count<4)state.defense.subtypes[count]=128;
  const auto changed=poll_defense_menu(state,static_cast<std::uint8_t>(count),selected,true,
                                     static_cast<std::uint8_t>(direction),menu_content(),false,255);
  require(changed.scratch_write && changed.scratch_write->address==0x60bu+count && changed.scratch_write->value==(direction==8?3:4),
          "Full field prefix discarded an original unused choice write");
  if(count<4)require(changed.state.defense.actions[count]==(direction==8?3:4) && !changed.state.defense.subtypes[count],"Unused choice write did not clear its subtype");
  require(!changed.state.flash_counter,"Changed unused choice must reset flash");
  require(changed.presentation.empty() && changed.state.cursor==count,"Unused choice write invented menu presentation or cursor movement");
  for(unsigned i=0;i<count;++i)require(changed.state.defense.actions[i]==6,"Unused choice write changed an active defense");
  auto prior=changed.state;prior.flash_counter=192;
  const auto unchanged=poll_defense_menu(prior,static_cast<std::uint8_t>(count),selected,true,
                                       static_cast<std::uint8_t>(direction),menu_content(),false,changed.scratch_write->value);
  require(!unchanged.scratch_write && unchanged.state.flash_counter==192,"Unchanged unused choice wrote or reset flash");
  const auto complete=poll_defense_menu(state,static_cast<std::uint8_t>(count),selected,true,129,menu_content());
  require(complete.boundary==DefenseMenuBoundary::complete && !complete.scratch_write,"Confirm must precede a full-prefix direction");
  const auto back=poll_defense_menu(state,static_cast<std::uint8_t>(count),selected,true,65,menu_content());
  require(back.state.cursor==count-1 && !back.scratch_write,"Back must precede a full-prefix direction");
  auto area_content=menu_content();area_content.directions[2]={0,2,6,1};
  if(count==4) {
   rejects([&]{poll_defense_menu(state,4,selected,true,1,menu_content());});
   rejects([&]{poll_defense_menu(state,4,selected,false,1,area_content);});
  }
  const auto area_changed=poll_defense_menu(state,static_cast<std::uint8_t>(count),selected,false,
                                            1,area_content,false,255);
  require(area_changed.scratch_write && area_changed.scratch_write->address==0x60bu+count &&
          area_changed.scratch_write->value==4,"1F:D45F area confirm-slot direction lost trailing scratch write");
 }
 for(unsigned count=1;count<=4;++count)for(const auto unused:{7u,255u})for(unsigned direction=0;direction<4;++direction) {
  DefenseMenuPollState state{};state.cursor=static_cast<std::uint8_t>(count);state.flash_counter=192;
  std::array<std::uint8_t,5> selected{};
  for(unsigned i=0;i<count;++i){selected[i]=static_cast<std::uint8_t>(i+1);state.defense.actions[i]=6;}
  selected[count]=static_cast<std::uint8_t>(unused);
  const auto result=poll_defense_menu(state,static_cast<std::uint8_t>(count),selected,true,
                                    static_cast<std::uint8_t>(1u<<direction),menu_content(),false,255);
  require(result.scratch_write && result.scratch_write->value==menu_content().directions[0][direction],
          "Nonzero unused selected ID must choose the field direction row");
  require(!result.state.flash_counter && result.presentation.empty(),"Unused field-row write changed visible menu scope");
 }
}
captain::PhaseSessionState field_state(captain::FieldSessionPhase phase,unsigned side) {
 using namespace captain;
 PhaseSessionState s{};s.phase=phase;auto& f=s.current.field;
 f.side=static_cast<std::uint8_t>(side);f.ball_owner=static_cast<std::uint8_t>(side+7);
 f.ball_x=100;f.ball_y=120;f.ball_cell=field_cell_at(100,120);f.selected_defenders=2;f.elapsed=1;
 for(auto& player:f.roster)player={4,0,400};
 for(auto& player:f.motion){player.x=(100u<<8)|17u;player.y=(120u<<8)|211u;}
 s.current.clock.remaining=137;s.action=ActionContext{};s.action->action=2;s.action->power=7;
 s.control=ControlContext{};s.control->controlled_player=1;s.control->last_carrier_cell=129;
 s.recovery=RecoveryContext{};s.recovery->ball_variant=1;s.scheduling=SchedulingContext{};
 s.scheduling->selected_ids=side?std::array<std::uint8_t,5>{1,4,0,0,0}:std::array<std::uint8_t,5>{12,17,0,0,0};
 s.experience=ExperienceState{};s.area_special_cursor=8;s.human_defense_choices=HumanDefenseChoices{};
 s.human_defense_choices->actions={0,2,255,255,255};s.area_defender_cursor=1;s.area_sequence_result=3;
 if(phase==FieldSessionPhase::field_defense_menu || phase==FieldSessionPhase::field_attack_prepared) {
  s.area_defender_cursor=5;s.control->last_carrier_cell=125;
 }
 if(phase==FieldSessionPhase::field_attack_presentation) {
  s.action->action=1;s.control->last_carrier_cell=1;
 }
 const bool contact=phase>=FieldSessionPhase::field_contact_prepared && phase<=FieldSessionPhase::field_contact_added_time;
 if(contact || phase==FieldSessionPhase::field_ball_recovery || phase==FieldSessionPhase::field_restart_pending) {
  s.recovery->opposing_player=s.scheduling->selected_ids[1];
  s.area_contact=AreaContactContext{1,2,0,0,12,80};
  if(phase!=FieldSessionPhase::field_contact_prepared) {
   s.area_contact->strength=8;s.area_contact->loss=2;s.area_contact->score=128;s.area_contact->result=1;
   s.area_contact->defense_subtype=128;s.area_sequence_result=1;
  }
 }
 if(phase==FieldSessionPhase::field_prefix_done || phase==FieldSessionPhase::field_prefix_added_time ||
    phase==FieldSessionPhase::field_dispatch_ready || phase==FieldSessionPhase::field_action_handoff) {
  s.area_defender_cursor=2;s.area_sequence_result=1;
 }
 if(phase==FieldSessionPhase::field_contact_added_time || phase==FieldSessionPhase::field_prefix_added_time) {
  s.current.clock.remaining=0;s.current.clock.extra_time=12;
 }
 if(phase==FieldSessionPhase::field_ball_recovery) {
  f.selected_defenders=0;s.area_sequence_result=2;s.area_contact->result=2;
 }
 if(phase==FieldSessionPhase::field_restart_pending) {
  s.area_sequence_result=4;s.area_contact->result=4;s.recovery->ball_variant=0;
 }
 if(phase==FieldSessionPhase::field_action_handoff) {
  s.action->action=1;f.elapsed=0;
 }
 return s;
}
std::string session_bytes(const captain::PhaseSessionState& s) {
 std::ostringstream out(std::ios::binary);captain::write_phase_session(out,s);return out.str();
}
void general_field_boundaries_roundtrip() {
 using namespace captain;
 MatchContentIdentity identity{};identity[0]=7;
 for(const auto side:{0u,11u})for(unsigned number=524;number<=537;++number) {
  const auto s=field_state(static_cast<FieldSessionPhase>(number),side);
  const auto raw=session_bytes(s);std::istringstream in(raw,std::ios::binary);
  require(session_bytes(load_phase_session(in))==raw,"General field session changed on reload");
  for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}) {
   MatchRuntimeState match{};match.session=s;match.mode=mode;match.demo_rng=mode==MatchTimingMode::provisional_demo?1:0;
   match.retained_defense_action=2;
   std::ostringstream full(std::ios::binary);write_match_save(full,match,identity);
   std::istringstream saved(full.str(),std::ios::binary);const auto loaded=load_match_save(saved,identity);
   std::ostringstream again(std::ios::binary);write_match_save(again,loaded,identity);
   require(full.str()==again.str(),"General field match save changed on reload");
  }
  rejects([&]{std::istringstream truncated(raw.substr(0,raw.size()-1),std::ios::binary);load_phase_session(truncated);});
 }
}
void malformed_field_contexts_reject_before_output() {
 using namespace captain;
 for(const auto side:{0u,11u}) {
  const auto s=field_state(FieldSessionPhase::field_contact_compared,side);const auto before=session_bytes(s);
  for(unsigned mutation=0;mutation<10;++mutation) {
   auto bad=s;
   if(mutation==0)bad.current.field.selected_defenders=static_cast<std::uint8_t>(side?5:6);
   if(mutation==1)bad.area_defender_cursor=2;
   if(mutation==2)bad.human_defense_choices.reset();
   if(mutation==3)bad.scheduling->selected_ids[1]=static_cast<std::uint8_t>(side+1);
   if(mutation==4)bad.area_contact.reset();
   if(mutation==5)bad.area_contact->loss=3;
   if(mutation==6)bad.recovery->opposing_player=s.scheduling->selected_ids[0];
   if(mutation==7)bad.area_defense=KeeperAreaDefenseContext{};
   if(mutation==8)bad.action->menu_route=1;
   if(mutation==9)bad.area_contact->result=5;
   std::ostringstream out(std::ios::binary);rejects([&]{write_phase_session(out,bad);});
   require(out.str().empty(),"Malformed field writer emitted a partial snapshot");
  }
  require(session_bytes(s)==before,"Malformed field operation changed valid input");
 }
}
void canonical_field_menu_snapshot_and_external_projection() {
 using namespace captain;
 MatchContentIdentity identity{};identity[0]=7;
 auto s=field_state(FieldSessionPhase::field_defense_menu,11);s.phase=FieldSessionPhase::field_contact_pending;
 s.human_defense_choices->actions[2]=4;s.human_defense_choices->actions[4]=17;
 s.human_defense_choices->subtypes[4]=128;
 const auto raw=session_bytes(s);std::istringstream source(raw,std::ios::binary);
 const auto restored=load_phase_session(source);
 require(static_cast<unsigned char>(raw[10])==142 && session_bytes(restored)==raw &&
         restored.human_defense_choices->actions[4]==17,"Field menu lost its fifth unused raw choice in marker142");
 for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}) {
  MatchRuntimeState match{};match.session=s;match.mode=mode;match.demo_rng=mode==MatchTimingMode::provisional_demo?1:0;
  match.retained_defense_action=0;match.defense_menu=MatchDefenseMenu{};
  auto& menu=*match.defense_menu;menu.defender_count=2;menu.poll.cursor=1;
  for(unsigned i=0;i<4;++i) {
   menu.poll.defense.actions[i]=s.human_defense_choices->actions[i];menu.poll.defense.subtypes[i]=s.human_defense_choices->subtypes[i];
  }
  std::ostringstream out(std::ios::binary);write_match_save(out,match,identity);
  std::istringstream in(out.str(),std::ios::binary);const auto loaded=load_match_save(in,identity);
  std::ostringstream again(std::ios::binary);write_match_save(again,loaded,identity);
  require(out.str()==again.str(),"Canonical field menu and external projection changed on reload");
  for(unsigned mutation=0;mutation<5;++mutation) {
   auto bad=match;
   if(mutation==0)bad.defense_menu->poll.defense.actions[0]=2;
   if(mutation==1)bad.defense_menu->poll.cursor=3;
   if(mutation==2)bad.defense_menu->stage=MatchDefenseStage::ai_chosen;
   if(mutation==3)bad.defense_menu->poll.defense.pressed=128;
   if(mutation==4)bad.session.human_defense_choices.reset();
   std::ostringstream rejected(std::ios::binary);rejects([&]{write_match_save(rejected,bad,identity);});
   require(rejected.str().empty(),"Malformed field menu wrote a partial match save");
  }
 }
}
void shared_field_entry_preserves_inactive_cursor_before805F() {
 using namespace captain;
 for(const auto side:{0u,11u})for(unsigned action=0;action<=3;++action)for(unsigned cursor=0;cursor<=5;++cursor)
 for(const auto flag:{0u,1u})for(unsigned count=1;count<=(side?4u:5u);++count) {
  auto s=field_state(FieldSessionPhase::field_defense_menu,side);s.phase=FieldSessionPhase::field_contact_pending;
  s.human_defense_choices.reset();s.action->action=static_cast<std::uint8_t>(action);
  s.current.field.selected_defenders=static_cast<std::uint8_t>(count);s.scheduling->selected_ids.fill(0);
  for(unsigned i=0;i<count;++i)s.scheduling->selected_ids[i]=static_cast<std::uint8_t>((side?1u:12u)+i);
  s.saved_ball_flight_flag=static_cast<std::uint8_t>(flag);s.area_defender_cursor=static_cast<std::uint8_t>(cursor);
  const auto raw=session_bytes(s);std::istringstream in(raw,std::ios::binary);
  require(session_bytes(load_phase_session(in))==raw,"Shared field entry reinterpreted an inactive cursor as a current defender index");
  auto retained=s;retained.area_defender_cursor=65;
  const auto retained_bytes=session_bytes(retained);std::istringstream retained_input(retained_bytes,std::ios::binary);
  require(session_bytes(load_phase_session(retained_input))==retained_bytes,"Field entry changed the inactive pre805F cursor");
 }
}
void home_field_menu_retains_prior_action_across_actual_inputs_and_reload() {
 using namespace captain;MatchContentIdentity identity{};identity[0]=7;
 MatchContent content{};content.data=ShotContent{};
 content.data->field_encounter_comparison=FieldEncounterComparisonContent{};
 content.data->field_encounter_flow=FieldEncounterFlowContent{};
 content.data->action_menu=ActionMenuContent{};content.data->action_menu->directions[0]={0,1,3,2};
 content.data->ai_field_choice=AiFieldChoiceContent{};
 content.data->field_encounter_one_two_options=std::array<std::uint8_t,118>{};content.data->field_encounter_one_two_options->fill(1);
 content.data->attack.moves[3].push_back({0,0,5,24});
 content.field_encounter_observation=FieldEncounterObservation{};
 content.field_encounter_observation->random_values=std::array<std::uint8_t,2>{13,3};
 content.field_encounter_observation->presentation=FieldEncounterPresentation{0,0,std::uint8_t{1}};
 for(const auto owner:{1u,10u})for(const auto count:{1u,5u})for(unsigned prior=0;prior<=6;++prior)
 for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}) {
  MatchRuntimeState state{};state.session=field_state(FieldSessionPhase::field_defense_menu,0);
  auto& s=state.session;s.phase=FieldSessionPhase::field_contact_pending;s.human_defense_choices.reset();
  s.current.field.ball_owner=static_cast<std::uint8_t>(owner);s.current.field.selected_defenders=static_cast<std::uint8_t>(count);
  s.scheduling->selected_ids.fill(0);for(unsigned i=0;i<count;++i)s.scheduling->selected_ids[i]=static_cast<std::uint8_t>(12+i);
  s.current.field.roster[owner].type=0;state.mode=mode;state.demo_rng=mode==MatchTimingMode::provisional_demo?1:0;
  state.retained_defense_action=static_cast<std::uint8_t>(prior);
  const auto checkpoint=[&](MatchRuntimeState& current) {
   require(current.retained_defense_action==prior,"Home menu invented an original defensive-action clear or overwrite");
   std::ostringstream out(std::ios::binary);write_match_save(out,current,identity);
   std::istringstream in(out.str(),std::ios::binary);current=load_match_save(in,identity);
   std::ostringstream again(std::ios::binary);write_match_save(again,current,identity);
   require(out.str()==again.str(),"Home field menu/picker changed its prior action after F5-equivalent reload");
   auto malformed=current;malformed.session.current.field.side=1;std::ostringstream rejected(std::ios::binary);
   rejects([&]{write_match_save(rejected,malformed,identity);});require(rejected.str().empty(),"Malformed possession side wrote a partial save");
  };
  const auto advance=[&](unsigned pressed) {
   auto observed=content;
   if(state.session.phase!=FieldSessionPhase::field_contact_pending && state.session.phase!=FieldSessionPhase::action_menu_pending)
    observed.field_encounter_observation->presentation.reset();
   const auto next=step_match(state,{MatchInputKind::tick,state.last_sequence+1,static_cast<std::uint8_t>(pressed),static_cast<std::uint8_t>(pressed)},observed);
   if(next.unsupported)throw std::runtime_error("Home field menu input from phase"+std::to_string(static_cast<unsigned>(state.session.phase))+": "+next.diagnostic);state=next.state;checkpoint(state);
  };
  advance(0);require(state.session.phase==FieldSessionPhase::human_action_menu,"Home field entry did not open its real menu");
  advance(4);advance(128);require(state.session.phase==FieldSessionPhase::attack_choice_pending,"One-two A did not retain its chosen attack");
  advance(0);require(state.session.phase==FieldSessionPhase::field_one_two_partner,"One-two did not enter its genuine partner chooser");
  advance(1);advance(64);require(state.session.phase==FieldSessionPhase::human_action_menu && state.session.area_special_cursor==1,
   "One-two B did not return with its original prior action and raw global cursor");
  advance(4);advance(128);advance(0);checkpoint(state);
 }
}
void canonical_one_two_runner_metadata_roundtrips_without_duplicate_flight() {
 using namespace captain;MatchContentIdentity identity{};identity[0]=7;
 for(const auto side:{0u,11u})for(const auto returning:{false,true})for(const auto phase:{345u,346u,347u,348u,349u,523u})for(const auto residue:{255u,2u,3u,4u}) {
  if(phase==523 && residue!=255)continue;
  auto s=field_state(static_cast<FieldSessionPhase>(phase),side);auto& f=s.current.field;
  s.human_defense_choices.reset();s.action->action=3;s.recovery->attack_subtype=0;s.control->last_carrier_cell=0;
  f.selected_defenders=0;f.elapsed=0;s.scheduling->selected_ids.fill(0);s.saved_ball_flight_flag=1;
  s.area_defender_cursor=5;s.area_sequence_result=static_cast<std::uint8_t>(residue);
  const auto runner=static_cast<std::uint8_t>(side+2),partner=static_cast<std::uint8_t>(side+7);
  const auto recipient=returning?runner:partner;f.ball_owner=returning?partner:runner;
  f.ball_x=132;f.ball_y=124;f.ball_cell=field_cell_at(132,124);
  auto& receiver=f.motion[field_motion_index(recipient)];receiver.x=(140u<<8)|37u;receiver.y=(132u<<8)|199u;
  if(phase>=348 && phase!=523)f.ball_owner=recipient;
  if(phase==349){f.ball_x=140;f.ball_y=132;f.ball_cell=field_cell_at(140,132);}
  const auto destination=phase<=346?field_cell_at(140,132):field_cell_at(132,124);
  s.area_ai_target=PhaseSessionState::AreaAiTarget{recipient,destination,0};
  s.shot_flight=ShotFlightContext{5,destination,255,false};
  s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|17u),static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|211u),256,0,0,1};
  if(phase==523) {
   s.current.clock.remaining=0;s.current.clock.extra_time=12;f.selected_defenders=1;f.elapsed=1;
   s.area_defender_cursor=0;s.area_sequence_result=0;s.scheduling->selected_ids[0]=side?1:12;
   s.recovery->opposing_player=s.scheduling->selected_ids[0];
  }
  const auto raw=session_bytes(s);std::istringstream phasein(raw,std::ios::binary);
  require(session_bytes(load_phase_session(phasein))==raw,"Numeric one-two phase changed on reload");
  for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})for(unsigned prior=0;prior<=6;++prior) {
   MatchRuntimeState match{};match.session=s;match.mode=mode;match.demo_rng=mode==MatchTimingMode::provisional_demo?1:0;
   match.retained_defense_action=static_cast<std::uint8_t>(phase==523?2:prior);
   match.defense_menu=MatchDefenseMenu{};match.defense_menu->stage=MatchDefenseStage::ai_pass_handoff;
   match.defense_menu->one_two_runner=runner;
   std::ostringstream out(std::ios::binary);write_match_save(out,match,identity);
   std::istringstream in(out.str(),std::ios::binary);const auto restored=load_match_save(in,identity);
   std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
   require(out.str()==again.str(),"Numeric one-two runner metadata changed on reload");
   rejects([&]{std::istringstream shortfile(out.str().substr(0,out.str().size()-1),std::ios::binary);load_match_save(shortfile,identity);});
   for(unsigned mutation=0;mutation<8;++mutation) {
    auto bad=match;
    if(mutation==0)bad.defense_menu->one_two_runner=static_cast<std::uint8_t>(side^11u);
    if(mutation==1)bad.defense_menu->defender_count=1;
    if(mutation==2)bad.defense_menu->poll.cursor=1;
    if(mutation==3)bad.defense_menu->ai_pass_target=MatchAiPassTarget{recipient,destination};
    if(mutation==4)bad.defense_menu->poll.defense.actions[0]=0;
    if(mutation==5)bad.defense_menu->poll.defense.blink=13;
    if(mutation==6)bad.defense_menu->stage=MatchDefenseStage::ai_flight_arrived;
    if(mutation==7)bad.session.action->action=1;
    std::ostringstream rejected(std::ios::binary);rejects([&]{write_match_save(rejected,bad,identity);});
    require(rejected.str().empty(),"Forged one-two runner metadata wrote a partial save");
   }
  }
 }
}
void home_one_two_partner_picker_roundtrips_global_cursor() {
 using namespace captain;MatchContentIdentity identity{};identity[0]=7;
 auto s=field_state(static_cast<FieldSessionPhase>(538),0);s.human_defense_choices.reset();
 s.action->action=3;s.recovery->attack_subtype=0;s.current.clock.ball_mode=130;
 s.area_ai_target=PhaseSessionState::AreaAiTarget{1,field_cell_at(100,120),0};
 s.area_defender_cursor=5;s.area_special_cursor=0;
 for(unsigned id=1;id<=10;++id)s.current.field.motion[field_motion_index(id)].status=8;
 const auto raw=session_bytes(s);std::istringstream input(raw,std::ios::binary);
 require(session_bytes(load_phase_session(input))==raw,"One-two picker changed its inactive residue on reload");
 for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo})for(unsigned cursor=0;cursor<9;++cursor) {
  auto chosen=s;const auto id=static_cast<std::uint8_t>(cursor<6?cursor+1:cursor+2);
  chosen.area_ai_target->recipient=id;chosen.area_special_cursor=static_cast<std::uint8_t>(cursor);
  MatchRuntimeState match{};match.session=chosen;match.mode=mode;match.demo_rng=mode==MatchTimingMode::provisional_demo?1:0;
  match.target_chooser=MatchTargetChooser{static_cast<std::uint8_t>(cursor)};match.retained_defense_action=6;
  std::ostringstream out(std::ios::binary);write_match_save(out,match,identity);
  std::istringstream in(out.str(),std::ios::binary);const auto loaded=load_match_save(in,identity);
  std::ostringstream again(std::ios::binary);write_match_save(again,loaded,identity);
  require(out.str()==again.str(),"One-two picker lost its actual global nine-partner index");
  for(unsigned mutation=0;mutation<8;++mutation) {
   auto bad=match;
   if(mutation==0)bad.target_chooser->index=9;
   if(mutation==1)bad.session.area_ai_target->recipient=7;
   if(mutation==2)bad.session.area_ai_target->cell=255;
   if(mutation==3)bad.session.area_ai_target->cost=1;
   if(mutation==4)bad.session.current.clock.ball_mode=0;
   if(mutation==5)bad.session.human_defense_choices=HumanDefenseChoices{};
   if(mutation==6)bad.target_chooser.reset();
   if(mutation==7)bad.session.current.field.motion[field_motion_index(id)].x=120u<<8;
   std::ostringstream rejected(std::ios::binary);rejects([&]{write_match_save(rejected,bad,identity);});
   require(rejected.str().empty(),"Malformed one-two picker wrote a partial match save");
  }
 }
}
void empty_one_two_partner_dialog_keeps_absent_target() {
 using namespace captain;auto s=field_state(FieldSessionPhase::field_one_two_partner,0);
 s.human_defense_choices.reset();s.action->action=3;s.recovery->attack_subtype=0;
 s.current.clock.ball_mode=130;s.area_special_cursor=0;
 for(unsigned id=1;id<=10;++id)if(id!=s.current.field.ball_owner) {
  auto& m=s.current.field.motion[field_motion_index(static_cast<std::uint8_t>(id))];m.x=52u<<8;m.y=84u<<8;
 }
 const auto raw=session_bytes(s);std::istringstream in(raw,std::ios::binary);
 require(session_bytes(load_phase_session(in))==raw,"Empty one-two dialog invented a target on reload");
 MatchContentIdentity identity{};identity[0]=7;
 for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}) {
  MatchRuntimeState match{};match.session=s;match.mode=mode;match.demo_rng=mode==MatchTimingMode::provisional_demo?1:0;
  match.target_chooser=MatchTargetChooser{};
  std::ostringstream out(std::ios::binary);write_match_save(out,match,identity);
  std::istringstream full(out.str(),std::ios::binary);const auto restored=load_match_save(full,identity);
  std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
  require(out.str()==again.str(),"Empty partner dialog changed on full reload");
  auto bad=match;bad.target_chooser->index=1;rejects([&]{std::ostringstream o;write_match_save(o,bad,identity);});
  bad=match;bad.session.area_ai_target=PhaseSessionState::AreaAiTarget{1,field_cell_at(52,84),0};
  rejects([&]{std::ostringstream o;write_match_save(o,bad,identity);});
 }
}
void all_skipped_prefix_keeps_inactive_result() {
 using namespace captain;
 for(const auto side:{0u,11u})for(unsigned count=1;count<=(side?4u:5u);++count)
 for(const auto phase:{FieldSessionPhase::field_prefix_done,FieldSessionPhase::field_prefix_added_time,
                      FieldSessionPhase::field_dispatch_ready,FieldSessionPhase::field_action_handoff})
 for(const auto result:{2u,3u,4u,255u}) {
  auto s=field_state(phase,side);s.current.field.selected_defenders=static_cast<std::uint8_t>(count);
  s.scheduling->selected_ids.fill(0);s.human_defense_choices->actions.fill(255);
  for(unsigned i=0;i<count;++i){s.scheduling->selected_ids[i]=static_cast<std::uint8_t>((side?1u:12u)+i);s.human_defense_choices->actions[i]=6;}
  s.area_defender_cursor=static_cast<std::uint8_t>(count);s.control->last_carrier_cell=static_cast<std::uint8_t>(128u+count-1u);
  s.area_sequence_result=static_cast<std::uint8_t>(result);const auto raw=session_bytes(s);
  std::istringstream in(raw,std::ios::binary);require(session_bytes(load_phase_session(in))==raw,"All skipped prefix cleared its untouched result");
  auto bad=s;bad.human_defense_choices->actions[0]=0;rejects([&]{validate_phase_session(bad);});
 }
}
void field_shot_keeper_outcome_consumes_only_finished_contexts() {
 using namespace captain;ShotContent content{};content.experience=ExperienceContent{};
 content.experience->reward_factors.fill(64);content.experience->stage_bases.fill(100);content.punch_intervals.fill(8);
 MatchContentIdentity identity{};identity[0]=7;
 const auto roundtrip=[&](const PhaseSessionState& s,unsigned retained) {
  const auto raw=session_bytes(s);std::istringstream in(raw,std::ios::binary);
  require(session_bytes(load_phase_session(in))==raw,"Field keeper outcome phase changed on reload");
  for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}) {
   MatchRuntimeState match{};match.session=s;match.mode=mode;match.demo_rng=mode==MatchTimingMode::provisional_demo?1:0;
   match.retained_defense_action=static_cast<std::uint8_t>(retained);
   std::ostringstream out(std::ios::binary);write_match_save(out,match,identity);
   std::istringstream fullin(out.str(),std::ios::binary);const auto restored=load_match_save(fullin,identity);
   std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
   require(out.str()==again.str(),"Field keeper outcome full checkpoint changed on reload");
  }
 };
 for(const auto side:{0u,11u})for(const auto result:{0u,2u,3u})for(const auto action:{0u,1u}) {
  auto s=field_state(FieldSessionPhase::keeper_decided,side);auto& f=s.current.field;
  s.action->action=0;s.action->menu_route=side?4:0;s.score=MatchScoreContext{};
  s.area_defender_cursor=0;s.saved_ball_flight_flag=0;f.elapsed=0;
  f.ball_x=side?52:204;f.ball_y=124;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
  f.selected_defenders=1;s.scheduling->selected_ids.fill(0);s.scheduling->selected_ids[0]=static_cast<std::uint8_t>(side^11u);
  s.recovery->opposing_player=static_cast<std::uint8_t>(side^11u);
  s.shot_flight=ShotFlightContext{18,f.ball_cell,255,false};
  s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|17u),static_cast<std::uint16_t>((124u<<8)|211u),256,0,0,0};
  s.keeper_decision=KeeperDecisionContext{0,static_cast<std::uint8_t>(result),static_cast<std::uint8_t>(action),0,0};
  roundtrip(s,action);const auto before=session_bytes(s);
  const auto completed=resolve_session_keeper_outcome(s,*s.score,content).state;
  require(session_bytes(s)==before,"Keeper outcome modified its field-shot input");roundtrip(completed,action);
  if(!result) {
   require(completed.human_defense_choices && completed.phase==FieldSessionPhase::goal_celebration_pending,
           "Field goal discarded source choices before the actual acknowledgement");
   const auto ack=acknowledge_session_keeper_goal(completed,{0,3,0,0});roundtrip(ack,action);
   require(!ack.human_defense_choices && !ack.shot_flight && !ack.keeper_decision,"Goal acknowledgement retained consumed field attack contexts");
  } else require(!completed.human_defense_choices && !completed.shot_flight && !completed.keeper_decision,
                 "Completed keeper save retained consumed field attack contexts");
 }
}
void field_shot_handoff_does_not_repeat_attack_or_reset_cursor() {
 using namespace captain;
 ShotApproachContent approach{};approach.outer_distance.fill(2);approach.inner_distance.fill(3);approach.inner_distance_next=3;
 MovementGeometryContent geometry{};geometry.direction_thresholds.fill(65535);
 BallVelocityContent velocity{};velocity.quarter_wave.fill(256);
 ShotContent content{};content.goalkeepers.skills.resize(1);content.goalkeepers.skills[0].fill(20);
 content.keeper.skill_selectors={25,26,25,28};content.keeper.strength_curve.fill(240);
 for(auto& moves:content.keeper.moves)moves={{0,0,10,0}};
 content.movement=FieldPhaseContent{};content.movement->profiles.speeds.resize(1);content.movement->geometry=geometry;
 content.keeper_range=255;content.keeper_offset=128;content.keeper_thresholds={200,180,100,0};
 const auto roundtrip=[](const PhaseSessionState& s) {
  const auto raw=session_bytes(s);std::istringstream in(raw,std::ios::binary);
  require(session_bytes(load_phase_session(in))==raw,"Field shot handoff changed on reload");
  MatchContentIdentity identity{};identity[0]=7;
  for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}) {
   MatchRuntimeState match{};match.session=s;match.mode=mode;match.demo_rng=mode==MatchTimingMode::provisional_demo?1:0;
   match.retained_defense_action=s.keeper_decision?s.keeper_decision->defense_action:
    s.phase==FieldSessionPhase::keeper_presentation_pending && s.action->menu_route==4?0:s.human_defense_choices?6:0;
   std::ostringstream out(std::ios::binary);write_match_save(out,match,identity);
   std::istringstream fullin(out.str(),std::ios::binary);const auto restored=load_match_save(fullin,identity);
   std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
   require(out.str()==again.str(),"Field shot full match checkpoint changed on reload");
  }
 };
 for(const auto side:{0u,11u})for(const auto empty:{false,true})for(const auto loose:{false,true})
 for(unsigned incoming=0;incoming<=5;++incoming) {
  if(!empty && incoming!=2)continue;
  auto s=field_state(FieldSessionPhase::field_action_handoff,side);s.action->action=0;
  const auto x=side?(loose?180u:100u):(loose?100u:140u);
  s.current.field.ball_x=static_cast<std::uint8_t>(x);s.current.field.ball_y=120;s.current.field.ball_cell=field_cell_at(s.current.field.ball_x,120);
  s.area_defender_cursor=static_cast<std::uint8_t>(incoming);s.control->last_carrier_cell=empty?128:129;
  s.saved_ball_flight_flag=1;
  if(empty){s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);s.area_sequence_result=3;}
  else {s.human_defense_choices->actions[0]=6;s.human_defense_choices->actions[1]=6;s.area_sequence_result=3;}
  for(auto& player:s.current.field.motion)player.status=8;
  if(loose)for(const auto id:{1u,12u}) {
   auto& m=s.current.field.motion[field_motion_index(static_cast<std::uint8_t>(id))];m.status=0;m.x=52u<<8;m.y=84u<<8;
  }
  roundtrip(s);s.phase=FieldSessionPhase::shot_approach_ready;roundtrip(s);
  const auto clock=s.current.clock.remaining,power=s.action->power,energy=s.current.field.roster[s.current.field.ball_owner].stamina;
  auto next=prepare_session_shot_approach(s,approach).state;roundtrip(next);
  require(next.shot_flight->loose_ball==loose,"Field shot approach changed original ground-shot routing");
  next.saved_ball_flight_flag=0; // Actual DD0B, immediately before E73E.
  next=begin_prepared_session_ball_flight(next,17,211,geometry,velocity);roundtrip(next);
  unsigned callbacks=0;
  for(unsigned guard=0;next.phase==FieldSessionPhase::ball_advance_ready && guard<128;++guard) {
   next=advance_prepared_session_ball_cell(next).state;roundtrip(next);
   if(next.phase==FieldSessionPhase::ball_cell_callback){next=resolve_session_ball_cell(next);++callbacks;roundtrip(next);}
  }
  require(callbacks && next.phase==FieldSessionPhase::ball_arrival_callback,"Field shot numeric flight did not reach its original destination");
  require(next.area_defender_cursor==incoming && next.control->last_carrier_cell==s.control->last_carrier_cell &&
          !next.saved_ball_flight_flag && next.current.clock.remaining==clock && next.action->power==power &&
          next.current.field.roster[s.current.field.ball_owner].stamina==energy,
          "Field shot handoff repeated clock/energy or reset original encounter residue");
  next=continue_session_unopposed_arrival(next);roundtrip(next);
  if(loose) {
   require(next.phase==FieldSessionPhase::shot_loose_recovery,"Loose field shot lost its recovery handoff");
   const auto recovered=advance_session_shot_loose_recovery(next,content.field_players,*content.movement).state;
   require(!recovered.human_defense_choices && !recovered.shot_flight && !recovered.ball_trajectory,
           "Loose shot recovery retained consumed field attack contexts");roundtrip(recovered);continue;
  }
  next=prepare_session_keeper_entry(next);roundtrip(next);
  require(next.area_defender_cursor==incoming,"Field shot keeper entry reset the cursor early");
  if(side){next.action->menu_route=4;next.action->cursor=128;roundtrip(next);}
  const auto decided=resolve_prepared_session_keeper(next,0,0,4,content);roundtrip(decided);
  require(!decided.area_defender_cursor,"Field shot keeper comparison did not reset the cursor");
  auto bad=decided;bad.area_defender_cursor=1;rejects([&]{validate_phase_session(bad);});
 }
}
}
int main() {try{home_field_menu_retains_prior_action_across_actual_inputs_and_reload();full_field_prefix_keeps_unused_choice_write();general_field_boundaries_roundtrip();malformed_field_contexts_reject_before_output();canonical_field_menu_snapshot_and_external_projection();shared_field_entry_preserves_inactive_cursor_before805F();field_shot_handoff_does_not_repeat_attack_or_reset_cursor();home_one_two_partner_picker_roundtrips_global_cursor();canonical_one_two_runner_metadata_roundtrips_without_duplicate_flight();field_shot_keeper_outcome_consumes_only_finished_contexts();empty_one_two_partner_dialog_keeps_absent_target();all_skipped_prefix_keeps_inactive_result();std::cout<<"PASS field_encounter_phase_tests\n";}
 catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
