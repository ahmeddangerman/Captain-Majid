#include "captain/reference_save.hpp"

#include <algorithm>
#include <stdexcept>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace captain {
void write_reference_save(const std::filesystem::path& path, const void* data, std::size_t size) {
    if (!size) return;
    if (!data) throw std::invalid_argument("Missing game save data");
    auto temporary = path;
    temporary += ".tmp";
    const auto* bytes = static_cast<const char*>(data);
    constexpr std::size_t chunk_size = 1024 * 1024;
#ifdef _WIN32
    HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        throw std::runtime_error("Could not create temporary game save; any existing file was retained");
    std::size_t written = 0;
    while (written < size) {
        DWORD count = 0;
        const DWORD chunk = static_cast<DWORD>(std::min(chunk_size, size - written));
        if (!WriteFile(file, bytes + written, chunk, &count, nullptr) || count == 0) {
            CloseHandle(file);
            throw std::runtime_error("Could not write game save; temporary file was retained");
        }
        written += count;
    }
    const bool flushed = FlushFileBuffers(file) != 0;
    const bool closed = CloseHandle(file) != 0;
    if (!flushed || !closed) throw std::runtime_error("Could not finish game save; temporary file was retained");
    if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Could not replace game save; temporary file was retained");
#else
    const int file = ::open(temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (file < 0) throw std::runtime_error("Could not create temporary game save; any existing file was retained");
    std::size_t written = 0;
    while (written < size) {
        const auto count = ::write(file, bytes + written, std::min(chunk_size, size - written));
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) {
            ::close(file);
            throw std::runtime_error("Could not write game save; temporary file was retained");
        }
        written += static_cast<std::size_t>(count);
    }
    const bool flushed = ::fsync(file) == 0;
    const bool closed = ::close(file) == 0;
    if (!flushed || !closed) throw std::runtime_error("Could not finish game save; temporary file was retained");
    std::filesystem::rename(temporary, path);
#endif
}
}
