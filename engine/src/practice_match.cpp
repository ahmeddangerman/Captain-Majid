#include "captain/practice_match.hpp"
#include "captain/practice_capture.hpp"
#include "captain/rebirth_scenario.hpp"
#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace captain {
namespace {
constexpr unsigned right=1,left=2,down=4,up=8,back=64,confirm=128;
constexpr PracticePoint center{PracticeMatch::pitch_width/2,PracticeMatch::pitch_height/2};
constexpr int keeper_depth=4, shot_lane_spacing=9, keeper_reach=5;
constexpr int penalty_area_depth=14, penalty_area_half_height=12, penalty_spot=10;
constexpr unsigned penalty_flight_ticks=8;
constexpr std::string_view fixture_header_v1="CAPTAIN_FIXTURE1";
constexpr std::string_view fixture_header_v2="CAPTAIN_FIXTURE2";
constexpr std::string_view team_header="CAPTAIN_TEAM1";
constexpr std::string_view utf8_bom="\xef\xbb\xbf";

// The one-based position is recorded in replay headers. Keep existing entries in order.
const std::array<PracticeLineup,3> lineups{{
 {"Harbor","Summit",{{63,48},{42,22},{51,75},{98,48},{121,76},{111,24}}},
 {"Slate","River",{{56,44},{108,19},{36,68},{109,55},{124,22},{130,76}}},
 {"Quarry","Vale",{{54,50},{52,18},{112,70},{120,45},{135,16},{139,80}}}
}};

int distance_squared(PracticePoint a,PracticePoint b) {
 const auto dx=a.x-b.x,dy=a.y-b.y;
 return dx*dx+dy*dy;
}

bool shot_in_range(PracticePoint from,int goal_x) {
 return std::abs(goal_x-from.x)<=55 && std::abs(from.y-center.y)<=24;
}

bool in_penalty_area(PracticePoint point,int goal_x) {
 return std::abs(point.x-goal_x)<=penalty_area_depth && std::abs(point.y-center.y)<=penalty_area_half_height;
}

void move(PracticePoint& point,int dx,int dy) {
 point.x=std::clamp(point.x+dx,2,PracticeMatch::pitch_width-2);
 point.y=std::clamp(point.y+dy,2,PracticeMatch::pitch_height-2);
}

void approach(PracticePoint& point,PracticePoint target,int speed) {
 move(point,std::clamp(target.x-point.x,-speed,speed),std::clamp(target.y-point.y,-speed,speed));
}

PracticePoint player_step(ClientButtonSample buttons,int speed=PracticeOpenPlayRules::standard_dribble_speed) {
 const auto dx=speed*(int(bool(buttons.held&right))-int(bool(buttons.held&left)));
 const auto dy=speed*(int(bool(buttons.held&down))-int(bool(buttons.held&up)));
 return {dx,dy};
}

unsigned flight_ticks(PracticePoint from,PracticePoint to) {
 const auto distance=std::max(std::abs(to.x-from.x),std::abs(to.y-from.y));
 return static_cast<unsigned>(std::max(2,(distance+5)/6));
}

enum class ReplayLine { complete, end, incomplete, too_long, failed };

template<std::size_t Limit>
ReplayLine read_replay_line(std::istream& in,std::string& line) {
 std::array<char,Limit+2> buffer;
 in.getline(buffer.data(),static_cast<std::streamsize>(buffer.size()));
 const auto count=in.gcount();
 if(in.bad())return ReplayLine::failed;
 if(in.eof()) {
  if(count==0)return ReplayLine::end;
  if(count>static_cast<std::streamsize>(Limit))return ReplayLine::too_long;
  line.assign(buffer.data(),static_cast<std::size_t>(count));
  return ReplayLine::incomplete;
 }
 if(count>static_cast<std::streamsize>(Limit+1) ||
    (in.fail() && count==static_cast<std::streamsize>(Limit+1)))return ReplayLine::too_long;
 if(in.fail() || count==0)return ReplayLine::failed;
 line.assign(buffer.data(),static_cast<std::size_t>(count-1));
 return ReplayLine::complete;
}

bool read_replay_unsigned(std::istream& in,unsigned& value) {
 std::string token;
 if(!(in>>token))return false;
 const auto end=token.data()+token.size();
 const auto parsed=std::from_chars(token.data(),end,value);
 return parsed.ec==std::errc{} && parsed.ptr==end;
}

unsigned checked_half_ticks(unsigned half_seconds) {
 if(half_seconds<5 || half_seconds>600)throw std::invalid_argument("Practice requires 5 to 600 seconds per half");
 return half_seconds*PracticeMatch::ticks_per_second;
}

void validate_positions(const std::vector<PracticePoint>& formation) {
 for(const auto& point:formation)
  if(point.x<2 || point.x>PracticeMatch::pitch_width-2 || point.y<2 || point.y>PracticeMatch::pitch_height-2)
   throw std::invalid_argument("Practice fixture position is outside the pitch");
}

void validate_lineup(const PracticeLineup& lineup) {
 (void)decode_fixture_team_name(lineup.home_name);
 (void)decode_fixture_team_name(lineup.away_name);
 const auto players=lineup.formation.size();
 if(players%2 || players/2<PracticeMatch::minimum_players_per_team || players/2>PracticeMatch::maximum_players_per_team)
  throw std::invalid_argument("Practice fixtures require two equal teams of 3 to 11 players");
 validate_positions(lineup.formation);
}

std::string read_fixture_line(std::istream& input,std::string* prefix,bool allow_final_line=false) {
 std::string line;
 const auto status=read_replay_line<256>(input,line);
 if(status!=ReplayLine::complete && !(allow_final_line && status==ReplayLine::incomplete))
  throw std::invalid_argument("Missing, incomplete or oversized practice fixture line");
 if(prefix)prefix->append(line).push_back('\n');
 if(!line.empty() && line.back()=='\r')line.pop_back();
 return line;
}

unsigned read_roster(const std::string& header,std::string_view expected_magic,const char* error) {
 std::istringstream format(header);
 format.imbue(std::locale::classic());
 std::string magic,extra;
 unsigned roster=0;
 if(!(format>>magic) || magic!=expected_magic || !read_replay_unsigned(format,roster) ||
    roster<PracticeMatch::minimum_players_per_team || roster>PracticeMatch::maximum_players_per_team || format>>extra)
  throw std::invalid_argument(error);
 return roster;
}

std::vector<PracticePoint> read_positions(const std::string& line,unsigned count) {
 std::vector<PracticePoint> formation(count);
 std::istringstream positions(line);
 positions.imbue(std::locale::classic());
 for(auto& point:formation) {
  unsigned x=0,y=0;
  if(!read_replay_unsigned(positions,x) || !read_replay_unsigned(positions,y) ||
     x>static_cast<unsigned>(PracticeMatch::pitch_width) || y>static_cast<unsigned>(PracticeMatch::pitch_height))
   throw std::invalid_argument("Invalid practice fixture position");
  point={static_cast<int>(x),static_cast<int>(y)};
 }
 std::string extra;
 if(positions>>extra)throw std::invalid_argument("Practice fixture has extra player positions");
 return formation;
}

PracticeLineup read_fixture(std::istream& input,std::string* prefix,bool standalone) {
 auto header=read_fixture_line(input,prefix);
 if(standalone && header.compare(0,utf8_bom.size(),utf8_bom)==0)header.erase(0,utf8_bom.size());
 const auto roster=header==fixture_header_v1 ? PracticeMatch::minimum_players_per_team :
  read_roster(header,fixture_header_v2,"Invalid practice fixture header");
 PracticeLineup lineup{read_fixture_line(input,prefix),read_fixture_line(input,prefix),
                       read_positions(read_fixture_line(input,prefix,standalone),roster*2)};
 validate_lineup(lineup);
 return lineup;
}

void write_fixture(std::ostream& out,const PracticeLineup& fixture) {
 const auto roster=fixture.formation.size()/2;
 if(roster==PracticeMatch::minimum_players_per_team)out<<fixture_header_v1;
 else out<<fixture_header_v2<<' '<<std::to_string(roster);
 out<<'\n'<<fixture.home_name<<'\n'<<fixture.away_name<<'\n';
 for(std::size_t i=0;i<fixture.formation.size();++i) {
  if(i)out<<' ';
  const auto point=fixture.formation[i];
  out<<std::to_string(point.x)<<' '<<std::to_string(point.y);
 }
 out<<'\n';
}
}

