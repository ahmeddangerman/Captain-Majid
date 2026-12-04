#include "captain/classic_agy_mod_manifest.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>
#include <utility>

namespace captain::agy {
namespace {
constexpr std::uint64_t fnv_offset = 14695981039346656037ull;
constexpr std::uint64_t fnv_prime = 1099511628211ull;
constexpr std::array<std::string_view, kAssetLayerCount> layer_names{
    "rules", "roster", "events", "dialogue", "sprites", "audio", "shader"};

bool fail(std::string& error, std::string message) {
    error = std::move(message);
    return false;
}

char lower_ascii(char c) noexcept {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
}

bool equal_ci(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (lower_ascii(a[i]) != lower_ascii(b[i])) return false;
    }
    return true;
}

bool language_is(std::string_view code, std::string_view base) noexcept {
    return code.size() >= base.size() && equal_ci(code.substr(0u, base.size()), base) &&
        (code.size() == base.size() || code[base.size()] == '-' || code[base.size()] == '_');
}

bool valid_utf8(std::string_view text) noexcept {
    for (std::size_t i = 0; i < text.size();) {
        const auto lead = static_cast<unsigned char>(text[i++]);
        if (lead < 0x80u) continue;
        unsigned int count = 0u;
        std::uint32_t cp = 0u;
        std::uint32_t minimum = 0u;
        if (lead >= 0xc2u && lead <= 0xdfu) { count = 1u; cp = lead & 0x1fu; minimum = 0x80u; }
        else if (lead >= 0xe0u && lead <= 0xefu) { count = 2u; cp = lead & 0x0fu; minimum = 0x800u; }
        else if (lead >= 0xf0u && lead <= 0xf4u) { count = 3u; cp = lead & 0x07u; minimum = 0x10000u; }
        else return false;
        if (text.size() - i < count) return false;
        for (unsigned int j = 0u; j < count; ++j) {
            const auto c = static_cast<unsigned char>(text[i++]);
            if ((c & 0xc0u) != 0x80u) return false;
            cp = (cp << 6u) | (c & 0x3fu);
        }
        if (cp < minimum || cp > 0x10ffffu || (cp >= 0xd800u && cp <= 0xdfffu)) return false;
    }
    return true;
}

bool valid_metadata(std::string_view text) noexcept {
    if (text.size() > 65536u || !valid_utf8(text)) return false;
    for (const char c : text) {
        const auto u = static_cast<unsigned char>(c);
        if ((u < 0x20u && c != '\n' && c != '\r' && c != '\t') || u == 0x7fu) return false;
    }
    return true;
}

bool nonblank(std::string_view text) noexcept {
    return text.find_first_not_of(" \t\r\n") != std::string_view::npos;
}

bool valid_text(const TrilingualText& text) noexcept {
    return valid_metadata(text.en) && valid_metadata(text.ar) && valid_metadata(text.ja);
}

bool device_name(std::string_view segment) noexcept {
    auto stem = segment.substr(0u, segment.find('.'));
    while (!stem.empty() && stem.back() == ' ') stem.remove_suffix(1u);
    if (equal_ci(stem, "con") || equal_ci(stem, "prn") || equal_ci(stem, "aux") ||
        equal_ci(stem, "nul") || equal_ci(stem, "conin$") || equal_ci(stem, "conout$")) return true;
    if (stem.size() == 4u && stem[3] >= '1' && stem[3] <= '9' &&
        (equal_ci(stem.substr(0u, 3u), "com") || equal_ci(stem.substr(0u, 3u), "lpt"))) return true;
    // Win32 also treats superscript 1, 2 and 3 as COM/LPT device numbers.
    return stem.size() == 5u && (equal_ci(stem.substr(0u, 3u), "com") || equal_ci(stem.substr(0u, 3u), "lpt")) &&
        static_cast<unsigned char>(stem[3]) == 0xc2u &&
        (static_cast<unsigned char>(stem[4]) == 0xb9u || static_cast<unsigned char>(stem[4]) == 0xb2u ||
         static_cast<unsigned char>(stem[4]) == 0xb3u);
}

struct Json {
    enum class Kind { object, string, number } kind = Kind::object;
    std::string text;
    std::vector<std::pair<std::string, Json>> members;

