#include "captain/classic_localization.hpp"
#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/practice_capture.hpp"
#include "captain/practice_catalog.hpp"
#include "captain/practice_match.hpp"
#include "captain/practice_playback.hpp"
#include "captain/practice_timing.hpp"
#include "captain/practice_view.hpp"
#include "captain/rebirth_scenario.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include "classic_match_playback.hpp"
#include "classic_match_recording.hpp"
#include "match_display_aspect.hpp"
#include "practice_input_win32.hpp"
#include "practice_loopback.hpp"
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using namespace captain;
constexpr int width=1200,height=760;
constexpr int pitch_x=40,pitch_y=150,pitch_w=800,pitch_h=480;
constexpr int rtl_pitch_shift=width-2*pitch_x-pitch_w;
constexpr COLORREF ink=RGB(17,36,48),paper=RGB(245,247,235),grass=RGB(33,101,70);
constexpr COLORREF home=RGB(76,157,227),away=RGB(229,89,85),gold=RGB(250,206,95);

std::wstring widen(std::string_view text) {
 if(text.empty())return {};
 const auto bytes=static_cast<int>(text.size());
 const auto length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),bytes,nullptr,0);
 if(!length)return {text.begin(),text.end()};
 std::wstring wide(length,L'\0');
 MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),bytes,wide.data(),length);
 return wide;
}
std::uint64_t wide_unsigned(const wchar_t* text,std::uint64_t maximum,const char* message) {
 if(!text || !*text)throw std::invalid_argument(message);
 const std::wstring_view digits(text);
 if(!std::all_of(digits.begin(),digits.end(),[](wchar_t digit){return digit>=L'0' && digit<=L'9';}))
  throw std::invalid_argument(message);
 wchar_t* end=nullptr;errno=0;const auto value=std::wcstoull(text,&end,10);
 if(*end || errno==ERANGE || value>maximum)throw std::invalid_argument(message);
 return value;
}
unsigned number(const wchar_t* text,unsigned maximum,const char* message) {
 return static_cast<unsigned>(wide_unsigned(text,maximum,message));
}
std::ifstream open_file(const wchar_t* path,std::ios::openmode mode=std::ios::binary) {
 std::ifstream file(std::filesystem::path(path),mode);
 if(!file)throw std::runtime_error("Cannot open a supplied input file");
 return file;
}
std::string read_match_bytes(const wchar_t* path) {
 auto file=open_file(path);
 std::string bytes{std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
 if(file.bad())throw std::runtime_error("Cannot read a supplied match input file");
 return bytes;
}
struct XInputLibrary {
 HMODULE library=nullptr;
 PracticeWin32Input::ReadController read=nullptr;

 void open() {
  library=LoadLibraryExW(L"xinput1_4.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
  if(!library)library=LoadLibraryExW(L"xinput9_1_0.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
  if(library)read=reinterpret_cast<PracticeWin32Input::ReadController>(GetProcAddress(library,"XInputGetState"));
 }
 ~XInputLibrary(){if(library)FreeLibrary(library);}
};
struct ClassicRecordedStop {
 std::uint64_t sequence;
 ClientButtonSample keys;
 std::string reason;
 std::string detail;
 bool diagnostic=false,image=false,checkpoint=false;
};
struct App {
 MatchContent content{};
 MatchRuntimeState state{};
 ClassicLanguage classic_language=ClassicLanguage::english;
 // Deterministic native-window QA can supply WM_TIMER explicitly.
 bool manual_classic_ticks=false;
 std::optional<ClassicMatchPlayback> classic_playback;
 ClientButtons buttons{};
 std::optional<ClassicMatchRecording> recording;
 std::optional<ClassicRecordedStop> recorded_stop;
 std::optional<std::uint64_t> painted_placeholder_sequence;
 std::wstring checkpoint_message;
 PracticeWin32Input practice_input{};
 XInputLibrary xinput{};
 void clear_buttons() { buttons.clear();practice_input.clear(); }
 std::optional<PracticeSetup> practice_setup{};
 std::optional<std::filesystem::path> practice_setup_log{};
 std::optional<std::filesystem::path> practice_save_directory{};
 std::optional<std::filesystem::path> practice_latest_save{};
 std::optional<PracticeRun> practice{};
 std::optional<PracticePlayback> playback{};
 std::optional<PracticeCapture> practice_capture{};
 std::optional<PracticeLoopbackOptions> loopback_options{};
 std::unique_ptr<PracticeLoopback> loopback{};
 PracticeLanguage practice_language=PracticeLanguage::english;
 PracticeTickSchedule practice_timing;
 std::optional<MatchDisplayAspect> aspect;
 std::optional<PassOutcome> last_pass;
 std::chrono::steady_clock::time_point pass_visible_until{};
 bool paused=true;
 PracticeCompletionReport completion_report=PracticeCompletionReport::none;
 int completion_status=0;
 std::wstring problem{};

 void show_pass(PassOutcome outcome) {
  last_pass=outcome;
  pass_visible_until=std::chrono::steady_clock::now()+std::chrono::seconds(pass_notice_seconds);
 }
 void show_practice_events(const PracticeTickEvents& events) {
  if(events.boundary)last_pass.reset();
  if(events.pass_outcome)show_pass(*events.pass_outcome);
 }
};

MatchDisplaySize match_display_size(const App& app) {
 const MatchDisplaySize canvas{width,height};
 return app.aspect ? frame_match_display(canvas,*app.aspect) : canvas;
}

void fill(HDC dc,int x,int y,int w,int h,COLORREF color) {
 const RECT r{x,y,x+w,y+h};const auto brush=CreateSolidBrush(color);FillRect(dc,&r,brush);DeleteObject(brush);
}
void outline(HDC dc,int x,int y,int w,int h,COLORREF color,int thickness=2) {
 fill(dc,x,y,w,thickness,color);fill(dc,x,y+h-thickness,w,thickness,color);
 fill(dc,x,y,thickness,h,color);fill(dc,x+w-thickness,y,thickness,h,color);
}
std::wstring wrap_label(HDC dc,std::wstring_view rest,int width) {
 std::wstring wrapped;
 while(!rest.empty()) {
  int fit=0;
  SIZE extent{};
  if(!GetTextExtentExPointW(dc,rest.data(),static_cast<int>(rest.size()),width,&fit,nullptr,&extent) ||
     fit>=static_cast<int>(rest.size())) {
   wrapped.append(rest);
   break;
  }
  auto end=static_cast<std::size_t>(std::max(1,fit));
  // Keep a UTF-16 surrogate pair together when a long word fills the line.
  if(end>1 && IS_HIGH_SURROGATE(rest[end-1]))--end;
  const auto space=rest.substr(0,end+1).find_last_of(L' ');
  if(space!=std::wstring_view::npos && space>0)end=space;
  wrapped.append(rest.substr(0,end)).push_back(L'\n');
  rest.remove_prefix(end);
  while(!rest.empty() && rest.front()==L' ')rest.remove_prefix(1);
 }
 return wrapped;
}
void label(HDC dc,std::wstring_view text,int x,int y,int w,int h,int size,COLORREF color,bool bold=false,UINT flags=DT_LEFT|DT_TOP,
           bool fit_text=false) {
 if(text.empty())return;
 const auto charset=(flags&DT_RTLREADING) ? ARABIC_CHARSET : DEFAULT_CHARSET;
 SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);
 for(int font_size=size;;--font_size) {
  const auto font=CreateFontW(-font_size,0,0,0,bold?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,charset,
   OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
  const auto previous=SelectObject(dc,font);
  std::wstring wrapped;
  auto content=text;
  RECT r{x,y,x+w,y+h};
  bool fits=true;
  if(fit_text) {
   wrapped=wrap_label(dc,text,w);
   content=wrapped;
   auto measured=r;
   DrawTextW(dc,content.data(),static_cast<int>(content.size()),&measured,flags|DT_NOPREFIX|DT_CALCRECT);
   fits=measured.bottom-measured.top<=h || font_size<=10;
  }
  if(fits)DrawTextW(dc,content.data(),static_cast<int>(content.size()),&r,flags|DT_NOPREFIX);
  SelectObject(dc,previous);DeleteObject(font);
  if(fits)break;
 }
}
void disc(HDC dc,int x,int y,int radius,COLORREF color) {
 const auto brush=CreateSolidBrush(color);const auto old_brush=SelectObject(dc,brush);
 const auto old_pen=SelectObject(dc,GetStockObject(NULL_PEN));Ellipse(dc,x-radius,y-radius,x+radius+1,y+radius+1);
 SelectObject(dc,old_pen);SelectObject(dc,old_brush);DeleteObject(brush);
}
int px(unsigned x){return pitch_x+(static_cast<int>(x)-48)*pitch_w/160;}
int py(unsigned y){return pitch_y+(static_cast<int>(y)-80)*pitch_h/96;}
void render_practice(HDC dc,const App& app);
void render_practice_setup(HDC dc,const App& app);
RECT classic_placeholder_banner(ClassicLanguage language) {
 const int shift=is_classic_rtl(language) ? rtl_pitch_shift : 0;
 return {205+shift,345,675+shift,407};
}
bool paint_covers_banner(HDC screen,HRGN update,const POINT (&bounds)[2]) {
 const auto target=CreateRectRgn(bounds[0].x,bounds[0].y,bounds[1].x,bounds[1].y);
 const auto missing=CreateRectRgn(0,0,0,0);
 const auto visible=CreateRectRgn(0,0,0,0);
 POINT origin{};
 // A successful BitBlt can still be clipped by the visible region of the window.
 const bool covered=target && missing && visible && CombineRgn(missing,target,update,RGN_DIFF)==NULLREGION &&
                    GetRandomRgn(screen,visible,SYSRGN)==1 && GetDCOrgEx(screen,&origin) &&
                    OffsetRgn(visible,-origin.x,-origin.y)!=ERROR &&
                    CombineRgn(missing,target,visible,RGN_DIFF)==NULLREGION;
 if(visible)DeleteObject(visible);
 if(missing)DeleteObject(missing);
 if(target)DeleteObject(target);
 return covered;
}
ClassicBannerKind classic_phase_banner(const MatchRuntimeState& s) {
 const auto phase=s.session.phase;
 using Banner=ClassicBannerKind;
 if(s.session.special_move_context && s.session.special_move_context->menu) {
  const auto stage=s.session.special_move_context->menu->stage;
  return stage==SpecialMoveMenuStage::denied?Banner::insufficient_stamina:
   stage==SpecialMoveMenuStage::choosing?Banner::choose_move:Banner::play_in_progress;
 }
 if(phase==FieldSessionPhase::human_action_menu || phase==FieldSessionPhase::restart_action_poll ||
    phase==FieldSessionPhase::restart_foul_style_poll)return Banner::choose_action;
 if(phase==FieldSessionPhase::restart_goal_foul_choice)
  return s.session.current.field.side?Banner::choose_keeper_action:Banner::choose_action;
 if(phase==FieldSessionPhase::restart_taker_poll)return Banner::choose_teammate;
 if(phase==FieldSessionPhase::restart_editor_options)return Banner::restart_editor_options;
 if(phase==FieldSessionPhase::restart_editor_player)return Banner::restart_editor_player;
 if(phase==FieldSessionPhase::restart_editor_move)return Banner::restart_editor_move;
 if(phase==FieldSessionPhase::restart_options)return Banner::restart_options;
 if(phase==FieldSessionPhase::restart_tactics)return Banner::restart_tactics;
 if(phase==FieldSessionPhase::restart_goal_foul_keeper_prepared)return Banner::restart_comparison;
 if(phase==FieldSessionPhase::restart_foul_result_ready)return Banner::restart_result;
 if(phase==FieldSessionPhase::field_one_two_partner)return Banner::choose_teammate;
 if(phase==FieldSessionPhase::restart_target_choice)return Banner::choose_teammate;
 if(phase==FieldSessionPhase::restart_target_poll && !s.session.current.field.side)return Banner::choose_pass_target;
 if(phase==FieldSessionPhase::ordinary_human_pass_target || (phase==FieldSessionPhase::ordinary_pass_defender_compared && s.session.area_sequence_result==4))
  return s.target_chooser ? Banner::choose_teammate : Banner::choose_pass_target;
 if(phase==FieldSessionPhase::field_contact_pending && s.session.current.field.side==11 && s.defense_menu && s.defense_menu->stage==MatchDefenseStage::polling)return Banner::choose_defense;
 if(phase==FieldSessionPhase::keeper_area_defense_ready || phase==FieldSessionPhase::keeper_area_defense_poll)return Banner::choose_defense;
 if(phase==FieldSessionPhase::keeper_presentation_pending && s.session.current.field.side==11 && s.session.action && s.session.action->menu_route==4)return Banner::choose_keeper_action;
 if(open_play_player(s))return s.session.current.field.side==0 ? Banner::your_possession : Banner::opponent_possession;
 if(phase==FieldSessionPhase::goal_celebration_pending)return Banner::goal;
 if(phase==FieldSessionPhase::route1_shot_presentation_pending)return Banner::shot_placeholder;
 if(phase==FieldSessionPhase::route1_defender_presentation_pending || phase==FieldSessionPhase::restart_contact_prepared ||
    phase==FieldSessionPhase::restart_contact_result)return Banner::defender_placeholder;
 if(phase>=FieldSessionPhase::observed_period_display && phase<=FieldSessionPhase::observed_interval_restart)return Banner::halftime;
 if(phase>=FieldSessionPhase::goal_kickoff_pending && phase<=FieldSessionPhase::kickoff_control_pending)return Banner::kickoff;
 return Banner::play_in_progress;
}
struct ClassicPauseText {
 std::wstring_view resume_help;
 std::wstring_view checkpoint_saved;
};
ClassicPauseText classic_pause_text(ClassicLanguage language) {
 switch(language) {
 case ClassicLanguage::arabic:return {L"اضغط مفتاح المسافة للمتابعة.",L"تم الحفظ"};
 case ClassicLanguage::japanese:return {L"Spaceキーで再開。",L"保存しました"};
 default:return {L"Press Space to continue.",L"Saved"};
 }
}
PracticeLanguage classic_pass_notice_language(ClassicLanguage language) {
 switch(language) {
 case ClassicLanguage::arabic:return PracticeLanguage::arabic;
 case ClassicLanguage::japanese:return PracticeLanguage::japanese;
 default:return PracticeLanguage::english;
 }
}
void render_pass_notice(HDC dc,const App& app,PracticeLanguage language) {
 const auto outcome=app.playback ? app.playback->pass_outcome() :
                    app.classic_playback ? app.classic_playback->pass_outcome() : app.last_pass;
 if(!outcome)return;
 UINT style=DT_CENTER|DT_VCENTER|DT_SINGLELINE;
 if(language==PracticeLanguage::arabic)style|=DT_RTLREADING;
 fill(dc,425,724,350,30,gold);
 fill(dc,425,724,3,30,outcome->home_team ? home : away);
 label(dc,pass_outcome_text(*outcome,language),433,724,334,30,18,ink,true,style);
}
void render(HDC dc,const App& app) {
 if(app.practice_setup){render_practice_setup(dc,app);return;}
 if(app.practice || app.playback){
  render_practice(dc,app);
  render_pass_notice(dc,app,app.practice_language);
  return;
 }
 using Banner=ClassicBannerKind;
 using Menu=ClassicActionMenuKind;
 const auto language=app.classic_language;
 const auto chrome=classic_chrome_text(language);
 const bool rtl=is_classic_rtl(language);
 const int pitch_shift=rtl ? rtl_pitch_shift : 0;
 const int pitch_left=pitch_x+pitch_shift;
 const auto player_x=[pitch_shift](unsigned x){return px(x)+pitch_shift;};
 const int title_x=rtl ? 720 : 40;
 const int panel_x=rtl ? 40 : 880;
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
 const UINT centered=DT_TOP|DT_CENTER|reading;
 const UINT wrapped=aligned|DT_WORDBREAK;
 const auto& state=app.classic_playback ? app.classic_playback->state() : app.state;
 const auto& field=state.session.current.field;
 const bool editor_options=state.session.phase==FieldSessionPhase::restart_editor_options;
 const bool editor_selecting=state.session.phase==FieldSessionPhase::restart_editor_player;
 const bool editor_moving=state.session.phase==FieldSessionPhase::restart_editor_move;
 const bool editor_active=editor_options || editor_selecting || editor_moving;
 const bool keeper_outlet_pending=state.session.phase==FieldSessionPhase::keeper_outlet_pending;
 const bool restart_options=state.session.phase==FieldSessionPhase::restart_options;
 const bool restart_tactics=state.session.phase==FieldSessionPhase::restart_tactics;
 std::optional<std::uint8_t> editor_player;
 if((editor_selecting || editor_moving) && state.session.boundary_restart) {
  const auto selected=state.session.boundary_restart->recipient5fc;
  if(selected && *selected>=1 && *selected<=10 && *selected!=field.ball_owner)editor_player=selected;
 }
 const auto controlled=open_play_player(state);
 const auto phase_banner=classic_phase_banner(state);
 fill(dc,0,0,width,height,RGB(232,238,226));
 fill(dc,0,0,width,118,ink);
 label(dc,chrome.game_title,title_x,20,440,45,34,paper,true,aligned);
 label(dc,app.classic_playback ? chrome.replay_subtitle : chrome.live_subtitle,rtl ? title_x : 42,67,
       rtl ? 440 : 520,28,18,RGB(187,212,198),false,aligned);
 if(app.classic_playback && app.classic_playback->legacy_recorded_rules()) {
  const auto note=language==ClassicLanguage::arabic ? L"تسجيل قديم" :
                  language==ClassicLanguage::japanese ? L"旧バージョンの記録" : L"Older recording";
  label(dc,note,rtl ? title_x : 42,94,rtl ? 440 : 520,20,15,RGB(187,212,198),false,aligned);
 }
 const auto score=classic_score_text(state.session.score ? std::optional{state.session.score->left_goals} : std::nullopt,
                                     state.session.score ? std::optional{state.session.score->right_goals} : std::nullopt,language);
 label(dc,score,rtl ? 465 : 630,24,210,50,36,paper,true,centered);
 label(dc,classic_clock_text(state.session.current.clock.remaining,language),rtl ? 40 : 900,38,240,40,22,
       paper,true,DT_RIGHT|DT_TOP|reading);
 fill(dc,pitch_left,pitch_y,pitch_w,pitch_h,grass);
 for(int x=0;x<10;x+=2)fill(dc,pitch_left+x*pitch_w/10,pitch_y,pitch_w/10,pitch_h,RGB(39,113,77));
 outline(dc,pitch_left,pitch_y,pitch_w,pitch_h,paper,3);fill(dc,pitch_left+pitch_w/2-1,pitch_y,3,pitch_h,paper);
 outline(dc,pitch_left,pitch_y+142,115,196,paper,3);outline(dc,pitch_left+pitch_w-115,pitch_y+142,115,196,paper,3);
 const auto old_brush=SelectObject(dc,GetStockObject(NULL_BRUSH));const auto pen=CreatePen(PS_SOLID,3,paper);const auto old_pen=SelectObject(dc,pen);
 Ellipse(dc,pitch_left+pitch_w/2-55,pitch_y+pitch_h/2-55,pitch_left+pitch_w/2+55,pitch_y+pitch_h/2+55);
 SelectObject(dc,old_pen);SelectObject(dc,old_brush);DeleteObject(pen);
 for(unsigned id=1;id<=21;++id){
  if(id==11)continue;const auto& p=field.motion[field_motion_index(static_cast<std::uint8_t>(id))];
  const auto x=p.x>>8,y=p.y>>8;if(x<48 || x>208 || y<80 || y>176)continue;
  const auto sx=player_x(x),sy=py(y);if(id==field.ball_owner)disc(dc,sx,sy,16,gold);
  disc(dc,sx,sy,12,id<11?home:away);label(dc,std::to_wstring(id),sx-12,sy-9,24,20,12,RGB(255,255,255),true,centered);
  if(controlled==id)outline(dc,sx-20,sy-20,41,41,paper,2);
  if(editor_moving && editor_player==id)outline(dc,sx-24,sy-24,49,49,paper,2);
 }
 if((state.session.phase==FieldSessionPhase::ordinary_human_pass_target || (state.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && state.session.area_sequence_result==4)) && state.session.human_pass_cursor){
  const auto cell=*state.session.human_pass_cursor;const int x=player_x((cell/12)*8+52),y=py((cell%12)*8+84);
  outline(dc,x-19,y-19,38,38,gold,3);
 }
 if((((state.session.phase==FieldSessionPhase::restart_target_poll || state.session.phase==FieldSessionPhase::restart_target_choice) &&
      !field.side) || editor_selecting || editor_moving) && state.session.boundary_restart && state.session.boundary_restart->cursor624) {
  const auto cell=*state.session.boundary_restart->cursor624;
  const int x=player_x((cell/12)*8+52),y=py((cell%12)*8+84);
  outline(dc,x-19,y-19,38,38,gold,3);
 }
 const auto ball=match_ball_view(state);const int bx=player_x(ball.x),by=py(ball.y);
 if(bx>=pitch_left && bx<=pitch_left+pitch_w && by>=pitch_y && by<=pitch_y+pitch_h){disc(dc,bx,by,6,ink);disc(dc,bx,by,4,paper);}
 if((!app.paused || app.classic_playback) && is_placeholder_presentation_pending(state.session.phase)) {
  const auto banner=classic_placeholder_banner(language);
  const int banner_width=banner.right-banner.left;
  fill(dc,banner.left,banner.top,banner_width,banner.bottom-banner.top,ink);
  label(dc,classic_banner_text(phase_banner,language),banner.left+10,banner.top+14,banner_width-20,36,24,paper,true,
        rtl ? aligned : centered);
 }
 const auto panel_title=keeper_outlet_pending ? classic_player_slot_text(field.ball_owner,language)+L" · "+classic_action_label(Menu::attack,1,language) :
                        editor_moving && editor_player ? classic_restart_editor_move_text(*editor_player,language) :
                        std::wstring(classic_banner_text(phase_banner,language));
 label(dc,panel_title,panel_x,152,285,52,23,ink,true,wrapped,true);
 auto instructions=app.classic_playback ? chrome.replay_controls : controlled ? chrome.open_play_controls : chrome.menu_controls;
 if(!app.classic_playback && state.session.special_move_context && state.session.special_move_context->menu)
  instructions=state.session.special_move_context->menu->stage==SpecialMoveMenuStage::choosing?
   classic_special_move_help(language):std::wstring_view{};
 if(!app.classic_playback && editor_active)instructions=classic_restart_editor_help(phase_banner,language);
 if(!app.classic_playback && keeper_outlet_pending)instructions=L"";
 if(!app.classic_playback && state.session.phase==FieldSessionPhase::goal_celebration_pending)instructions=L"";
 if(!app.classic_playback && restart_options)instructions=classic_restart_editor_help(Banner::restart_editor_options,language);
 if(!app.classic_playback && restart_tactics)instructions=L"";
 if(!app.classic_playback && state.session.phase==FieldSessionPhase::restart_target_poll)
  instructions=chrome.pass_target_help.substr(0,chrome.pass_target_help.find(L'\n'));
 if(!app.classic_playback && (state.session.phase==FieldSessionPhase::restart_goal_foul_choice ||
    state.session.phase==FieldSessionPhase::restart_taker_poll ||
    state.session.phase==FieldSessionPhase::restart_foul_style_poll))
  instructions=chrome.menu_controls.substr(0,chrome.menu_controls.find(L"\nX"));
 if(!app.classic_playback && (state.session.phase==FieldSessionPhase::restart_contact_prepared ||
    state.session.phase==FieldSessionPhase::restart_contact_result))instructions=chrome.defenders_set_prompt;
 if(!app.classic_playback && (state.session.phase==FieldSessionPhase::restart_goal_foul_keeper_prepared ||
    state.session.phase==FieldSessionPhase::restart_foul_result_ready))instructions=L"";
 label(dc,instructions,panel_x,205,285,140,18,ink,false,wrapped);
 if(controlled)
  label(dc,classic_controlled_player_text(*controlled,field.side==0,language),panel_x,355,280,60,19,ink,true,wrapped);
 if((state.session.phase==FieldSessionPhase::restart_contact_prepared || state.session.phase==FieldSessionPhase::restart_contact_result) &&
    state.session.recovery && state.session.area_contact)
  label(dc,classic_player_slot_text(state.session.recovery->opposing_player,language),panel_x,355,280,60,19,ink,true,wrapped);
 if(state.session.phase==FieldSessionPhase::restart_taker_poll)
  label(dc,classic_player_slot_text(field.ball_owner,language),panel_x,355,280,60,19,ink,true,wrapped);
 if(editor_selecting)
  label(dc,editor_player ? classic_player_slot_text(*editor_player,language) :
        std::wstring(classic_restart_editor_empty_text(language)),panel_x,355,280,85,19,ink,true,wrapped);
 if((state.session.phase==FieldSessionPhase::restart_goal_foul_keeper_prepared ||
     state.session.phase==FieldSessionPhase::restart_foul_result_ready) && state.session.action && state.session.keeper_menu_action)
  label(dc,classic_restart_duel_text(state.session.action->action,*state.session.keeper_menu_action,
        state.session.phase==FieldSessionPhase::restart_foul_result_ready?
         std::optional<std::uint8_t>{state.session.area_sequence_result}:std::nullopt,language),
        panel_x,355,280,130,19,ink,true,wrapped);
 const auto menu_row=[&](unsigned i,std::uint8_t action,Menu menu,bool selected,int y) {
  std::wstring text(selected ? L">  " : L"   ");
  text+=classic_direction_label(static_cast<ClassicDirectionSlot>(i),language);
  text+=L"   ";
  text+=classic_action_label(menu,action,language);
  label(dc,text,panel_x,y+static_cast<int>(i)*29,290,27,17,selected?RGB(147,72,20):ink,selected,aligned);
 };
 if(restart_tactics)
  label(dc,classic_restart_tactics_notice(language),panel_x,355,280,120,19,ink,false,wrapped);
 if(state.session.special_move_context && state.session.special_move_context->menu) {
  const auto& menu=*state.session.special_move_context->menu;
  if(menu.stage==SpecialMoveMenuStage::choosing) {
   const unsigned first=menu.chooser.cursor>4?menu.chooser.cursor-4u:0u;
   const auto end=std::min<unsigned>(static_cast<unsigned>(menu.chooser.special_options.size()+1u),first+6u);
   for(unsigned i=first;i<end;++i) {
    const bool selected=i==menu.chooser.cursor;
    label(dc,std::wstring(selected?L">  ":L"   ")+classic_special_move_label(i,language),panel_x,
          355+static_cast<int>(i-first)*29,280,27,18,selected?RGB(147,72,20):ink,selected,aligned);
   }
  }
 } else if(restart_options && state.session.restart_options) {
  const auto selected=(state.session.restart_options->cursor&64u)?1u:0u;
  for(unsigned i=0;i<2;++i)
   label(dc,std::wstring(i==selected?L">  ":L"   ")+std::wstring(classic_restart_option_text(i==1,language)),
         panel_x,355+static_cast<int>(i)*34,280,30,19,i==selected?RGB(147,72,20):ink,i==selected,aligned);
 } else if(editor_options) {
  const auto selected=(state.session.area_special_cursor&64u)?1u:0u;
  for(unsigned i=0;i<2;++i)
   label(dc,std::wstring(i==selected?L">  ":L"   ")+std::wstring(classic_restart_editor_option_text(i==1,language)),
         panel_x,355+static_cast<int>(i)*34,280,30,19,i==selected?RGB(147,72,20):ink,i==selected,aligned);
 } else if(state.session.phase==FieldSessionPhase::restart_foul_style_poll) {
  const auto selected=(state.session.area_sequence_result&64u)?1u:0u;
  for(unsigned i=0;i<2;++i)
   label(dc,std::wstring(i==selected?L">  ":L"   ")+classic_restart_style_text(i,language),
         panel_x,355+static_cast<int>(i)*34,280,30,19,i==selected?RGB(147,72,20):ink,i==selected,aligned);
 } else if((state.session.phase==FieldSessionPhase::human_action_menu || state.session.phase==FieldSessionPhase::restart_action_poll ||
     state.session.phase==FieldSessionPhase::restart_goal_foul_choice) && state.session.action && app.content.data->action_menu){
  const auto& action=*state.session.action;const auto route=action.menu_route;
  if(route<app.content.data->action_menu->directions.size()){
   const auto& choices=app.content.data->action_menu->directions[route];
   for(unsigned i=0;i<4;++i){
    const bool selected=(action.cursor&128u) && (action.cursor&3u)==i;
    const auto kind=state.session.phase==FieldSessionPhase::restart_goal_foul_choice && field.side?Menu::keeper_save:Menu::attack;
    menu_row(i,choices[i],kind,selected,355);
   }
  }
 } else if(state.session.phase==FieldSessionPhase::ordinary_human_pass_target || state.session.phase==FieldSessionPhase::field_one_two_partner ||
           (!field.side && (state.session.phase==FieldSessionPhase::restart_target_poll || state.session.phase==FieldSessionPhase::restart_target_choice)) ||
           (state.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && state.session.area_sequence_result==4)) {
  const bool one_two=state.session.phase==FieldSessionPhase::field_one_two_partner;
  const bool choosing_teammate=state.target_chooser.has_value() || state.session.phase==FieldSessionPhase::restart_target_choice;
  auto target_help=choosing_teammate ? chrome.teammate_chooser_help : chrome.pass_target_help;
  // The throw aim grid has no return-to-action-menu operation.
  if(state.session.phase==FieldSessionPhase::restart_target_poll)
   target_help=target_help.substr(0,target_help.find(L'\n'));
  if(!one_two && state.session.phase!=FieldSessionPhase::restart_target_poll)
   label(dc,target_help,panel_x,355,280,85,17,ink,false,wrapped);
  const auto candidates=match_teammate_target_view(state);
  if(candidates){
   for(unsigned i=0;i<candidates->count && i<candidates->ids.size();++i){const bool selected=i==candidates->index;
    label(dc,std::wstring(selected?L">  ":L"   ")+classic_player_slot_text(candidates->ids[i],language),
          panel_x,(one_two?355:446)+static_cast<int>(i)*27,270,25,17,selected?RGB(147,72,20):ink,selected,aligned);
   }
  }
  if(one_two && (!candidates || !candidates->count))
   label(dc,classic_action_label(Menu::attack,255,language),panel_x,355,270,25,17,ink,false,aligned);
 } else if(state.session.phase==FieldSessionPhase::keeper_presentation_pending && state.session.current.field.side==11 && state.session.action && state.session.action->menu_route==4 && app.content.data->action_menu && app.content.data->action_menu->keeper_directions) {
  const auto& choices=*app.content.data->action_menu->keeper_directions;
  for(unsigned i=0;i<4;++i){
   const bool selected=(state.session.action->cursor&128u) && (state.session.action->cursor&3u)==i;
   menu_row(i,choices[i],Menu::keeper_save,selected,355);
  }
 } else if((state.session.phase==FieldSessionPhase::keeper_area_defense_ready || state.session.phase==FieldSessionPhase::keeper_area_defense_poll) && state.session.action && state.session.area_defense && state.session.scheduling && app.content.data->area_defense_menu) {
  const auto cursor=state.session.action->cursor;const auto count=state.session.current.field.selected_defenders;
  if(cursor>=count)label(dc,chrome.defenders_set_prompt,panel_x,355,280,60,17,ink,false,wrapped);
  else {
   const auto& content=*app.content.data->area_defense_menu;const auto id=state.session.scheduling->selected_ids[cursor];
   const auto* choices=id==0 ? (content.home_keeper_directions ? &*content.home_keeper_directions : nullptr) : &content.directions[state.session.action->menu_route==1 ? 1 : 2];
   label(dc,classic_player_slot_text(id,language),panel_x,350,280,28,17,ink,true,aligned);
   if(choices){
    for(unsigned i=0;i<4;++i){const auto action=(*choices)[i];const bool selected=action!=255 && state.session.area_defense->actions[cursor]==action;
     menu_row(i,action,id==0 ? Menu::area_keeper_defense : Menu::area_field_defense,selected,385);
    }
    label(dc,chrome.confirm_each_choice_hint,panel_x,511,280,50,16,ink,false,wrapped);
   }
  }
 } else if(state.session.phase==FieldSessionPhase::field_contact_pending && state.defense_menu) {
  const auto& menu=*state.defense_menu;
  if(menu.poll.cursor>=menu.defender_count)label(dc,chrome.defenders_set_prompt,panel_x,355,280,60,17,ink,false,wrapped);
  else if(app.content.data->area_defense_menu){
   label(dc,classic_defender_order_text(menu.poll.cursor+1,menu.defender_count,language),panel_x,350,280,28,17,ink,true,aligned);
   const auto& choices=app.content.data->area_defense_menu->directions[0];
   for(unsigned i=0;i<4;++i){const auto action=choices[i];const bool selected=action!=255 && menu.poll.defense.actions[menu.poll.cursor]==action;
    menu_row(i,action,Menu::field_defense,selected,385);
   }
   label(dc,chrome.confirm_each_choice_hint,panel_x,511,280,50,16,ink,false,wrapped);
  }
 }
 label(dc,chrome.legend_line,pitch_left,654,800,24,17,ink,false,aligned);
 label(dc,chrome.placeholder_Subline,pitch_left,688,780,24,16,RGB(71,94,82),false,aligned);
 if(app.recording)label(dc,chrome.checkpoint_hint,panel_x,627,290,28,17,ink,false,aligned);
 if(app.classic_playback) {
  const auto& replay=*app.classic_playback;
  const auto status_banner=state.last_sequence==replay.last_sequence() ? Banner::replay_ended :
                            replay.playing() ? Banner::replay_playing : Banner::replay_paused;
  const auto status=app.problem.empty() ? std::wstring(classic_banner_text(status_banner,language))+L"\n"+
                    classic_replay_step_text(state.last_sequence,replay.last_sequence(),language) : app.problem;
  label(dc,status,panel_x,570,285,64,18,ink,true,wrapped);
 } else if(app.paused){
  fill(dc,288,292,520,158,ink);outline(dc,288,292,520,158,gold,3);
  const auto status_banner=app.problem.empty() ? Banner::paused : Banner::play_stopped;
  label(dc,classic_banner_text(status_banner,language),312,309,470,38,27,paper,true,aligned);
  auto message=app.checkpoint_message;
  if(!app.problem.empty()) {
   if(!message.empty())message+=L"\n";
   message+=app.problem;
  }
  if(message.empty())message=classic_pause_text(language).resume_help;
  label(dc,message,312,354,470,80,18,paper,false,wrapped);
 }
 render_pass_notice(dc,app,classic_pass_notice_language(language));
}
void render_practice_setup(HDC dc,const App& app) {
 const auto& setup=*app.practice_setup;
 const auto view=practice_setup_text(setup);
 const auto rtl=view.right_to_left;
 const UINT aligned=DT_TOP|(rtl ? DT_RIGHT|DT_RTLREADING : DT_LEFT);
 fill(dc,0,0,width,height,RGB(232,238,226));
 fill(dc,0,0,width,118,ink);
 label(dc,setup.title(),140,35,920,50,34,paper,true,aligned);
 const bool compact=setup.has_saved_match || setup.mode_selectable;
 const int row_height=compact ? 57 : 70;
 int y=150;
 for(unsigned row=0;row<view.labels.size();++row) {
  if(!setup.shows(static_cast<PracticeSetupField>(row)))continue;
  const auto selected=row==static_cast<unsigned>(setup.field);
  fill(dc,140,y,920,row_height,selected ? paper : RGB(219,228,216));
  if(selected)outline(dc,140,y,920,row_height,gold,3);
  label(dc,view.labels[row],rtl ? 722 : 175,y+(row_height-30)/2,302,38,22,ink,true,aligned);
  if(row==static_cast<unsigned>(PracticeSetupField::lineup))
   label(dc,view.values[row],rtl ? 188 : 525,y+9,485,row_height-14,20,ink,false,aligned|DT_WORDBREAK);
  else label(dc,view.values[row],rtl ? 188 : 525,y+(row_height-32)/2,485,40,24,ink,false,aligned);
  y+=row_height+(compact ? 10 : 14);
 }
 label(dc,view.controls,140,y+6,920,66,19,ink,false,aligned|DT_WORDBREAK);
 if(!app.problem.empty())label(dc,app.problem,140,y+80,920,60,19,ink,false,DT_LEFT|DT_TOP|DT_WORDBREAK);
}

void render_practice(HDC dc,const App& app) {
 const auto& run=app.playback ? app.playback->run() : *app.practice;
 const auto& match=run.match;
 auto view=app.playback ? practice_playback_text(*app.playback,app.practice_language)
                        : practice_view_text(run,app.practice_language,app.completion_report!=PracticeCompletionReport::none);
 const auto score=std::to_wstring(match.score()[0])+L" : "+std::to_wstring(match.score()[1]);
 const auto phase=match.phase();
 if(app.loopback && app.loopback->waiting_for_player() && !app.paused && phase!=PracticePhase::full_time)
  view.help.insert(0,std::wstring(practice_waiting_for_player(app.practice_language))+L"\n\n");
 const auto tackle_ready=match.can_tackle();
 const auto pass_blocker=match.pass_target_blocker();
 const auto rtl=view.right_to_left;
 const auto pitch_shift=rtl ? rtl_pitch_shift : 0;
 const auto pitch_left=pitch_x+pitch_shift;
 const auto player_x=[pitch_shift](int x){return px(x+48)+pitch_shift;};
 const auto title_x=rtl ? 720 : 40;
 const auto panel_x=rtl ? 40 : 880;
 const UINT aligned=DT_TOP|(rtl ? DT_RIGHT|DT_RTLREADING : DT_LEFT);
 fill(dc,0,0,width,height,RGB(232,238,226));
 fill(dc,0,0,width,118,ink);
 label(dc,view.title,title_x,20,440,45,34,paper,true,aligned);
 label(dc,view.matchup,rtl ? title_x : 42,67,rtl ? 440 : 520,49,18,RGB(187,212,198),false,aligned|DT_WORDBREAK);
 if(rtl) {
  // The home score is on the right, like the first team name in the Arabic heading.
  label(dc,std::to_wstring(match.score()[0]),615,24,120,52,39,home,true,DT_LEFT|DT_TOP);
  label(dc,L":",580,24,40,52,39,paper,true,DT_CENTER|DT_TOP);
  label(dc,std::to_wstring(match.score()[1]),465,24,120,52,39,away,true,DT_RIGHT|DT_TOP);
 } else label(dc,score,600,24,210,52,39,paper,true,DT_CENTER|DT_TOP);
 label(dc,view.timer,rtl ? 40 : 900,38,240,42,22,paper,true,DT_RIGHT|DT_TOP|(rtl ? DT_RTLREADING : 0));
 label(dc,view.reward.empty() ? view.series_fixture : view.reward,rtl ? 40 : 900,76,240,30,20,paper,false,DT_RIGHT|DT_TOP|(rtl ? DT_RTLREADING : 0));
 label(dc,view.match_rules.empty() ? view.series_record : view.match_rules,pitch_left,122,pitch_w,24,17,ink,true,aligned);
 fill(dc,pitch_left,pitch_y,pitch_w,pitch_h,grass);
 for(int lane=0;lane<8;lane+=2)
  fill(dc,pitch_left+lane*pitch_w/8,pitch_y,pitch_w/8,pitch_h,RGB(39,113,77));
 outline(dc,pitch_left,pitch_y,pitch_w,pitch_h,paper,3);
 fill(dc,pitch_left+pitch_w/2-1,pitch_y,2,pitch_h,paper);
 outline(dc,pitch_left+2,pitch_y+180,70,120,paper);
 outline(dc,pitch_left+pitch_w-72,pitch_y+180,70,120,paper);
 if(match.choosing_pass()) {
  const auto from=match.players()[match.owner()],target=match.players()[match.pass_recipient()];
  const auto pen=CreatePen(PS_SOLID,3,pass_blocker ? away : gold);
  const auto previous=SelectObject(dc,pen);
  MoveToEx(dc,player_x(from.x),py(from.y+80),nullptr);
  LineTo(dc,player_x(target.x),py(target.y+80));
  SelectObject(dc,previous);
  DeleteObject(pen);
 }
 if(match.aiming_shot() || match.defending_shot()) {
  const auto from=match.ball(),target=match.shot_target();
  const auto pen=CreatePen(PS_SOLID,3,match.defending_shot() ? away : gold);
  const auto previous=SelectObject(dc,pen);
  MoveToEx(dc,player_x(from.x),py(from.y+80),nullptr);
  LineTo(dc,player_x(target.x),py(target.y+80));
  SelectObject(dc,previous);
  DeleteObject(pen);
 }
 for(unsigned id=0;id<match.players().size();++id) {
  const auto player=match.players()[id];
  const auto x=player_x(player.x),y=py(player.y+80);
  const bool target=match.choosing_pass() && id==match.pass_recipient();
  if(target)outline(dc,x-19,y-19,39,39,gold,3);
  if((phase==PracticePhase::open_play || match.defending_shot()) && match.player_is_controlled(id))
   outline(dc,x-19,y-19,39,39,tackle_ready && id==match.defender() ? gold : paper,3);
  disc(dc,x,y,12,match.is_home_player(id) ? home : away);
  label(dc,match.is_keeper(id) ? L"GK" : std::to_wstring(match.player_number(id)),x-11,y-8,22,20,12,paper,true,DT_CENTER|DT_TOP);
 }
 const auto ball=match.ball();
 disc(dc,player_x(ball.x)+6,py(ball.y+80)+8,6,ink);
 disc(dc,player_x(ball.x)+6,py(ball.y+80)+8,4,gold);

 label(dc,view.heading,panel_x,152,rtl ? 275 : 285,42,24,ink,true,aligned);
 label(dc,view.help,panel_x,205,275,180,19,ink,false,aligned|DT_WORDBREAK);
 label(dc,view.notice,panel_x,403,275,40,22,ink,true,aligned);
 if(!view.statistic_columns[0].empty()) {
  const std::array columns{panel_x+(rtl ? 58 : 157),panel_x+(rtl ? 0 : 217)};
  const auto label_x=panel_x+(rtl ? 117 : 0);
  const UINT centered=DT_TOP|DT_CENTER|(rtl ? DT_RTLREADING : 0);
  const bool expanded=view.statistic_count>4;
  const int header_y=expanded ? 302 : 329,row_step=expanded ? 20 : 23;
  for(unsigned team=0;team<columns.size();++team)
   label(dc,view.statistic_columns[team],columns[team],header_y,56,22,15,ink,true,centered);
  for(unsigned row=0;row<view.statistic_count;++row) {
   const auto y=header_y+22+static_cast<int>(row)*row_step;
   const auto& stat=view.statistics[row];
   label(dc,stat.label,label_x,y,156,22,16,ink,false,aligned);
   for(unsigned team=0;team<columns.size();++team)
    label(dc,stat.values[team],columns[team],y,56,22,16,ink,false,centered);
  }
 }
 if(!view.objective.empty()) {
  fill(dc,panel_x,451,275,188,paper);
  outline(dc,panel_x,451,275,188,ink);
  label(dc,view.challenge_detail,panel_x+12,462,251,28,18,ink,true,aligned);
  label(dc,view.objective,panel_x+12,495,251,137,15,ink,false,aligned,true);
 } else if(!view.challenge_title.empty()) {
  fill(dc,panel_x,451,275,138,paper);
  outline(dc,panel_x,451,275,138,ink);
  label(dc,view.challenge_title,panel_x+12,462,251,27,20,ink,true,aligned);
  label(dc,view.challenge_detail,panel_x+12,498,251,82,18,ink,false,aligned|DT_WORDBREAK);
 }
 label(dc,view.controls,pitch_left,654,pitch_w,68,17,ink,false,aligned|DT_WORDBREAK);
 if(app.paused && !app.playback) {
  fill(dc,288,292,520,158,ink);outline(dc,288,292,520,158,gold,3);
  label(dc,app.problem.empty()?view.paused_title:view.stopped_title,312,309,470,38,27,paper,true,aligned);
  const auto message=app.problem.empty() ? view.paused_help : std::wstring_view(app.problem);
  label(dc,message,312,354,470,60,18,paper,false,app.problem.empty()?aligned:DT_LEFT|DT_TOP);
 }
}
void render_check(const App& app,const std::filesystem::path& destination) {
 if(std::filesystem::exists(destination))throw std::runtime_error("Render check destination already exists");
 const auto frame=match_display_size(app);
 const auto pixel_bytes=frame.width*frame.height*4;
 BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=frame.width;info.bmiHeader.biHeight=-frame.height;
 info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
 const auto dc=CreateCompatibleDC(nullptr);void* pixels=nullptr;
 const auto bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
 if(!dc || !bitmap || !pixels){if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);throw std::runtime_error("Cannot create render check image");}
 const auto previous=SelectObject(dc,bitmap);
 if(app.aspect) {
  fill(dc,0,0,frame.width,frame.height,RGB(0,0,0));
  SetViewportOrgEx(dc,(frame.width-width)/2,(frame.height-height)/2,nullptr);
 }
 render(dc,app);GdiFlush();
 BITMAPFILEHEADER file{};file.bfType=0x4d42;file.bfOffBits=sizeof(file)+sizeof(info.bmiHeader);file.bfSize=file.bfOffBits+pixel_bytes;
 std::ofstream output(destination,std::ios::binary);output.write(reinterpret_cast<const char*>(&file),sizeof(file));
 output.write(reinterpret_cast<const char*>(&info.bmiHeader),sizeof(info.bmiHeader));output.write(static_cast<const char*>(pixels),pixel_bytes);
 output.close();SelectObject(dc,previous);DeleteObject(bitmap);DeleteDC(dc);
 if(!output)throw std::runtime_error("Cannot write render check image");
}
void advance_classic(App& app) {
 const bool awaiting_placeholder=is_placeholder_presentation_pending(app.state.session.phase);
 const bool placeholder_shown=awaiting_placeholder && app.painted_placeholder_sequence==app.state.last_sequence;
 if(awaiting_placeholder && !placeholder_shown)return;
 const auto keys=app.buttons.take(app.state);
 std::string reason,detail;
 try {
  const auto input=client_input(app.state,keys.held,keys.pressed,placeholder_shown);
  auto result=std::make_unique<MatchStepResult>(step_match(app.state,input,app.content));
  if(result->unsupported) {
   reason="Unsupported: "+std::string(capability_name(*result->unsupported))+" at phase "+
          std::to_string(static_cast<unsigned>(app.state.session.phase));
   detail=std::move(result->diagnostic);
  } else {
   if(app.recording)app.recording->accepted(keys,result->state);
   app.state=std::move(result->state);
   if(result->pass_outcome)app.show_pass(*result->pass_outcome);
   return;
  }
 } catch(const std::exception& error) {reason=std::string("Stopped: ")+error.what();}
 app.paused=true;
 app.clear_buttons();
 app.problem=widen(reason);
 if(!app.recording)return;
 if(!app.recorded_stop)app.recorded_stop=ClassicRecordedStop{app.state.last_sequence,keys,reason,std::move(detail)};
 auto& stop=*app.recorded_stop;
 if(stop.sequence!=app.state.last_sequence || (stop.diagnostic && stop.image && stop.checkpoint))return;
 // Retry only missing pieces, using the original stopped screen and input.
 auto current_problem=std::move(app.problem);
 app.problem=widen(stop.reason);
 const auto capture=[&](bool& saved,auto write) {
  if(saved)return;
  try {write();saved=true;}
  catch(const std::exception& error){current_problem+=L"\n"+widen(error.what());}
 };
 capture(stop.diagnostic,[&]{
  app.recording->stopped(stop.keys,app.state,stop.detail.empty() ? stop.reason : stop.reason+'\n'+stop.detail);
 });
 capture(stop.image,[&]{app.recording->write_new_file("stop.bmp",[&](const auto& path){render_check(app,path);});});
 capture(stop.checkpoint,[&]{app.recording->save("stop.cmjmatch",app.state);});
 app.problem=std::move(current_problem);
}
void practice_render_stage(App& app,const std::wstring& stage) {
 auto& run=*app.practice;
 const auto& match=run.match;
 const auto press=[&](std::uint8_t key) {
  app.buttons.press(key);
  app.buttons.release(key);
  const auto sample=app.buttons.take();
  app.show_practice_events(run.tick(sample,match.local_versus() ? sample : ClientButtonSample{}));
 };
 if(stage==L"receive-first" || stage==L"receive-second") {
  press(128); // Kickoff
  press(64);  // Action menu
  press(128); // Pass
  if(stage==L"receive-second")press(1);
  const auto recipient=match.pass_recipient();
  press(128);
  for(unsigned tick=0;tick<32 && match.phase()==PracticePhase::flight;++tick)
   app.show_practice_events(run.tick(app.buttons.take()));
  if(match.phase()!=PracticePhase::open_play || match.owner()!=recipient)
   throw std::runtime_error("Practice pass did not reach its selected teammate");
  return;
 }
 if(stage!=L"halftime" && stage!=L"full-time")
  throw std::invalid_argument("Render stage must be receive-first, receive-second, halftime or full-time");
 const auto stop=stage==L"halftime" ? PracticePhase::halftime : PracticePhase::full_time;
 const auto tick_budget=match.ticks_left()*3;
 for(unsigned tick=0;tick<tick_budget && match.phase()!=stop;++tick) {
  if(match.phase()==PracticePhase::kickoff || match.phase()==PracticePhase::halftime ||
     match.phase()==PracticePhase::goal_kick || match.phase()==PracticePhase::throw_in ||
     match.phase()==PracticePhase::corner_kick || match.phase()==PracticePhase::free_kick ||
     match.phase()==PracticePhase::penalty_kick)press(128);
  else run.tick(app.buttons.take());
 }
 if(match.phase()!=stop)throw std::runtime_error("Practice did not reach the requested render stage");
}
std::uint8_t key_mask(WPARAM key) {
 switch(key){case VK_RIGHT:return 1;case VK_LEFT:return 2;case VK_DOWN:return 4;case VK_UP:return 8;case 'X':return 64;case 'Z':return 128;default:return 0;}
}
std::uint8_t away_key_mask(WPARAM key) {
 switch(key) {case 'D':return 1;case 'A':return 2;case 'S':return 4;case 'W':return 8;
              case 'F':return 64;case 'G':return 128;default:return 0;}
}
std::optional<PlaybackControl> playback_control(WPARAM key) {
 switch(key) {
 case VK_SPACE:return PlaybackControl::toggle;
 case VK_LEFT:return PlaybackControl::backward_second;
 case VK_RIGHT:return PlaybackControl::forward_second;
 case VK_DOWN:return PlaybackControl::backward_tick;
 case VK_UP:return PlaybackControl::forward_tick;
 case VK_PRIOR:return PlaybackControl::previous_match_event;
 case VK_NEXT:return PlaybackControl::next_match_event;
 case VK_HOME:return PlaybackControl::first;
 case VK_END:return PlaybackControl::last;
 default:return std::nullopt;
 }
}
void choose_practice_setup(HWND window,App& app,ClientButtonSample buttons) {
 try {
  auto& setup=*app.practice_setup;
  const auto prior_series=setup.series;
  const auto prior_controllers=setup.controllers;
  const auto start=setup.tick(buttons);
  const bool changed_mode=prior_series!=setup.series || prior_controllers!=setup.controllers;
  if(changed_mode && app.practice_save_directory) {
   try {
    app.practice_latest_save=latest_practice_save(
     practice_save_folder(*app.practice_save_directory,setup.series,setup.controllers),setup.series,setup.controllers);
    setup.has_saved_match=app.practice_latest_save.has_value();
    app.problem.clear();
   } catch(...) {
    setup.series=prior_series;
    setup.controllers=prior_controllers;
    throw;
   }
  }
  if(app.practice_language!=setup.language || changed_mode) {
   app.practice_language=setup.language;
   SetWindowTextW(window,setup.title().data());
  }
  if(start) {
   const auto resume=setup.resume_selected();
   std::optional<PracticeContinuation> continuation;
   if(resume)continuation.emplace(read_practice_save(*app.practice_latest_save,setup.series,setup.controllers));
   auto run=continuation ? std::move(continuation->run) : setup.start();
   if(app.practice_save_directory) {
    const auto path=new_practice_save_path(practice_save_folder(*app.practice_save_directory,setup.series,setup.controllers));
    if(continuation)app.practice_capture.emplace(path,continuation->prefix,PracticeCaptureMode::save);
    else app.practice_capture.emplace(path,run,PracticeCaptureMode::save);
   } else if(app.practice_setup_log)app.practice_capture.emplace(*app.practice_setup_log,run);
   app.practice.emplace(std::move(run));
   app.paused=resume;
   app.practice_setup.reset();
   app.practice_setup_log.reset();
   app.clear_buttons();
   app.problem.clear();
   app.practice_timing.reset(PracticeTickSchedule::Clock::now());
  }
 } catch(const std::exception& error) {app.problem=widen(error.what());}
 InvalidateRect(window,nullptr,FALSE);
}
void toggle_pause(HWND window,App& app) {
 if(app.loopback_options && !app.loopback)return;
 if(app.loopback && app.loopback->disconnected() && !app.loopback->reconnect()) {
  std::cerr<<app.loopback->connection_error()<<'\n';
  return;
 }
 app.paused=!app.paused;
 app.clear_buttons();
 if(!app.paused) {
  app.problem.clear();
  app.checkpoint_message.clear();
  app.practice_timing.reset(PracticeTickSchedule::Clock::now());
 }
 InvalidateRect(window,nullptr,FALSE);
}
LRESULT CALLBACK window_proc(HWND window,UINT message,WPARAM wparam,LPARAM lparam) {
 auto* app=reinterpret_cast<App*>(GetWindowLongPtrW(window,GWLP_USERDATA));
 if(message==WM_NCCREATE){app=static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(app));}
 if(!app)return DefWindowProcW(window,message,wparam,lparam);
 switch(message){
 case WM_CREATE:{
  if(app->manual_classic_ticks)return 0;
  if(app->practice || app->practice_setup)app->xinput.open();
  app->practice_timing.reset(PracticeTickSchedule::Clock::now());
  const bool responsive=app->practice || app->practice_setup || app->playback || app->classic_playback;
  return SetTimer(window,1,app->loopback ? 8 : responsive ? 16 : 50,nullptr) ? 0 : -1;
 }
 case WM_SIZE:InvalidateRect(window,nullptr,FALSE);return 0;
 case WM_KILLFOCUS:
  app->clear_buttons();
  if(app->playback)app->playback->pause();
  if(app->classic_playback)app->classic_playback->pause();
  if(!app->practice_setup && !app->loopback)app->paused=true;
  InvalidateRect(window,nullptr,FALSE);return 0;
 case WM_KEYDOWN:{
  const auto repeated=(lparam&(1LL<<30))!=0;
  if(wparam==VK_ESCAPE){DestroyWindow(window);return 0;}
  if(wparam==VK_F5 && app->recording && !repeated) {
   app->paused=true;
   app->clear_buttons();
   const auto name="checkpoint-"+std::to_string(app->state.last_sequence)+".cmjmatch";
   try {
    app->recording->save(name,app->state);
    const auto text=classic_pause_text(app->classic_language);
    const auto filename=is_classic_rtl(app->classic_language) ? L"\u200e"+widen(name)+L"\u200e" : widen(name);
    app->checkpoint_message=std::wstring(text.checkpoint_saved)+L" "+filename+L"\n"+std::wstring(text.resume_help);
   } catch(const std::exception& error) {app->checkpoint_message=widen(error.what());}
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(app->playback || app->classic_playback) {
   const auto control=playback_control(wparam);
   if(control && !(repeated && *control==PlaybackControl::toggle)) {
    if(app->classic_playback) {
     try {app->classic_playback->control(*control);app->problem.clear();}
     catch(const std::exception& error){app->classic_playback->pause();app->problem=widen(error.what());}
    } else app->playback->control(*control);
    app->practice_timing.reset(PracticeTickSchedule::Clock::now());
    InvalidateRect(window,nullptr,FALSE);
   }
   return 0;
  }
  if(app->practice_setup) {
   const auto key=key_mask(wparam);
   if(!repeated && key)choose_practice_setup(window,*app,{key,key});
   return 0;
  }
  if(wparam==VK_SPACE && !repeated) {
   toggle_pause(window,*app);
   return 0;
  }
  if(!app->paused && (!repeated || !app->practice)) {
   if(app->practice) {
    app->practice_input.key(key_mask(wparam),true);
    if(app->practice->match.local_versus())app->practice_input.key(away_key_mask(wparam),true,true);
   } else app->buttons.press(key_mask(wparam));
  }
  return 0;
 }
 case WM_KEYUP:
  if(app->practice) {
   app->practice_input.key(key_mask(wparam),false);
   app->practice_input.key(away_key_mask(wparam),false,true);
  } else app->buttons.release(key_mask(wparam));
  return 0;
 case WM_TIMER:
  if(app->last_pass && std::chrono::steady_clock::now()>=app->pass_visible_until) {
   app->last_pass.reset();
   InvalidateRect(window,nullptr,FALSE);
  }
  if(app->practice_setup || app->practice) {
   const bool focused=GetFocus()==window;
   const bool versus=app->practice && app->practice->match.local_versus();
   const bool playing=focused && (app->practice_setup || !app->paused);
   const auto assigned_away=app->loopback_options ? std::optional<bool>{app->loopback_options->seat==PracticeSeat::away}
                                                  : std::nullopt;
   const bool pause=app->practice_input.poll(app->xinput.read,versus,playing,PracticeWin32Input::Clock::now(),assigned_away);
   if(app->practice_setup) {
    const auto buttons=app->practice_input.take();
    if(focused && buttons.pressed)choose_practice_setup(window,*app,buttons);
    return 0;
   }
   if(focused && pause)toggle_pause(window,*app);
  }
  if(app->loopback_options) {
   if(!app->loopback)return 0;
   try {
    const auto now=PracticeTickSchedule::Clock::now();
    auto changed=app->loopback->update(*app->practice,app->practice_capture ? &*app->practice_capture : nullptr,now);
    if(!app->paused && app->loopback->ready() && app->practice_timing.take(now)) {
     const bool away=app->loopback_options->seat==PracticeSeat::away;
     if(!app->loopback->submit(app->practice_input.take(away)))changed=true;
     app->practice_input.take(!away);
    }
    if(changed) {
     if(app->loopback->disconnected()) {
      std::cerr<<app->loopback->connection_error()<<'\n';
      app->paused=true;
      app->clear_buttons();
      app->problem=practice_reconnect_help(app->practice_language);
     }
     InvalidateRect(window,nullptr,FALSE);
    }
   } catch(const std::exception& error) {
    app->loopback.reset();
    app->paused=true;
    app->clear_buttons();
    app->problem=L"Stopped: "+widen(error.what());
    InvalidateRect(window,nullptr,FALSE);
   }
   return 0;
  }
  if(app->classic_playback) {
   if(app->classic_playback->playing()) {
    const auto count=app->practice_timing.take(PracticeTickSchedule::Clock::now());
    if(count) {
     try {app->classic_playback->advance(count);}
     catch(const std::exception& error){app->classic_playback->pause();app->problem=widen(error.what());}
     InvalidateRect(window,nullptr,FALSE);
    }
   }
   return 0;
  }
  if(app->playback) {
   if(app->playback->playing()) {
    const auto count=app->practice_timing.take(PracticeTickSchedule::Clock::now());
    if(count){app->playback->advance(count);InvalidateRect(window,nullptr,FALSE);}
   }
   return 0;
  }
  if(!app->paused){
   try {
    if(app->practice) {
     const auto count=app->practice_timing.take(PracticeTickSchedule::Clock::now());
     if(!count)return 0;
     for(unsigned tick=0;tick<count;++tick) {
      const auto keys=app->practice_input.take();
      const auto away=app->practice_input.take(true);
      if(const auto status=practice_completion_status(app->practice->match,keys,app->completion_report)) {
       app->completion_status=status;
       DestroyWindow(window);
       return 0;
      }
      if(app->practice_capture) {
       try {app->show_practice_events(app->practice_capture->tick(*app->practice,keys,away));}
       catch(...) {app->practice_capture.reset();throw;}
      } else app->show_practice_events(app->practice->tick(keys,away));
     }
    }
    else advance_classic(*app);
   } catch(const std::exception& error){app->paused=true;app->clear_buttons();app->problem=L"Stopped: "+widen(error.what());}
   InvalidateRect(window,nullptr,FALSE);
  }
  return 0;
 case WM_ERASEBKGND:return 1;
 case WM_PAINT:{
  const bool pending=!app->practice && !app->practice_setup && !app->classic_playback && !app->playback && !app->paused &&
                     IsWindowVisible(window) && !IsIconic(window) && is_placeholder_presentation_pending(app->state.session.phase);
  const auto update=pending ? CreateRectRgn(0,0,0,0) : nullptr;
  const auto update_kind=update ? GetUpdateRgn(window,update,FALSE) : ERROR;
  PAINTSTRUCT paint{};const auto screen=BeginPaint(window,&paint);RECT client{};GetClientRect(window,&client);
  const int w=client.right,h=client.bottom;if(w>0 && h>0){
   const auto memory=CreateCompatibleDC(screen);const auto bitmap=CreateCompatibleBitmap(screen,w,h);const auto old_bitmap=SelectObject(memory,bitmap);
   RECT area{0,0,w,h};FillRect(memory,&area,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
   const auto frame=match_display_size(*app);
   const auto scale=std::min(static_cast<double>(w)/frame.width,static_cast<double>(h)/frame.height);
   const int view_w=std::max(1,static_cast<int>(width*scale)),view_h=std::max(1,static_cast<int>(height*scale));
   SetMapMode(memory,MM_ANISOTROPIC);SetWindowExtEx(memory,width,height,nullptr);SetViewportExtEx(memory,view_w,view_h,nullptr);SetViewportOrgEx(memory,(w-view_w)/2,(h-view_h)/2,nullptr);
   render(memory,*app);
   POINT banner_pixels[2]{};
   bool have_banner=false;
   if(update_kind!=ERROR && update_kind!=NULLREGION) {
    const auto banner=classic_placeholder_banner(app->classic_language);
    banner_pixels[0]={banner.left,banner.top};
    banner_pixels[1]={banner.right,banner.bottom};
    have_banner=LPtoDP(memory,banner_pixels,2) && banner_pixels[0].x<banner_pixels[1].x && banner_pixels[0].y<banner_pixels[1].y;
   }
   SetMapMode(memory,MM_TEXT);SetViewportOrgEx(memory,0,0,nullptr);
   const bool painted=BitBlt(screen,0,0,w,h,memory,0,0,SRCCOPY)!=0;
   if(have_banner && painted && paint_covers_banner(screen,update,banner_pixels))
    app->painted_placeholder_sequence=app->state.last_sequence;
   SelectObject(memory,old_bitmap);DeleteObject(bitmap);DeleteDC(memory);
  }EndPaint(window,&paint);
  if(update)DeleteObject(update);
  return 0;
 }
 case WM_DESTROY:KillTimer(window,1);PostQuitMessage(app->completion_status);return 0;
 default:return DefWindowProcW(window,message,wparam,lparam);
 }
}
}

int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR,int show) {
 int argc=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);
 if(!argv)return 1;
 try {
  auto app=std::make_unique<App>();
  std::optional<std::filesystem::path> render_output;
  if(argc==1 || std::wstring(argv[1])==L"--practice") {
   unsigned half_seconds=30,lineup=1;
   bool have_half=false,have_lineup=false,latest_shared=false;
   bool choose_setup=argc==1,series=false;
   PracticeRules rules=PracticeRules::prototype;
   PracticeControllers controllers=PracticeControllers::solo;
   std::optional<std::wstring> fixture_path;
   std::optional<std::wstring> rebirth_path;
   std::optional<std::wstring> catalog_path;
   std::optional<std::wstring> render_stage;
   std::optional<std::wstring> resume_path;
   std::optional<std::wstring> watch_path;
   std::optional<std::uint32_t> match_host;
   bool buffered_match=false;
   std::optional<PracticeChallenge> challenge;
   std::optional<std::uint64_t> at_tick;
   std::optional<PracticeLanguage> language;
   std::optional<std::filesystem::path> log_path;
   std::optional<std::filesystem::path> save_directory;
   std::optional<std::filesystem::path> schedule;
   std::optional<std::filesystem::path> schedule_catalog;
   for(int i=2;i<argc;) {
    const std::wstring option=argv[i++];
    if(option==L"--setup" && !choose_setup)choose_setup=true;
    else if((option==L"--report-completion" || option==L"--report-result") &&
            app->completion_report==PracticeCompletionReport::none)
     app->completion_report=option==L"--report-result" ? PracticeCompletionReport::outcome : PracticeCompletionReport::finished;
    else if(option==L"--aspect" && i<argc && !app->aspect)
     app->aspect=parse_match_display_aspect(std::wstring_view(argv[i++]));
    else if(option==L"--series" && !series)series=true;
    else if(option==L"--versus" && controllers==PracticeControllers::solo)controllers=PracticeControllers::versus;
    else if(option==L"--keepers" && rules==PracticeRules::prototype)rules=PracticeRules::goalkeeping;
    else if(option==L"--restarts" && rules==PracticeRules::prototype)rules=PracticeRules::restarts;
    else if(option==L"--team-play" && rules==PracticeRules::prototype)rules=latest_team_practice_rules;
    else if(option==L"--half-seconds" && i<argc && !have_half) {
     half_seconds=number(argv[i++],600,"Half length must be 5 to 600 seconds");have_half=true;
    } else if(option==L"--lineup" && i<argc && !have_lineup) {
     lineup=number(argv[i++],PracticeMatch::lineup_count(),"Practice lineup number is out of range");have_lineup=true;
    } else if(option==L"--fixture" && i<argc && !fixture_path)fixture_path=argv[i++];
    else if(option==L"--fixtures" && i<argc && !catalog_path)catalog_path=argv[i++];
    else if(option==L"--rebirth" && i<argc && *argv[i] && !rebirth_path)rebirth_path=argv[i++];
    else if(option==L"--pass-challenge" && i<argc && !challenge)
     challenge.emplace(number(argv[i++],PracticeChallenge::maximum_target,"Pass challenge requires 1 to 100 completed passes"));
    else if(option==L"--recovery-challenge" && i<argc && !challenge)
     challenge.emplace(number(argv[i++],PracticeChallenge::maximum_target,"Recovery challenge requires 1 to 100 ball recoveries"),
                       PracticeChallengeType::recoveries);
    else if(option==L"--render-check" && i<argc && !render_output)render_output=std::filesystem::path(argv[i++]);
    else if(option==L"--render-stage" && i<argc && !render_stage)render_stage=argv[i++];
    else if(option==L"--resume" && i<argc && !resume_path)resume_path=argv[i++];
    else if(option==L"--watch" && i<argc && !watch_path)watch_path=argv[i++];
    else if(option==L"--at-tick" && i<argc && !at_tick && !latest_shared) {
     const std::wstring_view value=argv[i++];
     if(value==L"latest")latest_shared=true;
     else at_tick=wide_unsigned(value.data(),std::numeric_limits<std::uint64_t>::max(),"Invalid practice replay tick");
    }
    else if((option==L"--loopback-home" || option==L"--loopback-away") && i<argc && !app->loopback_options) {
     const auto port=number(argv[i++],65535,"Invalid shared match port");
     if(!port)throw std::invalid_argument("The shared match needs a port number");
     app->loopback_options=PracticeLoopbackOptions{static_cast<std::uint16_t>(port),
      option==L"--loopback-home" ? PracticeSeat::home : PracticeSeat::away};
    }
    else if(option==L"--buffered-match" && !buffered_match)buffered_match=true;
    else if(option==L"--match-host" && i<argc && !match_host) {
     const std::wstring_view address=argv[i++];
     if(address.find_first_not_of(L"0123456789.")!=std::wstring_view::npos)
      throw std::invalid_argument("Use a private IPv4 address for --match-host");
     std::string ascii_address;
     ascii_address.reserve(address.size());
     for(const auto character:address)ascii_address.push_back(static_cast<char>(character));
     match_host=parse_practice_host(ascii_address);
    }
    else if(option==L"--language" && i<argc && !language) {
     const std::wstring_view code=argv[i++];
     if(code==L"en")language=PracticeLanguage::english;
     else if(code==L"ar")language=PracticeLanguage::arabic;
     else if(code==L"ja")language=PracticeLanguage::japanese;
     else throw std::invalid_argument("Practice language must be en, ar or ja");
    }
    else if(option==L"--input-log" && i<argc && !log_path)log_path=std::filesystem::path(argv[i++]);
    else if(option==L"--save-directory" && i<argc && *argv[i] && !save_directory)
     save_directory=std::filesystem::path(argv[i++]);
    else if(option==L"--schedule" && i<argc && *argv[i] && !schedule)
     schedule=std::filesystem::path(argv[i++]);
    else if(option==L"--schedules" && i<argc && *argv[i] && !schedule_catalog)
     schedule_catalog=std::filesystem::path(argv[i++]);
    else throw std::invalid_argument("Usage: captain-match-window --practice [--setup] [--fixtures DIRECTORY] [--half-seconds 5..600] [--lineup N] [--pass-challenge N] [--language en|ar|ja] [--input-log NEW_FILE]\n"
     "       captain-match-window --practice --fixture FILE [--half-seconds 5..600] [--pass-challenge N] [--language en|ar|ja] [--input-log NEW_FILE]\n"
     "       captain-match-window --practice --rebirth FILE [--language en|ar|ja] [--input-log NEW_FILE] [--report-completion|--report-result]\n"
     "       captain-match-window --practice --resume INPUT_LOG [--at-tick TICK] [--language en|ar|ja] [--input-log NEW_FILE]\n"
     "       captain-match-window --practice --resume INPUT_LOG --loopback-home PORT or --loopback-away PORT [--match-host IPv4] [--at-tick TICK|latest] [--buffered-match]\n"
     "       captain-match-window --practice --watch INPUT_LOG [--at-tick TICK] [--language en|ar|ja]\n"
     "       captain-match-window --practice --series [--half-seconds 5..600] [--pass-challenge N] [--save-directory DIRECTORY]\n"
     "       captain-match-window --practice --schedule FILE [--half-seconds 5..600] [--save-directory DIRECTORY]\n"
     "       captain-match-window --practice --schedules DIRECTORY [--half-seconds 5..600] [--save-directory DIRECTORY]\n"
     "       Add --keepers for keeper saves, shot aiming and goal kicks.\n"
     "       Add --restarts for goalkeeping rules, throw-ins and corners.\n"
     "       Add --team-play for off-ball movement, goalkeepers and restarts.\n"
     "       Add --versus for two people on one keyboard.\n"
     "       Add --recovery-challenge N to win the ball back before halftime.\n"
     "       Add --save-directory DIRECTORY to save and continue matches from setup.");
   }
   app->practice_language=language.value_or(PracticeLanguage::english);
   if(app->completion_report!=PracticeCompletionReport::none && (!rebirth_path || render_output))
    throw std::invalid_argument("Match completion reporting requires a live Rebirth match");
   if(log_path && render_output)throw std::invalid_argument("Practice input logging requires a live window");
   if(save_directory && log_path)throw std::invalid_argument("Choose --save-directory or --input-log");
   if(at_tick && !resume_path && !watch_path)throw std::invalid_argument("--at-tick requires --resume or --watch");
   if(match_host) {
    if(!app->loopback_options)throw std::invalid_argument("--match-host requires a shared match seat");
    app->loopback_options->address=*match_host;
   }
   if(latest_shared && !app->loopback_options)throw std::invalid_argument("--at-tick latest requires a shared match");
   if(buffered_match && !app->loopback_options)throw std::invalid_argument("--buffered-match requires a shared match seat");
   if(app->loopback_options) {
    app->loopback_options->buffered=buffered_match;
    if(!resume_path || render_output)
     throw std::invalid_argument("A shared match requires --resume with a Local Versus recording");
    if(!at_tick && !latest_shared)at_tick=0;
   }
   const bool requested_setup=choose_setup;
   if(catalog_path || save_directory || schedule_catalog)choose_setup=true;
   if(schedule || schedule_catalog)series=true;
   if(rebirth_path && (choose_setup || series || have_lineup || have_half || resume_path || watch_path ||
                       challenge || rules!=PracticeRules::prototype || controllers!=PracticeControllers::solo))
    throw std::invalid_argument("A Rebirth scenario supplies the rules and objective for a new solo match");
   if(schedule && schedule_catalog)throw std::invalid_argument("Choose --schedule or --schedules");
   if(series && (catalog_path || fixture_path || have_lineup || resume_path || watch_path))
    throw std::invalid_argument("--series uses its own fixture order");
   if(fixture_path && (have_lineup || choose_setup || resume_path || watch_path))
    throw std::invalid_argument("--fixture starts a fresh match with a custom lineup");
   if(challenge && (resume_path || watch_path))
    throw std::invalid_argument("The recording supplies the practice challenge");
   if(rules!=PracticeRules::prototype && (resume_path || watch_path))
    throw std::invalid_argument("The recording supplies the match rules");
   if(controllers==PracticeControllers::versus) {
    if(resume_path || watch_path)throw std::invalid_argument("The recording supplies the player mode");
    if(rules==PracticeRules::prototype)rules=latest_team_practice_rules;
   }
   if(watch_path) {
    if(choose_setup || resume_path || log_path || have_half || have_lineup || render_stage)
     throw std::invalid_argument("--watch opens a recording with its original lineup and half length");
    auto input=open_file(watch_path->c_str());
    app->playback.emplace(input);
    if(at_tick)app->playback->seek(*at_tick);
   } else if(choose_setup) {
    if(resume_path || render_stage)throw std::invalid_argument("The practice setup starts a new match");
    if(half_seconds<5)throw std::invalid_argument("Half length must be 5 to 600 seconds");
    (void)PracticeMatch::lineup_data(lineup);
    app->practice_setup.emplace(PracticeSetup{lineup,half_seconds,app->practice_language});
    app->practice_setup->mode_selectable=requested_setup && !series;
    if(series) {
     if(schedule)app->practice_setup->fixed_schedule=std::move(*schedule);
     if(schedule_catalog)app->practice_setup->schedule_catalog=load_practice_schedule_catalog(*schedule_catalog);
     app->practice_setup->use_series();
    }
    app->practice_setup->challenge=challenge;
    app->practice_setup->rules=rules;
    app->practice_setup->controllers=controllers;
    if(catalog_path)app->practice_setup->imported_lineups=load_practice_lineups(std::filesystem::path(*catalog_path));
    if(save_directory) {
     app->practice_latest_save=latest_practice_save(practice_save_folder(*save_directory,series,controllers),series,controllers);
     app->practice_setup->has_saved_match=app->practice_latest_save.has_value();
     app->practice_save_directory=std::move(save_directory);
    }
    app->practice_setup_log=log_path;
    app->paused=false;
   } else if(resume_path) {
    if(have_half || have_lineup || render_stage)
     throw std::invalid_argument("The practice recording supplies the lineup, half length and match state");
    auto input=open_file(resume_path->c_str());
    std::optional<std::string> recorded_prefix;
    auto snapshot_tick=at_tick.value_or(0);
    if(log_path || latest_shared) {
     const auto tail=latest_shared ? PracticeReplayTail::confirmed_prefix : PracticeReplayTail::strict;
     auto continuation=load_practice_continuation(input,at_tick,tail);
     snapshot_tick=continuation.ticks;
     if(log_path)recorded_prefix=std::move(continuation.prefix);
     app->practice.emplace(std::move(continuation.run));
    } else app->practice.emplace(replay_practice(input,at_tick).run);
    if(app->loopback_options) {
     app->loopback=std::make_unique<PracticeLoopback>(*app->practice,*app->loopback_options,snapshot_tick);
     app->paused=false;
    }
    if(log_path)app->practice_capture.emplace(*log_path,*recorded_prefix);
   } else {
    if(rebirth_path) {
     auto scenario=open_file(rebirth_path->c_str());
     std::optional<PracticeLineup> fixture;
     if(fixture_path) {
      auto source=open_file(fixture_path->c_str());
      fixture=load_practice_lineup(source);
     }
     app->practice.emplace(start_rebirth(scenario,std::move(fixture)));
    } else if(series) {
     auto fixtures=schedule ? load_practice_schedule(*schedule) : std::vector<PracticeLineup>{};
     app->practice.emplace(PracticeRun::start_series(half_seconds,challenge,std::move(fixtures),rules,controllers));
    }
    else if(fixture_path) {
     auto fixture=open_file(fixture_path->c_str());
     app->practice.emplace(PracticeRun{PracticeMatch(half_seconds,load_practice_lineup(fixture),rules,controllers),challenge});
    } else app->practice.emplace(PracticeRun{PracticeMatch(half_seconds,lineup,rules,controllers),challenge});
    app->paused=false;
    if(render_stage) {
     if(!render_output)throw std::invalid_argument("A practice render stage requires a render check image path");
     practice_render_stage(*app,*render_stage);
    }
    if(log_path)app->practice_capture.emplace(*log_path,*app->practice);
   }
  } else {
  if(argc<3)throw std::invalid_argument(
   "Usage: captain-match-window PACK SNAPSHOT|--first-match --distance FILE --velocity FILE [initialization options]\n"
   "       captain-match-window PACK --resume SAVE [--distance FILE] [--velocity FILE] [--aspect 4:3|16:9]\n"
   "       captain-match-window PACK --watch DIRECTORY [--at-sequence N] [--distance FILE] [--velocity FILE]\n"
   "       Use --language en|ar|ja to set the Classic display language.\n"
   "       Add --manual-ticks for externally scheduled native-window QA.\n"
   "       Add --restart-provider PACK for explicit old-content restart compatibility.\n"
   "       Add --record NEW_DIRECTORY to record Classic inputs and checkpoints.");
  const std::wstring_view launch=argv[2];
  const bool first_match=launch==L"--first-match",resume=launch==L"--resume",watch=launch==L"--watch";
  const bool saved_start=resume || watch;
  if(resume && argc<4)throw std::invalid_argument("Expected --resume SAVE");
  if(watch && argc<4)throw std::invalid_argument("Expected --watch RECORDING_DIRECTORY");
  MatchConfig config{};config.mode=MatchTimingMode::provisional_demo;config.seed=first_match ? 3 : 1;
  if(!first_match && !saved_start){auto snapshot=open_file(argv[2]);config.initial=load_phase_session(snapshot);}
  const wchar_t* distance_path=nullptr;
  const wchar_t* velocity_path=nullptr;
  const wchar_t* restart_provider_path=nullptr;
  std::optional<std::filesystem::path> record_directory;
  std::optional<std::uint64_t> replay_sequence;
  std::optional<ClassicLanguage> language;
  bool have_seed=false,have_score=false;
  for(int i=saved_start ? 4 : 3;i<argc;){const std::wstring option=argv[i++];
   if(option==L"--distance" && i<argc && !distance_path)distance_path=argv[i++];
   else if(option==L"--restart-provider" && i<argc && !restart_provider_path)restart_provider_path=argv[i++];
   else if(option==L"--manual-ticks" && !app->manual_classic_ticks)app->manual_classic_ticks=true;
   else if(option==L"--record" && i<argc && !record_directory)record_directory=argv[i++];
   else if(watch && option==L"--at-sequence" && i<argc && !replay_sequence)
    replay_sequence=wide_unsigned(argv[i++],std::numeric_limits<std::uint64_t>::max(),"Invalid Classic replay sequence");
   else if(option==L"--aspect" && i<argc && !app->aspect)
    app->aspect=parse_match_display_aspect(std::wstring_view(argv[i++]));
   else if(option==L"--language" && i<argc && !language) {
    language=parse_classic_language(std::wstring_view(argv[i++]));
    if(!language)throw std::invalid_argument("Classic language must be en, ar or ja");
   }
   else if(option==L"--velocity" && i<argc && !velocity_path)velocity_path=argv[i++];
   else if(!saved_start && option==L"--seed" && i<argc && !have_seed){config.seed=number(argv[i++],0xffffffffu,"Seed must be 1..4294967295");have_seed=true;}
   else if(!saved_start && option==L"--ball-fractions" && i+1<argc && !config.ball_fraction){const auto x=number(argv[i++],255,"Fraction must be 0..255");const auto y=number(argv[i++],255,"Fraction must be 0..255");config.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(x),static_cast<std::uint8_t>(y)};}
   else if(!saved_start && option==L"--retained-defense-action" && i<argc && !config.retained_defense_action) {
    const auto action=number(argv[i++],19,"Retained action must be 0..9, 18 or 19");
    if(action>9 && action!=18 && action!=19)throw std::invalid_argument("Retained action must be 0..9, 18 or 19");
    config.retained_defense_action=static_cast<std::uint8_t>(action);
   }
   else if(!saved_start && option==L"--home-keeper-y" && i<argc && !config.home_keeper_y)config.home_keeper_y=static_cast<std::uint8_t>(number(argv[i++],255,"Home keeper Y must be 0..255"));
   else if(!saved_start && option==L"--score" && i+2<argc && !have_score){
    if(first_match || config.initial->score)throw std::invalid_argument("First match or snapshot already contains score metadata");
    const auto left=number(argv[i++],255,"Score bytes must be 0..255");const auto right=number(argv[i++],255,"Score bytes must be 0..255");const auto kickoff=number(argv[i++],255,"Kickoff byte must be 0..255");
    config.initial->score=MatchScoreContext{static_cast<std::uint8_t>(left),static_cast<std::uint8_t>(right),static_cast<std::uint8_t>(kickoff)};have_score=true;
   }
   else if(option==L"--render-check" && i<argc && !render_output)render_output=std::filesystem::path(argv[i++]);
   else throw std::invalid_argument("Invalid, incomplete or repeated option");
  }
  app->classic_language=language.value_or(ClassicLanguage::english);
  if(record_directory && render_output)throw std::invalid_argument("Choose a recording or a render check");
  if(watch && record_directory)throw std::invalid_argument("Classic replay uses the existing recording directory");
  if(!saved_start && (!distance_path || !velocity_path || !config.seed))throw std::invalid_argument("Distance, velocity and a nonzero seed are required");
  if(first_match && (config.ball_fraction || config.retained_defense_action || config.home_keeper_y))
   throw std::invalid_argument("First-match startup supplies its own initial metadata");
  const auto pack_bytes=read_match_bytes(argv[1]);
  std::optional<std::string> distance_bytes,velocity_bytes;
  if(distance_path)distance_bytes=read_match_bytes(distance_path);
  if(velocity_path)velocity_bytes=read_match_bytes(velocity_path);
  const auto identity=match_content_identity(pack_bytes,distance_bytes,velocity_bytes);
  if(resume) {
   auto saved=open_file(argv[3]);
   app->state=load_match_save(saved,identity);
  }
  std::istringstream pack_input(pack_bytes);
  app->content.data=load_shot_content(pack_input);
  if(restart_provider_path)
   app->content.restart_execution_provider=load_restart_execution_provider(pack_bytes,read_match_bytes(restart_provider_path));
  if(distance_bytes){std::istringstream input(*distance_bytes);app->content.pass_distance=read_pass_distance_content(input);}
  if(velocity_bytes){std::istringstream input(*velocity_bytes);app->content.ball_velocity=read_ball_velocity_content(input);}
  if(watch) {
   app->classic_playback.emplace(std::filesystem::path(argv[3]),app->content,identity);
   if(replay_sequence)app->classic_playback->seek(*replay_sequence);
  } else if(!resume) {
   auto start=std::make_unique<MatchStepResult>(first_match ? create_first_match(config.seed,app->content) : create_match(config,app->content));
   if(start->unsupported)throw std::runtime_error(std::string("Cannot start: ")+capability_name(*start->unsupported));
   app->state=std::move(start->state);
  }
  if(record_directory)app->recording.emplace(*record_directory,app->state,identity);
  }
  if(render_output){app->paused=false;render_check(*app,*render_output);LocalFree(argv);return 0;}
  WNDCLASSW type{};type.lpfnWndProc=window_proc;type.hInstance=instance;type.hCursor=LoadCursor(nullptr,IDC_ARROW);type.lpszClassName=L"CaptainMajidMatchWindow";
  if(!RegisterClassW(&type))throw std::runtime_error("Cannot register window class");
  const auto chrome_text=classic_chrome_text(app->classic_language);
  std::wstring title(app->classic_playback ? chrome_text.replay_subtitle
   : app->playback ? practice_playback_title(app->practice_language,static_cast<bool>(app->playback->run().rebirth))
   : app->practice_setup ? app->practice_setup->title()
   : (app->practice && app->practice->rebirth) ? rebirth_title(app->practice_language)
   : (app->practice && app->practice->series) ? practice_series_title(app->practice_language)
   : app->practice ? practice_title(app->practice_language)
   : std::wstring(chrome_text.game_title)+L" - "+std::wstring(chrome_text.live_subtitle));
  if(app->loopback_options)
   title=practice_shared_title(*app->practice,app->practice_language,app->loopback_options->seat==PracticeSeat::away);
  const auto frame=match_display_size(*app);
  RECT chrome{};
  if(app->aspect)AdjustWindowRect(&chrome,WS_OVERLAPPEDWINDOW,FALSE);
  else {chrome.right=16;chrome.bottom=39;}
  const int border_width=chrome.right-chrome.left,border_height=chrome.bottom-chrome.top;
  RECT work{};
  auto client_size=frame;
  if(SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0))
   client_size=fit_match_display(frame,{work.right-work.left-border_width,work.bottom-work.top-border_height});
  const auto window=CreateWindowExW(0,type.lpszClassName,title.data(),WS_OVERLAPPEDWINDOW,
   CW_USEDEFAULT,CW_USEDEFAULT,client_size.width+border_width,client_size.height+border_height,nullptr,nullptr,instance,app.get());
  if(!window)throw std::runtime_error("Cannot create match window");
  ShowWindow(window,show);UpdateWindow(window);MSG message{};
  while(GetMessageW(&message,nullptr,0,0)>0){TranslateMessage(&message);DispatchMessageW(&message);}
  if(app->recording)app->recording->save("end.cmjmatch",app->state);
  LocalFree(argv);return static_cast<int>(message.wParam);
 } catch(const std::exception& error) {
  if(show==SW_HIDE)std::cerr<<error.what()<<'\n';
  else {
   const auto message=widen(error.what());
   MessageBoxW(nullptr,message.c_str(),L"Captain Majid development window",MB_OK|MB_ICONERROR);
  }
  LocalFree(argv);
  return 1;
 }
}