namespace {
std::wstring decode_printable_text(std::string_view utf8,unsigned maximum_length,const char* message) {
 if(utf8.empty() || utf8.size()>4*maximum_length || utf8.front()==' ' || utf8.back()==' ')
  throw std::invalid_argument(message);
 std::wstring result;
 unsigned characters=0;
 bool has_visible_text=false;
 for(std::size_t i=0;i<utf8.size();++i) {
  const auto lead=static_cast<unsigned char>(utf8[i]);
  std::uint32_t scalar=lead;
  unsigned continuation_bytes=0;
  if(lead>=0xc2 && lead<=0xdf) {
   scalar=lead&0x1f;
   continuation_bytes=1;
  } else if(lead>=0xe0 && lead<=0xef) {
   scalar=lead&0x0f;
   continuation_bytes=2;
  } else if(lead>=0xf0 && lead<=0xf4) {
   scalar=lead&0x07;
   continuation_bytes=3;
  } else if(lead>=0x80)throw std::invalid_argument(message);
  if(continuation_bytes>=utf8.size()-i)throw std::invalid_argument(message);
  for(unsigned continuation=0;continuation<continuation_bytes;++continuation) {
   const auto byte=static_cast<unsigned char>(utf8[++i]);
   if((byte&0xc0)!=0x80)throw std::invalid_argument(message);
   scalar=(scalar<<6)|(byte&0x3f);
  }
  constexpr std::array minimum{0u,0x80u,0x800u,0x10000u};
  const bool directional_mark=scalar==0x061c || scalar==0x200e || scalar==0x200f ||
   (scalar>=0x202a && scalar<=0x202e) || (scalar>=0x2066 && scalar<=0x2069);
  if(scalar<minimum[continuation_bytes] || scalar>0x10ffff || (scalar>=0xd800 && scalar<=0xdfff) ||
     scalar<0x20 || (scalar>=0x7f && scalar<=0x9f) || scalar==0x2028 || scalar==0x2029 || directional_mark ||
     ++characters>maximum_length)
   throw std::invalid_argument(message);
  const bool blank=scalar==0x20 || scalar==0xa0 || scalar==0xad || scalar==0x1680 ||
   (scalar>=0x2000 && scalar<=0x200d) || scalar==0x202f || scalar==0x205f || scalar==0x2060 ||
   scalar==0x3000 || scalar==0xfeff;
  if(!blank)has_visible_text=true;
  if constexpr(sizeof(wchar_t)==2) {
   if(scalar>0xffff) {
    scalar-=0x10000;
    result.push_back(static_cast<wchar_t>(0xd800+(scalar>>10)));
    result.push_back(static_cast<wchar_t>(0xdc00+(scalar&0x3ff)));
    continue;
   }
  }
  result.push_back(static_cast<wchar_t>(scalar));
 }
 if(!has_visible_text)throw std::invalid_argument(message);
 return result;
}
}

std::wstring decode_fixture_team_name(std::string_view utf8) {
 return decode_printable_text(utf8,24,"Practice fixture names require 1 to 24 printable UTF-8 characters");
}

std::wstring decode_rebirth_description(std::string_view utf8) {
 return decode_printable_text(utf8,120,"Rebirth objective text requires 1 to 120 printable UTF-8 characters");
}

PracticeLineup load_practice_lineup(std::istream& input) {
 auto lineup=read_fixture(input,nullptr,true);
 if(input.peek()!=std::char_traits<char>::eof() || input.bad())
  throw std::invalid_argument("Unexpected data after practice fixture");
 return lineup;
}

PracticeTeam load_practice_team(std::istream& input) {
 auto header=read_fixture_line(input,nullptr);
 if(header.compare(0,utf8_bom.size(),utf8_bom)==0)header.erase(0,utf8_bom.size());
 const auto roster=read_roster(header,team_header,"Invalid practice team header");
 PracticeTeam team{read_fixture_line(input,nullptr),read_positions(read_fixture_line(input,nullptr,true),roster)};
 (void)decode_fixture_team_name(team.name);
 validate_positions(team.formation);
 if(input.peek()!=std::char_traits<char>::eof() || input.bad())
  throw std::invalid_argument("Unexpected data after practice team");
 return team;
}

PracticeMatch::PracticeMatch(unsigned half_seconds,unsigned lineup,PracticeRules rules,PracticeControllers controllers,
                             PracticePassOrder pass_order)
 : half_ticks_(checked_half_ticks(half_seconds)),lineup_(lineup),rules_(rules),controllers_(controllers),pass_order_(pass_order) {
 if(lineup<1 || lineup>lineup_count())throw std::invalid_argument("Practice lineup number is out of range");
 restart();
}

PracticeMatch::PracticeMatch(unsigned half_seconds,PracticeLineup lineup,PracticeRules rules,PracticeControllers controllers,
                             PracticePassOrder pass_order)
 : half_ticks_(checked_half_ticks(half_seconds)),lineup_(0),rules_(rules),controllers_(controllers),pass_order_(pass_order) {
 validate_lineup(lineup);
 custom_lineup_=std::make_shared<const PracticeLineup>(std::move(lineup));
 restart();
}

