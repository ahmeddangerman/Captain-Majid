#include "captain/classic_agy_scene_director.hpp"
#include <algorithm>
#include <initializer_list>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

namespace captain::agy {
namespace {

constexpr std::size_t max_json_bytes = 8u * 1024u * 1024u;
constexpr std::size_t max_text_bytes = 65536u;
constexpr std::size_t max_records = 10000u;
constexpr std::size_t max_json_nodes = 200000u;

bool fail(std::string& error, std::string message) {
    error = std::move(message);
    return false;
}

bool valid_utf8(std::string_view text) noexcept {
    for (std::size_t i = 0; i < text.size();) {
        const auto lead = static_cast<unsigned char>(text[i++]);
        if (lead < 0x80u) continue;
        unsigned int count = 0;
        std::uint32_t point = 0;
        std::uint32_t minimum = 0;
        if (lead >= 0xc2u && lead <= 0xdfu) { count = 1; point = lead & 0x1fu; minimum = 0x80u; }
        else if (lead >= 0xe0u && lead <= 0xefu) { count = 2; point = lead & 0x0fu; minimum = 0x800u; }
        else if (lead >= 0xf0u && lead <= 0xf4u) { count = 3; point = lead & 0x07u; minimum = 0x10000u; }
        else return false;
        if (text.size() - i < count) return false;
        for (unsigned int j = 0; j < count; ++j) {
            const auto next = static_cast<unsigned char>(text[i++]);
            if ((next & 0xc0u) != 0x80u) return false;
            point = (point << 6u) | (next & 0x3fu);
        }
        if (point < minimum || point > 0x10ffffu || (point >= 0xd800u && point <= 0xdfffu)) return false;
    }
    return true;
}

bool valid_text(std::string_view text) noexcept {
    if (text.size() > max_text_bytes || !valid_utf8(text)) return false;
    for (const auto c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if ((byte < 0x20u && c != '\n' && c != '\r' && c != '\t') || byte == 0x7fu) return false;
    }
    return true;
}

bool valid_text(const SceneText& text, bool required) noexcept {
    if (!valid_text(text.en) || !valid_text(text.ar) || !valid_text(text.ja)) return false;
    if (!required) return true;
    for (const auto* part : {&text.en, &text.ar, &text.ja}) {
        if (part->find_first_not_of(" \t\r\n") == std::string::npos) return false;
    }
    return true;
}

bool valid_id(std::string_view id) noexcept {
    return !id.empty() && id.size() <= 128u && valid_text(id) &&
           id.find_first_of(" \t\r\n") == std::string_view::npos;
}

std::string lower_ascii(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}

bool valid_asset(std::string_view path, bool audio) {
    if (path.size() > 1024u || path.substr(0, 7) != "assets/") return false;
    for (const auto c : path) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '_' || c == '-' || c == '/' || c == '.')) return false;
    }
    std::size_t start = 0;
    while (start < path.size()) {
        const auto end = path.find('/', start);
        const auto segment = path.substr(start, end == std::string_view::npos ? end : end - start);
        if (segment.empty() || segment.front() == '.' || segment.back() == '.') return false;
        const auto stem = lower_ascii(segment.substr(0, segment.find('.')));
        if (stem == "con" || stem == "prn" || stem == "aux" || stem == "nul" ||
            (stem.size() == 4u && stem[3] >= '1' && stem[3] <= '9' &&
             (stem.substr(0, 3) == "com" || stem.substr(0, 3) == "lpt"))) return false;
        if (end == std::string_view::npos) break;
        start = end + 1;
        if (start == path.size()) return false;
    }
    const auto dot = path.find_last_of('.');
    if (dot == std::string_view::npos || dot < path.find_last_of('/')) return false;
    const auto extension = lower_ascii(path.substr(dot));
    if (audio) return extension == ".ogg" || extension == ".wav" || extension == ".flac" ||
                      extension == ".mp3" || extension == ".opus" || extension == ".mid";
    return extension == ".png" || extension == ".bmp" || extension == ".webp" ||
           extension == ".jpg" || extension == ".jpeg" || extension == ".gif";
}

bool bounded(std::int32_t value, std::int32_t low, std::int32_t high) noexcept {
    return value >= low && value <= high;
}
bool valid_easing(SceneEasing easing) noexcept {
    return easing == SceneEasing::step || easing == SceneEasing::linear;
}
bool valid_kind(SceneLayerKind kind) noexcept {
    return kind == SceneLayerKind::background || kind == SceneLayerKind::speed_lines ||
           kind == SceneLayerKind::character_sprite || kind == SceneLayerKind::portrait ||
           kind == SceneLayerKind::overlay_fx;
}
bool valid_tick(const SceneDocument& doc, SceneTick tick) noexcept {
    return tick >= 0 && tick < doc.duration_ticks;
}

