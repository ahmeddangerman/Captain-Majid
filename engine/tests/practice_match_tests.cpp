// Keep the match assertions active in release builds.
#undef NDEBUG

#include "captain/practice_match.hpp"
#include "captain/practice_capture.hpp"
#include "captain/practice_catalog.hpp"
#include "captain/practice_playback.hpp"
#include "captain/practice_run.hpp"
#include "captain/practice_timing.hpp"
#include "captain/practice_view.hpp"
#include "captain/rebirth_scenario.hpp"
#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

using namespace captain;

namespace {
constexpr std::uint8_t right=1,left=2,down=4,up=8,menu=64,confirm=128;

auto press(PracticeMatch& match,std::uint8_t button) {
 ClientButtons keys;
 keys.press(button);
 keys.release(button);
 return match.tick(keys.take());
}

auto finish_flight(PracticeMatch& match) {
 PracticeTickEvents events;
 for(unsigned i=0;i<30 && match.phase()==PracticePhase::flight;++i) {
  events=match.tick({});
  if(match.phase()==PracticePhase::flight)assert(!events.play && !events.boundary);
 }
 assert(match.phase()!=PracticePhase::flight);
 return events;
}

void pass_from_kickoff(PracticeMatch& match,bool change_target) {
 press(match,confirm);
 press(match,menu);
 assert(match.phase()==PracticePhase::action_menu);
 press(match,confirm);
 assert(match.phase()==PracticePhase::pass_target);
 if(change_target)press(match,right);
 assert(!press(match,confirm).play);
 assert(match.phase()==PracticePhase::flight);
 const auto received=finish_flight(match);
 assert(received.play && received.play->kind==PracticePlayEventKind::pass_completed);
 assert(received.play->player==0 && received.play->target==(change_target ? 2u : 1u));
 auto waiting=match;
 assert(!received.boundary && !waiting.tick({}).play);
}

auto shoot(PracticeMatch& match) {
 press(match,menu);
 press(match,right);
 press(match,confirm);
 assert(match.phase()==PracticePhase::flight);
 return finish_flight(match);
}

template<class Tick>
void play_through_half(const PracticeMatch& match,bool defend,Tick tick) {
 for(unsigned i=0;i<300;++i) {
  switch(match.phase()) {
  case PracticePhase::kickoff:
  case PracticePhase::goal_kick:
  case PracticePhase::throw_in:
  case PracticePhase::corner_kick:
  case PracticePhase::free_kick:
  case PracticePhase::penalty_kick: tick({confirm,confirm});break;
  case PracticePhase::halftime:
  case PracticePhase::full_time: return;
  case PracticePhase::open_play: {
   if(match.is_home_player(match.owner())) {
    // Retain the ball by moving away from the pressing defender.
    tick({left,0});
   } else if(defend) {
    const auto player=match.players()[match.controlled_player()];
    const auto opponent=match.players()[match.owner()];
    const auto dx=opponent.x-player.x,dy=opponent.y-player.y;
    if(dx*dx+dy*dy<=100)tick({menu,menu});
    else {
     const auto horizontal=dx>0 ? right : dx<0 ? left : 0;
     const auto vertical=dy>0 ? down : dy<0 ? up : 0;
     tick({static_cast<std::uint8_t>(horizontal|vertical),0});
    }
   } else tick({up,0});
   break;
  }
  default: tick({});break;
  }
 }
 throw std::runtime_error("Practice match did not finish its half");
}

void play_through_half(PracticeMatch& match,bool defend) {
 play_through_half(match,defend,[&](ClientButtonSample buttons){match.tick(buttons);});
}

void kickoff_second_half(PracticeMatch& match) {
 assert(match.phase()==PracticePhase::halftime);
 assert(!match.ticks_left() && match.half()==1 && !match.result());
 const auto score=match.score();
 match.tick({right,0});
 assert(match.phase()==PracticePhase::halftime && match.score()==score);
 assert(press(match,confirm).boundary==PracticeBoundaryEvent::second_half_ready);
 assert(match.phase()==PracticePhase::kickoff && !match.home_kickoff());
 assert(match.half()==2 && match.score()==score && match.ticks_left()==100);
}

void check_series() {
 auto run=PracticeRun::start_series(5,PracticePassChallenge{1});
 assert(run.series && run.series->played()==0 && run.match.lineup()==1);
 std::ostringstream series_log;
 write_practice_replay_header(series_log,run);
 assert(series_log.str()=="CMJPRACTICE12 5 1 1 3 0 0 0\n");
 const auto tick=[&](ClientButtonSample buttons) {
  const auto events=run.tick(buttons);
  write_practice_replay_tick(series_log,buttons,run);
  return events;
 };
 const auto tap=[&](std::uint8_t key){return tick({key,key});};
 const auto verify_continuation=[&] {
  const auto bytes=series_log.str();
  std::istringstream input(bytes);
  const auto loaded=load_practice_continuation(input,std::nullopt);
  assert(loaded.prefix==bytes && loaded.run.checkpoint()==run.checkpoint());
  assert(loaded.run.match.lineup()==run.match.lineup());
  assert(loaded.run.series && loaded.run.series->played()==run.series->played());
  assert(loaded.run.statistics[0].passes==run.statistics[0].passes);
 };
 const std::array results{PracticeResult::draw,PracticeResult::away_win,PracticeResult::home_win};
 static_assert(PracticeSeries::fixture_count==results.size());
 PracticeSeries expected;
 for(unsigned fixture=1;fixture<=PracticeSeries::fixture_count;++fixture) {
  assert(run.match.lineup()==fixture && run.match.half_seconds()==5);
  assert(run.match.phase()==PracticePhase::kickoff && run.match.score()==(std::array<unsigned,2>{0,0}));
  assert(run.challenge->completed()==0 && run.challenge->status()==PracticeChallengeStatus::active);
  verify_continuation();
  assert(run.statistics[0].passes==0 && run.statistics[1].shots==0);
  const auto intro=practice_view_text(run,PracticeLanguage::english);
  assert(intro.title==L"Practice Series");
  assert(intro.series_fixture.find(std::to_wstring(fixture))!=std::wstring::npos);
  const auto arabic=practice_view_text(run,PracticeLanguage::arabic);
  assert(arabic.series_fixture.find(L"\u200e"+std::to_wstring(fixture)+L" / "+std::to_wstring(PracticeSeries::fixture_count)+L"\u200e")!=std::wstring::npos);
  if(fixture==3) {
   for(const auto key:{confirm,menu,confirm,right,confirm})tap(key);
   while(run.match.phase()==PracticePhase::flight)tick({});
   assert(run.match.owner()==2 && run.challenge->status()==PracticeChallengeStatus::completed);
   for(const auto key:{menu,right,confirm})tap(key);
   while(run.match.phase()==PracticePhase::flight)tick({});
   assert(run.match.score()[0]==1);
  }
  play_through_half(run.match,fixture!=2,tick);
  assert(run.match.phase()==PracticePhase::halftime && run.series->played()==fixture-1);
  verify_continuation();
  tap(confirm);
  play_through_half(run.match,fixture!=2,tick);
  assert(run.match.result()==results[fixture-1]);
  switch(*run.match.result()) {
  case PracticeResult::home_win:++expected.wins;break;
  case PracticeResult::draw:++expected.draws;break;
  case PracticeResult::away_win:++expected.losses;break;
  }
  const auto before=run.match.checkpoint();
  tick({});
  tap(menu);
  assert(run.match.checkpoint()==before && run.series->played()==fixture);
  assert(run.series->wins==expected.wins && run.series->draws==expected.draws && run.series->losses==expected.losses);
  const auto result=practice_view_text(run,PracticeLanguage::english);
  assert(result.series_record.find(L"Wins")!=std::wstring::npos);
  assert((result.heading==L"Series complete")== (fixture==PracticeSeries::fixture_count));
  verify_continuation();
  tap(confirm);
 }
 assert(run.series->played()==0 && run.match.lineup()==1 && run.match.phase()==PracticePhase::kickoff);
 verify_continuation();
 auto tampered=series_log.str();
 assert(tampered.size()>2);
 tampered[tampered.size()-2]='9';
 std::istringstream invalid(tampered);
 bool rejected=false;
 try {replay_practice(invalid);}
 catch(const std::runtime_error& error) {rejected=std::string_view(error.what()).find("diverged")!=std::string_view::npos;}
 assert(rejected);
}

void check_goalkeeping_rules() {
 const PracticeLineup lineup{"Granite","Cedar",{{68,48},{120,48},{12,21},{134,9},{140,85},{149,90}}};
 const auto start=[&]{return PracticeMatch(5,lineup,PracticeRules::goalkeeping);};
 auto saved=start();
 pass_from_kickoff(saved,false);
 assert(saved.owner()==1 && saved.is_keeper(2) && saved.is_keeper(5));
 const auto aim=[&](PracticeMatch& match) {
  press(match,menu);
  press(match,right);
  press(match,confirm);
  assert(match.phase()==PracticePhase::shot_target);
 };
 aim(saved);
 auto corner=saved;
 const auto attempted=press(saved,confirm);
 assert(attempted.play && attempted.play->kind==PracticePlayEventKind::shot_attempted);
 const auto stopped=finish_flight(saved);
 assert(stopped.play && stopped.play->kind==PracticePlayEventKind::keeper_save && !stopped.play->home_team);
 assert(saved.owner()==5 && saved.phase()==PracticePhase::open_play && saved.score()[0]==0);
 assert(saved.notice()==PracticeNotice::save);
 press(corner,up);
 assert(corner.shot_target().y<PracticeMatch::pitch_height/2);
 press(corner,confirm);
 const auto goal=finish_flight(corner);
 assert(goal.play && goal.play->kind==PracticePlayEventKind::goal && corner.score()[0]==1);

 auto miss=start();
 press(miss,confirm);
 aim(miss);
 assert(miss.shot_target().y>PracticeMatch::pitch_height/2+12);
 press(miss,confirm);
 const auto wide=finish_flight(miss);
 assert(wide.play && wide.play->kind==PracticePlayEventKind::shot_missed);
 assert(miss.phase()==PracticePhase::goal_kick && miss.is_keeper(miss.owner()) && miss.score()[0]==0);
 const auto clock=miss.ticks_left();
 miss.tick({});
 assert(miss.ticks_left()==clock);
 press(miss,confirm);
 assert(miss.phase()==PracticePhase::flight);
 const auto restarted=finish_flight(miss);
 assert(restarted.play && restarted.play->kind==PracticePlayEventKind::pass_completed &&
        !restarted.play->home_team && miss.owner()!=5);

 auto defend=start();
 play_through_half(defend,false);
 press(defend,confirm);
 press(defend,confirm);
 for(unsigned tick=0;tick<75 && !defend.defending_shot();++tick)defend.tick({});
 assert(defend.defending_shot() && defend.controlled_player()==2);
 auto unmoved=defend;
 assert(finish_flight(unmoved).play->kind==PracticePlayEventKind::goal);
 PracticeTickEvents save;
 for(unsigned tick=0;tick<30 && defend.defending_shot();++tick)save=defend.tick({down,0});
 assert(save.play && save.play->kind==PracticePlayEventKind::keeper_save && save.play->home_team);
 assert(defend.owner()==2 && defend.score()[1]==0);

 const std::array modes{
  PracticeRun{PracticeMatch(5,3,PracticeRules::goalkeeping)},
  PracticeRun{start(),PracticePassChallenge{2}},
  PracticeRun::start_series(5,std::nullopt,{},PracticeRules::goalkeeping),
  PracticeRun::start_series(5,PracticePassChallenge{1},{lineup,lineup},PracticeRules::goalkeeping)
 };
 for(auto run:modes) {
  std::ostringstream recorded;
  write_practice_replay_header(recorded,run);
  assert(recorded.str().find("CMJPRACTICE12 ")==0);
  const auto tick=[&](ClientButtonSample keys) {
   run.tick(keys);
   write_practice_replay_tick(recorded,keys,run);
  };
  play_through_half(run.match,false,tick);
  tick({confirm,confirm});
  play_through_half(run.match,false,tick);
  assert(run.match.result());
  tick({confirm,confirm});
  assert(run.match.rules()==PracticeRules::goalkeeping);
  std::istringstream input(recorded.str());
  const auto replay=replay_practice(input);
  assert(replay.run.checkpoint()==run.checkpoint() && replay.run.match.rules()==PracticeRules::goalkeeping);
 }
}

void check_out_of_play_restarts() {
 const PracticeLineup lineup{"Granite","Cedar",{{68,48},{120,60},{12,21},{134,9},{100,4},{149,90}}};
 const auto start=[&] {return PracticeMatch(5,lineup,PracticeRules::restarts);};
 auto thrown=start();
 press(thrown,confirm);
 PracticeTickEvents exit;
 for(unsigned tick=0;tick<30 && thrown.phase()==PracticePhase::open_play;++tick)exit=thrown.tick({up,0});
 assert(exit.play && exit.play->kind==PracticePlayEventKind::ball_out);
 assert(thrown.phase()==PracticePhase::throw_in && !thrown.is_home_player(thrown.owner()));
 assert(thrown.ball().y==2 && !thrown.is_keeper(thrown.owner()));
 const auto clock=thrown.ticks_left();
 thrown.tick({});
 assert(thrown.ticks_left()==clock);
 press(thrown,confirm);
 assert(thrown.phase()==PracticePhase::flight && finish_flight(thrown).play);

 auto corner=start();
 pass_from_kickoff(corner,false);
 press(corner,menu);
 press(corner,right);
 press(corner,confirm);
 press(corner,down);
 press(corner,confirm);
 const auto parry=finish_flight(corner);
 assert(parry.play && parry.play->kind==PracticePlayEventKind::keeper_parry);
 assert(corner.phase()==PracticePhase::corner_kick && corner.is_home_player(corner.owner()));
 assert(corner.ball().x==158 && corner.ball().y==94 && corner.score()[0]==0);
 const auto default_target=corner.pass_recipient();
 press(corner,right);
 assert(corner.pass_recipient()!=default_target && corner.pass_recipient()!=corner.owner());
 press(corner,left);
 assert(corner.pass_recipient()==default_target);
 press(corner,confirm);
 assert(finish_flight(corner).play->kind==PracticePlayEventKind::pass_completed);

 auto own_end=start();
 press(own_end,confirm);
 for(unsigned tick=0;tick<10;++tick)own_end.tick({up,0});
 for(unsigned tick=0;tick<42 && own_end.phase()==PracticePhase::open_play;++tick)own_end.tick({left,0});
 assert(own_end.phase()==PracticePhase::corner_kick && !own_end.is_home_player(own_end.owner()));
 assert(own_end.ball().x==2 && own_end.ball().y==2);
}

void check_off_ball_team_play() {
 const PracticeLineup lineup{"Dune","Willow",{{68,48},{104,33},{12,48},{110,48},{144,72},{151,61}}};
 PracticeRun run{PracticeMatch(5,lineup,PracticeRules::team_play)};
 auto previous=PracticeMatch(5,lineup,PracticeRules::restarts);
 std::ostringstream recorded;
 write_practice_replay_header(recorded,run);
 assert(recorded.str().find("CMJPRACTICE12 5 0 0 0 3 0 0\n")==0);
 const auto tick=[&](ClientButtonSample buttons) {
  run.tick(buttons);
  write_practice_replay_tick(recorded,buttons,run);
 };
 tick({confirm,confirm});
 press(previous,confirm);
 for(unsigned step=0;step<4;++step) {
  tick({right,0});
  previous.tick({right,0});
 }
 const auto& match=run.match;
 assert(match.players()[0].x==88 && match.players()[0].y==48);
 assert(match.players()[1].x==105 && match.players()[4].x==145);
 assert(previous.players()[1].x==104 && previous.players()[4].x==144);
 assert(match.players()[2].x==4 && match.players()[5].x==156);
 assert(match.players()[3].x==109);

 tick({menu,menu});
 assert(match.phase()==PracticePhase::action_menu);
 const auto paused=match.checkpoint();
 for(unsigned step=0;step<4;++step)tick({});
 assert(match.checkpoint()==paused);
 tick({menu,menu});
 play_through_half(match,false,tick);
 assert(match.phase()==PracticePhase::halftime);
 tick({confirm,confirm});
 play_through_half(match,false,tick);
 assert(match.phase()==PracticePhase::full_time);
 std::istringstream input(recorded.str());
 const auto replay=replay_practice(input);
 assert(replay.run.match.rules()==PracticeRules::team_play && replay.run.checkpoint()==run.checkpoint());
}

void check_tackle_deflection_at_touchline() {
 const PracticeLineup lineup{"Dune","Willow",{{68,48},{110,45},{12,48},{90,3},{145,73},{151,61}}};
 PracticeMatch match(5,lineup,PracticeRules::team_play);
 press(match,confirm);
 PracticeTickEvents deflection;
 for(unsigned step=0;step<22 && match.phase()==PracticePhase::open_play;++step)
  deflection=match.tick({up,0});
 assert(deflection.play && deflection.play->kind==PracticePlayEventKind::ball_out);
 assert(deflection.play->player==3 && !deflection.play->home_team);
 assert(match.phase()==PracticePhase::throw_in && match.is_home_player(match.owner()) && match.ball().y==2);
 assert(match.pass_recipient()!=match.owner());
 press(match,confirm);
 assert(match.phase()==PracticePhase::flight);
 assert(finish_flight(match).play && match.phase()==PracticePhase::open_play);
}

void check_opponent_looks_for_a_safe_pass() {
 PracticeLineup lineup{"Bluff","Spruce",{{66,50},{114,78},{125,19},{4,48},{93,55},{50,48},{56,15},{156,48}}};
 const auto start_away_press=[&] {
  PracticeMatch match(5,lineup,PracticeRules::team_tactics);
  play_through_half(match,false);
  kickoff_second_half(match);
  press(match,confirm);
  assert(match.phase()==PracticePhase::open_play && !match.is_home_player(match.owner()));
  for(unsigned tick=0;tick<7;++tick)match.tick({});
  assert(match.phase()==PracticePhase::open_play && match.owner()==4);
  match.tick({});
  return match;
 };
 auto open=start_away_press();
 assert(open.phase()==PracticePhase::flight);
 const auto passed=finish_flight(open);
 assert(passed.play && passed.play->kind==PracticePlayEventKind::pass_completed && !passed.play->home_team);
 assert(passed.play->player==4 && passed.play->target==6 && open.owner()==6);
 lineup.formation[6].y=49;
 const auto blocked=start_away_press();
 assert(blocked.phase()==PracticePhase::open_play && blocked.owner()==4);
}

void check_rebirth_scenario() {
 const std::string scenario=u8"rebirth 1\ntext_ar=أكمل التحدي\ntext_ja=パスを決めよう\n"
   "trigger=passes\nhalf_seconds=23\nreward=125\ntarget=1\ntext_en=Make a pass";
 std::istringstream source(scenario);
 auto run=start_rebirth(source);
 assert(run.match.half_seconds()==23 && run.challenge->target()==1 && run.rebirth_points()==0);
 assert(practice_view_text(run,PracticeLanguage::arabic).objective==L"أكمل التحدي");
 assert(practice_view_text(run,PracticeLanguage::japanese).objective==L"パスを決めよう");
 std::ostringstream recording;
 write_practice_replay_header(recording,run);
 const auto play=[&](ClientButtonSample sample) {
  run.tick(sample);
  write_practice_replay_tick(recording,sample,run);
 };
 for(const auto key:{confirm,menu,confirm,confirm})play({key,key});
 for(unsigned tick=0;tick<30 && run.match.phase()==PracticePhase::flight;++tick)play({});
 assert(run.challenge->status()==PracticeChallengeStatus::completed && run.rebirth_points()==125);
 assert(practice_view_text(run,PracticeLanguage::english).reward.find(L"125")!=std::wstring::npos);
 play({});
 std::istringstream saved(recording.str());
 auto restored=load_practice_continuation(saved,std::nullopt);
 assert(restored.prefix==recording.str() && restored.run.checkpoint()==run.checkpoint());
 assert(restored.run.rebirth_points()==125 && practice_view_text(restored.run,PracticeLanguage::english).objective==L"Make a pass");
 const auto home_pass=PracticeTickEvents{PracticePlayEvent{PracticePlayEventKind::pass_completed,0,1},{}};
 restored.run.challenge->apply(home_pass);
 assert(restored.run.rebirth_points()==125);
 restored.run.challenge->apply({{},PracticeBoundaryEvent::rematch});
 assert(restored.run.rebirth_points()==0);
 restored.run.challenge->apply({{},PracticeBoundaryEvent::halftime});
 restored.run.challenge->apply(home_pass);
 assert(restored.run.rebirth_points()==0);
 for(const auto& invalid:{scenario+"\nreward=4",scenario+"\nextra=1",std::string("rebirth 2\n"),scenario+"\n\n",
                          std::string("rebirth 1\ntext_en=")+std::string(4000,'a')}) {
  std::istringstream input(invalid);
  try {(void)start_rebirth(input);assert(false);} catch(const std::invalid_argument&) {}
 }
 auto changed=scenario;
 changed.replace(changed.find("passes"),6,"recoveries");
 changed.replace(changed.find("target=1"),8,"target=5");
 std::istringstream updated(changed);
 auto recovery=start_rebirth(updated);
 assert(recovery.challenge->type()==PracticeChallengeType::recoveries && recovery.challenge->target()==5);
 recovery.challenge->apply(home_pass);
 for(unsigned i=0;i<4;++i)recovery.challenge->apply({PracticePlayEvent{PracticePlayEventKind::interception,1,3},{}});
 assert(recovery.challenge->completed()==4 && recovery.rebirth_points()==0);
 recovery.challenge->apply({PracticePlayEvent{PracticePlayEventKind::tackle,2,3},{}});
 assert(recovery.rebirth_points()==125);
}

void check_rebirth_objective_replay_stop() {
 for(const auto reward:{0,250}) {
  std::istringstream scenario("rebirth 1\nhalf_seconds=5\ntrigger=passes\ntarget=1\ntext_en=Pass\n"
                              u8"text_ar=مرّر\ntext_ja=パス\nreward="+std::to_string(reward));
  auto run=start_rebirth(scenario);
  std::ostringstream recording;
  write_practice_replay_header(recording,run);
  unsigned ticks=0;
  const auto record=[&](ClientButtonSample keys) {
   run.tick(keys);
   write_practice_replay_tick(recording,keys,run);
   ++ticks;
  };
  for(const auto key:{confirm,menu,confirm,confirm})record({key,key});
  while(run.match.phase()==PracticePhase::flight)record({});
  assert(run.challenge->status()==PracticeChallengeStatus::completed);
  const auto completed_at=ticks;
  const auto notice_ticks=2*PracticeMatch::ticks_per_second;
  for(unsigned elapsed=0;elapsed<notice_ticks;++elapsed)record({});
  std::istringstream saved(recording.str());
  PracticePlayback playback(saved);
  playback.control(PlaybackControl::next_match_event);
  assert(playback.tick()==completed_at);
  assert(playback.run().rebirth_points()==static_cast<unsigned>(reward));
  assert(playback.pass_outcome() && playback.pass_outcome()->kind==PassOutcomeKind::received);
  playback.control(PlaybackControl::next_match_event);
  assert(playback.tick()==completed_at);
  playback.control(PlaybackControl::backward_tick);
  assert(!playback.pass_outcome());
  playback.control(PlaybackControl::forward_tick);
  assert(playback.pass_outcome() && playback.pass_outcome()->player_number==2);
  playback.seek(completed_at+notice_ticks-1);
  assert(playback.pass_outcome());
  playback.control(PlaybackControl::last);
  assert(!playback.pass_outcome());
  playback.control(PlaybackControl::previous_match_event);
  assert(playback.tick()==completed_at);
 }
}

void check_interception_replay() {
 using namespace captain;
 PracticeRun run{PracticeMatch(5,PracticeLineup{"Cedar","Flint",
                   {{64,48},{44,24},{53,74},{72,43},{123,75},{113,25}}})};
 std::ostringstream log;
 write_practice_replay_header(log,run);
 const auto record=[&](ClientButtonSample keys) {
  const auto events=run.tick(keys);
  write_practice_replay_tick(log,keys,run);
  return events;
 };
 for(const auto key:{confirm,menu,confirm,confirm})record({key,key});
 PracticeTickEvents events;
 while(run.match.phase()==PracticePhase::flight)events=record({});
 assert(events.pass_outcome && events.pass_outcome->kind==PassOutcomeKind::intercepted);
 std::istringstream recording(log.str());
 PracticePlayback playback(recording);
 assert(!playback.pass_outcome());
 playback.control(PlaybackControl::last);
 const auto outcome=playback.pass_outcome();
 assert(outcome && outcome->kind==PassOutcomeKind::intercepted &&
        outcome->player_number==1 && !outcome->home_team);
 playback.control(PlaybackControl::backward_tick);
 assert(!playback.pass_outcome());
 playback.control(PlaybackControl::toggle);
 playback.advance(1);
 assert(playback.pass_outcome() && playback.pass_outcome()->kind==PassOutcomeKind::intercepted);
}

void check_rebirth_deadline() {
 const std::string base=u8"rebirth 1\nhalf_seconds=5\ntrigger=goals\ntarget=1\nreward=27\n"
                        u8"text_en=Score once.\ntext_ar=سجّل هدفًا.\ntext_ja=ゴールを決めよう。\n";
 std::string default_header,default_match;
 for(const std::string field:{"","deadline=half-time\n","deadline=full-time\n"}) {
  const bool full=field=="deadline=full-time\n";
  std::istringstream source(base+field);
  auto run=start_rebirth(source);
  assert((practice_view_text(run,PracticeLanguage::english).match_rules.find(L"Full time")!=std::wstring::npos)==full);
  assert((practice_view_text(run,PracticeLanguage::arabic).match_rules.find(L"نهاية المباراة")!=std::wstring::npos)==full);
  assert((practice_view_text(run,PracticeLanguage::japanese).match_rules.find(L"試合終了")!=std::wstring::npos)==full);
  std::ostringstream record;
  write_practice_replay_header(record,run);
  if(field.empty())default_header=record.str();
  else if(!full)assert(record.str()==default_header);
  else assert(record.str().find("CMJPRACTICE14 9\n")==0 && record.str().find(field)!=std::string::npos);
  const auto tick=[&](ClientButtonSample keys) {
   const auto event=run.tick(keys);
   write_practice_replay_tick(record,keys,run);
   return event;
  };
  play_through_half(run.match,true,tick);
  assert(run.match.phase()==PracticePhase::halftime && run.match.score()[0]==0 && !run.rebirth_points());
  assert(run.challenge->status()==(full ? PracticeChallengeStatus::active : PracticeChallengeStatus::missed));
  std::istringstream saved_half(record.str());
  run=load_practice_continuation(saved_half,std::nullopt).run;
  tick({confirm,confirm}); // Dismiss halftime, then take the second-half kickoff.
  tick({confirm,confirm});
  for(unsigned step=0;step<95 && !run.match.score()[0];++step) {
   const auto& m=run.match;
   const auto ball=m.ball(),defender=m.players()[m.defender()];
   std::uint8_t key=0;
   if(m.phase()==PracticePhase::open_play && m.is_home_player(m.owner()))
    key=ball.y<61 ? down : ball.y>67 ? up : ball.x<132 ? right : menu;
   else if(m.phase()==PracticePhase::open_play) {
    const auto dx=ball.x-defender.x,dy=ball.y-defender.y;
    key=m.can_tackle() ? menu : static_cast<std::uint8_t>((dx>0 ? right : dx<0 ? left : 0)|(dy>0 ? down : dy<0 ? up : 0));
   } else if(m.phase()==PracticePhase::action_menu)key=m.shoot_selected() ? confirm : right;
   else if(m.phase()!=PracticePhase::flight)key=confirm;
   tick({key,key});
  }
  assert(run.match.half()==2 && run.match.score()[0]==1);
  assert(run.challenge->completed()==(full ? 1u : 0u) && run.rebirth_points()==(full ? 27u : 0u));
  if(field.empty())default_match=run.match.checkpoint();
  else assert(run.match.checkpoint()==default_match);
  play_through_half(run.match,true,tick);
  assert(run.match.phase()==PracticePhase::full_time && run.rebirth_points()==(full ? 27u : 0u));
  std::istringstream result(record.str());
  assert(replay_practice(result).run.checkpoint()==run.checkpoint());
  tick({confirm,confirm});
  assert(run.challenge->status()==PracticeChallengeStatus::active && !run.rebirth_points());
 }
 for(const auto invalid:{"deadline=halftime","deadline=", "deadline=half-time\ndeadline=full-time"}) {
  std::istringstream source(base+invalid);
  try {(void)start_rebirth(source);assert(false);} catch(const std::invalid_argument&) {}
 }
 const std::array types{PracticeChallengeType::passes,PracticeChallengeType::recoveries,PracticeChallengeType::goals};
 const std::array actions{PracticePlayEventKind::pass_completed,PracticePlayEventKind::tackle,PracticePlayEventKind::goal};
 const auto deadline=PracticeChallengeDeadline::full_time;
 for(unsigned i=0;i<types.size();++i) {
  PracticeChallenge challenge(2,types[i]);
  const PracticePlayEvent event{actions[i],0,{},true};
  challenge.apply({event,PracticeBoundaryEvent::halftime},deadline);
  assert(challenge.completed()==1 && challenge.status()==PracticeChallengeStatus::active);
  auto missed=challenge;
  missed.apply({{},PracticeBoundaryEvent::full_time},deadline);
  missed.apply({event,{}},deadline);
  assert(missed.completed()==1 && missed.status()==PracticeChallengeStatus::missed);
  challenge.apply({event,PracticeBoundaryEvent::full_time},deadline);
  challenge.apply({event,{}},deadline);
  assert(challenge.completed()==2 && challenge.status()==PracticeChallengeStatus::completed);
  challenge.apply({{},PracticeBoundaryEvent::rematch},deadline);
  assert(!challenge.completed() && challenge.status()==PracticeChallengeStatus::active);
 }
}

void check_rebirth_goal_objective() {
 const std::string scenario=u8"rebirth 1\nhalf_seconds=15\nfixture=quarry-vale\ntrigger=goals\n"
                            u8"target=1\nreward=80\ntext_en=Score before halftime.\n"
                            u8"text_ar=سجّل قبل نهاية الشوط الأول.\ntext_ja=前半終了までにゴールを決めよう。";
 std::istringstream input(scenario);
 auto run=start_rebirth(input);
 assert(practice_view_text(run,PracticeLanguage::english).challenge_title==L"Goal challenge");
 assert(practice_view_text(run,PracticeLanguage::arabic).challenge_title==L"تحدي تسجيل الأهداف");
 assert(practice_view_text(run,PracticeLanguage::japanese).challenge_title==L"ゴールチャレンジ");
 std::ostringstream recording;
 write_practice_replay_header(recording,run);
 assert(recording.str().find("\ntrigger=goals\n")!=std::string::npos);
 const auto tick=[&](ClientButtonSample keys) {
  const auto events=run.tick(keys);
  write_practice_replay_tick(recording,keys,run);
  return events;
 };
 for(const auto key:{confirm,menu,confirm,right,confirm})tick({key,key});
 for(unsigned step=0;step<30 && run.match.phase()==PracticePhase::flight;++step)tick({});
 assert(run.match.owner()==2 && run.match.in_shot_range() && run.rebirth_points()==0);
 for(const auto key:{menu,right,confirm})tick({key,key});
 assert(run.match.phase()==PracticePhase::flight && run.challenge->completed()==0);
 std::istringstream shot_in_flight(recording.str());
 run=load_practice_continuation(shot_in_flight,std::nullopt).run;
 for(unsigned step=0;step<30 && run.match.phase()==PracticePhase::flight;++step) {
  const auto events=tick({});
  if(events.play)assert(events.play->kind==PracticePlayEventKind::goal && events.play->home_team);
 }
 assert(run.match.score()[0]==1 && run.challenge->completed()==1 && run.rebirth_points()==80);
 std::istringstream full_shot(recording.str());
 const auto replay=replay_practice(full_shot);
 assert(replay.run.checkpoint()==run.checkpoint() && replay.run.rebirth_points()==80);

 PracticeChallenge boundary(2,run.challenge->type());
 const PracticePlayEvent home_goal{PracticePlayEventKind::goal,2,{},true};
 for(const auto kind:{PracticePlayEventKind::shot_attempted,PracticePlayEventKind::shot_missed,
                      PracticePlayEventKind::keeper_save,PracticePlayEventKind::pass_completed,
                      PracticePlayEventKind::tackle,PracticePlayEventKind::interception})
  boundary.apply({PracticePlayEvent{kind,0,{},true},{}});
 boundary.apply({PracticePlayEvent{PracticePlayEventKind::goal,4,{},false},{}});
 assert(boundary.completed()==0);
 boundary.apply({home_goal,{}});
 assert(boundary.completed()==1 && boundary.status()==PracticeChallengeStatus::active);
 auto missed=boundary;
 missed.apply({{},PracticeBoundaryEvent::halftime});
 missed.apply({home_goal,{}});
 assert(missed.completed()==1 && missed.status()==PracticeChallengeStatus::missed);
 boundary.apply({home_goal,PracticeBoundaryEvent::halftime});
 boundary.apply({home_goal,{}});
 assert(boundary.completed()==2 && boundary.status()==PracticeChallengeStatus::completed);
 boundary.apply({{},PracticeBoundaryEvent::rematch});
 assert(boundary.completed()==0 && boundary.status()==PracticeChallengeStatus::active);

 // The public Practice writer and reader must also agree on the shared challenge type.
 PracticeRun shared{PracticeMatch(15,3),boundary};
 std::ostringstream shared_recording;
 write_practice_replay_header(shared_recording,shared);
 std::istringstream shared_input(shared_recording.str());
 const auto shared_replay=replay_practice(shared_input);
 assert(shared_replay.run.challenge->type()==run.challenge->type() && shared_replay.run.challenge->target()==2);
}

void check_rebirth_fixtures() {
 const std::string base=u8"rebirth 1\nhalf_seconds=30\ntrigger=passes\ntarget=5\nreward=250\n"
                          u8"text_en=Complete five passes\ntext_ar=أكمل خمس تمريرات\ntext_ja=パスを5回成功させよう\n";
 std::istringstream default_source(base);
 const auto original=start_rebirth(default_source);
 assert(!original.match.has_goalkeepers());
 std::istringstream with_keepers(base+"goalkeepers=on\n");
 const auto keepers=start_rebirth(with_keepers);
 assert(keepers.match.has_goalkeepers() && keepers.match.rules()==PracticeRules::goalkeeping);
 std::ostringstream keeper_recording;
 write_practice_replay_header(keeper_recording,keepers);
 assert(keeper_recording.str().find("goalkeepers=on\n")!=std::string::npos);
 std::istringstream keeper_replay(keeper_recording.str());
 assert(replay_practice(keeper_replay).run.match.has_goalkeepers());
 const PracticeLineup keeper_lineup{"Granite","Cedar",{{68,48},{120,48},{12,21},{134,9},{140,85},{149,90}}};
 std::istringstream custom_keepers(base+"goalkeepers=on\n");
 auto keeper_run=start_rebirth(custom_keepers,keeper_lineup);
 std::ostringstream keeper_log;
 write_practice_replay_header(keeper_log,keeper_run);
 const auto keeper_tick=[&](std::uint8_t value) {
  const ClientButtonSample input{value,value};
  const auto events=keeper_run.tick(input);
  write_practice_replay_tick(keeper_log,input,keeper_run);
  return events;
 };
 for(const auto value:{confirm,menu,confirm,confirm})keeper_tick(value);
 while(keeper_run.match.phase()==PracticePhase::flight)keeper_tick(0);
 assert(keeper_run.match.owner()==1);
 for(const auto value:{menu,right,confirm,confirm})keeper_tick(value);
 PracticeTickEvents keeper_outcome;
 while(keeper_run.match.phase()==PracticePhase::flight)keeper_outcome=keeper_tick(0);
 assert(keeper_outcome.play && keeper_outcome.play->kind==PracticePlayEventKind::keeper_save);
 assert(keeper_run.statistics[1].saves==1);
 std::istringstream completed_keeper_log(keeper_log.str());
 const auto replayed_keeper=replay_practice(completed_keeper_log);
 assert(replayed_keeper.run.match.has_goalkeepers() && replayed_keeper.run.statistics[1].saves==1);
 std::istringstream invalid_keepers(base+"goalkeepers=maybe\n");
 try {(void)start_rebirth(invalid_keepers);assert(false);} catch(const std::invalid_argument&) {}
 std::istringstream all_keeper_fields(base+"goalkeepers=on\nfixture=quarry-vale\ndribble_speed=4\n"
                                          "difficulty=hard\ndeadline=full-time\n");
 const auto all_keeper_run=start_rebirth(all_keeper_fields);
 std::ostringstream all_keeper_recording;
 write_practice_replay_header(all_keeper_recording,all_keeper_run);
 std::istringstream all_keeper_replay(all_keeper_recording.str());
 assert(replay_practice(all_keeper_replay).run.match.has_goalkeepers());
 std::ostringstream original_header;
 write_practice_replay_header(original_header,original);
 assert(original.match.lineup()==1 && original_header.str().find("CMJPRACTICE13\n")==0);
 struct Fixture {const char* id;const char* home;const char* away;};
 const std::array<Fixture,3> fixtures{{
  {"harbor-summit","Harbor","Summit"},{"slate-river","Slate","River"},{"quarry-vale","Quarry","Vale"}}};
 for(unsigned i=0;i<fixtures.size();++i) {
  const auto& expected=fixtures[i];
  std::istringstream source(base+"fixture="+expected.id+"\n");
  auto run=start_rebirth(source);
  assert(run.match.lineup()==i+1);
  const auto& fixture=PracticeMatch::lineup_data(i+1);
  assert(run.match.lineup_data().home_name==expected.home && run.match.lineup_data().away_name==expected.away);
  assert(run.match.players()[1].x==fixture.formation[1].x && run.match.players()[1].y==fixture.formation[1].y);
  std::ostringstream recorded;
  write_practice_replay_header(recorded,run);
  if(i==0)assert(recorded.str()==original_header.str());
  else assert(recorded.str().find("CMJPRACTICE14 9\n")==0 &&
              recorded.str().find(std::string("fixture=")+expected.id+"\n")!=std::string::npos);
  const auto tick=[&](ClientButtonSample sample) {
   run.tick(sample);
   write_practice_replay_tick(recorded,sample,run);
  };
  tick({confirm,confirm});
  for(unsigned count=1;count<=6;++count) {
   for(const auto key:{menu,confirm,confirm})tick({key,key});
   assert(run.match.phase()==PracticePhase::flight);
   for(unsigned step=0;step<30 && run.match.phase()==PracticePhase::flight;++step)tick({});
   assert(run.match.phase()==PracticePhase::open_play);
   assert(run.challenge->completed()==std::min(count,5u) && run.rebirth_points()==(count>=5 ? 250u : 0u));
  }
  std::istringstream saved(recorded.str());
  const auto continued=load_practice_continuation(saved,std::nullopt);
  assert(continued.prefix==recorded.str() && continued.run.checkpoint()==run.checkpoint());
  assert(continued.run.match.lineup()==i+1 && continued.run.rebirth_points()==250);
 }
 std::istringstream all_fields(base+"fixture=slate-river\ndribble_speed=4\ndifficulty=hard\n");
 const auto configured=start_rebirth(all_fields);
 std::ostringstream extended;
 write_practice_replay_header(extended,configured);
 assert(extended.str().find("CMJPRACTICE14 11\n")==0);
 std::istringstream full_recording(extended.str());
 const auto saved=replay_practice(full_recording);
 assert(saved.run.match.lineup()==2 && saved.run.rebirth->rules.dribble_speed==4 &&
        saved.run.rebirth->rules.difficulty==PracticeDifficulty::hard);
 for(const auto invalid:{"fixture=unknown","fixture=0","fixture=Slate-River","fixture=slate-river\nfixture=quarry-vale"}) {
  std::istringstream source(base+invalid);
  try {(void)start_rebirth(source);assert(false);} catch(const std::invalid_argument&) {}
 }
}

void check_rebirth_dribbling_and_pass_rewards() {
 const auto scenario=[](unsigned target,std::string_view speed) {
  return std::string("rebirth 1\nhalf_seconds=30\ntrigger=passes\nreward=250\ntarget=")+std::to_string(target)+
   u8"\ntext_en=Pass and move\ntext_ja=パスしよう\ntext_ar=أكمل التمريرات"+std::string(speed);
 };
 for(const auto target:{3u,5u}) {
  std::istringstream input(scenario(target,"\ndribble_speed=4"));
  auto run=start_rebirth(input);
  assert(practice_view_text(run,PracticeLanguage::arabic).objective==L"أكمل التمريرات");
  std::ostringstream recording;
  write_practice_replay_header(recording,run);
  const auto tick=[&](ClientButtonSample keys) {
   run.tick(keys);
   write_practice_replay_tick(recording,keys,run);
  };
  tick({confirm,confirm});
  const auto start=run.match.ball();
  tick({right,right});
  assert(run.match.ball().x==start.x+4);
  tick({left,left});
  assert(run.match.ball().x==start.x);
  for(unsigned count=1;count<=target+1;++count) {
   for(const auto key:{menu,confirm,confirm})tick({key,key});
   assert(run.match.phase()==PracticePhase::flight);
   for(unsigned t=0;t<30 && run.match.phase()==PracticePhase::flight;++t)tick({});
   assert(run.match.phase()==PracticePhase::open_play && run.match.is_home_player(run.match.owner()));
   assert(run.challenge->completed()==std::min(count,target));
   assert(run.rebirth_points()==(count>=target ? 250u : 0u));
   if(count+1==target) {
    std::istringstream progress(recording.str());
    auto restored=replay_practice(progress);
    assert(restored.run.checkpoint()==run.checkpoint() && restored.run.rebirth_points()==0);
    run=std::move(restored.run);
   }
  }
  std::istringstream finished(recording.str());
  auto restored=replay_practice(finished);
  assert(restored.run.rebirth_points()==250 && restored.run.match.checkpoint()==run.match.checkpoint());
 }
 for(const auto speed:{"","\ndribble_speed=1","\ndribble_speed=2","\ndribble_speed=3","\ndribble_speed=4"}) {
  std::istringstream input(scenario(5,speed));
  auto run=start_rebirth(input);
  run.tick({confirm,confirm});
  const auto origin=run.match.ball();
  run.tick({down,down});
  const int expected=!*speed ? 2 : std::string_view(speed).back()-'0';
  assert(run.match.ball().y==origin.y+expected);
 }
 for(const auto invalid:{"\ndribble_speed=0","\ndribble_speed=5","\ndribble_speed=-1","\ndribble_speed=2\ndribble_speed=3"}) {
  std::istringstream input(scenario(5,invalid));
  try {(void)start_rebirth(input);assert(false);} catch(const std::invalid_argument&) {}
 }
 const std::array<std::pair<std::string,unsigned>,4> difficulties{{
  {"",3},{"original",3},{"story",6},{"hard",2}}};
 for(const auto& [difficulty,interval]:difficulties) {
  const auto preset=difficulty.empty() ? "" : "\ndifficulty="+difficulty;
  std::istringstream input(scenario(5,"\ndribble_speed=3"+preset));
  auto run=start_rebirth(input);
  const auto kickoff_view=practice_view_text(run,PracticeLanguage::english);
  assert(kickoff_view.match_rules.find(L"Dribbling speed  3")!=std::wstring::npos);
  const auto expected_name=interval==2 ? L"Hard" : interval==6 ? L"Story" : L"Original";
  assert(kickoff_view.match_rules.find(expected_name)!=std::wstring::npos);
  std::ostringstream recording;
  write_practice_replay_header(recording,run);
  const auto tick=[&](ClientButtonSample home) { run.tick(home);write_practice_replay_tick(recording,home,run); };
  tick({confirm,confirm});
  const auto nearest=run.match.players_per_team();
  const auto origin=run.match.players()[nearest];
  for(unsigned step=1;step<=6;++step) {
   tick({});
   const auto defender=run.match.players()[nearest];
   assert(defender.x==origin.x-static_cast<int>(step/interval) && defender.y==origin.y);
   assert(run.match.owner()==0 && run.match.ticks_left()==run.match.half_seconds()*20-step);
  }
  tick({right,right});
  assert(run.match.ball().x==83);
  std::istringstream saved(recording.str());
  auto restored=replay_practice(saved);
  assert(restored.run.checkpoint()==run.checkpoint());
  for(unsigned step=0;step<6;++step) { run.tick({});restored.run.tick({}); }
  assert(restored.run.checkpoint()==run.checkpoint());
 }
 std::istringstream bad_difficulty(scenario(3,"\ndifficulty=custom"));
 try {(void)start_rebirth(bad_difficulty);assert(false);} catch(const std::invalid_argument&) {}
 // The first speed-enabled previews used a fixed nine-line extended header.
 auto speed_only=scenario(3,"\ndribble_speed=4")+"\n";
 std::istringstream early("CMJPRACTICE14\r\n"+speed_only);
 auto from_early=load_practice_continuation(early,0);
 assert(from_early.prefix=="CMJPRACTICE14\r\n"+speed_only);
 from_early.run.tick({confirm,confirm});
 from_early.run.tick({right,right});
 assert(from_early.run.match.ball().x==84);
 for(const auto header:{"CMJPRACTICE14 9x\n","CMJPRACTICE14 33\n","CMJPRACTICE14 8\n",
                        "CMJPRACTICE14 10\n","CMJPRACTICE14 9 extra\n"}) {
  std::istringstream broken(std::string(header)+speed_only);
  bool rejected=false;
  try {(void)replay_practice(broken);} catch(const std::exception&) {rejected=true;}
  assert(rejected);
 }
}

void check_ball_recovery_challenge() {
 PracticeChallenge challenge(2,PracticeChallengeType::recoveries);
 challenge.apply({PracticePlayEvent{PracticePlayEventKind::pass_completed,0,1},{}});
 challenge.apply({PracticePlayEvent{PracticePlayEventKind::tackle,3,0,false},{}});
 assert(challenge.completed()==0);
 challenge.apply({PracticePlayEvent{PracticePlayEventKind::interception,0,3},{}});
 assert(challenge.completed()==1 && challenge.status()==PracticeChallengeStatus::active);
 challenge.apply({PracticePlayEvent{PracticePlayEventKind::tackle,0,3},PracticeBoundaryEvent::halftime});
 assert(challenge.completed()==2 && challenge.status()==PracticeChallengeStatus::completed);

 const PracticeLineup lineup{"Bay","Grove",{{68,48},{110,50},{12,48},{114,52},{145,73},{151,61}}};
 PracticeRun run{PracticeMatch(5,lineup,PracticeRules::team_tactics),
                 PracticeChallenge(1,PracticeChallengeType::recoveries)};
 std::ostringstream recorded;
 write_practice_replay_header(recorded,run);
 assert(recorded.str().find("CMJPRACTICE12 5 0 1 0 4 1 0\n")==0);
 const auto tick=[&](ClientButtonSample buttons) {
  const auto events=run.tick(buttons);
  write_practice_replay_tick(recorded,buttons,run);
  return events;
 };
 for(auto key:{confirm,menu,confirm,confirm})tick({key,key});
 for(unsigned step=0;step<20 && run.match.phase()==PracticePhase::flight;++step)tick({});
 assert(run.match.owner()==3 && run.match.can_tackle() && run.challenge->completed()==0);
 const auto won=tick({menu,menu});
 assert(won.play && won.play->kind==PracticePlayEventKind::tackle && won.play->home_team);
 assert(run.challenge->status()==PracticeChallengeStatus::completed);
 std::istringstream input(recorded.str());
 const auto replay=replay_practice(input);
 assert(replay.run.challenge->type()==PracticeChallengeType::recoveries);
 assert(replay.run.challenge->status()==PracticeChallengeStatus::completed);
 assert(replay.run.checkpoint()==run.checkpoint());
 play_through_half(run.match,false,tick);
 tick({confirm,confirm});
 play_through_half(run.match,false,tick);
 tick({confirm,confirm});
 assert(run.challenge->completed()==0 && run.challenge->status()==PracticeChallengeStatus::active);

 PracticeSetup setup;
 setup.field=PracticeSetupField::challenge;
 for(unsigned step=0;step<6;++step)setup.tick({right,right});
 assert(setup.challenge->type()==PracticeChallengeType::recoveries && setup.challenge->target()==1);
 assert(practice_setup_text(setup).values[3]==L"1 recovery");
 auto series=PracticeRun::start_series(5,setup.challenge,{lineup,lineup});
 std::ostringstream series_recording;
 write_practice_replay_header(series_recording,series);
 std::istringstream series_input(series_recording.str());
 const auto restored=replay_practice(series_input);
 assert(restored.run.series && restored.run.series->count()==2);
 assert(restored.run.challenge->type()==PracticeChallengeType::recoveries);
}

void check_match_and_series_setup() {
 PracticeSetup setup;
 setup.lineup=3;
 assert(!setup.shows(PracticeSetupField::mode));
 setup.mode_selectable=true;
 assert(setup.shows(PracticeSetupField::mode));
 assert(!setup.tick({up,up}) && setup.field==PracticeSetupField::mode);
 assert(!setup.tick({right,right}) && setup.series);
 assert(setup.title()==L"Practice Series" && setup.start().series->count()==3);
 assert(!setup.tick({down,down}) && setup.field==PracticeSetupField::duration);
 assert(!setup.tick({left,left}) && setup.half_seconds==20);
 assert(!setup.tick({up,up}) && setup.field==PracticeSetupField::mode);
 assert(!setup.tick({left,left}) && !setup.series);
 const auto run=setup.start();
 assert(!run.series && run.match.lineup()==3 && run.match.half_seconds()==20);
 assert(!setup.tick({left,left}) && setup.series && setup.controllers==PracticeControllers::versus);
 assert(setup.start().series && setup.start().match.local_versus());
 assert(practice_setup_text(setup).values[5]==L"Local Versus Series");
 assert(!setup.tick({left,left}) && !setup.series && setup.controllers==PracticeControllers::versus);
 assert(!setup.start().series && setup.start().match.local_versus() && setup.start().match.lineup()==3);
 assert(practice_setup_text(setup).values[5]==L"Local Versus Match");
}

void check_localized_fixture_names() {
 const std::string home=u8"ميناء النجوم",away=u8"青雲クラブ";
 constexpr auto coords="68 48 110 50 12 48 114 52 145 73 151 61\n";
 std::istringstream source("CAPTAIN_FIXTURE1\n"+home+"\n"+away+"\n"+coords);
 const auto lineup=load_practice_lineup(source);
 assert(lineup.home_name==home && lineup.away_name==away);
 PracticeRun run{PracticeMatch(5,lineup,PracticeRules::team_tactics)};
 for(const auto language:{PracticeLanguage::english,PracticeLanguage::arabic,PracticeLanguage::japanese}) {
  const auto view=practice_view_text(run,language);
  assert(view.matchup.find(L"ميناء النجوم")!=std::wstring::npos);
  assert(view.matchup.find(L"青雲クラブ")!=std::wstring::npos);
 }
 std::ostringstream recorded;
 write_practice_replay_header(recorded,run);
 std::istringstream input(recorded.str());
 const auto replay=replay_practice(input);
 assert(replay.run.match.lineup_data().home_name==home && replay.run.match.lineup_data().away_name==away);
 std::string too_long;
 for(unsigned i=0;i<25;++i)too_long+=u8"雲";
 for(const auto& invalid:{std::string("\xc0\xaf"),std::string("\xed\xa0\x80"),std::string("\xf4\x90\x80\x80"),
                          std::string("\xe2\x80"),std::string(u8"A\u2028B"),std::string(u8"\u200b\u00a0"),
                          std::string(u8"A\u200fB"),too_long}) {
  std::istringstream bad("CAPTAIN_FIXTURE1\n"+invalid+"\n"+away+"\n"+coords);
  bool rejected=false;
  try { (void)load_practice_lineup(bad); }
  catch(const std::invalid_argument&) { rejected=true; }
  assert(rejected);
 }
}

void check_free_kicks_for_rear_tackles() {
 const PracticeLineup lineup{"Reef","Pines",{{68,48},{118,51},{12,48},{113,51},{145,73},{151,61}}};
 auto match=PracticeMatch(5,lineup,PracticeRules::team_set_pieces);
 press(match,confirm);
 press(match,menu);
 press(match,confirm);
 press(match,confirm);
 assert(finish_flight(match).play->kind==PracticePlayEventKind::interception);
 assert(match.owner()==3 && match.can_tackle() && match.tackle_would_foul());
 const auto foul=press(match,menu);
 assert(foul.play && foul.play->kind==PracticePlayEventKind::foul && foul.play->home_team);
 assert(foul.play->player==1 && foul.play->target==3);
 assert(match.phase()==PracticePhase::free_kick && match.choosing_pass() && !match.is_home_player(match.owner()));
 const auto time=match.ticks_left();
 match.tick({});
 assert(match.ticks_left()==time);
 press(match,confirm);
 assert(match.phase()==PracticePhase::flight && finish_flight(match).play);

 const PracticeLineup pressure{"Reef","Pines",{{68,48},{110,33},{12,48},{70,48},{145,73},{151,61}}};
 auto home=PracticeMatch(5,pressure,PracticeRules::team_set_pieces);
 press(home,confirm);
 PracticeTickEvents called;
 for(unsigned step=0;step<24 && home.phase()==PracticePhase::open_play;++step)called=home.tick({});
 assert(called.play && called.play->kind==PracticePlayEventKind::foul && !called.play->home_team);
 assert(home.phase()==PracticePhase::free_kick && home.is_home_player(home.owner()));
 const auto receiver=home.pass_recipient();
 press(home,right);
 assert(home.pass_recipient()!=receiver && home.pass_recipient()!=home.owner());
 press(home,left);
 assert(home.pass_recipient()==receiver);
 press(home,confirm);
 assert(finish_flight(home).play->kind==PracticePlayEventKind::pass_completed && home.owner()==receiver);
}

void check_penalties_in_the_area() {
 const PracticeLineup lineup{"Vale","Aspen",{{68,48},{148,44},{12,48},{139,52},{100,84},{151,61}}};
 PracticeMatch shot(5,lineup,PracticeRules::team_penalties);
 pass_from_kickoff(shot,false);
 for(unsigned tick=0;tick<26 && shot.phase()==PracticePhase::open_play;++tick)shot.tick({});
 assert(shot.phase()==PracticePhase::penalty_kick && shot.aiming_shot() && shot.is_home_player(shot.owner()));
 assert(shot.ball().x==150 && shot.ball().y==48);
 const auto ticks=shot.ticks_left();
 auto saved=shot;
 press(saved,confirm);
 assert(finish_flight(saved).play->kind==PracticePlayEventKind::keeper_save && saved.owner()==5);
 press(shot,up);
 assert(shot.ticks_left()==ticks && shot.aiming_shot() && shot.shot_target().y<48);
 press(shot,confirm);
 assert(finish_flight(shot).play->kind==PracticePlayEventKind::goal && shot.score()[0]==1);

 const PracticeLineup rear{"Vale","Aspen",{{68,48},{15,48},{12,48},{10,50},{145,73},{151,61}}};
 PracticeRun defensive_run{PracticeMatch(5,rear,PracticeRules::team_penalties)};
 auto& defend=defensive_run.match;
 for(auto key:{confirm,menu,confirm,confirm})press(defend,key);
 assert(finish_flight(defend).play->kind==PracticePlayEventKind::interception);
 assert(defend.tackle_would_foul());
 defensive_run.tick({menu,menu});
 assert(defend.phase()==PracticePhase::penalty_kick && !defend.is_home_player(defend.owner()));
 assert(defend.ball().x==10 && defend.ball().y==48);
 defensive_run.tick({confirm,confirm});
 assert(defend.defending_shot() && defend.is_keeper(defend.controlled_player()));
 auto stranded=defend;
 for(unsigned step=0;step<20 && defend.defending_shot();++step)defensive_run.tick({});
 assert(defend.notice()==PracticeNotice::save && defend.owner()==2);
 assert(defensive_run.statistics[0].saves==1 && defensive_run.statistics[0].fouls==1);
 assert(defensive_run.statistics[1].saves==0 && defensive_run.statistics[1].fouls==0);
 PracticeTickEvents conceded;
 for(unsigned tick=0;tick<20 && stranded.defending_shot();++tick)conceded=stranded.tick({up,0});
 assert(conceded.play && conceded.play->kind==PracticePlayEventKind::goal && stranded.score()[1]==1);
 const auto tick=[&](ClientButtonSample buttons){defensive_run.tick(buttons);};
 play_through_half(defend,false,tick);
 tick({confirm,confirm});
 play_through_half(defend,false,tick);
 const auto report=practice_view_text(defensive_run,PracticeLanguage::english);
 assert(report.statistic_count==6 && report.statistics[4].label==L"Saves" && report.statistics[5].label==L"Fouls");
 assert(report.statistics[4].values[0]==std::to_wstring(defensive_run.statistics[0].saves));
 assert(report.statistics[5].values[0]==std::to_wstring(defensive_run.statistics[0].fouls));
 tick({confirm,confirm});
 assert(defensive_run.statistics[0].saves==0 && defensive_run.statistics[0].fouls==0);
}

void check_keeper_claims_close_dribbles() {
 const PracticeLineup lineup{"Glen","Fir",{{68,48},{148,48},{12,48},{130,14},{146,80},{151,61}}};
 PracticeMatch match(5,lineup,PracticeRules::team_keeper_play);
 pass_from_kickoff(match,false);
 PracticeTickEvents claimed;
 for(unsigned tick=0;tick<8 && match.is_home_player(match.owner());++tick)claimed=match.tick({right,0});
 assert(claimed.play && claimed.play->kind==PracticePlayEventKind::keeper_claim && !claimed.play->home_team);
 assert(claimed.play->player==5 && claimed.play->target==1);
 assert(match.phase()==PracticePhase::open_play && match.owner()==5 && match.score()[0]==0);
 const auto clock=match.ticks_left();
 match.tick({});
 assert(match.ticks_left()==clock-1);
 auto old=PracticeMatch(5,lineup,PracticeRules::team_penalties);
 pass_from_kickoff(old,false);
 for(unsigned tick=0;tick<8 && old.phase()==PracticePhase::open_play;++tick)old.tick({right,0});
 assert(old.score()[0]==1 && old.phase()==PracticePhase::kickoff);
}

void check_two_local_players() {
 const PracticeLineup lineup{"Lumen","Shore",{{68,48},{110,68},{4,48},{140,70},{130,14},{156,48}}};
 PracticeRun run{PracticeMatch(5,lineup,latest_team_practice_rules,PracticeControllers::versus)};
 const auto& match=run.match;
 std::ostringstream recorded;
 write_practice_replay_header(recorded,run);
 assert(recorded.str().find("CMJPRACTICE12 5 0 0 0 7 0 1\n")==0);
 const auto tick=[&](ClientButtonSample home={},ClientButtonSample away={}) {
  run.tick(home,away);
  write_practice_replay_tick(recorded,home,run,away);
 };
 tick({},{confirm,confirm});
 assert(match.phase()==PracticePhase::kickoff);
 tick({confirm,confirm});
 assert(match.phase()==PracticePhase::open_play);
 const auto away_defender=match.defender();
 const auto initial_x=match.players()[away_defender].x;
 tick({up,0},{left,0});
 assert(match.players()[0].y==46 && match.players()[away_defender].x==initial_x-2);
 const auto away_x=match.players()[away_defender].x;
 tick();
 assert(match.players()[away_defender].x==away_x);
 tick({menu,menu});
 tick({confirm,confirm});
 assert(match.phase()==PracticePhase::pass_target && match.pass_recipient()==1);
 tick({confirm,confirm});
 for(unsigned step=0;step<20 && match.phase()==PracticePhase::flight;++step)tick();
 assert(match.phase()==PracticePhase::open_play && match.owner()==1);
 while(match.phase()==PracticePhase::open_play)tick();
 assert(match.phase()==PracticePhase::halftime);
 assert(practice_view_text(run,PracticeLanguage::english).help.find(L"Z or G")!=std::wstring::npos);
 tick({},{confirm,confirm});
 assert(match.phase()==PracticePhase::kickoff && !match.home_kickoff());
 tick({confirm,confirm});
 assert(match.phase()==PracticePhase::kickoff);
 tick({},{confirm,confirm});
 assert(match.phase()==PracticePhase::open_play && match.owner()==3);
 tick({},{left,0});
 assert(match.players()[3].x==78);
 tick({},{menu,menu});
 assert(match.phase()==PracticePhase::action_menu);
 tick({},{confirm,confirm});
 assert(match.phase()==PracticePhase::pass_target && match.pass_recipient()==4);
 tick({},{confirm,confirm});
 for(unsigned step=0;step<20 && match.phase()==PracticePhase::flight;++step)tick();
 assert(match.phase()==PracticePhase::open_play && match.owner()==4);
 while(match.phase()==PracticePhase::open_play)tick();
 assert(match.result()==PracticeResult::draw);
 assert(practice_view_text(run,PracticeLanguage::english).help.find(L"Z or G")!=std::wstring::npos);
 std::istringstream input(recorded.str());
 const auto replay=replay_practice(input);
 assert(replay.run.match.local_versus() && replay.run.checkpoint()==run.checkpoint());
 assert(replay.run.statistics[0].passes==1 && replay.run.statistics[1].passes==1);
 const PracticeLineup close{"Lumen","Shore",{{68,48},{110,68},{4,48},{84,50},{130,14},{156,48}}};
 PracticeMatch tackled(5,close,latest_team_practice_rules,PracticeControllers::versus);
 tackled.tick({confirm,confirm});
 const auto collision=tackled.tick({menu,menu},{menu,menu});
 assert(collision.play && collision.play->kind==PracticePlayEventKind::tackle && !collision.play->home_team);
 assert(tackled.phase()==PracticePhase::open_play && tackled.owner()==3 && tackled.ticks_left()==99);
}
}