    const Json* find(std::string_view key) const noexcept {
        for (const auto& member : members) if (member.first == key) return &member.second;
        return nullptr;
    }
};

class JsonParser {
public:
    explicit JsonParser(std::string_view input) : input_(input) {}
    Json parse() {
        if (input_.size() > 4u * 1024u * 1024u) bad("JSON exceeds 4 MiB");
        if (!valid_utf8(input_)) bad("Invalid UTF-8");
        auto root = value(0u);
        whitespace();
        if (pos_ != input_.size()) bad("Trailing JSON data");
        return root;
    }
private:
    std::string_view input_;
    std::size_t pos_ = 0u;

    [[noreturn]] void bad(const char* message) const {
        throw std::invalid_argument(std::string(message) + " at byte " + std::to_string(pos_));
    }
    void whitespace() noexcept {
        while (pos_ < input_.size() && (input_[pos_] == ' ' || input_[pos_] == '\t' ||
               input_[pos_] == '\r' || input_[pos_] == '\n')) ++pos_;
    }
    bool take(char c) noexcept {
        whitespace();
        if (pos_ == input_.size() || input_[pos_] != c) return false;
        ++pos_;
        return true;
    }
    std::uint32_t hex4() {
        if (input_.size() - pos_ < 4u) bad("Truncated Unicode escape");
        std::uint32_t cp = 0u;
        for (unsigned int i = 0u; i < 4u; ++i) {
            const char c = lower_ascii(input_[pos_++]);
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) bad("Invalid Unicode escape");
            cp = (cp << 4u) | static_cast<std::uint32_t>(c <= '9' ? c - '0' : c - 'a' + 10);
        }
        return cp;
    }
    static void append_utf8(std::string& out, std::uint32_t cp) {
        if (cp < 0x80u) out.push_back(static_cast<char>(cp));
        else if (cp < 0x800u) {
            out.push_back(static_cast<char>(0xc0u | (cp >> 6u)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3fu)));
        } else if (cp < 0x10000u) {
            out.push_back(static_cast<char>(0xe0u | (cp >> 12u)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3fu)));
        } else {
            out.push_back(static_cast<char>(0xf0u | (cp >> 18u)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 12u) & 0x3fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3fu)));
        }
    }
    std::string string() {
        if (!take('"')) bad("Expected JSON string");
        std::string out;
        while (pos_ < input_.size()) {
            const char c = input_[pos_++];
            if (c == '"') return out;
            if (static_cast<unsigned char>(c) < 0x20u) bad("Unescaped control character");
            if (c != '\\') { out.push_back(c); continue; }
            if (pos_ == input_.size()) bad("Truncated escape");
            switch (input_[pos_++]) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                auto cp = hex4();
                if (cp >= 0xd800u && cp <= 0xdbffu) {
                    if (input_.size() - pos_ < 2u || input_[pos_] != '\\' || input_[pos_ + 1u] != 'u') bad("Missing low surrogate");
                    pos_ += 2u;
                    const auto low = hex4();
                    if (low < 0xdc00u || low > 0xdfffu) bad("Invalid low surrogate");
                    cp = 0x10000u + ((cp - 0xd800u) << 10u) + (low - 0xdc00u);
                } else if (cp >= 0xdc00u && cp <= 0xdfffu) bad("Unpaired low surrogate");
                append_utf8(out, cp);
                break;
            }
            default: bad("Invalid JSON escape");
            }
        }
        bad("Unterminated string");
    }
    Json value(unsigned int depth) {
        whitespace();
        if (depth > 8u || pos_ == input_.size()) bad("Missing value or excessive nesting");
        Json result;
        if (input_[pos_] == '"') {
            result.kind = Json::Kind::string;
            result.text = string();
            return result;
        }
        if (input_[pos_] >= '0' && input_[pos_] <= '9') {
            result.kind = Json::Kind::number;
            const auto start = pos_++;
            if (input_[start] != '0') {
                while (pos_ < input_.size() && input_[pos_] >= '0' && input_[pos_] <= '9') ++pos_;
            }
            result.text = std::string(input_.substr(start, pos_ - start));
            return result;
        }
        if (!take('{')) bad("Expected object, string or schema version integer");
        if (take('}')) return result;
        do {
            auto key = string();
            if (result.find(key)) bad("Duplicate object key");
            if (!take(':')) bad("Expected colon");
            auto member = value(depth + 1u);
            result.members.emplace_back(std::move(key), std::move(member));
            // No manifest object has more than nine supported keys.
            if (result.members.size() > 16u) bad("Too many object keys");
            if (take('}')) return result;
        } while (take(','));
        bad("Expected comma or closing brace");
    }
};

