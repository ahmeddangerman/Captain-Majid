#include "captain/classic_agy_character_assets.hpp"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

namespace captain::agy {
namespace {

constexpr std::size_t max_entries = 4096;
constexpr std::size_t max_json_bytes = 8u * 1024u * 1024u;
constexpr std::size_t max_json_nodes = 262144;
constexpr std::array<std::string_view, 10> action_names = {
    "idle", "run", "dribble", "shoot", "pass", "tackle", "block", "intercept", "stunned", "celebrate"
};
constexpr std::array<std::string_view, 6> expression_names = {
    "neutral", "determined", "shocked", "shouting", "smiling", "exhausted"
};

void require(bool condition, const char* diagnostic) {
    if (!condition) throw std::invalid_argument(diagnostic);
}

unsigned char byte(char c) noexcept { return static_cast<unsigned char>(c); }
bool ascii_digit(char c) noexcept { return c >= '0' && c <= '9'; }
bool ascii_letter(char c) noexcept { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
char lower_ascii(char c) noexcept {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
}

bool equals_folded(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (lower_ascii(a[i]) != b[i]) return false;
    }
    return true;
}

bool valid_utf8(std::string_view text) noexcept {
    std::size_t i = 0;
    while (i < text.size()) {
        const unsigned char lead = byte(text[i++]);
        if (lead < 0x80u) continue;
        std::uint32_t scalar = 0;
        std::uint32_t minimum = 0;
        std::size_t remaining = 0;
        if (lead >= 0xC2u && lead <= 0xDFu) {
            scalar = lead & 0x1Fu; minimum = 0x80u; remaining = 1;
        } else if (lead >= 0xE0u && lead <= 0xEFu) {
            scalar = lead & 0x0Fu; minimum = 0x800u; remaining = 2;
        } else if (lead >= 0xF0u && lead <= 0xF4u) {
            scalar = lead & 0x07u; minimum = 0x10000u; remaining = 3;
        } else {
            return false;
        }
        if (remaining > text.size() - i) return false;
        while (remaining-- != 0) {
            const unsigned char next = byte(text[i++]);
            if ((next & 0xC0u) != 0x80u) return false;
            scalar = (scalar << 6u) | (next & 0x3Fu);
        }
        if (scalar < minimum || scalar > 0x10FFFFu || (scalar >= 0xD800u && scalar <= 0xDFFFu)) return false;
    }
    return true;
}

bool safe_key(std::string_view key) noexcept {
    if (key.empty() || key.size() > 64) return false;
    for (const char c : key) {
        if (!ascii_letter(c) && !ascii_digit(c) && c != '_' && c != '-') return false;
    }
    return true;
}

void validate_name(std::string_view name) {
    require(name.size() <= 1024 && valid_utf8(name), "Invalid or oversized UTF-8 display name");
    for (const char c : name) require(byte(c) >= 0x20u && byte(c) != 0x7Fu, "Control character in display name");
}

void validate_path(std::string_view path) {
    require(is_safe_character_asset_path(path), "Unsafe character asset path");
}

void validate_clip(const CharacterAnimationClip& clip) {
    require(!clip.frames.empty() && clip.frames.size() <= max_entries, "Clip must have 1..4096 frames");
    require(clip.frame_ticks != 0, "Clip frame_ticks must be positive");
    for (const auto& frame : clip.frames) validate_path(frame);
}

void validate_action(FieldAnimation action) {
    require(static_cast<std::size_t>(action) < action_names.size(), "Invalid field animation");
}

void validate_expression(PortraitExpression expression) {
    require(static_cast<std::size_t>(expression) < expression_names.size(), "Invalid portrait expression");
}

std::size_t canonical_profile_nodes(const CharacterAssetProfile& profile) {
    // profile + id + names object/three strings + five asset map objects.
    std::size_t nodes = 11 + profile.kit_palette.size() + profile.portraits.size() + profile.cinema_layers.size();
    for (const auto& clip : profile.field_clips) nodes += 4 + clip.second.frames.size();
    for (const auto& move : profile.special_moves) {
        nodes += 1;
        if (move.second.visual) ++nodes;
        if (move.second.sfx) ++nodes;
        if (move.second.bgm) ++nodes;
    }
    return nodes;
}

// All JSON machinery is private to this translation unit, including its UTF-8
// decoder; there are no helper symbols shared with other captain_core modules.
struct Json {
    enum class Kind { object, array, string, number, boolean, null_value };
    Kind kind = Kind::null_value;
    std::map<std::string, Json> object;
    std::vector<Json> array;
    std::string string;
    std::uint64_t number = 0;
    bool boolean = false;
};

void append_utf8(std::string& text, std::uint32_t scalar) {
    if (scalar < 0x80u) {
        text.push_back(static_cast<char>(scalar));
    } else if (scalar < 0x800u) {
        text.push_back(static_cast<char>(0xC0u | (scalar >> 6u)));
        text.push_back(static_cast<char>(0x80u | (scalar & 0x3Fu)));
    } else if (scalar < 0x10000u) {
        text.push_back(static_cast<char>(0xE0u | (scalar >> 12u)));
        text.push_back(static_cast<char>(0x80u | ((scalar >> 6u) & 0x3Fu)));
        text.push_back(static_cast<char>(0x80u | (scalar & 0x3Fu)));
    } else {
        text.push_back(static_cast<char>(0xF0u | (scalar >> 18u)));
        text.push_back(static_cast<char>(0x80u | ((scalar >> 12u) & 0x3Fu)));
        text.push_back(static_cast<char>(0x80u | ((scalar >> 6u) & 0x3Fu)));
        text.push_back(static_cast<char>(0x80u | (scalar & 0x3Fu)));
    }
}

class JsonParser {
public:
    explicit JsonParser(std::string_view input) : input_(input) {
        require(input.size() <= max_json_bytes, "Character catalog JSON exceeds 8 MiB");
        require(valid_utf8(input), "Invalid UTF-8 JSON");
    }

