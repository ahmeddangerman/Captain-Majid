#include "captain/classic_sp_menu_polish.hpp"

#include "captain/classic_agy_mod_manifest.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <fstream>
#include <iterator>
#include <system_error>

namespace captain {
namespace {

std::string format_visual(std::string_view logical, ClassicLanguage lang) {
    if (is_classic_rtl(lang)) {
        return reorder_bidi_visual_line_utf8(logical, true);
    }
    return std::string(logical);
}

std::string_view pick_text(const ClassicTrilingualText& txt, ClassicLanguage lang) noexcept {
    return text_for_language(txt, lang, true);
}

std::string_view bool_badge(bool on, ClassicLanguage lang) noexcept {
    if (on) {
        switch (lang) {
        case ClassicLanguage::arabic: return u8"مفعّل";
        case ClassicLanguage::japanese: return u8"オン";
        case ClassicLanguage::english:
        default: return "ON";
        }
    }
    switch (lang) {
    case ClassicLanguage::arabic: return u8"معطّل";
    case ClassicLanguage::japanese: return u8"オフ";
    case ClassicLanguage::english:
    default: return "OFF";
    }
}

std::vector<std::string> layers_from_manifest(const agy::ModPackManifest& manifest,
                                              const std::filesystem::path& dir) {
    std::vector<std::string> layers;
    std::error_code ec;
    if (!manifest.layers.dialogue_path.empty()) layers.emplace_back("Story");
    if (!manifest.layers.events_path.empty()) layers.emplace_back("Events");
    if (std::filesystem::exists(dir / "scripts.json", ec)) layers.emplace_back("Scripts");
    if (!manifest.layers.roster_path.empty()) layers.emplace_back("Roster");
    if (!manifest.layers.shader_path.empty()) layers.emplace_back("Shader");
    if (!manifest.layers.audio_path.empty()) layers.emplace_back("Audio");
    if (!manifest.layers.rules_path.empty()) layers.emplace_back("Rules");
    if (!manifest.layers.sprites_path.empty()) layers.emplace_back("Sprites");
    return layers;
}

std::vector<ClassicSpModPackItem> builtin_sp_pack_catalog() {
    return {
        {
            "classic_mod_kit",
            "example.classic.starter-kit",
            "examples/classic_mod_kit",
            "1.0.0",
            "Captain Majid Reconstruction Contributors",
            ClassicSpPackKind::mod_kit,
            false,
            false,
            false,
            {
                "Classic Starter Enhancement Kit",
                u8"حزمة البداية للطور الكلاسيكي",
                u8"クラシック入門モッドキット"
            },
            {
                "Zero-ROM starter mod with trilingual RTL dialogue, triggers, player names, CRT shader, and audio cues.",
                u8"حزمة بداية خالية من الروم مع حوارات عربية وأحداث وأسماء لاعبين ومظهر CRT وصوتيات.",
                u8"ROM不要のスターターモッド。3言語ストーリー・トリガー・選手名・シェーダー・音声を収録。"
            },
            {"Story", "Events", "Roster", "Shader", "Audio", "Rules"}
        },
        {
            "rebirth_showcase_kit",
            "example.rebirth.boss-showcase",
            "examples/rebirth_showcase_kit",
            "1.0.0",
            "Captain Majid Reconstruction Contributors",
            ClassicSpPackKind::showcase_kit,
            false,
            false,
            false,
            {
                "Rebirth Boss-Moment Showcase Kit",
                u8"حزمة استعراض لحظات الزعماء لريبيرث",
                u8"リバース・ボス演出ショーケースキット"
            },
            {
                "Single-player Boss-Moment showcase with stadium floodlights, HD-2D look-dev presets, and trilingual cut-ins.",
                u8"حزمة استعراض لحظات المواجهات الحاسمة مع إضاءة الملعب ومؤثرات HD-2D والحوارات الثلاثية.",
                u8"スタジアム照明・HD-2Dルック・3言語カットインを備えたボス演出ショーケース。"
            },
            {"Story", "Events", "Roster", "Shader", "Rules"}
        },
        {
            "asia-cup-story-pack",
            "example.classic.asia-cup-story",
            "examples/asia-cup-story-pack",
            "1.0.0",
            "Captain Majid Reconstruction Contributors",
            ClassicSpPackKind::story_expansion,
            false,
            false,
            true,
            {
                "Asian Cup Story Expansion Pack",
                u8"توسعة قصة كأس آسيا ومبارياتها",
                u8"アジアカップ・ストーリー拡張パック"
            },
            {
                "Optional single-player Asian Cup expansion adding new scenes, subplots, and tournament matches.",
                u8"توسعة اختيارية للعب الفردي تضيف مشاهد جديدة وخطوط قصة فرعية ومباريات كأس آسيا.",
                u8"新シーン・サブプロット・アジアカップ新規試合を追加する1人用ストーリー拡張パック。"
            },
            {"Story", "Events", "Roster", "Audio", "Rules"}
        }
    };
}

void skip_ws(std::string_view s, std::size_t& pos) noexcept {
    while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n')) {
        ++pos;
    }
}

bool parse_json_key(std::string_view s, std::size_t& pos, std::string& out) {
    skip_ws(s, pos);
    if (pos >= s.size() || s[pos] != '"') {
        return false;
    }
    ++pos;
    out.clear();
    while (pos < s.size()) {
        const char ch = s[pos++];
        if (ch == '"') {
            return true;
        }
        if (ch == '\\' || static_cast<unsigned char>(ch) < 0x20u) {
            return false;
        }
        out.push_back(ch);
    }
    return false;
}

bool parse_json_bool(std::string_view s, std::size_t& pos, bool& out) noexcept {
    skip_ws(s, pos);
    if (s.substr(pos, 4u) == "true") {
        pos += 4u;
        out = true;
        return true;
    }
    if (s.substr(pos, 5u) == "false") {
        pos += 5u;
        out = false;
        return true;
    }
    return false;
}

bool parse_json_u16(std::string_view s, std::size_t& pos, std::uint16_t& out) noexcept {
    skip_ws(s, pos);
    const std::size_t start = pos;
    while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') {
        ++pos;
    }
    if (pos == start || (pos - start > 1u && s[start] == '0')) {
        return false;
    }
    unsigned val = 0u;
    const auto res = std::from_chars(s.data() + start, s.data() + pos, val);
    if (res.ec != std::errc{} || val > 65535u) {
        return false;
    }
    out = static_cast<std::uint16_t>(val);
    return true;
}

