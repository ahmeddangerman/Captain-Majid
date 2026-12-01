#include "captain/practice_view.hpp"
#include "captain/practice_catalog.hpp"
#include "captain/practice_playback.hpp"
#include "captain/rebirth_scenario.hpp"
#include <algorithm>
#include <array>
#include <utility>

namespace captain {
namespace {
auto translate(PracticeLanguage language) {
 return [language](std::wstring_view english,std::wstring_view arabic,std::wstring_view japanese) {
  return std::array{english,arabic,japanese}[static_cast<unsigned>(language)];
 };
}

std::wstring team_name(std::string_view name,bool rtl) {
 auto wide=decode_fixture_team_name(name);
 return rtl ? L"\u200e"+wide+L"\u200e" : wide;
}

std::wstring matchup(const PracticeLineup& lineup,PracticeLanguage language) {
 const bool rtl=language==PracticeLanguage::arabic;
 auto value=team_name(lineup.home_name,rtl);
 value+=translate(language)(L" vs ",L" ضد ",L" 対 ");
 value+=team_name(lineup.away_name,rtl);
 return value;
}

std::wstring schedule_label(const std::filesystem::path& path) {
 const auto stem=path.stem();
 std::wstring label;
 try {
  if constexpr(sizeof(wchar_t)==2) {
   const auto units=stem.u16string();
   label.assign(units.begin(),units.end());
  } else {
   const auto units=stem.u32string();
   label.assign(units.begin(),units.end());
  }
 } catch(const std::filesystem::filesystem_error&) {
  const auto bytes=stem.u8string();
  for(unsigned char character:bytes)label+=character<128 ? static_cast<wchar_t>(character) : L'?';
 }
 for(auto& character:label)
  if(character==L'-' || character==L'_' || character<32 || character==127)character=L' ';
 return label;
}

std::wstring result_text(const PracticeMatch& match,PracticeLanguage language) {
 const auto text=translate(language);
 const auto result=match.result();
 if(!result)return {};
 if(result==PracticeResult::draw)return std::wstring(text(L"Draw",L"تعادل",L"引き分け"));
 const auto& lineup=match.lineup_data();
 const auto winner=result==PracticeResult::home_win ? lineup.home_name : lineup.away_name;
 std::wstring label(text(L"",L"فوز فريق ",L""));
 label+=team_name(winner,language==PracticeLanguage::arabic);
 label+=text(L" win",L"",L"の勝利");
 return label;
}

template<class Value,std::size_t N>
Value step_choice(const std::array<Value,N>& choices,Value current,bool next) {
 if(next) {
  const auto value=std::upper_bound(choices.begin(),choices.end(),current);
  return value==choices.end() ? choices.front() : *value;
 }
 const auto value=std::lower_bound(choices.begin(),choices.end(),current);
 return value==choices.begin() ? choices.back() : *(value-1);
}

void set_versus_help(const PracticeMatch& match,PracticeLanguage language,PracticeViewText& view) {
 const auto text=translate(language);
 const auto phase=match.phase();
 const bool home=match.is_home_player(match.owner());
 view.title=text(L"Local Versus",L"مواجهة محلية",L"ローカル対戦");
 view.controls=text(L"Home uses arrows, X and Z. Away uses WASD, F and G.\nSpace pauses. Esc closes.",
                    L"المضيف يستخدم الأسهم وX وZ. الضيف يستخدم WASD وF وG.\nالمسافة توقف اللعب مؤقتًا. اضغط Esc للإغلاق.",
                    L"ホームは矢印キー、X、Z。アウェイはWASD、F、G。\nSpaceで一時停止。Escで閉じる。");
 if(phase==PracticePhase::open_play) {
  view.heading=home ? text(L"Home possession",L"الكرة مع المضيف",L"ホーム側ボール")
                    : text(L"Away possession",L"الكرة مع الضيف",L"アウェイ側ボール");
  view.help=home ? text(L"Arrows move home. X opens actions.\nWASD moves away. F tackles, G switches.",
                       L"تحرّك بالأسهم مع المضيف. يفتح X الإجراءات.\nحرّك مدافع الضيف بـ WASD. الافتكاك بـ F والتبديل بـ G.",
                       L"ホームは矢印キーで移動、Xで行動。\nアウェイはWASDで移動、Fでタックル、Gで切替。")
                 : text(L"WASD moves away. F opens actions.\nArrows move home. X tackles, Z switches.",
                        L"تحرّك بـ WASD مع الضيف. يفتح F الإجراءات.\nحرّك مدافع المضيف بالأسهم. الافتكاك بـ X والتبديل بـ Z.",
                        L"アウェイはWASDで移動、Fで行動。\nホームは矢印キーで移動、Xでタックル、Zで切替。");
  if(match.tackle_would_foul())
   view.help+=text(L"\nMove alongside before tackling.",L"\nتحرّك إلى جانب اللاعب قبل الافتكاك.",
                   L"\n横に回り込んでタックルしよう。");
 } else if(match.defending_shot() && home) {
  view.help=text(L"W and S move the away keeper.",L"حرّك حارس الضيف بمفتاحي W وS.",
                 L"WとSでアウェイのキーパーを移動。");
 } else if(!home && match.aiming_shot()) {
  view.heading=phase==PracticePhase::penalty_kick ?
   text(L"Away penalty",L"ركلة جزاء للضيف",L"アウェイのペナルティーキック") : view.heading;
  view.help=text(L"W and S aim. G shoots.",L"صوّب بمفتاحي W وS. سدّد بمفتاح G.",
                 L"WとSで狙い、Gでシュート。");
  if(phase==PracticePhase::shot_target)
   view.help+=text(L" F goes back.",L" للرجوع اضغط F.",L" Fで戻る。");
 } else if(!home && phase==PracticePhase::action_menu) {
  const auto separator=view.help.find(L'\n');
  if(separator!=std::wstring::npos)view.help.resize(separator);
  view.help+=text(L"\n\nWASD chooses. G confirms. F goes back.",L"\n\nاختر بـ WASD، أكّد بـ G، وارجع بـ F.",
                  L"\n\nWASDで選択、Gで決定、Fで戻る。");
 } else if(!home && match.choosing_pass()) {
  view.help=match.pass_target_blocker() ?
   text(L"Defender in passing lane.\n\n",L"يوجد مدافع في مسار التمريرة.\n\n",
        L"パスコースに相手選手がいます。\n\n") : L"";
  view.help+=text(L"WASD chooses a teammate. G passes.",L"اختر زميلًا بـ WASD ومرّر بـ G.",
                  L"WASDで味方を選び、Gでパス。");
  if(phase==PracticePhase::pass_target)
   view.help+=text(L" F goes back.",L" للرجوع اضغط F.",L" Fで戻る。");
 } else if(!home && (phase==PracticePhase::kickoff || phase==PracticePhase::goal_kick)) {
  std::replace(view.help.begin(),view.help.end(),L'Z',L'G');
 }
 if(match.notice()==PracticeNotice::tackle && phase==PracticePhase::open_play)
  view.notice=text(L"Tackle",L"افتكاك الكرة",L"タックル");
}
}

std::wstring_view practice_title(PracticeLanguage language) {
 return translate(language)(L"Practice Match",L"مباراة تدريبية",L"練習試合");
}

std::wstring_view practice_series_title(PracticeLanguage language) {
 return translate(language)(L"Practice Series",L"سلسلة تدريبية",L"練習シリーズ");
}

std::wstring_view practice_playback_title(PracticeLanguage language,bool rebirth) {
 if(rebirth)return translate(language)(L"Rebirth replay",L"إعادة مباراة ريبيرث",L"リバースのリプレイ");
 return translate(language)(L"Practice Replay",L"إعادة المباراة التدريبية",L"練習試合のリプレイ");
}

std::wstring pass_outcome_text(PassOutcome outcome,PracticeLanguage language) {
 const auto text=translate(language);
 const auto message=outcome.kind==PassOutcomeKind::intercepted ?
  text(L"Pass intercepted - Player ",L"اعتراض التمريرة · اللاعب ",L"パスをカット · 選手 ") :
  text(L"Pass received - Player ",L"تمريرة ناجحة · اللاعب ",L"パス成功 · 選手 ");
 return std::wstring(message)+std::to_wstring(outcome.player_number);
}

std::wstring practice_shared_title(const PracticeRun& run,PracticeLanguage language,bool away) {
 const auto text=translate(language);
 std::wstring title(practice_view_text(run,language).title);
 title+=away ? text(L" (Away)",L" (الضيف)",L" (アウェイ)") : text(L" (Home)",L" (المضيف)",L" (ホーム)");
 return title;
}

std::wstring_view practice_waiting_for_player(PracticeLanguage language) {
 return translate(language)(L"Waiting for the other player.",L"بانتظار اللاعب الآخر.",L"相手の入力を待っています。");
}

std::wstring_view practice_reconnect_help(PracticeLanguage language) {
 return translate(language)(L"Connection lost. Press Space to reconnect.",L"انقطع الاتصال. اضغط المسافة لإعادة الاتصال.",
                            L"接続が切れました。Spaceで再接続。");
}

bool PracticeSetup::tick(ClientButtonSample buttons,bool choose_language) {
 constexpr unsigned right=1,left=2,down=4,up=8,confirm=128;
 const auto pressed=buttons.pressed;
 if(pressed&confirm)return true;
 const auto cycle=[](unsigned value,unsigned count,bool next) {return (value+(next ? 1 : count-1))%count;};
 if(pressed&(up|down)) {
  constexpr auto count=static_cast<unsigned>(PracticeSetupField::count);
  do {field=static_cast<PracticeSetupField>(cycle(static_cast<unsigned>(field),count,pressed&down));}
  while(!shows(field,choose_language));
  return false;
 }
 if(!(pressed&(right|left)))return false;
 const bool next=pressed&right;
 switch(field) {
 case PracticeSetupField::lineup:
  if(series)schedule_choice=cycle(schedule_choice,static_cast<unsigned>(schedule_catalog.size())+1,next);
  else lineup=cycle(lineup-1,PracticeMatch::lineup_count()+static_cast<unsigned>(imported_lineups.size()),next)+1;
  break;
 case PracticeSetupField::duration: {
  constexpr std::array choices{5u,10u,20u,30u,60u,120u};
  half_seconds=step_choice(choices,half_seconds,next);
  break;
 }
 case PracticeSetupField::language:
  if(!choose_language || !can_choose_language())break;
  do {language=static_cast<PracticeLanguage>(cycle(static_cast<unsigned>(language),3,next));}
  while(!available_languages[static_cast<unsigned>(language)]);
  break;
 case PracticeSetupField::challenge: {
  using Choice=std::pair<PracticeChallengeType,unsigned>;
  constexpr auto passes=PracticeChallengeType::passes,recoveries=PracticeChallengeType::recoveries;
  constexpr std::array choices{Choice{passes,0},Choice{passes,1},Choice{passes,2},Choice{passes,3},
   Choice{passes,5},Choice{passes,10},Choice{recoveries,1},Choice{recoveries,2},Choice{recoveries,3},
   Choice{recoveries,5},Choice{recoveries,10}};
  const auto current=challenge ? Choice{challenge->type(),challenge->target()} : choices.front();
  const auto [type,target]=step_choice(choices,current,next);
  if(target)challenge.emplace(target,type);
  else challenge.reset();
  break;
 }
 case PracticeSetupField::rules: {
  constexpr std::array styles{PracticeRules::prototype,PracticeRules::goalkeeping,
                              PracticeRules::restarts,latest_team_practice_rules};
  const auto visible_rules=rules>=PracticeRules::team_play ? latest_team_practice_rules : rules;
  const auto current=std::find(styles.begin(),styles.end(),visible_rules)-styles.begin();
  rules=styles[cycle(static_cast<unsigned>(current),static_cast<unsigned>(styles.size()),next)];
  break;
 }
 case PracticeSetupField::mode: {
  if(!mode_selectable)break;
  const unsigned current=(controllers==PracticeControllers::versus ? 2u : 0u)+(series ? 1u : 0u);
  const auto selected=cycle(current,4,next);
  series=(selected%2)!=0;
  controllers=selected>=2 ? PracticeControllers::versus : PracticeControllers::solo;
  break;
 }
 case PracticeSetupField::saved_match:
 case PracticeSetupField::count:
  break;
 }
 return false;
}

bool PracticeSetup::shows(PracticeSetupField candidate,bool choose_language) const {
 if(candidate==PracticeSetupField::lineup)return !series || !schedule_catalog.empty();
 if(candidate==PracticeSetupField::saved_match)return has_saved_match;
 if(candidate==PracticeSetupField::language)return choose_language && can_choose_language();
 if(candidate==PracticeSetupField::mode)return mode_selectable;
 return candidate!=PracticeSetupField::count;
}

std::wstring_view PracticeSetup::title() const {
 return series ? practice_series_title(language) : practice_title(language);
}

const PracticeLineup& PracticeSetup::selected_lineup() const {
 const auto built_in_count=PracticeMatch::lineup_count();
 if(lineup<=built_in_count)return PracticeMatch::lineup_data(lineup);
 return imported_lineups.at(lineup-built_in_count-1);
}

const std::filesystem::path& PracticeSetup::selected_schedule() const {
 return schedule_choice ? schedule_catalog.at(schedule_choice-1) : fixed_schedule;
}

PracticeRun PracticeSetup::start() const {
 if(series) {
  const auto& path=selected_schedule();
  auto schedule=path.empty() ? std::vector<PracticeLineup>{} : load_practice_schedule(path);
  return PracticeRun::start_series(half_seconds,challenge,std::move(schedule),rules,controllers);
 }
 if(lineup<=PracticeMatch::lineup_count())return {PracticeMatch(half_seconds,lineup,rules,controllers),challenge};
 return {PracticeMatch(half_seconds,selected_lineup(),rules,controllers),challenge};
}

PracticeSetupText practice_setup_text(const PracticeSetup& setup) {
 const auto text=translate(setup.language);
 PracticeSetupText view;
 view.right_to_left=setup.language==PracticeLanguage::arabic;
 view.labels={setup.series ? text(L"Schedule",L"الجدول",L"日程") : text(L"Matchup",L"الفريقان",L"対戦カード"),
              text(L"Half length",L"مدة الشوط",L"ハーフの長さ"),
              text(L"Language",L"اللغة",L"言語"),
              text(L"Challenge",L"التحدي",L"チャレンジ"),
              text(L"Rules",L"القواعد",L"ルール"),
              text(L"Mode",L"طريقة اللعب",L"モード"),
              setup.series ? text(L"Saved series",L"السلسلة المحفوظة",L"保存したシリーズ")
                           : text(L"Saved match",L"المباراة المحفوظة",L"保存した試合")};
 if(!setup.series)view.values[0]=matchup(setup.selected_lineup(),setup.language);
 else if(const auto& path=setup.selected_schedule();!path.empty())view.values[0]=schedule_label(path);
 else view.values[0]=text(L"Built-in series",L"السلسلة الأساسية",L"標準シリーズ");
 view.values[1]=std::to_wstring(setup.half_seconds);
 view.values[1]+=text(L" seconds",L" ث",L"秒");
 view.values[2]=text(L"English",L"العربية",L"日本語");
 view.values[3]=text(L"Off",L"متوقف",L"オフ");
 if(setup.challenge) {
  const auto target=setup.challenge->target();
  view.values[3]=std::to_wstring(target);
  const std::array units{text(target==1 ? L" pass" : L" passes",L" تمريرة",L"回パス成功"),
                         text(target==1 ? L" recovery" : L" recoveries",L" استعادة للكرة",L"回ボール奪取"),
                         text(target==1 ? L" goal" : L" goals",L" هدف",L"ゴール")};
  view.values[3]+=units.at(static_cast<unsigned>(setup.challenge->type()));
 }
 switch(setup.rules) {
 case PracticeRules::prototype:
  view.values[4]=text(L"Basic",L"أساسية",L"基本");
  break;
 case PracticeRules::goalkeeping:
  view.values[4]=text(L"Goalkeepers",L"حراس المرمى",L"ゴールキーパー");
  break;
 case PracticeRules::restarts:
  view.values[4]=text(L"Goalkeepers + restarts",L"حراس المرمى واستئناف اللعب",L"キーパーとリスタート");
  break;
 case PracticeRules::team_play:
 case PracticeRules::team_tactics:
 case PracticeRules::team_set_pieces:
 case PracticeRules::team_penalties:
 case PracticeRules::team_keeper_play:
  view.values[4]=text(L"Team play",L"اللعب الجماعي",L"チームプレー");
  break;
 }
 if(setup.controllers==PracticeControllers::versus) {
  view.values[5]=setup.series ? text(L"Local Versus Series",L"سلسلة مواجهة محلية",L"ローカル対戦シリーズ") :
                               text(L"Local Versus Match",L"مباراة مواجهة محلية",L"ローカル対戦試合");
 } else view.values[5]=setup.series ? practice_series_title(setup.language) : practice_title(setup.language);
 view.values[6]=setup.series ? text(L"Continue latest series",L"متابعة آخر سلسلة",L"前回のシリーズを続ける")
                             : text(L"Continue latest match",L"متابعة آخر مباراة",L"前回の試合を続ける");
 view.controls=setup.series ? text(L"Up / Down selects a setting. Left / Right changes it. Z starts or continues.\nEsc closes.",
                 L"اختر الإعداد بسهمي الأعلى والأسفل، وغيّره بسهمي اليمين واليسار. اضغط Z للبدء أو المتابعة.\nاضغط Esc لإغلاق النافذة.",
                 L"上下キーで項目を選択し、左右キーで変更します。Zキーで開始または再開。\nEscキーで閉じる。")
                   : text(L"Up / Down selects a setting. Left / Right changes it. Z starts the match.\nEsc closes.",
                    L"اختر الإعداد بسهمي الأعلى والأسفل، وغيّره بسهمي اليمين واليسار. اضغط Z لبدء المباراة.\nاضغط Esc لإغلاق النافذة.",
                    L"上下キーで項目を選択し、左右キーで変更します。Zキーで試合を開始。\nEscキーで閉じる。");
 return view;
}

int practice_completion_status(const PracticeMatch& match,ClientButtonSample input,PracticeCompletionReport report) {
 if(report==PracticeCompletionReport::none || !match.confirms_result(input))return 0;
 if(report==PracticeCompletionReport::finished)return 10;
 switch(*match.result()) {
 case PracticeResult::home_win:return 11;
 case PracticeResult::draw:return 12;
 case PracticeResult::away_win:return 13;
 }
 return 0;
}

PracticeViewText practice_view_text(const PracticeMatch& match,PracticeLanguage language) {
 const auto text=translate(language);
 PracticeViewText view;
 view.right_to_left=language==PracticeLanguage::arabic;
 const auto& lineup=match.lineup_data();
 view.title=practice_title(language);
 view.matchup=matchup(lineup,language);
 const auto seconds=(match.ticks_left()+PracticeMatch::ticks_per_second-1)/PracticeMatch::ticks_per_second;
 if(match.half()==1)view.timer=text(L"Half 1",L"الشوط الأول",L"前半");
 else view.timer=text(L"Half 2",L"الشوط الثاني",L"後半");
 view.timer+=L"   "+std::to_wstring(seconds);
 view.timer+=text(L"s",L" ث",L"秒");

 switch(match.phase()) {
 case PracticePhase::kickoff:
  view.heading=match.home_kickoff() ? text(L"Home kickoff",L"ركلة بداية لفريقك",L"ホーム側のキックオフ")
                                   : text(L"Away kickoff",L"ركلة بداية للخصم",L"アウェイ側のキックオフ");
  view.help=text(L"Press Z to kick off.",L"اضغط Z لبدء اللعب.",L"Zキーで試合を開始。");
  break;
 case PracticePhase::open_play:
  if(match.is_home_player(match.owner())) {
   view.heading=text(L"Your possession",L"الكرة مع فريقك",L"味方ボール");
   view.help=text(L"Arrows move the ball carrier.\nX opens the action menu.",
                  L"حرّك حامل الكرة بمفاتيح الأسهم.\nاضغط X لفتح قائمة الإجراءات.",
                  L"矢印キーでボールを持つ選手を移動。\nXキーで行動メニューを開く。");
  } else {
   view.heading=text(L"Opponent possession",L"الكرة مع الخصم",L"相手ボール");
   view.help=text(L"Arrows move your defender.\nZ switches players.\n",
                  L"حرّك المدافع بمفاتيح الأسهم.\nاضغط Z للتبديل بين اللاعبين.\n",
                  L"矢印キーで守備選手を移動。\nZキーで操作選手を切り替え。\n");
   if(match.tackle_would_foul())
    view.help+=text(L"Move alongside before tackling.",L"تحرّك إلى جانب اللاعب قبل الافتكاك.",L"横に回り込んでタックルしよう。");
   else view.help+=match.can_tackle() ? text(L"Press X to tackle.",L"اضغط X لافتكاك الكرة.",L"Xキーでタックル。")
                                 : text(L"Move closer to tackle.",L"اقترب لافتكاك الكرة.",L"タックルできる距離まで近づく。");
  }
  break;
 case PracticePhase::action_menu:
  view.heading=text(L"Choose an action",L"اختر إجراءً",L"行動を選ぶ");
  view.help=match.shoot_selected() ? text(L"Pass     > Shoot",L"الإجراء المحدد: تسديد",L"選択中：シュート")
                                  : text(L"> Pass     Shoot",L"الإجراء المحدد: تمرير",L"選択中：パス");
  view.help+=text(L"\n\nUse arrows to choose.\nZ confirms. X goes back.",
                  L"\n\nبدّل الإجراء بمفاتيح الأسهم.\nاضغط Z للتأكيد أو X للرجوع.",
                  L"\n\n矢印キーで切り替え。\nZキーで決定、Xキーで戻る。");
  if(match.shoot_selected() && !match.in_shot_range())
   view.help+=text(L"\n\nShot is out of scoring range.",L"\n\nالتسديدة خارج نطاق التسجيل.",L"\n\nゴールを狙える範囲外です。");
  break;
 case PracticePhase::pass_target:
  view.heading=text(L"Choose a teammate",L"اختر زميلًا",L"パス相手を選ぶ");
  if(match.pass_target_blocker())
   view.help=text(L"Defender in passing lane.\n\n",L"يوجد مدافع في مسار التمريرة.\n\n",L"パスコースに相手選手がいます。\n\n");
  view.help+=text(L"Arrows switch targets.\nZ passes. X goes back.",
                  L"بدّل المستلم بمفاتيح الأسهم.\nاضغط Z للتمرير أو X للرجوع.",
                  L"矢印キーでパス相手を切り替え。\nZキーでパス、Xキーで戻る。");
  break;
 case PracticePhase::flight:
  view.heading=match.defending_shot() ? text(L"Defend the shot",L"تصدَّ للتسديدة",L"シュートを止める")
                                      : text(L"Ball in flight",L"الكرة في الهواء",L"ボールが移動中");
  if(match.defending_shot())
   view.help=text(L"Up and Down move your keeper.",L"حرّك الحارس بسهمي الأعلى والأسفل.",L"上下キーでキーパーを動かす。");
  break;
 case PracticePhase::shot_target:
  view.heading=text(L"Aim your shot",L"وجّه التسديدة",L"シュートコースを選ぶ");
  view.help=text(L"Up and Down aim.\nZ shoots. X goes back.",L"صوّب بسهمي الأعلى والأسفل.\nاضغط Z للتسديد أو X للرجوع.",
                 L"上下キーでコースを選択。\nZキーでシュート、Xキーで戻る。");
  if(!match.in_shot_range())view.help+=text(L"\n\nShot is out of scoring range.",L"\n\nالتسديدة خارج نطاق التسجيل.",
                                           L"\n\nゴールを狙える範囲外です。");
  break;
 case PracticePhase::penalty_kick:
  if(match.is_home_player(match.owner())) {
   view.heading=text(L"Your penalty",L"ركلة جزاء لفريقك",L"味方のペナルティーキック");
   view.help=text(L"Up and Down aim.\nZ takes the penalty.",L"صوّب بسهمي الأعلى والأسفل.\nاضغط Z لتنفيذ ركلة الجزاء.",
                  L"上下キーで狙い、Zキーでキック。");
  } else {
   view.heading=text(L"Opponent penalty",L"ركلة جزاء للخصم",L"相手のペナルティーキック");
   view.help=text(L"Z starts the shot.\nUp and Down move your keeper.",L"اضغط Z لبدء التسديدة.\nحرّك الحارس بسهمي الأعلى والأسفل.",
                  L"Zキーでシュート開始。上下キーでキーパーを移動。");
  }
  break;
 case PracticePhase::goal_kick:
  view.heading=match.is_home_player(match.owner()) ? text(L"Your goal kick",L"ركلة مرمى لفريقك",L"味方のゴールキック")
                                                  : text(L"Opponent goal kick",L"ركلة مرمى للخصم",L"相手のゴールキック");
  view.help=text(L"Press Z to take the goal kick.",L"اضغط Z لتنفيذ ركلة المرمى.",L"Zキーでゴールキック。");
  break;
 case PracticePhase::throw_in:
 case PracticePhase::corner_kick:
 case PracticePhase::free_kick:
  if(match.phase()==PracticePhase::throw_in)
   view.heading=match.is_home_player(match.owner()) ? text(L"Your throw-in",L"رمية تماس لفريقك",L"味方のスローイン")
                                                    : text(L"Opponent throw-in",L"رمية تماس للخصم",L"相手のスローイン");
  else if(match.phase()==PracticePhase::corner_kick)
   view.heading=match.is_home_player(match.owner()) ? text(L"Your corner",L"ركنية لفريقك",L"味方のコーナー")
                                                        : text(L"Opponent corner",L"ركنية للخصم",L"相手のコーナー");
  else view.heading=match.is_home_player(match.owner()) ? text(L"Your free kick",L"ركلة حرة لفريقك",L"味方のフリーキック")
                                                        : text(L"Opponent free kick",L"ركلة حرة للخصم",L"相手のフリーキック");
  if(match.is_home_player(match.owner())) {
   if(match.pass_target_blocker())view.help=text(L"Defender in passing lane.\n",L"يوجد مدافع في مسار التمريرة.\n",
                                                L"パスコースに相手選手がいます。\n");
   view.help+=text(L"Arrows choose a teammate.\n",L"اختر زميلًا بمفاتيح الأسهم.\n",L"矢印キーで味方を選ぶ。\n");
  }
  view.help+=text(L"Press Z to restart play.",L"اضغط Z لاستئناف اللعب.",L"Zキーで試合を再開。");
  break;
 case PracticePhase::halftime:
  view.heading=text(L"Halftime",L"بين الشوطين",L"ハーフタイム");
  view.help=match.local_versus() ?
   text(L"Press Z or G for the second half.",L"اضغط Z أو G لبدء الشوط الثاني.",L"ZかGキーで後半へ。") :
   text(L"Press Z for the second half.",L"اضغط Z لبدء الشوط الثاني.",L"Zキーで後半へ。");
  break;
 case PracticePhase::full_time:
  view.heading=text(L"Full time",L"انتهت المباراة",L"試合終了");
  view.help=result_text(match,language);
  view.help+=match.local_versus() ?
   text(L"\n\nPress Z or G for a rematch.",L"\n\nاضغط Z أو G لإعادة المباراة.",L"\n\nZかGキーで再試合。") :
   text(L"\n\nPress Z for a rematch.",L"\n\nاضغط Z لإعادة المباراة.",L"\n\nZキーで再試合。");
  break;
 }

 const auto notice=match.phase()==PracticePhase::halftime || match.phase()==PracticePhase::full_time
  ? PracticeNotice::none : match.notice();
 switch(notice) {
 case PracticeNotice::none:break;
 case PracticeNotice::goal:view.notice=text(L"Goal",L"هدف",L"ゴール");break;
 case PracticeNotice::interception:view.notice=text(L"Intercepted",L"اعتراض الكرة",L"インターセプト");break;
 case PracticeNotice::tackle:
  view.notice=match.is_home_player(match.owner()) ? text(L"Possession won",L"استعدت الكرة",L"ボールを奪った")
                             : text(L"Possession lost",L"فقدت الكرة",L"ボールを奪われた");
  break;
 case PracticeNotice::miss:view.notice=text(L"Shot missed",L"تسديدة ضائعة",L"シュート失敗");break;
 case PracticeNotice::save:view.notice=text(L"Saved by the keeper",L"تصدّى الحارس",L"キーパーがセーブ");break;
 case PracticeNotice::out:view.notice=text(L"Ball out of play",L"الكرة خارج الملعب",L"ボールがラインを越えた");break;
 case PracticeNotice::parry:view.notice=text(L"Parried by the keeper",L"أبعد الحارس الكرة",L"キーパーが弾いた");break;
 case PracticeNotice::foul:view.notice=text(L"Foul",L"مخالفة",L"ファウル");break;
 case PracticeNotice::keeper_claim:
  view.notice=text(L"Keeper takes possession",L"الحارس يستحوذ على الكرة",L"キーパーがボールを確保");
  break;
 }
 view.controls=text(L"Space pauses. Esc closes the window.",
                    L"مفتاح المسافة للإيقاف المؤقت. اضغط Esc لإغلاق النافذة.",
                    L"Spaceキーで一時停止、Escキーでウィンドウを閉じる。");
 view.paused_title=text(L"Paused",L"توقّف مؤقت",L"一時停止中");
 view.paused_help=text(L"Press Space to continue.",L"اضغط مفتاح المسافة للمتابعة.",L"Spaceキーで再開。");
 view.stopped_title=text(L"Play stopped",L"توقّف اللعب",L"プレイを停止しました");
 if(match.local_versus())set_versus_help(match,language,view);
 return view;
}

std::wstring_view rebirth_title(PracticeLanguage language) {
 return translate(language)(L"Rebirth",L"ريبيرث",L"リバース");
}

PracticeViewText practice_view_text(const PracticeRun& run,PracticeLanguage language,bool continue_after_match) {
 auto view=practice_view_text(run.match,language);
 const auto text=translate(language);
 if(run.series) {
  const auto& series=*run.series;
  const bool versus=run.match.local_versus();
  view.title=versus ? text(L"Versus Series",L"سلسلة مواجهة محلية",L"ローカル対戦シリーズ")
                    : practice_series_title(language);
  view.series_fixture=text(L"Match ",L"المباراة ",L"試合 ");
  if(view.right_to_left)view.series_fixture+=L'\u200e';
  view.series_fixture+=std::to_wstring(series.fixture_number(run.match))+L" / "+std::to_wstring(series.count());
  if(view.right_to_left)view.series_fixture+=L'\u200e';
  view.series_record=text(L"Wins ",L"فوز ",L"勝 ");
  view.series_record+=std::to_wstring(series.wins);
  view.series_record+=text(L"   Draws ",L"   تعادل ",L"   分 ");
  view.series_record+=std::to_wstring(series.draws);
  view.series_record+=text(L"   Losses ",L"   خسارة ",L"   負 ");
  view.series_record+=std::to_wstring(series.losses);
  if(run.match.phase()==PracticePhase::full_time) {
   view.help=result_text(run.match,language);
   if(series.complete()) {
    view.heading=text(L"Series complete",L"انتهت السلسلة",L"シリーズ終了");
    view.help+=versus ?
     text(L"\n\nZ or G starts a new series.",L"\n\nاضغط Z أو G لبدء سلسلة جديدة.",L"\n\nZかGキーで新しいシリーズを開始。") :
     text(L"\n\nZ starts a new series.",L"\n\nاضغط Z لبدء سلسلة جديدة.",L"\n\nZキーで新しいシリーズを開始。");
   } else {
    view.help+=versus ?
     text(L"\n\nZ or G starts the next match.",L"\n\nاضغط Z أو G للمباراة التالية.",L"\n\nZかGキーで次の試合へ。") :
     text(L"\n\nZ starts the next match.",L"\n\nاضغط Z للمباراة التالية.",L"\n\nZキーで次の試合へ。");
   }
  }
 }
 if(run.match.phase()==PracticePhase::full_time) {
  if(continue_after_match)
   view.help=result_text(run.match,language)+std::wstring(text(L"\n\nPress Z to continue.",L"\n\nاضغط Z للمتابعة.",L"\n\nZキーで続ける。"));
  view.statistic_columns={text(L"Home",L"المضيف",L"味方"),text(L"Away",L"الضيف",L"相手")};
  const auto line=[&](std::wstring_view label,unsigned PracticeTeamStatistics::*counter) {
   return PracticeStatLine{label,{std::to_wstring(run.statistics[0].*counter),std::to_wstring(run.statistics[1].*counter)}};
  };
  view.statistics={
   line(text(L"Passes",L"التمريرات",L"パス成功"),&PracticeTeamStatistics::passes),
   line(text(L"Shots",L"التسديدات",L"シュート"),&PracticeTeamStatistics::shots),
   line(text(L"Tackles",L"الافتكاكات",L"タックル"),&PracticeTeamStatistics::tackles),
   line(text(L"Interceptions",L"الاعتراضات",L"インターセプト"),&PracticeTeamStatistics::interceptions)
  };
  view.statistic_count=4;
  if(run.match.has_goalkeepers())
   view.statistics[view.statistic_count++]=line(text(L"Saves",L"التصديات",L"セーブ"),&PracticeTeamStatistics::saves);
  if(run.match.rules()>=PracticeRules::team_set_pieces)
   view.statistics[view.statistic_count++]=line(text(L"Fouls",L"المخالفات",L"ファウル"),&PracticeTeamStatistics::fouls);
 }
 if(!run.challenge)return view;
 const auto& challenge=*run.challenge;
 const auto type=static_cast<unsigned>(challenge.type());
 const std::array titles{text(L"Pass challenge",L"تحدي التمريرات",L"パスチャレンジ"),
                         text(L"Recovery challenge",L"تحدي استعادة الكرة",L"ボール奪取チャレンジ"),
                         text(L"Goal challenge",L"تحدي تسجيل الأهداف",L"ゴールチャレンジ")};
 view.challenge_title=titles.at(type);
 view.challenge_detail=std::to_wstring(challenge.completed())+L" / "+std::to_wstring(challenge.target());
 if(view.right_to_left)view.challenge_detail=L"\u200e"+view.challenge_detail+L"\u200e";
 if(run.rebirth) {
  view.title=rebirth_title(language);
  if(run.match.phase()==PracticePhase::kickoff) {
   const std::array difficulties{
    text(L"Original",L"الأصلية",L"オリジナル"),
    text(L"Story",L"القصة",L"ストーリー"),
    text(L"Hard",L"الصعبة",L"ハード")};
   view.match_rules=text(L"Difficulty  ",L"الصعوبة  ",L"難易度  ");
   view.match_rules+=difficulties.at(static_cast<unsigned>(run.rebirth->rules.difficulty));
   view.match_rules+=text(L"     Dribbling speed  ",L"     سرعة المراوغة  ",L"     ドリブル速度  ");
   view.match_rules+=std::to_wstring(run.rebirth->rules.dribble_speed);
   if(run.challenge_deadline()==PracticeChallengeDeadline::full_time)
    view.match_rules+=text(L"     Objective deadline  Full time",L"     مهلة التحدي  نهاية المباراة",L"     達成期限  試合終了");
  }
  view.objective=decode_rebirth_description(run.rebirth->descriptions[static_cast<unsigned>(language)]);
  view.reward=text(L"Points ",L"النقاط ",L"ポイント ");
  auto points=std::to_wstring(run.rebirth_points())+L" / "+std::to_wstring(run.rebirth->reward);
  view.reward+=view.right_to_left ? L"\u200e"+points+L"\u200e" : points;
  auto status=view.challenge_title;
  if(challenge.status()==PracticeChallengeStatus::completed)
   status=text(L"Complete",L"اكتمل التحدي",L"達成");
  else if(challenge.status()==PracticeChallengeStatus::missed)
   status=run.challenge_deadline()==PracticeChallengeDeadline::full_time ?
    text(L"Missed at full time",L"انتهت المهلة بنهاية المباراة",L"試合終了で時間切れ") :
    text(L"Time expired",L"انتهى الوقت",L"時間切れ");
  view.challenge_detail=std::wstring(status)+L"  "+view.challenge_detail;
  return view;
 }
 switch(challenge.status()) {
 case PracticeChallengeStatus::active: {
  const std::array descriptions{
   text(L"\nComplete the passes before halftime.",L"\nأكمل التمريرات قبل نهاية الشوط الأول.",L"\n前半終了までにパスを成功させよう。"),
   text(L"\nWin the ball with tackles or interceptions before halftime.",
        L"\nاستعد الكرة بالافتكاك أو الاعتراض قبل نهاية الشوط الأول.",L"\n前半にタックルかインターセプトで奪おう。"),
   text(L"\nScore before halftime.",L"\nسجّل قبل نهاية الشوط الأول.",L"\n前半終了までにゴールを決めよう。")};
  view.challenge_detail+=descriptions.at(type);
  break;
 }
 case PracticeChallengeStatus::completed:
  view.challenge_detail+=text(L"\nChallenge complete",L"\nاكتمل التحدي",L"\nチャレンジ達成");
  break;
 case PracticeChallengeStatus::missed:
  view.challenge_detail+=text(L"\nTime expired at halftime",L"\nانتهى وقت التحدي مع الشوط الأول",L"\n前半終了で時間切れ");
  break;
 }
 return view;
}

PracticeViewText practice_playback_text(const PracticePlayback& playback,PracticeLanguage language) {
 const auto text=translate(language);
 const auto& match=playback.match();
 auto view=practice_view_text(playback.run(),language);
 view.title=practice_playback_title(language,static_cast<bool>(playback.run().rebirth));
 view.help=result_text(match,language);
 if(match.phase()==PracticePhase::open_play) {
  view.heading=match.is_home_player(match.owner()) ? text(L"Home possession",L"الكرة مع الفريق المضيف",L"ホーム側ボール")
                             : text(L"Away possession",L"الكرة مع الفريق الضيف",L"アウェイ側ボール");
 } else if(match.phase()==PracticePhase::action_menu) {
  view.help=match.shoot_selected() ? text(L"Shot selected",L"تم اختيار التسديد",L"シュートを選択")
                                  : text(L"Pass selected",L"تم اختيار التمرير",L"パスを選択");
 } else if(match.phase()==PracticePhase::pass_target) {
  view.help=text(L"Pass to player ",L"تمرير إلى اللاعب ",L"パス先の選手 ");
  view.help+=std::to_wstring(match.pass_recipient()+1);
 }
 if(!view.help.empty())view.help+=L"\n\n";
 if(playback.playing())view.help+=text(L"Playing",L"قيد التشغيل",L"再生中");
 else if(playback.tick()==playback.last_tick())view.help+=text(L"End of recording",L"نهاية التسجيل",L"記録の終わり");
 else view.help+=view.paused_title;
 view.help+=text(L"\nTick ",L"\nالخطوة ",L"\nティック ");
 if(view.right_to_left)view.help+=L"\u200e";
 view.help+=std::to_wstring(playback.tick())+L" / "+std::to_wstring(playback.last_tick());
 if(view.right_to_left)view.help+=L"\u200e";
 view.controls=text(L"Space plays or pauses. Left/Right jumps 1 second. Up/Down steps 1 tick.\nPage Up/Down jumps between match events.\nHome/End goes to the start/end. Esc closes.",
                    L"مفتاح المسافة للتشغيل أو الإيقاف. اليمين واليسار للتنقل ثانية، والأعلى والأسفل للتنقل خطوة.\nPage Up وPage Down للتنقل بين أحداث المباراة.\nHome وEnd للبداية والنهاية. Esc لإغلاق النافذة.",
                    L"Spaceで再生と一時停止。左右キーで1秒移動、上下キーで1ティック移動。\nPage UpとPage Downで試合中のイベント間を移動。\nHomeとEndで先頭と末尾に移動。Escキーで閉じる。");
 return view;
}

}