    Json parse() {
        auto result = value(0);
        whitespace();
        if (position_ != input_.size()) fail("Trailing JSON input");
        return result;
    }

private:
    std::string_view input_;
    std::size_t position_ = 0;
    std::size_t nodes_ = 0;

    [[noreturn]] void fail(const char* message) const {
        throw std::invalid_argument(std::string(message) + " at byte " + std::to_string(position_));
    }

    void whitespace() {
        while (position_ < input_.size()) {
            const char c = input_[position_];
            if (c != ' ' && c != '\t' && c != '\r' && c != '\n') break;
            ++position_;
        }
    }

    bool take(char expected) {
        whitespace();
        if (position_ == input_.size() || input_[position_] != expected) return false;
        ++position_;
        return true;
    }

    void expect(char expected) {
        if (!take(expected)) fail("Unexpected JSON token");
    }

    std::uint32_t hex4() {
        std::uint32_t result = 0;
        for (unsigned i = 0; i < 4; ++i) {
            if (position_ == input_.size()) fail("Truncated Unicode escape");
            const char c = lower_ascii(input_[position_++]);
            if (!ascii_digit(c) && (c < 'a' || c > 'f')) fail("Invalid Unicode escape");
            const auto digit = static_cast<std::uint32_t>(ascii_digit(c) ? c - '0' : c - 'a' + 10);
            result = (result << 4u) | digit;
        }
        return result;
    }

    std::string string() {
        expect('"');
        std::string result;
        while (position_ < input_.size()) {
            const char c = input_[position_++];
            if (c == '"') return result;
            if (byte(c) < 0x20u) fail("Unescaped control character");
            if (c != '\\') {
                result.push_back(c);
                continue;
            }
            if (position_ == input_.size()) fail("Truncated JSON escape");
            switch (input_[position_++]) {
            case '"': result.push_back('"'); break;
            case '\\': result.push_back('\\'); break;
            case '/': result.push_back('/'); break;
            case 'b': result.push_back('\b'); break;
            case 'f': result.push_back('\f'); break;
            case 'n': result.push_back('\n'); break;
            case 'r': result.push_back('\r'); break;
            case 't': result.push_back('\t'); break;
            case 'u': {
                auto scalar = hex4();
                if (scalar >= 0xD800u && scalar <= 0xDBFFu) {
                    // Whitespace is not legal between surrogate escape halves.
                    if (input_.size() - position_ < 2 || input_[position_] != '\\' || input_[position_ + 1] != 'u') {
                        fail("Missing low surrogate");
                    }
                    position_ += 2;
                    const auto low = hex4();
                    if (low < 0xDC00u || low > 0xDFFFu) fail("Invalid low surrogate");
                    scalar = 0x10000u + ((scalar - 0xD800u) << 10u) + (low - 0xDC00u);
                } else if (scalar >= 0xDC00u && scalar <= 0xDFFFu) {
                    fail("Unpaired low surrogate");
                }
                append_utf8(result, scalar);
                break;
            }
            default: fail("Invalid JSON escape");
            }
        }
        fail("Unterminated JSON string");
    }