void expect_object(const Json& value) {
    if (value.kind != Json::Kind::object) throw std::invalid_argument("Expected JSON object");
}

std::string require_string(const Json& value) {
    if (value.kind != Json::Kind::string) throw std::invalid_argument("Expected JSON string");
    return value.text;
}

const Json& required(const Json& object, std::string_view key) {
    const auto* found = object.find(key);
    if (!found) throw std::invalid_argument("Missing required field: " + std::string(key));
    return *found;
}

TrilingualText read_text(const Json& object) {
    expect_object(object);
    TrilingualText result;
    for (const auto& member : object.members) {
        auto text = require_string(member.second);
        if (member.first == "en") result.en = std::move(text);
        else if (member.first == "ar") result.ar = std::move(text);
        else if (member.first == "ja") result.ja = std::move(text);
        else throw std::invalid_argument("Unknown language: " + member.first);
    }
    return result;
}

std::string quote(std::string_view text) {
    std::string result = "\"";
    for (const char c : text) {
        switch (c) {
        case '"': result += "\\\""; break;
        case '\\': result += "\\\\"; break;
        case '\n': result += "\\n"; break;
        case '\r': result += "\\r"; break;
        case '\t': result += "\\t"; break;
        default: result.push_back(c); break;
        }
    }
    result += '"';
    return result;
}

std::string text_json(const TrilingualText& text) {
    return "{\"en\":" + quote(text.en) + ",\"ar\":" + quote(text.ar) + ",\"ja\":" + quote(text.ja) + "}";
}

void hash_byte(std::uint64_t& hash, unsigned char value) noexcept { hash = (hash ^ value) * fnv_prime; }
void hash_integer(std::uint64_t& hash, std::uint64_t value, unsigned int bytes) noexcept {
    for (unsigned int i = 0u; i < bytes; ++i) {
        hash_byte(hash, static_cast<unsigned char>(value & 0xffu));
        value >>= 8u;
    }
}
void hash_string(std::uint64_t& hash, std::string_view value) noexcept {
    hash_integer(hash, static_cast<std::uint64_t>(value.size()), 8u);
    for (const char c : value) hash_byte(hash, static_cast<unsigned char>(c));
}
void hash_version(std::uint64_t& hash, const SemanticVersion& v) noexcept {
    hash_integer(hash, v.major, 4u); hash_integer(hash, v.minor, 4u); hash_integer(hash, v.patch, 4u);
}
void hash_text(std::uint64_t& hash, const TrilingualText& text) noexcept {
    hash_string(hash, text.en); hash_string(hash, text.ar); hash_string(hash, text.ja);
}
} // namespace

std::string SemanticVersion::to_string() const {
    return std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(patch);
}
bool operator==(const SemanticVersion& a, const SemanticVersion& b) noexcept {
    return a.major == b.major && a.minor == b.minor && a.patch == b.patch;
}
bool operator!=(const SemanticVersion& a, const SemanticVersion& b) noexcept { return !(a == b); }
bool operator<(const SemanticVersion& a, const SemanticVersion& b) noexcept {
    if (a.major != b.major) return a.major < b.major;
    if (a.minor != b.minor) return a.minor < b.minor;
    return a.patch < b.patch;
}
bool operator<=(const SemanticVersion& a, const SemanticVersion& b) noexcept { return !(b < a); }
bool operator>(const SemanticVersion& a, const SemanticVersion& b) noexcept { return b < a; }
bool operator>=(const SemanticVersion& a, const SemanticVersion& b) noexcept { return !(a < b); }

