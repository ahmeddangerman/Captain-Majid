#pragma once
#include <cstdint>
#include <optional>

namespace captain {
// C578 flag result only. Campaign0/1 preserve the existing44D knownness.
// Campaign2 needs the actual44D and stamina of the identified raw32 record;
// locating one unambiguous record in the owning roster is the caller's job.
// This API admits no missing-record/default-stamina or extra-slot fallback.
std::optional<std::uint8_t> resolve_classic_campaign_cleanup_flag(
    std::uint8_t campaign,std::optional<std::uint8_t> observed44d,
    std::optional<std::uint16_t> actual_raw32_stamina);
}
