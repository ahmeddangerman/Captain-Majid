#include "captain/classic_pc_first_run_config.hpp"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cstdlib>
#include <unistd.h>
#endif

namespace captain {
namespace {

constexpr std::uint64_t kFnvOffset64 = 14695981039346656037ULL;
constexpr std::uint64_t kFnvPrime64 = 1099511628211ULL;

std::uint64_t fnv_step(std::uint64_t h, std::string_view text) noexcept {
    for (const char ch : text) {
        h ^= static_cast<unsigned char>(ch);
        h *= kFnvPrime64;
    }
    return h;
}

std::uint64_t fnv_u64(std::uint64_t h, std::uint64_t v) noexcept {
    for (unsigned i = 0u; i < 8u; ++i) {
        h ^= (v >> (8u * i)) & 0xFFu;
        h *= kFnvPrime64;
    }
    return h;
}

std::string format_hex_u32(std::uint32_t value) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out(8u, '0');
    for (int i = 7; i >= 0; --i) {
        out[static_cast<std::size_t>(i)] = kHex[value & 0xFu];
        value >>= 4u;
    }
    return out;
}

std::string format_hex_u64(std::uint64_t value) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out = "0x";
    out.reserve(18u);
    for (int i = 15; i >= 0; --i) {
        out.push_back(kHex[(value >> (i * 4)) & 0xFu]);
    }
    return out;
}

bool parse_hex_u32_flexible(std::string_view text, std::uint32_t& out) noexcept {
    if (text.size() == 10u && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        text.remove_prefix(2u);
    }
    if (text.size() != 8u) {
        return false;
    }
    std::uint32_t acc = 0u;
    for (const char ch : text) {
        unsigned nib = 0u;
        if (ch >= '0' && ch <= '9') {
            nib = static_cast<unsigned>(ch - '0');
        } else if (ch >= 'a' && ch <= 'f') {
            nib = static_cast<unsigned>(ch - 'a' + 10);
        } else if (ch >= 'A' && ch <= 'F') {
            nib = static_cast<unsigned>(ch - 'A' + 10);
        } else {
            return false;
        }
        acc = (acc << 4u) | nib;
    }
    out = acc;
    return true;
}

bool is_valid_utf8(std::string_view text) noexcept {
    std::size_t i = 0u;
    while (i < text.size()) {
        const unsigned char b0 = static_cast<unsigned char>(text[i]);
        if (b0 <= 0x7Fu) {
            ++i;
            continue;
        }
        if (b0 >= 0xC2u && b0 <= 0xDFu) {
            if (i + 1u >= text.size()) {
                return false;
            }
            const unsigned char b1 = static_cast<unsigned char>(text[i + 1u]);
            if ((b1 & 0xC0u) != 0x80u) {
                return false;
            }
            i += 2u;
            continue;
        }
        if (b0 >= 0xE0u && b0 <= 0xEFu) {
            if (i + 2u >= text.size()) {
                return false;
            }
            const unsigned char b1 = static_cast<unsigned char>(text[i + 1u]);
            const unsigned char b2 = static_cast<unsigned char>(text[i + 2u]);
            if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u) {
                return false;
            }
            if (b0 == 0xE0u && b1 < 0xA0u) {
                return false;
            }
            if (b0 == 0xEDu && b1 >= 0xA0u) {
                return false;
            }
            i += 3u;
            continue;
        }
        if (b0 >= 0xF0u && b0 <= 0xF4u) {
            if (i + 3u >= text.size()) {
                return false;
            }
            const unsigned char b1 = static_cast<unsigned char>(text[i + 1u]);
            const unsigned char b2 = static_cast<unsigned char>(text[i + 2u]);
            const unsigned char b3 = static_cast<unsigned char>(text[i + 3u]);
            if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u || (b3 & 0xC0u) != 0x80u) {
                return false;
            }
            if (b0 == 0xF0u && b1 < 0x90u) {
                return false;
            }
            if (b0 == 0xF4u && b1 > 0x8Fu) {
                return false;
            }
            i += 4u;
            continue;
        }
        return false;
    }
    return true;
}

bool has_ascii_control_chars(std::string_view text) noexcept {
    for (const char ch : text) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (u < 0x20u || u == 0x7Fu) {
            return true;
        }
    }
    return false;
}

bool is_safe_shader_identifier(std::string_view text) noexcept {
    if (text.empty() || text.size() > 64u || text == "." || text.front() == '.') {
        return false;
    }
    for (const char ch : text) {
        const bool ok = (ch >= 'a' && ch <= 'z') ||
                        (ch >= 'A' && ch <= 'Z') ||
                        (ch >= '0' && ch <= '9') ||
                        ch == '_' || ch == '-' || ch == '.';
        if (!ok) {
            return false;
        }
    }
    return text.find("..") == std::string_view::npos;
}

bool contains_parent_traversal(std::string_view text) noexcept {
    std::size_t start = 0u;
    while (start <= text.size()) {
        std::size_t sep = text.find_first_of("/\\", start);
        if (sep == std::string_view::npos) {
            sep = text.size();
        }
        const std::string_view segment = text.substr(start, sep - start);
        if (segment == "..") {
            return true;
        }
        if (sep == text.size()) {
            break;
        }
        start = sep + 1u;
    }
    return false;
}

std::string_view language_code_str(ClassicLanguage lang) noexcept {
    switch (lang) {
        case ClassicLanguage::english:
            return "en";
        case ClassicLanguage::arabic:
            return "ar";
        case ClassicLanguage::japanese:
            return "ja";
    }
    return "en";
}

std::optional<ClassicLanguage> parse_language_code_local(std::string_view code) noexcept {
    if (code == "en" || code == "EN" || code == "english" || code == "English") {
        return ClassicLanguage::english;
    }
    if (code == "ar" || code == "AR" || code == "arabic" || code == "Arabic") {
        return ClassicLanguage::arabic;
    }
    if (code == "ja" || code == "JA" || code == "jp" || code == "JP" ||
        code == "japanese" || code == "Japanese") {
        return ClassicLanguage::japanese;
    }
    return std::nullopt;
}

std::string_view aspect_mode_code_str(ClassicAspectMode mode) noexcept {
    switch (mode) {
        case ClassicAspectMode::aspect_4_3:
            return "4:3";
        case ClassicAspectMode::aspect_16_9:
            return "16:9";
    }
    return "4:3";
}

std::optional<ClassicAspectMode> parse_aspect_mode_local(std::string_view code) noexcept {
    if (code == "4:3" || code == "4_3" || code == "classic" || code == "standard") {
        return ClassicAspectMode::aspect_4_3;
    }
    if (code == "16:9" || code == "16_9" || code == "wide" || code == "widescreen") {
        return ClassicAspectMode::aspect_16_9;
    }
    return std::nullopt;
}

void append_json_escaped(std::string& out, std::string_view text) {
    static constexpr char kHex[] = "0123456789abcdef";
    out.push_back('"');
    for (const char ch : text) {
        const unsigned char u = static_cast<unsigned char>(ch);
        switch (ch) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\b':
                out += "\\b";
                break;
            case '\f':
                out += "\\f";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if (u < 0x20u) {
                    out += "\\u00";
                    out.push_back(kHex[(u >> 4u) & 0xFu]);
                    out.push_back(kHex[u & 0xFu]);
                } else {
                    out.push_back(ch);
                }
                break;
        }
    }
    out.push_back('"');
}

void skip_ws(std::string_view s, std::size_t& pos) noexcept {
    while (pos < s.size()) {
        const char ch = s[pos];
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            ++pos;
        } else {
            break;
        }
    }
}

bool parse_hex4(std::string_view s, std::size_t pos, std::uint32_t& out) noexcept {
    if (pos + 4u > s.size()) {
        return false;
    }
    std::uint32_t acc = 0u;
    for (std::size_t i = 0u; i < 4u; ++i) {
        const char ch = s[pos + i];
        unsigned nib = 0u;
        if (ch >= '0' && ch <= '9') {
            nib = static_cast<unsigned>(ch - '0');
        } else if (ch >= 'a' && ch <= 'f') {
            nib = static_cast<unsigned>(ch - 'a' + 10);
        } else if (ch >= 'A' && ch <= 'F') {
            nib = static_cast<unsigned>(ch - 'A' + 10);
        } else {
            return false;
        }
        acc = (acc << 4u) | nib;
    }
    out = acc;
    return true;
}

void append_utf8_codepoint(std::string& out, std::uint32_t cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6u)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12u)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18u)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

bool parse_json_string(std::string_view s, std::size_t& pos, std::string& out) {
    skip_ws(s, pos);
    if (pos >= s.size() || s[pos] != '"') {
        return false;
    }
    ++pos;
    out.clear();
    while (pos < s.size()) {
        const char ch = s[pos++];
        if (ch == '"') {
            return is_valid_utf8(out);
        }
        if (static_cast<unsigned char>(ch) < 0x20u) {
            return false;
        }
        if (ch != '\\') {
            out.push_back(ch);
            continue;
        }
        if (pos >= s.size()) {
            return false;
        }
        const char esc = s[pos++];
        switch (esc) {
            case '"':
                out.push_back('"');
                break;
            case '\\':
                out.push_back('\\');
                break;
            case '/':
                out.push_back('/');
                break;
            case 'b':
                out.push_back('\b');
                break;
            case 'f':
                out.push_back('\f');
                break;
            case 'n':
                out.push_back('\n');
                break;
            case 'r':
                out.push_back('\r');
                break;
            case 't':
                out.push_back('\t');
                break;
            case 'u': {
                std::uint32_t u1 = 0u;
                if (!parse_hex4(s, pos, u1)) {
                    return false;
                }
                pos += 4u;
                if (u1 >= 0xDC00u && u1 <= 0xDFFFu) {
                    return false;
                }
                if (u1 >= 0xD800u && u1 <= 0xDBFFu) {
                    if (pos + 6u > s.size() || s[pos] != '\\' || s[pos + 1u] != 'u') {
                        return false;
                    }
                    std::uint32_t u2 = 0u;
                    if (!parse_hex4(s, pos + 2u, u2) || u2 < 0xDC00u || u2 > 0xDFFFu) {
                        return false;
                    }
                    pos += 6u;
                    const std::uint32_t cp =
                        0x10000u + (((u1 - 0xD800u) << 10u) | (u2 - 0xDC00u));
                    append_utf8_codepoint(out, cp);
                } else {
                    append_utf8_codepoint(out, u1);
                }
                break;
            }
            default:
                return false;
        }
    }
    return false;
}

enum class JsonBoolParseStatus : std::uint8_t {
    ok = 0u,
    truncated = 1u,
    invalid = 2u
};

enum class JsonNullableStringStatus : std::uint8_t {
    ok = 0u,
    syntax_error = 1u,
    invalid_value = 2u
};

JsonNullableStringStatus parse_json_nullable_string_strict(
    std::string_view s,
    std::size_t& pos,
    std::optional<std::string>& out) {
    skip_ws(s, pos);
    if (pos >= s.size()) {
        return JsonNullableStringStatus::syntax_error;
    }
    if (s[pos] == '"') {
        std::string tmp;
        if (!parse_json_string(s, pos, tmp)) {
            return JsonNullableStringStatus::syntax_error;
        }
        out = std::move(tmp);
        return JsonNullableStringStatus::ok;
    }
    const std::string_view rem = s.substr(pos);
    if (rem.rfind("null", 0u) == 0u) {
        pos += 4u;
        out.reset();
        return JsonNullableStringStatus::ok;
    }
    if (rem.size() < 4u && std::string_view("null").rfind(rem, 0u) == 0u) {
        return JsonNullableStringStatus::syntax_error;
    }
    return JsonNullableStringStatus::invalid_value;
}

bool is_valid_optional_user_path(const std::optional<std::string>& path_opt) noexcept {
    if (!path_opt.has_value()) {
        return true;
    }
    return !path_opt->empty() &&
           path_opt->size() <= 1024u &&
           is_valid_utf8(*path_opt) &&
           !has_ascii_control_chars(*path_opt);
}

JsonBoolParseStatus parse_json_bool_strict(std::string_view s, std::size_t& pos, bool& out) noexcept {
    skip_ws(s, pos);
    if (pos >= s.size()) {
        return JsonBoolParseStatus::truncated;
    }
    const std::string_view rem = s.substr(pos);
    if (rem.rfind("true", 0u) == 0u) {
        pos += 4u;
        out = true;
        return JsonBoolParseStatus::ok;
    }
    if (rem.rfind("false", 0u) == 0u) {
        pos += 5u;
        out = false;
        return JsonBoolParseStatus::ok;
    }
    if ((rem.size() < 4u && std::string_view("true").rfind(rem, 0u) == 0u) ||
        (rem.size() < 5u && std::string_view("false").rfind(rem, 0u) == 0u)) {
        return JsonBoolParseStatus::truncated;
    }
    return JsonBoolParseStatus::invalid;
}

enum class JsonIntParseStatus : std::uint8_t {
    ok = 0u,
    syntax = 1u,
    out_of_range = 2u
};

JsonIntParseStatus parse_json_u32_strict(
    std::string_view s,
    std::size_t& pos,
    std::uint32_t& out) noexcept {
    skip_ws(s, pos);
    if (pos >= s.size()) {
        return JsonIntParseStatus::syntax;
    }
    if (s[pos] == '-') {
        std::size_t scan = pos + 1u;
        if (scan >= s.size() || s[scan] < '0' || s[scan] > '9') {
            return JsonIntParseStatus::syntax;
        }
        while (scan < s.size() && s[scan] >= '0' && s[scan] <= '9') {
            ++scan;
        }
        if (scan < s.size() && (s[scan] == '.' || s[scan] == 'e' || s[scan] == 'E')) {
            return JsonIntParseStatus::syntax;
        }
        pos = scan;
        return JsonIntParseStatus::out_of_range;
    }
    const std::size_t start = pos;
    while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') {
        ++pos;
    }
    if (pos == start || (pos - start > 1u && s[start] == '0')) {
        return JsonIntParseStatus::syntax;
    }
    if (pos < s.size() && (s[pos] == '.' || s[pos] == 'e' || s[pos] == 'E')) {
        return JsonIntParseStatus::syntax;
    }
    std::uint32_t val = 0u;
    const auto res = std::from_chars(s.data() + start, s.data() + pos, val);
    if (res.ec == std::errc::result_out_of_range) {
        return JsonIntParseStatus::out_of_range;
    }
    if (res.ec != std::errc{} || res.ptr != s.data() + pos) {
        return JsonIntParseStatus::syntax;
    }
    out = val;
    return JsonIntParseStatus::ok;
}

struct TempWriteGuard {
    std::filesystem::path file{};
    ~TempWriteGuard() {
        if (!file.empty()) {
            std::error_code ec;
            std::filesystem::remove(file, ec);
        }
    }
};