void require_document(const SceneDocument& document) {
    std::string error;
    if (!validate_scene_document(document, error)) throw std::invalid_argument(error);
}

std::int32_t interpolate(std::int32_t a, std::int32_t b, SceneTick from, SceneTick to, SceneTick tick) noexcept {
    const auto delta = static_cast<std::int64_t>(b) - a;
    return static_cast<std::int32_t>(static_cast<std::int64_t>(a) + delta * (tick - from) / (to - from));
}

template<class Key> const Key* previous_key(const std::vector<Key>& keys, SceneTick tick) {
    const auto after = std::upper_bound(keys.begin(), keys.end(), tick,
        [](SceneTick value, const Key& key) { return value < key.tick; });
    return after == keys.begin() ? nullptr : &*(after - 1);
}

SceneSnapshot evaluate_validated(const SceneDocument& doc, SceneTick tick) {
    SceneSnapshot result;
    result.scene_id = doc.id;
    result.tick = tick;
    result.layers.reserve(doc.layers.size());
    for (const auto& track : doc.layers) {
        SceneResolvedLayer layer;
        layer.id = track.id;
        layer.kind = track.kind;
        layer.asset_path = track.asset_path;
        const auto* key = previous_key(track.keyframes, tick);
        if (key != nullptr) {
            layer.value = *key;
            if (key->easing == SceneEasing::linear && key != &track.keyframes.back()) {
                const auto& next = *(key + 1);
                layer.value.x = interpolate(key->x, next.x, key->tick, next.tick, tick);
                layer.value.y = interpolate(key->y, next.y, key->tick, next.tick, tick);
                layer.value.scale_bp = interpolate(key->scale_bp, next.scale_bp, key->tick, next.tick, tick);
                layer.value.opacity_bp = interpolate(key->opacity_bp, next.opacity_bp, key->tick, next.tick, tick);
            }
            layer.visible = layer.value.opacity_bp != 0;
        }
        layer.value.tick = tick;
        result.layers.push_back(std::move(layer));
    }
    auto& camera = result.camera;
    const auto* key = previous_key(doc.camera_track, tick);
    if (key != nullptr) {
        camera.value = *key;
        if (key->easing == SceneEasing::linear && key != &doc.camera_track.back()) {
            const auto& next = *(key + 1);
            camera.value.pan_x = interpolate(key->pan_x, next.pan_x, key->tick, next.tick, tick);
            camera.value.pan_y = interpolate(key->pan_y, next.pan_y, key->tick, next.tick, tick);
            camera.value.zoom_bp = interpolate(key->zoom_bp, next.zoom_bp, key->tick, next.tick, tick);
            camera.value.shake_amplitude = interpolate(key->shake_amplitude, next.shake_amplitude, key->tick, next.tick, tick);
            camera.value.flash_alpha = interpolate(key->flash_alpha, next.flash_alpha, key->tick, next.tick, tick);
        }
    }
    camera.value.tick = tick;
    switch (tick % 4) {
        case 0: camera.shake_x = camera.value.shake_amplitude; break;
        case 1: camera.shake_y = -camera.value.shake_amplitude; break;
        case 2: camera.shake_x = -camera.value.shake_amplitude; break;
        case 3: camera.shake_y = camera.value.shake_amplitude; break;
    }
    camera.resolved_pan_x = camera.value.pan_x + camera.shake_x;
    camera.resolved_pan_y = camera.value.pan_y + camera.shake_y;
    for (const auto& cue : doc.audio_cues) {
        if (cue.tick > tick) break;
        if (!cue.bgm_cue.empty()) result.active_bgm = cue.bgm_cue;
        if (cue.tick == tick) result.audio_cues.push_back(cue);
    }
    for (const auto& cue : doc.dialogue_cues) {
        if (cue.start_tick > tick) break;
        if (tick < cue.end_tick) result.dialogue.push_back({cue, false, true, false});
    }
    return result;
}

const SceneDialogueCue& find_dialogue(const SceneDocument& doc, std::string_view id) {
    for (const auto& cue : doc.dialogue_cues) if (cue.id == id) return cue;
    throw std::invalid_argument("unknown dialogue id");
}
SceneTick choice_target(const SceneDocument& doc, const SceneDialogueCue& cue, std::string_view id) {
    for (const auto& choice : cue.choices) {
        if (choice.id != id) continue;
        for (const auto& marker : doc.markers) if (marker.id == choice.target_id) return marker.tick;
    }
    throw std::invalid_argument("unknown choice or target id");
}