bool parse_semantic_version(std::string_view text, SemanticVersion& out, std::string& error) {
    std::array<std::uint32_t, 3u> parts{};
    std::size_t start = 0u;
    for (std::size_t i = 0u; i < parts.size(); ++i) {
        const auto end = i == 2u ? text.size() : text.find('.', start);
        if (end == std::string_view::npos || end == start) return fail(error, "Expected major.minor.patch");
        const auto token = text.substr(start, end - start);
        if (token.size() > 1u && token.front() == '0') return fail(error, "Leading zero in version");
        for (const char c : token) {
            if (c < '0' || c > '9') return fail(error, "Non-digit in version");
            const auto digit = static_cast<std::uint32_t>(c - '0');
            if (parts[i] > ((std::numeric_limits<std::uint32_t>::max)() - digit) / 10u)
                return fail(error, "Version component overflows uint32");
            parts[i] = parts[i] * 10u + digit;
        }
        start = end + 1u;
    }
    out = {parts[0], parts[1], parts[2]};
    error.clear();
    return true;
}

bool TrilingualText::has_any() const noexcept { return !en.empty() || !ar.empty() || !ja.empty(); }
std::string_view TrilingualText::pick(std::string_view code) const noexcept {
    if (language_is(code, "ar") && !ar.empty()) return ar;
    if (language_is(code, "ja") && !ja.empty()) return ja;
    if (!en.empty()) return en;
    if (!ar.empty()) return ar;
    return ja;
}
bool TrilingualText::is_rtl_language(std::string_view code) noexcept { return language_is(code, "ar"); }
bool operator==(const TrilingualText& a, const TrilingualText& b) noexcept { return a.en == b.en && a.ar == b.ar && a.ja == b.ja; }
bool operator!=(const TrilingualText& a, const TrilingualText& b) noexcept { return !(a == b); }

std::string_view asset_layer_name(AssetLayerKind layer) noexcept {
    const auto i = static_cast<std::size_t>(layer);
    return i < layer_names.size() ? layer_names[i] : std::string_view{};
}
std::string_view ModAssetLayers::path_for(AssetLayerKind layer) const noexcept {
    switch (layer) {
    case AssetLayerKind::rules: return rules_path;
    case AssetLayerKind::roster: return roster_path;
    case AssetLayerKind::events: return events_path;
    case AssetLayerKind::dialogue: return dialogue_path;
    case AssetLayerKind::sprites: return sprites_path;
    case AssetLayerKind::audio: return audio_path;
    case AssetLayerKind::shader: return shader_path;
    default: return {};
    }
}
void ModAssetLayers::set_path(AssetLayerKind layer, std::string path) {
    switch (layer) {
    case AssetLayerKind::rules: rules_path = std::move(path); break;
    case AssetLayerKind::roster: roster_path = std::move(path); break;
    case AssetLayerKind::events: events_path = std::move(path); break;
    case AssetLayerKind::dialogue: dialogue_path = std::move(path); break;
    case AssetLayerKind::sprites: sprites_path = std::move(path); break;
    case AssetLayerKind::audio: audio_path = std::move(path); break;
    case AssetLayerKind::shader: shader_path = std::move(path); break;
    default: break;
    }
}
std::vector<std::string> ModAssetLayers::declared_paths() const {
    std::vector<std::string> result;
    for (std::size_t i = 0u; i < kAssetLayerCount; ++i) {
        const auto path = path_for(static_cast<AssetLayerKind>(i));
        if (!path.empty()) result.emplace_back(path);
    }
    return result;
}
bool operator==(const ModAssetLayers& a, const ModAssetLayers& b) noexcept {
    for (std::size_t i = 0u; i < kAssetLayerCount; ++i)
        if (a.path_for(static_cast<AssetLayerKind>(i)) != b.path_for(static_cast<AssetLayerKind>(i))) return false;
    return true;
}
bool operator!=(const ModAssetLayers& a, const ModAssetLayers& b) noexcept { return !(a == b); }
bool operator==(const ModPackManifest& a, const ModPackManifest& b) noexcept {
    return a.pack_id == b.pack_id && a.version == b.version && a.title == b.title &&
        a.description == b.description && a.author == b.author && a.license == b.license &&
        a.target_engine_api == b.target_engine_api && a.layers == b.layers;
}
bool operator!=(const ModPackManifest& a, const ModPackManifest& b) noexcept { return !(a == b); }