unsigned PracticeMatch::lineup_count() {
 return static_cast<unsigned>(lineups.size());
}

const PracticeLineup& PracticeMatch::lineup_data(unsigned lineup) {
 if(lineup<1 || lineup>lineup_count())throw std::invalid_argument("Practice lineup number is out of range");
 return lineups[lineup-1];
}

void PracticeMatch::restart() {
 half_=1;
 ticks_left_=half_ticks_;
 score_.fill(0);
 notice_=PracticeNotice::none;
 set_kickoff(0);
}

void PracticeMatch::set_kickoff(unsigned team) {
 players_=lineup_data().formation;
 if(has_goalkeepers()) {
  players_[keeper(0)]={keeper_depth,center.y};
  players_[keeper(1)]={pitch_width-keeper_depth,center.y};
 }
 kickoff_player_=team*players_per_team();
 players_[kickoff_player_]=center;
 defender_=local_versus() ? nearest_player(1-team,center,!has_goalkeepers()) : 0;
 owner_=kickoff_player_;
 possession_ticks_=0;
 shot_lane_=0;
 flight_.reset();
 phase_=PracticePhase::kickoff;
}

void PracticeMatch::set_outlet_restart(PracticePhase phase,unsigned team,PracticePoint point) {
 const auto taker=nearest_player(team,point,false);
 players_[taker]=point;
 move(players_[taker],0,0);
 give_ball(taker);
 pass_recipient_=nearest_player(team,point,false,taker);
 phase_=phase;
}

void PracticeMatch::set_penalty(unsigned team,PracticePoint contact) {
 const auto taker=is_keeper(owner_) ? nearest_player(team,contact,false) : owner_;
 players_[taker]={team==0 ? pitch_width-penalty_spot : penalty_spot,center.y};
 give_ball(taker);
 shot_lane_=0;
 phase_=PracticePhase::penalty_kick;
}

PracticePlayEvent PracticeMatch::award_goal(unsigned team,unsigned player) {
 ++score_[team];
 notice_=PracticeNotice::goal;
 set_kickoff(1-team);
 return {PracticePlayEventKind::goal,player,{},team==0};
}

PracticePlayEvent PracticeMatch::ball_crossed_boundary(PracticePoint point,unsigned player) {
 const auto team=is_home_player(player) ? 0u : 1u;
 notice_=PracticeNotice::out;
 if(point.y<=0 || point.y>=pitch_height) {
  set_outlet_restart(PracticePhase::throw_in,1-team,point);
 } else {
  const auto goal_team=point.x<=0 ? 0u : 1u;
  if(std::abs(point.y-center.y)<=12)return award_goal(1-goal_team,player);
  if(team!=goal_team)set_goal_kick(goal_team);
  else set_outlet_restart(PracticePhase::corner_kick,1-goal_team,{point.x,point.y<center.y ? 0 : pitch_height});
 }
 return {PracticePlayEventKind::ball_out,player,{},team==0};
}

bool PracticeMatch::tackle_from_behind(unsigned defender) const {
 if(rules_<PracticeRules::team_set_pieces)return false;
 const auto point=players_[owner_],challenger=players_[defender];
 const auto rear_distance=is_home_player(owner_) ? point.x-challenger.x : challenger.x-point.x;
 return rear_distance>=3 && std::abs(point.y-challenger.y)<=3;
}

PracticePlayEvent PracticeMatch::finish_tackle(unsigned defender) {
 const auto player=owner_;
 if(tackle_from_behind(defender)) {
  notice_=PracticeNotice::foul;
  const unsigned team=is_home_player(player) ? 0 : 1;
  const auto point=players_[player];
  const auto goal_x=team==0 ? pitch_width : 0;
  if(rules_>=PracticeRules::team_penalties && in_penalty_area(point,goal_x))set_penalty(team,point);
  else set_outlet_restart(PracticePhase::free_kick,team,point);
  return {PracticePlayEventKind::foul,defender,player,is_home_player(defender)};
 }
 if(uses_team_movement()) {
  const auto point=players_[player];
  constexpr int deflection_range=6;
  if(point.y<=deflection_range || point.y>=pitch_height-deflection_range)
   return ball_crossed_boundary({point.x,point.y<center.y ? 0 : pitch_height},defender);
 }
 notice_=PracticeNotice::tackle;
 give_ball(defender);
 return {PracticePlayEventKind::tackle,defender,player,is_home_player(defender)};
}

std::optional<PracticePlayEvent> PracticeMatch::claim_dribble() {
 if(rules_<PracticeRules::team_keeper_play)return std::nullopt;
 const auto player=owner_;
 const unsigned defending_team=is_home_player(player) ? 1 : 0;
 const auto goalie=keeper(defending_team);
 const auto goal_x=defending_team==0 ? 0 : pitch_width;
 const auto ball=players_[player],keeper_position=players_[goalie];
 if(!in_penalty_area(ball,goal_x) || !in_penalty_area(keeper_position,goal_x) ||
    distance_squared(ball,keeper_position)>keeper_reach*keeper_reach)return std::nullopt;
 notice_=PracticeNotice::keeper_claim;
 give_ball(goalie);
 return PracticePlayEvent{PracticePlayEventKind::keeper_claim,goalie,player,defending_team==0};
}

void PracticeMatch::set_goal_kick(unsigned team) {
 const auto recipient=keeper(team);
 players_[recipient]={team==0 ? keeper_depth : pitch_width-keeper_depth,center.y};
 give_ball(recipient);
 phase_=PracticePhase::goal_kick;
}

void PracticeMatch::give_ball(unsigned recipient) {
 owner_=recipient;
 possession_ticks_=0;
 flight_.reset();
 phase_=PracticePhase::open_play;
 const unsigned team=is_home_player(recipient) ? 0 : 1;
 if(team || local_versus())defender_=nearest_player(1-team,players_[recipient],!has_goalkeepers());
}

unsigned PracticeMatch::nearest_player(unsigned team,PracticePoint point,bool include_keeper,
                                       std::optional<unsigned> exclude) const {
 const auto first=team*players_per_team();
 const auto end=first+players_per_team()-(include_keeper ? 0 : 1);
 unsigned nearest=exclude==first ? first+1 : first;
 for(unsigned id=nearest+1;id<end;++id)
  if(exclude!=id && distance_squared(players_[id],point)<distance_squared(players_[nearest],point))nearest=id;
 return nearest;
}

unsigned PracticeOpenPlayRules::opponent_press_interval() const {
 switch(difficulty) {
 case PracticeDifficulty::original:return 3;
 case PracticeDifficulty::story:return 6;
 case PracticeDifficulty::hard:return 2;
 }
 throw std::invalid_argument("Invalid practice difficulty");
}