bool text_fits_json_budget(const SceneDocument& doc) noexcept {
    // Raw string bytes are a lower bound on encoded JSON size. Reject oversized
    // authoring documents before copying text into the serialization DOM. The
    // bounded writer also accounts for syntax, numbers and escape expansion.
    std::size_t remaining = max_json_bytes;
    const auto take = [&](std::string_view value) {
        if (value.size() > remaining) return false;
        remaining -= value.size();
        return true;
    };
    const auto text = [&](const SceneText& value) { return take(value.en) && take(value.ar) && take(value.ja); };
    if (!take(doc.id)) return false;
    for (const auto& layer : doc.layers) {
        if (!take(layer.id) || !take(layer.asset_path)) return false;
    }
    for (const auto& cue : doc.audio_cues) {
        if (!take(cue.id) || !take(cue.bgm_cue) || !take(cue.sfx_cue)) return false;
    }
    for (const auto& cue : doc.dialogue_cues) {
        if (!take(cue.id) || !text(cue.speaker) || !text(cue.text)) return false;
        for (const auto& choice : cue.choices) {
            if (!take(choice.id) || !text(choice.label) || !take(choice.target_id)) return false;
        }
    }
    for (const auto& marker : doc.markers) if (!take(marker.id)) return false;
    return true;
}

// This parser/DOM is intentionally translation-unit local, including UTF-8 helpers.
struct Json {
    enum class Kind { object, array, string, integer, boolean } kind = Kind::object;
    std::string text;
    std::int64_t integer = 0;
    bool boolean = false;
    std::vector<std::pair<std::string, Json>> members;
    std::vector<Json> elements;
};

[[noreturn]] void json_error(const char* message) { throw std::invalid_argument(message); }

void append_utf8(std::string& output, std::uint32_t point) {
    if (point <= 0x7fu) output.push_back(static_cast<char>(point));
    else if (point <= 0x7ffu) {
        output.push_back(static_cast<char>(0xc0u | (point >> 6u)));
        output.push_back(static_cast<char>(0x80u | (point & 0x3fu)));
    } else if (point <= 0xffffu) {
        output.push_back(static_cast<char>(0xe0u | (point >> 12u)));
        output.push_back(static_cast<char>(0x80u | ((point >> 6u) & 0x3fu)));
        output.push_back(static_cast<char>(0x80u | (point & 0x3fu)));
    } else {
        output.push_back(static_cast<char>(0xf0u | (point >> 18u)));
        output.push_back(static_cast<char>(0x80u | ((point >> 12u) & 0x3fu)));
        output.push_back(static_cast<char>(0x80u | ((point >> 6u) & 0x3fu)));
        output.push_back(static_cast<char>(0x80u | (point & 0x3fu)));
    }
}