std::uint64_t fnv_step(std::uint64_t h, std::string_view text) noexcept {
    for (const char ch : text) {
        h ^= static_cast<unsigned char>(ch);
        h *= 1099511628211ULL;
    }
    return h;
}

std::uint64_t fnv_u64(std::uint64_t h, std::uint64_t v) noexcept {
    for (unsigned i = 0u; i < 8u; ++i) {
        h ^= (v >> (8u * i)) & 0xffu;
        h *= 1099511628211ULL;
    }
    return h;
}

bool is_root_screen(ClassicSpNavScreen screen) noexcept {
    return screen == ClassicSpNavScreen::title || screen == ClassicSpNavScreen::match_play;
}

ClassicSpNavScreen fallback_parent_for(ClassicSpNavScreen screen) noexcept {
    switch (screen) {
    case ClassicSpNavScreen::title: return ClassicSpNavScreen::title;
    case ClassicSpNavScreen::campaign_setup: return ClassicSpNavScreen::title;
    case ClassicSpNavScreen::match_play: return ClassicSpNavScreen::match_play;
    case ClassicSpNavScreen::pause_menu: return ClassicSpNavScreen::match_play;
    case ClassicSpNavScreen::stats_view: return ClassicSpNavScreen::pause_menu;
    case ClassicSpNavScreen::settings_menu: return ClassicSpNavScreen::title;
    case ClassicSpNavScreen::mod_browser: return ClassicSpNavScreen::title;
    case ClassicSpNavScreen::mod_apply_confirm: return ClassicSpNavScreen::mod_browser;
    }
    return ClassicSpNavScreen::title;
}

} // namespace

ClassicSpModBrowserModel::ClassicSpModBrowserModel() {
    load_builtin_catalog();
}

void ClassicSpModBrowserModel::load_builtin_catalog() {
    items_ = builtin_sp_pack_catalog();
    selected_index_ = 0u;
}

void ClassicSpModBrowserModel::scan_workspace_packs(const std::filesystem::path& workspace_root) {
    if (items_.empty()) {
        load_builtin_catalog();
    }
    std::error_code ec;
    const auto probe_dir = [&](const std::filesystem::path& dir, const std::string& folder_id) {
        const auto manifest_path = dir / "manifest.json";
        if (!std::filesystem::exists(manifest_path, ec) ||
            !std::filesystem::is_regular_file(manifest_path, ec)) {
            return;
        }
        std::ifstream in(manifest_path, std::ios::binary);
        if (!in) {
            return;
        }
        std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        agy::ModPackManifest manifest{};
        std::string err;
        if (!agy::parse_manifest_json(raw, manifest, err) ||
            !agy::validate_manifest(manifest, err)) {
            return;
        }

        auto it = std::find_if(items_.begin(), items_.end(), [&](const ClassicSpModPackItem& item) {
            return item.pack_id == folder_id || item.manifest_pack_id == manifest.pack_id;
        });
        if (it == items_.end()) {
            ClassicSpModPackItem added{};
            added.pack_id = folder_id;
            added.relative_dir = "examples/" + folder_id;
            added.kind = folder_id.find("asia-cup") != std::string::npos
                             ? ClassicSpPackKind::story_expansion
                             : ClassicSpPackKind::mod_kit;
            added.is_expansion = (added.kind == ClassicSpPackKind::story_expansion);
            items_.push_back(std::move(added));
            it = items_.end() - 1;
        }

        it->manifest_pack_id = manifest.pack_id;
        it->version = manifest.version.to_string();
        it->author = manifest.author;
        it->installed_on_disk = true;
        if (!manifest.title.en.empty()) it->title.en = manifest.title.en;
        if (!manifest.title.ar.empty()) it->title.ar = manifest.title.ar;
        if (!manifest.title.ja.empty()) it->title.ja = manifest.title.ja;
        if (!manifest.description.en.empty()) it->description.en = manifest.description.en;
        if (!manifest.description.ar.empty()) it->description.ar = manifest.description.ar;
        if (!manifest.description.ja.empty()) it->description.ja = manifest.description.ja;
        auto detected_layers = layers_from_manifest(manifest, dir);
        if (!detected_layers.empty()) {
            it->layers = std::move(detected_layers);
        }
    };

    const std::filesystem::path examples_dir = workspace_root / "examples";
    if (!std::filesystem::exists(examples_dir, ec) || !std::filesystem::is_directory(examples_dir, ec)) {
        return;
    }

    probe_dir(examples_dir / "classic_mod_kit", "classic_mod_kit");
    probe_dir(examples_dir / "rebirth_showcase_kit", "rebirth_showcase_kit");
    probe_dir(examples_dir / "asia-cup-story-pack", "asia-cup-story-pack");

    for (const auto& entry : std::filesystem::directory_iterator(examples_dir, ec)) {
        if (!entry.is_directory(ec)) {
            continue;
        }
        const std::string dir_name = entry.path().filename().u8string();
        if (dir_name == "classic_mod_kit" || dir_name == "rebirth_showcase_kit" ||
            dir_name == "asia-cup-story-pack" || dir_name == "sample-creator-project") {
            continue;
        }
        probe_dir(entry.path(), dir_name);
    }
}