PracticeTickEvents PracticeMatch::tick(ClientButtonSample home,ClientButtonSample away) {
 return tick(home,away,{});
}

PracticeTickEvents PracticeMatch::tick(ClientButtonSample home,ClientButtonSample away,const PracticeOpenPlayRules& open_play_rules) {
 const auto buttons=local_versus() && !is_home_player(owner_) ? away : home;
 const auto menu_confirmed=(home.pressed&confirm) || (local_versus() && (away.pressed&confirm));
 switch(phase_) {
 case PracticePhase::kickoff:
  if(buttons.pressed&confirm) { notice_=PracticeNotice::none;phase_=PracticePhase::open_play; }
  break;
 case PracticePhase::goal_kick:
  if(buttons.pressed&confirm)
   start_pass(nearest_player(is_home_player(owner_) ? 0 : 1,players_[owner_],false));
  break;
 case PracticePhase::throw_in:
 case PracticePhase::corner_kick:
 case PracticePhase::free_kick:
  if(buttons.pressed&confirm)start_pass(pass_recipient_);
  else if((local_versus() || is_home_player(owner_)) && (buttons.pressed&15u))
   cycle_pass_recipient((buttons.pressed&(left|up))!=0);
  break;
 case PracticePhase::halftime:
  if(menu_confirmed) {
   half_=2;ticks_left_=half_ticks_;notice_=PracticeNotice::none;set_kickoff(1);
   return {{},PracticeBoundaryEvent::second_half_ready};
  }
  break;
 case PracticePhase::full_time:
  if(menu_confirmed) {
   restart();
   return {{},PracticeBoundaryEvent::rematch};
  }
  break;
 case PracticePhase::action_menu:
  if(buttons.pressed&back)phase_=PracticePhase::open_play;
  else if(buttons.pressed&confirm) {
   if(shoot_selected_) {
    if(!has_goalkeepers())return {start_shot(),{}};
    shot_lane_=0;
    phase_=PracticePhase::shot_target;
   }
   else {
    const auto first=is_home_player(owner_) ? 0u : players_per_team();
    pass_recipient_=owner_==first ? first+1 : first;
    phase_=PracticePhase::pass_target;
   }
  } else if(buttons.pressed&(left|up))shoot_selected_=false;
  else if(buttons.pressed&(right|down))shoot_selected_=true;
  break;
 case PracticePhase::pass_target:
  if(buttons.pressed&back)phase_=PracticePhase::action_menu;
  else if(buttons.pressed&confirm)start_pass(pass_recipient_);
  else if(buttons.pressed&15u)
   cycle_pass_recipient(pass_order_==PracticePassOrder::bidirectional && (buttons.pressed&(left|up)));
  break;
 case PracticePhase::shot_target:
 case PracticePhase::penalty_kick:
  if(phase_==PracticePhase::shot_target && (buttons.pressed&back))phase_=PracticePhase::action_menu;
  else if(buttons.pressed&confirm)return {start_shot(),{}};
  else if(local_versus() || is_home_player(owner_)) {
   if(buttons.pressed&up)shot_lane_=std::max(-1,shot_lane_-1);
   else if(buttons.pressed&down)shot_lane_=std::min(1,shot_lane_+1);
  }
  break;
 case PracticePhase::flight: {
  const bool shot=flight_->shot;
  if(defending_shot()) {
   const bool home_attack=is_home_player(owner_);
   auto& goalie=players_[keeper(home_attack ? 1 : 0)];
   const auto keeper_buttons=home_attack ? away : home;
   goalie.y=std::clamp(goalie.y+player_step(keeper_buttons).y,center.y-shot_lane_spacing,center.y+shot_lane_spacing);
  }
  const auto play=advance_flight();
  PracticeTickEvents events{play,spend_tick()};
  if(play && play->kind==PracticePlayEventKind::pass_completed)
   events.pass_outcome=PassOutcome{PassOutcomeKind::received,player_number(*play->target),play->home_team};
  else if(!shot && play && play->kind==PracticePlayEventKind::interception)
   events.pass_outcome=PassOutcome{PassOutcomeKind::intercepted,player_number(play->player),play->home_team};
  return events;
 }
 case PracticePhase::open_play:return local_versus() ? open_versus(home,away) : open_play(home,open_play_rules);
 }
 return {};
}

bool PracticeMatch::can_tackle() const {
 return phase_==PracticePhase::open_play && (local_versus() || !is_home_player(owner_)) &&
        distance_squared(players_[defender_],players_[owner_])<=100;
}

bool PracticeMatch::tackle_would_foul() const {
 return can_tackle() && tackle_from_behind(defender_);
}

bool PracticeMatch::in_shot_range() const {
 const auto goal=is_home_player(owner_) ? pitch_width : 0;
 return (local_versus() || is_home_player(owner_)) && shot_in_range(players_[owner_],goal);
}

void PracticeMatch::adjust_off_ball_positions(unsigned controlled,unsigned pressing) {
 const auto& formation=lineup_data().formation;
 const auto ball=players_[owner_];
 const int advance=is_home_player(owner_) ? 8 : -8;
 const auto shift_x=(ball.x-center.x)/4+advance,shift_y=(ball.y-center.y)/4;
 for(unsigned player=0;player<players_.size();++player) {
  if(player==controlled || player==pressing || is_keeper(player))continue;
  const auto anchor=formation[player];
  approach(players_[player],{anchor.x+shift_x,anchor.y+shift_y},1);
 }
}

std::optional<unsigned> PracticeMatch::choose_opponent_pass() const {
 const auto ball=players_[owner_];
 const auto pressure=nearest_player(0,ball,false);
 constexpr int pressure_range=18, outlet_range=68, minimum_progress=4;
 if(distance_squared(players_[pressure],ball)>pressure_range*pressure_range)return std::nullopt;
 std::optional<unsigned> best;
 int most_progress=minimum_progress;
 int shortest_distance=outlet_range*outlet_range+1;
 for(unsigned teammate=players_per_team();teammate<keeper(1);++teammate) {
  const auto target=players_[teammate];
  const auto progress=ball.x-target.x;
  const auto distance=distance_squared(ball,target);
  if(progress<most_progress || (progress==most_progress && distance>=shortest_distance) ||
     distance>outlet_range*outlet_range)continue;
  if(pass_interceptor(pass_flight(teammate)))continue;
  most_progress=progress;
  shortest_distance=distance;
  best=teammate;
 }
 return best;
}

