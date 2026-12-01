#pragma once

#include "captain/practice_match.hpp"
#include <filesystem>
#include <vector>

namespace captain {

// Read fixture files in filename order so the same catalog has the same menu order.
std::vector<PracticeLineup> load_practice_lineups(const std::filesystem::path& directory);
std::vector<PracticeLineup> load_practice_schedule(const std::filesystem::path& manifest);
std::vector<std::filesystem::path> load_practice_schedule_catalog(const std::filesystem::path& directory);

}
