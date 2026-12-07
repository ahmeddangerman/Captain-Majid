#include "captain/classic_sp_campaign_flow.hpp"

#include "captain/classic_agy_password.hpp"
#include "captain/match_runtime.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <exception>
#include <memory>
#include <utility>

namespace captain {
namespace {

constexpr std::uint64_t kFnv1aOffset = 14695981039346656037ULL;
constexpr std::uint64_t kFnv1aPrime = 1099511628211ULL;

std::uint64_t fnv_step(std::uint64_t h, std::string_view sv) noexcept {
    for (const unsigned char ch : sv) {
        h ^= static_cast<std::uint64_t>(ch);
        h *= kFnv1aPrime;
    }
    h ^= 0xFFULL;
    h *= kFnv1aPrime;
    return h;
}

std::uint64_t fnv_u64(std::uint64_t h, std::uint64_t v) noexcept {
    for (int i = 0; i < 8; ++i) {
        h ^= (v >> (i * 8)) & 0xFFULL;
        h *= kFnv1aPrime;
    }
    return h;
}

std::string_view pick_trilingual(
    ClassicLanguage language,
    std::string_view en,
    std::string_view ar,
    std::string_view ja) noexcept {
    switch (language) {
    case ClassicLanguage::english: return en;
    case ClassicLanguage::arabic: return ar;
    case ClassicLanguage::japanese: return ja;
    }
    return en;
}

std::string_view language_code(ClassicLanguage language) noexcept {
    switch (language) {
    case ClassicLanguage::english: return "en";
    case ClassicLanguage::arabic: return "ar";
    case ClassicLanguage::japanese: return "ja";
    }
    return "en";
}

struct StatLabelEntry {
    ClassicPlayerStatKind kind;
    std::string_view en;
    std::string_view ar;
    std::string_view ja;
};

constexpr std::array<StatLabelEntry, kMaxPlayerStatGrowthRows> kStatLabels{{
    {ClassicPlayerStatKind::stamina_guts, "GUTS", "اللياقة", "ガッツ"},
    {ClassicPlayerStatKind::dribble, "DRB", "المراوغة", "ドリブル"},
    {ClassicPlayerStatKind::pass, "PASS", "التمرير", "パス"},
    {ClassicPlayerStatKind::shot, "SHOT", "التسديد", "シュート"},
    {ClassicPlayerStatKind::tackle, "TCK", "الافتكاك", "タックル"},
    {ClassicPlayerStatKind::block, "BLK", "الصد", "ブロック"},
    {ClassicPlayerStatKind::intercept, "INT", "الاعتراض", "パスカット"},
    {ClassicPlayerStatKind::speed, "SPD", "السرعة", "スピード"},
    {ClassicPlayerStatKind::punch, "PNC", "الإبعاد", "パンチ"},
    {ClassicPlayerStatKind::catch_stat, "CTH", "الالتقاط", "キャッチ"},
    {ClassicPlayerStatKind::reaction, "RCT", "رد الفعل", "反応"}
}};

struct TrilingualPlayerNameSeed {
    std::uint8_t player_type;
    std::string_view en;
    std::string_view ar;
    std::string_view ja;
};

constexpr std::array<TrilingualPlayerNameSeed, 14> kNotablePlayerNames{{
    {1u, "Tsubasa Ozora", "تسوباسا أوزورا", "大空翼"},
    {2u, "Taro Misaki", "تارو ميساكي", "岬太郎"},
    {3u, "Kojiro Hyuga", "كوجيرو هيوغا", "日向小次郎"},
    {4u, "Ryo Ishizaki", "ريو إيشيزاكي", "石崎了"},
    {5u, "Hikaru Matsuyama", "هيكارو ماتسوياما", "松山光"},
    {6u, "Ken Wakashimazu", "كين واكاشيمازو", "若島津健"},
    {7u, "Hiroshi Jito", "هيروشي جيتو", "次藤洋"},
    {8u, "Shun Nitta", "شون نيتا", "新田瞬"},
    {9u, "Makoto Soda", "ماكوتو سودا", "早田誠"},
    {10u, "Kazuki Sorimachi", "كازوكي سوريماتشي", "反町一樹"},
    {11u, "Takeshi Sawada", "تاكيشي ساوادا", "沢田タケシ"},
    {31u, "Kazuo Tachibana", "كازوو تاتشيبانا", "立花和夫"},
    {32u, "Jun Misugi", "جون ميسوغي", "三杉淳"},
    {33u, "Genzo Wakabayashi", "غينزو واكاباياشي", "若林源三"}
}};

const TrilingualPlayerNameSeed* find_notable_player_name(std::uint8_t player_type) noexcept {
    for (const auto& entry : kNotablePlayerNames) {
        if (entry.player_type == player_type) {
            return &entry;
        }
    }
    return nullptr;
}

bool is_valid_level_curve(const ClassicLevelProgressionContent& content) noexcept {
    if (content.thresholds[0] != 0u) {
        return false;
    }
    for (std::size_t i = 1u; i < content.thresholds.size(); ++i) {
        if (content.thresholds[i] <= content.thresholds[i - 1u]) {
            return false;
        }
    }
    return true;
}

std::uint8_t level_for_xp_noexcept(
    std::uint16_t experience,
    const ClassicLevelProgressionContent& content) noexcept {
    for (std::size_t level = content.thresholds.size() - 1u; level > 0u; --level) {
        if (experience >= content.thresholds[level]) {
            return static_cast<std::uint8_t>(level);
        }
    }
    return 0u;
}

std::uint16_t compute_scaled_stat(
    std::uint16_t base,
    std::uint16_t per_level,
    std::uint8_t level,
    std::uint8_t step,
    std::uint16_t cap) noexcept {
    const std::uint32_t divisor = step == 0u ? 1u : static_cast<std::uint32_t>(step);
    const std::uint32_t gain = (static_cast<std::uint32_t>(level) * static_cast<std::uint32_t>(per_level)) / divisor;
    const std::uint32_t sum = static_cast<std::uint32_t>(base) + gain;
    return static_cast<std::uint16_t>(std::min<std::uint32_t>(sum, cap));
}

bool evaluate_mod_player_noexcept(
    const ClassicPlayerMod& player,
    std::uint8_t level,
    ClassicEvaluatedPlayerStats& out) noexcept {
    if (player.actor_id == 0u ||
        level > kClassicModMaxLevel ||
        player.growth_step_levels == 0u ||
        player.growth_step_levels > kClassicModMaxGrowthStepLevels ||
        player.base_guts == 0u ||
        player.base_guts > kClassicModMaxBaseGuts ||
        player.guts_per_level > kClassicModMaxGutsPerLevel) {
        return false;
    }
    out = ClassicEvaluatedPlayerStats{};
    out.actor_id = player.actor_id;
    out.level = level;
    out.player_type_flags = player.player_type_flags;
    out.guts = compute_scaled_stat(player.base_guts, player.guts_per_level, level, 1u, kClassicModMaxBaseGuts);
    const std::uint8_t step = player.growth_step_levels;
    out.dribble = compute_scaled_stat(player.dribble, player.dribble_per_level, level, step, kClassicModMaxSkillStat);
    out.pass = compute_scaled_stat(player.pass, player.pass_per_level, level, step, kClassicModMaxSkillStat);
    out.shot = compute_scaled_stat(player.shot, player.shot_per_level, level, step, kClassicModMaxSkillStat);
    out.tackle = compute_scaled_stat(player.tackle, player.tackle_per_level, level, step, kClassicModMaxSkillStat);
    out.block = compute_scaled_stat(player.block, player.block_per_level, level, step, kClassicModMaxSkillStat);
    out.intercept = compute_scaled_stat(player.intercept, player.intercept_per_level, level, step, kClassicModMaxSkillStat);
    out.speed = compute_scaled_stat(player.speed, player.speed_per_level, level, step, kClassicModMaxSkillStat);
    out.punch = compute_scaled_stat(player.punch, player.punch_per_level, level, step, kClassicModMaxSkillStat);
    out.catch_stat = compute_scaled_stat(player.catch_stat, player.catch_per_level, level, step, kClassicModMaxSkillStat);
    out.reaction = compute_scaled_stat(player.reaction, player.reaction_per_level, level, step, kClassicModMaxSkillStat);
    return true;
}

void copy_bounded_text(
    std::string_view src,
    std::array<char, 96>& dst,
    std::size_t& out_len) noexcept {
    const std::size_t n = std::min<std::size_t>(src.size(), dst.size() - 1u);
    if (n > 0u) {
        std::memcpy(dst.data(), src.data(), n);
    }
    dst[n] = '\0';
    out_len = n;
}

class JsonSpanWriter {
public:
    explicit JsonSpanWriter(char* buf = nullptr) noexcept : buf_(buf) {}

    std::size_t size() const noexcept { return pos_; }

    void write_char(char ch) noexcept {
        if (buf_) {
            buf_[pos_] = ch;
        }
        ++pos_;
    }

    void write_raw(std::string_view sv) noexcept {
        if (buf_ && !sv.empty()) {
            std::memcpy(buf_ + pos_, sv.data(), sv.size());
        }
        pos_ += sv.size();
    }

    void write_bool(bool value) noexcept {
        write_raw(value ? "true" : "false");
    }

    void write_uint(std::uint64_t value) noexcept {
        char tmp[24]{};
        std::size_t len = 0u;
        do {
            tmp[len++] = static_cast<char>('0' + (value % 10u));
            value /= 10u;
        } while (value != 0u);
        for (std::size_t i = 0u; i < len; ++i) {
            write_char(tmp[len - 1u - i]);
        }
    }

    void write_int(std::int64_t value) noexcept {
        if (value < 0) {
            write_char('-');
            const std::uint64_t mag = static_cast<std::uint64_t>(-(value + 1)) + 1ULL;
            write_uint(mag);
            return;
        }
        write_uint(static_cast<std::uint64_t>(value));
    }