PracticeTickEvents PracticeMatch::open_play(ClientButtonSample buttons,const PracticeOpenPlayRules& rules) {
 const bool home_possession=is_home_player(owner_);
 if(home_possession && (buttons.pressed&back)) {
  shoot_selected_=false;
  phase_=PracticePhase::action_menu;
  return {};
 }
 if(!home_possession && (buttons.pressed&confirm))defender_=(defender_+1)%players_per_team();
 const unsigned player=controlled_player();
 const auto [dx,dy]=player_step(buttons,home_possession ? rules.dribble_speed : PracticeOpenPlayRules::standard_dribble_speed);
 if(uses_out_of_play_restarts() && home_possession) {
  const PracticePoint next{players_[player].x+dx,players_[player].y+dy};
  if(next.x<=0 || next.y<=0 || next.x>=pitch_width || next.y>=pitch_height)
   return {ball_crossed_boundary(next,player),spend_tick()};
 }
 move(players_[player],dx,dy);
 ++possession_ticks_;
 const bool adjust_team=uses_team_movement() && possession_ticks_%4==0;
 std::optional<PracticePlayEvent> play;
 if(home_possession) {
  if(auto claim=claim_dribble())return {claim,spend_tick()};
  const auto defender=nearest_player(1,players_[owner_],!has_goalkeepers());
  if(adjust_team)adjust_off_ball_positions(player,defender);
  if(possession_ticks_%rules.opponent_press_interval()==0)approach(players_[defender],players_[owner_],1);
  if(possession_ticks_>12 && distance_squared(players_[defender],players_[owner_])<=16)
   play=finish_tackle(defender);
 } else if((buttons.pressed&back) && can_tackle()) {
  play=finish_tackle(defender_);
 } else {
  approach(players_[owner_],{2,center.y},1);
  if(auto claim=claim_dribble())return {claim,spend_tick()};
  if(adjust_team)adjust_off_ball_positions(player,owner_);
  if(players_[owner_].x<=52 && possession_ticks_>=18)play=start_shot();
  else if(rules_>=PracticeRules::team_tactics) {
   if(possession_ticks_%8==0) {
    if(const auto recipient=choose_opponent_pass())start_pass(*recipient);
   }
  } else if(possession_ticks_%45==0) {
   const auto field_size=players_per_team();
   const auto recipient=field_size+(owner_-field_size+1)%field_size;
   if(players_[recipient].x<players_[owner_].x)start_pass(recipient);
  }
 }
 return {play,spend_tick()};
}

PracticeTickEvents PracticeMatch::open_versus(ClientButtonSample home,ClientButtonSample away) {
 const bool home_attack=is_home_player(owner_);
 const auto attack=home_attack ? home : away;
 const auto defense=home_attack ? away : home;
 if(attack.pressed&back) {
  if((defense.pressed&back) && can_tackle())return {finish_tackle(defender_),spend_tick()};
  shoot_selected_=false;
  phase_=PracticePhase::action_menu;
  return {};
 }
 if(defense.pressed&confirm) {
  const auto size=players_per_team();
  const auto first=home_attack ? size : 0;
  defender_=first+(defender_-first+1)%size;
 }
 const auto defender_step=player_step(defense);
 move(players_[defender_],defender_step.x,defender_step.y);
 const auto carrier_step=player_step(attack);
 const auto point=players_[owner_];
 const auto player=owner_;
 const PracticePoint next{point.x+carrier_step.x,point.y+carrier_step.y};
 if(uses_out_of_play_restarts() &&
    (next.x<=0 || next.y<=0 || next.x>=pitch_width || next.y>=pitch_height))
  return {ball_crossed_boundary(next,player),spend_tick()};
 move(players_[player],carrier_step.x,carrier_step.y);
 ++possession_ticks_;
 if(auto claim=claim_dribble())return {claim,spend_tick()};
 if((defense.pressed&back) && can_tackle())return {finish_tackle(defender_),spend_tick()};
 if(uses_team_movement() && possession_ticks_%4==0)adjust_off_ball_positions(player,defender_);
 return {{},spend_tick()};
}

void PracticeMatch::cycle_pass_recipient(bool backwards) {
 const auto size=players_per_team();
 const auto first=owner_-owner_%size;
 const auto step=backwards ? size-1 : 1;
 do {pass_recipient_=first+(pass_recipient_-first+step)%size;} while(pass_recipient_==owner_);
}

PracticeMatch::Flight PracticeMatch::pass_flight(unsigned recipient) const {
 const auto from=players_[owner_],to=players_[recipient];
 return {from,to,flight_ticks(from,to),0,recipient,false,
         choosing_pass() && phase_!=PracticePhase::pass_target};
}

std::optional<unsigned> PracticeMatch::flight_interceptor(PracticePoint point,bool shot) const {
 const auto defender=nearest_player(is_home_player(owner_) ? 1 : 0,point,!(shot && has_goalkeepers()));
 if(distance_squared(players_[defender],point)<=36)return defender;
 return std::nullopt;
}

bool PracticeMatch::choosing_pass() const {
 return phase_==PracticePhase::pass_target || phase_==PracticePhase::throw_in ||
        phase_==PracticePhase::corner_kick || phase_==PracticePhase::free_kick;
}

bool PracticeMatch::aiming_shot() const {
 return phase_==PracticePhase::shot_target ||
        (phase_==PracticePhase::penalty_kick && (local_versus() || is_home_player(owner_)));
}

unsigned PracticeMatch::controlled_player() const {
 if(defending_shot())return keeper(is_home_player(owner_) ? 1 : 0);
 return local_versus() || is_home_player(owner_) ? owner_ : defender_;
}

bool PracticeMatch::player_is_controlled(unsigned player) const {
 return player==controlled_player() || (local_versus() && phase_==PracticePhase::open_play && player==defender_);
}

std::optional<unsigned> PracticeMatch::pass_target_blocker() const {
 if(!choosing_pass())return std::nullopt;
 return pass_interceptor(pass_flight(pass_recipient_));
}

std::optional<unsigned> PracticeMatch::pass_interceptor(const Flight& pass) const {
 for(unsigned step=pass.restart ? 2u : 1u;step<=pass.ticks;++step) {
  if(const auto defender=flight_interceptor(pass.position_at(step)))return defender;
 }
 return std::nullopt;
}

void PracticeMatch::start_pass(unsigned recipient) {
 flight_=pass_flight(recipient);
 notice_=PracticeNotice::none;
 phase_=PracticePhase::flight;
}

