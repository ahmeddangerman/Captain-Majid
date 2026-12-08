#include "captain/chr_tile.hpp"
#include "captain/classic_agy_audio_mixer.hpp"
#include "captain/classic_agy_input_map.hpp"
#include "captain/classic_agy_match_clock_view.hpp"
#include "captain/classic_agy_match_flow.hpp"
#include "captain/classic_agy_match_stats.hpp"
#include "captain/classic_agy_password.hpp"
#include "captain/classic_agy_sprite_pack.hpp"
#include "captain/classic_agy_tactics.hpp"
#include "captain/classic_chr_catalog.hpp"
#include "captain/classic_campaign.hpp"
#include "captain/classic_fixture_content.hpp"
#include "captain/classic_fixture_roster.hpp"
#include "captain/classic_host_foundation_runtime.hpp"
#include "captain/classic_host_online_runtime.hpp"
#include "captain/classic_localization.hpp"
#include "captain/classic_original_password.hpp"
#include "captain/classic_pc_first_run_config.hpp"
#include "captain/classic_result.hpp"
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
#include <mmsystem.h>
#include <shellapi.h>
#include "classic_host_audio.hpp"
#include "classic_host_ct2_cinematic.hpp"
#include "classic_host_duel_cutin.hpp"
#include "classic_host_mods.hpp"
#include "classic_host_offline_extras.hpp"
#include "classic_host_story.hpp"
#include "classic_match_playback.hpp"
#include "classic_match_recording.hpp"
#include "match_display_aspect.hpp"
#include "practice_input_win32.hpp"
#include "practice_loopback.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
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
#include <unordered_map>
#include <vector>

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
 for(const wchar_t* p=text;*p;++p) {
  if(*p<L'0' || *p>L'9')throw std::invalid_argument(message);
 }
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
struct Win32WaveOutPlayer {
 static constexpr std::size_t kBufferCount=4u;
 static constexpr std::size_t kFramesPerBuffer=1024u;
 using OpenFn=MMRESULT (WINAPI*)(LPHWAVEOUT,UINT,LPCWAVEFORMATEX,DWORD_PTR,DWORD_PTR,DWORD);
 using PrepareFn=MMRESULT (WINAPI*)(HWAVEOUT,LPWAVEHDR,UINT);
 using UnprepareFn=MMRESULT (WINAPI*)(HWAVEOUT,LPWAVEHDR,UINT);
 using WriteFn=MMRESULT (WINAPI*)(HWAVEOUT,LPWAVEHDR,UINT);
 using ResetFn=MMRESULT (WINAPI*)(HWAVEOUT);
 using CloseFn=MMRESULT (WINAPI*)(HWAVEOUT);

 HMODULE winmm=nullptr;
 OpenFn wave_open=nullptr;
 PrepareFn wave_prepare=nullptr;
 UnprepareFn wave_unprepare=nullptr;
 WriteFn wave_write=nullptr;
 ResetFn wave_reset=nullptr;
 CloseFn wave_close=nullptr;
 HWAVEOUT device=nullptr;
 std::array<std::vector<std::int16_t>,kBufferCount> buffers{};
 std::array<WAVEHDR,kBufferCount> headers{};
 std::array<bool,kBufferCount> active{};

 ~Win32WaveOutPlayer(){close();}

 void open(std::uint32_t sample_rate) {
  if(device)return;
  winmm=LoadLibraryExW(L"winmm.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
  if(!winmm)return;
  wave_open=reinterpret_cast<OpenFn>(GetProcAddress(winmm,"waveOutOpen"));
  wave_prepare=reinterpret_cast<PrepareFn>(GetProcAddress(winmm,"waveOutPrepareHeader"));
  wave_unprepare=reinterpret_cast<UnprepareFn>(GetProcAddress(winmm,"waveOutUnprepareHeader"));
  wave_write=reinterpret_cast<WriteFn>(GetProcAddress(winmm,"waveOutWrite"));
  wave_reset=reinterpret_cast<ResetFn>(GetProcAddress(winmm,"waveOutReset"));
  wave_close=reinterpret_cast<CloseFn>(GetProcAddress(winmm,"waveOutClose"));
  if(!wave_open || !wave_prepare || !wave_unprepare || !wave_write || !wave_reset || !wave_close) {
   close();
   return;
  }
  WAVEFORMATEX fmt{};
  fmt.wFormatTag=WAVE_FORMAT_PCM;
  fmt.nChannels=2;
  fmt.nSamplesPerSec=sample_rate;
  fmt.wBitsPerSample=16;
  fmt.nBlockAlign=static_cast<WORD>(fmt.nChannels*(fmt.wBitsPerSample/8u));
  fmt.nAvgBytesPerSec=fmt.nSamplesPerSec*fmt.nBlockAlign;
  if(wave_open(&device,WAVE_MAPPER,&fmt,0,0,0)!=MMSYSERR_NOERROR || !device) {
   device=nullptr;
   close();
   return;
  }
  for(auto& buf:buffers)buf.assign(kFramesPerBuffer*2u,0);
  headers={};
  active={};
 }

 void pump(ClassicAudioMixer& mixer,ClassicHostAudioEngine* host_audio=nullptr) {
  if(!device || mixer.is_headless_silent() || mixer.is_muted())return;
  for(std::size_t idx=0;idx<kBufferCount;++idx) {
   if(active[idx]) {
    if((headers[idx].dwFlags & WHDR_DONE)==0u)continue;
    wave_unprepare(device,&headers[idx],sizeof(WAVEHDR));
    active[idx]=false;
   }
   if(host_audio)host_audio->render_frames(mixer,buffers[idx].data(),kFramesPerBuffer);
   else mixer.render_frames(buffers[idx].data(),kFramesPerBuffer);
   headers[idx]={};
   headers[idx].lpData=reinterpret_cast<LPSTR>(buffers[idx].data());
   headers[idx].dwBufferLength=static_cast<DWORD>(buffers[idx].size()*sizeof(std::int16_t));
   if(wave_prepare(device,&headers[idx],sizeof(WAVEHDR))==MMSYSERR_NOERROR) {
    if(wave_write(device,&headers[idx],sizeof(WAVEHDR))==MMSYSERR_NOERROR) {
     active[idx]=true;
    } else {
     wave_unprepare(device,&headers[idx],sizeof(WAVEHDR));
    }
   }
  }
 }

 void close() {
  if(device) {
   if(wave_reset)wave_reset(device);
   if(wave_unprepare) {
    for(std::size_t idx=0;idx<kBufferCount;++idx) {
     if(active[idx]) {
      wave_unprepare(device,&headers[idx],sizeof(WAVEHDR));
      active[idx]=false;
     }
    }
   }
   if(wave_close)wave_close(device);
   device=nullptr;
  }
  if(winmm) {
   FreeLibrary(winmm);
   winmm=nullptr;
  }
 }
};
struct ClassicRecordedStop {
 std::uint64_t sequence;
 ClientButtonSample keys;
 std::string reason;
 std::string detail;
 bool diagnostic=false,image=false,checkpoint=false;
};
enum class ClassicTacticsSubMode : std::uint8_t { menu,swap,bench_active,bench_reserve };
struct ClassicTacticsUiState {
 ClassicTacticsSubMode mode=ClassicTacticsSubMode::menu;
 std::uint8_t menu_cursor=0;
 std::uint8_t swap_cursor=1;
 std::optional<std::uint8_t> swap_first_slot{};
 std::uint8_t sub_active_slot=1;
 std::size_t sub_bench_index=0;
 FieldTeamShape saved_shape{};
 bool initialized_for_restart=false;
 std::wstring feedback{};
};
struct ClassicPasswordUiState {
 bool active=false;
 bool prior_paused=true;
 bool ignore_next_char=false;
 std::size_t gamepad_caret=0u;
 std::wstring input_text{};
 std::wstring error{};
 std::wstring info{};
};
struct Win32GdiCache {
 std::unordered_map<COLORREF,HBRUSH> brushes{};
 std::unordered_map<std::uint64_t,HFONT> fonts{};
 HDC back_dc=nullptr;
 HBITMAP back_bitmap=nullptr;
 HGDIOBJ back_old_bitmap=nullptr;
 void* back_bits=nullptr;
 int back_width=0;
 int back_height=0;

 Win32GdiCache()=default;
 Win32GdiCache(const Win32GdiCache&)=delete;
 Win32GdiCache& operator=(const Win32GdiCache&)=delete;

 ~Win32GdiCache() { reset(); }

 void reset_backbuffer() {
  if(back_dc) {
   if(back_old_bitmap) {
    SelectObject(back_dc,back_old_bitmap);
    back_old_bitmap=nullptr;
   }
   if(back_bitmap) {
    DeleteObject(back_bitmap);
    back_bitmap=nullptr;
   }
   back_bits=nullptr;
   DeleteDC(back_dc);
   back_dc=nullptr;
  }
  back_width=0;
  back_height=0;
 }

 void reset() {
  reset_backbuffer();
  for(const auto& kv:brushes) {
   if(kv.second)DeleteObject(kv.second);
  }
  brushes.clear();
  for(const auto& kv:fonts) {
   if(kv.second)DeleteObject(kv.second);
  }
  fonts.clear();
 }

 HBRUSH get_brush(COLORREF color) {
  const auto it=brushes.find(color);
  if(it!=brushes.end())return it->second;
  if(brushes.size()>=128u) {
   for(const auto& kv:brushes) {
    if(kv.second)DeleteObject(kv.second);
   }
   brushes.clear();
  }
  const HBRUSH brush=CreateSolidBrush(color);
  if(brush)brushes.emplace(color,brush);
  return brush;
 }

 HFONT get_font(int font_size,bool bold,DWORD charset) {
  const std::uint64_t key=(static_cast<std::uint64_t>(static_cast<std::uint32_t>(font_size))<<33u)|
                          (static_cast<std::uint64_t>(charset)<<1u)|
                          (bold ? 1ULL : 0ULL);
  const auto it=fonts.find(key);
  if(it!=fonts.end())return it->second;
  if(fonts.size()>=128u) {
   for(const auto& kv:fonts) {
    if(kv.second)DeleteObject(kv.second);
   }
   fonts.clear();
  }
  const HFONT font=CreateFontW(-font_size,0,0,0,bold?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,charset,
   OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
  if(font)fonts.emplace(key,font);
  return font;
 }

 HDC ensure_backbuffer(HDC screen,int w,int h) {
  if(w<=0 || h<=0)return nullptr;
  if(!back_dc || back_width!=w || back_height!=h) {
   reset_backbuffer();
   back_dc=CreateCompatibleDC(screen);
   if(!back_dc)return nullptr;
   BITMAPINFO info{};
   info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
   info.bmiHeader.biWidth=w;
   info.bmiHeader.biHeight=-h;
   info.bmiHeader.biPlanes=1;
   info.bmiHeader.biBitCount=32;
   info.bmiHeader.biCompression=BI_RGB;
   void* bits=nullptr;
   back_bitmap=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&bits,nullptr,0);
   if(!back_bitmap) {
    reset_backbuffer();
    return nullptr;
   }
   back_old_bitmap=SelectObject(back_dc,back_bitmap);
   back_bits=bits;
   back_width=w;
   back_height=h;
  }
  return back_dc;
 }
};

Win32GdiCache& shared_gdi_cache() {
 static Win32GdiCache cache{};
 return cache;
}

ClassicInputMap classic_win32_default_input_map(bool socd) {
 auto map=rebind_classic_input(default_classic_keyboard_map(),ClassicPadButton::a,0xFFu);
 map=rebind_classic_input(map,ClassicPadButton::b,'X');
 map=rebind_classic_input(map,ClassicPadButton::a,'Z');
 map.neutralize_opposite_directions=socd;
 validate_classic_input_map(map);
 return map;
}

struct App;
std::wstring classic_window_title(const App& app);

struct App {
 MatchContent content{};
 MatchContentIdentity identity{};
 MatchRuntimeState state{};
 ClassicLanguage classic_language=ClassicLanguage::english;
 ClassicMatchFlowState classic_flow{};
 ClassicMatchStats classic_stats{};
 ClassicBenchState classic_bench{};
 std::optional<ClassicOriginalCampaignContinueState> classic_continue_state{};
 std::optional<ClassicOriginalPasswordContent> original_password_content{};
 ClassicTacticsUiState tactics_ui{};
 ClassicPasswordUiState password_ui{};
 bool interval_confirmed=false;
 bool tactics_overlay=false;
 bool debug_overlay=false;
 // Deterministic native-window QA can supply WM_TIMER explicitly.
 bool manual_classic_ticks=false;
 std::optional<ClassicMatchPlayback> classic_playback;
 ClientButtons buttons{};
 std::optional<ClassicMatchRecording> recording;
 std::optional<ClassicRecordedStop> recorded_stop;
 std::optional<std::uint64_t> painted_placeholder_sequence;
 std::wstring checkpoint_message;
 mutable std::optional<ClassicSpritePackRenderer> sprite_renderer{};
 std::optional<std::filesystem::path> sprite_pack_path{};
 ClassicCameraMode camera_mode=ClassicCameraMode::fit_pitch;
 mutable std::uint16_t smoothed_follow_x_8_8=static_cast<std::uint16_t>(128u<<8u);
 mutable bool has_smoothed_follow_x=false;
 mutable ClassicRgbaSurface sprite_surface{};
 std::uint8_t sprite_anim_tick=0;
 ClassicInputMap classic_input_map=classic_win32_default_input_map(false);
 ClassicPadSampler classic_pad_sampler{};
 std::vector<std::uint16_t> classic_keys_down{};
 bool classic_socd=false;
 std::optional<DWORD> classic_xinput_id{};
 bool classic_xinput_start_down=false;
 std::uint8_t classic_xinput_held=0;
 std::uint8_t classic_xinput_stick=0;
 std::uint8_t classic_combined_held=0;
 Win32GdiCache backbuffer_cache{};
 ClassicNmiFrameAccumulator classic_timing{};
 mutable ClassicHostStoryController story{};
 ClassicDuelCutInPresenter duel_cutin{};
 ClassicHostOfflineExtras extras{};
 ClassicHostModManager mod_manager{};
 ClassicFoundationHostConfig foundation_config{};
 mutable ClassicHostFoundationRuntime foundation{};
 bool foundation_boss_preview=false;bool perf_hud_visible=false;bool preview_special_picker=false;bool preview_pause_menu=false;bool preview_result_xp=false;bool preview_kickoff=false;bool preview_weather_report=false;bool preview_penalty_scoreboard=false;bool ct2_cinematic_enabled=false;ClassicCt2SceneKind ct2_preview_scene=ClassicCt2SceneKind::none;std::string preview_weather_id{};bool codex_open=false;std::uint8_t pause_menu_cursor=0u;ClassicSetPieceSelectorKind preview_restart_kind=ClassicSetPieceSelectorKind::none;
 ClassicUserConfig user_config{};
 std::filesystem::path user_config_path{};
 ClassicLocalGraphicsSources local_graphics_sources{};
 ClassicLoadedGraphicsStatus graphics_status{};
 std::uint8_t settings_page=0u;
 std::uint8_t settings_gfx_cursor=0u;
 ClassicCt2ActiveBeat ct2_beat{};
 std::optional<StadiumWeatherKind> foundation_weather_preview{};std::optional<std::filesystem::path> foundation_mod_pack_path{};
 std::chrono::steady_clock::time_point last_foundation_frame_ts{};std::uint64_t pending_render_us=0u;
 std::optional<ClassicModHookResult> mod_hook_banner{};
 unsigned mod_banner_ticks=0u;
 ClassicAudioMixer audio_mixer{};
 ClassicHostAudioEngine host_audio{};
 ClassicAudioEventRouter audio_router{};
 Win32WaveOutPlayer wave_out{};
 std::unique_ptr<ClassicHostOnlineRuntime> online_runtime{};
 ClassicHostOnlineRuntimeConfig online_cfg{};
 ClassicHostSpRuntime sp_runtime{};
 std::uint32_t live_frame_index=0u;
 bool no_audio=false;
 PracticeWin32Input practice_input{};
 XInputLibrary xinput{};
 const MatchRuntimeState& view_state() const noexcept {
  return classic_playback ? classic_playback->state() : state;
 }
 void clear_buttons() {
  buttons.clear();
  practice_input.clear();
  classic_keys_down.clear();
  classic_pad_sampler=ClassicPadSampler{};
  classic_xinput_held=0;
  classic_xinput_stick=0;
  classic_combined_held=0;
 }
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
void sync_classic_win32_audio(App& app,const std::optional<PassOutcome>& pass_outcome) {
 const bool allow_boss=app.extras.difficulty().id!=agy::DifficultyProfileId::original;
 const bool boss_active=is_classic_boss_overdrive_active(app.foundation,allow_boss);
 app.host_audio.sync_match_audio(
  app.state,app.classic_flow,app.story.active(),pass_outcome,boss_active,allow_boss,app.audio_mixer);
}

std::wstring win32_wide_from_utf8(std::string_view utf8) {
 if(utf8.empty())return {};
 const int needed=MultiByteToWideChar(
  CP_UTF8,0,utf8.data(),static_cast<int>(utf8.size()),nullptr,0);
 if(needed<=0)return widen(utf8);
 std::wstring out(static_cast<std::size_t>(needed),L'\0');
 (void)MultiByteToWideChar(
  CP_UTF8,0,utf8.data(),static_cast<int>(utf8.size()),out.data(),needed);
 return out;
}

std::string win32_utf8_from_path(const std::filesystem::path& p) {
 const auto u8=p.u8string();
 return std::string(u8.begin(),u8.end());
}

std::filesystem::path resolve_win32_user_config_path(
 const App& app,const ClassicPcDiscoveryEnvironment& env) {
 if(app.extras.has_save_directory()) {
  return (*app.extras.save_directory())/kClassicUserConfigFilename;
 }
 return resolve_classic_config_storage_path(env).config_file;
}

bool persist_win32_user_config(App& app) {
 if(app.user_config_path.empty())return false;
 app.user_config.language=app.classic_language;
 app.user_config.aspect_mode=(app.aspect && *app.aspect==MatchDisplayAspect::wide)
  ? ClassicAspectMode::aspect_16_9 : ClassicAspectMode::aspect_4_3;
 app.user_config.shader_preset=app.extras.shader().name;
 const auto& as=app.extras.audio_settings();
 app.user_config.bgm_volume=clamp_classic_audio_volume(as.bgm_volume_percent);
 app.user_config.sfx_volume=clamp_classic_audio_volume(as.sfx_volume_percent);
 app.user_config.muted=as.muted;
 clamp_classic_user_config(app.user_config);
 if(save_classic_user_config_atomic(app.user_config_path,app.user_config)!=ClassicUserConfigError::ok) {
  return false;
 }
 (void)app.sp_runtime.load_or_fallback_user_config(app.user_config_path);
 return true;
}

void reload_win32_graphics_sources(
 App& app,
 const std::optional<std::filesystem::path>& cli_chr_rom,
 const std::optional<std::filesystem::path>& cli_sprite_pack,
 const std::optional<std::filesystem::path>& mod_pack_path) {
 wchar_t exe_buf[MAX_PATH]{};
 const DWORD exe_len=GetModuleFileNameW(nullptr,exe_buf,MAX_PATH);
 const std::string exe_utf8=exe_len>0u ? win32_utf8_from_path(std::filesystem::path(exe_buf)) : std::string("captain-match-window");
 const auto env=capture_host_pc_discovery_environment(exe_utf8.c_str());
 ClassicGraphicsSourceOverrides cli_ov{};
 cli_ov.chr_rom_path=cli_chr_rom;
 cli_ov.texture_pack_path=cli_sprite_pack;
 app.local_graphics_sources=discover_local_classic_graphics_sources(env,&app.user_config,cli_ov);
 app.sprite_renderer.reset();
 app.sprite_pack_path.reset();
 if(mod_pack_path) {
  attach_classic_mod_sprite_companion(*mod_pack_path,app.sprite_renderer,app.sprite_pack_path,false);
 }
 const std::uint8_t stg0=app.classic_flow.original.stage<34u ? app.classic_flow.original.stage : std::uint8_t{0u};
 const std::uint8_t away_id=static_cast<std::uint8_t>((static_cast<unsigned>(stg0)+3u)%classic_team_kit_count);
 if(app.local_graphics_sources.has_texture_pack() || app.local_graphics_sources.has_chr_rom()) {
  (void)apply_local_classic_graphics_sources(
   app.local_graphics_sources,
   app.sprite_renderer,
   app.sprite_pack_path,
   0u,
   away_id,
   &app.graphics_status);
 } else {
  app.graphics_status=ClassicLoadedGraphicsStatus{};
 }
}

void apply_win32_live_startup_defaults(
 App& app,
 bool explicit_ct2_on,
 bool explicit_ct2_off,
 const std::optional<std::filesystem::path>& cli_chr_rom,
 const std::optional<std::filesystem::path>& cli_sprite_pack,
 const std::optional<std::filesystem::path>& mod_pack_path) {
 wchar_t exe_buf[MAX_PATH]{};
 const DWORD exe_len=GetModuleFileNameW(nullptr,exe_buf,MAX_PATH);
 const std::string exe_utf8=exe_len>0u ? win32_utf8_from_path(std::filesystem::path(exe_buf)) : std::string("captain-match-window");
 const auto env=capture_host_pc_discovery_environment(exe_utf8.c_str());
 app.user_config_path=resolve_win32_user_config_path(app,env);
 app.user_config=load_classic_user_config_with_fallback(app.user_config_path).config;
 if(explicit_ct2_on || app.ct2_preview_scene!=ClassicCt2SceneKind::none) {
  app.ct2_cinematic_enabled=true;
 } else if(explicit_ct2_off) {
  app.ct2_cinematic_enabled=false;
  app.ct2_preview_scene=ClassicCt2SceneKind::none;
 } else {
  app.ct2_cinematic_enabled=app.user_config.ct2_split_view_default;
 }
 reload_win32_graphics_sources(app,cli_chr_rom,cli_sprite_pack,mod_pack_path);
}

ClassicLiveSceneSnapshotJsonOptions build_win32_snapshot_json_opts(const App& app) {
 const auto& state=app.view_state();
 const ClassicCt2SceneKind scene=resolve_classic_ct2_scene(
  state,app.ct2_preview_scene,app.ct2_cinematic_enabled,app.story.active());
 ClassicLiveSceneSnapshotJsonOptions jopts{};
 jopts.scene=(scene==ClassicCt2SceneKind::none) ? ClassicCt2SceneKind::dribble : scene;
 jopts.stage0=app.classic_flow.original.stage<34u ? app.classic_flow.original.stage : std::uint8_t{0u};
 if(state.session.experience && state.session.experience->opponent_stage<34u) {
  jopts.stage0=state.session.experience->opponent_stage;
 }
 jopts.ct2_split_view=app.ct2_cinematic_enabled || app.ct2_preview_scene!=ClassicCt2SceneKind::none;
 jopts.story_active=app.story.active();
 jopts.anim_tick=app.sprite_anim_tick;
 jopts.camera_mode=app.camera_mode;
 const auto ball=match_ball_view(state);
 jopts.camera_focus_x_8_8=app.has_smoothed_follow_x
  ? app.smoothed_follow_x_8_8
  : static_cast<std::uint16_t>(static_cast<std::uint16_t>(ball.x)<<8u);
 jopts.language=app.classic_language;
 jopts.chr_rom_path=win32_utf8_from_path(app.local_graphics_sources.chr_rom_path);
 jopts.texture_pack_dir=win32_utf8_from_path(app.local_graphics_sources.texture_pack_dir);
 return jopts;
}

std::filesystem::path resolve_win32_hotkey_snapshot_path(const App& app) {
 if(app.extras.has_save_directory()) {
  return (*app.extras.save_directory())/"live_scene_snapshot.json";
 }
 if(!app.user_config_path.empty() && app.user_config_path.has_parent_path()) {
  return app.user_config_path.parent_path()/"live_scene_snapshot.json";
 }
 const auto env=capture_host_pc_discovery_environment("captain-match-window");
 return resolve_classic_config_storage_path(env).config_dir/"live_scene_snapshot.json";
}

bool pick_win32_graphics_path(HWND owner,bool pick_rom,const App& app,std::filesystem::path& out_path) noexcept {
 struct OpenFileNameWCompat {
  DWORD lStructSize;
  HWND hwndOwner;
  HINSTANCE hInstance;
  LPCWSTR lpstrFilter;
  LPWSTR lpstrCustomFilter;
  DWORD nMaxCustFilter;
  DWORD nFilterIndex;
  LPWSTR lpstrFile;
  DWORD nMaxFile;
  LPWSTR lpstrFileTitle;
  DWORD nMaxFileTitle;
  LPCWSTR lpstrInitialDir;
  LPCWSTR lpstrTitle;
  DWORD Flags;
  WORD nFileOffset;
  WORD nFileExtension;
  LPCWSTR lpstrDefExt;
  LPARAM lCustData;
  void* lpfnHook;
  LPCWSTR lpTemplateName;
  void* pvReserved;
  DWORD dwReserved;
  DWORD FlagsEx;
 };
 using GetOpenFileNameWFn=BOOL(WINAPI*)(OpenFileNameWCompat*);
 if(HMODULE mod=LoadLibraryW(L"comdlg32.dll")) {
  auto fn=reinterpret_cast<GetOpenFileNameWFn>(GetProcAddress(mod,"GetOpenFileNameW"));
  if(fn) {
   wchar_t buf[1024]{};
   OpenFileNameWCompat ofn{};
   ofn.lStructSize=sizeof(ofn);
   ofn.hwndOwner=owner;
   ofn.lpstrFilter=pick_rom
    ? L"NES / CHR ROM (*.nes;*.chr)\0*.nes;*.chr\0All Files (*.*)\0*.*\0"
    : L"Texture Pack Manifest (sprite_pack.json;manifest.json)\0sprite_pack.json;manifest.json;*.json\0All Files (*.*)\0*.*\0";
   ofn.lpstrFile=buf;
   ofn.nMaxFile=1024u;
   ofn.lpstrTitle=pick_rom ? L"Select Local CT2 .NES / CHR ROM" : L"Select Local CT2 Texture Pack Manifest";
   ofn.Flags=0x00080000u | 0x00001000u | 0x00000800u | 0x00000008u;
   const BOOL ok=fn(&ofn);
   FreeLibrary(mod);
   if(ok && buf[0]!=L'\0') {
    const std::filesystem::path chosen(buf);
    out_path=pick_rom ? chosen : (chosen.has_parent_path() ? chosen.parent_path() : chosen);
    return true;
   }
   return false;
  }
  FreeLibrary(mod);
 }
 std::filesystem::path cand;
 const auto found=discover_local_classic_graphics_sources(
  capture_host_pc_discovery_environment("captain-match-window"));
 if(pick_rom && found.has_chr_rom())cand=found.chr_rom_path;
 else if(!pick_rom && found.has_texture_pack())cand=found.texture_pack_dir;
 if(cand.empty()) {
  return false;
 }
 const auto& cur=pick_rom ? app.local_graphics_sources.chr_rom_path : app.local_graphics_sources.texture_pack_dir;
 if(cand==cur)return false;
 out_path=std::move(cand);
 return true;
}

void open_win32_settings_card(App& app) {
 app.settings_page=0u;
 app.settings_gfx_cursor=0u;
 app.extras.mutable_settings_card().open();
}

void toggle_win32_ct2_split_view(App& app) {
 app.ct2_cinematic_enabled=!app.ct2_cinematic_enabled;
 if(!app.ct2_cinematic_enabled) {
  app.ct2_preview_scene=ClassicCt2SceneKind::none;
  app.ct2_beat.reset();
 }
 app.user_config.ct2_split_view_default=app.ct2_cinematic_enabled;
 (void)persist_win32_user_config(app);
 const auto msg=classic_ct2_pick(app.classic_language,
  app.ct2_cinematic_enabled ? L"CT2 Split View: ON (F8)" : L"Top-Down Tactical Pitch: ON (F8)",
  app.ct2_cinematic_enabled ? L"\u0639\u0631\u0636 CT2 \u0627\u0644\u0645\u0642\u0633\u0651\u0645: \u0645\u0641\u0639\u0651\u0644 (F8)" : L"\u0627\u0644\u0645\u0644\u0639\u0628 \u0627\u0644\u062A\u0643\u062A\u064A\u0643\u064A \u0627\u0644\u0639\u0644\u0648\u064A: \u0645\u0641\u0639\u0651\u0644 (F8)",
  app.ct2_cinematic_enabled ? L"CT2\u5206\u5272\u8868\u793A: ON (F8)" : L"\u4FEF\u77B0\u30BF\u30AF\u30C6\u30A3\u30AB\u30EB\u8868\u793A: ON (F8)");
 app.extras.trigger_action_toast(ClassicEventToastKind::shader_switched,std::wstring(msg));
 ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
}

void trigger_win32_live_snapshot_hotkey(App& app) {
 const auto out_path=resolve_win32_hotkey_snapshot_path(app);
 const auto jopts=build_win32_snapshot_json_opts(app);
 const ClassicSpritePackRenderer* spr=app.sprite_renderer ? &*app.sprite_renderer : nullptr;
 if(write_classic_live_scene_snapshot_json_atomic(out_path,app.view_state(),jopts,spr)) {
  const auto msg=std::wstring(classic_ct2_pick(app.classic_language,
   L"Saved scene JSON: ",
   L"\u062A\u0645 \u062D\u0641\u0638 \u0644\u0642\u0637\u0629 JSON: ",
   L"\u30B7\u30FC\u30F3JSON\u4FDD\u5B58: "))+win32_wide_from_utf8(win32_utf8_from_path(out_path.filename()));
  app.extras.trigger_action_toast(ClassicEventToastKind::quick_saved,msg);
  ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
 } else {
  ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);
 }
}

bool handle_win32_settings_gfx_action(HWND window,App& app,int action) {
 auto& scard=app.extras.mutable_settings_card();
 const std::uint8_t row=app.settings_gfx_cursor;
 bool changed=false;
 if(row==0u) {
  if(action!=2) {
   app.user_config.ct2_split_view_default=!app.user_config.ct2_split_view_default;
   app.ct2_cinematic_enabled=app.user_config.ct2_split_view_default;
   if(!app.ct2_cinematic_enabled)app.ct2_beat.reset();
   scard.set_status_message(std::wstring(classic_ct2_pick(app.classic_language,
    app.user_config.ct2_split_view_default ? L"CT2 Split View default enabled" : L"Top-Down Pitch default enabled",
    app.user_config.ct2_split_view_default ? L"\u062A\u0645 \u062A\u0641\u0639\u064A\u0644 \u0639\u0631\u0636 CT2 \u0627\u0644\u0627\u0641\u062A\u0631\u0627\u0636\u064A" : L"\u062A\u0645 \u062A\u0641\u0639\u064A\u0644 \u0627\u0644\u0645\u0644\u0639\u0628 \u0627\u0644\u0639\u0644\u0648\u064A \u0627\u0644\u0627\u0641\u062A\u0631\u0627\u0636\u064A",
    app.user_config.ct2_split_view_default ? L"CT2\u5206\u5272\u30C7\u30D5\u30A9\u30EB\u30C8\u6709\u52B9" : L"\u4FEF\u77B0\u30D4\u30C3\u30C1\u30C7\u30D5\u30A9\u30EB\u30C8\u6709\u52B9")));
   changed=true;
  }
 } else if(row==1u || row==2u) {
  const bool is_rom=(row==2u);
  std::optional<std::string>& target=is_rom ? app.user_config.chr_rom_path : app.user_config.texture_pack_path;
  if(action==2) {
   target.reset();
   scard.set_status_message(std::wstring(classic_ct2_pick(app.classic_language,
    L"Cleared explicit path; auto-discovery active",
    L"\u062A\u0645 \u0645\u0633\u062D \u0627\u0644\u0645\u0633\u0627\u0631 \u0648\u062A\u0641\u0639\u064A\u0644 \u0627\u0644\u0627\u0643\u062A\u0634\u0627\u0641 \u0627\u0644\u062A\u0644\u0642\u0627\u0626\u064A",
    L"\u30D1\u30B9\u3092\u30AF\u30EA\u30A2\u3057\u81EA\u52D5\u691C\u51FA\u306B\u5207\u66FF")));
   changed=true;
  } else if(action==0) {
   std::filesystem::path picked;
   if(pick_win32_graphics_path(window,is_rom,app,picked)) {
    target=win32_utf8_from_path(picked);
    scard.set_status_message(std::wstring(classic_ct2_pick(app.classic_language,L"Selected: ",L"\u062A\u0645 \u0627\u062E\u062A\u064A\u0627\u0631: ",L"\u9078\u629E: "))
     +win32_wide_from_utf8(win32_utf8_from_path(picked.filename())));
    changed=true;
   }
  } else {
   std::filesystem::path cand;
   const auto found=discover_local_classic_graphics_sources(
    capture_host_pc_discovery_environment("captain-match-window"));
   if(is_rom && found.has_chr_rom())cand=found.chr_rom_path;
   else if(!is_rom && found.has_texture_pack())cand=found.texture_pack_dir;
   if(!cand.empty()) {
    const std::string cand_u8=win32_utf8_from_path(cand);
    if(target && *target==cand_u8) {
     target.reset();
    } else {
     target=cand_u8;
    }
    scard.set_status_message((!target || target->empty())
     ? std::wstring(classic_ct2_pick(app.classic_language,L"Path set to auto",L"\u062A\u0645 \u0636\u0628\u0637 \u0627\u0644\u0645\u0633\u0627\u0631 \u062A\u0644\u0642\u0627\u0626\u064A\u0627\u064B",L"\u81EA\u52D5\u691C\u51FA\u306B\u8A2D\u5B9A"))
     : win32_wide_from_utf8(win32_utf8_from_path(cand.filename())));
    changed=true;
   }
  }
 } else if(row==3u && action!=2) {
  app.user_config.texture_pack_path.reset();
  app.user_config.chr_rom_path.reset();
  app.user_config.ct2_split_view_default=true;
  app.ct2_cinematic_enabled=true;
  scard.set_status_message(std::wstring(classic_ct2_pick(app.classic_language,
   L"Reset graphics paths & CT2 view to auto",
   L"\u062A\u0645\u062A \u0625\u0639\u0627\u062F\u0629 \u0636\u0628\u0637 \u0627\u0644\u0631\u0633\u0648\u0645 \u0648\u0639\u0631\u0636 CT2 \u062A\u0644\u0642\u0627\u0626\u064A\u0627\u064B",
   L"\u753B\u50CF\u30D1\u30B9\u3068CT2\u8868\u793A\u3092\u81EA\u52D5\u306B\u30EA\u30BB\u30C3\u30C8")));
  changed=true;
 }
 if(changed) {
  (void)persist_win32_user_config(app);
  reload_win32_graphics_sources(app,std::nullopt,std::nullopt,app.foundation_mod_pack_path);
 }
 return changed;
}

void fill(HDC dc,int x,int y,int w,int h,COLORREF color) {
 const RECT r{x,y,x+w,y+h};
 if(const auto brush=shared_gdi_cache().get_brush(color))FillRect(dc,&r,brush);
}
void outline(HDC dc,int x,int y,int w,int h,COLORREF color,int thickness=2) {
 fill(dc,x,y,w,thickness,color);fill(dc,x,y+h-thickness,w,thickness,color);
 fill(dc,x,y,thickness,h,color);fill(dc,x+w-thickness,y,thickness,h,color);
}
inline COLORREF win32_rgb(ClassicRgbaColor c) noexcept {
 return RGB(c.r,c.g,c.b);
}
void draw_win32_kit_chip(HDC dc,int kx,int ky,int pw,int sw,int h,const ClassicTeamKit& kit,COLORREF bd) noexcept {
 fill(dc,kx,ky,pw,h,RGB(kit.jersey_primary.r,kit.jersey_primary.g,kit.jersey_primary.b));
 fill(dc,kx+pw,ky,sw,h,RGB(kit.jersey_secondary.r,kit.jersey_secondary.g,kit.jersey_secondary.b));
 outline(dc,kx,ky,pw+sw,h,bd,1);
}
std::wstring wrap_label(HDC dc,std::wstring_view rest,int width) {
 std::wstring wrapped;
 while(!rest.empty()) {
  int fit=0;
  SIZE extent{};
  if(!GetTextExtentExPointW(dc,rest.data(),static_cast<int>(rest.size()),width,&fit,nullptr,&extent) ||
     fit>=static_cast<int>(rest.size())) {
   const auto nl=rest.find(L'\n');
   if(nl==std::wstring_view::npos) {
    wrapped.append(rest);
    break;
   }
   wrapped.append(rest.substr(0,nl)).push_back(L'\n');
   rest.remove_prefix(nl+1);
   continue;
  }
  auto end=static_cast<std::size_t>(std::max(1,fit));
  // Respect explicit embedded line breaks cleanly.
  if(const auto nl=rest.substr(0,end).find(L'\n'); nl!=std::wstring_view::npos) {
   wrapped.append(rest.substr(0,nl)).push_back(L'\n');
   rest.remove_prefix(nl+1);
   continue;
  }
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
  const auto font=shared_gdi_cache().get_font(font_size,bold,charset);
  const auto previous=font ? SelectObject(dc,font) : nullptr;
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
  if(previous)SelectObject(dc,previous);
  if(fits)break;
 }
}
void disc(HDC dc,int x,int y,int radius,COLORREF color) {
 const auto brush=shared_gdi_cache().get_brush(color);
 const auto old_brush=brush ? SelectObject(dc,brush) : nullptr;
 const auto old_pen=SelectObject(dc,GetStockObject(NULL_PEN));Ellipse(dc,x-radius,y-radius,x+radius+1,y+radius+1);
 SelectObject(dc,old_pen);
 if(old_brush)SelectObject(dc,old_brush);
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
 if(phase==FieldSessionPhase::human_action_menu && s.session.lifecycle &&
    s.session.current.field.side==11 && s.session.action && s.session.action->menu_route==3)
  return Banner::choose_keeper_action;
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
std::wstring_view classic_pick(ClassicLanguage language,std::wstring_view en,std::wstring_view ar,std::wstring_view ja) noexcept {
 switch(language) {
 case ClassicLanguage::arabic:return ar;
 case ClassicLanguage::japanese:return ja;
 default:return en;
 }
}
std::wstring classic_ltr(std::wstring_view text,bool rtl) {
 if(!rtl || text.empty())return std::wstring(text);
 std::wstring out(1,L'\u200e');
 out.append(text);
 out.push_back(L'\u200e');
 return out;
}
std::wstring classic_ltr_num(std::uint64_t value,bool rtl) {
 return classic_ltr(std::to_wstring(value),rtl);
}
std::string narrow_ascii(std::wstring_view text) {
 std::string out;
 out.reserve(text.size());
 for(wchar_t ch:text) {
  if(ch<0x20 || ch>0x7e)throw std::invalid_argument("Expected ASCII characters only");
  out.push_back(static_cast<char>(ch));
 }
 return out;
}
std::string format_original_password_symbols(const ClassicOriginalPasswordSymbols& symbols) {
 return format_classic_original_password_symbols(symbols);
}
constexpr std::string_view kOriginalPasswordAlphabet=
 "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+/";
std::vector<std::uint8_t> parse_original_password_symbols(std::string_view raw) {
 while(!raw.empty() && std::isspace(static_cast<unsigned char>(raw.front())))raw.remove_prefix(1);
 while(!raw.empty() && std::isspace(static_cast<unsigned char>(raw.back())))raw.remove_suffix(1);
 if(raw.empty())throw std::invalid_argument("empty");

 // Accept either 18 decimal symbol indices ("00..63") separated by spaces/commas/semicolons
 // or an 18-character Base64-like string from kOriginalPasswordAlphabet (with optional spaces/'-').
 std::vector<std::string_view> tokens;
 std::size_t pos=0;
 while(pos<raw.size()) {
  while(pos<raw.size() && (std::isspace(static_cast<unsigned char>(raw[pos])) || raw[pos]==',' || raw[pos]==';'))++pos;
  if(pos>=raw.size())break;
  const std::size_t start=pos;
  while(pos<raw.size() && !std::isspace(static_cast<unsigned char>(raw[pos])) && raw[pos]!=',' && raw[pos]!=';')++pos;
  tokens.push_back(raw.substr(start,pos-start));
 }
 bool all_decimal_tokens=(tokens.size()==18u);
 if(all_decimal_tokens) {
  for(std::string_view tok : tokens) {
   if(tok.empty() || tok.size()>2u){all_decimal_tokens=false;break;}
   for(char c : tok){if(c<'0' || c>'9'){all_decimal_tokens=false;break;}}
   if(!all_decimal_tokens)break;
  }
 }
 if(all_decimal_tokens) {
  std::vector<std::uint8_t> symbols;
  symbols.reserve(18);
  for(const auto tok:tokens) {
   unsigned val=0;
   for(char c:tok)val=val*10u+static_cast<unsigned>(c-'0');
   if(val>=64u)throw std::invalid_argument("range");
   symbols.push_back(static_cast<std::uint8_t>(val));
  }
  return symbols;
 }

 std::string compact;
 compact.reserve(18);
 for(char c:raw) {
  if(std::isspace(static_cast<unsigned char>(c)) || c=='-')continue;
  compact.push_back(c);
 }
 if(compact.size()!=18u)throw std::invalid_argument("length");
 std::vector<std::uint8_t> symbols;
 symbols.reserve(18);
 for(char c:compact) {
  const auto found=kOriginalPasswordAlphabet.find(c);
  if(found==std::string_view::npos)throw std::invalid_argument("symbol");
  symbols.push_back(static_cast<std::uint8_t>(found));
 }
 return symbols;
}
void refresh_classic_flow(App& app,const MatchRuntimeState& runtime) {
 try {
  sync_classic_match_flow(runtime,app.classic_flow);
 } catch(const std::exception&) {}
}
bool reload_classic_win32_sprite_pack(App& app) {
 if(!app.sprite_pack_path)return false;
 if(!app.sprite_renderer)app.sprite_renderer.emplace();
 std::string err;
 const bool ok=app.sprite_renderer->try_reload_manifest_file_atomic(*app.sprite_pack_path,&err);
 const auto tel=app.sprite_renderer->reload_telemetry();
 const std::wstring toast=classic_sprite_pack_reload_toast_label(ok,app.classic_language,&tel);
 app.checkpoint_message=toast;
 app.extras.trigger_action_toast(ClassicEventToastKind::shader_switched,toast);
 if(ok)ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
 else ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);
 return ok;
}
bool is_classic_halftime_interval(const PhaseSessionState& s) noexcept {
 return s.lifecycle && s.lifecycle->stage==ClassicMatchLifecycleStage::interval &&
  (s.phase==FieldSessionPhase::observed_interval_stamina || s.phase==FieldSessionPhase::observed_interval_restart);
}
bool is_classic_tactics_active(const App& app) noexcept {
 if(app.practice || app.practice_setup || app.classic_playback || app.playback || app.password_ui.active)return false;
 if(app.tactics_overlay)return true;
 if(app.state.session.phase==FieldSessionPhase::restart_tactics)return true;
 return is_classic_halftime_interval(app.state.session) && !app.interval_confirmed;
}
bool is_classic_result_overlay_active(const App& app,const MatchRuntimeState& state) noexcept {
 if(app.practice || app.practice_setup || app.password_ui.active)return false;
 if(app.preview_result_xp)return true;
 if(state.session.phase==FieldSessionPhase::match_result_pending)return true;
 if(app.classic_flow.stage==ClassicMatchFlowStage::finished)return true;
 return state.session.lifecycle &&
  (state.session.lifecycle->stage==ClassicMatchLifecycleStage::result_pending ||
   state.session.lifecycle->stage==ClassicMatchLifecycleStage::ending);
}
void sync_bench_slots_from_state(App& app,bool reset_history) {
 const auto& s=app.state.session;
 std::uint8_t campaign=0;
 if(s.experience)campaign=s.experience->campaign;
 else if(app.classic_continue_state)campaign=app.classic_continue_state->campaign_act;
 else if(app.content.data && app.content.data->classic_progression && app.classic_flow.original.stage<34u)
  campaign=app.content.data->classic_progression->campaign_by_stage[app.classic_flow.original.stage];
 else if(app.classic_flow.original.stage<34u)
  campaign=default_classic_campaign_for_stage(app.classic_flow.original.stage);
 if(campaign>=3u)campaign=2u;
 app.classic_bench.campaign=campaign;
 app.classic_bench.max_substitutions=kClassicMaxSubstitutions;
 if(reset_history) {
  app.classic_bench.subbed_out_types.clear();
  app.classic_bench.substitutions_used=0;
 }
 app.classic_bench.slots.fill(ClassicBenchEntry{});
 if(s.campaign && s.campaign->reserves) {
  for(std::size_t i=0;i<kClassicBenchSlotCount;++i) {
   const auto& r=(*s.campaign->reserves)[i];
   app.classic_bench.slots[i]=ClassicBenchEntry{r.type,r.level,r.stamina};
  }
 } else if(app.classic_continue_state && app.classic_continue_state->campaign.current_stage>=16u) {
  for(std::size_t i=0;i<kClassicBenchSlotCount;++i) {
   const auto& r=app.classic_continue_state->reserve_players[i];
   app.classic_bench.slots[i]=ClassicBenchEntry{r.type,r.level,0};
  }
 }
}
std::uint8_t resolve_win32_story_stage1(const App& app) noexcept {
 if(app.state.session.experience && app.state.session.experience->opponent_stage<34u) {
  return static_cast<std::uint8_t>(app.state.session.experience->opponent_stage+1u);
 }
 if(app.extras.selected_campaign_stage()<34u) {
  return static_cast<std::uint8_t>(app.extras.selected_campaign_stage()+1u);
 }
 return 1u;
}
std::filesystem::path win32_cmsf_sidecar(const std::filesystem::path& match_file) {
 std::filesystem::path out=match_file;
 out.replace_extension(".cmsf");
 return out;
}
std::filesystem::path win32_slot_cmsf(const App& app,std::size_t slot) {
 return *app.extras.save_directory()/("slot_"+std::to_string(slot)+".cmsf");
}
void save_win32_slot_cmsf(const App& app,std::size_t slot) {
 if(!app.extras.has_save_directory())return;
 const auto p=win32_slot_cmsf(app,slot);
 if(app.story.story_flow().current_stage()!=0u) {
  (void)app.story.save_story_flow_snapshot_file(p);
 } else {
  std::error_code ec;
  std::filesystem::remove(p,ec);
 }
}
void load_win32_slot_cmsf(App& app,std::size_t slot) {
 if(!app.extras.has_save_directory())return;
 const auto p=win32_slot_cmsf(app,slot);
 std::error_code ec;
 if(std::filesystem::exists(p,ec)) {
  (void)app.story.load_story_flow_snapshot_file(p);
 } else {
  app.story.reset_story_flow();
 }
}
void sync_win32_choreo_replay_theater(App& app) {
 const auto& rt=app.extras.replay_theater();
 if(rt.active()) {
  app.host_audio.set_live_paused(!rt.is_playing());
  app.host_audio.set_live_scrub_mode(
   !rt.is_playing() ? ClassicReplayScrubMode::pause_scrub
    : (rt.speed()<agy::ReplayPlaybackSpeed::normal_1x
     ? ClassicReplayScrubMode::slow_mo
     : ClassicReplayScrubMode::normal));
  const auto cur=rt.current_frame();
  const auto& br=app.duel_cutin.choreo_bridge();
  if(br.latest_tick()>0u && cur>=br.anchor_tick() && cur<=br.latest_tick()) {
   (void)app.duel_cutin.seek_choreo_replay_frame(cur);
   return;
  }
  if(const auto* st=rt.displayed_state()) {
   app.duel_cutin.sync_choreo_from_state(*st,app.classic_language);
  }
  return;
 }
 app.host_audio.set_live_paused(false);
 app.host_audio.set_live_scrub_mode(ClassicReplayScrubMode::normal);
 app.duel_cutin.sync_choreo_from_state(app.state,app.classic_language);
}
std::optional<std::string> build_current_original_password_string(const App& app,const MatchRuntimeState& runtime);
bool handle_win32_story_action(App& app,ClassicStoryActionInput action) {
 const bool handled=dispatch_classic_story_input(
  app.story,app.extras,app.audio_mixer,&app.host_audio,action,app.classic_language);
 if(action!=ClassicStoryActionInput::confirm)return handled;
 const auto choice=app.story.consume_last_dispatched_choice();
 if(choice==CampaignStoryChoiceAction::retry_match) {
  const std::uint8_t cur1=app.story.story_flow().current_stage();
  const std::uint8_t stg0=cur1>=1u && cur1<=34u ? static_cast<std::uint8_t>(cur1-1u) : std::uint8_t{0u};
  if(apply_classic_frontend_stage_selection(stg0,app.content,app.state)) {
   app.classic_stats=ClassicMatchStats{};
   app.classic_flow=ClassicMatchFlowState{};
   refresh_classic_flow(app,app.state);
   sync_bench_slots_from_state(app,true);
   app.duel_cutin.sync_choreo_from_state(app.state,app.classic_language);
   app.extras.push_highlight_frame(app.state);
   app.clear_buttons();
  }
 } else if(choice==CampaignStoryChoiceAction::view_campaign_password) {
  app.password_ui.active=true;
  app.password_ui.ignore_next_char=true;
  app.password_ui.gamepad_caret=0u;
  app.password_ui.error.clear();
  app.password_ui.info.clear();
  if(const auto cur=build_current_original_password_string(app,app.state)) {
   app.password_ui.input_text=widen(*cur);
  }
 } else if(choice==CampaignStoryChoiceAction::next_stage) {
  const auto ph=app.story.story_flow().phase();
  if(ph==StoryFlowPhase::milestone_intro || ph==StoryFlowPhase::pre_match) {
   const std::uint8_t next1=app.story.story_flow().current_stage();
   const std::uint8_t next0=next1>=1u && next1<=34u ? static_cast<std::uint8_t>(next1-1u) : std::uint8_t{0u};
   app.extras.set_selected_campaign_stage(next0);
   app.extras.mutable_campaign_loop().mutable_progress().campaign.current_stage=next0;
   if(apply_classic_frontend_stage_selection(next0,app.content,app.state)) {
    app.classic_stats=ClassicMatchStats{};
    app.classic_flow=ClassicMatchFlowState{};
    refresh_classic_flow(app,app.state);
    sync_bench_slots_from_state(app,true);
    app.duel_cutin.sync_choreo_from_state(app.state,app.classic_language);
    app.extras.push_highlight_frame(app.state);
    app.clear_buttons();
   }
  } else if(ph==StoryFlowPhase::completed) {
   app.extras.mutable_campaign_loop().mutable_progress().campaign.completed=true;
   (void)app.extras.save_campaign_progress_if_configured();
  }
 }
 return handled;
}
std::optional<std::string> build_current_original_password_string(const App& app,const MatchRuntimeState& runtime) {
 if(!app.original_password_content || !app.content.data || !app.content.data->classic_progression)return std::nullopt;
 const auto& s=runtime.session;
 const auto& prog=*app.content.data->classic_progression;
 const auto& pwd=*app.original_password_content;
 if(s.lifecycle && s.lifecycle->stage==ClassicMatchLifecycleStage::ending)return std::nullopt;
 if(s.campaign && s.campaign->last_result && s.campaign->last_result->stage==ClassicCompletedMatchStage::ending)return std::nullopt;
 const std::array<std::uint8_t,2> entropy={
  runtime.random_memory.known[0xe1] ? runtime.random_memory.bytes[0xe1] : static_cast<std::uint8_t>(runtime.demo_rng&0xffu),
  runtime.random_memory.known[0xe2] ? runtime.random_memory.bytes[0xe2] : static_cast<std::uint8_t>((runtime.demo_rng>>8u)&0xffu)
 };
 try {
  if(app.classic_continue_state && !app.classic_continue_state->campaign.completed) {
   const auto& cont=*app.classic_continue_state;
   if(!s.experience ||
      (s.experience->opponent_stage==cont.campaign.current_stage && s.experience->campaign==cont.campaign_act)) {
    const auto symbols=encode_classic_campaign_original_password(cont,prog,pwd,entropy);
    return format_original_password_symbols(symbols);
   }
  }
  ClassicCampaignState camp{};
  if(s.experience) {
   if(s.experience->opponent_stage>=34u || s.experience->campaign>=3u)return std::nullopt;
   camp.current_stage=s.experience->opponent_stage;
   for(std::size_t i=0;i<10u;++i)camp.campaign_xp[s.experience->campaign][i]=s.experience->totals[i];
  } else {
   if(app.classic_flow.original.stage>=34u)return std::nullopt;
   camp.current_stage=app.classic_flow.original.stage;
  }
  const std::uint8_t flags448=(s.special_move_context && s.special_move_context->flags448)
   ? static_cast<std::uint8_t>(*s.special_move_context->flags448&1u) : std::uint8_t{0};
  camp.retries=flags448;
  for(std::size_t i=0;i<11u;++i) {
   const auto& p=s.current.field.roster[i];
   if(p.type>=1u && p.type<35u && p.level<=127u)camp.player_levels[p.type]=p.level;
  }
  if(s.campaign && s.campaign->reserves) {
   for(const auto& r:*s.campaign->reserves)
    if(r.type>=1u && r.type<35u && r.level<=127u)camp.player_levels[r.type]=r.level;
  }
  const std::uint8_t mode446=s.recovery ? s.recovery->game_mode : std::uint8_t{0};
  const std::uint8_t misugi44d=(s.campaign && s.campaign->misugi44d) ? static_cast<std::uint8_t>(*s.campaign->misugi44d&1u) : std::uint8_t{0};
  const auto symbols=encode_classic_campaign_original_password(camp,prog,pwd,entropy,mode446,misugi44d);
  return format_original_password_symbols(symbols);
 } catch(const std::exception&) {
  return std::nullopt;
 }
}
bool submit_original_password(App& app,std::wstring_view raw_input) {
 const auto lang=app.classic_language;
 const auto rtl=is_classic_rtl(lang);
 app.password_ui.error.clear();
 app.password_ui.info.clear();
 if(app.classic_playback || app.recording) {
  app.password_ui.error=classic_pick(lang,
   L"Cannot restore a campaign while recording or replaying.",
   L"لا يمكن استئناف بطولة أثناء التسجيل أو إعادة التشغيل.",
   L"録画・再生中はパスワードによる再開ができません。");
  return false;
 }
 if(!app.original_password_content || !app.content.data || !app.content.data->classic_progression ||
    !app.content.data->experience || !app.content.data->classic_fixtures) {
  app.password_ui.error=classic_pick(lang,
   L"Missing CMJPWD01 (--password-provider) or campaign pack tables.",
   L"يلزم توفر ملف CMJPWD01 (--password-provider) وجداول البطولة.",
   L"CMJPWD01 (--password-provider) または大会データがありません。");
  app.extras.notify_password_feedback(
   ClassicHostOfflineExtras::PasswordFeedbackKind::incomplete_or_missing_provider,
   std::nullopt,lang);
  return false;
 }
 std::vector<std::uint8_t> symbols;
 try {
  const auto ascii=narrow_ascii(raw_input);
  symbols=parse_original_password_symbols(ascii);
 } catch(const std::exception&) {
  app.password_ui.error=classic_pick(lang,
   L"Enter 18 symbols (0-9 A-Z a-z + / or 18 numbers 00..63).",
   L"أدخل 18 رمزًا (0-9 A-Z a-z + / أو 18 رقمًا 00..63).",
   L"18文字 (0-9 A-Z a-z + / または 00..63 を18個) を入力してください。");
  app.extras.notify_password_feedback(
   ClassicHostOfflineExtras::PasswordFeedbackKind::incomplete_or_missing_provider,
   std::nullopt,lang);
  return false;
 }
 ClassicOriginalCampaignContinueState candidate=app.classic_continue_state.value_or(ClassicOriginalCampaignContinueState{});
 try {
  if(!apply_classic_original_password(
      candidate,symbols,*app.original_password_content,
      *app.content.data->classic_progression,*app.content.data->experience,
      *app.content.data->classic_fixtures)) {
   app.password_ui.error=classic_pick(lang,
    L"Invalid password checksum. Current campaign state is unchanged.",
    L"خطأ في التحقق من كلمة المرور. بقيت حالة البطولة دون تغيير.",
    L"パスワードのチェックサムが一致しません。現在の状態は維持されます。");
   app.extras.notify_password_feedback(
    ClassicHostOfflineExtras::PasswordFeedbackKind::invalid_checksum,
    std::nullopt,lang);
   return false;
  }
 } catch(const std::exception& error) {
  app.password_ui.error=widen(error.what());
  app.extras.notify_password_feedback(
   ClassicHostOfflineExtras::PasswordFeedbackKind::incomplete_or_missing_provider,
   std::nullopt,lang);
  return false;
 }

 const auto& data=*app.content.data;
 const bool can_launch_fixture=data.world_step && data.classic_fixture_restarts &&
  data.ai_keeper_choice && data.boundary_restart && data.ai_field_choice && data.ai_area_choice;
 if(can_launch_fixture) {
  try {
   const auto stage=candidate.campaign.current_stage;
   const auto selected=select_classic_fixture_content(data,stage);
   auto candidate_runtime=std::make_unique<MatchRuntimeState>();
   candidate_runtime->last_sequence=app.state.last_sequence;
   candidate_runtime->mode=MatchTimingMode::provisional_demo;
   candidate_runtime->demo_rng=app.state.demo_rng ? app.state.demo_rng : 1u;
   candidate_runtime->ball_fraction=MatchBallFraction{0,0};
   candidate_runtime->retained_defense_action=std::uint8_t{0};

   ClassicFixtureRosterState roster{};
   roster.field=reset_classic_interval_field_scratch(app.state.session.current.field);
   roster.field.teams[0].formation=candidate.home_formation;
   roster.field.teams[0].defense_tactic=0;
   for(std::size_t id=0;id<11u;++id) {
    roster.field.roster[id].type=candidate.home_players[id].type;
    roster.field.roster[id].level=candidate.home_players[id].level;
   }
   roster.reserves=std::array<FieldPlayerState,10>{};
   if(stage>=16u) {
    for(std::size_t i=0;i<10u;++i) {
     (*roster.reserves)[i].type=candidate.reserve_players[i].type;
     (*roster.reserves)[i].level=candidate.reserve_players[i].level;
    }
   }
   roster.experience.campaign=candidate.campaign_act;
   roster.experience.opponent_stage=stage;
   for(std::size_t i=0;i<10u;++i)
    roster.experience.totals[i]=candidate.campaign.campaign_xp[candidate.campaign_act][i];
   roster.experience.totals[10]=256u;
   roster.game_mode=candidate.mode446;

   roster=setup_classic_original_fixture_roster(roster,selected,stage);
   roster=apply_classic_original_fixture_levels(roster,selected);
   roster=restore_classic_original_fixture_stamina(roster,selected,candidate.misugi44d);

   PhaseSessionState session{};
   session.current.field=reset_classic_interval_field_scratch(roster.field);
   for(auto& player:session.current.field.motion)player.status=0;
   for(auto& keeper:session.current.field.keepers){keeper.penalty=0;keeper.stun=0;}
   const auto team=static_cast<std::uint8_t>(stage+3u);
   session.current.clock={original_classic_regulation_half_clock(team),0,0,0,0};
   session.experience=roster.experience;
   session.recovery=RecoveryContext{};
   session.recovery->game_mode=roster.game_mode;
   session.action=ActionContext{};
   session.control=ControlContext{};
   session.scheduling=SchedulingContext{};
   session.score=MatchScoreContext{};
   session.keeper_menu_action=std::uint8_t{0};
   session.human_defense_choices=HumanDefenseChoices{};
   session.physical_ball_distance62b=std::uint8_t{0};
   session.area_sequence_result=0;
   session.saved_ball_flight_flag=0;
   session.special_move_context=SpecialMoveSessionContext{};
   session.special_move_context->story_stage2b=team;
   session.special_move_context->flags448=candidate.flags448;
   session.special_move_context->cursor622=std::uint8_t{0};
   session.lifecycle=ClassicMatchLifecycleContext{};
   session.lifecycle->stage=ClassicMatchLifecycleStage::opening_kickoff;
   session.lifecycle->period27=std::uint8_t{0};
   session.lifecycle->opponent2b=team;
   session.campaign=ClassicCampaignSessionContext{};
   session.campaign->reserves=std::move(roster.reserves);
   session.campaign->misugi44d=candidate.misugi44d;
   session.phase=FieldSessionPhase::goal_kickoff_pending;

   candidate_runtime->session=std::move(session);
   candidate_runtime->random_memory.bytes[0xe4]=stage;
   candidate_runtime->random_memory.known[0xe4]=true;
   project_field_random_memory(candidate_runtime->session.current.field,candidate_runtime->random_memory);
   validate_match_runtime(*candidate_runtime);

   app.state=std::move(*candidate_runtime);
   app.classic_continue_state=candidate;
   app.classic_stats={};
   app.classic_flow={};
   refresh_classic_flow(app,app.state);
   sync_bench_slots_from_state(app,true);
   app.interval_confirmed=false;
   app.tactics_ui={};
   app.clear_buttons();
   app.problem.clear();
   app.checkpoint_message.clear();
   app.password_ui.active=false;
   app.paused=false;
   app.password_ui.info=std::wstring(classic_pick(lang,
    L"Campaign resumed at stage ",L"تم استئناف البطولة من المرحلة ",L"ステージ "))+
    classic_ltr_num(unsigned(stage)+1u,rtl);
   app.extras.notify_password_feedback(
    ClassicHostOfflineExtras::PasswordFeedbackKind::applied_ok,stage,lang);
   return true;
  } catch(const std::exception& error) {
   app.password_ui.error=widen(error.what());
   app.extras.notify_password_feedback(
    ClassicHostOfflineExtras::PasswordFeedbackKind::incomplete_or_missing_provider,
    std::nullopt,lang);
   return false;
  }
 }

 app.classic_continue_state=candidate;
 app.password_ui.info=std::wstring(classic_pick(lang,
  L"Password verified: stage ",L"تم التحقق من كلمة المرور: المرحلة ",L"パスワード確認完了: ステージ "))+
  classic_ltr_num(unsigned(candidate.campaign.current_stage)+1u,rtl)+
  std::wstring(classic_pick(lang,
   L" (full fixture pack needed to launch match)",
   L" (يلزم حزمة المباريات الكاملة لبدء المباراة)",
   L"（試合開始にはフルパックが必要です）"));
 app.extras.notify_password_feedback(
  ClassicHostOfflineExtras::PasswordFeedbackKind::applied_ok,
  candidate.campaign.current_stage,lang);
 return true;
}
std::wstring classic_halftime_commentary_text(std::uint8_t stage,ClassicLanguage language) {
 const auto rtl=is_classic_rtl(language);
 const auto id=classic_halftime_commentary_id(stage);
 if(id==73u)
  return std::wstring(classic_pick(language,
   L"Halftime Desk #",L"نشرة الاستراحة #",L"ハーフタイム解説 #"))+classic_ltr_num(id,rtl)+
   std::wstring(classic_pick(language,
    L": National High School Tournament report",
    L": مستجدات بطولة المدارس الثانوية",
    L": 全国高校大会レポート"));
 if(id==75u)
  return std::wstring(classic_pick(language,
   L"Halftime Desk #",L"نشرة الاستراحة #",L"ハーフタイム解説 #"))+classic_ltr_num(id,rtl)+
   std::wstring(classic_pick(language,
    L": All-Japan Youth international briefing",
    L": تقرير منتخب اليابان للشباب",
    L": 全日本ユース海外遠征レポート"));
 return std::wstring(classic_pick(language,
  L"Halftime Commentary #",L"تعليق الاستراحة #",L"ハーフタイム実況 #"))+classic_ltr_num(id,rtl);
}
std::wstring classic_story_cutscene_text(std::uint8_t cutscene_id,ClassicLanguage language) {
 const auto rtl=is_classic_rtl(language);
 return std::wstring(classic_pick(language,
  L"Story Cutscene #",L"المشهد القصصي #",L"ストーリーデモ #"))+classic_ltr_num(cutscene_id,rtl)+
  std::wstring(classic_pick(language,
   L" unlocked",L" متاح الآن",L" 発生"));
}
std::wstring classic_defense_tactic_label(std::uint8_t tactic,ClassicLanguage language) {
 switch(tactic) {
 case 0:return std::wstring(classic_pick(language,L"Normal",L"متوازن",L"ノーマル"));
 case 1:return std::wstring(classic_pick(language,L"Press",L"ضغط عالٍ",L"プレス"));
 case 2:return std::wstring(classic_pick(language,L"Retreat",L"تراجع دفاعي",L"リトリート"));
 default:return std::wstring(classic_ltr_num(tactic,is_classic_rtl(language)));
 }
}
void step_classic_win32_tactics_tab(App& app,int physical_delta,bool is_cycle);
void handle_classic_tactics_key(HWND window,App& app,WPARAM key) {
 if(!is_classic_tactics_active(app))return;
 const bool in_restart=app.state.session.phase==FieldSessionPhase::restart_tactics;
 const auto lang=app.classic_language;
 const auto rtl=is_classic_rtl(lang);
 auto& ui=app.tactics_ui;
 auto& field=app.state.session.current.field;

 if(in_restart && !ui.initialized_for_restart) {
  ui.mode=ClassicTacticsSubMode::menu;
  ui.menu_cursor=0;
  ui.swap_first_slot.reset();
  ui.saved_shape=field.teams[0];
  ui.initialized_for_restart=true;
  ui.feedback.clear();
  sync_bench_slots_from_state(app,false);
 }

 try {
  if(key==VK_TAB || key=='Q' || key=='E') {
   const bool is_cyc=(key==VK_TAB);
   const int delta=(key=='Q') ? -1 : 1;
   step_classic_win32_tactics_tab(app,delta,is_cyc);
   InvalidateRect(window,nullptr,FALSE);
   return;
  }
  if(ui.mode==ClassicTacticsSubMode::menu) {
   if(key==VK_UP) {
    ui.menu_cursor=ui.menu_cursor ? static_cast<std::uint8_t>(ui.menu_cursor-1u) : std::uint8_t{4};
   } else if(key==VK_DOWN) {
    ui.menu_cursor=static_cast<std::uint8_t>((ui.menu_cursor+1u)%5u);
   } else if(key==VK_LEFT || key==VK_RIGHT) {
    const bool inc=(key==VK_RIGHT);
    if(ui.menu_cursor==0u) {
     FieldTeamShape next=field.teams[0];
     next.formation=static_cast<std::uint8_t>((next.formation+(inc?1u:3u))%4u);
     field=apply_classic_team_tactics(field,0u,next);
     ui.feedback.clear();
     app.extras.notify_tactics_formation_updated(next.formation,next.defense_tactic,lang);
     ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
    } else if(ui.menu_cursor==1u) {
     FieldTeamShape next=field.teams[0];
     next.defense_tactic=static_cast<std::uint8_t>((next.defense_tactic+(inc?1u:2u))%3u);
     field=apply_classic_team_tactics(field,0u,next);
     ui.feedback.clear();
     app.extras.notify_tactics_formation_updated(next.formation,next.defense_tactic,lang);
     ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
    }
   } else if(key=='Z' || key==VK_RETURN) {
    if(ui.menu_cursor==0u) {
     FieldTeamShape next=field.teams[0];
     next.formation=static_cast<std::uint8_t>((next.formation+1u)%4u);
     field=apply_classic_team_tactics(field,0u,next);
     app.extras.notify_tactics_formation_updated(next.formation,next.defense_tactic,lang);
     ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
    } else if(ui.menu_cursor==1u) {
     FieldTeamShape next=field.teams[0];
     next.defense_tactic=static_cast<std::uint8_t>((next.defense_tactic+1u)%3u);
     field=apply_classic_team_tactics(field,0u,next);
     app.extras.notify_tactics_formation_updated(next.formation,next.defense_tactic,lang);
     ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
    } else if(ui.menu_cursor==2u) {
     ui.mode=ClassicTacticsSubMode::swap;
     ui.swap_cursor=1;
     ui.swap_first_slot.reset();
     ui.feedback.clear();
     app.extras.clear_bench_sub_toast();
     ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
    } else if(ui.menu_cursor==3u) {
     sync_bench_slots_from_state(app,false);
     app.extras.set_tactics_workspace_tab(ClassicTacticsWorkspaceTab::substitution);
     ui.mode=ClassicTacticsSubMode::bench_active;
     ui.sub_active_slot=1;
     ui.feedback.clear();
     app.extras.clear_bench_sub_toast();
     ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
    } else if(ui.menu_cursor==4u) {
     if(in_restart) {
      app.state.session=complete_classic_restart_tactics(app.state.session,field.teams[0],false);
      ui.initialized_for_restart=false;
      ui.feedback.clear();
      app.extras.clear_bench_sub_toast();
      app.extras.notify_tactics_confirmed(lang);
      app.clear_buttons();
      ClassicAudioEventRouter::play_whistle_halftime(app.audio_mixer,&app.host_audio);
     } else {
      app.interval_confirmed=true;
      app.tactics_overlay=false;
      ui.feedback.clear();
      app.extras.clear_bench_sub_toast();
      app.extras.notify_tactics_confirmed(lang);
      app.clear_buttons();
      ClassicAudioEventRouter::play_whistle_halftime(app.audio_mixer,&app.host_audio);
     }
    }
   } else if(key=='X' || key==VK_BACK) {
    if(in_restart) {
     field=apply_classic_team_tactics(field,0u,ui.saved_shape);
     app.state.session=complete_classic_restart_tactics(app.state.session,ui.saved_shape,true);
     ui.initialized_for_restart=false;
     ui.feedback.clear();
     app.clear_buttons();
    } else if(app.tactics_overlay) {
     app.tactics_overlay=false;
     ui.feedback.clear();
     app.clear_buttons();
    } else if(ui.menu_cursor!=4u) {
     ui.menu_cursor=4;
    } else {
     app.interval_confirmed=true;
     ui.feedback.clear();
     app.clear_buttons();
    }
   }
  } else if(ui.mode==ClassicTacticsSubMode::swap) {
   if(key==VK_UP || key==VK_LEFT) {
    ui.swap_cursor=ui.swap_cursor<=1u ? std::uint8_t{10} : static_cast<std::uint8_t>(ui.swap_cursor-1u);
    ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
   } else if(key==VK_DOWN || key==VK_RIGHT) {
    ui.swap_cursor=ui.swap_cursor>=10u ? std::uint8_t{1} : static_cast<std::uint8_t>(ui.swap_cursor+1u);
    ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
   } else if(key=='Z' || key==VK_RETURN) {
    if(!ui.swap_first_slot) {
     ui.swap_first_slot=ui.swap_cursor;
     ui.feedback.clear();
     app.extras.clear_bench_sub_toast();
     ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
    } else if(*ui.swap_first_slot==ui.swap_cursor) {
     ui.swap_first_slot.reset();
     ui.feedback.clear();
     ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);
    } else {
     const auto a=*ui.swap_first_slot,b=ui.swap_cursor;
     const auto swap_res=app.extras.apply_classic_outfield_slot_swap(
      app.state,a,b,lang,app.audio_mixer,app.mod_manager.name_overrides(lang),&app.host_audio);
     ui.swap_first_slot.reset();
     ui.feedback=swap_res.toast_text;
    }
   } else if(key=='X' || key==VK_BACK) {
    ui.mode=ClassicTacticsSubMode::menu;
    ui.swap_first_slot.reset();
    ui.feedback.clear();
    app.extras.clear_bench_sub_toast();
    ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);
   }
  } else if(ui.mode==ClassicTacticsSubMode::bench_active) {
   if(key==VK_UP || key==VK_LEFT) {
    ui.sub_active_slot=ui.sub_active_slot==0u ? std::uint8_t{10} : static_cast<std::uint8_t>(ui.sub_active_slot-1u);
   } else if(key==VK_DOWN || key==VK_RIGHT) {
    ui.sub_active_slot=static_cast<std::uint8_t>((ui.sub_active_slot+1u)%11u);
   } else if(key=='Z' || key==VK_RETURN) {
    ui.mode=ClassicTacticsSubMode::bench_reserve;
    ui.sub_bench_index=ui.sub_active_slot==0u ? kClassicOutfieldBenchCount : std::size_t{0};
    ui.feedback.clear();
    app.extras.clear_bench_sub_toast();
   } else if(key=='X' || key==VK_BACK) {
    app.extras.set_tactics_workspace_tab(ClassicTacticsWorkspaceTab::formation);
    ui.mode=ClassicTacticsSubMode::menu;
    ui.feedback.clear();
    app.extras.clear_bench_sub_toast();
   }
  } else if(ui.mode==ClassicTacticsSubMode::bench_reserve) {
   if(key==VK_UP || key==VK_LEFT) {
    ui.sub_bench_index=ui.sub_bench_index==0u ? (kClassicBenchSlotCount-1u) : (ui.sub_bench_index-1u);
   } else if(key==VK_DOWN || key==VK_RIGHT) {
    ui.sub_bench_index=(ui.sub_bench_index+1u)%kClassicBenchSlotCount;
   } else if(key=='Z' || key==VK_RETURN) {
    const auto sub=app.extras.apply_classic_bench_substitution(
     app.state,app.classic_bench,ui.sub_active_slot,ui.sub_bench_index,
     lang,app.audio_mixer,app.mod_manager.name_overrides(lang));
    ui.feedback=sub.toast_text;
    if(sub.applied)ui.mode=ClassicTacticsSubMode::bench_active;
   } else if(key=='X' || key==VK_BACK) {
    ui.mode=ClassicTacticsSubMode::bench_active;
    ui.feedback.clear();
   }
  }
 } catch(const std::exception& error) {
  ui.feedback=widen(error.what());
 }
 InvalidateRect(window,nullptr,FALSE);
}
bool paste_clipboard_into_password(App& app) {
 if(!OpenClipboard(nullptr))return false;
 struct ClipboardCloser { ~ClipboardCloser(){CloseClipboard();} } close_guard{};
 const HANDLE handle=GetClipboardData(CF_UNICODETEXT);
 if(!handle)return false;
 const auto* text=static_cast<const wchar_t*>(GlobalLock(handle));
 if(!text)return false;
 struct UnlockGuard { HANDLE h; ~UnlockGuard(){GlobalUnlock(h);} } unlock_guard{handle};
 std::wstring pasted;
 for(const wchar_t* p=text;*p && pasted.size()<72u;++p) {
  if(*p>=0x20 && *p<=0x7e)pasted.push_back(*p);
 }
 std::vector<std::uint8_t> parsed;
 const std::string ascii=narrow_ascii(pasted);
 if(pasted.empty() || !classic_parse_password_input_partial(ascii,parsed) || parsed.empty()) {
  return false;
 }
 app.password_ui.input_text=std::move(pasted);
 app.password_ui.gamepad_caret=static_cast<std::size_t>(
  parsed.size()<18u ? parsed.size() : 17u);
 app.password_ui.error.clear();
 app.password_ui.info.clear();
 return true;
}
void copy_password_to_clipboard(std::string_view text) {
 if(text.empty() || !OpenClipboard(nullptr))return;
 struct ClipboardCloser { ~ClipboardCloser(){CloseClipboard();} } close_guard{};
 EmptyClipboard();
 const auto wide=widen(text);
 const std::size_t bytes=(wide.size()+1u)*sizeof(wchar_t);
 const HGLOBAL mem=GlobalAlloc(GMEM_MOVEABLE,bytes);
 if(!mem)return;
 void* dst=GlobalLock(mem);
 if(!dst){GlobalFree(mem);return;}
 std::memcpy(dst,wide.c_str(),bytes);
 GlobalUnlock(mem);
 if(!SetClipboardData(CF_UNICODETEXT,mem))GlobalFree(mem);
}
void render_classic_match_stats_table(HDC dc,const ClassicMatchStatsSummaryView& ms,int bx,int by,int bw,int row_step,bool include_title);
void render_classic_halftime_banner(HDC dc,const App& app,const MatchRuntimeState& state,ClassicLanguage language) {
 const bool rtl=is_classic_rtl(language);
 const int shift=rtl ? rtl_pitch_shift : 0;
 const int box_x=pitch_x+shift+36,box_y=pitch_y+14,box_w=pitch_w-72,box_h=286;
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
 const UINT wrapped=aligned|DT_WORDBREAK;

 fill(dc,box_x,box_y,box_w,box_h,ink);
 outline(dc,box_x,box_y,box_w,box_h,gold,2);

 const std::uint8_t stage=app.classic_flow.original.stage<34u ? app.classic_flow.original.stage : std::uint8_t{0};
 const std::uint8_t seen_story=state.random_memory.known[0xe4] ? state.random_memory.bytes[0xe4] : std::uint8_t{0};
 std::wstring title=classic_halftime_commentary_text(stage,language);
 label(dc,title,box_x+16,box_y+10,box_w-32,26,18,gold,true,aligned,true);

 int body_y=box_y+38;
 if(const auto cutscene=classic_halftime_story_cutscene_id(stage,seen_story)) {
  label(dc,classic_story_cutscene_text(*cutscene,language),box_x+16,body_y,box_w-32,22,15,paper,true,aligned,true);
  body_y+=24;
 }
 const auto ms=app.extras.build_match_stats_summary(state,app.classic_stats,app.classic_flow,language);
 if(ms.active) {
  fill(dc,box_x+14,body_y,box_w-28,162,RGB(18,40,54));
  outline(dc,box_x+14,body_y,box_w-28,162,RGB(78,118,136),1);
  render_classic_match_stats_table(dc,ms,box_x+24,body_y+5,box_w-48,26,false);
  body_y+=168;
 }
 const auto hint=is_classic_tactics_active(app)
  ? classic_pick(language,
     L"Adjust formation, positions, or subs in the tactics panel,\nthen select Continue.",
     L"عدّل الخطة أو المراكز أو التبديلات في لوحة التكتيك،\nثم اختر متابعة.",
     L"右の戦術パネルでフォーメーション・配置・交代を設定し、\n「続ける」で再開します。")
  : classic_pick(language,
     L"Halftime broadcast active.",
     L"نشرة الاستراحة قيد العرض.",
     L"ハーフタイム演出を実行中です。");
 label(dc,hint,box_x+16,body_y,box_w-32,36,14,RGB(197,220,206),false,wrapped,true);
}
inline void render_classic_tactics_row_label(HDC dc,ClassicLanguage language,int panel_x,UINT aligned,
                                           int y,bool selected,std::wstring_view text,COLORREF color=0) {
 const COLORREF fg=selected ? RGB(147,72,20) : (color ? color : ink);
 label(dc,classic_menu_item_text(text,selected,language),panel_x,y,285,24,16,fg,selected,aligned,true);
}

void render_classic_tactics_panel(HDC dc,const App& app,const MatchRuntimeState& state,ClassicLanguage language,
                                  int panel_x,UINT aligned) {
 const bool rtl=is_classic_rtl(language);
 const auto& ui=app.tactics_ui;
 const auto& field=state.session.current.field;
 const auto& shape=field.teams[0];

 if(ui.mode==ClassicTacticsSubMode::menu) {
  render_classic_tactics_row_label(dc,language,panel_x,aligned,355,ui.menu_cursor==0,
   std::wstring(classic_pick(language,L"Formation: #",L"الخطة: #",L"フォーメーション: #"))+
   classic_ltr_num(unsigned(shape.formation)+1u,rtl));
  render_classic_tactics_row_label(dc,language,panel_x,aligned,380,ui.menu_cursor==1,
   std::wstring(classic_pick(language,L"Defense: ",L"الدفاع: ",L"守備: "))+
   classic_defense_tactic_label(shape.defense_tactic,language));
  render_classic_tactics_row_label(dc,language,panel_x,aligned,405,ui.menu_cursor==2,classic_pick(language,L"Swap positions (1..10)",L"تبديل المراكز (1..10)",L"ポジション変更 (1..10)"));
  const auto subs_left=app.classic_bench.max_substitutions>app.classic_bench.substitutions_used
   ? (app.classic_bench.max_substitutions-app.classic_bench.substitutions_used) : 0u;
  render_classic_tactics_row_label(dc,language,panel_x,aligned,430,ui.menu_cursor==3,
   std::wstring(classic_pick(language,L"Substitutions (",L"التبديلات (",L"選手交代 (残"))+
   classic_ltr_num(subs_left,rtl)+L")");
  render_classic_tactics_row_label(dc,language,panel_x,aligned,455,ui.menu_cursor==4,classic_pick(language,L"Continue match",L"متابعة المباراة",L"試合を再開"));
 } else if(ui.mode==ClassicTacticsSubMode::swap) {
  label(dc,classic_pick(language,L"Swap players (Z/X back)",L"\u062A\u0628\u062F\u064A\u0644 \u0627\u0644\u0645\u0631\u0627\u0643\u0632 (Z/X)",L"2\u9078\u624B\u3092\u4EA4\u4EE3 (Z/X)"),
        panel_x,348,285,22,15,ink,true,aligned,true);
  const unsigned cursor=ui.swap_cursor>=1u ? ui.swap_cursor-1u : 0u;
  const unsigned first=cursor>2u ? std::min<unsigned>(cursor-2u,5u) : 0u;
  for(unsigned idx=first;idx<first+5u && idx<10u;++idx) {
   const std::uint8_t slot=static_cast<std::uint8_t>(idx+1u);
   const auto& p=field.roster[slot];
   const bool picked=ui.swap_first_slot && *ui.swap_first_slot==slot;
   std::wstring row=classic_roster_entry_text(slot,classic_player_type_name(p.type,language,app.mod_manager.name_overrides(language)),language)+
    L" \u00B7 "+std::wstring(classic_pick(language,L"Lv",L"\u0645.",L"Lv"))+classic_ltr_num(p.level,rtl);
   if(picked)row+=L" [*]";
   render_classic_tactics_row_label(dc,language,panel_x,aligned,372+static_cast<int>(idx-first)*22,ui.swap_cursor==slot,row,picked ? home : 0);
  }
 } else if(ui.mode==ClassicTacticsSubMode::bench_active) {
  label(dc,classic_pick(language,L"Pick player to sub out",L"اختر اللاعب الخارج للتبديل",L"交代で下げる選手を選択"),
        panel_x,348,285,22,15,ink,true,aligned,true);
  const unsigned first=ui.sub_active_slot>2u ? std::min<unsigned>(ui.sub_active_slot-2u,6u) : 0u;
  for(unsigned idx=first;idx<first+5u && idx<11u;++idx) {
   const auto& p=field.roster[idx];
   std::wstring row=classic_roster_entry_text(static_cast<std::uint8_t>(idx),classic_player_type_name(p.type,language,app.mod_manager.name_overrides(language)),language)+
    L" ("+classic_ltr_num(p.stamina,rtl)+L")";
   render_classic_tactics_row_label(dc,language,panel_x,aligned,372+static_cast<int>(idx-first)*22,ui.sub_active_slot==idx,row);
  }
 } else if(ui.mode==ClassicTacticsSubMode::bench_reserve) {
  label(dc,
   std::wstring(classic_pick(language,L"Replace ",L"بديل ",L"交代枠: "))+classic_player_slot_text(ui.sub_active_slot,language),
   panel_x,348,285,22,15,ink,true,aligned,true);
  const unsigned cursor=static_cast<unsigned>(ui.sub_bench_index);
  const unsigned first=cursor>2u ? std::min<unsigned>(cursor-2u,5u) : 0u;
  for(unsigned idx=first;idx<first+5u && idx<kClassicBenchSlotCount;++idx) {
   const auto& b=app.classic_bench.slots[idx];
   const bool eligible=is_classic_bench_slot_eligible(app.classic_bench,ui.sub_active_slot,idx);
   const bool subbed_out=b.type!=0u &&
    std::find(app.classic_bench.subbed_out_types.begin(),app.classic_bench.subbed_out_types.end(),b.type)!=app.classic_bench.subbed_out_types.end();
   const auto role_tag=idx>=kClassicOutfieldBenchCount
    ? classic_pick(language,L"[GK] ",L"[\u062D\u0627\u0631\u0633] ",L"[\u5B88] ")
    : classic_pick(language,L"[F] ",L"[\u0644\u0627\u0639\u0628] ",L"[\u9078] ");
   std::wstring row=std::wstring(role_tag)+
    L"#"+classic_ltr_num(idx+1u,rtl)+L" ";
   if(b.type==0u)row+=classic_pick(language,L"Empty",L"فارغ",L"空き");
   else row+=classic_player_type_name(b.type,language,app.mod_manager.name_overrides(language))+
    L" \u00B7 "+std::wstring(classic_pick(language,L"Lv",L"\u0645.",L"Lv"))+classic_ltr_num(b.level,rtl)+L" ("+classic_ltr_num(b.stamina,rtl)+L")";
   if(subbed_out)row+=classic_pick(language,L" [OUT]",L" [خرج]",L" [交代済]");
   render_classic_tactics_row_label(dc,language,panel_x,aligned,372+static_cast<int>(idx-first)*22,ui.sub_bench_index==idx,row,eligible ? 0 : RGB(120,128,124));
  }
 }
 if(!ui.feedback.empty())
  label(dc,ui.feedback,panel_x,484,285,18,13,RGB(147,72,20),true,aligned,true);
 // 11-player mini-pitch formation diagram + Player Specs panel.
 {
  const bool show_reserve=(ui.mode==ClassicTacticsSubMode::bench_reserve);
  const std::uint8_t inspect_slot=(ui.mode==ClassicTacticsSubMode::swap) ? ui.swap_cursor
   : (ui.mode==ClassicTacticsSubMode::bench_active || show_reserve) ? ui.sub_active_slot
   : (field.ball_owner<=10u ? field.ball_owner : std::uint8_t{10});
  {
   const int my=504,mw=285,mh=76;
   fill(dc,panel_x,my,mw,mh,RGB(16,40,52));
   outline(dc,panel_x,my,mw,mh,ink,1);
   const int p_w=192,p_h=66;
   const int p_x=rtl ? (panel_x+6) : (panel_x+mw-p_w-6);
   const int p_y=my+5;
   const int info_x=rtl ? (p_x+p_w+6) : (panel_x+6);
   const int info_w=mw-p_w-18;
   fill(dc,p_x,p_y,p_w,p_h,RGB(26,92,60));
   outline(dc,p_x,p_y,p_w,p_h,paper,1);
   fill(dc,p_x+p_w/2,p_y+1,1,p_h-2,RGB(190,224,204));
   outline(dc,p_x+1,p_y+p_h/4,22,p_h/2,RGB(190,224,204),1);
   outline(dc,p_x+p_w-23,p_y+p_h/4,22,p_h/2,RGB(190,224,204),1);
   const auto dots=classic_formation_diagram_dots(shape.formation,rtl);
   const auto kits=resolve_classic_active_team_kits(app.sprite_renderer,state);
   const auto links=build_classic_tactics_formation_links(dots);
   {
    const auto lp_spine=CreatePen(PS_SOLID,1,RGB(214,204,132));
    const auto lp_tier=CreatePen(PS_SOLID,1,RGB(124,214,176));
    const auto op=SelectObject(dc,lp_tier);
    for(const auto& lk:links) {
     SelectObject(dc,lk.spine_link ? lp_spine : lp_tier);
     const int x0=p_x+4+static_cast<int>(dots[lk.from_index].nx*static_cast<float>(p_w-8));
     const int y0=p_y+4+static_cast<int>(dots[lk.from_index].ny*static_cast<float>(p_h-8));
     const int x1=p_x+4+static_cast<int>(dots[lk.to_index].nx*static_cast<float>(p_w-8));
     const int y1=p_y+4+static_cast<int>(dots[lk.to_index].ny*static_cast<float>(p_h-8));
     MoveToEx(dc,x0,y0,nullptr);
     LineTo(dc,x1,y1);
    }
    SelectObject(dc,op);
    DeleteObject(lp_spine);
    DeleteObject(lp_tier);
   }
   for(const auto& d : dots) {
    const int dx=p_x+4+static_cast<int>(d.nx*static_cast<float>(p_w-8));
    const int dy=p_y+4+static_cast<int>(d.ny*static_cast<float>(p_h-8));
    const bool hi=(d.slot==inspect_slot);
    const int r=hi ? 5 : 4;
    const COLORREF fill_col=win32_rgb(d.is_gk ? kits.home.keeper_jersey : kits.home.jersey_primary);
    const COLORREF trim_col=hi ? gold : win32_rgb(d.is_gk ? kits.home.keeper_accent : kits.home.jersey_secondary);
    fill(dc,dx-r,dy-r,r*2,r*2,fill_col);
    outline(dc,dx-r,dy-r,r*2,r*2,trim_col,1);
   }
   const UINT mp_center=DT_TOP|DT_CENTER|(rtl ? DT_RTLREADING : 0);
   label(dc,classic_pick(language,L"Formation",L"الخطة",L"陣形"),info_x,my+10,info_w,18,12,gold,true,mp_center);
   label(dc,classic_formation_code_label(shape.formation),info_x,my+32,info_w,22,16,paper,true,mp_center);
  }
  const auto& active_p=field.roster[std::min<std::size_t>(inspect_slot,10u)];
  const auto& reserve_b=app.classic_bench.slots[std::min(ui.sub_bench_index,kClassicBenchSlotCount-1u)];
  const bool has_compare=(ui.mode==ClassicTacticsSubMode::bench_reserve ||
                          ui.mode==ClassicTacticsSubMode::bench_active ||
                          ui.mode==ClassicTacticsSubMode::swap);
  if(has_compare) {
   const std::uint8_t cand_slot=(ui.mode==ClassicTacticsSubMode::bench_reserve)
    ? static_cast<std::uint8_t>(ui.sub_bench_index)
    : (ui.mode==ClassicTacticsSubMode::swap ? ui.swap_cursor : ui.sub_active_slot);
   const std::uint8_t base_slot=(ui.mode==ClassicTacticsSubMode::bench_reserve)
    ? ui.sub_active_slot
    : (ui.mode==ClassicTacticsSubMode::swap && ui.swap_first_slot
       ? *ui.swap_first_slot
       : (cand_slot==10u ? std::uint8_t{9u} : std::uint8_t{10u}));
   const auto cmp=app.extras.build_match_player_compare(
    state,app.content,cand_slot,show_reserve,&reserve_b,base_slot,language,app.mod_manager.name_overrides(language));
   const int cy=582,cw=285,ch=124;
   fill(dc,panel_x,cy,cw,ch,RGB(16,40,52));
   outline(dc,panel_x,cy,cw,ch,gold,1);
   const int side_w=90,mid_w=96;
   const int lx=panel_x+4,mx=panel_x+side_w+4,rx=panel_x+cw-side_w-4;
   const UINT c_center=DT_TOP|DT_CENTER|(rtl ? DT_RTLREADING : 0);
   label(dc,cmp.display_left.name,lx,cy+4,side_w,18,12,RGB(142,218,255),true,c_center,true);
   label(dc,cmp.title,mx,cy+4,mid_w,18,11,gold,true,c_center,true);
   label(dc,cmp.display_right.name,rx,cy+4,side_w,18,12,RGB(255,196,136),true,c_center,true);
   fill(dc,panel_x+6,cy+23,cw-12,1,RGB(72,96,112));
   for(std::size_t r=0;r<5u;++r) {
    const int ry=cy+26+static_cast<int>(r)*16;
    const auto& row=cmp.rows[r];
    const COLORREF dcol=row.delta_sign>0 ? RGB(110,235,168) : (row.delta_sign<0 ? RGB(246,128,112) : RGB(187,212,198));
    label(dc,row.left_val_text,lx,ry,44,15,11,paper,true,c_center,true);
    label(dc,row.label,panel_x+50,ry,102,15,11,RGB(187,212,198),false,c_center,true);
    label(dc,row.delta_text,panel_x+154,ry,44,15,11,dcol,true,c_center,true);
    label(dc,row.right_val_text,panel_x+cw-48,ry,44,15,11,paper,true,c_center,true);
   }
   label(dc,classic_pick(language,L"Z:Confirm  X/Bksp:Back",L"Z: تأكيد  X/رجوع: عودة",L"Z:決定  X/戻る"),
         panel_x+8,cy+106,cw-16,15,11,RGB(187,212,198),false,c_center,true);
  } else {
   const auto spec_type=show_reserve && reserve_b.type!=0u ? reserve_b.type : active_p.type;
   const auto spec_lvl=show_reserve && reserve_b.type!=0u ? reserve_b.level : active_p.level;
   const auto spec_stam=show_reserve && reserve_b.type!=0u ? reserve_b.stamina : active_p.stamina;
   fill(dc,panel_x,584,285,88,paper);
   outline(dc,panel_x,584,285,88,ink,2);
   label(dc,classic_pick(language,L"Player Specs",L"مواصفات اللاعب",L"選手ステータス"),
         panel_x+10,589,265,20,14,RGB(147,72,20),true,aligned,true);
   label(dc,classic_roster_entry_text(show_reserve ? static_cast<std::uint8_t>(ui.sub_bench_index+1u) : inspect_slot,
                                      classic_player_type_name(spec_type,language,app.mod_manager.name_overrides(language)),language),
         panel_x+10,610,265,20,14,ink,true,aligned,true);
   const std::wstring stats_line=std::wstring(classic_pick(language,L"Lv ",L"المستوى ",L"Lv "))+
    classic_ltr_num(spec_lvl,rtl)+L" · "+std::wstring(classic_pick(language,L"Stamina ",L"اللياقة ",L"ガッツ "))+
    classic_ltr_num(spec_stam,rtl);
   label(dc,stats_line,panel_x+10,632,265,18,13,ink,false,aligned,true);
   label(dc,classic_pick(language,L"Z:Confirm  X/Bksp:Back",L"Z: تأكيد  X/رجوع: عودة",L"Z:決定  X/戻る"),
         panel_x+10,652,265,16,11,RGB(71,94,82),false,aligned,true);
  }
 }
}
constexpr ClassicDifficulty to_classic_difficulty(agy::DifficultyProfileId id) noexcept {
 switch(id) {
 case agy::DifficultyProfileId::story: return ClassicDifficulty::story;
 case agy::DifficultyProfileId::hard: return ClassicDifficulty::hard;
 case agy::DifficultyProfileId::custom: return ClassicDifficulty::story;
 case agy::DifficultyProfileId::original:
 default: return ClassicDifficulty::original;
 }
}
std::uint8_t classic_period_number(const MatchRuntimeState& state,const ClassicMatchFlowState& flow) noexcept {
 if(state.session.lifecycle && state.session.lifecycle->period27 && *state.session.lifecycle->period27<=3u) {
  return static_cast<std::uint8_t>(*state.session.lifecycle->period27+1u);
 }
 switch(flow.period) {
 case ClassicMatchPeriod::second_half: return 2u;
 case ClassicMatchPeriod::extra_first_half: return 3u;
 case ClassicMatchPeriod::extra_second_half: return 4u;
 case ClassicMatchPeriod::first_half:
 default: return 1u;
 }
}
ClassicModHookInput make_classic_mod_hook_input(
 const MatchRuntimeState& state,const ClassicHostOfflineExtras& extras,std::uint8_t period) noexcept {
 ClassicModHookInput input{};
 input.difficulty=to_classic_difficulty(extras.difficulty().id);
 input.period=period;
 input.clock_remaining=state.session.current.clock.remaining;
 input.home_score=state.session.score ? state.session.score->left_goals : std::uint8_t{0};
 input.away_score=state.session.score ? state.session.score->right_goals : std::uint8_t{0};
 const auto& field=state.session.current.field;
 if(field.ball_owner<22u) {
  input.active_stamina=field.roster[field.ball_owner].stamina;
  input.is_fragile_actor=field.roster[field.ball_owner].type==32u;
 }
 return input;
}
std::optional<ClassicModHookResult> fire_classic_mod_hook(
 ClassicHostModManager& mods,
 const ClassicHostOfflineExtras& extras,
 const MatchRuntimeState& state,
 std::uint8_t period,
 agy::ScriptHook hook,
 std::optional<ClassicModHookResult>& out_banner,
 unsigned& out_ticks) {
 if(!mods.has_scripts())return std::nullopt;
 auto res=mods.run_match_hook(hook,make_classic_mod_hook_input(state,extras,period));
 if(res.executed && res.has_notification) {
  out_banner=res;
  out_ticks=240u;
 }
 return res;
}
void apply_non_original_halftime_recovery(
 const ClassicHostModManager& mods,
 const ClassicHostOfflineExtras& extras,
 const MatchContent& content,
 const MatchRuntimeState& previous,
 MatchRuntimeState& next,
 std::uint8_t period) {
 if(extras.difficulty().id==agy::DifficultyProfileId::original || !content.data || !content.data->world_step)return;
 if(period!=1u && period!=2u)return;
 auto probe=next.session.current.field;
 for(std::size_t i=0;i<11u;++i)probe.roster[i].stamina=30000u;
 const auto max_field=restore_period_stamina(
  probe,period,content.data->field_players,content.data->goalkeepers,*content.data->world_step);
 for(std::size_t i=0;i<11u;++i) {
  const bool fragile=next.session.current.field.roster[i].type==32u;
  next.session.current.field.roster[i].stamina=mods.compute_halftime_stamina_recovery(
   previous.session.current.field.roster[i].stamina,
   max_field.roster[i].stamina,
   extras.difficulty(),
   fragile,
   period);
 }
}
void apply_non_original_stamina_drain_scale(
 const ClassicHostOfflineExtras& extras,
 const ClassicModHookResult& res,
 const MatchRuntimeState& previous,
 MatchRuntimeState& next) {
 if(extras.difficulty().id==agy::DifficultyProfileId::original)return;
 if(!res.executed || res.stamina_drain_scale_bps==agy::kDifficultyScaleIdentityBps)return;
 const auto actor=next.session.current.field.ball_owner;
 if(actor>=22u)return;
 const auto prev_s=previous.session.current.field.roster[actor].stamina;
 const auto next_s=next.session.current.field.roster[actor].stamina;
 if(next_s>=prev_s)return;
 const std::uint32_t drain=static_cast<std::uint32_t>(prev_s-next_s);
 const std::uint32_t scaled=(drain*res.stamina_drain_scale_bps+5000u)/10000u;
 next.session.current.field.roster[actor].stamina=static_cast<std::uint16_t>(
  scaled>=prev_s ? 0u : (prev_s-scaled));
}
void step_classic_mod_hooks_and_curves(
 ClassicHostModManager& mods,
 const ClassicHostOfflineExtras& extras,
 const ClassicMatchFlowState& flow,
 const MatchContent& content,
 const MatchRuntimeState& previous,
 MatchRuntimeState& next,
 std::optional<ClassicModHookResult>& out_banner,
 unsigned& out_ticks) {
 const std::uint8_t prev_period=classic_period_number(previous,flow);
 const std::uint8_t next_period=classic_period_number(next,flow);
 const bool entered_interval_stamina=
  previous.session.phase!=FieldSessionPhase::observed_interval_stamina &&
  next.session.phase==FieldSessionPhase::observed_interval_stamina;
 if(entered_interval_stamina) {
  (void)fire_classic_mod_hook(mods,extras,next,prev_period,agy::ScriptHook::on_halftime,out_banner,out_ticks);
  apply_non_original_halftime_recovery(mods,extras,content,previous,next,prev_period);
 }
 const std::uint8_t prev_home=previous.session.score ? previous.session.score->left_goals : std::uint8_t{0};
 const std::uint8_t prev_away=previous.session.score ? previous.session.score->right_goals : std::uint8_t{0};
 const std::uint8_t next_home=next.session.score ? next.session.score->left_goals : std::uint8_t{0};
 const std::uint8_t next_away=next.session.score ? next.session.score->right_goals : std::uint8_t{0};
 if(next_home>prev_home || next_away>prev_away) {
  (void)fire_classic_mod_hook(mods,extras,next,next_period,agy::ScriptHook::on_goal,out_banner,out_ticks);
 }
 const bool kickoff_transition=
  previous.session.phase!=next.session.phase &&
  (next.session.phase==FieldSessionPhase::kickoff_control_pending ||
   ((previous.session.phase==FieldSessionPhase::goal_kickoff_pending ||
     previous.session.phase==FieldSessionPhase::observed_interval_restart) &&
    next.session.phase==FieldSessionPhase::player_control));
 if(kickoff_transition) {
  (void)fire_classic_mod_hook(mods,extras,next,next_period,agy::ScriptHook::on_kickoff,out_banner,out_ticks);
 }
 const auto actor=next.session.current.field.ball_owner;
 if(actor<22u && next.session.current.field.roster[actor].stamina<previous.session.current.field.roster[actor].stamina) {
  if(const auto res=fire_classic_mod_hook(mods,extras,next,next_period,agy::ScriptHook::on_stamina_tick,out_banner,out_ticks)) {
   apply_non_original_stamina_drain_scale(extras,*res,previous,next);
  }
 }
}
void render_classic_match_stats_table(HDC dc,const ClassicMatchStatsSummaryView& ms,int bx,int by,int bw,int row_step,bool include_title) {
 const bool rtl=ms.right_to_left;
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT centered=DT_TOP|DT_CENTER|reading;
 int y=by;
 if(include_title) {
  label(dc,ms.title,bx,y,bw,22,16,gold,true,centered,true);
  y+=24;
  label(dc,ms.subtitle,bx,y,bw,18,13,paper,true,centered,true);
  y+=20;
 }
 const int side_w=std::max(100,(bw-190)/2);
 const int mid_w=bw-side_w*2-16;
 const int left_x=bx;
 const int mid_x=bx+side_w+8;
 const int right_x=bx+bw-side_w;
 const COLORREF l_hdr_col=rtl ? RGB(255,158,146) : RGB(132,212,252);
 const COLORREF r_hdr_col=rtl ? RGB(132,212,252) : RGB(255,158,146);
 constexpr int acc_w=108;
 const int hdr_w=std::max(44,side_w-acc_w-6);
 label(dc,ms.display_left_header,left_x,y,hdr_w,18,13,l_hdr_col,true,centered,true);
 if(!ms.display_left_shot_accuracy_badge.empty()) {
  const int la_x=left_x+side_w-acc_w;
  fill(dc,la_x,y,acc_w,17,RGB(20,44,60));
  if(const auto lacc=rtl ? ms.away_shot_accuracy_pct : ms.home_shot_accuracy_pct) {
   const int aw=(std::max(0,acc_w-4)*static_cast<int>(std::min<std::uint8_t>(*lacc,100u)))/100;
   const int ax=rtl ? (la_x+acc_w-2-aw) : (la_x+2);
   fill(dc,ax,y+14,aw,2,l_hdr_col);
  }
  outline(dc,la_x,y,acc_w,17,l_hdr_col,1);
  label(dc,ms.display_left_shot_accuracy_badge,la_x+3,y+1,acc_w-6,13,10,l_hdr_col,true,centered,true);
 }
 label(dc,ms.shot_accuracy_section_label,mid_x,y+1,mid_w,16,11,gold,true,centered,true);
 if(!ms.display_right_shot_accuracy_badge.empty()) {
  fill(dc,right_x,y,acc_w,17,RGB(20,44,60));
  if(const auto racc=rtl ? ms.home_shot_accuracy_pct : ms.away_shot_accuracy_pct) {
   const int aw=(std::max(0,acc_w-4)*static_cast<int>(std::min<std::uint8_t>(*racc,100u)))/100;
   const int ax=rtl ? (right_x+acc_w-2-aw) : (right_x+2);
   fill(dc,ax,y+14,aw,2,r_hdr_col);
  }
  outline(dc,right_x,y,acc_w,17,r_hdr_col,1);
  label(dc,ms.display_right_shot_accuracy_badge,right_x+3,y+1,acc_w-6,13,10,r_hdr_col,true,centered,true);
 }
 label(dc,ms.display_right_header,right_x+acc_w+6,y,hdr_w,18,13,r_hdr_col,true,centered,true);
 y+=19;
 fill(dc,bx,y,bw,1,RGB(80,104,116));
 y+=4;
 const COLORREF l_bar_col=rtl ? away : home;
 const COLORREF r_bar_col=rtl ? home : away;
 for(const auto& row:ms.rows) {
  label(dc,row.display_left_text,left_x,y,side_w,16,13,paper,true,centered,true);
  label(dc,row.label,mid_x,y,mid_w,16,12,RGB(196,222,212),false,centered,true);
  label(dc,row.display_right_text,right_x,y,side_w,16,13,paper,true,centered,true);
  const int bar_y=y+17,bar_h=5;
  const int lw=(bw*static_cast<int>(row.display_left_pct))/100;
  fill(dc,bx,bar_y,lw,bar_h,l_bar_col);
  fill(dc,bx+lw,bar_y,bw-lw,bar_h,r_bar_col);
  fill(dc,bx+bw/2-1,bar_y-1,2,bar_h+2,gold);
  y+=row_step;
 }
}
void render_classic_milestone_badges(HDC dc,const ClassicMatchGoalLogView& glog,int x,int y,int w,int h) {
 if(glog.milestone_badges.empty() || w<=120 || h<=16)return;
 const bool rtl=glog.right_to_left;
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT centered=DT_TOP|DT_CENTER|reading;
 const std::size_t count=std::min<std::size_t>(glog.milestone_badges.size(),2u);
 constexpr int gap=8;
 const int pill_w=std::min(210,(w-gap*static_cast<int>(count-1u))/static_cast<int>(count));
 const int total_w=pill_w*static_cast<int>(count)+gap*static_cast<int>(count-1u);
 const int start_x=x+(w-total_w)/2;
 for(std::size_t i=0u;i<count;++i) {
  const std::size_t idx=rtl ? (count-1u-i) : i;
  const int px=start_x+static_cast<int>(i)*(pill_w+gap);
  fill(dc,px,y,pill_w,h,RGB(20,76,56));
  outline(dc,px,y,pill_w,h,gold,1);
  outline(dc,px+2,y+2,pill_w-4,h-4,RGB(104,224,158),1);
  label(dc,glog.milestone_badges[idx],px+6,y+3,pill_w-12,h-6,12,RGB(255,236,154),true,centered,true);
 }
}
void render_classic_goal_log_strip(HDC dc,const ClassicMatchGoalLogView& glog,int x,int y,int w,int h) {
 if(!glog.active || w<=120 || h<=16)return;
 if(glog.pills.empty()) {
  render_classic_milestone_badges(dc,glog,x,y,w,h);
  return;
 }
 const bool rtl=glog.right_to_left;
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT centered=DT_TOP|DT_CENTER|reading;
 fill(dc,x,y,w,h,RGB(16,38,52));
 outline(dc,x,y,w,h,RGB(78,128,148),1);
 constexpr int pad=5,gap=5,hdr_w=64;
 const int hdr_x=rtl ? (x+w-pad-hdr_w) : (x+pad);
 fill(dc,hdr_x,y+3,hdr_w,h-6,RGB(28,58,76));
 outline(dc,hdr_x,y+3,hdr_w,h-6,RGB(240,194,76),1);
 label(dc,glog.section_label,hdr_x+2,y+5,hdr_w-4,h-10,11,RGB(240,194,76),true,centered,true);

 const std::size_t m_count=std::min<std::size_t>(glog.milestone_badges.size(),2u);
 const int m_pill_w=(m_count>0u && w>=480) ? 104 : 0;
 const int m_reserved=m_pill_w>0 ? (static_cast<int>(m_count)*(m_pill_w+gap)) : 0;
 const int area_w=w-pad*2-hdr_w-gap-m_reserved;
 const std::size_t count=std::min<std::size_t>(glog.pills.size(),ClassicMatchGoalLog::kMaxDisplayPills);
 const int pill_w=std::max(54,(area_w-gap*static_cast<int>(count-1u))/static_cast<int>(count));
 for(std::size_t i=0u;i<count;++i) {
  const auto& p=glog.pills[i];
  const int px=rtl
   ? (hdr_x-gap-pill_w-static_cast<int>(i)*(pill_w+gap))
   : (hdr_x+hdr_w+gap+static_cast<int>(i)*(pill_w+gap));
  const COLORREF bg=p.home_scored ? RGB(18,62,84) : RGB(74,28,36);
  const COLORREF bd=p.home_scored ? RGB(96,198,242) : RGB(236,112,108);
  const COLORREF fg=p.home_scored ? RGB(220,246,255) : RGB(255,224,220);
  fill(dc,px,y+3,pill_w,h-6,bg);
  outline(dc,px,y+3,pill_w,h-6,bd,1);
  label(dc,p.label,px+4,y+5,pill_w-8,h-10,11,fg,true,centered,true);
 }
 if(m_pill_w>0) {
  for(std::size_t mi=0u;mi<m_count;++mi) {
   const int mx=rtl
    ? (x+pad+static_cast<int>(m_count-1u-mi)*(m_pill_w+gap))
    : (x+w-pad-m_pill_w-static_cast<int>(m_count-1u-mi)*(m_pill_w+gap));
   fill(dc,mx,y+3,m_pill_w,h-6,RGB(20,76,56));
   outline(dc,mx,y+3,m_pill_w,h-6,gold,1);
   label(dc,glog.milestone_badges[mi],mx+3,y+5,m_pill_w-6,h-10,10,RGB(255,236,154),true,centered,true);
  }
 }
}
void render_classic_post_match_xp_overlay(HDC dc,const App& app,const MatchRuntimeState& state,ClassicLanguage language);
void render_classic_result_overlay(HDC dc,const App& app,const MatchRuntimeState& state,ClassicLanguage language) {
 if(app.extras.post_match_flow_step()==ClassicPostMatchFlowStep::xp_levelup) {
  render_classic_post_match_xp_overlay(dc,app,state,language);
  return;
 }
 const bool rtl=is_classic_rtl(language);
 const int shift=rtl ? rtl_pitch_shift : 0;
 const auto& flow=app.classic_flow;
 const auto& stats=app.classic_stats;
 const auto camp=build_classic_post_match_campaign_summary(state,flow,language,app.mod_manager.name_overrides(language));
 const auto xp=app.extras.build_xp_progression_card(state,flow,app.content,language,app.mod_manager.name_overrides(language));
 const auto ms=app.extras.build_match_stats_summary(state,stats,flow,language);
 const auto hg_opt=(!ms.is_preview && state.session.score) ? std::optional<std::uint8_t>{state.session.score->left_goals} : std::nullopt;
 const auto ag_opt=(!ms.is_preview && state.session.score) ? std::optional<std::uint8_t>{state.session.score->right_goals} : std::nullopt;
 const auto glog=app.extras.build_goal_log_view(language,app.mod_manager.name_overrides(language),ms.is_preview,hg_opt,ag_opt);
 const int box_x=pitch_x+shift+35;
 const int box_y=glog.active ? (pitch_y+6) : (pitch_y+14);
 const int box_w=pitch_w-70;
 const int box_h=glog.active ? (pitch_h-12) : (pitch_h-28);
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
 const UINT centered=DT_TOP|DT_CENTER|reading;

 fill(dc,box_x,box_y,box_w,box_h,ink);
 outline(dc,box_x,box_y,box_w,box_h,gold,3);

 const auto home_goals=state.session.score ? state.session.score->left_goals : flow.home_goals;
 const auto away_goals=state.session.score ? state.session.score->right_goals : flow.away_goals;
 const bool ending=state.session.lifecycle && state.session.lifecycle->stage==ClassicMatchLifecycleStage::ending;
 const auto header=ending
  ? classic_pick(language,L"CAMPAIGN COMPLETE",L"اكتملت البطولة",L"大会クリア！")
  : classic_pick(language,L"FULL-TIME RESULT SUMMARY",L"ملخص نتيجة المباراة",L"試合結果サマリー");
 const auto res_out=build_classic_result_outcome_view(
  home_goals,away_goals,ending,
  flow.summary && flow.summary->decided_by_penalties,
  flow.summary && flow.summary->penalties ? flow.summary->penalties->home_scored : 0u,
  flow.summary && flow.summary->penalties ? flow.summary->penalties->away_scored : 0u,
  language);
 ClassicResultXpDecorInput rdec_in{};
 rdec_in.stage_zero_based=camp.stage_zero_based;
 rdec_in.home_goals=home_goals;
 rdec_in.away_goals=away_goals;
 rdec_in.decided_by_penalties=flow.summary && flow.summary->decided_by_penalties;
 rdec_in.pk_home=flow.summary && flow.summary->penalties ? flow.summary->penalties->home_scored : 0u;
 rdec_in.pk_away=flow.summary && flow.summary->penalties ? flow.summary->penalties->away_scored : 0u;
 rdec_in.campaign_complete=ending || camp.campaign_complete;
 rdec_in.leveled_up=xp.leveled_up;
 rdec_in.xp_gained=xp.xp_gained>0u ? xp.xp_gained : camp.xp_earned;
 rdec_in.level_before=xp.level_before;
 rdec_in.level_after=xp.level_after;
 rdec_in.progress_pct=xp.progress_pct;
 rdec_in.home_team=ms.home_header;
 rdec_in.away_team=ms.away_header;
 const auto rdec=build_classic_result_xp_decor_view(app.sprite_renderer,rdec_in,language);
 constexpr int res_badge_w=154;
 const int r_ob_x=rtl ? (box_x+20) : (box_x+box_w-20-res_badge_w);
 const int r_ct_x=rtl ? (box_x+box_w-20-res_badge_w) : (box_x+20);
 const int r_ttl_x=box_x+20+res_badge_w+10;
 const int r_ttl_w=std::max(160,box_w-40-(res_badge_w+10)*2);
 label(dc,header,r_ttl_x,box_y+(glog.active ? 8 : 10),r_ttl_w,glog.active ? 26 : 30,glog.active ? 19 : 21,gold,true,centered,true);
 const COLORREF ob_bg=rdec.home_win ? RGB(22,82,56) : (rdec.away_win ? RGB(96,28,34) : RGB(28,54,72));
 const COLORREF ob_bd=rdec.campaign_complete ? gold : (rdec.home_win ? RGB(96,224,158) : (rdec.away_win ? RGB(236,112,104) : RGB(128,188,214)));
 fill(dc,r_ob_x,box_y+10,res_badge_w,22,ob_bg);
 outline(dc,r_ob_x,box_y+10,res_badge_w,22,ob_bd,1);
 label(dc,rdec.outcome_banner,r_ob_x+4,box_y+12,res_badge_w-8,18,11,rdec.campaign_complete ? gold : paper,true,centered,true);
 fill(dc,r_ct_x,box_y+10,res_badge_w,22,RGB(22,48,66));
 outline(dc,r_ct_x,box_y+10,res_badge_w,22,gold,1);
 label(dc,res_out.cta_badge,r_ct_x+4,box_y+12,res_badge_w-8,18,11,gold,true,centered,true);

 {
  const int sb_y=box_y+(glog.active ? 34 : 38),sb_h=24;
  fill(dc,box_x+24,sb_y,box_w-48,sb_h,RGB(16,38,54));
  outline(dc,box_x+24,sb_y,box_w-48,sb_h,RGB(76,120,144),1);
  draw_win32_kit_chip(dc,box_x+30,sb_y+4,11,4,16,rdec.display_left_kit,rtl ? paper : gold);
  draw_win32_kit_chip(dc,box_x+box_w-45,sb_y+4,11,4,16,rdec.display_right_kit,rtl ? gold : paper);
  constexpr int sp_w=192;
  const int sp_x=box_x+(box_w-sp_w)/2;
  const int tm_w=std::max(100,(box_w-48-sp_w-64)/2);
  label(dc,rdec.display_left_team,box_x+52,sb_y+3,tm_w,18,13,paper,true,centered,true);
  label(dc,rdec.display_right_team,box_x+box_w-52-tm_w,sb_y+3,tm_w,18,13,paper,true,centered,true);
  fill(dc,sp_x,sb_y+2,sp_w,20,RGB(26,56,74));
  outline(dc,sp_x,sb_y+2,sp_w,20,gold,1);
  label(dc,rdec.score_pill,sp_x+4,sb_y+3,sp_w-8,18,14,gold,true,centered,true);
  const int sbar_w=std::min(340,box_w-80),sbar_h=4;
  const int sbar_x=box_x+(box_w-sbar_w)/2,sbar_y=sb_y+sb_h+2;
  const int lw=(sbar_w*static_cast<int>(res_out.display_left_score_pct))/100;
  fill(dc,sbar_x,sbar_y,lw,sbar_h,rtl ? away : home);
  fill(dc,sbar_x+lw,sbar_y,sbar_w-lw,sbar_h,rtl ? home : away);
  fill(dc,sbar_x+sbar_w/2-1,sbar_y-1,2,sbar_h+2,gold);
 }

 if(glog.active) {
  render_classic_goal_log_strip(dc,glog,box_x+24,box_y+66,box_w-48,26);
 }
 render_classic_match_stats_table(dc,ms,box_x+32,box_y+(glog.active ? 96 : 76),box_w-64,glog.active ? 23 : 26,false);

 const int camp_y=box_y+(glog.active ? 242 : 236);
 const int camp_h=glog.active ? 100 : 105;
 fill(dc,box_x+24,camp_y,box_w-48,camp_h,RGB(20,44,58));
 outline(dc,box_x+24,camp_y,box_w-48,camp_h,gold,1);
 constexpr int lv_badge_w=220;
 const int hdr_x=rtl ? (box_x+36+lv_badge_w+10) : (box_x+36);
 const int hdr_w=std::max(140,box_w-72-lv_badge_w-10);
 const int lv_x=rtl ? (box_x+36) : (box_x+box_w-36-lv_badge_w);
 label(dc,camp.header_line,hdr_x,camp_y+4,hdr_w,19,14,gold,true,aligned,true);
 fill(dc,lv_x,camp_y+3,lv_badge_w,19,xp.leveled_up ? RGB(22,82,56) : RGB(24,52,70));
 outline(dc,lv_x,camp_y+3,lv_badge_w,19,xp.leveled_up ? gold : RGB(96,156,176),1);
 label(dc,rdec.level_progress_badge,lv_x+4,camp_y+5,lv_badge_w-8,15,12,xp.leveled_up ? RGB(196,255,214) : gold,true,centered,true);
 const int half_w=(box_w-84)/2;
 const int left_col_x=rtl ? (box_x+box_w-36-half_w) : (box_x+36);
 const int right_col_x=rtl ? (box_x+36) : (box_x+box_w-36-half_w);
 label(dc,camp.stage_line,left_col_x,camp_y+24,half_w,19,13,paper,true,aligned,true);
 label(dc,camp.rival_line,right_col_x,camp_y+24,half_w,19,13,RGB(187,212,198),false,aligned,true);
 label(dc,rdec.xp_bonus_pill,left_col_x,camp_y+44,half_w,19,13,RGB(168,232,184),true,aligned,true);
 label(dc,camp.level_ups_line,right_col_x,camp_y+44,half_w,19,13,gold,false,aligned,true);
 label(dc,xp.progress_bar_label,left_col_x,camp_y+64,half_w,18,12,RGB(190,224,236),false,aligned,true);
 {
  const int bar_y=camp_y+66,bar_h=13;
  fill(dc,right_col_x,bar_y,half_w,bar_h,RGB(14,30,42));
  const int fw=(half_w*static_cast<int>(xp.progress_pct))/100;
  if(fw>0) {
   const int fx=rtl ? (right_col_x+half_w-fw) : right_col_x;
   fill(dc,fx,bar_y,fw,bar_h,xp.leveled_up ? RGB(72,214,148) : RGB(84,192,232));
   const int tip_x=rtl ? fx : (fx+fw-std::min(3,fw));
   fill(dc,tip_x,bar_y,std::min(3,fw),bar_h,gold);
  }
  outline(dc,right_col_x,bar_y,half_w,bar_h,xp.leveled_up ? gold : RGB(88,168,142),1);
 }
 label(dc,camp.next_stage_line,left_col_x,camp_y+84,half_w,18,13,paper,true,aligned,true);
 label(dc,xp.next_level_hint,right_col_x,camp_y+84,half_w,18,12,RGB(180,226,204),false,aligned,true);

 const auto stepper=app.extras.build_campaign_cup_stepper(camp.stage_zero_based,camp.campaign_complete,language);
 const int step_y=box_y+(glog.active ? 346 : 345),step_h=34,step_bx=box_x+24,step_bw=box_w-48;
 constexpr int step_gap=8;
 const int node_w=(step_bw-step_gap*4)/5;
 fill(dc,step_bx,step_y+step_h/2-1,step_bw,2,RGB(72,96,112));
 for(std::size_t col=0;col<5u;++col) {
  const auto& st=stepper.steps[col];
  const int nx=step_bx+static_cast<int>(col)*(node_w+step_gap);
  const COLORREF bg=st.active ? RGB(58,52,24) : (st.completed ? RGB(20,66,52) : RGB(20,40,54));
  const COLORREF bd=st.active ? gold : (st.completed ? RGB(96,214,152) : RGB(72,96,112));
  const COLORREF fg=st.active ? gold : (st.completed ? RGB(178,242,204) : RGB(150,174,186));
  fill(dc,nx,step_y,node_w,step_h,bg);
  outline(dc,nx,step_y,node_w,step_h,bd,st.active ? 2 : 1);
  if(st.completed) {
   const int ck_x=rtl ? (nx+6) : (nx+node_w-14);
   const int ck_y=step_y+6;
   const auto pen=CreatePen(PS_SOLID,2,RGB(140,242,186));
   const auto old_pen=SelectObject(dc,pen);
   MoveToEx(dc,ck_x,ck_y+4,nullptr);
   LineTo(dc,ck_x+3,ck_y+7);
   LineTo(dc,ck_x+8,ck_y+1);
   SelectObject(dc,old_pen);
   DeleteObject(pen);
  }
  label(dc,st.label,nx+4,step_y+7,node_w-8,step_h-14,12,fg,st.active || st.completed,centered,true);
 }

 if(const auto pwd_str=build_current_original_password_string(app,state)) {
  const std::wstring line=std::wstring(classic_pick(language,L"Password: ",L"كلمة المرور: ",L"パスワード: "))+
   classic_ltr(widen(*pwd_str),rtl);
  if(xp.cup_milestone_ribbon && !xp.cup_ribbon_badge.empty()) {
   constexpr int rib_w=204,gap_r=10;
   const int pwd_x=rtl ? (box_x+32+rib_w+gap_r) : (box_x+32);
   const int pwd_w=std::max(140,box_w-64-rib_w-gap_r);
   const int rib_x=rtl ? (box_x+32) : (box_x+box_w-32-rib_w);
   label(dc,line,pwd_x,box_y+(glog.active ? 386 : 384),pwd_w,22,14,gold,true,aligned,true);
   fill(dc,rib_x,box_y+(glog.active ? 385 : 383),rib_w,22,RGB(68,52,16));
   outline(dc,rib_x,box_y+(glog.active ? 385 : 383),rib_w,22,gold,1);
   label(dc,xp.cup_ribbon_badge,rib_x+6,box_y+(glog.active ? 387 : 385),rib_w-12,18,12,RGB(255,232,138),true,centered,true);
  } else {
   label(dc,line,box_x+32,box_y+(glog.active ? 386 : 384),box_w-64,22,15,gold,true,centered,true);
  }
 } else if(const auto post=app.extras.campaign_loop().build_post_match_view(state,flow,language); !post.continue_password_line.empty()) {
  if(xp.cup_milestone_ribbon && !xp.cup_ribbon_badge.empty()) {
   constexpr int rib_w=204,gap_r=10;
   const int pwd_x=rtl ? (box_x+32+rib_w+gap_r) : (box_x+32);
   const int pwd_w=std::max(140,box_w-64-rib_w-gap_r);
   const int rib_x=rtl ? (box_x+32) : (box_x+box_w-32-rib_w);
   label(dc,post.continue_password_line,pwd_x,box_y+(glog.active ? 386 : 384),pwd_w,22,14,gold,true,aligned,true);
   fill(dc,rib_x,box_y+(glog.active ? 385 : 383),rib_w,22,RGB(68,52,16));
   outline(dc,rib_x,box_y+(glog.active ? 385 : 383),rib_w,22,gold,1);
   label(dc,xp.cup_ribbon_badge,rib_x+6,box_y+(glog.active ? 387 : 385),rib_w-12,18,12,RGB(255,232,138),true,centered,true);
  } else {
   label(dc,post.continue_password_line,box_x+32,box_y+(glog.active ? 386 : 384),box_w-64,22,15,gold,true,centered,true);
  }
 } else if(xp.cup_milestone_ribbon && !xp.cup_ribbon_badge.empty()) {
  constexpr int rib_w=260;
  const int rib_x=box_x+(box_w-rib_w)/2;
  fill(dc,rib_x,box_y+(glog.active ? 385 : 383),rib_w,22,RGB(68,52,16));
  outline(dc,rib_x,box_y+(glog.active ? 385 : 383),rib_w,22,gold,1);
  label(dc,xp.cup_ribbon_badge,rib_x+8,box_y+(glog.active ? 387 : 385),rib_w-16,18,13,RGB(255,232,138),true,centered,true);
 } else {
  label(dc,classic_pick(language,
   L"P: Original NES password",
   L"P: كلمة المرور الأصلية",
   L"P: パスワード入力・確認"),box_x+32,box_y+(glog.active ? 386 : 384),box_w-64,22,14,RGB(187,212,198),false,centered,true);
 }
 {
  constexpr int gap=10;
  const int fy=box_y+box_h-28;
  const int pw=(box_w-48-gap*2)/3;
  for(std::size_t col=0u;col<3u;++col) {
   const auto& act=rdec.footer_actions[col];
   const int px=box_x+24+static_cast<int>(col)*(pw+gap);
   const COLORREF bg=act.primary ? RGB(24,78,62) : RGB(18,40,56);
   const COLORREF bd=act.primary ? gold : RGB(76,122,148);
   fill(dc,px,fy,pw,22,bg);
   outline(dc,px,fy,pw,22,bd,1);
   if(act.primary) {
    fill(dc,rtl ? (px+pw-3) : px,fy,3,22,gold);
   }
   const std::wstring pill_txt=rtl
    ? (act.label+L" \u00B7 ["+act.key_tag+L"]")
    : (L"["+act.key_tag+L"] "+act.label);
   label(dc,pill_txt,px+6,fy+2,pw-12,18,12,act.primary ? gold : paper,act.primary,centered,true);
  }
 }
 const auto hl_banner=app.sp_runtime.build_highlight_banner_view(language);
 if(hl_banner.has_bookmarks) {
  const int hl_x=box_x+24,hl_w=box_w-48,hl_h=20,hl_y=box_y+box_h+4;
  fill(dc,hl_x,hl_y,hl_w,hl_h,RGB(22,64,52));
  outline(dc,hl_x,hl_y,hl_w,hl_h,gold,1);
  const std::wstring hl_txt=rtl
   ? (hl_banner.detail_text+L" \u00B7 "+hl_banner.badge_text)
   : (hl_banner.badge_text+L" \u00B7 "+hl_banner.detail_text);
  label(dc,hl_txt,hl_x+8,hl_y+2,hl_w-16,hl_h-4,11,gold,true,centered,true);
 }
}
void draw_win32_contextual_legend_strip(
    HDC dc,
    int strip_x,
    int strip_y,
    int strip_w,
    int strip_h,
    ClassicContextualLegendContext ctx,
    ClassicLanguage language,
    bool alt_flag,
    COLORREF primary_bg,
    COLORREF primary_bar,
    bool outline_primary_gold) {
 const bool rtl=is_classic_rtl(language);
 const UINT centered=DT_TOP|DT_CENTER|(rtl ? DT_RTLREADING : 0);
 const auto leg=build_classic_contextual_legend_strip(ctx,language,alt_flag);
 const std::size_t n=leg.active_pill_count;
 if(n==0u)return;
 const int lgap=(n>=5u) ? 6 : 8;
 const int pw=(strip_w-lgap*static_cast<int>(n-1u))/static_cast<int>(n);
 const COLORREF gold=RGB(242,202,82),paper=RGB(244,248,240);
 for(std::size_t col=0u;col<n;++col) {
  const auto& pill=leg.pills[col];
  const int px=strip_x+static_cast<int>(col)*(pw+lgap);
  const COLORREF pbg=pill.primary ? primary_bg : RGB(18,40,56);
  const COLORREF pbd=pill.primary ? (outline_primary_gold ? gold : RGB(96,214,152)) : RGB(76,122,148);
  fill(dc,px,strip_y,pw,strip_h,pbg);
  outline(dc,px,strip_y,pw,strip_h,pbd,1);
  if(pill.primary) {
   fill(dc,rtl ? (px+pw-3) : px,strip_y,3,strip_h,primary_bar);
  }
  label(dc,pill.formatted_text,px+4,strip_y+2,pw-8,strip_h-4,11,pill.primary ? gold : paper,pill.primary,centered,true);
 }
}
void render_classic_password_overlay(HDC dc,const App& app,ClassicLanguage language) {
 const auto& state=app.classic_playback ? app.classic_playback->state()
  : (app.extras.replay_theater().active() && app.extras.replay_theater().displayed_state())
   ? *app.extras.replay_theater().displayed_state() : app.state;
 const auto current=build_current_original_password_string(app,state);
 std::optional<std::string_view> cur_view;
 if(current)cur_view=*current;
 const std::string raw_ascii=narrow_ascii(app.password_ui.input_text);
 const auto* pwd_ptr=app.original_password_content ? &(*app.original_password_content) : nullptr;
 std::optional<std::uint8_t> resumed_stg;
 if(app.classic_continue_state && app.classic_continue_state->campaign.current_stage<34u &&
    !app.password_ui.info.empty()) {
  resumed_stg=app.classic_continue_state->campaign.current_stage;
 }
 const auto view=classic_build_password_overlay_view(
  pwd_ptr,cur_view,nullptr,true,raw_ascii,
  app.password_ui.gamepad_caret,!app.password_ui.error.empty(),resumed_stg,language);
 std::optional<std::uint8_t> target_stg=resumed_stg;
 if(!target_stg && view.validity==ClassicPasswordValidityKind::valid && pwd_ptr!=nullptr) {
  std::vector<std::uint8_t> parsed_syms;
  if(classic_parse_password_input_partial(raw_ascii,parsed_syms) && parsed_syms.size()==18u) {
   try {
    const auto dec=decode_classic_original_password(parsed_syms,*pwd_ptr);
    if(dec && dec->stage26<34u)target_stg=dec->stage26;
   } catch(const std::exception&) {
   }
  }
 }
 const auto ptone=(view.validity==ClassicPasswordValidityKind::valid)
  ? ClassicPasswordModalTone::valid
  : ((view.validity==ClassicPasswordValidityKind::invalid)
   ? ClassicPasswordModalTone::invalid : ClassicPasswordModalTone::neutral);
 const auto pdecor=build_classic_password_modal_decor_view(
  ptone,view.filled_count,view.has_provider,target_stg,language);

 const bool rtl=view.right_to_left;
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
 const UINT centered=DT_TOP|DT_CENTER|reading;
 const int bx=160,by=154,bw=880,bh=456;
 fill(dc,bx,by,bw,bh,ink);
 outline(dc,bx,by,bw,bh,gold,3);
 outline(dc,bx+4,by+4,bw-8,bh-8,RGB(64,104,124),1);

 label(dc,view.title,bx+24,by+12,bw-48,30,22,gold,true,centered,true);

 if(!view.current_password_line.empty()) {
  label(dc,view.current_header,bx+28,by+46,bw-56,18,14,RGB(187,212,198),false,aligned,true);
  fill(dc,bx+28,by+66,bw-56,34,RGB(26,50,66));
  outline(dc,bx+28,by+66,bw-56,34,paper,1);
  label(dc,view.current_password_line,bx+38,by+71,bw-76,24,18,gold,true,centered,true);
 } else {
  fill(dc,bx+28,by+50,bw-56,46,RGB(20,38,52));
  outline(dc,bx+28,by+50,bw-56,46,RGB(84,124,144),1);
  label(dc,view.missing_provider_hint,bx+38,by+60,bw-76,28,14,RGB(187,212,198),false,centered,true);
 }

 const int cnt_w=78;
 const int cnt_x=rtl ? (bx+28) : (bx+bw-28-cnt_w);
 const int hdr_x=rtl ? (bx+28+cnt_w+10) : (bx+28);
 const int hdr_w=bw-56-cnt_w-10;
 label(dc,view.entry_header,hdr_x,by+107,hdr_w,20,14,paper,true,aligned,true);
 fill(dc,cnt_x,by+106,cnt_w,22,RGB(24,58,76));
 outline(dc,cnt_x,by+106,cnt_w,22,gold,1);
 label(dc,view.counter_badge,cnt_x+4,by+108,cnt_w-8,18,13,gold,true,centered,true);

 // 18-symbol boxed slot strip (3 groups of 6, left-to-right order).
 constexpr int cell_w=40,cell_h=48,cell_gap=3,grp_gap=12;
 constexpr int strip_w=18*cell_w+15*cell_gap+2*grp_gap;
 const int strip_x=bx+(bw-strip_w)/2;
 const int grp_w=6*cell_w+5*cell_gap;
 for(std::size_t g=0u;g<3u;++g) {
  const int gx=strip_x+static_cast<int>(g)*(grp_w+grp_gap);
  label(dc,pdecor.group_labels[g],gx,by+130,grp_w,14,10,RGB(146,184,198),true,DT_CENTER|DT_TOP,true);
 }
 const int strip_y=by+145;
 for(std::size_t i=0u;i<18u;++i) {
  const auto& cell=view.slots[i];
  const int grp=static_cast<int>(i/6u);
  const int cx=strip_x+static_cast<int>(i)*(cell_w+cell_gap)+grp*grp_gap;
  const COLORREF bg=cell.active ? RGB(52,58,34) : (cell.occupied ? RGB(24,56,74) : RGB(16,32,44));
  const COLORREF bd=cell.active ? gold : (cell.occupied ? RGB(96,176,196) : RGB(62,88,104));
  fill(dc,cx,strip_y,cell_w,cell_h,bg);
  outline(dc,cx,strip_y,cell_w,cell_h,bd,cell.active ? 2 : 1);
  label(dc,std::to_wstring(i+1u),cx+2,strip_y+2,cell_w-4,11,9,RGB(142,172,184),false,DT_CENTER|DT_TOP,true);
  label(dc,cell.glyph,cx+2,strip_y+12,cell_w-4,20,16,cell.active ? gold : paper,true,DT_CENTER|DT_TOP,true);
  label(dc,cell.code_text,cx+2,strip_y+33,cell_w-4,13,10,cell.active ? gold : RGB(165,204,210),false,DT_CENTER|DT_TOP,true);
 }

 fill(dc,bx+28,by+200,bw-56,36,RGB(20,42,56));
 outline(dc,bx+28,by+200,bw-56,36,gold,1);
 const std::wstring shown=classic_ltr(app.password_ui.input_text+L"_",rtl);
 label(dc,shown,bx+40,by+205,bw-80,26,17,paper,true,DT_LEFT|DT_TOP,true);

 const int card_x=bx+28,card_y=by+244,card_w=bw-56,card_h=106;
 COLORREF st_bg=RGB(20,44,60),st_bd=RGB(84,132,156),bdg_bg=RGB(28,62,84),bdg_fg=gold;
 if(view.validity==ClassicPasswordValidityKind::valid) {
  st_bg=RGB(18,64,44);st_bd=RGB(96,224,152);bdg_bg=RGB(26,92,62);bdg_fg=RGB(190,255,212);
 } else if(view.validity==ClassicPasswordValidityKind::invalid) {
  st_bg=RGB(78,24,28);st_bd=RGB(240,108,104);bdg_bg=RGB(118,34,40);bdg_fg=RGB(255,198,196);
 }
 fill(dc,card_x,card_y,card_w,card_h,st_bg);
 outline(dc,card_x,card_y,card_w,card_h,st_bd,2);
 fill(dc,rtl ? (card_x+card_w-6) : card_x,card_y,6,card_h,st_bd);

 constexpr int bdg_w=118,prv_w=204;
 const int bdg_x=rtl ? (card_x+card_w-16-bdg_w) : (card_x+16);
 const int prv_x=rtl ? (bdg_x-10-prv_w) : (bdg_x+bdg_w+10);
 fill(dc,bdg_x,card_y+8,bdg_w,26,bdg_bg);
 outline(dc,bdg_x,card_y+8,bdg_w,26,st_bd,1);
 label(dc,view.status_badge,bdg_x+4,card_y+11,bdg_w-8,20,13,bdg_fg,true,centered,true);
 fill(dc,prv_x,card_y+8,prv_w,26,RGB(16,38,52));
 outline(dc,prv_x,card_y+8,prv_w,26,st_bd,1);
 label(dc,pdecor.stage_preview_badge,prv_x+6,card_y+11,prv_w-12,20,12,bdg_fg,true,centered,true);
 label(dc,view.status_detail,card_x+16,card_y+38,card_w-32,32,13,paper,true,aligned|DT_WORDBREAK,true);

 if(!app.password_ui.error.empty()) {
  label(dc,app.password_ui.error,card_x+16,card_y+72,card_w-32,28,12,RGB(255,172,164),true,aligned|DT_WORDBREAK,true);
 } else if(!app.password_ui.info.empty()) {
  label(dc,app.password_ui.info,card_x+16,card_y+72,card_w-32,28,12,RGB(172,240,192),true,aligned|DT_WORDBREAK,true);
 }

 label(dc,view.gamepad_hint,bx+24,by+bh-54,bw-48,18,12,gold,true,centered,true);
 draw_win32_contextual_legend_strip(
  dc,bx+18,by+bh-32,bw-36,24,ClassicContextualLegendContext::password,language,false,
  RGB(24,78,62),gold,true);
}
std::wstring classic_hud_clock_text(const MatchRuntimeState& state,ClassicLanguage language) {
 const bool rtl=is_classic_rtl(language);
 const auto remaining=state.session.current.clock.remaining;
 auto base=classic_clock_text(remaining,language);
 ClassicMatchPeriod period=ClassicMatchPeriod::first_half;
 if(state.session.lifecycle && state.session.lifecycle->period27 && *state.session.lifecycle->period27<=3u) {
  period=static_cast<ClassicMatchPeriod>(*state.session.lifecycle->period27);
 }
 const std::uint16_t min_half=(period==ClassicMatchPeriod::extra_first_half || period==ClassicMatchPeriod::extra_second_half)
  ? std::uint16_t{90} : std::uint16_t{180};
 const std::uint16_t half_clock=std::max(min_half,remaining);
 const auto formatted=format_classic_match_minute(classic_match_minute(period,half_clock,remaining));
 base+=L" · ";
 base+=classic_ltr(widen(formatted),rtl);
 return base;
}

void render_classic_sprite_pitch(HDC dc,const App& app,const MatchRuntimeState& state,int dst_x,int dst_y,int dst_w,int dst_h,bool rtl) {
 if(!app.sprite_renderer || dst_w<=0 || dst_h<=0)return;
 const ClassicViewportAspect aspect=(app.aspect && *app.aspect==MatchDisplayAspect::wide)
  ? ClassicViewportAspect::aspect_16_9 : ClassicViewportAspect::aspect_4_3;
 const bool exact_cam=app.extras.render_check_active() ||
  app.extras.difficulty().id==agy::DifficultyProfileId::original;
 (void)render_classic_host_sprite_surface(
  *app.sprite_renderer,
  app.sprite_surface,
  state,
  aspect,
  app.camera_mode,
  rtl,
  exact_cam,
  app.sprite_anim_tick,
  app.smoothed_follow_x_8_8,
  app.has_smoothed_follow_x,
  ClassicPixelFormat::bgra8888);

 BITMAPINFO bmi{};
 bmi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
 bmi.bmiHeader.biWidth=app.sprite_surface.width;
 bmi.bmiHeader.biHeight=-app.sprite_surface.height;
 bmi.bmiHeader.biPlanes=1;
 bmi.bmiHeader.biBitCount=32;
 bmi.bmiHeader.biCompression=BI_RGB;
 const auto fframe=compute_classic_foundation_camera_framing(app.foundation,app.extras.render_check_active());
 const auto zrect=compute_classic_zoomed_pitch_rect(ClassicCutInRect{dst_x,dst_y,dst_w,dst_h},fframe);
 const int old_clip=(fframe.camera_override_active || fframe.zoom_scale>1.0005f || fframe.pan_x!=0 || fframe.pan_y!=0) ? SaveDC(dc) : 0; if(old_clip)IntersectClipRect(dc,dst_x,dst_y,dst_x+dst_w,dst_y+dst_h);
 const int old_mode=SetStretchBltMode(dc,COLORONCOLOR); StretchDIBits(dc,zrect.x,zrect.y,zrect.w,zrect.h,0,0,app.sprite_surface.width,app.sprite_surface.height,app.sprite_surface.data(),&bmi,DIB_RGB_COLORS,SRCCOPY); SetStretchBltMode(dc,old_mode); if(old_clip)RestoreDC(dc,old_clip);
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
void render_classic_story_portrait_card(HDC dc,const App& app,const ClassicStoryPortraitSlotView& slot,int x,int y,int size) {
 if(!slot.visible)return;
 const auto* spr=app.sprite_renderer ? &*app.sprite_renderer : nullptr;
 const auto surf=app.story.render_portrait_surface(slot,ClassicPixelFormat::bgra8888,2,spr);
 if(surf.empty())return;
 BITMAPINFO bmi{};
 bmi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
 bmi.bmiHeader.biWidth=surf.width;
 bmi.bmiHeader.biHeight=-surf.height;
 bmi.bmiHeader.biPlanes=1;
 bmi.bmiHeader.biBitCount=32;
 bmi.bmiHeader.biCompression=BI_RGB;
 const int old_mode=SetStretchBltMode(dc,COLORONCOLOR);
 StretchDIBits(dc,x,y,size,size,0,0,surf.width,surf.height,surf.data(),&bmi,DIB_RGB_COLORS,SRCCOPY);
 SetStretchBltMode(dc,old_mode);
}
void render_classic_story_box(HDC dc,const App& app,ClassicLanguage language,int pitch_left) {
 const auto box=app.story.current_box_view(language);
 if(!box.active)return;
 const int bx=pitch_left+18,by=468,bw=pitch_w-36,bh=152;
 const UINT reading=box.right_to_left ? DT_RTLREADING : 0;
 const UINT main_align=DT_TOP|DT_WORDBREAK|reading|(box.right_to_left ? DT_RIGHT : DT_LEFT);
 const UINT opp_align=DT_TOP|reading|(box.right_to_left ? DT_LEFT : DT_RIGHT);
 fill(dc,bx,by,bw,bh,ink);
 outline(dc,bx,by,bw,bh,paper,3);
 outline(dc,bx+4,by+4,bw-8,bh-8,gold,1);
 constexpr int portrait_size=96;
 constexpr int portrait_pad=104;
 if(box.display_left_portrait.visible) {
  render_classic_story_portrait_card(dc,app,box.display_left_portrait,bx+10,by+12,portrait_size);
 }
 if(box.display_right_portrait.visible) {
  render_classic_story_portrait_card(dc,app,box.display_right_portrait,bx+bw-10-portrait_size,by+12,portrait_size);
 }
 const int text_left=bx+16+(box.display_left_portrait.visible ? portrait_pad : 0);
 const int text_right=bx+bw-16-(box.display_right_portrait.visible ? portrait_pad : 0);
 const int text_w=std::max(160,text_right-text_left);
 if(!box.speaker.empty()) {
  const int badge_reserve=box.status_badge.empty() ? 0 : 164;
  const int sx=box.right_to_left ? (text_left+badge_reserve) : text_left;
  const int sw=std::max(80,text_w-badge_reserve);
  fill(dc,box.right_to_left ? (sx+sw-3) : sx,by+12,3,22,gold);
  label(dc,box.speaker,box.right_to_left ? sx : (sx+7),by+12,std::max(60,sw-9),24,18,gold,true,main_align);
 }
 if(!box.status_badge.empty()) {
  const int badge_x=box.right_to_left ? text_left : (text_right-156);
  label(dc,box.status_badge,badge_x,by+12,156,22,14,RGB(168,215,190),true,opp_align);
 }
 const int body_h=box.waiting_for_choice
  ? (box.extra_info_line.empty() ? 52 : 34)
  : (box.extra_info_line.empty() ? 84 : 62);
 label(dc,box.body_with_indicator,text_left,by+40,text_w,body_h,18,paper,false,main_align);
 if(!box.extra_info_line.empty()) {
  const int hint_y=by+(box.waiting_for_choice ? 76 : 104);
  label(dc,box.extra_info_line,text_left,hint_y,text_w,18,13,RGB(154,224,238),false,main_align,true);
 }
 if(box.waiting_for_choice && !box.choice_labels.empty()) {
  const std::size_t n_ch=std::min<std::size_t>(box.choice_labels.size(),4u);
  const int col_w=std::max(40,text_w/static_cast<int>(std::max<std::size_t>(1u,n_ch)));
  const int ch_px=(n_ch>=4u) ? 14 : 16;
  for(std::size_t i=0;i<n_ch;++i) {
   const bool selected=i==box.selected_choice_index;
   const int cx=box.right_to_left ? (text_right-(static_cast<int>(i)+1)*col_w) : (text_left+static_cast<int>(i)*col_w);
   label(dc,classic_menu_item_text(box.choice_labels[i],selected,language),cx,by+96,col_w-4,24,ch_px,selected?gold:paper,selected,main_align,true);
  }
 }
 label(dc,box.controls_hint,text_left,by+bh-26,text_w,18,13,RGB(185,204,196),false,opp_align);
}
void render_classic_save_browser_overlay(HDC dc,const App& app,ClassicLanguage language,int pitch_left) {
 const auto& browser=app.extras.save_browser();
 const bool rtl=is_classic_rtl(language);
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
 const UINT opp_align=DT_TOP|reading|(rtl ? DT_LEFT : DT_RIGHT);
 const UINT centered=DT_TOP|DT_CENTER|reading;
 const int bx=pitch_left+26,by=pitch_y+12,bw=pitch_w-52,bh=pitch_h-24;
 fill(dc,bx,by,bw,bh,ink);
 outline(dc,bx,by,bw,bh,gold,3);
 outline(dc,bx+4,by+4,bw-8,bh-8,paper,1);
 const auto sb_stats=build_classic_save_browser_header_stats(browser.slots(),language);
 constexpr int mode_w=150,sum_w=160;
 const int badge_x=rtl ? (bx+18) : (bx+bw-18-mode_w);
 const int sum_x=rtl ? (badge_x+mode_w+8) : (badge_x-8-sum_w);
 const int title_x=rtl ? (sum_x+sum_w+10) : (bx+18);
 const int title_w=std::max(140,bw-36-mode_w-sum_w-18);
 label(dc,browser.title_text(language),title_x,by+12,title_w,28,20,gold,true,aligned,true);
 const bool is_load=(browser.action()==ClassicSaveBrowserAction::load);
 fill(dc,badge_x,by+12,mode_w,26,is_load ? RGB(20,76,66) : RGB(62,48,22));
 outline(dc,badge_x,by+12,mode_w,26,is_load ? RGB(104,224,178) : gold,1);
 label(dc,browser.mode_badge_text(language),badge_x+4,by+16,mode_w-8,20,13,is_load ? RGB(198,255,228) : gold,true,centered,true);
 fill(dc,sum_x,by+12,sum_w,26,RGB(22,46,64));
 outline(dc,sum_x,by+12,sum_w,26,sb_stats.corrupted_count>0u ? RGB(236,112,104) : RGB(96,164,196),1);
 label(dc,sb_stats.summary_pill,sum_x+4,by+16,sum_w-8,20,12,
       sb_stats.corrupted_count>0u ? RGB(255,198,194) : RGB(188,232,244),true,centered,true);
 int list_top=by+46;
 if(!app.extras.has_save_directory() && !browser.preview_samples_active()) {
  fill(dc,bx+18,list_top,bw-36,22,RGB(78,36,34));
  label(dc,browser.no_save_dir_hint(language),bx+24,list_top+2,bw-48,18,12,gold,true,centered,true);
  list_top+=25;
 }
 const int avail_h=(by+bh-52)-list_top;
 const int row_step=std::max(36,avail_h/8);
 const int row_h=row_step-4;
 const auto& slots_arr=browser.slots();
 for(std::size_t i=0;i<ClassicSaveBrowserOverlay::kSlotCount;++i) {
  const int ry=list_top+static_cast<int>(i)*row_step;
  const auto card=browser.slot_card_view(i,app.mod_manager.has_mod(),language);
  const bool sel=card.selected;
  const bool del_arm=browser.delete_confirm_active_at(i);
  const COLORREF row_bg=del_arm ? RGB(86,26,34) : (sel ? RGB(34,74,98) : (card.has_error ? RGB(48,22,28) : (card.occupied ? RGB(20,52,66) : RGB(16,32,44))));
  fill(dc,bx+18,ry,bw-36,row_h,row_bg);
  outline(dc,bx+18,ry,bw-36,row_h,del_arm ? RGB(246,118,108) : (sel ? gold : (card.has_error ? RGB(216,96,92) : (card.occupied ? RGB(78,122,140) : RGB(44,64,76)))),(sel || del_arm) ? 2 : 1);
  if(sel) {
   fill(dc,rtl ? (bx+bw-18-3) : (bx+18),ry,3,row_h,del_arm ? RGB(246,118,108) : gold);
  }
  constexpr int slot_w=36,stat_w=96,score_w=58,mod_w=46,pad=4;
  const int sx=rtl ? (bx+bw-22-slot_w) : (bx+22);
  fill(dc,sx,ry+3,slot_w,row_h-6,sel ? gold : (card.has_error ? RGB(104,34,40) : (card.occupied ? RGB(30,82,102) : RGB(24,38,48))));
  label(dc,card.slot_badge,sx+2,ry+6,slot_w-4,row_h-12,13,sel ? ink : (card.occupied ? paper : RGB(150,170,166)),true,centered,true);
  int trail_x=rtl ? (bx+22) : (bx+bw-22-stat_w);
  const COLORREF st_bg=card.has_error ? RGB(108,32,36) : (card.occupied ? RGB(20,82,58) : RGB(24,38,48));
  const COLORREF st_bd=card.has_error ? RGB(236,112,104) : (card.occupied ? RGB(104,224,158) : RGB(84,104,116));
  const COLORREF st_fg=card.has_error ? RGB(255,214,210) : (card.occupied ? RGB(224,255,236) : RGB(166,184,180));
  fill(dc,trail_x,ry+4,stat_w,row_h-8,st_bg);
  outline(dc,trail_x,ry+4,stat_w,row_h-8,st_bd,1);
  label(dc,card.status_pill,trail_x+3,ry+7,stat_w-6,row_h-14,11,st_fg,true,centered,true);
  int inner_left=rtl ? (trail_x+stat_w+pad) : (sx+slot_w+pad);
  int inner_right=rtl ? (sx-pad) : (trail_x-pad);
  if(card.occupied) {
   const int sc_x=rtl ? inner_left : (inner_right-score_w);
   fill(dc,sc_x,ry+4,score_w,row_h-8,RGB(16,38,52));
   outline(dc,sc_x,ry+4,score_w,row_h-8,card.has_error ? RGB(160,84,84) : gold,1);
   label(dc,card.score_pill,sc_x+3,ry+6,score_w-6,row_h-12,13,gold,true,centered,true);
   if(rtl)inner_left=sc_x+score_w+pad;
   else inner_right=sc_x-pad;
   if(card.mod_active && !card.mod_pill.empty()) {
    const int mx=rtl ? inner_left : (inner_right-mod_w);
    fill(dc,mx,ry+5,mod_w,row_h-10,RGB(64,46,96));
    outline(dc,mx,ry+5,mod_w,row_h-10,RGB(186,154,242),1);
    label(dc,card.mod_pill,mx+2,ry+8,mod_w-4,row_h-16,10,RGB(224,204,255),true,centered,true);
    if(rtl)inner_left=mx+mod_w+pad;
    else inner_right=mx-pad;
   }
  }
  const int tw=std::max(80,inner_right-inner_left);
  label(dc,card.stage_cup_text,inner_left+2,ry+2,tw-4,17,13,
        card.has_error ? RGB(255,198,194) : (sel ? gold : (card.occupied ? paper : RGB(155,175,168))),
        sel || card.occupied,aligned,true);
  label(dc,card.meta_line,inner_left+2,ry+18,tw-4,14,11,
        card.has_error ? RGB(232,164,160) : RGB(168,204,196),false,aligned,true);
  const std::uint8_t prog_pct=classic_save_slot_campaign_progress_pct(
   card.occupied,card.has_error,slots_arr[i].match_stage);
  if(prog_pct>0u && tw>28) {
   const int pb_w=tw-6;
   const int pb_fill=std::max(2,(pb_w*static_cast<int>(prog_pct))/100);
   const int pb_x=inner_left+3;
   const int pb_fx=rtl ? (pb_x+pb_w-pb_fill) : pb_x;
   fill(dc,pb_x,ry+row_h-3,pb_w,2,RGB(18,40,52));
   fill(dc,pb_fx,ry+row_h-3,pb_fill,2,sel ? gold : RGB(96,214,158));
  }
 }
 if(!browser.status_message().empty()) {
  const COLORREF msg_col=browser.delete_confirm_armed() ? RGB(255,188,128) : RGB(168,232,184);
  label(dc,browser.status_message(),bx+18,by+bh-52,bw-36,20,13,msg_col,true,centered,true);
 }
 draw_win32_contextual_legend_strip(
  dc,bx+18,by+bh-30,bw-36,22,ClassicContextualLegendContext::save_browser,language,is_load,
  RGB(24,78,62),gold,true);
}
void render_classic_frontend_overlay(HDC dc,const App& app,ClassicLanguage language,int pitch_left) {
 const auto& shell=app.extras.frontend_shell();
 const bool rtl=is_classic_rtl(language);
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
 const UINT centered=DT_TOP|DT_CENTER|reading;
 const std::wstring mod_title=app.mod_manager.has_mod()
  ? compact_classic_mod_pill_label(classic_mod_display_title(app.mod_manager.manifest(),language))
  : std::wstring{};
 const auto dash=app.extras.build_frontend_dashboard(
  app.audio_mixer,app.mod_manager.has_mod(),mod_title,language);
 const auto& cprog=app.extras.campaign_loop().progress();
 const auto mod_insp=build_classic_mod_pack_card_inspect_decor(
  app.mod_manager.has_mod() ? app.mod_manager.mod_root() : std::filesystem::path{},language);
 ClassicTitleModeDecorInput tdec_in{};
 tdec_in.difficulty_id=app.extras.difficulty().id;
 tdec_in.difficulty_badge=dash.profile_pills[rtl ? 3u : 1u].value;
 tdec_in.mod_active=app.mod_manager.has_mod();
 tdec_in.has_wav_audio_pack=app.audio_mixer.loaded_pack_info().has_value() || mod_insp.has_audio_pack;
 tdec_in.shader_count=mod_insp.validated_shader_count>0u
  ? mod_insp.validated_shader_count
  : (dash.profile_pills[2].highlighted ? 1u : 0u);
 tdec_in.current_stage_one_based=static_cast<std::uint8_t>(std::min<unsigned>(app.extras.selected_campaign_stage()+1u,34u));
 tdec_in.unlocked_stages=static_cast<std::uint8_t>(std::min<unsigned>(cprog.highest_unlocked_stage+1u,34u));
 tdec_in.has_password_slot=!cprog.last_password.empty() || !app.extras.campaign_loop().cached_continue_password().empty() ||
  cprog.campaign.total_matches_played>0u;
 tdec_in.mod_title=mod_title;
 const auto tdec=build_classic_title_mode_decor_view(tdec_in,language);

 const int bx=pitch_left+34,by=pitch_y+12,bw=pitch_w-68,bh=pitch_h-24;
 fill(dc,bx,by,bw,bh,ink);
 outline(dc,bx,by,bw,bh,gold,3);
 outline(dc,bx+4,by+4,bw-8,bh-8,RGB(64,104,124),1);

 if(app.codex_open) {
  ClassicCodexDecorInput cin{};
  cin.selected_stage0=app.extras.selected_campaign_stage();
  cin.highest_unlocked0=cprog.highest_unlocked_stage;
  cin.current_campaign_stage0=cprog.campaign.current_stage;
  cin.difficulty_id=app.extras.difficulty().id;
  cin.difficulty_label=app.extras.difficulty_badge(language);
  cin.rebirth_active=tdec.rebirth_active;
  cin.sprite_pack=app.sprite_renderer ? &*app.sprite_renderer : nullptr;
  cin.language=language;
  const auto cview=build_classic_codex_decor_view(cin);

  fill(dc,cview.active_edge_on_right ? (bx+bw-6) : (bx+3),by+4,3,std::max(8,bh-8),gold);
  const int inner_x=bx+20,inner_w=bw-40;
  constexpr int stg_bdg_w=134,cup_bdg_w=192;
  const int stg_bdg_x=rtl ? (inner_x+inner_w-stg_bdg_w) : inner_x;
  const int cup_bdg_x=rtl ? inner_x : (inner_x+inner_w-cup_bdg_w);
  const int hdr_x=rtl ? (cup_bdg_x+cup_bdg_w+8) : (stg_bdg_x+stg_bdg_w+8);
  const int hdr_w=std::max(140,inner_w-stg_bdg_w-cup_bdg_w-16);
  fill(dc,stg_bdg_x,by+10,stg_bdg_w,24,RGB(20,52,72));
  outline(dc,stg_bdg_x,by+10,stg_bdg_w,24,RGB(96,178,214),1);
  label(dc,cview.stage_badge,stg_bdg_x+4,by+12,stg_bdg_w-8,20,11,RGB(188,236,252),true,centered,true);
  label(dc,cview.header_title,hdr_x,by+8,hdr_w,26,18,gold,true,centered,true);
  fill(dc,cup_bdg_x,by+10,cup_bdg_w,24,RGB(48,42,18));
  outline(dc,cup_bdg_x,by+10,cup_bdg_w,24,gold,1);
  label(dc,cview.cup_and_diff_pill,cup_bdg_x+4,by+12,cup_bdg_w-8,20,11,gold,true,centered,true);

  const int hero_y=by+42,hero_h=178;
  fill(dc,inner_x,hero_y,inner_w,hero_h,RGB(14,34,48));
  outline(dc,inner_x,hero_y,inner_w,hero_h,RGB(76,128,152),1);
  fill(dc,rtl ? (inner_x+inner_w-3) : inner_x,hero_y,3,hero_h,gold);
  draw_win32_kit_chip(dc,inner_x+14,hero_y+8,15,9,18,cview.display_left_kit,paper);
  draw_win32_kit_chip(dc,inner_x+inner_w-38,hero_y+8,15,9,18,cview.display_right_kit,paper);
  label(dc,cview.rival_team_title,inner_x+46,hero_y+6,inner_w-92,24,16,paper,true,centered,true);

  const int pgap=12,pw=(inner_w-32-pgap)/2;
  const int ace_x=rtl ? (inner_x+16+pw+pgap) : (inner_x+16);
  const int sp_x=rtl ? (inner_x+16) : (inner_x+16+pw+pgap);
  fill(dc,ace_x,hero_y+42,pw,26,RGB(20,58,64));
  outline(dc,ace_x,hero_y+42,pw,26,RGB(96,214,152),1);
  label(dc,cview.captain_ace_badge,ace_x+6,hero_y+45,pw-12,20,12,RGB(188,246,214),true,centered,true);
  fill(dc,sp_x,hero_y+42,pw,26,RGB(58,28,44));
  outline(dc,sp_x,hero_y+42,pw,26,gold,1);
  label(dc,cview.special_move_badge,sp_x+6,hero_y+45,pw-12,20,12,gold,true,centered,true);

  fill(dc,inner_x+16,hero_y+78,inner_w-32,26,RGB(20,46,66));
  outline(dc,inner_x+16,hero_y+78,inner_w-32,26,RGB(96,178,214),1);
  label(dc,cview.diff_modifier_badge,inner_x+22,hero_y+81,inner_w-44,20,12,RGB(188,236,252),true,centered,true);
  label(dc,cview.bio_summary,inner_x+16,hero_y+116,inner_w-32,48,13,paper,false,centered,true);

  const int gk_y=hero_y+hero_h+14,gk_h=176;
  fill(dc,inner_x,gk_y,inner_w,gk_h,RGB(16,38,52));
  outline(dc,inner_x,gk_y,inner_w,gk_h,RGB(84,152,164),1);
  fill(dc,rtl ? (inner_x+inner_w-3) : inner_x,gk_y,3,gk_h,RGB(96,214,152));
  constexpr int ovr_w=136;
  const int ovr_x=rtl ? (inner_x+16) : (inner_x+inner_w-16-ovr_w);
  const int gkh_x=rtl ? (ovr_x+ovr_w+10) : (inner_x+16);
  const int gkh_w=std::max(160,inner_w-32-ovr_w-10);
  fill(dc,ovr_x,gk_y+10,ovr_w,26,RGB(52,46,20));
  outline(dc,ovr_x,gk_y+10,ovr_w,26,gold,1);
  label(dc,cview.keeper_rating_text,ovr_x+6,gk_y+13,ovr_w-12,20,12,gold,true,centered,true);
  const std::wstring gk_headline=cview.keeper_header+L" \u00B7 "+cview.keeper_tier_badge;
  label(dc,gk_headline,gkh_x,gk_y+12,gkh_w,24,14,RGB(188,246,214),true,aligned,true);

  for(int by_row : {gk_y+50,gk_y+110}) {
   const bool is_catch=(by_row==gk_y+50);
   const std::wstring& lbl=is_catch ? cview.keeper_catch_label : cview.keeper_punch_label;
   const std::uint8_t pct=is_catch ? cview.keeper_catch_pct : cview.keeper_punch_pct;
   const COLORREF bar_col=is_catch ? RGB(72,216,144) : RGB(242,188,68);
   label(dc,lbl,inner_x+16,by_row,inner_w-32,20,12,paper,false,aligned,true);
   const int bar_x=inner_x+16,bar_y=by_row+24,bar_w=inner_w-32,bar_h=13;
   fill(dc,bar_x,bar_y,bar_w,bar_h,RGB(10,22,30));
   outline(dc,bar_x,bar_y,bar_w,bar_h,RGB(72,110,128),1);
   const int fw=std::max(6,bar_w*static_cast<int>(pct)/100);
   fill(dc,rtl ? (bar_x+bar_w-fw) : bar_x,bar_y+2,fw,bar_h-4,bar_col);
  }

  const int ctrl_y=by+bh-32,ctrl_h=24;
  constexpr int agap=8;
  const int act_w=(inner_w-agap*3)/4;
  for(std::size_t col=0u;col<4u;++col) {
   const auto& fp=cview.footer_pills[col];
   const int ax=inner_x+static_cast<int>(col)*(act_w+agap);
   const COLORREF bg=fp.primary ? RGB(24,78,62) : RGB(18,40,56);
   const COLORREF bd=fp.primary ? gold : RGB(76,122,148);
   fill(dc,ax,ctrl_y,act_w,ctrl_h,bg);
   outline(dc,ax,ctrl_y,act_w,ctrl_h,bd,1);
   if(fp.primary)fill(dc,rtl ? (ax+act_w-3) : ax,ctrl_y,3,ctrl_h,gold);
   label(dc,fp.full_text,ax+4,ctrl_y+3,act_w-8,ctrl_h-6,11,fp.primary ? gold : paper,fp.primary,centered,true);
  }
  return;
 }

 if(shell.current_screen()==agy::FrontEndScreen::CampaignMenu) {
  ClassicCampaignBracketDecorInput bin{};
  bin.selected_stage0=app.extras.selected_campaign_stage();
  bin.highest_unlocked0=cprog.highest_unlocked_stage;
  bin.current_campaign_stage0=cprog.campaign.current_stage;
  bin.difficulty_label=app.extras.difficulty_badge(language);
  bin.rebirth_active=tdec.rebirth_active;
  bin.sprite_pack=app.sprite_renderer ? &*app.sprite_renderer : nullptr;
  bin.language=language;
  const auto bview=build_classic_campaign_bracket_decor_view(bin);

  fill(dc,bview.active_edge_on_right ? (bx+bw-6) : (bx+3),by+4,3,std::max(8,bh-8),gold);
  const int inner_x=bx+20,inner_w=bw-40;
  constexpr int stg_bdg_w=134,stat_bdg_w=112;
  const int stg_bdg_x=rtl ? (inner_x+inner_w-stg_bdg_w) : inner_x;
  const int stat_bdg_x=rtl ? inner_x : (inner_x+inner_w-stat_bdg_w);
  const int hdr_x=rtl ? (stat_bdg_x+stat_bdg_w+8) : (stg_bdg_x+stg_bdg_w+8);
  const int hdr_w=std::max(140,inner_w-stg_bdg_w-stat_bdg_w-16);
  fill(dc,stg_bdg_x,by+10,stg_bdg_w,24,RGB(20,52,72));
  outline(dc,stg_bdg_x,by+10,stg_bdg_w,24,RGB(96,178,214),1);
  label(dc,bview.stage_badge,stg_bdg_x+4,by+12,stg_bdg_w-8,20,11,RGB(188,236,252),true,centered,true);
  label(dc,bview.header_title,hdr_x,by+8,hdr_w,26,18,gold,true,centered,true);
  const bool sel_done=(bin.selected_stage0<bin.current_campaign_stage0);
  const COLORREF sbg=sel_done ? RGB(20,76,56) : RGB(48,42,18);
  const COLORREF sbd=sel_done ? RGB(96,224,158) : gold;
  fill(dc,stat_bdg_x,by+10,stat_bdg_w,24,sbg);
  outline(dc,stat_bdg_x,by+10,stat_bdg_w,24,sbd,1);
  label(dc,bview.status_pill,stat_bdg_x+4,by+12,stat_bdg_w-8,20,11,sel_done ? RGB(196,255,216) : gold,true,centered,true);

  const int mu_y=by+42,mu_h=68;
  fill(dc,inner_x,mu_y,inner_w,mu_h,RGB(14,34,48));
  outline(dc,inner_x,mu_y,inner_w,mu_h,RGB(76,128,152),1);
  fill(dc,rtl ? (inner_x+inner_w-4) : inner_x,mu_y,4,mu_h,gold);
  draw_win32_kit_chip(dc,inner_x+12,mu_y+8,12,7,16,bview.display_left_kit,paper);
  draw_win32_kit_chip(dc,inner_x+inner_w-31,mu_y+8,12,7,16,bview.display_right_kit,paper);
  label(dc,bview.matchup_line,inner_x+38,mu_y+6,inner_w-76,22,15,paper,true,centered,true);

  const int tag_y=mu_y+34,tag_gap=10,tag_w=(inner_w-28-tag_gap)/2;
  const int gk_x=rtl ? (inner_x+14+tag_w+tag_gap) : (inner_x+14);
  const int sp_x=rtl ? (inner_x+14) : (inner_x+14+tag_w+tag_gap);
  fill(dc,gk_x,tag_y,tag_w,24,RGB(20,58,72));
  outline(dc,gk_x,tag_y,tag_w,24,RGB(96,214,152),1);
  label(dc,bview.keeper_preview_tag,gk_x+5,tag_y+3,tag_w-10,18,11,RGB(188,246,214),true,centered,true);
  fill(dc,sp_x,tag_y,tag_w,24,RGB(58,28,44));
  outline(dc,sp_x,tag_y,tag_w,24,gold,1);
  label(dc,bview.special_move_tag,sp_x+5,tag_y+3,tag_w-10,18,11,gold,true,centered,true);

  const int cup_y=mu_y+mu_h+10,cup_h=58;
  constexpr int cgap=8;
  const int cw=(inner_w-cgap*4)/5;
  fill(dc,inner_x+16,cup_y+cup_h/2-1,inner_w-32,2,RGB(62,92,110));
  for(std::size_t col=0u;col<5u;++col) {
   const auto& node=bview.cup_nodes[col];
   const int nx=inner_x+static_cast<int>(col)*(cw+cgap);
   const COLORREF nbg=node.active ? RGB(52,46,20) : (node.completed ? RGB(18,64,50) : RGB(18,38,52));
   const COLORREF nbd=node.active ? gold : (node.completed ? RGB(96,214,152) : RGB(72,102,120));
   fill(dc,nx,cup_y,cw,cup_h,nbg);
   outline(dc,nx,cup_y,cw,cup_h,nbd,1);
   if(node.active)fill(dc,rtl ? (nx+cw-3) : nx,cup_y+1,3,cup_h-2,gold);
   label(dc,node.stage_span_tag,nx+4,cup_y+5,cw-8,18,11,nbd,true,centered,true);
   label(dc,node.cup_title,nx+4,cup_y+26,cw-8,24,11,node.active ? gold : paper,node.active || node.completed,centered,true);
  }

  const int pip_y=cup_y+cup_h+10,pip_h=34,lbl_pip_w=120;
  const int lbl_pip_x=rtl ? (inner_x+inner_w-lbl_pip_w) : inner_x;
  const int pips_x=rtl ? inner_x : (inner_x+lbl_pip_w+8);
  const int pips_w=std::max(160,inner_w-lbl_pip_w-8);
  fill(dc,lbl_pip_x,pip_y,lbl_pip_w,pip_h,RGB(16,38,52));
  outline(dc,lbl_pip_x,pip_y,lbl_pip_w,pip_h,RGB(84,124,144),1);
  label(dc,bview.tier_road_label,lbl_pip_x+5,pip_y+7,lbl_pip_w-10,20,11,gold,true,centered,true);
  const std::size_t pcnt=std::max<std::size_t>(1u,bview.active_cup_pips.size());
  constexpr int pgap=6;
  const int pw=(pips_w-pgap*static_cast<int>(pcnt-1u))/static_cast<int>(pcnt);
  for(std::size_t pi=0u;pi<bview.active_cup_pips.size();++pi) {
   const auto& pip=bview.active_cup_pips[pi];
   const int px_p=pips_x+static_cast<int>(pi)*(pw+pgap);
   const COLORREF pbg=pip.selected ? RGB(58,50,22) : (pip.completed ? RGB(20,72,54) : (pip.unlocked ? RGB(22,46,64) : RGB(26,30,38)));
   const COLORREF pbd=pip.selected ? gold : (pip.completed ? RGB(96,224,158) : (pip.unlocked ? RGB(96,158,186) : RGB(76,84,96)));
   fill(dc,px_p,pip_y,pw,pip_h,pbg);
   outline(dc,px_p,pip_y,pw,pip_h,pbd,1);
   if(pip.selected)fill(dc,px_p+2,pip_y+pip_h-3,std::max(4,pw-4),2,gold);
   label(dc,pip.num_tag,px_p+3,pip_y+6,std::max(10,pw-6),20,12,pip.selected ? gold : paper,pip.selected,centered,true);
  }

  const int menu_y=pip_y+pip_h+12;
  const auto count=shell.current_option_count();
  const auto focus=shell.focused_index();
  for(std::size_t row=0u;row<4u && row<count;++row) {
   const bool sel=(row==focus);
   const int ry=menu_y+static_cast<int>(row)*28;
   if(sel) {
    fill(dc,inner_x,ry,inner_w,24,RGB(22,56,64));
    outline(dc,inner_x,ry,inner_w,24,gold,1);
    fill(dc,rtl ? (inner_x+inner_w-3) : inner_x,ry,3,24,gold);
   }
   const auto text=classic_menu_item_text(classic_story_utf8_to_wide(shell.option_label(row)),sel,language);
   label(dc,text,inner_x+10,ry+2,inner_w-20,20,14,sel ? gold : paper,sel,aligned,true);
  }

  const int ctrl_y=by+bh-32,ctrl_h=24;
  constexpr int agap=8;
  const int act_w=(inner_w-agap*3)/4;
  for(std::size_t col=0u;col<4u;++col) {
   const auto& fp=bview.footer_pills[col];
   const int ax=inner_x+static_cast<int>(col)*(act_w+agap);
   const COLORREF bg=fp.primary ? RGB(24,78,62) : RGB(18,40,56);
   const COLORREF bd=fp.primary ? gold : RGB(76,122,148);
   fill(dc,ax,ctrl_y,act_w,ctrl_h,bg);
   outline(dc,ax,ctrl_y,act_w,ctrl_h,bd,1);
   if(fp.primary)fill(dc,rtl ? (ax+act_w-3) : ax,ctrl_y,3,ctrl_h,gold);
   label(dc,fp.full_text,ax+4,ctrl_y+3,act_w-8,ctrl_h-6,11,fp.primary ? gold : paper,fp.primary,centered,true);
  }
  return;
 }

 label(dc,classic_story_utf8_to_wide(shell.current_title()),bx+20,by+8,bw-40,26,20,gold,true,centered,true);

 const int inner_x=bx+20,inner_w=bw-40;
 const int mode_y=by+36,mode_h=52,mode_gap=10;
 const int mode_w=(inner_w-mode_gap)/2;
 for(std::size_t mc=0u;mc<2u;++mc) {
  const auto& card=tdec.mode_cards[mc];
  const int mx=inner_x+static_cast<int>(mc)*(mode_w+mode_gap);
  const COLORREF mbg=card.active ? (card.is_rebirth ? RGB(26,52,72) : RGB(20,64,50)) : RGB(14,32,46);
  const COLORREF mbd=card.active ? gold : RGB(66,104,126);
  fill(dc,mx,mode_y,mode_w,mode_h,mbg);
  outline(dc,mx,mode_y,mode_w,mode_h,mbd,1);
  if(card.active) {
   fill(dc,rtl ? (mx+mode_w-3) : mx,mode_y,3,mode_h,gold);
  }
  constexpr int badge_w=108;
  const int bdg_x=rtl ? (mx+8) : (mx+mode_w-8-badge_w);
  const int ttl_x=rtl ? (mx+8+badge_w+6) : (mx+10);
  const int ttl_w=std::max(100,mode_w-18-badge_w-6);
  label(dc,card.title,ttl_x,mode_y+5,ttl_w,20,14,card.active ? gold : paper,true,aligned,true);
  fill(dc,bdg_x,mode_y+5,badge_w,18,card.active ? RGB(34,76,56) : RGB(22,44,60));
  outline(dc,bdg_x,mode_y+5,badge_w,18,card.active ? gold : RGB(82,120,142),1);
  label(dc,card.badge,bdg_x+4,mode_y+6,badge_w-8,16,11,card.active ? RGB(255,232,138) : RGB(180,214,228),true,centered,true);
  label(dc,card.subtitle,mx+10,mode_y+27,mode_w-20,20,12,card.active ? paper : RGB(170,202,216),false,aligned,true);
 }

 const auto count=shell.current_option_count();
 const auto focus=shell.focused_index();
 constexpr std::size_t kMaxVisibleRows=6u;
 const std::size_t start_idx=(count>kMaxVisibleRows && focus>3u)
  ? std::min(focus-3u,count-kMaxVisibleRows)
  : 0u;
 const int menu_y=mode_y+mode_h+6;
 for(std::size_t row=0u;row<kMaxVisibleRows && (start_idx+row)<count;++row) {
  const std::size_t i=start_idx+row;
  const bool sel=(i==focus);
  const int ry=menu_y+static_cast<int>(row)*22;
  if(sel) {
   fill(dc,inner_x,ry,inner_w,20,RGB(22,56,64));
   outline(dc,inner_x,ry,inner_w,20,RGB(164,146,72),1);
   fill(dc,rtl ? (inner_x+inner_w-3) : inner_x,ry,3,20,gold);
  }
  const auto text=classic_menu_item_text(classic_story_utf8_to_wide(shell.option_label(i)),sel,language);
  label(dc,text,inner_x+10,ry+1,inner_w-20,18,14,sel?gold:paper,sel,aligned,true);
 }
 const int desc_y=by+232,desc_h=46;
 fill(dc,inner_x,desc_y,inner_w,desc_h,RGB(12,30,44));
 outline(dc,inner_x,desc_y,inner_w,desc_h,RGB(76,128,152),1);
 fill(dc,rtl ? (inner_x+inner_w-5) : inner_x,desc_y,5,desc_h,gold);
 label(dc,dash.description_badge,inner_x+12,desc_y+3,inner_w-24,15,11,gold,true,aligned,true);
 label(dc,dash.focused_description,inner_x+12,desc_y+18,inner_w-24,26,12,paper,false,aligned|DT_WORDBREAK,true);

 const int stg_y=desc_y+desc_h+5,stg_h=28;
 const auto ssel=build_classic_campaign_stage_select_view(
  app.extras.selected_campaign_stage(),cprog.highest_unlocked_stage,cprog.campaign.current_stage,
  app.sprite_renderer,language);
 fill(dc,inner_x,stg_y,inner_w,stg_h,RGB(16,42,56));
 outline(dc,inner_x,stg_y,inner_w,stg_h,gold,1);
 {
  constexpr int tier_w=116,st_w=98,sw_sz=12;
  const int tier_x=rtl ? (inner_x+inner_w-6-tier_w) : (inner_x+6);
  const int stat_x=rtl ? (inner_x+6) : (inner_x+inner_w-6-st_w);
  const int sw_h_x=rtl ? (tier_x-6-sw_sz) : (tier_x+tier_w+6);
  const int sw_a_x=rtl ? (sw_h_x-4-sw_sz) : (sw_h_x+sw_sz+4);
  const int mid_l=rtl ? (stat_x+st_w+6) : (sw_a_x+sw_sz+6);
  const int mid_r=rtl ? (sw_a_x-6) : (stat_x-6);
  fill(dc,tier_x,stg_y+3,tier_w,stg_h-9,RGB(24,62,78));
  outline(dc,tier_x,stg_y+3,tier_w,stg_h-9,RGB(96,178,214),1);
  label(dc,ssel.tier_badge,tier_x+3,stg_y+5,tier_w-6,stg_h-13,11,RGB(188,236,252),true,centered,true);

  fill(dc,sw_h_x,stg_y+6,sw_sz,sw_sz,win32_rgb(ssel.home_kit.jersey_primary));
  fill(dc,sw_h_x+sw_sz/3,stg_y+7,std::max(3,sw_sz/3),sw_sz-2,win32_rgb(ssel.home_kit.jersey_secondary));
  outline(dc,sw_h_x,stg_y+6,sw_sz,sw_sz,paper,1);
  fill(dc,sw_a_x,stg_y+6,sw_sz,sw_sz,win32_rgb(ssel.rival_kit.jersey_primary));
  fill(dc,sw_a_x+sw_sz/3,stg_y+7,std::max(3,sw_sz/3),sw_sz-2,win32_rgb(ssel.rival_kit.jersey_secondary));
  outline(dc,sw_a_x,stg_y+6,sw_sz,sw_sz,paper,1);

  const COLORREF st_bg=ssel.completed ? RGB(20,76,56) : (ssel.unlocked ? RGB(56,48,20) : RGB(68,26,32));
  const COLORREF st_bd=ssel.completed ? RGB(96,224,158) : (ssel.unlocked ? gold : RGB(224,104,104));
  label(dc,app.extras.frontend_stage_selector_line(language),mid_l,stg_y+3,std::max(100,mid_r-mid_l),stg_h-9,12,gold,true,centered,true);
  fill(dc,stat_x,stg_y+3,st_w,stg_h-9,st_bg);
  outline(dc,stat_x,stg_y+3,st_w,stg_h-9,st_bd,1);
  label(dc,ssel.status_badge,stat_x+3,stg_y+5,st_w-6,stg_h-13,11,
        ssel.completed ? RGB(196,255,216) : (ssel.unlocked ? gold : RGB(255,198,194)),true,centered,true);

  const int pb_w=inner_w-8,pb_fill=std::max(2,(pb_w*static_cast<int>(ssel.progress_pct))/100);
  const int pb_fx=rtl ? (inner_x+4+pb_w-pb_fill) : (inner_x+4);
  fill(dc,inner_x+4,stg_y+stg_h-4,pb_w,2,RGB(18,36,48));
  fill(dc,pb_fx,stg_y+stg_h-4,pb_fill,2,ssel.completed ? RGB(96,224,158) : gold);
 }

 struct QuickStatusItem {
  std::wstring_view label;
  std::wstring value;
  bool hi;
 };
 std::array<QuickStatusItem,5> qitems{{
  {classic_pick(language,L"DIFFICULTY",L"الصعوبة",L"難易度"),tdec.difficulty_pill,tdec.rebirth_active},
  {classic_pick(language,L"STAGE / SLOT",L"المرحلة / الحفظ",L"進行 / 保存"),tdec.stage_slot_pill,tdec_in.has_password_slot},
  {classic_pick(language,L"LANGUAGE",L"اللغة",L"言語"),tdec.language_pill,false},
  {classic_pick(language,L"AUDIO",L"الصوت",L"音声"),tdec.audio_source_pill,tdec_in.has_wav_audio_pack},
  {classic_pick(language,L"SHADERS",L"المظهر",L"シェーダー"),tdec.shader_count_pill,tdec_in.shader_count>0u},
 }};
 if(rtl)std::reverse(qitems.begin(),qitems.end());
 const int prof_y=stg_y+stg_h+5,prof_h=34,gap=6;
 const int pill_w=(inner_w-gap*4)/5;
 for(std::size_t p=0u;p<qitems.size();++p) {
  const auto& qi=qitems[p];
  const int px_card=inner_x+static_cast<int>(p)*(pill_w+gap);
  fill(dc,px_card,prof_y,pill_w,prof_h,qi.hi ? RGB(42,34,18) : RGB(18,46,62));
  outline(dc,px_card,prof_y,pill_w,prof_h,qi.hi ? gold : RGB(84,124,144),1);
  label(dc,qi.label,px_card+4,prof_y+2,pill_w-8,13,10,RGB(178,212,204),false,centered,true);
  label(dc,qi.value,px_card+4,prof_y+16,pill_w-8,16,11,qi.hi ? gold : paper,true,centered,true);
 }

 label(dc,classic_story_utf8_to_wide(shell.current_hint()),inner_x,by+bh-54,inner_w,18,12,RGB(185,212,196),false,aligned,true);
 draw_win32_contextual_legend_strip(
  dc,inner_x,by+bh-32,inner_w,24,ClassicContextualLegendContext::title,language,false,
  RGB(24,78,62),gold,true);
}
void step_classic_win32_tactics_tab(App& app,int physical_delta,bool is_cycle) {
 const auto next=app.extras.step_tactics_workspace_tab(physical_delta,app.classic_language,is_cycle);
 if(next==ClassicTacticsWorkspaceTab::formation) {
  app.tactics_ui.mode=ClassicTacticsSubMode::menu;
 } else if(next==ClassicTacticsWorkspaceTab::substitution) {
  sync_bench_slots_from_state(app,false);
  app.tactics_ui.mode=ClassicTacticsSubMode::bench_active;
 } else {
  app.tactics_ui.mode=ClassicTacticsSubMode::menu;
 }
 app.tactics_ui.feedback.clear();
 ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
}
void render_classic_duel_action_card(HDC dc,const App& app,const MatchRuntimeState& state,ClassicLanguage language,int pitch_left) {
 const auto duel=app.extras.duel_overlay().build_snapshot(state,language,app.mod_manager.name_overrides(language));
 if(!duel.active)return;
 const bool rebirth_fx=app.extras.difficulty().id!=agy::DifficultyProfileId::original;
 ClassicDuelClashOutcomeInput clash_in{};
 clash_in.active=rebirth_fx;
 clash_in.is_keeper_duel=duel.is_keeper_duel;
 clash_in.is_special_move=duel.is_special_move;
 clash_in.goal_celebration=duel.goal_celebration;
 clash_in.attacker_on_display_left=duel.display_left.is_attacker;
 clash_in.left_is_home=duel.display_left.is_home;
 clash_in.attacker_power=duel.display_left.is_attacker ? duel.display_left.power : duel.display_right.power;
 clash_in.defender_power=duel.display_left.is_attacker ? duel.display_right.power : duel.display_left.power;
 clash_in.left_power_pct=duel.left_power_pct;
 clash_in.stage_zero_based=app.extras.selected_campaign_stage();
 clash_in.sprite_pack=app.sprite_renderer ? &*app.sprite_renderer : nullptr;
 clash_in.language=language;
 const auto clash_view=build_classic_duel_clash_outcome_view(clash_in);

 const bool rtl=duel.right_to_left;
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT left_align=DT_TOP|reading|DT_LEFT;
 const UINT right_align=DT_TOP|reading|DT_RIGHT;
 const UINT centered=DT_TOP|DT_CENTER|reading;
 const int bx=pitch_left+26,by=pitch_y+14,bw=pitch_w-52,bh=clash_view.active ? 178 : 154;
 const COLORREF acc_col=RGB(clash_view.accent_color.r,clash_view.accent_color.g,clash_view.accent_color.b);
 const COLORREF border_col=(duel.goal_celebration || duel.is_special_move) ? gold : (clash_view.active ? acc_col : paper);
 fill(dc,bx,by,bw,bh,ink);
 outline(dc,bx,by,bw,bh,border_col,3);
 outline(dc,bx+4,by+4,bw-8,bh-8,duel.is_special_move ? away : RGB(76,120,140),1);
 if(clash_view.active) {
  const int ew=static_cast<int>(clash_view.active_edge_thickness_px);
  const int ex=clash_view.active_edge_on_right ? (bx+bw-3-ew) : (bx+3);
  fill(dc,ex,by+4,ew,std::max(8,bh-8),acc_col);
 }

 int top_y=by+8;
 if(duel.goal_celebration && !duel.goal_header.empty()) {
  fill(dc,bx+16,top_y,bw-32,22,RGB(128,42,32));
  outline(dc,bx+16,top_y,bw-32,22,gold,1);
  label(dc,duel.goal_header,bx+20,top_y+2,bw-40,18,14,gold,true,centered,true);
  top_y+=24;
 }

 constexpr int p_size=76;
 const int lx=bx+14;
 const int rx=bx+bw-14-p_size;
 fill(dc,lx-1,top_y+3,p_size+2,p_size+2,ink);
 fill(dc,rx-1,top_y+3,p_size+2,p_size+2,ink);
 render_classic_story_portrait_card(dc,app,duel.display_left.portrait,lx,top_y+4,p_size);
 render_classic_story_portrait_card(dc,app,duel.display_right.portrait,rx,top_y+4,p_size);
 if(clash_view.active) {
  const int role_y=top_y+4+p_size+3;
  auto draw_role=[&](int px,const std::wstring& rtxt) {
   fill(dc,px,role_y,p_size,16,RGB(20,46,64));
   outline(dc,px,role_y,p_size,16,RGB(92,152,180),1);
   label(dc,rtxt,px+2,role_y+1,p_size-4,14,10,paper,true,centered,true);
  };
  draw_role(lx,clash_view.left_role_badge);
  draw_role(rx,clash_view.right_role_badge);
 }

 const int mid_x=lx+p_size+12;
 const int mid_w=std::max(160,rx-mid_x-12);
 const int half_w=(mid_w-12)/2;

 // Action / Special Move banner badges
 if(duel.is_special_move && !duel.special_move_badge.empty()) {
  const int bw_a=half_w,bw_s=half_w;
  const int ax=rtl ? (mid_x+bw_s+12) : mid_x;
  const int sx=rtl ? mid_x : (mid_x+bw_a+12);
  fill(dc,ax,top_y+2,bw_a,24,RGB(28,62,82));
  outline(dc,ax,top_y+2,bw_a,24,gold,1);
  label(dc,duel.action_badge,ax+4,top_y+4,bw_a-8,20,13,paper,true,centered,true);
  fill(dc,sx,top_y+2,bw_s,24,RGB(118,38,34));
  outline(dc,sx,top_y+2,bw_s,24,gold,1);
  label(dc,duel.special_move_badge,sx+4,top_y+4,bw_s-8,20,13,gold,true,centered,true);
 } else {
  fill(dc,mid_x,top_y+2,mid_w,24,RGB(28,62,82));
  outline(dc,mid_x,top_y+2,mid_w,24,gold,1);
  label(dc,duel.action_badge,mid_x+6,top_y+4,mid_w-12,20,14,gold,true,centered,true);
 }

 // Player Names + Lv + Guts
 const int row_y=top_y+30;
 const COLORREF l_col=duel.display_left.is_home ? RGB(132,212,252) : RGB(255,164,152);
 const COLORREF r_col=duel.display_right.is_home ? RGB(132,212,252) : RGB(255,164,152);
 if(clash_view.active && half_w>=80) {
  draw_win32_kit_chip(dc,mid_x,row_y+4,9,5,12,clash_view.display_left_kit,RGB(214,226,236));
  draw_win32_kit_chip(dc,mid_x+mid_w-14,row_y+4,9,5,12,clash_view.display_right_kit,RGB(214,226,236));
  const int chev_x=mid_x+half_w-4;
  fill(dc,chev_x,row_y+2,20,16,RGB(22,46,66));
  outline(dc,chev_x,row_y+2,20,16,acc_col,1);
  label(dc,clash_view.direction_chevron,chev_x+1,row_y+3,18,14,11,acc_col,true,DT_TOP|DT_CENTER,true);
  label(dc,duel.display_left.name,mid_x+18,row_y,half_w-26,22,15,l_col,true,left_align,true);
  label(dc,duel.display_right.name,mid_x+half_w+20,row_y,half_w-38,22,15,r_col,true,right_align,true);
 } else {
  label(dc,duel.display_left.name,mid_x,row_y,half_w,22,15,l_col,true,left_align,true);
  label(dc,duel.display_right.name,mid_x+half_w+12,row_y,half_w,22,15,r_col,true,right_align,true);
 }

 const std::wstring l_stats=duel.display_left.lv_label+L"  \u00B7  "+duel.display_left.guts_label;
 const std::wstring r_stats=duel.display_right.lv_label+L"  \u00B7  "+duel.display_right.guts_label;
 label(dc,l_stats,mid_x,row_y+22,half_w,20,13,paper,false,left_align,true);
 label(dc,r_stats,mid_x+half_w+12,row_y+22,half_w,20,13,paper,false,right_align,true);

 // Live Guts / Power Clash Bar
 const int bar_y=clash_view.active ? (by+bh-64) : (by+bh-44);
 const int bar_h=12;
 fill(dc,mid_x,bar_y,mid_w,bar_h,RGB(24,44,58));
 const int l_w=(mid_w*static_cast<int>(duel.left_power_pct))/100;
 fill(dc,mid_x,bar_y,l_w,bar_h,duel.display_left.is_home ? home : away);
 fill(dc,mid_x+l_w,bar_y,mid_w-l_w,bar_h,duel.display_right.is_home ? home : away);
 outline(dc,mid_x,bar_y,mid_w,bar_h,gold,1);
 label(dc,duel.power_clash_label,mid_x,bar_y+13,mid_w,18,13,gold,true,centered,true);

 if(clash_view.active) {
  const int rib_y=by+bh-28;
  const int rib_h=20;
  const int pwr_w=std::clamp((mid_w*38)/100,72,std::max(72,mid_w-96));
  const int out_w=std::max(70,mid_w-pwr_w-8);
  const int pwr_x=rtl ? (mid_x+out_w+8) : mid_x;
  const int out_x=rtl ? mid_x : (mid_x+pwr_w+8);
  fill(dc,pwr_x,rib_y,pwr_w,rib_h,RGB(24,52,72));
  outline(dc,pwr_x,rib_y,pwr_w,rib_h,gold,1);
  label(dc,clash_view.move_power_pill,pwr_x+4,rib_y+2,std::max(16,pwr_w-8),rib_h-4,11,gold,true,centered,true);

  fill(dc,out_x,rib_y,out_w,rib_h,RGB(22,42,60));
  outline(dc,out_x,rib_y,out_w,rib_h,acc_col,1);
  fill(dc,rtl ? (out_x+out_w-4) : (out_x+2),rib_y+2,2,rib_h-4,acc_col);
  label(dc,clash_view.outcome_pill,out_x+6,rib_y+2,std::max(16,out_w-12),rib_h-4,11,acc_col,true,centered,true);
 }
}
void render_classic_duel_cutin_card(HDC dc,const App& app,ClassicLanguage language,int pitch_left) {
 const auto view=app.duel_cutin.build_view(language,app.mod_manager.name_overrides(language));
 if(!view.active)return;
 const bool rtl=view.right_to_left;
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT left_align=DT_TOP|reading|DT_LEFT;
 const UINT right_align=DT_TOP|reading|DT_RIGHT;
 const UINT centered=DT_TOP|DT_CENTER|reading;
 const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);

 const bool has_spec=view.is_special_move && !view.special_move_badge.empty();
 const bool has_tact=!view.tactical_badge.empty();
 const auto lay=compute_classic_duel_cutin_layout(
  pitch_left,pitch_y,pitch_w,pitch_h,rtl,has_spec,has_tact);
 const bool rebirth_fx=app.extras.difficulty().id!=agy::DifficultyProfileId::original;
 ClassicDuelClashOutcomeInput clash_in{};
 clash_in.active=rebirth_fx;
 clash_in.is_keeper_duel=view.is_keeper_beat || view.is_keeper_dive_freeze;
 clash_in.is_special_move=view.is_special_move;
 clash_in.goal_celebration=(view.beat_kind==ClassicDuelCutInBeatKind::goal_celebration || view.is_goal_flash);
 clash_in.is_keeper_outlet=(view.beat_kind==ClassicDuelCutInBeatKind::keeper_outlet);
 clash_in.is_stunned_keeper=(view.beat_kind==ClassicDuelCutInBeatKind::stunned_keeper);
 clash_in.attacker_on_display_left=view.attacker_on_display_left;
 clash_in.left_is_home=view.display_left.is_home;
 clash_in.attacker_power=view.attacker_on_display_left ? view.display_left.power : view.display_right.power;
 clash_in.defender_power=view.attacker_on_display_left ? view.display_right.power : view.display_left.power;
 clash_in.left_power_pct=view.left_power_pct;
 clash_in.stage_zero_based=app.extras.selected_campaign_stage();
 clash_in.beat_kind=view.beat_kind;
 clash_in.sprite_pack=app.sprite_renderer ? &*app.sprite_renderer : nullptr;
 clash_in.language=language;
 const auto clash_view=build_classic_duel_clash_outcome_view(clash_in);
 const COLORREF clash_acc=RGB(clash_view.accent_color.r,clash_view.accent_color.g,clash_view.accent_color.b);
 const int bx=lay.card.x,by=lay.card.y,bw=lay.card.w,bh=lay.card.h;

 COLORREF border_col=gold;
 COLORREF inner_col=RGB(76,120,140);
 COLORREF badge_bg=RGB(28,62,82);
 if(view.beat_kind==ClassicDuelCutInBeatKind::goal_celebration) {
  border_col=(view.streak_phase%2u==0u) ? gold : RGB(255,244,188);
  inner_col=RGB(196,58,48);
  badge_bg=RGB(128,38,32);
 } else if(view.beat_kind==ClassicDuelCutInBeatKind::stunned_keeper) {
  border_col=(view.streak_phase%2u==0u) ? RGB(255,220,118) : RGB(242,96,92);
  inner_col=RGB(168,54,54);
  badge_bg=RGB(116,32,38);
 } else if(view.beat_kind==ClassicDuelCutInBeatKind::ball_flight_streak ||
           view.beat_kind==ClassicDuelCutInBeatKind::shot_approach) {
  border_col=view.has_flame_trail ? RGB(255,186,74) : RGB(112,226,246);
  inner_col=view.has_flame_trail ? RGB(176,74,34) : RGB(46,126,158);
  badge_bg=view.has_flame_trail ? RGB(114,42,24) : RGB(18,68,94);
 } else if(view.beat_kind==ClassicDuelCutInBeatKind::keeper_duel ||
           view.beat_kind==ClassicDuelCutInBeatKind::keeper_outlet) {
  border_col=RGB(110,235,168);
  inner_col=RGB(42,126,96);
  badge_bg=RGB(20,76,58);
 } else if(view.is_special_move) {
  border_col=gold;
  inner_col=away;
  badge_bg=RGB(118,38,34);
 }
 if(view.hitstop_active) {
  border_col=RGB(255,252,232);
 }

 fill(dc,bx,by,bw,bh,ink);
 // Animated Classic speed-lines / flame-streak lines behind the cut-in showcase
 const COLORREF streak_col=view.has_flame_trail
  ? RGB(132,58,28)
  : (view.is_special_move ? RGB(92,42,46) : RGB(30,58,78));
 for(int i=0;i<7;++i) {
  const int sy=by+22+i*24;
  if(sy+3>=by+bh-6)break;
  const int sw=150+(i%3)*72;
  const int phase_px=static_cast<int>((view.streak_phase*42u+static_cast<unsigned>(i)*55u)%static_cast<unsigned>(std::max(120,bw-sw-20)));
  const int sx=rtl ? (bx+bw-10-sw-phase_px) : (bx+10+phase_px);
  fill(dc,sx,sy,sw,2,streak_col);
  if(view.has_flame_trail && (i%2==0)) {
   fill(dc,rtl ? (sx+sw-44) : sx,sy+2,44,1,RGB(244,148,54));
  }
 }
 fill(dc,lay.headline.x-4,lay.headline.y-1,lay.headline.w+8,lay.left_actor_stats.bottom()-lay.headline.y+2,ink);
 fill(dc,lay.power_line.x-4,lay.power_line.y,lay.power_line.w+8,lay.power_line.h,ink);
 // Animated goal-net ripple arcs along the goal-side edge during goal / save beats
 if(view.has_net_ripple) {
  const int net_w=46;
  const int net_x=rtl ? (bx+6) : (bx+bw-6-net_w);
  const int amp=view.choreo_clips.active
   ? static_cast<int>(view.choreo_clips.net_ripple_norm*6.0f)
   : 0;
  for(int r=0;r<6;++r) {
   const int ry=by+34+r*20;
   const int wave=((static_cast<int>(view.net_ripple_phase)+r)%4)*4+amp;
   const int arc_x=rtl ? (net_x+wave) : (net_x+net_w-26-wave);
   fill(dc,arc_x,ry,26,2,RGB(196,238,230));
   fill(dc,arc_x+6,ry+6,18,1,RGB(122,196,188));
  }
 }
 if(view.choreo_clips.active && view.choreo_clips.post_clang_active) {
  const int clang_px=bx+(rtl ? 12 : (bw-16))+static_cast<int>(view.choreo_clips.post_clang_disp_x);
  fill(dc,clang_px,by+28,4,std::max(14,bh-56),RGB(255,214,102));
 }

 outline(dc,bx,by,bw,bh,border_col,view.hitstop_active ? 4 : 3);
 outline(dc,bx+4,by+4,bw-8,bh-8,inner_col,1);
 if(clash_view.active) {
  const int ew=static_cast<int>(clash_view.active_edge_thickness_px);
  const int ex=clash_view.active_edge_on_right ? (bx+bw-3-ew) : (bx+3);
  fill(dc,ex,by+4,ew,std::max(8,bh-8),clash_acc);
 }

 fill(dc,lay.beat_badge.x,lay.beat_badge.y,lay.beat_badge.w,lay.beat_badge.h,badge_bg);
 outline(dc,lay.beat_badge.x,lay.beat_badge.y,lay.beat_badge.w,lay.beat_badge.h,border_col,1);
 label(dc,view.beat_badge,lay.beat_badge.x+4,lay.beat_badge.y+3,lay.beat_badge.w-8,lay.beat_badge.h-6,12,gold,true,centered,true);

 fill(dc,lay.script_tag.x,lay.script_tag.y,lay.script_tag.w,lay.script_tag.h,RGB(20,44,62));
 outline(dc,lay.script_tag.x,lay.script_tag.y,lay.script_tag.w,lay.script_tag.h,RGB(96,158,186),1);
 label(dc,view.script_tag,lay.script_tag.x+4,lay.script_tag.y+3,lay.script_tag.w-8,lay.script_tag.h-6,11,paper,true,centered,true);

 if(has_tact && lay.tactical_badge.valid()) {
  const COLORREF tact_bg=view.is_aerial_duel ? RGB(22,72,96) : RGB(24,78,56);
  const COLORREF tact_bd=view.is_aerial_duel ? RGB(112,226,246) : RGB(110,235,168);
  fill(dc,lay.tactical_badge.x,lay.tactical_badge.y,lay.tactical_badge.w,lay.tactical_badge.h,tact_bg);
  outline(dc,lay.tactical_badge.x,lay.tactical_badge.y,lay.tactical_badge.w,lay.tactical_badge.h,tact_bd,1);
  label(dc,view.tactical_badge,lay.tactical_badge.x+4,lay.tactical_badge.y+3,lay.tactical_badge.w-8,lay.tactical_badge.h-6,11,paper,true,centered,true);
 }

 if(has_spec && lay.special_badge.valid()) {
  fill(dc,lay.special_badge.x,lay.special_badge.y,lay.special_badge.w,lay.special_badge.h,RGB(118,38,34));
  outline(dc,lay.special_badge.x,lay.special_badge.y,lay.special_badge.w,lay.special_badge.h,gold,1);
  const int sp_bar_x=rtl ? (lay.special_badge.right()-4) : (lay.special_badge.x+2);
  fill(dc,sp_bar_x,lay.special_badge.y+2,2,std::max(4,lay.special_badge.h-4),RGB(255,214,102));
  label(dc,view.special_move_badge,lay.special_badge.x+6,lay.special_badge.y+3,std::max(12,lay.special_badge.w-12),lay.special_badge.h-6,12,gold,true,centered,true);
 }

 fill(dc,lay.speed_badge.x,lay.speed_badge.y,lay.speed_badge.w,lay.speed_badge.h,RGB(24,58,76));
 outline(dc,lay.speed_badge.x,lay.speed_badge.y,lay.speed_badge.w,lay.speed_badge.h,gold,1);
 label(dc,view.speed_badge,lay.speed_badge.x+4,lay.speed_badge.y+3,lay.speed_badge.w-8,lay.speed_badge.h-6,11,gold,true,centered,true);

 const auto ribbon=build_classic_duel_cutin_telemetry_ribbon_view(view,language);
 if(ribbon.keeper_goalpost_frame) {
  const auto& kr=ribbon.keeper_on_left ? lay.left_portrait : lay.right_portrait;
  const int post_x=ribbon.keeper_on_left ? (bx+5) : (bx+bw-9);
  const int post_y=std::max(by+24,kr.y-4);
  const int post_h=std::min(bh-36,kr.h+6);
  const int bar_w=12;
  const int bar_x=ribbon.keeper_on_left ? post_x : (post_x+3-bar_w);
  fill(dc,post_x,post_y,3,post_h,RGB(238,246,250));
  fill(dc,bar_x,post_y,bar_w,3,RGB(238,246,250));
  for(int r=0;r<5;++r) {
   const int ny=kr.y+4+r*14;
   if(ny>=kr.bottom())break;
   const int nx=ribbon.keeper_on_left ? (post_x+3) : (post_x-2);
   fill(dc,nx,ny,2,1,RGB(142,206,200));
  }
 }

 fill(dc,lay.left_portrait.x-1,lay.left_portrait.y-1,lay.left_portrait.w+2,lay.left_portrait.h+2,ink);
 fill(dc,lay.right_portrait.x-1,lay.right_portrait.y-1,lay.right_portrait.w+2,lay.right_portrait.h+2,ink);
 render_classic_story_portrait_card(dc,app,view.display_left.portrait,lay.left_portrait.x,lay.left_portrait.y,lay.left_portrait.w);
 render_classic_story_portrait_card(dc,app,view.display_right.portrait,lay.right_portrait.x,lay.right_portrait.y,lay.right_portrait.w);

 // Keeper dive freeze-frame accent brackets around keeper portrait
 if(view.is_keeper_dive_freeze) {
  const auto& krect=(!view.display_right.is_attacker) ? lay.right_portrait : lay.left_portrait;
  outline(dc,krect.x-2,krect.y-2,krect.w+4,krect.h+4,RGB(110,235,168),2);
  fill(dc,krect.x-4,krect.y+10,3,krect.h-20,gold);
  fill(dc,krect.right()+1,krect.y+10,3,krect.h-20,gold);
 }

 // Actor role badges right under each portrait
 if(!view.display_left.role_badge.empty()) {
  fill(dc,lay.left_portrait.x,lay.left_portrait.bottom()+3,lay.left_portrait.w,16,RGB(20,46,64));
  outline(dc,lay.left_portrait.x,lay.left_portrait.bottom()+3,lay.left_portrait.w,16,RGB(92,152,180),1);
  label(dc,view.display_left.role_badge,lay.left_portrait.x+2,lay.left_portrait.bottom()+4,lay.left_portrait.w-4,14,10,paper,true,centered,true);
 }
 if(!view.display_right.role_badge.empty()) {
  fill(dc,lay.right_portrait.x,lay.right_portrait.bottom()+3,lay.right_portrait.w,16,RGB(20,46,64));
  outline(dc,lay.right_portrait.x,lay.right_portrait.bottom()+3,lay.right_portrait.w,16,RGB(92,152,180),1);
  label(dc,view.display_right.role_badge,lay.right_portrait.x+2,lay.right_portrait.bottom()+4,lay.right_portrait.w-4,14,10,paper,true,centered,true);
 }

 label(dc,view.headline,lay.headline.x,lay.headline.y,lay.headline.w,lay.headline.h,15,gold,true,centered,true);

 const COLORREF l_col=view.display_left.is_home ? RGB(132,212,252) : RGB(255,164,152);
 const COLORREF r_col=view.display_right.is_home ? RGB(132,212,252) : RGB(255,164,152);
 if(clash_view.active && lay.left_actor_name.w>=80 && lay.right_actor_name.w>=80) {
  draw_win32_kit_chip(dc,lay.left_actor_name.x,lay.left_actor_name.y+3,9,5,12,clash_view.display_left_kit,RGB(214,226,236));
  draw_win32_kit_chip(dc,lay.right_actor_name.right()-14,lay.right_actor_name.y+3,9,5,12,clash_view.display_right_kit,RGB(214,226,236));
  const int chev_cx=lay.left_actor_name.right()+(lay.right_actor_name.x-lay.left_actor_name.right())/2;
  const int chev_x=chev_cx-10;
  const int chev_y=lay.left_actor_name.y+1;
  fill(dc,chev_x,chev_y,20,16,RGB(22,46,66));
  outline(dc,chev_x,chev_y,20,16,clash_acc,1);
  label(dc,clash_view.direction_chevron,chev_x+1,chev_y+1,18,14,11,clash_acc,true,DT_TOP|DT_CENTER,true);
  label(dc,view.display_left.name,lay.left_actor_name.x+18,lay.left_actor_name.y,lay.left_actor_name.w-28,lay.left_actor_name.h,14,l_col,true,left_align,true);
  label(dc,view.display_right.name,lay.right_actor_name.x+10,lay.right_actor_name.y,lay.right_actor_name.w-28,lay.right_actor_name.h,14,r_col,true,right_align,true);
 } else {
  label(dc,view.display_left.name,lay.left_actor_name.x,lay.left_actor_name.y,lay.left_actor_name.w,lay.left_actor_name.h,14,l_col,true,left_align,true);
  label(dc,view.display_right.name,lay.right_actor_name.x,lay.right_actor_name.y,lay.right_actor_name.w,lay.right_actor_name.h,14,r_col,true,right_align,true);
 }
 if(clash_view.active) {
  const int sub_y=lay.left_portrait.bottom()+22;
  if(sub_y+16<=lay.progress_bar.y-2) {
   const auto& atk_r=view.attacker_on_display_left ? lay.left_portrait : lay.right_portrait;
   const auto& def_r=view.attacker_on_display_left ? lay.right_portrait : lay.left_portrait;
   fill(dc,atk_r.x,sub_y,atk_r.w,16,RGB(24,52,72));
   outline(dc,atk_r.x,sub_y,atk_r.w,16,gold,1);
   label(dc,clash_view.move_power_pill,atk_r.x+2,sub_y+1,std::max(12,atk_r.w-4),14,10,gold,true,centered,true);
   fill(dc,def_r.x,sub_y,def_r.w,16,RGB(20,44,62));
   outline(dc,def_r.x,sub_y,def_r.w,16,clash_acc,1);
   label(dc,clash_view.clash_delta_tag,def_r.x+2,sub_y+1,std::max(12,def_r.w-4),14,10,clash_acc,true,centered,true);
  }
 }

 const std::wstring l_stats=view.display_left.lv_label+L"  \u00B7  "+view.display_left.guts_label;
 const std::wstring r_stats=view.display_right.lv_label+L"  \u00B7  "+view.display_right.guts_label;
 label(dc,l_stats,lay.left_actor_stats.x,lay.left_actor_stats.y,lay.left_actor_stats.w,lay.left_actor_stats.h,12,paper,false,left_align,true);
 label(dc,r_stats,lay.right_actor_stats.x,lay.right_actor_stats.y,lay.right_actor_stats.w,lay.right_actor_stats.h,12,paper,false,right_align,true);

 const int mid_x=lay.primary_bar.x,mid_w=lay.primary_bar.w;
 const int lane_y=lay.primary_bar.y,lane_h=lay.primary_bar.h;
 fill(dc,mid_x,lane_y,mid_w,lane_h,RGB(20,40,56));
 if(view.is_ball_flight_beat) {
  const int travel=std::max(24,mid_w-24);
  const int raw_pos=(travel*static_cast<int>(view.progress_pct))/100;
  const int ball_x=rtl ? (mid_x+mid_w-12-raw_pos) : (mid_x+12+raw_pos);
  const int max_tail=view.has_flame_trail ? 86 : 56;
  const int trail_x=rtl ? ball_x : std::max(mid_x+2,ball_x-max_tail);
  const int trail_w=std::min(max_tail,rtl ? (mid_x+mid_w-2-ball_x) : (ball_x-trail_x));
  if(trail_w>0) {
   if(view.has_flame_trail) {
    fill(dc,trail_x,lane_y+1,trail_w,lane_h-2,RGB(222,74,34));
    fill(dc,rtl ? ball_x : std::max(trail_x,ball_x-(trail_w*2)/3),lane_y+3,(trail_w*2)/3,lane_h-6,RGB(255,182,58));
   } else {
    fill(dc,trail_x,lane_y+3,trail_w,6,RGB(112,226,246));
   }
  }
  outline(dc,mid_x,lane_y,mid_w,lane_h,border_col,1);
  disc(dc,ball_x,lane_y+lane_h/2,6,ink);
  disc(dc,ball_x,lane_y+lane_h/2,4,view.has_flame_trail ? RGB(255,238,162) : paper);
 } else {
  const int l_w=(mid_w*static_cast<int>(view.left_power_pct))/100;
  fill(dc,mid_x,lane_y,l_w,lane_h,view.display_left.is_home ? home : away);
  fill(dc,mid_x+l_w,lane_y,mid_w-l_w,lane_h,view.display_right.is_home ? home : away);
  outline(dc,mid_x,lane_y,mid_w,lane_h,gold,1);
  if(view.hitstop_active) {
   const int clash_x=mid_x+l_w;
   fill(dc,clash_x-2,lane_y-3,4,lane_h+6,RGB(255,252,220));
   fill(dc,clash_x-8,lane_y+lane_h/2-1,16,2,gold);
  }
 }

 // Stamina & Guts Clash Comparison Meter
 fill(dc,lay.guts_bar.x,lay.guts_bar.y,lay.guts_bar.w,lay.guts_bar.h,RGB(18,34,48));
 const int gl_w=(lay.guts_bar.w*static_cast<int>(view.left_guts_pct))/100;
 fill(dc,lay.guts_bar.x,lay.guts_bar.y,gl_w,lay.guts_bar.h,RGB(54,196,136));
 fill(dc,lay.guts_bar.x+gl_w,lay.guts_bar.y,lay.guts_bar.w-gl_w,lay.guts_bar.h,RGB(224,148,54));
 fill(dc,lay.guts_bar.x+gl_w-1,lay.guts_bar.y,2,lay.guts_bar.h,paper);
 outline(dc,lay.guts_bar.x,lay.guts_bar.y,lay.guts_bar.w,lay.guts_bar.h,RGB(88,144,166),1);

 const std::wstring clash_summary=view.impact_callout.empty()
  ? (view.power_line+L"  \u00B7  "+view.guts_clash_line)
  : (view.power_line+L"  \u00B7  "+view.impact_callout);
 label(dc,clash_summary,lay.power_line.x,lay.power_line.y,lay.power_line.w,lay.power_line.h,12,gold,true,centered,true);

 if(ribbon.visible && lay.telemetry_ribbon.valid() && lay.outcome_pill.valid() && lay.stamina_strip.valid()) {
  COLORREF out_bg=RGB(20,60,84);
  COLORREF out_bd=RGB(112,226,246);
  COLORREF out_acc=RGB(112,226,246);
  COLORREF out_fg=paper;
  switch(ribbon.outcome_kind) {
  case ClassicDuelCutInOutcomeKind::keeper_catch:
   out_bg=RGB(18,74,56);
   out_bd=RGB(110,235,168);
   out_acc=RGB(110,235,168);
   out_fg=RGB(214,255,232);
   break;
  case ClassicDuelCutInOutcomeKind::keeper_punch:
   out_bg=RGB(84,60,20);
   out_bd=gold;
   out_acc=RGB(255,218,110);
   out_fg=gold;
   break;
  case ClassicDuelCutInOutcomeKind::keeper_parry:
   out_bg=RGB(104,40,32);
   out_bd=RGB(255,186,86);
   out_acc=RGB(255,186,86);
   out_fg=RGB(255,228,178);
   break;
  case ClassicDuelCutInOutcomeKind::special_charge:
   out_bg=RGB(110,34,30);
   out_bd=gold;
   out_acc=RGB(255,182,58);
   out_fg=gold;
   break;
  case ClassicDuelCutInOutcomeKind::goal:
   out_bg=RGB(126,38,30);
   out_bd=gold;
   out_acc=RGB(255,244,188);
   out_fg=gold;
   break;
  case ClassicDuelCutInOutcomeKind::breakthrough:
  case ClassicDuelCutInOutcomeKind::ball_flight:
  case ClassicDuelCutInOutcomeKind::none:
  default:
   break;
  }
  const auto& op=lay.outcome_pill;
  fill(dc,op.x,op.y,op.w,op.h,out_bg);
  outline(dc,op.x,op.y,op.w,op.h,out_bd,1);
  const int acc_x=rtl ? (op.right()-4) : (op.x+2);
  fill(dc,acc_x,op.y+2,2,std::max(4,op.h-4),out_acc);
  label(dc,ribbon.outcome_badge,op.x+5,op.y+1,std::max(12,op.w-10),std::max(8,op.h-2),11,out_fg,true,centered,true);

  const auto& ss=lay.stamina_strip;
  fill(dc,ss.x,ss.y,ss.w,ss.h,RGB(18,34,48));
  const int split_w=(std::max(4,ss.w-2)*static_cast<int>(view.left_guts_pct))/100;
  fill(dc,ss.x+1,ss.bottom()-3,split_w,2,RGB(54,196,136));
  fill(dc,ss.x+1+split_w,ss.bottom()-3,std::max(0,ss.w-2-split_w),2,RGB(224,148,54));
  outline(dc,ss.x,ss.y,ss.w,ss.h,RGB(88,144,166),1);
  label(dc,ribbon.stamina_comparison_label,ss.x+4,ss.y+1,std::max(12,ss.w-8),std::max(8,ss.h-4),10,paper,true,centered,true);
 }

 fill(dc,lay.progress_bar.x,lay.progress_bar.y,lay.progress_bar.w,lay.progress_bar.h,RGB(18,36,50));
 const int fill_w=(lay.progress_bar.w*static_cast<int>(view.progress_pct))/100;
 const int fill_x=rtl ? (lay.progress_bar.x+lay.progress_bar.w-fill_w) : lay.progress_bar.x;
 if(fill_w>0)fill(dc,fill_x,lay.progress_bar.y,fill_w,lay.progress_bar.h,border_col);
 outline(dc,lay.progress_bar.x,lay.progress_bar.y,lay.progress_bar.w,lay.progress_bar.h,RGB(78,120,144),1);
 label(dc,view.controls_hint,lay.controls_hint.x,lay.controls_hint.y,lay.controls_hint.w,lay.controls_hint.h,11,RGB(187,212,198),false,aligned,true);
}
void render_classic_campaign_intro_overlay(HDC dc,const App& app,ClassicLanguage language,int pitch_left) {
 const auto intro=app.extras.campaign_loop().build_intro_view(language,app.extras.difficulty().id);
 if(!intro.active)return;
 const bool rtl=intro.right_to_left;
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT centered=DT_TOP|DT_CENTER|reading;
 const int bx=pitch_left+36,by=pitch_y+24,bw=pitch_w-72,bh=pitch_h-48;
 fill(dc,bx,by,bw,bh,ink);
 outline(dc,bx,by,bw,bh,gold,3);
 outline(dc,bx+4,by+4,bw-8,bh-8,paper,1);

 const auto intro_sb=app.extras.build_campaign_stage_badge(app.state,app.classic_flow,language);
 constexpr int intro_sb_w=160;
 const int intro_sb_x=rtl ? (bx+20) : (bx+bw-20-intro_sb_w);
 fill(dc,intro_sb_x,by+15,intro_sb_w,24,RGB(22,74,56));
 outline(dc,intro_sb_x,by+15,intro_sb_w,24,gold,1);
 label(dc,intro_sb.badge_text,intro_sb_x+4,by+18,intro_sb_w-8,18,11,RGB(196,255,214),true,centered,true);
 label(dc,intro.header,bx+20+intro_sb_w+8,by+14,std::max(180,bw-40-(intro_sb_w+8)*2),30,22,gold,true,centered,true);
 fill(dc,bx+24,by+48,bw-48,1,RGB(80,104,116));

 const auto idecor=build_classic_rival_intro_decor_view(
  intro.stage_zero_based,app.sprite_renderer,language);
 constexpr int p_size=96;
 const auto& left_slot=rtl ? intro.rival_portrait : intro.hero_portrait;
 const auto& right_slot=rtl ? intro.hero_portrait : intro.rival_portrait;
 render_classic_story_portrait_card(dc,app,left_slot,bx+24,by+62,p_size);
 render_classic_story_portrait_card(dc,app,right_slot,bx+bw-24-p_size,by+62,p_size);
 const auto draw_intro_kit=[&](int kx,int ky,int kw,const ClassicTeamKit& kit) {
  fill(dc,kx,ky,kw,14,RGB(kit.jersey_primary.r,kit.jersey_primary.g,kit.jersey_primary.b));
  fill(dc,kx+kw/3,ky+1,std::max(6,kw/3),12,RGB(kit.jersey_secondary.r,kit.jersey_secondary.g,kit.jersey_secondary.b));
  outline(dc,kx,ky,kw,14,paper,1);
 };
 draw_intro_kit(bx+24,by+162,p_size,rtl ? idecor.rival_kit : idecor.home_kit);
 draw_intro_kit(bx+bw-24-p_size,by+162,p_size,rtl ? idecor.home_kit : idecor.rival_kit);

 const int cx=bx+24+p_size+16;
 const int cw=std::max(200,bw-48-(p_size+16)*2);
 label(dc,intro.stage_cup_line,cx,by+58,cw,24,18,gold,true,centered,true);
 label(dc,intro.rival_line,cx,by+86,cw,24,18,paper,true,centered,true);
 label(dc,intro.difficulty_line,cx,by+114,cw,18,14,RGB(168,232,184),true,centered,true);
 if(!intro.difficulty_effect_hint.empty()) {
  fill(dc,cx+12,by+135,cw-24,20,RGB(20,56,48));
  outline(dc,cx+12,by+135,cw-24,20,RGB(88,196,144),1);
  label(dc,intro.difficulty_effect_hint,cx+18,by+137,cw-36,16,11,RGB(206,248,220),false,centered,true);
 }
 label(dc,intro.record_line,cx,by+159,cw,18,13,RGB(187,212,198),false,centered,true);
 fill(dc,cx+8,by+180,cw-16,22,RGB(58,28,44));
 outline(dc,cx+8,by+180,cw-16,22,gold,1);
 label(dc,idecor.special_move_badge,cx+14,by+182,cw-28,18,12,RGB(255,226,154),true,centered,true);
 label(dc,idecor.tactical_hint,bx+24,by+206,bw-48,18,12,RGB(168,226,240),false,centered,true);

 if(!intro.password_line.empty()) {
  fill(dc,bx+28,by+228,bw-56,30,RGB(22,48,64));
  outline(dc,bx+28,by+228,bw-56,30,gold,1);
  label(dc,intro.password_line,bx+36,by+233,bw-72,20,14,gold,true,centered,true);
 }
 {
  const auto stepper=app.extras.build_campaign_cup_stepper(intro.stage_zero_based,false,language);
  const int step_y=by+268,step_h=50,step_bx=bx+28,step_bw=bw-56;
  constexpr int step_gap=10;
  const int node_w=(step_bw-step_gap*4)/5;
  fill(dc,step_bx,step_y+step_h/2-1,step_bw,2,RGB(72,96,112));
  for(std::size_t col=0;col<5u;++col) {
   const auto& st=stepper.steps[col];
   const int nx=step_bx+static_cast<int>(col)*(node_w+step_gap);
   const COLORREF bg=st.active ? RGB(58,52,24) : (st.completed ? RGB(20,66,52) : RGB(20,40,54));
   const COLORREF bd=st.active ? gold : (st.completed ? RGB(96,214,152) : RGB(72,96,112));
   const COLORREF fg=st.active ? gold : (st.completed ? RGB(178,242,204) : RGB(150,174,186));
   fill(dc,nx,step_y,node_w,step_h,bg);
   outline(dc,nx,step_y,node_w,step_h,bd,st.active ? 2 : 1);
   const auto num_str=classic_ltr_num(static_cast<unsigned>(st.cup_index)+1u,rtl);
   label(dc,num_str,nx+6,step_y+5,node_w-12,16,12,bd,true,centered,true);
   if(st.completed) {
    const int ck_x=rtl ? (nx+8) : (nx+node_w-16);
    const int ck_y=step_y+7;
    const auto pen=CreatePen(PS_SOLID,2,RGB(140,242,186));
    const auto old_pen=SelectObject(dc,pen);
    MoveToEx(dc,ck_x,ck_y+4,nullptr);
    LineTo(dc,ck_x+3,ck_y+7);
    LineTo(dc,ck_x+8,ck_y+1);
    SelectObject(dc,old_pen);
    DeleteObject(pen);
   }
   label(dc,st.label,nx+6,step_y+23,node_w-12,22,13,fg,st.active || st.completed,centered,true);
  }
 }
 {
  const auto sdec=build_classic_story_intermission_decor_view(
   intro.stage_zero_based,app.sprite_renderer,true,language);
  constexpr int act_gap=8;
  const int act_y=by+bh-34,act_h=24;
  const int act_w=(bw-40-act_gap*3)/4;
  for(std::size_t col=0u;col<4u;++col) {
   const auto& act=sdec.intro_actions[col];
   const int ax=bx+20+static_cast<int>(col)*(act_w+act_gap);
   const COLORREF abg=act.primary ? RGB(28,82,62) : RGB(20,42,58);
   const COLORREF abd=act.primary ? gold : RGB(76,112,132);
   const COLORREF afg=act.primary ? RGB(255,244,196) : RGB(214,232,226);
   fill(dc,ax,act_y,act_w,act_h,abg);
   outline(dc,ax,act_y,act_w,act_h,abd,1);
   if(act.primary) {
    fill(dc,rtl ? (ax+act_w-4) : (ax+1),act_y+2,3,act_h-4,RGB(255,208,84));
   }
   constexpr int ktag_w=46;
   const int kx=rtl ? (ax+5) : (ax+act_w-5-ktag_w);
   fill(dc,kx,act_y+3,ktag_w,act_h-6,RGB(16,32,44));
   outline(dc,kx,act_y+3,ktag_w,act_h-6,act.primary ? gold : RGB(82,118,136),1);
   label(dc,act.key_tag,kx+2,act_y+4,ktag_w-4,act_h-8,10,act.primary ? gold : paper,true,centered,true);
   const int lx=rtl ? (kx+ktag_w+5) : (ax+8);
   const int lw=act_w-ktag_w-16;
   label(dc,act.label,lx,act_y+2,lw,act_h-4,11,afg,act.primary,centered,true);
  }
 }
}
void render_classic_settings_card_overlay(HDC dc,const App& app,ClassicLanguage language,int pitch_left) {
 const auto& scard=app.extras.settings_card();
 const auto sdecor=build_classic_settings_controls_decor_view(
  app.audio_mixer,app.extras.shader_label(language),
  app.extras.difficulty_badge(language),!app.foundation.original_rules_locked(),language);
 const bool rtl=is_classic_rtl(language);
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
 const UINT centered=DT_TOP|DT_CENTER|reading;
 const int bx=pitch_left+26,by=pitch_y+12,bw=pitch_w-52,bh=pitch_h-24;
 fill(dc,bx,by,bw,bh,ink);
 outline(dc,bx,by,bw,bh,gold,3);
 outline(dc,bx+4,by+4,bw-8,bh-8,paper,1);
 fill(dc,sdecor.active_edge_on_right ? (bx+bw-6) : (bx+3),by+4,3,std::max(8,bh-8),gold);
 if(app.settings_page==1u) {
  {
   constexpr int pg_w=120,lp_w=96;
   const int pg_x=rtl ? (bx+bw-18-pg_w) : (bx+18);
   const int lp_x=rtl ? (bx+18) : (bx+bw-18-lp_w);
   const int ttl_x=bx+18+pg_w+8;
   const int ttl_w=std::max(120,bw-36-pg_w-lp_w-16);
   fill(dc,pg_x,by+9,pg_w,22,RGB(22,74,56));
   outline(dc,pg_x,by+9,pg_w,22,gold,1);
   label(dc,classic_pick(language,L"2/2 CT2 & ROM",L"2/2 \u0631\u0633\u0648\u0645 \u0648ROM",L"2/2 CT2\u753B\u50CF"),
         pg_x+4,by+11,pg_w-8,18,11,gold,true,centered,true);
   label(dc,classic_pick(language,
          L"CT2 GRAPHICS, TEXTURE PACK & .NES ROM",
          L"\u0631\u0633\u0648\u0645 CT2 \u0648\u062D\u0632\u0645\u0629 \u0627\u0644\u0623\u0646\u0633\u062C\u0629 \u0648\u0645\u0644\u0641 .NES",
          L"CT2\u753B\u50CF\u30FB\u30C6\u30AF\u30B9\u30C1\u30E3\u30FB.NES ROM"),
         ttl_x,by+8,ttl_w,26,15,gold,true,centered,true);
   fill(dc,lp_x,by+9,lp_w,22,RGB(22,52,72));
   outline(dc,lp_x,by+9,lp_w,22,RGB(96,178,214),1);
   label(dc,sdecor.language_pill,lp_x+4,by+11,lp_w-8,18,11,RGB(188,234,252),true,centered,true);
  }
  fill(dc,bx+22,by+40,bw-44,1,RGB(80,104,116));
  const int row_h=44,val_w=320;
  std::wstring val;
  for(std::size_t idx=0u;idx<4u;++idx) {
   const int ry=by+52+static_cast<int>(idx)*row_h;
   const bool sel=(app.settings_gfx_cursor==idx);
   fill(dc,bx+22,ry+1,bw-44,row_h-5,sel ? RGB(36,74,94) : RGB(22,48,64));
   if(sel) {
    outline(dc,bx+22,ry+1,bw-44,row_h-5,gold,1);
    fill(dc,rtl ? (bx+bw-25) : (bx+23),ry+2,2,row_h-7,gold);
   }
   const int vx=rtl ? (bx+28) : (bx+bw-28-val_w);
   const int lx=rtl ? (vx+val_w+12) : (bx+30);
   const int lw=bw-60-val_w-12;
   std::wstring_view rlbl;
   val.clear();
   if(idx==0u) {
    rlbl=classic_pick(language,L"Default Live View (F8)",L"\u0627\u0644\u0639\u0631\u0636 \u0627\u0644\u0627\u0641\u062A\u0631\u0627\u0636\u064A (F8)",L"\u8D77\u52D5\u6642\u306E\u8868\u793A (F8)");
    val=classic_pick(language,
     app.user_config.ct2_split_view_default ? L"CT2 Split View" : L"Top-Down Pitch",
     app.user_config.ct2_split_view_default ? L"\u0639\u0631\u0636 CT2 \u0627\u0644\u0645\u0642\u0633\u0651\u0645" : L"\u0627\u0644\u0645\u0644\u0639\u0628 \u0627\u0644\u0639\u0644\u0648\u064A",
     app.user_config.ct2_split_view_default ? L"CT2\u5206\u5272\u8868\u793A" : L"\u4FEF\u77B0\u30D4\u30C3\u30C1");
   } else if(idx==1u) {
    rlbl=classic_pick(language,L"Local Texture Pack",L"\u062D\u0632\u0645\u0629 \u0627\u0644\u0631\u0633\u0648\u0645 \u0627\u0644\u0645\u062D\u0644\u064A\u0629",L"\u30C6\u30AF\u30B9\u30C1\u30E3\u30D1\u30C3\u30AF");
    if(app.user_config.texture_pack_path && !app.user_config.texture_pack_path->empty()) {
     val=win32_wide_from_utf8(compact_ct2_display_path(*app.user_config.texture_pack_path,30u));
    } else if(app.local_graphics_sources.has_texture_pack()) {
     val=L"AUTO: ";
     val+=win32_wide_from_utf8(compact_ct2_display_path(win32_utf8_from_path(app.local_graphics_sources.texture_pack_dir.filename()),30u));
    } else {
     val=classic_pick(language,L"None (Crisp Built-In)",L"\u0644\u0627 \u064A\u0648\u062C\u062F (\u0631\u0633\u0648\u0645 \u0645\u062F\u0645\u062C\u0629)",L"\u306A\u3057 (\u5185\u8535\u753B\u50CF)");
    }
   } else if(idx==2u) {
    rlbl=classic_pick(language,L"Local .NES / CHR ROM",L"\u0645\u0644\u0641 .NES / CHR \u0627\u0644\u0645\u062D\u0644\u064A",L"\u30ED\u30FC\u30AB\u30EB .NES / CHR ROM");
    if(app.user_config.chr_rom_path && !app.user_config.chr_rom_path->empty()) {
     val=win32_wide_from_utf8(compact_ct2_display_path(*app.user_config.chr_rom_path,30u));
    } else if(app.local_graphics_sources.has_chr_rom()) {
     val=L"AUTO: ";
     val+=win32_wide_from_utf8(compact_ct2_display_path(win32_utf8_from_path(app.local_graphics_sources.chr_rom_path.filename()),30u));
    } else {
     val=classic_pick(language,L"None (Zero-ROM Safe)",L"\u0628\u062F\u0648\u0646 ROM (\u0648\u0636\u0639 \u0622\u0645\u0646)",L"\u306A\u3057 (ROM\u4E0D\u8981)");
    }
   } else {
    rlbl=classic_pick(language,L"Reset Graphics & View",L"\u0625\u0639\u0627\u062F\u0629 \u0636\u0628\u0637 \u0627\u0644\u0631\u0633\u0648\u0645 \u0648\u0627\u0644\u0639\u0631\u0636",L"\u753B\u50CF\u8A2D\u5B9A\u3092\u81EA\u52D5\u306B\u623B\u3059");
    val=classic_pick(language,L"Auto-Discover",L"\u0627\u0643\u062A\u0634\u0627\u0641 \u062A\u0644\u0642\u0627\u0626\u064A",L"\u81EA\u52D5\u691C\u51FA\u3078");
   }
   label(dc,classic_menu_item_text(rlbl,sel,language),lx,ry+9,lw,row_h-18,14,sel ? gold : paper,sel,aligned,true);
   fill(dc,vx,ry+5,val_w,row_h-12,sel ? RGB(24,52,70) : RGB(18,40,56));
   outline(dc,vx,ry+5,val_w,row_h-12,sel ? gold : RGB(110,196,164),sel ? 2 : 1);
   label(dc,val,vx+6,ry+8,val_w-12,row_h-18,12,sel ? gold : RGB(220,248,232),true,centered,true);
  }
  const int info_y=by+238,info_h=126;
  fill(dc,bx+22,info_y,bw-44,info_h,RGB(16,38,52));
  outline(dc,bx+22,info_y,bw-44,info_h,RGB(96,178,214),1);
  val.assign(classic_pick(language,L"Config: ",L"\u0645\u0644\u0641 \u0627\u0644\u0625\u0639\u062F\u0627\u062F: ",L"\u8A2D\u5B9A: "));
  val+=app.user_config_path.empty() ? std::wstring(L"classic_user_config.json") : win32_wide_from_utf8(win32_utf8_from_path(app.user_config_path));
  label(dc,val,bx+32,info_y+10,bw-64,22,12,RGB(188,228,242),false,aligned,true);
  val.assign(classic_pick(language,L"Active Pack: ",L"\u0627\u0644\u062D\u0632\u0645\u0629 \u0627\u0644\u0646\u0634\u0637\u0629: ",L"\u6709\u52B9\u30D1\u30C3\u30AF: "));
  val+=app.local_graphics_sources.has_texture_pack() ? win32_wide_from_utf8(win32_utf8_from_path(app.local_graphics_sources.texture_pack_dir)) : std::wstring(L"-");
  label(dc,val,bx+32,info_y+36,bw-64,22,12,RGB(188,248,216),false,aligned,true);
  val.assign(classic_pick(language,L"Active ROM: ",L"\u0627\u0644\u0631\u0648\u0645 \u0627\u0644\u0646\u0634\u0637: ",L"\u6709\u52B9ROM: "));
  val+=app.local_graphics_sources.has_chr_rom() ? win32_wide_from_utf8(win32_utf8_from_path(app.local_graphics_sources.chr_rom_path)) : std::wstring(L"-");
  label(dc,val,bx+32,info_y+62,bw-64,22,12,RGB(232,226,184),false,aligned,true);
  val.assign(classic_pick(language,L"Loaded Sprites: ",L"\u0627\u0644\u0631\u0633\u0648\u0645 \u0627\u0644\u0645\u062D\u0645\u0651\u0644\u0629: ",L"\u8AAD\u8FBC\u30B9\u30D7\u30E9\u30A4\u30C8: "));
  val+=std::to_wstring(app.sprite_renderer ? app.sprite_renderer->external_sprite_count() : 0u);
  val+=classic_pick(language,L"   |   CHR Tiles: ",L"   |   \u0628\u0644\u0627\u0637\u0627\u062A CHR: ",L"   |   CHR\u30BF\u30A4\u30EB: ");
  val+=std::to_wstring(app.sprite_renderer ? app.sprite_renderer->chr_tile_count() : 0u);
  label(dc,val,bx+32,info_y+90,bw-64,24,13,gold,true,centered,true);
  if(!scard.status_message().empty()) {
   label(dc,scard.status_message(),bx+20,by+bh-60,bw-40,20,12,RGB(168,232,184),true,centered,true);
  }
  {
   const int fy=by+bh-34,fh=24,fx=bx+22,fw=bw-44;
   constexpr int fgap=8;
   const int fpw=(fw-fgap*3)/4;
   const std::wstring_view ftexts[4]={
    classic_pick(language,L"Tab: 1/2 Audio",L"Tab: 1/2 \u0627\u0644\u0635\u0648\u062A",L"Tab: 1/2 \u97F3\u58F0"),
    classic_pick(language,L"Enter: Pick/Edit",L"Enter: \u0627\u062E\u062A\u064A\u0627\u0631",L"Enter: \u9078\u629E"),
    classic_pick(language,L"Del: Clear",L"Del: \u0645\u0633\u062D",L"Del: \u30AF\u30EA\u30A2"),
    classic_pick(language,L"Esc: Back",L"Esc: \u0631\u062C\u0648\u0639",L"Esc: \u623B\u308B")
   };
   for(std::size_t col=0u;col<4u;++col) {
    const int px_f=fx+static_cast<int>(col)*(fpw+fgap);
    const bool hi=(col==1u);
    fill(dc,px_f,fy,fpw,fh,hi ? RGB(22,74,56) : RGB(22,46,64));
    outline(dc,px_f,fy,fpw,fh,hi ? gold : RGB(82,126,150),1);
    label(dc,ftexts[col],px_f+4,fy+3,fpw-8,fh-6,11,hi ? gold : paper,true,centered,true);
   }
  }
  return;
 }
 {
  constexpr int as_w=120,lp_w=96;
  const int as_x=rtl ? (bx+bw-18-as_w) : (bx+18);
  const int lp_x=rtl ? (bx+18) : (bx+bw-18-lp_w);
  const int ttl_x=bx+18+as_w+8;
  const int ttl_w=std::max(120,bw-36-as_w-lp_w-16);
  fill(dc,as_x,by+9,as_w,22,sdecor.is_wav_pack ? RGB(48,36,84) : RGB(20,56,74));
  outline(dc,as_x,by+9,as_w,22,sdecor.is_wav_pack ? RGB(186,154,242) : RGB(96,214,152),1);
  label(dc,sdecor.audio_source_pill,as_x+4,by+11,as_w-8,18,11,gold,true,centered,true);
  label(dc,scard.title_text(language),ttl_x,by+8,ttl_w,26,18,gold,true,centered,true);
  fill(dc,lp_x,by+9,lp_w,22,RGB(22,52,72));
  outline(dc,lp_x,by+9,lp_w,22,RGB(96,178,214),1);
  label(dc,sdecor.language_pill,lp_x+4,by+11,lp_w-8,18,11,RGB(188,234,252),true,centered,true);
 }
 fill(dc,bx+22,by+40,bw-44,1,RGB(80,104,116));
 const auto rows=scard.build_rows(app.extras,app.audio_mixer,language);
 const auto mdecor=build_classic_audio_settings_mixer_decor(app.audio_mixer,app.host_audio,language);
 const int row_h=30,val_w=228;
 for(std::size_t idx=0;idx<rows.size() && idx<ClassicSettingsOverlay::kRowCount;++idx) {
  const int ry=by+44+static_cast<int>(idx)*row_h;
  const bool sel=rows[idx].selected;
  fill(dc,bx+22,ry+1,bw-44,row_h-3,sel ? RGB(36,74,94) : RGB(22,48,64));
  if(sel) {
   outline(dc,bx+22,ry+1,bw-44,row_h-3,gold,1);
   fill(dc,rtl ? (bx+bw-25) : (bx+23),ry+2,2,row_h-5,gold);
  }
  const int vx=rtl ? (bx+28) : (bx+bw-28-val_w);
  const int lx=rtl ? (vx+val_w+12) : (bx+30);
  const int lw=bw-60-val_w-12;
  const auto ltxt=classic_menu_item_text(rows[idx].label,sel,language);
  label(dc,ltxt,lx,ry+4,lw,row_h-8,14,sel ? gold : paper,sel,aligned,true);
  const bool is_mute_row=(idx==2u);
  const COLORREF box_bg=(is_mute_row && mdecor.muted) ? RGB(88,28,34) : (sel ? RGB(24,52,70) : RGB(18,40,56));
  const COLORREF box_bd=(is_mute_row && mdecor.muted) ? RGB(240,120,112) : (sel ? gold : RGB(110,196,164));
  fill(dc,vx,ry+2,val_w,row_h-6,box_bg);
  if(idx==0u || idx==1u) {
   const int pct=static_cast<int>(idx==0u ? mdecor.bgm_pct : mdecor.sfx_pct);
   const int inner_w=val_w-4;
   const int fill_w=(inner_w*pct)/100;
   if(fill_w>0) {
    const int fx=rtl ? (vx+2+inner_w-fill_w) : (vx+2);
    const COLORREF bar_col=mdecor.muted ? RGB(90,104,116) : (idx==0u ? RGB(38,142,102) : RGB(48,136,168));
    fill(dc,fx,ry+3,fill_w,row_h-8,bar_col);
    const int thumb_x=rtl ? fx : std::min(vx+val_w-4,fx+fill_w-2);
    fill(dc,thumb_x,ry+3,2,row_h-8,sel ? gold : RGB(202,248,224));
   }
  }
  outline(dc,vx,ry+2,val_w,row_h-6,box_bd,sel ? 2 : 1);
  const std::wstring& row_val=(idx==0u) ? sdecor.bgm_pct_badge
   : (idx==1u ? sdecor.sfx_pct_badge : rows[idx].value);
  label(dc,row_val,vx+6,ry+4,val_w-12,row_h-8,13,
        (is_mute_row && mdecor.muted) ? RGB(255,214,208) : (sel ? gold : RGB(220,248,232)),true,centered,true);
 }
 {
  const auto apill=app.extras.build_audio_status_pill(app.audio_mixer,language);
  const int badge_y=by+292;
  fill(dc,bx+22,badge_y,bw-44,24,apill.muted ? RGB(92,28,32) : RGB(22,52,66));
  outline(dc,bx+22,badge_y,bw-44,24,apill.muted ? gold : RGB(96,214,152),1);
  label(dc,apill.settings_mix_summary,bx+28,badge_y+3,bw-56,18,12,apill.muted ? gold : RGB(185,240,214),true,centered,true);

  const int strip_y=by+322,duck_w=216,gap_w=10;
  const int eng_w=std::max(180,bw-44-duck_w-gap_w);
  const int eng_x=rtl ? (bx+22+duck_w+gap_w) : (bx+22);
  const int dk_x=rtl ? (bx+22) : (eng_x+eng_w+gap_w);
  fill(dc,eng_x,strip_y,eng_w,26,mdecor.pack_override ? RGB(48,36,84) : RGB(20,48,64));
  outline(dc,eng_x,strip_y,eng_w,26,mdecor.pack_override ? RGB(186,154,242) : RGB(96,178,214),1);
  label(dc,mdecor.engine_badge,eng_x+8,strip_y+4,eng_w-16,18,12,
        mdecor.pack_override ? RGB(224,208,255) : RGB(188,234,252),true,centered,true);

  fill(dc,dk_x,strip_y,duck_w,26,RGB(18,40,56));
  const int dk_fill_w=std::max(2,((duck_w-8)*static_cast<int>(mdecor.duck_level_pct))/100);
  const int dk_fx=rtl ? (dk_x+4+(duck_w-8)-dk_fill_w) : (dk_x+4);
  fill(dc,dk_x+4,strip_y+19,duck_w-8,4,RGB(14,28,38));
  fill(dc,dk_fx,strip_y+19,dk_fill_w,4,mdecor.duck_active ? gold : RGB(96,214,158));
  outline(dc,dk_x,strip_y,duck_w,26,mdecor.duck_active ? gold : RGB(96,178,196),1);
  label(dc,mdecor.duck_badge,dk_x+6,strip_y+2,duck_w-12,16,11,
        mdecor.duck_active ? gold : RGB(194,242,216),true,centered,true);
 }
 {
  const int meta_y=by+354,meta_h=22,gap_m=10;
  const int mw=(bw-44-gap_m)/2;
  const int sh_x=rtl ? (bx+22+mw+gap_m) : (bx+22);
  const int df_x=rtl ? (bx+22) : (bx+22+mw+gap_m);
  fill(dc,sh_x,meta_y,mw,meta_h,RGB(20,46,64));
  outline(dc,sh_x,meta_y,mw,meta_h,RGB(96,214,255),1);
  label(dc,sdecor.shader_pill,sh_x+6,meta_y+3,mw-12,meta_h-6,11,RGB(188,236,255),true,centered,true);
  fill(dc,df_x,meta_y,mw,meta_h,sdecor.rebirth_unlocked ? RGB(22,74,56) : RGB(24,48,64));
  outline(dc,df_x,meta_y,mw,meta_h,sdecor.rebirth_unlocked ? gold : RGB(96,158,186),1);
  label(dc,sdecor.difficulty_pill,df_x+6,meta_y+3,mw-12,meta_h-6,11,sdecor.rebirth_unlocked ? gold : paper,true,centered,true);
 }
 if(!scard.status_message().empty()) {
  label(dc,scard.status_message(),bx+20,by+bh-60,bw-40,20,12,RGB(168,232,184),true,centered,true);
 } else {
  label(dc,classic_pick(language,
         L"[Tab] Page 2/2: CT2 Graphics, Texture Pack & .NES ROM",
         L"[Tab] \u0635\u0641\u062D\u0629 2/2: \u0631\u0633\u0648\u0645 CT2 \u0648\u062D\u0632\u0645\u0629 \u0627\u0644\u0623\u0646\u0633\u062C\u0629 \u0648ROM",
         L"[Tab] 2/2: CT2\u753B\u50CF\u30FB\u30C6\u30AF\u30B9\u30C1\u30E3\u30FBROM"),
        bx+20,by+bh-60,bw-40,20,11,RGB(168,214,232),true,centered,true);
 }
 {
  const int fy=by+bh-34,fh=24,fx=bx+22,fw=bw-44;
  constexpr int fgap=8;
  const int fpw=(fw-fgap*3)/4;
  for(std::size_t col=0u;col<4u;++col) {
   const auto& fp=sdecor.settings_footer_actions[col];
   const int px_f=fx+static_cast<int>(col)*(fpw+fgap);
   const COLORREF fbg=fp.danger_or_mute ? RGB(118,32,36) : (fp.highlight ? RGB(22,74,56) : RGB(22,46,64));
   const COLORREF fbd=(fp.highlight || fp.danger_or_mute) ? gold : RGB(82,126,150);
   const COLORREF ffg=(fp.highlight || fp.danger_or_mute) ? gold : paper;
   fill(dc,px_f,fy,fpw,fh,fbg);
   outline(dc,px_f,fy,fpw,fh,fbd,1);
   label(dc,fp.full_text,px_f+4,fy+3,fpw-8,fh-6,11,ffg,true,centered,true);
  }
 }
}
void render_classic_kit_shader_swatch_pill(HDC dc,int sx,int sy,int sw,int sh,const ClassicKitShaderSwatchView& ksv) {
 const COLORREF sbg=ksv.custom_glsl_active ? RGB(18,52,66) : RGB(20,40,54);
 const COLORREF sbd=ksv.custom_glsl_active ? RGB(110,235,168) : RGB(82,120,140);
 fill(dc,sx,sy,sw,sh,sbg);
 outline(dc,sx,sy,sw,sh,sbd,1);
 constexpr int box_s=14,gap_s=5;
 const int sq_y=sy+std::max(1,(sh-box_s)/2);
 const int h_x=ksv.right_to_left ? (sx+sw-7-box_s) : (sx+7);
 const int a_x=ksv.right_to_left ? (h_x-gap_s-box_s) : (h_x+box_s+gap_s);
 fill(dc,h_x,sq_y,box_s,box_s,win32_rgb(ksv.home_primary));
 fill(dc,h_x+box_s/3,sq_y+1,std::max(2,box_s/3),box_s-2,win32_rgb(ksv.home_secondary));
 outline(dc,h_x,sq_y,box_s,box_s,paper,1);
 fill(dc,a_x,sq_y,box_s,box_s,win32_rgb(ksv.away_primary));
 fill(dc,a_x+box_s/3,sq_y+1,std::max(2,box_s/3),box_s-2,win32_rgb(ksv.away_secondary));
 outline(dc,a_x,sq_y,box_s,box_s,paper,1);
 const int tx_s=ksv.right_to_left ? (sx+7) : (a_x+box_s+7);
 const int tw_s=std::max(50,sw-(box_s*2+gap_s+21));
 const UINT reading=ksv.right_to_left ? DT_RTLREADING : 0;
 const UINT aligned=DT_TOP|reading|(ksv.right_to_left ? DT_RIGHT : DT_LEFT);
 const std::wstring combined=ksv.kit_label+L" \u00B7 "+ksv.shader_badge;
 label(dc,combined,tx_s,sy+3,tw_s,sh-6,11,ksv.custom_glsl_active ? RGB(188,255,220) : gold,true,aligned,true);
}
void render_classic_mod_browser_overlay(HDC dc,const App& app,ClassicLanguage language,int pitch_left) {
 const auto& mb=app.extras.mod_browser();
 const bool rtl=is_classic_rtl(language);
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
 const UINT centered=DT_TOP|DT_CENTER|reading;
 const int bx=pitch_left+26,by=pitch_y+14,bw=pitch_w-52,bh=pitch_h-28;
 fill(dc,bx,by,bw,bh,ink);
 outline(dc,bx,by,bw,bh,gold,3);
 outline(dc,bx+4,by+4,bw-8,bh-8,paper,1);
 constexpr int ksw_w=296;
 const int title_x=rtl ? (bx+18+ksw_w+10) : (bx+18);
 const int title_w=std::max(140,bw-36-ksw_w-10);
 const int ksw_x=rtl ? (bx+18) : (bx+bw-18-ksw_w);
 label(dc,mb.title_text(language),title_x,by+12,title_w,28,20,gold,true,aligned,true);
 {
  const std::uint8_t mb_stage=app.state.session.experience ? app.state.session.experience->opponent_stage : std::uint8_t{0};
  const std::uint8_t mb_away=static_cast<std::uint8_t>((static_cast<unsigned>(mb_stage)+3u)%classic_team_kit_count);
  const auto ksv=build_classic_kit_shader_swatch_view(
   app.foundation,app.sprite_renderer ? &*app.sprite_renderer : nullptr,
   mb_away,app.extras.shader_label(language),language);
  render_classic_kit_shader_swatch_pill(dc,ksw_x,by+12,ksw_w,26,ksv);
 }
 const auto def_card=mb.classic_default_card(app.mod_manager.has_mod() ? app.mod_manager.manifest().pack_id : std::string{},language);
 {
  const int dy=by+44,dh=30;
  fill(dc,bx+22,dy,bw-44,dh,def_card.is_active ? RGB(20,66,52) : RGB(22,42,56));
  outline(dc,bx+22,dy,bw-44,dh,def_card.is_active ? RGB(96,214,152) : RGB(72,96,112),1);
  constexpr int badge_w=156;
  const int badge_x=rtl ? (bx+28) : (bx+bw-28-badge_w);
  const int txt_x=rtl ? (badge_x+badge_w+8) : (bx+30);
  const int txt_w=std::max(100,bw-68-badge_w);
  fill(dc,badge_x,dy+4,badge_w,dh-8,def_card.is_active ? RGB(24,96,72) : RGB(30,54,70));
  outline(dc,badge_x,dy+4,badge_w,dh-8,def_card.is_active ? RGB(130,240,180) : RGB(96,124,140),1);
  label(dc,def_card.status_badge,badge_x+4,dy+7,badge_w-8,dh-14,12,
        def_card.is_active ? RGB(196,255,220) : RGB(180,204,212),true,centered,true);
  label(dc,def_card.title_line+L" \u00B7 "+def_card.meta_line,txt_x,dy+7,txt_w,dh-14,13,paper,def_card.is_active,aligned,true);
 }
 {
  const auto asummary=build_classic_mod_browser_audio_summary_view(app.audio_mixer,app.foundation,language);
  const int sy=by+78,sh=26,sgap=8;
  const int sw=(bw-44-sgap)/2;
  const int ax=rtl ? (bx+22+sw+sgap) : (bx+22);
  const int gx=rtl ? (bx+22) : (bx+22+sw+sgap);
  fill(dc,ax,sy,sw,sh,asummary.has_wav_pack ? RGB(44,32,76) : RGB(18,48,66));
  outline(dc,ax,sy,sw,sh,asummary.has_wav_pack ? RGB(186,154,242) : RGB(96,184,220),1);
  label(dc,asummary.audio_source_badge,ax+8,sy+4,sw-16,sh-8,12,
        asummary.has_wav_pack ? RGB(228,210,255) : RGB(188,236,255),true,centered,true);
  fill(dc,gx,sy,sw,sh,asummary.custom_shader_active ? RGB(22,64,52) : RGB(24,42,58));
  outline(dc,gx,sy,sw,sh,asummary.custom_shader_active ? RGB(110,235,168) : (asummary.original_locked ? gold : RGB(88,124,144)),1);
  label(dc,asummary.active_shader_badge,gx+8,sy+4,sw-16,sh-8,12,
        asummary.custom_shader_active ? RGB(196,255,220) : (asummary.original_locked ? gold : RGB(194,216,226)),true,centered,true);
 }
 const auto& entries=mb.entries();
 const std::string active_id=app.mod_manager.has_mod() ? app.mod_manager.manifest().pack_id : std::string{};
 if(entries.empty()) {
  label(dc,mb.empty_hint_text(language),bx+28,by+145,bw-56,48,16,paper,false,centered,true);
 } else {
  const std::size_t first=mb.cursor()>=3u ? std::min<std::size_t>(mb.cursor()-3u,entries.size()-1u) : 0u;
  const int row_h=68;
  for(std::size_t idx=first;idx<entries.size() && idx<first+4u;++idx) {
   const int ry=by+110+static_cast<int>(idx-first)*row_h;
   const auto card=mb.pack_card_view(idx,active_id,language);
   const auto inspect=build_classic_mod_pack_card_inspect_decor(entries[idx].pack_dir,language);
   const bool sel=card.selected;
   fill(dc,bx+22,ry,bw-44,row_h-6,sel ? RGB(34,74,94) : RGB(22,46,62));
   outline(dc,bx+22,ry,bw-44,row_h-6,sel ? gold : (card.is_active ? RGB(96,214,152) : RGB(68,94,110)),sel ? 2 : 1);
   constexpr int badge_w=96;
   const int badge_x=rtl ? (bx+28) : (bx+bw-28-badge_w);
   const int tx=rtl ? (badge_x+badge_w+8) : (bx+30);
   const int tw=std::max(100,bw-68-badge_w);
   fill(dc,badge_x,ry+5,badge_w,22,card.is_active ? RGB(22,88,64) : RGB(28,54,72));
   outline(dc,badge_x,ry+5,badge_w,22,card.is_active ? RGB(110,235,168) : RGB(96,124,140),1);
   label(dc,card.status_badge,badge_x+4,ry+7,badge_w-8,18,12,
         card.is_active ? RGB(188,255,214) : RGB(185,208,214),true,centered,true);
   const auto title_txt=classic_menu_item_text(card.title_line,sel,language);
   label(dc,title_txt,tx,ry+4,tw,20,15,sel ? gold : paper,sel || card.is_active,aligned,true);
   label(dc,card.meta_line,tx,ry+23,tw,15,12,RGB(178,214,196),false,aligned,true);
   std::wstring pill_labels[6]{};
   int pill_tones[6]{};
   int cap_count=0;
   const auto sp_badge=app.sp_runtime.describe_mod_pack(
    entries[idx].pack_id,entries[idx].pack_dir.filename().string(),language);
   if(!sp_badge.badge_label.empty()){pill_labels[cap_count]=sp_badge.badge_label;pill_tones[cap_count++]=sp_badge.is_expansion ? 1 : 0;}
   if(!inspect.shader_count_badge.empty()){pill_labels[cap_count]=inspect.shader_count_badge;pill_tones[cap_count++]=1;}
   if(!inspect.audio_badge.empty()){pill_labels[cap_count]=inspect.audio_badge;pill_tones[cap_count++]=2;}
   for(const auto& b:card.capability_badges) {
    if(cap_count>=6)break;
    pill_labels[cap_count]=b;
    pill_tones[cap_count++]=0;
   }
   if(cap_count>0) {
    constexpr int cap_gap=6,cap_h=17;
    const int cap_w=std::min(96,(bw-64-cap_gap*(cap_count-1))/cap_count);
    for(int ci=0;ci<cap_count;++ci) {
     const int px_cap=rtl
      ? (bx+bw-30-cap_w-ci*(cap_w+cap_gap))
      : (bx+30+ci*(cap_w+cap_gap));
     const int tone=pill_tones[ci];
     const COLORREF pbg=(tone==1) ? RGB(48,42,18) : ((tone==2) ? RGB(44,32,76) : RGB(20,56,70));
     const COLORREF pbd=(tone==1) ? gold : ((tone==2) ? RGB(186,154,242) : RGB(112,174,186));
     const COLORREF pfg=(tone==1) ? gold : ((tone==2) ? RGB(228,210,255) : RGB(196,238,232));
     fill(dc,px_cap,ry+41,cap_w,cap_h,pbg);
     outline(dc,px_cap,ry+41,cap_w,cap_h,pbd,1);
     label(dc,pill_labels[ci],
           px_cap+3,ry+42,cap_w-6,cap_h-2,10,pfg,true,centered,true);
    }
   }
  }
 }
 const std::wstring mod_bar_msg=!mb.status_message().empty()
  ? mb.status_message()
  : app.sp_runtime.build_mod_browser_sp_subtitle(language);
 if(!mod_bar_msg.empty()) {
  label(dc,mod_bar_msg,bx+20,by+bh-52,bw-40,20,13,!mb.status_message().empty() ? gold : RGB(178,228,248),true,centered,true);
 }
 label(dc,app.sp_runtime.nav_back_hint(language),bx+18,by+bh-28,bw-36,20,12,RGB(187,212,198),false,centered,true);
}
bool activate_classic_mod_pack_from_browser(App& app,const std::filesystem::path& dir) {
 const auto lang=app.classic_language;
 try {
  app.mod_manager.load_mod_pack(dir,app.story,app.audio_mixer,app.extras,app.sprite_renderer);
  attach_classic_mod_sprite_companion(dir,app.sprite_renderer,app.sprite_pack_path,true);
  app.foundation_mod_pack_path=dir;
  if(app.foundation.is_initialized()) {
   std::string hr_err;
   (void)attach_classic_mod_pack_with_showcase_glsl(app.foundation,dir,hr_err);
   const bool rebirth_fx=app.extras.difficulty().id!=agy::DifficultyProfileId::original;
   sync_classic_lighting_schedule_from_state(app.foundation,app.state,rebirth_fx);
  }
  app.extras.mutable_mod_browser().set_status_message(
   std::wstring(classic_pick(lang,L"Activated: ",L"\u062A\u0645 \u062A\u0641\u0639\u064A\u0644: ",L"\u6709\u52B9\u5316: "))+
   app.mod_manager.active_mod_title(lang));
  app.sp_runtime.set_active_mod_pack(
   app.mod_manager.has_mod() ? app.mod_manager.manifest().pack_id : std::string{},dir);
  app.sp_runtime.nav_apply_mods();
  if(app.mod_manager.has_scripts()) {
   (void)fire_classic_mod_hook(
    app.mod_manager,app.extras,app.state,classic_period_number(app.state,app.classic_flow),
    agy::ScriptHook::on_kickoff,app.mod_hook_banner,app.mod_banner_ticks);
  }
  return true;
 } catch(const std::exception& err) {
  app.extras.mutable_mod_browser().set_status_message(widen(err.what()));
  return false;
 }
}
void clear_classic_mod_pack_from_browser(App& app) {
 const auto lang=app.classic_language;
 app.mod_manager=ClassicHostModManager{};
 app.story=ClassicHostStoryController{};
 app.foundation_mod_pack_path.reset();
 if(app.foundation.is_initialized())app.foundation.hot_reload_watcher().detach();
 (void)app.extras.set_shader_by_name("crisp_pixel");
 app.mod_hook_banner.reset();
 app.mod_banner_ticks=0u;
 app.sp_runtime.set_active_mod_pack("",std::filesystem::path{});
 app.sp_runtime.nav_apply_mods();
 app.extras.mutable_mod_browser().set_status_message(
  std::wstring(classic_pick(lang,L"Mod cleared (Classic)",L"\u062A\u0645\u062A \u0625\u0632\u0627\u0644\u0629 \u0627\u0644\u0625\u0636\u0627\u0641\u0629 (\u0643\u0644\u0627\u0633\u064A\u0643\u064A)",L"MOD\u3092\u89E3\u9664\u3057\u307E\u3057\u305F")));
}
void render_classic_stamina_card(HDC dc,const App& app,const MatchRuntimeState& state,ClassicLanguage language,int panel_x) {
 const auto& field=state.session.current.field;
 const auto pid=field.ball_owner<22u ? field.ball_owner : (field.side<22u ? field.side : std::uint8_t{0});
 const auto& p=field.roster[pid];
 const auto sd=app.extras.stamina_display(p.stamina,language);
 const auto ccard=app.extras.build_carrier_status_card(state,language);
 const bool rtl=is_classic_rtl(language);
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
 const UINT opp_align=DT_TOP|reading|(rtl ? DT_LEFT : DT_RIGHT);
 const UINT centered=DT_TOP|DT_CENTER|reading;
 const int cy=ccard.active ? 548 : 560;
 const int ch=ccard.active ? (sd.low_guts ? 78 : 62) : 60;
 fill(dc,panel_x,cy,285,ch,RGB(252,253,245));
 outline(dc,panel_x,cy,285,ch,sd.low_guts ? away : ink,sd.low_guts ? 2 : 1);
 const auto pname=classic_roster_entry_text(pid,classic_player_type_name(p.type,language,app.mod_manager.name_overrides(language)),language);
 label(dc,pname,rtl ? (panel_x+67) : (panel_x+8),cy+4,210,22,14,pid<11u ? ink : away,true,aligned,true);
 label(dc,std::wstring(classic_pick(language,L"Lv",L"\u0645.",L"Lv"))+classic_ltr_num(p.level,rtl),rtl ? (panel_x+8) : (panel_x+222),cy+4,54,20,13,RGB(71,94,82),true,opp_align);
 const int bar_x=rtl ? (panel_x+105) : (panel_x+8),bar_y=cy+27,bar_w=172,bar_h=11;
 fill(dc,bar_x,bar_y,bar_w,bar_h,RGB(214,220,210));
 const int fill_w=std::min<int>(bar_w,std::max<int>(0,static_cast<int>(sd.stamina)*bar_w/999));
 const COLORREF bar_col=sd.low_guts ? away : (sd.stamina>=500u ? RGB(42,157,92) : (sd.stamina>=200u ? gold : away));
 if(fill_w>0)fill(dc,rtl ? (bar_x+bar_w-fill_w) : bar_x,bar_y,fill_w,bar_h,bar_col);
 outline(dc,bar_x,bar_y,bar_w,bar_h,ink,1);
 const std::wstring stam=std::wstring(classic_pick(language,L"Guts ",L"\u0627\u0644\u0644\u064A\u0627\u0642\u0629 ",L"\u30AC\u30C3\u30C4 "))+classic_ltr_num(sd.stamina,rtl);
 label(dc,stam,rtl ? (panel_x+8) : (panel_x+186),cy+23,90,20,13,sd.low_guts ? away : ink,true,opp_align,true);
 if(ccard.active) {
  constexpr int pr_w=94;
  const int mv_w=285-16-pr_w-6;
  const int mv_x=rtl ? (panel_x+8+pr_w+6) : (panel_x+8);
  const int pr_x=rtl ? (panel_x+8) : (panel_x+8+mv_w+6);
  const COLORREF mv_col=ccard.special_affordable ? RGB(20,108,72) : RGB(158,52,48);
  const COLORREF pr_bg=ccard.defender_count==0u ? RGB(224,242,232) : (ccard.defender_count==1u ? RGB(246,238,208) : RGB(248,224,222));
  const COLORREF pr_fg=ccard.defender_count==0u ? RGB(22,96,62) : (ccard.defender_count==1u ? RGB(132,84,14) : away);
  label(dc,ccard.move_badge,mv_x,cy+43,mv_w,15,10,mv_col,true,aligned,true);
  fill(dc,pr_x,cy+42,pr_w,16,pr_bg);
  outline(dc,pr_x,cy+42,pr_w,16,pr_fg,1);
  label(dc,ccard.pressure_badge,pr_x+3,cy+43,pr_w-6,14,10,pr_fg,true,centered,true);
 }
 if(sd.low_guts && !sd.warning_badge.empty()) {
  const int wy=ccard.active ? (cy+61) : (cy+43);
  fill(dc,panel_x+6,wy,273,15,away);
  label(dc,sd.warning_badge,panel_x+10,wy,265,15,11,RGB(255,255,255),true,centered,true);
 }
}
void render_classic_pass_target_highlight(HDC dc,const App& app,const MatchRuntimeState& state,ClassicLanguage language,int pitch_left) {
 const auto hl=app.extras.pass_target_highlight(state,language,app.mod_manager.name_overrides(language));
 if(!hl.active)return;
 const bool rtl=hl.right_to_left;
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT centered=DT_TOP|DT_CENTER|reading;
 int sx=pitch_left+pitch_w/2,sy=pitch_y+pitch_h/2;
 if(app.sprite_renderer) {
  ClassicViewportSpec spec{};
  spec.aspect=(app.aspect && *app.aspect==MatchDisplayAspect::wide)
   ? ClassicViewportAspect::aspect_16_9 : ClassicViewportAspect::aspect_4_3;
  spec.camera_mode=app.camera_mode;
  spec.render_scale=2;
  spec.rtl_hud=rtl;
  const auto ball=match_ball_view(state);
  const std::uint16_t focus_x_8_8=app.has_smoothed_follow_x
   ? app.smoothed_follow_x_8_8
   : ((ball.x>=48u && ball.x<=209u)
    ? static_cast<std::uint16_t>(static_cast<std::uint16_t>(ball.x)<<8u)
    : static_cast<std::uint16_t>(128u<<8u));
  const auto vp=ClassicPitchViewport::create(spec,focus_x_8_8);
  const auto pt=vp.project_8_8(hl.world_x_8_8,hl.world_y_8_8);
  sx=pitch_left+3+pt.x*(pitch_w-6)/std::max(1,vp.canvas_width);
  sy=pitch_y+3+pt.y*(pitch_h-6)/std::max(1,vp.canvas_height);
 } else {
  sx=px(hl.world_x_8_8>>8u)+(rtl ? rtl_pitch_shift : 0);
  sy=py(hl.world_y_8_8>>8u);
 }
 if(sx>=pitch_left+12 && sx<=pitch_left+pitch_w-12 && sy>=pitch_y+12 && sy<=pitch_y+pitch_h-12) {
  outline(dc,sx-22,sy-22,44,44,gold,2);
  outline(dc,sx-17,sy-17,34,34,RGB(72,224,255),2);
  const std::array<POINT,3> arrow{{{sx-7,sy-34},{sx+7,sy-34},{sx,sy-24}}};
  const auto br=CreateSolidBrush(gold);
  const auto old_br=SelectObject(dc,br);
  const auto pen=CreatePen(PS_SOLID,1,ink);
  const auto old_pen=SelectObject(dc,pen);
  Polygon(dc,arrow.data(),3);
  SelectObject(dc,old_pen);
  SelectObject(dc,old_br);
  DeleteObject(pen);
  DeleteObject(br);
 }
 if(!hl.receiver_badge.empty()) {
  const int bw=std::min(300,pitch_w-28),bh=28;
  const int bx=rtl ? (pitch_left+pitch_w-bw-14) : (pitch_left+14);
  const int by=pitch_y+pitch_h-bh-10;
  fill(dc,bx,by,bw,bh,ink);
  outline(dc,bx,by,bw,bh,gold,2);
  label(dc,hl.receiver_badge,bx+10,by+4,bw-20,20,14,gold,true,centered,true);
 }
}
void render_classic_boss_carrier_halo_and_ticker(
  HDC dc,const App& app,const MatchRuntimeState& state,ClassicLanguage language,int pitch_left) {
 const bool rebirth_fx=app.extras.difficulty().id!=agy::DifficultyProfileId::original;
 const auto halo=build_classic_boss_carrier_halo_view(
  app.foundation,state,language,rebirth_fx,app.extras.goal_fx().active(),
  app.mod_manager.name_overrides(language));
 if(!halo.active || app.extras.frontend_active() || app.extras.mod_browser().active() ||
    app.extras.save_browser().active() || app.extras.keybind_help().active() ||
    app.extras.stats_drawer().active() || app.extras.settings_card().active() ||
    app.extras.campaign_loop().intro_active()) {
  return;
 }
 const bool rtl=halo.right_to_left;
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT centered=DT_TOP|DT_CENTER|reading;
 if(halo.has_player_halo) {
  const int base_x=pitch_left+3,base_y=pitch_y+3,base_w=pitch_w-6,base_h=pitch_h-6;
  const auto hframe=compute_classic_foundation_camera_framing(app.foundation,app.extras.render_check_active());
  const auto hrect=compute_classic_zoomed_pitch_rect(ClassicCutInRect{base_x,base_y,base_w,base_h},hframe);
  int hx=hrect.x+hrect.w/2,hy=hrect.y+hrect.h/2;
  if(app.sprite_renderer) {
   const ClassicViewportSpec spec{
    (app.aspect && *app.aspect==MatchDisplayAspect::wide)
     ? ClassicViewportAspect::aspect_16_9 : ClassicViewportAspect::aspect_4_3,
    app.camera_mode,2,rtl,false,true
   };
   const auto vp=ClassicPitchViewport::create(spec);
   const auto pt=vp.project_8_8(halo.world_x_8_8,halo.world_y_8_8);
   hx=hrect.x+pt.x*hrect.w/std::max(1,vp.canvas_width);
   hy=hrect.y+pt.y*hrect.h/std::max(1,vp.canvas_height);
  } else {
   const int ox=static_cast<int>(halo.world_x_8_8>>8u);
   const int oy=static_cast<int>(halo.world_y_8_8>>8u);
   hx=hrect.x+(ox-48)*hrect.w/160+(rtl ? rtl_pitch_shift : 0);
   hy=hrect.y+(oy-80)*hrect.h/96;
  }
  if(hx>=pitch_left+16 && hx<=pitch_left+pitch_w-16 && hy>=pitch_y+20 && hy<=pitch_y+pitch_h-16) {
   const COLORREF pcol=RGB(halo.primary_color.r,halo.primary_color.g,halo.primary_color.b);
   const COLORREF scol=RGB(halo.secondary_color.r,halo.secondary_color.g,halo.secondary_color.b);
   outline(dc,hx-22,hy-22,44,44,pcol,2);
   outline(dc,hx-18,hy-18,36,36,scol,2);
   fill(dc,hx-8,hy-28,16,3,gold);
   fill(dc,hx-8,hy-32,3,4,gold);
   fill(dc,hx-1,hy-33,3,5,gold);
   fill(dc,hx+5,hy-32,3,4,gold);
   const int bw=82,bh=18;
   const int bx=std::clamp(hx-bw/2,pitch_left+6,pitch_left+pitch_w-bw-6);
   const int by=std::max(pitch_y+4,hy-53);
   fill(dc,bx,by,bw,bh,RGB(22,18,46));
   outline(dc,bx,by,bw,bh,pcol,1);
   label(dc,halo.crown_badge,bx+3,by+2,bw-6,bh-4,11,gold,true,centered,true);
  }
 }
 if(!halo.ticker_text.empty() && !app.duel_cutin.active() && !app.story.active() &&
    !app.extras.replay_theater().active()) {
  const bool has_boss_banner=build_classic_boss_moment_banner_view(
   app.foundation,state,language,rebirth_fx,app.mod_manager.name_overrides(language)).active;
  const bool top_busy=app.extras.duel_overlay().build_snapshot(state,language).active ||
                      app.extras.build_period_banner(state,app.classic_flow,language).active;
  const int tw=std::min(520,pitch_w-40),th=24;
  const int tx=pitch_left+(pitch_w-tw)/2;
  const int ty=compute_classic_carrier_halo_ticker_y(
   pitch_y,pitch_h,th,top_busy,has_boss_banner,68);
  const COLORREF tbg=halo.goal_mode ? RGB(56,24,36) : RGB(22,18,46);
  const COLORREF tbd=halo.goal_mode ? gold : RGB(96,214,255);
  fill(dc,tx,ty,tw,th,tbg);
  outline(dc,tx,ty,tw,th,tbd,1);
  label(dc,halo.ticker_text,tx+10,ty+3,tw-20,th-6,13,gold,true,centered,true);
 }
}
void render_classic_pitch_zone_wireframes(HDC dc,const App& app,ClassicLanguage language,int pitch_left) {
 if(!app.debug_overlay || !app.foundation.is_initialized())return;
 const bool rebirth_fx=app.extras.difficulty().id!=agy::DifficultyProfileId::original;
 const bool rtl=is_classic_rtl(language);
 const int base_x=app.sprite_renderer ? (pitch_left+3) : pitch_left;
 const int base_y=app.sprite_renderer ? (pitch_y+3) : pitch_y;
 const int base_w=app.sprite_renderer ? (pitch_w-6) : pitch_w;
 const int base_h=app.sprite_renderer ? (pitch_h-6) : pitch_h;
 const auto zframe=compute_classic_foundation_camera_framing(app.foundation,app.extras.render_check_active());
 const auto zrect=compute_classic_zoomed_pitch_rect(ClassicCutInRect{base_x,base_y,base_w,base_h},zframe);
 std::optional<ClassicPitchViewport> sprite_vp{};
 if(app.sprite_renderer) {
  const ClassicViewportSpec spec{
   (app.aspect && *app.aspect==MatchDisplayAspect::wide)
    ? ClassicViewportAspect::aspect_16_9 : ClassicViewportAspect::aspect_4_3,
   app.camera_mode,2,rtl,false,true
  };
  sprite_vp=ClassicPitchViewport::create(spec);
 }
 const auto wireframes=build_classic_pitch_zone_wireframes(
  app.foundation,true,rebirth_fx,zrect,sprite_vp ? &(*sprite_vp) : nullptr);
 if(wireframes.empty())return;
 for(const auto& wf:wireframes) {
  const COLORREF wcol=RGB(wf.color.r,wf.color.g,wf.color.b);
  outline(dc,wf.rect.x,wf.rect.y,wf.rect.w,wf.rect.h,wcol,2);
  outline(dc,wf.rect.x+2,wf.rect.y+2,std::max(1,wf.rect.w-4),std::max(1,wf.rect.h-4),RGB(16,32,48),1);
  const std::wstring tag=widen(wf.zone_id);
  const int lbl_w=std::min(210,std::max(wf.rect.w-8,static_cast<int>(wf.zone_id.size())*7+18));
  const int lbl_h=18;
  const int raw_x=rtl ? (wf.rect.right()-lbl_w-4) : (wf.rect.x+4);
  const int lbl_x=std::clamp(raw_x,zrect.x+4,std::max(zrect.x+4,zrect.right()-lbl_w-4));
  const int lbl_y=wf.rect.y+4;
  fill(dc,lbl_x,lbl_y,lbl_w,lbl_h,RGB(14,26,40));
  outline(dc,lbl_x,lbl_y,lbl_w,lbl_h,wcol,1);
  label(dc,tag,lbl_x+5,lbl_y+2,lbl_w-10,lbl_h-4,10,wcol,true,DT_TOP|DT_LEFT,true);
 }
}
void render_classic_boss_moment_banner(HDC dc,const App& app,const MatchRuntimeState& state,ClassicLanguage language,int pitch_left) {
 const bool rebirth_fx=app.extras.difficulty().id!=agy::DifficultyProfileId::original;
 const auto bm=build_classic_boss_moment_banner_view(
  app.foundation,state,language,rebirth_fx,app.mod_manager.name_overrides(language));
 if(!bm.active)return;
 const bool rtl=bm.right_to_left;
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
 const UINT centered=DT_TOP|DT_CENTER|reading;
 const bool top_busy=app.duel_cutin.active() ||
                     app.extras.duel_overlay().build_snapshot(state,language).active ||
                     app.extras.build_period_banner(state,app.classic_flow,language).active;
 const int bw=top_busy ? 410 : 500;
 const int bh=52;
 const int bx=pitch_left+(pitch_w-bw)/2;
 const int by=top_busy ? (pitch_y+pitch_h-bh-68) : (pitch_y+10);
 const COLORREF bg=RGB(22,18,46);
 const COLORREF bd=bm.tier>=2u ? gold : RGB(96,214,255);
 fill(dc,bx,by,bw,bh,bg);
 outline(dc,bx,by,bw,bh,bd,2);
 outline(dc,bx+3,by+3,bw-6,bh-6,RGB(96,196,255),1);
 constexpr int badge_w=172;
 const int badge_x=rtl ? (bx+bw-12-badge_w) : (bx+12);
 const int title_x=rtl ? (bx+12) : (badge_x+badge_w+10);
 const int title_w=std::max(120,bw-24-badge_w-10);
 fill(dc,badge_x,by+7,badge_w,20,RGB(88,36,96));
 outline(dc,badge_x,by+7,badge_w,20,bd,1);
 label(dc,bm.badge_label,badge_x+4,by+9,badge_w-8,16,11,gold,true,centered,true);
 label(dc,bm.title_line,title_x,by+7,title_w,20,14,RGB(255,244,196),true,aligned,true);
 label(dc,bm.detail_line,bx+12,by+30,bw-24,16,12,RGB(178,232,255),false,aligned,true);
}
ClassicPresentViewport classic_foundation_viewport(
  int pitch_left,int org_x,int org_y,double scale_x,double scale_y,const ClassicCameraFraming& framing) noexcept {
 ClassicCameraFraming scaled=framing;
 if(scaled.camera_override_active) {
  scaled.pan_x=static_cast<int>(std::lround(static_cast<double>(scaled.pan_x)*scale_x));
  scaled.pan_y=static_cast<int>(std::lround(static_cast<double>(scaled.pan_y)*scale_y));
 }
 const auto zrect=compute_classic_zoomed_pitch_rect(
  ClassicCutInRect{
   org_x+static_cast<int>(std::lround(static_cast<double>(pitch_left)*scale_x)),
   org_y+static_cast<int>(std::lround(static_cast<double>(pitch_y)*scale_y)),
   std::max(1,static_cast<int>(std::lround(static_cast<double>(pitch_w)*scale_x))),
   std::max(1,static_cast<int>(std::lround(static_cast<double>(pitch_h)*scale_y)))},
  scaled);
 ClassicPresentViewport vp{};
 vp.content_x=zrect.x;
 vp.content_y=zrect.y;
 vp.content_width=zrect.w;
 vp.content_height=zrect.h;
 vp.logical_width=256;
 vp.logical_height=240;
 return vp;
}
const agy::ScriptHookRegistry* classic_foundation_script_registry(const App& app) noexcept {
 return app.mod_manager.has_scripts() ? &app.mod_manager.script_registry() : nullptr;
}
void render_classic_radar_minimap(HDC dc,const App& app,const MatchRuntimeState& state,ClassicLanguage language,int pitch_left) {
 const auto radar=app.extras.build_radar_minimap_view(state,language,app.mod_manager.name_overrides(language));
 const bool rtl=is_classic_rtl(language);
 constexpr int rw=196,rh=52;
 const int rx=rtl ? (pitch_left+12) : (pitch_left+pitch_w-rw-12);
 const int ry=pitch_y+pitch_h-rh-8;
 fill(dc,rx,ry,rw,rh,RGB(12,36,28));
 outline(dc,rx,ry,rw,rh,RGB(216,232,224),1);
 const int ix=rx+6,iy=ry+4,iw=rw-12,ih=rh-8;
 fill(dc,rx+rw/2,ry+1,1,rh-2,RGB(152,190,168));
 outline(dc,rx+rw/2-8,ry+rh/2-8,16,16,RGB(130,170,148),1);
 outline(dc,rx+1,ry+rh/2-12,14,24,RGB(152,190,168),1);
 outline(dc,rx+rw-15,ry+rh/2-12,14,24,RGB(152,190,168),1);
 fill(dc,rx+1,ry+rh/2-7,3,14,RGB(245,247,235));
 fill(dc,rx+rw-4,ry+rh/2-7,3,14,RGB(245,247,235));
 const auto map_pt=[&](std::uint16_t nx,std::uint16_t ny) -> std::pair<int,int> {
  return {ix+(static_cast<int>(nx)*iw)/1000,iy+(static_cast<int>(ny)*ih)/1000};
 };
 if(radar.carrier_index && radar.pass_target_index && *radar.carrier_index!=*radar.pass_target_index) {
  const auto [cx,cy]=map_pt(radar.markers[*radar.carrier_index].norm_x_permille,
                             radar.markers[*radar.carrier_index].norm_y_permille);
  const auto [tx,ty]=map_pt(radar.markers[*radar.pass_target_index].norm_x_permille,
                             radar.markers[*radar.pass_target_index].norm_y_permille);
  const auto pen=CreatePen(PS_DOT,1,RGB(72,232,255));
  const auto old_pen=SelectObject(dc,pen);
  SetBkMode(dc,TRANSPARENT);
  MoveToEx(dc,cx,cy,nullptr);
  LineTo(dc,tx,ty);
  SelectObject(dc,old_pen);
  DeleteObject(pen);
 }
 for(const auto& m:radar.markers) {
  const auto [mx,my]=map_pt(m.norm_x_permille,m.norm_y_permille);
  if(m.is_gk) {
   const COLORREF gk_c=m.is_home ? RGB(42,218,172) : RGB(236,108,206);
   fill(dc,mx-3,my-3,7,7,paper);
   fill(dc,mx-2,my-2,5,5,gk_c);
  } else {
   const COLORREF pl_c=m.is_home ? RGB(74,152,240) : RGB(232,92,82);
   fill(dc,mx-2,my-2,5,5,pl_c);
  }
  if(m.is_carrier) {
   outline(dc,mx-5,my-5,11,11,gold,2);
  }
  if(m.is_pass_target) {
   outline(dc,mx-6,my-6,13,13,RGB(72,232,255),2);
   outline(dc,mx-7,my-7,15,15,gold,1);
  }
 }
 if(radar.has_ball) {
  const auto [bx,by]=map_pt(radar.ball_x_permille,radar.ball_y_permille);
  fill(dc,bx-3,by-3,7,7,ink);
  fill(dc,bx-2,by-2,5,5,RGB(255,255,255));
 }
}
void render_classic_xp_card_box(HDC dc,const ClassicXpProgressionView& xp,int bx,int by,int bw,int bh) {
 const bool rtl=xp.right_to_left;
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
 const UINT centered=DT_TOP|DT_CENTER|reading;
 const COLORREF bd_col=(xp.cup_milestone_ribbon || xp.leveled_up) ? gold : RGB(96,214,152);
 fill(dc,bx,by,bw,bh,ink);
 outline(dc,bx,by,bw,bh,bd_col,2);
 outline(dc,bx+3,by+3,bw-6,bh-6,xp.cup_milestone_ribbon ? RGB(255,224,112) : RGB(60,198,138),1);

 if(xp.cup_milestone_ribbon && !xp.cup_ribbon_badge.empty()) {
  constexpr int badge_w=204,rib_w=178,gap_r=8;
  const int hdr_w=std::max(120,bw-32-badge_w-rib_w-gap_r*2);
  const int hdr_x=rtl ? (bx+16+badge_w+gap_r+rib_w+gap_r) : (bx+16);
  const int rib_x=rtl ? (bx+16+badge_w+gap_r) : (bx+bw-16-badge_w-gap_r-rib_w);
  const int bdg_x=rtl ? (bx+16) : (bx+bw-16-badge_w);
  label(dc,xp.header_label,hdr_x,by+10,hdr_w,22,14,gold,true,aligned,true);
  fill(dc,rib_x,by+9,rib_w,24,RGB(68,52,16));
  outline(dc,rib_x,by+9,rib_w,24,gold,1);
  label(dc,xp.cup_ribbon_badge,rib_x+5,by+12,rib_w-10,18,12,RGB(255,232,138),true,centered,true);
  fill(dc,bdg_x,by+9,badge_w,24,xp.leveled_up ? RGB(22,82,56) : RGB(24,52,70));
  outline(dc,bdg_x,by+9,badge_w,24,bd_col,1);
  label(dc,xp.level_badge,bdg_x+6,by+12,badge_w-12,18,12,xp.leveled_up ? RGB(196,255,214) : gold,true,centered,true);
 } else {
  constexpr int badge_w=236;
  const int hdr_x=rtl ? (bx+16+badge_w+10) : (bx+16);
  const int hdr_w=std::max(160,bw-32-badge_w-10);
  const int bdg_x=rtl ? (bx+16) : (bx+bw-16-badge_w);
  label(dc,xp.header_label,hdr_x,by+10,hdr_w,22,15,gold,true,aligned,true);
  fill(dc,bdg_x,by+9,badge_w,24,xp.leveled_up ? RGB(22,82,56) : RGB(24,52,70));
  outline(dc,bdg_x,by+9,badge_w,24,bd_col,1);
  label(dc,xp.level_badge,bdg_x+6,by+12,badge_w-12,18,13,xp.leveled_up ? RGB(196,255,214) : gold,true,centered,true);
 }
 fill(dc,bx+12,by+37,bw-24,2,RGB(48,88,108));

 const int half_w=(bw-44)/2;
 const int col1_x=rtl ? (bx+bw-16-half_w) : (bx+16);
 const int col2_x=rtl ? (bx+16) : (bx+bw-16-half_w);
 label(dc,xp.player_label,col1_x,by+43,half_w,20,14,RGB(187,224,240),true,aligned,true);
 label(dc,xp.xp_gained_line,col2_x,by+43,half_w,20,14,RGB(168,242,192),true,aligned,true);

 const int bar_x=bx+16,bar_y=by+63,bar_w=bw-32,bar_h=13;
 fill(dc,bar_x,bar_y,bar_w,bar_h,RGB(16,38,52));
 const int fw=(bar_w*static_cast<int>(xp.progress_pct))/100;
 if(fw>0) {
  const int fx=rtl ? (bar_x+bar_w-fw) : bar_x;
  fill(dc,fx,bar_y,fw,bar_h,xp.leveled_up ? RGB(72,216,148) : RGB(84,192,232));
  const int tip_x=rtl ? fx : (fx+fw-std::min(4,fw));
  fill(dc,tip_x,bar_y,std::min(4,fw),bar_h,gold);
 }
 for(const int pct_mark:{25,50,75}) {
  const int tx=bar_x+(bar_w*pct_mark)/100;
  fill(dc,tx,bar_y+1,1,bar_h-2,RGB(210,228,236));
 }
 outline(dc,bar_x,bar_y,bar_w,bar_h,bd_col,1);

 label(dc,xp.progress_bar_label,col1_x,by+79,half_w,17,12,paper,true,aligned,true);
 label(dc,xp.next_level_hint,col2_x,by+79,half_w,17,12,gold,false,aligned,true);
 if(!xp.next_stage_teaser.empty()) {
  const COLORREF ts_bg=(xp.next_stage_kind==ClassicNextStageTeaserKind::campaign_clear) ? RGB(68,52,16)
   : (xp.next_stage_kind==ClassicNextStageTeaserKind::retry_stage) ? RGB(96,36,32) : RGB(22,74,56);
  const COLORREF ts_bd=(xp.next_stage_kind==ClassicNextStageTeaserKind::campaign_clear) ? gold
   : (xp.next_stage_kind==ClassicNextStageTeaserKind::retry_stage) ? RGB(240,152,112) : RGB(96,214,152);
  const COLORREF ts_fg=(xp.next_stage_kind==ClassicNextStageTeaserKind::campaign_clear) ? RGB(255,232,138)
   : (xp.next_stage_kind==ClassicNextStageTeaserKind::retry_stage) ? RGB(255,222,188) : RGB(196,255,214);
  fill(dc,bx+16,by+99,bw-32,18,ts_bg);
  outline(dc,bx+16,by+99,bw-32,18,ts_bd,1);
  label(dc,xp.next_stage_teaser,bx+22,by+101,bw-44,14,11,ts_fg,true,centered,true);
 }
}
void render_classic_post_match_xp_overlay(HDC dc,const App& app,const MatchRuntimeState& state,ClassicLanguage language) {
 const bool rtl=is_classic_rtl(language);
 const int shift=rtl ? rtl_pitch_shift : 0;
 const int box_x=pitch_x+shift+35,box_y=pitch_y+14,box_w=pitch_w-70,box_h=pitch_h-28;
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
 const UINT centered=DT_TOP|DT_CENTER|reading;

 fill(dc,box_x,box_y,box_w,box_h,ink);
 outline(dc,box_x,box_y,box_w,box_h,gold,3);

 const auto& flow=app.classic_flow;
 const auto camp=build_classic_post_match_campaign_summary(state,flow,language,app.mod_manager.name_overrides(language));
 const auto xp=app.extras.build_xp_progression_card(state,flow,app.content,language,app.mod_manager.name_overrides(language),true);
 const bool ending=state.session.lifecycle && state.session.lifecycle->stage==ClassicMatchLifecycleStage::ending;
 const auto home_goals=state.session.score ? state.session.score->left_goals : flow.home_goals;
 const auto away_goals=state.session.score ? state.session.score->right_goals : flow.away_goals;
 ClassicResultXpDecorInput rdec_in{};
 rdec_in.stage_zero_based=camp.stage_zero_based;
 rdec_in.home_goals=home_goals;
 rdec_in.away_goals=away_goals;
 rdec_in.decided_by_penalties=flow.summary && flow.summary->decided_by_penalties;
 rdec_in.pk_home=flow.summary && flow.summary->penalties ? flow.summary->penalties->home_scored : 0u;
 rdec_in.pk_away=flow.summary && flow.summary->penalties ? flow.summary->penalties->away_scored : 0u;
 rdec_in.campaign_complete=ending || camp.campaign_complete;
 rdec_in.leveled_up=xp.leveled_up;
 rdec_in.xp_gained=xp.xp_gained>0u ? xp.xp_gained : camp.xp_earned;
 rdec_in.level_before=xp.level_before;
 rdec_in.level_after=xp.level_after;
 rdec_in.progress_pct=xp.progress_pct;
 const auto rdec=build_classic_result_xp_decor_view(app.sprite_renderer,rdec_in,language);

 constexpr int ob_w=146;
 const int ob_x=rtl ? (box_x+24) : (box_x+box_w-24-ob_w);
 const int ttl_x=rtl ? (box_x+24+ob_w+8) : (box_x+24);
 const int ttl_w=std::max(160,box_w-48-ob_w-8);
 label(dc,xp.header_label,ttl_x,box_y+12,ttl_w,28,20,gold,true,aligned,true);
 const COLORREF ob_bg=rdec.home_win ? RGB(22,82,56) : (rdec.away_win ? RGB(96,28,34) : RGB(28,54,72));
 const COLORREF ob_bd=rdec.campaign_complete ? gold : (rdec.home_win ? RGB(96,224,158) : (rdec.away_win ? RGB(236,112,104) : RGB(128,188,214)));
 fill(dc,ob_x,box_y+13,ob_w,22,ob_bg);
 outline(dc,ob_x,box_y+13,ob_w,22,ob_bd,1);
 label(dc,rdec.outcome_banner,ob_x+4,box_y+15,ob_w-8,18,11,rdec.campaign_complete ? gold : paper,true,centered,true);

 fill(dc,box_x+24,box_y+42,box_w-48,24,RGB(16,38,54));
 outline(dc,box_x+24,box_y+42,box_w-48,24,RGB(76,120,144),1);
 draw_win32_kit_chip(dc,box_x+30,box_y+46,11,4,16,rdec.display_left_kit,rtl ? paper : gold);
 draw_win32_kit_chip(dc,box_x+box_w-45,box_y+46,11,4,16,rdec.display_right_kit,rtl ? gold : paper);
 label(dc,camp.header_line+L"  \u00B7  "+rdec.score_pill,box_x+52,box_y+44,box_w-104,20,14,paper,true,centered,true);

 const int half_w=(box_w-72)/2;
 const int col1_x=rtl ? (box_x+box_w-28-half_w) : (box_x+28);
 const int col2_x=rtl ? (box_x+28) : (box_x+box_w-28-half_w);
 label(dc,camp.stage_line,col1_x,box_y+76,half_w,20,14,RGB(187,224,240),true,aligned,true);
 label(dc,camp.rival_line,col2_x,box_y+76,half_w,20,14,RGB(187,212,198),false,aligned,true);

 render_classic_xp_card_box(dc,xp,box_x+24,box_y+104,box_w-48,124);

 fill(dc,box_x+24,box_y+238,box_w-48,46,RGB(20,44,58));
 outline(dc,box_x+24,box_y+238,box_w-48,46,RGB(78,128,148),1);
 label(dc,rdec.xp_bonus_pill,col1_x,box_y+242,half_w,18,13,RGB(168,232,184),true,aligned,true);
 label(dc,camp.level_ups_line,col2_x,box_y+242,half_w,18,13,gold,true,aligned,true);
 label(dc,camp.next_stage_line,box_x+28,box_y+261,box_w-56,18,13,paper,true,centered,true);

 const auto stepper=app.extras.build_campaign_cup_stepper(camp.stage_zero_based,camp.campaign_complete,language);
 const int step_y=box_y+298,step_h=38,step_bx=box_x+24,step_bw=box_w-48;
 constexpr int step_gap=8;
 const int node_w=(step_bw-step_gap*4)/5;
 fill(dc,step_bx,step_y+step_h/2-1,step_bw,2,RGB(72,96,112));
 for(std::size_t col=0;col<5u;++col) {
  const auto& st=stepper.steps[col];
  const int nx=step_bx+static_cast<int>(col)*(node_w+step_gap);
  const COLORREF bg=st.active ? RGB(58,52,24) : (st.completed ? RGB(20,66,52) : RGB(20,40,54));
  const COLORREF bd=st.active ? gold : (st.completed ? RGB(96,214,152) : RGB(72,96,112));
  const COLORREF fg=st.active ? gold : (st.completed ? RGB(178,242,204) : RGB(150,174,186));
  fill(dc,nx,step_y,node_w,step_h,bg);
  outline(dc,nx,step_y,node_w,step_h,bd,st.active ? 2 : 1);
  label(dc,st.label,nx+4,step_y+9,node_w-8,step_h-14,12,fg,st.active || st.completed,centered,true);
 }

 if(const auto pwd_str=build_current_original_password_string(app,state)) {
  const std::wstring line=std::wstring(classic_pick(language,L"Password: ",L"كلمة المرور: ",L"パスワード: "))+
   classic_ltr(widen(*pwd_str),rtl);
  if(xp.cup_milestone_ribbon && !xp.cup_ribbon_badge.empty()) {
   constexpr int rib_w=204,gap_r=10;
   const int pwd_x=rtl ? (box_x+28+rib_w+gap_r) : (box_x+28);
   const int pwd_w=std::max(140,box_w-56-rib_w-gap_r);
   const int rib_x=rtl ? (box_x+28) : (box_x+box_w-28-rib_w);
   label(dc,line,pwd_x,box_y+348,pwd_w,22,14,gold,true,aligned,true);
   fill(dc,rib_x,box_y+347,rib_w,22,RGB(68,52,16));
   outline(dc,rib_x,box_y+347,rib_w,22,gold,1);
   label(dc,xp.cup_ribbon_badge,rib_x+6,box_y+349,rib_w-12,18,12,RGB(255,232,138),true,centered,true);
  } else {
   label(dc,line,box_x+28,box_y+348,box_w-56,22,15,gold,true,centered,true);
  }
 } else if(const auto post=app.extras.campaign_loop().build_post_match_view(state,flow,language); !post.continue_password_line.empty()) {
  if(xp.cup_milestone_ribbon && !xp.cup_ribbon_badge.empty()) {
   constexpr int rib_w=204,gap_r=10;
   const int pwd_x=rtl ? (box_x+28+rib_w+gap_r) : (box_x+28);
   const int pwd_w=std::max(140,box_w-56-rib_w-gap_r);
   const int rib_x=rtl ? (box_x+28) : (box_x+box_w-28-rib_w);
   label(dc,post.continue_password_line,pwd_x,box_y+348,pwd_w,22,14,gold,true,aligned,true);
   fill(dc,rib_x,box_y+347,rib_w,22,RGB(68,52,16));
   outline(dc,rib_x,box_y+347,rib_w,22,gold,1);
   label(dc,xp.cup_ribbon_badge,rib_x+6,box_y+349,rib_w-12,18,12,RGB(255,232,138),true,centered,true);
  } else {
   label(dc,post.continue_password_line,box_x+28,box_y+348,box_w-56,22,15,gold,true,centered,true);
  }
 } else if(xp.cup_milestone_ribbon && !xp.cup_ribbon_badge.empty()) {
  constexpr int rib_w=260;
  const int rib_x=box_x+(box_w-rib_w)/2;
  fill(dc,rib_x,box_y+347,rib_w,22,RGB(68,52,16));
  outline(dc,rib_x,box_y+347,rib_w,22,gold,1);
  label(dc,xp.cup_ribbon_badge,rib_x+8,box_y+349,rib_w-16,18,13,RGB(255,232,138),true,centered,true);
 }

 {
  constexpr int gap=10;
  const int fy=box_y+box_h-30;
  const int pw=(box_w-48-gap*2)/3;
  for(std::size_t col=0u;col<3u;++col) {
   const auto& act=rdec.footer_actions[col];
   const int px=box_x+24+static_cast<int>(col)*(pw+gap);
   const COLORREF bg=act.primary ? RGB(24,78,62) : RGB(18,40,56);
   const COLORREF bd=act.primary ? gold : RGB(76,122,148);
   fill(dc,px,fy,pw,22,bg);
   outline(dc,px,fy,pw,22,bd,1);
   if(act.primary) {
    fill(dc,rtl ? (px+pw-3) : px,fy,3,22,gold);
   }
   const std::wstring pill_txt=rtl
    ? (act.label+L" \u00B7 ["+act.key_tag+L"]")
    : (L"["+act.key_tag+L"] "+act.label);
   label(dc,pill_txt,px+6,fy+2,pw-12,18,12,act.primary ? gold : paper,act.primary,centered,true);
  }
 }
}
void render_halftime_briefing_overlay(HDC dc,const App& app,const MatchRuntimeState& state,ClassicLanguage language) {
 const bool rtl=is_classic_rtl(language);
 const int shift=rtl ? rtl_pitch_shift : 0;
 const bool preview_ht=app.extras.preview_period_banner() && app.extras.preview_match_stats();
 const auto glog=app.extras.build_goal_log_view(language,app.mod_manager.name_overrides(language),preview_ht);
 const int box_x=pitch_x+shift+36,box_y=pitch_y+12,box_w=pitch_w-72,box_h=glog.active ? 378 : 344;
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
 const UINT centered=DT_TOP|DT_CENTER|reading;
 const UINT wrapped=aligned|DT_WORDBREAK;

 ClassicPeriodBannerDecorInput pin{};
 pin.phase_kind=ClassicPeriodBannerPhaseKind::halftime;
 pin.suppress_extras_on_original_render_check=
  app.extras.render_check_active() &&
  app.extras.difficulty().id==agy::DifficultyProfileId::original;
 pin.preview_sample_stats=preview_ht;
 pin.home_goals=state.session.score ? state.session.score->left_goals : app.classic_flow.home_goals;
 pin.away_goals=state.session.score ? state.session.score->right_goals : app.classic_flow.away_goals;
 pin.stage0=app.classic_flow.original.stage<34u ? app.classic_flow.original.stage : std::uint8_t{0};
 pin.home_stats=app.classic_stats.teams[0];
 pin.away_stats=app.classic_stats.teams[1];
 compute_classic_team_avg_stamina(state,pin.home_avg_stamina,pin.away_avg_stamina);
 pin.home_set_pieces=(app.classic_stats.teams[0].shots>app.classic_stats.teams[0].shots_on_target)
  ? static_cast<std::uint16_t>(app.classic_stats.teams[0].shots-app.classic_stats.teams[0].shots_on_target)
  : std::uint16_t{0};
 pin.away_set_pieces=(app.classic_stats.teams[1].shots>app.classic_stats.teams[1].shots_on_target)
  ? static_cast<std::uint16_t>(app.classic_stats.teams[1].shots-app.classic_stats.teams[1].shots_on_target)
  : std::uint16_t{0};
 pin.sprite_pack=app.sprite_renderer ? &*app.sprite_renderer : nullptr;
 pin.language=language;
 const auto pview=build_classic_period_banner_decor_view(pin);

 fill(dc,box_x,box_y,box_w,box_h,ink);
 outline(dc,box_x,box_y,box_w,box_h,gold,2);
 outline(dc,box_x+3,box_y+3,box_w-6,box_h-6,RGB(78,128,148),1);
 fill(dc,pview.active_edge_on_right ? (box_x+box_w-6) : (box_x+3),box_y+4,3,std::max(8,box_h-8),gold);

 const auto ht=app.extras.build_halftime_briefing_view(
  state,app.classic_flow,language,app.mod_manager.name_overrides(language),preview_ht);
 const std::uint8_t stage=app.classic_flow.original.stage<34u ? app.classic_flow.original.stage : std::uint8_t{0};
 const std::uint8_t seen_story=state.random_memory.known[0xe4] ? state.random_memory.bytes[0xe4] : std::uint8_t{0};
 const std::wstring title=classic_halftime_commentary_text(stage,language);

 constexpr int pill_w=214;
 const int hdr_x=rtl ? (box_x+16+pill_w+10) : (box_x+16);
 const int hdr_w=std::max(160,box_w-32-pill_w-10);
 const int pill_x=rtl ? (box_x+16) : (box_x+box_w-16-pill_w);
 label(dc,title,hdr_x,box_y+10,hdr_w,26,18,gold,true,aligned,true);
 fill(dc,pill_x,box_y+10,pill_w,24,RGB(20,74,54));
 outline(dc,pill_x,box_y+10,pill_w,24,RGB(96,214,152),1);
 label(dc,ht.recovery_pill,pill_x+6,box_y+14,pill_w-12,18,12,RGB(196,255,214),true,centered,true);

 int body_y=box_y+42;
 if(const auto cutscene=classic_halftime_story_cutscene_id(stage,seen_story)) {
  label(dc,classic_story_cutscene_text(*cutscene,language),box_x+16,body_y,box_w-32,22,14,paper,true,aligned,true);
  body_y+=24;
 }
 const auto ms=app.extras.build_match_stats_summary(state,app.classic_stats,app.classic_flow,language,preview_ht);
 if(ms.active) {
  fill(dc,box_x+14,body_y,box_w-28,162,RGB(18,40,54));
  outline(dc,box_x+14,body_y,box_w-28,162,RGB(78,118,136),1);
  render_classic_match_stats_table(dc,ms,box_x+24,body_y+5,box_w-48,26,false);
  body_y+=168;
 }
 if(glog.active) {
  render_classic_goal_log_strip(dc,glog,box_x+14,body_y,box_w-28,26);
  body_y+=32;
 }

 const COLORREF alert_bg=ht.has_fatigue_alert ? RGB(74,26,30) : RGB(18,62,48);
 const COLORREF alert_bd=ht.has_fatigue_alert ? RGB(236,98,98) : RGB(96,214,152);
 const COLORREF alert_fg=ht.has_fatigue_alert ? RGB(255,212,212) : RGB(196,255,216);
 fill(dc,box_x+14,body_y,box_w-28,28,alert_bg);
 outline(dc,box_x+14,body_y,box_w-28,28,alert_bd,1);
 label(dc,ht.fatigue_alert_line,box_x+22,body_y+5,box_w-44,18,13,alert_fg,true,centered,true);
 body_y+=34;

 if(pview.show_extras) {
  constexpr int fgap=8;
  const int fy=box_y+box_h-32,fw=box_w-28,fh=22;
  const int pw=(fw-fgap*2)/3;
  for(std::size_t col=0u;col<3u;++col) {
   const auto& fp=pview.footer_pills[col];
   const int px_f=box_x+14+static_cast<int>(col)*(pw+fgap);
   const COLORREF fbg=fp.primary ? RGB(24,78,62) : RGB(18,40,56);
   const COLORREF fbd=fp.primary ? gold : RGB(76,122,148);
   fill(dc,px_f,fy,pw,fh,fbg);
   outline(dc,px_f,fy,pw,fh,fbd,1);
   if(fp.primary)fill(dc,rtl ? (px_f+pw-3) : px_f,fy,3,fh,gold);
   label(dc,fp.full_text,px_f+4,fy+3,pw-8,fh-6,11,fp.primary ? gold : paper,fp.primary,centered,true);
  }
 } else {
  const auto hint=is_classic_tactics_active(app)
   ? std::wstring(classic_pick(language,
      L"Adjust formation, positions, or subs in the tactics panel, then select Continue.",
      L"عدّل الخطة أو المراكز أو التبديلات في لوحة التكتيك، ثم اختر متابعة.",
      L"右の戦術パネルでフォーメーション・配置・交代を設定し、「続ける」で再開します。"))
   : ht.coach_hint;
  label(dc,hint,box_x+16,body_y,box_w-32,36,14,RGB(197,220,206),false,wrapped,true);
 }
}
enum class ClassicWin32RenderLayer : std::uint8_t {
 all = 0,
 world_only = 1,
 ui_and_modals_only = 2
};

void draw_win32_action_menu_row(HDC dc,ClassicLanguage language,int panel_x,UINT aligned,
                                unsigned i,std::uint8_t action,ClassicActionMenuKind menu,bool selected,int y) {
 std::wstring item(classic_direction_label(static_cast<ClassicDirectionSlot>(i),language));
 item+=L"   ";
 item+=classic_action_label(menu,action,language);
 label(dc,classic_menu_item_text(item,selected,language),panel_x,y+static_cast<int>(i)*29,290,27,17,
       selected?RGB(147,72,20):ink,selected,aligned,true);
}

const ClassicSubPlayerCardRow* find_selected_win32_sub_row(const std::vector<ClassicSubPlayerCardRow>& v) noexcept {
 for(const auto& row:v)if(row.selected)return &row;
 return v.empty() ? nullptr : &v.front();
}

void draw_win32_clash_actor_box(HDC dc,const App& app,bool rtl,UINT aligned,UINT centered,
                                int sx,int clash_y,int side_w,int clash_h,
                                bool is_primary_box,bool port_left,
                                const std::wstring& badge,const std::wstring* stance,
                                const std::wstring& name,const std::wstring& stats,
                                const ClassicStoryPortraitSlotView& port) {
 const COLORREF bg=is_primary_box ? RGB(18,46,66) : RGB(56,26,34);
 const COLORREF bd=is_primary_box ? RGB(96,196,246) : RGB(236,118,112);
 fill(dc,sx,clash_y,side_w,clash_h,bg);
 outline(dc,sx,clash_y,side_w,clash_h,bd,1);
 const int p_sz=stance ? 58 : 56;
 const int px=port_left ? (sx+8) : (sx+side_w-8-p_sz);
 render_classic_story_portrait_card(dc,app,port,px,clash_y+(stance ? 10 : 9),p_sz);
 const int tx=port_left ? (px+p_sz+10) : (sx+8);
 const int tw=std::max(80,side_w-p_sz-26);
 if(stance) {
  const int st_w=std::min(112,tw/2);
  const int b_w=std::max(44,tw-st_w-6);
  const int b_x=rtl ? (tx+st_w+6) : tx;
  const int st_x=rtl ? tx : (tx+b_w+6);
  label(dc,badge,b_x,clash_y+8,b_w,16,11,is_primary_box ? RGB(142,218,255) : RGB(255,176,168),true,aligned,true);
  const COLORREF st_bg=is_primary_box ? RGB(22,74,98) : RGB(86,32,40);
  const COLORREF st_bd=is_primary_box ? RGB(96,196,246) : RGB(246,118,108);
  fill(dc,st_x,clash_y+7,st_w,17,st_bg);
  outline(dc,st_x,clash_y+7,st_w,17,st_bd,1);
  label(dc,*stance,st_x+3,clash_y+8,std::max(10,st_w-6),15,10,paper,true,centered,true);
  label(dc,name,tx,clash_y+28,tw,20,14,paper,true,aligned,true);
  label(dc,stats,tx,clash_y+51,tw,16,12,gold,false,aligned,true);
 } else {
  label(dc,badge,tx,clash_y+7,tw,16,11,is_primary_box ? RGB(142,218,255) : RGB(255,176,168),true,aligned,true);
  label(dc,name,tx,clash_y+25,tw,20,14,paper,true,aligned,true);
  label(dc,stats,tx,clash_y+47,tw,16,11,gold,false,aligned,true);
 }
}

inline ClassicPkTallyState win32_pk_pip_to_tally(ClassicPkPipKind pk) noexcept {
 return pk==ClassicPkPipKind::scored ? ClassicPkTallyState::scored
  : (pk==ClassicPkPipKind::missed ? ClassicPkTallyState::missed : ClassicPkTallyState::pending);
}

void draw_win32_pk_pip(HDC dc,const ClassicPenaltyScoreboardDecorView& ps_decor,
                       int px_p,int py_p,int pip_s,ClassicPkTallyState tst,bool is_active_slot) {
 const COLORREF pbg=tst==ClassicPkTallyState::scored ? RGB(22,82,56)
  : (tst==ClassicPkTallyState::missed ? RGB(96,28,34) : RGB(22,42,56));
 const COLORREF pbd=(tst==ClassicPkTallyState::pending && is_active_slot) ? gold
  : (tst==ClassicPkTallyState::scored ? RGB(96,224,152)
  : (tst==ClassicPkTallyState::missed ? RGB(240,108,104) : RGB(84,124,144)));
 const COLORREF pfg=tst==ClassicPkTallyState::scored ? RGB(190,255,212)
  : (tst==ClassicPkTallyState::missed ? RGB(255,196,196)
  : (is_active_slot ? gold : RGB(165,192,204)));
 fill(dc,px_p,py_p,pip_s,pip_s,pbg);
 outline(dc,px_p,py_p,pip_s,pip_s,pbd,1);
 if(tst==ClassicPkTallyState::scored) {
  disc(dc,px_p+pip_s/2,py_p+pip_s/2,6,pfg);
  disc(dc,px_p+pip_s/2,py_p+pip_s/2,2,pbg);
 } else if(tst==ClassicPkTallyState::pending && is_active_slot) {
  label(dc,ps_decor.active_pip_glyph,px_p+1,py_p+1,pip_s-2,pip_s-2,15,pfg,true,DT_CENTER|DT_TOP,true);
 } else {
  const wchar_t wdot_buf[2]={classic_pk_dot_glyph(tst),L'\0'};
  label(dc,std::wstring_view(wdot_buf,1u),px_p+1,py_p+2,pip_s-2,pip_s-4,14,pfg,true,DT_CENTER|DT_TOP,true);
 }
}
void render_layers_cards_and_modals(
 HDC dc,const App& app,const MatchRuntimeState& state,ClassicLanguage language,bool rtl,int pitch_left,bool ct2_viewport_active);
void render_layers_overlays_and_modals(
 HDC dc,const App& app,const MatchRuntimeState& state,ClassicLanguage language,bool rtl,int pitch_left,bool ct2_viewport_active);

void render_layers(HDC dc,const App& app,ClassicWin32RenderLayer layer) {
 if(app.practice_setup){if(layer!=ClassicWin32RenderLayer::ui_and_modals_only)render_practice_setup(dc,app);return;}
 if(app.practice || app.playback){
  if(layer!=ClassicWin32RenderLayer::ui_and_modals_only)render_practice(dc,app);
  if(layer!=ClassicWin32RenderLayer::world_only)render_pass_notice(dc,app,app.practice_language);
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
 const auto& state=app.classic_playback ? app.classic_playback->state()
  : (app.extras.replay_theater().active() && app.extras.replay_theater().displayed_state())
   ? *app.extras.replay_theater().displayed_state() : app.state;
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
 const auto lifecycle_text=classic_lifecycle_text(state.session,language);
 const ClassicCt2SceneKind ct2_scene=resolve_classic_ct2_scene(
  state,app.ct2_preview_scene,app.ct2_cinematic_enabled,app.story.active());
 const bool ct2_viewport_active=(ct2_scene!=ClassicCt2SceneKind::none) &&
  !(app.extras.render_check_active() &&
    app.extras.difficulty().id==agy::DifficultyProfileId::original &&
    !app.ct2_cinematic_enabled && app.ct2_preview_scene==ClassicCt2SceneKind::none);
 const int ct2_stage_h=(pitch_h*65)/100;
 if(layer!=ClassicWin32RenderLayer::ui_and_modals_only) {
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
 const auto clock_hud=app.extras.build_clock_hud(state,app.classic_flow,language);
 const bool goal_pulse=app.extras.goal_fx().active();
 const COLORREF pulse_col=(app.extras.goal_fx().border_pulse_phase()==0u) ? gold : RGB(255,248,192);
 if(!goal_pulse && app.extras.difficulty().id!=agy::DifficultyProfileId::original) {
  fill(dc,rtl ? (width-3) : 0,0,3,116,gold);
  fill(dc,0,116,width,2,gold);
 }
 if(goal_pulse) {
  const int sx_b=rtl ? 465 : 630;
  fill(dc,0,114,width,4,pulse_col);
  outline(dc,sx_b,22,210,52,pulse_col,2);
  const auto gflash=build_classic_scoreboard_goal_flash(
   state,true,app.extras.goal_fx().border_pulse_phase(),
   language,app.mod_manager.name_overrides(language));
  const auto glay=compute_classic_scoreboard_flash_layout(sx_b,24,210,50,118);
  const COLORREF fbg=(gflash.pulse_phase==0u) ? RGB(156,34,38) : RGB(212,148,32);
  const COLORREF ffg=(gflash.pulse_phase==0u) ? RGB(255,238,176) : ink;
  fill(dc,glay.shimmer_left.x,glay.shimmer_left.y,glay.shimmer_left.w,glay.shimmer_left.h,pulse_col);
  fill(dc,glay.shimmer_right.x,glay.shimmer_right.y,glay.shimmer_right.w,glay.shimmer_right.h,pulse_col);
  fill(dc,glay.badge_rect.x,glay.badge_rect.y,glay.badge_rect.w,glay.badge_rect.h,fbg);
  outline(dc,glay.badge_rect.x,glay.badge_rect.y,glay.badge_rect.w,glay.badge_rect.h,pulse_col,1);
  label(dc,gflash.flash_badge,glay.badge_rect.x+4,glay.badge_rect.y+2,glay.badge_rect.w-8,glay.badge_rect.h-4,11,ffg,true,centered,true);
  fill(dc,glay.ribbon_rect.x,glay.ribbon_rect.y,glay.ribbon_rect.w,glay.ribbon_rect.h,RGB(18,46,64));
  outline(dc,glay.ribbon_rect.x,glay.ribbon_rect.y,glay.ribbon_rect.w,glay.ribbon_rect.h,pulse_col,1);
  label(dc,gflash.scorer_ribbon,glay.ribbon_rect.x+6,glay.ribbon_rect.y+3,glay.ribbon_rect.w-12,glay.ribbon_rect.h-6,12,pulse_col,true,centered,true);
 }
 label(dc,score,rtl ? 465 : 630,24,210,50,36,goal_pulse ? gold : paper,true,centered);
 const auto audio_pill=app.extras.build_audio_status_pill(app.audio_mixer,language);
 if(audio_pill.active) {
  const int mp_x=(rtl ? 465 : 630)+36;
  fill(dc,mp_x,78,138,24,RGB(132,32,36));
  outline(dc,mp_x,78,138,24,gold,1);
  label(dc,audio_pill.label,mp_x+6,80,126,20,13,gold,true,centered,true);
 }
 if(!clock_hud.period_phase_label.empty()) {
  const int ph_x=rtl ? 314 : 484,ph_w=136;
  const COLORREF ph_bg=(clock_hud.shootout || clock_hud.added_or_ot) ? RGB(132,32,36) : RGB(24,56,74);
  fill(dc,ph_x,28,ph_w,24,ph_bg);
  outline(dc,ph_x,28,ph_w,24,gold,1);
  label(dc,clock_hud.period_phase_label,ph_x+6,30,ph_w-12,20,12,gold,true,centered,true);
  if(clock_hud.tie_breaker_active && !clock_hud.tie_breaker_label.empty()) {
   fill(dc,ph_x,56,ph_w,22,RGB(68,52,16));
   outline(dc,ph_x,56,ph_w,22,gold,1);
   label(dc,clock_hud.tie_breaker_label,ph_x+6,58,ph_w-12,18,11,RGB(255,232,138),true,centered,true);
  }
 }
 const bool show_clock_pill=clock_hud.urgent || clock_hud.added_or_ot || clock_hud.shootout;
 if(show_clock_pill) {
  const int pill_x=rtl ? 36 : 876,pill_w=270;
  const COLORREF pill_bg=(clock_hud.urgent || clock_hud.shootout) ? RGB(132,32,36) : RGB(132,84,20);
  fill(dc,pill_x,32,pill_w,46,pill_bg);
  outline(dc,pill_x,32,pill_w,46,gold,1);
  if(!clock_hud.badge_label.empty()) {
   label(dc,clock_hud.badge_label,pill_x+8,82,pill_w-16,20,13,gold,true,centered,true);
  }
 }
 auto clock_state=state;
 if(app.extras.preview_urgent_clock())clock_state.session.current.clock.remaining=clock_hud.remaining;
 label(dc,classic_hud_clock_text(clock_state,language),rtl ? 40 : 880,38,260,40,21,
       paper,true,show_clock_pill ? centered : (DT_RIGHT|DT_TOP|reading));
  if(!goal_pulse && app.extras.difficulty().id!=agy::DifficultyProfileId::original) {
   fill(dc,rtl ? (width-3) : 0,0,3,116,gold);
   fill(dc,0,116,width,2,gold);
  }
  if(ct2_viewport_active) {
   fill(dc,pitch_left,pitch_y,pitch_w,pitch_h,RGB(8,20,60));
   outline(dc,pitch_left,pitch_y,pitch_w,pitch_h,paper,3);
   ClassicCt2StageInput ct2_in{};
   ct2_in.scene=ct2_scene;
   ct2_in.right_to_left=rtl;
   ct2_in.home_possession=(field.side==0u);
   ct2_in.stage0=app.classic_flow.original.stage<34u ? app.classic_flow.original.stage : std::uint8_t{0};
   if(state.session.experience && state.session.experience->opponent_stage<34u) {
    ct2_in.stage0=state.session.experience->opponent_stage;
   }
   ct2_in.anim_tick=app.sprite_anim_tick;
   ct2_in.sprite_pack=app.sprite_renderer ? &*app.sprite_renderer : nullptr;
   ct2_in.actor_id=field.ball_owner<22u ? field.ball_owner : std::uint8_t{10u};
   ct2_in.opponent_id=field.side==0u ? std::uint8_t{20u} : std::uint8_t{10u};
   ct2_in.actor_type=field.roster[ct2_in.actor_id].type;
   ct2_in.opponent_type=field.roster[ct2_in.opponent_id].type;
   ct2_in.home_score=state.session.score ? state.session.score->left_goals : std::uint8_t{0u};
   ct2_in.away_score=state.session.score ? state.session.score->right_goals : std::uint8_t{0u};
   ct2_in.clock_remaining=state.session.current.clock.remaining;
   {
    const auto ct2_ball=match_ball_view(state);
    ct2_in.ball_x=ct2_ball.x;
    ct2_in.ball_y=ct2_ball.y;
   }
   ct2_in.beat_pending=is_placeholder_presentation_pending(state.session);
   ct2_in.beat_progress_pct=app.ct2_beat.progress_pct();
   const auto ct2_surf=render_classic_ct2_cinematic_stage(ct2_in);
   if(!ct2_surf.empty()) {
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth=ct2_surf.width;
    bmi.bmiHeader.biHeight=-ct2_surf.height;
    bmi.bmiHeader.biPlanes=1;
    bmi.bmiHeader.biBitCount=32;
    bmi.bmiHeader.biCompression=BI_RGB;
    const int old_mode=SetStretchBltMode(dc,COLORONCOLOR);
    StretchDIBits(dc,pitch_left+3,pitch_y+3,pitch_w-6,std::max(80,ct2_stage_h-3),
                  0,0,ct2_surf.width,ct2_surf.height,ct2_surf.data(),&bmi,DIB_RGB_COLORS,SRCCOPY);
    SetStretchBltMode(dc,old_mode);
   }
  } else {
   fill(dc,pitch_left,pitch_y,pitch_w,pitch_h,grass);
   outline(dc,pitch_left,pitch_y,pitch_w,pitch_h,goal_pulse ? pulse_col : paper,goal_pulse ? 4 : 3);
   if(goal_pulse) {
    outline(dc,pitch_left+4,pitch_y+4,pitch_w-8,pitch_h-8,gold,2);
   }
   if(app.sprite_renderer) {
    render_classic_sprite_pitch(dc,app,state,pitch_left+3,pitch_y+3,pitch_w-6,pitch_h-6,rtl);
   } else {
    for(int x=0;x<10;x+=2)fill(dc,pitch_left+x*pitch_w/10,pitch_y,pitch_w/10,pitch_h,RGB(39,113,77));
    outline(dc,pitch_left,pitch_y,pitch_w,pitch_h,paper,3);fill(dc,pitch_left+pitch_w/2-1,pitch_y,3,pitch_h,paper);
    outline(dc,pitch_left,pitch_y+142,115,196,paper,3);outline(dc,pitch_left+pitch_w-115,pitch_y+142,115,196,paper,3);
    const auto old_brush=SelectObject(dc,GetStockObject(NULL_BRUSH));const auto pen=CreatePen(PS_SOLID,3,paper);const auto old_pen=SelectObject(dc,pen);
    Ellipse(dc,pitch_left+pitch_w/2-55,pitch_y+pitch_h/2-55,pitch_left+pitch_w/2+55,pitch_y+pitch_h/2+55);
    SelectObject(dc,old_pen);SelectObject(dc,old_brush);DeleteObject(pen);
    const auto draw_keeper=[&](std::uint8_t id,unsigned wx,unsigned wy,COLORREF fill_color) {
     const auto sx=player_x(wx),sy=py(wy);
     if(id==field.ball_owner)disc(dc,sx,sy,16,gold);
     disc(dc,sx,sy,12,fill_color);
     label(dc,L"GK",sx-12,sy-9,24,20,11,RGB(255,255,255),true,centered);
    };
    draw_keeper(0u,50u,state.home_keeper_y.value_or(128u),RGB(42,168,128));
    draw_keeper(11u,205u,128u,RGB(190,96,180));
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
   }
  }
  {
   const int saved_pitch_dc=SaveDC(dc);
   IntersectClipRect(dc,pitch_left,pitch_y,pitch_left+pitch_w,pitch_y+pitch_h);
   {
   const auto spsv=build_classic_set_piece_selector_view(state,language,app.preview_restart_kind);
   if(!ct2_viewport_active && spsv.active && !app.duel_cutin.active() && !app.extras.preview_action_menu() &&
     !app.extras.preview_pk_shootout() && !app.extras.frontend_active() &&
     !app.extras.mod_browser().active() && !app.extras.save_browser().active() &&
     !app.extras.keybind_help().active() && !app.extras.stats_drawer().active() &&
     !app.extras.settings_card().active() && !app.extras.campaign_loop().intro_active()) {
   auto project_pt=[&](std::uint8_t wx,std::uint8_t wy) -> POINT {
    if(app.sprite_renderer) {
     ClassicViewportSpec spec{};
     spec.aspect=(app.aspect && *app.aspect==MatchDisplayAspect::wide)
      ? ClassicViewportAspect::aspect_16_9 : ClassicViewportAspect::aspect_4_3;
     spec.camera_mode=app.camera_mode;
     spec.render_scale=2;
     spec.rtl_hud=rtl;
     const auto ball=match_ball_view(state);
     const std::uint16_t focus_x_8_8=app.has_smoothed_follow_x
      ? app.smoothed_follow_x_8_8
      : ((ball.x>=48u && ball.x<=209u)
       ? static_cast<std::uint16_t>(static_cast<std::uint16_t>(ball.x)<<8u)
       : static_cast<std::uint16_t>(128u<<8u));
     const auto vp=ClassicPitchViewport::create(spec,focus_x_8_8);
     const auto pt=vp.project_8_8(static_cast<std::uint16_t>(unsigned(wx)<<8u),
                                  static_cast<std::uint16_t>(unsigned(wy)<<8u));
     return POINT{
      pitch_left+3+pt.x*(pitch_w-6)/std::max(1,vp.canvas_width),
      pitch_y+3+pt.y*(pitch_h-6)/std::max(1,vp.canvas_height)
     };
    }
    return POINT{px(wx)+(rtl ? rtl_pitch_shift : 0),py(wy)};
   };
   const POINT p0=project_pt(spsv.from_x,spsv.from_y);
   const POINT p1=project_pt(spsv.to_x,spsv.to_y);
   const int ctrl_x=(p0.x+p1.x)/2;
   const int ctrl_y=std::max<int>(pitch_y+20,static_cast<int>(std::min(p0.y,p1.y))-24);
   for(int s=1;s<=10;++s) {
    const float t=static_cast<float>(s)/11.0f;
    const float u=1.0f-t;
    const int ax=static_cast<int>(u*u*static_cast<float>(p0.x)+2.0f*u*t*static_cast<float>(ctrl_x)+t*t*static_cast<float>(p1.x));
    const int ay=static_cast<int>(u*u*static_cast<float>(p0.y)+2.0f*u*t*static_cast<float>(ctrl_y)+t*t*static_cast<float>(p1.y));
    fill(dc,ax-2,ay-2,4,4,(s%2==0) ? gold : RGB(72,224,255));
   }
   if(p1.x>=pitch_left+14 && p1.x<=pitch_left+pitch_w-14 && p1.y>=pitch_y+14 && p1.y<=pitch_y+pitch_h-14) {
    outline(dc,p1.x-20,p1.y-20,40,40,gold,2);
    outline(dc,p1.x-15,p1.y-15,30,30,RGB(72,224,255),2);
   }
  }
 }
 render_classic_pass_target_highlight(dc,app,state,language,pitch_left);
  render_classic_pitch_zone_wireframes(dc,app,language,pitch_left);
  if(!ct2_viewport_active &&
     !app.extras.preview_story_cutscene() &&
     !app.extras.campaign_loop().intro_active() &&
     !app.story.active() &&
     !app.extras.frontend_active() &&
     !app.codex_open &&
     !is_classic_tactics_active(app) &&
     !app.extras.preview_tactics() &&
     !app.extras.preview_subs() &&
     !app.extras.save_browser().active() &&
     !app.extras.replay_theater().active() &&
     !app.extras.settings_card().active() &&
     !app.extras.keybind_help().active() &&
     !app.extras.preview_period_banner() &&
     !app.preview_kickoff &&
     !is_classic_result_overlay_active(app,state)) {
   render_classic_radar_minimap(dc,app,state,language,pitch_left);
  }
  render_classic_boss_carrier_halo_and_ticker(dc,app,state,language,pitch_left);
  if(saved_pitch_dc!=0)RestoreDC(dc,saved_pitch_dc);
 }
 }
 if(layer==ClassicWin32RenderLayer::world_only)return;
 if(ct2_viewport_active) {
  const auto pview=build_classic_ct2_bottom_panel_view(
   state,ct2_scene,language,
   app.sprite_renderer ? &*app.sprite_renderer : nullptr,
   app.mod_manager.name_overrides(language));
  if(pview.active) {
   const int px0=pitch_left+3,py0=pitch_y+ct2_stage_h,pw=pitch_w-6,ph=std::max(80,pitch_h-ct2_stage_h-3);
   fill(dc,px0,py0,pw,ph,RGB(6,14,42));
   fill(dc,px0,py0,pw,2,paper);
   const int rad_w=std::max(180,(pw*34)/100);
   const int cmd_w=std::max(260,pw-rad_w-8);
   const int rad_x=rtl ? (px0+pw-rad_w-2) : (px0+2);
   const int cmd_x=rtl ? (px0+2) : (rad_x+rad_w+6);
   const int box_y=py0+6,box_h=std::max(70,ph-8);

   // Classic Green Tactical Pitch Radar.
   fill(dc,rad_x,box_y,rad_w,box_h,RGB(16,82,42));
   for(int si=0;si<6;si+=2) {
    fill(dc,rad_x+si*rad_w/6,box_y,rad_w/6,box_h,RGB(22,102,52));
   }
   outline(dc,rad_x,box_y,rad_w,box_h,paper,2);
   outline(dc,rad_x+3,box_y+3,rad_w-6,box_h-6,RGB(176,226,192),1);
   const int rix=rad_x+10,riy=box_y+8,riw=std::max(30,rad_w-20),rih=std::max(24,box_h-16);
   fill(dc,rad_x+rad_w/2,box_y+4,2,box_h-8,RGB(216,242,224));
   outline(dc,rad_x+rad_w/2-12,box_y+box_h/2-12,24,24,RGB(202,236,214),1);
   outline(dc,rad_x+4,box_y+box_h/2-18,18,36,RGB(202,236,214),1);
   outline(dc,rad_x+rad_w-22,box_y+box_h/2-18,18,36,RGB(202,236,214),1);
   for(std::size_t mi=0u;mi<pview.radar_marker_count;++mi) {
    const auto& m=pview.radar_markers[mi];
    const int mx=rix+(static_cast<int>(m.norm_x)*riw)/1000;
    const int my=riy+(static_cast<int>(m.norm_y)*rih)/1000;
    const COLORREF mc=m.is_gk
     ? (m.is_home ? RGB(56,232,172) : RGB(244,126,214))
     : (m.is_home ? RGB(64,162,255) : RGB(242,84,78));
    fill(dc,mx-3,my-3,6,6,mc);
    if(m.is_carrier)outline(dc,mx-5,my-5,10,10,gold,1);
   }
   if(pview.has_ball) {
    const int bx=rix+(static_cast<int>(pview.ball_x)*riw)/1000;
    const int by=riy+(static_cast<int>(pview.ball_y)*rih)/1000;
    fill(dc,bx-4,by-4,8,8,ink);
    fill(dc,bx-3,by-3,6,6,RGB(255,255,255));
   }

   // Authentic Royal-Blue NES Double-Bordered Command & Play-by-Play Commentary Box.
   const COLORREF nes_blue=RGB(12,44,140),nes_dark=RGB(8,24,84);
   fill(dc,cmd_x,box_y,cmd_w,box_h,nes_blue);
   outline(dc,cmd_x,box_y,cmd_w,box_h,paper,2);
   outline(dc,cmd_x+4,box_y+4,cmd_w-8,box_h-8,paper,1);

   const int hdr_y=box_y+8;
   const int kx=rtl ? (cmd_x+cmd_w-26) : (cmd_x+10);
   fill(dc,kx,hdr_y+2,11,15,RGB(pview.actor_kit.jersey_primary.r,pview.actor_kit.jersey_primary.g,pview.actor_kit.jersey_primary.b));
   fill(dc,kx+11,hdr_y+2,5,15,RGB(pview.actor_kit.jersey_secondary.r,pview.actor_kit.jersey_secondary.g,pview.actor_kit.jersey_secondary.b));
   outline(dc,kx,hdr_y+2,16,15,paper,1);
   constexpr int chip_w=136;
   const int chip_x=rtl ? (cmd_x+10) : (cmd_x+cmd_w-10-chip_w);
   fill(dc,chip_x,hdr_y,chip_w,20,nes_dark);
   outline(dc,chip_x,hdr_y,chip_w,20,gold,1);
   label(dc,pview.mode_chip,chip_x+4,hdr_y+2,chip_w-8,16,11,gold,true,centered,true);
   const int info_x=rtl ? (chip_x+chip_w+8) : (kx+22);
   const int info_w=std::max(140,cmd_w-48-chip_w);
   label(dc,pview.actor_name+L"  \u00B7  "+pview.lv_guts_badge,info_x,hdr_y+1,info_w,20,13,paper,true,aligned,true);

   const int grid_y=box_y+34,grid_h=28,gap=6;
   const int cell_w=(cmd_w-20-gap*3)/4;
   for(std::size_t ci=0u;ci<4u;++ci) {
    const std::size_t li=rtl ? (3u-ci) : ci;
    const bool sel=(li==pview.selected_cmd);
    const int cx=cmd_x+10+static_cast<int>(ci)*(cell_w+gap);
    fill(dc,cx,grid_y,cell_w,grid_h,sel ? RGB(28,78,206) : nes_dark);
    outline(dc,cx,grid_y,cell_w,grid_h,sel ? gold : RGB(156,192,248),sel ? 2 : 1);
    std::wstring clbl(sel ? L"\u25B6 " : L"");
    clbl.append(pview.command_labels[li]);
    label(dc,clbl,cx+4,grid_y+5,cell_w-8,18,12,sel ? gold : paper,true,centered,true);
   }

   const int rule_y=box_y+68;
   fill(dc,cmd_x+10,rule_y,cmd_w-20,1,RGB(156,192,248));
   const int comm_y=rule_y+6;
   label(dc,pview.commentary_line1,cmd_x+12,comm_y,cmd_w-24,20,13,paper,true,aligned,true);
   if(box_y+box_h>=comm_y+42) {
    label(dc,pview.commentary_line2,cmd_x+12,comm_y+21,cmd_w-24,18,12,RGB(188,224,255),false,aligned,true);
   }
  }
 }
 if(!ct2_viewport_active) {
  const int saved_banner_dc=SaveDC(dc);
  IntersectClipRect(dc,pitch_left,pitch_y,pitch_left+pitch_w,pitch_y+pitch_h);
  render_classic_boss_moment_banner(dc,app,state,language,pitch_left);
  if(saved_banner_dc!=0)RestoreDC(dc,saved_banner_dc);
 }
 if(!ct2_viewport_active && (!app.paused || app.classic_playback) && is_placeholder_presentation_pending(state.session)) {
  const auto banner=classic_placeholder_banner(language);
  const int banner_width=banner.right-banner.left;
  fill(dc,banner.left,banner.top,banner_width,banner.bottom-banner.top,ink);
  label(dc,lifecycle_text?std::wstring_view(lifecycle_text->title):classic_banner_text(phase_banner,language),banner.left+10,banner.top+14,banner_width-20,36,24,paper,true,
        rtl ? aligned : centered);
 }
 const auto panel_title=lifecycle_text?lifecycle_text->title:keeper_outlet_pending ? classic_player_slot_text(field.ball_owner,language)+L" · "+classic_action_label(Menu::attack,1,language) :
                        editor_moving && editor_player ? classic_restart_editor_move_text(*editor_player,language) :
                        std::wstring(classic_banner_text(phase_banner,language));
 const auto restart_pill=app.extras.build_set_piece_restart_pill(state,app.classic_flow,language);
 if(restart_pill.active) {
  constexpr int rp_w=104,rp_h=24;
  const int rp_x=rtl ? panel_x : (panel_x+285-rp_w);
  const int pt_x=rtl ? (panel_x+rp_w+8) : panel_x;
  const COLORREF rp_bg=(restart_pill.kind==ClassicRestartPillKind::kickoff) ? RGB(22,82,56)
   : (restart_pill.kind==ClassicRestartPillKind::penalty) ? RGB(118,28,36)
   : (restart_pill.kind==ClassicRestartPillKind::corner || restart_pill.kind==ClassicRestartPillKind::free_kick)
    ? RGB(96,68,20) : RGB(20,62,86);
  const COLORREF rp_fg=(restart_pill.kind==ClassicRestartPillKind::kickoff) ? RGB(178,248,204)
   : (restart_pill.kind==ClassicRestartPillKind::goal_kick || restart_pill.kind==ClassicRestartPillKind::throw_in)
    ? RGB(166,236,248) : gold;
  fill(dc,rp_x,154,rp_w,rp_h,rp_bg);
  outline(dc,rp_x,154,rp_w,rp_h,rp_fg,1);
  label(dc,restart_pill.label,rp_x+4,157,rp_w-8,18,11,rp_fg,true,centered,true);
  label(dc,panel_title,pt_x,152,285-rp_w-8,52,21,ink,true,wrapped,true);
 } else {
  label(dc,panel_title,panel_x,152,285,52,23,ink,true,wrapped,true);
 }
 auto instructions=app.classic_playback ? chrome.replay_controls : controlled ? chrome.open_play_controls : chrome.menu_controls;
 if(!app.classic_playback && state.session.special_move_context && state.session.special_move_context->menu)
  instructions=state.session.special_move_context->menu->stage==SpecialMoveMenuStage::choosing?
   classic_special_move_help(language):std::wstring_view{};
 if(!app.classic_playback && editor_active)instructions=classic_restart_editor_help(phase_banner,language);
 if(!app.classic_playback && keeper_outlet_pending)instructions=L"";
 if(!app.classic_playback && state.session.phase==FieldSessionPhase::goal_celebration_pending)instructions=L"";
 if(!app.classic_playback && restart_options)instructions=classic_restart_editor_help(Banner::restart_editor_options,language);
 if(!app.classic_playback && is_classic_tactics_active(app))
  instructions=classic_pick(language,
   L"Up / Down  Select option\nLeft / Right  Change tactic\nZ  Confirm / Edit\nX  Back\nSpace  Pause",
   L"أعلى / أسفل  اختيار\nيمين / يسار  تغيير التكتيك\nZ  تأكيد / تعديل\nX  رجوع\nSpace  إيقاف مؤقت",
   L"上下  項目選択\n左右  戦術変更\nZ  決定・編集\nX  戻る\nSpace  一時停止");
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
 if(lifecycle_text && !is_classic_tactics_active(app))instructions=lifecycle_text->help;
 const auto sbv=is_classic_tactics_active(app)
  ? ClassicActionSidebarCardView{}
  : build_classic_action_sidebar_card_view(
   state,app.content,language,app.extras.preview_action_menu(),app.preview_special_picker);
 const bool sbv_rtl=sbv.right_to_left;
 label(dc,instructions,panel_x,205,285,sbv.active ? 105 : 140,18,ink,false,wrapped);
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
 if(is_classic_tactics_active(app)) {
  render_classic_tactics_panel(dc,app,state,language,panel_x,aligned);
 } else if(sbv.active && !lifecycle_text && !restart_tactics && !restart_options && !editor_options &&
           state.session.phase!=FieldSessionPhase::restart_foul_style_poll) {
  constexpr int sb_w=285;
  label(dc,sbv.header_title,panel_x,302,sb_w,20,14,ink,true,aligned,true);
  const int ctx_y=325,ctx_h=26;
  const COLORREF ctx_bd=(sbv.mode==ClassicActionSidebarMode::special_move_picker) ? gold : RGB(76,128,152);
  fill(dc,panel_x,ctx_y,sb_w,ctx_h,RGB(16,38,52));
  outline(dc,panel_x,ctx_y,sb_w,ctx_h,ctx_bd,1);
  constexpr int guts_w=92;
  const int ctx_x=sbv_rtl ? (panel_x+guts_w+8) : (panel_x+6);
  const int ctx_w=std::max(90,sb_w-guts_w-14);
  const int gx=sbv_rtl ? (panel_x+4) : (panel_x+sb_w-guts_w-4);
  label(dc,sbv.pitch_context_pill,ctx_x,ctx_y+4,ctx_w,18,12,
        (sbv.mode==ClassicActionSidebarMode::special_move_picker) ? gold : RGB(142,218,255),true,aligned,true);
  fill(dc,gx,ctx_y+3,guts_w,20,RGB(20,72,54));
  outline(dc,gx,ctx_y+3,guts_w,20,RGB(96,224,152),1);
  label(dc,sbv.carrier_guts_badge,gx+3,ctx_y+5,guts_w-6,16,11,RGB(196,255,214),true,centered,true);

  constexpr int row_top=356,row_h=28,row_stride=32;
  const std::size_t count=std::min<std::size_t>(sbv.pills.size(),6u);
  for(std::size_t idx=0u;idx<count;++idx) {
   const auto& p=sbv.pills[idx];
   const int ry=row_top+static_cast<int>(idx)*row_stride;
   const COLORREF rbg=p.selected
    ? (p.affordable ? RGB(26,72,58) : RGB(86,28,34))
    : (p.is_special ? RGB(46,24,34) : RGB(16,38,52));
   const COLORREF rbd=p.selected ? gold
    : (p.is_special ? RGB(214,132,92) : RGB(62,102,122));
   fill(dc,panel_x,ry,sb_w,row_h,rbg);
   outline(dc,panel_x,ry,sb_w,row_h,rbd,p.selected ? 2 : 1);
   if(p.selected || p.is_special) {
    const int acc_x=sbv_rtl ? (panel_x+sb_w-4) : (panel_x+1);
    const COLORREF acc_c=p.selected
     ? (p.affordable ? gold : RGB(240,108,104))
     : RGB(222,126,72);
    fill(dc,acc_x,ry+1,3,row_h-2,acc_c);
   }
   constexpr int cost_w=84;
   const int lbl_x=sbv_rtl ? (panel_x+cost_w+10) : (panel_x+8);
   const int lbl_w=std::max(90,sb_w-cost_w-18);
   const int cost_x=sbv_rtl ? (panel_x+5) : (panel_x+sb_w-cost_w-5);
   const std::wstring row_lbl=(p.selected ? L"\u25B6 " : L"  ")+p.label;
   label(dc,row_lbl,lbl_x,ry+5,lbl_w,row_h-10,12,p.selected ? gold : paper,p.selected,aligned,true);
   const COLORREF cbg=p.affordable ? RGB(20,66,48) : RGB(96,28,34);
   const COLORREF cbd=p.affordable ? RGB(92,208,144) : RGB(236,108,104);
   const COLORREF cfg=p.affordable ? RGB(192,252,212) : RGB(255,196,196);
   fill(dc,cost_x,ry+3,cost_w,row_h-6,cbg);
   outline(dc,cost_x,ry+3,cost_w,row_h-6,cbd,1);
   label(dc,p.cost_tag,cost_x+2,ry+5,cost_w-4,row_h-10,10,cfg,true,centered,true);
  }
  const int foot_y=row_top+static_cast<int>(count)*row_stride+2;
  fill(dc,panel_x,foot_y,sb_w,20,RGB(14,32,44));
  label(dc,sbv.footer_hint,panel_x+6,foot_y+2,sb_w-12,16,11,RGB(187,212,198),false,centered,true);
 } else if(!lifecycle_text && !restart_tactics && !restart_options && !editor_options &&
           build_classic_set_piece_selector_view(state,language,app.preview_restart_kind).active) {
  const auto spsv_sb=build_classic_set_piece_selector_view(state,language,app.preview_restart_kind);
  constexpr int sb_w=285;
  label(dc,spsv_sb.type_badge,panel_x,340,sb_w,20,14,ink,true,aligned,true);
  fill(dc,panel_x,364,sb_w,26,RGB(16,38,52));
  outline(dc,panel_x,364,sb_w,26,RGB(96,214,152),1);
  constexpr int own_w=78;
  const int tk_x=rtl ? (panel_x+own_w+8) : (panel_x+6);
  const int tk_w=std::max(100,sb_w-own_w-14);
  const int ox=rtl ? (panel_x+4) : (panel_x+sb_w-own_w-4);
  label(dc,spsv_sb.taker_pill,tk_x,368,tk_w,18,12,gold,true,aligned,true);
  fill(dc,ox,367,own_w,20,RGB(22,74,56));
  outline(dc,ox,367,own_w,20,RGB(96,224,152),1);
  label(dc,spsv_sb.owner_badge,ox+3,369,own_w-6,16,11,RGB(196,255,214),true,centered,true);
  fill(dc,panel_x,396,sb_w,58,RGB(16,38,52));
  outline(dc,panel_x,396,sb_w,58,gold,1);
  label(dc,spsv_sb.detail_line,panel_x+8,402,sb_w-16,20,11,paper,false,aligned,true);
  fill(dc,panel_x+6,426,sb_w-12,22,RGB(20,58,76));
  outline(dc,panel_x+6,426,sb_w-12,22,RGB(96,178,224),1);
  label(dc,spsv_sb.strategy_pill,panel_x+10,429,sb_w-20,16,11,RGB(187,232,226),true,centered,true);
 } else if(lifecycle_text) {
  for(std::size_t i=0;i<lifecycle_text->rows.size();++i)
   label(dc,lifecycle_text->rows[i],panel_x,355+static_cast<int>(i)*29,280,28,18,ink,false,aligned,true);
 } else if(restart_tactics) {
  label(dc,classic_restart_tactics_notice(language),panel_x,355,280,120,19,ink,false,wrapped);
 } else if(state.session.special_move_context && state.session.special_move_context->menu) {
  const auto& menu=*state.session.special_move_context->menu;
  if(menu.stage==SpecialMoveMenuStage::choosing) {
   const unsigned first=menu.chooser.cursor>4?menu.chooser.cursor-4u:0u;
   const auto end=std::min<unsigned>(static_cast<unsigned>(menu.chooser.special_options.size()+1u),first+6u);
   for(unsigned i=first;i<end;++i) {
    const bool selected=i==menu.chooser.cursor;
    label(dc,classic_menu_item_text(classic_special_move_label(i,language),selected,language),panel_x,
          355+static_cast<int>(i-first)*29,280,27,18,selected?RGB(147,72,20):ink,selected,aligned,true);
   }
  }
 } else if(restart_options && state.session.restart_options) {
  const auto selected=(state.session.restart_options->cursor&64u)?1u:0u;
  for(unsigned i=0;i<2;++i)
   label(dc,classic_menu_item_text(classic_restart_option_text(i==1,language),i==selected,language),
         panel_x,355+static_cast<int>(i)*34,280,30,19,i==selected?RGB(147,72,20):ink,i==selected,aligned);
 } else if(editor_options) {
  const auto selected=(state.session.area_special_cursor&64u)?1u:0u;
  for(unsigned i=0;i<2;++i)
   label(dc,classic_menu_item_text(classic_restart_editor_option_text(i==1,language),i==selected,language),
         panel_x,355+static_cast<int>(i)*34,280,30,19,i==selected?RGB(147,72,20):ink,i==selected,aligned);
 } else if(state.session.phase==FieldSessionPhase::restart_foul_style_poll) {
  const auto selected=(state.session.area_sequence_result&64u)?1u:0u;
  for(unsigned i=0;i<2;++i)
   label(dc,classic_menu_item_text(classic_restart_style_text(i,language),i==selected,language),
         panel_x,355+static_cast<int>(i)*34,280,30,19,i==selected?RGB(147,72,20):ink,i==selected,aligned);
 } else if((state.session.phase==FieldSessionPhase::human_action_menu || state.session.phase==FieldSessionPhase::restart_action_poll ||
     state.session.phase==FieldSessionPhase::restart_goal_foul_choice) && state.session.action){
  const auto& action=*state.session.action;
  if(const auto view=match_action_menu_view(state.session,*app.content.data)){
   const auto& choices=view->directions;
   for(unsigned i=0;i<4;++i){
    const bool selected=(action.cursor&128u) && (action.cursor&3u)==i;
    draw_win32_action_menu_row(dc,language,panel_x,aligned,i,choices[i],view->kind,selected,355);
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
    const auto pid=candidates->ids[i];
    const auto ptype=field.roster[std::min<std::size_t>(pid,21u)].type;
    const auto entry=classic_roster_entry_text(pid,classic_player_type_name(ptype,language,app.mod_manager.name_overrides(language)),language);
    label(dc,classic_menu_item_text(entry,selected,language),
          panel_x,(one_two?355:446)+static_cast<int>(i)*27,270,25,17,selected?RGB(147,72,20):ink,selected,aligned);
   }
  }
  if(one_two && (!candidates || !candidates->count))
   label(dc,classic_action_label(Menu::attack,255,language),panel_x,355,270,25,17,ink,false,aligned);
 } else if(state.session.phase==FieldSessionPhase::keeper_presentation_pending && state.session.current.field.side==11 && state.session.action && state.session.action->menu_route==4 && app.content.data->action_menu && app.content.data->action_menu->keeper_directions) {
  const auto& choices=*app.content.data->action_menu->keeper_directions;
  for(unsigned i=0;i<4;++i){
   const bool selected=(state.session.action->cursor&128u) && (state.session.action->cursor&3u)==i;
   draw_win32_action_menu_row(dc,language,panel_x,aligned,i,choices[i],Menu::keeper_save,selected,355);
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
     draw_win32_action_menu_row(dc,language,panel_x,aligned,i,action,id==0 ? Menu::area_keeper_defense : Menu::area_field_defense,selected,385);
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
    draw_win32_action_menu_row(dc,language,panel_x,aligned,i,action,Menu::field_defense,selected,385);
   }
   label(dc,chrome.confirm_each_choice_hint,panel_x,511,280,50,16,ink,false,wrapped);
  }
 }
 const bool modal_suppresses_rail=
  app.extras.settings_card().active() ||
  app.extras.keybind_help().active() ||
  app.extras.save_browser().active() ||
  app.extras.replay_theater().active() ||
  app.extras.mod_browser().active();
 ClassicWidescreenDecorInput wdec_in{};
 wdec_in.widescreen=app.aspect && *app.aspect==MatchDisplayAspect::wide;
 wdec_in.rebirth_enhanced=(app.extras.difficulty().id!=agy::DifficultyProfileId::original) || app.mod_manager.has_mod();
 wdec_in.open_play=open_play_player(state).has_value() && !app.extras.frontend_active();
 wdec_in.frontend_active=app.extras.frontend_active();
 wdec_in.suppress_mini_panels=modal_suppresses_rail;
 wdec_in.stage0=app.extras.frontend_active()
  ? app.extras.selected_campaign_stage()
  : (app.classic_flow.original.stage<34u ? app.classic_flow.original.stage : std::uint8_t{0});
 wdec_in.difficulty_id=app.extras.difficulty().id;
 wdec_in.difficulty_label=app.extras.difficulty_badge(language);
 wdec_in.shader_label=app.extras.shader_label(language);
 wdec_in.weather_kind=app.foundation.is_initialized()
  ? app.foundation.ecs().weather_state().kind
  : StadiumWeatherKind::clear;
 wdec_in.sprite_pack=app.sprite_renderer ? &*app.sprite_renderer : nullptr;
 wdec_in.language=language;
 const auto wdec=build_classic_widescreen_decor_view(wdec_in);
 const auto sp_lp=app.sp_runtime.build_level_panel_view(
  state,language,app.sp_runtime.level_panel_pinned());
 if(sp_lp.active && !is_classic_tactics_active(app) && !sbv.active &&
    !build_classic_set_piece_selector_view(state,language,app.preview_restart_kind).active &&
    !lifecycle_text && !restart_tactics && !restart_options && !editor_options &&
    !controlled && !app.classic_playback &&
    !(state.session.special_move_context && state.session.special_move_context->menu) &&
    !(state.session.phase>=FieldSessionPhase::human_action_menu &&
      state.session.phase<=FieldSessionPhase::field_contact_pending)) {
  constexpr int ly=354,lh=162,sb_w=285;
  fill(dc,panel_x,ly,sb_w,lh,RGB(16,38,52));
  outline(dc,panel_x,ly,sb_w,lh,gold,1);
  fill(dc,rtl ? (panel_x+sb_w-4) : (panel_x+1),ly+3,3,lh-6,gold);
  constexpr int lv_badge_w=86;
  const int lbx=rtl ? (panel_x+8) : (panel_x+sb_w-8-lv_badge_w);
  const int ltx=rtl ? (lbx+lv_badge_w+6) : (panel_x+10);
  const int ltw=std::max(72,sb_w-lv_badge_w-24);
  label(dc,sp_lp.title,ltx,ly+5,ltw,18,11,gold,true,aligned,true);
  fill(dc,lbx,ly+4,lv_badge_w,18,RGB(22,74,56));
  outline(dc,lbx,ly+4,lv_badge_w,18,RGB(110,235,168),1);
  label(dc,sp_lp.level_badge,lbx+3,ly+5,lv_badge_w-6,16,10,RGB(196,255,214),true,centered,true);
  const int lbar_x=panel_x+10,lbar_w=sb_w-20,lbar_y=ly+27,lbar_h=8;
  fill(dc,lbar_x,lbar_y,lbar_w,lbar_h,RGB(12,28,40));
  const int lfw=(lbar_w*static_cast<int>(sp_lp.xp_progress_permille))/1000;
  if(lfw>0) {
   const int lfx=rtl ? (lbar_x+lbar_w-lfw) : lbar_x;
   fill(dc,lfx,lbar_y,lfw,lbar_h,RGB(72,214,148));
  }
  outline(dc,lbar_x,lbar_y,lbar_w,lbar_h,RGB(86,148,172),1);
  label(dc,sp_lp.xp_line,panel_x+10,ly+38,sb_w-20,16,10,paper,false,aligned,true);
  label(dc,sp_lp.next_level_line,panel_x+10,ly+56,sb_w-20,16,10,RGB(178,228,248),false,aligned,true);
  for(std::size_t ri=0u;ri<sp_lp.rows.size() && ri<3u;++ri) {
   const int ry=ly+75+static_cast<int>(ri)*20;
   const auto& r=sp_lp.rows[ri];
   fill(dc,panel_x+8,ry,sb_w-16,18,r.highlighted ? RGB(22,68,52) : RGB(14,32,44));
   outline(dc,panel_x+8,ry,sb_w-16,18,r.highlighted ? gold : RGB(56,94,116),1);
   const std::wstring row_txt=rtl
    ? (r.value_text+L" : "+r.label)
    : (r.label+L": "+r.value_text);
   label(dc,row_txt,panel_x+12,ry+2,sb_w-24,14,10,r.highlighted ? gold : paper,r.highlighted,aligned,true);
  }
  label(dc,sp_lp.player_line,panel_x+10,ly+139,sb_w-20,15,9,RGB(176,204,218),false,centered,true);
 }
 if(!sp_lp.active && wdec.active && !is_classic_tactics_active(app) && !sbv.active &&
    !build_classic_set_piece_selector_view(state,language,app.preview_restart_kind).active &&
    !lifecycle_text && !restart_tactics && !restart_options && !editor_options &&
    !controlled && !app.classic_playback &&
    !(state.session.special_move_context && state.session.special_move_context->menu) &&
    !(state.session.phase>=FieldSessionPhase::human_action_menu &&
      state.session.phase<=FieldSessionPhase::field_contact_pending)) {
  constexpr int qy=354,qh=162,sb_w=285;
  const COLORREF qacc=RGB(wdec.accent_color.r,wdec.accent_color.g,wdec.accent_color.b);
  fill(dc,panel_x,qy,sb_w,qh,RGB(16,38,52));
  outline(dc,panel_x,qy,sb_w,qh,RGB(72,118,144),1);
  const int qew=static_cast<int>(wdec.active_edge_thickness_px);
  const int qex=wdec.active_edge_on_right ? (panel_x+sb_w-1-qew) : (panel_x+1);
  fill(dc,qex,qy+3,qew,qh-6,qacc);

  constexpr int stg_w=118;
  const int sp_x=rtl ? (panel_x+8) : (panel_x+sb_w-8-stg_w);
  const int sh_x=rtl ? (sp_x+stg_w+6) : (panel_x+10);
  const int sh_w=std::max(72,sb_w-stg_w-24);
  label(dc,wdec.stage_scout_header,sh_x,qy+6,sh_w,18,11,qacc,true,aligned,true);
  fill(dc,sp_x,qy+5,stg_w,20,RGB(52,46,20));
  outline(dc,sp_x,qy+5,stg_w,20,gold,1);
  label(dc,wdec.stage_pill,sp_x+3,qy+7,stg_w-6,16,10,gold,true,centered,true);
  fill(dc,panel_x+8,qy+30,sb_w-16,1,RGB(56,94,116));

  draw_win32_kit_chip(dc,panel_x+10,qy+40,11,6,14,wdec.display_left_kit,paper);
  draw_win32_kit_chip(dc,panel_x+sb_w-27,qy+40,11,6,14,wdec.display_right_kit,paper);
  fill(dc,panel_x+35,qy+37,sb_w-70,22,RGB(20,68,54));
  outline(dc,panel_x+35,qy+37,sb_w-70,22,RGB(96,214,152),1);
  label(dc,wdec.keeper_scout_badge,panel_x+39,qy+40,sb_w-78,16,11,RGB(192,250,214),true,centered,true);

  const int pgap=6,pw=(sb_w-20-pgap)/2;
  const int df_x=rtl ? (panel_x+10+pw+pgap) : (panel_x+10);
  const int fx_x=rtl ? (panel_x+10) : (panel_x+10+pw+pgap);
  fill(dc,df_x,qy+67,pw,22,RGB(48,42,18));
  outline(dc,df_x,qy+67,pw,22,gold,1);
  label(dc,wdec.difficulty_pill,df_x+3,qy+70,pw-6,16,10,gold,true,centered,true);
  fill(dc,fx_x,qy+67,pw,22,RGB(20,46,66));
  outline(dc,fx_x,qy+67,pw,22,RGB(96,178,214),1);
  label(dc,wdec.fx_env_chip,fx_x+3,qy+70,pw-6,16,10,RGB(188,236,252),true,centered,true);

  fill(dc,panel_x+10,qy+97,sb_w-20,54,RGB(12,28,40));
  outline(dc,panel_x+10,qy+97,sb_w-20,54,RGB(52,88,108),1);
  label(dc,wdec.context_pill,panel_x+14,qy+104,sb_w-28,40,11,paper,false,centered,true);
 }
 if(!app.password_ui.active) {
  const bool preview_ht_briefing=app.extras.preview_period_banner() && app.extras.preview_match_stats();
  const bool in_halftime_interval=preview_ht_briefing || app.classic_flow.stage==ClassicMatchFlowStage::interval ||
   (state.session.phase>=FieldSessionPhase::observed_period_display &&
    state.session.phase<=FieldSessionPhase::observed_interval_restart);
  const auto pbanner=app.extras.build_period_banner(state,app.classic_flow,language);
  if(is_classic_result_overlay_active(app,state))
   render_classic_result_overlay(dc,app,state,language);
  else if(in_halftime_interval)
   render_halftime_briefing_overlay(dc,app,state,language);
  else if(pbanner.active && !app.extras.build_penalty_shootout_view(
   state,app.classic_flow,language,app.mod_manager.name_overrides(language),&app.content).active) {
   const auto wkind=pbanner.is_shootout ? ClassicWhistleBannerKind::shootout
    : (pbanner.is_full_time ? ClassicWhistleBannerKind::full_time
       : (pbanner.is_extra_time ? ClassicWhistleBannerKind::extra_time : ClassicWhistleBannerKind::halftime));
   const auto pkind=pbanner.is_shootout ? ClassicPeriodBannerPhaseKind::pk_shootout
    : (pbanner.is_full_time ? ClassicPeriodBannerPhaseKind::full_time
       : (pbanner.is_extra_time
          ? (classic_period_number(state,app.classic_flow)>=4u ? ClassicPeriodBannerPhaseKind::extra_time_2 : ClassicPeriodBannerPhaseKind::extra_time_1)
          : ClassicPeriodBannerPhaseKind::halftime));
   ClassicPeriodBannerDecorInput pin{};
   pin.phase_kind=pkind;
   pin.suppress_extras_on_original_render_check=
    app.extras.render_check_active() &&
    app.extras.difficulty().id==agy::DifficultyProfileId::original;
   pin.preview_sample_stats=app.extras.preview_period_banner();
   pin.home_goals=state.session.score ? state.session.score->left_goals : app.classic_flow.home_goals;
   pin.away_goals=state.session.score ? state.session.score->right_goals : app.classic_flow.away_goals;
   pin.stage0=app.classic_flow.original.stage<34u ? app.classic_flow.original.stage : std::uint8_t{0};
   pin.home_stats=app.classic_stats.teams[0];
   pin.away_stats=app.classic_stats.teams[1];
   compute_classic_team_avg_stamina(state,pin.home_avg_stamina,pin.away_avg_stamina);
   pin.home_set_pieces=(app.classic_stats.teams[0].shots>app.classic_stats.teams[0].shots_on_target)
    ? static_cast<std::uint16_t>(app.classic_stats.teams[0].shots-app.classic_stats.teams[0].shots_on_target)
    : std::uint16_t{0};
   pin.away_set_pieces=(app.classic_stats.teams[1].shots>app.classic_stats.teams[1].shots_on_target)
    ? static_cast<std::uint16_t>(app.classic_stats.teams[1].shots-app.classic_stats.teams[1].shots_on_target)
    : std::uint16_t{0};
   pin.sprite_pack=app.sprite_renderer ? &*app.sprite_renderer : nullptr;
   pin.language=language;
   const auto pview=build_classic_period_banner_decor_view(pin);
   const auto wlay=compute_classic_whistle_banner_layout(pitch_left,pitch_y,pitch_w,rtl);
   const COLORREF acc_col=RGB(pview.accent_color.r,pview.accent_color.g,pview.accent_color.b);
   const COLORREF pill_bg=(wkind==ClassicWhistleBannerKind::full_time || wkind==ClassicWhistleBannerKind::shootout)
    ? RGB(108,28,36) : (wkind==ClassicWhistleBannerKind::extra_time ? RGB(78,56,18) : RGB(20,74,54));
   fill(dc,wlay.card.x,wlay.card.y,wlay.card.w,wlay.card.h,ink);
   outline(dc,wlay.card.x,wlay.card.y,wlay.card.w,wlay.card.h,gold,3);
   outline(dc,wlay.card.x+4,wlay.card.y+4,wlay.card.w-8,wlay.card.h-8,paper,1);
   fill(dc,wlay.accent_stripe.x,wlay.accent_stripe.y,wlay.accent_stripe.w,wlay.accent_stripe.h,acc_col);
   fill(dc,pview.active_edge_on_right ? (wlay.card.right()-6) : (wlay.card.x+3),
        wlay.card.y+4,3,std::max(8,wlay.card.h-8),gold);
   label(dc,pbanner.period_title,wlay.title_rect.x,wlay.title_rect.y,wlay.title_rect.w,wlay.title_rect.h,18,gold,true,aligned,true);
   fill(dc,wlay.whistle_pill.x,wlay.whistle_pill.y,wlay.whistle_pill.w,wlay.whistle_pill.h,pill_bg);
   outline(dc,wlay.whistle_pill.x,wlay.whistle_pill.y,wlay.whistle_pill.w,wlay.whistle_pill.h,acc_col,1);
   label(dc,pview.period_badge,wlay.whistle_pill.x+4,wlay.whistle_pill.y+3,wlay.whistle_pill.w-8,wlay.whistle_pill.h-6,11,paper,true,centered,true);
   draw_win32_kit_chip(dc,wlay.score_plaque.x-25,wlay.score_plaque.y+7,11,6,14,pview.display_left_kit,paper);
   draw_win32_kit_chip(dc,wlay.score_plaque.right()+8,wlay.score_plaque.y+7,11,6,14,pview.display_right_kit,paper);
   fill(dc,wlay.score_plaque.x,wlay.score_plaque.y,wlay.score_plaque.w,wlay.score_plaque.h,RGB(18,44,60));
   outline(dc,wlay.score_plaque.x,wlay.score_plaque.y,wlay.score_plaque.w,wlay.score_plaque.h,acc_col,1);
   label(dc,pview.score_banner_text,wlay.score_plaque.x+4,wlay.score_plaque.y+4,wlay.score_plaque.w-8,wlay.score_plaque.h-8,19,paper,true,centered,true);

   const std::uint8_t wh_hg=state.session.score ? state.session.score->left_goals : app.classic_flow.home_goals;
   const std::uint8_t wh_ag=state.session.score ? state.session.score->right_goals : app.classic_flow.away_goals;
   const auto wstrip=build_classic_whistle_stats_strip(
    state,wh_hg,wh_ag,
    app.classic_stats.teams[0].shots,app.classic_stats.teams[1].shots,
    app.classic_stats.teams[0].passes_completed,app.classic_stats.teams[1].passes_completed,
    language);
   {
    const int lw=(wlay.stamina_bar_rect.w*static_cast<int>(wstrip.display_left_stamina_pct))/100;
    fill(dc,wlay.stamina_bar_rect.x,wlay.stamina_bar_rect.y,lw,wlay.stamina_bar_rect.h,rtl ? away : home);
    fill(dc,wlay.stamina_bar_rect.x+lw,wlay.stamina_bar_rect.y,wlay.stamina_bar_rect.w-lw,wlay.stamina_bar_rect.h,rtl ? home : away);
    fill(dc,wlay.stamina_bar_rect.x+wlay.stamina_bar_rect.w/2-1,wlay.stamina_bar_rect.y-1,2,wlay.stamina_bar_rect.h+2,gold);
   }
   label(dc,pbanner.detail_line,wlay.detail_rect.x,wlay.detail_rect.y,wlay.detail_rect.w,wlay.detail_rect.h,13,RGB(187,212,198),false,centered,true);
   {
    constexpr int gap_p=8;
    const int pw_s=(wlay.stats_strip_rect.w-gap_p*2)/3;
    const std::array<std::wstring,3> pills{wstrip.shots_pill,wstrip.passes_pill,wstrip.stamina_pill};
    for(std::size_t pi=0u;pi<3u;++pi) {
     const std::size_t draw_idx=rtl ? (2u-pi) : pi;
     const int px_p=wlay.stats_strip_rect.x+static_cast<int>(pi)*(pw_s+gap_p);
     fill(dc,px_p,wlay.stats_strip_rect.y,pw_s,wlay.stats_strip_rect.h,RGB(18,44,60));
     outline(dc,px_p,wlay.stats_strip_rect.y,pw_s,wlay.stats_strip_rect.h,RGB(82,136,162),1);
     label(dc,pills[draw_idx],px_p+6,wlay.stats_strip_rect.y+5,pw_s-12,wlay.stats_strip_rect.h-10,12,
           draw_idx==2u ? RGB(188,242,214) : paper,true,centered,true);
    }
   }
   label(dc,pbanner.continue_hint,wlay.hint_rect.x,wlay.hint_rect.y,wlay.hint_rect.w,wlay.hint_rect.h,13,gold,true,centered,true);

   if(pview.show_extras) {
    const int sp_y=wlay.card.bottom()+6;
    const int sp_h=std::max(146,pitch_y+pitch_h-10-sp_y);
    fill(dc,wlay.card.x,sp_y,wlay.card.w,sp_h,ink);
    outline(dc,wlay.card.x,sp_y,wlay.card.w,sp_h,gold,2);
    fill(dc,pview.active_edge_on_right ? (wlay.card.right()-5) : (wlay.card.x+2),sp_y+3,3,std::max(8,sp_h-6),gold);

    const int sx=wlay.card.x+18,sw=wlay.card.w-36;
    constexpr int val_w=64;
    const int mid_x=sx+val_w+8,mid_w=std::max(120,sw-val_w*2-16);
    const COLORREF l_col=rtl ? away : home;
    const COLORREF r_col=rtl ? home : away;
    const int row_step=std::min(44,std::max(20,(sp_h-38)/5));
    for(std::size_t ri=0u;ri<5u;++ri) {
     const auto& sr=pview.stat_rows[ri];
     const int ry=sp_y+8+static_cast<int>(ri)*row_step;
     label(dc,sr.display_left_value,sx,ry,val_w,16,12,paper,true,centered,true);
     label(dc,sr.label,mid_x,ry,mid_w,15,11,RGB(196,222,212),false,centered,true);
     label(dc,sr.display_right_value,sx+sw-val_w,ry,val_w,16,12,paper,true,centered,true);
     const int by_bar=ry+16,bh_bar=5;
     const int lw=(sw*static_cast<int>(sr.display_left_pct))/100;
     fill(dc,sx,by_bar,lw,bh_bar,l_col);
     fill(dc,sx+lw,by_bar,sw-lw,bh_bar,r_col);
     fill(dc,sx+sw/2-1,by_bar-1,2,bh_bar+2,gold);
    }
    constexpr int fgap=8;
    const int fy=sp_y+sp_h-28,fh=22,pw=(sw-fgap*2)/3;
    for(std::size_t col=0u;col<3u;++col) {
     const auto& fp=pview.footer_pills[col];
     const int px_f=sx+static_cast<int>(col)*(pw+fgap);
     const COLORREF fbg=fp.primary ? RGB(24,78,62) : RGB(18,40,56);
     const COLORREF fbd=fp.primary ? gold : RGB(76,122,148);
     fill(dc,px_f,fy,pw,fh,fbg);
     outline(dc,px_f,fy,pw,fh,fbd,1);
     if(fp.primary)fill(dc,rtl ? (px_f+pw-3) : px_f,fy,3,fh,gold);
     label(dc,fp.full_text,px_f+4,fy+3,pw-8,fh-6,11,fp.primary ? gold : paper,fp.primary,centered,true);
    }
   }
  }
 }
 if(app.extras.difficulty().id!=agy::DifficultyProfileId::original && !modal_suppresses_rail) {
  const COLORREF lacc=RGB(wdec.accent_color.r,wdec.accent_color.g,wdec.accent_color.b);
  fill(dc,pitch_left,652,800,28,RGB(16,38,52));
  outline(dc,pitch_left,652,800,28,RGB(72,118,144),1);
  const int lew=static_cast<int>(wdec.active_edge_thickness_px);
  const int lex=wdec.active_edge_on_right ? (pitch_left+800-1-lew) : (pitch_left+1);
  fill(dc,lex,654,lew,24,lacc);
  constexpr int chip_w=104;
  const int chip_x=rtl ? (pitch_left+8) : (pitch_left+800-chip_w-8);
  const int txt_x=rtl ? (chip_x+chip_w+8) : (pitch_left+10);
  fill(dc,chip_x,656,chip_w,20,RGB(22,56,74));
  outline(dc,chip_x,656,chip_w,20,lacc,1);
  label(dc,wdec.aspect_chip,chip_x+3,658,chip_w-6,16,11,gold,true,DT_TOP|DT_CENTER|(rtl ? DT_RTLREADING : 0),true);
  const std::wstring row_summary=
   wdec.legend_rows[0].keycap+L" "+wdec.legend_rows[0].action+L"   |   "+
   wdec.legend_rows[1].keycap+L" "+wdec.legend_rows[1].action+L"   |   "+
   wdec.legend_rows[3].keycap+L" "+wdec.legend_rows[3].action;
  label(dc,row_summary,txt_x,656,800-chip_w-26,22,14,paper,false,aligned,true);
 } else if(app.extras.difficulty().id==agy::DifficultyProfileId::original) {
  label(dc,chrome.legend_line,pitch_left,654,800,24,17,ink,false,aligned);
 }
 if(ct2_viewport_active) {
  label(dc,classic_pick(language,
         L"[F8] Top-Down Pitch  |  [Ctrl+J] Scene JSON",
         L"[F8] \u0627\u0644\u0645\u0644\u0639\u0628 \u0627\u0644\u0639\u0644\u0648\u064A  |  [Ctrl+J] \u0644\u0642\u0637\u0629 JSON",
         L"[F8] \u4FEF\u77B0\u30D4\u30C3\u30C1  |  [Ctrl+J] JSON\u4FDD\u5B58"),
        pitch_left,688,780,24,15,RGB(71,94,82),false,aligned);
 } else {
  label(dc,chrome.placeholder_Subline,pitch_left,688,780,24,16,RGB(71,94,82),false,aligned);
 }
 {
  const bool legacy_render_check=
   app.extras.render_check_active() &&
   app.extras.difficulty().id==agy::DifficultyProfileId::original &&
   !app.perf_hud_visible &&
   !app.extras.goal_fx().preview_enabled() &&
   !app.extras.preview_period_banner() &&
   !app.extras.preview_pk_shootout();
  const UINT f_center=DT_TOP|DT_CENTER|(rtl ? DT_RTLREADING : 0);
  if(legacy_render_check) {
   const auto hk=app.extras.build_hotkey_footer_bar(language,app.audio_mixer.is_muted());
   const int f_x=36,f_y=718,f_w=width-72,f_h=28;
   fill(dc,f_x,f_y,f_w,f_h,ink);
   outline(dc,f_x,f_y,f_w,f_h,RGB(72,96,112),1);
   constexpr int gap=6;
   const int pill_w=(f_w-16-gap*5)/6;
   for(std::size_t col=0;col<6u;++col) {
    const int px_box=f_x+8+static_cast<int>(col)*(pill_w+gap);
    const bool hm=hk.pills[col].highlight_muted;
    fill(dc,px_box,f_y+3,pill_w,f_h-6,hm ? RGB(122,34,38) : RGB(22,48,64));
    outline(dc,px_box,f_y+3,pill_w,f_h-6,hm ? RGB(255,196,86) : RGB(86,120,136),1);
    label(dc,hk.pills[col].full_text,px_box+4,f_y+5,pill_w-8,f_h-10,12,
          hm ? RGB(255,228,162) : RGB(218,236,226),true,f_center,true);
   }
  } else {
   const auto footer_sb=app.extras.build_campaign_stage_badge(state,app.classic_flow,language);
   const auto tactics_k=ClassicKeybindHelpOverlay::format_physical_key_name(
    app.extras.custom_keybinds().tactics_vk,language);
   const auto tb=build_classic_footer_toolbar(
    language,footer_sb.badge_text,tactics_k,
    app.audio_mixer.is_muted(),app.perf_hud_visible);
   const auto tlay=compute_classic_footer_toolbar_layout(36,718,width-72,28,rtl);
   fill(dc,tlay.bar_rect.x,tlay.bar_rect.y,tlay.bar_rect.w,tlay.bar_rect.h,ink);
   outline(dc,tlay.bar_rect.x,tlay.bar_rect.y,tlay.bar_rect.w,tlay.bar_rect.h,RGB(72,96,112),1);
   if(app.extras.difficulty().id!=agy::DifficultyProfileId::original) {
    fill(dc,rtl ? (tlay.bar_rect.right()-4) : (tlay.bar_rect.x+1),tlay.bar_rect.y+2,3,tlay.bar_rect.h-4,gold);
   }
   fill(dc,tlay.stage_rect.x,tlay.stage_rect.y,tlay.stage_rect.w,tlay.stage_rect.h,RGB(22,74,56));
   outline(dc,tlay.stage_rect.x,tlay.stage_rect.y,tlay.stage_rect.w,tlay.stage_rect.h,gold,1);
   label(dc,tb.stage_badge,tlay.stage_rect.x+4,tlay.stage_rect.y+3,tlay.stage_rect.w-8,tlay.stage_rect.h-6,11,
         RGB(196,255,214),true,f_center,true);
   for(std::size_t col=0u;col<7u;++col) {
    const auto& pr=tlay.pill_rects[col];
    const auto& pill=tb.pills[col];
    const COLORREF pbg=pill.highlight_muted ? RGB(122,34,38)
     : (pill.highlight_hud ? RGB(20,76,66) : RGB(22,48,64));
    const COLORREF pbd=pill.highlight_muted ? RGB(255,196,86)
     : (pill.highlight_hud ? RGB(110,235,168) : RGB(86,120,136));
    const COLORREF pfg=pill.highlight_muted ? RGB(255,228,162)
     : (pill.highlight_hud ? RGB(190,255,212) : RGB(218,236,226));
    fill(dc,pr.x,pr.y,pr.w,pr.h,pbg);
    outline(dc,pr.x,pr.y,pr.w,pr.h,pbd,1);
    label(dc,pill.full_text,pr.x+4,pr.y+3,pr.w-8,pr.h-6,11,pfg,true,f_center,true);
   }
  }
 }
 if(app.recording)label(dc,chrome.checkpoint_hint,panel_x,627,290,28,17,ink,false,aligned);
 if(!app.classic_playback && !is_classic_tactics_active(app) && !app.paused && !modal_suppresses_rail && !app.extras.frontend_active())render_classic_stamina_card(dc,app,state,language,panel_x);
 if(app.classic_playback) {
  const auto& replay=*app.classic_playback;
  const auto status_banner=state.last_sequence==replay.last_sequence() ? Banner::replay_ended :
                            replay.playing() ? Banner::replay_playing : Banner::replay_paused;
  const auto status=app.problem.empty() ? std::wstring(classic_banner_text(status_banner,language))+L"\n"+
                    classic_replay_step_text(state.last_sequence,replay.last_sequence(),language) : app.problem;
  label(dc,status,panel_x,570,285,64,18,ink,true,wrapped);
 } else if(app.paused && !app.story.active() && !app.extras.replay_theater().active() &&
           !app.extras.keybind_help().active() && !app.extras.stats_drawer().active() &&
           !app.extras.settings_card().active() && !app.extras.mod_browser().active() &&
           !app.extras.save_browser().active() && !app.extras.frontend_active() &&
           !app.preview_kickoff &&
           !app.extras.campaign_loop().intro_active()){
  const int pause_x=pitch_left+(pitch_w-520)/2;
  const bool legacy_pause_render_check=
   app.extras.render_check_active() &&
   app.extras.difficulty().id==agy::DifficultyProfileId::original &&
   !app.perf_hud_visible &&
   !app.mod_manager.has_mod() &&
   !app.preview_pause_menu;
  if(legacy_pause_render_check) {
   fill(dc,pause_x,280,520,184,ink);outline(dc,pause_x,280,520,184,gold,3);
   const auto pause_sb=app.extras.build_campaign_stage_badge(state,app.classic_flow,language);
   constexpr int psb_w=150;
   const int psb_x=rtl ? (pause_x+20) : (pause_x+520-20-psb_w);
   fill(dc,psb_x,298,psb_w,22,RGB(22,74,56));
   outline(dc,psb_x,298,psb_w,22,gold,1);
   label(dc,pause_sb.badge_text,psb_x+4,301,psb_w-8,16,11,RGB(196,255,214),true,centered,true);
   const int ph_x=rtl ? (pause_x+20+psb_w+10) : (pause_x+24);
   const int ph_w=472-psb_w-10;
   if(app.problem.empty() && app.extras.focus_loss_paused()) {
    const auto [ftitle,fhelp]=ClassicHostOfflineExtras::focus_loss_pause_texts(language);
    label(dc,ftitle,ph_x,295,ph_w,38,22,gold,true,aligned,true);
    label(dc,fhelp,pause_x+24,342,472,74,17,paper,false,centered|DT_WORDBREAK,true);
   } else {
    const auto status_banner=app.problem.empty() ? Banner::paused : Banner::play_stopped;
    label(dc,classic_banner_text(status_banner,language),ph_x,295,ph_w,36,24,paper,true,aligned,true);
    auto message=app.checkpoint_message;
    if(!app.problem.empty()) {
     if(!message.empty())message+=L"\n";
     message+=app.problem;
    }
    if(message.empty())message=classic_pause_text(language).resume_help;
    label(dc,message,pause_x+24,340,472,76,17,paper,false,wrapped);
   }
   {
    const auto pcfg=app.extras.build_pause_config_strip(state,app.classic_flow,app.audio_mixer,language);
    constexpr int cfg_gap=6;
    const int cfg_w=(480-cfg_gap*3)/4;
    for(std::size_t col=0u;col<4u;++col) {
     const int cx_p=pause_x+20+static_cast<int>(col)*(cfg_w+cfg_gap);
     const std::size_t logical_idx=rtl ? (3u-col) : col;
     const bool is_muted_pill=(logical_idx==2u && pcfg.audio_muted);
     const COLORREF cbg=is_muted_pill ? RGB(118,32,36) : RGB(22,48,64);
     const COLORREF cbd=is_muted_pill ? RGB(255,196,86) : RGB(86,120,136);
     const COLORREF cfg=is_muted_pill ? RGB(255,228,162) : RGB(204,236,222);
     fill(dc,cx_p,428,cfg_w,22,cbg);
     outline(dc,cx_p,428,cfg_w,22,cbd,1);
     label(dc,pcfg.display_pills[col],cx_p+4,430,cfg_w-8,18,11,cfg,true,centered,true);
    }
   }
  } else {
   const auto pause_sb=app.extras.build_campaign_stage_badge(state,app.classic_flow,language);
   const auto pcfg=app.extras.build_pause_config_strip(state,app.classic_flow,app.audio_mixer,language);
   const auto [ftitle,fhelp]=ClassicHostOfflineExtras::focus_loss_pause_texts(language);
   std::wstring custom_msg=app.checkpoint_message;
   if(!app.problem.empty()) {
    if(!custom_msg.empty())custom_msg+=L" · ";
    custom_msg+=app.problem;
   }
   ClassicPauseMenuBuildInput pbi{};
   pbi.flow_stage=app.classic_flow.stage;
   pbi.flow_period=app.classic_flow.period;
   pbi.stage_badge=pause_sb.badge_text;
   pbi.difficulty_label=pcfg.difficulty_label;
   pbi.shader_label=pcfg.shader_label;
   pbi.sound_label=pcfg.sound_label;
   pbi.focus_loss_title=std::wstring(ftitle);
   pbi.focus_loss_help=std::wstring(fhelp);
   pbi.custom_message=custom_msg;
   pbi.audio_muted=pcfg.audio_muted;
   pbi.focus_loss=app.extras.focus_loss_paused();
   pbi.play_stopped=!app.problem.empty();
   pbi.selected_index=app.pause_menu_cursor;
   pbi.active=true;
   const auto pmv=build_classic_pause_menu_overlay_view(state,pbi,language);

   constexpr int pw=520,ph=240,py=220;
   fill(dc,pause_x,py,pw,ph,ink);
   outline(dc,pause_x,py,pw,ph,gold,3);
   outline(dc,pause_x+3,py+3,pw-6,ph-6,paper,1);

   constexpr int psb_w=156;
   const int psb_x=rtl ? (pause_x+16) : (pause_x+pw-16-psb_w);
   fill(dc,psb_x,py+12,psb_w,20,RGB(22,74,56));
   outline(dc,psb_x,py+12,psb_w,20,gold,1);
   label(dc,pmv.stage_badge,psb_x+4,py+13,psb_w-8,18,11,RGB(196,255,214),true,centered,true);

   const int ph_x=rtl ? (pause_x+16+psb_w+10) : (pause_x+18);
   const int ph_w=pw-34-psb_w-10;
   label(dc,pmv.title,ph_x,py+10,ph_w,26,19,pmv.focus_loss ? gold : paper,true,aligned,true);
   label(dc,pmv.subtitle,pause_x+18,py+36,pw-36,18,12,RGB(214,228,220),false,aligned,true);

   constexpr int top_gap=6;
   const int top_w=(pw-32-top_gap*2)/3;
   for(std::size_t col=0u;col<3u;++col) {
    const int tx_p=pause_x+16+static_cast<int>(col)*(top_w+top_gap);
    const std::size_t logical_top=rtl ? (2u-col) : col;
    const bool is_score_pill=(logical_top==0u);
    const COLORREF tbg=is_score_pill ? RGB(26,64,54) : RGB(20,44,60);
    const COLORREF tbd=is_score_pill ? gold : RGB(90,136,154);
    const COLORREF tfg=is_score_pill ? RGB(255,244,196) : RGB(214,238,242);
    fill(dc,tx_p,py+58,top_w,21,tbg);
    outline(dc,tx_p,py+58,top_w,21,tbd,1);
    label(dc,pmv.top_summary_display_pills[col],tx_p+4,py+59,top_w-8,18,11,tfg,true,centered,true);
   }

   constexpr int col_gap=8,row_gap=5,row_h=26;
   const int col_w=(pw-32-col_gap)/2;
   for(std::size_t r=0u;r<3u;++r) {
    const int ay=py+85+static_cast<int>(r)*(row_h+row_gap);
    for(std::size_t c=0u;c<2u;++c) {
     const std::size_t logical_c=rtl ? (1u-c) : c;
     const std::size_t idx=r*2u+logical_c;
     const auto& act=pmv.actions[idx];
     const int ax=pause_x+16+static_cast<int>(c)*(col_w+col_gap);
     const COLORREF abg=act.selected ? RGB(28,86,66) : RGB(20,40,54);
     const COLORREF abd=act.selected ? gold : RGB(72,106,124);
     const COLORREF afg=act.selected ? RGB(255,246,204) : RGB(226,238,232);
     fill(dc,ax,ay,col_w,row_h,abg);
     outline(dc,ax,ay,col_w,row_h,abd,1);
     if(act.selected) {
      const int strip_x=rtl ? (ax+col_w-4) : (ax+1);
      fill(dc,strip_x,ay+2,3,row_h-4,RGB(255,208,84));
     }
     constexpr int tag_w=54;
     const int tag_x=rtl ? (ax+6) : (ax+col_w-6-tag_w);
     const COLORREF tag_bg=act.selected ? RGB(18,54,42) : RGB(16,32,44);
     const COLORREF tag_bd=act.selected ? RGB(214,180,82) : RGB(78,108,124);
     const COLORREF tag_fg=act.selected ? gold : RGB(174,208,200);
     fill(dc,tag_x,ay+4,tag_w,row_h-8,tag_bg);
     outline(dc,tag_x,ay+4,tag_w,row_h-8,tag_bd,1);
     label(dc,act.shortcut_tag,tag_x+2,ay+5,tag_w-4,row_h-10,10,tag_fg,true,centered,true);
     const int lbl_x=rtl ? (tag_x+tag_w+6) : (ax+10);
     const int lbl_w=col_w-tag_w-22;
     label(dc,act.label,lbl_x,ay+3,lbl_w,row_h-6,13,afg,act.selected,aligned,true);
    }
   }

   constexpr int cfg_gap=6;
   const int cfg_w=(pw-32-cfg_gap*3)/4;
   for(std::size_t col=0u;col<4u;++col) {
    const int cx_p=pause_x+16+static_cast<int>(col)*(cfg_w+cfg_gap);
    const std::size_t logical_idx=rtl ? (3u-col) : col;
    const bool is_muted_pill=(logical_idx==3u && pmv.audio_muted);
    const COLORREF cbg=is_muted_pill ? RGB(118,32,36) : RGB(22,48,64);
    const COLORREF cbd=is_muted_pill ? RGB(255,196,86) : RGB(86,120,136);
    const COLORREF cfg=is_muted_pill ? RGB(255,228,162) : RGB(204,236,222);
    fill(dc,cx_p,py+180,cfg_w,22,cbg);
    outline(dc,cx_p,py+180,cfg_w,22,cbd,1);
    label(dc,pmv.config_display_pills[col],cx_p+4,py+182,cfg_w-8,18,11,cfg,true,centered,true);
   }
   label(dc,pmv.footer_hint,pause_x+16,py+209,pw-32,20,11,RGB(188,216,204),false,centered,true);

   const std::uint8_t p_stage=state.session.experience ? state.session.experience->opponent_stage : std::uint8_t{0};
   const std::uint8_t p_away=static_cast<std::uint8_t>((static_cast<unsigned>(p_stage)+3u)%classic_team_kit_count);
   const auto ksv=build_classic_kit_shader_swatch_view(
    app.foundation,app.sprite_renderer ? &*app.sprite_renderer : nullptr,
    p_away,app.extras.shader_label(language),language);
   render_classic_kit_shader_swatch_pill(dc,pause_x,466,520,24,ksv);
  }
 }
 render_layers_cards_and_modals(dc,app,state,language,rtl,pitch_left,ct2_viewport_active);
 render_pass_notice(dc,app,classic_pass_notice_language(language));
}

void render_layers_cards_and_modals(
 HDC dc,const App& app,const MatchRuntimeState& state,ClassicLanguage language,bool rtl,int pitch_left,bool ct2_viewport_active) {
 const auto& field=state.session.current.field;
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
 const UINT centered=DT_TOP|DT_CENTER|reading;
 if(!app.password_ui.active && !app.story.active() && !app.extras.frontend_active() &&
    !app.extras.mod_browser().active() && !app.extras.save_browser().active() &&
    !app.extras.keybind_help().active() && !app.extras.stats_drawer().active() &&
    !app.extras.settings_card().active() && !app.extras.campaign_loop().intro_active() &&
    !is_classic_result_overlay_active(app,state)) {
  const bool cutin_active=app.duel_cutin.active();
  if(cutin_active) {
   render_classic_duel_cutin_card(dc,app,language,pitch_left);
  } else {
   render_classic_duel_action_card(dc,app,state,language,pitch_left);
  }
  const bool duel_active=cutin_active || app.extras.duel_overlay().build_snapshot(
   state,language,app.mod_manager.name_overrides(language)).active;
  const auto pbanner=app.extras.build_period_banner(state,app.classic_flow,language);
  const auto pk_card=app.extras.build_penalty_shootout_view(
   state,app.classic_flow,language,app.mod_manager.name_overrides(language),&app.content);
  const auto sp=app.extras.build_set_piece_hud(state,app.classic_flow,language);
  const auto spsv_top=build_classic_set_piece_selector_view(state,language,app.preview_restart_kind);
  if(!duel_active && !pbanner.active && !pk_card.active && (sp.active || spsv_top.active)) {
   const bool rtl=sp.active ? sp.right_to_left : spsv_top.right_to_left;
   const bool rich_sp=!sp.show_pk_strip && spsv_top.active;
   const UINT reading=rtl ? DT_RTLREADING : 0;
   const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
   const UINT centered=DT_TOP|DT_CENTER|reading;
   const int bx=pitch_left+110,by=pitch_y+10,bw=pitch_w-220,bh=sp.show_pk_strip ? 78 : (rich_sp ? 60 : 38);
   const COLORREF bd_col=sp.show_pk_strip ? gold : RGB(96,214,152);
   fill(dc,bx,by,bw,bh,ink);
   outline(dc,bx,by,bw,bh,bd_col,2);
   outline(dc,bx+3,by+3,bw-6,bh-6,RGB(64,104,124),1);
   fill(dc,rtl ? (bx+bw-5) : (bx+2),by+3,3,bh-6,bd_col);

   constexpr int badge_w=138,own_w=76;
   const int badge_x=rtl ? (bx+bw-10-badge_w) : (bx+10);
   const int own_x=rtl ? (bx+10) : (bx+bw-10-own_w);
   const int det_x=rtl ? (own_x+own_w+8) : (badge_x+badge_w+8);
   const int det_w=std::max(100,bw-20-badge_w-own_w-16);
   const std::wstring& top_badge=rich_sp ? spsv_top.type_badge : sp.set_piece_badge;
   const std::wstring& top_detail=rich_sp ? spsv_top.detail_line : sp.detail_line;
   const std::wstring& top_owner=rich_sp ? spsv_top.owner_badge : sp.owner_badge;
   fill(dc,badge_x,by+7,badge_w,24,sp.show_pk_strip ? RGB(108,36,42) : RGB(22,68,52));
   outline(dc,badge_x,by+7,badge_w,24,bd_col,1);
   label(dc,top_badge,badge_x+4,by+10,badge_w-8,18,12,gold,true,centered,true);
   label(dc,top_detail,det_x,by+10,det_w,18,13,paper,false,aligned,true);
   fill(dc,own_x,by+7,own_w,24,RGB(24,52,70));
   outline(dc,own_x,by+7,own_w,24,RGB(112,174,186),1);
   label(dc,top_owner,own_x+4,by+10,own_w-8,18,12,RGB(187,232,226),true,centered,true);
   if(rich_sp) {
    const int sub_y=by+34;
    constexpr int arc_w=120;
    const int arc_x=rtl ? (bx+10) : (bx+bw-10-arc_w);
    const int tk_x=rtl ? (arc_x+arc_w+8) : (bx+10);
    const int tk_w=std::max(140,bw-20-arc_w-8);
    fill(dc,tk_x,sub_y,tk_w,20,RGB(16,38,52));
    outline(dc,tk_x,sub_y,tk_w,20,RGB(62,102,122),1);
    label(dc,spsv_top.taker_pill+L"  \u00B7  "+spsv_top.strategy_pill,tk_x+6,sub_y+2,tk_w-12,16,11,gold,true,aligned,true);
    fill(dc,arc_x,sub_y,arc_w,20,RGB(20,58,76));
    outline(dc,arc_x,sub_y,arc_w,20,RGB(72,224,255),1);
    label(dc,spsv_top.pitch_hint_label,arc_x+4,sub_y+2,arc_w-8,16,11,RGB(174,238,255),true,centered,true);
   }

   if(sp.show_pk_strip) {
    const int pk_y=by+38;
    const int score_w=92;
    const int score_x=bx+(bw-score_w)/2;
    fill(dc,score_x,pk_y+2,score_w,24,RGB(28,58,76));
    outline(dc,score_x,pk_y+2,score_w,24,gold,1);
    label(dc,sp.pk_score_line,score_x+4,pk_y+5,score_w-8,18,13,gold,true,centered,true);

    constexpr int pip_s=20,pip_gap=4,tag_w=54;
    const int l_tag_x=bx+12;
    const int l_pips_x=l_tag_x+tag_w+6;
    label(dc,sp.left_team_tag,l_tag_x,pk_y+5,tag_w,18,12,rtl ? RGB(255,168,156) : RGB(142,218,255),true,centered,true);
    const auto draw_sp_dot=[&](int px_p,int py_p,ClassicPkPipKind pk) {
     const auto tst=(pk==ClassicPkPipKind::scored) ? ClassicPkTallyState::scored
      : (pk==ClassicPkPipKind::missed ? ClassicPkTallyState::missed : ClassicPkTallyState::pending);
     const COLORREF pbg=pk==ClassicPkPipKind::scored ? RGB(22,82,56) : (pk==ClassicPkPipKind::missed ? RGB(96,28,34) : RGB(22,42,56));
     const COLORREF pbd=pk==ClassicPkPipKind::scored ? RGB(96,224,152) : (pk==ClassicPkPipKind::missed ? RGB(240,108,104) : RGB(84,124,144));
     const COLORREF pfg=pk==ClassicPkPipKind::scored ? RGB(190,255,212) : (pk==ClassicPkPipKind::missed ? RGB(255,196,196) : RGB(165,192,204));
     fill(dc,px_p,py_p,pip_s,pip_s,pbg);
     outline(dc,px_p,py_p,pip_s,pip_s,pbd,1);
     if(pk==ClassicPkPipKind::scored)disc(dc,px_p+pip_s/2,py_p+pip_s/2,5,pfg);
     else label(dc,std::wstring(1u,classic_pk_dot_glyph(tst)),px_p+1,py_p+1,pip_s-2,pip_s-2,13,pfg,true,DT_CENTER|DT_TOP,true);
    };
    for(std::size_t i=0u;i<5u;++i) {
     draw_sp_dot(l_pips_x+static_cast<int>(i)*(pip_s+pip_gap),pk_y+4,sp.display_left_pips[i]);
    }

    const int r_tag_x=bx+bw-12-tag_w;
    const int r_pips_x=r_tag_x-6-(5*pip_s+4*pip_gap);
    label(dc,sp.right_team_tag,r_tag_x,pk_y+5,tag_w,18,12,rtl ? RGB(142,218,255) : RGB(255,168,156),true,centered,true);
    for(std::size_t i=0u;i<5u;++i) {
     draw_sp_dot(r_pips_x+static_cast<int>(i)*(pip_s+pip_gap),pk_y+4,sp.display_right_pips[i]);
    }
   }
  }
  const auto spb=app.extras.build_special_move_banner(
   state,app.content,language,app.mod_manager.name_overrides(language));
  if(!pbanner.active && spb.active) {
   const bool rtl=spb.right_to_left;
   const UINT reading=rtl ? DT_RTLREADING : 0;
   const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
   const UINT centered=DT_TOP|DT_CENTER|reading;
   const int bx=pitch_left+42,by=pitch_y+pitch_h-116,bw=pitch_w-84,bh=104;
   const COLORREF bd_col=spb.affordable ? gold : RGB(240,108,104);
   fill(dc,bx,by,bw,bh,ink);
   outline(dc,bx,by,bw,bh,bd_col,2);
   outline(dc,bx+3,by+3,bw-6,bh-6,spb.affordable ? RGB(178,66,54) : RGB(140,42,46),1);

   fill(dc,bx+8,by+28,bw-16,2,RGB(48,88,108));
   fill(dc,bx+8,by+bh-28,bw-16,2,RGB(48,88,108));

   constexpr int p_size=76;
   const int px_port=rtl ? (bx+bw-12-p_size) : (bx+12);
   render_classic_story_portrait_card(dc,app,spb.portrait,px_port,by+14,p_size);

   const int tx=rtl ? (bx+14) : (px_port+p_size+14);
   const int tw=bw-26-p_size-14;
   constexpr int badge_w=154,tag_w=148;
   const int bdg_x=rtl ? tx : (tx+tw-badge_w);
   const int hdr_x=rtl ? (tx+badge_w+10) : tx;
   const int hdr_w=std::max(160,tw-badge_w-10);
   const int tag_x=rtl ? (hdr_x+hdr_w-tag_w) : hdr_x;
   const int actor_x=rtl ? hdr_x : (hdr_x+tag_w+8);
   const int actor_w=std::max(60,hdr_w-tag_w-8);

   fill(dc,tag_x,by+8,tag_w,18,RGB(116,38,38));
   outline(dc,tag_x,by+8,tag_w,18,gold,1);
   label(dc,spb.dramatic_header,tag_x+4,by+10,tag_w-8,14,11,gold,true,centered,true);
   label(dc,spb.actor_name,actor_x,by+9,actor_w,18,13,RGB(187,224,240),true,aligned,true);

   const COLORREF st_bg=spb.affordable ? RGB(22,82,56) : RGB(104,28,34);
   const COLORREF st_fg=spb.affordable ? RGB(190,255,212) : RGB(255,198,196);
   fill(dc,bdg_x,by+8,badge_w,22,st_bg);
   outline(dc,bdg_x,by+8,badge_w,22,bd_col,1);
   label(dc,spb.status_badge,bdg_x+4,by+11,badge_w-8,16,12,st_fg,true,centered,true);

   const int move_w=tw/2-8;
   const int cost_w=tw-move_w-8;
   const int move_x=rtl ? (tx+cost_w+8) : tx;
   const int cost_x=rtl ? tx : (tx+move_w+8);
   label(dc,spb.move_name,move_x,by+34,move_w,24,18,gold,true,rtl ? (DT_TOP|DT_RTLREADING|DT_RIGHT) : (DT_TOP|DT_LEFT),true);
   fill(dc,cost_x,by+34,cost_w,24,RGB(20,46,64));
   outline(dc,cost_x,by+34,cost_w,24,bd_col,1);
   label(dc,spb.cost_pill_text,cost_x+6,by+37,cost_w-12,18,13,spb.affordable ? RGB(180,248,208) : RGB(255,176,168),true,centered,true);

   label(dc,spb.cutscene_strip,tx,by+bh-24,tw,18,12,paper,false,aligned,true);
  }
  if(!pbanner.active && !spb.active && app.extras.preview_xp_card()) {
   const auto xp=app.extras.build_xp_progression_card(
    state,app.classic_flow,app.content,language,app.mod_manager.name_overrides(language));
   if(xp.active) {
    render_classic_xp_card_box(dc,xp,pitch_left+56,pitch_y+pitch_h-188,pitch_w-112,122);
   }
  }
  const bool stats_tab=is_classic_tactics_active(app) &&
   app.extras.tactics_workspace_tab()==ClassicTacticsWorkspaceTab::match_stats;
  if(!pbanner.active && !spb.active && !app.extras.preview_xp_card() &&
     (app.extras.preview_match_stats() || stats_tab)) {
   const auto ms=app.extras.build_match_stats_summary(state,app.classic_stats,app.classic_flow,language,stats_tab);
   if(ms.active) {
    const auto hg_opt=(!ms.is_preview && state.session.score) ? std::optional<std::uint8_t>{state.session.score->left_goals} : std::nullopt;
    const auto ag_opt=(!ms.is_preview && state.session.score) ? std::optional<std::uint8_t>{state.session.score->right_goals} : std::nullopt;
    const auto glog=app.extras.build_goal_log_view(
     language,app.mod_manager.name_overrides(language),
     app.extras.preview_match_stats() && app.extras.goal_log().events().empty(),
     hg_opt,ag_opt);
    const bool show_badges=app.extras.preview_match_stats() && !glog.milestone_badges.empty();
    const int bx=pitch_left+44,by=pitch_y+56,bw=pitch_w-88,bh=show_badges ? 280 : 248;
    fill(dc,bx,by,bw,bh,ink);
    outline(dc,bx,by,bw,bh,gold,2);
    outline(dc,bx+3,by+3,bw-6,bh-6,RGB(78,128,148),1);
    render_classic_match_stats_table(dc,ms,bx+20,by+12,bw-40,32,true);
    if(show_badges)render_classic_milestone_badges(dc,glog,bx+20,by+246,bw-40,24);
   }
  }
  {
   const bool sub_tactics=is_classic_tactics_active(app) && !stats_tab &&
    (app.tactics_ui.mode==ClassicTacticsSubMode::bench_active || app.tactics_ui.mode==ClassicTacticsSubMode::bench_reserve);
   if(!pbanner.active && !spb.active && !app.extras.preview_xp_card() && !app.extras.preview_match_stats() &&
      (sub_tactics || app.extras.preview_subs())) {
    const auto subs=app.extras.build_substitution_overlay_view(
     state,app.classic_bench,app.content,sub_tactics,
     app.tactics_ui.mode==ClassicTacticsSubMode::bench_reserve,
     app.tactics_ui.sub_active_slot,
     static_cast<std::uint8_t>(app.tactics_ui.sub_bench_index),
     language,app.mod_manager.name_overrides(language));
    if(subs.active) {
     const auto* sel_st=find_selected_win32_sub_row(subs.starters);
     const auto* sel_bn=find_selected_win32_sub_row(subs.reserves);
     ClassicTacticsDrawerDecorInput tdi{};
     tdi.has_swap_pair=(sel_st!=nullptr && sel_bn!=nullptr);
     tdi.selecting_bench=subs.selecting_bench;
     if(tdi.has_swap_pair) {
      tdi.starter_pos=sel_st->pos_tag;
      tdi.starter_label=sel_st->player_label;
      tdi.starter_stamina_pct=sel_st->stamina_pct;
      tdi.bench_pos=sel_bn->pos_tag;
      tdi.bench_label=sel_bn->player_label;
      tdi.bench_stamina_pct=sel_bn->stamina_pct;
     }
     const auto tdec=build_classic_tactics_drawer_decor_view(tdi,language);

     const bool rtl=subs.right_to_left;
     const UINT reading=rtl ? DT_RTLREADING : 0;
     const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
     const UINT centered=DT_TOP|DT_CENTER|reading;
     const int bx=pitch_left+22,by=pitch_y+18,bw=pitch_w-44,bh=pitch_h-36;
     fill(dc,bx,by,bw,bh,ink);
     outline(dc,bx,by,bw,bh,gold,2);
     outline(dc,bx+3,by+3,bw-6,bh-6,RGB(78,128,148),1);

     constexpr int pill_w=172;
     const int hdr_x=rtl ? (bx+16+pill_w+10) : (bx+16);
     const int hdr_w=std::max(180,bw-32-pill_w-10);
     const int pill_x=rtl ? (bx+16) : (bx+bw-16-pill_w);
     label(dc,subs.title,hdr_x,by+10,hdr_w,22,16,gold,true,aligned,true);
     fill(dc,pill_x,by+9,pill_w,22,RGB(22,74,56));
     outline(dc,pill_x,by+9,pill_w,22,RGB(96,214,152),1);
     label(dc,subs.subs_remaining_pill,pill_x+6,by+12,pill_w-12,16,12,RGB(196,255,214),true,centered,true);
     fill(dc,bx+12,by+35,bw-24,1,RGB(72,104,124));

     if(tdec.has_swap_preview) {
      constexpr int mid_w=96,sw_gap=8;
      const int sw_w=(bw-32-mid_w-sw_gap*2)/2;
      const int sw_y=by+40,sw_h=24;
      const int l_x=bx+16,m_x=l_x+sw_w+sw_gap,r_x=m_x+mid_w+sw_gap;
      const bool l_hi=(rtl ? tdec.selecting_bench : !tdec.selecting_bench);
      const bool r_hi=(rtl ? !tdec.selecting_bench : tdec.selecting_bench);
      auto draw_swap_chip=[&](int sx,const std::wstring& txt,std::uint8_t pct,bool hi,bool is_out) {
       const COLORREF bg=hi ? RGB(26,70,60) : RGB(20,42,58);
       const COLORREF bd=hi ? gold : (is_out ? RGB(110,162,196) : RGB(88,186,142));
       fill(dc,sx,sw_y,sw_w,sw_h,bg);
       outline(dc,sx,sw_y,sw_w,sw_h,bd,1);
       if(hi)fill(dc,rtl ? (sx+sw_w-4) : (sx+1),sw_y+2,3,sw_h-4,gold);
       label(dc,txt,sx+6,sw_y+2,sw_w-12,16,11,hi ? RGB(255,244,196) : paper,hi,centered,true);
       const int mini_w=sw_w-12,mini_fw=(mini_w*static_cast<int>(pct))/100;
       fill(dc,sx+6,sw_y+sw_h-5,mini_w,3,RGB(12,26,38));
       if(mini_fw>0) {
        fill(dc,rtl ? (sx+6+mini_w-mini_fw) : (sx+6),sw_y+sw_h-5,mini_fw,3,
             pct<30u ? RGB(224,78,78) : RGB(72,216,148));
       }
      };
      draw_swap_chip(l_x,tdec.display_left_swap_badge,tdec.display_left_stamina_pct,l_hi,!rtl);
      fill(dc,m_x,sw_y,mid_w,sw_h,RGB(34,54,40));
      outline(dc,m_x,sw_y,mid_w,sw_h,gold,1);
      label(dc,tdec.swap_center_badge,m_x+2,sw_y+3,mid_w-4,18,11,gold,true,centered,true);
      draw_swap_chip(r_x,tdec.display_right_swap_badge,tdec.display_right_stamina_pct,r_hi,rtl);
     }

     const int col_w=(bw-44)/2;
     const int lx=bx+16,rx=bx+bw-16-col_w;
     const int col_y=by+68;
     label(dc,subs.display_left_header,lx,col_y,col_w,16,12,
           rtl ? RGB(168,236,196) : RGB(142,218,255),true,centered,true);
     label(dc,subs.display_right_header,rx,col_y,col_w,16,12,
           rtl ? RGB(142,218,255) : RGB(168,236,196),true,centered,true);

     const auto draw_col=[&](const std::vector<ClassicSubPlayerCardRow>& rows,int cx) {
      for(std::size_t idx=0u;idx<rows.size() && idx<5u;++idx) {
       const auto& r=rows[idx];
       const int ry=by+88+static_cast<int>(idx)*62;
       const int rh=57;
       const bool is_tired=(r.status==ClassicSubPlayerStatus::tired);
       const bool is_subbed=(r.status==ClassicSubPlayerStatus::subbed || r.status==ClassicSubPlayerStatus::empty);
       const COLORREF card_bg=r.selected ? RGB(28,58,76) : (is_tired ? RGB(54,26,32) : RGB(18,40,54));
       const COLORREF card_bd=r.selected ? gold : (is_tired ? RGB(224,96,96) : (is_subbed ? RGB(92,108,118) : RGB(78,138,128)));
       fill(dc,cx,ry,col_w,rh,card_bg);
       outline(dc,cx,ry,col_w,rh,card_bd,r.selected ? 2 : 1);
       if(r.selected) {
        fill(dc,rtl ? (cx+col_w-4) : (cx+1),ry+2,3,rh-4,RGB(255,208,84));
       }

       constexpr int pos_w=46,st_w=78;
       const int pos_x=rtl ? (cx+col_w-7-pos_w) : (cx+7);
       const int st_x=rtl ? (cx+7) : (cx+col_w-7-st_w);
       const int nm_x=rtl ? (st_x+st_w+6) : (pos_x+pos_w+6);
       const int nm_w=std::max(80,col_w-14-pos_w-st_w-12);
       const COLORREF pos_bg=r.is_gk ? RGB(36,118,96) : RGB(36,78,124);
       fill(dc,pos_x,ry+4,pos_w,16,pos_bg);
       outline(dc,pos_x,ry+4,pos_w,16,RGB(142,202,226),1);
       label(dc,r.pos_tag,pos_x+2,ry+5,pos_w-4,14,10,paper,true,centered,true);
       label(dc,r.player_label,nm_x,ry+3,nm_w,18,12,is_subbed ? RGB(156,172,180) : paper,true,aligned,true);

       const COLORREF st_bg=is_tired ? RGB(128,34,38) : (is_subbed ? RGB(52,64,74) : RGB(22,82,56));
       const COLORREF st_fg=is_tired ? RGB(255,204,204) : (is_subbed ? RGB(180,194,202) : RGB(190,255,212));
       fill(dc,st_x,ry+4,st_w,16,st_bg);
       outline(dc,st_x,ry+4,st_w,16,card_bd,1);
       label(dc,r.status_badge,st_x+2,ry+5,st_w-4,14,10,st_fg,true,centered,true);

       constexpr int fr_w=68,gt_w=66;
       const int sp_w=std::max(72,col_w-14-fr_w-gt_w-10);
       const int sp_x=rtl ? (cx+col_w-7-sp_w) : (cx+7);
       const int fr_x=rtl ? (cx+7+gt_w+5) : (sp_x+sp_w+5);
       const int gt_x=rtl ? (cx+7) : (fr_x+fr_w+5);
       label(dc,r.special_tag,sp_x,ry+23,sp_w,16,11,gold,false,aligned,true);
       if(r.stamina_tier!=ClassicStaminaTierKind::unavailable && !r.freshness_badge.empty()) {
        const COLORREF fr_bg=(r.stamina_tier==ClassicStaminaTierKind::fresh) ? RGB(18,92,58)
         : (r.stamina_tier==ClassicStaminaTierKind::ready) ? RGB(22,68,86)
         : (r.stamina_tier==ClassicStaminaTierKind::tired) ? RGB(110,68,18) : RGB(128,30,36);
        const COLORREF fr_bd=(r.stamina_tier==ClassicStaminaTierKind::fresh) ? RGB(96,232,160)
         : (r.stamina_tier==ClassicStaminaTierKind::ready) ? RGB(112,198,226)
         : (r.stamina_tier==ClassicStaminaTierKind::tired) ? gold : RGB(240,108,108);
        const COLORREF fr_fg=(r.stamina_tier==ClassicStaminaTierKind::fresh) ? RGB(196,255,222)
         : (r.stamina_tier==ClassicStaminaTierKind::ready) ? RGB(204,240,252)
         : (r.stamina_tier==ClassicStaminaTierKind::tired) ? RGB(255,232,152) : RGB(255,204,204);
        fill(dc,fr_x,ry+22,fr_w,16,fr_bg);
        outline(dc,fr_x,ry+22,fr_w,16,fr_bd,1);
        label(dc,r.freshness_badge,fr_x+2,ry+23,fr_w-4,14,10,fr_fg,true,centered,true);
       }
       label(dc,r.guts_text,gt_x,ry+23,gt_w,16,11,is_tired ? RGB(255,168,160) : RGB(180,238,204),true,
             rtl ? (DT_TOP|DT_RTLREADING|DT_LEFT) : (DT_TOP|DT_RIGHT),true);

       const int bar_x=cx+7,bar_y=ry+42,bar_w=col_w-14,bar_h=8;
       fill(dc,bar_x,bar_y,bar_w,bar_h,RGB(12,26,38));
       const int fw=(bar_w*static_cast<int>(r.stamina_pct))/100;
       if(fw>0) {
        const int fx=rtl ? (bar_x+bar_w-fw) : bar_x;
        const COLORREF bar_col=is_tired ? RGB(224,78,78) : (r.stamina_pct>=50u ? RGB(72,216,148) : gold);
        fill(dc,fx,bar_y,fw,bar_h,bar_col);
       }
       outline(dc,bar_x,bar_y,bar_w,bar_h,RGB(68,108,128),1);
      }
     };
     draw_col(subs.display_left,lx);
     draw_col(subs.display_right,rx);
     if(!subs.feedback_toast.empty()) {
      const COLORREF tbg=subs.feedback_is_error ? RGB(78,24,28) : RGB(20,76,54);
      const COLORREF tbd=subs.feedback_is_error ? RGB(236,98,98) : RGB(96,222,156);
      const COLORREF tfg=subs.feedback_is_error ? RGB(255,210,210) : RGB(204,255,220);
      fill(dc,bx+16,by+bh-32,bw-32,24,tbg);
      outline(dc,bx+16,by+bh-32,bw-32,24,tbd,1);
      label(dc,subs.feedback_toast,bx+22,by+bh-29,bw-44,18,12,tfg,true,centered,true);
     } else {
      constexpr int act_gap=8;
      const int act_y=by+bh-32,act_h=24,act_w=(bw-32-act_gap*3)/4;
      for(std::size_t col=0u;col<4u;++col) {
       const auto& act=tdec.footer_actions[col];
       const int ax=bx+16+static_cast<int>(col)*(act_w+act_gap);
       const COLORREF abg=act.primary ? RGB(28,82,62) : RGB(20,42,58);
       const COLORREF abd=act.primary ? gold : RGB(76,112,132);
       fill(dc,ax,act_y,act_w,act_h,abg);
       outline(dc,ax,act_y,act_w,act_h,abd,1);
       if(act.primary)fill(dc,rtl ? (ax+act_w-4) : (ax+1),act_y+2,3,act_h-4,RGB(255,208,84));
       constexpr int ktag_w=46;
       const int kx=rtl ? (ax+5) : (ax+act_w-5-ktag_w);
       fill(dc,kx,act_y+3,ktag_w,act_h-6,RGB(16,32,44));
       outline(dc,kx,act_y+3,ktag_w,act_h-6,act.primary ? gold : RGB(82,118,136),1);
       label(dc,act.key_tag,kx+2,act_y+4,ktag_w-4,act_h-8,10,act.primary ? gold : paper,true,centered,true);
       const int flx=rtl ? (kx+ktag_w+5) : (ax+8);
       label(dc,act.label,flx,act_y+2,act_w-ktag_w-16,act_h-4,11,act.primary ? gold : paper,act.primary,centered,true);
      }
     }
    }
   }
  }
  {
   const bool in_halftime_interval_now=app.classic_flow.stage==ClassicMatchFlowStage::interval ||
    (state.session.phase>=FieldSessionPhase::observed_period_display &&
     state.session.phase<=FieldSessionPhase::observed_interval_restart);
   const bool form_tactics=is_classic_tactics_active(app) &&
    app.extras.tactics_workspace_tab()==ClassicTacticsWorkspaceTab::formation &&
    app.tactics_ui.mode==ClassicTacticsSubMode::menu && !in_halftime_interval_now;
   if(!pbanner.active && !spb.active && !app.extras.preview_xp_card() && !app.extras.preview_match_stats() &&
      !app.extras.preview_subs() && (form_tactics || app.extras.preview_tactics())) {
    const auto tv=app.extras.build_tactics_formation_view(state,form_tactics,language);
    if(tv.active) {
     const bool rtl=tv.right_to_left;
     const UINT reading=rtl ? DT_RTLREADING : 0;
     const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
     const UINT centered=DT_TOP|DT_CENTER|reading;
     const int bx=pitch_left+26,by=pitch_y+20,bw=pitch_w-52,bh=pitch_h-40;
     fill(dc,bx,by,bw,bh,ink);
     outline(dc,bx,by,bw,bh,gold,2);
     outline(dc,bx+3,by+3,bw-6,bh-6,RGB(78,128,148),1);

     constexpr int code_w=108;
     const int hdr_x=rtl ? (bx+16+code_w+10) : (bx+16);
     const int hdr_w=std::max(180,bw-32-code_w-10);
     const int code_x=rtl ? (bx+16) : (bx+bw-16-code_w);
     label(dc,tv.title,hdr_x,by+10,hdr_w,22,16,gold,true,aligned,true);
     fill(dc,code_x,by+9,code_w,22,RGB(22,74,56));
     outline(dc,code_x,by+9,code_w,22,gold,1);
     label(dc,tv.formation_code,code_x+4,by+11,code_w-8,18,13,RGB(196,255,214),true,centered,true);
     fill(dc,bx+12,by+37,bw-24,1,RGB(72,104,124));

     constexpr int gap=14;
     const int body_y=by+46,body_h=bh-80;
     const int p_w=(bw-32-gap)*58/100;
     const int s_w=bw-32-gap-p_w;
     const int p_x=rtl ? (bx+bw-16-p_w) : (bx+16);
     const int s_x=rtl ? (bx+16) : (p_x+p_w+gap);

     // 11-player tactical pitch diagram
     const int pitch_box_h=body_h-44;
     fill(dc,p_x,body_y,p_w,pitch_box_h,RGB(22,78,50));
     for(int st=0;st<8;st+=2) {
      fill(dc,p_x+(st*p_w)/8,body_y,p_w/8,pitch_box_h,RGB(27,92,59));
     }
     outline(dc,p_x,body_y,p_w,pitch_box_h,paper,2);
     fill(dc,p_x+p_w/2,body_y+2,1,pitch_box_h-4,RGB(190,224,204));
     {
      const auto ob=SelectObject(dc,GetStockObject(NULL_BRUSH));
      const auto pen=CreatePen(PS_SOLID,1,RGB(190,224,204));
      const auto op=SelectObject(dc,pen);
      Ellipse(dc,p_x+p_w/2-34,body_y+pitch_box_h/2-34,p_x+p_w/2+34,body_y+pitch_box_h/2+34);
      SelectObject(dc,op);SelectObject(dc,ob);DeleteObject(pen);
     }
     outline(dc,p_x+2,body_y+pitch_box_h/4,48,pitch_box_h/2,RGB(190,224,204),1);
     outline(dc,p_x+p_w-50,body_y+pitch_box_h/4,48,pitch_box_h/2,RGB(190,224,204),1);
     const auto kits=resolve_classic_active_team_kits(app.sprite_renderer,state);
     const auto links=build_classic_tactics_formation_links(tv.markers);
     {
      const auto lp_spine=CreatePen(PS_SOLID,1,RGB(214,204,132));
      const auto lp_tier=CreatePen(PS_SOLID,1,RGB(124,214,176));
      const auto op=SelectObject(dc,lp_tier);
      for(const auto& lk:links) {
       SelectObject(dc,lk.spine_link ? lp_spine : lp_tier);
       const int x0=p_x+16+static_cast<int>(tv.markers[lk.from_index].nx*static_cast<float>(p_w-32));
       const int y0=body_y+16+static_cast<int>(tv.markers[lk.from_index].ny*static_cast<float>(pitch_box_h-32));
       const int x1=p_x+16+static_cast<int>(tv.markers[lk.to_index].nx*static_cast<float>(p_w-32));
       const int y1=body_y+16+static_cast<int>(tv.markers[lk.to_index].ny*static_cast<float>(pitch_box_h-32));
       MoveToEx(dc,x0,y0,nullptr);
       LineTo(dc,x1,y1);
      }
      SelectObject(dc,op);
      DeleteObject(lp_spine);
      DeleteObject(lp_tier);
     }
     for(const auto& mk:tv.markers) {
      const int mx=p_x+16+static_cast<int>(mk.nx*static_cast<float>(p_w-32));
      const int my=body_y+16+static_cast<int>(mk.ny*static_cast<float>(pitch_box_h-32));
      const int r=mk.is_gk ? 12 : (mk.is_captain ? 12 : 10);
      const ClassicRgbaColor kit_fill=mk.is_gk ? kits.home.keeper_jersey : kits.home.jersey_primary;
      const ClassicRgbaColor kit_trim=mk.is_gk ? kits.home.keeper_accent : kits.home.jersey_secondary;
      const COLORREF txt_col=classic_rgba_is_light(kit_fill) ? ink : RGB(255,255,255);
      if(mk.is_captain)disc(dc,mx,my,r+3,gold);
      disc(dc,mx,my,r+1,win32_rgb(kit_trim));
      disc(dc,mx,my,r,win32_rgb(kit_fill));
      outline(dc,mx-r,my-r,r*2,r*2,win32_rgb(kit_trim),1);
      label(dc,mk.shirt_label,mx-r,my-7,r*2,14,10,txt_col,true,centered,true);
     }
     const int sw_x=rtl ? (p_x+6) : (p_x+p_w-36);
     const int sw_y=body_y+5;
     fill(dc,sw_x,sw_y,12,12,win32_rgb(kits.home.jersey_primary));
     outline(dc,sw_x,sw_y,12,12,paper,1);
     fill(dc,sw_x+14,sw_y,12,12,win32_rgb(kits.home.jersey_secondary));
     outline(dc,sw_x+14,sw_y,12,12,paper,1);
     fill(dc,p_x,body_y+pitch_box_h+4,p_w,20,RGB(18,46,60));
     outline(dc,p_x,body_y+pitch_box_h+4,p_w,20,RGB(88,164,148),1);
     label(dc,tv.attack_direction_label,p_x+6,body_y+pitch_box_h+6,p_w-12,16,11,gold,true,centered,true);
     label(dc,tv.pitch_caption,p_x,body_y+pitch_box_h+26,p_w,16,11,RGB(187,212,198),false,centered,true);

     // Strategy & formation control panel
     fill(dc,s_x,body_y,s_w,body_h,RGB(18,40,54));
     outline(dc,s_x,body_y,s_w,body_h,RGB(78,128,148),1);
     int sy=body_y+10;
     label(dc,tv.formation_heading,s_x+12,sy,s_w-24,18,12,RGB(168,218,236),true,aligned,true);
     sy+=20;
     const int fp_gap=6;
     const int fp_w=(s_w-24-fp_gap*3)/4;
     const unsigned active_pill=tv.formation<3u ? static_cast<unsigned>(tv.formation) : 3u;
     for(std::size_t col=0u;col<4u;++col) {
      const std::size_t idx=rtl ? (3u-col) : col;
      const int fx=s_x+12+static_cast<int>(col)*(fp_w+fp_gap);
      const bool sel=(idx==active_pill);
      fill(dc,fx,sy,fp_w,26,sel ? RGB(26,86,62) : RGB(22,48,66));
      outline(dc,fx,sy,fp_w,26,sel ? gold : RGB(78,118,138),sel ? 2 : 1);
      if(sel)fill(dc,rtl ? (fx+fp_w-4) : (fx+1),sy+2,3,22,RGB(255,208,84));
      label(dc,tv.formation_pills[idx],fx+2,sy+5,fp_w-4,16,11,sel ? gold : paper,true,centered,true);
     }
     sy+=38;
     const auto draw_strat_box=[&](std::wstring_view head,std::wstring_view val,COLORREF bg,COLORREF bd,COLORREF fg,bool hi) {
      label(dc,head,s_x+12,sy,s_w-24,16,12,RGB(168,218,236),true,aligned,true);
      sy+=19;
      fill(dc,s_x+12,sy,s_w-24,30,bg);
      outline(dc,s_x+12,sy,s_w-24,30,bd,1);
      if(hi)fill(dc,rtl ? (s_x+s_w-16) : (s_x+13),sy+2,3,26,RGB(255,208,84));
      label(dc,val,s_x+18,sy+6,s_w-36,18,13,fg,true,centered,true);
      sy+=42;
     };
     draw_strat_box(tv.stance_heading,tv.stance_label,
                    tv.defense_tactic==1u ? RGB(92,34,38) : (tv.defense_tactic==2u ? RGB(24,62,88) : RGB(22,74,56)),
                    gold,gold,true);
     draw_strat_box(tv.wing_heading,tv.wing_label,RGB(22,52,70),RGB(96,172,196),paper,false);
     draw_strat_box(tv.offside_heading,tv.offside_label,
                    tv.offside_trap ? RGB(22,82,56) : RGB(44,56,66),
                    tv.offside_trap ? RGB(96,214,152) : RGB(112,132,144),
                    tv.offside_trap ? RGB(196,255,214) : RGB(190,204,212),false);
     if(!tv.strategy_effect_hint.empty()) {
      const COLORREF ef_bg=tv.defense_tactic==1u ? RGB(64,26,30) : (tv.defense_tactic==2u ? RGB(20,48,68) : RGB(20,56,48));
      const COLORREF ef_bd=tv.defense_tactic==1u ? RGB(240,124,112) : (tv.defense_tactic==2u ? RGB(112,192,236) : RGB(96,214,152));
      const COLORREF ef_fg=tv.defense_tactic==1u ? RGB(255,216,204) : (tv.defense_tactic==2u ? RGB(196,236,255) : RGB(196,255,218));
      fill(dc,s_x+12,sy,s_w-24,32,ef_bg);
      outline(dc,s_x+12,sy,s_w-24,32,ef_bd,1);
      label(dc,tv.strategy_effect_hint,s_x+16,sy+7,s_w-32,18,11,ef_fg,true,centered,true);
     }

     draw_win32_contextual_legend_strip(
      dc,bx+16,by+bh-32,bw-32,24,ClassicContextualLegendContext::tactics,language,false,
      RGB(28,82,62),RGB(255,208,84),true);
    }
   }
  }
  {
   if(!pbanner.active && !spb.active && !app.extras.preview_xp_card() && !app.extras.preview_match_stats() &&
      !app.extras.preview_subs() && !app.extras.preview_tactics() && app.extras.preview_lineup()) {
    const auto lv=app.extras.build_match_lineup_scouting_view(
     state,app.classic_bench,app.classic_flow,false,language,app.mod_manager.name_overrides(language));
    if(lv.active) {
     const bool rtl=lv.right_to_left;
     const UINT reading=rtl ? DT_RTLREADING : 0;
     const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
     const UINT centered=DT_TOP|DT_CENTER|reading;
     const int bx=pitch_left+16,by=pitch_y+12,bw=pitch_w-32,bh=pitch_h-24;
     fill(dc,bx,by,bw,bh,ink);
     outline(dc,bx,by,bw,bh,gold,2);
     outline(dc,bx+3,by+3,bw-6,bh-6,RGB(78,128,148),1);

     constexpr int pill_w=276;
     const int hdr_x=rtl ? (bx+14+pill_w+8) : (bx+14);
     const int hdr_w=std::max(180,bw-28-pill_w-8);
     const int pill_x=rtl ? (bx+14) : (bx+bw-14-pill_w);
     label(dc,lv.title,hdr_x,by+8,hdr_w,22,15,gold,true,aligned,true);
     fill(dc,pill_x,by+7,pill_w,22,RGB(22,74,56));
     outline(dc,pill_x,by+7,pill_w,22,gold,1);
     label(dc,lv.stage_diff_pill,pill_x+4,by+10,pill_w-8,16,11,RGB(196,255,214),true,centered,true);

     // Ace Key-Player Scouting Strip
     const int ace_y=by+33,ace_h=52;
     fill(dc,bx+14,ace_y,bw-28,ace_h,RGB(22,46,64));
     outline(dc,bx+14,ace_y,bw-28,ace_h,RGB(96,174,196),1);
     constexpr int p_sz=44;
     const int lp_x=bx+18,rp_x=bx+bw-18-p_sz;
     const auto& left_p=rtl ? lv.rival_ace_portrait : lv.home_captain_portrait;
     const auto& right_p=rtl ? lv.home_captain_portrait : lv.rival_ace_portrait;
     render_classic_story_portrait_card(dc,app,left_p,lp_x,ace_y+4,p_sz);
     render_classic_story_portrait_card(dc,app,right_p,rp_x,ace_y+4,p_sz);

     const int mid_x=lp_x+p_sz+10,mid_w=std::max(200,rp_x-mid_x-10);
     const int half_mw=(mid_w-8)/2;
     const int mc1=rtl ? (mid_x+half_mw+8) : mid_x;
     const int mc2=rtl ? mid_x : (mid_x+half_mw+8);
     label(dc,lv.ace_callout_title,mc1,ace_y+5,half_mw,18,12,RGB(255,198,136),true,aligned,true);
     label(dc,lv.ace_player_line,mc2,ace_y+5,half_mw,18,12,paper,true,aligned,true);
     label(dc,lv.ace_special_shot,mc1,ace_y+27,half_mw,18,12,gold,true,aligned,true);
     label(dc,lv.starting_vs_bench_line,mc2,ace_y+27,half_mw,18,12,RGB(168,236,196),false,aligned,true);

     // Side-by-Side Starting XI Columns
     const int col_w=(bw-40)/2;
     const int lx=bx+14,rx=bx+bw-14-col_w;
     const int col_y=by+90;
     label(dc,lv.display_left_header,lx,col_y,col_w,18,13,
           rtl ? RGB(255,168,156) : RGB(142,218,255),true,centered,true);
     label(dc,lv.display_right_header,rx,col_y,col_w,18,13,
           rtl ? RGB(142,218,255) : RGB(255,168,156),true,centered,true);
     fill(dc,bx+14,col_y+19,bw-28,1,RGB(72,104,124));

     const auto draw_xi=[&](const std::vector<ClassicLineupScoutRow>& rows,int cx) {
      for(std::size_t idx=0u;idx<rows.size() && idx<11u;++idx) {
       const auto& r=rows[idx];
       const int ry=col_y+23+static_cast<int>(idx)*27;
       const int rh=24;
       const bool hi=(r.is_captain || r.is_rival_ace);
       const COLORREF bg=r.is_captain ? RGB(28,64,54) : (r.is_rival_ace ? RGB(66,28,36) : RGB(16,38,52));
       const COLORREF bd=r.is_captain ? gold : (r.is_rival_ace ? RGB(240,118,112) : RGB(52,88,108));
       fill(dc,cx,ry,col_w,rh,bg);
       outline(dc,cx,ry,col_w,rh,bd,hi ? 2 : 1);

       constexpr int pos_w=44,num_w=30,tag_w=86;
       const int pos_x=rtl ? (cx+col_w-4-pos_w) : (cx+4);
       const int num_x=rtl ? (pos_x-2-num_w) : (pos_x+pos_w+2);
       const int tag_x=rtl ? (cx+4) : (cx+col_w-4-tag_w);
       const int nm_x=rtl ? (tag_x+tag_w+4) : (num_x+num_w+4);
       const int nm_w=std::max(60,col_w-8-pos_w-num_w-tag_w-10);
       const COLORREF pos_bg=r.is_gk ? RGB(36,118,96) : (hi ? RGB(116,74,24) : RGB(36,78,124));
       fill(dc,pos_x,ry+3,pos_w,rh-6,pos_bg);
       label(dc,r.pos_tag,pos_x+1,ry+4,pos_w-2,rh-8,10,paper,true,centered,true);
       label(dc,r.shirt_num,num_x,ry+4,num_w,rh-8,11,gold,true,centered,true);
       label(dc,r.player_label,nm_x,ry+4,nm_w,rh-8,12,paper,hi,aligned,true);
       label(dc,r.role_or_move,tag_x,ry+4,tag_w,rh-8,11,
             r.is_captain ? gold : (r.is_rival_ace ? RGB(255,184,176) : RGB(176,214,226)),
             hi,rtl ? (DT_TOP|DT_RTLREADING|DT_LEFT) : (DT_TOP|DT_RIGHT),true);
      }
     };
     draw_xi(lv.display_left_xi,lx);
     draw_xi(lv.display_right_xi,rx);

     label(dc,lv.controls_hint,bx+16,by+bh-21,bw-32,16,11,RGB(187,212,198),false,centered,true);
    }
   }
  }
  {
   if(!duel_active && !pbanner.active && !spb.active && !app.extras.preview_xp_card() &&
      !app.extras.preview_match_stats() && !app.extras.preview_subs() && !app.extras.preview_tactics() &&
      !app.extras.preview_lineup()) {
    const auto amv=app.extras.build_action_menu_card_view(
     state,app.content,language,app.mod_manager.name_overrides(language));
    if(amv.active) {
     const bool rtl=amv.right_to_left;
     const UINT reading=rtl ? DT_RTLREADING : 0;
     const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
     const UINT centered=DT_TOP|DT_CENTER|reading;
     const int bx=pitch_left+20,by=pitch_y+14,bw=pitch_w-40,bh=pitch_h-28;
     fill(dc,bx,by,bw,bh,ink);
     outline(dc,bx,by,bw,bh,gold,2);
     outline(dc,bx+3,by+3,bw-6,bh-6,RGB(78,128,148),1);

     constexpr int st_pill_w=138,zone_pill_w=154;
     const int pill_x=rtl ? (bx+14) : (bx+bw-14-st_pill_w);
     const int zone_x=rtl ? (pill_x+st_pill_w+6) : (pill_x-6-zone_pill_w);
     const int hdr_x=rtl ? (zone_x+zone_pill_w+8) : (bx+14);
     const int hdr_w=std::max(140,bw-28-st_pill_w-zone_pill_w-14);
     label(dc,amv.title,hdr_x,by+8,hdr_w,22,15,gold,true,aligned,true);
     const auto ctx_sb=build_classic_action_sidebar_card_view(state,app.content,language,true,false);
     fill(dc,zone_x,by+7,zone_pill_w,22,RGB(18,48,68));
     outline(dc,zone_x,by+7,zone_pill_w,22,RGB(96,178,224),1);
     label(dc,ctx_sb.pitch_context_pill,zone_x+4,by+10,zone_pill_w-8,16,11,RGB(154,224,252),true,centered,true);
     const COLORREF st_bg=amv.selected_affordable ? RGB(22,82,56) : RGB(104,28,34);
     const COLORREF st_bd=amv.selected_affordable ? RGB(96,224,152) : RGB(240,108,104);
     const COLORREF st_fg=amv.selected_affordable ? RGB(196,255,214) : RGB(255,198,196);
     fill(dc,pill_x,by+7,st_pill_w,22,st_bg);
     outline(dc,pill_x,by+7,st_pill_w,22,st_bd,1);
     label(dc,amv.guts_status_badge,pill_x+4,by+10,st_pill_w-8,16,12,st_fg,true,centered,true);
     fill(dc,bx+12,by+33,bw-24,1,RGB(62,102,122));

     // Carrier vs Defender Clash Strip
     const int clash_y=by+38,clash_h=74;
     const int side_w=(bw-44)/2;
     const int lx=bx+14,rx=bx+bw-14-side_w;
     draw_win32_clash_actor_box(dc,app,rtl,aligned,centered,lx,clash_y,side_w,clash_h,
                                amv.display_left_is_carrier,true,
                                amv.display_left_badge,nullptr,amv.display_left_name,
                                amv.display_left_lv_guts,amv.display_left_portrait);
     draw_win32_clash_actor_box(dc,app,rtl,aligned,centered,rx,clash_y,side_w,clash_h,
                                !amv.display_left_is_carrier,false,
                                amv.display_right_badge,nullptr,amv.display_right_name,
                                amv.display_right_lv_guts,amv.display_right_portrait);

     // Action Power vs Defense Pressure Dual-Fill Comparison Bar
     const int pwr_y=by+118;
     label(dc,amv.power_ratio_label,bx+16,pwr_y,bw-32,18,12,gold,true,centered,true);
     const int pbar_x=bx+18,pbar_y=pwr_y+21,pbar_w=bw-36,pbar_h=18;
     const int left_fill=std::clamp((pbar_w*static_cast<int>(amv.left_power_pct))/100,12,pbar_w-12);
     const COLORREF car_bar=RGB(66,174,244),def_bar=RGB(224,96,92);
     fill(dc,pbar_x,pbar_y,left_fill,pbar_h,amv.display_left_is_carrier ? car_bar : def_bar);
     fill(dc,pbar_x+left_fill,pbar_y,pbar_w-left_fill,pbar_h,amv.display_left_is_carrier ? def_bar : car_bar);
     outline(dc,pbar_x,pbar_y,pbar_w,pbar_h,RGB(178,208,224),1);
     fill(dc,pbar_x+left_fill-1,pbar_y-2,2,pbar_h+4,paper);

     // 5 Action Options (Dribble / Pass / One-Two / Shot / Special Move)
     const int opt_hdr_y=by+164;
     label(dc,amv.options_header,bx+18,opt_hdr_y,bw-36,18,12,RGB(168,224,240),true,aligned,true);
     const int row_top=opt_hdr_y+21;
     constexpr int row_stride=33,rh=29;
     for(std::size_t idx=0u;idx<amv.options.size() && idx<5u;++idx) {
      const auto& r=amv.options[idx];
      const int ry=row_top+static_cast<int>(idx)*row_stride;
      const COLORREF rbg=r.selected ? (r.affordable ? RGB(28,68,58) : RGB(86,28,34))
                                    : (r.is_special ? (r.affordable ? RGB(46,24,34) : RGB(48,22,28))
                                                    : (r.affordable ? RGB(16,38,52) : RGB(44,24,30)));
      const COLORREF rbd=r.selected ? gold : (r.is_special ? RGB(214,132,92) : (r.affordable ? RGB(58,98,118) : RGB(154,68,72)));
      fill(dc,bx+18,ry,bw-36,rh,rbg);
      outline(dc,bx+18,ry,bw-36,rh,rbd,r.selected ? 2 : 1);
      if(r.selected || r.is_special) {
       const int acc_x=rtl ? (bx+bw-21) : (bx+18);
       const COLORREF acc_col=r.selected ? (r.affordable ? gold : RGB(240,108,104)) : RGB(222,126,72);
       fill(dc,acc_x,ry+1,3,rh-2,acc_col);
      }

      constexpr int pw_w=104,cost_w=118,bdg_w=108;
      const int row_x=bx+24,row_w=bw-48;
      const int lbl_x=rtl ? (row_x+bdg_w+cost_w+pw_w+12) : row_x;
      const int pw_x=rtl ? (row_x+bdg_w+cost_w+8) : (row_x+row_w-bdg_w-cost_w-pw_w-8);
      const int cost_x=rtl ? (row_x+bdg_w+4) : (row_x+row_w-bdg_w-cost_w-4);
      const int bdg_x=rtl ? row_x : (row_x+row_w-bdg_w);
      const int lbl_w=std::max(140,row_w-pw_w-cost_w-bdg_w-16);
      const std::wstring prefix=r.selected ? L"\u25B6 " : L"  ";
      label(dc,prefix+r.label,lbl_x,ry+5,lbl_w,rh-10,13,r.selected ? gold : paper,r.selected,aligned,true);
      label(dc,r.power_label,pw_x,ry+6,pw_w,rh-12,12,RGB(154,218,248),r.selected,centered,true);
      fill(dc,cost_x,ry+3,cost_w,rh-6,RGB(20,42,58));
      outline(dc,cost_x,ry+3,cost_w,rh-6,r.guts_cost>0u ? RGB(96,158,186) : RGB(72,148,118),1);
      label(dc,r.cost_label,cost_x+2,ry+6,cost_w-4,rh-12,12,RGB(224,230,210),false,centered,true);
      const COLORREF obg=r.affordable ? RGB(22,74,52) : RGB(96,28,34);
      const COLORREF ofg=r.affordable ? RGB(182,250,204) : RGB(255,192,192);
      fill(dc,bdg_x,ry+4,bdg_w,rh-8,obg);
      outline(dc,bdg_x,ry+4,bdg_w,rh-8,r.affordable ? RGB(84,196,136) : RGB(224,96,96),1);
      label(dc,r.status_badge,bdg_x+3,ry+6,bdg_w-6,rh-12,11,ofg,true,centered,true);
     }

     // Guts Cost vs Remaining Guts Meter
     const int gm_y=by+362;
     label(dc,amv.guts_meter_label,bx+18,gm_y,bw-36,18,12,paper,true,aligned,true);
     const int gbar_x=bx+18,gbar_y=gm_y+21,gbar_w=bw-36,gbar_h=16;
     fill(dc,gbar_x,gbar_y,gbar_w,gbar_h,RGB(14,28,38));
     const int gfill=std::clamp((gbar_w*static_cast<int>(amv.remaining_guts_pct))/100,0,gbar_w);
     if(gfill>0) {
      const int gfx=rtl ? (gbar_x+gbar_w-gfill) : gbar_x;
      fill(dc,gfx,gbar_y,gfill,gbar_h,amv.selected_affordable ? RGB(72,212,138) : RGB(222,92,92));
     }
     outline(dc,gbar_x,gbar_y,gbar_w,gbar_h,RGB(128,168,188),1);
     if(gfill>0 && gfill<gbar_w) {
      const int mk_x=rtl ? (gbar_x+gbar_w-gfill-1) : (gbar_x+gfill-1);
      fill(dc,mk_x,gbar_y-1,2,gbar_h+2,paper);
     }

     label(dc,amv.controls_hint,bx+16,by+bh-21,bw-32,16,11,RGB(187,212,198),false,centered,true);
    }
   }
  }
  {
   const bool pk_suppressed_by_modal=
    app.extras.settings_card().active() || app.extras.keybind_help().active() ||
    app.extras.stats_drawer().active() || app.extras.save_browser().active() ||
    app.extras.replay_theater().active() || app.extras.mod_browser().active() ||
    app.preview_pause_menu ||
    (app.paused && (app.extras.focus_loss_paused() || !app.extras.render_check_active()));
   ClassicPenaltyScoreboardDecorInput ps_in{};
   ps_in.active=pk_card.active;
   ps_in.suppressed_by_modal=pk_suppressed_by_modal;
   ps_in.suppress_on_original_render_check=
    app.extras.render_check_active() &&
    app.extras.difficulty().id==agy::DifficultyProfileId::original &&
    !app.preview_penalty_scoreboard && !app.extras.preview_pk_shootout();
   ps_in.sudden_death=pk_card.sudden_death;
   ps_in.home_kicking=pk_card.home_kicking;
   ps_in.stage0=app.classic_flow.original.stage<34u ? app.classic_flow.original.stage : std::uint8_t{0};
   ps_in.round_number=pk_card.round_number;
   ps_in.home_scored=pk_card.home_scored;
   ps_in.away_scored=pk_card.away_scored;
   for(std::size_t i=0u;i<5u;++i) {
    ps_in.home_pips_logical[i]=win32_pk_pip_to_tally(pk_card.home_pips_logical[i]);
    ps_in.away_pips_logical[i]=win32_pk_pip_to_tally(pk_card.away_pips_logical[i]);
   }
   ps_in.kicker_stamina=field.roster[pk_card.kicker_slot<22u ? pk_card.kicker_slot : 10u].stamina;
   ps_in.kicker_accuracy_pct=pk_card.accuracy_pct;
   ps_in.keeper_stamina=field.roster[pk_card.keeper_slot<22u ? pk_card.keeper_slot : 11u].stamina;
   ps_in.keeper_read_pct=pk_card.keeper_read_pct;
   ps_in.sprite_pack=app.sprite_renderer ? &*app.sprite_renderer : nullptr;
   ps_in.language=language;
   const auto ps_decor=build_classic_penalty_scoreboard_decor_view(ps_in);
   if(!duel_active && !app.extras.preview_period_banner() && !app.extras.preview_set_piece() && !spb.active &&
      !app.extras.preview_xp_card() && !app.extras.preview_match_stats() && !app.extras.preview_subs() &&
      !app.extras.preview_tactics() && !app.extras.preview_lineup() && !app.extras.preview_action_menu() &&
      ps_decor.active) {
    const bool rtl=pk_card.right_to_left;
    const UINT reading=rtl ? DT_RTLREADING : 0;
    const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
    const UINT centered=DT_TOP|DT_CENTER|reading;
    const int bx=pitch_left+20,by=pitch_y+14,bw=pitch_w-40,bh=pitch_h-28;
    fill(dc,bx,by,bw,bh,ink);
    outline(dc,bx,by,bw,bh,pk_card.sudden_death ? RGB(246,118,108) : gold,2);
    outline(dc,bx+3,by+3,bw-6,bh-6,RGB(78,128,148),1);
    fill(dc,ps_decor.active_edge_on_right ? (bx+bw-5) : (bx+2),by+3,3,bh-6,
         pk_card.sudden_death ? RGB(246,118,108) : gold);

    const auto pk_decor=build_classic_pk_shootout_decor_view(
     true,pk_card.sudden_death,pk_card.round_number,
     pk_card.selected_direction,pk_card.home_kicking,language);
    constexpr int rnd_w=156,mode_w=56;
    const int rnd_x=rtl ? (bx+14) : (bx+bw-14-rnd_w);
    const int mode_x=rtl ? (rnd_x+rnd_w+6) : (rnd_x-6-mode_w);
    const int hdr_x=rtl ? (mode_x+mode_w+8) : (bx+14);
    const int hdr_w=std::max(160,bw-28-rnd_w-mode_w-14);
    label(dc,ps_decor.header_title,hdr_x,by+8,hdr_w,22,15,gold,true,aligned,true);
    const COLORREF mbg=pk_card.sudden_death ? RGB(124,32,40) : RGB(20,76,58);
    const COLORREF mbd=pk_card.sudden_death ? RGB(246,118,108) : gold;
    fill(dc,mode_x,by+7,mode_w,22,mbg);
    outline(dc,mode_x,by+7,mode_w,22,mbd,1);
    label(dc,pk_decor.mode_chip,mode_x+3,by+10,mode_w-6,16,12,gold,true,centered,true);
    const COLORREF rbg=pk_card.sudden_death ? RGB(108,28,36) : RGB(22,74,56);
    const COLORREF rbd=pk_card.sudden_death ? RGB(246,118,108) : gold;
    fill(dc,rnd_x,by+7,rnd_w,22,rbg);
    outline(dc,rnd_x,by+7,rnd_w,22,rbd,1);
    label(dc,pk_card.round_badge,rnd_x+4,by+10,rnd_w-8,16,12,paper,true,centered,true);
    fill(dc,bx+12,by+33,bw-24,1,RGB(62,102,122));

    // 5-Pip Scorecard Bar + Mirrored Team Kit Swatches
    const int pk_y=by+38,pk_h=38;
    fill(dc,bx+14,pk_y,bw-28,pk_h,RGB(16,38,52));
    outline(dc,bx+14,pk_y,bw-28,pk_h,RGB(68,112,136),1);
    constexpr int score_w=120,tag_w=58,pip_s=24,pip_gap=5;
    const int score_x=bx+(bw-score_w)/2;
    fill(dc,score_x,pk_y+5,score_w,28,RGB(28,58,76));
    outline(dc,score_x,pk_y+5,score_w,28,gold,1);
    label(dc,ps_decor.running_score_badge,score_x+4,pk_y+9,score_w-8,20,14,gold,true,centered,true);

    draw_win32_kit_chip(dc,bx+18,pk_y+12,9,5,14,ps_decor.display_left_kit,paper);
    const int l_tag_x=bx+35;
    const int l_pips_x=l_tag_x+tag_w+6;
    label(dc,pk_card.left_team_tag,l_tag_x,pk_y+10,tag_w,18,13,
          rtl ? RGB(255,168,156) : RGB(142,218,255),true,centered,true);
    for(std::size_t i=0u;i<5u;++i) {
     draw_win32_pk_pip(dc,ps_decor,l_pips_x+static_cast<int>(i)*(pip_s+pip_gap),pk_y+7,pip_s,
                       ps_decor.display_left_pips[i],i==ps_decor.active_pip_index);
    }
    draw_win32_kit_chip(dc,bx+bw-32,pk_y+12,9,5,14,ps_decor.display_right_kit,paper);
    const int r_tag_x=bx+bw-35-tag_w;
    const int r_pips_x=r_tag_x-6-(5*pip_s+4*pip_gap);
    label(dc,pk_card.right_team_tag,r_tag_x,pk_y+10,tag_w,18,13,
          rtl ? RGB(142,218,255) : RGB(255,168,156),true,centered,true);
    for(std::size_t i=0u;i<5u;++i) {
     draw_win32_pk_pip(dc,ps_decor,r_pips_x+static_cast<int>(i)*(pip_s+pip_gap),pk_y+7,pip_s,
                       ps_decor.display_right_pips[i],i==ps_decor.active_pip_index);
    }

    // Kicker vs Rival Keeper Clash Boxes
    const int clash_y=by+84,clash_h=78;
    const int side_w=(bw-44)/2;
    const int lx=bx+14,rx=bx+bw-14-side_w;
    draw_win32_clash_actor_box(dc,app,rtl,aligned,centered,lx,clash_y,side_w,clash_h,
                               pk_card.display_left_is_kicker,true,
                               pk_card.display_left_badge,
                               pk_card.display_left_is_kicker ? &pk_decor.shooter_stance_badge : &pk_decor.keeper_stance_badge,
                               pk_card.display_left_name,pk_card.display_left_stats,pk_card.display_left_portrait);
    draw_win32_clash_actor_box(dc,app,rtl,aligned,centered,rx,clash_y,side_w,clash_h,
                               !pk_card.display_left_is_kicker,false,
                               pk_card.display_right_badge,
                               !pk_card.display_left_is_kicker ? &pk_decor.shooter_stance_badge : &pk_decor.keeper_stance_badge,
                               pk_card.display_right_name,pk_card.display_right_stats,pk_card.display_right_portrait);

    // Turn Banner + Sudden-Death Indicator Strip
    {
     const int turn_y=by+167,turn_h=24;
     constexpr int sd_w=210,gap_t=10;
     const int sd_x=rtl ? (bx+16) : (bx+bw-16-sd_w);
     const int tb_x=rtl ? (sd_x+sd_w+gap_t) : (bx+16);
     const int tb_w=std::max(160,bw-32-sd_w-gap_t);
     const COLORREF tbg=pk_card.home_kicking ? RGB(18,58,84) : RGB(76,34,42);
     const COLORREF tbd=pk_card.home_kicking ? RGB(96,196,246) : RGB(246,162,96);
     fill(dc,tb_x,turn_y,tb_w,turn_h,tbg);
     outline(dc,tb_x,turn_y,tb_w,turn_h,tbd,1);
     label(dc,pk_card.turn_banner,tb_x+8,turn_y+4,tb_w-16,16,12,gold,true,centered,true);
     const COLORREF sbg=pk_card.sudden_death ? RGB(124,28,36) : RGB(18,52,66);
     const COLORREF sbd=pk_card.sudden_death ? RGB(246,118,108) : RGB(84,148,172);
     fill(dc,sd_x,turn_y,sd_w,turn_h,sbg);
     outline(dc,sd_x,turn_y,sd_w,turn_h,sbd,1);
     label(dc,pk_card.sudden_death_badge,sd_x+6,turn_y+4,sd_w-12,16,11,pk_card.sudden_death ? gold : paper,true,centered,true);
    }

    // 3-Column Shot / Dive Direction Selector
    const int dir_hdr_y=by+196;
    label(dc,pk_card.direction_heading,bx+16,dir_hdr_y,bw-32,20,13,gold,true,centered,true);
    const int dir_y=by+218,dir_h=56,dir_gap=12;
    const int btn_w=(bw-36-2*dir_gap)/3;
    for(std::size_t idx=0u;idx<3u;++idx) {
     const bool sel=(idx==pk_card.selected_direction);
     const int dx=bx+18+static_cast<int>(idx)*(btn_w+dir_gap);
     fill(dc,dx,dir_y,btn_w,dir_h,sel ? RGB(26,74,58) : RGB(16,38,52));
     outline(dc,dx,dir_y,btn_w,dir_h,sel ? gold : RGB(62,102,122),sel ? 2 : 1);
     const COLORREF gcol=sel ? gold : RGB(84,128,150);
     if(idx==0u) {
      fill(dc,dx+6,dir_y+6,16,2,gcol);
      fill(dc,dx+6,dir_y+6,2,10,gcol);
     } else if(idx==1u) {
      fill(dc,dx+btn_w/2-11,dir_y+6,22,2,gcol);
     } else {
      fill(dc,dx+btn_w-22,dir_y+6,16,2,gcol);
      fill(dc,dx+btn_w-8,dir_y+6,2,10,gcol);
     }
     const std::wstring lbl=(sel ? L"\u25B6 " : L"") + pk_card.direction_labels[idx];
     label(dc,lbl,dx+8,dir_y+16,btn_w-16,24,16,sel ? gold : paper,true,centered,true);
    }

    // Pressure, Stamina/Tech Pills & Accuracy Banner Box
    const int pr_y=by+282,pr_h=124;
    fill(dc,bx+18,pr_y,bw-36,pr_h,RGB(16,36,50));
    outline(dc,bx+18,pr_y,bw-36,pr_h,RGB(68,112,136),1);
    label(dc,pk_card.pressure_banner,bx+28,pr_y+10,bw-56,20,13,paper,true,centered,true);

    const int bar_x=bx+34,bar_y=pr_y+36,bar_w=bw-68,bar_h=16;
    const unsigned left_v=rtl ? pk_card.keeper_read_pct : pk_card.accuracy_pct;
    const unsigned tot_v=std::max<unsigned>(1u,unsigned(pk_card.accuracy_pct)+unsigned(pk_card.keeper_read_pct));
    const int left_fill=std::clamp(static_cast<int>((unsigned(bar_w)*left_v)/tot_v),20,bar_w-20);
    const COLORREF kick_c=RGB(72,208,144),keep_c=RGB(224,96,92);
    fill(dc,bar_x,bar_y,left_fill,bar_h,rtl ? keep_c : kick_c);
    fill(dc,bar_x+left_fill,bar_y,bar_w-left_fill,bar_h,rtl ? kick_c : keep_c);
    outline(dc,bar_x,bar_y,bar_w,bar_h,RGB(178,208,224),1);
    fill(dc,bar_x+left_fill-1,bar_y-2,2,bar_h+4,paper);
    const int st_y=pr_y+60,st_h=26,st_gap=12;
    const int st_w=(bw-68-st_gap)/2;
    const int st_lx=bx+34,st_rx=st_lx+st_w+st_gap;
    const int kick_px=rtl ? st_rx : st_lx;
    const int keep_px=rtl ? st_lx : st_rx;
    fill(dc,kick_px,st_y,st_w,st_h,RGB(18,52,72));
    outline(dc,kick_px,st_y,st_w,st_h,RGB(96,196,246),1);
    label(dc,ps_decor.kicker_stamina_tech_pill,kick_px+6,st_y+4,st_w-12,18,11,RGB(164,230,255),true,centered,true);
    fill(dc,keep_px,st_y,st_w,st_h,RGB(62,26,34));
    outline(dc,keep_px,st_y,st_w,st_h,RGB(236,118,112),1);
    label(dc,ps_decor.keeper_stamina_tech_pill,keep_px+6,st_y+4,st_w-12,18,11,RGB(255,188,182),true,centered,true);
    label(dc,pk_decor.aim_zone_summary,bx+28,pr_y+95,bw-56,20,12,gold,true,centered,true);

    draw_win32_contextual_legend_strip(
     dc,bx+18,by+bh-30,bw-36,24,ClassicContextualLegendContext::pk_hud,language,false,
     RGB(20,56,46),gold,true);
   }
  }
  {
   if(!duel_active && !app.extras.preview_period_banner() && !app.extras.preview_set_piece() && !spb.active &&
      !app.extras.preview_xp_card() && !app.extras.preview_match_stats() && !app.extras.preview_subs() &&
      !app.extras.preview_tactics() && !app.extras.preview_lineup() && !app.extras.preview_action_menu() &&
      !app.extras.preview_pk_shootout() && app.extras.preview_story_cutscene()) {
    const auto sc=app.extras.build_story_cutscene_view(
     state,app.story,app.classic_flow,language,app.mod_manager.name_overrides(language));
    if(sc.active) {
     const auto sdec=build_classic_story_intermission_decor_view(
      sc.stage_zero_based,app.sprite_renderer,sc.speaker_on_display_left,language);
     const bool rtl=sc.right_to_left;
     const UINT reading=rtl ? DT_RTLREADING : 0;
     const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
     const UINT centered=DT_TOP|DT_CENTER|reading;
     const UINT body_align=DT_TOP|DT_WORDBREAK|reading|(rtl ? DT_RIGHT : DT_LEFT);
     const int bx=pitch_left+20,by=pitch_y+14,bw=pitch_w-40,bh=pitch_h-28;
     fill(dc,bx,by,bw,bh,RGB(10,22,34));

     // Top Atmospheric Vignette Stage Card
     const int top_h=220;
     fill(dc,bx,by,bw,top_h,RGB(14,30,52));
     fill(dc,bx,by+142,bw,top_h-142,RGB(20,58,44));
     fill(dc,bx+8,by+142,bw-16,2,RGB(96,158,132));
     outline(dc,bx,by,bw,top_h,gold,2);
     outline(dc,bx+3,by+3,bw-6,top_h-6,RGB(78,128,148),1);

     constexpr int ch_w=214;
     const int hdr_x=rtl ? (bx+14+ch_w+8) : (bx+14);
     const int hdr_w=std::max(180,bw-28-ch_w-8);
     const int ch_x=rtl ? (bx+14) : (bx+bw-14-ch_w);
     label(dc,sc.title,hdr_x,by+9,hdr_w,22,15,gold,true,aligned,true);
     fill(dc,ch_x,by+8,ch_w,22,RGB(22,70,58));
     outline(dc,ch_x,by+8,ch_w,22,gold,1);
     label(dc,sc.stage_chapter_pill,ch_x+4,by+11,ch_w-8,16,12,paper,true,centered,true);
     fill(dc,bx+12,by+35,bw-24,1,RGB(62,102,122));

     // Crest Badges w/ Jersey Swatches & Scene Caption
     constexpr int crest_w=154;
     const int lc_x=bx+18,rc_x=bx+bw-18-crest_w;
     const int cap_x=lc_x+crest_w+10,cap_w=std::max(140,rc_x-cap_x-10);
     auto draw_crest_pill=[&](int px,int py,int pw,const std::wstring& lbl,
                              const ClassicTeamKit& kit,bool is_home_tint) {
      const COLORREF bg=is_home_tint ? RGB(22,58,88) : RGB(68,28,36);
      const COLORREF bd=is_home_tint ? RGB(96,196,246) : RGB(236,118,112);
      fill(dc,px,py,pw,24,bg);
      outline(dc,px,py,pw,24,bd,1);
      const int sw_x=rtl ? (px+pw-20) : (px+5);
      fill(dc,sw_x,py+5,14,14,RGB(kit.jersey_primary.r,kit.jersey_primary.g,kit.jersey_primary.b));
      fill(dc,sw_x+4,py+6,6,12,RGB(kit.jersey_secondary.r,kit.jersey_secondary.g,kit.jersey_secondary.b));
      outline(dc,sw_x,py+5,14,14,paper,1);
      const int tx=rtl ? (px+4) : (sw_x+18);
      label(dc,lbl,tx,py+4,pw-26,16,12,paper,true,centered,true);
     };
     draw_crest_pill(lc_x,by+42,crest_w,sc.display_left_crest,sdec.display_left_kit,!rtl);
     label(dc,sc.scene_caption,cap_x,by+46,cap_w,18,12,RGB(196,232,216),true,centered,true);
     draw_crest_pill(rc_x,by+42,crest_w,sc.display_right_crest,sdec.display_right_kit,rtl);

     // Inward-facing Spotlight Portraits w/ 3px Active Speaker Accent
     constexpr int p_sz=116;
     const int lp_x=bx+44,rp_x=bx+bw-44-p_sz,p_y=by+80;
     fill(dc,lp_x-6,p_y-6,p_sz+12,p_sz+12,sc.speaker_on_display_left ? RGB(34,76,62) : RGB(18,40,56));
     outline(dc,lp_x-6,p_y-6,p_sz+12,p_sz+12,sc.speaker_on_display_left ? gold : RGB(78,120,144),
             sc.speaker_on_display_left ? 2 : 1);
     if(sc.speaker_on_display_left) {
      fill(dc,lp_x-6,p_y-6,4,p_sz+12,RGB(255,212,92));
     }
     render_classic_story_portrait_card(dc,app,sc.display_left_portrait,lp_x,p_y,p_sz);

     fill(dc,rp_x-6,p_y-6,p_sz+12,p_sz+12,!sc.speaker_on_display_left ? RGB(34,76,62) : RGB(18,40,56));
     outline(dc,rp_x-6,p_y-6,p_sz+12,p_sz+12,!sc.speaker_on_display_left ? gold : RGB(78,120,144),
             !sc.speaker_on_display_left ? 2 : 1);
     if(!sc.speaker_on_display_left) {
      fill(dc,rp_x+p_sz+2,p_y-6,4,p_sz+12,RGB(255,212,92));
     }
     render_classic_story_portrait_card(dc,app,sc.display_right_portrait,rp_x,p_y,p_sz);

     // Center Spotlight Speaker Callout w/ Directional Indicator
     const int mid_x=lp_x+p_sz+24,mid_w=std::max(140,rp_x-mid_x-24);
     fill(dc,mid_x,p_y+14,mid_w,76,RGB(16,38,54));
     outline(dc,mid_x,p_y+14,mid_w,76,gold,1);
     fill(dc,sc.speaker_on_display_left ? (mid_x+1) : (mid_x+mid_w-4),p_y+15,3,74,gold);
     fill(dc,mid_x+16,p_y+19,mid_w-32,18,RGB(24,66,56));
     outline(dc,mid_x+16,p_y+19,mid_w-32,18,RGB(88,184,148),1);
     label(dc,sdec.speaker_direction_tag,mid_x+18,p_y+20,mid_w-36,16,11,RGB(198,255,220),true,centered,true);
     label(dc,sc.speaker_name,mid_x+8,p_y+42,mid_w-16,22,16,gold,true,centered,true);
     label(dc,sc.club_tag,mid_x+8,p_y+66,mid_w-16,18,12,RGB(174,224,240),false,centered,true);

     // Bottom Framed Dialogue Panel
     const int bot_y=by+top_h+8,bot_h=bh-top_h-8;
     fill(dc,bx,bot_y,bw,bot_h,ink);
     outline(dc,bx,bot_y,bw,bot_h,paper,3);
     outline(dc,bx+4,bot_y+4,bw-8,bot_h-8,gold,1);

     constexpr int spk_w=220,pg_w=96;
     const int spk_x=rtl ? (bx+bw-16-spk_w) : (bx+16);
     const int pg_x=rtl ? (bx+16) : (bx+bw-16-pg_w);
     const int clb_x=rtl ? (pg_x+pg_w+10) : (spk_x+spk_w+10);
     const int clb_w=std::max(120,bw-32-spk_w-pg_w-20);

     fill(dc,spk_x,bot_y+12,spk_w,28,RGB(24,68,58));
     outline(dc,spk_x,bot_y+12,spk_w,28,gold,1);
     fill(dc,rtl ? (spk_x+spk_w-3) : spk_x,bot_y+13,3,26,RGB(255,212,92));
     label(dc,sc.speaker_name,spk_x+8,bot_y+16,spk_w-16,20,15,gold,true,centered,true);
     label(dc,sc.club_tag,clb_x,bot_y+17,clb_w,20,13,RGB(174,224,240),true,aligned,true);

     fill(dc,pg_x,bot_y+13,pg_w,26,RGB(20,46,66));
     outline(dc,pg_x,bot_y+13,pg_w,26,RGB(96,158,186),1);
     label(dc,sc.page_indicator,pg_x+4,bot_y+17,pg_w-8,18,13,paper,true,centered,true);

     fill(dc,bx+14,bot_y+46,bw-28,1,RGB(62,102,122));
     label(dc,sc.dialogue_body,bx+20,bot_y+56,bw-40,bot_h-108,20,paper,false,body_align,true);

     // Structured Next-Action Button Strip
     constexpr int act_gap=10;
     const int act_y=bot_y+bot_h-38,act_h=26;
     const int act_w=(bw-40-act_gap*2)/3;
     for(std::size_t col=0u;col<3u;++col) {
      const auto& act=sdec.story_actions[col];
      const int ax=bx+20+static_cast<int>(col)*(act_w+act_gap);
      const COLORREF abg=act.primary ? RGB(28,82,62) : RGB(20,42,58);
      const COLORREF abd=act.primary ? gold : RGB(76,112,132);
      const COLORREF afg=act.primary ? RGB(255,244,196) : RGB(214,232,226);
      fill(dc,ax,act_y,act_w,act_h,abg);
      outline(dc,ax,act_y,act_w,act_h,abd,1);
      if(act.primary) {
       fill(dc,rtl ? (ax+act_w-4) : (ax+1),act_y+2,3,act_h-4,RGB(255,208,84));
      }
      constexpr int ktag_w=64;
      const int kx=rtl ? (ax+6) : (ax+act_w-6-ktag_w);
      fill(dc,kx,act_y+4,ktag_w,act_h-8,RGB(16,32,44));
      outline(dc,kx,act_y+4,ktag_w,act_h-8,act.primary ? gold : RGB(82,118,136),1);
      label(dc,act.key_tag,kx+2,act_y+5,ktag_w-4,act_h-10,11,act.primary ? gold : paper,true,centered,true);
      const int lx=rtl ? (kx+ktag_w+6) : (ax+10);
      const int lw=act_w-ktag_w-20;
      label(dc,act.label,lx,act_y+3,lw,act_h-6,13,afg,act.primary,centered,true);
     }
    }
   }
  }
 }
 render_layers_overlays_and_modals(dc,app,state,language,rtl,pitch_left,ct2_viewport_active);
}

void render_layers_overlays_and_modals(
 HDC dc,const App& app,const MatchRuntimeState& state,ClassicLanguage language,bool rtl,int pitch_left,bool ct2_viewport_active) {
 const auto& field=state.session.current.field;
 const UINT reading=rtl ? DT_RTLREADING : 0;
 const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
 const UINT centered=DT_TOP|DT_CENTER|reading;
 if(app.password_ui.active)render_classic_password_overlay(dc,app,language);
 if(app.extras.campaign_loop().intro_active())render_classic_campaign_intro_overlay(dc,app,language,pitch_left);
 if(app.story.active())render_classic_story_box(dc,app,language,pitch_left);
 if(app.extras.frontend_active())render_classic_frontend_overlay(dc,app,language,pitch_left);
 if(app.extras.mod_browser().active())render_classic_mod_browser_overlay(dc,app,language,pitch_left);
 if(app.extras.save_browser().active())render_classic_save_browser_overlay(dc,app,language,pitch_left);
 if(app.extras.replay_theater().active()) {
  const auto& rt=app.extras.replay_theater();
  const auto tl=rt.build_timeline_view(language);
  const auto rdecor=build_classic_replay_theater_hud_decor_view(
   tl.current_frame,tl.total_frames,tl.progress_pct,tl.playing,
   app.foundation,app.foundation.original_rules_locked(),language);
  const auto rsd=build_classic_replay_scrubber_decor_view(
   tl.current_frame,tl.total_frames,tl.playing,tl.speed_badge,language);
  const int bx=pitch_left+22,bw=pitch_w-44,bh=204,by=pitch_y+pitch_h-bh-10;
  fill(dc,bx,by,bw,bh,ink);
  outline(dc,bx,by,bw,bh,gold,3);
  outline(dc,bx+4,by+4,bw-8,bh-8,paper,1);
  fill(dc,rtl ? (bx+bw-3) : bx,by,3,bh,gold);
  constexpr int pp_w=126,spd_w=124,gap_h=8;
  const int title_x=rtl ? (bx+18+pp_w+gap_h+spd_w+gap_h) : (bx+18);
  const int title_w=std::max(120,bw-36-pp_w-spd_w-gap_h*2);
  const int pp_x=rtl ? (bx+18+spd_w+gap_h) : (bx+bw-18-pp_w-gap_h-spd_w);
  const int spd_x=rtl ? (bx+18) : (bx+bw-18-spd_w);
  label(dc,rt.title_text(language),title_x,by+10,title_w,24,18,gold,true,aligned,true);
  const COLORREF pp_bg=tl.playing ? RGB(20,76,54) : RGB(68,52,24);
  const COLORREF pp_bd=tl.playing ? RGB(96,214,152) : gold;
  const COLORREF pp_fg=tl.playing ? RGB(196,255,214) : gold;
  fill(dc,pp_x,by+10,pp_w,24,pp_bg);
  outline(dc,pp_x,by+10,pp_w,24,pp_bd,1);
  if(tl.playing) {
   const int ix=rtl ? (pp_x+pp_w-16) : (pp_x+9),iy=by+16;
   POINT tri[3]={{ix,iy},{ix,iy+11},{ix+(rtl?-8:8),iy+5}};
   const auto br=CreateSolidBrush(pp_fg);
   const auto pn=CreatePen(PS_SOLID,1,pp_fg);
   const auto ob=SelectObject(dc,br);
   const auto op=SelectObject(dc,pn);
   Polygon(dc,tri,3);
   SelectObject(dc,ob);
   SelectObject(dc,op);
   DeleteObject(br);
   DeleteObject(pn);
  } else {
   const int ix=rtl ? (pp_x+pp_w-18) : (pp_x+9),iy=by+16;
   fill(dc,ix,iy,3,11,pp_fg);
   fill(dc,ix+5,iy,3,11,pp_fg);
  }
  const int pp_tx=rtl ? (pp_x+4) : (pp_x+20);
  label(dc,rsd.playback_status_pill,pp_tx,by+14,pp_w-24,16,11,pp_fg,true,centered,true);
  fill(dc,spd_x,by+10,spd_w,24,RGB(28,62,82));
  outline(dc,spd_x,by+10,spd_w,24,gold,1);
  label(dc,rt.localized_rate_label(language),spd_x+4,by+14,spd_w-8,16,12,gold,true,centered,true);

  {
   constexpr int fc_w=154;
   const int fc_x=rtl ? (bx+18) : (bx+bw-18-fc_w);
   const int sl_x=rtl ? (bx+18+fc_w+10) : (bx+18);
   const int sl_w=std::max(140,bw-36-fc_w-10);
   label(dc,rt.status_line_text(language),sl_x,by+38,sl_w,20,14,paper,true,aligned,true);
   fill(dc,fc_x,by+37,fc_w,20,RGB(18,46,64));
   outline(dc,fc_x,by+37,fc_w,20,RGB(96,178,214),1);
   label(dc,rsd.frame_counter_pill,fc_x+4,by+39,fc_w-8,16,11,RGB(198,242,255),true,centered,true);
  }
  if(!rdecor.fx_pin_badge.empty()) {
   constexpr int fx_w=134;
   const int fx_x=rtl ? (bx+18) : (bx+bw-18-fx_w);
   const int meta_x=rtl ? (fx_x+10+fx_w) : (bx+18);
   const int meta_w=std::max(120,bw-36-fx_w-10);
   label(dc,rt.clip_meta_line_text(language,app.extras.audio_settings().auto_replay_on_goal),
         meta_x,by+60,meta_w,20,13,RGB(154,224,238),true,aligned,true);
   fill(dc,fx_x,by+58,fx_w,22,RGB(20,52,66));
   outline(dc,fx_x,by+58,fx_w,22,RGB(96,224,248),1);
   label(dc,rdecor.fx_pin_badge,fx_x+4,by+60,fx_w-8,18,12,RGB(168,242,255),true,centered,true);
  } else {
   label(dc,rt.clip_meta_line_text(language,app.extras.audio_settings().auto_replay_on_goal),
         bx+18,by+60,bw-36,20,13,RGB(154,224,238),true,aligned,true);
  }

  {
   constexpr int end_w=54;
   const int row_y=by+84;
   const int left_end_x=bx+18;
   const int bar_x=left_end_x+end_w+8;
   const int right_end_x=bx+bw-18-end_w;
   const int bar_w=std::max(80,right_end_x-8-bar_x);
   const int bar_y=row_y+3,bar_h=16;
   label(dc,rtl ? tl.range_end_label : tl.range_start_label,left_end_x,row_y+3,end_w,18,12,RGB(187,212,198),true,centered,true);
   label(dc,rtl ? tl.range_start_label : tl.range_end_label,right_end_x,row_y+3,end_w,18,12,RGB(187,212,198),true,centered,true);
   fill(dc,bar_x,bar_y,bar_w,bar_h,RGB(14,30,42));
   if(rdecor.total_steps>2u && rdecor.total_steps<=32u) {
    for(std::uint32_t s=1u;s+1u<rdecor.total_steps;++s) {
     const int sx_off=(bar_w*static_cast<int>(s))/static_cast<int>(rdecor.total_steps-1u);
     const int sx=rtl ? (bar_x+bar_w-sx_off) : (bar_x+sx_off);
     fill(dc,sx,bar_y+3,1,bar_h-6,RGB(48,76,94));
    }
   }
   const int fw=(bar_w*static_cast<int>(tl.progress_pct))/100;
   if(fw>0) {
    const int fx=rtl ? (bar_x+bar_w-fw) : bar_x;
    fill(dc,fx,bar_y,fw,bar_h,tl.playing ? RGB(72,214,148) : RGB(84,192,232));
    const int tip_w=std::min(4,fw);
    const int tip_x=rtl ? fx : (fx+fw-tip_w);
    fill(dc,tip_x,bar_y,tip_w,bar_h,gold);
   }
   for(const auto& tk:tl.bookmark_ticks) {
    const int off=static_cast<int>(tk.ratio*static_cast<double>(std::max(1,bar_w-4)));
    const int tx=rtl ? (bar_x+bar_w-2-off) : (bar_x+1+off);
    const COLORREF tc=(tk.kind==agy::ReplayBookmarkKind::goal) ? gold
     : ((tk.kind==agy::ReplayBookmarkKind::halftime || tk.kind==agy::ReplayBookmarkKind::full_time) ? RGB(120,214,240) : RGB(180,206,218));
    fill(dc,tx,bar_y+1,2,bar_h-2,tc);
   }
   outline(dc,bar_x,bar_y,bar_w,bar_h,tl.playing ? RGB(96,214,152) : gold,1);
   for(const auto& pin:build_classic_replay_fx_pins(app.foundation,true)) {
    const int off=static_cast<int>(pin.ratio*static_cast<double>(std::max(1,bar_w-6)));
    const int px_pin=rtl ? (bar_x+bar_w-4-off) : (bar_x+1+off);
    const COLORREF pcol=(pin.kind==ClassicReplayFxPinKind::goal_or_boss) ? gold : RGB(96,224,248);
    fill(dc,px_pin,bar_y-3,3,3,pcol);
    fill(dc,px_pin+1,bar_y,1,bar_h-1,pcol);
   }
  }

  {
   constexpr int stp_w=148;
   const int stp_x=rtl ? (bx+bw-18-stp_w) : (bx+18);
   const int det_x=rtl ? (bx+18) : (stp_x+stp_w+10);
   const int det_w=std::max(120,bw-36-stp_w-10);
   fill(dc,stp_x,by+109,stp_w,22,RGB(22,52,68));
   outline(dc,stp_x,by+109,stp_w,22,RGB(96,214,152),1);
   label(dc,rdecor.step_counter_badge,stp_x+4,by+111,stp_w-8,18,12,RGB(188,250,216),true,centered,true);
   label(dc,rt.frame_detail_text(language),det_x,by+110,det_w,20,13,RGB(187,212,198),false,aligned,true);
  }
  if(!rt.status_message().empty()) {
   label(dc,rt.status_message(),bx+18,by+136,bw-36,18,12,gold,true,aligned,true);
  } else {
   const auto ch_line=build_classic_choreo_replay_telemetry_line(
    app.duel_cutin.resolved_choreo(),
    app.duel_cutin.choreo_bridge().current_tick(),
    language);
   label(dc,ch_line,bx+18,by+136,bw-36,18,12,RGB(154,224,238),true,aligned,true);
  }
  draw_win32_contextual_legend_strip(
   dc,bx+18,by+bh-34,bw-36,24,ClassicContextualLegendContext::replay_theater,language,false,
   RGB(22,68,54),gold,false);
 }
 if(app.extras.keybind_help().active()) {
  const auto& help=app.extras.keybind_help();
  const auto fdecor=build_classic_f1_controls_card_decor_view(
   app.foundation.original_rules_locked(),help.listening(),language);
  const auto sdecor=build_classic_settings_controls_decor_view(
   app.audio_mixer,app.extras.shader_label(language),
   app.extras.difficulty_badge(language),!app.foundation.original_rules_locked(),language);
  const int bx=pitch_left+26,by=pitch_y+14,bw=pitch_w-52,bh=pitch_h-28;
  fill(dc,bx,by,bw,bh,ink);
  outline(dc,bx,by,bw,bh,gold,3);
  outline(dc,bx+4,by+4,bw-8,bh-8,paper,1);
  fill(dc,sdecor.active_edge_on_right ? (bx+bw-6) : (bx+3),by+4,3,std::max(8,bh-8),gold);
  {
   constexpr int lp_w=108,dp_w=120;
   const int lp_x=rtl ? (bx+bw-18-lp_w) : (bx+18);
   const int dp_x=rtl ? (bx+18) : (bx+bw-18-dp_w);
   const int ttl_x=bx+18+dp_w+8;
   const int ttl_w=std::max(120,bw-36-lp_w-dp_w-16);
   fill(dc,lp_x,by+9,lp_w,22,RGB(22,52,72));
   outline(dc,lp_x,by+9,lp_w,22,RGB(96,178,214),1);
   label(dc,sdecor.language_pill,lp_x+4,by+11,lp_w-8,18,11,RGB(188,234,252),true,centered,true);
   label(dc,help.title_text(language),ttl_x,by+8,ttl_w,26,18,gold,true,centered,true);
   fill(dc,dp_x,by+9,dp_w,22,sdecor.rebirth_unlocked ? RGB(22,74,56) : RGB(28,54,72));
   outline(dc,dp_x,by+9,dp_w,22,sdecor.rebirth_unlocked ? gold : RGB(96,158,186),1);
   label(dc,sdecor.difficulty_pill,dp_x+4,by+11,dp_w-8,18,11,sdecor.rebirth_unlocked ? gold : paper,true,centered,true);
  }

  const int s1_x=bx+16,s1_y=by+40,s1_w=bw-32,s1_h=178;
  fill(dc,s1_x,s1_y,s1_w,s1_h,RGB(16,36,50));
  outline(dc,s1_x,s1_y,s1_w,s1_h,RGB(78,138,168),1);
  constexpr int rb_w=198,win_w=104;
  const int s1_tx=rtl ? (s1_x+10+rb_w+8+win_w+8) : (s1_x+10);
  const int s1_tw=std::max(100,s1_w-20-rb_w-win_w-18);
  const int rb_x=rtl ? (s1_x+10) : (s1_x+s1_w-10-rb_w);
  const int win_x=rtl ? (rb_x+rb_w+8) : (rb_x-win_w-8);
  label(dc,fdecor.field_section_title,s1_tx,s1_y+4,s1_tw,20,13,gold,true,aligned,true);
  const auto win_lbl=help.rows_window_label(language);
  fill(dc,win_x,s1_y+3,win_w,20,RGB(22,48,66));
  outline(dc,win_x,s1_y+3,win_w,20,RGB(84,152,184),1);
  label(dc,win_lbl,win_x+4,s1_y+5,win_w-8,16,11,RGB(188,234,252),true,centered,true);
  fill(dc,rb_x,s1_y+3,rb_w,20,help.listening() ? RGB(96,52,28) : RGB(24,56,74));
  outline(dc,rb_x,s1_y+3,rb_w,20,help.listening() ? RGB(255,220,120) : RGB(96,178,208),1);
  label(dc,fdecor.rebind_badge,rb_x+4,s1_y+5,rb_w-8,16,11,
        help.listening() ? RGB(255,224,132) : RGB(188,234,252),true,centered,true);

  const auto rows=help.build_rows(&app.classic_input_map,&app.extras.custom_keybinds(),language);
  const std::size_t first_row=std::min<std::size_t>(
      help.scroll_offset(),
      rows.size()>ClassicKeybindHelpOverlay::kVisibleRowCount
          ? rows.size()-ClassicKeybindHelpOverlay::kVisibleRowCount : std::size_t{0u});
  const int row_h=25,key_w=154,pad_w=112;
  for(std::size_t slot=0;slot<ClassicKeybindHelpOverlay::kVisibleRowCount && (first_row+slot)<rows.size();++slot) {
   const std::size_t idx=first_row+slot;
   const int ry=s1_y+26+static_cast<int>(slot)*row_h;
   const int kx=rtl ? (s1_x+s1_w-10-key_w) : (s1_x+10);
   const int px=rtl ? (kx-6-pad_w) : (kx+key_w+6);
   const int ax=rtl ? (s1_x+10) : (px+pad_w+10);
   const int aw=std::max(100,s1_w-20-key_w-pad_w-16);
   const bool sel=rows[idx].selected;
   const bool wait_key=sel && help.listening();
   const COLORREF kfill=wait_key ? RGB(96,52,28) : (sel ? RGB(44,88,112) : RGB(28,60,82));
   const COLORREF kfg=wait_key ? RGB(255,220,120) : gold;
   fill(dc,kx,ry+1,key_w,row_h-4,kfill);
   fill(dc,kx+1,ry+row_h-4,key_w-2,1,RGB(12,24,34));
   outline(dc,kx,ry+1,key_w,row_h-4,kfg,sel ? 2 : 1);
   label(dc,rows[idx].key_label,kx+5,ry+3,key_w-10,row_h-8,12,kfg,true,centered,true);
   fill(dc,px,ry+1,pad_w,row_h-4,RGB(22,72,62));
   outline(dc,px,ry+1,pad_w,row_h-4,RGB(130,214,178),1);
   label(dc,rows[idx].gamepad_label,px+4,ry+3,pad_w-8,row_h-8,12,RGB(185,240,214),true,centered,true);
   const auto act_txt=sel ? classic_menu_item_text(rows[idx].action_label,true,language) : rows[idx].action_label;
   label(dc,act_txt,ax,ry+3,aw,row_h-8,13,sel ? kfg : paper,sel,aligned,true);
  }
  {
   constexpr int sec_gap=10;
   const int sec_y=by+224,sec_h=136,sec_w=(bw-32-sec_gap)/2;
   const int hud_x=rtl ? (bx+16+sec_w+sec_gap) : (bx+16);
   const int reb_x=rtl ? (bx+16) : (bx+16+sec_w+sec_gap);
   const auto draw_section=[&](int sx,const ClassicF1SectionView& sec) {
    const bool is_reb=(sec.tone==ClassicF1SectionTone::rebirth_debug);
    const COLORREF sbd=is_reb ? (fdecor.original_locked ? RGB(110,124,138) : gold) : RGB(96,214,152);
    const COLORREF sfg=is_reb ? (fdecor.original_locked ? RGB(178,196,208) : gold) : RGB(178,248,214);
    fill(dc,sx,sec_y,sec_w,sec_h,RGB(16,36,50));
    outline(dc,sx,sec_y,sec_w,sec_h,sbd,1);
    fill(dc,sx+1,sec_y+1,sec_w-2,22,is_reb ? RGB(42,38,20) : RGB(18,58,48));
    label(dc,sec.title,sx+8,sec_y+3,sec_w-16,18,13,sfg,true,centered,true);
    constexpr int kc_w=78,erow_h=21;
    for(std::size_t r=0u;r<sec.entries.size();++r) {
     const auto& e=sec.entries[r];
     const int ey=sec_y+27+static_cast<int>(r)*erow_h;
     const int ekx=rtl ? (sx+sec_w-8-kc_w) : (sx+8);
     const int eax=rtl ? (sx+8) : (ekx+kc_w+8);
     const int eaw=std::max(60,sec_w-16-kc_w-8);
     const COLORREF kbd=e.highlighted ? gold : RGB(88,154,186);
     const COLORREF kbg=e.highlighted ? RGB(54,48,22) : RGB(24,52,70);
     fill(dc,ekx,ey+1,kc_w,erow_h-3,kbg);
     outline(dc,ekx,ey+1,kc_w,erow_h-3,kbd,1);
     label(dc,e.keycap,ekx+3,ey+3,kc_w-6,erow_h-7,11,e.highlighted ? gold : RGB(216,242,255),true,centered,true);
     label(dc,e.action,eax,ey+2,eaw,erow_h-5,12,e.highlighted ? gold : paper,e.highlighted,aligned,true);
    }
   };
   draw_section(hud_x,fdecor.match_hud_section);
   draw_section(reb_x,fdecor.rebirth_debug_section);
  }
  {
   const auto pads=help.gamepad_strip_pills(language);
   const int sy=by+366,sh=26,sbx=bx+16,sbw=bw-32;
   constexpr int sgap=6;
   const int pw=(sbw-sgap*4)/5;
   for(std::size_t col=0;col<5u;++col) {
    const int px_pill=sbx+static_cast<int>(col)*(pw+sgap);
    fill(dc,px_pill,sy,pw,sh,RGB(18,54,48));
    outline(dc,px_pill,sy,pw,sh,RGB(96,214,152),1);
    label(dc,pads[col],px_pill+4,sy+4,pw-8,sh-8,12,RGB(185,240,214),true,centered,true);
   }
  }
  if(!help.status_message().empty()) {
   const COLORREF st_col=help.status_is_error() ? RGB(255,136,118) : gold;
   label(dc,help.status_message(),bx+18,by+bh-58,bw-36,18,12,st_col,true,centered,true);
  }
  {
   const int fy=by+bh-32,fh=24,fx=bx+16,fw=bw-32;
   constexpr int fgap=8;
   const int fpw=(fw-fgap*3)/4;
   for(std::size_t col=0u;col<4u;++col) {
    const auto& fp=sdecor.controls_footer_actions[col];
    const int px_f=fx+static_cast<int>(col)*(fpw+fgap);
    const COLORREF fbg=fp.highlight ? RGB(22,74,56) : RGB(22,46,64);
    const COLORREF fbd=fp.highlight ? gold : RGB(82,126,150);
    const COLORREF ffg=fp.highlight ? gold : paper;
    fill(dc,px_f,fy,fpw,fh,fbg);
    outline(dc,px_f,fy,fpw,fh,fbd,1);
    label(dc,fp.full_text,px_f+4,fy+3,fpw-8,fh-6,11,ffg,true,centered,true);
   }
  }
 }
 if(app.extras.stats_drawer().active()) {
  const auto snap=app.extras.stats_drawer().build_snapshot(state,app.classic_stats,app.classic_flow,language);
  const auto xp_sd=app.extras.build_xp_progression_card(
   state,app.classic_flow,app.content,language,app.mod_manager.name_overrides(language));
  const int bx=pitch_left+26,by=pitch_y+14,bw=pitch_w-52,bh=pitch_h-28;
  fill(dc,bx,by,bw,bh,ink);
  outline(dc,bx,by,bw,bh,gold,3);
  outline(dc,bx+4,by+4,bw-8,bh-8,paper,1);
  label(dc,snap.title,bx+18,by+10,bw-36,24,19,gold,true,centered);
  label(dc,snap.campaign_line,bx+20,by+36,bw-40,20,14,paper,true,centered);
  label(dc,snap.xp_line,bx+20,by+56,bw-40,18,12,RGB(185,224,202),false,centered);
  {
   const int xbar_x=bx+24,xbar_y=by+76,xbar_w=bw-48,xbar_h=7;
   fill(dc,xbar_x,xbar_y,xbar_w,xbar_h,RGB(16,38,52));
   const int xfw=(xbar_w*static_cast<int>(xp_sd.progress_pct))/100;
   if(xfw>0) {
    const int xfx=rtl ? (xbar_x+xbar_w-xfw) : xbar_x;
    fill(dc,xfx,xbar_y,xfw,xbar_h,RGB(72,216,148));
    fill(dc,rtl ? xfx : (xfx+xfw-std::min(3,xfw)),xbar_y,std::min(3,xfw),xbar_h,gold);
   }
   for(const int pct_mark:{25,50,75}) {
    fill(dc,xbar_x+(xbar_w*pct_mark)/100,xbar_y+1,1,xbar_h-2,RGB(210,228,236));
   }
   outline(dc,xbar_x,xbar_y,xbar_w,xbar_h,RGB(88,168,142),1);
  }
  fill(dc,bx+22,by+87,bw-44,1,RGB(80,104,116));
  const int col_w=136;
  const int hx=rtl ? (bx+bw-24-col_w) : (bx+24);
  const int ax=rtl ? (bx+24) : (bx+bw-24-col_w);
  const int mid_x=bx+24+col_w+8;
  const int mid_w=bw-48-col_w*2-16;
  label(dc,snap.home_header,hx,by+92,col_w,22,14,RGB(122,208,248),true,centered);
  label(dc,snap.away_header,ax,by+92,col_w,22,14,RGB(255,156,144),true,centered);
  label(dc,snap.stamina_label,mid_x,by+92,mid_w,22,13,gold,true,centered);
  const int sy=by+116,bar_h=10;
  const int h_sw=(col_w*static_cast<int>(snap.home_stamina_pct))/100;
  const int a_sw=(col_w*static_cast<int>(snap.away_stamina_pct))/100;
  fill(dc,hx,sy,col_w,bar_h,RGB(24,44,58));
  fill(dc,rtl ? (hx+col_w-h_sw) : hx,sy,h_sw,bar_h,RGB(84,196,154));
  outline(dc,hx,sy,col_w,bar_h,gold,1);
  fill(dc,ax,sy,col_w,bar_h,RGB(24,44,58));
  fill(dc,rtl ? (ax+col_w-a_sw) : ax,sy,a_sw,bar_h,RGB(224,112,96));
  outline(dc,ax,sy,col_w,bar_h,gold,1);
  label(dc,std::to_wstring(snap.home_avg_stamina)+std::wstring(classic_pick(language,L" vs ",L" \u0645\u0642\u0627\u0628\u0644 ",L" \u5BFE "))+std::to_wstring(snap.away_avg_stamina),
   mid_x,sy-4,mid_w,18,12,paper,false,centered);
  const int row_h=22;
  for(std::size_t idx=0;idx<snap.rows.size() && idx<6u;++idx) {
   const int ry=by+134+static_cast<int>(idx)*row_h;
   fill(dc,bx+22,ry,bw-44,row_h-3,RGB(22,48,64));
   const int bar_y=ry+row_h-7;
   const int bar_w=bw-52;
   const int h_bw=(bar_w*static_cast<int>(snap.rows[idx].home_pct))/100;
   if(rtl) {
    fill(dc,bx+26,bar_y,bar_w-h_bw,5,RGB(218,108,94));
    fill(dc,bx+26+(bar_w-h_bw),bar_y,h_bw,5,RGB(92,196,240));
   } else {
    fill(dc,bx+26,bar_y,h_bw,5,RGB(92,196,240));
    fill(dc,bx+26+h_bw,bar_y,bar_w-h_bw,5,RGB(218,108,94));
   }
   fill(dc,bx+26+bar_w/2,bar_y-1,1,7,gold);
   label(dc,snap.rows[idx].home_val,hx,ry,col_w,14,11,RGB(142,218,255),true,centered,true);
   label(dc,snap.rows[idx].label,mid_x,ry,mid_w,14,11,paper,false,centered,true);
   label(dc,snap.rows[idx].away_val,ax,ry,col_w,14,11,RGB(255,168,156),true,centered,true);
  }
  {
   const std::uint8_t h_slot=field.ball_owner<11u ? field.ball_owner : std::uint8_t{10u};
   const std::uint8_t a_slot=(field.ball_owner>=11u && field.ball_owner<22u) ? field.ball_owner : std::uint8_t{20u};
   const auto cmp=app.extras.build_match_player_compare(
    state,app.content,h_slot,false,nullptr,a_slot,language,app.mod_manager.name_overrides(language));
   const int cy=by+270,ch=144;
   fill(dc,bx+22,cy,bw-44,ch,RGB(18,40,54));
   outline(dc,bx+22,cy,bw-44,ch,gold,1);
   const int c_col=175;
   const int clx=bx+28,crx=bx+bw-28-c_col;
   const int cmx=bx+28+c_col+8,cmw=bw-56-c_col*2-16;
   label(dc,cmp.display_left.name+L" ("+cmp.display_left.lv_label+L")",clx,cy+5,c_col,20,13,
         cmp.display_left.is_home ? RGB(142,218,255) : RGB(255,168,156),true,centered,true);
   label(dc,cmp.title,cmx,cy+5,cmw,20,13,gold,true,centered,true);
   label(dc,cmp.display_right.name+L" ("+cmp.display_right.lv_label+L")",crx,cy+5,c_col,20,13,
         cmp.display_right.is_home ? RGB(142,218,255) : RGB(255,168,156),true,centered,true);
   fill(dc,bx+28,cy+27,bw-56,1,RGB(72,96,112));
   for(std::size_t r=0;r<5u;++r) {
    const int ry=cy+31+static_cast<int>(r)*21;
    const auto& row=cmp.rows[r];
    const COLORREF dcol=row.delta_sign>0 ? RGB(110,235,168) : (row.delta_sign<0 ? RGB(246,128,112) : RGB(187,212,198));
    label(dc,row.left_val_text,clx,ry,c_col,18,13,paper,true,centered,true);
    label(dc,row.label,cmx-36,ry,cmw-14,18,12,RGB(187,212,198),false,centered,true);
    label(dc,row.delta_text,cmx+cmw-44,ry,80,18,13,dcol,true,centered,true);
    label(dc,row.right_val_text,crx,ry,c_col,18,13,paper,true,centered,true);
   }
  }
  label(dc,snap.controls_hint,bx+18,by+bh-30,bw-36,20,12,RGB(187,212,198),false,centered);
 }
 bool kickoff_decor_active=false;
 {
  const bool modal_blocks_kickoff=
   ct2_viewport_active ||
   app.story.active() || app.extras.frontend_active() || is_classic_tactics_active(app) ||
   app.duel_cutin.active() || app.extras.preview_period_banner() ||
   app.extras.preview_pk_shootout() || app.extras.campaign_loop().intro_active() ||
   app.extras.save_browser().active() || app.extras.replay_theater().active() ||
   app.extras.keybind_help().active() || app.extras.stats_drawer().active() ||
   app.extras.settings_card().active() || app.extras.mod_browser().active() ||
   is_classic_result_overlay_active(app,state);
  const bool rebirth_fx=app.extras.difficulty().id!=agy::DifficultyProfileId::original;
  const bool pre_kickoff_auto=
   (state.session.phase==FieldSessionPhase::kickoff_control_pending ||
    state.session.phase==FieldSessionPhase::goal_kickoff_pending) &&
   !app.extras.render_check_active() && rebirth_fx;
  ClassicKickoffDecorInput kin{};
  kin.active=app.preview_kickoff || pre_kickoff_auto;
  kin.suppressed_by_modal=modal_blocks_kickoff;
  kin.suppress_on_original_render_check=
   app.extras.render_check_active() &&
   app.extras.difficulty().id==agy::DifficultyProfileId::original &&
   !app.preview_kickoff;
  kin.stage0=app.classic_flow.original.stage<34u ? app.classic_flow.original.stage : std::uint8_t{0};
  kin.home_formation=field.teams[0].formation;
  kin.away_formation=field.teams[1].formation;
  kin.difficulty_id=app.extras.difficulty().id;
  kin.difficulty_label=app.extras.difficulty_badge(language);
  kin.shader_label=app.extras.shader_label(language);
  kin.weather_kind=app.foundation.is_initialized()
   ? app.foundation.ecs().weather_state().kind
   : StadiumWeatherKind::clear;
  kin.weather_preset_id=app.preview_weather_id;
  kin.sprite_pack=app.sprite_renderer ? &*app.sprite_renderer : nullptr;
  kin.language=language;
  const auto kview=build_classic_kickoff_decor_view(kin);
  kickoff_decor_active=kview.active;
  if(kview.active) {
   const int kx=pitch_left+18,kw=pitch_w-36;
   const int top_y=pitch_y+10,top_h=64;
   const COLORREF wacc=RGB(kview.weather_accent_color.r,kview.weather_accent_color.g,kview.weather_accent_color.b);
   fill(dc,kx,top_y,kw,top_h,ink);
   outline(dc,kx,top_y,kw,top_h,gold,2);
   fill(dc,kview.active_edge_on_right ? (kx+kw-5) : (kx+2),top_y+3,3,top_h-6,gold);

   constexpr int sc_w=172,wp_w=186;
   const int sc_x=rtl ? (kx+kw-10-sc_w) : (kx+10);
   const int wp_x=rtl ? (kx+10) : (kx+kw-10-wp_w);
   const int kt_x=rtl ? (wp_x+wp_w+8) : (sc_x+sc_w+8);
   const int kt_w=std::max(120,kw-20-sc_w-wp_w-16);
   fill(dc,sc_x,top_y+6,sc_w,22,RGB(20,52,72));
   outline(dc,sc_x,top_y+6,sc_w,22,RGB(96,178,214),1);
   label(dc,kview.stage_cup_badge,sc_x+4,top_y+8,sc_w-8,18,11,RGB(188,236,252),true,centered,true);
   label(dc,kview.kickoff_title,kt_x,top_y+5,kt_w,24,15,gold,true,centered,true);
   fill(dc,wp_x,top_y+6,wp_w,22,RGB(18,46,62));
   outline(dc,wp_x,top_y+6,wp_w,22,wacc,1);
   label(dc,kview.weather_pill,wp_x+4,top_y+8,wp_w-8,18,11,wacc,true,centered,true);

   draw_win32_kit_chip(dc,kx+14,top_y+37,12,7,15,kview.display_left_kit,paper);
   draw_win32_kit_chip(dc,kx+kw-33,top_y+37,12,7,15,kview.display_right_kit,paper);
   constexpr int gk_w=120;
   const int gk_x=rtl ? (kx+44) : (kx+kw-44-gk_w);
   const int fm_x=rtl ? (gk_x+gk_w+10) : (kx+44);
   const int fm_w=std::max(120,kw-88-gk_w-10);
   label(dc,kview.formation_line,fm_x,top_y+35,fm_w,20,14,paper,true,centered,true);
   fill(dc,gk_x,top_y+35,gk_w,20,RGB(20,68,54));
   outline(dc,gk_x,top_y+35,gk_w,20,RGB(96,214,152),1);
   label(dc,kview.gk_badge,gk_x+4,top_y+37,gk_w-8,16,11,RGB(192,250,214),true,centered,true);

   const int bot_y=pitch_y+pitch_h-56,bot_h=46;
   fill(dc,kx,bot_y,kw,bot_h,ink);
   outline(dc,kx,bot_y,kw,bot_h,gold,2);
   fill(dc,kview.active_edge_on_right ? (kx+kw-5) : (kx+2),bot_y+3,3,bot_h-6,gold);
   constexpr int sh_w=190,pr_w=190;
   const int sh_x=rtl ? (kx+kw-12-sh_w) : (kx+12);
   const int pr_x=rtl ? (kx+12) : (kx+kw-12-pr_w);
   const int bh_x=rtl ? (pr_x+pr_w+10) : (sh_x+sh_w+10);
   const int bh_w=std::max(100,kw-24-sh_w-pr_w-20);
   fill(dc,sh_x,bot_y+10,sh_w,26,RGB(20,46,66));
   outline(dc,sh_x,bot_y+10,sh_w,26,RGB(96,178,214),1);
   label(dc,kview.shader_chip,sh_x+4,bot_y+13,sh_w-8,20,11,RGB(188,236,252),true,centered,true);
   label(dc,kview.bottom_controls_hint,bh_x,bot_y+13,bh_w,20,12,paper,false,centered,true);
   fill(dc,pr_x,bot_y+9,pr_w,28,RGB(24,78,62));
   outline(dc,pr_x,bot_y+9,pr_w,28,gold,1);
   fill(dc,kview.active_edge_on_right ? (pr_x+pr_w-3) : pr_x,bot_y+9,3,28,gold);
   label(dc,kview.prompt_pill,pr_x+4,bot_y+13,pr_w-8,20,12,gold,true,centered,true);
   if(!app.extras.render_check_active() || app.preview_weather_report) {
    const auto wr=app.sp_runtime.build_weather_report_view(language);
    if(wr.visible) {
     const int wy=top_y+top_h+8,wh=42;
     fill(dc,kx,wy,kw,wh,RGB(14,34,48));
     outline(dc,kx,wy,kw,wh,RGB(96,178,214),1);
     label(dc,wr.header_line,kx+10,wy+4,kw-20,16,10,RGB(188,236,252),true,centered,true);
     label(dc,wr.weather_pitch_line,kx+10,wy+22,kw-20,16,10,paper,false,centered,true);
    }
   }
  }
 }
 if(app.extras.settings_card().active())render_classic_settings_card_overlay(dc,app,language,pitch_left);
 {
  const bool rtl=is_classic_rtl(language);
  const UINT reading=rtl ? DT_RTLREADING : 0;
  const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
  const UINT centered=DT_TOP|DT_CENTER|reading;
  const bool sp_modal_busy=
   app.password_ui.active || app.story.active() || app.extras.frontend_active() ||
   app.extras.mod_browser().active() || app.extras.save_browser().active() ||
   app.extras.keybind_help().active() || app.extras.stats_drawer().active() ||
   app.extras.settings_card().active() || app.extras.campaign_loop().intro_active() ||
   app.sp_runtime.achievements_gallery_active();
  const auto sp_tut=app.sp_runtime.build_tutorial_view(language);
  if(sp_tut.visible && !sp_modal_busy) {
   const int tw=std::min(580,pitch_w-32),th=58;
   const int tx=pitch_left+(pitch_w-tw)/2,ty=pitch_y+12;
   fill(dc,tx,ty,tw,th,ink);
   outline(dc,tx,ty,tw,th,RGB(96,214,255),2);
   fill(dc,rtl ? (tx+tw-4) : tx,ty,4,th,gold);
   constexpr int prog_w=126;
   const int px_prog=rtl ? (tx+10) : (tx+tw-10-prog_w);
   const int title_x=rtl ? (px_prog+prog_w+8) : (tx+12);
   const int title_w=std::max(100,tw-24-prog_w-8);
   label(dc,sp_tut.title,title_x,ty+4,title_w,18,13,gold,true,aligned,true);
   fill(dc,px_prog,ty+4,prog_w,18,RGB(22,56,76));
   outline(dc,px_prog,ty+4,prog_w,18,RGB(96,214,255),1);
   label(dc,sp_tut.progress_label,px_prog+3,ty+5,prog_w-6,16,11,RGB(188,236,255),true,centered,true);
   label(dc,sp_tut.objective,tx+12,ty+24,tw-24,16,11,paper,false,aligned,true);
   label(dc,sp_tut.controls_hint,tx+12,ty+41,tw-24,14,10,RGB(176,214,228),false,aligned,true);
  }
  const auto sp_ach_toast=app.sp_runtime.build_achievement_toast_view(language);
  if(sp_ach_toast.visible && !app.sp_runtime.achievements_gallery_active()) {
   const int aw=std::min(480,pitch_w-36),ah=44;
   const int ax=pitch_left+(pitch_w-aw)/2,ay=pitch_y+pitch_h-ah-38;
   fill(dc,ax,ay,aw,ah,RGB(20,56,44));
   outline(dc,ax,ay,aw,ah,gold,2);
   fill(dc,rtl ? (ax+aw-4) : ax,ay,4,ah,gold);
   label(dc,sp_ach_toast.title,ax+12,ay+4,aw-24,18,12,gold,true,centered,true);
   label(dc,sp_ach_toast.description,ax+12,ay+22,aw-24,18,11,RGB(228,255,232),false,centered,true);
  }
  const auto sp_gallery=app.sp_runtime.build_achievements_gallery_view(language);
  if(sp_gallery.active) {
   const int gx=pitch_left+22,gy=pitch_y+20,gw=pitch_w-44,gh=pitch_h-40;
   fill(dc,gx,gy,gw,gh,ink);
   outline(dc,gx,gy,gw,gh,gold,3);
   outline(dc,gx+4,gy+4,gw-8,gh-8,paper,1);
   constexpr int sum_w=150;
   const int sx=rtl ? (gx+16) : (gx+gw-16-sum_w);
   const int tx=rtl ? (sx+sum_w+10) : (gx+16);
   const int tw=std::max(120,gw-32-sum_w-10);
   label(dc,sp_gallery.header_title,tx,gy+12,tw,24,18,gold,true,aligned,true);
   fill(dc,sx,gy+12,sum_w,24,RGB(22,68,52));
   outline(dc,sx,gy+12,sum_w,24,gold,1);
   label(dc,sp_gallery.summary_line,sx+4,gy+14,sum_w-8,20,12,gold,true,centered,true);
   const int row_h=std::max(52,(gh-84)/5);
   for(std::size_t ri=0u;ri<sp_gallery.items.size() && ri<5u;++ri) {
    const auto& row=sp_gallery.items[ri];
    const int ry=gy+46+static_cast<int>(ri)*row_h;
    fill(dc,gx+16,ry,gw-32,row_h-6,row.unlocked ? RGB(20,58,48) : RGB(18,36,50));
    outline(dc,gx+16,ry,gw-32,row_h-6,row.unlocked ? gold : RGB(68,94,110),1);
    constexpr int st_w=118;
    const int rbx=rtl ? (gx+22) : (gx+gw-22-st_w);
    const int rtx=rtl ? (rbx+st_w+10) : (gx+24);
    const int rtw=std::max(100,gw-56-st_w);
    fill(dc,rbx,ry+5,st_w,20,row.unlocked ? RGB(24,88,64) : RGB(28,48,64));
    outline(dc,rbx,ry+5,st_w,20,row.unlocked ? RGB(110,235,168) : RGB(96,124,140),1);
    label(dc,row.status_badge,rbx+4,ry+7,st_w-8,16,10,
          row.unlocked ? RGB(196,255,220) : RGB(180,204,212),true,centered,true);
    label(dc,row.title,rtx,ry+5,rtw,20,13,row.unlocked ? gold : paper,true,aligned,true);
    label(dc,row.description,rtx,ry+27,rtw,18,11,RGB(182,216,226),false,aligned,true);
   }
   label(dc,sp_gallery.controls_hint,gx+16,gy+gh-28,gw-32,18,11,RGB(187,212,198),false,centered,true);
  }
 }
 if(app.mod_hook_banner && app.mod_hook_banner->has_notification && app.mod_banner_ticks>0u &&
    !app.extras.frontend_active() && !app.extras.mod_browser().active() &&
    !app.extras.save_browser().active() && !app.extras.keybind_help().active() &&
    !app.extras.stats_drawer().active() && !app.extras.settings_card().active() &&
    !app.extras.campaign_loop().intro_active() &&
    !app.extras.build_period_banner(state,app.classic_flow,language).active &&
    !app.duel_cutin.active() &&
    !build_classic_boss_moment_banner_view(
      app.foundation,state,language,app.extras.difficulty().id!=agy::DifficultyProfileId::original,
      app.mod_manager.name_overrides(language)).active &&
    !app.extras.duel_overlay().build_snapshot(state,language).active) {
  const auto banner_msg=app.mod_manager.format_hook_banner(*app.mod_hook_banner,language);
  if(!banner_msg.empty()) {
   const int toast_w=std::min(580,pitch_w-28),toast_h=30;
   const int toast_x=pitch_left+(pitch_w-toast_w)/2,toast_y=pitch_y+10;
   fill(dc,toast_x,toast_y,toast_w,toast_h,ink);
   outline(dc,toast_x,toast_y,toast_w,toast_h,gold,2);
   label(dc,banner_msg,toast_x+12,toast_y+5,toast_w-24,22,15,gold,true,centered);
  }
 }
 if(const auto etoast=app.extras.build_event_toast_view(state,app.classic_flow,language);
    etoast.active && !app.extras.is_rewinding() && !app.extras.save_browser().active() &&
    !app.extras.mod_browser().active() && !app.extras.keybind_help().active() &&
    !app.extras.settings_card().active() && !app.extras.stats_drawer().active() &&
    !app.extras.preview_subs() && !app.extras.preview_tactics() && !app.extras.preview_lineup() &&
    !app.extras.preview_action_menu() && !app.extras.preview_pk_shootout() &&
    !app.extras.preview_story_cutscene() && !app.extras.preview_period_banner() &&
    !app.extras.preview_set_piece() && !app.extras.preview_xp_card() && !app.extras.preview_match_stats()) {
  const bool rtl=etoast.right_to_left;
  const UINT reading=rtl ? DT_RTLREADING : 0;
  const UINT centered=DT_TOP|DT_CENTER|reading;
  constexpr int tw=286,th=26;
  const int tx=rtl ? (pitch_left+pitch_w-tw-12) : (pitch_left+12);
  const int ty=pitch_y+10;
  const bool is_alert=(etoast.kind==ClassicEventToastKind::keeper_stun);
  const bool is_et=(etoast.kind==ClassicEventToastKind::extra_time);
  const COLORREF bg=is_alert ? RGB(92,26,30) : (is_et ? RGB(42,46,20) : RGB(18,58,48));
  const COLORREF bd=is_alert ? RGB(242,102,102) : (is_et ? gold : RGB(96,214,152));
  const COLORREF fg=is_alert ? RGB(255,216,216) : (is_et ? gold : RGB(204,255,220));
  fill(dc,tx,ty,tw,th,bg);
  outline(dc,tx,ty,tw,th,bd,2);
  label(dc,etoast.label,tx+8,ty+5,tw-16,16,12,fg,true,centered,true);
 }
 if(!ct2_viewport_active && app.extras.difficulty().id!=agy::DifficultyProfileId::original &&
    !app.password_ui.active && !(app.paused && (app.preview_pause_menu || app.extras.focus_loss_paused())) && !app.story.active() &&
    !app.extras.frontend_active() && !app.extras.mod_browser().active() &&
    !app.extras.save_browser().active() && !app.extras.keybind_help().active() &&
    !app.extras.stats_drawer().active() && !app.extras.settings_card().active() &&
    !app.extras.campaign_loop().intro_active() && !app.extras.replay_theater().active() &&
    !is_classic_tactics_active(app) && !app.extras.preview_tactics() &&
    !app.extras.preview_subs() && !app.extras.preview_lineup() &&
    !app.extras.preview_action_menu() && !app.extras.preview_pk_shootout() &&
    !app.extras.preview_story_cutscene() && !app.extras.preview_xp_card() &&
    !app.extras.preview_match_stats() && !is_classic_result_overlay_active(app,state)) {
  const bool rtl=is_classic_rtl(language);
  const UINT reading=rtl ? DT_RTLREADING : 0;
  const UINT aligned=DT_TOP|reading|(rtl ? DT_RIGHT : DT_LEFT);
  const UINT centered=DT_TOP|DT_CENTER|reading;
  const std::uint8_t carrier_slot=field.ball_owner<22u
   ? field.ball_owner
   : (field.side==0u ? std::uint8_t{10u} : std::uint8_t{20u});
  const auto& cp=field.roster[carrier_slot];
  ClassicLiveHudCarrierInput cin{};
  cin.stage_zero_based=state.session.experience ? state.session.experience->opponent_stage : app.classic_flow.original.stage;
  cin.carrier_slot=carrier_slot;
  cin.side=field.side;
  cin.player_type=cp.type;
  cin.stamina=cp.stamina;
  cin.low_guts_preview=app.extras.preview_low_guts();
  cin.carrier_name=cp.type>0u
   ? classic_player_type_name(cp.type,language,app.mod_manager.name_overrides(language))
   : std::wstring{};
  const auto cv=build_classic_live_hud_carrier_view(app.sprite_renderer,cin,language);
  if(cv.active && !kickoff_decor_active) {
   const bool perf_bottom=app.perf_hud_visible && app.foundation.is_initialized() &&
    !should_nudge_classic_perf_hud_above_pitch(false,false,false,false,false,app.extras.goal_fx().active(),app.debug_overlay);
   const auto cr=compute_classic_live_hud_carrier_rect(pitch_left,pitch_y,pitch_w,pitch_h,cv.right_to_left,perf_bottom);
   const COLORREF acc=cv.low_guts ? RGB(242,102,96) : (cv.home_possession ? gold : RGB(236,112,108));
   fill(dc,cr.x,cr.y,cr.w,cr.h,ink);
   outline(dc,cr.x,cr.y,cr.w,cr.h,acc,1);
   fill(dc,rtl ? (cr.x+cr.w-3) : cr.x,cr.y,3,cr.h,acc);
   const int sw_x=rtl ? (cr.x+cr.w-16) : (cr.x+7);
   fill(dc,sw_x,cr.y+5,7,12,RGB(cv.carrier_kit.jersey_primary.r,cv.carrier_kit.jersey_primary.g,cv.carrier_kit.jersey_primary.b));
   outline(dc,sw_x,cr.y+5,7,12,paper,1);
   constexpr int role_w=48;
   const int role_x=rtl ? (cr.x+6) : (cr.x+cr.w-6-role_w);
   const int name_x=rtl ? (cr.x+6+role_w+4) : (sw_x+10);
   const int name_w=std::max(60,cr.w-28-role_w);
   fill(dc,role_x,cr.y+3,role_w,14,cv.home_possession ? RGB(20,74,54) : RGB(84,28,36));
   outline(dc,role_x,cr.y+3,role_w,14,acc,1);
   label(dc,cv.role_tag,role_x+2,cr.y+3,role_w-4,13,9,acc,true,centered,true);
   label(dc,cv.name_line,name_x,cr.y+2,name_w,15,10,paper,true,aligned,true);
   const int bar_x=cr.x+7,bar_w=std::max(54,cr.w-84),bar_y=cr.y+22,bar_h=7;
   const int g_x=rtl ? (cr.x+6) : (cr.x+cr.w-74);
   const int b_x=rtl ? (cr.x+78) : bar_x;
   fill(dc,b_x,bar_y,bar_w,bar_h,RGB(16,38,52));
   const int fw=(bar_w*static_cast<int>(cv.stamina_pct))/100;
   if(fw>0) {
    const int fx=rtl ? (b_x+bar_w-fw) : b_x;
    fill(dc,fx,bar_y,fw,bar_h,cv.low_guts ? RGB(242,102,96) : RGB(72,214,148));
   }
   outline(dc,b_x,bar_y,bar_w,bar_h,acc,1);
   label(dc,cv.guts_badge,g_x,cr.y+18,68,15,9,cv.low_guts ? RGB(255,196,192) : gold,true,centered,true);
  }
  const auto bm_chk=build_classic_boss_moment_banner_view(
   app.foundation,state,language,true,app.mod_manager.name_overrides(language));
  const auto halo_chk=build_classic_boss_carrier_halo_view(
   app.foundation,state,language,true,app.extras.goal_fx().active(),app.mod_manager.name_overrides(language));
  const auto et_chk=app.extras.build_event_toast_view(state,app.classic_flow,language);
  const StadiumWeatherKind wk=app.foundation.is_initialized()
   ? app.foundation.ecs().weather_state().kind : StadiumWeatherKind::clear;
  const bool shd_on=app.mod_manager.has_mod() ||
   app.foundation.active_backend_kind()==RenderBackendKind::opengl_33_core;
  const auto tv=build_classic_live_hud_toast_view(
   wk,bm_chk.active,bm_chk.title_line,shd_on,app.extras.shader_label(language),language);
  if(tv.active && !app.duel_cutin.active() &&
     !app.extras.duel_overlay().build_snapshot(state,language).active && !kickoff_decor_active) {
   const auto tr=compute_classic_live_hud_toast_rect(
    pitch_left,pitch_y,pitch_w,tv.right_to_left,et_chk.active,bm_chk.active,
    halo_chk.active && !halo_chk.ticker_text.empty());
   const COLORREF tbd=tv.boss_active ? gold : RGB(96,214,255);
   fill(dc,tr.x,tr.y,tr.w,tr.h,RGB(20,24,48));
   outline(dc,tr.x,tr.y,tr.w,tr.h,tbd,1);
   fill(dc,rtl ? (tr.x+tr.w-3) : tr.x,tr.y,3,tr.h,tbd);
   constexpr int tbw=76;
   const int tbx=rtl ? (tr.x+tr.w-6-tbw) : (tr.x+6);
   const int tpx=rtl ? (tr.x+6) : (tbx+tbw+6);
   const int tpw=std::max(60,tr.w-18-tbw);
   fill(dc,tbx,tr.y+4,tbw,14,RGB(42,32,78));
   outline(dc,tbx,tr.y+4,tbw,14,tbd,1);
   label(dc,tv.badge_pill,tbx+2,tr.y+4,tbw-4,13,9,gold,true,centered,true);
   label(dc,tv.primary_line,tpx,tr.y+3,tpw,15,10,paper,true,aligned,true);
   label(dc,tv.secondary_line,tr.x+7,tr.y+19,tr.w-14,14,9,RGB(178,228,248),false,aligned,true);
  }
 }
 if(app.extras.is_rewinding()) {
  const bool rtl=is_classic_rtl(language);
  const UINT r_align=DT_TOP|DT_CENTER|(rtl ? DT_RTLREADING : 0);
  const auto rbadge=classic_pick(language,L"INSTANT REPLAY",L"\u0625\u0639\u0627\u062F\u0629 \u0641\u0648\u0631\u064A\u0629",L"\u30EA\u30D7\u30EC\u30A4");
  const int rx=rtl ? (pitch_left+12) : (pitch_left+pitch_w-188);
  fill(dc,rx,pitch_y+10,176,26,ink);
  outline(dc,rx,pitch_y+10,176,26,gold,1);
  label(dc,rbadge,rx+6,pitch_y+13,164,20,14,gold,true,r_align,true);
 }
 if(app.debug_overlay) {
  const auto b=match_ball_view(state);
  const std::wstring mod_id=app.mod_manager.has_mod() ? widen(app.mod_manager.manifest().pack_id) : std::wstring{};
  const std::wstring dbg=build_classic_debug_overlay_primary_line(
   state,
   app.extras.shader_label(ClassicLanguage::english),
   app.extras.difficulty_badge(ClassicLanguage::english),
   mod_id);
  const std::uint16_t cam_focus_x=app.has_smoothed_follow_x
   ? app.smoothed_follow_x_8_8
   : static_cast<std::uint16_t>(static_cast<std::uint16_t>(b.x)<<8u);
  const std::wstring wsfx=build_classic_debug_foundation_suffix(
   app.foundation,
   app.sprite_renderer ? &*app.sprite_renderer : nullptr,
   &app.audio_mixer,
   app.camera_mode,
   cam_focus_x);
  if(!wsfx.empty()) {
   const std::wstring sfx_line=(wsfx.front()==L' ') ? wsfx.substr(1) : wsfx;
   fill(dc,pitch_left,pitch_y-33,pitch_w,31,ink);
   outline(dc,pitch_left,pitch_y-33,pitch_w,31,RGB(76,126,148),1);
   label(dc,dbg,pitch_left+8,pitch_y-31,pitch_w-16,14,10,gold,false,DT_LEFT|DT_TOP,true);
   label(dc,sfx_line,pitch_left+8,pitch_y-17,pitch_w-16,14,10,RGB(168,242,206),true,DT_LEFT|DT_TOP,true);
  } else {
   fill(dc,pitch_left,pitch_y-26,pitch_w,22,ink);
   label(dc,dbg,pitch_left+8,pitch_y-23,pitch_w-16,18,11,gold,false,DT_LEFT|DT_TOP,true);
  }
 }
 if(app.perf_hud_visible && app.foundation.is_initialized()) {
  const std::wstring mod_t=app.mod_manager.has_mod() ? app.mod_manager.active_mod_title(language) : std::wstring{};
  const auto ph=build_classic_perf_hud_view(app.foundation,language,true,mod_t,classic_audio_duck_pct(app.host_audio));
  if(ph.active) {
   const bool pk_modal=app.extras.build_penalty_shootout_view(
    state,app.classic_flow,language,app.mod_manager.name_overrides(language),&app.content).active;
   const bool ht_modal=app.extras.build_halftime_briefing_view(
    state,app.classic_flow,language,app.mod_manager.name_overrides(language),
    app.extras.preview_period_banner() && app.extras.preview_match_stats()).active;
   const bool res_modal=is_classic_result_overlay_active(app,state);
   const bool tactics_modal=is_classic_tactics_active(app) || app.extras.preview_tactics();
   const bool stats_modal=app.extras.stats_drawer().active() || app.extras.preview_match_stats();
   const bool avoid_bottom_modal=should_nudge_classic_perf_hud_above_pitch(
    pk_modal,ht_modal,res_modal,tactics_modal,stats_modal,
    app.extras.goal_fx().active(),app.debug_overlay);
   const auto r=compute_classic_perf_hud_rect(
    pitch_left,pitch_y,pitch_w,pitch_h,ph.right_to_left,avoid_bottom_modal);
   const UINT reading=ph.right_to_left ? DT_RTLREADING : 0;
   const UINT centered=DT_TOP|DT_CENTER|reading;
   const UINT aligned=DT_TOP|reading|(ph.right_to_left ? DT_RIGHT : DT_LEFT);
   fill(dc,r.x,r.y,r.w,r.h,RGB(14,32,46));
   outline(dc,r.x,r.y,r.w,r.h,ph.is_gl33 ? RGB(110,235,168) : RGB(96,178,224),1);
   const int bw=72,cw=112;
   const int bx=ph.right_to_left ? (r.right()-bw-4) : (r.x+4);
   const int cx=ph.right_to_left ? (r.x+4) : (r.right()-cw-4);
   const int mx=ph.right_to_left ? (cx+cw+4) : (bx+bw+4);
   const int mw=std::max(40,r.w-bw-cw-16);
   fill(dc,bx,r.y+3,bw,r.h-6,ph.is_gl33 ? RGB(20,76,56) : RGB(24,54,76));
   outline(dc,bx,r.y+3,bw,r.h-6,ph.is_gl33 ? RGB(110,235,168) : gold,1);
   label(dc,ph.backend_badge,bx+2,r.y+5,bw-4,r.h-10,10,ph.is_gl33 ? RGB(190,255,212) : gold,true,centered,true);
   label(dc,ph.metrics_line,mx,r.y+(ph.duck_active ? 3 : 5),mw,r.h-10,11,paper,true,aligned,true);
   if(ph.duck_active && mw>=36) {
    const int bar_w=mw-4;
    const int fill_w=std::max(2,(bar_w*ph.bgm_duck_pct)/100);
    const int fx=ph.right_to_left ? (mx+2+bar_w-fill_w) : (mx+2);
    fill(dc,mx+2,r.y+r.h-6,bar_w,4,RGB(18,40,56));
    fill(dc,fx,r.y+r.h-6,fill_w,4,gold);
    outline(dc,mx+2,r.y+r.h-6,bar_w,4,RGB(72,132,168),1);
   }
   fill(dc,cx,r.y+3,cw,r.h-6,RGB(20,44,62));
   outline(dc,cx,r.y+3,cw,r.h-6,RGB(96,158,186),1);
   label(dc,ph.context_badge,cx+2,r.y+5,cw-4,r.h-10,10,RGB(187,228,236),true,centered,true);
  }
 }
 if(app.online_runtime && app.online_runtime->active()) {
  const auto oh=app.online_runtime->hud(language);
  if(oh.visible && !oh.compact_line.empty()) {
   const int ow=std::min(440,pitch_w-24),oh_h=20;
   const int ox=oh.badge_side==ClassicUiSide::right ? (pitch_left+pitch_w-ow-10) : (pitch_left+10);
   const int oy=pitch_y+pitch_h-oh_h-8;
   const UINT oread=oh.right_to_left ? DT_RTLREADING : 0;
   const UINT oalign=DT_TOP|DT_SINGLELINE|DT_VCENTER|oread|(oh.right_to_left ? DT_RIGHT : DT_LEFT);
   fill(dc,ox,oy,ow,oh_h,RGB(14,32,46));
   outline(dc,ox,oy,ow,oh_h,oh.desynced ? RGB(242,102,96) : RGB(110,235,168),1);
   label(dc,oh.compact_line,ox+6,oy+2,ow-12,oh_h-4,10,paper,true,oalign,true);
  }
 }
}
void render(HDC dc,const App& app) {
 render_layers(dc,app,ClassicWin32RenderLayer::all);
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
    const auto fx=app.story.current_screen_fx();
 const auto cfx=app.duel_cutin.current_screen_fx();
 const auto fframe=compute_classic_foundation_camera_framing(
  app.foundation,app.extras.render_check_active());
 const int sx=fx.shake_active() ? fx.shake_offset_x : (cfx.shake_active() ? cfx.shake_offset_x : fframe.offset_x);
 const int sy=fx.shake_active() ? fx.shake_offset_y : (cfx.shake_active() ? cfx.shake_offset_y : fframe.offset_y);
 const auto flash_a=std::max(fx.flash_alpha,cfx.flash_alpha);
 const int ox=(app.aspect ? (frame.width-width)/2 : 0)+sx;
 const int oy=(app.aspect ? (frame.height-height)/2 : 0)+sy;
 if(app.aspect || sx!=0 || sy!=0) {
  fill(dc,0,0,frame.width,frame.height,RGB(0,0,0));
  SetViewportOrgEx(dc,ox,oy,nullptr);
 }
 const bool ct2_fx_suppress=app.ct2_cinematic_enabled || app.ct2_preview_scene!=ClassicCt2SceneKind::none;
 const bool apply_fx=!ct2_fx_suppress && !app.practice && !app.playback && app.foundation.is_initialized() &&
    (classic_foundation_has_active_fx(app.foundation) ||
     app.foundation.active_backend_kind()!=RenderBackendKind::software_reference);
 if(apply_fx) {
  render_layers(dc,app,ClassicWin32RenderLayer::world_only);
  SetViewportOrgEx(dc,0,0,nullptr);
  GdiFlush();
  const int pleft=pitch_x+(is_classic_rtl(app.classic_language) ? rtl_pitch_shift : 0);
  auto fx_surface=ClassicRgbaSurface::wrap_external(
   pixels,frame.width,frame.height,frame.width*4,ClassicPixelFormat::bgra8888);
  const auto vp=classic_foundation_viewport(pleft,ox,oy,1.0,1.0,fframe);
  (void)render_classic_fx_clipped_to_pitch(
   app.foundation,fx_surface,vp,builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel),
   ClassicCutInRect{ox+pleft,oy+pitch_y,pitch_w,pitch_h});
  if(app.aspect || sx!=0 || sy!=0) {
   SetViewportOrgEx(dc,ox,oy,nullptr);
  }
  render_layers(dc,app,ClassicWin32RenderLayer::ui_and_modals_only);
  SetViewportOrgEx(dc,0,0,nullptr);
  GdiFlush();
 } else {
  render_layers(dc,app,ClassicWin32RenderLayer::all);
  SetViewportOrgEx(dc,0,0,nullptr);
  GdiFlush();
 }
 if(!app.practice && !app.playback && flash_a>0u) {
  apply_story_flash_to_bgra32(static_cast<std::uint8_t*>(pixels),frame.width,frame.height,flash_a);
 }
 if(!app.practice && !app.playback && !app.extras.is_shader_passthrough()) {
  app.extras.apply_shader_to_bgra32(static_cast<std::uint8_t*>(pixels),frame.width,frame.height);
 }
 BITMAPFILEHEADER file{};file.bfType=0x4d42;file.bfOffBits=sizeof(file)+sizeof(info.bmiHeader);file.bfSize=file.bfOffBits+pixel_bytes;
 std::ofstream output(destination,std::ios::binary);output.write(reinterpret_cast<const char*>(&file),sizeof(file));
 output.write(reinterpret_cast<const char*>(&info.bmiHeader),sizeof(info.bmiHeader));output.write(static_cast<const char*>(pixels),pixel_bytes);
 output.close();SelectObject(dc,previous);DeleteObject(bitmap);DeleteDC(dc);
 if(!output)throw std::runtime_error("Cannot write render check image");
}
void advance_classic(App& app) {
 if(app.state.session.phase!=FieldSessionPhase::restart_tactics)app.tactics_ui.initialized_for_restart=false;
 if(app.state.session.phase<FieldSessionPhase::observed_period_display ||
    app.state.session.phase>FieldSessionPhase::observed_interval_restart) {
  app.interval_confirmed=false;
 }
 if(app.password_ui.active)return;
 if(is_classic_halftime_interval(app.state.session) && !app.interval_confirmed)return;
 if(app.state.session.phase==FieldSessionPhase::restart_tactics)return;
 const bool awaiting_placeholder=is_placeholder_presentation_pending(app.state.session);
 const bool placeholder_shown=awaiting_placeholder && app.painted_placeholder_sequence==app.state.last_sequence;
 if(awaiting_placeholder && !placeholder_shown)return;
 if(awaiting_placeholder && app.ct2_beat.active &&
    app.ct2_beat.phase==app.state.session.phase &&
    app.ct2_beat.sequence==app.state.last_sequence &&
    !app.ct2_beat.skip_requested &&
    app.ct2_beat.frames_elapsed<app.ct2_beat.target_frames) {
  return;
 }
 const auto keys=app.buttons.take(app.state);
 if(!classic_host_can_step(app.state.session,keys.pressed))return;
 app.ct2_beat.reset();
 std::string reason,detail;
 try {
  const auto input=client_input(app.state,keys.held,keys.pressed,placeholder_shown);
  const auto sim_start=std::chrono::steady_clock::now();
  auto result=std::make_unique<MatchStepResult>(step_match(app.state,input,app.content));
  const auto sim_us=std::chrono::duration_cast<std::chrono::microseconds>(
   std::chrono::steady_clock::now()-sim_start).count();
  if(sim_us>0 && app.foundation.is_initialized()) {
   app.foundation.record_sim_us(static_cast<std::uint64_t>(sim_us));
  }
  if(result->unsupported) {
   reason="Unsupported: "+std::string(capability_name(*result->unsupported))+" at phase "+
          std::to_string(static_cast<unsigned>(app.state.session.phase));
   detail=std::move(result->diagnostic);
  } else {
   ++app.live_frame_index;
   if(app.recording)app.recording->accepted(keys,result->state);
   const ClassicMatchStats sp_prev_stats=app.classic_stats;
   const ClassicMatchFlowState sp_prev_flow=app.classic_flow;
   const ClassicBenchState sp_prev_bench=app.classic_bench;
   auto previous=std::make_unique<MatchRuntimeState>(std::move(app.state));
   app.state=std::move(result->state);
   try {
    observe_classic_match_stats_step(*previous,app.state,app.classic_stats);
    sync_classic_match_flow(app.state,app.classic_flow);
   } catch(const std::exception&) {}
   step_classic_mod_hooks_and_curves(
    app.mod_manager,app.extras,app.classic_flow,app.content,*previous,app.state,app.mod_hook_banner,app.mod_banner_ticks);
   if(app.state.session.phase==FieldSessionPhase::goal_kickoff_pending &&
      previous->session.phase==FieldSessionPhase::match_result_pending) {
    sync_bench_slots_from_state(app,true);
   }
   {
    bool tut_step=false;
    bool ach_unlocked=false;
    app.sp_runtime.observe_live_tick(
     *previous,app.state,sp_prev_stats,app.classic_stats,
     sp_prev_flow,app.classic_flow,sp_prev_bench,app.classic_bench,
     app.classic_language,app.live_frame_index,tut_step,ach_unlocked);
    const bool allow_fx=(app.extras.difficulty().id!=agy::DifficultyProfileId::original) || app.mod_manager.has_mod();
    app.sp_runtime.sync_weather_cycle(
     app.state,
     app.classic_language,
     app.foundation.is_initialized() ? &app.foundation.ecs() : nullptr,
     allow_fx,
     app.extras.render_check_active() || app.foundation_weather_preview.has_value());
    if((app.classic_flow.stage==ClassicMatchFlowStage::finished &&
        sp_prev_flow.stage!=ClassicMatchFlowStage::finished) ||
       (app.state.session.phase==FieldSessionPhase::match_result_pending &&
        previous->session.phase!=FieldSessionPhase::match_result_pending)) {
     bool post_ach=false;
     app.sp_runtime.observe_post_match(
      app.state,app.classic_flow,app.classic_stats,&app.classic_bench,app.classic_language,post_ach);
    }
   }
   if(app.state.session.phase!=FieldSessionPhase::restart_tactics)
    app.tactics_ui.initialized_for_restart=false;
   if(app.state.session.phase<FieldSessionPhase::observed_period_display ||
      app.state.session.phase>FieldSessionPhase::observed_interval_restart)
    app.interval_confirmed=false;
  if(result->pass_outcome)app.show_pass(*result->pass_outcome);
  app.extras.goal_fx().observe(
   previous->session.phase,app.state.session.phase,
   previous->session.score ? previous->session.score->left_goals : 0u,
   previous->session.score ? previous->session.score->right_goals : 0u,
   app.state.session.score ? app.state.session.score->left_goals : 0u,
   app.state.session.score ? app.state.session.score->right_goals : 0u);
  app.extras.observe_goal_log_transition(
   previous->session.phase,
   previous->session.score ? previous->session.score->left_goals : 0u,
   previous->session.score ? previous->session.score->right_goals : 0u,
   app.state);
  app.extras.push_highlight_frame(app.state);
  const bool rebirth_fx=app.extras.difficulty().id!=agy::DifficultyProfileId::original;
  app.foundation.set_original_rules_locked(!rebirth_fx);
  app.foundation.consume_match_step(
   app.state,*result,classic_foundation_script_registry(app),rebirth_fx,1.0f/60.0f,
   rebirth_fx && app.extras.selected_campaign_stage()>0u);
  clamp_classic_foundation_fx_transforms_to_pitch(app.foundation,app.state,rebirth_fx);
  app.duel_cutin.observe_step(
   result->events,*previous,app.state,&app.audio_mixer,&app.host_audio,
   &app.foundation,app.extras.render_check_active());
  (void)maybe_trigger_classic_goal_audio_pulse(
   app.foundation,*previous,app.state,app.extras.render_check_active());
  apply_classic_mod_boss_moment_step_hooks(
   app.foundation,classic_foundation_script_registry(app),*previous,app.state,result->events,
   rebirth_fx,rebirth_fx && app.extras.selected_campaign_stage()>0u);
  sync_classic_win32_audio(app,result->pass_outcome);
  app.story.observe_match_state(app.state.session,app.classic_stats,&app.audio_mixer);
  app.extras.mutable_campaign_loop().observe_match_state(
   app.state,app.classic_flow,app.content,app.original_password_content,
   app.extras.difficulty().id,app.extras.save_directory());
  if(app.extras.observe_goal_for_auto_replay(*previous,app.state,app.classic_language)) {
   app.clear_buttons();
   ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
  }
  ++app.sprite_anim_tick;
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
 if(!stop.diagnostic) {
  try {
   app.recording->stopped(stop.keys,app.state,stop.detail.empty() ? stop.reason : stop.reason+'\n'+stop.detail);
   stop.diagnostic=true;
  } catch(const std::exception& error){current_problem+=L"\n"+widen(error.what());}
 }
 if(!stop.image) {
  try {
   app.recording->write_new_file("stop.bmp",[&](const auto& path){render_check(app,path);});
   stop.image=true;
  } catch(const std::exception& error){current_problem+=L"\n"+widen(error.what());}
 }
 if(!stop.checkpoint) {
  try {
   app.recording->save("stop.cmjmatch",app.state);
   stop.checkpoint=true;
  } catch(const std::exception& error){current_problem+=L"\n"+widen(error.what());}
 }
 app.problem=std::move(current_problem);
}
void practice_render_press_key(App& app,const PracticeMatch& match,std::uint8_t key) {
 app.buttons.press(key);
 app.buttons.release(key);
 const auto sample=app.buttons.take();
 app.show_practice_events(app.practice->tick(sample,match.local_versus() ? sample : ClientButtonSample{}));
}
void practice_render_stage(App& app,const std::wstring& stage) {
 auto& run=*app.practice;
 const auto& match=run.match;
 if(stage==L"receive-first" || stage==L"receive-second") {
  practice_render_press_key(app,match,128);
  practice_render_press_key(app,match,64);
  practice_render_press_key(app,match,128);
  if(stage==L"receive-second")practice_render_press_key(app,match,1);
  const auto recipient=match.pass_recipient();
  practice_render_press_key(app,match,128);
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
     match.phase()==PracticePhase::penalty_kick)practice_render_press_key(app,match,128);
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
 if(app.paused)app.pause_menu_cursor=0u;
 if(!app.paused || app.paused)app.extras.set_focus_loss_paused(false);
 app.clear_buttons();
 if(!app.paused) {
  app.problem.clear();
  app.checkpoint_message.clear();
  app.practice_timing.reset(PracticeTickSchedule::Clock::now());
  app.classic_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
 }
 InvalidateRect(window,nullptr,FALSE);
}
std::wstring classic_window_title(const App& app) {
 const auto chrome_text=classic_chrome_text(app.classic_language);
 if(app.classic_playback)return std::wstring(chrome_text.replay_subtitle);
 return std::wstring(chrome_text.game_title)+L" - "+std::wstring(chrome_text.live_subtitle);
}
void classic_sync_buttons(App& app) {
 const auto pad=sample_classic_pad(app.classic_pad_sampler,app.classic_input_map,app.classic_keys_down);
 app.classic_pad_sampler=pad.sampler;
 std::uint8_t combined=pad.buttons.held|app.classic_xinput_held|app.classic_xinput_stick;
 if(app.classic_socd) {
  if((combined&0x03u)==0x03u)combined=static_cast<std::uint8_t>(combined&~0x03u);
  if((combined&0x0Cu)==0x0Cu)combined=static_cast<std::uint8_t>(combined&~0x0Cu);
 }
 constexpr std::array<std::uint8_t,8> bits{1u,2u,4u,8u,16u,32u,64u,128u};
 for(const auto bit:bits) {
  const bool now_down=(combined&bit)!=0;
  const bool was_down=(app.classic_combined_held&bit)!=0;
  if(now_down && !was_down)app.buttons.press(bit);
  else if(!now_down && was_down)app.buttons.release(bit);
 }
 app.classic_combined_held=combined;
}
void classic_key_update(App& app,std::uint16_t key,bool down) {
 auto& keys=app.classic_keys_down;
 const auto it=std::find(keys.begin(),keys.end(),key);
 if(down) {
  if(it==keys.end())keys.push_back(key);
 } else if(it!=keys.end()) {
  keys.erase(it);
 }
 classic_sync_buttons(app);
}
std::uint8_t classic_xinput_axis(SHORT value,std::uint8_t positive,std::uint8_t negative) {
 constexpr int threshold=16000;
 if(value>=threshold)return positive;
 if(value<=-threshold)return negative;
 return 0;
}
void sync_win32_sp_settings(App& app,bool persist) {
 app.sp_runtime.set_language(app.classic_language);
 app.sp_runtime.set_difficulty(app.extras.difficulty().id);
 const std::uint8_t master_pct=static_cast<std::uint8_t>(
  (app.sp_runtime.status_snapshot().audio_master_gain_q12*100u+2048u)/4096u);
 const auto& as=app.extras.audio_settings();
 app.sp_runtime.set_audio_director_volumes(
  master_pct,static_cast<std::uint8_t>(as.sfx_volume_percent),100u,as.muted);
 if(persist && !app.extras.render_check_active() && app.extras.has_save_directory()) {
  (void)app.sp_runtime.sync_runtime_to_user_config(true);
 }
}
void cycle_classic_language(HWND window,App& app) {
 switch(app.classic_language) {
 case ClassicLanguage::english:app.classic_language=ClassicLanguage::arabic;break;
 case ClassicLanguage::arabic:app.classic_language=ClassicLanguage::japanese;break;
 case ClassicLanguage::japanese:app.classic_language=ClassicLanguage::english;break;
 }
 SetWindowTextW(window,classic_window_title(app).data());
 sync_win32_sp_settings(app,true);
 ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
 InvalidateRect(window,nullptr,FALSE);
}
bool classic_gamepad_overlay_active(const App& app) noexcept {
 return app.password_ui.active || app.sp_runtime.achievements_gallery_active() ||
        app.extras.save_browser().active() || app.extras.stats_drawer().active() ||
        app.extras.keybind_help().active() || app.extras.replay_theater().active() ||
        app.extras.settings_card().active() || app.extras.mod_browser().active() ||
        app.extras.frontend_active() || app.extras.campaign_loop().intro_active() ||
        is_classic_result_overlay_active(app,app.state) || app.story.active() ||
        is_classic_tactics_active(app) || app.paused;
}
void dispatch_classic_gamepad_nav(HWND window,App& app,std::uint16_t pressed) {
 if(pressed==0u)return;
 const bool up=(pressed&gp_up)!=0u,dn=(pressed&gp_down)!=0u;
 const bool lf=(pressed&gp_left)!=0u,rt=(pressed&gp_right)!=0u;
 const bool ok=(pressed&gp_confirm)!=0u,no=(pressed&gp_cancel)!=0u;
 const bool st=(pressed&gp_pause)!=0u,ex=(pressed&gp_extra)!=0u;
 const bool tp=(pressed&gp_tab_prev)!=0u,tn=(pressed&gp_tab_next)!=0u;
 const bool sel_btn=(pressed&gp_select)!=0u;
 auto redraw=[&]{InvalidateRect(window,nullptr,FALSE);};

 if(app.password_ui.active) {
  if(sel_btn)cycle_classic_language(window,app);
  if(no||st) {
   app.password_ui.active=false;
   app.paused=app.password_ui.prior_paused;
   app.clear_buttons();
   ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);
  } else if(lf||rt) {
   classic_step_password_text_slot(app.password_ui.input_text,app.password_ui.gamepad_caret,lf?-1:1,0);
   ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
  } else if(up||dn) {
   classic_step_password_text_slot(app.password_ui.input_text,app.password_ui.gamepad_caret,0,up?1:-1);
   app.password_ui.error.clear();
   app.password_ui.info.clear();
   ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
  } else if(ok) {
   if(submit_original_password(app,app.password_ui.input_text))ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
   else ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);
  }
  redraw();return;
 }

 if(app.extras.save_browser().active()) {
  auto& b=app.extras.mutable_save_browser();
  ClassicCampaignState camp{};
  if(app.classic_continue_state)camp=app.classic_continue_state->campaign;
  else if(app.classic_flow.original.stage<34u)camp.current_stage=app.classic_flow.original.stage;
  if(sel_btn){cycle_classic_language(window,app);b.refresh(app.extras,app.identity,app.classic_language);}
  if(up){b.move_cursor(-1);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);}
  if(dn){b.move_cursor(1);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);}
  if(lf||rt){b.toggle_action();ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);}
  if(no||st){
   if(b.delete_confirm_armed()){b.cancel_delete_confirm();b.set_status_message(L"");}
   else b.close();
   ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);
  } else if(ex) {
   const auto res=b.delete_selected(app.extras,app.identity,app.classic_language);
   app.checkpoint_message=b.status_message();
   if(res==ClassicSaveBrowserResult::deleted) {
    if(app.extras.has_save_directory()) {
     std::error_code ec;
     std::filesystem::remove(win32_slot_cmsf(app,b.cursor()),ec);
    }
    if(!b.status_message().empty())app.extras.trigger_action_toast(ClassicEventToastKind::quick_saved,b.status_message());
    ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
   } else if(res==ClassicSaveBrowserResult::confirm_delete_pending) {
    ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
   } else {
    ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);
   }
  } else if(ok) {
   const auto res=b.confirm_selected(app.extras,app.state,app.identity,camp,app.classic_language);
   app.checkpoint_message=b.status_message();
   if(res==ClassicSaveBrowserResult::loaded){load_win32_slot_cmsf(app,b.cursor());app.extras.clear_goal_log();refresh_classic_flow(app,app.state);sync_bench_slots_from_state(app,true);app.duel_cutin.sync_choreo_from_state(app.state,app.classic_language);}
   if(res==ClassicSaveBrowserResult::saved){save_win32_slot_cmsf(app,b.cursor());}
   if(res==ClassicSaveBrowserResult::loaded || res==ClassicSaveBrowserResult::saved) {
    if(!b.status_message().empty())app.extras.trigger_action_toast(ClassicEventToastKind::quick_saved,b.status_message());
    ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
   } else {
    ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);
   }
  }
  redraw();return;
 }
 if(app.extras.stats_drawer().active()) {
  if(ex||sel_btn)cycle_classic_language(window,app);
  if(no||st){app.extras.mutable_stats_drawer().close();ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);}
  redraw();return;
 }
 if(app.extras.keybind_help().active()) {
  auto& help=app.extras.mutable_keybind_help();
  if(ex||sel_btn)cycle_classic_language(window,app);
  if(up||dn){help.move_cursor(up?-1:1);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);}
  else if(lf||tp){help.scroll_rows(-1);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);}
  else if(rt||tn){help.scroll_rows(1);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);}
  if(no||st){if(help.listening())help.cancel_listening();else help.close();ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);}
  else if(ok){help.begin_listening(app.classic_language);ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);}
  redraw();return;
 }
 if(app.extras.replay_theater().active()) {
  auto& theater=app.extras.mutable_replay_theater();
  if(sel_btn)cycle_classic_language(window,app);
  if(no||st){if(auto live=app.extras.close_replay_theater()){app.state=*live;refresh_classic_flow(app,app.state);sync_win32_choreo_replay_theater(app);}ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);}
  else if(ok){theater.toggle_play();if(theater.is_playing())ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);else ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);}
  else if(lf){theater.step_frame(-1);sync_win32_choreo_replay_theater(app);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);}
  else if(rt){theater.step_frame(1);sync_win32_choreo_replay_theater(app);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);}
  else if(up||tp){theater.jump_bookmark_or_page(-1);sync_win32_choreo_replay_theater(app);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);}
  else if(dn||tn){theater.jump_bookmark_or_page(1);sync_win32_choreo_replay_theater(app);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);}
  else if(ex){theater.cycle_speed();app.extras.notify_replay_speed_changed(theater.speed_label(app.classic_language),app.classic_language);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);}
  redraw();return;
 }
 if(app.extras.settings_card().active()) {
  auto& scard=app.extras.mutable_settings_card();
  if(sel_btn)cycle_classic_language(window,app);
  if(tp||tn) {
   app.settings_page=static_cast<std::uint8_t>(1u-app.settings_page);
   ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
  } else if(no||st) {
   scard.close();
   bool ret_pause=false;
   (void)app.sp_runtime.nav_back(ret_pause);
   if(ret_pause)app.paused=true;
   if(app.extras.frontend_active() && app.extras.frontend_shell().current_screen()==agy::FrontEndScreen::SettingsMenu)
    (void)app.extras.handle_frontend_input(agy::NavInput::Cancel,app.classic_language);
   ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);
  } else if(app.settings_page==1u) {
   if(up||dn) {
    app.settings_gfx_cursor=static_cast<std::uint8_t>((app.settings_gfx_cursor+(up ? 3u : 1u))%4u);
    ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
   } else if(lf||rt) {
    if(handle_win32_settings_gfx_action(window,app,lf ? -1 : 1))
     ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
   } else if(ok) {
    if(handle_win32_settings_gfx_action(window,app,0))
     ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
   }
  } else if(up||dn){scard.move_cursor(up?-1:1);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);}
  else if(lf||rt) {
   const auto before_lang=app.classic_language;
   if(scard.adjust_or_activate(lf?-1:1,app.extras,app.audio_mixer,app.classic_language)) {
    if(app.classic_language!=before_lang)SetWindowTextW(window,classic_window_title(app).data());
    sync_win32_sp_settings(app,true);
    ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
   }
  } else if(ok) {
   const auto row=scard.cursor();
   const auto before_lang=app.classic_language;
   if(scard.adjust_or_activate(0,app.extras,app.audio_mixer,app.classic_language)) {
    if(app.classic_language!=before_lang)SetWindowTextW(window,classic_window_title(app).data());
    sync_win32_sp_settings(app,true);
    app.sp_runtime.nav_apply_settings();
    if(row==7u)app.host_audio.play_test_chime_chiptune_fallback(app.audio_mixer);
    else ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
   }
  }
  redraw();return;
 }
 if(app.extras.mod_browser().active()) {
  auto& mb=app.extras.mutable_mod_browser();
  if(sel_btn){cycle_classic_language(window,app);mb.scan(app.extras,app.mod_manager.mod_root(),app.classic_language);}
  if(no||st) {
   mb.close();
   bool ret_pause=false;
   (void)app.sp_runtime.nav_back(ret_pause);
   if(app.extras.frontend_active() && app.extras.frontend_shell().current_screen()==agy::FrontEndScreen::ModManagerMenu)
    (void)app.extras.handle_frontend_input(agy::NavInput::Cancel,app.classic_language);
   ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);
  } else if(up||dn){mb.move_cursor(up?-1:1);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);}
  else if(ok) {
   if(const auto* sel=mb.selected_entry()) {
    if(activate_classic_mod_pack_from_browser(app,sel->pack_dir))ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
    else ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);
   }
  } else if(ex){clear_classic_mod_pack_from_browser(app);ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);}
  redraw();return;
 }
 if(app.extras.frontend_active()) {
  if(app.codex_open) {
   if(tp||lf){app.extras.cycle_selected_campaign_stage(-1);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);redraw();}
   else if(tn||rt){app.extras.cycle_selected_campaign_stage(1);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);redraw();}
   else if(ex){app.extras.cycle_difficulty(1);app.sp_runtime.set_difficulty(app.extras.difficulty().id);app.extras.notify_difficulty_cycled(app.classic_language);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);redraw();}
   else if(sel_btn){cycle_classic_language(window,app);}
   else if(no||st){app.codex_open=false;ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);redraw();}
   return;
  }
  const auto& shell=app.extras.frontend_shell();
  const bool stage_row=(shell.current_screen()==agy::FrontEndScreen::TitleScreen ||
   (shell.current_screen()==agy::FrontEndScreen::CampaignMenu && shell.focused_index()==0u));
  if(tp||(stage_row&&lf)){app.extras.cycle_selected_campaign_stage(-1);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);redraw();return;}
  if(tn||(stage_row&&rt)){app.extras.cycle_selected_campaign_stage(1);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);redraw();return;}
  if(ex){app.extras.cycle_difficulty(1);app.sp_runtime.set_difficulty(app.extras.difficulty().id);app.extras.notify_difficulty_cycled(app.classic_language);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);redraw();return;}
  if(sel_btn){cycle_classic_language(window,app);return;}
  std::optional<agy::NavInput> nav;
  if(up)nav=agy::NavInput::Up;
  else if(dn)nav=agy::NavInput::Down;
  else if(lf)nav=agy::NavInput::Left;
  else if(rt)nav=agy::NavInput::Right;
  else if(ok||st)nav=agy::NavInput::Confirm;
  else if(no)nav=agy::NavInput::Cancel;
  if(nav) {
   const auto prev_screen=app.extras.frontend_shell().current_screen();
   const auto act=app.extras.handle_frontend_input(*nav,app.classic_language);
   const auto next_screen=app.extras.frontend_shell().current_screen();
   if(*nav==agy::NavInput::Confirm)ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
   else if(*nav==agy::NavInput::Cancel)ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);
   else ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
   if(act.kind==agy::ShellActionKind::ExitApplication){DestroyWindow(window);return;}
   if(act.kind==agy::ShellActionKind::OpenPasswordEntry){app.extras.close_frontend_shell();app.password_ui.active=true;app.password_ui.ignore_next_char=true;}
   else if(act.kind==agy::ShellActionKind::StartNewCampaign || act.kind==agy::ShellActionKind::LaunchExhibitionMatch) {
    if(apply_classic_frontend_stage_selection(app.extras.selected_campaign_stage(),app.content,app.state)) {
     app.classic_stats=ClassicMatchStats{};
     refresh_classic_flow(app,app.state);
     sync_bench_slots_from_state(app,true);
     app.extras.push_highlight_frame(app.state);
     app.live_frame_index=0u;
     app.sp_runtime.on_match_started(app.state,app.classic_language);
     app.sp_runtime.nav_sync_match_play();
     if(act.kind==agy::ShellActionKind::StartNewCampaign) {
      app.extras.mutable_campaign_loop().open_pre_match_intro(
       app.extras.selected_campaign_stage(),app.extras.difficulty().id,app.extras.save_directory());
     }
    }
   } else if(act.kind==agy::ShellActionKind::ContinueCampaignSlot && app.extras.has_save_directory()) {
    app.checkpoint_message=app.extras.quick_load_slot(static_cast<std::size_t>(act.payload_index),app.state,app.identity,app.classic_language);
    load_win32_slot_cmsf(app,static_cast<std::size_t>(act.payload_index));
    app.extras.clear_goal_log();
    refresh_classic_flow(app,app.state);sync_bench_slots_from_state(app,true);
    app.duel_cutin.sync_choreo_from_state(app.state,app.classic_language);
    if(!app.checkpoint_message.empty()) {
     app.extras.trigger_action_toast(ClassicEventToastKind::quick_saved,app.checkpoint_message);
     ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
    } else {
     ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);
    }
   } else if(act.kind==agy::ShellActionKind::ToggleModPack ||
             (prev_screen!=agy::FrontEndScreen::ModManagerMenu && next_screen==agy::FrontEndScreen::ModManagerMenu)) {
    app.sp_runtime.nav_enter_mods(false);
    app.extras.mutable_mod_browser().open(app.extras,app.mod_manager.mod_root(),app.classic_language);
   } else if(prev_screen!=agy::FrontEndScreen::SettingsMenu && next_screen==agy::FrontEndScreen::SettingsMenu) {
    app.sp_runtime.nav_enter_settings(false);
    open_win32_settings_card(app);
   }
   redraw();
  }
  return;
 }
 if(app.extras.campaign_loop().intro_active()) {
  if(sel_btn)cycle_classic_language(window,app);
  else if(ex) {
   app.extras.cycle_difficulty(1);
   app.sp_runtime.set_difficulty(app.extras.difficulty().id);
   app.extras.mutable_campaign_loop().mutable_progress().difficulty_id=app.extras.difficulty().id;
   (void)app.extras.save_campaign_progress_if_configured();
   app.extras.notify_difficulty_cycled(app.classic_language);
   ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);
  } else if(ok||st) {
   app.extras.mutable_campaign_loop().dismiss_intro_start_match();
   (void)app.story.begin_campaign_stage(resolve_win32_story_stage1(app),true);
   app.paused=false;app.extras.set_focus_loss_paused(false);app.clear_buttons();
   app.classic_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
   ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
   ClassicAudioEventRouter::play_whistle_kickoff(app.audio_mixer,&app.host_audio);
  } else if(no) {
   app.extras.mutable_campaign_loop().close_intro();
   ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);
  }
  redraw();return;
 }
 if(!app.password_ui.active && is_classic_result_overlay_active(app,app.state)) {
  if(ok||st) {
   const auto pm=app.extras.step_post_match_result_flow(
       app.state,app.content,app.original_password_content,
       app.extras.difficulty().id,app.extras.save_directory(),app.classic_flow.result_route,app.audio_mixer);
   if(pm.advanced_to_next_stage) {
    app.classic_stats=ClassicMatchStats{};app.classic_flow=ClassicMatchFlowState{};
    refresh_classic_flow(app,app.state);sync_bench_slots_from_state(app,true);
    app.extras.push_highlight_frame(app.state);app.clear_buttons();
    redraw();
   } else if(pm.handled) {
    app.clear_buttons();
    redraw();
   }
  } else if(no && app.extras.post_match_flow_step()==ClassicPostMatchFlowStep::xp_levelup) {
   app.extras.reset_post_match_flow_step();
   ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);
   redraw();
  }
  return;
 }
 if(app.extras.preview_story_cutscene()) {
  if(ok) {
   (void)app.extras.advance_story_cutscene_page(app.story,app.classic_flow);
   ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
   redraw();return;
  }
  if(no||st) {
   app.extras.close_story_cutscene();
   ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);
   redraw();return;
  }
 }
 if(app.story.active()) {
  if(ex){(void)handle_win32_story_action(app,ClassicStoryActionInput::toggle_auto);redraw();return;}
  if(tn){(void)handle_win32_story_action(app,ClassicStoryActionInput::cycle_speed);redraw();return;}
  if(ok){(void)handle_win32_story_action(app,ClassicStoryActionInput::confirm);redraw();return;}
  if(no){(void)handle_win32_story_action(app,ClassicStoryActionInput::skip_scene);redraw();return;}
  if(up||lf){(void)handle_win32_story_action(app,ClassicStoryActionInput::choice_prev);redraw();return;}
  if(dn||rt){(void)handle_win32_story_action(app,ClassicStoryActionInput::choice_next);redraw();return;}
  if(st){toggle_pause(window,app);}
  return;
 }
 if(is_classic_tactics_active(app)) {
  if(st){toggle_pause(window,app);return;}
  if(up){ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);handle_classic_tactics_key(window,app,VK_UP);}
  else if(dn){ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);handle_classic_tactics_key(window,app,VK_DOWN);}
  else if(lf){ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);handle_classic_tactics_key(window,app,VK_LEFT);}
  else if(rt){ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);handle_classic_tactics_key(window,app,VK_RIGHT);}
  else if(tp){step_classic_win32_tactics_tab(app,-1,false);redraw();}
  else if(tn){step_classic_win32_tactics_tab(app,1,false);redraw();}
  else if(ok) {
   if(app.tactics_ui.mode!=ClassicTacticsSubMode::bench_reserve)ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
   handle_classic_tactics_key(window,app,'Z');
  }
  else if(no){ClassicAudioEventRouter::play_menu_cancel(app.audio_mixer,&app.host_audio);handle_classic_tactics_key(window,app,'X');}
  return;
 }
 if(app.paused) {
  if(up){app.pause_menu_cursor=static_cast<std::uint8_t>((app.pause_menu_cursor+4u)%6u);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);redraw();return;}
  if(dn){app.pause_menu_cursor=static_cast<std::uint8_t>((app.pause_menu_cursor+2u)%6u);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);redraw();return;}
  if(lf||rt){app.pause_menu_cursor=static_cast<std::uint8_t>(app.pause_menu_cursor^1u);ClassicAudioEventRouter::play_menu_cursor(app.audio_mixer,&app.host_audio);redraw();return;}
  if(st || (ok && (app.extras.focus_loss_paused() || app.pause_menu_cursor==0u))) {
   ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
   toggle_pause(window,app);
  } else if(ok) {
   switch(static_cast<ClassicPauseMenuActionId>(app.pause_menu_cursor)) {
   case ClassicPauseMenuActionId::tactics_subs:
    app.tactics_overlay=true;
    app.tactics_ui.mode=ClassicTacticsSubMode::menu;
    sync_bench_slots_from_state(app,false);
    app.paused=false;app.extras.set_focus_loss_paused(false);app.clear_buttons();
    app.classic_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
    break;
   case ClassicPauseMenuActionId::save_load:
    app.extras.mutable_keybind_help().close();
    app.extras.mutable_stats_drawer().close();
    app.extras.mutable_settings_card().close();
    app.extras.mutable_save_browser().open(app.extras,app.identity,app.classic_language);
    break;
   case ClassicPauseMenuActionId::settings_audio:
    app.extras.mutable_save_browser().close();
    app.extras.mutable_keybind_help().close();
    app.extras.mutable_stats_drawer().close();
    open_win32_settings_card(app);
    break;
   case ClassicPauseMenuActionId::controls_help:
    app.extras.mutable_save_browser().close();
    app.extras.mutable_stats_drawer().close();
    app.extras.mutable_settings_card().close();
    app.extras.mutable_keybind_help().open();
    break;
   case ClassicPauseMenuActionId::return_title:
    app.extras.return_to_frontend_title(
     app.paused,app.preview_pause_menu,app.classic_language);
    app.clear_buttons();
    break;
   case ClassicPauseMenuActionId::resume:
   default:
    toggle_pause(window,app);
    return;
   }
   ClassicAudioEventRouter::play_menu_confirm(app.audio_mixer,&app.host_audio);
   redraw();
  }
 }
}
bool poll_classic_xinput(HWND window,App& app,bool focused) {
 if(!app.xinput.read)return false;
 XINPUT_STATE state{};
 if(app.classic_xinput_id && app.xinput.read(*app.classic_xinput_id,&state)!=ERROR_SUCCESS) {
  app.classic_xinput_id.reset();
  app.classic_xinput_held=0;
  app.classic_xinput_stick=0;
  app.classic_xinput_start_down=false;
  app.extras.gamepad_nav().reset();
  classic_sync_buttons(app);
 }
 if(!app.classic_xinput_id) {
  for(DWORD id=0;id<XUSER_MAX_COUNT;++id) {
   if(app.xinput.read(id,&state)==ERROR_SUCCESS){app.classic_xinput_id=id;break;}
  }
 }
 if(!app.classic_xinput_id || app.xinput.read(*app.classic_xinput_id,&state)!=ERROR_SUCCESS)return false;
 if(!focused) {
  app.classic_xinput_held=0;
  app.classic_xinput_stick=0;
  app.classic_xinput_start_down=false;
  app.extras.gamepad_nav().reset();
  classic_sync_buttons(app);
  return false;
 }
 const auto raw_buttons=state.Gamepad.wButtons;
 std::uint16_t nav_mask=0u;
 if((raw_buttons&XINPUT_GAMEPAD_DPAD_UP)!=0 || state.Gamepad.sThumbLY>=16000)nav_mask|=gp_up;
 if((raw_buttons&XINPUT_GAMEPAD_DPAD_DOWN)!=0 || state.Gamepad.sThumbLY<=-16000)nav_mask|=gp_down;
 if((raw_buttons&XINPUT_GAMEPAD_DPAD_LEFT)!=0 || state.Gamepad.sThumbLX<=-16000)nav_mask|=gp_left;
 if((raw_buttons&XINPUT_GAMEPAD_DPAD_RIGHT)!=0 || state.Gamepad.sThumbLX>=16000)nav_mask|=gp_right;
 if((raw_buttons&XINPUT_GAMEPAD_A)!=0)nav_mask|=gp_confirm;
 if((raw_buttons&(XINPUT_GAMEPAD_B|XINPUT_GAMEPAD_X))!=0)nav_mask|=gp_cancel;
 if((raw_buttons&XINPUT_GAMEPAD_START)!=0)nav_mask|=gp_pause;
 if((raw_buttons&XINPUT_GAMEPAD_LEFT_SHOULDER)!=0)nav_mask|=gp_tab_prev;
 if((raw_buttons&XINPUT_GAMEPAD_RIGHT_SHOULDER)!=0)nav_mask|=gp_tab_next;
 if((raw_buttons&XINPUT_GAMEPAD_Y)!=0)nav_mask|=gp_extra;
 if((raw_buttons&XINPUT_GAMEPAD_BACK)!=0)nav_mask|=gp_select;
 const auto pressed=app.extras.gamepad_nav().update(nav_mask,GetTickCount64());
 const bool start_down=(raw_buttons&XINPUT_GAMEPAD_START)!=0;
 const bool fresh_start=start_down && !app.classic_xinput_start_down;
 app.classic_xinput_start_down=start_down;
 const bool overlay_nav=classic_gamepad_overlay_active(app);
 if(overlay_nav || app.paused || app.password_ui.active) {
  app.classic_xinput_held=0;
  app.classic_xinput_stick=0;
  classic_sync_buttons(app);
  if(overlay_nav && pressed!=0u)dispatch_classic_gamepad_nav(window,app,pressed);
  return false;
 }
 std::uint8_t held=0;
 if((raw_buttons&XINPUT_GAMEPAD_DPAD_RIGHT)!=0)held|=1u;
 if((raw_buttons&XINPUT_GAMEPAD_DPAD_LEFT)!=0)held|=2u;
 if((raw_buttons&XINPUT_GAMEPAD_DPAD_DOWN)!=0)held|=4u;
 if((raw_buttons&XINPUT_GAMEPAD_DPAD_UP)!=0)held|=8u;
 if((raw_buttons&XINPUT_GAMEPAD_BACK)!=0)held|=32u;
 if((raw_buttons&(XINPUT_GAMEPAD_B|XINPUT_GAMEPAD_X))!=0)held|=64u;
 if((raw_buttons&XINPUT_GAMEPAD_A)!=0)held|=128u;
 std::uint8_t stick=0;
 stick|=classic_xinput_axis(state.Gamepad.sThumbLX,1u,2u);
 stick|=classic_xinput_axis(state.Gamepad.sThumbLY,8u,4u);
 app.classic_xinput_held=held;
 app.classic_xinput_stick=stick;
 classic_sync_buttons(app);
 return fresh_start;
}
void enable_per_monitor_v2_dpi() {
 if(const auto user32=GetModuleHandleW(L"user32.dll")) {
  using SetDpiContextFn=BOOL (WINAPI*)(HANDLE);
  if(const auto set_dpi=reinterpret_cast<SetDpiContextFn>(GetProcAddress(user32,"SetProcessDpiAwarenessContext"))) {
   if(set_dpi(reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4))))return;
  }
 }
 SetProcessDPIAware();
}
void adjust_window_rect_for_window_dpi(RECT& rect,DWORD style,HWND reference=nullptr) {
 if(const auto user32=GetModuleHandleW(L"user32.dll")) {
  using AdjustForDpiFn=BOOL (WINAPI*)(LPRECT,DWORD,BOOL,DWORD,UINT);
  using GetDpiForWindowFn=UINT (WINAPI*)(HWND);
  using GetDpiForSystemFn=UINT (WINAPI*)();
  const auto adjust_dpi=reinterpret_cast<AdjustForDpiFn>(GetProcAddress(user32,"AdjustWindowRectExForDpi"));
  if(adjust_dpi) {
   UINT dpi=96;
   if(reference) {
    if(const auto get_win_dpi=reinterpret_cast<GetDpiForWindowFn>(GetProcAddress(user32,"GetDpiForWindow"))) {
     const auto value=get_win_dpi(reference);
     if(value)dpi=value;
    }
   } else if(const auto get_sys_dpi=reinterpret_cast<GetDpiForSystemFn>(GetProcAddress(user32,"GetDpiForSystem"))) {
    const auto value=get_sys_dpi();
    if(value)dpi=value;
   }
   if(adjust_dpi(&rect,style,FALSE,0,dpi))return;
  }
 }
 AdjustWindowRect(&rect,style,FALSE);
}
LRESULT CALLBACK window_proc(HWND window,UINT message,WPARAM wparam,LPARAM lparam) {
 auto* app=reinterpret_cast<App*>(GetWindowLongPtrW(window,GWLP_USERDATA));
 if(message==WM_NCCREATE){app=static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(app));}
 if(!app)return DefWindowProcW(window,message,wparam,lparam);
 switch(message){
 case WM_CREATE:{
  if(app->manual_classic_ticks)return 0;
  app->xinput.open();
  app->practice_timing.reset(PracticeTickSchedule::Clock::now());
  app->classic_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback && !app->no_audio) {
   app->wave_out.open(app->audio_mixer.sample_rate());
   sync_classic_win32_audio(*app,std::nullopt);
  }
  return SetTimer(window,1,app->loopback ? 8 : 16,nullptr) ? 0 : -1;
 }
 case WM_SIZE:InvalidateRect(window,nullptr,FALSE);return 0;
 case WM_KILLFOCUS:
  app->clear_buttons();
  if(app->playback)app->playback->pause();
  if(app->classic_playback)app->classic_playback->pause();
  if(!app->practice_setup && !app->loopback) {
   if(!app->playback && !app->classic_playback && !app->paused) {
    app->extras.set_focus_loss_paused(true);
   }
   app->paused=true;
  }
  app->extras.gamepad_nav().reset();
  app->classic_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
  InvalidateRect(window,nullptr,FALSE);return 0;
 case WM_LBUTTONDOWN:
  if(!app->practice_setup && !app->loopback && !app->playback && !app->classic_playback &&
     app->paused && app->extras.focus_loss_paused() &&
     !app->extras.frontend_active() && !app->extras.campaign_loop().intro_active() &&
     !app->extras.save_browser().active() && !app->extras.mod_browser().active() &&
     !app->extras.settings_card().active() && !app->extras.keybind_help().active() &&
     !app->extras.stats_drawer().active() && !app->extras.replay_theater().active() &&
     !app->password_ui.active) {
   toggle_pause(window,*app);
   return 0;
  }
  return 0;
 case WM_CHAR:{
  if(!app->practice && !app->practice_setup && !app->classic_playback && !app->playback && app->password_ui.active) {
   if(app->password_ui.ignore_next_char) {
    app->password_ui.ignore_next_char=false;
    return 0;
   }
   if(wparam>=0x20 && wparam<0x7f && app->password_ui.input_text.size()<72u) {
    app->password_ui.input_text.push_back(static_cast<wchar_t>(wparam));
    app->password_ui.error.clear();
    app->password_ui.info.clear();
    InvalidateRect(window,nullptr,FALSE);
   }
   return 0;
  }
  return 0;
 }
 case WM_KEYDOWN:{
  const auto repeated=(lparam&(1LL<<30))!=0;
  if(!app->practice && !app->practice_setup && !app->classic_playback && !app->playback && app->password_ui.active) {
   if(wparam==VK_ESCAPE) {
    app->password_ui.active=false;
    app->paused=app->password_ui.prior_paused;
    app->clear_buttons();
    ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    InvalidateRect(window,nullptr,FALSE);
   } else if(wparam==VK_RETURN && !repeated) {
    if(submit_original_password(*app,app->password_ui.input_text))
     ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
    else ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    InvalidateRect(window,nullptr,FALSE);
   } else if(wparam==VK_LEFT || wparam==VK_RIGHT) {
    classic_step_password_text_slot(app->password_ui.input_text,app->password_ui.gamepad_caret,wparam==VK_LEFT?-1:1,0);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    InvalidateRect(window,nullptr,FALSE);
   } else if(wparam==VK_UP || wparam==VK_DOWN) {
    classic_step_password_text_slot(app->password_ui.input_text,app->password_ui.gamepad_caret,0,wparam==VK_UP?1:-1);
    app->password_ui.error.clear();
    app->password_ui.info.clear();
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    InvalidateRect(window,nullptr,FALSE);
   } else if(wparam==VK_BACK) {
    if(!app->password_ui.input_text.empty())app->password_ui.input_text.pop_back();
    app->password_ui.error.clear();
    app->password_ui.info.clear();
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    InvalidateRect(window,nullptr,FALSE);
   } else if(wparam=='V' && !repeated && (GetKeyState(VK_CONTROL)&0x8000)!=0) {
    if(paste_clipboard_into_password(*app)) {
     app->extras.notify_password_feedback(
      ClassicHostOfflineExtras::PasswordFeedbackKind::pasted_ok,
      std::nullopt,app->classic_language);
     ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
    } else {
     app->extras.notify_password_feedback(
      ClassicHostOfflineExtras::PasswordFeedbackKind::clipboard_invalid,
      std::nullopt,app->classic_language);
     ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    }
    InvalidateRect(window,nullptr,FALSE);
   } else if(wparam=='C' && !repeated && (GetKeyState(VK_CONTROL)&0x8000)!=0) {
    std::optional<std::string> payload=build_current_original_password_string(*app,app->state);
    if(!payload && !app->password_ui.input_text.empty()) {
     payload=narrow_ascii(app->password_ui.input_text);
    }
    if(payload && !payload->empty()) {
     copy_password_to_clipboard(*payload);
     app->extras.notify_password_feedback(
      ClassicHostOfflineExtras::PasswordFeedbackKind::copied_ok,
      std::nullopt,app->classic_language);
     ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
    } else {
     ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    }
    InvalidateRect(window,nullptr,FALSE);
   }
   return 0;
  }
  if(wparam==VK_F1 && !repeated && !app->practice && !app->practice_setup && !app->playback && !app->classic_playback) {
   app->extras.mutable_save_browser().close();
   app->extras.mutable_stats_drawer().close();
   app->extras.mutable_settings_card().close();
   if(auto live=app->extras.close_replay_theater()) {
    app->state=*live;
    refresh_classic_flow(*app,app->state);
    sync_win32_choreo_replay_theater(*app);
   }
   app->extras.mutable_keybind_help().toggle();
   app->clear_buttons();
   if(app->extras.keybind_help().active())ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
   else ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(wparam==VK_F12 && !repeated && !app->practice && !app->practice_setup && !app->playback && !app->classic_playback) {
   app->extras.mutable_save_browser().close();
   app->extras.mutable_keybind_help().close();
   app->extras.mutable_settings_card().close();
   if(auto live=app->extras.close_replay_theater()) {
    app->state=*live;
    refresh_classic_flow(*app,app->state);
    sync_win32_choreo_replay_theater(*app);
   }
   app->extras.mutable_stats_drawer().toggle();
   app->clear_buttons();
   if(app->extras.stats_drawer().active())ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
   else ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(wparam==VK_F11 && !repeated && !app->practice && !app->practice_setup && !app->playback && !app->classic_playback) {
   app->extras.mutable_save_browser().close();
   app->extras.mutable_keybind_help().close();
   app->extras.mutable_stats_drawer().close();
   app->extras.mutable_settings_card().close();
   if(auto live=app->extras.toggle_replay_theater(app->state,app->classic_language)) {
    app->state=*live;
    app->sp_runtime.stop_highlight_playback();
    refresh_classic_flow(*app,app->state);
    sync_win32_choreo_replay_theater(*app);
    ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   } else {
    app->clear_buttons();
    sync_win32_choreo_replay_theater(*app);
    ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
   }
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback &&
     app->sp_runtime.achievements_gallery_active()) {
   if(!repeated) {
    const auto& kb=app->extras.custom_keybinds();
    if(wparam==VK_F2) {
     cycle_classic_language(window,*app);
    } else if(wparam==VK_UP || wparam==VK_DOWN || wparam==VK_PRIOR || wparam==VK_NEXT) {
     app->sp_runtime.scroll_achievements_gallery((wparam==VK_UP || wparam==VK_PRIOR) ? -1 : 1);
     ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    } else if(wparam==VK_ESCAPE || wparam==VK_BACK || wparam=='X' || wparam=='U' ||
              wparam==VK_RETURN || wparam==kb.cancel_vk) {
     app->sp_runtime.close_achievements_gallery();
     ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    }
    InvalidateRect(window,nullptr,FALSE);
   }
   return 0;
  }
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback && app->extras.stats_drawer().active()) {
   if(wparam==VK_F2 && !repeated) {
    cycle_classic_language(window,*app);
   } else if(wparam==VK_ESCAPE && !repeated) {
    app->extras.mutable_stats_drawer().close();
    ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   }
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback && app->extras.keybind_help().active()) {
   auto& help=app->extras.mutable_keybind_help();
   if(wparam==VK_F2 && !repeated) {
    cycle_classic_language(window,*app);
   } else if(help.listening()) {
    if(wparam==VK_ESCAPE && !repeated) {
     help.cancel_listening();
     ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    } else if(!repeated) {
     if(help.handle_listen_key(static_cast<std::uint16_t>(wparam),app->extras,app->classic_input_map,app->classic_language)) {
      app->clear_buttons();
      ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
     } else {
      ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
     }
    }
   } else if(wparam==VK_ESCAPE && !repeated) {
    help.close();
    ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   } else if((wparam==VK_UP || wparam==VK_DOWN) && !repeated) {
    help.move_cursor(wparam==VK_UP ? -1 : 1);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   } else if((wparam==VK_PRIOR || wparam==VK_LEFT || wparam==VK_NEXT || wparam==VK_RIGHT) && !repeated) {
    help.scroll_rows((wparam==VK_PRIOR || wparam==VK_LEFT) ? -1 : 1);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   } else if((wparam==VK_HOME || wparam==VK_END) && !repeated) {
    if(wparam==VK_HOME)help.scroll_home();else help.scroll_end();
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   } else if((wparam==VK_RETURN || wparam=='R') && !repeated) {
    help.begin_listening(app->classic_language);
    ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
   } else if(wparam=='A' && !repeated) {
    help.close();
    open_win32_settings_card(*app);
    ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
   } else if((wparam==VK_DELETE || wparam==VK_BACK) && !repeated) {
    help.reset_to_defaults(app->extras,app->classic_input_map,app->classic_language);
    app->clear_buttons();
    ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
   }
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback && app->extras.replay_theater().active()) {
   auto& rt=app->extras.mutable_replay_theater();
   if(wparam==VK_F2 && !repeated) {
    cycle_classic_language(window,*app);
   } else if(wparam==VK_ESCAPE && !repeated) {
    if(auto live=app->extras.close_replay_theater()) {
     app->state=*live;
     app->sp_runtime.stop_highlight_playback();
     refresh_classic_flow(*app,app->state);
     sync_win32_choreo_replay_theater(*app);
    }
    ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   } else if((wparam==VK_SPACE || wparam=='Z' || wparam==VK_RETURN) && !repeated) {
    rt.toggle_play();
    if(rt.is_playing())ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
    else ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   } else if(wparam==VK_LEFT || wparam==VK_OEM_4 || wparam==VK_OEM_COMMA) {
    rt.step_frame(-1);
    sync_win32_choreo_replay_theater(*app);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   } else if(wparam==VK_RIGHT || wparam==VK_OEM_6 || wparam==VK_OEM_PERIOD) {
    rt.step_frame(1);
    sync_win32_choreo_replay_theater(*app);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   } else if((wparam==VK_PRIOR || wparam==VK_UP) && !repeated) {
    rt.jump_bookmark_or_page(-1);
    sync_win32_choreo_replay_theater(*app);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   } else if((wparam==VK_NEXT || wparam==VK_DOWN) && !repeated) {
    rt.jump_bookmark_or_page(1);
    sync_win32_choreo_replay_theater(*app);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   } else if((wparam=='J' || wparam=='K') && !repeated) {
    const int gdir=(wparam=='J') ? -1 : 1;
    const bool jumped=rt.jump_goal_bookmark(gdir,app->classic_language);
    sync_win32_choreo_replay_theater(*app);
    app->extras.notify_replay_goal_jump(jumped,rt.goal_bookmark_count(),app->classic_language);
    if(jumped)ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    else ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   } else if((wparam==VK_TAB || wparam=='R') && !repeated) {
    rt.cycle_speed();
    app->extras.notify_replay_speed_changed(rt.speed_label(app->classic_language),app->classic_language);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   } else if(wparam=='G' && !repeated) {
    app->extras.mutable_audio_settings().auto_replay_on_goal=
     !app->extras.audio_settings().auto_replay_on_goal;
    (void)app->extras.save_audio_settings_if_configured();
    app->extras.notify_auto_replay_toggled(
     app->extras.audio_settings().auto_replay_on_goal,app->classic_language);
    ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
   } else if((wparam=='E' || wparam=='S') && !repeated) {
    if(rt.export_clip(app->extras,app->identity,app->classic_language))ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
    else ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   }
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(wparam==VK_F10 && !repeated && (GetKeyState(VK_SHIFT)&0x8000)!=0 &&
     !app->practice && !app->practice_setup && !app->playback && !app->classic_playback) {
   app->perf_hud_visible=!app->perf_hud_visible;
   ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(wparam==VK_F10 && !repeated && !app->practice && !app->practice_setup && !app->playback && !app->classic_playback) {
   app->extras.mutable_keybind_help().close();
   app->extras.mutable_stats_drawer().close();
   app->extras.mutable_settings_card().close();
   if(auto live=app->extras.close_replay_theater()) {
    app->state=*live;
    refresh_classic_flow(*app,app->state);
    sync_win32_choreo_replay_theater(*app);
   }
   app->extras.mutable_save_browser().toggle(app->extras,app->identity,app->classic_language);
   if(app->extras.save_browser().active()) {
    app->clear_buttons();
    ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
   } else {
    ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   }
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback && app->extras.save_browser().active()) {
   if(wparam==VK_F2 && !repeated) {
    cycle_classic_language(window,*app);
    app->extras.mutable_save_browser().refresh(app->extras,app->identity,app->classic_language);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   }
   if(wparam==VK_ESCAPE && !repeated) {
    auto& browser=app->extras.mutable_save_browser();
    if(browser.delete_confirm_armed()) {
     browser.cancel_delete_confirm();
     browser.set_status_message(L"");
    } else {
     browser.close();
    }
    ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   }
   if(!repeated) {
    auto& browser=app->extras.mutable_save_browser();
    ClassicCampaignState camp{};
    if(app->classic_continue_state)camp=app->classic_continue_state->campaign;
    else if(app->classic_flow.original.stage<34u)camp.current_stage=app->classic_flow.original.stage;
    if(wparam==VK_DELETE || wparam==VK_BACK) {
     const auto res=browser.delete_selected(app->extras,app->identity,app->classic_language);
     app->checkpoint_message=browser.status_message();
     if(res==ClassicSaveBrowserResult::deleted) {
      if(app->extras.has_save_directory()) {
       std::error_code ec;
       std::filesystem::remove(win32_slot_cmsf(*app,browser.cursor()),ec);
      }
      if(!browser.status_message().empty())app->extras.trigger_action_toast(ClassicEventToastKind::quick_saved,browser.status_message());
      ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
     } else if(res==ClassicSaveBrowserResult::confirm_delete_pending) {
      ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
     } else {
      ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
     }
    } else if(wparam==VK_UP) {
     browser.move_cursor(-1);
     ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    } else if(wparam==VK_DOWN) {
     browser.move_cursor(1);
     ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    } else if(wparam==VK_LEFT || wparam==VK_RIGHT) {
     browser.toggle_action();
     ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    } else if(wparam=='S') {
     const auto res=browser.save_selected(app->extras,app->state,app->identity,camp,app->classic_language);
     app->checkpoint_message=browser.status_message();
     if(res==ClassicSaveBrowserResult::saved) {
      save_win32_slot_cmsf(*app,browser.cursor());
      if(!browser.status_message().empty())app->extras.trigger_action_toast(ClassicEventToastKind::quick_saved,browser.status_message());
      ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
     } else {
      ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
     }
    } else if(wparam=='L') {
     const auto res=browser.load_selected(app->extras,app->state,app->identity,app->classic_language);
     app->checkpoint_message=browser.status_message();
     if(res==ClassicSaveBrowserResult::loaded) {
      load_win32_slot_cmsf(*app,browser.cursor());
      app->extras.clear_goal_log();
      refresh_classic_flow(*app,app->state);
      sync_bench_slots_from_state(*app,true);
      app->duel_cutin.sync_choreo_from_state(app->state,app->classic_language);
      if(!browser.status_message().empty())app->extras.trigger_action_toast(ClassicEventToastKind::quick_saved,browser.status_message());
      ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
     } else {
      ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
     }
    } else if(wparam=='Z' || wparam==VK_RETURN) {
     const auto res=browser.confirm_selected(app->extras,app->state,app->identity,camp,app->classic_language);
     app->checkpoint_message=browser.status_message();
     if(res==ClassicSaveBrowserResult::loaded) {
      load_win32_slot_cmsf(*app,browser.cursor());
      app->extras.clear_goal_log();
      refresh_classic_flow(*app,app->state);
      sync_bench_slots_from_state(*app,true);
      app->duel_cutin.sync_choreo_from_state(app->state,app->classic_language);
      if(!browser.status_message().empty())app->extras.trigger_action_toast(ClassicEventToastKind::quick_saved,browser.status_message());
      ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
     } else if(res==ClassicSaveBrowserResult::saved) {
      save_win32_slot_cmsf(*app,browser.cursor());
      if(!browser.status_message().empty())app->extras.trigger_action_toast(ClassicEventToastKind::quick_saved,browser.status_message());
      ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
     } else {
      ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
     }
    }
    InvalidateRect(window,nullptr,FALSE);
   }
   return 0;
  }
  if(wparam==VK_ESCAPE){DestroyWindow(window);return 0;}
  if(wparam==VK_F2 && !repeated && !app->practice && !app->practice_setup && !app->playback) {
   cycle_classic_language(window,*app);
   return 0;
  }
  if(wparam==VK_F3 && !repeated && !app->practice && !app->practice_setup && !app->playback) {
   app->debug_overlay=!app->debug_overlay;
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(wparam=='M' && !repeated && !app->practice && !app->practice_setup && !app->playback && !app->password_ui.active) {
   const auto& kb=app->extras.custom_keybinds();
   if(kb.confirm_vk!='M' && kb.cancel_vk!='M' && kb.tactics_vk!='M' &&
      kb.password_vk!='M' && kb.pause_vk!='M' && kb.speed_tab_vk!='M') {
    ClassicHostAudioEngine::toggle_mute_with_feedback(app->audio_mixer,app->host_audio);
    app->extras.mutable_audio_settings().muted=app->audio_mixer.is_muted();
    (void)app->extras.save_audio_settings_if_configured();
    sync_win32_sp_settings(*app,true);
    app->extras.notify_audio_toggled(app->audio_mixer.is_muted(),app->classic_language);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   }
  }
  if(wparam==VK_F4 && !repeated && !app->practice && !app->practice_setup && !app->playback && !app->classic_playback) {
   if((GetKeyState(VK_SHIFT)&0x8000)!=0) {
    app->sp_runtime.toggle_achievements_gallery();
    if(app->sp_runtime.achievements_gallery_active())ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
    else ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   } else {
    (void)dispatch_classic_story_input(
     app->story,app->extras,app->audio_mixer,&app->host_audio,
     ClassicStoryActionInput::toggle_auto,app->classic_language);
   }
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(wparam=='J' && !repeated && (GetKeyState(VK_CONTROL)&0x8000)!=0 && !app->practice && !app->practice_setup && !app->playback) {
   trigger_win32_live_snapshot_hotkey(*app);
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(wparam=='V' && !repeated && (GetKeyState(VK_CONTROL)&0x8000)!=0 && !app->practice && !app->practice_setup && !app->playback) {
   toggle_win32_ct2_split_view(*app);
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(wparam==VK_F7 && !repeated && !app->practice && !app->practice_setup && !app->playback && !app->classic_playback) {
   if(app->story.active()) {
    (void)dispatch_classic_story_input(
     app->story,app->extras,app->audio_mixer,&app->host_audio,
     ClassicStoryActionInput::skip_all,app->classic_language);
   } else if((GetKeyState(VK_SHIFT)&0x8000)!=0) {
    app->story.preview_entry_scene();
    app->clear_buttons();
    ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
   } else {
    app->ct2_cinematic_enabled=!app->ct2_cinematic_enabled;
    if(!app->ct2_cinematic_enabled)app->ct2_preview_scene=ClassicCt2SceneKind::none;
   }
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback &&
     app->extras.preview_story_cutscene() && !repeated) {
   const auto& kb=app->extras.custom_keybinds();
   if(wparam==kb.confirm_vk || wparam=='Z' || wparam==VK_RETURN) {
    (void)app->extras.advance_story_cutscene_page(app->story,app->classic_flow);
    ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   }
   if(wparam==kb.cancel_vk || wparam=='X' || wparam==VK_ESCAPE) {
    app->extras.close_story_cutscene();
    ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   }
  }
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback && app->story.active()) {
   const auto& kb=app->extras.custom_keybinds();
   if((wparam==kb.speed_tab_vk || wparam==VK_TAB) && !repeated) {
    (void)handle_win32_story_action(*app,ClassicStoryActionInput::cycle_speed);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   }
   if((wparam==kb.confirm_vk || wparam=='Z' || wparam==VK_RETURN) && !repeated) {
    (void)handle_win32_story_action(*app,ClassicStoryActionInput::confirm);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   }
   if((wparam==kb.cancel_vk || wparam=='X') && !repeated) {
    (void)handle_win32_story_action(*app,ClassicStoryActionInput::skip_scene);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   }
   if(wparam==VK_UP || wparam==VK_LEFT) {
    (void)handle_win32_story_action(*app,ClassicStoryActionInput::choice_prev);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   }
   if(wparam==VK_DOWN || wparam==VK_RIGHT) {
    (void)handle_win32_story_action(*app,ClassicStoryActionInput::choice_next);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   }
   if(wparam==kb.pause_vk) {
    toggle_pause(window,*app);
    return 0;
   }
   return 0;
  }
  if((wparam==app->extras.custom_keybinds().tactics_vk || wparam==VK_BACK) && !repeated && !app->practice &&
     !app->practice_setup && !app->playback && !app->classic_playback &&
     is_classic_halftime_interval(app->state.session) && app->interval_confirmed) {
   app->interval_confirmed=false;
   app->tactics_ui.mode=ClassicTacticsSubMode::menu;
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(wparam==VK_F6 && !repeated && !app->practice && !app->practice_setup && !app->playback) {
   if((GetKeyState(VK_SHIFT)&0x8000)!=0) {
    if(!app->foundation.original_rules_locked()) {
     const std::filesystem::path pack_root=app->foundation_mod_pack_path
      ? *app->foundation_mod_pack_path
      : (app->mod_manager.has_mod() ? app->mod_manager.mod_root() : std::filesystem::path{});
     const auto cyc=cycle_classic_mod_custom_shader(app->foundation,pack_root,app->classic_language);
     if(cyc.switched) {
      app->extras.trigger_action_toast(ClassicEventToastKind::shader_switched,cyc.toast_label);
      ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
     }
    }
   } else {
    app->extras.cycle_shader();
    app->extras.notify_shader_switched(app->classic_language);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   }
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(wparam==VK_F8 && !repeated && !app->practice && !app->practice_setup && !app->playback && !app->classic_playback) {
   if((GetKeyState(VK_SHIFT)&0x8000)!=0) {
    if(app->extras.is_rewinding()) {
     if(auto restored=app->extras.stop_instant_replay())app->state=*restored;
     app->extras.notify_instant_replay_toggled(false,app->classic_language);
     ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    } else if(app->extras.start_instant_replay(app->state)) {
     app->paused=false;
     app->clear_buttons();
     app->extras.notify_instant_replay_toggled(true,app->classic_language);
     ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
    }
   } else {
    toggle_win32_ct2_split_view(*app);
   }
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(wparam==VK_F9 && !repeated && !app->practice && !app->practice_setup && !app->playback && !app->classic_playback &&
     ((GetKeyState(VK_SHIFT)&0x8000)!=0 || !app->extras.has_save_directory()) && app->sprite_pack_path) {
   (void)reload_classic_win32_sprite_pack(*app);
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(wparam==VK_F9 && !repeated && !app->practice && !app->practice_setup && !app->playback && !app->classic_playback &&
     app->extras.has_save_directory()) {
   app->checkpoint_message=app->extras.quick_load_slot(0u,app->state,app->identity,app->classic_language);
   load_win32_slot_cmsf(*app,0u);
   app->duel_cutin.sync_choreo_from_state(app->state,app->classic_language);
   if(!app->checkpoint_message.empty()) {
    app->extras.trigger_action_toast(ClassicEventToastKind::quick_saved,app->checkpoint_message);
    ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
   } else {
    ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   }
   app->extras.clear_goal_log();
   refresh_classic_flow(*app,app->state);
   sync_bench_slots_from_state(*app,true);
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback && app->extras.settings_card().active()) {
   if(!repeated) {
    auto& scard=app->extras.mutable_settings_card();
    const auto& kb=app->extras.custom_keybinds();
    if(wparam==VK_F2) {
     cycle_classic_language(window,*app);
    } else if(wparam==VK_TAB || wparam==VK_NEXT || wparam==VK_PRIOR) {
     app->settings_page=static_cast<std::uint8_t>(1u-app->settings_page);
     ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    } else if(wparam==VK_ESCAPE || wparam=='X' || wparam==kb.cancel_vk) {
     scard.close();
     bool ret_pause=false;
     (void)app->sp_runtime.nav_back(ret_pause);
     if(ret_pause)app->paused=true;
     if(app->extras.frontend_active() &&
        app->extras.frontend_shell().current_screen()==agy::FrontEndScreen::SettingsMenu) {
      (void)app->extras.handle_frontend_input(agy::NavInput::Cancel,app->classic_language);
     }
     ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    } else if(app->settings_page==1u) {
     if(wparam==VK_UP || wparam==VK_DOWN) {
      if(wparam==VK_UP && app->settings_gfx_cursor==0u) {
       app->settings_page=0u;
      } else {
       app->settings_gfx_cursor=static_cast<std::uint8_t>(
        (app->settings_gfx_cursor+(wparam==VK_UP ? 3u : 1u))%4u);
      }
      ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
     } else if(wparam==VK_LEFT || wparam==VK_RIGHT) {
      if(handle_win32_settings_gfx_action(window,*app,wparam==VK_LEFT ? -1 : 1)) {
       ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
      }
     } else if(wparam==VK_DELETE || wparam==VK_BACK) {
      if(handle_win32_settings_gfx_action(window,*app,2)) {
       ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
      }
     } else if(wparam==VK_RETURN || wparam=='Z' || wparam==VK_SPACE || wparam==kb.confirm_vk) {
      if(handle_win32_settings_gfx_action(window,*app,0)) {
       ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
      }
     }
    } else if(wparam==VK_BACK) {
     scard.close();
     bool ret_pause=false;
     (void)app->sp_runtime.nav_back(ret_pause);
     if(ret_pause)app->paused=true;
     if(app->extras.frontend_active() &&
        app->extras.frontend_shell().current_screen()==agy::FrontEndScreen::SettingsMenu) {
      (void)app->extras.handle_frontend_input(agy::NavInput::Cancel,app->classic_language);
     }
     ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    } else if(wparam==VK_UP || wparam==VK_DOWN) {
     if(wparam==VK_DOWN && scard.cursor()==ClassicSettingsOverlay::kRowCount-1u) {
      app->settings_page=1u;
      app->settings_gfx_cursor=0u;
     } else {
      scard.move_cursor(wparam==VK_UP ? -1 : 1);
     }
     ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    } else if(wparam==VK_LEFT || wparam==VK_RIGHT) {
     const auto before_lang=app->classic_language;
     if(scard.adjust_or_activate(wparam==VK_LEFT ? -1 : 1,app->extras,app->audio_mixer,app->classic_language)) {
      if(app->classic_language!=before_lang)SetWindowTextW(window,classic_window_title(*app).data());
      sync_win32_sp_settings(*app,true);
      ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
     }
    } else if(wparam==VK_RETURN || wparam=='Z' || wparam==VK_SPACE || wparam==kb.confirm_vk) {
     const auto row=scard.cursor();
     const auto before_lang=app->classic_language;
     if(scard.adjust_or_activate(0,app->extras,app->audio_mixer,app->classic_language)) {
      if(app->classic_language!=before_lang)SetWindowTextW(window,classic_window_title(*app).data());
      sync_win32_sp_settings(*app,true);
      app->sp_runtime.nav_apply_settings();
      if(row==7u)app->host_audio.play_test_chime_chiptune_fallback(app->audio_mixer);
      else ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
     }
    }
    InvalidateRect(window,nullptr,FALSE);
   }
   return 0;
  }
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback && app->extras.mod_browser().active()) {
   if(!repeated) {
    auto& mb=app->extras.mutable_mod_browser();
    const auto& kb=app->extras.custom_keybinds();
    if(wparam==VK_F2) {
     cycle_classic_language(window,*app);
     mb.scan(app->extras,app->mod_manager.mod_root(),app->classic_language);
    } else if(wparam==VK_ESCAPE || wparam==VK_BACK || wparam=='X' || wparam==kb.cancel_vk) {
     mb.close();
     bool ret_pause=false;
     (void)app->sp_runtime.nav_back(ret_pause);
     if(app->extras.frontend_active() &&
        app->extras.frontend_shell().current_screen()==agy::FrontEndScreen::ModManagerMenu) {
      (void)app->extras.handle_frontend_input(agy::NavInput::Cancel,app->classic_language);
     }
     ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    } else if(wparam==VK_UP || wparam==VK_DOWN) {
     mb.move_cursor(wparam==VK_UP ? -1 : 1);
     ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    } else if(wparam==VK_RETURN || wparam=='Z' || wparam==kb.confirm_vk) {
     if(const auto* sel=mb.selected_entry()) {
      if(activate_classic_mod_pack_from_browser(*app,sel->pack_dir))ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
      else ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
     }
    } else if(wparam==VK_DELETE || wparam=='C') {
     clear_classic_mod_pack_from_browser(*app);
     ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    }
    InvalidateRect(window,nullptr,FALSE);
   }
   return 0;
  }
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback && app->extras.frontend_active()) {
   if(!repeated) {
    const auto& kb=app->extras.custom_keybinds();
    const auto& shell=app->extras.frontend_shell();
    if(app->codex_open) {
     if(wparam==VK_OEM_4 || wparam==VK_LEFT) {
      app->extras.cycle_selected_campaign_stage(-1);
      ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
      InvalidateRect(window,nullptr,FALSE);
     } else if(wparam==VK_OEM_6 || wparam==VK_RIGHT) {
      app->extras.cycle_selected_campaign_stage(1);
      ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
      InvalidateRect(window,nullptr,FALSE);
     } else if(wparam=='D') {
      app->extras.cycle_difficulty(1);
      app->sp_runtime.set_difficulty(app->extras.difficulty().id);
      app->extras.notify_difficulty_cycled(app->classic_language);
      ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
      InvalidateRect(window,nullptr,FALSE);
     } else if(wparam==VK_TAB || wparam==VK_ESCAPE || wparam=='X' || wparam==kb.cancel_vk) {
      app->codex_open=false;
      ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
      InvalidateRect(window,nullptr,FALSE);
     }
     return 0;
    }
    if(wparam==VK_TAB &&
       (shell.current_screen()==agy::FrontEndScreen::TitleScreen ||
        shell.current_screen()==agy::FrontEndScreen::CampaignMenu)) {
     app->codex_open=true;
     ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
     InvalidateRect(window,nullptr,FALSE);
     return 0;
    }
    const bool stage_row=(shell.current_screen()==agy::FrontEndScreen::TitleScreen ||
     (shell.current_screen()==agy::FrontEndScreen::CampaignMenu && shell.focused_index()==0u));
    if(wparam==VK_OEM_4 || (stage_row && wparam==VK_LEFT)) {
     app->extras.cycle_selected_campaign_stage(-1);
     ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
     InvalidateRect(window,nullptr,FALSE);
     return 0;
    }
    if(wparam==VK_OEM_6 || (stage_row && wparam==VK_RIGHT)) {
     app->extras.cycle_selected_campaign_stage(1);
     ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
     InvalidateRect(window,nullptr,FALSE);
     return 0;
    }
    if(wparam=='D') {
     app->extras.cycle_difficulty(1);
     app->sp_runtime.set_difficulty(app->extras.difficulty().id);
     app->extras.notify_difficulty_cycled(app->classic_language);
     ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
     InvalidateRect(window,nullptr,FALSE);
     return 0;
    }
    std::optional<agy::NavInput> nav;
    if(wparam==VK_UP)nav=agy::NavInput::Up;
    else if(wparam==VK_DOWN)nav=agy::NavInput::Down;
    else if(wparam==VK_LEFT)nav=agy::NavInput::Left;
    else if(wparam==VK_RIGHT)nav=agy::NavInput::Right;
    else if(wparam==kb.confirm_vk || wparam=='Z' || wparam==VK_RETURN)nav=agy::NavInput::Confirm;
    else if(wparam==kb.cancel_vk || wparam=='X')nav=agy::NavInput::Cancel;
    if(nav) {
     const auto prev_screen=app->extras.frontend_shell().current_screen();
     const auto act=app->extras.handle_frontend_input(*nav,app->classic_language);
     const auto next_screen=app->extras.frontend_shell().current_screen();
     if(*nav==agy::NavInput::Confirm)ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
     else if(*nav==agy::NavInput::Cancel)ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
     else ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
     if(act.kind==agy::ShellActionKind::ExitApplication){DestroyWindow(window);return 0;}
     if(act.kind==agy::ShellActionKind::OpenPasswordEntry) {
      app->extras.close_frontend_shell();
      app->password_ui.active=true;
      app->password_ui.ignore_next_char=true;
     } else if(act.kind==agy::ShellActionKind::StartNewCampaign ||
               act.kind==agy::ShellActionKind::LaunchExhibitionMatch) {
      if(apply_classic_frontend_stage_selection(app->extras.selected_campaign_stage(),app->content,app->state)) {
       app->classic_stats=ClassicMatchStats{};
       refresh_classic_flow(*app,app->state);
       sync_bench_slots_from_state(*app,true);
       app->extras.push_highlight_frame(app->state);
       app->live_frame_index=0u;
       app->sp_runtime.on_match_started(app->state,app->classic_language);
       app->sp_runtime.nav_sync_match_play();
       if(act.kind==agy::ShellActionKind::StartNewCampaign) {
        app->extras.mutable_campaign_loop().open_pre_match_intro(
         app->extras.selected_campaign_stage(),app->extras.difficulty().id,app->extras.save_directory());
       }
      }
     } else if(act.kind==agy::ShellActionKind::ContinueCampaignSlot && app->extras.has_save_directory()) {
      app->checkpoint_message=app->extras.quick_load_slot(
       static_cast<std::size_t>(act.payload_index),app->state,app->identity,app->classic_language);
      load_win32_slot_cmsf(*app,static_cast<std::size_t>(act.payload_index));
      app->extras.clear_goal_log();
      refresh_classic_flow(*app,app->state);
      sync_bench_slots_from_state(*app,true);
      app->duel_cutin.sync_choreo_from_state(app->state,app->classic_language);
      if(!app->checkpoint_message.empty()) {
       app->extras.trigger_action_toast(ClassicEventToastKind::quick_saved,app->checkpoint_message);
       ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
      } else {
       ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
      }
     } else if(act.kind==agy::ShellActionKind::ToggleModPack ||
               (prev_screen!=agy::FrontEndScreen::ModManagerMenu &&
                next_screen==agy::FrontEndScreen::ModManagerMenu)) {
      app->sp_runtime.nav_enter_mods(false);
      app->extras.mutable_mod_browser().open(app->extras,app->mod_manager.mod_root(),app->classic_language);
     } else if(prev_screen!=agy::FrontEndScreen::SettingsMenu &&
               next_screen==agy::FrontEndScreen::SettingsMenu) {
      app->sp_runtime.nav_enter_settings(false);
      open_win32_settings_card(*app);
     }
     InvalidateRect(window,nullptr,FALSE);
    }
   }
   return 0;
  }
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback &&
     app->extras.campaign_loop().intro_active()) {
   if(!repeated) {
    const auto& kb=app->extras.custom_keybinds();
    if(wparam==VK_F2) {
     cycle_classic_language(window,*app);
    } else if(wparam=='D') {
     app->extras.cycle_difficulty(1);
     app->sp_runtime.set_difficulty(app->extras.difficulty().id);
     app->extras.mutable_campaign_loop().mutable_progress().difficulty_id=app->extras.difficulty().id;
     (void)app->extras.save_campaign_progress_if_configured();
     app->extras.notify_difficulty_cycled(app->classic_language);
     ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    } else if(wparam==VK_RETURN || wparam=='Z' || wparam==kb.confirm_vk) {
     app->extras.mutable_campaign_loop().dismiss_intro_start_match();
     (void)app->story.begin_campaign_stage(resolve_win32_story_stage1(*app),true);
     app->paused=false;
     app->clear_buttons();
     app->classic_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
     ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
     ClassicAudioEventRouter::play_whistle_kickoff(app->audio_mixer,&app->host_audio);
    } else if(wparam==VK_ESCAPE || wparam=='X' || wparam==kb.cancel_vk) {
     app->extras.mutable_campaign_loop().close_intro();
     ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    }
    InvalidateRect(window,nullptr,FALSE);
   }
   return 0;
  }
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback &&
     !app->password_ui.active && is_classic_result_overlay_active(*app,app->state) && !repeated) {
   const auto& kb=app->extras.custom_keybinds();
   if(wparam==VK_RETURN || wparam=='Z' || wparam=='N' || wparam==kb.confirm_vk) {
    const auto pm=app->extras.step_post_match_result_flow(
        app->state,app->content,app->original_password_content,
        app->extras.difficulty().id,app->extras.save_directory(),app->classic_flow.result_route,app->audio_mixer);
    if(pm.advanced_to_next_stage) {
     app->classic_stats=ClassicMatchStats{};
     app->classic_flow=ClassicMatchFlowState{};
     refresh_classic_flow(*app,app->state);
     sync_bench_slots_from_state(*app,true);
     app->extras.push_highlight_frame(app->state);
     app->live_frame_index=0u;
     app->sp_runtime.on_match_started(app->state,app->classic_language);
     app->clear_buttons();
     InvalidateRect(window,nullptr,FALSE);
     return 0;
    }
    if(pm.handled) {
     app->clear_buttons();
     InvalidateRect(window,nullptr,FALSE);
     return 0;
    }
   } else if((wparam=='X' || wparam==VK_BACK || wparam==VK_ESCAPE || wparam==kb.cancel_vk) &&
             app->extras.post_match_flow_step()==ClassicPostMatchFlowStep::xp_levelup) {
    app->extras.reset_post_match_flow_step();
    ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   }
  }
  if(wparam==VK_F5 && !app->recording && !repeated && !app->practice && !app->practice_setup && !app->playback &&
     !app->classic_playback && app->extras.has_save_directory()) {
   ClassicCampaignState camp{};
   if(app->classic_continue_state)camp=app->classic_continue_state->campaign;
   else if(app->classic_flow.original.stage<34u)camp.current_stage=app->classic_flow.original.stage;
   app->checkpoint_message=app->extras.quick_save_slot(0u,app->state,app->identity,camp,app->classic_language);
   save_win32_slot_cmsf(*app,0u);
   app->extras.notify_quick_saved(0u,app->classic_language);
   ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(wparam==VK_F5 && app->recording && !repeated) {
   app->paused=true;
   app->clear_buttons();
   const auto name="checkpoint-"+std::to_string(app->state.last_sequence)+".cmjmatch";
   try {
    app->recording->save(name,app->state);
    if(app->story.story_flow().current_stage()!=0u) {
     (void)app->story.save_story_flow_snapshot_file(win32_cmsf_sidecar(name));
    }
    const auto text=classic_pause_text(app->classic_language);
    const auto filename=is_classic_rtl(app->classic_language) ? L"\u200e"+widen(name)+L"\u200e" : widen(name);
    app->checkpoint_message=std::wstring(text.checkpoint_saved)+L" "+filename+L"\n"+std::wstring(text.resume_help);
    ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
   } catch(const std::exception& error) {
    app->checkpoint_message=widen(error.what());
    ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   }
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(app->playback || app->classic_playback) {
   const auto control=playback_control(wparam);
   if(control && !(repeated && *control==PlaybackControl::toggle)) {
    if(app->classic_playback) {
     try {app->classic_playback->control(*control);app->problem.clear();}
     catch(const std::exception& error){app->classic_playback->pause();app->problem=widen(error.what());}
     refresh_classic_flow(*app,app->classic_playback->state());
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
  if(!app->practice && wparam==app->extras.custom_keybinds().password_vk && !repeated) {
   app->password_ui.prior_paused=app->paused;
   app->password_ui.active=true;
   app->password_ui.ignore_next_char=true;
   app->password_ui.error.clear();
   app->password_ui.info.clear();
   app->paused=true;
   app->clear_buttons();
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(((app->practice && wparam==VK_SPACE) || (!app->practice && wparam==app->extras.custom_keybinds().pause_vk)) && !repeated) {
   toggle_pause(window,*app);
   return 0;
  }
  if(!app->paused && is_classic_tactics_active(*app)) {
   if(!repeated || wparam==VK_UP || wparam==VK_DOWN || wparam==VK_LEFT || wparam==VK_RIGHT) {
    const auto& kb=app->extras.custom_keybinds();
    WPARAM mapped=wparam;
    if(wparam==kb.confirm_vk)mapped='Z';
    else if(wparam==kb.cancel_vk)mapped='X';
    if((mapped=='Z' || mapped==VK_RETURN) && app->tactics_ui.mode!=ClassicTacticsSubMode::bench_reserve)
     ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
    else if(mapped=='X' || mapped==VK_BACK)ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    else ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    handle_classic_tactics_key(window,*app,mapped);
   }
   return 0;
  }
  if(app->paused && !app->practice && !app->practice_setup && !app->playback && !app->classic_playback &&
     !app->story.active() && !app->password_ui.active && !app->extras.frontend_active() &&
     !app->extras.mod_browser().active() && !app->extras.save_browser().active() &&
     !app->extras.keybind_help().active() && !app->extras.stats_drawer().active() &&
     !app->extras.settings_card().active() && !app->extras.campaign_loop().intro_active() &&
     app->problem.empty() && !repeated) {
   const auto& kb=app->extras.custom_keybinds();
   if(wparam==VK_UP) {
    app->pause_menu_cursor=static_cast<std::uint8_t>((app->pause_menu_cursor+4u)%6u);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   } else if(wparam==VK_DOWN) {
    app->pause_menu_cursor=static_cast<std::uint8_t>((app->pause_menu_cursor+2u)%6u);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   } else if(wparam==VK_LEFT || wparam==VK_RIGHT) {
    app->pause_menu_cursor=static_cast<std::uint8_t>(app->pause_menu_cursor^1u);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   } else if(wparam==VK_TAB) {
    app->pause_menu_cursor=static_cast<std::uint8_t>((app->pause_menu_cursor+1u)%6u);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   } else if(wparam==kb.confirm_vk || wparam=='Z' || wparam==VK_RETURN) {
    switch(static_cast<ClassicPauseMenuActionId>(app->pause_menu_cursor)) {
    case ClassicPauseMenuActionId::resume:
     ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
     toggle_pause(window,*app);
     return 0;
    case ClassicPauseMenuActionId::tactics_subs:
     app->tactics_overlay=true;
     app->tactics_ui.mode=ClassicTacticsSubMode::menu;
     sync_bench_slots_from_state(*app,false);
     app->paused=false;app->extras.set_focus_loss_paused(false);app->clear_buttons();
     app->classic_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
     break;
    case ClassicPauseMenuActionId::save_load:
     app->extras.mutable_keybind_help().close();
     app->extras.mutable_stats_drawer().close();
     app->extras.mutable_settings_card().close();
     app->extras.mutable_save_browser().open(app->extras,app->identity,app->classic_language);
     break;
    case ClassicPauseMenuActionId::settings_audio:
     app->extras.mutable_save_browser().close();
     app->extras.mutable_keybind_help().close();
     app->extras.mutable_stats_drawer().close();
     app->sp_runtime.nav_enter_settings(true);
     open_win32_settings_card(*app);
     break;
    case ClassicPauseMenuActionId::controls_help:
     app->extras.mutable_save_browser().close();
     app->extras.mutable_stats_drawer().close();
     app->extras.mutable_settings_card().close();
     app->extras.mutable_keybind_help().open();
     break;
    case ClassicPauseMenuActionId::return_title:
     app->extras.return_to_frontend_title(
      app->paused,app->preview_pause_menu,app->classic_language);
     app->clear_buttons();
     break;
    }
    ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   }
  }
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback &&
     !app->password_ui.active && !app->extras.replay_theater().active() &&
     !app->extras.save_browser().active() && !app->extras.mod_browser().active() &&
     !app->extras.settings_card().active() && !app->extras.keybind_help().active() &&
     !app->extras.stats_drawer().active() && !repeated) {
   const auto& kb=app->extras.custom_keybinds();
   const bool is_sp_hotkey_safe=
    (wparam!=kb.confirm_vk && wparam!=kb.cancel_vk && wparam!=kb.tactics_vk &&
     wparam!=kb.password_vk && wparam!=kb.pause_vk && wparam!=kb.speed_tab_vk);
   if(is_sp_hotkey_safe && wparam=='L') {
    app->sp_runtime.toggle_level_panel();
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   }
   if(is_sp_hotkey_safe && wparam=='K') {
    if((GetKeyState(VK_SHIFT)&0x8000)!=0) {
     if(app->sp_runtime.skip_current_tutorial_lesson())
      ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
    } else {
     app->sp_runtime.toggle_tutorial();
     if(app->sp_runtime.tutorial_enabled())ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
     else ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    }
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   }
   if(is_sp_hotkey_safe && wparam=='U') {
    app->sp_runtime.toggle_achievements_gallery();
    if(app->sp_runtime.achievements_gallery_active())ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
    else ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    InvalidateRect(window,nullptr,FALSE);
    return 0;
   }
   if(is_sp_hotkey_safe && wparam=='H') {
    std::uint32_t target_frame=0u;
    if(app->extras.open_replay_theater(app->state,app->classic_language)) {
     if(app->sp_runtime.trigger_or_cycle_highlights(
         app->extras.replay_theater().total_frames(),app->classic_language,target_frame)) {
      (void)app->extras.mutable_replay_theater().seek_frame(target_frame);
     }
     app->clear_buttons();
     sync_win32_choreo_replay_theater(*app);
     ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
     InvalidateRect(window,nullptr,FALSE);
     return 0;
    }
   }
  }
  if(!app->paused && (!repeated || !app->practice)) {
   if(app->practice) {
    app->practice_input.key(key_mask(wparam),true);
    if(app->practice->match.local_versus())app->practice_input.key(away_key_mask(wparam),true,true);
   } else {
    if(!app->practice_setup && !app->playback && !app->classic_playback &&
       !app->story.active() && !app->password_ui.active && !app->extras.frontend_active() &&
       !app->extras.mod_browser().active() && !app->extras.save_browser().active() &&
       !app->extras.keybind_help().active() && !app->extras.stats_drawer().active() &&
       !app->extras.settings_card().active() && !app->extras.campaign_loop().intro_active() &&
       app->ct2_beat.active && !repeated) {
     const auto& kb=app->extras.custom_keybinds();
     if(wparam==kb.confirm_vk || wparam=='Z' || wparam==VK_RETURN ||
        wparam==kb.cancel_vk || wparam=='X') {
      app->ct2_beat.skip_requested=true;
      InvalidateRect(window,nullptr,FALSE);
     }
    }
    if(!app->practice_setup && !app->playback && !app->classic_playback &&
       !app->story.active() && !app->password_ui.active && !app->extras.frontend_active() &&
       !app->extras.mod_browser().active() && !app->extras.save_browser().active() &&
       !app->extras.keybind_help().active() && !app->extras.stats_drawer().active() &&
       !app->extras.settings_card().active() && !app->extras.campaign_loop().intro_active() &&
       app->duel_cutin.active() && !repeated) {
     const auto& kb=app->extras.custom_keybinds();
     if(wparam==kb.speed_tab_vk || wparam==VK_TAB) {
      app->duel_cutin.cycle_speed_mode();
      InvalidateRect(window,nullptr,FALSE);
      return 0;
     }
     if(wparam==kb.confirm_vk || wparam=='Z' || wparam==VK_RETURN) {
      (void)app->duel_cutin.skip_beat(
       &app->audio_mixer,&app->host_audio,&app->foundation,app->extras.render_check_active());
      InvalidateRect(window,nullptr,FALSE);
      if(!classic_duel_cutin_has_interactive_menu(app->state.session))return 0;
     } else if(wparam==kb.cancel_vk || wparam=='X') {
      (void)app->duel_cutin.skip_all();
      InvalidateRect(window,nullptr,FALSE);
      if(!classic_duel_cutin_has_interactive_menu(app->state.session))return 0;
     }
    }
    classic_key_update(*app,static_cast<std::uint16_t>(wparam),true);
   }
  }
  return 0;
 }
 case WM_SYSKEYDOWN:{
  const auto repeated=(lparam&(1LL<<30))!=0;
  if(wparam==VK_F1 && !repeated && !app->practice && !app->practice_setup && !app->playback && !app->classic_playback) {
   app->extras.mutable_save_browser().close();
   app->extras.mutable_stats_drawer().close();
   app->extras.mutable_settings_card().close();
   if(auto live=app->extras.close_replay_theater()) {
    app->state=*live;
    refresh_classic_flow(*app,app->state);
    sync_win32_choreo_replay_theater(*app);
   }
   app->extras.mutable_keybind_help().toggle();
   app->clear_buttons();
   if(app->extras.keybind_help().active())ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
   else ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(wparam==VK_F12 && !repeated && !app->practice && !app->practice_setup && !app->playback && !app->classic_playback) {
   app->extras.mutable_save_browser().close();
   app->extras.mutable_keybind_help().close();
   app->extras.mutable_settings_card().close();
   if(auto live=app->extras.close_replay_theater()) {
    app->state=*live;
    refresh_classic_flow(*app,app->state);
    sync_win32_choreo_replay_theater(*app);
   }
   app->extras.mutable_stats_drawer().toggle();
   app->clear_buttons();
   if(app->extras.stats_drawer().active())ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
   else ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(wparam==VK_F11 && !repeated && !app->practice && !app->practice_setup && !app->playback && !app->classic_playback) {
   app->extras.mutable_save_browser().close();
   app->extras.mutable_keybind_help().close();
   app->extras.mutable_stats_drawer().close();
   app->extras.mutable_settings_card().close();
   if(auto live=app->extras.toggle_replay_theater(app->state,app->classic_language)) {
    app->state=*live;
    app->sp_runtime.stop_highlight_playback();
    refresh_classic_flow(*app,app->state);
    sync_win32_choreo_replay_theater(*app);
    ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   } else {
    app->clear_buttons();
    sync_win32_choreo_replay_theater(*app);
    ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
   }
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback &&
     app->sp_runtime.achievements_gallery_active()) {
   if(!repeated) {
    const auto& kb=app->extras.custom_keybinds();
    if(wparam==VK_F2) {
     cycle_classic_language(window,*app);
    } else if(wparam==VK_UP || wparam==VK_DOWN || wparam==VK_PRIOR || wparam==VK_NEXT) {
     app->sp_runtime.scroll_achievements_gallery((wparam==VK_UP || wparam==VK_PRIOR) ? -1 : 1);
     ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    } else if(wparam==VK_ESCAPE || wparam==VK_BACK || wparam=='X' || wparam=='U' ||
              wparam==VK_RETURN || wparam==kb.cancel_vk) {
     app->sp_runtime.close_achievements_gallery();
     ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    }
    InvalidateRect(window,nullptr,FALSE);
   }
   return 0;
  }
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback && app->extras.stats_drawer().active()) {
   if(wparam==VK_F2 && !repeated) {
    cycle_classic_language(window,*app);
   } else if(wparam==VK_ESCAPE && !repeated) {
    app->extras.mutable_stats_drawer().close();
    ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   }
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback && app->extras.keybind_help().active()) {
   auto& help=app->extras.mutable_keybind_help();
   if(wparam==VK_F2 && !repeated) {
    cycle_classic_language(window,*app);
    InvalidateRect(window,nullptr,FALSE);
   } else if(wparam==VK_ESCAPE && !repeated) {
    if(help.listening())help.cancel_listening();
    else help.close();
    ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
    InvalidateRect(window,nullptr,FALSE);
   }
   return 0;
  }
  if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback && app->extras.replay_theater().active()) {
   auto& rt=app->extras.mutable_replay_theater();
   if(wparam==VK_F2 && !repeated) {
    cycle_classic_language(window,*app);
   } else if(wparam==VK_ESCAPE && !repeated) {
    if(auto live=app->extras.close_replay_theater()) {
     app->state=*live;
     app->sp_runtime.stop_highlight_playback();
     refresh_classic_flow(*app,app->state);
     sync_win32_choreo_replay_theater(*app);
    }
    ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   } else if((wparam==VK_SPACE || wparam=='Z' || wparam==VK_RETURN) && !repeated) {
    rt.toggle_play();
    if(rt.is_playing())ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
    else ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   } else if(wparam==VK_LEFT || wparam==VK_OEM_4 || wparam==VK_OEM_COMMA) {
    rt.step_frame(-1);
    sync_win32_choreo_replay_theater(*app);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   } else if(wparam==VK_RIGHT || wparam==VK_OEM_6 || wparam==VK_OEM_PERIOD) {
    rt.step_frame(1);
    sync_win32_choreo_replay_theater(*app);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   } else if((wparam==VK_PRIOR || wparam==VK_UP) && !repeated) {
    rt.jump_bookmark_or_page(-1);
    sync_win32_choreo_replay_theater(*app);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   } else if((wparam==VK_NEXT || wparam==VK_DOWN) && !repeated) {
    rt.jump_bookmark_or_page(1);
    sync_win32_choreo_replay_theater(*app);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   } else if((wparam=='J' || wparam=='K') && !repeated) {
    const int gdir=(wparam=='J') ? -1 : 1;
    const bool jumped=rt.jump_goal_bookmark(gdir,app->classic_language);
    sync_win32_choreo_replay_theater(*app);
    app->extras.notify_replay_goal_jump(jumped,rt.goal_bookmark_count(),app->classic_language);
    if(jumped)ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
    else ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   } else if((wparam==VK_TAB || wparam=='R') && !repeated) {
    rt.cycle_speed();
    app->extras.notify_replay_speed_changed(rt.speed_label(app->classic_language),app->classic_language);
    ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   } else if(wparam=='G' && !repeated) {
    app->extras.mutable_audio_settings().auto_replay_on_goal=
     !app->extras.audio_settings().auto_replay_on_goal;
    (void)app->extras.save_audio_settings_if_configured();
    app->extras.notify_auto_replay_toggled(
     app->extras.audio_settings().auto_replay_on_goal,app->classic_language);
    ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
   } else if((wparam=='E' || wparam=='S') && !repeated) {
    if(rt.export_clip(app->extras,app->identity,app->classic_language))ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
    else ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   }
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(wparam==VK_F10 && !repeated && (GetKeyState(VK_SHIFT)&0x8000)!=0 &&
     !app->practice && !app->practice_setup && !app->playback && !app->classic_playback) {
   app->perf_hud_visible=!app->perf_hud_visible;
   ClassicAudioEventRouter::play_menu_cursor(app->audio_mixer,&app->host_audio);
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  if(wparam==VK_F10 && !repeated && !app->practice && !app->practice_setup && !app->playback && !app->classic_playback) {
   app->extras.mutable_keybind_help().close();
   app->extras.mutable_stats_drawer().close();
   app->extras.mutable_settings_card().close();
   if(auto live=app->extras.close_replay_theater()) {
    app->state=*live;
    refresh_classic_flow(*app,app->state);
    sync_win32_choreo_replay_theater(*app);
   }
   app->extras.mutable_save_browser().toggle(app->extras,app->identity,app->classic_language);
   if(app->extras.save_browser().active()) {
    app->clear_buttons();
    ClassicAudioEventRouter::play_menu_confirm(app->audio_mixer,&app->host_audio);
   } else {
    ClassicAudioEventRouter::play_menu_cancel(app->audio_mixer,&app->host_audio);
   }
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  return DefWindowProcW(window,message,wparam,lparam);
 }
 case WM_KEYUP:
  if(app->practice) {
   app->practice_input.key(key_mask(wparam),false);
   app->practice_input.key(away_key_mask(wparam),false,true);
  } else {
   classic_key_update(*app,static_cast<std::uint16_t>(wparam),false);
  }
  return 0;
 case WM_TIMER:{
  if(app->mod_banner_ticks>0u) {
   --app->mod_banner_ticks;
   if(app->mod_banner_ticks==0u)app->mod_hook_banner.reset();
   InvalidateRect(window,nullptr,FALSE);
  }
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
  } else if(!app->playback && !app->classic_playback) {
   const bool focused=GetFocus()==window;
   if(poll_classic_xinput(window,*app,focused) && focused)toggle_pause(window,*app);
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
    const auto p_lang=app->practice_language==PracticeLanguage::arabic ? ClassicLanguage::arabic
     : (app->practice_language==PracticeLanguage::japanese ? ClassicLanguage::japanese : ClassicLanguage::english);
    app->problem=std::wstring(classic_pick(p_lang,L"Stopped: ",L"\u062A\u0648\u0642\u0641: ",L"\u505C\u6B62: "))+widen(error.what());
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
     refresh_classic_flow(*app,app->classic_playback->state());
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
  struct FoundationTimerScope {
   ClassicHostFoundationRuntime* rt=nullptr;
   App* app_ptr=nullptr;
   bool active=false;
   explicit FoundationTimerScope(ClassicHostFoundationRuntime* r,App* a,bool enable) noexcept
    : rt(r),app_ptr(a),active(enable && r!=nullptr && r->is_initialized()) {
    if(active)rt->begin_frame();
   }
   ~FoundationTimerScope() {
    if(active) {
     if(app_ptr->pending_render_us>0u) {
      rt->record_render_us(app_ptr->pending_render_us);
      app_ptr->pending_render_us=0u;
     }
     const auto now=std::chrono::steady_clock::now();
     double measured_fps=60.0;
     if(app_ptr->last_foundation_frame_ts.time_since_epoch().count()>0) {
      const auto dt_us=std::chrono::duration_cast<std::chrono::microseconds>(
       now-app_ptr->last_foundation_frame_ts).count();
      if(dt_us>0)measured_fps=std::clamp(1000000.0/static_cast<double>(dt_us),1.0,240.0);
     }
     app_ptr->last_foundation_frame_ts=now;
     rt->end_frame(measured_fps);
    }
   }
  };
  FoundationTimerScope foundation_scope(
   &app->foundation,app,!app->practice && !app->practice_setup && !app->playback && !app->classic_playback);
  bool foundation_ticked=false;
  if(foundation_scope.active) {
   const bool rebirth_fx=app->extras.difficulty().id!=agy::DifficultyProfileId::original;
   app->foundation.set_original_rules_locked(!rebirth_fx);
   foundation_ticked=app->foundation.poll_supervisory()>0u;
   {
    const auto hr=app->foundation.poll_hot_reload_steady(false);
    if(hr.ok && hr.reloaded) {
     if(app->sprite_pack_path) {
      (void)reload_classic_win32_sprite_pack(*app);
     }
     foundation_ticked=true;
    }
   }
   if(foundation_ticked) {
    clamp_classic_foundation_fx_transforms_to_pitch(app->foundation,app->state,rebirth_fx);
   }
   if(app->paused && rebirth_fx && classic_foundation_has_active_fx(app->foundation)) {
    app->foundation.ecs().step_presentation(1.0f/60.0f);
    foundation_ticked=true;
   }
   if(foundation_ticked && app->paused) {
    InvalidateRect(window,nullptr,FALSE);
   }
  }
  if(app->paused && !app->practice && !app->practice_setup && !app->playback && !app->classic_playback &&
     app->extras.replay_theater().active() && app->extras.replay_theater().is_playing() && !app->manual_classic_ticks) {
   const auto paced=app->classic_timing.advance(ClassicNmiFrameAccumulator::Clock::now());
   if(paced.nmi_frames>0u) {
    const auto prev_frame=app->extras.replay_theater().current_frame();
    const bool prev_playing=app->extras.replay_theater().is_playing();
    for(unsigned f=0;f<paced.nmi_frames;++f)
     app->extras.mutable_replay_theater().advance_tick();
    sync_win32_choreo_replay_theater(*app);
    if(app->extras.replay_theater().current_frame()!=prev_frame ||
       app->extras.replay_theater().is_playing()!=prev_playing) {
     InvalidateRect(window,nullptr,FALSE);
    }
   }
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
    } else {
     if(app->manual_classic_ticks) {
      if(app->story.active()) {
       if(!app->paused) {
        const auto prev_len=app->story.current_box_view(app->classic_language).body_with_indicator.size();
        app->story.tick(&app->audio_mixer);
        if(app->story.active() && app->story.current_box_view(app->classic_language).body_with_indicator.size()>prev_len)
         app->host_audio.notify_story_voice_dub(app->audio_mixer,false);
       }
      }
      else if(app->extras.replay_theater().active()){app->extras.mutable_replay_theater().advance_tick();sync_win32_choreo_replay_theater(*app);}
      else if(!app->extras.frontend_active() && !app->extras.save_browser().active() &&
              !app->extras.keybind_help().active() && !app->extras.stats_drawer().active() &&
              !app->extras.settings_card().active() && !app->extras.mod_browser().active() &&
              !app->extras.campaign_loop().intro_active()) {
       if(app->story.current_screen_fx().flash_active() || app->story.current_screen_fx().shake_active())
        app->story.tick(&app->audio_mixer);
       advance_classic(*app);
      }
     } else {
      const auto paced=app->classic_timing.advance(ClassicNmiFrameAccumulator::Clock::now());
      if(app->online_runtime && app->online_runtime->active() && paced.logic_steps>0u) {
       app->online_runtime->pump(app->classic_combined_held,0u);
       foundation_ticked=true;
      }
      const bool rebirth_fx=app->extras.difficulty().id!=agy::DifficultyProfileId::original;
      if(paced.nmi_frames>0u && rebirth_fx && classic_foundation_has_active_fx(app->foundation)) {
       app->foundation.ecs().step_presentation(static_cast<float>(paced.nmi_frames)/60.0f);
       foundation_ticked=true;
      }
      const bool was_rewinding=app->extras.is_rewinding();
      const bool was_theater=app->extras.replay_theater().active();
      const bool was_story_active=app->story.active();
      const auto fx_before=app->story.current_screen_fx();
      const bool had_fx=fx_before.flash_active() || fx_before.shake_active();
      const bool was_goal_fx=app->extras.goal_fx().active();
      const bool was_toast_fx=app->extras.event_toast_active();
      bool cutin_ticked=false;
      if(!app->paused && !app->classic_playback && !app->playback &&
         app->duel_cutin.active() && paced.nmi_frames>0u) {
       for(unsigned f=0;f<paced.nmi_frames;++f) {
        if(app->duel_cutin.tick(
         &app->audio_mixer,&app->host_audio,&app->foundation,app->extras.render_check_active()))cutin_ticked=true;
       }
      }
      if(was_goal_fx && paced.nmi_frames>0u) {
       for(unsigned f=0;f<paced.nmi_frames;++f)app->extras.goal_fx().tick();
      }
      if(was_toast_fx && paced.nmi_frames>0u) {
       for(unsigned f=0;f<paced.nmi_frames;++f)app->extras.tick_event_toast();
      }
      if(paced.nmi_frames>0u) {
       for(unsigned f=0;f<paced.nmi_frames;++f)app->sp_runtime.tick_toasts();
      }
      bool ct2_beat_ticked=false;
      if(!app->paused && paced.nmi_frames>0u) {
       if(!app->recording && !app->extras.render_check_active() && app->ct2_cinematic_enabled) {
        app->sprite_anim_tick=static_cast<std::uint8_t>(app->sprite_anim_tick+paced.nmi_frames);
        ct2_beat_ticked=true;
       }
       if(!app->recording && app->ct2_cinematic_enabled &&
          is_placeholder_presentation_pending(app->state.session)) {
        const ClassicCt2SceneKind cur_scene=resolve_classic_ct2_scene(
         app->state,app->ct2_preview_scene,app->ct2_cinematic_enabled,app->story.active());
        if(!app->ct2_beat.active ||
           app->ct2_beat.phase!=app->state.session.phase ||
           app->ct2_beat.sequence!=app->state.last_sequence) {
         app->ct2_beat.active=true;
         app->ct2_beat.phase=app->state.session.phase;
         app->ct2_beat.sequence=app->state.last_sequence;
         app->ct2_beat.frames_elapsed=0u;
         app->ct2_beat.target_frames=classic_ct2_beat_duration_frames(cur_scene);
         app->ct2_beat.skip_requested=false;
        } else {
         app->ct2_beat.frames_elapsed=static_cast<std::uint8_t>(std::min<unsigned>(
          255u,static_cast<unsigned>(app->ct2_beat.frames_elapsed)+paced.nmi_frames));
        }
        ct2_beat_ticked=true;
       } else if(!is_placeholder_presentation_pending(app->state.session)) {
        app->ct2_beat.reset();
       }
      }
      if(was_theater) {
       for(unsigned f=0;f<paced.nmi_frames;++f)
        app->extras.mutable_replay_theater().advance_tick();
       sync_win32_choreo_replay_theater(*app);
      } else if(was_rewinding) {
       for(unsigned step=0;step<paced.logic_steps;++step) {
        bool fin=false;
        if(const auto* rstate=app->extras.step_instant_replay(fin)) {
         app->state=*rstate;
         if(fin) {
          if(auto live=app->extras.stop_instant_replay())app->state=*live;
          break;
         }
        }
       }
      } else if(!app->paused && was_story_active) {
       const auto prev_len=app->story.current_box_view(app->classic_language).body_with_indicator.size();
       for(unsigned f=0;f<paced.nmi_frames && app->story.active();++f)
        app->story.tick(&app->audio_mixer);
       if(app->story.active() && app->story.current_box_view(app->classic_language).body_with_indicator.size()>prev_len)
        app->host_audio.notify_story_voice_dub(app->audio_mixer,false);
      } else if(!app->extras.frontend_active() && !app->extras.save_browser().active() &&
                !app->extras.keybind_help().active() && !app->extras.stats_drawer().active() &&
                !app->extras.settings_card().active() && !app->extras.mod_browser().active() &&
                !app->extras.campaign_loop().intro_active()) {
       if(had_fx) {
        for(unsigned f=0;f<paced.nmi_frames;++f)
         app->story.tick(&app->audio_mixer);
       }
       for(unsigned step=0;step<paced.logic_steps;++step) {
        advance_classic(*app);
        if(app->story.active())break;
       }
      }
      {
       const auto audio_start=std::chrono::steady_clock::now();
       sync_classic_win32_audio(*app,app->last_pass);
       app->wave_out.pump(app->audio_mixer,&app->host_audio);
       const auto audio_us=std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now()-audio_start).count();
       if(audio_us>0 && app->foundation.is_initialized()) {
        app->foundation.record_audio_us(static_cast<std::uint64_t>(audio_us));
       }
      }
      if(!paced.logic_steps && !cutin_ticked && !foundation_ticked && !ct2_beat_ticked && !((was_story_active || had_fx || was_theater || was_goal_fx || (was_toast_fx && !app->extras.event_toast_active())) && paced.nmi_frames>0u))return 0;
     }
    }
   } catch(const std::exception& error){app->paused=true;app->clear_buttons();app->problem=std::wstring(classic_pick(app->classic_language,L"Stopped: ",L"\u062A\u0648\u0642\u0641: ",L"\u505C\u6B62: "))+widen(error.what());}
   InvalidateRect(window,nullptr,FALSE);
  }
  return 0;
 }
 case WM_ERASEBKGND:return 1;
 case WM_PAINT:{
  const bool pending=!app->practice && !app->practice_setup && !app->classic_playback && !app->playback && !app->paused &&
                     IsWindowVisible(window) && !IsIconic(window) && is_placeholder_presentation_pending(app->state.session);
  const auto update=pending ? CreateRectRgn(0,0,0,0) : nullptr;
  const auto update_kind=update ? GetUpdateRgn(window,update,FALSE) : ERROR;
  PAINTSTRUCT paint{};const auto screen=BeginPaint(window,&paint);RECT client{};GetClientRect(window,&client);
  const int w=client.right,h=client.bottom;if(w>0 && h>0){
   const auto paint_start=std::chrono::steady_clock::now();
   const auto memory=app->backbuffer_cache.ensure_backbuffer(screen,w,h);
   if(memory) {
    fill(memory,0,0,w,h,RGB(0,0,0));
    const auto frame=match_display_size(*app);
    const auto scale=std::min(static_cast<double>(w)/frame.width,static_cast<double>(h)/frame.height);
    const int view_w=std::max(1,static_cast<int>(width*scale)),view_h=std::max(1,static_cast<int>(height*scale));
    const auto fx=app->story.current_screen_fx();
    const auto cfx=app->duel_cutin.current_screen_fx();
    const auto fframe=compute_classic_foundation_camera_framing(
     app->foundation,app->extras.render_check_active());
    const int sx=fx.shake_active() ? fx.shake_offset_x : (cfx.shake_active() ? cfx.shake_offset_x : fframe.offset_x);
    const int sy=fx.shake_active() ? fx.shake_offset_y : (cfx.shake_active() ? cfx.shake_offset_y : fframe.offset_y);
    const auto flash_a=std::max(fx.flash_alpha,cfx.flash_alpha);
    const int org_x=(w-view_w)/2+sx;
    const int org_y=(h-view_h)/2+sy;
    SetMapMode(memory,MM_ANISOTROPIC);SetWindowExtEx(memory,width,height,nullptr);SetViewportExtEx(memory,view_w,view_h,nullptr);SetViewportOrgEx(memory,org_x,org_y,nullptr);
    const bool ct2_fx_suppress=app->ct2_cinematic_enabled || app->ct2_preview_scene!=ClassicCt2SceneKind::none;
    const bool apply_fx=!ct2_fx_suppress && !app->practice && !app->practice_setup && !app->playback && app->foundation.is_initialized() &&
       app->backbuffer_cache.back_bits &&
       (classic_foundation_has_active_fx(app->foundation) ||
        app->foundation.active_backend_kind()!=RenderBackendKind::software_reference);
    if(apply_fx) {
     render_layers(memory,*app,ClassicWin32RenderLayer::world_only);
     SetMapMode(memory,MM_TEXT);SetViewportOrgEx(memory,0,0,nullptr);
     GdiFlush();
     const int pleft=pitch_x+(is_classic_rtl(app->classic_language) ? rtl_pitch_shift : 0);
     auto fx_surface=ClassicRgbaSurface::wrap_external(
      app->backbuffer_cache.back_bits,w,h,w*4,ClassicPixelFormat::bgra8888);
     const double sc_x=static_cast<double>(view_w)/static_cast<double>(width);
     const double sc_y=static_cast<double>(view_h)/static_cast<double>(height);
     const auto vp=classic_foundation_viewport(pleft,org_x,org_y,sc_x,sc_y,fframe);
     const ClassicCutInRect pitch_clip{
      org_x+static_cast<int>(std::lround(static_cast<double>(pleft)*sc_x)),
      org_y+static_cast<int>(std::lround(static_cast<double>(pitch_y)*sc_y)),
      std::max(1,static_cast<int>(std::lround(static_cast<double>(pitch_w)*sc_x))),
      std::max(1,static_cast<int>(std::lround(static_cast<double>(pitch_h)*sc_y)))};
     (void)render_classic_fx_clipped_to_pitch(
      app->foundation,fx_surface,vp,builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel),pitch_clip);
     SetMapMode(memory,MM_ANISOTROPIC);SetWindowExtEx(memory,width,height,nullptr);
     SetViewportExtEx(memory,view_w,view_h,nullptr);SetViewportOrgEx(memory,org_x,org_y,nullptr);
     render_layers(memory,*app,ClassicWin32RenderLayer::ui_and_modals_only);
    } else {
     render_layers(memory,*app,ClassicWin32RenderLayer::all);
    }
    POINT banner_pixels[2]{};
    bool have_banner=false;
    if(update_kind!=ERROR && update_kind!=NULLREGION) {
     const auto banner=classic_placeholder_banner(app->classic_language);
     banner_pixels[0]={banner.left,banner.top};
     banner_pixels[1]={banner.right,banner.bottom};
     have_banner=LPtoDP(memory,banner_pixels,2) && banner_pixels[0].x<banner_pixels[1].x && banner_pixels[0].y<banner_pixels[1].y;
    }
    SetMapMode(memory,MM_TEXT);SetViewportOrgEx(memory,0,0,nullptr);
    GdiFlush();
    if(!app->practice && !app->playback && flash_a>0u && app->backbuffer_cache.back_bits) {
     apply_story_flash_to_bgra32(static_cast<std::uint8_t*>(app->backbuffer_cache.back_bits),w,h,flash_a);
    }
    if(!app->practice && !app->playback && !app->extras.is_shader_passthrough() && app->backbuffer_cache.back_bits) {
     app->extras.apply_shader_to_bgra32(static_cast<std::uint8_t*>(app->backbuffer_cache.back_bits),w,h);
    }
    const bool painted=BitBlt(screen,0,0,w,h,memory,0,0,SRCCOPY)!=0;
    if(have_banner && painted && paint_covers_banner(screen,update,banner_pixels))
     app->painted_placeholder_sequence=app->state.last_sequence;
    const auto paint_us=std::chrono::duration_cast<std::chrono::microseconds>(
     std::chrono::steady_clock::now()-paint_start).count();
    if(paint_us>0)app->pending_render_us+=static_cast<std::uint64_t>(paint_us);
   }
  }EndPaint(window,&paint);
  if(update)DeleteObject(update);
  return 0;
 }
 case WM_DESTROY:KillTimer(window,1);app->wave_out.close();if(app->online_runtime)app->online_runtime->stop();if(!app->practice && !app->practice_setup && !app->playback && !app->classic_playback && !app->extras.render_check_active() && app->extras.has_save_directory())(void)app->sp_runtime.sync_runtime_to_user_config(true);PostQuitMessage(app->completion_status);return 0;
 default:return DefWindowProcW(window,message,wparam,lparam);
 }
}

struct Win32SelfCheckHeap {
 ClassicAudioMixer mixer;
 ClassicStoryScript story;
 MatchContent content;
 MatchRuntimeState state;
};
struct Win32SelfCheckGuard {
 Win32SelfCheckHeap* p;
 ~Win32SelfCheckGuard(){ delete p; }
};

bool try_run_win32_standalone_self_check(int argc,wchar_t** argv) {
 if(argc!=2)return false;
 const std::wstring_view opt=argv[1];
 if(opt==L"--campaign-self-check") {
  Win32SelfCheckGuard g{new Win32SelfCheckHeap()};
  std::cout<<format_classic_campaign_self_check_json(run_classic_campaign_self_check(g.p->content))<<'\n';
  return true;
 }
 if(opt==L"--dub-self-check") {
  Win32SelfCheckGuard g{new Win32SelfCheckHeap()};
  g.p->story=build_default_classic_story_script();
  std::cout<<format_classic_dub_self_check_json(run_classic_dub_self_check(g.p->mixer,g.p->story))<<'\n';
  return true;
 }
 if(opt==L"--ui-layout-self-check") {
  std::cout<<format_classic_ui_layout_self_check_json(run_classic_ui_layout_self_check())<<'\n';
  return true;
 }
 if(opt==L"--chiptune-self-check") {
  std::cout<<format_classic_chiptune_self_check_json(run_classic_chiptune_self_check())<<'\n';
  return true;
 }
 if(opt==L"--online-self-check") {
  std::cout<<run_classic_host_online_runtime_self_check_json()<<'\n';
  return true;
 }
 if(opt==L"--sp-campaign-self-check") {
  std::cout<<run_classic_host_sp_campaign_self_check_json()<<'\n';
  return true;
 }
 if(opt==L"--tutorial-self-check") {
  std::cout<<run_classic_host_tutorial_self_check_json()<<'\n';
  return true;
 }
 if(opt==L"--achievements-self-check") {
  std::cout<<run_classic_host_achievements_self_check_json()<<'\n';
  return true;
 }
 if(opt==L"--sp-menu-self-check") {
  std::cout<<run_classic_host_sp_menu_polish_self_check_json()<<'\n';
  return true;
 }
 if(opt==L"--weather-self-check") {
  std::cout<<run_classic_host_weather_cycle_self_check_json()<<'\n';
  return true;
 }
 if(opt==L"--first-run-self-check") {
  std::cout<<run_classic_host_first_run_config_self_check_json()<<'\n';
  return true;
 }
 if(opt==L"--audio-director-self-check") {
  std::cout<<run_classic_host_audio_director_self_check_json()<<'\n';
  return true;
 }
 if(opt==L"--anim-timeline-self-check") {
  std::cout<<run_classic_host_anim_timeline_self_check_json()<<'\n';
  return true;
 }
 if(opt==L"--self-check-all") {
  Win32SelfCheckGuard g{new Win32SelfCheckHeap()};
  g.p->story=build_default_classic_story_script();
  const ClassicModPackSelfCheckManifestInfo minfo{};
  const std::string mod_json=build_classic_host_mod_pack_self_check_json(
      minfo,nullptr,g.p->mixer,g.p->state,
      ClassicViewportAspect::aspect_4_3,ClassicCameraMode::fit_pitch,false);
  std::cout<<format_classic_all_self_checks_json(build_classic_all_self_checks_report(
      nullptr,g.p->mixer,mod_json,g.p->story,g.p->content,g.p->state,
      ClassicViewportAspect::aspect_4_3,ClassicCameraMode::fit_pitch,false))<<'\n';
  return true;
 }
 return false;
}

void cache_win32_stage_content(App& app) {
 if(app.foundation.stage_cache()!=nullptr && app.extras.selected_campaign_stage()<34u) {
  MatchContent stage_cached=app.content;
  (void)app.foundation.resolve_cached_stage_content(
   app.extras.selected_campaign_stage(),app.content,stage_cached);
 }
}

bool try_run_win32_loaded_self_check(
    App& app,bool sprite_pack_self_check,bool audio_pack_self_check,bool chiptune_self_check,
    bool online_self_check,bool sp_campaign_self_check,bool tutorial_self_check,
    bool achievements_self_check,bool sp_menu_self_check,bool weather_self_check,
    bool first_run_self_check,bool audio_director_self_check,bool anim_timeline_self_check,
    bool mod_pack_self_check,bool story_self_check,bool campaign_self_check,
    bool dub_self_check,bool ui_layout_self_check,bool self_check_all) {
 if(sprite_pack_self_check) {
  const ClassicSpritePackRenderer* spr=app.sprite_renderer ? &*app.sprite_renderer : nullptr;
  const ClassicViewportAspect aspect=(app.aspect && *app.aspect==MatchDisplayAspect::wide)
      ? ClassicViewportAspect::aspect_16_9 : ClassicViewportAspect::aspect_4_3;
  std::cout<<build_classic_host_sprite_pack_self_check_json(
      spr,app.state,aspect,app.camera_mode,app.classic_language==ClassicLanguage::arabic)<<'\n';
  return true;
 }
 if(audio_pack_self_check) {
  std::cout<<format_classic_audio_pack_self_check_json(
      run_classic_audio_pack_self_check(app.audio_mixer))<<'\n';
  return true;
 }
 if(chiptune_self_check) {
  std::cout<<format_classic_chiptune_self_check_json(run_classic_chiptune_self_check())<<'\n';
  return true;
 }
 if(online_self_check) {
  std::cout<<run_classic_host_online_runtime_self_check_json()<<'\n';
  return true;
 }
 if(sp_campaign_self_check) {
  std::cout<<run_classic_host_sp_campaign_self_check_json()<<'\n';
  return true;
 }
 if(tutorial_self_check) {
  std::cout<<run_classic_host_tutorial_self_check_json()<<'\n';
  return true;
 }
 if(achievements_self_check) {
  std::cout<<run_classic_host_achievements_self_check_json()<<'\n';
  return true;
 }
 if(sp_menu_self_check) {
  std::cout<<run_classic_host_sp_menu_polish_self_check_json()<<'\n';
  return true;
 }
 if(weather_self_check) {
  std::cout<<run_classic_host_weather_cycle_self_check_json()<<'\n';
  return true;
 }
 if(first_run_self_check) {
  std::cout<<run_classic_host_first_run_config_self_check_json()<<'\n';
  return true;
 }
 if(audio_director_self_check) {
  std::cout<<run_classic_host_audio_director_self_check_json()<<'\n';
  return true;
 }
 if(anim_timeline_self_check) {
  std::cout<<run_classic_host_anim_timeline_self_check_json()<<'\n';
  return true;
 }
 if(mod_pack_self_check) {
  ClassicModPackSelfCheckManifestInfo minfo{};
  minfo.has_mod=app.mod_manager.has_mod();
  minfo.has_scripts=app.mod_manager.has_scripts();
  minfo.has_ruleset=app.mod_manager.ruleset().has_value();
  minfo.manifest=app.mod_manager.manifest();
  minfo.active_shader_preset=app.extras.shader().name;
  const ClassicSpritePackRenderer* spr=app.sprite_renderer ? &*app.sprite_renderer : nullptr;
  const ClassicViewportAspect aspect=(app.aspect && *app.aspect==MatchDisplayAspect::wide)
      ? ClassicViewportAspect::aspect_16_9 : ClassicViewportAspect::aspect_4_3;
  std::cout<<build_classic_host_mod_pack_self_check_json(
      minfo,spr,app.audio_mixer,app.state,aspect,
      app.camera_mode,app.classic_language==ClassicLanguage::arabic)<<'\n';
  return true;
 }
 if(story_self_check) {
  std::cout<<format_classic_story_self_check_json(run_classic_story_self_check(app.story.script()))<<'\n';
  return true;
 }
 if(campaign_self_check) {
  std::cout<<format_classic_campaign_self_check_json(run_classic_campaign_self_check(app.content))<<'\n';
  return true;
 }
 if(dub_self_check) {
  std::cout<<format_classic_dub_self_check_json(
      run_classic_dub_self_check(
          app.audio_mixer,
          app.story.script(),
          app.mod_manager.name_overrides(ClassicLanguage::english),
          app.mod_manager.name_overrides(ClassicLanguage::arabic),
          app.mod_manager.name_overrides(ClassicLanguage::japanese)))<<'\n';
  return true;
 }
 if(ui_layout_self_check) {
  std::cout<<format_classic_ui_layout_self_check_json(run_classic_ui_layout_self_check())<<'\n';
  return true;
 }
 if(self_check_all) {
  ClassicModPackSelfCheckManifestInfo minfo{};
  minfo.has_mod=app.mod_manager.has_mod();
  minfo.has_scripts=app.mod_manager.has_scripts();
  minfo.has_ruleset=app.mod_manager.ruleset().has_value();
  minfo.manifest=app.mod_manager.manifest();
  minfo.active_shader_preset=app.extras.shader().name;
  const ClassicSpritePackRenderer* spr=app.sprite_renderer ? &*app.sprite_renderer : nullptr;
  const ClassicViewportAspect aspect=(app.aspect && *app.aspect==MatchDisplayAspect::wide)
      ? ClassicViewportAspect::aspect_16_9 : ClassicViewportAspect::aspect_4_3;
  const bool is_rtl=(app.classic_language==ClassicLanguage::arabic);
  const std::string mod_json=build_classic_host_mod_pack_self_check_json(
      minfo,spr,app.audio_mixer,app.state,aspect,app.camera_mode,is_rtl);
  std::cout<<format_classic_all_self_checks_json(build_classic_all_self_checks_report(
      spr,app.audio_mixer,mod_json,app.story.script(),
      app.content,app.state,aspect,app.camera_mode,is_rtl,
      app.mod_manager.name_overrides(ClassicLanguage::arabic),
      app.mod_manager.name_overrides(ClassicLanguage::english),
      app.mod_manager.name_overrides(ClassicLanguage::japanese)))<<'\n';
  return true;
 }
 return false;
}
}

int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR,int show) {
 enable_per_monitor_v2_dpi();
 int argc=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);
 if(!argv)return 1;
 std::optional<std::filesystem::path> render_output;
 try {
  auto app=std::make_unique<App>();
  if(argc==1 || std::wstring(argv[1])==L"--practice") {
   const auto zdef=(argc==1) ? resolve_classic_host_zero_cli_defaults("captain-match-window") : ClassicHostZeroCliDefaults{};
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
   PracticeLanguage fallback_lang=PracticeLanguage::english;
   if(zdef.resolved) {
    if(zdef.language==ClassicLanguage::arabic)fallback_lang=PracticeLanguage::arabic;
    else if(zdef.language==ClassicLanguage::japanese)fallback_lang=PracticeLanguage::japanese;
   }
   app->practice_language=language.value_or(fallback_lang);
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
  if(try_run_win32_standalone_self_check(argc,argv)) {
   LocalFree(argv);
   return 0;
  }
  if(argc<3)throw std::invalid_argument(
   "Usage: captain-match-window PACK SNAPSHOT|--first-match --distance FILE --velocity FILE [initialization options]\n"
   "       captain-match-window PACK --resume SAVE [--distance FILE] [--velocity FILE] [--aspect 4:3|16:9]\n"
   "       captain-match-window PACK --watch DIRECTORY [--at-sequence N] [--distance FILE] [--velocity FILE]\n"
   "       Use --language en|ar|ja to set the Classic display language.\n"
   "       Add --manual-ticks for externally scheduled native-window QA.\n"
   "       Add --restart-provider PACK for explicit old-content restart compatibility.\n"
   "       Add --record NEW_DIRECTORY to record Classic inputs and checkpoints.\n"
   "       Online: --online-host PORT | --online-join HOST:PORT --online-room CODE | --online-relay HOST:PORT");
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
  const wchar_t* password_provider_path=nullptr;
  const wchar_t* sprite_pack_path=nullptr;
  const wchar_t* chr_rom_path=nullptr;
  const wchar_t* audio_pack_path=nullptr;
  const wchar_t* story_pack_path=nullptr;
  const wchar_t* trigger_pack_path=nullptr;
  const wchar_t* shader_arg=nullptr;
  const wchar_t* mod_shader_arg=nullptr;
  const wchar_t* difficulty_arg=nullptr;
  const wchar_t* save_dir_path=nullptr;
  const wchar_t* mod_pack_path=nullptr;
  bool story_preview=false;
  bool launch_frontend=false;
  std::optional<std::uint8_t> frontend_stage_arg;
  bool launch_save_browser=false,launch_replay_theater=false,launch_help_card=false,launch_stats_drawer=false;
  bool launch_mod_browser=false,launch_tactics_preview=false,launch_settings_card=false;
  bool launch_duel_preview=false,launch_campaign_intro=false;
  std::optional<ClassicDuelCutInBeatKind> launch_cutin_preview{};
  bool launch_cutin_preview_special=false;
  ClassicSetPieceSelectorKind launch_restart_preview=ClassicSetPieceSelectorKind::none;
  bool launch_focus_pause_preview=false,launch_low_guts_preview=false,launch_pass_target_preview=false;
  bool launch_period_banner_preview=false,launch_urgent_clock_preview=false,launch_goal_flash_preview=false;
  bool launch_muted_preview=false,launch_stats_compare_preview=false,launch_keybinds_preview=false;
  bool launch_save_browser_preview=false,launch_mod_browser_preview=false,launch_frontend_preview=false,launch_campaign_bracket_preview=false,launch_codex_preview=false,launch_password_preview=false;
  std::optional<std::filesystem::path> dump_live_scene_json_path;
  bool ct2_cinematic_explicit_on=false,ct2_cinematic_explicit_off=false;
  bool launch_set_piece_preview=false,launch_special_banner_preview=false,launch_xp_card_preview=false,launch_match_stats_preview=false,launch_subs_preview=false,launch_tactics_card_preview=false,launch_lineup_preview=false,launch_action_menu_preview=false,launch_special_picker_preview=false,launch_pause_menu_preview=false,launch_pk_shootout_preview=false,launch_penalty_scoreboard_preview=false,launch_story_cutscene_preview=false,launch_result_xp_preview=false,launch_perf_hud_preview=false,launch_debug_overlay_preview=false,sprite_pack_self_check=false,audio_pack_self_check=false,chiptune_self_check=false,mod_pack_self_check=false,story_self_check=false,campaign_self_check=false,dub_self_check=false,ui_layout_self_check=false,online_self_check=false,self_check_all=false,sp_campaign_self_check=false,tutorial_self_check=false,achievements_self_check=false,sp_menu_self_check=false,weather_self_check=false,first_run_self_check=false,audio_director_self_check=false,anim_timeline_self_check=false,preview_sp_level_panel=false,preview_weather_report=false,weather_physics_flag=false,tutorial_flag=false,achievements_flag=false;
  std::optional<std::wstring> original_password_arg;
  std::optional<std::filesystem::path> record_directory;
  std::optional<std::uint64_t> replay_sequence;
  std::optional<ClassicLanguage> language;
  std::optional<ClassicCameraMode> camera_mode;
  bool have_seed=false,have_score=false;
  for(int i=saved_start ? 4 : 3;i<argc;){
   {
    bool online_consumed=false;
    std::string online_err;
    if(!classic_host_online_runtime_consume_arg_wide(app->online_cfg,argc,argv,i,online_consumed,online_err))
     throw std::invalid_argument(online_err);
    if(online_consumed){++i;continue;}
   }
   const std::wstring option=argv[i++];
   if(option==L"--distance" && i<argc && !distance_path)distance_path=argv[i++];
   else if(option==L"--restart-provider" && i<argc && !restart_provider_path)restart_provider_path=argv[i++];
   else if(option==L"--password-provider" && i<argc && !password_provider_path)password_provider_path=argv[i++];
   else if(option==L"--sprite-pack" && i<argc && !sprite_pack_path)sprite_pack_path=argv[i++];
   else if(option==L"--chr-rom" && i<argc && !chr_rom_path)chr_rom_path=argv[i++];
   else if(option==L"--audio-pack" && i<argc && !audio_pack_path)audio_pack_path=argv[i++];
   else if(option==L"--story-pack" && i<argc && !story_pack_path)story_pack_path=argv[i++];
   else if(option==L"--trigger-pack" && i<argc && !trigger_pack_path)trigger_pack_path=argv[i++];
   else if(option==L"--story-preview" && !story_preview)story_preview=true;
   else if(option==L"--shader" && i<argc && !shader_arg)shader_arg=argv[i++];
   else if(option==L"--mod-shader" && i<argc && !mod_shader_arg)mod_shader_arg=argv[i++];
   else if(option==L"--difficulty" && i<argc && !difficulty_arg)difficulty_arg=argv[i++];
   else if(option==L"--save-dir" && i<argc && !save_dir_path)save_dir_path=argv[i++];
   else if(option==L"--mod-pack" && i<argc && !mod_pack_path)mod_pack_path=argv[i++];
   else if(option==L"--frontend" && !launch_frontend)launch_frontend=true;
   else if(option==L"--preview-campaign-bracket" && !launch_campaign_bracket_preview)launch_campaign_bracket_preview=true;
   else if(option==L"--preview-codex" && !launch_codex_preview)launch_codex_preview=true;
   else if(option==L"--frontend-stage" && i<argc && !frontend_stage_arg)
    frontend_stage_arg=static_cast<std::uint8_t>(number(argv[i++],34,"Frontend stage must be 1..34"));
   else if(option==L"--save-browser" && !launch_save_browser)launch_save_browser=true;
   else if(option==L"--replay-theater" && !launch_replay_theater)launch_replay_theater=true;
   else if(option==L"--help-card" && !launch_help_card)launch_help_card=true;
   else if(option==L"--stats-drawer" && !launch_stats_drawer)launch_stats_drawer=true;
   else if(option==L"--mod-browser" && !launch_mod_browser)launch_mod_browser=true;
   else if(option==L"--tactics-preview" && !launch_tactics_preview)launch_tactics_preview=true;
   else if(option==L"--settings-card" && !launch_settings_card)launch_settings_card=true;
   else if(option==L"--duel-preview" && !launch_duel_preview)launch_duel_preview=true;
   else if(option==L"--preview-duel-cutin" && !launch_cutin_preview)launch_cutin_preview=ClassicDuelCutInBeatKind::shot_windup;
   else if(option==L"--preview-cutin-beat" && i<argc && !launch_cutin_preview) {
    const std::wstring tok=argv[i++];
    std::string ascii_tok;
    ascii_tok.reserve(tok.size());
    for(wchar_t ch:tok) {
     if(ch<0 || ch>127)throw std::invalid_argument("Invalid --preview-cutin-beat value");
     ascii_tok.push_back(static_cast<char>(ch));
    }
    ClassicDuelCutInBeatKind beat{};
    bool force_spec=false;
    if(!parse_classic_duel_cutin_beat_option(ascii_tok,beat,force_spec))
     throw std::invalid_argument("Invalid --preview-cutin-beat value");
    launch_cutin_preview=beat;
    launch_cutin_preview_special=force_spec;
   }
   else if(option==L"--campaign-intro" && !launch_campaign_intro)launch_campaign_intro=true;
   else if(option==L"--preview-focus-pause" && !launch_focus_pause_preview)launch_focus_pause_preview=true;
   else if(option==L"--preview-low-guts" && !launch_low_guts_preview)launch_low_guts_preview=true;
   else if(option==L"--preview-pass-target" && !launch_pass_target_preview)launch_pass_target_preview=true;
   else if(option==L"--preview-period-banner" && !launch_period_banner_preview)launch_period_banner_preview=true;
   else if(option==L"--preview-urgent-clock" && !launch_urgent_clock_preview)launch_urgent_clock_preview=true;
   else if(option==L"--preview-goal-flash" && !launch_goal_flash_preview)launch_goal_flash_preview=true;
   else if(option==L"--preview-muted" && !launch_muted_preview)launch_muted_preview=true;
   else if(option==L"--preview-stats-compare" && !launch_stats_compare_preview)launch_stats_compare_preview=true;
   else if(option==L"--preview-keybinds" && !launch_keybinds_preview)launch_keybinds_preview=true;
   else if(option==L"--preview-save-browser" && !launch_save_browser_preview)launch_save_browser_preview=true;
   else if(option==L"--preview-mod-browser" && !launch_mod_browser_preview)launch_mod_browser_preview=true;
   else if(option==L"--preview-frontend" && !launch_frontend_preview)launch_frontend_preview=true;
   else if(option==L"--preview-password" && !launch_password_preview)launch_password_preview=true;
   else if(option==L"--preview-set-piece" && !launch_set_piece_preview)launch_set_piece_preview=true;
   else if(option==L"--preview-special-banner" && !launch_special_banner_preview)launch_special_banner_preview=true;
   else if(option==L"--preview-xp-card" && !launch_xp_card_preview)launch_xp_card_preview=true;
   else if(option==L"--preview-match-stats" && !launch_match_stats_preview)launch_match_stats_preview=true;
   else if(option==L"--preview-subs" && !launch_subs_preview)launch_subs_preview=true;
   else if(option==L"--preview-tactics" && !launch_tactics_card_preview)launch_tactics_card_preview=true;
   else if(option==L"--preview-lineup" && !launch_lineup_preview)launch_lineup_preview=true;
   else if(option==L"--preview-action-menu" && !launch_action_menu_preview)launch_action_menu_preview=true;
   else if(option==L"--preview-special-picker" && !launch_special_picker_preview)launch_special_picker_preview=true;
   else if(option==L"--preview-restart" && i<argc && launch_restart_preview==ClassicSetPieceSelectorKind::none) {
    const std::wstring tok=argv[i++];
    std::string ascii_tok;
    ascii_tok.reserve(tok.size());
    for(wchar_t ch:tok) {
     if(ch<0 || ch>127)throw std::invalid_argument("Invalid --preview-restart value");
     ascii_tok.push_back(static_cast<char>(ch));
    }
    const auto parsed=parse_classic_set_piece_preview_option(ascii_tok);
    if(!parsed)throw std::invalid_argument("Invalid --preview-restart value");
    launch_restart_preview=*parsed;
   }
   else if(option==L"--preview-pk-shootout" && !launch_pk_shootout_preview)launch_pk_shootout_preview=true;
   else if(option==L"--preview-penalty-scoreboard" && !launch_penalty_scoreboard_preview)launch_penalty_scoreboard_preview=true;
   else if(option==L"--ct2-cinematic"){app->ct2_cinematic_enabled=true;ct2_cinematic_explicit_on=true;ct2_cinematic_explicit_off=false;}
   else if(option==L"--top-down-pitch" || option==L"--no-ct2-cinematic"){app->ct2_cinematic_enabled=false;app->ct2_preview_scene=ClassicCt2SceneKind::none;ct2_cinematic_explicit_off=true;ct2_cinematic_explicit_on=false;}
   else if(option==L"--preview-ct2-dribble"){app->ct2_cinematic_enabled=true;app->ct2_preview_scene=ClassicCt2SceneKind::dribble;ct2_cinematic_explicit_on=true;}
   else if(option==L"--preview-ct2-duel"){app->ct2_cinematic_enabled=true;app->ct2_preview_scene=ClassicCt2SceneKind::duel;ct2_cinematic_explicit_on=true;}
   else if(option==L"--preview-ct2-shot" || option==L"--preview-ct2-keeper-save"){app->ct2_cinematic_enabled=true;app->ct2_preview_scene=ClassicCt2SceneKind::keeper_save;ct2_cinematic_explicit_on=true;}
   else if(option==L"--preview-ct2-shot-charge"){app->ct2_cinematic_enabled=true;app->ct2_preview_scene=ClassicCt2SceneKind::shot_charge;ct2_cinematic_explicit_on=true;}
   else if(option==L"--preview-ct2-ball-flight"){app->ct2_cinematic_enabled=true;app->ct2_preview_scene=ClassicCt2SceneKind::ball_flight;ct2_cinematic_explicit_on=true;}
   else if(option==L"--preview-ct2-goal"){app->ct2_cinematic_enabled=true;app->ct2_preview_scene=ClassicCt2SceneKind::goal_celebration;ct2_cinematic_explicit_on=true;}
   else if(option==L"--preview-ct2-penalty"){app->ct2_cinematic_enabled=true;app->ct2_preview_scene=ClassicCt2SceneKind::penalty_kick;ct2_cinematic_explicit_on=true;}
   else if(option==L"--preview-ct2-story"){app->ct2_cinematic_enabled=true;app->ct2_preview_scene=ClassicCt2SceneKind::story_cutscene;ct2_cinematic_explicit_on=true;}
   else if(option==L"--dump-live-scene-json" && i<argc && !dump_live_scene_json_path){dump_live_scene_json_path=std::filesystem::path(argv[i++]);}
   else if(option==L"--preview-pause-menu" && !launch_pause_menu_preview)launch_pause_menu_preview=true;
   else if(option==L"--preview-story-cutscene" && !launch_story_cutscene_preview)launch_story_cutscene_preview=true;
   else if(option==L"--preview-result-xp" && !launch_result_xp_preview)launch_result_xp_preview=true;
   else if(option==L"--preview-kickoff" && !app->preview_kickoff)app->preview_kickoff=true;
   else if(option==L"--no-audio" && !app->no_audio)app->no_audio=true;
   else if(option==L"--preview-boss-moment" && !app->foundation_boss_preview)app->foundation_boss_preview=true;
   else if(option==L"--preview-perf-hud" && !launch_perf_hud_preview)launch_perf_hud_preview=true;
   else if(option==L"--preview-debug-overlay" && !launch_debug_overlay_preview)launch_debug_overlay_preview=true;
   else if(option==L"--preview-weather" && i<argc && !app->foundation_weather_preview) {
    const auto w_utf8=narrow_ascii(argv[i++]);
    StadiumWeatherKind wk=StadiumWeatherKind::clear;
    if(w_utf8=="fog_derby") {
     app->foundation_weather_preview=StadiumWeatherKind::dusk_floodlights;
     app->preview_weather_id=w_utf8;
    } else if(!parse_stadium_weather_kind(w_utf8,wk)) {
     throw std::invalid_argument("Invalid --preview-weather value");
    } else {
     app->foundation_weather_preview=wk;
     app->preview_weather_id=w_utf8;
    }
   }
   else if(option==L"--supervisory-port" || option.rfind(L"--supervisory-port=",0)==0u) {
    std::vector<std::string> ftoks{narrow_ascii(option.c_str())};
    if(option==L"--supervisory-port") {
     if(i>=argc)throw std::invalid_argument("Missing value after --supervisory-port");
     ftoks.push_back(narrow_ascii(argv[i++]));
    }
    std::string ferr;
    if(!parse_classic_foundation_cli_tokens(ftoks,app->foundation_config,ferr))
     throw std::invalid_argument(ferr);
   }
   else if(option==L"--renderer" || option.rfind(L"--renderer=",0)==0u) {
    std::vector<std::string> ftoks{narrow_ascii(option.c_str())};
    if(option==L"--renderer") {
     if(i>=argc)throw std::invalid_argument("Missing value after --renderer");
     ftoks.push_back(narrow_ascii(argv[i++]));
    }
    std::string ferr;
    if(!parse_classic_foundation_cli_tokens(ftoks,app->foundation_config,ferr))
     throw std::invalid_argument(ferr);
   }
   else if(option==L"--camera" && i<argc && !camera_mode) {
    const std::wstring_view mode=argv[i++];
    if(mode==L"fit")camera_mode=ClassicCameraMode::fit_pitch;
    else if(mode==L"follow")camera_mode=ClassicCameraMode::follow_ball;
    else throw std::invalid_argument("Camera mode must be fit or follow");
   }
   else if(option==L"--socd" && !app->classic_socd)app->classic_socd=true;
   else if(option==L"--original-password" && i<argc && !original_password_arg)original_password_arg=argv[i++];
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
   else if(option==L"--sprite-pack-self-check" && !sprite_pack_self_check)sprite_pack_self_check=true;
   else if(option==L"--audio-pack-self-check" && !audio_pack_self_check)audio_pack_self_check=true;
   else if(option==L"--chiptune-self-check" && !chiptune_self_check)chiptune_self_check=true;
   else if(option==L"--mod-pack-self-check" && !mod_pack_self_check)mod_pack_self_check=true;
   else if(option==L"--story-self-check" && !story_self_check)story_self_check=true;
   else if(option==L"--campaign-self-check" && !campaign_self_check)campaign_self_check=true;
   else if(option==L"--dub-self-check" && !dub_self_check)dub_self_check=true;
   else if(option==L"--ui-layout-self-check" && !ui_layout_self_check)ui_layout_self_check=true;
   else if(option==L"--online-self-check" && !online_self_check)online_self_check=true;
   else if(option==L"--self-check-all" && !self_check_all)self_check_all=true;
   else if(option==L"--sp-campaign-self-check" && !sp_campaign_self_check)sp_campaign_self_check=true;
   else if(option==L"--tutorial-self-check" && !tutorial_self_check)tutorial_self_check=true;
   else if(option==L"--achievements-self-check" && !achievements_self_check)achievements_self_check=true;
   else if(option==L"--sp-menu-self-check" && !sp_menu_self_check)sp_menu_self_check=true;
   else if(option==L"--weather-self-check" && !weather_self_check)weather_self_check=true;
   else if(option==L"--first-run-self-check" && !first_run_self_check)first_run_self_check=true;
   else if(option==L"--audio-director-self-check" && !audio_director_self_check)audio_director_self_check=true;
   else if(option==L"--anim-timeline-self-check" && !anim_timeline_self_check)anim_timeline_self_check=true;
   else if(option==L"--preview-weather-report" && !preview_weather_report)preview_weather_report=true;
   else if(option==L"--weather-physics" && !weather_physics_flag)weather_physics_flag=true;
   else if(option==L"--preview-sp-level-panel" && !preview_sp_level_panel)preview_sp_level_panel=true;
   else if(option==L"--tutorial" && !tutorial_flag)tutorial_flag=true;
   else if(option==L"--achievements" && !achievements_flag)achievements_flag=true;
   else throw std::invalid_argument("Invalid, incomplete or repeated option");
  }
  {
   std::string online_err;
   if(!classic_host_online_runtime_finalize(app->online_cfg,online_err))
    throw std::invalid_argument(online_err);
  }
  app->classic_language=language.value_or(ClassicLanguage::english);
  app->camera_mode=camera_mode.value_or(ClassicCameraMode::fit_pitch);
  app->classic_input_map=classic_win32_default_input_map(app->classic_socd);
  app->audio_mixer.set_headless_silent(app->no_audio || render_output.has_value());
  app->host_audio.set_live_chiptune_enabled(!app->no_audio && !render_output.has_value());
  app->host_audio.synth().set_sample_rate(app->audio_mixer.sample_rate());
  app->extras.set_render_check_active(render_output.has_value());
  if(audio_pack_path) {
   const std::filesystem::path audio_path(audio_pack_path);
   if(std::filesystem::is_directory(audio_path))app->audio_mixer.load_audio_pack_from_directory(audio_path);
   else app->audio_mixer.load_audio_pack(audio_path);
  }
  if(story_pack_path)app->story.load_story_pack(std::filesystem::path(story_pack_path));
  if(trigger_pack_path)app->story.load_trigger_pack(std::filesystem::path(trigger_pack_path));
  if(shader_arg) {
   const auto s_utf8=narrow_ascii(shader_arg);
   if(!app->extras.set_shader_by_name(s_utf8))throw std::invalid_argument("Unsupported --shader preset");
  }
  if(difficulty_arg) {
   const auto d_utf8=narrow_ascii(difficulty_arg);
   if(!app->extras.set_difficulty_by_name(d_utf8))throw std::invalid_argument("Unsupported --difficulty profile");
  }
  if(save_dir_path)app->extras.configure_save_directory(std::filesystem::path(save_dir_path));
  app->extras.audio_settings().apply_to_audio_mixer(app->audio_mixer);
  app->extras.custom_keybinds().apply_to_input_map(app->classic_input_map);
  {
   std::error_code ec;
   app->sp_runtime.initialize(
    app->extras.has_save_directory() ? app->extras.save_directory() : std::optional<std::filesystem::path>{},
    std::filesystem::current_path(ec),app->classic_language,app->extras.difficulty().id);
  }
  if(app->extras.has_save_directory() && !render_output && !self_check_all) {
   if(app->sp_runtime.load_or_fallback_user_config()) {
    const auto ucfg=app->sp_runtime.user_config_snapshot();
    if(!language)app->classic_language=ucfg.language;
    if(!app->aspect) {
     app->aspect=(ucfg.aspect_mode==ClassicAspectMode::aspect_16_9)
      ? MatchDisplayAspect::wide : MatchDisplayAspect::standard;
    }
    if(!shader_arg && !ucfg.shader_preset.empty()) {
     (void)app->extras.set_shader_by_name(ucfg.shader_preset);
    }
    if(!app->no_audio) {
     auto& as=app->extras.mutable_audio_settings();
     as.bgm_volume_percent=ucfg.bgm_volume;
     as.sfx_volume_percent=ucfg.sfx_volume;
     as.muted=ucfg.muted;
     as.apply_to_audio_mixer(app->audio_mixer);
    }
   }
  }
  app->sp_runtime.set_audio_director_headless_silent(
   app->no_audio || render_output.has_value() || self_check_all || audio_director_self_check);
  if(weather_physics_flag)app->sp_runtime.set_weather_physics_enabled(true);
  sync_win32_sp_settings(*app,false);
  if(frontend_stage_arg) {
   if(*frontend_stage_arg<1u || *frontend_stage_arg>34u)throw std::invalid_argument("Frontend stage must be 1..34");
   app->extras.set_selected_campaign_stage(static_cast<std::uint8_t>(*frontend_stage_arg-1u));
  }
  if(mod_pack_path) {
   app->foundation_mod_pack_path=std::filesystem::path(mod_pack_path);
   app->mod_manager.load_mod_pack(*app->foundation_mod_pack_path,app->story,app->audio_mixer,app->extras,app->sprite_renderer);
   attach_classic_mod_sprite_companion(*app->foundation_mod_pack_path,app->sprite_renderer,app->sprite_pack_path,false);
  }
  if(launch_frontend || launch_frontend_preview || launch_campaign_bracket_preview || launch_codex_preview) {
   app->extras.enable_frontend_shell(app->classic_language);
   if(launch_campaign_bracket_preview || launch_codex_preview) {
    (void)app->extras.handle_frontend_input(agy::NavInput::Confirm,app->classic_language);
   }
   app->codex_open=launch_codex_preview;
  }
  if(record_directory && render_output)throw std::invalid_argument("Choose a recording or a render check");
  if(watch && record_directory)throw std::invalid_argument("Classic replay uses the existing recording directory");
  if(!saved_start && (!distance_path || !velocity_path || !config.seed))throw std::invalid_argument("Distance, velocity and a nonzero seed are required");
  if(first_match && (config.ball_fraction || config.retained_defense_action || config.home_keeper_y))
   throw std::invalid_argument("First-match startup supplies its own initial metadata");
  const auto pack_bytes=read_match_bytes(argv[1]);
  if(sprite_pack_path || chr_rom_path) {
   if(!app->sprite_renderer)app->sprite_renderer.emplace();
   if(sprite_pack_path) {
    app->sprite_pack_path=std::filesystem::path(sprite_pack_path);
    app->sprite_renderer->load_manifest_file(*app->sprite_pack_path);
   }
   if(chr_rom_path) {
    const auto chr_raw=read_match_bytes(chr_rom_path);
    std::vector<std::uint8_t> chr_bytes(chr_raw.begin(),chr_raw.end());
    if(chr_bytes.size()>=16u && chr_bytes[0]=='N' && chr_bytes[1]=='E' && chr_bytes[2]=='S' && chr_bytes[3]==0x1a)
     app->sprite_renderer->load_ines_chr_rom(chr_bytes.data(),chr_bytes.size());
    else
     app->sprite_renderer->load_chr_bytes(chr_bytes.data(),chr_bytes.size());
    register_default_ct2_chr_catalog(*app->sprite_renderer,false);
   }
   app->sprite_renderer->set_team_kits(0u,3u,false);
  }
  std::optional<std::string> distance_bytes,velocity_bytes;
  if(distance_path)distance_bytes=read_match_bytes(distance_path);
  if(velocity_path)velocity_bytes=read_match_bytes(velocity_path);
  const auto identity=match_content_identity(pack_bytes,distance_bytes,velocity_bytes);
  app->identity=identity;
  if(resume) {
   auto saved=open_file(argv[3]);
   app->state=load_match_save(saved,identity);
   (void)app->story.load_story_flow_snapshot_file(win32_cmsf_sidecar(std::filesystem::path(argv[3])));
  }
  std::istringstream pack_input(pack_bytes);
  app->content.data=load_shot_content(pack_input);
  if(restart_provider_path)
   app->content.restart_execution_provider=load_restart_execution_provider(pack_bytes,read_match_bytes(restart_provider_path));
  if(password_provider_path) {
   std::istringstream password_input(read_match_bytes(password_provider_path));
   app->original_password_content=read_classic_original_password_content(password_input);
  }
  if(distance_bytes){std::istringstream input(*distance_bytes);app->content.pass_distance=read_pass_distance_content(input);}
  if(velocity_bytes){std::istringstream input(*velocity_bytes);app->content.ball_velocity=read_ball_velocity_content(input);}
  if(watch) {
   app->classic_playback.emplace(std::filesystem::path(argv[3]),app->content,identity);
   if(replay_sequence)app->classic_playback->seek(*replay_sequence);
   refresh_classic_flow(*app,app->classic_playback->state());
  } else if(!resume) {
   auto start=std::make_unique<MatchStepResult>(first_match ? create_first_match(config.seed,app->content) : create_match(config,app->content));
   if(start->unsupported)throw std::runtime_error(std::string("Cannot start: ")+capability_name(*start->unsupported));
   app->state=std::move(start->state);
  }
   if(!watch) {
   refresh_classic_flow(*app,app->state);
   sync_bench_slots_from_state(*app,true);
   if(!launch_cutin_preview) {
    app->duel_cutin.sync_choreo_from_state(app->state,app->classic_language);
   }
   if(original_password_arg) {
    if(!submit_original_password(*app,*original_password_arg))
     throw std::runtime_error("Cannot apply --original-password");
   }
   if(story_preview) {
    app->story.preview_entry_scene();
    if(render_output) {
     app->story.set_speed_mode(ClassicDialogueSpeedMode::instant);
     app->story.tick();
    }
   } else if(app->story.is_story_enabled() && !render_output) {
    if(story_pack_path && !resume && !launch_campaign_intro &&
       app->story.story_flow().current_stage()==0u) {
     (void)app->story.begin_campaign_stage(resolve_win32_story_stage1(*app),true);
    } else {
     app->story.observe_match_state(app->state.session,app->classic_stats,&app->audio_mixer);
    }
   }
  }
  if(record_directory)app->recording.emplace(*record_directory,app->state,identity);
  app->extras.push_highlight_frame(app->state, render_output ? 1700000000ULL : 0u);
  if(app->foundation_mod_pack_path && app->mod_manager.has_mod()) {
   app->sp_runtime.set_active_mod_pack(app->mod_manager.manifest().pack_id,*app->foundation_mod_pack_path);
  }
  app->preview_weather_report=preview_weather_report;
  app->sp_runtime.on_match_started(app->state,app->classic_language);
  if(preview_sp_level_panel)app->sp_runtime.set_level_panel_pinned(true);
  if(tutorial_flag)app->sp_runtime.set_tutorial_enabled(true);
  if(achievements_flag)app->sp_runtime.toggle_achievements_gallery();
  if(launch_save_browser)app->extras.mutable_save_browser().open(app->extras,app->identity,app->classic_language);
  else if(launch_save_browser_preview)app->extras.mutable_save_browser().open_preview(app->extras,app->identity,app->classic_language);
  else if(launch_replay_theater){(void)app->extras.open_replay_theater(app->state,app->classic_language);sync_win32_choreo_replay_theater(*app);}
  else if(launch_help_card)app->extras.mutable_keybind_help().open();
  else if(launch_stats_drawer)app->extras.mutable_stats_drawer().open();
  else if(launch_mod_browser)app->extras.mutable_mod_browser().open(app->extras,app->mod_manager.mod_root(),app->classic_language);
  else if(launch_mod_browser_preview)app->extras.mutable_mod_browser().open_preview(app->extras,app->mod_manager.mod_root(),app->classic_language);
  else if(launch_settings_card)open_win32_settings_card(*app);
  if(launch_tactics_preview)app->tactics_overlay=true;
  if(launch_duel_preview)app->extras.mutable_duel_overlay().set_preview_enabled(true);
  if(launch_cutin_preview){app->duel_cutin.set_preview_beat(*launch_cutin_preview,app->state,launch_cutin_preview_special);app->host_audio.trigger_bgm_duck(45u,2662,8u);}
  if(launch_low_guts_preview)app->extras.set_preview_low_guts(true);
  if(launch_pass_target_preview)app->extras.set_preview_pass_target(true);
  if(launch_period_banner_preview)app->extras.set_preview_period_banner(true);
  if(launch_urgent_clock_preview)app->extras.set_preview_urgent_clock(true);
  if(launch_goal_flash_preview){app->extras.goal_fx().set_preview(true);app->host_audio.trigger_bgm_duck(45u,2662,10u);}
  if(launch_muted_preview)app->extras.set_preview_muted(true);
  if(launch_stats_compare_preview) {
   app->extras.set_preview_stats_compare(true);
   app->extras.mutable_stats_drawer().open();
  }
  if(launch_keybinds_preview)app->extras.mutable_keybind_help().open();
  if(launch_set_piece_preview)app->extras.set_preview_set_piece(true);
  if(launch_restart_preview!=ClassicSetPieceSelectorKind::none)app->preview_restart_kind=launch_restart_preview;
  if(launch_special_banner_preview)app->extras.set_preview_special_banner(true);
  if(launch_xp_card_preview)app->extras.set_preview_xp_card(true);
  if(launch_match_stats_preview)app->extras.set_preview_match_stats(true);
  if(launch_subs_preview)app->extras.set_preview_subs(true);
  if(launch_tactics_card_preview)app->extras.set_preview_tactics(true);
  if(launch_lineup_preview)app->extras.set_preview_lineup(true);
  if(launch_action_menu_preview)app->extras.set_preview_action_menu(true);
  if(launch_special_picker_preview)app->preview_special_picker=true;
  if(launch_pause_menu_preview){app->paused=true;app->preview_pause_menu=true;}
  if(launch_pk_shootout_preview || launch_penalty_scoreboard_preview) {
   app->extras.set_preview_pk_shootout(true);
   if(launch_penalty_scoreboard_preview)app->preview_penalty_scoreboard=true;
  }
  if(launch_story_cutscene_preview){app->extras.set_preview_story_cutscene(true);app->host_audio.trigger_bgm_duck(45u,2662,12u);}
  if(launch_result_xp_preview) {
   app->preview_result_xp=true;
   const std::uint8_t preview_stg=app->extras.selected_campaign_stage()<34u
    ? app->extras.selected_campaign_stage() : std::uint8_t{0u};
   app->state.session.phase=FieldSessionPhase::match_result_pending;
   app->state.session.score=MatchScoreContext{2u,1u,1u};
   if(!app->state.session.experience)app->state.session.experience=ExperienceState{};
   app->state.session.experience->opponent_stage=preview_stg;
   app->state.session.experience->campaign=default_classic_campaign_for_stage(preview_stg);
   app->state.session.experience->totals[0]=240u;
   if(app->state.session.current.field.roster[0].level<5u) {
    app->state.session.current.field.roster[0].level=5u;
   }
   if(app->state.session.current.field.roster[1].level<6u) {
    app->state.session.current.field.roster[1].level=6u;
   }
   if(!app->state.session.campaign)app->state.session.campaign=ClassicCampaignSessionContext{};
   if(!app->state.session.campaign->last_result) {
    ClassicCompletedMatchRecord rec{};
    rec.finished_stage26=preview_stg;
    rec.goals={2u,1u};
    rec.route=ClassicResultRoute::home_win_scene;
    rec.resumed_stage26=static_cast<std::uint8_t>(std::min<unsigned>(preview_stg+1u,33u));
    rec.awarded_base=std::uint16_t{128u};
    rec.changed_types={std::uint8_t{1u}};
    app->state.session.campaign->last_result=std::move(rec);
   }
   sync_classic_match_flow(app->state,app->classic_flow);
  }
  if(launch_perf_hud_preview)app->perf_hud_visible=true;
  if(launch_debug_overlay_preview)app->debug_overlay=true;
  if(launch_password_preview) {
   app->password_ui.active=true;
   app->password_ui.gamepad_caret=0u;
   app->password_ui.error.clear();
   app->password_ui.info.clear();
   if(const auto current=build_current_original_password_string(*app,app->state)) {
    app->password_ui.input_text=widen(*current);
   }
  }
  if(launch_focus_pause_preview){app->paused=true;app->extras.set_focus_loss_paused(true);}
  if(launch_campaign_intro) {
   app->extras.mutable_campaign_loop().open_pre_match_intro(
    app->extras.selected_campaign_stage(),app->extras.difficulty().id,app->extras.save_directory());
  }
  app->extras.mutable_campaign_loop().observe_match_state(
   app->state,app->classic_flow,app->content,app->original_password_content,
   app->extras.difficulty().id,app->extras.save_directory());
  if(!watch && app->mod_manager.has_scripts()) {
   (void)fire_classic_mod_hook(
    app->mod_manager,app->extras,app->state,classic_period_number(app->state,app->classic_flow),
    agy::ScriptHook::on_kickoff,app->mod_hook_banner,app->mod_banner_ticks);
  }
  app->foundation_config.canvas_width=width;
  app->foundation_config.canvas_height=height;
  app->foundation_config.pixel_format=ClassicPixelFormat::bgra8888;
  app->foundation_config.original_rules_locked=(app->extras.difficulty().id==agy::DifficultyProfileId::original);
  if(!app->foundation_config.original_rules_locked &&
     !app->foundation_config.supervisory_port.has_value() &&
     app->foundation_mod_pack_path &&
     classic_mod_pack_showcase_glsl_path(*app->foundation_mod_pack_path).has_value()) {
   app->foundation_config.supervisory_port=std::uint16_t{0u};
  }
  if(!app->foundation.initialize(app->foundation_config))
   throw std::runtime_error("Cannot initialize Classic host foundation runtime");
  (void)app->foundation.cache_match_content(app->content);
  cache_win32_stage_content(*app);
  if(app->foundation_mod_pack_path) {
   std::string hr_err;
   (void)attach_classic_mod_pack_with_showcase_glsl(app->foundation,*app->foundation_mod_pack_path,hr_err);
  }
  const bool init_rebirth_fx=app->extras.difficulty().id!=agy::DifficultyProfileId::original;
  if(!app->foundation_weather_preview) {
   sync_classic_lighting_schedule_from_state(app->foundation,app->state,init_rebirth_fx);
  }
  if(app->foundation_weather_preview) {
   if(app->foundation.trigger_weather_effect(*app->foundation_weather_preview,1.0f)) {
    app->foundation.ecs().step_presentation(0.06f);
   }
  }
  if(app->foundation_boss_preview) {
   const bool rebirth_fx=init_rebirth_fx;
   trigger_classic_foundation_boss_moment_preview(
    app->foundation,app->state,classic_foundation_script_registry(*app),
    rebirth_fx,true);
  }
  if(launch_goal_flash_preview && !app->foundation_weather_preview && !watch) {
   const bool rebirth_fx=init_rebirth_fx;
   const auto* sreg=classic_foundation_script_registry(*app);
   std::vector<MatchEvent> preview_events{};
   if(sreg!=nullptr) {
    (void)apply_classic_mod_boss_moment_hook(
     app->foundation,sreg,agy::ScriptHook::on_goal,app->state,preview_events,rebirth_fx,true,true);
   }
   trigger_classic_foundation_goal_showcase_preview(
    app->foundation,app->state,sreg,rebirth_fx,true);
  } else if(!app->foundation_boss_preview && !app->foundation_weather_preview && !watch && app->mod_manager.has_scripts()) {
   const bool rebirth_fx=init_rebirth_fx;
   const auto* sreg=classic_foundation_script_registry(*app);
   std::vector<MatchEvent> preview_events{};
   if(launch_cutin_preview) {
    if(*launch_cutin_preview==ClassicDuelCutInBeatKind::keeper_duel ||
       *launch_cutin_preview==ClassicDuelCutInBeatKind::stunned_keeper) {
     preview_events.push_back(MatchEvent{{ControlPresentationKind::script,10u}});
     (void)apply_classic_mod_boss_moment_hook(
      app->foundation,sreg,agy::ScriptHook::on_keeper_duel,app->state,preview_events,rebirth_fx,true,true);
    } else {
     preview_events.push_back(MatchEvent{{ControlPresentationKind::script,50u}});
     (void)apply_classic_mod_boss_moment_hook(
      app->foundation,sreg,agy::ScriptHook::on_shot_compare,app->state,preview_events,rebirth_fx,true,true);
    }
   } else {
    (void)apply_classic_mod_boss_moment_hook(
     app->foundation,sreg,agy::ScriptHook::on_kickoff,app->state,preview_events,rebirth_fx,
     rebirth_fx && app->extras.selected_campaign_stage()>0u,true);
    if(!app->foundation_weather_preview) {
     sync_classic_lighting_schedule_from_state(app->foundation,app->state,rebirth_fx);
    }
   }
  }
  if(app->foundation_boss_preview || launch_goal_flash_preview) {
   soft_clamp_classic_showcase_lighting(app->foundation);
  }
  if(mod_shader_arg && app->foundation_mod_pack_path && !app->foundation.original_rules_locked()) {
   const auto mres=apply_classic_mod_custom_shader_by_name(
    app->foundation,*app->foundation_mod_pack_path,narrow_ascii(mod_shader_arg),app->classic_language);
   if(mres.switched) {
    app->extras.trigger_action_toast(ClassicEventToastKind::shader_switched,mres.toast_label);
   }
  }
  if(try_run_win32_loaded_self_check(
      *app,sprite_pack_self_check,audio_pack_self_check,chiptune_self_check,
      online_self_check,sp_campaign_self_check,tutorial_self_check,
      achievements_self_check,sp_menu_self_check,weather_self_check,
      first_run_self_check,audio_director_self_check,anim_timeline_self_check,
      mod_pack_self_check,story_self_check,campaign_self_check,
      dub_self_check,ui_layout_self_check,self_check_all)) {
   LocalFree(argv);
   return 0;
  }
  if(!render_output && !sprite_pack_self_check && !audio_pack_self_check &&
     !chiptune_self_check && !mod_pack_self_check && !story_self_check &&
     !campaign_self_check && !dub_self_check && !ui_layout_self_check &&
     !online_self_check && !self_check_all && !sp_campaign_self_check &&
     !tutorial_self_check && !achievements_self_check && !sp_menu_self_check &&
     !weather_self_check && !first_run_self_check && !audio_director_self_check &&
     !anim_timeline_self_check) {
   apply_win32_live_startup_defaults(
    *app,
    ct2_cinematic_explicit_on,
    ct2_cinematic_explicit_off,
    chr_rom_path ? std::optional<std::filesystem::path>(std::filesystem::path(chr_rom_path)) : std::nullopt,
    sprite_pack_path ? std::optional<std::filesystem::path>(std::filesystem::path(sprite_pack_path)) : std::nullopt,
    app->foundation_mod_pack_path);
  }
  if(dump_live_scene_json_path) {
   const auto jopts=build_win32_snapshot_json_opts(*app);
   const ClassicSpritePackRenderer* spr=app->sprite_renderer ? &*app->sprite_renderer : nullptr;
   if(!write_classic_live_scene_snapshot_json_atomic(
       *dump_live_scene_json_path,app->view_state(),jopts,spr)) {
    throw std::runtime_error("Failed to write live scene snapshot JSON");
   }
   LocalFree(argv);
   return 0;
  }
  if(app->online_cfg.enabled() && !watch && !render_output) {
   auto cfg=app->online_cfg;
   cfg.stage_id=static_cast<std::uint8_t>(std::min<unsigned>(
    std::max<unsigned>(1u,app->extras.selected_campaign_stage()+1u),34u));
   cfg.rebirth_fx=(app->extras.difficulty().id!=agy::DifficultyProfileId::original);
   cfg.rng_seed=config.seed;
   app->online_runtime=std::make_unique<ClassicHostOnlineRuntime>();
   std::string online_err;
   if(!app->online_runtime->start(cfg,online_err)) {
    app->online_runtime.reset();
    throw std::runtime_error(online_err);
   }
  }
  }
  if(render_output){app->paused=app->extras.focus_loss_paused();render_check(*app,*render_output);LocalFree(argv);return 0;}
  WNDCLASSW type{};type.lpfnWndProc=window_proc;type.hInstance=instance;type.hCursor=LoadCursor(nullptr,IDC_ARROW);type.lpszClassName=L"CaptainMajidMatchWindow";
  if(!RegisterClassW(&type))throw std::runtime_error("Cannot register window class");
  std::wstring title(app->classic_playback ? classic_window_title(*app)
   : app->playback ? practice_playback_title(app->practice_language,static_cast<bool>(app->playback->run().rebirth))
   : app->practice_setup ? app->practice_setup->title()
   : (app->practice && app->practice->rebirth) ? rebirth_title(app->practice_language)
   : (app->practice && app->practice->series) ? practice_series_title(app->practice_language)
   : app->practice ? practice_title(app->practice_language)
   : classic_window_title(*app));
  if(app->loopback_options)
   title=practice_shared_title(*app->practice,app->practice_language,app->loopback_options->seat==PracticeSeat::away);
  const auto frame=match_display_size(*app);
  RECT chrome{};
  if(app->aspect)adjust_window_rect_for_window_dpi(chrome,WS_OVERLAPPEDWINDOW);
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
  if(show==SW_HIDE || render_output)std::cerr<<error.what()<<'\n';
  else {
   const auto message=widen(error.what());
   MessageBoxW(nullptr,message.c_str(),L"Captain Majid development window",MB_OK|MB_ICONERROR);
  }
  LocalFree(argv);
  return 1;
 }
}
