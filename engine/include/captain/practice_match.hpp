#pragma once

#include "captain/match_client.hpp"
#include "captain/pass_outcome.hpp"
#include <array>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

enum class PracticePhase { kickoff, open_play, action_menu, pass_target, flight, halftime, full_time, shot_target, goal_kick,
                           throw_in, corner_kick, free_kick, penalty_kick };
enum class PracticeNotice { none, interception, tackle, miss, goal, save, out, parry, foul, keeper_claim };
enum class PracticeResult { home_win, away_win, draw };
enum class PracticeRules { prototype=0, goalkeeping=1, restarts=2, team_play=3, team_tactics=4,
                           team_set_pieces=5, team_penalties=6, team_keeper_play=7 };
inline constexpr auto latest_team_practice_rules=PracticeRules::team_keeper_play;
enum class PracticeControllers { solo, versus };
enum class PracticePassOrder { forward_only, bidirectional };
enum class PracticeDifficulty { original, story, hard };

struct PracticeOpenPlayRules {
 static constexpr int standard_dribble_speed=2;
 int dribble_speed=standard_dribble_speed;
 PracticeDifficulty difficulty=PracticeDifficulty::original;
 unsigned opponent_press_interval() const;
};

enum class PracticePlayEventKind { pass_completed, interception, tackle, shot_attempted, shot_missed, goal, keeper_save,
                                  ball_out, keeper_parry, foul, keeper_claim };
enum class PracticeBoundaryEvent { halftime, second_half_ready, full_time, rematch, next_fixture };

struct PracticePlayEvent {
 PracticePlayEventKind kind;
 unsigned player;
 std::optional<unsigned> target{};
 bool home_team=true;
};

struct PracticeTickEvents {
 std::optional<PracticePlayEvent> play{};
 std::optional<PracticeBoundaryEvent> boundary{};
 std::optional<PassOutcome> pass_outcome{};
};

struct PracticePoint {
 int x=0;
 int y=0;
};

struct PracticeLineup {
 std::string home_name;
 std::string away_name;
 std::vector<PracticePoint> formation;
};

struct PracticeTeam {
 std::string name;
 std::vector<PracticePoint> formation;
};

PracticeLineup load_practice_lineup(std::istream&);
PracticeTeam load_practice_team(std::istream&);
std::wstring decode_fixture_team_name(std::string_view utf8);

// The original practice rules shared by built-in and imported lineups.
// The desktop timer supplies one tick every 50 ms.
class PracticeMatch {
public:
 static constexpr unsigned ticks_per_second=20;
 static constexpr unsigned minimum_players_per_team=3;
 static constexpr unsigned maximum_players_per_team=11;
 static constexpr int pitch_width=160;
 static constexpr int pitch_height=96;

 explicit PracticeMatch(unsigned half_seconds=30,unsigned lineup=1,PracticeRules rules=PracticeRules::prototype,
                        PracticeControllers controllers=PracticeControllers::solo,
                        PracticePassOrder pass_order=PracticePassOrder::bidirectional);
 PracticeMatch(unsigned half_seconds,PracticeLineup lineup,PracticeRules rules=PracticeRules::prototype,
               PracticeControllers controllers=PracticeControllers::solo,
               PracticePassOrder pass_order=PracticePassOrder::bidirectional);
 PracticeTickEvents tick(ClientButtonSample home,ClientButtonSample away={});
 void restart();