int main() {
 check_two_local_players();
 check_keeper_claims_close_dribbles();
 check_penalties_in_the_area();
 check_free_kicks_for_rear_tackles();
 check_localized_fixture_names();
 check_match_and_series_setup();
 check_ball_recovery_challenge();
 check_rebirth_scenario();
 check_rebirth_objective_replay_stop();
 check_interception_replay();
 check_rebirth_goal_objective();
 check_rebirth_deadline();
 check_rebirth_fixtures();
 check_rebirth_dribbling_and_pass_rewards();
 check_opponent_looks_for_a_safe_pass();
 check_tackle_deflection_at_touchline();
 check_off_ball_team_play();
 check_out_of_play_restarts();
 check_goalkeeping_rules();
 check_series();
 PracticePassChallenge challenge(2);
 const PracticeTickEvents home_pass{PracticePlayEvent{PracticePlayEventKind::pass_completed,0,1},{}};
 const PracticeTickEvents away_pass{PracticePlayEvent{PracticePlayEventKind::pass_completed,3,4,false},{}};
 const PracticeTickEvents intercepted_pass{PracticePlayEvent{PracticePlayEventKind::interception,4,0},{}};
 challenge.apply(away_pass);
 challenge.apply(intercepted_pass);
 assert(challenge.completed()==0 && challenge.status()==PracticeChallengeStatus::active);
 challenge.apply(home_pass);
 assert(challenge.completed()==1 && challenge.status()==PracticeChallengeStatus::active);
 challenge.apply({home_pass.play,PracticeBoundaryEvent::halftime});
 assert(challenge.completed()==2 && challenge.status()==PracticeChallengeStatus::completed);
 challenge.apply(home_pass);
 assert(challenge.completed()==2);
 challenge.apply({{},PracticeBoundaryEvent::rematch});
 assert(challenge.completed()==0 && challenge.status()==PracticeChallengeStatus::active);
 challenge.apply({{},PracticeBoundaryEvent::halftime});
 challenge.apply(home_pass);
 assert(challenge.completed()==0 && challenge.status()==PracticeChallengeStatus::missed);

 PracticeRun same_rules{PracticeMatch(5,3),PracticePassChallenge(1)};
 PracticeMatch baseline(5,3);
 std::ostringstream challenge_log;
 write_practice_replay_header(challenge_log,same_rules);
 const auto run_sample=[&](ClientButtonSample buttons) {
  same_rules.tick(buttons);
  baseline.tick(buttons);
  assert(same_rules.match.checkpoint()==baseline.checkpoint());
  write_practice_replay_tick(challenge_log,buttons,same_rules);
 };
 for(const auto key:{confirm,menu,confirm,right,confirm})run_sample({key,key});
 assert(same_rules.challenge->completed()==0);
 while(baseline.phase()==PracticePhase::flight)run_sample({});
 assert(same_rules.challenge->completed()==1 && same_rules.challenge->status()==PracticeChallengeStatus::completed);
 assert(same_rules.statistics[0].passes==1 && same_rules.statistics[0].shots==0);
 for(const auto key:{menu,right,confirm})run_sample({key,key});
 assert(same_rules.statistics[0].shots==1);
 while(baseline.phase()==PracticePhase::flight)run_sample({});
 assert(same_rules.statistics[0].shots==1 && same_rules.statistics[1].shots==0);
 std::istringstream saved_challenge(challenge_log.str());
 const auto challenge_replay=replay_practice(saved_challenge);
 assert(challenge_replay.run.match.checkpoint()==baseline.checkpoint());
 assert(challenge_replay.run.challenge->completed()==1 &&
        challenge_replay.run.challenge->status()==PracticeChallengeStatus::completed);
 assert(challenge_replay.run.statistics[0].passes==1 && challenge_replay.run.statistics[0].shots==1);
 std::istringstream challenge_frames(challenge_log.str());
 PracticePlayback challenge_view(challenge_frames);
 assert(challenge_view.run().challenge->completed()==0);
 challenge_view.control(PlaybackControl::next_match_event);
 assert(challenge_view.match().score()[0]==1);
 challenge_view.seek(challenge_replay.ticks);
 assert(challenge_view.run().challenge->completed()==1);

 // The reception happens on the same tick as the halftime whistle.
 PracticeRun last_pass{PracticeMatch(5,3),PracticePassChallenge(1)};
 last_pass.tick({confirm,confirm});
 for(unsigned i=0;i<91;++i)last_pass.tick({left,0});
 assert(last_pass.match.ticks_left()==9 && last_pass.match.owner()==0);
 for(const auto key:{menu,confirm,confirm})last_pass.tick({key,key});
 for(unsigned i=0;i<8;++i)assert(!last_pass.tick({}).play);
 const auto last_tick=last_pass.tick({});
 assert(last_tick.play && last_tick.play->kind==PracticePlayEventKind::pass_completed);
 assert(last_tick.boundary==PracticeBoundaryEvent::halftime);
 assert(last_pass.challenge->status()==PracticeChallengeStatus::completed);

 using namespace std::chrono_literals;
 const PracticeTickSchedule::Clock::time_point start{};
 PracticeTickSchedule schedule(start);
 assert(schedule.take(start+49ms)==0 && schedule.take(start+51ms)==1);
 assert(schedule.next_deadline()==start+100ms);
 assert(schedule.take(start+153ms)==2 && schedule.next_deadline()==start+200ms);
 assert(schedule.take(start+270ms)==2 && schedule.next_deadline()==start+300ms);
 assert(schedule.take(start+300ms)==1 && schedule.next_deadline()==start+350ms);
 assert(schedule.take(start+3s)==5 && schedule.next_deadline()==start+3050ms);
 schedule.reset(start+1min);
 assert(schedule.take(start+1min+10ms)==0 && schedule.take(start+1min+50ms)==1);

 assert(PracticeMatch::lineup_count()>=3);
 const auto english=practice_view_text(PracticeMatch(20,2),PracticeLanguage::english);
 const auto arabic=practice_view_text(PracticeMatch(20,2),PracticeLanguage::arabic);
 const auto japanese=practice_view_text(PracticeMatch(20,2),PracticeLanguage::japanese);
 assert(!english.right_to_left && arabic.right_to_left && !japanese.right_to_left);
 assert(english.heading==L"Home kickoff" && arabic.heading==L"ركلة بداية لفريقك" && japanese.heading==L"ホーム側のキックオフ");
 assert(arabic.help.find(L'Z')!=std::wstring::npos && arabic.timer.find(L"20")!=std::wstring::npos);

 PracticeSetup setup;
 assert(setup.lineup==1 && setup.half_seconds==30 && setup.language==PracticeLanguage::english);
 assert(!setup.tick({left,left}) && setup.lineup==PracticeMatch::lineup_count());
 assert(!setup.tick({down,down}) && setup.field==PracticeSetupField::duration);
 assert(!setup.tick({right,right}) && setup.half_seconds==60);
 assert(!setup.tick({down,down}) && setup.field==PracticeSetupField::language);
 assert(!setup.tick({right,right}) && setup.language==PracticeLanguage::arabic);
 assert(practice_setup_text(setup).right_to_left);
 assert(practice_setup_text(setup).values[0].find(L"Quarry")!=std::wstring::npos);
 assert(!setup.tick({down,down}) && setup.field==PracticeSetupField::challenge);
 assert(!setup.tick({right,right}) && setup.challenge->target()==1);
 assert(!setup.tick({right,right}) && setup.start().challenge->target()==2);
 assert(practice_setup_text(setup).values[3].find(L"2")!=std::wstring::npos);
 assert(setup.tick({confirm,confirm}));
 assert(!setup.tick({down,down}) && setup.field==PracticeSetupField::rules);
 assert(!setup.tick({right,right}) && setup.start().match.rules()==PracticeRules::goalkeeping);
 assert(!setup.tick({right,right}) && setup.start().match.rules()==PracticeRules::restarts);
 assert(!setup.tick({right,right}) && setup.start().match.rules()==latest_team_practice_rules);
 assert(!setup.tick({right,right}) && setup.rules==PracticeRules::prototype);
 assert(!setup.tick({left,left}) && setup.rules==latest_team_practice_rules);
 assert(!setup.tick({down,down}) && setup.field==PracticeSetupField::lineup);
 setup.has_saved_match=true;
 assert(!setup.tick({up,up}) && setup.resume_selected());
 assert(!setup.tick({right,right}) && setup.resume_selected());
 assert(setup.tick({confirm,confirm}));
 assert(!setup.tick({down,down}) && setup.field==PracticeSetupField::lineup);
 for(unsigned lineup=1;lineup<=PracticeMatch::lineup_count();++lineup)for(bool other:{false,true}) {
  PracticeMatch match(5,lineup);
  pass_from_kickoff(match,other);
  assert(match.phase()==PracticePhase::open_play && match.owner()==(other ? 2u : 1u));
  const auto player=match.players()[match.owner()];
  press(match,down);
  assert(match.players()[match.owner()].y==player.y+2);
  press(match,menu);
  assert(match.phase()==PracticePhase::action_menu);
  const auto clock=match.ticks_left();
  match.tick({});
  assert(match.ticks_left()==clock);
  press(match,menu);
  assert(match.phase()==PracticePhase::open_play);
 }

 PracticeMatch turnover(5,1);
 press(turnover,confirm);
 assert(!turnover.in_shot_range());
 press(turnover,menu);
 press(turnover,right);
 assert(practice_view_text(turnover,PracticeLanguage::english).help.find(L"out of scoring range")!=std::wstring::npos);
 press(turnover,menu);
 const auto intercepted=shoot(turnover);
 assert(intercepted.play && intercepted.play->kind==PracticePlayEventKind::interception);
 assert(intercepted.play->player>=3 && intercepted.play->target==0);
 assert(!intercepted.pass_outcome);
 assert(turnover.notice()==PracticeNotice::interception && turnover.owner()>=3);
 for(unsigned i=0;i<4;++i)turnover.tick({right,0});
 const auto tackled=press(turnover,menu);
 assert(tackled.play && tackled.play->kind==PracticePlayEventKind::tackle);
 assert(tackled.play->player<3 && tackled.play->target && *tackled.play->target>=3);
 assert(turnover.notice()==PracticeNotice::tackle && turnover.owner()<3);

 PracticeMatch home(5,2);
 pass_from_kickoff(home,false);
 for(unsigned i=0;i<3;++i)home.tick({right|down,0});
 for(unsigned i=0;i<3;++i)home.tick({down,0});
 shoot(home);
 assert(home.notice()==PracticeNotice::goal && home.score()[0]==1 && !home.home_kickoff());
 press(home,confirm);
 assert(home.owner()==3 && home.phase()==PracticePhase::open_play);
 assert(!home.can_tackle());
 press(home,menu);
 assert(home.owner()==3 && home.phase()==PracticePhase::open_play);
 for(unsigned i=0;i<2;++i)home.tick({right|down,0});
 for(unsigned i=0;i<3;++i)home.tick({right,0});
 assert(home.can_tackle());
 press(home,menu);
 assert(home.notice()==PracticeNotice::tackle && home.owner()==0);
 assert(!home.can_tackle());
 press(home,menu);
 assert(home.phase()==PracticePhase::action_menu);
 assert(!home.pass_target_blocker());
 press(home,confirm);
 assert(home.pass_target_blocker()==3);
 auto blocked=home;
 press(blocked,confirm);
 const auto blocked_pass=finish_flight(blocked);
 assert(blocked_pass.pass_outcome && blocked_pass.pass_outcome->kind==PassOutcomeKind::intercepted &&
        blocked_pass.pass_outcome->player_number==1 && !blocked_pass.pass_outcome->home_team);
 assert(blocked.notice()==PracticeNotice::interception && blocked.owner()==3);
 press(home,right);
 assert(!home.pass_target_blocker());
 auto clear=home;
 press(clear,confirm);
 const auto clear_pass=finish_flight(clear);
 assert(clear_pass.pass_outcome && clear_pass.pass_outcome->kind==PassOutcomeKind::received &&
        clear_pass.pass_outcome->player_number==3 && clear_pass.pass_outcome->home_team);
 assert(clear.owner()==2 && clear.notice()==PracticeNotice::none);
 press(home,menu);
 press(home,menu);
 play_through_half(home,true);
 kickoff_second_half(home);
 play_through_half(home,true);
 assert(home.result()==PracticeResult::home_win && home.score()[0]==1);
 assert(practice_completion_status(home,{confirm,confirm},PracticeCompletionReport::outcome)==11);
 assert(practice_completion_status(home,{confirm,confirm},PracticeCompletionReport::finished)==10);
 assert(practice_completion_status(home,{confirm,0},PracticeCompletionReport::outcome)==0);
 assert(practice_completion_status(home,{confirm,confirm},PracticeCompletionReport::none)==0);
 const auto score=home.score();
 home.tick({right,0});
 assert(home.score()==score && home.phase()==PracticePhase::full_time && !home.ticks_left());
 press(home,confirm);
 assert(home.phase()==PracticePhase::kickoff && home.home_kickoff() && home.half()==1 && !home.score()[0]);
 assert(practice_completion_status(home,{confirm,confirm},PracticeCompletionReport::outcome)==0);

 PracticeMatch away(5,2);
 play_through_half(away,false);
 kickoff_second_half(away);
 play_through_half(away,false);
 assert(away.result()==PracticeResult::away_win && away.score()[1]>0);
 assert(practice_completion_status(away,{confirm,confirm},PracticeCompletionReport::outcome)==13);

 PracticeMatch draw(5,1);
 play_through_half(draw,true);
 kickoff_second_half(draw);
 play_through_half(draw,true);
 assert(draw.result()==PracticeResult::draw && !draw.score()[0] && !draw.score()[1]);
 assert(practice_completion_status(draw,{confirm,confirm},PracticeCompletionReport::outcome)==12);

 PracticeMatch quarry(5,3);
 assert(quarry.lineup_data().home_name=="Quarry" && quarry.lineup_data().away_name=="Vale");
 pass_from_kickoff(quarry,true);
 assert(quarry.in_shot_range());
 const auto scored=shoot(quarry);
 assert(scored.play && scored.play->kind==PracticePlayEventKind::goal && scored.play->player==2);
 assert(quarry.score()[0]==1 && !quarry.home_kickoff());
 play_through_half(quarry,true);
 kickoff_second_half(quarry);
 play_through_half(quarry,true);
 assert(quarry.result()==PracticeResult::home_win);
 const auto localized_result=practice_view_text(quarry,PracticeLanguage::japanese);
 assert(localized_result.heading==L"試合終了" && localized_result.help.find(L"Quarryの勝利")!=std::wstring::npos);
 assert(localized_result.notice.empty());

 const std::string fixture=
  "CAPTAIN_FIXTURE1\nLighthouse\nOrchard\n61 48 37 21 116 65 118 38 131 18 140 81\n";
 std::istringstream fixture_input("\xef\xbb\xbf" "CAPTAIN_FIXTURE1\r\nLighthouse\r\nOrchard\r\n"
                                  "61 48 37 21 116 65 118 38 131 18 140 81");
 PracticeRun custom_run{PracticeMatch(5,load_practice_lineup(fixture_input))};
 auto& custom=custom_run.match;
 assert(custom.lineup()==0 && custom.lineup_data().home_name=="Lighthouse");
 assert(custom.players()[2].x==116 && custom.players()[2].y==65);
 std::ostringstream custom_log;
 write_practice_replay_header(custom_log,custom_run);
 assert(custom_log.str()=="CMJPRACTICE12 5 0 0 0 0 0 0\n"+fixture);
 const ClientButtonSample kickoff{confirm,confirm};
 custom_run.tick(kickoff);
 write_practice_replay_tick(custom_log,kickoff,custom_run);
 std::istringstream custom_recording(custom_log.str());
 const auto restored=replay_practice(custom_recording);
 assert(restored.ticks==1 && restored.run.match.checkpoint()==custom.checkpoint());
 assert(restored.run.match.lineup_data().away_name=="Orchard");
 std::string interrupted_fixture;
 for(const auto character:custom_log.str()) {
  if(character=='\n')interrupted_fixture+='\r';
  interrupted_fixture+=character;
 }
 std::istringstream custom_tail(interrupted_fixture+"128 ");
 const auto custom_continuation=load_practice_continuation(custom_tail,1);
 assert(custom_tail.peek()=='1' && custom_continuation.prefix==interrupted_fixture);
 auto rematch=custom_continuation.run.match;
 rematch.restart();
 assert(rematch.lineup_data().home_name=="Lighthouse" && rematch.players()[2].x==116);
 PracticeSetup imported_setup;
 imported_setup.imported_lineups.push_back(custom.lineup_data());
 assert(!imported_setup.tick({left,left}));
 assert(practice_setup_text(imported_setup).values[0].find(L"Lighthouse")!=std::wstring::npos);
 assert(imported_setup.start().match.lineup()==0);
 assert(!imported_setup.tick({right,right}) && imported_setup.lineup==1);

 const std::string eleven_fixture=
  "CAPTAIN_FIXTURE2 11\nBreakwater\nPinecrest\n"
  "55 48 45 18 54 80 62 9 61 33 62 63 63 90 74 21 73 73 94 18 102 68 "
  "118 48 135 13 137 34 136 60 136 83 149 9 151 26 153 45 151 64 150 88 142 49\n";
 std::istringstream eleven_input(eleven_fixture);
 PracticeRun eleven{PracticeMatch(5,load_practice_lineup(eleven_input)),PracticePassChallenge(2)};
 assert(eleven.match.players().size()==22 && eleven.match.players_per_team()==11);
 assert(eleven.match.player_number(10)==11 && eleven.match.player_number(11)==1);
 std::ostringstream eleven_recording;
 write_practice_replay_header(eleven_recording,eleven);
 assert(eleven_recording.str()=="CMJPRACTICE12 5 0 2 0 0 0 0\n"+eleven_fixture);
 const auto eleven_tick=[&](ClientButtonSample keys) {
  const auto events=eleven.tick(keys);
  write_practice_replay_tick(eleven_recording,keys,eleven);
  return events;
 };
 for(const auto key:{confirm,menu,confirm})eleven_tick({key,key});
 eleven_tick({left,left});
 assert(eleven.match.pass_recipient()==10);
 eleven_tick({right,right});
 assert(eleven.match.pass_recipient()==1);
 eleven_tick({up,up});
 assert(eleven.match.pass_recipient()==10);
 eleven_tick({down,down});
 assert(eleven.match.pass_recipient()==1);

 PracticeRun original_pass_order{PracticeMatch(5,eleven.match.lineup_data(),PracticeRules::prototype,
                                               PracticeControllers::versus,PracticePassOrder::forward_only)};
 std::ostringstream original_pass_log;
 write_practice_replay_header(original_pass_log,original_pass_order);
 assert(original_pass_log.str().find("CMJPRACTICE11 ")==0);
 for(const auto key:{confirm,menu,confirm,left}) {
  original_pass_order.tick({key,key});
  write_practice_replay_tick(original_pass_log,{key,key},original_pass_order);
 }
 std::istringstream original_pass_record(original_pass_log.str());
 auto original_pass_continuation=load_practice_continuation(original_pass_record,4);
 assert(original_pass_continuation.run.match.pass_recipient()==2);
 original_pass_continuation.run.tick({left,left});
 assert(original_pass_continuation.run.match.pass_recipient()==3);

 for(unsigned i=0;i<9;++i)eleven_tick({right,right});
 assert(eleven.match.pass_recipient()==10 && !eleven.match.pass_target_blocker());
 eleven_tick({confirm,confirm});
 for(unsigned i=0;i<25 && eleven.match.phase()==PracticePhase::flight;++i)eleven_tick({});
 assert(eleven.match.owner()==10 && eleven.challenge->completed()==1);
 for(const auto key:{menu,confirm,confirm})eleven_tick({key,key});
 for(unsigned i=0;i<25 && eleven.match.phase()==PracticePhase::flight;++i)eleven_tick({});
 assert(eleven.match.owner()==0 && eleven.challenge->completed()==2);
 for(unsigned i=0;i<400 && eleven.match.phase()!=PracticePhase::full_time;++i) {
  const auto phase=eleven.match.phase();
  if(phase==PracticePhase::kickoff || phase==PracticePhase::halftime) {
   eleven_tick({confirm,confirm});
   if(phase==PracticePhase::halftime)assert(eleven.match.half()==2 && eleven.match.owner()==11);
  } else eleven_tick({});
 }
 assert(eleven.match.result() && eleven.challenge->status()==PracticeChallengeStatus::completed);
 assert(eleven.statistics[0].passes==2);
 const auto eleven_result=practice_view_text(eleven,PracticeLanguage::english);
 assert(eleven_result.statistics[0].label==L"Passes" && eleven_result.statistics[0].values[0]==L"2");
 std::istringstream large_replay(eleven_recording.str());
 const auto replayed_eleven=replay_practice(large_replay);
 assert(replayed_eleven.run.checkpoint()==eleven.checkpoint());
 for(unsigned team=0;team<2;++team) {
  const auto& expected=eleven.statistics[team];
  const auto& observed=replayed_eleven.run.statistics[team];
  assert(observed.passes==expected.passes && observed.shots==expected.shots &&
         observed.tackles==expected.tackles && observed.interceptions==expected.interceptions);
 }
 eleven.tick({confirm,confirm});
 assert(!eleven.statistics[0].passes && !eleven.statistics[0].shots);
 assert(practice_view_text(eleven,PracticeLanguage::english).statistics[0].label.empty());

 for(const auto& bad_fixture:std::array<std::string,8>{
     fixture+"extra\n", "CAPTAIN_FIXTURE1\n\nOrchard\n61 48 37 21 116 65 118 38 131 18 140 81\n",
     "CAPTAIN_FIXTURE1\nLighthouse\nOrchard\n-1 48 37 21 116 65 118 38 131 18 140 81\n",
     "CAPTAIN_FIXTURE1\nLighthouse\nOrchard\n160 48 37 21 116 65 118 38 131 18 140 81\n",
     "CAPTAIN_FIXTURE1\nLighthouse\nOrchard\n61 48 37 21 116 65 118 38 131 18 140\n",
     "CAPTAIN_FIXTURE2 12\nLighthouse\nOrchard\n61 48 37 21 116 65 118 38 131 18 140 81\n",
     "CAPTAIN_FIXTURE2 2\nLighthouse\nOrchard\n61 48 37 21 116 65 118 38\n",
     "CAPTAIN_FIXTURE2 4\nLighthouse\nOrchard\n61 48 37 21 116 65 118 38 131 18 140 81\n"}) {
  bool rejected=false;
  std::istringstream invalid(bad_fixture);
  try {(void)load_practice_lineup(invalid);}
  catch(const std::invalid_argument&) {rejected=true;}
  assert(rejected);
 }

 PracticeRun recorded_run{PracticeMatch(5,2)};
 auto& recorded=recorded_run.match;
 std::ostringstream log;
 write_practice_replay_header(log,recorded_run);
 const auto record=[&](ClientButtonSample keys) {
  recorded_run.tick(keys);
  write_practice_replay_tick(log,keys,recorded_run);
 };
 for(const auto key:{confirm,menu,confirm,right,confirm})record({key,key});
 while(recorded.phase()==PracticePhase::flight)record({});
 assert(recorded.owner()==2);
 record({left,left});
 for(unsigned tick=0;tick<300 && recorded.phase()!=PracticePhase::full_time;++tick) {
  const auto phase=recorded.phase();
  record(phase==PracticePhase::kickoff || phase==PracticePhase::halftime
   ? ClientButtonSample{confirm,confirm} : ClientButtonSample{});
 }
 assert(recorded.result());
 const auto pristine=log.str();
 assert(pristine.find("CMJPRACTICE12 5 2 0 0 0 0 0\n")==0);
 std::istringstream replay_input(pristine);
 unsigned recorded_passes=0,half_ends=0,final_whistles=0;
 const auto replay=replay_practice(replay_input,std::nullopt,{},
  [&](std::uint64_t,const PracticeRun&,const PracticeTickEvents& events) {
   if(events.play && events.play->kind==PracticePlayEventKind::pass_completed && events.play->home_team)
    ++recorded_passes;
   if(events.boundary==PracticeBoundaryEvent::halftime)++half_ends;
   if(events.boundary==PracticeBoundaryEvent::full_time)++final_whistles;
  });
 assert(recorded_passes==1 && half_ends==1 && final_whistles==1);
 assert(replay.ticks>200 && replay.run.match.checkpoint()==recorded.checkpoint());

 std::istringstream playback_input(pristine);
 PracticePlayback playback(playback_input);
 assert(!playback.playing() && playback.tick()==0 && playback.last_tick()==replay.ticks);
 assert(playback.match().checkpoint()==PracticeMatch(5,2).checkpoint());
 playback.advance(4);
 assert(playback.tick()==0);
 playback.control(PlaybackControl::forward_tick);
 assert(playback.tick()==1 && !playback.playing());
 playback.control(PlaybackControl::forward_second);
 assert(playback.tick()==1+PracticeMatch::ticks_per_second);
 playback.control(PlaybackControl::toggle);
 playback.advance(4);
 assert(playback.tick()==5+PracticeMatch::ticks_per_second && playback.playing());
 playback.control(PlaybackControl::backward_tick);
 assert(playback.tick()==4+PracticeMatch::ticks_per_second && !playback.playing());
 playback.seek(replay.ticks-1);
 playback.control(PlaybackControl::toggle);
 playback.advance(100);
 assert(playback.tick()==replay.ticks && !playback.playing());
 assert(playback.match().checkpoint()==recorded.checkpoint());
 const auto replay_result=practice_playback_text(playback,PracticeLanguage::english);
 assert(replay_result.title==L"Practice Replay" && replay_result.heading==L"Full time");
 assert(replay_result.help.find(L"End of recording")!=std::wstring::npos);
 assert(replay_result.help.find(L"rematch")==std::wstring::npos);
 assert(practice_playback_text(playback,PracticeLanguage::arabic).right_to_left);
 playback.control(PlaybackControl::toggle);
 assert(playback.tick()==0 && playback.playing());
 playback.control(PlaybackControl::backward_second);
 assert(playback.tick()==0 && !playback.playing());
 playback.control(PlaybackControl::last);
 assert(playback.tick()==replay.ticks && !playback.playing());
 playback.control(PlaybackControl::first);
 assert(playback.tick()==0 && !playback.playing());
 playback.control(PlaybackControl::previous_match_event);
 assert(playback.tick()==0);
 while(playback.match().phase()!=PracticePhase::halftime) {
  const auto previous_tick=playback.tick();
  const auto previous_score=playback.match().score();
  playback.control(PlaybackControl::next_match_event);
  assert(playback.tick()>previous_tick);
  assert(playback.match().score()!=previous_score || playback.match().phase()==PracticePhase::halftime);
 }
 const auto halftime_tick=playback.tick();
 playback.control(PlaybackControl::next_match_event);
 assert(playback.match().half()==2 && playback.match().phase()==PracticePhase::kickoff);
 playback.seek(halftime_tick);
 playback.control(PlaybackControl::next_match_event);
 playback.control(PlaybackControl::previous_match_event);
 assert(playback.tick()==halftime_tick && !playback.playing());
 playback.seek(replay.ticks);
 playback.control(PlaybackControl::next_match_event);
 assert(playback.tick()==replay.ticks);
 playback.control(PlaybackControl::first);

 bool rejected_seek=false;
 try {playback.seek(replay.ticks+1);}
 catch(const std::out_of_range&) {rejected_seek=true;}
 assert(rejected_seek && playback.tick()==0);

 std::istringstream empty_playback_input("CMJPRACTICE1 5 2\n");
 PracticePlayback empty_playback(empty_playback_input);
 empty_playback.control(PlaybackControl::toggle);
 assert(empty_playback.tick()==0 && empty_playback.last_tick()==0 && !empty_playback.playing());
 std::string windows_log;
 for(const auto character:pristine) {
  if(character=='\n')windows_log+='\r';
  windows_log+=character;
 }
 std::istringstream windows_input(windows_log);
 assert(replay_practice(windows_input).run.match.checkpoint()==recorded.checkpoint());

 const auto temp=std::filesystem::temp_directory_path()/
  ("practice-capture-"+std::to_string(PracticeTickSchedule::Clock::now().time_since_epoch().count()));
 assert(std::filesystem::create_directory(temp));
 const auto fresh_path=temp/std::filesystem::u8path(u8"practice-試合.txt");
 const auto continued_path=temp/"continued.txt";
 const auto catalog_path=temp/"catalog";
 assert(std::filesystem::create_directory(catalog_path));
 const auto last_fixture=catalog_path/"z.txt";
 const auto first_fixture=catalog_path/std::filesystem::u8path(u8"a試合.txt");
 const auto ignored_file=catalog_path/"readme.md";
 {
  std::ofstream last(last_fixture);
  last<<fixture;
  std::ofstream first(first_fixture);
  first<<"CAPTAIN_FIXTURE1\nFoundry\nMeadow\n62 47 115 30 41 75 121 51 135 18 143 76\n";
  std::ofstream ignored(ignored_file);
  ignored<<"Documentation";
 }
 const auto catalog=load_practice_lineups(catalog_path);
 assert(catalog.size()==2 && catalog.front().home_name=="Foundry" && catalog.back().home_name=="Lighthouse");
 const auto schedule_file=catalog_path/"weekend.series";
 {
  std::ofstream schedule(schedule_file,std::ios::binary);
  schedule<<"\xef\xbb\xbf" "CAPTAIN_SERIES1\r\n# Home and away pairings\r\nbuiltin 3\r\nfixture "
          <<first_fixture.filename().u8string();
 }
 auto scheduled=load_practice_schedule(schedule_file);
 assert(scheduled.size()==2 && scheduled[0].home_name=="Quarry" && scheduled[1].home_name=="Foundry");
 const auto early_schedule=catalog_path/"a-local-series.series";
 const auto unicode_schedule=catalog_path/std::filesystem::u8path(u8"z-試合.series");
 {
  std::ofstream schedule(early_schedule);
  schedule<<"CAPTAIN_SERIES1\nbuiltin 2\nbuiltin 1\n";
  std::ofstream unicode(unicode_schedule);
  unicode<<"CAPTAIN_SERIES1\nbuiltin 1\nbuiltin 3\n";
 }
 PracticeSetup schedule_menu;
 schedule_menu.schedule_catalog=load_practice_schedule_catalog(catalog_path);
 assert((schedule_menu.schedule_catalog==std::vector{early_schedule,schedule_file,unicode_schedule}));
 schedule_menu.use_series();
 assert(schedule_menu.field==PracticeSetupField::lineup && schedule_menu.shows(PracticeSetupField::lineup));
 assert(!schedule_menu.start().series->schedule);
 assert(!schedule_menu.tick({right,right}));
 assert(practice_setup_text(schedule_menu).values[0]==L"a local series");
 assert(schedule_menu.start().match.lineup_data().home_name=="Slate");
 assert(!schedule_menu.tick({right,right}));
 assert(schedule_menu.start().match.lineup_data().home_name=="Quarry");
 assert(!schedule_menu.tick({right,right}));
 assert(practice_setup_text(schedule_menu).values[0]==L"z 試合");
 assert(!schedule_menu.tick({right,right}));
 assert(!schedule_menu.start().series->schedule);
 assert(!schedule_menu.tick({left,left}));
 assert(!schedule_menu.tick({down,down}) && schedule_menu.field==PracticeSetupField::duration);
 assert(schedule_menu.tick({confirm,confirm}));
 assert(schedule_menu.start().series->count()==2);
 assert(std::filesystem::remove(early_schedule));
 assert(std::filesystem::remove(unicode_schedule));
 {
  std::ofstream schedule(schedule_file,std::ios::binary|std::ios::trunc);
  schedule<<"CAPTAIN_SERIES1\nbuiltin 3\n";
 }
 bool short_schedule_rejected=false;
 try {load_practice_schedule(schedule_file);}
 catch(const std::runtime_error&) {short_schedule_rejected=true;}
 assert(short_schedule_rejected);
 {
  std::ofstream schedule(schedule_file,std::ios::binary|std::ios::trunc);
  schedule<<"CAPTAIN_SERIES1\nfixture "<<first_fixture.u8string()<<"\nbuiltin 1\n";
 }
 bool rooted_path_rejected=false;
 try {load_practice_schedule(schedule_file);}
 catch(const std::runtime_error&) {rooted_path_rejected=true;}
 assert(rooted_path_rejected);

 const auto north_team=catalog_path/"North team.team";
 const auto south_team=catalog_path/std::filesystem::u8path(u8"南のチーム.team");
 {
  std::ofstream north(north_team);
  north<<"CAPTAIN_TEAM1 3\nNorth\n61 48 37 21 116 65\n";
  std::ofstream south(south_team,std::ios::binary);
  south<<u8"\ufeffCAPTAIN_TEAM1 3\r\n南のチーム\r\n42 38 29 18 20 81";
  std::ofstream schedule(schedule_file,std::ios::binary|std::ios::trunc);
  schedule<<"CAPTAIN_SERIES1\nteams "<<north_team.filename().u8string()<<" | "<<south_team.filename().u8string()
          <<"\nteams "<<south_team.filename().u8string()<<" | "<<north_team.filename().u8string()<<"\n";
 }
 const auto paired=load_practice_schedule(schedule_file);
 assert(paired.size()==2 && paired.front().home_name=="North" && paired.back().away_name=="North");
 assert(paired.front().away_name==u8"南のチーム" && paired.back().home_name==u8"南のチーム");
 assert(paired.front().formation[3].x==118 && paired.front().formation[3].y==38);
 assert(paired.back().formation[0].x==42 && paired.back().formation[3].x==99);
 {
  std::ofstream south(south_team,std::ios::binary|std::ios::trunc);
  south<<u8"CAPTAIN_TEAM1 4\n南のチーム\n42 38 29 18 20 81 30 70\n";
 }
 bool different_rosters_rejected=false;
 try { (void)load_practice_schedule(schedule_file); }
 catch(const std::runtime_error& error) {
  different_rosters_rejected=std::string(error.what()).find("same number of players")!=std::string::npos;
 }
 assert(different_rosters_rejected);
 assert(std::filesystem::remove(south_team));
 assert(std::filesystem::remove(north_team));
 assert(std::filesystem::remove(schedule_file));
 assert(std::filesystem::remove(last_fixture));
 assert(std::filesystem::remove(first_fixture));
 assert(std::filesystem::remove(ignored_file));
 assert(std::filesystem::remove(catalog_path));
 auto scheduled_run=PracticeRun::start_series(5,std::nullopt,std::move(scheduled));
 assert(scheduled_run.series->count()==2 && scheduled_run.match.lineup_data().home_name=="Quarry");
 std::ostringstream schedule_log;
 write_practice_replay_header(schedule_log,scheduled_run);
 assert(schedule_log.str().find("CMJPRACTICE12 5 0 0 2 0 0 0\n")==0);
 const auto scheduled_tick=[&](ClientButtonSample buttons) {
  scheduled_run.tick(buttons);
  write_practice_replay_tick(schedule_log,buttons,scheduled_run);
 };
 for(unsigned fixture=1;fixture<=2;++fixture) {
  assert(scheduled_run.series->fixture_number(scheduled_run.match)==fixture);
  assert(scheduled_run.match.lineup_data().home_name==(fixture==1 ? "Quarry" : "Foundry"));
  play_through_half(scheduled_run.match,false,scheduled_tick);
  scheduled_tick({confirm,confirm});
  play_through_half(scheduled_run.match,false,scheduled_tick);
  assert(scheduled_run.match.result() && scheduled_run.series->played()==fixture);
  if(fixture==1)scheduled_tick({confirm,confirm});
 }
 assert(scheduled_run.series->complete());
 std::istringstream scheduled_recording(schedule_log.str());
 const auto scheduled_replay=replay_practice(scheduled_recording);
 assert(scheduled_replay.run.series->complete() && scheduled_replay.run.checkpoint()==scheduled_run.checkpoint());
 assert(scheduled_replay.run.match.lineup_data().home_name=="Foundry");
 scheduled_tick({confirm,confirm});
 assert(scheduled_run.series->played()==0 && scheduled_run.match.lineup_data().home_name=="Quarry");
 {
  PracticeRun live{PracticeMatch(5,2)};
  PracticeCapture capture(fresh_path,live);
  capture.tick(live,{confirm,confirm});
  assert(live.match.phase()==PracticePhase::open_play);
  std::ifstream fresh(fresh_path,std::ios::binary);
  assert(replay_practice(fresh).run.checkpoint()==live.checkpoint());
  bool rejected_existing=false;
  try {PracticeCapture duplicate(fresh_path,live);}
  catch(const std::runtime_error&) {rejected_existing=true;}
  assert(rejected_existing);

  std::istringstream interrupted(windows_log+"128 ");
  auto continued=load_practice_continuation(interrupted,0);
  assert(continued.run.match.phase()==PracticePhase::kickoff && continued.prefix=="CMJPRACTICE12 5 2 0 0 0 0 0\r\n");
  assert(interrupted.peek()=='1');
  PracticeCapture continuation(continued_path,continued.prefix);
  continuation.tick(continued.run,{confirm,confirm});
  std::ifstream copied(continued_path,std::ios::binary);
  const std::string bytes{std::istreambuf_iterator<char>(copied),std::istreambuf_iterator<char>()};
  assert(bytes.find(continued.prefix)==0);
  std::istringstream compare(bytes);
  assert(replay_practice(compare).run.checkpoint()==live.checkpoint());
 }
 assert(std::filesystem::remove(fresh_path));
 assert(std::filesystem::remove(continued_path));
 const auto save_dir=temp/"saved";
 assert(!latest_practice_save(save_dir));
 const auto saved_path=new_practice_save_path(save_dir);
 PracticeRun saved{PracticeMatch(5,3),PracticePassChallenge(2)};
 {
  PracticeCapture capture(saved_path,saved,PracticeCaptureMode::save);
  const auto idle_size=std::filesystem::file_size(saved_path);
  for(unsigned wait=0;wait<100;++wait)capture.tick(saved,{});
  assert(std::filesystem::file_size(saved_path)==idle_size);
  capture.tick(saved,{confirm,confirm});
  capture.tick(saved,{menu,menu});
  const auto menu_size=std::filesystem::file_size(saved_path);
  capture.tick(saved,{right,0});
  assert(std::filesystem::file_size(saved_path)==menu_size);
  capture.tick(saved,{confirm,confirm});
  capture.tick(saved,{confirm,confirm});
  while(saved.match.phase()==PracticePhase::flight)capture.tick(saved,{});
 }
 assert(saved.challenge->completed()==1);
 assert(latest_practice_save(save_dir)==saved_path);
 {
  std::ofstream interrupted(saved_path,std::ios::binary|std::ios::app);
  interrupted<<"0 0 1";
 }
 auto recovered=read_practice_save(saved_path);
 assert(recovered.run.checkpoint()==saved.checkpoint());
 assert(recovered.run.statistics[0].passes==saved.statistics[0].passes);
 assert(recovered.prefix.back()=='\n');
 {
  std::ifstream strict(saved_path,std::ios::binary);
  bool rejected=false;
  try {replay_practice(strict);}
  catch(const std::runtime_error&) {rejected=true;}
  assert(rejected);
 }
 const auto branch_path=new_practice_save_path(save_dir);
 {
  PracticeCapture branch(branch_path,recovered.prefix,PracticeCaptureMode::save);
  branch.tick(recovered.run,{down,down});
 }
 std::filesystem::last_write_time(saved_path,std::filesystem::last_write_time(branch_path)-std::chrono::seconds(2));
 assert(latest_practice_save(save_dir)==branch_path);
 assert(read_practice_save(branch_path).run.checkpoint()==recovered.run.checkpoint());
 assert(std::filesystem::file_size(saved_path)==recovered.prefix.size()+5);
 const auto series_path=new_practice_save_path(save_dir);
 {
  PracticeCapture series_save(series_path,PracticeRun::start_series(5),PracticeCaptureMode::save);
 }
 auto published_marker=series_path;
 published_marker+=".pending";
 assert(!std::filesystem::exists(published_marker));
 bool save_collision_rejected=false;
 try {PracticeCapture collision(series_path,saved,PracticeCaptureMode::save);}
 catch(const std::runtime_error&) {save_collision_rejected=true;}
 assert(save_collision_rejected && !std::filesystem::exists(published_marker));
 const auto match_timestamp=std::filesystem::last_write_time(branch_path);
 std::filesystem::last_write_time(series_path,match_timestamp+std::chrono::seconds(2));
 assert(latest_practice_save(save_dir)==branch_path);
 assert(latest_practice_save(save_dir,true)==series_path);
 const auto interrupted_copy=save_dir/"practice-interrupted.cmjpractice";
 auto marker=interrupted_copy;
 marker+=".pending";
 {
  std::ofstream pending(marker);
  std::ofstream copy(interrupted_copy,std::ios::binary);
  copy<<"CMJPRACTICE4 5 0\n128 ";
 }
 std::filesystem::last_write_time(interrupted_copy,match_timestamp+std::chrono::seconds(4));
 assert(latest_practice_save(save_dir,true)==series_path);
 assert(read_practice_save(series_path,true).run.series);
 const auto invalid_keeper_header=save_dir/"practice-invalid-keepers.cmjpractice";
 {
  std::ofstream invalid(invalid_keeper_header,std::ios::binary);
  invalid<<"CMJPRACTICE6 5 0 0 1\n";
 }
 std::filesystem::last_write_time(invalid_keeper_header,match_timestamp+std::chrono::seconds(6));
 assert(latest_practice_save(save_dir,true)==series_path);
 const auto versus_path=save_dir/"practice-versus.cmjpractice";
 {
  PracticeRun versus{PracticeMatch(5,1,latest_team_practice_rules,PracticeControllers::versus)};
  PracticeCapture capture(versus_path,versus,PracticeCaptureMode::save);
  capture.tick(versus,{confirm,confirm});
  capture.tick(versus,{},{left,left});
 }
 std::filesystem::last_write_time(versus_path,match_timestamp+std::chrono::seconds(8));
 assert(latest_practice_save(save_dir)==branch_path);
 assert(latest_practice_save(save_dir,false,PracticeControllers::versus)==versus_path);
 const auto versus=read_practice_save(versus_path,false,PracticeControllers::versus);
 assert(versus.run.match.local_versus() && versus.run.match.phase()==PracticePhase::open_play);
 assert(versus.prefix.find("0 0 2 2 ")!=std::string::npos);
 assert(practice_save_folder(save_dir,true,PracticeControllers::versus)==save_dir/"versus"/"series");
 assert(std::filesystem::remove(versus_path));
 assert(std::filesystem::remove(invalid_keeper_header));
 assert(std::filesystem::remove(marker));
 assert(std::filesystem::remove(interrupted_copy));
 assert(std::filesystem::remove(series_path));
 assert(std::filesystem::remove(saved_path));
 assert(std::filesystem::remove(branch_path));
 assert(std::filesystem::remove(save_dir));
 assert(std::filesystem::remove(temp));

 std::istringstream initial_input(pristine);
 const auto initial=replay_practice(initial_input,0);
 assert(!initial.ticks && initial.run.match.checkpoint()==PracticeMatch(5,2).checkpoint());
 std::istringstream selected_input(pristine);
 const auto selected=replay_practice(selected_input,5);
 assert(selected.ticks==5 && selected.run.match.phase()==PracticePhase::flight);
 assert(selected_input.peek()!=std::char_traits<char>::eof());

 std::istringstream observed_input(pristine);
 unsigned observations=0;
 const auto observed=replay_practice(observed_input,5,[&](std::uint64_t tick,const PracticeMatch& state) {
  assert(tick==observations++);
  if(tick==0)assert(state.phase()==PracticePhase::kickoff);
  if(tick==5)assert(state.phase()==PracticePhase::flight);
 });
 assert(observations==6 && observed.run.match.checkpoint()==selected.run.match.checkpoint());

 const auto expect_replay_error=[](const std::string& input,const std::string& expected,
                                   std::optional<std::uint64_t> at_tick=std::nullopt) {
  std::istringstream source(input);
  try { (void)replay_practice(source,at_tick); }
  catch(const std::runtime_error& error) {
   assert(std::string(error.what()).find(expected)!=std::string::npos);
   return;
  }
  throw std::runtime_error("Invalid practice replay accepted");
 };
 const auto header_end=pristine.find('\n')+1;
 const auto first_end=pristine.find('\n',header_end);
 auto changed=pristine;
 changed.replace(header_end,first_end-header_end,"0 0 "+recorded.checkpoint());
 expect_replay_error(changed,"diverged at tick 1");
 expect_replay_error(changed,"diverged at tick 1",1);
 expect_replay_error(pristine,"ends before tick",replay.ticks+1);
 expect_replay_error(pristine.substr(0,pristine.size()-1),"Incomplete practice replay row");
 expect_replay_error(pristine.substr(0,header_end)+std::string(600,'x')+"\n","Practice replay row too long at tick 1");
 for(const std::string& row:{"256 0 bogus\n","16 0 bogus\n","0 128 bogus\n","-1 0 bogus\n"})
  expect_replay_error(pristine.substr(0,header_end)+row,"Invalid practice replay buttons");
 expect_replay_error(pristine.substr(0,header_end)+"-4294967168 -4294967168 "+pristine.substr(header_end+8),
                     "Invalid practice replay buttons");
 expect_replay_error("CMJPRACTICE9 5 2\n","Invalid practice replay header");
 expect_replay_error("CMJPRACTICE10 5 1 1 0 99 1\n","Invalid practice replay header");
 expect_replay_error("CMJPRACTICE10 5 1 1 0 4 99\n","Invalid practice replay header");
 expect_replay_error("CMJPRACTICE10 5 1 0 0 4 1\n","Invalid practice replay header");
 expect_replay_error("CMJPRACTICE12 5 1 0 0 7 0\n","Invalid practice replay header");
 expect_replay_error("CMJPRACTICE12 5 1 0 0 7 0 2\n","Invalid practice replay header");
 expect_replay_error("CMJPRACTICE1 -4294967291 2\n","Invalid practice replay header");
}
