#pragma once

#include "captain/boundary_restart_content.hpp"
#include <array>
#include <cstdint>
#include <string>

namespace captain {

// Explicit execution content for an old l/m pack. These two identities use
// match_content_identity(pack_bytes, {}, {}); neither is a raw file SHA256 nor
// the normal pack+distance+velocity identity stored in an existing match save.
// No original-ROM authenticity is inferred from a caller-supplied pack.
struct RestartExecutionProvider {
    BoundaryRestartContent restart{};
    std::array<std::uint8_t,32> base_content_identity{}, provider_content_identity{};
    std::uint8_t selected_team = 0;
};

// Parse/validate these same buffers, then require exact common-content equality:
// n without its restart extension equals m; m without its field extension equals
// l, restoring only the format byte. No provider discovery or state/save changes.
// Invalid, ambiguous or unrelated content throws std::invalid_argument.
RestartExecutionProvider load_restart_execution_provider(
    const std::string& base_pack_bytes, const std::string& provider_pack_bytes);

} // namespace captain
