#include "captain/reference_save.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;
namespace {
void check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
std::string read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot read test save");
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
void write(const fs::path& path, const std::string& content) {
    std::ofstream file(path, std::ios::binary);
    if (!file || !file.write(content.data(), static_cast<std::streamsize>(content.size())))
        throw std::runtime_error("Cannot prepare test save");
}
}

int main() {
    try {
        const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto directory = fs::temp_directory_path() / ("captain-reference-save-" + std::to_string(nonce));
        check(fs::create_directory(directory), "Test directory already exists");
        const auto target = directory / "game.srm";
        auto temporary = target; temporary += ".tmp";
        write(target, "existing-save");
        write(temporary, "unfinished-save");
        const std::string replacement = "new-save";
        bool rejected = false;
        try { captain::write_reference_save(target, replacement.data(), replacement.size()); }
        catch (const std::runtime_error&) { rejected = true; }
        check(rejected && read(target) == "existing-save" && read(temporary) == "unfinished-save",
              "Existing temporary and current saves must be preserved");
        check(fs::remove(temporary), "Cannot clear test temporary save");
        captain::write_reference_save(target, replacement.data(), replacement.size());
        check(read(target) == replacement && !fs::exists(temporary), "Successful save must replace the target");
        captain::write_reference_save(target, nullptr, 0);
        check(read(target) == replacement && !fs::exists(temporary), "An empty save must leave files unchanged");
        check(fs::remove(target) && fs::remove(directory), "Cannot remove test files");
        std::cout << "Reference save checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}
