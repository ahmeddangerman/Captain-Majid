#include "captain/classic_original_roster_progression.hpp"
#include <stdexcept>
namespace captain {
ClassicOriginalRosterProgression apply_classic_original_roster_levels(
    const ClassicOriginalLevelPlayers& players,const ExperienceState& experience,
    const ExperienceContent& content,const ClassicLevelProgressionContent& levels,
    std::optional<std::uint16_t> actual_alias468) {
    if(experience.campaign>=content.campaign_offsets.size())
        throw std::invalid_argument("Original roster campaign is outside its mapping provider");
    validate_classic_level_progression_content(levels);
    ClassicOriginalRosterProgression out{players};out.changed_types.reserve(players.size());
    const auto count=experience.opponent_stage<16?11u:21u;
    for(unsigned index=0;index<count;++index) {
        const auto mapping_index=static_cast<std::uint8_t>(unsigned(players[index].type)+
            content.campaign_offsets[experience.campaign]);
        if(mapping_index>=content.player_mappings.size())
            throw std::invalid_argument("Original roster byte mapping is outside its provider");
        const auto slot=content.player_mappings[mapping_index]&15u;
        if(slot>10 || (slot==10 && !actual_alias468))
            throw std::invalid_argument("Original roster XP source is outside known physical words");
        const auto xp=slot==10?*actual_alias468:experience.totals[slot];
        const auto assignment=assign_classic_level(players[index].level,xp,levels);
        out.players[index].level=assignment.level;
        if(assignment.changed)out.changed_types.push_back(players[index].type);
    }
    return out;
}
}