const ClassicSpModPackItem* ClassicSpModBrowserModel::selected_item() const noexcept {
    return selected_index_ < items_.size() ? &items_[selected_index_] : nullptr;
}

const ClassicSpModPackItem* ClassicSpModBrowserModel::find_pack(std::string_view pack_id) const noexcept {
    for (const auto& item : items_) {
        if (item.pack_id == pack_id || item.manifest_pack_id == pack_id) {
            return &item;
        }
    }
    return nullptr;
}

void ClassicSpModBrowserModel::select_next() noexcept {
    if (!items_.empty()) {
        selected_index_ = (selected_index_ + 1u) % items_.size();
    }
}

void ClassicSpModBrowserModel::select_prev() noexcept {
    if (!items_.empty()) {
        selected_index_ = selected_index_ == 0u ? (items_.size() - 1u) : (selected_index_ - 1u);
    }
}

bool ClassicSpModBrowserModel::select_by_id(std::string_view pack_id) noexcept {
    for (std::size_t i = 0u; i < items_.size(); ++i) {
        if (items_[i].pack_id == pack_id || items_[i].manifest_pack_id == pack_id) {
            selected_index_ = i;
            return true;
        }
    }
    return false;
}

bool ClassicSpModBrowserModel::toggle_selected_enabled() noexcept {
    if (selected_index_ >= items_.size()) {
        return false;
    }
    items_[selected_index_].enabled = !items_[selected_index_].enabled;
    return true;
}

bool ClassicSpModBrowserModel::set_pack_enabled(std::string_view pack_id, bool enabled) noexcept {
    for (auto& item : items_) {
        if (item.pack_id == pack_id || item.manifest_pack_id == pack_id) {
            item.enabled = enabled;
            return true;
        }
    }
    return false;
}

std::size_t ClassicSpModBrowserModel::enabled_count() const noexcept {
    std::size_t count = 0u;
    for (const auto& item : items_) {
        if (item.enabled) {
            ++count;
        }
    }
    return count;
}

ClassicSpModBrowserView ClassicSpModBrowserModel::build_view(ClassicLanguage language) const {
    ClassicSpModBrowserView view{};
    view.right_to_left = is_classic_rtl(language);
    view.selected_index = selected_index_;
    view.total_count = items_.size();
    view.enabled_count = enabled_count();

    switch (language) {
    case ClassicLanguage::arabic:
        view.title = format_visual(u8"متصفح التعديلات وحزم التوسعة الفردية", language);
        view.subtitle = format_visual(u8"اختر حزمة تعديل أو قصة إضافية ثم اضغط متابعة أو رجوع", language);
        view.controls_hint = format_visual(u8"↑/↓ اختيار  ·  Enter/Z تفعيل  ·  C متابعة  ·  Esc رجوع", language);
        break;
    case ClassicLanguage::japanese:
        view.title = u8"1人用モッド・拡張パック一覧";
        view.subtitle = u8"モッドや拡張ストーリーパックを選択して適用・戻る操作を行えます";
        view.controls_hint = u8"↑/↓ 選択  ·  Enter/Z 有効化  ·  C 続行  ·  Esc 戻る";
        break;
    case ClassicLanguage::english:
    default:
        view.title = "Single-Player Mod & Expansion Browser";
        view.subtitle = "Toggle mods or story expansions, then Continue/Apply or press Back anytime";
        view.controls_hint = "Up/Down Select | Enter/Z Toggle | C Continue | Esc Back";
        break;
    }

    view.cards.reserve(items_.size());
    for (std::size_t i = 0u; i < items_.size(); ++i) {
        const auto& item = items_[i];
        ClassicSpModCardView card{};
        card.pack_id = item.pack_id;
        card.selected = (i == selected_index_);
        card.enabled = item.enabled;
        card.installed_on_disk = item.installed_on_disk;
        card.is_expansion = item.is_expansion;
        card.right_to_left = view.right_to_left;
        card.title = format_visual(pick_text(item.title, language), language);
        card.description = format_visual(pick_text(item.description, language), language);

        std::string badge;
        if (item.is_expansion) {
            switch (language) {
            case ClassicLanguage::arabic: badge = u8"توسعة قصة · "; break;
            case ClassicLanguage::japanese: badge = u8"拡張パック · "; break;
            case ClassicLanguage::english:
            default: badge = "Expansion | "; break;
            }
        }
        badge += bool_badge(item.enabled, language);
        if (item.installed_on_disk) {
            switch (language) {
            case ClassicLanguage::arabic: badge += u8" · مثبتة"; break;
            case ClassicLanguage::japanese: badge += u8" · 検出済み"; break;
            case ClassicLanguage::english:
            default: badge += " | Installed"; break;
            }
        }
        card.status_badge = format_visual(badge, language);
        card.layer_badges = item.layers;
        if (view.right_to_left) {
            std::reverse(card.layer_badges.begin(), card.layer_badges.end());
        }
        view.cards.push_back(std::move(card));
    }
    return view;
}

