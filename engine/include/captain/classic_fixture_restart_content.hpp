#pragma once
#include <array>
#include <cstdint>
#include <istream>

namespace captain {
struct ClassicFixtureRestartRows {
    std::array<std::array<std::uint8_t,4>,32> action_rows{};
    std::array<std::array<std::uint8_t,8>,48> recipient_rows{};
};
// Exactly512 bounded bytes. Unselected rows retain their raw namespaces.
ClassicFixtureRestartRows read_classic_fixture_restart_rows(std::istream&);
}
