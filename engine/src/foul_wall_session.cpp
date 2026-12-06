#include "captain/foul_wall_session.hpp"
#include <stdexcept>

namespace captain {
std::uint8_t select_foul_wall_defender(std::uint8_t side,std::uint8_t first) {
 if(side!=0 && side!=11)throw std::invalid_argument("Foul wall requires possession side0/11");
 const auto sample=first&3u;
 return static_cast<std::uint8_t>((side^11u)+3u+(sample==3?0:sample));
}
FoulWallPreparation prepare_foul_wall(const FieldPlayerRecord& actor,const FieldPlayerRecord& wall,
 std::uint8_t side,std::uint8_t first,std::uint8_t second,const FieldPlayerProfiles& profiles,
 const FieldDefenseContent& attack,const FieldDefenseContent& defense) {
 if(wall.player_id!=select_foul_wall_defender(side,first) || actor.player_id<=side || actor.player_id>side+10u)
  throw std::invalid_argument("Foul wall preparation requires its actual taker and selected opposing field player");
 auto raised_actor=actor,raised_wall=wall;
 raised_actor.level=static_cast<std::uint8_t>(unsigned(actor.level)+2u);
 raised_wall.level=static_cast<std::uint8_t>(unsigned(wall.level)+3u);
 // Action0 never reads selected_defenders. Home energy supplies its own carry;
 // away is unweakened, so calculate_action_power replaces the incoming carry.
 const auto prepared=prepare_attacking_action({raised_actor,0,0,0,side,0,first,second,false},profiles,attack);
 const auto opponent=prepare_profiled_field_defender(raised_wall,profiles,0,0,0,defense);
 return {prepared,opponent};
}
DefenderContactResult compare_foul_wall(const FoulWallComparisonInput& input,const BoundaryFoulWallContent& content) {
 const auto defender=select_foul_wall_defender(input.side,input.first);validate_boundary_foul_wall_content(content);
 if(input.defender_power>255)throw std::invalid_argument("Foul wall requires its prepared byte defender strength");
 auto compared=compare_defender_contact({input.attack_power,input.defender_power,input.first,input.second,
  content.comparison_variation[0],content.comparison_variation[1],input.weakened,true,0,defender,0,content.thresholds});
 if(input.style)compared.result_code=0;
 return compared;
}
}