class JsonParser {
public:
    explicit JsonParser(std::string_view input) : input_(input) {}
    Json parse() {
        if (input_.size() > max_json_bytes) json_error("JSON exceeds 8 MiB limit");
        auto result = value(0);
        whitespace();
        if (position_ != input_.size()) json_error("trailing JSON input");
        return result;
    }
private:
    void whitespace() noexcept {
        while (position_ < input_.size() && (input_[position_] == ' ' || input_[position_] == '\n' ||
               input_[position_] == '\r' || input_[position_] == '\t')) ++position_;
    }
    bool take(char c) {
        whitespace();
        if (position_ == input_.size() || input_[position_] != c) return false;
        ++position_;
        return true;
    }
    void need(char c) { if (!take(c)) json_error("missing JSON delimiter"); }
    std::uint32_t hex4() {
        if (input_.size() - position_ < 4u) json_error("truncated Unicode escape");
        std::uint32_t result = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = input_[position_++];
            result <<= 4u;
            if (c >= '0' && c <= '9') result |= static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') result |= static_cast<std::uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') result |= static_cast<std::uint32_t>(c - 'A' + 10);
            else json_error("invalid Unicode escape");
        }
        return result;
    }
    std::string string() {
        need('"');
        std::string result;
        while (position_ < input_.size()) {
            const char c = input_[position_++];
            if (c == '"') {
                if (!valid_utf8(result)) json_error("invalid UTF-8 in JSON string");
                return result;
            }
            if (static_cast<unsigned char>(c) < 0x20u) json_error("unescaped JSON control character");
            if (c != '\\') result.push_back(c);
            else {
                if (position_ == input_.size()) json_error("truncated JSON escape");
                const char escaped = input_[position_++];
                switch (escaped) {
                    case '"': case '\\': case '/': result.push_back(escaped); break;
                    case 'b': result.push_back('\b'); break;
                    case 'f': result.push_back('\f'); break;
                    case 'n': result.push_back('\n'); break;
                    case 'r': result.push_back('\r'); break;
                    case 't': result.push_back('\t'); break;
                    case 'u': {
                        auto point = hex4();
                        if (point >= 0xd800u && point <= 0xdbffu) {
                            if (input_.size() - position_ < 2u || input_[position_] != '\\' ||
                                input_[position_ + 1] != 'u') json_error("unpaired high surrogate");
                            position_ += 2;
                            const auto low = hex4();
                            if (low < 0xdc00u || low > 0xdfffu) json_error("invalid low surrogate");
                            point = 0x10000u + ((point - 0xd800u) << 10u) + (low - 0xdc00u);
                        } else if (point >= 0xdc00u && point <= 0xdfffu) json_error("unpaired low surrogate");
                        append_utf8(result, point);
                        break;
                    }
                    default: json_error("invalid JSON escape");
                }
            }
            if (result.size() > max_text_bytes) json_error("JSON string exceeds 64 KiB limit");
        }
        json_error("unterminated JSON string");
    }
    Json number() {
        const bool negative = input_[position_] == '-';
        if (negative) ++position_;
        if (position_ == input_.size() || input_[position_] < '0' || input_[position_] > '9')
            json_error("invalid JSON integer");
        const bool zero = input_[position_] == '0';
        const auto start = position_;
        const std::uint64_t limit = static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)()) +
                                    (negative ? 1u : 0u);
        std::uint64_t magnitude = 0;
        while (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') {
            const auto digit = static_cast<std::uint64_t>(input_[position_++] - '0');
            if (magnitude > (limit - digit) / 10u) json_error("JSON integer overflow");
            magnitude = magnitude * 10u + digit;
        }
        if (zero && position_ - start != 1u) json_error("leading zero in JSON integer");
        Json result;
        result.kind = Json::Kind::integer;
        if (!negative) result.integer = static_cast<std::int64_t>(magnitude);
        else if (magnitude == limit) result.integer = (std::numeric_limits<std::int64_t>::min)();
        else result.integer = -static_cast<std::int64_t>(magnitude);
        return result;
    }
    Json value(unsigned int depth) {
        if (depth > 32u || ++nodes_ > max_json_nodes) json_error("JSON resource limit exceeded");
        whitespace();
        if (position_ == input_.size()) json_error("missing JSON value");
        Json result;
        const auto c = input_[position_];
        if (c == '{') {
            ++position_;
            if (take('}')) return result;
            do {
                if (result.members.size() >= 32u) json_error("too many JSON object fields");
                auto name = string();
                for (const auto& member : result.members) if (member.first == name) json_error("duplicate JSON field");
                need(':');
                auto child = value(depth + 1);
                result.members.emplace_back(std::move(name), std::move(child));
            } while (take(','));
            need('}');
        } else if (c == '[') {
            result.kind = Json::Kind::array;
            ++position_;
            if (take(']')) return result;
            do { result.elements.push_back(value(depth + 1)); } while (take(','));
            need(']');
        } else if (c == '"') {
            result.kind = Json::Kind::string;
            result.text = string();
        } else if (c == '-' || (c >= '0' && c <= '9')) return number();
        else if (input_.substr(position_, 4) == "true") {
            result.kind = Json::Kind::boolean;
            result.boolean = true;
            position_ += 4;
        } else if (input_.substr(position_, 5) == "false") {
            result.kind = Json::Kind::boolean;
            position_ += 5;
        } else json_error("unsupported or malformed JSON value");
        return result;
    }
    std::string_view input_;
    std::size_t position_ = 0;
    std::size_t nodes_ = 0;
};