ClassicUserConfigError set_error(
    ClassicUserConfigError code,
    std::string_view msg,
    std::string* error_out) {
    if (error_out != nullptr) {
        *error_out = std::string(msg);
    }
    return code;
}

ClassicUserConfigError write_bytes_atomic_file(
    const std::filesystem::path& path,
    std::string_view bytes,
    std::string_view temp_prefix,
    std::string* error_out) {
    if (path.empty() || path.filename().empty()) {
        return set_error(ClassicUserConfigError::io_error, "Invalid config destination path", error_out);
    }
    try {
        std::error_code ec;
        if (std::filesystem::is_directory(path, ec)) {
            return set_error(ClassicUserConfigError::io_error, "Config destination is a directory", error_out);
        }
        const auto parent = path.has_parent_path() ? path.parent_path() : std::filesystem::path(".");
        if (!std::filesystem::exists(parent, ec)) {
            if (!std::filesystem::create_directories(parent, ec) || ec) {
                return set_error(ClassicUserConfigError::io_error,
                                 "Cannot create parent directory for config", error_out);
            }
        } else if (!std::filesystem::is_directory(parent, ec)) {
            return set_error(ClassicUserConfigError::io_error,
                             "Config parent path exists and is not a directory", error_out);
        }

        TempWriteGuard guard;
        static std::atomic<std::uint64_t> seq{0u};
        bool created_temp = false;
        for (unsigned attempt = 0u; attempt < 32u; ++attempt) {
            const auto suffix =
                std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
                "-" + std::to_string(seq.fetch_add(1u, std::memory_order_relaxed));
            const auto candidate_tmp = parent / (std::string(temp_prefix) + suffix);
            if (!std::filesystem::exists(candidate_tmp, ec)) {
                guard.file = candidate_tmp;
                created_temp = true;
                break;
            }
        }
        if (!created_temp) {
            return set_error(ClassicUserConfigError::io_error,
                             "Failed to allocate temporary config filename", error_out);
        }

        {
            std::ofstream out(guard.file, std::ios::binary | std::ios::trunc);
            if (!out) {
                return set_error(ClassicUserConfigError::io_error, "Cannot open temp config file", error_out);
            }
            if (!bytes.empty()) {
                out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            }
            out.flush();
            out.close();
            if (!out) {
                return set_error(ClassicUserConfigError::io_error, "Failed writing temp config file", error_out);
            }
        }

#ifdef _WIN32
        if (!MoveFileExW(guard.file.c_str(), path.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            return set_error(ClassicUserConfigError::io_error,
                             "Atomic MoveFileExW replace failed", error_out);
        }
        guard.file.clear();
#else
        std::filesystem::rename(guard.file, path, ec);
        if (ec) {
            return set_error(ClassicUserConfigError::io_error, "Atomic rename failed", error_out);
        }
        guard.file.clear();
#endif
        if (error_out != nullptr) {
            error_out->clear();
        }
        return ClassicUserConfigError::ok;
    } catch (const std::filesystem::filesystem_error&) {
        return set_error(ClassicUserConfigError::io_error, "Filesystem error writing config", error_out);
    } catch (const std::ios_base::failure&) {
        return set_error(ClassicUserConfigError::io_error, "Stream error writing config", error_out);
    }
}

std::optional<std::string> read_process_env(const char* ascii_name) {
#ifdef _WIN32
    if (ascii_name == nullptr || *ascii_name == '\0') {
        return std::nullopt;
    }
    std::wstring wname;
    for (const char* p = ascii_name; *p != '\0'; ++p) {
        wname.push_back(static_cast<wchar_t>(static_cast<unsigned char>(*p)));
    }
    const DWORD needed = GetEnvironmentVariableW(wname.c_str(), nullptr, 0u);
    if (needed == 0u) {
        return std::nullopt;
    }
    std::wstring wval(needed, L'\0');
    const DWORD got = GetEnvironmentVariableW(wname.c_str(), wval.data(), needed);
    if (got == 0u || got >= needed) {
        return std::nullopt;
    }
    wval.resize(got);
    if (wval.empty()) {
        return std::nullopt;
    }
    const int utf8_len = WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, wval.data(), static_cast<int>(wval.size()),
        nullptr, 0, nullptr, nullptr);
    if (utf8_len <= 0) {
        return std::nullopt;
    }
    std::string utf8(static_cast<std::size_t>(utf8_len), '\0');
    if (WideCharToMultiByte(
            CP_UTF8, WC_ERR_INVALID_CHARS, wval.data(), static_cast<int>(wval.size()),
            utf8.data(), utf8_len, nullptr, nullptr) <= 0) {
        return std::nullopt;
    }
    return utf8;
#else
    if (ascii_name == nullptr || *ascii_name == '\0') {
        return std::nullopt;
    }
    const char* val = std::getenv(ascii_name);
    if (val == nullptr || *val == '\0') {
        return std::nullopt;
    }
    return std::string(val);
#endif
}

std::filesystem::path detect_executable_dir(const char* argv0) {
#ifdef _WIN32
    std::wstring buf(512u, L'\0');
    for (;;) {
        const DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (len == 0u) {
            break;
        }
        if (len < buf.size() - 1u) {
            buf.resize(len);
            return std::filesystem::path(buf).parent_path();
        }
        if (buf.size() >= 32768u) {
            break;
        }
        buf.resize(buf.size() * 2u);
    }
#else
    std::error_code ec;
    const auto exe = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (!ec && !exe.empty()) {
        return exe.parent_path();
    }
#endif
    if (argv0 != nullptr && *argv0 != '\0') {
        std::error_code ec;
        const auto p = std::filesystem::u8path(argv0);
        if (p.has_parent_path()) {
            const auto abs_p = std::filesystem::weakly_canonical(p.parent_path(), ec);
            return ec ? p.parent_path() : abs_p;
        }
    }
    std::error_code ec;
    return std::filesystem::current_path(ec);
}

bool ends_with(std::string_view text, std::string_view suffix) noexcept {
    return text.size() >= suffix.size() &&
           text.substr(text.size() - suffix.size()) == suffix;
}

std::string ascii_lower(std::string_view text) {
    std::string out(text);
    for (char& ch : out) {
        if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    return out;
}

bool has_extension_ci(const std::filesystem::path& p, std::string_view ext) {
    return ascii_lower(p.extension().u8string()) == ext;
}

bool is_directory_safe(const std::filesystem::path& p) noexcept {
    if (p.empty()) {
        return false;
    }
    std::error_code ec;
    return std::filesystem::is_directory(p, ec);
}

bool is_regular_file_safe(const std::filesystem::path& p) noexcept {
    if (p.empty()) {
        return false;
    }
    std::error_code ec;
    return std::filesystem::is_regular_file(p, ec);
}

std::filesystem::path normalize_candidate_path(const std::filesystem::path& p) {
    if (p.empty()) {
        return {};
    }
    std::error_code ec;
    const auto canon = std::filesystem::weakly_canonical(p, ec);
    if (!ec && !canon.empty()) {
        return canon;
    }
    return p.lexically_normal();
}

void push_unique_candidate(
    std::vector<std::filesystem::path>& roots,
    std::vector<ClassicContentSourceKind>& sources,
    const std::filesystem::path& candidate,
    ClassicContentSourceKind source) {
    if (candidate.empty()) {
        return;
    }
    const auto norm = normalize_candidate_path(candidate);
    for (const auto& existing : roots) {
        if (existing == norm) {
            return;
        }
    }
    roots.push_back(norm);
    sources.push_back(source);
}

bool inspect_pack_directory(
    const std::filesystem::path& dir,
    ClassicContentSourceKind source,
    ClassicDiscoveredPackEntry& out_entry) {
    if (!is_directory_safe(dir)) {
        return false;
    }
    const auto manifest_a = dir / "manifest.json";
    const auto manifest_b = dir / "mod_manifest.json";
    const auto story_pack = dir / "story_pack.json";
    const auto audio_pack = dir / "audio_pack";
    const auto shaders_dir = dir / "shaders";
    const auto shader_preset = dir / "shader_preset.json";
    const auto rules_json = dir / "rules.json";
    const auto sample_rules = dir / "sample_rules.json";

    const bool has_manifest_a = is_regular_file_safe(manifest_a);
    const bool has_manifest_b = is_regular_file_safe(manifest_b);
    const bool has_story = is_regular_file_safe(story_pack);
    const bool has_audio = is_directory_safe(audio_pack);
    const bool has_shaders = is_directory_safe(shaders_dir) || is_regular_file_safe(shader_preset);
    const bool has_rules = is_regular_file_safe(rules_json) || is_regular_file_safe(sample_rules);

    if (!has_manifest_a && !has_manifest_b && !has_story && !has_audio && !has_rules) {
        return false;
    }
    out_entry = ClassicDiscoveredPackEntry{};
    out_entry.pack_id = dir.filename().u8string();
    if (out_entry.pack_id.empty()) {
        out_entry.pack_id = "content_root";
    }
    out_entry.source = source;
    out_entry.root_dir = dir;
    if (has_manifest_a) {
        out_entry.manifest_path = manifest_a;
    } else if (has_manifest_b) {
        out_entry.manifest_path = manifest_b;
    }
    out_entry.has_story_pack = has_story;
    out_entry.has_audio_pack = has_audio;
    out_entry.has_shaders = has_shaders;
    out_entry.has_rules = has_rules;
    return true;
}

bool resolve_sprite_pack_candidate(
    const std::filesystem::path& candidate,
    std::filesystem::path& out_dir,
    std::filesystem::path& out_manifest) {
    if (candidate.empty()) {
        return false;
    }
    if (is_directory_safe(candidate)) {
        const auto norm_dir = normalize_candidate_path(candidate);
        const auto sprite_manifest = norm_dir / "sprite_pack.json";
        if (is_regular_file_safe(sprite_manifest)) {
            out_dir = norm_dir;
            out_manifest = sprite_manifest;
            return true;
        }
        const auto generic_manifest = norm_dir / "manifest.json";
        if (is_regular_file_safe(generic_manifest)) {
            out_dir = norm_dir;
            out_manifest = generic_manifest;
            return true;
        }
        return false;
    }
    if (is_regular_file_safe(candidate) && has_extension_ci(candidate, ".json")) {
        const auto norm_file = normalize_candidate_path(candidate);
        out_manifest = norm_file;
        out_dir = norm_file.has_parent_path() ? norm_file.parent_path() : std::filesystem::path(".");
        return true;
    }
    return false;
}

std::filesystem::path find_nes_rom_in_dir(const std::filesystem::path& dir) {
    if (!is_directory_safe(dir)) {
        return {};
    }
    const auto preferred = dir / "Japanese-base-md5-77012436.nes";
    if (is_regular_file_safe(preferred)) {
        return normalize_candidate_path(preferred);
    }
    std::vector<std::filesystem::path> nes_files;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (ec) {
            break;
        }
        if (entry.is_regular_file(ec) && has_extension_ci(entry.path(), ".nes")) {
            nes_files.push_back(entry.path());
        }
    }
    if (nes_files.empty()) {
        return {};
    }
    std::sort(nes_files.begin(), nes_files.end(),
              [](const std::filesystem::path& a, const std::filesystem::path& b) {
                  return a.filename().u8string() < b.filename().u8string();
              });
    return normalize_candidate_path(nes_files.front());
}

std::string wrap_ltr_isolate(std::string_view text) {
    // U+2066 LEFT-TO-RIGHT ISOLATE ... U+2069 POP DIRECTIONAL ISOLATE
    std::string out;
    out.reserve(text.size() + 6u);
    out += "\xE2\x81\xA6";
    out.append(text);
    out += "\xE2\x81\xA9";
    return out;
}

struct TrilingualConfigText {
    std::string_view en{};
    std::string_view ar{};
    std::string_view ja{};
};

struct FirstRunPromptStringTable {
    std::array<std::string_view, 3> language_options{};
    TrilingualConfigText title{};
    TrilingualConfigText subtitle{};
    TrilingualConfigText aspect_prefix{};
    TrilingualConfigText weather_on{};
    TrilingualConfigText weather_off{};
    TrilingualConfigText content_prefix{};
    TrilingualConfigText content_minimal{};
    TrilingualConfigText save_dir_prefix{};
    TrilingualConfigText confirm_suffix{};
};

