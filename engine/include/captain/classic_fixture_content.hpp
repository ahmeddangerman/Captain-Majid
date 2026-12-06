#pragma once
#include "captain/shot_content.hpp"

namespace captain {
bool has_classic_fixture_selection_providers(const ShotContent&);
// Atomically selects both profile maps, keeperAI and corner metadata/rows into `out`.
// Leaves `out` unchanged on validation failure (supports &data == &out).
void select_classic_fixture_content_into(const ShotContent&,std::uint8_t stage,ShotContent& out);
// Atomically selects both profile maps, keeperAI and corner metadata/rows.
// Global tables remain values from the same immutable content provider.
ShotContent select_classic_fixture_content(const ShotContent&,std::uint8_t stage);
}
