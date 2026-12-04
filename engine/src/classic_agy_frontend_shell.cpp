#include "captain/classic_agy_frontend_shell.hpp"

#include <algorithm>
#include <charconv>
#include <system_error>
#include <utility>

namespace captain::agy {
namespace {
constexpr TrilingualTextView text(std::string_view en, std::string_view ar, std::string_view ja) noexcept { return {en, ar, ja}; }
constexpr auto choose_hint = text("Choose an option.", u8"اختر أحد الخيارات.", u8"項目を選んでください。");
constexpr auto adjust_hint = text("Use left/right to change.", u8"استخدم اليمين واليسار للتغيير.", u8"左右で変更します。");
constexpr auto back_hint = text("Return to the previous menu.", u8"العودة إلى القائمة السابقة.", u8"前のメニューに戻ります。");
constexpr LocalizedMenuEntry item(TrilingualTextView label, TrilingualTextView hint = choose_hint) noexcept { return {label, hint}; }
constexpr auto back_entry = item(text("Back", u8"رجوع", u8"戻る"), back_hint);
constexpr std::array<LocalizedMenuEntry, 7> title_entries{{
    item(text("Campaign", u8"القصة", u8"シナリオ")),
    item(text("Exhibition", u8"مباراة ودية", u8"エキシビション")),
    item(text("Online", u8"اللعب عبر الإنترنت", u8"オンライン")),
    item(text("Replay theater", u8"إعادة المباريات", u8"リプレイ")),
    item(text("Settings", u8"الإعدادات", u8"設定")),
    item(text("Mod manager", u8"إدارة الإضافات", u8"追加パック")),
    item(text("Exit", u8"خروج", u8"終了"))
}};
constexpr std::array<LocalizedMenuEntry, 4> campaign_entries{{
    item(text("New campaign", u8"قصة جديدة", u8"はじめから")),
    item(text("Continue: save slot", u8"متابعة: خانة الحفظ", u8"セーブを選んで続ける"), adjust_hint),
    item(text("Enter password", u8"إدخال كلمة المرور", u8"パスワード入力")), back_entry
}};
constexpr std::array<LocalizedMenuEntry, 6> exhibition_entries{{
    item(text("Home team", u8"الفريق المضيف", u8"ホームチーム"), adjust_hint),
    item(text("Away team", u8"الفريق الضيف", u8"アウェイチーム"), adjust_hint),
    item(text("Difficulty", u8"الصعوبة", u8"難易度"), adjust_hint),
    item(text("Aspect ratio", u8"نسبة العرض", u8"画面比率"), adjust_hint),
    item(text("Start match", u8"بدء المباراة", u8"試合開始")), back_entry
}};
constexpr std::array<LocalizedMenuEntry, 5> online_entries{{
    item(text("Host with invite", u8"استضافة برمز دعوة", u8"招待して対戦")),
    item(text("Join with invite", u8"الانضمام برمز دعوة", u8"招待で参加")),
    item(text("Random match", u8"مباراة عشوائية", u8"ランダム対戦")),
    item(text("Spectate", u8"مشاهدة مباراة", u8"観戦")), back_entry
}};
constexpr std::array<LocalizedMenuEntry, 5> replay_entries{{
    item(text("Replay 1", u8"الإعادة 1", u8"リプレイ1")),
    item(text("Replay 2", u8"الإعادة 2", u8"リプレイ2")),
    item(text("Replay 3", u8"الإعادة 3", u8"リプレイ3")),
    item(text("Replay 4", u8"الإعادة 4", u8"リプレイ4")), back_entry
}};
constexpr std::array<LocalizedMenuEntry, 15> settings_entries{{
    item(text("Language", u8"اللغة", u8"言語"), adjust_hint),
    item(text("Aspect ratio", u8"نسبة العرض", u8"画面比率"), adjust_hint),
    item(text("Integer scaling", u8"تكبير بمضاعفات صحيحة", u8"整数倍拡大"), adjust_hint),
    item(text("Shader preset", u8"مؤثر الصورة", u8"映像フィルター"), adjust_hint),
    item(text("Master volume", u8"الصوت العام", u8"全体音量"), adjust_hint),
    item(text("Music volume", u8"صوت الموسيقى", u8"音楽音量"), adjust_hint),
    item(text("Sound effects", u8"المؤثرات الصوتية", u8"効果音量"), adjust_hint),
    item(text("Fast forward", u8"تسريع اللعب", u8"早送り"), adjust_hint),
    item(text("Skip cutscenes", u8"تخطي المشاهد", u8"演出スキップ"), adjust_hint),
    item(text("Auto save", u8"الحفظ التلقائي", u8"自動セーブ"), adjust_hint),
    item(text("Stick deadzone", u8"المنطقة الميتة للعصا", u8"スティックの遊び"), adjust_hint),
    item(text("Control profile", u8"ملف التحكم", u8"操作プロファイル"), adjust_hint),
    item(text("Apply settings", u8"تطبيق الإعدادات", u8"設定を適用")),
    item(text("Reset settings", u8"استعادة الإعدادات", u8"設定を初期化")), back_entry
}};
constexpr std::array<LocalizedMenuEntry, 5> mod_entries{{
    item(text("Graphics pack", u8"حزمة الرسوم", u8"画像パック")),
    item(text("Music pack", u8"حزمة الموسيقى", u8"音楽パック")),
    item(text("Text pack", u8"حزمة النصوص", u8"テキストパック")),
    item(text("Rules pack", u8"حزمة القواعد", u8"ルールパック")), back_entry
}};
constexpr std::array<TrilingualTextView, kFrontEndScreenCount> titles{{
    text("Captain Majid", u8"الكابتن ماجد", u8"キャプテン翼"),
    text("Campaign", u8"القصة", u8"シナリオ"), text("Exhibition", u8"مباراة ودية", u8"エキシビション"),
    text("Online lobby", u8"ردهة اللعب عبر الإنترنت", u8"オンラインロビー"),
    text("Replay theater", u8"إعادة المباريات", u8"リプレイ"),
    text("Settings", u8"الإعدادات", u8"設定"), text("Mod manager", u8"إدارة الإضافات", u8"追加パック")
}};
constexpr std::array<std::string_view, 4> shaders{{"crisp_pixel", "nearest", "crt", "scanlines"}};
constexpr std::array<std::string_view, 3> keybinds{{"classic_default", "keyboard", "gamepad"}};
#define TEAM_SLOT(n) text("Team " #n, u8"الفريق " #n, u8"チーム " #n)
constexpr std::array<TrilingualTextView, kExhibitionTeamCount> teams{{
    TEAM_SLOT(01), TEAM_SLOT(02), TEAM_SLOT(03), TEAM_SLOT(04), TEAM_SLOT(05), TEAM_SLOT(06),
    TEAM_SLOT(07), TEAM_SLOT(08), TEAM_SLOT(09), TEAM_SLOT(10), TEAM_SLOT(11), TEAM_SLOT(12),
    TEAM_SLOT(13), TEAM_SLOT(14), TEAM_SLOT(15), TEAM_SLOT(16), TEAM_SLOT(17), TEAM_SLOT(18),
    TEAM_SLOT(19), TEAM_SLOT(20), TEAM_SLOT(21), TEAM_SLOT(22), TEAM_SLOT(23), TEAM_SLOT(24),
    TEAM_SLOT(25), TEAM_SLOT(26), TEAM_SLOT(27), TEAM_SLOT(28), TEAM_SLOT(29), TEAM_SLOT(30),
    TEAM_SLOT(31), TEAM_SLOT(32), TEAM_SLOT(33), TEAM_SLOT(34)
}};
#undef TEAM_SLOT

constexpr std::array<std::string_view, 12> setting_keys{{"language", "aspect_ratio", "integer_scaling", "shader_preset_id",
    "master_volume", "bgm_volume", "sfx_volume", "fast_forward", "cutscene_skip", "auto_save", "input_deadzone_percent", "keybind_profile"}};
constexpr std::array<std::string_view, 3> languages{{"en", "ar", "ja"}};
constexpr std::array<std::string_view, 2> aspects{{"4:3", "16:9"}};
constexpr std::array<std::string_view, 3> skip_names{{"never", "seen_only", "always"}};

bool valid_screen(FrontEndScreen s) noexcept { return static_cast<std::size_t>(s) < kFrontEndScreenCount; }
std::size_t cycle(std::size_t value, std::size_t count, int delta) noexcept {
    value %= count;
    return delta < 0 ? (value == 0 ? count - 1 : value - 1) : (value + 1 == count ? 0 : value + 1);
}
bool identifier(std::string_view value) noexcept {
    if (value.empty() || value.size() > 64) return false;
    for (const char c : value) if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-')) return false;
    return true;
}
std::string_view trim(std::string_view s) noexcept {
    const auto first = s.find_first_not_of(" \t\r\n");
    return first == s.npos ? std::string_view{} : s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}
SettingsParseError error(SettingsErrorCode code, std::size_t line, std::string_view key, std::string_view message) {
    return {code, line, std::string(key), std::string(message)};
}
bool integer_syntax(std::string_view s) noexcept {
    if (s.empty()) return false;
    std::size_t pos = s.front() == '-' ? 1u : 0u;
    if (pos == s.size() || (s[pos] == '0' && pos + 1 != s.size())) return false;
    for (; pos < s.size(); ++pos) if (s[pos] < '0' || s[pos] > '9') return false;
    return true;
}

// The persistence schema has ASCII keys and identifier values. Decode all JSON
// ASCII escapes, rejecting raw controls/non-ASCII and invalid Unicode escapes.
class JsonCursor {
public:
    explicit JsonCursor(std::string_view input) : input_(input) {}
    void whitespace() noexcept {
        while (pos_ < input_.size()) {
            const char c = input_[pos_];
            if (c != ' ' && c != '\t' && c != '\r' && c != '\n') break;
            if (c == '\n') ++line_;
            ++pos_;
        }
    }
    bool take(char c) noexcept {
        whitespace();
        if (pos_ == input_.size() || input_[pos_] != c) return false;
        ++pos_; return true;
    }
    bool at_end() noexcept { whitespace(); return pos_ == input_.size(); }
    std::size_t line() const noexcept { return line_; }
    bool string(std::string& out) {
        if (!take('"')) return false;
        out.clear();
        while (pos_ < input_.size()) {
            char c = input_[pos_++];
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20u || static_cast<unsigned char>(c) > 0x7fu) return false;
            if (c == '\\') {
                if (pos_ == input_.size()) return false;
                c = input_[pos_++];
                switch (c) {
                    case '"': case '\\': case '/': break;
                    case 'b': c = '\b'; break;
                    case 'f': c = '\f'; break;
                    case 'n': c = '\n'; break;
                    case 'r': c = '\r'; break;
                    case 't': c = '\t'; break;
                    case 'u': {
                        if (input_.size() - pos_ < 4) return false;
                        unsigned value = 0;
                        for (int i = 0; i < 4; ++i) {
                            const char digit = input_[pos_++];
                            unsigned nibble = 0;
                            if (digit >= '0' && digit <= '9') nibble = static_cast<unsigned>(digit - '0');
                            else if (digit >= 'a' && digit <= 'f') nibble = static_cast<unsigned>(digit - 'a' + 10);
                            else if (digit >= 'A' && digit <= 'F') nibble = static_cast<unsigned>(digit - 'A' + 10);
                            else return false;
                            value = value * 16u + nibble;
                        }
                        if (value > 0x7fu) return false;
                        c = static_cast<char>(value); break;
                    }
                    default: return false;
                }
            }
            out += c;
        }
        return false;
    }
    bool scalar(std::string& out, bool& quoted) {
        whitespace();
        quoted = pos_ < input_.size() && input_[pos_] == '"';
        if (quoted) return string(out);
        const auto start = pos_;
        while (pos_ < input_.size() && input_[pos_] != ',' && input_[pos_] != '}' && input_[pos_] != ' ' &&
               input_[pos_] != '\t' && input_[pos_] != '\r' && input_[pos_] != '\n') ++pos_;
        out.assign(input_.substr(start, pos_ - start));
        return !out.empty();
    }
private:
    std::string_view input_;
    std::size_t pos_ = 0;
    std::size_t line_ = 1;
};

struct SettingsReader {
    QolSettings candidate;
    std::array<bool, setting_keys.size()> seen{};
    bool any = false;

