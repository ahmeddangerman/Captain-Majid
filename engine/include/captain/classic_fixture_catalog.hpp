#pragma once
#include <array>
#include <cstdint>
#include <istream>
#include <optional>
#include <vector>

namespace captain {
struct ClassicFixtureCatalog {
    std::array<std::uint8_t,46> home_seeds{};
    std::array<std::optional<std::vector<std::uint8_t>>,34> team_records{};
};
void validate_classic_fixture_catalog(const ClassicFixtureCatalog&);
// Unframed bounded section:46 seeds,count,ascending stage/length/record entries.
// The enclosing pack reader owns EOF/trailing checks after this section.
ClassicFixtureCatalog read_classic_fixture_catalog(std::istream&);
// No Team3 or first-entry fallback. Ordered slot/type overrides are retained.
const std::vector<std::uint8_t>& select_classic_fixture_record(const ClassicFixtureCatalog&,std::uint8_t stage);

struct ClassicFixtureHomeTypes {
    std::array<std::uint8_t,11> main_types{};
    std::array<std::uint8_t,10> reserve_types{};
    std::uint8_t formation=0;
};
// A855 types/formation only, or explicitly declared A86E reconstruction.
// Nonfresh calls need actualE4; no-reset consumes no seed/away-record data.
// A types-only helper does not establish that an away stage was exported.
// The combined fixture transaction must select all required views first.
ClassicFixtureHomeTypes setup_classic_fixture_home_types(const ClassicFixtureHomeTypes& previous,
    std::uint8_t stage,std::optional<std::uint8_t> actual_highestE4,const ClassicFixtureCatalog&,
    bool fresh_reconstruction=false);
}