bool validate_pack_id(std::string_view id, std::string& error) {
    const auto alnum = [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); };
    if (id.empty() || id.size() > 64u || !alnum(id.front()) || !alnum(id.back()) || id.find("..") != std::string_view::npos)
        return fail(error, "Invalid pack ID length or boundary");
    for (const char c : id) if (!alnum(c) && c != '-' && c != '_' && c != '.') return fail(error, "Invalid pack ID character");
    error.clear(); return true;
}

bool validate_relative_mod_path(std::string_view path, bool allow_backslash, std::string& error) {
    if (path.empty() || path.size() > 260u || !valid_utf8(path)) return fail(error, "Path must be nonempty valid UTF-8, <=260 bytes");
    if (path.front() == '/' || path.front() == '\\') return fail(error, "Absolute or UNC path");
    for (const char c : path) {
        const auto u = static_cast<unsigned char>(c);
        if (u < 0x20u || u == 0x7fu || c == ':' || c == '%' || c == '?' || c == '*' ||
            c == '"' || c == '<' || c == '>' || c == '|' || (c == '\\' && !allow_backslash))
            return fail(error, "Forbidden path character");
    }
    std::size_t start = 0u;
    while (start <= path.size()) {
        auto end = path.find_first_of("/\\", start);
        if (end == std::string_view::npos) end = path.size();
        const auto segment = path.substr(start, end - start);
        if (segment.empty() || segment == "." || segment == ".." || segment.back() == '.' || segment.back() == ' ' || device_name(segment))
            return fail(error, "Unsafe path component");
        if (end == path.size()) break;
        start = end + 1u;
    }
    error.clear(); return true;
}

bool is_forbidden_pack_extension(std::string_view path) noexcept {
    constexpr std::string_view blocked[]{
        "nes", "fds", "unf", "unif", "sfc", "smc", "gb", "gbc", "gba", "n64", "z64", "v64", "nds", "3ds", "cia", "wad", "nsp", "xci",
        "iso", "bin", "cue", "chd", "img", "rom", "mdf", "mds", "ccd", "sub", "pbp", "cso", "gcm",
        "ips", "bps", "ups", "xdelta", "vcdiff", "ppf", "patch", "sav", "srm", "sra", "sram", "fcs", "st0", "sta", "ram", "dump", "dmp", "dat", "chr", "prg", "nsf", "nsfe", "mem",
        "pack", "pak", "zip", "7z", "rar", "tar", "gz", "bz2", "xz", "zst",
        "exe", "dll", "com", "bat", "cmd", "ps1", "psm1", "sh", "bash", "vbs", "vbe", "js", "jse", "wsf", "wsh", "hta",
        "so", "dylib", "o", "obj", "lib", "a", "pdb", "msi", "msp", "scr", "cpl", "sys", "drv", "ocx", "jar", "class", "wasm", "pyc", "pyo", "lnk", "url"};
    path = path.substr(path.find_last_of("/\\") == std::string_view::npos ? 0u : path.find_last_of("/\\") + 1u);
    while (!path.empty() && (path.back() == ' ' || path.back() == '.')) path.remove_suffix(1u);
    // Inspect every suffix, so rom.nes.json and plugin.so.1 cannot hide a payload.
    auto dot = path.find('.');
    while (dot != std::string_view::npos) {
        const auto next = path.find('.', dot + 1u);
        const auto ext = path.substr(dot + 1u, next == std::string_view::npos ? next : next - dot - 1u);
        for (const auto token : blocked) if (equal_ci(ext, token)) return true;
        if (ext.size() >= 5u && equal_ci(ext.substr(0u, 5u), "state")) {
            bool digits = true;
            for (const char c : ext.substr(5u)) if (c < '0' || c > '9') digits = false;
            if (digits) return true;
        }
        dot = next;
    }
    return false;
}

