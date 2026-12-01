#pragma once

#include "captain/classic_campaign.hpp"

#include <string>
#include <string_view>

namespace captain {

// Encodes ClassicCampaignState (stage, completion flag, retries, all 34 named player levels,
// and all 3 campaign XP arrays) into an unambiguous, human-typable Crockford-style Base32
// continue password grouped in 5-character blocks with a 16-bit CRC-CCITT integrity tag.
std::string encode_classic_continue_password(const ClassicCampaignState& state);

// Decodes a continue password (ignoring spaces/hyphens and case-insensitively normalizing
// O->0, I/L->1), rejecting any typo, bit flip, length mismatch, or invalid game state atomically.
ClassicCampaignState decode_classic_continue_password(
    std::string_view password,
    std::uint8_t total_stages = 34u);

} // namespace captain