void clamp_sp_quick_toggles(ClassicSpQuickToggles& toggles) noexcept {
    toggles.auto_next_delay_frames = std::clamp(
        toggles.auto_next_delay_frames, kMinSpAutoNextDelayFrames, kMaxSpAutoNextDelayFrames);
}

void toggle_sp_pause(ClassicSpQuickToggles& toggles) noexcept {
    toggles.paused = !toggles.paused;
}

void toggle_sp_stats_drawer(ClassicSpQuickToggles& toggles) noexcept {
    toggles.stats_drawer_open = !toggles.stats_drawer_open;
}

void toggle_sp_auto_next(ClassicSpQuickToggles& toggles) noexcept {
    toggles.auto_next_text = !toggles.auto_next_text;
}

void step_sp_auto_next_delay(ClassicSpQuickToggles& toggles, int delta_frames) noexcept {
    const int next = static_cast<int>(toggles.auto_next_delay_frames) + delta_frames;
    toggles.auto_next_delay_frames = static_cast<std::uint16_t>(
        std::clamp(next, static_cast<int>(kMinSpAutoNextDelayFrames),
                   static_cast<int>(kMaxSpAutoNextDelayFrames)));
}

ClassicSpQuickToggleBarView build_classic_sp_quick_toggle_bar(
    const ClassicSpQuickToggles& toggles,
    ClassicLanguage language) {
    ClassicSpQuickToggles clean = toggles;
    clamp_sp_quick_toggles(clean);

    ClassicSpQuickToggleBarView view{};
    view.right_to_left = is_classic_rtl(language);

    const auto make_pill = [&](std::string key, const ClassicTrilingualText& lbl, bool active,
                               std::string extra = {}) -> ClassicSpQuickTogglePill {
        std::string state = std::string(bool_badge(active, language));
        if (!extra.empty()) {
            state += " (" + extra + ")";
        }
        return {
            std::move(key),
            format_visual(pick_text(lbl, language), language),
            format_visual(state, language),
            active
        };
    };

    view.pills.push_back(make_pill("P", {"Pause", u8"إيقاف مؤقت", u8"一時停止"}, clean.paused));
    view.pills.push_back(make_pill("F12", {"Stats", u8"الإحصائيات", u8"統計"}, clean.stats_drawer_open));
    view.pills.push_back(make_pill(
        "F4",
        {"Auto-Next", u8"تقدم تلقائي للنص", u8"自動送り"},
        clean.auto_next_text,
        std::to_string(clean.auto_next_delay_frames) + "f"));
    view.pills.push_back(make_pill(
        "L",
        {"Level Panel", u8"نافذة المستوى", u8"レベル表示"},
        clean.show_player_level_side_window));

    if (view.right_to_left) {
        std::reverse(view.pills.begin(), view.pills.end());
    }

    for (std::size_t i = 0u; i < view.pills.size(); ++i) {
        if (i != 0u) {
            view.summary_line += "  |  ";
        }
        view.summary_line += view.pills[i].key_hint + ": " + view.pills[i].label + " [" +
                             view.pills[i].state_text + "]";
    }
    return view;
}

std::string serialize_classic_sp_quick_toggles_json(const ClassicSpQuickToggles& toggles) {
    ClassicSpQuickToggles clean = toggles;
    clamp_sp_quick_toggles(clean);
    std::string out = "{\"schema_version\":1,\"paused\":";
    out += clean.paused ? "true" : "false";
    out += ",\"stats_drawer_open\":";
    out += clean.stats_drawer_open ? "true" : "false";
    out += ",\"auto_next_text\":";
    out += clean.auto_next_text ? "true" : "false";
    out += ",\"auto_next_delay_frames\":";
    out += std::to_string(clean.auto_next_delay_frames);
    out += ",\"show_player_level_side_window\":";
    out += clean.show_player_level_side_window ? "true" : "false";
    out += "}";
    return out;
}