PracticePlayEvent PracticeMatch::start_shot() {
 const auto from=players_[owner_];
 const bool home_attack=is_home_player(owner_);
 if(has_goalkeepers()) {
  if(!home_attack && !local_versus())shot_lane_=static_cast<int>((player_number(owner_)-1+half_)%3)-1;
  players_[keeper(home_attack ? 1 : 0)]={home_attack ? pitch_width-keeper_depth : keeper_depth,
   home_attack && !local_versus() ? center.y+std::clamp((from.y-center.y)/3,-4,4) : center.y};
 }
 const auto goal=shot_target();
 const bool penalty=phase_==PracticePhase::penalty_kick;
 const auto duration=penalty ? penalty_flight_ticks : flight_ticks(from,goal);
 flight_=Flight{from,goal,duration,0,0,true,false,penalty};
 notice_=PracticeNotice::none;
 phase_=PracticePhase::flight;
 return {PracticePlayEventKind::shot_attempted,owner_,{},home_attack};
}

PracticePoint PracticeMatch::shot_target() const {
 if(flight_ && flight_->shot)return flight_->to;
 const auto from=players_[owner_];
 const auto goal_x=is_home_player(owner_) ? pitch_width : 0;
 if(has_goalkeepers() && !shot_in_range(from,goal_x)) {
  const bool upper=shot_lane_<0 || (shot_lane_==0 && from.y<center.y);
  return {goal_x,center.y+(upper ? -18 : 18)};
 }
 return {goal_x,center.y+shot_lane_*shot_lane_spacing};
}

bool PracticeMatch::defending_shot() const {
 return has_goalkeepers() && flight_ && flight_->shot && (local_versus() || !is_home_player(owner_));
}

PracticePoint PracticeMatch::Flight::position_at(unsigned step) const {
 const auto interpolate=[step,this](int from,int to){ return from+(to-from)*int(step)/int(ticks); };
 return {interpolate(from.x,to.x),interpolate(from.y,to.y)};
}

PracticePoint PracticeMatch::ball() const {
 return flight_ ? flight_->position_at(flight_->elapsed) : players_[owner_];
}

std::optional<PracticePlayEvent> PracticeMatch::advance_flight() {
 auto& f=*flight_;
 ++f.elapsed;
 const auto player=owner_;
 const bool home_attack=is_home_player(player);
 const unsigned attacking_team=home_attack ? 0 : 1;
 const auto point=ball();
 const bool protected_kick=f.penalty || (f.restart && f.elapsed==1);
 if(const auto defender=protected_kick ? std::nullopt : flight_interceptor(point,f.shot)) {
  notice_=PracticeNotice::interception;
  give_ball(*defender);
  return PracticePlayEvent{PracticePlayEventKind::interception,*defender,player,is_home_player(*defender)};
 }
 if(f.elapsed<f.ticks)return std::nullopt;
 if(!f.shot) {
  const auto recipient=f.recipient;
  give_ball(recipient);
  return PracticePlayEvent{PracticePlayEventKind::pass_completed,player,recipient,home_attack};
 }
 if(!shot_in_range(f.from,f.to.x)) {
  notice_=PracticeNotice::miss;
  if(has_goalkeepers())set_goal_kick(1-attacking_team);
  else give_ball(nearest_player(1-attacking_team,point));
  return PracticePlayEvent{PracticePlayEventKind::shot_missed,player,{},home_attack};
 }
 if(has_goalkeepers()) {
  const auto goalie=keeper(1-attacking_team);
  const auto distance=std::abs(players_[goalie].y-point.y);
  if(distance<=keeper_reach) {
   if(uses_out_of_play_restarts() && distance>3) {
    notice_=PracticeNotice::parry;
    set_outlet_restart(PracticePhase::corner_kick,attacking_team,{point.x,point.y<center.y ? 0 : pitch_height});
    return PracticePlayEvent{PracticePlayEventKind::keeper_parry,goalie,player,!home_attack};
   }
   notice_=PracticeNotice::save;
   give_ball(goalie);
   return PracticePlayEvent{PracticePlayEventKind::keeper_save,goalie,player,!home_attack};
  }
 }
 return award_goal(attacking_team,player);
}

std::optional<PracticeBoundaryEvent> PracticeMatch::spend_tick() {
 if(--ticks_left_)return std::nullopt;
 flight_.reset();
 phase_=half_==1 ? PracticePhase::halftime : PracticePhase::full_time;
 return half_==1 ? PracticeBoundaryEvent::halftime : PracticeBoundaryEvent::full_time;
}

bool PracticeMatch::confirms_result(ClientButtonSample home) const {
 return phase_==PracticePhase::full_time && (home.pressed&confirm);
}

std::optional<PracticeResult> PracticeMatch::result() const {
 if(phase_!=PracticePhase::full_time)return std::nullopt;
 if(score_[0]==score_[1])return PracticeResult::draw;
 return score_[0]>score_[1] ? PracticeResult::home_win : PracticeResult::away_win;
}

std::string PracticeMatch::checkpoint() const {
 std::ostringstream out;
 out.imbue(std::locale::classic());
 out<<int(phase_)<<' '<<int(notice_)<<' '<<half_<<' '<<ticks_left_<<' '
    <<score_[0]<<' '<<score_[1]<<' '<<owner_<<' '<<defender_<<' '<<kickoff_player_<<' '
    <<pass_recipient_<<' '<<shoot_selected_<<' '<<possession_ticks_;
 for(const auto point:players_)out<<' '<<point.x<<' '<<point.y;
 if(flight_) {
  const auto& f=*flight_;
  out<<" 1 "<<f.from.x<<' '<<f.from.y<<' '<<f.to.x<<' '<<f.to.y<<' '
     <<f.ticks<<' '<<f.elapsed<<' '<<f.recipient<<' '<<f.shot;
  if(uses_out_of_play_restarts())out<<' '<<f.restart;
  if(rules_>=PracticeRules::team_penalties)out<<' '<<f.penalty;
 } else out<<" 0";
 if(has_goalkeepers())out<<' '<<shot_lane_;
 return out.str();
}