constexpr FirstRunPromptStringTable kFirstRunPromptStrings{
    {
        "English",
        "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9",
        "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E"
    },
    {
        "First-Run Setup",
        "\xD8\xA5\xD8\xB9\xD8\xAF\xD8\xA7\xD8\xAF \xD8\xA7\xD9\x84\xD8\xAA\xD8\xB4\xD8\xBA\xD9\x8A\xD9\x84 \xD8\xA7\xD9\x84\xD8\xA3\xD9\x88\xD9\x84",
        "\xE5\x88\x9D\xE5\x9B\x9E\xE8\xB5\xB7\xE5\x8B\x95\xE8\xA8\xAD\xE5\xAE\x9A"
    },
    {
        "Choose language, display aspect, and save folder.",
        "\xD8\xA7\xD8\xAE\xD8\xAA\xD8\xB1 \xD8\xA7\xD9\x84\xD9\x84\xD8\xBA\xD8\xA9 \xD9\x88\xD9\x86\xD8\xB3\xD8\xA8\xD8\xA9 \xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xB6 \xD9\x88\xD9\x85\xD8\xAC\xD9\x84\xD8\xAF \xD8\xA7\xD9\x84\xD8\xAD\xD9\x81\xD8\xB8.",
        "\xE8\xA8\x80\xE8\xAA\x9E\xE3\x83\xBB\xE7\x94\xBB\xE9\x9D\xA2\xE6\xAF\x94\xE7\x8E\x87\xE3\x83\xBB\xE3\x82\xBB\xE3\x83\xBC\xE3\x83\x96\xE5\x85\x88\xE3\x82\x92\xE9\x81\xB8\xE6\x8A\x9E\xE3\x81\x97\xE3\x81\xA6\xE3\x81\x8F\xE3\x81\xA0\xE3\x81\x95\xE3\x81\x84\xE3\x80\x82"
    },
    {
        "Aspect: ",
        "\xD9\x86\xD8\xB3\xD8\xA8\xD8\xA9 \xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xB6: ",
        "\xE7\x94\xBB\xE9\x9D\xA2\xE6\xAF\x94\xE7\x8E\x87: "
    },
    {
        "Weather physics: Optional ON",
        "\xD9\x81\xD9\x8A\xD8\xB2\xD9\x8A\xD8\xA7\xD8\xA1 \xD8\xA7\xD9\x84\xD8\xB7\xD9\x82\xD8\xB3: \xD9\x85\xD9\x81\xD8\xB9\xD9\x91\xD9\x84\xD8\xA9 \xD8\xA7\xD8\xAE\xD8\xAA\xD9\x8A\xD8\xA7\xD8\xB1\xD9\x8A\xD8\xA7\xD9\x8B",
        "\xE5\xA4\xA9\xE5\x80\x99\xE7\x89\xA9\xE7\x90\x86: \xE3\x82\xAA\xE3\x83\x97\xE3\x82\xB7\xE3\x83\xA7\xE3\x83\xB3 ON"
    },
    {
        "Weather physics: OFF (Classic Original)",
        "\xD9\x81\xD9\x8A\xD8\xB2\xD9\x8A\xD8\xA7\xD8\xA1 \xD8\xA7\xD9\x84\xD8\xB7\xD9\x82\xD8\xB3: \xD9\x85\xD8\xB9\xD8\xB7\xD9\x84\xD8\xA9 (\xD8\xA7\xD9\x84\xD9\x86\xD9\x85\xD8\xB7 \xD8\xA7\xD9\x84\xD9\x83\xD9\x84\xD8\xA7\xD8\xB3\xD9\x8A\xD9\x83\xD9\x8A \xD8\xA7\xD9\x84\xD8\xA3\xD8\xB5\xD9\x84\xD9\x8A)",
        "\xE5\xA4\xA9\xE5\x80\x99\xE7\x89\xA9\xE7\x90\x86: OFF (\xE3\x82\xAF\xE3\x83\xA9\xE3\x82\xB7\xE3\x83\x83\xE3\x82\xAF\xE5\x8E\x9F\xE4\xBD\x9C\xE6\xBA\x96\xE6\x8B\xA0)"
    },
    {
        "Content: ",
        "\xD8\xAD\xD8\xB2\xD9\x85\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x85\xD8\xAD\xD8\xAA\xD9\x88\xD9\x89: ",
        "\xE3\x82\xB3\xE3\x83\xB3\xE3\x83\x86\xE3\x83\xB3\xE3\x83\x84: "
    },
    {
        "Content: Minimal built-in mode (no external pack found)",
        "\xD8\xA7\xD9\x84\xD9\x85\xD8\xAD\xD8\xAA\xD9\x88\xD9\x89: \xD8\xA7\xD9\x84\xD9\x88\xD8\xB6\xD8\xB9 \xD8\xA7\xD9\x84\xD8\xA3\xD8\xB3\xD8\xA7\xD8\xB3\xD9\x8A \xD8\xA7\xD9\x84\xD9\x85\xD8\xAF\xD9\x85\xD8\xAC (\xD9\x84\xD9\x85 \xD9\x8A\xD9\x8F\xD8\xB9\xD8\xAB\xD8\xB1 \xD8\xB9\xD9\x84\xD9\x89 \xD8\xAD\xD8\xB2\xD9\x85\xD8\xA9 \xD8\xAE\xD8\xA7\xD8\xB1\xD8\xAC\xD9\x8A\xD8\xA9)",
        "\xE3\x82\xB3\xE3\x83\xB3\xE3\x83\x86\xE3\x83\xB3\xE3\x83\x84: \xE6\x9C\x80\xE5\xB0\x8F\xE5\x86\x85\xE8\x94\xB5\xE3\x83\xA2\xE3\x83\xBC\xE3\x83\x89 (\xE5\xA4\x96\xE9\x83\xA8\xE3\x83\x91\xE3\x83\x83\xE3\x82\xAF\xE6\x9C\xAA\xE6\xA4\x9C\xE5\x87\xBA)"
    },
    {
        "Save Dir: ",
        "\xD9\x85\xD8\xAC\xD9\x84\xD8\xAF \xD8\xA7\xD9\x84\xD8\xAD\xD9\x81\xD8\xB8: ",
        "\xE3\x82\xBB\xE3\x83\xBC\xE3\x83\x96\xE5\x85\x88: "
    },
    {
        "Save & Continue",
        "\xD8\xAD\xD9\x81\xD8\xB8 \xD9\x88\xD9\x85\xD8\xAA\xD8\xA7\xD8\xA8\xD8\xB9\xD8\xA9",
        "\xE4\xBF\x9D\xE5\xAD\x98\xE3\x81\x97\xE3\x81\xA6\xE7\xB6\x9A\xE8\xA1\x8C"
    }
};

std::string pick_trilingual_entry(ClassicLanguage lang, const TrilingualConfigText& entry) {
    switch (lang) {
        case ClassicLanguage::english:
            return std::string(entry.en);
        case ClassicLanguage::arabic:
            return std::string(entry.ar);
        case ClassicLanguage::japanese:
            return std::string(entry.ja);
    }
    return std::string(entry.en);
}

std::string format_prefixed_rtl_safe(
    ClassicLanguage lang,
    const TrilingualConfigText& prefix,
    std::string_view value) {
    std::string out = pick_trilingual_entry(lang, prefix);
    if (lang == ClassicLanguage::arabic) {
        out += wrap_ltr_isolate(value);
    } else {
        out.append(value);
    }
    return out;
}

bool is_headless_self_check_flag(std::string_view arg) noexcept {
    return arg == "--self-check-all" ||
           arg == "--render" ||
           arg == "--render-check" ||
           arg == "--help" ||
           arg == "-h" ||
           arg == "--version" ||
           (arg.rfind("--", 0u) == 0u && ends_with(arg, "-self-check"));
}

} // namespace

std::string_view to_string(ClassicConfigStorageMode mode) noexcept {
    switch (mode) {
        case ClassicConfigStorageMode::os_config_dir:
            return "os_config_dir";
        case ClassicConfigStorageMode::portable_dir:
            return "portable_dir";
        case ClassicConfigStorageMode::explicit_path:
            return "explicit_path";
    }
    return "os_config_dir";
}

std::string_view to_string(ClassicUserConfigError err) noexcept {
    switch (err) {
        case ClassicUserConfigError::ok:
            return "ok";
        case ClassicUserConfigError::empty_input:
            return "empty_input";
        case ClassicUserConfigError::file_not_found:
            return "file_not_found";
        case ClassicUserConfigError::syntax_error:
            return "syntax_error";
        case ClassicUserConfigError::unsupported_version:
            return "unsupported_version";
        case ClassicUserConfigError::missing_field:
            return "missing_field";
        case ClassicUserConfigError::unknown_key:
            return "unknown_key";
        case ClassicUserConfigError::duplicate_key:
            return "duplicate_key";
        case ClassicUserConfigError::invalid_value:
            return "invalid_value";
        case ClassicUserConfigError::out_of_range:
            return "out_of_range";
        case ClassicUserConfigError::crc_missing:
            return "crc_missing";
        case ClassicUserConfigError::crc_mismatch:
            return "crc_mismatch";
        case ClassicUserConfigError::io_error:
            return "io_error";
    }
    return "io_error";
}

std::string_view to_string(ClassicContentSourceKind source) noexcept {
    switch (source) {
        case ClassicContentSourceKind::none:
            return "none";
        case ClassicContentSourceKind::captain_content_dir:
            return "captain_content_dir";
        case ClassicContentSourceKind::executable_dir:
            return "executable_dir";
        case ClassicContentSourceKind::sibling_analysis_dir:
            return "sibling_analysis_dir";
        case ClassicContentSourceKind::examples_dir:
            return "examples_dir";
        case ClassicContentSourceKind::user_config_override:
            return "user_config_override";
        case ClassicContentSourceKind::cli_override:
            return "cli_override";
    }
    return "none";
}

std::string_view to_string(ClassicStartupLaunchMode mode) noexcept {
    switch (mode) {
        case ClassicStartupLaunchMode::zero_cli_double_click:
            return "zero_cli_double_click";
        case ClassicStartupLaunchMode::explicit_cli_interactive:
            return "explicit_cli_interactive";
        case ClassicStartupLaunchMode::explicit_cli_headless_check:
            return "explicit_cli_headless_check";
    }
    return "zero_cli_double_click";
}

bool ClassicUserConfig::operator==(const ClassicUserConfig& other) const noexcept {
    return format_version == other.format_version &&
           language == other.language &&
           fullscreen == other.fullscreen &&
           window_scale == other.window_scale &&
           aspect_mode == other.aspect_mode &&
           master_volume == other.master_volume &&
           bgm_volume == other.bgm_volume &&
           sfx_volume == other.sfx_volume &&
           muted == other.muted &&
           shader_preset == other.shader_preset &&
           weather_physics_opt_in == other.weather_physics_opt_in &&
           save_dir == other.save_dir &&
           last_mod_pack == other.last_mod_pack &&
           first_run_completed == other.first_run_completed &&
           chr_rom_path == other.chr_rom_path &&
           texture_pack_path == other.texture_pack_path &&
           ct2_split_view_default == other.ct2_split_view_default;
}

bool ClassicUserConfig::operator!=(const ClassicUserConfig& other) const noexcept {
    return !(*this == other);
}

ClassicUserConfig make_default_classic_user_config() {
    return ClassicUserConfig{};
}

int clamp_classic_window_scale(int scale) noexcept {
    if (scale < kMinClassicWindowScale) {
        return kMinClassicWindowScale;
    }
    if (scale > kMaxClassicWindowScale) {
        return kMaxClassicWindowScale;
    }
    return scale;
}

std::uint8_t clamp_classic_audio_volume(int volume_percent) noexcept {
    if (volume_percent <= static_cast<int>(kMinClassicAudioVolume)) {
        return kMinClassicAudioVolume;
    }
    if (volume_percent >= static_cast<int>(kMaxClassicAudioVolume)) {
        return kMaxClassicAudioVolume;
    }
    return static_cast<std::uint8_t>(volume_percent);
}

bool is_valid_classic_shader_preset_id(std::string_view shader_preset) noexcept {
    return is_safe_shader_identifier(shader_preset);
}

void clamp_classic_user_config(ClassicUserConfig& config) noexcept {
    config.format_version = kClassicUserConfigFormatVersion;
    if (static_cast<std::uint8_t>(config.language) > static_cast<std::uint8_t>(ClassicLanguage::japanese)) {
        config.language = ClassicLanguage::english;
    }
    config.window_scale = clamp_classic_window_scale(config.window_scale);
    if (static_cast<std::uint8_t>(config.aspect_mode) > static_cast<std::uint8_t>(ClassicAspectMode::aspect_16_9)) {
        config.aspect_mode = ClassicAspectMode::aspect_4_3;
    }
    config.master_volume = clamp_classic_audio_volume(config.master_volume);
    config.bgm_volume = clamp_classic_audio_volume(config.bgm_volume);
    config.sfx_volume = clamp_classic_audio_volume(config.sfx_volume);
    if (!is_safe_shader_identifier(config.shader_preset)) {
        config.shader_preset = "crisp_pixel";
    }
    if (config.save_dir.size() > 1024u ||
        !is_valid_utf8(config.save_dir) ||
        has_ascii_control_chars(config.save_dir)) {
        config.save_dir.clear();
    }
    if (config.last_mod_pack.size() > 512u ||
        !is_valid_utf8(config.last_mod_pack) ||
        has_ascii_control_chars(config.last_mod_pack) ||
        contains_parent_traversal(config.last_mod_pack)) {
        config.last_mod_pack.clear();
    }
    if (!is_valid_optional_user_path(config.chr_rom_path)) {
        config.chr_rom_path.reset();
    }
    if (!is_valid_optional_user_path(config.texture_pack_path)) {
        config.texture_pack_path.reset();
    }
}

ClassicDisplayDimensions compute_classic_display_dimensions(
    ClassicAspectMode aspect_mode,
    int window_scale,
    bool fullscreen) noexcept {
    ClassicDisplayDimensions out{};
    out.aspect_mode = (static_cast<std::uint8_t>(aspect_mode) <=
                       static_cast<std::uint8_t>(ClassicAspectMode::aspect_16_9))
                          ? aspect_mode
                          : ClassicAspectMode::aspect_4_3;
    out.scale = clamp_classic_window_scale(window_scale);
    out.fullscreen = fullscreen;
    out.height = 240 * out.scale;
    if (out.aspect_mode == ClassicAspectMode::aspect_16_9) {
        // Keep exact 1280x720 at default scale 3 and even pixel widths for all scales 1..4.
        out.width = ((out.height * 16 + 9) / 18) * 2;
    } else {
        out.width = 320 * out.scale;
    }
    return out;
}

void apply_classic_display_settings(
    ClassicUserConfig& config,
    ClassicAspectMode aspect_mode,
    int window_scale,
    bool fullscreen) noexcept {
    config.aspect_mode = aspect_mode;
    config.window_scale = clamp_classic_window_scale(window_scale);
    config.fullscreen = fullscreen;
    clamp_classic_user_config(config);
}

void step_classic_window_scale(ClassicUserConfig& config, int delta) noexcept {
    const long long summed = static_cast<long long>(clamp_classic_window_scale(config.window_scale)) +
                             static_cast<long long>(delta);
    const long long clamped = std::clamp<long long>(
        summed, kMinClassicWindowScale, kMaxClassicWindowScale);
    config.window_scale = static_cast<int>(clamped);
}

bool apply_classic_shader_preset(ClassicUserConfig& config, std::string_view shader_preset) {
    if (!is_valid_classic_shader_preset_id(shader_preset)) {
        return false;
    }
    config.shader_preset = std::string(shader_preset);
    return true;
}

void apply_classic_audio_settings(
    ClassicUserConfig& config,
    std::uint8_t master_volume,
    std::uint8_t bgm_volume,
    std::uint8_t sfx_volume,
    bool muted) noexcept {
    config.master_volume = clamp_classic_audio_volume(master_volume);
    config.bgm_volume = clamp_classic_audio_volume(bgm_volume);
    config.sfx_volume = clamp_classic_audio_volume(sfx_volume);
    config.muted = muted;
}

void toggle_classic_audio_mute(ClassicUserConfig& config) noexcept {
    config.muted = !config.muted;
}

void step_classic_audio_volume(
    ClassicUserConfig& config,
    int master_delta,
    int bgm_delta,
    int sfx_delta) noexcept {
    const auto step_one = [](std::uint8_t cur, int delta) noexcept -> std::uint8_t {
        const long long base = static_cast<long long>(clamp_classic_audio_volume(cur));
        const long long next = std::clamp<long long>(
            base + static_cast<long long>(delta),
            static_cast<long long>(kMinClassicAudioVolume),
            static_cast<long long>(kMaxClassicAudioVolume));
        return static_cast<std::uint8_t>(next);
    };
    config.master_volume = step_one(config.master_volume, master_delta);
    config.bgm_volume = step_one(config.bgm_volume, bgm_delta);
    config.sfx_volume = step_one(config.sfx_volume, sfx_delta);
}

