#include "captain/goal_foul_content.hpp"
#include <stdexcept>
namespace captain {
void validate_goal_foul_content(const GoalFoulContent& content) {
    for(const auto& row:content.opponent_thresholds)
        if(row[2] || row[0]<row[1] || row[1]<row[2])
            throw std::invalid_argument("Goal foul thresholds must descend to zero");
    for(const auto& row:content.attack_skill_selectors) {
        if(!row[0] || row[0]>30)
            throw std::invalid_argument("Goal foul ground attack skill must be1..30");
        // The owning ground-only rows retain unavailable aerial sentinels;
        // these are not interpreted as indices into the31-byte field profile.
        for(unsigned index=1;index<row.size();++index)
            if(row[index]!=255 && (!row[index] || row[index]>30))
                throw std::invalid_argument("Invalid goal foul aerial skill selector");
    }
    for(auto skill:content.keeper_skill_selectors)
        if(skill<23 || skill>30)
            throw std::invalid_argument("Goal foul keeper skill must be23..30");
    if(!content.comparison_variation[0])
        throw std::invalid_argument("Goal foul comparison requires nonzero variation range");
    // Every move is one fixed ordinary four-byte record for its own action.
    // All effect/modifier/cost/flag byte values are representable by the shared
    // preparation APIs; no sampled cost or effect is imposed here.
}
}