void write_practice_replay_header(std::ostream& out,const PracticeRun& run) {
 if(run.rebirth) {
  std::ostringstream body;
  write_rebirth_scenario(body,*run.rebirth);
  const auto scenario=body.str();
  const auto lines=std::count(scenario.begin(),scenario.end(),'\n');
  if(!run.match.lineup())out<<"CMJPRACTICE15 "<<std::to_string(lines)<<'\n';
  else if(lines==8)out<<"CMJPRACTICE13\n";
  else out<<"CMJPRACTICE14 "<<std::to_string(lines)<<'\n';
  out<<scenario;
  if(!run.match.lineup())write_fixture(out,run.match.lineup_data());
  if(!out)throw std::runtime_error("Cannot write Rebirth replay header");
  return;
 }
 const auto& match=run.match;
 const bool bidirectional=match.pass_order()==PracticePassOrder::bidirectional;
 const bool explicit_rules=bidirectional || match.local_versus() || match.rules()>=PracticeRules::team_set_pieces ||
                           (run.challenge && run.challenge->type()!=PracticeChallengeType::passes);
 if(match.has_goalkeepers() || explicit_rules) {
  constexpr std::array headers{"CMJPRACTICE6 ","CMJPRACTICE7 ","CMJPRACTICE8 ","CMJPRACTICE9 "};
  if(bidirectional)out<<"CMJPRACTICE12 ";
  else if(match.local_versus())out<<"CMJPRACTICE11 ";
  else if(explicit_rules)out<<"CMJPRACTICE10 ";
  else out<<headers.at(static_cast<unsigned>(match.rules())-1);
  out
     <<std::to_string(match.half_seconds())<<' '<<std::to_string(match.lineup())<<' '
     <<std::to_string(run.challenge ? run.challenge->target() : 0)<<' '
     <<std::to_string(run.series ? run.series->count() : 0);
  if(explicit_rules)out<<' '<<std::to_string(static_cast<unsigned>(match.rules()))<<' '
                        <<std::to_string(run.challenge ? static_cast<unsigned>(run.challenge->type()) : 0);
  if(bidirectional)out<<' '<<std::to_string(static_cast<unsigned>(match.controllers()));
  out<<'\n';
  if(run.series && run.series->schedule)
   for(const auto& fixture:*run.series->schedule)write_fixture(out,fixture);
 } else if(run.series && run.series->schedule) {
  out<<"CMJPRACTICE5 "<<std::to_string(match.half_seconds())<<' '
     <<std::to_string(run.challenge ? run.challenge->target() : 0)<<' '
     <<std::to_string(run.series->count())<<'\n';
  for(const auto& fixture:*run.series->schedule)write_fixture(out,fixture);
 } else if(run.series) {
  out<<"CMJPRACTICE4 "<<std::to_string(match.half_seconds())<<' '
     <<std::to_string(run.challenge ? run.challenge->target() : 0)<<'\n';
 } else if(run.challenge) {
  out<<"CMJPRACTICE3 "<<std::to_string(match.half_seconds())<<' '<<std::to_string(match.lineup())<<' '
     <<std::to_string(run.challenge->target())<<'\n';
 } else if(match.lineup()) {
  out<<"CMJPRACTICE1 "<<std::to_string(match.half_seconds())<<' '<<std::to_string(match.lineup())<<'\n';
 } else {
  out<<"CMJPRACTICE2 "<<std::to_string(match.half_seconds())<<'\n';
 }
 if(!run.series && !match.lineup())write_fixture(out,match.lineup_data());
 if(!out)throw std::runtime_error("Cannot write practice replay header");
}

void write_practice_replay_tick(std::ostream& out,ClientButtonSample home,const PracticeRun& run,ClientButtonSample away) {
 out<<std::to_string(home.held)<<' '<<std::to_string(home.pressed)<<' ';
 if(run.match.local_versus())out<<std::to_string(away.held)<<' '<<std::to_string(away.pressed)<<' ';
 out<<run.checkpoint()<<'\n';
 if(!out)throw std::runtime_error("Cannot write practice replay tick");
}