 PracticePhase phase() const { return phase_; }
 PracticeNotice notice() const { return notice_; }
 static unsigned lineup_count();
 // Built-in lineup numbers start at one. A custom lineup has number zero.
 unsigned lineup() const { return lineup_; }
 static const PracticeLineup& lineup_data(unsigned lineup);
 const PracticeLineup& lineup_data() const { return custom_lineup_ ? *custom_lineup_ : lineup_data(lineup_); }
 unsigned half_seconds() const { return half_ticks_/ticks_per_second; }
 unsigned half() const { return half_; }
 unsigned ticks_left() const { return ticks_left_; }
 unsigned owner() const { return owner_; }
 unsigned defender() const { return defender_; }
 unsigned players_per_team() const { return static_cast<unsigned>(players_.size()/2); }
 bool is_home_player(unsigned player) const { return player<players_per_team(); }
 unsigned player_number(unsigned player) const { return player%players_per_team()+1; }
 PracticeRules rules() const { return rules_; }
 PracticeControllers controllers() const { return controllers_; }
 PracticePassOrder pass_order() const { return pass_order_; }
 bool local_versus() const { return controllers_==PracticeControllers::versus; }
 bool has_goalkeepers() const { return rules_!=PracticeRules::prototype; }
 bool is_keeper(unsigned player) const {
  return has_goalkeepers() && player_number(player)==players_per_team();
 }
 bool choosing_pass() const;
 bool aiming_shot() const;
 bool defending_shot() const;
 PracticePoint shot_target() const;
 unsigned controlled_player() const;
 bool player_is_controlled(unsigned player) const;
 bool can_tackle() const;
 bool tackle_would_foul() const;
 bool in_shot_range() const;
 unsigned pass_recipient() const { return pass_recipient_; }
 std::optional<unsigned> pass_target_blocker() const;
 bool shoot_selected() const { return shoot_selected_; }
 bool home_kickoff() const { return kickoff_player_==0; }
 const std::array<unsigned,2>& score() const { return score_; }
 const std::vector<PracticePoint>& players() const { return players_; }
 PracticePoint ball() const;
 std::optional<PracticeResult> result() const;
 bool confirms_result(ClientButtonSample home) const;
 std::string checkpoint() const;

private:
 friend struct PracticeRun;
 PracticeTickEvents tick(ClientButtonSample home,ClientButtonSample away,const PracticeOpenPlayRules&);
 struct Flight {
  PracticePoint from;
  PracticePoint to;
  unsigned ticks;
  unsigned elapsed=0;
  unsigned recipient=0;
  bool shot=false;
  bool restart=false;
  bool penalty=false;
  PracticePoint position_at(unsigned step) const;
 };

 void set_kickoff(unsigned team);
 void set_goal_kick(unsigned team);
 void set_outlet_restart(PracticePhase phase,unsigned team,PracticePoint point);
 void set_penalty(unsigned team,PracticePoint contact);
 PracticePlayEvent ball_crossed_boundary(PracticePoint point,unsigned last_touch);
 PracticePlayEvent award_goal(unsigned team,unsigned player);
 bool tackle_from_behind(unsigned defender) const;
 PracticePlayEvent finish_tackle(unsigned defender);
 std::optional<PracticePlayEvent> claim_dribble();
 void cycle_pass_recipient(bool backwards);
 bool uses_team_movement() const { return rules_>=PracticeRules::team_play; }
 bool uses_out_of_play_restarts() const { return rules_==PracticeRules::restarts || uses_team_movement(); }
 void adjust_off_ball_positions(unsigned controlled,unsigned pressing);
 std::optional<unsigned> choose_opponent_pass() const;
 PracticeTickEvents open_play(ClientButtonSample buttons,const PracticeOpenPlayRules&);
 PracticeTickEvents open_versus(ClientButtonSample home,ClientButtonSample away);
 void start_pass(unsigned recipient);
 PracticePlayEvent start_shot();
 std::optional<PracticePlayEvent> advance_flight();
 void give_ball(unsigned recipient);
 std::optional<PracticeBoundaryEvent> spend_tick();
 unsigned nearest_player(unsigned team,PracticePoint point,bool include_keeper=true,
                         std::optional<unsigned> exclude={}) const;
 unsigned keeper(unsigned team) const { return (team+1)*players_per_team()-1; }
 Flight pass_flight(unsigned recipient) const;
 std::optional<unsigned> pass_interceptor(const Flight&) const;
 std::optional<unsigned> flight_interceptor(PracticePoint point,bool shot=false) const;

 unsigned half_ticks_;
 unsigned lineup_;
 PracticeRules rules_;
 PracticeControllers controllers_;
 PracticePassOrder pass_order_;
 std::shared_ptr<const PracticeLineup> custom_lineup_{};
 unsigned half_=1;
 unsigned ticks_left_=0;
 unsigned kickoff_player_=0;
 unsigned owner_=0;
 unsigned defender_=0;
 unsigned pass_recipient_=1;
 unsigned possession_ticks_=0;
 bool shoot_selected_=false;
 int shot_lane_=0;
 PracticePhase phase_=PracticePhase::kickoff;
 PracticeNotice notice_=PracticeNotice::none;
 std::array<unsigned,2> score_{};
 std::vector<PracticePoint> players_;
 std::optional<Flight> flight_{};
};

}