const Json& member(const Json& object, std::string_view name) {
    if (object.kind != Json::Kind::object) json_error("expected JSON object");
    for (const auto& item : object.members) if (item.first == name) return item.second;
    json_error("missing JSON field");
}
void fields(const Json& object, std::initializer_list<std::string_view> names) {
    if (object.kind != Json::Kind::object || object.members.size() != names.size())
        json_error("missing or unknown JSON fields");
    for (const auto name : names) static_cast<void>(member(object, name));
}
const std::string& as_string(const Json& value) {
    if (value.kind != Json::Kind::string) json_error("expected JSON string");
    return value.text;
}
std::int32_t as_integer(const Json& value) {
    if (value.kind != Json::Kind::integer || value.integer < (std::numeric_limits<std::int32_t>::min)() ||
        value.integer > (std::numeric_limits<std::int32_t>::max)()) json_error("expected int32 JSON integer");
    return static_cast<std::int32_t>(value.integer);
}
bool as_boolean(const Json& value) {
    if (value.kind != Json::Kind::boolean) json_error("expected JSON boolean");
    return value.boolean;
}
const std::vector<Json>& as_array(const Json& value) {
    if (value.kind != Json::Kind::array) json_error("expected JSON array");
    return value.elements;
}
SceneEasing as_easing(const Json& value) {
    const auto& text = as_string(value);
    if (text == "step") return SceneEasing::step;
    if (text == "linear") return SceneEasing::linear;
    json_error("unknown easing");
}
SceneLayerKind as_layer_kind(const Json& value) {
    const auto& text = as_string(value);
    if (text == "background") return SceneLayerKind::background;
    if (text == "speed_lines") return SceneLayerKind::speed_lines;
    if (text == "character_sprite") return SceneLayerKind::character_sprite;
    if (text == "portrait") return SceneLayerKind::portrait;
    if (text == "overlay_fx") return SceneLayerKind::overlay_fx;
    json_error("unknown layer kind");
}
SceneText read_text(const Json& value) {
    fields(value, {"en", "ar", "ja"});
    return {as_string(member(value, "en")), as_string(member(value, "ar")), as_string(member(value, "ja"))};
}
SceneDocument read_document(const Json& root) {
    fields(root, {"format_version", "id", "duration_ticks", "fps", "layers", "camera_track",
                  "audio_cues", "dialogue_cues", "markers"});
    SceneDocument result;
    const auto version = as_integer(member(root, "format_version"));
    if (version != 1) json_error("unsupported scene format version");
    result.format_version = 1;
    result.id = as_string(member(root, "id"));
    result.duration_ticks = as_integer(member(root, "duration_ticks"));
    result.fps = as_integer(member(root, "fps"));
    for (const auto& item : as_array(member(root, "layers"))) {
        fields(item, {"id", "kind", "asset_path", "keyframes"});
        SceneLayerTrack layer;
        layer.id = as_string(member(item, "id"));
        layer.kind = as_layer_kind(member(item, "kind"));
        layer.asset_path = as_string(member(item, "asset_path"));
        for (const auto& key : as_array(member(item, "keyframes"))) {
            fields(key, {"tick", "x", "y", "scale_bp", "opacity_bp", "flip_x", "flip_y", "frame_index", "easing"});
            layer.keyframes.push_back({as_integer(member(key, "tick")), as_integer(member(key, "x")),
                as_integer(member(key, "y")), as_integer(member(key, "scale_bp")), as_integer(member(key, "opacity_bp")),
                as_boolean(member(key, "flip_x")), as_boolean(member(key, "flip_y")),
                as_integer(member(key, "frame_index")), as_easing(member(key, "easing"))});
        }
        result.layers.push_back(std::move(layer));
    }
    for (const auto& key : as_array(member(root, "camera_track"))) {
        fields(key, {"tick", "pan_x", "pan_y", "zoom_bp", "shake_amplitude", "flash_alpha", "easing"});
        result.camera_track.push_back({as_integer(member(key, "tick")), as_integer(member(key, "pan_x")),
            as_integer(member(key, "pan_y")), as_integer(member(key, "zoom_bp")),
            as_integer(member(key, "shake_amplitude")), as_integer(member(key, "flash_alpha")),
            as_easing(member(key, "easing"))});
    }
    for (const auto& item : as_array(member(root, "audio_cues"))) {
        fields(item, {"id", "tick", "bgm_cue", "sfx_cue"});
        result.audio_cues.push_back({as_string(member(item, "id")), as_integer(member(item, "tick")),
            as_string(member(item, "bgm_cue")), as_string(member(item, "sfx_cue"))});
    }
    for (const auto& item : as_array(member(root, "dialogue_cues"))) {
        fields(item, {"id", "start_tick", "end_tick", "speaker", "text", "choices"});
        SceneDialogueCue cue;
        cue.id = as_string(member(item, "id"));
        cue.start_tick = as_integer(member(item, "start_tick"));
        cue.end_tick = as_integer(member(item, "end_tick"));
        cue.speaker = read_text(member(item, "speaker"));
        cue.text = read_text(member(item, "text"));
        for (const auto& choice : as_array(member(item, "choices"))) {
            fields(choice, {"id", "label", "target_id"});
            cue.choices.push_back({as_string(member(choice, "id")), read_text(member(choice, "label")),
                                  as_string(member(choice, "target_id"))});
        }
        result.dialogue_cues.push_back(std::move(cue));
    }
    for (const auto& item : as_array(member(root, "markers"))) {
        fields(item, {"id", "tick"});
        result.markers.push_back({as_string(member(item, "id")), as_integer(member(item, "tick"))});
    }
    return result;
}