ClassicEffectiveAudioLevels compute_classic_effective_audio_levels(
    const ClassicUserConfig& config) noexcept {
    ClassicEffectiveAudioLevels out{};
    out.master_volume = clamp_classic_audio_volume(config.master_volume);
    out.bgm_volume = clamp_classic_audio_volume(config.bgm_volume);
    out.sfx_volume = clamp_classic_audio_volume(config.sfx_volume);
    out.muted = config.muted;
    if (out.muted) {
        out.effective_bgm_volume = 0u;
        out.effective_sfx_volume = 0u;
        return out;
    }
    const auto scale_pct = [master = static_cast<unsigned>(out.master_volume)](
                               std::uint8_t ch) noexcept -> std::uint8_t {
        const unsigned scaled = (master * static_cast<unsigned>(ch) + 50u) / 100u;
        return clamp_classic_audio_volume(static_cast<int>(scaled));
    };
    out.effective_bgm_volume = scale_pct(out.bgm_volume);
    out.effective_sfx_volume = scale_pct(out.sfx_volume);
    return out;
}

ClassicUserConfigError persist_classic_display_settings_atomic(
    const std::filesystem::path& path,
    ClassicAspectMode aspect_mode,
    int window_scale,
    bool fullscreen,
    std::optional<std::string_view> shader_preset,
    std::string* error_out) {
    if (path.empty() || path.filename().empty()) {
        return set_error(ClassicUserConfigError::io_error, "Invalid config destination path", error_out);
    }
    if (static_cast<std::uint8_t>(aspect_mode) >
        static_cast<std::uint8_t>(ClassicAspectMode::aspect_16_9)) {
        return set_error(ClassicUserConfigError::invalid_value, "Invalid aspect_mode enum value", error_out);
    }
    if (shader_preset.has_value() && !is_valid_classic_shader_preset_id(*shader_preset)) {
        return set_error(ClassicUserConfigError::invalid_value,
                         "shader_preset must be a safe ASCII identifier (1..64 chars)", error_out);
    }
    ClassicUserConfig next = load_and_recover_classic_user_config(path, false).config;
    apply_classic_display_settings(next, aspect_mode, window_scale, fullscreen);
    if (shader_preset.has_value()) {
        next.shader_preset = std::string(*shader_preset);
    }
    clamp_classic_user_config(next);
    return save_classic_user_config_atomic(path, next, error_out);
}

ClassicUserConfigError persist_classic_audio_settings_atomic(
    const std::filesystem::path& path,
    std::uint8_t master_volume,
    std::uint8_t bgm_volume,
    std::uint8_t sfx_volume,
    bool muted,
    std::string* error_out) {
    if (path.empty() || path.filename().empty()) {
        return set_error(ClassicUserConfigError::io_error, "Invalid config destination path", error_out);
    }
    ClassicUserConfig next = load_and_recover_classic_user_config(path, false).config;
    apply_classic_audio_settings(next, master_volume, bgm_volume, sfx_volume, muted);
    clamp_classic_user_config(next);
    return save_classic_user_config_atomic(path, next, error_out);
}

ClassicUserConfigError validate_classic_user_config(
    const ClassicUserConfig& config,
    std::string* error_out) {
    if (config.format_version != kClassicUserConfigFormatVersion) {
        return set_error(ClassicUserConfigError::unsupported_version,
                         "Unsupported classic_user_config format_version", error_out);
    }
    if (static_cast<std::uint8_t>(config.language) > static_cast<std::uint8_t>(ClassicLanguage::japanese)) {
        return set_error(ClassicUserConfigError::invalid_value,
                         "Invalid language enum value", error_out);
    }
    if (config.window_scale < kMinClassicWindowScale || config.window_scale > kMaxClassicWindowScale) {
        return set_error(ClassicUserConfigError::out_of_range,
                         "window_scale must be in 1..4", error_out);
    }
    if (static_cast<std::uint8_t>(config.aspect_mode) > static_cast<std::uint8_t>(ClassicAspectMode::aspect_16_9)) {
        return set_error(ClassicUserConfigError::invalid_value,
                         "Invalid aspect_mode enum value", error_out);
    }
    if (config.master_volume > kMaxClassicAudioVolume ||
        config.bgm_volume > kMaxClassicAudioVolume ||
        config.sfx_volume > kMaxClassicAudioVolume) {
        return set_error(ClassicUserConfigError::out_of_range,
                         "Audio volumes must be in 0..100", error_out);
    }
    if (!is_safe_shader_identifier(config.shader_preset)) {
        return set_error(ClassicUserConfigError::invalid_value,
                         "shader_preset must be a safe ASCII identifier (1..64 chars)", error_out);
    }
    if (config.save_dir.size() > 1024u ||
        !is_valid_utf8(config.save_dir) ||
        has_ascii_control_chars(config.save_dir)) {
        return set_error(ClassicUserConfigError::invalid_value,
                         "save_dir must be valid UTF-8 without control characters", error_out);
    }
    if (config.last_mod_pack.size() > 512u ||
        !is_valid_utf8(config.last_mod_pack) ||
        has_ascii_control_chars(config.last_mod_pack) ||
        contains_parent_traversal(config.last_mod_pack)) {
        return set_error(ClassicUserConfigError::invalid_value,
                         "last_mod_pack must be valid UTF-8 without control characters or '..'",
                         error_out);
    }
    if (!is_valid_optional_user_path(config.chr_rom_path)) {
        return set_error(ClassicUserConfigError::invalid_value,
                         "chr_rom_path must be a non-empty valid UTF-8 path without control characters",
                         error_out);
    }
    if (!is_valid_optional_user_path(config.texture_pack_path)) {
        return set_error(ClassicUserConfigError::invalid_value,
                         "texture_pack_path must be a non-empty valid UTF-8 path without control characters",
                         error_out);
    }
    return ClassicUserConfigError::ok;
}