bool parse_classic_sp_quick_toggles_json(std::string_view json, ClassicSpQuickToggles& out) noexcept {
    if (json.empty() || json.size() > 2048u) {
        return false;
    }
    std::size_t pos = 0u;
    skip_ws(json, pos);
    if (pos >= json.size() || json[pos] != '{') {
        return false;
    }
    ++pos;

    ClassicSpQuickToggles cand{};
    bool seen_schema = false;
    bool seen_paused = false;
    bool seen_stats = false;
    bool seen_auto = false;
    bool seen_delay = false;
    bool seen_level = false;

    std::string key;
    while (true) {
        skip_ws(json, pos);
        if (pos < json.size() && json[pos] == '}') {
            ++pos;
            break;
        }
        if (!parse_json_key(json, pos, key)) {
            return false;
        }
        skip_ws(json, pos);
        if (pos >= json.size() || json[pos] != ':') {
            return false;
        }
        ++pos;

        if (key == "schema_version") {
            std::uint16_t ver = 0u;
            if (seen_schema || !parse_json_u16(json, pos, ver) || ver != 1u) return false;
            seen_schema = true;
        } else if (key == "paused") {
            if (seen_paused || !parse_json_bool(json, pos, cand.paused)) return false;
            seen_paused = true;
        } else if (key == "stats_drawer_open") {
            if (seen_stats || !parse_json_bool(json, pos, cand.stats_drawer_open)) return false;
            seen_stats = true;
        } else if (key == "auto_next_text") {
            if (seen_auto || !parse_json_bool(json, pos, cand.auto_next_text)) return false;
            seen_auto = true;
        } else if (key == "auto_next_delay_frames") {
            if (seen_delay || !parse_json_u16(json, pos, cand.auto_next_delay_frames)) return false;
            if (cand.auto_next_delay_frames < kMinSpAutoNextDelayFrames ||
                cand.auto_next_delay_frames > kMaxSpAutoNextDelayFrames) {
                return false;
            }
            seen_delay = true;
        } else if (key == "show_player_level_side_window") {
            if (seen_level || !parse_json_bool(json, pos, cand.show_player_level_side_window)) return false;
            seen_level = true;
        } else {
            return false;
        }

        skip_ws(json, pos);
        if (pos < json.size() && json[pos] == ',') {
            ++pos;
            continue;
        }
        if (pos < json.size() && json[pos] == '}') {
            ++pos;
            break;
        }
        return false;
    }

    skip_ws(json, pos);
    if (pos != json.size() || !seen_schema || !seen_paused || !seen_stats ||
        !seen_auto || !seen_delay || !seen_level) {
        return false;
    }
    out = cand;
    return true;
}

ClassicSpBackNavStateMachine::ClassicSpBackNavStateMachine(ClassicSpNavScreen root) noexcept {
    reset(root);
}

void ClassicSpBackNavStateMachine::reset(ClassicSpNavScreen root) noexcept {
    current_ = is_root_screen(root) ? root : ClassicSpNavScreen::title;
    back_stack_.clear();
    toggles_ = ClassicSpQuickToggles{};
    toggles_.paused = (current_ == ClassicSpNavScreen::pause_menu);
    settings_applied_latch_ = false;
    mods_applied_latch_ = false;
}

bool ClassicSpBackNavStateMachine::can_navigate_back() const noexcept {
    return !is_root_screen(current_);
}

void ClassicSpBackNavStateMachine::push_and_enter(ClassicSpNavScreen next) {
    if (next == current_) {
        return;
    }
    if (back_stack_.empty() || back_stack_.back() != current_) {
        back_stack_.push_back(current_);
    }
    current_ = next;
}

bool ClassicSpBackNavStateMachine::pop_back() noexcept {
    if (is_root_screen(current_)) {
        return false;
    }
    if (!back_stack_.empty()) {
        current_ = back_stack_.back();
        back_stack_.pop_back();
    } else {
        current_ = fallback_parent_for(current_);
    }
    toggles_.paused = (current_ == ClassicSpNavScreen::pause_menu);
    toggles_.stats_drawer_open = (current_ == ClassicSpNavScreen::stats_view);
    return true;
}