    Json value(unsigned depth) {
        whitespace();
        if (depth > 32 || ++nodes_ > max_json_nodes) fail("JSON resource limit");
        if (position_ == input_.size()) fail("Missing JSON value");
        Json result;
        const char c = input_[position_];
        if (c == '{') {
            result.kind = Json::Kind::object;
            ++position_;
            if (take('}')) return result;
            do {
                const auto key = string();
                expect(':');
                auto child = value(depth + 1);
                if (!result.object.emplace(key, std::move(child)).second) fail("Duplicate JSON member");
            } while (take(','));
            expect('}');
        } else if (c == '[') {
            result.kind = Json::Kind::array;
            ++position_;
            if (take(']')) return result;
            do { result.array.push_back(value(depth + 1)); } while (take(','));
            expect(']');
        } else if (c == '"') {
            result.kind = Json::Kind::string;
            result.string = string();
        } else if (ascii_digit(c)) {
            result.kind = Json::Kind::number;
            const std::size_t start = position_;
            while (position_ < input_.size() && ascii_digit(input_[position_])) {
                const auto digit = static_cast<std::uint64_t>(input_[position_++] - '0');
                if (result.number > (UINT64_MAX - digit) / 10u) fail("JSON integer overflow");
                result.number = result.number * 10u + digit;
            }
            if (position_ - start > 1 && c == '0') fail("Leading zero in JSON integer");
            // All numeric schema fields are unsigned integers; fractional and
            // exponent representations are deliberately rejected without rounding.
            if (position_ < input_.size() && (input_[position_] == '.' || input_[position_] == 'e' || input_[position_] == 'E')) {
                fail("Only unsigned JSON integers are supported");
            }
        } else if (input_.substr(position_, 4) == "true") {
            result.kind = Json::Kind::boolean;
            result.boolean = true;
            position_ += 4;
        } else if (input_.substr(position_, 5) == "false") {
            result.kind = Json::Kind::boolean;
            position_ += 5;
        } else if (input_.substr(position_, 4) == "null") {
            position_ += 4;
        } else {
            fail("Invalid JSON value");
        }
        return result;
    }
};

const std::map<std::string, Json>& object(const Json& value) {
    require(value.kind == Json::Kind::object, "Expected JSON object");
    return value.object;
}

void allowed_members(const Json& value, std::initializer_list<std::string_view> allowed) {
    for (const auto& entry : object(value)) {
        require(std::find(allowed.begin(), allowed.end(), entry.first) != allowed.end(), "Unknown JSON member");
    }
}

const Json& member(const Json& value, const char* key) {
    const auto& entries = object(value);
    const auto found = entries.find(key);
    require(found != entries.end(), "Missing required JSON member");
    return found->second;
}

std::string text(const Json& value) {
    require(value.kind == Json::Kind::string, "Expected JSON string");
    return value.string;
}

std::uint32_t uint32(const Json& value) {
    require(value.kind == Json::Kind::number && value.number <= UINT32_MAX, "Expected unsigned 32-bit integer");
    return static_cast<std::uint32_t>(value.number);
}

std::uint32_t decimal_key(std::string_view key) {
    require(!key.empty() && key.size() <= 10 && (key.size() == 1 || key.front() != '0'), "Invalid numeric asset key");
    std::uint64_t number = 0;
    for (const char c : key) {
        require(ascii_digit(c), "Invalid numeric asset key");
        number = number * 10u + static_cast<std::uint64_t>(c - '0');
    }
    require(number <= UINT32_MAX, "Numeric asset key overflow");
    return static_cast<std::uint32_t>(number);
}

template <std::size_t N>
std::size_t enum_index(const std::array<std::string_view, N>& names, std::string_view name) {
    const auto found = std::find(names.begin(), names.end(), name);
    require(found != names.end(), "Unknown asset enum name");
    return static_cast<std::size_t>(found - names.begin());
}

CharacterAnimationClip decode_clip(const Json& value) {
    allowed_members(value, {"frames", "frame_ticks", "loop"});
    CharacterAnimationClip clip;
    const auto& frames = member(value, "frames");
    require(frames.kind == Json::Kind::array, "Expected frame array");
    for (const auto& frame : frames.array) clip.frames.push_back(text(frame));
    clip.frame_ticks = uint32(member(value, "frame_ticks"));
    const auto& loop = member(value, "loop");
    require(loop.kind == Json::Kind::boolean, "Expected clip loop boolean");
    clip.loop = loop.boolean;
    return clip;
}

CharacterAssetProfile decode_profile(const Json& value) {
    allowed_members(value, {"id", "names", "kit_palette", "field_clips", "portraits", "cinema_layers", "special_moves"});
    CharacterAssetProfile profile;
    profile.character_id = uint32(member(value, "id"));
    for (const auto& entry : object(value)) {
        const auto& key = entry.first;
        const auto& child = entry.second;
        if (key == "names") {
            allowed_members(child, {"en", "ar", "ja"});
            for (const auto& name : object(child)) {
                if (name.first == "en") profile.names.en = text(name.second);
                if (name.first == "ar") profile.names.ar = text(name.second);
                if (name.first == "ja") profile.names.ja = text(name.second);
            }
        } else if (key == "kit_palette") {
            for (const auto& color : object(child)) profile.kit_palette.emplace(color.first, uint32(color.second));
        } else if (key == "field_clips") {
            for (const auto& clip : object(child)) {
                profile.field_clips.emplace(static_cast<FieldAnimation>(enum_index(action_names, clip.first)), decode_clip(clip.second));
            }
        } else if (key == "portraits") {
            for (const auto& portrait : object(child)) {
                profile.portraits.emplace(static_cast<PortraitExpression>(enum_index(expression_names, portrait.first)), text(portrait.second));
            }
        } else if (key == "cinema_layers") {
            for (const auto& layer : object(child)) profile.cinema_layers.emplace(layer.first, text(layer.second));
        } else if (key == "special_moves") {
            for (const auto& move : object(child)) {
                allowed_members(move.second, {"visual", "sfx", "bgm"});
                SpecialMoveAssetOverrides overrides;
                for (const auto& field : object(move.second)) {
                    if (field.first == "visual") overrides.visual = text(field.second);
                    if (field.first == "sfx") overrides.sfx = text(field.second);
                    if (field.first == "bgm") overrides.bgm = text(field.second);
                }
                profile.special_moves.emplace(decimal_key(move.first), std::move(overrides));
            }
        }
    }
    return profile;
}

// Bounded writer rather than streams: no locale-sensitive numbers/whitespace.
class JsonWriter {
public:
    std::string output;