std::uint32_t classic_user_config_crc32(std::string_view bytes) noexcept {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (const char ch : bytes) {
        crc ^= static_cast<unsigned char>(ch);
        for (unsigned bit = 0u; bit < 8u; ++bit) {
            crc = (crc >> 1u) ^ ((crc & 1u) != 0u ? 0xEDB88320u : 0u);
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

namespace {

std::string serialize_classic_user_config_payload_json_with_mask(
    const ClassicUserConfig& config,
    bool include_chr_rom_path,
    bool include_texture_pack_path,
    bool include_ct2_split_view_default) {
    if (validate_classic_user_config(config) != ClassicUserConfigError::ok) {
        return {};
    }
    std::string out;
    out.reserve(640u);
    out += "{\"schema\":";
    append_json_escaped(out, kClassicUserConfigSchema);
    out += ",\"format_version\":";
    out += std::to_string(config.format_version);
    out += ",\"language\":";
    append_json_escaped(out, language_code_str(config.language));
    out += ",\"fullscreen\":";
    out += config.fullscreen ? "true" : "false";
    out += ",\"window_scale\":";
    out += std::to_string(config.window_scale);
    out += ",\"aspect_mode\":";
    append_json_escaped(out, aspect_mode_code_str(config.aspect_mode));
    out += ",\"master_volume\":";
    out += std::to_string(config.master_volume);
    out += ",\"bgm_volume\":";
    out += std::to_string(config.bgm_volume);
    out += ",\"sfx_volume\":";
    out += std::to_string(config.sfx_volume);
    out += ",\"muted\":";
    out += config.muted ? "true" : "false";
    out += ",\"shader_preset\":";
    append_json_escaped(out, config.shader_preset);
    out += ",\"weather_physics_opt_in\":";
    out += config.weather_physics_opt_in ? "true" : "false";
    out += ",\"save_dir\":";
    append_json_escaped(out, config.save_dir);
    out += ",\"last_mod_pack\":";
    append_json_escaped(out, config.last_mod_pack);
    out += ",\"first_run_completed\":";
    out += config.first_run_completed ? "true" : "false";
    if (include_chr_rom_path) {
        out += ",\"chr_rom_path\":";
        if (config.chr_rom_path.has_value()) {
            append_json_escaped(out, *config.chr_rom_path);
        } else {
            out += "null";
        }
    }
    if (include_texture_pack_path) {
        out += ",\"texture_pack_path\":";
        if (config.texture_pack_path.has_value()) {
            append_json_escaped(out, *config.texture_pack_path);
        } else {
            out += "null";
        }
    }
    if (include_ct2_split_view_default) {
        out += ",\"ct2_split_view_default\":";
        out += config.ct2_split_view_default ? "true" : "false";
    }
    out.push_back('}');
    return out;
}

ClassicUserConfigError parse_classic_user_config_json_impl(
    std::string_view json_utf8,
    ClassicUserConfig& out_config,
    bool require_crc32,
    std::uint32_t* out_verified_crc32,
    std::string* error_out) {
    if (json_utf8.empty()) {
        return set_error(ClassicUserConfigError::empty_input, "Empty config JSON", error_out);
    }
    if (json_utf8.size() > kMaxClassicConfigJsonBytes) {
        return set_error(ClassicUserConfigError::out_of_range, "Config JSON exceeds max size", error_out);
    }
    if (!is_valid_utf8(json_utf8)) {
        return set_error(ClassicUserConfigError::syntax_error, "Config JSON is not valid UTF-8", error_out);
    }

    std::size_t pos = 0u;
    skip_ws(json_utf8, pos);
    if (pos >= json_utf8.size()) {
        return set_error(ClassicUserConfigError::empty_input, "Whitespace-only config JSON", error_out);
    }
    if (json_utf8[pos] != '{') {
        return set_error(ClassicUserConfigError::syntax_error, "Expected JSON object '{'", error_out);
    }
    ++pos;

    ClassicUserConfig candidate = make_default_classic_user_config();
    bool seen_schema = false;
    bool seen_version = false;
    bool seen_language = false;
    bool seen_fullscreen = false;
    bool seen_window_scale = false;
    bool seen_aspect_mode = false;
    bool seen_master_volume = false;
    bool seen_bgm_volume = false;
    bool seen_sfx_volume = false;
    bool seen_muted = false;
    bool seen_shader_preset = false;
    bool seen_weather_physics = false;
    bool seen_save_dir = false;
    bool seen_last_mod_pack = false;
    bool seen_first_run_completed = false;
    bool seen_chr_rom_path = false;
    bool seen_texture_pack_path = false;
    bool seen_ct2_split_view_default = false;
    bool seen_crc32 = false;
    std::uint32_t parsed_crc32 = 0u;

    skip_ws(json_utf8, pos);
    if (pos < json_utf8.size() && json_utf8[pos] == '}') {
        return set_error(ClassicUserConfigError::missing_field, "Empty config JSON object", error_out);
    }

    std::string key;
    std::string str_val;
    for (;;) {
        if (!parse_json_string(json_utf8, pos, key)) {
            return set_error(ClassicUserConfigError::syntax_error, "Invalid JSON key", error_out);
        }
        skip_ws(json_utf8, pos);
        if (pos >= json_utf8.size() || json_utf8[pos] != ':') {
            return set_error(ClassicUserConfigError::syntax_error, "Expected ':' after JSON key", error_out);
        }
        ++pos;

        auto mark_seen = [&](bool& flag) -> bool {
            if (flag) {
                return false;
            }
            flag = true;
            return true;
        };

        if (key == "schema") {
            if (!mark_seen(seen_schema)) {
                return set_error(ClassicUserConfigError::duplicate_key, "Duplicate key: schema", error_out);
            }
            if (!parse_json_string(json_utf8, pos, str_val)) {
                return set_error(ClassicUserConfigError::syntax_error, "Invalid string for schema", error_out);
            }
            if (str_val != kClassicUserConfigSchema) {
                return set_error(ClassicUserConfigError::unsupported_version,
                                 "Unsupported schema identifier", error_out);
            }
        } else if (key == "format_version") {
            if (!mark_seen(seen_version)) {
                return set_error(ClassicUserConfigError::duplicate_key, "Duplicate key: format_version", error_out);
            }
            std::uint32_t ver = 0u;
            const auto st = parse_json_u32_strict(json_utf8, pos, ver);
            if (st == JsonIntParseStatus::syntax) {
                return set_error(ClassicUserConfigError::syntax_error, "Invalid format_version", error_out);
            }
            if (st == JsonIntParseStatus::out_of_range || ver != kClassicUserConfigFormatVersion) {
                return set_error(ClassicUserConfigError::unsupported_version,
                                 "Unsupported format_version", error_out);
            }
            candidate.format_version = ver;
        } else if (key == "language") {
            if (!mark_seen(seen_language)) {
                return set_error(ClassicUserConfigError::duplicate_key, "Duplicate key: language", error_out);
            }
            if (!parse_json_string(json_utf8, pos, str_val)) {
                return set_error(ClassicUserConfigError::syntax_error, "Invalid string for language", error_out);
            }
            const auto parsed_lang = parse_language_code_local(str_val);
            if (!parsed_lang) {
                return set_error(ClassicUserConfigError::invalid_value, "Unsupported language value", error_out);
            }
            candidate.language = *parsed_lang;
        } else if (key == "fullscreen") {
            if (!mark_seen(seen_fullscreen)) {
                return set_error(ClassicUserConfigError::duplicate_key, "Duplicate key: fullscreen", error_out);
            }
            const auto bst = parse_json_bool_strict(json_utf8, pos, candidate.fullscreen);
            if (bst == JsonBoolParseStatus::truncated) {
                return set_error(ClassicUserConfigError::syntax_error, "Truncated boolean for fullscreen", error_out);
            }
            if (bst != JsonBoolParseStatus::ok) {
                return set_error(ClassicUserConfigError::invalid_value, "Invalid boolean for fullscreen", error_out);
            }
        } else if (key == "window_scale") {
            if (!mark_seen(seen_window_scale)) {
                return set_error(ClassicUserConfigError::duplicate_key, "Duplicate key: window_scale", error_out);
            }
            std::uint32_t v = 0u;
            const auto st = parse_json_u32_strict(json_utf8, pos, v);
            if (st == JsonIntParseStatus::syntax) {
                return set_error(ClassicUserConfigError::syntax_error, "Invalid integer for window_scale", error_out);
            }
            if (st == JsonIntParseStatus::out_of_range ||
                v < static_cast<std::uint32_t>(kMinClassicWindowScale) ||
                v > static_cast<std::uint32_t>(kMaxClassicWindowScale)) {
                return set_error(ClassicUserConfigError::out_of_range, "window_scale out of range 1..4", error_out);
            }
            candidate.window_scale = static_cast<int>(v);
        } else if (key == "aspect_mode") {
            if (!mark_seen(seen_aspect_mode)) {
                return set_error(ClassicUserConfigError::duplicate_key, "Duplicate key: aspect_mode", error_out);
            }
            if (!parse_json_string(json_utf8, pos, str_val)) {
                return set_error(ClassicUserConfigError::syntax_error, "Invalid string for aspect_mode", error_out);
            }
            const auto parsed_aspect = parse_aspect_mode_local(str_val);
            if (!parsed_aspect) {
                return set_error(ClassicUserConfigError::invalid_value, "Invalid aspect_mode value", error_out);
            }
            candidate.aspect_mode = *parsed_aspect;
        } else if (key == "master_volume" || key == "bgm_volume" || key == "sfx_volume") {
            if (key == "master_volume" && !mark_seen(seen_master_volume)) {
                return set_error(ClassicUserConfigError::duplicate_key, "Duplicate key: master_volume", error_out);
            }
            if (key == "bgm_volume" && !mark_seen(seen_bgm_volume)) {
                return set_error(ClassicUserConfigError::duplicate_key, "Duplicate key: bgm_volume", error_out);
            }
            if (key == "sfx_volume" && !mark_seen(seen_sfx_volume)) {
                return set_error(ClassicUserConfigError::duplicate_key, "Duplicate key: sfx_volume", error_out);
            }
            std::uint32_t vol = 0u;
            const auto st = parse_json_u32_strict(json_utf8, pos, vol);
            if (st == JsonIntParseStatus::syntax) {
                return set_error(ClassicUserConfigError::syntax_error, "Invalid volume integer", error_out);
            }
            if (st == JsonIntParseStatus::out_of_range || vol > kMaxClassicAudioVolume) {
                return set_error(ClassicUserConfigError::out_of_range, "Volume out of range 0..100", error_out);
            }
            if (key == "master_volume") {
                candidate.master_volume = static_cast<std::uint8_t>(vol);
            } else if (key == "bgm_volume") {
                candidate.bgm_volume = static_cast<std::uint8_t>(vol);
            } else {
                candidate.sfx_volume = static_cast<std::uint8_t>(vol);
            }
        } else if (key == "muted") {
            if (!mark_seen(seen_muted)) {
                return set_error(ClassicUserConfigError::duplicate_key, "Duplicate key: muted", error_out);
            }
            const auto bst = parse_json_bool_strict(json_utf8, pos, candidate.muted);
            if (bst == JsonBoolParseStatus::truncated) {
                return set_error(ClassicUserConfigError::syntax_error, "Truncated boolean for muted", error_out);
            }
            if (bst != JsonBoolParseStatus::ok) {
                return set_error(ClassicUserConfigError::invalid_value, "Invalid boolean for muted", error_out);
            }
        } else if (key == "shader_preset") {
            if (!mark_seen(seen_shader_preset)) {
                return set_error(ClassicUserConfigError::duplicate_key, "Duplicate key: shader_preset", error_out);
            }
            if (!parse_json_string(json_utf8, pos, candidate.shader_preset)) {
                return set_error(ClassicUserConfigError::syntax_error, "Invalid string for shader_preset", error_out);
            }
        } else if (key == "weather_physics_opt_in") {
            if (!mark_seen(seen_weather_physics)) {
                return set_error(ClassicUserConfigError::duplicate_key,
                                 "Duplicate key: weather_physics_opt_in", error_out);
            }
            const auto bst = parse_json_bool_strict(json_utf8, pos, candidate.weather_physics_opt_in);
            if (bst == JsonBoolParseStatus::truncated) {
                return set_error(ClassicUserConfigError::syntax_error,
                                 "Truncated boolean for weather_physics_opt_in", error_out);
            }
            if (bst != JsonBoolParseStatus::ok) {
                return set_error(ClassicUserConfigError::invalid_value,
                                 "Invalid boolean for weather_physics_opt_in", error_out);
            }
        } else if (key == "save_dir") {
            if (!mark_seen(seen_save_dir)) {
                return set_error(ClassicUserConfigError::duplicate_key, "Duplicate key: save_dir", error_out);
            }
            if (!parse_json_string(json_utf8, pos, candidate.save_dir)) {
                return set_error(ClassicUserConfigError::syntax_error, "Invalid string for save_dir", error_out);
            }
        } else if (key == "last_mod_pack") {
            if (!mark_seen(seen_last_mod_pack)) {
                return set_error(ClassicUserConfigError::duplicate_key, "Duplicate key: last_mod_pack", error_out);
            }
            if (!parse_json_string(json_utf8, pos, candidate.last_mod_pack)) {
                return set_error(ClassicUserConfigError::syntax_error, "Invalid string for last_mod_pack", error_out);
            }
        } else if (key == "first_run_completed") {
            if (!mark_seen(seen_first_run_completed)) {
                return set_error(ClassicUserConfigError::duplicate_key,
                                 "Duplicate key: first_run_completed", error_out);
            }
            const auto bst = parse_json_bool_strict(json_utf8, pos, candidate.first_run_completed);
            if (bst == JsonBoolParseStatus::truncated) {
                return set_error(ClassicUserConfigError::syntax_error,
                                 "Truncated boolean for first_run_completed", error_out);
            }
            if (bst != JsonBoolParseStatus::ok) {
                return set_error(ClassicUserConfigError::invalid_value,
                                 "Invalid boolean for first_run_completed", error_out);
            }
        } else if (key == "chr_rom_path") {
            if (!mark_seen(seen_chr_rom_path)) {
                return set_error(ClassicUserConfigError::duplicate_key,
                                 "Duplicate key: chr_rom_path", error_out);
            }
            const auto nst = parse_json_nullable_string_strict(json_utf8, pos, candidate.chr_rom_path);
            if (nst == JsonNullableStringStatus::syntax_error) {
                return set_error(ClassicUserConfigError::syntax_error,
                                 "Invalid value syntax for chr_rom_path", error_out);
            }
            if (nst != JsonNullableStringStatus::ok) {
                return set_error(ClassicUserConfigError::invalid_value,
                                 "Invalid value type for chr_rom_path", error_out);
            }
        } else if (key == "texture_pack_path") {
            if (!mark_seen(seen_texture_pack_path)) {
                return set_error(ClassicUserConfigError::duplicate_key,
                                 "Duplicate key: texture_pack_path", error_out);
            }
            const auto nst = parse_json_nullable_string_strict(json_utf8, pos, candidate.texture_pack_path);
            if (nst == JsonNullableStringStatus::syntax_error) {
                return set_error(ClassicUserConfigError::syntax_error,
                                 "Invalid value syntax for texture_pack_path", error_out);
            }
            if (nst != JsonNullableStringStatus::ok) {
                return set_error(ClassicUserConfigError::invalid_value,
                                 "Invalid value type for texture_pack_path", error_out);
            }
        } else if (key == "ct2_split_view_default") {
            if (!mark_seen(seen_ct2_split_view_default)) {
                return set_error(ClassicUserConfigError::duplicate_key,
                                 "Duplicate key: ct2_split_view_default", error_out);
            }
            const auto bst = parse_json_bool_strict(json_utf8, pos, candidate.ct2_split_view_default);
            if (bst == JsonBoolParseStatus::truncated) {
                return set_error(ClassicUserConfigError::syntax_error,
                                 "Truncated boolean for ct2_split_view_default", error_out);
            }
            if (bst != JsonBoolParseStatus::ok) {
                return set_error(ClassicUserConfigError::invalid_value,
                                 "Invalid boolean for ct2_split_view_default", error_out);
            }
        } else if (key == "crc32") {
            if (!mark_seen(seen_crc32)) {
                return set_error(ClassicUserConfigError::duplicate_key, "Duplicate key: crc32", error_out);
            }
            if (!parse_json_string(json_utf8, pos, str_val)) {
                return set_error(ClassicUserConfigError::syntax_error, "Invalid string for crc32", error_out);
            }
            if (!parse_hex_u32_flexible(str_val, parsed_crc32)) {
                return set_error(ClassicUserConfigError::crc_mismatch, "Malformed crc32 hex digest", error_out);
            }
        } else {
            return set_error(ClassicUserConfigError::unknown_key, "Unknown key in config JSON", error_out);
        }

        skip_ws(json_utf8, pos);
        if (pos >= json_utf8.size()) {
            return set_error(ClassicUserConfigError::syntax_error, "Truncated config JSON", error_out);
        }
        if (json_utf8[pos] == ',') {
            ++pos;
            continue;
        }
        if (json_utf8[pos] == '}') {
            ++pos;
            break;
        }
        return set_error(ClassicUserConfigError::syntax_error, "Expected ',' or '}' in JSON object", error_out);
    }

    skip_ws(json_utf8, pos);
    if (pos != json_utf8.size()) {
        return set_error(ClassicUserConfigError::syntax_error, "Trailing data after JSON object", error_out);
    }

    if (!seen_schema || !seen_version || !seen_language || !seen_fullscreen ||
        !seen_window_scale || !seen_aspect_mode || !seen_master_volume ||
        !seen_bgm_volume || !seen_sfx_volume || !seen_muted ||
        !seen_shader_preset || !seen_weather_physics || !seen_save_dir ||
        !seen_last_mod_pack || !seen_first_run_completed) {
        return set_error(ClassicUserConfigError::missing_field,
                         "Missing required field in classic_user_config.json", error_out);
    }

    std::string val_err;
    const auto val_code = validate_classic_user_config(candidate, &val_err);
    if (val_code != ClassicUserConfigError::ok) {
        return set_error(val_code, val_err, error_out);
    }

    const std::string canonical_payload = serialize_classic_user_config_payload_json_with_mask(
        candidate, seen_chr_rom_path, seen_texture_pack_path, seen_ct2_split_view_default);
    const std::uint32_t expected_crc = classic_user_config_crc32(canonical_payload);

    if (require_crc32) {
        if (!seen_crc32) {
            return set_error(ClassicUserConfigError::crc_missing, "Missing crc32 integrity field", error_out);
        }
        if (parsed_crc32 != expected_crc) {
            return set_error(ClassicUserConfigError::crc_mismatch,
                             "CRC32 checksum mismatch in classic_user_config.json", error_out);
        }
    } else if (seen_crc32) {
        if (parsed_crc32 != expected_crc) {
            return set_error(ClassicUserConfigError::crc_mismatch,
                             "CRC32 checksum mismatch in classic_user_config.json", error_out);
        }
    }

    if (out_verified_crc32 != nullptr) {
        *out_verified_crc32 = expected_crc;
    }
    out_config = std::move(candidate);
    if (error_out != nullptr) {
        error_out->clear();
    }
    return ClassicUserConfigError::ok;
}

} // namespace

std::string serialize_classic_user_config_payload_json(const ClassicUserConfig& config) {
    return serialize_classic_user_config_payload_json_with_mask(config, true, true, true);
}

std::string serialize_classic_user_config_json(const ClassicUserConfig& config) {
    const std::string payload = serialize_classic_user_config_payload_json(config);
    if (payload.empty()) {
        return {};
    }
    const std::uint32_t crc = classic_user_config_crc32(payload);
    std::string out;
    out.reserve(payload.size() + 32u);
    // Insert `"crc32":"xxxxxxxx"` right before the closing brace.
    out.append(payload, 0u, payload.size() - 1u);
    out += ",\"crc32\":\"";
    out += format_hex_u32(crc);
    out += "\"}\n";
    return out;
}

ClassicUserConfigError parse_classic_user_config_json(
    std::string_view json_utf8,
    ClassicUserConfig& out_config,
    bool require_crc32,
    std::string* error_out) {
    return parse_classic_user_config_json_impl(json_utf8, out_config, require_crc32, nullptr, error_out);
}

ClassicUserConfigError save_classic_user_config_atomic(
    const std::filesystem::path& path,
    const ClassicUserConfig& config,
    std::string* error_out) {
    std::string val_err;
    const auto val_code = validate_classic_user_config(config, &val_err);
    if (val_code != ClassicUserConfigError::ok) {
        return set_error(val_code, val_err, error_out);
    }
    if (path.empty() || path.filename().empty()) {
        return set_error(ClassicUserConfigError::io_error, "Invalid config destination path", error_out);
    }

    const std::string json_bytes = serialize_classic_user_config_json(config);
    if (json_bytes.empty()) {
        return set_error(ClassicUserConfigError::invalid_value, "Failed to serialize config JSON", error_out);
    }
    return write_bytes_atomic_file(path, json_bytes, ".classic_user_config.tmp.", error_out);
}

ClassicUserConfigError load_classic_user_config_strict(
    const std::filesystem::path& path,
    ClassicUserConfig& out_config,
    std::uint32_t* out_crc32,
    std::string* error_out) {
    if (path.empty()) {
        return set_error(ClassicUserConfigError::file_not_found, "Empty config path", error_out);
    }
    try {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) {
            return set_error(ClassicUserConfigError::file_not_found, "Config file does not exist", error_out);
        }
        if (!std::filesystem::is_regular_file(path, ec)) {
            return set_error(ClassicUserConfigError::io_error, "Config path is not a regular file", error_out);
        }
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        if (!in) {
            return set_error(ClassicUserConfigError::io_error, "Cannot open config file", error_out);
        }
        const auto sz = in.tellg();
        if (sz < 0) {
            return set_error(ClassicUserConfigError::io_error, "Cannot stat config file size", error_out);
        }
        if (sz == 0) {
            return set_error(ClassicUserConfigError::empty_input, "Config file is empty", error_out);
        }
        if (static_cast<std::uint64_t>(sz) > kMaxClassicConfigJsonBytes) {
            return set_error(ClassicUserConfigError::out_of_range, "Config file exceeds max bytes", error_out);
        }
        std::string raw(static_cast<std::size_t>(sz), '\0');
        in.seekg(0);
        in.read(raw.data(), static_cast<std::streamsize>(raw.size()));
        if (!in) {
            return set_error(ClassicUserConfigError::io_error, "Failed reading config file", error_out);
        }

        ClassicUserConfig parsed = make_default_classic_user_config();
        std::string parse_err;
        std::uint32_t verified_crc = 0u;
        const auto err = parse_classic_user_config_json_impl(raw, parsed, true, &verified_crc, &parse_err);
        if (err != ClassicUserConfigError::ok) {
            return set_error(err, parse_err, error_out);
        }

        if (out_crc32 != nullptr) {
            *out_crc32 = verified_crc;
        }
        out_config = std::move(parsed);
        if (error_out != nullptr) {
            error_out->clear();
        }
        return ClassicUserConfigError::ok;
    } catch (const std::filesystem::filesystem_error&) {
        return set_error(ClassicUserConfigError::io_error, "Filesystem error reading config", error_out);
    } catch (const std::ios_base::failure&) {
        return set_error(ClassicUserConfigError::io_error, "Stream error reading config", error_out);
    }
}

std::filesystem::path classic_user_config_backup_path(const std::filesystem::path& config_path) {
    if (config_path.empty()) {
        return {};
    }
    std::filesystem::path bak = config_path;
    bak += ".bak";
    return bak;
}

ClassicUserConfigError backup_corrupt_classic_user_config(
    const std::filesystem::path& config_path,
    std::filesystem::path* out_backup_path,
    std::string* error_out) {
    if (config_path.empty() || config_path.filename().empty()) {
        return set_error(ClassicUserConfigError::file_not_found, "Empty config path", error_out);
    }
    if (!is_regular_file_safe(config_path)) {
        return set_error(ClassicUserConfigError::file_not_found,
                         "Corrupt config path is not a regular file", error_out);
    }
    try {
        std::error_code ec;
        const auto sz = std::filesystem::file_size(config_path, ec);
        if (ec) {
            return set_error(ClassicUserConfigError::io_error, "Cannot stat corrupt config file", error_out);
        }
        constexpr std::uintmax_t kMaxBackupBytes = 4u * kMaxClassicConfigJsonBytes;
        const std::size_t to_read = static_cast<std::size_t>(std::min<std::uintmax_t>(sz, kMaxBackupBytes));
        std::string raw(to_read, '\0');
        if (to_read > 0u) {
            std::ifstream in(config_path, std::ios::binary);
            if (!in) {
                return set_error(ClassicUserConfigError::io_error, "Cannot open corrupt config file", error_out);
            }
            in.read(raw.data(), static_cast<std::streamsize>(to_read));
            if (!in && !in.eof()) {
                return set_error(ClassicUserConfigError::io_error, "Failed reading corrupt config file", error_out);
            }
            raw.resize(static_cast<std::size_t>(in.gcount()));
        }
        const std::filesystem::path bak_path = classic_user_config_backup_path(config_path);
        const auto write_err = write_bytes_atomic_file(
            bak_path, raw, ".classic_user_config_bak.tmp.", error_out);
        if (write_err != ClassicUserConfigError::ok) {
            return write_err;
        }
        if (out_backup_path != nullptr) {
            *out_backup_path = bak_path;
        }
        return ClassicUserConfigError::ok;
    } catch (const std::filesystem::filesystem_error&) {
        return set_error(ClassicUserConfigError::io_error, "Filesystem error backing up corrupt config", error_out);
    } catch (const std::ios_base::failure&) {
        return set_error(ClassicUserConfigError::io_error, "Stream error backing up corrupt config", error_out);
    }
}

ClassicUserConfigLoadResult load_and_recover_classic_user_config(
    const std::filesystem::path& path,
    bool persist_recovered_defaults) {
    ClassicUserConfigLoadResult res{};
    res.config = make_default_classic_user_config();
    res.config_path = path;

    ClassicUserConfig loaded = make_default_classic_user_config();
    std::uint32_t crc = 0u;
    std::string err_msg;
    const auto err = load_classic_user_config_strict(path, loaded, &crc, &err_msg);
    res.status = err;
    if (err == ClassicUserConfigError::ok) {
        res.config = std::move(loaded);
        res.loaded_from_disk = true;
        res.used_fallback_defaults = false;
        res.verified_crc32 = crc;
        res.diagnostic.clear();
        return res;
    }

    res.config = make_default_classic_user_config();
    res.loaded_from_disk = false;
    res.used_fallback_defaults = true;
    res.verified_crc32 = 0u;
    res.diagnostic = std::move(err_msg);

    if (err != ClassicUserConfigError::file_not_found && is_regular_file_safe(path)) {
        std::filesystem::path bak_path{};
        if (backup_corrupt_classic_user_config(path, &bak_path) == ClassicUserConfigError::ok) {
            res.corrupt_backup_created = true;
            res.backup_path = std::move(bak_path);
        }
        if (persist_recovered_defaults &&
            save_classic_user_config_atomic(path, res.config) == ClassicUserConfigError::ok) {
            res.recovered_defaults_persisted = true;
        }
    }
    return res;
}

ClassicUserConfigLoadResult load_classic_user_config_with_fallback(
    const std::filesystem::path& path) {
    return load_and_recover_classic_user_config(path, true);
}

ClassicPcDiscoveryEnvironment capture_host_pc_discovery_environment(const char* argv0) {
    ClassicPcDiscoveryEnvironment env{};
    env.executable_dir = detect_executable_dir(argv0);
    std::error_code ec;
    env.current_working_dir = std::filesystem::current_path(ec);
    env.captain_content_dir_env = read_process_env("CAPTAIN_CONTENT_DIR");
    env.appdata_env = read_process_env("APPDATA");
    env.localappdata_env = read_process_env("LOCALAPPDATA");
    env.xdg_config_home_env = read_process_env("XDG_CONFIG_HOME");
    env.xdg_data_home_env = read_process_env("XDG_DATA_HOME");
    env.home_env = read_process_env("HOME");
    if (!env.home_env) {
        env.home_env = read_process_env("USERPROFILE");
    }
    return env;
}

ClassicConfigStorageResolution resolve_classic_config_storage_path(
    const ClassicPcDiscoveryEnvironment& env,
    const std::optional<std::filesystem::path>& explicit_config_path) {
    ClassicConfigStorageResolution out{};
    if (explicit_config_path && !explicit_config_path->empty()) {
        out.mode = ClassicConfigStorageMode::explicit_path;
        out.config_file = *explicit_config_path;
        out.config_dir = explicit_config_path->has_parent_path()
                             ? explicit_config_path->parent_path()
                             : std::filesystem::path(".");
        return out;
    }

    const std::filesystem::path base_exe_dir =
        !env.executable_dir.empty() ? env.executable_dir
        : (!env.current_working_dir.empty() ? env.current_working_dir : std::filesystem::path("."));

    const bool has_portable_marker =
        is_regular_file_safe(base_exe_dir / "portable.txt") ||
        is_regular_file_safe(base_exe_dir / "classic_portable.flag") ||
        is_regular_file_safe(base_exe_dir / kClassicUserConfigFilename);
    out.portable_marker_detected = has_portable_marker;

    if (env.prefer_portable || env.portable_flag_override || has_portable_marker) {
        out.mode = ClassicConfigStorageMode::portable_dir;
        out.config_dir = base_exe_dir;
        out.config_file = out.config_dir / kClassicUserConfigFilename;
        return out;
    }

    std::filesystem::path os_dir;
    if (env.appdata_env && !env.appdata_env->empty()) {
        os_dir = std::filesystem::u8path(*env.appdata_env) / "CaptainMajid";
    } else if (env.localappdata_env && !env.localappdata_env->empty()) {
        os_dir = std::filesystem::u8path(*env.localappdata_env) / "CaptainMajid";
    } else if (env.xdg_config_home_env && !env.xdg_config_home_env->empty()) {
        os_dir = std::filesystem::u8path(*env.xdg_config_home_env) / "captain-majid";
    } else if (env.home_env && !env.home_env->empty()) {
#ifdef _WIN32
        os_dir = std::filesystem::u8path(*env.home_env) / "AppData" / "Roaming" / "CaptainMajid";
#else
        os_dir = std::filesystem::u8path(*env.home_env) / ".config" / "captain-majid";
#endif
    } else {
        out.mode = ClassicConfigStorageMode::portable_dir;
        out.config_dir = base_exe_dir;
        out.config_file = out.config_dir / kClassicUserConfigFilename;
        return out;
    }

    out.mode = ClassicConfigStorageMode::os_config_dir;
    out.config_dir = std::move(os_dir);
    out.config_file = out.config_dir / kClassicUserConfigFilename;
    return out;
}

ClassicContentDiscoveryResult discover_classic_content_and_save_roots(
    const ClassicPcDiscoveryEnvironment& env,
    const ClassicConfigStorageResolution& storage,
    const ClassicUserConfig* active_config) {
    ClassicContentDiscoveryResult res{};

    // 1. CAPTAIN_CONTENT_DIR
    if (env.captain_content_dir_env && !env.captain_content_dir_env->empty()) {
        push_unique_candidate(
            res.probed_roots, res.probed_sources,
            std::filesystem::u8path(*env.captain_content_dir_env),
            ClassicContentSourceKind::captain_content_dir);
    }

    // 2. Executable directory
    if (!env.executable_dir.empty()) {
        push_unique_candidate(
            res.probed_roots, res.probed_sources,
            env.executable_dir,
            ClassicContentSourceKind::executable_dir);
    }

    // 3. Sibling ../Captain-Majid-analysis
    if (!env.executable_dir.empty()) {
        push_unique_candidate(
            res.probed_roots, res.probed_sources,
            env.executable_dir / ".." / "Captain-Majid-analysis",
            ClassicContentSourceKind::sibling_analysis_dir);
    }
    if (!env.current_working_dir.empty()) {
        push_unique_candidate(
            res.probed_roots, res.probed_sources,
            env.current_working_dir / ".." / "Captain-Majid-analysis",
            ClassicContentSourceKind::sibling_analysis_dir);
    }

    // 4. examples/
    if (!env.executable_dir.empty()) {
        push_unique_candidate(
            res.probed_roots, res.probed_sources,
            env.executable_dir / "examples",
            ClassicContentSourceKind::examples_dir);
    }
    if (!env.current_working_dir.empty()) {
        push_unique_candidate(
            res.probed_roots, res.probed_sources,
            env.current_working_dir / "examples",
            ClassicContentSourceKind::examples_dir);
    }

    for (std::size_t idx = 0u; idx < res.probed_roots.size(); ++idx) {
        const auto& root = res.probed_roots[idx];
        const auto source = res.probed_sources[idx];
        if (!is_directory_safe(root)) {
            continue;
        }

        std::vector<std::filesystem::path> child_files;
        std::vector<std::filesystem::path> child_dirs;
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
            if (ec) {
                break;
            }
            if (entry.is_regular_file(ec)) {
                child_files.push_back(entry.path());
            } else if (entry.is_directory(ec)) {
                child_dirs.push_back(entry.path());
            }
        }
        auto by_filename = [](const std::filesystem::path& a, const std::filesystem::path& b) {
            return a.filename().u8string() < b.filename().u8string();
        };
        std::sort(child_files.begin(), child_files.end(), by_filename);
        std::sort(child_dirs.begin(), child_dirs.end(), by_filename);

        bool root_yielded_content = false;
        for (const auto& f : child_files) {
            if (has_extension_ci(f, ".cmjpack") && !res.cmjpack_path) {
                res.cmjpack_path = f;
                root_yielded_content = true;
            } else if (has_extension_ci(f, ".cmjpdist") && !res.distance_table_path) {
                res.distance_table_path = f;
                root_yielded_content = true;
            } else if (has_extension_ci(f, ".cmjball") && !res.velocity_table_path) {
                res.velocity_table_path = f;
                root_yielded_content = true;
            }
        }

        ClassicDiscoveredPackEntry root_pack{};
        if (inspect_pack_directory(root, source, root_pack)) {
            res.mod_packs.push_back(std::move(root_pack));
            root_yielded_content = true;
        }
        for (const auto& d : child_dirs) {
            ClassicDiscoveredPackEntry sub_pack{};
            if (inspect_pack_directory(d, source, sub_pack)) {
                res.mod_packs.push_back(std::move(sub_pack));
                root_yielded_content = true;
            }
        }

        if (root_yielded_content && !res.primary_content_root) {
            res.primary_content_root = root;
            res.primary_content_source = source;
        }
    }

    res.has_playable_pack = res.cmjpack_path.has_value() || !res.mod_packs.empty();
    res.fallback_minimal_mode = !res.primary_content_root.has_value();

    // Save-root discovery order:
    // 1. User config explicit save_dir override
    if (active_config != nullptr && !active_config->save_dir.empty()) {
        res.save_root = std::filesystem::u8path(active_config->save_dir);
        res.save_root_source = ClassicContentSourceKind::user_config_override;
        return res;
    }

    // 2. Existing `saves` folder across deterministic content roots
    for (std::size_t idx = 0u; idx < res.probed_roots.size(); ++idx) {
        const auto saves_cand = res.probed_roots[idx] / "saves";
        if (is_directory_safe(saves_cand)) {
            res.save_root = saves_cand;
            res.save_root_source = res.probed_sources[idx];
            return res;
        }
    }

    // 3. Graceful fallback to user storage directory `saves`
    if (!storage.config_dir.empty()) {
        res.save_root = storage.config_dir / "saves";
        res.save_root_source = (storage.mode == ClassicConfigStorageMode::portable_dir)
                                   ? ClassicContentSourceKind::executable_dir
                                   : ClassicContentSourceKind::none;
    } else if (!env.executable_dir.empty()) {
        res.save_root = env.executable_dir / "saves";
        res.save_root_source = ClassicContentSourceKind::executable_dir;
    } else {
        res.save_root = std::filesystem::path("saves");
        res.save_root_source = ClassicContentSourceKind::none;
    }
    return res;
}

ClassicLocalGraphicsSources discover_local_classic_graphics_sources(
    const ClassicPcDiscoveryEnvironment& env,
    const ClassicUserConfig* active_config,
    const ClassicGraphicsSourceOverrides& cli_overrides) {
    ClassicLocalGraphicsSources out{};
    std::filesystem::path tex_dir{};
    std::filesystem::path tex_manifest{};

    // 1. Explicit CLI overrides
    if (cli_overrides.chr_rom_path && !cli_overrides.chr_rom_path->empty() &&
        is_regular_file_safe(*cli_overrides.chr_rom_path)) {
        out.chr_rom_path = normalize_candidate_path(*cli_overrides.chr_rom_path);
        out.chr_rom_source = ClassicContentSourceKind::cli_override;
    }
    if (cli_overrides.texture_pack_path && !cli_overrides.texture_pack_path->empty() &&
        resolve_sprite_pack_candidate(*cli_overrides.texture_pack_path, tex_dir, tex_manifest)) {
        out.texture_pack_dir = std::move(tex_dir);
        out.texture_pack_manifest_path = std::move(tex_manifest);
        out.texture_pack_source = ClassicContentSourceKind::cli_override;
    }

    // 2. Saved ClassicUserConfig paths
    if (active_config != nullptr) {
        if (out.chr_rom_path.empty() && active_config->chr_rom_path &&
            !active_config->chr_rom_path->empty()) {
            const auto saved_rom = std::filesystem::u8path(*active_config->chr_rom_path);
            if (is_regular_file_safe(saved_rom)) {
                out.chr_rom_path = normalize_candidate_path(saved_rom);
                out.chr_rom_source = ClassicContentSourceKind::user_config_override;
            }
        }
        if (out.texture_pack_dir.empty() && active_config->texture_pack_path &&
            !active_config->texture_pack_path->empty()) {
            const auto saved_tex = std::filesystem::u8path(*active_config->texture_pack_path);
            if (resolve_sprite_pack_candidate(saved_tex, tex_dir, tex_manifest)) {
                out.texture_pack_dir = std::move(tex_dir);
                out.texture_pack_manifest_path = std::move(tex_manifest);
                out.texture_pack_source = ClassicContentSourceKind::user_config_override;
            }
        }
    }

    // 3. CAPTAIN_CONTENT_DIR environment variable
    if (env.captain_content_dir_env && !env.captain_content_dir_env->empty()) {
        const auto content_dir =
            normalize_candidate_path(std::filesystem::u8path(*env.captain_content_dir_env));
        if (is_directory_safe(content_dir)) {
            if (out.chr_rom_path.empty()) {
                auto rom = find_nes_rom_in_dir(content_dir);
                if (!rom.empty()) {
                    out.chr_rom_path = std::move(rom);
                    out.chr_rom_source = ClassicContentSourceKind::captain_content_dir;
                }
            }
            if (out.texture_pack_dir.empty() &&
                resolve_sprite_pack_candidate(
                    content_dir / "local_ct2_texture_pack", tex_dir, tex_manifest)) {
                out.texture_pack_dir = std::move(tex_dir);
                out.texture_pack_manifest_path = std::move(tex_manifest);
                out.texture_pack_source = ClassicContentSourceKind::captain_content_dir;
            }
        }
    }

    // 4. Executable sibling local_ct2_texture_pack / *.nes
    if (!env.executable_dir.empty()) {
        const auto exe_dir = normalize_candidate_path(env.executable_dir);
        if (is_directory_safe(exe_dir)) {
            if (out.chr_rom_path.empty()) {
                auto rom = find_nes_rom_in_dir(exe_dir);
                if (!rom.empty()) {
                    out.chr_rom_path = std::move(rom);
                    out.chr_rom_source = ClassicContentSourceKind::executable_dir;
                }
            }
            if (out.texture_pack_dir.empty() &&
                resolve_sprite_pack_candidate(
                    exe_dir / "local_ct2_texture_pack", tex_dir, tex_manifest)) {
                out.texture_pack_dir = std::move(tex_dir);
                out.texture_pack_manifest_path = std::move(tex_manifest);
                out.texture_pack_source = ClassicContentSourceKind::executable_dir;
            }
        }
    }

    // 5. Outside-Git sibling ../Captain-Majid-analysis/local_ct2_texture_pack &
    //    ../Captain-Majid-analysis/Japanese-base-md5-77012436.nes
    std::vector<std::filesystem::path> analysis_dirs;
    auto push_analysis = [&](const std::filesystem::path& base) {
        if (base.empty()) {
            return;
        }
        const auto cand = normalize_candidate_path(base / ".." / "Captain-Majid-analysis");
        for (const auto& existing : analysis_dirs) {
            if (existing == cand) {
                return;
            }
        }
        analysis_dirs.push_back(cand);
    };
    push_analysis(env.executable_dir);
    push_analysis(env.current_working_dir);

    for (const auto& analysis_dir : analysis_dirs) {
        if (!is_directory_safe(analysis_dir)) {
            continue;
        }
        if (out.chr_rom_path.empty()) {
            const auto rom = analysis_dir / "Japanese-base-md5-77012436.nes";
            if (is_regular_file_safe(rom)) {
                out.chr_rom_path = normalize_candidate_path(rom);
                out.chr_rom_source = ClassicContentSourceKind::sibling_analysis_dir;
            }
        }
        if (out.texture_pack_dir.empty() &&
            resolve_sprite_pack_candidate(
                analysis_dir / "local_ct2_texture_pack", tex_dir, tex_manifest)) {
            out.texture_pack_dir = std::move(tex_dir);
            out.texture_pack_manifest_path = std::move(tex_manifest);
            out.texture_pack_source = ClassicContentSourceKind::sibling_analysis_dir;
        }
        if (!out.chr_rom_path.empty() && !out.texture_pack_dir.empty()) {
            break;
        }
    }

    return out;
}

ClassicFirstRunPromptView build_classic_first_run_prompt_view(
    const ClassicUserConfig& config,
    const ClassicContentDiscoveryResult& discovery,
    bool visible) {
    ClassicFirstRunPromptView view{};
    view.language = config.language;
    view.right_to_left = is_classic_rtl(config.language);
    view.visible = visible;
    view.selected_language_index = static_cast<std::size_t>(config.language);
    if (view.selected_language_index > 2u) {
        view.selected_language_index = 0u;
    }

    view.language_options = {
        std::string(kFirstRunPromptStrings.language_options[0]),
        std::string(kFirstRunPromptStrings.language_options[1]),
        std::string(kFirstRunPromptStrings.language_options[2])
    };

    view.title = pick_trilingual_entry(config.language, kFirstRunPromptStrings.title);
    view.subtitle = pick_trilingual_entry(config.language, kFirstRunPromptStrings.subtitle);

    const std::string_view asp = aspect_mode_code_str(config.aspect_mode);
    view.aspect_label = format_prefixed_rtl_safe(
        config.language, kFirstRunPromptStrings.aspect_prefix, asp);

    view.weather_physics_note = pick_trilingual_entry(
        config.language,
        config.weather_physics_opt_in
            ? kFirstRunPromptStrings.weather_on
            : kFirstRunPromptStrings.weather_off);

    if (discovery.has_playable_pack && discovery.primary_content_root) {
        view.content_status_line = format_prefixed_rtl_safe(
            config.language,
            kFirstRunPromptStrings.content_prefix,
            discovery.primary_content_root->u8string());
    } else {
        view.content_status_line = pick_trilingual_entry(
            config.language, kFirstRunPromptStrings.content_minimal);
    }

    view.save_dir_line = format_prefixed_rtl_safe(
        config.language,
        kFirstRunPromptStrings.save_dir_prefix,
        discovery.save_root.u8string());

    const std::string confirm_suffix =
        pick_trilingual_entry(config.language, kFirstRunPromptStrings.confirm_suffix);
    if (config.language == ClassicLanguage::arabic) {
        view.confirm_hint = wrap_ltr_isolate("Enter / Space") + " " + confirm_suffix;
    } else {
        view.confirm_hint = "Enter / Space " + confirm_suffix;
    }
    return view;
}

void apply_classic_first_run_selection(
    ClassicUserConfig& config,
    ClassicLanguage language,
    ClassicAspectMode aspect_mode,
    bool fullscreen,
    bool weather_physics_opt_in) noexcept {
    config.language = language;
    config.aspect_mode = aspect_mode;
    config.fullscreen = fullscreen;
    config.weather_physics_opt_in = weather_physics_opt_in;
    config.first_run_completed = true;
    clamp_classic_user_config(config);
}

ClassicPcFirstRunStartupPlan resolve_classic_first_run_startup(
    const std::vector<std::string>& args,
    const ClassicPcDiscoveryEnvironment& env,
    const std::optional<std::filesystem::path>& explicit_config_path) {
    ClassicPcFirstRunStartupPlan plan{};
    ClassicPcDiscoveryEnvironment effective_env = env;

    bool cli_portable = false;
    bool cli_frontend = false;
    std::optional<std::filesystem::path> cli_config_override = explicit_config_path;
    std::optional<ClassicLanguage> cli_lang{};
    std::optional<ClassicAspectMode> cli_aspect{};
    std::optional<std::string> cli_shader{};
    std::optional<std::string> cli_save_dir{};
    std::optional<std::string> cli_mod_pack{};
    std::optional<std::string> cli_chr_rom{};
    std::optional<std::string> cli_texture_pack{};
    std::optional<std::string> cli_sprite_pack{};
    std::optional<int> cli_scale{};
    std::optional<bool> cli_fullscreen{};
    std::optional<bool> cli_muted{};
    std::optional<bool> cli_ct2_split_view{};
    bool cli_weather_physics = false;

    const std::size_t argc = args.size();
    plan.zero_cli_launch = (argc <= 1u);
    plan.explicit_cli_args = (argc > 1u);

    if (argc >= 3u && !args[1].empty() && args[1][0] != '-' &&
        (args[2] == "--first-match" || args[2] == "--resume" || args[2] == "--watch")) {
        plan.has_legacy_positional_pack_cli = true;
    }

    for (std::size_t i = 1u; i < argc; ++i) {
        const std::string_view arg = args[i];
        if (is_headless_self_check_flag(arg)) {
            plan.has_headless_flag = true;
        }
        if (arg == "--portable") {
            cli_portable = true;
        } else if (arg == "--frontend") {
            cli_frontend = true;
        } else if (arg == "--weather-physics") {
            cli_weather_physics = true;
        } else if (arg == "--fullscreen") {
            cli_fullscreen = true;
        } else if (arg == "--windowed") {
            cli_fullscreen = false;
        } else if (arg == "--no-audio" || arg == "--mute") {
            cli_muted = true;
        } else if (arg == "--config" && i + 1u < argc) {
            cli_config_override = std::filesystem::u8path(args[++i]);
        } else if ((arg == "--lang" || arg == "--language") && i + 1u < argc) {
            const auto parsed = parse_language_code_local(args[++i]);
            if (parsed) {
                cli_lang = *parsed;
            } else {
                plan.warnings.emplace_back("Ignored unrecognized --lang CLI value in startup plan");
            }
        } else if (arg == "--aspect" && i + 1u < argc) {
            const auto parsed = parse_aspect_mode_local(args[++i]);
            if (parsed) {
                cli_aspect = *parsed;
            }
        } else if (arg == "--scale" && i + 1u < argc) {
            int parsed_scale = 0;
            const std::string_view val = args[++i];
            const auto res = std::from_chars(val.data(), val.data() + val.size(), parsed_scale);
            if (res.ec == std::errc{} && res.ptr == val.data() + val.size()) {
                cli_scale = clamp_classic_window_scale(parsed_scale);
            }
        } else if (arg == "--shader" && i + 1u < argc) {
            if (is_safe_shader_identifier(args[i + 1u])) {
                cli_shader = args[i + 1u];
            }
            ++i;
        } else if (arg == "--save-dir" && i + 1u < argc) {
            cli_save_dir = args[++i];
        } else if (arg == "--mod-pack" && i + 1u < argc) {
            cli_mod_pack = args[++i];
        } else if (arg == "--chr-rom" && i + 1u < argc) {
            cli_chr_rom = args[++i];
        } else if (arg == "--texture-pack" && i + 1u < argc) {
            cli_texture_pack = args[++i];
        } else if (arg == "--sprite-pack" && i + 1u < argc) {
            cli_sprite_pack = args[++i];
        } else if (arg == "--ct2-split-view") {
            cli_ct2_split_view = true;
        } else if (arg == "--no-ct2-split-view") {
            cli_ct2_split_view = false;
        }
    }

    if (cli_portable) {
        effective_env.portable_flag_override = true;
    }

    if (plan.has_headless_flag) {
        plan.launch_mode = ClassicStartupLaunchMode::explicit_cli_headless_check;
    } else if (plan.zero_cli_launch) {
        plan.launch_mode = ClassicStartupLaunchMode::zero_cli_double_click;
    } else {
        plan.launch_mode = ClassicStartupLaunchMode::explicit_cli_interactive;
    }

    plan.storage = resolve_classic_config_storage_path(effective_env, cli_config_override);
    plan.config_load = load_classic_user_config_with_fallback(plan.storage.config_file);
    if (plan.config_load.used_fallback_defaults &&
        plan.config_load.status != ClassicUserConfigError::file_not_found &&
        !plan.config_load.diagnostic.empty()) {
        plan.warnings.push_back(plan.config_load.diagnostic);
    }

    plan.effective_config = plan.config_load.config;
    if (cli_lang) {
        plan.effective_config.language = *cli_lang;
    }
    if (cli_aspect) {
        plan.effective_config.aspect_mode = *cli_aspect;
    }
    if (cli_scale) {
        plan.effective_config.window_scale = *cli_scale;
    }
    if (cli_fullscreen.has_value()) {
        plan.effective_config.fullscreen = *cli_fullscreen;
    }
    if (cli_muted.has_value()) {
        plan.effective_config.muted = *cli_muted;
    }
    if (cli_shader) {
        plan.effective_config.shader_preset = *cli_shader;
    }
    if (cli_save_dir) {
        plan.effective_config.save_dir = *cli_save_dir;
    }
    if (cli_mod_pack) {
        plan.effective_config.last_mod_pack = *cli_mod_pack;
    }
    if (cli_weather_physics) {
        plan.effective_config.weather_physics_opt_in = true;
    }
    if (cli_chr_rom && !cli_chr_rom->empty()) {
        plan.effective_config.chr_rom_path = *cli_chr_rom;
    }
    if (cli_texture_pack && !cli_texture_pack->empty()) {
        plan.effective_config.texture_pack_path = *cli_texture_pack;
    }
    if (cli_ct2_split_view.has_value()) {
        plan.effective_config.ct2_split_view_default = *cli_ct2_split_view;
    }
    clamp_classic_user_config(plan.effective_config);

    plan.discovery = discover_classic_content_and_save_roots(
        effective_env, plan.storage, &plan.effective_config);

    ClassicGraphicsSourceOverrides cli_gfx_overrides{};
    if (cli_chr_rom && !cli_chr_rom->empty()) {
        cli_gfx_overrides.chr_rom_path = std::filesystem::u8path(*cli_chr_rom);
    }
    if (cli_texture_pack && !cli_texture_pack->empty()) {
        cli_gfx_overrides.texture_pack_path = std::filesystem::u8path(*cli_texture_pack);
    } else if (cli_sprite_pack && !cli_sprite_pack->empty()) {
        cli_gfx_overrides.texture_pack_path = std::filesystem::u8path(*cli_sprite_pack);
    }
    plan.graphics_sources = discover_local_classic_graphics_sources(
        effective_env, &plan.config_load.config, cli_gfx_overrides);

    plan.enter_frontend_menu =
        !plan.has_headless_flag && !plan.has_legacy_positional_pack_cli &&
        (plan.zero_cli_launch || cli_frontend);
    plan.show_first_run_welcome =
        plan.enter_frontend_menu && !plan.effective_config.first_run_completed;

    plan.first_run_prompt = build_classic_first_run_prompt_view(
        plan.effective_config, plan.discovery, plan.show_first_run_welcome);
    return plan;
}

ClassicPcFirstRunStartupPlan resolve_classic_first_run_startup(
    int argc,
    const char* const* argv,
    const std::optional<std::filesystem::path>& explicit_config_path) {
    std::vector<std::string> args;
    if (argc > 0 && argv != nullptr) {
        args.reserve(static_cast<std::size_t>(argc));
        for (int i = 0; i < argc; ++i) {
            args.emplace_back(argv[i] != nullptr ? argv[i] : "");
        }
    }
    const char* argv0 = (argc > 0 && argv != nullptr) ? argv[0] : nullptr;
    const auto env = capture_host_pc_discovery_environment(argv0);
    return resolve_classic_first_run_startup(args, env, explicit_config_path);
}

ClassicPcFirstRunSelfCheckReport run_classic_pc_first_run_self_check() {
    ClassicPcFirstRunSelfCheckReport rep{};
    std::uint64_t h = fnv_step(kFnvOffset64, "captain.classic.pc_first_run.v1");

    const auto def = make_default_classic_user_config();
    rep.defaults_authentic_ok =
        def.format_version == kClassicUserConfigFormatVersion &&
        def.language == ClassicLanguage::english &&
        !def.fullscreen &&
        def.window_scale == kDefaultClassicWindowScale &&
        def.aspect_mode == ClassicAspectMode::aspect_4_3 &&
        def.master_volume == 80u &&
        def.bgm_volume == 75u &&
        def.sfx_volume == 85u &&
        !def.muted &&
        def.shader_preset == "crisp_pixel" &&
        !def.weather_physics_opt_in &&
        def.save_dir.empty() &&
        def.last_mod_pack.empty() &&
        !def.first_run_completed &&
        !def.chr_rom_path.has_value() &&
        !def.texture_pack_path.has_value() &&
        def.ct2_split_view_default;

    ClassicUserConfig custom = def;
    custom.language = ClassicLanguage::arabic;
    custom.fullscreen = true;
    custom.window_scale = 4;
    custom.aspect_mode = ClassicAspectMode::aspect_16_9;
    custom.master_volume = 65u;
    custom.bgm_volume = 50u;
    custom.sfx_volume = 90u;
    custom.muted = true;
    custom.shader_preset = "crt_scanlines";
    custom.weather_physics_opt_in = true;
    custom.save_dir = "saves/slot_ar";
    custom.last_mod_pack = "classic_mod_kit";
    custom.first_run_completed = true;
    custom.chr_rom_path = "../Captain-Majid-analysis/Japanese-base-md5-77012436.nes";
    custom.texture_pack_path = "../Captain-Majid-analysis/local_ct2_texture_pack";
    custom.ct2_split_view_default = false;

    const std::string json_text = serialize_classic_user_config_json(custom);
    ClassicUserConfig parsed{};
    const auto parse_err = parse_classic_user_config_json(json_text, parsed, true);
    rep.json_crc_roundtrip_ok =
        !json_text.empty() &&
        parse_err == ClassicUserConfigError::ok &&
        parsed == custom;

    h = fnv_step(h, json_text);

    // Isolated per-process/per-call temp directory self-check (cleaned up completely).
    static std::atomic<std::uint64_t> self_check_seq{0u};
    const std::uint64_t seq_id = self_check_seq.fetch_add(1u, std::memory_order_relaxed);
#ifdef _WIN32
    const unsigned long long pid_val = static_cast<unsigned long long>(GetCurrentProcessId());
#else
    const unsigned long long pid_val = static_cast<unsigned long long>(getpid());
#endif
    std::error_code ec;
    std::filesystem::path base_tmp = std::filesystem::temp_directory_path(ec);
    if (ec || base_tmp.empty()) {
        base_tmp = std::filesystem::current_path(ec);
    }
    const auto temp_root = base_tmp /
        ("captain_pc_first_run_self_check_" + std::to_string(pid_val) + "_" + std::to_string(seq_id));
    std::filesystem::remove_all(temp_root, ec);
    std::filesystem::create_directories(temp_root, ec);

    const auto cfg_path = temp_root / "portable" / kClassicUserConfigFilename;
    const auto save_err = save_classic_user_config_atomic(cfg_path, custom);
    const auto disp_save_err = persist_classic_display_settings_atomic(
        cfg_path, ClassicAspectMode::aspect_16_9, 9, false, "crt_scanlines");
    const auto audio_save_err = persist_classic_audio_settings_atomic(
        cfg_path, 65u, 50u, 90u, true);
    ClassicUserConfig custom_reloaded = custom;
    custom_reloaded.window_scale = 4;
    custom_reloaded.fullscreen = false;
    ClassicUserConfig strict_loaded = def;
    std::uint32_t strict_crc = 0u;
    const auto strict_err = load_classic_user_config_strict(cfg_path, strict_loaded, &strict_crc);
    const auto fb_ok = load_classic_user_config_with_fallback(cfg_path);
    const auto dims_16_9 = compute_classic_display_dimensions(
        strict_loaded.aspect_mode, strict_loaded.window_scale, strict_loaded.fullscreen);
    const auto eff_audio = compute_classic_effective_audio_levels(strict_loaded);
    rep.atomic_save_load_ok =
        save_err == ClassicUserConfigError::ok &&
        disp_save_err == ClassicUserConfigError::ok &&
        audio_save_err == ClassicUserConfigError::ok &&
        strict_err == ClassicUserConfigError::ok &&
        strict_loaded == custom_reloaded &&
        strict_crc != 0u &&
        dims_16_9.width == 1706 &&
        dims_16_9.height == 960 &&
        eff_audio.effective_bgm_volume == 0u &&
        fb_ok.status == ClassicUserConfigError::ok &&
        fb_ok.loaded_from_disk &&
        !fb_ok.used_fallback_defaults &&
        fb_ok.config == custom_reloaded;

    // Verify atomic rejection & clean fallback + `.bak` backup preservation on CRC mismatch, truncation, and missing file.
    ClassicUserConfig sentinel = custom;
    std::string bad_crc_json = json_text;
    const auto crc_pos = bad_crc_json.rfind("\"crc32\":\"");
    if (crc_pos != std::string::npos && crc_pos + 10u < bad_crc_json.size()) {
        bad_crc_json[crc_pos + 9u] = (bad_crc_json[crc_pos + 9u] == '0') ? '1' : '0';
    }
    const auto crc_reject_err = parse_classic_user_config_json(bad_crc_json, sentinel, true);
    const std::string trunc_json = json_text.substr(0u, json_text.size() / 2u);
    const auto trunc_reject_err = parse_classic_user_config_json(trunc_json, sentinel, true);

    {
        std::ofstream bad_out(cfg_path, std::ios::binary | std::ios::trunc);
        bad_out.write(bad_crc_json.data(), static_cast<std::streamsize>(bad_crc_json.size()));
    }
    const auto disk_bad_crc_fb = load_classic_user_config_with_fallback(cfg_path);
    ClassicUserConfig healed_loaded = custom;
    const auto healed_err = load_classic_user_config_strict(cfg_path, healed_loaded);
    const auto missing_fb = load_classic_user_config_with_fallback(temp_root / "missing.json");

    rep.corruption_and_crc_fallback_ok =
        crc_reject_err == ClassicUserConfigError::crc_mismatch &&
        trunc_reject_err == ClassicUserConfigError::syntax_error &&
        sentinel == custom &&
        disk_bad_crc_fb.status == ClassicUserConfigError::crc_mismatch &&
        disk_bad_crc_fb.used_fallback_defaults &&
        !disk_bad_crc_fb.loaded_from_disk &&
        disk_bad_crc_fb.corrupt_backup_created &&
        disk_bad_crc_fb.recovered_defaults_persisted &&
        is_regular_file_safe(disk_bad_crc_fb.backup_path) &&
        healed_err == ClassicUserConfigError::ok &&
        healed_loaded == def &&
        disk_bad_crc_fb.config == def &&
        missing_fb.status == ClassicUserConfigError::file_not_found &&
        !missing_fb.corrupt_backup_created &&
        missing_fb.used_fallback_defaults &&
        missing_fb.config == def;

    // Verify deterministic discovery order:
    // CAPTAIN_CONTENT_DIR -> exe dir -> ../Captain-Majid-analysis -> examples/
    const auto env_root = temp_root / "env_content";
    const auto exe_root = temp_root / "bin";
    const auto sibling_root = temp_root / "Captain-Majid-analysis";
    const auto examples_root = exe_root / "examples";
    std::filesystem::create_directories(env_root, ec);
    std::filesystem::create_directories(exe_root, ec);
    std::filesystem::create_directories(sibling_root, ec);
    std::filesystem::create_directories(examples_root / "classic_mod_kit", ec);
    {
        std::ofstream(env_root / "a.cmjpack", std::ios::binary) << "P1";
        std::ofstream(exe_root / "b.cmjpack", std::ios::binary) << "P2";
        std::ofstream(sibling_root / "c.cmjpack", std::ios::binary) << "P3";
        std::ofstream(examples_root / "classic_mod_kit" / "manifest.json", std::ios::binary) << "{}";
    }

    ClassicPcDiscoveryEnvironment ordered_env{};
    ordered_env.executable_dir = exe_root;
    ordered_env.current_working_dir = exe_root;
    ordered_env.captain_content_dir_env = env_root.u8string();
    ordered_env.prefer_portable = true;

    const auto storage_portable = resolve_classic_config_storage_path(ordered_env);
    const auto disc_ordered = discover_classic_content_and_save_roots(ordered_env, storage_portable);

    // Without CAPTAIN_CONTENT_DIR, executable_dir wins; without exe pack, sibling wins.
    ClassicPcDiscoveryEnvironment sibling_env = ordered_env;
    sibling_env.captain_content_dir_env.reset();
    std::filesystem::remove(exe_root / "b.cmjpack", ec);
    const auto disc_sibling = discover_classic_content_and_save_roots(sibling_env, storage_portable);

    rep.discovery_order_ok =
        disc_ordered.probed_sources.size() >= 4u &&
        disc_ordered.probed_sources[0] == ClassicContentSourceKind::captain_content_dir &&
        disc_ordered.probed_sources[1] == ClassicContentSourceKind::executable_dir &&
        disc_ordered.probed_sources[2] == ClassicContentSourceKind::sibling_analysis_dir &&
        disc_ordered.probed_sources[3] == ClassicContentSourceKind::examples_dir &&
        disc_ordered.primary_content_source == ClassicContentSourceKind::captain_content_dir &&
        disc_sibling.primary_content_source == ClassicContentSourceKind::sibling_analysis_dir &&
        !disc_ordered.mod_packs.empty();

    // Absent fallback check.
    ClassicPcDiscoveryEnvironment empty_env{};
    empty_env.executable_dir = temp_root / "isolated" / "empty_bin";
    empty_env.current_working_dir = temp_root / "isolated" / "empty_bin";
    empty_env.appdata_env = (temp_root / "appdata").u8string();
    const auto storage_os = resolve_classic_config_storage_path(empty_env);
    const auto disc_empty = discover_classic_content_and_save_roots(empty_env, storage_os);
    rep.discovery_absent_fallback_ok =
        storage_os.mode == ClassicConfigStorageMode::os_config_dir &&
        !disc_empty.has_playable_pack &&
        disc_empty.fallback_minimal_mode &&
        disc_empty.primary_content_source == ClassicContentSourceKind::none &&
        !disc_empty.save_root.empty();

    // Zero-CLI vs explicit CLI startup plan check.
    const auto zero_plan = resolve_classic_first_run_startup({"captain-classic-sdl"}, empty_env);
    const auto headless_plan = resolve_classic_first_run_startup(
        {"captain-classic-sdl", "--self-check-all"}, empty_env);
    const auto legacy_plan = resolve_classic_first_run_startup(
        {"captain-classic-sdl", "pack.cmjpack", "--first-match", "--distance", "d", "--velocity", "v"},
        empty_env);
    rep.zero_cli_vs_cli_ok =
        zero_plan.zero_cli_launch &&
        zero_plan.launch_mode == ClassicStartupLaunchMode::zero_cli_double_click &&
        zero_plan.enter_frontend_menu &&
        zero_plan.show_first_run_welcome &&
        headless_plan.has_headless_flag &&
        headless_plan.launch_mode == ClassicStartupLaunchMode::explicit_cli_headless_check &&
        !headless_plan.show_first_run_welcome &&
        !headless_plan.enter_frontend_menu &&
        legacy_plan.has_legacy_positional_pack_cli &&
        !legacy_plan.enter_frontend_menu;

    // Trilingual RTL First-Run prompt check.
    ClassicUserConfig ar_cfg = def;
    ar_cfg.language = ClassicLanguage::arabic;
    const auto ar_prompt = build_classic_first_run_prompt_view(ar_cfg, disc_empty, true);
    ClassicUserConfig ja_cfg = def;
    ja_cfg.language = ClassicLanguage::japanese;
    const auto ja_prompt = build_classic_first_run_prompt_view(ja_cfg, disc_empty, true);
    rep.trilingual_rtl_prompt_ok =
        ar_prompt.visible && ar_prompt.right_to_left &&
        is_valid_utf8(ar_prompt.title) && is_valid_utf8(ar_prompt.save_dir_line) &&
        ar_prompt.save_dir_line.find("\xE2\x81\xA6") != std::string::npos &&
        ja_prompt.visible && !ja_prompt.right_to_left &&
        is_valid_utf8(ja_prompt.title) && is_valid_utf8(ja_prompt.subtitle);

    std::filesystem::remove_all(temp_root, ec);

    rep.all_checks_passed =
        rep.defaults_authentic_ok &&
        rep.json_crc_roundtrip_ok &&
        rep.atomic_save_load_ok &&
        rep.corruption_and_crc_fallback_ok &&
        rep.discovery_order_ok &&
        rep.discovery_absent_fallback_ok &&
        rep.zero_cli_vs_cli_ok &&
        rep.trilingual_rtl_prompt_ok;

    h = fnv_u64(h, rep.all_checks_passed ? 1ULL : 0ULL);
    h = fnv_u64(h, static_cast<std::uint64_t>(strict_crc));
    rep.digest = h;
    return rep;
}

std::string format_classic_pc_first_run_self_check_json(
    const ClassicPcFirstRunSelfCheckReport& report) {
    std::string out;
    out.reserve(384u);
    out += "{\"schema\":\"captain.classic.pc_first_run_self_check.v1\",\"all_checks_passed\":";
    out += report.all_checks_passed ? "true" : "false";
    out += ",\"defaults_authentic_ok\":";
    out += report.defaults_authentic_ok ? "true" : "false";
    out += ",\"json_crc_roundtrip_ok\":";
    out += report.json_crc_roundtrip_ok ? "true" : "false";
    out += ",\"atomic_save_load_ok\":";
    out += report.atomic_save_load_ok ? "true" : "false";
    out += ",\"corruption_and_crc_fallback_ok\":";
    out += report.corruption_and_crc_fallback_ok ? "true" : "false";
    out += ",\"discovery_order_ok\":";
    out += report.discovery_order_ok ? "true" : "false";
    out += ",\"discovery_absent_fallback_ok\":";
    out += report.discovery_absent_fallback_ok ? "true" : "false";
    out += ",\"zero_cli_vs_cli_ok\":";
    out += report.zero_cli_vs_cli_ok ? "true" : "false";
    out += ",\"trilingual_rtl_prompt_ok\":";
    out += report.trilingual_rtl_prompt_ok ? "true" : "false";
    out += ",\"digest\":";
    append_json_escaped(out, format_hex_u64(report.digest));
    out.push_back('}');
    return out;
}

std::string run_classic_pc_first_run_self_check_json() {
    return format_classic_pc_first_run_self_check_json(run_classic_pc_first_run_self_check());
}

} // namespace captain