bool validate_manifest(const ModPackManifest& manifest, std::string& error) {
    if (!validate_pack_id(manifest.pack_id, error)) return false;
    if (!valid_text(manifest.title) || !(nonblank(manifest.title.en) || nonblank(manifest.title.ar) || nonblank(manifest.title.ja)))
        return fail(error, "Title must contain valid nonblank localized text");
    if (!valid_text(manifest.description) || !valid_metadata(manifest.author) || !nonblank(manifest.author) ||
        !valid_metadata(manifest.license) || !nonblank(manifest.license)) return fail(error, "Invalid description, author or license");
    if (manifest.target_engine_api.major != kCurrentEngineApiVersion.major || manifest.target_engine_api > kCurrentEngineApiVersion)
        return fail(error, "Incompatible target engine API");
    for (const auto& path : manifest.layers.declared_paths()) {
        if (!validate_relative_mod_path(path, false, error)) return false;
        if (is_forbidden_pack_extension(path)) return fail(error, "Forbidden asset extension: " + path);
    }
    error.clear(); return true;
}

PackSafetyReport validate_pack_file_list(const std::vector<std::string>& paths) {
    PackSafetyReport report;
    for (const auto& path : paths) {
        std::string error;
        if (!validate_relative_mod_path(path, false, error)) report.violations.push_back({path, error});
        else if (is_forbidden_pack_extension(path)) report.violations.push_back({path, "Forbidden pack extension"});
    }
    report.passed = report.violations.empty();
    return report;
}

std::string serialize_manifest_json(const ModPackManifest& manifest) {
    std::string error;
    if (!validate_manifest(manifest, error)) throw std::invalid_argument(error);
    std::string result = "{\"schema_version\":" + std::to_string(kModManifestSchemaVersion) +
        ",\"pack_id\":" + quote(manifest.pack_id) + ",\"version\":" + quote(manifest.version.to_string()) +
        ",\"title\":" + text_json(manifest.title) + ",\"description\":" + text_json(manifest.description) +
        ",\"author\":" + quote(manifest.author) + ",\"license\":" + quote(manifest.license) +
        ",\"target_engine_api\":" + quote(manifest.target_engine_api.to_string()) + ",\"layers\":{";
    bool first = true;
    for (std::size_t i = 0u; i < kAssetLayerCount; ++i) {
        const auto path = manifest.layers.path_for(static_cast<AssetLayerKind>(i));
        if (path.empty()) continue;
        if (!first) result += ',';
        first = false;
        result += quote(layer_names[i]) + ':' + quote(path);
    }
    return result + "}}";
}

bool parse_manifest_json(std::string_view json, ModPackManifest& out, std::string& error) {
    try {
        const auto root = JsonParser(json).parse();
        expect_object(root);
        for (const auto& member : root.members) {
            const auto& key = member.first;
            if (key != "schema_version" && key != "pack_id" && key != "version" && key != "title" && key != "description" &&
                key != "author" && key != "license" && key != "target_engine_api" && key != "layers")
                throw std::invalid_argument("Unknown manifest key: " + key);
        }
        const auto& schema = required(root, "schema_version");
        if (schema.kind != Json::Kind::number || schema.text != "1") throw std::invalid_argument("Unsupported schema_version");
        ModPackManifest manifest;
        manifest.pack_id = require_string(required(root, "pack_id"));
        if (!parse_semantic_version(require_string(required(root, "version")), manifest.version, error)) return false;
        if (!parse_semantic_version(require_string(required(root, "target_engine_api")), manifest.target_engine_api, error)) return false;
        manifest.title = read_text(required(root, "title"));
        if (const auto* description = root.find("description")) manifest.description = read_text(*description);
        manifest.author = require_string(required(root, "author"));
        manifest.license = require_string(required(root, "license"));
        const auto& layers = required(root, "layers");
        expect_object(layers);
        for (const auto& member : layers.members) {
            const auto it = std::find(layer_names.begin(), layer_names.end(), member.first);
            if (it == layer_names.end()) throw std::invalid_argument("Unknown asset layer: " + member.first);
            auto path = require_string(member.second);
            if (path.empty()) throw std::invalid_argument("Declared asset path is empty");
            manifest.layers.set_path(static_cast<AssetLayerKind>(it - layer_names.begin()), std::move(path));
        }
        if (!validate_manifest(manifest, error)) return false;
        out = std::move(manifest);
        error.clear(); return true;
    } catch (const std::invalid_argument& e) {
        return fail(error, e.what());
    }
}

