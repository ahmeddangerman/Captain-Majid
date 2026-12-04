#include "captain/classic_level_progression.hpp"
#include <stdexcept>
namespace captain {
void validate_classic_level_progression_content(const ClassicLevelProgressionContent& content) {
    if(content.thresholds[0])
        throw std::invalid_argument("Classic level thresholds must begin at zero");
    for(std::size_t level=1;level<content.thresholds.size();++level)
        if(content.thresholds[level]<=content.thresholds[level-1])
            throw std::invalid_argument("Classic level thresholds must strictly increase");
}
std::uint8_t classic_level_for_experience(std::uint16_t experience,const ClassicLevelProgressionContent& content) {
    validate_classic_level_progression_content(content);
    for(std::size_t level=content.thresholds.size()-1;level>0;--level)
        if(experience>=content.thresholds[level])return static_cast<std::uint8_t>(level);
    return 0;
}
ClassicLevelAssignment assign_classic_level(std::uint8_t previous_level,std::uint16_t experience,const ClassicLevelProgressionContent& content) {
    const auto level=classic_level_for_experience(experience,content);
    return {level,previous_level!=level};
}
}
