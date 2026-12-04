#include "captain/classic_campaign_cleanup.hpp"
#include <stdexcept>

namespace captain {
std::optional<std::uint8_t> resolve_classic_campaign_cleanup_flag(
    std::uint8_t campaign,std::optional<std::uint8_t> observed44d,
    std::optional<std::uint16_t> actual_raw32_stamina) {
    if(campaign>=3)throw std::invalid_argument("Classic cleanup campaign outside0..2");
    if(campaign!=2)return observed44d;
    if(!observed44d || !actual_raw32_stamina)
        throw std::invalid_argument("Campaign2 cleanup requires actual44D and raw32 stamina");
    if(*observed44d!=0)return std::uint8_t{0};
    const auto difference=static_cast<std::uint16_t>(*actual_raw32_stamina-100u);
    return static_cast<std::uint8_t>((difference&0x8000u)!=0);
}
}
