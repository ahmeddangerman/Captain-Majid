#include "captain/classic_agy_achievements.hpp"

#include "captain/classic_agy_match_flow.hpp"
#include "captain/classic_agy_match_stats.hpp"
#include "captain/classic_agy_tactics.hpp"
#include "captain/classic_agy_tutorial.hpp"
#include "captain/classic_campaign.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <fstream>
#include <limits>
#include <stdexcept>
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
#endif

namespace captain {
namespace {

constexpr std::string_view kAchvMagic = "CMJACHV1";
constexpr std::uint16_t kAchvVersion = 1u;
constexpr std::size_t kRecordBytes = 1u + 4u + 4u + 8u + 8u;
constexpr std::size_t kExpectedBinaryBytes =
    8u + 2u + 1u + 8u + kClassicAchievementCount * kRecordBytes + 4u;

const std::array<ClassicAchievementSpec, kClassicAchievementCount>& spec_table() noexcept {
    static const std::array<ClassicAchievementSpec, kClassicAchievementCount> kSpecs{{
        {
            ClassicAchievementId::first_goal,
            "first_goal",
            1u,
            {"First Goal", u8"الهدف الأول", u8"初ゴール"},
            {"Score your first goal in a single-player match.",
             u8"سجّل هدفك الأول في مباراة فردية.",
             u8"1人用マッチで初ゴールを決めよう。"}
        },
        {
            ClassicAchievementId::first_special_shot,
            "first_special_shot",
            1u,
            {"Signature Strike", u8"التسديدة الخاصة الأولى", u8"必殺シュート解禁"},
            {"Unleash a signature Special Shot during a match.",
             u8"أطلق تسديدة خاصة مميزة خلال المباراة.",
             u8"試合中に必殺シュートを放とう。"}
        },
        {
            ClassicAchievementId::hat_trick,
            "hat_trick",
            3u,
            {"Hat-Trick Hero", u8"بطل الهاتريك", u8"ハットトリック"},
            {"Score 3 or more goals with one player in a match.",
             u8"سجّل 3 أهداف أو أكثر بلاعب واحد في مباراة واحدة.",
             u8"1試合で1人の選手が3得点以上を挙げよう。"}
        },
        {
            ClassicAchievementId::clean_sheet,
            "clean_sheet",
            1u,
            {"Clean Sheet", u8"شباك نظيفة", u8"完封勝利"},
            {"Win a single-player match without conceding a goal.",
             u8"فُز بمباراة فردية دون أن تستقبل شباكك أي هدف.",
             u8"無失点のまま1人用マッチに勝利しよう。"}
        },
        {
            ClassicAchievementId::extra_time_comeback,
            "extra_time_comeback",
            1u,
            {"Extra-Time Comeback", u8"ريمونتادا الوقت الإضافي", u8"延長戦の逆転劇"},
            {"Come back from behind to win in Extra Time.",
             u8"اقلب النتيجة بعد التأخر لتحقق الفوز في الوقت الإضافي.",
             u8"ビハインドから追いつき延長戦で逆転勝利しよう。"}
        },
        {
            ClassicAchievementId::pk_win,
            "pk_win",
            1u,
            {"Shootout Nerve", u8"أعصاب ركلات الترجيح", u8"PK戦制覇"},
            {"Win a match decided by a Penalty Shootout.",
             u8"حقق الفوز في مباراة حُسمت بركلات الترجيح.",
             u8"PK戦の激闘を制して勝利しよう。"}
        },
        {
            ClassicAchievementId::tutorial_graduate,
            "tutorial_graduate",
            1u,
            {"Tutorial Graduate", u8"خريج التدريب", u8"チュートリアル修了"},
            {"Complete all 8 optional single-player tutorial lessons.",
             u8"أكمل جميع دروس التدريب الاختيارية الثمانية.",
             u8"任意チュートリアルの全8レッスンを完了しよう。"}
        },
        {
            ClassicAchievementId::first_sp_win,
            "first_sp_win",
            1u,
            {"Opening Whistle Win", u8"الانتصار الأول", u8"初勝利"},
            {"Win your first single-player match.",
             u8"حقق فوزك الأول في الطور الفردي.",
             u8"1人用マッチで初勝利を挙げよう。"}
        },
        {
            ClassicAchievementId::campaign_rio_cup,
            "campaign_rio_cup",
            6u,
            {"Rio Cup Champion", u8"بطل كأس ريو", u8"リオカップ制覇"},
            {"Clear Stage 6 to win the Sao Paulo Rio Cup.",
             u8"تجاوز المرحلة 6 للتتويج بكأس ريو مع ساو باولو.",
             u8"ステージ6をクリアしてリオカップを制覇しよう。"}
        },
        {
            ClassicAchievementId::campaign_japan_youth,
            "campaign_japan_youth",
            15u,
            {"Japan Youth Champion", u8"بطل شباب اليابان", u8"全日本ユース制覇"},
            {"Clear Stage 15 to conquer the National Youth Cup.",
             u8"تجاوز المرحلة 15 للفوز ببطولة شباب اليابان.",
             u8"ステージ15をクリアして全国大会を制覇しよう。"}
        },
        {
            ClassicAchievementId::campaign_world_youth,
            "campaign_world_youth",
            34u,
            {"World Youth Champion", u8"بطل العالم للشباب", u8"ワールドユース優勝"},
            {"Complete all 34 stages of the Classic campaign.",
             u8"أكمل جميع مراحل القصة الكلاسيكية الـ 34 وتوّج باللقب العالمي.",
             u8"クラシック編の全34ステージを制覇して世界の頂点へ。"}
        },
        {
            ClassicAchievementId::asian_cup_challenger,
            "asian_cup_challenger",
            1u,
            {"Asian Cup Challenger", u8"متحدي كأس آسيا", u8"アジアカップ挑戦"},
            {"Complete a match in the Asian Cup story expansion.",
             u8"خُض مباراة كاملة في توسعة قصة كأس آسيا.",
             u8"アジアカップ拡張ストーリーの試合をプレイしよう。"}
        },
        {
            ClassicAchievementId::asian_cup_champion,
            "asian_cup_champion",
            1u,
            {"Asian Cup Champion", u8"بطل كأس آسيا", u8"アジアカップ王者"},
            {"Win the final match of the Asian Cup expansion.",
             u8"فُز بالمباراة النهائية في توسعة كأس آسيا.",
             u8"アジアカップ拡張ストーリーの決勝を制覇しよう。"}
        },
        {
            ClassicAchievementId::zero_sub_win,
            "zero_sub_win",
            1u,
            {"Unyielding XI", u8"التشكيلة الصامدة", u8"交代なしの勝利"},
            {"Win a match without making any substitutions.",
             u8"حقق الفوز في مباراة كاملة دون إجراء أي تبديل.",
             u8"一度も選手交代をせずに試合へ勝利しよう。"}
        },
        {
            ClassicAchievementId::five_goal_storm,
            "five_goal_storm",
            5u,
            {"Goal Storm", u8"عاصفة الأهداف", u8"ゴールラッシュ"},
            {"Score 5 or more goals in a single match.",
             u8"سجّل 5 أهداف أو أكثر في مباراة واحدة.",
             u8"1試合で5ゴール以上を記録しよう。"}
        },
        {
            ClassicAchievementId::keeper_wall,
            "keeper_wall",
            5u,
            {"Iron Keeper", u8"الحارس الحديدي", u8"鉄壁の守護神"},
            {"Record 5 or more goalkeeper saves in a single match.",
             u8"تصدَّ لـ 5 تسديدات أو أكثر في مباراة واحدة.",
             u8"1試合でゴールキーパーが5回以上セーブしよう。"}
        },
        {
            ClassicAchievementId::pass_maestro,
            "pass_maestro",
            15u,
            {"Total Football", u8"مهندس التمريرات", u8"パスマエストロ"},
            {"Complete 15+ passes with at least 80% accuracy in a match.",
             u8"أكمل 15 تمريرة أو أكثر بدقة لا تقل عن 80% في مباراة واحدة.",
             u8"1試合で成功率80%以上かつ15本以上のパスを成功させよう。"}
        },
        {
            ClassicAchievementId::midfield_hawk,
            "midfield_hawk",
            5u,
            {"Midfield Hawk", u8"صقر خط الوسط", u8"中盤の要"},
            {"Record 5 or more interceptions in a single match.",
             u8"حقق 5 اعتراضات دفاعية أو أكثر في مباراة واحدة.",
             u8"1試合で5回以上のインターセプトを決めよう。"}
        },
        {
            ClassicAchievementId::special_master,
            "special_master",
            5u,
            {"Technique Maestro", u8"أستاذ المهارات الخاصة", u8"テクニック達人"},
            {"Trigger 5 or more Special Moves in a single match.",
             u8"نفّذ 5 حركات خاصة أو أكثر في مباراة واحدة.",
             u8"1試合で必殺技を5回以上発動しよう。"}
        },
        {
            ClassicAchievementId::hard_mode_triumph,
            "hard_mode_triumph",
            1u,
            {"Against All Odds", u8"قاهر الصعاب", u8"ハード制覇"},
            {"Win a single-player match on Hard difficulty.",
             u8"حقق الفوز في الطور الفردي على مستوى الصعوبة الصعب.",
             u8"難易度ハードで1人用マッチに勝利しよう。"}
        }
    }};
    return kSpecs;
}

std::string format_visual(std::string_view logical, ClassicLanguage lang) {
    if (is_classic_rtl(lang)) {
        return reorder_bidi_visual_line_utf8(logical, true);
    }
    return std::string(logical);
}

std::string_view pick_text(const ClassicTrilingualText& txt, ClassicLanguage lang) noexcept {
    return text_for_language(txt, lang, true);
}

void append_uint(std::vector<std::uint8_t>& out, std::uint64_t value, unsigned bytes) {
    for (unsigned i = 0u; i < bytes; ++i) {
        out.push_back(static_cast<std::uint8_t>((value >> (8u * i)) & 0xffu));
    }
}

std::uint64_t read_uint(const std::vector<std::uint8_t>& bytes, std::size_t& pos, unsigned count) {
    if (bytes.size() - pos < count) {
        throw std::invalid_argument("Truncated achievement binary");
    }
    std::uint64_t v = 0u;
    for (unsigned i = 0u; i < count; ++i) {
        v |= static_cast<std::uint64_t>(bytes[pos++]) << (8u * i);
    }
    return v;
}

std::string format_hex_u32(std::uint32_t value) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out(8u, '0');
    for (int i = 7; i >= 0; --i) {
        out[static_cast<std::size_t>(i)] = kHex[value & 0xfu];
        value >>= 4u;
    }
    return out;
}

bool parse_hex_u32(std::string_view hex, std::uint32_t& out) noexcept {
    if (hex.size() != 8u) {
        return false;
    }
    std::uint32_t val = 0u;
    for (const char ch : hex) {
        unsigned nib = 0u;
        if (ch >= '0' && ch <= '9') nib = static_cast<unsigned>(ch - '0');
        else if (ch >= 'a' && ch <= 'f') nib = static_cast<unsigned>(ch - 'a' + 10);
        else if (ch >= 'A' && ch <= 'F') nib = static_cast<unsigned>(ch - 'A' + 10);
        else return false;
        val = (val << 4u) | nib;
    }
    out = val;
    return true;
}

struct TempWriteGuard {
    std::filesystem::path dir{};
    std::filesystem::path file{};
    ~TempWriteGuard() {
        std::error_code ec;
        if (!file.empty()) std::filesystem::remove(file, ec);
        if (!dir.empty()) std::filesystem::remove(dir, ec);
    }
};

ClassicAchievementsError atomic_write_bytes(const std::filesystem::path& target,
                                            const std::vector<std::uint8_t>& bytes) {
    if (target.empty() || target.filename().empty()) {
        return ClassicAchievementsError::io_error;
    }
    try {
        std::error_code ec;
        if (std::filesystem::is_directory(target, ec)) {
            return ClassicAchievementsError::io_error;
        }
        const auto parent = target.has_parent_path() ? target.parent_path() : std::filesystem::path(".");
        if (!std::filesystem::is_directory(parent, ec)) {
            return ClassicAchievementsError::io_error;
        }
        TempWriteGuard temp;
        static std::atomic<std::uint64_t> seq{0u};
        for (unsigned attempt = 0u; attempt < 32u; ++attempt) {
            const auto name = ".cmjachv-tmp-" +
                              std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
                              "-" + std::to_string(seq.fetch_add(1u));
            auto cand = parent / name;
            if (std::filesystem::create_directory(cand, ec)) {
                temp.dir = std::move(cand);
                break;
            }
        }
        if (temp.dir.empty()) {
            return ClassicAchievementsError::io_error;
        }
        temp.file = temp.dir / "payload.bin";
        {
            std::ofstream out(temp.file, std::ios::binary | std::ios::trunc);
            if (!out) {
                return ClassicAchievementsError::io_error;
            }
            if (!bytes.empty()) {
                out.write(reinterpret_cast<const char*>(bytes.data()),
                          static_cast<std::streamsize>(bytes.size()));
            }
            out.flush();
            out.close();
            if (!out) {
                return ClassicAchievementsError::io_error;
            }
        }
#ifdef _WIN32
        if (!MoveFileExW(temp.file.c_str(), target.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            return ClassicAchievementsError::io_error;
        }
#else
        std::filesystem::rename(temp.file, target, ec);
        if (ec) {
            return ClassicAchievementsError::io_error;
        }
#endif
        return ClassicAchievementsError::ok;
    } catch (const std::filesystem::filesystem_error&) {
        return ClassicAchievementsError::io_error;
    } catch (const std::ios_base::failure&) {
        return ClassicAchievementsError::io_error;
    }
}

void skip_ws(std::string_view s, std::size_t& pos) noexcept {
    while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n')) {
        ++pos;
    }
}

bool parse_json_str(std::string_view s, std::size_t& pos, std::string& out) {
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

bool parse_json_u64(std::string_view s, std::size_t& pos, std::uint64_t& out) noexcept {
    skip_ws(s, pos);
    const std::size_t start = pos;
    while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') {
        ++pos;
    }
    if (pos == start || (pos - start > 1u && s[start] == '0')) {
        return false;
    }
    std::uint64_t val = 0u;
    const auto res = std::from_chars(s.data() + start, s.data() + pos, val);
    if (res.ec != std::errc{}) {
        return false;
    }
    out = val;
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

} // namespace

bool ClassicAchievementProgressEntry::operator==(const ClassicAchievementProgressEntry& other) const noexcept {
    return unlocked == other.unlocked &&
           progress_value == other.progress_value &&
           target_value == other.target_value &&
           unlocked_timestamp_utc == other.unlocked_timestamp_utc &&
           unlock_order == other.unlock_order;
}

bool ClassicAchievementProgressEntry::operator!=(const ClassicAchievementProgressEntry& other) const noexcept {
    return !(*this == other);
}

const ClassicAchievementSpec& classic_achievement_spec(ClassicAchievementId id) noexcept {
    const auto& table = spec_table();
    const std::size_t idx = static_cast<std::size_t>(id);
    return table[idx < table.size() ? idx : 0u];
}

std::string_view classic_achievement_slug(ClassicAchievementId id) noexcept {
    return classic_achievement_spec(id).slug;
}

std::optional<ClassicAchievementId> parse_classic_achievement_slug(std::string_view slug) noexcept {
    for (const auto& spec : spec_table()) {
        if (spec.slug == slug) {
            return spec.id;
        }
    }
    return std::nullopt;
}

std::uint32_t classic_achievements_crc32(const std::vector<std::uint8_t>& bytes) noexcept {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (const auto byte : bytes) {
        crc ^= byte;
        for (unsigned bit = 0u; bit < 8u; ++bit) {
            crc = (crc >> 1u) ^ ((crc & 1u) != 0u ? 0xEDB88320U : 0u);
        }
    }
    return crc ^ 0xFFFFFFFFU;
}

std::filesystem::path classic_achievement_crc_sidecar_path(const std::filesystem::path& data_path) {
    return std::filesystem::path(data_path.native() + std::filesystem::path(".crc32").native());
}

ClassicAchievementMatchSnapshot build_achievement_snapshot_from_match(
    const ClassicMatchFlowState& flow,
    const ClassicMatchStats& stats,
    const ClassicBenchState* bench,
    const ClassicCampaignState* campaign,
    const ClassicTutorialState* tutorial,
    bool trailed_before_winning,
    bool hard_difficulty,
    bool asian_cup_match_played,
    bool asian_cup_final_won,
    std::uint64_t timestamp_utc) noexcept {
    ClassicAchievementMatchSnapshot snap{};
    snap.home_goals = flow.home_goals;
    snap.away_goals = flow.away_goals;
    if (flow.summary.has_value()) {
        snap.won = (flow.summary->outcome == ClassicMatchOutcome::home_win);
        snap.decided_by_extra_time = flow.summary->decided_by_extra_time;
        snap.decided_by_penalties = flow.summary->decided_by_penalties;
    } else if (flow.stage == ClassicMatchFlowStage::finished) {
        snap.won = (flow.home_goals > flow.away_goals);
    }

    // Derive max single-player goals from goal scorer records when recorded.
    std::array<std::uint8_t, 32> goals_by_player{};
    std::uint8_t max_goals = 0u;
    for (const auto& goal : stats.goals) {
        if (goal.side == 0u && goal.scorer_id < goals_by_player.size()) {
            if (goals_by_player[goal.scorer_id] < 255u) {
                ++goals_by_player[goal.scorer_id];
            }
            max_goals = (std::max)(max_goals, goals_by_player[goal.scorer_id]);
        }
    }
    snap.max_single_player_goals = max_goals;

    snap.trailed_before_winning = trailed_before_winning;
    snap.home_saves = stats.teams[0].keeper_saves;
    snap.home_passes_attempted = stats.teams[0].passes_attempted;
    snap.home_passes_completed = stats.teams[0].passes_completed;
    snap.home_interceptions = stats.teams[0].interceptions;
    snap.home_special_moves = stats.teams[0].special_moves;
    snap.home_special_shots = stats.teams[0].special_moves > 0u && stats.teams[0].shots > 0u ? 1u : 0u;
    snap.substitutions_used = bench != nullptr ? bench->substitutions_used : 0u;

    if (campaign != nullptr) {
        snap.campaign_completed = campaign->completed;
        if (campaign->completed) {
            snap.campaign_stage_cleared = 34u;
        } else if (campaign->current_stage > 0u) {
            snap.campaign_stage_cleared = (std::min<std::uint8_t>)(campaign->current_stage, 34u);
        }
    }
    snap.tutorial_completed_all = tutorial != nullptr && tutorial->all_completed();
    snap.hard_difficulty = hard_difficulty;
    snap.asian_cup_match_played = asian_cup_match_played;
    snap.asian_cup_final_won = asian_cup_final_won;
    snap.timestamp_utc = timestamp_utc;
    return snap;
}

ClassicAchievementTracker::ClassicAchievementTracker() noexcept {
    reset();
}

void ClassicAchievementTracker::reset() noexcept {
    const auto& specs = spec_table();
    for (std::size_t i = 0u; i < kClassicAchievementCount; ++i) {
        entries_[i] = ClassicAchievementProgressEntry{false, 0u, specs[i].target_value, 0u, 0u};
    }
    next_unlock_order_ = 1u;
    pending_toasts_.clear();
}

bool ClassicAchievementTracker::is_unlocked(ClassicAchievementId id) const noexcept {
    const std::size_t idx = static_cast<std::size_t>(id);
    return idx < entries_.size() && entries_[idx].unlocked;
}

const ClassicAchievementProgressEntry& ClassicAchievementTracker::entry(ClassicAchievementId id) const noexcept {
    const std::size_t idx = static_cast<std::size_t>(id);
    return entries_[idx < entries_.size() ? idx : 0u];
}

std::size_t ClassicAchievementTracker::unlocked_count() const noexcept {
    std::size_t count = 0u;
    for (const auto& e : entries_) {
        if (e.unlocked) {
            ++count;
        }
    }
    return count;
}

std::uint8_t ClassicAchievementTracker::completion_percent() const noexcept {
    return static_cast<std::uint8_t>((unlocked_count() * 100u) / kClassicAchievementCount);
}

bool ClassicAchievementTracker::unlock_internal(ClassicAchievementId id,
                                                std::uint32_t progress,
                                                std::uint64_t timestamp_utc) {
    const std::size_t idx = static_cast<std::size_t>(id);
    if (idx >= entries_.size()) {
        return false;
    }
    auto& e = entries_[idx];
    const std::uint32_t clamped = (std::min)(progress, e.target_value);
    if (clamped > e.progress_value) {
        e.progress_value = clamped;
    }
    if (e.unlocked || e.progress_value < e.target_value) {
        return false;
    }
    e.unlocked = true;
    e.unlocked_timestamp_utc = timestamp_utc;
    e.unlock_order = next_unlock_order_++;
    pending_toasts_.push_back(id);
    return true;
}

bool ClassicAchievementTracker::record_progress(ClassicAchievementId id,
                                                std::uint32_t value,
                                                std::uint64_t timestamp_utc) {
    return unlock_internal(id, value, timestamp_utc);
}

std::vector<ClassicAchievementId> ClassicAchievementTracker::evaluate_snapshot(
    const ClassicAchievementMatchSnapshot& s) {
    std::vector<ClassicAchievementId> newly_unlocked;
    const auto try_unlock = [&](ClassicAchievementId id, std::uint32_t progress) {
        if (unlock_internal(id, progress, s.timestamp_utc)) {
            newly_unlocked.push_back(id);
        }
    };

    if (s.home_goals >= 1u) {
        try_unlock(ClassicAchievementId::first_goal, 1u);
    }
    if (s.home_special_shots >= 1u) {
        try_unlock(ClassicAchievementId::first_special_shot, 1u);
    }
    if (s.max_single_player_goals > 0u) {
        try_unlock(ClassicAchievementId::hat_trick, s.max_single_player_goals);
    }
    if (s.won && s.away_goals == 0u) {
        try_unlock(ClassicAchievementId::clean_sheet, 1u);
    }
    if (s.won && s.decided_by_extra_time && s.trailed_before_winning) {
        try_unlock(ClassicAchievementId::extra_time_comeback, 1u);
    }
    if (s.won && s.decided_by_penalties) {
        try_unlock(ClassicAchievementId::pk_win, 1u);
    }
    if (s.tutorial_completed_all) {
        try_unlock(ClassicAchievementId::tutorial_graduate, 1u);
    }
    if (s.won) {
        try_unlock(ClassicAchievementId::first_sp_win, 1u);
    }
    if (s.campaign_stage_cleared > 0u) {
        try_unlock(ClassicAchievementId::campaign_rio_cup, s.campaign_stage_cleared);
        try_unlock(ClassicAchievementId::campaign_japan_youth, s.campaign_stage_cleared);
        try_unlock(ClassicAchievementId::campaign_world_youth, s.campaign_stage_cleared);
    }
    if (s.campaign_completed) {
        try_unlock(ClassicAchievementId::campaign_world_youth, 34u);
    }
    if (s.asian_cup_match_played || s.asian_cup_final_won) {
        try_unlock(ClassicAchievementId::asian_cup_challenger, 1u);
    }
    if (s.asian_cup_final_won && s.won) {
        try_unlock(ClassicAchievementId::asian_cup_champion, 1u);
    }
    if (s.won && s.substitutions_used == 0u) {
        try_unlock(ClassicAchievementId::zero_sub_win, 1u);
    }
    if (s.home_goals > 0u) {
        try_unlock(ClassicAchievementId::five_goal_storm, s.home_goals);
    }
    if (s.home_saves > 0u) {
        try_unlock(ClassicAchievementId::keeper_wall, s.home_saves);
    }
    if (s.home_passes_attempted >= 15u &&
        static_cast<std::uint32_t>(s.home_passes_completed) * 100u >=
            static_cast<std::uint32_t>(s.home_passes_attempted) * 80u) {
        try_unlock(ClassicAchievementId::pass_maestro, s.home_passes_completed);
    }
    if (s.home_interceptions > 0u) {
        try_unlock(ClassicAchievementId::midfield_hawk, s.home_interceptions);
    }
    if (s.home_special_moves > 0u) {
        try_unlock(ClassicAchievementId::special_master, s.home_special_moves);
    }
    if (s.won && s.hard_difficulty) {
        try_unlock(ClassicAchievementId::hard_mode_triumph, 1u);
    }

    return newly_unlocked;
}

ClassicAchievementToastView ClassicAchievementTracker::peek_toast(ClassicLanguage language) const {
    ClassicAchievementToastView view{};
    if (pending_toasts_.empty()) {
        return view;
    }
    const ClassicAchievementId id = pending_toasts_.front();
    const auto& spec = classic_achievement_spec(id);
    view.visible = true;
    view.right_to_left = is_classic_rtl(language);
    view.id = id;
    view.slug = std::string(spec.slug);
    switch (language) {
    case ClassicLanguage::arabic:
        view.badge_label = format_visual(u8"إنجاز جديد مفتوح!", language);
        break;
    case ClassicLanguage::japanese:
        view.badge_label = u8"実績解除！";
        break;
    case ClassicLanguage::english:
    default:
        view.badge_label = "ACHIEVEMENT UNLOCKED!";
        break;
    }
    view.title = format_visual(pick_text(spec.title, language), language);
    view.description = format_visual(pick_text(spec.description, language), language);
    return view;
}

bool ClassicAchievementTracker::dismiss_toast() noexcept {
    if (pending_toasts_.empty()) {
        return false;
    }
    pending_toasts_.erase(pending_toasts_.begin());
    return true;
}

ClassicAchievementGalleryView ClassicAchievementTracker::build_gallery_view(ClassicLanguage language) const {
    ClassicAchievementGalleryView view{};
    view.right_to_left = is_classic_rtl(language);
    view.unlocked_count = unlocked_count();
    view.total_count = kClassicAchievementCount;
    view.completion_percent = completion_percent();

    const std::string u = std::to_string(view.unlocked_count);
    const std::string t = std::to_string(view.total_count);
    const std::string pct = std::to_string(view.completion_percent);

    switch (language) {
    case ClassicLanguage::arabic:
        view.header_title = format_visual(u8"سجل الإنجازات الفردية", language);
        view.summary_line = format_visual(
            std::string(u8"المفتوح: \u2066") + u + "/" + t + u8"\u2069 (\u2066" + pct + u8"%\u2069)",
            language);
        view.controls_hint = format_visual(u8"↑/↓ تصفح  ·  F2 اللغة  ·  Esc رجوع", language);
        break;
    case ClassicLanguage::japanese:
        view.header_title = u8"1人用実績ギャラリー";
        view.summary_line = std::string(u8"達成: ") + u + "/" + t + " (" + pct + "%)";
        view.controls_hint = u8"↑/↓ 選択  ·  F2 言語  ·  Esc 戻る";
        break;
    case ClassicLanguage::english:
    default:
        view.header_title = "Single-Player Achievements";
        view.summary_line = "Unlocked: " + u + "/" + t + " (" + pct + "%)";
        view.controls_hint = "Up/Down Browse | F2 Language | Esc Back";
        break;
    }

    const auto& specs = spec_table();
    view.items.reserve(kClassicAchievementCount);
    for (std::size_t i = 0u; i < kClassicAchievementCount; ++i) {
        const auto& spec = specs[i];
        const auto& prog = entries_[i];
        ClassicAchievementGalleryItemView item{};
        item.id = spec.id;
        item.slug = std::string(spec.slug);
        item.unlocked = prog.unlocked;
        item.right_to_left = view.right_to_left;
        item.progress_value = prog.progress_value;
        item.target_value = prog.target_value;
        item.title = format_visual(pick_text(spec.title, language), language);
        item.description = format_visual(pick_text(spec.description, language), language);

        switch (language) {
        case ClassicLanguage::arabic:
            item.status_badge = format_visual(prog.unlocked ? u8"مفتوح" : u8"مغلق", language);
            item.progress_text = format_visual(
                std::string(u8"\u2066") + std::to_string(prog.progress_value) + "/" +
                    std::to_string(prog.target_value) + u8"\u2069",
                language);
            break;
        case ClassicLanguage::japanese:
            item.status_badge = prog.unlocked ? u8"達成済み" : u8"未達成";
            item.progress_text = std::to_string(prog.progress_value) + "/" + std::to_string(prog.target_value);
            break;
        case ClassicLanguage::english:
        default:
            item.status_badge = prog.unlocked ? "UNLOCKED" : "LOCKED";
            item.progress_text = std::to_string(prog.progress_value) + "/" + std::to_string(prog.target_value);
            break;
        }
        view.items.push_back(std::move(item));
    }
    return view;
}

std::vector<std::uint8_t> ClassicAchievementTracker::serialize_binary() const {
    std::vector<std::uint8_t> out(kAchvMagic.begin(), kAchvMagic.end());
    out.reserve(kExpectedBinaryBytes);
    append_uint(out, kAchvVersion, 2u);
    append_uint(out, kClassicAchievementCount, 1u);
    append_uint(out, next_unlock_order_, 8u);
    for (const auto& e : entries_) {
        append_uint(out, e.unlocked ? 1u : 0u, 1u);
        append_uint(out, e.progress_value, 4u);
        append_uint(out, e.target_value, 4u);
        append_uint(out, e.unlocked_timestamp_utc, 8u);
        append_uint(out, e.unlock_order, 8u);
    }
    const std::uint32_t crc = classic_achievements_crc32(out);
    append_uint(out, crc, 4u);
    return out;
}

ClassicAchievementsError ClassicAchievementTracker::parse_binary(
    const std::vector<std::uint8_t>& bytes,
    ClassicAchievementTracker& out) {
    if (bytes.size() != kExpectedBinaryBytes ||
        !std::equal(kAchvMagic.begin(), kAchvMagic.end(), bytes.begin())) {
        return ClassicAchievementsError::invalid_binary;
    }
    if (bytes[8] != 1u || bytes[9] != 0u) {
        return ClassicAchievementsError::unsupported_version;
    }
    if (bytes[10] != kClassicAchievementCount) {
        return ClassicAchievementsError::invalid_binary;
    }

    std::uint32_t stored_crc = 0u;
    for (unsigned i = 0u; i < 4u; ++i) {
        stored_crc |= static_cast<std::uint32_t>(bytes[bytes.size() - 4u + i]) << (8u * i);
    }
    const std::vector<std::uint8_t> payload(bytes.begin(), bytes.end() - 4u);
    if (classic_achievements_crc32(payload) != stored_crc) {
        return ClassicAchievementsError::checksum_mismatch;
    }

    ClassicAchievementTracker parsed;
    try {
        std::size_t pos = 11u;
        parsed.next_unlock_order_ = read_uint(payload, pos, 8u);
        if (parsed.next_unlock_order_ == 0u) {
            return ClassicAchievementsError::invalid_binary;
        }
        const auto& specs = spec_table();
        for (std::size_t i = 0u; i < kClassicAchievementCount; ++i) {
            const std::uint64_t flag = read_uint(payload, pos, 1u);
            if (flag > 1u) {
                return ClassicAchievementsError::invalid_binary;
            }
            ClassicAchievementProgressEntry e{};
            e.unlocked = (flag != 0u);
            e.progress_value = static_cast<std::uint32_t>(read_uint(payload, pos, 4u));
            e.target_value = static_cast<std::uint32_t>(read_uint(payload, pos, 4u));
            e.unlocked_timestamp_utc = read_uint(payload, pos, 8u);
            e.unlock_order = read_uint(payload, pos, 8u);
            if (e.target_value != specs[i].target_value || e.progress_value > e.target_value) {
                return ClassicAchievementsError::invalid_binary;
            }
            if (e.unlocked && e.progress_value < e.target_value) {
                return ClassicAchievementsError::invalid_binary;
            }
            parsed.entries_[i] = e;
        }
        if (pos != payload.size()) {
            return ClassicAchievementsError::invalid_binary;
        }
    } catch (const std::invalid_argument&) {
        return ClassicAchievementsError::invalid_binary;
    }

    out = std::move(parsed);
    return ClassicAchievementsError::ok;
}

std::string ClassicAchievementTracker::serialize_json() const {
    std::string out = "{\"schema_version\":1,\"next_unlock_order\":";
    out += std::to_string(next_unlock_order_);
    out += ",\"entries\":[";
    const auto& specs = spec_table();
    for (std::size_t i = 0u; i < kClassicAchievementCount; ++i) {
        if (i != 0u) out.push_back(',');
        const auto& e = entries_[i];
        out += "{\"slug\":\"";
        out += specs[i].slug;
        out += "\",\"unlocked\":";
        out += e.unlocked ? "true" : "false";
        out += ",\"progress\":";
        out += std::to_string(e.progress_value);
        out += ",\"target\":";
        out += std::to_string(e.target_value);
        out += ",\"timestamp_utc\":";
        out += std::to_string(e.unlocked_timestamp_utc);
        out += ",\"order\":";
        out += std::to_string(e.unlock_order);
        out.push_back('}');
    }
    out += "]}";
    return out;
}

ClassicAchievementsError ClassicAchievementTracker::parse_json(
    std::string_view json,
    ClassicAchievementTracker& out) {
    if (json.empty() || json.size() > 32768u) {
        return ClassicAchievementsError::invalid_json;
    }
    std::size_t pos = 0u;
    skip_ws(json, pos);
    if (pos >= json.size() || json[pos] != '{') {
        return ClassicAchievementsError::invalid_json;
    }
    ++pos;

    ClassicAchievementTracker parsed;
    bool seen_schema = false;
    bool seen_next = false;
    bool seen_entries = false;
    std::string key;
    std::string str_val;

    while (true) {
        skip_ws(json, pos);
        if (pos < json.size() && json[pos] == '}') {
            ++pos;
            break;
        }
        if (!parse_json_str(json, pos, key)) {
            return ClassicAchievementsError::invalid_json;
        }
        skip_ws(json, pos);
        if (pos >= json.size() || json[pos] != ':') {
            return ClassicAchievementsError::invalid_json;
        }
        ++pos;

        if (key == "schema_version") {
            std::uint64_t ver = 0u;
            if (seen_schema || !parse_json_u64(json, pos, ver) || ver != 1u) {
                return ClassicAchievementsError::invalid_json;
            }
            seen_schema = true;
        } else if (key == "next_unlock_order") {
            if (seen_next || !parse_json_u64(json, pos, parsed.next_unlock_order_) ||
                parsed.next_unlock_order_ == 0u) {
                return ClassicAchievementsError::invalid_json;
            }
            seen_next = true;
        } else if (key == "entries") {
            if (seen_entries) {
                return ClassicAchievementsError::invalid_json;
            }
            skip_ws(json, pos);
            if (pos >= json.size() || json[pos] != '[') {
                return ClassicAchievementsError::invalid_json;
            }
            ++pos;
            std::array<bool, kClassicAchievementCount> seen_item{};
            for (std::size_t idx = 0u; idx < kClassicAchievementCount; ++idx) {
                if (idx != 0u) {
                    skip_ws(json, pos);
                    if (pos >= json.size() || json[pos] != ',') {
                        return ClassicAchievementsError::invalid_json;
                    }
                    ++pos;
                }
                skip_ws(json, pos);
                if (pos >= json.size() || json[pos] != '{') {
                    return ClassicAchievementsError::invalid_json;
                }
                ++pos;

                std::optional<ClassicAchievementId> id{};
                ClassicAchievementProgressEntry e{};
                bool got_unlocked = false, got_prog = false, got_target = false;
                bool got_ts = false, got_order = false;
                while (true) {
                    if (!parse_json_str(json, pos, key)) {
                        return ClassicAchievementsError::invalid_json;
                    }
                    skip_ws(json, pos);
                    if (pos >= json.size() || json[pos] != ':') {
                        return ClassicAchievementsError::invalid_json;
                    }
                    ++pos;
                    if (key == "slug") {
                        if (id.has_value() || !parse_json_str(json, pos, str_val)) {
                            return ClassicAchievementsError::invalid_json;
                        }
                        id = parse_classic_achievement_slug(str_val);
                        if (!id.has_value()) {
                            return ClassicAchievementsError::invalid_json;
                        }
                    } else if (key == "unlocked") {
                        if (got_unlocked || !parse_json_bool(json, pos, e.unlocked)) {
                            return ClassicAchievementsError::invalid_json;
                        }
                        got_unlocked = true;
                    } else if (key == "progress") {
                        std::uint64_t v = 0u;
                        if (got_prog || !parse_json_u64(json, pos, v) ||
                            v > std::numeric_limits<std::uint32_t>::max()) {
                            return ClassicAchievementsError::invalid_json;
                        }
                        e.progress_value = static_cast<std::uint32_t>(v);
                        got_prog = true;
                    } else if (key == "target") {
                        std::uint64_t v = 0u;
                        if (got_target || !parse_json_u64(json, pos, v) ||
                            v > std::numeric_limits<std::uint32_t>::max()) {
                            return ClassicAchievementsError::invalid_json;
                        }
                        e.target_value = static_cast<std::uint32_t>(v);
                        got_target = true;
                    } else if (key == "timestamp_utc") {
                        if (got_ts || !parse_json_u64(json, pos, e.unlocked_timestamp_utc)) {
                            return ClassicAchievementsError::invalid_json;
                        }
                        got_ts = true;
                    } else if (key == "order") {
                        if (got_order || !parse_json_u64(json, pos, e.unlock_order)) {
                            return ClassicAchievementsError::invalid_json;
                        }
                        got_order = true;
                    } else {
                        return ClassicAchievementsError::invalid_json;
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
                    return ClassicAchievementsError::invalid_json;
                }
                if (!id.has_value() || !got_unlocked || !got_prog || !got_target ||
                    !got_ts || !got_order) {
                    return ClassicAchievementsError::invalid_json;
                }
                const std::size_t slot = static_cast<std::size_t>(*id);
                if (seen_item[slot] ||
                    e.target_value != spec_table()[slot].target_value ||
                    e.progress_value > e.target_value ||
                    (e.unlocked && e.progress_value < e.target_value)) {
                    return ClassicAchievementsError::invalid_json;
                }
                seen_item[slot] = true;
                parsed.entries_[slot] = e;
            }
            skip_ws(json, pos);
            if (pos >= json.size() || json[pos] != ']') {
                return ClassicAchievementsError::invalid_json;
            }
            ++pos;
            seen_entries = true;
        } else {
            return ClassicAchievementsError::invalid_json;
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
        return ClassicAchievementsError::invalid_json;
    }

    skip_ws(json, pos);
    if (pos != json.size() || !seen_schema || !seen_next || !seen_entries) {
        return ClassicAchievementsError::invalid_json;
    }
    out = std::move(parsed);
    return ClassicAchievementsError::ok;
}

ClassicAchievementsError ClassicAchievementTracker::save_with_crc_sidecar(
    const std::filesystem::path& data_path) const {
    const std::vector<std::uint8_t> bytes = serialize_binary();
    const std::uint32_t full_crc = classic_achievements_crc32(bytes);
    const std::string sidecar_text =
        "CMJCRC32 " + format_hex_u32(full_crc) + " " + std::to_string(bytes.size()) + "\n";
    const std::vector<std::uint8_t> sidecar_bytes(sidecar_text.begin(), sidecar_text.end());

    const auto err_data = atomic_write_bytes(data_path, bytes);
    if (err_data != ClassicAchievementsError::ok) {
        return err_data;
    }
    return atomic_write_bytes(classic_achievement_crc_sidecar_path(data_path), sidecar_bytes);
}

ClassicAchievementsError ClassicAchievementTracker::load_with_crc_sidecar(
    const std::filesystem::path& data_path,
    bool require_sidecar) {
    try {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(data_path, ec)) {
            return ClassicAchievementsError::io_error;
        }
        std::ifstream in(data_path, std::ios::binary | std::ios::ate);
        if (!in) {
            return ClassicAchievementsError::io_error;
        }
        const auto sz = in.tellg();
        if (sz < 0 || static_cast<std::size_t>(sz) != kExpectedBinaryBytes) {
            return ClassicAchievementsError::invalid_binary;
        }
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(sz));
        in.seekg(0);
        if (!bytes.empty()) {
            in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        }
        if (!in) {
            return ClassicAchievementsError::io_error;
        }

        const auto sidecar_path = classic_achievement_crc_sidecar_path(data_path);
        const bool has_sidecar = std::filesystem::is_regular_file(sidecar_path, ec);
        if (!has_sidecar) {
            if (require_sidecar) {
                return ClassicAchievementsError::sidecar_missing;
            }
        } else {
            std::ifstream sc(sidecar_path, std::ios::binary);
            if (!sc) {
                return ClassicAchievementsError::io_error;
            }
            std::string line((std::istreambuf_iterator<char>(sc)), std::istreambuf_iterator<char>());
            while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) {
                line.pop_back();
            }
            if (line.size() < 19u || line.rfind("CMJCRC32 ", 0u) != 0u || line[17] != ' ') {
                return ClassicAchievementsError::sidecar_mismatch;
            }
            std::uint32_t expected_crc = 0u;
            if (!parse_hex_u32(std::string_view(line).substr(9u, 8u), expected_crc)) {
                return ClassicAchievementsError::sidecar_mismatch;
            }
            std::size_t expected_size = 0u;
            const auto size_str = std::string_view(line).substr(18u);
            const auto res = std::from_chars(size_str.data(), size_str.data() + size_str.size(), expected_size);
            if (res.ec != std::errc{} || res.ptr != size_str.data() + size_str.size() ||
                expected_size != bytes.size() ||
                expected_crc != classic_achievements_crc32(bytes)) {
                return ClassicAchievementsError::sidecar_mismatch;
            }
        }

        ClassicAchievementTracker candidate;
        const auto err = parse_binary(bytes, candidate);
        if (err != ClassicAchievementsError::ok) {
            return err;
        }
        *this = std::move(candidate);
        return ClassicAchievementsError::ok;
    } catch (const std::filesystem::filesystem_error&) {
        return ClassicAchievementsError::io_error;
    } catch (const std::ios_base::failure&) {
        return ClassicAchievementsError::io_error;
    }
}