    SettingsParseError field(std::string_view key, std::string_view value, bool quoted, bool json, std::size_t line) {
        const auto found = std::find(setting_keys.begin(), setting_keys.end(), key);
        if (found == setting_keys.end()) return error(SettingsErrorCode::UnknownKey, line, key, "Unknown setting.");
        const auto i = static_cast<std::size_t>(found - setting_keys.begin());
        if (seen[i]) return error(SettingsErrorCode::DuplicateKey, line, key, "Duplicate setting.");
        seen[i] = true;
        any = true;
        const bool string_field = i == 0 || i == 1 || i == 3 || i == 8 || i == 11;
        const auto invalid = [&]() { return error(SettingsErrorCode::InvalidValue, line, key, "Invalid setting value or type."); };
        if (json && quoted != string_field) return invalid();
        if (i == 0) {
            const auto it = std::find(languages.begin(), languages.end(), value);
            if (it == languages.end()) return invalid();
            candidate.language = static_cast<Language>(it - languages.begin());
        } else if (i == 1) {
            const auto it = std::find(aspects.begin(), aspects.end(), value);
            if (it == aspects.end()) return invalid();
            candidate.aspect_ratio = static_cast<AspectRatio>(it - aspects.begin());
        } else if (i == 3 || i == 11) {
            if (!identifier(value)) return invalid();
            (i == 3 ? candidate.shader_preset_id : candidate.keybind_profile).assign(value);
        } else if (i == 8) {
            const auto it = std::find(skip_names.begin(), skip_names.end(), value);
            if (it == skip_names.end()) return invalid();
            candidate.cutscene_skip = static_cast<CutsceneSkipPolicy>(it - skip_names.begin());
        } else if (i == 2 || i == 9) {
            if (value != "true" && value != "false") return invalid();
            (i == 2 ? candidate.integer_scaling : candidate.auto_save) = value == "true";
        } else {
            if (!integer_syntax(value)) return invalid();
            std::int64_t number = 0;
            const auto parsed = std::from_chars(value.data(), value.data() + value.size(), number);
            const int max = i == 10 ? kMaxDeadzonePercent : kMaxAudioVolume;
            if (parsed.ec != std::errc{} || number < 0 || number > max) return error(SettingsErrorCode::OutOfRange, line, key, "Setting is outside its allowed range.");
            if (i == 7) {
                if (number != 1 && number != 2 && number != 4) return invalid();
                candidate.fast_forward = static_cast<FastForwardSpeed>(number);
            } else {
                const auto n = static_cast<std::uint8_t>(number);
                if (i == 4) candidate.master_volume = n;
                else if (i == 5) candidate.bgm_volume = n;
                else if (i == 6) candidate.sfx_volume = n;
                else candidate.input_deadzone_percent = n;
            }
        }
        return {};
    }
    SettingsParseError finish(QolSettings& out) {
        if (!any) return error(SettingsErrorCode::EmptyInput, 0, {}, "No settings supplied.");
        const auto result = validate_qol_settings(candidate);
        if (!result.ok()) return result;
        using std::swap;
        swap(out, candidate);
        return {};
    }
};
std::array<std::string, setting_keys.size()> setting_values(const QolSettings& s) {
    return {{std::string(languages[static_cast<std::size_t>(s.language)]), std::string(aspects[static_cast<std::size_t>(s.aspect_ratio)]),
        s.integer_scaling ? "true" : "false", s.shader_preset_id, std::to_string(s.master_volume), std::to_string(s.bgm_volume),
        std::to_string(s.sfx_volume), std::to_string(static_cast<unsigned>(s.fast_forward)),
        std::string(skip_names[static_cast<std::size_t>(s.cutscene_skip)]), s.auto_save ? "true" : "false",
        std::to_string(s.input_deadzone_percent), s.keybind_profile}};
}
template<std::size_t N>
std::string cycle_id(std::string_view current, const std::array<std::string_view, N>& catalog, int delta) {
    const auto found = std::find(catalog.begin(), catalog.end(), current);
    if (found == catalog.end()) return std::string(delta < 0 ? catalog.back() : catalog.front());
    return std::string(catalog[cycle(static_cast<std::size_t>(found - catalog.begin()), N, delta)]);
}
std::uint8_t adjust_bounded(std::uint8_t value, int step, int max, int delta) noexcept {
    return static_cast<std::uint8_t>(std::clamp(static_cast<int>(value) + (delta < 0 ? -step : step), 0, max));
}
} // namespace