Json string_json(std::string_view text) {
    Json result;
    result.kind = Json::Kind::string;
    result.text = text;
    return result;
}
Json integer_json(std::int64_t number) {
    Json result;
    result.kind = Json::Kind::integer;
    result.integer = number;
    return result;
}
Json boolean_json(bool value) {
    Json result;
    result.kind = Json::Kind::boolean;
    result.boolean = value;
    return result;
}
Json object_json(std::initializer_list<std::pair<std::string, Json>> members) {
    Json result;
    result.members = members;
    return result;
}
template<class T, class Convert> Json array_json(const std::vector<T>& items, Convert convert) {
    Json result;
    result.kind = Json::Kind::array;
    result.elements.reserve(items.size());
    for (const auto& item : items) result.elements.push_back(convert(item));
    return result;
}
Json text_json(const SceneText& text) {
    return object_json({{"en", string_json(text.en)}, {"ar", string_json(text.ar)}, {"ja", string_json(text.ja)}});
}
Json easing_json(SceneEasing easing) { return string_json(easing == SceneEasing::step ? "step" : "linear"); }
Json layer_kind_json(SceneLayerKind kind) {
    switch (kind) {
        case SceneLayerKind::background: return string_json("background");
        case SceneLayerKind::speed_lines: return string_json("speed_lines");
        case SceneLayerKind::character_sprite: return string_json("character_sprite");
        case SceneLayerKind::portrait: return string_json("portrait");
        case SceneLayerKind::overlay_fx: return string_json("overlay_fx");
    }
    json_error("unknown layer kind");
}
Json document_json(const SceneDocument& doc) {
    auto layers = array_json(doc.layers, [](const SceneLayerTrack& layer) {
        auto keys = array_json(layer.keyframes, [](const SceneLayerKeyframe& key) {
            return object_json({{"tick", integer_json(key.tick)}, {"x", integer_json(key.x)}, {"y", integer_json(key.y)},
                {"scale_bp", integer_json(key.scale_bp)}, {"opacity_bp", integer_json(key.opacity_bp)},
                {"flip_x", boolean_json(key.flip_x)}, {"flip_y", boolean_json(key.flip_y)},
                {"frame_index", integer_json(key.frame_index)}, {"easing", easing_json(key.easing)}});
        });
        return object_json({{"id", string_json(layer.id)}, {"kind", layer_kind_json(layer.kind)},
                            {"asset_path", string_json(layer.asset_path)}, {"keyframes", std::move(keys)}});
    });
    auto camera = array_json(doc.camera_track, [](const SceneCameraKeyframe& key) {
        return object_json({{"tick", integer_json(key.tick)}, {"pan_x", integer_json(key.pan_x)},
            {"pan_y", integer_json(key.pan_y)}, {"zoom_bp", integer_json(key.zoom_bp)},
            {"shake_amplitude", integer_json(key.shake_amplitude)}, {"flash_alpha", integer_json(key.flash_alpha)},
            {"easing", easing_json(key.easing)}});
    });
    auto audio = array_json(doc.audio_cues, [](const SceneAudioCue& cue) {
        return object_json({{"id", string_json(cue.id)}, {"tick", integer_json(cue.tick)},
                            {"bgm_cue", string_json(cue.bgm_cue)}, {"sfx_cue", string_json(cue.sfx_cue)}});
    });
    auto dialogue = array_json(doc.dialogue_cues, [](const SceneDialogueCue& cue) {
        auto choices = array_json(cue.choices, [](const SceneChoice& choice) {
            return object_json({{"id", string_json(choice.id)}, {"label", text_json(choice.label)},
                                {"target_id", string_json(choice.target_id)}});
        });
        return object_json({{"id", string_json(cue.id)}, {"start_tick", integer_json(cue.start_tick)},
            {"end_tick", integer_json(cue.end_tick)}, {"speaker", text_json(cue.speaker)},
            {"text", text_json(cue.text)}, {"choices", std::move(choices)}});
    });
    auto markers = array_json(doc.markers, [](const SceneMarker& marker) {
        return object_json({{"id", string_json(marker.id)}, {"tick", integer_json(marker.tick)}});
    });
    return object_json({{"format_version", integer_json(doc.format_version)}, {"id", string_json(doc.id)},
        {"duration_ticks", integer_json(doc.duration_ticks)}, {"fps", integer_json(doc.fps)},
        {"layers", std::move(layers)}, {"camera_track", std::move(camera)}, {"audio_cues", std::move(audio)},
        {"dialogue_cues", std::move(dialogue)}, {"markers", std::move(markers)}});
}

void write_string(std::string& output, std::string_view text) {
    constexpr char digits[] = "0123456789abcdef";
    output.push_back('"');
    for (const auto c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') { output.push_back('\\'); output.push_back(c); }
        else if (byte < 0x20u) {
            output += "\\u00";
            output.push_back(digits[byte >> 4u]);
            output.push_back(digits[byte & 0x0fu]);
        } else output.push_back(c);
    }
    output.push_back('"');
}
void write_json(std::string& output, const Json& value, std::size_t& nodes) {
    if (++nodes > max_json_nodes) json_error("JSON node limit exceeded");
    switch (value.kind) {
        case Json::Kind::string: write_string(output, value.text); break;
        case Json::Kind::integer: output += std::to_string(value.integer); break;
        case Json::Kind::boolean: output += value.boolean ? "true" : "false"; break;
        case Json::Kind::object: {
            output.push_back('{');
            bool first = true;
            for (const auto& item : value.members) {
                if (!first) output.push_back(',');
                first = false;
                write_string(output, item.first);
                output.push_back(':');
                write_json(output, item.second, nodes);
            }
            output.push_back('}');
            break;
        }
        case Json::Kind::array: {
            output.push_back('[');
            bool first = true;
            for (const auto& item : value.elements) {
                if (!first) output.push_back(',');
                first = false;
                write_json(output, item, nodes);
            }
            output.push_back(']');
            break;
        }
    }
    if (output.size() > max_json_bytes) json_error("JSON exceeds 8 MiB limit");
}

} // namespace