bool ClassicAchievementTracker::operator==(const ClassicAchievementTracker& other) const noexcept {
    return entries_ == other.entries_ && next_unlock_order_ == other.next_unlock_order_;
}

bool ClassicAchievementTracker::operator!=(const ClassicAchievementTracker& other) const noexcept {
    return !(*this == other);
}

ClassicAchievementsSelfCheckReport run_classic_achievements_self_check() {
    ClassicAchievementsSelfCheckReport rep{};
    std::uint64_t h = 14695981039346656037ULL;
    h = fnv_step(h, "captain.classic.achievements.v1");

    const auto& specs = spec_table();
    for (const auto& spec : specs) {
        if (!spec.title.en.empty() && !spec.description.en.empty() &&
            is_valid_utf8(spec.title.en) && is_valid_utf8(spec.description.en)) {
            ++rep.localized_en_count;
        }
        if (!spec.title.ar.empty() && !spec.description.ar.empty() &&
            is_valid_utf8(spec.title.ar) && is_valid_utf8(spec.description.ar)) {
            ++rep.localized_ar_count;
        }
        if (!spec.title.ja.empty() && !spec.description.ja.empty() &&
            is_valid_utf8(spec.title.ja) && is_valid_utf8(spec.description.ja)) {
            ++rep.localized_ja_count;
        }
        h = fnv_step(h, spec.slug);
        h = fnv_step(h, spec.title.en);
        h = fnv_step(h, spec.title.ar);
        h = fnv_step(h, spec.title.ja);
    }

    ClassicAchievementTracker tracker;
    ClassicAchievementMatchSnapshot full_snap{};
    full_snap.won = true;
    full_snap.home_goals = 5u;
    full_snap.away_goals = 0u;
    full_snap.max_single_player_goals = 3u;
    full_snap.trailed_before_winning = true;
    full_snap.decided_by_extra_time = true;
    full_snap.decided_by_penalties = true;
    full_snap.home_saves = 5u;
    full_snap.home_passes_attempted = 16u;
    full_snap.home_passes_completed = 15u;
    full_snap.home_interceptions = 5u;
    full_snap.home_special_moves = 5u;
    full_snap.home_special_shots = 1u;
    full_snap.substitutions_used = 0u;
    full_snap.campaign_stage_cleared = 34u;
    full_snap.campaign_completed = true;
    full_snap.asian_cup_match_played = true;
    full_snap.asian_cup_final_won = true;
    full_snap.hard_difficulty = true;
    full_snap.tutorial_completed_all = true;
    full_snap.timestamp_utc = 1765100000ULL;

    const auto unlocked = tracker.evaluate_snapshot(full_snap);
    rep.unlocked_all_count = unlocked.size();

    const auto ar_toast = tracker.peek_toast(ClassicLanguage::arabic);
    const auto ar_gallery = tracker.build_gallery_view(ClassicLanguage::arabic);
    rep.rtl_toast_and_gallery_ok =
        ar_toast.visible && ar_toast.right_to_left && !ar_toast.title.empty() &&
        is_valid_utf8(ar_toast.title) &&
        ar_gallery.right_to_left && ar_gallery.items.size() == kClassicAchievementCount &&
        ar_gallery.unlocked_count == kClassicAchievementCount &&
        is_valid_utf8(ar_gallery.summary_line);

    auto bin = tracker.serialize_binary();
    ClassicAchievementTracker roundtrip;
    rep.binary_crc_roundtrip_ok =
        ClassicAchievementTracker::parse_binary(bin, roundtrip) == ClassicAchievementsError::ok &&
        roundtrip == tracker;

    // Flip 1 bit and verify atomic rejection preserves `roundtrip` unchanged.
    bin[15] ^= 0x01u;
    const auto before_corrupt = roundtrip;
    rep.corruption_rejected_atomically =
        ClassicAchievementTracker::parse_binary(bin, roundtrip) ==
            ClassicAchievementsError::checksum_mismatch &&
        roundtrip == before_corrupt;

    // Atomic sidecar write/read in a unique temporary directory (cleaned up cleanly).
    std::error_code ec;
    const auto tmp_dir = std::filesystem::temp_directory_path(ec) / "captain_achv_self_check";
    std::filesystem::create_directories(tmp_dir, ec);
    const auto data_path = tmp_dir / "achievements.bin";
    const auto save_err = tracker.save_with_crc_sidecar(data_path);
    ClassicAchievementTracker loaded;
    const auto load_err = loaded.load_with_crc_sidecar(data_path, true);
    rep.sidecar_roundtrip_ok =
        save_err == ClassicAchievementsError::ok &&
        load_err == ClassicAchievementsError::ok &&
        loaded == tracker;
    std::filesystem::remove(classic_achievement_crc_sidecar_path(data_path), ec);
    std::filesystem::remove(data_path, ec);
    std::filesystem::remove(tmp_dir, ec);

    rep.all_checks_passed =
        rep.localized_en_count == kClassicAchievementCount &&
        rep.localized_ar_count == kClassicAchievementCount &&
        rep.localized_ja_count == kClassicAchievementCount &&
        rep.unlocked_all_count == kClassicAchievementCount &&
        rep.rtl_toast_and_gallery_ok &&
        rep.binary_crc_roundtrip_ok &&
        rep.corruption_rejected_atomically &&
        rep.sidecar_roundtrip_ok;

    h = fnv_u64(h, rep.all_checks_passed ? 1ULL : 0ULL);
    h = fnv_u64(h, rep.unlocked_all_count);
    rep.digest = h;
    return rep;
}