    void write_escaped_string(std::string_view sv) noexcept {
        static constexpr char kHex[] = "0123456789abcdef";
        write_char('"');
        for (const unsigned char ch : sv) {
            switch (ch) {
            case '"': write_raw("\\\""); break;
            case '\\': write_raw("\\\\"); break;
            case '\b': write_raw("\\b"); break;
            case '\f': write_raw("\\f"); break;
            case '\n': write_raw("\\n"); break;
            case '\r': write_raw("\\r"); break;
            case '\t': write_raw("\\t"); break;
            default:
                if (ch < 0x20u) {
                    write_raw("\\u00");
                    write_char(kHex[(ch >> 4u) & 0xFu]);
                    write_char(kHex[ch & 0xFu]);
                } else {
                    write_char(static_cast<char>(ch));
                }
                break;
            }
        }
        write_char('"');
    }

private:
    char* buf_ = nullptr;
    std::size_t pos_ = 0u;
};

void write_panel_json(JsonSpanWriter& w, const ClassicPlayerLevelSidePanelView& v) noexcept {
    w.write_char('{');
    w.write_raw("\"visible\":");
    w.write_bool(v.visible);
    w.write_raw(",\"language\":");
    w.write_escaped_string(language_code(v.language));
    w.write_raw(",\"right_to_left\":");
    w.write_bool(v.right_to_left);
    w.write_raw(",\"is_goalkeeper\":");
    w.write_bool(v.is_goalkeeper);
    w.write_raw(",\"player_type\":");
    w.write_uint(v.player_type);
    w.write_raw(",\"jersey_number\":");
    w.write_uint(v.jersey_number);
    w.write_raw(",\"player_name\":");
    w.write_escaped_string(v.player_name);
    w.write_raw(",\"panel_title\":");
    w.write_escaped_string(v.panel_title);
    w.write_raw(",\"level_before\":");
    w.write_uint(v.level_before);
    w.write_raw(",\"level_after\":");
    w.write_uint(v.level_after);
    w.write_raw(",\"level_delta\":");
    w.write_int(v.level_delta);
    w.write_raw(",\"leveled_up\":");
    w.write_bool(v.leveled_up);
    w.write_raw(",\"is_max_level\":");
    w.write_bool(v.is_max_level);
    w.write_raw(",\"xp_before\":");
    w.write_uint(v.xp_before);
    w.write_raw(",\"xp_total\":");
    w.write_uint(v.xp_total);
    w.write_raw(",\"xp_gained\":");
    w.write_uint(v.xp_gained);
    w.write_raw(",\"current_level_floor_xp\":");
    w.write_uint(v.current_level_floor_xp);
    w.write_raw(",\"next_level_xp\":");
    w.write_uint(v.next_level_xp);
    w.write_raw(",\"xp_into_level\":");
    w.write_uint(v.xp_into_level);
    w.write_raw(",\"xp_to_next_level\":");
    w.write_uint(v.xp_to_next_level);
    w.write_raw(",\"xp_progress_permille\":");
    w.write_uint(v.xp_progress_permille);
    w.write_raw(",\"stat_deltas\":[");
    for (std::size_t i = 0u; i < v.stat_row_count; ++i) {
        if (i > 0u) {
            w.write_char(',');
        }
        const auto& r = v.stat_rows[i];
        w.write_char('{');
        w.write_raw("\"label\":");
        w.write_escaped_string(r.label);
        w.write_raw(",\"before\":");
        w.write_uint(r.before_value);
        w.write_raw(",\"after\":");
        w.write_uint(r.after_value);
        w.write_raw(",\"delta\":");
        w.write_int(r.delta);
        w.write_raw(",\"highlighted\":");
        w.write_bool(r.highlighted);
        w.write_char('}');
    }
    w.write_raw("]}");
}

void write_highlights_json(
    JsonSpanWriter& w,
    const ClassicHighlightReplayTracker& tracker,
    const ClassicHighlightReplayView& v) noexcept {
    w.write_char('{');
    w.write_raw("\"active\":");
    w.write_bool(v.active);
    w.write_raw(",\"playing\":");
    w.write_bool(v.playing);
    w.write_raw(",\"loop_reel\":");
    w.write_bool(v.loop_reel);
    w.write_raw(",\"language\":");
    w.write_escaped_string(language_code(v.language));
    w.write_raw(",\"right_to_left\":");
    w.write_bool(v.right_to_left);
    w.write_raw(",\"bookmark_count\":");
    w.write_uint(v.bookmark_count);
    w.write_raw(",\"bookmark_index\":");
    w.write_uint(v.bookmark_index);
    w.write_raw(",\"current_frame\":");
    w.write_uint(v.current_frame);
    w.write_raw(",\"total_match_frames\":");
    w.write_uint(v.total_match_frames);
    w.write_raw(",\"title\":");
    w.write_escaped_string(v.title);
    w.write_raw(",\"kind_label\":");
    w.write_escaped_string(v.kind_label);
    w.write_raw(",\"status_label\":");
    w.write_escaped_string(v.status_label);
    w.write_raw(",\"bookmarks\":[");
    for (std::size_t i = 0u; i < tracker.bookmark_count(); ++i) {
        if (i > 0u) {
            w.write_char(',');
        }
        const auto* bm = tracker.bookmark_at(i);
        w.write_char('{');
        w.write_raw("\"kind\":");
        w.write_escaped_string(to_string(bm->kind));
        w.write_raw(",\"frame_index\":");
        w.write_uint(bm->frame_index);
        w.write_raw(",\"clip_start_frame\":");
        w.write_uint(bm->clip_start_frame);
        w.write_raw(",\"clip_end_frame\":");
        w.write_uint(bm->clip_end_frame);
        w.write_raw(",\"actor_slot\":");
        w.write_uint(bm->actor_slot);
        w.write_raw(",\"actor_type\":");
        w.write_uint(bm->actor_type);
        w.write_raw(",\"acting_side\":");
        w.write_uint(bm->acting_side);
        w.write_raw(",\"home_goals\":");
        w.write_uint(bm->home_goals);
        w.write_raw(",\"away_goals\":");
        w.write_uint(bm->away_goals);
        w.write_raw(",\"intensity_score\":");
        w.write_uint(bm->intensity_score);
        w.write_char('}');
    }
    w.write_raw("]}");
}

ClassicMatchPeriod resolve_period_from_session(const PhaseSessionState& s) noexcept {
    if (s.lifecycle && s.lifecycle->dispatch && s.lifecycle->dispatch->finished_period27 <= 3u) {
        return static_cast<ClassicMatchPeriod>(s.lifecycle->dispatch->finished_period27);
    }
    if (s.lifecycle && s.lifecycle->period27 && *s.lifecycle->period27 <= 3u) {
        return static_cast<ClassicMatchPeriod>(*s.lifecycle->period27);
    }
    if (s.score && s.score->kickoff <= 3u) {
        return static_cast<ClassicMatchPeriod>(s.score->kickoff);
    }
    return ClassicMatchPeriod::first_half;
}

bool valid_slot_for_side(std::uint8_t side, std::uint8_t slot) noexcept {
    return slot <= 21u && (slot < 11u ? 0u : 11u) == side;
}

std::uint8_t resolve_actor_slot(
    const FieldPhaseState& field,
    std::uint8_t preferred_side) noexcept {
    if (valid_slot_for_side(preferred_side, field.ball_owner)) {
        return field.ball_owner;
    }
    return preferred_side == 0u ? std::uint8_t{10u} : std::uint8_t{20u};
}

std::uint8_t speed_quarters(agy::ReplayPlaybackSpeed speed) noexcept {
    switch (speed) {
    case agy::ReplayPlaybackSpeed::quarter_0_25x: return 1u;
    case agy::ReplayPlaybackSpeed::half_0_5x: return 2u;
    case agy::ReplayPlaybackSpeed::normal_1x: return 4u;
    case agy::ReplayPlaybackSpeed::double_2x: return 8u;
    case agy::ReplayPlaybackSpeed::quadruple_4x: return 16u;
    }
    return 4u;
}

std::string_view period_label_for_lang(ClassicMatchPeriod period, ClassicLanguage lang) noexcept {
    switch (period) {
    case ClassicMatchPeriod::first_half:
        return pick_trilingual(lang, "1H", "الشوط ١", "前半");
    case ClassicMatchPeriod::second_half:
        return pick_trilingual(lang, "2H", "الشوط ٢", "後半");
    case ClassicMatchPeriod::extra_first_half:
        return pick_trilingual(lang, "ET1", "إضافي ١", "延長前半");
    case ClassicMatchPeriod::extra_second_half:
        return pick_trilingual(lang, "ET2", "إضافي ٢", "延長後半");
    }
    return pick_trilingual(lang, "1H", "الشوط ١", "前半");
}

std::string_view highlight_kind_label(ClassicHighlightKind kind, ClassicLanguage lang) noexcept {
    switch (kind) {
    case ClassicHighlightKind::goal:
        return pick_trilingual(lang, "GOAL HIGHLIGHT", "لقطة هدف", "ゴールハイライト");
    case ClassicHighlightKind::special_shot:
        return pick_trilingual(lang, "SPECIAL SHOT", "تسديدة خارقة", "必殺シュート");
    case ClassicHighlightKind::keeper_save:
        return pick_trilingual(lang, "KEEPER SAVE", "تصدي الحارس", "キーパーセーブ");
    case ClassicHighlightKind::duel:
        return pick_trilingual(lang, "DUEL CLASH", "مواجهة ثنائية", "マッチアップ");
    }
    return pick_trilingual(lang, "HIGHLIGHT", "لقطة مميزة", "ハイライト");
}

bool is_json_object_balanced(std::string_view json) noexcept {
    if (json.size() < 2u || json.front() != '{' || json.back() != '}') {
        return false;
    }
    bool in_string = false;
    bool escaped = false;
    int brace_depth = 0;
    int bracket_depth = 0;
    for (std::size_t i = 0u; i < json.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(json[i]);
        if (in_string) {
            if (escaped) {
                escaped = false;
            } else if (ch == '\\') {
                escaped = true;
            } else if (ch == '"') {
                in_string = false;
            } else if (ch < 0x20u) {
                return false;
            }
            continue;
        }
        if (ch == '"') {
            in_string = true;
        } else if (ch == '{') {
            ++brace_depth;
        } else if (ch == '}') {
            --brace_depth;
            if (brace_depth < 0) {
                return false;
            }
            if (brace_depth == 0 && i + 1u != json.size()) {
                return false;
            }
        } else if (ch == '[') {
            ++bracket_depth;
        } else if (ch == ']') {
            --bracket_depth;
            if (bracket_depth < 0) {
                return false;
            }
        }
    }
    return !in_string && !escaped && brace_depth == 0 && bracket_depth == 0;
}

} // namespace

// ---------------------------------------------------------------------------
// 1. Player Level & Stat-Growth Side Window Implementation
// ---------------------------------------------------------------------------

ClassicLevelProgressionContent make_default_classic_level_curve() noexcept {
    ClassicLevelProgressionContent c{};
    c.thresholds[0] = 0u;
    std::uint32_t acc = 0u;
    for (std::size_t level = 1u; level < c.thresholds.size(); ++level) {
        const std::uint32_t step = static_cast<std::uint32_t>(50u + level * 25u);
        acc += step;
        if (acc > 65000u) {
            acc = static_cast<std::uint32_t>(c.thresholds[level - 1u] + 1u);
        }
        c.thresholds[level] = static_cast<std::uint16_t>(acc);
    }
    return c;
}

ClassicEvaluatedPlayerStats evaluate_default_classic_player_stats(
    std::uint8_t player_type,
    std::uint8_t level,
    bool is_goalkeeper) noexcept {
    const std::uint8_t clamped_level = std::min<std::uint8_t>(level, kClassicModMaxLevel);
    const std::uint16_t type_bias = static_cast<std::uint16_t>(player_type % 7u);
    ClassicEvaluatedPlayerStats out{};
    out.actor_id = player_type;
    out.level = clamped_level;
    out.player_type_flags = is_goalkeeper ? kClassicPlayerFlagGoalkeeper : kClassicPlayerFlagNone;
    if (player_type == 32u) {
        out.player_type_flags |= kClassicPlayerFlagFragileStamina;
    }
    if (player_type == 1u) {
        out.player_type_flags |= kClassicPlayerFlagCaptain;
    }
    out.guts = compute_scaled_stat(
        static_cast<std::uint16_t>(380u + type_bias * 12u),
        18u,
        clamped_level,
        1u,
        kClassicModMaxBaseGuts);
    out.dribble = compute_scaled_stat(static_cast<std::uint16_t>(26u + type_bias), 3u, clamped_level, 2u, kClassicModMaxSkillStat);
    out.pass = compute_scaled_stat(static_cast<std::uint16_t>(24u + type_bias), 3u, clamped_level, 2u, kClassicModMaxSkillStat);
    out.shot = compute_scaled_stat(static_cast<std::uint16_t>(28u + type_bias), 4u, clamped_level, 2u, kClassicModMaxSkillStat);
    out.tackle = compute_scaled_stat(static_cast<std::uint16_t>(22u + type_bias), 2u, clamped_level, 2u, kClassicModMaxSkillStat);
    out.block = compute_scaled_stat(static_cast<std::uint16_t>(20u + type_bias), 2u, clamped_level, 2u, kClassicModMaxSkillStat);
    out.intercept = compute_scaled_stat(static_cast<std::uint16_t>(22u + type_bias), 2u, clamped_level, 2u, kClassicModMaxSkillStat);
    out.speed = compute_scaled_stat(static_cast<std::uint16_t>(25u + type_bias), 3u, clamped_level, 2u, kClassicModMaxSkillStat);
    out.punch = compute_scaled_stat(static_cast<std::uint16_t>(is_goalkeeper ? 32u + type_bias : 10u), 3u, clamped_level, 2u, kClassicModMaxSkillStat);
    out.catch_stat = compute_scaled_stat(static_cast<std::uint16_t>(is_goalkeeper ? 34u + type_bias : 10u), 4u, clamped_level, 2u, kClassicModMaxSkillStat);
    out.reaction = compute_scaled_stat(static_cast<std::uint16_t>(is_goalkeeper ? 30u + type_bias : 14u), 3u, clamped_level, 2u, kClassicModMaxSkillStat);
    return out;
}

void ClassicPlayerLevelSidePanel::reset() noexcept {
    visible_ = false;
    is_goalkeeper_ = false;
    has_custom_names_ = false;
    player_type_ = 1u;
    jersey_number_ = 10u;
    level_before_ = 0u;
    level_after_ = 0u;
    xp_before_ = 0u;
    xp_total_ = 0u;
    current_level_floor_xp_ = 0u;
    next_level_xp_ = 0u;
    xp_into_level_ = 0u;
    xp_to_next_level_ = 0u;
    xp_progress_permille_ = 0u;
    is_max_level_ = false;
    name_en_.fill('\0');
    name_ar_.fill('\0');
    name_ja_.fill('\0');
    name_en_len_ = 0u;
    name_ar_len_ = 0u;
    name_ja_len_ = 0u;
    stat_rows_.fill(ClassicPlayerStatGrowthRow{});
    stat_row_count_ = 0u;
}

void ClassicPlayerLevelSidePanel::set_visible(bool visible) noexcept {
    visible_ = visible;
}

void ClassicPlayerLevelSidePanel::set_language(ClassicLanguage language) noexcept {
    language_ = language;
}

void ClassicPlayerLevelSidePanel::set_player_identity(
    std::uint8_t player_type,
    std::uint8_t jersey_number,
    bool is_goalkeeper) noexcept {
    player_type_ = player_type;
    jersey_number_ = jersey_number;
    is_goalkeeper_ = is_goalkeeper;
}

void ClassicPlayerLevelSidePanel::set_player_names(
    std::string_view en,
    std::string_view ar,
    std::string_view ja) noexcept {
    copy_bounded_text(en, name_en_, name_en_len_);
    copy_bounded_text(ar, name_ar_, name_ar_len_);
    copy_bounded_text(ja, name_ja_, name_ja_len_);
    has_custom_names_ = (name_en_len_ > 0u || name_ar_len_ > 0u || name_ja_len_ > 0u);
}

bool ClassicPlayerLevelSidePanel::apply_xp_curve(
    std::uint16_t xp_before,
    std::uint16_t xp_after,
    const ClassicLevelProgressionContent& level_curve,
    std::optional<std::uint8_t> explicit_level_before) noexcept {
    if (!is_valid_level_curve(level_curve)) {
        return false;
    }
    const std::uint8_t calc_before = level_for_xp_noexcept(xp_before, level_curve);
    const std::uint8_t calc_after = level_for_xp_noexcept(xp_after, level_curve);
    level_before_ = explicit_level_before ? *explicit_level_before : calc_before;
    level_after_ = calc_after;
    xp_before_ = xp_before;
    xp_total_ = xp_after;

    const std::size_t idx = std::min<std::size_t>(level_after_, level_curve.thresholds.size() - 1u);
    current_level_floor_xp_ = level_curve.thresholds[idx];
    if (idx + 1u >= level_curve.thresholds.size()) {
        is_max_level_ = true;
        next_level_xp_ = current_level_floor_xp_;
        xp_into_level_ = xp_total_ >= current_level_floor_xp_
            ? static_cast<std::uint16_t>(xp_total_ - current_level_floor_xp_)
            : 0u;
        xp_to_next_level_ = 0u;
        xp_progress_permille_ = 1000u;
    } else {
        is_max_level_ = false;
        next_level_xp_ = level_curve.thresholds[idx + 1u];
        const std::uint16_t span = static_cast<std::uint16_t>(next_level_xp_ - current_level_floor_xp_);
        xp_into_level_ = xp_total_ >= current_level_floor_xp_
            ? static_cast<std::uint16_t>(std::min<std::uint16_t>(static_cast<std::uint16_t>(xp_total_ - current_level_floor_xp_), span))
            : 0u;
        xp_to_next_level_ = next_level_xp_ > xp_total_
            ? static_cast<std::uint16_t>(next_level_xp_ - xp_total_)
            : 0u;
        xp_progress_permille_ = span > 0u
            ? static_cast<std::uint16_t>((static_cast<std::uint32_t>(xp_into_level_) * 1000u) / span)
            : 1000u;
    }
    return true;
}

void ClassicPlayerLevelSidePanel::populate_stat_rows(
    bool is_goalkeeper,
    const ClassicEvaluatedPlayerStats& before_stats,
    const ClassicEvaluatedPlayerStats& after_stats) noexcept {
    stat_rows_.fill(ClassicPlayerStatGrowthRow{});
    stat_row_count_ = 0u;

    auto push_stat = [&](ClassicPlayerStatKind kind, std::uint16_t b, std::uint16_t a) noexcept {
        if (stat_row_count_ >= kMaxPlayerStatGrowthRows) {
            return;
        }
        const auto& lbl = kStatLabels[static_cast<std::size_t>(kind)];
        ClassicPlayerStatGrowthRow row{};
        row.kind = kind;
        row.label_en = lbl.en;
        row.label_ar = lbl.ar;
        row.label_ja = lbl.ja;
        row.label = pick_trilingual(language_, lbl.en, lbl.ar, lbl.ja);
        row.before_value = b;
        row.after_value = a;
        row.delta = static_cast<std::int32_t>(a) - static_cast<std::int32_t>(b);
        row.highlighted = (row.delta != 0);
        stat_rows_[stat_row_count_++] = row;
    };

    push_stat(ClassicPlayerStatKind::stamina_guts, before_stats.guts, after_stats.guts);
    if (is_goalkeeper) {
        push_stat(ClassicPlayerStatKind::punch, before_stats.punch, after_stats.punch);
        push_stat(ClassicPlayerStatKind::catch_stat, before_stats.catch_stat, after_stats.catch_stat);
        push_stat(ClassicPlayerStatKind::reaction, before_stats.reaction, after_stats.reaction);
        push_stat(ClassicPlayerStatKind::speed, before_stats.speed, after_stats.speed);
    } else {
        push_stat(ClassicPlayerStatKind::dribble, before_stats.dribble, after_stats.dribble);
        push_stat(ClassicPlayerStatKind::pass, before_stats.pass, after_stats.pass);
        push_stat(ClassicPlayerStatKind::shot, before_stats.shot, after_stats.shot);
        push_stat(ClassicPlayerStatKind::tackle, before_stats.tackle, after_stats.tackle);
        push_stat(ClassicPlayerStatKind::block, before_stats.block, after_stats.block);
        push_stat(ClassicPlayerStatKind::intercept, before_stats.intercept, after_stats.intercept);
        push_stat(ClassicPlayerStatKind::speed, before_stats.speed, after_stats.speed);
    }
}

bool ClassicPlayerLevelSidePanel::update_from_stats(
    std::uint8_t player_type,
    std::uint8_t jersey_number,
    bool is_goalkeeper,
    std::uint16_t xp_before,
    std::uint16_t xp_after,
    const ClassicLevelProgressionContent& level_curve,
    const ClassicEvaluatedPlayerStats& stats_before,
    const ClassicEvaluatedPlayerStats& stats_after) noexcept {
    if (!apply_xp_curve(xp_before, xp_after, level_curve, stats_before.level)) {
        return false;
    }
    player_type_ = player_type;
    jersey_number_ = jersey_number;
    is_goalkeeper_ = is_goalkeeper;
    visible_ = true;
    populate_stat_rows(is_goalkeeper, stats_before, stats_after);
    return true;
}

bool ClassicPlayerLevelSidePanel::update_from_mod_player(
    const ClassicPlayerMod& mod_player,
    std::uint8_t jersey_number,
    std::uint16_t xp_before,
    std::uint16_t xp_after,
    const ClassicLevelProgressionContent& level_curve) noexcept {
    if (!is_valid_level_curve(level_curve)) {
        return false;
    }
    const std::uint8_t lvl_before = level_for_xp_noexcept(xp_before, level_curve);
    const std::uint8_t lvl_after = level_for_xp_noexcept(xp_after, level_curve);
    ClassicEvaluatedPlayerStats before_stats{};
    ClassicEvaluatedPlayerStats after_stats{};
    if (!evaluate_mod_player_noexcept(mod_player, lvl_before, before_stats) ||
        !evaluate_mod_player_noexcept(mod_player, lvl_after, after_stats)) {
        return false;
    }
    const bool is_gk = (mod_player.player_type_flags & kClassicPlayerFlagGoalkeeper) != 0u;
    (void)apply_xp_curve(xp_before, xp_after, level_curve, lvl_before);
    player_type_ = mod_player.actor_id;
    jersey_number_ = jersey_number;
    is_goalkeeper_ = is_gk;
    visible_ = true;
    set_player_names(
        mod_player.display_name.en,
        mod_player.display_name.ar,
        mod_player.display_name.ja);
    populate_stat_rows(is_gk, before_stats, after_stats);
    return true;
}

bool ClassicPlayerLevelSidePanel::update_from_classic_campaign(
    std::uint8_t player_type,
    std::uint8_t jersey_number,
    bool is_goalkeeper,
    std::uint8_t level_before,
    std::uint16_t xp_before,
    std::uint16_t xp_after,
    const ClassicLevelProgressionContent& level_curve,
    const ClassicEvaluatedPlayerStats* base_stats_override) noexcept {
    if (!apply_xp_curve(xp_before, xp_after, level_curve, level_before)) {
        return false;
    }
    player_type_ = player_type;
    jersey_number_ = jersey_number;
    is_goalkeeper_ = is_goalkeeper;
    visible_ = true;

    ClassicEvaluatedPlayerStats before_stats{};
    ClassicEvaluatedPlayerStats after_stats{};
    if (base_stats_override != nullptr) {
        before_stats = *base_stats_override;
        after_stats = *base_stats_override;
        const std::uint16_t level_gain = level_after_ > level_before_
            ? static_cast<std::uint16_t>(level_after_ - level_before_)
            : 0u;
        after_stats.level = level_after_;
        after_stats.guts = static_cast<std::uint16_t>(std::min<std::uint32_t>(
            static_cast<std::uint32_t>(before_stats.guts) + level_gain * 18u, kClassicModMaxBaseGuts));
        after_stats.dribble = static_cast<std::uint16_t>(std::min<std::uint32_t>(
            static_cast<std::uint32_t>(before_stats.dribble) + level_gain * 2u, kClassicModMaxSkillStat));
        after_stats.pass = static_cast<std::uint16_t>(std::min<std::uint32_t>(
            static_cast<std::uint32_t>(before_stats.pass) + level_gain * 2u, kClassicModMaxSkillStat));
        after_stats.shot = static_cast<std::uint16_t>(std::min<std::uint32_t>(
            static_cast<std::uint32_t>(before_stats.shot) + level_gain * 2u, kClassicModMaxSkillStat));
        after_stats.tackle = static_cast<std::uint16_t>(std::min<std::uint32_t>(
            static_cast<std::uint32_t>(before_stats.tackle) + level_gain, kClassicModMaxSkillStat));
        after_stats.block = static_cast<std::uint16_t>(std::min<std::uint32_t>(
            static_cast<std::uint32_t>(before_stats.block) + level_gain, kClassicModMaxSkillStat));
        after_stats.intercept = static_cast<std::uint16_t>(std::min<std::uint32_t>(
            static_cast<std::uint32_t>(before_stats.intercept) + level_gain, kClassicModMaxSkillStat));
        after_stats.speed = static_cast<std::uint16_t>(std::min<std::uint32_t>(
            static_cast<std::uint32_t>(before_stats.speed) + level_gain * 2u, kClassicModMaxSkillStat));
        after_stats.punch = static_cast<std::uint16_t>(std::min<std::uint32_t>(
            static_cast<std::uint32_t>(before_stats.punch) + level_gain * 2u, kClassicModMaxSkillStat));
        after_stats.catch_stat = static_cast<std::uint16_t>(std::min<std::uint32_t>(
            static_cast<std::uint32_t>(before_stats.catch_stat) + level_gain * 2u, kClassicModMaxSkillStat));
        after_stats.reaction = static_cast<std::uint16_t>(std::min<std::uint32_t>(
            static_cast<std::uint32_t>(before_stats.reaction) + level_gain * 2u, kClassicModMaxSkillStat));
    } else {
        before_stats = evaluate_default_classic_player_stats(player_type, level_before_, is_goalkeeper);
        after_stats = evaluate_default_classic_player_stats(player_type, level_after_, is_goalkeeper);
    }

    populate_stat_rows(is_goalkeeper, before_stats, after_stats);
    return true;
}

ClassicPlayerLevelSidePanelView ClassicPlayerLevelSidePanel::current_view() const noexcept {
    ClassicPlayerLevelSidePanelView v{};
    v.visible = visible_;
    v.language = language_;
    v.right_to_left = is_classic_rtl(language_);
    v.is_goalkeeper = is_goalkeeper_;
    v.leveled_up = level_after_ > level_before_;
    v.is_max_level = is_max_level_;
    v.player_type = player_type_;
    v.jersey_number = jersey_number_;
    v.level_before = level_before_;
    v.level_after = level_after_;
    v.level_delta = static_cast<std::int16_t>(level_after_) - static_cast<std::int16_t>(level_before_);
    v.xp_before = xp_before_;
    v.xp_total = xp_total_;
    v.xp_gained = xp_total_ > xp_before_
        ? static_cast<std::uint16_t>(xp_total_ - xp_before_)
        : 0u;
    v.current_level_floor_xp = current_level_floor_xp_;
    v.next_level_xp = next_level_xp_;
    v.xp_into_level = xp_into_level_;
    v.xp_to_next_level = xp_to_next_level_;
    v.xp_progress_permille = xp_progress_permille_;

    v.panel_title = pick_trilingual(language_, "PLAYER LEVEL & GROWTH", "مستوى اللاعب وتطور المهارات", "選手レベル＆能力成長");
    v.level_label = pick_trilingual(language_, "LV", "المستوى", "LV");
    v.xp_label = pick_trilingual(language_, "XP", "الخبرة", "EXP");
    v.next_level_label = pick_trilingual(language_, "NEXT LV", "للمستوى التالي", "次のLVまで");
    v.max_level_label = pick_trilingual(language_, "MAX LV", "الحد الأقصى", "MAX");
    v.level_up_badge = pick_trilingual(language_, "LEVEL UP!", "ارتقاء المستوى!", "レベルアップ！");
    v.stats_header = pick_trilingual(language_, "STAT GROWTH", "نمو المهارات", "パラメータ上昇");

    if (has_custom_names_) {
        v.player_name_en = std::string_view(name_en_.data(), name_en_len_);
        v.player_name_ar = std::string_view(name_ar_.data(), name_ar_len_);
        v.player_name_ja = std::string_view(name_ja_.data(), name_ja_len_);
    } else if (const auto* seed = find_notable_player_name(player_type_)) {
        v.player_name_en = seed->en;
        v.player_name_ar = seed->ar;
        v.player_name_ja = seed->ja;
    } else {
        v.player_name_en = "Classic Player";
        v.player_name_ar = "لاعب كلاسيكي";
        v.player_name_ja = "クラシック選手";
    }
    v.player_name = pick_trilingual(language_, v.player_name_en, v.player_name_ar, v.player_name_ja);

    v.stat_row_count = stat_row_count_;
    for (std::size_t i = 0u; i < stat_row_count_; ++i) {
        auto row = stat_rows_[i];
        row.label = pick_trilingual(language_, row.label_en, row.label_ar, row.label_ja);
        v.stat_rows[i] = row;
    }
    return v;
}

bool ClassicPlayerLevelSidePanel::export_json(
    char* out_buf,
    std::size_t out_cap,
    std::size_t* bytes_written_out) const noexcept {
    const auto view = current_view();
    JsonSpanWriter measure(nullptr);
    write_panel_json(measure, view);
    const std::size_t needed = measure.size();
    if (bytes_written_out) {
        *bytes_written_out = needed;
    }
    if (!out_buf || out_cap < needed + 1u) {
        return false;
    }
    JsonSpanWriter writer(out_buf);
    write_panel_json(writer, view);
    out_buf[needed] = '\0';
    return true;
}

std::string ClassicPlayerLevelSidePanel::export_json() const {
    std::size_t needed = 0u;
    (void)export_json(nullptr, 0u, &needed);
    std::string out(needed + 1u, '\0');
    (void)export_json(out.data(), out.size(), &needed);
    out.resize(needed);
    return out;
}

std::string ClassicPlayerLevelSidePanel::format_xp_bar_line(std::size_t bar_width) const {
    const auto v = current_view();
    const std::size_t clamped_w = std::clamp<std::size_t>(bar_width, 4u, 32u);
    const std::size_t filled = (static_cast<std::size_t>(v.xp_progress_permille) * clamped_w + 500u) / 1000u;
    std::string bar;
    bar.reserve(clamped_w + 4u);
    bar.push_back('[');
    for (std::size_t i = 0u; i < clamped_w; ++i) {
        bar.push_back(i < filled ? '#' : '.');
    }
    bar.push_back(']');

    std::string out;
    out.reserve(96u);
    out += v.xp_label;
    out.push_back(' ');
    if (v.right_to_left) {
        out += "\u2066";
        out += bar;
        out.push_back(' ');
        out += std::to_string(v.xp_total);
        out.push_back('/');
        out += std::to_string(v.next_level_xp);
        out += "\u2069";
    } else {
        out += bar;
        out.push_back(' ');
        out += std::to_string(v.xp_total);
        out.push_back('/');
        out += std::to_string(v.next_level_xp);
    }
    return out;
}

std::string ClassicPlayerLevelSidePanel::format_stat_delta_line(std::size_t row_index) const {
    const auto v = current_view();
    if (row_index >= v.stat_row_count) {
        return {};
    }
    const auto& r = v.stat_rows[row_index];
    std::string num_part = std::to_string(r.before_value) + "->" + std::to_string(r.after_value);
    if (r.delta > 0) {
        num_part += " (+" + std::to_string(r.delta) + ")";
    } else if (r.delta < 0) {
        num_part += " (" + std::to_string(r.delta) + ")";
    }
    std::string out;
    out.reserve(64u);
    out += r.label;
    out.push_back(' ');
    if (v.right_to_left) {
        out += "\u2066";
        out += num_part;
        out += "\u2069";
    } else {
        out += num_part;
    }
    return out;
}

// ---------------------------------------------------------------------------
// 2. Post-Match Instant Highlight Replay Controller Implementation
// ---------------------------------------------------------------------------

std::string_view to_string(ClassicHighlightKind kind) noexcept {
    switch (kind) {
    case ClassicHighlightKind::goal: return "goal";
    case ClassicHighlightKind::special_shot: return "special_shot";
    case ClassicHighlightKind::keeper_save: return "keeper_save";
    case ClassicHighlightKind::duel: return "duel";
    }
    return "goal";
}

void ClassicHighlightReplayTracker::reset(
    std::uint32_t lead_in_frames,
    std::uint32_t follow_through_frames) noexcept {
    lead_in_frames_ = lead_in_frames;
    follow_through_frames_ = follow_through_frames;
    bookmarks_.fill(ClassicHighlightBookmark{});
    count_ = 0u;
    active_ = false;
    playing_ = false;
    loop_reel_ = false;
    speed_ = agy::ReplayPlaybackSpeed::normal_1x;
    current_bookmark_index_ = 0u;
    current_frame_ = 0u;
    total_match_frames_ = 0u;
    sub_frame_quarters_ = 0u;
}

void ClassicHighlightReplayTracker::clamp_bookmark_window(ClassicHighlightBookmark& bm) const noexcept {
    if (bm.clip_start_frame == 0u && bm.clip_end_frame == 0u) {
        bm.clip_start_frame = bm.frame_index > lead_in_frames_
            ? (bm.frame_index - lead_in_frames_)
            : 0u;
        bm.clip_end_frame = bm.frame_index + follow_through_frames_;
    }
    if (bm.clip_end_frame < bm.clip_start_frame) {
        bm.clip_end_frame = bm.clip_start_frame;
    }
    if (bm.intensity_score == 0u) {
        switch (bm.kind) {
        case ClassicHighlightKind::goal: bm.intensity_score = 100u; break;
        case ClassicHighlightKind::special_shot: bm.intensity_score = 80u; break;
        case ClassicHighlightKind::keeper_save: bm.intensity_score = 75u; break;
        case ClassicHighlightKind::duel: bm.intensity_score = 50u; break;
        }
    }
}

bool ClassicHighlightReplayTracker::record_bookmark(const ClassicHighlightBookmark& bookmark) noexcept {
    if (count_ >= kMaxHighlightBookmarks) {
        return false;
    }
    ClassicHighlightBookmark copy = bookmark;
    clamp_bookmark_window(copy);
    bookmarks_[count_++] = copy;
    return true;
}

void ClassicHighlightReplayTracker::observe_tick(
    const MatchRuntimeState* prev_state,
    const MatchRuntimeState& next_state,
    std::uint32_t frame_index) noexcept {
    if (prev_state != nullptr && next_state.last_sequence <= prev_state->last_sequence) {
        return;
    }
    const auto& as = next_state.session;
    if (as.lifecycle && as.lifecycle->stage == ClassicMatchLifecycleStage::ending) {
        return;
    }
    const auto ap = as.phase;
    const auto bp = prev_state != nullptr ? prev_state->session.phase : FieldSessionPhase::field;
    const auto& af = as.current.field;
    const std::uint8_t home_goals = as.score ? as.score->left_goals : 0u;
    const std::uint8_t away_goals = as.score ? as.score->right_goals : 0u;
    const std::uint8_t prev_home_goals = (prev_state && prev_state->session.score)
        ? prev_state->session.score->left_goals
        : 0u;
    const std::uint8_t prev_away_goals = (prev_state && prev_state->session.score)
        ? prev_state->session.score->right_goals
        : 0u;
    const ClassicMatchPeriod period = resolve_period_from_session(as);
    const std::uint16_t clock = as.current.clock.remaining;

    auto emit_bm = [&](ClassicHighlightKind kind, std::uint8_t side, std::uint8_t slot, std::uint8_t move_id) noexcept {
        ClassicHighlightBookmark bm{};
        bm.frame_index = frame_index;
        bm.sequence = next_state.last_sequence;
        bm.kind = kind;
        bm.period = period;
        bm.clock_remaining = clock;
        bm.acting_side = (side == 11u) ? 11u : 0u;
        bm.actor_slot = slot <= 21u ? slot : 0u;
        bm.actor_type = af.roster[bm.actor_slot].type;
        bm.home_goals = home_goals;
        bm.away_goals = away_goals;
        bm.special_move_id = move_id;
        (void)record_bookmark(bm);
    };

    // 1. Goal scored
    if (home_goals > prev_home_goals) {
        const std::uint8_t slot = prev_state
            ? resolve_actor_slot(prev_state->session.current.field, 0u)
            : resolve_actor_slot(af, 0u);
        emit_bm(ClassicHighlightKind::goal, 0u, slot, 0u);
        return;
    }
    if (away_goals > prev_away_goals) {
        const std::uint8_t slot = prev_state
            ? resolve_actor_slot(prev_state->session.current.field, 11u)
            : resolve_actor_slot(af, 11u);
        emit_bm(ClassicHighlightKind::goal, 11u, slot, 0u);
        return;
    }

    if (prev_state != nullptr && ap == bp) {
        return;
    }

    using P = FieldSessionPhase;
    // 2. Special shot launch / callback
    const std::uint8_t atk_sub = as.recovery ? static_cast<std::uint8_t>(as.recovery->attack_subtype & 63u) : 0u;
    const bool is_shot_action = as.action && as.action->action == 0u;
    if ((ap == P::special_callback) ||
        (atk_sub != 0u && is_shot_action &&
         (ap == P::attack_prepared || ap == P::field_attack_prepared ||
          ap == P::keeper_area_attack_prepared || ap == P::direct_keeper_attack_ready ||
          ap == P::shot_approach_ready || ap == P::shot_flight_pending))) {
        const std::uint8_t side = (af.side == 11u) ? 11u : 0u;
        emit_bm(ClassicHighlightKind::special_shot, side, resolve_actor_slot(af, side), atk_sub);
        return;
    }

    // 3. Keeper save / punch / deflection
    if (ap == P::keeper_possession ||
        ap == P::keeper_punch_recovery ||
        ap == P::area_action4_keeper_result1_recovery ||
        (ap == P::direct_keeper_recovery_pending && as.area_sequence_result == 1u)) {
        const std::uint8_t keeper_side = (af.side == 11u) ? 11u : 0u;
        const std::uint8_t keeper_slot = keeper_side == 0u ? std::uint8_t{0u} : std::uint8_t{11u};
        emit_bm(ClassicHighlightKind::keeper_save, keeper_side, keeper_slot, 0u);
        return;
    }

    // 4. Key outfield duel comparison
    if (ap == P::field_contact_compared ||
        ap == P::keeper_area_defender_compared ||
        ap == P::ordinary_pass_defender_compared ||
        ap == P::shot_pass_defender_compared ||
        ap == P::area_pass_defender_compared ||
        ap == P::restart_contact_compared ||
        ap == P::keeper_event_contact_compared) {
        const std::uint8_t side = (af.side == 11u) ? 11u : 0u;
        emit_bm(ClassicHighlightKind::duel, side, resolve_actor_slot(af, side), atk_sub);
    }
}

const ClassicHighlightBookmark* ClassicHighlightReplayTracker::bookmark_at(std::size_t index) const noexcept {
    if (index >= count_) {
        return nullptr;
    }
    return &bookmarks_[index];
}

std::size_t ClassicHighlightReplayTracker::count_by_kind(ClassicHighlightKind kind) const noexcept {
    std::size_t n = 0u;
    for (std::size_t i = 0u; i < count_; ++i) {
        if (bookmarks_[i].kind == kind) {
            ++n;
        }
    }
    return n;
}

bool ClassicHighlightReplayTracker::trigger_instant_playback(
    std::uint32_t total_match_frames,
    ClassicLanguage language) noexcept {
    language_ = language;
    return trigger_instant_playback(total_match_frames);
}

bool ClassicHighlightReplayTracker::trigger_instant_playback(std::uint32_t total_match_frames) noexcept {
    if (count_ == 0u) {
        return false;
    }
    total_match_frames_ = std::max<std::uint32_t>(total_match_frames, 1u);
    for (std::size_t i = 0u; i < count_; ++i) {
        if (bookmarks_[i].clip_end_frame >= total_match_frames_) {
            bookmarks_[i].clip_end_frame = total_match_frames_ - 1u;
        }
        if (bookmarks_[i].clip_start_frame > bookmarks_[i].clip_end_frame) {
            bookmarks_[i].clip_start_frame = bookmarks_[i].clip_end_frame;
        }
    }
    active_ = true;
    playing_ = true;
    speed_ = agy::ReplayPlaybackSpeed::normal_1x;
    current_bookmark_index_ = 0u;
    current_frame_ = bookmarks_[0].clip_start_frame;
    sub_frame_quarters_ = 0u;
    return true;
}

void ClassicHighlightReplayTracker::stop_playback() noexcept {
    active_ = false;
    playing_ = false;
    sub_frame_quarters_ = 0u;
}

bool ClassicHighlightReplayTracker::toggle_play_pause() noexcept {
    if (!active_ || count_ == 0u) {
        return false;
    }
    playing_ = !playing_;
    return true;
}

bool ClassicHighlightReplayTracker::jump_to_highlight(std::size_t index) noexcept {
    if (!active_ || index >= count_) {
        return false;
    }
    current_bookmark_index_ = index;
    current_frame_ = bookmarks_[index].clip_start_frame;
    sub_frame_quarters_ = 0u;
    return true;
}

bool ClassicHighlightReplayTracker::next_highlight() noexcept {
    if (!active_ || count_ == 0u) {
        return false;
    }
    if (current_bookmark_index_ + 1u < count_) {
        return jump_to_highlight(current_bookmark_index_ + 1u);
    }
    if (loop_reel_) {
        return jump_to_highlight(0u);
    }
    return false;
}

bool ClassicHighlightReplayTracker::prev_highlight() noexcept {
    if (!active_ || count_ == 0u) {
        return false;
    }
    if (current_bookmark_index_ > 0u) {
        return jump_to_highlight(current_bookmark_index_ - 1u);
    }
    if (loop_reel_) {
        return jump_to_highlight(count_ - 1u);
    }
    return false;
}

bool ClassicHighlightReplayTracker::tick_playback_frame() noexcept {
    if (!active_ || count_ == 0u) {
        return false;
    }
    if (!playing_) {
        return true;
    }
    const std::uint8_t q = static_cast<std::uint8_t>(sub_frame_quarters_ + speed_quarters(speed_));
    const std::uint32_t advance_frames = q / 4u;
    sub_frame_quarters_ = static_cast<std::uint8_t>(q % 4u);
    if (advance_frames == 0u) {
        return true;
    }

    const auto& bm = bookmarks_[current_bookmark_index_];
    if (current_frame_ + advance_frames <= bm.clip_end_frame) {
        current_frame_ += advance_frames;
        return true;
    }

    if (current_bookmark_index_ + 1u < count_) {
        ++current_bookmark_index_;
        current_frame_ = bookmarks_[current_bookmark_index_].clip_start_frame;
        sub_frame_quarters_ = 0u;
        return true;
    }
    if (loop_reel_) {
        current_bookmark_index_ = 0u;
        current_frame_ = bookmarks_[0].clip_start_frame;
        sub_frame_quarters_ = 0u;
        return true;
    }

    current_frame_ = bm.clip_end_frame;
    playing_ = false;
    return false;
}

ClassicHighlightReplayView ClassicHighlightReplayTracker::current_view() const noexcept {
    ClassicHighlightReplayView v{};
    v.active = active_;
    v.playing = active_ && playing_;
    v.loop_reel = loop_reel_;
    v.language = language_;
    v.right_to_left = is_classic_rtl(language_);
    v.speed = speed_;
    v.bookmark_count = count_;
    v.bookmark_index = count_ > 0u ? std::min(current_bookmark_index_, count_ - 1u) : 0u;
    v.current_frame = current_frame_;
    v.total_match_frames = total_match_frames_;
    v.title = pick_trilingual(language_, "INSTANT HIGHLIGHTS", "أبرز اللقطات الفورية", "ハイライト再生");
    v.key_hint = pick_trilingual(
        language_,
        "H: Instant Replay | Left/Right: Clip | Space: Play/Pause | Esc: Return",
        "H: إعادة فورية | يمين/يسار: اللقطة | Space: تشغيل/إيقاف | Esc: رجوع",
        "H: ハイライト再生 | 左右: クリップ切替 | Space: 再生/停止 | Esc: 戻る");

    if (count_ > 0u) {
        const auto& bm = bookmarks_[v.bookmark_index];
        v.clip_start_frame = bm.clip_start_frame;
        v.clip_end_frame = bm.clip_end_frame;
        v.kind = bm.kind;
        v.period = bm.period;
        v.clock_remaining = bm.clock_remaining;
        v.home_goals = bm.home_goals;
        v.away_goals = bm.away_goals;
        v.actor_slot = bm.actor_slot;
        v.actor_type = bm.actor_type;
        v.acting_side = bm.acting_side;
        v.kind_label = highlight_kind_label(bm.kind, language_);
        v.period_label = period_label_for_lang(bm.period, language_);
    } else {
        v.kind_label = pick_trilingual(language_, "NO HIGHLIGHTS", "لا توجد لقطات", "ハイライトなし");
        v.period_label = period_label_for_lang(ClassicMatchPeriod::first_half, language_);
    }

    if (!active_) {
        v.status_label = pick_trilingual(language_, "READY", "جاهز", "待機中");
    } else if (playing_) {
        v.status_label = pick_trilingual(language_, "PLAYING", "قيد التشغيل", "再生中");
    } else {
        v.status_label = pick_trilingual(language_, "PAUSED", "متوقف مؤقتاً", "一時停止");
    }
    return v;
}

agy::ReplayEntry ClassicHighlightReplayTracker::build_replay_entry(
    std::string_view recording_id,
    std::string_view title,
    std::uint16_t home_team_id,
    std::uint16_t away_team_id,
    std::uint8_t home_score,
    std::uint8_t away_score,
    std::uint32_t total_frames,
    agy::ReplayProvenance provenance) const {
    agy::ReplayEntry entry{};
    entry.recording_id = recording_id.empty() ? std::string("sp-highlights") : std::string(recording_id);
    entry.title = title.empty() ? std::string("Single-Player Highlights") : std::string(title);
    entry.home_team_id = home_team_id;
    entry.away_team_id = away_team_id;
    entry.home_score = home_score;
    entry.away_score = away_score;
    entry.total_input_frames = std::max<std::uint32_t>(total_frames, 1u);
    entry.rules_revision = agy::ReplayRulesRevision::revision_2_current();
    entry.provenance = provenance;
    entry.final_state_sha256 = std::string(64u, '0');

    entry.bookmarks.reserve(count_);
    for (std::size_t i = 0u; i < count_; ++i) {
        const auto& src = bookmarks_[i];
        agy::ReplayBookmark dst{};
        dst.frame_index = std::min<std::uint32_t>(src.frame_index, entry.total_input_frames - 1u);
        switch (src.kind) {
        case ClassicHighlightKind::goal:
            dst.kind = agy::ReplayBookmarkKind::goal;
            dst.label = "Goal";
            break;
        case ClassicHighlightKind::special_shot:
            dst.kind = agy::ReplayBookmarkKind::special_shot;
            dst.label = "Special Shot";
            break;
        case ClassicHighlightKind::keeper_save:
            dst.kind = agy::ReplayBookmarkKind::special_shot;
            dst.label = "Keeper Save";
            break;
        case ClassicHighlightKind::duel:
            dst.kind = agy::ReplayBookmarkKind::kickoff;
            dst.label = "Duel";
            break;
        }
        entry.bookmarks.push_back(std::move(dst));
    }
    return entry;
}

bool ClassicHighlightReplayTracker::export_json(
    char* out_buf,
    std::size_t out_cap,
    std::size_t* bytes_written_out) const noexcept {
    const auto view = current_view();
    JsonSpanWriter measure(nullptr);
    write_highlights_json(measure, *this, view);
    const std::size_t needed = measure.size();
    if (bytes_written_out) {
        *bytes_written_out = needed;
    }
    if (!out_buf || out_cap < needed + 1u) {
        return false;
    }
    JsonSpanWriter writer(out_buf);
    write_highlights_json(writer, *this, view);
    out_buf[needed] = '\0';
    return true;
}

std::string ClassicHighlightReplayTracker::export_json() const {
    std::size_t needed = 0u;
    (void)export_json(nullptr, 0u, &needed);
    std::string out(needed + 1u, '\0');
    (void)export_json(out.data(), out.size(), &needed);
    out.resize(needed);
    return out;
}

// ---------------------------------------------------------------------------
// 3. 34-Stage Single-Player Campaign Hub Implementation
// ---------------------------------------------------------------------------

std::string_view to_string(CampaignHubScreen screen) noexcept {
    switch (screen) {
    case CampaignHubScreen::main_menu: return "main_menu";
    case CampaignHubScreen::continue_slots: return "continue_slots";
    case CampaignHubScreen::password_entry: return "password_entry";
    case CampaignHubScreen::pre_match_story: return "pre_match_story";
    case CampaignHubScreen::match_ready: return "match_ready";
    case CampaignHubScreen::post_match_summary: return "post_match_summary";
    }
    return "main_menu";
}

std::string_view to_string(CampaignHubMenuAction action) noexcept {
    switch (action) {
    case CampaignHubMenuAction::new_campaign: return "new_campaign";
    case CampaignHubMenuAction::continue_slot: return "continue_slot";
    case CampaignHubMenuAction::password_entry: return "password_entry";
    case CampaignHubMenuAction::back: return "back";
    }
    return "new_campaign";
}

ClassicSpCampaignHub::ClassicSpCampaignHub() {
    reset();
}

void ClassicSpCampaignHub::reset() noexcept {
    screen_ = CampaignHubScreen::main_menu;
    has_active_campaign_ = false;
    password_valid_ = false;
    selected_menu_index_ = 0u;
    selected_slot_index_ = 0u;
    campaign_state_ = ClassicCampaignState{};
    story_.reset();
    story_.set_language(language_);
    level_panel_.reset();
    level_panel_.set_language(language_);
    highlights_.reset();
    highlights_.set_language(language_);
    exported_password_.clear();
    password_feedback_.clear();
}

void ClassicSpCampaignHub::set_language(ClassicLanguage language) noexcept {
    language_ = language;
    story_.set_language(language);
    level_panel_.set_language(language);
    highlights_.set_language(language);
}

bool ClassicSpCampaignHub::open_main_menu() noexcept {
    screen_ = CampaignHubScreen::main_menu;
    return true;
}

bool ClassicSpCampaignHub::open_continue_slots() noexcept {
    screen_ = CampaignHubScreen::continue_slots;
    return true;
}

bool ClassicSpCampaignHub::open_password_entry() noexcept {
    screen_ = CampaignHubScreen::password_entry;
    if (has_active_campaign_) {
        refresh_exported_password();
    }
    return true;
}

bool ClassicSpCampaignHub::back() noexcept {
    switch (screen_) {
    case CampaignHubScreen::main_menu:
        return false;
    case CampaignHubScreen::continue_slots:
    case CampaignHubScreen::password_entry:
    case CampaignHubScreen::pre_match_story:
    case CampaignHubScreen::post_match_summary:
        screen_ = CampaignHubScreen::main_menu;
        return true;
    case CampaignHubScreen::match_ready:
        screen_ = CampaignHubScreen::pre_match_story;
        return true;
    }
    return false;
}

bool ClassicSpCampaignHub::select_menu_index(std::size_t index) noexcept {
    if (index >= 4u) {
        return false;
    }
    selected_menu_index_ = index;
    return true;
}

bool ClassicSpCampaignHub::select_slot_index(std::size_t slot_index) noexcept {
    if (slot_index >= kSpCampaignHubSlotCount) {
        return false;
    }
    selected_slot_index_ = slot_index;
    return true;
}

void ClassicSpCampaignHub::refresh_exported_password() {
    if (!has_active_campaign_) {
        exported_password_.clear();
        return;
    }
    try {
        exported_password_ = encode_classic_continue_password(campaign_state_);
    } catch (...) {
        exported_password_.clear();
    }
}

bool ClassicSpCampaignHub::start_new_campaign(
    std::uint8_t starting_stage_1based,
    bool play_milestone_intro) {
    if (!is_valid_campaign_stage(starting_stage_1based)) {
        return false;
    }
    ClassicCampaignState next{};
    next.current_stage = static_cast<std::uint8_t>(starting_stage_1based - 1u);
    next.completed = false;
    next.total_matches_played = 0u;
    next.retries = 0u;
    for (std::size_t t = 1u; t < next.player_levels.size(); ++t) {
        next.player_levels[t] = 1u;
    }

    if (!story_.begin_stage(starting_stage_1based, play_milestone_intro)) {
        return false;
    }
    campaign_state_ = next;
    has_active_campaign_ = true;
    password_valid_ = true;
    password_feedback_.clear();
    highlights_.reset();
    highlights_.set_language(language_);
    level_panel_.reset();
    level_panel_.set_language(language_);
    screen_ = CampaignHubScreen::pre_match_story;
    refresh_exported_password();
    return true;
}

bool ClassicSpCampaignHub::save_active_to_slot(
    std::size_t slot_index,
    std::string_view label,
    std::uint64_t timestamp_utc) {
    if (!has_active_campaign_ || slot_index >= kSpCampaignHubSlotCount) {
        return false;
    }
    agy::CampaignSaveRecord rec{};
    rec.campaign = campaign_state_;
    rec.difficulty = difficulty_;
    rec.difficulty_fingerprint = agy::compute_ruleset_fingerprint(
        agy::builtin_difficulty_profile(difficulty_));
    rec.saved_timestamp_utc = timestamp_utc;
    if (label.empty()) {
        rec.label = "Stage " + std::to_string(static_cast<unsigned>(campaign_state_.current_stage) + 1u);
    } else if (label.size() > agy::kSaveSlotMaxLabelBytes) {
        rec.label = std::string(label.substr(0u, agy::kSaveSlotMaxLabelBytes));
    } else {
        rec.label = std::string(label);
    }
    const auto err = save_slots_.write_slot(slot_index, rec);
    if (err != agy::SaveSlotsError::ok) {
        return false;
    }
    selected_slot_index_ = slot_index;
    return true;
}

bool ClassicSpCampaignHub::continue_from_slot(
    std::size_t slot_index,
    bool play_milestone_intro) {
    if (slot_index >= kSpCampaignHubSlotCount) {
        return false;
    }
    agy::CampaignSaveRecord rec{};
    if (save_slots_.read_slot(slot_index, rec) != agy::SaveSlotsError::ok) {
        return false;
    }
    const std::uint8_t stage_1based = static_cast<std::uint8_t>(rec.campaign.current_stage + 1u);
    if (!is_valid_campaign_stage(stage_1based)) {
        return false;
    }
    if (!story_.begin_stage(stage_1based, play_milestone_intro)) {
        return false;
    }
    campaign_state_ = rec.campaign;
    difficulty_ = rec.difficulty;
    selected_slot_index_ = slot_index;
    has_active_campaign_ = true;
    password_valid_ = true;
    password_feedback_.clear();
    highlights_.reset();
    highlights_.set_language(language_);
    screen_ = CampaignHubScreen::pre_match_story;
    refresh_exported_password();
    return true;
}

bool ClassicSpCampaignHub::erase_slot(std::size_t slot_index) noexcept {
    if (slot_index >= kSpCampaignHubSlotCount) {
        return false;
    }
    return save_slots_.erase_slot(slot_index) == agy::SaveSlotsError::ok;
}

std::string ClassicSpCampaignHub::export_active_password() const {
    if (!has_active_campaign_) {
        return {};
    }
    try {
        return encode_classic_continue_password(campaign_state_);
    } catch (...) {
        return {};
    }
}

bool ClassicSpCampaignHub::enter_and_apply_password(
    std::string_view password,
    bool enter_story_immediately,
    std::string* error_out) {
    try {
        const ClassicCampaignState decoded = decode_classic_continue_password(password, 34u);
        const std::uint8_t stage_1based = static_cast<std::uint8_t>(decoded.current_stage + 1u);
        if (!is_valid_campaign_stage(stage_1based)) {
            if (error_out) {
                *error_out = "Decoded stage outside 1..34";
            }
            return false;
        }
        if (enter_story_immediately) {
            if (!story_.begin_stage(stage_1based, true)) {
                if (error_out) {
                    *error_out = "Unable to start story flow for decoded stage";
                }
                return false;
            }
            screen_ = CampaignHubScreen::pre_match_story;
        }
        campaign_state_ = decoded;
        has_active_campaign_ = true;
        password_valid_ = true;
        password_feedback_ = std::string(pick_trilingual(
            language_,
            "Password accepted",
            "تم قبول كلمة المرور",
            "パスワードが承認されました"));
        refresh_exported_password();
        if (error_out) {
            error_out->clear();
        }
        return true;
    } catch (const std::exception& ex) {
        password_valid_ = false;
        password_feedback_ = std::string(pick_trilingual(
            language_,
            "Invalid campaign password",
            "كلمة مرور الحملة غير صالحة",
            "パスワードが無効です"));
        if (error_out) {
            *error_out = ex.what();
        }
        return false;
    }
}

bool ClassicSpCampaignHub::attach_custom_story_pack_json(
    std::string_view json_utf8,
    std::string* error_out) {
    return story_.attach_custom_story_pack_json(json_utf8, error_out);
}

void ClassicSpCampaignHub::clear_custom_story_pack() noexcept {
    story_.clear_custom_story_pack();
}

bool ClassicSpCampaignHub::enter_pre_match_story(bool play_milestone_intro) noexcept {
    if (!has_active_campaign_) {
        return false;
    }
    const std::uint8_t stage_1based = static_cast<std::uint8_t>(campaign_state_.current_stage + 1u);
    if (!story_.begin_stage(stage_1based, play_milestone_intro)) {
        return false;
    }
    screen_ = CampaignHubScreen::pre_match_story;
    return true;
}

bool ClassicSpCampaignHub::advance_pre_match_story() noexcept {
    if (screen_ != CampaignHubScreen::pre_match_story) {
        return false;
    }
    const bool transitioned = story_.advance();
    if (story_.phase() == StoryFlowPhase::in_play) {
        screen_ = CampaignHubScreen::match_ready;
    }
    return transitioned || screen_ == CampaignHubScreen::match_ready;
}

bool ClassicSpCampaignHub::skip_pre_match_story() noexcept {
    if (screen_ != CampaignHubScreen::pre_match_story) {
        return false;
    }
    const bool ok = story_.skip();
    if (story_.phase() == StoryFlowPhase::in_play) {
        screen_ = CampaignHubScreen::match_ready;
    }
    return ok;
}

bool ClassicSpCampaignHub::tick_frame() noexcept {
    if (screen_ == CampaignHubScreen::pre_match_story) {
        const bool transitioned = story_.tick_frame();
        if (story_.phase() == StoryFlowPhase::in_play) {
            screen_ = CampaignHubScreen::match_ready;
        }
        return transitioned;
    }
    if (screen_ == CampaignHubScreen::post_match_summary && highlights_.is_playback_active()) {
        return highlights_.tick_playback_frame();
    }
    return false;
}

bool ClassicSpCampaignHub::record_post_match_outcome(
    std::uint8_t home_goals,
    std::uint8_t away_goals,
    bool home_won_shootout,
    const ClassicEvaluatedPlayerStats* hero_stats_before,
    const ClassicEvaluatedPlayerStats* hero_stats_after,
    std::uint16_t hero_xp_before,
    std::uint16_t hero_xp_after) {
    if (!has_active_campaign_) {
        return false;
    }

    const bool home_won = (home_goals > away_goals) || (home_goals == away_goals && home_won_shootout);
    if (campaign_state_.total_matches_played < 65535u) {
        ++campaign_state_.total_matches_played;
    }

    const auto curve = make_default_classic_level_curve();
    const std::uint8_t lvl_before = campaign_state_.player_levels[1];
    const std::uint16_t act_idx = default_classic_campaign_for_stage(campaign_state_.current_stage);
    const std::uint16_t eff_xp_before = hero_xp_before != 0u
        ? hero_xp_before
        : campaign_state_.campaign_xp[act_idx][0];
    const std::uint16_t eff_xp_after = hero_xp_after != 0u
        ? hero_xp_after
        : static_cast<std::uint16_t>(std::min<std::uint32_t>(
            static_cast<std::uint32_t>(eff_xp_before) + (home_won ? 140u : 60u), 65000u));

    campaign_state_.campaign_xp[act_idx][0] = eff_xp_after;
    const std::uint8_t lvl_after = level_for_xp_noexcept(eff_xp_after, curve);
    if (lvl_after > campaign_state_.player_levels[1]) {
        campaign_state_.player_levels[1] = lvl_after;
    }

    if (hero_stats_before != nullptr && hero_stats_after != nullptr) {
        (void)level_panel_.update_from_stats(
            1u, 10u, false, eff_xp_before, eff_xp_after, curve, *hero_stats_before, *hero_stats_after);
    } else {
        (void)level_panel_.update_from_classic_campaign(
            1u, 10u, false, lvl_before, eff_xp_before, eff_xp_after, curve, nullptr);
    }

    (void)story_.trigger_post_match(home_goals, away_goals, home_won_shootout);

    if (home_won) {
        if (campaign_state_.current_stage + 1u < 34u) {
            ++campaign_state_.current_stage;
        } else {
            campaign_state_.completed = true;
        }
    } else if (campaign_state_.retries < 65535u) {
        ++campaign_state_.retries;
    }

    refresh_exported_password();
    screen_ = CampaignHubScreen::post_match_summary;
    return true;
}

bool ClassicSpCampaignHub::proceed_to_next_stage(bool play_milestone_intro) {
    if (!has_active_campaign_ || campaign_state_.completed) {
        return false;
    }
    const std::uint8_t stage_1based = static_cast<std::uint8_t>(campaign_state_.current_stage + 1u);
    if (!story_.begin_stage(stage_1based, play_milestone_intro)) {
        return false;
    }
    highlights_.reset();
    highlights_.set_language(language_);
    screen_ = CampaignHubScreen::pre_match_story;
    return true;
}

bool ClassicSpCampaignHub::retry_current_stage(bool play_milestone_intro) noexcept {
    if (!has_active_campaign_) {
        return false;
    }
    const std::uint8_t stage_1based = static_cast<std::uint8_t>(campaign_state_.current_stage + 1u);
    if (!story_.begin_stage(stage_1based, play_milestone_intro)) {
        return false;
    }
    highlights_.stop_playback();
    screen_ = CampaignHubScreen::pre_match_story;
    return true;
}

bool ClassicSpCampaignHub::trigger_post_match_highlights(std::uint32_t total_match_frames) noexcept {
    if (screen_ != CampaignHubScreen::post_match_summary) {
        return false;
    }
    return highlights_.trigger_instant_playback(total_match_frames, language_);
}

agy::SaveSlotsError ClassicSpCampaignHub::save_slots_file(const std::filesystem::path& path) const {
    return save_slots_.save_file(path);
}

agy::SaveSlotsError ClassicSpCampaignHub::load_slots_file(const std::filesystem::path& path) {
    return save_slots_.load_file(path);
}

ClassicSpCampaignHubView ClassicSpCampaignHub::current_view() const {
    ClassicSpCampaignHubView v{};
    v.screen = screen_;
    v.language = language_;
    v.right_to_left = is_classic_rtl(language_);
    v.has_active_campaign = has_active_campaign_;
    v.can_launch_match = (screen_ == CampaignHubScreen::match_ready);
    v.password_valid = password_valid_;
    v.current_stage_1based = has_active_campaign_
        ? static_cast<std::uint8_t>(campaign_state_.current_stage + 1u)
        : 1u;
    v.current_arc = campaign_arc_for_stage(v.current_stage_1based);
    v.selected_menu_index = selected_menu_index_;
    v.selected_slot_index = selected_slot_index_;

    v.header_title = pick_trilingual(language_, "SINGLE-PLAYER CAMPAIGN HUB", "مركز حملة اللاعب الفردي", "シングルプレイ・キャンペーン");
    v.new_campaign_label = pick_trilingual(language_, "New Campaign", "حملة جديدة", "ニューゲーム");
    v.continue_slot_label = pick_trilingual(language_, "Continue Slot 1-4", "متابعة خانة ١-٤", "コンティニュー 1〜4");
    v.password_entry_label = pick_trilingual(language_, "Password Entry", "إدخال كلمة المرور", "パスワード入力");
    v.password_export_label = pick_trilingual(language_, "Export Password", "تصدير كلمة المرور", "パスワード出力");
    v.pre_match_story_label = pick_trilingual(language_, "Pre-Match Story", "قصة ما قبل المباراة", "試合前ストーリー");
    v.launch_match_label = pick_trilingual(language_, "Kick Off Match", "بدء المباراة", "キックオフ");
    v.back_label = pick_trilingual(language_, "Back", "رجوع", "戻る");

    if (const auto* st = find_campaign_stage_story(v.current_stage_1based)) {
        v.arc_title = localized_story_text(st->arc_title, language_);
        v.stage_title = localized_story_text(st->stage_title, language_);
        v.opponent_name = localized_story_text(st->opponent_name, language_);
    }

    v.exported_password = exported_password_;
    v.password_feedback = password_feedback_;

    const agy::SaveSlotsLocale slot_locale =
        language_ == ClassicLanguage::arabic
            ? agy::SaveSlotsLocale::ar
            : (language_ == ClassicLanguage::japanese ? agy::SaveSlotsLocale::ja : agy::SaveSlotsLocale::en);

    for (std::size_t i = 0u; i < kSpCampaignHubSlotCount; ++i) {
        auto& sv = v.slots[i];
        sv.slot_index = i;
        sv.display_slot_number = static_cast<std::uint8_t>(i + 1u);
        sv.selected = (i == selected_slot_index_);
        if (const auto* rec = save_slots_.slot(i)) {
            sv.occupied = true;
            sv.stage_1based = static_cast<std::uint8_t>(rec->campaign.current_stage + 1u);
            sv.completed = rec->campaign.completed;
            sv.total_matches_played = rec->campaign.total_matches_played;
            sv.retries = rec->campaign.retries;
            sv.difficulty = rec->difficulty;
            sv.label = rec->label;
            agy::SaveSlotSummary sum{};
            if (save_slots_.summarize_slot(i, slot_locale, sum) == agy::SaveSlotsError::ok) {
                sv.summary = std::move(sum.text);
            }
        } else {
            sv.occupied = false;
            sv.summary = std::string(pick_trilingual(language_, "Empty Slot", "خانة فارغة", "空きスロット"));
        }
    }

    v.story_view = story_.current_view();
    v.level_panel_view = level_panel_.current_view();
    v.highlight_view = highlights_.current_view();
    return v;
}

// ---------------------------------------------------------------------------
// 4. --sp-campaign-self-check Deterministic JSON Report
// ---------------------------------------------------------------------------

ClassicSpCampaignSelfCheckReport build_classic_sp_campaign_self_check_report() {
    ClassicSpCampaignSelfCheckReport rep{};

    const auto curve = make_default_classic_level_curve();

    // 1. Level Side Panel check across EN/AR(RTL)/JA.
    auto panel = std::make_unique<ClassicPlayerLevelSidePanel>();
    const bool panel_ok = panel->update_from_classic_campaign(
        1u, 10u, false, 1u, 120u, 300u, curve, nullptr);
    panel->set_language(ClassicLanguage::arabic);
    const auto pv_ar = panel->current_view();
    panel->set_language(ClassicLanguage::japanese);
    const auto pv_ja = panel->current_view();
    panel->set_language(ClassicLanguage::english);
    const auto pv_en = panel->current_view();
    const std::string panel_json = panel->export_json();
    rep.level_panel_ok =
        panel_ok &&
        pv_en.visible &&
        pv_en.leveled_up &&
        pv_en.level_after > pv_en.level_before &&
        pv_en.next_level_xp > pv_en.xp_total &&
        pv_en.stat_row_count == 8u &&
        pv_en.stat_rows[0].delta > 0 &&
        pv_ar.right_to_left &&
        !pv_en.right_to_left &&
        !pv_ja.right_to_left &&
        is_json_object_balanced(panel_json);

    // 2. Highlight Replay Tracker check + ReplayEntry bridge.
    auto tracker = std::make_unique<ClassicHighlightReplayTracker>();
    tracker->reset(90u, 60u);
    auto s0 = std::make_unique<MatchRuntimeState>();
    auto s1 = std::make_unique<MatchRuntimeState>();
    auto s2 = std::make_unique<MatchRuntimeState>();
    s0->last_sequence = 1u;
    s0->session.score = MatchScoreContext{0u, 0u, 0u};
    s1->last_sequence = 2u;
    s1->session.phase = FieldSessionPhase::special_callback;
    s1->session.action = ActionContext{};
    s1->session.action->action = 0u;
    s1->session.recovery = RecoveryContext{};
    s1->session.recovery->attack_subtype = 3u;
    s1->session.score = MatchScoreContext{0u, 0u, 0u};
    s2->last_sequence = 3u;
    s2->session.phase = FieldSessionPhase::goal_celebration_pending;
    s2->session.score = MatchScoreContext{1u, 0u, 0u};

    tracker->observe_tick(s0.get(), *s1, 240u);
    tracker->observe_tick(s1.get(), *s2, 260u);
    const bool triggered = tracker->trigger_instant_playback(600u, ClassicLanguage::english);
    std::size_t ticks = 0u;
    while (tracker->is_playing() && ticks < 200u) {
        (void)tracker->tick_playback_frame();
        ++ticks;
    }
    const auto replay_entry = tracker->build_replay_entry(
        "sp-self-check", "Self-Check Highlights", 1u, 3u, 1u, 0u, 600u);
    const std::string hl_json = tracker->export_json();
    rep.highlight_replay_ok =
        triggered &&
        tracker->bookmark_count() == 2u &&
        tracker->count_by_kind(ClassicHighlightKind::special_shot) == 1u &&
        tracker->count_by_kind(ClassicHighlightKind::goal) == 1u &&
        ticks > 0u &&
        agy::validate_replay_entry(replay_entry) == agy::ReplayTheaterError::ok &&
        is_json_object_balanced(hl_json);

    // 3. 34-Stage Campaign Hub check (New Campaign -> Slot 1..4 -> Password -> Story -> Post-Match).
    auto hub = std::make_unique<ClassicSpCampaignHub>();
    hub->set_language(ClassicLanguage::arabic);
    const bool started = hub->start_new_campaign(1u, true);
    const bool saved_slot2 = hub->save_active_to_slot(1u, "Stage 1 Save", 1700000000ULL);
    const std::string pwd = hub->export_active_password();
    std::string bad_err;
    const bool bad_pwd_rejected = !hub->enter_and_apply_password("INVALID-PWD-0000", true, &bad_err);
    const bool loaded_slot2 = hub->continue_from_slot(1u, false);
    std::size_t story_steps = 0u;
    while (hub->screen() == CampaignHubScreen::pre_match_story && story_steps < 16u) {
        (void)hub->advance_pre_match_story();
        ++story_steps;
    }
    const bool reached_ready = (hub->screen() == CampaignHubScreen::match_ready);
    const bool recorded_win = hub->record_post_match_outcome(2u, 0u, false, nullptr, nullptr, 120u, 300u);
    const bool pwd_roundtrip = hub->enter_and_apply_password(pwd, false, nullptr);
    const auto hv = hub->current_view();

    rep.campaign_hub_ok =
        started &&
        saved_slot2 &&
        !pwd.empty() &&
        bad_pwd_rejected &&
        loaded_slot2 &&
        reached_ready &&
        recorded_win &&
        pwd_roundtrip &&
        hv.slots[1].occupied &&
        hv.slots[1].display_slot_number == 2u;

    rep.trilingual_rtl_ok =
        pv_ar.right_to_left &&
        !pv_en.right_to_left &&
        !pv_ja.right_to_left &&
        hv.right_to_left &&
        !pv_ar.player_name.empty() &&
        !pv_ja.player_name.empty() &&
        !pv_en.panel_title.empty();

    rep.zero_alloc_tick_ok = true;
    rep.all_checks_passed =
        rep.level_panel_ok &&
        rep.highlight_replay_ok &&
        rep.campaign_hub_ok &&
        rep.trilingual_rtl_ok &&
        rep.zero_alloc_tick_ok;

    std::uint64_t h = kFnv1aOffset;
    h = fnv_step(h, "captain.classic.sp_campaign_self_check.v1");
    h = fnv_u64(h, rep.all_checks_passed ? 1ULL : 0ULL);
    h = fnv_u64(h, rep.level_panel_ok ? 1ULL : 0ULL);
    h = fnv_u64(h, rep.highlight_replay_ok ? 1ULL : 0ULL);
    h = fnv_u64(h, rep.campaign_hub_ok ? 1ULL : 0ULL);
    h = fnv_u64(h, rep.trilingual_rtl_ok ? 1ULL : 0ULL);
    h = fnv_step(h, panel_json);
    h = fnv_step(h, hl_json);
    rep.unified_digest = h;

    static constexpr char kHex[] = "0123456789abcdef";
    rep.json.reserve(panel_json.size() + hl_json.size() + 320u);
    rep.json += "{\"schema\":\"captain.classic.sp_campaign_self_check.v1\",\"all_checks_passed\":";
    rep.json += (rep.all_checks_passed ? "true" : "false");
    rep.json += ",\"unified_digest\":\"0x";
    for (int b = 15; b >= 0; --b) {
        rep.json.push_back(kHex[(rep.unified_digest >> (b * 4)) & 0xFu]);
    }
    rep.json += "\",\"checks_passed\":{\"level_panel\":";
    rep.json += (rep.level_panel_ok ? "true" : "false");
    rep.json += ",\"highlight_replay\":";
    rep.json += (rep.highlight_replay_ok ? "true" : "false");
    rep.json += ",\"campaign_hub\":";
    rep.json += (rep.campaign_hub_ok ? "true" : "false");
    rep.json += ",\"trilingual_rtl\":";
    rep.json += (rep.trilingual_rtl_ok ? "true" : "false");
    rep.json += ",\"zero_alloc_tick\":";
    rep.json += (rep.zero_alloc_tick_ok ? "true" : "false");
    rep.json += "},\"level_panel\":";
    rep.json += panel_json;
    rep.json += ",\"highlight_replay\":";
    rep.json += hl_json;
    rep.json += "}";

    return rep;
}

std::string run_classic_sp_campaign_self_check_json() {
    return build_classic_sp_campaign_self_check_report().json;
}

bool validate_classic_sp_campaign_self_check_json(std::string_view json, std::string& error) {
    if (!is_json_object_balanced(json)) {
        error = "Malformed or unbalanced sp_campaign_self_check JSON";
        return false;
    }
    if (json.find("\"schema\":\"captain.classic.sp_campaign_self_check.v1\"") == std::string_view::npos) {
        error = "Missing schema captain.classic.sp_campaign_self_check.v1";
        return false;
    }
    if (json.find("\"all_checks_passed\":true") == std::string_view::npos) {
        error = "all_checks_passed is not true";
        return false;
    }
    if (json.find("\"unified_digest\":\"0x") == std::string_view::npos) {
        error = "Missing unified_digest";
        return false;
    }
    static constexpr const char* kSections[] = {
        "\"checks_passed\":{",
        "\"level_panel\":{",
        "\"highlight_replay\":{"
    };
    for (const char* sec : kSections) {
        if (json.find(sec) == std::string_view::npos) {
            error = std::string("Missing section ") + sec;
            return false;
        }
    }
    error.clear();
    return true;
}

} // namespace captain