ClassicSpBackNavStepResult ClassicSpBackNavStateMachine::dispatch(ClassicSpNavCommand command) {
    ClassicSpBackNavStepResult res{};
    switch (command) {
    case ClassicSpNavCommand::open_campaign:
        if (current_ == ClassicSpNavScreen::title) {
            push_and_enter(ClassicSpNavScreen::campaign_setup);
            res.transition_applied = true;
        }
        break;
    case ClassicSpNavCommand::start_match:
        if (current_ == ClassicSpNavScreen::title || current_ == ClassicSpNavScreen::campaign_setup) {
            back_stack_.clear();
            current_ = ClassicSpNavScreen::match_play;
            toggles_.paused = false;
            toggles_.stats_drawer_open = false;
            res.transition_applied = true;
        }
        break;
    case ClassicSpNavCommand::open_pause:
        if (current_ == ClassicSpNavScreen::match_play) {
            push_and_enter(ClassicSpNavScreen::pause_menu);
            toggles_.paused = true;
            res.transition_applied = true;
        }
        break;
    case ClassicSpNavCommand::resume_match:
        if (current_ == ClassicSpNavScreen::pause_menu || current_ == ClassicSpNavScreen::stats_view) {
            back_stack_.clear();
            current_ = ClassicSpNavScreen::match_play;
            toggles_.paused = false;
            toggles_.stats_drawer_open = false;
            res.transition_applied = true;
        }
        break;
    case ClassicSpNavCommand::open_stats:
        if (current_ == ClassicSpNavScreen::match_play || current_ == ClassicSpNavScreen::pause_menu) {
            push_and_enter(ClassicSpNavScreen::stats_view);
            toggles_.stats_drawer_open = true;
            res.transition_applied = true;
        }
        break;
    case ClassicSpNavCommand::open_settings:
        if (current_ == ClassicSpNavScreen::title || current_ == ClassicSpNavScreen::pause_menu) {
            settings_applied_latch_ = false;
            push_and_enter(ClassicSpNavScreen::settings_menu);
            res.transition_applied = true;
        }
        break;
    case ClassicSpNavCommand::open_mod_browser:
        if (current_ == ClassicSpNavScreen::title || current_ == ClassicSpNavScreen::pause_menu) {
            mods_applied_latch_ = false;
            push_and_enter(ClassicSpNavScreen::mod_browser);
            res.transition_applied = true;
        }
        break;
    case ClassicSpNavCommand::select_mod_continue:
        // Wishlist #6 fix: selecting Continue on Modifications pushes mod_browser onto back_stack_
        // before entering mod_apply_confirm, preserving an unconditional Back path to mod_browser
        // and then back to the caller (Title or Pause).
        if (current_ == ClassicSpNavScreen::mod_browser) {
            push_and_enter(ClassicSpNavScreen::mod_apply_confirm);
            res.transition_applied = true;
        }
        break;
    case ClassicSpNavCommand::apply_settings:
        if (current_ == ClassicSpNavScreen::settings_menu) {
            settings_applied_latch_ = true;
            res.transition_applied = true;
            res.settings_applied = true;
            res.status_banner = format_visual(
                pick_text({"Settings applied. Press Back to return.",
                           u8"تم تطبيق الإعدادات. اضغط رجوع للعودة.",
                           u8"設定を適用しました。戻るで前の画面に戻ります。"},
                          language_),
                language_);
        }
        break;
    case ClassicSpNavCommand::apply_mods:
        if (current_ == ClassicSpNavScreen::mod_browser ||
            current_ == ClassicSpNavScreen::mod_apply_confirm) {
            mods_applied_latch_ = true;
            res.transition_applied = true;
            res.mods_applied = true;
            res.status_banner = format_visual(
                pick_text({"Modifications applied. Press Back to return.",
                           u8"تم تطبيق التعديلات. اضغط رجوع للعودة.",
                           u8"モッド設定を適用しました。戻るで前の画面に戻ります。"},
                          language_),
                language_);
        }
        break;
    case ClassicSpNavCommand::cycle_language: {
        const unsigned next_lang = (static_cast<unsigned>(language_) + 1u) % 3u;
        language_ = static_cast<ClassicLanguage>(next_lang);
        res.transition_applied = true;
        break;
    }
    case ClassicSpNavCommand::back:
    case ClassicSpNavCommand::cancel:
        res.back_progressed = pop_back();
        res.transition_applied = res.back_progressed;
        break;
    }

    res.screen = current_;
    res.back_depth = back_stack_.size();
    res.settings_applied = settings_applied_latch_;
    res.mods_applied = mods_applied_latch_;
    return res;
}

std::string ClassicSpBackNavStateMachine::current_screen_title() const {
    ClassicTrilingualText txt{};
    switch (current_) {
    case ClassicSpNavScreen::title:
        txt = {"Captain Majid", u8"الكابتن ماجد", u8"キャプテン翼"};
        break;
    case ClassicSpNavScreen::campaign_setup:
        txt = {"Campaign", u8"القصة", u8"シナリオ"};
        break;
    case ClassicSpNavScreen::match_play:
        txt = {"Match Play", u8"المباراة", u8"試合中"};
        break;
    case ClassicSpNavScreen::pause_menu:
        txt = {"Game Paused", u8"إيقاف مؤقت", u8"ポーズメニュー"};
        break;
    case ClassicSpNavScreen::stats_view:
        txt = {"Match Statistics", u8"إحصائيات المباراة", u8"試合統計"};
        break;
    case ClassicSpNavScreen::settings_menu:
        txt = {"Settings", u8"الإعدادات", u8"設定"};
        break;
    case ClassicSpNavScreen::mod_browser:
        txt = {"Modifications", u8"صفحة التعديلات", u8"モッド設定"};
        break;
    case ClassicSpNavScreen::mod_apply_confirm:
        txt = {"Continue / Apply Modifications", u8"متابعة / تأكيد التعديلات", u8"モッド適用確認"};
        break;
    }
    return format_visual(pick_text(txt, language_), language_);
}