bool QolSettings::operator==(const QolSettings& o) const noexcept {
    return language == o.language && aspect_ratio == o.aspect_ratio && integer_scaling == o.integer_scaling &&
        shader_preset_id == o.shader_preset_id && master_volume == o.master_volume && bgm_volume == o.bgm_volume && sfx_volume == o.sfx_volume &&
        fast_forward == o.fast_forward && cutscene_skip == o.cutscene_skip && auto_save == o.auto_save &&
        input_deadzone_percent == o.input_deadzone_percent && keybind_profile == o.keybind_profile;
}
bool QolSettings::operator!=(const QolSettings& other) const noexcept { return !(*this == other); }
QolSettings make_default_qol_settings() { return {}; }
void clamp_qol_settings(QolSettings& s) noexcept {
    if (static_cast<unsigned>(s.language) > 2) s.language = Language::EN;
    if (static_cast<unsigned>(s.aspect_ratio) > 1) s.aspect_ratio = AspectRatio::Ratio4x3;
    if (s.fast_forward != FastForwardSpeed::X1 && s.fast_forward != FastForwardSpeed::X2 && s.fast_forward != FastForwardSpeed::X4) s.fast_forward = FastForwardSpeed::X1;
    if (static_cast<unsigned>(s.cutscene_skip) > 2) s.cutscene_skip = CutsceneSkipPolicy::Never;
    s.master_volume = (std::min)(s.master_volume, kMaxAudioVolume);
    s.bgm_volume = (std::min)(s.bgm_volume, kMaxAudioVolume);
    s.sfx_volume = (std::min)(s.sfx_volume, kMaxAudioVolume);
    s.input_deadzone_percent = (std::min)(s.input_deadzone_percent, kMaxDeadzonePercent);
}
SettingsParseError validate_qol_settings(const QolSettings& s) {
    const auto invalid = [](std::size_t i) { return error(SettingsErrorCode::InvalidValue, 0, setting_keys[i], "Invalid setting value."); };
    if (static_cast<unsigned>(s.language) > 2) return invalid(0);
    if (static_cast<unsigned>(s.aspect_ratio) > 1) return invalid(1);
    if (!identifier(s.shader_preset_id)) return invalid(3);
    if (s.fast_forward != FastForwardSpeed::X1 && s.fast_forward != FastForwardSpeed::X2 && s.fast_forward != FastForwardSpeed::X4) return invalid(7);
    if (static_cast<unsigned>(s.cutscene_skip) > 2) return invalid(8);
    if (!identifier(s.keybind_profile)) return invalid(11);
    const std::array<std::uint8_t, 4> values{{s.master_volume, s.bgm_volume, s.sfx_volume, s.input_deadzone_percent}};
    constexpr std::array<std::size_t, 4> indices{{4, 5, 6, 10}};
    for (std::size_t i = 0; i < values.size(); ++i) if (values[i] > (i == 3 ? kMaxDeadzonePercent : kMaxAudioVolume))
        return error(SettingsErrorCode::OutOfRange, 0, setting_keys[indices[i]], "Setting is outside its allowed range.");
    return {};
}
std::string serialize_qol_settings_kv(const QolSettings& s) {
    if (!validate_qol_settings(s).ok()) return {};
    const auto values = setting_values(s);
    std::string result;
    for (std::size_t i = 0; i < setting_keys.size(); ++i) { result += setting_keys[i]; result += '='; result += values[i]; result += '\n'; }
    return result;
}
std::string serialize_qol_settings_json(const QolSettings& s) {
    if (!validate_qol_settings(s).ok()) return {};
    const auto values = setting_values(s);
    std::string result = "{";
    for (std::size_t i = 0; i < setting_keys.size(); ++i) {
        if (i != 0) result += ',';
        result += '"'; result += setting_keys[i]; result += "\":";
        const bool quoted = i == 0 || i == 1 || i == 3 || i == 8 || i == 11;
        if (quoted) result += '"';
        result += values[i];
        if (quoted) result += '"';
    }
    result += '}';
    return result;
}
SettingsParseError parse_qol_settings_kv(std::string_view input, QolSettings& out) {
    SettingsReader reader{out, {}, false};
    std::size_t line_number = 0;
    while (!input.empty()) {
        ++line_number;
        const auto newline = input.find('\n');
        const auto line = trim(input.substr(0, newline));
        input = newline == input.npos ? std::string_view{} : input.substr(newline + 1);
        if (line.empty() || line.front() == '#') continue;
        const auto equals = line.find('=');
        if (equals == line.npos || line.find('=', equals + 1) != line.npos || trim(line.substr(0, equals)).empty())
            return error(SettingsErrorCode::SyntaxError, line_number, {}, "Expected key=value.");
        const auto result = reader.field(trim(line.substr(0, equals)), trim(line.substr(equals + 1)), false, false, line_number);
        if (!result.ok()) return result;
    }
    return reader.finish(out);
}
SettingsParseError parse_qol_settings_json(std::string_view input, QolSettings& out) {
    if (trim(input).empty()) return error(SettingsErrorCode::EmptyInput, 0, {}, "No settings supplied.");
    JsonCursor cursor(input);
    SettingsReader reader{out, {}, false};
    const auto syntax = [&cursor]() { return error(SettingsErrorCode::SyntaxError, cursor.line(), {}, "Expected a flat JSON settings object."); };
    if (!cursor.take('{')) return syntax();
    if (!cursor.take('}')) {
        do {
            std::string key, value;
            bool quoted = false;
            cursor.whitespace();
            const auto field_line = cursor.line();
            if (!cursor.string(key) || !cursor.take(':') || !cursor.scalar(value, quoted)) return syntax();
            const auto result = reader.field(key, value, quoted, true, field_line);
            if (!result.ok()) return result;
            if (cursor.take('}')) break;
            if (!cursor.take(',')) return syntax();
        } while (true);
    }
    if (!cursor.at_end()) return syntax();
    return reader.finish(out);
}
std::size_t shader_preset_catalog_size() noexcept { return shaders.size(); }
std::string_view shader_preset_catalog_id(std::size_t i) noexcept { return i < shaders.size() ? shaders[i] : std::string_view{}; }
std::size_t keybind_profile_catalog_size() noexcept { return keybinds.size(); }
std::string_view keybind_profile_catalog_name(std::size_t i) noexcept { return i < keybinds.size() ? keybinds[i] : std::string_view{}; }