    void raw(std::string_view value) {
        require(value.size() <= max_json_bytes - output.size(), "Character catalog JSON exceeds 8 MiB");
        output.append(value);
    }
    void number(std::uint32_t value) { raw(std::to_string(value)); }
    void quoted(std::string_view value) {
        raw("\"");
        for (const char c : value) {
            if (c == '"' || c == '\\') raw("\\");
            raw(std::string_view(&c, 1));
        }
        raw("\"");
    }
};

void write_profile(JsonWriter& out, const CharacterAssetProfile& profile) {
    out.raw("{\"id\":"); out.number(profile.character_id);
    out.raw(",\"names\":{\"en\":"); out.quoted(profile.names.en);
    out.raw(",\"ar\":"); out.quoted(profile.names.ar);
    out.raw(",\"ja\":"); out.quoted(profile.names.ja);
    out.raw("},\"kit_palette\":{");
    bool first = true;
    for (const auto& entry : profile.kit_palette) {
        if (!first) out.raw(",");
        first = false;
        out.quoted(entry.first); out.raw(":"); out.number(entry.second);
    }
    out.raw("},\"field_clips\":{");
    first = true;
    for (const auto& entry : profile.field_clips) {
        if (!first) out.raw(",");
        first = false;
        out.quoted(action_names[static_cast<std::size_t>(entry.first)]);
        out.raw(":{\"frames\":[");
        bool first_frame = true;
        for (const auto& frame : entry.second.frames) {
            if (!first_frame) out.raw(",");
            first_frame = false;
            out.quoted(frame);
        }
        out.raw("],\"frame_ticks\":"); out.number(entry.second.frame_ticks);
        out.raw(entry.second.loop ? ",\"loop\":true}" : ",\"loop\":false}");
    }
    out.raw("},\"portraits\":{");
    first = true;
    for (const auto& entry : profile.portraits) {
        if (!first) out.raw(",");
        first = false;
        out.quoted(expression_names[static_cast<std::size_t>(entry.first)]);
        out.raw(":"); out.quoted(entry.second);
    }
    out.raw("},\"cinema_layers\":{");
    first = true;
    for (const auto& entry : profile.cinema_layers) {
        if (!first) out.raw(",");
        first = false;
        out.quoted(entry.first); out.raw(":"); out.quoted(entry.second);
    }
    out.raw("},\"special_moves\":{");
    first = true;
    for (const auto& entry : profile.special_moves) {
        if (!first) out.raw(",");
        first = false;
        out.quoted(std::to_string(entry.first)); out.raw(":{");
        bool first_field = true;
        const auto field = [&](const char* key, const std::optional<std::string>& path) {
            if (!path) return;
            if (!first_field) out.raw(",");
            first_field = false;
            out.quoted(key); out.raw(":"); out.quoted(*path);
        };
        field("visual", entry.second.visual);
        field("sfx", entry.second.sfx);
        field("bgm", entry.second.bgm);
        out.raw("}");
    }
    out.raw("}}");
}

void merge_profile(CharacterAssetProfile& base, const CharacterAssetProfile& overlay) {
    if (!overlay.names.en.empty()) base.names.en = overlay.names.en;
    if (!overlay.names.ar.empty()) base.names.ar = overlay.names.ar;
    if (!overlay.names.ja.empty()) base.names.ja = overlay.names.ja;
    for (const auto& entry : overlay.kit_palette) base.kit_palette[entry.first] = entry.second;
    for (const auto& entry : overlay.field_clips) base.field_clips[entry.first] = entry.second;
    for (const auto& entry : overlay.portraits) base.portraits[entry.first] = entry.second;
    for (const auto& entry : overlay.cinema_layers) base.cinema_layers[entry.first] = entry.second;
    for (const auto& entry : overlay.special_moves) {
        auto& move = base.special_moves[entry.first];
        if (entry.second.visual) move.visual = entry.second.visual;
        if (entry.second.sfx) move.sfx = entry.second.sfx;
        if (entry.second.bgm) move.bgm = entry.second.bgm;
    }
}

const CharacterAssetProfile* find_profile(const CharacterAssetCatalog& catalog, CharacterId id) {
    const auto found = std::find_if(catalog.characters.begin(), catalog.characters.end(),
        [id](const CharacterAssetProfile& profile) { return profile.character_id == id; });
    return found == catalog.characters.end() ? nullptr : &*found;
}

} // namespace

bool is_safe_character_asset_path(std::string_view path) noexcept {
    if (path.empty() || path.size() > 512) return false;
    for (const char c : path) {
        if (!ascii_letter(c) && !ascii_digit(c) && c != '_' && c != '-' && c != '.' && c != '/') return false;
    }
    constexpr std::array<std::string_view, 19> forbidden = {
        "nes", "ips", "cmjpack", "ram", "exe", "dll", "rom", "bin", "fds", "unf",
        "unif", "bps", "ups", "com", "bat", "cmd", "ps1", "scr", "msi"
    };
    std::size_t start = 0;
    while (start < path.size()) {
        const auto slash = path.find('/', start);
        const auto end = slash == std::string_view::npos ? path.size() : slash;
        const auto component = path.substr(start, end - start);
        if (component.empty() || component.size() > 255 || component == "." || component == ".." || component.back() == '.') return false;
        const auto basename = component.substr(0, component.find('.'));
        if (equals_folded(basename, "con") || equals_folded(basename, "prn") ||
            equals_folded(basename, "aux") || equals_folded(basename, "nul")) return false;
        if (basename.size() == 4 && ascii_digit(basename[3]) &&
            (equals_folded(basename.substr(0, 3), "com") || equals_folded(basename.substr(0, 3), "lpt"))) return false;
        auto dot = component.find('.');
        while (dot != std::string_view::npos) {
            const auto next = component.find('.', dot + 1);
            const auto extension = component.substr(dot + 1, next == std::string_view::npos ? component.size() - dot - 1 : next - dot - 1);
            for (const auto denied : forbidden) if (equals_folded(extension, denied)) return false;
            dot = next;
        }
        if (slash == std::string_view::npos) return true;
        start = slash + 1;
    }
    return false;
}

CharacterDisplayName CharacterAssetProfile::display_name(CharacterLanguage language) const {
    switch (language) {
    case CharacterLanguage::en: return {names.en, false};
    case CharacterLanguage::ar: return {names.ar, true};
    case CharacterLanguage::ja: return {names.ja, false};
    default: throw std::invalid_argument("Invalid character language");
    }
}

void validate_character_asset_profile(const CharacterAssetProfile& profile) {
    validate_name(profile.names.en); validate_name(profile.names.ar); validate_name(profile.names.ja);
    require(profile.kit_palette.size() <= max_entries && profile.cinema_layers.size() <= max_entries &&
            profile.special_moves.size() <= max_entries, "Too many character asset entries");
    for (const auto& entry : profile.kit_palette) require(safe_key(entry.first), "Invalid kit palette key");
    for (const auto& entry : profile.field_clips) { validate_action(entry.first); validate_clip(entry.second); }
    for (const auto& entry : profile.portraits) { validate_expression(entry.first); validate_path(entry.second); }
    for (const auto& entry : profile.cinema_layers) {
        require(safe_key(entry.first), "Invalid cinema layer key"); validate_path(entry.second);
    }
    for (const auto& entry : profile.special_moves) {
        if (entry.second.visual) validate_path(*entry.second.visual);
        if (entry.second.sfx) validate_path(*entry.second.sfx);
        if (entry.second.bgm) validate_path(*entry.second.bgm);
    }
}

void validate_character_asset_catalog(const CharacterAssetCatalog& catalog) {
    require(catalog.characters.size() <= max_entries, "Catalog exceeds 4096 characters");
    std::set<CharacterId> seen;
    std::size_t nodes = 3; // root, version, characters array
    for (const auto& profile : catalog.characters) {
        require(seen.insert(profile.character_id).second, "Duplicate character ID");
        validate_character_asset_profile(profile);
        const auto profile_nodes = canonical_profile_nodes(profile);
        require(profile_nodes <= max_json_nodes - nodes, "Character catalog exceeds JSON node limit");
        nodes += profile_nodes;
    }
}

CharacterAssetCatalog parse_character_asset_catalog_json(std::string_view json) {
    const auto root = JsonParser(json).parse();
    allowed_members(root, {"version", "characters"});
    require(uint32(member(root, "version")) == 1, "Unsupported character catalog version");
    const auto& characters = member(root, "characters");
    require(characters.kind == Json::Kind::array, "Expected character array");
    require(characters.array.size() <= max_entries, "Catalog exceeds 4096 characters");
    CharacterAssetCatalog catalog;
    for (const auto& profile : characters.array) catalog.characters.push_back(decode_profile(profile));
    validate_character_asset_catalog(catalog);
    std::sort(catalog.characters.begin(), catalog.characters.end(),
        [](const CharacterAssetProfile& a, const CharacterAssetProfile& b) { return a.character_id < b.character_id; });
    // Optional omitted members are emitted canonically. Enforce that expanded
    // size before accepting a catalog so every successful parse can be saved.
    (void)serialize_character_asset_catalog_json(catalog);
    return catalog;
}

std::string serialize_character_asset_catalog_json(const CharacterAssetCatalog& catalog) {
    validate_character_asset_catalog(catalog);
    std::vector<const CharacterAssetProfile*> ordered;
    for (const auto& profile : catalog.characters) ordered.push_back(&profile);
    std::sort(ordered.begin(), ordered.end(),
        [](const CharacterAssetProfile* a, const CharacterAssetProfile* b) { return a->character_id < b->character_id; });
    JsonWriter out;
    out.raw("{\"version\":1,\"characters\":[");
    bool first = true;
    for (const auto* profile : ordered) {
        if (!first) out.raw(",");
        first = false;
        write_profile(out, *profile);
    }
    out.raw("]}");
    return std::move(out.output);
}

bool try_parse_character_asset_catalog_json(std::string_view json, CharacterAssetCatalog& destination, std::string& error) {
    try {
        auto parsed = parse_character_asset_catalog_json(json);
        destination.characters.swap(parsed.characters);
        error.clear();
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

bool try_serialize_character_asset_catalog_json(const CharacterAssetCatalog& catalog, std::string& destination, std::string& error) {
    try {
        auto serialized = serialize_character_asset_catalog_json(catalog);
        destination.swap(serialized);
        error.clear();
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

std::uint64_t character_asset_catalog_fingerprint(const CharacterAssetCatalog& catalog) {
    const auto json = serialize_character_asset_catalog_json(catalog);
    std::uint64_t hash = 14695981039346656037ULL;
    for (const char c : json) { hash ^= byte(c); hash *= 1099511628211ULL; }
    return hash;
}

CharacterAssetResolver::CharacterAssetResolver(
    CharacterAssetProfile base, CharacterAssetCatalog profiles, CharacterAssetCatalog pack)
    : classic_default_(std::move(base)), character_profiles_(std::move(profiles)), custom_pack_(std::move(pack)) {
    validate_character_asset_profile(classic_default_);
    validate_character_asset_catalog(character_profiles_);
    validate_character_asset_catalog(custom_pack_);
}

CharacterAssetResolver::CharacterAssetResolver(
    CharacterAssetCatalog defaults, CharacterAssetCatalog profiles,
    CharacterAssetCatalog pack, CharacterAssetProfile fallback)
    : classic_default_(std::move(fallback)), classic_defaults_(std::move(defaults)),
      character_profiles_(std::move(profiles)), custom_pack_(std::move(pack)) {
    validate_character_asset_profile(classic_default_);
    validate_character_asset_catalog(classic_defaults_);
    validate_character_asset_catalog(character_profiles_);
    validate_character_asset_catalog(custom_pack_);
}

CharacterAssetProfile CharacterAssetResolver::resolve(CharacterId id) const {
    auto result = classic_default_;
    if (const auto* defaults = find_profile(classic_defaults_, id)) merge_profile(result, *defaults);
    if (const auto* profile = find_profile(character_profiles_, id)) merge_profile(result, *profile);
    if (const auto* pack = find_profile(custom_pack_, id)) merge_profile(result, *pack);
    result.character_id = id;
    return result;
}

std::optional<std::string> CharacterAssetResolver::resolve_portrait(CharacterId id, PortraitExpression expression) const {
    validate_expression(expression);
    const auto profile = resolve(id);
    auto found = profile.portraits.find(expression);
    if (found == profile.portraits.end()) found = profile.portraits.find(PortraitExpression::neutral);
    if (found == profile.portraits.end()) return std::nullopt;
    return found->second;
}

std::optional<std::string> CharacterAssetResolver::resolve_cinema_layer(CharacterId id, std::string_view layer) const {
    const auto profile = resolve(id);
    const auto found = profile.cinema_layers.find(std::string(layer));
    if (found == profile.cinema_layers.end()) return std::nullopt;
    return found->second;
}

SpecialMoveAssetOverrides CharacterAssetResolver::resolve_special_move(CharacterId id, SpecialMoveId move) const {
    const auto profile = resolve(id);
    const auto found = profile.special_moves.find(move);
    return found == profile.special_moves.end() ? SpecialMoveAssetOverrides{} : found->second;
}

CharacterAnimationSample evaluate_character_animation_clip(const CharacterAnimationClip& clip, std::uint64_t elapsed_ticks) {
    validate_clip(clip);
    const auto step = elapsed_ticks / clip.frame_ticks;
    const auto count = static_cast<std::uint64_t>(clip.frames.size());
    const bool finished = !clip.loop && step >= count;
    const auto index = static_cast<std::size_t>(clip.loop ? step % count : std::min(step, count - 1));
    return {clip.frames[index], index, finished};
}

CharacterAnimationController::CharacterAnimationController(CharacterAssetResolver resolver) : resolver_(std::move(resolver)) {}

std::optional<CharacterAnimationSample> CharacterAnimationController::at_tick(
    CharacterId id, FieldAnimation action, std::uint64_t elapsed_ticks) const {
    validate_action(action);
    const auto profile = resolver_.resolve(id);
    const auto found = profile.field_clips.find(action);
    if (found == profile.field_clips.end()) return std::nullopt;
    return evaluate_character_animation_clip(found->second, elapsed_ticks);
}

} // namespace captain::agy