std::string ClassicSpBackNavStateMachine::back_hint_text() const {
    if (is_root_screen(current_)) {
        return {};
    }
    return format_visual(
        pick_text({"Esc / B: Back", u8"Esc / B: رجوع", u8"Esc / B: 戻る"}, language_),
        language_);
}

ClassicSpBackNavContractReport verify_classic_sp_back_nav_contract() {
    ClassicSpBackNavContractReport report{};

    const auto check_return_sequence = [&](ClassicSpBackNavStateMachine& nav,
                                           ClassicSpNavScreen expected_target) -> bool {
        for (int step = 0; step < 6; ++step) {
            if (nav.current_screen() == expected_target) {
                return true;
            }
            if (!nav.can_navigate_back()) {
                ++report.stuck_screen_count;
                return false;
            }
            const auto back_res = nav.dispatch(ClassicSpNavCommand::back);
            if (!back_res.back_progressed) {
                ++report.stuck_screen_count;
                return false;
            }
        }
        ++report.stuck_screen_count;
        return false;
    };

    // Path 1: Title -> Settings -> Apply -> Back -> Title
    ++report.tested_paths;
    {
        ClassicSpBackNavStateMachine nav(ClassicSpNavScreen::title);
        nav.dispatch(ClassicSpNavCommand::open_settings);
        const auto apply_res = nav.dispatch(ClassicSpNavCommand::apply_settings);
        report.title_settings_continue_back_ok =
            apply_res.settings_applied &&
            nav.can_navigate_back() &&
            check_return_sequence(nav, ClassicSpNavScreen::title);
    }

    // Path 2: Title -> Modifications -> Continue -> Apply -> Back -> Back -> Title
    ++report.tested_paths;
    {
        ClassicSpBackNavStateMachine nav(ClassicSpNavScreen::title);
        nav.dispatch(ClassicSpNavCommand::open_mod_browser);
        nav.dispatch(ClassicSpNavCommand::select_mod_continue);
        const auto apply_res = nav.dispatch(ClassicSpNavCommand::apply_mods);
        report.title_mods_continue_back_ok =
            nav.current_screen() == ClassicSpNavScreen::mod_apply_confirm &&
            apply_res.mods_applied &&
            nav.can_navigate_back() &&
            check_return_sequence(nav, ClassicSpNavScreen::title);
    }

    // Path 3: Match -> Pause -> Modifications -> Continue -> Apply -> Back -> Pause -> Resume -> Match
    ++report.tested_paths;
    {
        ClassicSpBackNavStateMachine nav(ClassicSpNavScreen::match_play);
        nav.dispatch(ClassicSpNavCommand::open_pause);
        nav.dispatch(ClassicSpNavCommand::open_mod_browser);
        nav.dispatch(ClassicSpNavCommand::select_mod_continue);
        nav.dispatch(ClassicSpNavCommand::apply_mods);
        const bool back_to_pause = check_return_sequence(nav, ClassicSpNavScreen::pause_menu);
        nav.dispatch(ClassicSpNavCommand::resume_match);
        report.pause_mods_continue_back_ok =
            back_to_pause && nav.current_screen() == ClassicSpNavScreen::match_play;
    }

    // Path 4: Match -> Pause -> Settings -> Apply -> Back -> Pause
    ++report.tested_paths;
    {
        ClassicSpBackNavStateMachine nav(ClassicSpNavScreen::match_play);
        nav.dispatch(ClassicSpNavCommand::open_pause);
        nav.dispatch(ClassicSpNavCommand::open_settings);
        nav.dispatch(ClassicSpNavCommand::apply_settings);
        report.pause_settings_apply_back_ok = check_return_sequence(nav, ClassicSpNavScreen::pause_menu);
    }

    // Path 5: Switch to Arabic RTL inside Settings/Mods, apply, and verify Back still returns cleanly.
    ++report.tested_paths;
    {
        ClassicSpBackNavStateMachine nav(ClassicSpNavScreen::title);
        nav.dispatch(ClassicSpNavCommand::open_mod_browser);
        nav.dispatch(ClassicSpNavCommand::cycle_language); // EN -> AR
        nav.dispatch(ClassicSpNavCommand::select_mod_continue);
        nav.dispatch(ClassicSpNavCommand::apply_mods);
        report.arabic_rtl_nav_back_ok =
            nav.is_rtl() &&
            !nav.current_screen_title().empty() &&
            check_return_sequence(nav, ClassicSpNavScreen::title);
    }

    // Path 6: Verify agy::FrontEndShell SettingsMenu Apply & ModManagerMenu Toggle back navigation.
    ++report.tested_paths;
    {
        agy::FrontEndShell shell;
        shell.navigate_to(agy::FrontEndScreen::SettingsMenu);
        for (std::size_t r = 0u; r < 12u; ++r) {
            shell.handle_input(agy::NavInput::Down);
        }
        const auto apply_act = shell.handle_input(agy::NavInput::Confirm);
        const bool back_from_settings = shell.navigate_back();

        shell.navigate_to(agy::FrontEndScreen::ModManagerMenu);
        const auto toggle_act = shell.handle_input(agy::NavInput::Confirm);
        const bool back_from_mods = shell.navigate_back();

        report.frontend_shell_back_ok =
            apply_act.kind == agy::ShellActionKind::ApplySettings &&
            back_from_settings &&
            toggle_act.kind == agy::ShellActionKind::ToggleModPack &&
            back_from_mods &&
            shell.current_screen() == agy::FrontEndScreen::TitleScreen;
    }

    report.all_paths_verified =
        report.stuck_screen_count == 0u &&
        report.title_settings_continue_back_ok &&
        report.title_mods_continue_back_ok &&
        report.pause_mods_continue_back_ok &&
        report.pause_settings_apply_back_ok &&
        report.arabic_rtl_nav_back_ok &&
        report.frontend_shell_back_ok;
    return report;
}