TrilingualTextView screen_title(FrontEndScreen s) noexcept { return valid_screen(s) ? titles[static_cast<std::size_t>(s)] : TrilingualTextView{}; }
TrilingualTextView screen_hint(FrontEndScreen s) noexcept { return valid_screen(s) ? choose_hint : TrilingualTextView{}; }
std::size_t screen_option_count(FrontEndScreen s) noexcept {
    switch (s) {
        case FrontEndScreen::TitleScreen: return title_entries.size();
        case FrontEndScreen::CampaignMenu: return campaign_entries.size();
        case FrontEndScreen::ExhibitionSetup: return exhibition_entries.size();
        case FrontEndScreen::OnlineLobbyMenu: return online_entries.size();
        case FrontEndScreen::ReplayTheaterMenu: return replay_entries.size();
        case FrontEndScreen::SettingsMenu: return settings_entries.size();
        case FrontEndScreen::ModManagerMenu: return mod_entries.size();
    }
    return 0;
}
LocalizedMenuEntry screen_option_entry(FrontEndScreen s, std::size_t i) noexcept {
    if (i >= screen_option_count(s)) return {};
    switch (s) {
        case FrontEndScreen::TitleScreen: return title_entries[i];
        case FrontEndScreen::CampaignMenu: return campaign_entries[i];
        case FrontEndScreen::ExhibitionSetup: return exhibition_entries[i];
        case FrontEndScreen::OnlineLobbyMenu: return online_entries[i];
        case FrontEndScreen::ReplayTheaterMenu: return replay_entries[i];
        case FrontEndScreen::SettingsMenu: return settings_entries[i];
        case FrontEndScreen::ModManagerMenu: return mod_entries[i];
    }
    return {};
}
TrilingualTextView modal_title(ModalKind kind) noexcept {
    switch (kind) {
        case ModalKind::ConfirmNewCampaign: return text("Start a new campaign?", u8"بدء قصة جديدة؟", u8"新しく始めますか？");
        case ModalKind::ConfirmLaunchExhibition: return text("Start this match?", u8"بدء هذه المباراة؟", u8"この試合を始めますか？");
        case ModalKind::ConfirmResetSettings: return text("Reset all settings?", u8"استعادة كل الإعدادات؟", u8"すべての設定を初期化しますか？");
        case ModalKind::ConfirmExitGame: return text("Exit the game?", u8"الخروج من اللعبة؟", u8"ゲームを終了しますか？");
        case ModalKind::None: break;
    }
    return {};
}
TrilingualTextView modal_hint(ModalKind kind) noexcept {
    return modal_title(kind).en.empty() ? TrilingualTextView{} : text("Confirm or cancel.", u8"أكد الاختيار أو ألغِه.", u8"決定またはキャンセルしてください。");
}
TrilingualTextView modal_confirm_label() noexcept { return text("Confirm", u8"تأكيد", u8"決定"); }
TrilingualTextView modal_cancel_label() noexcept { return text("Cancel", u8"إلغاء", u8"キャンセル"); }
TrilingualTextView language_label(Language lang) noexcept {
    switch (lang) {
        case Language::EN: return text("English", u8"الإنجليزية", u8"英語");
        case Language::AR: return text("Arabic", u8"العربية", u8"アラビア語");
        case Language::JA: return text("Japanese", u8"اليابانية", u8"日本語");
    }
    return {};
}
TrilingualTextView aspect_ratio_label(AspectRatio ratio) noexcept {
    if (ratio == AspectRatio::Ratio4x3) return text("4:3", "4:3", "4:3");
    if (ratio == AspectRatio::Ratio16x9) return text("16:9", "16:9", "16:9");
    return {};
}
TrilingualTextView difficulty_label(Difficulty diff) noexcept {
    switch (diff) {
        case Difficulty::Original: return text("Original", u8"الأصلي", u8"オリジナル");
        case Difficulty::Story: return text("Story", u8"القصة", u8"ストーリー");
        case Difficulty::Hard: return text("Hard", u8"الصعب", u8"ハード");
    }
    return {};
}
TrilingualTextView fast_forward_label(FastForwardSpeed speed) noexcept {
    switch (speed) {
        case FastForwardSpeed::X1: return text("1x", "1x", u8"1倍");
        case FastForwardSpeed::X2: return text("2x", "2x", u8"2倍");
        case FastForwardSpeed::X4: return text("4x", "4x", u8"4倍");
    }
    return {};
}
TrilingualTextView cutscene_skip_label(CutsceneSkipPolicy policy) noexcept {
    switch (policy) {
        case CutsceneSkipPolicy::Never: return text("Never", u8"عدم التخطي", u8"スキップしない");
        case CutsceneSkipPolicy::SeenOnly: return text("Seen only", u8"المشاهد السابقة فقط", u8"既読のみ");
        case CutsceneSkipPolicy::Always: return text("Always", u8"دائما", u8"常にスキップ");
    }
    return {};
}
TrilingualTextView exhibition_team_name(std::size_t i) noexcept { return i < teams.size() ? teams[i] : TrilingualTextView{}; }

