#pragma once
#include "captain/shot_content.hpp"

namespace captain {
// Atomically selects both profile maps, keeperAI and corner metadata/rows.
// Global tables remain values from the same immutable content provider.
ShotContent select_classic_fixture_content(const ShotContent&,std::uint8_t stage);
}
