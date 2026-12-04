#include "captain/classic_localization.hpp"
#include "captain/phase_session.hpp"

#include <array>
#include <algorithm>
#include <utility>

namespace captain {
namespace {

constexpr std::wstring_view pick(ClassicLanguage language,
                                 std::wstring_view en,
                                 std::wstring_view ar,
                                 std::wstring_view ja) noexcept {
    const auto idx = static_cast<unsigned>(language);
    if (idx == 1u) return ar;
    if (idx == 2u) return ja;
    return en;
}

char ascii_lower(char c) noexcept {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

std::wstring ltr_number(std::uint64_t value, bool rtl) {
    auto digits = std::to_wstring(value);
    return rtl ? (L"\u200e" + digits + L"\u200e") : digits;
}

} // namespace

std::optional<ClassicLanguage> parse_classic_language(std::string_view code) {
    std::string normalized;
    normalized.reserve(code.size());
    for (char c : code) normalized.push_back(ascii_lower(c));
    if (normalized == "en" || normalized == "english") return ClassicLanguage::english;
    if (normalized == "ar" || normalized == "arabic") return ClassicLanguage::arabic;
    if (normalized == "ja" || normalized == "jp" || normalized == "japanese") return ClassicLanguage::japanese;
    return std::nullopt;
}

std::optional<ClassicLanguage> parse_classic_language(std::wstring_view code) {
    std::string narrow;
    narrow.reserve(code.size());
    for (wchar_t c : code) {
        if (c > 127) return std::nullopt;
        narrow.push_back(static_cast<char>(c));
    }
    return parse_classic_language(std::string_view{narrow});
}

ClassicChromeText classic_chrome_text(ClassicLanguage language) {
    ClassicChromeText out{};
    out.right_to_left = is_classic_rtl(language);
    out.game_title = pick(language,
        L"Captain Majid",
        L"الكابتن ماجد",
        L"キャプテン翼II");
    out.live_subtitle = pick(language,
        L"Classic Mode (Development)",
        L"الطور الكلاسيكي (نسخة التطوير)",
        L"クラシックモード（開発版）");
    out.replay_subtitle = pick(language,
        L"Classic Replay",
        L"إعادة المباراة الكلاسيكية",
        L"クラシックリプレイ");
    out.clock_prefix = pick(language,
        L"Clock",
        L"الوقت",
        L"残り時間");
    out.open_play_controls = pick(language,
        L"Arrow keys  Move player\nZ  Confirm\nX  Menu / back\nSpace  Pause",
        L"الأسهم  تحريك اللاعب\nZ  تأكيد\nX  القائمة / رجوع\nSpace  إيقاف مؤقت",
        L"矢印キー  移動\nZ  決定\nX  コマンド / 戻る\nSpace  一時停止");
    out.menu_controls = pick(language,
        L"Arrow keys  Choose in menus\nZ  Confirm\nX  Menu / back\nSpace  Pause",
        L"الأسهم  الاختيار من القائمة\nZ  تأكيد\nX  القائمة / رجوع\nSpace  إيقاف مؤقت",
        L"矢印キー  コマンド選択\nZ  決定\nX  戻る\nSpace  一時停止");
    out.replay_controls = pick(language,
        L"Space  Play / pause\nUp / Down  Step\nLeft / Right  Skip one second\nPage Up / Down  Match events\nHome / End  Start / finish",
        L"Space  تشغيل / إيقاف\nأعلى / أسفل  خطوة\nيمين / يسار  تخطي ثانية\nPage Up / Down  أحداث المباراة\nHome / End  البداية / النهاية",
        L"Space  再生 / 停止\n上 / 下  1ステップ\n左 / 右  1秒スキップ\nPage Up / Down  イベント移動\nHome / End  最初 / 最後");
    out.pass_target_help = pick(language,
        L"Move the gold target, then press Z.\nX returns to the action menu.",
        L"حرّك المؤشر الذهبي ثم اضغط Z للتمرير.\nاضغط X للعودة إلى القائمة.",
        L"黄色いカーソルを動かして Z でパス。\nX でコマンド選択に戻る。");
    out.teammate_chooser_help = pick(language,
        L"Up / down to select a teammate.\nZ confirms, X returns.",
        L"أعلى / أسفل لاختيار زميل.\nاضغط Z للتأكيد أو X للرجوع.",
        L"上 / 下で味方を選択。\nZ で決定、X で戻る。");
    out.defenders_set_prompt = pick(language,
        L"Defenders set. Press Z to continue.",
        L"تم تحديد الدفاع. اضغط Z للمتابعة.",
        L"ディフェンス決定。Z で続行。");
    out.confirm_each_choice_hint = pick(language,
        L"Z confirms each choice.",
        L"اضغط Z لتأكيد كل اختيار.",
        L"Z で各選択を決定。");
    out.checkpoint_hint = pick(language,
        L"F5 saves a checkpoint",
        L"اضغط F5 لحفظ نقطة استعادة",
        L"F5 でチェックポイント保存");
    out.legend_line = pick(language,
        L"Blue: home    Red: opponent    White square: your player",
        L"الأزرق: فريقك    الأحمر: الخصم    المربع الأبيض: لاعبك الحالي",
        L"青：味方    赤：相手    白枠：操作中の選手");
    out.placeholder_Subline = pick(language,
        L"Original animation and timing pending",
        L"الرسوم المتحركة والتوقيت الأصلي قيد الاستكمال",
        L"原作演出・タイミングは未実装");
    return out;
}

std::wstring_view classic_banner_text(ClassicBannerKind kind, ClassicLanguage language) {
    switch (kind) {
    case ClassicBannerKind::play_in_progress:
        return pick(language, L"Play in progress", L"اللعب جارٍ", L"試合進行中");
    case ClassicBannerKind::kickoff:
        return pick(language, L"Kickoff", L"ضربة البداية", L"キックオフ");
    case ClassicBannerKind::your_possession:
        return pick(language, L"Your possession", L"الكرة مع فريقك", L"味方ボール");
    case ClassicBannerKind::opponent_possession:
        return pick(language, L"Opponent possession", L"الكرة مع الخصم", L"相手ボール");
    case ClassicBannerKind::choose_action:
        return pick(language, L"Choose an action", L"اختر إجراءً", L"コマンドを選択");
    case ClassicBannerKind::choose_pass_target:
        return pick(language, L"Choose a pass target", L"اختر موقع التمرير", L"パス先を選択");
    case ClassicBannerKind::choose_teammate:
        return pick(language, L"Choose a teammate", L"اختر زميلًا", L"パス相手を選択");
    case ClassicBannerKind::choose_defense:
        return pick(language, L"Choose a defense", L"اختر خطة الدفاع", L"ディフェンス選択");
    case ClassicBannerKind::choose_keeper_action:
        return pick(language, L"Choose a goalkeeper action", L"اختر تصدي الحارس", L"キーパーコマンド選択");
    case ClassicBannerKind::shot_placeholder:
        return pick(language, L"Shot presentation placeholder", L"مشهد التسديدة (مؤقت)", L"シュート演出（仮）");
    case ClassicBannerKind::defender_placeholder:
        return pick(language, L"Defender announcement placeholder", L"إعلان المدافع (مؤقت)", L"ディフェンダー表示（仮）");
    case ClassicBannerKind::goal:
        return pick(language, L"Goal!", L"هدف!", L"ゴール！");
    case ClassicBannerKind::halftime:
        return pick(language, L"Halftime", L"نهاية الشوط الأول", L"ハーフタイム");
    case ClassicBannerKind::full_time:
        return pick(language, L"Full Time", L"نهاية المباراة", L"試合終了");
    case ClassicBannerKind::paused:
        return pick(language, L"Paused", L"إيقاف مؤقت", L"一時停止");
    case ClassicBannerKind::play_stopped:
        return pick(language, L"Play stopped", L"توقف اللعب", L"進行停止");
    case ClassicBannerKind::replay_playing:
        return pick(language, L"Playing", L"جاري التشغيل", L"再生中");
    case ClassicBannerKind::replay_paused:
        return pick(language, L"Paused", L"متوقف مؤقتًا", L"一時停止中");
    case ClassicBannerKind::replay_ended:
        return pick(language, L"End of recording", L"نهاية التسجيل", L"記録終了");
    case ClassicBannerKind::restart_comparison:
        return pick(language,L"Free-kick comparison",L"مقارنة الركلة الحرة",L"フリーキックの判定");
    case ClassicBannerKind::restart_result:
        return pick(language,L"Free-kick result",L"نتيجة الركلة الحرة",L"フリーキックの結果");
    case ClassicBannerKind::restart_editor_options:
        return pick(language,L"Edit player positions",L"تعديل مواقع اللاعبين",L"選手の配置");
    case ClassicBannerKind::restart_editor_player:
        return pick(language,L"Choose a home player",L"اختر لاعبًا من فريقك",L"味方選手を選択");
    case ClassicBannerKind::restart_editor_move:
        return pick(language,L"Move player",L"حرّك اللاعب",L"選手を移動");
    case ClassicBannerKind::restart_options:
        return pick(language,L"Restart options",L"خيارات استئناف اللعب",L"再開メニュー");
    case ClassicBannerKind::restart_tactics:
        return pick(language,L"Team tactics",L"خطط الفريق",L"チーム戦術");
    case ClassicBannerKind::choose_move:
        return pick(language,L"Choose a move",L"اختر الحركة",L"技を選択");
    case ClassicBannerKind::insufficient_stamina:
        return pick(language,L"Not enough stamina",L"الطاقة غير كافية",L"ガッツが足りない");
    }
    return pick(language, L"Play in progress", L"اللعب جارٍ", L"試合進行中");
}

std::wstring_view classic_direction_label(ClassicDirectionSlot slot, ClassicLanguage language) {
    switch (slot) {
    case ClassicDirectionSlot::right:
        return pick(language, L"Right", L"يمين", L"右");
    case ClassicDirectionSlot::left:
        return pick(language, L"Left", L"يسار", L"左");
    case ClassicDirectionSlot::down:
        return pick(language, L"Down", L"أسفل", L"下");
    case ClassicDirectionSlot::up:
        return pick(language, L"Up", L"أعلى", L"上");
    }
    return pick(language, L"Right", L"يمين", L"右");
}

std::wstring classic_special_move_label(unsigned ordinal,ClassicLanguage language) {
    if(!ordinal)return std::wstring(pick(language,L"Normal move",L"حركة عادية",L"通常の技"));
    return std::wstring(pick(language,L"Special move ",L"حركة خاصة ",L"必殺技 "))+
        ltr_number(ordinal,is_classic_rtl(language));
}
std::wstring_view classic_special_move_help(ClassicLanguage language) {
    return pick(language,L"Up / Down  Choose a move\nZ  Confirm\nX  Back",
        L"أعلى / أسفل  اختر الحركة\nZ  تأكيد\nX  رجوع",L"上 / 下  技を選択\nZ  決定\nX  戻る");
}

std::wstring classic_action_label(ClassicActionMenuKind menu, std::uint8_t action_code, ClassicLanguage language) {
    if (action_code == 255u) {
        return std::wstring(pick(language, L"Unavailable", L"غير متاح", L"選択不可"));
    }
    switch (menu) {
    case ClassicActionMenuKind::attack:
        switch (action_code) {
        case 0: return std::wstring(pick(language, L"Shot", L"تسديدة", L"シュート"));
        case 1: return std::wstring(pick(language, L"Pass", L"تمريرة", L"パス"));
        case 2: return std::wstring(pick(language, L"Dribble", L"مراوغة", L"ドリブル"));
        case 3: return std::wstring(pick(language, L"One-Two", L"هجمة ثنائية (ون-تو)", L"ワンツー"));
        case 4: return std::wstring(pick(language, L"Clear", L"تشتيت", L"クリア"));
        case 5: return std::wstring(pick(language, L"Volley / Header", L"تسديدة مباشرة", L"ダイレクト"));
        case 6: return std::wstring(pick(language, L"Special Move", L"حركة خاصة", L"必殺技"));
        default: break;
        }
        break;
    case ClassicActionMenuKind::keeper_save:
        switch (action_code) {
        case 0: return std::wstring(pick(language, L"Catch", L"إمساك الكرة", L"キャッチ"));
        case 1: return std::wstring(pick(language, L"Punch", L"إبعاد بالقبضة", L"パンチング"));
        case 2: return std::wstring(pick(language, L"Special Save", L"تصدٍ خاص", L"必殺セービング"));
        default: break;
        }
        break;
    case ClassicActionMenuKind::field_defense:
        switch (action_code) {
        case 0: return std::wstring(pick(language, L"Tackle", L"زحلقة (افتكاك)", L"タックル"));
        case 1: return std::wstring(pick(language, L"Intercept", L"قطع التمريرة", L"パスカット"));
        case 2: return std::wstring(pick(language, L"Block", L"اعتراض (صد)", L"ブロック"));
        case 6: return std::wstring(pick(language, L"Do Nothing", L"عدم التدخل", L"なにもしない"));
        default: break;
        }
        break;
    case ClassicActionMenuKind::area_field_defense:
        switch (action_code) {
        case 2: return std::wstring(pick(language, L"Intercept", L"قطع التمريرة", L"パスカット"));
        case 3: return std::wstring(pick(language, L"Block", L"اعتراض التسديدة", L"ブロック"));
        case 5: return std::wstring(pick(language, L"Mark / Clear", L"تغطية / تشتيت", L"マーク"));
        case 6: return std::wstring(pick(language, L"Do Nothing", L"عدم التدخل", L"なにもしない"));
        default: break;
        }
        break;
    case ClassicActionMenuKind::area_keeper_defense:
        switch (action_code) {
        case 3: return std::wstring(pick(language, L"Charge Out", L"خروج الحارس", L"とびだす"));
        case 4: return std::wstring(pick(language, L"Stay in Goal", L"البقاء في المرمى", L"キーパー待機"));
        case 5: return std::wstring(pick(language, L"Anticipate Dribble", L"توقّع المراوغة", L"ドリブルに備える"));
        case 6: return std::wstring(pick(language, L"Anticipate Shot", L"توقّع التسديد", L"シュートに備える"));
        default: break;
        }
        break;
    }
    const bool rtl = is_classic_rtl(language);
    std::wstring fallback(pick(language, L"Action ", L"إجراء ", L"アクション "));
    fallback += ltr_number(action_code, rtl);
    return fallback;
}

std::wstring classic_restart_style_text(unsigned style, ClassicLanguage language) {
    return std::wstring(pick(language,L"Style ",L"أسلوب ",L"方式 ")) + ltr_number(style,is_classic_rtl(language));
}
std::wstring_view classic_restart_editor_option_text(bool done,ClassicLanguage language) {
    return done ? pick(language,L"Done",L"انتهيت",L"完了") :
                  pick(language,L"Move players",L"تحريك اللاعبين",L"選手を移動");
}
std::wstring_view classic_restart_editor_help(ClassicBannerKind stage,ClassicLanguage language) {
    switch(stage) {
    case ClassicBannerKind::restart_editor_options:
        return pick(language,L"Up / down  Choose\nZ  Confirm\nSpace  Pause",
            L"أعلى / أسفل  اختيار\nZ  تأكيد\nSpace  إيقاف مؤقت",
            L"上下キー  選択\nZ  決定\nSpace  一時停止");
    case ClassicBannerKind::restart_editor_player:
        return pick(language,L"Arrow keys  Move target\nZ  Select player\nX  Options\nSpace  Pause",
            L"الأسهم  تحريك المؤشر\nZ  اختيار اللاعب\nX  الخيارات\nSpace  إيقاف مؤقت",
            L"矢印キー  カーソル移動\nZ  選手を選択\nX  メニュー\nSpace  一時停止");
    case ClassicBannerKind::restart_editor_move:
        return pick(language,L"Arrow keys  Move player\nZ  Keep position\nX  Cancel move\nSpace  Pause",
            L"الأسهم  تحريك اللاعب\nZ  تثبيت الموقع\nX  إلغاء التحريك\nSpace  إيقاف مؤقت",
            L"矢印キー  選手を移動\nZ  位置を確定\nX  移動を取り消す\nSpace  一時停止");
    default:return L"";
    }
}
std::wstring_view classic_restart_editor_empty_text(ClassicLanguage language) {
    return pick(language,L"No selectable player",L"لا يمكن اختيار لاعب هنا",L"選択できる選手がいません");
}
std::wstring classic_restart_editor_move_text(std::uint8_t player_id,ClassicLanguage language) {
    if(language==ClassicLanguage::japanese)return L"選手"+ltr_number(player_id,false)+L"を移動";
    return std::wstring(classic_banner_text(ClassicBannerKind::restart_editor_move,language))+L" "+
           ltr_number(player_id,is_classic_rtl(language));
}
std::wstring_view classic_restart_option_text(bool tactics,ClassicLanguage language) {
    return tactics ? pick(language,L"Team tactics",L"خطط الفريق",L"チーム戦術") :
                     pick(language,L"Continue",L"متابعة",L"続ける");
}
std::wstring_view classic_restart_tactics_notice(ClassicLanguage language) {
    return pick(language,L"This menu is not available yet.",L"هذه القائمة غير متاحة حاليًا.",L"このメニューはまだ利用できません。");
}
std::wstring classic_restart_duel_text(std::uint8_t attack,std::uint8_t keeper,
                                     std::optional<std::uint8_t> result,ClassicLanguage language) {
    const auto rtl=is_classic_rtl(language);
    auto text=std::wstring(pick(language,L"Attack: ",L"الهجوم: ",L"攻撃: "))+ltr_number(attack,rtl);
    text+=std::wstring(pick(language,L"\nKeeper: ",L"\nالحارس: ",L"\nキーパー: "))+ltr_number(keeper,rtl);
    if(result)text+=std::wstring(pick(language,L"\nResult: ",L"\nالنتيجة: ",L"\n結果: "))+ltr_number(*result,rtl);
    return text;
}

std::wstring classic_clock_text(std::uint16_t remaining, ClassicLanguage language) {
    const bool rtl = is_classic_rtl(language);
    std::wstring label(classic_chrome_text(language).clock_prefix);
    label += L"  ";
    label += ltr_number(remaining, rtl);
    return label;
}

std::wstring classic_score_text(std::optional<std::uint8_t> home_goals,
                                std::optional<std::uint8_t> away_goals,
                                ClassicLanguage language) {
    if (!home_goals || !away_goals) {
        return L"?  :  ?";
    }
    const bool rtl = is_classic_rtl(language);
    // In RTL layout, home team sits on the right side of the scoreline, matching Practice RTL convention.
    const auto left_num = rtl ? *away_goals : *home_goals;
    const auto right_num = rtl ? *home_goals : *away_goals;
    return ltr_number(left_num, rtl) + L"  :  " + ltr_number(right_num, rtl);
}

std::wstring classic_controlled_player_text(std::uint8_t player_id, bool ball_carrier, ClassicLanguage language) {
    const bool rtl = is_classic_rtl(language);
    const auto num = ltr_number(player_id, rtl);
    if (language == ClassicLanguage::arabic) {
        return L"تتحكم باللاعب " + num + (ball_carrier ? L" (حامل الكرة)" : L" (مدافع)");
    }
    if (language == ClassicLanguage::japanese) {
        return L"操作選手 " + num + (ball_carrier ? L"（ボール保持）" : L"（ディフェンス）");
    }
    return L"You control player " + num + (ball_carrier ? L" (ball carrier)" : L" (defender)");
}

std::wstring classic_player_slot_text(std::uint8_t player_id, ClassicLanguage language) {
    if (player_id == 0u || player_id == 11u) {
        return std::wstring(pick(language, L"Goalkeeper", L"حارس المرمى", L"ゴールキーパー"));
    }
    const bool rtl = is_classic_rtl(language);
    const auto num = ltr_number(player_id, rtl);
    if (language == ClassicLanguage::arabic) return L"اللاعب " + num;
    if (language == ClassicLanguage::japanese) return L"選手 " + num;
    return L"Player " + num;
}

std::wstring classic_defender_order_text(unsigned index_one_based, unsigned total, ClassicLanguage language) {
    const bool rtl = is_classic_rtl(language);
    const auto idx = ltr_number(index_one_based, rtl);
    const auto cnt = ltr_number(total, rtl);
    if (language == ClassicLanguage::arabic) return L"المدافع " + idx + L" من " + cnt;
    if (language == ClassicLanguage::japanese) return L"ディフェンダー " + idx + L" / " + cnt;
    return L"Defender " + idx + L" of " + cnt;
}

std::wstring classic_replay_step_text(std::uint64_t current_step, std::uint64_t total_steps, ClassicLanguage language) {
    const bool rtl = is_classic_rtl(language);
    const auto cur = ltr_number(current_step, rtl);
    const auto tot = ltr_number(total_steps, rtl);
    if (language == ClassicLanguage::arabic) return L"الخطوة " + cur + L" / " + tot;
    if (language == ClassicLanguage::japanese) return L"ステップ " + cur + L" / " + tot;
    return L"Step " + cur + L" / " + tot;
}

std::wstring classic_menu_item_text(std::wstring_view label, bool selected, ClassicLanguage language) {
    const auto layout = classic_rtl_layout(language);
    if (layout.menu_cursor_side == ClassicUiSide::right) {
        // Under DT_RTLREADING | DT_RIGHT, leading characters appear on the right edge.
        return std::wstring(selected ? L"\u25c4  " : L"   ") + std::wstring(label);
    }
    return std::wstring(selected ? L">  " : L"   ") + std::wstring(label);
}

std::wstring classic_roster_entry_text(std::uint8_t jersey_number, std::wstring_view name, ClassicLanguage language) {
    const auto layout = classic_rtl_layout(language);
    const auto digits = ltr_number(jersey_number, layout.right_to_left);
    if (layout.jersey_number_side == ClassicUiSide::right) {
        return digits + L"  " + std::wstring(name);
    }
    return L"#" + digits + L" " + std::wstring(name);
}

std::wstring classic_dialogue_prompt_text(std::wstring_view text, bool show_advance_indicator, ClassicLanguage language) {
    if (!show_advance_indicator) {
        return std::wstring(text);
    }
    const auto layout = classic_rtl_layout(language);
    // Append in logical reading order so Arabic RTL places the ball/triangle indicator on the left end.
    return std::wstring(text) + (layout.advance_indicator_side == ClassicUiSide::left ? L"  \u25cf" : L"  \u25bc");
}

std::wstring classic_player_type_name(std::uint8_t player_type,
                                      ClassicLanguage language,
                                      const ClassicNameBankOverride* custom_names) {
    if (custom_names != nullptr) {
        if (const auto it = custom_names->find(player_type); it != custom_names->end()) {
            return it->second;
        }
    }
    // Verified named constant in public engine headers; Arabic defaults to original Japanese
    // transliteration until a dedicated classic Arabic dub naming table is loaded.
    if (player_type == 32u) {
        return std::wstring(pick(language, L"Misugi", L"ميسوغي", L"三杉淳"));
    }
    const auto num = ltr_number(player_type, is_classic_rtl(language));
    if (language == ClassicLanguage::arabic) return L"اللاعب (نوع " + num + L")";
    if (language == ClassicLanguage::japanese) return L"選手 (タイプ " + num + L")";
    return L"Type " + num;
}

std::optional<ClassicLifecycleText> classic_lifecycle_text(const PhaseSessionState& s,ClassicLanguage language) {
    const auto text=[&](std::wstring_view en,std::wstring_view ar,std::wstring_view ja) {
        return std::wstring(pick(language,en,ar,ja));
    };
    const auto number=[&](unsigned n){return ltr_number(n,is_classic_rtl(language));};
    ClassicLifecycleText out{};
    if(s.lifecycle && s.phase==FieldSessionPhase::match_result_pending) {
        const auto* record=s.campaign && s.campaign->last_result?&*s.campaign->last_result:nullptr;
        const bool ending=record && record->stage==ClassicCompletedMatchStage::ending;
        out.title=ending?text(L"Campaign complete",L"اكتملت البطولة",L"大会クリア"):
            text(L"Match result",L"نتيجة المباراة",L"試合結果");
        if(record) {
            out.help=text(L"Final score  ",L"النتيجة النهائية  ",L"最終スコア  ")+
                classic_score_text(record->goals[0],record->goals[1],language);
            if(record->awarded_base)out.rows.push_back(text(L"XP +",L"الخبرة +",L"経験値 +")+number(*record->awarded_base));
            if(!ending)out.rows.push_back(text(L"Z: next match",L"Z: المباراة التالية",L"Z: 次の試合"));
        } else out.help=text(L"Preparing the result",L"تجهيز النتيجة",L"結果を表示中");
        return out;
    }
    if(s.original_penalty) {
        const auto& p=*s.original_penalty;using Stage=ClassicOriginalPenaltyStage;
        out.title=text(L"Penalty shootout",L"ركلات الترجيح",L"PK戦");
        out.help=text(L"Goals  ",L"الأهداف  ",L"ゴール  ")+classic_score_text(p.goals610[0],p.goals610[1],language);
        if(p.stage==Stage::order_menu && p.count430 && p.cursor624) {
            const auto count=std::min<unsigned>(*p.count430,5);std::array<bool,11> selected{};
            auto order=text(L"Order: ",L"الترتيب: ",L"順番: ");
            for(unsigned i=0;i<count;++i) {
                const auto id=p.order431[i];if(id<1 || id>10 || !(p.order_known_mask&(1u<<i)))continue;
                selected[id]=true;if(i)order+=L" ";order+=number(id);
            }
            out.rows.push_back(std::move(order));
            if(count==5)out.rows.push_back(text(L"Z: confirm order",L"Z: تأكيد الترتيب",L"Z: 順番を決定"));
            else {
                std::vector<unsigned> available;for(unsigned id=1;id<=10;++id)if(!selected[id])available.push_back(id);
                const auto cursor=unsigned(*p.cursor624);const auto first=cursor>1?cursor-1u:0u;
                for(auto i=first;i<available.size() && i<first+3;++i)
                    out.rows.push_back(classic_menu_item_text(classic_player_slot_text(static_cast<std::uint8_t>(available[i]),language),i==cursor,language));
                out.rows.push_back(text(L"Up/Down: choose",L"أعلى/أسفل: اختيار",L"上下: 選択"));
                out.rows.push_back(text(L"Z: confirm  X: undo",L"Z: تأكيد  X: تراجع",L"Z: 決定  X: 戻る"));
            }
        } else if(p.stage==Stage::action_menu) {
            out.title=s.current.field.side?text(L"Save the penalty",L"صد ركلة الترجيح",L"PKを止めよう"):
                text(L"Take the penalty",L"نفذ ركلة الترجيح",L"PKを蹴ろう");
            out.rows.push_back(text(L"Arrows: choose direction",L"الأسهم: اختيار الاتجاه",L"矢印: 方向を選択"));
            if(s.action && (s.action->cursor&128u))out.rows.push_back(
                classic_menu_item_text(classic_direction_label(static_cast<ClassicDirectionSlot>(s.action->cursor&3u),language),true,language));
            out.rows.push_back(text(L"Z: confirm",L"Z: تأكيد",L"Z: 決定"));
        } else if(p.stage==Stage::result_presentation || p.stage==Stage::credit_result || p.stage==Stage::decide_round) {
            out.rows.push_back(s.area_sequence_result==0?text(L"Goal",L"هدف",L"ゴール"):
                text(L"No goal",L"لم تسجل",L"ノーゴール"));
        }
        return out;
    }
    if(s.lifecycle && (s.phase==FieldSessionPhase::period_end ||
        (s.phase>=FieldSessionPhase::observed_period_display && s.phase<=FieldSessionPhase::observed_interval_restart))) {
        const auto period=s.lifecycle->period27;
        out.title=period && (*period==1 || *period==3) && s.lifecycle->stage!=ClassicMatchLifecycleStage::interval?
            text(L"Full time",L"نهاية الوقت",L"試合終了"):
            period && *period>=2?text(L"Extra time",L"الوقت الإضافي",L"延長戦"):
            text(L"Halftime",L"استراحة بين الشوطين",L"ハーフタイム");
        out.help=text(L"Preparing the next period",L"تجهيز الشوط التالي",L"次のピリオドを準備中");return out;
    }
    return std::nullopt;
}

} // namespace captain