bool validate_scene_document(const SceneDocument& doc, std::string& error) {
    if (doc.format_version != 1u) return fail(error, "unsupported scene format version");
    if (!valid_id(doc.id)) return fail(error, "invalid scene id");
    if (!bounded(doc.duration_ticks, 1, 1000000000) || !bounded(doc.fps, 1, 240))
        return fail(error, "invalid scene duration or fps");
    std::size_t records = 0;
    auto count = [&](std::size_t amount) {
        if (amount > max_records - records) return false;
        records += amount;
        return true;
    };
    auto unique = [](std::set<std::string>& ids, const std::string& id) {
        return valid_id(id) && ids.insert(id).second;
    };
    if (!count(doc.layers.size()) || !count(doc.camera_track.size()) || !count(doc.audio_cues.size()) ||
        !count(doc.dialogue_cues.size()) || !count(doc.markers.size()))
        return fail(error, "scene exceeds 10000 record limit");
    std::set<std::string> ids;
    for (const auto& layer : doc.layers) {
        if (!unique(ids, layer.id) || !valid_kind(layer.kind) || !valid_asset(layer.asset_path, false))
            return fail(error, "invalid/duplicate layer id, layer kind, or image asset path");
        if (!count(layer.keyframes.size())) return fail(error, "scene exceeds 10000 record limit");
        SceneTick last = -1;
        for (const auto& key : layer.keyframes) {
            if (!valid_tick(doc, key.tick) || key.tick <= last || !valid_easing(key.easing) ||
                !bounded(key.x, -1000000, 1000000) || !bounded(key.y, -1000000, 1000000) ||
                !bounded(key.scale_bp, 1, 100000) || !bounded(key.opacity_bp, 0, 10000) ||
                !bounded(key.frame_index, 0, 1000000)) return fail(error, "invalid or nonmonotonic layer keyframe");
            last = key.tick;
        }
    }
    SceneTick last = -1;
    for (const auto& key : doc.camera_track) {
        if (!valid_tick(doc, key.tick) || key.tick <= last || !valid_easing(key.easing) ||
            !bounded(key.pan_x, -1000000, 1000000) || !bounded(key.pan_y, -1000000, 1000000) ||
            !bounded(key.zoom_bp, 1, 100000) || !bounded(key.shake_amplitude, 0, 100000) ||
            !bounded(key.flash_alpha, 0, 10000)) return fail(error, "invalid or nonmonotonic camera keyframe");
        last = key.tick;
    }
    ids.clear();
    last = -1;
    for (const auto& cue : doc.audio_cues) {
        if (!unique(ids, cue.id) || !valid_tick(doc, cue.tick) || cue.tick < last ||
            (cue.bgm_cue.empty() && cue.sfx_cue.empty()) ||
            (!cue.bgm_cue.empty() && !valid_asset(cue.bgm_cue, true)) ||
            (!cue.sfx_cue.empty() && !valid_asset(cue.sfx_cue, true))) return fail(error, "invalid audio cue");
        last = cue.tick;
    }
    std::set<std::string> targets;
    for (const auto& marker : doc.markers) {
        if (!unique(targets, marker.id) || !valid_tick(doc, marker.tick)) return fail(error, "invalid or duplicate scene marker");
    }
    ids.clear();
    last = -1;
    for (const auto& cue : doc.dialogue_cues) {
        if (!unique(ids, cue.id) || !valid_tick(doc, cue.start_tick) || cue.start_tick < last ||
            cue.end_tick <= cue.start_tick || cue.end_tick > doc.duration_ticks ||
            !valid_text(cue.speaker, false) || !valid_text(cue.text, true)) return fail(error, "invalid dialogue cue or UTF-8 text");
        last = cue.start_tick;
        if (!count(cue.choices.size())) return fail(error, "scene exceeds 10000 record limit");
        std::set<std::string> choices;
        for (const auto& choice : cue.choices) {
            if (!unique(choices, choice.id) || !valid_text(choice.label, true) || targets.count(choice.target_id) != 1u)
                return fail(error, "invalid choice label/id or unresolved choice target");
        }
    }
    error.clear();
    return true;
}