FrontEndShell::FrontEndShell() = default;
FrontEndShell::FrontEndShell(const QolSettings& initial) : settings_(initial) {
    clamp_qol_settings(settings_);
    if (!validate_qol_settings(settings_).ok()) settings_ = make_default_qol_settings();
    exhibition_.aspect_ratio = settings_.aspect_ratio;
}
std::size_t& FrontEndShell::active_focus_ref() noexcept { return screen_focus_[static_cast<std::size_t>(current_screen_)]; }
void FrontEndShell::clamp_focus(FrontEndScreen s) noexcept {
    if (valid_screen(s)) {
        auto& focus = screen_focus_[static_cast<std::size_t>(s)];
        focus = (std::min)(focus, screen_option_count(s) - 1);
    }
}
std::size_t FrontEndShell::focused_index() const noexcept { return screen_focus_[static_cast<std::size_t>(current_screen_)]; }
std::size_t FrontEndShell::current_option_count() const noexcept { return screen_option_count(current_screen_); }
void FrontEndShell::navigate_to(FrontEndScreen s) {
    if (!valid_screen(s) || s == current_screen_) return;
    // Push before any mutation: allocation failure preserves the current screen.
    back_stack_.push_back(current_screen_);
    current_screen_ = s;
    modal_ = {};
    clamp_focus(s);
}
bool FrontEndShell::navigate_back() {
    if (modal_.is_open()) { modal_ = {}; return true; }
    if (back_stack_.empty()) return false;
    current_screen_ = back_stack_.back();
    back_stack_.pop_back();
    clamp_focus(current_screen_);
    return true;
}
void FrontEndShell::reset_to_title() {
    current_screen_ = FrontEndScreen::TitleScreen;
    back_stack_.clear();
    screen_focus_.fill(0);
    modal_ = {};
}
bool FrontEndShell::apply_settings(const QolSettings& candidate, SettingsParseError* out_error) {
    const auto validation = validate_qol_settings(candidate);
    if (out_error != nullptr) *out_error = validation;
    if (!validation.ok()) return false;
    auto copy = candidate;
    using std::swap;
    swap(settings_, copy);
    return true;
}
bool FrontEndShell::is_mod_enabled(std::size_t i) const noexcept { return i < mod_enabled_.size() && mod_enabled_[i]; }
std::string_view FrontEndShell::current_title() const noexcept {
    return (modal_.is_open() ? modal_title(modal_.kind) : screen_title(current_screen_)).for_language(settings_.language);
}
std::string_view FrontEndShell::current_hint() const noexcept {
    return (modal_.is_open() ? modal_hint(modal_.kind) : screen_hint(current_screen_)).for_language(settings_.language);
}
std::string_view FrontEndShell::option_label(std::size_t i) const noexcept { return screen_option_entry(current_screen_, i).label.for_language(settings_.language); }
std::string_view FrontEndShell::option_hint(std::size_t i) const noexcept { return screen_option_entry(current_screen_, i).hint.for_language(settings_.language); }