std::uint64_t pure_classic_stack_fingerprint() noexcept { return fnv_offset; }
bool ModOverlayManager::higher_effective_priority(const MountedModPack& a, const MountedModPack& b) noexcept {
    return a.priority != b.priority ? a.priority > b.priority : a.mount_sequence > b.mount_sequence;
}
void ModOverlayManager::sort_packs() { std::sort(packs_.begin(), packs_.end(), higher_effective_priority); }
bool ModOverlayManager::mount_pack(const ModPackManifest& manifest, std::int32_t priority, bool enabled, std::string& error) {
    if (!validate_manifest(manifest, error)) return false;
    if (has_pack(manifest.pack_id)) return fail(error, "Pack already mounted");
    if (next_mount_sequence_ == (std::numeric_limits<std::uint64_t>::max)()) return fail(error, "Mount sequence exhausted");
    packs_.push_back({manifest, priority, enabled, next_mount_sequence_});
    ++next_mount_sequence_;
    sort_packs(); error.clear(); return true;
}
bool ModOverlayManager::unmount_pack(std::string_view id, std::string& error) {
    const auto it = std::find_if(packs_.begin(), packs_.end(), [id](const MountedModPack& pack) { return pack.manifest.pack_id == id; });
    if (it == packs_.end()) return fail(error, "Pack is not mounted");
    packs_.erase(it); error.clear(); return true;
}
void ModOverlayManager::unmount_all() noexcept { packs_.clear(); next_mount_sequence_ = 1u; }
bool ModOverlayManager::set_pack_enabled(std::string_view id, bool enabled, std::string& error) {
    for (auto& pack : packs_) if (pack.manifest.pack_id == id) { pack.enabled = enabled; error.clear(); return true; }
    return fail(error, "Pack is not mounted");
}
bool ModOverlayManager::set_pack_priority(std::string_view id, std::int32_t priority, std::string& error) {
    for (auto& pack : packs_) if (pack.manifest.pack_id == id) {
        pack.priority = priority; sort_packs(); error.clear(); return true;
    }
    return fail(error, "Pack is not mounted");
}
bool ModOverlayManager::has_pack(std::string_view id) const noexcept {
    return std::any_of(packs_.begin(), packs_.end(), [id](const MountedModPack& pack) { return pack.manifest.pack_id == id; });
}
std::size_t ModOverlayManager::mounted_count() const noexcept { return packs_.size(); }
std::size_t ModOverlayManager::active_count() const noexcept {
    std::size_t result = 0u;
    for (const auto& pack : packs_) if (pack.enabled) ++result;
    return result;
}
bool ModOverlayManager::is_pure_classic() const noexcept { return active_count() == 0u; }
std::vector<MountedModPack> ModOverlayManager::list_mounted() const { return packs_; }
ResolvedAssetLayer ModOverlayManager::resolve_layer(AssetLayerKind layer) const {
    ResolvedAssetLayer result;
    result.layer = layer;
    for (const auto& pack : packs_) {
        const auto path = pack.manifest.layers.path_for(layer);
        if (pack.enabled && !path.empty()) {
            result.overridden = true; result.pack_id = pack.manifest.pack_id;
            result.relative_path = std::string(path); result.priority = pack.priority;
            break;
        }
    }
    return result;
}
std::uint64_t ModOverlayManager::compute_stack_fingerprint() const noexcept {
    auto hash = fnv_offset;
    for (const auto& pack : packs_) {
        if (!pack.enabled) continue;
        const auto& manifest = pack.manifest;
        hash_byte(hash, 1u);
        hash_integer(hash, static_cast<std::uint32_t>(pack.priority), 4u);
        hash_string(hash, manifest.pack_id); hash_version(hash, manifest.version);
        hash_text(hash, manifest.title); hash_text(hash, manifest.description);
        hash_string(hash, manifest.author); hash_string(hash, manifest.license);
        hash_version(hash, manifest.target_engine_api);
        for (std::size_t i = 0u; i < kAssetLayerCount; ++i)
            hash_string(hash, manifest.layers.path_for(static_cast<AssetLayerKind>(i)));
    }
    return hash;
}
} // namespace captain::agy
