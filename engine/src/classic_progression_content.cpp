#include "captain/classic_progression_content.hpp"
#include <stdexcept>
namespace captain {
namespace {
std::uint8_t read_byte(std::istream& input) {
    const auto value=input.get();
    if(value==std::char_traits<char>::eof())throw std::invalid_argument("Truncated Classic progression content");
    return static_cast<std::uint8_t>(value);
}
}
void validate_classic_progression_content(const ClassicProgressionContent& content) {
    validate_classic_level_progression_content(content.levels);
    for(const auto& row:content.xp_remaps.source_slots)for(const auto source:row)
        if(source>=10)throw std::invalid_argument("Classic progression remap source is outside ten persistent words");
    for(const auto campaign:content.campaign_by_stage)
        if(campaign>=3)throw std::invalid_argument("Classic progression campaign is outside its provider");
}
ClassicProgressionContent read_classic_progression_content(std::istream& input) {
    ClassicProgressionContent content{};
    for(auto& threshold:content.levels.thresholds) {
        const auto low=read_byte(input);
        threshold=static_cast<std::uint16_t>(unsigned(low)|(unsigned(read_byte(input))<<8u));
    }
    for(auto& row:content.xp_remaps.source_slots)for(auto& source:row)source=read_byte(input);
    for(auto& campaign:content.campaign_by_stage)campaign=read_byte(input);
    validate_classic_progression_content(content);return content;
}
}