ShellAction FrontEndShell::handle_input(NavInput input) {
    if (static_cast<unsigned>(input) > static_cast<unsigned>(NavInput::Cancel)) return {};
    if (modal_.is_open()) return handle_modal_input(input);
    switch (input) {
        case NavInput::Up: active_focus_ref() = cycle(focused_index(), current_option_count(), -1); break;
        case NavInput::Down: active_focus_ref() = cycle(focused_index(), current_option_count(), 1); break;
        case NavInput::Left: return handle_horizontal_adjust(is_rtl() ? 1 : -1);
        case NavInput::Right: return handle_horizontal_adjust(is_rtl() ? -1 : 1);
        case NavInput::Confirm: return handle_confirm();
        case NavInput::Cancel:
            if (!navigate_back()) modal_ = {ModalKind::ConfirmExitGame, false};
            break;
    }
    return {};
}
ShellAction FrontEndShell::handle_modal_input(NavInput input) {
    switch (input) {
        case NavInput::Left: modal_.confirm_selected = !is_rtl(); return {};
        case NavInput::Right: modal_.confirm_selected = is_rtl(); return {};
        case NavInput::Up: case NavInput::Down: modal_.confirm_selected = !modal_.confirm_selected; return {};
        case NavInput::Cancel: modal_ = {}; return {};
        case NavInput::Confirm: break;
    }
    if (!modal_.confirm_selected) { modal_ = {}; return {}; }
    ShellAction result{};
    switch (modal_.kind) {
        case ModalKind::ConfirmNewCampaign: result = {ShellActionKind::StartNewCampaign, selected_save_slot_}; break;
        case ModalKind::ConfirmLaunchExhibition: result.kind = ShellActionKind::LaunchExhibitionMatch; break;
        case ModalKind::ConfirmResetSettings: {
            auto defaults = make_default_qol_settings();
            using std::swap;
            swap(settings_, defaults);
            result.kind = ShellActionKind::ResetSettings;
            break;
        }
        case ModalKind::ConfirmExitGame: result.kind = ShellActionKind::ExitApplication; break;
        case ModalKind::None: break;
    }
    modal_ = {};
    return result;
}
ShellAction FrontEndShell::handle_horizontal_adjust(int delta) {
    const auto row = focused_index();
    if (current_screen_ == FrontEndScreen::CampaignMenu && row == 1) selected_save_slot_ = cycle(selected_save_slot_, kCampaignSaveSlotCount, delta);
    else if (current_screen_ == FrontEndScreen::ExhibitionSetup) {
        if (row == 0) exhibition_.home_team_index = cycle(exhibition_.home_team_index, kExhibitionTeamCount, delta);
        else if (row == 1) exhibition_.away_team_index = cycle(exhibition_.away_team_index, kExhibitionTeamCount, delta);
        else if (row == 2) exhibition_.difficulty = static_cast<Difficulty>(cycle(static_cast<std::size_t>(exhibition_.difficulty), 3, delta));
        else if (row == 3) exhibition_.aspect_ratio = static_cast<AspectRatio>(cycle(static_cast<std::size_t>(exhibition_.aspect_ratio), 2, delta));
    } else if (current_screen_ == FrontEndScreen::SettingsMenu) adjust_settings_row(row, delta);
    return {};
}
ShellAction FrontEndShell::handle_confirm() {
    const auto row = focused_index();
    switch (current_screen_) {
        case FrontEndScreen::TitleScreen: {
            constexpr std::array<FrontEndScreen, 6> destinations{{FrontEndScreen::CampaignMenu, FrontEndScreen::ExhibitionSetup,
                FrontEndScreen::OnlineLobbyMenu, FrontEndScreen::ReplayTheaterMenu, FrontEndScreen::SettingsMenu, FrontEndScreen::ModManagerMenu}};
            if (row < destinations.size()) navigate_to(destinations[row]);
            else modal_ = {ModalKind::ConfirmExitGame, false};
            break;
        }
        case FrontEndScreen::CampaignMenu:
            if (row == 0) modal_ = {ModalKind::ConfirmNewCampaign, false};
            else if (row == 1) return {ShellActionKind::ContinueCampaignSlot, selected_save_slot_};
            else if (row == 2) return {ShellActionKind::OpenPasswordEntry, 0};
            else navigate_back();
            break;
        case FrontEndScreen::ExhibitionSetup:
            if (row < 4) return handle_horizontal_adjust(1);
            if (row == 4) modal_ = {ModalKind::ConfirmLaunchExhibition, false};
            else navigate_back();
            break;
        case FrontEndScreen::OnlineLobbyMenu: {
            constexpr std::array<ShellActionKind, 4> actions{{ShellActionKind::OnlineHostInvite, ShellActionKind::OnlineJoinInvite,
                ShellActionKind::OnlineRandomMatch, ShellActionKind::OnlineSpectate}};
            if (row < actions.size()) return {actions[row], 0};
            navigate_back(); break;
        }
        case FrontEndScreen::ReplayTheaterMenu:
            if (row < kReplaySlotCount) return {ShellActionKind::PlayReplaySlot, row};
            navigate_back(); break;
        case FrontEndScreen::SettingsMenu:
            if (row < 12) adjust_settings_row(row, 1);
            else if (row == 12) { if (validate_qol_settings(settings_).ok()) return {ShellActionKind::ApplySettings, 0}; }
            else if (row == 13) modal_ = {ModalKind::ConfirmResetSettings, false};
            else navigate_back();
            break;
        case FrontEndScreen::ModManagerMenu:
            if (row < mod_enabled_.size()) {
                mod_enabled_[row] = !mod_enabled_[row];
                return {ShellActionKind::ToggleModPack, row};
            }
            navigate_back(); break;
    }
    return {};
}
void FrontEndShell::adjust_settings_row(std::size_t row, int delta) {
    if (row >= 12) return;
    auto next = settings_;
    switch (row) {
        case 0: next.language = static_cast<Language>(cycle(static_cast<std::size_t>(next.language), 3, delta)); break;
        case 1: next.aspect_ratio = static_cast<AspectRatio>(cycle(static_cast<std::size_t>(next.aspect_ratio), 2, delta)); break;
        case 2: next.integer_scaling = !next.integer_scaling; break;
        case 3: next.shader_preset_id = cycle_id(next.shader_preset_id, shaders, delta); break;
        case 4: next.master_volume = adjust_bounded(next.master_volume, kAudioVolumeStep, kMaxAudioVolume, delta); break;
        case 5: next.bgm_volume = adjust_bounded(next.bgm_volume, kAudioVolumeStep, kMaxAudioVolume, delta); break;
        case 6: next.sfx_volume = adjust_bounded(next.sfx_volume, kAudioVolumeStep, kMaxAudioVolume, delta); break;
        case 7: {
            constexpr std::array<FastForwardSpeed, 3> speeds{{FastForwardSpeed::X1, FastForwardSpeed::X2, FastForwardSpeed::X4}};
            const auto found = std::find(speeds.begin(), speeds.end(), next.fast_forward);
            const auto index = found == speeds.end() ? 0u : static_cast<std::size_t>(found - speeds.begin());
            next.fast_forward = speeds[cycle(index, speeds.size(), delta)]; break;
        }
        case 8: next.cutscene_skip = static_cast<CutsceneSkipPolicy>(cycle(static_cast<std::size_t>(next.cutscene_skip), 3, delta)); break;
        case 9: next.auto_save = !next.auto_save; break;
        case 10: next.input_deadzone_percent = adjust_bounded(next.input_deadzone_percent, kDeadzoneStep, kMaxDeadzonePercent, delta); break;
        case 11: next.keybind_profile = cycle_id(next.keybind_profile, keybinds, delta); break;
    }
    apply_settings(next);
}
} // namespace captain::agy