std::string format_classic_achievements_self_check_json(
    const ClassicAchievementsSelfCheckReport& report) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(320u);
    out += "{\"schema\":\"captain.classic.achievements_self_check.v1\",\"all_checks_passed\":";
    out += report.all_checks_passed ? "true" : "false";
    out += ",\"milestone_count\":";
    out += std::to_string(report.milestone_count);
    out += ",\"localized_en_count\":";
    out += std::to_string(report.localized_en_count);
    out += ",\"localized_ar_count\":";
    out += std::to_string(report.localized_ar_count);
    out += ",\"localized_ja_count\":";
    out += std::to_string(report.localized_ja_count);
    out += ",\"unlocked_all_count\":";
    out += std::to_string(report.unlocked_all_count);
    out += ",\"rtl_toast_and_gallery_ok\":";
    out += report.rtl_toast_and_gallery_ok ? "true" : "false";
    out += ",\"binary_crc_roundtrip_ok\":";
    out += report.binary_crc_roundtrip_ok ? "true" : "false";
    out += ",\"corruption_rejected_atomically\":";
    out += report.corruption_rejected_atomically ? "true" : "false";
    out += ",\"sidecar_roundtrip_ok\":";
    out += report.sidecar_roundtrip_ok ? "true" : "false";
    out += ",\"digest\":\"0x";
    for (int b = 15; b >= 0; --b) {
        out.push_back(kHex[(report.digest >> (b * 4)) & 0xfu]);
    }
    out += "\"}";
    return out;
}

std::string run_classic_achievements_self_check_json() {
    return format_classic_achievements_self_check_json(run_classic_achievements_self_check());
}

} // namespace captain
