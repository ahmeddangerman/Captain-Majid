#include "captain/classic_agy_tutorial.hpp"

#include "captain/classic_agy_match_flow.hpp"
#include "captain/classic_agy_match_stats.hpp"
#include "captain/classic_agy_tactics.hpp"
#include "captain/match_runtime.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>

namespace captain {
namespace {

constexpr std::uint8_t kAllLessonsMask = static_cast<std::uint8_t>((1u << kClassicTutorialLessonCount) - 1u);

std::uint8_t lesson_bit(ClassicTutorialLessonId lesson) noexcept {
    const unsigned idx = static_cast<unsigned>(lesson);
    if (idx >= kClassicTutorialLessonCount) {
        return 0u;
    }
    return static_cast<std::uint8_t>(1u << idx);
}

std::size_t popcount_mask(std::uint8_t mask) noexcept {
    std::size_t count = 0u;
    for (std::size_t i = 0u; i < kClassicTutorialLessonCount; ++i) {
        if ((mask & static_cast<std::uint8_t>(1u << i)) != 0u) {
            ++count;
        }
    }
    return count;
}

ClassicTutorialLessonId next_unresolved_lesson(
    std::uint8_t completed_mask,
    std::uint8_t skipped_mask,
    ClassicTutorialLessonId after_lesson) noexcept {
    const std::uint8_t resolved = static_cast<std::uint8_t>(completed_mask | skipped_mask);
    const std::size_t start = (static_cast<std::size_t>(after_lesson) + 1u) % kClassicTutorialLessonCount;
    for (std::size_t offset = 0u; offset < kClassicTutorialLessonCount; ++offset) {
        const std::size_t idx = (start + offset) % kClassicTutorialLessonCount;
        const std::uint8_t bit = static_cast<std::uint8_t>(1u << idx);
        if ((resolved & bit) == 0u) {
            return static_cast<ClassicTutorialLessonId>(idx);
        }
    }
    for (std::size_t offset = 0u; offset < kClassicTutorialLessonCount; ++offset) {
        const std::size_t idx = (start + offset) % kClassicTutorialLessonCount;
        const std::uint8_t bit = static_cast<std::uint8_t>(1u << idx);
        if ((completed_mask & bit) == 0u) {
            return static_cast<ClassicTutorialLessonId>(idx);
        }
    }
    return after_lesson;
}

const std::array<ClassicTutorialLessonSpec, kClassicTutorialLessonCount>& lesson_table() noexcept {
    static const std::array<ClassicTutorialLessonSpec, kClassicTutorialLessonCount> kLessons{{
        {
            ClassicTutorialLessonId::movement,
            "movement",
            {
                "Lesson 1: Movement & Positioning",
                u8"الدرس 1: التحرك والتمركز",
                u8"レッスン1: 移動とポジショニング"
            },
            {
                "Move the ball carrier across open pitch space using the directional keys.",
                u8"حرّك حامل الكرة في المساحة المفتوحة بالملعب باستخدام أسهم الاتجاه.",
                u8"十字キーでボール保持者をピッチ上のスペースへ移動させよう。"
            },
            {
                "Arrows / D-Pad: Move Carrier  |  S / Skip Lesson",
                u8"الأسهم: تحريك اللاعب  |  S: تخطي الدرس",
                u8"十字キー: 移動  |  S: レッスンをスキップ"
            },
            {
                "Movement complete! Open-play control mastered.",
                u8"تم إتقان التحرك والسيطرة على الكرة!",
                u8"移動レッスン達成！オープンプレイ操作を習得しました。"
            }
        },
        {
            ClassicTutorialLessonId::pass,
            "pass",
            {
                "Lesson 2: Pass & Support",
                u8"الدرس 2: التمرير والمساندة",
                u8"レッスン2: パスと連携"
            },
            {
                "Open the action menu, choose Pass, and select an open teammate.",
                u8"افتح قائمة الأوامر واختر التمرير ثم حدد زميلاً متاحاً.",
                u8"コマンドメニューからパスを選び、味方選手へつなごう。"
            },
            {
                "Z / A: Action Menu  ->  Pass  ->  Select Teammate",
                u8"Z / A: قائمة الأوامر  <-  تمرير  <-  اختر الزميل",
                u8"Z / A: コマンド -> パス -> 味方を選択"
            },
            {
                "Pass complete! Crisp ball circulation unlocked.",
                u8"أحسنت! تم تنفيذ التمريرة بنجاح.",
                u8"パスレッスン達成！正確なパスワークが決まりました。"
            }
        },
        {
            ClassicTutorialLessonId::dribble,
            "dribble",
            {
                "Lesson 3: Dribble Breakthrough",
                u8"الدرس 3: المراوغة وتجاوز الخصم",
                u8"レッスン3: ドリブル突破"
            },
            {
                "Choose Dribble in an encounter to push past an opposing defender.",
                u8"اختر المراوغة أثناء المواجهة لتجاوز المدافع المنافس.",
                u8"マッチアップでドリブルを選び、相手DFを突破しよう。"
            },
            {
                "Z / A: Action Menu  ->  Dribble",
                u8"Z / A: قائمة الأوامر  <-  مراوغة",
                u8"Z / A: コマンド -> ドリブル"
            },
            {
                "Dribble complete! Defender beaten cleanly.",
                u8"رائع! نجحت في المراوغة وتجاوز الدفاع.",
                u8"ドリブルレッスン達成！見事な突破です。"
            }
        },
        {
            ClassicTutorialLessonId::tackle_block,
            "tackle_block",
            {
                "Lesson 4: Tackle & Block Defense",
                u8"الدرس 4: الافتكاك والتصدي الدفاعي",
                u8"レッスン4: タックルとブロック"
            },
            {
                "Select Tackle, Intercept, or Block when defending against an opponent.",
                u8"اختر الافتكاك أو الاعتراض أو التصدي عند مواجهة هجمة الخصم.",
                u8"相手の攻撃に対してタックル・パスカット・ブロックを選ぼう。"
            },
            {
                "Defense Prompt: Choose Tackle / Block / Intercept",
                u8"قائمة الدفاع: اختر افتكاك / تصدي / اعتراض",
                u8"守備コマンド: タックル / ブロック / パスカット"
            },
            {
                "Defense complete! Possession challenge executed.",
                u8"عمل دفاعي ممتاز! تم التصدي للهجمة بنجاح.",
                u8"守備レッスン達成！相手の攻撃を止めました。"
            }
        },
        {
            ClassicTutorialLessonId::shoot,
            "shoot",
            {
                "Lesson 5: Shooting & Goal Threat",
                u8"الدرس 5: التسديد نحو المرمى",
                u8"レッスン5: シュートと得点"
            },
            {
                "Advance into range and fire a shot toward the opponent goal.",
                u8"تقدّم نحو منطقة الجزاء وسدّد الكرة باتجاه مرمى الخصم.",
                u8"ゴール前へ進み、相手ゴールへ向かってシュートを撃とう。"
            },
            {
                "Z / A: Action Menu  ->  Shoot",
                u8"Z / A: قائمة الأوامر  <-  تسديد",
                u8"Z / A: コマンド -> シュート"
            },
            {
                "Shot complete! Goal threat applied.",
                u8"تسديدة قوية! أتممت تدريب التسديد نحو المرمى.",
                u8"シュートレッスン達成！ゴールを狙う感覚を掴みました。"
            }
        },
        {
            ClassicTutorialLessonId::special_move,
            "special_move",
            {
                "Lesson 6: Special Move & Guts",
                u8"الدرس 6: الحركة الخاصة وطاقة العزيمة",
                u8"レッスン6: 必殺技とガッツ"
            },
            {
                "Spend Guts to unleash a signature Special Move during a duel or shot.",
                u8"استخدم طاقة العزيمة لإطلاق حركة خاصة مميزة أثناء المواجهة أو التسديد.",
                u8"ガッツを消費して必殺技を発動し、勝負を決めよう。"
            },
            {
                "Special Menu: Select Signature Technique (checks Guts)",
                u8"قائمة المهارات: اختر الحركة الخاصة حسب طاقة العزيمة",
                u8"必殺技メニュー: 消費ガッツを確認して技を選択"
            },
            {
                "Special Move complete! Signature technique unleashed.",
                u8"مذهل! أطلقت الحركة الخاصة بنجاح.",
                u8"必殺技レッスン達成！渾身の一撃が決まりました。"
            }
        },
        {
            ClassicTutorialLessonId::halftime_tactics_subs,
            "halftime_tactics_subs",
            {
                "Lesson 7: Halftime Tactics & Subs",
                u8"الدرس 7: خطط الشوط الثاني والتبديلات",
                u8"レッスン7: ハーフタイム作戦と交代"
            },
            {
                "Adjust team formation/tactics or substitute a tired player at interval.",
                u8"عدّل التشكيلة والخطة أو بدّل لاعباً مرهقاً خلال الاستراحة.",
                u8"ハーフタイムで作戦・フォーメーション変更または選手交代を行おう。"
            },
            {
                "T / Tactics Drawer: Change Formation or Bench Sub",
                u8"T / قائمة الخطط: غيّر التشكيلة أو أجرِ تبديلاً",
                u8"T / 作戦画面: フォーメーション変更または選手交代"
            },
            {
                "Tactics & Subs complete! Squad refreshed for the second half.",
                u8"تم تحديث الخطة والتبديلات بنجاح!",
                u8"作戦・交代レッスン達成！後半へ向けた準備が整いました。"
            }
        },
        {
            ClassicTutorialLessonId::penalty_shootout,
            "penalty_shootout",
            {
                "Lesson 8: Penalty Shootout",
                u8"الدرس 8: ركلات الترجيح",
                u8"レッスン8: PK戦"
            },
            {
                "Choose Left, Center, or Right and strike in a Penalty Shootout.",
                u8"اختر اليسار أو المنتصف أو اليمين وسدّد في ركلات الترجيح.",
                u8"左右中央からコースを選び、PK戦でシュートを決めよう。"
            },
            {
                "Left / Center / Right + Confirm: Shoot / Dive",
                u8"يسار / وسط / يمين + تأكيد: تسديد / قفز الحارس",
                u8"左 / 中央 / 右 + 決定: キック / セーブ"
            },
            {
                "Penalty Shootout complete! All 8 single-player lessons cleared!",
                u8"أحسنت! أكملت جميع دروس اللعب الفردي الثمانية!",
                u8"PK戦レッスン達成！全8つのチュートリアルを制覇しました！"
            }
        }
    }};
    return kLessons;
}

std::string_view pick_trilingual(const ClassicTrilingualText& txt, ClassicLanguage lang) noexcept {
    return text_for_language(txt, lang, true);
}

std::string format_progress_text(std::size_t active_one_based,
                                 std::size_t completed_count,
                                 std::size_t total,
                                 ClassicLanguage lang) {
    const std::string a = std::to_string(active_one_based);
    const std::string c = std::to_string(completed_count);
    const std::string t = std::to_string(total);
    switch (lang) {
    case ClassicLanguage::arabic:
        return std::string(u8"الدرس \u2066") + a + u8"/" + t + u8"\u2069 · المنجز \u2066" + c + u8"/" + t + u8"\u2069";
    case ClassicLanguage::japanese:
        return std::string(u8"レッスン ") + a + "/" + t + u8" · 達成 " + c + "/" + t;
    case ClassicLanguage::english:
    default:
        return "Lesson " + a + "/" + t + " | Completed " + c + "/" + t;
    }
}

std::string format_optional_badge(bool paused, bool completed_all, ClassicLanguage lang) {
    if (completed_all) {
        switch (lang) {
        case ClassicLanguage::arabic: return u8"التدريب الاختياري: مكتمل";
        case ClassicLanguage::japanese: return u8"任意チュートリアル: 完了";
        case ClassicLanguage::english:
        default: return "Optional Tutorial: Complete";
        }
    }
    if (paused) {
        switch (lang) {
        case ClassicLanguage::arabic: return u8"التدريب الاختياري: متوقف مؤقتاً";
        case ClassicLanguage::japanese: return u8"任意チュートリアル: 一時停止";
        case ClassicLanguage::english:
        default: return "Optional Tutorial: Paused";
        }
    }
    switch (lang) {
    case ClassicLanguage::arabic: return u8"التدريب الاختياري (يمكن التخطي بأي وقت)";
    case ClassicLanguage::japanese: return u8"任意チュートリアル (いつでもスキップ可)";
    case ClassicLanguage::english:
    default: return "Optional Tutorial (Skip Anytime)";
    }
}

std::string format_action_hints(bool paused, ClassicLanguage lang) {
    if (paused) {
        switch (lang) {
        case ClassicLanguage::arabic: return u8"R: متابعة التدريب  ·  X: إغلاق";
        case ClassicLanguage::japanese: return u8"R: 再開  ·  X: 閉じる";
        case ClassicLanguage::english:
        default: return "R: Resume Tutorial  |  X: Dismiss";
        }
    }
    switch (lang) {
    case ClassicLanguage::arabic: return u8"S: تخطي الدرس  ·  P: إيقاف مؤقت  ·  Esc: تخطي الكل";
    case ClassicLanguage::japanese: return u8"S: スキップ  ·  P: 一時停止  ·  Esc: すべて終了";
    case ClassicLanguage::english:
    default: return "S: Skip Lesson  |  P: Pause  |  Esc: Skip All";
    }
}

std::string format_visual_text(std::string_view logical, ClassicLanguage lang) {
    if (is_classic_rtl(lang)) {
        return reorder_bidi_visual_line_utf8(logical, true);
    }
    return std::string(logical);
}

bool is_pass_phase(FieldSessionPhase phase) noexcept {
    switch (phase) {
    case FieldSessionPhase::ball_advance_ready:
    case FieldSessionPhase::ball_cell_callback:
    case FieldSessionPhase::ball_arrival_callback:
    case FieldSessionPhase::area_ball_advance_ready:
    case FieldSessionPhase::area_ball_cell_callback:
    case FieldSessionPhase::area_ball_arrival_callback:
    case FieldSessionPhase::area_pass_received:
    case FieldSessionPhase::ordinary_human_pass_target:
    case FieldSessionPhase::ordinary_human_pass_confirmed:
    case FieldSessionPhase::ordinary_pass_prepared:
    case FieldSessionPhase::ordinary_pass_flight_ready:
    case FieldSessionPhase::ordinary_pass_received:
    case FieldSessionPhase::field_one_two_partner:
        return true;
    default:
        return false;
    }
}

bool is_shot_phase(FieldSessionPhase phase) noexcept {
    switch (phase) {
    case FieldSessionPhase::attack_prepared:
    case FieldSessionPhase::shot_approach_ready:
    case FieldSessionPhase::shot_flight_pending:
    case FieldSessionPhase::shot_keeper_entry:
    case FieldSessionPhase::ordinary_return_shot_prepared:
    case FieldSessionPhase::ordinary_return_shot_flight_ready:
    case FieldSessionPhase::ordinary_return_goal_area_shot_prepared:
        return true;
    default:
        return false;
    }
}

bool is_dribble_phase(FieldSessionPhase phase) noexcept {
    switch (phase) {
    case FieldSessionPhase::player_control:
    case FieldSessionPhase::direct_keeper_dribble_result_pending:
        return true;
    default:
        return false;
    }
}

bool is_tackle_block_phase(FieldSessionPhase phase) noexcept {
    switch (phase) {
    case FieldSessionPhase::field_contact_result:
    case FieldSessionPhase::shot_field_complete:
    case FieldSessionPhase::keeper_area_defense_complete:
    case FieldSessionPhase::restart_wall_result_ready:
    case FieldSessionPhase::flight_contact_result:
        return true;
    default:
        return false;
    }
}

bool is_special_phase(FieldSessionPhase phase) noexcept {
    switch (phase) {
    case FieldSessionPhase::special_callback:
    case FieldSessionPhase::keeper_area_special_decided:
    case FieldSessionPhase::keeper_area_special_inspected:
        return true;
    default:
        return false;
    }
}

void skip_ws(std::string_view s, std::size_t& pos) noexcept {
    while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n')) {
        ++pos;
    }
}

bool parse_json_string_literal(std::string_view s, std::size_t& pos, std::string& out) {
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
        if (static_cast<unsigned char>(ch) < 0x20u) {
            return false;
        }
        if (ch == '\\') {
            if (pos >= s.size()) {
                return false;
            }
            const char esc = s[pos++];
            switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            default: return false;
            }
        } else {
            out.push_back(ch);
        }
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

bool parse_json_uint8(std::string_view s, std::size_t& pos, std::uint8_t& out) noexcept {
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
    if (res.ec != std::errc{} || val > 255u) {
        return false;
    }
    out = static_cast<std::uint8_t>(val);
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

bool ClassicTutorialState::is_lesson_completed(ClassicTutorialLessonId lesson) const noexcept {
    return (completed_mask & lesson_bit(lesson)) != 0u;
}

bool ClassicTutorialState::is_lesson_skipped(ClassicTutorialLessonId lesson) const noexcept {
    return (skipped_mask & lesson_bit(lesson)) != 0u;
}

std::size_t ClassicTutorialState::completed_count() const noexcept {
    return popcount_mask(static_cast<std::uint8_t>(completed_mask & kAllLessonsMask));
}

std::size_t ClassicTutorialState::skipped_count() const noexcept {
    return popcount_mask(static_cast<std::uint8_t>(skipped_mask & kAllLessonsMask));
}

bool ClassicTutorialState::all_completed() const noexcept {
    return (completed_mask & kAllLessonsMask) == kAllLessonsMask;
}

bool ClassicTutorialState::all_resolved() const noexcept {
    return ((completed_mask | skipped_mask) & kAllLessonsMask) == kAllLessonsMask;
}

std::uint8_t ClassicTutorialState::completion_percent() const noexcept {
    return static_cast<std::uint8_t>((completed_count() * 100u) / kClassicTutorialLessonCount);
}

const ClassicTutorialLessonSpec& classic_tutorial_lesson_spec(ClassicTutorialLessonId lesson) noexcept {
    const auto& table = lesson_table();
    const std::size_t idx = static_cast<std::size_t>(lesson);
    return table[idx < table.size() ? idx : 0u];
}

std::string_view classic_tutorial_lesson_slug(ClassicTutorialLessonId lesson) noexcept {
    return classic_tutorial_lesson_spec(lesson).slug;
}

std::optional<ClassicTutorialLessonId> parse_classic_tutorial_lesson_slug(std::string_view slug) noexcept {
    for (const auto& spec : lesson_table()) {
        if (spec.slug == slug) {
            return spec.id;
        }
    }
    return std::nullopt;
}

ClassicTutorialState make_optional_classic_tutorial_state() noexcept {
    return ClassicTutorialState{};
}

void start_classic_tutorial(ClassicTutorialState& state,
                            ClassicTutorialLessonId start_at) noexcept {
    if (static_cast<std::size_t>(start_at) >= kClassicTutorialLessonCount) {
        start_at = ClassicTutorialLessonId::movement;
    }
    state.enabled = true;
    state.paused = false;
    state.dismissed_permanently = false;
    state.active_lesson = start_at;
    state.last_completed_toast.reset();
}

void pause_classic_tutorial(ClassicTutorialState& state) noexcept {
    if (state.enabled) {
        state.paused = true;
    }
}

bool resume_classic_tutorial(ClassicTutorialState& state) noexcept {
    if (state.all_completed()) {
        return false;
    }
    state.enabled = true;
    state.paused = false;
    state.dismissed_permanently = false;
    if (state.is_lesson_completed(state.active_lesson) || state.is_lesson_skipped(state.active_lesson)) {
        state.active_lesson = next_unresolved_lesson(
            state.completed_mask, state.skipped_mask, state.active_lesson);
    }
    return true;
}

bool jump_classic_tutorial_lesson(ClassicTutorialState& state, ClassicTutorialLessonId lesson) noexcept {
    if (static_cast<std::size_t>(lesson) >= kClassicTutorialLessonCount) {
        return false;
    }
    state.enabled = true;
    state.paused = false;
    state.dismissed_permanently = false;
    state.active_lesson = lesson;
    state.skipped_mask = static_cast<std::uint8_t>(state.skipped_mask & ~lesson_bit(lesson));
    state.last_completed_toast.reset();
    return true;
}

bool skip_current_classic_tutorial_lesson(ClassicTutorialState& state) noexcept {
    if (!state.enabled) {
        return false;
    }
    const std::uint8_t bit = lesson_bit(state.active_lesson);
    if (!state.is_lesson_completed(state.active_lesson)) {
        state.skipped_mask = static_cast<std::uint8_t>(state.skipped_mask | bit);
    }
    state.last_completed_toast.reset();
    if (state.all_resolved()) {
        state.enabled = false;
        state.paused = false;
        return false;
    }
    state.active_lesson = next_unresolved_lesson(
        state.completed_mask, state.skipped_mask, state.active_lesson);
    return true;
}

void skip_all_classic_tutorial_lessons(ClassicTutorialState& state) noexcept {
    state.enabled = false;
    state.paused = false;
    state.dismissed_permanently = true;
    state.last_completed_toast.reset();
}

void reset_classic_tutorial(ClassicTutorialState& state) noexcept {
    state = ClassicTutorialState{};
}

void clear_classic_tutorial_toast(ClassicTutorialState& state) noexcept {
    state.last_completed_toast.reset();
}

ClassicTutorialObservation extract_tutorial_observation(
    const MatchRuntimeState& before,
    const MatchRuntimeState& after,
    const ClassicMatchStats* stats_before,
    const ClassicMatchStats* stats_after,
    const ClassicMatchFlowState* flow_before,
    const ClassicMatchFlowState* flow_after,
    const ClassicBenchState* bench_before,
    const ClassicBenchState* bench_after) noexcept {
    ClassicTutorialObservation obs{};

    // 1. Movement: home ball carrier (player ID 1..10) moved across pitch or ball cell changed in home open play.
    const std::uint8_t owner = after.session.current.field.ball_owner;
    if (owner >= 1u && owner <= 10u && before.session.current.field.ball_owner == owner) {
        const std::size_t idx = static_cast<std::size_t>(owner - 1u);
        const auto& m_before = before.session.current.field.motion[idx];
        const auto& m_after = after.session.current.field.motion[idx];
        if (m_before.x != m_after.x || m_before.y != m_after.y ||
            before.session.current.field.ball_x != after.session.current.field.ball_x ||
            before.session.current.field.ball_y != after.session.current.field.ball_y ||
            before.session.current.field.ball_cell != after.session.current.field.ball_cell) {
            obs.carrier_moved = true;
        }
    }

    // 2. Pass: stat increment or pass stage/phase transition for home side (side == 0).
    if (stats_before != nullptr && stats_after != nullptr &&
        stats_after->teams[0].passes_attempted > stats_before->teams[0].passes_attempted) {
        obs.pass_initiated = true;
    } else if (after.session.current.field.side == 0u &&
               ((after.pass_stage != MatchPassStage::none && before.pass_stage == MatchPassStage::none) ||
                (is_pass_phase(after.session.phase) && !is_pass_phase(before.session.phase)))) {
        obs.pass_initiated = true;
    } else if (after.session.current.field.side == 0u && after.session.action.has_value() &&
               !before.session.action.has_value() &&
               (after.session.action->action == 1u || after.session.action->action == 3u)) {
        // Action codes 1 (pass) / 3 (one-two) in Classic attack menu.
        obs.pass_initiated = true;
    }

    // 3. Dribble: dribble action chosen by home or travel continuation entered.
    if (after.session.current.field.side == 0u &&
        ((is_dribble_phase(after.session.phase) && !is_dribble_phase(before.session.phase)) ||
         (after.session.action.has_value() && after.session.action->action == 2u &&
          (!before.session.action.has_value() || before.session.action->action != 2u)))) {
        obs.dribble_executed = true;
    }

    // 4. Tackle / Block: defensive interception stat or human defense menu choice confirmed.
    if (stats_before != nullptr && stats_after != nullptr &&
        stats_after->teams[0].interceptions > stats_before->teams[0].interceptions) {
        obs.tackle_or_block_executed = true;
    } else if ((after.session.human_defense_choices.has_value() &&
                !before.session.human_defense_choices.has_value()) ||
               (after.defense_menu.has_value() &&
                after.defense_menu->stage == MatchDefenseStage::choice_confirmed &&
                (!before.defense_menu.has_value() ||
                 before.defense_menu->stage == MatchDefenseStage::polling)) ||
               (after.session.current.field.side == 11u &&
                is_tackle_block_phase(after.session.phase) &&
                !is_tackle_block_phase(before.session.phase))) {
        obs.tackle_or_block_executed = true;
    }

    // 5. Shoot: home shot stat or home shot phase/action entry.
    if (stats_before != nullptr && stats_after != nullptr &&
        stats_after->teams[0].shots > stats_before->teams[0].shots) {
        obs.shot_attempted = true;
    } else if (after.session.current.field.side == 0u &&
               ((is_shot_phase(after.session.phase) && !is_shot_phase(before.session.phase)) ||
                (after.session.action.has_value() && after.session.action->action == 0u &&
                 !before.session.action.has_value()))) {
        obs.shot_attempted = true;
    }

    // 6. Special move: home special-move stat or special move context / area special decision activated.
    if (stats_before != nullptr && stats_after != nullptr &&
        stats_after->teams[0].special_moves > stats_before->teams[0].special_moves) {
        obs.special_move_triggered = true;
    } else if ((after.session.special_move_context.has_value() &&
                !before.session.special_move_context.has_value() &&
                has_special_move_context_data(*after.session.special_move_context)) ||
               (after.session.area_special_decision.has_value() &&
                !before.session.area_special_decision.has_value()) ||
               (is_special_phase(after.session.phase) && !is_special_phase(before.session.phase))) {
        obs.special_move_triggered = true;
    }

    // 7. Halftime tactics & substitutions: home formation/tactic change, restart_tactics completion, or sub used.
    if (after.session.current.field.teams[0].formation != before.session.current.field.teams[0].formation ||
        after.session.current.field.teams[0].defense_tactic != before.session.current.field.teams[0].defense_tactic ||
        (before.session.phase == FieldSessionPhase::restart_tactics &&
         after.session.phase == FieldSessionPhase::restart_options_done) ||
        (bench_before != nullptr && bench_after != nullptr &&
         bench_after->substitutions_used > bench_before->substitutions_used)) {
        obs.tactics_or_sub_applied = true;
    }

    // 8. Penalty shootout: home penalty kick recorded in flow or original_penalty context entered.
    if (flow_after != nullptr && flow_after->penalties.has_value()) {
        const std::uint8_t prev_taken =
            (flow_before != nullptr && flow_before->penalties.has_value())
                ? flow_before->penalties->tally.home_taken
                : 0u;
        if (flow_after->penalties->tally.home_taken > prev_taken) {
            obs.penalty_kick_taken = true;
        }
    } else if (after.session.phase == FieldSessionPhase::penalty_shootout_pending &&
               after.session.original_penalty.has_value() &&
               !before.session.original_penalty.has_value()) {
        obs.penalty_kick_taken = true;
    }

    return obs;
}

bool check_tutorial_lesson_condition(ClassicTutorialLessonId lesson,
                                     const ClassicTutorialObservation& obs) noexcept {
    switch (lesson) {
    case ClassicTutorialLessonId::movement: return obs.carrier_moved;
    case ClassicTutorialLessonId::pass: return obs.pass_initiated;
    case ClassicTutorialLessonId::dribble: return obs.dribble_executed;
    case ClassicTutorialLessonId::tackle_block: return obs.tackle_or_block_executed;
    case ClassicTutorialLessonId::shoot: return obs.shot_attempted;
    case ClassicTutorialLessonId::special_move: return obs.special_move_triggered;
    case ClassicTutorialLessonId::halftime_tactics_subs: return obs.tactics_or_sub_applied;
    case ClassicTutorialLessonId::penalty_shootout: return obs.penalty_kick_taken;
    }
    return false;
}

bool apply_tutorial_observation(ClassicTutorialState& state,
                                const ClassicTutorialObservation& obs) noexcept {
    if (!state.enabled || state.paused || state.all_completed()) {
        return false;
    }
    const ClassicTutorialLessonId active = state.active_lesson;
    if (!check_tutorial_lesson_condition(active, obs)) {
        return false;
    }
    const std::uint8_t bit = lesson_bit(active);
    if ((state.completed_mask & bit) != 0u) {
        return false;
    }
    state.completed_mask = static_cast<std::uint8_t>(state.completed_mask | bit);
    state.skipped_mask = static_cast<std::uint8_t>(state.skipped_mask & ~bit);
    state.last_completed_toast = active;

    if (state.all_completed()) {
        state.enabled = false;
        state.paused = false;
    } else {
        state.active_lesson = next_unresolved_lesson(
            state.completed_mask, state.skipped_mask, active);
    }
    return true;
}

bool observe_classic_tutorial_match_step(
    ClassicTutorialState& state,
    const MatchRuntimeState& before,
    const MatchRuntimeState& after,
    const ClassicMatchStats* stats_before,
    const ClassicMatchStats* stats_after,
    const ClassicMatchFlowState* flow_before,
    const ClassicMatchFlowState* flow_after,
    const ClassicBenchState* bench_before,
    const ClassicBenchState* bench_after) noexcept {
    const auto obs = extract_tutorial_observation(
        before, after, stats_before, stats_after, flow_before, flow_after, bench_before, bench_after);
    return apply_tutorial_observation(state, obs);
}

ClassicTutorialView build_classic_tutorial_view(const ClassicTutorialState& state,
                                                ClassicLanguage language) {
    ClassicTutorialView view{};
    view.visible = state.enabled || state.last_completed_toast.has_value();
    view.right_to_left = is_classic_rtl(language);
    view.paused = state.paused;
    view.completed_all = state.all_completed();
    view.current_completed = state.is_lesson_completed(state.active_lesson);
    view.current_skipped = state.is_lesson_skipped(state.active_lesson);
    view.lesson_index = static_cast<std::size_t>(state.active_lesson);
    view.total_lessons = kClassicTutorialLessonCount;
    view.completed_count = state.completed_count();
    view.skipped_count = state.skipped_count();
    view.completion_percent = state.completion_percent();
    view.lesson_id = state.active_lesson;

    const auto& spec = classic_tutorial_lesson_spec(state.active_lesson);
    view.optional_badge = format_visual_text(
        format_optional_badge(state.paused, view.completed_all, language), language);
    view.progress_label = format_visual_text(
        format_progress_text(view.lesson_index + 1u, view.completed_count, view.total_lessons, language),
        language);
    view.title = format_visual_text(pick_trilingual(spec.title, language), language);
    view.objective = format_visual_text(pick_trilingual(spec.objective, language), language);
    view.controls_hint = format_visual_text(pick_trilingual(spec.controls_hint, language), language);
    view.action_hints = format_visual_text(format_action_hints(state.paused, language), language);
    if (state.last_completed_toast.has_value()) {
        const auto& toast_spec = classic_tutorial_lesson_spec(*state.last_completed_toast);
        view.status_toast = format_visual_text(
            pick_trilingual(toast_spec.success_toast, language), language);
    }
    return view;
}

std::string serialize_classic_tutorial_state_json(const ClassicTutorialState& state) {
    std::string out = "{\"schema_version\":1,\"enabled\":";
    out += state.enabled ? "true" : "false";
    out += ",\"paused\":";
    out += state.paused ? "true" : "false";
    out += ",\"dismissed_permanently\":";
    out += state.dismissed_permanently ? "true" : "false";
    out += ",\"active_lesson\":\"";
    out += classic_tutorial_lesson_slug(state.active_lesson);
    out += "\",\"completed_mask\":";
    out += std::to_string(static_cast<unsigned>(state.completed_mask & kAllLessonsMask));
    out += ",\"skipped_mask\":";
    out += std::to_string(static_cast<unsigned>(state.skipped_mask & kAllLessonsMask));
    out += "}";
    return out;
}

ClassicTutorialError parse_classic_tutorial_state_json(std::string_view json,
                                                       ClassicTutorialState& out) noexcept {
    if (json.empty() || json.size() > 4096u) {
        return ClassicTutorialError::invalid_json;
    }
    std::size_t pos = 0u;
    skip_ws(json, pos);
    if (pos >= json.size() || json[pos] != '{') {
        return ClassicTutorialError::invalid_json;
    }
    ++pos;

    ClassicTutorialState candidate{};
    bool seen_schema = false;
    bool seen_enabled = false;
    bool seen_paused = false;
    bool seen_dismissed = false;
    bool seen_active = false;
    bool seen_completed = false;
    bool seen_skipped = false;

    std::string key;
    std::string str_val;
    while (true) {
        skip_ws(json, pos);
        if (pos < json.size() && json[pos] == '}') {
            ++pos;
            break;
        }
        if (!parse_json_string_literal(json, pos, key)) {
            return ClassicTutorialError::invalid_json;
        }
        skip_ws(json, pos);
        if (pos >= json.size() || json[pos] != ':') {
            return ClassicTutorialError::invalid_json;
        }
        ++pos;

        if (key == "schema_version") {
            if (seen_schema) return ClassicTutorialError::invalid_json;
            std::uint8_t ver = 0u;
            if (!parse_json_uint8(json, pos, ver) || ver != 1u) {
                return ClassicTutorialError::invalid_json;
            }
            seen_schema = true;
        } else if (key == "enabled") {
            if (seen_enabled || !parse_json_bool(json, pos, candidate.enabled)) {
                return ClassicTutorialError::invalid_json;
            }
            seen_enabled = true;
        } else if (key == "paused") {
            if (seen_paused || !parse_json_bool(json, pos, candidate.paused)) {
                return ClassicTutorialError::invalid_json;
            }
            seen_paused = true;
        } else if (key == "dismissed_permanently") {
            if (seen_dismissed || !parse_json_bool(json, pos, candidate.dismissed_permanently)) {
                return ClassicTutorialError::invalid_json;
            }
            seen_dismissed = true;
        } else if (key == "active_lesson") {
            if (seen_active || !parse_json_string_literal(json, pos, str_val)) {
                return ClassicTutorialError::invalid_json;
            }
            const auto parsed = parse_classic_tutorial_lesson_slug(str_val);
            if (!parsed.has_value()) {
                return ClassicTutorialError::invalid_lesson;
            }
            candidate.active_lesson = *parsed;
            seen_active = true;
        } else if (key == "completed_mask") {
            if (seen_completed || !parse_json_uint8(json, pos, candidate.completed_mask)) {
                return ClassicTutorialError::invalid_json;
            }
            seen_completed = true;
        } else if (key == "skipped_mask") {
            if (seen_skipped || !parse_json_uint8(json, pos, candidate.skipped_mask)) {
                return ClassicTutorialError::invalid_json;
            }
            seen_skipped = true;
        } else {
            return ClassicTutorialError::invalid_json;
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
        return ClassicTutorialError::invalid_json;
    }
    skip_ws(json, pos);
    if (pos != json.size()) {
        return ClassicTutorialError::invalid_json;
    }
    if (!seen_schema || !seen_enabled || !seen_paused || !seen_dismissed ||
        !seen_active || !seen_completed || !seen_skipped) {
        return ClassicTutorialError::invalid_json;
    }
    candidate.completed_mask &= kAllLessonsMask;
    candidate.skipped_mask &= static_cast<std::uint8_t>(kAllLessonsMask & ~candidate.completed_mask);
    out = candidate;
    return ClassicTutorialError::ok;
}

ClassicTutorialSelfCheckReport run_classic_tutorial_self_check() {
    ClassicTutorialSelfCheckReport rep{};
    std::uint64_t h = 14695981039346656037ULL;
    h = fnv_step(h, "captain.classic.tutorial.v1");

    const auto defaults = make_optional_classic_tutorial_state();
    rep.optional_default_off = !defaults.enabled && !defaults.paused && defaults.completed_count() == 0u;

    for (std::size_t i = 0u; i < kClassicTutorialLessonCount; ++i) {
        const auto id = static_cast<ClassicTutorialLessonId>(i);
        const auto& spec = classic_tutorial_lesson_spec(id);
        if (!spec.title.en.empty() && !spec.objective.en.empty() &&
            !spec.controls_hint.en.empty() && !spec.success_toast.en.empty() &&
            is_valid_utf8(spec.title.en) && is_valid_utf8(spec.objective.en)) {
            ++rep.localized_en_count;
        }
        if (!spec.title.ar.empty() && !spec.objective.ar.empty() &&
            !spec.controls_hint.ar.empty() && !spec.success_toast.ar.empty() &&
            is_valid_utf8(spec.title.ar) && is_valid_utf8(spec.objective.ar)) {
            ++rep.localized_ar_count;
        }
        if (!spec.title.ja.empty() && !spec.objective.ja.empty() &&
            !spec.controls_hint.ja.empty() && !spec.success_toast.ja.empty() &&
            is_valid_utf8(spec.title.ja) && is_valid_utf8(spec.objective.ja)) {
            ++rep.localized_ja_count;
        }

        ClassicTutorialState probe = defaults;
        start_classic_tutorial(probe, id);
        const auto ar_view = build_classic_tutorial_view(probe, ClassicLanguage::arabic);
        if (ar_view.right_to_left && !ar_view.title.empty() && !ar_view.progress_label.empty() &&
            is_valid_utf8(ar_view.title) && is_valid_utf8(ar_view.progress_label)) {
            ++rep.rtl_valid_count;
        }

        ClassicTutorialObservation obs{};
        switch (id) {
        case ClassicTutorialLessonId::movement: obs.carrier_moved = true; break;
        case ClassicTutorialLessonId::pass: obs.pass_initiated = true; break;
        case ClassicTutorialLessonId::dribble: obs.dribble_executed = true; break;
        case ClassicTutorialLessonId::tackle_block: obs.tackle_or_block_executed = true; break;
        case ClassicTutorialLessonId::shoot: obs.shot_attempted = true; break;
        case ClassicTutorialLessonId::special_move: obs.special_move_triggered = true; break;
        case ClassicTutorialLessonId::halftime_tactics_subs: obs.tactics_or_sub_applied = true; break;
        case ClassicTutorialLessonId::penalty_shootout: obs.penalty_kick_taken = true; break;
        }
        if (apply_tutorial_observation(probe, obs) && probe.is_lesson_completed(id)) {
            ++rep.match_check_passed_count;
        }
        h = fnv_step(h, spec.slug);
        h = fnv_step(h, spec.title.en);
        h = fnv_step(h, spec.title.ar);
        h = fnv_step(h, spec.title.ja);
    }

    ClassicTutorialState flow = defaults;
    start_classic_tutorial(flow, ClassicTutorialLessonId::movement);
    const bool skipped_one = skip_current_classic_tutorial_lesson(flow);
    pause_classic_tutorial(flow);
    const bool paused_ok = flow.paused && flow.active_lesson == ClassicTutorialLessonId::pass;
    const bool resumed_ok = resume_classic_tutorial(flow) && !flow.paused &&
                            flow.active_lesson == ClassicTutorialLessonId::pass;
    rep.skip_resume_verified = skipped_one && paused_ok && resumed_ok && flow.skipped_count() == 1u;

    const std::string json = serialize_classic_tutorial_state_json(flow);
    ClassicTutorialState roundtrip{};
    rep.json_roundtrip_verified =
        parse_classic_tutorial_state_json(json, roundtrip) == ClassicTutorialError::ok &&
        roundtrip.enabled == flow.enabled &&
        roundtrip.paused == flow.paused &&
        roundtrip.active_lesson == flow.active_lesson &&
        roundtrip.completed_mask == flow.completed_mask &&
        roundtrip.skipped_mask == flow.skipped_mask;

    rep.all_checks_passed =
        rep.optional_default_off &&
        rep.localized_en_count == kClassicTutorialLessonCount &&
        rep.localized_ar_count == kClassicTutorialLessonCount &&
        rep.localized_ja_count == kClassicTutorialLessonCount &&
        rep.rtl_valid_count == kClassicTutorialLessonCount &&
        rep.match_check_passed_count == kClassicTutorialLessonCount &&
        rep.skip_resume_verified &&
        rep.json_roundtrip_verified;

    h = fnv_u64(h, rep.all_checks_passed ? 1ULL : 0ULL);
    h = fnv_u64(h, rep.localized_ar_count);
    h = fnv_u64(h, rep.match_check_passed_count);
    rep.digest = h;
    return rep;
}

std::string format_classic_tutorial_self_check_json(const ClassicTutorialSelfCheckReport& report) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(320u);
    out += "{\"schema\":\"captain.classic.tutorial_self_check.v1\",\"all_checks_passed\":";
    out += report.all_checks_passed ? "true" : "false";
    out += ",\"lesson_count\":";
    out += std::to_string(report.lesson_count);
    out += ",\"localized_en_count\":";
    out += std::to_string(report.localized_en_count);
    out += ",\"localized_ar_count\":";
    out += std::to_string(report.localized_ar_count);
    out += ",\"localized_ja_count\":";
    out += std::to_string(report.localized_ja_count);
    out += ",\"rtl_valid_count\":";
    out += std::to_string(report.rtl_valid_count);
    out += ",\"match_check_passed_count\":";
    out += std::to_string(report.match_check_passed_count);
    out += ",\"optional_default_off\":";
    out += report.optional_default_off ? "true" : "false";
    out += ",\"skip_resume_verified\":";
    out += report.skip_resume_verified ? "true" : "false";
    out += ",\"json_roundtrip_verified\":";
    out += report.json_roundtrip_verified ? "true" : "false";
    out += ",\"digest\":\"0x";
    for (int b = 15; b >= 0; --b) {
        out.push_back(kHex[(report.digest >> (b * 4)) & 0xfu]);
    }
    out += "\"}";
    return out;
}

std::string run_classic_tutorial_self_check_json() {
    return format_classic_tutorial_self_check_json(run_classic_tutorial_self_check());
}

} // namespace captain