ClassicSpMenuPolishSelfCheckReport run_classic_sp_menu_polish_self_check() {
    ClassicSpMenuPolishSelfCheckReport rep{};
    std::uint64_t h = 14695981039346656037ULL;
    h = fnv_step(h, "captain.classic.sp_menu_polish.v1");

    ClassicSpModBrowserModel browser;
    rep.mod_catalog_count = browser.size();
    rep.has_classic_mod_kit = browser.find_pack("classic_mod_kit") != nullptr;
    rep.has_rebirth_showcase_kit = browser.find_pack("rebirth_showcase_kit") != nullptr;
    rep.has_asia_cup_story_pack = browser.find_pack("asia-cup-story-pack") != nullptr;

    bool cards_ok = !browser.items().empty();
    for (const auto lang : {ClassicLanguage::english, ClassicLanguage::arabic, ClassicLanguage::japanese}) {
        const auto view = browser.build_view(lang);
        if (view.cards.size() != browser.size() || view.title.empty() || view.controls_hint.empty()) {
            cards_ok = false;
            break;
        }
        for (const auto& card : view.cards) {
            if (card.title.empty() || card.description.empty() || card.status_badge.empty() ||
                !is_valid_utf8(card.title) || !is_valid_utf8(card.description)) {
                cards_ok = false;
                break;
            }
            h = fnv_step(h, card.pack_id);
            h = fnv_step(h, card.title);
        }
    }
    rep.trilingual_cards_ok = cards_ok;

    ClassicSpQuickToggles toggles{};
    toggle_sp_pause(toggles);
    toggle_sp_auto_next(toggles);
    step_sp_auto_next_delay(toggles, 30);
    const std::string toggles_json = serialize_classic_sp_quick_toggles_json(toggles);
    ClassicSpQuickToggles parsed{};
    rep.quick_toggles_roundtrip_ok =
        parse_classic_sp_quick_toggles_json(toggles_json, parsed) &&
        parsed.paused == toggles.paused &&
        parsed.auto_next_text == toggles.auto_next_text &&
        parsed.auto_next_delay_frames == 120u;

    const auto nav_rep = verify_classic_sp_back_nav_contract();
    rep.back_nav_contract_ok = nav_rep.all_paths_verified;

    rep.all_checks_passed =
        rep.mod_catalog_count >= 3u &&
        rep.has_classic_mod_kit &&
        rep.has_rebirth_showcase_kit &&
        rep.has_asia_cup_story_pack &&
        rep.trilingual_cards_ok &&
        rep.quick_toggles_roundtrip_ok &&
        rep.back_nav_contract_ok;

    h = fnv_u64(h, rep.all_checks_passed ? 1ULL : 0ULL);
    h = fnv_u64(h, rep.mod_catalog_count);
    rep.digest = h;
    return rep;
}

std::string format_classic_sp_menu_polish_self_check_json(const ClassicSpMenuPolishSelfCheckReport& report) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(320u);
    out += "{\"schema\":\"captain.classic.sp_menu_polish_self_check.v1\",\"all_checks_passed\":";
    out += report.all_checks_passed ? "true" : "false";
    out += ",\"mod_catalog_count\":";
    out += std::to_string(report.mod_catalog_count);
    out += ",\"has_classic_mod_kit\":";
    out += report.has_classic_mod_kit ? "true" : "false";
    out += ",\"has_rebirth_showcase_kit\":";
    out += report.has_rebirth_showcase_kit ? "true" : "false";
    out += ",\"has_asia_cup_story_pack\":";
    out += report.has_asia_cup_story_pack ? "true" : "false";
    out += ",\"trilingual_cards_ok\":";
    out += report.trilingual_cards_ok ? "true" : "false";
    out += ",\"quick_toggles_roundtrip_ok\":";
    out += report.quick_toggles_roundtrip_ok ? "true" : "false";
    out += ",\"back_nav_contract_ok\":";
    out += report.back_nav_contract_ok ? "true" : "false";
    out += ",\"digest\":\"0x";
    for (int b = 15; b >= 0; --b) {
        out.push_back(kHex[(report.digest >> (b * 4)) & 0xfu]);
    }
    out += "\"}";
    return out;
}

std::string run_classic_sp_menu_polish_self_check_json() {
    return format_classic_sp_menu_polish_self_check_json(run_classic_sp_menu_polish_self_check());
}

} // namespace captain