SceneSnapshot evaluate_scene_at_tick(const SceneDocument& doc, SceneTick tick) {
    require_document(doc);
    if (!valid_tick(doc, tick)) throw std::out_of_range("scene tick outside document");
    return evaluate_validated(doc, tick);
}
SceneTick resolve_scene_choice(const SceneDocument& doc, std::string_view dialogue_id, std::string_view choice_id) {
    require_document(doc);
    return choice_target(doc, find_dialogue(doc, dialogue_id), choice_id);
}
bool serialize_scene_document_json(const SceneDocument& doc, std::string& output, std::string& error) {
    if (&output == &error) return false; // Aliased output/error cannot satisfy both contracts.
    std::string validation_error;
    if (!validate_scene_document(doc, validation_error)) return fail(error, std::move(validation_error));
    if (!text_fits_json_budget(doc)) return fail(error, "scene text exceeds JSON byte limit");
    try {
        const auto root = document_json(doc);
        std::string staged;
        std::size_t nodes = 0;
        write_json(staged, root, nodes);
        output.swap(staged);
        error.clear();
        return true;
    } catch (const std::invalid_argument& exception) { return fail(error, exception.what()); }
}
bool parse_scene_document_json(std::string_view json, SceneDocument& output, std::string& error) {
    try {
        const auto root = JsonParser(json).parse();
        auto staged = read_document(root);
        std::string validation_error;
        if (!validate_scene_document(staged, validation_error)) return fail(error, std::move(validation_error));
        output = std::move(staged);
        error.clear();
        return true;
    } catch (const std::invalid_argument& exception) { return fail(error, exception.what()); }
}

ScenePlaybackController::ScenePlaybackController(SceneDocument document) : document_(std::move(document)) {
    require_document(document_);
}
SceneSnapshot ScenePlaybackController::frame(bool with_events) const {
    auto result = evaluate_validated(document_, tick_);
    if (!with_events) result.audio_cues.clear();
    return result;
}
SceneSnapshot ScenePlaybackController::snapshot() const { return frame(false); }
SceneSnapshot ScenePlaybackController::play() {
    auto result = frame(entry_pending_);
    entry_pending_ = false;
    playing_ = true;
    return result;
}
void ScenePlaybackController::pause() noexcept { playing_ = false; }
SceneTick ScenePlaybackController::next_tick(bool forward) const noexcept {
    const auto begin = loop_begin_.value_or(0);
    const auto end = loop_end_.value_or(document_.duration_ticks);
    if (forward) return tick_ + 1 < end ? tick_ + 1 : (loop_begin_ ? begin : end - 1);
    return tick_ > begin ? tick_ - 1 : (loop_begin_ ? end - 1 : begin);
}
SceneSnapshot ScenePlaybackController::advance() {
    if (!playing_) return frame(false);
    if (!loop_begin_ && tick_ == document_.duration_ticks - 1) {
        auto result = frame(false);
        playing_ = false;
        return result;
    }
    const auto next = next_tick(true);
    auto result = evaluate_validated(document_, next);
    tick_ = next;
    entry_pending_ = false;
    return result;
}
SceneSnapshot ScenePlaybackController::seek(SceneTick tick) {
    if (!valid_tick(document_, tick) || (loop_begin_ && (tick < *loop_begin_ || tick >= *loop_end_)))
        throw std::out_of_range("seek outside document or active loop");
    auto result = evaluate_validated(document_, tick);
    result.audio_cues.clear();
    tick_ = tick;
    playing_ = false;
    entry_pending_ = true;
    return result;
}
SceneSnapshot ScenePlaybackController::step_forward() { return seek(next_tick(true)); }
SceneSnapshot ScenePlaybackController::step_backward() { return seek(next_tick(false)); }
void ScenePlaybackController::loop_range(SceneTick begin, SceneTick end) {
    if (begin < 0 || begin >= end || end > document_.duration_ticks) throw std::invalid_argument("invalid scene loop range");
    if (tick_ < begin || tick_ >= end) { tick_ = begin; entry_pending_ = true; }
    loop_begin_ = begin;
    loop_end_ = end;
    playing_ = false;
}
void ScenePlaybackController::clear_loop() noexcept { loop_begin_.reset(); loop_end_.reset(); }
std::optional<SceneTick> ScenePlaybackController::loop_begin() const noexcept { return loop_begin_; }
std::optional<SceneTick> ScenePlaybackController::loop_end() const noexcept { return loop_end_; }
SceneSnapshot ScenePlaybackController::choose(std::string_view dialogue_id, std::string_view choice_id) {
    const auto& cue = find_dialogue(document_, dialogue_id);
    if (tick_ < cue.start_tick || tick_ >= cue.end_tick) throw std::invalid_argument("choice dialogue is inactive");
    const auto target = choice_target(document_, cue, choice_id);
    auto result = evaluate_validated(document_, target);
    result.audio_cues.clear();
    if (loop_begin_ && (target < *loop_begin_ || target >= *loop_end_)) clear_loop();
    tick_ = target;
    playing_ = false;
    entry_pending_ = true;
    return result;
}
} // namespace captain::agy