namespace {
PracticeRun read_replay_start(std::istream& in,std::string* prefix) {
 std::string line,magic,extra;
 unsigned seconds=0,lineup=0,target=0,count=0,rule_id=0,challenge_type=0,controller_id=0;
 if(read_replay_line<64>(in,line)!=ReplayLine::complete)
  throw std::runtime_error("Invalid practice replay header");
 if(prefix)prefix->append(line).push_back('\n');
 if(!line.empty() && line.back()=='\r')line.pop_back();
 constexpr std::string_view counted_scenario="CMJPRACTICE14 ";
 constexpr std::string_view custom_scenario="CMJPRACTICE15 ";
 const bool custom_rebirth=line.rfind(custom_scenario,0)==0;
 if(line=="CMJPRACTICE13" || line=="CMJPRACTICE14" || line.rfind(counted_scenario,0)==0 || custom_rebirth) {
  unsigned scenario_lines=line=="CMJPRACTICE13" ? 8u : 9u;
  if(custom_rebirth || line.rfind(counted_scenario,0)==0) {
   std::istringstream count(line.substr(counted_scenario.size()));
   if(!read_replay_unsigned(count,scenario_lines) || scenario_lines<8 || scenario_lines>32 || count>>extra)
    throw std::runtime_error("Invalid Rebirth replay field count");
  }
  std::string scenario;
  for(unsigned row=0;row<scenario_lines;++row) {
   if(read_replay_line<512>(in,line)!=ReplayLine::complete)throw std::runtime_error("Invalid embedded Rebirth scenario");
   scenario.append(line).push_back('\n');
  }
  if(prefix)prefix->append(scenario);
  std::optional<PracticeLineup> fixture;
  if(custom_rebirth)fixture=read_fixture(in,prefix,false);
  std::istringstream fields(scenario);
  return start_rebirth(fields,std::move(fixture));
 }
 std::istringstream header(line);
 header.imbue(std::locale::classic());
 if(!(header>>magic) || (magic!="CMJPRACTICE1" && magic!="CMJPRACTICE2" && magic!="CMJPRACTICE3" &&
                         magic!="CMJPRACTICE4" && magic!="CMJPRACTICE5" && magic!="CMJPRACTICE6" &&
                         magic!="CMJPRACTICE7" && magic!="CMJPRACTICE8" && magic!="CMJPRACTICE9" &&
                         magic!="CMJPRACTICE10" && magic!="CMJPRACTICE11" && magic!="CMJPRACTICE12") ||
    !read_replay_unsigned(header,seconds) || seconds<5 || seconds>600)
  throw std::runtime_error("Invalid practice replay header");
 const bool original_header=magic=="CMJPRACTICE1";
 const bool challenge_header=magic=="CMJPRACTICE3";
 const bool scheduled_header=magic=="CMJPRACTICE5";
 const bool series_header=magic=="CMJPRACTICE4" || scheduled_header;
 const bool restart_header=magic=="CMJPRACTICE7";
 const bool team_play_header=magic=="CMJPRACTICE8";
 const bool team_tactics_header=magic=="CMJPRACTICE9";
 const bool goalkeeper_header=magic=="CMJPRACTICE6" || restart_header || team_play_header || team_tactics_header;
 const bool bidirectional=magic=="CMJPRACTICE12";
 const bool legacy_versus=magic=="CMJPRACTICE11";
 const bool explicit_rules_header=magic=="CMJPRACTICE10" || legacy_versus || bidirectional;
 const bool combined_header=goalkeeper_header || explicit_rules_header;
 if(((original_header || challenge_header || combined_header) &&
     (!read_replay_unsigned(header,lineup) || lineup>PracticeMatch::lineup_count() || (original_header && !lineup))) ||
    ((challenge_header || series_header || combined_header) && (!read_replay_unsigned(header,target) ||
      (challenge_header && !target) || target>PracticeChallenge::maximum_target)) ||
    (scheduled_header && (!read_replay_unsigned(header,count) ||
      count<PracticeSeries::minimum_fixtures || count>PracticeSeries::maximum_fixtures)) ||
    (combined_header && (!read_replay_unsigned(header,count) || count==1 || count>PracticeSeries::maximum_fixtures ||
      (count && lineup && (lineup!=1 || count!=PracticeSeries::fixture_count)))) ||
    (explicit_rules_header && (!read_replay_unsigned(header,rule_id) ||
      rule_id>static_cast<unsigned>(latest_team_practice_rules) || !read_replay_unsigned(header,challenge_type) ||
      challenge_type>static_cast<unsigned>(PracticeChallengeType::goals) || (challenge_type && !target))) ||
    (bidirectional && (!read_replay_unsigned(header,controller_id) ||
                       controller_id>static_cast<unsigned>(PracticeControllers::versus))) ||
    header>>extra)
  throw std::runtime_error("Invalid practice replay header");
 std::optional<PracticeChallenge> challenge;
 if(target)challenge.emplace(target,static_cast<PracticeChallengeType>(challenge_type));
 auto rules=PracticeRules::prototype;
 if(explicit_rules_header)rules=static_cast<PracticeRules>(rule_id);
 else if(team_tactics_header)rules=PracticeRules::team_tactics;
 else if(team_play_header)rules=PracticeRules::team_play;
 else if(restart_header)rules=PracticeRules::restarts;
 else if(goalkeeper_header)rules=PracticeRules::goalkeeping;
 const auto controllers=legacy_versus ? PracticeControllers::versus : static_cast<PracticeControllers>(controller_id);
 const auto pass_order=bidirectional ? PracticePassOrder::bidirectional : PracticePassOrder::forward_only;
 const auto embedded_fixtures=lineup ? 0u : count;
 std::vector<PracticeLineup> schedule;
 schedule.reserve(embedded_fixtures);
 for(unsigned fixture=0;fixture<embedded_fixtures;++fixture)schedule.push_back(read_fixture(in,prefix,false));
 return series_header || count ? PracticeRun::start_series(seconds,challenge,std::move(schedule),rules,controllers,pass_order) :
  PracticeRun{lineup ? PracticeMatch(seconds,lineup,rules,controllers,pass_order) :
   PracticeMatch(seconds,read_fixture(in,prefix,false),rules,controllers,pass_order),challenge};
}

PracticeReplay read_practice_replay(std::istream& in,std::optional<std::uint64_t> at_tick,
                                   const PracticeReplayObserver& observe,
                                   const PracticeReplayEventObserver& observe_events,std::string* prefix,
                                   bool recover_tail=false,const PracticeReplayInputObserver& observe_inputs={}) {
 PracticeReplay replay{read_replay_start(in,prefix)};
 std::string line;
 if(observe)observe(0,replay.run.match);
 if(observe_events)observe_events(0,replay.run,{});
 constexpr unsigned button_mask=right|left|down|up|back|confirm;
 while(!at_tick || replay.ticks<*at_tick) {
  const auto read=read_replay_line<512>(in,line);
  if(read==ReplayLine::end || (recover_tail && read==ReplayLine::incomplete))break;
  ++replay.ticks;
  if(read==ReplayLine::too_long)
   throw std::runtime_error("Practice replay row too long at tick "+std::to_string(replay.ticks));
  if(read==ReplayLine::incomplete)
   throw std::runtime_error("Incomplete practice replay row at tick "+std::to_string(replay.ticks));
  if(read==ReplayLine::failed)throw std::runtime_error("Cannot read practice replay");
  const bool crlf=!line.empty() && line.back()=='\r';
  if(crlf)line.pop_back();
  std::istringstream row(line);
  row.imbue(std::locale::classic());
  const auto read_buttons=[&] {
   unsigned held=0,pressed=0;
   if(!read_replay_unsigned(row,held) || !read_replay_unsigned(row,pressed) ||
      (held&~button_mask) || (pressed&~held))
    throw std::runtime_error("Invalid practice replay buttons at tick "+std::to_string(replay.ticks));
   return ClientButtonSample{static_cast<std::uint8_t>(held),static_cast<std::uint8_t>(pressed)};
  };
  const auto home=read_buttons();
  const auto away=replay.run.match.local_versus() ? read_buttons() : ClientButtonSample{};
  std::string expected;
  if(row.get()!=' ' || !std::getline(row,expected) || expected.empty())
   throw std::runtime_error("Incomplete practice replay row at tick "+std::to_string(replay.ticks));
  const auto events=replay.run.tick(home,away);
  if(replay.run.checkpoint()!=expected)
   throw std::runtime_error("Practice replay diverged at tick "+std::to_string(replay.ticks));
  if(prefix) {
   prefix->append(line);
   if(crlf)prefix->push_back('\r');
   prefix->push_back('\n');
  }
  if(observe)observe(replay.ticks,replay.run.match);
  if(observe_events)observe_events(replay.ticks,replay.run,events);
  if(observe_inputs)observe_inputs(replay.ticks,home,away);
 }
 if(at_tick && replay.ticks<*at_tick)
  throw std::runtime_error("Practice replay ends before tick "+std::to_string(*at_tick));
 return replay;
}
}

PracticeReplay replay_practice(std::istream& in,std::optional<std::uint64_t> at_tick,
                              const PracticeReplayObserver& observe,const PracticeReplayEventObserver& observe_events,
                              const PracticeReplayInputObserver& observe_inputs) {
 return read_practice_replay(in,at_tick,observe,observe_events,nullptr,false,observe_inputs);
}

PracticeContinuation load_practice_continuation(std::istream& input,std::optional<std::uint64_t> at_tick,
                                               PracticeReplayTail tail,const PracticeReplayInputObserver& observe_inputs) {
 std::string prefix;
 auto replay=read_practice_replay(input,at_tick,{},{},&prefix,tail==PracticeReplayTail::confirmed_prefix,observe_inputs);
 return {std::move(replay.run),std::move(prefix),replay.ticks};
}

PracticeContinuation read_practice_save(const std::filesystem::path& path,bool series,PracticeControllers controllers) {
 std::ifstream input(path,std::ios::binary);
 if(!input)throw std::runtime_error("Cannot open the saved practice match");
 auto continuation=load_practice_continuation(input,std::nullopt,PracticeReplayTail::confirmed_prefix);
 if(continuation.run.series.has_value()!=series || continuation.run.match.controllers()!=controllers)
  throw std::runtime_error("The save belongs to a different practice mode");
 return continuation;
}

}
