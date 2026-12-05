#include "captain/boundary_restart_content.hpp"
#include "captain/defender_selection.hpp"
#include <algorithm>
#include <stdexcept>

namespace captain {
void validate_boundary_foul_wall_content(const BoundaryFoulWallContent& content) {
    if(!content.comparison_variation[0])throw std::invalid_argument("Foul wall comparison requires nonzero variation range");
    if(content.thresholds[3])throw std::invalid_argument("Foul wall thresholds must end at zero");
    for(unsigned i=1;i<content.thresholds.size();++i)
        if(content.thresholds[i]>content.thresholds[i-1])
            throw std::invalid_argument("Foul wall thresholds must descend");
}
void validate_boundary_foul_regions_content(const BoundaryFoulRegionsContent& content) {
    for(const auto& cells:content.cells) {
        if(cells.size()>240)
            throw std::invalid_argument("Oversized foul region list");
        for(auto cell:cells)if(cell>=240)
            throw std::invalid_argument("Invalid foul region cell");
    }
}
std::optional<std::uint8_t> select_boundary_foul_formation(std::uint8_t side,
    std::uint8_t x,std::uint8_t y,const BoundaryFoulRegionsContent& content) {
    if(side!=0 && side!=11)throw std::invalid_argument("Invalid foul possession side");
    if(side==11) {
        x=static_cast<std::uint8_t>(0u-unsigned(x));
        y=static_cast<std::uint8_t>(y^255u);
    }
    if(x<160)return std::nullopt;
    validate_boundary_foul_regions_content(content);
    const auto cell=field_cell_at(x,y);
    for(unsigned index=0;index<content.cells.size();++index) {
        const auto& cells=content.cells[index];
        if(std::find(cells.begin(),cells.end(),cell)!=cells.end())
            return static_cast<std::uint8_t>(index);
    }
    return std::nullopt;
}
void validate_boundary_restart_content(const BoundaryRestartContent& c) {
    for(auto id:c.throw_in_takers)if(id<1 || id>10)throw std::invalid_argument("Invalid throw-in taker content");
    for(const auto& row:c.taker_navigation)for(auto id:row)
        if(id<1 || id>10)throw std::invalid_argument("Invalid restart taker navigation content");
    const auto taker=unsigned(c.corner_team_flags>>4)+10u;
    if(taker<12 || taker>21 || (c.corner_team_flags&0x0Eu) || c.corner_action_row>=32 || c.corner_recipient_row>=48)
        throw std::invalid_argument("Unsupported corner team or formation content");
    // Original 28:$8571 jump table: action 1 -> $87E9 (shot), actions 2..8 -> $8583 (recipient pass).
    for(auto pair:c.corner_action_choices)
        if((pair&15u)<1 || (pair&15u)>8 || (pair>>4)<1 || (pair>>4)>8)
            throw std::invalid_argument("Unsupported corner action content");
}
std::uint8_t select_boundary_throw_in_taker(std::uint8_t side,std::uint8_t x,std::uint8_t y,const BoundaryRestartContent& c) {
    validate_boundary_restart_content(c);
    if(side!=0 && side!=11)throw std::invalid_argument("Invalid throw-in possession side");
    auto index=unsigned(bool(x&128u))+2u*unsigned(bool(y&128u));
    if(side==11)index^=3u;
    return static_cast<std::uint8_t>(c.throw_in_takers[index]+side);
}
std::uint8_t navigate_boundary_restart_taker(std::uint8_t current,std::uint8_t pressed,const BoundaryRestartContent& c) {
    validate_boundary_restart_content(c);
    if(current<1 || current>10)throw std::invalid_argument("Invalid home restart taker");
    const auto directions=pressed&15u;
    if(!directions)return current;
    unsigned direction=0;while(direction<3u && !(directions&(1u<<direction)))++direction;
    return direction<4u?c.taker_navigation[current-1u][direction]:current;
}
BoundaryCornerChoice choose_boundary_corner(std::uint8_t formation,std::uint8_t random,const BoundaryRestartContent& c) {
    validate_boundary_restart_content(c);
    if(formation!=6 && formation!=7)throw std::invalid_argument("Invalid original corner orientation");
    const auto slot=random&7u;
    const auto pair=c.corner_action_choices[slot/2u];
    const auto candidate=static_cast<std::uint8_t>((slot&1u)?pair&15u:pair>>4);
    // Original 28:$852E..$8538: formation += 2 * (TEAM+6 & 1) (6->8, 7->9).
    const auto out_formation=static_cast<std::uint8_t>(formation+2u*(c.corner_team_flags&1u));
    return {out_formation,static_cast<std::uint8_t>((c.corner_team_flags>>4)+10u),candidate,c.corner_recipient_row};
}
BoundaryThrowTarget move_boundary_throw_target(std::uint8_t origin,std::uint8_t raw_offset,
    std::uint8_t depth,bool bottom,std::uint8_t held) {
    int offset=raw_offset<128?int(raw_offset):int(raw_offset)-256;
    const auto inside=int(origin)+offset;
    if(origin>=240 || origin%12!=(bottom?11:0) || offset<=-60 || offset>=60 || offset%12 ||
       depth>4 || inside<0 || inside>=240)
        throw std::invalid_argument("Invalid physical throw-in target context");
    const bool scan=bool(held&15u);
    if(held&3u) {
        const auto proposed=offset+((held&1u)?12:-12);
        if(proposed>-60 && proposed<60 && int(origin)+proposed>=0 && int(origin)+proposed<240)
            offset=proposed;
    } else if(held&12u) {
        auto delta=(held&4u)?1:-1;
        if(bottom)delta=-delta;
        const auto proposed=int(depth)+delta;
        depth=static_cast<std::uint8_t>(proposed<0?0:proposed>4?4:proposed);
    }
    const auto target=int(origin)+offset+(bottom?-int(depth):int(depth));
    return {static_cast<std::uint8_t>(target),static_cast<std::uint8_t>(offset),depth,scan};
}
std::uint8_t select_boundary_corner_recipient(const std::array<std::uint8_t,8>& row,
    std::uint8_t taker,std::uint8_t random_first,std::uint8_t random_second) {
    if(taker<12 || taker>21)throw std::invalid_argument("Invalid away corner taker");
    const auto encoded=unsigned(row[random_first&7u]>>2);
    unsigned recipient=0;
    if(encoded>=2 && encoded<=11) {
        recipient=encoded+10u;
    } else if(encoded==15) {
        // CMP#15 supplies the incoming carry; equality CMPtaker later supplies
        // another carry to ADC#1, deliberately skipping by two in8A20.
        auto random=(unsigned(random_first)+random_second+1u)&15u;
        if(random>=10)random-=10;
        recipient=random+12u;
        if(recipient==taker) {
            recipient+=2u;
            if(recipient>=22)recipient=12;
        }
    } else throw std::invalid_argument("Unsupported corner recipient content");
    // The owning direct path explicitly clears carry before this increment.
    if(recipient==taker) {
        ++recipient;
        if(recipient>=22)recipient=12;
    }
    return static_cast<std::uint8_t>(recipient);
}
}
