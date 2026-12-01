#pragma once

#include <cstddef>
#include <filesystem>

namespace captain {
// Preserve an existing temporary save. A failed write leaves it available for
// recovery and does not intentionally replace the current save.
void write_reference_save(const std::filesystem::path& path, const void* data, std::size_t size);
}
